#include "stage_eth.h"
#include "stage_power.h"
#include "stage_ui.h"
#include "board_pins.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_eth.h"
#include "esp_eth_mac_spi.h"
#include "esp_eth_phy.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/ip_addr.h"
#include "mdns.h"
#include "ping/ping_sock.h"

#define ETH_BIT_LINK_UP  BIT0
#define ETH_BIT_GOT_IP   BIT1

/* Shared SPI2 state */
static bool s_spi2_inited = false;
static int  s_spi2_refs   = 0;

/* Ethernet driver state */
static bool s_eth_inited  = false;
static bool s_eth_started = false;
static bool s_eth_link_up = false;
static bool s_eth_has_ip  = false;
static bool s_mdns_inited = false;
static int  s_eth_spi_mhz = BOARD_ETH_SPI_DEFAULT_MHZ;

static esp_eth_handle_t s_eth_handle          = NULL;
static esp_eth_netif_glue_handle_t s_eth_glue = NULL;
static esp_netif_t *s_eth_netif               = NULL;
static EventGroupHandle_t s_eth_events        = NULL;
static esp_netif_ip_info_t s_ip_info          = {0};
static esp_event_handler_instance_t s_eth_ev_inst = NULL;
static esp_event_handler_instance_t s_ip_ev_inst  = NULL;

/* Custom SPI wrapper for W5500 so we can safely read VERSIONR even while driver is running */
typedef struct {
    spi_device_handle_t spi;
    SemaphoreHandle_t lock;
    int spi_mhz;
} w5500_spi_ctx_t;

static w5500_spi_ctx_t s_w5500_spi = {0};

esp_err_t bringup_spi2_ensure_init(void)
{
    if (!power_is_per_enabled()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_spi2_inited) {
        return ESP_OK;
    }

    /* Drive BOTH active-low chip selects HIGH before enabling SPI2_HOST */
    gpio_set_level(PIN_ETH_CS_N, 1);
    gpio_set_level(PIN_RF_CS_N, 1);
    gpio_set_level(PIN_ETH_RST_N, 1);

    gpio_config_t cs_cfg = {
        .pin_bit_mask = (1ULL << PIN_ETH_CS_N) | (1ULL << PIN_RF_CS_N) | (1ULL << PIN_ETH_RST_N),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cs_cfg);

    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << PIN_ETH_INT_N),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_cfg);

    esp_err_t isr_err = gpio_install_isr_service(0);
    if (isr_err != ESP_OK && isr_err != ESP_ERR_INVALID_STATE) {
        return isr_err;
    }

    spi_bus_config_t buscfg = {
        .miso_io_num = PIN_SPI_MISO,
        .mosi_io_num = PIN_SPI_MOSI,
        .sclk_io_num = PIN_SPI_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    esp_err_t err = spi_bus_initialize(BOARD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        return err;
    }

    s_spi2_inited = true;
    return ESP_OK;
}

void bringup_spi2_acquire_device_ref(void)
{
    s_spi2_refs++;
}

void bringup_spi2_release_device_ref(void)
{
    if (s_spi2_refs > 0) {
        s_spi2_refs--;
    }
    if (s_spi2_refs == 0 && s_spi2_inited) {
        (void)spi_bus_free(BOARD_SPI_HOST);
        s_spi2_inited = false;
    }
}

/* Custom SPI callbacks for espressif/w5500 */
static void *w5500_spi_init_cb(const void *spi_config)
{
    const w5500_spi_ctx_t *cfg = (const w5500_spi_ctx_t *)spi_config;
    (void)cfg;
    if (s_w5500_spi.lock == NULL) {
        s_w5500_spi.lock = xSemaphoreCreateMutex();
    }
    spi_device_interface_config_t devcfg = {
        .command_bits = 16,
        .address_bits = 8,
        .mode = 0,
        .clock_speed_hz = s_w5500_spi.spi_mhz * 1000 * 1000,
        .spics_io_num = PIN_ETH_CS_N,
        .queue_size = 20,
    };
    if (spi_bus_add_device(BOARD_SPI_HOST, &devcfg, &s_w5500_spi.spi) != ESP_OK) {
        return NULL;
    }
    bringup_spi2_acquire_device_ref();
    return &s_w5500_spi;
}

static esp_err_t w5500_spi_deinit_cb(void *spi_ctx)
{
    w5500_spi_ctx_t *ctx = (w5500_spi_ctx_t *)spi_ctx;
    if (ctx && ctx->spi) {
        spi_bus_remove_device(ctx->spi);
        ctx->spi = NULL;
        bringup_spi2_release_device_ref();
    }
    return ESP_OK;
}

static esp_err_t w5500_spi_read_cb(void *spi_ctx, uint32_t cmd, uint32_t addr, void *data, uint32_t data_len)
{
    w5500_spi_ctx_t *ctx = (w5500_spi_ctx_t *)spi_ctx;
    if (!ctx || !ctx->spi) {
        return ESP_ERR_INVALID_STATE;
    }
    spi_transaction_t trans = {
        .cmd = (uint16_t)cmd,
        .addr = addr,
        .length = 8 * data_len,
        .rx_buffer = data,
    };
    xSemaphoreTake(ctx->lock, portMAX_DELAY);
    esp_err_t err = spi_device_polling_transmit(ctx->spi, &trans);
    xSemaphoreGive(ctx->lock);
    return err;
}

static esp_err_t w5500_spi_write_cb(void *spi_ctx, uint32_t cmd, uint32_t addr, const void *data, uint32_t data_len)
{
    w5500_spi_ctx_t *ctx = (w5500_spi_ctx_t *)spi_ctx;
    if (!ctx || !ctx->spi) {
        return ESP_ERR_INVALID_STATE;
    }
    spi_transaction_t trans = {
        .cmd = (uint16_t)cmd,
        .addr = addr,
        .length = 8 * data_len,
        .tx_buffer = data,
    };
    xSemaphoreTake(ctx->lock, portMAX_DELAY);
    esp_err_t err = spi_device_polling_transmit(ctx->spi, &trans);
    xSemaphoreGive(ctx->lock);
    return err;
}

/* Direct W5500 VERSIONR (0x0039, BSB=0x00, RWB=0, OM=00) probe */
esp_err_t stage_eth_probe_versionr(uint8_t *version_out)
{
    if (!power_is_per_enabled() || version_out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    *version_out = 0x00;

    /* If W5500 driver is already active, use its mutex-protected SPI handle */
    if (s_eth_inited && s_w5500_spi.spi != NULL) {
        uint8_t ver = 0;
        esp_err_t err = w5500_spi_read_cb(&s_w5500_spi, 0x0039, 0x00, &ver, 1);
        if (err == ESP_OK) {
            *version_out = ver;
        }
        return err;
    }

    /* Otherwise attach a temporary 10 MHz SPI device just for the probe */
    esp_err_t err = bringup_spi2_ensure_init();
    if (err != ESP_OK) {
        return err;
    }

    spi_device_interface_config_t probe_cfg = {
        .command_bits = 16,
        .address_bits = 8,
        .mode = 0,
        .clock_speed_hz = 10 * 1000 * 1000,
        .spics_io_num = PIN_ETH_CS_N,
        .queue_size = 4,
    };
    spi_device_handle_t tmp = NULL;
    err = spi_bus_add_device(BOARD_SPI_HOST, &probe_cfg, &tmp);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t ver = 0;
    spi_transaction_t t = {
        .cmd = 0x0039,
        .addr = 0x00,
        .length = 8,
        .rx_buffer = &ver,
    };
    err = spi_device_polling_transmit(tmp, &t);
    spi_bus_remove_device(tmp);

    if (err == ESP_OK) {
        *version_out = ver;
    }
    return err;
}

static void eth_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    (void)event_data;
    switch (event_id) {
    case ETHERNET_EVENT_CONNECTED:
        s_eth_link_up = true;
        if (s_eth_events) {
            xEventGroupSetBits(s_eth_events, ETH_BIT_LINK_UP);
        }
        ui_set_blue_mode(UI_LED_BLINK_FAST); /* 2 Hz while awaiting DHCP */
        printf("  [ETH] Link UP\n");
        break;
    case ETHERNET_EVENT_DISCONNECTED:
        s_eth_link_up = false;
        s_eth_has_ip = false;
        if (s_eth_events) {
            xEventGroupClearBits(s_eth_events, ETH_BIT_LINK_UP | ETH_BIT_GOT_IP);
        }
        ui_set_blue_mode(UI_LED_BLINK_SLOW); /* 1 Hz while link down */
        printf("  [ETH] Link DOWN\n");
        break;
    case ETHERNET_EVENT_START:
        ui_set_blue_mode(UI_LED_BLINK_SLOW);
        break;
    case ETHERNET_EVENT_STOP:
        s_eth_link_up = false;
        s_eth_has_ip = false;
        ui_set_blue_mode(UI_LED_OFF);
        break;
    default:
        break;
    }
}

static void got_ip_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    (void)event_id;
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    s_ip_info = event->ip_info;
    s_eth_has_ip = true;
    ui_set_blue_mode(UI_LED_SOLID);
    if (s_eth_events) {
        xEventGroupSetBits(s_eth_events, ETH_BIT_GOT_IP);
    }
}

/* --- Reusable ICMP ping helper --- */
typedef struct {
    int tx;
    int rx;
    uint32_t total_rtt_ms;
    bool quiet;
    SemaphoreHandle_t done;
} ping_ctx_t;

static void ping_on_success(esp_ping_handle_t hdl, void *args)
{
    ping_ctx_t *ctx = (ping_ctx_t *)args;
    uint16_t seqno = 0;
    uint8_t ttl = 0;
    uint32_t elapsed_ms = 0;
    uint32_t recv_len = 0;
    ip_addr_t target_addr;

    esp_ping_get_profile(hdl, ESP_PING_PROF_SEQNO, &seqno, sizeof(seqno));
    esp_ping_get_profile(hdl, ESP_PING_PROF_TTL, &ttl, sizeof(ttl));
    esp_ping_get_profile(hdl, ESP_PING_PROF_IPADDR, &target_addr, sizeof(target_addr));
    esp_ping_get_profile(hdl, ESP_PING_PROF_SIZE, &recv_len, sizeof(recv_len));
    esp_ping_get_profile(hdl, ESP_PING_PROF_TIMEGAP, &elapsed_ms, sizeof(elapsed_ms));

    ctx->rx++;
    ctx->total_rtt_ms += elapsed_ms;
    if (!ctx->quiet) {
        printf("  %lu bytes from %s: icmp_seq=%u ttl=%u time=%lu ms\n",
               (unsigned long)recv_len, ipaddr_ntoa(&target_addr),
               seqno, ttl, (unsigned long)elapsed_ms);
    }
}

static void ping_on_timeout(esp_ping_handle_t hdl, void *args)
{
    ping_ctx_t *ctx = (ping_ctx_t *)args;
    uint16_t seqno = 0;
    ip_addr_t target_addr;
    esp_ping_get_profile(hdl, ESP_PING_PROF_SEQNO, &seqno, sizeof(seqno));
    esp_ping_get_profile(hdl, ESP_PING_PROF_IPADDR, &target_addr, sizeof(target_addr));
    if (!ctx->quiet) {
        printf("  From %s: icmp_seq=%u timeout\n", ipaddr_ntoa(&target_addr), seqno);
    }
}

static void ping_on_end(esp_ping_handle_t hdl, void *args)
{
    ping_ctx_t *ctx = (ping_ctx_t *)args;
    uint32_t transmitted = 0;
    esp_ping_get_profile(hdl, ESP_PING_PROF_REQUEST, &transmitted, sizeof(transmitted));
    ctx->tx = (int)transmitted;
    xSemaphoreGive(ctx->done);
}

esp_err_t bringup_icmp_ping(const char *ip_str, int count, int timeout_ms,
                            int *tx_out, int *rx_out, uint32_t *avg_rtt_ms_out,
                            bool quiet)
{
    if (ip_str == NULL || count <= 0) {
        return ESP_ERR_INVALID_ARG;
    }

    ip_addr_t target_addr;
    memset(&target_addr, 0, sizeof(target_addr));
    if (!ipaddr_aton(ip_str, &target_addr)) {
        return ESP_ERR_INVALID_ARG;
    }

    ping_ctx_t ctx = {
        .tx = 0,
        .rx = 0,
        .total_rtt_ms = 0,
        .quiet = quiet,
        .done = xSemaphoreCreateBinary(),
    };
    if (ctx.done == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.target_addr = target_addr;
    cfg.count = (uint32_t)count;
    cfg.timeout_ms = (uint32_t)(timeout_ms > 0 ? timeout_ms : 1000);
    cfg.interval_ms = (count == 1) ? 100 : 300;

    esp_ping_callbacks_t cbs = {
        .cb_args = &ctx,
        .on_ping_success = ping_on_success,
        .on_ping_timeout = ping_on_timeout,
        .on_ping_end = ping_on_end,
    };

    esp_ping_handle_t ping_hdl = NULL;
    esp_err_t err = esp_ping_new_session(&cfg, &cbs, &ping_hdl);
    if (err != ESP_OK) {
        vSemaphoreDelete(ctx.done);
        return err;
    }

    err = esp_ping_start(ping_hdl);
    if (err == ESP_OK) {
        uint32_t wait_ms = (uint32_t)count * (cfg.timeout_ms + cfg.interval_ms) + 2000;
        if (xSemaphoreTake(ctx.done, pdMS_TO_TICKS(wait_ms)) != pdTRUE) {
            err = ESP_ERR_TIMEOUT;
        }
    }

    esp_ping_stop(ping_hdl);
    esp_ping_delete_session(ping_hdl);
    vSemaphoreDelete(ctx.done);

    if (tx_out) {
        *tx_out = ctx.tx;
    }
    if (rx_out) {
        *rx_out = ctx.rx;
    }
    if (avg_rtt_ms_out) {
        *avg_rtt_ms_out = (ctx.rx > 0) ? (ctx.total_rtt_ms / (uint32_t)ctx.rx) : 0;
    }
    return err;
}

static void start_mdns_service(void)
{
    if (s_mdns_inited) {
        return;
    }
    if (mdns_init() == ESP_OK) {
        mdns_hostname_set("bc-hk1-bringup");
        mdns_instance_name_set("BC-HK1 Rev I Bring-Up");
        mdns_service_add("BC-HK1 Rev I", "_bc-hk1", "_tcp", 80, NULL, 0);
        s_mdns_inited = true;
        printf("  mDNS active: bc-hk1-bringup.local (_bc-hk1._tcp)\n");
        printf("  macOS check: dns-sd -B _bc-hk1._tcp local.\n");
    } else {
        printf("  [WARN] mDNS init failed\n");
    }
}

void stage_eth_teardown(void)
{
    if (s_mdns_inited) {
        mdns_free();
        s_mdns_inited = false;
    }
    if (s_eth_started && s_eth_handle) {
        (void)esp_eth_stop(s_eth_handle);
        s_eth_started = false;
    }
    if (s_eth_ev_inst) {
        esp_event_handler_instance_unregister(ETH_EVENT, ESP_EVENT_ANY_ID, s_eth_ev_inst);
        s_eth_ev_inst = NULL;
    }
    if (s_ip_ev_inst) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_ETH_GOT_IP, s_ip_ev_inst);
        s_ip_ev_inst = NULL;
    }
    if (s_eth_glue) {
        esp_eth_del_netif_glue(s_eth_glue);
        s_eth_glue = NULL;
    }
    if (s_eth_netif) {
        esp_netif_destroy(s_eth_netif);
        s_eth_netif = NULL;
    }
    if (s_eth_handle) {
        (void)esp_eth_driver_uninstall(s_eth_handle);
        s_eth_handle = NULL;
    }
    s_eth_inited = false;
    s_eth_link_up = false;
    s_eth_has_ip = false;
    ui_set_blue_mode(UI_LED_OFF);
}

bool stage_eth_is_ready(void) { return s_eth_inited && s_eth_started; }
bool stage_eth_has_ip(void)   { return s_eth_has_ip; }

esp_err_t stage_eth_get_gw_ip(char *buf, size_t buf_len)
{
    if (!s_eth_has_ip || buf == NULL || buf_len < 16) {
        return ESP_ERR_INVALID_STATE;
    }
    snprintf(buf, buf_len, IPSTR, IP2STR(&s_ip_info.gw));
    return ESP_OK;
}

stage_result_t stage_eth_run(int spi_mhz)
{
    if (!power_is_per_enabled()) {
        bringup_print_verdict(3, "eth", STAGE_SKIP, "unqualified power (PER_3V3 is OFF)");
        return STAGE_SKIP;
    }

    if (spi_mhz <= 0) {
        spi_mhz = BOARD_ETH_SPI_DEFAULT_MHZ;
    }
    if (spi_mhz > BOARD_ETH_SPI_MAX_MHZ) {
        spi_mhz = BOARD_ETH_SPI_MAX_MHZ;
    }

    /* If already running at a different SPI speed, tear down cleanly first */
    if (s_eth_inited && s_eth_spi_mhz != spi_mhz) {
        printf("Reinitializing W5500 at %d MHz SPI...\n", spi_mhz);
        stage_eth_teardown();
    }

    power_register_per_teardown_cb(stage_eth_teardown);

    if (s_eth_events == NULL) {
        s_eth_events = xEventGroupCreate();
    }

    esp_err_t err = bringup_spi2_ensure_init();
    if (err != ESP_OK) {
        bringup_print_verdict(3, "eth", STAGE_FAIL, "SPI2 init failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    if (!s_eth_inited) {
        /* Hardware reset U5: ETH_RST_N LOW 5 ms -> HIGH -> wait 50 ms */
        gpio_set_level(PIN_ETH_RST_N, 0);
        vTaskDelay(pdMS_TO_TICKS(5));
        gpio_set_level(PIN_ETH_RST_N, 1);
        vTaskDelay(pdMS_TO_TICKS(50));

        /* Direct silicon probe before full driver install */
        uint8_t versionr = 0x00;
        err = stage_eth_probe_versionr(&versionr);
        printf("W5500 direct SPI probe: VERSIONR (0x0039) = 0x%02X (expected 0x04)\n", versionr);
        if (err != ESP_OK || versionr != 0x04) {
            printf("  [HINT] Check PER_3V3 on J5.2, Y1 25 MHz clock, U5 orientation/solder, ETH_CS_N/ETH_RST_N.\n");
            bringup_print_verdict(3, "eth", STAGE_FAIL, "VERSIONR=0x%02X (expected 0x04)", versionr);
            return STAGE_FAIL;
        }

        /* Configure espressif/w5500 using our mutex-protected custom SPI callbacks */
        s_eth_spi_mhz = spi_mhz;
        s_w5500_spi.spi_mhz = spi_mhz;

        eth_w5500_config_t w5500_cfg = ETH_W5500_DEFAULT_CONFIG(BOARD_SPI_HOST, NULL);
        w5500_cfg.int_gpio_num = PIN_ETH_INT_N;
        w5500_cfg.custom_spi_driver.config = &s_w5500_spi;
        w5500_cfg.custom_spi_driver.init   = w5500_spi_init_cb;
        w5500_cfg.custom_spi_driver.deinit = w5500_spi_deinit_cb;
        w5500_cfg.custom_spi_driver.read   = w5500_spi_read_cb;
        w5500_cfg.custom_spi_driver.write  = w5500_spi_write_cb;

        eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
        mac_cfg.rx_task_stack_size = 4096;
        eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
        phy_cfg.reset_gpio_num = PIN_ETH_RST_N;

        esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500_cfg, &mac_cfg);
        esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phy_cfg);
        if (!mac || !phy) {
            bringup_print_verdict(3, "eth", STAGE_FAIL, "failed to allocate W5500 MAC/PHY");
            return STAGE_FAIL;
        }

        esp_eth_config_t eth_cfg = ETH_DEFAULT_CONFIG(mac, phy);
        err = esp_eth_driver_install(&eth_cfg, &s_eth_handle);
        if (err != ESP_OK) {
            bringup_print_verdict(3, "eth", STAGE_FAIL, "esp_eth_driver_install failed: %s", esp_err_to_name(err));
            return STAGE_FAIL;
        }

        /* Assign locally-administered MAC derived from ESP32-C6 factory eFuse MAC */
        uint8_t base_mac[6] = {0};
        uint8_t eth_mac[6]  = {0};
        esp_read_mac(base_mac, ESP_MAC_BASE);
        esp_derive_local_mac(eth_mac, base_mac);
        esp_eth_ioctl(s_eth_handle, ETH_CMD_S_MAC_ADDR, eth_mac);
        printf("W5500 initialized @ %d MHz SPI, MAC=%02X:%02X:%02X:%02X:%02X:%02X\n",
               spi_mhz, eth_mac[0], eth_mac[1], eth_mac[2], eth_mac[3], eth_mac[4], eth_mac[5]);

        esp_netif_config_t netif_cfg = ESP_NETIF_DEFAULT_ETH();
        s_eth_netif = esp_netif_new(&netif_cfg);
        s_eth_glue  = esp_eth_new_netif_glue(s_eth_handle);
        esp_netif_attach(s_eth_netif, s_eth_glue);

        esp_event_handler_instance_register(ETH_EVENT, ESP_EVENT_ANY_ID, eth_event_handler, NULL, &s_eth_ev_inst);
        esp_event_handler_instance_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip_event_handler, NULL, &s_ip_ev_inst);

        xEventGroupClearBits(s_eth_events, ETH_BIT_LINK_UP | ETH_BIT_GOT_IP);
        err = esp_eth_start(s_eth_handle);
        if (err != ESP_OK) {
            bringup_print_verdict(3, "eth", STAGE_FAIL, "esp_eth_start failed: %s", esp_err_to_name(err));
            return STAGE_FAIL;
        }
        s_eth_inited  = true;
        s_eth_started = true;
    } else {
        uint8_t versionr = 0x00;
        (void)stage_eth_probe_versionr(&versionr);
        printf("W5500 already running @ %d MHz SPI (VERSIONR=0x%02X)\n", s_eth_spi_mhz, versionr);
        if (versionr != 0x04) {
            bringup_print_verdict(3, "eth", STAGE_FAIL, "VERSIONR=0x%02X (expected 0x04)", versionr);
            return STAGE_FAIL;
        }
    }

    /* Wait up to 15 s for link-up and DHCP IPv4 lease */
    if (!s_eth_has_ip) {
        printf("Waiting up to 15 s for Ethernet link & DHCP lease...\n");
        fflush(stdout);
        xEventGroupWaitBits(s_eth_events, ETH_BIT_GOT_IP, pdFALSE, pdTRUE, pdMS_TO_TICKS(15000));
    }

    if (!s_eth_link_up) {
        printf("  [INFO] W5500 silicon OK (VERSIONR=0x04), but Ethernet link is DOWN.\n");
        printf("  [HINT] Plug in an active RJ45 cable to J1 and re-run 'eth'.\n");
        bringup_print_verdict(3, "eth", STAGE_FAIL, "VERSIONR=0x04, LINK_DOWN (no cable/link)");
        return STAGE_FAIL;
    }

    eth_speed_t speed = ETH_SPEED_10M;
    eth_duplex_t duplex = ETH_DUPLEX_HALF;
    esp_eth_ioctl(s_eth_handle, ETH_CMD_G_SPEED, &speed);
    esp_eth_ioctl(s_eth_handle, ETH_CMD_G_DUPLEX_MODE, &duplex);
    const char *speed_str  = (speed == ETH_SPEED_100M) ? "100Mbps" : "10Mbps";
    const char *duplex_str = (duplex == ETH_DUPLEX_FULL) ? "Full" : "Half";

    if (!s_eth_has_ip) {
        bringup_print_verdict(3, "eth", STAGE_FAIL,
                              "VERSIONR=0x04, link=%s/%s, DHCP_TIMEOUT", speed_str, duplex_str);
        return STAGE_FAIL;
    }

    esp_netif_dns_info_t dns_main = {0};
    esp_netif_get_dns_info(s_eth_netif, ESP_NETIF_DNS_MAIN, &dns_main);
    printf("  Link:    %s %s-Duplex\n", speed_str, duplex_str);
    printf("  IPv4:    " IPSTR "\n", IP2STR(&s_ip_info.ip));
    printf("  Netmask: " IPSTR "\n", IP2STR(&s_ip_info.netmask));
    printf("  Gateway: " IPSTR "\n", IP2STR(&s_ip_info.gw));
    printf("  DNS:     " IPSTR "\n", IP2STR(&dns_main.ip.u_addr.ip4));

    start_mdns_service();

    /* Ping default gateway (5 packets, 1 s timeout) */
    char gw_str[20];
    snprintf(gw_str, sizeof(gw_str), IPSTR, IP2STR(&s_ip_info.gw));
    printf("Pinging gateway %s (5 packets)...\n", gw_str);
    fflush(stdout);

    int tx = 0, rx = 0;
    uint32_t avg_rtt = 0;
    bringup_icmp_ping(gw_str, 5, 1000, &tx, &rx, &avg_rtt, false);

    if (rx >= 4) {
        bringup_print_verdict(3, "eth", STAGE_PASS,
                              "ver=0x04, spi=%dMHz, link=%s/%s, ip=" IPSTR ", ping=%d/%d (%lums)",
                              s_eth_spi_mhz, speed_str, duplex_str,
                              IP2STR(&s_ip_info.ip), rx, tx, (unsigned long)avg_rtt);
        return STAGE_PASS;
    }

    bringup_print_verdict(3, "eth", STAGE_FAIL,
                          "ver=0x04, link=%s/%s, ip=" IPSTR ", ping=%d/%d (<4/5)",
                          speed_str, duplex_str, IP2STR(&s_ip_info.ip), rx, tx);
    return STAGE_FAIL;
}

int eth_cmd_ping(const char *ip_str, int count)
{
    if (!s_eth_has_ip && ip_str == NULL) {
        printf("[ERROR] Ethernet has no IPv4 lease yet; run 'eth' first.\n");
        return 1;
    }
    char target[32];
    if (ip_str != NULL) {
        snprintf(target, sizeof(target), "%s", ip_str);
    } else {
        snprintf(target, sizeof(target), IPSTR, IP2STR(&s_ip_info.gw));
    }
    if (count <= 0) {
        count = 5;
    }

    printf("Pinging %s (%d packets)...\n", target, count);
    int tx = 0, rx = 0;
    uint32_t avg_rtt = 0;
    esp_err_t err = bringup_icmp_ping(target, count, 1000, &tx, &rx, &avg_rtt, false);
    if (err != ESP_OK) {
        printf("[ERROR] Ping failed: %s\n", esp_err_to_name(err));
        return 1;
    }
    printf("Ping summary: %d/%d received, avg RTT=%lu ms\n", rx, tx, (unsigned long)avg_rtt);
    return (rx == tx) ? 0 : 1;
}

#include "stage_stress.h"
#include "stage_eth.h"
#include "stage_power.h"
#include "stage_rf.h"
#include "stage_ui.h"
#include "stage_wifi.h"
#include "board_pins.h"

#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

typedef struct {
    volatile bool stop;
    bool enable_tx;
    bool eth_active;
    char gw_ip[20];

    volatile int eth_tx;
    volatile int eth_rx;
    volatile int eth_err;

    volatile int rf_ops;
    volatile int rf_tx_ops;
    volatile int rf_err;

    volatile int wifi_scans;
    volatile int wifi_err;

    SemaphoreHandle_t eth_done;
    SemaphoreHandle_t rf_done;
    SemaphoreHandle_t wifi_done;
} stress_ctx_t;

static void stress_eth_task(void *arg)
{
    stress_ctx_t *ctx = (stress_ctx_t *)arg;
    while (!ctx->stop) {
        if (ctx->eth_active) {
            int tx = 0, rx = 0;
            uint32_t rtt = 0;
            esp_err_t err = bringup_icmp_ping(ctx->gw_ip, 1, 900, &tx, &rx, &rtt, true);
            ctx->eth_tx += (tx > 0) ? tx : 1;
            ctx->eth_rx += rx;
            if (err != ESP_OK || rx == 0) {
                ctx->eth_err++;
            }
        }
        for (int i = 0; i < 10 && !ctx->stop; i++) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    xSemaphoreGive(ctx->eth_done);
    vTaskDelete(NULL);
}

static void stress_rf_task(void *arg)
{
    stress_ctx_t *ctx = (stress_ctx_t *)arg;
    uint32_t seq = 1;
    while (!ctx->stop) {
        float rssi = 0.0f;
        esp_err_t err = stage_rf_sample_rssi_once(&rssi);
        ctx->rf_ops++;
        if (err != ESP_OK || rssi < -130.0f || rssi > -10.0f) {
            ctx->rf_err++;
        }
        if (ctx->enable_tx && !ctx->stop) {
            err = stage_rf_tx_single_packet(seq++, 0);
            ctx->rf_tx_ops++;
            if (err != ESP_OK) {
                ctx->rf_err++;
            }
        }
        for (int i = 0; i < 5 && !ctx->stop; i++) {
            vTaskDelay(pdMS_TO_TICKS(100)); /* ~2 Hz */
        }
    }
    xSemaphoreGive(ctx->rf_done);
    vTaskDelete(NULL);
}

static void stress_wifi_task(void *arg)
{
    stress_ctx_t *ctx = (stress_ctx_t *)arg;
    while (!ctx->stop) {
        int aps = 0;
        esp_err_t err = stage_wifi_scan_quiet(&aps);
        ctx->wifi_scans++;
        if (err != ESP_OK) {
            ctx->wifi_err++;
        }
        /* Wait 10 s between scans (interruptible every 200 ms) */
        for (int i = 0; i < 50 && !ctx->stop; i++) {
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
    xSemaphoreGive(ctx->wifi_done);
    vTaskDelete(NULL);
}

stage_result_t stage_stress_run(int seconds, bool enable_tx)
{
    if (!power_is_per_enabled()) {
        bringup_print_verdict(8, "stress", STAGE_SKIP, "unqualified power (PER_3V3 is OFF)");
        return STAGE_SKIP;
    }

    if (seconds <= 0) {
        seconds = 30;
    }

    if (enable_tx) {
        printf("[RF SAFETY] --tx enabled: ensure ANT1 (or a 50 Ohm load) is mated to J3!\n");
    }

    /* Ensure Ethernet & CC1101 are initialized for coexistence testing */
    if (!stage_eth_is_ready()) {
        printf("Initializing Ethernet before stress...\n");
        (void)stage_eth_run(BOARD_ETH_SPI_DEFAULT_MHZ);
    }
    if (!stage_rf_is_ready()) {
        printf("Initializing CC1101 before stress...\n");
        if (stage_rf_run() != STAGE_PASS) {
            bringup_print_verdict(8, "stress", STAGE_FAIL, "CC1101 init failed before stress");
            return STAGE_FAIL;
        }
    }

    stress_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.enable_tx  = enable_tx;
    ctx.eth_active = (stage_eth_get_gw_ip(ctx.gw_ip, sizeof(ctx.gw_ip)) == ESP_OK);
    ctx.eth_done   = xSemaphoreCreateBinary();
    ctx.rf_done    = xSemaphoreCreateBinary();
    ctx.wifi_done  = xSemaphoreCreateBinary();

    uint32_t start_sheds = power_get_shed_count();
    bool last_poe = power_is_poe_selected();
    int i2c_ops = 0;
    int i2c_err = 0;

    printf("Starting Stage 8 concurrent stress for %d s (Eth=%s, CC1101=%s, WiFi=10s scan, I2C=1Hz)...\n",
           seconds,
           ctx.eth_active ? ctx.gw_ip : "NO_IP",
           enable_tx ? "RSSI+TX@2Hz" : "RSSI@2Hz");
    fflush(stdout);

    ui_set_green_mode(UI_LED_HEARTBEAT);

    xTaskCreate(stress_eth_task,  "str_eth",  4096, &ctx, 4, NULL);
    xTaskCreate(stress_rf_task,   "str_rf",   4096, &ctx, 4, NULL);
    xTaskCreate(stress_wifi_task, "str_wifi", 4096, &ctx, 3, NULL);

    for (int sec = 1; sec <= seconds; sec++) {
        /* 1 Hz serialized host + mux I2C poll */
        if (power_i2c_lock(250)) {
            uint8_t u10 = 0xFF;
            esp_err_t e1 = power_u10_read_locked(&u10);

            husb238_status_t husb = {0};
            esp_err_t e2 = power_husb238_read_locked(&husb);
            /* U7 NACK on PoE-only is normal, not an error */
            bool u7_ok = (e2 == ESP_OK) || (e2 == ESP_ERR_NOT_FOUND && power_is_poe_selected());

            esp_err_t e3 = power_u12_select_locked(TCA9543A_CH_QWIIC);
            esp_err_t e4 = ESP_OK;
            if (e3 == ESP_OK) {
                esp_err_t p = power_i2c_probe_locked(I2C_ADDR_HUSB238);
                if (p == ESP_ERR_TIMEOUT) {
                    e4 = p;
                }
            }
            esp_err_t e5 = power_u12_select_locked(TCA9543A_CH_NONE);
            power_i2c_unlock();

            i2c_ops++;
            if (e1 != ESP_OK || !u7_ok || e3 != ESP_OK || e4 != ESP_OK || e5 != ESP_OK) {
                i2c_err++;
            }
        } else {
            i2c_err++;
        }

        bool poe_now = power_is_poe_selected();
        if (poe_now != last_poe) {
            printf("  [%2ds] [HANDOVER] POE_SELECTED changed %d -> %d (%s)\n",
                   sec, last_poe ? 1 : 0, poe_now ? 1 : 0, poe_now ? "POE" : "USB");
            last_poe = poe_now;
        }

        if (sec % 5 == 0 || sec == seconds) {
            printf("  [%2ds/%2ds] eth_ping=%d/%d rf_ops=%d(err=%d) wifi_scans=%d i2c=%d(err=%d) poe=%d heap=%lu\n",
                   sec, seconds,
                   ctx.eth_rx, ctx.eth_tx,
                   ctx.rf_ops, ctx.rf_err,
                   ctx.wifi_scans,
                   i2c_ops, i2c_err,
                   poe_now ? 1 : 0,
                   (unsigned long)esp_get_free_heap_size());
            fflush(stdout);
        }

        if (!power_is_per_enabled()) {
            printf("  [ERROR] PER_3V3 dropped during stress run!\n");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    /* Stop all workers cleanly and wait for exit */
    ctx.stop = true;
    xSemaphoreTake(ctx.eth_done,  pdMS_TO_TICKS(5000));
    xSemaphoreTake(ctx.rf_done,   pdMS_TO_TICKS(5000));
    xSemaphoreTake(ctx.wifi_done, pdMS_TO_TICKS(15000));

    vSemaphoreDelete(ctx.eth_done);
    vSemaphoreDelete(ctx.rf_done);
    vSemaphoreDelete(ctx.wifi_done);

    ui_set_green_mode(UI_LED_SOLID);

    /* Post-stress silicon integrity check */
    uint8_t w5500_ver = 0x00;
    uint8_t cc_part = 0xFF, cc_ver = 0xFF;
    bool w5500_ok = (stage_eth_probe_versionr(&w5500_ver) == ESP_OK && w5500_ver == 0x04);
    bool cc_ok    = (stage_rf_read_id(&cc_part, &cc_ver) == ESP_OK &&
                     cc_part == 0x00 && (cc_ver == 0x14 || cc_ver == 0x04));
    uint32_t shed_delta = power_get_shed_count() - start_sheds;

    printf("Post-stress check: W5500_VER=0x%02X (%s), CC1101=0x%02X/0x%02X (%s), sheds=%lu\n",
           w5500_ver, w5500_ok ? "OK" : "FAIL",
           cc_part, cc_ver, cc_ok ? "OK" : "FAIL",
           (unsigned long)shed_delta);

    bool eth_ok = (!ctx.eth_active) || (ctx.eth_tx > 0 && ctx.eth_rx == ctx.eth_tx);
    bool passed = w5500_ok && cc_ok && eth_ok &&
                  (ctx.rf_err == 0) && (ctx.wifi_err == 0) &&
                  (i2c_err == 0) && (shed_delta == 0);

    if (passed) {
        bringup_print_verdict(8, "stress", STAGE_PASS,
                              "sec=%d, eth=%d/%d, rf=%d, wifi=%d, i2c=%d, w5500=0x04, cc1101=0x00, sheds=0",
                              seconds, ctx.eth_rx, ctx.eth_tx, ctx.rf_ops,
                              ctx.wifi_scans, i2c_ops);
        return STAGE_PASS;
    }

    bringup_print_verdict(8, "stress", STAGE_FAIL,
                          "eth=%d/%d, rf_err=%d, wifi_err=%d, i2c_err=%d, w5500=0x%02X, cc=0x%02X, sheds=%lu",
                          ctx.eth_rx, ctx.eth_tx, ctx.rf_err, ctx.wifi_err, i2c_err,
                          w5500_ver, cc_part, (unsigned long)shed_delta);
    return STAGE_FAIL;
}

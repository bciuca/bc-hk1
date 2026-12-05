#include "stage_power.h"
#include "board_pins.h"

#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define MAX_TEARDOWN_CBS 4

static bool s_per_en_low_at_boot = false;
static bool s_i2c_ready          = false;
static bool s_per_enabled        = false;
static bool s_per_forced         = false;
static bool s_power_qualified    = false;
static bool s_manual_u10_tier    = false;
static uint32_t s_shed_count     = 0;

static i2c_master_bus_handle_t s_i2c_bus = NULL;
static i2c_master_dev_handle_t s_dev_u10 = NULL;
static i2c_master_dev_handle_t s_dev_u12 = NULL;
static i2c_master_dev_handle_t s_dev_u7  = NULL;
static SemaphoreHandle_t s_i2c_mutex     = NULL;
static TaskHandle_t s_watchdog_task      = NULL;

static power_per_teardown_cb_t s_teardown_cbs[MAX_TEARDOWN_CBS];
static int s_teardown_cb_count = 0;

/* HUSB238 current lookup table (4-bit code -> mA) per Hynetek register guide */
static const uint16_t k_husb_curr_ma[16] = {
    500, 700, 1000, 1250, 1500, 1750, 2000, 2250,
    2500, 2750, 3000, 3250, 3500, 4000, 4500, 5000
};

static const uint16_t k_husb_volt_mv[8] = {
    0, 5000, 9000, 12000, 15000, 18000, 20000, 0
};

static const char *husb_pd_resp_str(uint8_t code)
{
    switch (code) {
    case 0: return "NONE";
    case 1: return "SUCCESS";
    case 3: return "INVALID_CMD";
    case 4: return "UNSUPPORTED";
    case 5: return "TX_FAIL";
    default: return "RESERVED";
    }
}

static const char *husb_5v_curr_str(uint8_t code)
{
    switch (code) {
    case 0: return "DEFAULT";
    case 1: return "1.5A";
    case 2: return "2.4A";
    case 3: return "3.0A";
    default: return "?";
    }
}

static void set_peripheral_gpios_hiz(void)
{
    gpio_config_t hiz_cfg = {
        .pin_bit_mask = BOARD_PERIPHERAL_GPIO_MASK,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&hiz_cfg);
}

void power_init_safe_cold_boot(void)
{
    /* 1. Read PER_EN before driving it, then force it LOW immediately */
    gpio_reset_pin(PIN_PER_EN);
    gpio_set_direction(PIN_PER_EN, GPIO_MODE_INPUT);
    s_per_en_low_at_boot = (gpio_get_level(PIN_PER_EN) == 0);

    gpio_set_level(PIN_PER_EN, 0);
    gpio_config_t per_cfg = {
        .pin_bit_mask = (1ULL << PIN_PER_EN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&per_cfg);
    gpio_set_level(PIN_PER_EN, 0);
    s_per_enabled = false;
    s_per_forced = false;

    /* 2. Keep all peripheral-domain GPIOs Hi-Z while PER_3V3 is OFF */
    set_peripheral_gpios_hiz();

    /* 3. Configure POE_SELECTED (GPIO19) as plain input (external R29 10k PU) */
    gpio_config_t poe_cfg = {
        .pin_bit_mask = (1ULL << PIN_POE_SELECTED),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&poe_cfg);

    /* 4. Configure MUX_RESET_N (GPIO8) HIGH (inactive); U12 resets to 0x00 at POR */
    gpio_set_level(PIN_MUX_RESET_N, 1);
    gpio_config_t mux_rst_cfg = {
        .pin_bit_mask = (1ULL << PIN_MUX_RESET_N),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&mux_rst_cfg);
    gpio_set_level(PIN_MUX_RESET_N, 1);

    if (s_i2c_mutex == NULL) {
        s_i2c_mutex = xSemaphoreCreateMutex();
    }
}

bool power_was_per_en_low_at_boot(void) { return s_per_en_low_at_boot; }

void power_register_per_teardown_cb(power_per_teardown_cb_t cb)
{
    if (cb == NULL) {
        return;
    }
    for (int i = 0; i < s_teardown_cb_count; i++) {
        if (s_teardown_cbs[i] == cb) {
            return;
        }
    }
    if (s_teardown_cb_count < MAX_TEARDOWN_CBS) {
        s_teardown_cbs[s_teardown_cb_count++] = cb;
    }
}

bool power_i2c_is_initialized(void) { return s_i2c_ready; }
i2c_master_bus_handle_t power_i2c_get_bus(void) { return s_i2c_bus; }

bool power_i2c_lock(uint32_t timeout_ms)
{
    if (s_i2c_mutex == NULL) {
        s_i2c_mutex = xSemaphoreCreateMutex();
    }
    return xSemaphoreTake(s_i2c_mutex, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void power_i2c_unlock(void)
{
    if (s_i2c_mutex != NULL) {
        xSemaphoreGive(s_i2c_mutex);
    }
}

esp_err_t power_i2c_init(void)
{
    if (s_i2c_ready) {
        return ESP_OK;
    }
    if (!power_i2c_lock(1000)) {
        return ESP_ERR_TIMEOUT;
    }

    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = BOARD_I2C_PORT,
        .scl_io_num = PIN_HOST_SCL,
        .sda_io_num = PIN_HOST_SDA,
        .glitch_ignore_cnt = 7,
        /* Rely on external R47/R48 (5.6 kOhm) to 3V3 so missing pull-ups are caught */
        .flags.enable_internal_pullup = false,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_i2c_bus);
    if (err != ESP_OK) {
        power_i2c_unlock();
        return err;
    }

    i2c_device_config_t dev_u10_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = I2C_ADDR_ADG728,
        .scl_speed_hz = BOARD_I2C_FREQ_HZ,
    };
    err = i2c_master_bus_add_device(s_i2c_bus, &dev_u10_cfg, &s_dev_u10);
    if (err != ESP_OK) {
        power_i2c_unlock();
        return err;
    }

    i2c_device_config_t dev_u12_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = I2C_ADDR_TCA9543A,
        .scl_speed_hz = BOARD_I2C_FREQ_HZ,
    };
    err = i2c_master_bus_add_device(s_i2c_bus, &dev_u12_cfg, &s_dev_u12);
    if (err != ESP_OK) {
        power_i2c_unlock();
        return err;
    }

    i2c_device_config_t dev_u7_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = I2C_ADDR_HUSB238,
        .scl_speed_hz = BOARD_I2C_FREQ_HZ,
    };
    err = i2c_master_bus_add_device(s_i2c_bus, &dev_u7_cfg, &s_dev_u7);
    if (err != ESP_OK) {
        power_i2c_unlock();
        return err;
    }

    s_i2c_ready = true;
    power_i2c_unlock();
    return ESP_OK;
}

esp_err_t power_i2c_probe_locked(uint8_t addr_7bit)
{
    if (!s_i2c_ready || s_i2c_bus == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return i2c_master_probe(s_i2c_bus, addr_7bit, BOARD_I2C_TIMEOUT_MS);
}

esp_err_t power_u10_read_locked(uint8_t *val)
{
    if (!s_i2c_ready || s_dev_u10 == NULL || val == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return i2c_master_receive(s_dev_u10, val, 1, BOARD_I2C_TIMEOUT_MS);
}

esp_err_t power_u10_write_verify_locked(uint8_t val)
{
    if (!s_i2c_ready || s_dev_u10 == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (val != ADG728_TIER_DEFAULT &&
        val != ADG728_TIER_USB500  &&
        val != ADG728_TIER_USB1500) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = i2c_master_transmit(s_dev_u10, &val, 1, BOARD_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    uint8_t rb = 0xFF;
    err = i2c_master_receive(s_dev_u10, &rb, 1, BOARD_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    return (rb == val) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

esp_err_t power_u12_read_locked(uint8_t *val)
{
    if (!s_i2c_ready || s_dev_u12 == NULL || val == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return i2c_master_receive(s_dev_u12, val, 1, BOARD_I2C_TIMEOUT_MS);
}

esp_err_t power_u12_select_locked(uint8_t ch_mask)
{
    if (!s_i2c_ready || s_dev_u12 == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    /* Mandatory Rev I rule: NEVER select both channels (0x03) simultaneously */
    if (ch_mask != TCA9543A_CH_NONE &&
        ch_mask != TCA9543A_CH_PD   &&
        ch_mask != TCA9543A_CH_QWIIC) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = i2c_master_transmit(s_dev_u12, &ch_mask, 1, BOARD_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    uint8_t rb = 0xFF;
    err = i2c_master_receive(s_dev_u12, &rb, 1, BOARD_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }
    /* Lower 2 bits hold B1:B0 channel enables; bits 3:2 are INT1:INT0 (tied HIGH -> 0) */
    return ((rb & 0x03) == ch_mask) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

esp_err_t power_u12_reset_locked(uint8_t *post_reset_val)
{
    if (!s_i2c_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    gpio_set_level(PIN_MUX_RESET_N, 0);
    esp_rom_delay_us(20);
    gpio_set_level(PIN_MUX_RESET_N, 1);
    esp_rom_delay_us(1000);

    uint8_t rb = 0xFF;
    esp_err_t err = power_u12_read_locked(&rb);
    if (post_reset_val) {
        *post_reset_val = rb;
    }
    if (err != ESP_OK) {
        return err;
    }
    return ((rb & 0x03) == 0x00) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

/* Strictly READ-ONLY access to HUSB238 status/capability registers (0x00..0x02).
 * Never writes SRC_PDO (0x08) or any >5 V request. */
esp_err_t power_husb238_read_locked(husb238_status_t *out)
{
    if (!s_i2c_ready || out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    memset(out, 0, sizeof(*out));

    esp_err_t err = power_u12_select_locked(TCA9543A_CH_PD);
    if (err != ESP_OK) {
        (void)power_u12_select_locked(TCA9543A_CH_NONE);
        return err;
    }

    esp_err_t probe = power_i2c_probe_locked(I2C_ADDR_HUSB238);
    if (probe != ESP_OK) {
        (void)power_u12_select_locked(TCA9543A_CH_NONE);
        out->present = false;
        return ESP_ERR_NOT_FOUND;
    }

    uint8_t reg_addr = 0x00;
    uint8_t regs[3] = {0};
    err = i2c_master_transmit_receive(s_dev_u7, &reg_addr, 1, regs, 3, BOARD_I2C_TIMEOUT_MS);

    /* Always deselect U12 ch0 before returning */
    esp_err_t desel_err = power_u12_select_locked(TCA9543A_CH_NONE);
    if (err != ESP_OK) {
        return err;
    }
    if (desel_err != ESP_OK) {
        return desel_err;
    }

    out->present        = true;
    out->raw_status0    = regs[0];
    out->raw_status1    = regs[1];
    out->raw_src_pdo_5v = regs[2];

    /* PD_STATUS0 (0x00): [7:4] PD_SRC_VOLTAGE, [3:0] PD_SRC_CURRENT */
    out->pd_src_voltage_code = (regs[0] >> 4) & 0x0F;
    out->pd_src_voltage_mv   = (out->pd_src_voltage_code < 8) ? k_husb_volt_mv[out->pd_src_voltage_code] : 0;
    out->pd_src_current_ma   = k_husb_curr_ma[regs[0] & 0x0F];

    /* PD_STATUS1 (0x01): [7] CC_DIR, [6] ATTACH, [5:3] PD_RESPONSE, [2] 5V_VOLTAGE, [1:0] 5V_CURRENT */
    out->cc_dir          = (regs[1] >> 7) & 0x01;
    out->attach          = ((regs[1] >> 6) & 0x01) != 0;
    out->pd_response     = (regs[1] >> 3) & 0x07;
    out->v5_voltage      = ((regs[1] >> 2) & 0x01) != 0;
    out->v5_current_code = regs[1] & 0x03;
    switch (out->v5_current_code) {
    case 1: out->v5_current_ma = 1500; break;
    case 2: out->v5_current_ma = 2400; break;
    case 3: out->v5_current_ma = 3000; break;
    default: out->v5_current_ma = 500; break;
    }

    /* SRC_PDO_5V (0x02): [7] SRC_5V_DETECT, [3:0] SRC_5V_CURRENT */
    out->src_5v_detect     = ((regs[2] >> 7) & 0x01) != 0;
    out->src_5v_current_ma = k_husb_curr_ma[regs[2] & 0x0F];

    /* Qualification rules (SPEC.md Section 3.4):
     *   - Explicit 5V PD contract >= 1.5 A, OR
     *   - Non-PD Type-C advertisement >= 1.5 A (and never > 5 V PD) */
    out->pd_qualified_5v_1500 =
        (out->pd_src_voltage_code == 1) && (out->pd_src_current_ma >= 1500);
    out->typec_qualified_5v_1500 =
        out->attach && (out->v5_current_code >= 1) && (out->pd_src_voltage_code <= 1);
    out->usb_qualified = out->pd_qualified_5v_1500 || out->typec_qualified_5v_1500;

    return ESP_OK;
}

void power_print_husb238(const husb238_status_t *st)
{
    if (!st->present) {
        printf("  U7 (HUSB238 @ 0x08): NOT PRESENT / UNATTACHED\n");
        return;
    }
    printf("  U7 (HUSB238 @ 0x08): raw=[0x%02X, 0x%02X, 0x%02X]\n",
           st->raw_status0, st->raw_status1, st->raw_src_pdo_5v);
    printf("    PD_STATUS0: PD_SRC_VOLTAGE=%u mV (code=%u), PD_SRC_CURRENT=%u mA\n",
           st->pd_src_voltage_mv, st->pd_src_voltage_code, st->pd_src_current_ma);
    printf("    PD_STATUS1: ATTACH=%d, CC_DIR=CC%u, PD_RESPONSE=%s (%u), 5V_VOLTAGE=%d, 5V_CURRENT=%s\n",
           st->attach ? 1 : 0, st->cc_dir ? 2 : 1,
           husb_pd_resp_str(st->pd_response), st->pd_response,
           st->v5_voltage ? 1 : 0, husb_5v_curr_str(st->v5_current_code));
    printf("    SRC_PDO_5V: DETECT=%d, MAX_CURRENT=%u mA\n",
           st->src_5v_detect ? 1 : 0, st->src_5v_current_ma);
    if (st->pd_src_voltage_code > 1) {
        printf("    [WARN] Unexpected PD voltage > 5 V detected (%u mV)! Board must remain 5 V only.\n",
               st->pd_src_voltage_mv);
    }
    printf("    USB qualification: %s (PD_5V_1.5A=%d, TypeC_1.5A=%d)\n",
           st->usb_qualified ? "QUALIFIED (>=1.5A)" : "UNQUALIFIED (<1.5A)",
           st->pd_qualified_5v_1500 ? 1 : 0,
           st->typec_qualified_5v_1500 ? 1 : 0);
}

bool power_is_poe_selected(void) { return gpio_get_level(PIN_POE_SELECTED) != 0; }
bool power_is_qualified(void)    { return s_power_qualified; }
bool power_is_per_enabled(void)  { return s_per_enabled; }
bool power_is_per_forced(void)   { return s_per_forced; }
uint32_t power_get_shed_count(void) { return s_shed_count; }

esp_err_t power_per_enable(bool force)
{
    if (!s_power_qualified && !force) {
        printf("[ERROR] Power source is NOT qualified for PER_3V3 (use 'power per on --force' for bench override)\n");
        return ESP_ERR_INVALID_STATE;
    }

    if (force && !s_power_qualified) {
        printf("[WARN] BENCH-ONLY OVERRIDE: forcing PER_3V3 ON on unqualified USB power!\n");
        printf("[WARN] Monitor USB connector current closely to avoid overcurrent or brownout.\n");
        s_per_forced = true;
    } else {
        s_per_forced = false;
    }

    if (!s_per_enabled) {
        gpio_set_level(PIN_PER_EN, 1);
        vTaskDelay(pdMS_TO_TICKS(BOARD_PER_RAIL_SETTLE_MS));
        s_per_enabled = true;
    }
    return ESP_OK;
}

void power_per_disable(void)
{
    /* 1. Teardown SPI/Eth/RF drivers before cutting PER_3V3 */
    for (int i = 0; i < s_teardown_cb_count; i++) {
        if (s_teardown_cbs[i]) {
            s_teardown_cbs[i]();
        }
    }

    /* 2. Deselect U12 (0x00) so neither ch0 nor ch1 stays bridged */
    if (s_i2c_ready && power_i2c_lock(100)) {
        (void)power_u12_select_locked(TCA9543A_CH_NONE);
        power_i2c_unlock();
    }

    /* 3. Return all peripheral GPIOs to Hi-Z to prevent back-powering */
    set_peripheral_gpios_hiz();

    /* 4. Deassert PER_EN */
    gpio_set_level(PIN_PER_EN, 0);
    s_per_enabled = false;
    s_per_forced = false;
}

static void power_watchdog_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500)); /* 2 Hz polling */
        if (!s_i2c_ready) {
            continue;
        }
        if (!power_i2c_lock(100)) {
            continue;
        }

        bool poe = power_is_poe_selected();
        uint8_t u10_val = 0xFF;
        esp_err_t u10_err = power_u10_read_locked(&u10_val);

        husb238_status_t husb;
        esp_err_t u7_err = power_husb238_read_locked(&husb);
        bool usb_attached = (u7_err == ESP_OK && husb.present);
        bool usb_qual = (usb_attached && husb.usb_qualified);

        s_power_qualified = poe || usb_qual;

        /* Maintain U10 live according to USB qualification even while PoE is active,
         * unless the operator manually set a bench tier with `power tier`. */
        if (!s_manual_u10_tier && u10_err == ESP_OK) {
            if (usb_qual) {
                if (!poe && s_per_enabled && !s_per_forced && u10_val == ADG728_TIER_DEFAULT) {
                    /* U10 unexpectedly cleared to 0x00 while running on USB -> U11 TPS3808 VBUS drop! */
                    power_i2c_unlock();
                    s_shed_count++;
                    printf("\n[WARN] POWER_SHED: U10 reset to 0x00 on USB (TPS3808 VBUS < 4.09 V)!\n");
                    fflush(stdout);
                    power_per_disable();
                    continue;
                }
                if (u10_val != ADG728_TIER_USB1500) {
                    (void)power_u10_write_verify_locked(ADG728_TIER_USB1500);
                }
            } else {
                if (u10_val != ADG728_TIER_DEFAULT) {
                    (void)power_u10_write_verify_locked(ADG728_TIER_DEFAULT);
                }
            }
        }

        power_i2c_unlock();

        /* Shed PER_3V3 immediately if PoE drops while USB is unqualified */
        if (s_per_enabled && !s_per_forced && !s_power_qualified) {
            s_shed_count++;
            printf("\n[WARN] POWER_SHED: power source no longer qualified (poe=%d, usb_qual=%d)!\n",
                   poe ? 1 : 0, usb_qual ? 1 : 0);
            fflush(stdout);
            power_per_disable();
        }
    }
}

static void ensure_watchdog_started(void)
{
    if (s_watchdog_task == NULL) {
        xTaskCreate(power_watchdog_task, "pwr_wdog", 4096, NULL, 4, &s_watchdog_task);
    }
}

stage_result_t stage_power_run(void)
{
    s_manual_u10_tier = false;

    /* 1. Init host I2C at 100 kHz */
    esp_err_t err = power_i2c_init();
    if (err != ESP_OK) {
        bringup_print_verdict(2, "power", STAGE_FAIL, "host I2C init failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    if (!power_i2c_lock(1000)) {
        bringup_print_verdict(2, "power", STAGE_FAIL, "I2C mutex timeout");
        return STAGE_FAIL;
    }

    /* 2. Probe U10 (0x4C) and U12 (0x70) */
    esp_err_t err_u10 = power_i2c_probe_locked(I2C_ADDR_ADG728);
    esp_err_t err_u12 = power_i2c_probe_locked(I2C_ADDR_TCA9543A);
    printf("Host I2C probe (100 kHz, GPIO4/GPIO5): U10(0x4C)=%s, U12(0x70)=%s\n",
           (err_u10 == ESP_OK) ? "ACK" : esp_err_to_name(err_u10),
           (err_u12 == ESP_OK) ? "ACK" : esp_err_to_name(err_u12));

    if (err_u10 != ESP_OK || err_u12 != ESP_OK) {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL,
                              "host I2C probe failed (u10=%s, u12=%s)",
                              esp_err_to_name(err_u10), esp_err_to_name(err_u12));
        return STAGE_FAIL;
    }

    /* 3. Reset U12 via GPIO8 (20 us LOW -> HIGH -> 1 ms) and verify readback == 0x00 */
    uint8_t u12_post = 0xFF;
    err = power_u12_reset_locked(&u12_post);
    printf("U12 (TCA9543A) GPIO8 reset -> readback=0x%02X (%s)\n",
           u12_post, (err == ESP_OK) ? "OK" : "FAIL");
    if (err != ESP_OK) {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL,
                              "U12 reset readback=0x%02X (expected 0x00)", u12_post);
        return STAGE_FAIL;
    }

    /* 4. Read POE_SELECTED (GPIO19) */
    bool poe = power_is_poe_selected();
    printf("U3 (TPS2116) POE_SELECTED (GPIO19) = %d -> active input: %s\n",
           poe ? 1 : 0, poe ? "POE (VIN1)" : "USB (VIN2)");

    /* 5. Select U12 ch0 (0x01), probe & decode U7 (HUSB238 @ 0x08), deselect to 0x00 */
    husb238_status_t husb;
    err = power_husb238_read_locked(&husb);
    if (err == ESP_OK && husb.present) {
        power_print_husb238(&husb);
    } else if (err == ESP_ERR_NOT_FOUND && poe) {
        printf("  U7 (HUSB238 @ 0x08): NACK -> USB=UNATTACHED (PoE-only, normal)\n");
    } else if (err == ESP_ERR_NOT_FOUND && !poe) {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL,
                              "U7 (0x08) NACK while powered by USB-C (POE_SELECTED=0)");
        return STAGE_FAIL;
    } else {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL,
                              "U12 ch0 / U7 read error: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    /* Verify U12 returned cleanly to 0x00 */
    uint8_t u12_after = 0xFF;
    if (power_u12_read_locked(&u12_after) != ESP_OK || (u12_after & 0x03) != 0x00) {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL,
                              "U12 deselect failed (readback=0x%02X)", u12_after);
        return STAGE_FAIL;
    }

    /* 6. Test U10 (ADG728 @ 0x4C) write/readback */
    uint8_t u10_init = 0xFF;
    if (power_u10_read_locked(&u10_init) != ESP_OK) {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL, "U10 initial read failed");
        return STAGE_FAIL;
    }
    printf("U10 (ADG728 @ 0x4C) initial reg=0x%02X\n", u10_init);

    uint8_t u10_target = ADG728_TIER_DEFAULT;
    if (husb.present && husb.usb_qualified) {
        u10_target = ADG728_TIER_USB1500;
        err = power_u10_write_verify_locked(u10_target);
        printf("  USB qualified >= 1.5 A -> U10 set to 0x%02X (%s)\n",
               u10_target, (err == ESP_OK) ? "VERIFIED" : "FAIL");
    } else if (!husb.present && poe) {
        /* PoE-only: verify U10 latches bits safely (0x00 -> 0x01 -> 0x00) */
        err = power_u10_write_verify_locked(ADG728_TIER_DEFAULT);
        if (err == ESP_OK) {
            err = power_u10_write_verify_locked(ADG728_TIER_USB500);
        }
        if (err == ESP_OK) {
            err = power_u10_write_verify_locked(ADG728_TIER_DEFAULT);
        }
        u10_target = ADG728_TIER_DEFAULT;
        printf("  PoE-only -> U10 latch test (0x00->0x01->0x00): %s\n",
               (err == ESP_OK) ? "VERIFIED" : "FAIL");
    } else {
        u10_target = ADG728_TIER_DEFAULT;
        err = power_u10_write_verify_locked(u10_target);
        printf("  USB unqualified -> U10 kept at 0x%02X (%s)\n",
               u10_target, (err == ESP_OK) ? "VERIFIED" : "FAIL");
    }

    if (err != ESP_OK) {
        power_i2c_unlock();
        bringup_print_verdict(2, "power", STAGE_FAIL, "U10 write/readback mismatch");
        return STAGE_FAIL;
    }

    s_power_qualified = poe || (husb.present && husb.usb_qualified);
    power_i2c_unlock();

    ensure_watchdog_started();

    /* 7. Evaluate power qualification gate */
    if (!s_power_qualified) {
        printf("Power NOT qualified for PER_3V3 (POE=0, USB < 1.5 A). Keeping PER_3V3 OFF and radios OFF.\n");
        bringup_print_verdict(2, "power", STAGE_SKIP,
                              "unqualified power (src=USB_DEFAULT, u10=0x00, per_3v3=OFF)");
        return STAGE_SKIP;
    }

    err = power_per_enable(false);
    if (err != ESP_OK) {
        bringup_print_verdict(2, "power", STAGE_FAIL, "PER_3V3 enable failed");
        return STAGE_FAIL;
    }

    printf("PER_3V3=ON (verify 3.3 V on J5.2, 5.0 V on J5.3)\n");
    const char *src_str = poe ? (husb.present ? "POE+USB" : "POE")
                              : (husb.pd_qualified_5v_1500 ? "USB_PD" : "USB_TYPEC");
    bringup_print_verdict(2, "power", STAGE_PASS,
                          "src=%s, u10=0x%02X, u12=0x00, per_3v3=ON",
                          src_str, u10_target);
    return STAGE_PASS;
}

int power_cmd_tier(int tier)
{
    uint8_t val;
    if (tier == 0) {
        val = ADG728_TIER_DEFAULT;
    } else if (tier == 1) {
        val = ADG728_TIER_USB500;
    } else if (tier == 3) {
        val = ADG728_TIER_USB1500;
    } else {
        printf("Usage: power tier <0|1|3>\n");
        return 1;
    }

    if (power_i2c_init() != ESP_OK || !power_i2c_lock(500)) {
        printf("[ERROR] Host I2C unavailable\n");
        return 1;
    }

    s_manual_u10_tier = true;
    esp_err_t err = power_u10_write_verify_locked(val);
    uint8_t rb = 0xFF;
    (void)power_u10_read_locked(&rb);
    power_i2c_unlock();

    if (err == ESP_OK) {
        printf("U10 (ADG728) set to 0x%02X (readback=0x%02X) [OK] (auto-tier paused until next 'power' run)\n",
               val, rb);
        return 0;
    }
    printf("[ERROR] U10 write 0x%02X failed (readback=0x%02X, err=%s)\n",
           val, rb, esp_err_to_name(err));
    return 1;
}

int power_cmd_per(bool enable, bool force)
{
    if (!enable) {
        power_per_disable();
        printf("PER_3V3=OFF (U12=0x00, peripheral GPIOs Hi-Z, PER_EN=0)\n");
        return 0;
    }

    if (power_i2c_init() != ESP_OK) {
        printf("[WARN] Host I2C init failed before PER enable\n");
    }
    esp_err_t err = power_per_enable(force);
    if (err != ESP_OK) {
        return 1;
    }
    printf("PER_3V3=ON (verify 3.3 V on J5.2, 5.0 V on J5.3)%s\n",
           s_per_forced ? " [FORCED]" : "");
    return 0;
}

int power_cmd_watch(int seconds)
{
    if (seconds <= 0) {
        seconds = 10;
    }
    if (power_i2c_init() != ESP_OK) {
        printf("[ERROR] Host I2C init failed\n");
        return 1;
    }

    printf("Watching power status at 5 Hz for %d s (hot-swap PoE / USB-C to observe handover)...\n", seconds);
    printf("  t_ms   | POE | PER | U10  | U7_ATT | PD_V(mV) | PD_I(mA) | 5V_CURR | QUAL\n");
    fflush(stdout);

    int64_t start_us = esp_timer_get_time();
    int samples = seconds * 5;
    for (int i = 0; i < samples; i++) {
        bool poe = power_is_poe_selected();
        uint8_t u10 = 0xFF;
        husb238_status_t husb = {0};

        if (power_i2c_lock(100)) {
            (void)power_u10_read_locked(&u10);
            (void)power_husb238_read_locked(&husb);
            power_i2c_unlock();
        }

        int64_t dt_ms = (esp_timer_get_time() - start_us) / 1000;
        printf("  %6lld |  %d  |  %d  | 0x%02X |   %d    |  %5u   |  %5u   | %-7s |  %d\n",
               (long long)dt_ms,
               poe ? 1 : 0,
               s_per_enabled ? 1 : 0,
               u10,
               husb.present ? (husb.attach ? 1 : 0) : 0,
               husb.present ? husb.pd_src_voltage_mv : 0,
               husb.present ? husb.pd_src_current_ma : 0,
               husb.present ? husb_5v_curr_str(husb.v5_current_code) : "UNATT",
               (poe || (husb.present && husb.usb_qualified)) ? 1 : 0);
        fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    return 0;
}

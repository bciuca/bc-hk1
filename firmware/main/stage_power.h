#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "bringup_common.h"

typedef struct {
    bool present;
    uint8_t raw_status0;
    uint8_t raw_status1;
    uint8_t raw_src_pdo_5v;

    /* Decoded PD_STATUS0 (0x00) */
    uint8_t pd_src_voltage_code; /* 0=unattached, 1=5V, 2=9V, 3=12V, 4=15V, 5=18V, 6=20V */
    uint16_t pd_src_voltage_mv;
    uint16_t pd_src_current_ma;

    /* Decoded PD_STATUS1 (0x01) */
    uint8_t cc_dir;              /* 0=CC1, 1=CC2 */
    bool attach;
    uint8_t pd_response;         /* 0=none, 1=success, 3=invalid, 4=unsupported, 5=tx_fail */
    bool v5_voltage;
    uint8_t v5_current_code;     /* 0=Default, 1=1.5A, 2=2.4A, 3=3.0A */
    uint16_t v5_current_ma;

    /* Decoded SRC_PDO_5V (0x02) */
    bool src_5v_detect;
    uint16_t src_5v_current_ma;

    /* Qualification verdicts */
    bool pd_qualified_5v_1500;
    bool typec_qualified_5v_1500;
    bool usb_qualified;
} husb238_status_t;

typedef void (*power_per_teardown_cb_t)(void);

/* Must be the very first call in app_main() */
void power_init_safe_cold_boot(void);
bool power_was_per_en_low_at_boot(void);

/* Register callbacks invoked before PER_3V3 is turned OFF (SPI/Eth/RF teardown) */
void power_register_per_teardown_cb(power_per_teardown_cb_t cb);

/* Host I2C bus initialization & mutex locking (used by Stage 2, Stage 7, Stage 8) */
esp_err_t power_i2c_init(void);
bool power_i2c_is_initialized(void);
bool power_i2c_lock(uint32_t timeout_ms);
void power_i2c_unlock(void);
i2c_master_bus_handle_t power_i2c_get_bus(void);

/* Low-level I2C device operations (caller must NOT hold lock unless using _locked variants) */
esp_err_t power_i2c_probe_locked(uint8_t addr_7bit);
esp_err_t power_u10_read_locked(uint8_t *val);
esp_err_t power_u10_write_verify_locked(uint8_t val);
esp_err_t power_u12_read_locked(uint8_t *val);
esp_err_t power_u12_select_locked(uint8_t ch_mask);
esp_err_t power_u12_reset_locked(uint8_t *post_reset_val);
esp_err_t power_husb238_read_locked(husb238_status_t *out);

/* Power state & control */
bool power_is_poe_selected(void);
bool power_is_qualified(void);
bool power_is_per_enabled(void);
bool power_is_per_forced(void);
uint32_t power_get_shed_count(void);

esp_err_t power_per_enable(bool force);
void power_per_disable(void);
void power_print_husb238(const husb238_status_t *st);

/* Stage 2 runner & CLI subcommands */
stage_result_t stage_power_run(void);
int power_cmd_tier(int tier);
int power_cmd_per(bool enable, bool force);
int power_cmd_watch(int seconds);

#include "stage_qwiic.h"
#include "stage_power.h"
#include "board_pins.h"

#include <stdio.h>
#include <string.h>
#include "driver/i2c_master.h"

stage_result_t stage_qwiic_run(int expect_addr)
{
    if (!power_is_per_enabled()) {
        bringup_print_verdict(7, "qwiic", STAGE_SKIP, "unqualified power (PER_3V3 is OFF)");
        return STAGE_SKIP;
    }
    if (power_i2c_init() != ESP_OK) {
        bringup_print_verdict(7, "qwiic", STAGE_FAIL, "host I2C not initialized");
        return STAGE_FAIL;
    }
    if (!power_i2c_lock(1000)) {
        bringup_print_verdict(7, "qwiic", STAGE_FAIL, "I2C mutex timeout");
        return STAGE_FAIL;
    }

    /* 1. Ensure U12 ch0 is OFF, then select ch1 (0x02) and verify readback */
    esp_err_t err = power_u12_select_locked(TCA9543A_CH_NONE);
    if (err == ESP_OK) {
        err = power_u12_select_locked(TCA9543A_CH_QWIIC);
    }
    if (err != ESP_OK) {
        (void)power_u12_select_locked(TCA9543A_CH_NONE);
        power_i2c_unlock();
        bringup_print_verdict(7, "qwiic", STAGE_FAIL,
                              "U12 select ch1 (0x02) failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }
    printf("U12 (TCA9543A) ch1 selected (0x02 verified) -> scanning J7/J8 Qwiic bus...\n");

    /* 2. Isolation check: 0x08 (HUSB238) should NACK on ch1; host U10 (0x4C) must ACK */
    esp_err_t iso_08 = power_i2c_probe_locked(I2C_ADDR_HUSB238);
    if (iso_08 == ESP_OK && expect_addr != I2C_ADDR_HUSB238) {
        printf("  [WARN] Address 0x08 ACKed on ch1! Verify U12 isolates PD_SDA/PD_SCL from QWIIC_SDA/QWIIC_SCL.\n");
    } else if (iso_08 == ESP_ERR_TIMEOUT) {
        (void)power_u12_select_locked(TCA9543A_CH_NONE);
        power_i2c_unlock();
        bringup_print_verdict(7, "qwiic", STAGE_FAIL,
                              "I2C timeout on Qwiic ch1 (check R49/R50 pull-ups or stuck SDA/SCL)");
        return STAGE_FAIL;
    } else {
        printf("  Isolation check: 0x08 NACKed on ch1 [OK]\n");
    }

    esp_err_t host_u10 = power_i2c_probe_locked(I2C_ADDR_ADG728);
    if (host_u10 != ESP_OK) {
        (void)power_u12_select_locked(TCA9543A_CH_NONE);
        power_i2c_unlock();
        bringup_print_verdict(7, "qwiic", STAGE_FAIL,
                              "host U10 (0x4C) unreachable while ch1 selected: %s",
                              esp_err_to_name(host_u10));
        return STAGE_FAIL;
    }

    /* 3. Scan 7-bit addresses 0x08..0x77 (skipping reserved 0x4C and 0x70) */
    uint8_t found[112];
    int found_count = 0;
    int timeout_count = 0;
    bool expect_found = (expect_addr < 0);

    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        if (addr == I2C_ADDR_ADG728 || addr == I2C_ADDR_TCA9543A) {
            continue;
        }
        esp_err_t p = power_i2c_probe_locked(addr);
        if (p == ESP_OK) {
            found[found_count++] = addr;
            if ((int)addr == expect_addr) {
                expect_found = true;
            }
        } else if (p == ESP_ERR_TIMEOUT) {
            timeout_count++;
        }
    }

    if (found_count == 0) {
        printf("  Qwiic scan (0x08..0x77): 0 device(s) found (sockets empty)\n");
    } else {
        printf("  Qwiic scan (0x08..0x77): %d device(s) found:", found_count);
        for (int i = 0; i < found_count; i++) {
            printf(" 0x%02X", found[i]);
        }
        printf("\n");
    }

    /* 4. GPIO8 reset recovery check -> U12 must read 0x00 and U10 (0x4C) must ACK */
    uint8_t u12_post = 0xFF;
    esp_err_t rst_err = power_u12_reset_locked(&u12_post);
    esp_err_t u10_post = power_i2c_probe_locked(I2C_ADDR_ADG728);
    printf("  GPIO8 reset recovery: U12=0x%02X (%s), U10(0x4C)=%s\n",
           u12_post, (rst_err == ESP_OK) ? "OK" : "FAIL",
           (u10_post == ESP_OK) ? "ACK" : esp_err_to_name(u10_post));

    /* 5. Ensure U12 stays deselected (0x00) */
    (void)power_u12_select_locked(TCA9543A_CH_NONE);
    power_i2c_unlock();

    if (timeout_count > 0) {
        bringup_print_verdict(7, "qwiic", STAGE_FAIL,
                              "%d I2C bus timeout(s) on ch1 (stuck SDA/SCL or missing R49/R50)",
                              timeout_count);
        return STAGE_FAIL;
    }
    if (rst_err != ESP_OK || u10_post != ESP_OK) {
        bringup_print_verdict(7, "qwiic", STAGE_FAIL,
                              "GPIO8 reset recovery failed (u12=0x%02X, u10=%s)",
                              u12_post, esp_err_to_name(u10_post));
        return STAGE_FAIL;
    }
    if (!expect_found) {
        bringup_print_verdict(7, "qwiic", STAGE_FAIL,
                              "expected Qwiic device 0x%02X not found (found=%d)",
                              expect_addr, found_count);
        return STAGE_FAIL;
    }

    bringup_print_verdict(7, "qwiic", STAGE_PASS,
                          "ch1=OK, isolation=OK, devices=%d, reset_recovery=OK", found_count);
    return STAGE_PASS;
}

int qwiic_cmd_reset(void)
{
    if (power_i2c_init() != ESP_OK || !power_i2c_lock(500)) {
        printf("[ERROR] Host I2C unavailable.\n");
        return 1;
    }
    uint8_t u12_post = 0xFF;
    esp_err_t rst_err = power_u12_reset_locked(&u12_post);
    esp_err_t u10_err = power_i2c_probe_locked(I2C_ADDR_ADG728);
    power_i2c_unlock();

    printf("GPIO8 MUX_RESET_N pulse -> U12=0x%02X (%s), U10(0x4C)=%s\n",
           u12_post, (rst_err == ESP_OK) ? "OK" : "FAIL",
           (u10_err == ESP_OK) ? "ACK" : esp_err_to_name(u10_err));
    return (rst_err == ESP_OK && u10_err == ESP_OK) ? 0 : 1;
}

int qwiic_cmd_read(uint8_t addr, uint8_t reg, int len)
{
    if (!power_is_per_enabled()) {
        printf("[ERROR] PER_3V3 is OFF; run 'power' first.\n");
        return 1;
    }
    if (len <= 0 || len > 64) {
        printf("[ERROR] Length must be 1..64 bytes.\n");
        return 1;
    }
    if (addr == I2C_ADDR_ADG728 || addr == I2C_ADDR_TCA9543A) {
        printf("[ERROR] Address 0x%02X is reserved for onboard host I2C.\n", addr);
        return 1;
    }
    if (!power_i2c_lock(500)) {
        printf("[ERROR] I2C mutex timeout.\n");
        return 1;
    }

    esp_err_t err = power_u12_select_locked(TCA9543A_CH_QWIIC);
    uint8_t buf[64] = {0};
    if (err == ESP_OK) {
        i2c_device_config_t dcfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addr,
            .scl_speed_hz = BOARD_I2C_FREQ_HZ,
        };
        i2c_master_dev_handle_t dev = NULL;
        err = i2c_master_bus_add_device(power_i2c_get_bus(), &dcfg, &dev);
        if (err == ESP_OK) {
            err = i2c_master_transmit_receive(dev, &reg, 1, buf, (size_t)len, BOARD_I2C_TIMEOUT_MS);
            i2c_master_bus_rm_device(dev);
        }
    }
    (void)power_u12_select_locked(TCA9543A_CH_NONE);
    power_i2c_unlock();

    if (err != ESP_OK) {
        printf("[ERROR] Qwiic read 0x%02X reg 0x%02X failed: %s\n", addr, reg, esp_err_to_name(err));
        return 1;
    }

    printf("Qwiic [0x%02X] reg 0x%02X (%d bytes):", addr, reg, len);
    for (int i = 0; i < len; i++) {
        printf(" %02X", buf[i]);
    }
    printf("\n");
    return 0;
}

int qwiic_cmd_write(uint8_t addr, uint8_t reg, const uint8_t *data, int len)
{
    if (!power_is_per_enabled()) {
        printf("[ERROR] PER_3V3 is OFF; run 'power' first.\n");
        return 1;
    }
    if (len <= 0 || len > 32 || data == NULL) {
        printf("[ERROR] Write payload must be 1..32 bytes.\n");
        return 1;
    }
    if (addr == I2C_ADDR_ADG728 || addr == I2C_ADDR_TCA9543A) {
        printf("[ERROR] Address 0x%02X is reserved for onboard host I2C.\n", addr);
        return 1;
    }
    if (!power_i2c_lock(500)) {
        printf("[ERROR] I2C mutex timeout.\n");
        return 1;
    }

    uint8_t tx[33];
    tx[0] = reg;
    memcpy(&tx[1], data, (size_t)len);

    esp_err_t err = power_u12_select_locked(TCA9543A_CH_QWIIC);
    if (err == ESP_OK) {
        i2c_device_config_t dcfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addr,
            .scl_speed_hz = BOARD_I2C_FREQ_HZ,
        };
        i2c_master_dev_handle_t dev = NULL;
        err = i2c_master_bus_add_device(power_i2c_get_bus(), &dcfg, &dev);
        if (err == ESP_OK) {
            err = i2c_master_transmit(dev, tx, (size_t)len + 1, BOARD_I2C_TIMEOUT_MS);
            i2c_master_bus_rm_device(dev);
        }
    }
    (void)power_u12_select_locked(TCA9543A_CH_NONE);
    power_i2c_unlock();

    if (err != ESP_OK) {
        printf("[ERROR] Qwiic write 0x%02X reg 0x%02X failed: %s\n", addr, reg, esp_err_to_name(err));
        return 1;
    }

    printf("Qwiic [0x%02X] wrote %d byte(s) to reg 0x%02X [OK]\n", addr, len, reg);
    return 0;
}

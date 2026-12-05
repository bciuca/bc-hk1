#include "stage_rf.h"
#include "stage_eth.h"
#include "stage_power.h"
#include "board_pins.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

/* CC1101 SPI header flags */
#define CC_WRITE_SINGLE  0x00
#define CC_WRITE_BURST   0x40
#define CC_READ_SINGLE   0x80
#define CC_READ_BURST    0xC0

/* CC1101 Configuration Registers */
#define CC_IOCFG2        0x00
#define CC_IOCFG1        0x01
#define CC_IOCFG0        0x02
#define CC_FIFOTHR       0x03
#define CC_SYNC1         0x04
#define CC_SYNC0         0x05
#define CC_PKTLEN        0x06
#define CC_PKTCTRL1      0x07
#define CC_PKTCTRL0      0x08
#define CC_ADDR          0x09
#define CC_CHANNR        0x0A
#define CC_FSCTRL1       0x0B
#define CC_FSCTRL0       0x0C
#define CC_FREQ2         0x0D
#define CC_FREQ1         0x0E
#define CC_FREQ0         0x0F
#define CC_MDMCFG4       0x10
#define CC_MDMCFG3       0x11
#define CC_MDMCFG2       0x12
#define CC_MDMCFG1       0x13
#define CC_MDMCFG0       0x14
#define CC_DEVIATN       0x15
#define CC_MCSM2         0x16
#define CC_MCSM1         0x17
#define CC_MCSM0         0x18
#define CC_FOCCFG        0x19
#define CC_BSCFG         0x1A
#define CC_AGCCTRL2      0x1B
#define CC_AGCCTRL1      0x1C
#define CC_AGCCTRL0      0x1D
#define CC_WORCTRL       0x20
#define CC_FREND1        0x21
#define CC_FREND0        0x22
#define CC_FSCAL3        0x23
#define CC_FSCAL2        0x24
#define CC_FSCAL1        0x25
#define CC_FSCAL0        0x26
#define CC_TEST2         0x2C
#define CC_TEST1         0x2D
#define CC_TEST0         0x2E

/* CC1101 Command Strobes */
#define CC_SRES          0x30
#define CC_SCAL          0x33
#define CC_SRX           0x34
#define CC_STX           0x35
#define CC_SIDLE         0x36
#define CC_SFRX          0x3A
#define CC_SFTX          0x3B
#define CC_SNOP          0x3D

/* CC1101 Status Registers (read with CC_READ_BURST 0xC0) */
#define CC_PARTNUM       0x30
#define CC_VERSION       0x31
#define CC_RSSI          0x34
#define CC_MARCSTATE     0x35
#define CC_TXBYTES       0x3A
#define CC_RXBYTES       0x3B

/* CC1101 PATABLE & FIFOs */
#define CC_PATABLE       0x3E
#define CC_TXFIFO        0x3F
#define CC_RXFIFO        0x3F

#define CC_MARC_IDLE     0x01

static spi_device_handle_t s_rf_spi = NULL;
static SemaphoreHandle_t   s_rf_lock = NULL;
static bool                s_rf_ready = false;

static esp_err_t cc_strobe(uint8_t strobe, uint8_t *status_out)
{
    uint8_t tx = strobe;
    uint8_t rx = 0xFF;
    spi_transaction_t t = {
        .length = 8,
        .tx_buffer = &tx,
        .rx_buffer = &rx,
    };
    esp_err_t err = spi_device_polling_transmit(s_rf_spi, &t);
    if (status_out) {
        *status_out = rx;
    }
    return err;
}

static esp_err_t cc_write_reg(uint8_t addr, uint8_t val)
{
    uint8_t tx[2] = { (uint8_t)(addr | CC_WRITE_SINGLE), val };
    spi_transaction_t t = {
        .length = 16,
        .tx_buffer = tx,
    };
    return spi_device_polling_transmit(s_rf_spi, &t);
}

static esp_err_t cc_read_reg(uint8_t addr, uint8_t *val)
{
    uint8_t tx[2] = { (uint8_t)(addr | CC_READ_SINGLE), 0x00 };
    uint8_t rx[2] = { 0 };
    spi_transaction_t t = {
        .length = 16,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t err = spi_device_polling_transmit(s_rf_spi, &t);
    if (err == ESP_OK && val) {
        *val = rx[1];
    }
    return err;
}

static esp_err_t cc_read_status(uint8_t addr, uint8_t *val)
{
    uint8_t tx[2] = { (uint8_t)(addr | CC_READ_BURST), 0x00 };
    uint8_t rx[2] = { 0 };
    spi_transaction_t t = {
        .length = 16,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t err = spi_device_polling_transmit(s_rf_spi, &t);
    if (err == ESP_OK && val) {
        *val = rx[1];
    }
    return err;
}

static esp_err_t cc_write_burst(uint8_t addr, const uint8_t *buf, size_t len)
{
    if (len > 64) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t tx[65];
    tx[0] = (uint8_t)(addr | CC_WRITE_BURST);
    memcpy(&tx[1], buf, len);
    spi_transaction_t t = {
        .length = (len + 1) * 8,
        .tx_buffer = tx,
    };
    return spi_device_polling_transmit(s_rf_spi, &t);
}

static esp_err_t cc_read_burst(uint8_t addr, uint8_t *buf, size_t len)
{
    if (len > 64) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t tx[65] = {0};
    uint8_t rx[65] = {0};
    tx[0] = (uint8_t)(addr | CC_READ_BURST);
    spi_transaction_t t = {
        .length = (len + 1) * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t err = spi_device_polling_transmit(s_rf_spi, &t);
    if (err == ESP_OK) {
        memcpy(buf, &rx[1], len);
    }
    return err;
}

/* TI CC1101 power-on reset sequence (CS pulse + SRES + wait CHIP_RDYn == 0 within 10 ms) */
static esp_err_t cc_reset(void)
{
    esp_err_t err = spi_device_acquire_bus(s_rf_spi, portMAX_DELAY);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t st = 0xFF;
    (void)cc_strobe(CC_SNOP, &st);
    esp_rom_delay_us(50);
    err = cc_strobe(CC_SRES, &st);
    if (err == ESP_OK) {
        int64_t deadline = esp_timer_get_time() + 10000; /* 10 ms */
        err = ESP_ERR_TIMEOUT;
        while (esp_timer_get_time() < deadline) {
            esp_rom_delay_us(200);
            if (cc_strobe(CC_SNOP, &st) == ESP_OK && (st & 0x80) == 0) {
                err = ESP_OK;
                break;
            }
        }
    }

    spi_device_release_bus(s_rf_spi);
    return err;
}

static uint8_t dbm_to_patable_915(int dbm)
{
    if (dbm >= 10)  return 0xC0; /* +10 dBm */
    if (dbm >= 7)   return 0xCB; /* +7 dBm  */
    if (dbm >= 5)   return 0x84; /* +5 dBm  */
    if (dbm >= 0)   return 0x8E; /*  0 dBm  */
    if (dbm >= -10) return 0x27; /* -10 dBm */
    if (dbm >= -15) return 0x1E; /* -15 dBm */
    if (dbm >= -20) return 0x0E; /* -20 dBm */
    return 0x03;                 /* -30 dBm */
}

static float rssi_raw_to_dbm(uint8_t raw)
{
    int8_t s = (int8_t)raw;
    return ((float)s / 2.0f) - 74.0f;
}

/* Baseline 915.000 MHz, 26 MHz XOSC, 2-FSK, 38.4 kbps, CRC on, variable packet length */
static esp_err_t cc_apply_915_profile(int tx_dbm)
{
    static const struct { uint8_t reg; uint8_t val; } k_cfg[] = {
        { CC_IOCFG2,   0x2E }, /* Hi-Z */
        { CC_IOCFG0,   0x06 }, /* Asserts on sync word, deasserts at end of packet */
        { CC_FIFOTHR,  0x47 },
        { CC_SYNC1,    0xD3 },
        { CC_SYNC0,    0x91 },
        { CC_PKTLEN,   0x3D }, /* Max 61 bytes */
        { CC_PKTCTRL1, 0x04 }, /* Append 2 status bytes (RSSI + LQI/CRC) */
        { CC_PKTCTRL0, 0x05 }, /* CRC enabled, variable packet length */
        { CC_ADDR,     0x00 },
        { CC_CHANNR,   0x00 },
        { CC_FSCTRL1,  0x06 },
        { CC_FSCTRL0,  0x00 },
        { CC_FREQ2,    0x23 }, /* 915.000 MHz @ f_XOSC = 26.000 MHz */
        { CC_FREQ1,    0x31 },
        { CC_FREQ0,    0x3B },
        { CC_MDMCFG4,  0xCA }, /* 38.4 kbps, ~100 kHz RX BW */
        { CC_MDMCFG3,  0x83 },
        { CC_MDMCFG2,  0x03 }, /* 2-FSK, 30/32 sync word bits */
        { CC_MDMCFG1,  0x22 },
        { CC_MDMCFG0,  0xF8 },
        { CC_DEVIATN,  0x35 }, /* ~20 kHz deviation */
        { CC_MCSM1,    0x30 }, /* Return to IDLE after RX/TX */
        { CC_MCSM0,    0x18 }, /* Auto-cal when going IDLE->RX/TX */
        { CC_FOCCFG,   0x16 },
        { CC_AGCCTRL2, 0x43 },
        { CC_WORCTRL,  0xFB },
        { CC_FREND1,   0x56 },
        { CC_FREND0,   0x10 }, /* PA power index 0 */
        { CC_FSCAL3,   0xE9 },
        { CC_FSCAL2,   0x2A },
        { CC_FSCAL1,   0x00 },
        { CC_FSCAL0,   0x1F },
        { CC_TEST2,    0x81 },
        { CC_TEST1,    0x35 },
        { CC_TEST0,    0x09 },
    };

    esp_err_t err = cc_strobe(CC_SIDLE, NULL);
    if (err != ESP_OK) {
        return err;
    }
    for (size_t i = 0; i < sizeof(k_cfg) / sizeof(k_cfg[0]); i++) {
        err = cc_write_reg(k_cfg[i].reg, k_cfg[i].val);
        if (err != ESP_OK) {
            return err;
        }
    }
    uint8_t pa = dbm_to_patable_915(tx_dbm);
    return cc_write_reg(CC_PATABLE, pa);
}

static esp_err_t cc_wait_idle(int timeout_ms)
{
    int64_t deadline = esp_timer_get_time() + ((int64_t)timeout_ms * 1000LL);
    while (esp_timer_get_time() < deadline) {
        uint8_t marc = 0xFF;
        if (cc_read_status(CC_MARCSTATE, &marc) == ESP_OK && (marc & 0x1F) == CC_MARC_IDLE) {
            return ESP_OK;
        }
        esp_rom_delay_us(200);
    }
    return ESP_ERR_TIMEOUT;
}

void stage_rf_teardown(void)
{
    if (s_rf_spi != NULL) {
        spi_bus_remove_device(s_rf_spi);
        s_rf_spi = NULL;
        bringup_spi2_release_device_ref();
    }
    s_rf_ready = false;
}

bool stage_rf_is_ready(void) { return s_rf_ready; }

esp_err_t stage_rf_ensure_init(void)
{
    if (!power_is_per_enabled()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_rf_lock == NULL) {
        s_rf_lock = xSemaphoreCreateMutex();
    }
    if (s_rf_spi != NULL) {
        return ESP_OK;
    }

    power_register_per_teardown_cb(stage_rf_teardown);

    esp_err_t err = bringup_spi2_ensure_init();
    if (err != ESP_OK) {
        return err;
    }

    /* Configure GDO0 (GPIO0) and GDO2 (GPIO1) as plain inputs */
    gpio_config_t gdo_cfg = {
        .pin_bit_mask = (1ULL << PIN_RF_GDO0) | (1ULL << PIN_RF_GDO2),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&gdo_cfg);

    spi_device_interface_config_t devcfg = {
        .mode = 0,
        .clock_speed_hz = BOARD_RF_SPI_CLOCK_HZ,
        .spics_io_num = PIN_RF_CS_N,
        .queue_size = 4,
    };
    err = spi_bus_add_device(BOARD_SPI_HOST, &devcfg, &s_rf_spi);
    if (err != ESP_OK) {
        return err;
    }
    bringup_spi2_acquire_device_ref();
    return ESP_OK;
}

esp_err_t stage_rf_read_id(uint8_t *partnum, uint8_t *version)
{
    if (s_rf_spi == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_rf_lock, portMAX_DELAY);
    esp_err_t e1 = cc_read_status(CC_PARTNUM, partnum);
    esp_err_t e2 = cc_read_status(CC_VERSION, version);
    xSemaphoreGive(s_rf_lock);
    return (e1 != ESP_OK) ? e1 : e2;
}

esp_err_t stage_rf_sample_rssi_once(float *rssi_dbm_out)
{
    if (!s_rf_ready || s_rf_spi == NULL || rssi_dbm_out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_rf_lock, portMAX_DELAY);
    esp_err_t err = cc_strobe(CC_SIDLE, NULL);
    if (err == ESP_OK) err = cc_strobe(CC_SFRX, NULL);
    if (err == ESP_OK) err = cc_strobe(CC_SRX, NULL);
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(2));
        uint8_t raw = 0;
        err = cc_read_status(CC_RSSI, &raw);
        if (err == ESP_OK) {
            *rssi_dbm_out = rssi_raw_to_dbm(raw);
        }
    }
    (void)cc_strobe(CC_SIDLE, NULL);
    xSemaphoreGive(s_rf_lock);
    return err;
}

esp_err_t stage_rf_tx_single_packet(uint32_t seq, int dbm)
{
    if (!s_rf_ready || s_rf_spi == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (dbm > 10) {
        dbm = 10;
    }
    char payload[32];
    int plen = snprintf(payload, sizeof(payload), "BCHK1-PING-%04lu", (unsigned long)seq);
    if (plen <= 0 || plen > 60) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t frame[64];
    frame[0] = (uint8_t)plen;
    memcpy(&frame[1], payload, (size_t)plen);

    xSemaphoreTake(s_rf_lock, portMAX_DELAY);
    (void)cc_strobe(CC_SIDLE, NULL);
    (void)cc_strobe(CC_SFTX, NULL);
    (void)cc_write_reg(CC_PATABLE, dbm_to_patable_915(dbm));
    esp_err_t err = cc_write_burst(CC_TXFIFO, frame, (size_t)plen + 1);
    if (err == ESP_OK) {
        err = cc_strobe(CC_STX, NULL);
    }
    if (err == ESP_OK) {
        /* Wait for GDO0 rising edge (sync sent) then falling edge (EOP), or MARCSTATE IDLE */
        int64_t deadline = esp_timer_get_time() + 100000; /* 100 ms */
        bool saw_high = false;
        while (esp_timer_get_time() < deadline) {
            int g0 = gpio_get_level(PIN_RF_GDO0);
            if (g0 == 1) {
                saw_high = true;
            } else if (saw_high && g0 == 0) {
                break;
            }
            uint8_t marc = 0;
            if (cc_read_status(CC_MARCSTATE, &marc) == ESP_OK && (marc & 0x1F) == CC_MARC_IDLE) {
                break;
            }
            esp_rom_delay_us(200);
        }
        err = cc_wait_idle(20);
    }
    (void)cc_strobe(CC_SIDLE, NULL);
    xSemaphoreGive(s_rf_lock);
    return err;
}

stage_result_t stage_rf_run(void)
{
    if (!power_is_per_enabled()) {
        bringup_print_verdict(6, "rf", STAGE_SKIP, "unqualified power (PER_3V3 is OFF)");
        return STAGE_SKIP;
    }

    esp_err_t err = stage_rf_ensure_init();
    if (err != ESP_OK) {
        bringup_print_verdict(6, "rf", STAGE_FAIL, "SPI2/CC1101 attach failed: %s", esp_err_to_name(err));
        return STAGE_FAIL;
    }

    xSemaphoreTake(s_rf_lock, portMAX_DELAY);

    /* 1. Reset & silicon ID */
    err = cc_reset();
    if (err != ESP_OK) {
        xSemaphoreGive(s_rf_lock);
        bringup_print_verdict(6, "rf", STAGE_FAIL,
                              "CC1101 SRES reset timeout (check PER_3V3, Y2 26 MHz, RF_CS_N)");
        return STAGE_FAIL;
    }

    uint8_t partnum = 0xFF, version = 0xFF;
    (void)cc_read_status(CC_PARTNUM, &partnum);
    (void)cc_read_status(CC_VERSION, &version);
    printf("CC1101 silicon ID: PARTNUM=0x%02X (expect 0x00), VERSION=0x%02X (expect 0x14)\n",
           partnum, version);

    if (partnum != 0x00 || (version != 0x14 && version != 0x04)) {
        xSemaphoreGive(s_rf_lock);
        bringup_print_verdict(6, "rf", STAGE_FAIL,
                              "unexpected ID PARTNUM=0x%02X VERSION=0x%02X", partnum, version);
        return STAGE_FAIL;
    }
    if (version == 0x04) {
        printf("  [WARN] Older CC1101 silicon VERSION=0x04 detected (0x14 expected on modern parts)\n");
    }

    /* Scratch register write/readback test on SYNC1/SYNC0 */
    uint8_t s1 = 0, s0 = 0;
    (void)cc_write_reg(CC_SYNC1, 0xA5);
    (void)cc_write_reg(CC_SYNC0, 0x5A);
    (void)cc_read_reg(CC_SYNC1, &s1);
    (void)cc_read_reg(CC_SYNC0, &s0);
    printf("CC1101 scratch R/W (SYNC1/0=0xA5/0x5A): readback=0x%02X/0x%02X (%s)\n",
           s1, s0, (s1 == 0xA5 && s0 == 0x5A) ? "OK" : "FAIL");
    if (s1 != 0xA5 || s0 != 0x5A) {
        xSemaphoreGive(s_rf_lock);
        bringup_print_verdict(6, "rf", STAGE_FAIL, "SYNC1/SYNC0 scratch readback mismatch");
        return STAGE_FAIL;
    }

    /* 2. Program 915.000 MHz profile & run SCAL (proves Y2 26 MHz XOSC + PLL lock) */
    err = cc_apply_915_profile(0);
    if (err == ESP_OK) {
        (void)cc_write_reg(CC_FSCAL1, 0x3F); /* Sentinel before SCAL */
        (void)cc_strobe(CC_SCAL, NULL);
        err = cc_wait_idle(10);
    }

    uint8_t fscal3 = 0, fscal2 = 0, fscal1 = 0x3F, marc = 0;
    (void)cc_read_reg(CC_FSCAL3, &fscal3);
    (void)cc_read_reg(CC_FSCAL2, &fscal2);
    (void)cc_read_reg(CC_FSCAL1, &fscal1);
    (void)cc_read_status(CC_MARCSTATE, &marc);
    printf("CC1101 915 MHz SCAL: MARCSTATE=0x%02X, FSCAL3/2/1=0x%02X/0x%02X/0x%02X (%s)\n",
           marc & 0x1F, fscal3, fscal2, fscal1,
           (err == ESP_OK && fscal1 != 0x3F) ? "LOCKED" : "FAIL");

    if (err != ESP_OK || fscal1 == 0x3F) {
        xSemaphoreGive(s_rf_lock);
        bringup_print_verdict(6, "rf", STAGE_FAIL,
                              "915 MHz SCAL failed (MARC=0x%02X, FSCAL1=0x%02X; check Y2 26 MHz)",
                              marc & 0x1F, fscal1);
        return STAGE_FAIL;
    }

    /* 3. GDO0 / GDO2 deterministic GPIO loopback */
    (void)cc_write_reg(CC_IOCFG0, 0x2F); /* HW 0 */
    (void)cc_write_reg(CC_IOCFG2, 0x2F); /* HW 0 */
    esp_rom_delay_us(500);
    int g0_lo = gpio_get_level(PIN_RF_GDO0);
    int g2_lo = gpio_get_level(PIN_RF_GDO2);

    (void)cc_write_reg(CC_IOCFG0, 0x6F); /* HW 1 */
    (void)cc_write_reg(CC_IOCFG2, 0x6F); /* HW 1 */
    esp_rom_delay_us(500);
    int g0_hi = gpio_get_level(PIN_RF_GDO0);
    int g2_hi = gpio_get_level(PIN_RF_GDO2);

    /* Restore operational GDO functions */
    (void)cc_write_reg(CC_IOCFG0, 0x06);
    (void)cc_write_reg(CC_IOCFG2, 0x2E);

    printf("CC1101 GDO loopback: GDO0(GPIO0)=%d->%d, GDO2(GPIO1)=%d->%d (%s)\n",
           g0_lo, g0_hi, g2_lo, g2_hi,
           (g0_lo == 0 && g0_hi == 1 && g2_lo == 0 && g2_hi == 1) ? "OK" : "FAIL");

    if (g0_lo != 0 || g0_hi != 1 || g2_lo != 0 || g2_hi != 1) {
        xSemaphoreGive(s_rf_lock);
        bringup_print_verdict(6, "rf", STAGE_FAIL,
                              "GDO loopback failed (GDO0=%d->%d, GDO2=%d->%d)",
                              g0_lo, g0_hi, g2_lo, g2_hi);
        return STAGE_FAIL;
    }

    /* 4. RX noise floor / RSSI (20 samples over 200 ms) */
    (void)cc_strobe(CC_SIDLE, NULL);
    (void)cc_strobe(CC_SFRX, NULL);
    (void)cc_strobe(CC_SRX, NULL);
    vTaskDelay(pdMS_TO_TICKS(2));

    float min_dbm = 999.0f, max_dbm = -999.0f, sum_dbm = 0.0f;
    bool all_zero = true, all_ff = true;
    for (int i = 0; i < 20; i++) {
        uint8_t raw = 0;
        (void)cc_read_status(CC_RSSI, &raw);
        if (raw != 0x00) all_zero = false;
        if (raw != 0xFF) all_ff = false;
        float dbm = rssi_raw_to_dbm(raw);
        if (dbm < min_dbm) min_dbm = dbm;
        if (dbm > max_dbm) max_dbm = dbm;
        sum_dbm += dbm;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    (void)cc_strobe(CC_SIDLE, NULL);
    xSemaphoreGive(s_rf_lock);

    float avg_dbm = sum_dbm / 20.0f;
    printf("CC1101 915 MHz RX RSSI (20 samples): min=%.1f dBm, avg=%.1f dBm, max=%.1f dBm\n",
           min_dbm, avg_dbm, max_dbm);

    bool rssi_sane = (!all_zero && !all_ff && avg_dbm >= -125.0f && avg_dbm <= -20.0f);
    if (!rssi_sane) {
        bringup_print_verdict(6, "rf", STAGE_FAIL,
                              "insane RSSI avg=%.1f dBm (all0=%d, allFF=%d)",
                              avg_dbm, all_zero ? 1 : 0, all_ff ? 1 : 0);
        return STAGE_FAIL;
    }

    s_rf_ready = true;
    bringup_print_verdict(6, "rf", STAGE_PASS,
                          "part=0x%02X, ver=0x%02X, scal=OK, gdo=OK, rssi_avg=%.1fdBm",
                          partnum, version, avg_dbm);
    return STAGE_PASS;
}

int rf_cmd_rssi(int duration_ms)
{
    if (!power_is_per_enabled()) {
        printf("[ERROR] PER_3V3 is OFF; run 'power' first.\n");
        return 1;
    }
    if (!s_rf_ready && stage_rf_run() != STAGE_PASS) {
        return 1;
    }
    if (duration_ms <= 0) {
        duration_ms = 200;
    }
    int samples = duration_ms / 10;
    if (samples < 5) samples = 5;

    xSemaphoreTake(s_rf_lock, portMAX_DELAY);
    (void)cc_strobe(CC_SIDLE, NULL);
    (void)cc_strobe(CC_SFRX, NULL);
    (void)cc_strobe(CC_SRX, NULL);
    vTaskDelay(pdMS_TO_TICKS(2));

    float min_dbm = 999.0f, max_dbm = -999.0f, sum_dbm = 0.0f;
    for (int i = 0; i < samples; i++) {
        uint8_t raw = 0;
        (void)cc_read_status(CC_RSSI, &raw);
        float dbm = rssi_raw_to_dbm(raw);
        if (dbm < min_dbm) min_dbm = dbm;
        if (dbm > max_dbm) max_dbm = dbm;
        sum_dbm += dbm;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    (void)cc_strobe(CC_SIDLE, NULL);
    xSemaphoreGive(s_rf_lock);

    printf("CC1101 RSSI (%d samples over ~%d ms): min=%.1f dBm, avg=%.1f dBm, max=%.1f dBm\n",
           samples, duration_ms, min_dbm, sum_dbm / (float)samples, max_dbm);
    return 0;
}

int rf_cmd_rx(int seconds, bool raw_mode)
{
    if (!power_is_per_enabled()) {
        printf("[ERROR] PER_3V3 is OFF; run 'power' first.\n");
        return 1;
    }
    if (!s_rf_ready && stage_rf_run() != STAGE_PASS) {
        return 1;
    }
    if (seconds <= 0) {
        seconds = 10;
    }

    printf("CC1101 915.0 MHz RX (%s mode) for %d s...\n",
           raw_mode ? "RAW RSSI spikes > -75 dBm" : "2-FSK 38.4 kbps packets", seconds);
    fflush(stdout);

    xSemaphoreTake(s_rf_lock, portMAX_DELAY);
    (void)cc_apply_915_profile(0);
    (void)cc_strobe(CC_SFRX, NULL);
    (void)cc_strobe(CC_SRX, NULL);

    int64_t start_us = esp_timer_get_time();
    int64_t end_us = start_us + ((int64_t)seconds * 1000000LL);
    int rx_packets = 0;
    int rx_spikes  = 0;

    while (esp_timer_get_time() < end_us) {
        if (raw_mode) {
            uint8_t raw = 0;
            (void)cc_read_status(CC_RSSI, &raw);
            float dbm = rssi_raw_to_dbm(raw);
            if (dbm > -75.0f) {
                rx_spikes++;
                int64_t t_ms = (esp_timer_get_time() - start_us) / 1000;
                printf("  [%6lld ms] RF SPIKE: %.1f dBm (raw=0x%02X)\n",
                       (long long)t_ms, dbm, raw);
                fflush(stdout);
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        } else {
            uint8_t rxbytes = 0;
            (void)cc_read_status(CC_RXBYTES, &rxbytes);
            if (rxbytes & 0x80) {
                /* RX FIFO overflow */
                (void)cc_strobe(CC_SIDLE, NULL);
                (void)cc_strobe(CC_SFRX, NULL);
                (void)cc_strobe(CC_SRX, NULL);
            } else if ((rxbytes & 0x7F) >= 3) {
                uint8_t len = 0;
                (void)cc_read_reg(CC_RXFIFO, &len);
                if (len > 0 && len <= 61 && (rxbytes & 0x7F) >= (uint8_t)(len + 3)) {
                    uint8_t buf[64] = {0};
                    (void)cc_read_burst(CC_RXFIFO, buf, (size_t)len + 2);
                    uint8_t rssi_raw = buf[len];
                    uint8_t lqi_crc  = buf[len + 1];
                    bool crc_ok = (lqi_crc & 0x80) != 0;
                    uint8_t lqi = lqi_crc & 0x7F;
                    float rssi_dbm = rssi_raw_to_dbm(rssi_raw);

                    if (crc_ok) {
                        rx_packets++;
                        char ascii[64];
                        for (uint8_t i = 0; i < len; i++) {
                            ascii[i] = isprint((int)buf[i]) ? (char)buf[i] : '.';
                        }
                        ascii[len] = '\0';
                        printf("  [PKT #%d] len=%u rssi=%.1f dBm lqi=%u data=\"%s\"\n",
                               rx_packets, len, rssi_dbm, lqi, ascii);
                        fflush(stdout);
                    }
                } else {
                    (void)cc_strobe(CC_SIDLE, NULL);
                    (void)cc_strobe(CC_SFRX, NULL);
                }
                (void)cc_strobe(CC_SRX, NULL);
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    (void)cc_strobe(CC_SIDLE, NULL);
    xSemaphoreGive(s_rf_lock);

    if (raw_mode) {
        printf("CC1101 raw RX done: %d spike(s) > -75 dBm.\n", rx_spikes);
    } else {
        printf("CC1101 packet RX done: %d valid packet(s) received.\n", rx_packets);
    }
    return 0;
}

int rf_cmd_tx(int count, int dbm)
{
    if (!power_is_per_enabled()) {
        printf("[ERROR] PER_3V3 is OFF; run 'power' first.\n");
        return 1;
    }
    if (!s_rf_ready && stage_rf_run() != STAGE_PASS) {
        return 1;
    }
    if (count <= 0) {
        count = 10;
    }
    if (dbm > 10) {
        printf("[WARN] Clamping TX power from %d dBm to +10 dBm max.\n", dbm);
        dbm = 10;
    }

    printf("[RF SAFETY] Ensure ANT1 (or a 50 Ohm load) is mated to J3 before transmitting!\n");
    printf("Transmitting %d test packet(s) at 915.0 MHz, %d dBm...\n", count, dbm);
    fflush(stdout);

    int ok = 0;
    for (int i = 1; i <= count; i++) {
        esp_err_t err = stage_rf_tx_single_packet((uint32_t)i, dbm);
        if (err == ESP_OK) {
            ok++;
            printf("  TX BCHK1-PING-%04d [OK]\n", i);
        } else {
            printf("  TX BCHK1-PING-%04d [FAIL: %s]\n", i, esp_err_to_name(err));
        }
        fflush(stdout);
        if (i < count) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }

    printf("CC1101 TX complete: %d/%d packets sent (radio returned to IDLE).\n", ok, count);
    return (ok == count) ? 0 : 1;
}

int rf_cmd_cw(int duration_ms)
{
    if (!power_is_per_enabled()) {
        printf("[ERROR] PER_3V3 is OFF; run 'power' first.\n");
        return 1;
    }
    if (!s_rf_ready && stage_rf_run() != STAGE_PASS) {
        return 1;
    }
    if (duration_ms <= 0) {
        duration_ms = 1000;
    }
    if (duration_ms > 5000) {
        printf("[WARN] Clamping CW duration from %d ms to hard cap of 5000 ms.\n", duration_ms);
        duration_ms = 5000;
    }

    printf("[RF SAFETY] Ensure ANT1 (or a 50 Ohm load) is mated to J3 before transmitting!\n");
    printf("Emitting unmodulated 915.000 MHz CW carrier at 0 dBm for %d ms...\n", duration_ms);
    fflush(stdout);

    xSemaphoreTake(s_rf_lock, portMAX_DELAY);
    /* Configure unmodulated CW per TI DN022: OOK (MDMCFG2=0x30), async TX (PKTCTRL0=0x32),
     * FREND0=0x10 using PATABLE[0]=0x8E (0 dBm). */
    (void)cc_strobe(CC_SIDLE, NULL);
    (void)cc_write_reg(CC_MDMCFG2, 0x30);
    (void)cc_write_reg(CC_PKTCTRL0, 0x32);
    (void)cc_write_reg(CC_FREND0, 0x10);
    (void)cc_write_reg(CC_PATABLE, dbm_to_patable_915(0));
    (void)cc_strobe(CC_SCAL, NULL);
    (void)cc_wait_idle(10);

    (void)cc_strobe(CC_STX, NULL);
    vTaskDelay(pdMS_TO_TICKS((uint32_t)duration_ms));
    (void)cc_strobe(CC_SIDLE, NULL);

    /* Immediately restore baseline 915 MHz packet profile & IDLE */
    (void)cc_apply_915_profile(0);
    (void)cc_strobe(CC_SIDLE, NULL);
    xSemaphoreGive(s_rf_lock);

    printf("CW stopped after %d ms (CC1101 restored to 915 MHz packet config in IDLE).\n", duration_ms);
    return 0;
}

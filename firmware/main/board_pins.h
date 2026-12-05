#pragma once

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"

/*
 * BC-HK1 Rev I — Authoritative Pinout & Bus Constants
 * Verified against hardware/rev-i/bc-hk1.kicad_pcb and verification/rev-i-bringup/SPEC.md Section 2.
 */

/* --- Host I2C Bus (100 kHz Standard Mode, external 5.6 kOhm pull-ups R47/R48 to 3V3) --- */
#define BOARD_I2C_PORT              I2C_NUM_0
#define BOARD_I2C_FREQ_HZ           100000
#define BOARD_I2C_TIMEOUT_MS        50
#define PIN_HOST_SDA                GPIO_NUM_4   /* U1.4  HOST_SDA */
#define PIN_HOST_SCL                GPIO_NUM_5   /* U1.5  HOST_SCL */
#define PIN_MUX_RESET_N             GPIO_NUM_8   /* U1.10 MUX_RESET_N (boot strap, external pull-up) */

/* Host & Downstream 7-bit I2C Addresses */
#define I2C_ADDR_ADG728             0x4C         /* U10 ADG728BRUZ (A0=A1=GND) */
#define I2C_ADDR_TCA9543A           0x70         /* U12 TCA9543APWR (A0=A1=GND) */
#define I2C_ADDR_HUSB238            0x08         /* U7  HUSB238_002DD behind U12 ch0 */

/* U12 TCA9543A Channel Masks (Rule: select at most ONE channel at a time, never 0x03) */
#define TCA9543A_CH_NONE            0x00
#define TCA9543A_CH_PD              0x01         /* ch0 -> PD_SDA/PD_SCL -> U7 HUSB238 */
#define TCA9543A_CH_QWIIC           0x02         /* ch1 -> QWIIC_SDA/QWIIC_SCL -> J7/J8 */

/* U10 ADG728 USB Input Current Limit Tiers (U9 TPS2553) */
#define ADG728_TIER_DEFAULT         0x00         /* R40 = 232 kOhm (~117 mA nom / ~137 mA max) */
#define ADG728_TIER_USB500          0x01         /* S1 closed: R40||R41 (~355-400 mA USB 2.0) */
#define ADG728_TIER_USB1500         0x03         /* S1|S2 closed: R40||R41||R42 (~1.02 A qualified) */

/* --- Power Control & Status --- */
#define PIN_PER_EN                  GPIO_NUM_15  /* U1.23 PER_EN -> U8 TPS22919 (active-high, R30 2.2k PD) */
#define PIN_POE_SELECTED            GPIO_NUM_19  /* U1.17 POE_SELECTED <- U3 TPS2116 ST (1=PoE, 0=USB) */
#define BOARD_PER_RAIL_SETTLE_MS    25           /* U8 ramp + Y1 25 MHz & Y2 26 MHz startup */

/* --- Shared SPI2 Bus (U5 W5500 + U6 CC1101) --- */
#define BOARD_SPI_HOST              SPI2_HOST
#define PIN_SPI_SCK                 GPIO_NUM_6   /* U1.6  RF_SCK  (J4.7) */
#define PIN_SPI_MOSI                GPIO_NUM_7   /* U1.7  RF_MOSI (J4.4) */
#define PIN_SPI_MISO                GPIO_NUM_2   /* U1.27 RF_MISO (J4.1) */
#define PIN_ETH_CS_N                GPIO_NUM_10  /* U1.11 ETH_CS_N (active-low, J4.2) */
#define PIN_RF_CS_N                 GPIO_NUM_11  /* U1.12 RF_CS_N  (active-low, J4.6) */

/* --- W5500 Ethernet Control (U5) --- */
#define PIN_ETH_RST_N               GPIO_NUM_18  /* U1.16 ETH_RST_N (active-low) */
#define PIN_ETH_INT_N               GPIO_NUM_3   /* U1.26 ETH_INT_N (active-low) */
#define BOARD_ETH_SPI_DEFAULT_MHZ   12
#define BOARD_ETH_SPI_MAX_MHZ       36

/* --- CC1101 Sub-GHz Radio Control (U6) --- */
#define PIN_RF_GDO0                 GPIO_NUM_0   /* U1.8  RF_GDO0 (J4.5) */
#define PIN_RF_GDO2                 GPIO_NUM_1   /* U1.9  RF_GDO2 (J4.3) */
#define BOARD_RF_SPI_CLOCK_HZ       (4 * 1000 * 1000)

/* --- Operator UI: LEDs (Active-Low) & Buttons (Active-Low) --- */
#define PIN_LED_GREEN               GPIO_NUM_16  /* U1.25 D3 Green LED (shared with U0TXD on J6.2) */
#define PIN_LED_BLUE                GPIO_NUM_20  /* U1.18 D4 Blue LED */
#define PIN_LED_YELLOW              GPIO_NUM_21  /* U1.19 D5 Yellow LED */
#define PIN_BTN_LEARN_N             GPIO_NUM_22  /* U1.20 SW1 LEARN_N (R22 10k PU) */
#define PIN_BTN_FACTORY_N           GPIO_NUM_23  /* U1.21 SW2 FACTORY_N (R23 10k PU) */

/* --- Straps, Recovery & Native USB (Reference / Read-Only) --- */
#define PIN_BOOT_N                  GPIO_NUM_9   /* U1.15 /BOOT_N (TP2) */
#define PIN_USB_DM                  GPIO_NUM_12  /* U1.13 USB_DM -> J2 */
#define PIN_USB_DP                  GPIO_NUM_13  /* U1.14 USB_DP -> J2 */
#define PIN_UART0_RX                GPIO_NUM_17  /* U1.24 /UART0_RX -> J6.3 via 1k */

/* Bitmask of all peripheral-domain GPIOs that MUST stay Hi-Z while PER_3V3 is OFF */
#define BOARD_PERIPHERAL_GPIO_MASK ( \
    (1ULL << PIN_RF_GDO0)   | \
    (1ULL << PIN_RF_GDO2)   | \
    (1ULL << PIN_SPI_MISO)  | \
    (1ULL << PIN_ETH_INT_N) | \
    (1ULL << PIN_SPI_SCK)   | \
    (1ULL << PIN_SPI_MOSI)  | \
    (1ULL << PIN_ETH_CS_N)  | \
    (1ULL << PIN_RF_CS_N)   | \
    (1ULL << PIN_ETH_RST_N) )

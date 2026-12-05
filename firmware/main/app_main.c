#include "board_pins.h"
#include "bringup_common.h"
#include "stage_ui.h"
#include "stage_power.h"
#include "stage_eth.h"
#include "stage_wifi.h"
#include "stage_ble.h"
#include "stage_rf.h"
#include "stage_qwiic.h"
#include "stage_stress.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_chip_info.h"
#include "esp_console.h"
#include "esp_event.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_private/esp_clk.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

static const char *reset_reason_str(esp_reset_reason_t r)
{
    switch (r) {
    case ESP_RST_POWERON:  return "POWERON";
    case ESP_RST_EXT:      return "EXT_PIN";
    case ESP_RST_SW:       return "SW_RESTART";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:  return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT:      return "OTHER_WDT";
    case ESP_RST_DEEPSLEEP:return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_USB:      return "USB";
    case ESP_RST_JTAG:     return "JTAG";
    default:               return "UNKNOWN";
    }
}

static stage_result_t stage_status_run(void)
{
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);

    uint32_t flash_bytes = 0;
    esp_err_t fl_err = esp_flash_get_size(NULL, &flash_bytes);
    uint32_t flash_mb = flash_bytes / (1024 * 1024);

    uint8_t wifi_mac[6] = {0};
    uint8_t bt_mac[6]   = {0};
    uint8_t base_mac[6] = {0};
    uint8_t eth_mac[6]  = {0};
    esp_read_mac(wifi_mac, ESP_MAC_WIFI_STA);
    esp_read_mac(bt_mac,   ESP_MAC_BT);
    esp_read_mac(base_mac, ESP_MAC_BASE);
    esp_derive_local_mac(eth_mac, base_mac);

    int cpu_mhz = esp_clk_cpu_freq() / 1000000;
    int64_t uptime_s = esp_timer_get_time() / 1000000LL;
    bool per_low_boot = power_was_per_en_low_at_boot();
    bool poe_now = power_is_poe_selected();
    bool per_now = power_is_per_enabled();

    printf("=== BC-HK1 Rev I — Stage 0 Status ===\n");
    printf("  Chip:         %s (rev v%d.%d, %d core)\n",
           (chip.model == CHIP_ESP32C6) ? "ESP32-C6" : "UNEXPECTED",
           chip.revision / 100, chip.revision % 100, chip.cores);
    printf("  Flash:        %lu MB (%s)\n",
           (unsigned long)flash_mb, (fl_err == ESP_OK && flash_mb == 8) ? "OK" : "MISMATCH");
    printf("  CPU Freq:     %d MHz\n", cpu_mhz);
    printf("  Reset Reason: %s\n", reset_reason_str(esp_reset_reason()));
    printf("  Uptime:       %lld s\n", (long long)uptime_s);
    printf("  Free Heap:    %lu B (min %lu B)\n",
           (unsigned long)esp_get_free_heap_size(),
           (unsigned long)esp_get_minimum_free_heap_size());
    printf("  MAC Wi-Fi:    %02X:%02X:%02X:%02X:%02X:%02X\n",
           wifi_mac[0], wifi_mac[1], wifi_mac[2], wifi_mac[3], wifi_mac[4], wifi_mac[5]);
    printf("  MAC BLE:      %02X:%02X:%02X:%02X:%02X:%02X\n",
           bt_mac[0], bt_mac[1], bt_mac[2], bt_mac[3], bt_mac[4], bt_mac[5]);
    printf("  MAC Eth(der): %02X:%02X:%02X:%02X:%02X:%02X\n",
           eth_mac[0], eth_mac[1], eth_mac[2], eth_mac[3], eth_mac[4], eth_mac[5]);
    printf("  Power Pins:   POE_SELECTED(GPIO19)=%d (%s), PER_EN(GPIO15)=%d (boot_low=%d)\n",
           poe_now ? 1 : 0, poe_now ? "POE" : "USB",
           per_now ? 1 : 0, per_low_boot ? 1 : 0);

    if (power_i2c_is_initialized() && power_i2c_lock(100)) {
        uint8_t u10 = 0xFF, u12 = 0xFF;
        esp_err_t e10 = power_u10_read_locked(&u10);
        esp_err_t e12 = power_u12_read_locked(&u12);
        power_i2c_unlock();
        printf("  Host I2C:     U10(0x4C)=0x%02X (%s), U12(0x70)=0x%02X (%s)\n",
               u10, (e10 == ESP_OK) ? "OK" : "ERR",
               u12, (e12 == ESP_OK) ? "OK" : "ERR");
    } else {
        printf("  Host I2C:     not yet initialized (safe cold-boot idle; run 'power')\n");
    }

    bool ok = (chip.model == CHIP_ESP32C6) && (fl_err == ESP_OK) && (flash_mb == 8) && per_low_boot;
    if (ok) {
        bringup_print_verdict(0, "status", STAGE_PASS,
                              "chip=ESP32-C6, rev=v%d.%d, flash=8MB, per_en_boot=0, poe=%d",
                              chip.revision / 100, chip.revision % 100, poe_now ? 1 : 0);
        return STAGE_PASS;
    }

    bringup_print_verdict(0, "status", STAGE_FAIL,
                          "chip_ok=%d, flash_mb=%lu, per_en_boot_low=%d",
                          (chip.model == CHIP_ESP32C6) ? 1 : 0,
                          (unsigned long)flash_mb, per_low_boot ? 1 : 0);
    return STAGE_FAIL;
}

/* --- CLI Command Handlers --- */

static int cmd_status(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return (stage_status_run() == STAGE_PASS) ? 0 : 1;
}

static int cmd_ui(int argc, char **argv)
{
    if (argc == 1) {
        return (stage_ui_run(true, 15) == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "leds") == 0) {
        return (ui_run_led_walk() == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "buttons") == 0) {
        int timeout_s = (argc >= 3) ? atoi(argv[2]) : 15;
        return (ui_run_button_test(true, timeout_s) == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "--non-interactive") == 0) {
        return (stage_ui_run(false, 0) == STAGE_PASS) ? 0 : 1;
    }
    printf("Usage: ui [leds | buttons [timeout_s] | --non-interactive]\n");
    return 1;
}

static int cmd_power(int argc, char **argv)
{
    if (argc == 1) {
        stage_result_t r = stage_power_run();
        return (r == STAGE_FAIL) ? 1 : 0;
    }
    if (strcmp(argv[1], "tier") == 0 && argc >= 3) {
        return power_cmd_tier(atoi(argv[2]));
    }
    if (strcmp(argv[1], "per") == 0 && argc >= 3) {
        bool enable = (strcmp(argv[2], "on") == 0);
        bool disable = (strcmp(argv[2], "off") == 0);
        if (!enable && !disable) {
            printf("Usage: power per <on|off> [--force]\n");
            return 1;
        }
        bool force = (argc >= 4 && strcmp(argv[3], "--force") == 0);
        return power_cmd_per(enable, force);
    }
    if (strcmp(argv[1], "watch") == 0) {
        int sec = (argc >= 3) ? atoi(argv[2]) : 10;
        return power_cmd_watch(sec);
    }
    printf("Usage: power [tier <0|1|3> | per <on|off> [--force] | watch [sec]]\n");
    return 1;
}

static int cmd_eth(int argc, char **argv)
{
    if (argc == 1) {
        return (stage_eth_run(BOARD_ETH_SPI_DEFAULT_MHZ) == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "ping") == 0) {
        const char *ip = (argc >= 3) ? argv[2] : NULL;
        int n = (argc >= 4) ? atoi(argv[3]) : 5;
        return eth_cmd_ping(ip, n);
    }
    if (strcmp(argv[1], "--spi-mhz") == 0 && argc >= 3) {
        int mhz = atoi(argv[2]);
        return (stage_eth_run(mhz) == STAGE_PASS) ? 0 : 1;
    }
    printf("Usage: eth [ping <ip> [n] | --spi-mhz <MHz>]\n");
    return 1;
}

static int cmd_wifi(int argc, char **argv)
{
    if (argc == 1 || strcmp(argv[1], "scan") == 0) {
        return (stage_wifi_run() == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "connect") == 0 && argc >= 3) {
        const char *pass = (argc >= 4) ? argv[3] : "";
        return wifi_cmd_connect(argv[2], pass);
    }
    if (strcmp(argv[1], "disconnect") == 0) {
        return wifi_cmd_disconnect();
    }
    printf("Usage: wifi [scan | connect <ssid> [pass] | disconnect]\n");
    return 1;
}

static int cmd_ble(int argc, char **argv)
{
    if (argc == 1) {
        return (stage_ble_run(5) == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "scan") == 0) {
        int sec = (argc >= 3) ? atoi(argv[2]) : 5;
        return ble_cmd_scan(sec);
    }
    if (strcmp(argv[1], "adv") == 0) {
        int sec = (argc >= 3) ? atoi(argv[2]) : 30;
        return ble_cmd_adv(sec);
    }
    if (strcmp(argv[1], "stop") == 0) {
        return ble_cmd_stop();
    }
    printf("Usage: ble [scan [sec] | adv [sec] | stop]\n");
    return 1;
}

static int cmd_rf(int argc, char **argv)
{
    if (argc == 1) {
        return (stage_rf_run() == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "rssi") == 0) {
        int ms = (argc >= 3) ? atoi(argv[2]) : 200;
        return rf_cmd_rssi(ms);
    }
    if (strcmp(argv[1], "rx") == 0) {
        int sec = 10;
        bool raw = false;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--raw") == 0) {
                raw = true;
            } else {
                sec = atoi(argv[i]);
            }
        }
        return rf_cmd_rx(sec, raw);
    }
    if (strcmp(argv[1], "tx") == 0) {
        int n = (argc >= 3) ? atoi(argv[2]) : 10;
        int dbm = (argc >= 4) ? atoi(argv[3]) : 0;
        return rf_cmd_tx(n, dbm);
    }
    if (strcmp(argv[1], "cw") == 0) {
        int ms = (argc >= 3) ? atoi(argv[2]) : 1000;
        return rf_cmd_cw(ms);
    }
    printf("Usage: rf [rssi [ms] | rx [sec] [--raw] | tx [count] [dbm] | cw [ms]]\n");
    return 1;
}

static int cmd_qwiic(int argc, char **argv)
{
    if (argc == 1) {
        return (stage_qwiic_run(-1) == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "scan") == 0 || strcmp(argv[1], "--expect") == 0) {
        int expect = -1;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--expect") == 0 && (i + 1) < argc) {
                expect = (int)strtol(argv[i + 1], NULL, 0);
            }
        }
        return (stage_qwiic_run(expect) == STAGE_PASS) ? 0 : 1;
    }
    if (strcmp(argv[1], "reset") == 0) {
        return qwiic_cmd_reset();
    }
    if (strcmp(argv[1], "read") == 0 && argc >= 5) {
        uint8_t addr = (uint8_t)strtol(argv[2], NULL, 0);
        uint8_t reg  = (uint8_t)strtol(argv[3], NULL, 0);
        int len = atoi(argv[4]);
        return qwiic_cmd_read(addr, reg, len);
    }
    if (strcmp(argv[1], "write") == 0 && argc >= 5) {
        uint8_t addr = (uint8_t)strtol(argv[2], NULL, 0);
        uint8_t reg  = (uint8_t)strtol(argv[3], NULL, 0);
        int nbytes = argc - 4;
        if (nbytes > 32) {
            nbytes = 32;
        }
        uint8_t data[32];
        for (int i = 0; i < nbytes; i++) {
            data[i] = (uint8_t)strtol(argv[4 + i], NULL, 0);
        }
        return qwiic_cmd_write(addr, reg, data, nbytes);
    }
    printf("Usage: qwiic [scan [--expect <hex_addr>] | read <addr> <reg> <n> | write <addr> <reg> <b...> | reset]\n");
    return 1;
}

static int cmd_stress(int argc, char **argv)
{
    int sec = 30;
    bool tx = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tx") == 0) {
            tx = true;
        } else {
            sec = atoi(argv[i]);
        }
    }
    return (stage_stress_run(sec, tx) == STAGE_PASS) ? 0 : 1;
}

static int cmd_run(int argc, char **argv)
{
    int start_stage = 0;
    bool interactive = true;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--non-interactive") == 0) {
            interactive = false;
        } else {
            start_stage = atoi(argv[i]);
        }
    }
    if (start_stage < 0) start_stage = 0;
    if (start_stage > 7) start_stage = 7;

    static const char *k_names[8] = {
        "status", "ui", "power", "eth", "wifi", "ble", "rf", "qwiic"
    };
    int executed[8] = {0};
    stage_result_t results[8];
    for (int i = 0; i < 8; i++) {
        results[i] = STAGE_SKIP;
    }

    printf("\n==========================================================\n");
    printf("  BC-HK1 Rev I Progressive Bring-Up Sequence (Stage %d..7)\n", start_stage);
    printf("==========================================================\n\n");

    for (int s = start_stage; s <= 7; s++) {
        executed[s] = 1;
        switch (s) {
        case 0: results[s] = stage_status_run(); break;
        case 1: results[s] = stage_ui_run(interactive, 15); break;
        case 2: results[s] = stage_power_run(); break;
        case 3: results[s] = stage_eth_run(BOARD_ETH_SPI_DEFAULT_MHZ); break;
        case 4: results[s] = stage_wifi_run(); break;
        case 5: results[s] = stage_ble_run(5); break;
        case 6: results[s] = stage_rf_run(); break;
        case 7: results[s] = stage_qwiic_run(-1); break;
        default: break;
        }

        /* Halt early ONLY on hard power-safety failure in Stage 2 */
        if (s == 2 && results[s] == STAGE_FAIL) {
            printf("\n[HALT] Stage 2 hard power-safety failure — aborting remaining stages.\n");
            break;
        }
        printf("\n");
    }

    int pass_n = 0, fail_n = 0, skip_n = 0;
    printf("==================== SUMMARY ====================\n");
    printf("  Stage | Name    | Verdict\n");
    printf("  ------+---------+--------\n");
    for (int s = 0; s <= 7; s++) {
        if (!executed[s]) {
            printf("    %d   | %-7s | -\n", s, k_names[s]);
        } else {
            printf("    %d   | %-7s | %s\n", s, k_names[s], stage_result_str(results[s]));
            if (results[s] == STAGE_PASS) pass_n++;
            else if (results[s] == STAGE_FAIL) fail_n++;
            else skip_n++;
        }
    }
    printf("  -----------------------------------------------\n");
    printf("  Totals: PASS=%d  FAIL=%d  SKIP=%d\n", pass_n, fail_n, skip_n);
    printf("  Tip: run 'stress [sec] [--tx]' for Stage 8 coexistence stress.\n");
    printf("=================================================\n");
    fflush(stdout);

    return (fail_n == 0) ? 0 : 1;
}

static int cmd_reboot(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("Safely disabling PER_3V3 and rebooting...\n");
    fflush(stdout);
    power_per_disable();
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
    return 0;
}

static void register_commands(void)
{
    esp_console_register_help_command();

    const esp_console_cmd_t cmds[] = {
        {
            .command = "run",
            .help = "Execute Stages [start_stage]..7 (default 0). Pass --non-interactive to skip button press wait.",
            .hint = "[start_stage] [--non-interactive]",
            .func = cmd_run,
        },
        {
            .command = "status",
            .help = "Stage 0: Chip ID, 8 MB flash, MACs, heap, uptime, live power state",
            .func = cmd_status,
        },
        {
            .command = "ui",
            .help = "Stage 1: LED walk and SW1/SW2 button verification",
            .hint = "[leds | buttons [timeout_s] | --non-interactive]",
            .func = cmd_ui,
        },
        {
            .command = "power",
            .help = "Stage 2: Host I2C, U10/U12/U7/U3 checks, PER_3V3 enable, tier/watch controls",
            .hint = "[tier <0|1|3> | per <on|off> [--force] | watch [sec]]",
            .func = cmd_power,
        },
        {
            .command = "eth",
            .help = "Stage 3: Shared SPI2 + W5500 probe, DHCP, gateway ping, mDNS",
            .hint = "[ping <ip> [n] | --spi-mhz <MHz>]",
            .func = cmd_eth,
        },
        {
            .command = "wifi",
            .help = "Stage 4: 2.4 GHz Wi-Fi scan or RAM-only STA join",
            .hint = "[scan | connect <ssid> [pass] | disconnect]",
            .func = cmd_wifi,
        },
        {
            .command = "ble",
            .help = "Stage 5: NimBLE passive scan or BC-HK1-REVI advertising beacon",
            .hint = "[scan [sec] | adv [sec] | stop]",
            .func = cmd_ble,
        },
        {
            .command = "rf",
            .help = "Stage 6: CC1101 915 MHz self-test, RSSI, RX/TX, CW (<=5000 ms)",
            .hint = "[rssi [ms] | rx [sec] [--raw] | tx [n] [dbm] | cw [ms]]",
            .func = cmd_rf,
        },
        {
            .command = "qwiic",
            .help = "Stage 7: TCA9543A ch1 scan, isolation check, R/W, GPIO8 reset recovery",
            .hint = "[scan [--expect <addr>] | read <addr> <reg> <n> | write <addr> <reg> <b...> | reset]",
            .func = cmd_qwiic,
        },
        {
            .command = "stress",
            .help = "Stage 8: Concurrent Eth + CC1101 + Wi-Fi + I2C coexistence stress",
            .hint = "[sec] [--tx]",
            .func = cmd_stress,
        },
        {
            .command = "reboot",
            .help = "Cleanly disable PER_3V3 and restart ESP32-C6",
            .func = cmd_reboot,
        },
    };

    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmds[i]));
    }
}

void app_main(void)
{
    /* Mandatory safety invariant #1: enforce safe cold-boot state on the very first line!
     * PER_EN=0, all peripheral GPIOs Hi-Z, radios uninitialized, U12 disconnected. */
    power_init_safe_cold_boot();

    /* Initialize LEDs & buttons and run 1000 ms cold-boot lamp test */
    ui_init();
    ui_boot_lamp_test();

    /* Core ESP-IDF services (NVS for PHY calibration data, event loop, netif) */
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* Wait briefly for USB Serial/JTAG host monitor attach before printing banner */
    vTaskDelay(pdMS_TO_TICKS(500));

    printf("\n==========================================================\n");
    printf("  BC-HK1 Rev I — Progressive Hardware Bring-Up Firmware\n");
    printf("  Safe cold-boot idle: PER_3V3=OFF, radios=OFF\n");
    printf("  Type 'help' for commands, or 'run' for Stages 0..7.\n");
    printf("==========================================================\n\n");
    (void)stage_status_run();
    printf("\n");

    /* CLI is ready -> Green LED solid ON */
    ui_set_green_mode(UI_LED_SOLID);

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_cfg.prompt = "bc-hk1> ";
    repl_cfg.max_cmdline_length = 256;
    repl_cfg.task_stack_size = 8192;

    esp_console_dev_usb_serial_jtag_config_t usb_cfg =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&usb_cfg, &repl_cfg, &repl));

    register_commands();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}

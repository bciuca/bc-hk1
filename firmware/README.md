# BC-HK1 Rev I — Progressive Hardware Bring-Up Firmware

Interactive ESP-IDF v5.5.x (`esp32c6`, 8 MB flash) verification firmware for first-article **BC-HK1 Rev I** hardware bring-up. See [SPEC.md](SPEC.md) for the complete specification and [hardware/rev-i/README.md](../../hardware/rev-i/README.md) for board details.

Only **`U1` (`ESP32-C6-WROOM-1-N8`)** requires flashing. Every other IC on Rev I (`W5500`, `CC1101`, `HUSB238`, `ADG728`, `TCA9543A`, power mux/regulators) is hardwired or volatile and configured at runtime.

---

## 1. Build

Activate an **ESP-IDF v5.5.x** environment with `esp32c6` tools installed (e.g. `~/esp/esp-idf`). On ESP-IDF v5.5.x, the W5500 driver is built into `esp_eth` (`CONFIG_ETH_SPI_ETHERNET_W5500=y`) and `espressif/mdns` is fetched via `main/idf_component.yml`.

```sh
source ~/esp/esp-idf/export.sh
cd verification/rev-i-bringup
idf.py set-target esp32c6
idf.py build
```

### Build verification record

- **Date / Toolchain:** 2026-12-02, ESP-IDF `v5.5.4` (`riscv32-esp-elf` GCC 14.2.0, `esptool.py v4.14.0`, `espressif/mdns 1.15.1`).
- **Result:** Clean build with **0 errors** and **0 warnings** in `main/`.
- **Image:** `bc_hk1_rev_i_bringup.bin` (`1,416,720` bytes / `0x159e10`, 55% free in 3 MB factory partition; valid checksum `0x99` and SHA-256 validation hash).
- **Config & symbols:** Verified `CONFIG_IDF_TARGET="esp32c6"`, `CONFIG_ESPTOOLPY_FLASHSIZE="8MB"`, `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`, `CONFIG_ESP_CONSOLE_SECONDARY_NONE=y`, `CONFIG_ETH_SPI_ETHERNET_W5500=y`, `CONFIG_BT_NIMBLE_ENABLED=y`, `CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y`, and linked W5500, NimBLE, Wi-Fi, mDNS, USB Serial/JTAG REPL, and Stages 0–8 symbols. Physical bring-up on assembled Rev I silicon awaits hardware delivery.

---

## 2. Flashing & Console Access

### 2.1 Primary Path: Native USB-C (`J2`)

The firmware configures ESP32-C6 native USB Serial/JTAG (`GPIO12`/`GPIO13`) as the sole console (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`, `CONFIG_ESP_CONSOLE_SECONDARY_NONE=y`) so `GPIO16` cleanly drives the active-low Green LED (`D3`).

1. Disconnect PoE and Qwiic accessories for initial blank-flash bring-up.
2. Connect a known USB-C data cable directly from your Mac to `J2`.
3. Locate the serial port (`/dev/cu.usbmodem*`) and flash:

```sh
PORT=/dev/cu.usbmodemXXXX
idf.py -p "$PORT" flash monitor
```

On cold boot, all three LEDs (`D3` Green, `D4` Blue, `D5` Yellow) illuminate for **1 second**, Stage 0 status prints, Green goes solid ON, and the board waits safely at the `bc-hk1> ` prompt with **`PER_3V3` OFF and radios OFF**.

### 2.2 Fallback Recovery Path: UART0 Header (`J6`)

Use this if first-article native USB enumeration fails on blank flash:

1. Leave `J2` (USB-C) and Qwiic sockets (`J7`/`J8`) unplugged. Power the board via **802.3af PoE** on `J1`.
2. Connect a **3.3 V logic** USB-to-UART adapter to `J6` (**leave adapter VCC disconnected**; power the board before driving RX):
   - Adapter `GND` → `J6.1` (`GND`)
   - Adapter `RX` → `J6.2` (`TX` / `GPIO16`)
   - Adapter `TX` → `J6.3` (`RX` / `GPIO17` via 1 kΩ series resistor)
3. Enter ROM download mode using test points (`TP1`=`/C6_EN`, `TP2`=`/BOOT_N` (`GPIO9`), `TP3`=`GND`):
   - Hold `TP2` shorted to `TP3` (keep `GPIO8` pull-up intact).
   - Briefly pulse `TP1` low to `TP3`, release `TP1`, then release `TP2`.
4. Flash at 115200 baud:

```sh
UART_PORT=/dev/cu.usbserial-XXXX
idf.py -p "$UART_PORT" -b 115200 flash
```

5. Pulse `TP1` to `TP3` (reset) and switch to native USB (`J2`) for the interactive `bc-hk1> ` console.

---

## 3. Interactive CLI Commands

| Command | Purpose |
| --- | --- |
| `help` | List all commands and usage hints |
| `run [start_stage] [--non-interactive]` | Run Stages `start_stage`..`7` sequentially (default `0`), halting early only on Stage 2 hard power-safety failure, then print a `SUMMARY` table |
| `status` | **Stage 0:** Chip ID, 8 MB flash check, MACs, heap, uptime, live `POE_SELECTED` / `PER_EN` / `U10` / `U12` state |
| `ui [leds \| buttons [timeout_s] \| --non-interactive]` | **Stage 1:** LED walk (`D3`/`D4`/`D5`) and `SW1`/`SW2` idle & debounced press test |
| `power [tier <0\|1\|3> \| per <on\|off> [--force] \| watch [s]]` | **Stage 2:** Host I²C (`U10`/`U12`), `U12` `GPIO8` reset, `U3` PoE mux, `U7` HUSB238 read-only decode, `PER_3V3` qualification & enable, plus bench controls |
| `eth [ping <ip> [n] \| --spi-mhz <n>]` | **Stage 3:** Shared `SPI2_HOST` init, `U5` W5500 `VERSIONR` (`0x04`) probe, DHCP, gateway ICMP ping, mDNS (`bc-hk1-bringup.local`, `_bc-hk1._tcp`) |
| `wifi [scan \| connect <ssid> [pass] \| disconnect]` | **Stage 4:** 2.4 GHz US (ch 1–11) scan and optional RAM-only STA join |
| `ble [scan [s] \| adv [s] \| stop]` | **Stage 5:** NimBLE passive scan or `BC-HK1-REVI` advertising beacon |
| `rf [rssi [ms] \| rx [s] [--raw] \| tx [n] [dbm] \| cw [ms]]` | **Stage 6:** `U6` CC1101 ID, 915 MHz PLL calibration, `GDO0`/`GDO2` loopback, RSSI, packet/raw RX, TX, CW (`≤ 5000 ms`) |
| `qwiic [scan [--expect <addr>] \| read <addr> <reg> <n> \| write <addr> <reg> <b...> \| reset]` | **Stage 7:** `U12` ch1 switching, `0x08` isolation check, `0x08`–`0x77` bus scan, register R/W, `GPIO8` stuck-bus reset |
| `stress [sec] [--tx]` | **Stage 8:** Concurrent Ethernet ping (1 Hz), CC1101 RSSI (+ optional `--tx` at 2 Hz), Wi-Fi scan (10 s), serialized I²C poll (1 Hz), and PoE handover watch |
| `reboot` | Cleanly disable `PER_3V3` (Hi-Z peripheral GPIOs, `U12=0x00`) and restart |

---

## 4. Progressive First-Article Bench Checklist

1. **Cold boot & Stage 0 (`status`):**
   - Confirm 1 s all-LED lamp test, `ESP32-C6`, `8 MB` flash, `PER_EN=0`, and `0 V` on `J5.2` (`PER_3V3`).
2. **Stage 1 (`ui`):**
   - Visually confirm Green (`D3`), Blue (`D4`), Yellow (`D5`) order/brightness.
   - Press `SW1` (Learn) and `SW2` (Factory) when prompted to confirm clean pull-ups and debounced transitions.
3. **Stage 2 (`power`):**
   - Test on **default USB port** first (expect `PER_3V3=OFF`, `SKIP (unqualified power)`).
   - Test on **qualified 5 V / ≥ 1.5 A USB-C** and on **802.3af PoE** (confirm `U10`, `U12`, `U7` decode, `PER_3V3=ON`, verify `3.3 V` on `J5.2` and `5.0 V` on `J5.3`).
   - Run `power watch 20` while hot-swapping PoE and USB-C to verify PoE priority and clean handover.
4. **Stage 3 (`eth`):**
   - Confirm `W5500 VERSIONR=0x04`, 100 Mbps Full-Duplex link, DHCP IPv4 lease, `5/5` gateway pings, solid Blue LED (`D4`), and `dns-sd -B _bc-hk1._tcp local.` on macOS.
5. **Stages 4 & 5 (`wifi`, `ble`):**
   - Confirm 2.4 GHz AP scan returns sane RSSI; confirm BLE scan hears nearby devices and `ble adv 30` is visible as `BC-HK1-REVI`.
6. **Stage 6 (`rf`):**
   - Confirm `PARTNUM=0x00`, `VERSION=0x14`, 915 MHz `SCAL` lock, `GDO0`/`GDO2` loopback, and realistic RX noise floor.
   - **Attach `ANT1` (or 50 Ω load) to `J3`** before running `rf tx` or `rf cw 1000` (measure `Y2` frequency accuracy `≤ ±20 ppm` / `±18.3 kHz` on SDR/TinySA).
7. **Stage 7 (`qwiic`):**
   - Run first with empty sockets (`0 devices`, zero timeouts, `0x08` isolated, `GPIO8` reset returns `U12=0x00`).
   - Check `3.3 V` on a known Qwiic cable before attaching accessories, then verify single device on `J7`, single on `J8`, and daisy-chained devices with `qwiic scan --expect <addr>`.
8. **Stage 8 (`stress 30` / `stress 30 --tx`):**
   - Verify zero ping loss, zero SPI/I²C errors, intact `W5500 VERSIONR=0x04` and `CC1101 PARTNUM=0x00`, and zero unexpected `POWER_SHED` events.

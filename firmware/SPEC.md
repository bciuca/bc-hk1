# BC-HK1 Rev I — Progressive Hardware Bring-Up Firmware Specification

**Target hardware:** `bc-hk1` **Rev I** ([PCB](../../hardware/rev-i/bc-hk1.kicad_pcb) · [Rev I README](../../hardware/rev-i/README.md) · [Rev I verification](../../verification/rev-i/README.md) · [Product specs](../../specs.md))  
**Target firmware directory:** `verification/rev-i-bringup/`  
**Framework & toolchain:** ESP-IDF v5.5.x (`esp32c6` target, 8 MB flash), matching [verification/p4-ethernet](../p4-ethernet/README.md)  
**Primary interface:** Interactive CLI over ESP32-C6 native USB Serial/JTAG (`J2`) supporting both a progressive auto-sequence (`run`) and individual stage/debug commands.

---

## 1. IC Programming & Configuration Inventory

**Only one IC on Rev I requires flashing: `U1` (`ESP32-C6-WROOM-1-N8`).** No other IC on the board has user-programmable flash or requires a separate programmer/firmware image:

| Ref | Part | Manufacturer | Firmware / Flashing Needed? | Runtime Configuration Path |
| --- | --- | --- | --- | --- |
| `U1` | `ESP32-C6-WROOM-1-N8` | Espressif | **Yes — flash via USB-C (`J2`) or UART0 (`J6`)** | Primary MCU (8 MB flash, Wi-Fi 6, BLE 5, 802.15.4) |
| `U5` | `W5500` | WIZnet | **No** (hardwired TCP/IP SPI controller, not a Microchip MCU; zero internal flash) | Configured over shared SPI (`SPI2_HOST`) via `espressif/w5500` |
| `U6` | `CC1101RGPR` | TI | **No** (volatile register state) | Configured over shared SPI (`SPI2_HOST`) |
| `U7` | `HUSB238_002DD` | Hynetek | **No** (hardware-strapped to 5 V / 1.5 A: `VSET=GND`, `R5=4.53 kΩ`) | Read/monitored over I²C (`0x08`) via `U12` ch0 |
| `U10` | `ADG728BRUZ` | Analog Devices | **No** (volatile 1-byte switch register; resets to `0x00` on POR/`VBUS` drop) | Written/read over host I²C (`0x4C`) |
| `U12` | `TCA9543APWR` | TI | **No** (volatile 1-byte mux register; resets to `0x00` on POR/`GPIO8` low) | Written/read over host I²C (`0x70`) |
| `U2` | `Ag9905LP` | Silvertel | **No** (isolated 802.3af PoE 5 V module) | Hardware-only |
| `U3` | `TPS2116DRLR` | TI | **No** (PoE-priority 5 V power mux) | `ST` status read on `GPIO19` (`POE_SELECTED`) |
| `U4` | `AP63203WU-7` | Diodes Inc. | **No** (3.3 V buck regulator) | Hardware-only |
| `U8` | `TPS22919DCKR` | TI | **No** (switched `PER_3V3` load switch) | Enabled by `GPIO15` (`PER_EN`) |
| `U9` | `TPS2553DBVR` | TI | **No** (USB input current limiter) | Current tier set via `U10` switching `R41`/`R42` |
| `U11` | `TPS3808G01DBVT` | TI | **No** (VBUS supervisor; resets `U10` below ~4.09 V) | Hardware-only |

---

## 2. Authoritative Rev I Hardware Pinout & Bus Map

Verified directly against `hardware/rev-i/bc-hk1.kicad_pcb` and `hardware/rev-i/bc-hk1.kicad_sym`:

### 2.1 ESP32-C6 (`U1`) GPIO Assignments

| U1 Pin | GPIO | Net Name | Direction / Type | Notes & Hardware Straps |
| --- | --- | --- | --- | --- |
| 3 | `EN/CHIP_PU` | `/C6_EN` | Input | Exposed on `TP1` |
| 4 | `GPIO4` | `HOST_SDA` | I²C SDA | External `R47 = 5.6 kΩ` to `3V3`; connects to `U10` (`0x4C`) and `U12` (`0x70`) |
| 5 | `GPIO5` | `HOST_SCL` | I²C SCL | External `R48 = 5.6 kΩ` to `3V3` |
| 6 | `GPIO6` | `RF_SCK` | SPI SCK | Shared by `U5` (`W5500`) and `U6` (`CC1101`); also on `J4.7` |
| 7 | `GPIO7` | `RF_MOSI` | SPI MOSI | Shared by `U5` and `U6`; also on `J4.4` |
| 27 | `GPIO2` | `RF_MISO` | SPI MISO | Shared by `U5` and `U6`; also on `J4.1` |
| 11 | `GPIO10` | `ETH_CS_N` | Output (active-low) | `U5` (`W5500`) chip select; also on `J4.2` |
| 12 | `GPIO11` | `RF_CS_N` | Output (active-low) | `U6` (`CC1101`) chip select; also on `J4.6` |
| 16 | `GPIO18` | `ETH_RST_N` | Output (active-low) | `U5` (`W5500`) hardware reset |
| 26 | `GPIO3` | `ETH_INT_N` | Input (active-low) | `U5` (`W5500`) interrupt |
| 8 | `GPIO0` | `RF_GDO0` | Input (or I/O) | `U6` (`CC1101`) GDO0; also on `J4.5` |
| 9 | `GPIO1` | `RF_GDO2` | Input (or I/O) | `U6` (`CC1101`) GDO2; also on `J4.3` |
| 10 | `GPIO8` | `MUX_RESET_N` | Output (active-low) | `U12` (`TCA9543A`) reset; **boot strap** (external pull-up keeps HIGH at reset) |
| 15 | `GPIO9` | `/BOOT_N` | Input (active-low) | **ROM download strap** exposed on `TP2` |
| 13 | `GPIO12` | `USB_DM` | USB D− | Native USB Serial/JTAG via `D2` to `J2` |
| 14 | `GPIO13` | `USB_DP` | USB D+ | Native USB Serial/JTAG via `D2` to `J2` |
| 23 | `GPIO15` | `PER_EN` | Output (active-high) | `U8` (`TPS22919`) enable for `PER_3V3`; external `R30 = 2.2 kΩ` pull-down; JTAG strap (keep factory `EFUSE_JTAG_SEL_ENABLE = 0`) |
| 17 | `GPIO19` | `POE_SELECTED` | Input | `U3` (`TPS2116`) `ST` pin with `R29 = 10 kΩ` pull-up to `3V3`: **`1` = PoE (`VIN1`) active, `0` = USB (`VIN2`) active** |
| 25 | `GPIO16` | `LED_GREEN` | Output (active-low) | `D3` Green LED (`R19 = 470 Ω` to `3V3`). **Shared with `U0TXD` on `J6.2`!** |
| 24 | `GPIO17` | `/UART0_RX` | UART0 RX | Connected to `J6.3` via 1 kΩ series resistor (ROM recovery) |
| 18 | `GPIO20` | `LED_BLUE` | Output (active-low) | `D4` Blue LED (`R20 = 180 Ω` to `3V3`) |
| 19 | `GPIO21` | `LED_YELLOW` | Output (active-low) | `D5` Yellow LED (`R21 = 470 Ω` to `3V3`) |
| 20 | `GPIO22` | `LEARN_N` | Input (active-low) | `SW1` momentary switch to GND (`R22 = 10 kΩ` pull-up to `3V3`) |
| 21 | `GPIO23` | `FACTORY_N` | Input (active-low) | `SW2` momentary switch to GND (`R23 = 10 kΩ` pull-up to `3V3`) |

### 2.2 I²C Bus Topology (100 kHz Standard Mode)

- **Host bus (`GPIO4` SDA, `GPIO5` SCL; `5.6 kΩ` pull-ups to `3V3`):**
  - `U10` (`ADG728`): 7-bit address **`0x4C`** (`A0=A1=GND`). Single-byte switch register:
    - `0x00`: attach/default USB limit (`R40 = 232 kΩ`, ~117 mA nom / ~137 mA max switch current; ~140 mA connector overload)
    - `0x01`: `S1` closed (`R40 || R41 = 232 kΩ || 100 kΩ`, ~355–400 mA USB 2.0 configured tier)
    - `0x03`: `S1 | S2` closed (`R40 || R41 || R42 = 22.415 kΩ`, ~1.02 A qualified 5 V / ≥ 1.5 A tier)
  - `U12` (`TCA9543A`): 7-bit address **`0x70`** (`A0=A1=GND`). Single-byte channel control register:
    - `0x00`: both channels disconnected (power-on & reset state)
    - `0x01`: Channel 0 → `PD_SDA`/`PD_SCL` → **`U7` (`HUSB238` @ `0x08`)**
    - `0x02`: Channel 1 → `QWIIC_SDA`/`QWIIC_SCL` → **`J7` & `J8` Qwiic sockets** (`R49`/`R50 = 5.6 kΩ` pull-ups to `PER_3V3`)
- **Rule:** Select **at most one channel at a time** on `U12` (`0x01` or `0x02`, never `0x03`), and always write `0x00` before turning off `PER_3V3`.

### 2.3 Debug Headers & Test Points

- `J4` (2×4): `1=MISO`, `2=ETH_CS_N`, `3=RF_GDO2`, `4=MOSI`, `5=RF_GDO0`, `6=RF_CS_N`, `7=SCK`, `8=GND`
- `J5` (1×3): `1=GND`, `2=PER_3V3`, `3=SYS_5V`
- `J6` (1×3): `1=GND`, `2=TX (GPIO16 / LED_GREEN)`, `3=RX (GPIO17 via 1 kΩ)`
- `TP1` = `/C6_EN`, `TP2` = `/BOOT_N` (`GPIO9`), `TP3` = `GND`, `TP4` = `3V3`

---

## 3. Mandatory Safety & Power-Sequencing Invariants

The bring-up firmware **must enforce** these hardware invariants from the first line of `app_main()`:

1. **Safe Cold-Boot State:**
   - Immediately drive `GPIO15` (`PER_EN`) **LOW** (`PER_3V3` OFF).
   - Keep all peripheral-domain GPIOs (`GPIO0`, `GPIO1`, `GPIO2`, `GPIO3`, `GPIO6`, `GPIO7`, `GPIO10`, `GPIO11`, `GPIO18`) configured as **high-impedance inputs (no pull-up)** while `PER_3V3` is OFF so the ESP32-C6 never back-powers unpowered `U5` (`W5500`) or `U6` (`CC1101`) through ESD clamp diodes.
   - Keep `U12` (`TCA9543A`) set to `0x00` (both channels disconnected).
   - Keep Wi-Fi and BLE radios uninitialized/OFF until power qualification passes.
2. **Console Routing (Avoid `GPIO16` / `LED_GREEN` Conflict):**
   - Configure native USB Serial/JTAG as the **sole** application console (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`, `CONFIG_ESP_CONSOLE_SECONDARY_NONE=y`).
   - Do **not** drive UART0 (`GPIO16`/`GPIO17`) from application code so `GPIO16` cleanly controls active-low `D3` (`LED_GREEN`) after ROM boot, while `J6` remains usable for ROM boot log / `esptool` recovery before `app_main()` runs.
3. **Never Request > 5 V from `HUSB238` (`U7`):**
   - Treat `HUSB238` as **read-only** for status/capabilities (`0x00`–`0x07`). Never write non-5 V PDO selections to `SRC_PDO` (`0x08`).
   - Verify exact register/bitfield definitions against the Hynetek `HUSB238` register guide (linked in [hardware/rev-g/README.md](../../hardware/rev-g/README.md#input-power)) when decoding `PD_STATUS0` (`0x00`), `PD_STATUS1` (`0x01`), and `SRC_PDO_5V` (`0x02`).
4. **Power Qualification Gate Before Enabling `PER_3V3` or Radios:**
   - **Full power is qualified** if and only if:
     - `POE_SELECTED` (`GPIO19`) == `1` (PoE active on `U3` `VIN1`), **OR**
     - `HUSB238` (`U7` @ `0x08` on `U12` ch0) reports an active **5 V PD contract ≥ 1.5 A** (`PD_SRC_VOLTAGE == 5 V` and `PD_SRC_CURRENT ≥ 1.5 A`), **OR**
     - `HUSB238` reports a valid **non-PD Type-C current advertisement ≥ 1.5 A** (`ATTACH == 1` and `5V_CURRENT ≥ 1.5 A`).
   - If USB is attached and qualified ≥ 1.5 A, write `0x03` to `U10` (`ADG728` @ `0x4C`) and **verify by readback (`== 0x03`)** before enabling `PER_3V3` or radios. Maintain `U10` according to live USB qualification even while PoE powers the board so a PoE disconnect hands over cleanly to an already-configured USB branch.
   - If running on PoE alone (USB-C unplugged), `U7` (`0x08`) is unpowered/absent and will NACK on `U12` ch0 — treat that as normal (`USB=UNATTACHED`), leave `U10` at `0x00`, and allow full operation on PoE.
   - If running on an **unqualified default USB port** (no PoE, USB < 1.5 A), keep `PER_3V3` OFF and radios OFF, allow Stages 0–2 to run, and mark Stages 3–8 `SKIP (unqualified power)` unless explicitly overridden with `power per on --force` (which prints a clear bench-only overcurrent warning).
5. **Runtime Power Watchdog / Load Shedding:**
   - Poll `POE_SELECTED` (`GPIO19`) and `U10` readback (and `U7` when USB attached) periodically (e.g., 2 Hz). If PoE drops while USB is unqualified, or if `U10` resets to `0x00` unexpectedly (indicating `U11` `TPS3808` sensed `VBUS < 4.09 V`), immediately deselect `U12` (`0x00`), disable `PER_EN` (`GPIO15 = 0`), return peripheral GPIOs to Hi-Z, and log `[WARN] POWER_SHED`.
6. **Peripheral Rail Enable Sequence:**
   - Assert `PER_EN = 1` → delay **≥ 25 ms** (`U8` ramp + `Y1` 25 MHz & `Y2` 26 MHz startup) → configure SPI pins & `ETH_RST_N`/`RF_CS_N`/`ETH_CS_N` (both CS HIGH) → initialize `U5`/`U6` or select `U12` ch1.
   - Reverse on disable: deselect `U12` (`0x00`) → deinit SPI / drive peripheral GPIOs to Hi-Z → set `PER_EN = 0`.
7. **RF TX Safety:**
   - Any `CC1101` transmit command (`rf tx`, `rf cw`) must print a reminder that `ANT1` (or a 50 Ω load) must be mated to `J3`, cap continuous carrier (`rf cw`) to `≤ 5000 ms`, and return the radio to `IDLE` (`SIDLE`) immediately afterward.

---

## 4. Progressive Verification Stages (Stage 0 → Stage 8)

Each stage must be runnable **standalone** via CLI and sequentially via `run`. Every stage emits human-readable diagnostic details followed by a single machine-parseable verdict line:

```text
[STAGE <N>] <name>: PASS (<key=val summary>)
[STAGE <N>] <name>: FAIL (<reason>)
[STAGE <N>] <name>: SKIP (<reason>)
```

### Stage 0 — Boot, Identity & Safe State (`status`)
- **Purpose:** Confirm ESP32-C6 silicon, 8 MB flash, native USB Serial/JTAG console (`J2`), clocks, and safe default pin states before powering any external IC.
- **Checks:**
  1. Log chip model (`ESP32-C6`), silicon revision, flash size (assert `== 8 MB`), reset reason, CPU frequency, free heap, and factory MAC addresses (Wi-Fi STA, BLE, derived Ethernet MAC).
  2. Verify `GPIO15` (`PER_EN`) reads `0` at entry.
- **Pass criteria:** Chip is `ESP32-C6`, flash is 8 MB, console I/O is live, `PER_EN == 0`.
- **Note for bench doc:** Include the `J6` UART0 ROM recovery instructions (`TP1`/`TP2`/`TP3`, PoE power, 3.3 V adapter without VCC, `esptool` at 115200) in `verification/rev-i-bringup/README.md` in case first-article native USB enumeration fails.

### Stage 1 — Operator UI: LEDs & Buttons (`ui`)
- **Purpose:** Verify `D3` (Green), `D4` (Blue), `D5` (Yellow), `SW1` (`LEARN_N`), and `SW2` (`FACTORY_N`).
- **Checks:**
  1. **Boot lamp test:** On cold boot, turn all 3 LEDs ON (`0`) for `1000 ms` (matching `specs.md`), then blink Green during init / solid Green once CLI is ready.
  2. **LED walk (`ui leds`):** Cycle `GREEN` → `BLUE` → `YELLOW` → `ALL` → `OFF` (500 ms each) while logging which LED is lit so operator visually confirms color, brightness, and polarity.
  3. **Button idle & press check (`ui buttons [timeout_s]`):**
     - Immediately verify `LEARN_N` (`GPIO22`) == `1` and `FACTORY_N` (`GPIO23`) == `1` at idle (catches stuck switches or missing `R22`/`R23` pull-ups).
     - In interactive `ui buttons`, wait up to `timeout_s` (default 15 s) for a debounced press-and-release of `SW1` and `SW2` (logging exact press duration in ms). In automated `run`, verify idle-HIGH state (PASS) and optionally prompt or skip manual press with `--non-interactive`.
- **Pass criteria:** Both buttons read HIGH at idle (no stuck-low fault); interactive mode also confirms clean LOW/HIGH transitions on both `SW1` and `SW2`.

### Stage 2 — Power Mux, Host I²C, USB-C PD & `PER_3V3` Bring-Up (`power`)
- **Purpose:** Verify host I²C (`GPIO4`/`GPIO5`), `U10` (`ADG728`), `U12` (`TCA9543A`), `U3` (`TPS2116`), `U7` (`HUSB238`), and controlled enable of `U8` (`PER_3V3`).
- **Checks:**
  1. Initialize I²C master on `GPIO4`/`GPIO5` at **100 kHz** with bounded timeouts (≤ 50 ms per transaction).
  2. Probe `U10` (`0x4C`) and `U12` (`0x70`) on host bus — **both must ACK**.
  3. Reset `U12`: pulse `GPIO8` (`MUX_RESET_N`) LOW for `20 µs`, release HIGH, wait `1 ms`, read `U12` control register — **must read `0x00`**.
  4. Read `POE_SELECTED` (`GPIO19`) and log active input (`POE` vs `USB`).
  5. Select `U12` ch0 (`0x01`), verify `U12` readback (`== 0x01`), probe `U7` (`HUSB238` @ `0x08`):
     - If `U7` ACKs: read and decode `PD_STATUS0` (`0x00`), `PD_STATUS1` (`0x01`), `SRC_PDO_5V` (`0x02`) — print raw hex + decoded voltage, current, `CC_DIR`, `ATTACH`, `5V_CURRENT`, and `PD_RESPONSE`.
     - If `U7` NACKs and `POE_SELECTED == 1`: log `U7 unattached (PoE-only)` (valid).
     - If `U7` NACKs and `POE_SELECTED == 0`: **FAIL** (`U7` unreachable while powered by USB-C!).
     - Deselect `U12` (`0x00`) and verify readback (`== 0x00`).
  6. Test `U10` (`ADG728` @ `0x4C`) write/readback:
     - Read initial register value (log it).
     - If USB qualified ≥ 1.5 A: write `0x03`, read back and assert `== 0x03`.
     - Else if PoE-only: test safe write `0x00` → readback `0x00` (and briefly verify `0x01` readback then restore `0x00` when USB is unattached, proving `U10` latches bits).
  7. Evaluate power qualification gate. If qualified, assert `PER_EN = 1` (`GPIO15`), wait `25 ms`, and log `PER_3V3=ON (verify 3.3 V on J5.2, 5.0 V on J5.3)`.
- **Additional manual CLI subcommands:**
  - `power tier <0|1|3>`: writes `0x00`, `0x01`, or `0x03` to `U10` with readback (for bench USB current-limit measurement of `U9` `TPS2553` and `U11` `VBUS`-drop reset testing).
  - `power per <on|off> [--force]`: manually toggles `PER_3V3` with proper GPIO Hi-Z / `U12` sequencing.
  - `power watch [sec]`: live 5 Hz status stream of `POE_SELECTED`, `U10`, and `U7` while operator hot-swaps PoE / USB-C cables.
- **Pass criteria:** `U10` (`0x4C`) and `U12` (`0x70`) ACK & readback match; `U12` reset returns `0x00`; `U7` (`0x08`) decoded cleanly whenever USB is attached; power source qualified and `PER_3V3` enabled.

### Stage 3 — Shared SPI Bus & W5500 Ethernet (`eth`)
- **Precondition:** Stage 2 passed (`PER_3V3 == ON`).
- **Purpose:** Verify shared SPI bus, `Y1` 25 MHz oscillator, `U5` (`W5500`), `J1` magnetics, link negotiation, DHCP, and IP reachability.
- **Checks:**
  1. Configure `SPI2_HOST` (`SCK=GPIO6`, `MOSI=GPIO7`, `MISO=GPIO2`) with both `ETH_CS_N` (`GPIO10`) and `RF_CS_N` (`GPIO11`) initialized HIGH before any SPI transaction.
  2. Hardware reset `U5`: `ETH_RST_N` (`GPIO18`) LOW for `5 ms`, HIGH, wait `50 ms`.
  3. **Direct silicon probe (before full driver):** Read W5500 `VERSIONR` (`0x0039`, BSB `0x00`) at 10 MHz SPI — **must return `0x04`**. If `0x00` or `0xFF`, fail immediately with clear hint (check `PER_3V3` on `J5.2`, `Y1` 25 MHz clock, `U5` orientation/solder, `ETH_CS_N`/`ETH_RST_N`).
  4. Initialize ESP-IDF `espressif/w5500` Ethernet MAC/PHY (`SPI2_HOST`, `ETH_CS_N=GPIO10`, `ETH_INT_N=GPIO3`, `ETH_RST_N=GPIO18`, default SPI clock `12 MHz`, configurable via `eth --spi-mhz <MHz>` up to `36 MHz`), assign unique locally-administered MAC derived from ESP32-C6 eFuse MAC (`esp_derive_local_mac`).
  5. Start Ethernet + DHCP client; blink Blue LED (`D4`) at 1 Hz while link down, 2 Hz while awaiting DHCP, solid ON once IPv4 acquired (per `specs.md`).
  6. Wait up to `15 s` for link-up and IPv4 lease; print link speed (`10/100 Mbps`), duplex (`Full/Half`), MAC, IP, netmask, gateway, DNS.
  7. Run ICMP ping (5 packets, 1 s timeout each) to default gateway (or target IP via `eth ping <ip> [n]`).
  8. Start lightweight mDNS announcement (`bc-hk1-bringup.local`, `_http._tcp` or `_bc-hk1._tcp`) so macOS `dns-sd -B _bc-hk1._tcp local.` verifies multicast RX/TX.
- **Pass criteria:** `VERSIONR == 0x04`, Ethernet link UP, IPv4 acquired via DHCP, and ≥ 4/5 gateway pings succeed (`0%` packet loss expected on clean LAN). (If no Ethernet cable is plugged in, report `VERSIONR == 0x04` + `LINK_DOWN` clearly so silicon vs cable faults are distinguished!)

### Stage 4 — 2.4 GHz Wi-Fi (`wifi`)
- **Precondition:** Power qualified (Stage 2 passed). Must keep Ethernet netif intact if running.
- **Purpose:** Verify ESP32-C6 2.4 GHz RF path and PCB antenna notch without committing any Wi-Fi credentials to git.
- **Checks:**
  1. Initialize `esp_wifi` in `WIFI_MODE_STA` (RAM-only storage: `WIFI_STORAGE_RAM`).
  2. Perform a full 2.4 GHz channel scan (channels 1–11 US regulatory domain).
  3. Print total AP count and top 10 APs (`SSID`, `BSSID`, `ch`, `RSSI dBm`, `auth`).
  4. Optional runtime join (`wifi connect <ssid> <pass>`): connect in RAM only, wait up to `15 s` for IPv4 DHCP, ping gateway (5 packets), log RSSI, then allow `wifi disconnect`.
- **Pass criteria:** Wi-Fi driver initializes cleanly and scan detects ≥ 1 AP with sane RSSI (typically `-20` to `-90 dBm`).

### Stage 5 — Bluetooth LE (`ble`)
- **Precondition:** Power qualified (Stage 2 passed).
- **Purpose:** Verify ESP32-C6 BLE 5.0 controller/host and 2.4 GHz RF path.
- **Checks:**
  1. Initialize NimBLE stack (`esp_nimble_init` / controller + host), print BLE public/random address.
  2. **Passive scan (`ble`, 5 s):** Count unique advertisers and print the top 5 nearest devices (address, RSSI, advertised name if present).
  3. **Advertising beacon (`ble adv [sec]`, default 30 s):** Advertise connectable/non-connectable name `BC-HK1-REVI` so an iPhone/Mac BLE scanner confirms TX path.
  4. Cleanly stop scan/advertising at end of stage.
- **Pass criteria:** NimBLE initializes without error and either ≥ 1 BLE advertisement is received during the 5 s scan (or advertising starts cleanly with zero HCI error).

### Stage 6 — CC1101 915 MHz Sub-GHz Radio (`rf`)
- **Precondition:** Stage 2 passed (`PER_3V3 == ON`) and `SPI2_HOST` initialized (must coexist with `W5500` on `SPI2_HOST` using `RF_CS_N = GPIO11` and `spi_device_acquire_bus` / standard ESP-IDF SPI master mutex!).
- **Purpose:** Verify `U6` (`CC1101`), `Y2` 26 MHz crystal, `GDO0`/`GDO2` lines, `FL1` 915 MHz balun, `J3` U.FL, and `ANT1` whip.
- **Checks:**
  1. **SPI reset & silicon ID (`rf`):**
     - Attach `CC1101` as a second `SPI2_HOST` device (`RF_CS_N = GPIO11`, Mode 0, `4 MHz` clock).
     - Execute TI power-on reset sequence (`CS` pulse + `SRES` `0x30` strobe, wait for `MISO` low with 10 ms timeout).
     - Read `PARTNUM` (`0x30 | 0xC0`) and `VERSION` (`0x31 | 0xC0`) — **must be `PARTNUM == 0x00` and `VERSION == 0x14`** (also accept `0x04` with warning).
     - Read/write/readback scratch test on `SYNC1`/`SYNC0` (`0x04`/`0x05`) to verify SPI write integrity.
  2. **26 MHz crystal (`Y2`) & 915 MHz PLL calibration:**
     - Program baseline 915.000 MHz profile for `f_XOSC = 26.000 MHz` (`FREQ2=0x23`, `FREQ1=0x31`, `FREQ0=0x3B`), `SRES` → `SCAL` (`0x33`), poll `MARCSTATE` (`0x35 | 0xC0`) until `0x01` (`IDLE`) within `10 ms` and verify `FSCAL3/2/1` updated (proves `Y2` oscillates and PLL locks!).
  3. **GDO0 / GDO2 deterministic GPIO loopback:**
     - Write `IOCFG0` (`0x02`) = `0x2F` (HW 0) and `IOCFG2` (`0x00`) = `0x2F` → assert `GPIO0 == 0` and `GPIO1 == 0`.
     - Write `IOCFG0` = `0x6F` (HW 1) and `IOCFG2` = `0x6F` → assert `GPIO0 == 1` and `GPIO1 == 1`.
     - Restore `IOCFG0` = `0x06` (sync word / end of packet) and `IOCFG2` = `0x2E` (Hi-Z).
  4. **RX noise floor / RSSI (`rf rssi [ms]`):**
     - Strobe `SRX` (`0x34`), wait `2 ms`, sample `RSSI` (`0x34 | 0xC0`) 20 times over `200 ms`, convert two's-complement RSSI to dBm (`RSSI_dBm = raw/2 - 74`), log `min / avg / max dBm`, return to `SIDLE` (`0x36`).
     - Verify RSSI values are finite and within realistic receiver range (`-125 dBm` to `-20 dBm`, not stuck at identical `0x00`/`0xFF`).
  5. **Over-the-air bench subcommands (for second board, SDR/TinySA, or myQ remote):**
     - `rf rx [sec]`: stay in RX on 915.0 MHz (2-FSK, 38.4 kbps, CRC on, variable packet length) and dump every valid packet + RSSI/LQI, or `--raw` mode printing RSSI spikes > threshold (e.g., `-75 dBm`) to detect an existing myQ opener/remote!
     - `rf tx [count] [dbm]`: transmit `count` (default 10) numbered ASCII test packets (`"BCHK1-PING-<seq>"`) at `0 dBm` default (max `+10 dBm`), verifying `GDO0` TX-done edge and `MARCSTATE` return to `IDLE`.
     - `rf cw [ms]`: emit unmodulated 915.000 MHz carrier for `ms` (default 1000 ms, hard-capped at 5000 ms) so an RTL-SDR or TinySA can measure exact carrier frequency error of `Y2` (target `≤ ±20 ppm`, i.e., `≤ ±18.3 kHz` at 915 MHz) and relative radiated power.
- **Pass criteria (automatic `run`):** `PARTNUM == 0x00`, `VERSION == 0x14` (or `0x04`), `SYNC` readback passes, 915 MHz `SCAL` completes to `IDLE`, both `GDO0` and `GDO2` toggle `0` and `1` cleanly, and RX RSSI is sane — all while `W5500` remains initialized on the shared SPI bus!

### Stage 7 — Qwiic I²C Expansion (`qwiic`)
- **Precondition:** Stage 2 passed (`PER_3V3 == ON`).
- **Purpose:** Verify `U12` (`TCA9543A`) channel 1 switching, `J7`/`J8` Qwiic bus pull-ups (`R49`/`R50`), electrical isolation from `U7` (`HUSB238`), stuck-bus recovery via `GPIO8`, and communication with any attached Qwiic accessory.
- **Checks:**
  1. Ensure `U12` ch0 is OFF; write `0x02` to `U12` (`0x70`) and verify readback `== 0x02`.
  2. **Isolation check:** Probe `0x08` (`HUSB238` address) — must **NACK** (unless a Qwiic accessory happens to use `0x08`, warn if unexpected) confirming `U12` isolates `PD_SDA`/`PD_SCL` from `QWIIC_SDA`/`QWIIC_SCL`. Confirm `U10` (`0x4C`) on host bus still ACKs.
  3. **Bus scan:** Probe all 7-bit addresses `0x08`–`0x77` (skipping reserved `0x4C` and `0x70`) at 100 kHz; print every ACKing address (works with empty sockets, 1 device on `J7`, 1 device on `J8`, or daisy-chained devices on both).
  4. **Reset recovery check (`qwiic reset`):** Pulse `GPIO8` (`MUX_RESET_N`) LOW for `20 µs`, release HIGH, verify `U12` reads `0x00` and `U10` (`0x4C`) still ACKs.
  5. Deselect `U12` (`0x00`).
- **Additional manual CLI subcommands:**
  - `qwiic read <hex_addr> <hex_reg> <len>`: selects ch1, performs repeated-start register read, prints hex bytes, deselects ch1.
  - `qwiic write <hex_addr> <hex_reg> <hex_byte...>`: selects ch1, writes register, deselects ch1.
- **Pass criteria:** `U12` switches cleanly to `0x02` and back to `0x00`, bus scan completes with zero I²C timeout/bus-stuck errors (`ESP_ERR_TIMEOUT` indicates shorted/missing pull-up on `QWIIC_SDA`/`QWIIC_SCL`), host `U10` remains reachable, and `GPIO8` reset restores `U12 == 0x00`. (Found Qwiic device count is logged; `0` devices is valid when sockets are intentionally empty on initial power-up, while `qwiic --expect <hex_addr>` can assert a specific bench sensor is present.)

### Stage 8 — Concurrent Load, Shared-SPI Coexistence & Power Handover Stress (`stress`)
- **Precondition:** Stages 2–7 passed (PoE or qualified ≥ 1.5 A USB-C).
- **Purpose:** Verify thermal, power-rail, and shared-bus stability under simultaneous real-world load (matching `specs.md` 567 mA + 25 mA Qwiic load assumptions).
- **Procedure (`stress [seconds]`, default 30 s):**
  - Run concurrently:
    1. Continuous Ethernet gateway ping (1 Hz) over `W5500` (`SPI2_HOST`).
    2. Periodic `CC1101` `RSSI` read + optional `rf tx` burst (2 Hz) on the **same `SPI2_HOST`** (verifies thread-safe SPI arbitration and zero W5500/CC1101 lockups).
    3. Periodic Wi-Fi 2.4 GHz scan (every 10 s).
    4. Periodic `U10` + `U7` (ch0) + `J7`/`J8` (ch1) I²C poll (1 Hz, strictly serialized on the host I²C mutex with one `U12` channel at a time).
    5. Continuous `POE_SELECTED` monitoring and LED heartbeat.
- **Pass criteria:** Zero MCU brownout/watchdog resets, zero SPI errors (`W5500` `VERSIONR == 0x04` and `CC1101` `PARTNUM == 0x00` intact at end), zero Ethernet ping loss, zero I²C timeouts, and zero unexpected `POWER_SHED` events.

---

## 5. Interactive CLI & Output Contract

Use ESP-IDF's `esp_console` (`esp_console_new_repl_usb_serial_jtag`) with prompt `bc-hk1> `.

| Command | Behavior |
| --- | --- |
| `help` | List all commands with brief usage |
| `run [start_stage]` | Execute Stages `start_stage`..`7` sequentially (default `0`), halting early only on hard power-safety failure, and print a final `SUMMARY` table |
| `status` | Run Stage 0 (chip info, flash size, MACs, uptime, heap, live `POE_SELECTED` / `PER_EN` / `U10` / `U12` state) |
| `ui [leds\|buttons]` | Run Stage 1 LED walk and/or button test |
| `power [tier <0\|1\|3>\|per <on\|off> [--force]\|watch [s]]` | Run Stage 2 or manual power-mux / current-tier / handover controls |
| `eth [ping <ip> [n]\|--spi-mhz <n>]` | Run Stage 3 Ethernet bring-up or custom ping / SPI speed test |
| `wifi [scan\|connect <ssid> <pass>\|disconnect]` | Run Stage 4 Wi-Fi scan or RAM-only STA join |
| `ble [scan [s]\|adv [s]\|stop]` | Run Stage 5 BLE scan or advertising beacon |
| `rf [rssi [ms]\|rx [s] [--raw]\|tx [n] [dbm]\|cw [ms]]` | Run Stage 6 CC1101 self-test or OTA RF test modes |
| `qwiic [scan [--expect <addr>]\|read <addr> <reg> <n>\|write <addr> <reg> <b...>\|reset]` | Run Stage 7 Qwiic bus scan, register R/W, or `GPIO8` reset test |
| `stress [sec]` | Run Stage 8 concurrent Ethernet + CC1101 + Wi-Fi + I²C stress test |
| `reboot` | Cleanly disable `PER_3V3` and call `esp_restart()` |

---

## 6. Project Structure & Implementation Requirements

Organize the ESP-IDF project under `verification/rev-i-bringup/`:

```text
verification/rev-i-bringup/
├── SPEC.md                 # This specification
├── README.md               # Build, USB/J6 flash instructions, and bench bring-up checklist
├── CMakeLists.txt
├── sdkconfig.defaults      # esp32c6, 8 MB flash, USB Serial/JTAG console, NimBLE, W5500, esp_console
├── partitions.csv          # Simple factory app + nvs partition table fitting 8 MB flash
└── main/
    ├── CMakeLists.txt
    ├── idf_component.yml   # espressif/w5500, espressif/mdns (pinned compatible versions)
    ├── board_pins.h        # Exact Rev I GPIO/I2C/SPI constants from Section 2
    ├── app_main.c          # Safe boot init, boot lamp test, console REPL startup
    ├── stage_ui.c/.h       # Stage 1: LEDs & buttons
    ├── stage_power.c/.h    # Stage 2: I2C host, ADG728, TCA9543A, HUSB238, TPS2116, PER_EN, watchdog
    ├── stage_eth.c/.h      # Stage 3: Shared SPI2 init + W5500 probe, DHCP, ping, mDNS
    ├── stage_wifi.c/.h     # Stage 4: Wi-Fi scan & RAM-only STA connect
    ├── stage_ble.c/.h      # Stage 5: NimBLE scan & beacon
    ├── stage_rf.c/.h       # Stage 6: CC1101 driver, GDO0/GDO2 test, 915 MHz cal, RSSI, TX/RX/CW
    ├── stage_qwiic.c/.h    # Stage 7: TCA9543A ch1 scan, isolation check, R/W, reset recovery
    └── stage_stress.c/.h   # Stage 8: Concurrent stress & coexistence test
```

### Mandatory Verification Before Declaring Implementation Done
1. **Clean ESP-IDF build:** `idf.py set-target esp32c6 && idf.py build` completes with **0 errors** (and zero warnings in `main/`).
2. **Binary & config checks:** Confirm ELF targets `esp32c6`, flash size is configured for `8 MB`, `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`, `CONFIG_ESP_CONSOLE_SECONDARY_NONE=y`, and `espressif/w5500` + NimBLE + Wi-Fi + `CC1101` symbols are linked.
3. **Pinout cross-check:** Verify every `#define` in `main/board_pins.h` matches Section 2 (which is extracted from `hardware/rev-i/bc-hk1.kicad_pcb`).
4. **Safety & secrets check:** Confirm zero hardcoded Wi-Fi SSIDs/passwords, HomeKit setup codes, or private keys in tracked files; confirm no code path writes non-5 V PDOs to `HUSB238`; confirm `PER_EN` defaults LOW and peripheral GPIOs stay Hi-Z until `PER_3V3` is enabled.
5. **Unit tests:** Do **not** add unit tests unless explicitly requested (per repository `AGENTS.md`).

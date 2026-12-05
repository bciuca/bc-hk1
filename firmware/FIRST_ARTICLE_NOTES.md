# BC-HK1 Rev I — First-Article Bring-Up Log & Next-Rev Modifications

**Board:** `bc-hk1` Rev I (JLCPCB Economic PCBA top-side SMD + hand-soldered `J1`, `J2`, `U2`)  
**MCU:** `U1` `ESP32-C6-WROOM-1-N8`, silicon rev `v0.2`, 8 MB flash, MAC `84:C7:BB:xx:xx:xx`  
**Host:** Apple Silicon Mac (`macOS`)  
**Started:** 2026-12-04  

---

## 1. Confirmed Faults & Required Next-Rev Modifications

### Fault 1 (High): `U7` (`HUSB238_002DD`) drops direct USB-C → USB-C data on M1 MacBook Pro
- **Observed symptom:** With a direct USB-C → USB-C cable into an Apple Silicon MacBook Pro, `/dev/cu.usbmodemXXXX` enumerates briefly, allows `esptool` to connect and begin flashing, and then disconnects (`Device not configured`) after ~1.5–2.5 seconds — **both** on USB-only power and with PoE plugged into `J1`.
- **Isolation / proof:**
  - Switching to a **USB-A → USB-C cable** (which has no USB-PD on `CC1`/`CC2`) immediately eliminated the drops: full 1.4 MB firmware flashed and hash-verified in 4.1 s at `2.75 Mbit/s` on USB-A power alone, and the interactive USB Serial/JTAG console remained completely stable.
  - This proves **`U9` (`TPS2553`) at cold attach (`0x00`, ~117 mA limit) is NOT browning out during flashing**, and `U7` itself is electrically healthy (ACKs cleanly on I²C `0x08` behind `U12` ch0 and decoded `ATTACH=1, CC1, 5V_CURRENT=DEFAULT`).
- **Root cause:** `HUSB238_002DD` (`C7471904`, substituted when `HUSB238_006DD` was out of stock) has its OTP RDO bit **`USB Communications Capable = 0`**. When it negotiates USB-PD with the MacBook Pro M1, the host sees a sink claiming no USB data capability and tears down / resets the USB port.
- **Next-rev fix options:**
  1. **Drop-in PD sink swap:** Replace `HUSB238_002DD` with a PD sink variant configured with **`USB Communications Capable = 1`** (e.g. `HUSB238_006DD` when stocked, or an alternate 5 V-safe PD sink with USB comm enabled).
  2. **Simpler PD-free alternative (recommended to evaluate):** Replace `U7` with plain **5.1 kΩ `Rd` pulldowns on `CC1`/`CC2`** + Type-C CC current detection (via two ESP32-C6 ADC pins or a dedicated CC logic IC such as `TUSB320`). Detects 1.5 A / 3.0 A Type-C advertisements (natively advertised by MacBook Pro ports and USB-C 5 V supplies) with zero USB-PD interaction on host data ports.
- **Still to test on Rev I:** Behavior of `HUSB238_002DD` on a standalone USB-C PD wall charger (no USB data host) to confirm whether 5 V / 1.5 A power-only qualification works.

### Fault 2 (Medium — Usability): Missing physical `BOOT` / `EN` recovery button (or grouped header)
- **Observed symptom:** `TP1` (`/C6_EN`), `TP2` (`/BOOT_N` / `GPIO9`), and `TP3` (`GND`) are tiny isolated SMD test pads spread across three separate regions of the PCB. Holding `BOOT` low while pulsing `EN` for blank-flash or `J6` UART0 recovery is awkward with two hands.
- **Next-rev fix:**
  - **Zero-BOM-cost option:** Reassign **`SW2` (Factory Reset)** from `GPIO23` to **`GPIO9` (`/BOOT_N`)**. Holding `SW2` during power-up/reset cleanly enters ROM download mode; after boot it functions identically as the 10-second Factory Reset switch.
  - **Optional addition:** Add a small tactile `RST` button on `/C6_EN` and/or group `EN`, `BOOT`, `GND` on a single 1×3 2.54 mm header (or place an adjacent `GND` pad next to `TP1`/`TP2`).

### Polish 3 (Low — Assembly & Silkscreen)
- **`U2` (`Ag9905LP`) silkscreen:** Physical `Ag9905LP` modules ship with no top sticker (only a tiny gold `1` on the module PCB). Add explicit **`PIN 1 (+5V)`** and **`PRIMARY / SECONDARY`** cues inside the `U2` silkscreen outline.
- **`J1` Pin 8:** Note in the hand-assembly guide that `J1` Pin 8 is intentionally an unplated clearance hole (`NC`, inside the 3.05 mm PoE isolation barrier — do not solder).

---

## 2. First-Article Bench Verification Log

### Pre-Power Checks (PASS)
- Visual inspection of all 112 top-side SMT components: 0 missing parts, 0 tombstones, 0 visible bridges, all major IC orientations verified (`U1`, `U5`, `U6`, `U10`, `U12`, `Y1`, `FL1`, `J3`, `D1`, `D2`, `C4`, `J7`/`J8`, `SW1`/`SW2`).
- Unpowered resistance vs `TP3` (`GND`):
  - `TP4` (`3V3`): `71.5 kΩ` (OK)
  - `TP2` (`/BOOT_N`): `80.3 kΩ` (`3V3` + `R2` `10 kΩ`, OK)
  - `J5.3` (`SYS_5V`): `~174 kΩ` (OK)
- Powered voltages on USB-C (`J5.3`, `TP4`, `TP1`, `TP2`): all nominal (`~5.0 V` / `~3.3 V`).

### Bring-Up Firmware Stage Results

| Stage | Name | Verdict | Notes |
| --- | --- | --- | --- |
| 0 | `status` | **PASS** | `ESP32-C6` rev `v0.2`, 8 MB flash, 160 MHz, `PER_EN=0` at boot, `298 KB` free heap |
| 1 | `ui` | **PASS** *(non-interactive)* | LED walk (`D3`/`D4`/`D5`) completed, `SW1=1` & `SW2=1` idle-HIGH verified *(manual press test pending)* |
| 2 | `power` (USB-A) | **SKIP** *(expected)* | `U10(0x4C)=ACK`, `U12(0x70)=ACK`, `GPIO8` reset `0x00=OK`, `U7(0x08)=ACK` (`raw=[0x00,0x4C,0x00]`, `5V_CURRENT=DEFAULT`), `PER_3V3=OFF` safely gated |
| 2 | `power` (PoE+USB) | **PASS** | `POE_SELECTED=1 (POE)`, `U10=0x00`, `U12=0x00`, `U7=ACK`, `PER_3V3=ON` |
| 3 | `eth` | **PASS** | `W5500` `VERSIONR=0x04` @ 12 MHz SPI, `100Mbps/Full`, DHCP `10.0.0.x`, `5/5` gateway pings (`0 ms`), mDNS active |
| 4 | `wifi` | **PASS** | `15` 2.4 GHz APs detected, best RSSI `-52 dBm` |
| 5 | `ble` | **PASS** | `64` unique BLE advertisers in 5 s, best RSSI `-49 dBm` |
| 6 | `rf` | **PASS** | `CC1101` `PARTNUM=0x00`, `VERSION=0x14`, `SYNC1/0` R/W OK, 915 MHz `SCAL` locked (`FSCAL=0xEF/0x2D/0x2C`), `GDO0`/`GDO2` loopback OK, RX noise floor `avg=-117.2 dBm` (`-120.5..-113.0 dBm`) |
| 7 | `qwiic` | **PASS** | `U12` ch1 (`0x02`) OK, `0x08` isolated (NACK), `0` devices (empty sockets, zero timeouts), `GPIO8` reset recovery `U12=0x00` + `U10=ACK` |
| 8 | `stress` | *Pending* | Concurrent Ethernet + CC1101 + Wi-Fi + I²C + handover |

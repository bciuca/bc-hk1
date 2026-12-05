# BC-HK1 IoT / HomeKit Dev Board

**BC-HK1** is a 70 × 70 mm, 4-layer ESP32-C6 development board with 802.3af PoE, wired Ethernet, 915 MHz sub-GHz radio, USB-C power/console, and dual Qwiic (I²C) expansion ports. This is not intended to be a commercial product.

**Context:** I'm a software engineer with limited hardware experience, mostly simple circuits on breadboards, plus basic through-hole and light SMD soldering. This board was largely vibed with GPT 6.2 Astra (main design) and Gemini Neon (verifier) as a learning exercise in making something more complex than anything I've done before, just to see if I could make it work (it does!).

Thanks to everyone who pointed out design flaws in the first revision. The full KiCad files, manufacturing package, and bring-up firmware are in this repo. If you spot anything else, please open an issue.

---

## Hardware Overview

| Subsystem | Implementation |
| --- | --- |
| **MCU & 2.4 GHz** | `U1` `ESP32-C6-WROOM-1-N8` (Wi-Fi 6, BLE 5, 802.15.4 / Thread, 8 MB flash, native USB Serial/JTAG console) |
| **Ethernet** | `U5` WIZnet `W5500` (100BASE-TX over shared SPI) + `J1` Abracon `ARJP11A-MA` PoE magjack + `Y1` 25 MHz oscillator |
| **Sub-GHz Radio** | `U6` TI `CC1101` (915 MHz ISM band, shared SPI) + `Y2` 26 MHz crystal + `FL1` Johanson matched balun + `J3` U.FL connector |
| **Power Inputs** | Isolated 802.3af PoE (`U2` Silvertel `Ag9905LP`, 5 V) with automatic PoE-priority / USB-C fallback (`U3` `TPS2116`) |
| **USB-C & Current Gating** | `J2` USB-C + `U7` `HUSB238` 5 V PD sink + `U9` `TPS2553` programmable current limiter (`U10` `ADG728` + `U11` `TPS3808` VBUS supervisor) |
| **3.3 V Rails** | `U4` `AP63203` synchronous buck (`3V3` always-on logic) + `U8` `TPS22919` load switch (`PER_3V3` gated peripheral rail for Ethernet, CC1101, and Qwiic) |
| **Expansion** | Dual vertical Qwiic I²C sockets (`J7`, `J8`) isolated behind `U12` `TCA9543A` I²C mux with `GPIO8` stuck-bus reset |
| **UI & Debug** | 3 status LEDs (`D3` Green, `D4` Blue, `D5` Yellow), 2 tactile buttons (`SW1` Learn, `SW2` Factory Reset), unpopulated `J4` (SPI/RF), `J5` (power), and `J6` (UART0 recovery) headers |
| **PCB** | 70 × 70 mm, 4-layer 1.60 mm FR-4 (`F.Cu / In1.Cu GND / In2.Cu / B.Cu`), ENIG, 112 top-side SMT parts (JLCPCB Economic PCBA) + 3 hand-soldered through-hole parts (`J1`, `J2`, `U2`) |

---

## Current Status

First-article boards were fabricated and partially verified on the bench using the interactive bring-up firmware in [`firmware/`](firmware/). Most core subsystems came up on the first spin (see [firmware/FIRST_ARTICLE_NOTES.md](firmware/FIRST_ARTICLE_NOTES.md) for the full bench log):

- **Passing:** ESP32-C6 boot & flash, LEDs/buttons, PoE power & `PER_3V3` gating, `W5500` 100 Mbps Ethernet + DHCP + ping + mDNS, 2.4 GHz Wi-Fi scan, BLE scan, `CC1101` 915 MHz PLL lock / GDO loopback / RSSI noise floor, and Qwiic `TCA9543A` mux/isolation.
- **Pending:** Full concurrent load / handover stress test (`stress`), standalone USB-C PD wall-charger test, and real over-the-air 915 MHz TX/RX range/frequency-offset measurements.

---

## Known Flaws & Things Already Flagged for Future Revisions

Before you dive in, here are the issues already confirmed during bring-up:

1. **USB-C → USB-C data drops on Apple Silicon (`U7` `HUSB238_002DD`):** Substituted `HUSB238_002DD` when `_006DD` was out of stock. Its OTP RDO advertises `USB Communications Capable = 0`, causing macOS hosts to reset / tear down the USB-C port ~2 s after enumeration. A USB-A → USB-C cable works fine. Next rev will either swap to a USB-comm-capable PD sink or drop USB-PD entirely for simple 5.1 kΩ `Rd` resistors + CC current detection.
2. **Awkward `BOOT` / `EN` recovery:** `TP1` (`/C6_EN`), `TP2` (`/BOOT_N` / `GPIO9`), and `TP3` (`GND`) are tiny scattered SMD pads with no physical reset/boot buttons. I blindly trusted the agents without verifying ESP32-C6 programming requirements, even after asking specifically if we needed to do anything special for first-time programming.
3. **Assembly & silkscreen polish:** `U2` (`Ag9905LP`) needs explicit `PIN 1` and `PRIMARY / SECONDARY` markings inside the silkscreen outline, and `J1` Pin 8 (unplated clearance hole inside the PoE isolation barrier) needs clearer hand-assembly documentation.
4. **Cost reduction:** Lots of opportunity to bring fab costs down by simplifying the board, looking for lower-cost components, etc.

---

## Repository Structure

```text
.
├── hardware/
│   ├── bc-hk1.kicad_pro          # KiCad 10 project
│   ├── bc-hk1.kicad_pcb          # 4-layer PCB layout
│   ├── *.kicad_sch               # Hierarchical schematics (MCU, power, usb-pd, budget, ethernet, radio-io, qwiic)
│   ├── bc-hk1.pretty/            # Custom footprints
│   ├── 3d/                       # Exported STEP / GLB board models and component 3D models
│   └── assembly/                 # BOMs, CPL, assembly drawing PDF, and JLCPCB fabrication/PCBA ZIPs
└── firmware/
    ├── README.md                 # Build, flashing (USB-C & UART0), and bring-up CLI usage
    ├── SPEC.md                   # Bring-up firmware specification & authoritative pinout map
    ├── FIRST_ARTICLE_NOTES.md    # Bench verification log and next-rev notes
    └── main/                     # ESP-IDF v5.5.x progressive bring-up firmware (Stages 0–8)
```

### Quick Links
- **Hardware notes & Qwiic/enclosure details:** [hardware/README.md](hardware/README.md)
- **Two-sided assembly drawing:** [hardware/assembly/assembly-drawing.pdf](hardware/assembly/assembly-drawing.pdf)
- **Full BOM & JLCPCB assembly notes:** [hardware/assembly/bom.csv](hardware/assembly/bom.csv) · [hardware/assembly/README.md](hardware/assembly/README.md) · [hardware/assembly/jlcpcb-smd/README.md](hardware/assembly/jlcpcb-smd/README.md)
- **3D CAD models:** [STEP](hardware/3d/bc-hk1-rev-i.step) · [GLB](hardware/3d/bc-hk1-rev-i.glb)
- **Bring-up firmware & bench log:** [firmware/README.md](firmware/README.md) · [firmware/SPEC.md](firmware/SPEC.md) · [firmware/FIRST_ARTICLE_NOTES.md](firmware/FIRST_ARTICLE_NOTES.md)

---

## Safety Note

This is an experimental, uncertified prototype board, particularly on the **802.3af PoE (48 V) input side** and the **915 MHz RF transmitter**. Do not treat this design as a vetted reference or fabricate it without independently reviewing the schematics, isolation clearances, and local RF regulations.

# BC-HK1 Rev I

[KiCad project](bc-hk1.kicad_pro) · [PCB](bc-hk1.kicad_pcb) · [Qwiic schematic](qwiic.kicad_sch) · [Fusion STEP](3d/bc-hk1-rev-i.step)

## Enclosure and connections

The [Rev I snap-fit enclosure](3d/enclosure/README.md) includes the editable SolidCraft design, two print-oriented STLs and assembly instructions. The lid covers J7 and J8.

J7 and J8 accept standard four-wire Qwiic cables from above the component side. The sockets are 12.00 mm apart, with both keys facing the same way. Looking down with USB-C at the bottom, the footprint centers are shown below. Coordinates are millimetres from the lower-left board datum.

| Socket | X | Y | Nominal unmated height above PCB |
| --- | ---: | ---: | ---: |
| J7 | 10.25 | 17.00 | 4.40 mm |
| J8 | 10.25 | 5.00 | 4.40 mm |

Allow space above each opening for the plug, fingers and cable bend. The populated STEP contains both socket bodies. The 70 × 70 mm outline, R4 corners, 62 mm mounting-hole pitch and 2 mm Ethernet/USB-C overhang carry forward from Rev H. Use 1.60 mm nominal finished board thickness for the enclosure. The KiCad model represents the board as 1.50 mm thick. [HCTL connector drawing](https://datasheet.lcsc.com/datasheet/pdf/5a59185390111d7685f8c4fdd9885988.pdf?productCode=C2845372)

At H4, beside J8, use an M3 screw head up to 5.6 mm in diameter or a nylon washer up to 6.0 mm OD. The nearest exposed signal pad is 3.943 mm from the hole center. A centered 5.6 mm head leaves 1.14 mm nominal radial clearance. A 7 mm metal washer leaves only 0.44 mm before screw play and assembly tolerances. The J8 hold-down reaches within 1.80 mm of the lower PCB edge. Size the enclosure lip at J8 to clear that pad and its solder fillet over the full tolerance range, and check with both cables installed.

## Power and firmware

Both sockets carry the same four signals in cable order, black GND, red PER_3V3, blue SDA and yellow SCL. U8 supplies accessory power once firmware enables GPIO15 after PoE or USB qualification. On USB, full operation requires a 5 V source granting at least 1.5 A. Leave U8 off during USB attach and ROM programming. Start with 25 mA combined external load across both connectors and all daisy-chained boards. This is a design allowance, with no dedicated 25 mA current limiter. [Power and attach requirements](../rev-h/SPEC.md) · [Qwiic standard](https://www.sparkfun.com/qwiic)

The ESP32 uses GPIO4 for SDA and GPIO5 for SCL. The ADG728 current selector (7-bit address 0x4C) stays on the host bus. U12, a TCA9543A at 0x70, separates the HUSB238's VBUS-dependent pull-ups from the accessories. Its interrupt inputs are tied high. GPIO8 retains its boot pull-up and provides an active-low switch reset after boot. [TI switch datasheet](https://www.ti.com/lit/ds/symlink/tca9543a.pdf) · [ADG728 addressing](https://www.analog.com/media/en/technical-documentation/data-sheets/ADG728_729.pdf)

| Byte written to U12 | Selected path |
| --- | --- |
| 0x00 | Both channels disconnected, also the power-on and reset state |
| 0x01 | Channel 0 to the USB PD controller |
| 0x02 | Channel 1 to the shared J7/J8 accessory bus |

Keep U8 off and both channels disconnected at startup. Use channel 0 to qualify USB when VBUS is present. On PoE alone the controller can access U10 and select channel 1 without a response from the USB PD sink. Enable U8, allow the rail and accessories to settle, then select channel 1. Select one channel at a time. Deselect the accessory channel before switching off U8. Use bounded transactions. If an unpowered branch or accessory holds SDA low, pulse GPIO8 low after boot, release it high and reinitialize the bus. Follow the existing VBUS-loss policy for USB detach and downgrade.

Start at 100 kHz. R47/R48 pull the host bus to 3.3 V, and R49/R50 pull the Qwiic branch to PER_3V3, each at 5.6 kΩ. Use unique 7-bit addresses for devices on J7 and J8 and reserve 0x4C and 0x70. With channel 1 selected, the board presents about 2.8 kΩ per line. One accessory with 2.2 kΩ pull-ups brings that to 1.23 kΩ. Two bring it to 790 Ω, which requires about 3.67 mA to hold a line at 0.4 V. For that pair, disable one accessory’s pull-ups, then verify rise time, low-level voltage and combined current with the intended cables.

Power the chain from J7/J8. An independently powered accessory can feed PER_3V3 directly through the red wire or through D6’s protection diodes if it pulls SDA or SCL high while U8 is off. Disconnect independently powered accessories during attach, reset and ROM programming. Connect high-capacitance accessories with power off and check rail droop during startup. [D6 internal circuit](https://www.st.com/resource/en/datasheet/usblc6-2.pdf)

[Assembly package](assembly/README.md) · [Verification and first-article checks](../../verification/rev-i/README.md)

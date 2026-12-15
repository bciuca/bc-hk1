# BC-HK1 Rev I enclosure

[SolidCraft design](bc-hk1.sc) · [Base STL](base.stl) · [Lid STL](lid.stl) · [PCB STEP](../bc-hk1-rev-i.step)

The assembled case measures **79 × 74.4 × 26.1 mm**. Two spring clips hold it closed. Four optional M3 × 12 mm socket-head cap screws pass through the base and board into the lid. The front wall and both connector faces share the same plane, 2 mm beyond the PCB edge.

![Assembled case with the Rev I PCB and flush connectors](assembled.png)

## Printing and assembly

1. Print the STLs as supplied, in millimetres. The base sits on its bottom and the lid on its exterior top. Start with PETG, a 0.4 mm nozzle, 0.2 mm layers and three perimeters. Try without supports. The longest bridge is 7.8 mm across each latch window. The base has 0.55 mm hook ledges and 1.45 mm radial shoulders inside the screw recesses.
2. For screws, clean the four 2.5 mm blind pilots in the lid and tap M3 × 0.5 before fitting the electronics. Aim for at least 7 mm of usable thread within the 11 mm pilot depth. Clear chips from the holes. The screws have 7 mm nominal engagement. No inserts are required.
3. Check that solder joints and clipped leads project less than 3.2 mm under the board. Seat the PCB component side up between the guides, with the ports over the thinner front wall. Align all four mounting holes.
4. Lower the lid straight down over both connectors until both side catches engage. Check that the seam closes without bowing the PCB. If using screws, install them from below and tighten gently in a diagonal sequence. The 6.4 mm diameter recesses are 3.3 mm deep.
5. To open, remove the screws. Press each catch inward through its rectangular side window just far enough to lift the lid past it.

![Base with PCB seated and lid turned over to show the posts, light wells and button openings](open.png)

## Controls and airflow

With the ports facing you, the three top light wells run left to right from D3 (green) to D4 (blue) to D5 (yellow). Look straight down through the 3.3 mm bores. The wells end 0.615 mm above the modeled LEDs. They isolate the lights and limit off-axis visibility. No light pipes are included.

The rear wall has two 1.8 mm wide arched probe openings. **Learn** is nearer the center and **Factory Reset** is nearer the corner. The six 12 × 1.8 mm roof slots sit over the PoE module. The lid covers the Qwiic sockets and debug headers.

## Editing and fit checks

Open `bc-hk1.sc` in SolidCraft. It contains two editable bodies in assembly position with their print faces saved. The PCB appears in the previews only. The origin is the lower-left board datum with the PCB underside at Z = 0. The [board notes](../../README.md) specify a finished thickness of 1.60 mm. To overlay the 1.50 mm STEP model for fit checks, translate it +0.10 mm in Z to align its component side.

| Parameters | Default (mm) | Adjustment |
| --- | --- | --- |
| `PCB`, `LeadRoom` | 1.6, 3.2 | Board thickness and space below it |
| `Front`, `EdgeGap`, `PortGap` | 2, 0.4, 0.45 | Connector projection, board clearance and opening clearance per side |
| `Wall`, `Floor`, `Roof` | 2, 3.5, 2.2 | Side and rear walls, bottom and top |
| `Arm`, `Slide`, `Catch` | 1.3, 0.3, 0.55 | Spring thickness, running gap and inward deflection to release |
| `TapBore`, `TapDepth` | 2.5, 11 | Pilot diameter and depth |
| `LightBore`, `ButtonDia` | 3.3, 1.8 | LED and probe openings |
| `VentWidth`, `VentPitch` | 1.8, 3.5 | Slot width and center spacing |

Keep `Front` at 2 for this board. Changing the floor, lead clearance, cap recess or PCB thickness changes screw engagement. The mounting pattern is 62 × 62 mm. Re-export each body separately using its saved print face after editing.

SolidCraft found no interference between the shells or with the imported PCB solids. One USB-C body imported as an open surface, so its port fit was checked against the [GLB](../bc-hk1-rev-i.glb) as well. Both STL meshes are closed. These are digital checks. Confirm latch action, plug fit, LED visibility and operating temperatures on a physical print.

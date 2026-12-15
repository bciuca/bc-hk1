# BC-HK1 Rev I enclosure

[SolidCraft assembly](bc-hk1.sc) · [Base STL](base.stl) · [Nut-slot lid STL](lid.stl) · [PCB STEP](../bc-hk1-rev-i.step)

The assembled case measures **79 × 74.4 × 24.4 mm**. The floor, roof, sides and rear wall are 2 mm thick. The front wall is 1.6 mm thick and sits flush with both connector faces, 2 mm beyond the PCB edge. Two spring clips hold the case closed. Four optional M3 × 12 mm socket-head cap screws pass through the base and board into M3 hex nuts in the lid.

![Assembled case with the Rev I PCB and flush connectors](assembled.png)

## Viewing the assembly

Open [bc-hk1.sc](bc-hk1.sc) in SolidCraft. The populated Rev I board is embedded as one component. The lid, base, four screws and four nuts are separate components. Toggle the lid's visibility to see the board in place. The fasteners use cosmetic threads.

| Exploded view | Saved camera | What it shows |
| --- | --- | --- |
| Assembly stack | Stack framing | All layers separated along the screw axes |
| Nut loading | Pocket framing | The four nuts lined up with the inward-facing slots |

Return to the assembled position to use the **Ports** or **Screw heads** cameras.

<img src="exploded.png" width="400" alt="Exploded view of the lid, four nuts, populated board, base and four socket-head screws">

## Printing and assembly

1. Print the STLs as supplied, in millimetres. The base sits on its bottom and the lid on its exterior top. Start with PETG, a 0.4 mm nozzle, 0.2 mm layers and three perimeters. Try without supports. The longest bridge is 7.8 mm across each latch window. The base has 0.55 mm hook ledges and 1.45 mm radial shoulders inside the screw recesses.
2. For screws, use four M3 × 0.5 hex nuts measuring 5.5 mm across the flats and 2.4 mm thick. Slide them from the center of the lid toward the front and rear edges into the 5.9 × 2.8 mm slots. Align the threads with the clearance holes. Keep the nuts in place while closing the case. The screws extend 2.7 mm past the seated nuts.
3. Check that solder joints and clipped leads project less than 3.2 mm under the board. Seat the PCB component side up between the guides, with the ports over the thinner front wall. Align all four mounting holes.
4. Lower the lid straight down over both connectors until both side catches engage. Check that the seam closes without bowing the PCB. If using screws, install them from below and tighten gently in a diagonal sequence. The 6.4 mm diameter recesses extend 3.3 mm into the mounting posts, leaving 1.9 mm between each screw head and the PCB.
5. To open, remove the screws. Press each catch inward through its rectangular side window just far enough to lift the lid past it.

![Base with PCB seated and lid turned over to show the posts, light wells and button openings](open.png)

The [tapped-post design](bc-hk1-tapped.sc) and [tapped-post lid STL](lid-tapped.stl) use the same base. For that version only, omit the nuts and tap the 2.5 mm pilots M3 × 0.5 before fitting the electronics. Allow 8.5 mm of usable thread in the 11 mm blind holes.

## Controls and airflow

With the ports facing you, the three top light wells run left to right from D3 (green) to D4 (blue) to D5 (yellow). Each bore tapers from 3.3 mm at the LED to 1.65 mm just below the roof surface. A 0.225 mm bevel gives a 2.1 mm opening at the surface. The outer walls follow the taper to maintain 1.2 mm of material around each bore.

Look straight down to see the LEDs. The wells end 0.2 mm above the modeled LED tops. Check the clearance on the first print before tightening the screws. Increase `LEDGap` if the wells touch the board components.

The rear wall has two 1.8 mm wide arched probe openings. **Learn** is nearer the center and **Factory Reset** is nearer the corner. The six 12 × 1.8 mm roof slots sit over the PoE module. The lid covers the Qwiic sockets and debug headers.

## Editing and fit checks

The origin is the lower-left board datum with the nominal PCB underside at Z = 0. The [board notes](../../README.md) specify a finished thickness of 1.60 mm. The embedded 1.50 mm STEP model is offset +0.10 mm in Z to align its component side.

| Parameters | Default (mm) | Adjustment |
| --- | --- | --- |
| `PCB`, `LeadRoom` | 1.6, 3.2 | Board thickness and space below it |
| `Front`, `EdgeGap`, `PortGap` | 2, 0.4, 0.45 | Connector projection, board clearance and opening clearance per side |
| `Wall`, `Floor`, `Roof` | 2, 2, 2 | Side and rear walls, bottom and top |
| `Arm`, `Slide`, `Catch` | 1.3, 0.3, 0.55 | Spring thickness, running gap and inward deflection to release |
| `NutWidth`, `NutHeight`, `NutSeat` | 5.9, 2.8, 5 | Slot width, height and bearing plane above the PCB underside |
| `BoltBore`, `CapBore`, `CapDepth` | 3.5, 6.4, 3.3 | Shank clearance and head recess diameter and depth |
| `LightBore`, `LightExit` | 3.3, 1.65 | Bore diameters at the LED and just under the bevel. The exit defaults to half the inlet diameter. |
| `LightLip` | 0.225 | Depth of the 45° bevel. Surface diameter equals `LightExit + 2 * LightLip`. |
| `ButtonDia` | 1.8 | Rear probe opening width |
| `LEDGap` | 0.2 | Gap above the LED package tops, modeled at 1.185 mm above the PCB |
| `VentWidth`, `VentPitch` | 1.8, 3.5 | Slot width and center spacing |

Keep `Front` at 2 for this board. Changing the floor, lead clearance, cap recess or PCB thickness changes screw engagement. The mounting pattern is 62 × 62 mm. For printing, export only `Base` and `Lid` separately using their saved print faces.

SolidCraft found no interference between the enclosure parts, fasteners and imported PCB solids. The check skips pairs within the PCB itself. One USB-C body imported as an open surface, so its port fit was checked against the [GLB](../bc-hk1-rev-i.glb) as well. The STL meshes are closed. These are digital checks. Confirm nut fit, latch action, plug fit, LED visibility and operating temperatures on a physical print.

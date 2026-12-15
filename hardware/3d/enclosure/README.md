# BC-HK1 Rev I enclosure

[SolidCraft assembly](bc-hk1.sc) · [Base STL](base.stl) · [Nut-slot lid STL](lid.stl) · [TPU foot STL × 4](foot-tpu.stl) · [PCB STEP](../bc-hk1-rev-i.step)

The case measures **79 × 74.4 × 24.7 mm with feet**. The rigid shell is 23.2 mm high. The floor, roof, sides and rear wall are 2 mm thick. The front wall is 1.6 mm thick and sits flush with both connector faces, 2 mm beyond the PCB edge. Two internal spring clips hold the case closed. Both side walls are continuous. Four optional M3 × 12 mm socket-head cap screws pass through the base and board into M3 hex nuts in the lid. Removable TPU feet cover the heads and grip the desk.

![Assembled case with the Rev I PCB and flush connectors](assembled.png)

## Viewing the assembly

Open [bc-hk1.sc](bc-hk1.sc) in SolidCraft. The populated Rev I board is embedded as one component. The lid, base, four screws, four nuts and four feet are separate components. The assembly opens with just the base and board visible. Show the hidden components in the Browser to see the whole case before using the exploded views. The fasteners use cosmetic threads.

| Exploded view | Saved camera | What it shows |
| --- | --- | --- |
| Assembly stack | Stack framing | All layers separated along the screw axes |
| Nut loading | Pocket framing | The four nuts lined up with the inward-facing slots |
| Remove feet | Screw heads | All four pads pulled away from the screws |

Return to the assembled position to use the **Ports** or **Screw heads** cameras.

<img src="exploded.png" width="400" alt="Exploded view of the lid, four nuts, populated board, base, four socket-head screws and TPU feet">

## PCB retaining tabs

Two tabs on each side of the base hold the board independently of the lid and screws. Each lip reaches 0.3 mm over the edge of the PCB, with 0.2 mm of clearance above a 1.6 mm board. Each spring sits in a shallow recess that leaves 1.2 mm of plastic beneath it.

<img src="pcb-tab.png" width="440" alt="Front left retaining tab over the edge of the seated PCB"> <img src="pcb-tab-section.png" width="350" alt="Cross-section through the rear left tab showing its lip just above the PCB">

To see the fit in SolidCraft, show the **PCB tabs** section and apply the **PCB tab detail** camera. For easier insertion, reduce `TabLip` slightly. Increase `TabPlay` if the lips press on the seated board.

## Concealed lid snaps

A spring on each side of the base engages a blind pocket inside the lid. Each spring is 4.4 mm wide and 9.6 mm tall from the inside floor. The two 45° ramps let the clip flex inward as the lid moves on or off. The pockets are 0.6 mm deep, leaving 1.4 mm of solid material on the outside. There are no latch openings.

To inspect the fit in SolidCraft, return to the assembled position, show the **Internal snaps** section and apply the **Snap detail** camera. Turn the section off with Esc.

<img src="latch-section.png" width="380" alt="Section through the spring and blind pocket, showing the continuous outer wall">

## Removable feet

Print four copies of [foot-tpu.stl](foot-tpu.stl) in flexible TPU, flat sole down and ring up. Use 0.15 mm layers, solid infill and no supports. Try one foot in the printed base before printing the other three.

Each 3 mm foot snaps 1.5 mm into the base and stands 1.5 mm proud. The 7.8 mm neck slides into the 8 mm socket. The 8.4 mm lip flexes inward by 0.2 mm per side as it passes through the opening, then expands into an 8.5 mm groove. Both ramps are 45°. The groove runs all the way around, so the feet can go in at any angle and stay in place with or without screws.

![Section through one mounting screw showing the TPU foot in gold and its lip seated in the base groove](foot-section.png)

If the lip is hard to seat or remove, reduce `FootLip` slightly and reprint one foot. Keep the lip larger than `FootSocket` for retention and smaller than `FootGroove` so it can expand. Check that each pad sits flat and resists a light tug.

![Removable TPU feet pulled away from the screw heads and sockets](feet.png)

## Printing and assembly

1. Print the base and lid as supplied, in millimetres. The base sits on its bottom and the lid on its exterior top. Start with PETG, a 0.4 mm nozzle, 0.2 mm layers and three perimeters. Try without supports. The blind pockets have 0.6 mm ledges. The stepped screw recesses have 0.8 and 1.45 mm radial shoulders. Try closing and reopening the empty shell before installing the electronics.
2. For screws, use four M3 × 0.5 hex nuts measuring 5.5 mm across the flats and 2.4 mm thick. Slide them from the center of the lid toward the front and rear edges into the 5.9 × 2.8 mm slots. Align the threads with the clearance holes. Keep the nuts in place while closing the case. The screws extend 3 mm past the seated nuts.
3. Check that solder joints and clipped leads project less than 2 mm under the board. The longest modeled Ethernet and PoE pins project 1.315 mm, leaving 0.685 mm to the floor. Lower the PCB component side up, with the ports over the thinner front wall. Align the four mounting holes and press evenly on the bare PCB edges near the tabs until all four lips snap over the board. Check that the board sits flat on its posts.
4. Lower the lid straight down over both connectors until both side catches engage. Check that the seam closes without bowing the PCB. If using screws, install them from below and tighten gently in a diagonal sequence. The 2.4 mm deep head recess leaves 1.6 mm of plastic between each head and the PCB.
5. Press each foot into its socket until the pad sits flat against the base. The 3 mm high screw heads project 0.6 mm below the base and have 0.3 mm clearance inside the feet.
6. To open, peel the feet away by their outer rims and remove the screws. Hold the base by its lower edges and pull the lid straight up. If needed, start one side with a thin plastic pick at the middle of the existing seam, then ease the other side up. Keep the pick shallow and the lid level to clear both connectors.
7. To remove the board, ease the two short tabs on one side toward the wall with a plastic pick. Raise that board edge just past the lips, then free the opposite side. Avoid pulling on the connectors.

![Base with PCB seated and lid turned over to show the posts, light wells and button openings](open.png)

The [tapped-post design](bc-hk1-tapped.sc) and [tapped-post lid STL](lid-tapped.stl) use the same base. For that version only, omit the nuts and tap the 2.5 mm pilots M3 × 0.5 before fitting the electronics. Allow 8.8 mm of usable thread in the 11 mm blind holes.

## Controls and airflow

With the ports facing you, the three top light wells run left to right from D3 (green) to D4 (blue) to D5 (yellow). Each bore tapers from 3.3 mm at the LED to 1.65 mm just below the roof surface. A 0.225 mm bevel gives a 2.1 mm opening at the surface. The outer walls follow the taper to maintain 1.2 mm of material around each bore.

Look straight down to see the LEDs. The wells end 0.2 mm above the modeled LED tops. Check the clearance on the first print before tightening the screws. Increase `LEDGap` if the wells touch the board components.

The rear wall has two 1.8 mm wide arched probe openings. **Learn** is nearer the center and **Factory Reset** is nearer the corner. The six 12 × 1.8 mm roof slots sit over the PoE module. The lid covers the Qwiic sockets and debug headers.

## Editing and fit checks

The origin is the lower-left board datum with the nominal PCB underside at Z = 0. The [board notes](../../README.md) specify a finished thickness of 1.60 mm. The embedded 1.50 mm STEP model is offset +0.10 mm in Z to align its component side.

| Parameters | Default (mm) | Adjustment |
| --- | --- | --- |
| `PCB`, `LeadRoom` | 1.6, 2 | Board thickness and space below it |
| `Front`, `EdgeGap`, `PortGap` | 2, 0.4, 0.45 | Connector projection, board clearance and opening clearance per side |
| `Wall`, `Floor`, `Roof` | 2, 2, 2 | Side and rear walls, bottom and top |
| `TabInset`, `TabWidth`, `TabArm` | 12, 3.2, 0.85 | PCB tab center distance from the nearest front or rear board edge, tab width and spring thickness |
| `TabGap`, `TabLip`, `TabPlay` | 0.25, 0.3, 0.2 | Side clearance, overlap onto the PCB and vertical clearance above it |
| `TabRelief` | 0.8 | Recess depth below the inside floor at the tab root |
| `Arm`, `Slide`, `Catch` | 1.2, 0.4, 0.35 | Spring thickness, running gap and nominal inward travel |
| `ClipWidth`, `ClipY`, `LatchZ` | 4.4, 35, 6.7 | Spring width, position along each side and snap center height above the PCB underside |
| `LatchDepth`, `LatchPlay` | 0.6, 0.2 | Blind pocket depth and vertical clearance on each side of the ramp at the wall |
| `NutWidth`, `NutHeight`, `NutSeat` | 5.9, 2.8, 5 | Slot width, height and bearing plane above the PCB underside |
| `BoltBore`, `CapBore`, `CapDepth` | 3.5, 6.4, 2.4 | Shank clearance and head recess diameter and depth |
| `FootOD`, `FootRise`, `FootPlug` | 10.2, 1.5, 1.5 | Pad diameter, exposed height and insertion depth. `FootPlug` defaults to `3 mm - FootRise`. |
| `FootSocket`, `FootNeck` | 8, 7.8 | Socket and neck diameters. Socket depth is `FootPlug + 0.2 mm`. |
| `FootLip`, `FootGroove`, `LipCenter` | 8.4, 8.5, 0.9 | Lip and groove diameters and their common center depth from the base exterior |
| `FootPocket`, `FootSole` | 6.2, 0.6 | Head pocket diameter and TPU thickness under the pocket |
| `LightBore`, `LightExit` | 3.3, 1.65 | Bore diameters at the LED and just under the bevel. The exit defaults to half the inlet diameter. |
| `LightLip` | 0.225 | Depth of the 45° bevel. Surface diameter equals `LightExit + 2 * LightLip`. |
| `ButtonDia` | 1.8 | Rear probe opening width |
| `LEDGap` | 0.2 | Gap above the LED package tops, modeled at 1.185 mm above the PCB |
| `VentWidth`, `VentPitch` | 1.8, 3.5 | Slot width and center spacing |

Keep `Front` at 2 for this board. Changing the floor, lead clearance, cap recess or PCB thickness changes screw engagement. The mounting pattern is 62 × 62 mm. Export `Base`, `Lid` and one `H1 TPU foot` separately using their saved print faces.

SolidCraft found no interference with the lid and feet seated. The check skips pairs within the PCB itself and does not simulate spring or TPU flex. One USB-C body imported as an open surface, so its port fit was checked against the [GLB](../bc-hk1-rev-i.glb) as well. The STL meshes are closed. These are digital checks. Confirm foot retention, nut fit, latch action, plug fit, LED visibility and operating temperatures on a physical print.

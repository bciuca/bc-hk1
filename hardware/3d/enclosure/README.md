# BC-HK1 Rev I enclosure

[SolidCraft assembly](bc-hk1.sc) · [Base STL](base.stl) · [Nut-slot lid STL](lid.stl) · [TPU foot STL × 4](foot-tpu.stl) · [PCB STEP](../bc-hk1-rev-i.step)

The case measures **74 × 74 × 24.7 mm with feet**. The rigid shell is 23.2 mm high. It follows the Rev B footprint with 6 mm corner radii and 1.6 mm walls. The 70 mm square PCB sits 0.4 mm from each inner wall, with local stops at the sides. Both connector faces sit flush with the front. The floor and roof are 2 mm thick.

Print the base and lid as a matched pair. Four concealed catches in the seam hold the lid on. Four optional M3 × 12 mm socket-head cap screws pass through the base and board into hex nuts in the lid. Removable TPU feet cover the heads and grip the desk.

![Assembled case with the Rev I PCB and flush connectors](assembled.png)

## Viewing the assembly

Open [bc-hk1.sc](bc-hk1.sc) in SolidCraft. The populated Rev I board is embedded as one component. The lid, base, four screws, four nuts and four feet are separate components. Hide the lid in the Browser to inspect the board. Restore all components before using the exploded views. The fasteners use cosmetic threads.

| Exploded view | Saved camera | What it shows |
| --- | --- | --- |
| Assembly stack | Stack framing | All layers separated along the screw axes |
| Nut loading | Pocket framing | The four nuts lined up with the inward-facing slots |
| Remove feet | Screw heads | All four pads pulled away from the screws |

Return to the assembled position to use the **Ports** or **Screw heads** cameras.

<img src="exploded.png" width="400" alt="Exploded view of the lid, four nuts, populated board, base, four socket-head screws and TPU feet">

## Lip and concealed snaps

The base lip rises 2.9 mm into the lid along all four walls, with breaks for the ports, button probes and corner bosses. The 0.75 mm thick lip fits into a 0.9 mm recess. The nominal clearance is 0.15 mm per side and at each end, with 0.2 mm above the lip. Each lid boss joins both adjacent walls. The nut slots face inward.

Two 7 mm wide ridges on each side of the lid engage blind grooves in the base lip. Each ridge has 45° ramps and engages by 0.25 mm. The PCB ledges reinforce the lip behind the grooves. The outside of the lid stays continuous over each catch, with no freestanding arms or release holes.

<img src="inside.png" width="480" alt="Base with perimeter lip and recessed catches"> <img src="latch-section.png" width="340" alt="Section through the lid ridge and the groove in the base lip">

Show the **Internal snaps** section and apply the **Snap detail** camera in SolidCraft. Turn the section off with Esc. For a tighter or looser locating fit, decrease or increase `LipFit`. Adjust `Catch` separately to change how far the lid must flex. Re-export both parts when changing the fit.

## Wall-mounted PCB retainers

Four 9 mm wide ledges grow directly from the base lip. With the ports facing you, the left ledges overlap the board by 0.35 mm and the right ones by 0.2 mm. The additional height under the left ledges lets you tilt the PCB into place. A low step on the left and stops on the right center the seated PCB. **Do not press the PCB straight down through the ledges or pry them outward.**

<img src="pcb-tab.png" width="430" alt="Right rear ledge over the seated PCB"> <img src="pcb-tab-section.png" width="355" alt="Left loading ledge and low locating step in section">

Use the **PCB tabs** section with the **PCB tab detail** camera to inspect the left ledge.

## Removable feet

Print four copies of [foot-tpu.stl](foot-tpu.stl) in flexible TPU, flat sole down and ring up. Use 0.15 mm layers, solid infill and no supports. Try one foot in the printed base before printing the other three.

Each 3 mm foot snaps 1.5 mm into the base and stands 1.5 mm proud. The 7.8 mm neck slides into the 8 mm socket. The 8.4 mm lip flexes inward by 0.2 mm per side as it passes through the opening, then expands into an 8.5 mm groove. Both ramps are 45°. The groove runs all the way around, so the feet can go in at any angle and stay in place with or without screws.

![Section through one mounting screw showing the TPU foot in gold and its lip seated in the base groove](foot-section.png)

If the lip is hard to seat or remove, reduce `FootLip` slightly and reprint one foot. Keep the lip larger than `FootSocket` for retention and smaller than `FootGroove` so it can expand. Check that each pad sits flat and resists a light tug.

![Removable TPU feet pulled away from the screw heads and sockets](feet.png)

## Printing and assembly

1. Print the base and lid as supplied, in millimetres. The base sits on its bottom and the lid on its exterior top. Start with PETG, a 0.4 mm nozzle, 0.2 mm layers and three perimeters. Use variable line widths and inspect the sliced rim for continuous paths along the 0.7 mm lid edge and 0.75 mm base lip. Try without supports. The blind grooves are 0.45 mm deep. The stepped screw recesses have 0.8 and 1.45 mm radial shoulders. Try closing and reopening the empty shell before installing the electronics.
2. For screws, use four M3 × 0.5 hex nuts measuring 5.5 mm across the flats and 2.4 mm thick. Slide them from the center of the lid toward the front and rear edges into the 5.9 × 2.8 mm slots. Align the threads with the clearance holes. Keep the nuts in place while closing the case. The screws extend 3 mm past the seated nuts.
3. Check that solder joints and leads project less than 2 mm below the PCB. The longest modeled Ethernet and PoE pins project 1.315 mm, leaving 0.685 mm to the floor.
4. Face the ports toward you and keep the components up. Tilt the board with the right edge about 4 mm higher. Slide the left edge under both left ledges, above the small locating step. Shift the board about 0.26 mm left of the mounting hole centers.
5. Lower the right edge past the right ledges onto its posts. Keep the left edge just above the step. Slide the board right under the two right ledges, then lower the left edge inside the step. Confirm all four holes line up and the board sits flat.
6. Guide the lid straight down over both connectors. Press along each side at the catches until the seam seats evenly. If using screws, tighten gently in a diagonal sequence. The 2.4 mm deep recess leaves 1.6 mm of plastic between each head and the PCB.
7. Press each foot into its socket until the pad sits flat against the base. The 3 mm high screw heads project 0.6 mm below the base and have 0.3 mm clearance inside the feet.

To open the case, peel off the feet and remove the screws. Ease the lid sides outward at the seam with a thin plastic pick and lift evenly. To remove the PCB, lift the left edge just over the step, slide left, raise the right edge past its ledges and slide out to the right. Keep tools away from the connectors and components.

![Base with PCB seated and lid turned over to show the posts, light wells and button openings](open.png)

The [tapped-post design](bc-hk1-tapped.sc) and [tapped-post lid STL](lid-tapped.stl) use the same base. For that version only, omit the nuts and tap the 2.5 mm pilots M3 × 0.5 before fitting the electronics. Allow 8.8 mm of usable thread in the 11 mm blind holes.

## Controls and airflow

With the ports facing you, the three top light wells run left to right from D3 (green) to D4 (blue) to D5 (yellow). Each bore tapers from 3.3 mm at the LED to 1.65 mm just below the roof surface. A 0.225 mm bevel gives a 2.1 mm opening at the surface. The outer walls follow the taper to maintain 1.2 mm of material around each bore.

Look straight down to see the LEDs. The nut-slot lid includes a 0.6 mm extension around each LED and a rib between the wells. The tapped lid retains the original 0.2 mm clearance above the LED tops. Check the clearance on the first print before tightening the screws. Increase `LEDGap` if the wells touch the board components.

The rear wall has two 1.8 mm wide arched openings. Allow about 3 mm of straight probe reach to the switches. **Learn** is nearer the center and **Factory Reset** is nearer the corner. The six 12 × 1.8 mm roof slots sit over the PoE module. The lid covers the Qwiic sockets and debug headers.

## Editing and fit checks

The origin is the lower-left board datum with the nominal PCB underside at Z = 0. The [board notes](../../README.md) specify a finished thickness of 1.60 mm. The embedded 1.50 mm STEP model is offset +0.10 mm in Z to align its component side.

| Parameters | Default (mm) | Adjustment |
| --- | --- | --- |
| `PCB`, `LeadRoom` | 1.6, 2 | Board thickness and space below it |
| `Front`, `EdgeGap`, `PortGap` | 2, 0.4, 0.45 | Connector projection, board clearance and opening clearance per side |
| `Wall`, `Floor`, `Roof` | 1.6, 2, 2 | Side and rear walls, bottom and top |
| `Corner`, `SideSpace` | 6, 0.4 | Outside radius and side clearance. `SideSpace` follows `EdgeGap`. |
| `LipRise`, `LipReach`, `LipFit` | 2.9, 0.75, 0.15 | Overlap height, base lip thickness and clearance per side |
| `Catch`, `CatchWidth`, `CatchY` | 0.25, 7, 17.5 | Engagement, ridge width and distance of each ridge and ledge from the nearer PCB end |
| `Pocket`, `CatchPlay` | 0.45, 0.08 | Groove depth and nominal vertical clearance at each ramp |
| `TabWidth`, `LoadLip`, `TabLip` | 9, 0.35, 0.2 | Ledge width, left overlap and right overlap |
| `TabGap`, `TabStop` | 0.12, 0.2 | Lateral clearance at the board stops and height of the left step |
| `LoadGap`, `TabPlay` | 0.5, 0.22 | Vertical clearance above the left and right PCB edges |
| `NutWidth`, `NutHeight`, `NutSeat` | 5.9, 2.8, 5 | Slot width, height and bearing plane above the PCB underside |
| `BoltBore`, `CapBore`, `CapDepth` | 3.5, 6.4, 2.4 | Shank clearance and head recess diameter and depth |
| `FootOD`, `FootRise`, `FootPlug` | 10.2, 1.5, 1.5 | Pad diameter, exposed height and insertion depth. `FootPlug` defaults to `3 mm - FootRise`. |
| `FootSocket`, `FootNeck` | 8, 7.8 | Socket and neck diameters. Socket depth is `FootPlug + 0.2 mm`. |
| `FootLip`, `FootGroove`, `LipCenter` | 8.4, 8.5, 0.9 | Lip and groove diameters and their common center depth from the base exterior |
| `FootPocket`, `FootSole` | 6.2, 0.6 | Head pocket diameter and TPU thickness under the pocket |
| `LightBore`, `LightExit` | 3.3, 1.65 | Bore diameters at the LED and just under the bevel. The exit defaults to half the inlet diameter. |
| `LightLip` | 0.225 | Depth of the 45° bevel. Surface diameter equals `LightExit + 2 * LightLip`. |
| `ButtonDia` | 1.8 | Rear probe opening width |
| `LEDGap` | 0.2 | Gap before the nut-slot lid’s 0.6 mm extension |
| `VentWidth`, `VentPitch` | 1.8, 3.5 | Slot width and center spacing |

Keep `Front` at 2 for this board. Changing the floor, lead clearance, cap recess or PCB thickness changes screw engagement. The mounting pattern is 62 × 62 mm. Export `Base`, `Lid` and one `H1 TPU foot` separately using their saved print faces.

SolidCraft found no interference with the lid and feet seated. The board cleared the base at 16 sampled insertion positions. The check skips pairs within the PCB itself and does not simulate wall or TPU flex. One USB-C body imported as an open surface, so its port fit was checked against the [GLB](../bc-hk1-rev-i.glb) as well. The STL meshes are closed. These are digital checks. Confirm foot retention, nut fit, latch action, plug fit, LED visibility and operating temperatures on a physical print.

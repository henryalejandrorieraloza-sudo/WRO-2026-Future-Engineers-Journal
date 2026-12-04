# Models — 3D-printed parts of *Enner Valencia*

This folder contains every printed part of the car, ready to slice and print, plus the CAD history of the chassis. With these files, the [custom PCB](../schemes/README.md) and the [BOM](../schemes/README.md#1-bill-of-materials-bom), another team can build the same car.

<div align="center">
  <img src="enner_valencia_cad.png" alt="Enner Valencia full CAD assembly" width="520">
  <br><em>Full CAD assembly of the final car (chassis v4). The front protrusion is visible below the wheelbase. It adds length to the car (17.5 cm in total) and does not carry the camera — see <a href="../README.md#51-chassis">main README §5.1</a> for why we added it.</em>
</div>

| File / folder | Content |
|---|---|
| [`stl/`](stl) | **28 STL files**: 26 printed parts (including the `front_protrusion` piece), 2 tyre moulds (chassis v4), in millimetres |
| [`images/`](images) | A render of each part, with the same name as its STL |
| [`iterations/`](iterations) | CAD screenshots of chassis v1, v2, v3 and v4 |
| [`enner_valencia_cad.png`](enner_valencia_cad.png) | Render of the full assembly |
| [`ENNER_VALENCIA_FINAL.step`](ENNER_VALENCIA_FINAL.step) | **Full STEP assembly**, in the repository (≈48 MB) — open in Fusion 360, Onshape, FreeCAD or any CAD program to modify the design. Mirror: [Google Drive](https://drive.google.com/file/d/1aaY1A9l4ixG30ZYil1j6IyQeutMKyjOB/view?usp=sharing) |

---

## 1. Main dimensions

| | Value |
|---|---|
| Car length × width × height | **17.5 cm × 9 cm × 6 cm** (rule limit: 30 × 20 × 30 cm) |
| Mass (ready to run, with battery) | **248 g**, weighed on 23 Nov 2026 (rule limit: 1.5 kg) |
| Printed base plate | 120 mm × 70 mm |
| Wheels | 36 mm printed hub + cast silicone tyre ≈ 41 mm outside diameter |
| Steering | 12-tooth pinion, module 1 mm, on a 68 mm rack |
| Differential | 1 : 1 between the motor gear and the differential gear (20 teeth each, both 22 mm outside diameter) |

Dimensions in the table above were measured on the STL files and on the real car.

---

## 2. Part list

All parts are in [`stl/`](stl). The "Qty" column is the number of copies needed for one car. The 26 distinct parts add up to **38 printed pieces per car** (sum of the Qty column). The 8 tyre-mould copies (4 inner + 4 outer) are not part of the car.

### Chassis and supports

| Part | Render | Qty | Size (mm) | Function |
|---|---|---|---|---|
| [`base.stl`](stl/base.stl) | <img src="images/base.png" height="110"> | 1 | 120 × 70 × 23 | Main printed plate: holds the steering at the front, the differential at the rear and the PCB on top |
| [`pcb_big_support_left.stl`](stl/pcb_big_support_left.stl) | <img src="images/pcb_big_support_left.png" height="110"> | 1 | 11 × 22 × 28 | Raises the PCB above the drive train (left side) |
| [`pcb_big_support_right.stl`](stl/pcb_big_support_right.stl) | <img src="images/pcb_big_support_right.png" height="110"> | 1 | 11 × 22 × 28 | Same, right side |
| [`pcb_front_support.stl`](stl/pcb_front_support.stl) | <img src="images/pcb_front_support.png" height="110"> | 2 | 6 × 6 × 26 | Front standoffs for the PCB |
| [`front_spacer.stl`](stl/front_spacer.stl) | <img src="images/front_spacer.png" height="110"> | 2 | 8 × 7 × 3 | Spacers between base and steering parts |
| [`rear_spacer.stl`](stl/rear_spacer.stl) | <img src="images/rear_spacer.png" height="110"> | 2 | 10 × 30 × 3 | Spacers between base and differential support |

### Steering (rack and pinion)

| Part | Render | Qty | Size (mm) | Function |
|---|---|---|---|---|
| [`servo_bracket.stl`](stl/servo_bracket.stl) | <img src="images/servo_bracket.png" height="110"> | 1 | 33 × 18 × 23 | Holds the MG90 servo with screws so its case cannot move (the problem of the first SG90 mount) |
| [`steering_gear.stl`](stl/steering_gear.stl) | <img src="images/steering_gear.png" height="110"> | 1 | Ø 14 × 13 | 12-tooth pinion, module 1 mm, mounted on the servo horn |
| [`gear_rack.stl`](stl/gear_rack.stl) | <img src="images/gear_rack.png" height="110"> | 1 | 68 × 8 × 5 | Rack, module 1 mm; moves both knuckles together |
| [`left_steering_knuckle.stl`](stl/left_steering_knuckle.stl) | <img src="images/left_steering_knuckle.png" height="110"> | 1 | 21 × 21 × 25 | Left front wheel pivot |
| [`right_steering_knuckle.stl`](stl/right_steering_knuckle.stl) | <img src="images/right_steering_knuckle.png" height="110"> | 1 | 21 × 21 × 25 | Right front wheel pivot |

### Drive train (differential)

| Part | Render | Qty | Size (mm) | Function |
|---|---|---|---|---|
| [`motor_gear.stl`](stl/motor_gear.stl) | <img src="images/motor_gear.png" height="110"> | 1 | Ø 22 × 8 | Gear on the N20 shaft, 20 teeth |
| [`motor_restrain.stl`](stl/motor_restrain.stl) | <img src="images/motor_restrain.png" height="110"> | 1 | 24 × 10 × 6 | Clamp that holds the N20 motor against the base |
| [`differential_support.stl`](stl/differential_support.stl) | <img src="images/differential_support.png" height="110"> | 2 | 18 × 30 × 25 | Holds the differential and the rear axle |
| [`differential_gear.stl`](stl/differential_gear.stl) | <img src="images/differential_gear.png" height="110"> | 1 | Ø 22 × 5 | Ring gear, 20 teeth, driven 1 : 1 by the motor gear |
| [`differential_box.stl`](stl/differential_box.stl) | <img src="images/differential_box.png" height="110"> | 1 | 27 × 20 × 12 | Housing of the bevel gears |
| [`diff_bevel_gear.stl`](stl/diff_bevel_gear.stl) | <img src="images/diff_bevel_gear.png" height="110"> | 4 | Ø 13 × 4 | Bevel gears that let the rear wheels turn at different speeds in corners |
| [`diff_big_axle.stl`](stl/diff_big_axle.stl) | <img src="images/diff_big_axle.png" height="110"> | 2 | 45 × Ø 3.3 | Cross axle of the differential |
| [`diff_small_axle.stl`](stl/diff_small_axle.stl) | <img src="images/diff_small_axle.png" height="110"> | 2 | 7 × 7 × 7 | Short axles of the spider gears |

> **Note:** `stl/motor_gear.stl`, `stl/differential_gear.stl` and their images (`images/motor_gear.png`, `images/differential_gear.png`) still show the earlier 30-tooth model. The real gears have 20 teeth each. Re-export them from CAD with 20 teeth before using these files.

### Wheels

| Part | Render | Qty | Size (mm) | Function |
|---|---|---|---|---|
| [`front_wheel.stl`](stl/front_wheel.stl) | <img src="images/front_wheel.png" height="110"> | 2 | Ø 36 × 10 | Front hub; the silicone tyre is cast on it (see [tyres](#4-custom-silicone-tyres)) |
| [`rear_wheel.stl`](stl/rear_wheel.stl) | <img src="images/rear_wheel.png" height="110"> | 2 | Ø 36 × 11 | Rear hub, keyed to the differential output |

### Front protrusion

| Part | Render | Qty | Size (mm) | Function |
|---|---|---|---|---|
| [`front_protrusion.stl`](stl/front_protrusion.stl) | <img src="images/front_protrusion.png" height="110"> | 1 | 31 × 65 × 1 | Front protrusion of chassis v4: a separate plate screwed to the front of the base with the same screws that fasten the ESP32 to the base, so no holes or new base are needed. It adds length to the car and is **part of the car** |

> The plate's top face touches the bottom face of the base (Z = 0 mm). The plate extends 1 mm below the base (Z = -1 mm in the STL).

### Sensor and camera mounts

| Part | Render | Qty | Size (mm) | Function |
|---|---|---|---|---|
| [`front_sensor_bracket.stl`](stl/front_sensor_bracket.stl) | <img src="images/front_sensor_bracket.png" height="110"> | 1 | 48 × 27 × 10 | Front TOF sensor |
| [`rear_sensor_bracket.stl`](stl/rear_sensor_bracket.stl) | <img src="images/rear_sensor_bracket.png" height="110"> | 1 | 48 × 8 × 39 | Rear TOF sensor |
| [`sensor_bracket.stl`](stl/sensor_bracket.stl) | <img src="images/sensor_bracket.png" height="110"> | 2 | 13 × 20 × 22 | Left and right TOF sensors, **1.5 cm higher** than on chassis 1 so the beam no longer passes over the 10 cm wall |
| [`camera_bracket.stl`](stl/camera_bracket.stl) | <img src="images/camera_bracket.png" height="110"> | 1 | 32 × 6 × 17 | OV2640 camera mount, facing forward and slightly down |

> Quantities of 2 or 4 come from the car's symmetry (two side TOF sensors, two front standoffs, four bevel gears in a differential). Check them against the [full CAD](#models--3d-printed-parts-of-enner-valencia) before printing.

### Printing notes

- **Printer:** every 3D-printed part was printed on a **Bambu Lab X1 Carbon**.
- **Material:** PLA (white and black parts in the photos).
- **Gears (pinion, rack, differential):** print flat on the bed, with a fine layer height so the teeth are clean; they were designed with module 1 mm so the pinion and the rack mesh without filing.
- **Tolerances:** chassis v3 has clearances adjusted so that moving parts (knuckles, rack, gears) turn freely without wobbling. If your printer over-extrudes, test the pinion on the rack before printing everything.
- **Fasteners:** every part of v3 is joined with **screws**; no tape or glue is needed.

---

## 3. Design iterations

| Version | CAD | Printed | Steering | What we learned |
|---|---|---|---|---|
| **v1** | <img src="iterations/cad_v1.png" height="200"> | <img src="../other/mechanical-iterations/printed_v1.jpg" height="200"> | Classic Ackermann with tie rods | First complete chassis; the SG90 servo moved inside its mount (journal Problem 8) |
| **v2** | <img src="iterations/cad_v2.png" height="200"> | <img src="../other/mechanical-iterations/printed_v2.jpg" height="200"> | Ackermann driven by a steering rack | Too much friction in the linkage: the servo could not complete its travel and **three servos were damaged** pushing against it |
| **v3** | <img src="iterations/cad_v3.png" height="200"> | <img src="../other/mechanical-iterations/printed_v3.jpg" height="200"> | **Parallel steering with rack and pinion** | Simple, reliable, prints well, nothing is held with tape |
| **v4 (final)** | <img src="iterations/cad_v4.png" height="200"> | — | Parallel steering with rack and pinion (unchanged from v3) | Front protrusion added (screwed to the base), car now **17.5 cm** long, to enlarge the parking-lot space (see [main README §5.1](../README.md#51-chassis)); side TOF sensors confirmed straight (0°) instead of angled, which is what made them reliable on the black wall (journal Phase 10); `rear_spacer`, `differential_support` and `diff_big_axle` are now printed **in pairs** (qty 2) instead of one |


<div align="center">
  <img src="../other/mechanical-iterations/printed_iterations_detailed.png" alt="All printed iterations, labelled" width="700">
  <br><em>Parts from every iteration, labelled: bases v1 to v3 (steering geometry and sensor placement), differential gears and box, bevel gears and axles printed until the tolerances were right, front, rear and side sensor brackets, the v2 steering rack and arm, PCB front supports, and the top plate used for testing before the PCB arrived.</em>
</div>

**Changes from v2 to v3**

1. **Steering:** Ackermann with a steering rack → parallel steering with a **12-tooth, module 1 mm pinion** on the servo and a **module 1 mm rack**. The Ackermann linkage damaged three servos; the new mechanism has fewer joints and almost no friction. Details and trade-offs in the [main README §5.3](../README.md#53-steering).
2. **Tolerances** corrected so moving parts are neither loose nor stuck: just enough clearance to turn freely.
3. **Sizes adapted in the CAD** instead of improvised fixes on the printed parts: everything that was adapted by hand on v2 is now part of the v3 base.
4. **Better camera mount** and **better servo mount**, both screwed to the base.
5. **No tape:** in v2 some parts were held with tape, which showed that the design was not complete. In v3 every joint is a screw.

---

## 4. Custom silicone tyres

The tyres are cast in **printed moulds** with two-part silicone rubber, so they have more grip on the mat than printed plastic and we can make spares ourselves.

| Mould file | Render | Qty | Content |
|---|---|---|---|
| [`inner_wheel_mould.stl`](stl/inner_wheel_mould.stl) | <img src="images/inner_wheel_mould.png" height="110"> | 4 | Inner half of the tyre mould — the hub sits in this half while the silicone cures |
| [`outer_wheel_mould.stl`](stl/outer_wheel_mould.stl) | <img src="images/outer_wheel_mould.png" height="110"> | 4 | Outer half of the mould — closes over the inner half, leaving the tyre-shaped ring to fill with silicone |

| Step | Photo | What we do |
|---|---|---|
| 1. Moulds | <img src="../other/tyres/printed_molds_1.jpg" height="140"> <img src="../other/tyres/printed_molds_2.jpg" height="140"> | Print **4 inner and 4 outer** moulds (the hub sits in the middle, the silicone fills the ring around it) — STL files above |
| 2. Material | <img src="../other/tyres/tyres_step_1.jpg" height="140"> | **C25 silicone rubber**, part A (base) and part B (catalyst) |
| 3. Preparation | <img src="../other/tyres/tyres_step_2.jpg" height="140"> | Scale, cup, stirring stick, dropper and the moulds |
| 4. Weigh part A | <img src="../other/tyres/tyres_step_3.jpg" height="140"> | **30 g** of part A on a gram scale |
| 5. Add part B | <img src="../other/tyres/tyres_step_4.jpg" height="140"> | **23 drops** of part B, from the formula below |
| 6. Mix and pour | <img src="../other/tyres/tyres_step_5.jpg" height="140"> | Mix until most bubbles are gone, then pour into the moulds |
| 7. Cure | — | Wait **5–6 hours** until it is hard, then remove the tyres from the moulds |

**Catalyst formula**

<img src="../other/tyres/silicone_formula.png" alt="B = 3/4 A" height="60">

`B = ¾ · A`, where **A** is the mass of part A in grams and **B** the number of drops of part B. For A = 30 g, B = 22.5 → **23 drops**. Using a fixed formula makes every batch cure the same way, so all four tyres have the same hardness and grip.

---

## 5. Assembly order

1. Print all parts (section 2).
2. Cast the four tyres on the hubs (section 4).
3. Mount the N20 motor with `motor_restrain`, then the `differential_support`, the differential and the rear wheels.
4. Screw the `servo_bracket` and the MG90 to the front of the base; fit the pinion on the servo with the servo at its **centre**, then the rack and the two knuckles with the wheels straight.
5. Mount the four TOF brackets and the camera bracket.
6. Fix the PCB on its supports and connect everything following the [wiring diagram](../schemes/README.md#3-wiring-diagram).
7. Run [`servo_test`](../src/hardware-tests/servo_test) to measure the steering centre and limits before driving.

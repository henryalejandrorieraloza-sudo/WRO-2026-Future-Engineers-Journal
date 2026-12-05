# Obstacle camera v4.19 (`obstacle_camera_v4_19.ino`)

Sketch for the **ESP32-S3-CAM** (emakefun board, OV2640 camera, 160° lens) that looks at the track and tells the Arduino Nano where the **pillars** and the **floor lines** are. It is the vision half of the Obstacle Challenge; the driving half is [`obstacle_challenge`](../obstacle_challenge/README.md) (version 2).

**Version 4.19, 4 Dec 2026.** It replaces [`obstacle_camera_v3_2`](../obstacle_camera_v3_2/README.md) (22 Nov), the camera of runs 1–3 in `docs/TESTS.md`. The resolution (160 × 120) and the 14-field message are the same, so the Nano reads it the same way. The history of every change from v4.10 to v4.19 is at the top of the sketch, with the measured numbers behind each one.

## What changed from v3.2

| Item | v3.2 (22 Nov) | v4.19 (this sketch) |
|---|---|---|
| Colours judged on | the raw picture | a picture **corrected with the white floor of the same frame** (white balance + brightness), so the thresholds keep working when the light changes |
| Floor gains | — | three sets: pillars (all floor samples, spread ≤ 1.45), blue line (spread ≤ 2.30), orange line (greenish floor samples only) |
| Red pillar | one threshold | two levels: strong red pixels are seeds, weaker reddish pixels that touch them join (`growColor`), small holes are closed. A measured range that is **never red** (the false red patch: H 341–30, S 80–165, V 42–145) is excluded |
| Green pillar | V ≥ 60 | also the **dark olive** green of the 30 Nov pillars (V ≥ 44 with strict hue and saturation), with the same two-level grow |
| Cleaning before the blocks | — | `cleanPillarColors()` erases red / green patches that can never be a pillar: specks (< 60 px), thin 1–2 px parts, scattered texture (< 30 % of its box), patches whose base is above row 58 |
| Parking wall | magenta majority vote | red + magenta patch **much wider than tall** (width ≥ 1.2 × height) = wall, never a pillar |
| Blue line | one threshold | starts at H 160 (the lens corners of the floor are H 105–148), grows into the line in shadow (navy / purple) and under lamp glare (pale blue), must cover ≥ 65 % of its columns |
| Orange line | biggest patch only | patches in a band of 5 rows around the biggest one are merged; a faded tan part and a pink edge stripe join the line |
| Line contrast | V channel | **green** channel (an orange line in warm light is as bright as the floor in V) |
| Focal length | `FOCAL_PX` 50 | red **53.5**, green **47.5** (re-calibrated 30 Nov); `X_CENTER_OFFSET` **−3** px |
| Camera clock | 10 MHz | **20 MHz** (`XCLK_FREQ_HZ`), for more frames per second; 16 MHz if the camera does not start |

**Measured on 473 usable pictures** of the team's track picture set (v4.15 → v4.17, from the sketch header): pictures with any confusion 282 → 72; false red pixels 45,710 → 1,439; false green 29,689 → 3,799; blue line found in 96 of 100 pictures (was 84); orange line found in 82 of 82 (was 56); the pillar sent to the Nano is the same as v4.15 in 527 of 530 pictures.

## Hardware

| Part | Connection |
|---|---|
| Camera | ESP32-S3-CAM, **QQVGA 160 × 120**, RGB565, PSRAM frame buffers (2 buffers, newest frame only), XCLK 20 MHz |
| Link to the Nano | **GPIO43 (TX)** to the Nano **D0 (RX)**, 115200 baud; the camera never listens (`NANO_RX_PIN` −1) |
| USB | Serial Monitor status lines (`STREAM_TO_PC = false`, the competition setting) |

**Board settings (Arduino IDE):** ESP32S3 Dev Module, USB CDC On Boot: Enabled, PSRAM: OPI PSRAM. **Upload:** press BOOT and RESET on the camera.

**Start-up:** power the camera while it looks at the empty floor. White balance, exposure and gain are frozen 5 s after power on (`LOCK_AFTER_MS`).

## The message to the Nano

One line per picture:

```
$color,x,bottom,correct,blueFound,blueRow,seq,width,distCm,latCm,orangeFound,orangeRow,blueCenterRow,orangeCenterRow
```

`color` 0 none, 1 red, 2 green; `distCm` / `latCm` the closest pillar ahead / to the side (+ right); `blueFound` / `orangeFound` and the lowest row of each line; `seq` the picture number.

## How it works (one picture)

1. **Floor gains** from the brightest 40 % of a grid of samples in rows 76–118 (the white floor).
2. **Colour code per pixel** (first match wins): red → green (pillar gains, all rows) → magenta (raw) → orange → blue (line gains, rows 70–119).
3. **Grow and fill:** weak red / green / blue / orange pixels that touch their colour join it; small holes are closed.
4. **Clean** the red / green patches that can never be a pillar.
5. **Pillars** on a grid of 2 × 2 blocks, exact edges from the real pixels, front pillar of each patch. Plausibility: base on or below row 58, 5–40 cm ahead, at most 70 cm to the side, ≥ 75 % solid, not touching the picture edge.
6. **Time filter:** a pillar is reported when 2 of the last 4 pictures show it and dropped after 3 empty ones.
7. **Lines:** long (≥ 20 px) and thin (≤ 20 px, or ≤ 60 px when cut by the bottom edge), at most 3600 px, white floor above, darker than the floor; confirmed in 2 of the last 3 pictures.
8. **Distance and side** of the pillar from its width (pinhole camera, README §9.3).

### Colour ranges (HSV, on the floor-corrected picture)

| Colour | Hue (°) | Saturation | Value |
|---|---|---|---|
| Red pillar (seed) | 345–27 | ≥ 140 | ≥ 50 |
| Red pillar (grow) | 340–40 | ≥ 90 | ≥ 40 and ≥ 50 % of the red pixel it touches |
| Never red | 341–30 | 80–165 | 42–145 |
| Green pillar | 82–150 (bright, V ≥ 60) / 84–112 (dark) | ≥ 150 / ≥ 160 | ≥ 44 |
| Magenta (parking wall) | 328–353 (raw picture) | ≥ 84 | ≥ 84 |
| Orange line | 28–70 | ≥ 90 | ≥ 56 (darker than 90 needs S ≥ 120) |
| Blue line | 160–230 | 45–255 | 50–200 |

## Settings to check first if something goes wrong (from the sketch)

| Symptom | Setting |
|---|---|
| The camera does not start | `XCLK_FREQ_HZ` 20 MHz → 16 MHz |
| The red pillar loses width | `RED_EXCL_MAX_SAT` 165 → 159, or `RED_EXCLUDE_ON = false` |
| A far pillar disappears | `SPECK_MAX_PIXELS` 60 → 30 or `CLEAN_MIN_CORE_PIXELS` 12 → 6 |
| A real blue line is lost | `BLUE_MIN_SAT` 45 → 38 or `BLUE_HUE_LOW` 160 → 155 |
| False blue next to the cable / near a lamp | `BLUE_GROW_DARK_MIN_SAT` 80 → 100 / `BLUE_GROW_LIGHT = false` |
| A centred pillar shows a side offset | put it dead ahead, read its `x`, and use that value as `X_CENTER_OFFSET` |

## Debug output (Serial Monitor, every 0.5 s)

Frames per second and lock state, the pillar (colour, cm ahead, cm to the side), the orange and blue line status with the reason when rejected (`few pixels`, `too short`, `too thick`, `wall above`, `low contrast`, `gaps`), the three sets of floor gains, and two colour probes in front of the car.

## Limits (from the sketch)

Very bright or cool light, or gamma 1.25, can still give green specks at the black wall base (never a reported pillar more than v4.15). A yellow object at the wall base is wide and is shown as magenta. The faded near part of the orange line in the green-light venue is partly missed, and very thin far lines (1–2 px) are not seen.

## Planned: surprise-rule block (not programmed)

For a surprise block whose width-to-height ratio is different from a normal pillar (50 × 100 mm, so about twice as tall as wide in the picture), the plan is to add in `sendToNano()`:

- `aspect = (bottom − top + 1) × 10 / (right − left + 1)`, the same integer style as `WALL_MIN_ASPECT_X10`;
- only when the block is whole in the picture (not on the top row or the sides) and the shape holds for 3 pictures in a row;
- if the aspect is outside the band of a normal pillar: send the **opposite colour** (1 ↔ 2) before `correct` is computed, and take the distance from the bottom row instead of the width;
- keep a lying red block from being turned into a magenta parking wall (the wall is much longer).

The Nano program does not change. The thresholds will be measured with the camera viewer at 10–40 cm. Full plan and flowchart: README §9.12.

# Obstacle Challenge driver, version 2 (`obstacle_challenge.ino`)

Arduino Nano sketch that drives the car through the Obstacle Challenge of WRO 2026 Future Engineers. It is the **driving half**. The **vision half** is [`obstacle_camera_v4_19`](../obstacle_camera_v4_19/README.md), an ESP32-S3-CAM that sends one text line per picture to the Nano's RX pin (D0).

**Version 2, 4 Dec 2026.** It replaces [`obstacle_challenge_v1`](../obstacle_challenge_v1/README.md) (24 Nov), the program of runs 1–3 in `docs/TESTS.md`. It is a compact version of the team's working sketch `open_challenge_pilares_frontal.ino` (same behaviour). The code comments were translated into English on 4 Dec; the code itself was not changed. The messages printed on the Serial Monitor are still in Spanish (a short glossary is at the end).

One START press runs the whole round: **gyro calibration → parking exit → three laps with pillar dodging → stop**.

**Planned next (not in this code yet):** after the stop at the line of corner 13, continue with the parallel parking of [`final_parking`](../final_parking/README.md) (README §9.7). For the surprise rule we prepared (a block of a different shape passed as the opposite colour), this program needs no change: the camera will send the swapped colour (README §9.12).

## What changed from version 1

| Item | Version 1 (24 Nov) | Version 2 (this sketch) |
|---|---|---|
| Direction of the round | Colour of the first floor line (blue = left, orange = right) | Chosen in the parking lot by the side ToF: the side with more space (`parkChooseDirection()`) |
| Corner event | Next line of the locked colour; all lines ignored for 6 s after a corner | **Any** line (blue or orange) whose lowest row reaches row 70, but only **outside the window** of the straight (below) and at least 60 cm after the last turn |
| Pillars and lines on a straight | Both all the time | **Window:** for the first 120 cm of each straight (75 cm on the first one) pillars are put on the map and lines are ignored; after it, pillars are ignored and lines are active |
| Pillar placed from | The car position when the message arrived | The car position **when the picture was taken** (history of 16 positions, picture age 100 ms + 5 ms link) |
| Speed on straights | `RUN_PWM` 70 | **45** |
| Turn point (front ToF) | 40 cm, Long mode, ROI 16 × 8 | **15 cm**, Short mode, narrow ROI 6 × 6, 33 ms, median of 3 valid readings; the car must also be parallel to the straight by gyro (±3°) |
| Back-up after the turn (rear ToF) | to 20 cm | to **45 cm** |
| Parking exit back-up | 1200 encoder ticks | until the rear ToF reads **60 cm** (1200 ticks only without a rear ToF) |
| Pillar clearance (`PIL_TARGET_CM`) | 17 cm | **13.5 cm** |
| Be on the safe side before the pillar | 55 cm | **30 cm**, with a look distance of 20–40 cm |
| Centring between the walls | 0.03 °/mm, limited to ±12° | **0.25 °/mm**, limited to ±40° |
| Safety stops | Stop after 8 s without a corner, 4 s pre-turn, camera silent 0.5 s, stall | **No safety stops.** A stall (motor on, no encoder pulses for 0.5 s) makes the car back up 50 cm and go on. The battery switch is the emergency stop |
| End of the round | Last line + 0.45 s | Stop when the line of corner 13 (`4 × LAPS + 1`) is seen |
| Encoder `TICKS_PER_CM` | 9.27 | **21.5** (value in this sketch, set for our pre-competition tests; adjustable at the venue) |

## How a run goes

```mermaid
flowchart TD
    P0([Power on]) --> P1[Start 4 ToF, BMI160, gyro bias<br/>car does not move]
    P1 --> W{START pressed?}
    W -- no --> W
    W -- yes --> C[Calibrate gyro again, encoder to 0]
    C --> PK[PARK: parking exit<br/>side ToF choose the direction of the round]
    PK -- done or failed --> S[STRAIGHT]
    S --> WIN{Inside the window?<br/>120 cm, first straight 75 cm}
    WIN -- yes --> MAP[Camera pillar -> map<br/>dodge or centre between walls]
    MAP --> S
    WIN -- no --> LN{Line row >= 70 and armed<br/>and 60 cm after the last turn?}
    LN -- no --> S
    LN -- "yes, corner 13" --> DN([DONE: brake, stop])
    LN -- "yes, corners 1 to 12" --> PT[PRE_TURN: hold the straight by gyro<br/>until front ToF 15 cm and parallel]
    PT --> BR[BRAKE 0.5 s, wheels straight]
    BR --> TU[TURN: 90 deg in reverse, full lock]
    TU --> RV[REVERSE straight until rear ToF 45 cm]
    RV -- new straight, map reset --> S
    S -. "motor on, no encoder pulses 0.5 s" .-> UN[UNSTICK: back up 50 cm]
    PT -. "same" .-> UN
    UN -- back to the same state --> S
```

### 1. Power on

The four ToF sensors are started (left and right: Long mode, ROI 16 × 8, 50 ms; rear: the same; front: Short mode, ROI 6 × 6, 33 ms), the BMI160 is checked and the gyro bias is measured. The car does not move. While it waits, the Serial Monitor prints the front distance (`CALIB frontal mm`), used to set `FRONT_OFFSET_MM`.

### 2. START (D10)

The gyro is calibrated again (0.7 s settle + 300 samples, do not touch the car) and the encoder is set to 0.

### 3. Parking exit (`PARK`)

| Stage (printed) | What the car does |
|---|---|
| `ESPERA` | Reads the left and right ToF. The side with more space is the exit side **and the direction of the whole round** (`dir`). |
| `GIRO1` | Full lock toward that side at PWM 90 until the gyro reads 45°. |
| `RECTO` | Wheels straight for one encoder tick (practically none). |
| `CONTRA` | Counter-steer with a PD on the gyro (2.5, 0.03, limit 70) until the heading is back to 0° (±1°, predicted 0.12 s ahead). |
| `PAUSA` | Stops for 0.5 s. |
| `RETRO` | Reverses at PWM 90 holding heading 0°, slows to 75 for the last 20 cm, and stops when the rear ToF reads 60 cm (1200 ticks without a rear ToF; at most 2400 ticks). |

If a stage fails (no side readings for 3 s, a turn longer than 5 s, no encoder pulses for 1.5 s), the parking exit is skipped and the laps start anyway (`parkAbort()`); the car does not stop. Without a working side ToF the parking exit is skipped and the direction is the more open side.

### 4. Laps

| State | What the car does |
|---|---|
| `STRAIGHT` | Drives at PWM 45. Inside the window it records pillars and dodges them, or centres between the side walls. After the window it looks for the corner line. |
| `PRE_TURN` | Holds the heading of the straight by gyro (PD 2.0 / 0.15). It centres gently on the outer wall only while the front wall is farther than 35 cm. It brakes when the front ToF reads 15 cm **and** the car is parallel (heading error ≤ 3°, turn rate ≤ 10 °/s), or at once if the front reads 8 cm. Fallbacks: 0.75 s without a front ToF, 1.5 s at most. |
| `BRAKE` | Active brake for 0.5 s with the wheels straight. |
| `TURN` | Full lock and reverse at PWM 70 until the gyro, predicted 0.12 s ahead, has turned 90° (4 s at most). The heading goal moves by exactly 90°. |
| `REVERSE` | Backs up straight until the rear ToF reads 45 cm (30 cm by encoder without a rear ToF; 3 s at most). The side walls are learned again and the map of the new straight starts at (0, 0). |
| `UNSTICK` | Motor on and no encoder pulses for 0.5 s in `STRAIGHT` or `PRE_TURN`: brake, wait 0.3 s, back up 50 cm holding the heading (3 s at most), then return to the same state. |
| `DONE` | The line of corner 13 was seen: active brake, wheels straight; after 1 s the motor is released and the report (yaw, corners, time) is printed. |

### 5. The window of each straight

A straight starts at the end of a turn, with the map at (0, 0). For the first `PIL_WINDOW_CM` = 120 cm (75 cm on the first straight, `PIL_WINDOW_FIRST_CM`):

- every camera pillar is put on the map, and **lines are ignored** (a line cannot start a corner in the middle of a dodge);
- after the window, pillars are ignored until the next turn, and **any** line whose lowest row reaches `LINE_TRIGGER_ROW` = 70 is the corner (if both colours are seen, the lower one). A new corner also needs 3 pictures without a line since the last one (`LINE_CLEAR_READINGS`) and 60 cm driven since the last turn (`IGNORE_AFTER_TURN_CM`).

### 6. Pillar map and dodging

- **Map of the straight:** x forward, y to the left, in cm, from odometry (`TICKS_PER_CM` 21.5) and the gyro heading.
- **Picture age:** the Nano keeps the last 16 car positions (one every 20 ms or more). A pillar is placed from where the car **was** when the picture was taken (`CAM_DEFAULT_AGE_MS` 100 + `CAM_LINK_MS` 5); pictures older than 400 ms or taken before the last turn are not used.
- **Same pillar:** a detection of the same colour within 15 cm moves the stored position 30 % toward it (50 % when it is closer than 35 cm). The map keeps the current pillar and the next one.
- **Goal:** red is passed on the right, green on the left, with the pillar centre 13.5 cm from the car centre; the goal never moves the car toward the pillar: red `min(carY, pillarY − 13.5)`, green `max(carY, pillarY + 13.5)`.
- **Pure pursuit:** the car must be on the goal 30 cm before the face of the pillar; the look distance is that distance limited to 20–40 cm, and the heading is `atan2(goalY − carY, look)`, limited to ±80°.
- **Steering while dodging:** `KP_DODGE` 3.0 with damping 0.10 × turn rate; the requested heading may change by 300 °/s.
- **After the pillar:** when the car is 5 cm past it, the next pillar becomes the current one, and for 40 cm the return toward the centre is limited to ±20°.

### 7. Centring between the walls (no pillar)

`latErr = (left − right) / 2` in mm; heading correction `0.25 × latErr + latI` (integral 0.02, limited to ±8), limited to ±40°, changing at most 120 °/s; heading PI with `KP_HEAD` 2.0 and `KI_HEAD` 4.0. A wall counts only after 5 readings closer than 90 cm in a row; a reading above 120 cm is not a wall. A wall closer than 20 cm turns the correction fully away from it.

## Main constants (top of the sketch)

These values were set on our practice field before the competition. Several of them (speeds, wall and ToF distances, the window, `TICKS_PER_CM`) can be adjusted during the practice time at the venue, where the field and the light can be different (README §10.4).

| Constant | Value | Meaning |
|---|---|---|
| `LAPS`, `STOP_CORNER` | 3, 13 | 12 turns, stop at the line of corner 13 |
| `RUN_PWM`, `TURN_PWM`, `REVERSE_PWM` | 45, 70, 70 | Motor power (0–255) |
| `FRONT_TURN_CM` | 15 | Front distance at which the car brakes before the turn |
| `FRONT_ROI`, `FRONT_BUDGET_US`, `FRONT_OFFSET_MM` | 6, 33000, 0 | Front ToF: narrow cone, 33 ms, calibration offset |
| `REAR_STOP_CM`, `REVERSE_CM` | 45, 30 | End of the back-up by rear ToF / by encoder |
| `BRAKE_S`, `MAX_PRE_TURN_MS` | 0.5 s, 1.5 s | Brake before the turn / longest pre-turn |
| `LINE_TRIGGER_ROW`, `LINE_CLEAR_READINGS`, `IGNORE_AFTER_TURN_CM` | 70, 3, 60 cm | Corner line rules |
| `PIL_WINDOW_CM`, `PIL_WINDOW_FIRST_CM` | 120, 75 cm | Window of the straight |
| `PIL_TARGET_CM`, `PIL_ARRIVE_BEFORE_CM`, `PIL_LOOK_MIN_CM` / `MAX` | 13.5, 30, 20 / 40 cm | Dodging geometry |
| `PIL_RETURN_AFTER_CM`, `PIL_BACK_CM`, `PIL_BACK_MAX_DEG` | 5 cm, 40 cm, 20° | After a pillar |
| `KP_HEAD`, `KI_HEAD`, `KP_DODGE`, `PIL_KD_DODGE` | 2.0, 4.0, 3.0, 0.10 | Steering gains |
| `K_LAT`, `KI_LAT`, `LAT_MAX_DEG`, `SAFE_WALL_MM` | 0.25, 0.02, 40°, 200 mm | Wall centring |
| `PARK_FIRST_ANGLE_DEG`, `PARK_REAR_STOP_CM` | 45°, 60 cm | Parking exit |
| `UNSTICK_STALL_MS`, `UNSTICK_BACK_CM` | 500 ms, 50 cm | Stall recovery |
| `TICKS_PER_CM`, `GYRO_SCALE`, `STEER_CENTER` ± `STEER_RANGE` | 21.5, 1.007, 85 ± 80 | Car constants |

## Pins

| Part | Pin |
|---|---|
| Motor driver TB6612 | PWMA D6, AIN1 D7, AIN2 D8 |
| Encoder | C1 D3, C2 D2 |
| Steering servo | D9 |
| START button | D10 (INPUT_PULLUP, active LOW) |
| LED | D13 |
| Camera data in | D0 (RX, from the camera TX on GPIO43) |
| ToF XSHUT pins | left A3, right A2, front A1, rear A0 |
| ToF I²C addresses | left `0x2A`, right `0x2B`, rear `0x2C`, front `0x2D` |
| Gyro (BMI160) | I²C address `0x69` |

## Camera messages

The camera sends one line per picture that starts with `$` and has 14 fields (a 15th, the age of the picture in ms, is accepted for a future camera version):

```
$color,x,bottom,correct,blueFound,blueRow,seq,width,distCm,latCm,orangeFound,orangeRow,blueCenterRow,orangeCenterRow
```

The driver uses `color`, `distCm`, `latCm`, `blueFound`, `blueRow`, `orangeFound`, `orangeRow` and `seq` (to count lost messages). A broken line is ignored.

## Build and upload

1. Arduino IDE, board **Arduino Nano (ATmega328P)**.
2. Libraries: **VL53L1X** (Pololu) and **Servo**.
3. Battery on first. Hold RESET on the camera and on the Nano during the upload, because the camera also drives D0.
4. `LOG_STATUS 1` prints the status line every 300 ms; set it to 0 to save flash.

## Serial Monitor glossary (messages are in Spanish)

| Printed | Meaning |
|---|---|
| `PARQUEO`, `ESPERA`, `GIRO1`, `RECTO`, `CONTRA`, `PAUSA`, `RETRO` | Parking exit and its stages: wait, first turn, straight, counter-steer, pause, reverse |
| `PILAR ROJO` / `VERDE`, `PILAR LIBRE` | Red / green pillar put on the map; pillar passed |
| `VENTANA DE PILARES CERRADA`, `VENTANA DE LINEAS CERRADA` | End of the window of the straight |
| `ATASCO` | Stall: backing up |
| `ESQUINA FINAL -> STOP` | Line of corner 13: end of the round |
| `mapa`, `pilar`, `cam edad`, `perdidos` | Car position on the map, stored pillar, picture age, lost messages |

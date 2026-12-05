# `final_parking` — parallel parking at the end of the round (plan, separate sketch)

**Status (4 Dec 2026):** separate sketch, **not yet part of** [`obstacle_challenge`](../obstacle_challenge). Our plan is to add this logic **after the stop at the line of corner 13**: instead of ending the run there, `obstacle_challenge` continues with exactly the stages below. The sketch is kept as the team wrote it (the code is unchanged); this README explains it.

**Tests:** 6 runs of this sketch alone, 3 following the right wall and 3 the left: **6 of 6 parked fully** ([`docs/TESTS.md`](../../../docs/TESTS.md#final-parking-6-tests-of-the-separate-sketch-final_parking-both-sides)). After the merge it must be tested again inside a full round.

Board: classic Arduino Nano. Libraries: *VL53L1X* by Pololu, *Servo*, *Wire*.

## The idea in one sentence

The car turns around in front of the wall, finds the outer wall with one side ToF, follows it at a fixed distance, counts the two parking-lot limits as they pass beside it, and after the second one reverses into the lot in two arcs measured by the gyro.

## Stages (names as in `enum Stage`)

| # | Stage | What the car does | Ends when |
|---|---|---|---|
| 1 | `APPROACH` | Forward at `FAST_PWM` (50), heading held at 0° by a gyro PD (2.0 × yaw + 0.12 × rate, ±25°) | Front ToF valid and **< 150 mm** (`FRONT_STOP_MM`), or min-range clipped |
| 2 | `SETTLE` | Stops, steers full lock **away from** the followed wall (`LEFT_LOCK` if the right wall is followed), waits 250 ms | 250 ms |
| 3 | `REVERSE_ARC` | Reverses at PWM 50 with the full lock | \|yaw\| ≥ **75°** (timeout 8 s) |
| 4 | `BACK_UP` | Reverses straight | Rear ToF ≤ **60 mm** (`REAR_STOP_MM`; timeout 10 s, an invalid rear reading stops the car) |
| 5 | `EXIT_SETTLE` → `EXIT_ARC` | Steers to the exit angle (45 or 145), drives forward | The total turn reaches **180°** (timeout 10 s) |
| 6 | `PRE_FOLLOW_SETTLE` → `PRE_FOLLOW_REVERSE` | Reverses straight | **400 encoder ticks** (`PRE_FOLLOW_REVERSE_TICKS`) |
| 7 | `WAIT_WALL` | Re-configures the wall ToF (Long, 150 ms), drives forward at `SCAN_PWM` (25) holding the heading | Wall ToF valid between **80 and 2500 mm**; the ToF is then set to 66 ms for faster readings |
| 8 | `FOLLOW` | Keeps **245 mm** from the right wall (255 mm from the left): distance error × 0.10 + I term → target heading (±18°), then heading PI on the gyro → servo. A jump of **≥ 150 mm** on the side reading slows the car to `SLOW_PWM` (20) | Second parking-lot limit seen (below) |
| 9 | Markers | A side reading **≤ 45 mm** or min-range clipped is a **parking-lot limit** beside the car. First limit: hold the heading until 2 clear readings (≥ 80 mm). Second limit: go to `FINISH` | — |
| 10 | `FINISH` | Forward **45 ticks** at `PARK_PWM` (40), then steers full lock **toward** the wall | 45 ticks |
| 11 | `PARK_SETTLE` → `PARK_FIRST` | Reverses at PWM 40 with the lock toward the wall | \|yaw\| ≥ **45°** |
| 12 | `PARK_RETURN` | Counter-steers to the other lock, keeps reversing | Yaw back within **5°** of the start → `Parking complete.` (timeout 5 s for both arcs) |

```mermaid
stateDiagram-v2
    [*] --> APPROACH: START here, or line 13 when merged
    APPROACH --> SETTLE: front ToF < 150 mm
    SETTLE --> REVERSE_ARC: 250 ms, lock away from the wall
    REVERSE_ARC --> BACK_UP: |yaw| >= 75 deg
    BACK_UP --> EXIT_SETTLE: rear ToF <= 60 mm
    EXIT_SETTLE --> EXIT_ARC: 250 ms
    EXIT_ARC --> PRE_FOLLOW_SETTLE: turn = 180 deg
    PRE_FOLLOW_SETTLE --> PRE_FOLLOW_REVERSE: 250 ms
    PRE_FOLLOW_REVERSE --> WAIT_WALL: 400 ticks back
    WAIT_WALL --> FOLLOW: wall seen 80-2500 mm
    FOLLOW --> FOLLOW: limit 1 passed (side <= 45 mm)
    FOLLOW --> FINISH: limit 2 (side <= 45 mm)
    FINISH --> PARK_SETTLE: 45 ticks, lock toward the wall
    PARK_SETTLE --> PARK_FIRST: 250 ms, reverse
    PARK_FIRST --> PARK_RETURN: |yaw| >= 45 deg, counter-lock
    PARK_RETURN --> HALTED: yaw within 5 deg
    HALTED --> [*]
```

## Safety in the sketch

- Every timed stage has a timeout (8 s, 10 s, 10 s, 5 s) that stops the car with a message.
- `reachedTicks()` stops the car if the encoder does not move for **1.5 s** (`Encoder stalled.`).
- Any I²C error of the gyro or a ToF stops the car.
- `s` on the Serial Monitor stops it; `g` or the START button (D10) starts it (for bench tests only).

## Main constants

| Constant | Value | Meaning |
|---|---|---|
| `followRightWall` | `true` | Which side ToF follows the wall (and which way the arcs go) |
| `TARGET_MM` | 245 (right) / 255 (left) | Distance kept to the followed wall |
| `WALL_DISTANCE_KP`, `WALL_HEADING_LIMIT_DEG` | 0.10, 18° | Distance error → target heading |
| `FRONT_STOP_MM`, `REAR_STOP_MM` | 150, 60 | Turn-around: front and rear stops |
| `PRE_FOLLOW_REVERSE_TICKS`, `FINISH_TICKS` | 400, 45 | Straight reverse before the wall search; advance after the second limit |
| `SLOW_JUMP_MM` | 150 | Side jump that slows the car |
| `FAST_PWM`, `SCAN_PWM`, `SLOW_PWM`, `PARK_PWM` | 50, 25, 20, 40 | Speeds |
| `CENTER`, `LEFT_LOCK`, `RIGHT_LOCK`, `EXIT_LEFT`, `EXIT_RIGHT` | 90, 10, 170, 45, 145 | Servo angles |

## To do when it is merged into `obstacle_challenge`

1. **Where it starts:** in `finish()` (the stop at the line of corner 13), go to `APPROACH` instead of `DONE`, with the yaw set to 0.
2. **Which wall:** `followRightWall` is a constant here. In the merged program it must be set at run time from where the parking lot is, which the car already knows: it started inside the lot and chose the direction of the round (`dir`) at the parking exit. The rule that turns `dir` into `followRightWall` (remembering that the turn-around reverses the car) must be checked on the mat in both directions.
3. **Servo and encoder values differ from version 2:** this sketch uses `CENTER` 90 and locks 10 / 170, and counts one encoder channel (D3, `RISING`); `obstacle_challenge` v2 uses `STEER_CENTER` 85 (limits 5 / 165) and both encoder channels. The tick counts (400, 45) must be converted to the counting of version 2 and the servo angles re-measured.
4. **Rule 9.21:** the turn-around and the reverse into the lot change direction inside the starting section; check it against rules 9.21 / App. A.4 before the competition, as we did for the corners (README §2).
5. **Small note:** the side-jump message prints `PWM 25`, but the code sets `SLOW_PWM` (20).
6. Log the parking tests of the merged program in `docs/TESTS.md` (parked fully / partially, time, touches).

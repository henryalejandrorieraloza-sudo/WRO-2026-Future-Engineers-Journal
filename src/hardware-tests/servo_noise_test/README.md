# `servo_noise_test` — servo power noise bench test

Arduino Nano sketch that checks whether the steering servo disturbs the rest of the car: the motor, the encoder, the BMI160 gyro, one ToF sensor and the Nano itself. It is the test that proved the **470 µF capacitor on the servo header** (journal §17.7, Problem 69; results in [`docs/TESTS.md`](../../../docs/TESTS.md#servo-power-noise-before-and-after-the-470-µf-capacitor)).

## Setup

- **Battery on first, then USB** (or press RESET with the battery on).
- **Rear wheels in the air**, servo connected, an object 15–30 cm to the left of the car (for the left ToF).
- Start with START (D10) or `g` + Enter. The gyro calibrates first: do not touch the car. Stop with `s` + Enter.
- Libraries: *VL53L1X* by Pololu, *Servo*.

## Phases (about 40 s)

| Phase | Motor | Servo | What it imitates |
|---|---|---|---|
| 0 BASE | off | centre | Reference |
| 1 MOTOR | PWM 150 | centre | Driving straight |
| 2 SMALL STEER | PWM 150 | 105 ↔ 135 | Corrections on a straight |
| 3 FULL STEER | PWM 150 | 55 ↔ 175 | Corners (worst case) |
| 4 SERVO ONLY | off | 55 ↔ 175 | Servo alone |
| 5 END | off | centre | Back to rest |

## What it counts in each phase

At the end it prints a **SUMMARY** table with one row per phase:

- **Encoder:** pulses per second, motor **cuts** (PWM on but the encoder below 100 pulses/s for 300 ms) and wrong pulses.
- **Gyro:** read errors, chip-ID failures, resets, frozen values and drift.
- **ToF (left):** readings, bad readings, resets and gaps.
- **Nano supply:** the lowest Vcc in mV, measured with the internal 1.1 V reference.
- **Resets of the Nano:** the boot count is kept in EEPROM and the reset cause (`MCUSR`) is printed at start.

## Result

Without the capacitor (10 Nov) the motor cut, the encoder gave false pulses, the gyro was lost and the right ToF failed. With the 470 µF capacitor (15 Nov) every counter was 0 in two runs and the Nano supply stayed at 4.98 V or more.

## Pins and values

TB6612 PWMA D6, AIN1 D7, AIN2 D8 · encoder C1 D3, C2 D2 · servo D9 · START D10 · LED D13 · BMI160 `0x69` (A4/A5) · left ToF XSHUT A3, right ToF XSHUT A2 held off.

The servo angles of this test (centre 120, sweeps 55–175) are those of the steering mechanism of 10–15 November. The driving programs now use `STEER_CENTER` 85 (limits 5–165), so update `STEER_CENTER`, `SMALL_A/B` and `FULL_A/B` before running it again on the current car.

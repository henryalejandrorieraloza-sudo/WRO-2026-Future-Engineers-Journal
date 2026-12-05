# WRO 2026 Scenario Roulette (`index.html`)

A web page made by the team to set up realistic test rounds. It draws valid Open and Obstacle Challenge scenarios with the procedure of the official rules and draws the field to scale, so we can place the inner walls and the pillars exactly as a judge would. It also keeps a log of Open Challenge attempts with the official score.

**Open online:** <https://henryalejandrorieraloza-sudo.github.io/WRO-2026-Future-Engineers-Journal/src/tools/scenario-roulette/> (or open `index.html` in any browser; no installation needed).

## What it does

- **Challenge type:** Open, Obstacle or Random.
- **Generate scenario:** draws a valid layout (inner walls, round direction and, for the Obstacle Challenge, pillars and the parking lot) and draws it to scale.
- **Seed (optional):** the same seed always gives the same scenario (a seeded random generator, mulberry32), so a test can be repeated exactly. Without a seed every scenario is new.
- **Robot length (cm):** used for the parking lot, which is 1.5 × the car length.
- **History** of the generated scenarios.
- **Attempt log (Open Challenge):** robot model, completed laps (0–3), sections driven correctly (0–24) and whether the car stopped in the finish section; it calculates the score and shows the progress of the attempts. History and attempts are kept in the browser (they can be cleared with the buttons).

## How we used it

Before each logged test round we generated a scenario, set up the field the same way, ran the car and wrote the result in [`docs/TESTS.md`](../../../docs/TESTS.md).

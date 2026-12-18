# Paddle League 0.10.1 playtest notes

Use 0.10.1 on every computer. Protocol 9 combines the match statistics from 0.9.3 with the car selection, transformation, flip feedback, small-pad counts and court changes from 0.10.0. Neither earlier build can join this version.

## What to try

1. Use the left stick or D-pad to move between rows in Settings and Reshuffle. From the first settings row during a game, move up to Leave. Confirm opens the prompt on Stay.
2. Open Change car in the lobby or on results. Done and Back equip the preview. Browsing clears just your own ready state or vote. A driver choosing a car must vote again before a rematch can start.
3. Pick SHIFT-01 and press T or both stick buttons together on open, level ground. Boost sprints without using boost charge. Jump works on foot. Kickoffs and respawns start in car form.
4. Spend a flip, then catch the ball on your wheels. The reset notice flashes once. The availability cue beside boost stays on while a jump or flip is available. The Video tab has separate switches for the two cues.
5. Collect a row of small pads, then a large one. Small pads have a shorter, quieter sound. Charge and cooldowns are unchanged.
6. In Pocket League, follow a high ball past the desk lamp. Check both goals, the miniature railway and the tools. In Kiln, follow the ball past the fire at low and high detail.
7. Hold Tab or View / Create for [match statistics](../README.md#match-statistics). Score from a teammate’s pass and compare the goal banner and totals across PCs. Check that changing cars at the results screen preserves the final standings and a rematch resets them.

New profiles and restored camera defaults use shake off and toggle ball camera. Existing saved choices and explicitly selected presets remain in effect.

## Pinch measurements

The original simulation produced weak exits when two nearly opposing contacts cancelled. The change resolves the closing velocities of the two contacts together, with the existing speed cap. It applies only to fast opposing contacts. `PaddleLeague.Reference.Pinches` logs the setup, first hit step, exit speed and angle for 15 scenarios.

Speeds are in cm/s after 32 physics steps at 120 Hz. Both cars in the head-on case travel at 2,150 cm/s. The single hit uses the same approach in open air. The 65 cm offset is measured along the escape direction. First contact occurs on step 9.

| Setup | Single hit, both versions | Previous squeeze | Updated squeeze | Exit angle from approach |
| --- | ---: | ---: | ---: | ---: |
| Wall | 2,856 | 737 | 3,169 | 109.5° |
| Floor | 2,805 | 1,375 | 3,849 | 100.7° |
| Two cars | 2,856 | 2,023 | 5,973 | 94.1° |

The same tuned runs repeated with the same results. At 90 cm offset the two-car exit drops to 2,922 cm/s. A 210 cm miss gives no hit. A slower 1,450 cm/s approach contacts on step 13. Timing and alignment matter.

## Horizontal transitions

Each end of the diagonal now blends into the adjoining wall over 45° with a 1,120 cm radius and 16 chords. The floor and ceiling bank profiles stay the same. Collision, visible wall panels and the banks use the same path. The collision fingerprint changed because the court now includes a curved vertical surface and bank sections for each corner. Large runtime meshes supply a content-based physics cache key so a prior Reshuffle mesh cannot replace a bank.

`PaddleLeague.Reference.CornerDrive` checks the four layouts and drives both directions around all four corners of the reference court. Runs start at 1,420 cm above the pitch with straight throttle. No run lost two-wheel contact. The table shows one corner. All eight routes are logged for each speed.

| Entry in cm/s | Boost | Run length | Exit speed along next wall in cm/s |
| ---: | --- | ---: | ---: |
| 1,000 | Off | 322 steps | 1,404 |
| 2,000 | Off | 222 steps | 1,934 |
| 2,100 | On | 198 steps | 2,278 |

The geometry is independently built. Comparable trajectory captures from Rocket League were unavailable, so exact driving parity remains unverified.

## Local Windows verification

The packaged Development build passed all 73 headless checks and all eight rendered camera, controls and menu checks. The fixed and uneven frame runs matched over 36,000 physics steps. Both finished regulation on step 29,780. A shorter replay window previously ended during play. Disabling the Chaos overlap cache for moving bodies removed missed contacts after resets. The game still uses its existing 120 Hz physics step.

The following runs used local processes with separate profiles. Latencies are target round trips. The jitter column gives the per-peer setting of `Tools/TestLan.ps1`.

| Game | Map | Latency | Jitter | Checks |
| --- | --- | ---: | ---: | --- |
| LAN 1v1 | Standard | 0 ms | 0 ms | Garage, rematch, transform twice, sprint with limited boost and respawn |
| Private 1v1 | Standard | 30 ms | 0 ms | Car changes, controller exit and seat release |
| Private 1v1 | Reshuffle | 30 ms | 0 ms | Rendered lobby, guest diagnostics, results, changing cars, transformation and sprint |
| Private 1v1 | Raised Goals | 60 ms | 0 ms | SHIFT-01, interrupted connection, recovered model, score and clock |
| Private 1v1 | Reshuffle | 100 ms | 0 ms | New obstacles after goals and recovery of a reserved seat |
| Private 1v1 | Split Goals | 30 ms | 6 ms | SHIFT-01 model, fold, sprint and demolition |
| Private 1v1 | Standard | 60 ms | 8 ms | Rapid flip with both initial jump packets dropped |
| Private 1v1 | Standard | 100 ms | 12 ms | Double jump with 1% packet loss |
| Private 2v2 | Split Goals | 30 ms | 0 ms | Simultaneous host and guest transformations, team swap, guest demolition, respawn and rejoin |

At 30 ms on Standard the guest measured an 18.9 cm car correction near kickoff. The body and all four wheel hubs shared the same corrected pose. This checks alignment in the simulation. The real-world report still needs confirmation on the original guest’s display.

### Venue timing

Offscreen Windows Development build at 3,840 × 2,160, 100% render scale. The standard kickoff, grass and wall views each ran for ten seconds. These are local measurements of fixed views. A live match may perform differently.

| Venue | Preset | Median frame time across the three views | Highest 95th percentile |
| --- | --- | ---: | ---: |
| Pocket League | Performance | 6.44–6.99 ms | 7.24 ms |
| Pocket League | Quality | 9.57–10.24 ms | 10.58 ms |
| Kiln | Performance | 6.24–6.54 ms | 6.81 ms |
| Kiln | Quality | 9.34–9.69 ms | 10.05 ms |

## Live checks still needed

- Try the 8BitDo Ultimate 2 directly, without Steam Input. Check a short flick, a sustained hold, direction changes, returning from submenus and opening Leave.
- Run a private 1v1 on two PCs and switch hosts. Compare the guest’s own wheels with the host view during straight driving, reversals, stops and steering. Use F3 and compare timestamps in both players’ network logs if the issue recurs.
- Leave, select a different car, then join again. Test an actual lost connection separately. Verify a pinch and flip reset on both screens, then repeat a team game with four players. Compare teammate bumps, opponent demolitions and the feel of the turns.

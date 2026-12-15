# Roof dribble measurements (item 6)

Measured on 15 December 2026 from the four `PaddleLeague.Practice.RoofDribble` tests, all passing, at a fixed 120 FPS step. Use these as the reference for the item 6 playtest. The tests change no input: they place the ball, match its speed to the car and watch.

**Edge** is the time until the ball's centre passes the roof edge. **Lost** is the time until it no longer touches the roof. Offsets are measured from the balance point, in centimetres.

## Uncorrected roll-off

No steering and no throttle when parked. At 1400 cm/s the throttle only holds the speed.

### Parked car

| Start | 15 cm edge / lost | 30 cm edge / lost | 50 cm edge / lost |
|---|---|---|---|
| Right or left | 0.80 / 1.11 s | **0.51 / 0.83 s** | 0.28 / 0.63 s |
| Hood | 0.93 / 1.15 s | 0.64 / 0.88 s | 0.43 / 0.68 s |
| Rear | 0.92 / 1.16 s | 0.63 / 0.88 s | 0.42 / 0.68 s |
| Each diagonal | 0.93 / 1.18 s | 0.64 / 0.91 s | 0.43 / 0.71 s |

### Driving at 1400 cm/s

| Start | 15 cm edge / lost | 30 cm edge / lost | 50 cm edge / lost |
|---|---|---|---|
| Right or left | 0.85 / 1.16 s | 0.55 / 0.87 s | 0.31 / 0.67 s |
| Hood | 0.98 / 1.20 s | 0.68 / 0.92 s | 0.47 / 0.73 s |
| Rear | 0.98 / 1.21 s | 0.68 / 0.93 s | 0.47 / 0.73 s |
| Each diagonal | | 0.69 / 0.95 s | |

- **The first tuning target is met.** A 30 cm sideways start on a parked car reaches the side edge in **0.51 s**; the target was about half a second.
- **Mirrored starts match.** Left and right, and each mirrored diagonal, agree to within one physics step (0.008 s) and 0.5 cm at the exit point.
- **The sides roll off faster than the hood or rear.** The roof is 130 cm wide but 181 cm long, so a ball on the hood or rear has further to go. A 30 cm start takes 0.64 s there against 0.51 s to the side.
- **Driving adds about 0.04 s** to every start compared with parked.

## Very small offsets (parked)

| Start | Result |
|---|---|
| 1 cm right | Edge 2.00 s, lost 2.30 s. It drifted 22 cm toward the rear on the way. |
| 1 cm left | **Stays on.** It crept 0.7 cm outward in 4 s. |
| 3 cm right or left | Edge 1.53 s, lost 1.83 s, mirrored |

The roof's slight grip (friction 0.02) roughly cancels the outward push within about 2 cm of the middle; this is the "effective dead zone about 2 cm" in *Refine roof dribbling*. At 1 cm the two sides differ: right rolls off, left doesn't. The test only checks that a 1 cm ball creeps outward, so it passes. Both start at the same spot along the car, so the cause is still unknown. Worth feeling for in the playtest and keeping in mind when tuning `RoofDeadZone`.

## Centred ball

| Situation | Result |
|---|---|
| Parked, 4 s | Stays on, never more than 0.74 cm from the middle |
| 1400 cm/s, no steering | Moves 2 cm off the middle after 1.28 s and falls off the hood after 2.96 s. The ball tips the car 0.14° nose down. |

## Steered carry (scripted driver)

- **Straight and S-turn:** 10.5 s on the roof with no time off it. The ball moved up to 28.9 cm from the middle, and the car turned 24° right and then 29° back at 1057–1095 cm/s, with three steering reversals.
- **Letting go:** after the driver stops steering and only holds the speed, the ball falls off the hood 1.79 s later.

## Driving onto the side bank (centred ball, no steering)

| Approach | On the bank | Contact lost | Exit speed across the roof |
|---|---|---|---|
| Straight at the right or left wall | 1.34 s | 1.48 / 1.49 s | 203 / 213 cm/s |
| 35° to the right or left wall | 1.36 s | 1.56 / 1.56 s | 186 / 163 cm/s |

The ball leaves over the hood as the car tilts up the bank, at a similar speed on both sides, and is never flung.

## For the playtest

What the numbers can't tell you:
- whether 0.5 s to the side edge feels right or too quick to react to;
- whether you can recover a ball 15–30 cm off the middle and reverse through an S-turn;
- whether the hood and rear feel noticeably more forgiving than the sides;
- whether the 1 cm left/right difference is noticeable at all.

To repeat these measurements:

```powershell
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\PaddleLeague.uproject" -game -NullRHI -NoSound -Unattended -UseFixedTimeStep -FPS=120 "-ExecCmds=Automation RunTests PaddleLeague.Practice.RoofDribble" "-TestExit=Automation Test Queue Empty" "-ReportExportPath=$PWD\Saved\RoofReport"
```

The numbers are the test's info lines in `Saved\RoofReport\index.json`.

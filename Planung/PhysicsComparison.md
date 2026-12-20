# How Paddle League’s physics compare with RocketSim

## Isolated car hits and ball flight

18 December 2026 · Windows · baseline `7042546` · [RocketSim `c2baacb`](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02) · 120 Hz physics

The largest weak hit lost 23.6% of its exit speed even though the extra push matched RocketSim. The contact angle and the impulse from the physics solver accounted for the difference. On a new isolated hit, Paddle League now samples the rounded car box and the extra push at the same pose. It resolves the impact once, including friction and car recoil. Chaos still handles simultaneous contacts, pinches, sustained touches, bikes and form changes. Ball mass (30 kg), gravity, drag and the push curve are unchanged.

| First touch | Before (cm/s) | After (cm/s) | RocketSim (cm/s) |
|---|---:|---:|---:|
| 5 · straight at 2300 cm/s | 2982.6 | 3066.0 | 3065.8 |
| 40 · glancing, 125 cm offset | 1609.3 | 1963.4 | 1963.7 |
| 144 · oncoming ball, 100 cm offset | 2058.3 | 2693.8 | 2693.7 |

**Method.** Built RocketSim and ran the Octane with standard Soccar parameters in `THE_VOID` with a flat floor and a separate wall test. This isolates the collision from arena meshes. The comparison covers 143 shots with different approach speeds, lateral offsets, starting distances within a tick, incoming velocities, heights and rotations. The car faced +X with no inputs. For stationary ground targets, the approach speed was held until impact. Compare each simulation at its first nonzero push and ten ticks later. The thresholds are 2% speed error, 2° between 3D velocity vectors and one tick for first contact.

- On the original inputs, 75 of 143 shots met both velocity thresholds before the fix and 142 after. Case 120 missed because RocketSim left a motionless airborne ball asleep while Paddle League let it fall.
- Starting the 24 suspended targets at −0.01 cm/s vertically in **both** simulations kept them awake. All 143 shots passed at both samples. Worst speed and angle errors were 0.084% and 0.342° on impact, then 0.092% and 0.344° ten ticks later. Maximum initial spin magnitude error was 0.055 rad/s and forward car speed error was 0.195%.
- Chaos detects contact at the predicted pose. In 128 of the 143 awake comparisons, Paddle League registered the first push one tick early (8.33 ms). The other 15 matched. No delay was added.
- After one second of flight, ball height was 875.65 cm versus 875.57 cm in RocketSim. Spinning floor rebounds occurred at ticks 71, 263 and 376 versus 71, 264 and 379. A 4200 cm/s approach to the wall rebounded at tick 8 versus 9. Exit velocity vectors were within 2% for both signs of spin.

**Regression coverage.** `PaddleLeague.Reference.Impact` retains 23 reference shots and mirrors lateral cases. It checks the first touch, car recoil, ball spin magnitude (2% or 0.15 rad/s), exit velocity and ten ticks of free flight from the measured exit. `Reference.Ball` checks the first rebound tick and exit velocities for the floor and wall. All 80 headless automation tests passed at 120 FPS on Windows. Ball, BallTouch, Impact, Pinches and RoofCarry also passed at 60 and 240 FPS. The two-player LAN check passed with 80 ms round trip, 10 ms jitter and 1% packet loss.

**Playtest.** The player confirmed that hits felt good after the fix in `80865fc`. The timing difference above is a simulator measurement. Its effect on fast glancing hits and oncoming returns remains unverified.

Retail gameplay, arena seams, simultaneous impacts and sustained carries into flicks still need direct comparison. The older source-based baseline follows.

## After the native port

15 December 2026 · branch `physics/native-scale` · [RocketSim `c2baacb`](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02) · Standard Soccar, Octane, 120 Hz

**Paddle League now runs RocketSim’s car, ball and arena model at native size, 1 cm per unit.** The car is a btVehicleRL-style vehicle: four suspension rays, the tyre friction curves and RocketSim’s jump, flip, air-control, boost, supersonic, auto-roll and demolition rules. The ball uses RocketSim’s drag, materials and touch push. The court has RocketSim’s flat faces at native size. Every number below is either a RocketSim constant or a value worked out by hand from its source. RocketSim itself was read, not built or run.

`PaddleLeague.Reference.*` (16 step-scripted tests) checks those numbers inside the game’s own physics step. The tests drive by physics step, so a scenario gives the same trace at any frame rate (`Reference.ReplayAtFrameRates`). All 52 `PaddleLeague` automation tests pass on the M4 Mac at `550984d`.

### Before and after

| Area | Before (`07b9a2a`) | After (native port) | How the after value is checked |
|---|---|---|---|
| Scale | 1.5 cm per unit, speeds ×1.565 | 1 cm per unit, RocketSim values unchanged | `Reference.CourtGeometry`, `Practice.ArenaRampsAndGoals` |
| Court | 7680 × 6144, ceiling 3066, curved banks | 5120 × 4096, ceiling 2048, goal back 6000, corner sum 8064 | `Reference.CourtGeometry`: rays to floor, ceiling, walls, posts, bar and corners hit within 0.05 cm and 0.5°; the net back within 2 cm and 5° |
| Car | 181 × 130 × 58 box, 640 kg, custom inertia | Octane 120.5 × 86.7 × 38.7 box, 180 kg, box inertia, centre of mass 13.88 cm behind and 20.76 cm below the box centre | `Reference.CarAtRest`: centre of mass 17.03 cm above the floor, pitch −0.55°, 4 wheels |
| Ball | 137 cm, damping 0.055 / 0.10 | 91.25 cm, 30 kg, linear drag 0.03, no angular damping | `Reference.Ball`: free-flight velocity within 0.2% of the analytic drag curve, floor bounce keeps 0.607 of the impact speed |
| Driving | Target-speed controller, yaw-rate steering | Throttle curve 1600 cm/s², brake 3500, coast 525, speed-dependent steering angle, tyre friction curves on the sideways slip | `Reference.DriveBrakeBoost`, `Reference.Turning` |
| Turning | Yaw-rate target 2.15–1.45 rad/s (the old model) | Grip turn 2.286 rad/s at 1308 cm/s (curvature 0.00175; published value ≈0.00176). Powerslide 4.58 rad/s. A full reversal crosses zero yaw in 50 ms ([turn reversal](#turn-reversal-19-december-2026)) | `Reference.Turning`, `Reference.TurnReversal` |
| Boost | Ground 1628, air 3000 cm/s², start 50 | Ground 991.67, air 1058.33 cm/s², 33⅓/s burn, 0.1 s minimum, start 33⅓ | `Reference.DriveBrakeBoost` |
| Jump | 485 impulse + 1050 hold for 0.16 s | 291.67 impulse, 1458.33 hold (62% for the first 0.025 s), 0.2 s maximum; second jump 291.67 | `Reference.Jumps` |
| Dodge window | 1.25 s from takeoff | 1.25 s after jump thrust ends; a press at 1.2417 s flips, one at 1.2583 s doesn’t | `Reference.Jumps` |
| Dodge kicks | Field-scaled 500 base | Forward 500, backward 534.17, side 500.47, diagonal (353.55, 353.89); at 1100 cm/s backward 915.78, side 715.13 | `Reference.Dodges`, matched exactly |
| Air control | Rate controller, gain 7.7 | RocketSim torque (130, 95, 400) with input-dependent damping and the 5.5 rad/s cap | `Reference.AirControl` |
| Flip cancel | Counter-pitch also stopped the spin | Counter-pitch stops the dodge’s pitch torque; the spin fades under damping | `Practice.DirectionalFlips`: 5.5 → 4.0 rad/s after 0.12 s |
| Flip reset | Impossible: the probes saw only the court | Wheel rays hit the ball too; four wheels on the ball restore the dodge | `Reference.Dodges` |
| Recovery | Face sampling, custom slide | RocketSim auto-roll; upright after 0.27 s | `Reference.Recovery` |
| Supersonic | Grace refilled every step | 2200 entry; 2100 holds until the state has lasted 1 s in total | `Reference.SupersonicState`, `Practice.Supersonic` (ends 0.72 s after a dip at 0.3 s) |
| Ball touch | Assisted hood pop, approach-speed gates | RocketSim extra push every other step of contact: curve 0.65 → 0.55 → 0.30, Z ×0.35, forward ×0.65 | `Reference.BallTouch`: 500 / 1000 / 1400 / 2300 cm/s square hits leave at 1.36 / 1.36 / 1.35 / 1.29 × car speed |
| Roof carry | Outward roof force | No assist; the ball rides on friction 2 | `Reference.RoofCarry`: 8.1 cm drift in 1 s at 1000 cm/s, against about 11 cm from drag alone |
| Bumps and demos | Pre-solve prediction | Contact-driven bump curves; demolition on supersonic contact | `Reference.BumpsAndDemolitions`: bump at 1163 cm/s gives (917, 2, 232) |
| Respawn | 2.5 s | 3 s, centre of mass at 36 cm, boost 33⅓ | `Reference.BumpsAndDemolitions` |
| Pads | Own layout, radii 216 / 312 | RocketSim layout, cylinder 144 / 208, \|dz\| < 95, used even with a full tank | `Reference.Pads` |
| Kickoffs | Six lane entries at one depth | RocketSim’s five positions, mirrored for orange | `Reference.ScoringAndSpots` |
| Goal | 7817 cm on the long axis | Ball centre beyond 5124.25 + 91.25 | `Reference.ScoringAndSpots` |

### Bugs found by the reference checks

Each of these passed the older gameplay tests and failed a reference check.

- **Sleeping bodies.** Chaos put a car resting on its roof to sleep, so auto-roll never started. Car and ball now never sleep.
- **Inertia.** Chaos shifted the inertia for the offset centre of mass and tilted its axes. RocketSim uses the plain box inertia. It is now set on the physics thread every step.
- **Tyre friction input.** The friction curves were fed the rolling share of the slip. RocketSim feeds the sideways share. After the fix, the grip turn matches the published curvature.
- **Push timing.** Chaos finds contacts at the predicted end-of-step poses. Pushing for a contact that was still apart there spent the push one step early. The push now waits for the step the shapes actually meet.

### What the old checks encoded, and what replaced them

Several gameplay tests checked the old assists rather than the game. They now check the native behaviour:

- **Pickup.** A ball touched from the ground always rolls 2–4 m ahead under the reference push (swept from 180 to 450 cm/s, with and without boost). The test is now a catch: a ball dropped onto a cruising roof is carried for about a second.
- **Parked roof.** A ball resting on a parked roof drifts off unless it sits over the centre of mass, because the push points away from it.
- **Half flip.** Cancel early and hold the stick until the dodge torque ends. The roll only starts once the nose points back.
- **Roof slide.** It slows at the chassis friction, about 195 cm/s², instead of stopping in about 2 s.

### Goal profile on Windows, 16 December 2026

The opening measures 1785.51 cm across and 642.775 cm high, using [RLGym’s centre-to-post distance and height](https://rlgym.org/Cheatsheets/game_values/). The back is 880 cm beyond the physical goal plane at 5120 cm, following [RLBot’s field dimensions](https://wiki.rlbot.org/v4/botmaking/useful-game-values/). Scoring still uses the separate 5215.5 cm threshold.

The [shared goal mesh](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp) uses an original rounded profile. Both ends use 128 cm upper corner radii, a 16 cm inner lip rolling out onto the field, 68 cm trim and a 150 cm cut across each rear corner. These are design estimates informed by [game views](https://store.steampowered.com/app/252950/Rocket_League/) and the [field diagram](https://wiki.rlbot.org/img/useful-game-values/basic-dimensions.png). Only the opening and pocket dimensions above are verified against documented values.

`Reference.CourtGeometry` checks both shoulder diagonals within 0.1 cm and 1.5°, including the normal of the contacted facet. It also checks the post front at 5104 cm, the ramp end at 926.755 cm from centre and a rear diagonal at 5925 cm. The earlier square frame projected 51 cm onto the field. Visual sections fade separately while collision stays with the arena.

### Turn reversal, 19 December 2026

The 18 December playtest found that changing turn direction feels slow. `Reference.TurnReversal` steers full left for 0.75 s, then full right, and times the yaw rate from the switch. Throttle holds the speed (boost at 2300 cm/s).

| Start speed | Grip: zero crossing | Grip: 90% of new rate | Powerslide: zero crossing | Powerslide: 90% |
|---|---|---|---|---|
| 500 cm/s | 50 ms | 200 ms | 942 ms | 1000 ms |
| 1000 cm/s | 50 ms | 192 ms | 717 ms | 975 ms |
| 1500 cm/s | 50 ms | 217 ms | 492 ms | 942 ms |
| 2300 cm/s | 50 ms | 217 ms | 583 ms | 808 ms |

The steer angle switches in the step the input changes, as in RocketSim. A grip reversal is limited by the chassis inertia and the tyres. A powerslide keeps a tenth of the lateral grip (`HANDBRAKE_LAT_FRICTION_FACTOR`), so it carries its spin much longer. RocketSim was not run, so these times have no paired trace. Nothing in our solve adds a delay, and the test now guards the grip times.

The difference sat in front of and behind the physics:
- **Stick dead zone.** Ours rescaled from 40%, so a stick swept from left to right spent 80% of its travel at zero steering. The retail default is 20%. New profiles and **Restore defaults** now use 20%. Saves store only values that differ from the default, so the struct keeps 40% and older profiles keep it.
- **Car cam.** Chase cam followed a turn with a 96 ms time constant at stiffness 0.40. It now turns at the retail rate, 13.39/s × lerp(1, 3.427, stiffness): 38 ms at 0.40, 75 ms at 0 and 22 ms at 1. A quick reversal no longer looks slower on screen than it is.
- **Keyboard.** Keys reach the steer axis without smoothing. Holding both steer keys cancels, as an axis sum does.

### Still unverified

- **Curved surfaces.** The local mesh has its own sampled curves. Exact RocketSim bank, post and corner profiles remain unverified.
- **RocketSim not run.** Expected values come from reading its source. Paired traces from a RocketSim build would catch anything misread.
- **Retail game.** Agreement is with RocketSim `c2baacb` only. Retail behaviour, camera feel and input delay need playtests.
- **Windows.** The P12 Windows runs and frame-rate sweeps on the gaming PC haven’t been done; every result here is from the Mac.
- **Feel.** The camera rig was scaled to the smaller car (boom 292.8 cm), but camera, audio and feedback (P11) haven’t been rechecked in play.

## Before: source review of `07b9a2a`

15 December 2026 · [Paddle League `07b9a2a`](https://github.com/jonadevs/PaddleLeague/tree/07b9a2aeb4c356c8a9ee891837f4abb5d6fc16c2) · [RocketSim `c2baacb`](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02) · Standard Soccar, Octane configuration, 120 Hz

**The two simulations behave differently even with identical inputs.** The strongest matches are the tick rate, court and hitbox proportions, car-to-ball mass ratio, several flip constants and the extra push on firm shots. The largest differences are in aerial control, jump timing, wheel contact, ball handling and boost availability. These affect when the car gets to the ball and what happens on contact.

This is a source review of the current code, following up on [RLFeelResearch](RLFeelResearch.md). It distinguishes configured values, calculations and previously recorded tests. No new gameplay runs or paired replay measurements were made. [RocketSim’s accuracy note](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/README.md#accuracy) describes a community approximation. A match here establishes agreement with that revision only. [Jared Cone’s Psyonix presentation](https://media.gdcvault.com/gdc2018/presentations/Cone_Jared_It_Is_Rocket.pdf#page=6) independently supports Bullet, 120 Hz and the importance of tire friction.

### What a player would notice

| Situation | Finding | Confidence |
|---|---|---|
| Fast aerial | Relative to the field, air boost adds **89% more acceleration**. A fully held first jump provides **less** upward velocity from the jump itself. A tap and a hold therefore differ in ways a single gravity comparison misses. | Direct values and arithmetic |
| Late dodge | Both timers say 1.25 s. Ours starts on takeoff. RocketSim starts counting after jump thrust ends. A late press can work in one and fail in the other. | Direct control flow |
| Flip reset on the ball | A spent flip cannot be restored by wheel contact with the ball here. The ground queries only see static court geometry. | Direct control flow |
| Powerslide or wall approach | Our slide engages immediately and releases faster. Our steering targets a yaw rate and our wall support compensates for gravity. RocketSim solves forces at the wheels. | Different models. Turn radii unmeasured |
| Soft touch, carry or flick | Our approach-speed threshold, assisted hood pop, outward roof force and drag compensation change the ball’s path even when the hard-hit formula agrees. | Direct control flow |
| Kickoff or return after demolition | Our starting charge lasts **1.56 s** of continuous boost versus about **1.00 s**. Our spawn routes differ and the demolition wait is **0.5 s shorter**. | Nominal resource and timer values |

### 1. Units, field and bodies

The earlier notes use two conversions. The field is **1.5 cm per reference unit**. The project’s speed factor is **3600 / 2300 ≈ 1.56522**. For equal elapsed seconds, distance, speed and acceleration must all scale by the same length factor to preserve trajectories. This review divides linear quantities by **1.5** for field-relative comparisons. It also checks the project’s own speed factor where relevant. Durations, angles and mass ratios need no length conversion.

| Quantity | Paddle League, cm and seconds | Reference, uu and seconds | Finding |
|---|---:|---:|---|
| Physics step | 1/120 s | 1/120 s | Same nominal cadence. Chaos here, modified Bullet in RocketSim |
| Half length / half width / back of net | 7680 / 6144 / 9000 | 5120 / 4096 / 6000 | Same proportions |
| Goal half width / height | 1339 / 964 | 892.755 / 642.775 | Within 0.2 cm of scaled RLGym dimensions |
| Corner cut / bank radius | 1728 / 384 | 1152 / 256 ramp height | Same headline dimensions. Curved collision surfaces are built separately |
| Ceiling | 3066 | RLGym 2044, RocketSim plane 2048 | Exact against RLGym, 6 cm lower than the scaled RocketSim plane |
| Car box L × W × H | 181 × 130 × 58 | 120.507 × 86.6994 × 38.6591 | Each dimension within 0.25 cm after scaling |
| Box centre forward / above mass centre | 21 / 31 | 13.8757 / 20.755 | Near match. The local mass offset has the opposite sign by definition |
| Ball radius | 137 | 91.25 | 0.125 cm larger than scaled |
| Car / ball mass | 640 / 106.67 kg | 180 / 30 simulator units | Same 6:1 ratio. Absolute mass and solver inertia are separate questions |
| Gravity | −980 cm/s² | −650 uu/s² | Scaled reference is −975. Downward magnitude is 0.51% higher here |
| Motor / supersonic / car cap | 2207 / 3443 / 3600 | 1410 / 2200 / 2300 | All agree under the speed factor, all 4.35% higher per field length |
| Ball speed cap | 9391 | 6000 | Same 4.35% difference |

**Travel-time check.** At constant top speed from midfield to the goal line, 7680 / 3600 gives **2.133 s** here. RocketSim gives 5120 / 2300 = **2.226 s**. That is about **93 ms or 11 physics ticks earlier** here. This calculation excludes acceleration, steering and contact. It is not a measured kickoff time.

Evidence from [physics constants](../Source/PaddleLeague/Private/PaddlePhysics.h#L9-L25), [engine configuration](../Config/DefaultEngine.ini#L7-L10), [arena](../Source/PaddleLeague/Private/PaddleArena.h#L22-L33), [car](../Source/PaddleLeague/Private/PaddleCar.h#L42-L54), [ball](../Source/PaddleLeague/Private/PaddleBall.h#L23-L45), [RLGym](https://rlgym.org/Cheatsheets/game_values/), [RocketSim constants](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L9-L151), [car configuration](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/CarConfig/CarConfig.cpp#L20-L94) and [ceiling construction](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Arena/Arena.cpp#L1034-L1054). The project reads world gravity. The installed UE 5.9 `Engine/Config/BaseEngine.ini` sets −980 and the project config has no override. A live world value was not sampled.

### 2. Boost, jumping and air control

These are contributions to velocity or acceleration before gravity, contacts, damping and caps. The last column compares Paddle League with the reference multiplied by **1.5**.

| Input | Paddle League | RocketSim | Field-relative difference |
|---|---:|---:|---:|
| Ground boost | 1627.83 cm/s² | 991.67 uu/s² | +9.4% |
| Air boost | 3000 cm/s² | 1058.33 uu/s² | +89.0% |
| Forward throttle in flight, no boost | 0 | 66.67 uu/s² | Absent here |
| First jump impulse | 485 cm/s | 291.67 uu/s | +10.9% |
| Full-rate jump hold | 1050 cm/s² | 1458.33 uu/s² | −52.0% |
| Minimum / maximum hold | No forced minimum / 0.16 s | 0.025 / 0.20 s | Earlier cutoff here |
| Neutral second jump | 415 cm/s | 291.67 uu/s | −5.1% |

**Boost.** Even with the project’s speed factor, the air boost contribution is **81.1%** higher and ground boost is **4.9%** higher. Our boost burns 32 units/s and stops when released. RocketSim burns 33⅓/s and has a 0.1 s minimum while fuel remains. A full tank lasts 3.125 versus 3.0 s. Our reset charge is 50 versus 33⅓. [RLGym](https://rlgym.org/Cheatsheets/game_values/) lists one boost acceleration. [RLBot’s values](https://wiki.rlbot.org/v5/botmaking/useful-game-values/) and [RocketSim’s boost branch](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L499-L535) distinguish ground from air.

**Jump.** For an upright car, our full first-jump contribution is 485 + 1050 × 0.16 = **653 cm/s**. RocketSim reduces hold force to 62% for the first 0.025 s. Integrating its nominal time windows gives **about 854 cm/s** at field scale, so our nominal total is **about 24% lower**. This estimate excludes tick rounding and wheel forces. It does not predict actual apex height. Our thrust follows the takeoff surface normal throughout the hold. RocketSim uses the car’s current up direction. The [RLBot jump guide](https://wiki.rlbot.org/v5/botmaking/jumping-physics/) uses a simplified early-jump model. The calculation uses the [simulator’s actual branch](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L548-L594).

**Rotation.** At rest, with one full input and no flip, our controller commands about **23.87 / 20.41 / 35.81 rad/s²** in pitch / yaw / roll. RocketSim’s corresponding magnitudes are **12.46 / 9.11 / 38.35**. Our controller drives toward fixed rates with gain 7.7 and the chassis adds angular damping 0.45. RocketSim varies damping by axis and input. Its 5.5 rad/s limit covers the entire car after the solve. Our 5.5 limit is explicit during flips and turnover, with no equivalent general clamp found. The earlier conclusion that air control already matches is unsupported.

See [car constants and damping](../Source/PaddleLeague/Private/PaddleCar.cpp#L28-L87), [jump and boost logic](../Source/PaddleLeague/Private/PaddleCar.cpp#L401-L486), [air controller](../Source/PaddleLeague/Private/PaddleCar.cpp#L558-L570), [RocketSim torque](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L597-L682) and [post-step cap](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L178-L205).

### 3. Dodges, wheel contact and recovery

- **Timing.** Our second-jump countdown starts on the first press and runs through launch. RocketSim advances it only after jumping ends. At a full hold this can shift the deadline by about 0.2 s. Both allow an untimed opportunity after leaving a surface without jumping.
- **Input.** Our default gamepad stick dead zone is 18% per axis. The dodge test then checks the length of the processed pitch and steering vector against 0.28. RocketSim’s default threshold is 0.5 on the sum of absolute pitch, yaw and roll. At the physics input level, 0.35 pitch alone selects a flip here and a neutral jump there. Opposing roll and yaw can cancel the direction in RocketSim. Our dodge logic omits roll. These are simulator defaults, independent of any individual player's settings.
- **Flip.** The 500 base kick under the project speed conversion, side and backward multipliers, roll/pitch coefficients 260/224, 0.65 s torque duration, 0.95 s effective pitch lock and 35% vertical damping window are close matches. RocketSim’s active pitch lock uses 0.65 + 0.30 s. Our counter-pitch also reduces angular velocity already accumulated, whereas RocketSim scales ongoing torque and permits air control. Matching constants do not imply matching half-flips or speed flips.
- **Landing and resets.** RocketSim counts at least three wheel hits as grounded and can raycast against dynamic bodies. Here four wheel probes plus a centre probe see only the arena. Any accepted close probe can qualify for landing subject to the normal-speed and jump-state checks. A normal must pass the 0.55 alignment test. A car that spends its flip and then lands wheels-first on the ball alone cannot regain it through this path. This is separate from driving off the ceiling with an unused flip.
- **Recovery.** Both use a roll-alignment coefficient of 80, a surface push equivalent to 150 cm/s², and a turnover lasting up to 0.4 s with a spin coefficient of 50. RocketSim’s special upside-down flip requires a fresh jump press and kicks along negative car up. Ours also accepts either throttle direction and kicks along the surface normal. RocketSim considers partial wheel contacts for auto-roll. Our recovery samples chassis faces and applies a separate sliding slowdown.

Local evidence from [input processing](../Source/PaddleLeague/Private/PaddlePlayerController.cpp#L660-L679), [probe and landing logic](../Source/PaddleLeague/Private/PaddleCar.cpp#L574-L616), [court filter](../Source/PaddleLeague/Private/PaddleCourtQuery.cpp#L8-L23) and [dodge and recovery](../Source/PaddleLeague/Private/PaddleCar.cpp#L693-L822). Compare [wheel state](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L102-L143), [vehicle rays](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/btVehicleRL/btVehicleRL.cpp#L133-L152), [default dead zone](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/CarConfig/CarConfig.h#L37) and [flip and recovery branches](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L684-L867).

### 4. Driving, powerslides and walls

| Behaviour | Paddle League | RocketSim / community evidence |
|---|---|---|
| Throttle | Pedal sets a target speed. Acceleration includes a holding term even above the motor limit | Pedal scales wheel force. Torque falls to 10% at 1400 and zero at 1410 uu/s |
| Braking / coasting | Up to 4550 / 540 cm/s² from the drive controller. Braking scales with pedal | RLBot reports about 5250 / 787.5 cm/s² at field scale. RocketSim uses wheel brakes and a low-speed stop branch |
| Steering | Targeted yaw rates from 2.15 to 1.45 rad/s with a low-speed ramp. Slide target 3.95. The native port replaced this with RocketSim’s steer angle | Front wheel steering angle depends on speed. Wheel slip and contact forces determine yaw |
| Slide grip | Full on press, decays over 0.14 s | Handbrake rises over 0.20 s and falls over 0.50 s from full |
| Suspension | Shared support and orientation correction, 33 cm probe extension. Wheel radius 25 cm drives visual rotation | Front/rear wheel geometry differs, with per-wheel springs and compression/rebound damping. Scaled suspension travel 18 cm |
| Walls and goal curves | 420 cm/s² base adhesion, speed and slope terms, compensation for downhill gravity, reduced ceiling hold and a special goal-curve speed correction | Surface-normal force starts at 0.5 g for the standard car and reaches 1.5 g on a moving vertical wall. Suspension and tire forces act separately |

The previous comparison of 420 cm/s² with half gravity misses the other forces. On a vertical wall at full traction, our adhesion term reaches **1670 cm/s²** before support and separately cancels tangential gravity. RocketSim’s sticky term alone is **1462.5 cm/s²** at field scale. Net wall acceleration, turn radius and landing times remain unmeasured.

Compare [local driving](../Source/PaddleLeague/Private/PaddleCar.cpp#L457-L557), [RocketSim wheel update](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L352-L497), [steering and grip curves](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L417-L492) and [RLBot driving measurements](https://wiki.rlbot.org/v5/botmaking/useful-game-values/).

### 5. Ball flight, hits and carries

**Firm touches are the closest match.** Both set car–ball friction to 2 and restitution to 0. Both use relative linear speed and the line from car mass centre to ball, reduce vertical and forward contributions, and apply an extra velocity change to the ball alone. The 0.65 / 0.65 / 0.55 / 0.30 curve agrees at 0 / 500 / 2300 / 4600 under the project speed factor. The 4600 cap applies to the **input speed**, not the resulting velocity change. Both allow at most one extra push per car every other step. RocketSim consumes its cache after the solve. Paddle League consumes it at the next step’s start, after match rules have already read the state.

**Soft contacts diverge.** Here the deepest contact must be within 1.5 cm and the closing speed along its normal must reach 20 cm/s. A glancing touch can have substantial relative speed and still miss that second test. RocketSim’s callback has no equivalent normal-speed gate. Our assisted boost pop can add a separate kick within 0.35 s of a gentle touch. On a supported roof carry, our code offsets drag at the car’s speed and pushes outward. At 30 cm offset that extra term alone is **240 cm/s²**, even with zero relative speed. Neither [Mish’s collision study](https://www.smish.dev/rocket_league/ball_simulation_3/) nor the reviewed [RocketSim hit code](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Ball/Ball.cpp#L237-L287) describes those assists.

**Flight and rebounds also differ.** Local ball linear/angular damping is 0.055 / 0.10. RocketSim sets 0.03 linear damping and leaves angular damping at zero. With drag alone, one second retains about **94.65% vs 97%** of horizontal speed and **90.48% vs 100%** of spin. These are isolated estimates, using 120 applications of the Chaos multiplier and Bullet’s standard damping law. RocketSim caps spin at **6 rad/s**. No equivalent project-level ball clamp was found. Our ball material sets 0.57 restitution with Max combine and 0.34 friction. RocketSim’s static arena contact resolves to 0.60 and 0.35. The Chaos material pair and solver determine actual rebounds, so 0.34 alone does not establish effective friction.

See [local contact and push](../Source/PaddleLeague/Private/PaddleBall.cpp#L397-L475), [carry and pop](../Source/PaddleLeague/Private/PaddleBall.cpp#L572-L616), [local materials](../Source/PaddleLeague/Private/PaddleBall.cpp#L33-L60), [step order](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L166-L201), [RocketSim ball setup and limits](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Ball/Ball.cpp#L85-L142), [curve](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L496-L503), [Bullet damping](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/libsrc/bullet3-3.24/BulletDynamics/Dynamics/btRigidBody.cpp#L152-L164) and [static material combination](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/libsrc/bullet3-3.24/BulletCollision/CollisionDispatch/btManifoldResult.cpp#L56-L77). The installed UE 5.9 source uses a per-step drag multiplier of 1 − damping × Δt in `Chaos/Private/Chaos/PBDRigidsEvolutionGBF.cpp` around line 920.

### 6. Pads, kickoffs, bumps and scoring

| Area | Comparison |
|---|---|
| Pads | Both have 28 small and 6 large, awards of 12 and 100 capped at 100, cooldowns of 4 and 10 s, and scaled radii of 216 and 312 cm. Positions differ. For example, a large midfield pad is 5270 cm from centre here versus 5376 scaled. Our test uses chassis location and a 102 cm height ceiling. RocketSim checks the body origin against a cylinder and uses a separate box check for an already tracked car. |
| Kickoffs | Our score selects from six mirrored lane entries including two centre entries. All start 4181 cm downfield from centre. RocketSim shuffles five positions at three different depths. The straight centre start is 6912 cm from midfield at field scale. Approach distances differ even before boost and jump inputs. |
| Supersonic | Both have 2200 entry, 2100 maintenance under the speed conversion, and a one-second timer. Ours refills the timer every step at or above entry. RocketSim counts total continuous supersonic time. After two seconds above entry, dipping to 2150 in each system’s speed units leaves ours active for about another second. RocketSim drops it immediately. This can affect demolitions as well as cues. |
| Bumps | Our car material uses 0.02 friction and 0 restitution with Min combination. RocketSim overrides car–car contacts to 0.09 / 0.1 and car–world to 0.3 / 0.3. It also adds a speed-dependent bump with a 0.25 s repeat cooldown. No parallel scripted non-demolition bump was found here. |
| Demolitions | Our pre-solve check requires supersonic status, 3200 cm/s forward, 2000 cm/s closing speed and two 0.85 alignment checks. RocketSim uses the actual contact point, relative motion and supersonic status. We wait 2.5 s and choose the safer of two spots. RocketSim defaults to 3 s and randomly selects from four. |
| Scoring | Our ball centre must reach 7817 cm along the field and fit the goal bounds. RocketSim checks beyond (5124.25 + 91.25) × 1.5 = 7823.25 cm on the long axis. This 6.25 cm difference can matter near the line. The games use different axis conventions. |
| Match flow | Paddle League has a 300 s bot duel, three-second countdown, first-touch clock start, floor detection at zero, overtime and a 1.75 s goal phase. The reviewed simulator exposes physics events and kickoff helpers. These cannot certify retail match timing, bot decisions, online input latency or replay behaviour. |

Local evidence from [pad layout](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp#L224-L245), [pickup logic](../Source/PaddleLeague/Private/PaddleArena.cpp#L52-L73), [supersonic state](../Source/PaddleLeague/Private/PaddleCar.cpp#L388-L392), [demolition](../Source/PaddleLeague/Private/PaddleCar.cpp#L212-L242), [scoring](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L35-L42), [clock](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L204-L269) and [spawn rules](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L408-L508). Compare RocketSim [pad checks](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/BoostPad/BoostPad.cpp#L64-L104), [locations](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L251-L398), [supersonic timer](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L153-L169), [bumps](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Arena/Arena.cpp#L324-L414), [respawns](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/Car.cpp#L43-L69) and [goal check](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Arena/Arena.cpp#L893-L901).

### 7. Camera, controls and sound

**Camera.** The earlier 90 m retreat has already been removed. The [current rig](../Source/PaddleLeague/Private/PaddleCar.cpp#L1144-L1297) uses a 439.2 cm default boom, a floor clamp, partial upward following, a sideways glide and up to 3% supersonic pullback. The [preferences](../Source/PaddleLeague/Private/PaddlePlayerController.h#L37-L83) default to 86° FOV and stiffness 80. That setting yields a **0.148 s switch** and does not control speed-dependent distance. There are no independent height, angle, swivel or transition controls. The input is sampled in the car’s frame tick and submitted to fixed physics steps. The [project notes](../README.md#L183) describe about two steps of visual interpolation. That is not a measurement of total controller-to-screen delay.

[Epic’s help page](https://www.epicgames.com/help/en-US/c-202300000001622/c-7261959845275/a202300000018048) confirms the player-facing camera options. [Esports.net](https://www.esports.net/wiki/guides/best-camera-setting-rocket-league/) reports common 108–110° FOV choices and describes stiffness, manual swivel and transitions. These are player preferences, **not verified factory defaults**. The guide associates swivel with manual looking, so the backlog’s interpretation as automatic ball tracking remains uncertain. [Dignitas](https://dignitas.gg/articles/rocket-league-understanding-the-cameras) discusses how players use each camera. The [Three.js discussion](https://discourse.threejs.org/t/of-cars-and-balls/92067) is anecdotal evidence about cage visibility. None establishes a precise camera algorithm.

**Sound.** [PaddleAudio](../Source/PaddleLeague/Private/PaddleAudio.cpp#L64-L175) synthesizes impacts, pitch variation, bounces and ducking. [Bot impact events](../Source/PaddleLeague/Private/PaddleCar.cpp#L168-L193) pass 45% of impact speed into the player’s sound path, which then clamps it. That is not a fixed loudness ratio. [Michael Ault’s GDC session description](https://gdcvault.com/play/1025265/The-Audio-Journey-of-Rocket) gives historical context. The listed Sonniss articles from [GameFromScratch in 2024](https://gamefromscratch.com/sonniss-27-5gb-sound-effect-giveaway-at-gdc-2024/) and [Bedroom Producers Blog in 2026](https://bedroomproducersblog.com/2026/03/16/sonniss-gdc-2026-bundle/) cover sound libraries. None provides a reference mix, impact levels or physics data.

### 8. What the existing tests actually establish

The [earlier hit report](RLFeelResearch.md#1-hitting-the-ball-too-weak-and-inconsistent) records a square 1400 hit at **1.35× car speed and 16°** against a **1.39× and 19°** estimate. [BallHits](../Source/PaddleLeague/Private/PaddleHitTest.cpp#L18-L36) builds that estimate using our own geometry and push curve. Its [assertions](../Source/PaddleLeague/Private/PaddleHitTest.cpp#L145-L171) allow 8% speed and 5° elevation error for square hits. A passing test cannot independently verify the curve or contact solver. Likewise, the [0.51 s roof-edge measurement](RoofDribbleMeasurements.md#parked-car) describes our game only.

The largest remaining evidence gaps are paired measurements of jump height and timing, time to turn or stop, wheel contact and reset eligibility, post-touch ball velocity and spin, and camera position through a wall approach. Meaningful comparisons require the same starting pose relative to the field, inputs on the same simulation ticks, and separate records of simulation state and displayed frames. Until then, the numerical differences above are defensible findings about the code. Their combined effect on a particular player’s timing remains unmeasured.

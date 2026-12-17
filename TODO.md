# Paddle League to-do

Reference values come from RocketSim, an open-source simulator of the reference game ([RLConst.h](https://github.com/ZealanL/RocketSim/blob/main/src/RLConst.h), [Car.cpp](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/Car.cpp), [CarConfig.cpp](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/CarConfig/CarConfig.cpp)), and from the [RLGym game values](https://rlgym.org/Cheatsheets/game_values). The active plan uses native physics units and checks field dimensions, angles and timing against those references. Paddle League keeps its original artwork and independently authored court.

## Multiplayer playtest follow-up · 16 December 2026

The [playtest polish and controller support plan](Planung/PlaytestPolish.md) tracks the seven changes in Windows playtest build 0.7.1, the automated checks and the remaining hands-on tests.

## Physics implementation plan

**Planning only · 15 December 2026**

**Revised target for P01–P12.** Use 1:1 dimensions for the field, car and ball. The 1.5× world and the audit’s scaled comparisons describe the old build only. The [physics comparison](Planung/PhysicsComparison.md) records the behaviour before (`07b9a2a`) and after the native port, the sources and the remaining uncertainties.

**Status after the native port (branch `physics/native-scale`).** The car, ball and court now run RocketSim’s model at 1 cm per unit, and `PaddleLeague.Reference.*` checks it step by step against values worked out from RocketSim’s source. All 52 automation tests pass on the Mac. A box is ticked only where its full wording is met. Most phases are implemented and pass their reference checks, but their exit checks also ask for paired RocketSim traces, negative tests, Windows frame-rate runs or edge cases that haven’t been done:

- **No paired traces yet.** RocketSim was read, not built or run. Every expected value is a constant or a hand calculation (P01).
- **Flat court.** The court has RocketSim’s flat faces at native size, but its banks, goal curves and corner ramps (RocketSim’s collision meshes) aren’t used. P02’s slope profiles are unmeasured.
- **Visual refits.** The parked car, ball shell, visible goal frame, stands, grass contacts and review cameras now use the native court and vehicle dimensions. P11’s live camera, audio and feedback checks remain open.
- **Player feedback.** Jona reported a [successful native-scale physics playtest](#playtest-feedback). P12’s full Windows matrix and scenario-by-scenario keyboard and gamepad checks remain open. Use the pinned RocketSim revision as a measurable benchmark for Paddle League. A passing comparison establishes agreement with that simulator in the tested scenarios. Retail gameplay, camera feel and perceived input delay need separate evidence.

This sequence takes precedence over conflicting targets in the older playtest notes below. In particular, item 1 retained the old speeds, item 6 tuned a custom roof force and item 9 specified a different supersonic timer. Keep those notes as the baseline. Preserve the 120 Hz step, shared physics across all courts, original artwork, control bindings and existing saves.

| Order | Work | Why now |
|---|---|---|
| P01–P02 | Independent measurements, scale, collision geometry | Give every later comparison the same clock, coordinates and starting pose |
| P03–P05 | Ball motion, wheel contact, driving and boost | Establish how a body moves and lands before tuning tricks or collisions |
| P06–P07 | Jumps, aerials, dodges, resets and recovery | These depend on wheel state, support forces and the point where jump thrust stops |
| P08–P09 | Hits, carries, bumps and demolitions | Both bodies and the supersonic state must already be reliable |
| P10–P12 | Match play, presentation and final validation | Recheck everything that depends on the resulting trajectories and event timing |

### P01 · Establish an independent baseline

- [ ] **Record paired scenarios before tuning.** Use the [audited RocketSim revision](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02) with standard Soccar settings and the Octane configuration. Save versioned inputs and expected observations separately from Paddle League’s formulas. Include body origins, orientation, linear/angular velocity, wheel flags, jump state, boost and event ticks. Document axis swaps, handedness, units, mass centre versus box centre and the sampled point in each solver step.
- [ ] **Make the driver repeatable.** In [PaddleGameMode.cpp](Source/PaddleLeague/Private/PaddleGameMode.cpp) and [PaddlePracticeTest.cpp](Source/PaddleLeague/Private/PaddlePracticeTest.cpp), feed recorded controls and resets by physics tick. Record when a teleport actually settles. Compare left/right roof exits per step and reproduce the natural wall aerial without placing the ball mid-play. Keep the existing isolated tests for diagnosis. Follow the [fixed-rate notes](#open-from-fixed-rate-physics) for the frame-order failures.
- [ ] **Set acceptance criteria before changing behaviour.** Compare published constants, plane positions, angles and tick counts directly at source precision. Only allow documented numeric representation error for known geometry. The following proposed tolerances apply to measured motion across engines. Repeat each short case at 60, 120, 200 and 240 render FPS with the same 120 Hz input stream. Require identical discrete outcomes in repeated local runs. For comparisons between engines, start with a proposed one-tick allowance for isolated events, 2% for nonzero speeds and distances, and 2° for directions. Use absolute errors near zero. Measure baseline variation and document case-specific tolerances before tuning. Report first divergence, worst error and the trace for any miss. Keep long, chaotic matches out of these short-trajectory limits.
- [ ] **Exit check.** Replaying the same inputs reproduces the local baseline, including at the four frame rates. An intentionally shifted input is detected. Separate independent reference measurements, analytic estimates and local regression tests in the report. Record any missing reference case as unverified.

### P02 · Set native units and verify the whole playable surface

**Target one Unreal centimetre per reference unit, one second per second.** Use the [RLGym field dimensions](https://rlgym.org/Cheatsheets/game_values/), [RLBot geometry and orientation notes](https://wiki.rlbot.org/v5/botmaking/useful-game-values/) and [pinned simulator constants](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L12-L146). The values below are nominal physical dimensions. Measurements of contact include the shape and solver margins.

| Measurement | Native target in cm | How to check it |
|---|---|---|
| Playable length × width | **10,240 × 8,192** | Measure between goal planes and between side walls at midfield. Exclude net depth and wall thickness |
| Goal lines / side walls | ±5120 / ±4096 | Use Paddle League’s long X axis and lateral Y axis. Verify both ends from the origin at floor level |
| Straight sides / ends | 7936 / 5888 | Extend the straight faces to their theoretical intersections with the corner planes, ignoring blends and the goal opening |
| Four corners | 1152 cut on each leg, **45°** in plan | The ideal diagonal joins absolute (X, Y) positions (3968, 4096) and (5120, 2944). Check both axes and every reflected corner |
| Goal opening and depth | 1785.51 wide, 642.775 high, 880 deep | Verify inner posts at ±892.755, underside of bar and back plane at absolute X = 6000. Test clearance separately for the ball and chassis |
| Floor / ceiling | 0 / 2048 simulator plane | [RocketSim places the plane at 2048](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Arena/Arena.cpp#L1034-L1054). RLGym lists 2044. Record the observed ball-centre height and contact surface separately. Keep the retail discrepancy open pending measurement |
| Banks and goal curves | Lower ramp rises about 256 | Verify each transition independently. The lower ramp is described as noncircular. Its height alone cannot establish radius, slope or the upper and goal profiles |
| Car and ball | Box 120.507 × 86.6994 × 38.6591, radius 91.25 | Check [box centre and wheel offsets](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Car/CarConfig/CarConfig.cpp#L20-L94), including box centre 13.8757 forward and 20.755 above the mass centre. Measure resting heights under load |

- [x] **Convert the simulation as one change.** In [PaddlePhysics.h](Source/PaddleLeague/Private/PaddlePhysics.h) retire the 1.5 length multiplier and the separate 3600/2300 speed multiplier. Audit `LengthScale`, `WidthScale`, `LayoutX`, `LayoutY`, `SpeedScale` and every literal distance, speed, acceleration and contact gap. Use native source values where available. Do not divide all existing numbers by the same factor. Verify −650 cm/s² in the live world, 1410 cm/s motor limit, 2200 entry and 2100 maintenance for supersonic, and car/ball caps of 2300/6000 cm/s. Compare the 180/30 simulator masses, inertia and 6:1 ratio in consistent units. Keep time, angular quantities and dimensionless coefficients independent of length.
- [ ] **Verify every orientation conversion.** Record the axis mapping, positive turns and degrees versus radians in one place. Test known forward, right and up vectors, 90° rotations about each axis, diagonal and inverted poses and both teams. Transform angular velocity with the correct handedness. Compare orientations by rotated basis vectors or quaternion angular distance, including wraparound at ±180°. Keep field heading, car pitch/yaw/roll, wheel steering, surface slope and camera angles separate.
- [ ] **Rebuild Paddle League’s own court geometry at native size.** In [PaddleArena.h](Source/PaddleLeague/Private/PaddleArena.h), [PaddleArena.cpp](Source/PaddleLeague/Private/PaddleArena.cpp) and [PaddleCourtGeometry.cpp](Source/PaddleLeague/Private/PaddleCourtGeometry.cpp) check the inner collision faces, wall offsets, mitres, posts, bar and goal pockets. Audit `AddRamp`’s circular quarter-turns, the half-circle at the back of the goal and `BankLineAngle` independently. The marking angle is decorative. Preserve the shared physical court across visual styles.
- [ ] **Measure slopes along the full profile.** Take cross-sections at midfield, near both ends, along diagonals, through corner joins, beside each post, under the bar and inside both nets. Record height, distance from the wall, tangent and inward normal from floor through wall to ceiling. Sample both sides of each seam and refine wherever curvature changes. Check flat floors, vertical walls, overhead faces and intermediate slopes separately. Compare against independent contact observations. Leave missing angles unverified and record any approximation.
- [ ] **Move every dependent system with the court.** Update [car](Source/PaddleLeague/Private/PaddleCar.h) and [ball](Source/PaddleLeague/Private/PaddleBall.h) colliders, wheel probes, spawn transforms, pads, scoring volumes, training positions, bot predictions and test fixtures before playing a match. Refit the original meshes, wheel hubs, exhaust, ball marker, camera clearances, cables, menu preview and scenery. Check reset bounds, HUD conversions, audio distances and saved camera settings. P03–P11 validate individual behaviours after this conversion.
- [ ] **Exit check.** Assert the table against both authored values and live geometry. Check first contact with rays, swept spheres and wheel probes. Reject a shifted plane or rotated corner in a negative test, even when the trajectory error stays below P01’s motion tolerances. Compare distances, normals, grazing rebounds and car transitions on both sides at low and high speed. Run `Fit`, `ArenaRampsAndGoals`, `GoalCurves` and `Style.Swap`. Confirm a 5120 cm midfield run at 2300 cm/s takes about 2.226 s. Also check each absolute value because a uniformly enlarged court and faster car can pass the same timing test.

### P03 · Isolate ball flight and arena rebounds

- [ ] **Measure a ball with no cars nearby.** In [PaddleBall.cpp](Source/PaddleLeague/Private/PaddleBall.cpp) compare drag against the reference’s 0.03 setting, free spin against zero angular damping and total spin against the 6 rad/s limit. Compare post-solve speed and spin on the same tick. Check that the selected damping law retains about 97% of horizontal speed after one second of free flight.
- [ ] **Measure the effective contact pair.** Compare normal restitution and tangential grip against 0.60 and 0.35 on floor, walls, banks, ceiling and goal backs. Account for Chaos material combination, bounce thresholds, penetration and high-speed collision detection. Keep car–ball overrides separate.
- [ ] **Exit check.** Trace a stationary drop, fast lob, spinning shallow bounce, rolling stop, corner rebound and multiple bounces. Compare first impact tick, rebound height, exit vector, spin and time to settle. Check for tunnelling at the cap and false ground contacts in the height cue and zero-clock rule.

### P04 · Rebuild wheel contact and support around measured loads

- [ ] **Separate wheel hits from driving eligibility.** Review [PaddleCourtQuery.cpp](Source/PaddleLeague/Private/PaddleCourtQuery.cpp) and `FindGroundNormal` in [PaddleCar.cpp](Source/PaddleLeague/Private/PaddleCar.cpp). Track each wheel’s body, point, normal, travel and relative motion. Include the ball and other eligible dynamic bodies, exclude the car itself and visual meshes. Distinguish world contact from dynamic contact. Compare the three-wheel grounded rule with the current centre probe, distance, landing-speed and 0.55 angle filters.
- [ ] **Resolve suspension and wall support.** Compare front and rear wheel placement, radii, rest lengths, travel, compression and rebound. Measure per-wheel loads before retiring the shared height correction. Isolate adhesion, gravity compensation, tilt correction, landing damping and goal-curve speed preservation. Check the reference’s slope-dependent 0.5–1.5 g adhesion separately from suspension. Avoid applying two supports for one contact.
- [ ] **Exit check.** Exercise zero through four contacts, partial landings, upside-down ball contact, another car, both walls, banks, goal curves and ceiling release. Verify contact flags, ride height, transitions, speed loss, detachment and no artificial energy gain. Save these traces for P06–P07.

### P05 · Calibrate driving, boost and supersonic state

- [ ] **Drive and brake.** Compare full and partial throttle in both directions, the motor torque falloff, reversing, coasting and the low-speed stop. Isolate the current holding acceleration and chassis damping. Measure time to speed, stopping distance and retained speed above the motor limit. Compare against the [native RLBot observations](https://wiki.rlbot.org/v5/botmaking/useful-game-values/) of about 3500 cm/s² braking and 525 cm/s² coasting at driving speed.
- [ ] **Turn and slide.** Compare steering angle, lateral slip, tire force and yaw at each [steering curve breakpoint](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L417-L452) and between points, including left and right at partial lock. Measure physical wheel angles separately from the visible steering animation. Evaluate the current yaw target and grip clamp against wheel forces. Test handbrake buildup over 0.20 s and release over 0.50 s, including short taps, reversals, wall turns and repeated slides. Record radius and time to turn 90° and 180°.
- [ ] **Unify fuel and thrust.** Check ground and air boost contributions of 2975/3 and 3175/3 cm/s² respectively, 100 capacity, 33⅓ starting charge and consumption per second, and the 0.1 s minimum activation with fuel remaining. Cover release, nearly empty tanks, depletion, landing while boosting, reset, kickoff and respawn. Verify a fresh charge lasts about one second and a full tank about three.
- [ ] **Check the supersonic clock.** Compare continuous time in state against the current refresh-on-every-fast-step rule. Test a dip between entry and maintenance after 0.2 s and again after 2 s, a drop below maintenance, repeated crossings, sideways and reverse travel. Keep demolition eligibility, trails, chevrons and camera response on the same state.
- [ ] **Exit check.** Run `Driving`, `Boost`, `SpeedAndDodges` and `Supersonic` alongside the paired traces. Confirm identical player and bot responses to identical controls.

### P06 · Calibrate jumps and free flight

- [ ] **Separate launch, hold and the second press.** In `StepPhysics` compare both neutral jump impulses at 875/3 cm/s, hold acceleration at 4375/3 cm/s², the first 0.025 s at 62%, and the 0.20 s maximum. Follow the car’s evolving up axis and account for residual wheel forces. Start the 1.25 s second-jump window when powered jumping ends. Preserve a free jump after leaving a surface without jumping.
- [ ] **Measure angular response.** Compare pitch, yaw and roll at full and partial input, release and reversal. Evaluate axis-dependent torque and damping against the current rate controller and 0.45 chassis damping. Check a general 5.5 rad/s angular limit through external hits. Include airborne throttle with and without boost. Resolve differing reverse-throttle accounts using separate measurements.
- [ ] **Exit check.** Run `DoubleJump`, `AerialHandling` and `FlightAndRecovery`. Record takeoff speed, apex height and tick, landing tick, rotation after a quarter turn and time to stop rotating. Cover taps, full holds, fast aerials, wall jumps and second presses one tick before, on and after expiry. Compare full trajectories independently of the audit’s idealized impulse totals.

### P07 · Verify dodge selection, flip resets and recovery

- [ ] **Trace raw inputs to actions.** In [PaddlePlayerController.cpp](Source/PaddleLeague/Private/PaddlePlayerController.cpp) distinguish stick filtering from dodge selection. Compare the 0.28 processed two-axis threshold with the simulator’s 0.5 combined pitch/yaw/roll threshold. Include directional and free roll, opposite yaw and roll, diagonals, small inputs and neutral jumps. Preserve bindings, saved preferences and keyboard operation.
- [ ] **Check the full flip.** Verify a 500 cm/s base kick, the directional factors, spin coefficients, vertical damping and 0.65 / 0.95 s timings. Compare heading projection, low-speed reversal and axis suppression. Isolate counter-pitch reducing existing spin versus reducing applied torque. Measure early, partial and late cancels, half-flips, speed flips and stalls. Sweep dodge direction across both axes and diagonals, comparing launch heading and the full rotation over time.
- [ ] **Exercise dynamic resets.** Spend a flip, make qualifying wheel contact with the ball and leave it, then use the restored action. Check the exact tick of eligibility. Repeat with insufficient contacts, chassis-only hits, sustained contact, an already unused flip and ceiling release. Verify no duplicate grant or extra ball impulse.
- [ ] **Separate recovery paths.** Compare partial-wheel auto-roll, slide slowdown, surface alignment and inverted turnover. Test fresh jump versus held throttle or reverse, car-down versus surface-normal impulse of 200 cm/s, and control lockout. Test immediately below, at and above the 2.8 rad roll and 45° slope boundaries without rounding 2.8 rad to 160°. Reuse [StuckRecovery](Source/PaddleLeague/Private/PaddleRecoveryTest.cpp) on floor, bank and goal frame.
- [ ] **Exit check.** `DirectionalFlips`, `Chassis` and the recovery cases agree on the selected action, rate history, reset count and final orientation. Repeat mirrored approaches and recheck the natural wall aerial from P01.

### P08 · Calibrate car–ball touches and carries

- [ ] **Keep the verified contact terms under test.** Inspect `ModifyCarContacts`, `BeginStep` and `RunStep`. Confirm pair friction 2, restitution 0, mass-centre direction, curve, 4600 cm/s relative-speed input cap and per-car cooldown. Compare application after the solve with the current next-step queue. Check what scoring, resets and the speed cap see on the intervening tick.
- [ ] **Separate soft-touch effects.** Independently measure the 1.5 cm separation check, 20 cm/s closing-speed gate, assisted boost pop, roof spread/dead zone/limit and drag compensation. Remove or retune each contribution only against paired results. Recheck sustained contact, simultaneous touches, flick separation and goal resets for stale or doubled pushes.
- [ ] **Exit check.** Extend [BallHits](Source/PaddleLeague/Private/PaddleHitTest.cpp) with independent expected trajectories at 500, 1000, 1400 and 2300 cm/s, including glancing, spinning, airborne and opposing hits. Vary arrival angle and vertical offset independently. Record contact normal, incoming and outgoing azimuth and elevation, speed and spin for both bodies. Include both sides of the goal frame and wall seams. Repeat [roof measurements](Planung/RoofDribbleMeasurements.md) at rest and in motion, including tiny offsets, mirrored starts at equal fractions of the new roof width and length, catches, S-turns, hood pickups and flicks. Retain the old 0.51 s edge time as historical evidence only.

### P09 · Resolve bumps, demolitions and respawns

- [ ] **Separate contact pairs.** Measure car–world friction/restitution against 0.3/0.3 and car–car against 0.09/0.1. Recheck wall landings and chassis recovery after changing either pair. Compare ground and air bump impulses, vertical response and the 0.25 s repeat cooldown independently of ordinary collision response.
- [ ] **Use the contact trace to decide outcomes.** Compare `TryDemolish`’s predictive speed, closing and alignment gates with actual bumper position, relative motion and P05’s supersonic state. Exercise nose, side, rear, glancing, mutual and sustained contact in both car orders. Ensure a single contact cannot both bump and demolish the same victim.
- [ ] **Exit check.** Compare a 3 s absence with today’s 2.5 s, the four reference respawn choices with our safer-of-two rule, spawn height, heading and restored fuel. Check [respawn poses](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L392-L398) in both team frames. Detect any unintended aim toward midfield from an offset start. Test seeded selection for repeatable matches. Verify no hidden collision, input, pad pickup or camera jump while out. Watch one complete demolition and return in a real duel.

### P10 · Recheck routes, scoring and match rules

- [ ] **Pads.** Preserve counts, charge and recharge times. Check all 34 centres in the same coordinate system as the field and verify native small/large pickup radii of 144/208 cm. Compare pickup by body origin, vertical cylinder and continued overlap against the current chassis-height check in [PaddleArena.cpp](Source/PaddleLeague/Private/PaddleArena.cpp). Test edge misses, jumping over a pad, waiting on cooldown, full tanks and two simultaneous arrivals. Measure pickup ticks, headings, available boost and detours on mirrored routes. Report any remaining position or timing difference for each pad.
- [x] **Goal opening and post profile.** Both goals use the same rendered and playable arch, rounded lip, capped ramp ends and bevelled rear corners. See [measurements and estimated radii](Planung/PhysicsComparison.md#goal-profile-on-windows-16-december-2026).
- [ ] **Kickoffs and goals.** Compare the six-entry lane cycle with five shuffled positions at three depths. Compare lateral offset, depth and starting yaw separately for [each kickoff pose](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/RLConst.h#L355-L362). Measure approach angle, time to first touch and boost remaining for each side. Check forward vectors explicitly because aiming at the ball from an offset changes the starting angle. Use reproducible seeds for variable placements. Distinguish the physical 5120 cm goal plane from the [simulator’s scoring check](https://github.com/ZealanL/RocketSim/blob/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src/Sim/Arena/Arena.cpp#L893-L901). Test the ball centre just before, at and strictly past 5124.25 + 91.25 = 5215.5 cm on each end, including posts, crossbar, high speed and rebounds. Verify one goal per crossing and no phantom scores outside the mouth.
- [ ] **Exit check.** Revisit [bot predictions](Source/PaddleLeague/Private/PaddleBot.cpp) only after player physics settle. Run `Duel.MatchFlow`, `Duel.RepeatableMatch` and `MatchDuration` through countdown, first touch, the final airborne ball, floor contact, overtime and post-goal reset. Verify equal rules for both cars, including after pause and style swaps. Keep local match timings documented where independent evidence is unavailable.

### P11 · Validate how the physics look, respond and sound

- [x] **Ball cam speed and floor tracking.** Checked centre aim, the signed distance response, FOV, stiffness, instant and blended switching, high balls, wall runs and local fading at 60, 120, 200 and 240 FPS on Windows. The [measurements and remaining approximations](Planung/RLFeelResearch.md#camera-settings-december-2026) distinguish the tests from a paired retail capture.
- [ ] **Remove Free Look.** Keep car cam and ball cam, momentary swivel and rear view. Remove persistent mouse and stick offsets, the modifier, recenter shortcuts and related settings. Check the Modern preset, old saves and D-pad Down in Free Play.
- [ ] **Camera and input.** Compare 86°, the original 90° preset and the 110° custom defaults in identical plays. Record boom length, height, pitch, yaw, roll, horizontal and vertical FOV at fixed aspect ratios. Check tracking under a high ball, wall glide, floor clearance, cage visibility and speed changes. Compare swivel and switch angles over time against matched reference footage, including smoothing and shake. Measure input tick, simulation response and displayed frame separately before considering interpolation changes. See [camera settings and migration](#after-the-list).
- [ ] **Feedback.** Check both cameras, the height marker, speed cues, last-touch colour, engine pitch, boost and impact levels after the speed and impulse changes. In [PaddleAudio.cpp](Source/PaddleLeague/Private/PaddleAudio.cpp) check overlapping hits, bounce thresholds, ducking and the bot’s current 45% impact-speed input. Verify one audible event per intended impact. Keep subjective camera and mix preferences separate from physics results.
- [ ] **Exit check.** Repeat `Control.BallCamAndPickup`, `Control.BallHeightCue`, `Camera.WallView`, `Camera.LocalFade`, `CourtAudio` and controller tests. Review a high lob, roof carry, aerial, wall transition and demolition in motion. Confirm camera and sound options leave physics traces unchanged.

### P12 · Validate the combined result and record exceptions

- [ ] **Run the full matrix.** Use [ValidateProject.ps1](Tools/ValidateProject.ps1) with `-Level Full` on Windows and repeat the physics suite on Mac. Compare fixed and uneven frame schedules. Repeat representative cases with rendering enabled, in packaged Windows play and across Stadium, Alpine Dusk and Classic. Investigate intermittent failures with saved tick traces, including the wall-camera spike and mirrored roof exit.
- [ ] **Review the player experience.** Play the same kickoff, brake and slide, catch and flick, wall aerial, reset, save, bump and respawn with keyboard and gamepad. Record the input sequence and first unexpected event for each issue. Separate simulator disagreement from player feedback.
- [ ] **Close the audit.** Include a dimension and angle report for P02 with source, target, measured value, worst deviation and location for each surface, orientation and transition. Flag any residual world-scale multiplier or unverified angle. Publish a before/after table for each row in [PhysicsComparison.md](Planung/PhysicsComparison.md) with scenario, revision, result, tolerance and remaining uncertainty. Identify verified matches, intentional Paddle League differences and unresolved cases explicitly. Update README values and older checklist entries where the accepted behaviour changed. Keep failed or unmeasured cases open.

## Playtest feedback

**16 December 2026 · Native-scale physics ([PR #44](https://github.com/jonadevs/PaddleLeague/pull/44)).** Jona reported that the playtest was a full success and that all the physics changes felt awesome.

> **Historical measurements.** The 1.5× dimensions, speeds, offsets, pad radii, camera distances and test poses below describe earlier builds. For new work, use the [native-scale targets](#physics-implementation-plan) and recalculate dependent measurements. Previous checkmarks record the original tests only.

### 1. One world scale

The car, ball and court now use **S = 1.5**. All dimensions below are in centimetres.

| | Reference | × 1.5 (current) | Before |
|---|---|---|---|
| Car hitbox (L × W × H) | 120.5 × 86.7 × 38.7 | 181 × 130 × 58 | 252 × 148 × 98, plus a roof box |
| Ball radius | 91.25 | 137 | 121 |
| Field half length (to goal line) | 5120 | 7680 | 5445 |
| Field half width | 4096 | 6144 | 3630 |
| Ceiling | 2044 | 3066 | 2670 |
| Goal half width | 893 | 1339 | 1271 |
| Goal height | 643 | 964 | 750 |
| Goal depth (line to back) | 880 | 1320 | 823 |
| Corner cut (45° leg) | 1152 | 1728 | |
| Floor-to-wall curve height | 256 | 384 | |

- [x] Keep speeds, jump strength, boost and gravity unchanged.
- [x] Scale camera distance and height with the car. The default distance is now 4.39 m.
- [x] Set the ball mass to one sixth of the 640 kg car mass.
- [x] Retune the bot and the tests for the bigger field.

### 2. Car

- [x] **Single box hitbox, Octane-like.** The 181 × 130 × 58 cm box is in place. The box centre sits 21 cm in front of and 31 cm above the car's centre of mass (reference offset 13.9 / 0 / 20.8). At rest the centre of mass is about 26 cm above the floor. Only the box collides. The wheels use surface probes to hold the car at ride height.
- [x] **Physical flips using the reference values below.** Check the feel against the reference game in a playtest.
  - A flip starts with the same jump-off speed as now (500 × speed scale, with the reference game's forward, side and backward limits).
  - For 0.65 s it applies a constant spin of 260 rad/s² for roll and 224 rad/s² for pitch, through the car's inertia. Rotation is capped at 5.5 rad/s.
  - Falling speed is damped by 35% per 1/120 s step between 0.15 s and 0.65 s while falling, and always before 0.21 s.
  - Pitch air control stays locked until 0.95 s.
  - The fixed physics step applies torque instead of a scripted pulse.
- [x] **Flip cancel (speed flip, half flip).** While flipping, holding the stick against the flip's pitch direction scales only the pitch part of the spin by (1 − |stick|). The roll part always continues. A straight front or back flip stops completely. A diagonal flip keeps its barrel roll, so the speed flip and diagonal back-flip cancels work with pitch cancelled.
- [x] **Turn over from the roof.**
  - When the car lies on its roof (on a surface less than 45° from flat, rolled more than 160°), pressing jump or holding accelerate starts a turn-over.
  - The turn-over pushes the car 300 cm/s away from the surface. It spins the car round its length at 50 rad/s² towards the nearer side, for 0.4 s × (roll ÷ 180°).
  - Air control, jumps and flips are disabled during the turn-over.
  - On its side, accelerate also gently rolls the car back onto its wheels, as in the reference game.
- [x] **Friction when lying on the side or roof.** Sliding on any part other than the wheels slows the car to a stop. Target: a car at 1500 cm/s stops within about 2 s. Covered by `PaddleLeague.Practice.Chassis`.

### 3. Arena

- [x] **Bigger field.** Use the sizes in the table. Keep our own field shape and style.
- [x] **Ramps at the back of the goal.** The goal floor curves up into the back wall and the back wall curves into the goal roof. A car that drives in at speed rides up and around and comes back onto the field keeping its speed.
- [x] **Boost pads.**
  - Our own layout with the reference game's mix: 6 big pads (100 boost, back after 10 s) in the four corners and at both midfield sides, and 28 small pads (12 boost, back after 4 s) along the main lanes and in front of each goal.
  - Pickup radius: 312 cm for big pads and 216 cm for small pads.

### 4. Camera

- [x] **Ball cam locked on the ball.** Automatic tracking aims at the ball even during a fast lateral pass. Manual look, rear view, camera shake and camera switches can move the aim temporarily.

### 5. Settings

- [x] **Frame rate limit.** Options: 30, 60, 120, 144, 165, 200 (default), 240, 360, match monitor refresh, uncapped.
- [x] **VSync** on/off. Off by default.
- [x] **Lower limit in menus and in the background.** Cap the frame rate (60 FPS by default) in menus and when the window isn't focused.
- [x] **FPS display.** Show the current frame rate in the upper right. Off by default.
- [ ] **Resolution and render scale.** Add **Resolution** (the monitor's supported modes, native by default) and **Render scale** (the 3D scene drawn at a lower resolution and upscaled, with the HUD kept sharp at native resolution) under **Settings → Video**. Target on Jona's 4K screen: Low graphics holds 200 FPS, High at least 60 FPS. Today the game always renders at the desktop resolution, about 160 FPS at 4K. **Built (render scale 50 to 100% through TSR, resolution list, both saved); the 4K FPS targets still need measuring on Jona's PC in item 10.**

## Next playtest · 14 December 2026

**Plan only.** The next playtest starts in car cam. Catch the ball, carry it through an S-turn, pop it up, read its height above the pitch, then follow it up a wall without losing sight of the pitch. Repeat in ball cam and check that switching visual styles leaves the play unchanged.

### 6. Steer a roof dribble

**What happens today.** [ApplyBallControl](Source/PaddleLeague/Private/PaddleBall.cpp#L243-L290) pulls the ball toward the middle and damps sideways motion. On a straight, level carry, put the ball 30 cm right of the balance point and match its speed to the car. The current correction initially accelerates the ball **left** at 240 cm/s². This works against a rightward cut.

**What the reference tells us.** [Psyonix’s design talk, slides 24–27](https://media.gdcvault.com/gdc2016/Presentations/Davis_Corey_RocketLeagueThe.pdf#page=24) describes tuning car–ball hits for predictable control. [A community collision study](https://www.smish.dev/rocket_league/ball_simulation_3/) and [RocketSim’s ball contact model](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Ball/Ball.cpp#L237-L261) describe an extra push on contact. Its direction depends on the ball’s position relative to the car, with less weight on vertical and forward separation. Its strength depends on relative speed. An offset ball gets a sideways component. At zero relative speed this term vanishes. These sources do not establish a continuous sideways force on a resting ball.

- [x] **Make balancing an active skill.** At matched speeds, a perfectly centered ball can balance. A ball 30 cm to the right on a parked car must roll off quickly to the right without steering or throttle. Apply the same behavior toward the left, hood, rear and corners. A moving carry should require frequent steering and speed corrections.
- [x] **Remove automatic centering on both axes.** Replace the inward pull with a position-dependent outward push in the plane of the roof. Start at zero in the middle, allow only a tiny tolerance for numerical jitter and increase the push smoothly toward each edge. Cap it so a slip becomes a roll, not a launch. Relative speed alone cannot produce the requested stationary roll-off.
- [x] **Limit the push to supported carries.** Check actual roof contact at 120 Hz. The old 82 cm range extends beyond the 65 cm half-width. Stop the push on separation, including a jump or flick. Give both cars the same rule and avoid double pushes on contested balls. Preserve car handling, hitbox, pickup, bumper shots and free flight.
- [ ] **Playtest and measure.** Start 15, 30 and 50 cm off center on each axis, plus diagonal starts. Compare mirrored paths on a parked car and at matched driving speeds. As a first tuning trial, aim for a 30 cm sideways offset to reach the side edge in about half a second. Time full loss of contact separately. Check that a driver can still recover the ball and reverse direction through an S-turn. *The automated measurements are done; see [RoofDribbleMeasurements.md](Planung/RoofDribbleMeasurements.md). A 30 cm side start reaches the edge in 0.51 s and mirrored starts match. Still to do: your playtest of how it feels, and a 1 cm left/right difference on a parked car.*
- [x] **Update the [carry tests](Source/PaddleLeague/Private/PaddlePracticeTest.cpp#L960-L997).** Separate centered balance, uncorrected roll-off and an actively corrected catch. The old catch test expects the ball to stay on the roof for 1.10 s before the driver acts. Use corrective inputs for the sustained carry and retain the turn, pop-up and soft pickup checks.

### 7. Read ball height in both cameras

- [x] **Show the same cue in car cam and ball cam.** Keep the ground ring fixed in size to mark the footprint. Add two contrasting arcs just outside it. Let them spread as the ball rises, with the most detail in the first meter and a compressed scale for high aerials.
- [x] **Show only height above the pitch.** Measure vertically from the bottom of the ball to the playable surface below, ignoring cars and scenery. Put a fixed notch on the scale at normal carry height, about 86 cm on level ground with the [current car dimensions](Source/PaddleLeague/Private/PaddleCar.h#L40-L44). The notch stays fixed even if the car jumps, tilts or drives away.
- [ ] **Check readability.** Compare a grounded ball, a normal carry, a ball 20 cm higher, a bounce and a high lob. At a fixed ball height, jumping underneath or switching cameras must leave the reading unchanged. Keep both sides visible past the car, with enough contrast on grass and indoor flooring. If needed, compare short side ticks. Follow curved banks without clipping, hide the marker if no surface is found and keep it out of collision and camera traces. *Automated since 15 December 2026 in `PaddleLeague.Control.BallHeightCue`:*
  - the readings for a grounded ball, a carry, 20 cm higher and a high lob;
  - a car jumping underneath and switching cameras;
  - banks without clipping;
  - hiding with no surface below;
  - no collision or camera blocking;
  - a real bounce, where the reading follows the ball every frame and reaches zero;
  - both arcs fully in view past the car and ball in car cam and ball cam during a roof carry.

  *Still to judge by eye: contrast on grass and indoor flooring, and whether side ticks help.*

### 8. Keep the pitch visible through wall dribbles

**Cause.** [HideNearWalls](Source/PaddleLeague/Private/PaddleArena.cpp#L149-L159) removes an entire wall panel when the camera crosses a fixed threshold. The sudden loss of the boundary, plus the empty space outside it, makes a smooth camera move look like a cut.

**Footage review.** In Christo5’s [first wall approach at 0:28](https://www.youtube.com/watch?v=H48gjT4L_BU&t=28s) and [second at 0:37](https://www.youtube.com/watch?v=H48gjT4L_BU&t=37s), the car turns nearly vertical while the horizon stays roughly level. The ball remains near the middle, the car sits below it and the pitch stays visible through the mesh. Use those visual cues to judge our camera. The footage does not establish the underlying camera algorithm.

- [x] **Glide sideways in ball cam.** As the car starts to obscure the ball or the view flattens against the underside, ease just far enough to one side to see the wheels against the wall. Keep aiming at the ball. Hold the chosen side through the climb, then ease back when the view clears. Avoid flipping sides when the player reverses, jumping to a new angle on takeoff or rolling the horizon with the car. Leave ordinary car cam and rear view alone.
- [x] **Cable enclosure.** Both outdoor courts use the wall spacing across the playable ceiling. The supports meet at shared saddles above the stands. Bank lines and distance marks follow the playing boundary. `Camera.Enclosure` checks that each rail stays in its own fade patch on both sides of midfield and that all 33 collision shapes are unchanged.
- [x] **Fade locally.** Fade only the small patch of cables and supports blocking the camera’s view. Leave the far wall and overhead pattern visible. Restore opacity gradually as the camera moves clear. Check for shimmer at distance. Extend the apron, stands and scenery past the camera’s travel, including behind goals. In Classic, keep the indoor look with a second, recessed wall beyond the cables.
- [ ] **Review framing and visibility separately.** Replay the same approach on both walls, diagonal corners, goal backs and ceiling transitions. Reverse slowly across the old cut point and jump away at speed. Check that the ball stays centered, the car is in the lower half, wheel contact is readable and no panel pops out or exposes a void. Check that transition speed leaves automatic tracking unchanged.
  - **Intermittent test result · 15 December 2026.** At 120 FPS, one editor run of `PaddleLeague.Camera.WallView` measured a dribble camera offset speed of 5,397 cm/s (limit 2,500). The packaged run, two isolated editor repeats and a full editor rerun all measured 2,173 cm/s. Recheck if the jump recurs. Keep the existing threshold.
  - **Investigation · 15 December 2026.** In 18 more runs at 120 FPS, including four under CPU load, the dribble lasted 970 frames and the camera offset peaked at 2,173 cm/s. The failed run lasted 966 frames and the camera moved 170 cm sideways while the car and ball stayed at X = 600.
    - Varying test order, frame rate and CPU load did not reproduce the spike. The cause remains unknown.
    - A key press reaching the game window could switch camera modes without moving the car. There is no evidence that one occurred.
    - **Next if it recurs:** keep the log, note whether anyone used the PC, and compare the Dribble line (frames, eye travel, fastest step) with the passing values above.

### 9. Show supersonic speed while spinning

[The current trails](Source/PaddleLeague/Private/PaddleCar.cpp#L1029-L1038) are rigid shapes attached to the car. When the car spins, they rotate with its nose. [Epic’s camera guide](https://www.epicgames.com/help/c-37599050/c-32343914/rocket-league-a13334808) describes a slight pullback at supersonic speed. The following is our proposed treatment.

- [x] Draw twin trails from recent rear-wheel positions only while driving on a surface, including banks and walls. Let existing segments fade in place on takeoff. Stop recording in the air, clear history on reset and never connect a landing to the last point before a jump. Keep the boost exhaust independent. Check the bot’s trails too. Only the local player should have a camera or HUD response.
- [x] The two chevrons beside the boost meter and a 5° FOV bonus follow the [supersonic state](Source/PaddleLeague/Private/PaddleCar.cpp) through its grace period. The bonus eases in and out over 0.2 s. The separate speed-based camera stretch depends on stiffness and eases off on walls and near the ceiling.
- [x] Check small speed dips during the grace period, hard braking, a sideways slide, backwards travel, a full-speed jump with a 180° spin, landing and repeated threshold crossings. The cue must remain readable with zero boost and no trail should swing ahead of the car.

### 10. Choose a visual style

**Direction.** Study [how the grass looks at tire height](https://www.gamesradar.com/games/sports/rocket-league-is-the-first-game-shown-off-in-unreal-engine-6-and-its-as-shiny-as-youd-expect/) and [how light reflects off the cars](https://www.pushsquare.com/news/2026/05/is-this-our-first-glimpse-of-ps6-rocket-league-for-unreal-engine-6-surprise-teased). The official previews to review together are [A New Era](https://www.youtube.com/watch?v=1t9IMJrEe-8) and [Unreal Engine 6 — Tested By The Pros](https://www.youtube.com/watch?v=wni1ef73fOU). Explore this direction in the current UE5.9 project, with our own scenery, car and field markings. The cars stay blue and orange.

**Option C · Balanced first playable version (15 December 2026).** Prioritize Modern Rally, the ball and realistic Stadium. Start Alpine Dusk and the pitch-side menu with simpler versions, and keep the Classic venue with the new car and ball. Aim for two development days once work resumes. Keep the [full checklist and tests](Planung/VisualStyles.md#4-phased-plan) for later refinements.

**Progress · 15 December 2026.** Jona approved the hobby detail level in the 24 sample views. All 12 previous camera and swap checks passed on `c99b953`. The expanded venues, Video controls and pitch-side menu now compile and link on Apple silicon. The next step is a live run with `./Tools/ReviewOutdoor.command Playtest` and a motion review. The earlier test results cover the samples only. Keep Windows packaging, save migration across real launches and 4K frame times for the gaming PC.

**Gaming PC playtest · 15 December 2026** (merged main `79a1a4d`). Jona played in the editor. The pitch-side menu, Settings → Video and all three courts work well, and the ball reads well in motion. About 100 FPS at 4K, which is fine for testing; performance work is postponed. Jona has remarks on ball cam for a later session. A demolition and respawn has not been tried yet. The Windows Shipping package passed `Tools/SmokeTestPackage.ps1`, including Alpine Dusk and the FPS counter surviving a restart, and version 0.1.0 was pushed to itch.io (`vibecoding67/paddle-league:windows`, restricted page) with butler.

| Milestone | Changes | Result |
|---|---|---|
| 1. Baseline and import | 01–02 | Comparable images and frame times, repeatable Blender import |
| 2. Car and ball | 03–06 | Sporty Modern Rally and responsive ball in Classic |
| 3. Outdoor samples | 07–08 | One in-engine review of both samples before building full venues |
| 4. Complete venues | 09–14 | Shared enclosure, Stadium, Alpine Dusk, then Classic polish |
| 5. Settings and performance | 15–17 | Safe switching, saved choices and native 4K measurements |
| 6. Menu and release | 18–21b | Pitch-side start screen and standalone Windows build (packaging script done in 21a) |

- [x] Add resolution and render scale to Video ([PR #10](https://github.com/jonadevs/PaddleLeague/pull/10)).
- [x] Separate court visuals from collision, move Classic into the style framework and test swapping in a paused duel ([PR #11](https://github.com/jonadevs/PaddleLeague/pull/11)). Classic remains the only playable style for now.

| Style | What the player sees | Performance | Quality |
|---|---|---|---|
| **Stadium** | Medium Swiss Alpine stadium at golden hour with open corners, cut grass, snowy peaks, pines, a stylized crowd and floodlights. Warm sunlight on the paint, cool light under the stands. | Flat striped turf without individual blades, simple shadows and reflection captures. | Dense grass that bends under tires, detailed rubber and clear coat, soft contact shadows and richer reflections. |
| **Classic** | The current clean indoor court, broad colors, simple forms and bright trim. | Flat surfaces, simple lights and minimal particles. | Sharper material edges, subtle floor reflections and softer shadows while retaining the simple silhouettes. |
| **Alpine Dusk** | Hand-painted layers of blue and violet mountains, amber windows in the stands and cel-shaded cars with ink outlines. | Painted sky, simple shading bands and silhouette outlines. | Layered scenery with parallax, finer linework and illustrated light and dust effects. |

- [x] **Choose the car and ball.** Use [Modern Rally](Planung/Concepts/Modern-Rally-sport.png) across all three styles. Keep the [white composite ball](Planung/Concepts/Ball-blue-touch.png) and the contrast between its illuminated seams and the natural Alpine scenery.
- [x] **Choose the outdoor art directions.** Keep realistic Stadium and illustrated Alpine Dusk.
- [x] **Approve the [refined concepts](Planung/Concepts/README.md#approved-refinements).** Use the sportier body, twin boost exhausts, open cable ceiling and revised pitch-side menu. The in-engine review follows change 08.
- [x] **First playable car in Classic.** Modern Rally uses a checked-in Blender script, round independently mounted wheels, blue and orange paint, tinted windows and two boost outlets. The [fit report](Tools/FitChecks.md#modern-rally-and-orbit-in-classic) includes steering clearance.
- [x] **Shared car fit.** Modern Rally uses the native chassis scale across all three styles. The parked preview uses that same scale for the body, hubs and outlets. Grass and clippings follow the displayed wheel centres. `Fit.Current` checks body dimensions, steering clearance and exhaust alignment. `Menu.Flow` checks parked wheel positions and ground contact.
- [ ] **Shared car follow-up.** Review both team colours and the two exhaust tips under boost and while rolling in midair. Compare a tinted cabin against opaque windows at native 4K. Defer branding, a full interior and three-way customization.
- [x] **Ball in all styles.** Fit Orbit’s white composite panels and dark recessed seams to the 91.25 cm collision radius. The shell and ink share the same scale. Inlays show the last touching team, brighten on hard shots and reset to neutral at kickoff.
- [x] **Turf and stands.** Stadium blades sway, bend at each tire and under the ball, and scatter behind a sliding car. Both outdoor courts animate the crowd and mast-mounted flags at High environment detail.
- [x] **Outdoor atmosphere.** Clouds drift behind fixed peaks, soft haze follows each bank of floodlights, and a small flock crosses above alternating stands at High detail. Low keeps the sky still and hides haze and birds. Both outdoor styles retain fixed gameplay exposure.
- [x] **Stadium lighting.** Warmer sunlight and cool fill keep the car and ball readable under the stand roof. Matte turf and blade tips share soft contact shading beneath both cars and the ball. Checked matched sun and shade views at Flat, Sparse and Dense grass on Mac.
- [x] **Stadium lighting in motion.** On 16 December the [Windows 4K comparison](Planung/VisualStyles.md#stadium-lighting-comparison) passed for Flat, Sparse and Dense grass. In the scripted stand-shadow crossing the tyre contact and ball marker stayed visible. Dense showed more dark grass tips near the wheels. Median fullscreen frame times ranged from 9.81 to 10.33 ms.
- [x] **Review post-processing in motion.** The [native 4K wall and aerial review](Planung/VisualStyles.md#wall-and-aerial-review) covered all three courts on 16 December. Single-sided ceiling markings clear the ball during the roof turn. Outdoor cables read more clearly at distance, with some shimmer at shallow angles. The post-processing settings stayed unchanged.
- [x] **Outdoor art review.** Approved the screenshot comparison on 15 December. Check ball readability, cable shimmer, turf edges and car shadows in motion on the expanded courts.
- [x] **One playable court.** The three styles share the arena, pickups, timing and controls. Small pads use flat diamonds. Large pads have hexagonal sockets and raised crystals. A pickup extinguishes the charge and leaves the dark socket visible. `Style.Swap` checks position, visibility, collision and timers during paused switches. `Camera.Enclosure` checks that visuals ignore camera and probe channels.

#### Simple graphics settings

- [x] **Saved graphics choices (change 15).** The preset mapping, a remembered quality choice per style, the Grass and Environment detail overrides, Custom and Video → Restore defaults are saved and applied, and old saves migrate without loss. The original save model was tested with an older save and two real restarts (`Tools/TestGraphicsRestarts.ps1`).

- [x] **First launch and migration tests.** The default session uses Stadium Quality. A real pre-graphics save loads with no style selected and all styles set to Quality. Existing bindings, migrated camera values, video preferences and per-style choices survived save reloads and two process restarts. The interactive Shipping check is separate below.
- [x] Added two selectors under **Settings → Video**. **Visual style** switches between Stadium, Alpine Dusk and Classic in Free Play and 1v1 without changing the match. **Graphics quality** changes the level of detail. Remember the quality selection separately for each style. Preview changes on the parked car or paused scene. Support mouse, keyboard and controller, with a short description of the highlighted preset.
- [x] Offer three presets. **Performance** favors frame rate. **Balanced** keeps nearby detail and cuts distant scenery, shadow range and reflection cost first. **Quality** uses the richest lighting and materials. Keep car and ball sun shadows even on Performance.
- [ ] **Customize** has two controls. Verify their effect in motion. **Grass** offers Flat, Sparse or Dense in Stadium. **Environment detail** scales scenery and ambient activity from Low to High. Overrides show Custom. Preserve the base preset for lighting and effects. Selecting a preset resets overrides. Keep the marker, boundaries, pads and speed cues readable at every level.
- [x] Preserve the existing display mode, resolution, render scale, frame limits, VSync and FPS counter independently. Changing quality must never change the selected FPS cap. Retain old saves and bindings. Load visuals before swapping and keep the previous selection if loading fails. Preserve the paused match, score, clock, velocities and boost.
- [x] **Video → Restore defaults** keeps the selected style, restores its quality to Quality and leaves other styles’ presets intact. Reset to fullscreen, native resolution, 100% render scale, 200 FPS in play, 60 FPS in menus and background, VSync off and FPS display off.
- [x] **Compare Alpine Dusk and Stadium.** The [paired views and performance report](Planung/Graphics4K.md) compare identical poses and all three presets. Alpine Dusk Balanced met the 120 FPS frame budget at p95 across all three views.
- [ ] Try additional painted pitch, simple shading and outline variations on Alpine Performance.
- [x] **Native 4K frame times.** [Measurements](Planung/Graphics4K.md) cover the nine venue and preset pairs plus Stadium Quality with flat grass and low environment detail, at kickoff, in a grass close-up and on the wall. The default 200 FPS cap and 100% render scale stay unchanged.
- [ ] **Remaining preset checks.** Compare identical plays for contact, scoring and pickup results across all presets. Paused switches and restarts have automated coverage. Leave Lumen off. Test it last on Stadium Quality only and keep it only if the visual gain still allows at least 60 FPS in every view. [Epic’s performance guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine) gives lighting budgets to compare against.
- [ ] Recheck [DLSS and FSR compatibility](Planung/VisualStyles.md#36-optional-upscaling-investigation) before considering optional upscaling. Keep frame generation off.

### 11. Start pitch-side

**Implemented, awaiting live verification.** The menu uses the active car skin on a separate display actor. Play is paused through the camera blend. Test mouse, controller, audio, focus and Quit in a real window. The automated flow covers input and match state. The remaining boxes include visual and packaged checks.

- [ ] Show all four choices immediately as the camera settles into a low three-quarter view of the player’s car parked beside the pitch in the selected style. Frame the car on the right, with the goal and skyline behind it. Place the title and **Free Play**, **Play 1v1**, **Settings** and **Quit** on the left. Focus Free Play by default. Accept input from the first frame, without a title prompt or intro delay.
- [ ] Follow the [approved menu](Planung/Concepts/Stadium-menu-sport.png) with its angled two-tone title, line icons, blue focus bar and subtle transitions. Orbit the parked car with mouse drag or the right stick. Ease back after inactivity. Blend into Free Play or the duel view while preserving the full countdown and preventing held inputs from carrying over.
- [ ] Show the selection clearly for keyboard, gamepad and mouse. Free Play starts training. Play 1v1 starts the existing bot countdown. Settings returns to the same selection and previews any style change on the parked car. Quit closes the standalone game and ends only the play session in the editor.
- [ ] **Keep quick switching.** Enter in Free Play starts 1v1. Preserve the mode button and View / Create shortcut in the pause menu. Before leaving a live match for Free Play or the main menu, ask “Leave this match?” with **Stay** focused. Cancel or Back keeps the match paused with the score and clock intact. Confirm once to leave. Allow switching from Free Play or a finished match without confirmation.
- [ ] Keep the menu separate from training and duel states. No active match clock, pickups, car controls or gameplay HUD behind it. Use the existing menu frame cap (60 FPS by default). Add **Main Menu** to pause and match results. Keep Resume and Rematch quick to reach. Returning from Settings should restore focus to the button that opened it. A held confirm button must not also jump, start a match or select a second action.
- [ ] Play ambient stadium sound in the menu (crowd murmur, wind, floodlight hum), no music. Keep one bot level. Verify all styles load with the editor closed (change 21b).
- [x] **Windows packaging (change 21a).** `.\Tools\PackageWindows.ps1` packages a Shipping build into `Build\Windows\Shipping` ([README](README.md#package-a-windows-build)), and `.\Tools\SmokeTestPackage.ps1` plays a scripted session in it. Native fullscreen now uses physical pixels on scaled desktops.
- [x] **Packaged Windows regression.** The Development package passed 51 tests plus six rendered checks covering both modes, menu flow, video, ball cam and venue changes. Both packages passed staging checks. See [Windows results](Planung/Graphics4K.md#windows-checks).
- [ ] **Interactive Shipping check.** Verify focus and Back, re-enter both modes, load a migrated profile, restart with the saved style and choose Quit. Windows blocked the unattended desktop check.

**Regression checks.** Repeat the dribble, wall, camera and match checks at 60, 120, 200 and 240 FPS. Keep the fixed-rate physics backlog separate.

### Model recommendations

Use Claude Code for implementation. Start most tasks with **Claude Sonnet 5.5** at medium effort, and use **Claude Opus 5.5** at high effort for a specific physics, camera or rendering problem. Use **Claude Haiku 5.5** for bounded work such as summarizing build logs or updating the checklist. Select the model with `/model` and set effort with `/effort`, using the corresponding tier shown in your picker if versions differ. [Claude Code model and effort settings](https://code.claude.com/docs/en/model-config)

| Item | Model | Where to use it |
| --- | --- | --- |
| **6. Roof dribbling** | **Opus 5.5 · High** | Design and verify the fixed-step contact changes, including mirrored roll-off and an actively corrected carry. Use Sonnet for routine tuning once the tests reproduce the behavior. |
| **7. Ball height indicator** | **Sonnet 5.5 · Medium** | Add the ground arcs and fixed carry-height notch. Check both cameras on flat ground and banks. |
| **8. Wall camera and enclosure** | **Opus 5.5 · High**, then **Sonnet 5.5 · Medium** | Use Opus for the sideways glide, stable horizon and local fade when the camera crosses the wall. Use Sonnet for cable assets, materials and scene integration once that camera test passes. |
| **9. Supersonic effects** | **Sonnet 5.5 · Medium** | Record wheel trails in world space and drive the pullback and chevrons from the same existing supersonic state. |
| **10. Art styles and graphics settings** | **Opus 5.5 · High** for the design pass, **Sonnet 5.5 · Medium** for implementation | Use Opus to plan how the visual styles swap around one shared collision court. Use Sonnet for Unreal assets and materials, style loading and graphics presets. Judge art from rendered gameplay views and quality from measured frame times. |
| **11. Main menu** | **Sonnet 5.5 · Medium** | Build the pitch-side screen, preserve the shortcuts and verify menu focus, pause and leave-match confirmation with keyboard and controller. |

**Focused reviews.** Use **GPT-6.2 Sol · Medium** in Codex for a focused second opinion, or **GPT-6.3 Astra · High** if available for a difficult issue that survives review. [Codex model guide](https://learn.chatgpt.com/docs/models) · [Codex usage and pricing](https://learn.chatgpt.com/docs/pricing) · [Claude Code subscription limits](https://support.claude.com/en/articles/11145838-use-claude-code-with-your-pro-max-or-ultra-plan)

## After the list

- [x] **Directional light warning.** The [outdoor sun](Source/PaddleLeague/Private/PaddleOutdoorSample.cpp) has forward shading priority 1 and the fill stays at 0. Court swaps hide the outgoing lights before activating the next court. `PaddleLeague.Style.Swap` checks the owner, count and priority of registered directional lights during a paused duel.
- [x] **Camera preferences and save migration.** View & stick now offers Default, Balanced, Wide Angle, Legacy, Modern and Custom. The [camera notes](Planung/RLFeelResearch.md#camera-settings-december-2026) cover the measurements and remaining differences. The [controls guide](README.md) covers free look, swivel, hold and toggle, transitions, shake, respawn previews and restoring defaults. Existing saves convert the old camera scale and switch slider once. New profiles now start at 110° with a 270 cm boom. Before the custom defaults, full validation passed on 16 December 2026 with 52 tests at each of 60, 120, 200 and 240 FPS, save restarts and the asset probe. P11 still tracks comparison with reference footage.
- [ ] **Future car idea · [C · Electric](Planung/Concepts/C-electric.png).** Revisit this futuristic hatchback as an optional second body. Keep its continuous light strips, dark floating roof and turbine wheels. Item 10 stays focused on Modern Rally.
- [ ] **Refine roof dribbling.** The carry from item 6 works but isn't final. Revisit it once the list above is done, using the item 6 playtest notes. Known points: roof friction makes the effective dead zone about 2 cm instead of 0.5 cm. The ball's weight tips the car slightly nose down, so a centred ball at speed with no input lasts about 3 s. The tuning constants `RoofSpread`, `RoofPushLimit` and `RoofDeadZone` are in [PaddleBall.h](Source/PaddleLeague/Private/PaddleBall.h).
- [ ] **Roof tests in rendered runs.** With `-RenderOffscreen`, the `PaddleLeague.Practice.RoofDribble` tests sometimes fail depending on run order. The car or ball placed by the test seems to land on a different physics step. The normal `-NullRHI` runs pass every time. Fix this before relying on rendered runs for anything beyond screenshots.
  *Not reproduced on 15 December 2026.* All four roof tests passed in 16 rendered runs (`-RenderOffscreen -UseFixedTimeStep`):
  - the full suite at 60, 120 and 240 FPS;
  - all practice tests at 120 FPS: twice at 1280 × 720 (once with `-PaddleBallScreens`) and once at 2560 × 1440;
  - the roof group on its own at 60, 120 (twice) and 200 FPS at 1280 × 720, and at 120 (twice) and 240 FPS at 2560 × 1440;
  - SteeredCarry and UncorrectedRollOff on their own at 120 FPS;
  - BallPlay followed by the roof group with `-PaddleBallScreens`.

  The suspected cause was that the car and ball resets and launches (`FPendingMove`) are written on the game thread and read inside the physics step without going through the step input, so they could land on a different step when the threads run at different speeds. A temporary log of all 127 resets and launches in the roof tests showed each one take effect exactly one step after it was requested, with the same velocities, in a `-NullRHI` run and in rendered runs at both sizes. The race is possible in the code but didn't happen. The roof tests and physics code are unchanged since this note was written. **If it fails again:** record the exact command line and test order, and check whether a reset's teleport took more than the 8 waiting steps in `FPendingMove::Apply`. If it did, pass resets and launches through `FPaddleStepInput` with a sequence number, as the controls already are.
  - The only rendered failure in these runs was `PaddleLeague.Camera.WallView` "Dribble moves the camera smoothly", once, in the full suite at 120 FPS. This is the one-off camera divergence from item 8, now seen in a rendered run.
  - **Seen without rendering · 15 December 2026, afternoon.** One `-NullRHI` full-suite run at 60 FPS on the merged `main` (`7219193`) failed `UncorrectedRollOff` "right 15 cm at 1400 cm/s: mirrored starts give mirrored paths". An identical rerun of the same build passed. In that run the right and left starts still differed by one 60 FPS frame in contact loss (0.017 s, limit 0.02 s) and by 3.7 cm at the exit (limit 4 cm), against 0.000 s at 120 FPS. So results can vary between identical runs even with a fixed step, and at 60 FPS the mirror check sits close to its limit because the test samples once per frame. **Next:** compare the mirrored runs on physics-step data instead of per-frame samples, then look for the run-to-run variation.

## Open from fixed-rate physics

- [ ] **Natural wall-aerial test.** The wall-aerial test places the ball at a fixed spot when the car jumps, so it passes the same way every time. Now that physics no longer depends on frame rate, try the original version without the placed ball. Keep it if it passes at every frame rate.
  *Tried on 15 December 2026; it doesn't pass yet, so the placed ball stays.* Without it, only the 1175 cm/s approach connects. At 1225 and 1350 cm/s the car meets the ball on the curved bank 0.1–0.2 s before it reaches the scripted jump height, and the jump never catches the ball again. Jumping on the first wall touch instead also fails. Results still split by frame rate: at 1175 cm/s the aerial touch comes 0.36 s after the jump at 60 and 120 FPS but 0.07 s after at 200 and 240 FPS. The physics steps (120 per second) are identical, but the test's scripted driver reads the car's smoothed on-screen position and presses buttons once per frame, so its jump lands on a different physics step. **Before trying again:** let the scripted driver read the physics state and press its buttons inside the physics step, and time the jump from the ball, not from a fixed height. The bot driver already works this way (`APaddleCar::DriveBot`, and `SetBotDriver(true)` drives the player's car for the mint side), so a scripted driver can follow the same pattern.
- [x] **Matches that repeat exactly.** Goals, kickoffs and respawns are still decided outside the physics step. On a busy PC, two five-minute matches can therefore end differently. Move those rules into the step. Only needed for replays or online play.
  *Done on 15 December 2026* (branch `physics/repeatable-matches`). All match rules now run inside the physics step (`StepDuel` in [PaddleGameMode.cpp](Source/PaddleLeague/Private/PaddleGameMode.cpp)) and count whole steps:
  - the clock and the countdown and goal timers;
  - goals, judged from the ball's physics position, not its smoothed on-screen position;
  - the floor touch that ends regulation;
  - demolitions and respawns;
  - kickoff placement.

  Demolished cars wait far below the court instead of switching collision off. Respawned cars and the kickoff ball stay hidden until their on-screen position has caught up. Chaos now solves contacts in a fixed order (`SetIsDeterministic`).
  - **Test:** `PaddleLeague.Duel.RepeatableMatch`. Two bots play a 45 s match twice, first with even frames, then after a training warm-up with frame lengths from 1/333 s to 1/16 s. Every body's position, rotation and velocities must match on all 9000 steps, along with every goal and kickoff. It passes, and so does the full suite (36 tests) at 60, 120, 200 and 240 FPS on the Mac.
  - **MatchFlow changes:** the test now expects the car on the first kickoff lane, because the step places it there rather than the Enter key. It also checks the paused clock from the second paused frame: at 240 FPS a step the last frame had already queued can still land after F1.
  - **Playtest:** goals, kickoffs and the final whistle can now come up to one step (8 ms) later than before. After a goal, both cars and the ball reappear on their kickoff spots one or two frames late, and the camera holds its old view until then. Check that this feels right. The test match had no demolition, so also watch a demolition and respawn in a real match. *15 December: the delay feels good to Jona; demolition still to watch.*
- [ ] **Lower on-screen delay (optional).** The screen trails the simulation by about 17 ms. If steering ever feels sluggish, try `p.AsyncInterpolationMultiplier 1`. It halves the delay but may look less smooth.

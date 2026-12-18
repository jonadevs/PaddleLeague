# Paddle League backlog

[Open work](#open-work) · [Tests still needed](#tests-still-needed) · [Future ideas](#future-ideas)

Reviewed for the 0.16.2 playtest with [SHIFT-01 multiplayer](README.md#shift-01) and [Team Awareness](README.md#team-awareness). The checks below cover remaining playtests and measurements. Future ideas are proposals.

## Open work

### Playtest 18 December · P1 · Settings and controls

- [ ] **Bindings follow the active device, with Main and Backup columns.** Today the binding panel stays on whichever of **Keyboard**, **Alternate key**, **Controller** and **Alt button** was last picked. Only Space or an undocumented right-stick click cycles them. Show one table per device instead: each action row has a **Main** and a **Backup** slot side by side. The table switches to Keyboard or Controller from the last real input (`bMenuGamepad` in `PaddlePlayerController.cpp`). Don't switch during capture or on stick noise under the dead zone. Keep a visible device chip that the mouse can still click. Use the existing slots in `Bindings` and `KeyboardBindings`, so saves stay compatible. Move left and right between the columns, with shown prompts for change, clear and restore. Drop the four device buttons in `SPaddleControlsMenu.cpp`. Update the Share and Swap conflict prompts, the README [Settings](README.md#settings) text and the menu tests in `PaddlePracticeTest.cpp`.
- [ ] **Six clearly named Settings tabs.** "Aerial & camera" holds air controls and the camera buttons, while camera settings sit under "View & stick". Rearrange the rows into the following tabs:
  - **Controls:** all 15 bindings in one table, using the item above.
  - **Camera:** Preset to Center dot, plus both ball camera modes.
  - **Controller:** steering and aerial sensitivity, stick response, dead zone and the live stick test.
  - **Video:** display mode to Grass, without the HUD rows.
  - **Interface:** boost meter, ball cam indicator, flip and reset notices, teammate rows and kickoff assignment.
  - **Audio.**

  Use smaller rows so every tab except Video fits without scrolling at 1080p. Video should need at most one short scroll. Keep the details panel on the right. Reorder `EPreferenceRow` and `PreferenceLabel`, update `SectionCount`, shoulder-button cycling, pointer tests and restore-defaults scope per tab. Each tab should restore only its own rows. Check 16:9, 16:10, ultrawide and the in-match overlay.

### Playtest 18 December · P1 · Driving and camera feel

- [ ] **Changing turn direction feels slow compared with RL.** The wheel model already applies RocketSim's steer-angle curve instantly (`UpdateWheels` in `PaddleCar.cpp`). Look for the lag elsewhere:
  - **Measure.** Add a reference test that reverses from full left to full right at 500, 1000, 1500 and 2300 cm/s, with and without powerslide. Record the time until the yaw rate crosses zero and reaches 90% of its new value. Compare against pinned RocketSim with the same inputs and ticks.
  - **Check the input path.** Look at keyboard axis smoothing, the frame-to-physics sampling delay and the Per axis response at full deflection. Our default stick dead zone is 40%, while the retail profile default is 0.20.
  - **Check the inputs to the solve.** Look at chassis inertia, angular damping and the lateral friction impulse.
  - **Check car cam.** It trails a turn with a 96 ms time constant at stiffness 0.40, against 38 ms in the [retail figures](Planung/RLFeelResearch.md#retail-ball-cam-reference-18-december-2026). A slower view can make a quick reversal look slow even when the car turns fast.

  Fix the first real difference and record the numbers in [the physics comparison](Planung/PhysicsComparison.md). Its "yaw-rate target" rows describe the older steering model, so update them too.
- [ ] **Camera jumps on wall dashes and wave dashes.** Several camera states switch on `bOnGround`, which flickers during short hops. Each switch blends toward a new target:
  - the wall-view blend `State.Bank`;
  - the ground versus air orbit rules;
  - the wall factor in `BoomDistance`;
  - surface-up filtering (`CameraUp`, `CameraNose`);
  - `GlideSurface` in ball cam.

  Script a wall dash and a wave dash on floor, wall and bank in `PaddleCameraMotionTest.cpp` and record per-frame camera position and rotation jerk in both cameras. Then replace the switches with one ground and air blend, as retail does. It rises at 2/s on the ground, falls at 4/s in the air and treats an active jump as airborne. A short hop then moves the view only slightly. Physics stays unchanged. Keep real takeoffs and wall exits responsive, and recheck `Camera.WallView`.
- [ ] **Rebuild ball cam on the retail rule.** This replaces the older aim, which kept the ball exactly at screen centre. The [retail ball cam reference](Planung/RLFeelResearch.md#retail-ball-cam-reference-18-december-2026) gives the rule and its sources. In `CalcCamera` in `PaddleCar.cpp`:
  - **Focus.** Use a focus `Height` above the car with no lag. It rises by |pitch to ball| × 0.005 uu per rotator unit.
  - **Yaw** points straight at the ball. There is no horizontal dead zone.
  - **Pitch** holds the Angle setting below the dead zone and follows part of the ball's pitch above it. The disassembled rule ramps from 22° to 44° up to an 80% share. The camera then sits at `Focus − Direction × Distance` and looks along that rotation, not at the ball.
  - **Smoothing.** Ease the whole rotation at 8.59/s, framerate-independent.

  Replace `BallCameraHeading`'s 360°/s limit, the swing easing, `BallCamTilt` and, if possible, `GlideBallCamera`. Keep floor clearance, the distance stretch and switch blending. Do not re-enable the triangle solve or the floor slide. Keep the five constants together.
  - **Calibrate.** Retail telemetry tilts much less above 30° than the disassembled rule predicts. Test both ways of measuring the ball's pitch, from the focus and from the camera, against the telemetry table in the reference. Keep the one that matches. Then compare with RL clips of low bounces, lobs and overhead passes from Jona.
  - **Tests.** Small bounces must leave the pitch unchanged. A ball moving sideways must lag about 0.12 s and then re-centre. Update `Control.BallCamAndPickup`, `Camera.WallView` and the README camera text.

### Playtest 18 December · P2 · Free Play, SHIFT-01, online and HUD

- [ ] **Unlimited boost in Free Play.** Make it on by default, with a saved toggle in the Free Play pause menu. Pass it through `ConfigureMatch`'s infinite-boost flag, which LAN lobbies already use. Show the meter as full or unlimited. Tutorial, training challenges and duels keep their own boost rules, and so do resets, respawn previews and SHIFT-01 transforms.
- [ ] **SHIFT-01: run and skate on separate buttons.** Today holding Boost sprints and deploys the calf wheels after 0.5 s.
  - **Controller.** Run on the Accelerate binding (R2 / RT) and skate on Boost (R1 / RB).
  - **Keyboard.** Skate on Boost (Left Shift). Run on Powerslide (Left Ctrl by default), because W both accelerates and walks forward.
  - **Rules.** Both follow remapped bindings. Skating starts on the press without the 0.5 s wait, but still needs about 8 m/s to grip steep walls.
  - **Code.** Add a run flag next to `bBoost` in the step controls (`PaddleShift.cpp`, `StepWalker`). Bump the network protocol, since peers must agree.
  - **Update.** Change on-screen hints, the tutorial, the README [SHIFT-01](README.md#shift-01) controls and `Practice.Shift01`.
- [ ] **Hear other players' engines, boost, jumps and flips.** Online, the other players' driving, boost and flips are silent. Bots are silent too, except for ball hits and demolitions. The mixer has one set of car inputs, for the local car only (`FPaddleSoundInputs` in `PaddleAudio.h`). Give up to three other cars a quiet voice each:
  - engine and boost, driven by speed, throttle and boost from the replicated frame;
  - one-shots for jump, dodge and landing, triggered from replicated events;
  - the same `PaddleSound::Fade` and `Pan`.

  Check the guest receives the throttle, boost and jump states it needs. Cover bots and online cars, keep the local car on top in the mix, and measure the audio thread cost with three extra cars. Extend the headphone check under [Camera and sound](#camera-and-sound) to opponents' engines.
- [ ] **Nametags stay fixed above each car.** `PlaceNameplate` in `SPaddlePlayOverlay.cpp` moves each tag to dodge the ball, the scoreboard and other tags, which makes it jump. Anchor each tag a fixed height above its car instead and clamp it only at screen edges. When the ball is closer to the camera than the car and overlaps the tag, fade the tag so it reads as behind the ball. Fade a tag under the scoreboard rather than moving it. Then rewrite the nametag check under [Multiplayer](#multiplayer) for the new rule.
- [ ] **Show how far the ball is over the goal line.** Tint the part of the ball beyond the goal plane in the goal's team colour while it is inside the goal mouth. The whole ball is tinted when the goal counts, matching the scoring rule in `PaddleGameMode.cpp`. Use a procedural spherical-cap overlay mesh or a material mask. Follow each map's own scoring line for Standard, Raised Goals and Split Goals. Keep the tint visible in replays, on every ball skin and on both peers, and check the cost at 4K Performance.

### Friends playtest · P1 · Controls and visibility

The [controller playtests](#controls-and-windows-release) cover alternate and shared bindings, court navigation and stick tuning. See [multiplayer](#multiplayer) for post-goal driving, nametags and SHIFT-01, and [camera checks](#camera-and-sound) for ledges, roof landings and goal floors.

- [ ] Observe a new player switching ball cam without coaching. Identify whether the confusion comes from the active mode, controls or framing during overhead passes and sudden turns. Use the result to guide changes to the tutorial, indicator or tracking.

### Friends playtest · P2 · Audio

- [ ] Investigate missing Windows audio if the [headphone check](#camera-and-sound) reproduces it. Reconnecting restored audio during the playtest. A forced move to the default output already recovers: `PaddleLeague.Audio.DeviceSwap` passes and the engine follows device changes on its own. A repro needs the `LogAudioMixer` lines from `Saved\Logs` around the moment sound stops, so it is clear whether the device change was missed or the mixer fell back to silent output.

### Gameplay and presentation

- [ ] Refine roof carries using the native-scale playtest below. Tune only the cases where the driver cannot recover a drifting ball or release it cleanly.

<a name="10-choose-a-visual-style"></a>

### Arena graphics

- [ ] Try painted turf, simpler shading and alternate ink outlines on Alpine Dusk’s Performance preset.
- [ ] Refine Classic’s shadows and floor reflections. Preserve the contact shadows under the ball and cars.

### Test tools

- [ ] Fix `PaddleLeague.Practice.Shift01` at fixed 240 FPS. It times out on its own and in the practice suite, and did so before 18 December too (checked on `c893e52`). It passes at 60 FPS.

## Tests still needed

### Multiplayer

- [ ] Playtest [team awareness](README.md#team-awareness) with four PCs over Epic. Swap sides and reconnect, compare teammate boost and respawn timing, and check off-screen arrows in rear view and ball cam. Try mirrored kickoffs and idle-driver coverage with bots. Verify each Video toggle on a packaged build and send a pass request with Xbox and PlayStation controllers, including a remapped B or Circle.
- [ ] Score as host and guest with replays on and off. Both drivers should be able to steer, jump and boost during the celebration. Check the clock and score stay fixed, replay and countdown lock controls, and both drivers regain control at kickoff. Investigate any lock that persists into live play.
- [ ] Check nametags when the ball passes in front of one or more cars in 1v1, 1v2 and 2v2, including bot teammates. Try overhead passes and screen edges with the scoreboard and goal banner visible. Keep names legible without covering the ball.
- [ ] Play [SHIFT-01](README.md#shift-01) in a private 0.16.2 match on two PCs, swapping host and guest. Have both players skate along the wall, contest a ball and jump away. Check wheel motion on the other PC, ball cam, slide on release, landing, folding and demolition recovery. Save network diagnostics if the robot snaps or loses grip.
- [ ] Check the online SHIFT-01 display as host and guest. Try both forms, keyboard and controller hints, ball cam and car cam, with network diagnostics on and off. Keep the centre clear at 16:9 and ultrawide.
- [ ] Compare demolition effects on two PCs and in an offline duel. Check that both drivers see one burst at the impact point per demolished car, including simultaneous demolitions. Check audio, the three-second respawn and no extra burst on a normal bump, reconnect or respawn.
- [ ] Play a [private match series](README.md#private-match-series) on four PCs over Epic in the Windows build. Take best of 5 to a deciding game, tie an arena vote, change cars across the countdown and reconnect during a break. Compare series totals, fastest goals, shared MVP and Career on each PC. Try an early Next game, New series and a shuffled single-match rematch.
- [ ] Playtest [flexible teams](README.md#flexible-teams) in the Windows build. Run Offline Teams, then play two friends against bots, three friends plus a bot and human 1v2 over the Epic relay. Check kickoffs and defensive rotation at all four levels, change sides, reconnect, vote to skip and rematch, then compare Career views after restarting.
- [ ] Playtest [instant goal replays](README.md#instant-goal-replays) on four PCs over the Epic relay. Check the camera on high shots, fast flips and Reshuffle, compare scorer and assist details, and try partial and unanimous skips. Verify the next kickoff and overtime results agree on all PCs.

- [ ] Check [Career](README.md#career) in a packaged build on four PCs over the Epic relay. Swap teams, reconnect and finish a rematch. Restart on each PC and compare local scores, MVPs and fastest goals against the results. Switch profiles and check that another player's results and the lobby name stay unchanged.
- [ ] In a packaged [match lobby](README.md#match-lobby), use physical PlayStation and Xbox controllers and a mouse to browse all eleven host settings. Check the arena and map previews, scroll to the last arena, cancel over Reshuffle and verify focus returns. Have a ready guest confirm that only a changed selection clears their vote.

- [ ] Try [Quick Chat](README.md#quick-chat) with four PCs over the Epic relay. Swap teams and confirm both sides receive only their own team calls. Check individual mutes and mute all, cooldown feedback, and sending GG from results. Try real Xbox and PlayStation D-pads with default and remapped driving controls.

- [ ] Repeat the [two-PC internet playtest](README.md#two-pc-playtest) with each PC hosting in turn. Try rapid neutral, forward and diagonal double taps with and without boost. Watch for an extra impulse, cancelled flip or camera snap. Save the guest’s [network CSV](README.md#playtest-diagnostics) and match time if it recurs.
- [ ] Run a [four-PC 2v2 match](README.md#four-pc-playtest) over the live Epic relay. Check identities, team changes, nameplates, host and guest pings, simultaneous kickoffs, guest collisions, demolitions, goals and rematch votes.
- [ ] Compare [match statistics](README.md#match-statistics) on all four PCs after a pass, a deflected shot, a save and an own goal. Check scorer, assist, speed and MVP. Verify that reconnecting and changing cars at full time keep totals, and that a rematch clears them.
- [ ] In a [private lobby](README.md#match-lobby), cancel a guest removal and then confirm one. Check that the seat opens, ready votes clear and the removed guest stays out until they manually rejoin. Try a mismatched build and check the version message.
- [ ] On separate PCs over LAN and online, compare rebounds, scores and clocks. Open local settings during play, disconnect a guest, then rejoin before the reservation expires. Verify the match resumes with the same score, time, seats and local preferences. Check host departure too.

<a name="11-start-pitch-side"></a>

### Controls and Windows release

- [ ] Bind alternate Jump for keyboard and controller in [Settings](README.md#settings). In Free Play try both release orders, jump height and rapid double taps. Holding both controller buttons should preserve the flip. Check clearing either binding, sharing, swapping, saving and reloading.
- [ ] In [View & stick](README.md#settings), try the live stick test on Xbox and PlayStation pads. Compare Per axis at 1.00 with an older save, then change steering and aerial sensitivity independently through 3.00. Check switching on takeoff and landing, wall steering, roll, neutral jumps and flips in Free Play and as a guest. Recheck saved dead zones, camera swivel and reset to defaults.
- [ ] Compare full and partial diagonals and cardinal directions in Circular and Square with the player's Steam Input square profile. Disable external shaping for the native test. Check a remapped stick, drift and returning to menu navigation after testing.
- [ ] In [Settings](README.md#settings), share Air roll with Reverse on L2 / LT, then with Powerslide on L1 / LB. Verify partial reverse, full trigger, takeoff and landing while held, release and clearing one action. Check Share, Swap and Cancel by pad, keyboard and mouse, then restart and restore defaults.
- [ ] Playtest [Change court](README.md#court-selection) with physical PlayStation and Xbox controllers and a mouse. On Reshuffle use Down, then try Triangle / Y. Adjust all three sliders, check focus at 100% randomness, lower it again and repeat as lobby host. Check all thumbnails in a packaged build, cancellation after tuning Reshuffle, scenery swaps mid-dribble, kickoff after switching maps and the saved map and scenery after restart.
- [ ] Follow the [hardware checks](Planung/PlaytestPolish.md) with physical DualShock 4, DualSense and Xbox controllers over USB and Bluetooth. Test hot-plugging, held inputs on disconnect, triggers, prompts and duplicate input with controller mapping software.
- [ ] Remap primary and alternate keyboard keys and controller bindings. Check conflicts, cancellation, Free Play shortcuts, old saves, restart and restored defaults in solo play and both network roles.
- [ ] Playtest [Touring](Planung/Concepts/README.md#pitch-side-menu) with a controller. From the lobby and match results, open Change Car, switch between Vehicle and Boost, and confirm the preview with Done or Back. Check the focus on return, the host’s end-match warning and the readability of both flip cues above each boost meter.
- [ ] Run the [Shipping build](README.md#package-a-windows-build) with the editor closed. Check first launch and a migrated profile, Garage and menu focus, orbit, Esc/Back, leave confirmation, re-entry into both modes, fullscreen Alt+Tab, saved display and arena choices after restart, and Quit.

### Driving and ball control

- [ ] Play a duel against Amateur and All-Star bots and leave the ball against side walls, beside posts and in corners. Check the bot reaches it without circling or backing away more than once, and note any spot where it still hesitates.
- [ ] Play full [offline duels](README.md#offline-1v1) at all four difficulties. Compare scoring and saves on Standard and Raised Goals, check rebounds near the Split Goals divider and watch for missed turns in Reshuffle. Try the selector with a mouse and physical controller, rematch and restart with a migrated profile.
- [ ] Play all eight [training challenges](README.md#training-challenges) on keyboard and a physical controller. Check that the previews explain the timing, especially for Flick, Double touch and Flip reset. Compare medal targets with actual player results, retry with remapped controls and confirm personal bests survive a game restart.
- [ ] Watch a new player try the [tutorial](README.md#tutorial) without coaching on keyboard and a physical controller. Check remapped prompts, hold and toggle ball camera, retry after a missed flip, both goals and leaving early. Try Bike and SHIFT-01, then confirm the previous map and Free Play shortcuts return.

- [ ] Compare mirrored roof starts at rest and at speed, including 1 cm offsets and diagonals. Try a catch, S-turn, hood pickup and flick. Record drift and separation times at native scale. Treat the [older measurements](Planung/RoofDribbleMeasurements.md) as historical.
- [ ] Play a wall aerial from the ground through landing, then try air dribbles, double touches and flip resets with keyboard and gamepad.
- [ ] Cross each Standard goal taper in both directions, diagonally, in reverse and while sliding. Roll the ball across the join. Shoot just inside and outside every Raised Goals corner at both ends and check for one score per valid shot.
- [ ] In [Split Goals](README.md#split-goals), score through both openings at each end and rebound off the divider. Check that each valid crossing counts once on both peers and that Free Play’s Defend shot picks the nearer opening.
- [ ] Play [Reshuffle](README.md#reshuffle) at 100% randomness over a dozen goals. Check that parks feel medium-dense with no near-empty layouts, that six-obstacle parks use larger pieces and that dense or large parks still appear now and then. Step randomness from 0% to 100% and confirm the park changes gradually.
- [ ] Extend `PaddleLeague.Reshuffle.Layouts` to randomness levels between 10% and 90%, and to clear routes into both goals and real collision. It already covers 512 seeds at 0%, 50% and 100% for counts, random sizes, symmetry, spacing, pads, kickoff routes and respawns.
- [ ] In [Reshuffle](README.md#reshuffle), compare obstacle placement and collision across peers after a goal and a reconnect. Check that the park changes at kickoff and the host’s slider settings persist.
- [ ] Follow the [bike playtest](Planung/BikePlaytest.md). Compare automatic and manual lean, stock and +10% acceleration, shoulder contact, saves, side landings, wall transitions and respawns.

<a name="8-keep-the-pitch-visible-through-wall-dribbles"></a>

### Camera and sound

- [ ] On headphones, play a bot duel in car cam and ball cam. Check that opponent hits, ball bounces and demolitions come from the side they happen on, that far hits stay audible, and that nothing pans so hard it sounds like one ear has dropped out.
- [ ] Playtest the [match presentation](README.md#cinematic-match-presentation) on Soundcheck and Totality. Check the flyover, both teams’ custom cars and names, overtime visibility and crowd volume, and the winner and shared MVP shot. Skip with keyboard and controller. On separate PCs, have one player skip and confirm everyone starts together. Try a rematch and a series break.
- [ ] Rock back and forth over the top edge of a Reshuffle obstacle in car cam. Check for sudden sideways swings or jolts as the camera rises. Land on the roof, slide sideways at low and high speed and recover. Check wall and ceiling exits.
- [ ] In both cameras, drive into and behind both ends on Standard, Raised Goals, Split Goals and Reshuffle. Check that only the obstructing sections of each post, crossbar and panel fade and restore. Look for seams in the trim and lamps. Confirm ground-level floors and lines stay visible and check raised floors from below.
- [ ] Start with headphones connected, change the Windows default output, disconnect and reconnect during play. Check the game in Volume Mixer and whether sound returns without restarting.

- [ ] Try SHIFT-01 in Free Play on keyboard and gamepad. Skate through a bank, steer along both walls, jump toward the ball and check the slide on release. Compare free orbit and ball cam near corners and goals. Listen for comfortable footstep volume, a smooth transition to rolling and clear takeoff and landing cues.
- [ ] Playtest [SHIFT-01](README.md#shift-01) ball cam with keyboard and controller in Free Play and as a guest. Track a low ball at the bank and a close overhead pass. Check visibility past the shoulders, forward movement and the return to free orbit when switching forms. At the bank, check whether losing sight of the robot during an overhead pass makes it hard to steer.
- [ ] Check height-marker contrast on grass and indoor floors in both cameras during carries, bounces and lobs. Decide whether side ticks help.
- [ ] Recheck `Camera.WallView` at 120 FPS and mirrored roof exits in rendered and headless runs. If either diverges, capture test order, reset ticks, camera travel and the first differing physics step.
- [ ] In Free Play, try powerslides, aerial recoveries, reverse flight and close overhead passes. Check for an early camera turn, a jump when switching views or a wrong heading after rear view. Compare with the [camera measurements](Planung/RLFeelResearch.md#camera-motion-checks-18-december-2026).
- [ ] Review the Sport badge, Focus icon and Off settings during play. Check that the badge reflects remapped controls and Hold or Toggle mode, and that the indicator disappears in car cam.
- [ ] Compare 86°, 90° and 110° views against matched footage. Measure wall framing, wheel visibility, swivel, shake and switching. Separate input, simulation and display delay before trying `p.AsyncInterpolationMultiplier 1`.
- [ ] Listen for missing or doubled impacts, overlapping bounces, engine ducking, boost transitions and slider clicks. Check relative opponent volume and confirm that muting the host leaves guest audio unchanged.

### Graphics and performance

- [ ] Play Classic after the [lighting change](Planung/ClassicBaseline/PerformanceReport.md#lighting-changes-on-18-december-2026) at 4K. Check that the ball's shadow still shows its height in the air and against the walls, the end walls behind the goals are not too dark, an inverted car stays visible, and no bright stripe crosses metallic paint at midfield. Confirm the gain with `CaptureStyle.ps1 -Mode Fullscreen`.
- [ ] Play Modern Rally against a Modern Rally bot in Classic at 4K. Watch the opponent drive away to the far goal and back, and check for visible pops in the body, tyres or outlets as each level of detail switches.
- [ ] Check the Kiln fireboxes, the sill at the base of the Blue Hour dome, and the pendant lamps and speakers in Soundcheck and Night Mail from floor, wall and elevated views on each graphics preset. Confirm the lamps no longer flicker in motion and the logs and goal flames stay inside the firebox. [Detail captures](README.md#court-selection) passed at the default preset.
- [ ] After a Free Play goal, keep driving in both cameras for one second. Try skipping with R, View / Create or a ball shortcut. Preview and cancel a change of court while paused. Verify one score and one Reshuffle layout change per goal with no second reset. Check drills and duels still use their own timing.
- [ ] Compare stalls with neutral second jumps, flips and cancels in both cameras on both peers. Look for one clear burst per stall without hiding the ball.

- [ ] Playtest the [jump and flip effects](Tools/Art/README.md#jump-and-flip-effects) on both teams. Check wall and ceiling takeoffs, neutral second jumps, flip cancels and hard landings. Verify both players see a single underbody flash for each earned ball reset and none for ordinary touches. Watch the ball through diagonal flips with boost in chase and ball camera.

- [ ] Score at both ends in [all 13 venues](PlayVenues.cmd) in Free Play and a duel. Try a high corner and both Split Goals pockets. Check the net ripple, glass pulse and sound from both cameras. Use the [venue guide](README.md#goal-celebrations) to check each animation. Compare the Classic cords, the Alpine skyline and the visibility of the ball against bright effects on each preset. Check a host and guest with different venue settings and verify the effects settle before kickoff.
- [ ] On Breakwater, check the seated groups along both stone terraces and the inland wall from the side. Look for floating hips or legs inside the stones. Compare the direction and stripe order of all four red and white windsocks while they move.
- [ ] Play [all 13 venues](PlayVenues.cmd) in both cameras. Check the Motorsport lights, net depth and post edges on Standard, Raised and Split Goals. Track high rebounds, then ride the walls and ceiling at shallow angles. Look for shimmer, disappearing seams and patches that fail to fade or restore across quality presets.
- [ ] Replay identical contacts, pickups and goals across all 13 arenas and three presets. Compare outcomes and check that grass and environment overrides keep markers, pads, boundaries and speed cues readable in motion.
- [ ] Compare the five [Garage boost effects](Tools/Art/README.md#garage-boost-effects) with Stock on both teams and across vehicle bodies. Check outlet alignment, the gap behind the bumper and plume separation through taps, sustained boost, rolls, landings and resets.
- [ ] On two PCs, save different car and boost pairings with Done and Back. Restart and join a match. Verify both players see the same car bodies and each sees their own boost choice on every car.
- [ ] Compare tinted and opaque cabins at native 4K in chase view, a duel and the parked preview.
- [ ] Repeat the [native 4K benchmark](Planung/Graphics4K.md) for Classic, Alpine Dusk and Stadium at kickoff, close to the grass and on the wall. Compare Standard and Raised Goals against the previous build. Report median and p95 frame times against 200 FPS on Performance and 60 FPS on Quality, including Classic’s slower views.
- [ ] Test Lumen on Stadium Quality only. Keep it off unless the visual improvement is clear and every native 4K view sustains 60 FPS.

### Physics reference checks

Use the [physics comparison](Planung/PhysicsComparison.md) for the baseline. Use Standard for comparisons with RocketSim. Check the other maps against their own rules. For short paired runs, start with one tick for isolated events, 2% for nonzero speeds and distances, and 2° for directions. Document absolute tolerances near zero. Repeated local runs should agree on discrete outcomes.

- [ ] **P01 · Independent traces.** Extend the [flat-plane comparisons](Planung/PhysicsComparison.md#isolated-car-hits-and-ball-flight) to a full Soccar arena with Octane in [pinned RocketSim](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02). Save matched 120 Hz inputs, starting poses, body motion, wheel and jump states, boost and event ticks separately from local calculations.
- [ ] **P02 · Geometry.** Verify axes, handedness and rotations. Measure ceiling contact, banks, joins, corners, posts and both nets with rays, sweeps and wheel probes. Confirm the checks reject a shifted plane or rotated corner.
- [ ] **P03 · Ball.** Check rolling stops, kickoff sleep and accumulated timing drift across repeated rebounds. Check high-speed contacts at seams and corners for tunnelling and false floor contacts.
- [ ] **P04 · Suspension.** Compare wheel loads, partial landings, ball and car contacts, wall support and ceiling release.
- [ ] **P05 · Driving.** Measure turning, braking, coasting, slides, boost depletion and repeated supersonic threshold crossings.
- [ ] **P06 · Flight.** Check jump taps and holds, aerial control, wall departures and second presses just before, at and after expiry.
- [ ] **P07 · Flips and recovery.** Trace stick thresholds, diagonal and speed flips, cancels, stalls, reset eligibility and recovery on banks and goal frames.
- [ ] **P08 · Touches.** Compare sustained contact, carries, flicks, pinches and simultaneous car hits against RocketSim. Record timing, exit speed, direction and spin. Playtest fast glancing hits and oncoming returns, including first touches that register one tick early.
- [ ] **P09 · Car collisions.** Verify bump cooldowns, glancing and mutual demolitions, seeded respawns and the complete return to play in a real duel.
- [ ] **P10 · Match rules.** Check all 34 pads, contested pickups, mirrored kickoffs, scoring thresholds, last-ball floor contact, overtime and resets.
- [ ] **P11 · Feedback.** Confirm camera and sound options leave physics traces unchanged. Check speed cues, touch colours and impact timing against the same events.
- [ ] **P12 · Regression report.** Run [full Windows validation](README.md#validate-the-project) and repeat physics checks on Mac at 60, 120, 200 and 240 FPS. Include uneven frames, rendered runs and packaged Windows play. Record first divergence, worst errors, intentional differences and unverified cases in the comparison report.

## Future ideas

These priorities reflect the game review. They suggest what to explore first and carry no release dates.

### Very high priority · Learning and solo play

- [ ] **Single-player championship.** Start with a small league of named rivals with distinct playing styles, a fixture list, standings, a final and a trophy. Save progress between sessions. Explore themed cups across venues and layouts.

### High priority · Match highlights, progress and multiplayer

- [ ] [0.17 Lobby Warm-up](Planung/MultiplayerRoadmap.md#017-lobby-warm-up) — Practise together and ready up from the pitch.
- [ ] [0.18 Spectator Mode](Planung/MultiplayerRoadmap.md#018-spectator-mode) — Watch a full match without taking a driver seat or voting.
- [ ] [0.19 Saved Goal Replays and Highlights](Planung/MultiplayerRoadmap.md#019-saved-goal-replays-and-highlights) — Save favourite goals for later viewing.
- [ ] [0.20 Multiplayer Reliability and Performance](Planung/MultiplayerRoadmap.md#020-multiplayer-reliability-and-performance) — Measure and improve movement, frame times and reconnects under poor network conditions.
- [ ] **Achievements.** Recognise a first aerial goal, a wall shot, a clean sheet, a three-goal comeback and a goal at zero seconds. Keep rewards cosmetic.
- [ ] **Casual online play for public release.** Make online play available in the public build without the private Friends package. Start with one casual queue or a public server browser so players can find opponents without exchanging codes.

### Medium-high priority · Arcade and custom games

- [ ] **Arcade menu.** Feature Raised Goals, Split Goals and Reshuffle together. Explain what changes in each layout and keep Standard easy to find for competitive play.
- [ ] **More arcade layouts.** The [map studies](Planung/Concepts/MapStudies/README.md#status) sketch 14 unbuilt ideas, such as a goal you can drive behind, an hourglass pitch, a bowl-shaped crater and a low-ceilinged cage. Prototype one at a time and keep kickoff routes, boost pads and respawns clear, as Reshuffle does.
- [ ] **Custom rules.** Let hosts save presets for gravity, game speed, ball size, weight and bounce, boost regeneration, jumps, demolition rules and respawn time. Offer first-to-score targets alongside timed matches.

### Medium priority · Teamwork and player identity

- [ ] **Custom goal explosions.** Let players choose a personal scoring effect in the Garage and show it to everyone in the match alongside venue celebrations.
- [ ] **Garage presets.** Save combinations of paint colours, finishes, decals, wheels, boost, goal explosions and player banners. Offer cosmetic unlocks through challenges and championships.
- [ ] **Visible boost choices.** Show each driver’s equipped boost effect to everyone in a match. Today each viewer’s choice applies to every car.

### Later · Expanded play options

- [ ] Offer local split-screen for players sharing a PC.
- [ ] Record and replay complete matches.
- [ ] Explore leaderboards, ranked divisions and seasons once casual play has enough active players.
- [ ] Explore larger formats such as 3v3.

### Modes and vehicles

- [ ] Bring Bike to multiplayer and balance it against human car drivers.
- [ ] Replace the bike’s placeholder shell with a model that makes shoulder contact easy to judge.

<a name="after-the-list"></a>

### Customization and controls

- [ ] Revisit [C · Electric](Planung/Concepts/C-electric.png) only if its light strips, floating roof and turbine wheels give it a distinct identity alongside Kestrel.
- [ ] Offer opaque windows, a tinted basic cabin and a full interior in the Garage.
- [ ] Explore original vehicle branding and decorative details.
- [ ] Explore controller haptics, touchpad gestures and adaptive triggers.

### New arena

- [ ] **[Last Tram](Planung/Concepts/StandardScenery/LastTram.png)** — Build a hillside street under a tram viaduct. Ring the bell and light apartment windows up the hill after a goal.

### Goal celebrations for existing arenas

The [scenery studies](Planung/Concepts/StandardScenery/Studies.md) describe reactions to goals. Keep the action clear of the pitch and let it settle before kickoff.

- [ ] **Soundcheck** — Build on the four-note victory riff by adding an instrument after each goal.
- [ ] **Night Mail** — Send the delivery van away at full time.
- [ ] **Pocket League** — Replay the goal order with a train of team-coloured carriages at the final whistle.

### Graphics and audio options

- [ ] Consider an audio output selector with a system-default option if headphone routing remains unreliable.

- [ ] Offer separate controls for birds, clouds, flags and grass motion.
- [ ] Recheck [DLSS and FSR compatibility](Planung/VisualStyles.md#36-optional-upscaling-investigation) before trying optional upscaling. Leave frame generation off.
- [ ] Add more impact recordings and intensity variations for hits and rebounds.
- [ ] Try separate engine recordings by RPM and throttle load, plus a supersonic sound layer.
- [ ] Explore venue-specific reverberation and compression for the [court mix](Planung/RLFeelResearch.md).

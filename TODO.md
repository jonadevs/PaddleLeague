# Paddle League backlog

[Open work](#open-work) · [Tests still needed](#tests-still-needed) · [Future ideas](#future-ideas)

Reviewed for the [0.10.1 playtest](Planung/Online1v1Release.md). The checks below cover remaining playtests and measurements. Future ideas are proposals.

## Open work

### Gameplay and presentation

- [ ] Refine roof carries using the native-scale playtest below. Tune only the cases where the driver cannot recover a drifting ball or release it cleanly.
- [ ] Review [bot predictions](Source/PaddleLeague/Private/PaddleBot.cpp) when the ball is trapped near a wall or post. Improve tight turns where the bot repeatedly misses the ball.
- [ ] Give opponents, the ball and impacts directional audio and distance falloff. Replace the fixed reduction for bot hits in [PaddleCar.cpp](Source/PaddleLeague/Private/PaddleCar.cpp).
- [ ] Add lower-detail meshes for Modern Rally’s body and wheels in the [asset importer](Tools/Art/BuildMatchAssets.py).

<a name="10-choose-a-visual-style"></a>

### Arena graphics

- [ ] Reduce shimmer and breaks in distant enclosure cables at shallow camera angles.
- [ ] Try painted turf, simpler shading and alternate ink outlines on Alpine Dusk’s Performance preset.
- [ ] Refine Classic’s shadows and floor reflections. Preserve the contact shadows under the ball and cars.
- [ ] Reduce [Classic’s lighting cost](Planung/ClassicBaseline/PerformanceReport.md). Compare fewer shadow-casting strips, emissive distant fixtures and a smaller bounce-light radius.

### Test tools and documentation

- [ ] Replace the mid-jump ball reset in the [wall-aerial test](Source/PaddleLeague/Private/PaddlePracticeTest.cpp). Drive from physics ticks and time the jump from the moving ball so the same approach works at every render rate.
- [ ] Add `PaddleLeague.Fit` to the focused checks in [ValidateProject.ps1](Tools/ValidateProject.ps1).
- [ ] Run [CompareStylePerformance.ps1](Tools/CompareStylePerformance.ps1) on the latest fullscreen capture during validation. Keep offscreen results separate.
- [ ] Update the [Mac review instructions](README.md#on-a-mac-with-the-editor-module-built) and `Settings.StyleSwitch` notes in the README to match the [13 arena styles](Source/PaddleLeague/Private/PaddleStyle.h) and 39 style and preset combinations.

## Tests still needed

### Multiplayer

- [ ] Repeat the [two-PC internet playtest](README.md#two-pc-playtest) with each PC hosting in turn. Try rapid neutral, forward and diagonal double taps with and without boost. Watch for an extra impulse, cancelled flip or camera snap. Save the guest’s [network CSV](README.md#playtest-diagnostics) and match time if it recurs.
- [ ] Run a [four-PC 2v2 match](README.md#four-pc-playtest) over the live Epic relay. Check identities, team changes, nameplates, host and guest pings, simultaneous kickoffs, guest collisions, demolitions, goals and rematch votes.
- [ ] Compare [match statistics](README.md#match-statistics) on all four PCs after a pass, a deflected shot, a save and an own goal. Check scorer, assist, speed and MVP. Verify that reconnecting and changing cars at full time keep totals, and that a rematch clears them.
- [ ] In a [private lobby](README.md#match-lobby), cancel a guest removal and then confirm one. Check that the seat opens, ready votes clear and the removed guest stays out until they manually rejoin. Try a mismatched build and check the version message.
- [ ] On separate PCs over LAN and online, compare rebounds, scores and clocks. Open local settings during play, disconnect a guest, then rejoin before the reservation expires. Verify the match resumes with the same score, time, seats and local preferences. Check host departure too.

<a name="11-start-pitch-side"></a>

### Controls and Windows release

- [ ] Follow the [hardware checks](Planung/PlaytestPolish.md) with physical DualShock 4, DualSense and Xbox controllers over USB and Bluetooth. Test hot-plugging, held inputs on disconnect, triggers, prompts and duplicate input with controller mapping software.
- [ ] Remap primary and alternate keyboard keys and controller bindings. Check conflicts, cancellation, Free Play shortcuts, old saves, restart and restored defaults in solo play and both network roles.
- [ ] Playtest [Touring](Planung/Concepts/README.md#pitch-side-menu) with a controller. From the lobby and match results, open Change Car, switch between Vehicle and Boost, and confirm the preview with Done or Back. Check the focus on return, the host’s end-match warning and the readability of both flip cues above each boost meter.
- [ ] Run the [Shipping build](README.md#package-a-windows-build) with the editor closed. Check first launch and a migrated profile, Garage and menu focus, orbit, Esc/Back, leave confirmation, re-entry into both modes, fullscreen Alt+Tab, saved display and arena choices after restart, and Quit.

### Driving and ball control

- [ ] Compare mirrored roof starts at rest and at speed, including 1 cm offsets and diagonals. Try a catch, S-turn, hood pickup and flick. Record drift and separation times at native scale. Treat the [older measurements](Planung/RoofDribbleMeasurements.md) as historical.
- [ ] Play a wall aerial from the ground through landing, then try air dribbles, double touches and flip resets with keyboard and gamepad.
- [ ] Cross each Standard goal taper in both directions, diagonally, in reverse and while sliding. Roll the ball across the join. Shoot just inside and outside every Raised Goals corner at both ends and check for one score per valid shot.
- [ ] In [Split Goals](README.md#split-goals), score through both openings at each end and rebound off the divider. Check that each valid crossing counts once on both peers and that Free Play’s Defend shot picks the nearer opening.
- [ ] In [Reshuffle](README.md#reshuffle), compare obstacle placement and collision across peers after a goal and a reconnect. Check that the park changes at kickoff and the host’s slider settings persist.
- [ ] Follow the [bike playtest](Planung/BikePlaytest.md). Compare automatic and manual lean, stock and +10% acceleration, shoulder contact, saves, side landings, wall transitions and respawns.

<a name="8-keep-the-pitch-visible-through-wall-dribbles"></a>

### Camera and sound

- [ ] Try SHIFT-01 in Free Play on keyboard and gamepad. Skate through a bank, steer along both walls, jump toward the ball and check the slide on release. Compare free orbit and ball cam near corners and goals. Listen for comfortable footstep volume, a smooth transition to rolling and clear takeoff and landing cues.
- [ ] Playtest [SHIFT-01](README.md#shift-01) ball cam with keyboard and controller in Free Play and as a guest. Track a low ball at the bank and a close overhead pass. Check visibility past the shoulders, forward movement and the return to free orbit when switching forms. At the bank, check whether losing sight of the robot during an overhead pass makes it hard to steer.
- [ ] Check height-marker contrast on grass and indoor floors in both cameras during carries, bounces and lobs. Decide whether side ticks help.
- [ ] Recheck `Camera.WallView` at 120 FPS and mirrored roof exits in rendered and headless runs. If either diverges, capture test order, reset ticks, camera travel and the first differing physics step.
- [ ] In Free Play, try powerslides, aerial recoveries, reverse flight and close overhead passes. Check for an early camera turn, a jump when switching views or a wrong heading after rear view. Compare with the [camera measurements](Planung/RLFeelResearch.md#camera-motion-checks-18-december-2026).
- [ ] Review the Sport badge, Focus icon and Off settings during play. Check that the badge reflects remapped controls and Hold or Toggle mode, and that the indicator disappears in car cam.
- [ ] Compare 86°, 90° and 110° views against matched footage. Measure wall framing, wheel visibility, swivel, shake and switching. Separate input, simulation and display delay before trying `p.AsyncInterpolationMultiplier 1`.
- [ ] Listen for missing or doubled impacts, overlapping bounces, engine ducking, boost transitions and slider clicks. Check relative opponent volume and confirm that muting the host leaves guest audio unchanged.

### Graphics and performance

- [ ] Playtest the [jump and flip effects](Tools/Art/README.md#jump-and-flip-effects) on both teams. Check wall and ceiling takeoffs, neutral second jumps, flip cancels and hard landings. Watch the ball through diagonal flips with boost in chase and ball camera.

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

### Modes and vehicles

- [ ] Record and replay complete matches.
- [ ] Explore leaderboards and ranked play.
- [ ] Explore team sizes beyond 1v1 and 2v2.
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

- [ ] **Soundcheck** — Move the level meters and add an instrument to the victory riff after each goal.
- [ ] **Blue Hour** — Let the whale call as a shoal passes the scoring team’s windows.
- [ ] **Kiln** — Light the kiln doors in sequence down the terraces.
- [ ] **Paper Valley** — Unfold another layer of landscape after each goal.
- [ ] **Night Mail** — Drop a team-coloured parcel down a chute and send the van away at full time.
- [ ] **Totality** — Turn the dishes toward the scoring end and brighten the corona.
- [ ] **Breakwater** — Break a wave against the rocks at the scoring end.
- [ ] **Glasshouse** — Open the brass vents and stir the leaves along the gallery.
- [ ] **Pocket League** — Add a train carriage in the scorer’s colour and replay the goal order at the final whistle.

### Graphics and audio options

- [ ] Offer separate controls for birds, clouds, flags and grass motion.
- [ ] Recheck [DLSS and FSR compatibility](Planung/VisualStyles.md#36-optional-upscaling-investigation) before trying optional upscaling. Leave frame generation off.
- [ ] Add more impact recordings and intensity variations for hits and rebounds.
- [ ] Try separate engine recordings by RPM and throttle load, plus a supersonic sound layer.
- [ ] Explore venue-specific reverberation and compression for the [court mix](Planung/RLFeelResearch.md).

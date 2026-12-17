# Paddle League backlog

[Open work](#open-work) · [Tests still needed](#tests-still-needed) · [Future ideas](#future-ideas)

## Open work

### Gameplay and presentation

- [ ] Refine roof carries using the native-scale playtest below. Tune only the cases where the driver cannot recover a drifting ball or release it cleanly.
- [ ] Revisit [bot predictions](Source/PaddleLeague/Private/PaddleBot.cpp) and tight turns near walls and posts where the bot needs several attempts to reach the ball.
- [ ] Give opponents, the ball and impacts directional audio and distance falloff. Replace the fixed reduction for bot hits in [PaddleCar.cpp](Source/PaddleLeague/Private/PaddleCar.cpp).
- [ ] Add lower-detail meshes for Modern Rally’s body and wheels in the [asset importer](Tools/Art/BuildMatchAssets.py).

<a name="10-choose-a-visual-style"></a>

### Arena graphics

- [ ] Reduce shimmer and breaks in distant enclosure cables at shallow camera angles.
- [ ] Try painted turf, simpler shading and alternate ink outlines on Alpine Dusk’s Performance preset.
- [ ] Refine Classic’s edges, shadows and floor reflections. Preserve the contact shadows under the ball and cars.
- [ ] Reduce [Classic’s lighting cost](Planung/ClassicBaseline/PerformanceReport.md). Compare fewer shadow-casting strips, emissive distant fixtures and a smaller bounce-light radius.

### Test tools

- [ ] Replace the mid-jump ball reset in the [wall-aerial test](Source/PaddleLeague/Private/PaddlePracticeTest.cpp). Drive from physics ticks and time the jump from the moving ball so the same approach works at every render rate.
- [ ] Add `PaddleLeague.Fit` to the focused checks in [ValidateProject.ps1](Tools/ValidateProject.ps1).
- [ ] Run [CompareStylePerformance.ps1](Tools/CompareStylePerformance.ps1) on the latest fullscreen capture during validation. Keep offscreen results separate.

## Tests still needed

### Multiplayer

- [ ] Repeat the [two-PC internet playtest](README.md#two-pc-playtest) with each PC hosting in turn. Try rapid neutral, forward and diagonal double taps with and without boost. Watch for an extra impulse, cancelled flip or camera snap. Save the guest’s [network CSV](README.md#playtest-diagnostics) and match time if it recurs.
- [ ] Run a [four-PC 2v2 match](README.md#four-pc-playtest) over the live Epic relay. Check identities, nameplates, team changes, simultaneous kickoffs, guest collisions, demolitions, goals and rematch votes.
- [ ] On separate PCs over LAN and online, compare rebounds, scores and clocks. Open local settings during play, disconnect a guest, then rejoin before the reservation expires. Verify the match resumes with the same score, time, seats and local preferences. Check host departure too.

<a name="11-start-pitch-side"></a>

### Controls and Windows release

- [ ] Follow the [hardware checks](Planung/PlaytestPolish.md) with physical DualShock 4, DualSense and Xbox controllers over USB and Bluetooth. Test hot-plugging, held inputs on disconnect, triggers, prompts and duplicate input with controller mapping software.
- [ ] Remap primary and alternate keyboard keys and controller bindings. Check conflicts, cancellation, Free Play shortcuts, old saves, restart and restored defaults in solo play and both network roles.
- [ ] Run the [Shipping build](README.md#package-a-windows-build) with the editor closed. Check first launch and a migrated profile, Garage and menu focus, orbit, Esc/Back, leave confirmation, re-entry into both modes, fullscreen Alt+Tab, saved display and arena choices after restart, and Quit.

### Driving and ball control

- [ ] Compare mirrored roof starts at rest and at speed, including 1 cm offsets and diagonals. Try a catch, S-turn, hood pickup and flick. Record drift and separation times at native scale. Treat the [older measurements](Planung/RoofDribbleMeasurements.md) as historical.
- [ ] Play a wall aerial from the ground through landing, then try air dribbles, double touches and flip resets with keyboard and gamepad.
- [ ] Cross each Standard goal taper in both directions, diagonally, in reverse and while sliding. Roll the ball across the join. Shoot just inside and outside every Raised Goals corner at both ends and check for one score per valid shot.
- [ ] Follow the [bike playtest](Planung/BikePlaytest.md). Compare automatic and manual lean, stock and +10% acceleration, shoulder contact, saves, side landings, wall transitions and respawns.

<a name="8-keep-the-pitch-visible-through-wall-dribbles"></a>

### Camera and sound

- [ ] Check height-marker contrast on grass and indoor floors in both cameras during carries, bounces and lobs. Decide whether side ticks help.
- [ ] Recheck `Camera.WallView` at 120 FPS and mirrored roof exits in rendered and headless runs. If either diverges, capture test order, reset ticks, camera travel and the first differing physics step.
- [ ] Compare 86°, 90° and 110° views against matched footage. Check wall framing, wheel visibility, local fading, high balls, swivel and switching. Measure input, physics response and display delay separately. If steering feels sluggish, compare `p.AsyncInterpolationMultiplier 1` for delay and smoothness.
- [ ] Listen for missing or doubled impacts, overlapping bounces, engine ducking, boost transitions and slider clicks. Check relative opponent volume and confirm that muting the host leaves guest audio unchanged.

### Graphics and performance

- [ ] Replay identical contacts, pickups and goals across all seven arenas and three presets. Compare outcomes and check that grass and environment overrides keep markers, pads, boundaries and speed cues readable in motion.
- [ ] Review both team colours and twin exhausts under boost and through air rolls. Compare tinted and opaque cabins at native 4K in chase view, a duel and the parked preview.
- [ ] Repeat the [native 4K benchmark](Planung/Graphics4K.md) at kickoff, close to the grass and on the wall. Compare Standard and Raised Goals against the previous build. Report median and p95 frame times against 200 FPS on Performance and 60 FPS on Quality, including Classic’s slower views.
- [ ] Test Lumen on Stadium Quality only. Keep it off unless the visual improvement is clear and every native 4K view sustains 60 FPS.

### Physics reference checks

Use the [physics comparison](Planung/PhysicsComparison.md) for the baseline. For short paired runs, start with one tick for isolated events, 2% for nonzero speeds and distances, and 2° for directions. Document absolute tolerances near zero. Repeated local runs should agree on discrete outcomes.

- [ ] **P01 · Independent traces.** Run [RocketSim at the pinned revision](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02) with standard Soccar and Octane settings. Save matched 120 Hz inputs, starting poses, body motion, wheel and jump states, boost and event ticks separately from local calculations.
- [ ] **P02 · Geometry.** Verify axes, handedness and rotations. Measure ceiling contact, banks, joins, corners, posts and both nets with rays, sweeps and wheel probes. Confirm the checks reject a shifted plane or rotated corner.
- [ ] **P03 · Ball.** Compare drag, spin, rolling stops, repeated rebounds and high-speed impacts. Check for tunnelling and false floor contacts.
- [ ] **P04 · Suspension.** Compare wheel loads, partial landings, ball and car contacts, wall support and ceiling release.
- [ ] **P05 · Driving.** Measure turning, braking, coasting, slides, boost depletion and repeated supersonic threshold crossings.
- [ ] **P06 · Flight.** Check jump taps and holds, aerial control, wall departures and second presses just before, at and after expiry.
- [ ] **P07 · Flips and recovery.** Trace stick thresholds, diagonal and speed flips, cancels, stalls, reset eligibility and recovery on banks and goal frames.
- [ ] **P08 · Touches.** Compare soft, glancing, spinning, airborne and opposing hits, sustained contact, carries and flicks. Record exit speed, direction and spin.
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

### Arena concepts

The [scenery studies](Planung/Concepts/StandardScenery/Studies.md) pair each setting with a goal celebration.

- [ ] **Last Tram** — A hillside street under a tram viaduct. Ring the bell and light apartment windows up the hill.
- [ ] **Soundcheck** — A midnight rehearsal hall. Kick the meters and add an instrument to the victory riff after each goal.
- [ ] **Blue Hour** — An underwater station. Let a whale answer the goal as a shoal passes the windows.
- [ ] **Kiln** — A pottery village. Light the kiln doors in sequence down the terraces.
- [ ] **Paper Valley** — A paper theatre. Unfold another layer of landscape after each goal.
- [ ] **Night Mail** — An Arctic sorting hall. Drop a team-coloured parcel down a chute and send the van away at full time.
- [ ] **Totality** — A desert observatory during an eclipse. Turn the dishes toward the scoring end and brighten the corona.

### Goal celebrations for existing arenas

- [ ] **Breakwater** — Break a wave against the rocks at the scoring end.
- [ ] **Glasshouse** — Open the brass vents and stir the leaves along the gallery.
- [ ] **Pocket League** — Add a train carriage in the scorer’s colour and replay the goal order at the final whistle.

### Twin boost effects

Start with Sunburst in Kestrel Free Play. Keep a visible gap behind the bumper and two distinct plumes through rolls. The concept gallery and Niagara plan are on `docs/dual-boost-concepts` at `82da967` under `Planung/Concepts/Boost/`.

- [ ] **Sunburst** — White-gold cores, rolling amber fire and square embers.
- [ ] **Riptide** — Turquoise barrel waves with white crests and spray.
- [ ] **Star Nursery** — Pink and violet clouds with four-point stars.
- [ ] **Brushfire** — Red brushstrokes with black hooks and gold flecks.
- [ ] **Twin Wraiths** — Emerald ghost fire that forms dragon heads during sustained boost.

### Graphics and audio options

- [ ] Offer separate controls for birds, clouds, flags and grass motion.
- [ ] Recheck [DLSS and FSR compatibility](Planung/VisualStyles.md#36-optional-upscaling-investigation) before trying optional upscaling. Leave frame generation off.
- [ ] Add more impact recordings and intensity variations for hits and rebounds.
- [ ] Try separate engine recordings by RPM and throttle load, plus a supersonic sound layer.
- [ ] Explore venue-specific reverberation and compression for the [court mix](Planung/RLFeelResearch.md).

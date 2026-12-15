# Paddle League to-do

Reference values come from RocketSim, an open-source simulator of the reference game ([RLConst.h](https://github.com/ZealanL/RocketSim/blob/main/src/RLConst.h), [Car.cpp](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/Car.cpp), [CarConfig.cpp](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/CarConfig/CarConfig.cpp)), and from the [RLGym game values](https://rlgym.org/Cheatsheets/game_values). We follow its proportions and mechanics so skills transfer. Field shape, boost pad layout and visuals stay our own.

## Playtest feedback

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

- [x] **Ball cam locked on the ball.** The camera always aims straight at the ball, with the car in the lower half of the screen, even for very fast balls. The existing stiffness setting only smooths switching ball cam on and off.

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
- [ ] **Always show the cable enclosure.** Carry the fine wall mesh across the entire playable ceiling in both outdoor styles. Make the pattern readable even when the ball is on the ground. Keep the existing ceiling and wall collision everywhere. Echo the mountain ridgeline in the supports and give the bank a continuous contrasting line with small distance marks. *Done for the current indoor court; the outdoor styles, mountain ridgeline and outdoor scenery follow with item 10.*
- [x] **Fade locally.** Fade only the small patch of cables and supports blocking the camera’s view. Leave the far wall and overhead pattern visible. Restore opacity gradually as the camera moves clear. Check for shimmer at distance. Extend the apron, stands and scenery past the camera’s travel, including behind goals. In Classic, keep the indoor look with a second, recessed wall beyond the cables.
- [ ] **Review framing and visibility separately.** Replay the same approach on both walls, diagonal corners, goal backs and ceiling transitions. Reverse slowly across the old cut point and jump away at speed. Check that the ball stays centered, the car is in the lower half, wheel contact is readable and no panel pops out or exposes a void. Keep stiffness limited to camera switches.
  - **Intermittent test result · 15 December 2026.** At 120 FPS, one editor run of `PaddleLeague.Camera.WallView` measured a dribble camera offset speed of 5,397 cm/s (limit 2,500). The packaged run, two isolated editor repeats and a full editor rerun all measured 2,173 cm/s. Recheck if the jump recurs. Keep the existing threshold.
  - **Investigation · 15 December 2026.** In 18 more runs at 120 FPS, including four under CPU load, the dribble lasted 970 frames and the camera offset peaked at 2,173 cm/s. The failed run lasted 966 frames and the camera moved 170 cm sideways while the car and ball stayed at X = 600.
    - Varying test order, frame rate and CPU load did not reproduce the spike. The cause remains unknown.
    - A key press reaching the game window could switch camera modes without moving the car. There is no evidence that one occurred.
    - **Next if it recurs:** keep the log, note whether anyone used the PC, and compare the Dribble line (frames, eye travel, fastest step) with the passing values above.

### 9. Show supersonic speed while spinning

[The current trails](Source/PaddleLeague/Private/PaddleCar.cpp#L1029-L1038) are rigid shapes attached to the car. When the car spins, they rotate with its nose. [Epic’s camera guide](https://www.epicgames.com/help/c-37599050/c-32343914/rocket-league-a13334808) describes a slight pullback at supersonic speed. The following is our proposed treatment.

- [x] Draw twin trails from recent rear-wheel positions only while driving on a surface, including banks and walls. Let existing segments fade in place on takeoff. Stop recording in the air, clear history on reset and never connect a landing to the last point before a jump. Keep the boost exhaust independent. Check the bot’s trails too. Only the local player should have a camera or HUD response.
- [x] Tie the two chevrons beside the boost meter and the camera pullback to the [existing supersonic state](Source/PaddleLeague/Private/PaddleCar.cpp#L383-L385) on the ground and in the air. Keep both active for the full grace period, up to one second after a small speed drop. When the state ends, turn off the chevrons and ease the camera forward. Try a 3% pullback over 0.2 s, about 13 cm at the default 4.39 m distance. Keep aim, field of view, saved distance and ball-cam stiffness unchanged. When a wall or overhead ball already constrains the view, favor visibility. Avoid stacking the pullback on top of the extra distance used for high balls.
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
- [ ] **Shared car follow-up.** Reuse the car in both outdoor styles. Fit the body to the 181 × 130 × 58 cm chassis and attach round wheels separately to the existing hubs. Check bumper, roof, side and tyre contact, steering clearance and both team colours. Fit two visible rear exhaust tips around the existing boost origins. Check the alignment at rest, under boost and while rolling in midair. Vary paint and materials by style. Use metallic blue and orange paint. Defer branding. Compare a tinted simple cabin against opaque windows at native 4K. Save the full interior and three-way customization for later. Reuse the models in the pitch-side preview.
- [x] **Ball in Classic.** Wrap the current 137 cm radius in white composite panels with dark recessed seams. Light the inlays in the last touching team’s color and briefly brighten them on hard shots. Reset to neutral at kickoff. Check the visible surface at roof and ground contact.
- [ ] **Stadium motion.** Add moving grass, tire bend, powerslide clippings, clouds, flags, subtle crowd movement, floodlight haze and occasional distant birds. Keep gameplay exposure fixed, bloom subtle and lens flare faint. Reserve depth of field for menus. Leave motion blur off by default. Omit camera shake and film grain.
- [x] **Outdoor art review.** Approved the screenshot comparison on 15 December. Check ball readability, cable shimmer, turf edges and car shadows in motion on the expanded courts.
- [ ] **One playable court.** Keep the hitboxes, field and ceiling, pad locations and timers, bot, physics, camera rules and input identical. Grass, cables, painted lines and scenery must never block probes, ball markers or camera traces. Give big and small pads distinct shapes and a clear empty state in every style.

#### Simple graphics settings

- [x] **Saved graphics choices (change 15).** The preset mapping, a remembered quality choice per style, the Grass and Environment detail overrides, Custom and Video → Restore defaults are saved and applied, and old saves migrate without loss. The original save model was tested with an older save and two real restarts (`Tools/TestGraphicsRestarts.ps1`).

- [ ] **First launch and migration.** Verify new players and saves without style fields start in **Stadium · Quality**. Preserve all existing controls, camera and video preferences. Later launches restore the player’s choice.
- [x] Added two selectors under **Settings → Video**. **Visual style** switches between Stadium, Alpine Dusk and Classic in Free Play and 1v1 without changing the match. **Graphics quality** changes the level of detail. Remember the quality selection separately for each style. Preview changes on the parked car or paused scene. Support mouse, keyboard and controller, with a short description of the highlighted preset.
- [x] Offer three presets. **Performance** favors frame rate. **Balanced** keeps nearby detail and cuts distant scenery, shadow range and reflection cost first. **Quality** uses the richest lighting and materials. Keep car and ball sun shadows even on Performance.
- [ ] **Customize** has two controls. Verify their effect in motion. **Grass** offers Flat, Sparse or Dense in Stadium. **Environment detail** scales scenery and ambient activity from Low to High. Overrides show Custom. Preserve the base preset for lighting and effects. Selecting a preset resets overrides. Keep the marker, boundaries, pads and speed cues readable at every level.
- [ ] Preserve the existing display mode, resolution, render scale, frame limits, VSync and FPS counter independently. Changing quality must never change the selected FPS cap. Retain old saves and bindings. Load visuals before swapping and keep the previous selection if loading fails. Preserve the paused match, score, clock, velocities and boost.
- [ ] **Video → Restore defaults** keeps the selected style, restores its quality to Quality and leaves other styles’ presets intact. Reset to fullscreen, native resolution, 100% render scale, 200 FPS in play, 60 FPS in menus and background, VSync off and FPS display off.
- [ ] **Compare Alpine Dusk and Stadium** at the same native resolution, preset and camera poses. Try a painted pitch, simple shading and object outlines on Alpine Performance. Measure both before recommending one for higher FPS.
- [ ] **Verify all nine preset combinations** plus a custom mix, including switching during a paused duel and restarting the game. Compare identical plays for contact, scoring and pickup results. Measure frame times at 4K at kickoff, in a grass close-up and on the wall. Keep 200 FPS as the default cap. Target on Jona's PC at 4K: Performance holds 200 FPS, Quality at least 60 FPS. Measure at 100% render scale against a Classic baseline. If a target is missed, prioritize native resolution and let players reduce detail themselves. Leave Lumen off. Test it last on Stadium Quality only and keep it only if the visual gain still allows at least 60 FPS in every view. [Epic’s performance guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine) gives lighting budgets to compare against.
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
- [ ] Test cold launch, focus and Back navigation, leaving and re-entering each mode, a saved style after restart and Quit in a packaged build. Give existing gameplay tests an explicit training start so they continue testing gameplay.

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

- [ ] **Directional light warning.** Seen on screen during a playtest on 15 December 2026: *“Multiple directional lights are competing to be the single one used for forward shading, translucent, water or volumetric fog. Please adjust their ForwardShadingPriority.”* Unreal then falls back to choosing the brightest light. The outdoor courts add two directional lights, a shadowed `Sun` and a soft `Bounce` fill ([PaddleOutdoorSample.cpp](Source/PaddleLeague/Private/PaddleOutdoorSample.cpp)), and both keep the default priority. Give the sun the higher `ForwardShadingPriority` so it is always chosen. Also check that the Classic `Sun` ([PaddleStyleClassic.cpp](Source/PaddleLeague/Private/PaddleStyleClassic.cpp)) is never loaded alongside an outdoor style's lights. Confirm the message is gone in every style, including after switching styles in a match.
- [ ] **Ball cam settings like the reference game.** Since 15 December 2026 ([PR #37](https://github.com/jonadevs/PaddleLeague/pull/37)), ball cam stays on a boom of the set distance and tilts toward high balls instead of sliding away; see the ball cam section of [RLFeelResearch.md](Planung/RLFeelResearch.md#2-ball-cam-confusing-swings-far-from-the-car-near-walls). Still missing from **View & stick**:
  - **Height:** the boom's rise above the car. Today it's the constant `BallCamHeight` in [PaddleCar.cpp](Source/PaddleLeague/Private/PaddleCar.cpp).
  - **Angle:** a base tilt offset.
  - **Swivel speed:** how fast the ball-cam heading turns.
  - **Transition speed:** the chase ↔ ball cam switch time, which today's **Ball cam stiffness** row sets. Consider renaming that row.
  - **Stiffness** in the reference game's sense: how much the camera distance stretches with speed. At 0 it grows by about 100 uu at top speed; at 1 it doesn't grow at all.
  - **Default field of view:** today 86°, maximum 110°. Propose a higher default and let Jona choose it in play.

  The rows in `FPaddlePreferences` / `EPreferenceRow` ([PaddlePlayerController.h](Source/PaddleLeague/Private/PaddlePlayerController.h)) are indexed by position, so check every user of `FirstVideo` and `VideoCount`. Old saves without the new fields must load with today's values. Keep today's behaviour as the default unless Jona agrees otherwise. Done when the settings are saved, **Restore defaults** resets them, the README's View & stick paragraph is updated and `.\Tools\ValidateProject.ps1 -Level Full` passes.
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

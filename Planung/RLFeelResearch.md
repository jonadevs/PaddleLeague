# Research: matching Rocket League's feel

**Follow-up review of main at `07b9a2a`.** See [Physics comparison](PhysicsComparison.md) for the current behaviour, source revisions and measured versus calculated differences. The sections below preserve the original before-and-after notes.

15 December 2026. Jona wants hits, ball cam and car recovery to feel like Rocket League (RL). Names, art and sounds stay original.

**How this was researched.** Claude can't watch gameplay video. RL's behaviour below comes from:

- **RocketSim:** an open-source re-implementation of RL's physics, tuned against the real game. The constants are community-measured, not Psyonix code.
- **Samuel Mish's notes on RL ball collisions.**
- **Psyonix developer comments.**
- **Camera-settings guides.**

Each finding is compared with our code. RL uses uu (1 uu ≈ 1 cm). Our field uses ×1.5 for lengths and our speed caps use ×1.565 (`PaddlePhysics::SpeedScale`). Default gravity is −980 cm/s², close to the scaled −975 cm/s².

## 1. Hitting the ball: too weak and inconsistent

### What RL does

A car–ball touch has two parts:

1. **An ordinary physics contact, made dead:** car–ball restitution **0.0** and friction **2.0** (`CARBALL_COLLISION_RESTITUTION`, `CARBALL_COLLISION_FRICTION`). The ball doesn't bounce off the car body at all. The high friction lets the car grip and spin the ball.
2. **A scripted extra push on the ball (the "Psyonix impulse").** It is applied to the ball's centre only. The car gets no equal and opposite push. It depends only on positions and the *relative linear* velocity, not the contact point or angular velocity:

   ```
   f = car forward
   n = ball.position - car.position          // car centre to ball centre
   n.z *= 0.35                                // flatten: hits stay low and predictable
   n = normalize(n - 0.35 * dot(n, f) * f)    // weaken the forward part: corner hits angle off more
   Δv_ball += |v_ball - v_car| * s(|v_ball - v_car|) * n     (|Δv| capped at 4600 uu/s)
   s: 0 → 0.65, 500 → 0.65, 2300 → 0.55, 4600 → 0.30 uu/s (linear in between)
   ```

The extra push is most of a firm hit. It comes from the centre-to-centre line, not from whichever box face or edge Chaos found, so the same approach gives the same shot. Other values: ball 1/6 of the car's mass, radius 91.25, max speed 6000, max spin 6 rad/s, drag 0.03, restitution with the arena 0.6, friction 0.35.

### What we do (`PaddleBall.cpp`, `APaddleBall::BeginStep`)

- **The hit is Chaos's own contact.** The ball's material has restitution **0.57** with `Max` combine and friction 0.34, so it bounces elastically off the car's box. There is no centre-to-centre impulse.
- **Firm hits get at most 13 % more speed** (`Extra`, scaled 1100–3200 cm/s).
- **A special case redirects grounded bumper hits upward** (`Lift`). It only applies inside a narrow window: ball centre within 24 cm of bumper height, car driving, and the ball ahead of the front face.

**Why it feels weak and inconsistent** (measured afterwards with `PaddleLeague.Practice.BallHits`, see below):

- **Square hits are weaker.** A resting ball left at 1.18–1.32 × the car's speed, against 1.34–1.44 × in RL's model.
- **Glancing hits are much weaker.** These are off a corner, the side, or a flip where the box face is angled. Our impulse is only the component along Chaos's contact normal, so a corner hit kept only 0.66–0.77 × the car's speed. RL still pushes about 60 % of the relative speed through the ball's centre.
- **Repeat hits were already consistent.** The same square approach, shifted 4 cm sideways or landing on another physics step, came out within 0.4 % in speed. The "inconsistent" feel more likely comes from how differently corner, flip and square hits behave, and from the `Lift` window.
- **The `Lift` window is a step change.** A hit just inside it lifts the ball and one just outside doesn't. RL gets lift continuously from the flattened centre-to-centre direction.
- **The car body is bouncy.** Restitution 0.57 instead of 0 makes dribbles and soft touches springier and less controllable, while the scripted push is missing for hard hits.

### Recommendation

1. Add the RL-style extra impulse in the physics step, using the formula and curve above. Convert units: multiply speeds by `SpeedScale` and lengths by 1.5. Use the car's centre of mass for `car.position`: RocketSim takes the rigid body's origin, which is the centre of mass, not the hitbox centre. Apply it once per car-ball touch, with a short per-car cooldown so a sustained contact doesn't add it every step. RocketSim keeps per-car `ballHitInfo`; read its collision callback for the exact rule before implementing.
2. Set car–ball restitution to 0 and friction to about 2.0 for that pair only. Keep the ball's 0.57–0.6 bounce against the arena.
3. Remove the `Extra` speed bonus and the `Lift` special case. The new direction replaces both.
4. Re-tune the roof carry (`ApplyBallControl`), the boost pop and the roof-dribble tests afterwards. They were tuned against the old contact.
5. Measure: a scripted test that drives into a resting ball at 500, 1000, 1400, 2300 and supersonic speeds, square and at 15/30/45° offsets. It records exit speed and angle and compares them with the formula. Run it at every frame rate.

### Implemented (15 December 2026)

- **Where:** `APaddleBall::ModifyCarContacts`, called from Chaos's contact-modification callback (`APaddleGameMode::ModifyContacts`). It runs after contacts are found and before they are solved, which is when RocketSim's Bullet callback runs.
- **Contact:** car–ball contacts get restitution 0 and friction 2.0. The ball's 0.57 bounce off the arena is unchanged.
- **Push:**
  - It follows RocketSim's `Ball::_OnHit`. The positions are the centres at the contact, the car's centre is its centre of mass, and the velocities are the linear velocities before the solve.
  - The relative speed is capped at 4600 uu/s.
  - It is added at the start of the next step, as RocketSim adds it after the step.
  - Each car pushes at most every other step.
- **One deliberate difference:**
  - The push only fires when car and ball approach each other at 20 cm/s or more along the contact normal.
  - Without that gate, a ball resting or rolling on a roof gets pushed by the few cm/s gravity adds each step. It hovers, creeps toward the hood (our centre of mass is behind the roof's middle, as in RL) and hops as it rolls, which broke every roof-dribble test.
  - RocketSim has no such gate. Whether RL's own roof feel has that creep is unverified.
- **Removed:** the `Extra` speed bonus and the `Lift` redirect.
- **Results** (`PaddleLeague.Practice.BallHits`; exit speed as a multiple of the car's speed, elevation):

  | Hit on a resting ball | Before | After | RL model |
  |---|---|---|---|
  | Square, 500 uu/s | 1.18, 0° | 1.39, 16° | 1.44, 19° |
  | Square, 1400 uu/s | 1.30, 12° | 1.35, 16° | 1.39, 19° |
  | Square, 2300 uu/s | 1.32, 9° | 1.30, 18° | 1.34, 19° |
  | 1 m off centre, 1400 uu/s | 1.19, 18° to the side | 1.28, 24° to the side | — |
  | Corner, 1400 uu/s | 0.66, 52° to the side | 1.08, 43° to the side | at least 0.60 from the push alone |
  | Corner, 2300 uu/s | 0.77 | 1.04 | at least 0.55 |

  The RL model column works out a square hit from RL's rules for our car and ball: the dead contact on the bumper's top edge (22°), the ball's share of the mass, and the push. The test checks square hits within 8 % and 5° of it.
- **Side effects, with tests updated:**
  - A medium strike now peaks at 331 cm, and a corner clip at 260 cm.
  - A faster push up a side bank lifts the ball into the curve, so it climbs 506–636 cm instead of more than 600.
  - The assisted hood pickup needs a gentle nudge, at about 500 cm/s or less. A firmer touch lifts the ball ahead of the bumper by itself, as in RL.
  - The bot-vs-bot repeat test needed a 60 s clock to include its first goal.

## 2. Ball cam: confusing, swings far from the car near walls

### What RL does

- **The camera stays near the car.** It sits behind and above the car at the player's distance and height: pros use about 270 distance, 100 height, angle −3 to −5, FOV 110. **Stiffness** only lets the distance stretch with speed: at 0 it grows by about 100 at top speed, at 1 not at all. Nothing else moves the camera farther away.
- **Ball cam keeps the ball near screen centre.** It swings round the car to face it. When the ball is high or overhead, the view tilts up and the car drops toward the bottom of the frame, or out of it. The camera doesn't back off to keep both in view.
- **The arena cage is see-through.** On walls the camera may sit partly outside the arena. Players accept that rather than the camera dodging around walls.
- **Settings:** FOV, Distance, Height, Angle, Stiffness, Swivel speed, Transition speed.

### What we do (`APaddleCar::CalcCamera`, `GlideBallCamera`)

- **The boom angle solves a triangle** so the car and ball both fit the frame. When that would put the camera below the floor, **the camera slides back along the floor until the car fits, up to 9000 cm** (`Far = FMath::Max(Back, 9000.)`, `PaddleCar.cpp:1224`). This is almost certainly the "moves way too far away" effect: a ball high on a wall above a car near the wall's base needs a very distant camera to keep both in frame.
- **The camera also glides sideways up to 40°** around the car when the car would cover the ball or the view looks flat onto a wall. This is another motion RL doesn't have.
- **Our default FOV is 86°, RL players use 110°.** At 86° far more situations "don't fit", which triggers the slide and the glide.

### Recommendation

1. Remove the floor slide and cap the boom at the player's distance, plus at most the stiffness stretch. Let the car leave the bottom of the frame for high balls, as in RL.
2. Replace the triangle solve with a simple rig:
   - a pivot a set height above the car;
   - a boom of the set length, turned toward the ball in yaw (we already ease that swing);
   - a pitch that starts at the Angle setting and follows the ball's elevation only partly;
   - the view aimed at the ball.

   Test whether the sideways glide is still needed. The see-through wall patches already handle walls.
3. Raise the default FOV toward 110 and add Height, Angle, Stiffness (distance stretch with speed), Swivel and Transition settings with RL-like ranges. Our current "ball cam stiffness" only sets the switch time, which is not what RL means by stiffness.
4. Review against the wall cases in TODO item 8. The existing wall-view tests will need new expectations.

### Implemented (15 December 2026)

- **The floor slide is gone.** The camera stays on a boom of the set distance from the car. Before, it could slide up to 90 m back along the floor for a high ball. Near walls, the camera stays at the boom length from the car (plus the 3 % supersonic pullback).
- **New rig instead of the triangle solve** (`APaddleCar::CalcCamera`):
  - the boom is turned toward the ball, as before;
  - for a level ball it rises about 1.8 m above the car, the same as the car cam;
  - it tilts with the ball's elevation, measured from a point about 70 cm above the car;
  - a ball below that point is followed fully, so the car stays below the ball in the frame;
  - a ball above it is followed only halfway, so a high ball tilts the view up and the car sinks toward the bottom of the screen, or out of it;
  - the tilt eases after the ball over about 0.1 s, while the aim stays exact. A ball nearly overhead otherwise swung the camera at up to 57 m/s at 60 FPS; it's 7 m/s now.
- **The sideways glide stays, but rarely acts.** Straight wall climbs on either side and on the corner no longer glide at all; before, they glided 0.15 rad. It still eases aside on the ceiling, the goal back wall and a wall dribble, where the car would cover the ball.
- **Tests changed:**
  - `Control.BallCamAndPickup` checks that the camera stays on its boom under a high ball. It used to check that the car stays in frame.
  - `Practice.Supersonic`'s overhead case now expects the normal pullback on top of the boom, since there is no slide left for the pullback to give way to.
  - `Camera.WallView` lets the car sink below the frame but never rise above the middle. Only the wall dribble sinks it, by 11 % of the half frame.
  - `Practice.BallHits` starts its two full-speed cases 4 m back. At 200 FPS, a 1.5 m run-up reached the ball before the reset had settled, so the car's speed was never read.
### Camera settings, December 2026

[Official default and Legacy changes](https://www.rocketleague.com/news/patch-notes-v1-74-march-update) and the [published preset table](https://gamer-guides.com/rocket-league/best-camera-settings/) informed the five presets. Modern enables hold-to-track on the keyboard only. The game keeps shake off by default. Camera settings are separate from car physics. [RocketSim](https://github.com/ZealanL/RocketSim) models the simulation and doesn't supply a rendered camera to match against.

- [Rocket Science's camera measurements](https://rocketscience.fyi/know/videos/camera-settings) describe +5° FOV with speed, another +5° at supersonic, +2° pitch at minimum stiffness and a 1.3 s quarter turn at swivel 1.00. The article rounds maximum travel to 100 cm in its prose and gives 114.7 cm in its formula. We use the formula. Full stiffness removes both the distance and pitch changes.
- [Transition speed](https://www.rocketleague.com/news/patch-notes-v1-37) controls the camera switch. The game interpolates along an arc from 0.42 s at 1.00 to a cut at 2.00. That curve, the velocity response, shake, wall clearance and high-ball tracking are local approximations. Exact parity would require matched captures of the same inputs and poses.
- Driving uses momentary right-stick swivel and rear view in both camera modes. SHIFT-01 reads mouse and right-stick input separately for its walking camera.
- [Psyonix's demolition notes](https://www.rocketleague.com/news/patch-notes-v2-43/?lang=en) specify a 0–1 s flight with a 0.75 s default. We use that published range despite a shorter one in the later guide. The flight starts with 1.5 s remaining. Holding 1–4 previews the four positions. [Online spawn selection](https://www.rocketleague.com/news/rocket-league-patch-notes-v270-season-23-live/) is a separate match rule. In our duel the preview reads a copy of the seeded random stream, leaving the spawn decision untouched.
- The previous 460–810 distance scale is disjoint from the new 100–400 cm range. On load, apply 0.48 once and round to the nearest 10 cm. Preserve FOV and dead zone, approximate the old height at 120 cm, and translate the old switch control into transition speed. New profiles use the custom 110° camera at 270 cm with an instant demo transition.

**Ball tracking checks, 16 December 2026.** [The Dignitas camera guide](https://dignitas.gg/articles/rocket-league-understanding-the-cameras) describes automatic tracking around screen centre with the car as the orbit reference. The gameplay test points the car perpendicular to the ball. It checks the view direction, field of view and camera distance after one second at 0, 50 and 100% stiffness, moving at −10%, 0, +10% and +100% speed along the line to the ball. At the softest setting and 270 cm base distance this gives 258.53, 270, 281.47 and 384.70 cm. At full stiffness all four stay at 270 cm. The actual supersonic run also reaches 384.7 cm. The separate supersonic FOV cue still takes 0.2 s.

Two corrections affect play. Moving directly toward the lens now contracts the boom even at low speed. Previously the sign depended on speed. At floor level the boom stops rotating when the camera reaches 40 cm clearance, preserving its length under an overhead ball. Tilt easing now uses an exponential response with a 0.1 s time constant. The approach curve, floor clearance and tilt response are local choices.

**Paddle League measurements on 16 December 2026.** The wall replay measured the following peak camera speeds relative to the car. The ball was unobstructed in both cases at all four rates. Changing transition speed from 1.00 to 2.00 left the right-wall glide identical to six decimal places.

| Render rate | Jump off wall | Goal back |
|---|---:|---:|
| 60 FPS | 5.68 m/s | 3.98 m/s |
| 120 FPS | 6.01 m/s | 4.18 m/s |
| 200 FPS | 6.13 m/s | 4.26 m/s |
| 240 FPS | 6.17 m/s | 4.28 m/s |

The tests use scripted inputs in our game. A direct comparison with reference footage remains open under P11.

One GitHub pull request claims RL's exact ball-cam rules from decompiled game code. Those numbers are unverified and come from decompiled proprietary code, so they are not used here. Tune against video of the game instead.

### Camera motion checks, 18 December 2026

[RocketSim](https://github.com/ZealanL/RocketSim/tree/c2baacb8f4b441dd8505e63c2aeb5a1679b60b02/src) simulates play. The separate [RocketSimVis viewer](https://github.com/ZealanL/RocketSimVis/blob/074a4368f31668ccd651087eebf6a1b459564ad7/src/main.py) calculates its own view. Neither establishes retail camera timing.

We ran the same scripted poses in `PaddleLeague.Control.BallCamAndPickup` before and after the camera changes at 120 FPS, 270 cm distance and 0.40 stiffness. These are measurements of Paddle League only.

| Test | Before | After |
|---|---:|---:|
| Camera yaw at the end of a 90° turn over 0.5 s | 31.84° | 73.55° |
| Camera yaw 0.25 s later | 65.94° | 88.78° |
| Horizontal camera distance at the end of the turn | 264.25 cm | 270 cm |
| Extra distance at full speed perpendicular to the ball | 68.82 cm | 0 cm |
| Eye movement in the frame that the ball crosses from 114 to 116 cm horizontal separation at a 40° bearing | 184.68 cm | 14.14 cm |

Car cam now uses a single heading for position and aim on level ground. The time constant is 0.16 s times (1 − stiffness). In flight, sideways travel steers the view while the car can spin inside it. In both modes, signed speed along the horizontal camera heading controls distance and total speed controls FOV. Ball cam limits the automatic orbit to 360°/s while still aiming at the ball. The turn response and orbit limit are local tuning choices. Check powerslides, aerial recoveries and close passes in Free Play before tuning further.

### Retail ball cam reference, 18 December 2026

Jona's playtest: in RL the ball stays centred left to right, but a small bounce doesn't move the view up or down. The camera tilts only when the ball climbs high or nears the edge of the frame. Our ball cam instead keeps the ball exactly centred.

**Sources.** Three independent community sources describe the retail camera. None comes from Psyonix.
- A dump of the game's classes lists `CameraState_BallCam_TA` with five tuning fields: `RotationRate`, `PitchScale`, `PitchFocusZFactor`, `PitchExtentMin` and `PitchExtentMax` ([RL-dummy-classes2](https://github.com/ghostrider-05/RL-dummy-classes2/blob/HEAD/Src/TAGame/Classes/CameraState_BallCam_TA.uc)).
- The carball project read those fields' values from the game's camera archetypes and disassembled the update script ([camera notes](https://github.com/auoie/carball/blob/HEAD/notes/camera.md), [port](https://github.com/auoie/carball/blob/HEAD/client/src/camera/carballCamera.ts)).
- A telemetry recorder logged the live camera in retail Free Play through BakkesMod ([rl-airroll-trainer telemetry notes](https://github.com/samfrancis44/rl-airroll-trainer/blob/HEAD/tools/telemetry/README.md)).

**The rule, as disassembled.** Ball cam reuses the car-cam distance, FOV and swivel and replaces the rotation:
1. **Focus.** A point `Height` above the car in world space, with no lag.
2. **Direction to the ball** from the focus. The focus rises by |pitch to ball| × 0.005 uu per rotator unit, where 65536 units make 360°. That is about 40 cm at 44°. The direction is then measured again.
3. **Yaw** is the yaw of that direction. There is **no horizontal dead zone**: the target always points straight at the ball.
4. **Pitch** blends from the player's Angle toward the ball's pitch: `lerp(Angle, BallPitch, 0.8 × clamp((|BallPitch| − 22.0°) / 22.0°, 0, 1))`. `PitchExtentMin` 4000 and `PitchExtentMax` 8000 rotator units give 22.0° and 43.9°. Below 22° of elevation the camera holds the Angle setting, which is the vertical dead zone Jona saw. From 22° to 44° the follow share ramps up, and above 44° it follows 80% of the ball's pitch.
5. **Smoothing.** The camera rotation eases toward that target as a whole rotator at `RotationRate` 8.59/s, with `1 − e^(−8.59·dt)` per frame. The time constant is 0.12 s. A fast sideways ball runs off centre briefly and the view catches up. That lag is the horizontal "leeway", not a dead zone. A clone measured 0.1 s for the same effect ([advanced-car-soccer](https://github.com/charliedayfockens-hue/advanced-car-soccer/blob/HEAD/js/camera.js)).
6. **Placement.** The camera sits at `Focus − Direction × Distance` and looks along the smoothed rotation through the focus, not at the ball. With the ball under 22°, the ball sits above or below the centre line by its own elevation. Ball cam has no roll and no focus lag.

**Check against telemetry.** On flat ground with a level ball, retail pitch was −2.9993° with Angle −3, while the direction to the ball was about −0.08°. This confirms the dead zone. In a raised-ball capture, binned pitch toward the ball from car plus height read 3.4°, 14.8°, 24.4°, 35.2° and 45.0°. Retail camera pitch read −3.0°, −2.8°, −1.9°, −0.1° and 6.1°. The rule above predicts about −3, −3, −0.6, +15 and +35 for those bins, so retail tilts far less above 30°. Two explanations fit and neither is confirmed. The ball's pitch may be measured from the camera rather than the focus: from 270 cm farther back a close ball looks much lower. Or the moving, history-dependent bins understate the tilt. The same capture saw slightly negative pitch with the ball nearly overhead.

**Conclusion.** Build the disassembled structure: focus without lag, yaw straight at the ball, Angle held under a dead zone, a partial follow above it, and one smoothed rotation. Keep the five constants in one place. Calibrate the follow against the telemetry bins first. Target pitch should stay within about 2° of Angle until the ball is roughly 30° above the focus, then rise slowly. Settle the open point with Jona's clips.

**Built, 19 December 2026.** `CalcCamera` follows this rule, with the five constants together at the top of `PaddleCar.cpp`. The ball's pitch is measured from last frame's lens. For balls 400 to 3000 cm away, that holds the target within 2° of Angle up to the 35° bin (−0.1° at 800 cm, as in retail) and then rises. Measured from the focus, the 35° bin already rose to +9° to +14°. Neither model reproduces every bin, because the telemetry bins mix distances. The existing glide still clears walls and the car body. It now turns the lens around the focus, and the view turns with it, so the ball keeps its place on screen.

**Car cam figures from the same sources** that bear on other playtest items:
- **Air and ground blend.** The ground view fades in at 2/s and out at 4/s, with "on ground" excluding an active jump. A wave dash's short hop moves the blend by about a tenth instead of switching views. Since 19 December both our cameras use this one weight. Its air target also stays near 1 while the car is within 15 cm of the surface it left, for 0.15 s. Without that, a 0.12 s wall dash still dropped our wall view halfway.
- **Ground turn rate.** The view turns at 13.39/s × lerp(1, 3.427, stiffness). At stiffness 0.40 that is 26.4/s, a 38 ms time constant. Ours is 0.16 s × (1 − 0.40) = 96 ms, so car cam trailed a turn about 2.5 times longer. Since 19 December it uses the retail rate.
- **Controller dead zone.** The retail profile default is 0.20. Ours was 40%; new profiles use 20% since 19 December.

## 3. Sound effects don't sound nice

### Why

All game audio is **synthesised at runtime** in one `USynthComponent` (`PaddleAudio.cpp`): the engine, boost, hits, jumps and menu ambience are built from oscillators and filtered noise. Procedural synthesis rarely sounds natural without a lot of sound-design work. Commercial games, RL included, use designed, recorded samples. Psyonix's Mike Ault made RL's music and sound design and gave a GDC 2018 talk on it ("The Audio Journey of Rocket League"). It's on GDC Vault and worth watching for approach, not for assets.

### How to get nice sound

- **Use recorded samples, never RL's own.** Good royalty-free sources:
  - **Sonniss GDC bundles:** free, royalty-free and commercial use. Recent licences forbid AI training. Check each bundle's licence.
  - **Freesound:** prefer CC0, and check each file.
  - **Kenney:** CC0.
  - **Paid libraries.**
  - **Your own recordings:** a football or basketball kick for hits, a real or RC car for the engine.
- **Ball hits:** three or four intensity layers (soft, medium, hard, very hard) chosen by impulse. Several variations per layer, random pitch ±5 % and volume ±2 dB, plus a short high "crack" layer for hard hits. Wall and floor bounces get their own set. Limit how many can play at once (concurrency).
- **Engine:** two or three looped recordings (idle, mid, high RPM), crossfaded and pitched by speed. Separate "on throttle" and "off throttle" layers. Add boost as its own loop with start and stop tails, and a supersonic layer.
- **Space and mix:**
  - 3D position and distance fade for the bot's car, the ball and impacts;
  - a stadium reverb send;
  - a master submix with a compressor and limiter;
  - ducking, so big hits and goals cut through the engine.
- **Tools in UE 5.9:**
  - MetaSounds for sample playback, crossfades by speed, random variation and layer selection;
  - Sound Attenuation and Concurrency assets;
  - Submix effects for reverb, compression and limiting.

  The current synth can stay as a fallback, or for UI blips.

### Implemented (15 December 2026): what the synth can do without samples

Recorded samples are still the real fix. Choosing a library and its licence is Jona's call, and downloading needs his OK. These changes improve the mix in the meantime (`PaddleAudio.cpp`):

- **Hit variation:** each car hit is pitched up to 5 % either way and 2 dB louder or quieter, so repeats don't sound identical.
- **Crack layer:** hard hits (above 55 % strength) add a 30 ms bright crack over the thump.
- **Ball bounces off the floor, walls and ceiling are audible now.** Before, they were silent. Each bounce is a duller knock than a car hit, scaled by impact and halved in level 25 m away. `APaddleBall::BeginStep` detects a velocity change above 2.5 m/s with no car near, at most once every 0.08 s.
- **Ducking:** the engine dips by up to 40 % under a hard hit and 35 % under the goal fanfare, and recovers over about half a second.
- **Hall echo:** a small Schroeder reverb (four damped delays of 50–69 ms, two allpasses, 1.3 s tail) on hits, bounces and the goal, never on the engine.
- **Preview:** `-HitPreview` renders `Saved/Hits.wav`. Segment peaks are:

  | Sound | Peak |
  |---|---|
  | Cruise | 0.10 |
  | Soft hit | 0.20 |
  | Medium hit | 0.36 |
  | Hard hit | 0.60 |
  | Soft bounce | 0.14 |
  | Firm bounce | 0.27 |
  | Goal | 0.36 |

  Nothing clips.
- **Still open:** the bot's car is not positioned in 3D (its hits play at 45 % volume), and there are no sample layers.

## 4. Car gets stuck on its side or balanced on its wheels

### What RL does (RocketSim `Car.cpp`)

- **The only collision shape is a box** (Octane 120.5 × 86.7 × 38.7, raised 20.8 so the centre of mass sits near its bottom). **Wheels are raycasts**, with no wheel collision.
- **Auto-roll:** while **throttle is held** and **1–3 wheels** touch, or the body touches the world, RL rolls and pitches the car towards the surface. The torque fades as the car lines up. It also pushes the car into the surface with a force of 100 uu/s² × mass.
- **Auto-flip:** a fresh **jump press** with the body on a floor-like surface (normal z > 0.707) and **roll > 2.8 rad (160°)**, meaning upside down. It gives an impulse along the car's −up and spins the car around its forward axis for 0.4 × roll/π s.
- **Sticky force:** while any wheel touches, it pulls the car along the contact normal into the surface: 0.5 g, plus up to 1 g more when throttling or moving.
- **No extra angular damping.**

### What we do (`APaddleCar::StepBodyContact`, `StepPhysics`, `FindGroundNormal`)

- The box and raycast wheels already match RL. The turn-over on the roof already mirrors auto-flip: 0.4 s scaled by roll, a 50 rad/s² spin and a 300 cm/s push.
- **A wheel only counts if its ray hits a surface within about 57° of the car's up** (`dot > 0.55`). A car tilted more than that has no wheel contact. RL counts any wheel contact for auto-roll.
- **On the side with no throttle we damp the roll** (`-Forward.Dot(W) * 40`, "a sliding flank resists rolling"). This actively holds the car in a side pose instead of letting gravity tip it onto the wheels or the roof.
- **Our "throttle tips it over" only applies when the side faces the surface** (|Side| > 0.45). It applies a fixed roll rate, not RL's alignment torque, and there is no pitch correction. A car resting on its nose, tail, or one front wheel plus a corner of the box gets no help.
- **Chassis angular damping is 0.45.** RL has none. It slows the natural tip-over too.
- **No help at all with only 1–3 wheels touching.** Balanced on two wheels against a box edge, the car is "grounded" by our rules (`JumpState` stays Grounded) and gets the normal driving torques. Those can keep it balanced.

### Recommendation

1. Implement RL-style auto-roll: with throttle held and 1–3 wheels or a body contact, apply RL's alignment torque on both roll and pitch, plus a push into the surface. Count wheel contacts without the 57° filter for this purpose.
2. Remove the no-throttle roll damping on the side, and test lowering chassis angular damping towards RL's 0.
3. Add a sticky force while wheels touch (0.5 g, up to 1.5 g with throttle or speed) and compare it with our current adhesion and support.
4. Build a reproduction first: place the car on its side, on its nose, and balanced on two wheels, on the floor, the bank and against the goal frame. Assert that it reaches its wheels or roof within about 1.5 s with throttle, and can always auto-flip from the roof with jump. Jona, a screenshot of a stuck pose would help pin the exact case.

### Implemented (15 December 2026)

`PaddleLeague.Practice.StuckRecovery` drops the car in 13 poses (both sides, tilted 60° and 70°, side plus nose, nose, tail, nose down 60°, roof, roof tilted, and three side poses on the bank). It tries each with no input, throttle, reverse and a jump press.

| Pose | Before (throttle) | After (throttle / reverse) | No input, before → after |
|---|---|---|---|
| Either side | 0.35 s | 0.24 / 0.25 s | stuck → tips over in 0.87 s |
| Side and nose | 0.34 s | 0.24 / 0.24 s | stuck → 0.92 s |
| Nose | 2.09 s | 0.36 / 0.35 s | 1.13 s (falls over) |
| Tail | 0.43 s | 0.25 / 0.31 s | stays balanced on the tail |
| Roof | 0.65 s | 0.66 / 0.68 s | stays (jump flips it in 0.68 s) |
| Side on the bank | not tested | lands on its wheels by itself | |

- **Auto-roll:** while throttle or reverse is held and the body rests on a surface, the car rolls and pitches toward that surface. Each part fades as it lines up, and the car is pressed into the surface at 100 uu/s² (×1.5 for our scale). This replaces the old fixed roll rate, which only helped with the side down. Reverse now also turns the car off its roof.
- **The no-throttle roll damping is gone**, so a car on its side tips onto its wheels by itself, as in RL.
- **Not changed:** the 57° wheel filter, the sticky force and the chassis angular damping. Partial wheel contact already counts as grounded, where the tilt correction aligns the car to the surface. Our adhesion (420 cm/s² plus the support term) is already close to RL's 0.5 g sticky force at our scale. Lowering the angular damping would change air control, which already matches.
- **Side effects:** a car sliding on its side now tips onto its wheels and rolls on instead of grinding to a stop (`PaddleLeague.Practice.Chassis` checks this now). The bot-vs-bot match scored its first goal at 140 s instead of 57 s, so `PaddleLeague.Duel.RepeatableMatch` now uses a 180 s clock.
- The bank poses all landed on their wheels during the drop, so the bank isn't a trap in these spots. Jona, if you see the car stuck again, a screenshot of the pose would show the case these tests miss.

## Suggested order

1. **Ball hits.** Biggest feel change, self-contained, easy to measure.
2. **Car recovery.** Small and testable.
3. **Ball cam.** Needs Jona's feedback in play, and his ball-cam remarks.
4. **Sound.** Mostly asset work: choosing samples, then wiring them up in MetaSounds.

## Sources

- RocketSim constants: <https://github.com/ZealanL/RocketSim> (`src/RLConst.h`, `src/Sim/Car/Car.cpp`, `src/Sim/Car/CarConfig/CarConfig.cpp`)
- Samuel Mish, ball collision notes: <https://samuelpmish.github.io/rocket_league/ball_simulation_3>
- RLGym game values: <https://rlgym.org/Cheatsheets/game_values>
- Epic Games help, RL camera settings: <https://www.epicgames.com/help/en-US/c-Category_RocketLeague/c-7261959845275/a000084077>
- Camera guides: <https://dignitas.gg/articles/rocket-league-understanding-the-cameras>, <https://www.esports.net/wiki/guides/best-camera-setting-rocket-league/>
- Transparent arena cage note: <https://discourse.threejs.org/t/of-cars-and-balls/92067>
- GDC 2018, "The Audio Journey of Rocket League": <https://gdcvault.com/play/1025265/The-Audio-Journey-of-Rocket>
- Sonniss GDC bundle coverage: <https://gamefromscratch.com/?p=28664>, <https://bedroomproducersblog.com/2026/03/16/sonniss-gdc-2026-bundle/>

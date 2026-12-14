# Paddle League to-do

Reference values come from RocketSim, an open-source simulator of the reference game ([RLConst.h](https://github.com/ZealanL/RocketSim/blob/main/src/RLConst.h), [Car.cpp](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/Car.cpp), [CarConfig.cpp](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/CarConfig/CarConfig.cpp)), and from the [RLGym game values](https://rlgym.org/Cheatsheets/game_values). We follow its proportions and mechanics so skills transfer. Field shape, boost pad layout and visuals stay our own.

## Playtest feedback

### 1. One world scale

Speed and gravity already run at about 1.5× the reference game's values (gravity 980 vs 650, top speed 3600 vs 2300). The car is 2.1× the reference car, so it is too big for its own speed and the field and ball feel small. Everything moves to one scale, **S = 1.5**, in cm:

| | Reference | × 1.5 (new) | Now |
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

- Speeds, jump strength, boost and gravity stay as they are.
- The camera distance and height shrink with the car, so the car looks the same on screen. The field, ball and goal look bigger.
- Ball mass is 1/6 of the car's mass, as in the reference game. Check ours and match it.
- Retune the bot and the tests for the bigger field.

### 2. Car

- [ ] **Single box hitbox, Octane-like.** Replace the chassis box and roof box with one box of 181 × 130 × 58 cm. Its centre sits 21 cm in front of and 31 cm above the car's centre of mass (reference offset 13.9 / 0 / 20.8). At rest the centre of mass is about 26 cm above the floor. Rebuild the visual body to fit the box, but keep it our own design. The visible body never collides.
- [ ] **Physical flips matching the reference game exactly.**
  - A flip starts with the same jump-off speed as now (500 × speed scale, with the reference game's forward, side and backward limits).
  - For 0.65 s it applies a constant spin of 260 rad/s² for roll and 224 rad/s² for pitch, through the car's inertia. Rotation is capped at 5.5 rad/s.
  - Falling speed is damped by 35% per 1/120 s step between 0.15 s and 0.65 s while falling, and always before 0.21 s.
  - Pitch air control stays locked until 0.95 s.
  - Replaces the current scripted pulse (`FlipDuration`, `FlipPulse`, `FlipTorque`).
- [ ] **Flip cancel (speed flip, half flip).** While flipping, holding the stick against the flip's pitch direction scales only the pitch part of the spin by (1 − |stick|). The roll part always continues. A straight front or back flip stops completely. A diagonal flip keeps its barrel roll, so the speed flip and diagonal back-flip cancels work as in the reference game.
- [ ] **Turn over from the roof.**
  - When the car lies on its roof (on a surface less than 45° from flat, rolled more than 160°), pressing jump or holding accelerate starts a turn-over.
  - The turn-over pushes the car 300 cm/s away from the surface. It spins the car round its length at 50 rad/s² towards the nearer side, for 0.4 s × (roll ÷ 180°).
  - Air control, jumps and flips are disabled during the turn-over.
  - On its side, accelerate also gently rolls the car back onto its wheels, as in the reference game.
- [ ] **Friction when lying on the side or roof.** Sliding on any part other than the wheels slows the car to a stop. Target: a car at 1500 cm/s stops within about 2 s. Tune with a test.

### 3. Arena

- [ ] **Bigger field.** Use the sizes in the table. Keep our own field shape and style.
- [ ] **Ramps at the back of the goal.** The goal floor curves up into the back wall and the back wall curves into the goal roof. A car that drives in at speed rides up and around and comes back onto the field keeping its speed.
- [ ] **Boost pads.**
  - Our own layout with the reference game's mix: 6 big pads (100 boost, back after 10 s) in the four corners and at both midfield sides, and 28 small pads (12 boost, back after 4 s) along the main lanes and in front of each goal.
  - Pickup radius: 312 cm for big pads and 216 cm for small pads.

### 4. Camera

- [ ] **Ball cam locked on the ball.** The camera always aims straight at the ball, with the car in the lower half of the screen, even for very fast balls. The existing stiffness setting only smooths switching ball cam on and off.

### 5. Settings

- [ ] **Frame rate limit.** Options: 30, 60, 120, 144, 165, 240, 360, match monitor refresh, uncapped.
- [ ] **VSync** on/off.
- [ ] **Lower limit in menus and in the background.** Cap the frame rate (for example at 60) in menus and when the window isn't focused.
- [ ] **FPS display.** A toggle that shows the current frame rate in a corner of the screen.

## Later

- [ ] **Visual overhaul.** Boost pads and other visuals look very simple. Do this together in a separate pass.

## Open from fixed-rate physics

- [ ] **Natural wall-aerial test.** The wall-aerial test places the ball at a fixed spot when the car jumps, so it passes the same way every time. Now that physics no longer depends on frame rate, try the original version without the placed ball. Keep it if it passes at every frame rate.
- [ ] **Matches that repeat exactly.** Goals, kickoffs and respawns are still decided outside the physics step. On a busy PC, two five-minute matches can therefore end differently. Move those rules into the step. Only needed for replays or online play.
- [ ] **Lower on-screen delay (optional).** The screen trails the simulation by about 17 ms. If steering ever feels sluggish, try `p.AsyncInterpolationMultiplier 1`. It halves the delay but may look less smooth.

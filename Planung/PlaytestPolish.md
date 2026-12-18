# Playtest polish and controller support

**16 December 2026 · Implemented in Windows Development 0.7.1 · Initial online playtest complete**

The host reported a successful private internet match. The guest described good ball hits and one car glitch during a quick double jump or flip at about 50 ms ping. The precise sequence and cause are unconfirmed. Repeat quick jumps on both PCs with the updated input handling, then swap hosts.

### 0.7.2 guest input checks

The Windows editor passed 67 automation tests. Two standalone processes on the same PC ran the following private loopback tests at 50 ms simulated round trip. Each guest pressed jump twice about 65 ms apart. Both peers registered the requested move. The final column compares the guest position with the most recent host update two seconds after launch. It does not measure the largest correction during the move.

| Map | Guest input and network conditions | Position difference |
|---|---|---|
| Standard | Forward flip | 3.1 cm |
| Raised Goals | Neutral double jump, 6 ms jitter, later reconnect | 0.7 cm |
| Reshuffle | Forward flip, all seven packets during the two presses dropped | 5.4 cm |

These runs exercise the input and prediction path. A second internet playtest is still needed to check the guest's camera and car motion during the flip.

The seven changes below are in the build. Checkboxes track acceptance, including hands-on checks. Use identical builds on both machines because the host and guest simulate the same court. Testing with physical PlayStation controllers and input translation software remains open.

| Phase | Playtest item | Priority | Effort |
|---|---|---|---|
| 1 · Menus | 5. Remove the main menu hints | Low | Very low |
| 1 · Menus | 6. Use Esc for the menu | High | Low |
| 2 · Input | 1. Enable keyboard remapping | High | Medium |
| 2 · Input | 2. Support PS4 and PS5 controllers on Windows | High | Medium–high |
| 3 · Audio | 3. Add basic volume controls | Medium | Low–medium |
| 4 · Court | 7. Smooth the ramps beside the posts | High | Medium |
| 4 · Court | 4. Round the raised goals | Medium | Medium |

## Implementation and verification

- The [controls guide](../README.md#controls) covers the input selector, sharing a key, Esc behaviour and the four local volume sliders. The editor keeps F1 as a fallback in Play In Editor.
- Windows uses [SDL 3.4.22](../ThirdParty/SDL3/README.md) for PlayStation and keeps Unreal XInput for Xbox. A detected Xbox pad, including a virtual one, takes priority for the single local player. The test machine had no physical PlayStation pad to compare backends.
- Standard banks taper over the last 520 cm. The new ray checks verify clearance at the former cap, the slope halfway along the taper and the original radius beyond it. A driving test crosses the former obstruction at all four posts at 2,000 cm/s and checks height, progress and orientation. Raised goals use a 128 cm corner radius for the frame and scoring bounds.
- `PaddleLeague.Settings.KeyboardAndAudio` exercises rebinding, driving, jump press and hold, settings persistence and reset. `PaddleLeague.Practice.PlayStationInput` opens virtual PS4 and PS5 devices through the staged runtime, enters Settings with Options, stick and Cross, then disconnects each device.
- All 62 tests passed in the rebuilt Windows package with controller input enabled. An earlier run of `PaddleLeague.Duel.RepeatableMatch` failed while LAN checks were running. It passed in isolation and in both subsequent full runs.
- Rendered checks covered the menu, the standard bank profile and both layouts in all three court styles. Packaged two-process tests passed on Standard over LAN and Raised Goals over private loopback, including reconnect. Hardware input, listening checks and the remaining hands-on scenarios are still open.

## Phase 1 · Menus

- [ ] **5. Remove the main menu hints.** In [SPaddleControlsMenu.cpp](../Source/PaddleLeague/Private/SPaddleControlsMenu.cpp), remove the Enter / Select and Drag / Orbit row, its controller equivalents and the divider. Leave the space clear. Check both device modes, then confirm that Enter, mouse clicks, dragging and right-stick orbit still work. Keep the lobby and Free Play guides.

- [ ] **6. Make Esc the default menu key.** [PaddlePlayerController.cpp](../Source/PaddleLeague/Private/PaddlePlayerController.cpp) previously opened the menu on F1. The original reason is undocumented. Verify that the innermost active screen handles Esc first so one press performs one action.

| Current screen | Expected Esc behaviour |
|---|---|
| Free Play or bot match | Open the existing offline pause or settings screen and pause play |
| Live multiplayer match | Open local settings while the match and clock continue for both players |
| Pause or settings | Resume from pause, or return from settings to the previous screen |
| Binding capture or leave confirmation | Cancel the pending action without changing the binding or leaving |
| Garage, online flow or lobby | Preserve Back, discard preview and lobby focus behaviour where applicable |
| Main menu root | Ask for quit confirmation with the safe choice focused |

Keep Menu / Options on controllers. The [README](../README.md) lists the updated prompts. Verify in a packaged build and in the editor. Retain an editor-only fallback if the editor intercepts Esc.

## Phase 2 · Input

- [ ] **1. Enable keyboard remapping.** Binding capture and validation previously accepted only gamepad keys. Keyboard defaults live in [DefaultInput.ini](../Config/DefaultInput.ini), and [PaddleCar.cpp](../Source/PaddleLeague/Private/PaddleCar.cpp) reads named axes and actions.

  - Check the Main and Backup slots on Driving and Aerial & camera, with the table switching between keyboard and controller. Save each device independently. Load keyboard defaults for older profiles and preserve their controller mappings and preferences.
  - Apply assignments immediately to gameplay and hints. Keep alternate arrow keys visible and editable. Update jump press and hold together, and test camera press and release.
  - Support clear, restore and Esc to cancel. Preserve intentional overlaps such as W for acceleration and pitch. Warn about conflicting assignments in the same context and protect menu keys. Check collisions with Free Play shortcuts.
  - Extend `PaddleLeague.Practice.ControllerBindings`. Remap every action, verify the old key stops affecting that action, restart, restore defaults and repeat with an older save. Exercise Free Play, a bot duel and both multiplayer roles.

- [ ] **2. Support DualShock 4 and DualSense on Windows.** Record the controller model, connection type and any input translation software. Check device detection and Unreal button and axis events if a device fails.

  - Verify the SDL3 path with translation software disabled. Then check for double input when a mapper exposes a virtual Xbox controller.
  - Verify each of DualShock 4, DualSense and Xbox over USB and Bluetooth in a packaged build. Launch with the pad attached, connect during play, unplug while steering and reconnect. Repeat with any controller translation software enabled to check for duplicate input.
  - Check menus, Options, sticks, analog triggers, dead zones, remapping and device-specific prompts. Confirm one press produces one action and disconnecting releases held controls. Leave haptics, touchpad gestures and adaptive triggers for later.

## Phase 3 · Audio

- [ ] **3. Add four volume sliders.** Add an Audio tab with Master, Engine, Sound effects and Ambience. Use 0–100% with 100% matching the current mix. In [PaddleAudio.cpp](../Source/PaddleLeague/Private/PaddleAudio.cpp), apply Master to both gameplay and the separate menu ambience. Group boost, jumps, ball impacts and goals under Sound effects. Keep crowd and wind under Ambience.

  Apply changes immediately, save locally and support Restore defaults. Extend `PaddleLeague.Practice.CourtAudio` to check mute, independent levels and the default mix. Listen for clicks while adjusting sliders. Verify settings after restart and confirm that muting the host leaves guest audio unchanged.

## Phase 4 · Court geometry

- [ ] **7. Smooth the ramps beside standard goals.** The old [BankMesh](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp) ended in a flat cap beside each post. Compare the same approach in both builds and record speed, angle and wheel contact if the car still trips.

  Taper the protruding end into the floor and post with a smooth transition. Use the same surface for rendering and collision, and follow it with the bank markings. Keep the rest of the wall curve, suspension and tyre behaviour unchanged. Preserve the continuous bank below raised goals.

  Extend `PaddleLeague.Practice.ArenaRampsAndGoals`. Drive across each post from both directions, parallel and diagonally, in reverse, powersliding and at full speed. Check for sudden hops, spins or loss of contact. Roll the ball across the join and drive up the adjacent wall to check for seams.

- [ ] **4. Round all four raised goal corners.** Adapt the standard goal’s curved shoulders in [GoalFrame](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp). Start with a 128 cm radius. Keep the overall width, height, elevation, depth and scoring plane. Rounding reduces the opening near each corner, so review the radius in play.

  Carry the curves through the illuminated trim, interior and collision mesh. Use the same opening shape in [IsBallScored](../Source/PaddleLeague/Private/PaddleGameMode.cpp). Extend `PaddleLeague.Practice.RaisedGoals` with shots just inside and outside every arc at both ends. Check clean rebounds, no invisible barriers and exactly one score per valid shot. Verify standard goal scoring is unchanged.

## Before the next playtest

- [ ] Check older saves, new profiles and restored defaults against the [controls guide](../README.md#controls), including Garage navigation.
- [ ] Verify a packaged Windows build using real keyboards and controllers. Record the build, controller model, connection type and any failed steps. Synthetic input alone cannot confirm hardware support.
- [ ] Compare frame times with the previous build on both layouts in Stadium, Alpine Dusk and Classic.
- [ ] Repeat the [two-player LAN checks](../Tools/TestLan.ps1) on separate PCs and play a private online match with matching builds. Verify host and guest agree on rebounds and scores, the clock keeps running through local settings, and reconnecting preserves local preferences.

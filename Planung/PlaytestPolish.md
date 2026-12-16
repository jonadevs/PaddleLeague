# Playtest polish and controller support

**16 December 2026 · Planning only · All seven items open**

Multiplayer worked well in the playtest. Preserve that baseline, the current driving physics and existing player saves. The priorities, effort estimates and proposed defaults below guide the next implementation pass. Check off each item after its acceptance tests pass.

| Phase | Playtest item | Priority | Effort |
|---|---|---|---|
| 1 · Menus | 5. Remove the main menu hints | Low | Very low |
| 1 · Menus | 6. Use Esc for the menu | High | Low |
| 2 · Input | 1. Enable keyboard remapping | High | Medium |
| 2 · Input | 2. Support PS4 and PS5 controllers on Windows | High | Medium–high |
| 3 · Audio | 3. Add basic volume controls | Medium | Low–medium |
| 4 · Court | 7. Smooth the ramps beside the posts | High | Medium |
| 4 · Court | 4. Round the raised goals | Medium | Medium |

Start the physical controller checks early. Their results determine which Windows input integration to use. Keep the two court changes separately testable so a change in rebounds can be traced to one layout.

## Phase 1 · Menus

- [ ] **5. Remove the main menu hints.** In [SPaddleControlsMenu.cpp](../Source/PaddleLeague/Private/SPaddleControlsMenu.cpp), remove the Enter / Select and Drag / Orbit row, its controller equivalents and the divider. Leave the space clear. Check both device modes, then confirm that Enter, mouse clicks, dragging and right-stick orbit still work. Keep the lobby and Free Play guides.

- [ ] **6. Make Esc the default menu key.** [PaddlePlayerController.cpp](../Source/PaddleLeague/Private/PaddlePlayerController.cpp) explicitly opens the menu on F1. The original reason is undocumented. Esc already handles several Back and Cancel actions. Give the innermost active screen first use of Esc so one press performs one action.

| Current screen | Proposed Esc behaviour |
|---|---|
| Free Play or bot match | Open the existing offline pause or settings screen and pause play |
| Live multiplayer match | Open local settings while the match and clock continue for both players |
| Pause or settings | Resume from pause, or return from settings to the previous screen |
| Binding capture or leave confirmation | Cancel the pending action without changing the binding or leaving |
| Garage, online flow or lobby | Preserve Back, discard preview and lobby focus behaviour where applicable |
| Main menu root | Ask for quit confirmation with the safe choice focused |

Keep Menu / Options on controllers. Update player prompts, the [README](../README.md) and automated F1 inputs. Verify in a packaged build and in the editor. Retain an editor-only fallback if the editor intercepts Esc.

## Phase 2 · Input

- [ ] **1. Enable keyboard remapping.** Binding capture and validation currently accept only gamepad keys. Keyboard defaults live in [DefaultInput.ini](../Config/DefaultInput.ini), and [PaddleCar.cpp](../Source/PaddleLeague/Private/PaddleCar.cpp) reads named axes and actions.

  - Offer Keyboard and Controller selectors on Driving and Aerial & camera. Save each device independently. Load keyboard defaults for older profiles and preserve their controller mappings and preferences.
  - Apply assignments immediately to gameplay and hints. Keep alternate arrow keys visible and editable. Update jump press and hold together, and test camera press and release.
  - Support clear, restore and Esc to cancel. Preserve intentional overlaps such as W for acceleration and pitch. Warn about conflicting assignments in the same context and protect menu keys. Check collisions with Free Play shortcuts.
  - Extend `PaddleLeague.Practice.ControllerBindings`. Remap every action, verify the old key stops affecting that action, restart, restore defaults and repeat with an older save. Exercise Free Play, a bot duel and both multiplayer roles.

- [ ] **2. Support DualShock 4 and DualSense on Windows.** The current build loads XInput. The point where PlayStation input is lost still needs hardware confirmation. Check device detection and Unreal button and axis events before changing gameplay mappings.

  - Test Unreal GameInput first. Evaluate an SDL3 integration if the packaged build cannot reliably handle both models. Route inputs through the existing gamepad controls and avoid processing one physical press twice.
  - Verify each of DualShock 4, DualSense and Xbox over USB and Bluetooth in a packaged build. Launch with the pad attached, connect during play, unplug while steering and reconnect. Repeat with any controller translation software enabled to check for duplicate input.
  - Check menus, Options, sticks, analog triggers, dead zones, remapping and device-specific prompts. Confirm one press produces one action and disconnecting releases held controls. Leave haptics, touchpad gestures and adaptive triggers for later.

## Phase 3 · Audio

- [ ] **3. Add four volume sliders.** Add an Audio tab with Master, Engine, Sound effects and Ambience. Use 0–100% with 100% matching the current mix. In [PaddleAudio.cpp](../Source/PaddleLeague/Private/PaddleAudio.cpp), apply Master to both gameplay and the separate menu ambience. Group boost, jumps, ball impacts and goals under Sound effects. Keep crowd and wind under Ambience.

  Apply changes immediately, save locally and support Restore defaults. Extend `PaddleLeague.Practice.CourtAudio` to check mute, independent levels and the default mix. Listen for clicks while adjusting sliders. Verify settings after restart and confirm that muting the host leaves guest audio unchanged.

## Phase 4 · Court geometry

- [ ] **7. Smooth the ramps beside standard goals.** The floor bank ends in a flat cap beside each post in [BankMesh](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp). Reproduce the reported trip and record the approach speed, angle and wheel contact before changing the mesh. The cap is the leading suspect.

  Taper the protruding end into the floor and post with a smooth transition. Use the same surface for rendering and collision, and follow it with the bank markings. Keep the rest of the wall curve, suspension and tyre behaviour unchanged. Preserve the continuous bank below raised goals.

  Extend `PaddleLeague.Practice.ArenaRampsAndGoals`. Drive across each post from both directions, parallel and diagonally, in reverse, powersliding and at full speed. Check for sudden hops, spins or loss of contact. Roll the ball across the join and drive up the adjacent wall to check for seams.

- [ ] **4. Round all four raised goal corners.** Adapt the standard goal’s curved shoulders in [GoalFrame](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp). Start with a 128 cm radius. Keep the overall width, height, elevation, depth and scoring plane. Rounding reduces the opening near each corner, so review the radius in play.

  Carry the curves through the illuminated trim, interior and collision mesh. Use the same opening shape in [IsBallScored](../Source/PaddleLeague/Private/PaddleGameMode.cpp). Extend `PaddleLeague.Practice.RaisedGoals` with shots just inside and outside every arc at both ends. Check clean rebounds, no invisible barriers and exactly one score per valid shot. Verify standard goal scoring is unchanged.

## Before the next playtest

- [ ] Run the [project validation and automation suite](../README.md), including Garage navigation and the tests above. Check older saves, new profiles and restored defaults.
- [ ] Verify a packaged Windows build using real keyboards and controllers. Record the build, controller model, connection type and any failed steps. Synthetic input alone cannot confirm hardware support.
- [ ] Check both layouts in Stadium, Alpine Dusk and Classic. Compare frame times with the previous build.
- [ ] Run [two-player LAN checks](../Tools/TestLan.ps1) and a private online match with matching builds. Verify host and guest agree on rebounds and scores, the clock keeps running through local settings, and reconnecting preserves local preferences.

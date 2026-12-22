# Paddle League backlog

[Open work](#open-work) · [Tests still needed](#tests-still-needed) · [Future ideas](#future-ideas)

Reviewed for the 0.17 [lobby warm-up](README.md#lobby-warm-up) and the [0.16.3 multiplayer handoff](Planung/MultiplayerRoadmap.md#handoff-for-0163) with [SHIFT-01 multiplayer](README.md#shift-01) and [Team Awareness](README.md#team-awareness). The checks below cover remaining playtests and measurements. Future ideas are proposals.

## Open work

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

### Championship

- [ ] Give the Career save the checksum header that [championship seasons](README.md#championship) have. Home rejects a missing Unreal save tag and preserves the unreadable file, but corruption inside a correctly tagged file could still stop startup. Keep existing careers readable.
- [ ] Balance the rivals on Rookie, Amateur and All-Star. `PaddleLeague.Championship.Strength` plays them against a plain bot. On Pro the order fits the table, from Apex down to Juno. On the other levels it does not yet: Blitz won every Amateur match and Vortex none. Bot matches swing widely, so check changes with a person too.

## Tests still needed

### Multiplayer

- [ ] Play the [lobby warm-up](README.md#lobby-warm-up) on four PCs over Epic. Start alone in a standard-boost 2v2 room, score, then have three friends join one at a time while the others drive. Switch teams and court, go back to the lobby panel and return, and ready up from the pitch. Have one guest skip the intro. Check for a single kickoff at 0–0 with the full clock, standard boost and correct roles on every PC. Repeat with **Warm-up → Off**.
- [ ] Pull the network cable of one of the four PCs in the warm-up, in the running match and in a series break. The guest should return to the warm-up, to the paused score and to the series. Try a 0.16.3 guest against a 0.17.0 host and check the version message.
- [ ] Try the warm-up panel with physical Xbox and PlayStation controllers. Check the View / Create and Menu / Options prompts, ready up while driving, and repeat with those buttons bound to a driving control. Watch the ball and the other cars for jumps when a friend joins or a goal resets the ball at a real 50 to 150 ms ping.
- [ ] Playtest [team awareness](README.md#team-awareness) with four PCs over Epic. Swap sides and reconnect, compare teammate boost and respawn timing, and check off-screen arrows in rear view and ball cam. Try mirrored kickoffs and idle-driver coverage with bots. Verify each Video toggle on a packaged build and send a pass request with Xbox and PlayStation controllers, including a remapped B or Circle.
- [ ] Score as host and guest with replays on and off. Both drivers should be able to steer, jump and boost during the celebration. Check the clock and score stay fixed, replay and countdown lock controls, and both drivers regain control at kickoff. Investigate any lock that persists into live play.
- [ ] Check nametags in 1v1, 1v2 and 2v2, including bot teammates. Each name should stay fixed above its car without jumping, fade while the ball passes in front of that car and stay solid when the ball is behind it. Drive under the scoreboard and goal banner and along the screen edges: names should fade under the panels and only slide to stay on screen.
- [ ] In a private online match on two PCs, listen as host and as guest to the other car. Its engine should follow its speed and throttle, boost should start with a puff, and jumps, dodges and landings should play once each, with no doubled sounds after a lag spike. Try 2v2 to hear three other cars at once.
- [ ] Play [SHIFT-01](README.md#shift-01) in a private 0.17.0 match on two PCs, swapping host and guest. Have both players skate along the wall, contest a ball and jump away. Check wheel motion on the other PC, ball cam, slide on release, landing, folding and demolition recovery. Save network diagnostics if the robot snaps or loses grip.
- [ ] Check the online SHIFT-01 display as host and guest. Try both forms, keyboard and controller hints, ball cam and car cam, with network diagnostics on and off. Keep the centre clear at 16:9 and ultrawide.
- [ ] Compare demolition effects on two PCs and in an offline duel. Check that both drivers see one burst at the impact point per demolished car, including simultaneous demolitions. Check audio, the three-second respawn and no extra burst on a normal bump, reconnect or respawn.
- [ ] Play a [private match series](README.md#private-match-series) on four PCs over Epic in the Windows build. Take best of 5 to a deciding game, tie an arena vote, change cars across the countdown and reconnect during a break. Compare series totals, fastest goals, shared MVP and Career on each PC. Try an early Next game, New series and a shuffled single-match rematch.
- [ ] Playtest [flexible teams](README.md#flexible-teams) in the Windows build. Start **Play → Against bots → 2v2**, finish a series and leave during the rematch countdown. Check that the confirmation closes cleanly and the menu returns to 2v2. Then play two friends against bots, three friends plus a bot and human 1v2 over the Epic relay. Check kickoffs and defensive rotation at all four levels, change sides, reconnect, vote to skip and rematch, then compare Career views after restarting.
- [ ] Playtest [instant goal replays](README.md#instant-goal-replays) on four PCs over the Epic relay. Check the camera on high shots, fast flips and Reshuffle, compare scorer and assist details, and try partial and unanimous skips. Verify the next kickoff and overtime results agree on all PCs.

- [ ] Check [Career](README.md#career) in a packaged build on four PCs over the Epic relay. Swap teams, reconnect and finish a rematch. Restart on each PC and compare local scores, MVPs and fastest goals against the results. Switch profiles and check that another player's results and the lobby name stay unchanged.
- [ ] In a packaged [match lobby](README.md#match-lobby), use physical PlayStation and Xbox controllers and a mouse to browse all twelve host settings. Check the arena and map previews, scroll to the last arena, cancel over Reshuffle and verify focus returns. Have a ready guest confirm that only a changed selection clears their vote.

- [ ] Try [Quick Chat](README.md#quick-chat) with four PCs over the Epic relay. Swap teams and confirm both sides receive only their own team calls. Check individual mutes and mute all, cooldown feedback, and sending GG from results. Try real Xbox and PlayStation D-pads with default and remapped driving controls.

- [ ] Repeat the [two-PC internet playtest](README.md#two-pc-playtest) with each PC hosting in turn. Try rapid neutral, forward and diagonal double taps with and without boost. Watch for an extra impulse, cancelled flip or camera snap. Save the guest’s [network CSV](README.md#playtest-diagnostics) and match time if it recurs.
- [ ] Run a [four-PC 2v2 match](README.md#four-pc-playtest) over the live Epic relay. Keep the host and guest [network CSVs](README.md#playtest-diagnostics) as a baseline for 0.20. Check identities, team changes, nameplates, host and guest pings, simultaneous kickoffs, guest collisions, demolitions, goals and rematch votes.
- [ ] Compare [match statistics](README.md#match-statistics) on all four PCs after a pass, a deflected shot, a save and an own goal. Check scorer, assist, speed and MVP. Verify that reconnecting and changing cars at full time keep totals, and that a rematch clears them.
- [ ] In a [private lobby](README.md#match-lobby), cancel a guest removal and then confirm one. Check that the seat opens, ready votes clear and the removed guest stays out until they manually rejoin. Try a mismatched build and check the version message.
- [ ] On separate PCs over LAN and online, compare rebounds, scores and clocks. Open local settings during play, disconnect a guest, then rejoin before the reservation expires. Verify the match resumes with the same score, time, seats and local preferences. Check host departure too.

<a name="11-start-pitch-side"></a>

### Controls and Windows release

- [ ] Finish three [offline duels](README.md#offline-1v1) with a physical controller and mouse. Check the first win, a second win in a row and a faster goal in a loss against [Career](README.md#career). Open **View Career**, return to results and rematch. Confirm that the player and totals stay put, the cursor disappears in play and **Back to season** names the right destination during a championship.
- [ ] Walk the grouped [home menu](README.md#start-pitch-side) with a mouse, a keyboard and physical Xbox and PlayStation controllers. Switch profiles, check the name and record on Home, then try **Free Play** and **1v1** with F / 1 and both shoulder buttons. Check the stat below your record before your first goal and during a winning streak. Open every page, go back with the Back row and with Esc / B / Circle, and check that the highlight returns to the choice you came from after Free Play, a 1v1, an offline 2v2 lobby, Online, Settings, Garage and Challenges. Read the one-line hints at 16:9, 16:10 and ultrawide with FPS on and off.
- [ ] Start the packaged build once with a fresh profile and once with an existing 0.16.3 profile. Only the fresh one should show **Learn to drive**. Leave a lesson early, restart and check that the card is still there, then choose **Don’t show this again**, restart and check that it stays away.
- [ ] Rerun [SmokeTestPackage.ps1](Tools/SmokeTestPackage.ps1) on a new package. Its key presses were updated for the grouped home menu and have not been run since. It needs an unlocked desktop, so it did not run for the 0.17.0 Friends release.
- [ ] Play each of the three **Arcade maps** from the menu, rematch once and return. Your own court and Reshuffle layout should come back, and **Change court** should still show your saved map.
- [ ] Open each of the six [Settings](README.md#settings) tabs at 16:9, 16:10 and ultrawide, from Home and in a match. Check the two Controls and Camera columns, the device chips and hint below the bindings, Video's short scroll, and that **Restore defaults** on each tab resets only that tab. Cycle the tabs with Tab and both shoulders, and click each one.
- [ ] Open [Settings](README.md#settings) bindings with a physical controller, then press a keyboard key, then the controller again. Check the table switches each time and keeps the Main or Backup slot. Check it stays put while listening for a new input, while a stick or trigger rests slightly off centre, and when the mouse picks **Keyboard** or **Controller**. Rebind and clear both slots on each device, try Share and Swap, then restart and restore defaults.
- [ ] Bind alternate Jump for keyboard and controller in [Settings](README.md#settings). In Free Play try both release orders, jump height and rapid double taps. Holding both controller buttons should preserve the flip. Check clearing either binding, sharing, swapping, saving and reloading.
- [ ] On the Settings [Controller](README.md#settings) tab, try the live stick test on Xbox and PlayStation pads. Compare Per axis at 1.00 with an older save, then change steering and aerial sensitivity independently through 3.00. Check switching on takeoff and landing, wall steering, roll, neutral jumps and flips in Free Play and as a guest. Recheck saved dead zones, camera swivel and reset to defaults.
- [ ] Compare full and partial diagonals and cardinal directions in Circular and Square with the player's Steam Input square profile. Disable external shaping for the native test. Check a remapped stick, drift and returning to menu navigation after testing.
- [ ] In [Settings](README.md#settings), share Air roll with Reverse on L2 / LT, then with Powerslide on L1 / LB. Verify partial reverse, full trigger, takeoff and landing while held, release and clearing one action. Check Share, Swap and Cancel by pad, keyboard and mouse, then restart and restore defaults.
- [ ] Playtest [Change court](README.md#court-selection) with physical PlayStation and Xbox controllers and a mouse. On Reshuffle use Down, then try Triangle / Y. Adjust all three sliders, check focus at 100% randomness, lower it again and repeat as lobby host. Check all thumbnails in a packaged build, cancellation after tuning Reshuffle, scenery swaps mid-dribble, kickoff after switching maps and the saved map and scenery after restart.
- [ ] Follow the [hardware checks](Planung/PlaytestPolish.md) with physical DualShock 4, DualSense and Xbox controllers over USB and Bluetooth. Test hot-plugging, held inputs on disconnect, triggers, prompts and duplicate input with controller mapping software.
- [ ] Remap primary and alternate keyboard keys and controller bindings. Check conflicts, cancellation, Free Play shortcuts, old saves, restart and restored defaults in solo play and both network roles.
- [ ] Playtest [Touring](Planung/Concepts/README.md#pitch-side-menu) with a controller. From the lobby and match results, open Change Car, switch between Vehicle and Boost, and confirm the preview with Done or Back. Check the focus on return, the host’s end-match warning and the readability of both flip cues above each boost meter.
- [ ] Run the [Shipping build](README.md#package-a-windows-build) with the editor closed. Check first launch and a migrated profile, Garage and menu focus, orbit, Esc/Back, leave confirmation, re-entry into both modes, fullscreen Alt+Tab, saved display and arena choices after restart, and Quit.
- [ ] Feel the [vibration](README.md#hit-feedback) on a physical DualShock 4 and DualSense over USB and Bluetooth, and on an Xbox pad. Compare a tap, a rocket, a bump, both sides of a demolition, boost taps, landings and goals, and judge the default strength of 60%. Move **Settings → Controller → Vibration** from the menu and from a paused match and feel the sample pulse on each pad. Check that it stops at once on pause, Alt+Tab, a replay, unplugging, leaving the match and closing the game, that only the pad used last vibrates, and that the keyboard keeps it still.

### Driving and ball control

- [ ] In Free Play, toggle **Unlimited boost** in the pause menu with the mouse, keyboard and a controller. Check that the switch sits under **Show while driving** at 16:9 and ultrawide, that the meter reads full while it is on, and that the choice survives a restart. Lessons, training challenges and bot duels should still use normal boost. `Practice.FreePlayBoost` covers the rule headless.
- [ ] Compare quick left-right reversals in Free Play on keyboard and a controller, with grip and while powersliding, against RL. A new profile uses the 20% stick dead zone and car cam now follows turns at the retail rate ([turn reversal](Planung/PhysicsComparison.md#turn-reversal-19-december-2026)). If grip reversals still feel slow, record a clip so the yaw response can be compared frame by frame. Older profiles keep 40% until **Restore defaults** on the Controller tab.
- [ ] Wall dash and wave dash on the floor, a side wall and a bank in Free Play, in both cameras. The view should stay put through each hop, and a real jump off the wall should still hand over to the air view in about 0.3 s. `Camera.Motion` scripts these hops, assuming a wall dash stays within about 15 cm of the wall for under 0.15 s. If a real wall dash leaves the wall farther or for longer, the view still dips. Note how far it gets, so the `Stay` limits in `CalcCamera` can be tuned.
- [ ] Compare ball cam with RL clips of low bounces, lobs, overhead passes and fast sideways balls. Ball cam now follows the [retail rule](Planung/RLFeelResearch.md#retail-ball-cam-reference-18-december-2026), measuring the ball's pitch from the lens. That matched the telemetry better than measuring from the focus: the view holds Angle until about 30°, then rises slowly. If lobs tilt too much or too little, tune the five `BallCam` constants at the top of `PaddleCar.cpp`. Also check that a ball flying over the lens swings the view round smoothly.
- [ ] Play a duel against Amateur and All-Star bots and leave the ball against side walls, beside posts and in corners. Check the bot reaches it without circling or backing away more than once, and note any spot where it still hesitates.
- [ ] Play full [offline duels](README.md#offline-1v1) at all four difficulties. Compare scoring and saves on Standard and Raised Goals, check rebounds near the Split Goals divider and watch for missed turns in Reshuffle. Try the selector with a mouse and physical controller, rematch and restart with a migrated profile.
- [ ] Play a [championship](README.md#championship) season on keyboard and a physical controller, with mouse checks on every screen. Can you tell the seven rivals apart, do their hints help, and does each level stay fair with their habits added? Watch whether Juno is too easy on Rookie and Apex too hard on All-Star. So far the styles are only measured in scripted scenes and bot matches, not tuned in play.
- [ ] In a championship, close the game mid-match, leave from pause and from results, switch Career profiles between rounds and replace a running season. Check the next rival shown on **Play** after switching profiles and the completion message after round seven. Open **Play → Championship** and check that your own court and scenery come back afterwards. Check that the table is easy to read at 16:9, ultrawide and on a small window, including who moved and why a tie was split.
- [ ] Finish the [tutorial](README.md#tutorial) from the first-launch card with a new player and take the Rookie match it offers. Check that the offer is clear, that **Skip to menu** is easy to find on keyboard, mouse and controller, and that the Rookie bot is a fair first opponent. Afterwards the card should be gone and **Bot level** should still show Amateur.
- [ ] Replay the [tutorial](README.md#tutorial), choose **Try Striker**, earn a medal and take **Play 1v1** on a physical controller. Check that Retry stays first and the match uses your own court, Reshuffle layout and bot level. After a loss, try the suggested drill with RB / R1 and check the return trip, including from an Arcade map.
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

- [ ] Listen to both [music pieces](README.md#audio-settings) on speakers and headphones. Judge the style, the mix and whether the menu loop wears thin after ten minutes. Check that no seam is audible, that the menu crowd and wind still come through under it, and that 60% is a good starting level. Open Career from match results, then go back and rematch. Listen for a smooth return to the menu theme and a clean fade out. Repeat briefly in a [packaged build](README.md#package-a-windows-build).
- [ ] Play a duel into the last minute and overtime. Check that the layer fades in gently, never covers the engine, ball or boost, pauses for goal replays and stops at the whistle. Then start and leave matches from the menu and check the fades, also with Alt+Tab.
- [ ] On two PCs, let an online match run into the last minute and overtime with a goal and a replay in between. Check that both PCs start and stop the layer together, and that the menu piece plays in the lobby without restarting, fades out for whoever drives in the [warm-up](README.md#lobby-warm-up) and comes back in the lobby panel.
- [ ] With the sound off, play Free Play and a duel and tell a tap from a rocket by the [contact burst](README.md#hit-feedback) alone. Check bright and dark arenas, roof carries, wall and ceiling hits, and that the burst never hides the ball. Then turn the sound up and check the crowd's answer to big hits feels rare enough.
- [ ] On two PCs over the Epic relay, check that host and guest see one burst per hit, with your own at once, also in 50-50s and with packet loss. Look for bursts on hits the host rejected. Check that goal replays show the same bursts on both PCs.
- [ ] Watch the goal-line tint on every venue and ball skin, in Free Play, a replay and as a guest. Roll a ball slowly across each goal line on Standard, Raised Goals and Split Goals, and check the tint reads clearly from the field and from behind the goal. At 4K Performance, compare frame time with the ball resting half over the line against the ball at midfield.
- [ ] On headphones, play a bot duel in car cam and ball cam. Check that the opponent's engine, boost, jumps and landings come from its side and sit under your own car, and that opponent hits, ball bounces and demolitions come from the side they happen on, that far hits stay audible, and that nothing pans so hard it sounds like one ear has dropped out.
- [ ] Playtest the [match presentation](README.md#cinematic-match-presentation) in [all 13 venues](PlayCinematics.cmd). Check the flyover on Standard and Reshuffle, both teams’ custom cars and names, overtime visibility and crowd volume, and the winner and shared MVP shot. Skip with keyboard and controller. On separate PCs, have one player skip and confirm everyone starts together. Try a rematch and a series break.
- [ ] Rock back and forth over the top edge of a Reshuffle obstacle in car cam. Check for sudden sideways swings or jolts as the camera rises. Land on the roof, slide sideways at low and high speed and recover. Check wall and ceiling exits.
- [ ] In both cameras, drive into and behind both ends on Standard, Raised Goals, Split Goals and Reshuffle. Check that only the obstructing sections of each post, crossbar and panel fade and restore. Look for seams in the trim and lamps. Confirm ground-level floors and lines stay visible and check raised floors from below.
- [ ] Start with headphones connected, change the Windows default output, disconnect and reconnect during play. Check the game in Volume Mixer and whether sound returns without restarting.

- [ ] Try SHIFT-01 in Free Play on keyboard and gamepad. Run on Space and RT / R2, skate on Left Shift and RB / R1, then remap both and check the hint follows. Skate through a bank, steer along both walls, jump toward the ball and check the slide on release. Compare free orbit and ball cam near corners and goals. Listen for comfortable footstep volume, a smooth transition to rolling and clear takeoff and landing cues.
- [ ] Playtest [SHIFT-01](README.md#shift-01) ball cam with keyboard and controller in Free Play and as a guest. Track a low ball at the bank and a close overhead pass. Check visibility past the shoulders, forward movement and the return to free orbit when switching forms. At the bank, check whether losing sight of the robot during an overhead pass makes it hard to steer.
- [ ] Check height-marker contrast on grass and indoor floors in both cameras during carries, bounces and lobs. Decide whether side ticks help.
- [ ] Investigate `Camera.WallView` at 120 FPS on Classic with camera distance 400. Both the standalone rendered run and the headless suite measured 143 cm of clearance on FarRight and 145 cm on FarCeiling against the 150 cm minimum. Recheck mirrored roof exits in both modes. If the runs diverge, capture test order, reset ticks, camera travel and the first differing physics step.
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
- [ ] Drive [Argent](Tools/Art/README.md#argent) in a packaged build on both teams. Check that a profile saved with the old Hyundai opens it, and that its stripe, wing and stacked tail lights read clearly in play. Choose a final name before a public release.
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
- [ ] **P08 · Touches.** Check whether the [one-tick timing difference](Planung/PhysicsComparison.md#isolated-car-hits-and-ball-flight) affects fast glancing hits and oncoming returns. Compare sustained contact, carries, flicks, pinches and simultaneous car hits against RocketSim. Record timing, exit speed, direction and spin.
- [ ] **P09 · Car collisions.** Verify bump cooldowns, glancing and mutual demolitions, seeded respawns and the complete return to play in a real duel.
- [ ] **P10 · Match rules.** Check all 34 pads, contested pickups, mirrored kickoffs, scoring thresholds, last-ball floor contact, overtime and resets.
- [ ] **P11 · Feedback.** Confirm camera and sound options leave physics traces unchanged. Check speed cues, touch colours and impact timing against the same events.
- [ ] **P12 · Regression report.** Run [full Windows validation](README.md#validate-the-project) and repeat physics checks on Mac at 60, 120, 200 and 240 FPS. Include uneven frames, rendered runs and packaged Windows play. Record first divergence, worst errors, intentional differences and unverified cases in the comparison report.

## Future ideas

These priorities reflect the game review. They suggest what to explore first and carry no release dates.

### Very high priority · Learning and solo play

- [ ] **[Championship playoffs](Planung/SoloRoadmap.md#playoffs).** The seven-round [season](README.md#championship) is playable. Take its top four through semifinals to a final with a trophy, and keep finished seasons to look back at in Career.

### High priority · Match highlights, progress and multiplayer

- [ ] **Warm-up in more places.** Extend the [lobby warm-up](README.md#lobby-warm-up) to series breaks and the wait after a rematch vote. A held score exists there, so it needs its own safe state first. Also consider Quick Chat during the warm-up and bots that can be sent onto the pitch.
- [ ] [0.18 Spectator Mode](Planung/MultiplayerRoadmap.md#018-spectator-mode) — Watch a full match without taking a driver seat or voting.
- [ ] [0.19 Saved Goal Replays and Highlights](Planung/MultiplayerRoadmap.md#019-saved-goal-replays-and-highlights) — Save favourite goals for later viewing.
- [ ] [0.20 Multiplayer Reliability and Performance](Planung/MultiplayerRoadmap.md#020-multiplayer-reliability-and-performance) — Compare movement corrections, frame times, bandwidth and reconnects under poor network conditions.
- [ ] **Achievements.** Recognise a first aerial goal, a wall shot, a clean sheet, a three-goal comeback and a goal at zero seconds. Keep rewards cosmetic.
- [ ] **Casual online play for public release.** Make online play available in the public build without the private Friends package. Start with one casual queue or a public server browser so players can find opponents without exchanging codes.

### Medium-high priority · Arcade and custom games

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

#### SHIFT-01 abilities

Use the [current SHIFT-01 controls](README.md#shift-01) as a baseline. In a private match, swap host and guest and try to reach the same high pass by car and by skating up the wall. Compare who gets there first, who can aim the next touch and whether the guest can time the jump reliably.

- [ ] **Momentum transformation.** Try this first. Carry speed and direction from driving into skating, run up the wall, jump towards a cross and fold back into a car in midair for the shot. Check that switching forms never adds speed or resets a spent jump.
- [ ] **Power kick.** Charge a kick as the ball approaches, then release to place a hard shot or a long pass. Let opponents read the wind-up and challenge before contact.
- [ ] **Air dash.** Give the robot one short burst in a chosen direction after a wall jump. Use it to adjust to a deflection. Recharge on landing so a missed interception still costs time.
- [ ] **Goalkeeper stance.** Spread the robot’s arms to block a wider part of the goal. Slow its sideways movement so a well-timed pass can draw it out of position.
- [ ] **Ball carrying.** Scoop up a loose ball briefly and throw it to a teammate. Try a short possession limit and let a bump knock the ball free so defenders can contest the carry.

<a name="after-the-list"></a>

### Customization and controls

- [ ] Revisit [C · Electric](Planung/Concepts/C-electric.png) only if its light strips, floating roof and turbine wheels give it a distinct identity alongside Kestrel.
- [ ] Offer opaque windows, a tinted basic cabin and a full interior in the Garage.
- [ ] Explore original vehicle branding and decorative details.
- [ ] Explore DualSense voice-coil haptics, touchpad gestures and adaptive triggers beyond the basic vibration.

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

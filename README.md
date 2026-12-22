# Paddle League

Paddle League is a car-soccer game for Unreal Engine 5.9. Learn the controls in the tutorial, practise solo, play a five-minute duel against a bot, or host 1v1, 1v2 or 2v2 over LAN or a private online connection in the Windows Development build.

**Contributors and agents** must use a separate Git worktree for each task, including read-only reviews. Fetch the latest `main` from GitHub and start from `origin/main` unless another revision is requested. Keep the original clone available for manual playtests. See [worktree setup and Unreal session isolation](AGENTS.md).

See [SHIFT-01](#shift-01) for 0.16.1 multiplayer skating, [Team awareness](#team-awareness) for kickoff roles and team chat, [Private match series](#private-match-series) for best-of games, [Flexible teams](#flexible-teams) for bots and uneven teams, [Instant goal replays](#instant-goal-replays) for goal playback, [Career](#career) for local profiles and [Quick Chat](#quick-chat) for communication shortcuts.

[Championship](#championship) is a seven-round single-player season against named rivals. The [Solo roadmap](Planung/SoloRoadmap.md) covers what comes next, starting with playoffs.

[Multiplayer roadmap](Planung/MultiplayerRoadmap.md) covers what the 0.17 [lobby warm-up](#lobby-warm-up) does and the proposed milestones for 0.18 through 0.20, starting with spectators.

## Tutorial

On a first launch the home screen shows **Start here: Learn to drive** above the menu, already highlighted. Press Enter or A / Cross to begin. Finish the tutorial from this card and the last screen offers **Play Rookie 1v1**, a first match against the easiest bot, or **Skip to menu**. That match leaves your saved bot level alone. The card disappears for good once you finish the tutorial or choose **Don’t show this again**. Leaving a lesson early keeps it. Players with saved settings, a Career or challenge records never see it.

You can replay the tutorial at any time from **Practice → Tutorial**. Follow the prompts to steer, track the ball, boost and jump. For a forward flip, start on your wheels, hold **W** or push the **left stick up** and tap **Jump** twice quickly. Land to line up your first shot on Standard.

After scoring, choose **Raised Goals**. Accelerate and boost together without steering. The ball launches when you start moving. Meet it on its way back from the wall and score in the high opening. When replaying the tutorial, choose **Finish** to return to the menu or **Try Striker** to practise your shot in the first challenge.

Use **Reset practice** (R or View / Create) or pause and choose **Retry lesson** to repeat the current step. The prompts follow your bindings. Free Play ball shortcuts and SHIFT-01 transformation are disabled during lessons. **Main Menu** lets you leave early. Your previous map, Reshuffle layout and Free Play goal count carry over.

Run `PaddleLeague.Practice.Tutorial` at a fixed 120 FPS for the walkthrough, `PaddleLeague.Practice.FirstMatch` for the first Rookie match and `PaddleLeague.Practice.Progression` for the route from the replayed tutorial through Striker to a duel. Add `-ControlScreens` with rendering enabled to capture the menu, driving prompts and results.

## Training challenges

Open **Practice → Challenges** on the home screen. Highlight a drill to see a looping diagram of the move, your personal best and the medal targets. Blue represents the car and gold represents the ball. A caption names each step, a flash marks every touch and an arrow shows where the ball goes next. Goalkeeper traces the incoming shot, Aerial marks the 2 m line, Double touch numbers both touches and Flip reset shows when the car spends and regains its flip. Choose a drill to load a fresh Standard court.

Move, boost or jump to start a 12-second attempt. Press **Reset practice** (R or View / Create) to start over. At the result, choose **Retry** to go again, **Next drill** to move on or **Challenges** to see the list. Earn a medal and **Play 1v1** also appears. It starts a duel on your own court at your saved bot level. Back from the list returns to the Practice page. Free Play shortcuts and transformation are disabled during drills.

| Drill | What counts | Record |
|---|---|---|
| Striker | Score in the orange goal | Speed at the goal line |
| Goalkeeper | Hit the incoming shot back upfield | Clearance speed |
| Aerial | Hit the ball at least 2 m high while airborne | Contact height |
| Roof carry | Carry the ball forward at least 1 m in one run | Distance up to 10 m |
| Wall ride | Drive up the side wall and hit the ball above the curve | Contact height |
| Flick | Flip the ball forward from the roof | Release speed |
| Double touch | Hit the far backboard, touch the rebound and score | Speed at the goal line |
| Flip reset | Recover a spent flip with your wheels on the ball | Ball height at the reset |

A successful attempt earns at least bronze. Silver and gold use the thresholds shown in the picker. Personal bests are saved locally in the `PaddleTraining` slot, separately from bindings and preferences. Leaving restores the previous map and keeps your Free Play goal count.

Run `PaddleLeague.Practice.Challenges` at 120 FPS to check the picker, attempts, results, retry, saved records and return to the previous court. Use `-ControlScreens` with rendering enabled for screenshots. `PaddleLeague.Practice.DrillPreviews` checks that every preview keeps the car and ball above the floor, moves them smoothly and makes each highlighted touch. With `-ControlScreens` and rendering it captures four frames of each preview.

## SHIFT-01

Choose **Garage → SHIFT-01 → Done**. This car can transform on every map in Free Play, bot duels, LAN and private online matches. To skip the menu, run `PlayShift01.cmd` after building the editor target, or launch with `-game -Training -TransformCar`.

On open, flat ground, slow down and press **T** or click **both sticks together**. Move with the throttle and steering keys (WASD by default) or the left stick. Orbit with the mouse or right stick. Press **V / Y / Triangle** to track the ball over the robot’s shoulder. Forward now moves toward the ball. Toggle off to resume free orbit from that heading. Both forms share your Ball camera binding, Hold or Toggle preference and indicator. You can switch cameras while transforming or jumping.

- Hold **Powerslide** (Space) or **Accelerate** (RT / R2) while moving to run at up to 15 m/s. Running and skating leave the car’s boost charge intact.
- Hold **Boost** (Left Shift / RB / R1) while moving to skate on the calf wheels at up to 20 m/s. The wheels deploy as soon as you press it. Run and skate follow your remapped bindings.
- Press **Jump** (E / A / Cross) to jump, including while running or skating. You keep your momentum and can steer in the air. Land before jumping again or transforming back.

Press the same transform control to drive again. In Free Play, **R / View** resets the car and ball even during the animation. In a match you can bump other players and take hits while walking. A demolition returns you to car form.

**Skating and wall runs** — Hold **Boost** while moving to deploy the calf wheels and skate at up to 20 m/s. Carry speed into a curved bank and keep holding Boost to run up the wall. Steer along the wall or press **Jump** to launch away while keeping your momentum. The wheels need about 8 m/s to grip steep walls. Release Boost to slide down. SHIFT-01 lets go at the ceiling.

With ball cam on and the ball near midfield, hold back to climb the wall behind you. Jump toward the pitch and release the stick to coast. Return to open, flat ground before folding. These controls work in Free Play, bot duels, LAN and private online matches. Everyone needs the same **0.16.3** build. The host checks wall grip and takeoff while guests predict movement locally. Online, its controls appear in the lower left above the ball cam indicator. The ball can bounce off the robot, and ball shortcuts resume when you fold back into the car.

For the automated round trip, run `PaddleLeague.Practice.Shift01` at a fixed frame rate from 60 to 240 FPS. Add `-ShiftScreens` with rendering enabled to capture the Garage, transformation, skating, wall run, jump and ball camera views.

## Split Goals

Choose **Play → Arcade maps → Split Goals** for a 1v1. For Free Play, open **Change court** and select **Split Goals**. Launch with `-Training -SplitGoals` for direct practice. In multiplayer, the host selects the map in the lobby for 1v1, 1v2 or 2v2. All players need the updated build.

Each end has two 10 m openings, each centred 13 m from the middle of the end wall. Either goal scores one point once the whole ball crosses the line. Drive up the 16 m divider or play a rebound off it. In Free Play, **Defend shot** targets the nearer opening on the selected end. Move the ball across the pitch to practice both sides.

## Reshuffle

Choose **Play → Arcade maps → Reshuffle** for a 1v1. For Free Play, or to tune the layout first, open **Change court** and select **Reshuffle**. For direct practice, launch with `-Training -Reshuffle`.

Every goal changes the skate park. The default layout has 12 obstacles in mirrored pairs. The goal mouths, kickoff routes, boost pads and respawns stay clear. Resetting the ball in Free Play keeps the current layout so you can practice the same trick.

Select Reshuffle to tune it in **Change court** or as the multiplayer host in the lobby. In Change court, move **Down** from the selected Reshuffle map to reach the sliders. **Tab** / **Y** (Triangle on PlayStation) also works in both menus. Move up or down to select a slider and adjust with left or right, or drag with the mouse. At 100% randomness, lower Randomness to edit Size and Count. Enter or the bottom face button returns to the Reshuffle map in Change court or the first option in the lobby.

- **Obstacle size** scales each shape from 50% to 130% of its usual dimensions.
- **Obstacle count** sets 2 to 14 obstacles, two at a time.
- **Randomness** at 0% keeps your size and count while the park changes layout. Higher values vary the count and each pair’s scale and shape. At 100% the park picks all three on each goal: 6 to 14 obstacles, usually 8 or 10, mostly medium-sized. Parks with only six obstacles use larger pieces, and some parks lean large as a whole. Lower randomness to use your manual values again.

Applying changed obstacle settings in Free Play returns the car and ball to kickoff and refreshes boost pads. Offline settings last for the session. Multiplayer settings belong to the room and changing them clears every ready vote.

In a duel, the old park stays in place during the goal celebration and replay. The next layout appears at the kickoff reset. In multiplayer, the host sends all drivers the same layout seed and obstacle settings. All players need the updated build.

## Multiplayer map selection

In the LAN or private online lobby, the host opens **Map** to preview **Standard**, **Raised Goals**, **Reshuffle**, and **Split Goals**. **Arena** changes the venue independently. All players see the confirmed map and must ready up again after a change. Rematches and reconnects keep the host’s selection. New rooms start on Standard.

### Cinematic match presentation

Run [PlayCinematics.cmd](PlayCinematics.cmd) after building the editor to start a bot match with a separate playtest profile. All 13 arenas use the [same selection keys as Free Play](#goal-celebrations), including **4** for Soundcheck and **9** for Totality. You can also play a regular duel or private match with your own car and profile.

Each match opens with a 6.4-second flyover and team introductions. Press **Enter** or **A / Cross** to go straight to the three-second countdown offline. In a private match, the same control returns you to your car while everyone shares the kickoff clock. Goals and overtime lead straight to the usual countdown when play resumes.

The camera follows the train at Pocket League, the parcel at Night Mail and the shoal at Blue Hour. Watch for the terrace fires at Kiln, the opening vents at Glasshouse and the folding mountains at Paper Valley. At Breakwater a wave rolls past the goal, while the Cove gulls take flight. Alpine Dusk tilts up to the aurora. Classic frames the gallery lights head-on, Stadium opens with streamers, Soundcheck lights its meters and Totality frames the eclipse.

In overtime the lights pulse gently at a different tempo in each venue and the crowd gets louder. At full time the winning team gets four seconds on camera, including any shared MVP. Press **Enter** or **A / Cross** for immediate results.

### Instant goal replays

Use the same **0.17.1** build on every PC. After a goal in a bot match, 1v1, 1v2 or 2v2, watch up to 5.5 seconds of the play from a ball-following camera. The replay slows to half speed around the credited touch or the goal line crossing. The banner shows the scorer, assist or own goal when available, and goal speed. The match clock stays stopped throughout.

You can drive, jump and boost during the 1.75-second celebration before the replay. The score and clock stay fixed, boost pads stay inactive and cars cannot demolish each other. Driving pauses for the replay and kickoff countdown.

Press **Enter / A / Cross** to skip. Offline, one press is enough. Online, each player gets one vote. Everyone resumes together when all players vote or the replay ends. The lobby host can select **Replays → Off** before readying up to keep just the goal celebration. Replays start enabled in new rooms.

Each PC keeps recent ball and car positions in memory. Online playback uses the host snapshots already sent during play. A replay never awards points or Career entries. The clip clears at the next kickoff or when you leave the match. The [contact bursts](#hit-feedback) of the clip play again at the replay's speed, without crowd noise or vibration.

### Team awareness

Use the same **0.17.1** build on every PC. In 2v2 and on the two-driver side of 1v2, look below the player list for your teammate. This works with bots too. To try it locally, choose **Play → Against bots → 2v2** and ready up.

In **Settings → Interface**, toggle each cue separately. Your choices stay on this PC.

| Cue | What it shows |
|---|---|
| Teammate boost | Current boost or Unlimited. The bar turns gold below 20. |
| Teammate direction | An arrow when your teammate leaves the camera view. Down means behind you in the current view. |
| Teammate respawn | Seconds until a demolished teammate returns. |
| Kickoff assignment | **You take kickoff** or **You cover** until the first touch. |

The host assigns the closer driver, with the left driver taking an equal-distance kickoff. Both teams use the same rule from their own side of the pitch. A covering bot can take over if the assigned driver stays still for the first 0.75 seconds. The cue is advice for human drivers and does not change their controls.

### Quick Chat

During LAN and private online matches, tap a group, then tap a choice within three seconds. For example, **1 → 1** or **D-pad Up → Up** calls “I got it!” to your teammate. **2 → 4** or **Right → Left** sends “GG!” to everyone.

| First tap | Audience | 1 / Up | 2 / Right | 3 / Down | 4 / Left |
|---|---|---|---|---|---|
| 1 / Up · Team | Human teammates in 1v2 or 2v2 | I got it! | Take the shot! | Defending! | Need boost! |
| 2 / Right · Praise | Everyone | Nice shot! | Great pass! | What a save! | GG! |
| 3 / Down · Reply | Everyone | Thanks! | Sorry! | No problem! | Well played! |
| 4 / Left · Mute | Your PC | First player | Second player | Third player | Toggle all incoming chat |
| 5 / B or Circle · Tactics | Human teammates during play | Pass here! | Centering! | Rotating back! | Leaving boost! |

To ask for a pass, tap **5 → 1** or **B / Circle → D-pad Up**. A driving binding on B or Circle takes priority. Bots follow the host's kickoff assignments. Quick Chat reaches human drivers only.

The mute menu lists the other drivers by name. Repeat a choice to unmute. Individual mutes last through rematches and reset on return to the lobby, where another player can take the seat. Muting everyone keeps your individual choices for when you turn chat back on.

Esc or an unassigned B / Circle cancels the chooser. Driving bindings take priority over D-pad shortcuts. At full time use D-pad Right for Praise or Left for Mute. Up and Down still navigate results when the chooser is closed. Free Play keeps its ball shortcuts.

The host accepts only preset IDs and routes team calls by the current sides. Each player can send up to three calls in four seconds, at least 0.4 seconds apart. The three newest messages stay on screen for up to five seconds. Quick Chat uses the match connection and needs no extra service.

### Career

Open **Career** on the main menu. Matches count for **Player 1** immediately. Choose **Rename** to keep those results under your own name, or **+ New profile** to start a separate career. Type up to 16 characters on the keyboard. Select the profile name to cycle through local players. The game remembers the active profile in the **PaddleCareer** save slot on this device. Lobby names, Garage choices and control settings stay independent.

Use Left / Right to switch between All matches, Online 1v1, Online 2v2, Vs bot (offline duels), With bots (team lobbies with bots) and Online 1v2. Human-only matches keep separate records from bot games. LAN and private online matches share the corresponding online table. Each view keeps lifetime totals, current and best winning streaks, the fastest goal credited to you, and the last 12 results with your team's score first. Use Page Up / Page Down or the controller shoulder buttons to browse. OT marks overtime.

Only finished games count. Each rematch counts separately. Free Play, tutorials and games abandoned before the final score leave the tables unchanged. Results start with this version and stay on this PC.

At full time, the recap compares this match with **All matches** for the active local profile. A faster goal counts even in a loss. A tie matches your record. A new win streak needs at least two consecutive wins. Private matches show a shorter recap to leave room for votes and Quick Chat.

After an offline duel, choose **View Career** with the mouse, **C** or **Y / Triangle**. Check any table, then use **Results** or **Esc / B / Circle** to return. Profile changes are available from the main menu. **Rematch** is still the first choice at full time.

After a loss against a bot, **Try Striker** practises shooting if you didn't score. If you did, **Try Goalkeeper** practises saves. Click the drill, press **P** or **RB / R1**, or move right and confirm. Left returns to Rematch. Championship rounds lead to the standings instead.

Run `PaddleLeague.Duel.MatchFlow` for a played win and an overtime loss. `PaddleLeague.Duel.ResultViews` uses fixed scores in a temporary profile to check a new fastest goal and streak together, a faster goal in defeat and a direct trip to Goalkeeper. Use `-PaddleDuelScreens` with rendering for the settled results, Career and drill clicks.

### Match statistics

Hold **Tab** or **View / Create** in a duel, 1v1, 1v2 or 2v2 to see both teams. The table opens automatically at the final whistle. The host awards 100 points per goal, 50 per assist or save and 10 per shot. The highest-scoring player on the winning team earns MVP. Ties share the award and zero points earn no award.

The goal banner shows the scorer, any assist and ball speed at the line in km/h. The last different teammate to touch the ball within five seconds gets the assist if the other team hasn't taken possession. A deflection that stays on target keeps the attacker's credit. An own goal counts for the opposing team without earning an individual goal.

Shots and saves are estimates. After a hit the host checks for a direct path into a goal within three seconds, including floor bounces. This forecast ignores other cars and obstacles. Turning an opponent's on-target attempt away earns a save. A bank shot also counts if it scores. Rejoining a reserved seat keeps your totals. A rematch starts at zero.

### Reconnecting

If an established connection drops, the guest returns to the menu and tries the same host up to three times. The waits are 2, 4 and 8 seconds, plus the time spent connecting. Press **Esc / B** to cancel. If the attempts fail, retry from the menu. The private code or LAN endpoint stays in memory only until you leave.

When the host detects a drop during a live match, the lobby shows the paused score, clock and a 60-second seat reservation. Rejoin from the same Epic device identity or, on a trusted LAN, the same IP address. All drivers must select **Ready up** again. The match resumes at a new kickoff with the previous score, remaining time or overtime, teams and rules. Positions and boost reset as at any kickoff. A disconnect ends a last-ball attempt at zero. A tied regulation game then goes into overtime.

The host can select **End match** during the wait to discard the score and open the seat early. Expiry has the same effect. A normal guest departure frees the seat when the host receives the leave request. The session ends when the host leaves.

### Network display

During play the scoreboard lists each team, highlights your entry with **(you)**, and shows each guest's round-trip time to the host. **HOST** marks the machine running the match. The dots disappear when a ping sample is available after loading. After 250 ms without updates, guests see how long the host has been silent. After 500 ms without input the host sees the affected driver's name. Both warnings clear when data returns.

Press **F3** during a match to toggle network diagnostics. All players see ping, jitter and incoming packet loss. In 2v2 the host sees the link with the highest ping. Guests also see the time since the last physics update and recent peak position corrections for the cars and ball in centimetres. The peaks fade as the simulation settles.

Guests also see the number of host updates in the last second that moved their car, any other car or the ball by at least 1 cm. A correction to two remote cars in the same update counts once. The host runs the authoritative simulation and has no prediction corrections.

The local car follows acknowledged inputs. The ball and remote cars follow the host's fixed physics steps between acknowledgments. After a contested hit, the guest checks six nearby steps on each side and limits the projected travel of the correction at the next predicted impact. Rapid jumps use up to 24 steps (200 ms) of history to match the first and second presses. Only the rendered cars ease through small rotation corrections. Kickoffs, respawns and large position resets clear the visual offsets.

### Playtest diagnostics

After a match, disconnect or return to the lobby, look in `Saved/Network` under the game's saved data directory. On Windows Shipping builds open `%LOCALAPPDATA%\PaddleLeague\Saved\Network`. The game writes a separate local CSV for each match segment, even when F3 is hidden. Rejoining starts a new segment. For a playtest report, share the affected guest's CSV and the match clock when the problem occurred. The files omit player names, IP addresses, device IDs and room codes. Nothing is uploaded automatically. You can delete the CSVs when done.

Each row covers about one second. The host records one row per guest link. Each guest records their own link, the longest observed update gap, the number of prediction updates and corrections, peak distances in cm and the largest local rotation correction in degrees. The last row may be shorter. The phase values 1 through 5 mean countdown, kickoff, play, goal and finished. Ping and loss are Unreal's link estimates. The early samples can include loading.

Run `.\Tools\TestNetworkStress.ps1 -Port 19721` with three consecutive free ports. It runs private loopback tests at 30, 50, 100 and 150 ms target round trip with jitter and packet loss. It alternates double jumps and flips and drops both input presses in two cases. Each run checks the per-player traces and saves a summary in `Saved/LanTest`. Scripted goal and demolition setups move bodies deliberately, so use the named kickoff and jump measurements in the guest log when comparing gameplay.

### Private match series

Start **Play → Online with friends → Host match**, host a LAN room or choose **Play → Against bots → 2v2** for offline teams. Use 0.17.1 on every PC. Choose **Series** before readying up.

| Series | Wins needed | Teams |
|---|---|---|
| Single match (default) | 1 | Fixed or Shuffle on rematch |
| Best of 3 | 2 | Fixed |
| Best of 5 | 3 | Fixed |
| Best of 7 | 4 | Fixed |

**Arena rotation** changes the venue between games. The map and its rules stay the same. **Fixed** keeps the starting venue. **Random** draws a different one. **Player vote** offers three new venues. Press **Q / E**, **LB / RB** or **L1 / R1** to cast or change a vote. Bots abstain. A tie goes to the first tied venue in the random draw. With no votes, the first venue wins.

**Break** sets a 10, 20 or 30 second countdown. Use **Change car** during the break. Kickoff waits until everyone closes the Garage and loads the court. If everyone chooses **Next game**, the break ends early. If everyone responds before the timer expires and someone chooses **Lobby**, the series ends. The host can choose **End match** if a court fails to load.

The marks beside the clock track wins. Results show series totals, including each driver's fastest goal in km/h. Hold **Tab / View / Create** for the last game's table. The winning team's top scorer by points earns series MVP, shared on a tie. Each finished game counts once in Career. At the end everyone can choose **New series** to start again at 0–0.

A temporary disconnect pauses the series while the host holds the seat. Ready up after the driver rejoins to resume the game or results. Returning to the lobby, releasing a seat, a reservation expiry or closing the room clears the series. In **Single match**, **Teams → Shuffle** trades one driver from each side on a unanimous rematch. In 1v1 this swaps colours.

Run `.\Tools\TestLan.ps1 -Flexible Coop -PrivateLoopback -Series -Port 19741` with four free consecutive ports for a two-player series with bots. Add `-Reconnect` to drop the guest during the first break. Use `-Render` for screenshots.

### Flexible teams

Use the same **0.17.1** build on each PC. Open **Play → Online with friends → Host match** or run **Host LAN.cmd**. For solo play without opening a network connection, choose **Play → Against bots → 2v2**. The lobby opens on 2v2 with your map, your bot level and three bots seated, so you only need to ready up. **Leave** returns to that row.

**Offline Teams.cmd** in a Windows Development build and [PlayTeams.cmd](PlayTeams.cmd) with a compiled editor build still open the same lobby directly, with empty seats. PlayTeams keeps its playtest profile under `Saved/TeamPlaytest`.

| People | Setup |
|---|---|
| One | Choose 2v2. Add one bot alongside you and two on the opposite side. |
| Two | Choose 2v2. Use **Switch teams** to pair up before adding two opposing bots, or add one bot per side. |
| Three | Choose 1v2, or choose 2v2 and fill the last seat with a bot. |
| Four | Choose 2v2 and invite all three guests. |

The host selects **+ Add bot** on a team or **Remove → Confirm** beside a bot. **Bot level** applies to all bots in the room. Choose Rookie, Amateur, Pro or All-Star. Bots take real seats. Remove one to make space for a friend. Only human players need to ready up, vote on replays or choose what happens after a match. Reserved seats stay locked for reconnects.

The host simulates the bots. One teammate challenges the ball while a supporting bot covers the goal or moves into the opposite lane. Look for BOT labels on the scoreboard and above the cars. Each name sits a fixed height above its car and moves only to stay on screen. It fades when the ball passes in front of the car or when it goes under the scoreboard.

To test a full game and rematch locally, run `.\Tools\TestLan.ps1 -Flexible Coop -PrivateLoopback -Port 19731` with four free consecutive ports. Use `Trio` for three friends and a bot, `Uneven` for three human players, or `Solo` without `-PrivateLoopback` for offline teams.

### Match lobby

As host, press **Cross / A / Enter** on **Format**, **Arena**, **Map**, **Duration**, **Boost**, **Replays**, **Bot level**, **Series**, **Arena rotation**, **Break**, **Teams** or **Warm-up** to open its options. Move up or down with the stick, D-pad or arrows. The checkmark shows the current setting. Arena and Map show a preview of the highlighted choice. Press the same button again to confirm or **Circle / B / Esc** to cancel. With a mouse, click a field, scroll or hover to browse, then click an option or click outside to cancel. Browsing, cancelling and choosing the current value preserve ready votes.

LAN and private internet matches default to 1v1. The host can select **Format** in the lobby to open a 1v2 or 2v2 room. Choose the format before inviting everyone. All players need the same build. The 0.10 network messages include car models and transformation state. Check the version on the Online screen and lobby. Unreal checks the project version and network protocol when connecting. If versions differ, update all PCs before joining again.

Choose **Edit name** and type up to 16 characters, then press Enter. **Switch teams** moves to an open spot or trades places with the next opponent in seat order, keeping the host and controls unchanged. The host chooses an arena, a 3, 5 or 10 minute clock, and standard or unlimited boost. All players see readiness and guest round-trip time. Teammates can bump each other. Only opponents can demolish a car. Only the obstacles on Reshuffle change between goals. Each player keeps their own camera and graphics quality preferences.

In an ordinary lobby the host can select **Remove** next to a guest and **Confirm** within five seconds. Moving focus, going back or changing the roster cancels confirmation. The guest returns to the menu without an automatic retry. Removal opens the seat and clears ready votes. Anyone who knows the code can try joining again. Open a new room for a different code. Removal is unavailable in a match or during a reconnect pause.

Navigate with the left stick, arrows, D-pad or mouse. Confirm with Enter or A. Choose **Change car** in the lobby or on the results screen. Browsing withdraws only your own vote, so ready up or vote again when you return. All human players choose **Ready up** after the court loads. Anyone can unready before the final vote. Changing sides or rules resets all votes. After a single match, highlight **Rematch** or **Lobby** and confirm. **L / Y** goes straight to the lobby vote. Once everyone responds, a rematch starts only if everyone requested it. Otherwise all players return to the lobby. Leaving as host ends the room.

### Lobby warm-up

While the seats fill in a LAN or private online room, choose **Warm up** in the lobby to drive onto the selected court. Everyone on the pitch shares one ball. Friends who join while someone is driving arrive on the pitch as soon as their court has loaded. Press **Esc** or **Menu / Options** to return to the lobby panel and choose **Warm up** to drive again. The others keep playing.

Boost is unlimited for everyone and goals do not count. The ball returns to the middle a second after a goal. The warm-up has no score, clock, statistics, Career entry, MVP, replay or vote. Contact bursts and vibration work as usual.

The panel at the top right lists each seat as Ready, Not ready, In the lobby, Choosing car or Joining. Press **Enter** or **View / Create** to ready up and again to take it back. If you bound one of these to a driving control, the panel shows **Backspace** or **B / Circle** instead. With both taken, ready up in the lobby. A vote stays when you move between the panel and the pitch.

When every seat is ready, the usual match opening starts. The score is 0–0 with the full clock, the room's own boost setting and new kickoff positions. Changing the map, arena or teams keeps everyone on the pitch and clears the votes. A new map or Reshuffle layout puts all cars back on a starting spot near their own goal. Bots and the cars of players in the lobby panel stay parked.

The host can select **Warm-up → Off** to keep the lobby without driving. It is available only while a room has no match. During a [reconnect pause](#reconnecting), between the games of a series and on the results screen it stays closed, so a returning player always comes back to the paused score. A guest who drops out of the warm-up rejoins it like any new friend. Offline teams have no warm-up.

Run `.\Tools\TestLan.ps1 -Warmup Duel -PrivateLoopback -Port 19861` with five free consecutive ports to test it. The host warms up alone, a friend joins on the pitch, readies up and back, drops out and returns, the court and teams change, and both vote at full speed. The script checks the kickoff on every PC, then interrupts the match and resumes it. Use `Bots` for two players with a bot each or `Doubles` for four players. Add `-RoundTripMs`, `-JitterMs` and `-LossPercent` for a poor connection, or `-Render` with `-RenderSize 2560x1080` for screenshots.

### Private online 1v1, 1v2 and 2v2

Open **Play → Online with friends** on the home screen. **Host match** starts a private court and shows a code. Press **C** while waiting to copy it. Share the same code privately with up to three friends. Each guest opens **Online with friends**, types or pastes the code and chooses **Join match**. The host runs the simulation. Epic Online Services handles device sign-in, an unlisted lobby for up to four people and relayed game traffic. Keep the code private. The guest can leave and rejoin while the host stays. Closing the host ends the match.

For local development, follow [the setup guide](Tools/Packaging/ONLINE.txt) once and save the restricted Epic game client in `%LOCALAPPDATA%\PaddleLeague\Online\PaddleOnline.ini`. This survives rebuilds and works across worktrees. Online play runs in standalone Windows games, including `-game`, outside PIE.

Normal packages ship the template only. Run `.\Tools\PackageWindows.ps1 -Friends` to create a private playtest package with an explicitly approved client. Any player can host without editing any files. Treat the embedded game credentials as recoverable. Keep the package private and never use trusted server credentials.

Run `.\Tools\TestLan.ps1 -PrivateLoopback -Render` to exercise the Online menu, code entry, team swap, court selection, ten-minute clock, unlimited boost and return to the lobby. This development-only test checks that the Epic SDK, net driver and connection classes load, then substitutes a loopback connection for the live service. It cannot verify authentication, lobby access or relay connectivity. For the live check, follow the two-PC steps in the guide on different networks.

### Four-PC playtest

For automated checks, reserve five consecutive free ports and run `.\Tools\TestDoublesStress.ps1 -Port 20631`. The first match exercises Standard for five minutes with guest round trips of 30, 75 and 150 ms. The second runs Split Goals with 150, 100 and 50 ms. Both add jitter and packet loss, drive four cars, check live pings, rematch and exercise reconnect. The emulator shares one outgoing host delay and adds the rest at each guest. Read the per-guest summary under `Saved/LanTest`. Use `-SoakSeconds 900` for a 15-minute first match. The driver script extends the clock when needed and sets up the final goal.

Run `.\Tools\TestLan.ps1 -Port 20631 -LobbyTest Remove` and then `-LobbyTest Mismatch` on the same free ports. The first checks cancellation, confirmation and seat release. The second launches a guest advertising an older version and checks for a clean return to the menu.

Use the same Friends ZIP on four different PCs. Select **Online → Host match → Format → 2v2**, then share the code. Have each guest enter a different name. Switch teams until the pairings are right and verify everyone sees the same four names, colours and ready states. Try simultaneous kickoffs, collisions between guests and a goal from each team. Check each driver sees three other nameplates in their team colours when in view. Names should move aside when the ball passes in front of a car. Test a unanimous rematch, then interrupt one guest's connection and rejoin without closing the room. Check the remaining guests keep their cars and the host can resume with the original score and clock.

Run `.\Tools\TestLan.ps1 -Doubles -PrivateLoopback -RoundTripMs 50 -Port 19821` on an unused block of five ports to test the four game processes locally. The test covers a guest team swap, a kickoff, four rematch votes, a guest-to-guest demolition and respawn, and a returning guest. Add `-Render` for host screenshots. This exercises the game network code over loopback. Live Epic relay and separate device identities still need a four-PC playtest.

### Two-PC playtest

Use identical builds on both PCs. The guest sends the direction of the last jump with later input packets, so peers with the older input format cannot join. After the online setup, try this on separate internet connections.

1. Choose Raised Goals and a three-minute match. Confirm that both players see the raised openings and can drive up the banks beneath them. Press **F3** on both PCs and let the ping readings settle after the court loads.
2. Contest the first kickoff together. Then try a wall rebound and a side collision. Watch for a second ball bounce, a car jumping sideways or the camera jerking.
3. Have the guest double-tap jump with a centred stick, then repeat with forward or diagonal input on the second tap. Release the stick immediately. Check for an extra impulse, cancelled flip or sudden rotation. Repeat while boosting and check that the score, clock and respawns agree.
4. Return to the lobby, switch teams and play again. For a second test, close the room and have the other PC host.
5. After a goal, interrupt the guest connection long enough to reach the retry screen. Note the host's score and time when the seat reservation appears. Reconnect before expiry and verify both players see the same score, clock and names before and after readying up. Then have the host leave through the menu and check the guest returns to the menu.
6. For any issue, note who hosted, which screen showed it, the match clock, and the F3 readings. A short video from the guest is useful. Leave the room code and client settings out of recordings.

## LAN 1v1, 1v2 and 2v2

Use the **same Windows Development build** on up to four PCs on a trusted local network. Extract the entire folder on each PC. The normal executable still starts the offline menu.

1. The host opens **Host LAN.cmd** and shares the IPv4 address shown for Wi-Fi or Ethernet. Select **Format** for 1v2 or 2v2 in the lobby.
2. Each guest opens **Join LAN.cmd** and enters that address. After all drivers ready up, the [opening shots](#cinematic-match-presentation) lead into the three-second countdown. Players use their own controls, camera and graphics settings.
3. Play the selected duration, including last ball and sudden death. All players press **Enter** or **A / Cross** at the result to play again.
4. **Esc / Menu** opens settings while play continues. Move up from the first row to the Leave button, or press **M / X** there. The confirmation starts on **Stay**. If the guest leaves, the host waits for a new player. If the host leaves, the session ends.

All PCs run the car and ball physics at 120 Hz. The guest applies local controls immediately and predicts the other cars from the latest host inputs. The host decides goals, boost pickups, demolitions and the match result. The guest compares each host update with its recent physics history using the acknowledged input sequence and corrects the difference. This preserves newer movement without replaying the full simulation. Expect visible corrections after contested hits, packet loss or sudden changes of direction.

Use matching builds. The LAN launchers bypass Epic sign-in and relays. Use a private LAN with UDP 7777 available on the host. Do not forward the port to the internet.

Run `.\Tools\TestLan.ps1 -PrivateLoopback -Vehicles -RoundTripMs 30 -Port 19841` on an unused block of three ports. The guest selects SHIFT-01 in the lobby and the host changes cars after the first match. The guest skates up a wall, jumps away with ball cam and lands. Both players check the run and jump. The guest must respawn in car form. Add `-GuestExit` to leave via the controller during play. Use `-Vehicles -Doubles -PrivateLoopback` with five free ports to verify a host and guest changing to SHIFT-01 at the same time and transforming in a rematch.

To test fast guest inputs at 50 ms round trip, run `.\Tools\TestLan.ps1 -PrivateLoopback -RoundTripMs 50 -Jump Flip` and repeat with `-Jump Double`. The guest sends a second press at about 65 ms. Both simulations must show the expected impulse and settle after the move. Add `-DropJumpBurst` to discard the input packets for both presses until the guest releases the controls.

Use `-Reconnect` to interrupt a match at 2–1 with 87.25 seconds left. The host and guest check the saved score and clock, names, team assignments and rule locks before resuming. Add `-SeatAction Expire` to advance the reservation deadline or `-SeatAction Release` to use the host's End match button. Both cases must start a new match with the original settings. Run `-GuestExit` separately to test an intentional departure.

### Develop and test

With the editor module built, pass `/Engine/Maps/Entry?listen -game` after the project argument to host or `192.168.1.23:7777 -game` to join, substituting the host's address. The packaged Development executable accepts the same URL as its first argument. Run `.\Tools\PackageWindows.ps1 -Configuration Development -Zip` to include both launchers.

Run `.\Tools\TestLan.ps1` for two hidden editor game processes on loopback or add `-Game .\Build\Windows\Development\PaddleLeague.exe` for a packaged Development build. Add `-Reconnect` to drop the guest transport after the respawn and verify a rejoin, a new kickoff and a clean host exit. Add `-Render` to capture the lobby and kickoff from both sides. Logs and isolated profiles go to `Saved\LanTest`. The test drives both cars through keyboard events on a centre kickoff, checks ball contact and boost use, places the ball in the blue goal, shortens the clock and verifies the result, mutual rematch and guest disconnect. During the rematch it checks a guest jump and sets up a supersonic side impact to verify demolition and respawn. The normal match seed and duration are unchanged.

Run `.\Tools\TestLan.ps1 -RoundTripMs 100 -LossPercent 2` to add 50 ms outgoing latency and 2% packet loss on each peer. The guest jumps on the second kickoff. The log reports time from keypress to local upward velocity, time to see the host's jump update, and position error two seconds after the press. At 60 ms simulated round trip and above, the local jump must precede the host update. These measurements exclude display latency. Add `-JitterMs 15` to vary the delay on each peer by up to 15 ms in either direction. The test checks the network emulation settings on both processes. For a rendered online menu and private lobby test without Epic credentials, combine these options with `-PrivateLoopback -Render`.

Run `PaddleLeague.Practice.SplitGoals` to check the four openings, the bank, rebounds, Free Play shots and an offline duel. For network checks use `.\Tools\TestLan.ps1 -SplitGoals -PrivateLoopback -Reconnect` or `.\Tools\TestLan.ps1 -SplitGoals -Doubles`. The doubles run needs five consecutive free ports.

Run `.\Tools\TestLan.ps1 -RaisedGoals -PrivateLoopback -Reconnect -Render` to have the host select Raised Goals, check both goal openings on each PC, score through a raised opening and verify the map after reconnecting. Use `-Reshuffle` in place of `-RaisedGoals` to verify matching obstacle collision and layout seeds before scoring, at the next kickoff and on rejoin. Omit `-PrivateLoopback` to test the LAN flow.

## Start pitch-side

| Home | Opens |
|---|---|
| **Play** | **Championship**: a [season](#championship) against seven rivals. **Against bots**: 1v1, 2v2 and the bot level. **Online with friends**. **Arcade maps**: a 1v1 on Raised Goals, Split Goals or Reshuffle. |
| **Practice** | **Free Play**, **Tutorial** and **Challenges** |
| **Garage**, **Career**, **Settings** | Your car and boost, local results and options |
| **Quit** | Closes the game |

Once the **Learn to drive** card is gone, the top right of Home shows the active [Career](#career) profile, its record and current winning streak or fastest goal. Before your first timed goal you can see your saves, assists or shots, or a target to score your first goal. Click the player name to open Career. Two shortcuts below it use the court shown at bottom left.

| Start from Home | Keyboard | Xbox | PlayStation |
|---|---|---|---|
| Free Play | F | LB | L1 |
| 1v1 at your saved bot level | 1 | RB | R1 |

Click either shortcut or use the regular Play and Practice menus. On the pages below Home, a line under the rows says what the highlighted choice does. Navigate with the arrows, D-pad or left stick. Confirm with Enter or A / Cross, or click a choice. **Back** on a page, Esc, Backspace or B / Circle goes up one level and highlights the choice you came from. Leaving a match, a lobby, Settings, Garage, Challenges or the championship also returns to the choice that opened it. Menu / Options opens Settings from any page.

An arcade map lasts for that match and its rematches. Your own court comes back when you return to the menu.

Drag over the car or use the right stick to orbit it. The view eases back when idle. In Free Play, Back returns from Settings to the pause menu. In a bot match, Back resumes play.

[Kestrel](Tools/Art/README.md#kestrel-playtest) is the default car. Open **Garage** to compare Kestrel, Modern Rally, the [Vesper fastback, Rampart pickup and Manta racer](Tools/Art/Lineup.jpg), [Argent coupe](Tools/Art/README.md#argent), SHIFT-01 and Bike. Browse with Left / Right, the D-pad, the left stick or the arrows alongside the name. Drag or use the right stick to inspect the rotating car. Choose **Done** or press **Back** to save the previewed car for future sessions. All cars, including SHIFT-01 in car form, share handling and a rectangular hitbox. In a network game everyone sees each driver’s chosen body.

**Garage → Boost** lets you pair any vehicle with Sunburst, Riptide, Star Nursery, Brushfire, Twin Wraiths or Stock. Click a tab, press Tab or use the controller shoulder buttons. Browse with Left / Right, then drag or use the right stick to see the effect from another angle. Switch tabs to try another pairing. **Done** and **Back** both save the vehicle and boost together. The boost applies to all cars on your screen. Other players keep their own boost preference.

**Bike** uses a narrower hitbox in Free Play and offline 1v1. Steer to bank into a turn, or hold Powerslide while steering to lean independently. The bot keeps a car. Network matches use Kestrel when Bike is equipped and preserve your choice for offline play.

### Court selection

To switch courts, click the **Change court** card at the bottom of the home screen or choose **Change court** in the Free Play pause menu. **C** or **X / Square** opens the picker from either menu. Up from the first row also wraps to the card. The card stays on every page except **Arcade maps**, where each row brings its own map.

Pick a **Map** for the geometry and a **Scenery** thumbnail for the surroundings. Use the arrows, D-pad or left stick to move and Enter or A / Cross to preview. The shoulder buttons switch maps directly. **Random scenery** picks another venue without changing the map.

**Free Play** or **Apply & resume** saves both choices and starts play. Press **C** or **X / Square** again for the same action. At home, **Apply** saves and returns to the row you came from. **Back** discards the preview. Changing scenery keeps the car and ball in place. Applying a different map or obstacle layout resets them to kickoff.

Raised Goals centers a rounded opening halfway up each end wall and continues the bank underneath. On Standard the bank tapers into the floor beside each post. Only the sections of the posts and crossbar blocking your view fade as you drive behind the goal. The ground-level goal floor and line stay visible. All four maps work with all 13 sceneries. Multiplayer hosts choose the map separately in the lobby. For direct practice, launch with `-Training -RaisedGoals`.

Settings has six tabs: **Controls**, **Camera**, **Controller**, **Video**, **Interface** and **Audio**. The highlight marks the active tab. Switch tabs with Tab, the shoulder buttons or a click. Scroll with the mouse wheel or move through the list with Up / Down. Each tab's **Restore defaults** resets only that tab. Press Esc or Menu / Options to cancel while listening for a new input.

Car cam lifts over low obstacle edges where there is room and holds its heading when the car slides on its roof.

New profiles start with camera shake off and ball camera on toggle. Existing preferences are preserved. In **Settings → Interface**, **Flip availability** shows when a jump or flip is available. **Flip reset notice** briefly lights up after you recover a spent flip with your wheels on the ball. Each HUD cue has its own switch. When you recover a flip on the ball, four streaks of team-coloured light flash under the car even if the HUD notice is off. A stall sends matching streaks out from both sides of the car.

**Controller**, **Video** and **Interface** show a stationary chase camera on the current court, framed with your camera settings and the selected graphics details. **Camera** uses the whole width for its two columns, so try new framing in Free Play or check it on the Video tab. The preview uses a separate car and ball, so you can adjust settings without disturbing a paused match.

In **Settings → Video**, change graphics quality while parked or paused. New profiles start in **Stadium** at **Quality**. Each court remembers its own Performance, Balanced or Quality preset, environment detail and, in Stadium and Breakwater, grass density. Changing a detail shows Custom. Press Enter or A on that row to restore the base preset. The display, render scale and frame caps are independent.

Choose **Cove**, **Glasshouse** or **Pocket League** under **Change court → Scenery**. Cove overlooks a Mediterranean bay, Glasshouse brings play indoors on oak, and Pocket League puts the match on a writing desk. After an editor build, [PlayVenues.cmd](PlayVenues.cmd) opens Free Play in any of the 13 arenas. Use **1–9** for the scenery venues or **C** for Classic, **S** for Stadium, **A** for Alpine Dusk and **B** for Breakwater. The [gallery](Planung/Concepts/StandardScenery/Compare.html) includes game captures and the original artwork.

Choose **Breakwater** in **Change court** to play on the headland. Look for the lighthouse to the left of the orange goal and the clubhouse on the right. Run `PlayBreakwater.cmd` after building the editor target to start directly in Free Play with a separate profile. The [four venue designs](Planung/Concepts/StandardScenery/README.md) include car views and full surroundings.

On outdoor courts, **Environment detail** controls activity around the pitch. Low keeps the scenery still. Medium adds spectators and moving clouds, plus floodlight haze in Stadium and Alpine Dusk. High adds moving flags or windsocks, crowd motion and occasional birds. In Stadium and Breakwater, select Sparse or Dense grass to see blades bend under the tires. Medium and High environment detail also add wind and powerslide clippings.

Every venue uses a Motorsport goal and clear Sports Club panels. The seams become more visible near the camera or ball. The trim, crossbar details, panel joints and netting vary by venue. Classic retains physical net cords inside the goal. The same collision surfaces and scoring rules apply everywhere.

<a name="goal-celebrations"></a>

**Goal celebrations** are available in all 13 venues. Open [PlayVenues.cmd](PlayVenues.cmd) and choose a court below. In Free Play, press **5** on the keyboard or **B / Circle** to shoot toward the nearer goal. You can keep driving for one second after scoring. Press **R** or **View / Create** to reset early. Using a ball shortcut during that second resets the car and ball first, then starts the new play. Watch the pocket light up in the scoring team's colour, a ripple spread across the net from the ball's crossing point and a wave travel along the glass. Each venue adds a sound on the effects slider. Use matching builds in multiplayer.

| Key | Venue | What to watch for |
|---|---|---|
| C | Classic | A line of illuminated chevrons races outwards above the goal to an arcade chime. |
| S | Stadium | Two volleys of curling streamers rise beyond the end boards to a brass fanfare. |
| A | Alpine Dusk | An aurora ripples above the mountains as bells echo across the valley. |
| 1 | Cove | Look out over the orange goal for gulls calling and lifting off from the quay. |
| 2 | Glasshouse | Follow the brass shutters along either gallery as they open and send leaves swirling past the seats. |
| 3 | Pocket League | A whistle announces a clockwork train carrying a carriage in the scoring team's colour across the orange end. |
| 7 | Paper Valley | A crank turns as a folded mountain range and trees rise behind the goal. |
| 8 | Night Mail | A stamped parcel in the scoring team's colour slides into the hopper behind the orange goal. |
| 9 | Totality | The radio dishes track the scored end as the eclipse throws a ring of light across the sky. Look up and right of the orange goal. |
| B | Breakwater | A wave breaks on the rocks behind the orange goal. The direction of the break reverses when the other team scores. |
| 6 | Kiln | The furnace nearest the goal lights first. Follow the three bursts of sparks along the terrace. |
| 4 | Soundcheck | Analogue needles swing and stage lights pulse to a four-note riff. |
| 5 | Blue Hour | A shoal swims past the glass with a whale call. |

For a reproducible 1080p shot, run `.\Tools\CaptureStyle.ps1 -Mode GoalReview -Style Soundcheck -ToolsPort 18793` with an unused port, or substitute any venue name without spaces, such as `PaperValley`. Look under `Saved/GoalReview-*/Saved/StyleRuns` for 78 frames at 30 fps. The `PaddleLeague.Practice.CourtAudio` test with `-GoalShowAudio` writes matching mixer previews to the profile's Saved folder.

For close views of easily broken scenery details, run `.\Tools\CaptureStyle.ps1 -Mode Review -Detail -Style Kiln -ToolsPort 18793` with an unused port. Use `Kiln` for the fireboxes, `BlueHour` for the base of the dome or `Soundcheck` for the pendant lamps and speakers. The images go to `Saved/StyleRuns`.

For matching 2560 × 1440 views of all 13 arenas on Windows, run `.\Tools\CaptureStyle.ps1 -Mode ClubReview -ToolsPort 18793` with an unused port. Look under `Saved/ClubReview-*/Saved/StyleRuns` for chase, front, angled and wall captures.

### On a Mac with the editor module built

From the project directory, run `./Tools/ReviewOutdoor.command Home` to play. Use `./Tools/ReviewOutdoor.command Playtest` for six functional checks per court followed by the menu, or `Checks` for just the tests. These runs use a fixed simulation step and skip performance measurements. The log for each starting style is in `Saved/Logs/Checks-*.log`. With no arguments the command captures all 13 styles. Pass `Classic`, `Stadium`, `AlpineDusk`, `Breakwater`, `Cove`, `Glasshouse`, `PocketLeague`, `Soundcheck`, `BlueHour`, `Kiln`, `PaperValley`, `NightMail` or `Totality` to go straight to Free Play.

## Open on Windows

1. Install **Unreal Engine 5.9** from **Epic Games Launcher → Unreal Engine → Library**. The editor build uses Visual Studio 2026 with MSVC, a Windows SDK, and the **.NET Framework 4.8.1 SDK**. The 4.8 SDK also works. Add one of them under **Individual components** in Visual Studio Installer. [Install Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/install-unreal-engine) · [Visual Studio components](https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-community?view=vs-2026)
2. Open `PaddleLeague.uproject` and choose **Yes** if Unreal asks to rebuild the project module.
3. Press **Play** in Unreal Editor and click inside the game viewport. The startup level is empty in edit mode. The court, ball, and car spawn when play begins.

## Package a Windows build

Close Unreal Editor, then run this from the project folder in PowerShell:

```powershell
.\Tools\PackageWindows.ps1
```

The script builds the editor module and runs the PaddleMaterials commandlet to generate the outdoor materials in the ignored Content/PaddleLeague/Styles/Outdoor directory. It then builds, cooks, stages and archives a Win64 **Shipping** build with Unreal's `RunUAT BuildCookRun`, using the packaging settings in `Config/DefaultGame.ini` (pak files, IoStore, compression and the Visual C++ prerequisites). Start the game with `Build\Windows\Shipping\PaddleLeague.exe`. The folder can be copied or zipped as a whole and runs without Unreal Editor. Packaged games keep their settings in `%LOCALAPPDATA%\PaddleLeague\Saved`, separate from the editor's.

| Option | Effect |
|---|---|
| `-Configuration Development` | Packages a Development build into `Build\Windows\Development` instead. It keeps logging, the console and the automation tests (see below). |
| `-Shortcut` | Creates or updates **Paddle League** on the desktop. |
| `-Zip` | Also writes `Build\Windows\PaddleLeague-<version>-Win64-<configuration>.zip` for sharing. |
| `-Clean` | Rebuilds the game and cooks all content from scratch. |
| `-Engine <folder>` | Uses another Unreal Engine 5.9 install, either its root or its `Engine` folder. The default is `%USERPROFILE%\Epic Games\UE_5.9`. |
| `-OutputDir <folder>` | Writes builds somewhere else. Each configuration folder is reserved for its generated build and replaced on success. Paths with spaces work. |
| `-KeepStaging` | Keeps this run’s staging folder under `Saved\StagedBuilds`. |

Before it starts, the script checks the engine version, that no editor has the project open, that the Content packages are real files rather than Git LFS pointers (run `git lfs pull` if not) and that at least 15 GB are free. It prints each stage with the elapsed time and writes the full output to `Saved\Logs\Package-<configuration>-<time>.log`. The previous build of the same configuration is replaced only after the new one has been archived and checked. The check fails the build if the game executable or the IoStore container is missing, or if any development-only `DevProbe` asset was staged. A first or `-Clean` run compiles the game and editor targets and takes several minutes; later runs only rebuild and cook what changed.

To run the automated tests against cooked content, package Development and start its game binary directly:

```powershell
.\Tools\PackageWindows.ps1 -Configuration Development
& '.\Build\Windows\Development\PaddleLeague\Binaries\Win64\PaddleLeague.exe' -nullrhi -unattended -nosound -NoGamepad -UseFixedTimeStep -FPS=120 '-ExecCmds=Automation RunTests PaddleLeague' '-TestExit=Automation Test Queue Empty'
```

Results go to `Build\Windows\Development\PaddleLeague\Saved\Logs\PaddleLeague.log`. Search it for `Test Completed`.

To check a package without playing it yourself, run `.\Tools\SmokeTestPackage.ps1` (add `-Configuration Development` for that build). It uses keyboard input to equip Modern Rally in the Garage, drive in Free Play, boost in a 1v1, enable **Show FPS** in **Settings → Video**, preview Classic and Alpine Dusk in Change court, then quit. On the second launch check for the FPS counter, Alpine Dusk and Modern Rally marked **Equipped**. Don't type while it runs, because the game has keyboard focus. Screenshots go to `Saved\PackageSmoke\<time>\`. Both launches use an isolated `-UserDir` inside the screenshot folder.

With the editor closed, `.\Tools\TestPackagedViews.ps1` runs the **Development** package offscreen. It exercises ball cam, the wall approach, menu navigation, the preview, Video settings and paused venue changes through Unreal automation. Review the saved game frames under `Saved\PackageSmoke\Rendered-*\Saved\Screenshots\Windows`. Desktop focus and menu Quit still require the interactive check. The test leaves your own settings alone.

For just the menu review, run `PaddleLeague.Menu` with `-MenuScreens` and rendering enabled. `PaddleLeague.Menu.HomeViews` captures the first-launch card and each menu page, then clicks through them with the mouse. `PaddleLeague.Menu.Views` captures Home, the settings tabs, binding capture and the controller conflict prompt on a fresh profile, 110° and 90° views, the last stick setting, pause and leave confirmation. It checks a Slate mouse click, changing input devices, idle and rapid preview updates, and resource cleanup. Use an isolated `-UserDir` for repeatable results.

The game draws in physical pixels on scaled Windows desktops (`bAllowHighDPIInGameMode` in `Config/DefaultEngine.ini`), so **Native** on a 4K monitor at 150% scaling is 3840x2160.

## Publish on itch.io

The game page is <https://vibecoding67.itch.io/paddle-league>. It is restricted for now, and the page password is **`Paddle`**. The password isn't a secret: it only keeps the page out of public listings while it's tested. Uploading doesn't need it. The page description lives in [Planung/ItchPage.md](Planung/ItchPage.md); update it when controls or features change.

Builds are uploaded with [butler](https://itch.io/docs/butler/), itch.io's command-line uploader. On the gaming PC it is installed at `%USERPROFILE%\butler\butler.exe` and already logged in. On a new machine, run `butler login` once and approve access in the browser.

After packaging and the smoke test, check that `ProjectVersion` in `Config/DefaultGame.ini` is newer than the live build. For an offline playtest, leave the online setup guide and client configuration out of the upload.

```powershell
$version = (Select-String '^ProjectVersion=(.+)$' Config\DefaultGame.ini).Matches[0].Groups[1].Value
& "$env:USERPROFILE\butler\butler.exe" push Build\Windows\Shipping vibecoding67/paddle-league:windows --userversion $version --ignore 'ONLINE.txt' --ignore 'PaddleOnline.ini*'
& "$env:USERPROFILE\butler\butler.exe" status vibecoding67/paddle-league
```

The channel name `windows` tags the download for Windows on the page. Butler uploads only the files that changed. Wait for the new build to finish processing and verify the download version on the game page. The offline 0.7.0 playtest went live on 16 December 2026 as build 2736286. Since 0.12 the channel carries the online Friends build instead. Package it with `-Friends`, then push `Build\Windows\Friends` with `--userversion <version>-friends.<short commit>`, as described in the [page notes](Planung/ItchPage.md#upload-channel). The executable isn't code-signed, so Windows SmartScreen may warn players on first start.

## Validate the project

`.\Tools\ValidateProject.ps1` runs the checks in one go. Close Unreal Editor first. Each level includes the one before:

| Level | What it runs | Time |
|---|---|---|
| `-Level Quick` (default) | Prerequisites (Unreal 5.9, 15 GB free, no other Unreal on the project), Git LFS content, the editor build and focused tests | About 1–3 minutes |
| `-Level Full` | The whole suite at 120, 60, 200 and 240 FPS, the three-restart graphics check and the offscreen asset probe | About 20 minutes |
| `-Level Release` | Packages Development and Shipping into `Saved\ValidateBuild` (your `Build\Windows` builds stay untouched), runs the suite in the packaged Development game, checks the Shipping layout and that no DevProbe asset shipped, then lists the checks to do by hand | Longer the first time |

- **Results:** each step reports **passed**, **failed**, **skipped** or **unavailable**. A test run passes only if Unreal reports the whole queue finished, every queued test reported a result and the process exited cleanly. Git LFS fails on missing files, pointer files or a failed listing. `.\Tools\TestValidateProject.ps1` proves these checks with synthetic logs and folders.
- **Exit codes:** 0 everything ran and passed, 1 something failed, 2 a tool was missing.
- **Logs:** a `Summary.md` and every log go to `Saved\Validate\<time>\`.
- **Settings:** your settings and saves are backed up first and restored if a test changed them. The packaged game uses its own user folder.
- **Builds:** they wait for any other Unreal build instead of running in parallel, and rebuild only what changed. `-SkipBuild` uses the editor binaries as they are.
- **Unattended:** nothing needs the desktop, so it is safe to run while the screen is locked. The interactive smoke test stays a manual step.

## Offline 1v1

Open **Play → Against bots**. Use Left / Right, the D-pad or the arrows at the ends of the **Bot level** row to choose an opponent. Then choose **1v1**. The level applies to **2v2** and **Arcade maps** too. Your choice is saved locally and carries into rematches.

| Difficulty | What to expect |
|---|---|
| Rookie | Follows the ball, reacts slowly and leaves boost alone. |
| Amateur | The original opponent and the default. Lines up ground shots, spends boost on long runs and returns to defend. |
| Pro | Anticipates wall rebounds, saves some boost for defence, flips into shots and jumps for low passes. |
| All-Star | Reacts fastest, covers the goal line and uses double jumps and boost to contest high balls at both ends, especially on Raised Goals. |

Each opponent drives the same car physics with the same speed and boost limits as you. Defend your own goal and score at the orange end. The goal that the ball enters determines the point, including own goals.

A goal counts once the whole ball is past the goal line. While the ball is in a goal mouth, the part past the line is tinted in that goal's colour: orange at the orange end, blue at yours. The tint covers the whole ball exactly when the goal counts. It follows each map's goal openings, shows in replays and on every peer, and works with every ball skin.

The [match opening](#cinematic-match-presentation) leads into a three-second countdown. Kickoffs alternate between diagonal and straight starting positions. The five-minute clock starts on the first ball contact and waits for contact again after each goal. At 0:00, play continues until the ball touches the floor or enters a goal. A tie leads to a fresh kickoff and sudden-death overtime. The overtime clock counts up. Press **Enter** or **A / Cross** after the result for a rematch.

Both cars use the same boost pads. A supersonic hit demolishes the other car. Both drivers see a burst of sparks and smoke at the point of impact. The car respawns after 3 seconds. Open **Esc / Menu** to pause and choose **Leave for Free Play** to abandon the duel. Use **M** or **X / Square** on pause or results to return to the main menu. Leaving a live duel asks for confirmation with Stay focused. Free Play keeps its own goal count. The practice reset is inactive during a match.

## Championship

Play a season against seven named rivals. You meet each of them once over seven rounds, at a different venue every time, while the other drivers play their own matches. Choose **Play → Championship**, or start the game with `-Championship` to open the season directly.

Pick a level for the whole season. It doesn't change the **Bot level** under **Against bots**. Every rival plays at that level with a few habits of their own.

| Rival | Car | Style | How to beat them |
|---|---|---|---|
| Apex | Kestrel | All-rounder. Covers the goal line and wastes neither time nor boost. | Take the safe shot and get back in goal early. |
| Nova | Vesper | High flyer. Goes up for high balls and never flips into a low one. | Keep the ball on the floor. |
| Blitz | Argent | Early challenger. Attacks the ball from far out and spends boost to get there. | Wait for the lunge, touch the ball past and use the space. |
| Vortex | Manta | Rebound reader. Drives to where the ball will be, off the walls included. | Stop the ball or turn it back. |
| Echo | Rampart | Goalkeeper. Drops back early and hoards boost for saves. | Build patiently and shoot from an angle. |
| Drift | Modern Rally | Powerslider. Carries speed through corners and slides into turns. | Change the ball's direction late. |
| Juno | Kestrel | Newcomer. Careful and a beat late. | Press from kickoff. |

The screen shows the table, the next rival with their style and venue, and the results of the last round. Choose **Play round** to start. A round is an ordinary [offline duel](#offline-1v1) on the Standard layout with sudden-death overtime, and the scoreboard names your rival. At the final whistle the other three matches are decided and you see your new rank and points. **Standings** returns to the updated table. To leave an unfinished round, pause and choose **Back to season**. When you return to **Play**, highlight **Championship** to see your next round and rival, or that the season is complete.

A win earns three points and a loss none. Drivers level on points are separated by their results against each other, then goal difference, then goals scored, then an order drawn at the start of the season. The table names the deciding rule. After round seven it marks the top four.

Leaving a match or closing the game costs nothing. That round waits to be played again from the start. Finished matches also count under **Vs bot** in [Career](#career). Each Career profile has its own season, and starting a new one asks before it replaces a season under way. Your own court and difficulty choices stay as they were. All cars and cosmetics stay unlocked.

Use the mouse, the arrow keys with Enter and Esc, or the D-pad with A / Cross and B / Circle.

Seasons are saved on this PC as **PaddleChampionship_<profile id>**. If a file is damaged or comes from a newer version, the game says so and leaves it alone until you start a new season. It then keeps the old file with the ending **_Backup**. Every file carries a checksum, so a scrambled one is refused before Unreal tries to load it.

Run `PaddleLeague.Championship` at a fixed 120 FPS for the rules, save files and a walkthrough of round one. `PaddleLeague.Championship.Flow` takes `-ChampionshipSeason` for all seven rounds, `-ChampionshipFull` for full five-minute matches, `-ControlScreens` for pictures, and `-ChampionshipRestart=1` then `=2` with the same `-UserDir` to continue after a restart.

## Controls

| Action | Keyboard | Default controller input |
| --- | --- | --- |
| Accelerate | W or ↑ | Right trigger |
| Reverse | S or ↓ | Left trigger |
| Steer | A / D or ← / → | Left stick |
| Powerslide | Space | LB / L1 |
| Boost | Left Shift | RB / R1 |
| Jump | E | A / Cross |
| Air pitch | W / S or ↑ / ↓ | Left stick up / down |
| Air yaw | A / D or ← / → | Left stick left / right |
| Air roll modifier | Left Ctrl | Unbound |
| Air roll left / right | Q / C | Left stick click / L3 and right stick click / R3 |
| Ball camera | V | Y / Triangle |
| Swivel camera (returns on release) | — | Right stick |
| Preview a respawn spot | Hold 1, 2, 3 or 4 during the respawn view | — |
| Rear view (hold) | B | X / Square |
| Reset the car and ball | R | View / Create |
| Pause offline or open settings online | Esc | Menu / Options |

New profiles and **Restore defaults** use the layout above. Existing saved bindings take priority. Esc closes one menu level at a time. At the main menu it asks before quitting. In Play In Editor, F1 remains available if the editor intercepts Esc.

On Windows the game uses XInput for Xbox pads and the [bundled SDL3 runtime](ThirdParty/SDL3/README.md) for DualShock 4 and DualSense. Connect the controller before launch or while playing. If both an Xbox device and a PlayStation pad are detected, Xbox takes priority to avoid double input from translation software. Disconnect the Xbox pad and disable any virtual Xbox device to use the native PlayStation path. Use `-NoPlayStation` to disable the SDL path for troubleshooting.

### Hit feedback

Every firm touch of the ball draws a burst where car and ball meet. Its size, brightness and duration grow with the hit, from a faint blink on a dribble touch to a wide ring with sparks on a full-speed shot, tinted with the hitting team's colour. The ball's seams light up on the same scale. The burst always leaves the ball's outline clear. During a carry it shows at most about twice a second.

Online, the host decides each hit and sends it to everyone. You see your own hits at once and other drivers' hits as soon as the host confirms them, each exactly once. Goal replays show them again.

Spectators answer big hits with a short swell on the **Crowd** slider, at most once every 2.5 seconds.

The controller you used last vibrates for your own ball hits, bumps, demolitions, boost starts, landings and goals. DualShock 4 and DualSense use the SDL path, Xbox pads use XInput. Vibration stops when you pause, open a menu, watch a replay, switch to another window, unplug the pad or leave the match. Set the strength under **Settings → Controller → Vibration**, from 0% (off) to 100%. It starts at 60%, and each change gives a short sample pulse on the controller in use. For testing, the console command `Paddle.Vibration 0.6` overrides the setting until you move the slider or restart.

The scales live in `PaddleHitFeel.cpp`, the vibration engine in `PaddleRumble.cpp`. Run `PaddleLeague.Feel` for strength scaling, rate limits, prediction against host confirmation, and vibration routing and stopping with a fake controller. `PaddleLeague.Settings.VibrationAndMusic` covers both settings rows. For images of a soft, medium and hard hit in `Saved/HitFeedback/Shots`, run `PaddleLeague.Feel.Review` with `-Training -HitScreens -PaddleStyle=Classic`, rendering enabled and `-UseFixedTimeStep -FPS=120`. Use `-HitCost` without a fixed time step to measure frame time.

### Free Play ball controls

Press **Esc** or **Menu / Options** to pause and see your ball controls, goal count, Settings and Main Menu. Select **Show while driving** to keep the guide on the pitch. **Unlimited boost**, under it, keeps the meter full in Free Play. It starts on and is saved. Lessons, training challenges and duels keep their own boost. Press Right to focus the switches, Up / Down to move between them, and Enter or A / Cross to toggle one. Press **Esc** or **Menu / Options** again to resume. Goals appear briefly after scoring.

| Action | Keyboard | Controller |
| --- | --- | --- |
| Take possession in front of the bumper | 1 | D-pad down |
| Start a dribble on the car | 2 | D-pad up |
| Pass the ball toward your car | 3 | D-pad left |
| Launch the ball up and away | 4 | D-pad right |
| Shoot toward the goal nearest the ball | 5 | B / Circle |

Tap **Right** and then **B / Circle** while the ball is high to practise an aerial save. Tap **Left** to call it back. The two placements match your speed. If a wall blocks one placement, the game tries the other. **R / View** still resets the car and ball together.

If you have assigned a shortcut to a driving or camera control, that binding wins and the Free Play guide shows the keyboard key instead. These shortcuts are inactive in menus, 1v1 and LAN.

### Settings

Open **Settings → Controls**. Ground actions are on the left and air and camera actions on the right. Each action has a **Main** and a **Backup** slot, and both work in play. The table shows keyboard keys after you press a key, and controller buttons after you use a controller. You can also click **Keyboard** or **Controller** below the table. Pick a slot with Left / Right, the D-pad or the left stick. Space or a right stick click also swaps slots. Then select it with a click, Enter or A / Cross and press the new key or button. Esc cancels. Use Delete, Y / Triangle or **Clear binding** to clear that slot.

Keyboard actions can share a key. Press it again to confirm a conflict. For example, changing acceleration leaves the original air pitch key intact. Keys 1–5 remain available for Free Play and respawn previews.

To add a second Jump button, open **Controls** with a controller, select Jump's **Backup** slot and press the new button. Either button works on its own. Holding both counts as one jump. Release both before pressing again for a flip. Every action has a Backup slot on both devices.

When a controller input is already assigned, **Share** (A / Cross or Enter) keeps both actions, **Swap** (X / Square or Space) exchanges the selected action with the one named in the prompt, and **Cancel** (B / Circle or Esc) leaves the layout unchanged. For example, assign Air roll to L2 / LT and share with Reverse, or to L1 / LB and share with Powerslide. Clearing one action leaves the others assigned.

**Restore defaults** resets both slots for the selected device. Changes save automatically.

<a name="audio-settings"></a>
Under **Audio**, drag a slider or press Left / Right to adjust **Master**, **Engine**, **Sound effects**, **Ambience**, **Crowd** or **Music**. Set **Crowd** to **0%** to silence spectators in the menu, on the court and after goals. The goal impact stays audible under Sound effects, alongside boost, jumps, dodges, landings, slides, pad pickups, ball impacts, demolitions and menu confirmation. You also hear the three nearest other cars, bots and online players alike: their engines on the Engine slider, and their boost, jumps, dodges and landings on Sound effects. They come from where each car is and stay quieter than your own car. Ambience controls the wind. All six levels apply locally. Music starts at 60%, the others at 100%. Older profiles keep their levels, get Music at 60% and start with Crowd at their saved Ambience level.

**Music** covers two original pieces in the same key and tempo. A warm synth loop plays on the home menu and all its pages, in the Garage, Career and the championship, and in the online lobby. Opening **View Career** at full time brings the same theme back until you return to results. It fades out as you start driving and picks up where it left off when you return. A quiet layer fades in for the last minute of a match and for overtime, and stops at the final whistle. It follows the match clock, so online every PC hears the same bar. Free Play, the [lobby warm-up](#lobby-warm-up), the tutorial, challenges and goal replays have no music.

In **Camera**, select a row with Up / Down and change it with Left / Right or the on-screen buttons. Down runs through the left column, then the right one. New profiles and **Restore defaults** use **Custom** with 110° horizontal field of view, 270 cm distance, 100 cm height, −3° angle, 0.40 stiffness, 7.00 swivel speed and 1.50 transition speed. Swivel pitch is inverted and ball cam uses Toggle on both devices. **Controller** holds steering and aerial sensitivity, stick response, the stick dead zone and vibration. New profiles and **Restore defaults** use a 20% dead zone. Profiles saved before 19 December keep their 40% until you change it or restore defaults. Restoring either tab leaves the other one, video settings and bindings alone.

**Steering sensitivity** controls steering on the ground and walls. **Aerial sensitivity** controls stick pitch, yaw and roll in flight. Both start at 1.00 and go up to 3.00 in steps of 0.05. Higher values reach full input sooner and can make a smaller stick movement trigger a flip. Keyboard, trigger and camera swivel inputs keep their usual response.

**Stick response** offers three options. **Per axis** preserves the original behaviour by applying the dead zone separately to each axis. **Circular** uses a radial dead zone and preserves the stick angle. **Square** uses the same radial dead zone and stretches the output to the edges of a square, so a full diagonal can reach 100% on both axes. If Steam Input already shapes your stick, disable that shaping when trying the native options.

Highlight one of these settings or **Stick dead zone** and press **A / Cross** or **Enter** to test the left stick without moving through the menu. Compare the raw position with steering and aerial output for the standard layout. Use the D-pad to switch rows and adjust values while testing. Press the same button again or Back to finish. Changing a camera preset keeps your stick settings.

The named **Default** preset still selects the original 90° camera. Try **Balanced** for 100° or **Wide Angle** for a higher 110° view. **Legacy** uses a shorter, softer camera. **Modern** sets the keyboard ball camera key (V by default) to Hold and leaves the controller setting unchanged. Selecting **Custom** keeps your current values.

- **Stiffness** controls how tightly chase cam follows turns and how far both cameras pull back at speed. Chase cam turns with a 75 ms time constant at 0.00, 38 ms at the default 0.40 and 22 ms at 1.00. At 0.00 the boom can extend by 114.7 cm. At 1.00 it stays fixed. **Transition speed** controls the switch between chase and ball cam. Set it to 2.00 for an instant switch.
- Both cameras blend between their surface view and their air view by one ground weight, as retail does. It rises at 2/s on the wheels and falls at 4/s in the air, and a jump counts as air from the press. A wave dash or wall dash that stays within about 15 cm of the surface, for under 0.15 s, keeps the surface view. A jump away from a wall reaches the air view in about 0.3 s.
- **Swivel speed** controls how quickly the right stick moves the view and how quickly it centers on release. Hold **B** or **X / Square** for rear view.
- Ball cam follows the retail rule. It turns straight toward the ball, easing in about 0.12 s, so a fast sideways ball runs briefly off centre. It holds your Angle setting until the ball is 22° above the lens, then tilts up with a growing share of the ball's height, up to 80% by 44°. A small bounce leaves the view alone, and a high ball sits above the middle and can move the car below the frame. The lens sits a boom length behind a focus at the camera height above the car. Near a wall it can glide sideways to keep the ball visible. Obstructing sections of the walls, goal frame and ceiling fade independently.
- **Demo transition time** controls the flight to the respawn point. **Preview spawn transition time** and **Change spawn preview time** control the first manual preview and the move between previews. Release the number key to return to the actual random spawn. Previewing a spot leaves the match unchanged.

Older saves keep the chosen field of view and stick dead zone. Distance is converted to the nearest 10 cm, height starts at 120 cm, and the old switch setting maps to transition speed. See the [camera research notes](Planung/RLFeelResearch.md#camera-settings-december-2026) for the measurements and approximations.

Choose **Settings → Interface → Boost meter** to preview and save **Slim bar**, **Arc dial**, **Rising segments** (default) or **Number only**. The same meter appears in Free Play, bot matches and multiplayer. Amber means 15 boost or less, grey means empty and twin chevrons indicate supersonic speed.

Under **Settings → Interface → Ball cam indicator**, choose **Sport badge** (default), **Focus icon** or **Off**. Both styles appear in the lower left while ball cam is active. The badge briefly shows the bound key or button and whether to hold or toggle it. The icon shows just the ball and focus brackets.

In **Video**, choose a display mode, a **Resolution**, a **Render scale** and a gameplay limit of **30, 60, 120, 144, 165, 200, 240 or 360 FPS**, **Match monitor** or **Uncapped**. The default is **200 FPS** with **VSync** and **Show FPS** off. On Windows, **Match monitor** uses the current refresh rate of the screen containing the game window.

**Resolution** lists the monitor's fullscreen modes below the desktop size, largest first, and defaults to **Native**. In **Fullscreen** it sets the picture size. In **Windowed** a chosen size becomes the window size when it fits the desktop, and **Auto** keeps the usual window a little smaller than the desktop. **Borderless** always uses the desktop size, so the row shows it greyed out. A saved size the monitor no longer offers falls back to Native. **Render scale** draws the 3D scene at **50, 60, 67, 75, 85 or 100%** (default) of the output size and upscales it with Temporal Super Resolution (`r.AntiAliasingMethod 4`). The menus and HUD are drawn by Slate at the full output size, so they stay sharp. The row shows the internal size, for example 67% of 3840x2160 is 2573x1449. The scale is applied as `r.ScreenPercentage` through the user settings, so it survives other setting changes. Neither row changes the frame limits.

**Menu & background limit** defaults to **60 FPS**. Choose 30, 60, 120 or Off. While Settings is open or the game is unfocused, the lower active limit wins. The gameplay limit returns when you close Settings and the window is active. **Show FPS** puts a counter in the upper right. **Restore defaults** on this tab resets only video settings. Display mode, resolution, frame limits and VSync apply in standalone play. The render scale also applies in fixed-clock tests, but not in the editor. The editor and fixed-clock tests keep their own frame timing.

Every touch gives the ball the car's speed plus an extra push of 55–65% of the speed difference, aimed from the car's centre of mass to the ball's and kept fairly flat, as in RocketSim. Corner and side hits keep most of their power, and the same approach always gives the same shot. Approach the ball slowly to push it along the floor. Even a soft touch sends a grounded ball rolling ahead of the bumper, so a dribble starts from a ball in the air: pop it up first, then drive underneath. A faster bumper hit lifts the ball for a shot. Clip it with a front corner for a lower, angled shot. To catch a falling ball, match its speed and position the roof just under the landing ring. Keep steering gentle to carry it. A sharp turn drops the ball, while jumping pops it up.

Hold **Boost** for extra forward acceleration. On a straight, throttle alone reaches about 14.1 m/s. At supersonic speed, 22 m/s, twin light trails mark the path of the rear wheels on the floor, banks, walls and ceiling, two chevrons light beside the boost meter and the view widens by another 5° over a fifth of a second, on top of up to 5° from speed. Above 21 m/s they hold until the state has lasted a second in all, work with no boost and ease off when the speed is lost. The trails stay where they were drawn and fade in place, so they never swing round with the car in the air. The car tops out at 23 m/s. Release boost and hold the accelerator to carry that speed on flat ground. Braking and sharp turns slow you down. The motor revs and shifts with road speed, and lifting the accelerator softens the exhaust sound.

You start with 33 boost. The 28 small amber pads add 12 and recharge in 4 seconds. The six large pads at the corners and midfield sides fill the tank to 100 and recharge in 10 seconds. Drive into either goal at speed to follow the curved back wall onto the goal ceiling and back out onto the field. Resetting practice restores the starting charge and refills the pads.

Tap **Jump** to hop, or hold it briefly to go higher. Press **Jump** again within 1.25 seconds for a second impulse in the direction the roof faces. Hold the left stick or movement keys in a direction on that press to flip forward, backward, sideways, or diagonally. The flip adds velocity along that direction. To cancel pitch, hold the opposite pitch input during the flip. A diagonal flip keeps rolling even with full pitch cancellation. A goal counts once the entire ball crosses the line and returns the car and ball to their starting positions.

To reach supersonic speed without boost, get up to full driving speed, jump, then tap **Jump** again with forward input. Land on the wheels and repeat. On keyboard, tap **E**, then **W + E** about a fifth of a second later. Release **W** while rotating if you need to avoid pitching into the ground.

Carry speed up a bank to drive on the wall. Steer along the wall or press **Jump** to push away from it. Ball camera keeps its distance near the wall and looks up or down the wall toward the ball. On keyboard, release **W** as you jump to keep the nose steady. Hold **W** in the air to pitch forward for landing.

Drive up a wall and follow the curve onto the ceiling. Release **W** once upside down. If you leave a wall or the ceiling without jumping, you can use one jump or flip at any time before landing.

For a **half-flip**, jump, then backflip with **S + E**. Cancel early, as the nose points up, by holding **W** until the flip torque ends: the cancel stops the flip's push, but the spin carries the car on until it is upside down. Once the nose points back, use **Q** or **C** to roll onto the wheels facing the other way.

If you land on your roof on level ground, tap **Jump** or hold accelerate or reverse to turn over. Hold accelerate or reverse on your side, nose or tail to roll back onto the wheels. Without input, a car on its side tips over by itself.

On the ground, hold **Powerslide** and steer to turn with less lateral grip. In the air, hold the **Air roll modifier** to roll with steering, or use either **Directional air roll** button while pitching and turning independently. Toggle **Ball camera** to follow the ball with the camera. The ring marks the ball's position on the surface below it. The two amber arcs beside it spread as the ball rises, finely over the first metre and more slowly for high balls. When the arc ends meet the pink notches, the ball is at normal carrying height on a roof.

A ball on your roof doesn't stay centred by itself. Once it moves off the middle it rolls toward that edge, so steer under it and adjust your speed to keep it.

If Unreal reports a build error, close the editor and run this from the project folder in PowerShell. Update the engine path if you chose a different install location.

```powershell
$project = (Resolve-Path .\PaddleLeague.uproject).Path
$engine = Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'
& (Join-Path $engine 'Engine\Build\BatchFiles\Build.bat') PaddleLeagueEditor Win64 Development "-Project=$project" -WaitMutex
```

## Native 4K graphics benchmark

Build the editor, close it, then run `.\Tools\BenchmarkGraphics.ps1` from the project directory on a 3840 × 2160 display. For the packaged Development build, add `-DevelopmentDir .\Build\Windows\Development`. Leave the game in focus for all ten launches. A complete run saves 30 rows in `Saved/StyleRuns/Graphics4K-*.csv` or `Saved/StyleRuns/Development/Saved/StyleRuns/` for the package.

To repeat one run, use `.\Tools\CaptureStyle.ps1 -Mode Fullscreen -Style Stadium -Preset Quality`. Choose Performance, Balanced, Quality or, for Stadium, Custom (Quality with flat grass and low environment detail). The [results and test conditions](Planung/Graphics4K.md) explain the fixed views, frame budgets and limits of this comparison.

## Playtest

1. Start play and check that the chase camera follows the car as you accelerate, steer, reverse, and powerslide.
2. Approach the ball slowly to push it, then reset and take a faster run at it. Verify that it rolls away after contact and rebounds off a wall.
3. Turn on ball camera, drive up either side wall, steer, jump off and land. Check that the ball stays visible throughout. Repeat on the curved corner and try climbing with chase camera.
4. Press **R** while the car and ball are moving. Both should return to their starting positions with their momentum cleared.
5. Hold **Boost** until the meter is empty, then drive across an amber pad to recharge.
6. Tap and hold **Jump** on separate attempts. Jump again in the air with the stick centered, then try a directional flip and cancel it by pushing the stick the opposite way.
7. Score at both ends in Free Play. Check that the counter increases once, the car keeps moving for one second and the car and ball then reset. Try skipping the wait with **R**.
8. Jump and try pitch, yaw, and both types of air roll. Toggle ball camera while moving around the ball.
9. Drive the ball up a side bank at moderate speed. Follow it up, jump off just as the car goes vertical and pitch forward to land.
10. Listen for shifts under throttle, a soft nozzle puff on boost taps, a fine continuous spray when held, a dry ball knock building into a heavier thump on hard shots, and a short wall rebound. Jump, dodge, land and powerslide through a pad. In a duel, check that a demolition sounds different from a ball hit. Opponent hits, ball bounces and demolitions come from their side of the screen and fade with distance, keeping about 40% at the far end of the pitch. The engine dips under big hits and the goal cheer. Check that the rear view returns to the previous camera.

After building the editor target, you can run the automated practice tests from the project folder. Use the same engine path as above.

```powershell
$project = (Resolve-Path .\PaddleLeague.uproject).Path
$engine = Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'
$editor = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
& $editor $project -game -NullRHI -NoGamepad -DisablePlugins=XInputDevice -Unattended -NoSound -stdout -UseFixedTimeStep -FPS=120 `
    '-ExecCmds=Automation RunTests PaddleLeague.Practice' `
    '-TestExit=Automation Test Queue Empty'
```

For automated Windows input tests, use both `-NoGamepad` and `-DisablePlugins=XInputDevice`. A live XInput controller can still operate rendered menus with `-NoGamepad` alone. Omit both flags for normal play.

Physics always runs in fixed steps of 1/120 s, whatever the frame rate. Driving, jumps, flips, ball contacts, boost pads and the bot all run inside that step (`APaddleGameMode::AsyncPhysicsTickActor`), so the same inputs give the same result at 60 fps or 240 fps. The screen shows positions smoothed between steps, about two steps behind the simulation.

`-UseFixedTimeStep -FPS=120` also makes the frame clock fixed, so input timing and results repeat exactly from run to run and don't depend on how busy the PC is. Without it, input lands on whichever physics step follows each frame, and the longer scenarios can differ slightly between runs. Use the filter `PaddleLeague` to run every test.

Use `PaddleLeague.Reference` to compare the physics with RocketSim (`c2baacb`) at native size, 1 cm per unit. These tests place the bodies inside a physics step and drive by step (`PaddleScript.h`), so they don't depend on the frame clock. They cover free flight and rebounds, the car at rest, throttle, braking and boost, turning, jumps, air control, dodges and flip resets, the supersonic state, recovery, touches, roof carries, bumps and demolitions, pads, scoring and spawn spots, court geometry and replays at different frame rates. Every expected value comes from RocketSim's constants or a calculation from its source, listed in `PaddleReference.h`. [PhysicsComparison.md](Planung/PhysicsComparison.md) has the before/after table.

To capture gameplay, replace `-NullRHI -NoSound` with `-RenderOffscreen -PaddleBallScreens -ResX=1280 -ResY=720 -ForceRes`. The BallPlay test writes images to `Saved/Screenshots/WindowsEditor`.

Use `PaddleLeague.Control` to check lateral framing and boost pickups. Add `-ControlScreens` with rendering enabled to capture both sides of a pass, a hood pickup and the settings menu.

Use `PaddleLeague.Practice.RoofDribble` for roof carries: a centred ball balancing, an uncorrected ball rolling off toward each edge, a carry kept by steering and speed corrections, and a carry onto the side banks. The roof push lives in `APaddleBall::ApplyBallControl`, with its constants in `PaddleBall.h`.

Use `PaddleLeague.Control.BallHeightCue` to check the ground marker that shows the ball's height. Add `-HeightScreens` with rendering enabled to capture normal carry and 20 cm higher in car cam and ball cam, plus the marker over a bank.

Use `PaddleLeague.Control.BallCamAndPickup` to check chase framing, ball tracking, switching, hold and swivel. `PaddleLeague.Practice.BallPlay` checks rear view and a wall aerial scripted by physics step, which plays identically at any frame rate, and `PaddleLeague.Practice.Shift01` checks right-stick orbit while walking. `PaddleLeague.Practice.ControllerBindings` tests presets, shared inputs, stick tuning, saving and restoring. `PaddleLeague.Settings.StickResponse` checks the dead zone, independent sensitivities and diagonal response. Run `PaddleLeague.Settings.Video` with `-CameraScreens` and rendering enabled for both ends of the camera settings list.

Use `PaddleLeague.Camera` for the view during wall play. `Motion` also scripts a floor wave dash, a wall dash and a bank wave dash in both cameras and checks that each one barely moves the view. `Enclosure` checks that the panels and nets cover the walls, corners, goal pockets and ceiling, fade locally and restore without changing collision. Classic has a solid room recessed 5 m behind the panels. `WallView` also measures how far the camera travels outside the boundary, including runs at the longest boom, and requires it to stay inside the recessed room. `WallView` replays climbs on both side walls, a corner, a goal back, a ceiling transition, a slow reverse, a jump off the wall and a roof carry, and measures ball framing, horizon roll, camera smoothness and which wall patches fade. `LocalFade` checks that the fading wall visuals never block traces or change collision, and that faded patches come back over time. Add `-WallViewScreens` with rendering enabled to capture each run. The fade lives in `PaddleSightFade.h`, which also explains how to register new court visuals with it. The fade belongs to the active visual style, and the tests gather the court from the arena's collision plus the style's visuals.

Use `PaddleLeague.Practice.Supersonic` for the supersonic cues. It runs boost-free at full speed on the floor and checks that the supersonic field-of-view bonus takes 0.2 s and the softest camera extends by 114.7 cm, that the state holds for the grace period after a small dip and ends at once after hard braking, that sliding sideways and travelling backwards count, and that repeated threshold crossings never jump the camera. It also checks that the trails sit behind the car, record only on a surface, stay frozen in the air through a jump with a half turn and never join a landing to the point before takeoff, that a reset clears them, that a high ball keeps the camera on its boom and wall contact limits the pullback, and that the bot draws trails but gets no camera response. Add `-SupersonicScreens` with rendering enabled to capture the ground, wall and spin views with the HUD chevrons. The trails are recorded in `APaddleCar::UpdateSpeedTrails`, the pullback is in `CalcCamera` and the chevrons are drawn in `PaddleControlsHUD.cpp`.

Use `PaddleLeague.Practice.Chassis` for the center of mass, body friction, and recovery from the roof and either side. `PaddleLeague.Practice.StuckRecovery` drops the car on its sides, nose, tail, roof and on the side bank, and checks that throttle or reverse rights it within a second and that a jump turns it off the roof. The auto-roll lives in `APaddleCar::UpdateAutoRoll`. `PaddleLeague.Practice.DirectionalFlips` checks the spin limit, pitch cancellation, and diagonal roll. `PaddleLeague.Practice.FlightAndRecovery` includes a half-flip landing.

Use `PaddleLeague.Practice.SpeedAndDodges` for the motor limit, a pair of boost-free flips and the separate ball speed limit. `PaddleLeague.Practice.CourtAudio` measures sound levels, distance fade and left-right panning, and the extra cost of three other cars on the audio thread. `PaddleLeague.Practice.OtherCarSound` checks a bot's engine and jump reach your mix in a duel. `PaddleLeague.Audio.DeviceSwap` moves the mixer to the Windows default output mid-session and checks that the car keeps rendering sound. Run it without `-NoSound`, because it skips when there is no audio output. `PaddleLeague.Audio.Music` checks which screens and match phases play music, and the seam, length and level of both pieces as the game decodes them. Add `-MusicCost` to compare frame cost with and without music, rendered, with an audio output and without a fixed time step. Add `-MotorPreview` to render a six-second sample of acceleration, three boost taps and a sustained press to `Saved/Motor.wav`, or `-HitPreview` for soft, medium and hard hits, two bounces and a goal over a slow cruise in `Saved/Hits.wav`.

Run `PaddleLeague.Duel.BotInputs` to compare reaction times, rebound routes and boost decisions. `PaddleLeague.Duel.BotTrappedBall` leaves the ball against side walls, beside both posts and in both corners, and checks that Amateur and All-Star bots reach it in time with at most one near miss. Add `-BotTrace` to log the bot's position, waypoint and recovery timers. `PaddleLeague.Duel.BotLevels` checks menu selection, saving and in-match moves on Raised Goals. Add `-ControlScreens` with rendering enabled to capture the difficulty selector.

Use the filter `PaddleLeague.Duel` for controlled match scenarios and `-PaddleDuelScreens` for screenshots. These tests set up specific strikes and move the clock close to zero to cover late goals and overtime. The separate filter `PaddleLeague.MatchDuration` runs the full five minutes without changing the clock. It alternates passive and boosted player kickoffs. Change `-FPS=120` to another rate, such as 60 or 240, to check that play is the same there. The bot steering lives in `PaddleBot.cpp` and the match rules in `PaddleGameMode.cpp`.

See the [Classic reference and capture instructions](Planung/ClassicBaseline/README.md) for the five repeatable camera views and 4K frame-time tests. Run `Tools/CaptureStyle.ps1 -Mode Probe` to check the [Blender asset workflow](Tools/Art/README.md) from the committed LFS packages.

Use `PaddleLeague.Fit` to measure car and ball visuals against the physics, and `Tools/CaptureStyle.ps1 -Mode Fit` for preview images. See [Tools/FitChecks.md](Tools/FitChecks.md).

Use `PaddleLeague.Style.Swap` for visual styles. In a paused duel with the car in the air and pads used, it cycles through both other courts and returns to the starting court and checks that bodies, velocities, mass, boost, pad timers, clock and score stay bit for bit, that no style or skin part collides with anything, that no components are left behind, and that a style that can't load keeps the current one.

Use `PaddleLeague.Settings.GraphicsModel` and `PaddleLeague.Settings.Graphics` for graphics quality. They cover the presets, the per-style choice, the Grass and Environment detail overrides, repairs of bad saved data, Video → Restore defaults, the frame caps, and migration from a save written by the build before graphics settings. Run `.\Tools\TestGraphicsRestarts.ps1` to check that the choices survive two real restarts. The model lives in `PaddleGraphics.h`.

Add `-Training` to skip the menu. Use `-PaddleStyle=BlueHour` or any of the other [venue names](#on-a-mac-with-the-editor-module-built) without spaces to override the saved court for this session. Automation runs start in training. `PaddleLeague.Settings.StyleSwitch` exercises the 39 style and preset combinations, glass and goal finishes, custom detail, save reload and a missing asset. `PaddleLeague.Menu.Flow` checks the parked preview, Settings, both game modes, the countdown and leaving a match.

The court's collision and boost pads live in `Source/PaddleLeague/Private/PaddleArena.cpp`, and its shared layout in `PaddleCourtGeometry.cpp`. Everything you see on the court belongs to the visual style: `PaddleCourtStyle.cpp` has the shared court art and `PaddleStyleClassic.cpp` the Classic lighting and venue. Car and ball looks are in `PaddleSkins.cpp`. Car acceleration and steering live in `PaddleCar.cpp` in the same folder. Ball contact and balance are in `PaddleBall.cpp`. The stereo mixer is in `PaddleAudio.cpp`. Its 44.1 kHz mono PCM recordings are staged from `Audio/`. See [recording credits and CC0 sources](Audio/Sources.txt).

The music rules and playback are in `PaddleMusic.cpp`. [RenderMusic.py](Tools/Audio/RenderMusic.py) composes and renders both pieces from oscillators and noise, without samples. After changing it, close the editor and run `.\Tools\Audio\BuildMusic.ps1` to render to `Saved/Music` and import them as RAD Audio, about 2.6 MB in the game. It needs Blender or another Python with numpy. Add `-RenderOnly` to listen to the WAV files first.

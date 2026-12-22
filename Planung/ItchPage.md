# itch.io page text

The description for <https://vibecoding67.itch.io/paddle-league>, live since 15 December 2026 and last updated for 0.17.0 on 22 December 2026. Keep it in step with the game. Paste the part below the line into **Edit game → Description**. The editor there is rich text, so paste rendered text (for example from GitHub's preview), not the Markdown source. It has no tables, so the page lists the controls as "controller · keyboard" bullets. Don't repeat the title: itch.io already shows it above the description.

Playtest builds are **Windows only**; Jona decided on 15 December 2026 not to ship Linux or macOS builds because all playtesters use Windows.

**Tagline** (Short description field, at most 120 characters): Car soccer for 1v1, 1v2 and 2v2 with friends or bots. Learn the wall rebound and play a championship season.

**Download & install instructions**

Extract the full Windows ZIP into a fresh folder. Read FriendsTerms.txt before opening PaddleLeague.exe. Keep the Engine and PaddleLeague folders next to it. Your settings are saved separately in `%LOCALAPPDATA%\PaddleLeague\Saved`.

If Windows reports a missing MSVCP or VCRUNTIME file, run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` once. Choose Learn to drive on the first screen to learn the controls, or Practice → Challenges for timed drills. For private 1v1, 1v2 or 2v2, install 0.17.0-friends.fb9254f on every PC. Open Play → Online with friends and compare versions before joining. See README.txt for hosting and joining.

## Upload channel

Since 0.12 the `windows` channel carries the private **Friends** build from `.\Tools\PackageWindows.ps1 -Friends`, so any player can host an online match. Push `Build\Windows\Friends` with `--userversion <ProjectVersion>-friends.<short commit>`. 0.17.0-friends.fb9254f went up on 22 December 2026 and replaced 0.16.3-friends.74a0fdf.

## Look and images (16 December 2026)

`Tools/MakeItchArt.ps1` builds the original page art in `Saved/ItchArt` from the latest `Tools/CaptureStyle.ps1 -Mode Review` renders of each court and the latest smoke-test menu screenshot. Regenerate and re-upload them when the courts, car or menu change visibly.

- **Edit game** uses `cover.jpg` (Alpine Dusk car with the two-tone logo). The Alpine Dusk raised goal and the new map selector lead the gallery, followed by the six original screenshots.
- **Edit theme:** colors BG `#08111f`, BG 2 `#0f1d33`, text `#d6e2f0`, link `#5fd4f4`, headers `#ffffff`, buttons `#ff7a1a`. Body font Lato (large), header font Saira Condensed (Google font). Banner `banner.jpg` (Stadium wall shot with the logo), replacing the page title. Background `background.jpg` (darkened Alpine Dusk sky), repeat None, Fixed.
- For 0.7.0 we used `RaisedMenu.png` from the Raised Goals practice test and `Style_AlpineDusk_GoalAngle.jpg` exported from the style capture with `-RaisedGoals`. The original goal PNG exceeds the 3 MB screenshot limit.

---

**Can you score off the wall?** Drive into the rebound and send the ball through a goal halfway up the arena wall. Learn the shot in the tutorial, then try it against a bot or up to three friends.

### What’s new in 0.17.0

- **Warm up together.** Drive on the court while your friends join. Goals don’t count, boost is unlimited, and you can ready up from the pitch.
- **Play a championship season.** Seven rounds against seven named rivals, each with their own car, habits and venue. Find it under **Play → Championship**.
- **Feel every hit.** Touches light up at the point of contact and grow with the strength of the shot. The crowd answers big hits, and your controller vibrates.
- **Hear the new music.** A warm synth loop plays in the menus, and a quiet layer joins for the last minute and overtime. Set it under **Settings → Audio**.
- **Find your way faster.** The menu is grouped into **Play**, **Practice**, **Garage** and **Career**. New players start with **Learn to drive** and a first match against an easy bot.
- **Watch the opening.** Every match starts with a short flyover of the venue and both teams. Press **Enter / A** to skip it.
- **Drive Argent.** This original silver coupe joins the Garage and replaces the earlier retro coupe.

### Play with friends on Windows

This private playtest is for invited players. Install **0.17.0-friends.fb9254f** on every PC. Check the version on the Online screen before joining. Older builds can’t join this room. Please keep the build and room code private.

1. Choose **Play → Online with friends → Host match**. Pick the format, map, arena, clock and series, then add bots to any empty seats.
2. Press **C** to copy the code and send it privately to your guests. They can paste it in **Online with friends** and select **Join match**.
3. Choose **Warm up** to drive while you wait. Pick teams and have everyone choose **Ready up**. The host needs to stay in the room.

Use **Change car** in the lobby or on the results screen. Quick Chat takes two taps within three seconds. In 2v2, press **1 → 1** or **D-pad Up → Up** to tell your teammate “I got it!” Send “GG!” to everyone with **2 → 4** or **Right → Left**. Hold **Tab** or **View / Create** to check match stats. The final scoreboard names the MVP.

### Practise on your own

**Tutorial**, **Challenges** and **Free Play** are under **Practice** on the main menu.

- **Tutorial** takes you from steering and boosting to a forward flip, your first goal and a finish on Raised Goals in seven short lessons.
- **Challenges** has eight 12-second drills, from Striker and Goalkeeper to Wall ride and Flip reset. Earn bronze, silver or gold and beat your best.
- **Free Play** gives you the whole court. Pause to see the five ball controls. Press **4** or **D-pad right** to launch the ball, then **5** or **B / Circle** to shoot at the nearest goal. Can you make the save?
- **Change court** pairs any of four maps with one of 13 venues. Press **C** or **X / Square** at home or in the Free Play pause menu. Defend two openings on Split Goals or watch the skate park change after each goal on Reshuffle.
- **Career** keeps your wins, streaks, fastest goal and last 12 results on this PC.

### In the Garage

Pair one of eight vehicles with one of six boost effects. **Done** and **Back** save both choices. Friends see your car, and the boost effect applies on your screen. The Bike is for offline play.

Equip **SHIFT-01**, slow down on level ground and press **T** or click both sticks to transform. Hold **Powerslide** to run, hold **Boost** to skate and press **Jump** to jump. Use the same control to drive again.

### Getting started

Extract the full Windows ZIP into a fresh folder or install through the [itch.io app](https://itch.io/app). Read **FriendsTerms.txt** before opening **PaddleLeague.exe**. The game is unsigned, so Windows may show a warning.

You’ll need 64-bit Windows 10 or 11, DirectX 12 graphics and about 470 MB for the installed game. Allow extra space for the ZIP.

### Default controls

**Controller · Keyboard**

- **Accelerate / reverse** — Right / left trigger · W / S
- **Steer** — Left stick · A / D
- **Jump** — A / Cross · E. Jump again while steering to flip.
- **Boost** — RB / R1 · Left Shift
- **Powerslide** — LB / L1 · Space
- **Air pitch / yaw** — Left stick · W / S and A / D
- **Air roll left / right** — L3 / R3 · Q / C
- **Ball camera** — Y / Triangle · V
- **Look behind** — Hold X / Square · Hold B
- **Reset in Free Play** — View / Create · R
- **Match stats** — Hold View / Create · Hold Tab
- **Pause / online settings** — Menu / Options · Esc

Rebind controls in **Settings → Controls**. Watch the cue beside your boost meter to see when you can flip. In **Settings → Interface**, you can turn the flip indicator and reset notice on or off separately. Set the strength of controller vibration in **Settings → Controller**.

### How did you score?

Tell your host which map you played and how the shot went in. If a car or the ball jumped unexpectedly online, include the match clock and whether you were hosting or joining. Press **F3** in a match for the connection readout.

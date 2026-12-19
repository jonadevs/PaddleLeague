# itch.io page text

The description for <https://vibecoding67.itch.io/paddle-league>, live since 15 December 2026 and rewritten for 0.16.3 on 19 December 2026. Keep it in step with the game. Paste the part below the line into **Edit game → Description**. The editor there is rich text, so paste rendered text (for example from GitHub's preview), not the Markdown source. It has no tables, so the page lists the controls as "controller · keyboard" bullets. Don't repeat the title: itch.io already shows it above the description.

Playtest builds are **Windows only**; Jona decided on 15 December 2026 not to ship Linux or macOS builds because all playtesters use Windows.

**Tagline** (Short description field): Car soccer with a twist. Ride the walls, score halfway up the back wall and take on your friends online.

**Download & install instructions**

Extract the full Windows ZIP before opening **PaddleLeague.exe**. Keep the Engine and PaddleLeague folders next to it. If you’re updating manually, extract into a fresh folder. Your settings are saved separately in `%LOCALAPPDATA%\PaddleLeague\Saved`.

If Windows reports a missing MSVCP or VCRUNTIME file, run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` once. To play together, everyone needs the same version. Check it on the Online screen.

## Upload channel

Since 0.12 the `windows` channel carries the private **Friends** build from `.\Tools\PackageWindows.ps1 -Friends`, so any player can host an online match. Push `Build\Windows\Friends` with `--userversion <ProjectVersion>-friends.<short commit>`. 0.16.3-friends.74a0fdf went up on 19 December 2026.

## Look and images (16 December 2026)

`Tools/MakeItchArt.ps1` builds the original page art in `Saved/ItchArt` from the latest `Tools/CaptureStyle.ps1 -Mode Review` renders of each court and the latest smoke-test menu screenshot. Regenerate and re-upload them when the courts, car or menu change visibly.

- **Edit game** uses `cover.jpg` (Alpine Dusk car with the two-tone logo). The Alpine Dusk raised goal and the new map selector lead the gallery, followed by the six original screenshots.
- **Edit theme:** colors BG `#08111f`, BG 2 `#0f1d33`, text `#d6e2f0`, link `#5fd4f4`, headers `#ffffff`, buttons `#ff7a1a`. Body font Lato (large), header font Saira Condensed (Google font). Banner `banner.jpg` (Stadium wall shot with the logo), replacing the page title. Background `background.jpg` (darkened Alpine Dusk sky), repeat None, Fixed.
- For 0.7.0 we used `RaisedMenu.png` from the Raised Goals practice test and `Style_AlpineDusk_GoalAngle.jpg` exported from the style capture with `-RaisedGoals`. The original goal PNG exceeds the 3 MB screenshot limit.

---

**Can you score halfway up the wall?** In Paddle League, you drive the striker. Carry the ball on your roof, flip into a shot or chase a rebound up the boards. Play alone, against a bot or with up to three friends online.

### Windows playtest 0.16.3

**Play with friends.** Open **Online** and choose **Host match** to get a private code. Press **C** to copy it and send it to up to three friends. They open **Online**, paste the code and choose **Join match**. In the lobby, the host picks 1v1, 1v2 or 2v2, the court, the clock and the series length. Bots can fill empty seats. Everyone needs version 0.16.3.

- **Tutorial** teaches driving, flips and a raised-goal rebound in seven short steps.
- **Challenges** offers eight 12-second drills, from Striker and Goalkeeper to Wall ride and Flip reset. Earn bronze, silver or gold and beat your personal best.
- **Free Play** gives you the whole court with unlimited boost. Pause to see the five ball shortcuts. Press **4** or **D-pad right** to launch the ball, then **5** or **B / Circle** to shoot it at the nearest goal. Can you make the save?
- **Play 1v1** puts you up against a bot for five minutes. Press **Left / Right** on that menu row to choose Rookie, Amateur, Pro or All-Star.
- **Change court** pairs four maps with 13 venues. Score halfway up the wall on **Raised Goals**, pick a side on **Split Goals**, or try **Reshuffle**, where the skate park rearranges itself after every goal. Every venue has its own goal celebration.
- **Garage** has eight vehicles and six boost trails. Every car handles the same and shares one hitbox. **SHIFT-01** folds into a robot on flat ground: press **T** or click both sticks, then run, skate and climb the walls.
- **Career** keeps your wins, streaks and fastest goals on this PC. After a goal, watch the instant replay or press **Enter / A** to skip it. Hold **Tab** in a match to see the scoreboard.

### Getting started

1. Download the Windows ZIP and extract the entire folder, or install through the [itch.io app](https://itch.io/app).
2. Open **PaddleLeague.exe**. The build is unsigned, so Windows may show a warning.
3. If Windows reports a missing MSVCP or VCRUNTIME file, run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` from the extracted folder and launch the game again.

You’ll need 64-bit Windows 10 or 11, a DirectX 12 graphics card and about 500 MB for the installed game. Allow extra space for the ZIP.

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
- **Scoreboard in a match** — Hold View / Create · Hold Tab
- **Quick Chat online** — D-pad twice · 1–5, then 1–4
- **Pause** — Menu / Options · Esc

Rebind controls under **Settings → Controls**. Each action has a main and a backup slot on keyboard and controller. **Settings → Controller** sets stick dead zones and separate steering and aerial sensitivity.

### What's your best shot?

Leave a comment with the court you played and how you scored. If a bounce felt wrong or the game crashed, tell us the court and what happened just before. For online issues, say who hosted and press **F3** to show the connection readout. For frame rate issues, please include your graphics card and FPS.

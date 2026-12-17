# itch.io page text

The description for <https://vibecoding67.itch.io/paddle-league>, live since 15 December 2026. Keep it in step with the game. Paste the part below the line into **Edit game → Description**. The editor there is rich text, so paste rendered text (for example from GitHub's preview), not the Markdown source. It has no tables, so the page lists the controls as "controller · keyboard" bullets. Don't repeat the title: itch.io already shows it above the description.

Playtest builds are **Windows only**; Jona decided on 15 December 2026 not to ship Linux or macOS builds because all playtesters use Windows.

**Tagline** (Short description field): Car soccer with a twist. Ride the walls, line up an aerial and score halfway up the back wall.

**Download & install instructions**

Extract the full Windows ZIP before opening **PaddleLeague.exe**. Keep the Engine and PaddleLeague folders next to it. If you’re updating manually, extract into a fresh folder. Your settings are saved separately in `%LOCALAPPDATA%\PaddleLeague\Saved`.

If Windows reports a missing MSVCP or VCRUNTIME file, run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` once. Choose **Free Play** or **Play 1v1** to start offline.

## Look and images (16 December 2026)

`Tools/MakeItchArt.ps1` builds the original page art in `Saved/ItchArt` from the latest `Tools/CaptureStyle.ps1 -Mode Review` renders of each court and the latest smoke-test menu screenshot. Regenerate and re-upload them when the courts, car or menu change visibly.

- **Edit game** uses `cover.jpg` (Alpine Dusk car with the two-tone logo). The Alpine Dusk raised goal and the new map selector lead the gallery, followed by the six original screenshots.
- **Edit theme:** colors BG `#08111f`, BG 2 `#0f1d33`, text `#d6e2f0`, link `#5fd4f4`, headers `#ffffff`, buttons `#ff7a1a`. Body font Lato (large), header font Saira Condensed (Google font). Banner `banner.jpg` (Stadium wall shot with the logo), replacing the page title. Background `background.jpg` (darkened Alpine Dusk sky), repeat None, Fixed.
- For 0.7.0, use `RaisedMenu.png` from the Raised Goals practice test and `Style_AlpineDusk_GoalAngle.jpg` exported from the style capture with `-RaisedGoals`. The original goal PNG exceeds the 3 MB screenshot limit.

---

**Can you score halfway up the wall?** In Paddle League, you drive the striker. Carry the ball on your roof, flip into a shot or chase a rebound up the boards.

### Windows playtest 0.7.0

**Try Raised Goals.** Press **Up** from Free Play on the main menu, then use **Left / Right** to change **Map** from Standard to Raised Goals. The bank runs under the goal, so a low shot can roll up the wall and come back into play. Try following it up for a second touch.

- **Free Play** gives you the whole court. Press **4** or **D-pad right** to launch the ball, then **5** or **B / Circle** to send it towards the nearest goal. Can you make the save?
- **Play 1v1** puts you up against the orange bot for five minutes. Collect boost, defend your end and break a tie in sudden-death overtime.
- **Settings → Video** lets you switch between Stadium, Alpine Dusk and Classic on either map. Try the four boost meters and pick the one you can read at speed.

This playtest is **offline**. The Online menu needs a separate setup that isn’t included in this download.

### Getting started

1. Download the Windows ZIP and extract the entire folder, or install through the [itch.io app](https://itch.io/app).
2. Open **PaddleLeague.exe**. The build is unsigned, so Windows may show a warning.
3. If Windows reports a missing MSVCP or VCRUNTIME file, run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` from the extracted folder and launch the game again.

You’ll need 64-bit Windows 10 or 11, a DirectX 12 graphics card and about 450 MB for the installed game. Allow extra space for the ZIP.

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
- **Pause** — Menu / Options · F1

Pause in Free Play to see all five ball controls. Turn on **Show while driving** to keep them on screen. You can rebind driving controls in **Settings**.

### What's your best shot?

Leave a comment with the map you tried and how you scored. If a bounce felt wrong or the game crashed, tell us which court you were on and what happened just before it. For frame rate issues, please include your graphics card and FPS.

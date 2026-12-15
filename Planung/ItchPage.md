# itch.io page text

The description for <https://vibecoding67.itch.io/paddle-league>, live since 15 December 2026. Keep it in step with the game. Paste the part below the line into **Edit game → Description**. The editor there is rich text, so paste rendered text (for example from GitHub's preview), not the Markdown source. It has no tables, so the page lists the controls as "controller · keyboard" bullets. Don't repeat the title: itch.io already shows it above the description.

Playtest builds are **Windows only**; Jona decided on 15 December 2026 not to ship Linux or macOS builds because all playtesters use Windows.

**Tagline** (Short description field): Fast, physics-driven car soccer: boost, jump, flip and ride the walls.

## Look and images (15 December 2026)

`Tools/MakeItchArt.ps1` builds all images into `Saved/ItchArt` from the latest `Tools/CaptureStyle.ps1 -Mode Review` renders of each court and the latest smoke-test menu screenshot. Regenerate and re-upload them when the courts, car or menu change visibly.

- **Edit game:** cover image `cover.jpg` (Alpine Dusk car with the two-tone logo) and six screenshots: the Alpine Dusk menu, Stadium wall ride, Alpine Dusk dribble, Stadium orange car, Classic dribble and Alpine Dusk wall.
- **Edit theme:** colors BG `#08111f`, BG 2 `#0f1d33`, text `#d6e2f0`, link `#5fd4f4`, headers `#ffffff`, buttons `#ff7a1a`. Body font Lato (large), header font Saira Condensed (Google font). Banner `banner.jpg` (Stadium wall shot with the logo), replacing the page title. Background `background.jpg` (darkened Alpine Dusk sky), repeat None, Fixed.
- In the browser, the upload buttons open a native file picker. An agent driving Chrome can catch the page's file input in JavaScript instead of letting it open, then pass the file to it.

---

**Fast, physics-driven car soccer. Boost, jump, flip and ride the walls to put an oversized ball in the goal.**

Paddle League is an offline playtest build. Practise on your own in Free Play or take on a bot in a five-minute 1v1. Every hit, bounce and wall ride comes from the physics, so what you learn carries over.

### What's in this build

- **Free Play:** drive, dribble and practise shots, aerials and wall rides at your own pace.
- **Play 1v1:** a five-minute match against a bot, with kickoffs, boost pads, demolitions and sudden-death overtime.
- **Three courts:** Stadium, Alpine Dusk and Classic. Switch any time in **Settings → Video**.
- **Graphics presets:** Performance, Balanced or Quality for each court, plus resolution, render scale and frame limits up to 360 FPS.
- **Controller first:** full gamepad support with rebindable controls. Keyboard works too.

### How to download and play

1. Click **Download** and pick the Windows file, or install it through the [itch.io app](https://itch.io/app) to get updates automatically.
2. Unzip the whole folder. Don't run the game from inside the zip.
3. Double-click **PaddleLeague.exe**.
4. Windows may show *"Windows protected your PC"* because the game isn't code-signed yet. Click **More info**, then **Run anyway**.
5. If it reports a missing MSVCP or VCRUNTIME file, run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` from the game folder once, then start the game again.

### Controls

| Action | Controller | Keyboard |
| --- | --- | --- |
| Accelerate / reverse | Right / left trigger | W / S |
| Steer, air pitch and yaw | Left stick | A / D, W / S |
| Jump, flip (jump again in the air) | A / Cross | E |
| Boost | RB / R1 | Left Shift |
| Powerslide | LB / L1 | Space |
| Air roll left / right | L3 / R3 | Q / C |
| Ball camera | Y / Triangle | V |
| Look behind (hold) | X / Square | B |
| Reset car and ball (Free Play) | View / Create | R |
| Pause and settings | Menu / Options | F1 |

Rebind controls in **Settings**.

### System requirements

- Windows 10 or 11, 64-bit
- A graphics card with DirectX 12
- About 400 MB of disk space
- A gamepad is recommended

### Feedback welcome

This is an early build. Please leave a comment with:

- what felt good and what felt off (driving, jumps, flips, wall rides, hitting the ball);
- any crashes or bugs, and what you were doing when they happened;
- your frame rate and graphics card, if you know them.

Settings are saved in `%LOCALAPPDATA%\PaddleLeague\Saved`.

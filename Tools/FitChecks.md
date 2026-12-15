# Car and ball fit checks

Development-only checks for the new car and ball ([plan section 2.3](../Planung/VisualStyles.md#23-car-and-ball-fit-checks)). They measure the visual parts a skin hangs on the car and ball against the physics in `PaddleCar.h` and `PaddleBall.h`. The physics stays as it is: chassis box 181 × 130 × 58 cm, wheel radius 25 cm, ball radius 137 cm.

The code is in `Source/PaddleLeague/Private/PaddleFitCheck.h/.cpp`; the tests are in `PaddleFitTest.cpp`. Everything is compiled only where automation tests exist (editor and Development builds), never in Shipping.

## Use it with the new car and ball

1. Build the new skin the usual way, in `PaddleSkins.cpp` or a new skin function. Body parts go under `Target.Root`, wheel parts on `Target.Hubs` (left rear, left front, right rear, right front). Hand the four boost plumes back in `Target.Plumes`.
2. Mark the two exhaust outlets. Either add sockets whose names start with `Exhaust` (for example `Exhaust_L` and `Exhaust_R`) to the body mesh in Blender or Unreal, or add the component tag `PaddleExhaust` to the outlet parts. Without a mark, the outlet check reports **unavailable**. It never passes silently.
3. Build the editor, then measure the live car and ball:

   ```powershell
   $editor = Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
   & $editor "$PWD\PaddleLeague.uproject" -game -NullRHI -NoGamepad -Unattended -NoSound -stdout -UseFixedTimeStep -FPS=120 -FitStrict `
       '-ExecCmds=Automation RunTests PaddleLeague.Fit' '-TestExit=Automation Test Queue Empty' -log=FitChecks.log
   Select-String Saved\Logs\FitChecks.log -Pattern 'LogPaddleFit'
   ```

   Every check prints one line with its status, expected value and actual value:

   ```
   FAIL  Wheel right front roundness | expected outer radius spread <= 0.50 cm | actual 2.50 cm (outline radius 22.50..25.00 cm, 32 outline points)
   FAIL  Wheel left front clearance to the body through steering | expected >= 0.00 cm at -28..28 deg | actual -12.23 cm at 28 deg, nearest body point (59.11, -42.44, -22.00) on ProceduralMeshComponent_44
   ```

   `-FitStrict` turns every failed check of the live car and ball into a test error. So is every **required** check that could not be measured: missing CPU mesh data, unmarked exhausts, an unreadable tyre or shell, or a report with no checks at all. A strict run therefore never passes without measuring. Each error names the check, what it needs and how to fix it. Only checks that genuinely don't apply are **optional**: today, uniform scale on wheels built from engine primitives. The report marks gaps `N/A (required)` or `N/A (optional)`.

   Without `-FitStrict`, `PaddleLeague.Fit.Current` reports failures as warnings and only logs unmeasured checks. That is because the Classic car predates these rules (see below), and because packaged builds normally have no CPU mesh data. Use `-FitStrict` for the new assets, in the editor. `PaddleLeague.Fit.Strict` proves these rules with synthetic reports.
4. Look at the result: `.\Tools\CaptureStyle.ps1 -Mode Fit` renders seven previews at 2560 × 1440 offscreen into `Saved/StyleRuns/<run>/`: front, side, rear, elevated, the front-left wheel at tyre height, the ball on the roof and the ball on the ground. Add `-Style Stadium` once Stadium exists. It runs without a desktop and takes about half a minute.

## What is checked

| Check | What it measures | Default tolerance | Proven today |
|---|---|---|---|
| Chassis box | Collision half extents (90.5, 65, 29) | 0.01 cm | Yes |
| Skin root | At the chassis origin, unrotated, unscaled | 0.05 cm | Yes, also an offset root |
| Hubs | Four hubs at X ±56.02, Y ±53.57, Z −32, unit scale | 0.05 cm | Yes |
| Wheel radius | Largest outline radius around the axle | ±0.5 cm | Yes, also a 27 cm fixture |
| Wheel roundness | Spread of the outline (convex hull seen along the axle) radii | 0.5 cm | Yes, also an oval and an off-centre wheel |
| Wheel centred | Outline centre against the hub | 0.5 cm | Yes |
| Uniform scale | Imported wheel meshes keep uniform scale | 0.1% | Yes with fixtures. Classic's engine primitives report N/A |
| Ground contact | Lowest tyre point at Z −57 at every 15° of spin | ±0.75 cm | Yes |
| Steering clearance | Body surface against each tyre's measured width profile, front wheels every 2° through ±28° | ≥ 0 cm | Yes, also a part in the wheel well |
| Body against the box | Front, rear, sides and roof against the collision box; left-right centring | 2 cm outside, 4 cm inside | Yes, also a long bumper |
| Boost plumes | Four plumes at Y ±30, Z −11.5, starting at X −89.5 | 1 cm | Yes |
| Exhaust outlets | Marked outlets on (−89.5, ±30, −11.5) | 1 cm | Logic proven with a fixture. **Needs the new body's sockets or tags** |
| LODs | Wheel radius, roundness and centring for every LOD of a static mesh | as above | Logic only. **Needs imported meshes with LODs** |
| Visual-only parts | No collision, no channel responses, no overlap events, no physics, no navigation, no welding | none allowed | Yes, also a colliding part |
| Mass | A skin never changes the chassis mass, centre of mass or inertia | exact | Yes |
| Ball | Collision radius 137, skin root at the centre, shell radius (median over 128 directions), no flat spots, proud details at most 2.5 cm, centred, visual-only | ±1 cm | Yes, also oval, 140 cm, off-centre and colliding fixtures |

`PaddleLeague.Fit.Checks` proves each check: a car and ball built exactly to the rules pass everything with nothing unavailable, and each deliberate mistake fails the checks meant to catch it and no others.

Geometry comes from each mesh's CPU vertex copy. The editor always has it. In a packaged build, only static meshes with **Allow CPU Access** have it; otherwise those checks report unavailable rather than passing. Run the fit checks in the editor. For this reason `PaddleLeague.Fit.Checks`, whose fixtures are engine shapes without CPU access, is compiled only into editor builds. A packaged Development game still runs `PaddleLeague.Fit.Current` as a report.

## What Classic shows today

`PaddleLeague.Fit.Current` on the current Classic car and ball (15 December 2026): 43 passed, 2 failed and 5 unavailable for the car; 12 passed and 1 failed for the ball.

- **Front tyres reach into the body at full lock.** Each front tyre passes up to 12.2 cm into the body loft (`BuildLoft` in `PaddleSkins.cpp`) near (59, ±42, −22) at 24–28° of steering. It's hidden inside the hull in play, so nothing looks wrong, but the new car needs real wheel wells.
- **Copper dots stand 3.15 cm proud of the ball** (140.15 cm against the 139.5 cm limit). That's the Classic design; the new ball's inlays should stay within 2.5 cm.
- **Not measurable on Classic:** no exhaust outlets are marked, and Classic shapes its wheels from engine primitives, so the uniform-scale check doesn't apply.
- Everything else fits: wheels are round at 25.00 cm and touch the ground within 0.05 cm through a full turn; the body is within 1 cm of the box on every side.

## Not covered

- Steering previews. The capture pins the car every frame, which resets its steering, so the clearance check covers steering numerically instead.
- Gaps between the tyres and the body seen from outside, team colours and the parked preview. Judge those from the previews.
- Visual changes during boost, air roll and a paused style change. `PaddleLeague.Style.Swap` covers the swap. Check the plume against the outlet in a rendered boost shot.

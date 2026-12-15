# Car and ball fit checks

Development-only checks for the car and ball ([plan section 2.3](../Planung/VisualStyles.md#23-car-and-ball-fit-checks)). They measure each skin against the current dimensions in `PaddleCar.h` and `PaddleBall.h`. Modern Rally's body and hubs use `APaddleCar::VisualScale` (about 0.6658). A 25 cm wheel in mesh space has a displayed radius of 16.64 cm. Orbit scales its mesh and inlays together to the 91.25 cm collision radius.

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

   Without `-FitStrict`, `PaddleLeague.Fit.Current` reports failures as warnings and only logs unmeasured checks. Packaged builds normally have no CPU mesh data. Use `-FitStrict` for the new assets, in the editor. `PaddleLeague.Fit.Strict` proves these rules with synthetic reports.
4. Look at the result: `.\Tools\CaptureStyle.ps1 -Mode Fit` renders ten previews at 2560 × 1440 offscreen into `Saved/StyleRuns/<run>/`: front, side, rear, elevated, both full-lock angles, rolled boost, the front-left wheel at tyre height, the ball on the roof and the ball on the ground. Add `-Style Stadium` once Stadium exists. It runs without a desktop and takes about half a minute.

## What is checked

| Check | What it measures | Default tolerance | Proven today |
|---|---|---|---|
| Chassis box | Collision half extents (60.25, 43.35, 19.33) | 0.01 cm | Yes |
| Skin root | At the chassis origin, unrotated, at the visual scale | 0.05 cm | Yes, also an offset root |
| Hubs | Four hubs at X ±37.30, Y ±35.67, Z −21.31, at the visual scale | 0.05 cm | Yes |
| Wheel radius | Largest outline radius around the axle in hub space | ±0.5 cm | Yes, also a 27 cm fixture |
| Wheel roundness | Spread of the outline (convex hull seen along the axle) radii | 0.5 cm | Yes, also an oval and an off-centre wheel |
| Wheel centred | Outline centre against the hub | 0.5 cm | Yes |
| Uniform scale | Imported wheel meshes keep uniform scale | 0.1% | Yes |
| Ground contact | Lowest tyre point at Z −37.75 at every 15° of spin | ±0.75 cm | Yes |
| Steering clearance | Body surface against each tyre's measured width profile, front wheels every 2° through ±28° | ≥ 0 cm | Yes, also a part in the wheel well |
| Body against the box | Front, rear, sides and roof against the collision box; left-right centring | 2 cm outside, 4 cm inside | Yes, also a long bumper |
| Boost plumes | Four plumes at Y ±19.97, Z −7.66, starting at or behind X −59.59 | 1 cm | Yes |
| Exhaust outlets | Marked outlets on (−59.59, ±19.97, −7.66) | 1 cm | Yes, both outlets tagged |
| LODs | Wheel radius, roundness and centring for every LOD of a static mesh | as above | Logic only. **Needs imported meshes with LODs** |
| Visual-only parts | No collision, no channel responses, no overlap events, no physics, no navigation, no welding | none allowed | Yes, also a colliding part |
| Mass | A skin never changes the chassis mass, centre of mass or inertia | exact | Yes |
| Ball | Collision radius 91.25, skin root at the centre, shell radius (median over 128 directions), no flat spots, details protrude at most 2.5 cm, centred, visual-only | ±1 cm | Yes, also oval, oversized, off-centre and colliding fixtures |

`PaddleLeague.Fit.Checks` proves each check: a car and ball built exactly to the rules pass everything with nothing unavailable, and each deliberate mistake fails the checks meant to catch it and no others.

Geometry comes from each mesh's CPU vertex copy. The editor always has it. In a packaged build, only static meshes with **Allow CPU Access** have it; otherwise those checks report unavailable rather than passing. Run the fit checks in the editor. For this reason `PaddleLeague.Fit.Checks`, whose fixtures are engine shapes without CPU access, is compiled only into editor builds. A packaged Development game still runs `PaddleLeague.Fit.Current` as a report.

## Modern Rally and Orbit in Classic

On 16 December 2026 the Mac editor passed all 50 car checks and 13 ball checks in strict mode at native scale in Classic, Stadium and Alpine Dusk.

- The front tyres have at least 0.67 cm of sampled clearance across the steering sweep. The rear tyres have 0.94 cm. Both titanium outlets sit on the boost origins.
- The median ball radius is 91.25 cm across 128 sampled directions. The inlays sit flush with the shell.
- The earlier primitive car had up to 12.2 cm of front wheel overlap and the old copper dots extended 3.15 cm beyond the ball. Those figures only apply to the original [baseline](../Planung/ClassicBaseline/README.md).

## Visual review

The fit previews pin the hubs at ±28 degrees for the two three-quarter views. The boost view holds the car at 42 degrees of roll with both plumes at full extension. These are fixed poses. Check motion, the camera and transitions in play. The paused swap test checks that the inlay colour survives rebuilding the skin.

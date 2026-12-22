# Match art in Blender and Unreal

## Garage bodies

![Blender preview, blue front and orange rear views of Vesper, Rampart and Manta from top to bottom](Lineup.jpg)

Each body has its own visual wheelbase, track and boost outlets. All three share the original 120.51 × 86.70 × 38.66 cm collision box, suspension and handling. The visible bumpers extend past the box and the flanks sit inside it, as on Kestrel.

| Body, top to bottom | Mesh length × width before visual scale | Width / length |
|---|---:|---:|
| Vesper fastback | 210.25 × 105.77 cm | 50.3% |
| Rampart pickup | 202.57 × 113.40 cm | 56.0% |
| Manta racer | 208.82 × 108.86 cm | 52.1% |

These are body mesh bounds with the wheels and outlets excluded. The proportions draw on the ground-view silhouettes in [Trelgne's Rocket League comparisons](https://www.esportstales.com/rocket-league/best-cars-and-hitboxes). Approximate visible width divided by length was 48–49% for Dominus, 52% for Octane and Breakout, and 56% for Road Hog. The fit test measures each assembled body including outlets against its design bounds and checks the physical chassis separately.

To regenerate these three body meshes, build PaddleLeagueEditor and run `.\Tools\Art\BuildMatchAssets.ps1 -Lineup -ToolsPort 58193` with an unused port in your worktree. [BuildLineup.py](Car/BuildLineup.py) exports the bodies and Manta’s original swept-spoke wheels. Vesper and Rampart use the Rally wheels.

For [strict fit checks](../FitChecks.md), add `-CarBody=Vesper`, `-CarBody=Rampart` or `-CarBody=Manta` to the editor game command. This startup override takes precedence over `-Kestrel`, `-ModernRally` and the saved choice. Launch normally to use the Garage selection.

## Argent

Select **Argent** in the Garage or launch with `-CarBody=Argent` for one session. The silver coupe carries team colours on its centre stripe, splitter, side skirts, rear bumper, wing and wheel caps. It is an original design and replaces the Hyundai N Vision 74 from 0.16.3. `PaddleSkins::ModelIndex` opens saves that used that car as Argent.

[BuildArgent.py](Car/BuildArgent.py) models the body and five-blade wheels. The body measures 218.5 × 102.6 × 65.2 cm before visual scaling. The wheelbase is 130 cm and the track is 80 cm. It uses the existing Rally boost outlets and match material.

The original collision box and suspension stay in place. At game scale the low roof sits 9.7 cm below the top of the box, so a carried ball can show a gap.

To rebuild just these two meshes, build PaddleLeagueEditor, close the editor in this checkout and run `.\Tools\Art\BuildMatchAssets.ps1 -Argent -ToolsPort 58194` with an unused port. Run the [strict fit checks](../FitChecks.md) with `-CarBody=Argent`.

## Kestrel playtest

[PlayKestrel.cmd](../../PlayKestrel.cmd) enters Free Play with Kestrel. [PlayGarage.cmd](../../PlayGarage.cmd) opens the main menu and respects the last equipped car. Both use `Saved/KestrelPlaytest`. They prefer a local Windows Development package and otherwise launch the built UE 5.9 editor game. Repackage if you have an older package.

New profiles and saves without a recognized body use Kestrel. **Garage → Equip** saves a stable identifier. Each player sees their choice on both teams. For a one-session override or a comparison run, launch with `-Kestrel` or `-ModernRally`. The orange and blue team parameters still come from `PaddleSkins::CarPaint`.

### Garage boost effects

**Garage → Boost** previews the selected effect on the parked vehicle, even while the game is paused. Done and Back store a stable boost ID in the local preferences separately from the body. The selection applies to cars on both teams on that player's screen. Existing saves without a selection keep Sunburst on Kestrel and Stock on other vehicles until a loadout is saved.

Launch with `-Training -CarBody=ModernRally -BoostEffect=TwinWraiths` to try a pairing without changing the saved selection. Valid effect IDs are `Sunburst`, `Riptide`, `StarNursery`, `Brushfire`, `TwinWraiths` and `Stock`. The older `-StockBoost` flag still takes precedence at startup.

[PaddleBoost.cpp](../../Source/PaddleLeague/Private/PaddleBoost.cpp) holds the roster and the shared world-space particle pool. Each effect uses one translucent mesh, a premultiplied material and the existing boost light. The heads follow the car's direction through its centre of mass and ease back into alignment with the wheels on landing. Stock uses the body's original cones instead.

The Match directory is always cooked. To regenerate the assets, build PaddleLeagueEditor, close the editor in your worktree, make the output assets writable if locked, and run these commands with an unused tools port. The first builds the shared noise texture and fire. The second builds the other four materials and dragon mask. Both use [BoostMaterial.py](BoostMaterial.py) for the material graph.

```powershell
.\Tools\Art\BuildMatchAssets.ps1 -Sunburst -ToolsPort 30681
.\Tools\Art\BuildMatchAssets.ps1 -Boosts -ToolsPort 30681
```

Run `PaddleLeague.Menu.Garage` to test the tabs, wraparound, saving with Back and save reload. Add `-GarageScreens` with rendering enabled to capture previews and test mouse clicks. The existing `PaddleLeague.Sunburst.Motion` test now exercises the current effect. For a live drive run `PaddleLeague.Sunburst.Review` with `-Training -BoostEffect=Riptide -SunburstScreens -UseFixedTimeStep -FPS=60` and an isolated user directory. Add `-SunburstMovie` to save every frame to the profile's `Saved/Sunburst` folder.

### Jump and flip effects

[Contact bursts](../../Source/PaddleLeague/Private/PaddleHitFeel.cpp) mark where a car hits the ball. To rebuild their material after editing [BuildHitBurst.py](BuildHitBurst.py), run `.\Tools\Art\BuildMatchAssets.ps1 -HitBurst -ToolsPort 30681` with an unused port. The mesh is a bowl built in code. The shader draws the ring and sparks on it and clears the outline of the ball along the line of sight.

[Air pressure](../../Source/PaddleLeague/Private/PaddleAirPressure.cpp) draws takeoff waves, neutral second jumps, flip sweeps, flip reset pulses and hard landings in a single translucent mesh per car. To rebuild the material after editing [BuildAirPressure.py](BuildAirPressure.py), run `.\Tools\Art\BuildMatchAssets.ps1 -AirPressure -ToolsPort 30681` with an unused port. The shader shares the existing Sunburst noise texture.

Run `PaddleLeague.AirPressure.Motion` to check the effect lifetime, orientation and resets. Run `PaddleLeague.AirPressure.Reset` to compare wheel contacts with and without a spent flip. Add `-ResetScreens -UseFixedTimeStep -FPS=60` with rendering enabled to capture the recovery in `Saved/ResetPulse`. For in-game captures run `PaddleLeague.AirPressure.Review` with `-Training -AirPressureScreens -UseFixedTimeStep -FPS=60` and rendering enabled. The test writes neutral, side, front, diagonal and landing shots to the profile’s `Saved/AirPressure` folder.

### Rebuilding from Stage 06

The runtime assets are in `Content/PaddleLeague/Styles/Match`. The external Stage 06 asset pack is only needed to regenerate them. Build PaddleLeagueEditor and close the editor in this checkout first. Make sure the Kestrel assets in your own worktree are writable and choose two unused ports.

```powershell
Expand-Archive -LiteralPath 'D:\Art\Kestrel-06-Assets.zip' -DestinationPath '.\Saved\Kestrel\Stage06'
.\Tools\Art\BuildMatchAssets.ps1 -Kestrel -Stage06 '.\Saved\Kestrel\Stage06' -ToolsPort 29751
.\Tools\CaptureStyle.ps1 -CarReview -Style Stadium -Kestrel -ToolsPort 29753
```

Pass the directory containing `Layout.json`, `FBX` and `Textures`. [The Blender adapter](Car/BuildKestrel.py) works on copies in memory and writes to `Saved/Art/Match`. It adapts the inner wheel wells, ducts and undertray for steering, separates the fixed brake hardware from the body and moves the outlet pivot to the boost origin. The steering brackets cancel wheel spin so the calipers follow the front wheels through turns.

The assembled car uses 158,915 triangles at full detail. The body, smoked glass and two outlets have four levels of detail. The four wheels and four brake assemblies keep their third level at long distance. Each component selects its level independently.

The materials sample the Stage 06 DirectX normals and local occlusion from UV0. Full-precision UVs 2–5 carry linear color, roughness, metallic, lamp intensity, paint mask and coat weight. These preserve thin trim and LEDs at a distance. Opaque smoked glass and clear coat combine arena lighting with a material-local horizon and soft strip reflection. Alpine Dusk retains its stylized paint override.

The visible car measures about 148 × 66 × 47 cm including the tires. The nose extends about 9 cm past the collision box and the tail about 19 cm. The body sides sit about 11 cm inside the box. The roof is about 10 cm below the physical top, so a carried ball can show a gap. Wheel contact rays, hitbox and camera remain unchanged. The [fit checks](../FitChecks.md) verify the visual envelope, component counts, brake orientation, steering clearance and boost alignment separately from the physics box.

## Modern Rally and Orbit

The playable cars and ball are in [Content/PaddleLeague/Styles/Match](../../Content/PaddleLeague/Styles/Match). Git LFS supplies the meshes and shared material. No Blender installation or runtime Python is needed to play. The packaging settings cook this folder explicitly because the skins load their meshes by name.

![Modern Rally taking both locks, boosting and carrying Orbit in Classic](ModernRally.png)

### Regenerate the meshes

Close Unreal Editor and build PaddleLeagueEditor Win64 Development. Run these commands in order from the project root.

```powershell
.\Tools\Art\BuildMatchAssets.ps1
.\Tools\CaptureStyle.ps1 -Mode Fit
```

The first command runs Blender 5.3 with factory settings in the background. [BuildMatchMeshes.py](Car/BuildMatchMeshes.py) writes six FBX files into `Saved/Art/Match`. [BuildMatchAssets.py](BuildMatchAssets.py) imports those files, checks the bounds, binds the shared material and saves the packages. Reimports reuse the material. The first creation of the material needs an offscreen renderer. Override the Blender executable with `-Blender` and Unreal Engine folder with `-Engine`.

The second command captures ten poses. Run the [strict fit checks](../FitChecks.md) before committing a change. Check the LFS packages and generators in together. Keep the FBX intermediates in Saved.

- Author in centimetres, +X forward, +Y right and +Z up. The generator converts to Blender coordinates before export. The body origin is the chassis centre. Each wheel spins around local Y and faces +Y. The left wheels use a 180° yaw. Each outlet origin is at the boost emitter.
- The assembled car uses 106,724 triangles at full detail and 12,778 at the longest distance. The body and both outlets get four levels of detail from Unreal's automatic reduction, switching at the same screen sizes as Kestrel. Automatic reduction pushed the tyre up to 2.5 cm out of round, so the generator builds the wheel's second and third levels itself with fewer segments and without the finest grooves. The strict fit checks measure the wheel at every level.
- Each mesh has one material slot. UV0 supplies tangents and UV1 is reserved. UV2 stores linear red and green, UV3 blue and roughness, UV4 metallic and emission, and UV5.x the tint weight. Avoid automatic Nanite simplification here. The first import changed the silhouette in the fallback mesh and lost surface data in the preview.
- The dynamic `Color` parameter supplies the team paint or inlay colour. Only tagged ball geometry receives touch updates. Hard contacts from 1,100 cm/s of normal velocity change trigger a quarter-second pulse. The marker and physics use their original components.

### First playable checks on 15 December 2026

All 35 editor tests passed with strict fitting at 60, 120, 200 and 240 fixed FPS. At 120 FPS the four shot summaries and wall-dribble camera summary matched the earlier validation log from the same day. The comparison used the recorded values at log precision.

The offscreen timing run used Classic at 3840 × 2160 and 100% render scale. The table compares [the original baseline](../../Planung/ClassicBaseline/Offscreen.csv) with [the first playable build](ModernRally-Offscreen.csv). It includes the change to Classic floor fill and directional shadows as well as both skins.

| View | Original median | New median | New p95 | New average FPS |
|---|---:|---:|---:|---:|
| Kickoff | 13.24 ms | 13.97 ms | 14.40 ms | 71.5 |
| Grass | 13.01 ms | 13.80 ms | 14.40 ms | 72.3 |
| Wall | 11.28 ms | 11.72 ms | 12.32 ms | 85.3 |

All three views stayed inside 16.67 ms at the 95th percentile. None met 5 ms. Budget for another measurement when the outdoor lighting, grass and style presets arrive.

## Development scale probe

This is a scale probe for change 02. The blue wedge belongs only in the development preview. It has no gameplay collision and its folder is excluded from cooking.

## Preview a checkout

Fetch the binaries with `git lfs pull` and build `PaddleLeagueEditor Win64 Development`. Run from the repository root in PowerShell.

```powershell
.\Tools\CaptureStyle.ps1 -Mode Probe
.\Tools\CaptureStyle.ps1 -Mode Screens
```

The first command launches the game with Python execution disabled, loads the two Unreal packages, checks the mesh bounds and material binding, waits for shader compilation and saves a 2560 × 1440 image under `Saved/StyleRuns/<run>/Style_Classic_Probe.png`. Look for a blue block with a sloping nose on the left. The second command produces the usual five [Classic reference views](../../Planung/ClassicBaseline/README.md) with no probe. Neither command calls Blender or uses an FBX.

## Regenerate the two assets

Only run this when updating or testing the pipeline. Close the project editor first so it has no unsaved changes to the probe packages. The scripts use Blender 5.3.1 and UE 5.9. Pass `-Blender` with the executable path or `-Engine` with the UE Engine directory for other install locations.

```powershell
.\Tools\Art\BuildStyleAssets.ps1 -VerifyReimports
```

Omit `-VerifyReimports` for one pass. Each pass starts a factory background Blender process, writes `Saved/Art/SM_ScaleProbe.fbx`, then starts a fresh Unreal Python commandlet with the plugin enabled for that process. The script replaces the probe assets in `Content/PaddleLeague/Styles/DevProbe/`. Reserve that folder for these two files. See `Saved/Logs/StyleAssets-<pass>.log` for the checks.

| Check | Expected result |
|---|---|
| Blender geometry | Metres, nose +X, up +Z. Apply unit scale on FBX export with forward −Y, up +Z, face smoothing and triangulation. |
| Unreal geometry | Centimetres. X and Z keep their sign and Y reverses. Dimensions 100 × 60 × 40. |
| Pivot | On the base. Local bounds from (−20, −10, 0) to (80, 50, 40) cm. The unequal offsets expose flipped axes. |
| Packages | Exactly `SM_ScaleProbe.uasset` and `M_ProbeBlue.uasset` under the same folder after every pass. |
| Material | One slot named `M_ProbeBlue` bound to the imported instance. Blender Principled BSDF Base Color maps to linear DiffuseColor (0.035, 0.28, 0.83). |

Commit the scripts as text and the two Unreal packages through Git LFS as configured in [the repository attributes](../../.gitattributes). Keep intermediate exports in Saved. Reimports can change timestamps and package hashes. Compare the checks above and the rendered result.

## Verification

On 15 December 2026, an import and two fresh-process reimports passed every check above. A fresh GitHub clone pulled the two LFS packages and built the Development editor target at `b814f25`. All 29 gameplay and style tests passed. After the preview command was updated to `490cff0`, run `20261215T012017Z_9FDC423F` rendered the saved probe below. Unreal logged Python disabled via `-DisablePython`. No Blender process or intermediate FBX was needed.

![Blue scale probe on the Classic court, rendered from the clean checkout](ScaleProbe.png)

The five ordinary Classic captures had no visible change on inspection. They varied slightly from the reference, as did a repeat before adding the probe. Each cell below is the mean absolute difference over all RGB channels and pixels on a 0–255 scale against [the change 01 reference](../../Planung/ClassicBaseline/README.md). Lower is closer.

| Run | Kickoff | Low dribble | Wall | Ball against sky | Ball shadow |
|---|---:|---:|---:|---:|---:|
| Earlier Classic repeat `20261215T010104Z_F1C061B3` | 0.656 | 0.472 | 0.453 | 1.063 | 0.464 |
| Clean checkout `20261215T011901Z_63FA1EEA` | 0.607 | 0.436 | 0.412 | 0.834 | 0.402 |

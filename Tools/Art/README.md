# Match art in Blender and Unreal

## Garage bodies

Use **Garage** from the main menu to equip a body for both teams on this device. Modern Rally is the default for new profiles. The roster in `PaddleSkins::Models()` pairs stable save identifiers with mesh names and wheel and exhaust positions.

![Blender preview, blue front and orange rear views of Vesper, Rampart and Manta from top to bottom](Lineup.jpg)

Each body has its own visual wheelbase, track and boost outlets. All three share the original 120.51 × 86.70 × 38.66 cm collision box, suspension and handling. The visible bumpers extend past the box and the flanks sit inside it, as on Kestrel.

| Body, top to bottom | Mesh length × width before visual scale | Width / length |
|---|---:|---:|
| Vesper fastback | 210.25 × 105.77 cm | 50.3% |
| Rampart pickup | 202.57 × 113.40 cm | 56.0% |
| Manta racer | 208.82 × 108.86 cm | 52.1% |

These are body mesh bounds with the wheels and outlets excluded. The proportions draw on the ground-view silhouettes in [Trelgne's Rocket League comparisons](https://www.esportstales.com/rocket-league/best-cars-and-hitboxes). Approximate visible width divided by length was 48–49% for Dominus, 52% for Octane and Breakout, and 56% for Road Hog. The fit test measures each assembled body including outlets against its design bounds and checks the physical chassis separately.

To regenerate these three body meshes, build PaddleLeagueEditor and run `.\Tools\Art\BuildMatchAssets.ps1 -Lineup -ModelContextProtocolPort 58193` with an unused port in your worktree. [BuildLineup.py](Car/BuildLineup.py) exports only the bodies. The wheels, outlets and material already ship in the Match folder.

For [strict fit checks](../FitChecks.md), add `-CarBody=Vesper`, `-CarBody=Rampart` or `-CarBody=Manta` to the editor game command. This startup override takes precedence over `-Kestrel` and the saved choice. Launch normally to use the Garage selection.

## Kestrel EV playtest

Double-click [PlayKestrel.cmd](../../PlayKestrel.cmd) to enter Free Play. The launcher prefers the local Windows Development package and falls back to the built UE 5.9 editor game. It stores preferences under `Saved/KestrelPlaytest`. The `-Kestrel` flag overrides the saved body at startup. To use the saved selection, launch the game normally.

The [Blender generator](Car/BuildKestrel.py) builds three meshes and assembles an editable geometry preview at `Saved/Art/Match/Kestrel.blend`. The match material reads the exported UV data in Unreal. After building PaddleLeagueEditor, run these from the project root with the editor closed.

```powershell
.\Tools\Art\BuildMatchAssets.ps1 -Kestrel
.\Tools\CaptureStyle.ps1 -Mode Fit -Style Stadium -Kestrel
```

Repackage to include new assets in an existing Windows build. The body with outlets measures approximately 142.7 × 72.7 cm. Its front projects 5.8 cm beyond the collision box, the rear projects 16.3 cm beyond it, and the sides sit 7 cm inside it. The physical wheel rays and collision box are unchanged. Run the [fit tests](../FitChecks.md) with `-Kestrel -FitStrict` for the intended overhangs, roof, steering and outlet checks. Repeat without `-Kestrel` to verify Modern Rally.

## Modern Rally and Orbit

The playable cars and ball are in [Content/PaddleLeague/Styles/Match](../../Content/PaddleLeague/Styles/Match). Git LFS supplies the meshes and shared material. No Blender installation or runtime Python is needed to play. The packaging settings cook this folder explicitly because the skins load their meshes by name.

![Modern Rally taking both locks, boosting and carrying Orbit in Classic](ModernRally.png)

### Regenerate the meshes

Close Unreal Editor and build PaddleLeagueEditor Win64 Development. Run these commands in order from the project root.

```powershell
.\Tools\Art\BuildMatchAssets.ps1
.\Tools\CaptureStyle.ps1 -Mode Fit
```

The first command runs Blender 5.3 with factory settings in the background. [BuildMatchMeshes.py](Car/BuildMatchMeshes.py) writes four FBX files into `Saved/Art/Match`. [BuildMatchAssets.py](BuildMatchAssets.py) imports those files, checks the bounds, binds the shared material and saves the packages. Reimports reuse the material. The first creation of the material needs an offscreen renderer. Override the Blender executable with `-Blender` and Unreal Engine folder with `-Engine`.

The second command captures ten poses. Run the [strict fit checks](../FitChecks.md) before committing a change. Check the LFS packages and generators in together. Keep the FBX intermediates in Saved.

- Author in centimetres, +X forward, +Y right and +Z up. The generator converts to Blender coordinates before export. The body origin is the chassis centre. Each wheel spins around local Y and faces +Y. The left wheels use a 180° yaw. Each outlet origin is at the boost emitter.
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

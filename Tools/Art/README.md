# Blender to Unreal development check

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

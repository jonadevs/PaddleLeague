# Claude overnight handover (15 December 2026)

This is the work on the Option C backlog from the night of 15 December 2026. Main was at `2149bba` when work started. Each task has its own branch and pull request, all left open for Codex. Nothing was merged into main, nothing was force-pushed, and no build or test output was committed.

## 1. Tasks

| # | Task | State | PR |
|---|---|---|---|
| 1 | Car and ball fit validation | Done; packaged-build fix added in the final session | [#18](https://github.com/jonadevs/PaddleLeague/pull/18) |
| 2 | Performance comparison and Classic cost investigation | Done | [#19](https://github.com/jonadevs/PaddleLeague/pull/19) |
| 3 | Intermittent `Camera.WallView` failure at 120 FPS | Investigated within the timebox; not reproduced; documented, no code change | This branch (TODO.md item 8) |
| 4 | Graphics settings tests for any active style | Done | [#20](https://github.com/jonadevs/PaddleLeague/pull/20) |
| 5 | `Tools/ValidateProject.ps1` | Done | [#21](https://github.com/jonadevs/PaddleLeague/pull/21) |

**Remaining:** nothing from the backlog. The follow-ups are listed under section 10.

## 2. Pull requests and merge order

1. [#18](https://github.com/jonadevs/PaddleLeague/pull/18) `tools/fit-checks`
2. [#19](https://github.com/jonadevs/PaddleLeague/pull/19) `tools/compare-performance`: **after #18**. One line conflicts in `Tools/CaptureStyle.ps1`, because both add a mode. Resolve it as `[ValidateSet('Screens','Probe','Fit','Fullscreen','Offscreen','Profile')]`.
3. [#20](https://github.com/jonadevs/PaddleLeague/pull/20) `tests/graphics-any-style`: independent.
4. [#21](https://github.com/jonadevs/PaddleLeague/pull/21) `tools/validate-project`: independent.
5. `docs/claude-handover`: this file and TODO.md item 8. Independent; no PR opened, so merge it or copy the notes as you prefer.

Every pair merges cleanly except #18 with #19 (checked with `git merge-tree`). All four code branches merged locally with that one resolution: see section 4.

## 3. Files and architecture decisions

**#18 Fit checks**
- **Files:**
  - `PaddleFitCheck.h/.cpp`: the measurements and the report.
  - `PaddleFitTest.cpp`: `PaddleLeague.Fit.Checks` (fixtures) and `PaddleLeague.Fit.Current` (live car and ball).
  - `Tools/FitChecks.md`: usage for Codex.
  - `CaptureStyle.ps1 -Mode Fit`: seven preview images.
  - `PaddleCar.h`: a read-only `GetBoostPlumes()`.
- **Development only:** everything sits inside `WITH_DEV_AUTOMATION_TESTS`.
- **Geometry:** read from the meshes' CPU vertex data. It's always there in the editor; packaged builds need Allow CPU Access, otherwise the check reports Unavailable instead of passing.
- **Roundness:** the convex hull seen along the axle, so spokes and rims inside the tyre don't count. Steering clearance uses each tyre's measured width profile.
- **Exhaust outlets:** must be marked with `Exhaust*` sockets or a `PaddleExhaust` tag; the check has no way to guess them.
- **`Fit.Current`:** warns by default, because Classic predates the rules. `-FitStrict` turns misses into errors for the new assets.

**#19 Performance**
- **Files:** `Tools/CompareStylePerformance.ps1`, `Tools/TestCompareStylePerformance.ps1`, `Tools/SummarizeGpuProfile.ps1`, `CaptureStyle.ps1 -Mode Profile -ExtraCommands`, `Planung/ClassicBaseline/PerformanceReport.md`.
- **Profile runs** are labelled mode `Profile` and never written to `Saved/StyleFrames.csv`, so experiments can't pollute the comparison history. Only profile runs may use a render scale other than 100%.

**#20 Graphics tests**
- **`PickRoles(Active)`** chooses the other and third styles from whichever style is active. The model test runs all three styles as active and pins the saved numbers of styles and presets.
- **Test code only.**

**#21 Validation**
- **Levels:** one script with cumulative Quick, Full and Release levels.
- **Packages** go to `Saved\ValidateBuild`, so the user's `Build\Windows` builds are never replaced.
- **Settings** in `Saved\Config` and `Saved\SaveGames` are backed up and restored.
- **The packaged game** is started with `Start-Process -Wait`.

## 4. Tests and measurements

| What | Result |
|---|---|
| Full suite on each branch (editor, NullRHI, 120 FPS) | #18: 34/34. #20 and #21: 32/32 |
| `PaddleLeague.Fit.Checks` | Passed. A car built to the rules: 50 checks, no failures. Each of 9 car faults and 4 ball faults fails exactly its own checks |
| `CaptureStyle.ps1 -Mode Fit` | Success, 7 images, about half a minute, offscreen |
| `TestCompareStylePerformance.ps1` | 17/17 |
| Graphics tests with a deliberate entry-swap bug | `Graphics` and `GraphicsModel` fail as they should. Restored afterwards |
| `TestGraphicsRestarts.ps1` | 3/3 steps |
| `ValidateProject.ps1 -Level Release` (main plus #21) | 13 passed, 1 skipped (interactive). The packaged Development suite ran 32/32 |
| All four code branches merged locally, `-Level Full` | 9 passed, 0 failed: 34/34 tests at each of 120, 60 and 240 FPS, the restarts and the probe. `-Mode Fit` also succeeds. Local branch `local/integration-check` only, not pushed |

## 5. Bugs and findings

- **Classic front tyres reach into the body:** up to 12.2 cm into the body loft at 24–28° of steering (`Fit.Current`). It's hidden inside the hull, but the new car needs real wheel wells.
- **Classic copper dots stand 3.15 cm proud of the ball**, above the 2.5 cm fit limit. That's the Classic design; documented only.
- **WallView Dribble divergence:** the single failing run differed from every passing run only in the Dribble part (966 frames instead of 970, the eye drifting 170 cm sideways). It was not reproduced in 18 further runs, including under CPU load and at 60 FPS; the test is otherwise deterministic. Details and what was ruled out are in TODO.md item 8.
- **Fixed in my own tooling before opening the PRs:**
  - The fit roundness first measured spokes (a false 23 cm reading).
  - `ValidateProject.ps1` first didn't wait for the packaged game.
  - `CompareStylePerformance.ps1` fell back to the newest run when `-Run` named an unknown one.

## 6. Performance (Classic, 4K, RX 9070 XT)

- **GPU-bound.** The GPU takes about 12 ms; the game thread 0.6–1.0 ms.
- **Kickoff split:**
  - TSR 4.25 ms: Epic anti-aliasing keeps the history at 7680×4320;
  - deferred lighting 4.0 ms: 29 light passes, including 26 rect strips with 8 shadowed;
  - base pass 1.4 ms;
  - SSAO 0.9 ms;
  - SSR almost free.
- **Measured savings:**
  - anti-aliasing High or TSR history at 100%: −1.5 ms;
  - no dynamic shadows: −1.45 ms;
  - no SSAO: −1.0 ms;
  - TSR flicker rejection off: −0.85 ms;
  - 67% scale: −5.0 ms;
  - 50% scale: −6.8 ms.
- **200 FPS:** reached only by High anti-aliasing, no shadows, no SSAO and 67% scale together: Kickoff 4.99 ms, Grass 4.87 ms, Wall 4.39 ms. P95 is still above 5 ms in Kickoff and Grass.
- **Order to investigate:**
  1. TSR settings per preset;
  2. fewer shadowed roof lights;
  3. SSAO on Low;
  4. base pass cost before Stadium adds detail.
- The full report, with each visual compromise, is in `Planung/ClassicBaseline/PerformanceReport.md` (#19).

## 7. Using the tools

```powershell
# Car and ball fit (see Tools/FitChecks.md)
.\Tools\CaptureStyle.ps1 -Mode Fit
# PaddleLeague.Fit with -FitStrict for the new assets (command in Tools/FitChecks.md)

# Performance
.\Tools\CompareStylePerformance.ps1 -List
.\Tools\CompareStylePerformance.ps1                     # newest run against the Classic baseline
.\Tools\CompareStylePerformance.ps1 -Against Previous -Markdown -Html
.\Tools\CaptureStyle.ps1 -Mode Profile -ExtraCommands 'sg.AntiAliasingQuality 2'
.\Tools\SummarizeGpuProfile.ps1

# Validation
.\Tools\ValidateProject.ps1                             # Quick
.\Tools\ValidateProject.ps1 -Level Full
.\Tools\ValidateProject.ps1 -Level Release
```

## 8. Limitations and assumptions

- **Fit checks:**
  - Exhaust marks, imported wheel meshes (uniform scale, LODs) and packaged-build CPU access can only be proven with the new assets.
  - There are no steering previews, because the capture pins the car each frame, which resets steering. Clearance is checked numerically instead.
- **Performance runs:**
  - All offscreen, while the PC may have been locked. Fullscreen adds about 0.2 ms; confirm presets with a fullscreen capture.
  - Each split comes from one profiled frame. The averages come from 10-second runs.
- **Graphics tests:** the live controller tests can only run with the style the session loads (Classic). The model test covers all three styles as active.
- **WallView:** the "outside input" explanation is a hypothesis, not proven. Nothing was changed.
- **Nothing ran interactively:** no keyboard or desktop input, no unlocking. `SmokeTestPackage.ps1` and the other checks listed by `-Level Release` remain manual.

## 9. Review carefully

- **#18:**
  - the tolerances in `FPaddleFitTolerances`;
  - whether warnings (not errors) for Classic in `Fit.Current` are right;
  - the convex-hull roundness measure.
- **#19:**
  - the changes to `PaddleStyleCaptureTest.cpp`, which only take effect behind `-StyleProfile`;
  - the meaningful-change rule (3% and 0.15 ms);
  - the report's recommendations, which are judgement calls about visual compromises.
- **#20:** `SameNonGraphics` lists the fields graphics must never touch. Extend it when new preferences are added.
- **#21:**
  - the focused test list;
  - the settings restore, which overwrites changed files in `Saved\Config` and `Saved\SaveGames` with the copies from the start of the run.

## 10. Next steps

1. Merge #18, then #19 (resolving the one line), then #20 and #21.
2. With #18 and #19 merged:
   - add `PaddleLeague.Fit` to the focused list in `ValidateProject.ps1`;
   - add a `CompareStylePerformance.ps1` step for the newest fullscreen run.
3. Decide the Low and Medium presets using the performance report, starting with TSR quality and render scale, then confirm with `-Mode Fullscreen` and `CompareStylePerformance.ps1`.
4. Codex's new car and ball: mark the exhaust sockets and run `PaddleLeague.Fit` with `-FitStrict`.

## Final session (15 December, 08:43–09:20)

The user allowed this session to run past the 09:00 reset to finish this task.

### Changes since the previous handover

- **#18:** new commit `b881dc5`. `PaddleLeague.Fit.Checks` is compiled only `WITH_EDITOR`, and `Tools/FitChecks.md` explains why.
  - *Reason:* combined release validation showed it failing in the packaged game. Its fixtures are engine basic shapes, and cooked games keep no CPU vertex copy of them, so every geometry check was "unavailable".
  - *Why not `EditorContext`:* that flag would also drop the test from our `-game` editor runs.
  - *Packaged builds:* `Fit.Current` still runs there, as a report.
- **#21:** new commit. `-Level Full` (and `-Level Release`) also runs the whole suite at **200 FPS**, the default frame cap. The README table says so.
- **PR comments:** #18 and #21 each have a comment describing the new commit.
- **Local branch:** `local/integration-check` merges #18 (with the fix), #19, #20 and #21. It stays local, not pushed.
- **Unchanged:** lighting, graphics, rendering defaults and gameplay. The lighting experiments below used console variables in temporary profile runs only.

### Combined release validation (all four PRs, `-Level Release`)

| Run | Result |
|---|---|
| 08:44, before the #18 fix | 13 passed, **1 failed**: the packaged suite 33/34, with `Fit.Checks` failing as described above |
| 08:56, with the #18 fix (`Saved\Validate\20261215-085601\Summary.md`) | **14 passed, 0 failed, 1 skipped** (interactive checks) |

**Details of the passing run**
- **Editor:** focused tests 7/7. Full suite **34/34 at each of 60, 120, 200 and 240 FPS**. Both `Fit.Checks` and `Fit.Current` pass, and so does `Camera.WallView` at every rate. Graphics restarts and the asset probe passed.
- **200 FPS:** all 34 tests pass, in both combined runs.
- **Packaging:** Development and Shipping packaged into `Saved\ValidateBuild`. Shipping layout correct. **No DevProbe files** in either build (the staging check plus a file scan).
- **Packaged Development suite: 33/33.** That includes `Fit.Current`; `Fit.Checks` no longer exists in cooked builds, by design.
- **Untouched:** `Build\Windows`.
- **Settings:** the editor build rewrites `EditorPerProjectUserSettings.ini`; the script put it back.

### Roof lighting: measured

**Method**
- Temporary `CaptureStyle.ps1 -Mode Profile -ExtraCommands ...` runs on the combined branch. Logs are in `Saved\PerformanceReports\ClassicProfile\Lighting\`. Nothing was saved to config.
- Each figure comes from one profiled frame. Run-to-run noise on the whole frame is about ±0.2 ms.
- Classic 4K offscreen, Kickoff view (GPU frame 11.99 ms). Grass is within 0.1 ms of Kickoff on lighting; Wall uses about 1.6 ms less.

**Where the 3.76 ms of direct lighting goes (Kickoff)**

| Part | Cost | How measured |
|---|---|---|
| Lighting from the 21 unshadowed lights (sun, 2 bounce lights, 18 strips) | 1.86 ms | `BatchedLights` |
| Lighting from the 8 shadowed strips, without their shadows | about 0.77 ms | With shadows off, the batch grows to 2.63 ms |
| **Shadow overhead of those 8 strips** (projection, a separate pass per light) | **about 1.13 ms** | Unbatched 1.89 ms minus the 0.77 ms |
| Shadow depth rendering (cached) | 0.20 ms | `ShadowDepths` (outside the 3.76 ms) |

**Per light**
- The cost follows **screen coverage**, not light count. Five batched lights cost 0.17–0.25 ms each (about 1.07 ms together); the other 16 cost 0–0.06 ms each (about 0.6 ms).
- Two of the 8 shadowed strips cost about 0.57 ms each, half of it shadow projection (`OnePassPointLightProjection`: rect-light shadows are cube shadow maps). The other six cost 0.08–0.18 ms each.
- The profiler names every light after its actor (`PaddleStyleClassic_0`), so which light is which is inferred, not measured. The expensive batched lights are almost certainly:
  - the sun, which covers the whole screen;
  - the two bounce lights: their 8,500 cm radius covers the whole arena, and the deferred pass shades every pixel inside that sphere even where the upward-facing rect light adds nothing;
  - the strips nearest the camera.

**Experiments (Kickoff / Grass / Wall, change in GPU frame)**

| Experiment | Lights pass | Frame | Look |
|---|---|---|---|
| `r.ShadowQuality 2` (cheaper shadow filtering, shadows kept) | −0.65 / −0.73 / −0.20 ms | −0.5 / −0.8 / −0.45 ms | Harder, less smooth shadow edges |
| `r.ShadowQuality 0` (no shadows) | −1.13 / −1.03 / −0.44 ms | −1.35 / −1.34 / −0.77 ms | Car and ball lose roof-light contact shadows |
| `r.UseClusteredDeferredShading 1` | no change | within noise | The renderer kept the batched path; no gain in this setup |
| Clustered + `r.ShadowQuality 2` | the same as `ShadowQuality 2` | | |

**Answers to the questions**
- **Which lights and features cost the time:** shadow projection from the 8 shadowed strips (about 1.1 ms), then a handful of screen-filling lights (sun, the 2 bounce lights, the nearest strips, about 1.1 ms). The 16 distant unshadowed strips cost only about 0.6 ms together. The light grid (0.08 ms) and shadow depths (0.2 ms) are minor.
- **Emissive replacement:**
  - *Good for the look, poor for light.* Without Lumen or baked GI, emissive surfaces light nothing.
  - *Best candidates:* the 16 distant unshadowed strips. They are cheap (about 0.6 ms) but contribute little lighting each: make them emissive diffusers and raise the intensity of a few remaining lights.
  - *Bounce lights:* likely the second-best target. They pay full-screen cost for fill light that the existing real-time sky light (or a small sky-light intensity increase) could approximate. This was not measured on its own and needs a code experiment with screenshots.
- **Static lighting:** the venue and its lights are spawned in C++ at runtime, so nothing can be baked without moving the venue into a level and building lighting. Cars and ball would still need dynamic shadows. It is not recommended as a quick win.
- **Fewer shadowed lights:** the biggest single lever that keeps shadows. Two lights carry half the shadow cost because they cover the most screen. Options:
  - shadows from 2–4 strips instead of 8;
  - or one shadowed key light over the pitch centre;
  - plus `r.ShadowQuality 2` on lower presets.
  This keeps ball and car contact shadows, which matter for reading ball height.
- **Stadium (outdoor, day):** the strip and bounce cost should not carry over. A daytime outdoor venue needs one shadowed sun (cascaded shadow maps: a full-screen projection plus cascade depth passes over a bigger venue) and the sky light. Expect roughly the cost of one or two of the big lights here plus shadow depths, not 3.8 ms; this is an estimate. Floodlit or night variants (Alpine Dusk, if lit by floodlights) inherit the per-light costs. Budget about 0.1–0.25 ms per unshadowed and 0.3–0.6 ms per shadowed light that covers much of the screen at 4K.
- **Optimisations most likely to keep the look:**
  1. **Shadows on 2–4 strips instead of 8:** keeps the contact shadows. Measure.
  2. **`r.ShadowQuality 2`** on Performance and Balanced: −0.5 to −0.8 ms, shadows kept.
  3. **Distant strips:** emissive diffusers plus slightly brighter remaining lights. Compare screenshots.
  4. **Bounce fill:** sky-light intensity instead of the bounce lights, or a much smaller bounce radius. Compare inverted-car and upper-bank screenshots.

  Items 1, 3 and 4 need code changes in `PaddleStyleClassic.cpp`, so they belong to Codex's art work; nothing was changed here.

### Pull request readiness

| PR | Ready? | Notes |
|---|---|---|
| [#18](https://github.com/jonadevs/PaddleLeague/pull/18) fit checks | **Ready** (with `b881dc5`) | Review the tolerances and the warning-only `Fit.Current` |
| [#19](https://github.com/jonadevs/PaddleLeague/pull/19) performance | Ready, **after #18** | Resolve the one `CaptureStyle.ps1` line (keep `Fit` and `Profile`). Capture changes sit behind `-StyleProfile` |
| [#20](https://github.com/jonadevs/PaddleLeague/pull/20) graphics tests | Ready | Test code only; passes in the editor and in the packaged game |
| [#21](https://github.com/jonadevs/PaddleLeague/pull/21) validation | Ready | Now covers 200 FPS; found the #18 packaged failure |

### Remaining concerns

- **WallView:** the earlier 120 FPS Dribble divergence is still unexplained (TODO.md item 8). It did not recur in any run tonight, including the combined runs at 60, 120, 200 and 240 FPS.
- **Lighting figures:** single profiled frames, offscreen. Which light is which is inferred from coverage, because every light carries the actor's name. Clustered deferred shading may need a startup setting rather than a console change; it was not pursued.
- **Interactive checks:** none done; `-Level Release` lists them.
- **`PerformanceReport.md` (#19):** it does not have these lighting results yet. Copy them in when merging, or after.
# Claude overnight handover (15 December 2026)

This is the work on the Option C backlog from the night of 15 December 2026. Main was at `2149bba` when work started. Each task has its own branch and pull request, all left open for Codex. Nothing was merged into main, nothing was force-pushed, and no build or test output was committed.

## 1. Tasks

| # | Task | State | PR |
|---|---|---|---|
| 1 | Car and ball fit validation | Done | [#18](https://github.com/jonadevs/PaddleLeague/pull/18) |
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

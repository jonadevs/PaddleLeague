# Claude handover (15 December 2026)

**Integrated on 15 December 2026.** PRs [#18](https://github.com/jonadevs/PaddleLeague/pull/18), [#19](https://github.com/jonadevs/PaddleLeague/pull/19), [#20](https://github.com/jonadevs/PaddleLeague/pull/20) and [#21](https://github.com/jonadevs/PaddleLeague/pull/21) are on `main` at `ac4609c`. Both `Fit` and `Profile` are available in `Tools/CaptureStyle.ps1`. The sections below preserve the original handover and subsequent corrections in chronological order. Earlier test counts and merge instructions describe the state at each checkpoint.

**Afternoon session.** For the controller defaults and the non-visual tasks merged as #24–#28, see the [afternoon session](#afternoon-session-15-december-controls-and-non-visual-tasks).

**Backlog session (18–20 December).** For the backlog work merged while Jona was away and what is still open, see the [backlog session](#backlog-session-1820-december).

Start with the [final release results](#combined-release-validation-final), [art validation guide](#for-codex-validating-new-car-ball-and-venue-art) and [corrected lighting report](ClassicBaseline/PerformanceReport.md#lighting-in-detail). The four fixed-step editor runs verify gameplay at those simulation rates. For measured rendering speed, see the [native fullscreen results](ClassicBaseline/README.md#fullscreen-baseline).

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
  - deferred lighting 4.0 ms: 29 light passes in view out of 31 lights (28 rect strips with 8 shadowed, 2 bounce lights, the sun; corrected in the final session);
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
## Codex review corrections (15 December, 09:15–09:45)

From now on, Claude handles technical development and Codex handles art, the visual work, review and integration. These corrections answer Codex's review of #18–#21.

### Changes and commits

| PR | New commit | What changed |
|---|---|---|
| [#18](https://github.com/jonadevs/PaddleLeague/pull/18) | `c517d8e` | **Strict fit validation:** each check is now required or optional; only uniform scale on engine-primitive wheels is optional. `PaddleFit::Judge`: without `-FitStrict`, the behaviour is unchanged (misses are warnings, unmeasured checks only logged), and packaged builds pass. With `-FitStrict`, misses, unmeasured required checks and an empty report are errors, each saying what is needed and how to fix it. Steering clearance now reports an unmeasured wheel instead of skipping it. New test `PaddleLeague.Fit.Strict`, synthetic, which also runs packaged; `Fit.Checks` asserts strict behaviour on the unmarked-exhaust fixture |
| [#19](https://github.com/jonadevs/PaddleLeague/pull/19) | `96c1fcf` | **Report corrected:** Classic creates **31** lights (28 strips with 8 shadowed, 2 bounce, the sun). After view culling a frame renders 29 (Kickoff), 28 (Grass) or 13 (Wall) light passes; "26 strips" was wrong. New section **Lighting in detail**, keeping measured results apart from estimates and hypotheses: cheaper shadow filtering, shadow projection, fewer shadowed strips, coverage and attenuation radius, emissive replacements, bounce alternatives, static lighting, Stadium and Alpine Dusk. Offscreen and fullscreen are kept separate |
| [#21](https://github.com/jonadevs/PaddleLeague/pull/21) | `6c1f1a8` | **A. Test runs:** pass only if Unreal's log shows the queue finished (`Found N`, `Queue Empty M`), N = M = results, no test started without completing, and exit code 0. Empty, malformed and missing logs fail. **B. LFS:** fails on missing tracked files, pointer files (marked `-` by git, or by content), a failed listing, or LFS rules with nothing listed; no Git LFS is Unavailable. **C. Debug files:** counted by extension. Windows PowerShell 5.1 ignores `-Include` with `-LiteralPath`, so all 29 Shipping files were counted; the real count is **0**. **D.** The PR description now lists 200 FPS and these fixes. Checks are in `Tools/ValidateProject.Checks.ps1`; `Tools/TestValidateProject.ps1` proves them with 23 synthetic cases |
| [#20](https://github.com/jonadevs/PaddleLeague/pull/20) | none | No changes |

Branch heads: #18 `e161078` (`c517d8e` plus a test-label fix: a synthetic `Fit.Strict` report used 91.25 cm instead of the real 137 cm ball radius; rebuilt, and `PaddleLeague.Fit` 3/3 passed), #19 `96c1fcf`, #20 `ca34424`, #21 `6c1f1a8`. Each PR has a comment describing its new commit.

### Test results

- **`TestValidateProject.ps1`:** 23/23. It also reads the real logs correctly: the 34-test editor run and the 33-test packaged run pass, and the 08:44 packaged run with the `Fit.Checks` failure still fails. The real LFS check sees 38 files; real Shipping debug files: 0.
- **#18 branch alone (editor):** 35/35 at 120 FPS.
- **`Fit.Current -FitStrict` on Classic:** fails as intended, on two clearance misses, the ball details and the unmeasured exhaust. Without `-FitStrict` it passes.
- **`ValidateProject.ps1` Quick** on the #21 branch: 3 passed.

### Combined Release validation (final)

`local/integration-check` was recreated from `origin/main` (`2149bba`), then #18, #19, #20 and #21 were merged in, with the `CaptureStyle.ps1` line resolved to keep both `Fit` and `Profile`. It is local only, not pushed. The project built, and `-Level Release` gave **14 passed, 0 failed, 1 skipped** (interactive), in `Saved\Validate\20261215-093503\Summary.md`:

- **Editor:** focused tests 7/7. Whole suite **35/35 at each of 60, 120, 200 and 240 FPS**, every run confirmed complete. Graphics restarts and the asset probe passed.
- **Packaging:** Development and Shipping both built into `Saved\ValidateBuild`. **Packaged Development suite 34/34**, including `Fit.Current` and `Fit.Strict`. Shipping layout correct, **0 debug files, no DevProbe files**.
- **User settings:** an SHA-256 fingerprint of `Saved\Config` and `Saved\SaveGames` before and after shows no existing file changed. The only additions are 15 `CrashReportClient.ini` files that Unreal creates per session. The editor build's change to `EditorPerProjectUserSettings.ini` was put back by the script.
- **Playable builds:** every file in `Build\Windows\Development` and `Build\Windows\Shipping` is unchanged (size and timestamp). Only Unreal's cook logs in `Build\Windows\FileOpenOrder` were rewritten, as on every package.
- **Interactive checks:** skipped, as instructed.

### Remaining concerns

- **Light identities:** per-light lighting costs are measured, but which light is which is inferred from coverage, because every light is named after its actor.
- **WallView:** the one-off Dribble divergence (TODO.md item 8) never recurred, including 4 × 35-test combined runs.

### Integration verification

The final code differs from the combined Release run at `8f5515e` only in the expected and displayed radius of a synthetic test example (137 cm). The integrated 120 FPS editor run passed 35/35, including all three fit tests. The validation script passed 23/23 synthetic cases and correctly rejected the earlier failed packaged run. All performance comparison self-tests passed. Interactive checks remain open.

## For Codex: validating new car, ball and venue art

Run everything from the project folder in PowerShell, with Unreal Editor closed. These steps assume #18–#21 are merged. Each command runs without the desktop.

### 1. Build the editor and check the project

```powershell
.\Tools\ValidateProject.ps1                  # Quick: prerequisites, LFS, editor build, focused tests (~1-3 min)
.\Tools\ValidateProject.ps1 -Level Full      # whole suite at 60/120/200/240 FPS, restarts, asset probe (~5 min)
```

### 2. Validate a newly imported car or ball (strict)

```powershell
$editor = Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
& $editor "$PWD\PaddleLeague.uproject" -game -NullRHI -NoGamepad -Unattended -NoSound -stdout -UseFixedTimeStep -FPS=120 -FitStrict `
    '-ExecCmds=Automation RunTests PaddleLeague.Fit' '-TestExit=Automation Test Queue Empty' -log=FitChecks.log
Select-String Saved\Logs\FitChecks.log -Pattern 'LogPaddleFit|Result=|Error:'
```

- **What runs:** `Fit.Current` measures whichever car and ball the session loads. Add `-PaddleStyle=Stadium` (or `AlpineDusk`) once that style skins the car.
- **Reading the output:** every check prints `PASS`, `FAIL`, `N/A (required)` or `N/A (optional)`, with the expected and actual value.
- **Strict mode:** with `-FitStrict`, a `FAIL` or `N/A (required)` fails the test. A strict run can't pass without measuring.
- **Expected failures today:** Classic still fails strict mode on its front tyres (12 cm into the body), the ball's copper dots (0.65 cm too proud) and the unmarked exhausts. A new car and ball should get **0 failed and 0 required N/A**.

### 3. Capture the fit previews

```powershell
.\Tools\CaptureStyle.ps1 -Mode Fit                      # Classic
.\Tools\CaptureStyle.ps1 -Mode Fit -Style Stadium       # once Stadium exists
```

It renders seven 2560 × 1440 images offscreen into `Saved\StyleRuns\<run>\`, in about 30 seconds: front, side, rear, elevated, the front-left wheel at tyre height, the ball on the car roof, and the ball on the ground. Steered wheels are not rendered (the capture pins the car); the strict fit check covers steering numerically.

### 4. Exhaust outlets

Mark both outlets one of two ways:
- **Sockets:** add sockets named `Exhaust_L` and `Exhaust_R` (any name starting with `Exhaust`) to the body static mesh, in Blender (an Empty named `SOCKET_Exhaust_L` exported with the FBX) or in the Unreal mesh editor;
- **Tags:** give the outlet components the tag `PaddleExhaust`.

They must sit within 1 cm of (X −89.5, Y ±30, Z −11.5) in chassis space, where the boost plumes start. Unmarked outlets are `N/A (required)`, which fails strict mode.

### 5. Wheels and steering clearance (checked by step 2)

| Check | Requirement |
|---|---|
| Radius | 25 cm ± 0.5 |
| Roundness | Outer outline seen along the axle, spread ≤ 0.5 cm |
| Centring | Centre within 0.5 cm of the hub |
| Pivot and axle | Pivot at the wheel centre, axle along Unreal Y |
| Scale | Uniform scale (an imported mesh with non-uniform scale fails) |
| Hubs | X ±56.02, Y ±53.57, Z −32; code-placed: attach to `Target.Hubs` |
| Ground contact | Lowest point within 0.75 cm of Z −57 at every spin angle |
| Steering clearance | Front wheels sweep ±28° in 2° steps: the body must never enter the tyre's measured width profile. Model real wheel wells; the failure names the nearest body point and part |
| LODs | Every LOD of a wheel mesh is checked for radius, roundness and centring |

### 6. Ball (checked by step 2)

| Check | Requirement |
|---|---|
| Collision | Collision radius 137 cm (code, unchanged) |
| Shell | Median shell radius 137 cm ± 1 |
| Flat spots | No direction below 136 cm |
| Details | Seams, inlays and dots at most 2.5 cm proud (≤ 139.5 cm) |
| Pivot and centring | Pivot at the ball centre, shell centred within 0.5 cm |
| Visual only | Every skin part has no collision and no overlap events |

### 7. Compare performance with Classic

```powershell
.\Tools\CaptureStyle.ps1 -Mode Offscreen -Style Stadium     # or -Mode Fullscreen (takes over the screen; not while away)
.\Tools\CompareStylePerformance.ps1                          # newest run against the committed Classic baseline of the same mode
.\Tools\CompareStylePerformance.ps1 -Against Previous -Markdown -Html
.\Tools\CaptureStyle.ps1 -Mode Profile -Style Stadium        # one ProfileGPU split per view
.\Tools\SummarizeGpuProfile.ps1
```

- **Capture modes:** compare offscreen with offscreen and fullscreen with fullscreen. The tool refuses mixed modes, resolutions or scales.
- **Budgets:** 5.00 ms (200 FPS, Low) and 16.67 ms (60 FPS, High) at 4K.
- **Lighting:** read `Planung/ClassicBaseline/PerformanceReport.md`, "Lighting in detail", before lighting a venue.

### 8. Which checks need editor-only geometry

- **Editor only:** every geometry check (wheels, steering clearance, body against the box, ball shell) reads the CPU copy of each mesh, which editor builds always have. `PaddleLeague.Fit.Checks` exists only in editor builds.
- **Packaged Development builds:** `Fit.Current` runs non-strict and reports geometry as `N/A`, unless a mesh has **Allow CPU Access**. Turn that on only if you really need packaged fit checks: it costs memory.
- **Always run strict fit checks in the editor**, as in step 2.
- **Without geometry:** hub positions, skin-root pivots, plumes, visual-only flags and mass are checked anywhere.

### 9. Blender constraints

- **Units and axes:**
  - Model in centimetres, or export at a scale where 1 Unreal unit is 1 cm.
  - Unreal axes are +X forward, +Y right, +Z up. Check the FBX forward and up settings with the previews.
  - Apply transforms before export.
- **Body:**
  - The pivot is at the chassis origin, the centre of the 181 × 130 × 58 cm collision box (half extents 90.5, 65, 29).
  - Bumpers, sides and roof sit at most 2 cm outside and at most 4 cm inside that box. The box is the hitbox: the body should read as the hitbox.
- **Wheels:**
  - Separate meshes, one per hub or one shared mesh.
  - The pivot is at the wheel centre with the axle along Y.
  - Keep uniform scale and the dimensions above.
- **Ball:** a separate shell, with the pivot at the centre.
- **No collision on visual meshes:**
  - Import without generated collision, or make sure the skin code sets them to no collision. The visual-only check catches collision, overlaps and physics.
  - The physics (mass, hitbox, wheel radius, ball radius) is code and must not change. A skin never changes mass or inertia, and the tests check that.
- **Development-only assets:** keep test or probe assets under `Content/PaddleLeague/Styles/DevProbe/`. `ValidateProject.ps1 -Level Release` fails if any of them ship.
- **Large binaries:** keep `.uasset`, `.fbx` and `.blend` files in Git LFS. `ValidateProject.ps1` fails on missing or pointer LFS files.

## Afternoon session (15 December): controls and non-visual tasks

While Codex was out of usage, Claude did the controller defaults and then the non-visual items from TODO.md. At Jona's request, PRs #24–#28 were merged into `main` with merge commits and no conflicts. The resulting `main` is at `7219193`.

### Pull requests

| PR | Task | State |
|---|---|---|
| [#24](https://github.com/jonadevs/PaddleLeague/pull/24) | Jona's controller layout as the default | Done and merged. New profiles and **Restore defaults** use it; saved bindings still take priority. |
| [#25](https://github.com/jonadevs/PaddleLeague/pull/25) | Natural wall-aerial test | Investigated, no code change. The natural version can't replace the placed ball yet. |
| [#26](https://github.com/jonadevs/PaddleLeague/pull/26) | Roof tests in rendered runs | Investigated, no code change. Not reproduced in 16 rendered runs. |
| [#27](https://github.com/jonadevs/PaddleLeague/pull/27) | Roof dribble measurements (item 6) | Done: [RoofDribbleMeasurements.md](RoofDribbleMeasurements.md) |
| [#28](https://github.com/jonadevs/PaddleLeague/pull/28) | Ball-height checks (item 7) | Done: two new checks in `PaddleLeague.Control.BallHeightCue` |

### The five non-visual items Jona approved

| # | Item | State |
|---|---|---|
| 1 | Roof dribble measurements (item 6) | **Done** (#27). Jona's playtest is still open. |
| 2 | Ball-height checks (item 7) | **Done** (#28). Contrast on grass and indoor flooring is still to judge by eye. |
| 3 | Settings independence tests (item 10) | **Not started.** Work stopped after item 2 at Jona's request. |
| 4 | First-launch migration to Stadium · Quality (item 10) | **Not started** |
| 5 | Matches that repeat exactly (fixed-rate physics) | **Not started** |

### Findings

- **Controller defaults:** one graphics test compared its old-save fixture against the current defaults and broke when they changed. It now checks the buttons the fixture stores.
- **Wall-aerial test:** without the placed ball, only the 1175 cm/s approach connects. At 1225 and 1350 cm/s the car meets the ball on the bank before the scripted jump height. Results also split between 60/120 and 200/240 FPS, because the test's driver reacts to the smoothed on-screen pose once per frame rather than inside the physics step. Details are in TODO.md.
- **Rendered roof tests:**
  - **Runs:** all four roof tests passed in 16 rendered runs, at 60 to 240 FPS, at 1280 × 720 and 2560 × 1440, in several test orders and with screenshot captures.
  - **Suspected race ruled out:** car and ball resets and launches are read in the physics step without going through the step input. A temporary log of all 127 of them showed each take effect on the same step in normal and rendered runs, so the race doesn't happen in practice.
  - **Side finding:** the WallView camera smoothness check failed once in a rendered full-suite run at 120 FPS. That is the one-off failure from TODO item 8, now also seen in a rendered run.
- **Roof dribble:**
  - A 30 cm side start on a parked car reaches the edge in 0.51 s, meeting the half-second target, and mirrored starts match.
  - The sides roll off faster than the hood or rear: 0.51 s against 0.64 s.
  - **Open question:** a ball 1 cm right of centre on a parked car rolls off after 2.3 s, but 1 cm left it stays on. Cause unknown.
- **Ball height:**
  - **Bounce:** dropped from 3 m, the reading matches the ball every frame and reaches zero at each bounce.
  - **Both arcs past the car:** during a roof carry, all 92 points of each arc are in view past the car and ball, in car cam and ball cam.
  - **Car bounds:** a car's combined bounds include its world-space speed trails, about 95 m long, so the check uses the car's own parts instead.

### Tests on the merged `main`

Built from `7219193` and run with the full suite (35 tests, `-NullRHI -UseFixedTimeStep`):

| FPS | Result |
|---|---|
| 60 | First run: 34/35. `RoofDribble.UncorrectedRollOff` failed "right 15 cm at 1400 cm/s: mirrored starts give mirrored paths". An identical rerun of the same build passed 35/35. |
| 120 | 35/35 |
| 200 | 35/35 |
| 240 | 35/35 |

**The 60 FPS failure looks like test variance, not a regression:**
- **Margin:** in the passing rerun, the right and left 15 cm runs differed by one 60 FPS frame in contact loss (0.017 s, limit 0.02 s) and by 3.7 cm at the exit point (limit 4 cm). The test samples once per frame, so at 60 FPS the check sits close to its limit, and the first run crossed it.
- **Not from today's merges:** the roof test and the physics are unchanged. Its throttle uses the accelerate binding, which is still the right trigger after #24.
- **Same build, different results:** the identical rerun passing shows that results can vary from run to run even with a fixed step and without rendering. This may be the same flakiness as *Roof tests in rendered runs*, so the note in TODO.md now records it.
- **Not fixed:** the test is unchanged. Options are to compare the mirrored runs on physics-step data rather than per-frame samples, or to find the run-to-run variation.

### Next steps for items 3–5

- **3. Settings independence:**
  - First list what `PaddleLeague.Settings.Graphics`, `Settings.GraphicsModel` and `Settings.Video` already cover; change 15 tested much of it.
  - Then add the missing cases from item 10: changing quality never changes the FPS cap or display settings, a failed load keeps the previous selection, and a paused match keeps its score, clock, velocities and boost across a swap.
- **4. First-launch migration:**
  - Saves without style fields already load as `NoStyleChosen` and fall back to the build's default style.
  - Prepare the switch so new players start in **Stadium · Quality** once Stadium ships, and add a test with a pre-style save.
  - It can't be switched on before the venue exists.
- **5. Matches that repeat exactly:**
  - Move the goal, kickoff and respawn decisions into the physics step, and add a test that plays the same scripted match twice and compares the results.
  - This changes *when* a goal registers by up to one physics step, so playtest afterwards.
  - The same work would let the wall-aerial test's driver act inside the step (#25).

### Notes

- The editor is built from the merged `main`.
- The `-PaddleBallScreens` runs rewrote the capture images in `Saved/Screenshots/WindowsEditor` (untracked).
- No user settings, saves or packaged builds were changed. The packaged builds in `Build\Windows` don't have the new controller defaults until they are packaged again.

## Backlog session (18–20 December)

Jona asked Claude to work through **Open work** in [TODO.md](../TODO.md) from top to bottom while away, merging each finished item to `main` and skipping anything that needs a playtest or Jona's judgement of how something looks. Status checked on 20 December 2026: everything from this session is on GitHub `main`, and no branch or working copy from it is left.

### Merged

| Commit | Change |
|---|---|
| `b0958b8` | Venue fixes |
| `c1057ac` | Reshuffle tuning |
| `cc48a72` | Training challenge previews show each drill's key moment |
| `c893e52` | Game sound keeps playing when Windows switches output device. The missing-sound report from the playtest was not reproduced, so its backlog item stays open |
| `d3f8c72` | Bots no longer circle or back away from a ball trapped at a wall or in a corner. The far corner went from 6.2 to 4.7 s; checked by `PaddleLeague.Duel.BotTrappedBall` |
| `0e92598` | Other players' hits, ball bounces and demolitions are panned to their side and fade with distance. Far sounds keep about 40% of their volume ("gentle fade", Jona's choice) |
| `672e1ba` | Modern Rally levels of detail: a distant car draws about 12,800 triangles instead of 106,700. The simpler wheels are built in Blender, because automatic reduction made the tyres out of round |
| `d32291f` | Classic lighting about 5 ms faster per frame at 4K (Kickoff 59 → 83 FPS). See [the lighting changes](ClassicBaseline/PerformanceReport.md#lighting-changes-on-18-december-2026) |
| `b8fa632` | Quick validation also runs the strict car fit checks and compares the newest fullscreen timing with the previous one |
| `4f09d60` | The wall-aerial test in `PaddleLeague.Practice.BallPlay` runs on physics steps and gives identical results at 60, 120, 200 and 240 FPS |

Two follow-ups this session added, opponent engine and boost sounds and the `Practice.Shift01` timeout at 240 FPS, were done separately in `5063160` and `74a0fdf`.

### Comparison images

The source captures were in working copies that have since been removed. Smaller copies are kept here:

- [Classic lighting](Backlog1218/ClassicLighting.jpg): five views, each in three versions. **base** is the old lighting, **comboB** the merged one, and **comboC** the merged one with four shadow-casting roof strips (1.2 ms slower and not visibly different). `L` is the average brightness of the view. The end wall behind the goal came out about 6% darker; elsewhere brightness stayed within 2%.
- [Modern Rally levels of detail](Backlog1218/RallyLevelsOfDetail.jpg): levels 0–3 side by side from three angles.

### Still open

**Open work** has five items, none of which an agent can finish alone:

- Watch a new player switch ball cam without coaching (needs Jona and a new player).
- Missing Windows sound (waits for it to happen again, with the log from that moment).
- Roof-carry tuning (waits for its native-scale playtest).
- Alpine Dusk painted-turf trial (a question of how it looks).
- Classic shadows and floor reflections (a question of how it looks).

**Tests still needed** has 119 hands-on checks. The ones this session added:

- Classic lighting: does the ball's shadow still show its height, and is the end wall too dark?
- Sound direction on headphones.
- Whether Modern Rally visibly pops when it switches level of detail.
- Bots at walls and in corners in a real match.

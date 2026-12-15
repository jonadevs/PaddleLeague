# Claude overnight handover (15 December 2026)

Work for the Option C backlog. Each task has its own branch and pull request, all left open for Codex. Main was at `2149bba` when the work started. This file is updated after each task.

## Status

| # | Task | State | PR |
|---|---|---|---|
| 1 | Car and ball fit checks | Done | [#18](https://github.com/jonadevs/PaddleLeague/pull/18) |
| 2 | Performance comparison and Classic cost report | Done | [#19](https://github.com/jonadevs/PaddleLeague/pull/19) |
| 3 | Intermittent `Camera.WallView` failure at 120 FPS | Investigated, not reproduced (documented in TODO.md item 8) | this branch |
| 4 | Style-independent graphics settings tests | Done | [#20](https://github.com/jonadevs/PaddleLeague/pull/20) |
| 5 | `Tools/ValidateProject.ps1` | Not started | |

## Task 1: car and ball fit checks

- **Branch:** `tools/fit-checks`. **PR:** [#18](https://github.com/jonadevs/PaddleLeague/pull/18), independent of the other PRs.
- **What it adds:**
  - `PaddleFitCheck.h/.cpp` measures the visual parts against the physics.
  - `PaddleLeague.Fit.Checks` proves each check with fixtures: a correct car and ball, and one fixture for each deliberate fault.
  - `PaddleLeague.Fit.Current` measures the live car and ball. It warns by default; `-FitStrict` makes misses errors.
  - `CaptureStyle.ps1 -Mode Fit` saves seven preview images offscreen.
  - Usage for Codex is in `Tools/FitChecks.md`.
- **Results:**
  - Full suite: 34/34 passed.
  - On Classic, the front tyres pass up to 12.2 cm into the body loft at full lock. It's hidden inside the hull.
  - The ball's copper dots stand 3.15 cm proud of the surface, above the 2.5 cm limit.
  - Both findings are documented only; Classic is unchanged.
- **Needs the new assets:**
  - exhaust outlet marks (`Exhaust*` sockets or `PaddleExhaust` tags);
  - imported wheel meshes, for the uniform-scale and LOD checks;
  - Allow CPU Access, for checks in packaged builds.
- **Review carefully:**
  - Roundness uses the outline seen along the axle (a convex hull), so a dent inside that outline is not caught.
  - Steering previews are not rendered, because the capture pins the car, which resets its steering. Clearance through ±28° is checked numerically instead.

## Task 2: performance comparison and Classic cost

- **Branch:** `tools/compare-performance`. **PR:** [#19](https://github.com/jonadevs/PaddleLeague/pull/19). Merge after #18: there is one conflicting line in `CaptureStyle.ps1`; keep both new modes, `Fit` and `Profile`.
- **`Tools/CompareStylePerformance.ps1`:**
  - compares a run against the committed baseline, the previous run, or any run;
  - shows Kickoff, Grass and Wall separately, with FPS, frame median and p95, game, render and GPU times, changes and percentages, and the 5.00 ms and 16.67 ms budgets;
  - refuses to mix capture modes, resolutions or scales;
  - reports bad data;
  - writes Markdown and HTML reports.
  - The self-test `Tools/TestCompareStylePerformance.ps1` passes 17/17.
- **Profiling:** `CaptureStyle.ps1 -Mode Profile [-ExtraCommands ...]` adds one ProfileGPU tree per view. These runs are labelled `Profile` and kept out of the history. `Tools/SummarizeGpuProfile.ps1` turns the log into a cost table.
- **Findings** (`Planung/ClassicBaseline/PerformanceReport.md`):
  - Classic is GPU-bound.
  - TSR costs 4.25 ms (Epic quality keeps its history at 8K); the 28 movable roof and bounce lights cost 3.7 ms (8 shadowed); the base pass 1.4 ms; SSAO 0.9 ms.
  - Measured savings: anti-aliasing High −1.5 ms, no shadows −1.45 ms, no SSAO −1.0 ms, 67% scale −5.0 ms.
  - All four together reach 200 FPS (Kickoff 4.99 ms, Grass 4.87, Wall 4.39), with p95 still above 5 ms in Kickoff and Grass.
  - Investigate first: TSR settings per preset, then fewer shadowed roof lights.

## Task 3: `Camera.WallView` at 120 FPS

- **Result:** not reproduced in 18 further runs, under CPU load and at 60 and 120 FPS; the test is deterministic. Only the Dribble run diverged in the single failing log.
- **Ruled out:** test order, FPS, thread timing, ball contact, teleport lag, sub-millimetre offsets.
- **Most likely cause:** outside input during that run. This is not proven, so no fix and no threshold change.
- Details are in TODO.md item 8, changed on this branch. The temporary experiment patch was not committed.

## Task 4: style-independent graphics tests

- **Branch:** `tests/graphics-any-style`. **PR:** [#20](https://github.com/jonadevs/PaddleLeague/pull/20), test code only and independent.
- **Roles:** the tests pick the other and third styles from whichever style is active.
- **Model test:** runs every style as the active one, and pins the saved numbers of styles and presets.
- **New checks:**
  - graphics choices leave video, caps, camera, the chosen style and bindings alone;
  - Video defaults keep camera settings and bindings.
- **Results:**
  - Full suite: 32/32 passed.
  - Real restarts: three steps passed.
  - A deliberate entry-swap bug fails both tests; the old tests could not catch it.
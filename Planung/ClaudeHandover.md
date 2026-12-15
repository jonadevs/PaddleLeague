# Claude overnight handover (15 December 2026)

Work for the Option C backlog. Each task has its own branch and pull request, all left open for Codex. Main was at `2149bba` when the work started. This file is updated after each task.

## Status

| # | Task | State | PR |
|---|---|---|---|
| 1 | Car and ball fit checks | Done | [#18](https://github.com/jonadevs/PaddleLeague/pull/18) |
| 2 | Performance comparison and Classic cost report | In progress | |
| 3 | Intermittent `Camera.WallView` failure at 120 FPS | Not started | |
| 4 | Style-independent graphics settings tests | Not started | |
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

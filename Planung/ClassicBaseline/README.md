# Classic reference · 15 December 2026

**Change 01 complete.** The native 4K fullscreen results below are the reference for later changes. Keep offscreen runs separate.

## Fullscreen baseline

[Raw frame times](Fullscreen.csv) · run `20261215T010723Z_653F2316` · Classic at 3840 × 2160 on the 240 Hz primary monitor. Rocket League was closed. Unreal verified the fullscreen viewport, 100% render scale, dynamic resolution off, VSync off and no frame cap. The tested game build includes the capture code at `5383124`.

| View | Frames | Median ms | p95 ms | Median GPU ms | Average FPS |
|---|---:|---:|---:|---:|---:|
| Kickoff | 745 | 13.45 | 14.05 | 12.25 | 74.5 |
| Grass at tyre height | 760 | 13.19 | 13.78 | 12.02 | 75.9 |
| Wall | 868 | 11.53 | 12.80 | 10.36 | 86.8 |

Average FPS is frames divided by elapsed time. All three p95 frame times were below the 16.67 ms target for 60 FPS. Every median exceeded the 5 ms budget for 200 FPS. Even GPU time alone exceeded that budget. Profile the GPU before expanding detail. This is the current Classic build at engine quality level 3, before the new graphics presets.

The first fullscreen attempt reported 2560 × 1440 due to desktop scaling. The runner now enables high-DPI mode for unattended Unreal and requests explicit fullscreen for this process only. Neither the rejected runs nor the offscreen timings are part of the baseline.

## Reproduce

Build the [editor target](../../README.md#playtest) in Win64 Development. In PowerShell from the project root, run one command at a time. Close other games and GPU workloads before profiling. Use a display supporting the selected resolution for fullscreen.

```powershell
.\Tools\CaptureStyle.ps1 -Mode Screens
.\Tools\CaptureStyle.ps1 -Mode Fullscreen
.\Tools\CaptureStyle.ps1 -Mode Offscreen
```

The [runner](../../Tools/CaptureStyle.ps1) defaults to Classic. Use `-Style Stadium` or `-Style AlpineDusk` once they are built. A fallback style fails the capture. The two automation tests require their matching flags. A normal test run never initiates a benchmark.

- **Screens** runs `PaddleLeague.Style.Samples -StyleScreens` at 2560 × 1440 offscreen with a 120 Hz fixed clock. Each pose settles for 60 frames. The camera, car and ball positions are specified in [PaddleStyleCaptureTest.cpp](../../Source/PaddleLeague/Private/PaddleStyleCaptureTest.cpp). These are staged reference views. BallSky faces the indoor ceiling in Classic. BallShadow faces the goal recess.
- **Fullscreen** and **Offscreen** run `PaddleLeague.Style.FrameTimes -StyleFrames` at 3840 × 2160 in real time. Each view warms for 2 seconds and records 10 seconds. Subjects are held in place while the world ticks. Compare against identical captures, since this includes the cost of the test harness.
- Capture processes ignore controller input and saved video preferences. The runner forces 100% render scale, dynamic resolution off, VSync off and no FPS cap. Normal launches retain player settings. Check the log for a successful test result even when the editor exits with code zero.
- Results go to `Saved/StyleRuns/<UTC timestamp and ID>/`. Completed timing runs also append to `Saved/StyleFrames.csv`. Median and nearest-rank p95 are in milliseconds. Game, render and GPU times overlap and should not be added.
- **Profile** is an offscreen timing run that also logs one `ProfileGPU` pass tree per view, after that view's measured frames, so the profile never changes the recorded times. Its rows are labelled mode `Profile` and stay in the run folder only, never in `Saved/StyleFrames.csv`. `-ExtraCommands` adds console commands for an experiment, and works only in this mode. `.\Tools\SummarizeGpuProfile.ps1` turns the log into a cost table per view.

## Compare runs

```powershell
.\Tools\CompareStylePerformance.ps1 -List                   # every run found, with mode, resolution and scale
.\Tools\CompareStylePerformance.ps1                         # newest run against the committed Classic baseline of its mode
.\Tools\CompareStylePerformance.ps1 -Against Previous       # newest run against the run before it with the same settings
.\Tools\CompareStylePerformance.ps1 -Mode Fullscreen -Against Previous   # newest fullscreen run, even if an offscreen run is newer
.\Tools\CompareStylePerformance.ps1 -Run <id> -Against <id> -Markdown -Html
```

The [comparison](../../Tools/CompareStylePerformance.ps1) reads `Saved/StyleFrames.csv`, every `Saved/StyleRuns/*/StyleFrames.csv` and the two committed baselines.
- **Per view:** Kickoff, Grass and Wall are compared separately. For each it shows:
  - average FPS;
  - frame median and p95;
  - game-thread, render-thread and GPU medians, plus GPU p95;
  - before, after, change and percentage for each;
  - the 5.00 ms (200 FPS) and 16.67 ms (60 FPS) budgets.
- **Meaningful change:** a change counts when it is at least 3% and 0.15 ms (`-ThresholdPercent`, `-MinMs`). Regressions are red, improvements green.
- **Mode:** without `-Run`, it judges the newest run of any mode. `-Mode Fullscreen`, `Offscreen` or `Profile` picks the newest run of that mode instead. [ValidateProject.ps1](../../Tools/ValidateProject.ps1) uses `-Mode Fullscreen`, so offscreen results never stand in for a fullscreen check.
- **Refusals:** it refuses to compare different capture modes, resolutions or render scales. `-AllowMismatch` shows them anyway, with every row labelled NOT COMPARABLE.
- **Data problems:** missing views, unreadable numbers, missing GPU times, impossible medians and runs whose views disagree on settings are listed.
- **Reports:** `-Markdown` and `-Html` write reports to `Saved/PerformanceReports`. The HTML has inline charts and needs no internet.
- **Exit codes:**
  - 0: compared;
  - 1: nothing to compare;
  - 2: compared with data problems;
  - 3: a meaningful FPS, frame or GPU regression, with `-FailOnRegression` only.
- **Self-test:** `.\Tools\TestCompareStylePerformance.ps1` runs 19 synthetic cases.

## Environment

- Game source `db355bb` plus change 01 instrumentation on `test/classic-baseline`. Original Classic artwork and gameplay, Unreal Engine 5.9.0 build 61469031, Win64 Development Editor in standalone game mode.
- Windows 11 build 26300.10075, Ryzen 7 7800X3D, 31.1 GiB usable RAM, Radeon RX 9070 XT, driver 32.0.32029.2010, D3D12, quality groups at level 3, TSR, no sound.
- The fixed-step NullRHI suite passed 29/29 tests at 120 Hz both before and after the change. This includes Practice, Duel, Settings.Video, Style.Swap, Enclosure, LocalFade, WallView and MatchDuration. Earlier reports of order-sensitive rendered roof tests remain separate from this headless result.

## Reference views

Run `20261215T005812Z_160C12B8`. All five images were inspected after camera validation was added. The initial trial held a stale view and a subsequent run was interrupted by a pause. Neither trial contributed data below.

| Kickoff | Low dribble |
|---|---|
| ![Kickoff](Style_Classic_Kickoff.png) | ![Carry](Style_Classic_LowDribble.png) |
| **Wall** | **Ball against ceiling** |
| ![Wall](Style_Classic_Wall.png) | ![High ball](Style_Classic_BallSky.png) |

![Ball near the goal recess](Style_Classic_BallShadow.png)

## Offscreen trial

[Measured frame times](Offscreen.csv) · run `20261215T005841Z_A1901922`. Another game was open. The primary desktop was 2560 × 1440 and the second desktop 1920 × 1080. The test verified a 3840 × 2160 offscreen viewport. Treat these numbers as a check of the measurement process only.

| View | Frames | Median ms | p95 ms | Average FPS |
|---|---:|---:|---:|---:|
| Kickoff | 755 | 13.24 | 13.81 | 75.5 |
| Grass at tyre height | 767 | 13.01 | 13.76 | 76.6 |
| Wall | 887 | 11.28 | 11.78 | 88.7 |

Use the [measurement protocol](../VisualStyles.md#evidence-for-each-change) for comparisons. Record any hardware, driver or settings changes.

The [4K cost investigation](PerformanceReport.md) splits the Classic frame by pass and measures what each setting would save.

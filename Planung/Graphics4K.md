# Native 4K graphics · 16 December 2026

**Alpine Dusk on Balanced** is the best starting point here for 120 FPS. It was the only Balanced preset below 8.33 ms p95 in every view. **Stadium on Quality** kept the detailed grass and averaged 98–108 FPS. Both outdoor venues met the Quality target in all three measured views.

**No Performance preset held 200 FPS.** Alpine Dusk was slightly quicker at kickoff and in the grass close-up. The outdoor wall results were nearly identical. Classic Quality missed 60 FPS at kickoff and in the grass view. Classic Balanced met the 60 FPS budget in these samples. Native resolution and the game's default cap are unchanged.

## Packaged Development build

[All 30 samples](Graphics4K/Development.csv) include the rounded goals and local fade changes. The three timing columns give median / p95 milliseconds. The last column gives mean FPS for kickoff, grass and wall.

| Venue | Preset | Kickoff | Grass | Wall | Mean FPS by view |
|---|---|---:|---:|---:|---:|
| Classic | Performance | 11.81 / 12.20 | 12.02 / 12.41 | 10.54 / 11.28 | 85 / 83 / 95 |
| Alpine Dusk | Performance | 6.27 / 6.66 | 6.27 / 6.65 | 6.00 / 6.52 | 160 / 160 / 167 |
| Stadium | Performance | 6.37 / 6.77 | 6.50 / 6.88 | 5.98 / 6.54 | 157 / 154 / 167 |
| Classic | Balanced | 15.06 / 15.46 | 15.51 / 15.92 | 12.99 / 13.72 | 66 / 65 / 77 |
| Alpine Dusk | Balanced | 7.81 / 8.22 | 7.80 / 8.21 | 7.51 / 8.13 | 128 / 128 / 133 |
| Stadium | Balanced | 8.15 / 8.59 | 8.33 / 8.75 | 7.70 / 8.36 | 123 / 120 / 130 |
| Classic | Quality | 16.79 / 17.20 | 17.21 / 17.66 | 14.62 / 15.30 | 60 / 58 / 68 |
| Alpine Dusk | Quality | 9.29 / 9.74 | 9.32 / 9.78 | 9.05 / 9.87 | 108 / 107 / 111 |
| Stadium | Quality | 10.17 / 10.61 | 10.16 / 10.58 | 9.23 / 9.96 | 98 / 98 / 108 |
| Stadium | Custom | 9.36 / 9.77 | 9.48 / 9.89 | 8.94 / 9.47 | 107 / 105 / 112 |

In Stadium, changing just grass to Flat and environment to Low saved 0.84 ms at kickoff, 0.70 ms in the grass view and 0.50 ms on the wall at p95. That retains Quality lighting and effects. The setup gave roughly the same average FPS as Alpine Dusk Quality.

## What the numbers mean

Each time cell shows **median / 95th percentile frame time in milliseconds**. Lower is better. The FPS column gives frames divided by elapsed time for kickoff, grass and wall in that order. The Performance target is 5.00 ms (200 FPS). The Quality target is 16.67 ms (60 FPS). A p95 pass means at least 95% of sampled frames fit the budget. It cannot guarantee that every frame in a match will meet it.

- Windows 11, Ryzen 7 7800X3D, Radeon RX 9070 XT, Adrenalin 26.11.2, Unreal Engine 5.9, D3D12. Native 3840 × 2160 fullscreen with 150% desktop scaling. The test checks the actual viewport and 100% render scale.
- Dynamic resolution, VSync and the frame cap were off for measurement. The game still defaults to a 200 FPS limit. No frame generation or Lumen. Each preset applies both the court detail and engine scalability settings. The test verifies both at the start and end of each sample.
- One fresh launch per combination, two seconds to settle at each view and ten seconds of continuous frames. Custom means Stadium Quality with flat grass and low environment detail. The CSV files also contain game thread, render thread and GPU samples. Those timings overlap and should not be added together.
- The [capture test](../Source/PaddleLeague/Private/PaddleStyleCaptureTest.cpp) holds the car, ball and 86° camera at fixed poses for comparison with the previous baseline. The grass view uses the same low camera even on courts without blades. Ball cam is exercised by separate gameplay tests.
- A single run per configuration cannot distinguish small differences from run-to-run variation. The two tables use different builds and different revisions. They cannot isolate the rendering cost of the new goal frame.

### Repeating the runs

From the repository root, build the editor for the first command and package Development for the second. Run one at a time with the game in focus.

```powershell
.\Tools\BenchmarkGraphics.ps1
.\Tools\BenchmarkGraphics.ps1 -DevelopmentDir .\Build\Windows\Development
```

For a single measurement, use `.\Tools\CaptureStyle.ps1 -Mode Fullscreen -Style Stadium -Preset Quality`. The per-run folder contains `PresetFrames.csv`. The matrix script validates all 30 rows before exporting the combined CSV. Preset results stay separate from the historical file that has no preset column.

## Same view in both outdoor venues

These are separate visual review captures at 2560 × 1440, reduced to 1024 × 576 here. Use `.\Tools\CaptureStyle.ps1 -Mode Review -Style Stadium`, then repeat with `-Style AlpineDusk`. The review uses the same camera transforms, full court detail for these views, and the same car and ball poses.

| Stadium | Alpine Dusk |
|---|---|
| ![Stadium Kickoff](Graphics4K/Stadium-Kickoff.jpg) | ![Alpine Dusk Kickoff](Graphics4K/AlpineDusk-Kickoff.jpg) |
| ![Stadium Wall](Graphics4K/Stadium-Wall.jpg) | ![Alpine Dusk Wall](Graphics4K/AlpineDusk-Wall.jpg) |
| ![Stadium GoalFront](Graphics4K/Stadium-GoalFront.jpg) | ![Alpine Dusk GoalFront](Graphics4K/AlpineDusk-GoalFront.jpg) |
| ![Stadium GoalAngle](Graphics4K/Stadium-GoalAngle.jpg) | ![Alpine Dusk GoalAngle](Graphics4K/AlpineDusk-GoalAngle.jpg) |

At kickoff, Stadium's grass and directional shadow give a clearer cue to ground contact. Alpine Dusk's flat colour bands and outlines make the white ball stand out against the trees and cables in the wall view. In a low dribble, the white ground ring and both pink marks stayed visible on each surface.

The straight view checks the whole crossbar and both ramp ends. The oblique view checks the post depth, lip and roof. The first review exposed open ramp ends and a disappearing centre section above the bar. The final frames show the sealed ramps and continuous trim. [Goal measurements](PhysicsComparison.md#goal-profile-on-windows-16-december-2026) distinguish the published dimensions from the estimated curves.

## Editor baseline

[All 30 samples](Graphics4K/Editor.csv) were captured in `UnrealEditor-Cmd -game` with the preset runner on `87f662e`, before changing the goal frame. For the Custom entry I repeated the launch after the first log ended without a success marker. Only the complete run is included.

| Venue | Preset | Kickoff | Grass | Wall | Mean FPS by view |
|---|---|---:|---:|---:|---:|
| Classic | Performance | 11.77 / 12.14 | 12.00 / 12.32 | 10.52 / 10.96 | 85 / 84 / 95 |
| Alpine Dusk | Performance | 6.36 / 6.73 | 6.36 / 6.69 | 6.11 / 6.53 | 157 / 157 / 164 |
| Stadium | Performance | 6.43 / 6.77 | 6.54 / 6.88 | 6.12 / 6.51 | 156 / 153 / 164 |
| Classic | Balanced | 14.99 / 15.36 | 15.46 / 15.85 | 12.96 / 13.41 | 67 / 65 / 77 |
| Alpine Dusk | Balanced | 7.91 / 8.23 | 7.93 / 8.26 | 7.68 / 8.10 | 127 / 126 / 130 |
| Stadium | Balanced | 8.22 / 8.54 | 8.35 / 8.66 | 7.81 / 8.24 | 122 / 120 / 128 |
| Classic | Quality | 16.71 / 17.09 | 17.16 / 17.49 | 14.58 / 14.98 | 60 / 58 / 69 |
| Alpine Dusk | Quality | 9.44 / 9.80 | 9.46 / 9.78 | 9.17 / 9.60 | 106 / 106 / 109 |
| Stadium | Quality | 10.24 / 10.57 | 10.22 / 10.58 | 9.33 / 9.76 | 98 / 98 / 107 |
| Stadium | Custom | 9.44 / 9.79 | 9.56 / 9.89 | 9.07 / 9.48 | 106 / 105 / 110 |

The [previous Classic reference](ClassicBaseline/Fullscreen.csv) measured 14.05 / 13.78 / 12.80 ms p95. Here, Classic Performance was faster in every view. Balanced and Quality took longer in all three. The original run did not record a preset, so this is a comparison of configurations, not evidence of a regression at identical settings.

All three Performance presets missed 5 ms. Both outdoor Quality presets stayed under 16.67 ms. Classic Quality exceeded the budget at kickoff and in the grass view. At kickoff it averaged 60 FPS rounded to the nearest whole frame, which masks the slower frames.


## Windows checks

- The editor passed 52 tests at each fixed rate of 60, 120, 200 and 240 FPS. The graphics migration fixture retained camera, bindings and video choices through two real restarts. Video defaults, inactive styles, failed loads and paused switches have separate assertions.
- The first packaged run showed that `WallDriveAndCamera` still assumed a minimum 225 cm boom even while moving toward the lens. The ball was centred and clear at 224.9 cm. The test now compares the camera to the configured distance plus signed travel within 0.1 cm on tracked frames. It still checks car visibility, obstruction and ball framing. It passed again at all four rates. The rebuilt Development package passed 51/51 tests at 120 FPS.
- `.\Tools\TestPackagedViews.ps1` runs six of those packaged tests with rendering enabled at 1920 × 1080. The video and camera captures show the expected Stadium Quality and default camera values. The wall approach and lateral pass captures show the ball centred.
- Both packages passed staging checks. Shipping launched with an isolated profile. Windows denied desktop capture and input access. The isolated test was stopped after its requested time limit elapsed. Interactive focus, keyboard navigation and menu Quit in Shipping remain open. The 4K table uses the instrumented Development package.

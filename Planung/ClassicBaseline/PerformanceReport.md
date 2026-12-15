# Classic rendering cost at 4K · 15 December 2026

This is an investigation only: no defaults or settings were changed. It covers why Classic runs at 75–87 FPS at native 4K (the [fullscreen baseline](README.md#fullscreen-baseline)), what each part costs, and what to try first, so that Low can reach the 200 FPS target and Stadium starts from a known budget.

Hardware: Ryzen 7 7800X3D, Radeon RX 9070 XT, 32 GB. All runs were offscreen at 3840 × 2160 with no VSync and no FPS cap, each lasting 10 seconds per view. They used `CaptureStyle.ps1 -Mode Profile`, adding `-ExtraCommands` for each experiment. One frame per view was split by `ProfileGPU` after the measured frames.

## Summary

- **Classic is GPU-bound.** Frame time equals render-thread time, which is the GPU time plus about 0.8 ms of waiting and present overhead. The game thread takes 0.6–1.0 ms. CPU work won't raise the frame rate.
- **About 84% of the GPU frame goes to three areas:** temporal super resolution (TSR), the 28 movable lights of the roof and bounce rigs, and the base pass. There is no Lumen, no Nanite, no virtual shadow maps and no ray tracing in the frame.
- **The single biggest lever is render resolution.** 67% render scale with TSR upscaling to 4K saves about 5 ms. Together with High anti-aliasing, no dynamic shadows and no SSAO, all three views reach 200 FPS (4.4–5.0 ms). Native 4K alone never gets below about 7 ms with these changes.

## Where the GPU time goes

This is one profiled frame from the Kickoff view (GPU 11.95 ms). Grass is within 0.2 ms of these figures. Wall saves about 1.6 ms on lighting, because fewer lit pixels face the roof lights.

| Area | Time | Share | Details |
|---|---:|---:|---|
| Post-processing | 4.58 ms | 38% | TSR 4.25 ms: shading rejection 2.42 ms; history update 1.52 ms at **7680 × 4320**, because Epic anti-aliasing quality keeps the history at 200% |
| Deferred lighting | 3.99 ms | 33% | Direct lighting 3.71 ms for 29 light passes: 26 roof strip rect lights (8 with shadows), 2 large bounce rect lights, the sun. Batched unshadowed lights take 1.83 ms; shadowed ones take 1.88 ms, of which shadow projection is about 0.3 ms per light |
| Base pass | 1.37 ms | 11% | The GBuffer at 4K. One parallel draw batch takes 1.0 ms |
| Pre-lighting | 0.91 ms | 8% | Screen-space AO: 0.49 ms full-resolution plus 0.37 ms half-resolution |
| Reflections | 0.31 ms | 3% | Reflection environment and sky. SSR is almost free (0.04 ms) |
| Shadow depths | 0.20 ms | 2% | Cached shadow maps: only 4 of the 8 shadowed lights re-render per frame |
| Everything else | 0.6 ms | 5% | Prepass, HZB, velocity, translucency, sky atmosphere |

TSR also runs about 1 ms of async compute (velocity dilation and history decimation). It overlaps with graphics work, so it is mostly hidden.

## Measured effect of single changes

Median GPU and frame time per view, compared with the profile baseline of the same session (Kickoff 11.95 ms GPU / 78.5 FPS, Grass 11.72 / 80.0, Wall 10.09 / 92.1).

| Change (console variable) | Kickoff | Grass | Wall | Visual compromise |
|---|---:|---:|---:|---|
| TSR history at 100% (`r.TSR.History.ScreenPercentage 100`) | −1.48 ms → 88.9 FPS | −1.47 ms → 90.9 | −1.47 ms → 106.6 | Slightly softer fine detail and thin lines (net, cables, field markings) in motion; usually hard to see at native 4K |
| Anti-aliasing High (`sg.AntiAliasingQuality 2`) | −1.48 ms | −1.47 ms | −1.46 ms | Same as above: at High, the engine sets the history to 100% |
| TSR flicker rejection off (`r.TSR.ShadingRejection.Flickering 0`) | −0.85 ms | −0.85 ms | −0.87 ms | Fine repeating patterns, such as the roof grid and the cable mesh, may shimmer more |
| No dynamic shadows (`r.ShadowQuality 0`) | −1.45 ms | −1.38 ms | −0.54 ms | Cars and ball lose contact shadows from the roof lights. This matters for reading ball height, so keep a cheap alternative such as a blob or capsule shadow under the ball and car |
| No SSAO (`r.AmbientOcclusionLevels 0`) | −1.02 ms | −1.04 ms | −1.04 ms | Flatter creases on banks, goals and cars |
| No SSR (`r.SSR.Quality 0`) | −0.04 ms | −0.05 ms | −0.06 ms | None visible. Not worth touching |
| 67% render scale (`r.ScreenPercentage 67`) | −5.00 ms → 129 FPS | −4.93 ms → 132 | −4.22 ms → 151 | Renders 2573 × 1447 upscaled by TSR: softer at distance, especially the far goal and the ball in the air |
| 50% render scale (`r.ScreenPercentage 50`) | −6.84 ms → 169 FPS | −6.72 ms → 172 | −5.70 ms → 195 | 1920 × 1080 upscaled: visibly soft at 4K |
| AA High + no shadows + no SSAO | −3.91 ms → 113 FPS | −3.87 ms → 116 | −3.01 ms → 128 | All three compromises above |
| The same at 67% scale | −7.74 ms → **200 FPS** (frame 4.99 ms, p95 5.38) | −7.62 ms → **206** (4.87, p95 5.22) | −6.39 ms → **228** (4.39, p95 4.82) | All of the above |

Kickoff and Grass sit at the 5.00 ms budget with p95 above it. The Low preset needs another 0.5 ms or so of margin before it reliably holds 200 FPS.

## What to investigate first

1. **Settle TSR settings per preset (largest gain for the least change).** On Low, use High or Medium anti-aliasing quality and consider a 67% render scale. High looks almost the same at native 4K and saves 1.5 ms. Check thin lines and the cable mesh in motion with `CaptureStyle.ps1 -Mode Screens`. Change 16, the settings UI, will expose this; nothing was changed here.
2. **Reduce shadowed roof lights.** Turning shadows off saves about 1.45 ms in the floor views. The 18 unshadowed strips, 2 bounce lights and the sun cost another 1.8 ms between them. Options:
   - Fewer, longer strips.
   - Shadows from 2–4 lights instead of 8, or only from the light nearest the action.
   - Turn several strips into one large rect light per roof bay, with emissive strips for the look.
   - A single shadowed directional "key" light.

   Stadium and Alpine Dusk should budget their light count from the start: in Classic at 4K, an unshadowed light costs about 0.09 ms (21 lights in 1.83 ms) and a shadowed one about 0.24 ms (8 lights in 1.88 ms).
3. **SSAO on Low.** It saves 1.0 ms. Medium could use half-resolution AO only (`r.AmbientOcclusion.HalfRes`), which needs measuring.
4. **Base pass.** At 1.4 ms it's moderate. Check the venue material cost with the shader complexity view before Stadium adds detail. Merging venue meshes would reduce draws but not pixel cost.
5. **Leave SSR and the sky alone.** Together they cost about 0.35 ms.

These cvars are evidence only. The presets should be decided per style through the graphics settings (change 15/16) and checked against `CompareStylePerformance.ps1` with a fullscreen capture.

## Reproduce

```powershell
.\Tools\CaptureStyle.ps1 -Mode Profile
.\Tools\SummarizeGpuProfile.ps1
.\Tools\CaptureStyle.ps1 -Mode Profile -ExtraCommands 'r.TSR.History.ScreenPercentage 100'
.\Tools\CompareStylePerformance.ps1 -List
```

Profile runs are labelled mode `Profile`. They never enter `Saved/StyleFrames.csv`, and runs with different render scales are not compared without `-AllowMismatch`.

## Limitations

- The runs were offscreen. Fullscreen adds about 0.2 ms of present and compositing time (baseline fullscreen Kickoff 13.45 ms against offscreen 13.24 ms). Confirm final presets with a fullscreen capture.
- Each split is from one profiled frame. The averages come from the 10-second runs (about 750–1,100 frames each).
- The poses are static. Boost plumes, supersonic trails, goal explosions and a moving camera are not included. Particles were not in the frame.
- The PC may have been locked during the runs. Clocks and thermals were not controlled. Every change is measured against a baseline from the same session. The earlier offscreen trial in this folder was about 0.5 ms slower, because another game was open during it.

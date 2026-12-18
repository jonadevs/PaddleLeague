# Classic rendering cost at 4K · 15 December 2026

This is an investigation only: no defaults or settings were changed. The [18 December lighting changes](#lighting-changes-on-18-december-2026) later acted on it. It covers why Classic runs at 75–87 FPS at native 4K (the [fullscreen baseline](README.md#fullscreen-baseline)), what each part costs, and what to try first, so that Low can reach the 200 FPS target and Stadium starts from a known budget.

Hardware: Ryzen 7 7800X3D, Radeon RX 9070 XT, 32 GB. All runs were offscreen at 3840 × 2160 with no VSync and no FPS cap, each lasting 10 seconds per view. They used `CaptureStyle.ps1 -Mode Profile`, adding `-ExtraCommands` for each experiment. One frame per view was split by `ProfileGPU` after the measured frames.

## Summary

- **Classic is GPU-bound.** Frame time equals render-thread time, which is the GPU time plus about 0.8 ms of waiting and present overhead. The game thread takes 0.6–1.0 ms. CPU work won't raise the frame rate.
- **About 84% of the GPU frame goes to three areas:** temporal super resolution (TSR), the movable lights (28 roof strips, 2 bounce lights and the sun), and the base pass. There is no Lumen, no Nanite, no virtual shadow maps and no ray tracing in the frame.
- **Lighting cost follows screen coverage and shadows, not light count.** Shadow projection from the 8 shadow-casting strips costs about 1.1 ms. Six screen-filling lights cost about 1.3 ms. The other 15 unshadowed lights in view cost about 0.5 ms together. See [Lighting in detail](#lighting-in-detail).
- **The single biggest lever is render resolution.** 67% render scale with TSR upscaling to 4K saves about 5 ms. Together with High anti-aliasing, no dynamic shadows and no SSAO, all three views reach 200 FPS (4.4–5.0 ms). Native 4K alone never gets below about 7 ms with these changes.

## Where the GPU time goes

This is one profiled frame from the Kickoff view (GPU 11.95 ms). Grass is within 0.2 ms of these figures. Wall saves about 1.6 ms on lighting, because fewer lit pixels face the roof lights.

| Area | Time | Share | Details |
|---|---:|---:|---|
| Post-processing | 4.58 ms | 38% | TSR 4.25 ms: shading rejection 2.42 ms; history update 1.52 ms at **7680 × 4320**, because Epic anti-aliasing quality keeps the history at 200% |
| Deferred lighting | 3.99 ms | 33% | Direct lighting 3.71 ms for 29 light passes: the lights in view out of 31 (28 roof strips, 8 of them shadowed; 2 bounce lights; the sun). The batch of 21 unshadowed lights takes 1.83 ms; the 8 shadowed strips take 1.88 ms, of which shadow projection is about 1.1 ms. See [Lighting in detail](#lighting-in-detail) |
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
2. **Reduce the shadow cost before the light count.**
   - Cheaper shadow filtering (`r.ShadowQuality 2`) keeps every shadow and saved 0.7–0.8 ms in the floor views.
   - After that, fewer shadow-casting strips (estimated 0.2–0.8 ms), then fewer or smaller screen-filling lights.

   Details, estimates and options are in [Lighting in detail](#lighting-in-detail).
3. **SSAO on Low.** It saves 1.0 ms. Medium could use half-resolution AO only (`r.AmbientOcclusion.HalfRes`), which needs measuring.
4. **Base pass.** At 1.4 ms it's moderate. Check the venue material cost with the shader complexity view before Stadium adds detail. Merging venue meshes would reduce draws but not pixel cost.
5. **Leave SSR and the sky alone.** Together they cost about 0.35 ms.

These cvars are evidence only. The presets should be decided per style through the graphics settings (change 15/16) and checked against `CompareStylePerformance.ps1` with a fullscreen capture.

## Lighting in detail

A second profiling session (08:05–08:10 UTC) repeated the lighting measurements with their own baseline. Its Kickoff GPU median was 12.16 ms against 11.95 ms in the first session: run-to-run variation is about ±0.2 ms. All lighting figures are **offscreen**, 3840 × 2160, 100% scale.

### Lights in the scene and in the frame (measured)

`APaddleStyleClassic::BuildVenue` (`PaddleStyleClassic.cpp`) creates **31 movable light components**. Nothing is baked.

| Light | Count | Source size | Attenuation radius | Shadows |
|---|---:|---|---:|---|
| Roof strip rect lights: 7 rows (X = −6000 … 6000, every 2000) × 4 columns (Y = ±1400, ±4200) | 28 | 820 × 66 cm, facing down, 95 cm under the roof | 4,800 cm | The 8 strips in the rows X = ±2000 |
| Bounce rect lights at X = ±HalfLength / 2, 20 cm above the floor, facing up | 2 | 3,800 × 3,800 cm | 8,500 cm | No |
| Directional sun | 1 | — | — | No |

Not all 31 are rendered in every frame. The renderer culls local lights whose bounds miss the view, so the light passes per profiled frame are:

| View | Local lights in the light grid (`CullLights NumLights`) | Light passes | Batched (unshadowed) | Shadowed |
|---|---:|---:|---:|---:|
| Kickoff | 28 of 30 | 29 (with the sun) | 21 | 8 |
| Grass | 27 of 30 | 28 | 20 | 8 |
| Wall | 12 of 30 | 13 | 11 | 2 |

The first version of this report said "26 roof strip rect lights". That was wrong: it took the 29 light passes of the Kickoff frame for the whole rig. Classic has 28 strips; two unshadowed lights are out of view in Kickoff.

### Where the 3.76 ms of direct lighting goes (measured, Kickoff)

| Part | Cost | How it was found |
|---|---:|---|
| 21 unshadowed lights in view (the sun, 2 bounce lights, 18 strips) | 1.86 ms | `BatchedLights` |
| Lighting from the 8 shadowed strips | 0.80 ms | Their `RenderLight` passes. With `r.ShadowQuality 0` the batch grows to 2.63 ms, which agrees |
| **Shadow projection and setup of the 8 shadowed strips** | **1.10 ms** | Each shadowed light's pass minus its lighting (`ShadowProjectionOnOpaque`, `OnePassPointLightProjection`): rect-light shadows use cube shadow maps |
| Shadow depths (cached; outside the 3.76 ms) | 0.20 ms | `ShadowDepths` |

The cost of each light depends on how much of the screen it covers:
- **Batched (unshadowed):** six lights cost 0.17–0.25 ms each, 1.30 ms together. The other 15 cost at most 0.06 ms each, 0.53 ms together, and two of those cost nothing.
- **Shadowed:** they come in mirrored pairs: 0.57, 0.56, 0.19, 0.18, 0.12, 0.12, 0.08 and 0.08 ms. The nearest pair alone costs 1.13 ms, 0.63 ms of it shadow projection.
- **Wall:** only 13 lights are in view, but three batched lights cost 0.32–0.35 ms each, because the wall fills the screen.

### Experiments (measured: 10-second medians and one profiled frame)

GPU median change against the second session's baseline (Kickoff 12.16 ms, Grass 11.95 ms, Wall 10.27 ms):

| Console change | Kickoff | Grass | Wall | Lights pass, profiled frame (Kickoff) | Visual compromise |
|---|---:|---:|---:|---:|---|
| `r.ShadowQuality 2`: cheaper shadow filtering, all shadows kept | **−0.73 ms** (+5.9% FPS) | **−0.76 ms** (+6.9%) | −0.21 ms (within noise) | 3.76 → 3.11 ms | Harder, slightly blockier shadow edges. Contact shadows stay |
| `r.ShadowQuality 0`: no dynamic shadows | −1.51 ms (+13.7%) | −1.46 ms (+13.7%) | −0.54 ms (+5.4%) | 3.76 → 2.63 ms | Car and ball lose roof-light contact shadows |
| `r.UseClusteredDeferredShading 1` | −0.04 ms | −0.06 ms | −0.05 ms | No change; the frame still used the batched path | None |

In the first session, `r.ShadowQuality 0` measured −1.45 / −1.38 / −0.54 ms. The two sessions agree within noise.

### Estimates and hypotheses (not measured)

Each item says what it rests on. None of them was implemented. Confirm with `CaptureStyle.ps1 -Mode Profile` and screenshots before changing the look.

- **Fewer shadow-casting strips** (estimate):
  - Shadow overhead per shadowed strip ranges from 0.05 to 0.31 ms (measured above). Removing shadows from a strip saves about its overhead, and roughly 0.1 ms of shadow depths per 4 lights.
  - Keeping only the nearest pair, which gives the visible contact shadows in the floor views: about 0.5–0.6 ms saved. Keeping 4 of 8: about 0.2–0.4 ms, depending on which.
  - Combined with `r.ShadowQuality 2` the savings overlap, because both cut projection cost. Measure them together.
  - The cost moves with the camera: whichever strips are nearest cost the most.
- **Coverage and attenuation radius** (hypothesis):
  - Deferred lighting shades every pixel inside a light's bounds, here a sphere of the attenuation radius. That holds even where an upward-facing bounce light or a downward-facing strip adds little.
  - Each strip reaches 48 m, so in the floor views most floor pixels are inside several strips' spheres. A smaller strip radius (for example 2,500–3,000 cm), with intensity adjusted to keep the floor brightness, should cut the cheap tail and some of the expensive near lights.
- **The screen-filling lights** (inference): the profiler names every light `PaddleStyleClassic_0`, so it cannot say which light is which. Three of the six expensive batched lights are almost certainly the sun and the two bounce lights. Their bounds cover the whole arena, and in the Wall view exactly three batched lights cost 0.32–0.35 ms each. The rest are the strips nearest the camera.
- **Emissive replacements:**
  - This project has no Lumen and no baked GI, so an emissive surface glows but lights nothing.
  - Emissive diffusers can replace the *look* of strips, not their light.
  - Practical split: keep a few strips (or fewer, larger rect lights) for the illumination, and make the rest emissive. The 15 cheap distant lights save only about 0.5 ms that way. The main gain is that fewer lights stay in range as the camera moves.
- **Bounce alternatives** (hypothesis): the two bounce lights lift the underside of the roof, the upper banks and inverted cars. Options:
  - a brighter sky light (it is already real-time);
  - a much smaller bounce radius;
  - or one bounce light.

  Each could save up to about 0.2–0.3 ms per bounce light in the floor views, if they are among the expensive lights as inferred. Compare screenshots of an inverted car and the upper banks.
- **Static lighting:** not a quick win. The venue and its lights are spawned in C++ at runtime, so baking needs a level-placed venue and a lighting build. Cars and ball would still need dynamic shadows.

### Implications for Stadium and Alpine Dusk (estimates)

- **Stadium (outdoor, daytime):**
  - It needs one shadowed directional sun plus the sky light, not a strip rig. The Classic strip and bounce cost (about 3.8 ms) should not carry over.
  - Expect instead a full-screen directional light (about 0.2–0.3 ms, the cost of one screen-filling light here) plus cascaded shadow maps. Their depth passes scale with venue geometry, and their projection costs about one full-screen pass.
  - Grass and a larger venue add base-pass cost instead. Measure with `-Mode Profile` as soon as a blockout exists.
- **Alpine Dusk:** if floodlights light the pitch, it inherits this rig's per-light costs. At 4K, budget:
  - **unshadowed:** about 0.05 ms per light covering little of the screen, and 0.2–0.35 ms per light covering most of it;
  - **shadowed:** about 0.3–0.6 ms per light covering much of the screen.

  Prefer a few large lights with emissive fixtures for the look, and shadows from as few lights as possible.

## Lighting changes on 18 December 2026

Since this report, Classic gained a shadow-casting sun and other changes. On 18 December the GPU frame was about 16 ms in Kickoff, not 12 ms. Three repeated baselines agreed within 0.06 ms. The rig then changed in three ways:

- **No strip shadows.** The sun's shadow already gives the ball and cars their contact shadows, so the eight shadowed roof strips now cast none.
- **36 m strip radius instead of 48 m, intensity 106,000 → 167,500.** A smaller radius means fewer floor pixels inside each strip's sphere. A model of the floor under the 7 × 4 grid predicted 63% of the old brightness at 36 m (57–70% across the floor), so the intensity rose by 1.58. The captures kept the same mean brightness within 2%, except the end wall behind the goal, about 6% darker in the BallShadow view.
- **One bounce light at the centre instead of two, at twice the intensity.** Each covers the whole arena. Half the specular scale keeps the reflection on metallic paint as it was.

Offscreen 3840 × 2160 at 100% render scale, 10 s per view, GPU median (ms), each experiment run alone with the others at their old values:

| Change | Kickoff | Grass | Wall |
|---|---:|---:|---:|
| Baseline (three runs) | 16.07–16.13 | 17.43–17.49 | 14.23–14.29 |
| No strip shadows | −2.74 | −3.00 | −1.46 |
| Four shadowed strips (rows ±20 m, inner columns) | −0.84 | −0.97 | −0.74 |
| 36 m strip radius, brightness compensated | −3.31 | −3.73 | −1.76 |
| 42 m strip radius, brightness compensated | −1.86 | −2.16 | −0.80 |
| One bounce light | −0.34 | −0.41 | −0.31 |
| No bounce light | −0.68 | −0.78 | −0.74 |
| Bounce radius 60 m | −0.05 | −0.02 | −0.29 |
| **All three changes (shipped)** | **11.15 (−4.95)** | **11.99 (−5.47)** | **11.35 (−2.91)** |
| The same with four shadowed strips | 12.31 | 13.19 | 11.68 |

Frame time fell from 16.98 to 12.06 ms in Kickoff (59 → 83 FPS), 18.39 to 12.89 ms in Grass and 15.19 to 12.26 ms in Wall. Raising the strip intensity costs nothing; only the radius and shadows do. Keeping four shadowed strips looked the same in the five review captures, so it was not worth 1.2 ms.

Reproduce with temporary command-line switches for the rig, as in this session, or by editing `BuildVenue` in `PaddleStyleClassic.cpp`, then `CaptureStyle.ps1 -Mode Profile`. Hands-on checks are listed in [TODO.md](../../TODO.md#graphics-and-performance).

## Capture modes

All profiling and experiment figures in this report are **offscreen** (`-Mode Profile`). Fullscreen results are kept separately in the [fullscreen baseline](README.md#fullscreen-baseline). There, fullscreen Kickoff took 13.45 ms per frame against 13.24 ms offscreen. No experiment was repeated fullscreen; confirm any preset decision with `-Mode Fullscreen` and `CompareStylePerformance.ps1`, and compare fullscreen runs only with fullscreen runs.

## Reproduce

```powershell
.\Tools\CaptureStyle.ps1 -Mode Profile
.\Tools\SummarizeGpuProfile.ps1
.\Tools\CaptureStyle.ps1 -Mode Profile -ExtraCommands 'r.TSR.History.ScreenPercentage 100'
.\Tools\CaptureStyle.ps1 -Mode Profile -ExtraCommands 'r.ShadowQuality 2'
.\Tools\SummarizeGpuProfile.ps1 -Csv lights.csv   # per-light rows under BatchedLights and UnbatchedLights
.\Tools\CompareStylePerformance.ps1 -Run <experiment run> -Against <baseline run of the same session>
.\Tools\CompareStylePerformance.ps1 -List
```

Profile runs are labelled mode `Profile`. They never enter `Saved/StyleFrames.csv`, and runs with different render scales are not compared without `-AllowMismatch`.

## Limitations

- The runs were offscreen. Fullscreen adds about 0.2 ms of present and compositing time (baseline fullscreen Kickoff 13.45 ms against offscreen 13.24 ms). Confirm final presets with a fullscreen capture.
- Each split is from one profiled frame. The averages come from the 10-second runs (about 750–1,100 frames each).
- The poses are static. Boost plumes, supersonic trails, goal explosions and a moving camera are not included. Particles were not in the frame.
- The PC may have been locked during the runs. Clocks and thermals were not controlled. Every change is measured against a baseline from the same session. The earlier offscreen trial in this folder was about 0.5 ms slower, because another game was open during it.

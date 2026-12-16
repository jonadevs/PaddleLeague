# 11 · Sunburst proof of concept

16 December 2026 · [All five concepts](README.md) · **Proposed for Kestrel in Free Play. No implementation yet.**

**First playtest question** — Can two heavy golden plumes feel connected to the car while leaving a strip of daylight behind the bumper and staying steady through a full air roll?

![Sunburst concept from behind Kestrel showing white-gold heads, orange curls and square embers](11-Sunburst.png)

Use this view for the fire texture. Perspective hides part of the gap here. The [side comparison](Comparison.png) sets the spacing.

## 1. Prove the silhouette in Unreal

Use one **Niagara** system per car, with two spawn positions. Start with two plain gold shapes. Test a tap, a sustained boost and a barrel roll in the normal chase camera before adding any particles around them. Leave the Kestrel model, outlets, hitbox, handling, boost consumption and Garage untouched.

These are starting values in world centimetres. The [displayed tyre radius](../../../Source/PaddleLeague/Private/PaddleCar.h) is about 16.6 cm. Apply the skin scale once when reading [Kestrel’s layout](../../../Source/PaddleLeague/Private/PaddleSkins.cpp).

| What to tune | First pass | What to check |
| --- | --- | --- |
| Clear air | 16 cm from the rearmost visible surface to the first bright pixel | Check in profile, with bloom on. Allow for the radius of the head when placing its centre. |
| Width | 26 cm per head, centres 16 cm either side of the midpoint | The two heads leave a 6 cm channel. It should survive the chase view. |
| Height | Both level with the middle of the tailgate when upright | Keep the light bar readable and the lowest curls off the pitch. |
| Length | 90–140 cm from ignition to the last dense curl | Loose embers can travel farther. Avoid covering the bottom of the camera in a turn. |

### Keeping the pair steady during rolls

Two points fixed to the body will orbit the roll axis, even at mid-height. Try two virtual origins instead.

1. Follow the car’s forward direction. Start on the longitudinal line through its centre of mass at the rear plane. The chassis origin itself sits about 21 cm above that line when upright, so it would orbit during a roll.
2. Carry the last sideways direction into the new plane perpendicular to forward, normalise it and derive up from that pair. This follows steering and pitch while ignoring pure roll. Seed from the car’s right direction on reset and use a perpendicular fallback if the projection degenerates.
3. Use those stable directions for both the shared height adjustment and the left/right offsets. Update continuously, even between taps. Keep the two heads locked to these points and release older particles into world space.
4. Check inverted flight and wall transitions. Holding the offset steady can move the pair away from the visual centre while inverted. If it looks disconnected, reduce the shared height offset in flight and gently realign to the surface after landing. Avoid snapping at vertical pitch.

## 2. Give the fire weight

Build three layers in the Niagara editor. Give the two sides different noise phases so they breathe independently. Use a soft opacity mask for the orange body and reserve the strongest glow for the centres. A uniformly bright trail would lose its internal curls.

| Layer | How to make it | How it moves |
| --- | --- | --- |
| White-gold heads | Two short rounded shapes with an emissive material. Fade out pixels that intrude into the air gap. | Show both on the first frame of boost. Swell to full width in about 60 ms. Keep their leading edges fixed as they grow. |
| Rolling fire | Overlap small groups of textured sprites. Scroll two noise patterns at different speeds through a soft edge mask. | Expand each puff, curl its edges outward, shift yellow to amber and erode the centre over 120–200 ms. Each new puff should partly hide the previous one. |
| Square embers | Scatter a few bright gold square sprites from the outer curls. | Give them slightly different sideways velocities and rotations. Shrink and fade over 180–300 ms. Keep the central channel mostly empty. |

**While held**, spawn by elapsed time and interpolate between successive positions so fast movement at 30 fps leaves no holes. Give puffs some of the car’s velocity at birth. Tune that fraction and lifetime together to hold the target length at top speed. Keep older particles independent of later turns using Niagara’s [world-space emitter setting](https://dev.epicgames.com/documentation/unreal-engine/emitter-settings-reference-for-niagara-effects-in-unreal-engine).

**On release**, stop spawning immediately and collapse the heads over roughly 70 ms. Let the last curls and sparks finish. A fresh tap should light both heads immediately. Clear all particles and position history on a reset or teleport.

### Where Blender helps

Start with procedural Unreal materials. If the fire still resembles a string of bubbles after the motion feels right, use Blender to make **one rolling puff**. Render 16 frames of a small smoke curl against transparency from a fixed camera. Pack the greyscale density frames into a 4 × 4 atlas with padding around each tile. In Niagara, drive the [sprite renderer’s Sub UV frame](https://dev.epicgames.com/documentation/unreal-engine/render-module-reference-for-niagara-effects-in-unreal-engine?lang=en-US) by particle age, blend adjacent frames and colour the result in the material. Vary scale and playback speed per puff. This keeps steering, release and trail length responsive in Unreal.

## 3. Wire up a reversible playtest

- **Opt in.** Propose a development-only `-SunburstPreview` switch for Kestrel in Free Play. Default to the existing boost whenever the switch is absent, the car changes or the asset fails to load. Reuse the system across taps.
- **Feed the effect.** In [APaddleCar::UpdateBoostVisuals](../../../Source/PaddleLeague/Private/PaddleCar.cpp), use `bShowBoost` for ignition and release, and `BoostVisualStrength` for sustained intensity. Pass in both origins, forward and velocity. Keep speed trails independent. Suppress the stock cones, embers and blue light during the preview. Start with emissive materials alone.
- **Package it.** Verify the Niagara plugin is enabled. Add the private Niagara dependency to [PaddleLeague.Build.cs](../../../Source/PaddleLeague/PaddleLeague.Build.cs) for the C++ component and ensure the system and materials are referenced for [cooking](../../../Config/DefaultGame.ini). Check a packaged development build.
- **Preserve the baseline.** Keep the existing [outlet and plume fit checks](../../../Source/PaddleLeague/Private/PaddleFitCheck.cpp) for stock boost. The [FitBoost capture](../../../Source/PaddleLeague/Private/PaddleStyleCaptureTest.cpp) calls `UpdatePlumes()` directly. Give the preview its own timed capture through the live effect path so it actually shows the animated wake.

## 4. Decide from gameplay footage

Record stock and preview with the same camera and route. Include a profile still for the gap and a real-time chase clip for the decision.

| Test | Pass when |
| --- | --- |
| Tap, hold, release, tap again at 30, 60 and 120 fps | Both heads appear promptly. The body stays full at speed. The last spark fades within about 0.3 s of release. |
| Hard turn, vertical climb, 180° inversion, full roll, wall landing | No corkscrew, sudden side swap, ground streak or visible jump. The wake follows the path already flown. |
| Chase camera in Stadium and Alpine Dusk | The gap survives in profile. Two distinct plumes remain visible in chase view without obscuring the ball or washing out the rear lights. |
| Reset mid-boost, change car, disable preview | No leftover glow, streak across the arena or double boost. The stock effect still works. |
| One and two cars boosting in a test scene | Compare frame times and translucent overdraw against stock at the same resolution. Reduce overlapping sprites and sparks first if the effect is expensive. |

Review the plain silhouette first, then the moving fire. Once both work, reuse the spacing and roll behaviour for the [other four directions](README.md).

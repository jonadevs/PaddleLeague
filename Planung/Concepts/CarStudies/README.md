# Second car studies

16 December 2026 · **Outcome** — Kestrel from the Electric study became the default car on 17 December. It is described under [Kestrel playtest](../../../Tools/Art/README.md#kestrel-playtest). Spindle and Meridian were not built. The Garage added Vesper, Rampart and Manta instead. These pages document how Kestrel developed. Each round used the previous one as input.

**Electric design study** · [Team blue lineup](Electric/Lineup.png) · [Studio views and design notes](Electric/README.md)

**Character studies** · [Compare the cars from behind](Character/Lineup.png) · [Studio views and design notes](Character/README.md)

**Revised proportions** · [Compare overhead views](Overhead/Compare.html) · [Measurements and revised designs](Overhead/README.md)

## Initial studies

These first sketches explored how to make the car look longer from the chase camera, when Modern Rally was still the only car.

| [Kestrel](Kestrel.png) | [Spindle](Spindle.png) | [Meridian](Meridian.png) |
| --- | --- | --- |
| ![Blue rally coupe with an inset roof and bracket lamps](Kestrel.png) | ![Slim canopy sprinter with separate wheel pods](Spindle.png) | ![Endurance coupe with a recessed rear deck](Meridian.png) |
| Keep the current box. Pull the windshield back and taper the roof. | Keep the current box. Bring the front fenders forward to show where corner hits occur. | Explore a longer, lower box. For a cosmetic version, raise the crown and shorten the nose. |

## Proportions

[Epic's list of car bodies](https://www.epicgames.com/help/c-37599050/c-Trending_0/snadyq-isabh-hitboxes-syarat-rocket-league-a20257614) puts Fennec and Octane in the same family. These collision dimensions use the [RocketSim presets](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/CarConfig/CarConfig.cpp) used for comparison in [PaddleCar.h](../../../Source/PaddleLeague/Private/PaddleCar.h). They describe the box above the ground. The visual body and the tires can extend outside it.

| Collision box | Length | Width | Height | Length / width |
| --- | ---: | ---: | ---: | ---: |
| Modern Rally and Octane family | 120.51 | 86.70 | 38.66 | 1.39 |
| Dominus family | 130.43 | 85.78 | 33.80 | 1.52 |

The saved Modern Rally fit check on 15 December measured front and rear extents of 92.25 and 91.66, with 65.61 on either side in design coordinates. Applying the current scale of 120.507 / 181 gives approximately 122.44 × 87.36 cm across the visible body, a ratio of 1.40. The [mesh generator](../../../Tools/Art/Car/BuildMatchMeshes.py) gives the roof lip about 57.7 cm of width and places the base of the windscreen about 32 cm behind the front of the box.

The built Kestrel kept the Modern Rally collision box. Its visible body measures about 148 × 66 × 47 cm including the tires, and the roof sits about 10 cm below the top of the box. See [Rebuilding from Stage 06](../../../Tools/Art/README.md#rebuilding-from-stage-06) for the details.

## Image prompts

Generated with the built-in image generation tool. Each image used the shared prompt followed by its design direction.

### Shared prompt

```text
Create a polished automotive design study for Paddle League, an original stylized 3D arcade vehicle sports game. Portrait 4:5 sheet. Exactly THREE beautifully lit full views of the SAME SINGLE ORIGINAL fictional car arranged vertically on one seamless pale warm gray studio background. Top 40% is a large hero REAR THREE QUARTER looking down from 25 degrees elevation, rear on the right, nose pointing away towards upper left, so roof and flank and twin boost outlets clearly visible. Middle 30% is exact orthographic left-facing SIDE profile, no perspective. Bottom 30% is a directly centered elevated rear view from the gameplay chase camera looking down about 24 degrees showing the roof, haunches, rear tires, rear lights and outlets, zero yaw. Separate contact shadows, show all extremities and tires, balanced narrow margins. No panels, no graphic decorations, no labels, absolutely no text, no other views. Consistency between all three is paramount.
Premium production 3D hard surface game model, crisp beveled edges, purposeful, tactile, high quality physically based materials, restrained and readable at small scale. Rich metallic azure blue team paint, smoked near black reflective glass, graphite wheels with machined silver edges, chunky treaded dark tires, satin black underbody, vivid red glowing taillamps. Bright softbox highlights delineate the forms. TWO identical clean circular brushed titanium jet outlets with dark hollow interiors in the rear diffuser, symmetrically spaced roughly one half car width apart, no flames. No license plate or recess, no badges, no text, no brands, no decals, no people. This is a chunky compact remote control sports machine, oversized wheels each 27% of total vehicle length, axle centers spaced 62% of total length, short overhangs. Strong, distinct silhouette, never a normal full-size road car. Make it feel fast and slender by showing lengthwise lines and a narrow cabin. Avoid giant wings, clutter, excessive vents or greebles.
```

### Kestrel

```text
Design direction: A new breed of two-door rally shooting brake. Compact squared bumpers, planted stance and resolute, crisp 1980s industrial shape with modern precision. About 2.2 times as long as tall, a sporty high hatch with a surprisingly long, dead flat hood. The small inset cabin sits aft with a strongly sloped windshield. Its slim blue roof tapers in plan towards a small floating black roof lip over a steep black glass hatch. Two subtle narrow longitudinal pressed grooves in the roof. Emphasize how much slimmer the roof is than the axles, generous blue ledges over each wheel. A single uninterrupted sharp shoulder crease runs from front lamp to tail. Body colored folded box fenders and inset graphite rocker panels. Distinct graphic signature: on each rear corner a short bright red upper stroke turns down into an inward-leaning red slash like a pair of angular brackets, framing an uninterrupted blue hatch. Rugged six spoke rally wheels. Mechanical, clean and handsome.
```

### Spindle

```text
Design direction: An experimental single-seat closed canopy all-terrain circuit sprinter, with four big wheels each under a separate tight blue cycle fender, exposed graphite suspension wishbones and negative space separating them from an extremely slim central blue fuselage. Width at the axles is about 70% of overall length. The central shell occupies only the middle HALF of the width, its front a low armored chisel, a dark continuous glazed teardrop canopy with a single narrow painted blue spine down its length, raised over the center of the car. Sleek boat-tail behind the canopy. Round bright red ring taillights at the trailing ends of the two separate rear fenders, one per side, distinct from the twin titanium outlets down low on a dark bridge between them. Open air behind the cockpit, two integrated longitudinal stabilizer fins, NO transverse wing. Angular blue skid shoes, precision machined turbine hubs, fine orange suspension springs visible. Lightweight, nimble, purposeful, almost insect-like. Strong, simple, athletic. Approx 2.15 times as long as tall.
```

### Meridian

```text
Design direction: A low retro-futurist endurance GT fastback with a confident long flat prow, a little 1970s Italian wedge influence and a clipped Kamm tail. A longer and lower vehicle, about 2.55 times as long as tall, approximately 1.53 times as long as wide. Dramatically raked windshield, small slim blue roof and sculpted blue flying buttresses sweeping down on either side of a recessed black louvered rear deck that makes the car appear very long from behind. Shallow integral bodycolor ducktail with a deep central notch. Clean planar doors with one long chamfer cut into the lower flank ahead of the rear wheel. Muscular haunches flush with the wheel faces, dark silver five-spoke dished wheels. A narrow, dark rear face with THREE short bright vertical red bars on each side under the ducktail, separated by a broad solid blue center, dark diffuser with two silver jet outlets beneath. Pure, minimalist, powerful and graceful, no add-on spoiler, no bolted on fenders.
```

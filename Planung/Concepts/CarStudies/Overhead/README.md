# Overhead proportions

[Compare the concepts at three footprints](Compare.html) · [Kestrel](Kestrel.png) · [Spindle](Spindle.png) · [Meridian](Meridian.png)

## Measurements

The [overhead image](https://i.imgur.com/us0to5z.png) shows both cars with a green outline for the same collision preset. The [side views](https://i.imgur.com/51pwcin.png) show how the Octane wing extends past the tail. Both views come from [this comparison discussion](https://www.reddit.com/r/RocketLeagueSchool/comments/1uz1ych/fennec_or_octane/). The [RocketSim preset](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/CarConfig/CarConfig.cpp) is also used in [PaddleCar.h](../../../../Source/PaddleLeague/Private/PaddleCar.h).

| Subject | Outer bounds in source pixels, inclusive | Length × width | Ratio |
| --- | --- | ---: | ---: |
| Fennec | x 202–599, y 139–341 | 398 × 203 | 1.96 |
| Octane with wing | x 1039–1433, y 140–344 | 395 × 205 | 1.93 |
| Octane to rear body, approximate | x 1039–1407, same width | 369 × 205 | 1.80 |
| Dominus from the supplied image | approximately x 113–1183, y 70–624 | ~1070 × 555 | ~1.93 |
| Modern Rally from the local mesh fit | scaled body extents | 122.44 × 87.36 cm | 1.40 |

Measurements use the outer silhouette including tires and fixed trim, excluding flames, the green overlay and shadows. For Fennec and Octane, a foreground color threshold sweep changed Octane’s apparent width by one pixel. The blue fenders alone span roughly 193 and 197 pixels respectively, giving about 2.06 and 2.01 if the same full lengths are divided by painted width. This is a color estimate. Rubber and dark trim overlap in the image. No hidden geometry was reconstructed.

Green rectangles measure about 335 × 239 and 334 × 239 px. Their 1.40 ratios are close to the project’s 1.39. Both cars use roughly 118–119% of their box length and 85–86% of its width. Differences of a few pixels can come from camera projection, edge smoothing or wheel choice. Dominus was photographed separately and has no visible box in the supplied image.

## Outcome

The study proposed starting with Kestrel, keeping the nose square and adding length toward the rear, all on the existing 120.5 × 86.7 cm collision box. [Compare.html](Compare.html) still shows the 142 cm design length, a shorter 135 × 75 cm option and the Modern Rally footprint.

The built Kestrel followed that direction. Its visible body is about 148 × 66 cm, with about 9 cm of nose and 19 cm of tail outside the box. The [fit checks](../../../../Tools/FitChecks.md) now test each visual body separately from the physics box. See [Kestrel in the art guide](../../../../Tools/Art/README.md#rebuilding-from-stage-06).

## Drawing accuracy

The comparison sizes each cropped overhead view from its measured bounds. The studio sheets are freehand design references. Their rear views are illustrative. Changing the comparison preset scales the overhead view in two dimensions, including the tires and cabin.

| Original studio sheet | Top view x, y | Pixel size | Raw ratio | Display target |
| --- | ---: | ---: | ---: | ---: |
| Kestrel | 214, 56 | 828 × 483 | 1.71 | 1.96 |
| Spindle | 139, 47 | 984 × 530 | 1.86 | 1.93 |
| Meridian | 174, 52 | 904 × 497 | 1.82 | 1.93 |

## Built-in image generation prompts

Each initial prompt uses the shared text followed by the car-specific text, with the corresponding [first study](../README.md) as input. Each second pass uses the resulting sheet as input.

### Shared text

```text
Automotive design revision for Paddle League. Use the supplied original blue vehicle as the starting design. Produce a new square studio sheet with exactly TWO large, complete, equal-scale views of the SAME redesigned vehicle, one above the other, on a uniform very pale neutral gray seamless background. No text. The new proportions matter more than preserving the old silhouette.
UPPER HALF, the most important view: exact orthographic TOP PLAN view, looking straight down at the roof at 90 degrees, no perspective, nose pointing LEFT, tail to RIGHT, long axis strictly horizontal. Perfectly bilateral, wheels pointing straight ahead. The car from front tip to rear tip must span about 87 percent of the square image width and its full width including tires should occupy 45 percent of image height. Aim for just under twice as long as wide. Keep the vehicle centered around one quarter of image height. No cast shadow in this view. No floor lines, no borders.
LOWER HALF: an elevated REAR THREE QUARTER studio view with the same nose to the upper LEFT and the tail closest at lower right. Show off the tail and flank, roof, and the two circular silver boost nozzles, red illuminated tail lamps and wheel design. Moderate telephoto, soft grounding shadow, all extremities inside frame. The same compact wheelbase and model in both views.
Physical scale guide: like a compact chunky arcade sports car. Wheel centers at 20% and 80% of length, tire diameter about a quarter of length, total ground to roof height about 40% of length. Distinct from a long and flat real road car. A precise polished 3D game asset quality study with vivid lacquered azure blue paint, graphite rims with silver edges, nearly black tinted glass, thick rubber and legible, economical surfacing. Retain the materials and design language from the reference. No logos, writing, license plate, dimension lines, graphics, scenery, smoke or characters.
```

### Kestrel

```text
Evolve this rally hatch into a distinctive two-door rally sprint coupe. It should have the most rectangular footprint, length/width 1.96. Make the roof taller and the windshield a little more upright than the reference side view. Preserve the squared-off blue wheel arches, angular red bracket lights, dark rocker sills, low black lip on the roof and the six-spoke rims. The long flat hood has a small central inset graphite air scoop. The hood is a third of total length. Angular compact cabin with a gently narrowing blue roof, about 55% of overall car width, twin pressed channels running lengthwise. Show muscular, squared shoulders continuing from front to back. Clean purposeful rally detailing, no large wing.
```

Second pass

```text
Precise edit to the supplied square automotive two-view sheet. Keep this exact layout and design, including the complete bottom rear three-quarter portrait and entire backdrop unchanged. Edit ONLY the overhead plan-view car in the upper half to make its proportions more compact. Its current overall silhouette is too long and narrow. Keep its exact WIDTH across the wheels (i.e. vertical height on the page), keep centered on canvas, compress lengthwise (horizontally) by 13% so the car only spans 75% of canvas width instead of 86%. The overhead silhouette should be slightly under twice as long as it is wide including tires. Keep details sharp and both views fully in frame.  No text, no rulers or guides.
```

### Spindle

```text
Re-engineer the enclosed single-seat sprinter shown, using an overall length/width of 1.93. Bring a deliberate blue body structure to the very front and rear so its contact corners are readable. Broaden the leading edge of each of the four separate blue cycle fenders, especially the rear ones. A low graphite and blue transverse nose bridge extends across most of the front like a shallow chisel tying the front pods together. Keep the delicate open space between pods and center, orange springs and exposed black arms. Raise the central teardrop glass canopy and retain the blue central spine. Carry the twin fins back into a pair of small separate swept blue winglets projecting behind the rear tires on either side, leaving a gap in the middle. Preserve the round red ring lamps on the pods, separate from the two metal jet ports at the tail. Athletic, marine-inspired, not a formula race car.
```

Second pass

```text
Precise edit to the supplied square automotive two-view sheet. Keep this exact layout and design, including the complete bottom rear three-quarter portrait and entire backdrop unchanged. Edit ONLY the overhead plan-view car in the upper half to make its proportions more compact. Its current overall silhouette is too long and narrow. Keep its exact WIDTH across the wheels (i.e. vertical height on the page), keep centered on canvas, compress lengthwise (horizontally) by 5% so the car spans about 83% of canvas width. The overhead silhouette should be slightly under twice as long as it is wide including tires. Keep details sharp and both views fully in frame. IMPORTANT: Also fix reversed lighting in the overhead view. At LEFT end, the two tiny red lights on the front fenders must be brilliant WHITE headlights. Put the two glowing RED ring lamps on the outer ends of the RIGHT rear wheel pods beside the exhausts, as in the lower view. Keep the two silver jets on the RIGHT. No text, no rulers or guides.
```

### Meridian

```text
Re-proportion this wedge coupe as an agile, short-wheelbase sport GT, length/width 1.94. The original is too low, increase the height of the roof and the wheel diameter relative to body length. Make the prow squared off with a short black splitter instead of a pointed nose, small white corner lamps and two crisp lengthwise hood ridges. Keep the original very narrow roof spanning just under half the width. Retain the immediately recognizable black louvered rear deck flanked by sculpted raised blue buttresses flowing outward into a subtle ducktail with a central notch, triple red slash lamps on each side, and clean five-spoke rims. Louvered deck should be visible in both views. Keep sculpted blue rear shoulders and a restrained retro-future attitude.
```

Second pass

```text
Precise edit to the supplied square automotive two-view sheet. Keep this exact layout and design, including the complete bottom rear three-quarter portrait and entire backdrop unchanged. Edit ONLY the overhead plan-view car in the upper half to make its proportions more compact. Its current overall silhouette is too long and narrow. Keep its exact WIDTH across the wheels (i.e. vertical height on the page), keep centered on canvas, compress lengthwise (horizontally) by 6% so it spans 76% of canvas width. The overhead silhouette should be slightly under twice as long as it is wide including tires. Keep details sharp and both views fully in frame.  No text, no rulers or guides.
```

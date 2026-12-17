# Stadium · Alpine visual polish

**17 December 2026 · Implementation notes · Based on `codex/stadium-alps` at `2391fbf`**

Keep the daylight Stadium open and quiet. From kickoff, the eye should go to the ball and the goal, then to the snow line and Swiss flags. Up close, the player should see grass fibres, brushed metal, timber and woven fabric. Put the extra detail into the surfaces and shapes already in view.

## 1. Simplify the view

- [x] Remove the chalets and clock tower. Retire the gondolas, cables and lift pylons as well to keep the skyline clear. Keep the playable enclosure, stands, Swiss flags, firs, mountains and occasional birds.
- [x] Replant the building clearings in uneven groups, leaving gaps down to the valley. Keep a low saddle over each goal and taller peaks to the sides. Check both ends with the roof rail in frame.
- [x] Keep the existing daylight palette. Separate distant ridges with soft blue haze and vary the snow line, rock faces and shaded gullies. Reduce high-contrast detail directly behind the goals.
- [x] Keep small, infrequent flocks over the sidelines on High. Vary glides and wingbeats. Avoid flying through the main ball-tracking area.

**Review gate** — Compare the original Stadium, the village version and the simplified silhouette from the same chase and corner cameras before adding surface detail.

## 2. Establish materials and daylight together

Start with a short stretch of turf, one curved ramp, one pad and one stand bay in both sunlight and shade. Lock the camera and exposure for comparisons. Change the materials first, then the lighting, so each improvement can be judged separately.

- [x] Use seamless texture maps for base colour, fine surface relief (normal maps) and roughness. Reserve metallic response for exposed metal. Combine broad, low-contrast variation with fine grain that fades with distance. Check for repeating patterns, stretched textures and shimmer during fast turns.
- [x] Use small bevels on visible rims and edges so they catch the sun. Use texture for pores, fibres and shallow seams. Save extra geometry for shapes visible in silhouette.
- [x] Retain warm afternoon sun and cooler sky fill. Tune the sun angle and softness for shadows that describe the ramp curve. Lift the deepest goal and stand shadows while keeping a clear difference between sunlit and shaded grass.
- [x] Ground the car, ball, pads, trees and rail supports with soft contact shading. Keep the existing moving tyre and ball contact effects. Test inexpensive shading at tree roots before enabling forest-wide dynamic shadows.
- [x] Limit glare on metal and snow. Keep floodlights secondary in daylight. Check that the white ball, blue and orange cars, and amber pickup indicators remain distinct in both halves.

## 3. Finish the field and the ground beyond it

| Area | Surface treatment | Check in motion |
|---|---|---|
| Pitch | Soften the contrast between mowing bands. Layer broad green variation, directional cut-grass texture and fine blade relief into the turf beneath the existing grass blades. Let mowing direction affect highlights. | No visible circle where nearby blades end. The field still has texture with grass density set to Off. |
| Markings | Give painted lines a little grass grain and subtle edge breakup. Keep the centre circle, team colours and line widths clear. | Lines stay continuous at speed and from the ceiling. |
| Ramps and corners | Use a cool graphite sports composite with fine rubber grain, satin highlights and sparse flush panel seams. Add a narrow brushed-metal edge and carry the existing team stripe around the curve. | The curve reads in shadow. No stretched grain, bright seam flicker or abrupt breaks at corners or goal tapers. |
| Perimeter and meadow | Blend worn grass near the field edge into uneven meadow greens, shaded moss and darker ground beneath firs. Match the meadow to the distant foothills. | Wall and aerial views show natural transitions without a flat colour shelf or a visible mesh boundary. |

Keep the current ramp profile, play surface, collision and camera clearance. All joints and wear are visual.

## 4. Redesign the boost pads

**Shared design** — Stadium, Classic, Alpine Dusk and Breakwater use the same circular socket, with a slim bevelled alloy rim, dark textured recess and a warm amber lens. Keep the rim subdued so the charge is the brightest part. On grass courts, mask blades under each socket and soften its contact with the turf.

| Pad | Previous visible shape | Final visible size | Charge cue |
|---|---|---|---|
| Small | Diamond, 144 cm centre to tip | Round, 100 cm radius | Single amber ring and low centre lens |
| Full | Hexagon, 208 cm centre to tip | Round, 165 cm radius | Double ring and compact rounded beacon above the grass |

At chase height the 100 and 165 cm radii leave more turf around the car than the 110 and 178 cm trial. The new footprints are about 24% smaller than the original diamond and hexagon. The pickup cylinders still have radii of 144 and 208 cm.

- [x] An empty pad keeps the dark socket and rim. Extinguish the ring and remove the beacon immediately on pickup. Restore them when the existing game state says the pad is ready.
- [x] Preserve positions, pickup volumes, boost amounts and cooldowns. Test glancing passes from several directions. If collection feels too far from the smaller rim, try a faint outer grass imprint or widen the rim slightly.
- [x] Check that players can tell small from full and ready from empty through grass, across the pitch and in shadow. Avoid large halos or constant pulsing.

## 5. Refine the objects that remain

- [x] **Firs** — Vary crown width, branch droop, trunk exposure and needle colour. Use fuller overlapping boughs near the enclosure and simpler silhouettes in the distance. Avoid evenly spaced rows.
- [x] **Stands** — Give the timber fascia visible grain, soften the steel rail edges and add depth to seating, roof undersides and lamp housings. Reduce the crowd's patchwork contrast and soften its blocky silhouettes.
- [x] **Swiss flags** — Keep the square proportions and clear white cross. Add restrained cloth weave, a stitched edge, softer folds and a satin metal mast. Keep wind movement gentle.
- [x] **Goals and enclosure** — Match the trim to the ramp and pad finishes. Keep cable highlights subtle, preserve local camera fading and avoid added signage.

## Review procedure

1. **Composition** — Review the simplified valley and stand silhouettes from both goals.
2. **Surface sample** — Compare the same sunlit and shaded scene with the new turf, ramp, round pads and lighting. Pick the pad size at driving speed.
3. **Full Stadium** — Extend the approved materials around the court, finish the meadow and objects, then tune detail levels. Preserve the simplified composition on every preset.
4. **Verification** — Capture matched before and after frames with `Tools/CaptureStyle.ps1 -Mode Review -Style Stadium`. Include Valley, Corner, Kickoff, Wall, GoalAngle, both grandstand views and all four pad states. Review a moving chase, wall climb and aerial in Standard and Raised Goals.
5. **Regression and performance** — Check camera enclosure and fading, style swaps, boost pickups and raised goals. Compare frame times against the starting build on the same machine at Performance, Balanced and Quality. Check the packaged build for missing textures or materials and compare Classic and Alpine Dusk against their original views.

### Implementation boundaries

- Keep the scenery changes in **Stadium**. Share only the pad design across courts. Preserve gameplay, network state and player settings.
- [Stadium scenery](../Source/PaddleLeague/Private/PaddleStadium.cpp) owns the meadow and daylight firs. [Alpine sky](../Source/PaddleLeague/Private/PaddleAlpineSky.h) and [outdoor presentation](../Source/PaddleLeague/Private/PaddleOutdoorSample.cpp) share code with Alpine Dusk. Isolate daylight work and include new materials in the existing cooking path.
- [Court visuals](../Source/PaddleLeague/Private/PaddleCourtStyle.cpp) share bank geometry and build the same circular pads for every venue. Stadium supplies its own bank finishes. [Arena gameplay](../Source/PaddleLeague/Private/PaddleArena.cpp) continues to own pickup logic and collision.

- [Surface generation](../Source/PaddleLeague/Private/PaddleStadiumSurfaces.inl) builds the packed grain and socket maps plus the eight Stadium finishes. [Shared dimensions](../Source/PaddleLeague/Private/PaddleStadiumMaterials.h) keep the contact masks aligned with the geometry. Run the existing Windows packaging script to regenerate the assets before cooking a new build.

## Verification notes

- Captured 22 daylight views at 2560 × 1440, including 18 matched angles from the previous version. The additional angles cover both banks, the touchline and a second view down the valley.
- Checked direct sun and roof shade with grass off, sparse and dense. Verified both charge states of each pad, the far goal, the stand silhouettes and the raised openings. This first pass left Classic and Alpine Dusk unchanged.
- Run wall and input tests separately from static screenshots. The static capture mode suppresses controller input. The raised back-wall replay now starts at the height of the raised opening and checks the corresponding roof.
- A Windows Development build rendered all 22 review angles from cooked content. The cook completed with 568 packages, zero warnings and zero errors. The packaged game passed the boost, style swap and raised wall replay tests.

### 4K frame times

Native 3840 × 2160 offscreen editor runs, in milliseconds. Each cell gives the median for kickoff, grass and the wall ride, in that order. The baseline uses the village version at `2391fbf`.

| Preset | Previous frame | Updated frame | Previous GPU | Updated GPU |
|---|---|---|---|---|
| Performance | 8.43 / 7.08 / 6.11 | 7.10 / 7.04 / 8.45 | 6.07 / 5.85 / 5.32 | 6.23 / 6.23 / 5.80 |
| Balanced | 9.79 / 8.52 / 8.09 | 9.43 / 10.72 / 12.70 | 7.49 / 7.70 / 7.22 | 7.89 / 8.04 / 7.87 |
| Quality | 10.51 / 10.36 / 9.69 | 10.81 / 10.77 / 10.27 | 9.65 / 9.57 / 8.77 | 9.91 / 9.88 / 9.23 |

Median GPU time increased by 0.16 to 0.65 ms per view. Other Unreal builds and editor processes were active on this machine, particularly during Balanced. Treat differences in total frame time as indicative only.

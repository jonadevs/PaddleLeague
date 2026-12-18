# Paddle League · Six scenery studies

[Open the gallery](Gallery.html) · [Original notes](../Studies.md#six-more-venues) · [Imagegen prompts](Prompts.md)

## Play the six venues

Build PaddleLeagueEditor and run [PlayVenues.cmd](../../../../PlayVenues.cmd). Press a number to start Free Play, or switch under **Settings → Video → Visual style**. Hosts can choose the same styles under **Arena** in the lobby. Both players need an updated build.

Key | Scenery | Launch option | Unreal captures
--- | --- | --- | ---
| 4 | [Soundcheck](../../../../Source/PaddleLeague/Private/PaddleSoundcheck.cpp) | `-PaddleStyle=Soundcheck` | [Overview](../InGame/Soundcheck-Overview.png) · [Car view](../InGame/Soundcheck-Chase.png) |
| 5 | [Blue Hour](../../../../Source/PaddleLeague/Private/PaddleBlueHour.cpp) | `-PaddleStyle=BlueHour` | [Overview](../InGame/BlueHour-Overview.png) · [Car view](../InGame/BlueHour-Chase.png) |
| 6 | [Kiln](../../../../Source/PaddleLeague/Private/PaddleKiln.cpp) | `-PaddleStyle=Kiln` | [Overview](../InGame/Kiln-Overview.png) · [Car view](../InGame/Kiln-Chase.png) |
| 7 | [Paper Valley](../../../../Source/PaddleLeague/Private/PaddlePaperValley.cpp) | `-PaddleStyle=PaperValley` | [Overview](../InGame/PaperValley-Overview.png) · [Car view](../InGame/PaperValley-Chase.png) |
| 8 | [Night Mail](../../../../Source/PaddleLeague/Private/PaddleNightMail.cpp) | `-PaddleStyle=NightMail` | [Overview](../InGame/NightMail-Overview.png) · [Car view](../InGame/NightMail-Chase.png) |
| 9 | [Totality](../../../../Source/PaddleLeague/Private/PaddleTotality.cpp) | `-PaddleStyle=Totality` | [Overview](../InGame/Totality-Overview.png) · [Car view](../InGame/Totality-Chase.png) |

The new styles use Standard’s existing goals, boost pads, enclosure and physics. Foreground geometry and spectators are built in court coordinates. Low environment detail hides spectators. Paper Valley’s figures remain still at all levels. The mountain ranges are painted into the panoramas. Blue Hour’s [humpback](../../../../Source/PaddleLeague/Private/PaddleHumpback.cpp) swims outside the glass, in front of the painted water. The eclipse is rendered on the sky dome. The goal reactions in the brainstorming notes remain ideas for later.

## Compare with the concepts

The gallery records the original studies and first in-game captures, including the original painted whale. Press **C** to alternate between Unreal and concept art. In the gallery, select an image and use **V** to switch between the full venue and the view from the car. Use **←** and **→** to compare locations from the same angle.

## Soundcheck · The rehearsal hall

Friends take seats on road cases below a row of amber level meters. Across the court, the crew watches from the mixing booth.

Full venue | Car view
--- | ---
[![Soundcheck surroundings](Soundcheck-Venue.png)](Soundcheck-Venue.png) | [![Soundcheck from the car](Soundcheck-Chase.png)](Soundcheck-Chase.png)

## Blue Hour · The submerged station

A humpback makes a slow pass and banks away into open water. Low environment detail holds the whale in profile. Medium animates the body, fins and tail. High adds moving light across the back. Researchers and families watch from timber steps and a curved café balcony.

Full venue | Car view
--- | ---
[![Blue Hour surroundings](BlueHour-Venue.png)](BlueHour-Venue.png) | [![Blue Hour from the car](BlueHour-Chase.png)](BlueHour-Chase.png)

## Kiln · The potters’ square

Neighbours gather between the kilns. Across the square, the workshop balcony looks out over the clay court and distant hills.

Full venue | Car view
--- | ---
[![Kiln surroundings](Kiln-Venue.png)](Kiln-Venue.png) | [![Kiln from the car](Kiln-Chase.png)](Kiln-Chase.png)

## Paper Valley · The paper theatre

Painted paper fans perch on folded benches and a little bridge. A brass sun hangs from a rail above the torn-paper mountains.

Full venue | Car view
--- | ---
[![Paper Valley surroundings](PaperValley-Venue.png)](PaperValley-Venue.png) | [![Paper Valley from the car](PaperValley-Chase.png)](PaperValley-Chase.png)

## Night Mail · The Arctic sorting hall

Postal workers watch from the loading dock and the sorting gallery. A red van waits outside in the snow.

Full venue | Car view
--- | ---
[![Night Mail surroundings](NightMail-Venue.png)](NightMail-Venue.png) | [![Night Mail from the car](NightMail-Chase.png)](NightMail-Chase.png)

## Totality · The eclipse observatory

Fans sit on sandstone steps under the radio dishes and on the observatory roof. The last light on the mesas outlines the plum court.

Full venue | Car view
--- | ---
[![Totality surroundings](Totality-Venue.png)](Totality-Venue.png) | [![Totality from the car](Totality-Chase.png)](Totality-Chase.png)

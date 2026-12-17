# Cove, Glasshouse and Pocket League

[Compare the concepts and game views](Compare.html) · [Approved art direction](README.md) · [Breakwater](Breakwater.md)

## Play

After building PaddleLeagueEditor, run [PlayVenues.cmd](../../../PlayVenues.cmd) on Windows and press **1**, **2** or **3**. Each opens Free Play using a separate profile under `Saved/VenuePlaytest`. To switch during a session, open **Settings → Video → Visual style**. The host can also change **Arena** in a multiplayer lobby. Both players need an updated build.

The three styles share the existing enclosure and goal geometry. Choose **Standard** for the approved ground-level layouts. All three also support Raised Goals and Reshuffle. Each stores a separate quality preset and environment setting. Grass density applies only to Stadium and Breakwater.

| Venue | Command line | Watch from the car | Overhead |
| --- | --- | --- | --- |
| Cove | `-Training -PaddleStyle=Cove` | [Terrace, sunset and balcony](InGame/Cove-Chase.png) | [Quay](InGame/Cove-Overview.png) |
| Glasshouse | `-Training -PaddleStyle=Glasshouse` | [Oak, palms and planted seating](InGame/Glasshouse-Chase.png) | [Palm house](InGame/Glasshouse-Overview.png) |
| Pocket League | `-Training -PaddleStyle=PocketLeague` | [Lamp, books and drawers](InGame/PocketLeague-Chase.png) | [Desktop](InGame/PocketLeague-Overview.png) |

## Environment and materials

- [Cove](../../../Source/PaddleLeague/Private/PaddleCove.cpp) places the terrace under a striped awning and gives the opposite balconies a view across the water. The stepped square and fountain are behind the blue goal.
- [Glasshouse](../../../Source/PaddleLeague/Private/PaddleGlasshouse.cpp) uses a barrel vault with slender mullions, tiered timber benches and palm beds. The floor shader lays staggered oak boards across the pitch. The cable lid remains below the glazing.
- [Pocket League](../../../Source/PaddleLeague/Private/PaddlePocketLeague.cpp) surrounds the felt pitch with a wooden ruler, pencil boxes, a jointed desk lamp and an open cabinet. The little figures stay still. Rain moves on the window behind the orange goal.

[Shared scenery](../../../Source/PaddleLeague/Private/PaddleVenue.cpp) batches the props, spectators and luminous surfaces by finish. All geometry is visual only. Low environment detail removes the spectators and stops sky movement. Medium brings back spectators, sea ripples and moving raindrops. High adds crowd motion to Cove and Glasshouse and birds to Cove.

The game uses faceted 3D geometry for the foreground and distant painted views on a sky dome. [PaddleOutdoorSample.cpp](../../../Source/PaddleLeague/Private/PaddleOutdoorSample.cpp) builds the same sky and playing surfaces in preview and through the material commandlet for packaging. The three PNGs ship in the UFS staging directory configured in [DefaultGame.ini](../../../Config/DefaultGame.ini).

## Panorama sources

The following backgrounds were created with the built-in Imagegen tool. The screens in the gallery are Unreal renders.

### [Cove.png](../../../Content/PaddleLeague/Venues/Cove.png)

Original panoramic background painting for a beautiful stylized 3D racing game. Wide 3:1 aspect ratio. A continuous wide level view straight out to the calm Mediterranean Sea at sunset from above water. Level horizon exactly halfway up the frame. The entire bottom half is calm rippling blue sea, down to bottom edge, with a luminous peach ribbon of reflected light a little to the right of center. Small yellow setting sun 60 percent across the image just above the horizon. The upper half is a lovely clear apricot pink sky fading up to soft periwinkle blue with a few soft long streaks of wispy clouds. On the outer left and outer right quarters, distant Italian Riviera hills on headlands in layers of violet haze, with a sprinkle of little terracotta roof houses, cypresses, warm glimmering window lights. The middle half is very quiet open water, with just one very small sailboat with a warm white triangle sail left of center. Restrained luminous color, elegant painterly realism. No text, no foreground shore or plants, no frames, no people, no sports field or other boats. Maximum resolution.

### [Glasshouse.png](../../../Content/PaddleLeague/Venues/Glasshouse.png)

Wide horizontal panoramic 3 to 1 aspect ratio. Background plate for a beautiful 3D video game. A soft luminous hazy botanical garden landscape as seen THROUGH misted translucent frosted glass. Sunlit palest soft powder blue sky top half. Lower half is soft blurred silhouettes of distant glassy silver green and golden yellow trees and tall tropical palms bathed in bright lemon yellow early morning backlight coming from top left. The foliage is soft-focus and diffused like a half-remembered dream. Dappled light. Darker moss-green foliage along full bottom edge. Keep tall trees toward the sides. Centre is particularly soft and restful. Continuous natural background, no frames no mullions, no visible glass structure, no paths, no field, no people, no text, no architecture, no lens flare, no sun disc. Full bleed, atmospheric, painterly realism.

### [PocketLeague.png](../../../Content/PaddleLeague/Venues/PocketLeague.png)

A panoramic texture showing a rainy nighttime window pane, viewed straight-on from a cozy desk looking out at a distant softly blurred apartment block. Wide cinematic horizontal THREE TO ONE aspect ratio. Entire image filled edge-to-edge by ONE continuous pane of glass, NO window frames, no dividing lines, no borders. Rain droplets and very fine vertical trails of water on the glass in crisp focus, dreamy out of focus apartment windows with golden amber light in loose groups of two or three behind the glass at different distances. Low contrast midnight navy and muted deep teal, touches of indigo against sparse warm gold bokeh. The upper quarter is darker empty night sky, lower 3/4 very soft distant buildings with a few golden windows. Comforting, moody evening in autumn. Beautiful, quiet, naturalistic. No interior, no people, no foreground, no neon, no text. Soft depth of field, no large bright lights. For a stylized videogame environment background plate, maximum resolution.

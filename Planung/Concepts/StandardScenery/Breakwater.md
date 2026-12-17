# Breakwater · Arena notes

[Approved overview](ThirdPass/Breakwater-Venue.png) · [Approved car view](ThirdPass/Breakwater-Chase.png) · [All four designs](README.md)

## Play

Choose **Settings → Video → Visual style → Breakwater**. From Stadium, move three steps right to Breakwater. Leave **Map** on **Standard** for the approved ground-level goals. You can also switch to Raised Goals. In a multiplayer lobby the host cycles **Arena**. Both players need a build that knows Breakwater.

On Windows, [PlayBreakwater.cmd](../../../PlayBreakwater.cmd) opens the editor game in Free Play after a Development editor build. It uses its own profile in `Saved/BreakwaterPlaytest`. To start from another launcher, pass `-Training -PaddleStyle=Breakwater`. Stadium remains the default.

## Inside Unreal

![Facing the sea from behind the car](InGame/Headland.png)

[Full arena from above](InGame/Coast.png) · [Kickoff](InGame/Kickoff.png) · [Clubhouse](InGame/Clubhouse.png) · [Looking inland](InGame/Inland.png)

These 2560 × 1440 captures show the Standard court. The overhead camera sits above the enclosure to show the whole coastline. In play, the original cables and walls frame the view. The buildings and slopes use simpler, faceted geometry than the painted studies.

## Art and layout

The orange end faces the sea. A white tower with one red band and a lit lantern rises above the left headland. Look across the other touchline for the clubhouse with a white veranda. Turn toward the blue goal for stone cottages, or drive up the wall for a view of the coastal slopes. The lighthouse, rocks, fences, buildings, spectators and windsocks have their own geometry. The clouds, distant headlands and whitecaps use a panoramic painting.

| Environment detail | What changes |
| --- | --- |
| Low | Static sky, water and windsocks. The tower, houses and fences remain. |
| Medium | Spectators appear. Clouds drift and the water moves. |
| High | Windsocks ripple, the crowd moves and birds cross the sky. |

Select **Flat**, **Sparse** or **Dense** grass independently. The turf uses Stadium’s contact shading and blade movement. Breakwater remembers its own choices. Existing saves retain their previous court IDs and start Breakwater at Quality.

## Implementation and review

- [PaddleBreakwater.cpp](../../../Source/PaddleLeague/Private/PaddleBreakwater.cpp) builds non-colliding scenery outside the camera recess. It batches geometry by finish. The lighthouse and windows share an emissive mesh.
- [PaddleOutdoorSample.cpp](../../../Source/PaddleLeague/Private/PaddleOutdoorSample.cpp) shares the outdoor lighting, grass, birds and enclosure. Breakwater uses a dedicated sky material and windsocks in place of flags. [PaddleArena](../../../Source/PaddleLeague/Private/PaddleArena.h) continues to own collision and boost pads.
- [Headlands.png](../../../Content/PaddleLeague/Coast/Headlands.png) ships as a UFS file via [DefaultGame.ini](../../../Config/DefaultGame.ini). The material commandlet generates `M_BreakwaterSky` in the same cook step as the other outdoor materials. If the panorama cannot load, the style swap fails before the active arena changes.
- Run `./Tools/CaptureStyle.ps1 -Style Breakwater -Mode Review` after building the editor. Inspect kickoff, the seaward end, clubhouse, inland end and high view under `Saved/StyleRuns`. Check the blue and orange goals from both sides and look for visible seams or scenery crossing the cables.
- Relevant automation covers `PaddleLeague.Settings.GraphicsModel`, `PaddleLeague.Settings.Graphics`, `PaddleLeague.Settings.StyleSwitch`, `PaddleLeague.Style.Swap`, `PaddleLeague.Menu.Flow`, `PaddleLeague.Camera` and `PaddleLeague.Online.Lobby`.

## Panorama source

The built-in Imagegen tool generated the background with the following prompt.

Create an original panoramic landscape skybox texture for a beautiful 3D game. Ultra-wide horizontal THREE TO ONE aspect ratio, maximum width. One continuous seamless CINEMATIC CYLINDRICAL PANORAMA, viewed high over Scottish Hebrides shoreline on a clear breezy afternoon in golden hour light. Horizon DEAD STRAIGHT at exactly 60% from the top. Top 60% all sky. Sky goes from soft clear azure overhead through pearly layered broken clouds lit with touches of pale gold near horizon. Sun is behind clouds offscreen. Ocean stretches from horizon all the way to bottom edge, gorgeous rolling deep teal sea with wind-streaks, fine glints of sunlight and whitecaps, quiet open water, NO foreground cliffs. The middle third of picture on horizon is calm OPEN OCEAN facing the Atlantic. Along the outer left and outer right thirds of the horizon, distant rugged grass-topped coastal sea cliffs and headlands recede out to sea, layers of atmosphere in pale blue mist. Wind-swept golden-green undulating sheep pasture on top with a few drystone walls. About a sixth of picture high at most. Avoid anything tall. Rich cinematic light, painterly realism like the background of an exquisite naturalistic racing game, appealing crisp detail and lovely atmosphere. Keep the centre all sky and water. No visible sun, no lighthouse or buildings, no people, no boats, no foreground terrain, no sports field, no words, no logo. The sea must touch the bottom edge all the way across. Very wide landscape.

# Paddle League · Visual styles (TODO item 10)

**16 December 2026 · [Standard scenery](Concepts/StandardScenery/README.md)**. The approved designs are Cove, Breakwater, Glasshouse and Pocket League. Breakwater adds a fourth selectable arena alongside Stadium, Classic and Alpine Dusk. The earlier plan below documents the first three venues.

**Implementation plan · 15 December 2026.** [Resolution and render scale](https://github.com/jonadevs/PaddleLeague/pull/10) and the [Classic framework](https://github.com/jonadevs/PaddleLeague/pull/11) are on main. Classic is the only playable style today. The PR numbers are separate from [TODO items 10 and 11](../TODO.md#10-choose-a-visual-style).

**Approved concepts.** Use the [sportier Modern Rally](Concepts/Modern-Rally-sport.png) in all three styles, with the short spoiler, graphite wheels, flared arches and twin exhausts. Pair it with the [white composite ball](Concepts/Ball-blue-touch.png). Its narrow glowing seams should stand out against the rugged Swiss Alps. Keep [C · Electric](Concepts/C-electric.png) in the [future backlog](../TODO.md#after-the-list).

**Outdoor styles.** Keep realistic Stadium and illustrated Alpine Dusk. Both will be selectable in **Settings → Video → Visual style** for Free Play and 1v1. The [approved gallery](Concepts/README.md#approved-refinements) guides the artwork. The game’s measured dimensions govern the mesh fit.

**Milestone 1 complete.** The [Blender import and game preview](../Tools/Art/README.md) passed. The [Classic report](ClassicBaseline/README.md) includes five images and native 4K fullscreen measurements. The only planned design review during development comes after both outdoor samples run in Unreal.

**Decisions from 14–15 December 2026**
- **Assets.** Generate static meshes with levels of detail (LODs) and materials offline. Instance repeated parts. Keep court collision in `APaddleArena` and draw the venue in one active `APaddleCourtStyle`. Animated elements such as trails can still use runtime geometry.
- **Team colours.** Blue (49, 127, 163) for the player and orange (230, 92, 26) for the bot in every style.
- **One shared Modern Rally model.** Replace the current car. A checked-in Blender Python script (`Tools/Art/Car/`) models one original, realistic, compact and boxy car that fills the 181 × 130 × 58 cm hitbox and the existing wheel positions. It has bevelled panels, panel gaps, lights, tyres and rims, and an original silhouette. Export the body and wheels separately with LODs. Every style uses this one model and changes only paint and materials (Alpine: cel shading and ink outlines). Use metallic blue and orange clear coat in Stadium Quality. Leave off logos and manufacturer branding for now.
- **Build order:** Stadium, then Alpine Dusk, then Classic polish.
- **Lumen:** off in every style. Test it on Stadium Quality in phase (e) and keep it only if Quality still holds 60 FPS at 4K.
- **First launch and existing saves:** Stadium · Quality when the full venues and settings ship. Preserve unrelated preferences and existing bindings.
- **4K targets on Jona’s PC.** At 3840 × 2160 fullscreen and 100% render scale, Performance (Low) should hold 200 FPS and Quality (High) at least 60 FPS. Record any lower-scale measurements separately. If a target is missed, keep native resolution and accept lower FPS. Let players remove detail manually. Never lower their render scale automatically.
- **Low shadows:** car and ball keep sun shadows on Performance.
- **Restore defaults on the Video tab:** resets display, resolution, render scale, frame limits, VSync, the FPS counter and the current style's quality to Quality, and keeps the selected style.
- **Outdoor lighting:** both venues use a fixed golden hour with the sun behind a long-side stand and clear of the main driving sightlines. Only the menu reveal ramps the floodlights.
- **Stadium.** A medium-sized professional venue in a Swiss Alpine valley. Open corners reveal snowy peaks and pine forests. Use a distant stylised crowd with subtle movement and team colours. Keep the enclosure and camera travel clear through the openings.
- **Environmental motion.** Show wind in the grass, tyre bend, powerslide clippings, slow clouds, waving flags, haze in the floodlights and occasional distant birds. Keep the light direction fixed. Reduce these together for slower machines and defer separate toggles.
- **Camera and finishing effects.** Fixed gameplay exposure, subtle bloom, very faint lens flare and no motion blur by default. Reserve depth of field for the menu. Omit camera shake and film grain entirely.
- **Item 11:** one bot level; ambient stadium sound only in the menu (crowd murmur, wind, floodlight hum from the procedural audio). Set up a Windows Shipping build and a packaging script so Quit and real performance can be tested outside the editor.

---

## 0. Current baseline after phase (a)

| Area | Where to start | Invariant |
|---|---|---|
| Court | [Arena](../Source/PaddleLeague/Private/PaddleArena.cpp) and [shared geometry](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp) | Keep all 29 collision shapes and fingerprint `359199185` in [Enclosure](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp). Boost pad positions and timers belong to the arena. |
| Venue | [Court style](../Source/PaddleLeague/Private/PaddleCourtStyle.cpp), [Classic](../Source/PaddleLeague/Private/PaddleStyleClassic.cpp) and [local fade](../Source/PaddleLeague/Private/PaddleSightFade.h) | The style owns the lights, scenery, pad visuals and fade. No visible part blocks a trace. |
| Skins | [Car and ball builders](../Source/PaddleLeague/Private/PaddleSkins.cpp) | Replace the visible skin on the existing actors. Keep the hubs, effects, ball marker and physics. |
| Settings | [Preferences](../Source/PaddleLeague/Private/PaddlePlayerController.h) and [Video tab](../Source/PaddleLeague/Private/SPaddleControlsMenu.cpp) | Resolution and render scale already work. Keep both independent of graphics quality. |

---

## 1. Architecture

### 1.1 Who owns what

| Actor | Owns | Collision |
|---|---|---|
| `APaddleArena` (existing) | All collision, unchanged: walls, roof, goal slabs, floor slab, banks and goal curves. Banks and goal curves keep their procedural collision mesh, now with `SetVisibility(false)`, so bounds and fingerprint stay identical. It also keeps the boost pad positions, timers and `StepBoostPads`, plus the court constants. Only the arena feeds `FPaddleCourtQuery::Gather` ([GameMode](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L99)). | Yes, only here |
| `APaddleCourtStyle` (new, abstract, one live instance spawned by the game mode at the origin) | Everything visible on and around the court, plus lighting, sky, fog and post-process. It owns the pad visuals and its own `FPaddleSightFade`, and it builds the car and ball skins. | None |
| `APaddleCar` / `APaddleBall` | Keep the chassis, body, wheel hubs, effect pools (embers, trails, jump burst), boost light and height-marker meshes. Skin parts hang under a `SkinRoot` scene component or the wheel hubs. | Unchanged |

**What a style supplies.** Each style class fills an `FPaddleStylePalette` and overrides a few builders:

| Part | Classic (port) | Stadium | Alpine Dusk |
|---|---|---|---|
| Pitch surface and markings | Flat turf bands, chalk and team lines | Mowed-stripe turf, blades near cars | Painted flat bands |
| Banks, bank line and distance marks | Current mesh and glow | Same shape, grass/painted concrete | Same shape, inked edge |
| Goals (frame, net, back panel) | Current | Own frame and net | Own, outlined |
| Cable enclosure (`FCableSpec` palette, posts, rails) | Current | Ridgeline-echo supports (item 8 leftover) | Same, painted |
| Surroundings | Recessed hall | Open bowl, apron, stands, mountain skyline, floodlights | Layered painted ridges, stands with amber windows |
| Lights, sky, fog, post-process | Current | Golden-hour sun, `SkyAtmosphere` and clouds, cool skylight | Painted dome, banded light, ink pass (High) |
| Pads (big/small shape, empty state) | Current shapes plus a clearer empty state | Own | Own |
| Car / ball skin | Shared car with simple paint, Classic ball | Shared car with realistic paint, original panelled ball | Shared car with cel bands and ink hull, illustrated ball |
| Effect and marker palette | Current colours | Tuned for grass contrast | Tuned for painted palette |
| Fade material | `M_SimpleTranslucent` | Style translucent with `"Color"` | Same |

Team identity (blue/orange), marker geometry, HUD and audio are shared and not owned by a style.

### 1.2 Interface sketch

```cpp
// PaddleStyle.h
enum class EPaddleVisualStyle : uint8 { Stadium, Classic, AlpineDusk, Count };
enum class EPaddleGraphicsPreset : uint8 { Performance, Balanced, Quality, Custom };
struct FPaddleGraphicsDetail { uint8 Shadows = 2, Reflections = 2, Scenery = 2, Effects = 2; }; // 0 Low, 1 Medium, 2 High

// PaddleCourtStyle.h
UCLASS(Abstract, NotPlaceable)
class APaddleCourtStyle : public AActor
{
public:
    static TSubclassOf<APaddleCourtStyle> ClassFor(EPaddleVisualStyle Style);
    bool Build(const APaddleArena& Court, const FPaddleGraphicsDetail& Detail); // hidden; false if an asset is missing
    void Activate();                                                           // show; the controller now uses this fade
    virtual void ApplyDetail(const FPaddleGraphicsDetail& Detail);             // no full rebuild where possible
    virtual void SkinCar(APaddleCar& Car, bool bBot) const;
    virtual void SkinBall(APaddleBall& Ball) const;
    virtual double ViewMargin(const FVector& Eye) const;                       // generalises APaddleArena::RecessMargin
    FPaddleSightFade& GetSightFade();
protected:
    virtual TArray<FSoftObjectPath> RequiredAssets() const { return {}; }      // phase (a) Classic has no dependencies
    virtual void BuildVenue() = 0;
    virtual void BuildLighting() = 0;
};
```

**C++ classes, not a data asset.** Every style is mostly geometry code. Colours and specs live in a reviewable struct, and the diff stays text. A `UPrimaryDataAsset` adds an editor round-trip for little gain. It can wrap the palette later if someone tunes art without code.

### 1.3 Swapping at runtime and in a paused duel

`APaddleGameMode::SetVisualStyle(EPaddleVisualStyle, const FPaddleGraphicsDetail&) -> bool`:

1. Spawn the new style hidden, load `RequiredAssets()` synchronously and call `Build`. If anything is missing, destroy it and return `false`. The caller keeps the old style and quality, does not save, and shows *"Couldn't load Alpine Dusk – kept Stadium."*
2. Call `Restore()` on the old fade, then `Activate()` the new style. `ApplySkin` the player car, bot and ball. Destroy the old style.
3. Apply the new style's saved graphics quality (§3.4).

**Never touched:** arena components, `Court` (gathered once from the arena, filtered to collision-enabled `WorldStatic`), `PaddlePhysics` bodies, velocities, boost, pad `ReadyAt`, phase, clock, score or camera preferences. Registering components needs no tick, so the swap works while the Settings menu has the world paused ([SetPause](../Source/PaddleLeague/Private/PaddlePlayerController.cpp)). Style ticks (floodlight ramp, wind) stay off while paused, so the preview is a still frame. Skin parts are `NoCollision` children of the simulating chassis, so nothing welds and mass, centre of mass and inertia stay the same. A test checks this.

The arena exposes `IsPadAvailable(Index)`. The style mirrors it in its tick and `SyncPads()`.

### 1.4 Traces and the camera are unaffected

- Every style primitive goes through one finisher, either `PaddleVisuals::AddMesh/AddDecoration` or a new `AddInstanced`. It sets `NoCollision`, ignores all channels and gets no overlaps or navigation. The existing Enclosure check (*"Visual-only parts ignore camera, visibility and probe channels"*) then runs over the style actor too.
- The ball marker traces object type `WorldStatic` ([PaddleBall.cpp](../Source/PaddleLeague/Private/PaddleBall.cpp#L141)). The physics step's probes use `FPaddleCourtQuery`, which only knows the arena. The chase camera sweeps `ECC_Camera` ([PaddleCar.cpp](../Source/PaddleLeague/Private/PaddleCar.cpp#L845)). None of these can meet a style part.

### 1.5 Sight fade

The [shared ceiling](../Source/PaddleLeague/Private/PaddleArena.cpp) sits [30.66 m above the pitch](../Source/PaddleLeague/Private/PaddleArena.h). Keep its collision unchanged. Extend the side mesh across the entire outdoor ceiling, leaving the sky and mountains visible between the cables. The first chase studies understate the ceiling. Check visibility at kickoff, under a high ball, on the wall and above the roof. Only fade the patch between the camera and play. Test for shimmer at midfield.

- Each style owns an `FPaddleSightFade`. The controller's `UpdateCameraManager` and `UpdateHiddenComponents` ([controller](../Source/PaddleLeague/Private/PaddlePlayerController.cpp)) call `Game->GetSightFade()`, which returns the active style's fade. Fade parts then live and die with their style, and no dangling parts survive a swap.
- The contract stays as in `PaddleSightFade.h`: registered parts need a `"Color"` vector parameter on every slot. A style passes its own translucent counterpart to `SetFadeMaterial`, and only the enclosure, goals and ceiling register parts.
- The fade grid (`FFadeGrid`, `AddFadingBox`, the visible path of `MakeBox`, `AddCablePanel` and its callers) moves to the style base, because only visuals fade.

### 1.6 What moves where

| From | To |
|---|---|
| `ClipToRegion`, `ClipPolygon`, `CourtPlanes`, `AddStripMesh`, `APaddleArena::AddRamp`, `AddBankLine`, the wall-boundary/inset maths in `BuildCourt`, the pad position table | **`PaddleCourtGeometry.h/.cpp`**: pure functions returning `FMesh`, used by both the arena (collision) and the styles (visuals) |
| Arena constructor lights and sky; `BuildRoof` lights, beams and diffusers; `BuildRecess`; the visible halves of `BuildCourt`, `BuildGoal` and `BuildBoostPads`; `AddCablePanel`, `AddCableWall`, `BuildCableLid`; the fade grid; `SightFade`; the pad `Tick` | **`PaddleCourtStyle.h/.cpp`** (shared builders driven by the palette) and **`PaddleStyleClassic.cpp`** (recess, roof lights, indoor sky) |
| `APaddleCar::BuildBodywork` shell, panels, plumes and wheels, `FBodySection` and `BuildLoft`; hard-coded effect colours | **`PaddleSkins.h/.cpp`** (`BuildClassicCar`, later Stadium and Alpine). The car gets `ApplySkin(const FPaddleCarSkin&)`, keeps its effect pools and re-points `BoostPlumes`. |
| Ball decorations and marker colours | `PaddleSkins.cpp` (`BuildClassicBall`). The ball gets `ApplySkin` and `SetMarkerPalette`, and the marker meshes stay on the ball. |
| New | **`PaddleStyle.h`** (enums, detail, palette), **`PaddleGraphics.h/.cpp`** (preset tables, scalability mapping), **`PaddleStyleStadium.cpp`**, **`PaddleStyleAlpine.cpp`** |
| Stays in the arena | Collision builders (`AddWallCollision`, the invisible `AddBox`/`AddStrip` path, slabs, hidden banks and curves), `StepBoostPads`/`ResetBoostPads`, constants, `RecessMargin` (Classic's `ViewMargin` calls it) |

### 1.7 Phase (a) as built

Where the code differs from the sketch above:

- **`APaddleStyleClassic` is declared in `PaddleCourtStyle.h`** (Unreal needs a header for every `UCLASS`); its code is in `PaddleStyleClassic.cpp`. Later styles can get their own headers.
- **`Build(APaddleArena&, …)`** reads the court constants and boundary from the arena and `PaddleCourtGeometry`. `SkinCar`, `SkinBall` and `ViewMargin` are pure virtual; `ClassFor` returns no class for Stadium and Alpine Dusk yet, so `SetVisualStyle` returns `false` for them.
- **Pads.** The style mirrors `IsPadAvailable` in its tick and in `SyncPads()`. `SyncPads()` also runs at the end of `Build` and from `APaddleGameMode::ResetBoostPads()`, because the style doesn't tick while the Settings menu pauses the world.
- **Ball marker colours** travel in `FPaddleBallSkin` and are set by `APaddleBall::ApplySkin`; there is no separate `SetMarkerPalette`.
- **Mesh roles.** `PaddleVisuals::AddMesh` takes an `EMeshRole` (`Visual`, `Shaded`, `Solid`). The style draws the banks and goal curves as `Shaded` copies (static, shadow-casting, no collision) of the arena's hidden `Solid` meshes, so they render as before. The arena keeps its collision components in the old creation order, which keeps `FPaddleCourtQuery` hits and the fingerprint identical.
- **Test hook.** `APaddleCourtStyle::ForcedMissingAsset` (automation builds only) is added to `RequiredAssets()` so `Style.Swap` can force a load failure. A failed load logs *"Couldn't load … for the … style"*.
- **Defaults.** Phase (a) starts in Classic (`APaddleGameMode::DefaultVisualStyle`). `-PaddleStyle=` accepts `Stadium`, `Classic`, `AlpineDusk` or `Alpine`; an unknown or unbuilt style falls back to Classic with a warning.
- **Render scale.** `PaddleStyle.h` and `PaddleCourtStyle.h` state that no style or graphics preset may change the resolution, render scale (`sg.ResolutionQuality`, written only by `APaddlePlayerController::ApplyRenderScale`), frame limits, VSync or display mode.

---

## 2. Assets

| Need | Code only | Needs an asset |
|---|---|---|
| Court, enclosure, stands, ridges | ✓ `FMesh`. Extend it with UVs and vertex colours, which `CreateMeshSection_LinearColor` already accepts. | — |
| Lights, `SkyAtmosphere`, volumetric clouds, height fog, post-process settings, reflection captures, HISM instancing | ✓ components configured in C++ | — |
| Clear coat paint, turf stripes, grass that bends, cel bands, ink outlines, painted sky gradient, dithered fade | — | ✓ `UMaterial`. Material graphs can't be built in a packaged game, only in the editor. |
| LOD, Nanite, distance fields (Lumen) | ✗ for procedural meshes | Static meshes |

### 2.1 Asset workflow

The [development probe](../Tools/Art/README.md) establishes the FBX settings and scripted import for Blender 5.3.1 and UE 5.9. Keep production assets separate from `DevProbe`, which is excluded from cooking.

1. **Author the car in Blender.** Keep the generator and its run instructions in `Tools/Art/Car/`. Record the Blender version, export options, axes, units and material slot names with the script. Start from factory settings in background mode. Use the tested FBX settings and validate the plain body and wheels before detailing the panels.
2. **Import into Unreal.** Use a checked-in editor script at `Tools/Art/BuildStyleAssets.py` to import the meshes, build material assets, generate static venue pieces and save under `Content/PaddleLeague/Styles/`. The [authoring command](../Tools/Art/BuildStyleAssets.ps1) enables the Python Editor Script Plugin for that process. Run the same import twice and check for duplicate assets, changed pivots or reordered slots.
3. **Ship the generated assets.** Commit the scripts as text and generated Unreal assets through the existing [Git LFS rules](../.gitattributes). Keep temporary exports outside Content. A fresh checkout with LFS files must run without Blender or editor scripting. Validate the cooked files again in item 11.

### 2.2 Materials and loading

**Proposed library.** Every surface material exposes `"Color"`, so `SetColor` and the fade keep working.

| Asset | Use |
|---|---|
| `M_PaddleSurface` | Opaque lit; `Color`, `Roughness`, `Metallic`; multiplied by vertex colour. Drop-in for `BasicShapeMaterial`. |
| `M_PaddlePaint` | Clear-coat shading model; `Color`, `ClearCoat`, `ClearCoatRoughness`, procedural flake. Stadium cars. |
| `M_PaddleTurf` | World-aligned mow stripes and macro noise. Stadium pitch. |
| `M_PaddleGrass` + blade clump meshes | Two-sided masked blades; wind and bend away from up to 4 positions from the MPC (cars, ball). HISM near the cars. |
| `M_PaddleToon` | Unlit; light from `MPC.SunDirection` quantised into 2–3 bands plus rim. Alpine cars, ball, scenery. |
| `M_PaddleInk` | Unlit; pushed out along the normal with view-distance scaling. Used on a reversed-winding hull copy (inverted-hull outline). |
| `M_PaddlePaintedSky` | Unlit dome with gradient bands, ridge layers and dust. Alpine. |
| Translucent counterparts with `"Color"` | Fade, per style |
| `MPC_PaddleStyle` | `SunDirection`, `WindTime`, `Trample0..3`, `FloodlightLevel` |

**Rules.**
- Classic keeps its simple engine materials. Once the new car lands, all three styles require its meshes. Include them in `RequiredAssets()` and in headless test checkouts.
- Validate the shared car before the first skin is built. Classic can cover a missing outdoor venue, but a missing shared mesh needs an explicit asset error. Test the two failures separately.
- Add `+DirectoriesToAlwaysCook=(Path="/Game/PaddleLeague/Styles")` to `DefaultGame.ini`.
- Preload all style materials at startup to avoid a first-switch shader hitch.

### 2.3 Car and ball fit checks

Use [PaddleCar.h](../Source/PaddleLeague/Private/PaddleCar.h) and [the hub transforms](../Source/PaddleLeague/Private/PaddleCar.cpp) as the source of truth. Check the imported result in Unreal centimetres with +X forward, +Y right and +Z up.

**Automated fit checks.** [Tools/FitChecks.md](../Tools/FitChecks.md) measures the table below against the live skin: hubs, wheel radius, roundness and ground contact, steering clearance, body against the box, exhausts, ball shell and visual-only flags. Run `PaddleLeague.Fit` with `-FitStrict` for the new car and ball, and `Tools/CaptureStyle.ps1 -Mode Fit` for front, side, rear, elevated, wheel and roof-carry previews. Mark the two exhaust outlets with `Exhaust*` sockets or `PaddleExhaust` tags so the outlet check can run.

| Feature | Target in chassis space | Visual check |
|---|---|---|
| Body origin | Centre of the 181 × 130 × 58 cm collision box, half extents (90.5, 65, 29) | Match bumper, roof and side contacts at gameplay distance. The chassis centre sits 57 cm above level ground at ride height. |
| Four hubs | X = ±`WheelBaseHalf` (≈56.02), Y = ±`TrackHalf` (≈53.57), Z = `WheelRadius - RideHeight` (−32) | Centre each wheel pivot on its axle. Mount wheels on the existing hubs with uniform scale and 25 cm radius. Check roundness, ground contact at Z = −57, full rotation and front steering through ±28°. |
| Exhausts | X = −89.5, Y = ±30, Z = −11.5 | Centre each visible outlet on its existing [boost plume](../Source/PaddleLeague/Private/PaddleCar.cpp). Check for a gap or clipping during boost, air roll and a paused style change. Keep the two dark bores readable with boost off. |

The box measures the chassis. The tyres extend 28 cm below it. Never stretch the entire assembly into the box. Check every LOD, both team colours, the parked preview and live dribbling. Disable mesh collision and overlaps. Leave the hitbox, handling, wheel probes and mass properties unchanged.

**Cabin detail.** Propose B for normal play, with tinted glass, a dashboard and simple seats. Compare it with A (opaque dark windows and no cabin rendering) at native 4K in chase view, a two-car duel and the parked preview. Compare median and p95 GPU times with identical camera paths, including close-ups where [layers of transparent glass add work](https://dev.epicgames.com/documentation/unreal-engine/using-transparency-in-unreal-engine-materials?lang=en-US). Use A on Performance if B proves costly. Keep the cabin separable so a future car customisation screen can offer A, B and C (full interior) without changing the body or collision. Defer C and that screen.

**Ball.** Use a white composite shell, recessed dark seams and restrained illuminated inlays. Start neutral, show the last car’s team colour on touch, briefly brighten on hard shots, and clear the colour on restart. Wall and ground contacts must never claim a team touch. Check readability in sun and shadow, including the marker in both cameras. Use the same cues in all styles.

**Scale check.** [RocketSim’s standard collision radius](https://github.com/ZealanL/RocketSim/blob/main/src/RLConst.h) and [RLGym’s reference](https://rlgym.org/Cheatsheets/game_values) give 91.25. At the project scale of 1.5 this yields 136.875 cm, rounded to the existing [137 cm radius](../Source/PaddleLeague/Private/PaddleBall.h). The 274 cm diameter spans about 1.51 chassis lengths, consistent with the [reference car dimensions](https://github.com/ZealanL/RocketSim/blob/main/src/Sim/Car/CarConfig/CarConfig.cpp). Check the visible surface at roof and ground contact. Keep the physics radius unchanged.

---

## 3. Graphics settings

### 3.1 Saved model

The new `UPROPERTY`s are appended to `FPaddlePreferences` in the same save slot. Tagged serialisation loads old saves with these defaults:

```cpp
UPROPERTY() int32 VisualStyle = NoStyleChosen;        // -1: use APaddleGameMode::DefaultVisualStyle
UPROPERTY() TArray<FPaddleGraphicsChoice> Graphics;   // one per EPaddleVisualStyle: Preset (Quality), Grass and Environment (-1 = follow the preset)
```

These are the defaults as built in change 15. `NoStyleChosen`, rather than 0, keeps today’s Classic start for old saves. Change 16 makes the default Stadium, and old saves follow it without a second migration. The array is indexed by `EPaddleVisualStyle`, so never renumber that enum. Initialise only missing graphics fields on migration. `Clamp()` repairs invalid ranges and missing entries. Restart twice with a pre-update save to verify that a later choice sticks. Preserve all unrelated settings, including bindings, camera, display mode, resolution, render scale, both caps, VSync and the FPS counter.

**Video → Restore defaults** keeps the selected style and every other style’s saved quality. Set the current style to Quality and restore fullscreen, native resolution, 100% render scale, 200 FPS in play, 60 FPS in menus and background, VSync off and FPS display off.

### 3.2 Presets

| | Shadows | Reflections | Grass & scenery | Effects |
|---|---|---|---|---|
| **Performance** | Low | Low | Low | Low |
| **Balanced** | Medium | Medium | Medium | High |
| **Quality** | High | High | High | High |

Balanced keeps nearby detail and cuts distant scenery, shadow range and reflection cost first. The table describes internal settings. Keep the first **Customize** panel to two proposed controls.

| Control | Performance | Balanced | Quality |
|---|---|---|---|
| Grass | Flat striped turf, no blades | Sparse nearby blades | Dense reactive blades |
| Environment detail | Low, still crowd and simplified scenery | Medium, limited motion and distant detail | High, full ambience and crowd movement |

Keep these overrides independent. Flat grass removes blade motion and clippings while preserving markings, bank lines, pads and shadows. Environment detail scales the crowd, flags, clouds, birds and haze. Keep the Grass row for Stadium only, since Classic and Alpine have painted surfaces. Hide unavailable controls. Leave shadows, reflections and other effects under preset control. Each style remembers its base preset and overrides. Show **Custom** when an override differs, preserve the base settings on restart and clear overrides when reselecting a preset.

**Alpine Dusk performance test.** Compare against Stadium on the same PC and at the same resolution, render scale, preset and camera poses. Start with painted turf, layered ridge artwork, simple shading bands and silhouette outlines on the car and ball. Avoid a full-screen outline pass on Performance. Profile the outline cost separately and report GPU and total frame times. Preserve shadows for the car and ball.

### 3.3 What a level does

| Group | Low | Medium | High | Engine side |
|---|---|---|---|---|
| **Shadows** | Sun shadow for the cars and ball only, short range; no local light shadows | Medium cascade range; 2–8 shadowing local lights (Classic today: 8) | Full range, contact shadows on the cars and ball | `sg.ShadowQuality` 1/2/3 (never 0), light `CastShadows`, `DynamicShadowDistanceMovableLight` |
| **Reflections** | One reflection capture, no SSR, clear coat off | SSR plus captures | SSR at quality 3, clear coat and flake, subtle Classic floor reflection | `sg.ReflectionQuality`, `r.ReflectionMethod 0/2` |
| **Grass & scenery** | Flat striped turf without blades, near scenery layer, stand silhouettes | Sparse blades about 6 m around the cars and ball, distant layers trimmed | Dense blades about 12 m with tyre bend, all parallax layers, windows and crowd | `sg.FoliageQuality`, `sg.ViewDistanceQuality`, style HISM counts |
| **Effects** | Ember and spark pools halved, no dust, low bloom | Default | Full, illustrated light and dust (Alpine), subtle floodlight bloom | `sg.EffectsQuality`, `sg.PostProcessQuality`, pool sizes |

**Readability floor at every level:** ball marker, cable boundaries and bank lines, pad states, trails, chevrons and boost plumes. These sit outside the groups.

Change 15 builds this mapping in `PaddleGraphics::ToQualityLevels`:
- Low, Medium and High are engine levels 1, 2 and 3, never 0.
- Shadows set `sg.ShadowQuality` and reflections set `sg.ReflectionQuality`.
- Grass sets `sg.FoliageQuality` and environment detail sets `sg.ViewDistanceQuality`.
- Effects set both `sg.EffectsQuality` and `sg.PostProcessQuality`.

`FPaddleGraphicsDetail` splits the old Scenery level into `Grass` and `Environment`, so the two overrides stay independent. `sg.AntiAliasingQuality`, `sg.TextureQuality`, `sg.ShadingQuality`, `sg.GlobalIlluminationQuality` and `sg.LandscapeQuality` follow the preset (1/2/3) and are not offered under Customize. Resolution scale is not touched. The distances are starting points to be measured in phase (e).

### 3.4 Applying

- `PaddleGraphics::Resolve(Choice, Style)` is a pure function that returns the style’s detail levels. `ToQualityLevels(Choice, Style, Current)` returns `Scalability::FQualityLevels` and copies the render scale from `Current`. `Settings.GraphicsModel` unit-tests both. Per-style cvars such as `r.ReflectionMethod` arrive with the Stadium and Alpine visuals. Classic needs none.
- `ApplyVideo` writes these levels into `UGameUserSettings` **before** `ApplySettings`/`ApplyNonResolutionSettings`. Otherwise `ApplyDisplayMode` re-applies stale scalability. The frame rate limit is set from `Preferences` in the same function, and `RefreshFrameLimit` runs last, so quality can't move the FPS cap. A test checks `GEngine->GetMaxFPS()` and `GetFrameRateLimit()` across all presets.
- A new `CanApplyGraphics()` behaves like `CanApplyVideo` but is allowed under `-UseFixedTimeStep`, because it doesn't touch frame timing. This lets screenshot and frame runs set presets. In the editor (PIE) only the style detail applies, so the editor viewport is left alone.
- `Style->ApplyDetail()` toggles visibility, instance counts and light shadow flags. Update blade instances independently of environment detail.
- **On startup**, if the saved style fails to load, the session runs Classic, the saved choice is kept and a one-line notice appears.
- **Preview.** The Video tab panel sits on the left, and the paused scene and parked car stay visible on the right. This is the same layout as item 11.

### 3.5 Lumen

**Facts.** Lumen is off today. Procedural geometry is invisible to software Lumen. The default 200 FPS cap is a 5 ms frame.

Start Stadium Quality with sky light, sun, captures, SSR and contact shadows. In phase (e), compare the same three views at native 4K with Lumen off and on. Record screenshots and frame times against [Epic's guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine). Keep Lumen only for Stadium Quality if it visibly improves the scene and still sustains at least 60 FPS across all views. Recheck that other styles and presets stay off.

### 3.6 Optional upscaling investigation

As checked on 15 December 2026, [NVIDIA’s DLSS package](https://developer.nvidia.com/rtx/dlss) for UE 5.9 targets Preview 2 only and is a beta. [AMD lists FSR support through UE 5.8](https://gpuopen.com/learn/ue-fsr/). Neither establishes shipping support for this UE 5.9.0 project. Recheck both before integration. Keep native rendering as the baseline. If supported later, test opt-in upscaling on grass, mesh cables, ball seams, HUD edges and fast camera movement. Leave frame generation off and exclude generated frames from performance targets.

---

## 4. Phased plan

### Option C · Balanced first playable version

**Decision · 15 December 2026.** Give the Modern Rally car, the ball and realistic Stadium the most development time. Aim for a playable visual overhaul in two development days after work resumes. This is a stretch goal. Keep the numbered changes below as the longer-term checklist and group related work into playable builds. Check off each item only when its own tests pass.

| Priority | First playable scope |
|---|---|
| 1 · Car and ball | Begin with the plain body and independent wheels in Classic (03). Prioritize the silhouette, tinted glass, team colours, twin exhausts, round wheels and ball visibility. Keep all existing hitboxes and handling. |
| 2 · Stadium | Focus on the golden-hour light, Alpine skyline, striped turf, readable cable walls and ceiling. Start with simple stands and spectators. Keep the shared outdoor sample review after 08. |
| 3 · Style choices | Reuse the outdoor layout for an illustrated Alpine Dusk with painted mountains and cel shading. Keep the existing Classic venue with the shared car and ball. Connect simple style and preset controls when the styles work. |
| 4 · Menu and release | Deliver a simpler pitch-side menu with the parked car, Free Play, 1v1, Settings and Quit. Check the packaged build on Windows. |

If time runs short, defer cabin detail, reactive grass, crowd animation, airborne particles, elaborate menu transitions, Classic polish and extended performance experiments. Keep the gameplay regression suite, save migration, basic frame-time checks and visual inspection of each playable build. The native 4K targets remain goals to measure.

**Progress.** Changes 01–02, 15 and 21a are complete. The [Option C car and ball](../Tools/Art/README.md#modern-rally-and-orbit) are playable in Classic. The outdoor samples (07–08) passed screenshot review. The motion check is still open. Keep 04–06 open for the remaining visual comparisons and motion checks. Change 16 and the first pass of 18–20 are implemented. Runtime and release checks are pending. [TODO](../TODO.md#10-choose-a-visual-style) tracks features and [the gallery](Concepts/README.md) records the approved art direction.

**Already complete · phase (a).** Resolution and render scale merged in PR #10. PR #11 separated the Classic visuals from collision and added `PaddleLeague.Style.Swap`. Blender 5.3.1 and its background Python and FBX tools were checked locally. The concepts are approved. Only Classic is playable today.

**Keep every merge playable.** Start each change from the last working build. Keep partial assets and venues behind development previews. Leave Classic and the existing Free Play entry point available while their replacements are incomplete. Keep gameplay code and visual changes separate. If a change breaks contact, camera behaviour, saved preferences or match state, isolate it before adding more work on top.

### Milestone 1 · Establish a baseline

- [x] **01 · Capture Classic.** [Five camera views, 29 passing tests and native 4K fullscreen measurements](ClassicBaseline/README.md). Use run `20261215T010723Z_653F2316` for the comparisons below.
- [x] **02 · Prove the asset workflow.** [The probe and verification results](../Tools/Art/README.md#verification) cover a fresh import, two reimports, a clean GitHub checkout with LFS, a preview with Python disabled and the [Classic comparison](ClassicBaseline/README.md).

### Milestone 2 · Build the car and ball in Classic

- [x] **03 · Fit a plain car body and wheels.** Preview the unpainted body and four independent wheels on the existing hubs. Use the [fit checks](#23-car-and-ball-fit-checks). Show side, front and rear views at rest, full steering lock and during a roof carry. Correct the model if contact looks wrong. Leave physics untouched.
The new car passed all 50 strict checks and the ball passed all 13. The fit previews cover the two full-lock angles, a rolled boost pose and floor and roof contact. The existing shot and match tests now check the inlays on real touches, including a hard strike, a soft push, an orange save and a reset. The paused swap test checks their colour after rebuilding. Detailed cabin and LOD comparisons, moving air rolls, a separate wall-bounce colour check and a side-by-side camera review remain open.

- [ ] **04 · Finish Modern Rally.** Follow the [sporty revision](Concepts/Modern-Rally-sport.png) for panels, graphite wheels, lamps, diffuser and twin titanium outlets. Add team colours and LODs. Compare cabin costs, check both boost plumes through an air roll and run the paused swap test. Make this the shared car only when it passes.
- [ ] **05 · Fit the ball.** Apply the [white shell and recessed seams](Concepts/Ball-blue-touch.png) at the existing 137 cm radius. Check floor and roof contact, spin and the height marker in both cameras. Compare the same dribble and shot against 01.
- [ ] **06 · Light the last touch.** Drive the inlays from existing contact events. Check blue and orange touches, hard shots, wall bounces, a paused style change and a neutral reset. Verify the effect changes no contact result. Repeat the Classic timing run to isolate the cost of the new skins.

### Milestone 3 · Compare two small outdoor samples

Phase (b) ends here. Use the same corner, one goal end and a 20 m turf strip in both samples. Keep these out of the player-facing selector.

- [ ] **07 · Build the Stadium sample.** Add only the UVs, vertex colours, instancing and material generation needed for the sample. Show the Swiss skyline, striped turf, a patch of bending grass, fixed golden-hour light and both team colours. Record frame times with blades on and off.
- [ ] **08 · Build the Alpine Dusk sample.** Reuse the same geometry, camera and sunlight direction. Add painted ridges, flat turf, cel shading and ink outlines. Compare visibility and rendering cost with outlines on and off. Capture both samples and Classic through the same five views below.

**Editor preview · 15 December 2026.** The two sample actors share the existing Classic court builders, Modern Rally and Orbit. The far end has two stand sections, flags, a tree line and a fixed Alpine panorama. Stadium has a 20 × 8 m blade patch at kickoff. Alpine Dusk uses the same peaks, with banded shading and reversed hulls on the match meshes. The materials are transient editor graphs. Classic stays the default and no saved settings change.

**Review on Mac.** With the UE 5.9 editor target built, run from the project root.

```sh
Tools/ReviewOutdoor.command Stadium
Tools/ReviewOutdoor.command AlpineDusk
Tools/ReviewOutdoor.command
```

The first two open Free Play individually. The last runs all three styles in separate processes and writes fourteen images per style to `Saved/StyleRuns`. It includes the five baseline poses, the front wheel, identical blue and orange car poses, both sizes of boost pad before and after pickup and two views of the same stand. The pad captures use real pickups and check the arena state before saving. `GrandstandHigh` and `GrandstandLow` change only Environment detail, then restore the original settings. Use `-NoSampleGrass` after Stadium or `-NoSampleInk` after AlpineDusk for the visual comparison. On Windows use `Tools/CaptureStyle.ps1 -Mode Review -Style Stadium`, then repeat for AlpineDusk and Classic. Run `PaddleLeague.Style.Swap` with `-StyleReview` to visit both samples during the paused match. Run Enclosure, LocalFade and WallView for each style.

**Mac capture results · 15 December 2026.** The Terminal launch passed `PaddleLeague.Style.Samples` for all three styles. All 24 PNGs were verified at 2560 × 1440. The runs in `Saved/StyleRuns` are Classic `20261215T140655Z_61BB2FCB`, Stadium `20261215T140817Z_4DDE74ED` and Alpine Dusk `20261215T140925Z_62D93801`. The local comparison is in `Saved/StyleRuns/CourtReview.html`.

Stadium loses blue body detail in the roof carry and the sparse grass has dark triangular tips at wheel height. Try softer fill and tune blade lighting before extending the turf. Alpine Dusk separates the car from the pitch more clearly, though the distant ball overlaps a bright cloud and cable grid. Review both in motion. Jona approved the visual direction and current level of detail from the Unreal screenshots on 15 December 2026 for the hobby version.

**Mac regression results · 15 December 2026.** All 12 checks passed with `Tools/ReviewOutdoor.command Checks` on commit `c99b953`. Enclosure, LocalFade, WallView and Swap passed from Classic, Stadium and Alpine Dusk. These headless tests use a fixed simulation clock. The motion review remains open. Keep the 4K comparisons on the gaming PC.

**One design review in Unreal.** Show the comparisons and timings to Jona together. Record approval or requested revisions here before expanding either venue. This review checks the actual result in motion. The concept images are already approved.

### Milestone 4 · Complete the venues

**First playable pass · 15 December 2026.** The two outdoor venues now have stands at both ends, a tree line, ridge supports, lamps and a parked-car view. Stadium grass uses a moving 32 m window with world-fixed roots and a fading edge. The fill light, crowd and flag motion, pad shapes and Classic gallery detail have changed. The previous captures and 12 passes above predate this work. Review these changes in motion.

**Build and verification · 15 December 2026.** The Mac editor build and material generation passed. All six headless checks passed from each starting court. With rendering enabled, `Settings.StyleSwitch`, `Menu.Flow` and `Style.Swap` passed from Stadium. Run `./Tools/ReviewOutdoor.command Playtest` for the six tests per style and interactive menu. Run screenshot capture separately because `-StyleScreens` bypasses normal player settings. Check packaged materials, Quit, saved court after restart and performance on Windows.

- [x] **09 · Enclose the shared outdoor court.** Cable walls continue across the 20.48 m ceiling at 1.4 m spacing. The rails stay in their local fade patches. Each pair of adjacent supports meets at a shared saddle. The bank marks follow the court perimeter.
- [x] **09 · Review in motion.** [Windows 4K wall and aerial review](#wall-and-aerial-review) completed for all three courts. The outdoor ceiling strands now have a deeper profile. Some distant lines still break up at shallow angles.
- [ ] **10 · Finish the Stadium layout.** Extend the apron, stands, mountain layers and goals beyond camera travel. Fit the parked-car position and distinct full and empty pad visuals. Add `Style.Venue` checks for positive view margin at every wall camera pose and correct pad states after pickup and reset.
- [x] **11 · Stadium turf.** Flat hides the blades. Sparse and Dense use overlapping 8 m and 32 m patches with world-fixed roots. The original 165,000 blades are split between fine grass near the wheels and wider coverage. Both cars and the ball bend the grass. The outdoor sun has priority over the fill.
- [x] **11 · Stadium lighting.** Keep the sun aligned with the skyline and exposure fixed. Broaden the warm highlights, lift the shaded side of the car with cool fill and reduce glare on the mowing bands. Flat turf and blades share a short-range shading term at the chassis, tyres and ball. It fades with height and clears when the actor is hidden. The sun casts the long shadows.
- [x] **11 · Verify on Windows.** Completed the [4K grass comparison and scripted stand-shadow crossing](#stadium-lighting-comparison) on 16 December.
- [x] **12 · Turf and stand movement.** Low environment detail disables wind and clippings. Medium adds a light breeze and powerslide clippings on Stadium turf. High strengthens the breeze and animates the crowd and flags on both outdoor courts.
- [x] **12 · Outdoor atmosphere.** Both venues use a separate cloud layer masked by the mountain skyline. Low keeps clouds still. Medium adds drift and soft haze beneath the lamps. High increases both effects and adds five birds above alternating stands for 20 seconds each minute. The flock follows game time and the haze follows the menu lamp reveal. Neither changes exposure, casts shadows or affects collisions.
- [ ] **13 · Complete Alpine Dusk.** Extend the painted scenery, outline treatment, pad states and parked-car view around the court. Compare the same plays with Stadium, including an aerial near the cables. Check each detail level and record the cost of the ink treatment.
- [ ] **14 · Polish Classic.** Preserve the simple indoor look. Refine pad states, edges, shadows and floor reflections, and place the parked car. Recheck all three venues using the same wall and dribble views.

#### Wall and aerial review

After building the Windows editor, run the camera suite once per starting court.

```powershell
foreach ($court in 'Stadium', 'AlpineDusk', 'Classic') {
    .\Tools\CaptureStyle.ps1 -Mode WallRun -Style $court
}
```

`WallRun` captures the right and left climbs, one corner, a ceiling turn, the back of a goal, a boosted jump off the wall and a dribble. Each court produces 150 numbered PNGs under its own `Saved/StyleRuns` folder, about 1.3 GB. The gameplay camera runs at a fixed 60 Hz at 3840 × 2160 and 100% render scale. The dribble places the ball ahead of the car every frame to test framing. In the jump the ball stays at midfield.

**16 December 2026 · Windows editor, Radeon RX 9070 XT.** All three courts passed `Camera.Enclosure`, `Camera.LocalFade` and `Camera.WallView`. In 11 drives per court, the minimum camera clearance from the scenery was 185 cm in Stadium, 184 cm in Alpine Dusk and 166 cm in Classic. No distant patch faded. Ball cam kept the ball centred and the horizon level. The scripted checks also covered reversing, chase cam and the longest camera boom.

The original ceiling stripe crossed the ball in `Wall_Ceiling_004.png` even though the cable check reported zero obstruction. The ceiling paint now faces into the court and the enclosure test checks all four marking materials. The stripe cleared the ball in the repeat captures. In Stadium and Alpine Dusk, deeper roof strands reduced broken lines against the sky and the apron and forest floor lost the bright reflection visible from above. Some fine shimmer remains at grazing angles. The blue car's underside is dark on wall climbs, especially in shade.

#### Stadium lighting comparison

Use `-StyleLighting` with `-PaddleStyle=Stadium` and the existing screenshot or timing automation. On Windows, run from the project root after building the editor.

```powershell
.\Tools\CaptureStyle.ps1 -Mode Review -Style Stadium -Lighting
.\Tools\CaptureStyle.ps1 -Mode Fullscreen -Style Stadium -Lighting
.\Tools\CaptureStyle.ps1 -Mode ShadowRun -Style Stadium -Lighting
```

The review adds six 2560 × 1440 images to the standard fourteen. Each pair places the car, ball, height marker and small pad together in direct sun and under the opposite stand roof. Only grass density changes between pairs. Check for clear seams in shade, visible tyre contact and glare obscuring the markings. The 3840 × 2160 timing run measures just these six views. Its CSV stays in the run folder under `Saved/StyleRuns` so it cannot change the standard three-view comparison.

`ShadowRun` uses the gameplay camera and launches the car and ball towards the south stand. It captures one second per grass level at a fixed 60 Hz, offscreen at native 4K. Review the numbered PNGs in each sequence for tyre contact, the ball marker and changes in the grass as the shadow crosses the view. Use the separate fullscreen run for real-time performance.

**16 December 2026 · Radeon RX 9070 XT, Windows editor, fullscreen at 3840 × 2160 and 100% render scale.** Run `20261216T014154Z_4624B6AC` on `ca1503b`. Each view ran for ten seconds after two seconds of warm-up. Dense grass added 0.46 ms in sun and 0.43 ms in shade to the median frame time compared with Flat. All six views stayed below the 16.67 ms Quality budget at the 95th percentile.

| Grass | Sun median | Shade median | Sun p95 | Shade p95 |
|---|---:|---:|---:|---:|
| Flat | 9.87 ms | 9.81 ms | 10.90 ms | 10.23 ms |
| Sparse | 10.03 ms | 9.99 ms | 11.13 ms | 10.37 ms |
| Dense | 10.33 ms | 10.24 ms | 11.47 ms | 10.62 ms |

**Windows motion review · 16 December.** Run `20261216T014502Z_C03D16DF` captured 60 consecutive frames per level. The ball seams and height ring stayed readable as the ball bounced into shade. Contact shading stayed beneath the tyres. The blue car's rear tyres are dark in shade, but their edges remain visible. Dark grass tips stand out most near the wheels on Dense. The distant turf showed a gradual transition with no obvious flicker in the reviewed frames. This covers one scripted approach. Dense started about 14 cm farther along the route than Flat and Sparse, so compare the shadow edge by position when matching frames.

**16 December 2026 · Apple M4, Mac editor, offscreen at 3840 × 2160 and 100% render scale.** Each view ran for ten seconds after two seconds of warm-up. These medians compare grass levels within this lighting pass. There is no matching pre-change benchmark for these views.

| Grass | Sun frame time | Shade frame time | Sun GPU time | Shade GPU time |
|---|---:|---:|---:|---:|
| Flat | 86.09 ms | 86.24 ms | 86.72 ms | 87.16 ms |
| Sparse | 91.75 ms | 92.00 ms | 92.90 ms | 93.49 ms |
| Dense | 92.21 ms | 91.03 ms | 93.25 ms | 91.93 ms |

### Milestone 5 · Ship the style selector and verify performance

- [x] **15 · Save graphics choices.** Built as described in [section 3](#3-graphics-settings), without UI.
  - `PaddleGraphics.h` holds the presets, the per-style choice with the Grass and Environment detail overrides, Custom, the repair of bad data and the mapping to engine scalability.
  - `FPaddlePreferences` saves the chosen style and one choice per style in the existing slot.
  - `APaddlePlayerController::SetGraphicsChoice` saves and applies a choice. `ApplyGraphics` sets the active style’s detail and scalability before the display settings are applied.
  - `PaddleLeague.Settings.GraphicsModel` and `Settings.Graphics` cover presets, overrides, invalid data, Restore defaults and frame caps. They also load a real save written by the build before this change.
  - `Tools/TestGraphicsRestarts.ps1` checks two real restarts in separate game processes.
  - Quality maps to engine level 3 in every group, as the game used before, so Classic looks the same.
  - Startup now reads the saved style. New players and older profiles without a style start in Stadium at Quality.
- [ ] **16 · Expose Video controls.** Add named rows, preset descriptions, a left-aligned preview panel and safe switching in a paused duel. Set `FPaddlePreferences::VisualStyle` when the player picks a style and call `SetGraphicsChoice` from the rows. Start the session in the saved style. Make `DefaultVisualStyle` Stadium, so first launch and saves without style data (`NoStyleChosen`) get Stadium Quality. Verify the old selection survives a failed load. Test Restore defaults, mouse, keyboard and gamepad with `Settings.Video`, the planned `Settings.StyleSwitch` and `-VideoScreens`.
  - `PaddleLeague.Settings.GraphicsRestart` now selects a second style distinct from the active one. Repeat it when changing the default. Preserve the numeric order of `EPaddleVisualStyle` so existing graphics choices stay with their styles. Check HUD legibility at native 4K with 150% Windows scaling before changing the current HUD scale cap.
- [x] **17a · Native 4K.** [Frame times and matched views](Graphics4K.md) cover nine preset combinations and Stadium Custom in the editor and packaged Development. The automated checks include a paused swap, failed asset load and two restarts.
- [ ] **17b · Follow-up.** Compare identical plays across presets, then test Lumen on Stadium Quality only. Keep it off unless the visual gain is clear and every view sustains at least 60 FPS.

### Milestone 6 · Add the menu and Windows build

These changes cover [item 11](../TODO.md#11-start-pitch-side). Keep direct gameplay entry available for automation.

- [ ] **18 · Separate menu and match state.** Add an explicit training start for tests and a development preview of the menu state. Verify no hidden clock, driving, pickups or gameplay HUD. Cover Free Play, 1v1, results, rematch, leave confirmation, cancel and Back before changing normal startup.
- [ ] **19 · Connect the pitch-side screen.** Build the [selected layout](Concepts/Stadium-menu-sport.png) with four working actions and Free Play focused. Connect pause and results navigation. Verify first-frame input, Settings preview, focus restoration, held-button handling and Quit in the editor. Make this the normal start screen once these paths work.
- [ ] **20 · Finish the presentation.** Add orbit and return, camera transitions, ambient audio and the floodlight reveal. Verify the 60 FPS default menu cap, no music and a full bot countdown. Check all three styles, including switching while parked.
- [x] **21a · Windows packaging infrastructure.** [`Tools/PackageWindows.ps1`](../Tools/PackageWindows.ps1) runs `RunUAT BuildCookRun` for Win64 Shipping (default) or Development and archives into `Build/Windows/<configuration>/`. It checks the engine version, a closed editor, Git LFS content and free space, logs to `Saved/Logs/Package-*.log`, rejects staged `DevProbe` assets and can add a desktop shortcut or zip. [`Tools/SmokeTestPackage.ps1`](../Tools/SmokeTestPackage.ps1) drives the packaged game with real keyboard input and an isolated test profile. Verified on 15 December 2026: a clean GitHub clone with LFS content packaged from a path with spaces; all 29 automation tests passed inside the packaged Development build; the Shipping build ran Free Play, a 1v1 with boost and Settings with the editor closed, kept a changed setting across a restart, loaded a save from the 14 December build and quit with exit code 0. Packaging also exposed that the game ignored desktop scaling, so Native fullscreen on Jona's 150% 4K desktop drew 2560 × 1440 into one corner. `bAllowHighDPIInGameMode=True` in `DefaultEngine.ini` fixes it. Details in the [README](../README.md#package-a-windows-build).
- [ ] **21b · Release check.** Follow the [Windows release check](#5-from-art-review-to-the-pitch-side-menu) once the menu and styles exist. Package from a clean checkout, then check a cold launch, a migrated save, all three styles loading with the editor closed, packaged Quit from the menu and real frame times at native 4K on the target PC.

### Handover checks · 15 December 2026

[Windows packaging (PR 16)](https://github.com/jonadevs/PaddleLeague/pull/16) and [graphics persistence (PR 17)](https://github.com/jonadevs/PaddleLeague/pull/17) were tested together at `a29e18a`. Both staged file lists passed the DevProbe check. The packaged Development build passed 32/32 tests, including `Style.Swap`. The graphics migration script passed all three steps across two restarts. The editor passed 32/32 on repeat after one intermittent [wall-camera check](../TODO.md#8-keep-the-pitch-visible-through-wall-dribbles).

The Shipping test used a fresh, isolated profile. Its screenshots showed Free Play, driving, a 1v1 with boost, native 3840 × 2160 at 100% render scale, Show FPS toggled on and the counter still visible after restarting. Both sessions exited cleanly by closing the window. The updated smoke script exercises menu Quit and switching courts. Rerun it for 21b.

The [overnight tools and verification](ClaudeHandover.md#integration-verification) cover strict fit measurements, GPU timing comparisons, per-style graphics tests and Release validation. The [art validation guide](ClaudeHandover.md#for-codex-validating-new-car-ball-and-venue-art) lists the commands for changes 03–08.

### Evidence for each change

- **Gameplay.** Run affected tests after every change. Use fixed-step, headless runs for Practice and Duel comparisons. Record known rendered roof-test variability separately. Check contact, scoring and pickups against 01. A paused `Style.Swap` must preserve bodies, velocities, mass, centre of mass, boost, pad timers, clock and score. Check for component leaks and force a load failure.
- **Court and camera.** Run `PaddleLeague.Camera.Enclosure`, `LocalFade` and `WallView` for venue changes. Keep the enclosure fingerprint at `359199185`. No visual component may block a car, ball, probe, marker or camera.
- **Images.** `PaddleLeague.Style.Samples` and `-StyleScreens` capture Kickoff, LowDribble, Wall, BallSky and BallShadow at 2560 × 1440. Save `Style_<Style>_<Shot>.png` per view. Reuse `-HeightScreens` and `-SupersonicScreens` as needed. Check both teams and a wheel close-up for the art review.
- **Frame times.** `PaddleLeague.Style.FrameTimes` and `-StyleFrames` run in real time, fullscreen at 3840 × 2160 and 100% render scale. Disable VSync and lift the cap for measurement only. Warm each view for 2 seconds and record 10 seconds at kickoff, a grass close-up near a tyre and the wall. Save median and p95 frame, game, render and GPU times to `Saved/StyleFrames.csv` with run identifiers. Compare against 01 and the preceding change. Performance targets 5.00 ms per frame and Quality 16.67 ms. Report actual results. Keep native resolution if a target is missed.
- **Release.** Repeat items 6–9 at 60, 120, 200 and 240 FPS. Verify the release package independently of editor results. Keep individual scenery toggles, the Electric car, detailed cabin customisation and optional upscaling outside this first delivery.

---

## 5. From art review to the pitch-side menu

See the [16 December 4K comparison](Graphics4K.md) for the nine preset combinations, Stadium Custom, goal close-ups and instructions for repeating the tests.

**One art review after phase (b).** Show both outdoor samples alongside Classic at matching camera settings, with the shared car and both team colours. Include a close view of the wheels and the five gameplay views in section 4. Ask Jona to approve or revise the silhouette, grass, mountain layers, lighting and ball visibility. Record the outcome before expanding either venue. Keep Classic as the playable default while the outdoor venues are partial.

**Item 11 follows the style work.** Use the [menu checklist](../TODO.md#11-start-pitch-side) for controls, focus and match transitions. Reuse the selected style’s parked-car spot, car materials and saved graphics preset. The preview has no active match simulation. Restore focus after Settings and verify that the menu cap and ambient audio return after a match.

The [approved menu study](Concepts/Stadium-menu-sport.png) keeps the pitch-side layout and adds a slanted two-tone title, line icons and an ice-blue focus bar. Use generous spacing and subtle transitions. Let mouse drag over the car or right-stick input orbit it. Ease back to the default view after inactivity. Keep menu navigation separate from orbit input and suspend the orbit while Settings is open. Blend into the gameplay camera on Free Play or 1v1, without consuming the kickoff countdown or passing held menu input through to the car.

**Windows release check**

1. Package with `.\Tools\PackageWindows.ps1` (change 21a) from a clean checkout with LFS content. It writes `Build\Windows\Shipping\PaddleLeague.exe` under the ignored `Build/Windows/` directory and fails if a `DevProbe` asset was staged.
2. Launch the packaged executable with the editor closed (`.\Tools\SmokeTestPackage.ps1` covers Free Play, 1v1, Settings and a setting kept across a restart; extend it for the menu). Check first launch and a migrated save, cycle all three styles, enter Free Play and a bot match, return to the menu and restart. Check for missing assets and confirm the chosen style persists.
3. Verify Quit exits the packaged process cleanly and only ends the play session in the editor. Recheck the phase (e) performance targets in the package and report actual measurements.

---

## 6. Risks

- **Draw calls and triangles.** Today there are about 850 arena components and about 149k procedural triangles in the enclosure alone.
  - Two styles briefly coexist during a swap. Swap only behind the paused menu, destroy the old style right away and let GC run.
  - Outdoor scenery should use HISM for repeated parts (seats, blades, floodlight heads) and merge static pieces per material into multi-section meshes, as the cable patches do. Set cull distances.
  - Grass instance count is the main new cost; budget it per level.
  - Procedural meshes have no LOD or Nanite. Bake large distant pieces if phase (e) shows a cost.
- **Fade material swaps per style.** The fade replaces every slot with one translucent material. Clear coat, toon and turf looks are lost mid-fade, and parts without `"Color"` render wrong. Sorting can also clash with grass, sky and fog.
  - Mitigation: register only the enclosure, goal and ceiling parts. Require `"Color"` on all style materials and give each style a translucent counterpart.
  - Later option: a dithered masked fade with no swap and no sorting. LocalFade currently expects `BLEND_Translucent` mid-fade, so that expectation becomes per style.
- **Outdoor scenery past camera travel.** WallView measures the camera up to about 4.7 m outside the boundary, and Classic's room sits at 7.5 m ([ViewMargin check](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp#L3883)). Outdoor apron and stands must start at least that far out everywhere, including behind the goal backs. Above the lid the camera sees sky, so the lid must stay readable from above. The skyline needs fog and no visible world edge, and kilometre distances need a far-plane check. The sun stays out of the long-axis sightlines.
- **Test stability.**
  - Drive wind, bend and floodlights from world time with fixed seeds.
  - Use `-PaddleStyle=Classic` for fast NullRHI runs with shared car assets present. Select a style explicitly for visual-count tests.
  - Parameterise count checks (cables > 300, 33 shapes) per style, and check for component and instance leaks after repeated swaps.
  - Running every suite in every style is slow, so do it only in phase (e).
- **Packaging.** Soft-referenced assets need explicit cooking, and the first switch may hitch on shaders or PSOs. Preload, and test a packaged build.
- **Originality drift.** The references are for studying light on paint and grass at tyre height only. Each review checks for our own silhouettes, ball pattern, pad shapes and markings. The cars stay blue and orange.

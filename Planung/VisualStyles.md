# Paddle League · Visual styles (TODO item 10)

**Implementation plan · 15 December 2026.** [Resolution and render scale](https://github.com/jonadevs/PaddleLeague/pull/10) and the [Classic framework](https://github.com/jonadevs/PaddleLeague/pull/11) are on main. Classic is the only playable style today. The PR numbers are separate from [TODO items 10 and 11](../TODO.md#10-choose-a-visual-style).

**Next up is phase (b).** Prepare the shared car and two small outdoor samples. Pause once for Jona to review them side by side with Classic before building full venues. Section 2 describes the asset workflow, section 4 the test shots and section 5 the pitch-side menu.

**Decisions from 14–15 December 2026**
- **Assets.** Generate static meshes with levels of detail (LODs) and materials offline. Instance repeated parts. Keep court collision in `APaddleArena` and draw the venue in one active `APaddleCourtStyle`. Animated elements such as trails can still use runtime geometry.
- **Team colours.** Blue (49, 127, 163) for the player and orange (230, 92, 26) for the bot in every style.
- **New car for every style.** Today's car goes. A checked-in Blender Python script (`Tools/Art/Car/`) models one original, realistic, compact and boxy car that fills the 181 × 130 × 58 cm hitbox and the existing wheel positions. It has bevelled panels, panel gaps, lights, tyres and rims, and an original silhouette. Export the body and wheels separately with LODs. Every style uses this one model and changes only paint and materials (Alpine: cel shading and ink outlines).
- **Build order:** Stadium, then Alpine Dusk, then Classic polish.
- **Lumen:** off in every style. Test it on Stadium Quality in phase (e) and keep it only if Quality still holds 60 FPS at 4K.
- **First launch and existing saves:** Stadium · Quality when the full venues and settings ship. Preserve unrelated preferences and existing bindings.
- **4K targets on Jona’s PC.** At 3840 × 2160 fullscreen and 100% render scale, Performance (Low) should hold 200 FPS and Quality (High) at least 60 FPS. Record any lower-scale measurements separately.
- **Low shadows:** car and ball keep sun shadows on Performance.
- **Restore defaults on the Video tab:** resets display, resolution, render scale, frame limits, VSync, the FPS counter and the current style's quality to Quality, and keeps the selected style.
- **Outdoor lighting:** both venues use a fixed golden hour with the sun behind a long-side stand and clear of the main driving sightlines. Only the menu reveal ramps the floodlights.
- **Item 11:** one bot level; ambient stadium sound only in the menu (crowd murmur, wind, floodlight hum from the procedural audio). Set up a Windows Shipping build and a packaging script so Quit and real performance can be tested outside the editor.

---

## 0. Current baseline after phase (a)

| Area | Where to start | Invariant |
|---|---|---|
| Court | [Arena](../Source/PaddleLeague/Private/PaddleArena.cpp) and [shared geometry](../Source/PaddleLeague/Private/PaddleCourtGeometry.cpp) | Keep all 33 collision shapes and fingerprint `264075078` in [Enclosure](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp). Boost pad positions and timers belong to the arena. |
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

### 2.1 Planned asset workflow

1. **Author the car in Blender.** Keep the generator and its run instructions in `Tools/Art/Car/`. Record the Blender version, export options, axes, units and material slot names with the script. Start from factory settings in background mode. Try FBX first and validate one import before detailing the panels.
2. **Import into Unreal.** Use a checked-in editor script at `Tools/Art/BuildStyleAssets.py` to import the meshes, build material assets, generate static venue pieces and save under `Content/PaddleLeague/Styles/`. Verify the Python Editor Script Plugin is active for the authoring run. The project currently has no explicit entry for it. Run the same import twice and check for duplicate assets, changed pivots or reordered slots.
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

| Feature | Target in chassis space | Visual check |
|---|---|---|
| Body origin | Centre of the 181 × 130 × 58 cm collision box, half extents (90.5, 65, 29) | Match bumper, roof and side contacts at gameplay distance. The chassis centre sits 57 cm above level ground at ride height. |
| Four hubs | X = ±`WheelBaseHalf` (≈56.02), Y = ±`TrackHalf` (≈53.57), Z = `WheelRadius - RideHeight` (−32) | Centre each wheel pivot on its axle. Mount wheels on the existing hubs with uniform scale and 25 cm radius. Check roundness, ground contact at Z = −57, full rotation and front steering through ±28°. |
| Exhausts | X = −89.5, Y = ±30, Z = −11.5 | Align both outlets with the existing boost plumes. |

The box measures the chassis. The tyres extend 28 cm below it. Never stretch the entire assembly into the box. Check every LOD, both team colours, the parked preview and live dribbling. Disable mesh collision and overlaps. Leave the hitbox, handling, wheel probes and mass properties unchanged.

Give the Stadium ball its own panels and seam pattern. Keep its [137 cm radius](../Source/PaddleLeague/Private/PaddleBall.h) and check the existing marker against grass and deep shadow.

---

## 3. Graphics settings

### 3.1 Saved model

The new `UPROPERTY`s are appended to `FPaddlePreferences` in the same save slot. Tagged serialisation loads old saves with these defaults:

```cpp
UPROPERTY() int32 VisualStyle = 0;                    // Stadium
UPROPERTY() TArray<FPaddleGraphicsChoice> Graphics;   // one per style: Preset + FPaddleGraphicsDetail, default Quality
```

Initialise only missing graphics fields on migration. `Clamp()` repairs invalid ranges and missing entries. Restart twice with a pre-update save to verify that a later choice sticks. Preserve all unrelated settings, including bindings, camera, display mode, resolution, render scale, both caps, VSync and the FPS counter.

**Video → Restore defaults** keeps the selected style and every other style’s saved quality. Set the current style to Quality and restore fullscreen, native resolution, 100% render scale, 200 FPS in play, 60 FPS in menus and background, VSync off and FPS display off.

### 3.2 Presets

| | Shadows | Reflections | Grass & scenery | Effects |
|---|---|---|---|---|
| **Performance** | Low | Low | Low | Low |
| **Balanced** | Medium | Medium | Medium | High |
| **Quality** | High | High | High | High |

Balanced keeps nearby detail and cuts distant scenery, shadow range and reflection cost first. Changing one value shows **Custom** and keeps the other three. Choosing a preset restores all four. Each style remembers its own choice.

### 3.3 What a level does

| Group | Low | Medium | High | Engine side |
|---|---|---|---|---|
| **Shadows** | Sun shadow for the cars and ball only, short range; no local light shadows | Medium cascade range; 2–8 shadowing local lights (Classic today: 8) | Full range, contact shadows on the cars and ball | `sg.ShadowQuality` 1/2/3 (never 0), light `CastShadows`, `DynamicShadowDistanceMovableLight` |
| **Reflections** | One reflection capture, no SSR, clear coat off | SSR plus captures | SSR at quality 3, clear coat and flake, subtle Classic floor reflection | `sg.ReflectionQuality`, `r.ReflectionMethod 0/2` |
| **Grass & scenery** | Textured turf with sparse blades near the car, near scenery layer, stand silhouettes | Sparse blades about 6 m around the cars and ball, distant layers trimmed | Dense blades about 12 m with tyre bend, all parallax layers, windows and crowd | `sg.FoliageQuality`, `sg.ViewDistanceQuality`, style HISM counts |
| **Effects** | Ember and spark pools halved, no dust, low bloom | Default | Full, illustrated light and dust (Alpine), floodlight bloom | `sg.EffectsQuality`, `sg.PostProcessQuality`, pool sizes |

**Readability floor at every level:** ball marker, cable boundaries and bank lines, pad states, trails, chevrons and boost plumes. These sit outside the groups.

`sg.AntiAliasingQuality`, `sg.TextureQuality` and `sg.ShadingQuality` follow the preset (1/2/3) and are not offered under Customize. Resolution scale is not touched. The distances are starting points to be measured in phase (e).

### 3.4 Applying

- `PaddleGraphics::Resolve(Preset, Detail)` is a pure function returning `Scalability::FQualityLevels` plus a short cvar list. It is unit-tested like `FPaddlePreferences::FrameLimit`.
- `ApplyVideo` writes these levels into `UGameUserSettings` **before** `ApplySettings`/`ApplyNonResolutionSettings`. Otherwise `ApplyDisplayMode` re-applies stale scalability. The frame rate limit is set from `Preferences` in the same function, and `RefreshFrameLimit` runs last, so quality can't move the FPS cap. A test checks `GEngine->GetMaxFPS()` and `GetFrameRateLimit()` across all presets.
- A new `CanApplyGraphics()` behaves like `CanApplyVideo` but is allowed under `-UseFixedTimeStep`, because it doesn't touch frame timing. This lets screenshot and frame runs set presets. In the editor (PIE) only the style detail applies, so the editor viewport is left alone.
- `Style->ApplyDetail()` toggles visibility, instance counts and light shadow flags. Only a change in grass radius rebuilds anything.
- **On startup**, if the saved style fails to load, the session runs Classic, the saved choice is kept and a one-line notice appears.
- **Preview.** The Video tab panel sits on the left, and the paused scene and parked car stay visible on the right. This is the same layout as item 11.

### 3.5 Lumen

**Facts.** Lumen is off today. Procedural geometry is invisible to software Lumen. The default 200 FPS cap is a 5 ms frame.

Start Stadium Quality with sky light, sun, captures, SSR and contact shadows. In phase (e), compare the same three views at native 4K with Lumen off and on. Record screenshots and frame times against [Epic's guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine). Keep Lumen only for Stadium Quality if it visibly improves the scene and still sustains at least 60 FPS across all views. Recheck that other styles and presets stay off.

---

## 4. Phased plan

| Phase | Scope and files | Tests | Review evidence | Size | Model |
|---|---|---|---|---|---|
| **(a) Framework merged in PR #11** | New: `PaddleStyle.h`, `PaddleCourtGeometry.*`, `PaddleCourtStyle.*`, `PaddleStyleClassic.cpp`, `PaddleSkins.*`. Changed: `PaddleArena.*` (collision and pads only, banks hidden), `PaddleCar.*`, `PaddleBall.*` (`ApplySkin`), `PaddleGameMode.*` (spawn, `SetVisualStyle`, `-PaddleStyle=`), `PaddlePlayerController.cpp` (fade source) | All existing suites stay green. Enclosure, LocalFade and WallView gather primitives from arena plus style and use `ViewMargin`; the fingerprint stays **33 shapes / 264075078**. New `PaddleLeague.Style.Swap`: in a paused duel with the car airborne and pads used, swap Classic→Classic three times. Positions, velocities, boost, pad timers, clock and score must be bit-equal. Mass and centre of mass are unchanged, style parts collide 0 and respond 0, the component count returns to baseline (no leak), and a forced load failure keeps the old style. | Before/after `-ControlScreens -WallViewScreens -HeightScreens` must look identical | About 1.5k lines moved, 500 new; 1 PR | **Opus 5.5 · High**: ownership, fade and pause invariants |
| **(b) Art samples** | `PaddleStyleStadium.cpp` and `PaddleStyleAlpine.cpp` at sample scope: one corner, one goal end, a 20 m turf or grass strip, sky and lighting, distant skyline. Shared Blender car with style materials and ball skins. `FMesh` UVs and colours plus `AddInstanced`. `Tools/Art/BuildStyleAssets.py` and the first assets. | New `PaddleLeague.Style.Samples` with **`-StyleScreens`**. It swaps through all three styles in one run and captures identical poses: **Kickoff** (player kickoff spawn, chase cam), **LowDribble** (ball at carry height on the roof by the sample corner, ball cam toward the goal), **Wall** (side wall by the corner in ball cam, the WallView pose), **BallSky** (high ball against bright sky) and **BallShadow** (ball in the deepest shadow). Output is `Style_<Style>_<Shot>.png` at 2560×1440. With `-PaddleStyle=X`, the existing `-HeightScreens` and `-SupersonicScreens` show the marker and trails on grass. | Gallery `Planung/Styles/Galerie.html` (like Phase 3): direction per style, car/ball silhouettes and apparent contact at bumper, roof, sides and wheels, sun out of the sightlines, originality check | About 2k lines plus about 10 assets; 2 PRs (Stadium, Alpine) | **Sonnet 5.5 · Medium**; Opus High for a grass-bend or ink-outline rendering problem |
| **(c) Build full venues after approval** | Stadium first (launch default, needed for item 11), then Alpine, then Classic Quality polish. Full bowl, apron and stands beyond camera travel, including behind the goals. Outdoor enclosure with ridgeline supports and bank line. Floodlight ramp during the menu reveal only, steady in play. Distinct big and small pads with a clear empty state. A parked-car spot for item 11. `ApplyDetail` levels. | Enclosure, LocalFade and WallView per style. New `Style.Venue`: `ViewMargin > 0` for every WallView eye, visible bounds cover camera travel, and pads look different when available and when empty, in every style. The Practice and Duel suites under `-PaddleStyle=Stadium` give the same results as Classic. | Rendered gameplay views per step | Largest; 3–4 PRs (venue and enclosure, grass and light, pads and effects, Alpine) | **Sonnet 5.5 · Medium**; Opus High for a performance or rendering problem |
| **(d) Settings UI** | `PaddlePlayerController.*` (fields, rows, `ApplyGraphics`), `SPaddleControlsMenu.*` (Visual style, Graphics quality, Customize ▸ four rows, a description of the highlighted preset, named row ids instead of `Index == 6`, left-anchored panel), `PaddleGraphics.*` | Extend `Settings.Video`: Stadium/Quality defaults, per-style memory, Custom, a preset restoring its set, FPS caps, VSync, display mode and idle limit unchanged, an old save without the fields, Restore-defaults scope. New `Settings.StyleSwitch`: menu-driven swap in a paused duel with keyboard and gamepad, plus failure feedback. `-VideoScreens` | Menu screenshots and a short hands-on | About 800 lines; 1 PR | **Sonnet 5.5 · Medium** |
| **(e) Verification** | 3 styles × 3 presets, plus a custom mix (e.g. Stadium: Shadows High, Reflections Low, Grass High, Effects Low). For each, a swap in a paused duel and a restart. Duel and Practice suites per style at fixed timestep, comparing contact, score and pickup logs. New `PaddleLeague.Style.FrameTimes` with **`-StyleFrames`** at `-ResX=3840 -ResY=2160` (4K, Render scale 100%), in real time (no `-UseFixedTimeStep`), with the cap lifted only for the measurement. Each view gets a 2 s warm-up and 10 s of capture: **kickoff**, **grass close-up** (eye about 1 m above the turf at a tyre) and **wall**. Median and p95 frame, game, render and GPU times go to `Saved/StyleFrames.csv`. Includes the Lumen A/B. Then the item 6–9 checks at 60, 120, 200 and 240 FPS. | As listed | Results table, no FPS promise per preset | Runs plus a small test | **Sonnet 5.5 · Medium**; Opus High to diagnose a regression or make the Lumen call |

---

## 5. From art review to the pitch-side menu

**One art review after phase (b).** Show both outdoor samples alongside Classic at matching camera settings, with the shared car and both team colours. Include a close view of the wheels and the five gameplay views in section 4. Ask Jona to approve or revise the silhouette, grass, mountain layers, lighting and ball visibility. Record the outcome before expanding either venue. Keep Classic as the playable default while the outdoor venues are partial.

**Item 11 follows the style work.** Use the [menu checklist](../TODO.md#11-start-pitch-side) for controls, focus and match transitions. Reuse the selected style’s parked-car spot, car materials and saved graphics preset. The preview has no active match simulation. Restore focus after Settings and verify that the menu cap and ambient audio return after a match.

**Windows release check**

1. [DefaultGame.ini](../Config/DefaultGame.ini) already selects Shipping, prerequisites, Pak and IoStore. Add a repeatable Win64 packaging script using RunUAT. Build, cook, stage and archive from a clean checkout with LFS content. Document the command and output path. Keep packaged files under the ignored `Build/Windows/` directory.
2. Launch the packaged executable with the editor closed. Check first launch and a migrated save, cycle all three styles, enter Free Play and a bot match, return to the menu and restart. Check for missing assets and confirm the chosen style persists.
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

# Paddle League · Visual styles (TODO item 10)

**Design plan for review · 14 December 2026 · branch `art/style-plan`.** No code has changed. This plan covers how **Stadium**, **Classic** and **Alpine Dusk** swap around one shared collision court. It also covers the asset path, the graphics settings, the build order and the decisions that need Jona. Section 11 (the pitch-side menu) reuses the selected style actor and its parked-car spot.

**In short.** All collision stays on `APaddleArena`. Each style becomes one visual-only actor (`APaddleCourtStyle` subclasses). It owns the court art, enclosure, scenery, lighting, sky, post-process, pad visuals, car and ball skins and its own sight fade. Geometry stays in code. The richer looks need a small set of materials. A checked-in editor script generates them, and the generated assets are committed. Classic stays on engine materials only, so the test runs never depend on Content.

**Decided by Jona (14 December 2026).**
- **Asset path: revised hybrid.** Geometry is still written in code, but the editor script saves it as real **static mesh assets** with LODs, and repeated parts are instanced. Runtime procedural meshes remain only where geometry must change while playing, such as the ball marker and trails. Materials are script-generated assets. Artist-made models for the car, ball and stadium shell can replace generated ones later without touching gameplay, because collision is separate.
- **Car paint:** keep the player car blue and the bot orange.
- **Performance targets:** on Jona's PC at 4K (3840×2160, fullscreen), **Low holds 200 FPS** and **High holds at least 60 FPS**. Today's Classic court runs at about 160 FPS at 4K. The phase (e) frame-time test measures against these targets at 4K instead of 1440p.
- **Resolution settings first:** add Resolution and Render scale to Settings → Video before phase (a).
- **Timing:** start phase (a) now, while Jona playtests items 6–9.

**Decided by Jona (15 December 2026).**
- **New car for every style.** Today's car goes. A checked-in Blender Python script (`Tools/Art/Car/`) models one original, realistic, compact and boxy car that fills the 181 × 130 × 58 cm hitbox and the existing wheel positions. It has bevelled panels, panel gaps, lights, tyres and rims, and exports with LODs as a static mesh. Every style uses this one model and changes only paint and materials (Alpine: cel shading and ink outlines). Jona likes the Fennec's compact, boxy proportions, but the car must not copy that car or any other game's car: no traced shape, no downloaded rips, our own silhouette and details. Blender has to be installed for this (free, not installed yet).
- **Build order:** Stadium, then Alpine Dusk, then Classic polish.
- **Lumen:** off in every style. Test it on Stadium Quality in phase (e) and keep it only if Quality still holds 60 FPS at 4K.
- **First launch and existing saves:** Stadium · Quality.
- **Preset names and targets:** the Low target (200 FPS at 4K) applies to **Performance**, and the High target (at least 60 FPS at 4K) to **Quality**, both at Render scale 100% unless Jona picks a lower scale after measuring.
- **Low shadows:** car and ball keep sun shadows on Performance.
- **Restore defaults on the Video tab:** resets display, resolution, render scale, frame limits, VSync and the current style's quality to Quality, and keeps the selected style.
- **Outdoor lighting:** one fixed golden hour.
- **Item 11:** one bot level; ambient stadium sound only in the menu (crowd murmur, wind, floodlight hum from the procedural audio); set up a Windows Shipping build and a packaging script so Quit and real performance can be tested outside the editor.

---

## 0. Starting point

| Area | Today | What it means for styles |
|---|---|---|
| Court | [`APaddleArena`](../Source/PaddleLeague/Private/PaddleArena.cpp) builds collision and art in one actor: 33 collision shapes (fingerprint `264075078` in [Enclosure](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp#L4379-L4380)). The walls, roof, goal slabs and floor are invisible boxes. The turf, cables, recess and trim are separate `NoCollision` meshes. | The split is mostly done. Two exceptions draw *and* collide: the **banks** ([L398](../Source/PaddleLeague/Private/PaddleArena.cpp#L398)) and the **goal curves** ([L856](../Source/PaddleLeague/Private/PaddleArena.cpp#L856)), which are single `BlockAll` procedural meshes. |
| Lighting | The arena constructor creates the sky atmosphere, sun and sky light ([L127–156](../Source/PaddleLeague/Private/PaddleArena.cpp#L127-L156)). `BuildRoof` adds 2 bounce and 28 strip rect lights, 8 of them casting shadows ([L717–759](../Source/PaddleLeague/Private/PaddleArena.cpp#L717-L759)). | These move into Classic. |
| Renderer | The project sets no GI, reflection or shadow method, so UE 5.9 defaults apply: `r.DynamicGlobalIlluminationMethod 0` (no Lumen), `r.ReflectionMethod 2` (SSR), `r.Shadow.Virtual.Enable 0`. | Lumen is an opt-in decision (§3.5). Procedural meshes have no distance fields, so software Lumen would not see the current court. |
| Materials | There are three engine materials: `BasicShapeMaterial` and `EmissiveMeshMaterial`, both driven by a `"Color"` parameter, plus `M_SimpleTranslucent` for the fade ([PaddleVisuals.h L69–96](../Source/PaddleLeague/Private/PaddleVisuals.h#L69-L96)). `FMesh` writes no UVs or vertex colours. | Engine materials cover flat colour only. Clear coat, grass, cel bands and ink need assets (§2). |
| Fade | [`FPaddleSightFade`](../Source/PaddleLeague/Private/PaddleSightFade.h) is owned by the arena. Mid-fade, it swaps every material slot to the translucent material and carries `"Color"` over. | The contract stays, but ownership moves to the style (§1.5). |
| Car / ball | [`APaddleCar::BuildBodywork`](../Source/PaddleLeague/Private/PaddleCar.cpp#L1523-L1666) builds the shell, panels, plumes and wheel parts on `WheelHubs` at `BeginPlay`, with effect colours hard-coded. [`APaddleBall::BeginPlay`](../Source/PaddleLeague/Private/PaddleBall.cpp#L53-L110) builds the ball and the height marker. | Both get an `ApplySkin` that can run again at any time. |
| Settings | `FPaddlePreferences` lives in the `UPaddleControllerSave` slot ([PaddlePlayerController.h L32–67](../Source/PaddleLeague/Private/PaddlePlayerController.h#L32-L67)). The Video tab rows are addressed by literal indices ([SPaddleControlsMenu.cpp L147–151, L278–290](../Source/PaddleLeague/Private/SPaddleControlsMenu.cpp#L147-L151)). [`ApplyVideo`](../Source/PaddleLeague/Private/PaddlePlayerController.cpp#L228-L246) goes through `UGameUserSettings` and is skipped in the editor and under `-UseFixedTimeStep`. | New rows need named ids. Scalability has to be written into `UGameUserSettings` before `ApplySettings`, or that call overwrites it. |

---

## 1. Architecture

### 1.1 Who owns what

| Actor | Owns | Collision |
|---|---|---|
| `APaddleArena` (existing) | All collision, unchanged: walls, roof, goal slabs, floor slab, banks and goal curves. Banks and goal curves keep their procedural collision mesh, now with `SetVisibility(false)`, so bounds and fingerprint stay identical. It also keeps the boost pad positions, timers and `StepBoostPads`, plus the court constants. It becomes the source for `FPaddleCourtQuery::Gather` only ([GameMode L94](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L94)). | Yes, only here |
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
| Car / ball skin | Current loft and ball | New original realistic car and ball | Cel bands and ink hull |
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
    virtual TArray<FSoftObjectPath> RequiredAssets() const { return {}; }      // Classic: none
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

**Never touched:** arena components, `Court` (gathered once from the arena, filtered to collision-enabled `WorldStatic`), `PaddlePhysics` bodies, velocities, boost, pad `ReadyAt`, phase, clock, score or camera preferences. Registering components needs no tick, so the swap works while the Settings menu has the world paused ([SetPause L497](../Source/PaddleLeague/Private/PaddlePlayerController.cpp#L497)). Style ticks (floodlight ramp, wind) stay off while paused, so the preview is a still frame. Skin parts are `NoCollision` children of the simulating chassis, so nothing welds and mass, centre of mass and inertia stay the same. A test checks this.

The pad indicator pointer (`FBoostPad::Indicator`) leaves the arena. The arena exposes `IsPadAvailable(Index)`, and the style mirrors it in its tick, which replaces [`APaddleArena::Tick`](../Source/PaddleLeague/Private/PaddleArena.cpp#L176-L183).

### 1.4 Traces and the camera are unaffected

- Every style primitive goes through one finisher, either `PaddleVisuals::AddMesh/AddDecoration` or a new `AddInstanced`. It sets `NoCollision`, ignores all channels and gets no overlaps or navigation. The existing Enclosure check (*"Visual-only parts ignore camera, visibility and probe channels"*) then runs over the style actor too.
- The ball marker traces object type `WorldStatic` ([PaddleBall.cpp L154, L212](../Source/PaddleLeague/Private/PaddleBall.cpp#L154)). The physics step's probes use `FPaddleCourtQuery`, which only knows the arena. The chase camera sweeps `ECC_Camera` ([PaddleCar.cpp L877](../Source/PaddleLeague/Private/PaddleCar.cpp#L877)). None of these can meet a style part.

### 1.5 Sight fade

- Each style owns an `FPaddleSightFade`. The controller's `UpdateCameraManager` and `UpdateHiddenComponents` ([L273–291](../Source/PaddleLeague/Private/PaddlePlayerController.cpp#L273-L291)) call `Game->GetSightFade()`, which returns the active style's fade. Fade parts then live and die with their style, and no dangling parts survive a swap.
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
| Court, enclosure, stands, ridges, car loft | ✓ `FMesh`. Extend it with UVs and vertex colours, which `CreateMeshSection_LinearColor` already accepts. | — |
| Lights, `SkyAtmosphere`, volumetric clouds, height fog, post-process settings, reflection captures, HISM instancing | ✓ components configured in C++ | — |
| Clear coat paint, turf stripes, grass that bends, cel bands, ink outlines, painted sky gradient, dithered fade | — | ✓ `UMaterial`. Material graphs can't be built in a packaged game, only in the editor. |
| LOD, Nanite, distance fields (Lumen) | ✗ for procedural meshes | Static meshes |

**Options.**
- **A. Fully procedural, engine materials.** This needs no assets and keeps everything in diffs. It can't deliver Stadium Quality (clear coat, bending grass) or Alpine's cel and ink look. It is enough for Classic.
- **B. Hand-authored editor assets.** This gives the best ceiling, but the assets are binary, unreviewable, depend on Jona's time and risk drifting toward the reference look.
- **C. Hybrid (recommended).** Geometry stays in code. About ten material assets are **generated by a checked-in editor Python script**, `Tools/Art/BuildStyleAssets.py`, saved to `Content/PaddleLeague/Styles/` and committed through Git LFS. The script runs headless (`UnrealEditor-Cmd … -run=pythonscript`). For iteration, the same steps can go through the engine's Unreal MCP plugin while the editor is open. The script is the source of truth. MCP is experimental, needs the open editor and can't run in tests, so it is never the only path.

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
- Classic uses only engine materials, so NullRHI suites run without Content.
- Styles list `RequiredAssets()`.
- Add `+DirectoriesToAlwaysCook=(Path="/Game/PaddleLeague/Styles")` to `DefaultGame.ini`.
- Preload all style materials at startup to avoid a first-switch shader hitch.

**Stadium car and ball.** The first version is code-built and original: a richer loft with more sections and smoothed normals, separate bonnet, door and arch panels, tyres with ISM tread blocks, an own rim design and an own ball panel and seam layout. It fits the 181 × 130 × 58 cm hitbox, the wheel positions and the 137 cm ball radius. If the review wants more, Geometry Script in the editor can bake the same code shape to a static mesh with LODs and a distance field.

---

## 3. Graphics settings

### 3.1 Saved model

The new `UPROPERTY`s are appended to `FPaddlePreferences` in the same save slot. Tagged serialisation loads old saves with these defaults:

```cpp
UPROPERTY() int32 VisualStyle = 0;                    // Stadium
UPROPERTY() TArray<FPaddleGraphicsChoice> Graphics;   // one per style: Preset + FPaddleGraphicsDetail, default Quality
```

`Clamp()` repairs the range and the array size. Display mode, both frame limits, VSync and Show FPS are untouched, and so are the bindings.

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
| **Grass & scenery** | Turf material only, near scenery layer, stand silhouettes | Sparse blades about 6 m around the cars and ball, distant layers trimmed | Dense blades about 12 m with tyre bend, all parallax layers, windows and crowd | `sg.FoliageQuality`, `sg.ViewDistanceQuality`, style HISM counts |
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

**Approach.** Build Stadium Quality without Lumen: sky light, sun, captures, SSR and contact shadows. In phase (e), A/B the three 4K views with Lumen GI and reflections, software first and hardware ray tracing if available. Compare `ProfileGPU` and `stat gpu` against the budgets in [Epic's guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine), alongside the screenshots. Adopt Lumen for Quality only if the gain is visible and the cost fits a budget Jona sets. It is never used in Performance or Balanced. Adopting it means setting `r.DynamicGlobalIlluminationMethod=1` project-wide, gated per preset through `sg.GlobalIlluminationQuality`, and baking the big scenery pieces to static meshes.

---

## 4. Phased plan

| Phase | Scope and files | Tests | Jona reviews | Size | Model |
|---|---|---|---|---|---|
| **(a) Framework, Classic unchanged** | New: `PaddleStyle.h`, `PaddleCourtGeometry.*`, `PaddleCourtStyle.*`, `PaddleStyleClassic.cpp`, `PaddleSkins.*`. Changed: `PaddleArena.*` (collision and pads only, banks hidden), `PaddleCar.*`, `PaddleBall.*` (`ApplySkin`), `PaddleGameMode.*` (spawn, `SetVisualStyle`, `-PaddleStyle=`), `PaddlePlayerController.cpp` (fade source) | All existing suites stay green. Enclosure, LocalFade and WallView gather primitives from arena plus style and use `ViewMargin`; the fingerprint stays **33 shapes / 264075078**. New `PaddleLeague.Style.Swap`: in a paused duel with the car airborne and pads used, swap Classic→Classic three times. Positions, velocities, boost, pad timers, clock and score must be bit-equal. Mass and centre of mass are unchanged, style parts collide 0 and respond 0, the component count returns to baseline (no leak), and a forced load failure keeps the old style. | Before/after `-ControlScreens -WallViewScreens -HeightScreens` must look identical | About 1.5k lines moved, 500 new; 1 PR | **Opus 5.5 · High**: ownership, fade and pause invariants |
| **(b) Art samples** | `PaddleStyleStadium.cpp` and `PaddleStyleAlpine.cpp` at sample scope: one corner, one goal end, a 20 m turf or grass strip, sky and lighting, distant skyline. Stadium and Alpine car and ball skins. `FMesh` UVs and colours plus `AddInstanced`. `Tools/Art/BuildStyleAssets.py` and the first assets. | New `PaddleLeague.Style.Samples` with **`-StyleScreens`**. It swaps through all three styles in one run and captures identical poses: **Kickoff** (player kickoff spawn, chase cam), **LowDribble** (ball at carry height on the roof by the sample corner, ball cam toward the goal), **Wall** (side wall by the corner in ball cam, the WallView pose), **BallSky** (high ball against bright sky) and **BallShadow** (ball in the deepest shadow). Output is `Style_<Style>_<Shot>.png` at 2560×1440. With `-PaddleStyle=X`, the existing `-HeightScreens` and `-SupersonicScreens` show the marker and trails on grass. | Gallery `Planung/Styles/Galerie.html` (like Phase 3): direction per style, car/ball silhouettes and apparent contact at bumper, roof, sides and wheels, sun out of the sightlines, originality check | About 2k lines plus about 10 assets; 2 PRs (Stadium, Alpine) | **Sonnet 5.5 · Medium**; Opus High for a grass-bend or ink-outline rendering problem |
| **(c) Build out the selected style** | Stadium first (launch default, needed for item 11), then Alpine, then Classic Quality polish. Full bowl, apron and stands beyond camera travel, including behind the goals. Outdoor enclosure with ridgeline supports and bank line. Floodlight ramp during the menu reveal only, steady in play. Distinct big and small pads with a clear empty state. A parked-car spot for item 11. `ApplyDetail` levels. | Enclosure, LocalFade and WallView per style. New `Style.Venue`: `ViewMargin > 0` for every WallView eye, visible bounds cover camera travel, and pads look different when available and when empty, in every style. The Practice and Duel suites under `-PaddleStyle=Stadium` give the same results as Classic. | Rendered gameplay views per step | Largest; 3–4 PRs (venue and enclosure, grass and light, pads and effects, Alpine) | **Sonnet 5.5 · Medium**; Opus High for a performance or rendering problem |
| **(d) Settings UI** | `PaddlePlayerController.*` (fields, rows, `ApplyGraphics`), `SPaddleControlsMenu.*` (Visual style, Graphics quality, Customize ▸ four rows, a description of the highlighted preset, named row ids instead of `Index == 6`, left-anchored panel), `PaddleGraphics.*` | Extend `Settings.Video`: Stadium/Quality defaults, per-style memory, Custom, a preset restoring its set, FPS caps, VSync, display mode and idle limit unchanged, an old save without the fields, Restore-defaults scope. New `Settings.StyleSwitch`: menu-driven swap in a paused duel with keyboard and gamepad, plus failure feedback. `-VideoScreens` | Menu screenshots and a short hands-on | About 800 lines; 1 PR | **Sonnet 5.5 · Medium** |
| **(e) Verification** | 3 styles × 3 presets, plus a custom mix (e.g. Stadium: Shadows High, Reflections Low, Grass High, Effects Low). For each, a swap in a paused duel and a restart. Duel and Practice suites per style at fixed timestep, comparing contact, score and pickup logs. New `PaddleLeague.Style.FrameTimes` with **`-StyleFrames`** at `-ResX=3840 -ResY=2160` (4K, Render scale 100%), in real time (no `-UseFixedTimeStep`), with the cap lifted only for the measurement. Each view gets a 2 s warm-up and 10 s of capture: **kickoff**, **grass close-up** (eye about 1 m above the turf at a tyre) and **wall**. Median and p95 frame, game, render and GPU times go to `Saved/StyleFrames.csv`. Includes the Lumen A/B. Then the item 6–9 checks at 60, 120, 200 and 240 FPS. | As listed | Results table, no FPS promise per preset | Runs plus a small test | **Sonnet 5.5 · Medium**; Opus High to diagnose a regression or make the Lumen call |

---

## 5. Open decisions for Jona

1. **Asset path.** *Decided:* revised hybrid. Code geometry is saved as static mesh assets with LODs and instancing, plus a script-generated material library in Git LFS. See the decisions at the top.
2. **Stadium car.** *Decided:* one original car, modelled by a checked-in Blender script and used in every style. See the decisions at the top.
3. **Build order after the samples.** *Decided:* Stadium, then Alpine, then Classic Quality polish.
4. **Existing saves after the update.** *Decided:* treat them like a first launch: Stadium · Quality. Classic is one row away.
5. **Lumen.** *Decided:* off. Decide on Stadium Quality only, from the phase (e) A/B; keep it only if Quality still holds 60 FPS at 4K.
6. **Car paint.** *Decided:* keep the player car blue (49, 127, 163) and the bot orange (230, 92, 26) in every style.
7. **Low shadows.** *Decided:* keep car and ball sun shadows at Low (`sg.ShadowQuality 1`, never 0), because they help read depth.
8. **Restore defaults on the Video tab.** *Decided:* reset display, resolution, render scale, frame and VSync settings and the current style's quality to Quality, while keeping the selected style.
9. **Test default style.** *Adopted:* make gameplay suites style-agnostic, with the README's fast NullRHI command passing `-PaddleStyle=Classic`. Visual-count tests choose their style explicitly.
10. **Outdoor time of day.** *Decided:* a fixed golden hour with the sun low behind one long-side stand, off the long axis, and floodlights ramping only during the menu reveal.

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
- **Outdoor scenery past camera travel.** WallView measures the camera up to about 4.7 m outside the boundary, and Classic's room sits at 7.5 m ([RecessMargin use](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp#L3743)). Outdoor apron and stands must start at least that far out everywhere, including behind the goal backs. Above the lid the camera sees sky, so the lid must stay readable from above. The skyline needs fog and no visible world edge, and kilometre distances need a far-plane check. The sun stays out of the long-axis sightlines.
- **Test stability.**
  - Drive wind, bend and floodlights from world time with fixed seeds.
  - Keep Classic engine-only so NullRHI suites never wait on assets.
  - Parameterise count checks (cables > 300, 33 shapes) per style, and check for component and instance leaks after repeated swaps.
  - Running every suite in every style is slow, so do it only in phase (e).
- **Packaging.** Soft-referenced assets need explicit cooking, and the first switch may hitch on shaders or PSOs. Preload, and test a packaged build.
- **Originality drift.** The references are for studying light on paint and grass at tyre height only. Each review checks for our own silhouettes, ball pattern, pad shapes, markings and pad shapes; the cars stay blue and orange.

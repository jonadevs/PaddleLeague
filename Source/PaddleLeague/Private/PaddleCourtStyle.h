#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleCourtGeometry.h"
#include "PaddleSightFade.h"
#include "PaddleStyle.h"
#include "PaddleVisuals.h"
#include "UObject/SoftObjectPath.h"
#include "Commandlets/Commandlet.h"
#include "PaddleCourtStyle.generated.h"

namespace PaddleBaseline { class FCapture; }
struct FPaddleSkinAssets;
struct FPaddleCarLayout;
class APaddleArena;
class APaddleBall;
class APaddleCar;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

// One visual style of the court (PaddleStyle.h). Abstract; the game mode keeps one live instance at the origin.
//
// A style owns everything visible on and around the court: the pitch and its markings, the visible copies of the
// banks and goal curves, the goals, the cable enclosure, the surroundings, lights, sky and post-process, and the
// pad visuals. It owns its own sight fade (the controller always uses the active style's), and it skins the cars
// and the ball. It owns no collision.
//
// Rules for every part a style adds:
//  - Visual only. Every primitive goes through a finisher that sets NoCollision and ignores every channel:
//    PaddleVisuals::AddMesh (EMeshRole::Visual or Shaded), PaddleVisuals::AddDecoration or AddBox here. Physics
//    probes (FPaddleCourtQuery), the ball marker (WorldStatic traces) and the chase camera (ECC_Camera sweeps)
//    only ever meet APaddleArena's collision. PaddleLeague.Camera.Enclosure and Style.Swap check this.
//  - Fading parts register with GetSightFade() per mesh component: procedural, static or instanced meshes alike.
//    Every material slot of a registered part needs a vector parameter "Color" (the fade carries it to the
//    style's translucent counterpart, see SetFadeMaterial). A style may use asset materials and static or
//    instanced meshes later, as long as that contract holds.
//  - Never touch the player's display settings: resolution, render scale (sg.ResolutionQuality), frame limits,
//    VSync. Graphics detail (FPaddleGraphicsDetail) covers only the style's own art.
//
// Swapping (APaddleGameMode::SetVisualStyle): spawn the next style, Build it hidden, and only if that succeeds
// restore the old fade, Activate the next one, skin the cars and the ball, and destroy the old style. Nothing on
// the arena, the physics bodies, the pads' timers or the match changes, so a swap works in a paused match.
UCLASS(Abstract, NotPlaceable)
class APaddleCourtStyle : public AActor
{
    GENERATED_BODY()

public:
    APaddleCourtStyle();

    // Shared by offline, listen host and guest. Only presentation changes.
    static bool Swap(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail,
        APaddleArena* Arena, TObjectPtr<APaddleCourtStyle>& Active, APaddleCar* Blue, APaddleCar* Orange, APaddleBall* Ball);

    // The concrete class for a style, or null where that style isn't built yet.
    static TSubclassOf<APaddleCourtStyle> ClassFor(EPaddleVisualStyle Style);
    virtual EPaddleVisualStyle GetStyle() const PURE_VIRTUAL(APaddleCourtStyle::GetStyle, return EPaddleVisualStyle::Classic;);

    // Loads the style's assets and builds everything, hidden. False if an asset is missing; then destroy this actor.
    bool Build(APaddleArena& Court, const FPaddleGraphicsDetail& Detail);
    // Shows the style. The controller's fade source is the game mode's active style.
    void Activate();
    // The style can adjust scenery without rebuilding the venue.
    virtual void ApplyDetail(const FPaddleGraphicsDetail& Detail) { GraphicsDetail = Detail; }
    const FPaddleGraphicsDetail& GetDetail() const { return GraphicsDetail; }

    // Builds the car's and the ball's skins. Can run again at any time; the old skin is replaced.
    virtual void SkinCar(APaddleCar& Car, bool bOrange) const PURE_VIRTUAL(APaddleCourtStyle::SkinCar, );
    virtual void SkinBall(APaddleBall& Ball) const PURE_VIRTUAL(APaddleCourtStyle::SkinBall, );

    // How far a camera at Eye is from the nearest solid scenery the style draws around the court (cm, negative
    // beyond it). The camera must never reach the edge of the world a style builds.
    virtual double ViewMargin(const FVector& Eye) const PURE_VIRTUAL(APaddleCourtStyle::ViewMargin, return 0.0;);

    // Walls, goals and ceiling fade locally where they block the camera. See PaddleSightFade.h.
    FPaddleSightFade& GetSightFade() { return SightFade; }
    const FPaddleSightFade& GetSightFade() const { return SightFade; }

    // Shows each boost pad as the arena has it. Runs every tick, and at once after the pads are reset or rebuilt.
    void SyncPads();

#if WITH_DEV_AUTOMATION_TESTS
    // Makes the next Build fail as if this asset were missing (PaddleLeague.Style.Swap).
    static FSoftObjectPath ForcedMissingAsset;
#endif

protected:
    void Tick(float DeltaSeconds) override;

    // Assets loaded synchronously before Build. Classic can fall back to engine materials.
    virtual TArray<FSoftObjectPath> RequiredAssets() const { return {}; }
    // Load loose scenery files before the active arena is replaced.
    virtual bool LoadScenery() { return true; }

    // The build, in this order. The shared builders draw the court from the palette.
    virtual void BuildLighting() PURE_VIRTUAL(APaddleCourtStyle::BuildLighting, );
    virtual void BuildCourt();
    virtual void AddTurf(const PaddleVisuals::FMesh& Mesh, const FLinearColor& Color);
    virtual void BuildVenue() PURE_VIRTUAL(APaddleCourtStyle::BuildVenue, );

    // The goal's frame, net, back panel and pocket art, and the visible copy of its curves. Called during BuildCourt
    // with the goal-end wall's fade grid active, so its boxes fade with the wall.
    virtual void BuildGoal(double Side, const FPaddleGoal& Goal, const FLinearColor& Accent);
    // Classic retains the old wire enclosure as a fallback for missing cooked assets.
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> ClubGlass;

    TSharedPtr<struct FPaddleGoalShow> GoalShow;

    // The cable lid across the playable ceiling.
    void BuildCableLid();

    // A visual box from the engine cube. Inside an active fade grid it is split into fading patches; bShadow
    // makes it cast a shadow (the frame of a solid shape does).
    UStaticMeshComponent* AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
        const FRotator& Rotation = FRotator::ZeroRotator, bool bShadow = false);
    void AddStrip(const FVector2D& From, const FVector2D& To, double Height, double Width,
        double Thickness, const FLinearColor& Color, bool bShadow = false, double Overlap = 0.0);

    // Cable panels. A panel is a flat lattice of strands with supports, split into small patches that fade
    // separately (PaddleSightFade.h). Panel coordinates run along U and V from Origin; the lattice is
    // laid out in these coordinates, so it continues across patches. Each patch is one procedural mesh with a
    // section for strands, posts and rails: a few draw calls per patch instead of a component per strand.
    struct FCableSpec
    {
        FVector Origin = FVector::ZeroVector;
        FVector U = FVector::ForwardVector;
        FVector V = FVector::UpVector;
        TArray<double> UCuts;
        TArray<double> VCuts;
        // Optional plan view of the cable wall, sampled at uniform intervals.
        TArray<FVector2D> Turn;
        // Optional convex region the panel is clipped to, in panel coordinates.
        TArray<PaddleCourtGeometry::FHalfPlane> Region;
        FLinearColor Rail = FLinearColor::White;
        // Strand spacing, width and depth (cm). Wider and sparser where the weave is seen at a distance.
        double Pitch = 140.0;
        double StrandWidth = 10.0;
        double StrandDepth = 5.0;
        double PostWidth = 18.0;
        double PostDepth = 24.0;
        double RailWidth = 12.0;
        double RailDepth = 18.0;
        bool bGoalNet = false;
        bool bEndPost = false;
        bool bTopRail = false;
    };
    void AddCablePanel(FCableSpec Spec);
    void AddClubPanels(const FCableSpec& Spec);
    struct FGoalTrim
    {
        PaddleVisuals::FMesh Shell, Silver, Lamps, Livery;
    };
    FGoalTrim BuildMotorTrim(double Side, const FPaddleGoal& Goal, int32 Section) const;
    void AddMotorTrim(double Side, const FPaddleGoal& Goal, const FGoalTrim& Trim, int32 Patch,
        const PaddleCourtGeometry::FGoalSlice& Slice, const FLinearColor& Accent);
    void AddMotorBacking(double Side, const FPaddleGoal& Goal, const FLinearColor& Accent);
    // A wall panel from P to Q at the cable plane, from Low to High in height.
    void AddCableWall(const FVector2D& P, const FVector2D& Q, double Low, double High, const FLinearColor& Rail, bool bEndPost);

    // While a grid is active, AddBox splits each box at the grid's cuts into fading patches. Cuts are frame
    // coordinates along the frame's X, Y and Z axes.
    struct FFadeGrid
    {
        FTransform Frame;
        TArray<double> Cuts[3];
        TMap<FIntVector, int32> Cells;
    };
    static FFadeGrid MakeWallGrid(const FVector2D& A, const FVector2D& B, TArray<double> AlongCuts);
    TOptional<FFadeGrid> Grid;

    APaddleArena* GetCourt() const { return Court; }

    FPaddleStylePalette Palette;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GlowMaterial;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleStyleSwapTest;
    friend class FPaddleGoalShowTest;
#endif
    void BuildPads();
    void AddFadingBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Rotation, bool bShadow);
    UStaticMeshComponent* MakeBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
        const FRotator& Rotation, bool bShadow);

    FPaddleGraphicsDetail GraphicsDetail;

    UPROPERTY()
    TObjectPtr<APaddleArena> Court;

    // One per pad, in the arena's order: shown while the pad is available.
    UPROPERTY()
    TArray<TObjectPtr<UProceduralMeshComponent>> PadIndicators;

    UPROPERTY()
    FPaddleSightFade SightFade;
};

// The current clean indoor court: flat turf bands, cable enclosure, recessed hall.
UCLASS(NotPlaceable)
class APaddleStyleClassic : public APaddleCourtStyle
{
    GENERATED_BODY()

public:
    APaddleStyleClassic();
    virtual FPaddleSkinAssets MatchAssets() const;
    void ApplyDetail(const FPaddleGraphicsDetail& Detail) override;
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Classic; }
    void SkinCar(APaddleCar& Car, bool bOrange) const override;
    void SkinBall(APaddleBall& Ball) const override;
    // Inside the recessed hall: APaddleArena::RecessMargin.
    double ViewMargin(const FVector& Eye) const override;

protected:
    void BuildLighting() override;
    void BuildVenue() override;

private:
    UPROPERTY(Transient)
    TArray<TObjectPtr<UPrimitiveComponent>> Gallery;
    // The roof's beams and light diffusers, in ceiling fade patches.
    void BuildRoof();
    // The recessed indoor room beyond the cables: walls with their gallery, roof and lights.
    void BuildRecess();

protected:
    UPROPERTY()
    TObjectPtr<UStaticMesh> CylinderMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> ConeMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> SphereMesh;
};

// Outdoor courts share the playing surfaces and pad state with Classic.
UCLASS(Abstract, NotPlaceable)
class APaddleOutdoorSample : public APaddleStyleClassic
{
    GENERATED_BODY()

public:
    void ApplyDetail(const FPaddleGraphicsDetail& Detail) override;
    void FocusGrass(const AActor& Car);
    void SetWheelLayout(const FPaddleCarLayout& Layout);
    void RevealLamps(float Amount);
    FPaddleSkinAssets MatchAssets() const override;
    double ViewMargin(const FVector& Eye) const override;

protected:
    UPROPERTY(Transient)
    TObjectPtr<class UTexture2D> CoastMap;
    void BuildLighting() override;
    void AddTurf(const PaddleVisuals::FMesh& Mesh, const FLinearColor& Color) override;
    virtual void BuildTreeLine(double InnerRadius) PURE_VIRTUAL(APaddleOutdoorSample::BuildTreeLine, );
    UPROPERTY(Transient)
    TArray<TObjectPtr<UPrimitiveComponent>> Forest;
    void BuildVenue() override;
    void Tick(float DeltaSeconds) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleStyleSwitchTest;
    friend class FPaddleHomeTest;
#endif
    void BuildBreakwater();
    void BuildScenery();
    virtual bool IsScenic() const { return false; }
    bool IsIndoor() const
    {
        using E = EPaddleVisualStyle;
        return GetStyle() == E::Glasshouse || GetStyle() == E::PocketLeague || GetStyle() == E::Soundcheck
            || GetStyle() == E::BlueHour || GetStyle() == E::PaperValley || GetStyle() == E::NightMail;
    }
    const TCHAR* SkyAsset() const;
    // Shared by the sky and floor shaders. Zero preserves the original turf.
    float VenueFinish() const
    {
        // Stable save IDs map Cove through Totality to shader finishes 1 through 9.
        return IsScenic() ? float(uint8(GetStyle()) - uint8(EPaddleVisualStyle::Cove) + 1) : 0.f;
    }
    void BuildStands();
    void UpdateWindsocks(double Time);
    void UpdateCrossFlags(double Time);
    void WriteCloth();
    bool IsCoast() const { return GetStyle() == EPaddleVisualStyle::Breakwater; }
    void BuildGrandstand(double Side, double End);
    FVector2D TreadOffset = FVector2D::ZeroVector;
    double FrontTreadX = 0.;
    TArray<FSoftObjectPath> RequiredAssets() const override;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UPrimitiveComponent>> Crowd;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Lamps;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UProceduralMeshComponent>> Flames;
    TArray<TArray<FVector>> FlameRest;
    double NextFireUpdate = 0.;
    TArray<FVector> FlagPoles;
    PaddleVisuals::FMesh Cloth[2];
    void UpdateFlags(double Time);
    UPROPERTY(Transient)
    TObjectPtr<class UProceduralMeshComponent> Flags;
    float LastReveal = -1.f;
    UPROPERTY(Transient)
    TObjectPtr<class UProceduralMeshComponent> TurfPatch;
    FVector2D PatchCenter = FVector2D::ZeroVector;
    struct FClipping
    {
        FVector Start, Velocity;
        double Age = 0.;
        double Spin = 0.;
    };
    UPROPERTY(Transient)
    TObjectPtr<class UInstancedStaticMeshComponent> Clippings;
    TArray<FClipping> FlyingGrass;
    TArray<FTransform> GrassTransforms;
    FRandomStream GrassRandom{971};
    double SprayRemainder[2] = {};
    void SprayGrass(const FTransform& Pose, const FVector& Velocity, double Slide, double Dt, int32 Driver);
    void UpdateClippings(double Dt);
    void BuildGrass();
    void PositionGrass(const FVector& Position);
    void UpdateTurfContacts(const AActor* Driver);
    void SetGrassContact(FName Name, const AActor* Actor, double Height, FName Axis = NAME_None);
    void BuildSky();
    void BuildLampHaze();
    void UpdateBirds(double Time);
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SkyInstance;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> HazeMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UProceduralMeshComponent> LampHaze;
    UPROPERTY(Transient)
    TObjectPtr<UProceduralMeshComponent> Birds;
    PaddleVisuals::FMesh Flock;
    bool IsDusk() const { return GetStyle() == EPaddleVisualStyle::AlpineDusk; }

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> Cel;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> Ink;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Grass;
    // Both mowing bands and the optional blade layer share contact parameters.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> TurfMaterials;
};

UCLASS(NotPlaceable)
class APaddleStadiumSample : public APaddleOutdoorSample
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Stadium; }

protected:
    void BuildVenue() override;

private:
    void BuildTreeLine(double InnerRadius) override;
};

UCLASS(NotPlaceable)
class APaddleDuskSample : public APaddleOutdoorSample
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::AlpineDusk; }

private:
    void BuildTreeLine(double InnerRadius) override;
};

UCLASS(NotPlaceable)
class APaddleBreakwater : public APaddleOutdoorSample
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Breakwater; }
    double ViewMargin(const FVector& Eye) const override;
protected:
    bool LoadScenery() override;
};

// The new venues share the same clear apron and a painted horizon.
UCLASS(Abstract, NotPlaceable)
class APaddleScenicCourt : public APaddleOutdoorSample
{
    GENERATED_BODY()
public:
    double ViewMargin(const FVector& Eye) const override;
protected:
    bool LoadScenery() override;
    bool IsScenic() const override { return true; }
};

UCLASS(NotPlaceable)
class APaddleCove : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Cove; }
};

UCLASS(NotPlaceable)
class APaddleGlasshouse : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Glasshouse; }
};

UCLASS(NotPlaceable)
class APaddlePocketLeague : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::PocketLeague; }
};

UCLASS(NotPlaceable)
class APaddleSoundcheck : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Soundcheck; }
};

UCLASS(NotPlaceable)
class APaddleBlueHour : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::BlueHour; }
    void ApplyDetail(const FPaddleGraphicsDetail& Detail) override;

protected:
    void BuildVenue() override;
    void Tick(float DeltaSeconds) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UProceduralMeshComponent> Whale;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Skin;
    friend class PaddleBaseline::FCapture;
    friend class FPaddleStyleSwapTest;
    double Passage = 7.;
    void PoseWhale();
};

UCLASS(NotPlaceable)
class APaddleKiln : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Kiln; }
};

UCLASS(NotPlaceable)
class APaddlePaperValley : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::PaperValley; }
};

UCLASS(NotPlaceable)
class APaddleNightMail : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::NightMail; }
};

UCLASS(NotPlaceable)
class APaddleTotality : public APaddleScenicCourt
{
    GENERATED_BODY()
public:
    EPaddleVisualStyle GetStyle() const override { return EPaddleVisualStyle::Totality; }
};

// Build the same material graphs for cooking that the editor uses in Free Play.
UCLASS()
class UPaddleMaterialsCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    int32 Main(const FString& Params) override;
};

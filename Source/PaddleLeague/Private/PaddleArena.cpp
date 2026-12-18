#include "PaddleArena.h"

#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "PaddleCar.h"
#include "PaddleCourtGeometry.h"
#include "PaddleCourtQuery.h"
#include "PaddlePhysics.h"
#include "PaddleVisuals.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    using namespace PaddleCourtGeometry;

    // RocketSim c2baacb RLConst.h, BoostPads.
    constexpr double SmallPadHeight = 70.0;
    constexpr double BigPadHeight = 73.0;
    constexpr double CylinderHeight = 95.0;
    constexpr double SmallCylinderRadius = 144.0;
    constexpr double BigCylinderRadius = 208.0;
    constexpr double BoxHeight = 64.0;
    constexpr double SmallBoxRadius = 120.0;
    constexpr double BigBoxRadius = 160.0;
    constexpr double BoostPadCharge = 12.0;
    // Compare whole steps. Rounding an absolute deadline in seconds can
    // skip the first eligible contact at the edge of a pad.
    constexpr int32 SmallPadSteps = PaddlePhysics::StepsFor(4.0);
    constexpr int32 FullPadSteps = PaddlePhysics::StepsFor(10.0);
}

double APaddleArena::RecessMargin(const FVector& Point)
{
    return FMath::Min3(FMath::Min(RecessHalfWidth - FMath::Abs(Point.Y), RecessHalfLength - FMath::Abs(Point.X)),
        (RecessDiagonal - FMath::Abs(Point.X) - FMath::Abs(Point.Y)) / UE_SQRT_2, RecessRoofHeight - Point.Z);
}

APaddleArena::APaddleArena()
{
    PrimaryActorTick.bCanEverTick = false;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CourtOrigin")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    CubeMesh = Cube.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();
    Surface = CreateDefaultSubobject<UPhysicalMaterial>(TEXT("CourtSurface"));
    Surface->Friction = static_cast<float>(Friction);
    Surface->Restitution = static_cast<float>(Restitution);
}

APaddleArena* APaddleArena::Spawn(UWorld& World, EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Settings)
{
    auto* Court = World.SpawnActorDeferred<APaddleArena>(StaticClass(), FTransform::Identity,
        nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Court)
    {
        Court->Layout = Map;
        Court->LayoutSeed = Seed;
        Court->ParkSettings = Settings;
        Court->FinishSpawning(FTransform::Identity);
    }
    return Court;
}

bool APaddleArena::ApplyLayout(TObjectPtr<APaddleArena>& Active, FPaddleCourtQuery& Query,
    EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Settings, TFunctionRef<bool(APaddleArena*)> BuildStyle)
{
    if (!IsValid(Active)) return false;
    if (Active->GetMap() == Map)
    {
        if (!BuildStyle(Active)) return false;
        Active->RefreshObstacles(Seed, Query, Settings);
        return true;
    }

    APaddleArena* Next = Spawn(*Active->GetWorld(), Map, Seed, Settings);
    if (!Next) return false;
    // Offline previews can cross several layouts before Back. All maps share
    // pad positions. Keep cooldowns and pickup locks until a committed kickoff.
    if (Active->GetWorld()->IsPaused()) Next->BoostPads = Active->BoostPads;
    if (!BuildStyle(Next))
    {
        Next->Destroy();
        return false;
    }
    Query.Gather(*Next);
    Active->Destroy();
    Active = Next;
    return true;
}

void APaddleArena::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // The order of the shapes is the one the court has always had: the floor, the walls with the goals, the banks
    // and the roof. FPaddleCourtQuery keeps the first of two equally close hits, so the order is part of physics.
    BuildCourt();
    AddCollisionBox(FVector(0, 0, RoofHeight + 50), FVector(2 * (HalfLength + GoalDepth + 110), 2 * HalfWidth + 170, 100));
    if (Layout == EPaddleMap::Reshuffle) BuildObstacles();
    for (const FPadSpot& Spot : BoostPadLayout())
    {
        BoostPads.Add({Spot.Position, Spot.bLarge});
    }
}

void APaddleArena::StepBoostPads(int64 RuleStep, TArrayView<APaddleCar* const> Cars)
{
    for (FBoostPad& Pad : BoostPads)
    {
        Pad.bAvailable = RuleStep >= Pad.ReadyStep;
        const double PadHeight = Pad.bLarge ? BigPadHeight : SmallPadHeight;
        const APaddleCar* Locked = nullptr;
        APaddleCar* Taker = nullptr;
        for (APaddleCar* Candidate : Cars)
        {
            const PaddlePhysics::FBody* Body = Candidate && !Candidate->IsOut() ? Candidate->GetStepBody() : nullptr;
            if (!Body) continue;
            bool bTouching = false;
            if (Pad.LockedCar == Candidate)
            {
                // The car's box against the pad's box, both axis aligned.
                const FQuat Rotation(Body->R());
                const FVector Reach = Rotation.GetForwardVector().GetAbs() * APaddleCar::HalfLength
                    + Rotation.GetRightVector().GetAbs() * APaddleCar::HalfWidth + Rotation.GetUpVector().GetAbs() * APaddleCar::RoofHeight;
                const FBox CarBox(FVector(Body->X()) - Reach, FVector(Body->X()) + Reach);
                const double Radius = Pad.bLarge ? BigBoxRadius : SmallBoxRadius;
                const FBox PadBox(FVector(Pad.Position - FVector2D(Radius), PadHeight), FVector(Pad.Position + FVector2D(Radius), PadHeight + BoxHeight));
                bTouching = CarBox.Max.X > PadBox.Min.X && CarBox.Max.Y > PadBox.Min.Y && CarBox.Max.Z > PadBox.Min.Z
                    && CarBox.Min.X < PadBox.Max.X && CarBox.Min.Y < PadBox.Max.Y && CarBox.Min.Z < PadBox.Max.Z;
            }
            else
            {
                const FVector Center = PaddlePhysics::MassCenter(*Body);
                const double Radius = Pad.bLarge ? BigCylinderRadius : SmallCylinderRadius;
                bTouching = FVector2D::DistSquared(FVector2D(Center), Pad.Position) < FMath::Square(Radius)
                    && FMath::Abs(Center.Z - PadHeight) < CylinderHeight;
            }
            if (bTouching)
            {
                Locked = Candidate;
                Taker = Candidate;
            }
        }
        if (Taker && Pad.bAvailable)
        {
            // The reference uses the pad even when the car is already full.
            Taker->RefillBoost(Pad.bLarge ? APaddleCar::MaxBoost : BoostPadCharge, Pad.bLarge);
            Pad.ReadyStep = RuleStep + (Pad.bLarge ? FullPadSteps : SmallPadSteps);
            Pad.bAvailable = false;
        }
        Pad.LockedCar = Locked;
    }
}

void APaddleArena::ResetBoostPads()
{
    for (FBoostPad& Pad : BoostPads)
    {
        Pad.ReadyStep = 0;
        Pad.bAvailable = true;
        Pad.LockedCar = nullptr;
    }
}

void APaddleArena::BuildCourt()
{
    // The floor is one slab. The style draws the turf, which follows the playing outline.
    AddCollisionBox(FVector(0, 0, -40), FVector(2 * (HalfLength + GoalDepth + 100), 2 * HalfWidth + 150, 80));
    PaddleVisuals::FMesh Turns;
    for (const FWallSegment& Wall : WallSegments(Layout))
    {
        if (Wall.bGoalLine)
        {
            // Use one solid backboard between the inner posts, including at the centre.
            if (Wall.A.Y == 0.)
                AddWallCollision({Wall.PostA.X, -Wall.PostA.Y}, Wall.PostA);
            else
                AddWallCollision(Wall.A, Wall.PostA);
            if (Wall.B.Y != 0.) AddWallCollision(Wall.PostB, Wall.B);
            const double Top = Wall.Goal.Base + WallHeight;
            AddCollisionStrip(Wall.A, Wall.B, (RoofHeight + Top) * 0.5, WallThickness, RoofHeight - Top, 44);
            if (HasRaisedGoals())
            {
                const double Below = Wall.Goal.Base - GoalPostWidth;
                AddCollisionStrip(Wall.PostA, Wall.PostB, Below * 0.5, WallThickness, Below, GoalPostWidth);
            }
            BuildGoal(FMath::Sign(Wall.A.X), Wall.Goal);
        }
        else if (Wall.TurnStep != INDEX_NONE)
        {
            // One continuous strip of faces without box end caps. Both edges
            // meet the bank meshes at exactly the same mitred coordinates.
            const FVector2D A = Wall.A + Wall.InsetA * (WallThickness * .5);
            const FVector2D B = Wall.B + Wall.InsetB * (WallThickness * .5);
            Turns.AddFace(FVector(A,0.), FVector(A,RoofHeight), FVector(B,RoofHeight), FVector(B,0.));
        }
        else
        {
            AddWallCollision(Wall.A, Wall.B);
        }
    }
    auto* Curves = PaddleVisuals::AddMesh(*this, Turns, ColorMaterial, FLinearColor::White, PaddleVisuals::EMeshRole::Solid);
    Curves->SetPhysMaterialOverride(Surface);
    Curves->SetVisibility(false);
    // The banks collide on both sides of their surface. Hidden: the style draws the same mesh, inward facing.
    for (const auto& Mesh : BankMeshes(Layout))
    {
        UProceduralMeshComponent* Banks = PaddleVisuals::AddMesh(*this, Mesh, ColorMaterial,
            FLinearColor::FromSRGBColor(FColor(19, 47, 62)), PaddleVisuals::EMeshRole::Solid);
        Banks->SetPhysMaterialOverride(Surface);
        Banks->SetVisibility(false);
    }
}

void APaddleArena::AddWallCollision(const FVector2D& A, const FVector2D& B)
{
    AddCollisionStrip(A, B, RoofHeight * 0.5, WallThickness, RoofHeight, 34);
}

void APaddleArena::BuildGoal(double Side, const FPaddleGoal& Goal)
{
    const double Mouth = Side * HalfLength;
    const double Back = Side * (HalfLength + GoalDepth);
    const double PocketCenter = (Mouth + Side * GoalReturn + Back) * 0.5;
    const double FullWidth = (Goal.HalfWidth + GoalPostWidth) * 2.0;

    // The arch and its rounded inner lip use the same triangles that each venue draws.
    const double Base = Goal.Base;
    auto* Frame = PaddleVisuals::AddMesh(*this, GoalFrame(Side, Goal), ColorMaterial, FLinearColor::White, PaddleVisuals::EMeshRole::Solid);
    Frame->SetPhysMaterialOverride(Surface);
    Frame->SetVisibility(false);
    AddCollisionBox(FVector(Mouth + Side * WallThickness * 0.5, Goal.CenterY, Base + (GoalHeight + GoalPostWidth + WallHeight) * 0.5),
        FVector(WallThickness, FullWidth, WallHeight - GoalHeight - GoalPostWidth));
    if (HasRaisedGoals())
        AddCollisionBox(FVector(PocketCenter, Goal.CenterY, Base - 14), FVector(GoalDepth - GoalReturn, FullWidth, 28));
    AddCollisionBox(FVector(PocketCenter, Goal.CenterY, Base + GoalHeight + 14), FVector(GoalDepth - GoalReturn, FullWidth, 28));
    AddCollisionBox(FVector(Back + Side * 18, Goal.CenterY, Base + GoalHeight * 0.5), FVector(36, FullWidth, GoalHeight));
    for (const double End : {-1.0, 1.0})
    {
        AddCollisionBox(FVector(PocketCenter, Goal.CenterY + End * (Goal.HalfWidth + 18.), Base + GoalHeight * 0.5),
            FVector(GoalDepth - GoalReturn, 36., GoalHeight));
    }
    // The curves at the back, floor and roof. Hidden: the style draws the same mesh.
    const FLinearColor Pocket = FMath::Lerp(FLinearColor::FromSRGBColor(FColor(26, 40, 53)),
        FLinearColor::FromSRGBColor(Side > 0.0 ? FColor(235, 138, 72) : FColor(99, 213, 192)), 0.045f);
    UProceduralMeshComponent* Curves = PaddleVisuals::AddMesh(*this, GoalCurves(Side, Goal), ColorMaterial, Pocket, PaddleVisuals::EMeshRole::Solid);
    Curves->SetPhysMaterialOverride(Surface);
    Curves->SetVisibility(false);
}

UStaticMeshComponent* APaddleArena::AddCollisionBox(const FVector& Center, const FVector& Size, const FRotator& Rotation)
{
    UStaticMeshComponent* Box = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Box);
    Box->SetupAttachment(GetRootComponent());
    Box->SetMobility(EComponentMobility::Static);
    Box->SetStaticMesh(CubeMesh);
    Box->SetRelativeLocationAndRotation(Center, Rotation);
    Box->SetRelativeScale3D(Size / 100.0);
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetPhysMaterialOverride(Surface);
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(false);
    Box->SetCastShadow(false);
    Box->SetVisibility(false);
    Box->RegisterComponent();
    return Box;
}

void APaddleArena::AddCollisionStrip(const FVector2D& From, const FVector2D& To, double Height, double Width, double Thickness, double Overlap)
{
    const FVector2D Center = (From + To) * 0.5;
    const FVector2D Delta = To - From;
    const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
    AddCollisionBox(FVector(Center.X, Center.Y, Height), FVector(Delta.Size() + Overlap, Width, Thickness), FRotator(0, Yaw, 0));
}

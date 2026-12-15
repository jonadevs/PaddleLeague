#include "PaddleArena.h"

#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "PaddleCar.h"
#include "PaddleCourtGeometry.h"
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
    constexpr double BoostPadCooldown = 4.0;
    constexpr double FullPadCooldown = 10.0;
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

void APaddleArena::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // The order of the shapes is the one the court has always had: the floor, the walls with the goals, the banks
    // and the roof. FPaddleCourtQuery keeps the first of two equally close hits, so the order is part of physics.
    BuildCourt();
    AddCollisionBox(FVector(0, 0, RoofHeight + 50), FVector(2 * (HalfLength + GoalDepth + 110), 2 * HalfWidth + 170, 100));
    for (const FPadSpot& Spot : BoostPadLayout())
    {
        BoostPads.Add({Spot.Position, Spot.bLarge});
    }
}

void APaddleArena::StepBoostPads(double SimTime, TArrayView<APaddleCar* const> Cars)
{
    for (FBoostPad& Pad : BoostPads)
    {
        Pad.bAvailable = SimTime >= Pad.ReadyAt;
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
            Taker->RefillBoost(Pad.bLarge ? APaddleCar::MaxBoost : BoostPadCharge);
            Pad.ReadyAt = SimTime + (Pad.bLarge ? FullPadCooldown : BoostPadCooldown);
            Pad.bAvailable = false;
        }
        Pad.LockedCar = Locked;
    }
}

void APaddleArena::ResetBoostPads()
{
    for (FBoostPad& Pad : BoostPads)
    {
        Pad.ReadyAt = 0.0;
        Pad.bAvailable = true;
        Pad.LockedCar = nullptr;
    }
}

void APaddleArena::BuildCourt()
{
    // The floor is one slab. The style draws the turf, which follows the playing outline.
    AddCollisionBox(FVector(0, 0, -40), FVector(2 * (HalfLength + GoalDepth + 100), 2 * HalfWidth + 150, 80));
    for (const FWallSegment& Wall : WallSegments())
    {
        if (Wall.bGoalLine)
        {
            AddWallCollision(Wall.A, Wall.PostA);
            AddWallCollision(Wall.PostB, Wall.B);
            // Above the goal opening.
            AddCollisionStrip(Wall.A, Wall.B, (RoofHeight + WallHeight) * 0.5, WallThickness, RoofHeight - WallHeight, 44);
            BuildGoal(FMath::Sign(Wall.A.X));
        }
        else
        {
            AddWallCollision(Wall.A, Wall.B);
        }
    }
    // The banks collide on both sides of their surface. Hidden: the style draws the same mesh, inward facing.
    UProceduralMeshComponent* Banks = PaddleVisuals::AddMesh(*this, BankMesh(), ColorMaterial,
        FLinearColor::FromSRGBColor(FColor(19, 47, 62)), PaddleVisuals::EMeshRole::Solid);
    Banks->SetPhysMaterialOverride(Surface);
    Banks->SetVisibility(false);
}

void APaddleArena::AddWallCollision(const FVector2D& A, const FVector2D& B)
{
    AddCollisionStrip(A, B, RoofHeight * 0.5, WallThickness, RoofHeight, 34);
}

void APaddleArena::BuildGoal(double Side)
{
    const double Mouth = Side * HalfLength;
    const double Back = Side * (HalfLength + GoalDepth);
    const double PocketCenter = (Mouth + Back) * 0.5;
    const double FullWidth = (GoalHalfWidth + GoalPostWidth) * 2.0;

    // The crossbar, the wall above the goal, and the pocket's roof and back.
    AddCollisionBox(FVector(Mouth, 0, GoalHeight + GoalPostWidth * 0.5), FVector(GoalFrameDepth, FullWidth, GoalPostWidth));
    AddCollisionBox(FVector(Mouth, 0, (GoalHeight + GoalPostWidth + WallHeight) * 0.5),
        FVector(WallThickness, FullWidth, WallHeight - GoalHeight - GoalPostWidth));
    AddCollisionBox(FVector(PocketCenter, 0, GoalHeight + 14), FVector(GoalDepth, FullWidth, 28));
    AddCollisionBox(FVector(Back + Side * 18, 0, GoalHeight * 0.5), FVector(36, FullWidth, GoalHeight));
    // The posts and the pocket's sides.
    for (const double End : {-1.0, 1.0})
    {
        const double PostY = End * (GoalHalfWidth + GoalPostWidth * 0.5);
        AddCollisionBox(FVector(Mouth, PostY, GoalHeight * 0.5), FVector(GoalFrameDepth, GoalPostWidth, GoalHeight));
        AddCollisionBox(FVector(PocketCenter, PostY, GoalHeight * 0.5), FVector(GoalDepth, GoalPostWidth * 0.75, GoalHeight));
    }
    // The curves at the back, floor and roof. Hidden: the style draws the same mesh.
    const FLinearColor Pocket = FMath::Lerp(FLinearColor::FromSRGBColor(FColor(26, 40, 53)),
        FLinearColor::FromSRGBColor(Side > 0.0 ? FColor(235, 138, 72) : FColor(99, 213, 192)), 0.045f);
    UProceduralMeshComponent* Curves = PaddleVisuals::AddMesh(*this, GoalCurves(Side), ColorMaterial, Pocket, PaddleVisuals::EMeshRole::Solid);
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

#include "PaddleArena.h"

#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "PaddleCar.h"
#include "PaddleCourtGeometry.h"
#include "PaddleVisuals.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    using namespace PaddleCourtGeometry;

    constexpr double BoostPadRadius = 216.0;
    constexpr double FullPadRadius = 312.0;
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
        if (!Pad.bAvailable) continue;
        for (APaddleCar* Candidate : Cars)
        {
            const PaddlePhysics::FBody* Body = Candidate && !Candidate->IsOut() ? Candidate->GetStepBody() : nullptr;
            if (!Body) continue;
            const FVector Location = Body->X();
            if (Location.Z <= APaddleCar::RideHeight + 45.0
                && FVector2D::DistSquared(FVector2D(Location), Pad.Position) <= FMath::Square(Pad.bLarge ? FullPadRadius : BoostPadRadius)
                && Candidate->RefillBoost(Pad.bLarge ? APaddleCar::MaxBoost : BoostPadCharge))
            {
                Pad.ReadyAt = SimTime + (Pad.bLarge ? FullPadCooldown : BoostPadCooldown);
                Pad.bAvailable = false;
                break;
            }
        }
    }
}

void APaddleArena::ResetBoostPads()
{
    for (FBoostPad& Pad : BoostPads)
    {
        Pad.ReadyAt = 0.0;
        Pad.bAvailable = true;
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
    AddCollisionBox(FVector(Mouth, 0, GoalHeight + GoalPostWidth * 0.5), FVector(153, FullWidth, GoalPostWidth));
    AddCollisionBox(FVector(Mouth, 0, (GoalHeight + GoalPostWidth + WallHeight) * 0.5),
        FVector(WallThickness, FullWidth, WallHeight - GoalHeight - GoalPostWidth));
    AddCollisionBox(FVector(PocketCenter, 0, GoalHeight + 21), FVector(GoalDepth, FullWidth, 42));
    AddCollisionBox(FVector(Back + Side * 27, 0, GoalHeight * 0.5), FVector(54, FullWidth, GoalHeight));
    // The posts and the pocket's sides.
    for (const double End : {-1.0, 1.0})
    {
        const double PostY = End * (GoalHalfWidth + GoalPostWidth * 0.5);
        AddCollisionBox(FVector(Mouth, PostY, GoalHeight * 0.5), FVector(153, GoalPostWidth, GoalHeight));
        AddCollisionBox(FVector(PocketCenter, PostY, GoalHeight * 0.5), FVector(GoalDepth, GoalPostWidth * 0.75, GoalHeight));
    }
    // The curves at the back, floor and roof. Hidden: the style draws the same mesh.
    const FLinearColor Pocket = FMath::Lerp(FLinearColor::FromSRGBColor(FColor(26, 40, 53)),
        FLinearColor::FromSRGBColor(Side > 0.0 ? FColor(235, 138, 72) : FColor(99, 213, 192)), 0.045f);
    UProceduralMeshComponent* Curves = PaddleVisuals::AddMesh(*this, GoalCurves(Side), ColorMaterial, Pocket, PaddleVisuals::EMeshRole::Solid);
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

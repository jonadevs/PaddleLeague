#include "PaddleArena.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleVisuals.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr double WallHeight = 940.0;
    constexpr double WallThickness = 120.0;
    const FLinearColor Slate = FLinearColor::FromSRGBColor(FColor(26, 40, 53));
    const FLinearColor Chalk = FLinearColor::FromSRGBColor(FColor(228, 230, 202));
    constexpr double BoostPadRadius = 160.0;
    constexpr double BoostPadCharge = 25.0;
    constexpr double BoostPadCooldown = 3.5;
    constexpr double FullPadCooldown = 8.0;
}

APaddleArena::APaddleArena()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CourtOrigin")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);

    CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"))->SetupAttachment(GetRootComponent());

    UDirectionalLightComponent* Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
    Sun->SetupAttachment(GetRootComponent());
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetRelativeRotation(FRotator(-45.0, -32.0, 0.0));
    Sun->SetIntensity(0.65f);
    Sun->SetAtmosphereSunLight(true);
    Sun->SetCastShadows(false);

    USkyLightComponent* Sky = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyFill"));
    Sky->SetupAttachment(GetRootComponent());
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SetIntensity(0.8f);
    Sky->SetRealTimeCapture(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    CubeMesh = Cube.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();
}

void APaddleArena::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    BuildCourt();
    BuildRoof();
    BuildBoostPads();
}

void APaddleArena::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car)
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (Game && !Game->CanDrive()) return;
    APaddleCar* Cars[] = {Car, Game ? Game->GetBot() : nullptr};
    for (FBoostPad& Pad : BoostPads)
    {
        if (Now < Pad.ReadyAt)
        {
            continue;
        }

        Pad.Indicator->SetVisibility(true);
        for (APaddleCar* Candidate : Cars)
        {
            if (!Candidate || Candidate->IsOut()) continue;
            const FVector Location = Candidate->GetActorLocation();
            if (Location.Z <= APaddleCar::RideHeight + 45.0
                && FVector2D::DistSquared(FVector2D(Location), Pad.Position) <= FMath::Square(Pad.bLarge ? 210.0 : BoostPadRadius)
                && Candidate->RefillBoost(Pad.bLarge ? APaddleCar::MaxBoost : BoostPadCharge))
            {
                Pad.ReadyAt = Now + (Pad.bLarge ? FullPadCooldown : BoostPadCooldown);
                Pad.Indicator->SetVisibility(false);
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
        Pad.Indicator->SetVisibility(true);
    }
}

void APaddleArena::BuildBoostPads()
{
    const FLinearColor Base = FLinearColor::FromSRGBColor(FColor(37, 46, 58));
    const FLinearColor Edge = FLinearColor::FromSRGBColor(FColor(121, 76, 49));
    const FLinearColor Charge = FLinearColor::FromSRGBColor(FColor(255, 181, 55));
    const FVector2D SmallPads[] = {
        {-1900.0, -1150.0}, {-1900.0, 1150.0}, {0.0, -1550.0},
        {0.0, 1550.0}, {1900.0, -1150.0}, {1900.0, 1150.0}
    };
    const auto AddPad = [&](FVector2D Position, bool bLarge)
    {
        Position *= FieldScale;
        const FRotator Turn(0, 45, 0);
        const double Scale = bLarge ? 1.4 : 1.0;
        AddBox(FVector(Position, 3.0), FVector(218 * Scale, 218 * Scale, 4), Base, Turn);
        AddBox(FVector(Position, 5.0), FVector(176 * Scale, 176 * Scale, 3), Edge, Turn);
        const FRotator Rotation = bLarge ? FRotator(35.26, 45, 0) : Turn;
        const FVector Size = bLarge ? FVector(92, 92, 92) : FVector(134, 134, 5);
        UStaticMeshComponent* Indicator = AddBox(FVector(Position, bLarge ? 104.0 : 8.0), Size, Charge, Rotation);
        BoostPads.Add({Position, Indicator, bLarge});
    };
    for (const FVector2D& Position : SmallPads)
    {
        AddPad(Position, false);
    }
    for (const double X : {-3090.0, 3090.0})
    {
        AddPad(FVector2D(X, 1930.0), true);
        AddPad(FVector2D(X, -1930.0), true);
    }
}

void APaddleArena::BuildCourt()
{
    constexpr double Corner = 990.0;
    constexpr int32 CornerSegments = 16;
    constexpr int32 StripeCount = 12;

    const FLinearColor Turf = FLinearColor::FromSRGBColor(FColor(11, 48, 57));
    const FLinearColor TurfLight = FLinearColor::FromSRGBColor(FColor(14, 55, 62));
    const FLinearColor Rail = FLinearColor::FromSRGBColor(FColor(95, 188, 184));
    const FLinearColor Copper = FLinearColor::FromSRGBColor(FColor(235, 138, 72));
    const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(99, 213, 192));

    AddBox(FVector(0, 0, -105), FVector(19000, 15000, 30), Slate);
    AddBox(FVector(0, 0, -40), FVector(2 * (HalfLength + GoalDepth + 100), 2 * HalfWidth + 150, 80),
        Turf, FRotator::ZeroRotator, true);

    const double StripeWidth = 2 * HalfLength / StripeCount;
    for (int32 Index = 0; Index < StripeCount; ++Index)
    {
        AddBox(FVector(-HalfLength + (Index + 0.5) * StripeWidth, 0, 0.5),
            FVector(StripeWidth, 2 * HalfWidth, 1), Index % 2 == 0 ? Turf : TurfLight);
    }

    const FVector2D Corners[] = {
        {HalfLength - Corner, -HalfWidth + Corner}, {HalfLength - Corner, HalfWidth - Corner},
        {-HalfLength + Corner, HalfWidth - Corner}, {-HalfLength + Corner, -HalfWidth + Corner}
    };
    TArray<FVector2D> Boundary;
    for (int32 Quadrant = 0; Quadrant < UE_ARRAY_COUNT(Corners); ++Quadrant)
    {
        for (int32 Step = 0; Step <= CornerSegments; ++Step)
        {
            const double Angle = (Quadrant - 1 + static_cast<double>(Step) / CornerSegments) * UE_PI * 0.5;
            Boundary.Add(Corners[Quadrant] + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Corner);
        }
    }

    const auto Inward = [](const FVector2D& A, const FVector2D& B)
    {
        const FVector2D Along = (B - A).GetSafeNormal();
        return FVector2D(-Along.Y, Along.X);
    };

    const int32 BoundaryCount = Boundary.Num();
    PaddleVisuals::FMesh Banks;
    for (int32 Index = 0; Index < BoundaryCount; ++Index)
    {
        const FVector2D Previous = Boundary[(Index + BoundaryCount - 1) % BoundaryCount];
        const FVector2D A = Boundary[Index];
        const FVector2D B = Boundary[(Index + 1) % BoundaryCount];
        const FVector2D Next = Boundary[(Index + 2) % BoundaryCount];
        const FVector2D Inside = Inward(A, B);
        const FVector2D Before = Inward(Previous, A);
        const FVector2D After = Inward(B, Next);
        const FVector2D InsetA = (Before + Inside) / (1.0 + FVector2D::DotProduct(Before, Inside));
        const FVector2D InsetB = (Inside + After) / (1.0 + FVector2D::DotProduct(Inside, After));
        AddRamp(Banks, A, B, InsetA, InsetB, true);
        const bool bGoalLine = FMath::IsNearlyEqual(FMath::Abs(A.X), HalfLength)
            && FMath::IsNearlyEqual(A.X, B.X) && A.Y * B.Y < 0.0;
        if (bGoalLine)
        {
            const FLinearColor Accent = A.X > 0.0 ? Copper : Mint;
            const FVector2D PostA(A.X, FMath::Sign(A.Y) * (GoalHalfWidth + 42.0));
            const FVector2D PostB(B.X, FMath::Sign(B.Y) * (GoalHalfWidth + 42.0));
            AddWall(A, PostA, Accent);
            AddWall(PostB, B, Accent);
            AddRamp(Banks, A, PostA, InsetA, Inside);
            AddRamp(Banks, PostB, B, Inside, InsetB);
            AddStrip(A, B, (RoofHeight + WallHeight) * 0.5, WallThickness, RoofHeight - WallHeight, Slate, true, 44);
            BuildGoal(FMath::Sign(A.X), Accent);
        }
        else
        {
            AddWall(A, B, Rail);
            AddRamp(Banks, A, B, InsetA, InsetB);
        }
    }
    PaddleVisuals::AddMesh(*this, Banks, ColorMaterial, FLinearColor::FromSRGBColor(FColor(19, 47, 62)), true);

    AddStrip(FVector2D(0, -HalfWidth * 0.91), FVector2D(0, HalfWidth * 0.91), 3, 10, 1, Chalk);
    for (const double End : {-1.0, 1.0})
    {
        const double Front = End * (HalfLength - 1110.0);
        const double Back = End * (HalfLength - 115.0);
        constexpr double MarkWidth = GoalHalfWidth + 340.0;
        AddStrip(FVector2D(Front, -MarkWidth), FVector2D(Front, MarkWidth), 2, 10, 1, Chalk);
        for (const double Side : {-1.0, 1.0})
        {
            AddStrip(FVector2D(Front, Side * MarkWidth), FVector2D(Back, Side * MarkWidth), 2, 10, 1, Chalk);
            const FLinearColor Team = End > 0 ? Copper : Mint;
            AddStrip(FVector2D(End * 25, Side * (HalfWidth - 690)), FVector2D(End * (HalfLength - 1090), Side * (HalfWidth - 690)), 2, 14, 1, Team);
            AddStrip(FVector2D(End * (HalfLength - 1090), Side * (HalfWidth - 690)), FVector2D(End * (HalfLength - 690), Side * (HalfWidth - 1090)), 2, 14, 1, Team);
            for (int32 TickIndex = 0; TickIndex < 7; ++TickIndex)
            {
                AddBox(FVector(End * (250 + 475 * TickIndex) * FieldScale, Side * (HalfWidth - 760), 2), FVector(14, 85, 1), Team);
            }
        }
    }

    constexpr int32 CircleSegments = 36;
    constexpr double CircleRadius = 515.0;
    for (int32 Index = 0; Index < CircleSegments; ++Index)
    {
        const double StartAngle = 2.0 * UE_PI * Index / CircleSegments;
        const double EndAngle = 2.0 * UE_PI * (Index + 1) / CircleSegments;
        const FVector2D A(FMath::Cos(StartAngle), FMath::Sin(StartAngle));
        const FVector2D B(FMath::Cos(EndAngle), FMath::Sin(EndAngle));
        AddStrip(A * CircleRadius, B * CircleRadius, 4, 12, 1, Chalk, false, 2);
        AddStrip(A * 565, B * 565, 3, 21, 1, (A.X + B.X > 0 ? Copper : Mint) * 0.62f);
    }
}

void APaddleArena::AddWall(const FVector2D& A, const FVector2D& B, const FLinearColor& Accent)
{
    AddStrip(A, B, RoofHeight * 0.5, WallThickness, RoofHeight, Slate, true, 34);
    AddStrip(A, B, 655, WallThickness + 8, 24, Accent, false, 10);
    AddStrip(A, B, 1650, WallThickness + 26, 22, FLinearColor(0.055f, 0.11f, 0.15f), false, 16);
    AddStrip(A, B, 2200, WallThickness + 26, 16, Accent * 0.70f, false, 12);
    // Recessed gallery with repeating uprights for judging speed along the wall.
    AddStrip(A, B, 1430, WallThickness + 6, 398, Slate * 0.24f, false, 5);
    AddStrip(A, B, 1230, WallThickness + 18, 19, Accent * 0.4f, false, 10);
    const int32 Bays = FMath::Max(1, FMath::RoundToInt((B - A).Size() / 460.0));
    for (int32 Bay = 0; Bay < Bays; ++Bay)
    {
        const auto Point = [&](double Fraction) { return FMath::Lerp(A, B, (Bay + Fraction) / Bays); };
        AddStrip(Point(0), Point(0.055), 1430, WallThickness + 14, 390, Slate);
        AddStrip(Point(0.13), Point(0.92), 1580, WallThickness + 10, 16, Accent * 0.65f);
        AddStrip(Point(0.09), Point(0.96), 930, WallThickness + 4, 396, Slate * 0.58f);
    }
}

void APaddleArena::AddRamp(PaddleVisuals::FMesh& Mesh, const FVector2D& A, const FVector2D& B,
    const FVector2D& InsetA, const FVector2D& InsetB, bool bCeiling)
{
    // Both the tires and the ball use the visible surface. No internal hull edges.
    constexpr int32 Steps = 192;
    constexpr double Radius = 466.0;
    const int32 First = Mesh.Vertices.Num();
    for (int32 Step = 0; Step <= Steps; ++Step)
    {
        const double Angle = static_cast<double>(Step) * UE_PI * 0.5 / Steps;
        const double Offset = WallThickness * 0.5 + Radius * (1.0 - FMath::Sin(Angle));
        const double Rise = Radius * (1.0 - FMath::Cos(Angle));
        const double Height = bCeiling ? RoofHeight - Rise : Rise;
        const double NormalZ = bCeiling ? -FMath::Cos(Angle) : FMath::Cos(Angle);
        Mesh.Vertices.Append({FVector(A + InsetA * Offset, Height), FVector(B + InsetB * Offset, Height)});
        Mesh.Normals.Append({ FVector(InsetA.GetSafeNormal() * FMath::Sin(Angle), NormalZ),
            FVector(InsetB.GetSafeNormal() * FMath::Sin(Angle), NormalZ) });
        if (Step > 0)
        {
            const int32 Low = First + (Step - 1) * 2;
            if (bCeiling)
            {
                Mesh.Triangles.Append({Low, Low + 3, Low + 2, Low, Low + 1, Low + 3});
            }
            else
            {
                Mesh.Triangles.Append({Low, Low + 2, Low + 3, Low, Low + 3, Low + 1});
            }
        }
    }
}

void APaddleArena::BuildRoof()
{
    const FLinearColor Ceiling = FLinearColor::FromSRGBColor(FColor(42, 59, 76));
    const FLinearColor Beam = FLinearColor::FromSRGBColor(FColor(26, 40, 58));
    const FLinearColor Diffuser = FLinearColor::FromSRGBColor(FColor(198, 239, 252));
    AddBox(FVector(0, 0, RoofHeight + 50), FVector(2 * (HalfLength + GoalDepth + 110), 2 * HalfWidth + 170, 100),
        Ceiling, FRotator::ZeroRotator, true);

    // Soft reflected court light keeps the inverted car and the top of the banks visible.
    for (const double X : {-2150.0, 2150.0})
    {
        URectLightComponent* Bounce = NewObject<URectLightComponent>(this);
        AddInstanceComponent(Bounce);
        Bounce->SetupAttachment(GetRootComponent());
        Bounce->SetRelativeLocationAndRotation(FVector(X, 0, 20), FRotator(90, 0, 0));
        Bounce->SetSourceWidth(3800.0f);
        Bounce->SetSourceHeight(3800.0f);
        Bounce->SetAttenuationRadius(5300.0f);
        Bounce->SetIntensity(165000.0f);
        Bounce->SetCastShadows(false);
        Bounce->RegisterComponent();
    }

    for (const double X : {-3450.0, -1750.0, 0.0, 1750.0, 3450.0})
    {
        AddBox(FVector(X, 0, RoofHeight), FVector(136, 2 * HalfWidth, 2), Beam);
        for (const double Y : {-1350.0, 1350.0})
        {
            AddBox(FVector(X, Y, RoofHeight - 1.0), FVector(80, 837, 2), Diffuser);
            URectLightComponent* Light = NewObject<URectLightComponent>(this);
            AddInstanceComponent(Light);
            Light->SetupAttachment(GetRootComponent());
            Light->SetRelativeLocationAndRotation(FVector(X, Y, RoofHeight - 95.0), FRotator(-90, 0, 0));
            Light->SetSourceWidth(820.0f);
            Light->SetSourceHeight(66.0f);
            Light->SetAttenuationRadius(4800.0f);
            Light->SetIntensity(106000.0f);
            Light->SetCastShadows(FMath::Abs(X) == 1750.0);
            Light->RegisterComponent();
        }
    }
}

void APaddleArena::BuildGoal(double Side, const FLinearColor& Accent)
{
    constexpr double PostWidth = 84.0;
    const double Mouth = Side * HalfLength;
    const double Back = Side * (HalfLength + GoalDepth);
    const double PocketCenter = (Mouth + Back) * 0.5;
    const double FullWidth = (GoalHalfWidth + PostWidth) * 2.0;
    const FLinearColor Pocket = FMath::Lerp(Slate, Accent, 0.045f);
    const FLinearColor NetLine = FMath::Lerp(Slate, Accent, 0.45f);

    AddBox(FVector(Mouth, 0, GoalHeight + PostWidth * 0.5), FVector(153, FullWidth, PostWidth),
        Accent, FRotator::ZeroRotator, true);
    AddBox(FVector(Mouth, 0, (GoalHeight + PostWidth + WallHeight) * 0.5),
        FVector(WallThickness, FullWidth, WallHeight - GoalHeight - PostWidth), Slate, FRotator::ZeroRotator, true);
    AddBox(FVector(Mouth, 0, WallHeight + 8), FVector(WallThickness + 16, FullWidth, 16), Accent);
    const double FaceX = Mouth - Side * (WallThickness * 0.5 + 6);
    AddBox(FVector(FaceX, 0, 1400), FVector(10, FullWidth, 1050), Slate * 0.28f);
    AddBox(FVector(FaceX - Side * 8, 0, 1400), FVector(12, 410, 410), Accent, FRotator(0, 0, 45));
    AddBox(FVector(FaceX - Side * 16, 0, 1400), FVector(12, 292, 292), Slate * 0.4f, FRotator(0, 0, 45));
    AddBox(FVector(FaceX - Side * 24, 0, 1400), FVector(12, 108, 108), Chalk, FRotator(0, 0, 45));
    AddBox(FVector(PocketCenter, 0, 1.5), FVector(GoalDepth, 2 * GoalHalfWidth, 3), Pocket);
    AddBox(FVector(Mouth, 0, 3.5), FVector(20, 2 * GoalHalfWidth, 2), Accent);
    AddBox(FVector(PocketCenter, 0, GoalHeight + 21), FVector(GoalDepth, FullWidth, 42),
        Pocket, FRotator::ZeroRotator, true);
    AddBox(FVector(Back, 0, GoalHeight * 0.5), FVector(54, FullWidth, GoalHeight),
        Pocket, FRotator::ZeroRotator, true);

    for (const double End : {-1.0, 1.0})
    {
        const double PostY = End * (GoalHalfWidth + PostWidth * 0.5);
        for (int32 Line = 0; Line < 3; ++Line)
        {
            const double Width = Line == 1 ? 600 : 430;
            AddBox(FVector(FaceX - Side * 9, End * (GoalHalfWidth - 30 - Width * 0.5), 1400 + (Line - 1) * 90),
                FVector(10, Width, 28), Accent);
        }
        AddBox(FVector(Mouth, PostY, GoalHeight * 0.5), FVector(153, PostWidth, GoalHeight),
            Accent, FRotator::ZeroRotator, true);
        AddBox(FVector(PocketCenter, PostY, GoalHeight * 0.5), FVector(GoalDepth, PostWidth * 0.75, GoalHeight),
            Pocket, FRotator::ZeroRotator, true);
    }
    const double NetX = Back - Side * 39.0;
    for (int32 Line = -7; Line <= 7; ++Line)
    {
        AddBox(FVector(NetX, Line * (GoalHalfWidth / 8.0), GoalHeight * 0.5), FVector(5, 9, GoalHeight), NetLine);
    }
    for (int32 Line = 1; Line < 5; ++Line)
    {
        AddBox(FVector(NetX, 0, Line * (GoalHeight / 5.0)), FVector(5, 2 * GoalHalfWidth, 9), NetLine);
    }
}

UStaticMeshComponent* APaddleArena::AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
    const FRotator& Rotation, bool bSolid)
{
    UStaticMeshComponent* Box = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Box);
    Box->SetupAttachment(GetRootComponent());
    Box->SetMobility(EComponentMobility::Static);
    Box->SetStaticMesh(CubeMesh);
    Box->SetRelativeLocationAndRotation(Center, Rotation);
    Box->SetRelativeScale3D(Size / 100.0);
    Box->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(false);
    Box->SetCastShadow(bSolid);
    PaddleVisuals::SetColor(*Box, ColorMaterial, Color);
    Box->RegisterComponent();
    return Box;
}

void APaddleArena::AddStrip(const FVector2D& From, const FVector2D& To, double Height, double Width,
    double Thickness, const FLinearColor& Color, bool bSolid, double Overlap)
{
    const FVector2D Center = (From + To) * 0.5;
    const FVector2D Delta = To - From;
    const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
    AddBox(FVector(Center.X, Center.Y, Height), FVector(Delta.Size() + Overlap, Width, Thickness),
        Color, FRotator(0, Yaw, 0), bSolid);
}

#include "PaddleBall.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Chaos/ContactModification.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "PaddleArena.h"
#include "PaddleCar.h"
#include "PaddleLan.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddlePhysics.h"
#include "PaddleRumble.h"
#include "PaddleSkins.h"
#include "PaddleVisuals.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "UObject/ConstructorHelpers.h"

const float APaddleBall::LinearDamping = static_cast<float>((1.0 - FMath::Pow(1.0 - Drag, PaddlePhysics::StepSeconds)) / PaddlePhysics::StepSeconds);

APaddleBall::APaddleBall()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Body = CreateDefaultSubobject<USphereComponent>(TEXT("BallBody"));
    SetRootComponent(Body);
    Body->InitSphereRadius(Radius);
    Body->SetCollisionProfileName(TEXT("PhysicsActor"));
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Body->SetCollisionObjectType(ECC_PhysicsBody);
    Body->SetCollisionResponseToAllChannels(ECR_Block);
    Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Body->SetGenerateOverlapEvents(false);
    Body->BodyInstance.bUseCCD = true;
    Body->SetLinearDamping(LinearDamping);
    Body->SetAngularDamping(0.0f);
    Body->SetSimulatePhysics(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    SphereMesh = Sphere.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();
    FadeMaterial = PaddleVisuals::FindFadeMaterial();

    // Not a primitive, so it can never weld to the ball or change its mass.
    SkinRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SkinRoot"));
    SkinRoot->SetupAttachment(Body);
}

void APaddleBall::BeginPlay()
{
    Super::BeginPlay();

    UPhysicalMaterial* Surface = NewObject<UPhysicalMaterial>(this);
    // Against the court, the reference takes the lower friction and the higher restitution.
    Surface->Friction = static_cast<float>(Friction);
    Surface->bOverrideFrictionCombineMode = true;
    Surface->FrictionCombineMode = EFrictionCombineMode::Min;
    Surface->Restitution = static_cast<float>(Restitution);
    Surface->bOverrideRestitutionCombineMode = true;
    Surface->RestitutionCombineMode = EFrictionCombineMode::Max;
    Body->SetPhysMaterialOverride(Surface);
    Body->SetMassOverrideInKg(NAME_None, PaddlePhysics::BallMassKg, true);
    // The limit itself is applied after the solve; this only stops a runaway inside it.
    PaddlePhysics::SetSpeedLimit(Body->BodyInstance, PaddlePhysics::BallLimit * 2.0);
    PaddlePhysics::NeverSleep(Body->BodyInstance);

    // Height marker: a fixed footprint ring, two outer arcs that spread with height and a fixed notch
    // at normal carry height. All three lie flat on the surface below the ball. The meshes have no
    // collision, so they never reach physics or the camera.
    PaddleVisuals::FMesh Empty;
    Empty.AddFace(FVector::ZeroVector, FVector::ForwardVector, FVector::ForwardVector + FVector::RightVector, FVector::RightVector);
    GroundRing = PaddleVisuals::AddMesh(*this, Empty, ColorMaterial, FLinearColor(0.66f, 0.94f, 1.0f));
    HeightArcs = PaddleVisuals::AddMesh(*this, Empty, ColorMaterial, FLinearColor(1.0f, 0.72f, 0.04f));
    HeightNotch = PaddleVisuals::AddMesh(*this, Empty, ColorMaterial, FLinearColor(1.0f, 0.12f, 0.45f));
    for (UProceduralMeshComponent* Part : {GroundRing.Get(), HeightArcs.Get(), HeightNotch.Get()})
    {
        Part->SetAbsolute(true, true, true);
        Part->SetVisibility(false);
        Part->SetCollisionResponseToAllChannels(ECR_Ignore);
    }
    GoalTint = PaddleVisuals::AddMesh(*this, Empty, FadeMaterial, FLinearColor::Transparent);
    GoalTint->SetAbsolute(true, true, true);
    GoalTint->SetVisibility(false);
    GoalTint->SetCollisionResponseToAllChannels(ECR_Ignore);
    GoalTint->SetCastShadow(false);
    if (GetNetMode() != NM_DedicatedServer)
        Bursts.Build(*this, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PaddleLeague/Styles/Match/M_HitBurst.M_HitBurst")));
    // A guest who joins later has no use for the hits before that.
    for (int32 Slot = 0; Slot < HitSlots; ++Slot) SeenSerials[Slot] = Hits[Slot].Serial;
    SurfaceField.Init(0.0f, MarkerAngles * MarkerRadii);
    RebuildHeightMarker(SpreadForHeight(CarryHeight()));

    // The active style skins the ball. Without the game mode (another level), use the Classic look.
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (const APaddleCourtStyle* Style = Game ? Game->GetStyle() : nullptr)
    {
        Style->SkinBall(*this);
    }
    else
    {
        ApplySkin(PaddleSkins::ClassicBall({ColorMaterial, nullptr, nullptr, nullptr, nullptr, SphereMesh}));
    }
}

void APaddleBall::ApplySkin(const FPaddleBallSkin& Skin)
{
    TArray<USceneComponent*> Previous;
    SkinRoot->GetChildrenComponents(true, Previous);
    for (USceneComponent* Part : Previous) Part->DestroyComponent();
    if (Skin.Build) Skin.Build(*this, *SkinRoot);
    InlayMaterial.Reset();
    for (USceneComponent* Child : SkinRoot->GetAttachChildren())
    {
        if (UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
            Part && Part->ComponentHasTag(TEXT("TouchInlays")))
        {
            InlayMaterial = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
            InlayColor = FLinearColor::Black;
            UpdateInlays();
            break;
        }
    }
    // The marker keeps its meshes and only takes the skin's colours.
    PaddleVisuals::SetColor(*GroundRing, ColorMaterial, Skin.MarkerRing);
    PaddleVisuals::SetColor(*HeightArcs, ColorMaterial, Skin.MarkerArcs);
    PaddleVisuals::SetColor(*HeightNotch, ColorMaterial, Skin.MarkerNotch);
}

namespace
{
    // The marker's bands, in cm beyond the ball's radius. The ring marks the footprint, the arcs sit just
    // outside it and the notch ticks cross the arc band. Two thirds of the bands drawn for the earlier 137 cm
    // ball, so the marker keeps its proportions on the native 91.25 cm ball.
    constexpr double RingInner = 12.7;
    constexpr double RingOuter = 18.0;
    constexpr double ArcInner = 20.7;
    constexpr double ArcOuter = 35.3;
    constexpr double NotchInner = 16.7;
    constexpr double NotchOuter = 43.3;
    constexpr double NotchHalfWidth = 1.6;   // degrees
    constexpr double MarkerLift = 7.0;       // cm above the surface, along its normal
    constexpr double SpreadMin = 4.0;        // degrees at ground level
    constexpr double SpreadMax = 88.0;       // degrees at the roof; the two arcs nearly close into a circle
    constexpr double LinearRange = 100.0;    // cm covered by the detailed part of the scale
    constexpr double FarScale = 400.0;       // cm, how quickly the compressed part of the scale saturates
    constexpr double SpreadQuantum = 0.25;   // degrees, redraw granularity
}

double APaddleBall::CarryHeight()
{
    return APaddleCar::RideHeight + APaddleCar::RoofHeight;
}

double APaddleBall::SpreadForHeight(double Height)
{
    const double H = FMath::Max(Height, 0.0);
    const double Scale = H <= LinearRange
        ? 0.5 * H / LinearRange
        : 0.5 + 0.5 * (1.0 - FMath::Exp(-(H - LinearRange) / FarScale));
    return SpreadMin + (SpreadMax - SpreadMin) * Scale;
}

APaddleBall::FHeightCue APaddleBall::MeasureHeightCue() const
{
    FHeightCue Cue;
    Cue.Center = SkinRoot->GetComponentLocation();
    // Only the fixed court counts. Cars, the ball and scenery have other object types or no collision.
    FHitResult Ground;
    if (GetWorld()->LineTraceSingleByObjectType(Ground, Cue.Center, Cue.Center - FVector(0, 0, 3300),
        FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PaddleBallMarker), false, this)))
    {
        Cue.bValid = true;
        Cue.Height = FMath::Max(0.0, (Cue.Center.Z - Ground.ImpactPoint.Z) - Radius);
        Cue.Spread = SpreadForHeight(Cue.Height);
        Cue.Footprint = Ground.ImpactPoint;
        Cue.Normal = Ground.ImpactNormal;
    }
    return Cue;
}

bool APaddleBall::IsHeightMarkerVisible() const
{
    return GroundRing && GroundRing->IsVisible() && HeightArcs->IsVisible() && HeightNotch->IsVisible();
}

void APaddleBall::GetHeightMarkerMeshes(TArray<UProceduralMeshComponent*>& OutMeshes) const
{
    OutMeshes = {GroundRing.Get(), HeightArcs.Get(), HeightNotch.Get()};
}

double APaddleBall::SurfaceOffset(double MarkerRadius, double Angle) const
{
    if (!bMarkerCurved) return 0.0;
    const double Turn = FMath::Frac(Angle / (2.0 * UE_PI)) * MarkerAngles;
    const double Around = Turn < 0.0 ? Turn + MarkerAngles : Turn;
    const int32 A0 = FMath::FloorToInt(Around) % MarkerAngles;
    const int32 A1 = (A0 + 1) % MarkerAngles;
    const double AlongAngle = Around - FMath::FloorToInt(Around);
    const double Along = FMath::Clamp(MarkerRadius - Radius, MarkerSampleRadii[0], MarkerSampleRadii[MarkerRadii - 1]);
    int32 R0 = 0;
    while (R0 < MarkerRadii - 2 && Along > MarkerSampleRadii[R0 + 1]) ++R0;
    const double AlongRadius = (Along - MarkerSampleRadii[R0]) / (MarkerSampleRadii[R0 + 1] - MarkerSampleRadii[R0]);
    auto At = [this](int32 Radial, int32 Column) { return double(SurfaceField[Radial * MarkerAngles + Column]); };
    return FMath::Lerp(FMath::Lerp(At(R0, A0), At(R0, A1), AlongAngle),
        FMath::Lerp(At(R0 + 1, A0), At(R0 + 1, A1), AlongAngle), AlongRadius);
}

void APaddleBall::SampleSurface(const FVector& Origin, const FVector& Normal, const FVector& Axis)
{
    const FVector Side = FVector::CrossProduct(Normal, Axis);
    MarkerUp = FVector(Axis.Z, Side.Z, Normal.Z);
    const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PaddleBallMarker), false, this);
    // Where a vertical line through each point of the marker plane meets the court, as a height above that
    // point. Projecting straight down is how a decal sits on a bank. Going outward, a column that finds
    // nothing, or jumps up more than a bank can climb in one step (the wall face), keeps the last value.
    constexpr double MaxStep = 150.0;
    for (int32 Around = 0; Around < MarkerAngles; ++Around)
    {
        const double Angle = Around * 2.0 * UE_PI / MarkerAngles;
        double Drop = 26.0;
        for (int32 Radial = 0; Radial < MarkerRadii; ++Radial)
        {
            const double Reach = Radius + MarkerSampleRadii[Radial];
            const FVector Column = Origin + (Axis * FMath::Cos(Angle) + Side * FMath::Sin(Angle)) * Reach;
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByObjectType(Hit, Column + FVector(0, 0, 500), Column - FVector(0, 0, 700), Objects, Query))
            {
                const double Found = FMath::Clamp(Hit.ImpactPoint.Z - Column.Z, -600.0, 500.0);
                if (Radial == 0 || FMath::Abs(Found - Drop) <= MaxStep) Drop = Found;
            }
            SurfaceField[Radial * MarkerAngles + Around] = Drop;
        }
    }
}

void APaddleBall::RebuildHeightMarker(double Spread)
{
    PaddleVisuals::FMesh Ring;
    PaddleVisuals::FMesh Arcs;
    PaddleVisuals::FMesh Notch;
    auto Point = [this](double Inner, double Angle)
    {
        const double Reach = Radius + Inner;
        return FVector(FMath::Cos(Angle) * Reach, FMath::Sin(Angle) * Reach, MarkerLift) + MarkerUp * SurfaceOffset(Reach, Angle);
    };
    auto Band = [&Point](PaddleVisuals::FMesh& Mesh, double Inner, double Outer, double From, double To, int32 Steps)
    {
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            const double A = FMath::Lerp(From, To, double(Step) / Steps);
            const double B = FMath::Lerp(From, To, double(Step + 1) / Steps);
            Mesh.AddFace(Point(Inner, A), Point(Outer, A), Point(Outer, B), Point(Inner, B));
        }
    };
    Band(Ring, RingInner, RingOuter, 0.0, 2.0 * UE_PI, 56);
    const double Half = FMath::DegreesToRadians(Spread);
    const APlayerController* Local = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    const auto* Driver = Local ? Cast<APaddleCar>(Local->GetPawn()) : nullptr;
    const double Carry = Driver ? Driver->BodyRideHeight() + Driver->BodyExtent().Z : CarryHeight();
    const double NotchAngle = FMath::DegreesToRadians(SpreadForHeight(Carry));
    const double TickHalf = FMath::DegreesToRadians(NotchHalfWidth);
    for (const double Middle : {0.0, double(UE_PI)})
    {
        Band(Arcs, ArcInner, ArcOuter, Middle - Half, Middle + Half, FMath::Max(2, FMath::CeilToInt(Spread / 1.25)));
        for (const double Sign : {-1.0, 1.0})
        {
            Band(Notch, NotchInner, NotchOuter, Middle + Sign * NotchAngle - TickHalf, Middle + Sign * NotchAngle + TickHalf, 1);
        }
    }
    Ring.WriteTo(*GroundRing, false);
    Arcs.WriteTo(*HeightArcs, false);
    Notch.WriteTo(*HeightNotch, false);
    bMarkerBuilt = true;
}

void APaddleBall::UpdateInlays()
{
    UMaterialInstanceDynamic* Material = InlayMaterial.Get();
    if (!Material) return;
    const FLinearColor Hue = LastTouchTime < 0.0 ? FLinearColor(0.42f, 0.58f, 0.65f)
        : bOrangeTouch ? FLinearColor(1.0f, 0.15f, 0.012f) : FLinearColor(0.008f, 0.35f, 1.0f);
    const float Flash = FlashTime < 0.0 ? 0.0f
        : FMath::Clamp(1.0 - (GetWorld()->GetTimeSeconds() - FlashTime) / PaddleHitFeel::SeamLife(FlashStrength), 0.0, 1.0);
    const float Peak = 2.6 * PaddleHitFeel::SeamFlash(FlashStrength);
    const FLinearColor Color = Hue * (1.0f + Peak * Flash * Flash);
    if (!Color.Equals(InlayColor))
    {
        Material->SetVectorParameterValue(TEXT("Color"), Color);
        InlayColor = Color;
    }
}

double APaddleBall::GoalTintDepth(const FVector& Center, EPaddleMap Map)
{
    // How deep the ball reaches past the goal plane, from 0 to its whole diameter. Only inside a goal mouth, so a ball
    // beside the goal on a displaced-goal map stays plain. A full diameter is exactly the scoring rule.
    const double Depth = FMath::Abs(Center.X) + Radius - APaddleArena::GoalLine;
    if (Depth <= 0.) return 0.;
    const FPaddleGoal Goal = APaddleArena::GoalAt(Map, Center.Y);
    if (FMath::Abs(Center.Y - Goal.CenterY) > Goal.HalfWidth || Center.Z < Goal.Base
        || Center.Z > Goal.Base + APaddleArena::GoalHeight) return 0.;
    return FMath::Min(Depth, 2. * Radius);
}

void APaddleBall::UpdateGoalTint()
{
    if (!TintArena.IsValid())
        for (TActorIterator<APaddleArena> It(GetWorld()); It; ++It) TintArena = *It;
    const FVector Center = SkinRoot->GetComponentLocation();
    const EPaddleMap Map = TintArena.IsValid() ? TintArena->GetMap() : EPaddleMap::Standard;
    const double Depth = IsHidden() ? 0. : GoalTintDepth(Center, Map);
    GoalTint->SetVisibility(Depth > 0.);
    if (Depth <= 0.)
    {
        TintDepth = 0.;
        return;
    }
    GoalTint->SetWorldLocationAndRotation(Center, FQuat::Identity);
    const int32 Side = Center.X > 0. ? 1 : -1;
    if (Side != TintSide)
    {
        // The goal at +X is orange's: blue scores there.
        PaddleVisuals::SetColor(*GoalTint, FadeMaterial, Side > 0 ? FLinearColor(1.f, .15f, .012f, .68f)
            : FLinearColor(.008f, .35f, 1.f, .68f));
        TintSide = Side;
        TintDepth = -1.;
    }
    if (Depth == TintDepth || (FMath::Abs(Depth - TintDepth) < .5 && Depth < 2. * Radius)) return;
    TintDepth = Depth;
    // A spherical cap just outside the skin, around the axis into the goal, cut where the plane crosses the ball.
    constexpr double Shell = Radius * 1.025;
    const double Edge = FMath::Acos(FMath::Clamp(1. - Depth / Radius, -1., 1.));
    constexpr int32 Rings = 12, Segments = 40;
    const auto Point = [Side](double Polar, double Around)
    {
        return Shell * FVector(Side * FMath::Cos(Polar), FMath::Sin(Polar) * FMath::Cos(Around), FMath::Sin(Polar) * FMath::Sin(Around));
    };
    PaddleVisuals::FMesh Cap;
    for (int32 Ring = 0; Ring < Rings; ++Ring)
    {
        const double A = Edge * Ring / Rings, B = Edge * (Ring + 1) / Rings;
        for (int32 Step = 0; Step < Segments; ++Step)
        {
            const double C = UE_TWO_PI * Step / Segments, D = UE_TWO_PI * (Step + 1) / Segments;
            // Wind outward on either side of the court.
            if (Side > 0) Cap.AddFace(Point(A, C), Point(B, C), Point(B, D), Point(A, D));
            else Cap.AddFace(Point(A, D), Point(B, D), Point(B, C), Point(A, C));
        }
    }
    Cap.WriteTo(*GoalTint, false);
}

void APaddleBall::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority())
    {
        if (auto* Lan = GetWorld()->GetGameState<APaddleLanState>(); Lan && Lan->Ball == this)
            Lan->PresentPrediction(DeltaSeconds);
    }
    if (bShowPending && FVector::DistSquared(GetActorLocation(), ShowTarget) < FMath::Square(30.0))
    {
        // Moved inside the step: show it once the smoothed position is there, not on its way across the court.
        bShowPending = false;
        SetActorHiddenInGame(false);
    }
    UpdateHits(DeltaSeconds);
    UpdateInlays();
    UpdateGoalTint();
    FHeightCue Cue = MeasureHeightCue();
    for (UProceduralMeshComponent* Part : {GroundRing.Get(), HeightArcs.Get(), HeightNotch.Get()})
    {
        Part->SetVisibility(Cue.bValid);
    }
    if (!Cue.bValid)
    {
        ShownCue = Cue;
        return;
    }

    // The arcs sit to the left and right of the view, so the car and ball never cover both.
    // This only turns the marker about the surface normal: the reading doesn't depend on the camera.
    FVector Right = FVector::RightVector;
    if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
    {
        if (Player->PlayerCameraManager)
        {
            Right = FRotationMatrix(Player->PlayerCameraManager->GetCameraCacheView().Rotation).GetUnitAxis(EAxis::Y);
        }
    }
    const FVector Projected = FVector::VectorPlaneProject(Right, Cue.Normal);
    if (Projected.SizeSquared() > 0.04) MarkerAxis = Projected.GetSafeNormal();

    // Over a bank the surface leaves the tangent plane, so follow it with samples out to the notch ticks.
    // Eight probes at the outer edge tell a flat floor from a curve that starts under the marker's rim.
    bool bCurved = Cue.Normal.Z < 0.999;
    if (!bCurved)
    {
        const FVector Side = FVector::CrossProduct(Cue.Normal, MarkerAxis);
        for (int32 Probe = 0; Probe < 8 && !bCurved; ++Probe)
        {
            const double Angle = Probe * UE_PI / 4.0;
            const FVector Column = Cue.Footprint + (MarkerAxis * FMath::Cos(Angle) + Side * FMath::Sin(Angle)) * (Radius + NotchOuter);
            FHitResult Hit;
            bCurved = !GetWorld()->LineTraceSingleByObjectType(Hit, Column + FVector(0, 0, 400), Column - FVector(0, 0, 500),
                FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PaddleBallMarker), false, this))
                || FMath::Abs(Hit.ImpactPoint.Z - Cue.Footprint.Z) > 0.5;
        }
    }
    const double Wanted = SpreadForHeight(Cue.Height);
    const bool bSpreadChanged = FMath::Abs(Wanted - ShownCue.Spread) >= SpreadQuantum || !ShownCue.bValid;
    bool bRebuilt = true;
    if (bCurved)
    {
        bMarkerCurved = true;
        SampleSurface(Cue.Footprint, Cue.Normal, MarkerAxis);
        RebuildHeightMarker(Wanted);
    }
    else if (bMarkerCurved || bSpreadChanged)
    {
        bMarkerCurved = false;
        RebuildHeightMarker(Wanted);
    }
    else
    {
        bRebuilt = false;
    }
    Cue.Spread = bRebuilt ? Wanted : ShownCue.Spread;
    ShownCue = Cue;

    const FRotator Facing = FRotationMatrix::MakeFromZX(Cue.Normal, MarkerAxis).Rotator();
    for (UProceduralMeshComponent* Part : {GroundRing.Get(), HeightArcs.Get(), HeightNotch.Get()})
    {
        Part->SetWorldLocationAndRotation(Cue.Footprint, Facing);
    }
}

void APaddleBall::ClearTouches()
{
    ContactSeat = INDEX_NONE;
    LastCarHit = -1.0;
    LastTouchTime = -1.0;
    LastTouchCar.Reset();
    FlashTime = -1.0;
    for (FPaddleHitGate& Gate : Gates) Gate.Reset();
    PredictedHit = {};
    Bursts.Clear();
    UpdateInlays();
    LastCarHitStep = -1.0;
    LastBounceStep = -1.0;
    LastTouchStep = -1.0;
    bHasExpectedVelocity = false;
    PendingPush = FVector::ZeroVector;
    LastPush = FVector::ZeroVector;
    LastPinch = Steps - 100;
    PinchSpeed = 0.;
    PushTurns.Reset();
}

void APaddleBall::ResetInStep(const FVector& Location)
{
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    if (!Ball) return;
    ClearTouches();
    Pending = {};
    PaddlePhysics::Teleport(*Ball, FTransform(Location));
    if (!IsHidden())
    {
        SetActorHiddenInGame(true);
        bShowPending = true;
        ShowTarget = Location;
    }
}

void APaddleBall::ResetTo(const FVector& Location)
{
    ClearTouches();
    if (bShowPending)
    {
        bShowPending = false;
        SetActorHiddenInGame(false);
    }
    SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Pending.Teleport(Location, GetWorld()->GetTimeSeconds());
    Body->WakeAllRigidBodies();
}

double APaddleBall::PushScale(double RelativeSpeed)
{
    static constexpr PaddlePhysics::FCurvePoint Curve[] = {{0, 0.65}, {500, 0.65}, {2300, 0.55}, {4600, 0.30}};
    return PaddlePhysics::Curve(Curve, RelativeSpeed);
}

namespace
{
    // RocketSim c2baacb btBoxShape::setSafeMargin rounds the corners
    // inside the box by 10% of its smallest half extent.
    struct FBumperContact
    {
        FVector Toward;
        FQuat Rotation;
        FVector Normal;
        FVector Arm;
        double Gap;

        FBumperContact(const FVector& BallCenter, const FVector& BoxCenter, const FQuat& Turn)
            : Toward(BallCenter - BoxCenter - Turn.RotateVector(APaddleCar::MassOffset())), Rotation(Turn)
        {
            constexpr double Margin = APaddleCar::RoofHeight * 0.1;
            const FVector Core = FVector(APaddleCar::HalfLength, APaddleCar::HalfWidth, APaddleCar::RoofHeight) - FVector(Margin);
            const FVector Local = Turn.UnrotateVector(BallCenter - BoxCenter);
            const FVector Closest = Local.BoundToBox(-Core, Core);
            const FVector Delta = Local - Closest;
            Normal = Turn.RotateVector(Delta.GetSafeNormal());
            Arm = Turn.RotateVector(Closest - APaddleCar::MassOffset()) + Normal * Margin;
            Gap = Delta.Size() - Margin - APaddleBall::Radius;
        }
    };

    // The pair is already touching in Chaos. Sample both the bounce and the extra
    // push at the same pose. Prefer the start pose if Bullet would have accepted
    // it, otherwise use the pose that first brought the shapes together.
    FBumperContact BumperContact(Chaos::FContactPairModifier& Pair, int32 BallIndex,
        const PaddlePhysics::FBody& Ball, const PaddlePhysics::FBody& Car)
    {
        const FBumperContact Start(Ball.X(), Car.X(), Car.R());
        // btCollisionDispatcher takes 2% of the smaller motion disc. Here that
        // is the ball, with RocketSim's extra 0.08 Bullet units (4 cm) in
        // btCollisionShape::getBoundingSphere, not in the collision radius.
        constexpr double ContactDistance = .02 * (APaddleBall::Radius + 4.);
        if (Start.Gap <= ContactDistance) return Start;
        return FBumperContact(Pair.GetParticlePosition(BallIndex), Pair.GetParticlePosition(1 - BallIndex),
            Pair.GetParticleRotation(1 - BallIndex));
    }

    // Keep pinches, bounces and bumps in the joint Chaos solve. A ball
    // resting or rolling on the floor can leave that surface on this step.
    bool IsolatedHit(Chaos::FCollisionContactModifier& Modifier, Chaos::FGeometryParticleHandle* Ball,
        Chaos::FGeometryParticleHandle* Car, const FVector& Normal, const FVector& BallVelocity)
    {
        for (auto* Particle : {Ball, Car})
        {
            for (Chaos::FContactPairModifier& Other : Modifier.GetContacts(Particle))
            {
                if (Other.GetIsProbe() || !Other.GetNumContacts()) continue;
                const auto* Obstacle = Other.GetOtherParticle(Particle);
                if (Obstacle == Car || Obstacle == Ball) continue;
                const int32 Index = Other.GetDeepestContactIndex();
                if (Other.GetSeparation(Index) > APaddleBall::PushTouchGap) continue;
                if (Particle == Car || !Obstacle || Obstacle->ObjectState() != Chaos::EObjectStateType::Static) return false;
                const FVector Support = Other.GetWorldNormal(Index) * (Other.GetParticlePair()[0] == Ball ? 1. : -1.);
                if (Support.Z < .99 || Support.Dot(Normal) <= 0. ||
                    BallVelocity.Dot(Support) < PaddlePhysics::GravityZ * PaddlePhysics::StepSeconds) return false;
            }
        }
        return true;
    }

    // One inelastic normal and one friction direction along the incoming slip,
    // as in RocketSim's Bullet sequential impulse solver. Include the car's
    // rotational response in both rows and their cross term.
    FVector ImpactImpulse(const FBumperContact& Impact, const PaddlePhysics::FBody& Ball,
        const PaddlePhysics::FBody& Car)
    {
        const FVector N = Impact.Normal;
        const FVector R = -N * APaddleBall::Radius;
        const FVector Relative = PaddlePhysics::PointVelocity(Ball, R) - PaddlePhysics::PointVelocity(Car, Impact.Arm);
        const double Closing = -Relative.Dot(N);
        if (Closing <= 0.) return FVector::ZeroVector;
        // Bullet compares squared slip in its own units to float epsilon.
        // Below that threshold even gravity integration noise can select a
        // new friction axis, so use the same stable perpendicular as Bullet.
        constexpr double SlipToleranceSquared = 50. * 50. * FLT_EPSILON;
        const FVector Lateral = Relative + N * Closing;
        const FVector T = Lateral.SizeSquared() > SlipToleranceSquared ? Lateral.GetSafeNormal()
            : (FMath::Abs(N.Z) > FMath::Sqrt(.5) ? FVector(0., -N.Z, N.Y) : FVector(-N.Y, N.X, 0.)).GetSafeNormal();
        const double NormalInvMass = Ball.InvM() + PaddlePhysics::InverseMassAlong(Car, Impact.Arm, N);
        const double TangentInvMass = PaddlePhysics::InverseMassAlong(Ball, R, T) + PaddlePhysics::InverseMassAlong(Car, Impact.Arm, T);
        const double Coupling = FVector::CrossProduct(Impact.Arm, N).Dot(
            PaddlePhysics::InvInertiaTimes(Car, FVector::CrossProduct(Impact.Arm, T)));
        // Each row changes the other through the car inertia. Accumulate and
        // clamp the impulses just as Bullet does over ten iterations.
        const double Slide = Relative.Dot(T);
        double Normal = 0., Tangent = 0.;
        for (int32 Iteration = 0; Iteration < 10; ++Iteration)
        {
            Normal = FMath::Max(0., (Closing - Coupling * Tangent) / NormalInvMass);
            const double Limit = APaddleBall::CarContactFriction * Normal;
            Tangent = FMath::Clamp((-Slide - Coupling * Normal) / TangentInvMass, -Limit, Limit);
        }
        return Normal * N + Tangent * T;
    }

    void ResolveHit(Chaos::FContactPairModifier& Pair, int32 BallIndex, const FBumperContact& Impact,
        const PaddlePhysics::FBody& Ball, const PaddlePhysics::FBody& Car, const FVector& Impulse)
    {
        const int32 CarIndex = 1 - BallIndex;
        const FVector BallSpin = Ball.W() + PaddlePhysics::InvInertiaTimes(Ball,
            FVector::CrossProduct(-Impact.Normal * APaddleBall::Radius, Impulse));
        const FVector CarSpin = Car.W() - PaddlePhysics::InvInertiaTimes(Car, FVector::CrossProduct(Impact.Arm, Impulse));

        // Keep separation independent of velocity. Push out only the actual
        // predicted overlap, along the shortest axis, weighted by inverse mass.
        const FVector Axis = Pair.GetWorldNormal(0) * (BallIndex == 0 ? 1. : -1.);
        const FVector Correction = Axis * (FMath::Max(0., -Pair.GetSeparation(0)) / (Ball.InvM() + Car.InvM()));
        Pair.ModifyParticlePosition(Pair.GetParticlePosition(BallIndex) + Correction * Ball.InvM(), true, BallIndex);
        Pair.ModifyParticlePosition(Pair.GetParticlePosition(CarIndex) - Correction * Car.InvM(), true, CarIndex);
        // This pair has its own impulse. Leaving it enabled would give it a
        // second kick from Chaos's position correction. Other contacts stay live.
        Pair.Disable();

        Pair.ModifyParticleVelocity(FVector(Ball.V()) + Impulse * Ball.InvM(), BallIndex);
        Pair.ModifyParticleVelocity(FVector(Car.V()) - Impulse * Car.InvM(), CarIndex);
        Pair.ModifyParticleAngularVelocity(BallSpin, BallIndex);
        Pair.ModifyParticleAngularVelocity(CarSpin, CarIndex);
    }
}

void APaddleBall::ModifyCarContacts(Chaos::FCollisionContactModifier& Modifier, TArrayView<APaddleCar* const> Cars)
{
    Chaos::FGeometryParticleHandle* BallHandle = Pending.IsReady() ? PaddlePhysics::StepHandle(Body->BodyInstance) : nullptr;
    const PaddlePhysics::FBody* Ball = BallHandle ? PaddlePhysics::StepBody(Body->BodyInstance) : nullptr;
    if (!Ball) return;
    // Capture simultaneous compressive contacts before Chaos solves each
    // pair separately. The normal points from the obstacle into the ball.
    struct FSupport
    {
        FVector Normal, Velocity;
        double MassRatio;
        bool bCar;
    };
    TArray<FSupport,TInlineAllocator<6>> Supports;
    for (Chaos::FContactPairModifier& Pair : Modifier.GetContacts(BallHandle))
    {
        if (Pair.GetIsProbe()) continue;
        const Chaos::FGeometryParticleHandle* Other = Pair.GetOtherParticle(BallHandle);
        const APaddleCar* Hitter = nullptr;
        int32 Seat = INDEX_NONE;
        for (int32 I = 0; I < Cars.Num(); ++I)
        {
            const APaddleCar* Car = Cars[I];
            if (Car && !Car->IsOut() && Car->GetStepHandle() == Other)
            {
                Seat = I;
                Hitter = Car;
                break;
            }
        }
        const PaddlePhysics::FBody* CarBody = Hitter ? Hitter->GetStepBody() : nullptr;
        if (Steps > LastPinch + 6 && Pair.GetNumContacts() && Other &&
            (CarBody || Other->ObjectState() == Chaos::EObjectStateType::Static))
        {
            const int32 Index = Pair.GetDeepestContactIndex();
            if (Pair.GetSeparation(Index) <= PushTouchGap)
            {
                Chaos::FVec3 A,B;
                Pair.GetWorldContactLocations(Index,A,B);
                const FVector Point = (FVector(A)+FVector(B))*.5;
                FVector Normal = Pair.GetWorldNormal(Index);
                if (Normal.Dot(PaddlePhysics::MassCenter(*Ball)-Point)<0.) Normal = -Normal;
                const FVector Arm = CarBody ? Point-PaddlePhysics::MassCenter(*CarBody) : FVector::ZeroVector;
                Supports.Add({Normal, CarBody ? PaddlePhysics::PointVelocity(*CarBody,Arm) : FVector::ZeroVector,
                    CarBody ? PaddlePhysics::BallMassKg*PaddlePhysics::InverseMassAlong(*CarBody,Arm,Normal) : 0.,
                    CarBody != nullptr});
            }
        }
        if (!CarBody) continue;
        Pair.ModifyRestitution(CarContactRestitution);
        Pair.ModifyStaticFriction(CarContactFriction);
        Pair.ModifyDynamicFriction(CarContactFriction);

        if (Pair.GetNumContacts() <= 0) continue;
        const int32 Deepest = Pair.GetDeepestContactIndex();
        // Chaos finds contacts at the bodies' predicted end-of-step poses, before its solve: one that is still apart
        // there doesn't touch this step, and pushing for it would spend the push a step before the impact. One that
        // meets touches now, and the velocities here are still the impact's, as in the reference.
        if (Pair.GetSeparation(Deepest) > PushTouchGap) continue;
        FVector Toward = PaddlePhysics::MassCenter(*Ball) - PaddlePhysics::MassCenter(*CarBody);
        const FVector Relative = FVector(Ball->V()) - FVector(CarBody->V());
        const double Closing = -Relative.Dot(Toward.GetSafeNormal());
        if (Closing > ContactSpeed || (Closing == ContactSpeed && Seat < ContactSeat))
        {
            ContactSpeed = Closing;
            ContactSeat = Seat;
            IncomingVelocity = Ball->V();
        }
        FPushTurn* Turn = PushTurns.FindByPredicate([Hitter](const FPushTurn& Entry) { return Entry.Car == Hitter; });
        if (!Turn)
        {
            Turn = &PushTurns.AddDefaulted_GetRef();
            Turn->Car = Hitter;
            Turn->Step = Steps - 3;
        }
        // Once a car has pushed, the next step can't push again.
        if (Steps <= Turn->Step + 1) continue;
        // Sustained contact uses every other turn. Keep those touches on the
        // normal Chaos path, including carries and the instant after a flick.
        const bool bNewImpact = Steps > Turn->Step + 2;
        Turn->Step = Steps;
        const double Speed = FMath::Min(Relative.Size(), PushMaxSpeed);
        if (Speed <= 0.0) continue;
        FVector Forward = FQuat(CarBody->R()).GetForwardVector();
        if (bNewImpact && !Hitter->IsBike() && !Hitter->FormStep && Pair.GetNumContacts() == 1)
        {
            const int32 BallIndex = Pair.GetParticlePair()[0] == BallHandle ? 0 : 1;
            const FBumperContact Impact = BumperContact(Pair, BallIndex, *Ball, *CarBody);
            const FVector Impulse = ImpactImpulse(Impact, *Ball, *CarBody);
            if (!Impulse.IsNearlyZero() && IsolatedHit(Modifier, BallHandle, Hitter->GetStepHandle(), Impact.Normal, Ball->V()))
            {
                Toward = Impact.Toward;
                Forward = Impact.Rotation.GetForwardVector();
                ResolveHit(Pair, BallIndex, Impact, *Ball, *CarBody, Impulse);
            }
        }
        FVector Direction = (Toward * FVector(1.0, 1.0, PushHeightScale)).GetSafeNormal();
        Direction = (Direction - Forward * (Direction.Dot(Forward) * (1.0 - PushForwardScale))).GetSafeNormal();
        LastPush = Direction * (Speed * PushScale(Speed));
        PendingPush += LastPush;
    }

    // Solve the two normal constraints together. A single bumper impact,
    // a roof carry, and a head-on deadlock have no squeeze or escape path.
    // Keep only the outgoing tangent component lost to the high tyre friction.
    const FVector Velocity(Ball->V());
    for (int32 I=0; I<Supports.Num(); ++I)
    for (int32 J=I+1; J<Supports.Num(); ++J)
    {
        const auto& A = Supports[I];
        const auto& B = Supports[J];
        if (!A.bCar && !B.bCar) continue;
        const double Dot = A.Normal.Dot(B.Normal);
        if (Dot > -.6 || Dot < -.998) continue;
        const double Closing = (A.Velocity-B.Velocity).Dot((A.Normal-B.Normal).GetSafeNormal());
        if (Closing < 850.) continue;
        const double IntoA = (A.Velocity-Velocity).Dot(A.Normal);
        const double IntoB = (B.Velocity-Velocity).Dot(B.Normal);
        const double D = (1.+A.MassRatio)*(1.+B.MassRatio)-Dot*Dot;
        const double ImpulseA = ((1.+B.MassRatio)*IntoA-Dot*IntoB)/D;
        const double ImpulseB = ((1.+A.MassRatio)*IntoB-Dot*IntoA)/D;
        if (ImpulseA <= 0. || ImpulseB <= 0.) continue;
        const FVector Escape = (!A.bCar ? B.Normal-A.Normal*Dot :
            !B.bCar ? A.Normal-B.Normal*Dot : A.Normal+B.Normal).GetSafeNormal();
        const FVector Out = Velocity + (1.+Restitution)*(ImpulseA*A.Normal+ImpulseB*B.Normal);
        const double Target = Out.Dot(Escape);
        if (Target <= PinchSpeed) continue;
        PinchSpeed = Target;
        PinchDirection = Escape;
    }
}

void APaddleBall::FinishStep()
{
    PaddlePhysics::FBody* Ball = GetStepBody();
    FVector Exit = Ball ? FVector(Ball->V()) : FVector::ZeroVector;
    if (PinchSpeed > 0.)
    {
        Exit += PinchDirection * FMath::Max(0., PinchSpeed-Exit.Dot(PinchDirection));
        LastPinch = Steps;
        PinchSpeed = 0.;
    }
    Exit += PendingPush;
    PendingPush = FVector::ZeroVector;
    if (!Ball) return;
    Ball->SetV(Exit.GetClampedToMaxSize(PaddlePhysics::BallLimit));
    Ball->SetW(FVector(Ball->W()).GetClampedToMaxSize(PaddlePhysics::BallMaxSpin));
}

void APaddleBall::BeginStep(double SimTime, TArrayView<APaddleCar* const> Cars)
{
    ContactSeat = INDEX_NONE;
    ContactSpeed = 0.;
    ++Steps;
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    if (!Ball) return;
    StepTime = SimTime;
    const FVector Center = Ball->X();
    // The velocity change the last step made that gravity doesn't explain is the contact impulse with the extra
    // hit push, the same quantity a hit event reports.
    const FVector Impulse = bHasExpectedVelocity ? FVector(Ball->V()) - ExpectedVelocity : FVector::ZeroVector;
    bHasExpectedVelocity = false;
    const FVector Velocity = Ball->V();

    const APaddleCar* Hitter = nullptr;
    FVector HitNormal = FVector::ZeroVector;
    double Closest = Radius + 4.0;
    for (const APaddleCar* Car : Cars)
    {
        const PaddlePhysics::FBody* CarBody = Car && !Car->IsOut() ? Car->GetStepBody() : nullptr;
        if (!CarBody) continue;
        const FTransform CarPose = PaddlePhysics::Pose(*CarBody);
        FVector Normal;
        const double Distance = Car->DistanceToBody(CarPose, Center, Normal);
        if (Distance < Closest)
        {
            Closest = Distance;
            Hitter = Car;
            HitNormal = Normal;
        }
    }
    if (!Hitter)
    {
        // No car near: a firm velocity change is the ball bouncing off the floor, a wall or the ceiling.
        // Resting and rolling contacts change it by a few cm/s a step, far below this.
        if (Impulse.Size() > 250.0 && SimTime - LastBounceStep > 0.08)
        {
            LastBounceStep = SimTime;
            for (const APaddleCar* Car : Cars)
            {
                if (Car && !Car->IsBotDriver()) Car->PlayBounce(Impulse.Size(), Center);
            }
        }
        return;
    }

    LastTouchCar = Hitter;
    bOrangeTouch = Hitter->IsOrange();
    LastTouchTime = GetWorld()->GetTimeSeconds();
    LastTouchStep = SimTime;

    const double Change = FMath::Abs(Impulse.Dot(HitNormal));
    NoteHit(*Hitter, Cars.IndexOfByKey(Hitter), Change, Center, HitNormal, SimTime);
    if (Change < 100.0 || SimTime - LastCarHitStep < 0.10)
    {
        return;
    }
    LastCarHitStep = SimTime;
    LastCarHit = GetWorld()->GetTimeSeconds();
    Hitter->PlayContact(Change, Center);
    LastHitVelocity = Velocity;
}

PaddlePhysics::FBody* APaddleBall::GetStepBody() const
{
    return Pending.IsReady() ? PaddlePhysics::StepBody(Body->BodyInstance) : nullptr;
}

void APaddleBall::ApplyPendingMove()
{
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    // A launch is not a contact, so do not compare against the velocity expected before it.
    if (Ball && Pending.Apply(*Ball))
    {
        bHasExpectedVelocity = false;
        PendingPush = FVector::ZeroVector;
    }
}

void APaddleBall::Launch(const FVector& Velocity)
{
    Pending.Launch(Velocity);
}

void APaddleBall::EndStep(double DeltaSeconds)
{
    const PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    if (!Ball) return;
    ExpectedVelocity = FVector(Ball->V()) + FVector(0, 0, PaddlePhysics::GravityZ) * DeltaSeconds;
    bHasExpectedVelocity = true;
}

void APaddleBall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(APaddleBall, Hits);
}

// From inside the step, and only looking: the host lists its hits for everyone, a guest predicts its own.
void APaddleBall::NoteHit(const APaddleCar& Hitter, int32 Seat, double Change, const FVector& Center, const FVector& Normal, double SimTime)
{
    const double Strength = PaddleHitFeel::Strength(Change);
    if (bMuteHits || Strength <= 0. || Seat < 0 || Seat >= HitSlots) return;
    const auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (!HasAuthority() && (!Lan || Seat != Lan->LocalSeat())) return;
    if (!Gates[Seat].Accept(SimTime, Strength)) return;

    FPaddleHit Hit;
    Hit.Seat = uint8(Seat);
    Hit.bOrange = Hitter.IsOrange();
    Hit.SetStrength(Strength);
    Hit.Point = Center - Normal * Radius;
    Hit.Normal = Normal;
    if (!HasAuthority())
    {
        if (Ledger.Predict(Hitter.BotInput().Sequence, Strength))
        {
            Hit.Serial = Hitter.BotInput().Sequence;
            PredictedHit = Hit;
        }
        return;
    }
    if (Lan) Hit.Step = Lan->LatestFrame().Step;
    else if (const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Hit.Step = Game->ReplayStep();
    if (++LastSerial == 0) ++LastSerial;
    Hit.Serial = LastSerial;
    Hits[LastSerial % HitSlots] = Hit;
}

void APaddleBall::ShowHit(const FPaddleHit& Hit)
{
    ++HitsShown;
    LastShown = Hit;
    const double Now = GetWorld()->GetTimeSeconds();
    Bursts.Show(Hit);
    FlashTime = Now;
    FlashStrength = Hit.Strength();
    const auto* Local = GetWorld()->GetFirstPlayerController();
    const auto* Mine = Local ? Cast<APaddleCar>(Local->GetPawn()) : nullptr;
    if (!Mine) return;
    if (const double Crowd = PaddleHitFeel::CrowdLevel(Hit.Strength()); Crowd > 0. && Now - LastCrowd >= PaddleHitFeel::CrowdGap)
    {
        LastCrowd = Now;
        Mine->PlayCrowd(Crowd);
    }
    const auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (Hit.Seat == (Lan ? Lan->LocalSeat() : 0)) UPaddleRumble::BallHit(*Mine, Hit.Strength());
}

void APaddleBall::UpdateHits(float DeltaSeconds)
{
    // The live ball keeps moving, unseen, behind a goal replay. Its hits must not show over the replayed ones.
    const bool bReplay = ReplayFrame == GFrameCounter && ReplayFrame != 0;
    if (bReplay != bReplayingHits)
    {
        if (!bReplay) Bursts.Clear();
        bReplayingHits = bReplay;
    }
    if (PredictedHit.Serial || PredictedHit.Power)
    {
        if (!bReplay) ShowHit(PredictedHit);
        PredictedHit = {};
    }
    const auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    const int32 Mine = HasAuthority() || !Lan ? INDEX_NONE : Lan->LocalSeat();
    bool bNew = false;
    // A guest's own hits go first, so another car's hit in the same packet cannot claim their prediction.
    for (int32 Pass = 0; Pass < HitSlots * 2; ++Pass)
    {
        const int32 Slot = Pass % HitSlots;
        const FPaddleHit& Hit = Hits[Slot];
        if (!Hit.Serial || Hit.Serial == SeenSerials[Slot] || (Pass < HitSlots && Hit.Seat != Mine)) continue;
        SeenSerials[Slot] = Hit.Serial;
        bNew = true;
        ++HitsSeen;
        // A new match counts its steps from the start. Hits of the last one must not turn up in its replays.
        const FPaddleHit& Previous = Recent[(NextRecent + UE_ARRAY_COUNT(Recent) - 1) % UE_ARRAY_COUNT(Recent)];
        if (Previous.Serial && int32(Hit.Step - Previous.Step) < -PaddlePhysics::StepsPerSecond)
            for (FPaddleHit& Old : Recent) Old = {};
        Recent[NextRecent] = Hit;
        NextRecent = (NextRecent + 1) % UE_ARRAY_COUNT(Recent);
        bool bShow = !bReplay;
        if (Mine >= 0)
        {
            const int32 Later = int32(Hit.Step - Lan->LatestFrame().Step);
            // Which of this guest's inputs the host was using on that step. Inputs go out 60 times a second.
            const uint16 Input = uint16(Lan->LatestFrame().Cars[Mine].Sequence + FMath::DivideAndRoundNearest(Later, 2));
            bShow &= Hit.Seat == Mine ? Ledger.Confirm(Input, Hit.Strength()) : Ledger.ConfirmOther(Input);
            // After a long break in the connection the moment has passed.
            bShow &= Later > -PaddlePhysics::StepsFor(.5);
        }
        if (bShow) ShowHit(Hit);
    }
    if (bNew && HasAuthority()) ForceNetUpdate();
    Bursts.Advance(bReplay ? ReplaySeconds : DeltaSeconds, SkinRoot->GetComponentLocation());
}

void APaddleBall::ReplayHits(uint32 End, double Before)
{
    const bool bContinues = ReplayFrame + 1 == GFrameCounter && Before <= ReplayBefore;
    if (!bContinues)
    {
        Bursts.Clear();
        ReplayBefore = Before;
    }
    for (const FPaddleHit& Hit : Recent)
    {
        const double Ago = int32(End - Hit.Step);
        if (!Hit.Serial || Ago < Before || Ago >= ReplayBefore) continue;
        ++ReplayHitsShown;
        Bursts.Show(Hit);
    }
    ReplaySeconds = (ReplayBefore - Before) * PaddlePhysics::StepSeconds;
    ReplayBefore = Before;
    ReplayFrame = GFrameCounter;
}

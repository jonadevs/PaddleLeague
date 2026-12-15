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
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddlePhysics.h"
#include "PaddleSkins.h"
#include "PaddleVisuals.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "UObject/ConstructorHelpers.h"

APaddleBall::APaddleBall()
{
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
    Body->SetAngularDamping(0.10f);
    Body->SetSimulatePhysics(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    SphereMesh = Sphere.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();

    // Not a primitive, so it can never weld to the ball or change its mass.
    SkinRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SkinRoot"));
    SkinRoot->SetupAttachment(Body);
}

void APaddleBall::BeginPlay()
{
    Super::BeginPlay();

    UPhysicalMaterial* Surface = NewObject<UPhysicalMaterial>(this);
    Surface->Friction = 0.34f;
    Surface->Restitution = 0.57f;
    Surface->bOverrideRestitutionCombineMode = true;
    Surface->RestitutionCombineMode = EFrictionCombineMode::Max;
    Body->SetPhysMaterialOverride(Surface);
    Body->SetMassOverrideInKg(NAME_None, PaddlePhysics::BallMassKg, true);
    PaddlePhysics::SetSpeedLimit(Body->BodyInstance, PaddlePhysics::BallLimit);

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
    // outside it and the notch ticks cross the arc band.
    constexpr double RingInner = 19.0;
    constexpr double RingOuter = 27.0;
    constexpr double ArcInner = 31.0;
    constexpr double ArcOuter = 53.0;
    constexpr double NotchInner = 25.0;
    constexpr double NotchOuter = 65.0;
    constexpr double NotchHalfWidth = 1.6;   // degrees
    constexpr double MarkerLift = 7.0;       // cm above the surface, along its normal
    constexpr double SpreadMin = 4.0;        // degrees at ground level
    constexpr double SpreadMax = 88.0;       // degrees at the roof; the two arcs nearly close into a circle
    constexpr double LinearRange = 150.0;    // cm covered by the detailed part of the scale
    constexpr double FarScale = 600.0;       // cm, how quickly the compressed part of the scale saturates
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
    Cue.Center = GetActorLocation();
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
    const double NotchAngle = FMath::DegreesToRadians(SpreadForHeight(CarryHeight()));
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
        : FMath::Clamp(1.0 - (GetWorld()->GetTimeSeconds() - FlashTime) / 0.25, 0.0, 1.0);
    const FLinearColor Color = Hue * (1.0f + 2.0f * Flash * Flash);
    if (!Color.Equals(InlayColor))
    {
        Material->SetVectorParameterValue(TEXT("Color"), Color);
        InlayColor = Color;
    }
}

void APaddleBall::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bShowPending && FVector::DistSquared(GetActorLocation(), ShowTarget) < FMath::Square(30.0))
    {
        // Moved inside the step: show it once the smoothed position is there, not on its way across the court.
        bShowPending = false;
        SetActorHiddenInGame(false);
    }
    UpdateInlays();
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
    LastCarHit = -1.0;
    LastTouchTime = -1.0;
    LastTouchCar.Reset();
    FlashTime = -1.0;
    UpdateInlays();
    LastCarHitStep = -1.0;
    LastBounceStep = -1.0;
    LastTouchStep = -1.0;
    bHasExpectedVelocity = false;
    StepAcceleration = FVector::ZeroVector;
    PendingPush = FVector::ZeroVector;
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
    const double Speed = RelativeSpeed / PaddlePhysics::SpeedScale;
    if (Speed <= 500.0) return 0.65;
    if (Speed <= 2300.0) return FMath::Lerp(0.65, 0.55, (Speed - 500.0) / 1800.0);
    return FMath::Lerp(0.55, 0.30, FMath::Min(1.0, (Speed - 2300.0) / 2300.0));
}

void APaddleBall::ModifyCarContacts(Chaos::FCollisionContactModifier& Modifier, TArrayView<APaddleCar* const> Cars)
{
    Chaos::FGeometryParticleHandle* BallHandle = Pending.IsReady() ? PaddlePhysics::StepHandle(Body->BodyInstance) : nullptr;
    const PaddlePhysics::FBody* Ball = BallHandle ? PaddlePhysics::StepBody(Body->BodyInstance) : nullptr;
    if (!Ball) return;
    for (Chaos::FContactPairModifier& Pair : Modifier.GetContacts(BallHandle))
    {
        if (Pair.GetIsProbe()) continue;
        const Chaos::FGeometryParticleHandle* Other = Pair.GetOtherParticle(BallHandle);
        const APaddleCar* Hitter = nullptr;
        for (const APaddleCar* Car : Cars)
        {
            if (Car && !Car->IsOut() && Car->GetStepHandle() == Other) Hitter = Car;
        }
        const PaddlePhysics::FBody* CarBody = Hitter ? Hitter->GetStepBody() : nullptr;
        if (!CarBody) continue;
        Pair.ModifyRestitution(CarContactRestitution);
        Pair.ModifyStaticFriction(CarContactFriction);
        Pair.ModifyDynamicFriction(CarContactFriction);

        if (Pair.GetNumContacts() <= 0) continue;
        const int32 Deepest = Pair.GetDeepestContactIndex();
        if (Pair.GetSeparation(Deepest) > PushTouchGap) continue;
        FPushTurn* Turn = PushTurns.FindByPredicate([Hitter](const FPushTurn& Entry) { return Entry.Car == Hitter; });
        if (!Turn)
        {
            Turn = &PushTurns.AddDefaulted_GetRef();
            Turn->Car = Hitter;
            Turn->Step = Steps - 2;
        }
        if (Steps <= Turn->Step + 1) continue;

        // The poses the contact was found at, so both centres are from the same moment.
        const int32 BallIndex = Pair.GetParticlePair()[0] == BallHandle ? 0 : 1;
        const FTransform BallPose = Pair.GetShapeToWorld(BallIndex);
        const FTransform CarPose = Pair.GetShapeToWorld(1 - BallIndex);
        const FVector Toward = BallPose.GetLocation() - CarPose.TransformPosition(APaddleCar::MassOffset());
        const FVector Relative = FVector(Ball->V()) - FVector(CarBody->V());
        // The contact normal, turned to point from the car into the ball.
        Chaos::FVec3 Location0, Location1;
        Pair.GetWorldContactLocations(Deepest, Location0, Location1);
        const FVector OnBall = BallIndex == 0 ? FVector(Location0) : FVector(Location1);
        FVector Normal = Pair.GetWorldNormal(Deepest);
        if (Normal.Dot(BallPose.GetLocation() - OnBall) < 0.0) Normal = -Normal;
        if (-Relative.Dot(Normal) < PushMinApproach) continue;
        const double Speed = FMath::Min(Relative.Size(), PushMaxSpeed);
        const FVector Forward = CarPose.GetUnitAxis(EAxis::X);
        FVector Direction = (Toward * FVector(1.0, 1.0, PushHeightScale)).GetSafeNormal();
        Direction = (Direction - Forward * (Direction.Dot(Forward) * (1.0 - PushForwardScale))).GetSafeNormal();
        PendingPush += Direction * (Speed * PushScale(Speed));
        Turn->Step = Steps;
    }
}

void APaddleBall::BeginStep(double SimTime, TArrayView<APaddleCar* const> Cars)
{
    RoofCar = nullptr;
    ++Steps;
    const FVector Push = PendingPush;
    PendingPush = FVector::ZeroVector;
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    if (!Ball) return;
    StepTime = SimTime;
    const FVector Center = Ball->X();
    // The velocity change the last step made that gravity and our own pushes don't explain
    // is the contact impulse, the same quantity a hit event reports.
    const FVector Impulse = bHasExpectedVelocity ? FVector(Ball->V()) - ExpectedVelocity : FVector::ZeroVector;
    bHasExpectedVelocity = false;
    // The car's extra push from the last solve lands now, after the contact was solved without it.
    if (!Push.IsZero()) Ball->SetV((FVector(Ball->V()) + Push).GetClampedToMaxSize(PaddlePhysics::BallLimit));
    const FVector Velocity = Ball->V();

    const APaddleCar* Hitter = nullptr;
    const PaddlePhysics::FBody* HitterBody = nullptr;
    FTransform HitterPose;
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
            HitterBody = CarBody;
            HitterPose = CarPose;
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

    // The ball rests on a roof when it touches the top face or its rim, gravity holds it there and it
    // isn't bouncing. Only the nearest car can carry it, so a contested ball gets at most one push.
    const FVector CarUp = HitterPose.GetUnitAxis(EAxis::Z);
    const FVector ContactPoint = Center - HitNormal * Radius;
    const FVector PointVelocity = FVector(HitterBody->V())
        + FVector::CrossProduct(FVector(HitterBody->W()), ContactPoint - HitterPose.GetLocation());
    if (Closest < Radius + RoofContactGap && HitNormal.Dot(CarUp) > 0.5 && CarUp.Z > 0.5
        && FMath::Abs((Velocity - PointVelocity).Dot(HitNormal)) < 160.0)
    {
        RoofCar = Hitter;
    }

    LastTouchCar = Hitter;
    bOrangeTouch = Hitter->IsBotDriver();
    LastTouchTime = GetWorld()->GetTimeSeconds();
    LastTouchStep = SimTime;

    const double Change = FMath::Abs((Impulse + Push).Dot(HitNormal));
    if (Change < 100.0 || SimTime - LastCarHitStep < 0.10)
    {
        return;
    }
    LastCarHitStep = SimTime;
    LastCarHit = GetWorld()->GetTimeSeconds();
    if (Change >= 1100.0) FlashTime = LastCarHit;
    Hitter->PlayContact(Change);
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
    ExpectedVelocity = FVector(Ball->V()) + (StepAcceleration + FVector(0, 0, GetWorld()->GetGravityZ())) * DeltaSeconds;
    StepAcceleration = FVector::ZeroVector;
    bHasExpectedVelocity = true;
}

void APaddleBall::ApplyBallControl(const APaddleCar& Car, const FTransform& CarPose, const FVector& CarVelocity, bool bBoosting)
{
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    if (!Ball) return;
    const FVector Offset = FVector(Ball->X()) - CarPose.GetLocation();
    const FQuat CarRotation = CarPose.GetRotation();
    const FVector CarUp = CarRotation.GetUpVector();
    const FVector Local = CarRotation.UnrotateVector(Offset);
    const FVector LocalVelocity = CarRotation.UnrotateVector(FVector(Ball->V()) - CarVelocity);
    const double Speed = CarVelocity.Dot(CarRotation.GetForwardVector());
    // Let a short boost after a soft touch pop the ball over the bumper.
    // The car has to drive underneath the arc and match speed to keep it.
    if (bBoosting && LastTouchCar.Get() == &Car && StepTime - LastTouchStep < 0.35
        && CarUp.Z > 0.97 && Speed > 100 && Speed < 1000
        && FMath::Abs(Local.X - APaddleCar::HalfLength - Radius) < 48 && FMath::Abs(Local.Y) < 56
        && FMath::Abs(Local.Z + APaddleCar::RideHeight - Radius) < 16
        && FMath::Abs(LocalVelocity.Z) < 125 && LocalVelocity.SizeSquared2D() < FMath::Square(530.0))
    {
        const FVector Kick(347.0 - 0.075 * Speed - LocalVelocity.X, 0, 459.0 - LocalVelocity.Z);
        PaddlePhysics::AddVelocity(*Ball, CarRotation.RotateVector(Kick));
        return;
    }

    // Only while this car's roof supports the ball, and only once per step.
    if (RoofCar != &Car)
    {
        return;
    }
    RoofCar = nullptr;

    // Push away from the middle of the roof: nothing at the balance point, then growing with the
    // offset, so an uncorrected ball rolls off toward the nearest edge and the driver has to steer
    // and change speed to keep it. There is no pull back toward the middle and no damping.
    const FVector2D Offset2D(Local.X, Local.Y);
    const double Distance = Offset2D.Size();
    const double Strength = FMath::Min(RoofPushLimit,
        RoofSpread * Distance * FMath::SmoothStep(RoofDeadZone, 2.0 * RoofDeadZone, Distance));
    const FVector2D Direction = Strength > 0.0 ? Offset2D / Distance : FVector2D::ZeroVector;
    // A carried ball travels with the car, so its air drag must not slide it back along a roof the
    // car's motor keeps moving: give back the drag on the car's own speed, and a matched ball stays put.
    const FVector Carried = FVector::VectorPlaneProject(CarVelocity, CarUp) * LinearDamping;
    const FVector Push = CarRotation.RotateVector(FVector(Direction.X, Direction.Y, 0.0) * Strength) + Carried;
    PaddlePhysics::AddAcceleration(*Ball, Push);
    StepAcceleration += Push;
}

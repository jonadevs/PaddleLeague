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
#include "PaddleLan.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddlePhysics.h"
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
    ContactSeat = INDEX_NONE;
    LastCarHit = -1.0;
    LastTouchTime = -1.0;
    LastTouchCar.Reset();
    FlashTime = -1.0;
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
        const FVector Toward = PaddlePhysics::MassCenter(*Ball) - PaddlePhysics::MassCenter(*CarBody);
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
            Turn->Step = Steps - 2;
        }
        // Once a car has pushed, the next step can't push again.
        if (Steps <= Turn->Step + 1) continue;
        Turn->Step = Steps;
        const double Speed = FMath::Min(Relative.Size(), PushMaxSpeed);
        if (Speed <= 0.0) continue;
        const FVector Forward = FQuat(CarBody->R()).GetForwardVector();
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
    ExpectedVelocity = FVector(Ball->V()) + FVector(0, 0, PaddlePhysics::GravityZ) * DeltaSeconds;
    bHasExpectedVelocity = true;
}

#include "PaddleBall.h"

#include "Components/SphereComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PaddleCar.h"
#include "PaddlePhysics.h"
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
    Body->SetNotifyRigidBodyCollision(true);
    Body->SetLinearDamping(0.055f);
    Body->SetAngularDamping(0.10f);
    Body->SetSimulatePhysics(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    SphereMesh = Sphere.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();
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

    const FLinearColor Ivory = FLinearColor::FromSRGBColor(FColor(241, 238, 216));
    const FLinearColor Teal = FLinearColor::FromSRGBColor(FColor(10, 56, 70));
    const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(28, 42, 55));
    const FVector Scale(Radius / 50.0);
    PaddleVisuals::AddDecoration(*this, SphereMesh,
        FTransform(FRotator::ZeroRotator, FVector::ZeroVector, Scale), ColorMaterial, Ivory);

    const FVector Normals[] = {
        FVector::ForwardVector, -FVector::ForwardVector,
        FVector::RightVector, -FVector::RightVector,
        FVector::UpVector, -FVector::UpVector
    };
    constexpr int32 NormalCount = UE_ARRAY_COUNT(Normals);
    for (int32 Index = 0; Index < NormalCount; ++Index)
    {
        const FVector Normal = Normals[Index];
        PaddleVisuals::AddDecoration(*this, SphereMesh,
            FTransform(Normal.Rotation(), Normal * (Radius - 10.0), FVector(0.24, 0.80, 0.80)),
            ColorMaterial, Index < 4 ? Teal : Ink);
        PaddleVisuals::AddDecoration(*this, SphereMesh,
            FTransform(Normal.Rotation(), Normal * (Radius + 1.0), FVector(0.043, 0.25, 0.25)),
            ColorMaterial, FLinearColor(1.0f, 0.39f, 0.08f));
    }

    PaddleVisuals::FMesh Ring;
    PaddleVisuals::FMesh Seams;
    constexpr int32 Segments = 56;
    for (int32 Segment = 0; Segment < Segments; ++Segment)
    {
        const double Start = Segment * 2.0 * UE_PI / Segments;
        const double End = (Segment + 1) * 2.0 * UE_PI / Segments;
        const FVector A(FMath::Cos(Start), FMath::Sin(Start), 0);
        const FVector B(FMath::Cos(End), FMath::Sin(End), 0);
        Ring.AddFace(A * (Radius + 19.0), A * (Radius + 27.0), B * (Radius + 27.0), B * (Radius + 19.0));
        for (double Angle : {-45.0, 45.0})
        {
            const FQuat Tilt(FVector::RightVector, FMath::DegreesToRadians(Angle));
            const FVector Width(0, 0, 5);
            const double BandRadius = Radius + 0.6;
            Seams.AddFace(Tilt.RotateVector(A * BandRadius - Width), Tilt.RotateVector(B * BandRadius - Width),
                Tilt.RotateVector(B * BandRadius + Width), Tilt.RotateVector(A * BandRadius + Width));
        }
    }
    PaddleVisuals::AddMesh(*this, Seams, ColorMaterial, Ink);
    GroundRing = PaddleVisuals::AddMesh(*this, Ring, ColorMaterial, FLinearColor(0.66f, 0.94f, 1.0f));
    GroundRing->SetAbsolute(true, true, true);
    GroundRing->SetVisibility(false);
}

void APaddleBall::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    FHitResult Ground;
    const FVector Position = GetActorLocation();
    const bool bFound = GetWorld()->LineTraceSingleByObjectType(Ground, Position, Position - FVector(0, 0, 3300),
        FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PaddleBallMarker), false, this));
    GroundRing->SetVisibility(bFound);
    if (bFound)
    {
        // Lift the outer edges clear of the curved bank.
        const double Clearance = Ground.ImpactNormal.Z < 0.999 ? 26.0 : 6.0;
        GroundRing->SetWorldLocationAndRotation(Ground.ImpactPoint + Ground.ImpactNormal * Clearance,
            FRotationMatrix::MakeFromZ(Ground.ImpactNormal).Rotator());
    }
}

void APaddleBall::ResetTo(const FVector& Location)
{
    LastCarHit = -1.0;
    LastFloorHit = -1.0;
    LastTouchTime = -1.0;
    LastTouchCar.Reset();
    LastCarHitStep = -1.0;
    LastTouchStep = -1.0;
    bHasExpectedVelocity = false;
    StepAcceleration = FVector::ZeroVector;
    SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Pending.Teleport(Location, GetWorld()->GetTimeSeconds());
    Body->WakeAllRigidBodies();
}

bool APaddleBall::TouchedFloorSince(double Time) const
{
    // A rolling or sleeping ball may have no new impact event.
    return LastFloorHit >= Time || (GetActorLocation().Z <= Radius + 1.0 && GetVelocity().Z <= 1.0);
}

void APaddleBall::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
    bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
    // Car contacts are handled inside the fixed step (BeginStep). Only floor bounces are noted here.
    if (!Cast<APaddleCar>(Other) && OtherComp && OtherComp->GetCollisionObjectType() == ECC_WorldStatic
        && HitNormal.Z > 0.99 && HitLocation.Z < 6.0)
    {
        LastFloorHit = GetWorld()->GetTimeSeconds();
    }
}

void APaddleBall::BeginStep(double SimTime, TArrayView<APaddleCar* const> Cars)
{
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    if (!Ball) return;
    StepTime = SimTime;
    const FVector Center = Ball->X();
    const FVector Velocity = Ball->V();
    // The velocity change the last step made that gravity and our own pushes don't explain
    // is the contact impulse, the same quantity a hit event reports.
    const FVector Impulse = bHasExpectedVelocity ? Velocity - ExpectedVelocity : FVector::ZeroVector;
    bHasExpectedVelocity = false;

    const APaddleCar* Hitter = nullptr;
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
            HitterPose = CarPose;
            HitNormal = Normal;
        }
    }
    if (!Hitter) return;
    LastTouchCar = Hitter;
    LastTouchTime = GetWorld()->GetTimeSeconds();
    LastTouchStep = SimTime;

    const double Change = FMath::Abs(Impulse.Dot(HitNormal));
    if (Change < 100.0 || SimTime - LastCarHitStep < 0.10)
    {
        return;
    }
    LastCarHitStep = SimTime;
    LastCarHit = GetWorld()->GetTimeSeconds();
    Hitter->PlayContact(Change);

    // Give firm strikes more pace without affecting controlled first touches.
    const double Extra = 0.13 * FMath::SmoothStep(1100.0, 3200.0, Change);
    const FVector Outgoing = (Velocity * (1.0 + Extra)).GetClampedToMaxSize(PaddlePhysics::BallLimit);
    if (Extra > 0) Ball->SetV(Outgoing);

    // A rolling ball now meets the top edge of the shallow chassis. Redirect
    // grounded bumper contacts along the pitch, keeping their speed and azimuth.
    const FVector Offset = HitterPose.InverseTransformPositionNoScale(Center);
    if (!Hitter->IsDriving() || Offset.X < APaddleCar::HalfLength || FMath::Abs(Offset.Z + APaddleCar::RideHeight - Radius) > 24.0)
    {
        return;
    }
    const FVector Up = HitterPose.GetUnitAxis(EAxis::Z);
    const double Speed = Outgoing.Size();
    const double SquareHit = FMath::Abs(HitNormal.Dot(HitterPose.GetUnitAxis(EAxis::X)));
    const double Lift = FMath::Min(790.0, Change * 0.235) * FMath::SmoothStep(850.0, 2050.0, Change) * SquareHit;
    if (Lift < Speed && Outgoing.Dot(Up) >= 0.0)
    {
        const FVector Along = FVector::VectorPlaneProject(Outgoing, Up).GetSafeNormal();
        Ball->SetV(Along * FMath::Sqrt(Speed * Speed - Lift * Lift) + Up * Lift);
    }
}

PaddlePhysics::FBody* APaddleBall::GetStepBody() const
{
    return Pending.IsReady() ? PaddlePhysics::StepBody(Body->BodyInstance) : nullptr;
}

void APaddleBall::ApplyPendingMove()
{
    PaddlePhysics::FBody* Ball = PaddlePhysics::StepBody(Body->BodyInstance);
    // A launch is not a contact, so do not compare against the velocity expected before it.
    if (Ball && Pending.Apply(*Ball)) bHasExpectedVelocity = false;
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

void APaddleBall::ApplyBallControl(const APaddleCar& Car, const FTransform& CarPose, const FVector& CarVelocity,
    const FVector& CarSpin, bool bBoosting)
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

    const FVector LocalOffset = Local - FVector(-10, 0, APaddleCar::RoofHeight + Radius);
    const double Edge = FMath::Max(FMath::Abs(LocalOffset.X), FMath::Abs(LocalOffset.Y));
    if (Edge >= 82.0 || LocalOffset.Z < -13.0 || LocalOffset.Z > 19.0)
    {
        return;
    }

    if (FMath::Abs(LocalVelocity.Z) > 160.0 || LocalVelocity.SizeSquared2D() > FMath::Square(620.0))
    {
        return;
    }

    // A light correction in the plane of the roof leaves pickups, drops and hard hits to physics.
    const FVector Correction(-LocalOffset.X * 8.0 - LocalVelocity.X * 5.0,
        -LocalOffset.Y * 8.0 - LocalVelocity.Y * 5.0, 0.0);
    const double Grip = 1.0 - FMath::SmoothStep(35.0, 82.0, Edge);
    const double TurnRate = FMath::Abs(CarSpin.Dot(CarUp));
    const double Balance = 1.0 - FMath::SmoothStep(0.45, 1.65, TurnRate);
    const FVector Push = CarRotation.RotateVector(Correction.GetClampedToMaxSize(760.0) * (Grip * Balance));
    PaddlePhysics::AddAcceleration(*Ball, Push);
    StepAcceleration += Push;
}

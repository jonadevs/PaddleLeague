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
    Body->SetMassOverrideInKg(NAME_None, 42.0f, true);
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
    SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
    Body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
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
    const APaddleCar* Car = Cast<APaddleCar>(Other);
    const double Change = NormalImpulse.Size() / Body->GetMass();
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Car && OtherComp && OtherComp->GetCollisionObjectType() == ECC_WorldStatic
        && HitNormal.Z > 0.99 && HitLocation.Z < 6.0)
    {
        LastFloorHit = Now;
    }
    if (Car)
    {
        LastTouchCar = Car;
        LastTouchTime = Now;
    }
    if (!Car || Change < 100.0 || Now - LastCarHit < 0.10)
    {
        return;
    }
    LastCarHit = Now;
    Car->PlayContact(Change);

    // Give firm strikes more pace without affecting controlled first touches.
    const FVector Outgoing = Body->GetPhysicsLinearVelocity();
    const double Extra = 0.13 * FMath::SmoothStep(1100.0, 3200.0, Change);
    const FVector Velocity = (Outgoing * (1.0 + Extra)).GetClampedToMaxSize(PaddlePhysics::BallLimit);
    if (Extra > 0) Body->SetPhysicsLinearVelocity(Velocity);

    // The box nose is vertical. Redirect part of a strong bumper hit up the local
    // surface normal, preserving Chaos' outgoing speed, side angle and spin.
    const FVector Offset = Car->GetActorTransform().InverseTransformPosition(GetActorLocation());
    if (!Car->IsDriving() || Offset.X < APaddleCar::HalfLength || Offset.Z < 20.0 || Offset.Z > 95.0)
    {
        return;
    }
    const FVector Up = Car->GetActorUpVector();
    const double Speed = Velocity.Size();
    const double SquareHit = FMath::Abs(HitNormal.Dot(Car->GetActorForwardVector()));
    const double Lift = FMath::Min(790.0, Change * 0.235) * FMath::SmoothStep(850.0, 2050.0, Change) * SquareHit;
    if (Lift > 0.0 && Lift < Speed && Velocity.Dot(Up) < Lift)
    {
        const FVector Along = FVector::VectorPlaneProject(Velocity, Up).GetSafeNormal();
        Body->SetPhysicsLinearVelocity(Along * FMath::Sqrt(Speed * Speed - Lift * Lift) + Up * Lift);
    }
}

void APaddleBall::ApplyBallControl(const APaddleCar& Car, const FVector& CarVelocity, bool bBoosting)
{
    const FVector Offset = GetActorLocation() - Car.GetActorLocation();
    const FQuat CarRotation = Car.GetActorQuat();
    const FVector Local = CarRotation.UnrotateVector(Offset);
    const FVector LocalVelocity = CarRotation.UnrotateVector(Body->GetPhysicsLinearVelocity() - CarVelocity);
    const double Speed = CarVelocity.Dot(Car.GetActorForwardVector());
    // Let a short boost after a soft touch pop the ball over the bumper.
    // The car has to drive underneath the arc and match speed to keep it.
    if (bBoosting && LastTouchCar.Get() == &Car && GetWorld()->GetTimeSeconds() - LastTouchTime < 0.35
        && Car.GetActorUpVector().Z > 0.97 && Speed > 100 && Speed < 1000
        && FMath::Abs(Local.X - APaddleCar::HalfLength - Radius) < 38 && FMath::Abs(Local.Y) < 56
        && FMath::Abs(Local.Z + APaddleCar::RideHeight - Radius) < 16
        && FMath::Abs(LocalVelocity.Z) < 125 && LocalVelocity.SizeSquared2D() < FMath::Square(530.0))
    {
        const FVector Kick(318.0 - 0.075 * Speed - LocalVelocity.X, 0, 507.0 - LocalVelocity.Z);
        Body->AddImpulse(CarRotation.RotateVector(Kick), NAME_None, true);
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
    const FVector Spin = CastChecked<UPrimitiveComponent>(Car.GetRootComponent())->GetPhysicsAngularVelocityInRadians();
    const double TurnRate = FMath::Abs(Spin.Dot(Car.GetActorUpVector()));
    const double Balance = 1.0 - FMath::SmoothStep(0.45, 1.65, TurnRate);
    Body->AddForce(CarRotation.RotateVector(Correction.GetClampedToMaxSize(760.0) * (Grip * Balance)), NAME_None, true);
}

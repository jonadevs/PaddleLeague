#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddlePhysics.h"
#include "PaddleBall.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;
class USphereComponent;
class UStaticMesh;
class APaddleCar;

UCLASS()
class APaddleBall : public AActor
{
    GENERATED_BODY()

public:
    static constexpr double Radius = 121.0;

    APaddleBall();
    void ResetTo(const FVector& Location);
    double GetLastCarHitTime() const { return LastCarHit; }
    // Physics step clock time of the last firm car hit, for logic inside the step.
    double GetLastCarHitStep() const { return LastCarHitStep; }
    PaddlePhysics::FBody* GetStepBody() const;
    // Set the velocity from inside the next physics step, after any pending reset has arrived.
    void Launch(const FVector& Velocity);
    void ApplyPendingMove();
    bool IsSettling() const { return Pending.IsSettling(GetWorld()->GetTimeSeconds()); }
    bool TouchedFloorSince(double Time) const;
    bool HasKickoffTouch() const { return LastTouchTime >= 0.0; }
    // Called inside the fixed physics step with the car's step state.
    void ApplyBallControl(const APaddleCar& Car, const FTransform& CarPose, const FVector& CarVelocity,
        const FVector& CarSpin, bool bBoosting);
    // Car contact rules for one fixed physics step: BeginStep runs before the cars step, EndStep after.
    void BeginStep(double SimTime, TArrayView<APaddleCar* const> Cars);
    void EndStep(double DeltaSeconds);

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
        bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

private:
    double LastCarHit = -1.0;
    double LastFloorHit = -1.0;
    double LastTouchTime = -1.0;
    TWeakObjectPtr<const APaddleCar> LastTouchCar;
    // Physics step clock, for rules that must not depend on the frame rate.
    double StepTime = 0.0;
    double LastCarHitStep = -1.0;
    double LastTouchStep = -1.0;
    FVector ExpectedVelocity = FVector::ZeroVector;
    bool bHasExpectedVelocity = false;
    FVector StepAcceleration = FVector::ZeroVector;
    PaddlePhysics::FPendingMove Pending;

    UPROPERTY(VisibleAnywhere, Category = "Ball")
    TObjectPtr<USphereComponent> Body;

    UPROPERTY()
    TObjectPtr<UStaticMesh> SphereMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> GroundRing;
};

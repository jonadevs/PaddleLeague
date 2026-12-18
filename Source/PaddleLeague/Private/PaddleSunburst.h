#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "PaddleSunburst.generated.h"

class APaddleCar;
namespace PaddleBaseline { class FCapture; }

// One world-space particle pool and one translucent section per car.
UCLASS(Transient)
class UPaddleSunburstComponent final : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    explicit UPaddleSunburstComponent(const FObjectInitializer& Initializer);
    static UPaddleSunburstComponent* Create(APaddleCar& Car);
    void Reset();
    void SetBoost(bool bHeld) { bRequested = bHeld; }
    void Update(const APaddleCar& Car, double Dt, bool bHeld);
    virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleSunburstTest;
    friend class PaddleBaseline::FCapture;
#endif
    struct FFrame
    {
        FVector Centre, Forward, Right;
    };
    struct FParticle
    {
        FVector Start, Velocity, Curl;
        double Age, Lifetime, Seed;
        bool bSpark;
    };
    void Advance(const FTransform& Pose, const FVector& Velocity, double Rear, bool bGrounded, double Dt, bool bHeld);
    void Draw(const APaddleCar& Car);
    TArray<FVector> Positions;
    TArray<FVector2D> States, Styles;
    TArray<FParticle> Particles;
    TOptional<FFrame> Last;
    FRandomStream Random{811};
    double Heat = 0;
    double Clock = 0;
    double CurlTime = 0;
    double SparkTime = 0;
    bool bFiring = false;
    bool bRequested = false;
};

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "PaddleBoost.generated.h"

class APaddleCar;
class UStaticMeshComponent;
struct FPaddleCarLayout;

namespace PaddleBoost
{
    enum class EKind : uint8 { Sunburst, Riptide, StarNursery, Brushfire, TwinWraiths, Stock };
    struct FStyle
    {
        EKind Kind;
        FName Id;
        const TCHAR* Label;
        FColor Light;
        float Intensity;
    };

    TConstArrayView<FStyle> Styles();
    int32 Startup(FName Saved, bool bKestrel);
    const FStyle& Equipped(const UWorld* World, bool bKestrel);
    double Rear(const FPaddleCarLayout& Layout);
    void SetStockPlume(UStaticMeshComponent& Plume, int32 Index, const FPaddleCarLayout& VisualLayout, double Strength);
}
namespace PaddleBaseline { class FCapture; }

// One world-space particle pool and one translucent section per car.
UCLASS(Transient)
class UPaddleBoostComponent final : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    explicit UPaddleBoostComponent(const FObjectInitializer& Initializer);
    static UPaddleBoostComponent* Create(AActor& Owner, const PaddleBoost::FStyle& Style);
    void Preview(double Rear, bool bBike, double Dt, bool bHeld);
    PaddleBoost::EKind Kind() const { return Effect; }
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
        double Side;
    };
    void Advance(const FTransform& Pose, const FVector& Velocity, double Rear, bool bGrounded, double Dt, bool bHeld);
    void Draw();
    PaddleBoost::EKind Effect = PaddleBoost::EKind::Sunburst;
    double HeldTime = 0;
    bool bBike = false;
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

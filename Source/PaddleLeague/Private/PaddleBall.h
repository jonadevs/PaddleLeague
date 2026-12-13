#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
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
    bool TouchedFloorSince(double Time) const;
    bool HasKickoffTouch() const { return LastTouchTime >= 0.0; }
    void ApplyBallControl(const APaddleCar& Car, const FVector& CarVelocity, bool bBoosting);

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

    UPROPERTY(VisibleAnywhere, Category = "Ball")
    TObjectPtr<USphereComponent> Body;

    UPROPERTY()
    TObjectPtr<UStaticMesh> SphereMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> GroundRing;
};

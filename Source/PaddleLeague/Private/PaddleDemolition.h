#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleDemolition.generated.h"

class UProceduralMeshComponent;

// Independent of the wreck, which is hidden and parked below the court.
UCLASS(Transient)
class APaddleDemolition : public AActor
{
    GENERATED_BODY()

public:
    APaddleDemolition();
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> Burst;
    float Age = 0.f;
    void DrawBurst();
};

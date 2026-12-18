#pragma once

#include "CoreMinimal.h"
#include "PaddleArena.h"

class APaddleCourtStyle;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// Owned by one court. Component and material lifetimes belong to the actor
// and its fade patches. All animation is sampled from elapsed match time.
struct FPaddleGoalShow
{
    void Build(APaddleCourtStyle& Court, UMaterialInstanceDynamic* Panels, UMaterialInterface* Paint, UMaterialInterface* Glow);
    void AddLamp(double Side, const FPaddleGoal& Goal, UProceduralMeshComponent& Mesh, FLinearColor Rest);
    void AddNet(double Side, const FPaddleGoal& Goal, UProceduralMeshComponent& Mesh);
    void Tick(UWorld& World);

private:
    struct FSurface
    {
        double End;
        FPaddleGoal Opening;
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        FLinearColor Rest;
    };
    TArray<FSurface> Lamps, Nets;
    TWeakObjectPtr<UMaterialInstanceDynamic> Glass;
    TWeakObjectPtr<UProceduralMeshComponent> Needles, Stage, Fish, Fins;
    bool bPlaying = false;
    void Sample(double Age, const FVector& Crossing);
    friend class FPaddleGoalShowTest;
};

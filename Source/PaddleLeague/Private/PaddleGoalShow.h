#pragma once

#include "CoreMinimal.h"
#include "PaddleArena.h"
#include "PaddleStyle.h"

namespace PaddleVisuals { struct FMesh; }
class APaddleCourtStyle;
class USceneComponent;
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
    void SetSky(UMaterialInstanceDynamic& Sky);
    void SetAurora(UMaterialInstanceDynamic& Sky) { Aurora = &Sky; }
    void AddDish(USceneComponent& Pivot, FVector Axis, UMaterialInstanceDynamic& Beacon);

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
    struct FDish
    {
        TWeakObjectPtr<USceneComponent> Pivot;
        FVector Axis;
        TWeakObjectPtr<UMaterialInstanceDynamic> Beacon;
    };
    TArray<FDish> Dishes;
    TWeakObjectPtr<UMaterialInstanceDynamic> Eclipse;
    TWeakObjectPtr<UProceduralMeshComponent> Swell, Foam, Spray;
    struct FFire
    {
        TWeakObjectPtr<UProceduralMeshComponent> Mouth, Sparks;
        TWeakObjectPtr<class UPointLightComponent> Light;
    };
    TArray<FFire> Fires;
    static void Animate(UProceduralMeshComponent& Mesh, const PaddleVisuals::FMesh& Shape, FLinearColor Color);
    void BuildWave(APaddleCourtStyle& Court, UMaterialInterface* Glow);
    void BuildFires(APaddleCourtStyle& Court, UMaterialInterface* Glow);
    void UpdateWave(double T, double End, double EntryY, bool Active);
    void UpdateFires(double T, double End);
    void UpdateEclipse(double T, double End, FLinearColor Team);
    TWeakObjectPtr<UMaterialInstanceDynamic> Aurora;
    EPaddleVisualStyle Venue = EPaddleVisualStyle::Count;
    TMap<FColor,TWeakObjectPtr<UProceduralMeshComponent>> Scenery;
    void BuildScenery(APaddleCourtStyle& Court, UMaterialInterface* Paint, UMaterialInterface* Glow);
    void UpdateScenery(double T, double End, FLinearColor Team, bool Active);
    void Feature(double T, double End, FLinearColor Team, double EntryY, bool Active);
    bool bPlaying = false;
    bool bAccent = false, bFlyover = false;
    void Accent(double Time, float Amount, FLinearColor Color);
    void Sample(double Age, const FVector& Crossing);
    friend class FPaddleGoalShowTest;
};

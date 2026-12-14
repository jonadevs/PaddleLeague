#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleArena.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
namespace PaddleVisuals { struct FMesh; }

UCLASS(NotPlaceable)
class APaddleArena : public AActor
{
    GENERATED_BODY()

public:

    // Playable dimensions in cm at 1.5x, rounded to the design table.
    static constexpr double HalfLength = 7680.0;
    static constexpr double HalfWidth = 6144.0;
    static constexpr double GoalHalfWidth = 1339.0;
    static constexpr double GoalHeight = 964.0;
    static constexpr double GoalDepth = 1320.0;
    static constexpr double RoofHeight = 3066.0;
    static constexpr double CornerCut = 1728.0;
    static constexpr double BankRadius = 384.0;

    // Preserve the original kickoff layout as fractions of the pitch.
    static constexpr double LayoutX = HalfLength / 4500.0;
    static constexpr double LayoutY = HalfWidth / 3000.0;

    APaddleArena();
    void ResetBoostPads();
    void HideNearWalls(const FVector& Eye, TSet<FPrimitiveComponentId>& Hidden) const;
    // Boost pickups for one fixed physics step, timed on the physics clock.
    void StepBoostPads(double SimTime, TArrayView<class APaddleCar* const> Cars);

protected:
    void PostInitializeComponents() override;
    void Tick(float DeltaSeconds) override;

private:
    friend class FPaddleBoostTest;
    struct FBoostPad
    {
        FVector2D Position;
        UStaticMeshComponent* Indicator;
        bool bLarge;
        double ReadyAt = 0.0;
        bool bAvailable = true;
    };

    void BuildCourt();
    void BuildBoostPads();
    void BuildRoof();
    void BuildGoal(double Side, const FLinearColor& Accent);
    void AddWall(const FVector2D& A, const FVector2D& B, const FLinearColor& Accent);
    static void AddRamp(PaddleVisuals::FMesh& Mesh, const FVector2D& A, const FVector2D& B,
        const FVector2D& InsetA, const FVector2D& InsetB, bool bCeiling = false, double CeilingHeight = RoofHeight);
    UStaticMeshComponent* AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
        const FRotator& Rotation = FRotator::ZeroRotator, bool bSolid = false);
    void AddStrip(const FVector2D& From, const FVector2D& To, double Height, double Width,
        double Thickness, const FLinearColor& Color, bool bSolid = false, double Overlap = 0.0);

    struct FWallPanel
    {
        FPlane Plane;
        TArray<UPrimitiveComponent*> Parts;
    };
    TArray<FWallPanel> Panels;
    bool bBuildingPanel = false;
    TArray<FBoostPad> BoostPads;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleArena.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The court's collision and boost pads. Nothing here draws: every shape is a hidden collision component, and the
// active visual style (APaddleCourtStyle, see PaddleStyle.h) draws the court around it. The banks and goal curves
// keep their collision meshes here; the style draws identical copies (PaddleCourtGeometry).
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

    // The playable boundary is a cable enclosure. In the Classic look a solid indoor room stands this far beyond
    // it (cm), past anywhere the camera travels (the wall runs peak near 3.5 m outside at the default boom, 4.7 m
    // at the longest). The room's inner faces: side walls, end walls (beyond the goal backs), the diagonals
    // (|x| + |y|, which is sqrt 2 times the offset beyond the corner faces) and the roof.
    static constexpr double RecessDistance = 750.0;
    static constexpr double RecessHalfWidth = HalfWidth + RecessDistance;
    static constexpr double RecessHalfLength = HalfLength + GoalDepth + RecessDistance;
    static constexpr double RecessDiagonal = HalfLength + HalfWidth - CornerCut + 1.41421356237 * RecessDistance;
    static constexpr double RecessRoofHeight = RoofHeight + RecessDistance;
    // Distance from a point to the nearest inner face of the recessed room. Negative when outside it.
    static double RecessMargin(const FVector& Point);

    APaddleArena();
    void ResetBoostPads();
    // Boost pickups for one fixed physics step, timed on the physics clock.
    void StepBoostPads(double SimTime, TArrayView<class APaddleCar* const> Cars);
    // Pads in the order of PaddleCourtGeometry::BoostPadLayout. The style shows each pad's state.
    int32 NumBoostPads() const { return BoostPads.Num(); }
    bool IsPadAvailable(int32 Index) const { return BoostPads[Index].bAvailable; }

protected:
    void PostInitializeComponents() override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleBoostTest;
    friend class FPaddleStyleSwapTest;
#endif
    struct FBoostPad
    {
        FVector2D Position;
        bool bLarge;
        double ReadyAt = 0.0;
        bool bAvailable = true;
    };

    void BuildCourt();
    void BuildGoal(double Side);
    // Collision of a wall (invisible). The visible boundary is drawn by the style.
    void AddWallCollision(const FVector2D& A, const FVector2D& B);
    UStaticMeshComponent* AddCollisionBox(const FVector& Center, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator);
    void AddCollisionStrip(const FVector2D& From, const FVector2D& To, double Height, double Width, double Thickness, double Overlap);

    TArray<FBoostPad> BoostPads;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;
};

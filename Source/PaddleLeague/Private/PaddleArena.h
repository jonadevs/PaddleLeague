#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleMap.h"
#include "PaddleArena.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class APaddleCar;

// Cross section at the goal line, in world coordinates (cm).
struct FPaddleGoal
{
    double CenterY;
    double HalfWidth;
    double Base;
};

// The venue draws the permanent court. The arena also owns Reshuffle's temporary skate pieces,
// whose visible triangles and collision must change together across venue swaps.
UCLASS(NotPlaceable)
class APaddleArena : public AActor
{
    GENERATED_BODY()

public:

    // Playable dimensions in cm, at the reference's native size (RocketSim c2baacb, the standard soccar arena).
    static constexpr double HalfLength = 5120.0;
    static constexpr double HalfWidth = 4096.0;
    static constexpr double GoalHalfWidth = 892.755;
    static constexpr double SplitOffset = 1300.0;
    static constexpr double SplitHalfWidth = 500.0;
    static constexpr double GoalHeight = 642.775;
    static constexpr double GoalDepth = 880.0;
    static constexpr double RoofHeight = 2048.0;
    static constexpr double RaisedGoalBase = (RoofHeight - GoalHeight) * 0.5;
    static constexpr double CornerCut = 1152.0;
    static constexpr double BankRadius = 256.0;
    // A goal counts once the ball's centre is a radius past this line (the reference's score threshold).
    static constexpr double GoalLine = 5124.25;
    // The court's surface, as the reference's arena meshes have it. Cars and the ball bring their own.
    static constexpr double Friction = 0.6;
    static constexpr double Restitution = 0.3;

    // Floor marks are laid out as fractions of the pitch.
    static constexpr double LayoutX = HalfLength / 4500.0;
    static constexpr double LayoutY = HalfWidth / 3000.0;

    // The playable boundary is a cable enclosure. In the Classic look a solid indoor room stands this far beyond
    // it (cm), past anywhere the camera travels (the wall runs peak near 3.5 m outside at the default boom, 4.7 m
    // at the longest). The room's inner faces: side walls, end walls (beyond the goal backs), the diagonals
    // (|x| + |y|, which is sqrt 2 times the offset beyond the corner faces) and the roof.
    static constexpr double RecessDistance = 500.0;
    static constexpr double RecessHalfWidth = HalfWidth + RecessDistance;
    static constexpr double RecessHalfLength = HalfLength + GoalDepth + RecessDistance;
    static constexpr double RecessDiagonal = HalfLength + HalfWidth - CornerCut + 1.41421356237 * RecessDistance;
    static constexpr double RecessRoofHeight = RoofHeight + RecessDistance;
    // Distance from a point to the nearest inner face of the recessed room. Negative when outside it.
    static double RecessMargin(const FVector& Point);

    APaddleArena();
    static APaddleArena* Spawn(UWorld& World, EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Settings = {});
    // Between games, bind the visuals and fixed-step probes to the same arena.
    // A failed visual build leaves the previous court intact.
    static bool ApplyLayout(TObjectPtr<APaddleArena>& Active, class FPaddleCourtQuery& Query,
        EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Settings, TFunctionRef<bool(APaddleArena*)> BuildStyle);
    EPaddleMap GetMap() const { return Layout; }
    bool HasRaisedGoals() const { return Layout == EPaddleMap::RaisedGoals; }
    uint32 GetLayoutSeed() const { return LayoutSeed; }
    TConstArrayView<FSphere> GetBotObstacles() const { return BotObstacles; }
    const FPaddleParkSettings& GetParkSettings() const { return ParkSettings; }
    void RefreshObstacles(uint32 Seed, FPaddleCourtQuery& Query, const FPaddleParkSettings& Settings);
    static FPaddleGoal GoalAt(EPaddleMap Map, double Y)
    {
        if (Map == EPaddleMap::SplitGoals)
            return {Y < 0 ? -SplitOffset : SplitOffset, SplitHalfWidth, 0.};
        return {0., GoalHalfWidth, Map == EPaddleMap::RaisedGoals ? RaisedGoalBase : 0.};
    }
    void ResetBoostPads();
    // Boost pickups for one fixed physics step, timed on the physics clock. As the reference: a car whose centre of
    // mass is inside a pad's cylinder takes it; a car that touched the pad on the step before only needs its box
    // to overlap the pad's (smaller) box.
    void StepBoostPads(double SimTime, TArrayView<class APaddleCar* const> Cars);
    // Pads in the order of PaddleCourtGeometry::BoostPadLayout. The style shows each pad's state.
    int32 NumBoostPads() const { return BoostPads.Num(); }
    bool IsPadAvailable(int32 Index) const { return BoostPads[Index].bAvailable; }

protected:
    void PostInitializeComponents() override;

private:
    friend class APaddleLanState;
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
        const APaddleCar* LockedCar = nullptr;
    };

    void BuildCourt();
    void BuildGoal(double Side, const FPaddleGoal& Goal);
    // Collision of a wall (invisible). The visible boundary is drawn by the style.
    void AddWallCollision(const FVector2D& A, const FVector2D& B);
    UStaticMeshComponent* AddCollisionBox(const FVector& Center, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator);
    void AddCollisionStrip(const FVector2D& From, const FVector2D& To, double Height, double Width, double Thickness, double Overlap);

    EPaddleMap Layout = EPaddleMap::Standard;
    uint32 LayoutSeed = 0;
    FPaddleParkSettings ParkSettings;
    void BuildObstacles();
    TArray<FSphere> BotObstacles;
    UPROPERTY()
    TObjectPtr<class UProceduralMeshComponent> Obstacles;
    TArray<FBoostPad> BoostPads;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<class UPhysicalMaterial> Surface;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleSightFade.h"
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

    // A half plane A * u + B * v <= C of a flat region, used to clip cable panels and floor shapes.
    struct FHalfPlane
    {
        double A = 0.0;
        double B = 0.0;
        double C = 0.0;
    };

    APaddleArena();
    void ResetBoostPads();
    // Walls, goals and ceiling fade locally where they block the camera. See PaddleSightFade.h.
    FPaddleSightFade& GetSightFade() { return SightFade; }
    const FPaddleSightFade& GetSightFade() const { return SightFade; }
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
    // The recessed indoor room beyond the cables: walls with their gallery, roof, lights and the apron floor.
    void BuildRecess();
    // Collision of a wall (invisible). The visible boundary is the cable wall and the recessed wall.
    void AddWallCollision(const FVector2D& A, const FVector2D& B);
    static void AddRamp(PaddleVisuals::FMesh& Mesh, const FVector2D& A, const FVector2D& B,
        const FVector2D& InsetA, const FVector2D& InsetB, bool bCeiling = false, double CeilingHeight = RoofHeight);
    UStaticMeshComponent* AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
        const FRotator& Rotation = FRotator::ZeroRotator, bool bSolid = false, bool bVisible = true);
    void AddStrip(const FVector2D& From, const FVector2D& To, double Height, double Width,
        double Thickness, const FLinearColor& Color, bool bSolid = false, double Overlap = 0.0, bool bVisible = true);

    // Cable panels. A panel is a flat lattice of strands with supports, split into small patches that fade
    // separately (PaddleSightFade.h). Panel coordinates run along U and V from Origin; the lattice is
    // laid out in these coordinates, so it continues across patches. Each patch is one procedural mesh with a
    // section for strands, posts and rails: a few draw calls per patch instead of a component per strand.
    struct FCableSpec
    {
        FVector Origin = FVector::ZeroVector;
        FVector U = FVector::ForwardVector;
        FVector V = FVector::UpVector;
        TArray<double> UCuts;
        TArray<double> VCuts;
        // Optional convex region the panel is clipped to, in panel coordinates.
        TArray<FHalfPlane> Region;
        FLinearColor Rail = FLinearColor::White;
        // Strand spacing, width and depth (cm). Wider and sparser where the weave is seen at a distance.
        double Pitch = 140.0;
        double StrandWidth = 10.0;
        double StrandDepth = 5.0;
        double PostWidth = 18.0;
        double PostDepth = 24.0;
        double RailWidth = 12.0;
        double RailDepth = 18.0;
        bool bEndPost = false;
        bool bTopRail = false;
    };
    void AddCablePanel(const FCableSpec& Spec);
    // A bright line along a bank at mid curve and distance marks across it.
    static void AddBankLine(PaddleVisuals::FMesh& Line, PaddleVisuals::FMesh& Ticks, const FVector2D& P, const FVector2D& Q,
        const FVector2D& InsetP, const FVector2D& InsetQ, bool bCeiling);
    // A wall panel from P to Q at the cable plane, from Low to High in height.
    void AddCableWall(const FVector2D& P, const FVector2D& Q, double Low, double High, const FLinearColor& Rail, bool bEndPost);
    void BuildCableLid();

    // While a grid is active, AddBox keeps solid shapes as hidden collision and splits the visible box at the
    // grid's cuts into fading patches. Cuts are frame coordinates along the frame's X, Y and Z axes.
    struct FFadeGrid
    {
        FTransform Frame;
        TArray<double> Cuts[3];
        TMap<FIntVector, int32> Cells;
    };
    void AddFadingBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Rotation, bool bSolid);
    UStaticMeshComponent* MakeBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
        const FRotator& Rotation, bool bCollision, bool bVisible, bool bShadow);
    static FFadeGrid MakeWallGrid(const FVector2D& A, const FVector2D& B, TArray<double> AlongCuts);
    TOptional<FFadeGrid> Grid;
    TArray<FBoostPad> BoostPads;

    UPROPERTY()
    FPaddleSightFade SightFade;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GlowMaterial;
};

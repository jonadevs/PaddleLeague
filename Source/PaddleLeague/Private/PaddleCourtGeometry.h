#pragma once

#include "CoreMinimal.h"
#include "PaddleArena.h"
#include "PaddleVisuals.h"

// The court's shape as pure functions, shared by the collision (APaddleArena) and every visual style
// (APaddleCourtStyle). A style that draws a surface the car drives on (banks, goal curves) uses the same mesh as
// the collision, so what you see is exactly what you touch.
namespace PaddleCourtGeometry
{
    constexpr double WallHeight = APaddleArena::GoalHeight + 127.0;
    constexpr double WallThickness = 120.0;
    // The cable enclosure sits just behind the playing face, inside the wall's collision, so nothing can touch it.
    constexpr double CableSetback = 5.0;
    // A tangent blend into each end of the diagonal leaves room for the
    // outer Split Goals tapers, including the full width of the bank.
    constexpr double TurnRadius = 1120.;
    constexpr int32 TurnSteps = 16;
    // Cable patches: two bays of the old gallery wide, and tiers of about 8 m. The lid is cut like the beams above it.
    constexpr double PatchTier = 540.0;
    constexpr double LidHeight = APaddleArena::RoofHeight + 8.0;
    // The opening is measured at the goal line. The rounded lip rolls out toward the pitch.
    constexpr double GoalPostWidth = 68.0;
    constexpr double PostTaper = 520.0;
    constexpr double GoalShoulderRadius = 128.0;
    constexpr double GoalLipRadius = 16.0;
    constexpr double GoalReturn = 48.0;
    constexpr double GoalBackCut = 150.0;
    constexpr double BankLineAngle = UE_PI * 0.25;

    // A half plane A * u + B * v <= C of a flat region, used to clip cable panels and floor shapes.
    struct FHalfPlane
    {
        double A = 0.0;
        double B = 0.0;
        double C = 0.0;
    };

    // One wall of the boundary, along its centre line (half a wall thickness outside the playing face).
    struct FWallSegment
    {
        FVector2D A;
        FVector2D B;
        // Into the court, square to the wall, and mitred with the neighbouring walls at both ends.
        FVector2D Inside;
        FVector2D InsetA;
        FVector2D InsetB;
        // An end wall with a goal in it. The posts' outer faces are at PostA and PostB on the centre line.
        int32 TurnStep = INDEX_NONE;
        bool bGoalLine = false;
        FPaddleGoal Goal{};
        FVector2D PostA;
        FVector2D PostB;
    };
    // Counterclockwise, one segment per goal on the end walls.
    TArray<FWallSegment> WallSegments(EPaddleMap Map);

    // Clip a segment to a convex region. Returns the parameter range that stays inside.
    bool ClipToRegion(const FVector2D& From, const FVector2D& To, TConstArrayView<FHalfPlane> Region, double& T0, double& T1);
    // Sutherland-Hodgman against convex planes. Keeps the polygon's winding.
    TArray<FVector2D> ClipPolygon(TArray<FVector2D> Polygon, TConstArrayView<FHalfPlane> Planes);
    // The playing floor outline, without the goals, as planes: the faces of the walls.
    TArray<FHalfPlane> CourtPlanes();

    // A flat box along a line, as part of a mesh.
    void AddStripMesh(PaddleVisuals::FMesh& Mesh, const FVector2D& From, const FVector2D& To, double Height, double Width,
        double Thickness, double Overlap);
    // A quarter-circle curve from the floor (or the ceiling) up the wall from A to B. Faces look into the court.
    void AddRamp(PaddleVisuals::FMesh& Mesh, const FVector2D& A, const FVector2D& B, const FVector2D& InsetA, const FVector2D& InsetB,
        bool bCeiling = false, double CeilingHeight = APaddleArena::RoofHeight);
    // A bright line along a bank at mid curve, and distance marks across it.
    void AddBankLine(PaddleVisuals::FMesh& Line, PaddleVisuals::FMesh& Ticks, const FVector2D& P, const FVector2D& Q,
        const FVector2D& InsetP, const FVector2D& InsetQ, bool bCeiling);

    // Collision and its visible copy share the same bank meshes.
    TArray<PaddleVisuals::FMesh> BankMeshes(EPaddleMap Map);
    // Clip visual layers at matching boundaries before assigning their surface materials.
    // The collision mesh stays continuous.
    struct FGoalSlice
    {
        int32 Axis = 0;
        double Low = -DBL_MAX, High = DBL_MAX;
        PaddleVisuals::FMesh Clip(const PaddleVisuals::FMesh& Mesh) const;
    };
    TArray<FGoalSlice> GoalSlices(const FPaddleGoal& Goal, int32 Section);
    struct FGoalSection
    {
        PaddleVisuals::FMesh Frame, Paint, Light, Return;
    };
    PaddleVisuals::FMesh GoalFrame(double Side, const FPaddleGoal& Goal, TArray<FGoalSection>* Sections = nullptr);
    // The curves at the back of a goal (Side +1 for the copper end at +X), floor and roof, as one mesh.
    PaddleVisuals::FMesh GoalCurves(double Side, const FPaddleGoal& Goal);

    // Boost pads in a fixed order, mirrored in both halves. Pad indices match APaddleArena's.
    struct FPadSpot
    {
        FVector2D Position;
        bool bLarge = false;
    };
    TArray<FPadSpot> BoostPadLayout();
}

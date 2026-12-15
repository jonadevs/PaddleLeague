#pragma once

#include "CoreMinimal.h"

// Development-only fit checks for car and ball visuals (Planung/VisualStyles.md 2.3, Tools/FitChecks.md).
//
// They measure the visual parts a skin hangs on the car's skin root and wheel hubs, and on the ball's skin root,
// against the physics in PaddleCar.h and PaddleBall.h. Everything is measured in chassis or ball space, in Unreal
// centimetres with +X forward, +Y right and +Z up, from the meshes' own vertices, so the checks work the same for
// today's procedural Classic parts and for imported Blender meshes. The checks only read; they never change a car
// or ball.
//
// Vertices come from the CPU copy of each mesh. Editor builds always keep it. A cooked build keeps it only for
// static meshes with Allow CPU Access, so there the geometry checks report Unavailable instead of passing.
#if WITH_DEV_AUTOMATION_TESTS

class APaddleBall;
class APaddleCar;
class UPrimitiveComponent;
class USceneComponent;

enum class EPaddleFitStatus : uint8
{
    Pass,
    Fail,
    // Nothing to measure: a part the check needs is missing, or its geometry can't be read in this build.
    Unavailable
};

struct FPaddleFitCheck
{
    FString Name;
    FString Expected;
    FString Actual;
    EPaddleFitStatus Status = EPaddleFitStatus::Pass;
    // False only for checks that genuinely don't apply to some skins (uniform scale on engine primitives). An
    // unavailable required check means the fit could not be proven: strict validation treats it as an error.
    bool bRequired = true;
};

struct FPaddleFitReport
{
    TArray<FPaddleFitCheck> Checks;

    void Add(const FString& Name, bool bPass, const FString& Expected, const FString& Actual);
    void AddUnavailable(const FString& Name, const FString& Expected, const FString& Why, bool bRequired = true);
    // Checks whose name starts with Prefix.
    TArray<const FPaddleFitCheck*> Find(const FString& Prefix) const;
    int32 Count(EPaddleFitStatus Status) const;
    // Required checks that could not be measured.
    TArray<const FPaddleFitCheck*> MissingRequired() const;
    // One line per check: status, name, expected, actual.
    FString ToText() const;
};

// Tolerances in centimetres or degrees. The defaults suit imported meshes; loosen one only with a reason.
struct FPaddleFitTolerances
{
    // Pivots, hubs and the skin roots, which are code-placed.
    double Pivot = 0.05;
    double WheelRadius = 0.5;
    // Spread of the outer radius around the axle, so an oval or dented tyre fails.
    double WheelRoundness = 0.5;
    // Wheel centre against its hub in the rolling plane.
    double WheelCentre = 0.5;
    // Lowest tyre point against level ground at ride height, at every spin angle.
    double GroundContact = 0.75;
    // Smallest allowed gap between a tyre and the body through the steering range. 0 allows touching.
    double SteeringClearance = 0.0;
    double MaxSteer = 28.0;
    double SteerStep = 2.0;
    // Bumper, side and roof against the collision box. Outward bulges up to this much are allowed.
    double BodyOutside = 2.0;
    // How far inside the box a contact face may sit. The box is the hitbox, so a body well inside it looks hollow.
    double BodyInside = 4.0;
    double Exhaust = 1.0;
    double BallSurface = 1.0;
    // Seams, inlays and dots may stand proud of the shell by this much.
    double BallProtrusion = 2.5;
    double BallCentre = 0.5;
};

namespace PaddleFit
{
    // Vertices and triangles of one part, in the space of Frame. False if the geometry can't be read.
    struct FGeometry
    {
        TArray<FVector> Vertices;
        TArray<int32> Triangles;
    };
    bool ReadGeometry(const UPrimitiveComponent& Part, const FTransform& PartToFrame, FGeometry& Out);

    // A tyre measured in its hub's space (Y is the axle).
    struct FWheelShape
    {
        bool bValid = false;
        double Radius = 0;
        // Largest minus smallest radius of the outline (convex hull) seen along the axle.
        double Roundness = 0;
        FVector2D Centre = FVector2D::ZeroVector;  // X and Z of the outline's centre
        double CentreRadius = 0;                    // outer radius around that centre: the tyre's own size
        double AxleMin = 0, AxleMax = 0;           // Y extent
        int32 Sectors = 0;                          // outline points
        TArray<double> Profile;                     // radius per 0.5 cm slice from AxleMin to AxleMax
    };
    FWheelShape MeasureWheel(TConstArrayView<FVector> HubVertices);

    // The ball's shell, from vertices around its centre.
    struct FBallShape
    {
        bool bValid = false;
        double Surface = 0;   // median outer radius over direction bins
        double Lowest = 0;    // smallest outer radius: flat spots
        double Highest = 0;   // largest: proud details
        FVector Centre = FVector::ZeroVector;
        int32 Bins = 0, FilledBins = 0;
    };
    FBallShape MeasureBall(TConstArrayView<FVector> Vertices);

    // Signed distance from a point in hub space to a tyre cylinder: negative inside.
    double DistanceToTyre(const FVector& HubPoint, const FWheelShape& Tyre);

    // The car's skin: pivots, hubs, wheels (size, roundness, centring, scale, ground contact over a full turn),
    // steering clearance, body extents against the collision box, exhaust outlets and visual-only flags.
    void CheckCar(const APaddleCar& Car, FPaddleFitReport& Report, const FPaddleFitTolerances& Tolerances = {});
    // The ball's skin: collision radius, skin root, shell radius and roundness, centring and visual-only flags.
    void CheckBall(const APaddleBall& Ball, FPaddleFitReport& Report, const FPaddleFitTolerances& Tolerances = {});
    // Visual-only parts must never collide, overlap, simulate or affect navigation.
    void CheckVisualOnly(const FString& Prefix, TConstArrayView<UPrimitiveComponent*> Parts, FPaddleFitReport& Report);

    // What a fit run should report for Subject ("Classic car"). Not strict (the default for reports): a missed
    // check is a warning and unmeasured checks are only logged, so builds without CPU mesh data still pass. Strict
    // (-FitStrict, for new assets in the editor): a missed check and an unmeasured required check are errors.
    struct FVerdict
    {
        TArray<FString> Errors;
        TArray<FString> Warnings;
    };
    FVerdict Judge(const FPaddleFitReport& Report, const FString& Subject, bool bStrict);
}

#endif

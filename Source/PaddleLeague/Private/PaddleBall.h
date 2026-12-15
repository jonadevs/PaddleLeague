#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddlePhysics.h"
#include "PaddleBall.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USphereComponent;
class UStaticMesh;
class APaddleCar;
struct FPaddleBallSkin;

UCLASS()
class APaddleBall : public AActor
{
    GENERATED_BODY()

public:
    static constexpr double Radius = 137.0;
    static constexpr float LinearDamping = 0.055f;
    // A ball resting on a roof is pushed outward in the plane of the roof, so a carry has to be steered.
    // The push grows with the distance from the middle of the roof, like the top of a dome.
    static constexpr double RoofSpread = 8.0;        // 1/s^2, push per cm of offset
    static constexpr double RoofDeadZone = 0.5;      // cm, ignores contact jitter around the middle
    static constexpr double RoofPushLimit = 720.0;   // cm/s^2, so a slip becomes a roll, not a launch
    static constexpr double RoofContactGap = 3.0;    // cm between ball and roof that still counts as resting

    // What the ground marker shows: the ball's height above the playable surface straight below it.
    struct FHeightCue
    {
        bool bValid = false;                       // false when no surface lies below the ball
        double Height = 0.0;                       // cm from the bottom of the ball to the surface below
        double Spread = 0.0;                       // degrees each outer arc extends either side of its middle
        FVector Center = FVector::ZeroVector;      // ball position the reading was taken from
        FVector Footprint = FVector::ZeroVector;   // surface point straight below the ball
        FVector Normal = FVector::UpVector;        // surface normal there
    };

    // Height of the bottom of a ball resting on a car's roof on level ground: the fixed notch on the marker.
    static double CarryHeight();
    // Arc half-width in degrees: linear over the first 150 cm (half the range), then compressed toward the roof.
    static double SpreadForHeight(double Height);

    // Samples of the surface under the marker: columns around the footprint at these distances beyond the ball's radius.
    static constexpr int32 MarkerAngles = 32;
    static constexpr int32 MarkerRadii = 5;
    static constexpr double MarkerSampleRadii[MarkerRadii] = {19.0, 31.0, 43.0, 55.0, 65.0};

    APaddleBall();
    // Replaces the ball's look and the marker's colours (PaddleSkins.h). The sphere and the marker meshes stay;
    // only visual-only parts change, so this is safe at any time, also in a paused match.
    void ApplySkin(const FPaddleBallSkin& Skin);
    USceneComponent* GetSkinRoot() const { return SkinRoot; }
    // A fresh reading from the ball's current position. Only fixed court geometry counts, never cars or scenery.
    FHeightCue MeasureHeightCue() const;
    // The reading the marker last showed, with the spread actually drawn.
    const FHeightCue& GetHeightCue() const { return ShownCue; }
    bool IsHeightMarkerVisible() const;
    void GetHeightMarkerMeshes(TArray<UProceduralMeshComponent*>& OutMeshes) const;
    void ResetTo(const FVector& Location);
    double GetLastCarHitTime() const { return LastCarHit; }
    // Physics step clock time of the last firm car hit, for logic inside the step.
    double GetLastCarHitStep() const { return LastCarHitStep; }
    PaddlePhysics::FBody* GetStepBody() const;
    // Set the velocity from inside the next physics step, after any pending reset has arrived.
    void Launch(const FVector& Velocity);
    void ApplyPendingMove();
    bool IsSettling() const { return Pending.IsSettling(GetWorld()->GetTimeSeconds()); }
    bool TouchedFloorSince(double Time) const;
    bool HasKickoffTouch() const { return LastTouchTime >= 0.0; }
    // Called inside the fixed physics step with the car's step state, while the car is on its wheels.
    void ApplyBallControl(const APaddleCar& Car, const FTransform& CarPose, const FVector& CarVelocity, bool bBoosting);
    // Car contact rules for one fixed physics step: BeginStep runs before the cars step, EndStep after.
    void BeginStep(double SimTime, TArrayView<APaddleCar* const> Cars);
    void EndStep(double DeltaSeconds);

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
        bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

private:
    double LastCarHit = -1.0;
    double LastFloorHit = -1.0;
    // Presentation only. Snapshot the team so a despawn cannot change the colour of the last touch.
    TWeakObjectPtr<UMaterialInstanceDynamic> InlayMaterial;
    FLinearColor InlayColor = FLinearColor::Black;
    bool bOrangeTouch = false;
    double FlashTime = -1.0;
    void UpdateInlays();

    double LastTouchTime = -1.0;
    TWeakObjectPtr<const APaddleCar> LastTouchCar;
    // Physics step clock, for rules that must not depend on the frame rate.
    double StepTime = 0.0;
    double LastCarHitStep = -1.0;
    double LastTouchStep = -1.0;
    FVector ExpectedVelocity = FVector::ZeroVector;
    bool bHasExpectedVelocity = false;
    FVector StepAcceleration = FVector::ZeroVector;
    // The car whose roof supports the ball in the current step, found once for all cars in BeginStep.
    const APaddleCar* RoofCar = nullptr;
    PaddlePhysics::FPendingMove Pending;

    void RebuildHeightMarker(double Spread);
    // Height of the surface straight below a marker plane point, from the last samples (zero on flat ground).
    double SurfaceOffset(double MarkerRadius, double Angle) const;
    void SampleSurface(const FVector& Origin, const FVector& Normal, const FVector& Axis);
    FHeightCue ShownCue;
    FVector MarkerAxis = FVector::RightVector;
    FVector MarkerUp = FVector::UpVector;   // world up in the marker frame, to drop the marker onto the surface
    TArray<float> SurfaceField;
    bool bMarkerBuilt = false;
    bool bMarkerCurved = false;

    UPROPERTY(VisibleAnywhere, Category = "Ball")
    TObjectPtr<USphereComponent> Body;

    // The skin's parts hang here, at the ball's centre, turning with it.
    UPROPERTY()
    TObjectPtr<USceneComponent> SkinRoot;

    UPROPERTY()
    TObjectPtr<UStaticMesh> SphereMesh;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> GroundRing;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> HeightArcs;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> HeightNotch;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaddleHitFeel.h"
#include "PaddleMap.h"
#include "PaddlePhysics.h"
#include "PaddleBall.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USphereComponent;
class UStaticMesh;
class APaddleCar;
struct FPaddleBallSkin;
namespace Chaos { class FCollisionContactModifier; }

UCLASS()
class APaddleBall : public AActor
{
    GENERATED_BODY()

public:
    // The reference ball (RocketSim c2baacb RLConst.h), in cm, kg and s.
    static constexpr double Radius = 91.25;
    // Bullet's drag of 0.03 multiplies the velocity by 0.97 each second; Chaos takes off c * dt each step instead.
    static constexpr double Drag = 0.03;
    static const float LinearDamping;
    static constexpr double Friction = 0.35;
    static constexpr double Restitution = 0.6;

    // Car hits follow the reference. The contact between car and ball is dead and grips (friction 2, restitution 0).
    // On top of it the ball gets an extra push of s * the relative speed, along the line from the car's centre of
    // mass to the ball's centre, flattened and with less of the car's forward direction in it, added after the
    // solve. A car pushes at most every other step.
    static constexpr double CarContactFriction = 2.0;
    static constexpr double CarContactRestitution = 0.0;
    static constexpr double PushHeightScale = 0.35;
    static constexpr double PushForwardScale = 0.65;
    static constexpr double PushMaxSpeed = 4600.0;   // cm/s of relative speed
    // A contact counts as a touch when the shapes meet at the end of the step, or are left less than this apart
    // (a resting contact that Chaos holds just open). Bullet finds the touch with the shapes already overlapping.
    static constexpr double PushTouchGap = 0.1;
    // s for a relative speed in cm/s: 0.65 up to 500, 0.55 at 2300, 0.30 at 4600.
    static double PushScale(double RelativeSpeed);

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
    // The ball's velocity as the last firm car hit left it, for measuring hits.
    FVector GetLastHitVelocity() const { return LastHitVelocity; }
    PaddlePhysics::FBody* GetStepBody() const;
    // Set the velocity from inside the next physics step, after any pending reset has arrived.
    void Launch(const FVector& Velocity);
    void ApplyPendingMove();
    // From inside the step: to a kickoff spot at rest, hidden until the shown ball has arrived there.
    void ResetInStep(const FVector& Location);
    bool IsSettling() const { return Pending.IsSettling(GetWorld()->GetTimeSeconds()); }
    bool HasKickoffTouch() const { return LastTouchStep >= 0.0; }
    // Host only: hits of the lobby warm-up that a guest has not heard of yet must not show in the match.
    void ForgetHits() { for (FPaddleHit& Hit : Hits) Hit = {}; }
    // Car contact rules for one fixed physics step: BeginStep runs before the cars step, EndStep after.
    void BeginStep(double SimTime, TArrayView<APaddleCar* const> Cars);
    void EndStep(double DeltaSeconds);
    // Inside the solve, before contacts are resolved: car contacts get the hit rules above.
    void ModifyCarContacts(Chaos::FCollisionContactModifier& Modifier, TArrayView<APaddleCar* const> Cars);
    // After the solve: the extra hit push, then the speed and spin limits (the reference's _FinishPhysicsTick).
    void FinishStep();
    // The extra push of the last hit, for tests.
    FVector GetLastPush() const { return LastPush; }
    // How far the ball reaches past a goal plane inside that goal's mouth, from 0 to its diameter. The part past
    // the plane is tinted in the goal's team colour, and the full diameter is exactly the scoring rule.
    static double GoalTintDepth(const FVector& Center, EPaddleMap Map);
    double GetGoalTint() const { return TintDepth; }

    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    // Hit feedback (PaddleHitFeel.h). A goal replay asks for the hits between its last frame and Before steps ahead
    // of End; the bursts then follow the replay's clock and make no sound or vibration.
    void ReplayHits(uint32 End, double Before);
    const FPaddleHitBursts& GetHitBursts() const { return Bursts; }
    // Hits the host decided, as counted on this machine, and the live bursts this machine started for them.
    int32 GetHitsSeen() const { return HitsSeen; }
    int32 GetHitsShown() const { return HitsShown; }
    int32 GetReplayHitsShown() const { return ReplayHitsShown; }
    const FPaddleHitLedger& GetHitLedger() const { return Ledger; }
    const FPaddleHit& GetLastHit() const { return LastShown; }

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;

private:
    friend class APaddleLanState;
    friend class FPaddleHitCostAccess;
    friend class APaddleGameMode;
    // Strongest actual car contact this solve, independent of sound cooldowns.
    int32 ContactSeat = INDEX_NONE;
    double ContactSpeed = 0.;
    FVector IncomingVelocity = FVector::ZeroVector;
    friend class FPaddleGuestPrediction;
    double LastCarHit = -1.0;
    // Presentation only. Snapshot the team so a despawn cannot change the colour of the last touch.
    TWeakObjectPtr<UMaterialInstanceDynamic> InlayMaterial;
    FLinearColor InlayColor = FLinearColor::Black;
    bool bOrangeTouch = false;
    double FlashTime = -1.0;
    double FlashStrength = 0.0;
    void UpdateInlays();

    // The host's latest hits. A guest reads each one it has not seen, so a lost packet delays a hit but never drops it.
    UPROPERTY(Replicated)
    FPaddleHit Hits[4];
    static constexpr int32 HitSlots = 4; // one gate for each seat as well
    uint16 SeenSerials[HitSlots] = {};
    uint16 LastSerial = 0;
    FPaddleHitGate Gates[HitSlots];
    FPaddleHitLedger Ledger;
    // This guest's own hit from the prediction step, waiting for the next frame.
    FPaddleHit PredictedHit;
    FPaddleHitBursts Bursts;
    FPaddleHit LastShown;
    // Enough for every hit a goal replay can cover.
    FPaddleHit Recent[48];
    int32 NextRecent = 0;
    int32 HitsSeen = 0, HitsShown = 0, ReplayHitsShown = 0;
    double LastCrowd = -100.0;
    uint64 ReplayFrame = 0;
    double ReplayBefore = 0.0, ReplaySeconds = 0.0;
    bool bReplayingHits = false;
    bool bMuteHits = false; // for the test that plays the same hits with and without feedback
    void NoteHit(const APaddleCar& Hitter, int32 Seat, double Change, const FVector& Center, const FVector& Normal, double SimTime);
    void ShowHit(const FPaddleHit& Hit);
    void UpdateHits(float DeltaSeconds);
    double TintDepth = 0.;
    int32 TintSide = 0;
    TWeakObjectPtr<class APaddleArena> TintArena;
    void UpdateGoalTint();

    double LastTouchTime = -1.0;
    TWeakObjectPtr<const APaddleCar> LastTouchCar;
    // Physics step clock, for rules that must not depend on the frame rate.
    double StepTime = 0.0;
    double LastCarHitStep = -1.0;
    // The step of the last bounce off the arena that made a sound.
    double LastBounceStep = -1.0;
    double LastTouchStep = -1.0;
    FVector LastHitVelocity = FVector::ZeroVector;
    // Steps counted by BeginStep, the push found in the last solve, and the step each car last pushed the ball.
    // A car pushes at most every other step, so a contact that lasts doesn't push on every step.
    int64 Steps = 0;
    FVector PendingPush = FVector::ZeroVector;
    // A squeeze has a single escape direction for the current physics step.
    FVector PinchDirection = FVector::ZeroVector;
    double PinchSpeed = 0.;
    int64 LastPinch = -100;
    FVector LastPush = FVector::ZeroVector;
    struct FPushTurn
    {
        const APaddleCar* Car = nullptr;
        int64 Step = 0;
    };
    TArray<FPushTurn, TInlineAllocator<2>> PushTurns;
    FVector ExpectedVelocity = FVector::ZeroVector;
    bool bHasExpectedVelocity = false;
    PaddlePhysics::FPendingMove Pending;
    bool bShowPending = false;
    FVector ShowTarget = FVector::ZeroVector;
    void ClearTouches();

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

    UPROPERTY()
    TObjectPtr<UMaterialInterface> FadeMaterial;

    UPROPERTY()
    TObjectPtr<UProceduralMeshComponent> GoalTint;
};

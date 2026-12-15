#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PaddleBot.h"
#include "PaddlePhysics.h"
#include "PaddleCar.generated.h"

namespace PaddleBaseline { class FCapture; }
class APaddleBall;
class FPaddleCourtQuery;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UPaddleAudio;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FPaddleCarSkin;

// Controls a car reads in one physics step. Presses are counted, so each one is used by exactly
// one step however frames and steps line up.
struct FPaddleControls
{
    double Throttle = 0.0;
    double Steering = 0.0;
    double Pitch = 0.0;
    double Roll = 0.0;
    bool bFreeRoll = false;
    bool bPowerslide = false;
    bool bBoost = false;
    bool bJumpHeld = false;
    uint32 JumpPresses = 0;
};

UCLASS()
class APaddleCar : public APawn
{
    GENERATED_BODY()

public:
    static constexpr double HalfLength = 90.5;
    static constexpr double HalfWidth = 65.0;
    static constexpr double RoofHeight = 29.0;
    static constexpr double RideHeight = 26.0 + 31.0;
    static FVector MassOffset() { return FVector(-21, 0, -31); }
    static constexpr double MaxBoost = 100.0;
    static constexpr double StartingBoost = 50.0;
    // Where skins put the wheels and exhausts (cm, relative to the chassis). The wheel probes use the same spots.
    static constexpr double LengthScale = HalfLength / 126.0;
    static constexpr double WidthScale = HalfWidth / 91.0;
    static constexpr double WheelBaseHalf = 78.0 * LengthScale;
    static constexpr double TrackHalf = 75.0 * WidthScale;
    static constexpr double WheelRadius = 25.0;
    static constexpr double ExhaustX = -HalfLength + 1.0;
    static constexpr double ExhaustOffset = 42.0 * WidthScale;
    static constexpr double ExhaustZ = -11.5;

    APaddleCar();
    // Replaces the car's look (PaddleSkins.h). The chassis, wheel hubs, effect pools and boost light stay; only
    // visual-only parts change, so this is safe at any time, also in a paused match.
    void ApplySkin(const FPaddleCarSkin& Skin);
    USceneComponent* GetSkinRoot() const { return SkinRoot; }
    const TArray<TObjectPtr<USceneComponent>>& GetWheelHubs() const { return WheelHubs; }
    // The skin's boost plumes (outer, core on the left, then the right), for the fit checks in PaddleFitCheck.h.
    const TArray<TObjectPtr<UStaticMeshComponent>>& GetBoostPlumes() const { return BoostPlumes; }
    void ResetTo(const FTransform& Start);
    void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    bool IsBallCameraActive() const { return bBallCamera; }
    // Sideways orbit of ball cam (radians) and the world side it holds, zero when the view is clear.
    double GetBallCamGlide() const { return GlideAngle; }
    FVector GetBallCamGlideSide() const { return GlideSide; }
    bool IsLookingBack() const { return bRearView; }
    bool IsDriving() const { return bOnDrivingSurface; }
    double GetSlideBlend() const { return SlideBlend; }
    double GetBoostCharge() const { return BoostCharge; }
    // The supersonic state (speed reached, with its grace period after a small dip). The HUD chevrons and the
    // camera pullback follow it for the car being watched.
    bool IsSupersonic() const { return SupersonicGrace > 0.0 && !IsOut(); }
    // Eased 0..1 progress of the pullback toward its full amount, the distance it adds in cm, and the camera's distance from the car.
    double GetSupersonicPull() const { return SupersonicPull; }
    double GetCameraPullbackCm() const { return PullbackCm; }
    double GetCameraDistanceCm() const { return CameraOffset.Size(); }
    // A point of a rear-wheel trail in world space. A break starts a new run, not joined to the point before it.
    struct FTrailPoint
    {
        FVector Location = FVector::ZeroVector;
        FVector Normal = FVector::UpVector;
        double Time = 0.0;
        bool bBreak = true;
    };
    // Recorded points of the left (0) and right (1) trail, oldest first. While recording, the live end joins the last one to the wheel.
    const TArray<FTrailPoint>& GetTrailPoints(int32 Side) const { return TrailPoints[Side]; }
    bool IsTrailRecording() const { return bTrailRecording; }
    bool RefillBoost(double Amount);
    void PlayContact(double Speed) const;
    void PlayGoal() const;
    // The ball bouncing off the arena at Speed (cm/s) at Where, heard from this car if a player drives it.
    void PlayBounce(double Speed, const FVector& Where) const;
    bool IsBotDriver() const { return bBot; }
    // The bot defends the copper goal. On the mint side it plays the same way, turned round to defend the mint goal.
    void SetBotDriver(bool bMintSide = false) { bBot = true; bMintBot = bMintSide; }
    // Back to the player's own controls (after a test let the bot drive the player's car).
    void SetPlayerDriver() { bBot = bMintBot = false; StepControls = {}; JumpPressesUsed = Controls.JumpPresses; }
    bool IsOut() const { return bOut; }
    double GetRespawnDelay() const { return RespawnSteps * PaddlePhysics::StepSeconds; }
    // Inside the step: counts down a demolished car's wait. True on the step it may come back.
    bool StepRespawnWait();
    // Inside the step: puts the car back on the court on this step, at rest with a fresh tank. It stays hidden
    // until the shown car has caught up with the new spot.
    // From inside the step: to a spawn or kickoff spot at rest, hidden until the shown car has arrived there.
    void PlaceInStep(const FTransform& Start);
    // Where the camera and the view effects look from: the car, or where it was taken out until it is back.
    FTransform GetViewPose() const;
    // Advance the car by one fixed physics step. The game mode calls this from its physics tick, in a fixed order.
    void StepPhysics(double DeltaSeconds, const FPaddleCourtQuery& Court, APaddleBall* Ball, bool bCanDrive, bool bKickoff);
    void SetStepControls(const FPaddleControls& In) { StepControls = In; }
    PaddlePhysics::FBody* GetStepBody() const;
    Chaos::FGeometryParticleHandle* GetStepHandle() const;
    // Set the velocity from inside the next physics step, after any pending reset has arrived.
    void Launch(const FVector& Velocity);
    void ApplyPendingMove();
    bool IsSettling() const { return Pending.IsSettling(GetWorld()->GetTimeSeconds()); }
    // Supersonic demolition, checked at the start of a physics step. Returns true if the victim is out.
    bool TryDemolish(APaddleCar& Victim, double DeltaSeconds);
    // Distance from a point to the chassis at the given pose, and the outward direction.
    double DistanceToBody(const FTransform& Pose, const FVector& Point, FVector& OutNormal) const;

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
    FPaddleBot Driver;
    bool bBot = false;
    bool bMintBot = false;
    // The bot's own jump button, held across steps like a gamepad's.
    bool bBotJumpHeld = false;
    bool bRemovePending = false;
    PaddlePhysics::FPendingMove Pending;
    bool bOut = false;
    int32 RespawnSteps = 0;
    // Where a demolition took the car out. The body itself waits far below the court.
    FTransform WreckPose;
    // A respawn made inside the step, not yet reached by the shown car.
    bool bShowPending = false;
    FVector ShowTarget = FVector::ZeroVector;
    // Everything the physics step uses, back to a fresh car. Shared by game-thread and in-step resets.
    void ResetDrivingState();
    // Camera, trails and effects, for the spot the car now shows.
    void ResetPresentation();
    // The effect pools and the wheel hubs. Built once; skins come and go around them.
    void BuildEffects();
    void UpdateBoostVisuals(float DeltaSeconds, bool bBoostActive);
    void UpdatePlumes();
    void UpdateSpeedTrails();
    void ClearSpeedTrails();
#if WITH_DEV_AUTOMATION_TESTS
    friend class PaddleBaseline::FCapture;
    friend class FPaddleControlTest;
    friend class FPaddleSupersonicTest;
#endif
    void ToggleBallCamera();
    FVector FindGroundNormal(const FTransform& Pose, const FVector& Velocity, const FPaddleCourtQuery& Court,
        bool& bTouchingGround, double& Clearance, FVector& SurfaceTurnRate) const;
    FVector ResolveChasePosition(const FVector& DesiredPosition, float DeltaTime);
    FVector GlideBallCamera(const FVector& Offset, const FVector& BallPosition, double FrameWide, double FrameHigh, float DeltaTime);
    void ResetGlide();
    void QueueJump();
    void DriveBot(const PaddlePhysics::FBody& Body, const FTransform& Pose, const APaddleBall& Ball, bool bKickoff, double DeltaSeconds);
    void UseSecondJump(PaddlePhysics::FBody& Body, const FTransform& Pose, const FVector2D& DodgeInput);
    FVector StepFlip(PaddlePhysics::FBody& Body, const FTransform& Pose, double DeltaSeconds);
    bool StepBodyContact(PaddlePhysics::FBody& Body, const FTransform& Pose, const FPaddleCourtQuery& Court,
        bool bJumpPressed, double DeltaSeconds);
    void ResetPractice();

    struct FBoostEmber
    {
        FVector Location = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Life = 0.0;
    };

    struct FJumpSpark
    {
        FVector Location = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Life = 0.0;
        double MaxLife = 1.0;
        double Size = 0.0;
        double Stretch = 1.0;
    };

    void SpawnJumpBurst(const FVector& Origin, const FVector& Normal, double Strength);
    void UpdateJumpBurst(float DeltaSeconds);

    TArray<FJumpSpark> JumpSparks;
    TArray<FTransform> JumpSparkTransforms;
    int32 NextJumpSpark = 0;
    TArray<FBoostEmber> Embers;
    TArray<FTransform> EmberTransforms;
    int32 NextEmber = 0;
    double EmberDelay = 0.0;
    double BoostCharge = StartingBoost;
    double JumpHoldRemaining = 0.0;
    double SupersonicGrace = 0.0;
    static constexpr int32 TorqueSteps = 78;     // 0.65 s at 120 Hz
    static constexpr int32 PitchLockSteps = 114; // 0.95 s
    int32 FlipStep = PitchLockSteps;
    double TurnOverRemaining = 0.0;
    double TurnOverSign = 0.0;
    double BoostVisualStrength = 0.0;
    FVector JumpDirection = FVector::UpVector;
    FVector2D FlipInput = FVector2D::ZeroVector;
    // Sampled each frame on the game thread, then handed to the steps of that frame by the game mode.
    FPaddleControls Controls;
    // What the current physics step uses.
    FPaddleControls StepControls;
    uint32 JumpPressesUsed = 0;
    // Results of the last step, for sound and visuals on the game thread.
    bool bBoosting = false;
    double Pedal = 0.0;
    struct FPendingBurst
    {
        FVector Origin;
        FVector Normal;
        double Strength;
    };
    TArray<FPendingBurst> PendingBursts;
    enum class EJumpState { Grounded, Launching, Timed, Free, Spent };
    EJumpState JumpState = EJumpState::Spent;
    double SecondJumpRemaining = 0.0;
    FVector FilteredTurnRate = FVector::ZeroVector;
    double SlideBlend = 0.0;
    double SlideDirection = 0.0;
    // Rear-wheel trails: recent points per side and the wheel positions of the last recorded frame.
    // After any frame not on a surface, the next point starts a new run.
    TArray<FTrailPoint> TrailPoints[2];
    FVector TrailWheel[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FVector TrailNormal = FVector::UpVector;
    double TrailTime = 0.0;
    bool bTrailRecording = false;
    // Camera pullback at supersonic speed: eased progress (0..1), and what the last view added in cm.
    double SupersonicPull = 0.0;
    double PullbackCm = 0.0;
    double WheelAngle = 0.0;
    double SteerAngle = 0.0;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> WheelHubs;
    bool bGamepadJumpHeld = false;
    bool bGamepadResetHeld = false;
    bool bBallCamera = false;
    bool bRearView = false;
    bool bGamepadCameraHeld = false;
    bool bCameraInitialized = false;
    bool bSwitchPending = false;
    float CameraSwitchRemaining = 0;
    FVector SwitchOffset = FVector::ZeroVector;
    FRotator SwitchRotation = FRotator::ZeroRotator;
    FVector CameraAnchor = FVector::ZeroVector;
    FRotator CameraOrbit = FRotator::ZeroRotator;
    FRotator CameraView = FRotator::ZeroRotator;
    FVector BallCameraHeading = FVector::ForwardVector;
    FVector CameraOffset = FVector::ZeroVector;
    // Filtered car axes for the camera, so contact jitter on banks and walls doesn't shake the view.
    FVector CameraUp = FVector::UpVector;
    FVector CameraNose = FVector::ForwardVector;
    double CameraSide = 0.0;
    // Ball cam glide: orbit angle and its rate, the held world side, and how much the car shows its underside.
    double GlideAngle = 0.0;
    double GlideRate = 0.0;
    FVector GlideSide = FVector::ZeroVector;
    double GlideSurface = 0.0;
    // The side last released, kept for a short while so a view that clears briefly mid-climb returns to it.
    FVector RecentGlideSide = FVector::ZeroVector;
    double RecentGlideAge = 0.0;
    // Eased swing of the ball cam heading when the ball crosses over the car: elapsed (negative when idle), length, start, direction.
    double HeadingSwing = -1.0;
    double SwingSeconds = 0.0;
    double SwingStartYaw = 0.0;
    double SwingSign = 1.0;
    // The ball cam boom's eased tilt, and the ball position it last framed (to cut on a reset).
    double BallCamTilt = 0.0;
    FVector LastBallPosition = FVector::ZeroVector;
    bool bOnDrivingSurface = false;

    UPROPERTY(VisibleAnywhere, Category = "Car")
    TObjectPtr<UBoxComponent> Chassis;

    // The skin's body parts hang here, at the chassis.
    UPROPERTY()
    TObjectPtr<USceneComponent> SkinRoot;

    UPROPERTY()
    TObjectPtr<UPaddleAudio> CourtAudio;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CylinderMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> ConeMesh;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> BoostPlumes;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> SpeedTrailRibbons;
    TArray<FTransform> SpeedTrailTransforms;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> BoostLight;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> BoostEmbers;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> JumpBurst;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GlowMaterial;
};

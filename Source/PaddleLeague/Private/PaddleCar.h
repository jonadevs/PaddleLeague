#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PaddleBot.h"
#include "PaddlePhysics.h"
#include "PaddleSkins.h"
#include "PaddleShift.h"
#include "PaddleCar.generated.h"

namespace PaddleBaseline { class FCapture; }
class UPaddleBoostComponent;
class UProceduralMeshComponent;
class APaddleBall;
class FPaddleCourtQuery;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UPaddleAudio;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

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
    bool bRun = false; // SHIFT-01 runs on its own button. Boost skates.
    bool bJumpHeld = false;
    uint32 JumpPresses = 0;
    uint32 JumpAxes = 0; // Zero for ordinary local controls, packed for a network guest.
    uint16 Sequence = 0;
};

UCLASS()
class APaddleCar : public APawn
{
    GENERATED_BODY()

public:
    // The Octane hitbox of the reference (RocketSim CarConfig), in cm. The chassis box is the root component, so the
    // actor sits at the box centre; RoofHeight is half the box height.
    static constexpr double HalfLength = 120.507 * 0.5;
    static constexpr double HalfWidth = 86.6994 * 0.5;
    static constexpr double RoofHeight = 38.6591 * 0.5;
    // The centre of mass from the box centre: the box sits 13.8757 cm ahead of it and 20.755 cm above it.
    static FVector MassOffset() { return FVector(-13.8757, 0, -20.755); }
    // Centre of mass above flat ground at rest on the suspension, and the box centre there.
    static constexpr double RestMassHeight = 17.0;
    static constexpr double RideHeight = RestMassHeight + 20.755;
    static constexpr double BikeRideHeight = RestMassHeight + 32.0;
    static FVector BikeExtent() { return FVector(62.5, 24.0, 30.0); }
    bool IsBike() const { return bBike; }
    bool IsBikePrototype() const;
    void RefreshVehicle();
    FVector BodyExtent() const { return bBike ? BikeExtent() : FVector(HalfLength, HalfWidth, RoofHeight); }
    double BodyRideHeight() const { return bBike ? BikeRideHeight : RideHeight; }
    bool ShowsBikeOverlay() const { return bBikeOverlay; }
    bool HasBikeAccelerationBonus() const { return bBikeAcceleration; }
    void ToggleBikeAcceleration() { bBikeAcceleration = !bBikeAcceleration; }
    void ToggleBikeOverlay() { bBikeOverlay = !bBikeOverlay; }
    double LeanDegrees() const { return FMath::RadiansToDegrees(BikeLean); }
    // A respawned car is dropped with its centre of mass this high (the reference's CAR_RESPAWN_Z).
    static constexpr double RespawnMassHeight = 36.0;
    static constexpr double MaxBoost = 100.0;
    static constexpr double StartingBoost = 100.0 / 3.0;

    // The skins were drawn for the earlier 181 cm chassis. They keep those design coordinates (cm before
    // VisualScale) and the skin root and wheel hubs scale them down to the hitbox, so the approved shapes stay.
    static constexpr double DesignHalfLength = 90.5;
    static constexpr double DesignHalfWidth = 65.0;
    static constexpr double DesignRideHeight = 57.0;
    static constexpr double VisualScale = HalfLength / DesignHalfLength;
    // Where skins put the wheels and exhausts, in design coordinates relative to the chassis.
    static constexpr double LengthScale = DesignHalfLength / 126.0;
    // The same wheel spots in world cm relative to the chassis, for effects that live outside the skin.
    double ShownAxleX(double Direction) const { return VisualLayout.AxleX(Direction) * VisualScale; }
    double ShownTrackHalf() const { return VisualLayout.TrackHalf * VisualScale; }
    const FPaddleCarLayout& GetVisualLayout() const { return VisualLayout; }
    double ShownWheelRadius() const { return VisualLayout.TyreRadius * VisualScale; }

    // The physical wheels (reference Octane): front and rear, from the centre of mass, the right-hand wheel. Rays
    // start at the connection point and point down the car.
    struct FWheelSpec
    {
        FVector Connection;
        double Radius;
        double RestLength;   // suspension rest length already less the 12 cm of travel, as the reference adds it
        double ForceScale;
    };
    static constexpr double SuspensionTravel = 12.0;
    // The actor transform that puts the centre of mass at MassLocation, level, facing YawDegrees.
    static FTransform PlacementFor(const FVector& MassLocation, double YawDegrees)
    {
        const FQuat Rotation = FRotator(0.0, YawDegrees, 0.0).Quaternion();
        return FTransform(Rotation, MassLocation - Rotation.RotateVector(MassOffset()));
    }
    static const FWheelSpec& WheelSpec(int32 Index);

    APaddleCar();
    bool HasShift() const;
    bool IsShiftActive() const;
    void RequestShift();
    // 0 is driving. Steps 1..FoldSteps unfold, WalkStep walks, then the sequence folds.
    static constexpr uint16 FoldSteps = PaddlePhysics::StepsFor(1.2);
    static constexpr uint16 WalkStep = FoldSteps + 1;
    uint16 FormStep = 0;
    FPaddleShiftMotion Walker;
    FString ShiftHint() const;
    // Replaces the car's look (PaddleSkins.h). The chassis, wheel hubs, effect pools and boost light stay; only
    // visual-only parts change, so this is safe at any time, also in a paused match.
    void ApplySkin(const FPaddleCarSkin& Skin);
    int32 SeatModel = INDEX_NONE;
    USceneComponent* GetPresentationRoot() const { return PresentationRoot; }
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
    // On at least three wheels, as the reference counts it.
    bool IsDriving() const { return bOnGround; }
    bool IsBoosting() const { return bBoosting; }
    bool HasJumped() const { return bHasJumped; }
    bool HasFlipped() const { return bHasFlipped; }
    // The handbrake's analog value, 0..1: rises over 0.2 s while held and falls over 0.5 s.
    double GetSlideBlend() const { return Handbrake; }
    int32 GetWheelContacts() const { return WheelContacts; }
    // A jump, double jump or dodge is still available (the reference's HasFlipOrJump).
    bool HasFlipOrJump() const;
    static constexpr int32 ResetNoticeDuration = PaddlePhysics::StepsFor(.85);
    float ResetNotice() const { return float(ResetNoticeSteps) / ResetNoticeDuration; }
    // The front wheels' physical steering angle in radians, positive to the right.
    double GetSteerAngle() const { return Wheels[0].SteerAngle; }
    double GetBoostCharge() const { return BoostCharge; }
    // The supersonic state (speed reached, with its grace period after a small dip). The HUD chevrons and the
    // extra field of view follow it for the car being watched.
    bool IsSupersonic() const { return bSupersonic && !IsOut(); }
    // Seconds the car has been supersonic without a break.
    double GetSupersonicTime() const { return SupersonicTime; }
    // Supersonic lens progress, velocity-based boom offset and total boom length.
    double GetSupersonicPull() const { return SupersonicPull; }
    double GetCameraPullbackCm() const { return PullbackCm; }
    // Ball cam's focus above the car, as of the last camera update. The lens sits a boom length behind it.
    FVector GetBallCamFocus() const { return BallCamFocus; }
    // The boom length: from ball cam's focus above the car, or for car cam from the car.
    double GetCameraDistanceCm() const { return BoomLength; }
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
    bool RefillBoost(double Amount, bool bLarge = true);
    // A hit on the ball at Speed (cm/s) at Where. Other cars' hits play from the local player's car.
    void PlayContact(double Speed, const FVector& Where) const;
    void PlayGoal() const;
    // The spectators answering a big hit, 0..1, in this player's own mix.
    void PlayCrowd(double Level) const;
    // The ball bouncing off the arena at Speed (cm/s) at Where, heard from this car if a player drives it.
    void PlayBounce(double Speed, const FVector& Where) const;
    bool IsOrange() const { return bOrange; }
    void SetRival();
    bool HasUnlimitedBoost() const { return bUnlimitedBoost; }
    // Free Play's toggle. Turning it on fills the meter, which then stays full.
    void SetFreePlayBoost(bool bUnlimited)
    {
        if (bUnlimited && !bUnlimitedBoost) BoostCharge = MaxBoost;
        bUnlimitedBoost = bUnlimited;
    }
    void ConfigureMatch(bool bOrangeTeam, bool bInfiniteBoost)
    {
        bOrange = bOrangeTeam;
        if (bBot)
        {
            bMintBot = !bOrange;
            bCoverTeammate = false;
        }
        bUnlimitedBoost = bInfiniteBoost;
    }
    void ReceiveControls(const FPaddleControls& Input);
    FPaddleControls RemoteInput() const;
    const FPaddleControls& BotInput() const { return StepControls; }
    bool RemoteStalled(double Now) const { return LastPacket > 0 && Now - LastPacket > .5; }
    EPaddleBotLevel BotLevel = EPaddleBotLevel::Amateur;
    // A championship rival's own style. Without one the level decides.
    TOptional<FPaddleBotProfile> BotProfile;
    bool bCoverTeammate = false;
    bool IsBotDriver() const { return bBot; }
    // The bot defends the copper goal. On the mint side it plays the same way, turned round to defend the mint goal.
    void SetBotDriver(bool bMintSide = false) { bBot = true; bMintBot = bMintSide; }
    // Back to the player's own controls (after a test let the bot drive the player's car).
    void SetPlayerDriver() { bBot = bMintBot = false; StepControls = {}; JumpPressesUsed = Controls.JumpPresses; }
    bool IsOut() const { return bOut; }
    double GetRespawnDelay() const { return RespawnSteps * PaddlePhysics::StepSeconds; }
    // Inside the step: counts down a demolished car's wait. True on the step it may come back.
    bool StepRespawnWait();
    void SetRespawnPreview(FVector Location) { RespawnPreview = Location; }
    // Inside the step: puts the car back on the court on this step, at rest with a fresh tank. It stays hidden
    // until the shown car has caught up with the new spot.
    // From inside the step: to a spawn or kickoff spot at rest, hidden until the shown car has arrived there.
    void PlaceInStep(const FTransform& Start);
    // Where the camera and the view effects look from: the car, or where it was taken out until it is back.
    FTransform GetViewPose() const;
    // Advance the car by one fixed physics step, before the solve (the reference's _PreTickUpdate). The game mode
    // calls this from its physics tick, in a fixed order. Others are the bodies the wheels can rest on besides the court.
    void StepPhysics(double DeltaSeconds, const FPaddleCourtQuery& Court, APaddleBall* Ball, TArrayView<APaddleCar* const> Others,
        bool bCanDrive, bool bKickoff);
    // After the solve (the reference's _PostTickUpdate and _FinishPhysicsTick): queued bump impulses, the speed and
    // spin limits, the supersonic state and the bump cooldown.
    void FinishStep(double DeltaSeconds);
    // From the contact pass: the chassis touches the court with this surface normal (towards the car).
    void NoteWorldContact(const FVector& Normal) { bWorldContact = true; WorldContactNormal = Normal; }
    // From the contact pass: two cars touch at Point. Bumps and demolitions follow the reference (both ways round).
    // Returns the victim when one is demolished.
    static APaddleCar* ResolveCarContact(APaddleCar& First, APaddleCar& Second, const FVector& Point, bool bAllowDemo = true);
    void SetStepControls(const FPaddleControls& In) { StepControls = In; }
    PaddlePhysics::FBody* GetStepBody() const;
    Chaos::FGeometryParticleHandle* GetStepHandle() const;
    // Set the velocity from inside the next physics step, after any pending reset has arrived.
    void Launch(const FVector& Velocity);
    void ApplyPendingMove();
    bool IsSettling() const { return Pending.IsSettling(GetWorld()->GetTimeSeconds()); }
    // Take the car out of play on this step, back after the respawn delay. From inside the step only.
    void Demolish();
    // Scripted controls for the current step (PaddleScript.h), in place of the player's or the bot's. A held jump
    // counts as a press on the step it goes down. EndScript hands the car back.
    void SetScriptedControls(const FPaddleControls& Scripted);
    void EndScript();
    // The step state in the reference's terms, for traces.
    struct FPaddleCarSnapshot Snapshot() const;
    // Distance from a point to the chassis at the given pose, and the outward direction.
    double DistanceToBody(const FTransform& Pose, const FVector& Point, FVector& OutNormal) const;

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
    friend struct FPaddleCarView;
    friend class FPaddleGuestPrediction;
    bool bOrange = false;
    bool bRival = false;
    bool bBike = false;
    bool bBikeOverlay = false;
    bool bBikeAcceleration = false;
    double BikeLean = 0.0;
    double BikeTurn = 0.0;
    FVector SupportNormal = FVector::UpVector;
    FQuat WheelFrame(const FQuat& Rotation) const;
    FVector ProbeConnection(int32 Index) const;
    void UpdateBike(PaddlePhysics::FBody& Body, double Speed, double DeltaSeconds);
    FTransform AdjustPlacement(const FTransform& Start) const;
    bool bUnlimitedBoost = false;
    double LastPacket = -1;
    FPaddleBot Driver;
    bool bBot = false;
    bool bMintBot = false;
    // The bot's own jump button, held across steps like a gamepad's.
    bool bBotJumpHeld = false;
    bool bRemovePending = false;
    FVector DemolitionPoint = FVector::ZeroVector;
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
    void UpdateBoostVisuals(float DeltaSeconds, bool bShowBoost);
    void UpdatePlumes();
    void UpdateSpeedTrails();
    void ClearSpeedTrails();
#if WITH_DEV_AUTOMATION_TESTS
    friend class PaddleBaseline::FCapture;
    friend class FPaddleSunburstTest;
    friend class FPaddleAirPressureTest;
    friend class FPaddleAirPressureReviewTest;
    friend class FPaddleControlTest;
    friend class FPaddleBotWallTest;
    friend class FPaddleCameraMotionTest;
    friend class FPaddleOtherCarSoundTest;
    friend class FPaddleSupersonicTest;
    friend struct FPaddleTraceAccess;
#endif
    void ToggleBallCamera();
    void PressBallKey();
    void ReleaseBallKey();
    void UpdateCameraInput(float DeltaTime, const class APaddlePlayerController& Player);
    void UpdateRespawnView(float DeltaTime, const struct FPaddleCameraSettings& Settings);
    void ApplyCameraEffects(float DeltaTime, const FPaddleCameraSettings& Settings, FMinimalViewInfo& View);
    struct FChaseState
    {
        FRotator Orbit = FRotator::ZeroRotator;
        double TravelRatio = 0.;
        double Bank = 0.;
        // The tilt of the last surface, held in the air. The ground weight fades it into Bank.
        double Surface = 0.;
        FVector Correction = FVector::ZeroVector;
        double Side = 0.;
    };
    FVector ResolveChasePosition(FChaseState& State, const FVector& DesiredPosition, float DeltaTime);
    FVector GlideBallCamera(const FVector& Offset, const FVector& Pivot, const FVector& BallPosition, double FrameWide, double FrameHigh, float DeltaTime);
    void ResetGlide();
    void QueueJump();
    void DriveBot(const PaddlePhysics::FBody& Body, const FTransform& Pose, const APaddleBall& Ball,
        const FPaddleCourtQuery& Court, bool bKickoff, double DeltaSeconds);
    // The reference's vehicle update in its order: wheel rays and friction impulses first, then wheel settings
    // for the next step, air control, jumps and dodges, auto-roll, then suspension and friction, then boost.
    void CastWheels(PaddlePhysics::FBody& Body, const FPaddleCourtQuery& Court, TArrayView<const PaddlePhysics::FBody* const> Dynamic,
        double DeltaSeconds);
    void UpdateWheels(PaddlePhysics::FBody& Body, double ForwardSpeed, double DeltaSeconds);
    void UpdateAirTorque(PaddlePhysics::FBody& Body, bool bAirControl);
    void UpdateJump(PaddlePhysics::FBody& Body, bool bJumpPressed, double DeltaSeconds);
    void UpdateAutoFlip(PaddlePhysics::FBody& Body, bool bJumpPressed, double DeltaSeconds);
    void UpdateDoubleJumpOrFlip(PaddlePhysics::FBody& Body, bool bJumpPressed, double ForwardSpeed, double DeltaSeconds);
    void UpdateAutoRoll(PaddlePhysics::FBody& Body);
    void EnforceReferenceInertia(PaddlePhysics::FBody& Body);
    void ApplySuspensionAndFriction(PaddlePhysics::FBody& Body, double DeltaSeconds);
    void UpdateBoost(PaddlePhysics::FBody& Body, double DeltaSeconds);
    void ResetPractice();

    struct FBoostEmber
    {
        FVector Location = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Life = 0.0;
    };

    TArray<FBoostEmber> Embers;
    TArray<FTransform> EmberTransforms;
    int32 NextEmber = 0;
    double EmberDelay = 0.0;
    uint8 PadPickups = 0, SmallPadPickups = 0;
    uint8 ResetNoticeSteps = 0;
    double BoostCharge = StartingBoost;
    double BoostVisualStrength = 0.0;
    float BoostIntensity = 0;
    // Sampled each frame on the game thread, then handed to the steps of that frame by the game mode.
    FPaddleControls Controls;
    // What the current physics step uses.
    FPaddleControls StepControls;
    uint32 JumpPressesUsed = 0;
    // Results of the last step, for sound and visuals on the game thread.
    bool bBoosting = false;
    double Pedal = 0.0;
    enum class EPressure { Takeoff, AirJump, Landing, Stall };
    struct FPressureWave
    {
        EPressure Kind;
        FTransform Frame;
        double Strength;
        double Age = 0.;
    };
    void QueueSurfaceWave(const FQuat& Rotation, double Strength, EPressure Kind);
    void UpdateAirPressure(double Dt);
    void ClearAirPressure();
    TArray<FPressureWave> PendingWaves;
    TArray<FPressureWave> Waves;
    bool bCancelSweep = false;
    struct FSweepSample { FQuat Rotation; double Age; };
    TArray<FSweepSample> Sweep;
    TArray<FVector> AirVertices;
    TArray<FVector2D> AirStates, AirStyles;

    // The physical state of the step, named after the reference's CarState.
    struct FWheelState
    {
        bool bContact = false;
        bool bWorld = false;
        // The body under the wheel when it isn't the court (a ball or another car).
        const PaddlePhysics::FBody* Ground = nullptr;
        FVector Point = FVector::ZeroVector;
        FVector Normal = FVector::UpVector;
        double Length = 0.0;
        double RelativeSpeed = 0.0;
        double InvContactDot = 1.0;
        double Pushback = 0.0;
        // Set by UpdateWheels for the next step, as the reference keeps them on its wheel infos.
        double SteerAngle = 0.0;
        double EngineForce = 0.0;
        double Brake = 0.0;
        double LatFriction = 0.0;
        double LongFriction = 0.0;
        // Friction impulse found before this step's wheel update, applied with the suspension.
        FVector Impulse = FVector::ZeroVector;
    };
    FWheelState Wheels[4];
    int32 WheelContacts = 0;
    bool bOnGround = false;
    double Handbrake = 0.0;
    bool bJumping = false;
    bool bHasJumped = false;
    double JumpTime = 0.0;
    bool bHasDoubleJumped = false;
    bool bHasFlipped = false;
    bool bFlipping = false;
    double FlipTime = 0.0;
    double AirTime = 0.0;
    double AirTimeSinceJump = 0.0;
    // Dodge torque direction in car axes (x roll, y pitch), zero for a stall.
    FVector FlipTorque = FVector::ZeroVector;
    bool bAutoFlipping = false;
    double AutoFlipTimer = 0.0;
    double AutoFlipScale = 0.0;
    bool bWorldContact = false;
    FVector WorldContactNormal = FVector::UpVector;
    bool bBoostActive = false;
    double BoostingTime = 0.0;
    bool bSupersonic = false;
    double SupersonicTime = 0.0;
    // Velocity added after the solve (bumps), and the car this one last bumped with its cooldown.
    FVector VelocityCache = FVector::ZeroVector;
    const APaddleCar* BumpedCar = nullptr;
    double BumpCooldown = 0.0;
    // Demolished in the contact pass; the next step takes the body out.
    bool bDemolishPending = false;
    bool bScriptDriven = false;
    bool bScriptJumpHeld = false;
    // Rear-wheel trails: recent points per side and the wheel positions of the last recorded frame.
    // After any frame not on a surface, the next point starts a new run.
    TArray<FTrailPoint> TrailPoints[2];
    FVector TrailWheel[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FVector TrailNormal = FVector::UpVector;
    double TrailTime = 0.0;
    bool bTrailRecording = false;
    // Eased supersonic FOV bonus (0..1) and the signed stiffness offset in cm.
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
    bool bKeyboardCameraHeld = false;
    FVector2D Swivel = FVector2D::ZeroVector;
    FVector PreviousVelocity = FVector::ZeroVector;
    double ShakeStrength = 0.;
    double SpeedRatio = 0.;

    FVector RespawnPreview = FVector::ZeroVector;
    FVector DemoLocation = FVector::ZeroVector;
    FVector DemoStart = FVector::ZeroVector;
    FVector DemoTarget = FVector::ZeroVector;
    double DemoElapsed = 0.;
    double DemoDuration = 0.;
    int32 DemoSpot = INDEX_NONE;
    bool bDemoView = false;
    bool bCameraInitialized = false;
    bool bSwitchPending = false;
    float CameraSwitchRemaining = 0;
    FVector SwitchOffset = FVector::ZeroVector;
    FRotator SwitchRotation = FRotator::ZeroRotator;
    double SwitchOrbitYaw = 0.;
    double SwitchViewYaw = 0.;
    FChaseState Chase;
    FChaseState Rear;
    bool bRearInitialized = false;
    FRotator CameraView = FRotator::ZeroRotator;
    FVector BallCameraHeading = FVector::ForwardVector;
    FVector CameraOffset = FVector::ZeroVector;
    // Filtered car axes for the camera, so contact jitter on banks and walls doesn't shake the view.
    FVector CameraUp = FVector::UpVector;
    FVector CameraNose = FVector::ForwardVector;
    // Ball cam glide: orbit angle and its rate, the held world side, and how much the car shows its underside.
    double GlideAngle = 0.0;
    double GlideRate = 0.0;
    FVector GlideSide = FVector::ZeroVector;
    double GlideSurface = 0.0;
    // One weight for every surface rule of both cameras: 1 with wheel contact, 0 in the air or during a jump.
    double CameraGround = 1.0;
    // Where the wheels last touched, the surface normal there and the time since, for telling a dash from a takeoff.
    FVector CameraContact = FVector::ZeroVector;
    FVector CameraContactUp = FVector::UpVector;
    FVector CameraContactNose = FVector::ForwardVector;
    double CameraAirTime = 0.0;
    // The side last released, kept for a short while so a view that clears briefly mid-climb returns to it.
    FVector RecentGlideSide = FVector::ZeroVector;
    double RecentGlideAge = 0.0;
    // Ball cam: the eased view rotation and focus rise, the boom tilt it gives (for SHIFT-01), and the ball position it
    // last framed (to cut on a reset).
    FRotator BallCamRotation = FRotator::ZeroRotator;
    double BallCamRise = 0.0;
    FVector BallCamFocus = FVector::ZeroVector;
    double BoomLength = 0.0;
    double BallCamTilt = 0.0;
    FVector LastBallPosition = FVector::ZeroVector;

    UPROPERTY(VisibleAnywhere, Category = "Car")
    TObjectPtr<UBoxComponent> Chassis;

    friend struct FPaddleShift;
    TSharedPtr<FPaddleShift> Shift;
    Chaos::FImplicitObjectPtr DrivingShape;
    void UpdateMatchShape(PaddlePhysics::FBody& Body);
    void StepWalker(PaddlePhysics::FBody& Body, double Delta, const FPaddleCourtQuery& Court);
    UPROPERTY(Transient)
    TObjectPtr<UPaddleBoostComponent> BoostFX;

    // The skin's body parts hang here, at the chassis.
    FPaddleCarLayout VisualLayout;

    UPROPERTY()
    TObjectPtr<USceneComponent> PresentationRoot;

    UPROPERTY()
    TObjectPtr<USceneComponent> SkinRoot;

    UPROPERTY()
    TObjectPtr<UPaddleAudio> CourtAudio;

    // The other cars the local player hears, by mixer slot, and the state each car was last heard in.
    TWeakObjectPtr<APaddleCar> HeardCars[3];
    bool bHeardJump = false, bHeardDoubleJump = false, bHeardFlip = false, bHeardGround = true;
    FVector HeardVelocity = FVector::ZeroVector;
    void UpdateOtherCarSounds(bool bAudible);
public:
    const struct FPaddleSoundInputs& GetSoundInputs() const;
private:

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
    TObjectPtr<UProceduralMeshComponent> AirPressure;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GlowMaterial;
};

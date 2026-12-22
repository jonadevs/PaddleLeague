#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PaddleGameMode.h"
#include "PaddleNetworkStats.h"
#include "PaddleSeries.h"
#include "PaddleLan.generated.h"

// All active bodies at the beginning of a single 120 Hz step. Velocity is in cm/s,
// spin in rad/s. Positions alone cannot reconcile a hit or a spinning car.
USTRUCT()
struct FPaddleRigidFrame
{
    GENERATED_BODY()

    UPROPERTY()
    FVector_NetQuantize10 Position = FVector::ZeroVector;
    UPROPERTY()
    FRotator Rotation = FRotator::ZeroRotator;
    UPROPERTY()
    FVector_NetQuantize Velocity = FVector::ZeroVector;
    UPROPERTY()
    FVector_NetQuantize100 Spin = FVector::ZeroVector;

    void Capture(const PaddlePhysics::FBody& Body);
};

USTRUCT()
struct FPaddleCarView
{
    GENERATED_BODY()

    UPROPERTY()
    FPaddleRigidFrame Body;
    UPROPERTY()
    FVector_NetQuantize Preview = FVector::ZeroVector;
    UPROPERTY()
    uint16 Respawn = 0;
    UPROPERTY()
    uint16 FormStep = 0;
    UPROPERTY()
    uint32 WalkerState = 0;
    UPROPERTY()
    uint16 Boost = 0;
    // A counter survives skipped snapshots, even with unlimited fuel.
    UPROPERTY()
    uint8 PadPickups = 0;
    UPROPERTY()
    uint8 SmallPadPickups = 0;
    UPROPERTY()
    uint8 ResetNoticeSteps = 0;
    UPROPERTY()
    uint32 ConsumedJumps = 0;

    UPROPERTY()
    uint16 Sequence = 0;
    UPROPERTY()
    uint16 HeldSteps = 0;
    UPROPERTY()
    int8 Throttle = 0;
    UPROPERTY()
    int8 Steering = 0;
    UPROPERTY()
    int8 Pitch = 0;
    UPROPERTY()
    int8 Roll = 0;
    UPROPERTY()
    uint8 Buttons = 0;
    UPROPERTY()
    uint32 Jumps = 0;

    UPROPERTY()
    uint32 JumpAxes = 0;
    // Counts the times the lobby warm-up put this car on a starting spot, so a guest moves only that car.
    UPROPERTY()
    uint8 Placed = 0;
    void Capture(const APaddleCar& Car);
    void CaptureInput(const FPaddleControls& Driver);
};

USTRUCT()
struct FPaddlePhysicsFrame
{
    GENERATED_BODY()

    UPROPERTY()
    uint32 Step = 0;
    UPROPERTY()
    uint32 Round = 0;
    UPROPERTY()
    FPaddleCarView Cars[4];
    UPROPERTY()
    FPaddleRigidFrame Ball;
    // The same for the ball, after a warm-up goal.
    UPROPERTY()
    uint8 BallPlaced = 0;

    void Capture(const struct FPaddleBodies& Bodies);
};

USTRUCT()
struct FPaddleScore
{
    GENERATED_BODY()

    UPROPERTY()
    EDuelPhase Phase = EDuelPhase::Training;
    UPROPERTY()
    int32 Blue = 0;
    UPROPERTY()
    int32 Orange = 0;
    UPROPERTY()
    float Clock = 300;
    UPROPERTY()
    float PhaseTime = 0;
    UPROPERTY()
    bool bOvertime = false;
    UPROPERTY()
    bool bBlueScored = false;
    // Keep the crossing even after the live ball has bounced out of the pocket.
    UPROPERTY()
    FVector_NetQuantize GoalCrossing = FVector::ZeroVector;
    UPROPERTY()
    FPaddleReplayPlan Replay;
    UPROPERTY()
    uint8 KickoffLeads = 0;
    UPROPERTY()
    FPaddleMatchStats Stats;

    void Capture(const APaddleGameMode& Game);
};

// Host and guest ownership is stable across team changes.
UCLASS()
class APaddleLanState : public AGameStateBase
{
    GENERATED_BODY()

public:
    APaddleLanState();
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Tick(float DeltaSeconds) override;
    void EndPlay(const EEndPlayReason::Type Reason) override;
    void CaptureStep(const FPaddleBodies& Bodies, const FPaddleControls* Inputs);
    void NextRound() { ++Frame.Round; }
    void CarPlaced(int32 Seat) { ++Frame.Cars[Seat].Placed; }
    void BallPlaced() { ++Frame.BallPlaced; }
    // In the lobby warm-up, driving rather than in the lobby panel.
    bool OnPitch(int32 Seat) const;
    // The room's boost setting, or unlimited boost for everyone while the warm-up runs.
    void ApplyBoostRule();
    const FPaddlePhysicsFrame& LatestFrame() const { return Frame; }
    void Predict(const FPaddleControls& Controls, uint16 Sequence);
    void PresentPrediction(float DeltaSeconds);
    bool bShowNetwork = false;
    FPaddleNetworkStats NetworkStats;
    double CarCorrectionCm = 0;
    double BallCorrectionCm = 0;
    int32 UpdateGapMs = 0;
    // Only the waiting host displays a countdown, before a guest is connected.
    int32 ReservedSeconds = 0;
    void Publish(APaddleGameMode& Game, const FPaddleBodies& Bodies);
    int32 SeatOf(const APawn* Pawn) const;
    int32 LocalSeat() const;

    UPROPERTY(Replicated)
    TObjectPtr<APaddleCar> Cars[4];
    UPROPERTY(Replicated)
    TObjectPtr<APaddleBall> Ball;
    UPROPERTY(Replicated)
    FPaddleScore Score;
    UPROPERTY(Replicated)
    FPaddleLobby Lobby;
    // The host's lobby warm-up. Separate from Score, so no match phase stands for it.
    UPROPERTY(Replicated)
    FPaddleWarmup Warmup;
    UPROPERTY(Replicated)
    FPaddleSeries Series;
    UPROPERTY(Replicated)
    uint8 RematchVotes = 0;
    UPROPERTY(Replicated)
    uint8 LobbyVotes = 0;

    UPROPERTY()
    TObjectPtr<APaddleCourtStyle> ClientStyle;

private:
    UPROPERTY()
    TObjectPtr<APaddleArena> ClientArena;
    FPaddleCourtQuery ClientCourt;
    UPROPERTY(Replicated)
    FPaddlePhysicsFrame Frame;
    UPROPERTY(Replicated)
    uint64 AvailablePads = 0;
    UPROPERTY(Replicated)
    uint8 LastTouch = 0;

    friend class FPaddleGuestPrediction;
    void StartPrediction();
    class FPaddleGuestPrediction* Prediction = nullptr;

#if WITH_DEV_AUTOMATION_TESTS
    int32 SmokeStep = 0;
    double JumpStarted = 0;
    double LocalJumpMs = -1;
    double ServerJumpMs = -1;
    bool bCheckedLanding = false;
    double SoakStarted = 0.;
    double SoakLastUpdate = 0.;
    uint32 SoakFrame = 0;
    int32 SoakPulse = -1;
    int32 RapidStage = 0;
    bool bSawLocalMove = false;
    bool bSawServerMove = false;
    void RunSmokeTest();
    void RunDoublesTest();
    void RunFlexibleTest(int32 Humans, bool Uneven);
    void RunWarmupTest(int32 Humans);
#endif
    uint32 AppliedRevision = 0;
    void UpdateLobby();
    bool bReady = false;
    EDuelPhase LastPhase = EDuelPhase::Training;
    bool bWarmupGoal = false;
};

namespace PaddleLan
{
    APaddleCourtStyle* LocalStyle(UWorld* World);
    APaddleBall* LocalBall(UWorld* World);
}

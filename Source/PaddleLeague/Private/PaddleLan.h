#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PaddleGameMode.h"
#include "PaddleLan.generated.h"

// A single snapshot for the three interacting bodies. Only the host runs Chaos.
// Positions are in centimetres. Never interpolate across a kickoff or a respawn.
USTRUCT()
struct FPaddlePose
{
    GENERATED_BODY()

    UPROPERTY()
    FVector_NetQuantize10 Position = FVector::ZeroVector;
    UPROPERTY()
    FRotator Rotation = FRotator::ZeroRotator;

    void Capture(const FTransform& Pose);
    void Show(AActor& Actor, float Delta, bool bSnap) const;
};

USTRUCT()
struct FPaddleCarView
{
    GENERATED_BODY()

    UPROPERTY()
    FPaddlePose Pose;
    UPROPERTY()
    FVector_NetQuantize Velocity = FVector::ZeroVector;
    UPROPERTY()
    FVector_NetQuantize Preview = FVector::ZeroVector;
    UPROPERTY()
    uint16 Respawn = 0;
    UPROPERTY()
    uint8 Boost = 0;
    UPROPERTY()
    uint8 Jump = 0;
    UPROPERTY()
    int8 Steering = 0;
    UPROPERTY()
    bool bBoosting = false;
    UPROPERTY()
    bool bSupersonic = false;
    UPROPERTY()
    bool bOnGround = false;

    void Capture(const APaddleCar& Car);
    void Show(APaddleCar& Car, float Delta, bool bSnap) const;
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

    void Capture(const APaddleGameMode& Game);
};

// LAN only. References also identify the two team slots independently of possession order.
UCLASS()
class APaddleLanState : public AGameStateBase
{
    GENERATED_BODY()

public:
    APaddleLanState();
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Tick(float DeltaSeconds) override;
    void Publish(APaddleGameMode& Game, APaddleCar* Host, APaddleCar* Guest);
    bool SetVisualStyle(EPaddleVisualStyle Wanted, const FPaddleGraphicsDetail& Detail);

    UPROPERTY(Replicated)
    TObjectPtr<APaddleCar> Blue;
    UPROPERTY(Replicated)
    TObjectPtr<APaddleCar> Orange;
    UPROPERTY(Replicated)
    TObjectPtr<APaddleBall> Ball;
    UPROPERTY(Replicated)
    FPaddleScore Score;
    UPROPERTY(Replicated)
    uint8 RematchVotes = 0;

    UPROPERTY()
    TObjectPtr<APaddleCourtStyle> ClientStyle;

private:
    UPROPERTY()
    TObjectPtr<APaddleArena> ClientArena;
    UPROPERTY(Replicated)
    FPaddleCarView HostView;
    UPROPERTY(Replicated)
    FPaddleCarView GuestView;
    UPROPERTY(Replicated)
    FPaddlePose BallPose;
    UPROPERTY(Replicated)
    uint64 AvailablePads = 0;
    UPROPERTY(Replicated)
    uint8 LastTouch = 0;
    UPROPERTY(Replicated)
    uint8 HitSerial = 0;
    UPROPERTY(Replicated)
    uint8 BounceSerial = 0;
    UPROPERTY(Replicated)
    uint16 HitStrength = 0;
    UPROPERTY(Replicated)
    uint16 BounceStrength = 0;
    UPROPERTY(Replicated)
    uint32 Round = 0;

#if WITH_DEV_AUTOMATION_TESTS
    int32 SmokeStep = 0;
    void RunSmokeTest();
#endif
    bool bReady = false;
    uint32 ShownRound = 0;
    EDuelPhase LastPhase = EDuelPhase::Training;
};

namespace PaddleLan
{
    APaddleCourtStyle* LocalStyle(UWorld* World);
    APaddleBall* LocalBall(UWorld* World);
}

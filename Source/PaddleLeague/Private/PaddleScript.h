#pragma once

#include "CoreMinimal.h"
#include "PaddleCar.h"
#include <atomic>

class APaddleBall;
class APaddleGameMode;

// One car's state after a physics step, as RocketSim reports it: the centre of mass, not the box centre.
struct FPaddleCarSnapshot
{
    FVector Position = FVector::ZeroVector;
    FQuat Rotation = FQuat::Identity;
    FVector Velocity = FVector::ZeroVector;
    FVector Spin = FVector::ZeroVector;
    int32 WheelContacts = 0;
    bool bWheelContact[4] = {};
    bool bOnGround = false;
    bool bJumping = false;
    bool bHasJumped = false;
    bool bHasDoubleJumped = false;
    bool bHasFlipped = false;
    float ResetNotice = 0;
    bool bFlipAvailable = false;
    bool bFlipping = false;
    bool bAutoFlipping = false;
    bool bSupersonic = false;
    bool bBoosting = false;
    bool bOut = false;
    double Boost = 0.0;
    double Handbrake = 0.0;
    double AirTimeSinceJump = 0.0;
};

// Everything after one scripted step.
struct FPaddleTraceRow
{
    int64 Step = 0;
    FPaddleCarSnapshot Car;
    FPaddleCarSnapshot Rival;
    FVector BallPosition = FVector::ZeroVector;
    FVector BallVelocity = FVector::ZeroVector;
    FVector BallSpin = FVector::ZeroVector;
    int32 AvailablePads = 0;
};

// A scenario driven by physics step instead of by frame (P01): Setup places the bodies inside the first step,
// Player and Rival give the controls of every step from there, and the trace holds the state after each one.
// The same script gives the same trace at any frame rate. Jump is a held button: a press is the step it goes down.
struct FPaddleScript
{
    int64 Steps = 120;
    TFunction<void(APaddleGameMode& Game, APaddleCar& Car, APaddleCar* Rival, APaddleBall& Ball)> Setup;
    TFunction<FPaddleControls(int64 Step, const FPaddleTraceRow* Last)> Player;
    TFunction<FPaddleControls(int64 Step, const FPaddleTraceRow* Last)> Rival;
    // Optional, every step before the controls: pin, push or move bodies mid-script.
    TFunction<void(int64 Step, APaddleGameMode& Game, APaddleCar& Car, APaddleCar* Rival, APaddleBall& Ball)> Act;
    TArray<FPaddleTraceRow> Trace;
    // Set by the step once the last row is in. Read the trace only after that.
    std::atomic<bool> bDone{false};
    int64 Step = -1;
};

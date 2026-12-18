#pragma once

#include "CoreMinimal.h"
#include "PaddleMap.h"
#include "PaddleBot.generated.h"

UENUM()
enum class EPaddleBotLevel : uint8 { Rookie, Amateur, Pro, AllStar, Count };

const TCHAR* PaddleBotName(EPaddleBotLevel Level);

// What the bot sees each physics step: the step state of its car and the ball.
struct FPaddleBotView
{
    FVector Position = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    FVector Forward = FVector::ForwardVector;
    FVector Right = FVector::RightVector;
    FVector Up = FVector::UpVector;
    bool bDriving = false;
    bool bCover = false;
    double Boost = 0;
    EPaddleBotLevel Level = EPaddleBotLevel::Amateur;
    EPaddleMap Map = EPaddleMap::Standard;
    TConstArrayView<FSphere> Obstacles;
    FVector BallCenter = FVector::ZeroVector;
    FVector BallVelocity = FVector::ZeroVector;
    double LastCarHit = -1.0;
};

// The bot only supplies driving inputs. The same pawn simulates both cars.
struct FPaddleBot
{
    void Drive(const FPaddleBotView& View, bool bKickoff, double Delta);

    double Throttle = 0;
    double Steering = 0;
    bool bBoost = false;
    bool bSlide = false;
    bool bJump = false;
    double Pitch = 0;
    double Roll = 0;
    // The current waypoint and recovery timers, for traces in automation.
    FString Describe() const
    {
        return FString::Printf(TEXT("target (%.0f,%.0f) reverse %.2f escape %.2f stuck %.2f"),
            Target.X, Target.Y, ReverseTime, EscapeTime, StuckTime);
    }

private:
    enum class EMove : uint8 { None, Strike, Aerial };
    EMove Move = EMove::None;
    double MoveTime = 0;
    bool bDoubleJump = false;
    void PlayMove(const FPaddleBotView& View, double Delta);

    double StuckTime = 0;
    // Seconds of full throttle on the wheels without getting up to speed, as when shoving a car sideways.
    double BlockedTime = 0;
    FVector LastPosition = FVector::ZeroVector;
    double EscapeTime = 0;
    double ReverseTime = 0;
    double ReconsiderIn = 0;
    double PursuitTime = 0;
    double LastContact = -1;
    FVector Target = FVector::ZeroVector;
    bool bDefending = false;
    double TurnSide = 1;
};

#pragma once

#include "CoreMinimal.h"
#include "PaddleMap.h"
#include "PaddleBot.generated.h"

UENUM()
enum class EPaddleBotLevel : uint8 { Rookie, Amateur, Pro, AllStar, Count };

const TCHAR* PaddleBotName(EPaddleBotLevel Level);

// How well and in which manner a bot drives. ForLevel holds the four difficulty levels. A championship rival
// starts from one of those and changes a few values. Distances in cm, times in seconds, angles in radians.
struct FPaddleBotProfile
{
    static FPaddleBotProfile ForLevel(EPaddleBotLevel Level);

    // Time between two looks at the play, and the same within 8 m of the ball.
    double FarReaction = .10;
    double NearReaction = .05;
    // How far ahead to look when planning an intercept.
    double MaxLead = .95;
    bool bReadsRebounds = false;
    // Drive at the ball without lining up a shot, always or inside this distance.
    bool bChases = false;
    double CommitDistance = 360.;
    // Fall back once an incoming ball is past this share of the way to the own goal line.
    double DefendFrom = .17;
    // Move across to where a shot will cross the line. Every level does so on Split Goals.
    bool bCoversGoal = false;

    double MaxThrottle = 1.;
    // Scales the speeds for tight turns.
    double CornerPace = 1.;
    bool bSlides = true;
    double SlideTurn = 1.15;

    bool bBoosts = true;
    // Charge kept back except at kickoff and in defence. Below zero the bot never checks its tank.
    double BoostReserve = -1.;
    double BoostTurn = .15;
    double BoostRun = 933.;
    // Boost up to this speed, and up to the second one on long runs and in defence.
    double CruiseSpeed = 1660.;
    double SprintSpeed = 2300.;

    // Flips into ground shots and jumps for high balls.
    bool bJumps = false;
    // Latest time before contact at which a ground flip still starts. Zero for never.
    double StrikeWindow = .19;
    double AerialWindow = .65;
    // Climb per second of approach the bot trusts itself with, and the highest contact it tries.
    double AerialClimb = 510.;
    double AerialCeiling = 380.;
    double RaisedCeiling = 380.;
    bool bDoubleJumps = false;
};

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
    // Drives by this instead of the level when set.
    const FPaddleBotProfile* Profile = nullptr;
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

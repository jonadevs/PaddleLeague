#pragma once

#include "CoreMinimal.h"
#include "PaddleMap.h"
#include "PaddleMatchStats.generated.h"

USTRUCT()
struct FPaddlePlayerStats
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Goals = 0;
    UPROPERTY()
    int32 Assists = 0;
    UPROPERTY()
    int32 Saves = 0;
    UPROPERTY()
    int32 Shots = 0;
    UPROPERTY()
    int32 FastestKmh = 0;

    int32 Points() const { return 100 * Goals + 50 * (Assists + Saves) + 10 * Shots; }
};

// Replicate totals with the score. A returning driver needs no event history.
USTRUCT()
struct FPaddleMatchStats
{
    GENERATED_BODY()

    UPROPERTY()
    FPaddlePlayerStats Players[4];
    UPROPERTY()
    FGuid MatchId;
    UPROPERTY()
    int32 Scorer = INDEX_NONE;
    UPROPERTY()
    int32 Assist = INDEX_NONE;
    UPROPERTY()
    int32 OwnGoal = INDEX_NONE;
    UPROPERTY()
    int32 GoalKmh = 0;

    // Share MVP for an exact tie. No award for a scoreless contribution.
    uint8 MvpMask(uint8 WinningSeats) const;
};

// Only the host's fixed physics steps update the tracker. Seats survive a
// disconnect, while pawns and controllers can change when a guest rejoins.
struct FPaddleMatchTracker
{
    FPaddleMatchStats Stats;

    void Kickoff();
    void Touch(int32 Seat, bool Orange, double Time, EPaddleMap Map, const FVector& Position,
        const FVector& Before, const FVector& After);
    void Goal(bool BlueScored, double Time, double Speed);
    double LastTouchTime() const { return Last.Seat == INDEX_NONE ? -1. : Last.Time; }

    static bool OnTarget(bool Orange, EPaddleMap Map, FVector Position, FVector Velocity);

private:
    struct FTouch
    {
        int32 Seat = INDEX_NONE;
        bool Orange = false;
        double Time = 0.;
        bool Shot = false;
    };
    FTouch Last;
    FTouch Pass;
};

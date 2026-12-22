#pragma once

#include "CoreMinimal.h"
#include "PaddleWarmup.generated.h"

enum class EDuelPhase : uint8;
struct FPaddleLobby;

// The lobby warm-up. It is never a match phase: while it runs the match phase stays Training, and it can only open
// when no match, series or result is on hold. A paused match therefore can't turn into a warm-up, nor the reverse.
UENUM()
enum class EPaddleWarmup : uint8
{
    Closed, // not offered: switched off, offline, or a match is on hold, resuming or running
    Open,   // offered, but everyone is still in the lobby panel and the court stands still
    Live,   // at least one player is on the pitch
    Goal    // the ball went in. Everyone keeps driving until it returns to the middle
};

USTRUCT()
struct FPaddleWarmup
{
    GENERATED_BODY()

    UPROPERTY()
    EPaddleWarmup State = EPaddleWarmup::Closed;
    // Which side the last ball went in for, only for the message on the panel. Nothing counts these goals.
    UPROPERTY()
    bool bBlueScored = false;

    static constexpr double GoalSeconds = 1.;
    // Host only: steps until the ball returns.
    int32 GoalSteps = 0;

    bool IsOffered() const { return State != EPaddleWarmup::Closed; }
    bool IsRunning() const { return State == EPaddleWarmup::Live || State == EPaddleWarmup::Goal; }

    // The only rule for when the warm-up may be offered. bMatchHeld says that the host still keeps anything of a
    // match: its id, a result to return to, or a series score.
    static bool Allowed(const FPaddleLobby& Lobby, EDuelPhase Phase, bool bMatchHeld);
    // Follows the lobby. True when the players have just begun to drive.
    bool Update(bool bAllowed, bool bAnyoneDriving);
    // One physics step of the ball's rule. True when the ball returns to the middle now.
    bool StepBall(bool bScored, bool bBlue, bool bOutside);
};

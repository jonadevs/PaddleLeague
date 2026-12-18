#pragma once

#include "CoreMinimal.h"
#include "PaddleMatchStats.h"
#include "PaddleLobby.h"
#include "PaddleSeries.generated.h"

struct FPaddleScore;

// Only the host advances the series. Seats keep their identity across reconnects.
USTRUCT()
struct FPaddleSeries
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Blue = 0;
    UPROPERTY()
    int32 Orange = 0;
    UPROPERTY()
    FPaddleMatchStats Totals;
    UPROPERTY()
    int32 Remaining = 0;
    UPROPERTY()
    uint8 Arenas[3] = {};
    UPROPERTY()
    uint8 Votes[4] = {}; // One-based choice, zero until the driver votes.

    bool Complete(int32 BestOf) const { return FMath::Max(Blue, Orange) > BestOf / 2; }
    bool Record(const FPaddleLobby& Lobby, const FPaddleScore& Score);
    bool Vote(const FPaddleLobby& Lobby, int32 Seat, int32 Direction);
    int32 Count(int32 Choice) const;
    uint8 NextArena() const;
};

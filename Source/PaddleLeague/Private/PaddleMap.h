#pragma once

#include "CoreMinimal.h"
#include "PaddleMap.generated.h"

UENUM()
enum class EPaddleMap : uint8
{
    Standard, RaisedGoals, Reshuffle, SplitGoals, Count
};

// Discrete values keep mouse, gamepad and network settings identical.
USTRUCT()
struct FPaddleParkSettings
{
    GENERATED_BODY()

    UPROPERTY()
    uint8 Size = 100;
    UPROPERTY()
    uint8 Count = 12;
    UPROPERTY()
    uint8 Randomness = 0;

    static constexpr int32 Rows = 3;
    static constexpr int32 MaxStep(int32 Row) { return Row == 0 ? 8 : Row == 1 ? 6 : 10; }
    int32 Step(int32 Row) const
    {
        return Row == 0 ? (Size - 50) / 10 : Row == 1 ? Count / 2 - 1 : Randomness / 10;
    }
    void SetStep(int32 Row, int32 Value)
    {
        const int32 N = FMath::Clamp(Value, 0, MaxStep(Row));
        if (Row == 0) Size = 50 + 10 * N;
        if (Row == 1) Count = 2 + 2 * N;
        if (Row == 2) Randomness = 10 * N;
    }
    bool operator==(const FPaddleParkSettings&) const = default;
};

namespace PaddleMap
{
    inline EPaddleMap Cycle(EPaddleMap Current, int32 Direction = 1)
    {
        constexpr int32 Count = int32(EPaddleMap::Count);
        return EPaddleMap((int32(Current) + Count + Direction) % Count);
    }

    inline const TCHAR* Name(EPaddleMap Map)
    {
        switch (Map)
        {
        case EPaddleMap::RaisedGoals: return TEXT("Raised Goals");
        case EPaddleMap::Reshuffle: return TEXT("Reshuffle");
        case EPaddleMap::SplitGoals: return TEXT("Split Goals");
        default: return TEXT("Standard");
        }
    }
}

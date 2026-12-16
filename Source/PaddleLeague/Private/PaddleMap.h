#pragma once

#include "CoreMinimal.h"
#include "PaddleMap.generated.h"

UENUM()
enum class EPaddleMap : uint8
{
    Standard, RaisedGoals, Reshuffle, Count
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
        default: return TEXT("Standard");
        }
    }
}

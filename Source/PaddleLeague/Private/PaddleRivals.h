#pragma once

#include "CoreMinimal.h"
#include "PaddleBot.h"

// The seven championship opponents. Each one drives at the season's level, then leans one way.
struct FPaddleRival
{
    const TCHAR* Name;
    // A Garage model id. The team decides the paint.
    const TCHAR* Car;
    const TCHAR* Style;
    const TCHAR* About;
    const TCHAR* Hint;
    // Marks the driver in the championship screens.
    FColor Accent;
    // Only used for the fixtures nobody plays. 0 is an even driver, +1 clearly stronger.
    double Strength;
    void (*Lean)(FPaddleBotProfile& Profile);
};

namespace PaddleRivals
{
    constexpr int32 Count = 7;
    TConstArrayView<FPaddleRival> All();
    // Season driver 1 to 7. Driver 0 is the player.
    const FPaddleRival& Get(int32 Driver);
    FPaddleBotProfile Profile(int32 Driver, EPaddleBotLevel Level);
}

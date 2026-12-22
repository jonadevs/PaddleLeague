#pragma once

#include "CoreMinimal.h"

class APaddlePlayerController;

// Windows only. The session lives as long as the local controller, including pauses.
class FPaddlePlayStation
{
public:
    static TSharedPtr<FPaddlePlayStation> Start(APaddlePlayerController* Owner);
    // Runs the heavy (Low) and light (High) motor of this player's pad, 0..1. It stops by itself a moment after the
    // last call. False when no PlayStation pad is open or it cannot vibrate.
    static bool Rumble(const APaddlePlayerController& Owner, float Low, float High);
    virtual ~FPaddlePlayStation() = default;
};

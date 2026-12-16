#pragma once

#include "CoreMinimal.h"

class APaddlePlayerController;

// Windows only. The session lives as long as the local controller, including pauses.
class FPaddlePlayStation
{
public:
    static TSharedPtr<FPaddlePlayStation> Start(APaddlePlayerController* Owner);
    virtual ~FPaddlePlayStation() = default;
};

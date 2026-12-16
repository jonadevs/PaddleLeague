#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APaddlePlayerController;

namespace PaddleFreePlay
{
    enum class EAction : uint8 { Possession, Dribble, Pass, Launch, Defend };

    struct FShortcut
    {
        EAction Action;
        FKey Keyboard;
        FKey Pad;
        const TCHAR* PadLabel;
        const TCHAR* Label;
    };

    TConstArrayView<FShortcut> Shortcuts();
    bool HandlePress(APaddlePlayerController& Player, const FKey& Key);
}

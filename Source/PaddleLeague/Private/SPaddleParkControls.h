#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APaddlePlayerController;

class SPaddleParkControls final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleParkControls) {}
        SLATE_ARGUMENT(TWeakObjectPtr<APaddlePlayerController>, Player)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PaddleControlsHUD.generated.h"

UCLASS()
class APaddleControlsHUD : public AHUD
{
    GENERATED_BODY()

public:
    void DrawHUD() override;
};

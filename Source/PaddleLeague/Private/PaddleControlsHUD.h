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
    void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    TSharedPtr<class SWidget> Overlay;
    TWeakObjectPtr<class UGameViewportClient> OverlayViewport;
};

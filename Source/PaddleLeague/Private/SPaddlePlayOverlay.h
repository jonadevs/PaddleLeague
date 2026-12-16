#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class APaddlePlayerController;

enum class EPaddleOverlay { Play, Pause, Preview };

// Shared drawing for the viewport and the Video tab's live meter preview.
class SPaddlePlayOverlay : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddlePlayOverlay) : _Mode(EPaddleOverlay::Play) {}
        SLATE_ARGUMENT(TWeakObjectPtr<APaddlePlayerController>, Player)
        SLATE_ARGUMENT(EPaddleOverlay, Mode)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
        int32, const FWidgetStyle&, bool) const override;
    FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;
private:
    TWeakObjectPtr<APaddlePlayerController> Player;
    EPaddleOverlay Mode;
    int32 Pressed = INDEX_NONE;
};

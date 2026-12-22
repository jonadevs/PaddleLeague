#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class APaddlePlayerController;

namespace PaddleLobbyUI
{
    enum ERow { Ready, Team, Name, Arena, Map, Duration, Boost, Replays, Copy, Leave, Format, Garage, Difficulty, BlueBot, OrangeBot, SeriesLength, Rotation, BreakTime, TeamRotation, WarmUp, Drive, Remove1, Remove2, Remove3, Count };
}

class SPaddleLobby final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleLobby) {}
        SLATE_ARGUMENT(TWeakObjectPtr<APaddlePlayerController>, Player)
    SLATE_END_ARGS()
    void Construct(const FArguments& InArgs);
    bool SupportsKeyboardFocus() const override { return true; }
    FVector2D ComputeDesiredSize(float) const override { return {1280,720}; }
    int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32, const FWidgetStyle&, bool) const override;
    FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override;
    FReply OnKeyChar(const FGeometry&, const FCharacterEvent&) override;
    FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent&) override;
    FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override;
    void Tick(const FGeometry&, double, float) override;
private:
    TWeakObjectPtr<APaddlePlayerController> Player;
    TMap<FString, TSharedPtr<class FDeferredCleanupSlateBrush>> Previews;
    TSharedPtr<class FDeferredCleanupSlateBrush> Preview;
};

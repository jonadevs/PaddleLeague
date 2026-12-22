#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class APaddlePlayerController;

class SPaddleCareer final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleCareer) {}
        SLATE_ARGUMENT(APaddlePlayerController*, Player)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    bool SupportsKeyboardFocus() const override { return true; }
    FVector2D ComputeDesiredSize(float) const override { return {1280,720}; }
    int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
        int32, const FWidgetStyle&, bool) const override;
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override;
    FReply OnKeyChar(const FGeometry&, const FCharacterEvent&) override;
    FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent&) override;
    void Key(FKey Input);

private:
    TWeakObjectPtr<APaddlePlayerController> Player;
    enum { All, Singles, Doubles, Bot, WithBots, Uneven, Profile, Rename, Create, Back, Previous, Next, Count };
    int32 Focus = All;
    int32 Mode = All;
    int32 Page = 0;
    int32 Editing = INDEX_NONE;
    bool bFromResults = false;
    FString Draft;
    bool bInvalid = false;
    int32 Pages() const;
    int32 Hit(const FGeometry& G, const FPointerEvent& E) const;
    void Activate(int32 Index);
};

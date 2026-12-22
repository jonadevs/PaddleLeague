#pragma once

#include "CoreMinimal.h"
#include "PaddleBot.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

class APaddlePlayerController;

// The championship: standings, the next opponent, the last round's results and starting a new season.
class SPaddleChampionship final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleChampionship) {}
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
    FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent&) override;
    void Key(FKey Input);

    enum class EView : uint8 { Season, Setup, Confirm };
    enum EButton : int32 { Play, NewSeason, Back, Rookie, Amateur, Pro, AllStar, Begin, Keep, Replace, Count };
    EView GetView() const { return View; }
    int32 GetFocus() const { return Focus; }
    void Activate(int32 Index);

private:
    TWeakObjectPtr<APaddlePlayerController> Player;
    EView View = EView::Season;
    int32 Focus = Play;
    EPaddleBotLevel Level = EPaddleBotLevel::Amateur;
    FString Notice;
    FSlateBrush Venue;
    bool IsShown(int32 Index) const;
    void Open(EView Next);
    void StartSeason();
    void Move(FVector2f Direction);
    int32 Hit(const FGeometry& G, const FPointerEvent& E) const;
};

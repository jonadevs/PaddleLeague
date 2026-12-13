#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APaddlePlayerController;

class SPaddleControlsMenu : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddleControlsMenu) {}
        SLATE_ARGUMENT(APaddlePlayerController*, Player)
    SLATE_END_ARGS()

    void Construct(const FArguments& Arguments);
    bool SupportsKeyboardFocus() const override { return true; }
    FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    FReply OnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;

private:
    TSharedRef<SWidget> MakeTab(const TCHAR* Title, int32 Section);
    TSharedRef<SWidget> MakeTable(int32 First, int32 Last);
    TSharedRef<SWidget> MakeRow(int32 Row);
    TSharedRef<SWidget> MakePreference(const TCHAR* Title, int32 Index);
    TSharedRef<SWidget> MakeAction(const TCHAR* Title, int32 Row, bool bPrimary);
    FText GetStatus() const;

    TWeakObjectPtr<APaddlePlayerController> Player;
};

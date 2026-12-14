#include "SPaddleControlsMenu.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "PaddlePlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(232, 241, 252));
    const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(158, 177, 200));
    const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(141, 215, 251));
    const FLinearColor Blue = FLinearColor::FromSRGBColor(FColor(28, 91, 147));
    const FLinearColor Border = FLinearColor::FromSRGBColor(FColor(58, 76, 96));
    const FLinearColor Surface = FLinearColor::FromSRGBColor(FColor(28, 41, 58));
    const FLinearColor Selected = FLinearColor::FromSRGBColor(FColor(40, 76, 109));
    const FLinearColor White = FLinearColor::White;
    const FSlateColorBrush Scrim(FLinearColor(0.008f, 0.012f, 0.021f, 0.48f));
    const FSlateColorBrush Divider(Border);
    const FSlateRoundedBoxBrush Card(FLinearColor::FromSRGBColor(FColor(16, 24, 37, 234)), 20.0f, Border, 1.0f);
    const FSlateRoundedBoxBrush Rounded(White, 8.0f);

    const FButtonStyle QuietButton = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(FLinearColor::Transparent, 8.0f))
        .SetHovered(FSlateRoundedBoxBrush(Surface, 8.0f))
        .SetPressed(FSlateRoundedBoxBrush(Selected, 8.0f))
        .SetNormalPadding(FMargin(0))
        .SetPressedPadding(FMargin(0));

    FSlateFontInfo Font(int32 Size, bool bBold = false)
    {
        return FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size);
    }
}

void SPaddleControlsMenu::Construct(const FArguments& Arguments)
{
    Player = Arguments._Player;
    constexpr int32 DrivingCount = APaddlePlayerController::DrivingCount;
    constexpr int32 ControlCount = APaddlePlayerController::ControlCount;
    ChildSlot
    [
        SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SBorder).BorderImage(&Scrim)
        ]
        + SOverlay::Slot().Padding(22.0f)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(862.0f).HeightOverride(664.0f)
                [
                    SNew(SBorder).BorderImage(&Card).Padding(FMargin(29.0f, 24.0f, 29.0f, 22.0f))
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 17)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(1)
                            [
                                SNew(STextBlock).Text(FText::FromString(TEXT("Settings")))
                                .Font(Font(27, true)).ColorAndOpacity(Ink)
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)
                            [
                                SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
                                .OnClicked_Lambda([this]
                                {
                                    if (Player.IsValid()) Player->SwitchMode();
                                    return FReply::Handled();
                                })
                                [
                                    SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(15, 8)).BorderBackgroundColor(Blue)
                                    [
                                        SNew(STextBlock).Text_Lambda([this]
                                        {
                                            return FText::FromString(Player.IsValid() && Player->IsInDuel()
                                                ? TEXT("Leave for training   /   View") : TEXT("Play 1v1 vs bot   /   View"));
                                        }).Font(Font(12, true)).ColorAndOpacity(Ink)
                                    ]
                                ]
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                            [
                                MakeAction(TEXT("Close"), ControlCount + 1, false)
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 9, 0)
                            [
                                MakeTab(TEXT("Driving"), 0)
                            ]
                            + SHorizontalBox::Slot().AutoWidth()
                            [
                                MakeTab(TEXT("Aerial & camera"), 1)
                            ]
                            + SHorizontalBox::Slot().AutoWidth().Padding(9, 0, 0, 0)
                            [
                                MakeTab(TEXT("View & stick"), 2)
                            ]
                            + SHorizontalBox::Slot().AutoWidth().Padding(9, 0, 0, 0)
                            [
                                MakeTab(TEXT("Video"), 3)
                            ]
                        ]
                        + SVerticalBox::Slot().FillHeight(1)
                        [
                            SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return Player.IsValid() ? Player->GetMenuSection() : 0; })
                            + SWidgetSwitcher::Slot()
                            [
                                MakeTable(0, DrivingCount)
                            ]
                            + SWidgetSwitcher::Slot()
                            [
                                MakeTable(DrivingCount, ControlCount)
                            ]
                            + SWidgetSwitcher::Slot()
                            [
                                SNew(SVerticalBox)
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Camera distance"), APaddlePlayerController::DistanceRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Field of view"), APaddlePlayerController::FieldOfViewRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Stick dead zone"), APaddlePlayerController::DeadZoneRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Ball cam stiffness"), APaddlePlayerController::BallCamStiffnessRow)]
                                + SVerticalBox::Slot().AutoHeight().Padding(15, 20)
                                [
                                    SNew(STextBlock).Text(FText::FromString(TEXT("Higher stiffness switches cameras faster. Ball cam always aims at the ball.")))
                                    .Font(Font(13)).ColorAndOpacity(Muted)
                                ]
                            ]
                            + SWidgetSwitcher::Slot()
                            [
                                SNew(SVerticalBox)
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Display mode"), APaddlePlayerController::DisplayModeRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Resolution"), APaddlePlayerController::ResolutionRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Render scale"), APaddlePlayerController::RenderScaleRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Frame rate limit"), APaddlePlayerController::GameFpsRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("VSync"), APaddlePlayerController::VSyncRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Menu & background limit"), APaddlePlayerController::IdleFpsRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Show FPS"), APaddlePlayerController::ShowFpsRow)]
                                + SVerticalBox::Slot().AutoHeight().Padding(15, 10)
                                [
                                    SNew(STextBlock).AutoWrapText(true).Font(Font(13)).ColorAndOpacity(Muted)
                                    .Text_Lambda([this]
                                    {
                                        return Player.IsValid() ? FText::FromString(Player->GetRowDescription(Player->GetSelectedRow())) : FText::GetEmpty();
                                    })
                                ]
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 13, 0, 0)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 16, 0)
                            [
                                SNew(STextBlock).Text(this, &SPaddleControlsMenu::GetStatus).Font(Font(11))
                                .ColorAndOpacity(Muted).AutoWrapText(true)
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)
                            [
                                SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
                                .IsEnabled_Lambda([this]
                                {
                                    return Player.IsValid() && !Player->IsCapturingBinding()
                                        && Player->GetSelectedRow() < APaddlePlayerController::ControlCount;
                                })
                                .OnClicked_Lambda([this]
                                {
                                    if (Player.IsValid())
                                    {
                                        Player->ClearSelectedBinding();
                                    }
                                    return FReply::Handled();
                                })
                                [
                                    SNew(SBorder).BorderImage(&Rounded).BorderBackgroundColor(Surface).Padding(FMargin(13, 8))
                                    [SNew(STextBlock).Text(FText::FromString(TEXT("Clear binding"))).Font(Font(12, true)).ColorAndOpacity(Ink)]
                                ]
                            ]
                            + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 9, 0)
                            [
                                MakeAction(TEXT("Restore defaults"), ControlCount, false)
                            ]
                            + SHorizontalBox::Slot().AutoWidth()
                            [
                                MakeAction(TEXT("Resume"), ControlCount + 1, true)
                            ]
                        ]
                    ]
                ]
            ]
        ]
    ];
}

FReply SPaddleControlsMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Player.IsValid() && Player->IsControlsMenuOpen())
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, Event.GetInputDeviceId(), Event.GetKey(),
            Event.IsRepeat() ? IE_Repeat : IE_Pressed, FPlatformTime::Cycles64()));
        return FReply::Handled();
    }
    return SCompoundWidget::OnKeyDown(Geometry, Event);
}

FReply SPaddleControlsMenu::OnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
    if (Player.IsValid() && Player->IsControlsMenuOpen() && Event.GetKey().IsGamepadKey())
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, Event.GetInputDeviceId(), Event.GetKey(),
            Event.GetAnalogValue(), FApp::GetDeltaTime(), 1, FPlatformTime::Cycles64()));
        return FReply::Handled();
    }
    return SCompoundWidget::OnAnalogValueChanged(Geometry, Event);
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeTab(const TCHAR* Title, int32 Section)
{
    return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
        .OnClicked_Lambda([this, Section]
        {
            if (Player.IsValid())
            {
                Player->SelectMenuSection(Section);
            }
            return FReply::Handled();
        })
        [
            SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(15, 8))
            .BorderBackgroundColor_Lambda([this, Section] { return Player.IsValid() && Player->GetMenuSection() == Section ? Selected : Surface; })
            [
                SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(13, true)).ColorAndOpacity(Accent)
            ]
        ];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakePreference(const TCHAR* Title, int32 Row)
{
    const auto Step = [this, Row](int32 Direction)
    {
        return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
            .OnClicked_Lambda([this, Row, Direction]
            {
                if (Player.IsValid()) Player->AdjustPreference(Row, Direction);
                return FReply::Handled();
            })
            [
                SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(18, 5)).BorderBackgroundColor(Blue)
                [SNew(STextBlock).Text(FText::FromString(Direction > 0 ? TEXT("+") : TEXT("−"))).Font(Font(16, true)).ColorAndOpacity(Ink)]
            ];
    };
    return SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(15, 9))
        .BorderBackgroundColor_Lambda([this, Row] { return Player.IsValid() && Player->GetSelectedRow() == Row ? Selected : Surface; })
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(15)).ColorAndOpacity(Ink)]
            + SHorizontalBox::Slot().AutoWidth()[Step(-1)]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(184)
                [
                    SNew(STextBlock).Justification(ETextJustify::Center).Font(Font(15, true))
                    .ColorAndOpacity_Lambda([this, Row]
                    {
                        const bool bFixed = Row == APaddlePlayerController::ResolutionRow && Player.IsValid() && Player->IsResolutionFixed();
                        return FSlateColor(bFixed ? Muted : Accent);
                    })
                    .Text_Lambda([this, Row]
                    {
                        using FPlayer = APaddlePlayerController;
                        if (!Player.IsValid()) return FText::GetEmpty();
                        const FPaddlePreferences& P = Player->GetPreferences();
                        if (Row == FPlayer::DistanceRow) return FText::FromString(FString::Printf(TEXT("%.2f m"), P.CameraDistanceCm() * 0.01));
                        if (Row == FPlayer::FieldOfViewRow) return FText::FromString(FString::Printf(TEXT("%d°"), P.FieldOfView));
                        if (Row == FPlayer::GameFpsRow || Row == FPlayer::IdleFpsRow)
                        {
                            const bool bGame = Row == FPlayer::GameFpsRow;
                            const int32 FPS = bGame ? P.GameFPS : P.IdleFPS;
                            if (FPS == FPaddlePreferences::MatchMonitor) return FText::FromString(TEXT("Match monitor"));
                            if (FPS == 0) return FText::FromString(bGame ? TEXT("Uncapped") : TEXT("Off"));
                            return FText::FromString(FString::Printf(TEXT("%d FPS"), FPS));
                        }
                        if (Row == FPlayer::VSyncRow || Row == FPlayer::ShowFpsRow)
                            return FText::FromString((Row == FPlayer::VSyncRow ? P.bVSync : P.bShowFPS) ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::DisplayModeRow) return FText::FromString(FPaddlePreferences::GetDisplayModeLabel(P.DisplayMode));
                        if (Row == FPlayer::ResolutionRow) return FText::FromString(Player->GetResolutionLabel());
                        if (Row == FPlayer::RenderScaleRow) return FText::FromString(Player->GetRenderScaleLabel());
                        return FText::FromString(FString::Printf(TEXT("%d%%"), Row == FPlayer::DeadZoneRow ? P.DeadZonePercent : P.BallCamStiffness));
                    })
                ]
            ]
            + SHorizontalBox::Slot().AutoWidth()[Step(1)]
        ];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeTable(int32 First, int32 Last)
{
    TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SBorder).BorderImage(&Rounded).BorderBackgroundColor(Surface).Padding(FMargin(13, 8))
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1)
                [SNew(STextBlock).Text(FText::FromString(TEXT("Action"))).Font(Font(11, true)).ColorAndOpacity(Muted)]
                + SHorizontalBox::Slot().AutoWidth()
                [SNew(STextBlock).Text(FText::FromString(TEXT("Gamepad input"))).Font(Font(11, true)).ColorAndOpacity(Muted)]
            ]
        ];
    for (int32 Row = First; Row < Last; ++Row)
    {
        Rows->AddSlot().AutoHeight()
        [
            MakeRow(Row)
        ];
        Rows->AddSlot().AutoHeight()
        [
            SNew(SBox).HeightOverride(1.0f)
            [
                SNew(SBorder).BorderImage(&Divider).Padding(0)
            ]
        ];
    }
    return Rows;
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeRow(int32 Row)
{
    const EPaddleControl Control = static_cast<EPaddleControl>(Row);
    return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
        .OnClicked_Lambda([this, Row]
        {
            if (Player.IsValid())
            {
                Player->ActivateMenuRow(Row);
            }
            return FReply::Handled();
        })
        [
            SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(13, 5))
            .BorderBackgroundColor_Lambda([this, Row] { return Player.IsValid() && Player->GetSelectedRow() == Row
                ? Selected : FLinearColor::Transparent; })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                [
                    SNew(STextBlock).Text(FText::FromString(APaddlePlayerController::GetControlLabel(Control)))
                    .Font(Font(13, true)).ColorAndOpacity(Ink)
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBorder).BorderImage(&Rounded).BorderBackgroundColor(Surface).Padding(FMargin(10, 4))
                    [
                        SNew(STextBlock).Text_Lambda([this, Control, Row]
                        {
                            if (!Player.IsValid())
                            {
                                return FText::GetEmpty();
                            }
                            return FText::FromString(Player->GetSelectedRow() == Row && Player->IsCapturingBinding()
                                ? TEXT("Waiting for input") : APaddlePlayerController::GetBindingLabel(Player->GetBinding(Control)));
                        }).Font(Font(11, true)).ColorAndOpacity(Accent)
                    ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeAction(const TCHAR* Title, int32 Row, bool bPrimary)
{
    return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
        .OnClicked_Lambda([this, Row]
        {
            if (Player.IsValid())
            {
                Player->ActivateMenuRow(Row);
            }
            return FReply::Handled();
        })
        [
            SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(13, 8))
            .BorderBackgroundColor_Lambda([this, Row, bPrimary]
            {
                if (Player.IsValid() && Player->GetSelectedRow() == Row)
                {
                    return Selected;
                }
                return bPrimary ? Blue : Surface;
            })
            [
                SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(12, true)).ColorAndOpacity(bPrimary ? White : Ink)
            ]
        ];
}

FText SPaddleControlsMenu::GetStatus() const
{
    if (Player.IsValid() && Player->GetMenuSection() >= 2 && Player->GetMenuFeedback().IsEmpty())
    {
        return FText::FromString(TEXT("Adjust with Left / Right   •   Tab to switch"));
    }
    if (Player.IsValid() && Player->IsCapturingBinding())
    {
        return FText::FromString(TEXT("Press a gamepad input. Backspace cancels."));
    }
    if (Player.IsValid() && !Player->GetMenuFeedback().IsEmpty())
    {
        return FText::FromString(Player->GetMenuFeedback());
    }
    return FText::FromString(TEXT("LB / RB tabs   •   A select   •   Y clear"));
}

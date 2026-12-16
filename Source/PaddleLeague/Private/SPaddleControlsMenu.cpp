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
#include "Widgets/Layout/SScrollBox.h"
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
        .HAlign(HAlign_Left)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(776.0f).HeightOverride(698.0f)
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
                                .Visibility(Player.IsValid() && Player->IsHome() ? EVisibility::Collapsed : EVisibility::Visible)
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
                                            if (Player.IsValid() && Player->IsLan()) return FText::FromString(TEXT("Leave LAN match   /   View"));
                                            return FText::FromString(Player.IsValid() && Player->IsInDuel()
                                                ? TEXT("Leave for training   /   View") : TEXT("Play 1v1 vs bot   /   View"));
                                        }).Font(Font(12, true)).ColorAndOpacity(Ink)
                                    ]
                                ]
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                            [
                                SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
                                .Visibility(Player.IsValid() && Player->IsHome() ? EVisibility::Collapsed : EVisibility::Visible)
                                .OnClicked_Lambda([this] {
                                    if (Player.IsValid()) Player->RequestHome();
                                    return FReply::Handled();
                                })
                                [
                                    SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(13,8)).BorderBackgroundColor(Surface)
                                    [SNew(STextBlock).Text(FText::FromString(TEXT("Main Menu   /   M · X"))).Font(Font(12,true)).ColorAndOpacity(Ink)]
                                ]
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
                                MakeCameraTable()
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
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Visual style"), APaddlePlayerController::StyleRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Graphics quality"), APaddlePlayerController::QualityRow)]
                                + SVerticalBox::Slot().AutoHeight()[MakePreference(TEXT("Environment detail"), APaddlePlayerController::EnvironmentRow)]
                                + SVerticalBox::Slot().AutoHeight()
                                [
                                    SNew(SBox).Visibility_Lambda([this] {
                                        return Player.IsValid() && PaddleGraphics::HasGrass(Player->GetActiveVisualStyle())
                                            ? EVisibility::Visible : EVisibility::Collapsed;
                                    })[MakePreference(TEXT("Grass"), APaddlePlayerController::GrassRow)]
                                ]
                                + SVerticalBox::Slot().AutoHeight().Padding(15, 8)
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
                                SNew(STextBlock).Text(this, &SPaddleControlsMenu::GetStatus).AutoWrapText(true).Font(Font(11))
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
                                MakeAction(Player.IsValid() && Player->IsHome() ? TEXT("Back") : TEXT("Resume"), ControlCount + 1, true)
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

TSharedRef<SWidget> SPaddleControlsMenu::MakeCameraTable()
{
    using FPlayer = APaddlePlayerController;
    SAssignNew(CameraScroll, SScrollBox);
    const auto Add = [this](const TCHAR* Title, int32 Row)
    {
        const auto Widget = MakePreference(Title, Row);
        CameraRows.Add(Widget);
        CameraScroll->AddSlot().Padding(0, 0, 5, 2)[Widget];
    };
    Add(TEXT("Preset"), FPlayer::CameraPresetRow);
    Add(TEXT("Camera shake"), FPlayer::ShakeRow);
    Add(TEXT("Field of view"), FPlayer::FieldOfViewRow);
    Add(TEXT("Distance"), FPlayer::DistanceRow);
    Add(TEXT("Height"), FPlayer::HeightRow);
    Add(TEXT("Angle"), FPlayer::AngleRow);
    Add(TEXT("Stiffness"), FPlayer::BallCamStiffnessRow);
    Add(TEXT("Swivel speed"), FPlayer::SwivelRow);
    Add(TEXT("Transition speed"), FPlayer::TransitionRow);
    Add(TEXT("Invert swivel pitch"), FPlayer::InvertRow);
    Add(TEXT("Ball camera (keyboard)"), FPlayer::BallModeRow);
    Add(TEXT("Ball camera (controller)"), FPlayer::PadBallModeRow);
    Add(TEXT("Demo transition time"), FPlayer::DemoRow);
    Add(TEXT("Preview spawn transition time"), FPlayer::PreviewRow);
    Add(TEXT("Change spawn preview time"), FPlayer::PreviewChangeRow);
    Add(TEXT("Free look (controller)"), FPlayer::FreePadRow);
    Add(TEXT("Free look (mouse)"), FPlayer::FreeMouseRow);
    Add(TEXT("Only free look when ball cam is off"), FPlayer::FreeChaseRow);
    Add(TEXT("Free look smoothing"), FPlayer::FreeSmoothRow);
    Add(TEXT("Free look speed"), FPlayer::FreeSpeedRow);
    Add(TEXT("Free look acceleration"), FPlayer::FreeAccelerationRow);
    Add(TEXT("Free look deceleration"), FPlayer::FreeDecelerationRow);
    Add(TEXT("Free look deadzone"), FPlayer::FreeDeadZoneRow);
    Add(TEXT("Mouse free look deadzone"), FPlayer::MouseDeadZoneRow);
    Add(TEXT("Center dot"), FPlayer::DotRow);
    Add(TEXT("Stick dead zone"), FPlayer::DeadZoneRow);
    return CameraScroll.ToSharedRef();
}

void SPaddleControlsMenu::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
    SCompoundWidget::Tick(Geometry, Time, DeltaTime);
    const int32 Row = Player.IsValid() && Player->GetMenuSection() == 2
        ? Player->GetSelectedRow() - APaddlePlayerController::FirstPreference : INDEX_NONE;
    if (Row != LastRow && CameraRows.IsValidIndex(Row))
        CameraScroll->ScrollDescendantIntoView(CameraRows[Row], false, EDescendantScrollDestination::IntoView);
    LastRow = Row;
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
                SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(18, 2)).BorderBackgroundColor(Blue)
                [SNew(STextBlock).Text(FText::FromString(Direction > 0 ? TEXT("+") : TEXT("−"))).Font(Font(16, true)).ColorAndOpacity(Ink)]
            ];
    };
    return SNew(SBorder).BorderImage(&Rounded).Padding(FMargin(15, 4))
        .BorderBackgroundColor_Lambda([this, Row] { return Player.IsValid() && Player->GetSelectedRow() == Row ? Selected : Surface; })
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(15)).ColorAndOpacity(Ink)]
            + SHorizontalBox::Slot().AutoWidth()[Step(-1)]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(222)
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
                        const auto Active = Player->GetActiveVisualStyle();
                        const auto& Choice = P.GetGraphics(Active);
                        if (Row == FPlayer::StyleRow) return FText::FromString(PaddleStyle::GetName(Active));
                        if (Row == FPlayer::QualityRow) return FText::FromString(PaddleGraphics::GetPresetName(Choice.GetShownPreset()));
                        if (Row == FPlayer::GrassRow || Row == FPlayer::EnvironmentRow)
                        {
                            const auto Detail = PaddleGraphics::Resolve(Choice,Active);
                            const TCHAR* Grass[] = {TEXT("Flat"),TEXT("Sparse"),TEXT("Dense")};
                            const TCHAR* Level[] = {TEXT("Low"),TEXT("Medium"),TEXT("High")};
                            return FText::FromString(Row == FPlayer::GrassRow ? Grass[Detail.Grass] : Level[Detail.Environment]);
                        }
                        if (Row == FPlayer::CameraPresetRow) return FText::FromString(P.CameraPresetName());
                        if (Row == FPlayer::ShakeRow) return FText::FromString(P.bCameraShake ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::FieldOfViewRow) return FText::FromString(FString::Printf(TEXT("%d°"), P.FieldOfView));
                        if (Row == FPlayer::DistanceRow) return FText::FromString(FString::Printf(TEXT("%d"), P.Distance));
                        if (Row == FPlayer::HeightRow) return FText::FromString(FString::Printf(TEXT("%d"), P.CameraHeight));
                        if (Row == FPlayer::AngleRow) return FText::FromString(FString::Printf(TEXT("%d°"), P.CameraAngle));
                        if (Row == FPlayer::BallCamStiffnessRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.BallCamStiffness * 0.01));
                        if (Row == FPlayer::SwivelRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.SwivelSpeed * 0.1));
                        if (Row == FPlayer::TransitionRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.TransitionSpeed * 0.1));
                        if (Row == FPlayer::InvertRow) return FText::FromString(P.bInvertSwivel ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::BallModeRow) return FText::FromString(P.bHoldBallCam ? TEXT("Hold") : TEXT("Toggle"));
                        if (Row == FPlayer::PadBallModeRow) return FText::FromString(P.bHoldPadBallCam ? TEXT("Hold") : TEXT("Toggle"));
                        if (Row == FPlayer::DemoRow) return FText::FromString(FString::Printf(TEXT("%.2f s"), P.DemoTime * 0.01));
                        if (Row == FPlayer::PreviewRow) return FText::FromString(FString::Printf(TEXT("%.2f s"), P.PreviewTime * 0.01));
                        if (Row == FPlayer::PreviewChangeRow) return FText::FromString(FString::Printf(TEXT("%.2f s"), P.PreviewChangeTime * 0.01));
                        if (Row == FPlayer::FreePadRow) return FText::FromString(P.bFreePad ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::FreeMouseRow) return FText::FromString(P.bFreeMouse ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::FreeChaseRow) return FText::FromString(P.bFreeChaseOnly ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::FreeSmoothRow) return FText::FromString(P.bFreeSmooth ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::FreeSpeedRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.FreeSpeed * 0.1));
                        if (Row == FPlayer::FreeAccelerationRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.FreeLookRate(P.FreeAcceleration)));
                        if (Row == FPlayer::FreeDecelerationRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.FreeLookRate(P.FreeDeceleration)));
                        if (Row == FPlayer::FreeDeadZoneRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.FreeDeadZone * 0.01));
                        if (Row == FPlayer::MouseDeadZoneRow) return FText::FromString(FString::Printf(TEXT("%.2f"), P.MouseDeadZone * 0.01));
                        if (Row == FPlayer::DotRow) return FText::FromString(P.bCenterDot ? TEXT("On") : TEXT("Off"));
                        if (Row == FPlayer::DeadZoneRow) return FText::FromString(FString::Printf(TEXT("%d%%"), P.DeadZonePercent));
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
                        return FText::GetEmpty();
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
        if (Player->GetMenuSection() == 2)
        {
            const FString Hint = Player->GetRowDescription(Player->GetSelectedRow());
            if (!Hint.IsEmpty()) return FText::FromString(Hint);
        }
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

namespace
{
    // One coordinate system for drawing and hit testing, including ultrawide windows.
    struct FHomeLayout
    {
        float Scale;
        FVector2f Size;
        FVector2f Origin;
        FHomeLayout(const FGeometry& G, bool bConfirm)
        {
            Size = FVector2f(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1280, Size.Y / 720));
            Size /= Scale;
            Origin = bConfirm ? (Size - FVector2f(504, 200)) * .5f : FVector2f(64, (Size.Y - 720) * .5f + 289);
        }

        FVector2f Button(int32 Index, bool bConfirm) const
        {
            return Origin + (bConfirm ? FVector2f(30 + Index * 228, 106) : FVector2f(0, Index * 70));
        }
    };
}

void SPaddleHome::Construct(const FArguments& Arguments)
{
    Player = Arguments._Player;
    SetCanTick(false);
}

int32 SPaddleHome::Hit(const FGeometry& Geometry, const FPointerEvent& Event) const
{
    const bool bConfirm = Player.IsValid() && Player->IsConfirmingLeave();
    const FHomeLayout Layout(Geometry, bConfirm);
    const FVector2f Cursor = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) / Layout.Scale;
    for (int32 I = 0; I < (bConfirm ? 2 : 4); ++I)
    {
        const auto Point = Cursor - Layout.Button(I, bConfirm);
        if (Point.Y >= 0 && Point.Y < 58 && Point.X >= 0 && Point.X < (bConfirm ? 216 : 316)) return I;
    }
    return INDEX_NONE;
}

FReply SPaddleHome::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    Pressed = Hit(G, E);
    if (Pressed != INDEX_NONE) Player->HighlightHome(Pressed);
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPaddleHome::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
    if (E.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
    if (Player.IsValid() && Pressed != INDEX_NONE && Pressed == Hit(G, E)) Player->ChooseHome(Pressed);
    Pressed = INDEX_NONE;
    return FReply::Handled().ReleaseMouseCapture();
}

FReply SPaddleHome::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetCursorDelta().IsNearlyZero()) return FReply::Unhandled();
    if (HasMouseCapture())
    {
        if (Pressed == INDEX_NONE) Player->OrbitBy(-.34f * E.GetCursorDelta().X);
    }
    else if (const int32 Hover = Hit(G, E); Hover != INDEX_NONE) Player->HighlightHome(Hover);
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled();
}

FReply SPaddleHome::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.IsRepeat() ? IE_Repeat : IE_Pressed, FPlatformTime::Cycles64()));
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled();
}

FReply SPaddleHome::OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent& E)
{
    if (!Player.IsValid() || !E.GetKey().IsGamepadKey()) return FReply::Unhandled();
    Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.GetAnalogValue(), FApp::GetDeltaTime(), 1, FPlatformTime::Cycles64()));
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled();
}

int32 SPaddleHome::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
    if (!Player.IsValid()) return Layer;
    const bool bConfirm = Player->IsConfirmingLeave();
    const FHomeLayout Layout(G, bConfirm);
    const auto O = Layout.Origin;
    const FLinearColor Navy(.003f, .016f, .043f);
    const FLinearColor Ice(.27f, .84f, 1.f);
    const auto Geo = [&](FVector2f Pos, FVector2f Size, float Shear = 0.f)
    {
        return G.ToPaintGeometry(Size, FSlateLayoutTransform(Layout.Scale, Pos * Layout.Scale),
            FSlateRenderTransform(FShear2D(Shear, 0.f)), FVector2f(.5f, .5f));
    };
    const auto Box = [&](FVector2f Pos, FVector2f Size, FLinearColor Color, float Shear = 0.f)
    {
        FSlateDrawElement::MakeBox(Out, ++Layer, Geo(Pos, Size, Shear), FCoreStyle::Get().GetBrush("WhiteBrush"),
            ESlateDrawEffect::None, Color);
    };
    const auto Label = [&](FVector2f Pos, const TCHAR* Text, int32 Points, FLinearColor Color, float Shear)
    {
        FSlateDrawElement::MakeText(Out, ++Layer, Geo(Pos, {510, float(Points * 1.55)}, Shear),
            FString(Text), Font(Points, true), ESlateDrawEffect::None, Color);
    };
    const int32 Active = Player->GetHomeChoice();
    if (bConfirm)
    {
        Box({0,0}, Layout.Size, {.002f,.005f,.016f,.7f});
        Box(O, {504,200}, Navy);
        Box(O, {504,4}, Ice);
        Label(O + FVector2f(34,30), TEXT("Leave this match?"), 26, White, 0);
        for (int32 I = 0; I < 2; ++I)
        {
            const auto B = Layout.Button(I, true);
            Box(B, {216,58}, Active == I ? Ice : Surface);
            Label(B + FVector2f(I ? 43 : 82, 12), I ? TEXT("Leave match") : TEXT("Stay"),
                16, Active == I ? Navy : White, 0);
        }
        return Layer;
    }

    FSlateDrawElement::MakeGradient(Out, ++Layer, Geo({0,0}, {670, Layout.Size.Y}),
        {FSlateGradientStop(FVector2f(0,0), Navy),
         FSlateGradientStop(FVector2f(210,0), {.003f,.016f,.043f,.90f}),
         FSlateGradientStop(FVector2f(670,0), {.003f,.016f,.043f,0})}, Orient_Vertical);
    Label(O + FVector2f(8,-221), TEXT("PADDLE"), 66, White, -.32f);
    Label(O + FVector2f(0,-153), TEXT("LEAGUE"), 66, Ice, -.32f);
    Box(O + FVector2f(-12,-187), {40,4}, White, -.32f);
    Box(O + FVector2f(328,-92), {39,4}, Ice, -.32f);

    const TCHAR* Titles[] = {TEXT("Free Play"), TEXT("Play 1v1"), TEXT("Settings"), TEXT("Quit")};
    for (int32 I = 0; I < 4; ++I)
    {
        const auto B = Layout.Button(I, false);
        const bool bSelected = I == Active;
        const auto Color = bSelected ? Navy : White;
        if (bSelected)
        {
            Box(B, {316,58}, Ice, -.39f);
            Box(B - FVector2f(14,0), {5,58}, {.02f,.91f,1.f}, -.39f);
        }
        if (I < 3) Box(B + FVector2f(0,64), {289,1}, {1,1,1,.25f});
        Label(B + FVector2f(74,7), Titles[I], 22, Color, -.20f);
        const auto Stroke = [&](TArray<FVector2f> Points, float Width = 3.f)
        {
            FSlateDrawElement::MakeLines(Out, ++Layer, Geo(B + FVector2f(33,29), {310,58}),
                MoveTemp(Points), ESlateDrawEffect::None, Color, true, Width);
        };
        if (bSelected)
        {
            for (float X : {237.f, 250.f}) Stroke({{X,-9},{X+9,0},{X,9}}, 4);
        }
        if (I == 0) Stroke({{-8,-12},{12,0},{-8,12},{-8,-12}}, 4);
        if (I == 1)
        {
            for (float S : {-1.f,1.f})
            {
                Stroke({{-7*S,14},{9*S,-14},{22*S,-6},{16*S,4},{3*S,-4}}, 2);
                Stroke({{6*S,-9},{19*S,-1}}, 2);
                Stroke({{15*S,-10},{10*S,0}}, 2);
            }
        }
        if (I == 2)
        {
            for (float Y : {-11.f,0.f,11.f})
            {
                const float X = Y == 0 ? 6 : -6;
                Stroke({{-17,Y},{X-4,Y}}, 2);
                Stroke({{X+4,Y},{17,Y}}, 2);
                Stroke({{X-4,Y},{X,Y-4},{X+4,Y},{X,Y+4},{X-4,Y}}, 2);
            }
        }
        if (I == 3)
        {
            TArray<FVector2f> Arc;
            for (int32 J = 0; J <= 28; ++J)
            {
                const float A = .62f + J * (UE_TWO_PI - 1.24f) / 28;
                Arc.Emplace(13 * FMath::Sin(A), -13 * FMath::Cos(A));
            }
            Stroke(MoveTemp(Arc));
            Stroke({{0,-16},{0,-1}});
        }
    }
    return Layer;
}

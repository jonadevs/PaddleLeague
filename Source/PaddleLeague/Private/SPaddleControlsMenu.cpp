#include "SPaddleControlsMenu.h"
#include "SPaddlePlayOverlay.h"
#include "PaddleTouring.h"
#include "PaddleDrillPreview.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputKeyEventArgs.h"
#include "Widgets/SLeafWidget.h"
#include "Misc/App.h"
#include "PaddlePlayerController.h"
#include "PaddleCareer.h"
#include "PaddleChampionship.h"
#include "PaddleRivals.h"
#include "PaddleSkins.h"
#include "PaddleBoost.h"
#include "PaddleOnline.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "Engine/World.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

extern ENGINE_API float GAverageFPS;

namespace
{
    using FPlayer = APaddlePlayerController;
    constexpr int32 SwitchModeAction = -1;
    constexpr int32 HomeAction = -2;
    constexpr int32 ClearAction = -3;
    // Binding rows: one action, then its Main and Backup slots for the device in use.
    constexpr float BindingRowHeight = 36.f;
    constexpr float BindingCellWidth = 132.f;
    constexpr float BindingCellGap = 8.f;
    constexpr float BindingTrailing = 8.f;
    constexpr float PreferenceRowHeight = 40.f;
    // Six sliders fill the 324 px table without scrolling.
    constexpr float AudioRowHeight = 53.f;
    using Touring::Cream;
    using Touring::Honey;
    using Touring::Pine;
    using Touring::Muted;
    using Touring::Surface;
    using Touring::Font;
    const FSlateRoundedBoxBrush PromptOutline(FLinearColor::Transparent, 7.f, Cream, 1.6f);
    const FSlateRoundedBoxBrush DarkPrompt(FLinearColor::Transparent, 7.f, Pine, 1.6f);
    const FSlateRoundedBoxBrush CardOutline(FLinearColor::Transparent, 12.f, Honey, 2.f);
    const FSlateColorBrush Solid(Cream);
    const FSlateColorBrush Scrim(Pine.CopyWithNewOpacity(.69f));
    const FSlateColorBrush Fallback(Pine.CopyWithNewOpacity(.88f));
    const FSlateColorBrush Divider(FLinearColor(1,1,1,.28f));
    const FSlateRoundedBoxBrush Thumb(Honey,4);
    const FScrollBarStyle ScrollStyle = FScrollBarStyle().SetVerticalBackgroundImage(Divider)
        .SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDraggedThumbImage(Thumb);
    const FButtonStyle QuietButton = FButtonStyle()
        .SetNormal(FSlateColorBrush(FLinearColor::Transparent))
        .SetHovered(FSlateRoundedBoxBrush(Honey.CopyWithNewOpacity(.12f),12.f))
        .SetPressed(FSlateRoundedBoxBrush(Honey.CopyWithNewOpacity(.23f),12.f))
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));

    TSharedRef<SWidget> Rule(const FSlateBrush& Brush = Divider)
    {
        return SNew(SImage).Image(&Brush).Visibility(EVisibility::HitTestInvisible);
    }

    class SStickPreview : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SStickPreview) {}
            SLATE_ARGUMENT(TWeakObjectPtr<FPlayer>, Player)
        SLATE_END_ARGS()

        void Construct(const FArguments& Args)
        {
            Owner = Args._Player;
            SetCanTick(false);
            ForceVolatile(true);
        }

        FVector2D ComputeDesiredSize(float) const override { return {592,333}; }

        int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
            FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
        {
            if (!Owner.IsValid()) return Layer;
            const auto& P = Owner->GetPreferences();
            const auto Raw = Owner->GetMenuStick();
            const auto Ground = P.StickResponse(Raw, false);
            const auto Air = P.StickResponse(Raw, true);
            using Vec = FVector2f;
            const auto Label = [&](Vec At, const FString& Text, int32 Size, FLinearColor Ink, float Width = 172.f)
            {
                Touring::Label(G,Out,Layer,1.f,At,Text,Font(Size),Ink,Width);
            };
            const auto Line = [&](TArray<Vec> Points, FLinearColor Ink, float Width)
            {
                FSlateDrawElement::MakeLines(Out,++Layer,G.ToPaintGeometry(),MoveTemp(Points),ESlateDrawEffect::None,Ink,true,Width);
            };
            const auto Marker = [&](Vec At, FLinearColor Ink)
            {
                static const FSlateRoundedBoxBrush Dot(FLinearColor::White,7.f);
                FSlateDrawElement::MakeBox(Out,++Layer,G.ToPaintGeometry(Vec(14,14),FSlateLayoutTransform(At-Vec(7,7))),
                    &Dot,ESlateDrawEffect::None,Ink);
            };
            const auto Guide = Muted.CopyWithNewOpacity(.45f);
            const auto Plot = [&](float X, const TCHAR* Name, FVector2D Value, FLinearColor Ink, bool Square)
            {
                const Vec Origin(X,146);
                constexpr float R = 68;
                Label({X,41},Name,15,Ink);
                Line({Origin-Vec(R,0),Origin+Vec(R,0)},Guide,1);
                Line({Origin-Vec(0,R),Origin+Vec(0,R)},Guide,1);
                TArray<Vec> Border;
                if (Square)
                    Border = {Origin+Vec(-R,-R),Origin+Vec(R,-R),Origin+Vec(R,R),Origin+Vec(-R,R),Origin+Vec(-R,-R)};
                else
                    for (int32 I=0; I<=64; ++I) Border.Add(Origin + Vec(FMath::Cos(I*PI/32),FMath::Sin(I*PI/32))*R);
                Line(MoveTemp(Border),Guide,2);
                const Vec Tip = Origin + Vec(Value.X,-Value.Y)*R;
                Line({Origin,Tip},Ink,3);
                Marker(Tip,Ink);
                Label({X,243},FString::Printf(TEXT("X %.2f   Y %.2f"),Value.X,Value.Y),13,Cream);
            };

            FSlateDrawElement::MakeBox(Out,++Layer,G.ToPaintGeometry(),FCoreStyle::Get().GetBrush("WhiteBrush"),
                ESlateDrawEffect::None,Pine);
            Plot(106,TEXT("Left stick"),Raw,Cream,false);
            Plot(486,TEXT("Aerial"),Air,Honey,P.StickShape == EPaddleStickShape::Square);
            Label({296,41},TEXT("Steering"),15,Honey);
            Line({{228,146},{364,146}},Guide,3);
            Line({{296,136},{296,156}},Guide,2);
            const Vec Tip(296+68*Ground.X,146);
            Line({{296,146},Tip},Honey,4);
            Marker(Tip,Honey);
            Label({296,243},FString::Printf(TEXT("X %.2f"),Ground.X),13,Cream);
            const TCHAR* Key = !Owner->UsesMenuGamepad() ? TEXT("Enter") : Owner->UsesPlayStation() ? TEXT("Cross") : TEXT("A");
            const FString Hint = Owner->IsTestingStick() ? TEXT("Finish test     ·     D-pad adjusts settings") : TEXT("Test left stick");
            Label({296,292},FString(Key)+TEXT("    ")+Hint,15,Owner->IsTestingStick() ? Honey : Cream,535);
            return Layer;
        }
    private:
        TWeakObjectPtr<FPlayer> Owner;
    };

    // Each label names its row, so reordering the rows cannot shift the labels.
    struct FRowLabel { int32 Row; const TCHAR* Label; };
    constexpr FRowLabel RowLabels[] = {
        {FPlayer::CameraPresetRow, TEXT("Preset")},
        {FPlayer::ShakeRow, TEXT("Camera shake")},
        {FPlayer::FieldOfViewRow, TEXT("Field of view")},
        {FPlayer::DistanceRow, TEXT("Distance")},
        {FPlayer::HeightRow, TEXT("Height")},
        {FPlayer::AngleRow, TEXT("Angle")},
        {FPlayer::BallCamStiffnessRow, TEXT("Stiffness")},
        {FPlayer::SwivelRow, TEXT("Swivel speed")},
        {FPlayer::TransitionRow, TEXT("Transition speed")},
        {FPlayer::InvertRow, TEXT("Invert swivel pitch")},
        {FPlayer::BallModeRow, TEXT("Ball camera (keyboard)")},
        {FPlayer::PadBallModeRow, TEXT("Ball camera (controller)")},
        {FPlayer::DemoRow, TEXT("Demo transition time")},
        {FPlayer::PreviewRow, TEXT("Preview spawn transition time")},
        {FPlayer::PreviewChangeRow, TEXT("Change spawn preview time")},
        {FPlayer::DotRow, TEXT("Center dot")},
        {FPlayer::SteeringSensitivityRow, TEXT("Steering sensitivity")},
        {FPlayer::AerialSensitivityRow, TEXT("Aerial sensitivity")},
        {FPlayer::StickShapeRow, TEXT("Stick response")},
        {FPlayer::DeadZoneRow, TEXT("Stick dead zone")},
        {FPlayer::VibrationRow, TEXT("Vibration")},
        {FPlayer::DisplayModeRow, TEXT("Display mode")},
        {FPlayer::ResolutionRow, TEXT("Resolution")},
        {FPlayer::RenderScaleRow, TEXT("Render scale")},
        {FPlayer::GameFpsRow, TEXT("Frame rate limit")},
        {FPlayer::VSyncRow, TEXT("VSync")},
        {FPlayer::IdleFpsRow, TEXT("Menu & idle FPS")},
        {FPlayer::ShowFpsRow, TEXT("Show FPS")},
        {FPlayer::QualityRow, TEXT("Graphics quality")},
        {FPlayer::EnvironmentRow, TEXT("Environment detail")},
        {FPlayer::GrassRow, TEXT("Grass")},
        {FPlayer::BoostMeterRow, TEXT("Boost meter")},
        {FPlayer::BallCamIndicatorRow, TEXT("Ball cam indicator")},
        {FPlayer::FlipStatusRow, TEXT("Flip availability")},
        {FPlayer::ResetNoticeRow, TEXT("Flip reset notice")},
        {FPlayer::TeamBoostRow, TEXT("Teammate boost")},
        {FPlayer::TeamDirectionRow, TEXT("Teammate direction")},
        {FPlayer::TeamRespawnRow, TEXT("Teammate respawn")},
        {FPlayer::KickoffRoleRow, TEXT("Kickoff assignment")},
        {FPlayer::MasterRow, TEXT("Master")},
        {FPlayer::EngineRow, TEXT("Engine")},
        {FPlayer::EffectsRow, TEXT("Sound effects")},
        {FPlayer::AmbienceRow, TEXT("Ambience")},
        {FPlayer::CrowdRow, TEXT("Crowd")},
        {FPlayer::MusicRow, TEXT("Music")},
    };
    constexpr bool LabelsInRowOrder()
    {
        for (int32 I = 0; I < int32(UE_ARRAY_COUNT(RowLabels)); ++I)
            if (RowLabels[I].Row != FPlayer::FirstPreference + I) return false;
        return UE_ARRAY_COUNT(RowLabels) == FPlayer::EndRow - FPlayer::FirstPreference;
    }
    static_assert(LabelsInRowOrder(), "Every preference row needs its label, in row order");

    const TCHAR* PreferenceLabel(int32 Row)
    {
        return RowLabels[Row - FPlayer::FirstPreference].Label;
    }

    TSharedRef<SWidget> Prompt(const TCHAR* Label, TWeakObjectPtr<FPlayer> Owner = nullptr, const TCHAR* Sony = nullptr)
    {
        return SNew(SBorder).BorderImage(&PromptOutline).Padding(FMargin(7,2))
            [SNew(STextBlock).Font(Font(13,true)).ColorAndOpacity(Cream).Text_Lambda([Label, Owner, Sony]
            { return FText::FromString(Sony && Owner.IsValid() && Owner->UsesPlayStation() ? Sony : Label); })];
    }

    // Give long labels the whole column before reducing the type size.
    TSharedRef<SWidget> Fit(TSharedRef<SWidget> Child)
    {
        return SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)[Child];
    }
}

void SPaddleControlsMenu::Construct(const FArguments& Arguments)
{
    Player = Arguments._Player;
    if (Player->IsFreePlayPaused())
    {
        ChildSlot
        [
            SNew(SOverlay)
            + SOverlay::Slot()[SNew(SBackgroundBlur).BlurStrength(7.f).LowQualityFallbackBrush(&Fallback)]
            + SOverlay::Slot()[SNew(SPaddlePlayOverlay).Player(Player).Mode(EPaddleOverlay::Pause)]
        ];
        return;
    }
    const bool bHome = Player->IsHome();
    TSharedRef<SCanvas> Page = SNew(SCanvas);
    Page->AddSlot().Position(FVector2D(54,12)).Size(FVector2D(1172,98))
    [
        SNew(SBox).HAlign(bHome ? HAlign_Center : HAlign_Left).VAlign(VAlign_Center)
        [SNew(STextBlock).Text(FText::FromString(TEXT("Settings"))).Font(Touring::Title(53)).ColorAndOpacity(Cream)]
    ];
    if (!bHome)
    {
        const bool bSeason = Player->ChampionshipRival() != nullptr;
        if (Player->IsInDuel()) Page->AddSlot().Position(FVector2D(Player->IsLan() || bSeason ? 860 : 630,48)).Size(FVector2D(286,42))[MakeAction(
            bSeason ? TEXT("Back to season") : Player->IsPrivateMatch() ? TEXT("Leave match") :
                Player->IsLan() ? TEXT("Leave LAN match") : TEXT("Leave for Free Play"), SwitchModeAction)];
        if (!Player->IsLan() && !bSeason) Page->AddSlot().Position(FVector2D(928,48)).Size(FVector2D(218,42))[MakeAction(TEXT("Main Menu"), HomeAction)];
    }
    Page->AddSlot().Position(FVector2D(54,122)).Size(FVector2D(1172,52))
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.15f)[MakeTab(TEXT("Controls"),FPlayer::ControlsTab)]
        + SHorizontalBox::Slot().FillWidth(1.05f)[MakeTab(TEXT("Camera"),FPlayer::CameraTab)]
        + SHorizontalBox::Slot().FillWidth(1.25f)[MakeTab(TEXT("Controller"),FPlayer::ControllerTab)]
        + SHorizontalBox::Slot().FillWidth(.90f)[MakeTab(TEXT("Video"),FPlayer::VideoTab)]
        + SHorizontalBox::Slot().FillWidth(1.20f)[MakeTab(TEXT("Interface"),FPlayer::InterfaceTab)]
        + SHorizontalBox::Slot().FillWidth(.90f)[MakeTab(TEXT("Audio"),FPlayer::AudioTab)]
    ];

    // Tabs without a preview use the whole width. The others keep the preview on the right.
    const auto Wide = [this]{ return Player.IsValid() && !FPlayer::HasPreview(Player->GetMenuSection()); };
    static_assert(FPlayer::SectionCount + 2 == ListCount);
    TSharedRef<SWidgetSwitcher> Tables = SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{ return Player.IsValid() ? Player->GetMenuSection() : 0; });
    for (int32 Section = 0; Section < FPlayer::SectionCount; ++Section)
    {
        const int32 First = FPlayer::SectionStart(Section), Last = FPlayer::SectionEnd(Section);
        if (Section == FPlayer::ControlsTab) Tables->AddSlot()[MakeColumns(First,FPlayer::DrivingCount,Last,Section,TEXT("Ground"),TEXT("Air"))];
        else if (Section == FPlayer::CameraTab) Tables->AddSlot()[MakeColumns(First,FPlayer::CameraSplit,Last,Section)];
        else Tables->AddSlot()[MakeTable(First,Last,Section)];
    }
    Page->AddSlot().Position(FVector2D(42,204)).Size_Lambda([Wide]{ return FVector2D(Wide() ? 1196 : 555,324); })[Tables];
    Page->AddSlot().Position(FVector2D(634,204)).Size(FVector2D(592,333))[MakeDetails()];
    Page->AddSlot().Position(FVector2D(634,540)).Size(FVector2D(592,36))[MakeDeviceChips()];
    // On Controls the device chips take the top line, so the hint starts below them.
    const auto Bindings = [this]{ return Player.IsValid() && Player->GetMenuSection() == FPlayer::ControlsTab; };
    Page->AddSlot().Position_Lambda([Bindings]{ return FVector2D(634,Bindings() ? 582 : 550); })
        .Size_Lambda([Bindings]{ return FVector2D(592,Bindings() ? 50 : 80); })
    [
        SNew(STextBlock).Text(this,&SPaddleControlsMenu::GetStatus).WrapTextAt(592)
        .Font(Font(15,false)).ColorAndOpacity_Lambda([this]
        {
            return FSlateColor(Player.IsValid() && !Player->GetMenuFeedback().IsEmpty() ? Honey : Cream);
        })
    ];
    using Choice = FPlayer::EBindingChoice;
    const auto ConflictButton = [this](Choice Action, const TCHAR* Keyboard, const TCHAR* Xbox, const TCHAR* Sony)
    {
        return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
            .Tag(FName(TEXT("BindingChoice"),int32(Action)+1))
            .OnClicked_Lambda([this,Action]
            {
                if (Player.IsValid()) Player->ResolveGamepadConflict(Action);
                return FReply::Handled();
            })
            [
                SNew(SBorder).BorderImage(&Touring::Button).BorderBackgroundColor(Surface.CopyWithNewOpacity(.8f))
                .Padding(FMargin(12,0)).VAlign(VAlign_Center).HAlign(HAlign_Center)
                [
                    Fit(SNew(STextBlock).Font(Font(14,true)).ColorAndOpacity(Cream).Text_Lambda([this,Keyboard,Xbox,Sony]
                    {
                        return FText::FromString(!Player.IsValid() || !Player->UsesMenuGamepad() ? Keyboard :
                            Player->UsesPlayStation() ? Sony : Xbox);
                    }))
                ]
            ];
    };
    Page->AddSlot().Position(FVector2D(54,552)).Size(FVector2D(540,48))
    [
        SNew(SHorizontalBox)
        .Visibility_Lambda([this]{ return Player.IsValid() && Player->HasGamepadConflict() ? EVisibility::Visible : EVisibility::Collapsed; })
        + SHorizontalBox::Slot()[ConflictButton(Choice::Share, TEXT("Enter   Share"), TEXT("A   Share"), TEXT("Cross   Share"))]
        + SHorizontalBox::Slot().Padding(8,0)[ConflictButton(Choice::Swap, TEXT("Space   Swap"), TEXT("X   Swap"), TEXT("Square   Swap"))]
        + SHorizontalBox::Slot()[ConflictButton(Choice::Cancel, TEXT("Esc   Cancel"), TEXT("B   Cancel"), TEXT("Circle   Cancel"))]
    ];
    Page->AddSlot().Position(FVector2D(54,552)).Size(FVector2D(540,48))
    [
        SNew(SHorizontalBox)
        .Visibility_Lambda([this]{ return Player.IsValid() && Player->HasGamepadConflict() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
        + SHorizontalBox::Slot().AutoWidth()[MakeAction(TEXT("Restore defaults"),FPlayer::ControlCount)]
        + SHorizontalBox::Slot().AutoWidth().Padding(16,0)[MakeAction(TEXT("Clear binding"),ClearAction)]
    ];
    Page->AddSlot().Position(FVector2D(54,636)).Size(FVector2D(1172,1))[Rule()];
    Page->AddSlot().Position(FVector2D(54,652)).Size(FVector2D(1172,48))
    [
        SNew(SBox).HAlign(HAlign_Center)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,26,0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]
                    {
                        if (!Player.IsValid() || Player->IsCapturingBinding()) return 2;
                        return Player->UsesMenuGamepad() ? 1 : 0;
                    })
                    + SWidgetSwitcher::Slot().HAlign(HAlign_Right)[Prompt(TEXT("Tab"))]
                    + SWidgetSwitcher::Slot()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)[Prompt(TEXT("LB"),Player,TEXT("L1"))]
                        + SHorizontalBox::Slot().AutoWidth()[Prompt(TEXT("RB"),Player,TEXT("R1"))]
                    ]
                    + SWidgetSwitcher::Slot()[Prompt(TEXT("Esc / Menu"),Player,TEXT("Esc / Options"))]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14,0,0,0)
                [
                    SNew(STextBlock).Font(Font(16,true)).ColorAndOpacity(Cream)
                    .Text_Lambda([this]
                    {
                        return FText::FromString(Player.IsValid() && Player->IsCapturingBinding() ? TEXT("Cancel") : TEXT("Tabs"));
                    })
                ]
            ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0,8)[SNew(SBox).WidthOverride(1).Visibility_Lambda([this]{ return Player.IsValid() && Player->IsCapturingBinding() ? EVisibility::Collapsed : EVisibility::Visible; })[Rule()]]
            + SHorizontalBox::Slot().AutoWidth().Padding(14,0,0,0)
            [MakeAction(bHome || !Player->IsInDuel() ? TEXT("Back") : TEXT("Resume"),FPlayer::ControlCount+1)]
        ]
    ];

    Preview.DrawAs = ESlateBrushDrawType::Image;
    ChildSlot
    [
        SNew(SOverlay)
        + SOverlay::Slot()[SNew(SBackgroundBlur).BlurStrength(7.f).LowQualityFallbackBrush(&Fallback)]
        + SOverlay::Slot()[Rule(Scrim)]
        + SOverlay::Slot()
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [SNew(SBox).WidthOverride(1280).HeightOverride(720)[Page]]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(18,12)
        [
            SNew(STextBlock).ColorAndOpacity(Cream).Font(Font(13,true))
            .Text_Lambda([this]
            {
                return Player.IsValid() && Player->GetPreferences().bShowFPS
                    ? FText::FromString(FString::Printf(TEXT("%d FPS"),FMath::RoundToInt(GAverageFPS))) : FText::GetEmpty();
            })
        ]
    ];
}

void SPaddleControlsMenu::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
    SCompoundWidget::Tick(Geometry, Time, DeltaTime);
    if (!Player.IsValid()) return;
    if (Fade < 1.f)
    {
        Fade = FMath::Min(1.f, Fade + DeltaTime * 10.f);
        SetRenderOpacity(.5f + .5f * Fade);
    }
    if (Player->IsFreePlayPaused() || !Lists[0].IsValid()) return;
    auto* Image = Player->RefreshMenuPreview();
    if (Preview.GetResourceObject() != Image)
    {
        Preview.SetResourceObject(Image);
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    const int32 Row = Player->GetSelectedRow();
    if (Row != LastRow)
    {
        const auto* Widget = Rows.Find(Row);
        if (const int32* List = RowList.Find(Row); Widget && List)
            Lists[*List]->ScrollDescendantIntoView(*Widget, false, EDescendantScrollDestination::IntoView);
        LastRow = Row;
    }
}

FReply SPaddleControlsMenu::OnMouseMove(const FGeometry&, const FPointerEvent& Event)
{
    if (Player.IsValid() && !Event.GetCursorDelta().IsNearlyZero()) Player->UseMenuPointer();
    return FReply::Unhandled();
}

FReply SPaddleControlsMenu::OnPreviewMouseButtonDown(const FGeometry&, const FPointerEvent&)
{
    if (Player.IsValid()) Player->UseMenuPointer();
    return FReply::Unhandled();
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
    const auto Current = [this,Section]{ return Player.IsValid() && Player->GetMenuSection() == Section; };
    return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
        .Tag(FName(TEXT("SettingsTab"),Section+1))
        .OnClicked_Lambda([this,Section]
        {
            if (Player.IsValid() && !Player->IsCapturingBinding()) Player->SelectMenuSection(Section);
            return FReply::Handled();
        })
        [
            SNew(SBorder).BorderImage(&Touring::Button).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0)
            .BorderBackgroundColor_Lambda([Current]{ return Current() ? Honey.CopyWithNewOpacity(.18f) : FLinearColor::Transparent; })
            [
                SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(19))
                .ColorAndOpacity_Lambda([Current]{ return FSlateColor(Current() ? Honey : Cream); })
            ]
        ];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeColumns(int32 First, int32 Split, int32 Last, int32 Section, const TCHAR* Left, const TCHAR* Right)
{
    // Two columns across the whole width. Down runs through the left column, then the right one.
    const int32 RightList = FPlayer::SectionCount + (Section == FPlayer::ControlsTab ? 0 : 1);
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1)[MakeTable(First,Split,Section,Left)]
        + SHorizontalBox::Slot().AutoWidth().Padding(10,4)[SNew(SBox).WidthOverride(1)[Rule()]]
        + SHorizontalBox::Slot().FillWidth(1)[MakeTable(Split,Last,RightList,Right)];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeDeviceChips()
{
    // The table follows the last keyboard or controller input. The chips show which one, and let the mouse pick.
    const auto DeviceChip = [this](bool bGamepad, const TCHAR* Title)
    {
        const auto Current = [this,bGamepad]{ return Player.IsValid() && Player->EditingGamepad() == bGamepad; };
        return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(0)
            .Tag(FName(TEXT("BindingDevice"),int32(bGamepad)+1))
            .OnClicked_Lambda([this,bGamepad]
            {
                if (Player.IsValid() && !Player->IsCapturingBinding()) Player->SelectBindingSlot(bGamepad,Player->EditingBackup());
                return FReply::Handled();
            })
            [
                SNew(SBorder).BorderImage(&Touring::Button).Padding(FMargin(14,3))
                .BorderBackgroundColor_Lambda([Current]{ return Current() ? Honey : FLinearColor::Transparent; })
                [
                    SNew(STextBlock).Font(Font(15,true)).Text(FText::FromString(Title))
                    .ColorAndOpacity_Lambda([Current]{ return FSlateColor(Current() ? Pine : Muted); })
                ]
            ];
    };
    return SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Center)
        .Visibility_Lambda([this]
        {
            return Player.IsValid() && Player->GetMenuSection() == FPlayer::ControlsTab && !Player->HasGamepadConflict()
                ? EVisibility::Visible : EVisibility::Collapsed;
        })
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[DeviceChip(false,TEXT("Keyboard"))]
            + SHorizontalBox::Slot().AutoWidth().Padding(6,0,0,0)[DeviceChip(true,TEXT("Controller"))]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14,0,0,0)
            [SNew(STextBlock).Font(Font(13,false)).ColorAndOpacity(Muted).Text(FText::FromString(TEXT("Follows your last input")))]
        ];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeTable(int32 First, int32 Last, int32 Index, const TCHAR* Title)
{
    auto& List = Lists[Index];
    SAssignNew(List,SScrollBox).ScrollBarStyle(&ScrollStyle).ScrollBarThickness(FVector2D(8,8))
        .ScrollBarPadding(FMargin(12,6,0,6));
    for (int32 Row = First; Row < Last; ++Row)
    {
        auto Widget = MakeRow(Row);
        if (Row == FPlayer::GrassRow)
        {
            Widget->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]
            {
                return Player.IsValid() && PaddleGraphics::HasGrass(Player->GetActiveVisualStyle())
                    ? EVisibility::Visible : EVisibility::Collapsed;
            }));
        }
        Rows.Add(Row,Widget);
        RowList.Add(Row,Index);
        List->AddSlot()[Widget];
    }
    if (!Title) return List.ToSharedRef();
    // Name the column and its two slots once above the bindings, aligned with each row's cells.
    const auto Heading = [](const TCHAR* Text, float Width)
    {
        return SNew(SBox).WidthOverride(Width).HAlign(HAlign_Center)
            [SNew(STextBlock).Text(FText::FromString(Text)).Font(Font(13,true)).ColorAndOpacity(Muted)];
    };
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(33,0,BindingTrailing+12,4)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Bottom)[SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(15,true)).ColorAndOpacity(Honey)]
            + SHorizontalBox::Slot().AutoWidth()[Heading(TEXT("Main"),BindingCellWidth)]
            + SHorizontalBox::Slot().AutoWidth().Padding(BindingCellGap,0,0,0)[Heading(TEXT("Backup"),BindingCellWidth)]
        ]
        + SVerticalBox::Slot().FillHeight(1)[List.ToSharedRef()];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeRow(int32 Row)
{
    const bool bBinding = Row < FPlayer::ControlCount;
    const FString Name = bBinding ? FPlayer::GetControlLabel(static_cast<EPaddleControl>(Row)) : PreferenceLabel(Row);
    const auto Focused = [this,Row]{ return Player.IsValid() && (Player->IsLeaveFocused() ? Row == SwitchModeAction : Player->GetSelectedRow() == Row); };
    const auto Locked = [this,Row]{ return Row == FPlayer::ResolutionRow && Player.IsValid() && Player->IsResolutionFixed(); };
    const auto Ink = [Locked]{ return FSlateColor(Locked() ? Muted : Cream); };
    const auto Click = [this,Row](int32 Direction)
    {
        if (Player.IsValid() && !Player->IsCapturingBinding())
        {
            if (Direction) Player->AdjustPreference(Row,Direction);
            else Player->ActivateMenuRow(Row);
        }
        return FReply::Handled();
    };
    const auto Arrow = [this,Row,Click,Focused,Locked,Ink](int32 Direction)
    {
        TSharedPtr<SButton> Button;
        SAssignNew(Button,SButton).ButtonStyle(&QuietButton).IsFocusable(false)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnClicked_Lambda([Click,Direction]{ return Click(Direction); });
        Button->SetContent(SNew(STextBlock).Text(FText::FromString(Direction < 0 ? TEXT("‹") : TEXT("›")))
            .Font(Font(27,true)).ColorAndOpacity_Lambda(Ink)
            .Visibility_Lambda([this,Row,Focused,Locked]
            {
                const auto* Widget = Rows.Find(Row);
                return !Locked() && (Focused() || (Widget && (*Widget)->IsHovered()))
                    ? EVisibility::HitTestInvisible : EVisibility::Hidden;
            }));
        return SNew(SBox).WidthOverride(42)[Button.ToSharedRef()];
    };
    const auto Highlight = SNew(SImage)
        .Image_Lambda([Focused]{ return Focused() ? &Touring::Focus : &Touring::Button; })
        .ColorAndOpacity_Lambda([this,Row,Focused]
        {
            if (Focused()) return FSlateColor(FLinearColor::White);
            const auto* Widget = Rows.Find(Row);
            return FSlateColor(Widget && (*Widget)->IsHovered() ? Honey.CopyWithNewOpacity(.09f) : FLinearColor::Transparent);
        }).Visibility(EVisibility::HitTestInvisible);

    if (Row >= FPlayer::MasterRow)
    {
        return SNew(SBox).HeightOverride(AudioRowHeight)
        [
            SNew(SOverlay)
            + SOverlay::Slot().Padding(12,2)[Highlight]
            + SOverlay::Slot().Padding(40,0).VAlign(VAlign_Center)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(292)
                    [
                        SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).HAlign(HAlign_Left)
                        .OnClicked_Lambda([this,Row]
                        {
                            if (Player.IsValid()) Player->SelectMenuRow(Row);
                            return FReply::Handled();
                        })
                        [SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(22)).ColorAndOpacity(Cream)]
                    ]
                ]
                + SHorizontalBox::Slot().FillWidth(1)
                [
                    SNew(SBox).HeightOverride(46)
                    [
                        SNew(Touring::STrack).Tag(FName(TEXT("Volume"),Row+1)).IsFocusable(false).StepSize(.01f)
                        .Value_Lambda([this, Row] { return Player.IsValid() ? .01f * Player->GetPreferences().Volume[Row-FPlayer::MasterRow] : 0.f; })
                        .OnValueChanged_Lambda([this, Row](float Value)
                        {
                            if (Player.IsValid()) Player->SetVolume(Row, FMath::RoundToInt(Value * 100));
                        })
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(128).HAlign(HAlign_Right)
                    [SNew(STextBlock).Text(this,&SPaddleControlsMenu::GetValue,Row).Font(Touring::Numeric(22)).ColorAndOpacity(Cream)]
                ]
            ]
        ];
    }
    if (bBinding)
    {
        // The selected slot of the selected row is filled, so it is clear which one Enter or A rebinds.
        const auto Cell = [this,Row,Focused](bool bBackup)
        {
            const auto Active = [this,Focused,bBackup]{ return Focused() && Player.IsValid() && Player->EditingBackup() == bBackup; };
            return SNew(SBox).WidthOverride(BindingCellWidth).Padding(0,4)
            [
                SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(0)
                .Tag(FName(bBackup ? TEXT("BackupBinding") : TEXT("MainBinding"),Row+1))
                .OnClicked_Lambda([this,Row,bBackup]
                {
                    if (Player.IsValid() && !Player->IsCapturingBinding())
                    {
                        Player->SelectBindingSlot(Player->EditingGamepad(),bBackup);
                        Player->ActivateMenuRow(Row);
                    }
                    return FReply::Handled();
                })
                [
                    SNew(SBorder).BorderImage(&Touring::Button).Padding(FMargin(8,0)).HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .BorderBackgroundColor_Lambda([Active]{ return Active() ? Honey : Surface.CopyWithNewOpacity(.6f); })
                    [
                        Fit(SNew(STextBlock).Font(Font(15,true))
                            .Text_Lambda([this,Row,bBackup]{ return GetSlotText(Row,bBackup); })
                            .ColorAndOpacity_Lambda([this,Row,bBackup,Active]
                            {
                                if (Active()) return FSlateColor(Pine);
                                const bool bEmpty = Player.IsValid() && !Player->GetSlotKey(Row,Player->EditingGamepad(),bBackup).IsValid();
                                return FSlateColor(bEmpty ? Muted : Cream);
                            }))
                    ]
                ]
            ];
        };
        return SNew(SBox).HeightOverride(BindingRowHeight)
        [
            SNew(SOverlay)
            + SOverlay::Slot().Padding(12,1)[Highlight]
            + SOverlay::Slot().Padding(12,1)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1)
                [
                    SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(FMargin(21,0,6,0))
                    .HAlign(HAlign_Left).VAlign(VAlign_Center).OnClicked_Lambda([Click]{ return Click(0); })
                    [Fit(SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(16,true)).ColorAndOpacity_Lambda(Ink))]
                ]
                + SHorizontalBox::Slot().AutoWidth()[Cell(false)]
                + SHorizontalBox::Slot().AutoWidth().Padding(BindingCellGap,0,0,0)[Cell(true)]
                + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(BindingTrailing)]
            ]
        ];
    }
    // Compact rows: Camera's two columns, Controller and Interface fit without scrolling; Video scrolls a little.
    const bool bWideValue = Row >= FPlayer::DisplayModeRow;
    if (Row == FPlayer::VibrationRow)
    {
        // A slider in the width the other rows use for their arrows and value.
        return SNew(SBox).HeightOverride(PreferenceRowHeight)
        [
            SNew(SOverlay)
            + SOverlay::Slot().Padding(12,1)[Highlight]
            + SOverlay::Slot().Padding(12,1)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1)
                [
                    SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(FMargin(21,0,2,0))
                    .HAlign(HAlign_Left).VAlign(VAlign_Center)
                    .OnClicked_Lambda([this,Row]
                    {
                        if (Player.IsValid()) Player->SelectMenuRow(Row);
                        return FReply::Handled();
                    })
                    [Fit(SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(17,true)).ColorAndOpacity_Lambda(Ink))]
                ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SBox).WidthOverride(212)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                        [
                            SNew(SBox).HeightOverride(36)
                            [
                                SNew(Touring::STrack).Tag(TEXT("VibrationTrack")).IsFocusable(false).StepSize(.01f)
                                .Value_Lambda([this] { return Player.IsValid() ? .01f * Player->GetPreferences().Vibration : 0.f; })
                                .OnValueChanged_Lambda([this](float Value)
                                {
                                    if (Player.IsValid()) Player->SetVibration(FMath::RoundToInt(Value * 100));
                                })
                            ]
                        ]
                        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,14,0)
                        [
                            SNew(SBox).WidthOverride(66).HAlign(HAlign_Right)
                            [SNew(STextBlock).Text(this,&SPaddleControlsMenu::GetValue,Row).Font(Font(18,true)).ColorAndOpacity(Cream)]
                        ]
                    ]
                ]
            ]
        ];
    }
    return SNew(SBox).HeightOverride(PreferenceRowHeight)
    [
        SNew(SOverlay)
        + SOverlay::Slot().Padding(12,1)[Highlight]
        + SOverlay::Slot().Padding(12,1)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)
            [
                SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(FMargin(21,0,2,0))
                .HAlign(HAlign_Left).VAlign(VAlign_Center).OnClicked_Lambda([Click]{ return Click(0); })
                [Fit(SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(17,true)).ColorAndOpacity_Lambda(Ink))]
            ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SBox).WidthOverride(bWideValue ? 276 : 212)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth()[Arrow(-1)]
                    + SHorizontalBox::Slot().FillWidth(1)
                    [
                        SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
                        .OnClicked_Lambda([Click]{ return Click(0); }).HAlign(HAlign_Center).VAlign(VAlign_Center)
                        [Fit(SNew(STextBlock).Text(this,&SPaddleControlsMenu::GetValue,Row)
                            .Font(Font(18,true)).ColorAndOpacity_Lambda(Ink))]
                    ]
                    + SHorizontalBox::Slot().AutoWidth()[Arrow(1)]
                ]
            ]
        ]
    ];
}

FText SPaddleControlsMenu::GetSlotText(int32 Row, bool bBackup) const
{
    if (!Player.IsValid()) return FText::GetEmpty();
    if (Player->IsCapturingBinding() && Player->GetSelectedRow() == Row && Player->EditingBackup() == bBackup)
        return FText::FromString(Player->HasGamepadConflict() ? TEXT("Already assigned") : TEXT("Listening…"));
    const FKey Key = Player->GetSlotKey(Row,Player->EditingGamepad(),bBackup);
    return FText::FromString(Key.IsValid() ? Player->GetBindingLabel(Key) : FString(TEXT("—")));
}

FText SPaddleControlsMenu::GetValue(int32 Row) const
{
    if (!Player.IsValid()) return FText::GetEmpty();
    if (Row < FPlayer::ControlCount)
    {
        if (Player->IsCapturingBinding() && Player->GetSelectedRow() == Row)
            return FText::FromString(Player->HasGamepadConflict() ? TEXT("Already assigned") : TEXT("Listening…"));
        return FText::FromString((Player->EditingBackup() ? TEXT("Backup   ") : TEXT("Main   "))
            + Player->GetBindingLabel(Player->EditingKey(Row)));
    }
    const FPaddlePreferences& P = Player->GetPreferences();
    if (Row >= FPlayer::MasterRow) return FText::FromString(FString::Printf(TEXT("%d%%"), P.Volume[Row-FPlayer::MasterRow]));
    const auto Active = Player->GetActiveVisualStyle();
    const auto& Choice = P.GetGraphics(Active);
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
    if (Row == FPlayer::DistanceRow) return FText::FromString(FString::Printf(TEXT("%d cm"), P.Distance));
    if (Row == FPlayer::HeightRow) return FText::FromString(FString::Printf(TEXT("%d cm"), P.CameraHeight));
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
    if (Row == FPlayer::DotRow) return FText::FromString(P.bCenterDot ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::SteeringSensitivityRow || Row == FPlayer::AerialSensitivityRow)
        return FText::FromString(FString::Printf(TEXT("%.2f"), .01 * (Row == FPlayer::SteeringSensitivityRow ? P.SteeringSensitivity : P.AerialSensitivity)));
    if (Row == FPlayer::StickShapeRow)
        return FText::FromString(P.StickShape == EPaddleStickShape::Square ? TEXT("Square") :
            P.StickShape == EPaddleStickShape::Circular ? TEXT("Circular") : TEXT("Per axis"));
    if (Row == FPlayer::VibrationRow) return FText::FromString(FString::Printf(TEXT("%d%%"), P.Vibration));
    if (Row == FPlayer::DeadZoneRow) return FText::FromString(FString::Printf(TEXT("%d%%"), P.DeadZonePercent));
    if (Row == FPlayer::GameFpsRow || Row == FPlayer::IdleFpsRow)
    {
        const bool bGame = Row == FPlayer::GameFpsRow;
        const int32 FPS = bGame ? P.GameFPS : P.IdleFPS;
        if (FPS == FPaddlePreferences::MatchMonitor) return FText::FromString(TEXT("Match monitor"));
        if (FPS == 0) return FText::FromString(bGame ? TEXT("Uncapped") : TEXT("Off"));
        return FText::FromString(FString::Printf(TEXT("%d FPS"), FPS));
    }
    if (Row == FPlayer::FlipStatusRow) return FText::FromString(P.bFlipStatus ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::TeamBoostRow) return FText::FromString(P.bTeamBoost ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::TeamDirectionRow) return FText::FromString(P.bTeamDirection ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::TeamRespawnRow) return FText::FromString(P.bTeamRespawn ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::KickoffRoleRow) return FText::FromString(P.bKickoffRole ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::ResetNoticeRow) return FText::FromString(P.bResetNotice ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::BallCamIndicatorRow)
    {
        static const TCHAR* Names[] = {TEXT("Sport badge"), TEXT("Focus icon"), TEXT("Off")};
        static_assert(UE_ARRAY_COUNT(Names) == int32(EPaddleBallCamIndicator::Count));
        return FText::FromString(Names[int32(P.BallCamIndicator)]);
    }
    if (Row == FPlayer::BoostMeterRow)
    {
        static const TCHAR* Names[] = {TEXT("Slim bar"), TEXT("Arc dial"), TEXT("Rising segments"), TEXT("Number only")};
        static_assert(UE_ARRAY_COUNT(Names) == int32(EPaddleBoostMeter::Count));
        return FText::FromString(Names[int32(P.BoostMeter)]);
    }
    if (Row == FPlayer::VSyncRow || Row == FPlayer::ShowFpsRow)
        return FText::FromString((Row == FPlayer::VSyncRow ? P.bVSync : P.bShowFPS) ? TEXT("On") : TEXT("Off"));
    if (Row == FPlayer::DisplayModeRow) return FText::FromString(FPaddlePreferences::GetDisplayModeLabel(P.DisplayMode));
    if (Row == FPlayer::ResolutionRow) return FText::FromString(Player->GetResolutionLabel());
    if (Row == FPlayer::RenderScaleRow) return FText::FromString(Player->GetRenderScaleLabel());
    return FText::GetEmpty();
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeDetails()
{
    auto Panel = SNew(SCanvas).Visibility_Lambda([this]
    {
        return Player.IsValid() && FPlayer::HasPreview(Player->GetMenuSection()) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
    });
    Panel->AddSlot().Size(FVector2D(592,333))[Rule(Fallback)];
    Panel->AddSlot().Size(FVector2D(592,333))
    [
        SNew(SImage).Image(&Preview)
        .Visibility_Lambda([this]{ return Preview.GetResourceObject() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
    ];
    Panel->AddSlot().Size(FVector2D(592,333))
    [
        SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .Visibility_Lambda([this]{ return Preview.GetResourceObject() ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
        [
            SNew(STextBlock).Font(Font(20,true)).ColorAndOpacity(Honey).Text_Lambda([this]
            {
                // During the first layout pass the preview has not been requested yet.
                return Player.IsValid() && LastRow == Player->GetSelectedRow() ? FText::FromString(TEXT("Preview unavailable"))
                    : FText::GetEmpty();
            })
        ]
    ];
    Panel->AddSlot().Position(FVector2D(0,0)).Size(FVector2D(592,333))
    [
        SNew(SPaddlePlayOverlay).Player(Player).Mode(EPaddleOverlay::Preview)
        .Visibility_Lambda([this]{ return Player.IsValid() && (Player->GetSelectedRow() == FPlayer::BoostMeterRow
            || Player->GetSelectedRow() == FPlayer::BallCamIndicatorRow)
            ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
    ];
    Panel->AddSlot().Size(FVector2D(592,333))
    [
        SNew(SStickPreview).Player(Player).Visibility_Lambda([this]
        {
            return Player.IsValid() && Player->IsStickRow() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
        })
    ];
    for (double X : {10.,579.})
    {
        for (double Y : {10.,320.})
        {
            Panel->AddSlot().Position(FVector2D(X,Y == 10. ? Y : Y-18)).Size(FVector2D(3,21))[Rule(Solid)];
            Panel->AddSlot().Position(FVector2D(X == 10. ? X : X-18,Y)).Size(FVector2D(21,3))[Rule(Solid)];
        }
    }
    return Panel;
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeAction(const TCHAR* Title, int32 Row)
{
    const auto Active = [this,Row]{ return Player.IsValid() && (Player->IsLeaveFocused() ? Row == SwitchModeAction : Player->GetSelectedRow() == Row); };
    return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
        .Visibility_Lambda([this,Row]
        {
            if (!Player.IsValid() || Player->IsCapturingBinding()) return EVisibility::Collapsed;
            if (Row == ClearAction && (Player->GetSelectedRow() >= FPlayer::ControlCount ||
                !Player->EditingKey(Player->GetSelectedRow()).IsValid()))
                return EVisibility::Collapsed;
            return EVisibility::Visible;
        })
        .OnClicked_Lambda([this,Row]
        {
            if (Player.IsValid() && !Player->IsCapturingBinding())
            {
                if (Row == ClearAction) Player->ClearSelectedBinding();
                else if (Row == HomeAction) Player->RequestHome();
                else if (Row == SwitchModeAction) Player->SwitchMode();
                else Player->ActivateMenuRow(Row);
            }
            return FReply::Handled();
        })
        [
            SNew(SBorder).BorderImage(&Touring::Button).Padding(FMargin(14,0)).VAlign(VAlign_Center).HAlign(HAlign_Center)
            .BorderBackgroundColor_Lambda([Active]{ return Active() ? Honey : FLinearColor::Transparent; })
            [
                Fit(SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0,0,Row > FPlayer::ControlCount ? 12 : 0,0).VAlign(VAlign_Center)
                [
                    SNew(SBorder).BorderImage_Lambda([Active]{ return Active() ? &DarkPrompt : &PromptOutline; }).Padding(FMargin(7,2))
                    .Visibility(Row > FPlayer::ControlCount ? EVisibility::Visible : EVisibility::Collapsed)
                    [
                        SNew(STextBlock).Font(Font(13))
                        .ColorAndOpacity_Lambda([Active]{ return FSlateColor(Active() ? Pine : Cream); })
                        .Text_Lambda([this]
                        {
                            if (!Player.IsValid() || !Player->UsesMenuGamepad()) return FText::FromString(TEXT("Esc"));
                            return FText::FromString(Player->UsesPlayStation() ? TEXT("Circle") : TEXT("B"));
                        })
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                SNew(STextBlock).Font(Font(Row > FPlayer::ControlCount ? 16 : 14,true))
                .ColorAndOpacity_Lambda([Active]{ return FSlateColor(Active() ? Pine : Cream); })
                .Text_Lambda([this,Title,Row]
                {
                    const bool Pad = Player.IsValid() && Player->UsesMenuGamepad();
                    FString Key;
                    const bool Sony = Pad && Player->UsesPlayStation();
                    if (Row == ClearAction) Key = Sony ? TEXT("Triangle    ") : Pad ? TEXT("Y    ") : TEXT("Del    ");
                    if (Row == HomeAction) Key = Sony ? TEXT("Square    ") : Pad ? TEXT("X    ") : TEXT("M    ");
                    if (Row == SwitchModeAction && Pad) Key = Sony ? TEXT("Create    ") : TEXT("View    ");
                    if (Row == FPlayer::ControlCount+1 && Player.IsValid() && Player->ResultsActive())
                        return FText::FromString(TEXT("Results"));
                    return FText::FromString(Key + Title);
                })
                ])
            ]
        ];
}

FText SPaddleControlsMenu::GetStatus() const
{
    if (!Player.IsValid()) return FText::GetEmpty();
    if (!Player->GetMenuFeedback().IsEmpty()) return FText::FromString(Player->GetMenuFeedback());
    if (Player->IsCapturingBinding()) return FText::FromString(Player->EditingGamepad()
        ? TEXT("Press a gamepad button or move a stick.") : TEXT("Press a keyboard key. Esc cancels."));
    if (Player->IsLeaveFocused()) return FText::FromString(Player->ChampionshipRival() ?
        TEXT("Return to the championship standings.") : TEXT("Confirm to leave this match."));
    const int32 Row = Player->GetSelectedRow();
    if (Row == FPlayer::ControlCount)
    {
        switch (Player->GetMenuSection())
        {
        case FPlayer::ControlsTab:
            return FText::FromString(Player->EditingGamepad() ? TEXT("Reset main and backup controller bindings.") : TEXT("Reset main and backup keyboard bindings."));
        case FPlayer::CameraTab: return FText::FromString(TEXT("Reset the camera settings on this tab only."));
        case FPlayer::ControllerTab: return FText::FromString(TEXT("Reset sensitivity, stick response and dead zone."));
        case FPlayer::VideoTab: return FText::FromString(TEXT("Reset display settings and this court’s graphics."));
        case FPlayer::InterfaceTab: return FText::FromString(TEXT("Reset the HUD and teammate settings."));
        default: return FText::FromString(TEXT("Reset all five volumes."));
        }
    }
    if (Row == FPlayer::ControlCount+1) return FText::FromString(Player->IsHome() ? TEXT("Return to the main menu.") :
        Player->ResultsActive() ? TEXT("Return to match results.") : Player->IsInDuel() ? TEXT("Resume play.") : TEXT("Back to pause."));
    if (Row < FPlayer::ControlCount)
    {
        if (!Player->EditingGamepad())
            return FText::FromString(TEXT("Both keys work. Left / Right picks Main or Backup. Enter rebinds, Delete clears."));
        return FText::FromString(Player->UsesPlayStation()
            ? TEXT("Both buttons work. D-pad left / right picks Main or Backup. Cross rebinds, Triangle clears.")
            : TEXT("Both buttons work. D-pad left / right picks Main or Backup. A rebinds, Y clears."));
    }
    return FText::FromString(Player->GetRowDescription(Row));
}

namespace
{
    // One coordinate system for drawing and hit testing, including ultrawide windows.
    constexpr int32 PasteCode = -2;
    constexpr int32 PreviousCar = -3;
    constexpr int32 NextCar = -4;
    constexpr int32 VehicleTab = -5;
    constexpr int32 BoostTab = -6;
    constexpr int32 EasierBot = -7;
    constexpr int32 HarderBot = -8;
    // Shortcut hits never move focus to a row on a different page on hover.
    constexpr int32 QuickPractice = -9;
    constexpr int32 QuickDuel = -10;
    constexpr int32 QuickCareer = -11;
    constexpr float BotArrowWidth = 40.f;
    struct FHomeBox { FVector2f Pos, Size; };
    struct FHomeText { const TCHAR* Label; const TCHAR* Hint = TEXT(""); };

    FHomeText HomeText(int32 Row)
    {
        switch (Row)
        {
        case FPlayer::PlayRow: return {TEXT("Play")};
        case FPlayer::PracticeRow: return {TEXT("Practice")};
        case FPlayer::GarageRow: return {TEXT("Garage")};
        case FPlayer::CareerRow: return {TEXT("Career")};
        case FPlayer::SettingsRow: return {TEXT("Settings")};
        case FPlayer::QuitRow: return {TEXT("Quit")};
        case FPlayer::ChampionshipRow: return {TEXT("Championship"), TEXT("Seven rounds against named rivals")};
        case FPlayer::BotsRow: return {TEXT("Against bots"), TEXT("1v1 or 2v2, offline")};
        case FPlayer::OnlineRow: return {TEXT("Online with friends"), TEXT("Host or join with a private code")};
        case FPlayer::ArcadeRow: return {TEXT("Arcade maps"), TEXT("1v1 on unusual courts")};
        case FPlayer::DuelRow: return {TEXT("1v1"), TEXT("Five minutes on the court below")};
        case FPlayer::DoublesRow: return {TEXT("2v2"), TEXT("Lobby with three bots, ready to go")};
        case FPlayer::BotLevelRow: return {TEXT("Bot level"), TEXT("Left / Right changes the level")};
        case FPlayer::RaisedGoalsRow: return {TEXT("Raised Goals"), TEXT("Goals halfway up the wall")};
        case FPlayer::SplitGoalsRow: return {TEXT("Split Goals"), TEXT("Two openings at each end")};
        case FPlayer::ReshuffleRow: return {TEXT("Reshuffle"), TEXT("Obstacles move after every goal")};
        case FPlayer::FreePlayRow: return {TEXT("Free Play"), TEXT("Drive and shoot without a clock")};
        case FPlayer::TutorialRow: return {TEXT("Tutorial"), TEXT("Learn the controls, score twice")};
        case FPlayer::ChallengesRow: return {TEXT("Challenges"), TEXT("Eight drills with medals")};
        case FPlayer::BackRow: return {TEXT("‹   Back")};
        default: return {TEXT("")};
        }
    }

    const TCHAR* PageTitle(FPlayer::EHomePage Page)
    {
        using P = FPlayer::EHomePage;
        return Page == P::Play ? TEXT("PLAY") : Page == P::Bots ? TEXT("AGAINST BOTS") :
            Page == P::Arcade ? TEXT("ARCADE MAPS") : Page == P::Practice ? TEXT("PRACTICE") : TEXT("");
    }

    struct FHomeLayout
    {
        float Scale;
        float Step;
        bool bChallenges;
        bool bPage;
        bool bShortcuts;
        FVector2f Profile;
        // Top and spacing of the plain rows on the current home page.
        float Top = 0;
        FPlayer::FHomeRows Rows;
        FVector2f Size;
        FVector2f Origin;
        FHomeLayout(const FGeometry& G, const FPlayer& Owner)
        {
            const bool bConfirm = Owner.IsConfirmingLeave();
            bPage = Owner.OnHomePage();
            bChallenges = Owner.IsChallengeMenu();
            Rows = Owner.HomeItems();
            const bool bCard = Rows.Contains(FPlayer::StartCardRow);
            const bool bMain = bPage && Owner.GetHomePage() == FPlayer::EHomePage::Main;
            bShortcuts = bMain && !bCard;
            Step = bChallenges ? 52.f : bCard ? 45.f : bMain ? 54.f : bPage ? 56.f : Owner.IsOnlineMenu() ? 70.f : 60.f;
            Top = bCard ? 72.f : bMain ? -8.f : 0.f;
            Size = FVector2f(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1280, Size.Y / 720));
            Size /= Scale;
            Origin = bConfirm ? (Size - FVector2f(504, 200)) * .5f : FVector2f(64, (Size.Y - 720) * .5f + 267);
            Profile = {Size.X - 428, Origin.Y - (Owner.GetPreferences().bShowFPS ? 203.f : 239.f)};
        }

        FHomeBox Shortcut(int32 Id) const
        {
            if (Id == QuickCareer) return {Profile, {380,68}};
            if (Id == QuickPractice) return {Profile + FVector2f(0,76), {160,48}};
            return {Profile + FVector2f(168,76), {212,48}};
        }

        FVector2f Button(int32 Index, bool bConfirm) const
        {
            if (bChallenges) return Origin + FVector2f(0, Index == FPlayer::ChallengeBackRow ? -60.f : Index * Step);
            return Origin + (bConfirm ? FVector2f(30 + Index * 228, 106) : FVector2f(0, Index * Step));
        }

        // Every row of a home page, for drawing and for the pointer.
        FHomeBox Row(int32 Id) const
        {
            if (Id == FPlayer::MapRow) return {Origin + FVector2f(0,348),{316,78}};
            if (Id == FPlayer::StartCardRow) return {Origin + FVector2f(0,-36),{316,68}};
            if (Id == FPlayer::DismissCardRow) return {Origin + FVector2f(0,35),{316,27}};
            const int32 Card = Rows.Contains(FPlayer::StartCardRow) ? 2 : 0;
            return {Origin + FVector2f(0,Top + (Rows.Find(Id) - Card) * Step),{316,Step - 4}};
        }
        float Bottom() const { return Top + (Rows.Num() - int32(Rows.Contains(FPlayer::MapRow))) * Step; }

        FVector2f GarageButton(int32 Index) const
        {
            if (Index == VehicleTab || Index == BoostTab)
                return Origin + FVector2f(Index == VehicleTab ? 0 : 151, -77);
            if (Index == PreviousCar || Index == NextCar)
                return Origin + FVector2f(Index == PreviousCar ? 0 : 338, 0);
            return Origin + FVector2f(37, 137 + 66 * Index);
        }
    };
}

void SPaddleHome::Construct(const FArguments& Arguments)
{
    Player = Arguments._Player;
    if (Player.IsValid() && Player->OnHomePage() && !Player->IsPickingCourt())
    {
        PreviousPage = int32(Player->GetHomePage());
        // Home is rebuilt after closing Career or the standings. Read once for
        // this player, without opening a new season or doing I/O while painting.
        if (const auto* Save = Player->LoadedCareer(); Save && Save->Current().Id.IsValid())
        {
            const auto* Championship = Player->GetChampionship();
            if (Championship->HasSeason())
            {
                const auto& Season = Championship->Season();
                const int32 Round = Season.Round();
                if (Round == FPaddleSeason::Rounds) SeasonHint = TEXT("Season complete  ·  View standings");
                else if (const auto* Next = Season.PlayerFixture(Round))
                    SeasonHint = FString::Printf(TEXT("Round %d of %d  ·  vs %s"),Round+1,FPaddleSeason::Rounds,
                        PaddleRivals::Get(Next->Opponent(0)).Name);
            }
        }
    }
    if (Player.IsValid() && (Player->IsPickingCourt() ||
        (Player->IsHome() && !Player->IsGarage() && !Player->IsConfirmingLeave()))) LoadThumbnails();
    if (Player.IsValid() && Player->IsConfirmingLeave())
        ChildSlot[SNew(SBackgroundBlur).BlurStrength(7.f).LowQualityFallbackBrush(&Fallback).Visibility(EVisibility::HitTestInvisible)];
    else if (Player.IsValid() && Player->OnHomePage() && Player->GetHomeChoice() == FPlayer::SettingsRow)
        ReturnFade = .5f;
    SetCanTick(true);
}

void SPaddleHome::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
    SCompoundWidget::Tick(Geometry, Time, DeltaTime);
    if (Player.IsValid() && Player->IsPickingCourt())
        CourtPreview.SetResourceObject(Player->RefreshMenuPreview());
    ReturnFade = FMath::Max(0.f, ReturnFade - DeltaTime * 5.f);
    // Keep the car, title, court and all hit targets still while rows change.
    PageFade = FMath::Max(0.f, PageFade - DeltaTime * 3.f);
    if (Player.IsValid() && Player->OnHomePage() && PreviousPage != int32(Player->GetHomePage()))
    {
        PreviousPage = int32(Player->GetHomePage());
        PageFade = .32f;
        Hovered = INDEX_NONE;
    }
    Invalidate(EInvalidateWidgetReason::Paint);
    if (!Player.IsValid()) SetCanTick(false);
}

int32 SPaddleHome::Hit(const FGeometry& Geometry, const FPointerEvent& Event) const
{
    if (!Player.IsValid()) return INDEX_NONE;
    if (Player->IsPickingCourt()) return HitCourt(Geometry, Event);
    const bool bConfirm = Player->IsConfirmingLeave();
    const FHomeLayout Layout(Geometry, *Player.Get());
    const FVector2f Cursor = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) / Layout.Scale;
    if (Player->IsGarage())
    {
        for (int32 I : {VehicleTab, BoostTab, PreviousCar, NextCar, 0})
        {
            const auto Point = Cursor - Layout.GarageButton(I);
            const bool bTab = I == VehicleTab || I == BoostTab;
            if (Point.Y >= 0 && Point.Y < (bTab ? 46 : 58) && Point.X >= 0 && Point.X < (bTab ? 144 : I < 0 ? 52 : 316)) return I;
        }
        return INDEX_NONE;
    }
    if (Player->IsOnlineMenu() && !Player->IsLanRecovery())
    {
        const auto Point = Cursor - Layout.Origin;
        if (Point.Y >= 238 && Point.Y < 288 && Point.X >= 0 && Point.X < 415) return PasteCode;
    }
    if (Layout.bPage)
    {
        if (Layout.bShortcuts)
        {
            for (const int32 Id : {QuickCareer, QuickPractice, QuickDuel})
            {
                const auto Box = Layout.Shortcut(Id);
                const auto Point = Cursor - Box.Pos;
                if (Point.X >= 0 && Point.Y >= 0 && Point.X < Box.Size.X && Point.Y < Box.Size.Y) return Id;
            }
        }
        for (const int32 Row : Layout.Rows)
        {
            const auto Box = Layout.Row(Row);
            const auto Point = Cursor - Box.Pos;
            if (Point.X < 0 || Point.Y < 0 || Point.X >= Box.Size.X || Point.Y >= Box.Size.Y) continue;
            if (Row == FPlayer::BotLevelRow && Point.X < BotArrowWidth) return EasierBot;
            if (Row == FPlayer::BotLevelRow && Point.X >= Box.Size.X - BotArrowWidth) return HarderBot;
            return Row;
        }
        return INDEX_NONE;
    }
    for (int32 I = 0; I < Player->HomeRows(); ++I)
    {
        const auto Point = Cursor - Layout.Button(I, bConfirm);
        const float Height = Layout.bChallenges && I == FPlayer::ChallengeBackRow ? 46.f : bConfirm ? 58.f : Layout.Step - 4;
        if (Point.Y >= 0 && Point.Y < Height && Point.X >= 0 && Point.X < (bConfirm ? 216 : 316)) return I;
    }
    return INDEX_NONE;
}

FReply SPaddleHome::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    Player->UseMenuPointer();
    Pressed = Hit(G, E);
    if (Pressed == EasierBot || Pressed == HarderBot) Player->HighlightHome(FPlayer::BotLevelRow);
    else if (Pressed >= 0 && !Player->IsPickingCourt()) Player->HighlightHome(Pressed);
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPaddleHome::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
    if (E.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
    if (Player.IsValid() && Pressed != INDEX_NONE && Pressed == Hit(G, E))
    {
        if (Pressed == EasierBot || Pressed == HarderBot) Player->CycleBotLevel(Pressed == EasierBot ? -1 : 1);
        else if (Pressed == PasteCode) Player->PasteMatchCode();
        else if (Pressed == QuickPractice) Player->ChooseHome(FPlayer::FreePlayRow);
        else if (Pressed == QuickDuel) Player->ChooseHome(FPlayer::DuelRow);
        else if (Pressed == QuickCareer) Player->ChooseHome(FPlayer::CareerRow);
        else if (Pressed == VehicleTab || Pressed == BoostTab) Player->SetBoostTab(Pressed == BoostTab);
        else if (Pressed == PreviousCar || Pressed == NextCar) Player->BrowseGarage(Pressed == NextCar ? 1 : -1);
        else if (Player->IsPickingCourt()) Player->ChooseCourt(Pressed);
        else Player->ChooseHome(Pressed);
    }
    Pressed = INDEX_NONE;
    return FReply::Handled().ReleaseMouseCapture();
}

FReply SPaddleHome::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetCursorDelta().IsNearlyZero()) return FReply::Unhandled();
    Player->UseMenuPointer();
    if (HasMouseCapture())
    {
        if (!Player->IsPickingCourt() && Pressed == INDEX_NONE) Player->OrbitBy(-.34f * E.GetCursorDelta().X);
    }
    else
    {
        Hovered = Hit(G, E);
        if (Hovered == EasierBot || Hovered == HarderBot) Player->HighlightHome(FPlayer::BotLevelRow);
        else if (Hovered >= 0 && Player->IsPickingCourt()) Player->FocusCourt(Hovered);
        else if (Hovered >= 0) Player->HighlightHome(Hovered);
    }
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled();
}

FReply SPaddleHome::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
    Hovered = INDEX_NONE;
    if (Player.IsValid() && Player->IsOnlineMenu() && E.IsControlDown() && E.GetKey() == EKeys::V)
    {
        Player->PasteMatchCode();
        return FReply::Handled();
    }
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

int32 SPaddleHome::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Clip,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
    if (!Player.IsValid()) return Layer;
    if (Player->IsPickingCourt()) return PaintCourt(G, Out, Layer);
    const bool bConfirm = Player->IsConfirmingLeave();
    const FHomeLayout Layout(G, *Player.Get());
    const auto O = Layout.Origin;
    float PageOpacity = 1.f;
    const auto Geo = [&](FVector2f Pos, FVector2f Size)
    {
        return G.ToPaintGeometry(Size,FSlateLayoutTransform(Layout.Scale,Pos*Layout.Scale));
    };
    const auto Box = [&](FVector2f Pos, FVector2f Size, FLinearColor Color)
    {
        FSlateDrawElement::MakeBox(Out,++Layer,Geo(Pos,Size),&Touring::Button,ESlateDrawEffect::None,Color.CopyWithNewOpacity(Color.A*PageOpacity));
    };
    const auto TextAt = [&](FVector2f Center, const FString& Text, int32 Pt, FLinearColor Color, float Width, bool Script = false)
    {
        Touring::Label(G,Out,Layer,Layout.Scale,Center,Text,Script ? Touring::Title(Pt) : Font(Pt),Color.CopyWithNewOpacity(Color.A*PageOpacity),Width);
    };
    const int32 Active = Player->GetHomeChoice();
    const auto Action = [&](FVector2f P, FVector2f Size, int32 Index, const FString& Text, int32 Pt)
    {
        const bool Selected = Index == Active;
        if (Selected) Box(P,Size,Pressed == Index ? Cream : Honey);
        TextAt(P+Size*.5f,Text,Pt,Selected ? Pine : Cream,Size.X-28);
    };
    if (bConfirm)
    {
        Layer = SCompoundWidget::OnPaint(Args,G,Clip,Out,Layer,Style,bEnabled);
        Box({0,0},Layout.Size,Pine.CopyWithNewOpacity(.55f));
        Box(O,{504,200},Pine);
        const bool Quit = Player->IsConfirmingQuit();
        const bool EndMatch = Player->IsLan() && Player->HasAuthority();
        const bool Season = Player->ChampionshipRival() != nullptr;
        TextAt(O+FVector2f(252,Season ? 37 : 52),Season ? TEXT("Back to season?") : Quit ? TEXT("Quit Paddle League?") :
            EndMatch ? TEXT("End match for everyone?") : TEXT("Leave this match?"),32,Cream,450,true);
        if (Season) TextAt(O+FVector2f(252,79),TEXT("You can restart this round later."),15,Muted,450);
        Action(Layout.Button(0,true),{216,58},0,TEXT("Stay"),19);
        Action(Layout.Button(1,true),{216,58},1,Quit ? TEXT("Quit game") : EndMatch ? TEXT("End match") : TEXT("Leave match"),19);
        return Layer;
    }

    const FLinearColor Shade(.002f,.009f,.009f);
    FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},{730,Layout.Size.Y}),
        {FSlateGradientStop(FVector2f(0,0),Shade.CopyWithNewOpacity(.97f)),
         FSlateGradientStop(FVector2f(300,0),Shade.CopyWithNewOpacity(.86f)),
         FSlateGradientStop(FVector2f(730,0),Shade.CopyWithNewOpacity(0))},Orient_Vertical);
    if (Player->IsGarage())
    {
        const auto Models = PaddleSkins::Models();
        const auto Effects = PaddleBoost::Styles();
        const bool bBoost = Player->IsBoostTab();
        const int32 Index = bBoost ? Player->PreviewBoost() : Player->PreviewModel();
        const int32 Count = bBoost ? Effects.Num() : Models.Num();
        const bool bEquipped = Index == (bBoost ? Player->EquippedBoost() : Player->EquippedModel());
        const bool bPad = Player->UsesMenuGamepad();
        const bool Sony = bPad && Player->UsesPlayStation();
        TextAt(O+FVector2f(195,-151),TEXT("Garage"),72,Cream,390,true);
        for (int32 Tab : {VehicleTab, BoostTab})
        {
            const FVector2f B = Layout.GarageButton(Tab);
            const bool Current = (Tab == BoostTab) == bBoost;
            const bool Hot = !bPad && (Pressed == Tab || Hovered == Tab);
            Box(B,{144,46},Current ? Honey.CopyWithNewOpacity(.22f) : Hot ? Surface : Pine.CopyWithNewOpacity(.55f));
            TextAt(B+FVector2f(72,23),Tab == BoostTab ? TEXT("Boost") : TEXT("Vehicle"),18,Current ? Honey : Cream,132);
        }
        TextAt(O+FVector2f(346,-54),Sony ? TEXT("L1 / R1") : bPad ? TEXT("LB / RB") : TEXT("Tab"),14,Muted,87);
        TextAt(O+FVector2f(195,29),bBoost ? Effects[Index].Label : Models[Index].Label,26,Cream,272);
        for (int32 I : {PreviousCar,NextCar})
        {
            const FVector2f B = Layout.GarageButton(I);
            const bool Hot = !bPad && (Pressed == I || Hovered == I);
            Box(B,{52,58},Hot ? Honey : Surface);
            TextAt(B+FVector2f(26,27),I == PreviousCar ? TEXT("‹") : TEXT("›"),30,Hot ? Pine : Cream,36);
        }
        const FString Status = FString::Printf(TEXT("%02d / %02d    ·    %s"),Index+1,Count,
            bEquipped ? TEXT("Equipped") : TEXT("Equips on exit"));
        TextAt(O+FVector2f(195,91),Status,16,bEquipped ? Honey : Cream,390);
        Action(Layout.GarageButton(0),{316,58},0,TEXT("Done"),24);
        TextAt(O+FVector2f(195,224),Sony ? TEXT("Cross / Circle") : bPad ? TEXT("A / B") : TEXT("Enter / Esc"),14,Muted,390);

        FString Message = Player->GetMenuFeedback();
        if (Message.IsEmpty())
        {
            if (bBoost) Message = FString::Printf(TEXT("Vehicle    ·    %s"), Models[Player->PreviewModel()].Label);
            else if (Models[Index].IsShift()) Message = bPad ? TEXT("Click both sticks to transform") : TEXT("Press T to transform");
            else if (Models[Index].IsBike()) Message = TEXT("Offline only   /   Kestrel online");
            else Message = FString::Printf(TEXT("Boost    ·    %s"), Effects[Player->PreviewBoost()].Label);
        }
        TextAt(O+FVector2f(195,290),Message,15,Honey,390);
        TextAt(O+FVector2f(195,377),bPad ? TEXT("D-pad   Browse      RS   Orbit") :
            TEXT("Left / Right   Browse      Drag   Orbit"),14,Cream,398);
        return Layer;
    }
    const FVector2f Axis = O + FVector2f(158,0);
    if (Player->IsChallengeMenu())
    {
        using D = EPaddleDrill;
        const auto& Drills = Player->GetWorld()->GetAuthGameMode<APaddleGameMode>()->Challenges;
        TextAt(Axis+FVector2f(0,-174),TEXT("Challenges"),48,Cream,358,true);
        Action(Layout.Button(FPlayer::ChallengeBackRow,false),{316,46},FPlayer::ChallengeBackRow,TEXT("‹   Back"),17);
        int32 Cleared = 0;
        for (int32 I=0; I<int32(D::None); ++I)
        {
            const auto Id = D(I);
            const auto Best = Drills.Best(Id);
            const auto& Drill = FPaddleDrill::Get(Id);
            const auto B = Layout.Button(I,false);
            if (I == Active) Box(B,{316,Layout.Step-4},Honey);
            TextAt(B+FVector2f(110,24),Drill.Name,19,I == Active ? Pine : Cream,208);
            TextAt(B+FVector2f(262,24),Best ? Drill.Medal(Best) : FString(TEXT("—")),13,I == Active ? Pine : Honey,84);
            if (Best) ++Cleared;
        }
        TextAt(Axis+FVector2f(0,-110),FString::Printf(TEXT("%d / %d   COMPLETED"),Cleared,int32(D::None)),13,Honey,316);
        if (Active < 0 || Active >= int32(D::None)) return Layer;

        const auto Id = D(Active);
        const auto& Drill = FPaddleDrill::Get(Id);
        const auto P = O + FVector2f(Layout.Size.X-620,-150);
        Box(P,{486,488},Pine.CopyWithNewOpacity(.97f));
        const auto Line = [&](float Y, const FString& Text, int32 Pt, FLinearColor Ink)
        {
            TextAt(P+FVector2f(243,Y),Text,Pt,Ink,442);
        };
        Line(32,Active < int32(D::Flick) ? TEXT("FUNDAMENTALS") : TEXT("ADVANCED"),13,Honey);
        Line(70,Drill.Name,29,Cream);
        Line(110,Drill.Goal,16,Cream);

        // A looping side view of the move. The gold ball follows the dotted route, the faint blue
        // dots trace the car, flashes mark each touch and arrows show where the ball goes next.
        using V = FVector2f;
        using M = EPaddleDrillMoment;
        namespace Preview = PaddleDrillPreview;
        const V Stage = P + V(25,139);
        Box(Stage,{436,151},Surface);
        float Phase, Opacity;
        Preview::Clock(FApp::GetCurrentTime(),Phase,Opacity);
        const auto Pose = Preview::PoseAt(Id,Phase);
        const auto Moments = Preview::Moments(Id);
        const auto Fade = [&](FLinearColor Ink, float Alpha = 1.f) { return Ink.CopyWithNewOpacity(Ink.A*Alpha*Opacity); };
        const auto Mark = [&](V Centre, V Size, FLinearColor Ink, bool Round = false, float Angle = 0.f)
        {
            static const FSlateRoundedBoxBrush Dot(FLinearColor::White);
            static const FSlateRoundedBoxBrush Block(FLinearColor::White, 1.f);
            const auto Placed = G.ToPaintGeometry(Size,FSlateLayoutTransform(Layout.Scale,(Stage+Centre-Size*.5f)*Layout.Scale),
                FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Angle))),FVector2f(.5f,.5f));
            FSlateDrawElement::MakeBox(Out,++Layer,Placed,Round ? &Dot : &Block,ESlateDrawEffect::None,Ink);
        };
        const auto Lines = [&](TArray<V> Points, FLinearColor Ink, float Width)
        {
            FSlateDrawElement::MakeLines(Out,++Layer,Geo(Stage,{436,151}),MoveTemp(Points),ESlateDrawEffect::None,
                Ink,true,Width*Layout.Scale);
        };
        const auto Caption = [&](V Centre, const FString& Text, int32 Pt, FLinearColor Ink, bool Left = false)
        {
            const float Width = Left ? Touring::Measure(Text,Font(Pt)).X : 0.f;
            TextAt(Stage+Centre+V(Width*.5f,0),Text,Pt,Ink,320);
        };

        Lines(Preview::Track(Id),Muted,2);
        if (Id==D::DoubleTouch) Mark({419,73},{2,118},Muted);
        if (Id==D::Shot || Id==D::DoubleTouch || Id==D::Save)
        {
            const bool Save = Id==D::Save;
            const auto Team = Save ? Touring::TeamBlue : Touring::TeamOrange;
            Mark({Save ? 17.f : 419.f,104},{4,56},Team);
            Mark({Save ? 30.f : 406.f,76},{30,4},Team);
        }
        if (Id==D::Aerial)
        {
            for (float X = 22; X < 372; X += 14) Mark({X,92},{7,1.5f},Muted.CopyWithNewOpacity(.7f));
            Caption({398,92},TEXT("2 m"),11,Muted);
        }
        const auto Threat = Preview::Threat(Id);
        if (Threat.Num() && Moments.Num() && Phase < Moments[0].Time+.12f)
        {
            // The shot's path into the goal fades once the car cuts it off.
            const float Alpha = .75f*(1.f-FMath::Clamp((Phase-Moments[0].Time)/.12f,0.f,1.f));
            for (int32 I = 1; I < Threat.Num(); ++I)
            {
                const V From = Threat[I-1], To = Threat[I];
                const int32 Steps = FMath::Max(1,FMath::RoundToInt((To-From).Size()/8.f));
                for (int32 S = 0; S < Steps; ++S) Mark(FMath::Lerp(From,To,float(S)/Steps),{3,3},
                    Touring::TeamOrange.CopyWithNewOpacity(Alpha),true);
            }
        }
        for (int32 I=0; I<=24; ++I) Mark(Preview::PoseAt(Id,I/24.f).Car,{3,3},Touring::TeamBlue.CopyWithNewOpacity(.3f),true);
        for (int32 I=0; I<=40; ++I) Mark(Preview::PoseAt(Id,I/40.f).Ball,{4,4},Honey.CopyWithNewOpacity(.45f),true);

        bool Ghost = false;
        for (const auto& Moment : Moments)
        {
            const float Age = (Phase-Moment.Time)/.1f;
            if (Age < 0)
            {
                // Show where the next touch happens before the car gets there.
                if (!Ghost && Moment.Kind==M::Touch) Mark(Preview::PoseAt(Id,Moment.Time).Ball,{18,18},Fade(Honey,.2f),true);
                Ghost |= Moment.Kind==M::Touch;
                continue;
            }
            if (*Moment.Label) Caption(Moment.At+V(-14,-16),Moment.Label,12,Fade(Cream,.9f));
            if (Age < 1)
            {
                const float Grow = 1.f-FMath::Square(1.f-Age);
                if (Moment.Kind==M::Takeoff)
                    for (const float Side : {-1.f,1.f}) Mark(Moment.At+V(Side*(6.f+14.f*Grow),-3.f),{7,5},Fade(Muted,1.f-Age),true);
                else
                {
                    const float Size = Moment.Kind==M::Goal ? 18.f+24.f*Grow : 10.f+30.f*Grow;
                    Mark(Moment.At,{Size,Size},Fade(Moment.Kind==M::Goal ? Touring::TeamOrange : Cream,.8f*(1.f-Age)),true);
                }
            }
            if (!Moment.Push.IsNearlyZero() && Age < 3)
            {
                const auto Ink = Fade(Cream,1.f-Age/3.f);
                const V From = Moment.At+Moment.Push*12.f, To = Moment.At+Moment.Push*46.f;
                Lines({From,To},Ink,2.f);
                Lines({To-Preview::Rotate(Moment.Push,28.f)*9.f,To,To-Preview::Rotate(Moment.Push,-28.f)*9.f},Ink,2.f);
            }
        }

        const float Squash = Preview::Squash(Pose);
        const auto Part = [&](V Offset, V Size, FLinearColor Ink, bool Round = false)
        {
            Offset.Y *= Squash;
            if (!Round) Size.Y *= FMath::Abs(Squash);
            Mark(Pose.Car+Preview::Rotate(Offset,Pose.Angle),Size,Fade(Ink),Round,Round ? 0.f : Pose.Angle);
        };
        if (Pose.Boost)
        {
            const float Flicker = .85f+.15f*FMath::Sin(float(FApp::GetCurrentTime())*41.f);
            Part({-23,0},V(10,10)*Flicker,Honey,true);
            Part({-30,0},{7,7},Touring::TeamOrange,true);
            Part({-35,0},{4,4},Touring::TeamOrange.CopyWithNewOpacity(.6f),true);
        }
        Part({0,0},{34,10},Touring::TeamBlue);
        Part({-2,-7},{18,6},Touring::TeamBlue);
        for (float X : {-10.f,10.f})
        {
            Part({X,5},{11,11},Pine,true);
            Part({X,5},{5,5},Cream,true);
        }
        Mark(Pose.Ball,{18,18},Fade(Honey),true);
        if (Id==D::Reset)
        {
            // Flip Reset shows the car's flip being spent and earned back.
            const float Since = Phase-Moments.Last().Time;
            if (Pose.FlipReady && Since >= 0 && Since < .12f)
                Mark({398,17},V(60,22)+V(16,16)*(Since/.12f),Fade(Honey,.5f*(1.f-Since/.12f)));
            Mark({398,17},{56,18},Pose.FlipReady ? Fade(Honey) : Fade(Pine,.9f));
            Caption({398,17},TEXT("FLIP"),11,Pose.FlipReady ? Pine : Fade(Muted,.8f));
        }
        Caption({12,15},Pose.Caption,11,Fade(Honey),true);
        Line(316,Drill.Tip,15,Cream);
        const int32 Best = Drills.Best(Id);
        Line(357,Best ? FString::Printf(TEXT("Best    %s"),*Drill.Value(Best)) : FString(TEXT("Complete the drill for bronze")),16,Honey);
        Line(390,FString::Printf(TEXT("Silver   %s       Gold   %s"),*Drill.Value(Drill.Silver),*Drill.Value(Drill.Gold)),14,Muted);
        Line(450,Player->UsesMenuGamepad() ? (Player->UsesPlayStation() ? TEXT("Cross   Start") : TEXT("A   Start")) :
            TEXT("Enter or click the drill to start"),14,Cream);
        return Layer;
    }
    TextAt(Axis+FVector2f(0,-201),TEXT("Paddle"),76,Cream,348,true);
    TextAt(Axis+FVector2f(0,-128),TEXT("League"),76,Cream,348,true);

    const bool bOnline = Player->IsOnlineMenu();
    const auto* Online = UPaddleOnline::Get(Player->GetWorld());
    const bool bBusy = bOnline && Online && Online->IsBusy();
    const TCHAR* Private[] = {TEXT("Host match"), TEXT("Join match"), bBusy ? TEXT("Cancel") : TEXT("Back")};
    const TCHAR* Lan[] = {bBusy ? TEXT("Reconnecting") : TEXT("Retry LAN"), bBusy ? TEXT("Cancel") : TEXT("Back")};
    const auto Titles = Player->IsLanRecovery() ? MakeArrayView(Lan) : MakeArrayView(Private);
    if (Player->IsLanRecovery() && Online)
    {
        TextAt(Axis+FVector2f(0,-37),TEXT("LAN   /   1v1 + 1v2 + 2v2"),16,Muted,316);
        TextAt(O+FVector2f(242,178),Online ? Online->Feedback() : FString(),15,Honey,484);
    }
    else if (bOnline)
    {
        TextAt(Axis+FVector2f(0,-37),TEXT("Private   /   1v1 + 1v2 + 2v2"),16,Muted,316);
        TextAt(Axis+FVector2f(0,216),TEXT("Match code"),15,Cream,316);
        const FString Code = UPaddleOnline::Format(Player->JoinCode());
        Box(O+FVector2f(0,238),{415,50},Active == 1 ? Surface : Pine);
        TextAt(O+FVector2f(168,263),Code.IsEmpty() ? TEXT("Type code or paste") : Code,16,Code.IsEmpty() ? Muted : Cream,310);
        Box(O+FVector2f(331,244),{78,38},Surface);
        TextAt(O+FVector2f(370,263),TEXT("Paste"),14,Honey,70);
        const FString Feedback = Online ? Online->Feedback() : FString();
        TextAt(O+FVector2f(242,324),Feedback.IsEmpty() ? TEXT("The host shares a code once the court opens.") :
            Feedback,14,Feedback.IsEmpty() ? Cream : Honey,484);
    }
    if (!Layout.bPage)
    {
        // A dismissed confirmation can be in Slate's current paint pass during
        // travel. Only an online menu has these titles, regardless of HomeRows.
        if (bOnline)
            for (int32 I = 0; I < Titles.Num(); ++I) Action(Layout.Button(I,false),{316,Layout.Step-4},I,Titles[I],27);
        if (ReturnFade > 0) Box({0,0}, Layout.Size, Pine.CopyWithNewOpacity(ReturnFade));
        return Layer;
    }

    // The bike prototype replaces two rows with its own switches.
    const auto* Driver = Cast<APaddleCar>(Player->GetPawn());
    const bool bBike = Driver && Driver->IsBikePrototype();
    const auto TextOf = [&](int32 Row) -> FHomeText
    {
        if (bBike && Row == FPlayer::FreePlayRow) return {TEXT("Bike Free Play"), TEXT("Hold Powerslide and steer to lean")};
        if (bBike && Row == FPlayer::DuelRow) return {TEXT("Bike vs Car"), TEXT("Hold Powerslide and steer to lean")};
        if (bBike && Row == FPlayer::OnlineRow) return {Driver->ShowsBikeOverlay() ? TEXT("Hitbox on") : TEXT("Hitbox off")};
        if (bBike && Row == FPlayer::GarageRow) return {Driver->HasBikeAccelerationBonus() ? TEXT("Accel +10%") : TEXT("Accel stock")};
        return HomeText(Row);
    };
    PageOpacity = 1.f - PageFade;
    if (Layout.bShortcuts)
    {
        const bool Pad = Player->UsesMenuGamepad();
        const bool Sony = Pad && Player->UsesPlayStation();
        const auto Hot = [&](int32 Id) { return !Pad && (Pressed == Id || Hovered == Id); };
        if (const auto* Save = Player->LoadedCareer())
        {
            const auto& Profile = Save->Current();
            const auto& All = Profile.Tables[int32(EPaddleCareerMode::All)];
            const auto [B,Size] = Layout.Shortcut(QuickCareer);
            const bool Hover = Hot(QuickCareer);
            Box(B,Size,Hover ? Honey : Pine);
            const auto Ink = Hover ? Pine : Cream;
            const auto Accent = Hover ? Pine : Honey;
            TextAt(B+FVector2f(90,19),TEXT("CAREER"),11,Accent,152);
            TextAt(B+FVector2f(90,44),Save->bReadOnly ? FString(TEXT("Unavailable")) : Profile.Name,18,Ink,152);
            Box(B+FVector2f(179,13),{2,42},Ink.CopyWithNewOpacity(.22f));
            if (Save->bReadOnly || Save->bSaveFailed || !All.Games())
                TextAt(B+FVector2f(280,34),Save->bReadOnly ? TEXT("Can't read save") :
                    Save->bSaveFailed ? TEXT("Progress unsaved") : TEXT("No matches yet"),14,Ink,178);
            else
            {
                TextAt(B+FVector2f(280,22),FString::Printf(TEXT("%d W   /   %d L"),All.Wins,All.Losses),15,Ink,178);
                const FString Detail = All.Streak >= 2 ? FString::Printf(TEXT("%d wins in a row"),All.Streak) :
                    All.Totals.FastestKmh ? FString::Printf(TEXT("Fastest  ·  %d km/h"),All.Totals.FastestKmh) :
                    FString::Printf(TEXT("%d%% wins"),All.WinRate());
                TextAt(B+FVector2f(280,47),Detail,12,Hover ? Pine : Muted,178);
            }
        }
        const auto Shortcut = [&](int32 Id, const TCHAR* Key, const FString& Label)
        {
            const auto [B,Size] = Layout.Shortcut(Id);
            const bool Hover = Hot(Id);
            Box(B,Size,Pressed == Id ? Cream : Hover ? Honey : Surface);
            const float Width = Pad ? 36.f : 25.f;
            const auto K = B + FVector2f(12,12);
            FSlateDrawElement::MakeBox(Out,++Layer,Geo(K,{Width,24}),Hover ? &DarkPrompt : &PromptOutline,
                ESlateDrawEffect::None,FLinearColor::Transparent);
            TextAt(K+FVector2f(Width*.5f,12),Key,12,Hover ? Pine : Cream,Width-4);
            TextAt(B+FVector2f((Size.X+Width+6)*.5f,24),Label,15,Hover ? Pine : Cream,Size.X-Width-28);
        };
        Shortcut(QuickPractice,!Pad ? TEXT("F") : Sony ? TEXT("L1") : TEXT("LB"),TextOf(FPlayer::FreePlayRow).Label);
        Shortcut(QuickDuel,!Pad ? TEXT("1") : Sony ? TEXT("R1") : TEXT("RB"),
            FString::Printf(TEXT("%s  ·  %s"),TextOf(FPlayer::DuelRow).Label,PaddleBotName(Player->GetPreferences().BotLevel)));
    }
    TextAt(Axis+FVector2f(0,-30),PageTitle(Player->GetHomePage()),14,Honey,316);
    for (const int32 Row : Layout.Rows)
    {
        const auto [B,Size] = Layout.Row(Row);
        const bool Selected = Row == Active;
        const auto Ink = Selected ? Pine : Cream;
        const auto Accent = Selected ? Pine : Honey;
        if (Row == FPlayer::MapRow)
        {
            TGuardValue<float> KeepCourt(PageOpacity,1.f);
            Box(B,Size,Selected ? Honey : Surface);
            const auto Venue = Player->GetActiveVisualStyle();
            if (Thumbnails.IsValidIndex(int32(Venue)) && Thumbnails[int32(Venue)].GetResourceObject())
                FSlateDrawElement::MakeBox(Out,++Layer,Geo(B+FVector2f(8,16),{122,46}),&Thumbnails[int32(Venue)]);
            const auto Key = !Player->UsesMenuGamepad() ? TEXT("C") : Player->UsesPlayStation() ? TEXT("Square") : TEXT("X");
            TextAt(B+FVector2f(222,17),PaddleStyle::GetName(Venue),16,Ink,170);
            TextAt(B+FVector2f(222,39),PaddleMap::Name(Player->GetSelectedMap()),12,Selected ? Pine : Muted,170);
            const float KeyWidth = Player->UsesMenuGamepad() && Player->UsesPlayStation() ? 48.f : 20.f;
            const FVector2f K = B + FVector2f(222-(KeyWidth+120)*.5f,51);
            FSlateDrawElement::MakeBox(Out,++Layer,Geo(K,{KeyWidth,20}),Selected ? &DarkPrompt : &PromptOutline,
                ESlateDrawEffect::None,FLinearColor::Transparent);
            TextAt(K+FVector2f(KeyWidth*.5f,10),Key,10,Ink,KeyWidth-4);
            TextAt(K+FVector2f(KeyWidth+63,10),TEXT("Change court"),12,Accent,115);
        }
        else if (Row == FPlayer::StartCardRow)
        {
            if (Selected) Box(B,Size,Pressed == Row ? Cream : Honey);
            else FSlateDrawElement::MakeBox(Out,++Layer,Geo(B,Size),&CardOutline,ESlateDrawEffect::None,Surface);
            TextAt(B+FVector2f(158,19),TEXT("START HERE"),13,Accent,290);
            TextAt(B+FVector2f(158,44),TEXT("Learn to drive"),23,Ink,290);
        }
        else if (Row == FPlayer::DismissCardRow)
        {
            if (Selected) Box(B,Size,Honey);
            TextAt(B+Size*.5f,TEXT("Don’t show this again"),13,Selected ? Pine : Muted,290);
        }
        else if (Row == FPlayer::BotLevelRow)
        {
            if (Selected) Box(B,Size,Honey);
            const float Y = Size.Y*.5f;
            TextAt(B+FVector2f(20,Y),TEXT("‹"),22,Accent,32);
            TextAt(B+FVector2f(98,Y),TextOf(Row).Label,18,Ink,116);
            TextAt(B+FVector2f(221,Y),PaddleBotName(Player->GetPreferences().BotLevel),16,Accent,112);
            TextAt(B+FVector2f(296,Y),TEXT("›"),22,Accent,32);
        }
        else Action(B,Size,Row,TextOf(Row).Label,Row == FPlayer::BackRow ? 17 : Player->GetHomePage() == FPlayer::EHomePage::Main ? 24 : 22);
    }
    // One line under the rows: what the highlighted entry does, or why it could not.
    const FString& Feedback = Player->GetMenuFeedback();
    const FString Hint = Active == FPlayer::ChampionshipRow && !SeasonHint.IsEmpty() ? SeasonHint : FString(TextOf(Active).Hint);
    TextAt(Axis+FVector2f(0,Player->GetHomePage() == FPlayer::EHomePage::Main ? 440.f : Layout.Bottom()+16),
        Feedback.IsEmpty() ? Hint : Feedback,13,Feedback.IsEmpty() ? Cream : Honey,316);
    if (ReturnFade > 0) Box({0,0}, Layout.Size, Pine.CopyWithNewOpacity(ReturnFade));
    return Layer;
}

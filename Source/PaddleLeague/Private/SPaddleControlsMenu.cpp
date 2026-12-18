#include "SPaddleControlsMenu.h"
#include "SPaddlePlayOverlay.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputKeyEventArgs.h"
#include "Widgets/SLeafWidget.h"
#include "Misc/App.h"
#include "PaddlePlayerController.h"
#include "PaddleSkins.h"
#include "PaddleBoost.h"
#include "PaddleOnline.h"
#include "PaddleCar.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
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
    const FLinearColor White = FLinearColor::White;
    const FLinearColor Navy(.003f,.016f,.043f);
    const FLinearColor Ice = FLinearColor::FromSRGBColor(FColor(133,233,255));
    const FLinearColor Muted(.56f,.71f,.82f);
    const FLinearColor Surface(.025f,.065f,.12f);
    const FSlateRoundedBoxBrush PromptOutline(FLinearColor::Transparent, 7.f, White, 1.6f);
    const FSlateColorBrush Solid(White);
    const FSlateColorBrush Scrim(FLinearColor(.002f,.014f,.039f,.73f));
    const FSlateColorBrush Fallback(FLinearColor(.002f,.011f,.027f,.83f));
    const FSlateColorBrush Divider(FLinearColor(1,1,1,.28f));
    const FSlateRoundedBoxBrush Thumb(Ice,4);
    const FScrollBarStyle ScrollStyle = FScrollBarStyle().SetVerticalBackgroundImage(Divider)
        .SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDraggedThumbImage(Thumb);
    const FButtonStyle QuietButton = FButtonStyle()
        .SetNormal(FSlateColorBrush(FLinearColor::Transparent))
        .SetHovered(FSlateColorBrush(FLinearColor(1,1,1,.09f)))
        .SetPressed(FSlateColorBrush(FLinearColor(1,1,1,.17f)))
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));

    FSlateFontInfo Font(int32 Size, bool bBold, bool bItalic = false)
    {
        return FCoreStyle::GetDefaultFontStyle(bItalic ? (bBold ? TEXT("BoldItalic") : TEXT("Italic"))
            : (bBold ? TEXT("Bold") : TEXT("Regular")), Size);
    }

    TSharedRef<SWidget> Rule(const FSlateBrush& Brush = Divider)
    {
        return SNew(SImage).Image(&Brush).Visibility(EVisibility::HitTestInvisible);
    }

    // A read-only schematic: the highlighted control follows the actual binding,
    // including individual stick directions after a swap.
    class SBindingDiagram : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SBindingDiagram) {}
            SLATE_ARGUMENT(TWeakObjectPtr<FPlayer>, Player)
        SLATE_END_ARGS()

        void Construct(const FArguments& Args)
        {
            Owner = Args._Player;
            SetCanTick(false);
        }

        FVector2D ComputeDesiredSize(float) const override { return FVector2D(360,226); }

        int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
            FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const override
        {
            if (!Owner.IsValid()) return Layer;
            const int32 Row = Owner->GetSelectedRow();
            const FKey Input = Row < FPlayer::ControlCount && !Owner->IsCapturingBinding()
                ? Owner->EditingKey(Row) : EKeys::Invalid;
            const auto Geo = [&G](FVector2f Pos, FVector2f Size)
            {
                return G.ToPaintGeometry(Size,FSlateLayoutTransform(Pos));
            };
            const FLinearColor Tint = Style.GetColorAndOpacityTint();
            const auto Line = [&](TArray<FVector2f> Points, bool bActive = false)
            {
                FSlateDrawElement::MakeLines(Out,++Layer,G.ToPaintGeometry(),MoveTemp(Points),
                    ESlateDrawEffect::None,(bActive ? Ice : Muted) * Tint,true,bActive ? 5.f : 2.f);
            };
            static const FSlateRoundedBoxBrush Button(White);
            const auto Key = [&](FVector2f Center, FVector2f Size, const FKey& Id, const TCHAR* Label)
            {
                const bool bActive = Id == Input;
                FSlateDrawElement::MakeBox(Out,++Layer,Geo(Center-Size*.5f,Size),&Button,
                    ESlateDrawEffect::None,(bActive ? Ice : FLinearColor(.07f,.145f,.22f))*Tint);
                if (!*Label) return;
                const auto Face = Font(11,true);
                const FVector2f Extent(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label,Face));
                FSlateDrawElement::MakeText(Out,++Layer,Geo(Center-Extent*.5f,Extent),FString(Label),Face,
                    ESlateDrawEffect::None,(bActive ? Navy : White)*Tint);
            };

            if (Owner->BindingDevice != FPlayer::EDevice::Gamepad)
            {
                // Compact physical layout. Always print the actual binding below,
                // including keys outside the letter block and non-US labels.
                const auto RowOfKeys = [&](const TCHAR* Keys, float X, float Y)
                {
                    for (; *Keys; ++Keys, X += 34)
                    {
                        const FString Letter = FString::Chr(*Keys);
                        const FKey Id = *Keys >= '0' && *Keys <= '9'
                            ? FInputKeyManager::Get().GetKeyFromCodes(*Keys, *Keys)
                            : FKey(FName(*Letter));
                        Key({X,Y},{31,30},Id,*Letter);
                    }
                };
                RowOfKeys(TEXT("1234567890"),18,38);
                RowOfKeys(TEXT("QWERTYUIOP"),28,72);
                RowOfKeys(TEXT("ASDFGHJKL"),38,106);
                RowOfKeys(TEXT("ZXCVBNM"),78,140);
                Key({29,140},{56,30},EKeys::LeftShift,TEXT("Shift"));
                Key({29,174},{56,30},EKeys::LeftControl,TEXT("Ctrl"));
                Key({147,174},{168,30},EKeys::SpaceBar,TEXT("Space"));
                Key({316,140},{28,30},EKeys::Up,TEXT("↑"));
                Key({285,174},{28,30},EKeys::Left,TEXT("←"));
                Key({316,174},{28,30},EKeys::Down,TEXT("↓"));
                Key({347,174},{28,30},EKeys::Right,TEXT("→"));
                return Layer;
            }

            const bool Sony = Owner->UsesPlayStation();
            // Outline mirrored about the centre. Leave the shoulders above the shell.
            for (float Side : {-1.f,1.f})
            {
                TArray<FVector2f> Shell = {{0,67},{66,67},{86,61},{106,61},{122,66},{136,78},
                    {145,94},{152,118},{162,161},{165,192},{163,204},{157,213},{149,217},
                    {138,217},{129,212},{97,173},{84,166},{76,165},{64,170},{49,171},{35,165},{0,165}};
                for (auto& V : Shell) V.X = 180 + V.X*Side;
                Line(MoveTemp(Shell));
                const bool bLeft = Side < 0;
                Key({180+Side*100,16},{51,23},bLeft ? EKeys::Gamepad_LeftTriggerAxis : EKeys::Gamepad_RightTriggerAxis,
                    Sony ? (bLeft ? TEXT("L2") : TEXT("R2")) : (bLeft ? TEXT("LT") : TEXT("RT")));
                Key({180+Side*100,43},{72,22},bLeft ? EKeys::Gamepad_LeftShoulder : EKeys::Gamepad_RightShoulder,
                    Sony ? (bLeft ? TEXT("L1") : TEXT("R1")) : (bLeft ? TEXT("LB") : TEXT("RB")));
            }
            const auto Stick = [&](FVector2f Center, bool bLeft)
            {
                Key(Center,{44,44},bLeft ? EKeys::Gamepad_LeftThumbstick : EKeys::Gamepad_RightThumbstick,
                    Sony ? (bLeft ? TEXT("L3") : TEXT("R3")) : (bLeft ? TEXT("LS") : TEXT("RS")));
                const FKey Directions[] = {
                    bLeft ? EKeys::Gamepad_LeftStick_Right : EKeys::Gamepad_RightStick_Right,
                    bLeft ? EKeys::Gamepad_LeftStick_Up : EKeys::Gamepad_RightStick_Up,
                    bLeft ? EKeys::Gamepad_LeftStick_Left : EKeys::Gamepad_RightStick_Left,
                    bLeft ? EKeys::Gamepad_LeftStick_Down : EKeys::Gamepad_RightStick_Down
                };
                for (int32 I=0; I<4; ++I)
                {
                    TArray<FVector2f> Arc;
                    for (int32 J=-5; J<=5; ++J)
                    {
                        const float Angle = I*UE_HALF_PI + .13f*J;
                        Arc.Add(Center+FVector2f(FMath::Cos(Angle),-FMath::Sin(Angle))*26.f);
                    }
                    Line(MoveTemp(Arc), Input == Directions[I]);
                }
            };
            Stick({78,105},true);
            Stick({236,135},false);
            Key({284,82},{25,25},EKeys::Gamepad_FaceButton_Top,Sony ? TEXT("△") : TEXT("Y"));
            Key({284,124},{25,25},EKeys::Gamepad_FaceButton_Bottom,Sony ? TEXT("×") : TEXT("A"));
            Key({263,103},{25,25},EKeys::Gamepad_FaceButton_Left,Sony ? TEXT("□") : TEXT("X"));
            Key({305,103},{25,25},EKeys::Gamepad_FaceButton_Right,Sony ? TEXT("○") : TEXT("B"));
            Key({124,120},{14,17},EKeys::Gamepad_DPad_Up,TEXT(""));
            Key({124,150},{14,17},EKeys::Gamepad_DPad_Down,TEXT(""));
            Key({109,135},{17,14},EKeys::Gamepad_DPad_Left,TEXT(""));
            Key({139,135},{17,14},EKeys::Gamepad_DPad_Right,TEXT(""));
            Key({151,88},{28,18},EKeys::Gamepad_Special_Left,TEXT("−"));
            Key({209,88},{28,18},EKeys::Gamepad_Special_Right,TEXT("+"));
            return Layer;
        }
    private:
        TWeakObjectPtr<FPlayer> Owner;
    };

    const TCHAR* PreferenceLabel(int32 Row)
    {
        static const TCHAR* Labels[] = {
            TEXT("Preset"),
            TEXT("Camera shake"),
            TEXT("Field of view"),
            TEXT("Distance"),
            TEXT("Height"),
            TEXT("Angle"),
            TEXT("Stiffness"),
            TEXT("Swivel speed"),
            TEXT("Transition speed"),
            TEXT("Invert swivel pitch"),
            TEXT("Ball camera (keyboard)"),
            TEXT("Ball camera (controller)"),
            TEXT("Demo transition time"),
            TEXT("Preview spawn transition time"),
            TEXT("Change spawn preview time"),
            TEXT("Center dot"),
            TEXT("Stick dead zone"),
            TEXT("Display mode"),
            TEXT("Resolution"),
            TEXT("Render scale"),
            TEXT("Frame rate limit"),
            TEXT("VSync"),
            TEXT("Menu & background limit"),
            TEXT("Show FPS"),
            TEXT("Boost meter"),
            TEXT("Ball cam indicator"),
            TEXT("Flip availability"),
            TEXT("Flip reset notice"),
            TEXT("Visual style"),
            TEXT("Graphics quality"),
            TEXT("Environment detail"),
            TEXT("Grass"),
            TEXT("Master"), TEXT("Engine"), TEXT("Sound effects"), TEXT("Ambience"), TEXT("Crowd"),
        };
        static_assert(UE_ARRAY_COUNT(Labels) == FPlayer::EndRow - FPlayer::FirstPreference);
        return Labels[Row - FPlayer::FirstPreference];
    }

    TSharedRef<SWidget> Prompt(const TCHAR* Label, TWeakObjectPtr<FPlayer> Owner = nullptr, const TCHAR* Sony = nullptr)
    {
        return SNew(SBorder).BorderImage(&PromptOutline).Padding(FMargin(7,2))
            [SNew(STextBlock).Font(Font(13,true)).ColorAndOpacity(White).Text_Lambda([Label, Owner, Sony]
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
    Page->AddSlot().Position(FVector2D(54,30)).Size(FVector2D(410,76))
    [
        SNew(STextBlock).Text(FText::FromString(TEXT("SETTINGS"))).Font(Font(47,true,true)).ColorAndOpacity(White)
    ];
    if (!bHome)
    {
        if (Player->IsInDuel()) Page->AddSlot().Position(FVector2D(Player->IsLan() ? 860 : 630,48)).Size(FVector2D(286,42))[MakeAction(
            Player->IsPrivateMatch() ? TEXT("Leave match") : Player->IsLan() ? TEXT("Leave LAN match") : TEXT("Leave for training"), SwitchModeAction)];
        if (!Player->IsLan()) Page->AddSlot().Position(FVector2D(928,48)).Size(FVector2D(218,42))[MakeAction(TEXT("Main Menu"), HomeAction)];
    }
    Page->AddSlot().Position(FVector2D(54,122)).Size(FVector2D(1172,52))
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[MakeTab(TEXT("Driving"),0)]
        + SHorizontalBox::Slot().AutoWidth()[MakeTab(TEXT("Aerial & camera"),1)]
        + SHorizontalBox::Slot().AutoWidth()[MakeTab(TEXT("View & stick"),2)]
        + SHorizontalBox::Slot().AutoWidth()[MakeTab(TEXT("Video"),3)]
        + SHorizontalBox::Slot().AutoWidth()[MakeTab(TEXT("Audio"),4)]
    ];
    Page->AddSlot().Position(FVector2D(54,174)).Size(FVector2D(1172,1))[Rule()];

    Page->AddSlot().Position(FVector2D(42,204)).Size(FVector2D(555,324))
    [
        SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{ return Player.IsValid() ? Player->GetMenuSection() : 0; })
        + SWidgetSwitcher::Slot()[MakeTable(0,FPlayer::DrivingCount)]
        + SWidgetSwitcher::Slot()[MakeTable(FPlayer::DrivingCount,FPlayer::ControlCount)]
        + SWidgetSwitcher::Slot()[MakeTable(FPlayer::FirstPreference,FPlayer::FirstVideo)]
        + SWidgetSwitcher::Slot()[MakeTable(FPlayer::FirstVideo,FPlayer::MasterRow)]
        + SWidgetSwitcher::Slot()[MakeTable(FPlayer::MasterRow,FPlayer::EndRow)]
    ];
    Page->AddSlot().Position(FVector2D(634,204)).Size(FVector2D(592,333))[MakeDetails()];
    Page->AddSlot().Position(FVector2D(634,550)).Size(FVector2D(592,80))
    [
        SNew(STextBlock).Text(this,&SPaddleControlsMenu::GetStatus).WrapTextAt(592)
        .Font(Font(15,false,true)).ColorAndOpacity_Lambda([this]
        {
            return FSlateColor(Player.IsValid() && !Player->GetMenuFeedback().IsEmpty() ? Ice : White);
        })
    ];
    Page->AddSlot().Position(FVector2D(54,552)).Size(FVector2D(540,48))
    [
        SNew(SHorizontalBox)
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
                    SNew(STextBlock).Font(Font(16,true,true)).ColorAndOpacity(White)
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
            SNew(STextBlock).ColorAndOpacity(White).Font(Font(13,true))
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
        if (auto* Widget = Rows.Find(Row))
            Lists[Player->GetMenuSection()]->ScrollDescendantIntoView(*Widget, false, EDescendantScrollDestination::IntoView);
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
        .OnClicked_Lambda([this,Section]
        {
            if (Player.IsValid() && !Player->IsCapturingBinding()) Player->SelectMenuSection(Section);
            return FReply::Handled();
        })
        [
            SNew(SOverlay)
            + SOverlay::Slot().VAlign(VAlign_Center).Padding(22,0,22,10)
            [
                SNew(STextBlock).Text(FText::FromString(Title)).Font(Font(19,true,true))
                .ColorAndOpacity_Lambda([Current]{ return FSlateColor(Current() ? Ice : White); })
            ]
            + SOverlay::Slot().VAlign(VAlign_Bottom).Padding(6,0)
            [
                SNew(SBox).HeightOverride(5)
                [SNew(SImage).Image(&Solid).ColorAndOpacity_Lambda([Current]
                    { return FSlateColor(Current() ? Ice : FLinearColor::Transparent); })]
            ]
        ];
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeTable(int32 First, int32 Last)
{
    const int32 Section = First == 0 ? 0 : First == FPlayer::DrivingCount ? 1 : First == FPlayer::FirstPreference ? 2 : First == FPlayer::MasterRow ? 4 : 3;
    auto& List = Lists[Section];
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
        List->AddSlot()[Widget];
    }
    return List.ToSharedRef();
}

TSharedRef<SWidget> SPaddleControlsMenu::MakeRow(int32 Row)
{
    const bool bBinding = Row < FPlayer::ControlCount;
    const FString Name = bBinding ? FPlayer::GetControlLabel(static_cast<EPaddleControl>(Row)) : PreferenceLabel(Row);
    const auto Focused = [this,Row]{ return Player.IsValid() && (Player->IsLeaveFocused() ? Row == SwitchModeAction : Player->GetSelectedRow() == Row); };
    const auto Locked = [this,Row]{ return Row == FPlayer::ResolutionRow && Player.IsValid() && Player->IsResolutionFixed(); };
    const auto Ink = [Focused,Locked]{ return FSlateColor(Focused() ? Navy : Locked() ? Muted : White); };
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
    const auto BarColor = [this,Row,Focused]
    {
        if (Focused()) return FSlateColor(Ice);
        const auto* Widget = Rows.Find(Row);
        return FSlateColor(Widget && (*Widget)->IsHovered() ? FLinearColor(.3f,.8f,1,.12f) : FLinearColor::Transparent);
    };
    TSharedPtr<SWidget> VolumeSlider;
    if (Row >= FPlayer::MasterRow)
    {
        VolumeSlider = SNew(SBox).WidthOverride(122).VAlign(VAlign_Center)
        [
            SNew(SSlider).IsFocusable(false).StepSize(.01f)
            .SliderBarColor_Lambda([Focused]{ return Focused() ? Navy : Muted; })
            .SliderHandleColor_Lambda([Focused]{ return Focused() ? Navy : Ice; })
            .Value_Lambda([this, Row] { return Player.IsValid() ? .01f * Player->GetPreferences().Volume[Row-FPlayer::MasterRow] : 0.f; })
            .OnValueChanged_Lambda([this, Row](float Value)
            {
                if (Player.IsValid()) Player->SetVolume(Row, FMath::RoundToInt(Value * 100));
            })
        ];
    }
    const FSlateRenderTransform Slant(FShear2D(-.36f,0));
    return SNew(SBox).HeightOverride(54)
    [
        SNew(SOverlay)
        + SOverlay::Slot().VAlign(VAlign_Bottom).Padding(25,0,24,0)[SNew(SBox).HeightOverride(1)[Rule()]]
        + SOverlay::Slot().Padding(22,1,11,1)
        [
            SNew(SImage).Image(&Solid).ColorAndOpacity_Lambda(BarColor).RenderTransform(Slant)
            .RenderTransformPivot(FVector2D(.5,.5)).Visibility(EVisibility::HitTestInvisible)
        ]
        + SOverlay::Slot().HAlign(HAlign_Left).Padding(11,1,0,1)
        [
            SNew(SBox).WidthOverride(6)
            [SNew(SImage).Image(&Solid).ColorAndOpacity_Lambda(BarColor).RenderTransform(Slant)
                .RenderTransformPivot(FVector2D(.5,.5)).Visibility(EVisibility::HitTestInvisible)]
        ]
        + SOverlay::Slot().Padding(12,1)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)
            [
                SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(FMargin(21,0,2,0))
                .HAlign(HAlign_Left).VAlign(VAlign_Center).OnClicked_Lambda([Click]{ return Click(0); })
                [Fit(SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(18,true,true))
                    .ColorAndOpacity_Lambda(Ink).WrapTextAt(Row >= FPlayer::FirstVideo ? 210.f : 259.f))]
            ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SBox).WidthOverride(bBinding ? 242 : Row >= FPlayer::FirstVideo ? 276 : 212)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth()[bBinding ? SNullWidget::NullWidget : Arrow(-1)]
                    + SHorizontalBox::Slot().AutoWidth()[VolumeSlider ? VolumeSlider.ToSharedRef() : SNullWidget::NullWidget]
                    + SHorizontalBox::Slot().FillWidth(1)
                    [
                        SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false)
                        .OnClicked_Lambda([Click]{ return Click(0); }).HAlign(HAlign_Center).VAlign(VAlign_Center)
                        [Fit(SNew(STextBlock).Text(this,&SPaddleControlsMenu::GetValue,Row)
                            .Font(Font(18,true,true)).ColorAndOpacity_Lambda(Ink))]
                    ]
                    + SHorizontalBox::Slot().AutoWidth()[bBinding ? SNullWidget::NullWidget : Arrow(1)]
                ]
            ]
        ]
    ];
}

FText SPaddleControlsMenu::GetValue(int32 Row) const
{
    if (!Player.IsValid()) return FText::GetEmpty();
    if (Row < FPlayer::ControlCount)
    {
        if (Player->IsCapturingBinding() && Player->GetSelectedRow() == Row)
            return FText::FromString(TEXT("Listening…"));
        return FText::FromString(Player->GetBindingLabel(Player->EditingKey(Row)));
    }
    const FPaddlePreferences& P = Player->GetPreferences();
    if (Row >= FPlayer::MasterRow) return FText::FromString(FString::Printf(TEXT("%d%%"), P.Volume[Row-FPlayer::MasterRow]));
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
    auto Panel = SNew(SCanvas);
    Panel->AddSlot().Size(FVector2D(592,333))[Rule(Fallback)];
    Panel->AddSlot().Size(FVector2D(592,333))
    [
        SNew(SImage).Image(&Preview)
        .Visibility_Lambda([this]{ return Preview.GetResourceObject() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
    ];
    Panel->AddSlot().Position(FVector2D(0,51)).Size(FVector2D(592,282))
    [
        SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .Visibility_Lambda([this]{ return Preview.GetResourceObject() ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [
                SNew(SBindingDiagram).Player(Player).Visibility_Lambda([this]
                {
                    return Player.IsValid() && Player->GetMenuSection() < 2 ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                })
            ]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,12,0,0)
            [
                SNew(STextBlock).Font(Font(20,true,true)).ColorAndOpacity(Ice).Text_Lambda([this]
                {
                    if (!Player.IsValid()) return FText::GetEmpty();
                    if (Player->GetMenuSection() == 4)
                        return FText::FromString(Player->GetSelectedRow() >= FPlayer::MasterRow ?
                            FString(PreferenceLabel(Player->GetSelectedRow())) + TEXT("   ") + GetValue(Player->GetSelectedRow()).ToString() : TEXT("Audio"));
                    if (Player->GetMenuSection() >= 2)
                    {
                        // During the first layout pass the preview has not been requested yet.
                        return LastRow == Player->GetSelectedRow() ? FText::FromString(TEXT("Preview unavailable"))
                            : FText::GetEmpty();
                    }
                    if (Player->GetSelectedRow() >= FPlayer::ControlCount) return FText::FromString(Player->BindingDevice == FPlayer::EDevice::Gamepad ? TEXT("Gamepad") : TEXT("Keyboard"));
                    return GetValue(Player->GetSelectedRow());
                })
            ]
        ]
    ];
    Panel->AddSlot().Position(FVector2D(0,0)).Size(FVector2D(592,333))
    [
        SNew(SPaddlePlayOverlay).Player(Player).Mode(EPaddleOverlay::Preview)
        .Visibility_Lambda([this]{ return Player.IsValid() && (Player->GetSelectedRow() == FPlayer::BoostMeterRow
            || Player->GetSelectedRow() == FPlayer::BallCamIndicatorRow)
            ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
    ];
    // Show the selected channel at a glance, independently of master gain.
    auto Meter = SNew(SHorizontalBox);
    for (int32 I = 0; I < 20; ++I)
    {
        Meter->AddSlot().FillWidth(1).Padding(2,0).VAlign(VAlign_Bottom)
        [
            SNew(SBox).HeightOverride(12 + 4 * I)
            [
                SNew(SImage).Image(&Solid).ColorAndOpacity_Lambda([this,I]
                {
                    const int32 Index = Player.IsValid() ? Player->GetSelectedRow() - FPlayer::MasterRow : -1;
                    return FSlateColor(Index >= 0 && Player->GetPreferences().Volume[Index] > I * 5 ? Ice : Surface);
                })
            ]
        ];
    }
    Panel->AddSlot().Position(FVector2D(104,68)).Size(FVector2D(384,92))
    [
        SNew(SBox).Visibility_Lambda([this]{ return Player.IsValid() && Player->GetSelectedRow() >= FPlayer::MasterRow ?
            EVisibility::HitTestInvisible : EVisibility::Collapsed; })[Meter]
    ];
    using Device = FPlayer::EDevice;
    const auto DeviceButton = [this](Device Id, const TCHAR* Title)
    {
        return SNew(SButton).ButtonStyle(&QuietButton).IsFocusable(false).ContentPadding(FMargin(12,2))
            .OnClicked_Lambda([this,Id]
            {
                if (Player.IsValid()) Player->SelectDevice(Id);
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Font(Font(16,true,true)).Text(FText::FromString(Title))
                .ColorAndOpacity_Lambda([this,Id]
                {
                    return FSlateColor(Player.IsValid() && Player->BindingDevice == Id ? Ice : Muted);
                })
            ];
    };
    Panel->AddSlot().Position(FVector2D(0,10)).Size(FVector2D(592,36))
    [
        SNew(SBox).HAlign(HAlign_Center)
        .Visibility_Lambda([this]{ return Player.IsValid() && Player->GetMenuSection() < 2 ? EVisibility::Visible : EVisibility::Collapsed; })
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[DeviceButton(Device::Keyboard,TEXT("Keyboard"))]
            + SHorizontalBox::Slot().AutoWidth()[DeviceButton(Device::Alternate,TEXT("Alternate key"))]
            + SHorizontalBox::Slot().AutoWidth()[DeviceButton(Device::Gamepad,TEXT("Controller"))]
        ]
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
            SNew(SBorder).BorderImage(&Solid).Padding(FMargin(14,0)).VAlign(VAlign_Center).HAlign(HAlign_Center)
            .BorderBackgroundColor_Lambda([Active]{ return Active() ? Ice : FLinearColor::Transparent; })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0,0,12,0).VAlign(VAlign_Center)
                [
                    SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{return Player.IsValid() && Player->UsesMenuGamepad() ? 1 : 0;})
                    .Visibility_Lambda([Row,Active]{ return Row > FPlayer::ControlCount && !Active() ? EVisibility::Visible : EVisibility::Collapsed; })
                    + SWidgetSwitcher::Slot()[Prompt(TEXT("Esc"))]
                    + SWidgetSwitcher::Slot()[Prompt(TEXT("B"),Player,TEXT("Circle"))]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                SNew(STextBlock).Font(Font(Row > FPlayer::ControlCount ? 16 : 14,true,true))
                .ColorAndOpacity_Lambda([Active]{ return FSlateColor(Active() ? Navy : White); })
                .Text_Lambda([this,Title,Row]
                {
                    const bool Pad = Player.IsValid() && Player->UsesMenuGamepad();
                    FString Key;
                    const bool Sony = Pad && Player->UsesPlayStation();
                    if (Row == ClearAction) Key = Sony ? TEXT("Triangle    ") : Pad ? TEXT("Y    ") : TEXT("Del    ");
                    if (Row == HomeAction) Key = Sony ? TEXT("Square    ") : Pad ? TEXT("X    ") : TEXT("M    ");
                    if (Row == SwitchModeAction && Pad) Key = Sony ? TEXT("Share    ") : TEXT("View    ");
                    return FText::FromString(Key + Title);
                })
                ]
            ]
        ];
}

FText SPaddleControlsMenu::GetStatus() const
{
    if (!Player.IsValid()) return FText::GetEmpty();
    if (!Player->GetMenuFeedback().IsEmpty()) return FText::FromString(Player->GetMenuFeedback());
    if (Player->IsCapturingBinding()) return FText::FromString(Player->BindingDevice == FPlayer::EDevice::Gamepad
        ? TEXT("Press a gamepad button or move a stick.") : TEXT("Press a keyboard key. Esc cancels."));
    if (Player->IsLeaveFocused()) return FText::FromString(TEXT("Confirm to leave this match."));
    const int32 Row = Player->GetSelectedRow();
    if (Row == FPlayer::ControlCount)
    {
        if (Player->GetMenuSection() == 4) return FText::FromString(TEXT("Reset all four volumes."));
        if (Player->GetMenuSection() < 2) return FText::FromString(Player->BindingDevice == FPlayer::EDevice::Gamepad ? TEXT("Reset controller bindings.") : TEXT("Reset primary and alternate keyboard bindings."));
        return FText::FromString(Player->GetMenuSection() == 2 ? TEXT("Reset camera and stick settings only.")
            : TEXT("Reset display settings and this court’s graphics."));
    }
    if (Row == FPlayer::ControlCount+1) return FText::FromString(Player->IsHome() ? TEXT("Return to the main menu.") : TEXT("Resume play."));
    if (Row < FPlayer::ControlCount)
        return FText::FromString(Player->UsesMenuGamepad() ? TEXT("Press the right stick to switch inputs. Press A / Cross to rebind.")
            : TEXT("Space switches inputs. Click or press Enter to rebind. Delete clears the selected binding."));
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
    struct FHomeLayout
    {
        float Scale;
        float Step;
        FVector2f Size;
        FVector2f Origin;
        FHomeLayout(const FGeometry& G, const FPlayer& Owner)
        {
            const bool bConfirm = Owner.IsConfirmingLeave();
            Step = Owner.IsOnlineMenu() ? 70.f : 60.f;
            Size = FVector2f(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1280, Size.Y / 720));
            Size /= Scale;
            Origin = bConfirm ? (Size - FVector2f(504, 200)) * .5f : FVector2f(64, (Size.Y - 720) * .5f + 267);
        }

        FVector2f Button(int32 Index, bool bConfirm) const
        {
            // Up from Free Play selects the map, the last entry in the navigation cycle.
            if (Index == APaddlePlayerController::MapRow) return Origin - FVector2f(0, 60);
            return Origin + (bConfirm ? FVector2f(30 + Index * 228, 106) : FVector2f(0, Index * Step));
        }

        FVector2f GarageButton(int32 Index) const
        {
            if (Index == VehicleTab || Index == BoostTab)
                return Origin + FVector2f(Index == VehicleTab ? 0 : 151, -77);
            if (Index == PreviousCar || Index == NextCar)
                return Origin + FVector2f(Index == PreviousCar ? 0 : 338, 0);
            return Origin + FVector2f(0, 137 + 66 * Index);
        }
    };
}

void SPaddleHome::Construct(const FArguments& Arguments)
{
    Player = Arguments._Player;
    if (Player.IsValid() && Player->IsConfirmingLeave())
        ChildSlot[SNew(SBackgroundBlur).BlurStrength(7.f).LowQualityFallbackBrush(&Fallback).Visibility(EVisibility::HitTestInvisible)];
    else if (Player.IsValid() && Player->GetHomeChoice() == 2)
        ReturnFade = .5f;
    SetCanTick(true);
}

void SPaddleHome::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
    SCompoundWidget::Tick(Geometry, Time, DeltaTime);
    ReturnFade = FMath::Max(0.f, ReturnFade - DeltaTime * 5.f);
    Invalidate(EInvalidateWidgetReason::Paint);
    if (!Player.IsValid()) SetCanTick(false);
}

int32 SPaddleHome::Hit(const FGeometry& Geometry, const FPointerEvent& Event) const
{
    if (!Player.IsValid()) return INDEX_NONE;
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
    for (int32 I = 0; I < Player->HomeRows(); ++I)
    {
        const auto Point = Cursor - Layout.Button(I, bConfirm);
        const float Height = I == APaddlePlayerController::MapRow ? 46.f : bConfirm ? 58.f : Layout.Step - 8;
        if (Point.Y >= 0 && Point.Y < Height && Point.X >= 0 && Point.X < (bConfirm ? 216 : 316)) return I;
    }
    return INDEX_NONE;
}

FReply SPaddleHome::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    Player->UseMenuPointer();
    Pressed = Hit(G, E);
    if (Pressed >= 0) Player->HighlightHome(Pressed);
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPaddleHome::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
    if (E.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
    if (Player.IsValid() && Pressed != INDEX_NONE && Pressed == Hit(G, E))
    {
        if (Pressed == PasteCode) Player->PasteMatchCode();
        else if (Pressed == VehicleTab || Pressed == BoostTab) Player->SetBoostTab(Pressed == BoostTab);
        else if (Pressed == PreviousCar || Pressed == NextCar) Player->BrowseGarage(Pressed == NextCar ? 1 : -1);
        else if (Pressed == APaddlePlayerController::MapRow)
        {
            const FHomeLayout Layout(G, *Player.Get());
            const FVector2f Cursor = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Layout.Scale;
            const float X = Cursor.X - Layout.Button(Pressed, false).X;
            Player->CycleHomeMap(X >= 50 && X < 108 ? -1 : 1);
        }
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
        if (Pressed == INDEX_NONE) Player->OrbitBy(-.34f * E.GetCursorDelta().X);
    }
    else
    {
        Hovered = Hit(G, E);
        if (Hovered >= 0) Player->HighlightHome(Hovered);
    }
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Handled();
}

FReply SPaddleHome::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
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
    const bool bConfirm = Player->IsConfirmingLeave();
    const FHomeLayout Layout(G, *Player.Get());
    const auto O = Layout.Origin;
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
        Layer = SCompoundWidget::OnPaint(Args,G,Clip,Out,Layer,Style,bEnabled);
        Box({0,0}, Layout.Size, {.002f,.005f,.016f,.65f});
        Box(O, {504,200}, Navy);
        Box(O, {504,4}, Ice);
        Label(O + FVector2f(34,30), Player->IsConfirmingQuit() ? TEXT("Quit Paddle League?") :
            Player->IsLan() && Player->HasAuthority() ? TEXT("End match for everyone?") : TEXT("Leave this match?"), 24, White, -.18f);
        for (int32 I = 0; I < 2; ++I)
        {
            const auto B = Layout.Button(I, true);
            Box(B, {216,58}, Active == I ? Ice : Surface, -.28f);
            Label(B + FVector2f(I ? 43 : 82, 12), I ? (Player->IsConfirmingQuit() ? TEXT("Quit game") : TEXT("Leave match")) : TEXT("Stay"),
                16, Active == I ? Navy : White, -.18f);
        }
        return Layer;
    }

    FSlateDrawElement::MakeGradient(Out, ++Layer, Geo({0,0}, {670, Layout.Size.Y}),
        {FSlateGradientStop(FVector2f(0,0), Navy),
         FSlateGradientStop(FVector2f(210,0), {.003f,.016f,.043f,.90f}),
         FSlateGradientStop(FVector2f(670,0), {.003f,.016f,.043f,0})}, Orient_Vertical);
    if (Player->IsGarage())
    {
        const auto Models = PaddleSkins::Models();
        const auto Effects = PaddleBoost::Styles();
        const bool bBoost = Player->IsBoostTab();
        const int32 Index = bBoost ? Player->PreviewBoost() : Player->PreviewModel();
        const int32 Count = bBoost ? Effects.Num() : Models.Num();
        const bool bEquipped = Index == (bBoost ? Player->EquippedBoost() : Player->EquippedModel());
        const bool bPad = Player->UsesMenuGamepad();
        Label(O + FVector2f(6,-215), TEXT("GARAGE"), 57, White, -.28f);
        Box(O + FVector2f(0,-121), {94,5}, Ice, -.32f);
        Box(O + FVector2f(101,-121), {11,5}, Ice, -.32f);
        Box(O + FVector2f(119,-121), {5,5}, Ice, -.32f);
        for (int32 Tab : {VehicleTab, BoostTab})
        {
            const auto B = Layout.GarageButton(Tab);
            const bool bActive = (Tab == BoostTab) == bBoost;
            const bool bHot = !bPad && (Pressed == Tab || Hovered == Tab);
            Box(B, {144,46}, bActive ? Ice : Surface, -.16f);
            Label(B + FVector2f(Tab == BoostTab ? 39 : 28, 11), Tab == BoostTab ? TEXT("BOOST") : TEXT("VEHICLE"),
                14, bActive ? Navy : bHot ? Ice : White, -.12f);
            if (bHot && !bActive) Box(B + FVector2f(-3,43), {144,3}, Ice);
        }
        Label(O + FVector2f(311,-65), bPad ? (Player->UsesPlayStation() ? TEXT("L1 / R1") : TEXT("LB / RB")) : TEXT("TAB"), 13, Ice, 0);
        Label(O + FVector2f(311,95), *FString::Printf(TEXT("%02d / %02d"), Index + 1, Count), 13, White, 0);
        const FString Name(bBoost ? Effects[Index].Label : Models[Index].Label);
        const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        // Leave padding between the name and both browse arrows.
        const float NaturalWidth = Measure->Measure(Name, Font(26,true)).X;
        const int32 NameSize = NaturalWidth > 270.f ? FMath::FloorToInt(26.f * 270.f / NaturalWidth) : 26;
        const float Width = NameSize == 26 ? NaturalWidth : Measure->Measure(Name, Font(NameSize,true)).X;
        Label(O + FVector2f((390 - Width) * .5f, 8 + (26 - NameSize) * .75f), *Name, NameSize, White, -.18f);
        for (int32 I : {PreviousCar, NextCar})
        {
            const FVector2f B = Layout.GarageButton(I);
            const bool bHot = !bPad && (Pressed == I || Hovered == I);
            const float Sign = I == PreviousCar ? -1.f : 1.f;
            Box(B, {52,58}, bHot ? Ice : Surface, -.16f);
            FSlateDrawElement::MakeLines(Out, ++Layer, Geo(B, {52,58}),
                TArray<FVector2f>{{26-4*Sign,18},{26+6*Sign,29},{26-4*Sign,40}},
                ESlateDrawEffect::None, bHot ? Navy : Ice, true, 3.f);
        }
        const float Span = 394.f / Count;
        for (int32 I = 0; I < Count; ++I)
        {
            const FLinearColor Tint = bBoost ? FLinearColor::FromSRGBColor(Effects[I].Light) : Ice;
            Box(O + FVector2f(I * Span, 77), {Span - 4, I == Index ? 5.f : 3.f}, I == Index ? Tint : Surface);
        }
        if (bEquipped)
        {
            FSlateDrawElement::MakeLines(Out, ++Layer, Geo(O + FVector2f(0,99), {22,18}),
                TArray<FVector2f>{{1,8},{7,14},{20,1}}, ESlateDrawEffect::None, Ice, true, 3.f);
            Label(O + FVector2f(30,95), TEXT("EQUIPPED"), 13, Ice, 0);
        }
        else Label(O + FVector2f(0,95), TEXT("EQUIPS ON EXIT"), 13, Muted, 0);
        for (int32 I = 0; I < Player->HomeRows(); ++I)
        {
            const FVector2f B = Layout.GarageButton(I);
            const auto Color = I == Active ? Navy : White;
            Box(B, {316,58}, I == Active ? Ice : Surface, -.32f);
            Label(B + FVector2f(24,11), TEXT("Done"), 20, Color, -.18f);
            const bool Sony = bPad && Player->UsesPlayStation();
            const TCHAR* Key = Sony ? TEXT("Cross / Circle") : bPad ? TEXT("A / B") : TEXT("Enter / Esc");
            Label(B + FVector2f(bPad && !Sony ? 241 : 160,18), Key, 13, I == Active ? Navy : Ice, 0);
        }
        if (!Player->GetMenuFeedback().IsEmpty())
            Label(O + FVector2f(0,334), *Player->GetMenuFeedback(), 14, White, 0);
        else if (bBoost)
            Label(O + FVector2f(0,277), *FString::Printf(TEXT("Vehicle   /   %s"), Models[Player->PreviewModel()].Label), 13, Ice, 0);
        else if (Models[Index].IsShift())
            Label(O + FVector2f(0,277), bPad ? TEXT("Click both sticks to transform") : TEXT("Press T to transform"), 13, Ice, 0);
        else if (Models[Index].IsBike())
            Label(O + FVector2f(0,277), TEXT("Offline only   /   Kestrel online"), 13, Ice, 0);
        else Label(O + FVector2f(0,277), *FString::Printf(TEXT("Boost   /   %s"), Effects[Player->PreviewBoost()].Label), 13, Ice, 0);
        const FVector2f Hints(O.X, Layout.Size.Y - 82);
        Label(Hints, bPad ? TEXT("D-pad") : TEXT("Left / Right"), 14, Ice, 0);
        Label(Hints + FVector2f(bPad ? 70 : 111,0), TEXT("Browse"), 14, White, 0);
        Box(Hints + FVector2f(204,0), {1,24}, Muted);
        Label(Hints + FVector2f(228,0), bPad ? TEXT("RS") : TEXT("Drag"), 14, Ice, 0);
        Label(Hints + FVector2f(bPad ? 264 : 284,0), TEXT("Orbit"), 14, White, 0);
        return Layer;
    }
    Label(O + FVector2f(8,-234), TEXT("PADDLE"), 66, White, -.32f);
    Label(O + FVector2f(0,-166), TEXT("LEAGUE"), 66, Ice, -.32f);
    Box(O + FVector2f(-12,-200), {40,4}, White, -.32f);
    Box(O + FVector2f(328,-105), {39,4}, Ice, -.32f);

    const bool bOnline = Player->IsOnlineMenu();
    const auto* Online = UPaddleOnline::Get(Player->GetWorld());
    const bool bBusy = bOnline && Online && Online->IsBusy();
    const auto* Driver = Cast<APaddleCar>(Player->GetPawn());
    const bool bBike = Driver && Driver->IsBikePrototype();
    const TCHAR* Main[] = {TEXT("Free Play"), TEXT("Play 1v1"), TEXT("Settings"), TEXT("Online"), TEXT("Garage"), TEXT("Quit")};
    if (bBike)
    {
        Main[0] = TEXT("Bike Free Play");
        Main[1] = TEXT("Bike vs Car");
        Main[3] = Driver->ShowsBikeOverlay() ? TEXT("Hitbox on") : TEXT("Hitbox off");
        Main[4] = Driver->HasBikeAccelerationBonus() ? TEXT("Accel +10%") : TEXT("Accel stock");
        Label(O + FVector2f(0,375), TEXT("Hold Powerslide and steer to lean"), 15, Ice, -.10f);
    }
    static_assert(UE_ARRAY_COUNT(Main) == FPlayer::MapRow);
    const TCHAR* Private[] = {TEXT("Host match"), TEXT("Join match"), bBusy ? TEXT("Cancel") : TEXT("Back")};
    const TCHAR* Lan[] = {bBusy ? TEXT("Reconnecting") : TEXT("Retry LAN"), bBusy ? TEXT("Cancel") : TEXT("Back")};
    const auto Titles = Player->IsLanRecovery() ? Lan : bOnline ? Private : Main;
    if (Player->IsLanRecovery() && Online)
    {
        Label(O + FVector2f(3,-39), TEXT("LAN   /   1V1 + 2V2"), 15, Ice, -.12f);
        Box(O + FVector2f(0,148), {524,44}, Navy);
        Label(O + FVector2f(10,159), *Online->Feedback(), 13, Ice, 0);
    }
    else if (bOnline)
    {
        Label(O + FVector2f(3,-39), *FString::Printf(TEXT("PRIVATE   /   1V1 + 2V2   /   v%s"), *UPaddleOnline::Release()), 15, Ice, -.12f);
        Label(O + FVector2f(0,211), TEXT("MATCH CODE"), 13, White, 0);
        const FString Code = UPaddleOnline::Format(Player->JoinCode());
        Box(O + FVector2f(0,238), {418,50}, Navy);
        Box(O + FVector2f(0,238), {3,50}, Active == 1 ? Ice : Muted);
        Label(O + FVector2f(14,250), Code.IsEmpty() ? TEXT("Type code or paste") : *Code, 15, Code.IsEmpty() ? Muted : White, 0);
        Box(O + FVector2f(338,244), {74,38}, Surface);
        Label(O + FVector2f(350,253), TEXT("Paste"), 14, Ice, 0);
        const FString Feedback = Online ? Online->Feedback() : FString();
        if (!Feedback.IsEmpty())
        {
            Box(O + FVector2f(0,296), {524,44}, Navy);
            Label(O + FVector2f(10,307), *Feedback, 13, Ice, 0);
        }
        else Label(O + FVector2f(0,304), TEXT("The host shares a code once the court opens."), 13, White, 0);
    }
    for (int32 I = 0; I < Player->HomeRows(); ++I)
    {
        const auto B = Layout.Button(I, false);
        const bool bSelected = I == Active;
        const auto Color = bSelected ? Navy : White;
        if (I == APaddlePlayerController::MapRow)
        {
            Box(B, {316,46}, bSelected ? Ice : Surface, -.32f);
            Label(B + FVector2f(18,11), TEXT("MAP"), 13, bSelected ? Navy : Ice, -.12f);
            const auto Map = Player->GetSelectedMap();
            Label(B + FVector2f(Map == EPaddleMap::RaisedGoals ? 117 : Map == EPaddleMap::SplitGoals ? 129 : 139,9), PaddleMap::Name(Map), 17, Color, -.15f);
            for (float Sign : {-1.f,1.f})
            {
                const float X = 185 + Sign * 109;
                FSlateDrawElement::MakeLines(Out, ++Layer, Geo(B, {316,46}),
                    TArray<FVector2f>{{X,16},{X+Sign*6,23},{X,30}}, ESlateDrawEffect::None, Color, true, 2.f);
            }
            continue;
        }
        const float Height = Layout.Step - 8;
        if (bSelected)
        {
            Box(B, {316,Height}, Ice, -.39f);
            Box(B - FVector2f(14,0), {5,Height}, {.02f,.91f,1.f}, -.39f);
        }
        if (I + 1 < (bOnline ? Player->HomeRows() : APaddlePlayerController::MapRow)) Box(B + FVector2f(0,Height+4), {289,1}, {1,1,1,.25f});
        Label(B + FVector2f(74,Height*.5f-22), Titles[I], 22, Color, -.20f);
        const auto Stroke = [&](TArray<FVector2f> Points, float Width = 3.f)
        {
            FSlateDrawElement::MakeLines(Out, ++Layer, Geo(B + FVector2f(33,Height*.5f), {310,58}),
                MoveTemp(Points), ESlateDrawEffect::None, Color, true, Width);
        };
        if (bSelected)
        {
            for (float X : {237.f, 250.f}) Stroke({{X,-9},{X+9,0},{X,9}}, 4);
        }
        if (bOnline)
        {
            const int32 Icon = Player->IsLanRecovery() ? I + 1 : I;
            if (Icon == 0) { Stroke({{-12,0},{12,0}}); Stroke({{0,-12},{0,12}}); }
            if (Icon == 1) { Stroke({{-14,0},{8,0}}); Stroke({{0,-9},{9,0},{0,9}}); }
            if (Icon == 2) { Stroke({{12,0},{-10,0}}); Stroke({{0,-10},{-10,0},{0,10}}); }
            continue;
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
        if (bBike && I == 3)
        {
            Stroke({{-13,-10},{13,-10},{13,10},{-13,10},{-13,-10}}, 2);
            Stroke({{-5,6},{5,-6}});
            continue;
        }
        if (bBike && I == 4)
        {
            for (float X : {-12.f,0.f,12.f}) Stroke({{X-4,-9},{X+4,0},{X-4,9}});
            continue;
        }
        if (I == 3)
        {
            for (float Radius : {5.f, 11.f, 17.f})
            {
                TArray<FVector2f> Wave;
                for (int J = -8; J <= 8; ++J)
                    Wave.Emplace(Radius * FMath::Sin(.13f * J), 8 - Radius * FMath::Cos(.13f * J));
                Stroke(MoveTemp(Wave));
            }
        }
        if (I == FPlayer::GarageRow)
        {
            Stroke({{-16,11},{-16,0},{-11,-4},{-7,-12},{7,-12},{11,-4},{16,0},{16,11},{-16,11}}, 2);
            Stroke({{-11,-4},{11,-4}}, 2);
            Stroke({{-12,3},{-6,3}});
            Stroke({{6,3},{12,3}});
            for (float S : {-1.f,1.f}) Stroke({{S*12,11},{S*12,15}}, 5);
        }
        if (I == FPlayer::GarageRow + 1)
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
    if (ReturnFade > 0) Box({0,0}, Layout.Size, {.003f,.016f,.043f,ReturnFade});
    return Layer;
}

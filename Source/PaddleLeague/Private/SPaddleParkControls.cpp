#include "SPaddleParkControls.h"

#include "PaddlePlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SPaddleParkControls::Construct(const FArguments& Args)
{
    const auto Player = Args._Player;
    const bool bLobby = Player->InLobby();
    const bool bPause = Player->IsFreePlayPaused();
    const bool bHost = Player->HasAuthority();
    const FLinearColor Ice = FLinearColor::FromSRGBColor(FColor(133,233,255));
    const FLinearColor Amber = FLinearColor::FromSRGBColor(FColor(255,190,67));
    const FLinearColor Navy(.003f,.016f,.043f,.96f), Surface(.026f,.064f,.12f), Muted(.48f,.64f,.78f);
    const auto White = FCoreStyle::Get().GetBrush("WhiteBrush");
    const auto Font = [](int32 Size) { return FCoreStyle::GetDefaultFontStyle("Bold",Size); };
    const auto Read = [Player] { return Player.IsValid() ? Player->GetParkSettings() : FPaddleParkSettings{}; };
    const auto Rows = SNew(SVerticalBox);
    const auto Columns = SNew(SHorizontalBox);
    if (!bLobby)
    {
        Rows->AddSlot().AutoHeight().Padding(2,0,2,12)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().VAlign(VAlign_Center)
            [ SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Ice).Text(FText::FromString(TEXT("RESHUFFLE"))) ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Muted).Text_Lambda([Player]
                {
                    if (Player.IsValid() && Player->UsesMenuGamepad())
                        return FText::FromString(Player->UsesPlayStation() ? TEXT("Triangle   Tune") : TEXT("Y   Tune"));
                    return FText::FromString(TEXT("Tab   Tune"));
                })
            ]
        ];
    }

    const TCHAR* Labels[] = {TEXT("Obstacle size"), TEXT("Obstacle count"), TEXT("Randomness")};
    for (int32 I = 0; I < FPaddleParkSettings::Rows; ++I)
    {
        const auto Selected = [Player,I] { return Player.IsValid() && Player->ParkSelection() == I; };
        const auto Auto = [Read,I] { return I != 2 && Read().Randomness == 100; };
        const int32 Steps = FPaddleParkSettings::MaxStep(I);
        const auto Row = SNew(SBorder).BorderImage(White).Padding(14,7)
            .BorderBackgroundColor_Lambda([=]{ return Selected() ? FLinearColor(.038f,.14f,.22f) : Surface; })
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot()
                    [ SNew(STextBlock).Font(Font(13)).ColorAndOpacity(FLinearColor::White).Text(FText::FromString(Labels[I])) ]
                    + SHorizontalBox::Slot().AutoWidth()
                    [
                        SNew(STextBlock).Font(Font(13)).ColorAndOpacity_Lambda([=]{ return FSlateColor(Selected() ? Amber : Ice); })
                        .Text_Lambda([=]
                        {
                            const auto S = Read();
                            if (Auto()) return FText::FromString(TEXT("Auto"));
                            if (I == 1) return FText::AsNumber(S.Count);
                            return FText::FromString(FString::Printf(TEXT("%d%%"), I == 0 ? S.Size : S.Randomness));
                        })
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
                [
                    SNew(SBox).HeightOverride(22)
                    [
                        SNew(SSlider).IsFocusable(false).StepSize(1.f / Steps)
                        .Locked_Lambda([=]{ return !bHost || Auto(); })
                        .OnMouseCaptureBegin_Lambda([Player]
                        {
                            if (Player.IsValid()) Player->UseMenuPointer();
                        })
                        .SliderBarColor(Muted)
                        .SliderHandleColor_Lambda([=]{ return Auto() ? Muted : Selected() ? Amber : Ice; })
                        .Value_Lambda([=]{ return float(Read().Step(I)) / Steps; })
                        .OnValueChanged_Lambda([=](float Value)
                        {
                            if (Player.IsValid()) Player->SetParkStep(I,FMath::RoundToInt(Value * Steps));
                        })
                    ]
                ]
            ];
        if (bLobby) Columns->AddSlot().Padding(I == 0 ? 0.f : 12.f,0,0,0)[Row];
        else Rows->AddSlot().AutoHeight().Padding(0,0,0,6)[Row];
    }
    if (bLobby) Rows->AddSlot().AutoHeight()[Columns];
    else
    {
        Rows->AddSlot().AutoHeight().Padding(2,5,0,0)
        [
            SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Muted)
            .Text(FText::FromString(TEXT("100% randomizes size, count and shapes.")))
        ];
        if (bPause) Rows->AddSlot().AutoHeight().Padding(2,3,0,0)
        [
            SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Amber)
            .Text(FText::FromString(TEXT("Changes reset the car and ball.")))
        ];
    }

    // Match the centered design coordinates used by the underlying menu's paint and hit tests.
    SetVisibility(TAttribute<EVisibility>::CreateLambda([Player]
    {
        return Player.IsValid() && Player->ShowParkSettings() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
    }));
    ChildSlot
    [
        SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
        [
            SNew(SBox).WidthOverride(bLobby ? 1120 : 1280).HeightOverride(bLobby ? 760 : 720)
            .HAlign(HAlign_Left).VAlign(VAlign_Top).Visibility(EVisibility::SelfHitTestInvisible)
            .Padding(bLobby ? FMargin(126,448,0,0) : FMargin(bPause ? 454 : 862,bPause ? 217 : 184,0,0))
            [
                SNew(SBox).WidthOverride(bLobby ? 868 : 372)
                [
                    SNew(SBorder).BorderImage(White).BorderBackgroundColor(Navy).Padding(bLobby ? 0 : 16)
                    [Rows]
                ]
            ]
        ]
    ];
}

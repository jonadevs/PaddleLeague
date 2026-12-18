#include "SPaddleParkControls.h"

#include "PaddlePlayerController.h"
#include "PaddleTouring.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SPaddleParkControls::Construct(const FArguments& Args)
{
    const auto Player = Args._Player;
    const bool bLobby = Player->InLobby();
    const bool bHost = Player->HasAuthority();
    using namespace Touring;
    const auto Read = [Player] { return Player.IsValid() ? Player->GetParkSettings() : FPaddleParkSettings{}; };
    const auto Rows = SNew(SVerticalBox);
    const auto Columns = SNew(SHorizontalBox);
    const TCHAR* Labels[] = {bLobby ? TEXT("Obstacle size") : TEXT("Size"),
        bLobby ? TEXT("Obstacle count") : TEXT("Count"), TEXT("Randomness")};
    for (int32 I = 0; I < FPaddleParkSettings::Rows; ++I)
    {
        const auto Selected = [Player,I] { return Player.IsValid() && Player->ParkSelection() == I; };
        const auto Auto = [Read,I] { return I != 2 && Read().Randomness == 100; };
        const int32 Steps = FPaddleParkSettings::MaxStep(I);
        const auto Row = SNew(SBorder).BorderImage_Lambda([=]{ return Selected() ? &Focus : &Tile; }).Padding(14,7)
            .BorderBackgroundColor_Lambda([=]{ return Selected() ? FLinearColor::White : Surface; })
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot()
                    [ SNew(STextBlock).Font(Font(bLobby ? 13 : 12)).ColorAndOpacity(Cream).Text(FText::FromString(Labels[I])) ]
                    + SHorizontalBox::Slot().AutoWidth()
                    [
                        SNew(STextBlock).Font(Font(bLobby ? 13 : 12)).ColorAndOpacity_Lambda([=]{ return FSlateColor(Selected() ? Honey : Cream); })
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
                        SNew(STrack).IsFocusable(false).StepSize(1.f / Steps)
                        .Locked_Lambda([=]{ return !bHost || Auto(); })
                        .OnMouseCaptureBegin_Lambda([Player]
                        {
                            if (Player.IsValid()) Player->UseMenuPointer();
                        })
                        .Value_Lambda([=]{ return float(Read().Step(I)) / Steps; })
                        .OnValueChanged_Lambda([=](float Value)
                        {
                            if (Player.IsValid()) Player->SetParkStep(I,FMath::RoundToInt(Value * Steps));
                        })
                    ]
                ]
            ];
        Columns->AddSlot().Padding(I == 0 ? 0.f : 10.f,0,0,0)[Row];
    }
    Rows->AddSlot().AutoHeight()[Columns];

    // Match the centered design coordinates used by the underlying menu's paint and hit tests.
    SetVisibility(TAttribute<EVisibility>::CreateLambda([Player]
    {
        return Player.IsValid() && Player->LobbyOption == INDEX_NONE && Player->ShowParkSettings()
            ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
    }));
    ChildSlot
    [
        SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
        [
            SNew(SBox).WidthOverride(bLobby ? 1120 : 1280).HeightOverride(bLobby ? 760 : 720)
            .HAlign(HAlign_Left).VAlign(VAlign_Top).Visibility(EVisibility::SelfHitTestInvisible)
            .Padding(bLobby ? FMargin(126,448,0,0) : FMargin(44,555,0,0))
            [
                SNew(SBox).WidthOverride(bLobby ? 868 : 608)
                [
                    SNew(SBorder).BorderImage(&Button).BorderBackgroundColor(Pine.CopyWithNewOpacity(.96f)).Padding(0)
                    [Rows]
                ]
            ]
        ]
    ];
}

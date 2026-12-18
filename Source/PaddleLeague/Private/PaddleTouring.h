#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Input/SSlider.h"

// Shared between manually painted overlays and composed Slate widgets.
namespace Touring
{
    inline const FLinearColor Cream = FLinearColor::FromSRGBColor(FColor(255,246,231));
    inline const FLinearColor Honey = FLinearColor::FromSRGBColor(FColor(255,217,133));
    inline const FLinearColor Pine = FLinearColor::FromSRGBColor(FColor(10,30,27));
    inline const FLinearColor Surface = FLinearColor::FromSRGBColor(FColor(34,53,49));
    inline const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(194,204,194));
    inline const FLinearColor TeamBlue = FLinearColor::FromSRGBColor(FColor(119,204,255));
    inline const FLinearColor TeamOrange = FLinearColor::FromSRGBColor(FColor(255,164,92));
    inline const FSlateRoundedBoxBrush Button(FLinearColor::White, 12.f);
    inline const FSlateRoundedBoxBrush Tile(FLinearColor::White, 7.f);
    inline const FSlateRoundedBoxBrush Focus(Honey.CopyWithNewOpacity(.16f), 12.f, Honey, 2.5f);

    FSlateFontInfo Font(int32 Size, bool Bold = true);
    FSlateFontInfo Numeric(int32 Size);
    FSlateFontInfo Title(int32 Size);
    FVector2f Measure(const FString& Text, const FSlateFontInfo& Face);
    void Label(const FGeometry& G, FSlateWindowElementList& Out, int32& Layer, float Scale,
        FVector2f Center, const FString& Text, FSlateFontInfo Face, FLinearColor Color, float MaxWidth);

    // Keep Slate's native slider input, capture and stepping. Paint the two track colors
    // using the same thumb size and travel as SSlider::PositionToValue.
    class STrack final : public SSlider
    {
    public:
        void Construct(const FArguments& Args);
        int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&,
            FSlateWindowElementList&, int32, const FWidgetStyle&, bool) const override;
    };
}

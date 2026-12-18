#include "PaddleTouring.h"

#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"

namespace Touring
{
    static TSharedRef<FCompositeFont> LoadFace(const TCHAR* Filename)
    {
        return MakeShared<FCompositeFont>(NAME_None, FPaths::ProjectDir() / TEXT("Fonts") / Filename,
            EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    }

    FSlateFontInfo Font(int32 Size, bool Bold)
    {
        static const auto Heavy = LoadFace(TEXT("Montserrat-ExtraBold.ttf"));
        static const auto Regular = LoadFace(TEXT("Montserrat-SemiBold.ttf"));
        return FSlateFontInfo(Bold ? Heavy : Regular, Size);
    }

    FSlateFontInfo Numeric(int32 Size)
    {
        auto Face = Font(Size);
        Face.bForceMonospaced = true;
        Face.MonospacedWidth = 1.f;
        return Face;
    }

    FSlateFontInfo Title(int32 Size)
    {
        static const auto Script = LoadFace(TEXT("Lobster-Regular.ttf"));
        return FSlateFontInfo(Script, Size);
    }

    FVector2f Measure(const FString& Text, const FSlateFontInfo& Face)
    {
        return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text,Face));
    }

    void Label(const FGeometry& G, FSlateWindowElementList& Out, int32& Layer, float Scale,
        FVector2f Center, const FString& Text, FSlateFontInfo Face, FLinearColor Color, float MaxWidth)
    {
        if (Text.IsEmpty()) return;
        FVector2f Size = Measure(Text,Face);
        if (Size.X > MaxWidth)
        {
            Face.Size = FMath::Max(1.f, FMath::FloorToFloat(Face.Size * MaxWidth / Size.X));
            Size = Measure(Text,Face);
        }
        const FVector2f Pos = Center - Size * .5f;
        FSlateDrawElement::MakeText(Out, ++Layer, G.ToPaintGeometry(Size,FSlateLayoutTransform(Scale,Pos*Scale)),
            Text, Face, ESlateDrawEffect::None, Color);
    }

    void STrack::Construct(const FArguments& Args)
    {
        static const FSliderStyle TrackStyle = []{
            FSliderStyle Result;
            const FSlateRoundedBoxBrush Dot(FLinearColor::White, FVector2f(20,20));
            Result.SetNormalThumbImage(Dot).SetHoveredThumbImage(Dot).SetDisabledThumbImage(Dot);
            return Result;
        }();
        SSlider::Construct(Args);
        SetStyle(&TrackStyle);
        SetIndentHandle(false);
    }

    int32 STrack::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& WidgetStyle, bool Enabled) const
    {
        const FVector2f Size(G.GetLocalSize());
        const float Diameter = GetThumbImage()->ImageSize.X;
        const float Travel = Size.X - Diameter;
        if (Travel <= 0) return Layer;
        const float Filled = Travel * GetNormalizedValue();
        const FLinearColor Tint = WidgetStyle.GetColorAndOpacityTint() * FLinearColor(1,1,1,Enabled && !IsLocked() ? 1.f : .42f);
        static const FSlateRoundedBoxBrush Round(FLinearColor::White);
        const auto Draw = [&](FVector2f P, FVector2f Extent, const FLinearColor& Color)
        {
            FSlateDrawElement::MakeBox(Out,++Layer,G.ToPaintGeometry(Extent,FSlateLayoutTransform(P)),
                &Round,ESlateDrawEffect::None,Color*Tint);
        };
        const FVector2f Start(Diameter*.5f,Size.Y*.5f-4);
        Draw(Start,{Travel,8},FLinearColor(1,1,1,.23f));
        if (Filled > 0) Draw(Start,{Filled,8},Honey);
        const FVector2f Knob(Filled,(Size.Y-Diameter)*.5f);
        Draw(Knob+FVector2f(0,2),{Diameter,Diameter},FLinearColor(0,0,0,.4f));
        Draw(Knob,{Diameter,Diameter},FLinearColor::White);
        return Layer;
    }
}

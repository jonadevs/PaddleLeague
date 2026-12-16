#include "PaddleGraphics.h"

namespace
{
    bool IsLevel(int32 Value) { return Value >= 0 && Value < PaddleGraphics::LevelCount; }
    bool IsBasePreset(int32 Value)
    {
        return Value >= static_cast<int32>(EPaddleGraphicsPreset::Performance)
            && Value <= static_cast<int32>(EPaddleGraphicsPreset::Quality);
    }
}

void FPaddleGraphicsChoice::SelectPreset(EPaddleGraphicsPreset NewPreset)
{
    if (!IsBasePreset(static_cast<int32>(NewPreset))) return;
    Preset = static_cast<int32>(NewPreset);
    Grass = -1;
    Environment = -1;
}

bool FPaddleGraphicsChoice::SetGrass(int32 Level, EPaddleVisualStyle Style)
{
    if (!PaddleGraphics::HasGrass(Style) || !IsLevel(Level)) return false;
    Grass = Level == PaddleGraphics::GetPresetDetail(GetPreset()).Grass ? -1 : Level;
    return true;
}

bool FPaddleGraphicsChoice::SetEnvironment(int32 Level)
{
    if (!IsLevel(Level)) return false;
    Environment = Level == PaddleGraphics::GetPresetDetail(GetPreset()).Environment ? -1 : Level;
    return true;
}

void FPaddleGraphicsChoice::Clamp(EPaddleVisualStyle Style)
{
    if (!IsBasePreset(Preset)) Preset = static_cast<int32>(EPaddleGraphicsPreset::Quality);
    const FPaddleGraphicsDetail Base = PaddleGraphics::GetPresetDetail(GetPreset());
    if (!IsLevel(Grass) || !PaddleGraphics::HasGrass(Style) || Grass == Base.Grass) Grass = -1;
    if (!IsLevel(Environment) || Environment == Base.Environment) Environment = -1;
}

const TCHAR* PaddleGraphics::GetPresetName(EPaddleGraphicsPreset Preset)
{
    switch (Preset)
    {
    case EPaddleGraphicsPreset::Performance: return TEXT("Performance");
    case EPaddleGraphicsPreset::Balanced: return TEXT("Balanced");
    case EPaddleGraphicsPreset::Quality: return TEXT("Quality");
    default: return TEXT("Custom");
    }
}

bool PaddleGraphics::HasGrass(EPaddleVisualStyle Style)
{
    return Style == EPaddleVisualStyle::Stadium || Style == EPaddleVisualStyle::Breakwater;
}

FPaddleGraphicsDetail PaddleGraphics::GetPresetDetail(EPaddleGraphicsPreset Preset)
{
    FPaddleGraphicsDetail Detail;
    switch (Preset)
    {
    case EPaddleGraphicsPreset::Performance:
        Detail.Shadows = Detail.Reflections = Detail.Grass = Detail.Environment = Detail.Effects = 0;
        break;
    case EPaddleGraphicsPreset::Balanced:
        // Keeps nearby detail and cuts distant scenery, shadow range and reflection cost first.
        Detail.Shadows = Detail.Reflections = Detail.Grass = Detail.Environment = 1;
        Detail.Effects = 2;
        break;
    default:
        break;
    }
    return Detail;
}

FPaddleGraphicsDetail PaddleGraphics::Resolve(const FPaddleGraphicsChoice& Choice, EPaddleVisualStyle Style)
{
    FPaddleGraphicsChoice Valid = Choice;
    Valid.Clamp(Style);
    FPaddleGraphicsDetail Detail = GetPresetDetail(Valid.GetPreset());
    if (Valid.Grass >= 0) Detail.Grass = static_cast<uint8>(Valid.Grass);
    if (Valid.Environment >= 0) Detail.Environment = static_cast<uint8>(Valid.Environment);
    return Detail;
}

Scalability::FQualityLevels PaddleGraphics::ToQualityLevels(const FPaddleGraphicsChoice& Choice, EPaddleVisualStyle Style,
    const Scalability::FQualityLevels& Current)
{
    FPaddleGraphicsChoice Valid = Choice;
    Valid.Clamp(Style);
    const FPaddleGraphicsDetail Detail = Resolve(Valid, Style);
    const auto Engine = [](uint8 Level) { return static_cast<int32>(Level) + 1; };
    const int32 Base = static_cast<int32>(Valid.Preset) + 1;

    Scalability::FQualityLevels Levels = Current;
    Levels.ShadowQuality = Engine(Detail.Shadows);
    Levels.ReflectionQuality = Engine(Detail.Reflections);
    Levels.FoliageQuality = Engine(Detail.Grass);
    Levels.ViewDistanceQuality = Engine(Detail.Environment);
    Levels.EffectsQuality = Engine(Detail.Effects);
    Levels.PostProcessQuality = Engine(Detail.Effects);
    Levels.AntiAliasingQuality = Base;
    Levels.TextureQuality = Base;
    Levels.ShadingQuality = Base;
    Levels.GlobalIlluminationQuality = Base;
    Levels.LandscapeQuality = Base;
    Levels.ResolutionQuality = Current.ResolutionQuality;
    return Levels;
}

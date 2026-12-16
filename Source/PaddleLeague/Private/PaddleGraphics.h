#pragma once

#include "CoreMinimal.h"
#include "PaddleStyle.h"
#include "Scalability.h"
#include "PaddleGraphics.generated.h"

// Graphics quality, one saved choice per visual style (Planung/VisualStyles.md section 3).
//
// A choice is a base preset plus two optional Customize overrides:
//   Grass               Flat, Sparse or Dense. Stadium and Breakwater; the other styles have painted surfaces.
//   Environment detail  Low, Medium or High: crowd, flags, clouds, birds, haze and distant scenery.
// An override of -1 follows the preset. Setting an override to the preset's own value clears it, so the choice
// shows Custom exactly when it differs from its preset. Choosing a preset clears both overrides. Shadows,
// reflections and effects always follow the preset.
//
// Saved in FPaddlePreferences as integers so the save format stays stable. Never renumber the presets or
// EPaddleVisualStyle: the per-style array is indexed by that enum.
USTRUCT()
struct FPaddleGraphicsChoice
{
    GENERATED_BODY()

    // EPaddleGraphicsPreset: 0 Performance, 1 Balanced, 2 Quality.
    UPROPERTY()
    int32 Preset = static_cast<int32>(EPaddleGraphicsPreset::Quality);
    UPROPERTY()
    int32 Grass = -1;
    UPROPERTY()
    int32 Environment = -1;

    EPaddleGraphicsPreset GetPreset() const { return static_cast<EPaddleGraphicsPreset>(Preset); }
    bool IsCustom() const { return Grass >= 0 || Environment >= 0; }
    // The preset name the menu shows: the base preset, or Custom.
    EPaddleGraphicsPreset GetShownPreset() const { return IsCustom() ? EPaddleGraphicsPreset::Custom : GetPreset(); }

    // Selecting a preset restores its full set, so it clears both overrides. Custom is not a preset to select.
    void SelectPreset(EPaddleGraphicsPreset NewPreset);
    // False, and no change, for a style without grass or a level outside 0..2.
    bool SetGrass(int32 Level, EPaddleVisualStyle Style);
    bool SetEnvironment(int32 Level);
    // Repairs a choice from an old or damaged save: unknown presets become Quality, out-of-range or unavailable
    // overrides are cleared, and an override equal to its preset's value is dropped.
    void Clamp(EPaddleVisualStyle Style);

    bool operator==(const FPaddleGraphicsChoice& Other) const
    {
        return Preset == Other.Preset && Grass == Other.Grass && Environment == Other.Environment;
    }
};

namespace PaddleGraphics
{
    constexpr int32 StyleCount = static_cast<int32>(EPaddleVisualStyle::Count);
    constexpr int32 LevelCount = 3;

    const TCHAR* GetPresetName(EPaddleGraphicsPreset Preset);
    // Stadium and Breakwater draw grass blades and offer the Grass override.
    bool HasGrass(EPaddleVisualStyle Style);

    // The internal levels of a preset (section 3.2): Performance all Low; Balanced Medium with High effects;
    // Quality all High.
    FPaddleGraphicsDetail GetPresetDetail(EPaddleGraphicsPreset Preset);
    // The preset's levels with the choice's overrides applied. A style without grass gets the preset's level.
    FPaddleGraphicsDetail Resolve(const FPaddleGraphicsChoice& Choice, EPaddleVisualStyle Style);

    // Engine scalability for a choice (section 3.3). Each group maps Low/Medium/High to engine level 1/2/3, never
    // 0, so car and ball keep their sun shadows even on Performance:
    //   Shadows -> sg.ShadowQuality, Reflections -> sg.ReflectionQuality, Grass -> sg.FoliageQuality,
    //   Environment -> sg.ViewDistanceQuality, Effects -> sg.EffectsQuality and sg.PostProcessQuality.
    // Anti-aliasing, textures, shading, global illumination and landscape follow the base preset.
    // ResolutionQuality is copied from Current unchanged: the render scale belongs to Settings > Video.
    // Quality resolves to engine level 3 everywhere, which is what the game used before graphics presets existed.
    Scalability::FQualityLevels ToQualityLevels(const FPaddleGraphicsChoice& Choice, EPaddleVisualStyle Style,
        const Scalability::FQualityLevels& Current);
}

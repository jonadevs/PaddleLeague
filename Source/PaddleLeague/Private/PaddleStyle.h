#pragma once

#include "CoreMinimal.h"

// Visual styles (TODO.md item 10, Planung/VisualStyles.md).
//
// A style selects the court art, skins and an optional goal celebration sound.
// Boost pad visuals, collision, physics, timers, camera rules, input, HUD and
// gameplay audio cues never depend on it. APaddleArena owns every collision shape; the active APaddleCourtStyle is a separate
// visual-only actor the game mode spawns and can swap at any time, even while the world is paused.
enum class EPaddleVisualStyle : uint8
{
    Stadium,
    Classic,
    AlpineDusk,
    Breakwater,
    Cove,
    Glasshouse,
    PocketLeague,
    Soundcheck,
    BlueHour,
    Kiln,
    PaperValley,
    NightMail,
    Totality,
    Count
};

namespace PaddleStyle
{
    const TCHAR* GetName(EPaddleVisualStyle Style);
    constexpr bool HasGoalShow(EPaddleVisualStyle Style)
    {
        using E = EPaddleVisualStyle;
        return Style==E::Soundcheck || Style==E::BlueHour || Style==E::Totality || Style==E::Breakwater || Style==E::Kiln;
    }
    // Accept display names with or without spaces, ignoring case. Alpine is a legacy alias.
    bool Parse(const FString& Text, EPaddleVisualStyle& OutStyle);
}

// Graphics quality (Planung/VisualStyles.md section 3). PaddleGraphics.h holds the preset table, the saved
// per-style choice and the mapping to engine scalability; Settings > Video gets its rows in change 16.
//
// A style reads these levels when it builds and in ApplyDetail. They cover the style's own art: shadows,
// reflections, grass, environment detail and effects. Never part of graphics quality, for any style or preset: the
// display mode, the output resolution, the render scale (sg.ResolutionQuality, which only
// APaddlePlayerController::ApplyRenderScale writes, from Settings > Video), the frame limits, VSync and the FPS
// counter. A preset must not write those, and a style must not touch them.
enum class EPaddleGraphicsPreset : uint8
{
    Performance,
    Balanced,
    Quality,
    // Shown when a Customize override differs from the base preset. Never saved as a base preset.
    Custom
};

// Every level is 0 Low, 1 Medium, 2 High. Grass reads 0 Flat (striped turf, no blades), 1 Sparse, 2 Dense.
struct FPaddleGraphicsDetail
{
    uint8 Shadows = 2;
    uint8 Reflections = 2;
    uint8 Grass = 2;
    // Crowd, flags, clouds, birds, haze and distant scenery layers.
    uint8 Environment = 2;
    uint8 Effects = 2;

    bool operator==(const FPaddleGraphicsDetail& Other) const
    {
        return Shadows == Other.Shadows && Reflections == Other.Reflections && Grass == Other.Grass
            && Environment == Other.Environment && Effects == Other.Effects;
    }
};

// Colours the shared court builders of APaddleCourtStyle use. A style fills one in its constructor.
// Team identity (mint for the player's end, copper for the bot's) is shared by every style.
struct FPaddleStylePalette
{
    FLinearColor Slate = FLinearColor::FromSRGBColor(FColor(26, 40, 53));
    FLinearColor Chalk = FLinearColor::FromSRGBColor(FColor(228, 230, 202));
    FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(99, 213, 192));
    FLinearColor Copper = FLinearColor::FromSRGBColor(FColor(235, 138, 72));
    // The side walls' trim and bank line.
    FLinearColor Rail = FLinearColor::FromSRGBColor(FColor(95, 188, 184));
    // The floor beyond the cables, and the pitch in alternating bands.
    FLinearColor Apron = FLinearColor::FromSRGBColor(FColor(33, 49, 64));
    FLinearColor Turf = FLinearColor::FromSRGBColor(FColor(11, 48, 57));
    FLinearColor TurfLight = FLinearColor::FromSRGBColor(FColor(14, 55, 62));
    // Banks, the glow of the bank lines (a multiplier on the trim colour) and the distance marks across them.
    FLinearColor Bank = FLinearColor::FromSRGBColor(FColor(19, 47, 62));
    float LineGlow = 2.2f;
    FLinearColor BankMarks = FLinearColor::FromSRGBColor(FColor(236, 240, 216));
    // The cable enclosure: strands, posts and the lid's rails.
    FLinearColor Strand = FLinearColor::FromSRGBColor(FColor(104, 128, 144));
    FLinearColor Post = FLinearColor::FromSRGBColor(FColor(52, 68, 84));
    FLinearColor LidRail = FLinearColor::FromSRGBColor(FColor(52, 68, 84));
};

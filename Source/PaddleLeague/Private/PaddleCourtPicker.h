#pragma once

#include "PaddleMap.h"
#include "PaddleStyle.h"

// Shared focus order for the Slate hit regions, keyboard and controller.
namespace PaddlePicker
{
    constexpr int32 Columns = 3;
    constexpr int32 Scenery = int32(EPaddleMap::Count);
    constexpr int32 Random = Scenery + int32(EPaddleVisualStyle::Count);
    constexpr int32 Back = Random + 1;
    constexpr int32 Apply = Back + 1;
    constexpr int32 Play = Apply + 1;
    constexpr int32 Park = Play + 1;
}

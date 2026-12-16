#pragma once

#include "PaddleMap.h"

namespace PaddleReshuffle
{
    enum class EShape : uint8 { Pillar, Block, Kicker, Table, Volcano };

    struct FPiece
    {
        EShape Shape;
        FVector2D Center;
        double Yaw;
        double Height;
        double Scale;
    };

    // Every mesh fits inside this footprint, including the flared bases.
    constexpr double Radius = 420.;
    TArray<FPiece> Generate(uint32 Seed, const FPaddleParkSettings& Settings = {});
}

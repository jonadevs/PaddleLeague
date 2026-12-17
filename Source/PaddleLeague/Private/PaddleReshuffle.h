#pragma once

#include "PaddleMap.h"

class UMaterialInterface;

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

    UMaterialInterface* GraniteMaterial();

    // Every mesh fits inside this footprint, including the flared bases.
    constexpr double Radius = 420.;
    TArray<FPiece> Generate(uint32 Seed, const FPaddleParkSettings& Settings = {});
}

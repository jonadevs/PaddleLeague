#pragma once

class UMaterialInterface;

namespace PaddleStadium
{
    enum class EFinish { Bank, Metal, Rubber, Timber, Cloth, Meadow, Paint, Lens, Count };
    UMaterialInterface* Material(EFinish Finish);

    // Share deterministic positions between the mesh builder and the
    // low-frequency occlusion map baked for the meadow.
    constexpr int32 TreeCount = 810;
    inline FVector2D TreeSite(int32 Index, double InnerRadius)
    {
        FRandomStream Seed(3779+Index*7159);
        const double Angle = Seed.FRandRange(-UE_PI,UE_PI);
        return {Angle,Seed.FRandRange(InnerRadius,13000.)};
    }

    // Visual size only. Pickup tests and recharge always use APaddleArena.
    constexpr double PadRadius(bool bLarge) { return bLarge ? 165. : 100.; }
}

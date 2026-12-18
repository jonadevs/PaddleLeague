#pragma once

#include "CoreMinimal.h"

// The moving parts and their static scenery must agree on the track,
// chute and gallery positions, even when the venue is rebuilt mid-match.
namespace PaddleVenue
{
    namespace MailChute
    {
        inline const FVector Entry(7350,-1870,1960);
        inline const FVector Exit(7350,1610,1240);
        inline const FVector Bin(7350,2080,0);
    }

    namespace Railway
    {
        inline const FVector Deck(8060,0,877);
        constexpr double PortalY = 4010.;
    }

    inline FVector VentBay(int32 Index, double Side)
    {
        return {(Index-1.5)*2412.,5770.*Side,2360.};
    }
}

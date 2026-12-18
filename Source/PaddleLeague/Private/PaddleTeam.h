#pragma once

#include "CoreMinimal.h"
#include "PaddleLobby.h"

namespace PaddleTeam
{
    // Team colours are independent of seat order. Includes bots and the paired side of 1v2.
    inline int32 Partner(const FPaddleLobby& Lobby, int32 Local)
    {
        if (!Lobby.bDoubles || !Lobby.Human(Local)) return INDEX_NONE;
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (I != Local && Lobby.Occupied(I) && Lobby.Players[I].bOrange == Lobby.Players[Local].bOrange) return I;
        return INDEX_NONE;
    }

    // Positions are in the team's frame, looking toward positive X.
    inline bool FirstGoes(FVector2D First, FVector2D Second)
    {
        return First.SizeSquared() == Second.SizeSquared() ? First.Y <= Second.Y : First.SizeSquared() < Second.SizeSquared();
    }

    // A compass relative to the rendered camera, including ball cam and rear view.
    inline FVector2f Bearing(const FVector& Offset, const FRotator& Camera)
    {
        const FVector View = Camera.UnrotateVector(Offset);
        const FVector2f Direction(float(View.Y),float(-View.X));
        if (Direction.IsNearlyZero()) return {0.f, View.Z > 0 ? -1.f : 1.f};
        return Direction.GetSafeNormal();
    }
}

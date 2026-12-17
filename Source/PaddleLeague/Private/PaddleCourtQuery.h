#pragma once

#include "CoreMinimal.h"
#include "PhysicsInterfaceDeclaresCore.h"
#include "PaddlePhysics.h"
#include "PaddleMap.h"

class APaddleArena;

// Line probes against the court's fixed collision, for use inside the fixed physics step.
// World line traces read the game thread's scene query data, which the step must not use, so
// this casts straight against the court bodies' own collision shapes instead. They never move,
// so the result is the same as a world trace against WorldStatic.
class FPaddleCourtQuery
{
public:
    struct FHit
    {
        FVector Point = FVector::ZeroVector;
        FVector Normal = FVector::ZeroVector;
        double Distance = 0.0;
    };

    void Gather(const APaddleArena& Court);
    EPaddleMap GetMap() const { return Map; }
    TConstArrayView<FSphere> GetBotObstacles() const { return BotObstacles; }
    bool IsEmpty() const { return Colliders.IsEmpty(); }

    // Closest hit along the segment. A ray that starts inside a collider doesn't count.
    bool Raycast(const FVector& Start, const FVector& End, FHit& OutHit) const;
    // The same against one moving body at its pose in the step (the ball or another car).
    static bool RaycastBody(const PaddlePhysics::FBody& Body, const FVector& Start, const FVector& End, FHit& OutHit);

private:
    TArray<FPhysicsActorHandle> Colliders;
    EPaddleMap Map = EPaddleMap::Standard;
    TArray<FSphere> BotObstacles;
};

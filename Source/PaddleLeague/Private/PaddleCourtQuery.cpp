#include "PaddleCourtQuery.h"

#include "Chaos/ImplicitObject.h"
#include "Components/PrimitiveComponent.h"
#include "PaddleArena.h"
#include "PaddlePhysics.h"

void FPaddleCourtQuery::Gather(const APaddleArena& Court)
{
    Map = Court.GetMap();
    BotObstacles.Reset();
    BotObstacles.Append(Court.GetBotObstacles());
    Colliders.Reset();
    TInlineComponentArray<UPrimitiveComponent*> Primitives(&Court);
    for (const UPrimitiveComponent* Primitive : Primitives)
    {
        if (!Primitive->IsCollisionEnabled() || Primitive->GetCollisionObjectType() != ECC_WorldStatic) continue;
        if (const FPhysicsActorHandle Actor = Primitive->GetBodyInstance() ? Primitive->GetBodyInstance()->GetPhysicsActor() : nullptr)
        {
            Colliders.Add(Actor);
        }
    }
}

namespace
{
    // Hit closer than OutHit.Distance, which it then shortens.
    bool CastAgainst(const PaddlePhysics::FBody& Body, const FVector& Start, const FVector& Direction, FPaddleCourtQuery::FHit& OutHit)
    {
        const Chaos::FImplicitObject* Shape = Body.GetGeometry();
        if (!Shape) return false;
        const FTransform Pose = PaddlePhysics::Pose(Body);
        const FVector LocalStart = Pose.InverseTransformPositionNoScale(Start);
        const FVector LocalDirection = Pose.InverseTransformVectorNoScale(Direction);
        Chaos::FReal Time = 0;
        Chaos::FVec3 Position;
        Chaos::FVec3 Normal;
        int32 Face = INDEX_NONE;
        if (!Shape->Raycast(LocalStart, LocalDirection, OutHit.Distance, 0, Time, Position, Normal, Face)) return false;
        // Chaos reports a ray that starts inside a shape as a hit at time zero, like bStartPenetrating.
        if (Time <= 0 || Time >= OutHit.Distance) return false;
        OutHit.Distance = Time;
        OutHit.Point = Pose.TransformPositionNoScale(Position);
        OutHit.Normal = Pose.TransformVectorNoScale(Normal).GetSafeNormal();
        return true;
    }
}

bool FPaddleCourtQuery::Raycast(const FVector& Start, const FVector& End, FHit& OutHit) const
{
    const FVector Segment = End - Start;
    const double Length = Segment.Size();
    if (Length <= UE_SMALL_NUMBER) return false;
    const FVector Direction = Segment / Length;
    bool bFound = false;
    OutHit.Distance = Length;
    for (const FPhysicsActorHandle Actor : Colliders)
    {
        if (const PaddlePhysics::FBody* Body = Actor->GetPhysicsThreadAPI()) bFound |= CastAgainst(*Body, Start, Direction, OutHit);
    }
    return bFound;
}

bool FPaddleCourtQuery::RaycastBody(const PaddlePhysics::FBody& Body, const FVector& Start, const FVector& End, FHit& OutHit)
{
    const FVector Segment = End - Start;
    const double Length = Segment.Size();
    if (Length <= UE_SMALL_NUMBER) return false;
    OutHit.Distance = Length;
    return CastAgainst(Body, Start, Segment / Length, OutHit);
}

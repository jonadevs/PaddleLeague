#include "PaddleCourtQuery.h"

#include "Chaos/ImplicitObject.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "PaddlePhysics.h"

void FPaddleCourtQuery::Gather(const AActor& Court)
{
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
        const PaddlePhysics::FBody* Body = Actor->GetPhysicsThreadAPI();
        const Chaos::FImplicitObject* Shape = Body ? Body->GetGeometry() : nullptr;
        if (!Shape) continue;
        const FTransform Pose = PaddlePhysics::Pose(*Body);
        const FVector LocalStart = Pose.InverseTransformPositionNoScale(Start);
        const FVector LocalDirection = Pose.InverseTransformVectorNoScale(Direction);
        Chaos::FReal Time = 0;
        Chaos::FVec3 Position;
        Chaos::FVec3 Normal;
        int32 Face = INDEX_NONE;
        if (!Shape->Raycast(LocalStart, LocalDirection, OutHit.Distance, 0, Time, Position, Normal, Face)) continue;
        // Chaos reports a ray that starts inside a shape as a hit at time zero, like bStartPenetrating.
        if (Time <= 0 || Time >= OutHit.Distance) continue;
        bFound = true;
        OutHit.Distance = Time;
        OutHit.Point = Pose.TransformPositionNoScale(Position);
        OutHit.Normal = Pose.TransformVectorNoScale(Normal).GetSafeNormal();
    }
    return bFound;
}

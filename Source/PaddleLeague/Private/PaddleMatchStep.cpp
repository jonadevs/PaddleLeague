#include "PaddleMatchStep.h"

#include "Chaos/ContactModification.h"
#include "PaddleBall.h"
#include "PaddleCar.h"

bool FPaddleBodies::Ready() const
{
    for (const auto* Car : Cars)
        if (Car && (!IsValid(Car) || !Car->GetStepBody())) return false;
    return Cars[0] && Cars[1] && IsValid(Ball) && Ball->GetStepBody();
}

void FPaddleBodies::DropUnready()
{
    for (auto*& Car : Cars)
        if (Car && (!IsValid(Car) || !Car->GetStepBody())) Car = nullptr;
    if (Ball && (!IsValid(Ball) || !Ball->GetStepBody())) Ball = nullptr;
}

void FPaddleBodies::Drive(double Delta, double Time, const FPaddleCourtQuery& Court, bool bCanDrive, bool bKickoff,
    uint8 Idle) const
{
    if (Ball) Ball->BeginStep(Time, Cars);
    // Pick one challenger per team before anyone drives. Read the same physics
    // instant for both bots, with stable seat order breaking ties. Kickoff roles come from the host.
    if (bCanDrive && !bKickoff && Cars[2] && Ball && Ball->GetStepBody() &&
        ((Cars[1] && Cars[1]->IsBotDriver()) || Cars[2]->IsBotDriver() || (Cars[3] && Cars[3]->IsBotDriver())))
    {
        const auto* Body = Ball->GetStepBody();
        const FVector Target = Body->X() + Body->V() * .25;
        APaddleCar* Lead[2] = {};
        double Best[2] = {};
        for (auto* Car : Cars)
        {
            if (!Car || Car->IsOut() || !Car->GetStepBody()) continue;
            const int32 Team = Car->IsOrange();
            const auto* Chassis = Car->GetStepBody();
            const FVector Offset = Target - Chassis->X();
            const double Closing = Offset.GetSafeNormal2D().Dot(Chassis->V());
            // Prefer a driver already moving in, especially one on the goal side.
            const double Overrun = (Team ? 1. : -1.) * Offset.X;
            // Prefer an active driver over a stationary teammate.
            const double Bias = Car->IsBotDriver() ? 0. : Chassis->V().SizeSquared2D() < 80.*80. ? 1800. : -120.;
            const double Cost = Offset.Size2D() - .35 * Closing + FMath::Clamp(Overrun, 0., 950.) + Bias;
            if (!Lead[Team] || Cost < Best[Team])
            {
                Lead[Team] = Car;
                Best[Team] = Cost;
            }
        }
        for (auto* Car : Cars)
            if (Car && Car->IsBotDriver()) Car->bCoverTeammate = Lead[Car->IsOrange()] != Car;
    }
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
    {
        if (Cars[I]) Cars[I]->StepPhysics(Delta, Court, Ball, Cars, bCanDrive && !(Idle & (1 << I)), bKickoff);
    }
    if (Ball) Ball->EndStep(Delta);
}

const APaddleCar* FPaddleBodies::Contacts(Chaos::FCollisionContactModifier& Modifier, bool bCanDrive, bool bAuthority) const
{
    const APaddleCar* Victim = nullptr;
    if (IsValid(Ball)) Ball->ModifyCarContacts(Modifier, Cars);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
    {
        APaddleCar* Car = Cars[I];
        Chaos::FGeometryParticleHandle* Handle = Car && !Car->IsOut() ? Car->GetStepHandle() : nullptr;
        const PaddlePhysics::FBody* Body = Handle ? Car->GetStepBody() : nullptr;
        if (!Body) continue;
        const FVector Center = PaddlePhysics::MassCenter(*Body);
        for (Chaos::FContactPairModifier& Pair : Modifier.GetContacts(Handle))
        {
            if (Pair.GetIsProbe() || Pair.GetNumContacts() <= 0) continue;
            const Chaos::FGeometryParticleHandle* Other = Pair.GetOtherParticle(Handle);
            int32 RivalSeat = INDEX_NONE;
            for (int32 J = 0; J < UE_ARRAY_COUNT(Cars); ++J)
                if (Cars[J] && Cars[J]->GetStepHandle() == Other) RivalSeat = J;
            const int32 Deepest = Pair.GetDeepestContactIndex();
            Chaos::FVec3 Location0, Location1;
            Pair.GetWorldContactLocations(Deepest, Location0, Location1);
            const FVector Point = (FVector(Location0) + FVector(Location1)) * 0.5;
            if (RivalSeat != INDEX_NONE)
            {
                // Resolve all six possible pairs once, in stable seat order.
                if (I >= RivalSeat) continue;
                APaddleCar* Rival = Cars[RivalSeat];
                Pair.ModifyRestitution(0.1);
                Pair.ModifyStaticFriction(0.09);
                Pair.ModifyDynamicFriction(0.09);
                if (!bCanDrive) continue;
                if (const APaddleCar* Hit = APaddleCar::ResolveCarContact(*Car, *Rival, Point, bAuthority))
                    Victim = Hit;
            }
            else if (Other && (!Other->CastToRigidParticle() || Other->ObjectState() == Chaos::EObjectStateType::Static))
            {
                // The court: the car's materials already combine to the reference's 0.3 friction and restitution.
                // The contact normal, turned to point from the court into the car, drives auto-flip and auto-roll.
                FVector Normal = Pair.GetWorldNormal(Deepest);
                if (Normal.Dot(Center - Point) < 0.0) Normal = -Normal;
                Car->NoteWorldContact(Normal);
            }
        }
    }
    return Victim;
}

void FPaddleBodies::Finish(double Delta) const
{
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->FinishStep(Delta);
    }
    if (Ball) Ball->FinishStep();
}

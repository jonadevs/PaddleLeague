#include "PaddleMatchStep.h"

#include "Chaos/ContactModification.h"
#include "PaddleBall.h"
#include "PaddleCar.h"

bool FPaddleBodies::Ready() const
{
    return IsValid(Cars[0]) && IsValid(Cars[1]) && IsValid(Ball)
        && Cars[0]->GetStepBody() && Cars[1]->GetStepBody() && Ball->GetStepBody();
}

void FPaddleBodies::Drive(double Delta, double Time, const FPaddleCourtQuery& Court, bool bCanDrive, bool bKickoff) const
{
    if (Ball) Ball->BeginStep(Time, Cars);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->StepPhysics(Delta, Court, Ball, Cars, bCanDrive, bKickoff);
    }
    if (Ball) Ball->EndStep(Delta);
}

const APaddleCar* FPaddleBodies::Contacts(Chaos::FCollisionContactModifier& Modifier, bool bCanDrive, bool bAuthority) const
{
    const APaddleCar* Victim = nullptr;
    if (IsValid(Ball)) Ball->ModifyCarContacts(Modifier, Cars);
    for (APaddleCar* Car : Cars)
    {
        Chaos::FGeometryParticleHandle* Handle = Car && !Car->IsOut() ? Car->GetStepHandle() : nullptr;
        const PaddlePhysics::FBody* Body = Handle ? Car->GetStepBody() : nullptr;
        if (!Body) continue;
        const FVector Center = PaddlePhysics::MassCenter(*Body);
        for (Chaos::FContactPairModifier& Pair : Modifier.GetContacts(Handle))
        {
            if (Pair.GetIsProbe() || Pair.GetNumContacts() <= 0) continue;
            const Chaos::FGeometryParticleHandle* Other = Pair.GetOtherParticle(Handle);
            APaddleCar* Rival = nullptr;
            for (APaddleCar* Candidate : Cars)
            {
                if (Candidate && Candidate != Car && Candidate->GetStepHandle() == Other) Rival = Candidate;
            }
            const int32 Deepest = Pair.GetDeepestContactIndex();
            Chaos::FVec3 Location0, Location1;
            Pair.GetWorldContactLocations(Deepest, Location0, Location1);
            const FVector Point = (FVector(Location0) + FVector(Location1)) * 0.5;
            if (Rival)
            {
                // Each car pair once: from the player's side.
                if (Car != Cars[0]) continue;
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

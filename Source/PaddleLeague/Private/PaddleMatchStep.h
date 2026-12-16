#pragma once

#include "CoreMinimal.h"

class APaddleCar;
class APaddleBall;
class FPaddleCourtQuery;
namespace Chaos { class FCollisionContactModifier; }

// Rules (goals, pickups and demolitions) stay on the host. Both peers use the same
// wheel probes, contact materials, impulses and speed limits in the same order.
struct FPaddleBodies
{
    APaddleCar* Cars[2];
    APaddleBall* Ball;

    bool Ready() const;
    void Drive(double Delta, double Time, const FPaddleCourtQuery& Court, bool bCanDrive, bool bKickoff) const;
    const APaddleCar* Contacts(Chaos::FCollisionContactModifier& Modifier, bool bCanDrive, bool bAuthority) const;
    void Finish(double Delta) const;
};

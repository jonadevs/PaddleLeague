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
    APaddleCar* Cars[4];
    APaddleBall* Ball;

    bool Ready() const;
    // For the lobby warm-up, which runs with any number of cars.
    void DropUnready();
    // Idle has a bit for each car that stands still while the others drive.
    void Drive(double Delta, double Time, const FPaddleCourtQuery& Court, bool bCanDrive, bool bKickoff,
        uint8 Idle = 0) const;
    const APaddleCar* Contacts(Chaos::FCollisionContactModifier& Modifier, bool bCanDrive, bool bAuthority) const;
    void Finish(double Delta) const;
};

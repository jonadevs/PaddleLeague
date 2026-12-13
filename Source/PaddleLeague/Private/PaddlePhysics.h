#pragma once

#include "CoreMinimal.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Chaos/ChaosEngineInterface.h"

namespace PaddlePhysics
{
    // Scale the speed ratios to this court. Unreal uses centimetres per second.
    constexpr double MaxSpeed = 3600.0;
    constexpr double SpeedScale = MaxSpeed / 2300.0;
    constexpr double MotorLimit = 1410.0 * SpeedScale;
    constexpr double Supersonic = 2200.0 * SpeedScale;
    constexpr double BallLimit = 6000.0 * SpeedScale;

    // Enforce the limit on the combined velocity inside Chaos, including hits and dodges.
    inline void SetSpeedLimit(FBodyInstance& Body, double Limit)
    {
        FPhysicsCommand::ExecuteWrite(Body.GetPhysicsActor(), [Limit](const FPhysicsActorHandle& Actor)
        {
            FPhysicsInterface::SetMaxLinearVelocity_AssumesLocked(Actor, static_cast<float>(Limit));
        });
    }
}

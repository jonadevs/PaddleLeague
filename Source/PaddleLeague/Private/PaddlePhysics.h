#pragma once

#include "CoreMinimal.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Chaos/ChaosEngineInterface.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

namespace PaddlePhysics
{
    constexpr float CarMassKg = 640.0f;
    constexpr float BallMassKg = CarMassKg / 6.0f;

    // Scale the speed ratios to this court. Unreal uses centimetres per second.
    constexpr double MaxSpeed = 3600.0;
    constexpr double SpeedScale = MaxSpeed / 2300.0;
    constexpr double MotorLimit = 1410.0 * SpeedScale;
    constexpr double Supersonic = 2200.0 * SpeedScale;
    constexpr double BallLimit = 6000.0 * SpeedScale;

    // The physics runs in fixed steps of this size whatever the frame rate (see AsyncFixedTimeStepSize).
    constexpr double StepSeconds = 1.0 / 120.0;
    constexpr int32 StepsPerSecond = 120;

    // Rule timers count whole steps, so a match plays out the same however the frames fall.
    constexpr int32 StepsFor(double Seconds) { return static_cast<int32>(Seconds * StepsPerSecond + 0.5); }

    // Enforce the limit on the combined velocity inside Chaos, including hits and dodges.
    inline void SetSpeedLimit(FBodyInstance& Body, double Limit)
    {
        FPhysicsCommand::ExecuteWrite(Body.GetPhysicsActor(), [Limit](const FPhysicsActorHandle& Actor)
        {
            FPhysicsInterface::SetMaxLinearVelocity_AssumesLocked(Actor, static_cast<float>(Limit));
        });
    }

    // Inside the fixed step, bodies are read and pushed through their physics-thread handle.
    // The game-thread component functions only see the interpolated, slightly older state.
    using FBody = Chaos::FRigidBodyHandle_Internal;

    inline FBody* StepBody(const FBodyInstance& Body)
    {
        const FPhysicsActorHandle Actor = Body.GetPhysicsActor();
        return Actor ? Actor->GetPhysicsThreadAPI() : nullptr;
    }

    // The physics-thread particle, to recognise a body in a contact pair.
    inline Chaos::FGeometryParticleHandle* StepHandle(const FBodyInstance& Body)
    {
        const FPhysicsActorHandle Actor = Body.GetPhysicsActor();
        return Actor ? Actor->GetHandle_LowLevel() : nullptr;
    }

    inline FTransform Pose(const FBody& Body) { return FTransform(FQuat(Body.R()), FVector(Body.X())); }

    // Equivalent of AddForce with bAccelChange: the same push whatever the mass.
    inline void AddAcceleration(FBody& Body, const FVector& Acceleration)
    {
        Body.AddForce(Acceleration * Body.M());
    }

    // Equivalent of AddImpulse with bVelChange, applied before this step solves.
    inline void AddVelocity(FBody& Body, const FVector& Change)
    {
        Body.SetV(Body.V() + Change);
    }

    inline void AddAngularVelocity(FBody& Body, const FVector& Change)
    {
        Body.SetW(Body.W() + Change);
    }

    // Equivalent of AddTorqueInRadians with bAccelChange: scale by the world-space inertia.
    inline void AddAngularAcceleration(FBody& Body, const FVector& Acceleration)
    {
        const FQuat Principal = FQuat(Body.R()) * FQuat(Body.RotationOfMass());
        const FVector Inertia(Body.I());
        const FVector Local = Principal.UnrotateVector(Acceleration);
        Body.AddTorque(Principal.RotateVector(Local * Inertia));
    }

    // Move a body from inside the step, at rest: on this very step, unlike a game-thread reset. Chaos treats it
    // as a teleport and drops the body's old contacts. The shown pose catches up a step or two later.
    void Teleport(FBody& Body, const FTransform& Pose);

    // A reset or launch requested on the game thread. The teleport travels to physics with the
    // frame's other changes, which can be a few steps later when frames run ahead. Velocities are
    // set from inside the step once the body has arrived, so they are never lost or applied early.
    struct FPendingMove
    {
        FVector Target = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FVector Spin = FVector::ZeroVector;
        double ResetTime = -1.0;
        int32 WaitSteps = 0;
        bool bTeleport = false;
        bool bVelocity = false;

        void Teleport(const FVector& InTarget, double Now)
        {
            Target = InTarget;
            ResetTime = Now;
            WaitSteps = 0;
            bTeleport = true;
            Launch(FVector::ZeroVector, FVector::ZeroVector);
        }

        void Launch(const FVector& InVelocity, const FVector& InSpin = FVector::ZeroVector)
        {
            Velocity = InVelocity;
            Spin = InSpin;
            bVelocity = true;
        }

        // Call once at the start of each step. Returns true when it changed the body.
        bool Apply(FBody& Body)
        {
            if (bTeleport)
            {
                if (FVector::DistSquared(FVector(Body.X()), Target) > 4.0 && ++WaitSteps <= 8) return false;
                bTeleport = false;
            }
            if (!bVelocity) return false;
            Body.SetV(Velocity);
            Body.SetW(Spin);
            bVelocity = false;
            return true;
        }

        bool IsReady() const { return !bTeleport; }
        // The shown position trails physics by a couple of steps, so allow a little more.
        bool IsSettling(double Now) const { return bTeleport || bVelocity || Now - ResetTime < 0.05; }
    };
}

#pragma once

#include "CoreMinimal.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Chaos/ChaosEngineInterface.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

// Native units: one Unreal centimetre per reference unit (uu), one second per second. The reference is the pinned
// RocketSim revision c2baacb (Planung/PhysicsComparison.md); its Bullet world uses 1/50 of a uu as length unit, and
// every constant below is already converted. With the reference masses (180 and 30 in its units, here kg) a
// Bullet force or impulse written in uu has the same number as in Bullet's own units, so its stiffness, damping and
// friction constants carry over unchanged.
namespace PaddlePhysics
{
    constexpr float CarMassKg = 180.0f;
    constexpr float BallMassKg = CarMassKg / 6.0f;
    // World gravity, also set as DefaultGravityZ in Config/DefaultEngine.ini (the step reads it from there).
    constexpr double GravityZ = -650.0;

    // Speeds in cm/s (= uu/s).
    constexpr double MaxSpeed = 2300.0;
    constexpr double MotorLimit = 1410.0;
    constexpr double Supersonic = 2200.0;
    constexpr double SupersonicMaintain = 2100.0;
    constexpr double SupersonicMaintainSeconds = 1.0;
    constexpr double BallLimit = 6000.0;
    // Angular speed caps in rad/s, applied after each solve like the reference.
    constexpr double CarMaxSpin = 5.5;
    constexpr double BallMaxSpin = 6.0;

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

    // The reference's bodies never sleep: a car resting on its roof still needs its court contact to flip back.
    inline void NeverSleep(FBodyInstance& Body)
    {
        FPhysicsCommand::ExecuteWrite(Body.GetPhysicsActor(), [](const FPhysicsActorHandle& Actor)
        {
            Actor->GetGameThreadAPI().SetSleepType(Chaos::ESleepType::NeverSleep);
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

    // The centre of mass in world space.
    inline FVector MassCenter(const FBody& Body)
    {
        return FVector(Body.X()) + FQuat(Body.R()).RotateVector(FVector(Body.CenterOfMass()));
    }

    // World inverse inertia applied to a vector.
    inline FVector InvInertiaTimes(const FBody& Body, const FVector& Vector)
    {
        const FQuat Principal = FQuat(Body.R()) * FQuat(Body.RotationOfMass());
        const FVector InvI(Body.InvI());
        return Principal.RotateVector(Principal.UnrotateVector(Vector) * InvI);
    }

    // Velocity of the body at an offset from its centre of mass.
    inline FVector PointVelocity(const FBody& Body, const FVector& Offset)
    {
        return FVector(Body.V()) + FVector::CrossProduct(FVector(Body.W()), Offset);
    }

    // An impulse (kg cm/s) at an offset from the centre of mass, applied to the velocities at once like Bullet's applyImpulse.
    inline void AddImpulseAt(FBody& Body, const FVector& Impulse, const FVector& Offset)
    {
        Body.SetV(FVector(Body.V()) + Impulse * Body.InvM());
        Body.SetW(FVector(Body.W()) + InvInertiaTimes(Body, FVector::CrossProduct(Offset, Impulse)));
    }

    // 1 / effective mass of the body along a direction at an offset from its centre of mass (Bullet's jacobian diagonal).
    inline double InverseMassAlong(const FBody& Body, const FVector& Offset, const FVector& Direction)
    {
        const FVector Arm = FVector::CrossProduct(Offset, Direction);
        return Body.InvM() + Arm.Dot(InvInertiaTimes(Body, Arm));
    }

    // Piecewise-linear curve held flat beyond its ends, as the reference evaluates its tables.
    struct FCurvePoint
    {
        double In;
        double Out;
    };
    template <int32 N>
    double Curve(const FCurvePoint (&Points)[N], double Input)
    {
        if (Input <= Points[0].In) return Points[0].Out;
        for (int32 Index = 1; Index < N; ++Index)
        {
            if (Points[Index].In > Input)
            {
                const FCurvePoint& A = Points[Index - 1];
                const FCurvePoint& B = Points[Index];
                return A.Out + (B.Out - A.Out) * (Input - A.In) / (B.In - A.In);
            }
        }
        return Points[N - 1].Out;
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

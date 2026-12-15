#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"

// Reference values for the physics tests (P01), kept apart from the implementation on purpose.
//
// Source: RocketSim at c2baacb8f4b441dd8505e63c2aeb5a1679b60b02 (MIT), read on GitHub. RocketSim was not built or
// run for these values. Every number below is either a constant copied from its source or an analytic estimate
// derived by hand from its update rules, as marked. None of them is a measurement of RocketSim or of the retail game.
//
// Units: 1 cm = 1 reference unit (uu), seconds, kg. Our axes: X is the reference's Y (towards the orange goal),
// Y is minus the reference's X, Z is up. Yaw in our frame is the reference's yaw minus 90 degrees.
namespace PaddleReference
{
    // Constants (RLConst.h, CarConfig.cpp).
    constexpr double Tick = 1.0 / 120.0;
    constexpr double Gravity = -650.0;
    constexpr double CarMaxSpeed = 2300.0;
    constexpr double CarMaxSpin = 5.5;
    constexpr double BallMaxSpeed = 6000.0;
    constexpr double BallMaxSpin = 6.0;
    constexpr double BallRadius = 91.25;
    constexpr double BallDrag = 0.03;
    constexpr double BallRestitution = 0.6;
    constexpr double CarRestHeight = 17.0;        // CAR_SPAWN_REST_Z, centre of mass
    constexpr double CarRespawnHeight = 36.0;     // CAR_RESPAWN_Z
    constexpr double ThrottleAcceleration = 1600.0;   // THROTTLE_TORQUE_AMOUNT / mass * 4 wheels, in uu/s^2
    constexpr double BrakeDeceleration = 3500.0;      // BRAKE_TORQUE_AMOUNT * friction scale * 4 wheels / mass
    constexpr double CoastingBrake = 0.15;
    constexpr double BoostGround = 2975.0 / 3.0;
    constexpr double BoostAir = 3175.0 / 3.0;
    constexpr double BoostPerSecond = 100.0 / 3.0;
    constexpr double BoostSpawn = 100.0 / 3.0;
    constexpr double JumpImpulse = 875.0 / 3.0;
    constexpr double JumpAcceleration = 4375.0 / 3.0;
    constexpr double JumpEarlyScale = 0.62;
    constexpr double JumpMaxTime = 0.2;
    constexpr double DoubleJumpWindow = 1.25;
    constexpr double FlipImpulse = 500.0;
    constexpr double FlipBackwardScale = 16.0 / 15.0;
    constexpr double FlipSideMaxSpeedScale = 1.9;
    constexpr double FlipBackwardMaxSpeedScale = 2.5;
    constexpr double FlipZDamp = 0.35;
    constexpr double TorqueScale = 2.0 * UE_DOUBLE_PI / 65536.0 * 1000.0;   // CAR_TORQUE_SCALE
    constexpr double AirTorquePitch = 130.0, AirTorqueYaw = 95.0, AirTorqueRoll = 400.0;
    constexpr double AirDampPitch = 30.0, AirDampYaw = 20.0, AirDampRoll = 50.0;
    constexpr double SupersonicStart = 2200.0;
    constexpr double SupersonicMaintain = 2100.0;
    constexpr double SupersonicMaintainTime = 1.0;
    constexpr double RespawnDelay = 3.0;
    constexpr double GoalScoreLine = 5124.25;
    constexpr double SmallPadRadius = 144.0, BigPadRadius = 208.0, PadCylinderHeight = 95.0;
    constexpr double SmallPadZ = 70.0, BigPadZ = 73.0;
    constexpr double SmallPadBoost = 12.0;

    // Field (RLGym/RLBot dimensions, RocketSim Arena.cpp), in our axes.
    constexpr double HalfLength = 5120.0, HalfWidth = 4096.0, Ceiling = 2048.0;
    constexpr double GoalHalfWidth = 892.755, GoalHeight = 642.775, GoalBack = 6000.0;
    // The corner plane joins (3968, 4096) and (5120, 2944) in absolute X, Y: X + Y = 8064.
    constexpr double CornerSum = 8064.0;

    // Box inertia of the 180 kg Octane hitbox about the centre of mass, m/12 (b^2 + c^2), kg cm^2 (analytic).
    constexpr double InertiaRoll = 180.0 / 12.0 * (86.6994 * 86.6994 + 38.6591 * 38.6591);
    constexpr double InertiaPitch = 180.0 / 12.0 * (120.507 * 120.507 + 38.6591 * 38.6591);
    constexpr double InertiaYaw = 180.0 / 12.0 * (120.507 * 120.507 + 86.6994 * 86.6994);

    // DRIVE_SPEED_TORQUE_FACTOR_CURVE.
    inline double DriveCurve(double Speed)
    {
        Speed = FMath::Abs(Speed);
        if (Speed <= 1400.0) return 1.0 - 0.9 * Speed / 1400.0;
        if (Speed <= 1410.0) return 0.1 * (1410.0 - Speed) / 10.0;
        return 0.0;
    }

    // STEER_ANGLE_FROM_SPEED_CURVE and POWERSLIDE_STEER_ANGLE_FROM_SPEED_CURVE, radians.
    inline double PiecewiseCurve(std::initializer_list<TPair<double, double>> Points, double X)
    {
        const TPair<double, double>* Previous = nullptr;
        for (const TPair<double, double>& Point : Points)
        {
            if (X <= Point.Key) return Previous ? FMath::Lerp(Previous->Value, Point.Value, (X - Previous->Key) / (Point.Key - Previous->Key)) : Point.Value;
            Previous = &Point;
        }
        return Previous->Value;
    }
    inline double SteerAngle(double Speed)
    {
        return PiecewiseCurve({{0, 0.53356}, {500, 0.31930}, {1000, 0.18203}, {1500, 0.10570}, {1750, 0.08507}, {3000, 0.03454}}, FMath::Abs(Speed));
    }
    inline double SlideSteerAngle(double Speed) { return PiecewiseCurve({{0, 0.39235}, {2500, 0.12610}}, FMath::Abs(Speed)); }
    // Octane wheel connection points along the car (front 51.25, rear -33.75 from the centre of mass).
    constexpr double Wheelbase = 51.25 + 33.75;

    // Bump curves (BUMP_VEL_AMOUNT_*), by speed towards the other car.
    inline double Lerp3(double Speed, double A, double B, double C)
    {
        if (Speed <= 0.0) return A;
        if (Speed <= 1400.0) return A + (B - A) * Speed / 1400.0;
        if (Speed <= 2200.0) return B + (C - B) * (Speed - 1400.0) / 800.0;
        return C;
    }
    inline double BumpGround(double Speed) { return Lerp3(Speed, 5.0 / 6.0, 1100.0, 1530.0); }
    inline double BumpUp(double Speed) { return Lerp3(Speed, 2.0 / 6.0, 278.0, 417.0); }

    // Analytic estimate: forward speed of a car on flat ground, full throttle from rest, after each tick. Bullet
    // applies the wheel impulses with the engine force set in the previous tick, from that tick's starting speed,
    // and a freshly placed car has no wheel settings yet, so the first tick has no drive.
    inline TArray<double> ThrottleRun(int32 Ticks, double BoostAcceleration = 0.0)
    {
        TArray<double> Speeds;
        double Speed = 0.0;
        double Setting = 0.0;
        for (int32 Index = 0; Index < Ticks; ++Index)
        {
            const double Applied = Setting;
            Setting = ThrottleAcceleration * DriveCurve(Speed);
            Speed += (Applied + BoostAcceleration) * Tick;
            Speeds.Add(FMath::Min(Speed, CarMaxSpeed));
        }
        return Speeds;
    }

    // Analytic estimate: a ball in free flight. Bullet adds gravity, then multiplies by (1 - drag)^dt.
    struct FFreeBall
    {
        FVector Position;
        FVector Velocity;
    };
    inline FFreeBall FreeBall(FVector Position, FVector Velocity, int32 Ticks)
    {
        const double Keep = FMath::Pow(1.0 - BallDrag, Tick);
        for (int32 Index = 0; Index < Ticks; ++Index)
        {
            Velocity = (Velocity + FVector(0, 0, Gravity * Tick)) * Keep;
            Position += Velocity * Tick;
        }
        return {Position, Velocity};
    }

    // Analytic estimate: resting height of the car's centre of mass on flat ground and its pitch (nose down
    // negative), from the four spring loads under gravity and the 0.5 g sticky force at rest.
    constexpr double RestPitchDegrees = -0.54;
    constexpr double RestHeightEstimate = 17.03;

    // Kickoff and respawn spots of the blue side in the reference's own axes (RLConst.h): X, Y, yaw in radians.
    struct FSpot
    {
        double X, Y, Yaw;
    };
    constexpr FSpot Kickoffs[] = {{-2048, -2560, UE_DOUBLE_PI / 4}, {2048, -2560, 3 * UE_DOUBLE_PI / 4},
        {-256, -3840, UE_DOUBLE_PI / 2}, {256, -3840, UE_DOUBLE_PI / 2}, {0, -4608, UE_DOUBLE_PI / 2}};
    constexpr FSpot Respawns[] = {{-2304, -4608, UE_DOUBLE_PI / 2}, {-2688, -4608, UE_DOUBLE_PI / 2},
        {2304, -4608, UE_DOUBLE_PI / 2}, {2688, -4608, UE_DOUBLE_PI / 2}};
    // Into our axes; orange mirrors through the centre and turns round.
    inline FVector2D ToOurs(const FSpot& Spot, bool bOrange) { return FVector2D(Spot.Y, -Spot.X) * (bOrange ? -1.0 : 1.0); }
    inline double OurYawDegrees(const FSpot& Spot, bool bOrange)
    {
        return FMath::UnwindDegrees(FMath::RadiansToDegrees(Spot.Yaw) - 90.0 + (bOrange ? 180.0 : 0.0));
    }
}

#endif

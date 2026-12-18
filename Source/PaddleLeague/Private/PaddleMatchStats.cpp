#include "PaddleMatchStats.h"

#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCourtGeometry.h"
#include "PaddlePhysics.h"

uint8 FPaddleMatchStats::MvpMask(uint8 WinningSeats) const
{
    uint8 Winners = 0;
    int32 Best = 0;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Players); ++I)
    {
        if (!(WinningSeats & (1 << I))) continue;
        const int32 Points = Players[I].Points();
        if (Points > Best)
        {
            Winners = 0;
            Best = Points;
        }
        if (Points && Points == Best) Winners |= 1 << I;
    }
    return Winners;
}

void FPaddleMatchTracker::Kickoff()
{
    Last = Pass = {};
    Stats.Scorer = Stats.Assist = Stats.OwnGoal = INDEX_NONE;
    Stats.GoalKmh = 0;
}

// A shot estimates a direct path to an opening, including floor bounces.
// Reject banks and ceiling rebounds here. A goal always counts as a shot.
bool FPaddleMatchTracker::OnTarget(bool Orange, EPaddleMap Map, FVector Position, FVector Velocity)
{
    using Court = APaddleArena;
    constexpr double Radius = APaddleBall::Radius;
    constexpr double Dt = PaddlePhysics::StepSeconds;
    constexpr double Plane = Court::GoalLine + Radius;
    const double Sign = Orange ? -1. : 1.;
    if (Sign * Velocity.X <= 0. || Sign * Position.X + 3. * Sign * Velocity.X < Plane) return false;
    for (int32 Step = 0; Step < 3 * PaddlePhysics::StepsPerSecond; ++Step)
    {
        Velocity.Z += PaddlePhysics::GravityZ * Dt;
        Velocity *= 1. - APaddleBall::LinearDamping * Dt;
        Position += Velocity * Dt;
        if (Position.Z < Radius)
        {
            Position.Z = Radius;
            Velocity.Z = -Velocity.Z * APaddleBall::Restitution;
        }
        if (Position.Z > Court::RoofHeight - Radius || FMath::Abs(Position.Y) > Court::HalfWidth - Radius)
            return false;
        if (Sign * Position.X < Court::GoalLine - Radius) continue;

        // Test the whole ball against posts, crossbar and rounded shoulders.
        const auto Mouth = Court::GoalAt(Map, Position.Y);
        constexpr double Corner = PaddleCourtGeometry::GoalShoulderRadius;
        const double Y = FMath::Abs(Position.Y - Mouth.CenterY);
        const double Z = Position.Z - Mouth.Base;
        if (Y > Mouth.HalfWidth - Radius || Z > Court::GoalHeight - Radius || Z < Radius) return false;
        const double Edge = Mouth.Base > 0. ? FMath::Min(Z, Court::GoalHeight - Z) : Court::GoalHeight - Z;
        const double Dy = FMath::Max(0., Y - (Mouth.HalfWidth - Corner));
        const double Dz = FMath::Max(0., Corner - Edge);
        if (Dy * Dy + Dz * Dz > FMath::Square(Corner - Radius)) return false;
        if (Sign * Position.X >= Plane) return true;
    }
    return false;
}

void FPaddleMatchTracker::Touch(int32 Seat, bool Orange, double Time, EPaddleMap Map,
    const FVector& Position, const FVector& Before, const FVector& After)
{
    if (Seat < 0 || Seat >= UE_ARRAY_COUNT(Stats.Players)) return;
    auto& Driver = Stats.Players[Seat];
    const bool Opponent = Last.Seat != INDEX_NONE && Last.Orange != Orange;
    if (Opponent && OnTarget(!Orange, Map, Position, Before))
    {
        // A bank can first come on target after the attacker's touch.
        if (!Last.Shot) ++Stats.Players[Last.Seat].Shots;
        Last.Shot = true;
        // A deflection that stays on target keeps the original scoring credit.
        if (OnTarget(!Orange, Map, Position, After)) return;
        ++Driver.Saves;
    }
    if (Last.Seat != Seat) Pass = Opponent ? FTouch{} : Last;
    // Sustained contact with the same driver is one attempt, even if several
    // physics steps apply a push. A new teammate or rebound can start another.
    const bool Continuing = Last.Seat == Seat && Time - Last.Time <= .65;
    const bool Shot = OnTarget(Orange, Map, Position, After);
    if (Shot && !(Continuing && Last.Shot)) ++Driver.Shots;
    Last = {Seat, Orange, Time, Shot || (Continuing && Last.Shot)};
}

void FPaddleMatchTracker::Goal(bool BlueScored, double Time, double Speed)
{
    Stats.GoalKmh = FMath::RoundToInt(Speed * .036); // cm/s to km/h
    if (Last.Seat == INDEX_NONE) return;
    if (Last.Orange == BlueScored)
    {
        Stats.OwnGoal = Last.Seat;
        return;
    }
    Stats.Scorer = Last.Seat;
    auto& Driver = Stats.Players[Last.Seat];
    ++Driver.Goals;
    Driver.FastestKmh = FMath::Max(Driver.FastestKmh, Stats.GoalKmh);
    if (!Last.Shot) ++Driver.Shots;
    if (Pass.Seat != INDEX_NONE && Pass.Seat != Last.Seat && Pass.Orange == Last.Orange && Time - Pass.Time <= 5.)
    {
        Stats.Assist = Pass.Seat;
        ++Stats.Players[Pass.Seat].Assists;
    }
}

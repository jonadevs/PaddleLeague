#include "PaddleBot.h"

#include "PaddleArena.h"
#include "PaddleBall.h"

void FPaddleBot::Drive(const FPaddleBotView& View, bool bKickoff, double Delta)
{
    const FVector Position = View.Position;
    const FVector Center = View.BallCenter;
    const FVector Motion = View.BallVelocity;
    const double Distance = FVector::Dist2D(Center, Position);
    const double Speed = View.Velocity.Size2D();
    const FVector Forward = View.Forward.GetSafeNormal2D();
    PursuitTime += Delta;
    if (View.LastCarHit != LastContact)
    {
        LastContact = View.LastCarHit;
        PursuitTime = 0;
    }
    ReconsiderIn -= Delta;
    if (ReconsiderIn <= 0)
    {
        ReconsiderIn = Distance < 1200 ? 0.05 : 0.10;
        const double Lead = FMath::Clamp(Distance / 3000.0, 0.0, 0.95);
        FVector Intercept = Center + Motion * Lead;
        Intercept.X = FMath::Clamp(Intercept.X, -APaddleArena::HalfLength + APaddleBall::Radius, APaddleArena::HalfLength - APaddleBall::Radius);
        Intercept.Y = FMath::Clamp(Intercept.Y, -APaddleArena::HalfWidth + APaddleArena::BankRadius, APaddleArena::HalfWidth - APaddleArena::BankRadius);
        const bool bBehindPlay = Position.X < Intercept.X - 100;
        bDefending = bBehindPlay || (Motion.X > 600 && Intercept.X > APaddleArena::HalfLength * 0.17);
        if (bKickoff || PursuitTime > 2.0 + APaddleArena::HalfLength / PaddlePhysics::MotorLimit || Distance < 540)
        {
            Target = Center + Motion * FMath::Min(0.17, Lead);
        }
        else if (bBehindPlay && Intercept.X < APaddleArena::HalfLength - 1200)
        {
            // Return on an outside lane instead of pushing the ball into our own net.
            const double Side = Position.Y >= Center.Y ? 1.0 : -1.0;
            Target = FVector(FMath::Min(APaddleArena::HalfLength - 600, Intercept.X + 1150),
                FMath::Clamp(Intercept.Y + Side * 650, -APaddleArena::HalfWidth + 900, APaddleArena::HalfWidth - 900), 0);
        }
        else
        {
            const FVector Shot = (FVector(-APaddleArena::HalfLength, 0, 0) - Intercept).GetSafeNormal2D();
            // Set up farther behind the ball for long shots. Drive through it
            // once aligned, without steering back toward the approach point.
            const double Approach = FMath::SmoothStep(450., 1800., Distance);
            const double RunUp = FMath::Min(1050.0, (APaddleArena::HalfLength + Intercept.X) * 0.18 + 520.0);
            Target = Intercept - Shot * (RunUp * Approach);
            if (bDefending)
            {
                // Meet an incoming shot on its path to the copper goal.
                Target.X = FMath::Min(APaddleArena::HalfLength - 280, Intercept.X + 210.0 * Approach);
            }
            if (FMath::Abs(Center.Y) > APaddleArena::HalfWidth - 540)
            {
                Target.Y = Center.Y;
            }
        }
    }

    // Measure progress on the pitch. Wheel slip and hops against a goalpost
    // can report plenty of speed without actually moving away from it.
    StuckTime += Delta;
    if (FVector::DistSquared2D(Position, LastPosition) > FMath::Square(340.0))
    {
        LastPosition = Position;
        StuckTime = 0;
    }
    // Pushing a parked car sideways still makes progress, at a crawl: its tires hold the bot to about 230 cm/s.
    // Full throttle reaches 500 cm/s in a fraction of a second, so a long crawl at full throttle means blocked.
    BlockedTime = View.bDriving && Throttle >= 0.99 && Speed < 500 ? BlockedTime + Delta : 0;
    if ((StuckTime > 1.65 || BlockedTime > 1.5) && EscapeTime <= 0)
    {
        EscapeTime = 1.25;
        StuckTime = BlockedTime = 0;
    }
    const FVector Aim = (Target - Position).GetSafeNormal2D();
    double Angle = FMath::Atan2(Forward.Cross(Aim).Z, Forward.Dot(Aim));
    // With the target nearly straight behind, the sign of the angle flickers and the
    // two turns cancel out. Keep turning the way we started until it is clearly to one side.
    if (FMath::Abs(Angle) > 2.6) Angle = TurnSide * FMath::Abs(Angle);
    else if (FMath::Abs(Angle) > 0.2) TurnSide = FMath::Sign(Angle);
    const double Turn = FMath::Abs(Angle);
    Steering = FMath::Clamp(Angle * 1.85, -1.0, 1.0);
    bSlide = Turn > 1.15 && Speed > 850;
    const double ForwardSpeed = Forward.Dot(View.Velocity);
    const double CornerSpeed = Turn > 1.0 ? 530 : (Turn > 0.48 ? 990 : 2200);
    Throttle = ForwardSpeed > CornerSpeed + 100 ? -0.75 : CornerSpeed / 2200;
    const bool bLongRun = Distance > APaddleArena::HalfLength * 0.5;
    bBoost = Turn < 0.15 && Distance > 1400 && Speed < (bDefending || bLongRun ? 3500 : 2490)
        && View.Up.Z > 0.94;
    // At full lock the turning circle is wider than the ball. Back up for a
    // fresh approach when the ball is alongside the doors for too long.
    if (ReverseTime <= 0 && Distance < 630 && (Turn > 1.38 || (Turn > 0.6 && PursuitTime > 2.2)))
    {
        ReverseTime = 0.85;
    }
    bJump = false;
    Pitch = Roll = 0;
    if (ReverseTime > 0)
    {
        ReverseTime -= Delta;
        Throttle = -1;
        Steering = -Steering * 0.55;
        bSlide = bBoost = false;
    }
    if (View.Up.Z < 0.75)
    {
        // Jump away from a bank and level the wheels before steering again.
        bJump = View.bDriving;
        if (StuckTime < 0.35) Throttle = Steering = 0;
        bSlide = bBoost = false;
        Pitch = -View.Forward.Z;
        Roll = View.Right.Z;
        if (View.Up.Z < -0.75) Roll = 1;
    }
    if (EscapeTime > 0)
    {
        EscapeTime -= Delta;
        bJump = EscapeTime > 0.94 && EscapeTime < 1.10;
        bBoost = bSlide = false;
        Throttle = -1;
        Steering = EscapeTime > 0.6 ? 0 : -Steering;
    }
}

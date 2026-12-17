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
        ReconsiderIn = Distance < 800 ? 0.05 : 0.10;
        const double Lead = FMath::Clamp(Distance / 2000.0, 0.0, 0.95);
        FVector Intercept = Center + Motion * Lead;
        Intercept.X = FMath::Clamp(Intercept.X, -APaddleArena::HalfLength + APaddleBall::Radius, APaddleArena::HalfLength - APaddleBall::Radius);
        Intercept.Y = FMath::Clamp(Intercept.Y, -APaddleArena::HalfWidth + APaddleArena::BankRadius, APaddleArena::HalfWidth - APaddleArena::BankRadius);
        const bool bBehindPlay = Position.X < Intercept.X - 67;
        bDefending = bBehindPlay || (Motion.X > 400 && Intercept.X > APaddleArena::HalfLength * 0.17);
        if (bKickoff || PursuitTime > 2.0 + APaddleArena::HalfLength / PaddlePhysics::MotorLimit || Distance < 360)
        {
            Target = Center + Motion * FMath::Min(0.17, Lead);
        }
        else if (bBehindPlay && Intercept.X < APaddleArena::HalfLength - 800)
        {
            // Return on an outside lane instead of pushing the ball into our own net.
            const double Side = Position.Y >= Center.Y ? 1.0 : -1.0;
            Target = FVector(FMath::Min(APaddleArena::HalfLength - 400, Intercept.X + 767),
                FMath::Clamp(Intercept.Y + Side * 433, -APaddleArena::HalfWidth + 600, APaddleArena::HalfWidth - 600), 0);
        }
        else
        {
            // Close to the centre line, favour the shot already aligned with the car.
            const double Lane = FMath::Abs(Intercept.Y) < 120. ? Intercept.Y - Position.Y : Intercept.Y;
            const auto Goal = APaddleArena::GoalAt(View.Map, Lane);
            const FVector Shot = (FVector(-APaddleArena::HalfLength, Goal.CenterY, 0) - Intercept).GetSafeNormal2D();
            // Set up farther behind the ball for long shots. Drive through it
            // once aligned, without steering back toward the approach point.
            const double Approach = FMath::SmoothStep(300., 1200., Distance);
            const double RunUp = FMath::Min(700.0, (APaddleArena::HalfLength + Intercept.X) * 0.18 + 347.0);
            Target = Intercept - Shot * (RunUp * Approach);
            if (bDefending)
            {
                // Meet an incoming shot on its path to the copper goal.
                if (View.Map == EPaddleMap::SplitGoals && Motion.X > 400.)
                {
                    const double TimeToLine = (APaddleArena::HalfLength - Center.X) / Motion.X;
                    const double CrossingY = Center.Y + Motion.Y * TimeToLine;
                    const auto Threat = APaddleArena::GoalAt(View.Map, CrossingY);
                    if (FMath::Abs(CrossingY - Threat.CenterY) < Threat.HalfWidth)
                        Target.Y = FMath::Lerp(Intercept.Y, CrossingY, Approach * .5);
                }
                Target.X = FMath::Min(APaddleArena::HalfLength - 187, Intercept.X + 140.0 * Approach);
            }
            if (FMath::Abs(Center.Y) > APaddleArena::HalfWidth - 360)
            {
                Target.Y = Center.Y;
            }
        }

        // Pick a waypoint on the nearer side of the first obstruction. The park is
        // rotationally symmetric so this also works in the other team's frame.
        if (!bKickoff && !View.Obstacles.IsEmpty() && Distance > 360.)
        {
            const FVector Along = (Target - Position).GetSafeNormal2D();
            const FVector Across(-Along.Y, Along.X, 0);
            double Nearest = FMath::Min(1800., FVector::Dist2D(Target, Position));
            for (const FSphere& Obstacle : View.Obstacles)
            {
                const FVector DeltaPos = Obstacle.Center - Position;
                const double Ahead = DeltaPos.Dot(Along);
                const double Offset = DeltaPos.Dot(Across);
                const double Clearance = Obstacle.W + 145.;
                if (Ahead <= 0. || Ahead >= Nearest || FMath::Abs(Offset) >= Clearance) continue;
                Nearest = Ahead;
                Target = Obstacle.Center + Across * (Offset > 0. ? -Clearance : Clearance);
            }
        }
    }

    // Measure progress on the pitch. Wheel slip and hops against a goalpost
    // can report plenty of speed without actually moving away from it.
    StuckTime += Delta;
    if (FVector::DistSquared2D(Position, LastPosition) > FMath::Square(227.0))
    {
        LastPosition = Position;
        StuckTime = 0;
    }
    // Pushing a parked car sideways still makes progress, at a crawl: its tires hold the bot to about 150 cm/s.
    // Full throttle reaches 330 cm/s in a fraction of a second, so a long crawl at full throttle means blocked.
    BlockedTime = View.bDriving && Throttle >= 0.99 && Speed < 333 ? BlockedTime + Delta : 0;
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
    bSlide = Turn > 1.15 && Speed > 567;
    const double ForwardSpeed = Forward.Dot(View.Velocity);
    const double CornerSpeed = Turn > 1.0 ? 353 : (Turn > 0.48 ? 660 : PaddlePhysics::MotorLimit);
    Throttle = ForwardSpeed > CornerSpeed + 67 ? -0.75 : CornerSpeed / PaddlePhysics::MotorLimit;
    const bool bLongRun = Distance > APaddleArena::HalfLength * 0.5;
    bBoost = Turn < 0.15 && Distance > 933 && Speed < (bDefending || bLongRun ? PaddlePhysics::MaxSpeed : 1660)
        && View.Up.Z > 0.94;
    // At full lock the turning circle is wider than the ball. Back up for a
    // fresh approach when the ball is alongside the doors for too long.
    if (ReverseTime <= 0 && Distance < 420 && (Turn > 1.38 || (Turn > 0.6 && PursuitTime > 2.2)))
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

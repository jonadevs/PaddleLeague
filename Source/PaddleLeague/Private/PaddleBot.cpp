#include "PaddleBot.h"

#include "PaddleArena.h"
#include "PaddleBall.h"

const TCHAR* PaddleBotName(EPaddleBotLevel Level)
{
    switch (Level)
    {
    case EPaddleBotLevel::Rookie: return TEXT("Rookie");
    case EPaddleBotLevel::Pro: return TEXT("Pro");
    case EPaddleBotLevel::AllStar: return TEXT("All-Star");
    default: return TEXT("Amateur");
    }
}

FPaddleBotProfile FPaddleBotProfile::ForLevel(EPaddleBotLevel Level)
{
    FPaddleBotProfile P; // Amateur, the original opponent.
    P.SprintSpeed = PaddlePhysics::MaxSpeed;
    if (Level == EPaddleBotLevel::Rookie)
    {
        P.FarReaction = P.NearReaction = .32;
        P.MaxLead = .20;
        P.bChases = true;
        P.MaxThrottle = .72;
        P.bBoosts = false;
        P.bSlides = false;
    }
    else if (Level >= EPaddleBotLevel::Pro)
    {
        P.FarReaction = P.NearReaction = .045;
        P.bReadsRebounds = true;
        P.BoostReserve = 10.;
        P.BoostTurn = .18;
        P.BoostRun = 660.;
        P.CruiseSpeed = 1850.;
        P.SprintSpeed = 2250.;
        P.bJumps = true;
    }
    if (Level == EPaddleBotLevel::AllStar)
    {
        P.FarReaction = P.NearReaction = .025;
        P.MaxLead = 1.25;
        P.bCoversGoal = true;
        P.BoostReserve = 16.;
        P.BoostTurn = .24;
        P.CruiseSpeed = 2250.;
        P.StrikeWindow = .24;
        P.AerialWindow = 1.2;
        P.AerialClimb = 770.;
        P.AerialCeiling = 790.;
        P.RaisedCeiling = 1000.;
        P.bDoubleJumps = true;
    }
    return P;
}

namespace
{
    // Project the first rebound back into play. Leave the openings clear
    // so the keeper still tracks a shot crossing its own line.
    FVector Predict(const FPaddleBotView& View, double Seconds)
    {
        FVector Point = View.BallCenter + View.BallVelocity * Seconds;
        Point.Z = FMath::Max(APaddleBall::Radius, Point.Z + .5 * PaddlePhysics::GravityZ * Seconds * Seconds);
        const auto Reflect = [](double X, double Limit)
        {
            const double Over = FMath::Abs(X) - Limit;
            return Over > 0 ? FMath::Sign(X) * (Limit - .6 * Over) : X;
        };
        Point.Y = Reflect(Point.Y, APaddleArena::HalfWidth - APaddleBall::Radius);
        const auto Goal = APaddleArena::GoalAt(View.Map, Point.Y);
        if (FMath::Abs(Point.Y - Goal.CenterY) > Goal.HalfWidth || Point.Z < Goal.Base ||
            Point.Z > Goal.Base + APaddleArena::GoalHeight)
            Point.X = Reflect(Point.X, APaddleArena::HalfLength - APaddleBall::Radius);
        return Point;
    }

    // Pull a waypoint at least Margin inside the side walls and the corner cuts. The goal
    // ends stay open to X = 187 short of the line so a defender can still get back.
    FVector KeepOnPitch(FVector Point, double Margin = 300.)
    {
        Point.X = FMath::Clamp(Point.X, -(APaddleArena::HalfLength - 187.), APaddleArena::HalfLength - 187.);
        Point.Y = FMath::Clamp(Point.Y, -(APaddleArena::HalfWidth - Margin), APaddleArena::HalfWidth - Margin);
        const double Limit = APaddleArena::HalfLength + APaddleArena::HalfWidth - APaddleArena::CornerCut - Margin * UE_SQRT_2;
        const double Over = FMath::Abs(Point.X) + FMath::Abs(Point.Y) - Limit;
        if (Over > 0)
        {
            Point.X -= FMath::Sign(Point.X) * Over * .5;
            Point.Y -= FMath::Sign(Point.Y) * Over * .5;
        }
        return Point;
    }
}

// Both moves use ordinary press/release edges. In particular, a neutral
// second jump needs a step with all the dodge axes released.
void FPaddleBot::PlayMove(const FPaddleBotView& View, double Delta)
{
    bSlide = false;
    Throttle = 1.;
    Steering = Pitch = Roll = 0.;
    bBoost = false;
    if (Move == EMove::Strike)
    {
        bJump = MoveTime < .035 || (MoveTime >= .10 && MoveTime < .14);
        if (MoveTime >= .10 && MoveTime < .14) Pitch = -1.;
    }
    else
    {
        const bool Second = bDoubleJump && MoveTime >= .22 && MoveTime < .26;
        bJump = MoveTime < .19 || Second;
        const FVector Aim = (Predict(View, .12) - View.Position).GetSafeNormal();
        if (!Second)
        {
            Pitch = FMath::Clamp((Aim.Z - View.Forward.Z) * 2., -.7, .85);
            Steering = FMath::Clamp(View.Right.Dot(Aim) * 2., -.7, .7);
            Roll = View.Right.Z;
        }
        bBoost = View.Boost > 0 && View.Forward.Dot(Aim) > .72 && Aim.Z > -.1;
    }
    MoveTime += Delta;
    if (MoveTime > 1.5 || (MoveTime > .18 && View.bDriving) ||
        (Move == EMove::Aerial && MoveTime > .26 && View.LastCarHit != LastContact))
        Move = EMove::None;
}

void FPaddleBot::Drive(const FPaddleBotView& View, bool bKickoff, double Delta)
{
    if (Move != EMove::None) return PlayMove(View, Delta);
    static const FPaddleBotProfile Levels[] = {FPaddleBotProfile::ForLevel(EPaddleBotLevel::Rookie),
        FPaddleBotProfile::ForLevel(EPaddleBotLevel::Amateur), FPaddleBotProfile::ForLevel(EPaddleBotLevel::Pro),
        FPaddleBotProfile::ForLevel(EPaddleBotLevel::AllStar)};
    static_assert(UE_ARRAY_COUNT(Levels) == int32(EPaddleBotLevel::Count));
    const auto& P = View.Profile ? *View.Profile : Levels[int32(View.Level)];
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
        ReconsiderIn = Distance < 800 ? P.NearReaction : P.FarReaction;
        const double Lead = FMath::Clamp(Distance / 2000.0, 0.0, P.MaxLead);
        FVector Intercept = P.bReadsRebounds ? Predict(View, Lead) : Center + Motion * Lead;
        Intercept.X = FMath::Clamp(Intercept.X, -APaddleArena::HalfLength + APaddleBall::Radius, APaddleArena::HalfLength - APaddleBall::Radius);
        Intercept.Y = FMath::Clamp(Intercept.Y, -APaddleArena::HalfWidth + APaddleArena::BankRadius, APaddleArena::HalfWidth - APaddleArena::BankRadius);
        const bool bBehindPlay = Position.X < Intercept.X - 67;
        bDefending = bBehindPlay || (Motion.X > 400 && Intercept.X > APaddleArena::HalfLength * P.DefendFrom);
        if (P.bChases || bKickoff || PursuitTime > 2.0 + APaddleArena::HalfLength / PaddlePhysics::MotorLimit || Distance < P.CommitDistance)
        {
            Target = P.bReadsRebounds ? Predict(View, FMath::Min(.17, Lead)) : Center + Motion * FMath::Min(.17, Lead);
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
                if ((P.bCoversGoal || View.Map == EPaddleMap::SplitGoals) && Motion.X > 400.)
                {
                    const double TimeToLine = (APaddleArena::HalfLength - Center.X) / Motion.X;
                    const double CrossingY = Center.Y + Motion.Y * TimeToLine;
                    const auto Threat = APaddleArena::GoalAt(View.Map, CrossingY);
                    if (FMath::Abs(CrossingY - Threat.CenterY) < Threat.HalfWidth)
                        Target.Y = FMath::Lerp(Intercept.Y, CrossingY, Approach * .5);
                }
                Target.X = FMath::Min(APaddleArena::HalfLength - 187, Intercept.X + 140.0 * Approach);
            }
            if (!P.bReadsRebounds && FMath::Abs(Center.Y) > APaddleArena::HalfWidth - 360)
            {
                Target.Y = Center.Y;
            }
            // Behind a ball against a wall or in a corner the ideal run-up lies inside the wall.
            // Chasing it ends in a hard turn, a stall and a long reverse, so stay on the pitch.
            Target = KeepOnPitch(Target);
        }

        if (View.bCover)
        {
            // In the attacking half trail the play in the opposite lane.
            // On defence cover the threatened goal instead of crowding the challenger.
            const auto Goal = APaddleArena::GoalAt(View.Map, Intercept.Y);
            const double Depth = FMath::Clamp(Intercept.X + 2150., -1300., APaddleArena::HalfLength - 420.);
            const double Lane = Intercept.Y > 0 ? -1100. : 1100.;
            const double Danger = FMath::SmoothStep(-1600., 1800., Intercept.X);
            Target = FVector(Depth, FMath::Lerp(Lane, Goal.CenterY + .2 * (Intercept.Y - Goal.CenterY), Danger), 0.);
            bDefending = true;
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

    const double Run = View.bCover ? FVector::Dist2D(Target, Position) : Distance;
    if (View.bCover && Run < 320. && View.bDriving && View.Up.Z > .94)
    {
        StuckTime = BlockedTime = ReverseTime = EscapeTime = 0;
        Throttle = Steering = Pitch = Roll = 0;
        bJump = bSlide = bBoost = false;
        return;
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
    bSlide = P.bSlides && Turn > P.SlideTurn && Speed > 567;
    const double ForwardSpeed = Forward.Dot(View.Velocity);
    // The turning circle grows with speed. When the target sits inside it, driving on only
    // orbits the ball, so brake into a tighter turn instead of passing it again.
    const double Radius = 145. + .25 * FMath::Max(ForwardSpeed, 0.);
    const FVector Pivot = Position + FVector(-Forward.Y, Forward.X, 0.) * (Angle >= 0 ? Radius : -Radius);
    const bool Orbiting = Turn > .3 && FVector::Dist2D(Target, Pivot) < Radius;
    const double CornerSpeed = Turn > 1.0 || (Orbiting && Run < 700) ? 353 * P.CornerPace : (Turn > 0.48 ? 660 * P.CornerPace : PaddlePhysics::MotorLimit);
    Throttle = ForwardSpeed > CornerSpeed + 67 ? -0.75 : CornerSpeed / PaddlePhysics::MotorLimit;
    const bool bLongRun = Run > APaddleArena::HalfLength * 0.5;
    Throttle = FMath::Min(Throttle, P.MaxThrottle);
    // Keep enough fuel for a jump or save. Spend the reserve at kickoff or under threat.
    const double Reserve = bDefending || bKickoff ? FMath::Min(P.BoostReserve, 0.) : P.BoostReserve;
    bBoost = P.bBoosts && View.Boost > Reserve && Turn < P.BoostTurn && Run > P.BoostRun &&
        View.Up.Z > .94 && Speed < (bDefending || bLongRun ? P.SprintSpeed : P.CruiseSpeed);
    if (P.bJumps)
    {
        if (!View.bCover && View.bDriving && !bKickoff && View.Up.Z > .95 && ReverseTime <= 0 && EscapeTime <= 0)
        {
            // Judge time to contact from relative motion. Arrive underneath a lob,
            // or put the second tap just before hitting a low ball on a goal-bound run.
            const double Closing = Forward.Dot(View.Velocity - Motion);
            const double Arrival = (Distance - 130.) / FMath::Max(Closing, 700.);
            const FVector Contact = Predict(View, FMath::Clamp(Arrival, 0., 1.2));
            const FVector Path = (Contact - Position).GetSafeNormal2D();
            const bool Raised = View.Map == EPaddleMap::RaisedGoals;
            const double Ceiling = Raised ? P.RaisedCeiling : P.AerialCeiling;
            if (Arrival > .13 && Arrival < P.AerialWindow && Contact.Z > 176 && Contact.Z < Ceiling &&
                Contact.Z < 145. + Arrival * P.AerialClimb && Forward.Dot(Path) > .94 &&
                (Contact.Z < 360. || View.Boost >= 8.))
            {
                Move = EMove::Aerial;
                bDoubleJump = P.bDoubleJumps && Contact.Z > 380.;
            }
            else if (Position.X > Center.X && Forward.X < -.48 && Forward.Dot(Path) > .986 &&
                ForwardSpeed > 740. && Arrival >= .11 && Arrival < P.StrikeWindow &&
                Contact.Z < 155. && FMath::Abs(Center.Y) < APaddleArena::HalfWidth - 390.)
            {
                Move = EMove::Strike;
            }
            if (Move != EMove::None)
            {
                MoveTime = 0;
                return PlayMove(View, Delta);
            }
        }
    }
    // At full lock the turning circle is wider than the ball. Back up for a fresh approach
    // when the ball is alongside the doors, or still inside the circle once the car has slowed.
    if (ReverseTime <= 0 && Run < 420 && (Turn > 1.38 || (Turn > 0.6 && PursuitTime > 2.2 && Orbiting && ForwardSpeed < 450.)))
    {
        ReverseTime = 0.85;
    }
    bJump = false;
    Pitch = Roll = 0;
    if (ReverseTime > 0)
    {
        ReverseTime -= Delta;
        // A few metres of room is enough for a fresh approach. Coasting keeps it from backing off across the pitch.
        Throttle = ForwardSpeed < -650. ? 0. : -1.;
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
        Throttle = ForwardSpeed < -650. ? 0. : -1.;
        Steering = EscapeTime > 0.6 ? 0 : -Steering;
    }
}

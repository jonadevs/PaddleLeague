#include "PaddleChallenges.h"

#include "Kismet/GameplayStatics.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"

const FPaddleDrill& FPaddleDrill::Get(EPaddleDrill Id)
{
    // Stable keys keep records intact when the menu order or display names change.
    static const FPaddleDrill List[] = {
        {TEXT("shot"), TEXT("Striker"), TEXT("Score in the orange goal."), TEXT("Hit the centre. Boost for more speed."), TEXT("km/h"), 65, 85},
        {TEXT("save"), TEXT("Goalkeeper"), TEXT("Send the shot back upfield."), TEXT("Drive out to meet the incoming ball."), TEXT("km/h"), 80, 110},
        {TEXT("air"), TEXT("Aerial"), TEXT("Hit the ball in flight above 2 m."), TEXT("Boost forward and jump into the lob."), TEXT("cm"), 300, 345},
        {TEXT("carry"), TEXT("Roof carry"), TEXT("Carry the ball forward for 1 m."), TEXT("Match the rolling start with the throttle."), TEXT("cm"), 450, 900},
        {TEXT("wall"), TEXT("Wall ride"), TEXT("Hit the ball while on the side wall."), TEXT("Follow it up the curve. Stay on wheels."), TEXT("cm"), 340, 380},
        {TEXT("flick"), TEXT("Flick"), TEXT("Flip the ball off your roof."), TEXT("Drive, then quickly flip forward."), TEXT("km/h"), 30, 38},
        {TEXT("double"), TEXT("Double touch"), TEXT("Score after a backboard rebound."), TEXT("Hit high, then touch it again and score."), TEXT("km/h"), 70, 100},
        {TEXT("reset"), TEXT("Flip reset"), TEXT("Earn a fresh flip on the ball."), TEXT("Spend a flip. Land wheels on the lob."), TEXT("cm"), 450, 700}
    };
    static_assert(UE_ARRAY_COUNT(List) == int32(EPaddleDrill::None));
    return List[int32(Id)];
}

FString FPaddleDrill::Value(int32 Score) const
{
    return Score ? FString::Printf(TEXT("%d %s"), Score, Unit) : TEXT("No record");
}

FString FPaddleDrill::Medal(int32 Score) const
{
    return Score >= Gold ? TEXT("Gold") : Score >= Silver ? TEXT("Silver") : Score > 0 ? TEXT("Bronze") : TEXT("Try again");
}

void FPaddleChallenges::LoadRecords(const FString& Slot)
{
    SaveSlot = Slot;
    Records.Reset();
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
        if (const auto* Save = Cast<UPaddleDrillRecords>(UGameplayStatics::LoadGameFromSlot(Slot, 0)))
            Records = Save->Best;
}

bool FPaddleChallenges::Finish(int32 Points)
{
    Finished = true;
    Score = Points;
    NewBest = Score > Best(Active);
    if (NewBest)
    {
        Records.Add(FPaddleDrill::Get(Active).Id, Score);
        auto* Save = NewObject<UPaddleDrillRecords>();
        Save->Best = Records;
        SaveFailed = !UGameplayStatics::SaveGameToSlot(Save, SaveSlot, 0);
    }
    return true;
}

void FPaddleChallenges::Reset(APaddleCar& Car, APaddleBall& Ball)
{
    using D = EPaddleDrill;
    Started = LastHit = -1;
    Finished = NewBest = SaveFailed = OnRoof = FirstTouch = Backboard = SecondTouch = false;
    Score = CarryDistance = 0;
    Remaining = 12.;
    FTransform Start = APaddleGameMode::CarStart;
    FVector Spot = APaddleGameMode::BallStart;
    if (Active == D::Save)
    {
        Start = APaddleCar::PlacementFor({-4200,0,APaddleCar::RestMassHeight},0);
        Spot.X = -900;
    }
    else if (Active == D::Wall)
    {
        Start = APaddleCar::PlacementFor({0,1500,APaddleCar::RestMassHeight},90);
        Spot.Y = 2700;
    }
    else if (Active == D::DoubleTouch)
    {
        Start = APaddleCar::PlacementFor({900,0,APaddleCar::RestMassHeight},0);
        Spot.X = 2100;
    }
    Car.ResetTo(Start);
    Origin = Car.GetActorLocation();
    if (Active == D::Carry || Active == D::Flick)
    {
        // Start balanced so reading the instructions does not spend the attempt.
        Spot = Origin + FVector(Active == D::Flick ? 40. : 0., 0, Car.BodyExtent().Z + APaddleBall::Radius + 1.);
    }
    Ball.ResetTo(Spot);
}

FString FPaddleChallenges::Status() const
{
    if (Finished) return FPaddleDrill::Get(Active).Medal(Score);
    if (Started < 0) return TEXT("Move to start");
    if (Active == EPaddleDrill::Carry) return FString::Printf(TEXT("%d cm"), CarryDistance);
    if (Active == EPaddleDrill::DoubleTouch)
        return SecondTouch ? TEXT("Score now") : Backboard ? TEXT("Hit again") : TEXT("Aim high");
    return TEXT("Live");
}

bool FPaddleChallenges::Tick(APaddleCar& Car, APaddleBall& Ball, bool Scored, double Now)
{
    using D = EPaddleDrill;
    if (Finished) return false;
    if (Started < 0)
    {
        if (Car.GetVelocity().Size2D() < 60 && !Car.HasJumped() && !Car.IsBoosting())
        {
            // Counter slow roll on the roof while the player reads the prompt.
            if (Active == D::Carry || Active == D::Flick)
            {
                const FVector Offset = Ball.GetActorLocation() - Car.GetActorLocation();
                Ball.Launch(FVector((Active == D::Flick ? 40. : 0.) - Offset.X, -Offset.Y, 0.) * 6.);
            }
            return false;
        }
        Started = Now;
        switch (Active)
        {
        case D::Save: Ball.Launch(FVector(-2450,0,230)); break;
        case D::Aerial: Ball.Launch(FVector(0,0,610)); break;
        case D::Reset: Ball.Launch(FVector(0,0,1050)); break;
        case D::Carry:
            Car.Launch(FVector(1080,0,0));
            Ball.Launch(FVector(1080,0,0));
            break;
        case D::Wall: Ball.Launch(FVector(0,1000,0)); break;
        case D::DoubleTouch: Ball.Launch(FVector(0,0,450)); break;
        default: break;
        }
    }
    Remaining = FMath::Max(0., 12. - (Now-Started));
    if (Remaining <= 0.) return Finish(CarryDistance >= 100 ? CarryDistance : 0);

    const FVector Pos = Ball.GetActorLocation();
    const FVector Velocity = Ball.GetVelocity();
    const bool Hit = Ball.GetLastCarHitStep() > LastHit;
    LastHit = Ball.GetLastCarHitStep();
    const auto Speed = [](const FVector& V) { return FMath::Max(1, FMath::RoundToInt(V.Size() * .036)); };
    if (Scored)
    {
        const bool Valid = Active == D::Shot || (Active == D::DoubleTouch && SecondTouch);
        return Finish(Valid && Pos.X > 0 && Ball.HasKickoffTouch() ? Speed(Velocity) : 0);
    }

    switch (Active)
    {
    case D::Save:
        if (Hit && Ball.GetLastHitVelocity().X > 100) return Finish(Speed(Ball.GetLastHitVelocity()));
        break;
    case D::Aerial:
        if (Hit && !Car.IsDriving() && Pos.Z >= 200 && Car.GetActorLocation().Z > 90)
            return Finish(FMath::RoundToInt(Pos.Z));
        break;
    case D::Wall:
        if (Hit && Car.IsDriving() && FMath::Abs(Car.GetActorUpVector().Y) > .85 && Pos.Z > APaddleArena::BankRadius)
            return Finish(FMath::RoundToInt(Pos.Z));
        break;
    case D::Carry:
    case D::Flick:
    {
        const FVector Local = Car.GetActorTransform().InverseTransformPosition(Pos);
        const auto Extent = Car.BodyExtent();
        const bool Supported = FMath::Abs(Local.X) < Extent.X + 8 && FMath::Abs(Local.Y) < Extent.Y + 8 &&
            FMath::Abs(Local.Z - Extent.Z - APaddleBall::Radius) < 14;
        if (Active == D::Carry)
        {
            if (!Supported || !Car.IsDriving()) return Finish(CarryDistance >= 100 ? CarryDistance : 0);
            CarryDistance = FMath::Max(CarryDistance, FMath::RoundToInt(Car.GetActorLocation().X - Origin.X));
            if (CarryDistance >= 1000) return Finish(1000);
        }
        else
        {
            if (Supported) OnRoof = true;
            if (OnRoof && Car.HasFlipped() && Hit && Ball.GetLastHitVelocity().X > 200 && Pos.Z > 145)
                return Finish(Speed(Ball.GetLastHitVelocity()));
            if (Pos.Z < 115) return Finish(0);
        }
        break;
    }
    case D::DoubleTouch:
        if (Hit && Backboard) SecondTouch = true;
        if (FirstTouch && !Hit && Pos.X > APaddleArena::HalfLength-400 && Pos.Z > APaddleArena::GoalHeight && Velocity.X < -50)
            Backboard = true;
        if (Hit && Velocity.X > 0) FirstTouch = true;
        break;
    case D::Reset:
        if (Car.ResetNotice() > 0) return Finish(FMath::RoundToInt(Pos.Z));
        break;
    default: break;
    }
    return false;
}

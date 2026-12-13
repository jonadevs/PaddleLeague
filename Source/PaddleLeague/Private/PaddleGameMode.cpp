#include "PaddleGameMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleControlsHUD.h"
#include "PaddlePlayerController.h"

namespace
{
    const FVector BallStart(0.0, 0.0, APaddleBall::Radius + 2.0);
    const FTransform CarStart(FRotator::ZeroRotator, FVector(-2100.0, 0.0, APaddleCar::RideHeight));

    bool IsOutsideArena(const FVector& Location)
    {
        return Location.Z < -300.0
            || FMath::Abs(Location.X) > APaddleArena::HalfLength + APaddleArena::GoalDepth + 250.0
            || FMath::Abs(Location.Y) > APaddleArena::HalfWidth + 250.0;
    }

    bool IsBallInGoal(const FVector& Location)
    {
        return FMath::Abs(Location.X) >= APaddleArena::HalfLength + APaddleBall::Radius
            && FMath::Abs(Location.X) < APaddleArena::HalfLength + APaddleArena::GoalDepth
            && FMath::Abs(Location.Y) + APaddleBall::Radius <= APaddleArena::GoalHalfWidth + 1.0
            && Location.Z >= 0.0
            && Location.Z + APaddleBall::Radius <= APaddleArena::GoalHeight + 1.0;
    }
}

APaddleGameMode::APaddleGameMode()
{
    DefaultPawnClass = APaddleCar::StaticClass();
    PlayerControllerClass = APaddlePlayerController::StaticClass();
    HUDClass = APaddleControlsHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void APaddleGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Arena = GetWorld()->SpawnActor<APaddleArena>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
    Ball = GetWorld()->SpawnActor<APaddleBall>(BallStart, FRotator::ZeroRotator, SpawnParameters);
}

void APaddleGameMode::RestartPlayer(AController* NewPlayer)
{
    RestartPlayerAtTransform(NewPlayer, CarStart);
}

APaddleCar* APaddleGameMode::GetPlayerCar() const
{
    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    return Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
}

void APaddleGameMode::StartDuel()
{
    APaddleCar* Car = GetPlayerCar();
    if (!Car || (IsDuel() && Phase != EDuelPhase::Finished)) return;
    if (!IsValid(Bot))
    {
        Bot = GetWorld()->SpawnActorDeferred<APaddleCar>(APaddleCar::StaticClass(), FTransform::Identity,
            nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Bot) return;
        Bot->SetBotDriver();
        Bot->FinishSpawning(FTransform(FRotator(0, 180, 0), FVector(2100, 0, APaddleCar::RideHeight)));
    }
    Clock = 300.0;
    bOvertime = false;
    PlayerGoals = BotGoals = 0;
    GoalAnnouncementUntil = 0;
    SetUpKickoff(*Car);
}

void APaddleGameMode::ReturnToTraining()
{
    Phase = EDuelPhase::Training;
    if (Bot)
    {
        Bot->Destroy();
        Bot = nullptr;
    }
    if (APaddleCar* Car = GetPlayerCar()) ResetPractice(*Car);
}

void APaddleGameMode::SetUpKickoff(APaddleCar& Car)
{
    Phase = EDuelPhase::Countdown;
    PhaseTime = 3.0;
    // Alternate mirrored lanes. Center-only starts make unchallenged kickoffs automatic goals.
    constexpr double Lanes[] = {1150, -1400, 0, -1150, 1400, 0};
    const double Lane = Lanes[(PlayerGoals + BotGoals) % UE_ARRAY_COUNT(Lanes)];
    for (APaddleCar* Driver : {&Car, Bot.Get()})
    {
        const double Side = Driver == &Car ? -1.0 : 1.0;
        const FVector P(Side * 2450 * APaddleArena::FieldScale, Side * Lane * APaddleArena::FieldScale, APaddleCar::RideHeight);
        Driver->ResetTo(FTransform((-P).GetSafeNormal2D().Rotation(), P));
    }
    Ball->ResetTo(BallStart);
    Arena->ResetBoostPads();
}

void APaddleGameMode::EndRegulation(APaddleCar& Car)
{
    SetUpKickoff(Car);
    if (PlayerGoals == BotGoals)
    {
        bOvertime = true;
        Clock = 0;
    }
    else
    {
        Phase = EDuelPhase::Finished;
    }
}

void APaddleGameMode::UpdateRespawn(APaddleCar& Car, const APaddleCar& Other)
{
    if (Car.IsOut() && Car.GetRespawnDelay() > 0) return;
    if (!Car.IsOut() && !IsOutsideArena(Car.GetActorLocation())) return;

    // Pick the safer of the two home-side spawn points.
    const double X = &Car == Bot.Get() ? APaddleArena::HalfLength - 1300 : -APaddleArena::HalfLength + 1300;
    const auto Clearance = [&](const FVector& P)
    {
        return FMath::Min(FVector::DistSquared(P, Other.GetActorLocation()),
            FVector::DistSquared(P, Ball->GetActorLocation()));
    };
    const FVector A(X, -APaddleArena::GoalHalfWidth, APaddleCar::RideHeight);
    const FVector B(X, APaddleArena::GoalHalfWidth, APaddleCar::RideHeight);
    const FVector P = Clearance(A) > Clearance(B) ? A : B;
    Car.ResetTo(FTransform((-P).GetSafeNormal2D().Rotation(), P));
}

void APaddleGameMode::UpdateDuel(APaddleCar& Car, double Delta)
{
    if (Phase == EDuelPhase::Finished) return;
    if (Phase == EDuelPhase::Countdown || Phase == EDuelPhase::Goal)
    {
        PhaseTime -= Delta;
        if (PhaseTime > 0) return;
        if (Phase == EDuelPhase::Countdown)
        {
            Phase = EDuelPhase::Kickoff;
        }
        else if (bOvertime || Clock <= 0)
        {
            EndRegulation(Car);
        }
        else SetUpKickoff(Car);
        return;
    }

    UpdateRespawn(Car, *Bot);
    UpdateRespawn(*Bot, Car);
    if (Phase == EDuelPhase::Kickoff)
    {
        if (!Ball->HasKickoffTouch()) return;
        Phase = EDuelPhase::Playing;
    }
    else
    {
        Clock = bOvertime ? Clock + Delta : FMath::Max(0.0, Clock - Delta);
    }
    const FVector Location = Ball->GetActorLocation();
    if (IsBallInGoal(Location))
    {
        bPlayerScored = Location.X > 0;
        if (bPlayerScored) ++PlayerGoals;
        else ++BotGoals;
        Car.PlayGoal();
        Phase = EDuelPhase::Goal;
        PhaseTime = 1.75;
    }
    else if (!bOvertime && Clock <= 0 && (Ball->TouchedFloorSince(GetWorld()->GetTimeSeconds()) || IsOutsideArena(Location)))
    {
        EndRegulation(Car);
    }
    else if (IsOutsideArena(Location)) SetUpKickoff(Car);
}

void APaddleGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    APaddleCar* Car = GetPlayerCar();
    if (IsDuel())
    {
        if (Car && IsValid(Bot) && IsValid(Ball)) UpdateDuel(*Car, DeltaSeconds);
        return;
    }
    if (IsValid(Ball) && IsBallInGoal(Ball->GetActorLocation()))
    {
        ++GoalsScored;
        GoalAnnouncementUntil = GetWorld()->GetTimeSeconds() + 1.5;
        if (Car)
        {
            Car->PlayGoal();
            ResetPractice(*Car);
        }
        else
        {
            Ball->ResetTo(BallStart);
        }
    }
    else if (Car && IsOutsideArena(Car->GetActorLocation()))
    {
        ResetPractice(*Car);
    }
    else if (IsValid(Ball) && IsOutsideArena(Ball->GetActorLocation()))
    {
        Ball->ResetTo(BallStart);
    }
}

bool APaddleGameMode::IsGoalAnnouncementVisible() const
{
    return GetWorld()->GetTimeSeconds() < GoalAnnouncementUntil;
}

void APaddleGameMode::ResetPractice(APaddleCar& Car)
{
    if (IsDuel()) return;
    Car.ResetTo(CarStart);
    if (IsValid(Ball))
    {
        Ball->ResetTo(BallStart);
    }
    if (IsValid(Arena))
    {
        Arena->ResetBoostPads();
    }
}

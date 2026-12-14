#include "PaddleGameMode.h"

#include "Chaos/SimCallbackObject.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "GameFramework/PlayerController.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleControlsHUD.h"
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogPaddleGame, Log, All);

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

// What one game frame hands to the physics steps it produces. Chaos attaches it to those steps by
// time, so a step sees the same input however busy the game and physics threads are.
struct FPaddleStepInput : public Chaos::FSimCallbackInput
{
    FPaddleControls Player;
    bool bCanDrive = false;
    bool bKickoff = false;

    void Reset()
    {
        Player = {};
        bCanDrive = bKickoff = false;
    }
};

class FPaddleStepCallback : public Chaos::TSimCallbackObject<FPaddleStepInput, Chaos::FSimCallbackNoOutput,
    Chaos::ESimCallbackOptions::Presimulate | Chaos::ESimCallbackOptions::RunOnFrozenGameThread>
{
public:
    TWeakObjectPtr<APaddleGameMode> Mode;

private:
    // Kept for steps that get no new input, such as the second step of a slow frame.
    FPaddleStepInput Latest;

    void OnPreSimulate_Internal() override
    {
        if (const FPaddleStepInput* Input = GetConsumerInput_Internal())
        {
            Latest.Player = Input->Player;
            Latest.bCanDrive = Input->bCanDrive;
            Latest.bKickoff = Input->bKickoff;
        }
        if (APaddleGameMode* Game = Mode.Get())
        {
            Game->RunStep(GetDeltaTime_Internal(), GetSimTime_Internal(), Latest);
        }
    }

    FName GetFNameForStatId() const override
    {
        static const FLazyName Name("FPaddleStepCallback");
        return Name;
    }
};

void APaddleGameMode::BeginPlay()
{
    Super::BeginPlay();
    if (IsValid(Arena)) Court.Gather(*Arena);
    if (FPhysScene* Scene = GetWorld()->GetPhysicsScene())
    {
        StepCallback = Scene->GetSolver()->CreateAndRegisterSimCallbackObject_External<FPaddleStepCallback>();
        StepCallback->Mode = this;
    }
}

void APaddleGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (StepCallback)
    {
        if (FPhysScene* Scene = GetWorld()->GetPhysicsScene())
        {
            Scene->GetSolver()->UnregisterAndFreeSimCallbackObject_External(StepCallback);
        }
        StepCallback = nullptr;
    }
    Super::EndPlay(EndPlayReason);
}

void APaddleGameMode::SubmitStepInput(const FPaddleControls& Player)
{
    if (!StepCallback) return;
    FPaddleStepInput* Input = StepCallback->GetProducerInputData_External();
    Input->Player = Player;
    Input->bCanDrive = CanDrive();
    Input->bKickoff = Phase == EDuelPhase::Kickoff;
}

void APaddleGameMode::RunStep(double DeltaTime, double SimTime, const FPaddleStepInput& Input)
{
    APaddleBall* StepBall = IsValid(Ball) ? Ball.Get() : nullptr;
    // Always demolitions, ball contacts, player, bot, then pads, so a step plays out the same way every time.
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(Bot) ? Bot.Get() : nullptr};
    if (Cars[0]) Cars[0]->SetStepControls(Input.Player);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->ApplyPendingMove();
    }
    if (StepBall) StepBall->ApplyPendingMove();
    if (Cars[0] && Cars[1] && Input.bCanDrive && !Cars[0]->TryDemolish(*Cars[1], DeltaTime)) Cars[1]->TryDemolish(*Cars[0], DeltaTime);
    if (StepBall) StepBall->BeginStep(SimTime, Cars);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->StepPhysics(DeltaTime, Court, StepBall, Input.bCanDrive, Input.bKickoff);
    }
    if (StepBall) StepBall->EndStep(DeltaTime);
    if (IsValid(Arena) && Input.bCanDrive) Arena->StepBoostPads(SimTime, Cars);
}

void APaddleGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Arena = GetWorld()->SpawnActor<APaddleArena>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);

    // The look, before the ball and the cars, which take their skins from it.
    EPaddleVisualStyle Wanted = DefaultVisualStyle;
    FString Requested;
    if (FParse::Value(FCommandLine::Get(), TEXT("PaddleStyle="), Requested) && !PaddleStyle::Parse(Requested, Wanted))
    {
        UE_LOG(LogPaddleGame, Warning, TEXT("Unknown -PaddleStyle=%s, using %s"), *Requested, PaddleStyle::GetName(Wanted));
    }
    if (!SetVisualStyle(Wanted) && Wanted != EPaddleVisualStyle::Classic)
    {
        UE_LOG(LogPaddleGame, Warning, TEXT("Couldn't load %s, using Classic"), PaddleStyle::GetName(Wanted));
        SetVisualStyle(EPaddleVisualStyle::Classic);
    }

    Ball = GetWorld()->SpawnActor<APaddleBall>(BallStart, FRotator::ZeroRotator, SpawnParameters);
}

FPaddleSightFade* APaddleGameMode::GetSightFade() const
{
    return IsValid(Style) ? &Style->GetSightFade() : nullptr;
}

bool APaddleGameMode::SetVisualStyle(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail)
{
    const TSubclassOf<APaddleCourtStyle> Class = APaddleCourtStyle::ClassFor(NewStyle);
    if (!Class || !IsValid(Arena)) return false;

    // 1. Build the new style hidden. If anything is missing, the current one stays as it is.
    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APaddleCourtStyle* Next = GetWorld()->SpawnActor<APaddleCourtStyle>(Class, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
    if (!Next) return false;
    if (!Next->Build(*Arena, Detail))
    {
        Next->Destroy();
        return false;
    }

    // 2. Hand over: the old fade puts every part back to opaque, the new style shows and its fade takes over,
    // the cars and the ball take its skins, and the old style goes. Arena, bodies, pads and match are untouched.
    APaddleCourtStyle* Previous = Style.Get();
    if (IsValid(Previous)) Previous->GetSightFade().Restore();
    Style = Next;
    Next->Activate();
    for (APaddleCar* Car : {GetPlayerCar(), IsValid(Bot) ? Bot.Get() : nullptr})
    {
        if (Car && Car->HasActorBegunPlay()) Next->SkinCar(*Car, Car == Bot.Get());
    }
    if (IsValid(Ball) && Ball->HasActorBegunPlay()) Next->SkinBall(*Ball);
    if (IsValid(Previous)) Previous->Destroy();
    return true;
}

void APaddleGameMode::ResetBoostPads()
{
    if (IsValid(Arena)) Arena->ResetBoostPads();
    if (IsValid(Style)) Style->SyncPads();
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
        const FVector P(Side * 2450 * APaddleArena::LayoutX, Side * Lane * APaddleArena::LayoutY, APaddleCar::RideHeight);
        Driver->ResetTo(FTransform((-P).GetSafeNormal2D().Rotation(), P));
    }
    Ball->ResetTo(BallStart);
    ResetBoostPads();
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
    if (!Car.IsOut() && (Car.IsSettling() || !IsOutsideArena(Car.GetActorLocation()))) return;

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
    // Just after a reset the shown ball can still be at its old spot, so wait for it to catch up.
    if (Ball->IsSettling()) return;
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
    // Just after a reset the shown positions can still be at the old spots, so skip those checks briefly.
    const bool bBallReady = IsValid(Ball) && !Ball->IsSettling();
    if (bBallReady && IsBallInGoal(Ball->GetActorLocation()))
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
    else if (Car && !Car->IsSettling() && IsOutsideArena(Car->GetActorLocation()))
    {
        ResetPractice(*Car);
    }
    else if (bBallReady && IsOutsideArena(Ball->GetActorLocation()))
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
    ResetBoostPads();
}

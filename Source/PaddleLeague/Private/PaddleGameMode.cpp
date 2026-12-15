#include "PaddleGameMode.h"

#include "Chaos/ContactModification.h"
#include "Chaos/PBDRigidsEvolutionGBF.h"
#include "Chaos/SimCallbackObject.h"
#include "Misc/Crc.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "GameFramework/PlayerController.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "Kismet/GameplayStatics.h"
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

void PaddlePhysics::Teleport(FBody& Body, const FTransform& Pose)
{
    const FVector Location = Pose.GetLocation();
    const FQuat Rotation = Pose.GetRotation();
    if (Chaos::FPBDRigidsSolver* Solver = Body.GetProxy()->GetSolver<Chaos::FPBDRigidsSolver>())
    {
        Solver->GetEvolution()->SetParticleTransform(Body.GetProxy()->GetHandle_LowLevel(), Location, Rotation, true);
    }
    Body.SetX(Location);
    Body.SetR(Rotation);
    Body.SetV(FVector::ZeroVector);
    Body.SetW(FVector::ZeroVector);
}

// What one game frame hands to the physics steps it produces. Chaos attaches it to those steps by
// time, so a step sees the same input however busy the game and physics threads are.
// The match rules are not input: the steps run them themselves.
struct FPaddleStepInput : public Chaos::FSimCallbackInput
{
    FPaddleControls Player;

    void Reset()
    {
        Player = {};
    }
};

class FPaddleStepCallback : public Chaos::TSimCallbackObject<FPaddleStepInput, Chaos::FSimCallbackNoOutput,
    Chaos::ESimCallbackOptions::Presimulate | Chaos::ESimCallbackOptions::ContactModification
        | Chaos::ESimCallbackOptions::RunOnFrozenGameThread>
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
        }
        if (APaddleGameMode* Game = Mode.Get())
        {
            Game->RunStep(GetDeltaTime_Internal(), Latest);
        }
    }

    // Each step, after the contacts are found and before they are solved.
    void OnContactModification_Internal(Chaos::FCollisionContactModifier& Modifier) override
    {
        if (APaddleGameMode* Game = Mode.Get())
        {
            Game->ModifyContacts(Modifier);
        }
    }

    FName GetFNameForStatId() const override
    {
        static const FLazyName Name("FPaddleStepCallback");
        return Name;
    }
};

void APaddleGameMode::StartPlay()
{
    Super::StartPlay();
    const TCHAR* Args = FCommandLine::Get();
    if (FParse::Param(Args, TEXT("Training")) || FParse::Param(Args, TEXT("StyleScreens"))
        || FParse::Param(Args, TEXT("StyleFrames")) || FCString::Stristr(Args, TEXT("Automation RunTests"))) return;
    if (auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController()))
    {
        if (Player->IsLocalController()) Player->ShowHome();
    }
}

void APaddleGameMode::BeginPlay()
{
    Super::BeginPlay();
    if (IsValid(Arena)) Court.Gather(*Arena);
    if (FPhysScene* Scene = GetWorld()->GetPhysicsScene())
    {
        StepCallback = Scene->GetSolver()->CreateAndRegisterSimCallbackObject_External<FPaddleStepCallback>();
        StepCallback->Mode = this;
        // Solve contacts in a fixed order. Otherwise the order can depend on how bodies moved earlier,
        // and the same match could end differently after a different warm-up.
        Scene->GetSolver()->SetIsDeterministic(true);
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
}

void APaddleGameMode::RunStep(double DeltaTime, const FPaddleStepInput& Input)
{
    APaddleBall* StepBall = IsValid(Ball) ? Ball.Get() : nullptr;
    // Always rules, demolitions, ball contacts, player, bot, then pads, so a step plays out the same way every time.
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(Bot) ? Bot.Get() : nullptr};
    if (Cars[0] && !Cars[0]->IsBotDriver()) Cars[0]->SetStepControls(Input.Player);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->ApplyPendingMove();
    }
    if (StepBall) StepBall->ApplyPendingMove();
    // The rules judge the state the last step left, so this step already plays by their outcome.
    if (IsDuel() && Cars[0] && Cars[1] && StepBall) StepDuel(*Cars[0], *Cars[1], *StepBall);
    else ++RuleSteps;
    const bool bCanDrive = CanDrive();
    const bool bKickoff = Phase == EDuelPhase::Kickoff;
    const double RuleTime = RuleSteps * PaddlePhysics::StepSeconds;
    if (Cars[0] && Cars[1] && bCanDrive)
    {
        if (Cars[0]->TryDemolish(*Cars[1], DeltaTime)) AddEvent(TEXT("bot demolished"));
        else if (Cars[1]->TryDemolish(*Cars[0], DeltaTime)) AddEvent(TEXT("player demolished"));
    }
    if (StepBall) StepBall->BeginStep(RuleTime, Cars);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->StepPhysics(DeltaTime, Court, StepBall, bCanDrive, bKickoff);
    }
    if (StepBall) StepBall->EndStep(DeltaTime);
    if (IsValid(Arena) && bCanDrive) Arena->StepBoostPads(RuleTime, Cars);
}

void APaddleGameMode::ModifyContacts(Chaos::FCollisionContactModifier& Modifier)
{
    if (!IsValid(Ball)) return;
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(Bot) ? Bot.Get() : nullptr};
    Ball->ModifyCarContacts(Modifier, Cars);
}

void APaddleGameMode::StepDuel(APaddleCar& Car, APaddleCar& Rival, APaddleBall& StepBall)
{
    if (bKickoffPending)
    {
        // A body that a game-thread reset is still moving (a new bot, a test) joins once it has arrived.
        if (!Car.GetStepBody() || !Rival.GetStepBody() || !StepBall.GetStepBody()) return;
        PlaceKickoff(Car, Rival, StepBall);
    }
    ++RuleSteps;
    RecordStep(Car, Rival, StepBall);
    if (Phase == EDuelPhase::Finished) return;
    if (Phase == EDuelPhase::Countdown || Phase == EDuelPhase::Goal)
    {
        if (--PhaseSteps > 0) return;
        if (Phase == EDuelPhase::Countdown)
        {
            Phase = EDuelPhase::Kickoff;
        }
        else if (bOvertime || Clock <= 0)
        {
            EndRegulation();
        }
        else RequestKickoff();
        return;
    }

    StepRespawn(Car, Rival, StepBall);
    StepRespawn(Rival, Car, StepBall);
    if (Phase == EDuelPhase::Kickoff)
    {
        if (!StepBall.HasKickoffTouch()) return;
        Phase = EDuelPhase::Playing;
    }
    else
    {
        Clock = bOvertime ? Clock + PaddlePhysics::StepSeconds : FMath::Max(0.0, Clock - PaddlePhysics::StepSeconds);
    }
    // A reset made on the game thread (tests) hasn't reached the ball yet.
    const PaddlePhysics::FBody* Body = StepBall.GetStepBody();
    if (!Body) return;
    const FVector Location = Body->X();
    const double VerticalSpeed = Body->V().Z;
    // At zero the floor ends regulation: the ball resting on it, or a bounce off it between two steps.
    const bool bFloor = Location.Z <= APaddleBall::Radius + 2.0
        || (LastBallVz < -1.0 && VerticalSpeed >= 0.0 && Location.Z <= APaddleBall::Radius + 40.0);
    LastBallVz = VerticalSpeed;
    if (IsBallInGoal(Location))
    {
        bPlayerScored = Location.X > 0;
        if (bPlayerScored) ++PlayerGoals;
        else ++BotGoals;
        Car.PlayGoal();
        Phase = EDuelPhase::Goal;
        PhaseSteps = PaddlePhysics::StepsFor(1.75);
        AddEvent(FString::Printf(TEXT("goal %s %d-%d at %s"), bPlayerScored ? TEXT("player") : TEXT("bot"),
            PlayerGoals, BotGoals, *Location.ToCompactString()));
    }
    else if (!bOvertime && Clock <= 0 && (bFloor || IsOutsideArena(Location)))
    {
        EndRegulation();
    }
    else if (IsOutsideArena(Location))
    {
        AddEvent(TEXT("ball out"));
        RequestKickoff();
    }
}

void APaddleGameMode::RecordStep(const APaddleCar& Car, const APaddleCar& Rival, const APaddleBall& StepBall)
{
    for (const PaddlePhysics::FBody* Body : {Car.GetStepBody(), Rival.GetStepBody(), StepBall.GetStepBody()})
    {
        double State[13] = {};
        if (Body)
        {
            const FVector X = Body->X();
            const FQuat R = Body->R();
            const FVector V = Body->V();
            const FVector W = Body->W();
            const double Values[13] = {X.X, X.Y, X.Z, R.X, R.Y, R.Z, R.W, V.X, V.Y, V.Z, W.X, W.Y, W.Z};
            for (int32 Index = 0; Index < 13; ++Index)
            {
                // Count -0 and +0 as the same number. Which one comes out can depend on the order of
                // operations that differ in no other way.
                State[Index] = Values[Index] == 0.0 ? 0.0 : Values[Index];
            }
        }
        Trace.Hash = FCrc::MemCrc32(State, sizeof(State), Trace.Hash);
        if (Trace.bKeepStates) Trace.States.Append(State, UE_ARRAY_COUNT(State));
    }
    if (++Trace.Steps % PaddlePhysics::StepsPerSecond == 0) Trace.HashEachSecond.Add(Trace.Hash);
}

void APaddleGameMode::AddEvent(const FString& Event)
{
    if (IsDuel()) Trace.Events.Add(FString::Printf(TEXT("%lld %s"), Trace.Steps, *Event));
}

void APaddleGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Arena = GetWorld()->SpawnActor<APaddleArena>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);

    // The look, before the ball and the cars, which take their skins from it.
    EPaddleVisualStyle Wanted = DefaultVisualStyle;
    FPaddlePreferences Startup;
    // Load the preferred court before spawning the cars. Explicit captures and automated
    // sessions start with predictable choices, independent of the player's save.
    if (!FCString::Stristr(FCommandLine::Get(),TEXT("Automation RunTests")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("StyleScreens")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("StyleFrames")) &&
        UGameplayStatics::DoesSaveGameExist(TEXT("PaddleControllerBindings"), 0))
    {
        if (const auto* Save = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(TEXT("PaddleControllerBindings"),0)))
        {
            Startup = Save->Preferences;
            Startup.Clamp();
            if (Startup.VisualStyle != FPaddlePreferences::NoStyleChosen)
                Wanted = static_cast<EPaddleVisualStyle>(Startup.VisualStyle);
        }
    }
    FString Requested;
    if (FParse::Value(FCommandLine::Get(), TEXT("PaddleStyle="), Requested) && !PaddleStyle::Parse(Requested, Wanted))
    {
        UE_LOG(LogPaddleGame, Warning, TEXT("Unknown -PaddleStyle=%s, using %s"), *Requested, PaddleStyle::GetName(Wanted));
    }
    if (!SetVisualStyle(Wanted,PaddleGraphics::Resolve(Startup.GetGraphics(Wanted),Wanted)) && Wanted != EPaddleVisualStyle::Classic)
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
    if (IsValid(Previous))
    {
        Previous->GetSightFade().Restore();
        Previous->SetActorHiddenInGame(true);
    }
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

double APaddleGameMode::GetPhaseTime() const
{
    return PhaseSteps * PaddlePhysics::StepSeconds;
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
    Trace = {.bKeepStates = Trace.bKeepStates};
    RequestKickoff();
}

void APaddleGameMode::ReturnToTraining()
{
    GoalAnnouncementUntil = 0;
    Phase = EDuelPhase::Training;
    bKickoffPending = false;
    if (Bot)
    {
        Bot->Destroy();
        Bot = nullptr;
    }
    if (APaddleCar* Car = GetPlayerCar()) ResetPractice(*Car);
}

void APaddleGameMode::RequestKickoff()
{
    Phase = EDuelPhase::Countdown;
    PhaseSteps = PaddlePhysics::StepsFor(3.0);
    bKickoffPending = true;
}

void APaddleGameMode::PlaceKickoff(APaddleCar& Car, APaddleCar& Rival, APaddleBall& StepBall)
{
    // Alternate mirrored lanes. Center-only starts make unchallenged kickoffs automatic goals.
    constexpr double Lanes[] = {1150, -1400, 0, -1150, 1400, 0};
    const double Lane = Lanes[(PlayerGoals + BotGoals) % UE_ARRAY_COUNT(Lanes)];
    for (APaddleCar* Driver : {&Car, &Rival})
    {
        const double Side = Driver == &Car ? -1.0 : 1.0;
        const FVector P(Side * 2450 * APaddleArena::LayoutX, Side * Lane * APaddleArena::LayoutY, APaddleCar::RideHeight);
        Driver->PlaceInStep(FTransform((-P).GetSafeNormal2D().Rotation(), P));
    }
    StepBall.ResetInStep(BallStart);
    if (IsValid(Arena)) Arena->ResetBoostPads();
    bKickoffPending = false;
    // Every match-long rule restarts here, so from this step the match goes on the same way every time.
    RuleSteps = 0;
    LastBallVz = 0.0;
    AddEvent(FString::Printf(TEXT("kickoff %d-%d%s%s"), PlayerGoals, BotGoals,
        bOvertime ? TEXT(" overtime") : TEXT(""), Phase == EDuelPhase::Finished ? TEXT(" final") : TEXT("")));
}

void APaddleGameMode::EndRegulation()
{
    RequestKickoff();
    if (PlayerGoals == BotGoals)
    {
        bOvertime = true;
        Clock = 0;
        AddEvent(TEXT("overtime"));
    }
    else
    {
        Phase = EDuelPhase::Finished;
        AddEvent(FString::Printf(TEXT("final %d-%d"), PlayerGoals, BotGoals));
    }
}

void APaddleGameMode::StepRespawn(APaddleCar& Car, const APaddleCar& Other, const APaddleBall& StepBall)
{
    if (Car.IsOut())
    {
        if (!Car.StepRespawnWait()) return;
    }
    else
    {
        // A car can only leave the court by mistake, but if it does it comes straight back.
        const PaddlePhysics::FBody* Body = Car.GetStepBody();
        if (!Body || !IsOutsideArena(Body->X())) return;
    }

    // Pick the safer of the two home-side spawn points, from where the others are on this step.
    const auto Where = [](const PaddlePhysics::FBody* Body, const AActor& Actor)
    {
        return Body ? FVector(Body->X()) : Actor.GetActorLocation();
    };
    const FVector OtherAt = Where(Other.GetStepBody(), Other);
    const FVector BallAt = Where(StepBall.GetStepBody(), StepBall);
    const double X = &Car == Bot.Get() ? APaddleArena::HalfLength - 1300 : -APaddleArena::HalfLength + 1300;
    const auto Clearance = [&](const FVector& P)
    {
        return FMath::Min(FVector::DistSquared(P, OtherAt), FVector::DistSquared(P, BallAt));
    };
    const FVector A(X, -APaddleArena::GoalHalfWidth, APaddleCar::RideHeight);
    const FVector B(X, APaddleArena::GoalHalfWidth, APaddleCar::RideHeight);
    const FVector P = Clearance(A) > Clearance(B) ? A : B;
    Car.PlaceInStep(FTransform((-P).GetSafeNormal2D().Rotation(), P));
    AddEvent(FString::Printf(TEXT("%s respawned at %s"), &Car == Bot.Get() ? TEXT("bot") : TEXT("player"), *P.ToCompactString()));
}

void APaddleGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    APaddleCar* Car = GetPlayerCar();
    // The match rules run inside the physics step (StepDuel).
    if (IsDuel()) return;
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

#include "PaddleGameMode.h"
#include "PaddleCourtGeometry.h"
#include "PaddleScript.h"
#include "PaddleLan.h"
#include "PaddleOnline.h"
#include "PaddleMatchStep.h"
#include "GameFramework/GameSession.h"

#include "Chaos/ContactModification.h"
#include "Chaos/PBDRigidsEvolutionGBF.h"
#include "Chaos/SimCallbackObject.h"
#include "Misc/Crc.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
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

// The preview and Free Play share the same starting pose and ball collision margin.
const FVector APaddleGameMode::BallStart(0.0, 0.0, 93.15);
const FTransform APaddleGameMode::CarStart = APaddleCar::PlacementFor(FVector(-1400.0, 0.0, APaddleCar::RestMassHeight), 0.0);

namespace
{
    // The reference's spots for the blue (player) side, turned onto our court: our X is its Y, our Y is minus its X.
    // Centre of mass X, Y and yaw in degrees. Orange takes the same spot mirrored through the centre.
    struct FSpot
    {
        double X, Y, Yaw;
    };
    constexpr FSpot KickoffSpots[] = {{-2560, 2048, -45}, {-2560, -2048, 45}, {-3840, 256, 0}, {-3840, -256, 0}, {-4608, 0, 0}};
    constexpr FSpot RespawnSpots[] = {{-4608, 2304, 0}, {-4608, 2688, 0}, {-4608, -2304, 0}, {-4608, -2688, 0}};

    FTransform SpotFor(const FSpot& Spot, bool bOrange, double MassHeight)
    {
        const double Side = bOrange ? -1.0 : 1.0;
        return APaddleCar::PlacementFor(FVector(Side * Spot.X, Side * Spot.Y, MassHeight), Spot.Yaw + (bOrange ? 180.0 : 0.0));
    }

    bool IsOutsideArena(const FVector& Location)
    {
        return Location.Z < -300.0
            || FMath::Abs(Location.X) > APaddleArena::HalfLength + APaddleArena::GoalDepth + 250.0
            || FMath::Abs(Location.Y) > APaddleArena::HalfWidth + 250.0;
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
    FPaddleControls Guest;

    void Reset()
    {
        Player = {};
        Guest = {};
    }
};

class FPaddleStepCallback : public Chaos::TSimCallbackObject<FPaddleStepInput, Chaos::FSimCallbackNoOutput,
    Chaos::ESimCallbackOptions::Presimulate | Chaos::ESimCallbackOptions::ContactModification
        | Chaos::ESimCallbackOptions::PostSolve | Chaos::ESimCallbackOptions::RunOnFrozenGameThread>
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
            Latest.Guest = Input->Guest;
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

    // Each step, after the solve and before positions are final: velocity caches and limits.
    void OnPostSolve_Internal() override
    {
        if (APaddleGameMode* Game = Mode.Get())
        {
            Game->FinishStep(GetDeltaTime_Internal());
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
    if (bLan)
    {
        if (auto* Online = UPaddleOnline::Get(GetWorld())) Online->Arrived();
        UE_LOG(LogPaddleGame, Display, TEXT("LAN waiting for opponent"));
        return;
    }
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
    if (bLan && IsValid(RivalCar)) Input->Guest = RivalCar->RemoteInput();
}

void APaddleGameMode::RunStep(double DeltaTime, const FPaddleStepInput& Input)
{
    APaddleBall* StepBall = IsValid(Ball) ? Ball.Get() : nullptr;
    // Always rules, demolitions, ball contacts, player, bot, then pads, so a step plays out the same way every time.
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(RivalCar) ? RivalCar.Get() : nullptr};
    if (Cars[0] && !Cars[0]->IsBotDriver()) Cars[0]->SetStepControls(Input.Player);
    if (bLan && Cars[1]) Cars[1]->SetStepControls(Input.Guest);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->ApplyPendingMove();
    }
    if (StepBall) StepBall->ApplyPendingMove();
    StepScript(Cars[0], Cars[1], StepBall);
    // The rules judge the state the last step left, so this step already plays by their outcome.
    if (IsDuel() && Cars[0] && Cars[1] && StepBall) StepDuel(*Cars[0], *Cars[1], *StepBall);
    else
    {
        ++RuleSteps;
        // Outside a duel a demolished car still comes back after the respawn delay.
        for (APaddleCar* Car : Cars)
        {
            if (Car && Car->IsOut()) StepRespawn(*Car);
        }
    }
    const bool bCanDrive = CanDrive();
    const bool bKickoff = Phase == EDuelPhase::Kickoff;
    const double RuleTime = RuleSteps * PaddlePhysics::StepSeconds;
    const FPaddleBodies Bodies{{Cars[0], Cars[1]}, StepBall};
    if (bLan && Bodies.Ready())
    {
        if (auto* Lan = GetGameState<APaddleLanState>())
            Lan->CaptureStep(Bodies, Input.Player, Input.Guest.Sequence);
    }
    Bodies.Drive(DeltaTime, RuleTime, Court, bCanDrive, bKickoff);
    if (IsValid(Arena) && bCanDrive) Arena->StepBoostPads(RuleTime, Cars);
}

void APaddleGameMode::ModifyContacts(Chaos::FCollisionContactModifier& Modifier)
{
    const FPaddleBodies Bodies{{GetPlayerCar(), IsValid(RivalCar) ? RivalCar.Get() : nullptr}, IsValid(Ball) ? Ball.Get() : nullptr};
    if (const APaddleCar* Victim = Bodies.Contacts(Modifier, CanDrive(), true))
        AddEvent(Victim == RivalCar.Get() ? TEXT("bot demolished") : TEXT("player demolished"));
}

bool APaddleGameMode::IsBallScored(const FVector& Location, double GoalBase)
{
    // Keep the standard scoring plane. On the raised map also require the centre inside the pocket.
    if (FMath::Abs(Location.X) <= APaddleArena::GoalLine + APaddleBall::Radius) return false;
    if (GoalBase == 0.) return true;
    constexpr double Radius = PaddleCourtGeometry::GoalShoulderRadius;
    constexpr double HalfHeight = APaddleArena::GoalHeight * .5;
    const double Y = FMath::Max(0., FMath::Abs(Location.Y) - (APaddleArena::GoalHalfWidth - Radius));
    const double Z = FMath::Max(0., FMath::Abs(Location.Z - GoalBase - HalfHeight) - (HalfHeight - Radius));
    return Y * Y + Z * Z < Radius * Radius;
}

FTransform APaddleGameMode::KickoffPlacement(int32 Index, bool bOrange)
{
    return SpotFor(KickoffSpots[Index], bOrange, APaddleCar::RestMassHeight);
}

FTransform APaddleGameMode::RespawnPlacement(int32 Index, bool bOrange)
{
    return SpotFor(RespawnSpots[Index], bOrange, APaddleCar::RespawnMassHeight);
}

void APaddleGameMode::RunScript(const TSharedRef<FPaddleScript>& Script)
{
    FScopeLock Lock(&ScriptLock);
    PendingScript = Script;
}

APaddleCar* APaddleGameMode::SpawnRival(const FTransform& Start)
{
    if (!IsValid(RivalCar))
    {
        RivalCar = GetWorld()->SpawnActorDeferred<APaddleCar>(APaddleCar::StaticClass(), FTransform::Identity,
            nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!RivalCar) return nullptr;
        RivalCar->SetRival();
        RivalCar->SetBotDriver();
        RivalCar->FinishSpawning(Start);
    }
    else
    {
        RivalCar->ResetTo(Start);
    }
    return RivalCar.Get();
}

void APaddleGameMode::StepScript(APaddleCar* Car, APaddleCar* Rival, APaddleBall* StepBall)
{
    {
        FScopeLock Lock(&ScriptLock);
        if (PendingScript)
        {
            ActiveScript = MoveTemp(PendingScript);
            PendingScript.Reset();
        }
    }
    FPaddleScript* Script = ActiveScript.Get();
    if (!Script || !Car || !StepBall) return;
    if (Script->Step >= 0)
    {
        // The state the last step left, after its solve and its velocity caches.
        FPaddleTraceRow& Row = Script->Trace.AddDefaulted_GetRef();
        Row.Step = Script->Step;
        Row.Car = Car->Snapshot();
        if (Rival) Row.Rival = Rival->Snapshot();
        if (const PaddlePhysics::FBody* Body = StepBall->GetStepBody())
        {
            Row.BallPosition = Body->X();
            Row.BallVelocity = Body->V();
            Row.BallSpin = Body->W();
        }
        if (IsValid(Arena))
        {
            for (int32 Index = 0; Index < Arena->NumBoostPads(); ++Index) Row.AvailablePads += Arena->IsPadAvailable(Index);
        }
        if (++Script->Step >= Script->Steps)
        {
            Car->EndScript();
            if (Rival) Rival->EndScript();
            ActiveScript.Reset();
            Script->bDone = true;
            return;
        }
    }
    else
    {
        if (Script->Setup) Script->Setup(*this, *Car, Rival, *StepBall);
        Script->Step = 0;
    }
    if (Script->Act) Script->Act(Script->Step, *this, *Car, Rival, *StepBall);
    const FPaddleTraceRow* Last = Script->Trace.IsEmpty() ? nullptr : &Script->Trace.Last();
    Car->SetScriptedControls(Script->Player ? Script->Player(Script->Step, Last) : FPaddleControls());
    if (Rival) Rival->SetScriptedControls(Script->Rival ? Script->Rival(Script->Step, Last) : FPaddleControls());
}

void APaddleGameMode::FinishStep(double DeltaTime)
{
    const FPaddleBodies Bodies{{GetPlayerCar(), IsValid(RivalCar) ? RivalCar.Get() : nullptr}, IsValid(Ball) ? Ball.Get() : nullptr};
    Bodies.Finish(DeltaTime);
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

    StepRespawn(Car);
    StepRespawn(Rival);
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
    if (IsBallScored(Location, Arena->GoalBase()))
    {
        bBlueScored = Location.X > 0;
        if (bBlueScored) ++BlueGoals;
        else ++OrangeGoals;
        Car.PlayGoal();
        Phase = EDuelPhase::Goal;
        bReshuffleAfterGoal = Arena->GetMap() == EPaddleMap::Reshuffle;
        PhaseSteps = PaddlePhysics::StepsFor(1.75);
        AddEvent(FString::Printf(TEXT("goal %s %d-%d at %s"), bBlueScored ? TEXT("player") : TEXT("bot"),
            BlueGoals, OrangeGoals, *Location.ToCompactString()));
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
    bLan = UGameplayStatics::HasOption(Options, TEXT("listen"));
    if (bLan)
    {
        GameStateClass = APaddleLanState::StaticClass();
        bPauseable = false;
    }
    Super::InitGame(MapName, Options, ErrorMessage);
    if (bLan && GameSession) GameSession->MaxPlayers = 2;

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    EPaddleMap Map = EPaddleMap::Standard;
    if (!bLan && FParse::Param(FCommandLine::Get(), TEXT("RaisedGoals"))) Map = EPaddleMap::RaisedGoals;
    if (!bLan && FParse::Param(FCommandLine::Get(), TEXT("Reshuffle"))) Map = EPaddleMap::Reshuffle;
    Arena = APaddleArena::Spawn(*GetWorld(), Map, Map == EPaddleMap::Reshuffle ? FMath::Rand() : 0);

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
            Startup.MigrateCamera();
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

bool APaddleGameMode::CycleMap(int32 Direction)
{
    if (bLan || IsDuel() || !GetWorld()->IsPaused() || !Arena || !Style) return false;
    const auto Map = PaddleMap::Cycle(Arena->GetMap(), Direction);
    return SetCourt(Map, Map == EPaddleMap::Reshuffle ? FMath::Rand() : 0, Arena->GetParkSettings(), Style->GetStyle(), Style->GetDetail());
}

void APaddleGameMode::SetParkSettings(const FPaddleParkSettings& Settings)
{
    if (!IsDuel() && (bLan || GetWorld()->IsPaused()) && Arena)
        Arena->RefreshObstacles(Arena->GetLayoutSeed(), Court, Settings);
}

bool APaddleGameMode::SetCourt(EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Settings, EPaddleVisualStyle Wanted, const FPaddleGraphicsDetail& Detail)
{
    // Only the offline menu or the pre-match lobby may replace static collision.
    if (IsDuel() || (!bLan && !GetWorld()->IsPaused())) return false;
    return APaddleArena::ApplyLayout(Arena, Court, Map, Seed, Settings, [&](APaddleArena* Next)
    {
        return APaddleCourtStyle::Swap(Wanted, Detail, Next, Style, PlayerCar, RivalCar, Ball);
    });
}

bool APaddleGameMode::SetVisualStyle(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail)
{
    return APaddleCourtStyle::Swap(NewStyle, Detail, Arena, Style, PlayerCar, RivalCar, Ball);
}

void APaddleGameMode::ResetBoostPads()
{
    if (IsValid(Arena)) Arena->ResetBoostPads();
    if (IsValid(Style)) Style->SyncPads();
}

void APaddleGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& Error)
{
    Super::PreLogin(Options, Address, UniqueId, Error);
    CheckReservation();
    if (!GuestSeat.Allows(Address)) Error = TEXT("Seat reserved for reconnecting player");
    auto* Online = UPaddleOnline::Get(GetWorld());
    if (bLan && (UGameplayStatics::HasOption(OptionsString, TEXT("PrivateMatch")) || (Online && Online->IsPrivate()))
        && (!Online || !Online->Accepts(Address)))
        Error = TEXT("Join this private match with its current code");
    if (bLan && Online && Online->IsClosing()) Error = TEXT("Host is closing the match");
    if (bLan && (GuestController.IsValid() || UGameplayStatics::HasOption(Options, TEXT("SpectatorOnly"))))
        Error = TEXT("LAN duel is full or does not allow spectators");
}

void APaddleGameMode::RestartPlayer(AController* NewPlayer)
{
    const bool bGuest = bLan && !NewPlayer->IsLocalController();
    if (bGuest && GuestController.IsValid()) return;
    RestartPlayerAtTransform(NewPlayer, bGuest ? KickoffPlacement(4, true) : CarStart);
    APaddleCar* Car = Cast<APaddleCar>(NewPlayer->GetPawn());
    if (!Car) return;
    if (bGuest)
    {
        auto* Link = NewPlayer->GetNetConnection();
        GuestSeat.Arrive(Link ? Link->LowLevelGetRemoteAddress() : FString());
        GuestController = NewPlayer;
        RivalCar = Car;
        Car->SetRival();
        if (Style) Style->SkinCar(*Car, true);
    }
    else PlayerCar = Car;
    if (bLan)
    {
        if (auto* State = GetGameState<APaddleLanState>())
        {
            if (!bGuest && Style) State->Lobby.Arena = static_cast<uint8>(Style->GetStyle());
            State->Lobby.Connect(bGuest ? 1 : 0);
            if (bGuest && State->Lobby.bResuming)
            {
                State->ReservedSeconds = 0;
                State->Lobby.Players[1].Name = GuestSeat.Name;
            }
        }
    }
}

void APaddleGameMode::LobbyAction(APlayerController* Sender, EPaddleLobbyAction Action, uint32 Revision, const FString& Text)
{
    auto* State = GetGameState<APaddleLanState>();
    if (!bLan || !State || !Sender || !Sender->GetPawn()) return;
    const bool bGuest = GuestController.Get() == Sender;
    if (Sender->GetPawn() != (bGuest ? RivalCar.Get() : PlayerCar.Get())) return;
    if (Phase == EDuelPhase::Finished && Action == EPaddleLobbyAction::Return && Revision == State->Lobby.Revision)
    {
        LanReady(Sender, false);
        return;
    }
    if (IsDuel()) return;
    if (Action == EPaddleLobbyAction::Release)
    {
        if (!bGuest && GuestSeat.Waiting() && Revision == State->Lobby.Revision) ReleaseSeat(*State);
        return;
    }
    if (!State->Lobby.Apply(bGuest ? 1 : 0, Action, Revision, Text)) return;
    State->ForceNetUpdate();
    if (State->Lobby.CanStart() && IsValid(PlayerCar) && IsValid(RivalCar))
    {
        State->RematchVotes = State->LobbyVotes = 0;
        if (State->Lobby.bResuming)
        {
            State->Lobby.bResuming = false;
            // A disconnect ends a last-ball attempt. Resolve a regulation tie
            // before restarting so a kickoff cannot add time at zero.
            if (!bOvertime && Clock <= 0.) EndRegulation();
            else RequestKickoff();
        }
        else StartDuel();
        State->Score.Capture(*this);
        UE_LOG(LogPaddleGame, Display, TEXT("Both drivers ready, starting %d minute match"), State->Lobby.Minutes);
    }
}

void APaddleGameMode::LanReady(APlayerController* Sender, bool bRematch)
{
    auto* State = GetGameState<APaddleLanState>();
    if (!State || !Sender || Phase != EDuelPhase::Finished || !IsValid(RivalCar) || !IsValid(PlayerCar)) return;
    const bool bGuest = GuestController.Get() == Sender;
    if (Sender->GetPawn() != (bGuest ? RivalCar.Get() : PlayerCar.Get())) return;

    // Keep the result visible until both players have responded. A rematch needs unanimity.
    const uint8 Seat = bGuest ? 2 : 1;
    State->RematchVotes &= ~Seat;
    State->LobbyVotes &= ~Seat;
    (bRematch ? State->RematchVotes : State->LobbyVotes) |= Seat;
    State->ForceNetUpdate();
    if ((State->RematchVotes | State->LobbyVotes) != 3) return;
    const bool bRestart = State->RematchVotes == 3;
    State->RematchVotes = State->LobbyVotes = 0;
    if (bRestart)
    {
        StartDuel();
        UE_LOG(LogPaddleGame, Display, TEXT("LAN duel started"));
    }
    else
    {
        Phase = EDuelPhase::Training;
        State->Lobby.ResetReady();
        BlueGoals = OrangeGoals = 0;
        bOvertime = false;
        Clock = State->Lobby.Minutes * 60.;
    }
    State->Score.Capture(*this);
}

void APaddleGameMode::GuestLeaving(APlayerController* Sender)
{
    if (Sender && Sender == GuestController.Get()) GuestSeat = {};
}

void APaddleGameMode::ReleaseSeat(APaddleLanState& State)
{
    GuestSeat = {};
    State.ReservedSeconds = 0;
    State.Lobby.bResuming = false;
    State.Lobby.ResetReady();
    BlueGoals = OrangeGoals = 0;
    bOvertime = false;
    Clock = State.Lobby.Minutes * 60.;
    State.Score.Capture(*this);
    State.ForceNetUpdate();
}

void APaddleGameMode::CheckReservation()
{
    if (!GuestSeat.Waiting()) return;
    if (auto* State = GetGameState<APaddleLanState>())
    {
        State->ReservedSeconds = GuestSeat.SecondsLeft(FPlatformTime::Seconds());
        if (!State->ReservedSeconds) ReleaseSeat(*State);
    }
}

void APaddleGameMode::Logout(AController* Exiting)
{
    if (bLan && Exiting == GuestController.Get() && !GetWorld()->bIsTearingDown)
    {
        GuestController.Reset();
        RivalCar = nullptr;
        // A winning goal in overtime or at zero is already final, even
        // during the celebration. Never resume it as another regulation goal.
        const bool bLive = IsDuel() && Phase != EDuelPhase::Finished &&
            !((bOvertime || Clock <= 0.) && BlueGoals != OrangeGoals);
        Phase = EDuelPhase::Training;
        bKickoffPending = false;
        PhaseSteps = 0;
        if (auto* State = GetGameState<APaddleLanState>())
        {
            State->RematchVotes = State->LobbyVotes = 0;
            // Logout can run before the next Publish. Never reskin the departing pawn.
            State->GuestCar = nullptr;
            State->Lobby.bResuming = (bLive || State->Lobby.bResuming) && State->Lobby.Players.IsValidIndex(1) &&
                GuestSeat.Hold(State->Lobby.Players[1].Name, FPlatformTime::Seconds());
            State->Lobby.DisconnectGuest();
            if (State->Lobby.bResuming)
            {
                State->ReservedSeconds = FPaddleGuestSeat::GraceSeconds;
                State->Score.Capture(*this);
                State->ForceNetUpdate();
            }
            else ReleaseSeat(*State);
        }
        if (IsValid(PlayerCar) && IsValid(Arena) && IsValid(Ball)) ResetPractice(*PlayerCar);
        UE_LOG(LogPaddleGame, Display, TEXT("LAN opponent left, waiting for opponent"));
    }
    Super::Logout(Exiting);
}

APaddleCar* APaddleGameMode::GetPlayerCar() const
{
    return IsValid(PlayerCar) ? PlayerCar.Get() : nullptr;
}

double APaddleGameMode::GetPhaseTime() const
{
    return PhaseSteps * PaddlePhysics::StepSeconds;
}

void APaddleGameMode::StartDuel()
{
    APaddleCar* Car = GetPlayerCar();
    if (!Car || (IsDuel() && Phase != EDuelPhase::Finished)) return;
    if (!IsValid(RivalCar))
    {
        if (bLan || !SpawnRival(APaddleCar::PlacementFor(FVector(1400, 0, APaddleCar::RestMassHeight), 180.0))) return;
    }
    const auto* State = GetGameState<APaddleLanState>();
    Clock = State ? State->Lobby.Minutes * 60. : 300.;
    bOvertime = false;
    BlueGoals = OrangeGoals = 0;
    GoalAnnouncementUntil = 0;
    Trace = {.bKeepStates = Trace.bKeepStates};
    MatchRandom.Initialize(MatchSeed);
    RequestKickoff();
}

void APaddleGameMode::ReturnToTraining()
{
    if (bLan) return;
    GoalAnnouncementUntil = 0;
    Phase = EDuelPhase::Training;
    bKickoffPending = false;
    if (RivalCar)
    {
        RivalCar->Destroy();
        RivalCar = nullptr;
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
    // A random one of the reference's five spots, the orange car on the mirrored spot.
    const FSpot& Spot = KickoffSpots[MatchRandom.RandRange(0, UE_ARRAY_COUNT(KickoffSpots) - 1)];
    Car.PlaceInStep(SpotFor(Spot, Car.IsOrange(), APaddleCar::RestMassHeight));
    Rival.PlaceInStep(SpotFor(Spot, Rival.IsOrange(), APaddleCar::RestMassHeight));
    StepBall.ResetInStep(BallStart);
    if (IsValid(Arena)) Arena->ResetBoostPads();
    bKickoffPending = false;
    if (auto* Lan = GetGameState<APaddleLanState>()) Lan->NextRound();
    // Every match-long rule restarts here, so from this step the match goes on the same way every time.
    RuleSteps = 0;
    LastBallVz = 0.0;
    AddEvent(FString::Printf(TEXT("kickoff %d-%d%s%s"), BlueGoals, OrangeGoals,
        bOvertime ? TEXT(" overtime") : TEXT(""), Phase == EDuelPhase::Finished ? TEXT(" final") : TEXT("")));
}

void APaddleGameMode::EndRegulation()
{
    RequestKickoff();
    if (BlueGoals == OrangeGoals)
    {
        bOvertime = true;
        Clock = 0;
        AddEvent(TEXT("overtime"));
    }
    else
    {
        Phase = EDuelPhase::Finished;
        AddEvent(FString::Printf(TEXT("final %d-%d"), BlueGoals, OrangeGoals));
    }
}

void APaddleGameMode::StepRespawn(APaddleCar& Car)
{
    if (Car.IsOut())
    {
        if (!Car.StepRespawnWait())
        {
            // Predict the player's draw on the physics step, leaving the seeded match stream untouched.
            // Simultaneous respawns resolve player first, then bot.
            if (!Car.IsBotDriver())
            {
                const bool bOrange = Car.IsOrange();
                const bool bSecond = &Car == RivalCar.Get();
                const APaddleCar* Other = bSecond ? GetPlayerCar() : RivalCar.Get();
                FRandomStream Preview = MatchRandom;
                // The host is stepped first, regardless of team.
                if (Other && Other->IsOut() && (bSecond ? Other->GetRespawnDelay() <= Car.GetRespawnDelay()
                    : Other->GetRespawnDelay() < Car.GetRespawnDelay()))
                    Preview.RandRange(0, RespawnCount - 1);
                Car.SetRespawnPreview(RespawnPlacement(Preview.RandRange(0, RespawnCount - 1), bOrange).GetLocation());
            }
            return;
        }
    }
    else
    {
        // A car can only leave the court by mistake, but if it does it comes straight back.
        const PaddlePhysics::FBody* Body = Car.GetStepBody();
        if (!Body || !IsOutsideArena(Body->X())) return;
    }

    // A random one of the reference's four spots by the car's own goal, dropped from a little above rest height.
    const bool bOrange = Car.IsOrange();
    const FTransform Spawn = SpotFor(RespawnSpots[MatchRandom.RandRange(0, UE_ARRAY_COUNT(RespawnSpots) - 1)], bOrange,
        APaddleCar::RespawnMassHeight);
    const FVector P = Spawn.GetLocation();
    Car.PlaceInStep(Spawn);
    AddEvent(FString::Printf(TEXT("%s respawned at %s"), &Car == RivalCar.Get() ? TEXT("bot") : TEXT("player"), *P.ToCompactString()));
}

void APaddleGameMode::RegeneratePark()
{
    if (Arena->GetMap() != EPaddleMap::Reshuffle) return;
    const uint32 Seed = Arena->GetLayoutSeed() + 1;
    Arena->RefreshObstacles(Seed, Court, Arena->GetParkSettings());
    if (auto* State = GetGameState<APaddleLanState>())
    {
        State->Lobby.LayoutSeed = Seed;
        State->ForceNetUpdate();
    }
}

void APaddleGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    CheckReservation();

    // Rebuild on the game thread after the fixed step has moved all three bodies
    // off the old park and before the countdown can finish.
    if (bReshuffleAfterGoal && Phase != EDuelPhase::Goal && !bKickoffPending)
    {
        bReshuffleAfterGoal = false;
        RegeneratePark();
    }

    APaddleCar* Car = GetPlayerCar();
    if (bLan)
    {
        if (auto* State = GetGameState<APaddleLanState>()) State->Publish(*this, Car, RivalCar);
        return;
    }
    // The match rules run inside the physics step (StepDuel).
    if (IsDuel()) return;
    // Just after a reset the shown positions can still be at the old spots, so skip those checks briefly.
    const bool bBallReady = IsValid(Ball) && !Ball->IsSettling();
    if (bBallReady && IsBallScored(Ball->GetActorLocation(), Arena->GoalBase()))
    {
        ++GoalsScored;
        RegeneratePark();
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

float APaddleGameMode::GoalAnnouncementOpacity() const
{
    return FMath::Clamp((GoalAnnouncementUntil - GetWorld()->GetTimeSeconds()) / .35, 0., 1.);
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

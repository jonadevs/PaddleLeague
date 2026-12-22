#include "PaddleGameMode.h"
#include "PaddleTeam.h"
#include "PaddleCinema.h"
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
}

bool APaddleGameMode::IsOutsideArena(const FVector& Location)
{
    return Location.Z < -300.0
        || FMath::Abs(Location.X) > APaddleArena::HalfLength + APaddleArena::GoalDepth + 250.0
        || FMath::Abs(Location.Y) > APaddleArena::HalfWidth + 250.0;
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
    FPaddleControls Inputs[4];

    void Reset()
    {
        for (auto& Input : Inputs) Input = {};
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
            for (int32 I = 0; I < UE_ARRAY_COUNT(Latest.Inputs); ++I)
                Latest.Inputs[I] = Input->Inputs[I];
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
        if (GetNetMode() == NM_ListenServer)
            if (auto* Online = UPaddleOnline::Get(GetWorld())) Online->Arrived();
        UE_LOG(LogPaddleGame, Display, TEXT("LAN waiting for opponent"));
        return;
    }
    const TCHAR* Args = FCommandLine::Get();
    if (FParse::Param(Args, TEXT("CinemaDuel")))
    {
        StartDuel();
        UE_LOG(LogPaddleGame, Display, TEXT("Cinema duel on %s, %.2f seconds to kickoff"),
            Style ? PaddleStyle::GetName(Style->GetStyle()) : TEXT("unknown"), GetPhaseTime());
        return;
    }
    if (FParse::Param(Args, TEXT("Training")) || FParse::Param(Args, TEXT("StyleScreens"))
        || FParse::Param(Args, TEXT("StyleFrames")) || FCString::Stristr(Args, TEXT("Automation RunTests"))) return;
    if (auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController()))
    {
        if (!Player->IsLocalController()) return;
        Player->ShowHome();
        if (FParse::Param(Args, TEXT("Championship"))) Player->ShowChampionship();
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
    Input->Inputs[0] = Player;
    if (bLan)
        for (int32 I = 1; I < UE_ARRAY_COUNT(Drivers); ++I)
            if (IsValid(Drivers[I])) Input->Inputs[I] = Drivers[I]->RemoteInput();
}

FPaddleBodies APaddleGameMode::MatchBodies() const
{
    FPaddleBodies Bodies{};
    Bodies.Ball = IsValid(Ball) ? Ball.Get() : nullptr;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Drivers); ++I)
        if (IsValid(Drivers[I])) Bodies.Cars[I] = Drivers[I].Get();
    return Bodies;
}

void APaddleGameMode::RunStep(double DeltaTime, const FPaddleStepInput& Input)
{
    auto Bodies = MatchBodies();
    const auto& Cars = Bodies.Cars;
    APaddleBall* StepBall = Bodies.Ball;
    const bool bWarmup = IsWarmup();
    // Seats fill one at a time. A car whose body is still being made joins on a later step.
    if (bWarmup) Bodies.DropUnready();
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
        if (Cars[I] && !Cars[I]->IsBotDriver() && (bLan || I == 0))
            Cars[I]->SetStepControls(Input.Inputs[I]);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->ApplyPendingMove();
    }
    if (StepBall) StepBall->ApplyPendingMove();
    StepScript(Cars[0], Cars[1], StepBall);
    // The rules judge the state the last step left, so this step already plays by their outcome.
    if (IsDuel() && Cars[0] && Cars[1] && StepBall) StepDuel(*Cars[0], *Cars[1], *StepBall);
    else if (bWarmup)
    {
        ++RuleSteps;
        StepWarmup(Bodies);
    }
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
    if (bLan && (bWarmup ? Bodies.Ball != nullptr : Bodies.Ready()))
    {
        if (auto* Lan = GetGameState<APaddleLanState>())
            Lan->CaptureStep(Bodies, Input.Inputs);
    }
    // Bots stay parked in the warm-up, so the players share the ball. So does the car of anyone in the lobby panel.
    Bodies.Drive(DeltaTime, RuleTime, Court, bCanDrive, bKickoff, bWarmup ? uint8(~WarmupDrivers) : 0);
    // Drivers can celebrate without taking pads or triggering new demolitions.
    if (IsValid(Arena) && IsLivePlay()) Arena->StepBoostPads(RuleSteps, Cars);
}

void APaddleGameMode::ModifyContacts(Chaos::FCollisionContactModifier& Modifier)
{
    const auto Bodies = MatchBodies();
    if (const APaddleCar* Victim = Bodies.Contacts(Modifier, IsLivePlay(), true))
        AddEvent(Victim == Drivers[1].Get() ? TEXT("bot demolished") : TEXT("player demolished"));
}

bool APaddleGameMode::IsBallScored(const FVector& Location, EPaddleMap Map)
{
    // Keep the standard scoring plane. Check the actual opening on maps with displaced goals.
    if (FMath::Abs(Location.X) <= APaddleArena::GoalLine + APaddleBall::Radius) return false;
    if (Map != EPaddleMap::RaisedGoals && Map != EPaddleMap::SplitGoals) return true;
    const auto Goal = APaddleArena::GoalAt(Map, Location.Y);
    if (Location.Z < Goal.Base) return false;
    constexpr double Radius = PaddleCourtGeometry::GoalShoulderRadius;
    constexpr double HalfHeight = APaddleArena::GoalHeight * .5;
    const double Y = FMath::Max(0., FMath::Abs(Location.Y - Goal.CenterY) - (Goal.HalfWidth - Radius));
    // Only raised goals have rounded bottom corners. Ground posts run straight to the turf.
    const double AboveMiddle = Location.Z - Goal.Base - HalfHeight;
    const double Z = FMath::Max(0., (Goal.Base > 0. ? FMath::Abs(AboveMiddle) : AboveMiddle) - (HalfHeight - Radius));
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
    {
        FScopeLock Lock(&ScriptLock);
        PendingScript = Script;
    }
    // Scripts measure normal boost. A car that had unlimited boost keeps its full tank until the script places it.
    ApplyBoostRule();
}

APaddleCar* APaddleGameMode::SpawnRival(const FTransform& Start, int32 Seat)
{
    auto& Rival = Drivers[Seat];
    if (!IsValid(Rival))
    {
        Rival = GetWorld()->SpawnActorDeferred<APaddleCar>(APaddleCar::StaticClass(), FTransform::Identity,
            nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Rival) return nullptr;
        Rival->SetRival();
        Rival->SetBotDriver();
        Rival->FinishSpawning(Start);
    }
    else
    {
        Rival->ResetTo(Start);
    }
    return Rival.Get();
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
    const auto Bodies = MatchBodies();
    Bodies.Finish(DeltaTime);
    if ((Phase != EDuelPhase::Kickoff && Phase != EDuelPhase::Playing) || !Bodies.Ball || !Arena) return;
    const auto& StepBall = *Bodies.Ball;
    const int32 Seat = StepBall.ContactSeat;
    if (Seat == INDEX_NONE || !Bodies.Cars[Seat]) return;
    const auto* Body = StepBall.GetStepBody();
    if (!Body || FVector::DistSquared(StepBall.IncomingVelocity, FVector(Body->V())) < FMath::Square(30.)) return;
    MatchTracker.Touch(Seat, Bodies.Cars[Seat]->IsOrange(), RuleSteps * PaddlePhysics::StepSeconds,
        Arena->GetMap(), Body->X(), StepBall.IncomingVelocity, Body->V());
}

void APaddleGameMode::StepDuel(APaddleCar& Car, APaddleCar& Rival, APaddleBall& StepBall)
{
    if (bKickoffPending)
    {
        // A body that a game-thread reset is still moving (a new bot, a test) joins once it has arrived.
        if (!MatchBodies().Ready()) return;
        PlaceKickoff(StepBall);
    }
    ++RuleSteps;
    RecordStep(Car, Rival, StepBall);
    if (Phase == EDuelPhase::Finished) return;
    if (Phase == EDuelPhase::Countdown || Phase == EDuelPhase::Goal || Phase == EDuelPhase::Replay)
    {
        if (--PhaseSteps > 0) return;
        if (Phase == EDuelPhase::Countdown)
        {
            Phase = EDuelPhase::Kickoff;
            LiveStart = RuleSteps;
        }
        else if (Phase == EDuelPhase::Goal && Replay.Length > 0)
        {
            Phase = EDuelPhase::Replay;
            PhaseSteps = Replay.Duration();
        }
        else if (bOvertime || Clock <= 0)
        {
            EndRegulation();
        }
        else RequestKickoff();
        return;
    }

    for (auto& Driver : Drivers)
        if (IsValid(Driver)) StepRespawn(*Driver);
    if (Phase == EDuelPhase::Kickoff)
    {
        if (!StepBall.HasKickoffTouch())
        {
            // Give the designated driver time to launch before an idle player's bot takes over.
            if (Drivers[2] && RuleSteps - LiveStart == PaddlePhysics::StepsFor(.75))
            {
                for (int32 I = 0; I < UE_ARRAY_COUNT(Drivers); ++I)
                {
                    const auto* Lead = Drivers[I].Get();
                    if (!(KickoffLeads & (1 << I)) || !IsValid(Lead) || Lead->IsBotDriver() ||
                        !Lead->GetStepBody() || Lead->GetStepBody()->V().SizeSquared2D() >= 80.*80.) continue;
                    for (int32 J = 0; J < UE_ARRAY_COUNT(Drivers); ++J)
                        if (IsValid(Drivers[J]) && Drivers[J]->IsBotDriver() && Drivers[J]->IsOrange() == Lead->IsOrange())
                            AssignKickoff(J);
                }
            }
            return;
        }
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
    if (IsBallScored(Location, Arena->GetMap()))
    {
        GoalCrossing = Location;
        bBlueScored = Location.X > 0;
        MatchTracker.Goal(bBlueScored, RuleSteps * PaddlePhysics::StepSeconds, FVector(Body->V()).Size());
        if (bBlueScored) ++BlueGoals;
        else ++OrangeGoals;
        Car.PlayGoal();
        Phase = EDuelPhase::Goal;
        bReshuffleAfterGoal = Arena->GetMap() == EPaddleMap::Reshuffle;
        PhaseSteps = PaddlePhysics::StepsFor(GoalSeconds);
        const auto* Lan = GetGameState<APaddleLanState>();
        if (!Lan || Lan->Lobby.bReplays)
        {
            // CaptureStep stamps this same crossing immediately after the rules run.
            const uint32 End = Lan ? Lan->LatestFrame().Step + 1 : ReplayStep();
            const double Touch = MatchTracker.LastTouchTime();
            Replay.Begin(End, int32(RuleSteps - LiveStart), Touch < 0. ? 0 :
                int32(RuleSteps) - PaddlePhysics::StepsFor(Touch));
        }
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
    // Team practice reuses the lobby and match rules without opening a listen socket.
    bLan = UGameplayStatics::HasOption(Options, TEXT("listen")) || UGameplayStatics::HasOption(Options, TEXT("TeamPractice"));
    if (bLan)
    {
        GameStateClass = APaddleLanState::StaticClass();
        bPauseable = false;
    }
    Super::InitGame(MapName, Options, ErrorMessage);
    if (bLan && GameSession) GameSession->MaxPlayers = UE_ARRAY_COUNT(Drivers);

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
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
    EPaddleMap Map = bLan ? EPaddleMap::Standard : Startup.OfflineMap;
    if (!bLan && FParse::Param(FCommandLine::Get(), TEXT("RaisedGoals"))) Map = EPaddleMap::RaisedGoals;
    if (!bLan && FParse::Param(FCommandLine::Get(), TEXT("SplitGoals"))) Map = EPaddleMap::SplitGoals;
    if (!bLan && FParse::Param(FCommandLine::Get(), TEXT("Reshuffle"))) Map = EPaddleMap::Reshuffle;
    Arena = APaddleArena::Spawn(*GetWorld(), Map, Map == EPaddleMap::Reshuffle ? FMath::Rand() : 0);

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
        return APaddleCourtStyle::Swap(Wanted, Detail, Next, Style, Drivers[0], Drivers[1], Ball);
    });
}

bool APaddleGameMode::SetVisualStyle(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail)
{
    return APaddleCourtStyle::Swap(NewStyle, Detail, Arena, Style, Drivers[0], Drivers[1], Ball);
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
    auto* Online = UPaddleOnline::Get(GetWorld());
    if (bLan && (UGameplayStatics::HasOption(OptionsString, TEXT("PrivateMatch")) || (Online && Online->IsPrivate()))
        && (!Online || !Online->Accepts(Address)))
        Error = TEXT("Join this private match with its current code");
    if (bLan && Online && Online->IsClosing()) Error = TEXT("Host is closing the match");
    if (bLan && Error.IsEmpty() && (AvailableSeat(Address) == INDEX_NONE || UGameplayStatics::HasOption(Options, TEXT("SpectatorOnly"))))
    {
        const auto* State = GetGameState<APaddleLanState>();
        Error = State && State->Lobby.bResuming ? TEXT("Seat reserved for reconnecting player") : TEXT("Match is full");
    }
}

int32 APaddleGameMode::AvailableSeat(const FString& Address) const
{
    const auto* State = GetGameState<APaddleLanState>();
    if (!State || IsDuel()) return INDEX_NONE;
    for (int32 I = 1; I < State->Lobby.Capacity(); ++I)
    {
        if (Controllers[I].IsValid() || State->Lobby.Occupied(I)) continue;
        if (!State->Lobby.bResuming || (GuestSeats[I].Waiting() && GuestSeats[I].Allows(Address))) return I;
    }
    return INDEX_NONE;
}

int32 APaddleGameMode::SeatFor(const AController* Player) const
{
    if (Player)
        for (int32 I = 0; I < UE_ARRAY_COUNT(Controllers); ++I)
            if (Controllers[I].Get() == Player) return I;
    return INDEX_NONE;
}

void APaddleGameMode::RestartPlayer(AController* NewPlayer)
{
    const bool bGuest = bLan && !NewPlayer->IsLocalController();
    auto* Link = bGuest ? NewPlayer->GetNetConnection() : nullptr;
    const FString Address = Link ? Link->LowLevelGetRemoteAddress() : FString();
    const int32 Seat = bGuest ? AvailableSeat(Address) : 0;
    if (Seat == INDEX_NONE)
    {
        // Two connections may have passed PreLogin for the last vacancy.
        if (GameSession) GameSession->KickPlayer(Cast<APlayerController>(NewPlayer), FText::FromString(TEXT("Match is full")));
        return;
    }
    RestartPlayerAtTransform(NewPlayer, bGuest ? KickoffPlacement(Seat == 1 ? 4 : 0, Seat % 2 != 0) : CarStart);
    APaddleCar* Car = Cast<APaddleCar>(NewPlayer->GetPawn());
    if (!Car) return;
    Drivers[Seat] = Car;
    if (!bLan) return;
    Controllers[Seat] = NewPlayer;
    PlaceWarmup(Seat);
    if (bGuest)
    {
        Arriving |= 1 << Seat;
        GuestSeats[Seat].Arrive(Address);
        Car->SetRival();
    }
    if (auto* State = GetGameState<APaddleLanState>())
    {
        State->Cars[Seat] = Car;
        if (!bGuest && Style) State->Lobby.Arena = static_cast<uint8>(Style->GetStyle());
        State->Lobby.Connect(Seat);
        if (bGuest && State->Lobby.bResuming)
        {
            State->Lobby.Players[Seat].Name = GuestSeats[Seat].Name;
            State->Lobby.Players[Seat].bOrange = GuestSeats[Seat].bOrange;
            CheckReservation();
        }
    }
}

bool APaddleGameMode::RemoveLobbyGuest(APlayerController* Sender, int32 Target, uint32 Revision)
{
    // Local listen-host call only. Never accept a seat number from a guest RPC.
    auto* State = GetGameState<APaddleLanState>();
    if (!bLan || !State || IsDuel() || !Sender || !Sender->IsLocalController() || SeatFor(Sender) != 0 ||
        RemovingGuest.IsValid() || !State->Lobby.CanRemove(Target, Revision)) return false;
    auto* Guest = Cast<APaddlePlayerController>(Controllers[Target].Get());
    if (!Guest || Guest->IsLocalController() || !Guest->GetNetConnection()) return false;
    RemovingGuest = Guest;
    RemoveDeadline = FPlatformTime::Seconds() + 2.;
    GuestLeaving(Guest);
    State->Lobby.Players[Target].bReady = false;
    Guest->ClientRemovedFromLobby();
    Guest->GetNetConnection()->FlushNet();
    return true;
}

void APaddleGameMode::LobbyAction(APlayerController* Sender, EPaddleLobbyAction Action, uint32 Revision,
    const FString& Text, int32 Option)
{
    auto* State = GetGameState<APaddleLanState>();
    if (!bLan || !State || !Sender || !Sender->GetPawn()) return;
    const int32 Index = SeatFor(Sender);
    if (Index == INDEX_NONE || Sender->GetPawn() != Drivers[Index].Get()) return;
    if (Action == EPaddleLobbyAction::BrowseCar || Action == EPaddleLobbyAction::EquipCar)
    {
        if (Phase != EDuelPhase::Training && Phase != EDuelPhase::Finished) return;
        if (!State->Lobby.Apply(Index, Action, Revision, Text)) return;
        State->RematchVotes &= ~(1 << Index);
        State->LobbyVotes &= ~(1 << Index);
        State->ForceNetUpdate();
        return;
    }
    if (IsDuel()) return;
    if (RemovingGuest.IsValid() && Action != EPaddleLobbyAction::Loaded) return;
    if (Action == EPaddleLobbyAction::Drive && !Warmup.IsOffered()) return;
    if (Action == EPaddleLobbyAction::Release)
    {
        if (Index == 0 && (State->ReservedSeconds > 0 || State->Lobby.bAdvancing) && Revision == State->Lobby.Revision) ReleaseSeat(*State);
        return;
    }
    if (Action == EPaddleLobbyAction::AddBot || Action == EPaddleLobbyAction::RemoveBot)
    {
        // Only publish a new roster once its corresponding pawn exists.
        FPaddleLobby Next = State->Lobby;
        if (!Next.Apply(Index, Action, Revision, Text, Option)) return;
        if (Action == EPaddleLobbyAction::AddBot)
        {
            int32 Slot = 1;
            while (State->Lobby.Occupied(Slot)) ++Slot;
            if (Controllers[Slot].IsValid() || IsValid(Drivers[Slot])) return;
            auto* Bot = SpawnRival(KickoffPlacement(Slot, Next.Players[Slot].bOrange), Slot);
            if (!Bot) return;
            State->Cars[Slot] = Bot;
            PlaceWarmup(Slot);
        }
        else
        {
            if (!IsValid(Drivers[Option]) || !Drivers[Option]->IsBotDriver()) return;
            Drivers[Option]->Destroy();
            Drivers[Option] = nullptr;
            State->Cars[Option] = nullptr;
        }
        State->Lobby = MoveTemp(Next);
    }
    else if (!State->Lobby.Apply(Index, Action, Revision, Text, Option)) return;
    if (Action == EPaddleLobbyAction::Loaded && (Arriving & (1 << Index)))
    {
        // A friend who joins while others drive goes straight onto the pitch.
        Arriving &= ~(1 << Index);
        if (Warmup.IsRunning()) State->Lobby.Apply(Index, EPaddleLobbyAction::Drive, Revision);
    }
    State->ForceNetUpdate();
    UpdateWarmup(*State);
    if (State->Lobby.CanStart() && IsValid(Drivers[0]) && IsValid(Drivers[1]))
    {
        // Out of the warm-up before anything of a match exists. The kickoff then places the cars, the ball and
        // the pads as after any goal, with the room's own boost rule already back in force.
        State->Lobby.ParkDrivers();
        Warmup = {};
        State->Warmup = {};
        State->ApplyBoostRule();
        if (IsValid(Ball)) Ball->ForgetHits();
        State->RematchVotes = State->LobbyVotes = 0;
        State->Lobby.bAdvancing = false;
        const bool bResume = State->Lobby.bResuming;
        State->Lobby.bResuming = false;
        if (bResumeResults)
        {
            bResumeResults = false;
            Phase = EDuelPhase::Finished;
        }
        else if (bResume && MatchTracker.Stats.MatchId.IsValid())
        {
            // A disconnect ends a last-ball attempt. Resolve a regulation tie
            // before restarting so a kickoff cannot add time at zero.
            if (!bOvertime && Clock <= 0.) EndRegulation();
            else RequestKickoff();
        }
        else StartDuel();
        State->Score.Capture(*this);
        UE_LOG(LogPaddleGame, Display, TEXT("All drivers ready, starting %d minute match"), State->Lobby.Minutes);
    }
}

void APaddleGameMode::UpdateSeries(APaddleLanState& State, float DeltaSeconds)
{
    auto& Series = State.Series;
    if (Series.Record(State.Lobby, State.Score))
    {
        BreakRemaining = Series.Remaining;
        State.ForceNetUpdate();
        return;
    }
    if (Series.Complete(State.Lobby.BestOf) || Series.Totals.MatchId != State.Score.Stats.MatchId) return;

    BreakRemaining = FMath::Max(0.f, BreakRemaining - DeltaSeconds);
    Series.Remaining = FMath::CeilToInt(BreakRemaining);
    if (Series.Remaining) return;
    for (const auto& Seat : State.Lobby.Players)
        if (Seat.bChoosingCar) return;
    AdvanceGame(State);
}

void APaddleGameMode::AdvanceGame(APaddleLanState& State)
{
    // Reuse the lobby load acknowledgements. Nobody drives on the previous court.
    State.RematchVotes = State.LobbyVotes = 0;
    if (State.Lobby.BestOf > 1) State.Lobby.Arena = State.Series.NextArena();
    else State.Lobby.ShuffleTeams();
    State.Series.Remaining = 0;
    Phase = EDuelPhase::Training;
    MatchTracker = {};
    BlueGoals = OrangeGoals = 0;
    bOvertime = false;
    Clock = State.Lobby.Minutes * 60.;
    State.Lobby.bAdvancing = true;
    State.Lobby.ResetReady();
    State.Score.Capture(*this);
    State.ForceNetUpdate();
}

void APaddleGameMode::LanReady(APlayerController* Sender, const FGuid& Match, bool bRematch)
{
    auto* State = GetGameState<APaddleLanState>();
    if (!State || !Sender || Phase != EDuelPhase::Finished || !IsValid(Drivers[1]) || !IsValid(Drivers[0])) return;
    const int32 Index = SeatFor(Sender);
    if (Index == INDEX_NONE || Sender->GetPawn() != Drivers[Index].Get()) return;

    if (!State->Lobby.Human(Index) || State->Lobby.Players[Index].bChoosingCar ||
        Match != MatchTracker.Stats.MatchId || (State->Lobby.BestOf > 1 && State->Series.Totals.MatchId != Match)) return;
    // Keep the result visible until all players have responded. A rematch needs unanimity.
    const uint8 Seat = 1 << Index;
    const uint8 All = State->Lobby.HumanMask();
    State->RematchVotes &= ~Seat;
    State->LobbyVotes &= ~Seat;
    (bRematch ? State->RematchVotes : State->LobbyVotes) |= Seat;
    State->ForceNetUpdate();
    if ((State->RematchVotes | State->LobbyVotes) != All) return;
    const bool bRestart = State->RematchVotes == All;
    State->RematchVotes = State->LobbyVotes = 0;
    if (bRestart && (State->Lobby.bShuffle ||
        (State->Lobby.BestOf > 1 && !State->Series.Complete(State->Lobby.BestOf))))
    {
        AdvanceGame(*State);
        return;
    }
    if (bRestart)
    {
        State->Series = {};
        StartDuel();
        UE_LOG(LogPaddleGame, Display, TEXT("LAN duel started"));
    }
    else
    {
        Phase = EDuelPhase::Training;
        ReleaseSeat(*State);
        return;
    }
    State->Score.Capture(*this);
}

void APaddleGameMode::GuestLeaving(APlayerController* Sender)
{
    const int32 Index = SeatFor(Sender);
    if (Index > 0) GuestSeats[Index] = {};
}

void APaddleGameMode::ReleaseSeat(APaddleLanState& State)
{
    for (auto& Seat : GuestSeats)
        if (Seat.Waiting()) Seat = {};
    State.ReservedSeconds = 0;
    State.Series = {};
    bResumeResults = false;
    State.Lobby.bAdvancing = false;
    State.Lobby.bResuming = false;
    State.Lobby.ResetReady();
    MatchTracker = {};
    BlueGoals = OrangeGoals = 0;
    bOvertime = false;
    Clock = State.Lobby.Minutes * 60.;
    State.Score.Capture(*this);
    State.ForceNetUpdate();
}

void APaddleGameMode::CheckReservation()
{
    auto* State = GetGameState<APaddleLanState>();
    if (!State || !State->Lobby.bResuming) return;
    State->ReservedSeconds = 0;
    for (const auto& Seat : GuestSeats)
    {
        if (!Seat.Waiting()) continue;
        const int32 Left = Seat.SecondsLeft(FPlatformTime::Seconds());
        if (!Left) return ReleaseSeat(*State);
        if (!State->ReservedSeconds || Left < State->ReservedSeconds) State->ReservedSeconds = Left;
    }
}

void APaddleGameMode::Logout(AController* Exiting)
{
    const int32 Index = SeatFor(Exiting);
    if (bLan && Index > 0 && !GetWorld()->bIsTearingDown)
    {
        if (RemovingGuest.Get() == Exiting) RemovingGuest.Reset();
        Controllers[Index].Reset();
        Drivers[Index] = nullptr;
        // A winning goal in overtime or at zero is already final, even
        // during the celebration. Never resume it as another regulation goal.
        const bool bWasPlaying = IsDuel();
        const bool bLive = bWasPlaying && Phase != EDuelPhase::Finished &&
            !((bOvertime || Clock <= 0.) && BlueGoals != OrangeGoals);
        Phase = EDuelPhase::Training;
        bKickoffPending = false;
        PhaseSteps = 0;
        if (auto* State = GetGameState<APaddleLanState>())
        {
            State->RematchVotes = State->LobbyVotes = 0;
            // Logout can run before the next Publish. Never reskin the departing pawn.
            State->Cars[Index] = nullptr;
            auto& Seat = GuestSeats[Index];
            Seat.bOrange = State->Lobby.Players[Index].bOrange;
            if (bWasPlaying && !bLive && State->Lobby.BestOf > 1) bResumeResults = true;
            State->Lobby.bResuming = (bLive || bResumeResults || State->Lobby.bAdvancing || State->Lobby.bResuming) &&
                Seat.Hold(State->Lobby.Players[Index].Name, FPlatformTime::Seconds());
            State->Lobby.bAdvancing = false;
            State->Lobby.DisconnectGuest(Index);
            if (State->Lobby.bResuming)
            {
                CheckReservation();
                State->Score.Capture(*this);
                State->ForceNetUpdate();
            }
            else ReleaseSeat(*State);
        }
        Arriving &= ~(1 << Index);
        if (IsWarmup())
        {
            // The others drive on. Only the seat empties.
            if (auto* State = GetGameState<APaddleLanState>()) UpdateWarmup(*State);
        }
        else if (IsValid(Drivers[0]) && IsValid(Arena) && IsValid(Ball)) ResetPractice(*Drivers[0]);
        UE_LOG(LogPaddleGame, Display, TEXT("LAN opponent left, waiting for opponent"));
    }
    Super::Logout(Exiting);
}

APaddleCar* APaddleGameMode::GetPlayerCar() const
{
    return IsValid(Drivers[0]) ? Drivers[0].Get() : nullptr;
}

double APaddleGameMode::GetPhaseTime() const
{
    return PhaseSteps * PaddlePhysics::StepSeconds;
}

void APaddleGameMode::StartDuel()
{
    APaddleCar* Car = GetPlayerCar();
    if (!Car || (IsDuel() && Phase != EDuelPhase::Finished)) return;
    bFreePlayResetPending = false;
    // On a LAN the kickoff itself folds SHIFT-01, as after a goal.
    if (!bLan && Car->IsShiftActive()) ResetPractice(*Car);
    if (!IsValid(Drivers[1]))
    {
        if (bLan || !SpawnRival(APaddleCar::PlacementFor(FVector(1400, 0, APaddleCar::RestMassHeight), 180.0))) return;
    }
    const auto* State = GetGameState<APaddleLanState>();
    Clock = State ? State->Lobby.Minutes * 60. : 300.;
    MatchTracker = {};
    MatchTracker.Stats.MatchId = FGuid::NewGuid();
    if (!bLan)
    {
        if (auto* Player = Cast<APaddlePlayerController>(Car->GetController()))
        {
            Drivers[1]->BotLevel = Player->GetPreferences().BotLevel;
            Player->PrepareRival(*Drivers[1], MatchTracker.Stats.MatchId);
        }
    }
    bOvertime = false;
    BlueGoals = OrangeGoals = 0;
    GoalAnnouncementUntil = 0;
    Trace = {.bKeepStates = Trace.bKeepStates};
    MatchRandom.Initialize(MatchSeed);
    RequestKickoff();
    ApplyBoostRule();
    const auto Venue = State ? EPaddleVisualStyle(State->Lobby.Arena) : Style ? Style->GetStyle() : EPaddleVisualStyle::Count;
    if (FPaddleCinema::Supports(Venue)) PhaseSteps += PaddlePhysics::StepsFor(FPaddleCinema::Intro);
}

void APaddleGameMode::ApplyBoostRule()
{
    if (bLan) return;
    APaddleCar* Car = GetPlayerCar();
    if (!Car) return;
    // Scripted reference runs always measure the normal boost rules.
    bool bScripted;
    {
        FScopeLock Lock(&ScriptLock);
        bScripted = ActiveScript.IsValid() || PendingScript.IsValid();
    }
    const auto* Player = Cast<APaddlePlayerController>(Car->GetController());
    Car->SetFreePlayBoost(!bScripted && !IsDuel() && !InGuidedPractice() && Player && Player->GetPreferences().bFreePlayUnlimitedBoost);
}

void APaddleGameMode::SkipIntroduction()
{
    if (!bLan && Phase==EDuelPhase::Countdown)
        PhaseSteps = FMath::Min(PhaseSteps,PaddlePhysics::StepsFor(FPaddleCinema::Countdown));
}

void APaddleGameMode::ReturnToTraining()
{
    if (bLan) return;
    EndGuidedPractice();
    bFreePlayResetPending = false;
    GoalAnnouncementUntil = 0;
    Phase = EDuelPhase::Training;
    bKickoffPending = false;
    if (Drivers[1])
    {
        Drivers[1]->Destroy();
        Drivers[1] = nullptr;
    }
    if (APaddleCar* Car = GetPlayerCar()) ResetPractice(*Car);
}

void APaddleGameMode::VoteReplay(APlayerController* Sender, const FGuid& Match, int32 Goals)
{
    if (!Sender || Phase != EDuelPhase::Replay || Match != MatchTracker.Stats.MatchId ||
        Goals != BlueGoals + OrangeGoals) return;
    auto* Lan = GetGameState<APaddleLanState>();
    const int32 Seat = Lan ? SeatFor(Sender) : 0;
    if (Seat < 0 || !Drivers[Seat] || Drivers[Seat].Get() != Sender->GetPawn() ||
        (Lan && !Lan->Lobby.Occupied(Seat))) return;
    if (Replay.Vote(Seat, Lan ? Lan->Lobby.HumanMask() : 1)) PhaseSteps = 1;
    if (Lan) Lan->ForceNetUpdate();
}

void APaddleGameMode::RequestKickoff()
{
    Replay = {};
    Phase = EDuelPhase::Countdown;
    PhaseSteps = PaddlePhysics::StepsFor(FPaddleCinema::Countdown);
    bKickoffPending = true;
    KickoffLeads = 0;
}

void APaddleGameMode::AssignKickoff(int32 Seat)
{
    for (int32 I = 0; I < UE_ARRAY_COUNT(Drivers); ++I)
    {
        auto* Driver = Drivers[I].Get();
        if (!IsValid(Driver) || Driver->IsOrange() != Drivers[Seat]->IsOrange()) continue;
        KickoffLeads &= ~(1 << I);
        if (Driver->IsBotDriver()) Driver->bCoverTeammate = I != Seat;
    }
    KickoffLeads |= 1 << Seat;
}

void APaddleGameMode::PlaceKickoff(APaddleBall& StepBall)
{
    // Each team gets the same mirrored pair, even after arbitrary swaps.
    const int32 First = MatchRandom.RandRange(0, UE_ARRAY_COUNT(KickoffSpots) - 1);
    const int32 Second = First == 4 ? 0 : (First ^ 1);
    const auto& A = KickoffSpots[First];
    const auto& B = KickoffSpots[Second];
    const bool FirstGoes = PaddleTeam::FirstGoes({A.X,A.Y}, {B.X,B.Y});
    int32 Lead[2] = {INDEX_NONE, INDEX_NONE};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Drivers); ++I)
    {
        auto* Driver = Drivers[I].Get();
        if (!IsValid(Driver)) continue;
        const bool Orange = Driver->IsOrange();
        const bool Taken = Lead[Orange] != INDEX_NONE;
        Driver->PlaceInStep(KickoffPlacement(Taken ? Second : First, Orange));
        if (!Taken || !FirstGoes) Lead[Orange] = I;
    }
    for (int32 Seat : Lead)
        if (Seat != INDEX_NONE) AssignKickoff(Seat);
    StepBall.ResetInStep(BallStart);
    if (IsValid(Arena)) Arena->ResetBoostPads();
    bKickoffPending = false;
    if (auto* Lan = GetGameState<APaddleLanState>()) Lan->NextRound();
    // Every match-long rule restarts here, so from this step the match goes on the same way every time.
    RuleSteps = 0;
    if (Phase != EDuelPhase::Finished) MatchTracker.Kickoff();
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
                FRandomStream Preview = MatchRandom;
                bool bEarlier = true;
                for (const auto& Other : Drivers)
                {
                    if (Other.Get() == &Car) { bEarlier = false; continue; }
                    if (IsValid(Other) && Other->IsOut() && (bEarlier ? Other->GetRespawnDelay() <= Car.GetRespawnDelay()
                        : Other->GetRespawnDelay() < Car.GetRespawnDelay()))
                        Preview.RandRange(0, RespawnCount - 1);
                }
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
    const int32 Draw = MatchRandom.RandRange(0, RespawnCount - 1);
    FTransform Spawn = RespawnPlacement(Draw, bOrange);
    if (Drivers[2] || Drivers[3])
    {
        for (int32 Offset = 0; Offset < RespawnCount; ++Offset)
        {
            Spawn = RespawnPlacement((Draw + Offset) % RespawnCount, bOrange);
            bool bBlocked = false;
            for (const auto& Other : Drivers)
                if (IsValid(Other) && Other.Get() != &Car && !Other->IsOut() && Other->GetStepBody() &&
                    FVector::DistSquared2D(Spawn.GetLocation(), Other->GetStepBody()->X()) < FMath::Square(200.))
                    bBlocked = true;
            if (!bBlocked) break;
        }
    }
    const FVector P = Spawn.GetLocation();
    Car.PlaceInStep(Spawn);
    AddEvent(FString::Printf(TEXT("%s respawned at %s"), &Car == Drivers[1].Get() ? TEXT("bot") : TEXT("player"), *P.ToCompactString()));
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
    // Give the reliable reason time to arrive. A silent client cannot keep the seat.
    if (RemovingGuest.IsValid() && FPlatformTime::Seconds() >= RemoveDeadline)
    {
        auto* Guest = RemovingGuest.Get();
        RemoveDeadline = FPlatformTime::Seconds() + 2.;
        if (!GameSession || !GameSession->KickPlayer(Guest, FText::FromString(TEXT("Removed by host"))))
            if (auto* Connection = Guest->GetNetConnection()) Connection->Close();
    }
    CheckReservation();

    // Rebuild on the game thread after the fixed step has moved all three bodies
    // off the old park and before the countdown can finish.
    if (bReshuffleAfterGoal && Phase != EDuelPhase::Goal && Phase != EDuelPhase::Replay && !bKickoffPending)
    {
        bReshuffleAfterGoal = false;
        RegeneratePark();
    }

    APaddleCar* Car = GetPlayerCar();
    if (bLan)
    {
        if (auto* State = GetGameState<APaddleLanState>())
        {
            State->Publish(*this, MatchBodies());
            UpdateWarmup(*State);
        }
        return;
    }
    ApplyBoostRule();
    // The match rules run inside the physics step (StepDuel).
    if (Phase == EDuelPhase::Finished)
        if (auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController()))
            Player->RecordCareerResult();
    if (IsDuel()) return;
    // Just after a reset the shown positions can still be at the old spots, so skip those checks briefly.
    const bool bBallReady = IsValid(Ball) && !Ball->IsSettling();
    const bool bScored = bBallReady && IsBallScored(Ball->GetActorLocation(), Arena->GetMap());
    if (InGuidedPractice())
    {
        if (!Car || !bBallReady || Car->IsSettling()) return;
        if (!bScored && (IsOutsideArena(Ball->GetActorLocation()) || IsOutsideArena(Car->GetActorLocation())))
            ResetPractice(*Car);
        else if (InTutorial()) TickTutorial(*Car, bScored);
        else if (Challenges.Tick(*Car, *Ball, bScored, GetWorld()->GetTimeSeconds()))
        {
            if (Challenges.Score) Car->PlayGoal();
            if (auto* Player = Cast<APaddlePlayerController>(Car->GetController())) Player->ShowLessonResult();
        }
        return;
    }
    // Keep physics and the chase camera live, but ignore rebounds and further
    // crossings until the same reset used by the manual shortcut ends the goal.
    if (bFreePlayResetPending)
    {
        if (Car && GoalAge() >= 1.) ResetPractice(*Car);
        return;
    }
    if (bScored)
    {
        GoalCrossing = Ball->GetActorLocation();
        ++GoalsScored;
        GoalAnnouncementUntil = GetWorld()->GetTimeSeconds() + 1.5;
        if (Car)
        {
            bFreePlayResetPending = true;
            Car->PlayGoal();
        }
        else
        {
            RegeneratePark();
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

double APaddleGameMode::GoalAge() const
{
    if (Phase == EDuelPhase::Goal) return GoalSeconds - GetPhaseTime();
    if (Phase == EDuelPhase::Training && GoalAnnouncementUntil > 0.)
        return GetWorld()->GetTimeSeconds() - (GoalAnnouncementUntil - 1.5);
    return -1.;
}

float APaddleGameMode::GoalAnnouncementOpacity() const
{
    return FMath::Clamp((GoalAnnouncementUntil - GetWorld()->GetTimeSeconds()) / .35, 0., 1.);
}

void APaddleGameMode::ResetPractice(APaddleCar& Car)
{
    if (IsDuel()) return;
    ApplyBoostRule();
    if (bFreePlayResetPending)
    {
        bFreePlayResetPending = false;
        if (!InGuidedPractice()) RegeneratePark();
        else GoalAnnouncementUntil = 0;
    }
    if (Challenges.InProgress() && IsValid(Ball))
    {
        Challenges.Reset(Car, *Ball);
        ResetBoostPads();
        return;
    }
    bLessonScored = bFeedStarted = bRebounded = bSawFlip = false;
    Car.ResetTo(CarStart);
    if (Lesson == EPaddleLesson::Rebound)
    {
        Ball->ResetTo(FVector(3800, 0, BallStart.Z));
    }
    else if (IsValid(Ball))
    {
        Ball->ResetTo(BallStart);
    }
    ResetBoostPads();
}

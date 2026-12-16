#include "PaddleGameMode.h"
#include "PaddleScript.h"
#include "PaddleLan.h"
#include "GameFramework/GameSession.h"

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

    // As the reference scores it: the ball's centre a radius past the goal line.
    bool IsBallInGoal(const FVector& Location)
    {
        return FMath::Abs(Location.X) > APaddleArena::GoalLine + APaddleBall::Radius;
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
    if (bLan && IsValid(OrangeCar)) Input->Guest = OrangeCar->RemoteInput();
}

void APaddleGameMode::RunStep(double DeltaTime, const FPaddleStepInput& Input)
{
    APaddleBall* StepBall = IsValid(Ball) ? Ball.Get() : nullptr;
    // Always rules, demolitions, ball contacts, player, bot, then pads, so a step plays out the same way every time.
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(OrangeCar) ? OrangeCar.Get() : nullptr};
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
    if (StepBall) StepBall->BeginStep(RuleTime, Cars);
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->StepPhysics(DeltaTime, Court, StepBall, Cars, bCanDrive, bKickoff);
    }
    if (StepBall) StepBall->EndStep(DeltaTime);
    if (IsValid(Arena) && bCanDrive) Arena->StepBoostPads(RuleTime, Cars);
}

void APaddleGameMode::ModifyContacts(Chaos::FCollisionContactModifier& Modifier)
{
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(OrangeCar) ? OrangeCar.Get() : nullptr};
    if (IsValid(Ball)) Ball->ModifyCarContacts(Modifier, Cars);
    for (APaddleCar* Car : Cars)
    {
        Chaos::FGeometryParticleHandle* Handle = Car && !Car->IsOut() ? Car->GetStepHandle() : nullptr;
        const PaddlePhysics::FBody* Body = Handle ? Car->GetStepBody() : nullptr;
        if (!Body) continue;
        const FVector Center = PaddlePhysics::MassCenter(*Body);
        for (Chaos::FContactPairModifier& Pair : Modifier.GetContacts(Handle))
        {
            if (Pair.GetIsProbe() || Pair.GetNumContacts() <= 0) continue;
            const Chaos::FGeometryParticleHandle* Other = Pair.GetOtherParticle(Handle);
            APaddleCar* Rival = nullptr;
            for (APaddleCar* Candidate : Cars)
            {
                if (Candidate && Candidate != Car && Candidate->GetStepHandle() == Other) Rival = Candidate;
            }
            const int32 Deepest = Pair.GetDeepestContactIndex();
            Chaos::FVec3 Location0, Location1;
            Pair.GetWorldContactLocations(Deepest, Location0, Location1);
            const FVector Point = (FVector(Location0) + FVector(Location1)) * 0.5;
            if (Rival)
            {
                // Each car pair once: from the player's side.
                if (Car != Cars[0]) continue;
                Pair.ModifyRestitution(0.1);
                Pair.ModifyStaticFriction(0.09);
                Pair.ModifyDynamicFriction(0.09);
                if (!CanDrive()) continue;
                if (const APaddleCar* Victim = APaddleCar::ResolveCarContact(*Car, *Rival, Point))
                {
                    AddEvent(Victim == OrangeCar.Get() ? TEXT("bot demolished") : TEXT("player demolished"));
                }
            }
            else if (Other && !Other->CastToRigidParticle() || (Other && Other->ObjectState() == Chaos::EObjectStateType::Static))
            {
                // The court: the car's materials already combine to the reference's 0.3 friction and restitution.
                // The contact normal, turned to point from the court into the car, drives auto-flip and auto-roll.
                FVector Normal = Pair.GetWorldNormal(Deepest);
                if (Normal.Dot(Center - Point) < 0.0) Normal = -Normal;
                Car->NoteWorldContact(Normal);
            }
        }
    }
}

bool APaddleGameMode::IsBallScored(const FVector& Location)
{
    return IsBallInGoal(Location);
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
    if (!IsValid(OrangeCar))
    {
        OrangeCar = GetWorld()->SpawnActorDeferred<APaddleCar>(APaddleCar::StaticClass(), FTransform::Identity,
            nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!OrangeCar) return nullptr;
        OrangeCar->SetOrange();
        OrangeCar->SetBotDriver();
        OrangeCar->FinishSpawning(Start);
    }
    else
    {
        OrangeCar->ResetTo(Start);
    }
    return OrangeCar.Get();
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
    APaddleCar* const Cars[] = {GetPlayerCar(), IsValid(OrangeCar) ? OrangeCar.Get() : nullptr};
    for (APaddleCar* Car : Cars)
    {
        if (Car) Car->FinishStep(DeltaTime);
    }
    if (IsValid(Ball)) Ball->FinishStep();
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
    if (IsBallInGoal(Location))
    {
        bBlueScored = Location.X > 0;
        if (bBlueScored) ++BlueGoals;
        else ++OrangeGoals;
        Car.PlayGoal();
        Phase = EDuelPhase::Goal;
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

bool APaddleGameMode::SetVisualStyle(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail)
{
    return APaddleCourtStyle::Swap(NewStyle, Detail, Arena, Style, BlueCar, OrangeCar, Ball);
}

void APaddleGameMode::ResetBoostPads()
{
    if (IsValid(Arena)) Arena->ResetBoostPads();
    if (IsValid(Style)) Style->SyncPads();
}

void APaddleGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& Error)
{
    Super::PreLogin(Options, Address, UniqueId, Error);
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
        GuestController = NewPlayer;
        OrangeCar = Car;
        Car->SetOrange();
        if (Style) Style->SkinCar(*Car, true);
    }
    else BlueCar = Car;
}

void APaddleGameMode::LanReady(APlayerController* Sender)
{
    auto* State = GetGameState<APaddleLanState>();
    if (!State || !IsValid(OrangeCar) || !IsValid(BlueCar)) return;
    const bool bGuest = GuestController.Get() == Sender;
    if (Sender->GetPawn() != (bGuest ? OrangeCar.Get() : BlueCar.Get())) return;
    if (Phase == EDuelPhase::Finished)
    {
        State->RematchVotes |= bGuest ? 2 : 1;
        if (State->RematchVotes != 3) return;
    }
    else if (!bGuest || IsDuel()) return;
    State->RematchVotes = 0;
    StartDuel();
    UE_LOG(LogPaddleGame, Display, TEXT("LAN duel started"));
}

void APaddleGameMode::Logout(AController* Exiting)
{
    if (bLan && Exiting == GuestController.Get())
    {
        GuestController.Reset();
        OrangeCar = nullptr;
        Phase = EDuelPhase::Training;
        bKickoffPending = false;
        BlueGoals = OrangeGoals = 0;
        Clock = 300;
        bOvertime = false;
        if (auto* State = GetGameState<APaddleLanState>()) State->RematchVotes = 0;
        if (IsValid(BlueCar) && IsValid(Arena) && IsValid(Ball)) ResetPractice(*BlueCar);
        UE_LOG(LogPaddleGame, Display, TEXT("LAN opponent left, waiting for opponent"));
    }
    Super::Logout(Exiting);
}

APaddleCar* APaddleGameMode::GetPlayerCar() const
{
    return IsValid(BlueCar) ? BlueCar.Get() : nullptr;
}

double APaddleGameMode::GetPhaseTime() const
{
    return PhaseSteps * PaddlePhysics::StepSeconds;
}

void APaddleGameMode::StartDuel()
{
    APaddleCar* Car = GetPlayerCar();
    if (!Car || (IsDuel() && Phase != EDuelPhase::Finished)) return;
    if (!IsValid(OrangeCar))
    {
        if (bLan || !SpawnRival(APaddleCar::PlacementFor(FVector(1400, 0, APaddleCar::RestMassHeight), 180.0))) return;
    }
    Clock = 300.0;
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
    if (OrangeCar)
    {
        OrangeCar->Destroy();
        OrangeCar = nullptr;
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
    Car.PlaceInStep(SpotFor(Spot, false, APaddleCar::RestMassHeight));
    Rival.PlaceInStep(SpotFor(Spot, true, APaddleCar::RestMassHeight));
    StepBall.ResetInStep(BallStart);
    if (IsValid(Arena)) Arena->ResetBoostPads();
    bKickoffPending = false;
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
                const APaddleCar* Other = bOrange ? GetPlayerCar() : OrangeCar.Get();
                FRandomStream Preview = MatchRandom;
                // Blue is stepped first. Its delay has already been decremented when Orange checks.
                if (Other && Other->IsOut() && (bOrange ? Other->GetRespawnDelay() <= Car.GetRespawnDelay()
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
    const bool bOrange = &Car == OrangeCar.Get();
    const FTransform Spawn = SpotFor(RespawnSpots[MatchRandom.RandRange(0, UE_ARRAY_COUNT(RespawnSpots) - 1)], bOrange,
        APaddleCar::RespawnMassHeight);
    const FVector P = Spawn.GetLocation();
    Car.PlaceInStep(Spawn);
    AddEvent(FString::Printf(TEXT("%s respawned at %s"), &Car == OrangeCar.Get() ? TEXT("bot") : TEXT("player"), *P.ToCompactString()));
}

void APaddleGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    APaddleCar* Car = GetPlayerCar();
    if (bLan)
    {
        if (auto* State = GetGameState<APaddleLanState>()) State->Publish(*this, Car, OrangeCar);
        return;
    }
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

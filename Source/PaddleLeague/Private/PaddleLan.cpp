#include "PaddleLan.h"
#include "PaddleJumpInput.h"
#include "PaddleOnline.h"

#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "PaddleArena.h"
#include "PaddleMatchStep.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleSkins.h"
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"

void FPaddleRigidFrame::Capture(const PaddlePhysics::FBody& Body)
{
    Position = Body.X();
    Rotation = FQuat(Body.R()).Rotator();
    Velocity = Body.V();
    Spin = Body.W();
}

void FPaddleCarView::Capture(const APaddleCar& Car)
{
    Body.Capture(*Car.GetStepBody());
    Preview = Car.RespawnPreview;
    Respawn = Car.RespawnSteps;
    // Out-of-play bodies are parked underground. Replicate the bumper contact
    // instead so both views place the burst at the same spot, even after loss.
    if (Respawn) Body.Position = Car.DemolitionPoint;
    FormStep = Car.FormStep;
    WalkerState = FormStep ? Car.Walker.Pack() : 0;
    Boost = FMath::RoundToInt(Car.BoostCharge * 100.);
    ConsumedJumps = Car.JumpPressesUsed;
    PadPickups = Car.PadPickups;
    SmallPadPickups = Car.SmallPadPickups;
    ResetNoticeSteps = Car.ResetNoticeSteps;
}

void FPaddlePhysicsFrame::Capture(const FPaddleBodies& Bodies)
{
    ++Step;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
        if (Bodies.Cars[I]) Cars[I].Capture(*Bodies.Cars[I]);
    if (Bodies.Ball) Ball.Capture(*Bodies.Ball->GetStepBody());
}

void FPaddleCarView::CaptureInput(const FPaddleControls& Driver)
{
    HeldSteps = Driver.Sequence == Sequence ? uint16(HeldSteps + 1) : 0;
    Sequence = Driver.Sequence;
    Steering = FMath::RoundToInt(Driver.Steering * 127.);
    Throttle = FMath::RoundToInt(Driver.Throttle * 127.);
    Pitch = FMath::RoundToInt(Driver.Pitch * 127.);
    Roll = FMath::RoundToInt(Driver.Roll * 127.);
    Buttons = uint8(Driver.bFreeRoll) | Driver.bPowerslide << 1 | Driver.bBoost << 2 | Driver.bJumpHeld << 3 | Driver.bRun << 4;
    Jumps = Driver.JumpPresses;
    JumpAxes = Driver.JumpAxes;
}

void APaddleLanState::CaptureStep(const FPaddleBodies& Bodies, const FPaddleControls* Inputs)
{
    Frame.Capture(Bodies);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
        if (Bodies.Cars[I]) Frame.Cars[I].CaptureInput(Bodies.Cars[I]->IsBotDriver() ? Bodies.Cars[I]->BotInput() : Inputs[I]);
}

void FPaddleScore::Capture(const APaddleGameMode& Game)
{
    Phase = Game.GetPhase();
    KickoffLeads = Game.GetKickoffLeads();
    Blue = Game.GetBlueGoals();
    Stats = Game.GetMatchStats();
    Orange = Game.GetOrangeGoals();
    Clock = Game.GetClock();
    PhaseTime = Game.GetPhaseTime();
    bOvertime = Game.IsOvertime();
    bBlueScored = Game.PlayerScoredLast();
    if (Phase == EDuelPhase::Goal || Phase == EDuelPhase::Replay) GoalCrossing = Game.GetGoalCrossing();
    Replay = Game.ReplayPlan();
}

APaddleLanState::APaddleLanState()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    SetNetUpdateFrequency(60);
    SetMinNetUpdateFrequency(30);
}

void APaddleLanState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(APaddleLanState, Cars);
    DOREPLIFETIME(APaddleLanState, Ball);
    DOREPLIFETIME(APaddleLanState, Score);
    DOREPLIFETIME(APaddleLanState, Lobby);
    DOREPLIFETIME(APaddleLanState, Warmup);
    DOREPLIFETIME(APaddleLanState, Series);
    DOREPLIFETIME(APaddleLanState, RematchVotes);
    DOREPLIFETIME(APaddleLanState, LobbyVotes);
    DOREPLIFETIME(APaddleLanState, Frame);
    DOREPLIFETIME(APaddleLanState, AvailablePads);
    DOREPLIFETIME(APaddleLanState, LastTouch);
}

int32 APaddleLanState::SeatOf(const APawn* Pawn) const
{
    if (Pawn)
        for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
            if (Cars[I].Get() == Pawn) return I;
    return INDEX_NONE;
}

int32 APaddleLanState::LocalSeat() const
{
    const auto* Local = GetWorld()->GetFirstPlayerController();
    return Local ? SeatOf(Local->GetPawn()) : INDEX_NONE;
}

void APaddleLanState::Publish(APaddleGameMode& Game, const FPaddleBodies& Bodies)
{
    Ball = Bodies.Ball;
    Score.Capture(Game);
    if (Lobby.BestOf > 1 && Score.Phase == EDuelPhase::Finished)
        Game.UpdateSeries(*this, GetWorld()->GetDeltaSeconds());
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
    {
        Cars[I] = Bodies.Cars[I];
        if (!I || !Cars[I] || !Lobby.Occupied(I)) continue;
        const auto* State = Cars[I]->GetPlayerState();
        // Ignore the ping window that includes travel and synchronous loading.
        if (State && Cars[I]->GetGameTimeSinceCreation() >= 5.f && State->GetPingInMilliseconds() > 0)
            Lobby.Players[I].Ping = FMath::RoundToInt(State->GetPingInMilliseconds());
    }
    if (!Ball || !Game.GetArena()) return;
    LastTouch = Ball->LastTouchTime < 0 ? 0 : Ball->bOrangeTouch ? 2 : 1;
    const APaddleArena& Arena = *Game.GetArena();
    check(Arena.NumBoostPads() <= 64);
    AvailablePads = 0;
    for (int32 I = 0; I < Arena.NumBoostPads(); ++I)
        if (Arena.IsPadAvailable(I)) AvailablePads |= uint64(1) << I;
}

void APaddleLanState::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    NetworkStats.Tick(*this, DeltaSeconds);
    UpdateLobby();
    if (Score.Phase == EDuelPhase::Finished)
        if (auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController()))
            Player->RecordCareerResult();
    if (!HasAuthority() && ClientArena && Lobby.Map == EPaddleMap::Reshuffle)
        ClientArena->RefreshObstacles(Lobby.LayoutSeed, ClientCourt, Lobby.Park);
#if WITH_DEV_AUTOMATION_TESTS
    static const bool bSmoke = FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"));
    if (bSmoke) RunSmokeTest();
#endif
    if (HasAuthority() || !IsValid(Cars[0]) || !IsValid(Ball)) return;
    const int32 Local = LocalSeat();
    if (Local <= 0 || !IsValid(Cars[Local]) || !Lobby.Occupied(Local)) return;
    if (!bReady)
    {
        if (!Cars[0]->HasActorBegunPlay() || !Cars[Local]->HasActorBegunPlay() || !Ball->HasActorBegunPlay()) return;
        Cars[Local]->SetRival();
        ClientArena = APaddleArena::Spawn(*GetWorld(), Lobby.Map, Lobby.LayoutSeed, Lobby.Park);
        if (!ClientArena) return;
        StartPrediction();
        if (auto* Online = UPaddleOnline::Get(GetWorld())) Online->Arrived();
        UpdateLobby();
        UE_LOG(LogTemp, Display, TEXT("LAN guest ready"));
    }
    Ball->bOrangeTouch = LastTouch == 2;
    for (int32 I = 0; I < ClientArena->NumBoostPads(); ++I)
        ClientArena->BoostPads[I].bAvailable = (AvailablePads & (uint64(1) << I)) != 0;
    if (LastPhase != Score.Phase && Score.Phase == EDuelPhase::Goal) Cars[Local]->PlayGoal();
    LastPhase = Score.Phase;
    const bool bGoal = Warmup.State == EPaddleWarmup::Goal;
    if (bGoal && !bWarmupGoal) Cars[Local]->PlayGoal();
    bWarmupGoal = bGoal;
    bReady = true;
}

APaddleCourtStyle* PaddleLan::LocalStyle(UWorld* World)
{
    if (auto* Game = World->GetAuthGameMode<APaddleGameMode>()) return Game->GetStyle();
    auto* State = World->GetGameState<APaddleLanState>();
    return State ? State->ClientStyle.Get() : nullptr;
}

APaddleBall* PaddleLan::LocalBall(UWorld* World)
{
    if (auto* Game = World->GetAuthGameMode<APaddleGameMode>()) return Game->GetBall();
    auto* State = World->GetGameState<APaddleLanState>();
    return State ? State->Ball.Get() : nullptr;
}

bool APaddlePlayerController::IsLan() const
{
    return GetWorld()->GetGameState<APaddleLanState>() != nullptr;
}

void APaddlePlayerController::ServerTransform_Implementation()
{
    auto* Car = GetPawn<APaddleCar>();
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (Car && State && State->SeatOf(Car) > 0) Car->RequestShift();
}

void APaddlePlayerController::ServerLanReady_Implementation(FGuid Match, bool bRematch)
{
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->LanReady(this, Match, bRematch);
}

void APaddlePlayerController::ServerArenaVote_Implementation(FGuid Match, int32 Direction)
{
    auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (State && State->Score.Phase == EDuelPhase::Finished && State->Score.Stats.MatchId == Match &&
        State->Series.Vote(State->Lobby, State->SeatOf(GetPawn()), Direction)) State->ForceNetUpdate();
}

void APaddlePlayerController::ServerSkipReplay_Implementation(FGuid Match, int32 Goals)
{
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->VoteReplay(this, Match, Goals);
}

// Send held controls repeatedly. The cumulative jump counter survives dropped packets.
void APaddlePlayerController::SendLanControls(const FPaddleControls& Input, float Delta)
{
    InputElapsed += Delta;
    const bool bPress = SentJumps != Input.JumpPresses;
    if (bPress) SentJumpAxes = PaddleJumpInput::Pack(Input.Pitch, Input.bFreeRoll ? 0. : Input.Steering, Input.Roll);
    if (InputElapsed >= 1.f / 60 || bPress)
    {
        InputElapsed = FMath::Fmod(InputElapsed, 1.f / 60);
        SentJumps = Input.JumpPresses;
        auto Pack = [](double Axis) { return int8(FMath::RoundToInt(FMath::Clamp(Axis, -1., 1.) * 127)); };
        const uint8 Buttons = uint8(Input.bFreeRoll) | Input.bPowerslide << 1 | Input.bBoost << 2 | Input.bJumpHeld << 3 | Input.bRun << 4;
        ServerDrive(++InputSequence, Pack(Input.Throttle), Pack(Input.Steering), Pack(Input.Pitch), Pack(Input.Roll),
            Buttons, SentJumps, SentJumpAxes);
    }
    // Local control runs every frame, including frames between outgoing packets.
    FPaddleControls Local = Input;
    Local.JumpAxes = SentJumpAxes;
    if (auto* Lan = GetWorld()->GetGameState<APaddleLanState>()) Lan->Predict(Local, InputSequence);
}

void APaddlePlayerController::ServerDrive_Implementation(uint16 Sequence, int8 Throttle, int8 Steering, int8 Pitch,
    int8 Roll, uint8 Buttons, uint32 JumpCount, uint32 JumpAxes)
{
    auto* Car = Cast<APaddleCar>(GetPawn());
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (!Car || !State || State->SeatOf(Car) <= 0 || IsLocalController() || int16(Sequence - InputSequence) <= 0) return;
#if WITH_DEV_AUTOMATION_TESTS
    // Drop everything from launch through release. Only the repeated counter
    // and saved direction in a later neutral packet can recreate both presses.
    static const bool bDropPair = FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"))
        && FParse::Param(FCommandLine::Get(), TEXT("TestJumpBurst"));
    if (bDropPair && (JumpCount == 1 || (JumpCount == 2 && ((Buttons & 8) || Pitch))))
    {
        UE_LOG(LogTemp, Display, TEXT("LAN TEST dropped jump packet %u"), JumpCount);
        return;
    }
#endif
    InputSequence = Sequence;
    auto Axis = [](int8 Value) { return FMath::Max(-1., Value / 127.); };
    FPaddleControls Input;
    Input.Throttle = Axis(Throttle);
    Input.Steering = Axis(Steering);
    Input.Pitch = Axis(Pitch);
    Input.Roll = Axis(Roll);
    Input.bFreeRoll = Buttons & 1;
    Input.bPowerslide = Buttons & 2;
    Input.bBoost = Buttons & 4;
    Input.bJumpHeld = Buttons & 8;
    Input.bRun = Buttons & 16;
    Input.Sequence = Sequence;
    Input.JumpPresses = JumpCount;
    Input.JumpAxes = JumpAxes;
    Car->ReceiveControls(Input);
}

void APaddlePlayerController::ServerLobbyAction_Implementation(EPaddleLobbyAction Action, uint32 Revision, const FString& Text)
{
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->LobbyAction(this, Action, Revision, Text);
}

void APaddleLanState::UpdateLobby()
{
    auto* Local = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
    if (!Local || !Local->IsLocalController()) return;
    const bool bOpen = Score.Phase == EDuelPhase::Training;
    // An automatic court change keeps the same drivers and their chat mutes.
    if (bOpen && !Lobby.bAdvancing && !Lobby.bResuming && AppliedRevision != Lobby.Revision)
        Local->Chat.LeaveMatch();
    Local->ShowLobby(bOpen && !OnPitch(LocalSeat()));
    ApplyBoostRule();
    // Model changes are independent of court revisions, including rematches.
    if (auto* Active = PaddleLan::LocalStyle(GetWorld()))
    {
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
        {
            if (!Lobby.Occupied(I) || !IsValid(Cars[I]) || !Cars[I]->HasActorBegunPlay()) continue;
            const int32 Model = PaddleSkins::ModelIndex(Lobby.Players[I].CarModel);
            if (Cars[I]->SeatModel == Model) continue;
            Cars[I]->SeatModel = Model;
            Active->SkinCar(*Cars[I], Lobby.Players[I].bOrange);
        }
    }
    if (!bOpen || (!HasAuthority() && !Prediction) || !Lobby.Occupied(LocalSeat()) ||
        AppliedRevision == Lobby.Revision || !IsValid(Ball)) return;
    for (int32 I = 0; I < Lobby.Capacity(); ++I)
        if (Lobby.Occupied(I) && (!IsValid(Cars[I]) || !Cars[I]->HasActorBegunPlay())) return;
    for (int32 I = 0; I < Lobby.Capacity(); ++I)
        if (Lobby.Occupied(I))
        {
            Cars[I]->ConfigureMatch(Lobby.Players[I].bOrange, Lobby.bUnlimited || Warmup.IsRunning());
            if (Cars[I]->IsBotDriver()) Cars[I]->BotLevel = Lobby.Difficulty;
        }
    const auto Wanted = static_cast<EPaddleVisualStyle>(Lobby.Arena);
    auto* Style = PaddleLan::LocalStyle(GetWorld());
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const APaddleArena* Arena = Game ? Game->GetArena() : ClientArena.Get();
    const bool bChangeCourt = !Style || Style->GetStyle() != Wanted || Arena->GetMap() != Lobby.Map ||
        Arena->GetLayoutSeed() != Lobby.LayoutSeed;
    // New walls or obstacles could stand where someone is driving. Put everyone back on a starting spot.
    if (Game && (bChangeCourt || (Lobby.Map == EPaddleMap::Reshuffle && Arena->GetParkSettings() != Lobby.Park))) Game->PlaceWarmup();
    if (bChangeCourt)
    {
        const auto Detail = PaddleGraphics::Resolve(Local->GetPreferences().GetGraphics(Wanted), Wanted);
        const bool bLoaded = Game ? Game->SetCourt(Lobby.Map, Lobby.LayoutSeed, Lobby.Park, Wanted, Detail)
            : APaddleArena::ApplyLayout(ClientArena, ClientCourt, Lobby.Map, Lobby.LayoutSeed, Lobby.Park, [&](APaddleArena* Next)
            {
                return APaddleCourtStyle::Swap(Wanted, Detail, Next, ClientStyle, Cars[0], Cars[1], Ball);
            });
        if (!bLoaded)
        {
            AppliedRevision = Lobby.Revision;
            Local->LobbyNotice = Lobby.bAdvancing ? TEXT("Court failed to load. Host can select End match.") :
                TEXT("Court failed to load. Host can change the arena or map.");
            return;
        }
    }
    else
    {
        if (Lobby.Map == EPaddleMap::Reshuffle)
        {
            if (Game) Game->SetParkSettings(Lobby.Park);
            else ClientArena->RefreshObstacles(Lobby.LayoutSeed, ClientCourt, Lobby.Park);
        }
    }
    Style = PaddleLan::LocalStyle(GetWorld());
    for (int32 I = bChangeCourt ? 2 : 0; I < Lobby.Capacity(); ++I)
        if (Lobby.Occupied(I)) Style->SkinCar(*Cars[I], Lobby.Players[I].bOrange);
    if (!AppliedRevision || bChangeCourt) Local->ApplyGraphics();
    Local->LobbyNotice.Reset();
    AppliedRevision = Lobby.Revision;
    Local->ServerLobbyAction(EPaddleLobbyAction::Loaded, AppliedRevision,
        PaddleSkins::Models()[Local->EquippedModel()].Id.ToString());
}

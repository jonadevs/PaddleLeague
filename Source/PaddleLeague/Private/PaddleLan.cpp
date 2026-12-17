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
    Boost = FMath::RoundToInt(Car.BoostCharge * 100.);
    ConsumedJumps = Car.JumpPressesUsed;
}

void FPaddlePhysicsFrame::Capture(const FPaddleBodies& Bodies, uint16 Input)
{
    ++Step;
    HeldSteps = Input == Sequence ? uint16(HeldSteps + 1) : 0;
    Sequence = Input;
    Host.Capture(*Bodies.Cars[0]);
    Guest.Capture(*Bodies.Cars[1]);
    Ball.Capture(*Bodies.Ball->GetStepBody());
}

void APaddleLanState::CaptureStep(const FPaddleBodies& Bodies, const FPaddleControls& Driver, uint16 Sequence)
{
    Frame.Capture(Bodies, Sequence);
    Frame.Steering = FMath::RoundToInt(Driver.Steering * 127.);
    Frame.Throttle = FMath::RoundToInt(Driver.Throttle * 127.);
    Frame.Pitch = FMath::RoundToInt(Driver.Pitch * 127.);
    Frame.Roll = FMath::RoundToInt(Driver.Roll * 127.);
    Frame.Buttons = uint8(Driver.bFreeRoll) | Driver.bPowerslide << 1 | Driver.bBoost << 2 | Driver.bJumpHeld << 3;
    Frame.Jumps = Driver.JumpPresses;
}

void FPaddleScore::Capture(const APaddleGameMode& Game)
{
    Phase = Game.GetPhase();
    Blue = Game.GetBlueGoals();
    Orange = Game.GetOrangeGoals();
    Clock = Game.GetClock();
    PhaseTime = Game.GetPhaseTime();
    bOvertime = Game.IsOvertime();
    bBlueScored = Game.PlayerScoredLast();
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
    DOREPLIFETIME(APaddleLanState, HostCar);
    DOREPLIFETIME(APaddleLanState, GuestCar);
    DOREPLIFETIME(APaddleLanState, Ball);
    DOREPLIFETIME(APaddleLanState, Score);
    DOREPLIFETIME(APaddleLanState, Lobby);
    DOREPLIFETIME(APaddleLanState, RematchVotes);
    DOREPLIFETIME(APaddleLanState, LobbyVotes);
    DOREPLIFETIME(APaddleLanState, Frame);
    DOREPLIFETIME(APaddleLanState, AvailablePads);
    DOREPLIFETIME(APaddleLanState, LastTouch);
}

void APaddleLanState::Publish(APaddleGameMode& Game, APaddleCar* Host, APaddleCar* Guest)
{
    HostCar = Host;
    GuestCar = Guest;
    Ball = Game.GetBall();
    Score.Capture(Game);
    if (!Host || !Guest || !Ball) return;
    if (Score.Phase == EDuelPhase::Training && Lobby.Players.Num() == 2)
    {
        const auto* State = Guest->GetPlayerState();
        // The first ping window includes map travel and synchronous court loading.
        if (State && Guest->GetGameTimeSinceCreation() >= 5.f && State->GetPingInMilliseconds() > 0)
            Lobby.Players[1].Ping = FMath::RoundToInt(State->GetPingInMilliseconds());
    }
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
    UpdateLobby();
    if (!HasAuthority() && ClientArena && Lobby.Map == EPaddleMap::Reshuffle)
        ClientArena->RefreshObstacles(Lobby.LayoutSeed, ClientCourt, Lobby.Park);
#if WITH_DEV_AUTOMATION_TESTS
    static const bool bSmoke = FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"));
    if (bSmoke) RunSmokeTest();
#endif
    if (HasAuthority() || !IsValid(HostCar) || !IsValid(GuestCar) || !IsValid(Ball)) return;
    if (!bReady)
    {
        auto* Player = Cast<APaddlePlayerController>(GuestCar->GetController());
        if (!Player || !Player->IsLocalController() || Player->GetPawn() != GuestCar ||
            !HostCar->HasActorBegunPlay() || !GuestCar->HasActorBegunPlay() || !Ball->HasActorBegunPlay()) return;
        if (!Lobby.Players.IsValidIndex(1)) return;
        GuestCar->SetRival();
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
    if (LastPhase != Score.Phase && Score.Phase == EDuelPhase::Goal) GuestCar->PlayGoal();
    LastPhase = Score.Phase;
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

void APaddlePlayerController::ServerLanReady_Implementation()
{
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->LanReady(this);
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
        const uint8 Buttons = uint8(Input.bFreeRoll) | Input.bPowerslide << 1 | Input.bBoost << 2 | Input.bJumpHeld << 3;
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
    if (!Car || !State || State->GuestCar != Car || IsLocalController() || int16(Sequence - InputSequence) <= 0) return;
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
    Local->ShowLobby(bOpen);
    if (!bOpen || !IsValid(HostCar) || (!HasAuthority() && !Prediction) ||
        !Lobby.Players.IsValidIndex(HasAuthority() ? 0 : 1) ||
        (Lobby.Players.Num() > 1 && !IsValid(GuestCar)) || AppliedRevision == Lobby.Revision) return;
    APaddleCar* Guest = Lobby.Players.Num() > 1 ? GuestCar.Get() : nullptr;
    const bool bOrange = Lobby.Players[0].bOrange;
    HostCar->ConfigureMatch(bOrange, Lobby.bUnlimited);
    if (Guest) Guest->ConfigureMatch(!bOrange, Lobby.bUnlimited);
    const auto Wanted = static_cast<EPaddleVisualStyle>(Lobby.Arena);
    auto* Style = PaddleLan::LocalStyle(GetWorld());
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const APaddleArena* Arena = Game ? Game->GetArena() : ClientArena.Get();
    const bool bChangeCourt = !Style || Style->GetStyle() != Wanted || Arena->GetMap() != Lobby.Map ||
        Arena->GetLayoutSeed() != Lobby.LayoutSeed;
    if (bChangeCourt)
    {
        const auto Detail = PaddleGraphics::Resolve(Local->GetPreferences().GetGraphics(Wanted), Wanted);
        const bool bLoaded = Game ? Game->SetCourt(Lobby.Map, Lobby.LayoutSeed, Lobby.Park, Wanted, Detail)
            : APaddleArena::ApplyLayout(ClientArena, ClientCourt, Lobby.Map, Lobby.LayoutSeed, Lobby.Park, [&](APaddleArena* Next)
            {
                return APaddleCourtStyle::Swap(Wanted, Detail, Next, ClientStyle, HostCar, Guest, Ball);
            });
        if (!bLoaded)
        {
            AppliedRevision = Lobby.Revision;
            Local->LobbyNotice = TEXT("Court failed to load. Host can change the arena or map.");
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
        Style->SkinCar(*HostCar, bOrange);
        if (Guest) Style->SkinCar(*Guest, !bOrange);
    }
    if (!AppliedRevision || bChangeCourt) Local->ApplyGraphics();
    Local->LobbyNotice.Reset();
    AppliedRevision = Lobby.Revision;
    Local->ServerLobbyAction(EPaddleLobbyAction::Loaded, AppliedRevision, {});
}

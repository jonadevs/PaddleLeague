#include "PaddleLan.h"
#include "PaddleOnline.h"

#include "Engine/World.h"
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
    DOREPLIFETIME(APaddleLanState, Blue);
    DOREPLIFETIME(APaddleLanState, Orange);
    DOREPLIFETIME(APaddleLanState, Ball);
    DOREPLIFETIME(APaddleLanState, Score);
    DOREPLIFETIME(APaddleLanState, RematchVotes);
    DOREPLIFETIME(APaddleLanState, Frame);
    DOREPLIFETIME(APaddleLanState, AvailablePads);
    DOREPLIFETIME(APaddleLanState, LastTouch);
}

void APaddleLanState::Publish(APaddleGameMode& Game, APaddleCar* Host, APaddleCar* Guest)
{
    Blue = Host;
    Orange = Guest;
    Ball = Game.GetBall();
    Score.Capture(Game);
    if (!Host || !Guest || !Ball) return;
    LastTouch = Ball->LastTouchTime < 0 ? 0 : Ball->bOrangeTouch ? 2 : 1;
    const APaddleArena& Arena = *Game.GetArena();
    check(Arena.NumBoostPads() <= 64);
    AvailablePads = 0;
    for (int32 I = 0; I < Arena.NumBoostPads(); ++I)
        if (Arena.IsPadAvailable(I)) AvailablePads |= uint64(1) << I;
}

bool APaddleLanState::SetVisualStyle(EPaddleVisualStyle Wanted, const FPaddleGraphicsDetail& Detail)
{
    return APaddleCourtStyle::Swap(Wanted, Detail, ClientArena, ClientStyle, Blue, Orange, Ball);
}

void APaddleLanState::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
#if WITH_DEV_AUTOMATION_TESTS
    static const bool bSmoke = FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"));
    if (bSmoke) RunSmokeTest();
#endif
    if (HasAuthority() || !IsValid(Blue) || !IsValid(Orange) || !IsValid(Ball)) return;
    if (!bReady)
    {
        auto* Player = Cast<APaddlePlayerController>(Orange->GetController());
        if (!Player || !Player->IsLocalController() || Player->GetPawn() != Orange ||
            !Blue->HasActorBegunPlay() || !Orange->HasActorBegunPlay() || !Ball->HasActorBegunPlay()) return;
        Orange->SetOrange();
        ClientArena = GetWorld()->SpawnActor<APaddleArena>();
        const auto& Prefs = Player->GetPreferences();
        const auto Wanted = Prefs.VisualStyle == FPaddlePreferences::NoStyleChosen
            ? APaddleGameMode::DefaultVisualStyle : static_cast<EPaddleVisualStyle>(Prefs.VisualStyle);
        if (!SetVisualStyle(Wanted, PaddleGraphics::Resolve(Prefs.GetGraphics(Wanted), Wanted)))
            SetVisualStyle(EPaddleVisualStyle::Classic, {});
        StartPrediction();
        if (auto* Online = UPaddleOnline::Get(GetWorld())) Online->Arrived();
        Player->ServerLanReady();
        UE_LOG(LogTemp, Display, TEXT("LAN guest ready"));
    }
    Ball->bOrangeTouch = LastTouch == 2;
    for (int32 I = 0; I < ClientArena->NumBoostPads(); ++I)
        ClientArena->BoostPads[I].bAvailable = (AvailablePads & (uint64(1) << I)) != 0;
    if (LastPhase != Score.Phase && Score.Phase == EDuelPhase::Goal) Orange->PlayGoal();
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
    if (InputElapsed >= 1.f / 60 || SentJumps != Input.JumpPresses)
    {
        InputElapsed = FMath::Fmod(InputElapsed, 1.f / 60);
        SentJumps = Input.JumpPresses;
        auto Pack = [](double Axis) { return int8(FMath::RoundToInt(FMath::Clamp(Axis, -1., 1.) * 127)); };
        const uint8 Buttons = uint8(Input.bFreeRoll) | Input.bPowerslide << 1 | Input.bBoost << 2 | Input.bJumpHeld << 3;
        ServerDrive(++InputSequence, Pack(Input.Throttle), Pack(Input.Steering), Pack(Input.Pitch), Pack(Input.Roll), Buttons, SentJumps);
    }
    // Local control runs every frame, including frames between outgoing packets.
    if (auto* Lan = GetWorld()->GetGameState<APaddleLanState>()) Lan->Predict(Input, InputSequence);
}

void APaddlePlayerController::ServerDrive_Implementation(uint16 Sequence, int8 Throttle, int8 Steering, int8 Pitch,
    int8 Roll, uint8 Buttons, uint32 JumpCount)
{
    auto* Car = Cast<APaddleCar>(GetPawn());
    if (!Car || !Car->IsOrange() || IsLocalController() || !IsLan() || int16(Sequence - InputSequence) <= 0) return;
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
    Car->ReceiveControls(Input);
}

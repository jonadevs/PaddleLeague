#include "PaddleLan.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PaddleArena.h"
#include "PaddleAudio.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"

void FPaddlePose::Capture(const FTransform& Pose)
{
    Position = Pose.GetLocation();
    Rotation = Pose.Rotator();
}

void FPaddlePose::Show(AActor& Actor, float Delta, bool bSnap) const
{
    const FVector From = Actor.GetActorLocation();
    const double Alpha = bSnap || FVector::DistSquared(From, Position) > FMath::Square(500.)
        ? 1. : 1. - FMath::Exp(-65. * Delta);
    Actor.SetActorLocationAndRotation(FMath::Lerp(From, FVector(Position), Alpha),
        FQuat::Slerp(Actor.GetActorQuat(), Rotation.Quaternion(), Alpha));
}

void FPaddleCarView::Capture(const APaddleCar& Car)
{
    Pose.Capture(Car.IsOut() ? Car.WreckPose : Car.GetActorTransform());
    Velocity = Car.GetVelocity();
    Preview = Car.RespawnPreview;
    Respawn = Car.RespawnSteps;
    Boost = FMath::RoundToInt(Car.BoostCharge);
    Jump = Car.JumpSerial;
    Steering = FMath::RoundToInt(Car.StepControls.Steering * 127.);
    bBoosting = Car.bBoosting;
    bSupersonic = Car.IsSupersonic();
    bOnGround = Car.IsDriving();
}

void FPaddleCarView::Show(APaddleCar& Car, float Delta, bool bSnap) const
{
    const bool bOut = Respawn > 0;
    bSnap |= bOut != Car.bOut;
    Pose.Show(Car, Delta, bSnap);
    Car.DisplayVelocity = Velocity;
    Car.RespawnPreview = Preview;
    Car.RespawnSteps = Respawn;
    Car.bOut = bOut;
    if (bOut) Car.WreckPose = Car.GetActorTransform();
    Car.SetActorHiddenInGame(bOut);
    Car.BoostCharge = Boost;
    if (!Car.IsOrange()) Car.Controls.Steering = Steering / 127.;
    if (Car.JumpSerial != Jump && !bSnap)
    {
        const FVector Up = Car.GetActorUpVector();
        Car.SpawnJumpBurst(Car.GetActorLocation() - Up * APaddleCar::RideHeight, Up, 1.);
        if (Car.IsOrange()) Car.CourtAudio->Inputs->Jump.Store(1.f);
    }
    Car.JumpSerial = Jump;
    Car.bBoosting = bBoosting;
    Car.bSupersonic = bSupersonic;
    Car.bOnGround = bOnGround;
    if (bSnap) Car.ResetPresentation();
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
    DOREPLIFETIME(APaddleLanState, HostView);
    DOREPLIFETIME(APaddleLanState, GuestView);
    DOREPLIFETIME(APaddleLanState, BallPose);
    DOREPLIFETIME(APaddleLanState, AvailablePads);
    DOREPLIFETIME(APaddleLanState, LastTouch);
    DOREPLIFETIME(APaddleLanState, Round);
}

void APaddleLanState::Publish(APaddleGameMode& Game, APaddleCar* Host, APaddleCar* Guest)
{
    Blue = Host;
    Orange = Guest;
    Ball = Game.GetBall();
    if (Game.GetPhase() == EDuelPhase::Countdown && Score.Phase != EDuelPhase::Countdown) ++Round;
    Score.Capture(Game);
    if (!Host || !Guest || !Ball) return;
    HostView.Capture(*Host);
    GuestView.Capture(*Guest);
    BallPose.Capture(Ball->GetActorTransform());
    LastTouch = Ball->LastTouchTime < 0 ? 0 : Ball->bOrangeTouch ? 2 : 1;
    HitSerial = Ball->HitSerial;
    HitStrength = Ball->HitStrength;
    BounceSerial = Ball->BounceSerial;
    BounceStrength = Ball->BounceStrength;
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
        Player->ServerLanReady();
        UE_LOG(LogTemp, Display, TEXT("LAN guest ready"));
    }
    const bool bSnap = !bReady || ShownRound != Round;
    HostView.Show(*Blue, DeltaSeconds, bSnap);
    GuestView.Show(*Orange, DeltaSeconds, bSnap);
    BallPose.Show(*Ball, DeltaSeconds, bSnap);
    Ball->LastTouchTime = LastTouch ? GetWorld()->GetTimeSeconds() : -1;
    Ball->bOrangeTouch = LastTouch == 2;
    if (!bSnap && Ball->HitSerial != HitSerial)
    {
        Orange->PlayContact(HitStrength * (Ball->bOrangeTouch ? 1. : 0.45));
        if (HitStrength >= 1100) Ball->FlashTime = GetWorld()->GetTimeSeconds();
    }
    if (!bSnap && Ball->BounceSerial != BounceSerial)
        Orange->PlayBounce(BounceStrength, BallPose.Position);
    Ball->HitSerial = HitSerial;
    Ball->BounceSerial = BounceSerial;
    for (int32 I = 0; I < ClientArena->NumBoostPads(); ++I)
        ClientArena->BoostPads[I].bAvailable = (AvailablePads & (uint64(1) << I)) != 0;
    if (LastPhase != Score.Phase && Score.Phase == EDuelPhase::Goal) Orange->PlayGoal();
    LastPhase = Score.Phase;
    ShownRound = Round;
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
    if (InputElapsed < 1.f / 60 && SentJumps == Input.JumpPresses) return;
    InputElapsed = FMath::Fmod(InputElapsed, 1.f / 60);
    SentJumps = Input.JumpPresses;
    auto Pack = [](double Axis) { return int8(FMath::RoundToInt(FMath::Clamp(Axis, -1., 1.) * 127)); };
    const uint8 Buttons = uint8(Input.bFreeRoll) | Input.bPowerslide << 1 | Input.bBoost << 2 | Input.bJumpHeld << 3;
    ServerDrive(++InputSequence, Pack(Input.Throttle), Pack(Input.Steering), Pack(Input.Pitch), Pack(Input.Roll), Buttons, SentJumps);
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
    Input.JumpPresses = JumpCount;
    Car->ReceiveControls(Input);
}

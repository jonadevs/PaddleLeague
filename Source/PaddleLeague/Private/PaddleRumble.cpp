#include "PaddleRumble.h"

#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/IInputInterface.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePlayStation.h"
#include "PaddlePlayerController.h"

namespace
{
    TAutoConsoleVariable<float> CVarVibration(TEXT("Paddle.Vibration"), .6f,
        TEXT("Strength of controller vibration, from 0 (off) to 1."), ECVF_Default);

    struct FFeel
    {
        float Low, High; // share of each motor
        double Gap;      // seconds before the same kind may start again, unless it is clearly stronger
    };
    constexpr FFeel Feels[] = {
        {.9f, 1.f, .1},    // ball hit
        {.85f, .5f, .2},   // car bump
        {1.f, 1.f, .3},    // demolition
        {.12f, .7f, .25},  // boost start
        {.7f, .25f, .2},   // landing
        {1.f, .65f, 1.},   // goal
        {.9f, 1.f, .1}};   // sample, as a full ball hit
    static_assert(UE_ARRAY_COUNT(Feels) == int32(EPaddleRumble::Count));
}

void FPaddleRumble::Play(EPaddleRumble Kind, double Strength, double Seconds)
{
    Strength = FMath::Min(Strength, 1.);
    if (!(Strength > 0.) || !(Seconds > 0.)) return;
    const int32 Index = int32(Kind);
    if (Clock - LastPlayed[Index] < Feels[Index].Gap && Strength < LastStrength[Index] + .2) return;
    LastPlayed[Index] = Clock;
    LastStrength[Index] = Strength;
    // A free place, else the pulse nearest its end.
    FPulse* Slot = &Pulses[0];
    for (FPulse& Pulse : Pulses)
    {
        if (Pulse.Kind == EPaddleRumble::Count) { Slot = &Pulse; break; }
        if (Pulse.Length - Pulse.Age < Slot->Length - Slot->Age) Slot = &Pulse;
    }
    *Slot = {Kind, Strength, FMath::Min(Seconds, 2.), 0.};
}

void FPaddleRumble::Stop(IPaddleRumbleDevice& Device)
{
    for (FPulse& Pulse : Pulses) Pulse = {};
    if (Running != EPaddlePad::None) Device.Send(Running, 0.f, 0.f);
    Running = EPaddlePad::None;
}

bool FPaddleRumble::IsIdle() const
{
    for (const FPulse& Pulse : Pulses)
        if (Pulse.Kind != EPaddleRumble::Count) return false;
    return true;
}

void FPaddleRumble::Update(double Seconds, EPaddlePad Pad, bool bSuspended, double Master, IPaddleRumbleDevice& Device)
{
    Clock += FMath::Max(Seconds, 0.);
    Master = FMath::IsFinite(Master) ? FMath::Clamp(Master, 0., 1.) : 0.;
    if (Pad == EPaddlePad::None || bSuspended || Master <= 0.) return Stop(Device);
    if (Running != EPaddlePad::None && Running != Pad)
    {
        // The player picked up another controller. Leave nothing running on the old one.
        Device.Send(Running, 0.f, 0.f);
        Running = EPaddlePad::None;
    }
    // Overlapping pulses take the stronger one, so a goal under a hard hit never saturates into one long buzz.
    double Low = 0., High = 0.;
    for (FPulse& Pulse : Pulses)
    {
        if (Pulse.Kind == EPaddleRumble::Count) continue;
        if (Pulse.Age >= Pulse.Length)
        {
            Pulse = {};
            continue;
        }
        // Full for the first third, then an even fall. The motors need the start to spin up.
        const double Level = Pulse.Strength * FMath::Min(1., (1. - Pulse.Age / Pulse.Length) * 1.5);
        Low = FMath::Max(Low, Level * Feels[int32(Pulse.Kind)].Low);
        High = FMath::Max(High, Level * Feels[int32(Pulse.Kind)].High);
        Pulse.Age += FMath::Max(Seconds, 0.);
    }
    if (Low > 0. || High > 0.)
    {
        Running = Pad;
        Device.Send(Pad, float(Low * Master), float(High * Master));
    }
    else if (Running != EPaddlePad::None) Stop(Device);
}

// Xbox pads use Unreal's force feedback, PlayStation pads the project's SDL session.
struct FPaddleRumbleOutput final : IPaddleRumbleDevice
{
    TWeakObjectPtr<APaddlePlayerController> Player;
    FDynamicForceFeedbackHandle Heavy = 0, Light = 0;

    void Send(EPaddlePad Pad, float Low, float High) override
    {
        APaddlePlayerController* Owner = Player.Get();
        if (Pad == EPaddlePad::PlayStation)
        {
            if (Owner) FPaddlePlayStation::Rumble(*Owner, Low, High);
            return;
        }
        if (Low <= 0.f && High <= 0.f)
        {
            if (Owner)
            {
                Owner->PlayDynamicForceFeedback(0.f, 0.f, true, false, true, false, EDynamicForceFeedbackAction::Stop, Heavy);
                Owner->PlayDynamicForceFeedback(0.f, 0.f, false, true, false, true, EDynamicForceFeedbackAction::Stop, Light);
            }
            // The controller object may not tick again (level change), so silence the motors here as well.
            if (FSlateApplication::IsInitialized())
                if (IInputInterface* Input = FSlateApplication::Get().GetInputInterface())
                    Input->SetForceFeedbackChannelValues(0, FForceFeedbackValues());
            return;
        }
        if (!Owner) return;
        if (Owner->GetWorld()->IsPaused())
        {
            // The player controller only mixes its own effects while the game runs. In a paused menu, write the
            // motors directly. This runs after the controller has written its zeroes for the frame.
            FForceFeedbackValues Values;
            Values.LeftLarge = Values.RightLarge = Low;
            Values.LeftSmall = Values.RightSmall = High;
            if (FSlateApplication::IsInitialized())
                if (IInputInterface* Input = FSlateApplication::Get().GetInputInterface())
                    Input->SetForceFeedbackChannelValues(0, Values);
            return;
        }
        // Short and restarted every frame, so vibration also ends by itself if these calls ever stop.
        Heavy = Owner->PlayDynamicForceFeedback(Low, .2f, true, false, true, false, EDynamicForceFeedbackAction::Start, Heavy);
        Light = Owner->PlayDynamicForceFeedback(High, .2f, false, true, false, true, EDynamicForceFeedbackAction::Start, Light);
    }
};

float UPaddleRumble::Master() { return CVarVibration.GetValueOnGameThread(); }

void UPaddleRumble::SetMaster(int32 Percent, bool bByPlayer)
{
    const float Value = .01f * FMath::Clamp(Percent, 0, 100);
    if (bByPlayer) CVarVibration->SetWithCurrentPriority(Value);
    else CVarVibration->Set(Value, ECVF_SetByGameSetting);
}

void UPaddleRumble::Sample(const APaddlePlayerController& Player)
{
    auto* Self = Player.GetWorld()->GetSubsystem<UPaddleRumble>();
    if (!Self) return;
    Self->Engine.Sample();
    Self->SampleLeft = .3;
}

EPaddlePad UPaddleRumble::PadOf(const APaddlePlayerController& Player)
{
    if (!Player.UsesMenuGamepad()) return EPaddlePad::None;
    return Player.UsesPlayStation() ? EPaddlePad::PlayStation : EPaddlePad::Xbox;
}

bool UPaddleRumble::IsSuspended(const APaddlePlayerController& Player, bool bFocused)
{
    const UWorld* World = Player.GetWorld();
    const auto* Car = Cast<APaddleCar>(Player.GetPawn());
    if (!bFocused || !World || World->IsPaused() || !Car || Car->IsBotDriver()) return true;
    if (Player.IsHome() || Player.InLobby() || Player.IsControlsMenuOpen() || Player.IsFreePlayPaused()) return true;
    if (Player.Replay.Active() || Player.Cinema.Active()) return true;
    const auto* Lan = World->GetGameState<APaddleLanState>();
    const auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    return (Lan ? Lan->Score.Phase : Game ? Game->GetPhase() : EDuelPhase::Training) == EDuelPhase::Replay;
}

UPaddleRumble* UPaddleRumble::For(const APaddleCar& Car)
{
    const UWorld* World = Car.GetWorld();
    return World ? World->GetSubsystem<UPaddleRumble>() : nullptr;
}

void UPaddleRumble::BallHit(const APaddleCar& Mine, double Strength)
{
    if (auto* Self = For(Mine)) Self->Engine.BallHit(.12 + .88 * Strength, FMath::Lerp(.06, .3, Strength));
}

void UPaddleRumble::Bump(const APaddleCar& Hitter, const APaddleCar& Other, double Speed)
{
    auto* Self = For(Hitter);
    const APaddleCar* Mine = Self ? Self->Driven.Get() : nullptr;
    if (Mine && (Mine == &Hitter || Mine == &Other)) Self->Engine.CarBump(.75 * FMath::SmoothStep(150., 2300., Speed));
}

void UPaddleRumble::Demolition(const APaddleCar& Victim, const FVector& Point)
{
    auto* Self = For(Victim);
    const APaddleCar* Mine = Self ? Self->Driven.Get() : nullptr;
    if (!Mine) return;
    if (Mine == &Victim) Self->Engine.Demolition(1.);
    // The host names no attacker. An opponent at demolition speed right at the wreck is the one.
    else if (Mine->IsSupersonic() && Mine->IsOrange() != Victim.IsOrange()
        && FVector::DistSquared(Mine->GetActorLocation(), Point) < FMath::Square(700.)) Self->Engine.Demolition(.8, .35);
}

void UPaddleRumble::Goal(const APaddleCar& Mine)
{
    if (auto* Self = For(Mine)) Self->Engine.Goal();
}

void UPaddleRumble::Feel(const APaddleCar& Car, double Seconds)
{
    if (Driven != &Car)
    {
        Driven = &Car;
        AirTime = Closing = 0.;
        bBoosting = Car.IsBoosting();
    }
    // Read from the shown car once a frame. Settling cars were placed there, they did not land.
    if (Car.IsOut() || Car.FormStep || Car.IsSettling()) AirTime = 0.;
    else if (!Car.IsDriving())
    {
        AirTime += Seconds;
        Closing = -Car.GetVelocity().Dot(Car.GetActorUpVector());
    }
    else
    {
        if (AirTime > .2) Engine.Landing(.8 * FMath::SmoothStep(260., 1400., Closing));
        AirTime = 0.;
    }
    const bool bNow = Car.IsBoosting() && !Car.IsOut();
    if (bNow && !bBoosting) Engine.BoostStart();
    bBoosting = bNow;
}

void UPaddleRumble::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
    if (!Output) Output = MakeShared<FPaddleRumbleOutput>();
    if (!Player || !Player->IsLocalController()) return Engine.Stop(*Output);
    Output->Player = Player;
    const bool bFocused = FApp::HasFocus();
    const bool bStill = IsSuspended(*Player, bFocused);
    const bool bSuspended = bStill && !IsSampling(bFocused);
    SampleLeft = FMath::Max(0., SampleLeft - DeltaTime);
    if (bStill) Driven = nullptr;
    else Feel(*CastChecked<APaddleCar>(Player->GetPawn()), DeltaTime);
    Engine.Update(DeltaTime, PadOf(*Player), bSuspended, Master(), *Output);
}

void UPaddleRumble::Deinitialize()
{
    if (Output) Engine.Stop(*Output);
    Output.Reset();
    Super::Deinitialize();
}

TStatId UPaddleRumble::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPaddleRumble, STATGROUP_Tickables);
}

bool UPaddleRumble::DoesSupportWorldType(const EWorldType::Type Type) const
{
    return Type == EWorldType::Game || Type == EWorldType::PIE;
}

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PaddleRumble.generated.h"

class APaddleCar;
class APaddlePlayerController;

// Which driver reaches the local player's last-used controller.
enum class EPaddlePad : uint8 { None, Xbox, PlayStation };

enum class EPaddleRumble : uint8 { BallHit, CarBump, Demolition, BoostStart, Landing, Goal, Sample, Count };

// The real controller, or a fake one in tests. Low drives the heavy motor and High the light one, both 0..1.
struct IPaddleRumbleDevice
{
    virtual ~IPaddleRumbleDevice() = default;
    virtual void Send(EPaddlePad Pad, float Low, float High) = 0;
};

// Mixes short pulses for one controller. No engine state, so a test can drive it with a fake device.
class FPaddleRumble
{
public:
    // Strength 0..1 and length in seconds. Weak or repeated events are dropped rather than queued.
    void BallHit(double Strength, double Seconds) { Play(EPaddleRumble::BallHit, Strength, Seconds); }
    void CarBump(double Strength, double Seconds = .2) { Play(EPaddleRumble::CarBump, Strength, Seconds); }
    void Demolition(double Strength, double Seconds = .5) { Play(EPaddleRumble::Demolition, Strength, Seconds); }
    void BoostStart(double Strength = .45, double Seconds = .12) { Play(EPaddleRumble::BoostStart, Strength, Seconds); }
    void Landing(double Strength, double Seconds = .14) { Play(EPaddleRumble::Landing, Strength, Seconds); }
    void Goal(double Strength = .85, double Seconds = .7) { Play(EPaddleRumble::Goal, Strength, Seconds); }
    // Shown while the player changes the strength in Settings.
    void Sample(double Seconds = .22) { Play(EPaddleRumble::Sample, 1., Seconds); }

    // Once a frame, also while the game is paused. Without a pad or while suspended everything ends at once and
    // the pad that was running is told to stop. Master scales the result, 0..1.
    void Update(double Seconds, EPaddlePad Pad, bool bSuspended, double Master, IPaddleRumbleDevice& Device);
    void Stop(IPaddleRumbleDevice& Device);
    bool IsIdle() const;

private:
    struct FPulse
    {
        EPaddleRumble Kind = EPaddleRumble::Count;
        double Strength = 0., Length = 0., Age = 0.;
    };
    FPulse Pulses[8];
    double Clock = 0.;
    double LastPlayed[int32(EPaddleRumble::Count)] = {-10., -10., -10., -10., -10., -10., -10.};
    double LastStrength[int32(EPaddleRumble::Count)] = {};
    EPaddlePad Running = EPaddlePad::None;
    void Play(EPaddleRumble Kind, double Strength, double Seconds);
};

// Feels the local player's own car: one per world, so leaving a level always ends the vibration.
UCLASS()
class UPaddleRumble : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    // Hooks for game code. Each does nothing unless the event is the local player's.
    static void BallHit(const APaddleCar& Mine, double Strength);
    static void Bump(const APaddleCar& Hitter, const APaddleCar& Other, double Speed);
    static void Demolition(const APaddleCar& Victim, const FVector& Point);
    static void Goal(const APaddleCar& Mine);

    // The console variable Paddle.Vibration, 0..1.
    static float Master();
    // The saved setting. A value from the console or the command line outranks it on load, but not once the player
    // moves the slider.
    static void SetMaster(int32 Percent, bool bByPlayer);
    // One pulse at the current strength, also in menus, where everything else is still.
    static void Sample(const APaddlePlayerController& Player);
    static EPaddlePad PadOf(const APaddlePlayerController& Player);
    // True while the sample from Settings may run: in focus, whatever the menu.
    bool IsSampling(bool bFocused) const { return bFocused && SampleLeft > 0.; }
    // Paused, in a menu, watching a replay, out of focus or not driving.
    static bool IsSuspended(const APaddlePlayerController& Player, bool bFocused);

    FPaddleRumble Engine;

    void Tick(float DeltaTime) override;
    bool IsTickableWhenPaused() const override { return true; }
    TStatId GetStatId() const override;
    void Deinitialize() override;

protected:
    bool DoesSupportWorldType(const EWorldType::Type Type) const override;

private:
    static UPaddleRumble* For(const APaddleCar& Car);
    void Feel(const APaddleCar& Car, double Seconds);
    TWeakObjectPtr<const APaddleCar> Driven;
    double SampleLeft = 0.;
    TSharedPtr<struct FPaddleRumbleOutput> Output;
    double AirTime = 0.;
    double Closing = 0.;
    bool bBoosting = false;
};

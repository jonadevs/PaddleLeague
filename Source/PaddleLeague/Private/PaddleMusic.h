#pragma once

#include "CoreMinimal.h"
#include "PaddleGameMode.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "PaddleMusic.generated.h"

class APaddlePlayerController;
class UAudioComponent;
class USoundWave;

// The two pieces rendered by Tools/Audio/RenderMusic.py. They share D major and 96 BPM.
enum class EPaddleMusic : uint8 { None, Menu, LastMinute };

// What decides the music, read once a frame. Plain values, so tests can go through every case.
struct FPaddleMusicScene
{
    static constexpr double LastSeconds = 60.;

    // Home with all its pages, the Garage, Career from results or the lobby.
    bool bMenu = false;
    // A paused match, a goal replay or a cutscene.
    bool bHeld = false;
    // Tutorial lessons and challenges.
    bool bGuided = false;
    // Online this is the replicated score, so every PC follows the host's clock.
    EDuelPhase Phase = EDuelPhase::Training;
    double Clock = 300.;
    bool bOvertime = false;

    static FPaddleMusicScene Read(const APaddlePlayerController& Player);
    EPaddleMusic Wanted() const;
    // Seconds into the last-minute piece. It lasts one minute, so its last bar ends with the clock on every PC.
    double LayerPosition() const;
};

// How loud each piece is, 0..1, apart from the sliders. No engine state.
class FPaddleMusicFade
{
public:
    void Update(double Seconds, EPaddleMusic Wanted, bool bWhistle);
    float Gain(EPaddleMusic Piece) const { return FMath::SmoothStep(0.f, 1.f, float(Level(Piece))); }
    double Level(EPaddleMusic Piece) const { return Piece == EPaddleMusic::None ? 0. : Levels[int32(Piece) - 1]; }

private:
    double Levels[2] = {};
};

// Plays the music. One per game, so a piece carries on through page changes and level loads.
UCLASS()
class UPaddleMusic : public UGameInstanceSubsystem, public FTickableGameObject
{
    GENERATED_BODY()

public:
    // Under the engine and the ball at every slider position.
    static constexpr float LastMinuteGain = .36f;

    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

    void Tick(float DeltaTime) override;
    ETickableTickType GetTickableTickType() const override { return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Always; }
    bool IsTickableWhenPaused() const override { return true; }
    UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }
    TStatId GetStatId() const override;

    EPaddleMusic Playing() const { return Current; }
    const FPaddleMusicFade& GetFade() const { return Fade; }
    // The volume sent to the mixer: fade, piece, Music slider and Master slider.
    float Volume(EPaddleMusic Piece) const;
    USoundWave* Track(EPaddleMusic Piece) const;
    // Null without an audio device.
    UAudioComponent* Voice(EPaddleMusic Piece) const;
    // How often a piece had to be started, to check that menus never restart it.
    int32 Starts(EPaddleMusic Piece) const { return StartCount[int32(Piece) - 1]; }

private:
    void Drive(EPaddleMusic Piece, double Seconds, double Position);

    UPROPERTY(Transient)
    TObjectPtr<USoundWave> Tracks[2];
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> Voices[2];
    FPaddleMusicFade Fade;
    EPaddleMusic Current = EPaddleMusic::None;
    float Slider = 0.f;
    bool bOn[2] = {};
    float Sent[2] = {-1.f, -1.f};
    int32 StartCount[2] = {};
    double RetryAt[2] = {};
    // Where the menu piece picks up after a drive.
    double MenuPosition = 0.;
};

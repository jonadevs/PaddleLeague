#include "PaddleMusic.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"
#include "Sound/SoundWave.h"

DEFINE_LOG_CATEGORY_STATIC(LogPaddleMusic, Log, All);

namespace
{
    // Seconds from silence to full and back.
    constexpr double MenuIn = 2.2, MenuOut = 1.1;
    constexpr double LayerIn = 5., LayerOut = .8, WhistleOut = .2;
}

FPaddleMusicScene FPaddleMusicScene::Read(const APaddlePlayerController& Player)
{
    FPaddleMusicScene Scene;
    const UWorld* World = Player.GetWorld();
    const auto* Lan = World->GetGameState<APaddleLanState>();
    const auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    // The camera is already on its way to the car while the menu still counts as open.
    Scene.bMenu = (Player.IsHome() && !Player.IsLeavingHome()) || Player.IsGarage() ||
        Player.IsViewingCareer() || Player.InLobby();
    Scene.bHeld = World->IsPaused() || Player.Replay.Active() || Player.Cinema.Active();
    Scene.bGuided = Player.InGuidedPractice();
    if (Lan)
    {
        Scene.Phase = Lan->Score.Phase;
        Scene.Clock = Lan->Score.Clock;
        Scene.bOvertime = Lan->Score.bOvertime;
        // Joining: the lobby opens as soon as its first state has arrived. Driving in the warm-up is quiet, like a match.
        Scene.bMenu |= Scene.Phase == EDuelPhase::Training && !Lan->OnPitch(Lan->LocalSeat());
    }
    else if (Game)
    {
        Scene.Phase = Game->GetPhase();
        Scene.Clock = Game->GetClock();
        Scene.bOvertime = Game->IsOvertime();
    }
    return Scene;
}

EPaddleMusic FPaddleMusicScene::Wanted() const
{
    if (bMenu) return EPaddleMusic::Menu;
    // Playing is the only phase in which the clock runs. Kickoffs, goals and replays stay quiet.
    if (Phase != EDuelPhase::Playing || bHeld || bGuided) return EPaddleMusic::None;
    return bOvertime || Clock <= LastSeconds ? EPaddleMusic::LastMinute : EPaddleMusic::None;
}

double FPaddleMusicScene::LayerPosition() const
{
    return bOvertime ? FMath::Fmod(FMath::Max(Clock, 0.), LastSeconds) : FMath::Clamp(LastSeconds - Clock, 0., LastSeconds - .01);
}

void FPaddleMusicFade::Update(double Seconds, EPaddleMusic Wanted, bool bWhistle)
{
    const auto Move = [Seconds](double& Level, bool bOn, double In, double Out)
    {
        Level = FMath::Clamp(Level + Seconds / (bOn ? In : -Out), 0., 1.);
    };
    Move(Levels[0], Wanted == EPaddleMusic::Menu, MenuIn, MenuOut);
    Move(Levels[1], Wanted == EPaddleMusic::LastMinute, LayerIn, bWhistle ? WhistleOut : LayerOut);
}

void UPaddleMusic::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    // Only the first chunk loads with the asset. The rest streams while it plays.
    Tracks[0] = LoadObject<USoundWave>(nullptr, TEXT("/Game/PaddleLeague/Music/Menu.Menu"));
    Tracks[1] = LoadObject<USoundWave>(nullptr, TEXT("/Game/PaddleLeague/Music/LastMinute.LastMinute"));
}

void UPaddleMusic::Deinitialize()
{
    for (TObjectPtr<UAudioComponent>& Voice : Voices)
    {
        if (Voice) Voice->Stop();
        Voice = nullptr;
    }
    Super::Deinitialize();
}

USoundWave* UPaddleMusic::Track(EPaddleMusic Piece) const { return Piece == EPaddleMusic::None ? nullptr : Tracks[int32(Piece) - 1].Get(); }
UAudioComponent* UPaddleMusic::Voice(EPaddleMusic Piece) const { return Piece == EPaddleMusic::None ? nullptr : Voices[int32(Piece) - 1].Get(); }

float UPaddleMusic::Volume(EPaddleMusic Piece) const
{
    return Slider * Fade.Gain(Piece) * (Piece == EPaddleMusic::LastMinute ? LastMinuteGain : 1.f);
}

void UPaddleMusic::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    const auto* Player = World && World->HasBegunPlay() ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    // Between levels nobody has decided yet. Carry on as before.
    if (!Player || !Player->IsLocalController()) return;

    const FPaddleMusicScene Scene = FPaddleMusicScene::Read(*Player);
    const EPaddleMusic Wanted = Scene.Wanted();
    // A new level opens its menu or lobby within its first moments. Don't dip before it does.
    const bool bOpening = Current == EPaddleMusic::Menu && Wanted == EPaddleMusic::None && World->GetTimeSeconds() < .5;
    if (!bOpening && Current != Wanted)
    {
        static const TCHAR* Names[] = {TEXT("none"), TEXT("menu"), TEXT("last minute")};
        UE_LOG(LogPaddleMusic, Display, TEXT("Playing %s, match clock %.2f%s"), Names[int32(Wanted)], Scene.Clock, Scene.bOvertime ? TEXT(" in overtime") : TEXT(""));
        Current = Wanted;
    }

    // Real time: menus pause the game. A loading hitch must not swallow a fade.
    const double Seconds = FMath::Max(0., FApp::GetDeltaTime());
    Fade.Update(FMath::Min(Seconds, .1), Current, Scene.Phase == EDuelPhase::Finished);
    const TArray<int32>& Levels = Player->GetPreferences().Volume;
    Slider = Levels.IsValidIndex(FPaddlePreferences::MusicVolume) ? .0001f * Levels[0] * Levels[FPaddlePreferences::MusicVolume] : 0.f;

    Drive(EPaddleMusic::Menu, Seconds, MenuPosition);
    if (bOn[0] && Tracks[0]) MenuPosition = FMath::Fmod(MenuPosition + Seconds, FMath::Max(1., double(Tracks[0]->Duration)));
    Drive(EPaddleMusic::LastMinute, Seconds, Scene.LayerPosition());
}

void UPaddleMusic::Drive(EPaddleMusic Piece, double Seconds, double Position)
{
    const int32 Index = int32(Piece) - 1;
    TObjectPtr<UAudioComponent>& Voice = Voices[Index];
    const float Level = Volume(Piece);
    if (Level <= 0.f)
    {
        // Silent music costs nothing: no voice, no decoding, no streaming.
        if (bOn[Index] && Voice) Voice->Stop();
        bOn[Index] = false;
        Sent[Index] = -1.f;
        return;
    }
    if (!bOn[Index])
    {
        bOn[Index] = true;
        ++StartCount[Index];
        RetryAt[Index] = 0.;
    }
    if (!Tracks[Index]) return;
    if (!Voice || !Voice->IsPlaying())
    {
        // The output can be missing or lost. Try again now and then, never every frame.
        const double Now = FPlatformTime::Seconds();
        if (Now < RetryAt[Index]) return;
        RetryAt[Index] = Now + 1.;
        if (!Voice) Voice = UGameplayStatics::CreateSound2D(GetWorld(), Tracks[Index], Level, 1.f, 0.f, nullptr, true, false);
        if (!Voice) return;
        Voice->SetVolumeMultiplier(Level);
        Voice->Play(float(Position));
        Sent[Index] = Level;
    }
    else if (Sent[Index] != Level)
    {
        Voice->SetVolumeMultiplier(Level);
        Sent[Index] = Level;
    }
}

TStatId UPaddleMusic::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPaddleMusic, STATGROUP_Tickables);
}

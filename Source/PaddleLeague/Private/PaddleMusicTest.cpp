#if WITH_DEV_AUTOMATION_TESTS

#include "AudioDecompress.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PaddleAudio.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleChampionship.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddleMusic.h"
#include "PaddlePlayerController.h"
#include "RenderTimer.h"
#include "Sound/SoundWave.h"
#include "Tests/AutomationCommon.h"
#if WITH_EDITOR
#include "Interfaces/IAudioFormat.h"
#endif

ISoundGeneratorPtr MakePaddleReviewMixer(const UPaddleAudio& Audio);

namespace
{
    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleMusicStep, TFunction<bool()>, RunStep);

    using FMusicPlayer = APaddlePlayerController;

    void Press(FMusicPlayer& Player, FKey Key)
    {
        for (const EInputEvent Event : {IE_Pressed, IE_Released})
            Player.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), Key, Event, FPlatformTime::Cycles64()));
    }

    double Decibels(double Value) { return 20. * FMath::LogX(10., FMath::Max(Value, 1e-9)); }

#if WITH_EDITOR
    // GetRuntimeFormat names a default codec in a run without sound.
    FName AssetFormat(const USoundWave& Wave) { return Audio::ToName(Wave.GetSoundAssetCompressionType()); }

    // The whole piece as the game's decoder returns it, interleaved, and then the first second once more after the loop.
    bool Decode(USoundWave& Wave, TArray<int16>& Samples, FSoundQualityInfo& Info, double& Seconds)
    {
        FModuleManager::Get().LoadModule(TEXT("RadAudioDecoder"));
        const FName Format = AssetFormat(Wave);
        FByteBulkData* Bulk = Wave.GetCompressedData(Format);
        TUniquePtr<ICompressedAudioInfo> Decoder(IAudioInfoFactoryRegistry::Get().Create(Format));
        if (!Bulk || !Decoder || !Bulk->GetBulkDataSize()) return false;
        const uint8* Bytes = static_cast<const uint8*>(Bulk->LockReadOnly());
        const bool bHeader = Decoder->ReadCompressedInfo(Bytes, Bulk->GetBulkDataSize(), &Info);
        if (bHeader)
        {
            const int32 Whole = Info.SampleDataSize / sizeof(int16);
            Samples.SetNumZeroed(Whole + Info.SampleRate * Info.NumChannels);
            const double Start = FPlatformTime::Seconds();
            Decoder->ReadCompressedData(reinterpret_cast<uint8*>(Samples.GetData()), true, Samples.Num() * sizeof(int16));
            Seconds = FPlatformTime::Seconds() - Start;
        }
        Bulk->Unlock();
        return bHeader;
    }
#endif
}

bool FPaddleMusicStep::Update() { return RunStep(); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleMusicRulesTest, "PaddleLeague.Audio.MusicRules",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleMusicRulesTest::RunTest(const FString& Parameters)
{
    using E = EPaddleMusic;
    using P = EDuelPhase;
    const auto Match = [](EDuelPhase Phase, double Clock, bool bOvertime = false)
    {
        FPaddleMusicScene Scene;
        Scene.Phase = Phase;
        Scene.Clock = Clock;
        Scene.bOvertime = bOvertime;
        return Scene;
    };
    // Every phase, before and inside the last minute and in overtime.
    for (const P Phase : {P::Training, P::Countdown, P::Kickoff, P::Playing, P::Goal, P::Replay, P::Finished})
    {
        const FString Name = UEnum::GetValueAsString(Phase);
        TestTrue(*(Name + TEXT(" is silent before the last minute")), Match(Phase, 61.).Wanted() == E::None);
        const E Wanted = Phase == P::Playing ? E::LastMinute : E::None;
        TestTrue(*(Name + TEXT(" in the last minute")), Match(Phase, 60.).Wanted() == Wanted && Match(Phase, 0.).Wanted() == Wanted);
        TestTrue(*(Name + TEXT(" in overtime")), Match(Phase, 75., true).Wanted() == Wanted);
        FPaddleMusicScene Scene = Match(Phase, 30.);
        Scene.bHeld = true;
        TestTrue(*(Name + TEXT(" paused or in a replay")), Scene.Wanted() == E::None);
        Scene = Match(Phase, 30.);
        Scene.bGuided = true;
        TestTrue(*(Name + TEXT(" in a lesson or challenge")), Scene.Wanted() == E::None);
        // A menu always has the menu piece, paused or not.
        Scene.bMenu = Scene.bHeld = true;
        TestTrue(*(Name + TEXT(" behind a menu")), Scene.Wanted() == E::Menu);
    }

    // The position depends on the shared clock alone, so two PCs agree and the last bar ends with the match.
    TestEqual(TEXT("Starts at the beginning"), Match(P::Playing, 60.).LayerPosition(), 0.);
    TestEqual(TEXT("Joins in the middle after a goal"), Match(P::Playing, 22.5).LayerPosition(), 37.5);
    TestTrue(TEXT("Never starts past the end"), Match(P::Playing, 0.).LayerPosition() < 60.);
    TestTrue(TEXT("Overtime counts up and wraps"), FMath::IsNearlyEqual(Match(P::Playing, 5., true).LayerPosition(), 5.)
        && FMath::IsNearlyEqual(Match(P::Playing, 65., true).LayerPosition(), 5.));

    constexpr double Dt = 1. / 60.;
    FPaddleMusicFade Fade;
    const auto Run = [&](double Seconds, E Wanted, bool bWhistle = false)
    {
        float Jump = 0.f;
        for (int32 I = FMath::RoundToInt(Seconds / Dt); I > 0; --I)
        {
            const float Before = Fade.Gain(E::Menu) + Fade.Gain(E::LastMinute);
            Fade.Update(Dt, Wanted, bWhistle);
            Jump = FMath::Max(Jump, FMath::Abs(Fade.Gain(E::Menu) + Fade.Gain(E::LastMinute) - Before));
        }
        return Jump;
    };
    TestTrue(TEXT("Menu music comes in gently"), Run(2.5, E::Menu) < .02f && Fade.Gain(E::Menu) == 1.f);
    TestTrue(TEXT("And leaves when driving starts"), Run(1.2, E::None) < .03f && Fade.Gain(E::Menu) == 0.f);
    Run(1., E::LastMinute);
    TestTrue(TEXT("The last minute starts almost unnoticed"), Fade.Gain(E::LastMinute) > 0.f && Fade.Gain(E::LastMinute) < .12f);
    TestTrue(TEXT("It rises without a step"), Run(4.2, E::LastMinute) < .01f && Fade.Gain(E::LastMinute) == 1.f);
    Run(.25, E::None, true);
    TestEqual(TEXT("The final whistle ends it at once"), Fade.Gain(E::LastMinute), 0.f);
    Run(6., E::LastMinute);
    Run(.9, E::None);
    TestEqual(TEXT("A goal clears it before the replay"), Fade.Gain(E::LastMinute), 0.f);

    // Old saves.
    FPaddlePreferences Saved;
    TestEqual(TEXT("New players get the default"), Saved.Volume[FPaddlePreferences::MusicVolume], FPaddlePreferences::DefaultMusic);
    TestTrue(TEXT("Music starts below the effects"), FPaddlePreferences::DefaultMusic < Saved.Volume[2] && FPaddlePreferences::DefaultMusic > 0);
    Saved.Volume = {70, 82, 34, 0, 15};
    Saved.Clamp();
    TestTrue(TEXT("Five volumes load unchanged"), Saved.Volume == TArray<int32>({70, 82, 34, 0, 15, FPaddlePreferences::DefaultMusic}));
    Saved.Volume = {70, 82, 34, 0};
    Saved.Clamp();
    TestTrue(TEXT("So do four"), Saved.Volume == TArray<int32>({70, 82, 34, 0, 0, FPaddlePreferences::DefaultMusic}));
    Saved.Volume = {70, 82, 34, 0, 15, 0};
    Saved.Clamp();
    TestTrue(TEXT("Muted music stays muted"), Saved.Volume == TArray<int32>({70, 82, 34, 0, 15, 0}));
    Saved.Volume = {1, 2};
    Saved.Vibration = 400;
    Saved.Clamp();
    TestTrue(TEXT("Damaged values are repaired"), Saved.Volume == FPaddlePreferences{}.Volume && Saved.Vibration == 100);
    return true;
}

#if WITH_EDITOR
// Needs the whole compressed piece in memory. A packaged game only has the streamed chunks.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleMusicAssetTest, "PaddleLeague.Audio.MusicAssets",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleMusicAssetTest::RunTest(const FString& Parameters)
{
    const UWorld* World = AutomationCommon::GetAnyGameWorld();
    const auto* Music = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPaddleMusic>() : nullptr;
    if (!TestNotNull(TEXT("Music"), Music)) return false;
    double Rms[2] = {};
    for (const EPaddleMusic Piece : {EPaddleMusic::Menu, EPaddleMusic::LastMinute})
    {
        USoundWave* Wave = Music->Track(Piece);
        if (!TestNotNull(TEXT("Imported piece"), Wave)) return false;
        const FString Name = Wave->GetName();
        const double Seconds = Piece == EPaddleMusic::Menu ? 100. : 60.;
        TestTrue(*(Name + TEXT(" loops, streams and is compressed")), Wave->bLooping && Wave->IsStreaming(nullptr)
            && Wave->GetSoundAssetCompressionType() == ESoundAssetCompressionType::RADAudio);
        TestTrue(*(Name + TEXT(" is stereo with whole bars")), Wave->NumChannels == 2 && FMath::IsNearlyEqual(double(Wave->Duration), Seconds, .001));

        // What the player hears: the decoded loop, across the seam.
        TArray<int16> Pcm;
        FSoundQualityInfo Info = {};
        double Decoding = 0.;
        if (!TestTrue(*(Name + TEXT(" decodes")), Decode(*Wave, Pcm, Info, Decoding))) return false;
        const int32 Whole = Info.SampleDataSize / sizeof(int16);
        // Raw 16-bit stereo, the piece and one second more, to compare with the render.
        if (FParse::Param(FCommandLine::Get(), TEXT("MusicPreview")))
            FFileHelper::SaveArrayToFile(MakeArrayView(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16)),
                *(FPaths::ProjectSavedDir() / TEXT("MusicPreview") / Name + TEXT(".decoded.raw")));
        TestEqual(*(Name + TEXT(" keeps its exact length")), Whole, int32(Seconds * 48000. * 2));
        double Sum = 0., Mean[2] = {};
        int32 Peak = 0;
        for (int32 I = 0; I < Whole; ++I)
        {
            Sum += FMath::Square(Pcm[I] / 32768.);
            Mean[I & 1] += Pcm[I] / 32768.;
            Peak = FMath::Max(Peak, FMath::Abs(int32(Pcm[I])));
        }
        Rms[int32(Piece) - 1] = FMath::Sqrt(Sum / Whole);
        // A tick is a burst of treble. Curvature leaves only that. Compare the 2 ms before and after the seam with every
        // other bar line, where the same drums and the same codec are at work.
        const auto Treble = [&](int32 Frame)
        {
            double Power = 0.;
            for (int32 I = 2 * Frame; I < 2 * (Frame + 96); ++I) Power += FMath::Square((Pcm[I + 2] - 2. * Pcm[I] + Pcm[I - 2]) / 32768.);
            return Decibels(FMath::Sqrt(Power / 192.));
        };
        constexpr int32 Bar = 120000;
        double Before = -200., After = -200.;
        for (int32 Frame = Bar; Frame < Whole / 2; Frame += Bar)
        {
            Before = FMath::Max(Before, Treble(Frame - 97));
            After = FMath::Max(After, Treble(Frame));
        }
        const double SeamBefore = Treble(Whole / 2 - 97), SeamAfter = Treble(Whole / 2);
        const double Size = Wave->GetCompressedDataSize(AssetFormat(*Wave)) / 1024.;
        AddInfo(FString::Printf(TEXT("%s: %.0f KiB compressed, RMS %.1f dBFS, peak %.1f dBFS, DC %.1f dBFS, treble at the seam %.1f and %.1f dBFS, at the roughest other bar line %.1f and %.1f"),
            *Name, Size, Decibels(Rms[int32(Piece) - 1]), Decibels(Peak / 32768.), Decibels(FMath::Max(FMath::Abs(Mean[0]), FMath::Abs(Mean[1])) * 2. / Whole),
            SeamBefore, SeamAfter, Before, After));
        TestTrue(*(Name + TEXT(" has headroom")), Peak < 32768 * .8);
        TestTrue(*(Name + TEXT(" has no DC offset")), FMath::Max(FMath::Abs(Mean[0]), FMath::Abs(Mean[1])) * 2. / Whole < .0005);
        TestTrue(*(Name + TEXT(" has no click at the seam")), SeamBefore <= Before + 1. && SeamAfter <= After + 1.);
        TestTrue(*(Name + TEXT(" stays small")), Size < 2560.);
        // On the audio worker threads, never on the game thread.
        const double Share = 100. * Decoding / (Pcm.Num() / 96000.);
        AddInfo(FString::Printf(TEXT("%s: decoding takes %.3f%% of one core"), *Name, Share));
        TestTrue(*(Name + TEXT(" is cheap to decode")), Share < 1.);
    }

    // Against the real mixer at the default sliders, and with music turned all the way up.
    auto* Audio = NewObject<UPaddleAudio>();
    const ISoundGeneratorPtr Mixer = MakePaddleReviewMixer(*Audio);
    auto& In = *Audio->Inputs;
    const auto Level = [&](int32 Settle, int32 Blocks)
    {
        float Buffer[2048];
        double Sum = 0.;
        for (int32 I = 0; I < Settle + Blocks; ++I)
        {
            Mixer->OnGenerateAudio(Buffer, UE_ARRAY_COUNT(Buffer));
            if (I >= Settle) for (const float S : Buffer) Sum += S * S;
        }
        return Decibels(FMath::Sqrt(Sum / (Blocks * UE_ARRAY_COUNT(Buffer))));
    };
    In.SetLevels(FPaddlePreferences{}.Volume);
    In.Menu.Store(true);
    In.Home.Store(true);
    const double Bed = Level(200, 300);
    In.Menu.Store(false);
    In.Crowd.Store(0);
    In.Ambience.Store(0);
    In.Speed.Store(.8f);
    In.Throttle.Store(1);
    const double Engine = Level(200, 300);
    In.Engine.Store(0);
    In.Boost.Store(1);
    const double Boost = Level(100, 300);
    In.Boost.Store(0);
    Level(60, 1);
    In.Strike.Store(.5f);
    const double Hit = Level(0, 8);
    const double Slider = Decibels(.01 * FPaddlePreferences::DefaultMusic);
    const double MenuMusic = Decibels(Rms[0]) + Slider, Layer = Decibels(Rms[1] * UPaddleMusic::LastMinuteGain) + Slider;
    AddInfo(FString::Printf(TEXT("Levels in dBFS RMS: menu music %.1f over ambience %.1f. Last minute %.1f under engine %.1f, boost %.1f, medium hit %.1f"),
        MenuMusic, Bed, Layer, Engine, Boost, Hit));
    TestTrue(TEXT("The ambience sits well under the menu music"), MenuMusic - Bed > 6. && MenuMusic - Bed < 20.);
    TestTrue(TEXT("The last minute stays well under engine, boost and ball"), Layer < FMath::Min3(Engine, Boost, Hit) - 6.);
    TestTrue(TEXT("Even with the slider at 100%"), Layer - Slider < FMath::Min3(Engine, Boost, Hit) - 2.);
    return true;
}

#endif

// Follows the music through every menu and offline mode with the real screens.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleMusicTest, "PaddleLeague.Audio.MusicScreens",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleMusicTest::RunTest(const FString& Parameters)
{
    using E = EPaddleMusic;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<FMusicPlayer>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Music = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPaddleMusic>() : nullptr;
    if (!TestTrue(TEXT("Player, game and music"), P && Game && Music && P->GetPawn()) || P->IsHome() || P->IsControlsMenuOpen()) return false;

    // One entry per screen: what to do, what to hear a moment later.
    struct FScreen { const TCHAR* Name; TFunction<void()> Open; E Wanted; double Seconds = .2; };
    auto Screens = MakeShared<TArray<FScreen>>();
    const auto Add = [&](const TCHAR* Name, E Wanted, TFunction<void()> Open, double Seconds = .2) { Screens->Add({Name, MoveTemp(Open), Wanted, Seconds}); };
    using Page = FMusicPlayer::EHomePage;
    Add(TEXT("Free Play"), E::None, []{});
    Add(TEXT("Home"), E::Menu, [P]{ P->ShowHome(); }, 2.6);
    Add(TEXT("Play page"), E::Menu, [P]{ P->OpenHomePage(Page::Play); });
    Add(TEXT("Bots page"), E::Menu, [P]{ P->OpenHomePage(Page::Bots); });
    Add(TEXT("Arcade page"), E::Menu, [P]{ P->OpenHomePage(Page::Arcade); });
    Add(TEXT("Practice page"), E::Menu, [P]{ P->OpenHomePage(Page::Practice); });
    Add(TEXT("Challenges"), E::Menu, [P]{ P->HighlightHome(FMusicPlayer::ChallengesRow); P->ChooseHome(FMusicPlayer::ChallengesRow); });
    Add(TEXT("Back from challenges"), E::Menu, [P]{ Press(*P, EKeys::Escape); });
    Add(TEXT("Settings"), E::Menu, [P]{ P->OpenHomePage(Page::Main); P->ChooseHome(FMusicPlayer::SettingsRow); });
    Add(TEXT("Audio tab"), E::Menu, [P]{ P->SelectMenuSection(FMusicPlayer::AudioTab); });
    Add(TEXT("Back from settings"), E::Menu, [P]{ Press(*P, EKeys::Escape); });
    Add(TEXT("Garage"), E::Menu, [P]{ P->ChooseHome(FMusicPlayer::GarageRow); });
    Add(TEXT("Back from the Garage"), E::Menu, [P]{ Press(*P, EKeys::Escape); });
    Add(TEXT("Career"), E::Menu, [P]{ P->ChooseHome(FMusicPlayer::CareerRow); });
    Add(TEXT("Back from Career"), E::Menu, [P]{ P->CloseCareer(); });
    Add(TEXT("Championship"), E::Menu, [P]{ P->ShowChampionship(); });
    Add(TEXT("Back from the championship"), E::Menu, [P]{ P->CloseChampionship(); });
    Add(TEXT("Driving off into Free Play"), E::None, [P]{ P->OpenHomePage(Page::Practice); P->ChooseHome(FMusicPlayer::FreePlayRow); }, 1.8);
    Add(TEXT("Paused Free Play"), E::None, [P]{ Press(*P, EKeys::Escape); });
    Add(TEXT("Resumed"), E::None, [P]{ Press(*P, EKeys::Escape); });
    Add(TEXT("Home again"), E::Menu, [P]{ P->ShowHome(); }, 2.6);
    Add(TEXT("Tutorial"), E::None, [P]{ P->OpenHomePage(Page::Practice); P->ChooseHome(FMusicPlayer::TutorialRow); }, 1.8);
    Add(TEXT("Home from the tutorial"), E::Menu, [P]{ P->ShowHome(); }, 2.6);
    Add(TEXT("Back to driving"), E::None, [P]{ P->OpenHomePage(Page::Practice); P->ChooseHome(FMusicPlayer::FreePlayRow); }, 1.8);
    Add(TEXT("A challenge"), E::None, [Game]{ Game->StartGuidedPractice(EPaddleDrill(0)); }, .5);
    Add(TEXT("Training"), E::None, [Game]{ Game->ReturnToTraining(); });

    ADD_LATENT_AUTOMATION_COMMAND(FPaddleMusicStep([=, this, Index = 0, Age = -1., Starts = Music->Starts(E::Menu), Resumed = 0.]() mutable
    {
        FScreen& Screen = (*Screens)[Index];
        if (Age < 0.)
        {
            Screen.Open();
            Age = 0.;
            return false;
        }
        Age += FApp::GetDeltaTime();
        if (Age < Screen.Seconds) return false;
        TestTrue(*FString::Printf(TEXT("%s: music %d"), Screen.Name, int32(Screen.Wanted)), Music->Playing() == Screen.Wanted);
        const float Gain = Music->GetFade().Gain(E::Menu);
        TestEqual(*(FString(Screen.Name) + TEXT(": menu level")), Gain, Screen.Wanted == E::Menu ? 1.f : 0.f);
        TestEqual(*(FString(Screen.Name) + TEXT(": no last-minute layer")), Music->GetFade().Gain(E::LastMinute), 0.f);
        const auto& Levels = P->GetPreferences().Volume;
        TestTrue(*(FString(Screen.Name) + TEXT(": follows both sliders")), FMath::IsNearlyEqual(Music->Volume(E::Menu), Gain * .0001f * Levels[0] * Levels[5], .0001f));
        if (const UAudioComponent* Voice = Music->Voice(E::Menu))
            TestEqual(*(FString(Screen.Name) + TEXT(": the voice runs only when heard")), Voice->IsPlaying(), Gain > 0.f);
        Age = -1.;
        if (++Index < Screens->Num()) return false;
        TestEqual(TEXT("Three visits, three starts, none for a page"), Music->Starts(E::Menu) - Starts, 3);
        if (const UAudioComponent* Voice = Music->Voice(E::Menu))
            AddInfo(FString::Printf(TEXT("Played through the audio device as %s"), *Music->Track(E::Menu)->GetRuntimeFormat().ToString()));
        else AddInfo(TEXT("No audio output in this run, so only the decisions were checked."));
        return true;
    }));

    // What a frame pays, at full volume with the voice running. -MusicCost also compares the game thread's work with
    // and without music. Run that rendered, with an audio output and without a fixed time step.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleMusicStep([=, this, Frame = 0]() mutable
    {
        if (++Frame == 1) P->ShowHome();
        if (Frame < 3) return false;
        const double Start = FPlatformTime::Seconds();
        for (int32 I = 0; I < 1000; ++I) Music->Tick(0.f);
        const double Micro = 1000. * (FPlatformTime::Seconds() - Start);
        AddInfo(FString::Printf(TEXT("Music tick: %.2f microseconds"), Micro));
        TestTrue(TEXT("The music tick is negligible"), Micro < 20.);
        return true;
    }));
    if (FParse::Param(FCommandLine::Get(), TEXT("MusicCost")))
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleMusicStep([=, this, Block = -1, Age = 5., Own = P->Preferences.Volume, Times = TArray<double>(), Sums = FVector2D::ZeroVector]() mutable
        {
            constexpr int32 Blocks = 12;
            const double Dt = FApp::GetDeltaTime();
            // Leave out the first moments, in which the piece fades.
            if ((Age += Dt) > 2.5) Times.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
            if (Age < 5.) return false;
            if (Block >= 0)
            {
                Times.Sort();
                Sums[Block & 1] += Times[Times.Num() / 2] / (Blocks / 2);
            }
            Times.Reset();
            Age = 0.;
            P->Preferences.Volume = Own;
            if (++Block == Blocks)
            {
                AddInfo(FString::Printf(TEXT("Median game thread work per frame: %.3f ms with music, %.3f ms without"), Sums[0], Sums[1]));
                return true;
            }
            if (Block & 1) P->Preferences.Volume[FPaddlePreferences::MusicVolume] = 0;
            return false;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleMusicStep([P, Age = -1.]() mutable
    {
        if (Age < 0.)
        {
            P->OpenHomePage(Page::Practice);
            P->ChooseHome(FMusicPlayer::FreePlayRow);
            Age = 0.;
        }
        return (Age += FApp::GetDeltaTime()) > 1.8;
    }));

    // The lobby and a match online, read from the replicated state as on a guest.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleMusicStep([=, this]
    {
        AGameStateBase* Own = World->GetGameState();
        auto* Lan = World->SpawnActor<APaddleLanState>();
        if (!TestNotNull(TEXT("Shared state"), Lan)) return true;
        World->SetGameState(Lan);
        const auto Read = [&](EDuelPhase Phase, float Clock, bool bOvertime = false)
        {
            Lan->Score.Phase = Phase;
            Lan->Score.Clock = Clock;
            Lan->Score.bOvertime = bOvertime;
            return FPaddleMusicScene::Read(*P);
        };
        TestTrue(TEXT("Online lobby"), Read(EDuelPhase::Training, 300.f).Wanted() == E::Menu);
        // The warm-up: quiet for whoever drives, music for whoever stays in the panel.
        Lan->Cars[0] = Cast<APaddleCar>(P->GetPawn());
        Lan->Lobby.Players.SetNum(2);
        Lan->Lobby.Players[0].Name = TEXT("Host");
        Lan->Lobby.Players[1].Name = TEXT("Guest");
        Lan->Lobby.Players[1].bDriving = true;
        Lan->Warmup.State = EPaddleWarmup::Live;
        TestTrue(TEXT("In the panel while a friend warms up"), Read(EDuelPhase::Training, 300.f).Wanted() == E::Menu);
        Lan->Lobby.Players[0].bDriving = true;
        TestTrue(TEXT("Driving in the warm-up"), Read(EDuelPhase::Training, 300.f).Wanted() == E::None);
        Lan->Warmup.State = EPaddleWarmup::Goal;
        TestTrue(TEXT("Warm-up goal"), Read(EDuelPhase::Training, 300.f).Wanted() == E::None);
        Lan->Lobby.Players[0].bDriving = false;
        TestTrue(TEXT("Back in the panel"), Read(EDuelPhase::Training, 300.f).Wanted() == E::Menu);
        Lan->Lobby.Players[1].bDriving = false;
        Lan->Warmup.State = EPaddleWarmup::Closed;
        Lan->Cars[0] = nullptr;
        TestTrue(TEXT("Online match"), Read(EDuelPhase::Playing, 61.f).Wanted() == E::None);
        TestTrue(TEXT("Online last minute"), Read(EDuelPhase::Playing, 42.f).Wanted() == E::LastMinute);
        TestEqual(TEXT("At the host's clock"), Read(EDuelPhase::Playing, 42.f).LayerPosition(), 18.);
        TestTrue(TEXT("Online replay"), Read(EDuelPhase::Replay, 42.f).Wanted() == E::None);
        TestTrue(TEXT("Online overtime"), Read(EDuelPhase::Playing, 12.f, true).Wanted() == E::LastMinute);
        TestTrue(TEXT("Online whistle"), Read(EDuelPhase::Finished, 0.f).Wanted() == E::None);
        World->SetGameState(Own);
        Lan->Destroy();
        return true;
    }));
    return true;
}

// The last minute of a real match against the bot. Called at the end of PaddleLeague.Duel.MatchFlow, which may move the clock.
void AddPaddleLastMinuteChecks(FAutomationTestBase& Test, UWorld* World, TFunction<void(double)> SetClock)
{
    using E = EPaddleMusic;
    using P = EDuelPhase;
    auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    auto* Player = CastChecked<FMusicPlayer>(World->GetFirstPlayerController());
    auto* Music = World->GetGameInstance()->GetSubsystem<UPaddleMusic>();
    enum class EStep { Start, Early, Cross, Rise, Paused, Resumed, Goal, Replay, Again, Whistle, Leave };
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleMusicStep([=, &Test, Step = EStep::Start, Age = 0., Total = 0., Position = 0.]() mutable
    {
        const double Dt = FApp::GetDeltaTime();
        Age += Dt;
        Total += Dt;
        const P Phase = Game->GetPhase();
        const float Gain = Music->GetFade().Gain(E::LastMinute);
        const auto Next = [&](EStep To) { Step = To; Age = 0.; return false; };
        // Keep the bot's ball away from both goals while the level is measured.
        const auto Park = [&]
        {
            if (Phase == P::Playing) Game->GetBall()->ResetTo(FVector(0., 3000., APaddleBall::Radius + 1.));
        };
        if (Total > 60. || Age > 25.)
        {
            Test.AddError(FString::Printf(TEXT("Last minute stalled in step %d, phase %d, clock %.1f"), int32(Step), int32(Phase), Game->GetClock()));
            Game->ReturnToTraining();
            return true;
        }
        switch (Step)
        {
        case EStep::Start:
            Game->StartDuel();
            Game->SkipIntroduction();
            Game->SetMatchSeed(APaddleGameMode::DefaultMatchSeed);
            return Next(EStep::Early);
        case EStep::Early:
            if (Phase != P::Playing) return false;
            Park();
            Test.TestTrue(TEXT("Silent before the last minute"), Music->Playing() == E::None && Gain == 0.f);
            SetClock(60.25);
            return Next(EStep::Cross);
        case EStep::Cross:
            Park();
            if (Music->Playing() != E::LastMinute) return false;
            Test.TestTrue(TEXT("Begins as the clock reaches 1:00"), FMath::IsWithin(Game->GetClock(), 59.7, 60.));
            return Next(EStep::Rise);
        case EStep::Rise:
            Park();
            if (Phase != P::Playing) return Next(EStep::Early);
            if (Age < 1.) Test.TestTrue(TEXT("Hardly heard in the first second"), Gain < .13f);
            if (Age < 5.4) return false;
            Test.TestEqual(TEXT("Full after five seconds"), Gain, 1.f);
            Test.TestTrue(TEXT("At its quiet level"), Music->Volume(E::LastMinute) <= UPaddleMusic::LastMinuteGain);
            Press(*Player, EKeys::Escape);
            return Next(EStep::Paused);
        case EStep::Paused:
            if (Age < 1.) return false;
            Test.TestTrue(TEXT("Quiet while paused"), World->IsPaused() && Gain == 0.f && Music->Playing() == E::None);
            Press(*Player, EKeys::Escape);
            return Next(EStep::Resumed);
        case EStep::Resumed:
            Park();
            if (Age < 1.) return false;
            Test.TestTrue(TEXT("Returns with play"), Gain > 0.f && Gain < .2f);
            Game->GetBall()->ResetTo(FVector(4700., 0., 250.));
            Game->GetBall()->Launch(FVector(2200., 0., 0.));
            return Next(EStep::Goal);
        case EStep::Goal:
            if (Phase == P::Playing) return false;
            Test.TestTrue(TEXT("A goal stops the piece"), Phase == P::Goal);
            return Next(EStep::Replay);
        case EStep::Replay:
            if (Phase == P::Goal || (Phase == P::Replay && Age < 2.5)) return false;
            Test.TestTrue(TEXT("Silent in the replay and at kickoff"), Phase != P::Playing && Gain == 0.f && Music->Playing() == E::None);
            if (Phase == P::Replay)
            {
                Press(*Player, EKeys::Enter);
                return false;
            }
            return Next(EStep::Again);
        case EStep::Again:
            if (Phase != P::Playing || Gain <= 0.f) return false;
            Test.TestTrue(TEXT("Back with the running clock"), Music->Playing() == E::LastMinute && Game->GetClock() < 60.);
            if (Age < 1.) return false;
            Park();
            SetClock(.05);
            return Next(EStep::Whistle);
        case EStep::Whistle:
            if (Phase == P::Playing) return false;
            if (Position == 0.) Position = Total;
            Test.TestTrue(TEXT("The match ends"), Phase == P::Finished);
            if (Total - Position < .3) return false;
            Test.TestTrue(TEXT("Silent straight after the whistle"), Gain == 0.f && Music->Playing() == E::None);
            return Next(EStep::Leave);
        default:
            Game->ReturnToTraining();
            return true;
        }
    }));
}
#endif

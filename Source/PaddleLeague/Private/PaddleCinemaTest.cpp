#include "PaddleCinema.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio.h"
#include "Misc/FileHelper.h"
#include "PaddleAudio.h"
#include "Camera/CameraTypes.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

ISoundGeneratorPtr MakePaddleReviewMixer(const UPaddleAudio& Audio);

namespace
{
    class FCinemaStep final : public IAutomationLatentCommand
    {
        TFunction<bool()> Step;
    public:
        explicit FCinemaStep(TFunction<bool()> InStep) : Step(MoveTemp(InStep)) {}
        bool Update() override { return Step(); }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleCinemaTest, "PaddleLeague.Style.Cinema",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleCinemaTest::RunTest(const FString& Parameters)
{
    using E = FPaddleCinema::EShot;
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Game || !Player || !Game->GetStyle() || Game->IsLan() || Game->IsDuel()) return false;
    const auto Original = Game->GetStyle()->GetStyle();
    const auto Detail = Game->GetStyle()->GetDetail();
    const bool Film = FParse::Param(FCommandLine::Get(),TEXT("CinemaReview"));
    const bool Tour = FParse::Param(FCommandLine::Get(),TEXT("CinemaTour"));
    auto* Car = Player->GetPawn<APaddleCar>();
    if (!Car) return false;
    ISoundGeneratorPtr Mixer;
    if (Film && FParse::Param(FCommandLine::Get(),TEXT("NoSound")))
        if (auto* Audio = Car->FindComponentByClass<UPaddleAudio>()) Mixer = MakePaddleReviewMixer(*Audio);
    const auto Rest = [](APaddleCar* Driver)
    {
        return Driver->GetPresentationRoot()->GetRelativeTransform().Equals(FTransform::Identity,.001);
    };
    ADD_LATENT_AUTOMATION_COMMAND(FCinemaStep([=,this, Samples=TArray<int16>(), Frame=0, Step=-1,
        Seen=0, Index=0, Stills=0, Start=World->GetTimeSeconds(), Rival=static_cast<APaddleCar*>(nullptr)]() mutable
    {
        auto& Cinema = Player->Cinema;
        if (Step<0)
        {
            const auto Venue = Tour ? EPaddleVisualStyle(Index) : Original;
            if (Game->GetStyle()->GetStyle()!=Venue && !Game->SetVisualStyle(Venue,Detail))
            {
                AddError(FString::Printf(TEXT("Could not load %s"),PaddleStyle::GetName(Venue)));
                Game->SetVisualStyle(Original,Detail);
                return true;
            }
            AddInfo(FString::Printf(TEXT("Presenting %s"),PaddleStyle::GetName(Venue)));
            Game->StartDuel();
            Rival = Game->GetRivalCar();
            if (!TestNotNull(TEXT("Opponent spawned"),Rival)) return true;
            Step = Seen = Stills = 0;
            Start = World->GetTimeSeconds();
            return false;
        }
        if (World->GetTimeSeconds()-Start>24.)
        {
            AddError(FString::Printf(TEXT("Cinema stalled at step %d"),Step));
            Game->ReturnToTraining();
            return true;
        }
        // A tour records a continuous reel of opening shots and individual
        // lineup and victory stills. A single review keeps the whole match sequence.
        if (Film && Step<3 && (!Tour || Cinema.Shot==E::Venue))
        {
            if (Mixer)
            {
                TArray<float> Block;
                Block.SetNumUninitialized(2*FMath::RoundToInt(48000.f*World->GetDeltaSeconds()));
                Mixer->OnGenerateAudio(Block.GetData(),Block.Num());
                for (float S : Block) Samples.Add(static_cast<int16>(S*32767));
            }
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/
                FString::Printf(TEXT("Cinema/Shot_%04d.png"),Frame++),true,false);
        }
        if (Film && Tour && Step<3 && Cinema.Shot>=E::Blue && Cinema.Progress>=.31 && !(Stills & (1<<int32(Cinema.Shot))))
        {
            Stills |= 1<<int32(Cinema.Shot);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/
                FString::Printf(TEXT("Cinema/Court_%02d_%d.png"),Index,int32(Cinema.Shot)),true,false);
        }
        if (Cinema.Active() && !(Seen & (1<<int32(Cinema.Shot))))
        {
            Seen |= 1<<int32(Cinema.Shot);
            FMinimalViewInfo View;
            TestTrue(TEXT("Valid camera"),Cinema.Camera(View) && !View.Location.ContainsNaN() &&
                !View.Rotation.ContainsNaN() && View.FOV>=40 && View.FOV<=95);
            if (Cinema.Shot==E::Blue || Cinema.Shot==E::Orange)
            {
                TestTrue(TEXT("Only one driver staged"), Rest(Car)!=Rest(Rival));
                TestTrue(TEXT("Intro freezes match clock"),Game->GetClock()==300 && !Game->CanDrive());
                TestTrue(TEXT("Both bodies stay on kickoff spots"),Car->GetActorLocation().X < -2300 &&
                    Rival->GetActorLocation().X > 2300);
            }
        }
        switch (Step)
        {
        case 0:
            if (Game->GetPhaseTime()>2.72) break;
            TestEqual(TEXT("Sweep then both lineups"),Seen,14);
            TestTrue(TEXT("Normal countdown restored"),!Cinema.Active() && Rest(Car) && Rest(Rival));
            Game->Clock = 0.;
            Game->EndRegulation();
            ++Step;
            break;
        case 1:
            if (Game->GetPhaseTime()>1.05) break;
            TestTrue(TEXT("Overtime has atmosphere and no camera takeover"),Cinema.bOvertime && !Cinema.Active());
            // Exercise the real results transition without waiting five minutes.
            Game->BlueGoals = 1;
            Game->MatchTracker.Stats.Players[0].Goals = 1;
            Game->EndRegulation();
            ++Step;
            break;
        case 2:
            if (Cinema.Shot!=E::Victory || Cinema.Progress<.35) break;
            TestTrue(TEXT("Winning car and MVP"),Cinema.Team==1 && Cinema.Mvp==1 && !Cinema.bOrange && !Rest(Car));
            if (Film && !Tour && Cinema.Progress<.97) break;
            if (Mixer && (!Tour || Index+1==int32(EPaddleVisualStyle::Count)))
            {
                TArray<uint8> Wave;
                SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16),2,48000);
                TestTrue(TEXT("Saved court audio"),FFileHelper::SaveArrayToFile(Wave,*(FPaths::ProjectSavedDir()/TEXT("Cinema.wav"))));
            }
            if (!Film || Tour) Cinema.Skip(*Player);
            ++Step;
            break;
        case 3:
            if (Cinema.Active()) break;
            TestTrue(TEXT("Results restore presentation"),Rest(Car) && Rest(Rival));
            Game->StartDuel();
            ++Step;
            break;
        case 4:
            if (Cinema.Shot!=E::Blue) break;
            Cinema.Skip(*Player);
            TestTrue(TEXT("Skip goes to countdown only"),Rest(Car) && !Cinema.Active() &&
                Game->GetPhaseTime()<=3. && Game->GetPhaseTime()>2.9 && !Game->CanDrive());
            Game->ReturnToTraining();
            if (Tour && ++Index<int32(EPaddleVisualStyle::Count))
            {
                Step = -1;
                return false;
            }
            if (Original!=Game->GetStyle()->GetStyle())
                TestTrue(TEXT("Return to original court"),Game->SetVisualStyle(Original,Detail));
            return true;
        }
        return false;
    }));
    return true;
}
#endif

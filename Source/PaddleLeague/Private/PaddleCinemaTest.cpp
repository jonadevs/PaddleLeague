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
    if (!FPaddleCinema::Supports(Original) && !Game->SetVisualStyle(EPaddleVisualStyle::Soundcheck,Detail)) return false;
    auto* Car = Player->GetPawn<APaddleCar>();
    Game->StartDuel();
    auto* Rival = Game->GetRivalCar();
    if (!Car || !Rival) return false;
    ISoundGeneratorPtr Mixer;
    if (Film && FParse::Param(FCommandLine::Get(),TEXT("NoSound")))
        if (auto* Audio = Car->FindComponentByClass<UPaddleAudio>()) Mixer = MakePaddleReviewMixer(*Audio);
    const auto Rest = [](APaddleCar* Driver)
    {
        return Driver->GetPresentationRoot()->GetRelativeTransform().Equals(FTransform::Identity,.001);
    };
    ADD_LATENT_AUTOMATION_COMMAND(FCinemaStep([=,this, Samples=TArray<int16>(), Frame=0, Step=0, Seen=0, Start=World->GetTimeSeconds()]() mutable
    {
        auto& Cinema = Player->Cinema;
        if (World->GetTimeSeconds()-Start>24.)
        {
            AddError(FString::Printf(TEXT("Cinema stalled at step %d"),Step));
            Game->ReturnToTraining();
            return true;
        }
        if (Film && Step<3)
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
            if (Film && Cinema.Progress<.97) break;
            if (Mixer)
            {
                TArray<uint8> Wave;
                SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16),2,48000);
                TestTrue(TEXT("Saved court audio"),FFileHelper::SaveArrayToFile(Wave,*(FPaths::ProjectSavedDir()/TEXT("Cinema.wav"))));
            }
            if (!Film) Cinema.Skip(*Player);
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
            if (Original!=Game->GetStyle()->GetStyle()) Game->SetVisualStyle(Original,Detail);
            return true;
        }
        return false;
    }));
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraTypes.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleDemolition.h"
#include "PaddleBoost.h"
#include "PaddleCourtGeometry.h"
#include "PaddleCourtPicker.h"
#include "PaddleCourtStyle.h"
#include "PaddleClubFinish.h"
#include "PaddleGoalShow.h"
#include "PaddleStadiumMaterials.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddleCareer.h"
#include "PaddleLan.h"
#include "SPaddleCareer.h"
#include "PaddlePhysics.h"
#include "PaddleReshuffle.h"
#include "PaddleAudio.h"
#include "PaddleMusic.h"
#include "PaddleRumble.h"
#include "PaddleScript.h"
#include "AudioDevice.h"
#include "AudioMixerDevice.h"
#include "PaddleDrillPreview.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tests/AutomationCommon.h"

namespace
{
    // The car at rest with its centre of mass on a pad of the blue half (the reference's layout).
    FTransform OnPad(bool bLarge, bool bOrange = false)
    {
        for (const PaddleCourtGeometry::FPadSpot& Pad : PaddleCourtGeometry::BoostPadLayout())
        {
            if (Pad.bLarge == bLarge && Pad.Position.X < -2000.0)
            {
                const FVector2D Spot = bOrange ? -Pad.Position : Pad.Position;
                return APaddleCar::PlacementFor(FVector(Spot.X, Spot.Y, APaddleCar::RestMassHeight), bOrange ? 180.0 : 0.0);
            }
        }
        return FTransform::Identity;
    }

    FLinearColor BallLight(const APaddleBall& Ball)
    {
        FLinearColor Color = FLinearColor::Black;
        for (USceneComponent* Child : Ball.GetSkinRoot()->GetAttachChildren())
        {
            if (auto* Part = Cast<UStaticMeshComponent>(Child);
                Part && Part->ComponentHasTag(TEXT("TouchInlays")) && Part->GetMaterial(0))
            {
                Part->GetMaterial(0)->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color);
            }
        }
        return Color;
    }

    void SendKey(APlayerController& Player, const FKey& Key, EInputEvent Event)
    {
        Player.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Key, Event, FPlatformTime::Cycles64()));
    }

    void TapKey(APlayerController& Player, const FKey& Key)
    {
        SendKey(Player, Key, IE_Pressed);
        SendKey(Player, Key, IE_Released);
    }

    // Click through Slate at a point in the centred 1280x720 overlay, including
    // the real hit-test path used after leaving game-only input at full time.
    void ClickOverlay(UWorld* World, double X, double Y)
    {
        const auto View = World->GetGameViewport()->GetGameViewportWidget();
        if (!View) return;
        auto& Slate = FSlateApplication::Get();
        const auto Window = Slate.FindWidgetWindow(View.ToSharedRef());
        if (!Window) return;
        const auto& G = View->GetCachedGeometry();
        const FVector2D Size(G.GetLocalSize());
        const double Scale = FMath::Min(Size.X/1280.,Size.Y/720.);
        const auto Point = G.LocalToAbsolute(Size*.5 + FVector2D(X-640,Y-360)*Scale);
        const auto Path = Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()});
        const TSet<FKey> Held = {EKeys::LeftMouseButton};
        const TSet<FKey> Released;
        Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,Point,Point-FVector2D(1.,0.),Released,EKeys::Invalid,0,{}),false);
        Slate.RoutePointerDownEvent(Path,FPointerEvent(0,Point,Point,Held,EKeys::LeftMouseButton,0,{}));
        Slate.RoutePointerUpEvent(Path,FPointerEvent(0,Point,Point,Released,EKeys::LeftMouseButton,0,{}));
    }

    void SendAxis(APlayerController& Player, const FKey& Key, float Value)
    {
        Player.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Key, Value, 1.0f / 60.0f, 1, FPlatformTime::Cycles64()));
    }

    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddlePracticeStep, TFunction<bool()>, RunStep);
    DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPaddleWaitForWorldTime, UWorld*, World, double, TargetTime);

    // Measure physics intervals from the start of this step, even in an
    // accelerated fixed-step run. UI waits still use real time while paused.
    class FPaddleWaitForPlay final : public IAutomationLatentCommand
    {
    public:
        FPaddleWaitForPlay(UWorld* InWorld, double Duration) : World(InWorld), Seconds(Duration) {}
        bool Update() override
        {
            if (End < 0) End = World->GetTimeSeconds() + Seconds;
            return World->GetTimeSeconds() >= End;
        }
    private:
        UWorld* World;
        double Seconds;
        double End = -1;
    };

    // Whether a court patch that is still at least half opaque crosses the line from the eye to a point.
    bool PatchBlocks(const FPaddleSightFade& Fade, const FVector& Eye, const FVector& Point)
    {
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
        {
            if (Fade.GetOpacity(Patch) <= 0.5) continue;
            const FTransform& Frame = Fade.GetPatchFrame(Patch);
            const FVector From = Frame.InverseTransformPositionNoScale(Eye);
            const FVector To = Frame.InverseTransformPositionNoScale(Point);
            if (FMath::LineBoxIntersection(Fade.GetPatchBox(Patch), From, To, To - From)) return true;
        }
        return false;
    }

    // Every patch back at full opacity and nothing left out of the view.
    bool FadeRestored(const FPaddleSightFade& Fade)
    {
        TSet<FPrimitiveComponentId> Hidden;
        Fade.AddHidden(Hidden);
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
        {
            if (Fade.GetOpacity(Patch) < 1.0) return false;
        }
        return Hidden.IsEmpty();
    }
}

bool FPaddlePracticeStep::Update()
{
    return RunStep();
}

namespace
{
    // Free Play boost is unlimited by default. A test of the normal boost rules turns it off, and restores it once its
    // queued steps have run.
    bool LimitFreePlayBoost(UWorld* World)
    {
        auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
        if (!Player) return true;
        const bool bWas = Player->GetPreferences().bFreePlayUnlimitedBoost;
        Player->SetFreePlayUnlimitedBoost(false);
        return bWas;
    }

    void RestoreFreePlayBoost(UWorld* World, bool bUnlimited)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([World, bUnlimited]
        {
            if (auto* Player = Cast<APaddlePlayerController>(World->GetFirstPlayerController())) Player->SetFreePlayUnlimitedBoost(bUnlimited);
            return true;
        }));
    }
}

bool FPaddleWaitForWorldTime::Update()
{
    return World->GetTimeSeconds() >= TargetTime;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBikeTest, "PaddleLeague.Bike.Offline",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBikeTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    auto* Bike = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Ball = Game ? Game->GetBall() : nullptr;
    if (!Bike || !Ball) return false;
    const bool bPrototype = FParse::Param(FCommandLine::Get(), TEXT("BikePrototype"));
    auto* Controller = CastChecked<APaddlePlayerController>(Player);
    const auto Original = Controller->Preferences;
    const auto Slot = Controller->BindingsSlot;
    const int32 Start = Controller->EquippedModel();
    if (!bPrototype)
    {
        Controller->BindingsSlot = TEXT("BikeGarageTest-") + FGuid::NewGuid().ToString();
        Controller->ShowHome();
        Controller->ChooseHome(APaddlePlayerController::GarageRow);
        const int32 BikeIndex = PaddleSkins::ModelIndex(TEXT("Bike"));
        for (int32 I = 0; I < PaddleSkins::Models().Num() && Controller->PreviewModel() != BikeIndex; ++I)
            TapKey(*Controller, EKeys::Left);
        TestTrue(TEXT("Preview does not change the active vehicle"), Controller->IsGarage()
            && Controller->PreviewModel() == BikeIndex && Controller->EquippedModel() == Start
            && Bike->IsBike() == PaddleSkins::Models()[Start].IsBike());
        TapKey(*Controller, EKeys::Enter);
        TestTrue(TEXT("Garage equips the bike without prototype settings"),
            Bike->IsBike() && !Bike->IsBikePrototype() && !Controller->IsGarage()
            && CastChecked<UBoxComponent>(Bike->GetRootComponent())->GetUnscaledBoxExtent().Equals(APaddleCar::BikeExtent()));
        if (Start != BikeIndex)
        {
            Controller->Preferences.CarModel = NAME_None;
            Controller->LoadSettings();
            TestEqual(TEXT("Garage saves the bike"), Controller->Preferences.CarModel, FName(TEXT("Bike")));
        }
        Controller->ChooseHome(0);
        Controller->FinishEntry();
    }
    if (!TestTrue(TEXT("Offline player uses the bike"), Bike->IsBike())) return false;

    const auto StockSpeed = MakeShared<double>(0.0);
    const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("BikeScreens"));
    for (int32 Side : {-1, 1})
    {
        for (int32 Lean : {0, -Side, Side})
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
            {
                Game->ResetPractice(*Bike);
                Ball->ResetTo(FVector(-1110, Side * 125, APaddleGameMode::BallStart.Z));
                SendKey(*Player, EKeys::W, IE_Pressed);
                SendKey(*Player, EKeys::SpaceBar, IE_Pressed);
                if (Lean) SendKey(*Player, Lean > 0 ? EKeys::D : EKeys::A, IE_Pressed);
                return true;
            }));
            ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .38));
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
            {
                const FVector Mass = Bike->GetActorTransform().TransformPositionNoScale(
                    APaddleCar::MassOffset() - FVector::UpVector * (Bike->BodyRideHeight() - APaddleCar::RideHeight));
                AddInfo(FString::Printf(TEXT("Side %d input %d lean %.2f mass %s contacts %d"),
                    Side, Lean, Bike->LeanDegrees(), *Mass.ToString(), Bike->GetWheelContacts()));
                if (!Lean) *StockSpeed = Bike->GetVelocity().X;
                TestTrue(TEXT("Manual lean holds the line"), FMath::Abs(Mass.Y) < 3 && Mass.X > -1360);
                TestTrue(TEXT("Lean reaches the target"), FMath::Abs(Bike->LeanDegrees() - 35 * Lean) < 4);
                TestTrue(TEXT("Banked bike stays grounded"), Bike->IsDriving());
                if (bCapture && Side == 1 && Lean >= 0)
                    FScreenshotRequest::RequestScreenshot(Lean ? TEXT("BikeLean.png") : TEXT("Bike.png"), true, false);
                return true;
            }));
            ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .52));
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
            {
                const FVector Position = Ball->GetActorLocation();
                AddInfo(FString::Printf(TEXT("Ball after pass %s"), *Position.ToString()));
                TestTrue(TEXT("Only a bank toward the ball makes contact"),
                    (FMath::Abs(Position.Y - Side * 125) > 5.0) == (Side == Lean));
                SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, EKeys::SpaceBar, IE_Released);
                if (Lean) SendKey(*Player, Lean > 0 ? EKeys::D : EKeys::A, IE_Released);
                return true;
            }));
        }
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        Game->ResetPractice(*Bike);
        SendKey(*Player, EKeys::W, IE_Pressed);
        SendKey(*Player, EKeys::D, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .85));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        AddInfo(FString::Printf(TEXT("Turn %s lean %.2f"), *Bike->GetActorForwardVector().ToString(), Bike->LeanDegrees()));
        TestTrue(TEXT("Steering banks and turns right"), Bike->LeanDegrees() > 20 && Bike->GetActorForwardVector().Y > .2);
        SendKey(*Player, EKeys::W, IE_Released);
        SendKey(*Player, EKeys::D, IE_Released);
        Game->ResetPractice(*Bike);
        TestTrue(TEXT("Reset clears lean"), FMath::IsNearlyZero(Bike->LeanDegrees()));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .35));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=] { TapKey(*Player, EKeys::E); return true; }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .28));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Bike jumps"), !Bike->IsDriving() && Bike->GetActorLocation().Z > 85);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 1.25));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Bike lands upright"), Bike->IsDriving() && Bike->GetActorUpVector().Z > .98);
        Bike->ResetTo(FTransform(FRotator(0,90,0), FVector(600, APaddleArena::HalfWidth - 1800, APaddleCar::RideHeight)));
        SendKey(*Player, EKeys::W, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Start = -1.]() mutable
    {
        if (Start < 0) Start = World->GetTimeSeconds();
        if (Bike->GetActorLocation().Z < 600 && World->GetTimeSeconds() - Start < 3.5) return false;
        TestTrue(TEXT("Climbs the bank onto the wall"), Bike->GetActorUpVector().Y < -.9 && Bike->IsDriving());
        SendKey(*Player, EKeys::W, IE_Released);
        TapKey(*Player, EKeys::E);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .45));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Jumps clear of the wall"), APaddleArena::HalfWidth - Bike->GetActorLocation().Y > 140);
        Game->StartDuel();
        Game->SkipIntroduction();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 3.2));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Bike vs car kickoff"), Game->IsDuel() && Bike->IsDriving() && Game->GetBot()
            && !Game->GetBot()->IsBike() && Game->GetBot()->IsBotDriver());
        if (bCapture) FScreenshotRequest::RequestScreenshot(TEXT("BikeDuel.png"), true, false);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    if (!bPrototype)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            Game->ReturnToTraining();
            Controller->ShowHome();
            Controller->ChooseHome(3);
            TestTrue(TEXT("Online menu remains accessible"), Controller->IsOnlineMenu());
            TapKey(*Controller, EKeys::Escape);
            Controller->ChooseHome(APaddlePlayerController::GarageRow);
            TestTrue(TEXT("Garage remains accessible with the bike equipped"), Controller->IsGarage()
                && PaddleSkins::Models()[Controller->PreviewModel()].IsBike());
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([bCapture, Frame = 0]() mutable
        {
            if (!bCapture) return true;
            if (++Frame == 60) FScreenshotRequest::RequestScreenshot(TEXT("GarageBike.png"), true, false);
            return Frame >= 65;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            TapKey(*Controller, EKeys::Right);
            TapKey(*Controller, EKeys::Escape);
            TestFalse(TEXT("Back equips the next car after the bike"), Bike->IsBike());
            Controller->ChooseHome(APaddlePlayerController::GarageRow);
            TapKey(*Controller, EKeys::Gamepad_DPad_Right);
            TapKey(*Controller, EKeys::Gamepad_FaceButton_Bottom);
            TestTrue(TEXT("Re-equipping a car restores the actual car hitbox"),
                !Bike->IsBike() && !Controller->IsGarage() && !Bike->HasBikeAccelerationBonus()
                && CastChecked<UBoxComponent>(Bike->GetRootComponent())->GetUnscaledBoxExtent().Equals(
                    FVector(APaddleCar::HalfLength, APaddleCar::HalfWidth, APaddleCar::RoofHeight)));
            UGameplayStatics::DeleteGameInSlot(Controller->BindingsSlot, 0);
            Controller->BindingsSlot = Slot;
            Controller->Preferences = Original;
            Controller->ApplyCarModel(Start);
            Controller->ChooseHome(0);
            Controller->FinishEntry();
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .4));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            TestTrue(TEXT("Restored vehicle settles at its ride height"), Bike->IsDriving()
                && FMath::Abs(Bike->GetActorLocation().Z - Bike->BodyRideHeight()) < 2.);
            return true;
        }));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        Game->ReturnToTraining();
        auto* Local = CastChecked<APaddlePlayerController>(Player);
        Local->ShowHome();
        Local->ChooseHome(3);
        Local->ChooseHome(APaddlePlayerController::GarageRow);
        TestTrue(TEXT("Offline options replace Online and Garage"), !Local->IsOnlineMenu()
            && Bike->ShowsBikeOverlay() && Bike->HasBikeAccelerationBonus());
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, Frames = 0]() mutable
    {
        if (!bCapture) return true;
        // The home camera and Slate need a few frames to replace the duel view while paused.
        if (++Frames == 40) FScreenshotRequest::RequestScreenshot(TEXT("BikeMenu.png"), true, false);
        return Frames >= 45;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        auto* Local = CastChecked<APaddlePlayerController>(Player);
        Local->ChooseHome(0);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .65));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Back in bike practice"), !Game->IsDuel() && Bike->IsDriving());
        if (bCapture) FScreenshotRequest::RequestScreenshot(TEXT("BikeOverlay.png"), true, false);
        SendKey(*Player, EKeys::W, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .38));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const double BonusSpeed = Bike->GetVelocity().X;
        AddInfo(FString::Printf(TEXT("Acceleration trial %.1f cm/s"), BonusSpeed));
        TestTrue(TEXT("Bonus improves ground acceleration"), *StockSpeed > 300 && BonusSpeed > *StockSpeed * 1.03);
        SendKey(*Player, EKeys::W, IE_Released);
        Bike->ToggleBikeAcceleration();
        Bike->ToggleBikeOverlay();
        Game->ResetPractice(*Bike);
        SendKey(*Player, EKeys::S, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .38));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Reverses upright"), Bike->GetVelocity().X < -300 && Bike->IsDriving());
        SendKey(*Player, EKeys::S, IE_Released);
        Game->ResetPractice(*Bike);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHandlingTest, "PaddleLeague.Practice.AerialHandling",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleHandlingTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!TestNotNull(TEXT("The practice car is available"), Car)
        || !TestNotNull(TEXT("The practice game mode is running"), Game))
    {
        return false;
    }

    const FTransform AirStart(FVector(-1800.0, 0.0, 700.0));
    Car->ResetTo(AirStart);
    SendKey(*Player, EKeys::S, IE_Pressed);
    SendKey(*Player, EKeys::D, IE_Pressed);
    const double StartedAt = World->GetTimeSeconds();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.27));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, AirStart]
        {
            const FVector Nose = Car->GetActorForwardVector();
            TestTrue(TEXT("Pitch and yaw work together in the air"), Nose.Z > 0.23 && Nose.Y > 0.20);
            SendKey(*Player, EKeys::S, IE_Released);
            Car->ResetTo(AirStart);
            SendKey(*Player, EKeys::LeftControl, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.54));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, AirStart]
        {
            TestTrue(TEXT("Regular air roll changes steering input from yaw to roll"),
                Car->GetActorUpVector().Y > 0.4 && FMath::Abs(Car->GetActorForwardVector().Y) < 0.16);
            SendKey(*Player, EKeys::LeftControl, IE_Released);
            Car->ResetTo(AirStart);
            SendKey(*Player, EKeys::Q, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.81));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, AirStart]
        {
            TestTrue(TEXT("Directional air roll left works alongside yaw"),
                Car->GetActorUpVector().Y < -0.4 && Car->GetActorForwardVector().Y > 0.14);
            SendKey(*Player, EKeys::Q, IE_Released);
            SendKey(*Player, EKeys::D, IE_Released);
            Car->ResetTo(AirStart);
            SendKey(*Player, EKeys::C, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 1.08));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, Game]
        {
            TestTrue(TEXT("Directional air roll right rotates the opposite way"), Car->GetActorUpVector().Y > 0.4);
            SendKey(*Player, EKeys::C, IE_Released);
            Game->ResetPractice(*Car);
            Car->Launch(FVector(633, 413, 0));
            SendKey(*Player, EKeys::SpaceBar, IE_Pressed);
            TapKey(*Player, EKeys::V);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 1.35));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, Game]
        {
            // The reference's tyres take about 40% of the sideways speed per step at full grip, so without the
            // handbrake nothing is left after 0.27 s. The handbrake ramps to a tenth of that grip over 0.2 s.
            AddInfo(FString::Printf(TEXT("Powerslide lateral speed %.0f of 413 cm/s"), Car->GetVelocity().Y));
            TestTrue(TEXT("Powerslide preserves lateral speed"), Car->GetVelocity().Y > 30.0);
            TestTrue(TEXT("The camera action enables ball tracking"), Car->IsBallCameraActive());
            FMinimalViewInfo View;
            Car->CalcCamera(1.0f / 60.0f, View);
            const FVector ToBall = (Game->GetBall()->GetActorLocation() - View.Location).GetSafeNormal();
            TestTrue(TEXT("Ball camera faces toward the ball"), FVector::DotProduct(ToBall, View.Rotation.Vector()) > 0.90);
            SendKey(*Player, EKeys::SpaceBar, IE_Released);
            TapKey(*Player, EKeys::V);
            Game->ResetPractice(*Car);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 1.40));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, Game]
        {
            TestFalse(TEXT("The camera action returns to chase view"), Car->IsBallCameraActive());
            APaddleBall* Ball = Game->GetBall();
            Ball->ResetTo(Car->GetActorLocation() + FVector(-33.0, 10.0, APaddleCar::RoofHeight + APaddleBall::Radius + 2.0));
            const FVector Velocity(720, 0, 0);
            Car->Launch(Velocity);
            Ball->Launch(Velocity);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 1.90));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, Game]
        {
            const FVector RelativeBall = Game->GetBall()->GetActorLocation() - Car->GetActorLocation();
            TestTrue(FString::Printf(TEXT("The ball balances on the moving roof (offset %s)"), *RelativeBall.ToCompactString()),
                RelativeBall.Z > APaddleCar::RoofHeight + APaddleBall::Radius - 10.0 && RelativeBall.Size2D() < 85.0);
            Game->ResetPractice(*Car);
            return true;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleArenaTest, "PaddleLeague.Practice.ArenaRampsAndGoals",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleArenaTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = World ? Cast<APaddleBall>(UGameplayStatics::GetActorOfClass(World, APaddleBall::StaticClass())) : nullptr;
    if (!TestNotNull(TEXT("The practice car is available"), Car)
        || !TestNotNull(TEXT("The practice game mode is running"), Game)
        || !TestNotNull(TEXT("The practice ball is available"), Ball))
    {
        return false;
    }

    const UBoxComponent* Chassis = CastChecked<UBoxComponent>(Car->GetRootComponent());
    const USphereComponent* Sphere = CastChecked<USphereComponent>(Ball->GetRootComponent());
    // The reference's Octane hitbox and ball (1 uu = 1 cm).
    TestTrue(TEXT("Car hitbox is the Octane's 120.5 x 86.7 x 38.7 cm"),
        (Chassis->GetScaledBoxExtent() * 2).Equals(FVector(120.507, 86.6994, 38.6591), 0.01));
    TestTrue(TEXT("Ball radius is 91.25 cm"), FMath::IsNearlyEqual(Sphere->GetScaledSphereRadius(), 91.25f));
    TestTrue(TEXT("Ball weighs one sixth of car"), FMath::IsNearlyEqual(Chassis->GetMass(), Sphere->GetMass() * 6, 0.01f));

    // Measure the inside faces. Wall thickness must not eat into playable space.
    const auto CheckSurface = [this, World](const TCHAR* Name, FVector Start, FVector Expected)
    {
        FHitResult Hit;
        const FVector End = Expected + (Expected - Start).GetSafeNormal() * 200;
        TestTrue(Name, World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic))
            && Hit.ImpactPoint.Equals(Expected, 1.0));
    };
    for (double Side : {-1., 1.})
    for (double Post : {-1., 1.})
    {
        const double X = Side * (APaddleArena::HalfLength - 85.);
        const double Y = Post * (APaddleArena::GoalHalfWidth + 34.);
        FHitResult Cap;
        TestFalse(TEXT("No vertical cap across the post approach"), World->LineTraceSingleByObjectType(
            Cap, FVector(Side * 5080, 0, 40), FVector(Side * 5080, Post * 1100, 40), FCollisionObjectQueryParams(ECC_WorldStatic)));
        CheckSurface(TEXT("Flat beside the post"), {X,Y,250}, {X,Y,0});
        CheckSurface(TEXT("No abrupt end to the bank"), {X,Y + 100*Post,250}, {X,Y + 100*Post,0});
        CheckSurface(TEXT("Bank returns to full radius"), {X,Y + 600*Post,250},
            {X,Y + 600*Post,256 - FMath::Sqrt(256.*256 - 171.*171)});
    }
    CheckSurface(TEXT("Side wall"), FVector(0, 0, 533), FVector(0, 4096, 533));
    CheckSurface(TEXT("End wall"), FVector(0, 2000, 533), FVector(5120, 2000, 533));
    CheckSurface(TEXT("Corner bevel"), FVector(3968, 2944, 533), FVector(4544, 3520, 533));
    CheckSurface(TEXT("Ceiling"), FVector(0, 0, 533), FVector(0, 0, 2048));
    CheckSurface(TEXT("Goal back"), FVector(0, 0, 333), FVector(6000, 0, 333));
    CheckSurface(TEXT("Crossbar"), FVector(5120, 0, 333), FVector(5120, 0, APaddleArena::GoalHeight));
    CheckSurface(TEXT("Goal post"), FVector(5120, 0, 333), FVector(5120, APaddleArena::GoalHalfWidth, 333));

    Game->ResetPractice(*Car);
    Car->ResetTo(FTransform(FRotator(0, 90, 0), FVector(400.0, APaddleArena::HalfWidth - 513.0, APaddleCar::RideHeight)));
    const double StartedAt = World->GetTimeSeconds();
    const int32 StartingGoals = Game->GetGoalsScored();
    SendKey(*Player, EKeys::W, IE_Pressed);

    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Car, Game, StartedAt, PeakZ = Car->GetActorLocation().Z, PeakY = 0.0]() mutable
        {
            const FVector Location = Car->GetActorLocation();
            PeakZ = FMath::Max(PeakZ, Location.Z);
            PeakY = FMath::Max(PeakY, Location.Y);
            if (World->GetTimeSeconds() < StartedAt + 1.8)
            {
                return false;
            }
            SendKey(*Player, EKeys::W, IE_Released);
            TestTrue(FString::Printf(TEXT("Throttle drives the car up the bank (peak height %.1f)"), PeakZ),
                PeakZ > APaddleCar::RideHeight + 67.0);
            TestTrue(TEXT("The bank meets the retaining wall"),
                PeakY > APaddleArena::HalfWidth - 173.0 && PeakY < APaddleArena::HalfWidth);
            Game->ResetPractice(*Car);
            return true;
        }));

    // Cross the old end cap at speed, about one car width off the wall.
    // The full bank would lift or stop the outside wheels here.
    for (double Side : {-1., 1.})
    for (double Post : {-1., 1.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            Car->ResetTo(FTransform(FRotator(0, Post * 90., 0),
                FVector(Side * (APaddleArena::HalfLength - 105.), Post * 725., APaddleCar::RideHeight)));
            Car->Launch({0, Post * 2000., 0});
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .18));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this]
        {
            const FVector Location = Car->GetActorLocation();
            TestTrue(TEXT("Car clears the post without a hop or stop"),
                Post * Location.Y > 1010. && Location.Z < APaddleCar::RideHeight + 8. && Car->GetActorUpVector().Z > .98);
            Game->ResetPractice(*Car);
            return true;
        }));
    }

    const FVector CornerHeading = FVector(1.0, 1.0, 0.0).GetSafeNormal();
    const FVector CornerCenter(APaddleArena::HalfLength - APaddleArena::CornerCut, APaddleArena::HalfWidth - APaddleArena::CornerCut, 0.0);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Ball, CornerCenter, CornerHeading]
        {
            Ball->ResetTo(CornerCenter + CornerHeading * 167.0 + FVector(0, 0, APaddleBall::Radius + 2.0));
            Ball->Launch(CornerHeading * 2133.0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Ball, CornerCenter, CheckUntil = 0.0, PeakZ = 0.0]() mutable
        {
            if (CheckUntil == 0.0)
            {
                CheckUntil = World->GetTimeSeconds() + 0.64;
            }
            const FVector Location = Ball->GetActorLocation();
            PeakZ = FMath::Max(PeakZ, Location.Z);
            if (Location.X <= CornerCenter.X || Location.Y <= CornerCenter.Y
                || FVector::Dist2D(CornerCenter, Location) >= APaddleArena::CornerCut / UE_SQRT_2)
            {
                AddError(TEXT("The ball leaked through the diagonal corner or reset"));
                return true;
            }
            if (World->GetTimeSeconds() < CheckUntil)
            {
                return false;
            }
            TestTrue(FString::Printf(TEXT("The ball rolls up the corner (peak %.1f)"), PeakZ),
                PeakZ > APaddleBall::Radius + 110.0);
            return true;
        }));

    for (const double Side : {1.0, -1.0})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [Ball, Side]
            {
                Ball->ResetTo(FVector(Side * (APaddleArena::HalfLength - 103.0), 0.0, APaddleBall::Radius + 2.0));
                Ball->Launch(FVector(Side * 1000.0, 0, 0));
                return true;
            }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 1.4f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [this, Game, Ball, StartingGoals, Side]
            {
                TestEqual(TEXT("The entered goal scores once"), Game->GetGoalsScored(), StartingGoals + (Side > 0 ? 1 : 2));
                TestTrue(TEXT("A goal brings the ball back to midfield"), Ball->GetActorLocation().SizeSquared2D() < 100.0);
                return true;
            }));
    }

    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Ball]
        {
            Ball->ResetTo(FVector(0, 0, APaddleArena::RoofHeight - 127.0));
            Ball->Launch(FVector(0, 0, 1233.0));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.35f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, Game, Ball]
        {
            TestTrue(TEXT("The roof keeps an upward shot inside play"), Ball->GetActorLocation().Z < APaddleArena::RoofHeight
                && Ball->GetVelocity().Z < 0.0);
            Game->ResetPractice(*Car);
            return true;
        }));

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleWallTest, "PaddleLeague.Practice.WallDriveAndCamera",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleWallTest::RunTest(const FString& Parameters)
{
    const bool bBoostWas = LimitFreePlayBoost(AutomationCommon::GetAnyGameWorld());
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Car || !Game || !Game->GetBall())
    {
        AddError(TEXT("Wall test needs a practice car, arena and ball"));
        return false;
    }

    const bool bOriginalCamera = Car->IsBallCameraActive();
    const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("PaddleWallScreens"));
    FCollisionObjectQueryParams Obstructions(ECC_Pawn);
    Obstructions.AddObjectTypesToQuery(ECC_WorldStatic);
    enum EWallRun { Right, Left, ChaseRight, ChaseLeft, BoostApproach, Corner };
    enum class EDriveStage { Approach, Boost, Steer, Jump, Pitch, Land };
    for (const EWallRun Run : {Right, Left, ChaseRight, ChaseLeft, BoostApproach, Corner})
    {
        const double Side = Run == Left || Run == ChaseLeft ? -1.0 : 1.0;
        const bool bTrack = Run != ChaseRight && Run != ChaseLeft;
        const FVector Outward = Run == Corner ? FVector(1, 1, 0).GetSafeNormal() : FVector(0, Side, 0);
        const FVector Wall = Run == Corner ? FVector(APaddleArena::HalfLength - APaddleArena::CornerCut, APaddleArena::HalfWidth - APaddleArena::CornerCut, 0) + Outward * (APaddleArena::CornerCut / UE_SQRT_2)
            : FVector(600, Side * APaddleArena::HalfWidth, 0);
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=]
            {
                Game->ResetPractice(*Car);
                if (Run == BoostApproach)
                {
                    SendKey(*Player, EKeys::D, IE_Pressed);
                }
                else
                {
                    Car->ResetTo(FTransform(Outward.Rotation(), Wall - Outward * 2490.0 + FVector(0, 0, APaddleCar::RideHeight)));
                }
                if (Car->IsBallCameraActive() != bTrack)
                {
                    TapKey(*Player, EKeys::V);
                }
                SendKey(*Player, EKeys::W, IE_Pressed);
                return true;
            }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Start = -1.0, JumpAt = -1.0, SteeringAt = -1.0, Peak = 0.0, InitialRight = FVector::ZeroVector,
                JumpNormal = FVector::ZeroVector, JumpPlane = FVector::ZeroVector,
                Stage = EDriveStage::Approach, bLost = false, bJumpCaptured = false, bDescentCaptured = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Start < 0.0)
                {
                    Start = Now;
                }
                if (Run == BoostApproach && Stage == EDriveStage::Approach && Now - Start >= 0.96)
                {
                    SendKey(*Player, EKeys::D, IE_Released);
                    SendKey(*Player, EKeys::LeftShift, IE_Pressed);
                    Stage = EDriveStage::Boost;
                }
                const FVector Position = Car->GetActorLocation();
                const FVector Up = Car->GetActorUpVector();
                // The boosted line reaches the rounded shoulder. Measure
                // separation from the local playing face throughout the turn.
                static const auto Walls = PaddleCourtGeometry::WallSegments(EPaddleMap::Standard);
                double WallGap = TNumericLimits<double>::Max();
                FVector FaceNormal = Outward;
                for (const auto& Face : Walls)
                {
                    const double Gap = FVector2D::DotProduct(FVector2D(Position) - Face.A, Face.Inside)
                        - PaddleCourtGeometry::WallThickness * .5;
                    if (Gap < WallGap)
                    {
                        WallGap = Gap;
                        FaceNormal = -FVector(Face.Inside, 0);
                    }
                }
                Peak = FMath::Max(Peak, Position.Z);
                const FMinimalViewInfo& View = Player->PlayerCameraManager->GetCameraCacheView();
                const FVector ToBall = Game->GetBall()->GetActorLocation() - View.Location;
                const FVector Local = View.Rotation.UnrotateVector(ToBall);
                const double HalfWidth = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * Local.X;
                const bool bInFrame = FMath::Abs(Local.Y) + APaddleBall::Radius < HalfWidth
                    && FMath::Abs(Local.Z) + APaddleBall::Radius < HalfWidth * 9.0 / 16.0;
                TSet<FPrimitiveComponentId> Hidden;
                Player->BuildHiddenComponentList(View.Location, Hidden);
                TArray<FHitResult> Hits;
                FCollisionQueryParams Sight;
                Sight.bReturnFaceIndex = true;
                World->LineTraceMultiByObjectType(Hits, View.Location, Game->GetBall()->GetActorLocation(), Obstructions, Sight);
                // Solid walls and the ceiling collide through hidden shapes and draw as fading patches.
                const bool bBlocked = PatchBlocks(Game->GetStyle()->GetSightFade(), View.Location, Game->GetBall()->GetActorLocation())
                    || Hits.ContainsByPredicate([&Hidden, &ToBall](const FHitResult& Hit)
                {
                    // The banks and goal curves are hidden collision meshes that the style draws as identical
                    // copies, so they count as drawn.
                    auto* Mesh = Cast<UProceduralMeshComponent>(Hit.GetComponent());
                    if (!Hit.GetComponent() || (!Hit.GetComponent()->IsVisible() && !Mesh)
                        || Hidden.Contains(Hit.GetComponent()->GetPrimitiveSceneId())) return false;
                    // The banks collide on both sides, but only the inward faces render.
                    if (Mesh)
                    {
                        const FProcMeshSection* Surface = Mesh->GetProcMeshSection(0);
                        if (Surface && Surface->ProcIndexBuffer.IsValidIndex(3 * Hit.FaceIndex) && !Mesh->GetMaterial(0)->IsTwoSided())
                        {
                            const int32 Index = Surface->ProcIndexBuffer[3 * Hit.FaceIndex];
                            return FVector::DotProduct(Surface->ProcVertexBuffer[Index].Normal, ToBall) < 0;
                        }
                    }
                    return true;
                });
                const FVector LocalCar = View.Rotation.UnrotateVector(Position - View.Location);
                const double CarWidth = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * LocalCar.X;
                const bool bCarVisible = FMath::Abs(LocalCar.Y) < CarWidth && LocalCar.Z < 0 && -LocalCar.Z < CarWidth * 9.0 / 16.0;
                // The ball-cam boom contracts when driving toward the lens. Verify the signed travel on
                // every frame, including the boosted approach. Chase can also move to clear an obstacle. At the retail turn rate
                // chase reaches the wall view a little sooner, which briefly shortens the boom by under 1%.
                const auto& Camera = CastChecked<APaddlePlayerController>(Player)->GetPreferences();
                // Ball cam's boom runs from its focus above the car, car cam's from the car.
                const double Boom = FVector::Dist(View.Location, bTrack ? Car->GetBallCamFocus() : Position);
                const double Target = Camera.CameraDistanceCm() + Car->GetCameraPullbackCm();
                const bool bBadDistance = bTrack ? FMath::Abs(Boom - Target) > 0.1 : Boom < 220.;
                if (!bLost && Now - Start > 0.1 && ((bTrack && (!bInFrame || bBlocked || !bCarVisible)) || bBadDistance))
                {
                    bLost = true;
                    AddError(FString::Printf(TEXT("Run %d lost view at %s, camera %s, local ball %s, car %s, blocked %d, FOV %.1f, boom %.2f target %.2f"),
                        Run, *Position.ToString(), *View.Location.ToString(), *Local.ToString(), *LocalCar.ToString(),
                        bBlocked, View.FOV, Boom, Target));
                }
                if ((Stage == EDriveStage::Approach || Stage == EDriveStage::Boost)
                    && Position.Z > 730.0 && WallGap < 85.0 && FVector::DotProduct(Up, FaceNormal) < -0.93)
                {
                    Stage = EDriveStage::Steer;
                    SteeringAt = Now;
                    InitialRight = Car->GetActorRightVector();
                    SendKey(*Player, EKeys::LeftShift, IE_Released);
                    SendKey(*Player, EKeys::D, IE_Pressed);
                }
                // Measure the change from the entry heading, including the oblique boosted approach.
                const double Turn = FVector::DotProduct(Car->GetActorForwardVector(), InitialRight);
                if (Stage == EDriveStage::Steer
                    && ((Position.Z > 1050.0 && Turn > 0.15) || Now - SteeringAt > 0.38))
                {
                    TestTrue(FString::Printf(TEXT("Run %d climbs and steers (height %.1f, gap %.1f, turn %.2f)"),
                        Run, Position.Z, WallGap, Turn), Position.Z > 930.0 && WallGap < 85.0 && Turn > 0.09);
                    if (bCapture)
                    {
                        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Wall%d.png"), Run), true, false);
                    }
                    SendKey(*Player, EKeys::D, IE_Released);
                    SendKey(*Player, EKeys::W, IE_Released);
                    TapKey(*Player, EKeys::E);
                    Stage = EDriveStage::Jump;
                    JumpAt = Now;
                    JumpNormal = FaceNormal;
                    JumpPlane = Position + FaceNormal * WallGap;
                }
                // Compare the jump to the takeoff plane. The next part of
                // the turn curves back underneath an obliquely jumping car.
                const double JumpGap = FVector::DotProduct(JumpPlane - Position, JumpNormal);
                if (Stage == EDriveStage::Jump && bCapture && !bJumpCaptured && JumpGap > 165.0)
                {
                    bJumpCaptured = true;
                    FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Jump%d.png"), Run), true, false);
                    return false;
                }
                if (Stage == EDriveStage::Jump && (JumpGap > (Run == BoostApproach ? 165. : 200.) || Now - JumpAt > 0.65))
                {
                    AddInfo(FString::Printf(TEXT("Run %d peak %.0f, takeoff distance %.0f, clearance %.0f"), Run, Peak, JumpGap, WallGap));
                    TestTrue(FString::Printf(TEXT("Wall jump moves toward the field, speed away %.1f"),
                        -FVector::DotProduct(Car->GetVelocity(), JumpNormal)),
                        JumpGap > 160.0 && WallGap > APaddleCar::RideHeight &&
                        FVector::DotProduct(Car->GetVelocity(), JumpNormal) < -240.0);
                    if (Run != Right)
                    {
                        return true;
                    }
                    Stage = EDriveStage::Pitch;
                    SendKey(*Player, EKeys::W, IE_Pressed);
                }
                if (Stage == EDriveStage::Pitch || Stage == EDriveStage::Land)
                {
                    if (Stage == EDriveStage::Pitch && (Up.Z > 0.92 || Now - JumpAt > 0.92))
                    {
                        Stage = EDriveStage::Land;
                        SendKey(*Player, EKeys::W, IE_Released);
                    }
                    if (bCapture && !bDescentCaptured && Position.Z < 1500.0 && Car->GetVelocity().Z < -300.0)
                    {
                        FScreenshotRequest::RequestScreenshot(TEXT("Descent.png"), true, false);
                        bDescentCaptured = true;
                    }
                    if (Position.Z < APaddleCar::RideHeight + 8.0 && Up.Z > 0.95)
                    {
                        AddInfo(TEXT("Landed wheels down after the wall jump"));
                        return true;
                    }
                    if (Now - JumpAt > 5.0)
                    {
                        AddError(FString::Printf(TEXT("Failed to land after the wall jump at %s, up %s"),
                            *Position.ToString(), *Up.ToString()));
                        return true;
                    }
                    return false;
                }
                if (Stage != EDriveStage::Jump && Now - Start > 4.5)
                {
                    SendKey(*Player, EKeys::LeftShift, IE_Released);
                    SendKey(*Player, EKeys::D, IE_Released);
                    SendKey(*Player, EKeys::W, IE_Released);
                    AddError(FString::Printf(TEXT("Run %d failed to climb, peak %.0f at %s up %s"), Run, Peak, *Position.ToString(), *Up.ToString()));
                    return true;
                }
                return false;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=]
        {
            if (Car->IsBallCameraActive() != bOriginalCamera)
            {
                TapKey(*Player, EKeys::V);
            }
            Game->ResetPractice(*Car);
            return true;
        }));
    RestoreFreePlayBoost(AutomationCommon::GetAnyGameWorld(), bBoostWas);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleDrivingTest, "PaddleLeague.Practice.Driving",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleDrivingTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Car || !Game)
    {
        AddError(TEXT("Missing practice car or game"));
        return false;
    }
    const FVector Origin(-3200, 650, APaddleCar::RideHeight);
    const auto StartDriving = [=](double Speed)
    {
        Car->ResetTo(FTransform(Origin));
        Car->Launch(FVector(Speed, 0, 0));
    };
    Game->ResetPractice(*Car);
    StartDriving(0);
    Car->RefillBoost(50);
    SendKey(*Player, EKeys::W, IE_Pressed);
    SendKey(*Player, EKeys::LeftShift, IE_Pressed);
    const double Start = World->GetTimeSeconds();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Release = -1.0, Speed = 0.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Release < 0 && Now - Start >= 1.85)
            {
                Speed = Car->GetVelocity().X;
                Release = Now;
                SendKey(*Player, EKeys::LeftShift, IE_Released);
                if (FParse::Param(FCommandLine::Get(), TEXT("PaddleDriveScreens")))
                {
                    FScreenshotRequest::RequestScreenshot(TEXT("TopSpeed.png"), true, false);
                }
            }
            if (Release < 0 || Now - Release < 0.60)
            {
                return false;
            }
            const double After = Car->GetVelocity().X;
            AddInfo(FString::Printf(TEXT("Boost release %.1f to %.1f cm/s in %.3f s"), Speed, After, Now - Release));
            TestTrue(TEXT("Boost reaches the cap and throttle retains momentum"),
                FMath::Abs(Speed - PaddlePhysics::MaxSpeed) < 12 && After > 0.98 * Speed);
            SendKey(*Player, EKeys::W, IE_Released);
            StartDriving(2000);
            SendKey(*Player, EKeys::S, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            const double Distance = Car->GetActorLocation().X - Origin.X;
            if (Car->GetVelocity().X > 0 && Distance < 1200 && World->GetTimeSeconds() - Start < 4.0)
            {
                return false;
            }
            AddInfo(FString::Printf(TEXT("Stopping distance from 2000 cm/s: %.1f cm"), Distance));
            // The reference brakes at 3500 cm/s^2 once the wheels have the brake: 571 cm from 2000 cm/s.
            TestTrue(TEXT("Counter-throttle stops the car in about 5.7 m"), Distance > 520 && Distance < 620);
            SendKey(*Player, EKeys::S, IE_Released);
            return true;
        }));
    for (const bool bDrift : {false, true})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Begin = -1.0, Released = -1.0]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Begin < 0)
                {
                    Begin = Now;
                    StartDriving(1800);
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    SendKey(*Player, EKeys::D, IE_Pressed);
                    if (bDrift)
                    {
                        SendKey(*Player, EKeys::SpaceBar, IE_Pressed);
                    }
                }
                if (Released < 0 && Now - Begin >= 0.5)
                {
                    Released = Now;
                    const double Turn = Car->GetActorRotation().Yaw;
                    AddInfo(FString::Printf(TEXT("Turn after %.3f s, drift %d: %.1f degrees"), Now - Begin, bDrift, Turn));
                    // From 1800 cm/s the reference turns about 47 degrees in 0.5 s with grip, about 69 powersliding.
                    TestTrue(TEXT("Powerslide turns tighter than normal steering"), bDrift ? Turn > 60.0 : Turn > 35 && Turn < 55);
                    SendKey(*Player, EKeys::SpaceBar, IE_Released);
                    SendKey(*Player, EKeys::D, IE_Released);
                }
                if (Released < 0 || Now - Released < 0.55)
                {
                    return false;
                }
                const double Slip = FMath::Abs(FVector::DotProduct(Car->GetVelocity(), Car->GetActorRightVector()));
                AddInfo(FString::Printf(TEXT("Residual lateral speed, drift %d: %.1f cm/s"), bDrift, Slip));
                TestTrue(TEXT("Tires recover grip after the turn"), Slip < 150);
                SendKey(*Player, EKeys::W, IE_Released);
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Began = -1.0, Released = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                Began = Now;
                StartDriving(1800);
                SendKey(*Player, EKeys::W, IE_Pressed);
                SendKey(*Player, EKeys::D, IE_Pressed);
                SendKey(*Player, EKeys::SpaceBar, IE_Pressed);
            }
            if (Released < 0 && (Car->GetActorForwardVector().X < -0.93 || Now - Began > 1.15))
            {
                SendKey(*Player, EKeys::D, IE_Released);
                SendKey(*Player, EKeys::SpaceBar, IE_Released);
                Released = Now;
            }
            if (Released < 0 || Now - Released < 0.65)
            {
                return false;
            }
            AddInfo(FString::Printf(TEXT("Drift U-turn: %.2f s steering, heading %.1f, exit speed X %.1f"),
                Released - Began, Car->GetActorRotation().Yaw, Car->GetVelocity().X));
            TestTrue(TEXT("Car drives away from the turn facing back down the court"),
                Car->GetActorForwardVector().X < -0.70 && Car->GetVelocity().X < -200.0);
            SendKey(*Player, EKeys::W, IE_Released);
            Game->ResetPractice(*Car);
            return true;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRecoveryTest, "PaddleLeague.Practice.FlightAndRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRecoveryTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Car || !Game)
    {
        AddError(TEXT("Missing practice car or game"));
        return false;
    }
    const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("PaddleDriveScreens"));
    UPrimitiveComponent* Body = CastChecked<UPrimitiveComponent>(Car->GetRootComponent());

    // Pitch back, release the stick and jump again while boosting.
    Game->ResetPractice(*Car);
    SendKey(*Player, EKeys::E, IE_Pressed);
    SendKey(*Player, EKeys::S, IE_Pressed);
    SendKey(*Player, EKeys::LeftShift, IE_Pressed);
    const double Start = World->GetTimeSeconds();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 0.20));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        SendKey(*Player, EKeys::E, IE_Released);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 0.43));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        SendKey(*Player, EKeys::S, IE_Released);
        TapKey(*Player, EKeys::E);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 0.86));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        SendKey(*Player, EKeys::LeftShift, IE_Released);
        AddInfo(FString::Printf(TEXT("Launch at 0.86 s: height %.1f, climb %.1f"), Car->GetActorLocation().Z, Car->GetVelocity().Z));
        TestTrue(TEXT("Fast aerial climbs under boost"), Car->GetActorLocation().Z > 400 && Car->GetVelocity().Z > 600);
        if (bCapture)
        {
            FScreenshotRequest::RequestScreenshot(TEXT("Aerial.png"), true, false);
        }
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.10f));

    // Deliberately jump from a high wall. The flip window must expire in flight.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Began = -1.0, Attempt = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                Car->ResetTo(FTransform(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, -FVector::RightVector).ToQuat(),
                    FVector(400, APaddleArena::HalfWidth - APaddleCar::RideHeight, 1333)));
                TapKey(*Player, EKeys::E);
                Began = Now;
            }
            if (Now - Began > 1.32 && Attempt < 0)
            {
                AddInfo(FString::Printf(TEXT("Timed attempt location %s, velocity %s, up %s"),
                    *Car->GetActorLocation().ToString(), *Car->GetVelocity().ToString(), *Car->GetActorUpVector().ToString()));
                TestTrue(TEXT("Wall launch is airborne"), Car->GetActorLocation().Y < APaddleArena::HalfWidth - 300 && Car->GetActorLocation().Z > 400);
                Attempt = Now;
                SendKey(*Player, EKeys::W, IE_Pressed);
                TapKey(*Player, EKeys::E);
            }
            if (Attempt < 0 || Now - Attempt < 0.11)
            {
                return false;
            }
            TestTrue(FString::Printf(TEXT("Late input only pitches after a deliberate jump at %s, spin %.1f"),
                *Car->GetVelocity().ToString(), Body->GetPhysicsAngularVelocityInRadians().Size()),
                Body->GetPhysicsAngularVelocityInRadians().Size() < 4.0 && FMath::Abs(Car->GetVelocity().X) < 67);
            SendKey(*Player, EKeys::W, IE_Released);
            Game->ResetPractice(*Car);
            return true;
        }));

    // Cancel a backflip near the inverted position, then roll onto the wheels.
    enum class EHalfFlip { Hop, Reverse, Cancel, Countersteer, Roll, Land };
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Stage = EHalfFlip::Hop, Began = -1.0, bRolling = false]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                SendKey(*Player, EKeys::E, IE_Pressed);
                Began = Now;
            }
            const double Elapsed = Now - Began;
            const FVector Nose = Car->GetActorForwardVector();
            const FVector Up = Car->GetActorUpVector();
            if (Stage == EHalfFlip::Hop && Elapsed >= 0.19)
            {
                SendKey(*Player, EKeys::E, IE_Released);
                Stage = EHalfFlip::Reverse;
            }
            else if (Stage == EHalfFlip::Reverse)
            {
                SendKey(*Player, EKeys::S, IE_Pressed);
                TapKey(*Player, EKeys::E);
                Stage = EHalfFlip::Cancel;
            }
            // Cancel well before upside down: the reference's cancel only stops the dodge's pitch torque, and
            // pitch damping lets the spin carry on for about another 100 degrees.
            else if (Stage == EHalfFlip::Cancel && Nose.Z > 0.0 && Nose.X < 0.35)
            {
                SendKey(*Player, EKeys::S, IE_Released);
                SendKey(*Player, EKeys::W, IE_Pressed);
                Stage = EHalfFlip::Countersteer;
            }
            // Hold counter-pitch through the remaining powered part of the backflip (0.65 s from the dodge at
            // 0.19 s): letting go earlier hands the pitch back to the dodge.
            else if (Stage == EHalfFlip::Countersteer && Elapsed >= 0.86)
            {
                SendKey(*Player, EKeys::W, IE_Released);
                Stage = EHalfFlip::Roll;
            }
            else if (Stage == EHalfFlip::Roll && bRolling && Up.Z > 0.78)
            {
                SendKey(*Player, EKeys::Q, IE_Released);
                Stage = EHalfFlip::Land;
            }
            // Roll only once the nose points back: rolling while it points up would turn the heading instead.
            if (!bRolling && (Stage == EHalfFlip::Countersteer || Stage == EHalfFlip::Roll) && Nose.X < -0.85)
            {
                SendKey(*Player, EKeys::Q, IE_Pressed);
                bRolling = true;
            }
            const bool bTouchedDown = Stage == EHalfFlip::Land && Car->IsDriving() && Up.Z > 0.93
                && Car->GetActorLocation().Z < APaddleCar::RideHeight + 10;
            if (!bTouchedDown && Elapsed < 3.0)
            {
                return false;
            }
            SendKey(*Player, EKeys::Q, IE_Released);
            SendKey(*Player, EKeys::S, IE_Released);
            AddInfo(FString::Printf(TEXT("Half flip at landing: nose X %.2f, up Z %.2f, velocity X %.1f, height %.1f"),
                Nose.X, Up.Z, Car->GetVelocity().X, Car->GetActorLocation().Z));
            TestTrue(TEXT("Half flip lands wheels down facing the new direction"),
                Stage == EHalfFlip::Land && Nose.X < -0.88 && Up.Z > 0.93 && Car->GetVelocity().X < -67
                && Car->GetActorLocation().Z < APaddleCar::RideHeight + 10);
            if (bCapture)
            {
                FScreenshotRequest::RequestScreenshot(TEXT("HalfFlipLanding.png"), true, false);
            }
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.10f));

    // Drive the whole transition. A fall without a jump preserves one late dodge.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Began = -1.0, RoofAt = -1.0, Detached = -1.0, FlipAt = -1.0, Peak = 0.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                Game->ResetPractice(*Car);
                Car->ResetTo(FTransform(FRotator(0, 90, 0), FVector(900, 450, APaddleCar::RideHeight)));
                SendKey(*Player, EKeys::W, IE_Pressed);
                Began = Now;
                return false;
            }
            const double Z = Car->GetActorLocation().Z;
            Peak = FMath::Max(Peak, Z);
            if (RoofAt < 0 && Z > APaddleArena::RoofHeight - 80 && Car->GetActorUpVector().Z < -0.94)
            {
                RoofAt = Now;
                SendKey(*Player, EKeys::W, IE_Released);
                if (bCapture)
                {
                    FScreenshotRequest::RequestScreenshot(TEXT("Ceiling.png"), true, false);
                }
            }
            if (RoofAt >= 0 && Detached < 0 && Z < APaddleArena::RoofHeight - 115)
            {
                Detached = Now;
            }
            if (Detached >= 0 && FlipAt < 0 && Now - Detached > 1.33)
            {
                FlipAt = Now;
                SendKey(*Player, EKeys::W, IE_Pressed);
                TapKey(*Player, EKeys::E);
            }
            if (FlipAt >= 0 && Now - FlipAt > 0.11)
            {
                SendKey(*Player, EKeys::W, IE_Released);
                const double Spin = Body->GetPhysicsAngularVelocityInRadians().Size();
                AddInfo(FString::Printf(TEXT("Ceiling peak %.1f, late flip after %.2f s at %.1f rad/s"), Peak, FlipAt - Detached, Spin));
                TestTrue(TEXT("Free fall retains a late flip"), Spin > 5.2 && Spin <= 5.51 && Z > 250);
                return true;
            }
            if (Now - Began > 8.0)
            {
                AddError(FString::Printf(TEXT("Ceiling transition failed at %s, peak %.1f, up %s"),
                    *Car->GetActorLocation().ToString(), Peak, *Car->GetActorUpVector().ToString()));
                SendKey(*Player, EKeys::W, IE_Released);
                return true;
            }
            return false;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}

namespace
{
    // Where the ball sits on a roof, as the player sees it: position and velocity in the car's frame.
    struct FRoofView
    {
        FVector Local = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Gap = 0.0;
        bool bContact = false;

        bool IsPastRim() const
        {
            return FMath::Abs(Local.X) > APaddleCar::HalfLength || FMath::Abs(Local.Y) > APaddleCar::HalfWidth;
        }
    };

    FRoofView ViewRoof(const APaddleCar& Car, const APaddleBall& Ball)
    {
        FRoofView View;
        const FTransform Pose = Car.GetActorTransform();
        const FVector Center = Ball.GetActorLocation();
        FVector Normal;
        View.Gap = Car.DistanceToBody(Pose, Center, Normal) - APaddleBall::Radius;
        View.bContact = View.Gap < 3.0 && Normal.Dot(Pose.GetUnitAxis(EAxis::Z)) > 0.5;
        View.Local = Pose.InverseTransformPositionNoScale(Center);
        const UPrimitiveComponent* Chassis = Cast<UPrimitiveComponent>(Car.GetRootComponent());
        const FVector Spin = Chassis ? Chassis->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
        const FVector Carried = Car.GetVelocity() + FVector::CrossProduct(Spin, Center - Pose.GetLocation());
        View.Velocity = Pose.InverseTransformVectorNoScale(Ball.GetVelocity() - Carried);
        return View;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBallPlayTest, "PaddleLeague.Practice.BallPlay",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBallPlayTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("Ball practice requires the car and ball"));
        return false;
    }

    auto Capture = [](const TCHAR* Name)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("PaddleBallScreens")))
        {
            FScreenshotRequest::RequestScreenshot(Name, true, false);
        }
    };
    Game->ResetPractice(*Car);
    const double Start = World->GetTimeSeconds();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 0.9));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Capture]{ Capture(TEXT("Kickoff.png")); return true; }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 1.1));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player]{ SendKey(*Player, EKeys::B, IE_Pressed); return true; }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 1.42));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        FMinimalViewInfo View;
        Car->CalcCamera(0.02f, View);
        TestTrue(TEXT("Holding B looks back"), View.Rotation.Vector().X < -0.85);
        Capture(TEXT("Rear.png"));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 1.53));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player]{ SendKey(*Player, EKeys::B, IE_Released); return true; }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, Start + 1.75));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        FMinimalViewInfo View;
        Car->CalcCamera(0.02f, View);
        TestTrue(TEXT("Releasing B restores forward view"), View.Rotation.Vector().X > 0.85);
        return true;
    }));

    const int32 StartingGoals = Game->GetGoalsScored();
    // Take the scoring shot last so the goal announcement doesn't cover the glancing shot.
    for (int32 Run : {0, 1, 3, 2})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1.0, HitAt = -1.0, Peak = 0.0, Exit = FVector::ZeroVector, bExit = false, bShot = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0.0)
                {
                    Began = Now;
                    Game->ResetPractice(*Car);
                    Car->ResetTo(FTransform(FVector(-240, 0, APaddleCar::RideHeight)));
                    Ball->ResetTo(FVector(0, Run == 3 ? 93 : 0, APaddleBall::Radius + 1));
                    TestTrue(TEXT("Reset restores neutral inlays"), BallLight(*Ball).Equals(FLinearColor(0.42f, 0.58f, 0.65f)));
                    const double Speed[] = {367, 1133, 2000, 1133};
                    Car->Launch(FVector(Speed[Run], 0, 0));
                    return false;
                }
                if (!Ball->IsSettling() && Ball->GetVelocity().X > 80.0 && HitAt < 0.0)
                {
                    HitAt = Now;
                }
                // The shown ball trails physics by a couple of steps, so take the exit speed once it has caught up.
                if (HitAt > 0.0 && !bExit && Now - HitAt >= 0.05)
                {
                    Exit = Ball->GetVelocity();
                    bExit = true;
                    if (Run == 2) TestTrue(TEXT("A hard hit flashes blue"), BallLight(*Ball).B > 1.0f);
                    if (Run == 0) TestTrue(TEXT("A soft push stays steady"), BallLight(*Ball).B == 1.0f);
                }
                Peak = FMath::Max(Peak, Ball->GetActorLocation().Z);
                if (HitAt > 0.0 && Now - HitAt > 0.27 && !bShot)
                {
                    bShot = true;
                    TestTrue(TEXT("Player touch settles to blue"), BallLight(*Ball).Equals(FLinearColor(0.008f, 0.35f, 1.0f)));
                    if (Run == 2) Capture(TEXT("Strike.png"));
                    if (Run == 3) Capture(TEXT("Corner.png"));
                }
                if (Now - Began < 2.85 && (HitAt < 0.0 || Now - HitAt < (Run == 2 ? 2.55 : 0.86))) return false;
                AddInfo(FString::Printf(TEXT("Ball run %d exit %s peak %.0f end %s"), Run,
                    *Exit.ToCompactString(), Peak, *Ball->GetActorLocation().ToCompactString()));
                TestTrue(TEXT("Car makes contact"), HitAt > 0.0);
                // Every touch gets the reference's extra push (0.65 of the speed at low speed), so even a soft one
                // leaves faster than the car and lifts the ball a little.
                if (Run == 0) TestTrue(TEXT("A soft push stays low"), Peak < APaddleBall::Radius + 40 && Exit.X < 1.6 * 367);
                // Strength and angle against the reference hit model are measured in PaddleLeague.Practice.BallHits.
                if (Run == 1) TestTrue(TEXT("A medium strike lifts"), Peak > 150 && Peak < 350);
                if (Run == 2) TestTrue(TEXT("A hard strike goes high and straight"), Peak > 207 && Exit.X > PaddlePhysics::MaxSpeed && FMath::Abs(Exit.Y) < 53);
                if (Run == 2) TestEqual(TEXT("The straight shot scores once"), Game->GetGoalsScored(), StartingGoals + 1);
                if (Run == 3) TestTrue(TEXT("A glancing strike deflects sideways and rises less than a square one"), Exit.Y > 467 && Exit.Z < Exit.Size2D() * 0.36);
                return true;
            }));
    }

    const bool bOriginalCamera = Car->IsBallCameraActive();
    // Wall aerial, scripted by physics step so every render rate plays the same run. The ball drops past the
    // wall while the car drives up it, and the car jumps once the ball is 4.5 m above it: a timing taken from
    // the moving ball, with nothing reset mid-jump.
    for (double Approach : {783., 817., 900.})
    {
        const auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 840;
        Script->Setup = [Approach](APaddleGameMode&, APaddleCar& Driver, APaddleCar*, APaddleBall& StepBall)
        {
            Driver.PlaceInStep(FTransform(FRotator(0, 90, 0), FVector(0, APaddleArena::HalfWidth - 1133, APaddleCar::RideHeight)));
            if (PaddlePhysics::FBody* Body = Driver.GetStepBody()) Body->SetV(FVector(0, Approach, 0));
            StepBall.ResetInStep(FVector(0, APaddleArena::HalfWidth - 170, 1600));
        };
        const auto JumpStep = MakeShared<int64>(-1);
        // Throttle up the wall; hold jump for 0.22 s; then nose down toward the pitch until level or 0.95 s.
        Script->Player = [JumpStep, Level = int64(-1)](int64 Step, const FPaddleTraceRow* Last) mutable
        {
            FPaddleControls Controls;
            int64& Jump = *JumpStep;
            if (Jump < 0 && Last && Last->Car.bOnGround && Last->Car.Rotation.GetUpVector().Y < -0.9
                && Last->BallPosition.Z - Last->Car.Position.Z < 450.0) Jump = Step;
            if (Jump < 0) { Controls.Throttle = 1; return Controls; }
            if (Step < Jump + 26) { Controls.bJumpHeld = true; return Controls; }
            if (Level < 0 && Last && (Last->Car.Rotation.GetUpVector().Z > 0.92 || Step > Jump + 114)) Level = Step;
            if (Level < 0) { Controls.Throttle = 1; Controls.Pitch = -1; }
            return Controls;
        };
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, bStarted = false, bBank = false, bFollow = false, Began = 0.0]() mutable
            {
                if (!bStarted)
                {
                    // End any celebration from the preceding straight shot before staging a new run.
                    Game->ResetPractice(*Car);
                    if (!bOriginalCamera) TapKey(*Player, EKeys::V);
                    Game->RunScript(Script);
                    bStarted = true;
                    Began = FPlatformTime::Seconds();
                    return false;
                }
                if (!Script->bDone)
                {
                    if (!bBank && *JumpStep >= 0) { bBank = true; Capture(TEXT("Bank.png")); }
                    if (!bFollow && *JumpStep >= 0 && Script->Step > *JumpStep + 26) { bFollow = true; Capture(TEXT("Follow.png")); }
                    if (FPlatformTime::Seconds() - Began < 120.0) return false;
                    AddError(TEXT("The wall aerial script never finished"));
                    return true;
                }
                if (!bOriginalCamera) TapKey(*Player, EKeys::V);
                const auto& Rows = Script->Trace;
                const int32 Jump = int32(*JumpStep);
                int32 Touch = -1, Land = -1;
                for (int32 I = FMath::Max(Jump + 1, 1); Jump >= 0 && I < Rows.Num(); ++I)
                {
                    const bool bHit = (Rows[I].BallVelocity - Rows[I - 1].BallVelocity).Size() > 150.0
                        && FVector::Dist(Rows[I].BallPosition, Rows[I].Car.Position) < 260.0;
                    if (Touch < 0 && bHit) Touch = I;
                    if (Land < 0 && I > Jump + 30 && Rows[I].Car.bOnGround && Rows[I].Car.Rotation.GetUpVector().Z > 0.95
                        && Rows[I].Car.Position.Z < APaddleCar::RestMassHeight + 15) Land = I;
                }
                const FPaddleTraceRow& At = Rows[FMath::Max(Jump, 0)];
                const FVector Exit = Touch >= 0 && Touch + 3 < Rows.Num() ? Rows[Touch + 3].BallVelocity : FVector::ZeroVector;
                AddInfo(FString::Printf(TEXT("Wall aerial at %.0f: jump at step %d from %.0f cm, touch %.3f s later, exit %s, landed at step %d"),
                    Approach, Jump, At.Car.Position.Z, Touch < 0 ? -1.0 : (Touch - Jump) * PaddlePhysics::StepSeconds, *Exit.ToCompactString(), Land));
                TestTrue(TEXT("Car jumps from the wall, high up"), Jump >= 0 && At.Car.bOnGround
                    && At.Car.Rotation.GetUpVector().Y < -0.9 && At.Car.Position.Z > 357);
                TestTrue(TEXT("Aerial touch in the air within 0.42 s"), Touch > Jump && !Rows[FMath::Max(Touch, 0)].Car.bOnGround
                    && (Touch - Jump) * PaddlePhysics::StepSeconds < 0.42);
                TestTrue(TEXT("The touch knocks the ball off the wall"), Exit.Y < -1000);
                TestTrue(TEXT("Landed wheels down after the follow-up"), Land > 0);
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("PaddleBallScreens")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player, Capture]
        {
            TapKey(*Player, EKeys::Escape);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(APaddlePlayerController::CameraTab);
            Capture(TEXT("Settings.png"));
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player]
        {
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(0);
            TapKey(*Player, EKeys::Escape);
            TapKey(*Player, EKeys::Escape);
            return true;
        }));
    }
    return true;
}

namespace
{
    // Open pitch along the long axis, clear of the goals, the kickoff spot and the boost pads' ramps.
    const FVector RoofRunStart(-4130, -1200, APaddleCar::RideHeight);
    // Puts the ball on the roof at an offset from the middle, with car and ball at the same speed, dropped from a
    // millimetre.
    // A parked carry sits over the centre of mass (APaddleCar::MassOffset): the reference's touch push points away
    // from it, so a ball resting anywhere else on a parked roof slowly drifts off.
    void PlaceOnRoof(APaddleGameMode& Game, APaddleCar& Car, APaddleBall& Ball, const FVector2D& Offset, double Speed)
    {
        Game.ResetPractice(Car);
        Car.ResetTo(FTransform(RoofRunStart));
        Ball.ResetTo(RoofRunStart + FVector(Offset.X, Offset.Y, APaddleCar::RoofHeight + APaddleBall::Radius + 0.1));
        Car.Launch(FVector(Speed, 0, 0));
        Ball.Launch(FVector(Speed, 0, 0));
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleDurationTest, "PaddleLeague.MatchDuration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleDurationTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game) return false;
    Game->StartDuel();
    if (!TestNotNull(TEXT("Opponent spawned"), Game->GetBot())) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Began = World->GetTimeSeconds(), Live = 0., Last = World->GetTimeSeconds(),
            LastHit = -1., Gap = 0., Longest = 0., Hits = 0, Next = 10., Pressed = false,
            OldPhase = EDuelPhase::Training]() mutable
        {
            const double Now = World->GetTimeSeconds();
            const double Dt = Now - Last;
            Last = Now;
            const EDuelPhase Phase = Game->GetPhase();
            const bool bRegulation = !Game->IsOvertime();
            if (OldPhase == EDuelPhase::Playing && bRegulation) Live += Dt;
            const int32 Goals = Game->GetBotGoals() + Game->GetPlayerGoals();
            if (Phase == EDuelPhase::Kickoff && OldPhase != Phase && Goals % 2 == 1)
            {
                SendKey(*Player, EKeys::W, IE_Pressed);
                SendKey(*Player, EKeys::LeftShift, IE_Pressed);
                Pressed = true;
            }
            if (Pressed && Phase != EDuelPhase::Kickoff)
            {
                SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, EKeys::LeftShift, IE_Released);
                Pressed = false;
            }
            if (Phase == EDuelPhase::Playing)
            {
                Gap += Dt;
                if (Game->GetBall()->GetLastCarHitTime() > LastHit)
                {
                    LastHit = Game->GetBall()->GetLastCarHitTime();
                    ++Hits;
                    Gap = 0;
                }
                Longest = FMath::Max(Longest, Gap);
            }
            else Gap = 0;
            if (Live > Next)
            {
                AddInfo(FString::Printf(TEXT("Duel %.1fs clock %.1f %d-%d gap %.1f bot %s yaw %.0f up %.2f grounded %d ball %s"),
                    Live, Game->GetClock(), Game->GetPlayerGoals(), Game->GetBotGoals(), Gap,
                    *Game->GetBot()->GetActorLocation().ToCompactString(), Game->GetBot()->GetActorRotation().Yaw,
                    Game->GetBot()->GetActorUpVector().Z, int32(Game->GetBot()->IsDriving()),
                    *Game->GetBall()->GetActorLocation().ToCompactString()));
                Next += 10;
            }
            OldPhase = Phase;
            if (Phase != EDuelPhase::Finished && Now - Began < 850) return false;
            AddInfo(FString::Printf(TEXT("Duel finished %.2fs elapsed %.2fs live %d-%d touches %d longest gap %.1f"),
                Now - Began, Live, Game->GetPlayerGoals(), Game->GetBotGoals(), Hits, Longest));
            TestTrue(TEXT("Natural final whistle"), Phase == EDuelPhase::Finished);
            TestTrue(TEXT("Five minutes of play plus final flight"), Live >= 299.8 && Live < 310.0);
            TestTrue(TEXT("Bot can score"), Game->GetBotGoals() > 0);
            TestTrue(TEXT("Sustained ball play"), Hits > 15 && Longest < 40);
            Game->ReturnToTraining();
            return true;
        }));
    return true;
}

// PaddleMusicTest.cpp
void AddPaddleLastMinuteChecks(FAutomationTestBase& Test, UWorld* World, TFunction<void(double)> SetClock);

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleDuelTest, "PaddleLeague.Duel.MatchFlow",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleDuelTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall()) return false;
    APaddleBall* Ball = Game->GetBall();
    const auto Capture = [](const TCHAR* Name)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("PaddleDuelScreens")))
            FScreenshotRequest::RequestScreenshot(Name, true, false);
    };
    const auto Bursts = [World](APaddleCar* Victim)
    {
        int32 Count = 0;
        for (TActorIterator<APaddleDemolition> It(World); It; ++It)
            if (It->GetOwner() == Victim) ++Count;
        return Count;
    };
    const auto Launch = [](auto* Actor, FVector Velocity)
    {
        Actor->Launch(Velocity);
    };
    Game->StartDuel();
    APaddleCar* Bot = Game->GetBot();
    if (!TestNotNull(TEXT("Bot is present"), Bot)) return false;
    const auto* Career = CastChecked<APaddlePlayerController>(Player)->GetCareer();
    const int32 PreviousBots = Career->Current().Tables[3].Games();
    // The first physics step of the match puts the car on one of the reference's five kickoff spots, picked by
    // the match seed.
    const auto OnKickoffSpot = [](const APaddleCar& Kicker, double Tolerance)
    {
        for (int32 Index = 0; Index < APaddleGameMode::KickoffCount; ++Index)
        {
            if (Kicker.GetActorLocation().Equals(APaddleGameMode::KickoffPlacement(Index, false).GetLocation(), Tolerance)) return true;
        }
        return false;
    };
    SendKey(*Player, EKeys::W, IE_Pressed);
    SendKey(*Player, EKeys::LeftShift, IE_Pressed);

    enum class EStep { Countdown, Go, Play, Pause, Resume, Defence, Save, Pad, Bump, Impact, Return,
        Counter, PlayerOut, Lead, Restart, Celebrate,
        NewKickoff, LateShot, Final, Rematch, Extra, CheckCareer, Expire, GoldenGoal, BotAttack, Result, Training, Leave };
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Step = EStep::Countdown, Since = World->GetTimeSeconds(), SavedClock = 0., PausedFrames = 0,
            Preview = FVector::ZeroVector, SawReplay = false, SawCrossing = false, MusicOff = 0,
            WinCaptured = false, LossCaptured = false, CareerFrames = 0, ResultFrames = 0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            const double Age = Now - Since;
            const EDuelPhase Phase = Game->GetPhase();
            // The quiet layer belongs to the running clock of the last minute and overtime, and to nothing else.
            const auto* Music = World->GetGameInstance()->GetSubsystem<UPaddleMusic>();
            const bool bLayer = Phase == EDuelPhase::Playing && !World->IsPaused() && (Game->IsOvertime() || Game->GetClock() <= 60.);
            MusicOff = (Music->Playing() == EPaddleMusic::LastMinute) == bLayer ? 0 : MusicOff + 1;
            if (MusicOff == 4)
                AddError(FString::Printf(TEXT("Wrong music in step %d, phase %d, clock %.2f"), int32(Step), int32(Phase), Game->GetClock()));
            // The ball the game thread sees trails physics by a couple of steps. Read its velocity after that.
            const bool bHitSettled = Ball->GetLastCarHitTime() >= Since && Now - Ball->GetLastCarHitTime() > 0.05;
            if (Age > 14.0)
            {
                AddError(FString::Printf(TEXT("Duel step %d stalled in phase %d"), int32(Step), int32(Phase)));
                SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, EKeys::LeftShift, IE_Released);
                Game->ReturnToTraining();
                return true;
            }
            switch (Step)
            {
            case EStep::Countdown:
                if (Age < 1.4) return false;
                TestTrue(TEXT("Countdown holds both cars and boost"), Phase == EDuelPhase::Countdown
                    && OnKickoffSpot(*Car, 3) && Car->GetBoostCharge() == APaddleCar::StartingBoost
                    && Bot->GetVelocity().Size() < 5);
                Capture(TEXT("Kickoff.png"));
                break;
            case EStep::Go:
                if (Phase != EDuelPhase::Kickoff) return false;
                TestTrue(TEXT("Clock waits for first contact"), Game->GetClock() == 300 && !Ball->HasKickoffTouch());
                TapKey(*Player, EKeys::One);
                TapKey(*Player, EKeys::Five);
                TestTrue(TEXT("Free Play controls cannot move the kickoff ball"),
                    Ball->GetActorLocation().Equals(APaddleGameMode::BallStart, 5.) && !Ball->IsSettling());
                TapKey(*Player, EKeys::R);
                TestTrue(TEXT("Training reset cannot interrupt a match"), Game->GetPhase() == EDuelPhase::Kickoff
                    && OnKickoffSpot(*Car, 8));
                break;
            case EStep::Play:
                if (Phase != EDuelPhase::Playing || Game->GetClock() > 299.8) return false;
                SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, EKeys::LeftShift, IE_Released);
                TestTrue(TEXT("Both cars contest the ball and spend boost"), Bot->GetBoostCharge() < APaddleCar::StartingBoost
                    && Car->GetBoostCharge() < APaddleCar::StartingBoost && Ball->HasKickoffTouch() && Age > 0.9);
                Capture(TEXT("Challenge.png"));
                break;
            case EStep::Pause:
                if (Age < 0.15) return false;
                TapKey(*Player, EKeys::Escape);
                Capture(TEXT("Pause.png"));
                break;
            case EStep::Resume:
                // A step the last frame before the pause already queued may still land; count from the paused clock.
                if (++PausedFrames == 2) SavedClock = Game->GetClock();
                if (PausedFrames < 15) return false;
                TestTrue(TEXT("Settings pause the match clock"), World->IsPaused() && Game->GetClock() == SavedClock);
                TapKey(*Player, EKeys::Escape);
                break;
            case EStep::Defence:
                if (Age < 0.45) return false;
                Car->ResetTo(FTransform(FVector(-600, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 150, 0), FVector(2300, -327, APaddleCar::RideHeight)));
                Ball->ResetTo(FVector(300, 0, APaddleBall::Radius + 1));
                Launch(Ball, FVector(1113, 0, 0));
                break;
            case EStep::Save:
                if (!bHitSettled && Age < 2.4) return false;
                AddInfo(FString::Printf(TEXT("Match: defence after %.2f s at %s exit %s"), Age,
                    *Ball->GetActorLocation().ToCompactString(), *Ball->GetVelocity().ToCompactString()));
                TestTrue(TEXT("Defender intercepts shot before the goal"), Ball->GetLastCarHitTime() >= Since
                    && Ball->GetVelocity().X < 0 && Game->GetPlayerGoals() == 0);
                TestTrue(TEXT("The defending bot turns the inlays orange"), BallLight(*Ball).R >= 1.0f && BallLight(*Ball).B < 0.1f);
                Capture(TEXT("Save.png"));
                break;
            case EStep::Pad:
                if (Age < 0.24) return false;
                Bot->ResetTo(OnPad(false, true));
                break;
            case EStep::Bump:
                if (Age < 0.15) return false;
                TestTrue(TEXT("Bot can collect a pad"), Bot->GetBoostCharge() > APaddleCar::StartingBoost + 6);
                Ball->ResetTo(FVector(0, -1500, APaddleBall::Radius + 1));
                Car->ResetTo(FTransform(FVector(-2 * APaddleCar::HalfLength - 145, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(0, 0, APaddleCar::RideHeight)));
                Launch(Car, FVector(933, 0, 0));
                break;
            case EStep::Impact:
                if (Age < 0.26) return false;
                TestTrue(TEXT("Normal bump displaces the bot without removing it"),
                    !Bot->IsOut() && Bot->GetActorLocation().X > 8);
                TestEqual(TEXT("Normal bump has no explosion"), Bursts(Bot), 0);
                Car->ResetTo(FTransform(FVector(-307, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(0, 0, APaddleCar::RideHeight)));
                Launch(Car, FVector(PaddlePhysics::MaxSpeed, 0, 0));
                break;
            case EStep::Return:
                if (Age < 0.22) return false;
                TestTrue(TEXT("A direct top speed collision takes the bot out"), Bot->IsOut() && Bot->IsHidden());
                TestEqual(TEXT("Bot explodes once"), Bursts(Bot), 1);
                Capture(TEXT("Impact.png"));
                break;
            case EStep::Counter:
                // A demolished car comes back after 3 s at one of the four respawn spots by its own goal.
                if (Age < 2.95) return false;
                TestEqual(TEXT("Explosion clears before respawn"), Bursts(Bot), 0);
                TestTrue(TEXT("Bot respawns in its own half"), !Bot->IsOut() && Bot->GetActorLocation().X > 4000);
                Car->ResetTo(FTransform(FVector(0, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(307, 0, APaddleCar::RideHeight)));
                Launch(Bot, FVector(-PaddlePhysics::MaxSpeed, 0, 0));
                break;
            case EStep::PlayerOut:
                if (Age < 0.22) return false;
                TestTrue(TEXT("The bot can knock the player out too"), Car->IsOut() && !Bot->IsOut());
                TestEqual(TEXT("Local player explodes once"), Bursts(Car), 1);
                Capture(TEXT("Respawn.png"));
                break;
            case EStep::Lead:
                if (Age >= 2.50 && Age < 2.60 && Car->IsOut()) Preview = Car->GetViewPose().GetLocation();
                if (Age < 2.95) return false;
                TestTrue(TEXT("The demo preview predicts the actual random spawn"), Preview.X < -4000.
                    && FVector::Dist2D(Preview, Car->GetActorLocation()) < 50.);
                TestTrue(TEXT("Player returns wheels down in the mint half"), !Car->IsOut() && Car->GetActorLocation().X < -4000);
                Car->ResetTo(FTransform(FVector(720, 0, APaddleCar::RideHeight)));
                Ball->ResetTo(FVector(1000, 0, APaddleBall::Radius + 1));
                Launch(Car, FVector(2000, 0, 0));
                break;
            case EStep::Restart:
                if (Phase != EDuelPhase::Goal) return false;
                SavedClock = Game->GetClock();
                TestTrue(TEXT("Copper goal gives one point to player"), Game->GetPlayerGoals() == 1 && Game->GetBotGoals() == 0);
                Capture(TEXT("Goal.png"));
                SendKey(*Player, EKeys::LeftShift, IE_Pressed);
                break;
            case EStep::Celebrate:
                if (Age < .2) return false;
                SendKey(*Player, EKeys::LeftShift, IE_Released);
                TestTrue(TEXT("Driver can boost during celebration with score and clock locked"),
                    Phase == EDuelPhase::Goal && Car->IsBoosting() && Game->GetClock() == SavedClock && Game->GetPlayerGoals() == 1);
                Step = EStep::NewKickoff;
                return false; // Measure the full break from the scoring frame.
            case EStep::NewKickoff:
                if (Phase == EDuelPhase::Replay)
                {
                    if (Game->CanDrive()) AddError(TEXT("Driving allowed during replay"));
                    if (Game->GetClock() != SavedClock) AddError(TEXT("Clock advanced during replay"));
                    const auto& Clip = CastChecked<APaddlePlayerController>(Player)->Replay;
                    if (!SawReplay && Game->GetPhaseTime() <= 1.15 && Clip.Active())
                    {
                        SawReplay = true;
                        FMinimalViewInfo View;
                        Car->CalcCamera(.01f, View);
                        TestTrue(TEXT("Camera follows recorded ball"), View.Rotation.Vector().Equals(
                            (Clip.Target()-View.Location).GetSafeNormal(), .001));
                        TestTrue(TEXT("Ball skin follows recorded pose"), Clip.Target().Equals(
                            Ball->GetSkinRoot()->GetComponentLocation(), .1));
                        Capture(TEXT("InstantReplay.png"));
                    }
                    if (!SawCrossing && Game->GetPhaseTime() < .18 && Clip.Active())
                    {
                        SawCrossing = true;
                        TestTrue(TEXT("Replay ends on the original goal"), Clip.Target().Equals(Game->GetGoalCrossing(), .1));
                        Capture(TEXT("ReplayCrossing.png"));
                    }
                }
                if (Phase != EDuelPhase::Kickoff) return false;
                TestTrue(TEXT("Playback restored live visuals"), SawReplay && SawCrossing &&
                    !CastChecked<APaddlePlayerController>(Player)->Replay.Active() &&
                    Ball->GetSkinRoot()->GetRelativeLocation().IsNearlyZero() &&
                    Car->GetPresentationRoot()->GetRelativeLocation().IsNearlyZero());
                TestTrue(TEXT("Goal break and countdown freeze the clock and restore both cars"),
                    Age >= 4.65 && Game->GetClock() == SavedClock && Game->GetPlayerGoals() == 1
                    && Bot->GetBoostCharge() >= APaddleCar::StartingBoost - 2 && Car->GetBoostCharge() == APaddleCar::StartingBoost
                    && !Ball->HasKickoffTouch());
                break;
            case EStep::LateShot:
                if (Phase != EDuelPhase::Playing) return false;
                Game->Clock = 0.12;
                Ball->ResetTo(FVector(APaddleArena::HalfLength - 320, 0, 163));
                Launch(Ball, FVector(1167, 0, 40));
                break;
            case EStep::Final:
                if (Age < 0.18) return false;
                TestTrue(TEXT("Zero on clock keeps the last airborne shot alive"),
                    Game->GetClock() == 0 && Phase == EDuelPhase::Playing);
                Capture(TEXT("LastBall.png"));
                break;
            case EStep::Rematch:
                if (Phase != EDuelPhase::Finished) return false;
                TestTrue(TEXT("Late goal counts exactly once"), Game->GetPlayerGoals() == 2 && Game->GetBotGoals() == 0);
                Capture(TEXT("Win.png"));
                break;
            case EStep::Extra:
                if (Age < 0.35) return false;
                // Win.png and GoldenGoal.png catch the opening of the victory shot. Also
                // capture the choices and statistics once the camera has settled.
                if (!WinCaptured && FParse::Param(FCommandLine::Get(), TEXT("PaddleDuelScreens")))
                {
                    if (CastChecked<APaddlePlayerController>(Player)->Cinema.Active()) return false;
                    if (++ResultFrames == 1) Capture(TEXT("ResultsEnter.png"));
                    if (ResultFrames < 52) return false;
                    ResultFrames = 0;
                    Capture(TEXT("ResultsWin.png"));
                    WinCaptured = true;
                    return false;
                }
                TestEqual(TEXT("One completed win before rematch"), Career->Current().Tables[3].Games(), PreviousBots + 1);
                if (CastChecked<APaddlePlayerController>(Player)->Cinema.Active()) TapKey(*Player, EKeys::Enter);
                TestNotNull(TEXT("Recap belongs to the win"), Career->RecapFor(Game->GetMatchStats().MatchId));
                TestEqual(TEXT("One confirm still rematches"), CastChecked<APaddlePlayerController>(Player)->GetResultChoice(), 0);
                TapKey(*Player, EKeys::C);
                break;
            case EStep::CheckCareer:
            {
                auto* Controller = CastChecked<APaddlePlayerController>(Player);
                if (++CareerFrames == 3) Capture(TEXT("ResultsCareer.png"));
                if (CareerFrames < 6) return false;
                TestTrue(TEXT("Career opens without ending the duel"), Controller->IsViewingCareer() &&
                    !Controller->IsHome() && Phase == EDuelPhase::Finished);
                TestTrue(TEXT("Career uses the menu theme from either entrance"), Music->Playing() == EPaddleMusic::Menu);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
                TestTrue(TEXT("Back restores the selected action"), Controller->ShowingResults() && Controller->GetResultChoice() == 2);
                TestTrue(TEXT("Back fades out the theme at full time"), FPaddleMusicScene::Read(*Controller).Wanted() == EPaddleMusic::None);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Top);
                TestTrue(TEXT("Pad shortcut opens Career"), Controller->IsViewingCareer());
                TapKey(*Player, EKeys::Gamepad_DPad_Up);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
                TestTrue(TEXT("Profile controls are replaced with a return to results"), Controller->ShowingResults());
                TapKey(*Player, EKeys::Gamepad_DPad_Up);
                TapKey(*Player, EKeys::Up);
                TestEqual(TEXT("Viewing Career cannot count the match twice"), Career->Current().Tables[3].Games(), PreviousBots + 1);
                TapKey(*Player, EKeys::Enter);
                TestTrue(TEXT("Rematch clears both scores and resets time"), Game->GetPhase() == EDuelPhase::Countdown
                    && Game->GetClock() == 300 && Game->GetBotGoals() == 0 && Game->GetPlayerGoals() == 0);
                break;
            }
            case EStep::Expire:
                if (Phase != EDuelPhase::Playing) return false;
                TestFalse(TEXT("Rematch releases the results pointer"), Player->bShowMouseCursor);
                TestNull(TEXT("The old recap stays out of the rematch"), Career->RecapFor(Game->GetMatchStats().MatchId));
                Game->Clock = 0.09;
                Ball->ResetTo(FVector(0, 1067, 160));
                break;
            case EStep::GoldenGoal:
                if (!Game->IsOvertime() || Phase != EDuelPhase::Playing || Game->GetClock() < 0.2) return false;
                // The countdown, then the drive to the ball: about 3 s from the back kickoff spot.
                AddInfo(FString::Printf(TEXT("Overtime kickoff touched after %.2f s"), Age));
                TestTrue(TEXT("Tie goes through another countdown and first touch"), Age > 4.0 && Age < 7.5);
                Car->ResetTo(FTransform(FRotator(0, 180, 0), FVector(-267, 600, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(-1267, 0, APaddleCar::RideHeight)));
                Ball->ResetTo(FVector(-1867, 0, APaddleBall::Radius + 1));
                break;
            case EStep::BotAttack:
                if (!bHitSettled) return false;
                TestTrue(TEXT("Bot shoots toward mint goal"), Ball->GetVelocity().X < -667);
                Capture(TEXT("Overtime.png"));
                break;
            case EStep::Result:
                if (Phase != EDuelPhase::Finished) return false;
                TestTrue(TEXT("Mint goal ends overtime with a bot win"), Game->GetBotGoals() == 1 && Game->GetPlayerGoals() == 0);
                Capture(TEXT("GoldenGoal.png"));
                break;
            case EStep::Training:
                if (Age < 0.25) return false;
                if (!LossCaptured && FParse::Param(FCommandLine::Get(), TEXT("PaddleDuelScreens")))
                {
                    if (CastChecked<APaddlePlayerController>(Player)->Cinema.Active()) return false;
                    if (++ResultFrames < 52) return false;
                    ResultFrames = 0;
                    Capture(TEXT("ResultsLoss.png"));
                    LossCaptured = true;
                    return false;
                }
                if (LossCaptured)
                {
                    auto* Controller = CastChecked<APaddlePlayerController>(Player);
                    TestTrue(TEXT("Results show the pointer"), Player->bShowMouseCursor);
                    ClickOverlay(World,244,479);
                    TestTrue(TEXT("Click opens Career"), Controller->IsViewingCareer());
                    if (Controller->IsViewingCareer()) TapKey(*Player,EKeys::Escape);
                    TestTrue(TEXT("Back to the loss"), Controller->ShowingResults());
                }
                TestNotNull(TEXT("Recap belongs to the loss"), Career->RecapFor(Game->GetMatchStats().MatchId));
                TestTrue(TEXT("A scoreless loss offers Striker"), CastChecked<APaddlePlayerController>(Player)->ResultDrill() == EPaddleDrill::Shot);
                TestTrue(TEXT("Rematch recorded separately including overtime"), Career->Current().Tables[3].Games() == PreviousBots + 2
                    && Career->Current().Tables[3].Recent.Num() >= 2 && Career->Current().Tables[3].Recent[0].bOvertime
                    && !Career->Current().Tables[3].Recent[0].Won() && Career->Current().Tables[3].Recent[1].Won());
                TapKey(*Player, EKeys::Escape);
                break;
            case EStep::Leave:
                if (LossCaptured && ++ResultFrames < 64)
                {
                    if (ResultFrames == 60) Capture(TEXT("ResultsSettings.png"));
                    return false;
                }
                TapKey(*Player, EKeys::Gamepad_Special_Left);
                TestTrue(TEXT("Menu restores separate training"), !Game->IsDuel() && !Game->GetBot() && !World->IsPaused());
                return true;
            }
            Step = static_cast<EStep>(static_cast<int32>(Step) + 1);
            Since = Now;
            return false;
        }));
    AddPaddleLastMinuteChecks(*this, World, [Game](double Seconds) { Game->Clock = Seconds; });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleResultViewsTest, "PaddleLeague.Duel.ResultViews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// MatchFlow plays a real win and loss. Here the exact scores and speeds are
// fixtures so we can reproduce a double record and a record in defeat.
bool FPaddleResultViewsTest::RunTest(const FString& Parameters)
{
    using C = APaddlePlayerController;
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || Game->IsLan() || !P->GetPawn() || !Game->GetBall()) return false;
    const bool Screens = FParse::Param(FCommandLine::Get(),TEXT("PaddleDuelScreens"));
    const bool OriginalPlayStation = P->UsesPlayStation();
    P->ShowHome();
    const TStrongObjectPtr<UPaddleCareerSave> Original(P->GetCareer());
    P->Career = UPaddleCareerSave::Load(TEXT(""));
    auto* Save = P->GetCareer();
    Save->SetName(TEXT("Morgan"),false);
    FPaddleScore First;
    First.Phase = EDuelPhase::Finished;
    First.Stats.MatchId = FGuid::NewGuid();
    First.Blue = 1;
    First.Stats.Players[0].Goals = First.Stats.Players[0].Shots = 1;
    First.Stats.Players[0].FastestKmh = 86;
    TestTrue(TEXT("Seed an earlier win"), Save->Record(First,0,nullptr,EPaddleMap::Standard));
    P->ChooseHome(C::DuelRow);
    P->FinishEntry();
    const auto SetScore = [Game](bool Win)
    {
        Game->BlueGoals = Win ? 3 : 2;
        Game->OrangeGoals = Win ? 2 : 3;
        auto& Us = Game->MatchTracker.Stats.Players[0];
        auto& Rival = Game->MatchTracker.Stats.Players[1];
        Us.Goals = Game->BlueGoals;
        Us.Saves = 1;
        Us.Shots = 5;
        Us.FastestKmh = Win ? 106 : 114;
        Rival.Goals = Game->OrangeGoals;
        Rival.Shots = 4;
        Rival.Saves = 2;
        Game->Clock = 0;
        Game->EndRegulation();
    };
    SetScore(true);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Loss=false,Frame=0,Total=0]() mutable
    {
        if (++Total > 1200) { AddError(TEXT("Waiting for full time")); return true; }
        if (P->Cinema.Active()) { TapKey(*P,EKeys::Enter); return false; }
        if (!P->ShowingResults()) return false;
        const int32 Wait = Screens ? 45 : 4;
        if (++Frame == Wait && Screens)
            FScreenshotRequest::RequestScreenshot(Loss ? TEXT("ResultsRecordLoss.png") : TEXT("ResultsRecords.png"), true, false);
        if (Frame < Wait+4) return false;
        if (Screens && Loss && Frame < Wait+14)
        {
            // Exercise the long button labels at the same scale as the mouse
            // capture. No physical gamepad is needed for either prompt set.
            if (Frame == Wait+4)
            {
                TestEqual(TEXT("Keyboard starts on Rematch"), P->GetResultChoice(), 0);
                P->SetPlayStation(false);
                TapKey(*P, EKeys::Gamepad_DPad_Right);
            }
            if (Frame == Wait+7) FScreenshotRequest::RequestScreenshot(TEXT("ResultsXbox.png"),true,false);
            if (Frame == Wait+9)
            {
                P->SetPlayStation(true);
                TapKey(*P, EKeys::Gamepad_DPad_Left);
            }
            if (Frame == Wait+12) FScreenshotRequest::RequestScreenshot(TEXT("ResultsPlayStation.png"),true,false);
            return false;
        }
        if (Screens && Loss) P->SetPlayStation(OriginalPlayStation);
        const auto* Recap = Save->RecapFor(Game->GetMatchStats().MatchId);
        if (!TestNotNull(TEXT("Result belongs to the active player"), Recap)) return true;
        TestTrue(TEXT("Rematch starts selected"), P->GetResultChoice() == 0);
        if (!Loss)
        {
            TestTrue(TEXT("Fastest goal and streak at once"), Recap->bFaster && Recap->bLongerStreak &&
                Recap->Detail.Contains(TEXT("86")) && Save->Current().Tables[0].Streak == 2);
            TestTrue(TEXT("No drill prompt on a win"), P->ResultDrill() == EPaddleDrill::None);
            TapKey(*P,EKeys::Gamepad_FaceButton_Bottom);
            if (!TestTrue(TEXT("One button rematches"), Game->GetPhase() == EDuelPhase::Countdown)) return true;
            SetScore(false);
            Frame = 0;
            Loss = true;
            return false;
        }
        TestTrue(TEXT("A loss keeps the new speed, ending the streak"), Recap->bFaster && !Recap->bLongerStreak &&
            Recap->Detail.Contains(TEXT("106")) && Save->Current().Tables[0].Streak == 0);
        TestTrue(TEXT("A loss after scoring offers Goalkeeper"), P->ResultDrill() == EPaddleDrill::Save);
        TapKey(*P,EKeys::Gamepad_DPad_Right);
        TestEqual(TEXT("Right reaches the drill"), P->GetResultChoice(), C::PracticeResult);
        TapKey(*P,EKeys::Gamepad_DPad_Left);
        TestEqual(TEXT("Left returns to Rematch"), P->GetResultChoice(), 0);
        if (Screens) ClickOverlay(World,1056,564);
        else TapKey(*P,EKeys::Gamepad_RightShoulder);
        if (!TestTrue(TEXT("Start practice from a result"), P->BlendRemaining > 0)) return true;
        P->FinishEntry();
        TestTrue(TEXT("Goalkeeper on Standard"), Game->Challenges.Active == EPaddleDrill::Save &&
            P->GetSelectedMap() == EPaddleMap::Standard && !World->IsPaused() && !P->bShowMouseCursor);
        TestEqual(TEXT("Exactly three results"), Save->Current().Tables[0].Games(), 3);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (Screens) P->SetPlayStation(OriginalPlayStation);
        P->ShowHome();
        if (P->IsChallengeMenu()) P->ChooseHome(C::ChallengeBackRow);
        P->Career = Original.Get();
        P->ChooseHome(C::FreePlayRow);
        P->FinishEntry();
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRepeatableMatchTest, "PaddleLeague.Duel.RepeatableMatch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Two bots play the same short match twice: first with even frames, then after a different warm-up with
// uneven frames, as on a busy PC. Goals, kickoffs, demolitions and respawns, and every body at every step,
// must come out the same.
bool FPaddleRepeatableMatchTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || Game->IsDuel()) return false;

    // Keep at least five minutes of physics. The match clock stops during
    // each goal break, countdown and drive to the first touch.
    constexpr double MatchClock = 180.0;
    constexpr int64 MinimumSteps = 300 * PaddlePhysics::StepsPerSecond;
    // Frame lengths that never line up with the 1/120 s steps: from several steps per frame to none.
    static constexpr double Uneven[] = {1 / 37.0, 1 / 240.0, 1 / 90.0, 1 / 16.0, 1 / 200.0, 1 / 144.0, 1 / 60.0, 1 / 333.0, 1 / 75.0};
    const double EvenDelta = FApp::GetFixedDeltaTime();
    const bool bFixedStep = FApp::UseFixedTimeStep();

    struct FRun
    {
        TArray<uint32> Seconds;
        TArray<FString> Events;
        TArray<double> States;
        int32 Frames = 0;
    };
    const auto EndsRegulation = [](const FString& Event)
    {
        return Event.Contains(TEXT(" final ")) || Event.Contains(TEXT(" overtime"));
    };
    const auto Keep = [](const FPaddleMatchTrace& Trace, int64 CompareSteps)
    {
        FRun Run;
        Run.States = Trace.States;
        Run.Seconds.Append(Trace.HashEachSecond.GetData(), FMath::Min<int32>(Trace.HashEachSecond.Num(), CompareSteps / PaddlePhysics::StepsPerSecond));
        for (const FString& Event : Trace.Events)
        {
            if (FCString::Atoi64(*Event) < CompareSteps) Run.Events.Add(Event);
        }
        return Run;
    };
    const auto Begin = [Game, Car]()
    {
        Game->Trace.bKeepStates = true;
        Car->SetBotDriver(true);
        Game->StartDuel();
        Game->Clock = MatchClock;
    };
    const auto Finish = [Game, Car, EvenDelta]()
    {
        FApp::SetFixedDeltaTime(EvenDelta);
        Game->Trace.bKeepStates = false;
        Game->ReturnToTraining();
        Car->SetPlayerDriver();
    };

    Begin();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Run = 0, Runs = TArray<FRun>(), Frames = 0, WarmUntil = -1.0, Started = World->GetTimeSeconds(),
            CompareSteps = MinimumSteps]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Now - Started > 600.0)
            {
                AddError(FString::Printf(TEXT("Run %d stalled at match step %lld in phase %d"), Run,
                    Game->GetMatchTrace().Steps, int32(Game->GetPhase())));
                Finish();
                return true;
            }
            if (WarmUntil >= 0.0)
            {
                // A different warm-up between the matches: training play, so the bodies and the clocks start elsewhere.
                if (Now < WarmUntil) return false;
                WarmUntil = -1.0;
                Started = Now; // The stall timeout applies to each replay independently.
                Begin();
                return false;
            }
            ++Frames;
            if (Run == 1)
            {
                if (bFixedStep) FApp::SetFixedDeltaTime(Uneven[Frames % UE_ARRAY_COUNT(Uneven)]);
                else if (Frames % 7 == 0) FPlatformProcess::Sleep(0.03f);
            }
            const auto& Trace = Game->GetMatchTrace();
            if (Trace.Steps < CompareSteps) return false;
            // Eight quick goals can use up the original window. Extend the
            // first run by whole seconds, then replay exactly that many steps.
            if (Run == 0 && !Trace.Events.ContainsByPredicate([&](const FString& Event)
                { return EndsRegulation(Event) && FCString::Atoi64(*Event) < CompareSteps; }))
            {
                CompareSteps += PaddlePhysics::StepsPerSecond;
                return false;
            }

            FRun Done = Keep(Trace, CompareSteps);
            Done.Frames = Frames;
            Runs.Add(MoveTemp(Done));
            Finish();
            if (Run == 0)
            {
                Run = 1;
                Frames = 0;
                WarmUntil = Now + 0.6;
                return false;
            }

            const FRun& A = Runs[0];
            const FRun& B = Runs[1];
            AddInfo(FString::Printf(TEXT("Even frames: %d, uneven frames: %d, %d events"), A.Frames, B.Frames, A.Events.Num()));
            for (const FString& Event : A.Events) AddInfo(Event);
            int32 Goals = 0;
            for (const FString& Event : A.Events) Goals += Event.Contains(TEXT(" goal ")) ? 1 : 0;
            TestTrue(TEXT("The match had goals and kickoffs to repeat"), Goals > 0);
            TestTrue(TEXT("Both matches reached the end of regulation"),
                A.Events.ContainsByPredicate(EndsRegulation) && B.Events.ContainsByPredicate(EndsRegulation));
            TestEqual(TEXT("Every second in the comparison window"), A.Seconds.Num(), int32(CompareSteps / PaddlePhysics::StepsPerSecond));
            TestEqual(TEXT("Both runs recorded every second"), B.Seconds.Num(), A.Seconds.Num());
            for (int32 Second = 0; Second < FMath::Min(A.Seconds.Num(), B.Seconds.Num()); ++Second)
            {
                if (A.Seconds[Second] != B.Seconds[Second])
                {
                    AddError(FString::Printf(TEXT("The two matches diverge in second %d"), Second + 1));
                    // Name the first step and value that differ.
                    constexpr int32 Per = FPaddleMatchTrace::ValuesPerStep;
                    static const TCHAR* Bodies[] = {TEXT("player car"), TEXT("bot"), TEXT("ball")};
                    static const TCHAR* Names[] = {TEXT("X.x"), TEXT("X.y"), TEXT("X.z"), TEXT("R.x"), TEXT("R.y"), TEXT("R.z"),
                        TEXT("R.w"), TEXT("V.x"), TEXT("V.y"), TEXT("V.z"), TEXT("W.x"), TEXT("W.y"), TEXT("W.z")};
                    for (int32 Index = 0; Index < FMath::Min(A.States.Num(), B.States.Num()); ++Index)
                    {
                        if (A.States[Index] == B.States[Index]) continue;
                        const int32 Step = Index / Per;
                        AddError(FString::Printf(TEXT("First difference at match step %d, %s %s: %.9g then %.9g"), Step + 1,
                            Bodies[Index % Per / 13], Names[Index % 13], A.States[Index], B.States[Index]));
                        for (int32 Value = 0; Value < Per; ++Value)
                        {
                            const int32 At = Step * Per + Value;
                            if (A.States[At] != B.States[At]) AddInfo(FString::Printf(TEXT("  %s %s: %.9g then %.9g"),
                                Bodies[Value / 13], Names[Value % 13], A.States[At], B.States[At]));
                        }
                        break;
                    }
                    break;
                }
            }
            if (!TestEqual(TEXT("Same goals, kickoffs, demolitions and respawns on the same steps"), B.Events.Num(), A.Events.Num())
                || A.Events != B.Events)
            {
                for (int32 Index = 0; Index < FMath::Max(A.Events.Num(), B.Events.Num()); ++Index)
                {
                    const FString First = A.Events.IsValidIndex(Index) ? A.Events[Index] : TEXT("-");
                    const FString Second = B.Events.IsValidIndex(Index) ? B.Events[Index] : TEXT("-");
                    if (First != Second) AddError(FString::Printf(TEXT("Event %d: '%s' then '%s'"), Index, *First, *Second));
                }
            }
            return true;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleControlTest, "PaddleLeague.Control.BallCamAndPickup",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleControlTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall()) return false;
    APaddleBall* Ball = Game->GetBall();
    // The framing limits are tuned for the default camera. Use it for the test without touching the
    // player's saved settings, then put their own settings back at the end.
    APaddlePlayerController* Paddle = CastChecked<APaddlePlayerController>(Player);
    const FPaddlePreferences SavedPreferences = Paddle->Preferences;
    Paddle->Preferences = {};
    const bool bTracking = Car->IsBallCameraActive();
    if (!bTracking) TapKey(*Player, EKeys::V);
    auto Capture = [](const TCHAR* Name)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
            FScreenshotRequest::RequestScreenshot(Name, true, false);
    };
    for (double Side : {-490., 490., -240., 240.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1., Drift = 0., Lost = 0., bShot = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0)
                {
                    Began = Now;
                    Game->ResetPractice(*Car);
                    Car->ResetTo(FTransform(FVector(-1450, Side, APaddleCar::RideHeight)));
                    Car->Launch(FVector(2100, 0, 0));
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                if (Now - Began < 0.18) return false;
                const FMinimalViewInfo& View = Player->PlayerCameraManager->GetCameraCacheView();
                const FVector Local = View.Rotation.UnrotateVector(Car->GetActorLocation() - View.Location);
                const FVector Target = View.Rotation.UnrotateVector(Ball->GetActorLocation() - View.Location);
                const double Width = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5));
                Drift = FMath::Max(Drift, FMath::Abs(Local.Y) / (2 * Width * Local.X));
                if (FMath::Abs(Target.Y) + APaddleBall::Radius > Width * Target.X
                    || FMath::Abs(Target.Z) + APaddleBall::Radius > Width * Target.X * 9.0 / 16.0) Lost += World->GetDeltaSeconds();
                if (!bShot && FMath::Abs(Side) == 490 && Car->GetActorLocation().X > 390)
                {
                    Capture(Side > 0 ? TEXT("Right.png") : TEXT("Left.png"));
                    bShot = true;
                }
                if (Now - Began < 1.48) return false;
                SendKey(*Player, EKeys::W, IE_Released);
                AddInfo(FString::Printf(TEXT("Control: side %.0f peak drift %.1f%% out of frame %.3f s"), Side, Drift * 100, Lost));
                TestTrue(TEXT("Car stays close to the horizontal center"), Drift < 0.05);
                TestEqual(TEXT("Ball stays in frame on a lateral pass"), Lost, 0.0);
                return true;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        FMinimalViewInfo View;
        for (const int32 Transition : {10, 20})
        for (const int32 Stiffness : {0, 100})
        {
            Paddle->Preferences.BallCamStiffness = Stiffness;
            Paddle->Preferences.TransitionSpeed = Transition;
            Game->ResetPractice(*Car);
            Ball->ResetTo(FVector(Car->GetActorLocation().X, 1333, 93));
            Car->CalcCamera(0.f, View);
            Car->ToggleBallCamera();
            Car->CalcCamera(0.1f, View);
            TestEqual(TEXT("Transition speed sets switch time to chase"), View.Rotation.Vector().GetSafeNormal2D().X > 0.98, Transition == 20);
            Car->CalcCamera(0.5f, View);
            Car->ToggleBallCamera();
            Car->CalcCamera(0.1f, View);
            AddInfo(FString::Printf(TEXT("Switch to ball cam, stiffness %d: view %s from %s, car %s"), Stiffness,
                *View.Rotation.Vector().ToCompactString(), *View.Location.ToCompactString(), *Car->GetActorLocation().ToCompactString()));
            TestEqual(TEXT("Transition speed sets switch time to ball cam"), View.Rotation.Vector().Y > 0.98, Transition == 20);
            Car->CalcCamera(0.5f, View);
            Ball->ResetTo(FVector(Car->GetActorLocation().X, 0, 1800));
            Car->CalcCamera(0.016f, View);
            const FVector Local = View.Rotation.UnrotateVector(Car->GetActorLocation() - View.Location);
            // As in the reference game, a high ball tilts the view up and the car sinks low in the frame, or out of
            // it. The lens stays a boom length behind the focus instead of backing away to keep the car in view, and
            // follows 80% of the ball's pitch, so the ball sits above the middle.
            const double Boom = FVector::Dist(View.Location, Car->GetBallCamFocus());
            const FVector BallLocal = View.Rotation.UnrotateVector(Ball->GetActorLocation() - View.Location);
            const double Half = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * BallLocal.X;
            TestTrue(FString::Printf(TEXT("Ball cam stays on its boom under a high ball (%.0f cm)"), Boom),
                Boom <= Paddle->Preferences.CameraDistanceCm() + 0.1 && Local.Z < 0 && View.Location.Z >= 39.99);
            TestTrue(TEXT("High ball stays in frame above the middle"), BallLocal.Z > 0 && BallLocal.Z < Half * 9.0 / 16.0 && FMath::Abs(BallLocal.Y) < 0.05 * Half);
        }
        // Repeat the same second at each test rate. Launch sets the pending velocity before physics ticks.
        for (const int32 Stiffness : {0, 50, 100})
        for (const double Fraction : {-0.1, 0., 0.1, 1.})
        {
            Paddle->Preferences.BallCamStiffness = Stiffness;
            Car->ResetTo(FTransform(FVector(0, 0, APaddleCar::RideHeight)));
            Ball->ResetTo(FVector(0, 2000, APaddleBall::Radius));
            Car->Launch(FVector(0, Fraction * PaddlePhysics::MaxSpeed, 0));
            const int32 Rate = FMath::RoundToInt(1. / World->GetDeltaSeconds());
            for (int32 Frame = 0; Frame < Rate; ++Frame) Car->CalcCamera(1.f / Rate, View);
            const double Expected = 270. + 114.7 * Fraction * (1. - Stiffness * 0.01);
            // As in retail, the boom runs from the focus above the car, like car cam's distance.
            const double Actual = FVector::Dist(View.Location, Car->GetBallCamFocus());
            TestTrue(FString::Printf(TEXT("Ball cam at %.0f%% speed, stiffness %d: %.2f of %.2f cm"),
                Fraction * 100., Stiffness, Actual, Expected), FMath::Abs(Actual - Expected) < 0.05);
            TestTrue(TEXT("Speed FOV is independent of stiffness and direction"),
                FMath::Abs(View.FOV - Paddle->Preferences.FieldOfView - 5. * FMath::Abs(Fraction)) < 0.01);
            // The ball lies low, inside the pitch dead zone: yaw points at it and pitch holds the Angle setting, plus up to
            // 2 degrees at speed.
            TestTrue(TEXT("Ball cam tracks a side target regardless of car yaw"), FMath::Abs(FRotator::NormalizeAxis(
                (Ball->GetActorLocation() - View.Location).Rotation().Yaw - View.Rotation.Yaw)) < 0.01
                && View.Rotation.Pitch >= Paddle->Preferences.CameraAngle - 0.01 && View.Rotation.Pitch <= Paddle->Preferences.CameraAngle + 2.01);
        }
        Paddle->Preferences = {};
        const int32 Fps = FMath::RoundToInt(1. / World->GetDeltaSeconds());
        const float Dt = 1.f / Fps;
        const FVector Origin(0., 0., APaddleCar::RideHeight);
        Car->ResetTo(FTransform(Origin));
        Ball->ResetTo(FVector(0, 2000, APaddleBall::Radius));
        Car->Launch(FVector(PaddlePhysics::MaxSpeed, 0, 0));
        for (int32 Frame = 0; Frame < Fps; ++Frame) Car->CalcCamera(Dt, View);
        AddInfo(FString::Printf(TEXT("Cross-field pullback %.2f cm"), Car->GetCameraPullbackCm()));
        TestTrue(TEXT("Sideways travel widens FOV without stretching the boom"),
            View.FOV > 114.9 && FMath::Abs(Car->GetCameraPullbackCm()) < 0.05);
        Car->Launch(FVector(0.8, 0.6, 0.) * PaddlePhysics::MaxSpeed);
        for (int32 Frame = 0; Frame < Fps; ++Frame) Car->CalcCamera(Dt, View);
        const double Softness = 1. - Paddle->Preferences.BallCamStiffness * 0.01;
        TestTrue(TEXT("Oblique travel stretches in proportion to closing speed"),
            FMath::Abs(Car->GetCameraPullbackCm() - 114.7 * 0.6 * Softness) < 0.05);

        // Move slowly across the edge of the overhead hold region at a new bearing.
        Car->ResetTo(FTransform(Origin));
        const FVector NearBall = Origin + FVector(0., 0., 150.);
        const FVector Bearing = FRotator(0., 40., 0.).Vector();
        Ball->ResetTo(NearBall + Bearing * 114.);
        Car->CalcCamera(Dt, View);
        const FVector Eye = View.Location;
        Ball->ResetTo(NearBall + Bearing * 116.);
        Car->CalcCamera(Dt, View);
        const double Jump = FVector::Dist(Eye, View.Location);
        AddInfo(FString::Printf(TEXT("Overhead exit moved %.2f cm in one frame"), Jump));
        TestTrue(TEXT("Leaving overhead hold cannot snap the orbit"), Jump < 2500. * Dt);

        Car->ToggleBallCamera();
        // Isolate yaw by supplying poses in a single game tick, without advancing physics.
        for (const int32 Stiffness : {0, 40, 100})
        {
            Paddle->Preferences.BallCamStiffness = Stiffness;
            Car->ResetTo(FTransform(Origin));
            Car->bOnGround = true;
            Car->CalcCamera(Dt, View);
            for (int32 Frame = 1; Frame <= Fps / 2; ++Frame)
            {
                Car->SetActorRotation(FRotator(0., 180. * Frame / Fps, 0.), ETeleportType::TeleportPhysics);
                Car->CalcCamera(Dt, View);
            }
            const double EndYaw = View.Rotation.Yaw;
            const double Radius = (View.Location - Origin).Size2D();
            for (int32 Frame = 0; Frame < Fps / 4; ++Frame) Car->CalcCamera(Dt, View);
            AddInfo(FString::Printf(TEXT("Quarter turn %d stiffness: yaw %.2f then %.2f after 250 ms, radius %.2f cm"),
                Stiffness, EndYaw, View.Rotation.Yaw, Radius));
            TestTrue(TEXT("Chase stays on its horizontal radius in a turn"), FMath::Abs(Radius - 270.) < 0.1);
            TestTrue(TEXT("Chase follows a 90 degree turn without a long tail"),
                EndYaw > 60. && EndYaw <= 90.01 && View.Rotation.Yaw > 83. && View.Rotation.Yaw <= 90.01);
            // Retail turn rate: a steady 180 degree/s turn trails by about 180 / rate degrees (6.8 at 0.40, 3.9 when fully
            // stiff). Per frame the follow keeps e^(-rate dt) of the gap plus that frame's turn.
            const double Rate = 13.39 * FMath::Lerp(1., 3.427, Stiffness * .01);
            const double Kept = FMath::Exp(-Rate * Dt);
            const double Trail = 180. * Dt * Kept / (1. - Kept);
            TestTrue(FString::Printf(TEXT("Chase trails a steady turn at the retail rate (%.2f, expected %.2f)"), EndYaw,  90. - Trail),
                FMath::Abs(EndYaw - (90. - Trail)) < 0.3);

            Car->ResetTo(FTransform(FVector(0, 0, 650)));
            Car->Launch(FVector(900, 0, 0));
            Car->CalcCamera(Dt, View);
            double MaxSpin = 0.;
            for (int32 Frame = 1; Frame <= Fps; ++Frame)
            {
                Car->SetActorRotation(FRotator(0., 360. * Frame / Fps, 0.), ETeleportType::TeleportPhysics);
                Car->CalcCamera(Dt, View);
                MaxSpin = FMath::Max(MaxSpin, FMath::Abs(View.Rotation.Yaw));
            }
            TestTrue(FString::Printf(TEXT("Aerial spin leaves chase facing travel (drift %.2f degrees)"), MaxSpin), MaxSpin < 0.1);
            Car->Launch(FVector(0, 900, 0));
            for (int32 Frame = 0; Frame < Fps; ++Frame) Car->CalcCamera(Dt, View);
            TestTrue(TEXT("Chase follows a change of flight path"), View.Rotation.Yaw > 80. && View.Rotation.Yaw <= 90.);
        }
        Car->ToggleBallCamera();
        Paddle->Preferences = {};
        Game->ResetPractice(*Car);
        return true;
    }));
    // The deflection is supplied through the same raw axis as a physical controller.
    const TArray<FKey> SavedBindings = Paddle->Bindings;
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Paddle->Bindings = GetDefault<APaddlePlayerController>()->Bindings;
        SendAxis(*Player, EKeys::Gamepad_RightX, 1.f);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.05));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        auto& P = Paddle->Preferences;
        Game->ResetPractice(*Car);
        P.SwivelSpeed = 10;
        Car->UpdateCameraInput(0.65f, *Paddle);
        TestTrue(TEXT("Halfway through a 1.0 swivel"), FMath::Abs(Car->Swivel.X - 45.) < 0.01);
        Car->UpdateCameraInput(0.65f, *Paddle);
        TestTrue(TEXT("Full swivel after 1.3 seconds"), FMath::Abs(Car->Swivel.X - 90.) < 0.01);
        SendAxis(*Player, EKeys::Gamepad_RightX, 0.f);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.1));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        auto& P = Paddle->Preferences;
        Car->UpdateCameraInput(1.3f, *Paddle);
        TestTrue(TEXT("Releasing the right stick recenters swivel"), Car->Swivel.IsNearlyZero());
        P.bHoldBallCam = true;
        Car->ToggleBallCamera();
        TestFalse(TEXT("Hold mode starts in chase"), Car->IsBallCameraActive());
        Car->PressBallKey();
        TestTrue(TEXT("Hold enables ball cam"), Car->IsBallCameraActive());
        Car->ReleaseBallKey();
        TestFalse(TEXT("Releasing restores chase"), Car->IsBallCameraActive());
        Game->ResetPractice(*Car);
        P.CameraHeight = 140;
        P.CameraAngle = -8;
        P.Distance = 320;
        FMinimalViewInfo View;
        Car->CalcCamera(0.f, View);
        const FVector Offset = View.Location - Car->GetActorLocation();
        TestTrue(TEXT("Chase framing uses centimetres and degrees at rest"), FMath::Abs(Offset.Z - 140.) < 0.01
            && FMath::Abs(Offset.Size2D() - 320.) < 0.01 && FMath::Abs(View.Rotation.Pitch + 8.) < 0.01 && View.FOV == 110.f);
        Paddle->Bindings = SavedBindings;
        P = {};
        Car->ToggleBallCamera();
        Game->ResetPractice(*Car);
        return true;
    }));
    // Check the actual rendered aim, including a fast pass between physics ticks.
    for (int32 Stiffness : {0, 100})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1., AimError = 0., HighestCar = -1., LowestCar = 0.]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0)
                {
                    Began = Now;
                    Paddle->Preferences.BallCamStiffness = Stiffness;
                    Game->ResetPractice(*Car);
                    Ball->ResetTo(FVector(-800, -2833, 133));
                    Ball->Launch(FVector(0, 5467, 400));
                    return false;
                }
                if (Now - Began < 0.12) return false;
                const FMinimalViewInfo& View = Player->PlayerCameraManager->GetCameraCacheView();
                // The retail rule lets a fast sideways ball run off centre for about 0.12 s. It must stay in the frame.
                const FVector BallLocal = View.Rotation.UnrotateVector(Ball->GetActorLocation() - View.Location);
                const double Half = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * FMath::Max(1., BallLocal.X);
                AimError = FMath::Max(AimError, BallLocal.X > 0. ? FMath::Max(FMath::Abs(BallLocal.Y) / Half, FMath::Abs(BallLocal.Z) / (Half * 9.0 / 16.0)) : 9.);
                const FVector Local = View.Rotation.UnrotateVector(Car->GetActorLocation() - View.Location);
                const double Height = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * 9.0 / 16.0;
                const double ScreenZ = Local.Z / (Height * FMath::Max(1., Local.X));
                HighestCar = FMath::Max(HighestCar, ScreenZ);
                LowestCar = FMath::Min(LowestCar, ScreenZ);
                if (Now - Began < 1.) return false;
                AddInfo(FString::Printf(TEXT("Fast pass stiffness %d ball reaches %.3f of the half frame, car %.3f to %.3f"),
                    Stiffness, AimError, LowestCar, HighestCar));
                TestTrue(TEXT("Ball cam keeps a fast ball in the frame"), AimError < 0.95);
                TestTrue(TEXT("Car stays in the lower half of the frame"), LowestCar > -1 && HighestCar < 0);
                Paddle->Preferences = {};
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    // A catch: a ball dropped onto the roof of a car cruising at full throttle settles there for a dribble. With the
    // reference's touch push a ball touched from the ground always rolls away ahead of the car (2 to 4 m for run-ups
    // from 180 to 450 cm/s), so a dribble starts from a ball in the air, as in the reference game.
    for (double Drop : {10., 25., 45.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Dropped = -1., Peak = 0., Carry = 0., bCapture = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                const double Cruise = PaddlePhysics::MotorLimit;
                if (Dropped < 0)
                {
                    // Car and ball placed together, over the centre of mass, at full-throttle speed (PaddleLeague.Reference.RoofCarry).
                    Dropped = Now;
                    Game->ResetPractice(*Car);
                    Car->ResetTo(FTransform(RoofRunStart));
                    Ball->ResetTo(RoofRunStart + FVector(APaddleCar::MassOffset().X, 0, APaddleCar::RoofHeight + APaddleBall::Radius + Drop));
                    Car->Launch(FVector(Cruise, 0, 0));
                    Ball->Launch(FVector(Cruise, 0, 0));
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                const double Age = Now - Dropped;
                const FVector Relative = Ball->GetActorLocation() - Car->GetActorLocation();
                Peak = FMath::Max(Peak, Relative.Z);
                if (FMath::Abs(Relative.X) < APaddleCar::HalfLength && FMath::Abs(Relative.Y) < APaddleCar::HalfWidth
                    && FMath::Abs(Relative.Z - APaddleBall::Radius - APaddleCar::RoofHeight) < 20)
                    Carry += World->GetDeltaSeconds();
                if (Drop == 25 && Age >= 0.75 && !bCapture)
                {
                    Capture(TEXT("Hood.png"));
                    bCapture = true;
                }
                if (Age < 1.25) return false;
                AddInfo(FString::Printf(TEXT("Control: drop %.0f peak %.0f carry %.2fs end %s"), Drop, Peak, Carry, *Relative.ToCompactString()));
                TestTrue(TEXT("A ball dropped on a cruising car is carried"), Carry > 0.9);
                SendKey(*Player, EKeys::W, IE_Released);
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (!bTracking) TapKey(*Player, EKeys::V);
        Paddle->Preferences = SavedPreferences;
        return true;
    }));
    if (FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            TapKey(*Player, EKeys::Escape);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(APaddlePlayerController::CameraTab);
            Capture(TEXT("Stiffness.png"));
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player]
        {
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(0);
            TapKey(*Player, EKeys::Escape);
            TapKey(*Player, EKeys::Escape);
            return true;
        }));
    }
    return true;
}

namespace
{
    // What the ground marker shows and draws at one moment.
    struct FCueSample
    {
        bool bValid = false;
        bool bVisible = false;
        double Height = 0.0;
        double Spread = 0.0;
        double ArcExtent = 0.0;   // degrees the drawn arcs reach either side of their middle
        double NotchAngle = 0.0;  // degrees of the drawn notch ticks
        FVector Normal = FVector::UpVector;
    };

    // Vertices of a marker mesh, in the mesh's own frame or in the world.
    TArray<FVector> MarkerPoints(UProceduralMeshComponent& Mesh, bool bWorld)
    {
        TArray<FVector> Points;
        if (const FProcMeshSection* Section = Mesh.GetProcMeshSection(0))
        {
            for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
            {
                Points.Add(bWorld ? Mesh.GetComponentTransform().TransformPosition(Vertex.Position) : Vertex.Position);
            }
        }
        return Points;
    }

    FCueSample TakeCueSample(const APaddleBall& Ball)
    {
        FCueSample Sample;
        const APaddleBall::FHeightCue& Cue = Ball.GetHeightCue();
        Sample.bValid = Cue.bValid;
        Sample.bVisible = Ball.IsHeightMarkerVisible();
        Sample.Height = Cue.Height;
        Sample.Spread = Cue.Spread;
        Sample.Normal = Cue.Normal;
        TArray<UProceduralMeshComponent*> Meshes;
        Ball.GetHeightMarkerMeshes(Meshes);
        // Meshes[1] holds the two spreading arcs and Meshes[2] the four notch ticks. Read the right-hand
        // pair (x > 0), where the arc reaches from its middle at zero degrees.
        double NotchSum = 0.0;
        int32 NotchCount = 0;
        for (const FVector& Point : MarkerPoints(*Meshes[1], false))
        {
            if (Point.X > 0.0) Sample.ArcExtent = FMath::Max(Sample.ArcExtent, FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Point.Y), Point.X)));
        }
        for (const FVector& Point : MarkerPoints(*Meshes[2], false))
        {
            if (Point.X > 0.0)
            {
                NotchSum += FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Point.Y), Point.X));
                ++NotchCount;
            }
        }
        Sample.NotchAngle = NotchCount > 0 ? NotchSum / NotchCount : 0.0;
        return Sample;
    }

    FString DescribeCue(const FCueSample& Sample)
    {
        return FString::Printf(TEXT("height %.1f spread %.2f arcs %.2f notch %.2f %s"),
            Sample.Height, Sample.Spread, Sample.ArcExtent, Sample.NotchAngle, Sample.bVisible ? TEXT("shown") : TEXT("hidden"));
    }

    // The open pitch, clear of kickoff marks, for parked-car and held-ball checks.
    const FVector CueSpot(0, 2000, 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHeightCueTest, "PaddleLeague.Control.BallHeightCue",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleHeightCueTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("The height cue requires the car and ball"));
        return false;
    }
    const bool bTracking = Car->IsBallCameraActive();
    const double Carry = APaddleBall::CarryHeight();
    TestEqual(TEXT("Normal carry height comes from the car's dimensions"), Carry, APaddleCar::RideHeight + APaddleCar::RoofHeight);

    // The marker is only a picture: it has no collision and ignores the camera channel.
    TArray<UProceduralMeshComponent*> Meshes;
    Ball->GetHeightMarkerMeshes(Meshes);
    TestEqual(TEXT("The marker has a ring, arcs and a notch"), Meshes.Num(), 3);
    for (const UProceduralMeshComponent* Mesh : Meshes)
    {
        TestEqual(TEXT("Marker mesh has no collision"), Mesh->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
        TestEqual(TEXT("Marker mesh ignores the camera channel"), Mesh->GetCollisionResponseToChannel(ECC_Camera), ECR_Ignore);
        TestFalse(TEXT("Marker mesh raises no overlap events"), Mesh->GetGenerateOverlapEvents());
    }

    struct FState
    {
        FCueSample Grounded;
        FCueSample Roof;
        TArray<FCueSample> Compare;
        TArray<FCueSample> Lob;
    };
    const TSharedRef<FState> State = MakeShared<FState>();
    Game->ResetPractice(*Car);

    // Holds the ball still at each height in turn, over the same spot, and hands over what the marker shows.
    auto Sweep = [=, this](TArray<double> Heights, TFunction<void(int32, const FCueSample&)> OnSample)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, Index = 0, Since = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Since < 0.0) Since = Now;
            Ball->ResetTo(CueSpot + FVector(0, 0, APaddleBall::Radius + Heights[Index]));
            if (Now - Since < 0.06) return false;
            OnSample(Index, TakeCueSample(*Ball));
            Since = -1.0;
            return ++Index >= Heights.Num();
        }));
    };

    // Grounded ball.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
    {
        const double Now = World->GetTimeSeconds();
        if (Began < 0.0)
        {
            Began = Now;
            Car->ResetTo(FTransform(FVector(-3000, 3000, APaddleCar::RideHeight)));
            Ball->ResetTo(CueSpot + FVector(0, 0, APaddleBall::Radius + 1.0));
            return false;
        }
        if (Now - Began < 1.0) return false;
        State->Grounded = TakeCueSample(*Ball);
        AddInfo(FString::Printf(TEXT("Grounded: %s"), *DescribeCue(State->Grounded)));
        TestTrue(TEXT("A grounded ball reads about zero"), State->Grounded.bValid && State->Grounded.Height < 3.0);
        TestTrue(TEXT("The marker is shown under a grounded ball"), State->Grounded.bVisible);
        return true;
    }));

    // Ball resting on a parked car's roof: normal carry, cue at the notch. Cars don't count as surface.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
    {
        const double Now = World->GetTimeSeconds();
        if (Began < 0.0)
        {
            Began = Now;
            PlaceOnRoof(*Game, *Car, *Ball, FVector2D(APaddleCar::MassOffset().X, 0.0), 0.0);
            return false;
        }
        const bool bSettled = !Ball->IsSettling() && !Car->IsSettling() && ViewRoof(*Car, *Ball).bContact;
        if (!bSettled || Now - Began < 0.8)
        {
            if (Now - Began < 2.0) return false;
            const FRoofView Roof = ViewRoof(*Car, *Ball);
            AddInfo(FString::Printf(TEXT("Roof never settled: ball %s car %s gap %.1f ballSettling %d carSettling %d"), *Ball->GetActorLocation().ToCompactString(), *Car->GetActorLocation().ToCompactString(), Roof.Gap, Ball->IsSettling(), Car->IsSettling()));
            AddError(TEXT("The ball never settled on the roof"));
            return true;
        }
        State->Roof = TakeCueSample(*Ball);
        AddInfo(FString::Printf(TEXT("Roof carry: %s; notch at %.2f"), *DescribeCue(State->Roof), APaddleBall::SpreadForHeight(Carry)));
        TestTrue(FString::Printf(TEXT("A ball on a parked roof reads normal carry height (%.1f)"), State->Roof.Height),
            FMath::Abs(State->Roof.Height - Carry) < 4.0);
        TestTrue(TEXT("The arcs end at the fixed notch on a roof carry"),
            FMath::Abs(State->Roof.ArcExtent - State->Roof.NotchAngle) < 1.6);
        TestTrue(TEXT("The notch tick is where a carry would put the arcs"),
            FMath::Abs(State->Roof.NotchAngle - APaddleBall::SpreadForHeight(Carry)) < 1.0);
        return true;
    }));

    // Carry versus 20 cm higher, then a lob up to the roof.
    Sweep({Carry, Carry + 20.0}, [=, this](int32 Index, const FCueSample& Sample)
    {
        State->Compare.Add(Sample);
        AddInfo(FString::Printf(TEXT("Held at %.0f cm: %s"), Carry + 20.0 * Index, *DescribeCue(Sample)));
        TestTrue(TEXT("A held ball reads its height"), FMath::Abs(Sample.Height - (Carry + 20.0 * Index)) < 2.0);
        if (Index == 1)
        {
            const FCueSample& Low = State->Compare[0];
            TestTrue(FString::Printf(TEXT("20 cm higher spreads each arc end by 5 degrees or more (%.2f)"), Sample.ArcExtent - Low.ArcExtent),
                Sample.ArcExtent - Low.ArcExtent >= 5.0);
            TestTrue(TEXT("The drawn arcs follow the reading"), FMath::Abs(Sample.ArcExtent - Sample.Spread) < 0.6);
            TestTrue(TEXT("The notch stays put"), FMath::Abs(Sample.NotchAngle - Low.NotchAngle) < 0.01);
            TestTrue(TEXT("A held carry height matches a roof carry"), FMath::Abs(Low.Height - State->Roof.Height) < 4.0);
            TestTrue(TEXT("Both carry readings put the arcs at the notch"), FMath::Abs(Low.ArcExtent - Low.NotchAngle) < 1.6);
        }
    });
    Sweep({0.0, Carry, Carry + 20.0, 133.0, 267.0, 533.0, 1000.0, 1600.0},
        [=, this](int32 Index, const FCueSample& Sample)
        {
            State->Lob.Add(Sample);
            AddInfo(FString::Printf(TEXT("Lob %d: %s"), Index, *DescribeCue(Sample)));
            if (Index == 0) return;
            const FCueSample& Below = State->Lob[Index - 1];
            TestTrue(FString::Printf(TEXT("Spread grows with height at step %d"), Index), Sample.Spread > Below.Spread);
            if (Index + 1 == 8)
            {
                const double Lowest = State->Lob[0].Spread;
                TestTrue(TEXT("The first 133 cm uses half the scale or more"),
                    State->Lob[3].Spread - Lowest >= 0.5 * (Sample.Spread - Lowest));
                const double CarrySlope = (State->Lob[2].Spread - State->Lob[1].Spread) / 20.0;
                const double HighSlope = (Sample.Spread - State->Lob[6].Spread) / 600.0;
                TestTrue(FString::Printf(TEXT("A high lob is on the compressed scale (%.4f vs %.4f deg/cm)"), HighSlope, CarrySlope),
                    HighSlope < 0.1 * CarrySlope);
                TestTrue(TEXT("The arcs stay short of a closed circle at the roof"), Sample.Spread < 88.0 && Sample.ArcExtent < 88.5);
            }
        });

    // A car jumping underneath a ball held still leaves the reading unchanged.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0, Low = 1e9, High = -1e9, Peak = 0.0, bJumped = false]() mutable
    {
        const double Now = World->GetTimeSeconds();
        const FVector Base = CueSpot + FVector(3000, 0, 0);
        if (Began < 0.0)
        {
            Began = Now;
            Car->ResetTo(FTransform(Base + FVector(0, 0, APaddleCar::RideHeight)));
        }
        Ball->ResetTo(Base + FVector(0, 0, APaddleBall::Radius + 260.0));
        if (!bJumped && Now - Began > 0.3)
        {
            TapKey(*Player, EKeys::E);
            bJumped = true;
        }
        if (Now - Began > 0.45)
        {
            const double Height = Ball->GetHeightCue().Height;
            Low = FMath::Min(Low, Height);
            High = FMath::Max(High, Height);
            Peak = FMath::Max(Peak, Car->GetActorLocation().Z - APaddleCar::RideHeight);
        }
        if (Now - Began < 1.5) return false;
        AddInfo(FString::Printf(TEXT("Car jumped %.0f cm under a ball held at 260 cm: reading %.2f to %.2f"), Peak, Low, High));
        TestTrue(TEXT("The car really jumped"), Peak > 60.0);
        TestTrue(TEXT("A jumping car leaves the reading unchanged"), High - Low < 1.0 && FMath::Abs(High - 260.0) < 2.0);
        return true;
    }));

    // Switching between car cam and ball cam leaves the reading and the drawing unchanged.
    for (int32 Switch = 0; Switch < 2; ++Switch)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0.0)
            {
                Began = Now;
                Car->ResetTo(FTransform(CueSpot + FVector(-1500, 0, APaddleCar::RideHeight)));
                if (Switch == 1) TapKey(*Player, EKeys::V);
            }
            Ball->ResetTo(CueSpot + FVector(0, 0, APaddleBall::Radius + 150.0));
            if (Now - Began < 0.5) return false;
            const FCueSample Sample = TakeCueSample(*Ball);
            AddInfo(FString::Printf(TEXT("%s: %s"), Car->IsBallCameraActive() ? TEXT("Ball cam") : TEXT("Car cam"), *DescribeCue(Sample)));
            if (Switch == 0)
            {
                State->Compare = {Sample};
            }
            else
            {
                const FCueSample& Before = State->Compare[0];
                TestTrue(TEXT("Switching cameras toggled the camera"), Car->IsBallCameraActive() != bTracking);
                TestTrue(TEXT("Switching cameras leaves the reading unchanged"),
                    Sample.bVisible && Before.bVisible && FMath::Abs(Sample.Height - Before.Height) < 0.5);
                TestTrue(TEXT("Switching cameras leaves the arcs unchanged"),
                    FMath::Abs(Sample.ArcExtent - Before.ArcExtent) < 0.01 && FMath::Abs(Sample.NotchAngle - Before.NotchAngle) < 0.01);
                TapKey(*Player, EKeys::V);
            }
            return true;
        }));
    }

    // Over the curved bank the marker lies on the surface, never inside it, and the reading is the vertical
    // distance from the bottom of the ball to the bank below it.
    // Inside the bank's 256 cm radius, at three slopes.
    for (const double Gap : {170.0, 140.0, 110.0})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0.0)
            {
                Began = Now;
                Car->ResetTo(FTransform(FVector(-3000, -3000, APaddleCar::RideHeight)));
            }
            const double Across = APaddleArena::BankRadius - Gap;
            const double Surface = APaddleArena::BankRadius - FMath::Sqrt(FMath::Square(APaddleArena::BankRadius) - Across * Across);
            Ball->ResetTo(FVector(1000, APaddleArena::HalfWidth - Gap, Surface + APaddleBall::Radius + 90.0));
            if (Now - Began < 0.2) return false;
            const FCueSample Sample = TakeCueSample(*Ball);
            const APaddleBall::FHeightCue& Cue = Ball->GetHeightCue();
            double Lowest = 1e9;
            double Highest = -1e9;
            int32 Checked = 0;
            for (UProceduralMeshComponent* Mesh : Meshes)
            {
                for (const FVector& Point : MarkerPoints(*Mesh, true))
                {
                    // The last 12 cm before the wall are vertical, where a straight-down drop has no meaning.
                    if (Point.Y > APaddleArena::HalfWidth - 12.0) continue;
                    FHitResult Hit;
                    if (!World->LineTraceSingleByObjectType(Hit, Point + FVector(0, 0, 600), Point - FVector(0, 0, 600),
                        FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
                    
                    
                    
                    Lowest = FMath::Min(Lowest, Point.Z - Hit.ImpactPoint.Z);
                    Highest = FMath::Max(Highest, Point.Z - Hit.ImpactPoint.Z);
                    ++Checked;
                }
            }
            AddInfo(FString::Printf(TEXT("Bank %.0f from the wall (slope normal Z %.2f): %s; %d marker points %.1f to %.1f cm above the surface"),
                Gap, Cue.Normal.Z, *DescribeCue(Sample), Checked, Lowest, Highest));
            TestTrue(TEXT("The ball is over a curved bank"), Cue.Normal.Z < 0.97 && Cue.Normal.Z > 0.3);
            TestTrue(FString::Printf(TEXT("The bank reading is the vertical gap under the ball (%.1f)"), Sample.Height),
                Sample.bValid && FMath::Abs(Sample.Height - 90.0) < 4.0);
            TestTrue(TEXT("The marker is shown over the bank"), Sample.bVisible && Checked > 100);
            TestTrue(FString::Printf(TEXT("The marker doesn't clip into the bank (lowest %.2f cm)"), Lowest), Lowest > -0.5);
            TestTrue(FString::Printf(TEXT("The marker follows the bank (highest %.1f cm)"), Highest), Highest < 40.0);
            return true;
        }));
    }

    // A real bounce: dropped from 3 m on flat pitch, the reading follows the ball every frame, reaches
    // zero at the bounce, stays shown and the arcs always match it.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0, Lag = 0.0, Lowest = 1e9, Mismatch = 0.0,
        Frames = 0, Hidden = 0, Bounces = 0, bFalling = true]() mutable
    {
        const double Now = World->GetTimeSeconds();
        if (Began < 0.0)
        {
            Began = Now;
            Car->ResetTo(FTransform(FVector(-3000, 3000, APaddleCar::RideHeight)));
            Ball->ResetTo(CueSpot + FVector(0, 0, APaddleBall::Radius + 300.0));
            return false;
        }
        if (Ball->IsSettling()) return false;
        const APaddleBall::FHeightCue& Cue = Ball->GetHeightCue();
        const double Actual = Ball->GetActorLocation().Z - APaddleBall::Radius;
        ++Frames;
        if (!Cue.bValid || !Ball->IsHeightMarkerVisible()) ++Hidden;
        Lag = FMath::Max(Lag, FMath::Abs(Cue.Height - FMath::Max(Actual, 0.0)));
        Lowest = FMath::Min(Lowest, Cue.Height);
        Mismatch = FMath::Max(Mismatch, FMath::Abs(Cue.Spread - APaddleBall::SpreadForHeight(Cue.Height)));
        const double Rise = Ball->GetVelocity().Z;
        if (bFalling && Rise > 50.0) { ++Bounces; bFalling = false; }
        else if (!bFalling && Rise < -50.0) bFalling = true;
        if (Now - Began < 2.5) return false;
        AddInfo(FString::Printf(TEXT("Bounce: %d frames, %d bounces, reading off by up to %.2f cm, lowest %.2f cm, arcs off by up to %.3f deg"),
            Frames, Bounces, Lag, Lowest, Mismatch));
        TestTrue(TEXT("The dropped ball bounced"), Bounces >= 1);
        TestEqual(TEXT("The marker stays shown through a bounce"), Hidden, 0);
        TestTrue(FString::Printf(TEXT("The reading follows a bouncing ball every frame (off by %.2f cm)"), Lag), Lag < 1.0);
        TestTrue(FString::Printf(TEXT("A bounce reads about zero (%.2f cm)"), Lowest), Lowest < 3.0);
        TestTrue(FString::Printf(TEXT("The arcs match the reading through a bounce (%.3f deg)"), Mismatch), Mismatch < 0.26);
        return true;
    }));

    // Normal carry on a parked car: some of both the left and the right arc stays in view past the car and
    // the ball, in car cam and in ball cam. The car's full bounds stand in for its body.
    for (int32 View = 0; View < 2; ++View)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            const bool bBallCam = View == 1;
            if (Began < 0.0)
            {
                Began = Now;
                PlaceOnRoof(*Game, *Car, *Ball, FVector2D(APaddleCar::MassOffset().X, 0.0), 0.0);
                if (Car->IsBallCameraActive() != bBallCam) TapKey(*Player, EKeys::V);
                return false;
            }
            const bool bSettled = !Ball->IsSettling() && !Car->IsSettling() && ViewRoof(*Car, *Ball).bContact;
            if (!bSettled || Now - Began < 1.5)
            {
                if (Now - Began < 3.0) return false;
                AddInfo(FString::Printf(TEXT("View roof never settled: ball %s car %s gap %.1f ballSettling %d carSettling %d"), *Ball->GetActorLocation().ToCompactString(), *Car->GetActorLocation().ToCompactString(), ViewRoof(*Car, *Ball).Gap, Ball->IsSettling(), Car->IsSettling()));
                AddError(TEXT("The ball never settled on the roof for the view check"));
                return true;
            }
            const FMinimalViewInfo& Eye = Player->PlayerCameraManager->GetCameraCacheView();
            const FVector Right = FRotationMatrix(Eye.Rotation).GetUnitAxis(EAxis::Y);
            // The car's own parts, in the car's frame. Leave out anything bigger than a car: the speed trails
            // are drawn in world space and would cover the whole pitch.
            const FTransform CarPose = Car->GetActorTransform();
            FBox Body(ForceInit);
            Car->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* Part)
            {
                if (!Part->IsVisible()) return;
                const FBox Box = Part->CalcBounds(Part->GetComponentTransform().GetRelativeTransform(CarPose)).GetBox();
                if (!Box.IsValid || Box.GetSize().GetMax() > 400.0) return;
                Body += Box;
            });
            const FVector LocalEye = CarPose.InverseTransformPosition(Eye.Location);
            int32 Seen[2] = {0, 0};
            int32 Total[2] = {0, 0};
            for (const FVector& Point : MarkerPoints(*Meshes[1], true))
            {
                const int32 Side = (Point - Ball->GetActorLocation()).Dot(Right) > 0.0 ? 1 : 0;
                ++Total[Side];
                const FVector LocalPoint = CarPose.InverseTransformPosition(Point);
                const bool bCar = FMath::LineBoxIntersection(Body, LocalEye, LocalPoint, LocalPoint - LocalEye);
                const FVector Ray = Point - Eye.Location;
                const bool bBall = FMath::LineSphereIntersection(Eye.Location, Ray.GetSafeNormal(), Ray.Size(),
                    Ball->GetActorLocation(), APaddleBall::Radius);
                if (!bCar && !bBall) ++Seen[Side];
            }
            AddInfo(FString::Printf(TEXT("%s carry: left arc %d of %d points in view, right arc %d of %d"),
                bBallCam ? TEXT("Ball cam") : TEXT("Car cam"), Seen[0], Total[0], Seen[1], Total[1]));
            TestTrue(TEXT("The car cam / ball cam check uses the intended camera"), Car->IsBallCameraActive() == bBallCam);
            TestTrue(TEXT("Both arcs are drawn"), Total[0] > 0 && Total[1] > 0);
            TestTrue(FString::Printf(TEXT("%s: the left arc shows past the car"), bBallCam ? TEXT("Ball cam") : TEXT("Car cam")),
                Seen[0] >= Total[0] / 2);
            TestTrue(FString::Printf(TEXT("%s: the right arc shows past the car"), bBallCam ? TEXT("Ball cam") : TEXT("Car cam")),
                Seen[1] >= Total[1] / 2);
            return true;
        }));
    }

    // No surface below: nothing to measure, so no marker.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
    {
        const double Now = World->GetTimeSeconds();
        if (Began < 0.0) Began = Now;
        Ball->ResetTo(FVector(16000, 0, 900));
        if (Now - Began < 0.1) return false;
        TestFalse(TEXT("No surface below gives no reading"), Ball->MeasureHeightCue().bValid || Ball->GetHeightCue().bValid);
        TestFalse(TEXT("The marker hides when no surface is found"), Ball->IsHeightMarkerVisible());
        // The marker returns once the ball is back over the pitch.
        Ball->ResetTo(CueSpot + FVector(0, 0, APaddleBall::Radius + 40.0));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
    {
        const double Now = World->GetTimeSeconds();
        if (Began < 0.0) Began = Now;
        if (Now - Began < 0.1) return false;
        TestTrue(TEXT("The marker comes back over the pitch"), Ball->IsHeightMarkerVisible() && Ball->GetHeightCue().bValid);
        if (Car->IsBallCameraActive() != bTracking) TapKey(*Player, EKeys::V);
        Game->ResetPractice(*Car);
        return true;
    }));

    if (FParse::Param(FCommandLine::Get(), TEXT("HeightScreens")))
    {
        // Pictures of the cue: car cam and ball cam, normal carry and 20 cm higher on level ground, and a bank.
        struct FShot { const TCHAR* Name; bool bBallCam; double Lift; bool bBank; };
        const FShot Shots[] = {
            {TEXT("HeightCarry_Car.png"), false, 0.0, false}, {TEXT("HeightPlus20_Car.png"), false, 20.0, false},
            {TEXT("HeightCarry_Ball.png"), true, 0.0, false}, {TEXT("HeightPlus20_Ball.png"), true, 20.0, false},
            {TEXT("HeightBank_Car.png"), false, 0.0, true}, {TEXT("HeightBank_Ball.png"), true, 0.0, true},
        };
        for (const FShot& Shot : Shots)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0, bCaptured = false, bCameraChecked = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                // Hold the car and ball still: a ball held against the roof would otherwise push the car away.
                const FTransform CarSpot = Shot.bBank
                    ? FTransform(FRotator(0, 90, 0), FVector(1000, APaddleArena::HalfWidth - 1500, APaddleCar::RideHeight))
                    : FTransform(FRotator(0, 0, 0), RoofRunStart);
                if (Began < 0.0)
                {
                    Began = Now;
                    Game->ResetPractice(*Car);
                }
                // Pick the camera once any toggle from the previous step has landed.
                if (!bCameraChecked && Now - Began > 0.3)
                {
                    if (Car->IsBallCameraActive() != Shot.bBallCam) TapKey(*Player, EKeys::V);
                    bCameraChecked = true;
                }
                Car->ResetTo(CarSpot);
                Car->Launch(FVector::ZeroVector);
                if (Shot.bBank)
                {
                    const double Across = APaddleArena::BankRadius - 230.0;
                    const double Surface = APaddleArena::BankRadius - FMath::Sqrt(FMath::Square(APaddleArena::BankRadius) - Across * Across);
                    Ball->ResetTo(FVector(1000, APaddleArena::HalfWidth - 230.0, Surface + APaddleBall::Radius + 70.0));
                }
                else
                {
                    Ball->ResetTo(RoofRunStart + FVector(0, 0, APaddleCar::RoofHeight + APaddleBall::Radius + 0.5 + Shot.Lift));
                }
                if (!bCaptured && Now - Began > 1.5)
                {
                    AddInfo(FString::Printf(TEXT("Shot %s car %s speed %.0f ball %s ballcam %d"), Shot.Name, *Car->GetActorLocation().ToCompactString(), Car->GetVelocity().Size(), *Ball->GetActorLocation().ToCompactString(), Car->IsBallCameraActive()));
                    FScreenshotRequest::RequestScreenshot(Shot.Name, true, false);
                    bCaptured = true;
                }
                if (Now - Began < 1.9) return false;
                return true;
            }));
        }
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            if (Car->IsBallCameraActive() != bTracking) TapKey(*Player, EKeys::V);
            Game->ResetPractice(*Car);
            return true;
        }));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleJumpTest, "PaddleLeague.Practice.DoubleJump",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleJumpTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!TestNotNull(TEXT("The practice car is available"), Car)
        || !TestNotNull(TEXT("The practice game mode is running"), Game))
    {
        return false;
    }

    Game->ResetPractice(*Car);
    const double StartedAt = World->GetTimeSeconds();
    TapKey(*Player, EKeys::E);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.30));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car]
        {
            // A tap holds the jump for its 0.025 s minimum: about 314 cm/s up, 65 cm high after 0.3 s.
            TestTrue(TEXT("A quick tap lifts the car"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 50.0);
            TapKey(*Player, EKeys::E);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.42));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car]
        {
            TestTrue(FString::Printf(TEXT("A neutral second tap gives another upward impulse (Z velocity %.1f)"), Car->GetVelocity().Z),
                Car->GetVelocity().Z > 300.0);
            TapKey(*Player, EKeys::E);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.57));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestTrue(TEXT("A third press gives no extra jump"), Car->GetVelocity().Z < 365.0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 1.80));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car]
        {
            TestTrue(TEXT("The car lands under gravity"), FMath::Abs(Car->GetActorLocation().Z - APaddleCar::RideHeight) < 8.0);
            SendKey(*Player, EKeys::E, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 2.25));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestTrue(TEXT("Holding jump lifts the car higher after landing"),
                Car->GetActorLocation().Z > APaddleCar::RideHeight + 150.0);
            return true;
        }));
    // A full held jump is in the air for about 1.75 s at native scale.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 4.10));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, Game]
        {
            TestTrue(TEXT("Holding jump through landing does not start another jump"),
                FMath::Abs(Car->GetActorLocation().Z - APaddleCar::RideHeight) < 8.0);
            SendKey(*Player, EKeys::E, IE_Released);
            Game->ResetPractice(*Car);
            return true;
        }));

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleChassisTest, "PaddleLeague.Practice.Chassis",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleChassisTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game) return false;
    Game->ResetPractice(*Car);
    UPrimitiveComponent* Body = CastChecked<UPrimitiveComponent>(Car->GetRootComponent());
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.4));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const FVector Mass = Body->GetCenterOfMass();
        const FVector Offset = Car->GetActorTransform().InverseTransformPosition(Mass);
        AddInfo(FString::Printf(TEXT("COM %s offset %s"), *Mass.ToCompactString(), *Offset.ToCompactString()));
        TestTrue(TEXT("Car rests with COM at 17 cm and the box forward and above it"),
            FMath::Abs(Mass.Z - APaddleCar::RestMassHeight) < 1 && Offset.Equals(APaddleCar::MassOffset(), 0.1));
        for (UPrimitiveComponent* Part : TInlineComponentArray<UPrimitiveComponent*>(Car))
            if (Part != Body) TestFalse(TEXT("Cosmetic parts cannot collide"), Part->IsCollisionEnabled());

        int32 Tires = 0;
        TestTrue(TEXT("Body and tires share the corrected pose"),
            Car->GetSkinRoot()->GetAttachParent() == Car->GetPresentationRoot() &&
            Car->GetPresentationRoot()->GetAttachParent() == Body);
        for (USceneComponent* Hub : Car->GetPresentationRoot()->GetAttachChildren())
        {
            if (!Hub->ComponentHasTag(TEXT("WheelHub"))) continue;
            for (USceneComponent* Part : Hub->GetAttachChildren())
            {
                if (!Part->GetRelativeLocation().IsNearlyZero()) continue;
                // The imported wheel spins around local Y. Use the actual asset bounds, also
                // available when cooked, and include parent scaling in both radial directions.
                const UStaticMeshComponent* Wheel = Cast<UStaticMeshComponent>(Part);
                if (!Wheel || !Wheel->GetStaticMesh()) continue;
                const FVector Extent = Wheel->GetStaticMesh()->GetBounds().BoxExtent;
                const FTransform& Pose = Part->GetComponentTransform();
                const double X = Pose.TransformVector(FVector(Extent.X, 0, 0)).Size();
                const double Z = Pose.TransformVector(FVector(0, 0, Extent.Z)).Size();
                TestTrue(TEXT("Tire is round and reaches the floor"),
                    FMath::IsNearlyEqual(X, Z, 0.005) && FMath::IsNearlyEqual(X, Car->ShownWheelRadius(), 0.005)
                    && FMath::IsNearlyEqual(Z, Pose.GetLocation().Z, 1.5));
                if (!FMath::IsNearlyEqual(Z, Pose.GetLocation().Z, 1.5) || !FMath::IsNearlyEqual(X, Car->ShownWheelRadius(), 0.005))
                {
                    AddInfo(FString::Printf(TEXT("Tire radius %.3f x %.3f, hub height %.2f"), X, Z, Pose.GetLocation().Z));
                }
                ++Tires;
            }
        }
        TestEqual(TEXT("All four tires checked"), Tires, 4);
        return true;
    }));

    for (double Roll : {180., 90.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1., Stopped = -1., Loss = -1.]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                Began = Now;
                Car->ResetTo(FTransform(FRotator(0, 0, Roll), FVector(-3000, 1200, Roll == 180 ? APaddleCar::RoofHeight : APaddleCar::HalfWidth)));
                Car->Launch(FVector(1000, 0, 0));
                return false;
            }
            const double Age = Now - Began;
            if (Age < 0.1) return false;
            // The speed lost between 0.3 s and 1.3 s.
            if (Stopped < 0 && Age >= 0.3) Stopped = Car->GetVelocity().Size2D();
            if (Loss < 0 && Stopped >= 0 && Age >= 1.3) Loss = Stopped - Car->GetVelocity().Size2D();
            if (Age < 2.15) return false;
            AddInfo(FString::Printf(TEXT("Slide %.0f lost %.1f cm/s in 1 s, speed %.1f up %.2f"), Roll, Loss,
                Car->GetVelocity().Size2D(), Car->GetActorUpVector().Z));
            if (Roll == 180)
            {
                // The roof slides on the chassis's 0.3 friction: about 195 cm/s^2.
                TestTrue(TEXT("Roof slide slows at the chassis friction"), Loss > 150 && Loss < 240);
            }
            else
            {
                // Nothing holds a car on its flank: it tips onto its wheels and rolls on, as in the reference game.
                TestTrue(TEXT("A car sliding on its side tips onto its wheels"), Car->GetActorUpVector().Z > 0.95);
            }
            return true;
        }));
    }
    for (double Roll : {180., -175., 90., -90.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1., Peak = 0., bStarted = false]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                Began = Now;
                Car->ResetTo(FTransform(FRotator(0, 0, Roll), FVector(-3000, 1200, FMath::Abs(Roll) > 160 ? APaddleCar::RoofHeight + 6 : APaddleCar::HalfWidth)));
                return false;
            }
            const double Age = Now - Began;
            if (!bStarted && Age > 0.2)
            {
                bStarted = true;
                if (Roll == 180) TapKey(*Player, EKeys::E);
                else SendKey(*Player, EKeys::W, IE_Pressed);
            }
            if (Roll == 180 && Age > 0.31 && Age < 0.47) TapKey(*Player, EKeys::E);
            Peak = FMath::Max(Peak, Body->GetCenterOfMass().Z);
            if (Age < 1.7) return false;
            SendKey(*Player, EKeys::W, IE_Released);
            AddInfo(FString::Printf(TEXT("Recover %.0f peak %.1f up %.2f Z %.1f"), Roll, Peak,
                Car->GetActorUpVector().Z, Car->GetActorLocation().Z));
            if (FMath::Abs(Roll) > 160) TestTrue(TEXT("Roof recovery lifts the mass once"), Peak > 55 && Peak < 80);
            TestTrue(TEXT("Recovery lands on wheels"), Car->IsDriving() && Car->GetActorUpVector().Z > 0.95);
            Game->ResetPractice(*Car);
            return true;
        }));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFlipTest, "PaddleLeague.Practice.DirectionalFlips",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFlipTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!TestNotNull(TEXT("The practice car is available"), Car)
        || !TestNotNull(TEXT("The practice game mode is running"), Game))
    {
        return false;
    }

    struct FDirection
    {
        FKey Key;
        FVector RotationAxis;
        FVector TravelDirection;
        bool bDiagonal = false;
    };
    const FDirection Directions[] = {
        {EKeys::W, FVector::RightVector, FVector::ForwardVector},
        {EKeys::S, -FVector::RightVector, -FVector::ForwardVector},
        {EKeys::A, FVector::ForwardVector, -FVector::RightVector},
        {EKeys::D, FVector(-1, 1, 0).GetSafeNormal(), FVector(1, 1, 0).GetSafeNormal(), true},
        {EKeys::D, -FVector::ForwardVector, FVector::RightVector}
    };
    UPrimitiveComponent* Body = CastChecked<UPrimitiveComponent>(Car->GetRootComponent());
    for (const FDirection& Direction : Directions)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [World, Player, Car, Game, Start = 0.0]() mutable
            {
                if (Start == 0.0)
                {
                    Game->ResetPractice(*Car);
                    TapKey(*Player, EKeys::E);
                    Start = World->GetTimeSeconds();
                }
                return World->GetTimeSeconds() >= Start + 0.27;
            }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [World, Player, Direction, Start = 0.0]() mutable
            {
                if (Start == 0.0)
                {
                    SendKey(*Player, Direction.Key, IE_Pressed);
                    if (Direction.bDiagonal) SendKey(*Player, EKeys::W, IE_Pressed);
                    TapKey(*Player, EKeys::E);
                    Start = World->GetTimeSeconds();
                }
                return World->GetTimeSeconds() >= Start + 0.085;
            }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [this, Player, Body, Direction]
            {
                TestTrue(FString::Printf(TEXT("%s starts a flip about the expected axis"), *Direction.Key.ToString()),
                    FVector::DotProduct(Body->GetPhysicsAngularVelocityInRadians(), Direction.RotationAxis) > 5.2
                    && Body->GetPhysicsAngularVelocityInRadians().Size() <= 5.51);
                const FVector Velocity = Body->GetPhysicsLinearVelocity();
                AddInfo(FString::Printf(TEXT("Dodge %s velocity %s"), *Direction.TravelDirection.ToCompactString(),
                    *Velocity.ToCompactString()));
                TestTrue(TEXT("The dodge pushes in the chosen direction"),
                    Velocity.Dot(Direction.TravelDirection) > 490.0 && Velocity.GetSafeNormal2D().Dot(Direction.TravelDirection) > 0.99);
                if (Direction.bDiagonal) SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, Direction.Key, IE_Released);
                return true;
            }));
        if (Direction.Key == EKeys::W)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
                [this, World, Car, Start = 0.0, Lowest = 1.0, Height = 0.0]() mutable
                {
                    if (Start == 0.0)
                    {
                        Start = World->GetTimeSeconds();
                    }
                    // At the 5.5 rad/s cap a front flip is upside down about 0.6 s after the press.
                    if (Car->GetActorUpVector().Z < Lowest && Car->GetActorForwardVector().X < -0.5)
                    {
                        Lowest = Car->GetActorUpVector().Z;
                        Height = Car->GetActorLocation().Z;
                    }
                    if (World->GetTimeSeconds() < Start + 0.75)
                    {
                        return false;
                    }
                    AddInfo(FString::Printf(TEXT("Flip most inverted: up Z %.2f at height %.0f"), Lowest, Height));
                    TestTrue(TEXT("A capped front flip passes through inverted in flight"),
                        Lowest < -0.90 && Height > APaddleCar::RoofHeight + 20.0);
                    return true;
                }));
        }
    }

    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [World, Player, Start = 0.0]() mutable
        {
            if (Start == 0.0)
            {
                SendKey(*Player, EKeys::A, IE_Pressed);
                Start = World->GetTimeSeconds();
            }
            return World->GetTimeSeconds() >= Start + 0.07;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Body, Car, Game]
        {
            TestTrue(TEXT("Countersteering cannot cancel the roll axis"),
                Body->GetPhysicsAngularVelocityInRadians().X < -5.2);
            SendKey(*Player, EKeys::A, IE_Released);
            Game->ResetPractice(*Car);
            return true;
        }));
    // Reverse only pitch on both straight and diagonal dodges, in both directions.
    for (bool bBack : {false, true})
    {
        for (bool bDiagonal : {false, true})
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
                [=, this, Began = -1., Flipped = -1., Countered = -1., bChecked = false, Initial = 0.0]() mutable
                {
                    const double Now = World->GetTimeSeconds();
                    const FKey PitchKey = bBack ? EKeys::S : EKeys::W;
                    const FKey CounterKey = bBack ? EKeys::W : EKeys::S;
                    if (Began < 0)
                    {
                        Began = Now;
                        Game->ResetPractice(*Car);
                        SendKey(*Player, EKeys::E, IE_Pressed);
                        return false;
                    }
                    if (Flipped < 0 && Now - Began > 0.21)
                    {
                        Flipped = Now;
                        SendKey(*Player, EKeys::E, IE_Released);
                        SendKey(*Player, PitchKey, IE_Pressed);
                        if (bDiagonal) SendKey(*Player, EKeys::D, IE_Pressed);
                        TapKey(*Player, EKeys::E);
                    }
                    if (Flipped < 0 || Now - Flipped < 0.10) return false;
                    const FVector Spin = Car->GetActorQuat().UnrotateVector(Body->GetPhysicsAngularVelocityInRadians());
                    if (Countered < 0)
                    {
                        TestTrue(TEXT("Dodge has initial pitch"), (bBack ? -Spin.Y : Spin.Y) > 3);
                        Initial = FMath::Abs(Spin.Y);
                        Countered = Now;
                        SendKey(*Player, PitchKey, IE_Released);
                        if (bDiagonal) SendKey(*Player, EKeys::D, IE_Released);
                        SendKey(*Player, CounterKey, IE_Pressed);
                    }
                    if (!bChecked && Now - Countered > 0.12)
                    {
                        bChecked = true;
                        AddInfo(FString::Printf(TEXT("Cancel back %d diagonal %d local spin %s"), bBack, bDiagonal,
                            *Spin.ToCompactString()));
                        // The reference's cancel stops the dodge's pitch torque; the spin left then fades under pitch
                        // damping, to about 71% after 0.12 s, while a diagonal's roll carries on.
                        TestTrue(TEXT("Counter-pitch halts pitch alone"), FMath::Abs(Spin.Y) < 0.8 * Initial
                            && (bDiagonal ? Spin.X < -5.2 : FMath::Abs(Spin.X) < 0.15));
                    }
                    if (Now - Flipped < 0.6) return false;
                    AddInfo(FString::Printf(TEXT("Cancel back %d diagonal %d pitch %.2f of %.2f after 0.5 s"), bBack, bDiagonal, FMath::Abs(Spin.Y), Initial));
                    TestTrue(TEXT("The cancelled pitch keeps fading while the dodge lasts"), FMath::Abs(Spin.Y) < 0.35 * Initial);
                    SendKey(*Player, CounterKey, IE_Released);
                    Game->ResetPractice(*Car);
                    return true;
                }));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSpeedTest, "PaddleLeague.Practice.SpeedAndDodges",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSpeedTest::RunTest(const FString& Parameters)
{
    const bool bBoostWas = LimitFreePlayBoost(AutomationCommon::GetAnyGameWorld());
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Car || !Game || !Game->GetBall()) return false;
    Game->ResetPractice(*Car);
    const FTransform Origin(FVector(-4200, 750, APaddleCar::RideHeight));
    Car->ResetTo(Origin);
    SendKey(*Player, EKeys::W, IE_Pressed);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 2.45));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const double Motor = Car->GetVelocity().X;
        AddInfo(FString::Printf(TEXT("Speed under throttle %.1f"), Motor));
        TestTrue(TEXT("Throttle alone levels off below supersonic"), FMath::Abs(Motor - PaddlePhysics::MotorLimit) < 15);
        SendKey(*Player, EKeys::W, IE_Released);
        // Move back to leave a clear lane for two consecutive dodges.
        Car->ResetTo(Origin);
        Car->Launch(FVector(Motor, 0, 0));
        return true;
    }));
    for (int32 Dodge : {1, 2})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Start = -1., Flipped = -1., bReleased = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Start < 0)
                {
                    Start = Now;
                    if (Dodge == 2) SendKey(*Player, EKeys::W, IE_Pressed);
                    TapKey(*Player, EKeys::E);
                }
                if (Flipped < 0 && Now - Start >= 0.19)
                {
                    Flipped = Now;
                    if (Dodge == 1) SendKey(*Player, EKeys::W, IE_Pressed);
                    TapKey(*Player, EKeys::E);
                }
                if (Flipped < 0 || Now - Flipped < 0.12) return false;
                if (!bReleased)
                {
                    bReleased = true;
                    if (Dodge == 1) SendKey(*Player, EKeys::W, IE_Released);
                    const double Speed = Car->GetVelocity().X;
                    AddInfo(FString::Printf(TEXT("Dodge %d speed %.1f"), Dodge, Speed));
                    TestTrue(TEXT("Dodge accelerates in the heading direction"),
                        Dodge == 1 ? Speed > PaddlePhysics::MotorLimit + 440 && Speed < PaddlePhysics::Supersonic : Speed >= PaddlePhysics::Supersonic);
                    TestTrue(TEXT("Dodge obeys the speed limit"), Car->GetVelocity().Size() <= PaddlePhysics::MaxSpeed + 2);
                }
                const bool bSettled = Car->IsDriving() && Car->GetActorUpVector().Z > 0.97
                    && Car->GetActorLocation().Z < APaddleCar::RideHeight + 6 && FMath::Abs(Car->GetVelocity().Z) < 80;
                if (Now - Flipped < 0.7 || (!bSettled && Now - Flipped < 1.6)) return false;
                AddInfo(FString::Printf(TEXT("Dodge %d landing %s velocity %s up %s"), Dodge, *Car->GetActorLocation().ToCompactString(),
                    *Car->GetVelocity().ToCompactString(), *Car->GetActorUpVector().ToCompactString()));
                TestTrue(TEXT("Returns to the wheels"), Car->IsDriving() && Car->GetActorUpVector().Z > 0.9);
                if (Dodge == 2) SendKey(*Player, EKeys::W, IE_Released);
                TestEqual(TEXT("No boost spent"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
                return true;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Game->ResetPractice(*Car);
        APaddleBall* Ball = Game->GetBall();
        Ball->Launch(FVector(14000, 8000, 1000));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.08));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const double Speed = Game->GetBall()->GetVelocity().Size();
        AddInfo(FString::Printf(TEXT("Speed of capped ball %.1f"), Speed));
        TestTrue(TEXT("Ball has its own speed limit"), Speed <= PaddlePhysics::BallLimit + 1 && Speed > PaddlePhysics::BallLimit * 0.98);
        Game->ResetPractice(*Car);
        return true;
    }));
    RestoreFreePlayBoost(AutomationCommon::GetAnyGameWorld(), bBoostWas);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGoalLoopTest, "PaddleLeague.Practice.GoalCurves",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGoalLoopTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game) return false;
    for (double Side : {-1., 1.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1., bWall = false, bRoof = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0)
                {
                    Began = Now;
                    Game->ResetPractice(*Car);
                    const FVector Start(Side * (APaddleArena::HalfLength - 333), 233, APaddleCar::RideHeight);
                    Car->ResetTo(FTransform(FRotator(0, Side > 0 ? 0 : 180, 0), Start));
                    Car->Launch(FVector(1733 * Side, 0, 0));
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                const FVector P = Car->GetActorLocation();
                const FVector Up = Car->GetActorUpVector();
                bWall |= P.X * Side > APaddleArena::HalfLength + 733 && Up.X * Side < -0.85;
                bRoof |= bWall && Up.Z < -0.85 && P.Z > APaddleArena::GoalHeight - 107;
                const bool bExited = bRoof && P.X * Side < APaddleArena::HalfLength - 67;
                if (!bExited && Now - Began < 2.5) return false;
                SendKey(*Player, EKeys::W, IE_Released);
                AddInfo(FString::Printf(TEXT("Goal %.0f wall %d roof %d exit %s speed %.0f"),
                    Side, bWall, bRoof, *P.ToCompactString(), -Side * Car->GetVelocity().X));
                TestTrue(TEXT("Car follows the back wall and roof out at speed"),
                    // Climbing to the goal's roof under -650 cm/s^2 costs about 15% of the speed.
                    bExited && -Side * Car->GetVelocity().X > 0.8 * 1733);
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBoostTest, "PaddleLeague.Practice.Boost",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBoostTest::RunTest(const FString& Parameters)
{
    const bool bBoostWas = LimitFreePlayBoost(AutomationCommon::GetAnyGameWorld());
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!TestNotNull(TEXT("The practice car is available"), Car)
        || !TestNotNull(TEXT("The practice game mode is running"), Game))
    {
        return false;
    }

    Game->ResetPractice(*Car);
    Car->ResetTo(FTransform(FVector(-3000.0, 600.0, APaddleCar::RideHeight)));
    TestEqual(TEXT("Practice starts with boost in the tank"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
    SendKey(*Player, EKeys::LeftShift, IE_Pressed);

    // The reference: boost adds 991.7 cm/s^2 on the ground and spends 33.3 per second, so the spawn charge
    // lasts one second. Throttle alone reaches about 716 cm/s after 0.6 s.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.6f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            AddInfo(FString::Printf(TEXT("Boost from rest: %.0f cm/s, charge %.2f after 0.6 s"), Car->GetVelocity().X, Car->GetBoostCharge()));
            TestTrue(TEXT("Boost adds to the throttle"), Car->GetVelocity().X > 1100.0);
            TestTrue(TEXT("Holding boost spends charge"),
                Car->GetBoostCharge() > 0.0 && Car->GetBoostCharge() < APaddleCar::StartingBoost - 15.0);
            return true;
        }));

    APaddleArena* Arena = CastChecked<APaddleArena>(UGameplayStatics::GetActorOfClass(World, APaddleArena::StaticClass()));
    int32 LargeCount = 0;
    for (const auto& Pad : Arena->BoostPads) LargeCount += Pad.bLarge ? 1 : 0;
    TestEqual(TEXT("Six large pads"), LargeCount, 6);
    TestEqual(TEXT("Twenty-eight small pads"), Arena->BoostPads.Num() - LargeCount, 28);
    // Pickup goes by the centre of mass inside the pad's cylinder: 144 cm for a small pad, 208 for a large one.
    FVector2D SmallPad = FVector2D::ZeroVector, LargePad = FVector2D::ZeroVector;
    for (const PaddleCourtGeometry::FPadSpot& Pad : PaddleCourtGeometry::BoostPadLayout())
    {
        FVector2D& Spot = Pad.bLarge ? LargePad : SmallPad;
        if (Spot.IsZero() && Pad.Position.X < -2000.0) Spot = Pad.Position;
    }
    const auto PadPlacement = [](const FVector2D& Pad, double Distance)
    {
        return APaddleCar::PlacementFor(FVector(Pad.X + Distance, Pad.Y, APaddleCar::RestMassHeight), 0.0);
    };
    const FTransform PadLocation = PadPlacement(SmallPad, 0.0);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.9f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("Boost stops at zero charge"), Car->GetBoostCharge(), 0.0);
            SendKey(*Player, EKeys::LeftShift, IE_Released);
            return true;
        }));
    // Let the release reach the physics step before the car lands on the pad.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.05f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            Car->ResetTo(PadPlacement(SmallPad, 145.0));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("145 cm is outside the small pad"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
            Car->ResetTo(PadPlacement(SmallPad, 143.0));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("An active arena pad refills the tank"), Car->GetBoostCharge(), APaddleCar::StartingBoost + 12.0);
            // A reset starts again with the spawn charge.
            Car->ResetTo(PadLocation);
            Car->RefillBoost(60.0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("A cooling pad cannot be picked up twice"), Car->GetBoostCharge(), APaddleCar::StartingBoost + 60.0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 3.9f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("The pad recharges and respects the tank limit"), Car->GetBoostCharge(), APaddleCar::MaxBoost);
            Game->ResetPractice(*Car);
            Car->ResetTo(PadPlacement(LargePad, 209.0));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("209 cm is outside the large pad"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
            Car->ResetTo(PadPlacement(LargePad, 207.0));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("A large pad fills the entire tank"), Car->GetBoostCharge(), APaddleCar::MaxBoost);
            Car->ResetTo(PadPlacement(LargePad, 207.0));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 9.45f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("Large pad is cooling before ten seconds"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.65f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this]
        {
            TestEqual(TEXT("Large pad is ready after ten seconds"), Car->GetBoostCharge(), APaddleCar::MaxBoost);
            Game->ResetPractice(*Car);
            return true;
        }));

    // Glance past the circular artwork with the centre of mass still inside
    // the original cylinder. Check different headings, including a diagonal.
    for (const bool bLarge : {false, true})
    for (const double Yaw : {0., 135., 270.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=]
            {
                const FRotator Heading(0., Yaw, 0.);
                const FVector Origin(bLarge ? LargePad : SmallPad, APaddleCar::RestMassHeight);
                const FVector Start = Origin + Heading.RotateVector(FVector(-180., bLarge ? 200. : 136., 0.));
                Car->ResetTo(APaddleCar::PlacementFor(Start, Yaw));
                Car->Launch(Heading.Vector() * 1050.);
                return true;
            }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.4f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this]
            {
                TestEqual(FString::Printf(TEXT("Glancing %s pickup at %.0f degrees"), bLarge ? TEXT("large") : TEXT("small"), Yaw),
                    Car->GetBoostCharge(), bLarge ? APaddleCar::MaxBoost : APaddleCar::StartingBoost + 12.);
                Game->ResetPractice(*Car);
                return true;
            }));
    }

    RestoreFreePlayBoost(AutomationCommon::GetAnyGameWorld(), bBoostWas);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddlePracticeTest, "PaddleLeague.Practice.DriveHitAndReset",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddlePracticeTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    if (!TestNotNull(TEXT("The practice world is running"), World))
    {
        return false;
    }

    APlayerController* Player = World->GetFirstPlayerController();
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleBall* Ball = Cast<APaddleBall>(UGameplayStatics::GetActorOfClass(World, APaddleBall::StaticClass()));
    AActor* Court = UGameplayStatics::GetActorOfClass(World, APaddleArena::StaticClass());
    if (!TestNotNull(TEXT("The player is driving the car"), Car)
        || !TestNotNull(TEXT("The ball is in the court"), Ball)
        || !TestNotNull(TEXT("The court spawned"), Court))
    {
        return false;
    }

    const FVector CarStart = Car->GetActorLocation();
    const FVector BallStart = Ball->GetActorLocation();
    const double StartedAt = World->GetTimeSeconds();
    SendKey(*Player, EKeys::W, IE_Pressed);

    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Car, Ball, CarStart, BallStart, StartedAt, BallMaxX = BallStart.X]() mutable
        {
            BallMaxX = FMath::Max(BallMaxX, Ball->GetActorLocation().X);
            if (World->GetTimeSeconds() < StartedAt + 2.35)
            {
                return false;
            }

            SendKey(*Player, EKeys::W, IE_Released);
            const FVector CarPosition = Car->GetActorLocation();
            TestTrue(TEXT("Throttle moves the car across the court"), CarPosition.X > CarStart.X + 1000.0);
            TestTrue(TEXT("Contact with the car moves the ball"), BallMaxX > BallStart.X + 500.0);
            SendKey(*Player, EKeys::R, IE_Pressed);
            return true;
        }));

    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.25f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, Ball, CarStart, BallStart]
        {
            SendKey(*Player, EKeys::R, IE_Released);
            TestTrue(TEXT("Reset restores the car to its starting position"),
                Car->GetActorLocation().Equals(CarStart, 10.0));
            TestTrue(TEXT("Reset returns the ball to the center"),
                Ball->GetActorLocation().Equals(BallStart, 10.0));
            TestTrue(TEXT("Reset clears the car's momentum"), Car->GetVelocity().SizeSquared() < 100.0);
            SendKey(*Player, EKeys::S, IE_Pressed);
            SendKey(*Player, EKeys::D, IE_Pressed);
            return true;
        }));

    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.8f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Car, CarStart]
        {
            TestTrue(TEXT("Reverse input backs the car up"), Car->GetActorLocation().X < CarStart.X - 100.0);
            TestTrue(TEXT("Steering changes the car's heading"), FMath::Abs(Car->GetActorRotation().Yaw) > 10.0);
            SendKey(*Player, EKeys::D, IE_Released);
            SendKey(*Player, EKeys::S, IE_Released);
            World->GetAuthGameMode<APaddleGameMode>()->ResetPractice(*Car);
            return true;
        }));

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleVideoTest, "PaddleLeague.Settings.Video",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleVideoTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddlePlayerController* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!TestNotNull(TEXT("Local player"), Player)) return false;

    const FPaddlePreferences Original = Player->Preferences;
    const FString OriginalSlot = Player->BindingsSlot;
    const TArray<FIntPoint> OriginalModes = Player->ModeOverride;
    const bool bFocused = Player->bFocused;
    const int32 Section = Player->MenuSection;
    const int32 Row = Player->SelectedRow;
    Player->BindingsSlot = TEXT("PaddleVideoTest-") + FGuid::NewGuid().ToString();
    FPaddlePreferences& P = Player->Preferences;
    P = {};
    P.Distance = 410;
    P.CameraHeight = 30;
    P.FieldOfView = 59;
    P.CameraAngle = -46;
    P.BallCamStiffness = 105;
    P.TransitionSpeed = 21;
    P.SwivelSpeed = 9;
    P.Clamp();
    TestTrue(TEXT("Camera limits keep native units even at the upper distance stop"),
        P.Distance == 400 && P.CameraHeight == 40 && P.FieldOfView == 60 && P.CameraAngle == -45
        && P.BallCamStiffness == 100 && P.TransitionSpeed == 20 && P.SwivelSpeed == 10);
    P = {};
    TestEqual(TEXT("Gameplay default"), P.FrameLimit(144, false, true), 200);
    TestEqual(TEXT("Menu default"), P.FrameLimit(144, true, true), 60);
    TestEqual(TEXT("Background default"), P.FrameLimit(144, false, false), 60);
    TestFalse(TEXT("VSync and counter default to off"), P.bVSync || P.bShowFPS);
    TestTrue(TEXT("Resolution defaults to native"), P.ResolutionX == 0 && P.ResolutionY == 0);
    TestEqual(TEXT("Render scale defaults to 100%"), P.RenderScale, 100);
    TestEqual(TEXT("Native fullscreen label"), Player->GetResolutionLabel().Left(7), FString(TEXT("Native ")));
    P.GameFPS = 30;
    TestEqual(TEXT("Menu never raises a lower cap"), P.FrameLimit(144, true, true), 30);
    P.GameFPS = FPaddlePreferences::MatchMonitor;
    TestEqual(TEXT("Match monitor"), P.FrameLimit(144, false, true), 144);
    P.GameFPS = 0;
    TestEqual(TEXT("Uncapped gameplay"), P.FrameLimit(144, false, true), 0);
    TestEqual(TEXT("Uncapped gameplay still has a background cap"), P.FrameLimit(144, false, false), 60);
    P.IdleFPS = 0;
    TestEqual(TEXT("Both caps disabled"), P.FrameLimit(144, true, false), 0);
    P.GameFPS = -24;
    P.IdleFPS = 999;
    P.Clamp();
    TestTrue(TEXT("Invalid caps revert to defaults"), P.GameFPS == 200 && P.IdleFPS == 60);
    P.RenderScale = 42;
    P.ResolutionX = 1280;
    P.ResolutionY = 0;
    P.Clamp();
    TestTrue(TEXT("Invalid scale and half a resolution revert"), P.RenderScale == 100 && P.ResolutionX == 0 && P.ResolutionY == 0);
    const FIntPoint Desktop = GEngine->GetGameUserSettings()->GetDesktopResolution();
    // Keep this synthetic 1080p monitor independent of the actual offscreen viewport.
    const TArray<FIntPoint> Listed = FPaddlePreferences::MakeResolutionOptions({{1280, 720}, {1024, 768}, {1280, 720},
        {800, 600}, {99999, 99999}, {1600, 900}, {1920, 1080}}, {1920, 1080});
    TestTrue(TEXT("Options: native first, sorted, deduplicated, no desktop, no tiny or oversize modes"),
        Listed == TArray<FIntPoint>({{0, 0}, {1600, 900}, {1280, 720}, {1024, 768}}));

    const bool bLive = Player->CanApplyVideo();
    Player->OnFocusChanged(true);
    Player->ApplyVideo(false);
    if (bLive) TestEqual(TEXT("Live gameplay limit"), GEngine->GetMaxFPS(), 200.f);
    TapKey(*Player, EKeys::Escape);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    if (bLive) TestEqual(TEXT("Live menu limit"), GEngine->GetMaxFPS(), 60.f);
    Player->SelectMenuSection(APaddlePlayerController::ControllerTab);
    TapKey(*Player, EKeys::Tab);
    TestEqual(TEXT("Tab opens video"), Player->MenuSection, int32(APaddlePlayerController::VideoTab));
    TapKey(*Player, EKeys::Up);
    TapKey(*Player, EKeys::Down);
    TestEqual(TEXT("Footer wraps to display mode"), Player->SelectedRow, APaddlePlayerController::DisplayModeRow);

    // Resolution and render scale. Fixed modes keep the test independent of the monitor.
    const bool bRoomy = Desktop.X >= 1920 && Desktop.Y >= 1080;
    Player->ModeOverride = {{1280, 720}, {1024, 768}, {800, 600}, {1280, 720}};
    float CapBefore = GEngine->GetMaxFPS();
    const bool bVSyncBefore = GEngine->GetGameUserSettings()->IsVSyncEnabled();
    const FIntPoint ViewportBefore = GEngine->GameViewport && GEngine->GameViewport->Viewport
        ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    const FPaddlePreferences Before = P;
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TestEqual(TEXT("Down reaches resolution"), Player->SelectedRow, APaddlePlayerController::ResolutionRow);
    if (bRoomy)
    {
        TestEqual(TEXT("Options available"), Player->GetResolutionOptions().Num(), 3);
        for (const FIntPoint Size : {FIntPoint(1280, 720), FIntPoint(1024, 768), FIntPoint(0, 0)})
        {
            TapKey(*Player, EKeys::Right);
            TestEqual(TEXT("Resolution cycles forward"), FIntPoint(P.ResolutionX, P.ResolutionY), Size);
        }
        for (const FIntPoint Size : {FIntPoint(1024, 768), FIntPoint(1280, 720)})
        {
            TapKey(*Player, EKeys::Left);
            TestEqual(TEXT("Resolution cycles back"), FIntPoint(P.ResolutionX, P.ResolutionY), Size);
        }
        TestEqual(TEXT("Chosen fullscreen label"), Player->GetResolutionLabel(), FString(TEXT("1280x720")));
        P.DisplayMode = 2;
        TestEqual(TEXT("A chosen size that fits becomes the window size"), Player->GetOutputResolution(), FIntPoint(1280, 720));
        P.DisplayMode = 1;
        TestTrue(TEXT("Borderless fixes the row"), Player->IsResolutionFixed());
        TestEqual(TEXT("Borderless output is the desktop"), Player->GetOutputResolution(), Desktop);
        TestEqual(TEXT("Borderless label"), Player->GetResolutionLabel().Left(8), FString(TEXT("Desktop ")));
        Player->AdjustPreference(APaddlePlayerController::ResolutionRow, 1);
        TestEqual(TEXT("Borderless ignores the row"), FIntPoint(P.ResolutionX, P.ResolutionY), FIntPoint(1280, 720));
        TestFalse(TEXT("Borderless explains why"), Player->GetMenuFeedback().IsEmpty());
        P.DisplayMode = 2;
        P.ResolutionX = P.ResolutionY = 0;
        TestTrue(TEXT("Native window stays below the desktop"), Player->GetOutputResolution().X < Desktop.X);
        P.ResolutionX = 1280;
        P.ResolutionY = 720;
        P.DisplayMode = 0;
    }
    // A saved size the monitor no longer offers falls back to native.
    P.ResolutionX = 1234;
    P.ResolutionY = 777;
    Player->ValidateResolution();
    TestTrue(TEXT("Unknown resolution falls back to native"), P.ResolutionX == 0 && P.ResolutionY == 0);
    if (bRoomy)
    {
        P.ResolutionX = 1280;
        P.ResolutionY = 720;
        Player->ValidateResolution();
        TestEqual(TEXT("A listed resolution is kept"), P.ResolutionX, 1280);
    }

    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TestEqual(TEXT("Down reaches render scale"), Player->SelectedRow, APaddlePlayerController::RenderScaleRow);
    IConsoleVariable* ScreenPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    if (TestNotNull(TEXT("r.ScreenPercentage exists"), ScreenPercentage))
    {
        for (int32 Scale : {50, 60, 67, 75, 85, 100})
        {
            TapKey(*Player, EKeys::Right);
            TestEqual(TEXT("Render scale cycles forward"), P.RenderScale, Scale);
            TestEqual(TEXT("The renderer receives the scale"), ScreenPercentage->GetFloat(), static_cast<float>(Scale));
        }
        for (int32 Scale : {85, 75})
        {
            TapKey(*Player, EKeys::Left);
            TestEqual(TEXT("Render scale cycles back"), P.RenderScale, Scale);
            TestEqual(TEXT("The renderer follows"), ScreenPercentage->GetFloat(), static_cast<float>(Scale));
        }
        float Normalized = 0, Value = 0, MinValue = 0, MaxValue = 0;
        GEngine->GetGameUserSettings()->GetResolutionScaleInformationEx(Normalized, Value, MinValue, MaxValue);
        TestEqual(TEXT("User settings keep the scale"), Value, 75.0f);
        // Re-applying settings must not undo it.
        Player->ApplyVideo(false);
        TestEqual(TEXT("Applying video again keeps the scale"), ScreenPercentage->GetFloat(), 75.0f);
        TestEqual(TEXT("Anti-aliasing is TSR"), IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"))->GetInt(), 4);
    }
    TestEqual(TEXT("Scale label names the internal size"), Player->GetRenderScaleLabel().Left(4), FString(TEXT("75% ")));
    TestEqual(TEXT("Frame cap untouched by the new rows"), GEngine->GetMaxFPS(), CapBefore);
    TestEqual(TEXT("VSync untouched by the new rows"), GEngine->GetGameUserSettings()->IsVSyncEnabled(), bVSyncBefore);
    TestTrue(TEXT("Other video settings untouched"), P.DisplayMode == Before.DisplayMode && P.GameFPS == Before.GameFPS
        && P.IdleFPS == Before.IdleFPS && P.bVSync == Before.bVSync && P.bShowFPS == Before.bShowFPS);
    const FIntPoint ViewportAfter = GEngine->GameViewport && GEngine->GameViewport->Viewport
        ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    TestEqual(TEXT("The viewport, and so the HUD, keeps its size"), ViewportAfter, ViewportBefore);
    TestFalse(TEXT("The menu text is not scaled"), Player->GetRowDescription(APaddlePlayerController::RenderScaleRow).IsEmpty());

    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TestEqual(TEXT("Down reaches the frame limit"), Player->SelectedRow, APaddlePlayerController::GameFpsRow);
    for (int32 Rate : {240, 360, -1, 0, 30, 60, 120, 144, 165, 200, 240})
    {
        TapKey(*Player, EKeys::Right);
        TestEqual(TEXT("Every gameplay option can be selected"), P.GameFPS, Rate);
    }
    for (int32 Index = 0; Index < 3; ++Index)
    {
        TapKey(*Player, EKeys::Down);
        TapKey(*Player, EKeys::Right);
    }
    const auto* Saved = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(Player->BindingsSlot, 0));
    if (TestNotNull(TEXT("Load video settings"), Saved))
    {
        TestEqual(TEXT("Gameplay limit persists"), Saved->Preferences.GameFPS, 240);
        TestEqual(TEXT("Idle cap persists"), Saved->Preferences.IdleFPS, 120);
        TestTrue(TEXT("Toggles persist"), Saved->Preferences.bVSync && Saved->Preferences.bShowFPS);
        TestEqual(TEXT("Render scale persists"), Saved->Preferences.RenderScale, 75);
        TestEqual(TEXT("Resolution persists"), FIntPoint(Saved->Preferences.ResolutionX, Saved->Preferences.ResolutionY),
            bRoomy ? FIntPoint(1280, 720) : FIntPoint(0, 0));
        // The saved values load back after a restart. An older save has no such fields and keeps the defaults.
        P = {};
        Player->LoadSettings();
        TestEqual(TEXT("Saved scale loads"), P.RenderScale, 75);
        TestEqual(TEXT("Saved resolution loads"), P.ResolutionX, bRoomy ? 1280 : 0);
        TestEqual(TEXT("Saved limit loads"), P.GameFPS, 240);
        auto* Old = NewObject<UPaddleControllerSave>();
        Old->Preferences.FieldOfView = 90;
        UGameplayStatics::SaveGameToSlot(Old, Player->BindingsSlot, 0);
        Player->LoadSettings();
        TestTrue(TEXT("A save without the new fields loads native at 100%"),
            P.ResolutionX == 0 && P.ResolutionY == 0 && P.RenderScale == 100 && P.FieldOfView == 90);
        auto* Stale = NewObject<UPaddleControllerSave>();
        Stale->Preferences.ResolutionX = 3000;
        Stale->Preferences.ResolutionY = 1999;
        Stale->Preferences.RenderScale = 77;
        UGameplayStatics::SaveGameToSlot(Stale, Player->BindingsSlot, 0);
        Player->LoadSettings();
        TestTrue(TEXT("A save from another monitor or build falls back"), P.ResolutionX == 0 && P.RenderScale == 100);
        P = Saved->Preferences;
    }
    if (bLive)
    {
        TestEqual(TEXT("Menu cap takes effect immediately"), GEngine->GetMaxFPS(), 120.f);
        TestTrue(TEXT("VSync enabled in engine"), GEngine->GetGameUserSettings()->IsVSyncEnabled());
    }
    Player->SelectMenuSection(APaddlePlayerController::CameraTab);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("Camera reset preserves video"), P.GameFPS, 240);
    TestEqual(TEXT("View reset preserves render scale"), P.RenderScale, 75);
    P.FieldOfView = 94;
    Player->SelectMenuSection(APaddlePlayerController::VideoTab);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("Video reset preserves view"), P.FieldOfView, 94);
    TestTrue(TEXT("Video reset restores defaults"), P.GameFPS == 200 && P.IdleFPS == 60 && !P.bVSync && !P.bShowFPS);
    TestTrue(TEXT("Video reset restores native and 100%"), P.ResolutionX == 0 && P.ResolutionY == 0 && P.RenderScale == 100);
    if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
    {
        TestEqual(TEXT("Video reset reaches the renderer"), Variable->GetFloat(), 100.0f);
    }
    Player->SelectMenuSection(APaddlePlayerController::VideoTab);
    if (FParse::Param(FCommandLine::Get(), TEXT("VideoScreens")))
    {
        // The widget is created by this command. Let Slate lay it out and the
        // deferred camera capture finish before reviewing the Video tab.
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([this, Player]
        {
            TestNotNull(TEXT("Video preview ready"), Player->MenuCapture.Get());
            FScreenshotRequest::RequestScreenshot(TEXT("Video.png"), true, false);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("CameraScreens")))
    {
        for (const int32 CameraRow : {APaddlePlayerController::CameraPresetRow, APaddlePlayerController::DeadZoneRow})
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
            {
                static_cast<FPaddleCameraSettings&>(Player->Preferences) = FPaddleCameraSettings{};
                Player->SelectMenuRow(CameraRow);
                return true;
            }));
            ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
            {
                FScreenshotRequest::RequestScreenshot(CameraRow == APaddlePlayerController::CameraPresetRow
                    ? TEXT("CameraSettings.png") : TEXT("CameraStick.png"), true, false);
                return true;
            }));
            ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
        }
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TapKey(*Player, EKeys::Escape);
        TestTrue(TEXT("Esc backs out to Free Play pause"), Player->IsFreePlayPaused());
        TapKey(*Player, EKeys::Escape);
        TestFalse(TEXT("Menu closed"), Player->IsControlsMenuOpen());
        if (bLive)
        {
            TestEqual(TEXT("Restored gameplay limit"), GEngine->GetMaxFPS(), 200.f);
            Player->OnFocusChanged(false);
            TestEqual(TEXT("Live background limit"), GEngine->GetMaxFPS(), 60.f);
            Player->OnFocusChanged(true);
            TestEqual(TEXT("Live foreground limit"), GEngine->GetMaxFPS(), 200.f);
            TestFalse(TEXT("VSync disabled in engine"), GEngine->GetGameUserSettings()->IsVSyncEnabled());
            AddInfo(FString::Printf(TEXT("Live video restored %.0f FPS after focus change"), GEngine->GetMaxFPS()));
        }
        Player->Preferences.bShowFPS = true;
        return true;
    }));
    if (FParse::Param(FCommandLine::Get(), TEXT("VideoScreens")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([]
        {
            FScreenshotRequest::RequestScreenshot(TEXT("FPS.png"), true, false);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        UGameplayStatics::DeleteGameInSlot(Player->BindingsSlot, 0);
        Player->BindingsSlot = OriginalSlot;
        Player->ModeOverride = OriginalModes;
        Player->Preferences = Original;
        Player->MenuSection = Section;
        Player->SelectedRow = Row;
        Player->bFocused = bFocused;
        Player->ApplyVideo(false);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleOverlayTest, "PaddleLeague.Menu.FreePlayHUD",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleOverlayTest::RunTest(const FString& Parameters)
{
    using FPlayer = APaddlePlayerController;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<FPlayer>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || P->IsHome() || P->IsInDuel()) return false;
    const auto Original = P->Preferences;
    const auto Slot = P->BindingsSlot;
    const int32 Row = P->SelectedRow, Section = P->MenuSection;
    P->BindingsSlot = TEXT("PaddleOverlayTest-") + FGuid::NewGuid().ToString();
    // Exercise both entry points and the save boundary with a private test slot.
    const auto Map = P->GetSelectedMap();
    const auto Venue = P->GetActiveVisualStyle();
    const auto Seed = Game->GetArena()->GetLayoutSeed();
    const auto Park = P->GetParkSettings();
    TapKey(*P,EKeys::Escape);
    TapKey(*P,EKeys::Down);
    TapKey(*P,EKeys::Enter);
    TestTrue(TEXT("Change court keeps Free Play paused"),P->IsPickingCourt() && World->IsPaused());
    P->ChooseCourt(int32(EPaddleMap::Reshuffle));
    P->SetParkStep(2, 8);
    P->ChooseCourt(PaddlePicker::Random);
    TestTrue(TEXT("Random picks different scenery"),P->GetActiveVisualStyle() != Venue);
    TapKey(*P,EKeys::Escape);
    TestTrue(TEXT("Back restores the full court"),P->IsFreePlayPaused() && !P->IsPickingCourt()
        && P->GetSelectedMap() == Map && P->GetActiveVisualStyle() == Venue && P->GetParkSettings() == Park
        && Game->GetArena()->GetLayoutSeed() == Seed && !UGameplayStatics::DoesSaveGameExist(P->BindingsSlot,0));
    const auto CarPose = P->GetPawn()->GetActorTransform();
    const auto BallPose = Game->GetBall()->GetActorTransform();
    TapKey(*P,EKeys::Gamepad_FaceButton_Left);
    const auto Other = Venue == EPaddleVisualStyle::Cove ? EPaddleVisualStyle::Stadium : EPaddleVisualStyle::Cove;
    P->ChooseCourt(PaddlePicker::Scenery + int32(Other));
    TestFalse(TEXT("Scenery alone keeps the layout"),P->CourtResetsPlay());
    TapKey(*P,EKeys::Gamepad_FaceButton_Left);
    TestTrue(TEXT("Resume in place with new scenery"),!World->IsPaused() && P->GetActiveVisualStyle() == Other
        && CarPose.Equals(P->GetPawn()->GetActorTransform()) && BallPose.Equals(Game->GetBall()->GetActorTransform()));
    TapKey(*P,EKeys::Escape);
    TapKey(*P,EKeys::C);
    TapKey(*P,EKeys::Gamepad_RightShoulder);
    TestTrue(TEXT("Different geometry warns about kickoff"),P->CourtResetsPlay());
    TapKey(*P,EKeys::C);
    const auto* SavedCourt = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(P->BindingsSlot,0));
    TestTrue(TEXT("Both choices saved"),SavedCourt && SavedCourt->Preferences.OfflineMap == PaddleMap::Cycle(Map)
        && SavedCourt->Preferences.VisualStyle == int32(Other));
    TapKey(*P,EKeys::Escape);
    TapKey(*P,EKeys::C);
    P->ChooseCourt(int32(Map));
    P->ChooseCourt(PaddlePicker::Scenery + int32(Venue));
    TapKey(*P,EKeys::C);
    P->Preferences.bShowBallControls = false;
    P->Preferences.BoostMeter = EPaddleBoostMeter::RisingSegments;
    using EIndicator = EPaddleBallCamIndicator;
    P->Preferences.BallCamIndicator = EIndicator::Count;
    P->Preferences.Clamp();
    TestTrue(TEXT("Invalid ball cam style falls back to badge"), P->Preferences.BallCamIndicator == EIndicator::SportBadge);
    TapKey(*P,EKeys::Enter);
    TestFalse(TEXT("No duel shortcut during practice"),Game->IsDuel());
    TapKey(*P,EKeys::Gamepad_Special_Right);
    TestTrue(TEXT("Menu pauses with Resume focused"),World->IsPaused() && P->IsFreePlayPaused() && P->GetPauseChoice()==0);
    TapKey(*P,EKeys::Gamepad_DPad_Right);
    TapKey(*P,EKeys::Gamepad_FaceButton_Bottom);
    TestTrue(TEXT("Guide can be pinned"),P->Preferences.bShowBallControls);
    TapKey(*P,EKeys::Down);
    TestEqual(TEXT("Unlimited boost sits under the guide switch"),P->GetPauseChoice(),5);
    const bool bWasUnlimited = P->Preferences.bFreePlayUnlimitedBoost;
    TapKey(*P,EKeys::Enter);
    TestTrue(TEXT("Unlimited boost toggles"),P->Preferences.bFreePlayUnlimitedBoost != bWasUnlimited);
    TapKey(*P,EKeys::Gamepad_FaceButton_Bottom);
    const auto* BoostCar = P->GetPawn<APaddleCar>();
    TestTrue(TEXT("Unlimited boost toggles back, and on fills the meter"),P->Preferences.bFreePlayUnlimitedBoost == bWasUnlimited
        && (!bWasUnlimited || (BoostCar && BoostCar->GetBoostCharge() == APaddleCar::MaxBoost)));
    TapKey(*P,EKeys::Left);
    TapKey(*P,EKeys::Down);
    TapKey(*P,EKeys::Down);
    TapKey(*P,EKeys::Enter);
    TestTrue(TEXT("Settings keeps practice paused"),World->IsPaused() && P->IsControlsMenuOpen() && !P->IsFreePlayPaused());
    TapKey(*P,EKeys::Gamepad_Special_Left);
    TestTrue(TEXT("View cannot launch a duel from Settings"),!P->IsInDuel() && World->IsPaused());
    P->SelectMenuSection(FPlayer::InterfaceTab);
    TestEqual(TEXT("Interface opens on the boost meter"), P->SelectedRow, FPlayer::BoostMeterRow);
    for (const auto Expected : {EPaddleBoostMeter::NumberOnly, EPaddleBoostMeter::SlimBar,
        EPaddleBoostMeter::ArcDial, EPaddleBoostMeter::RisingSegments})
    {
        TapKey(*P,EKeys::Gamepad_DPad_Right);
        TestTrue(TEXT("All four styles cycle"),P->Preferences.BoostMeter==Expected);
    }
    TapKey(*P,EKeys::Left);
    TapKey(*P,EKeys::Down);
    TestEqual(TEXT("Ball cam follows boost meter"), P->SelectedRow, FPlayer::BallCamIndicatorRow);
    TapKey(*P,EKeys::Gamepad_DPad_Left);
    TestTrue(TEXT("Indicator wraps to Off"), P->Preferences.BallCamIndicator == EIndicator::Off);
    TapKey(*P,EKeys::Right);
    TestTrue(TEXT("Indicator wraps to badge"), P->Preferences.BallCamIndicator == EIndicator::SportBadge);
    const int32 BallSlot = 2 * int32(EPaddleControl::BallCam);
    const TArray<FKey> SavedKeys = P->KeyboardBindings;
    P->KeyboardBindings[BallSlot] = EKeys::Invalid;
    P->KeyboardBindings[BallSlot+1] = EKeys::K;
    TestEqual(TEXT("Badge falls back to alternate binding"), P->GetPromptKey(EPaddleControl::BallCam), EKeys::K);
    P->KeyboardBindings[BallSlot] = EKeys::J;
    TestEqual(TEXT("Badge follows rebound key"), P->GetPromptKey(EPaddleControl::BallCam), EKeys::J);
    P->KeyboardBindings = SavedKeys;
    TapKey(*P,EKeys::Gamepad_DPad_Right);
    TestTrue(TEXT("Controller selects focus icon"), P->Preferences.BallCamIndicator == EIndicator::FocusIcon);
    TestEqual(TEXT("Badge follows gamepad input"), P->GetPromptKey(EPaddleControl::BallCam), P->GetBinding(EPaddleControl::BallCam));
    P->Preferences.bShowBallControls = false;
    P->Preferences.BoostMeter = EPaddleBoostMeter::Count;
    P->Preferences.BallCamIndicator = EIndicator::Off;
    P->LoadSettings();
    TestTrue(TEXT("Pin and meter persist"),P->Preferences.bShowBallControls && P->Preferences.BoostMeter==EPaddleBoostMeter::ArcDial);
    TestTrue(TEXT("Focus icon persists"), P->Preferences.BallCamIndicator == EIndicator::FocusIcon);
    P->SelectMenuRow(FPlayer::FlipStatusRow);
    TapKey(*P,EKeys::Right);
    TestTrue(TEXT("Flip cues toggle separately"), !P->Preferences.bFlipStatus && P->Preferences.bResetNotice);
    TapKey(*P,EKeys::Down);
    TapKey(*P,EKeys::Right);
    P->Preferences.bResetNotice = P->Preferences.bFlipStatus = true;
    P->LoadSettings();
    TestTrue(TEXT("Both flip choices persist"), !P->Preferences.bFlipStatus && !P->Preferences.bResetNotice);
    for (int32 I = FPlayer::TeamBoostRow; I <= FPlayer::KickoffRoleRow; ++I)
    {
        TapKey(*P,EKeys::Down);
        TestEqual(TEXT("Team setting navigation"),P->GetSelectedRow(),I);
        TapKey(*P,EKeys::Right);
        if (I == FPlayer::TeamBoostRow)
            TestTrue(TEXT("Independent team settings"), !P->Preferences.bTeamBoost && P->Preferences.bTeamDirection);
    }
    P->Preferences.bTeamBoost = P->Preferences.bTeamDirection = true;
    P->Preferences.bTeamRespawn = P->Preferences.bKickoffRole = true;
    P->LoadSettings();
    TestTrue(TEXT("Team settings persist"), !P->Preferences.bTeamBoost && !P->Preferences.bTeamDirection &&
        !P->Preferences.bTeamRespawn && !P->Preferences.bKickoffRole);
    P->ActivateMenuRow(FPlayer::ControlCount);
    TestTrue(TEXT("Restore team settings"), P->Preferences.bTeamBoost && P->Preferences.bTeamDirection &&
        P->Preferences.bTeamRespawn && P->Preferences.bKickoffRole);
    TestTrue(TEXT("Restore flip indicators"), P->Preferences.bFlipStatus && P->Preferences.bResetNotice);
    TestTrue(TEXT("Video defaults reset both HUD styles and keep the guide pinned"), P->Preferences.bShowBallControls
        && P->Preferences.BoostMeter == EPaddleBoostMeter::RisingSegments && P->Preferences.BallCamIndicator == EIndicator::SportBadge);
    TapKey(*P,EKeys::Escape);
    TestTrue(TEXT("Back returns to paused practice"),World->IsPaused() && P->IsFreePlayPaused());
    TapKey(*P,EKeys::Gamepad_FaceButton_Right);
    TestFalse(TEXT("Back resumes"),World->IsPaused() || P->IsControlsMenuOpen());
    UGameplayStatics::DeleteGameInSlot(P->BindingsSlot,0);
    P->BindingsSlot = Slot;
    P->Preferences = Original;
    P->SelectedRow = Row;
    P->MenuSection = Section;
    P->ApplyVideo(false);
    if (FParse::Param(FCommandLine::Get(),TEXT("ControlScreens")))
    {
        const auto* Car = CastChecked<APaddleCar>(P->GetPawn());
        const bool bTracking = Car->IsBallCameraActive();
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frame=0, Stage=0]() mutable
        {
            const TCHAR* Names[] = {TEXT("Slim"),TEXT("Dial"),TEXT("Segments"),TEXT("Number"),
                TEXT("Guide"),TEXT("PausePad"),TEXT("PauseKeyboard"),TEXT("MeterPreview"),
                TEXT("BallCamPreview"),TEXT("BallCamBadge"),TEXT("BallCamFocus"),TEXT("BallCamOff")};
            if (Frame==0)
            {
                if (Stage < 4) P->Preferences.BoostMeter = EPaddleBoostMeter(Stage);
                if (Stage == 4) P->Preferences.bShowBallControls = true;
                if (Stage == 5) TapKey(*P,EKeys::Gamepad_Special_Right);
                if (Stage == 6)
                {
                    if (!TestTrue(TEXT("Pause widget"),P->ControlsMenu.IsValid())) return true;
                    auto& Slate = FSlateApplication::Get();
                    const auto Window = Slate.FindWidgetWindow(P->ControlsMenu.ToSharedRef());
                    if (!TestTrue(TEXT("Pause window"),Window.IsValid())) return true;
                    const auto& G = P->ControlsMenu->GetCachedGeometry();
                    const FVector2D Size(G.GetLocalSize());
                    const double Scale = FMath::Min(Size.X/1280.,Size.Y/720.);
                    const FVector2D Point = G.LocalToAbsolute(Size*.5 + FVector2D(210-640,407-360)*Scale);
                    const auto Path = Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()});
                    const TSet<FKey> Held = {EKeys::LeftMouseButton};
                    const TSet<FKey> Released;
                    Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,Point,Point-FVector2D(1.,0.),Released,EKeys::Invalid,0,{}),false);
                    TestEqual(TEXT("Hover focuses Settings"),P->GetPauseChoice(),2);
                    Slate.RoutePointerDownEvent(Path,FPointerEvent(0,Point,Point,Held,EKeys::LeftMouseButton,0,{}));
                    Slate.RoutePointerUpEvent(Path,FPointerEvent(0,Point,Point,Released,EKeys::LeftMouseButton,0,{}));
                    TestTrue(TEXT("Click opens Settings"),P->IsControlsMenuOpen() && !P->IsFreePlayPaused());
                    TapKey(*P,EKeys::Escape);
                }
                if (Stage == 7)
                {
                    TapKey(*P,EKeys::Enter);
                    P->SelectMenuRow(FPlayer::BoostMeterRow);
                    P->Preferences.BoostMeter = EPaddleBoostMeter::ArcDial;
                }
                if (Stage == 8)
                {
                    P->SelectMenuRow(FPlayer::BallCamIndicatorRow);
                    P->Preferences.BallCamIndicator = EIndicator::SportBadge;
                }
                if (Stage == 9)
                {
                    TapKey(*P,EKeys::Escape);
                    TapKey(*P,EKeys::Escape);
                    P->Preferences.bHoldBallCam = false;
                    P->Preferences.bShowBallControls = false;
                    if (!bTracking) TapKey(*P,P->GetPromptKey(EPaddleControl::BallCam));
                }
                if (Stage == 10) P->Preferences.BallCamIndicator = EIndicator::FocusIcon;
                if (Stage == 11) P->Preferences.BallCamIndicator = EIndicator::Off;
            }
            if (++Frame == 42)
            {
                if (Stage >= 9) TestTrue(TEXT("Capturing with ball cam active"),Car->IsBallCameraActive());
                FScreenshotRequest::RequestScreenshot(FString(Names[Stage])+TEXT(".png"),true,false);
            }
            if (Frame < 48) return false;
            Frame = 0;
            if (++Stage < UE_ARRAY_COUNT(Names)) return false;
            if (!bTracking) TapKey(*P,P->GetPromptKey(EPaddleControl::BallCam));
            P->Preferences = Original;
            P->SelectedRow = Row;
            P->MenuSection = Section;
            return true;
        }));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleParkLayoutTest, "PaddleLeague.Reshuffle.Layouts",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleParkLayoutTest::RunTest(const FString& Parameters)
{
    using namespace PaddleReshuffle;
    const auto Pads = PaddleCourtGeometry::BoostPadLayout();
    for (int32 Scenario = 0; Scenario < 5; ++Scenario)
    {
        FPaddleParkSettings Settings;
        if (Scenario == 1) { Settings.Size = 130; Settings.Count = 14; }
        if (Scenario == 2) { Settings.Size = 50; Settings.Count = 2; }
        if (Scenario == 3) Settings.Randomness = 50;
        if (Scenario == 4) Settings.Randomness = 100;
        TMap<int32, int32> Counts;
        int32 LargeParks = 0;
        for (uint32 Seed = 0; Seed < 512; ++Seed)
        {
            const auto Pieces = Generate(Seed, Settings);
            const auto Next = Generate(Seed + 1, Settings);
            const auto Replay = Generate(Seed, Settings);
            ++Counts.FindOrAdd(Pieces.Num());
            if (Settings.Randomness == 100)
            {
                double Total = 0., Smallest = 2.;
                for (const auto& Piece : Pieces)
                {
                    Total += Piece.Scale;
                    Smallest = FMath::Min(Smallest, Piece.Scale);
                }
                if (!TestTrue(TEXT("Random parks are never small and sparse"),
                    Pieces.Num() >= 6 && (Pieces.Num() > 6 || Smallest >= .8))) return false;
                LargeParks += Total / FMath::Max(1, Pieces.Num()) >= 1.1;
            }
            if (!TestTrue(TEXT("Valid count"), Pieces.Num() >= 2 && Pieces.Num() <= 14 && Pieces.Num() % 2 == 0 &&
                (Settings.Randomness || Pieces.Num() == Settings.Count))) return false;
            bool bChanged = Pieces.Num() != Next.Num();
            for (int32 I = 0; I < Pieces.Num(); ++I)
            {
                const auto& Piece = Pieces[I];
                const FVector2D P = Piece.Center;
                const auto& Twin = Pieces[I ^ 1];
                if (Next.IsValidIndex(I) && P != Next[I].Center) bChanged = true;
                const double R = Radius * Piece.Scale;
                bool bSafe = Twin.Center == -P && Piece.Shape == Twin.Shape && Piece.Height == Twin.Height &&
                    Piece.Scale == Twin.Scale && Piece.Scale >= .5 && Piece.Scale <= 1.3 &&
                    (Settings.Randomness || Piece.Scale == Settings.Size / 100.) &&
                    P == Replay[I].Center && Piece.Shape == Replay[I].Shape && Piece.Height == Replay[I].Height;
                for (int32 J = 0; J < I; ++J)
                    bSafe &= FVector2D::Distance(P, Pieces[J].Center) > R + Radius * Pieces[J].Scale + 200.;
                for (const auto& Pad : Pads)
                    bSafe &= FVector2D::Distance(P, Pad.Position) > R + (Pad.bLarge ? 208. : 144.);
                for (int32 J = 0; J < APaddleGameMode::KickoffCount; ++J)
                {
                    const auto Start = APaddleGameMode::KickoffPlacement(J, false).GetLocation();
                    bSafe &= FMath::PointDistToSegment(FVector(P,0), Start, FVector::ZeroVector) > R + 160.;
                }
                for (int32 J = 0; J < APaddleGameMode::RespawnCount; ++J)
                    bSafe &= FVector::Dist2D(FVector(P,0), APaddleGameMode::RespawnPlacement(J, false).GetLocation()) > R + 160.;
                if (!bSafe)
                {
                    AddError(FString::Printf(TEXT("Unsafe piece %d on seed %u scenario %d at %s"), I, Seed, Scenario, *P.ToString()));
                    return false;
                }
            }
            if (!TestTrue(TEXT("Next seed moves the park"), bChanged)) return false;
        }
        if (Settings.Randomness == 100)
        {
            // Six to fourteen obstacles, mostly eight or ten, with occasional dense or large parks.
            const int32 Medium = Counts.FindRef(8) + Counts.FindRef(10), Dense = Counts.FindRef(14);
            AddInfo(FString::Printf(TEXT("Random parks: 6=%d 8=%d 10=%d 12=%d 14=%d, large %d of 512"),
                Counts.FindRef(6), Counts.FindRef(8), Counts.FindRef(10), Counts.FindRef(12), Dense, LargeParks));
            TestEqual(TEXT("All five random counts roll"), Counts.Num(), 5);
            TestTrue(TEXT("Medium parks are the most common"), Medium > 512 / 2);
            TestTrue(TEXT("Dense parks stay occasional"), Dense > 512 / 25 && Dense < 512 / 6);
            TestTrue(TEXT("Some parks lean large"), LargeParks > 512 / 20 && LargeParks < 512 * 3 / 10);
        }
    }
    return true;
}

// Map tests exercise the real Apply and Play actions without replacing a player's profile.
void CommitPracticeCourt(APaddlePlayerController& Player, int32 Choice)
{
    TGuardValue<FString> Slot(Player.BindingsSlot,TEXT("CourtTest-") + FGuid::NewGuid().ToString());
    const auto Original = Player.Preferences;
    Player.ChooseCourt(Choice);
    Player.Preferences = Original;
    UGameplayStatics::DeleteGameInSlot(Player.BindingsSlot,0);
}

static void SelectPracticeMap(APaddlePlayerController& Player, EPaddleMap Wanted)
{
    Player.ChooseHome(APaddlePlayerController::MapRow);
    Player.ChooseCourt(int32(Wanted));
    CommitPracticeCourt(Player,PaddlePicker::Apply);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBotInputsTest, "PaddleLeague.Duel.BotInputs",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBotInputsTest::RunTest(const FString& Parameters)
{
    using L = EPaddleBotLevel;
    FPaddlePreferences Old;
    TestTrue(TEXT("Old saves keep the original bot"), Old.BotLevel == L::Amateur);
    Old.BotLevel = L::Count;
    Old.Clamp();
    TestTrue(TEXT("Invalid level falls back to Amateur"), Old.BotLevel == L::Amateur);
    int32 Previous = MAX_int32;
    for (L Level : {L::Rookie,L::Amateur,L::Pro,L::AllStar})
    {
        FPaddleBotView View;
        View.bDriving = true;
        View.Level = Level;
        View.Position = {2200,0,38};
        View.Forward = {-1,0,0};
        View.Right = {0,-1,0};
        View.BallCenter = {0,0,APaddleBall::Radius};
        View.Boost = 6;
        FPaddleBot Driver;
        Driver.Drive(View,false,PaddlePhysics::StepSeconds);
        TestTrue(TEXT("Skilled drivers save the reserve and Rookie stays off boost"),Driver.bBoost == (Level==L::Amateur));
        View.BallCenter.Y = 1800;
        int32 Delay = 0;
        while (FMath::Abs(Driver.Steering)<.1 && Delay<60)
        {
            Driver.Drive(View,false,PaddlePhysics::StepSeconds);
            ++Delay;
        }
        TestTrue(TEXT("Each level reacts sooner to a change of lane"), Delay < Previous && Delay < 60);
        Previous = Delay;

        View.Position = {2300,3000,38};
        View.BallCenter = {0,3800,APaddleBall::Radius};
        View.BallVelocity = {0,2900,0};
        Driver = {};
        Driver.Drive(View,false,PaddlePhysics::StepSeconds);
        TestTrue(TEXT("Pro and All-Star cut inside for the rebound"),(Driver.Steering > 0) == (Level >= L::Pro));

        View.Position = {2000,0,38};
        View.BallCenter = {0,0,APaddleBall::Radius};
        View.BallVelocity = {1000,0,0};
        Driver = {};
        Driver.Drive(View,false,PaddlePhysics::StepSeconds);
        TestTrue(TEXT("Skilled defenders spend the reserve to save"),Driver.bBoost == (Level!=L::Rookie));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBotWallTest, "PaddleLeague.Duel.BotTrappedBall",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBotWallTest::RunTest(const FString& Parameters)
{
    using L = EPaddleBotLevel;
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || Game->IsLan() || !Game->GetBall() || !P->GetPawn<APaddleCar>()) return false;
    const auto Map = P->GetSelectedMap();
    auto* Ball = Game->GetBall();
    P->ShowHome();
    SelectPracticeMap(*P, EPaddleMap::Standard);
    P->ChooseHome(APaddlePlayerController::DuelRow);

    // A ball parked against a wall, a post or a corner, where the bot starts and how long it may take.
    // The bot attacks -X. The ball rolls off the curved bank, so each case is a slow-moving ball. Add
    // -BotTrace to log the bot every eighth of a second while tuning.
    struct FTrap { const TCHAR* Name; FVector Ball; FVector Car; double Yaw; double Budget; };
    constexpr double R = APaddleBall::Radius;
    constexpr double HL = APaddleArena::HalfLength, HW = APaddleArena::HalfWidth;
    constexpr double Post = APaddleArena::GoalHalfWidth;
    constexpr double Diagonal = HL + HW - APaddleArena::CornerCut - R * 1.41421356 - 20.;
    const TArray<FTrap> Traps = {
        {TEXT("side wall ahead"), {-500., HW-R-10., R}, {1800., 0., 0.}, 180., 5.2},
        {TEXT("side wall behind"), {600., HW-R-10., R}, {-900., HW-700., 0.}, 180., 6.5},
        {TEXT("beside the far post"), {-HL+R+10., Post+R+40., R}, {-2600., 0., 0.}, 180., 3.2},
        {TEXT("beside the own post"), {HL-R-10., -(Post+R+40.), R}, {2000., 0., 0.}, 180., 4.7},
        {TEXT("far corner"), {-(HL-650.), Diagonal-(HL-650.), R}, {-2200., 900., 0.}, 180., 5.4},
        {TEXT("own corner"), {HL-650., -(Diagonal-(HL-650.)), R}, {2200., -600., 0.}, 180., 5.2},
    };
    const TArray<L> Levels = {L::Amateur, L::AllStar};
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Stage=-1,Frames=0,Since=0.,Close=false,Misses=0]() mutable
    {
        const double Now = World->GetTimeSeconds();
        auto* Bot = Game->GetBot();
        if (++Frames > 40000)
        {
            AddError(TEXT("Trapped ball walkthrough timed out"));
            Stage = Traps.Num() * Levels.Num();
        }
        if (Stage == -1)
        {
            if (!Bot || Game->GetPhase()!=EDuelPhase::Playing) return false;
            Stage = 0;
        }
        else if (Stage < Traps.Num() * Levels.Num())
        {
            const auto& Trap = Traps[Stage % Traps.Num()];
            if (FParse::Param(FCommandLine::Get(),TEXT("BotTrace")) && Frames % 15 == 0)
                AddInfo(FString::Printf(TEXT("  %s t=%.2f pos %s vel %.0f up %.2f yaw %.0f"),Trap.Name,Now-Since,
                    *Bot->GetActorLocation().ToCompactString(),Bot->GetVelocity().Size2D(),Bot->GetActorUpVector().Z,Bot->GetActorRotation().Yaw) + TEXT(" ") + Bot->Driver.Describe() + FString::Printf(TEXT(" ball (%.0f,%.0f)"),Ball->GetActorLocation().X,Ball->GetActorLocation().Y));
            const bool Hit = Ball->GetLastCarHitTime() >= Since;
            // A pass within 3.5 m that ends 6.5 m away without a touch counts as a miss.
            const double Gap = FVector::Dist2D(Bot->GetActorLocation(),Ball->GetActorLocation());
            if (Gap < 350.) Close = true;
            else if (Close && Gap > 650. && !Hit) { Close = false; ++Misses; }
            if (!Hit && Now - Since < Trap.Budget + 1.) return false;
            AddInfo(FString::Printf(TEXT("%s bot, ball %s: %s"), PaddleBotName(Levels[Stage / Traps.Num()]), Trap.Name,
                Hit ? *FString::Printf(TEXT("touched after %.2f s, %d misses"), Ball->GetLastCarHitTime() - Since, Misses) : TEXT("no touch")));
            TestTrue(FString::Printf(TEXT("%s bot reaches a ball %s within %.1f s and at most one miss"),
                PaddleBotName(Levels[Stage / Traps.Num()]),Trap.Name,Trap.Budget),
                Hit && Ball->GetLastCarHitTime() - Since <= Trap.Budget && Misses <= 1);
            Close = false;
            Misses = 0;
            ++Stage;
        }
        if (Stage >= Traps.Num() * Levels.Num())
        {
            P->ShowHome();
            SelectPracticeMap(*P,Map);
            P->ChooseHome(0);
            return true;
        }
        if (Game->GetPhase() != EDuelPhase::Playing && Game->GetPhase() != EDuelPhase::Kickoff) return false;
        const auto& Trap = Traps[Stage % Traps.Num()];
        Bot->BotLevel = Levels[Stage / Traps.Num()];
        Bot->ResetTo(APaddleCar::PlacementFor({Trap.Car.X,Trap.Car.Y,APaddleCar::RestMassHeight},Trap.Yaw));
        P->GetPawn<APaddleCar>()->ResetTo(APaddleCar::PlacementFor({0.,-3600.,APaddleCar::RestMassHeight},0));
        Ball->ResetTo({Trap.Ball.X,Trap.Ball.Y,R+1.});
        Since = Now;
        return false;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.3));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBotLevelTest, "PaddleLeague.Duel.BotLevels",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBotLevelTest::RunTest(const FString& Parameters)
{
    using L = EPaddleBotLevel;
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || Game->IsLan() || !Game->GetBall() || !P->GetPawn<APaddleCar>()) return false;
    const auto Original = P->Preferences;
    const auto Map = P->GetSelectedMap();
    auto* Ball = Game->GetBall();
    P->ShowHome();
    SelectPracticeMap(*P, EPaddleMap::RaisedGoals);
    {
        TGuardValue<FString> Slot(P->BindingsSlot,TEXT("BotTest-") + FGuid::NewGuid().ToString());
        P->Preferences.BotLevel = L::Amateur;
        P->HighlightHome(APaddlePlayerController::DuelRow);
        TapKey(*P, EKeys::Left);
        TestTrue(TEXT("Left from Amateur picks Rookie"), P->Preferences.BotLevel == L::Rookie);
        TapKey(*P, EKeys::Gamepad_DPad_Left);
        TestTrue(TEXT("D-pad wraps to All-Star"), P->Preferences.BotLevel == L::AllStar);
        TapKey(*P, EKeys::Right);
        TestTrue(TEXT("Right wraps to Rookie"), P->Preferences.BotLevel == L::Rookie);
        TapKey(*P, EKeys::Left);
        const auto* Saved = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(P->BindingsSlot,0));
        TestTrue(TEXT("Saved selected level"), Saved && Saved->Preferences.BotLevel == L::AllStar);
        UGameplayStatics::DeleteGameInSlot(P->BindingsSlot,0);
    }
    const bool Screens = FParse::Param(FCommandLine::Get(),TEXT("ControlScreens"));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Stage=0,Frames=0,Since=0.,Flipped=false,Peak=0.]() mutable
    {
        const double Now = World->GetTimeSeconds();
        const double Age = Now-Since;
        auto* Bot = Game->GetBot();
        if (++Frames > 6000)
        {
            AddError(TEXT("Bot level walkthrough timed out"));
            Stage = 5;
        }
        if (Stage == 0)
        {
            if (Screens && Frames==8) FScreenshotRequest::RequestScreenshot(TEXT("BotLevel.png"),true,false);
            if (Frames < 15) return false;
            TapKey(*P,EKeys::Enter);
            Stage = 1;
            return false;
        }
        if (Stage == 1)
        {
            if (!Bot || Game->GetPhase()!=EDuelPhase::Playing) return false;
            TestTrue(TEXT("Selected level reaches the rival"), Bot->BotLevel == L::AllStar);
            P->GetPawn<APaddleCar>()->ResetTo(APaddleCar::PlacementFor({-3200,2400,APaddleCar::RestMassHeight},0));
            Stage = 2;
        }
        else if (Stage < 5)
        {
            Flipped |= Bot->HasFlipped();
            Peak = FMath::Max(Peak,Bot->GetActorLocation().Z);
            const bool Hit = Ball->GetLastCarHitTime() >= Since;
            if (!Hit && Age < 1.65) return false;
            AddInfo(FString::Printf(TEXT("Bot sequence %d at %.2f s, peak %.0f cm, ball %.0f cm, exit X %.0f"),
                Stage,Age,Peak,Ball->GetActorLocation().Z,Ball->GetLastHitVelocity().X));
            if (Stage==2) TestTrue(TEXT("Flips into a ground strike"),Flipped && Hit && Ball->GetLastHitVelocity().X < 0);
            else TestTrue(TEXT("Airborne contact above 3 m"), Hit && Peak > 200 && Ball->GetActorLocation().Z > 300 &&
                Ball->GetLastHitVelocity().X < 0);
            ++Stage;
        }
        if (Stage==5)
        {
            P->ShowHome();
            P->Preferences = Original;
            SelectPracticeMap(*P,Map);
            P->ChooseHome(0);
            return true;
        }
        Since = Now;
        Peak = 0.;
        // Run toward the blue goal, then attack a lob and defend an incoming shot at the other end.
        const double X = Stage == 4 ? 4000. : -1500.;
        Bot->ResetTo(APaddleCar::PlacementFor({X,0,APaddleCar::RestMassHeight},180));
        Bot->Launch({-1300,0,0});
        if (Stage==2) Ball->ResetTo({X-1100,0,APaddleBall::Radius+1.});
        else
        {
            Ball->ResetTo({X-(Stage==4 ? 2050. : 1470.),0,720.});
            Ball->Launch({Stage==4 ? 700. : 0.,0,130.});
        }
        return false;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.3));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleChallengeTest, "PaddleLeague.Practice.Challenges",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleChallengeTest::RunTest(const FString& Parameters)
{
    using D = EPaddleDrill;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = P ? P->GetPawn<APaddleCar>() : nullptr;
    if (!Car || !Game || !Game->GetBall() || Game->IsLan()) return false;
    const auto Original = P->GetSelectedMap();
    const int32 Goals = Game->GetGoalsScored();
    const auto Slot = TEXT("TrainingTest-") + FGuid::NewGuid().ToString();
    const bool Screens = FParse::Param(FCommandLine::Get(),TEXT("ControlScreens"));
    P->ShowHome();
    SelectPracticeMap(*P,EPaddleMap::Reshuffle);
    auto Seed = Game->GetArena()->GetLayoutSeed();
    P->ChooseHome(APaddlePlayerController::ChallengesRow);
    TapKey(*P,EKeys::C);
    TestFalse(TEXT("Court picker stays closed in challenges"),P->IsPickingCourt());
    TestTrue(TEXT("Drill picker hides park settings"),P->IsChallengeMenu() && !P->ShowParkSettings());
    // Exercise a real save and reload without ever writing a player's records.
    Game->Challenges.LoadRecords(Slot);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Stage=0,Frame=0,Start=0.,Index=0,Jump=false,
        Next=.0,Press=false]() mutable
    {
        auto& Run = Game->Challenges;
        const double Now = World->GetTimeSeconds();
        const double Age = Now - Start;
        const auto Go = [&](int32 Step) { Stage=Step; Frame=0; Start=Now; Jump=Press=false; Next=0.; };
        const auto Capture = [&](const TCHAR* Name) { if (Screens) FScreenshotRequest::RequestScreenshot(Name,true,false); };
        const auto Key = [&](EPaddleControl C, EInputEvent E) { SendKey(*P,P->GetPromptKey(C),E); };
        using C = EPaddleControl;
        ++Frame;
        if (Frame > 5000 || (Stage != 0 && Age > 15.))
        {
            AddError(FString::Printf(TEXT("Drill %d timed out during stage %d"),Index,Stage));
            P->ShowHome();
            Go(5);
        }
        switch (Stage)
        {
        case 0:
            if (Frame==6) Capture(TEXT("DrillPicker.png"));
            if (Frame<12) break;
            TapKey(*P,EKeys::Enter);
            Go(1);
            break;
        case 1:
            if (P->IsHome() || Age < .35) break;
            if ((Run.Active==D::Carry || Run.Active==D::Flick) && Age < 5.) break;
            TestTrue(TEXT("Standard and ready until input"),P->GetSelectedMap()==EPaddleMap::Standard &&
                Run.Active==D(Index) && !Run.Finished && Run.Remaining==12.);
            TapKey(*P,EKeys::Four);
            TestTrue(TEXT("Ball launch shortcut blocked"), Game->GetBall()->GetVelocity().Z < 50);
            if (Index==0) Capture(TEXT("DrillShot.png"));
            Key(C::Accelerate,IE_Pressed);
            if (Run.Active==D::Aerial || Run.Active==D::Save) Key(C::Boost,IE_Pressed);
            Go(2);
            break;
        case 2:
            if (Run.Finished)
            {
                AddInfo(FString::Printf(TEXT("Drill %d score %d"),Index,Run.Score));
                TestTrue(TEXT("Paused on completion"),P->IsFreePlayPaused());
                if (Index <= int32(D::Flick))
                    TestTrue(TEXT("Scored from scripted inputs"), Run.Score>0 && Run.NewBest && !Run.SaveFailed);
                else
                    TestTrue(TEXT("Driving straight cannot earn an advanced trick"), !Run.Score && !Run.Best(Run.Active));
                TestEqual(TEXT("Only a completed drill offers 1v1"), P->OffersDrillMatch(), Run.Score > 0);
                Go(3);
                break;
            }
            if (Age >= Next && Age < 3.5 && FParse::Param(FCommandLine::Get(),TEXT("DrillTrace")))
            {
                AddInfo(FString::Printf(TEXT("Drill %d %.2f car %s ball %s velocity %s"),Index,Age,*Car->GetActorLocation().ToCompactString(),
                    *Game->GetBall()->GetActorLocation().ToCompactString(),*Game->GetBall()->GetVelocity().ToCompactString()));
                Next=Age+.1;
            }
            if (Run.Active==D::Aerial && Age>.58 && !Jump)
            {
                Key(C::Accelerate,IE_Released);
                Key(C::Jump,IE_Pressed);
                Jump=true;
            }
            if (Run.Active==D::Flick && Age>.10 && !Jump)
            {
                TapKey(*P,P->GetPromptKey(C::Jump));
                Jump=true;
            }
            if (Run.Active==D::Flick && Age>.16 && !Press)
            {
                TapKey(*P,P->GetPromptKey(C::Jump));
                Press=true;
            }
            break;
        case 3:
            if (Frame==20 && Index==0) Capture(TEXT("DrillResult.png"));
            if (Frame<26) break;
            if (Index==0)
            {
                FPaddleChallenges Reload;
                Reload.LoadRecords(Slot);
                TestEqual(TEXT("Personal best survives reload"),Reload.Best(D::Shot),Run.Score);
                P->ChoosePause(0);
                TestTrue(TEXT("Retry resets the attempt"),!Run.Finished && !Run.Score && Run.Best(D::Shot)>0);
                TapKey(*P,EKeys::Escape);
                P->ChoosePause(2);
                TestTrue(TEXT("Restored park and picker"),P->IsChallengeMenu() && P->GetSelectedMap()==EPaddleMap::Reshuffle &&
                    Seed==Game->GetArena()->GetLayoutSeed());
                P->ChooseHome(1);
            }
            else if (Index==int32(D::None)-1)
            {
                P->ChoosePause(2);
                Go(4);
                break;
            }
            else P->ChoosePause(3);
            ++Index;
            Go(1);
            break;
        case 4:
            if (Frame==6) Capture(TEXT("DrillRecords.png"));
            if (Frame<12) break;
            Go(5);
            break;
        case 5:
            TestEqual(TEXT("Free Play goals unaffected"), Game->GetGoalsScored(),Goals);
            if (P->IsChallengeMenu()) TapKey(*P,EKeys::Escape);
            TestFalse(TEXT("Back closes picker"),P->IsChallengeMenu());
            UGameplayStatics::DeleteGameInSlot(Slot,0);
            SelectPracticeMap(*P,Original);
            P->ChooseHome(0);
            return true;
        }
        return false;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleDrillPreviewTest, "PaddleLeague.Practice.DrillPreviews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleDrillPreviewTest::RunTest(const FString& Parameters)
{
    using D = EPaddleDrill;
    using M = EPaddleDrillMoment;
    namespace Preview = PaddleDrillPreview;
    constexpr float Radius = Preview::BallRadius;
    for (int32 I = 0; I < int32(D::None); ++I)
    {
        const auto Id = D(I);
        const TCHAR* Name = FPaddleDrill::Get(Id).Name;
        // Walk the loop in small steps: nothing sinks into the floor, teleports or passes through the car.
        float Sink = 0, Jump = 0, Spin = 0, Overlap = 0, Outside = 0;
        bool Captions = true;
        auto Last = Preview::PoseAt(Id,0);
        for (int32 Step = 0; Step <= 480; ++Step)
        {
            const auto Pose = Preview::PoseAt(Id,Step/480.f);
            Sink = FMath::Max(Sink,FMath::Max(Preview::CarBottom(Pose),Pose.Ball.Y+Radius)-Preview::Floor);
            Jump = FMath::Max(Jump,FMath::Max((Pose.Car-Last.Car).Size(),(Pose.Ball-Last.Ball).Size()));
            Spin = FMath::Max(Spin,FMath::Abs(FMath::FindDeltaAngleDegrees(Last.Angle,Pose.Angle)));
            Overlap = FMath::Max(Overlap,Radius-Preview::CarDistance(Pose,Pose.Ball));
            Outside = FMath::Max(Outside,FMath::Max(FMath::Max(Radius-Pose.Ball.X,Pose.Ball.X+Radius-436.f),Radius-Pose.Ball.Y));
            Captions &= *Pose.Caption != 0;
            Last = Pose;
        }
        TestTrue(FString::Printf(TEXT("%s stays above the floor (%.1f)"),Name,Sink),Sink <= .5f);
        TestTrue(FString::Printf(TEXT("%s moves smoothly (%.1f, %.1f deg)"),Name,Jump,Spin),Jump <= 6.f && Spin <= 10.f);
        TestTrue(FString::Printf(TEXT("%s never pushes the ball into the car (%.1f)"),Name,Overlap),Overlap <= 1.5f);
        TestTrue(FString::Printf(TEXT("%s keeps the ball on the stage (%.1f)"),Name,Outside),Outside <= 0.f);
        TestTrue(FString::Printf(TEXT("%s names every step"),Name),Captions);

        for (const auto& Moment : Preview::Moments(Id))
        {
            const auto Pose = Preview::PoseAt(Id,Moment.Time);
            const float Flash = (Moment.At-Pose.Ball).Size();
            if (Moment.Kind == M::Touch)
                TestTrue(FString::Printf(TEXT("%s touch at %.2f meets the ball (car %.1f, flash %.1f)"),Name,Moment.Time,
                    Preview::CarDistance(Pose,Pose.Ball),Flash),
                    FMath::Abs(Preview::CarDistance(Pose,Pose.Ball)-Radius) <= 1.5f && FMath::Abs(Flash-Radius) <= 1.5f);
            else if (Moment.Kind == M::Bounce || Moment.Kind == M::Goal)
                TestTrue(FString::Printf(TEXT("%s flash at %.2f sits on the ball"),Name,Moment.Time),Flash <= Radius+1.f);
            else
                TestTrue(FString::Printf(TEXT("%s takeoff leaves the floor"),Name),
                    Preview::CarBottom(Preview::PoseAt(Id,Moment.Time+.04f)) < Preview::Floor-1.f);
        }
    }

    const auto At = [](D Id, float T) { return Preview::PoseAt(Id,T); };
    const auto TouchTime = [](D Id, int32 Index = 0)
    {
        int32 Seen = 0;
        for (const auto& Moment : Preview::Moments(Id))
            if (Moment.Kind == M::Touch && Seen++ == Index) return Moment.Time;
        return -1.f;
    };
    for (const D Id : {D::Shot,D::DoubleTouch})
        TestTrue(FString::Printf(TEXT("%s ends in the goal"),FPaddleDrill::Get(Id).Name),
            At(Id,1).Ball.X >= 395.f && At(Id,1).Ball.Y >= 87.f);
    const auto Threat = Preview::Threat(D::Save);
    TestTrue(TEXT("Goalkeeper shows the shot heading for the blue goal"),Threat.Num() > 2 && Threat.Last().X < 30.f);
    TestTrue(TEXT("Goalkeeper clears the ball upfield"),At(D::Save,1).Ball.X > 350.f);
    TestTrue(TEXT("Aerial touches the ball above the 2 m line"),At(D::Aerial,TouchTime(D::Aerial)).Ball.Y < 92.f);
    TestTrue(TEXT("Aerial boosts after the jump"),!At(D::Aerial,.2f).Boost && At(D::Aerial,.4f).Boost);
    TestTrue(TEXT("Wall Ride touches the ball on the wall"),At(D::Wall,TouchTime(D::Wall)).Angle == -90.f);
    TestTrue(TEXT("Wall Ride follows the curve"),At(D::Wall,.63f).Angle < -5.f && At(D::Wall,.63f).Angle > -85.f);
    bool Carried = true;
    for (int32 Step = 0; Step <= 100; ++Step)
        Carried &= FMath::IsNearlyEqual(Preview::CarDistance(At(D::Carry,Step/100.f),At(D::Carry,Step/100.f).Ball),Radius,.5f);
    TestTrue(TEXT("Roof Carry keeps the ball on the roof"),Carried);
    const float Release = TouchTime(D::Flick);
    TestTrue(TEXT("Flick carries the ball until the flip fires it away"),
        FMath::IsNearlyEqual(Preview::CarDistance(At(D::Flick,.3f),At(D::Flick,.3f).Ball),Radius,.5f)
        && At(D::Flick,Release+.1f).Angle > 90.f && At(D::Flick,.9f).Ball.Y < 70.f);
    TestTrue(TEXT("Double Touch hits twice around a backboard bounce"),TouchTime(D::DoubleTouch,1) > TouchTime(D::DoubleTouch,0)
        && Preview::Moments(D::DoubleTouch).Num() == 4);
    const float Reset = TouchTime(D::Reset);
    TestTrue(TEXT("Flip Reset spends the flip, touches wheels first and earns it back"),
        At(D::Reset,0).FlipReady && !At(D::Reset,Reset-.01f).FlipReady && At(D::Reset,Reset).FlipReady
        && At(D::Reset,Reset).Roll == 1.f && At(D::Reset,Reset).Ball.Y < At(D::Reset,Reset).Car.Y);

    float Phase, Opacity;
    Preview::Clock(0,Phase,Opacity);
    TestTrue(TEXT("Preview loop starts at the beginning"),Phase == 0.f && Opacity == 0.f);
    Preview::Clock(Preview::Play,Phase,Opacity);
    TestTrue(TEXT("Preview holds the last frame"),Phase == 1.f && Opacity == 1.f);
    Preview::Clock(Preview::Loop-.01,Phase,Opacity);
    TestTrue(TEXT("Preview fades before it repeats"),Phase == 1.f && Opacity < .1f);

    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!P || !FParse::Param(FCommandLine::Get(),TEXT("ControlScreens"))) return true;
    // Capture each preview at four moments of its loop.
    P->ShowHome();
    P->ChooseHome(APaddlePlayerController::ChallengesRow);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Frame=0]() mutable
    {
        static const float Phases[] = {.12f,.4f,.62f,.9f};
        const int32 Shot = Frame/6, Wait = Frame%6;
        ++Frame;
        if (Shot >= int32(D::None)*4)
        {
            Preview::FrozenPhase = -1.f;
            if (P->IsChallengeMenu()) TapKey(*P,EKeys::Escape);
            P->ChooseHome(0);
            return true;
        }
        const int32 Drill = Shot/4;
        if (Wait == 0)
        {
            for (int32 Tries = 0; Tries < 8 && P->GetHomeChoice() < Drill; ++Tries) TapKey(*P,EKeys::Down);
            Preview::FrozenPhase = Phases[Shot%4];
        }
        if (Wait == 4)
        {
            TestEqual(TEXT("Preview capture highlights its drill"),P->GetHomeChoice(),Drill);
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("DrillPreview-%d-%d.png"),Drill,Shot%4),true,false);
        }
        return false;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleAudioSwapTest, "PaddleLeague.Audio.DeviceSwap",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleAudioSwapTest::RunTest(const FString& Parameters)
{
    // Switching the Windows output, or unplugging headphones, makes the mixer move to the new
    // default device. Force that move and check the car's sound keeps rendering afterwards.
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = P ? P->GetPawn<APaddleCar>() : nullptr;
    auto* Sound = Car ? Car->FindComponentByClass<UPaddleAudio>() : nullptr;
    FAudioDevice* Device = World ? World->GetAudioDeviceRaw() : nullptr;
    if (!Sound || !Device || Device->IsNonRealtime())
    {
        AddInfo(TEXT("No audio output in this run. Launch without -NoSound to check device changes."));
        return true;
    }
    auto* Platform = static_cast<Audio::FMixerDevice*>(Device)->GetAudioMixerPlatform();
    if (!Platform) return false;
    const auto Inputs = Sound->Inputs;
    const FString Before = Platform->GetCurrentDeviceName();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Stage=0,Start=FPlatformTime::Seconds(),Count=uint64(0)]() mutable
    {
        const double Age = FPlatformTime::Seconds()-Start;
        const auto Next = [&] { ++Stage; Start = FPlatformTime::Seconds(); Count = Inputs->Rendered.Load(); };
        switch (Stage)
        {
        case 0:
            if (Age < .5) return false;
            Next();
            return false;
        case 1:
            if (Age < .5) return false;
            TestTrue(TEXT("Car sound renders before the device change"),Inputs->Rendered.Load() > Count);
            TestTrue(TEXT("Mixer accepts a move to the default device"),
                Platform->RequestDeviceSwap(TEXT(""),true,TEXT("PaddleLeague.Audio.DeviceSwap")));
            Next();
            return false;
        case 2:
            // Let the swap finish, then measure a fresh window.
            if (Age < 2.) return false;
            Next();
            return false;
        default:
            if (Age < .5) return false;
            TestTrue(TEXT("Car sound keeps rendering after the device change"),Inputs->Rendered.Load() > Count);
            AddInfo(FString::Printf(TEXT("Output %s -> %s"),*Before,*Platform->GetCurrentDeviceName()));
            TestFalse(TEXT("Output is a real device again"),Platform->GetCurrentDeviceName().IsEmpty());
            return true;
        }
    }));
    return true;
}

// Drives the whole tutorial with real inputs, from a home row to the screen after the last goal.
static void DriveTutorial(FAutomationTestBase& Test, APaddlePlayerController* P, int32 Row)
{
    UWorld* World = P->GetWorld();
    auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    auto* Car = P->GetPawn<APaddleCar>();
    const bool Screens = FParse::Param(FCommandLine::Get(), TEXT("ControlScreens"));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, &Test, Stage=0, Frame=0, Start=0., Held=false]() mutable
    {
        const double Now = World->GetTimeSeconds();
        const double Age = Now-Start;
        const auto Step = Game->GetLesson();
        const auto Key = [&](EPaddleControl C, EInputEvent E) { SendKey(*P,P->GetPromptKey(C),E); };
        const auto NextStage = [&] { ++Stage; Frame=0; Start=Now; };
        const auto Capture = [&](const TCHAR* Name) { if (Screens) FScreenshotRequest::RequestScreenshot(Name,true,false); };
        if (++Frame > 3000 || (Stage > 0 && Age > 9.))
        {
            Test.AddError(FString::Printf(TEXT("Tutorial stalled in stage %d, lesson %d"), Stage, int32(Step)));
            return true;
        }
        using C = EPaddleControl;
        using L = EPaddleLesson;
        switch (Stage)
        {
        case 0:
            if (Frame == 1) P->HighlightHome(Row);
            if (Frame == 4) Capture(TEXT("TutorialMenu.png"));
            if (Frame < 8) break;
            TapKey(*P,EKeys::Enter);
            Test.TestTrue(TEXT("Tutorial starts on Standard"), Game->InTutorial() && P->GetSelectedMap()==EPaddleMap::Standard);
            NextStage();
            break;
        case 1:
            if (P->IsHome() || Age < .3) break;
            Capture(TEXT("TutorialDrive.png"));
            Key(C::Accelerate,IE_Pressed);
            Key(C::SteerLeft,IE_Pressed);
            NextStage();
            break;
        case 2:
            if (Step==L::Steer) break;
            Key(C::Accelerate,IE_Released);
            Key(C::SteerLeft,IE_Released);
            if (!Car->IsBallCameraActive()) Key(C::BallCam,IE_Pressed);
            NextStage();
            break;
        case 3:
            if (Step != L::Boost) break;
            Key(C::BallCam,IE_Released);
            Key(C::Boost,IE_Pressed);
            NextStage();
            break;
        case 4:
            if (Step != L::Jump) break;
            Key(C::Boost,IE_Released);
            TapKey(*P,P->GetPromptKey(C::Jump));
            NextStage();
            break;
        case 5:
            if (Step != L::Flip || Age < .15) break;
            TapKey(*P,P->GetPromptKey(C::Jump));
            NextStage();
            break;
        case 6:
            if (Age < 1.6 || !Car->IsDriving()) break;
            Test.TestTrue(TEXT("Neutral double jump is not a flip"),Step==L::Flip);
            TapKey(*P,EKeys::Escape);
            Test.TestTrue(TEXT("Tutorial pauses"),P->IsFreePlayPaused());
            TapKey(*P,EKeys::C);
            Test.TestFalse(TEXT("Tutorial keeps its lesson court"),P->IsPickingCourt());
            P->ChoosePause(3);
            Test.TestTrue(TEXT("Retry stays on the lesson"), Game->GetLesson()==L::Flip && !World->IsPaused());
            NextStage();
            break;
        case 7:
            if (Age < .3) break;
            Key(C::PitchDown,IE_Pressed);
            TapKey(*P,P->GetPromptKey(C::Jump));
            NextStage();
            break;
        case 8:
            if (Age < .15) break;
            TapKey(*P,P->GetPromptKey(C::Jump));
            NextStage();
            break;
        case 9:
            if (Age > .24 && !Held) { Key(C::PitchDown,IE_Released); Held=true; }
            if (Step != L::Goal || Car->IsSettling()) break;
            Held=false;
            TapKey(*P,P->GetPromptKey(C::ResetPractice));
            NextStage();
            break;
        case 10:
            if (Age < .35) break;
            if (Game->LessonScored())
            {
                Test.TestTrue(TEXT("First goal pauses"), P->IsFreePlayPaused());
                Held=false;
                Key(C::Accelerate,IE_Released);
                NextStage();
            }
            else if (!Held) { Key(C::Accelerate,IE_Pressed); Held=true; }
            break;
        case 11:
            if (Frame == 24) Capture(TEXT("TutorialGoal.png"));
            if (Frame == 30)
            {
                P->ChoosePause(0);
                Test.TestTrue(TEXT("Bonus uses Raised Goals"),P->GetSelectedMap()==EPaddleMap::RaisedGoals);
            }
            if (Age < .3) break;
            if (!Game->LessonScored())
            {
                if (Held) break;
                Held=true;
                Key(C::Accelerate,IE_Pressed);
                Key(C::Boost,IE_Pressed);
                break;
            }
            Key(C::Accelerate,IE_Released);
            Key(C::Boost,IE_Released);
            Test.TestTrue(TEXT("Scored from a real wall return"),Game->ReboundReady() && P->IsFreePlayPaused());
            return true;
        }
        return false;
    }));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleTutorialTest, "PaddleLeague.Practice.Tutorial",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleTutorialTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !P->GetPawn<APaddleCar>() || !Game || !Game->GetBall() || Game->IsLan()) return false;
    const auto Original = P->GetSelectedMap();
    const int32 Goals = Game->GetGoalsScored();
    P->ShowHome();
    SelectPracticeMap(*P, EPaddleMap::Reshuffle);
    const auto Seed = Game->GetArena()->GetLayoutSeed();
    const auto Park = P->GetParkSettings();
    const bool Screens = FParse::Param(FCommandLine::Get(), TEXT("ControlScreens"));
    DriveTutorial(*this, P, APaddlePlayerController::TutorialRow);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Stage=0, Frame=0, Start=0.]() mutable
    {
        const double Age = World->GetTimeSeconds()-Start;
        switch (Stage)
        {
        case 0:
            if (++Frame == 24 && Screens) FScreenshotRequest::RequestScreenshot(TEXT("TutorialComplete.png"),true,false);
            if (Frame < 30) break;
            TestFalse(TEXT("The practice tutorial leads back to the menu"),P->OffersFirstMatch());
            if (!P->IsHome()) P->ChoosePause(0);
            if (!P->IsHome()) P->ShowHome();
            TestEqual(TEXT("Focus returns to Tutorial"),P->GetHomeChoice(),APaddlePlayerController::TutorialRow);
            TestTrue(TEXT("Finish restores original park"),P->IsHome() && !Game->InTutorial() &&
                P->GetSelectedMap()==EPaddleMap::Reshuffle && Game->GetArena()->GetLayoutSeed()==Seed && P->GetParkSettings()==Park);
            TestEqual(TEXT("Separate Free Play goals"),Game->GetGoalsScored(),Goals);
            SelectPracticeMap(*P,Original);
            P->ChooseHome(APaddlePlayerController::TutorialRow);
            ++Stage;
            Start = World->GetTimeSeconds();
            break;
        case 1:
            if (P->IsHome() || Age < .2) break;
            TestTrue(TEXT("Restart begins with steering"), Game->GetLesson()==EPaddleLesson::Steer);
            TapKey(*P,EKeys::Escape);
            P->ChoosePause(2);
            TestTrue(TEXT("Early exit restores the map"), P->IsHome() && !Game->InTutorial() && P->GetSelectedMap()==Original);
            P->ChooseHome(0);
            return true;
        }
        return false;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.2));
    // The lessons leave ball cam on. The next test expects car cam.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (P->GetPawn<APaddleCar>()->IsBallCameraActive()) TapKey(*P, EKeys::V);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleProgressionTest, "PaddleLeague.Practice.Progression",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleProgressionTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !P->GetPawn<APaddleCar>() || !Game || !Game->GetBall() || Game->IsLan()) return false;
    const auto Original = P->GetSelectedMap();
    const auto Level = P->GetPreferences().BotLevel;
    const int32 Goals = Game->GetGoalsScored();
    const int32 Games = P->GetCareer()->Current().Tables[0].Games();
    const FString Slot = TEXT("ProgressionTest-") + FGuid::NewGuid().ToString();
    const bool Screens = FParse::Param(FCommandLine::Get(),TEXT("ControlScreens"));
    P->ShowHome();
    SelectPracticeMap(*P, EPaddleMap::Reshuffle);
    const uint32 Seed = Game->GetArena()->GetLayoutSeed();
    DriveTutorial(*this,P,APaddlePlayerController::TutorialRow);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this,Frame=0,ResultFrames=0]() mutable
    {
        TGuardValue<bool> AllowScriptedPad(P->bTestControllerInput, true);
        auto& Run = Game->Challenges;
        if (++Frame == 1)
        {
            TestTrue(TEXT("A replay offers Striker"), P->OffersStriker() && !P->OffersFirstMatch());
            TapKey(*P,EKeys::Up);
            TapKey(*P,EKeys::Up);
            TapKey(*P,EKeys::Enter);
            TestTrue(TEXT("Tutorial settings"), P->IsControlsMenuOpen() && !P->IsFreePlayPaused());
            TapKey(*P,EKeys::Escape);
            TestEqual(TEXT("Settings restores focus"), P->GetPauseChoice(), 2);
            TapKey(*P,EKeys::Gamepad_DPad_Up);
        }
        const int32 Accept = Screens ? 84 : 20;
        if (Frame == Accept-4 && Screens) FScreenshotRequest::RequestScreenshot(TEXT("TryStriker.png"),true,false);
        if (Frame == Accept)
        {
            TapKey(*P,EKeys::Gamepad_FaceButton_Bottom);
            if (!TestTrue(TEXT("Start Striker on Standard"), !World->IsPaused() && !Game->InTutorial() &&
                Run.Active == EPaddleDrill::Shot && P->GetSelectedMap() == EPaddleMap::Standard)) return true;
            Run.LoadRecords(Slot);
        }
        if (Frame == Accept+20) SendKey(*P,EKeys::W,IE_Pressed);
        if (Frame <= Accept+20 || !Run.Finished)
        {
            if (Frame <= 4000) return false;
            AddError(TEXT("Timed out driving to the goal"));
            SendKey(*P,EKeys::W,IE_Released);
            return true;
        }
        if (++ResultFrames == 1)
        {
            SendKey(*P,EKeys::W,IE_Released);
            if (!TestTrue(TEXT("Earn a medal and offer a match"), P->OffersDrillMatch() && Run.Score > 0)) return true;
            TapKey(*P,EKeys::Gamepad_DPad_Right);
            TestEqual(TEXT("Right still selects Next drill"), P->GetPauseChoice(), 3);
            TapKey(*P,EKeys::Gamepad_DPad_Down);
            TestEqual(TEXT("Then down selects 1v1"), P->GetPauseChoice(), 4);
        }
        if (ResultFrames == Accept-4 && Screens) FScreenshotRequest::RequestScreenshot(TEXT("DrillMatch.png"),true,false);
        if (ResultFrames < Accept) return false;
        if (Screens) ClickOverlay(World,1040,558);
        else TapKey(*P,EKeys::Gamepad_FaceButton_Bottom);
        TestTrue(TEXT("The drill leads to a duel at the saved level"), Game->IsDuel() && !World->IsPaused() &&
            !Game->InGuidedPractice() && Game->GetBot() && Game->GetBot()->BotLevel == Level);
        TestTrue(TEXT("Match uses the player's original park"), P->GetSelectedMap() == EPaddleMap::Reshuffle &&
            Game->GetArena()->GetLayoutSeed() == Seed);
        TestEqual(TEXT("No training goals added"), Game->GetGoalsScored(), Goals);
        TestEqual(TEXT("Neither lesson nor medal counts as a match"), P->GetCareer()->Current().Tables[0].Games(), Games);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        P->ShowHome();
        if (P->IsChallengeMenu()) TapKey(*P,EKeys::Escape);
        UGameplayStatics::DeleteGameInSlot(Slot,0);
        SelectPracticeMap(*P,Original);
        P->ChooseHome(APaddlePlayerController::FreePlayRow);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.2));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (P->GetPawn<APaddleCar>()->IsBallCameraActive()) TapKey(*P,EKeys::V);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleParkTest, "PaddleLeague.Practice.Reshuffle",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleParkTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall() || Game->IsLan()) return false;
    auto* Ball = Game->GetBall();
    const auto Original = Player->GetSelectedMap();
    const int32 Goals = Game->GetGoalsScored();
    Player->ShowHome();
    Player->HighlightHome(APaddlePlayerController::PlayRow);
    TapKey(*Player, EKeys::Up);
    TapKey(*Player, EKeys::Enter);
    Player->ChooseCourt(int32(EPaddleMap::Reshuffle));
    TestTrue(TEXT("Select Reshuffle"), Player->GetSelectedMap() == EPaddleMap::Reshuffle);
    const uint32 Seed = Game->GetArena()->GetLayoutSeed();
    const auto OriginalSettings = Player->GetParkSettings();
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TestEqual(TEXT("Down from Reshuffle focuses Size"), Player->ParkSelection(), 0);
    TapKey(*Player, EKeys::Gamepad_DPad_Right);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_DPad_Left);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TestEqual(TEXT("D-pad reaches Randomness"), Player->ParkSelection(), 2);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
    TestEqual(TEXT("Cancel returns to Reshuffle"), Player->CourtFocus(), int32(EPaddleMap::Reshuffle));
    TapKey(*Player, EKeys::Tab);
    TestEqual(TEXT("Tab still opens Size"), Player->ParkSelection(), 0);
    TestTrue(TEXT("Home sliders"), Player->GetParkSettings().Size == 110 && Player->GetParkSettings().Count == 10);
    const bool bScreens = FParse::Param(FCommandLine::Get(), TEXT("ControlScreens"));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frame=0]() mutable
    {
        if (bScreens && ++Frame < 12)
        {
            if (Frame == 4)
            {
                auto& Slate = FSlateApplication::Get();
                const auto View = World->GetGameViewport()->GetGameViewportWidget();
                const auto Window = Slate.FindWidgetWindow(View.ToSharedRef());
                const auto& G = View->GetCachedGeometry();
                const FVector2D Size(G.GetLocalSize());
                const double Scale = FMath::Min(Size.X/1280.,Size.Y/720.);
                // Press at the left of the size track, then drag to the right end.
                const auto Point = [&](double X) { return G.LocalToAbsolute(Size*.5 + FVector2D(X-640,591-360)*Scale); };
                const auto A = Point(62.), B = Point(220.);
                const auto Path = Slate.LocateWindowUnderMouse(A,{Window.ToSharedRef()});
                const TSet<FKey> Held = {EKeys::LeftMouseButton};
                Slate.RoutePointerDownEvent(Path,FPointerEvent(0,A,A,Held,EKeys::LeftMouseButton,0,{}));
                TestEqual(TEXT("Click for smallest size"), int32(Player->GetParkSettings().Size), 50);
                Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,B,A,Held,EKeys::Invalid,0,{}),false);
                Slate.RoutePointerUpEvent(Path,FPointerEvent(0,B,B,TSet<FKey>{},EKeys::LeftMouseButton,0,{}));
                TestEqual(TEXT("Drag to largest size"), int32(Player->GetParkSettings().Size), 130);
                Player->SetParkStep(0, 6);
            }
            if (Frame == 8) FScreenshotRequest::RequestScreenshot(TEXT("ReshuffleMenu.png"), true, false);
            return false;
        }
        CommitPracticeCourt(*Player,PaddlePicker::Play);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .3));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frame=0]() mutable
    {
        if (++Frame == 1)
        {
            TapKey(*Player, EKeys::Gamepad_Special_Right);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Left);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Top);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            for (int32 I = 0; I < 10; ++I) TapKey(*Player, EKeys::Gamepad_DPad_Right);
            TestTrue(TEXT("Pause randomizes"), Player->IsFreePlayPaused() && Player->GetParkSettings().Randomness == 100);
            TestEqual(TEXT("Tuning preserves seed"), Game->GetArena()->GetLayoutSeed(), Seed);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TestEqual(TEXT("Down skips automatic sliders at 100%"), Player->ParkSelection(), 2);
        }
        if (bScreens && Frame < 12)
        {
            if (Frame == 8) FScreenshotRequest::RequestScreenshot(TEXT("ReshufflePause.png"), true, false);
            return false;
        }
        Player->SetParkStep(2, 0);
        TestTrue(TEXT("Auto keeps the manual values"), Player->GetParkSettings().Size == 110 && Player->GetParkSettings().Count == 10);
        CommitPracticeCourt(*Player,PaddlePicker::Play);
        return true;
    }));
    ACameraActor* ParkCamera = nullptr;
    if (FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
    {
        ParkCamera = World->SpawnActor<ACameraActor>();
        // Inspect both painted vertical faces and continuous grain on a curved
        // riding surface at play scale, then pull back for the paired goal shots.
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, Frame = 0]() mutable
        {
            if (Frame == 0 || Frame == 24)
            {
                const auto Pieces = PaddleReshuffle::Generate(Seed, Player->GetParkSettings());
                const auto& Piece = Pieces[Frame == 0 ? 0 : 2];
                const FVector Center(Piece.Center, 0.);
                const FVector View = Frame == 0 ? -Center.GetSafeNormal() :
                    FRotator(0, Piece.Yaw + 42., 0).Vector();
                const FVector Eye = Center - View * (Frame == 0 ? 1040. : 910.) + FVector(0,0,320);
                const FVector Target = Center + FVector(0,0,Frame == 0 ? Piece.Height * .38 : 82.);
                ParkCamera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
                Player->SetViewTarget(ParkCamera);
            }
            if (Frame == 18 || Frame == 42)
                FScreenshotRequest::RequestScreenshot(Frame == 18 ? TEXT("GranitePillar.png") : TEXT("GraniteRamp.png"), false, false);
            return ++Frame >= 48;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            ParkCamera->GetCameraComponent()->SetFieldOfView(103);
            ParkCamera->SetActorLocationAndRotation(FVector(-4380,-1360,1850), FRotator(-19,16,0));
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .4));
    }
    const auto CheckLayout = [=, this](uint32 Expected)
    {
        TestEqual(TEXT("One new layout per goal"), Game->GetArena()->GetLayoutSeed(), Expected);
        const auto Settings = Game->GetArena()->GetParkSettings();
        TestTrue(TEXT("Tuning survives the goal"), Settings.Size == 110 && Settings.Count == 10);
        const auto Pieces = PaddleReshuffle::Generate(Expected, Settings);
        for (const auto& Piece : Pieces)
        {
            FHitResult Hit;
            const double Height = Piece.Shape == PaddleReshuffle::EShape::Kicker ? Piece.Height * .25 : Piece.Height;
            TestTrue(TEXT("Solid obstacle at generated height"), World->LineTraceSingleByObjectType(Hit,
                FVector(Piece.Center,1000), FVector(Piece.Center,-10), FCollisionObjectQueryParams(ECC_WorldStatic))
                && FMath::IsNearlyEqual(Hit.ImpactPoint.Z, Height, 1.));
            if (FApp::CanEverRender() && Hit.GetComponent())
            {
                const auto* Material = Hit.GetComponent()->GetMaterial(0);
                TestTrue(TEXT("Regenerated rock uses granite"), Material &&
                    Material->GetMaterial() == PaddleReshuffle::GraniteMaterial());
            }
        }
    };
    for (int32 I = 0; I < 2; ++I)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            CheckLayout(Seed + I);
            if (ParkCamera)
                FScreenshotRequest::RequestScreenshot(I ? TEXT("ReshuffleAfter.png") : TEXT("ReshuffleBefore.png"), false, false);
            TestEqual(TEXT("Free Play goals"), Game->GetGoalsScored(), Goals + I);
            Ball->ResetTo({I ? -4700. : 4700., 0, 140});
            Ball->Launch({I ? -1800. : 1800., 0, 0});
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .7));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            TestEqual(TEXT("One crossing starts one celebration"), Game->GetGoalsScored(), Goals + I + 1);
            TestTrue(TEXT("Goal is still playing"), Game->GoalAge() > 0. && Game->GoalAge() < 1.);
            CheckLayout(Seed + I);
            if (I == 1) Game->ResetPractice(*Car);
            else SendKey(*Player, EKeys::W, IE_Pressed);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .15));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            CheckLayout(Seed + (I == 1 ? 2 : 0));
            if (I == 1) TestTrue(TEXT("Manual reset skips the wait"), Ball->GetActorLocation().Size2D() < 10.);
            else
            {
                SendKey(*Player, EKeys::W, IE_Released);
                TestTrue(TEXT("Driver can accelerate during the celebration"), Car->GetVelocity().Size2D() > 50.);
                TestTrue(TEXT("Ball has not snapped back early"), Ball->GetActorLocation().Size2D() > 1000.);
            }
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            if (Game->GoalAge() >= 0. && Game->GoalAge() < .92) return false;
            if (I == 0) TestTrue(TEXT("Layout persists through the last tenth of a second"),
                Game->GetArena()->GetLayoutSeed() == Seed);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .15));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        if (ParkCamera)
        {
            Player->SetViewTarget(Car);
            ParkCamera->Destroy();
        }
        CheckLayout(Seed + 2);
        TestEqual(TEXT("Both Free Play goals counted"), Game->GetGoalsScored(), Goals + 2);
        const auto Kicker = PaddleReshuffle::Generate(Seed + 2, Player->GetParkSettings())[2];
        const FVector Forward = FRotator(0, Kicker.Yaw, 0).Vector();
        Car->ResetTo(APaddleCar::PlacementFor(FVector(Kicker.Center, APaddleCar::RestMassHeight) - 460. * Forward, Kicker.Yaw));
        Car->Launch(Forward * 1200.);
        SendKey(*Player, EKeys::W, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .56));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        SendKey(*Player, EKeys::W, IE_Released);
        TestTrue(TEXT("Wheels ride regenerated ramp"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 50);
        Game->ResetPractice(*Car);
        Game->StartDuel();
        Game->SkipIntroduction();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Start = -1.]() mutable
    {
        if (Start < 0) Start = World->GetTimeSeconds();
        if (Game->GetPhase() != EDuelPhase::Playing && World->GetTimeSeconds() - Start < 10.) return false;
        TestTrue(TEXT("Bot reaches kickoff"), Game->GetPhase() == EDuelPhase::Playing);
        CheckLayout(Seed + 2);
        Ball->ResetTo({4700,0,140});
        Ball->Launch({1800,0,0});
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 2.6));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Replay keeps the scoring layout"), Game->GetPhase() == EDuelPhase::Replay);
        CheckLayout(Seed + 2);
        TapKey(*Player,EKeys::Enter);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .25));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Duel resumes after goal"), Game->GetPhase() == EDuelPhase::Countdown && Game->GetBlueGoals() == 1);
        CheckLayout(Seed + 3);
        Game->ReturnToTraining();
        Player->ShowHome();
        Game->SetParkSettings(OriginalSettings);
        if (Original != EPaddleMap::Reshuffle)
        {
            SelectPracticeMap(*Player, Original);
            TestTrue(TEXT("Map restored"), Player->GetSelectedMap() == Original);
            FHitResult Hit;
            TestFalse(TEXT("Park collision removed"), World->LineTraceSingleByObjectType(Hit,
                {-4000,2260,80}, {4000,2260,80}, FCollisionObjectQueryParams(ECC_WorldStatic)));
        }
        Player->ChooseHome(0);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRaisedGoalsTest, "PaddleLeague.Practice.RaisedGoals",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRaisedGoalsTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Player || !Game || !Game->GetBall() || !Player->GetPawn() || Game->IsLan()) return false;
    auto* Ball = Game->GetBall();
    const int32 Goals = Game->GetGoalsScored();
    const auto Style = Player->GetActiveVisualStyle();
    const auto Original = Player->GetSelectedMap();
    Player->ShowHome();
    Player->HighlightHome(APaddlePlayerController::PlayRow);
    TapKey(*Player, EKeys::Up);
    TestEqual(TEXT("Up wraps to the court card"), Player->GetHomeChoice(), APaddlePlayerController::MapRow);
    TapKey(*Player, EKeys::Enter);
    if (Original == EPaddleMap::Standard) TapKey(*Player, EKeys::Gamepad_RightShoulder);
    else Player->ChooseCourt(int32(EPaddleMap::RaisedGoals));
    TestTrue(TEXT("Raised map keeps the venue"), Player->GetSelectedMap() == EPaddleMap::RaisedGoals && Player->GetActiveVisualStyle() == Style);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frame = 0]() mutable
    {
        if (++Frame == 8 && FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
            FScreenshotRequest::RequestScreenshot(TEXT("RaisedMenu.png"), true, false);
        if (Frame < 12) return false;
        CommitPracticeCourt(*Player,PaddlePicker::Apply);
        TestEqual(TEXT("Apply returns to the court card"), Player->GetHomeChoice(), APaddlePlayerController::MapRow);
        Player->ChooseHome(0);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    for (double Side : {1., -1.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            constexpr double Base = APaddleArena::RaisedGoalBase;
            constexpr double Middle = APaddleArena::RoofHeight * .5;
            const double X = Side * APaddleArena::HalfLength;
            const auto Check = [&](const TCHAR* Name, FVector Start, FVector End, FVector Expected)
            {
                FHitResult Hit;
                TestTrue(Name, World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic))
                    && Hit.ImpactPoint.Equals(Expected, 1.));
            };
            const FVector Inside(X + Side * 300, 0, Middle);
            Check(TEXT("Back through opening"), {0,0,Middle}, {Side*6200,0,Middle}, {Side*6000,0,Middle});
            Check(TEXT("Wall below"), {0,0,400}, {Side*5500,0,400}, {X,0,400});
            Check(TEXT("Wall above"), {0,0,1600}, {Side*5500,0,1600}, {X,0,1600});
            Check(TEXT("Pocket floor"), Inside, {Inside.X,0,0}, {Inside.X,0,Base});
            Check(TEXT("Pocket roof"), Inside, {Inside.X,0,1900}, {Inside.X,0,Base + APaddleArena::GoalHeight});
            Check(TEXT("Pocket width"), Inside, {Inside.X,1100,Middle}, {Inside.X,APaddleArena::GoalHalfWidth,Middle});
            for (double Y : {-1.,1.})
            for (double Z : {-1.,1.})
            {
                const double Edge = APaddleArena::GoalHalfWidth;
                const double Half = APaddleArena::GoalHeight * .5;
                const FVector Outside(Inside.X, Y * (Edge - 12.), Middle + Z * (Half - 12.));
                const FVector Clear(Inside.X, Y * (Edge - 52.), Middle + Z * (Half - 52.));
                TestFalse(TEXT("Rounded corner excludes outside centres"), Game->IsBallScored(Outside, EPaddleMap::RaisedGoals));
                TestTrue(TEXT("Just inside the arc scores"), Game->IsBallScored(Clear, EPaddleMap::RaisedGoals));
                FHitResult Hit;
                const auto Blocked = [&](FVector To)
                {
                    return World->LineTraceSingleByObjectType(Hit, {0, To.Y, To.Z}, To, FCollisionObjectQueryParams(ECC_WorldStatic));
                };
                TestTrue(TEXT("Rounded corner blocks the shot"), Blocked(Outside));
                TestFalse(TEXT("Inside arc remains open"), Blocked(Clear));
            }
            TestFalse(TEXT("Below the pocket never scores"), Game->IsBallScored({Inside.X,0,300}, EPaddleMap::RaisedGoals));
            Ball->ResetTo({X - Side * 480, 0, APaddleBall::Radius + 2});
            Ball->Launch({Side * 1400, 0, 0});
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .39));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            const FVector P = Ball->GetActorLocation();
            TestTrue(TEXT("Low shot climbs the centre bank"), P.Z > 190 && P.X * Side < APaddleArena::HalfLength);
            TestEqual(TEXT("Low shot stays in play"), Game->GetGoalsScored(), Goals + (Side < 0 ? 1 : 0));
            Ball->ResetTo({Side * 2300, 1100, 550});
            TapKey(*Player, EKeys::Five);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 2.4));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            TestEqual(TEXT("Defend shot scores once at this end"), Game->GetGoalsScored(), Goals + (Side > 0 ? 1 : 2));
            return true;
        }));
    }
    // Exercise the fixed-step wheel probes after replacing the arena, including the bank under the goal.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        auto* Car = CastChecked<APaddleCar>(Player->GetPawn());
        Car->ResetTo(FTransform(FRotator::ZeroRotator, FVector(4600,0,APaddleCar::RideHeight)));
        Car->Launch({1500,0,0});
        SendKey(*Player, EKeys::W, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .5));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        SendKey(*Player, EKeys::W, IE_Released);
        const auto* Car = CastChecked<APaddleCar>(Player->GetPawn());
        TestTrue(TEXT("Car drives up the wall below the goal"), Car->IsDriving()
            && Car->GetActorUpVector().X < -.9 && Car->GetActorLocation().Z > 250);
        Game->StartDuel();
        Game->SkipIntroduction();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Start = -1.]() mutable
    {
        if (Start < 0) Start = World->GetTimeSeconds();
        if (Game->GetPhase() != EDuelPhase::Playing && World->GetTimeSeconds() - Start < 10.) return false;
        TestTrue(TEXT("Bot reaches kickoff on raised map"), Game->GetPhase() == EDuelPhase::Playing);
        Ball->ResetTo({4700,0,1024});
        Ball->Launch({1800,0,0});
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .6));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Raised goal counts in a duel"), Game->GetPhase() == EDuelPhase::Goal && Game->GetBlueGoals() == 1);
        Game->ReturnToTraining();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Player->ShowHome();
        SelectPracticeMap(*Player, EPaddleMap::Standard);
        Player->ChooseHome(0);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        FHitResult Hit;
        TestTrue(TEXT("Standard floor goal restored"), Player->GetSelectedMap() == EPaddleMap::Standard
            && World->LineTraceSingleByObjectType(Hit, {0,0,320}, {6200,0,320}, FCollisionObjectQueryParams(ECC_WorldStatic))
            && FMath::IsNearlyEqual(Hit.ImpactPoint.X, 6000., 1.));
        if (Original != EPaddleMap::Standard)
        {
            Player->ShowHome();
            SelectPracticeMap(*Player, Original);
            Player->ChooseHome(0);
        }
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    return true;
}

static bool GroundGoalFloorsStayVisible(APaddleGameMode& Game)
{
    auto* Style = Game.GetStyle();
    if (!Style || !Game.GetArena()) return false;
    const auto& Fade = Style->GetSightFade();
    TSet<const UMeshComponent*> Fading;
    for (int32 I=0; I<Fade.NumPatches(); ++I)
    {
        TArray<UMeshComponent*> Parts;
        Fade.GetPatchParts(I,Parts);
        for (auto* Part : Parts) Fading.Add(Part);
    }
    const auto Map = Game.GetArena()->GetMap();
    TInlineComponentArray<UStaticMeshComponent*> Boxes(Style);
    for (const double Side : {-1.,1.})
    for (const double Lane : {-1.,1.})
    {
        const auto Goal = APaddleArena::GoalAt(Map,Lane);
        if (Goal.Base > 0 || (Lane < 0 && Goal.CenterY == 0)) continue;
        const double X = Side*APaddleArena::HalfLength;
        for (const FVector Centre : {FVector(X,Goal.CenterY,3.5), FVector(X+Side*APaddleArena::GoalDepth*.5,Goal.CenterY,1.5)})
        {
            if (!Boxes.ContainsByPredicate([&](const UStaticMeshComponent* Box)
                {
                    return Box->GetComponentLocation().Equals(Centre,.1) && Box->IsVisible() && !Fading.Contains(Box)
                        && FMath::IsNearlyEqual(Box->Bounds.BoxExtent.Y,Goal.HalfWidth,.1);
                })) return false;
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSplitGoalsTest, "PaddleLeague.Practice.SplitGoals",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSplitGoalsTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall() || Game->IsLan()) return false;
    auto* Ball = Game->GetBall();
    const auto Original = Player->GetSelectedMap();
    const auto Style = Player->GetActiveVisualStyle();
    int32 Goals = Game->GetGoalsScored();
    Player->ShowHome();
    TapKey(*Player, EKeys::Up);
    SelectPracticeMap(*Player, EPaddleMap::SplitGoals);
    TestTrue(TEXT("All four split floors and goal lines stay opaque"), GroundGoalFloorsStayVisible(*Game));
    TestTrue(TEXT("Split Goals keeps the venue"), Player->GetSelectedMap() == EPaddleMap::SplitGoals
        && Player->GetActiveVisualStyle() == Style);
    Player->ChooseHome(0);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        for (double Side : {-1., 1.})
        {
            const auto WallAt = [&](double Y, double Z, double X)
            {
                FHitResult Hit;
                return World->LineTraceSingleByObjectType(Hit, {0,Y,Z}, {Side*6200,Y,Z}, FCollisionObjectQueryParams(ECC_WorldStatic))
                    && FMath::IsNearlyEqual(Hit.ImpactPoint.X, Side*X, 1.);
            };
            const auto Scores = [&](double X, double Y, double Z)
            {
                return Game->IsBallScored({Side*X,Y,Z}, EPaddleMap::SplitGoals);
            };
            TestTrue(TEXT("Closed divider"), WallAt(0,320,5120) && !Scores(5400,0,320));
            for (double Y : {-1300., 1300.})
            {
                TestTrue(TEXT("Pocket and lintel"), WallAt(Y,320,6000) && WallAt(Y,850,5120));
                TestTrue(TEXT("Full ball must cross"), !Scores(5215.5,Y,320) && Scores(5215.51,Y,320));
                for (double Sign : {-1., 1.})
                {
                    TestFalse(TEXT("Outside post"), Scores(5400,Y+Sign*510,320));
                    TestFalse(TEXT("Outside rounded shoulder"), Scores(5400,Y+Sign*480,620));
                    FHitResult Hit;
                    TestTrue(TEXT("Pocket side"), World->LineTraceSingleByObjectType(Hit,
                        {Side*5400,Y,320}, {Side*5400,Y+Sign*600,320}, FCollisionObjectQueryParams(ECC_WorldStatic))
                        && FMath::IsNearlyEqual(Hit.ImpactPoint.Y, Y+Sign*500, 1.));
                }
            }
        }
        Ball->ResetTo({4600,0,340});
        Ball->Launch({1600,0,0});
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .55));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Centre shot rebounds without scoring"), Ball->GetVelocity().X < 0 && Game->GetGoalsScored() == Goals);
        Ball->ResetTo(APaddleGameMode::BallStart);
        Car->ResetTo(FTransform(FRotator::ZeroRotator, FVector(4600,0,APaddleCar::RideHeight)));
        Car->Launch({1500,0,0});
        SendKey(*Player, EKeys::W, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .5));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        SendKey(*Player, EKeys::W, IE_Released);
        AddInfo(FString::Printf(TEXT("Divider climb at 0.5 s: position %s, up %s, driving %d"),
            *Car->GetActorLocation().ToString(), *Car->GetActorUpVector().ToString(), Car->IsDriving()));
        TestTrue(TEXT("Divider bank carries the car up the wall"), Car->IsDriving()
            && Car->GetActorUpVector().X < -.9 && Car->GetActorLocation().Z > 250);
        Game->ResetPractice(*Car);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    for (double Side : {-1., 1.})
    for (double Y : {-1300., 1300.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            Ball->ResetTo({Side*2400,Y*.6,350});
            TapKey(*Player, EKeys::Five);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 2.35));
        ++Goals;
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            TestEqual(TEXT("One Defend Shot goal and reset per bay"), Game->GetGoalsScored(), Goals);
            return true;
        }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=] { Game->StartDuel(); Game->SkipIntroduction(); return true; }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Start = -1.]() mutable
    {
        if (Start < 0) Start = World->GetTimeSeconds();
        if (Game->GetPhase() != EDuelPhase::Playing && World->GetTimeSeconds() - Start < 10.) return false;
        TestTrue(TEXT("Bot reaches kickoff"), Game->GetPhase() == EDuelPhase::Playing);
        Ball->ResetTo({4700,1300,APaddleBall::Radius + 2.});
        Ball->Launch({1800,0,0});
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .6));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Ground goal in duel"), Game->GetPhase() == EDuelPhase::Goal
            && Game->GetBlueGoals() == 1 && Game->GetOrangeGoals() == 0);
        Game->ReturnToTraining();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Player->ShowHome();
        SelectPracticeMap(*Player, Original);
        Player->ChooseHome(0);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFreePlayTest, "PaddleLeague.Practice.FreePlayBallControls",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFreePlayTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall() || Game->IsLan() || Game->IsDuel()) return false;
    APaddleBall* Ball = Game->GetBall();
    const auto SavedBindings = Player->Bindings;
    Player->Bindings = GetDefault<APaddlePlayerController>()->Bindings;
    Game->ResetPractice(*Car);

    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const FVector Start = Ball->GetActorLocation();
        TapKey(*Player, EKeys::Escape);
        TapKey(*Player, EKeys::Gamepad_DPad_Up);
        TapKey(*Player, EKeys::Escape);
        TestTrue(TEXT("Menu navigation leaves the ball alone"), Ball->GetActorLocation().Equals(Start));
        Player->Bindings[int32(EPaddleControl::Jump)] = EKeys::Gamepad_DPad_Left;
        TapKey(*Player, EKeys::Gamepad_DPad_Left);
        TestFalse(TEXT("A rebound jump button cannot pass the ball"), Ball->IsSettling());
        Player->Bindings = GetDefault<APaddlePlayerController>()->Bindings;
        TapKey(*Player, EKeys::Gamepad_DPad_Down);
        const FVector Ahead = Car->GetActorTransform().InverseTransformPosition(Ball->GetActorLocation());
        TestTrue(TEXT("Possession puts the ball clear of the bumper on the floor"),
            Ahead.X > APaddleCar::HalfLength + APaddleBall::Radius && Ahead.X < 240 && FMath::Abs(Ahead.Y) < 1
            && FMath::Abs(Ball->GetActorLocation().Z - APaddleBall::Radius) < 6);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        TapKey(*Player, EKeys::Gamepad_DPad_Up);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.28));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("The ball settles into a carry"), ViewRoof(*Car, *Ball).bContact);
        if (FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
            FScreenshotRequest::RequestScreenshot(TEXT("FreePlayDribble.png"), true, false);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        TapKey(*Player, EKeys::Gamepad_DPad_Right);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.36));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const FVector From = Ball->GetActorLocation();
        TestTrue(TEXT("Launch lifts the carry up and away"), From.Z > 500 && From.X > Car->GetActorLocation().X + 180);
        SendKey(*Player, EKeys::Gamepad_DPad_Up, IE_Repeat);
        TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
        TestTrue(TEXT("Repeats and shots never teleport the ball"), Ball->GetActorLocation().Equals(From));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.25));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Defend redirects the airborne ball toward the nearer negative goal"),
            Ball->GetVelocity().X < -2400 && Ball->GetActorLocation().Z > 400);
        Game->ResetPractice(*Car);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.12));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        TapKey(*Player, EKeys::Gamepad_DPad_Left);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.72));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("The pass reaches the parked car"), Ball->HasKickoffTouch());
        Ball->ResetTo(FVector(2300, 1100, 550));
        TapKey(*Player, EKeys::Five);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.97));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        const FVector Shot = Ball->GetActorLocation();
        const auto Goal = APaddleArena::GoalAt(Game->GetArena()->GetMap(), 1100.);
        TestTrue(TEXT("Keyboard shot approaches the positive goal inside the posts"),
            Shot.X > 4600 && FMath::Abs(Shot.Y - Goal.CenterY) < Goal.HalfWidth - APaddleBall::Radius
            && Shot.Z < Goal.Base + APaddleArena::GoalHeight - APaddleBall::Radius);
        Car->ResetTo(FTransform(FRotator(0, 90, 0), FVector(0, APaddleArena::HalfWidth - 180, 600)));
        TapKey(*Player, EKeys::One);
        TestTrue(TEXT("Possession against a wall falls back inside the court"),
            Ball->GetActorLocation().Y < APaddleArena::HalfWidth - APaddleBall::Radius
            && FVector::Dist(Ball->GetActorLocation(), Car->GetActorLocation()) < 160);
        Game->ResetPractice(*Car);
        Car->Launch(FVector(1900, 0, 0));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        TapKey(*Player, EKeys::Two);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.12));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("A moving dribble keeps pace with the car"),
            ViewRoof(*Car, *Ball).bContact && Ball->GetVelocity().X > 1400);
        TapKey(*Player, EKeys::Four);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.25));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("A fast car does not overtake its launch"),
            Ball->GetActorLocation().X > Car->GetActorLocation().X + 120);
        if (FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
            FScreenshotRequest::RequestScreenshot(TEXT("FreePlayLaunch.png"), true, false);
        TapKey(*Player, EKeys::Three);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.08));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("A close pass comes back toward the moving car"), Ball->GetVelocity().X < 0);
        Game->ResetPractice(*Car);
        const auto Mouth = APaddleArena::GoalAt(Game->GetArena()->GetMap(), 0.);
        Ball->ResetTo(FVector(4700., Mouth.CenterY, Mouth.Base + 140.));
        Ball->Launch(FVector(1800., 0., 0.));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .65));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Scoring starts the Free Play delay"), Game->IsFreePlayGoalPending());
        TapKey(*Player, EKeys::Four);
        TestFalse(TEXT("Ball shortcut skips the delay"), Game->IsFreePlayGoalPending());
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .85));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Launch survives the previous goal's reset time"), Ball->GetActorLocation().Z > 300.);
        Player->Bindings = SavedBindings;
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleKeyboardTest, "PaddleLeague.Settings.KeyboardAndAudio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleKeyboardTest::RunTest(const FString& Parameters)
{
    using FPlayer = APaddlePlayerController;
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<FPlayer>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = P ? P->GetPawn<APaddleCar>() : nullptr;
    if (!Car || P->IsControlsMenuOpen() || P->IsHome()) return false;
    const auto OriginalSlot = P->BindingsSlot;
    const auto OriginalKeys = P->KeyboardBindings;
    const auto OriginalPreferences = P->Preferences;
    const int32 Row = P->SelectedRow, Section = P->MenuSection;
    P->BindingsSlot = TEXT("PaddleKeyboardTest-") + FGuid::NewGuid().ToString();
    World->GetAuthGameMode<APaddleGameMode>()->ResetPractice(*Car);
    TapKey(*P, EKeys::Escape);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Enter);
    P->SelectMenuSection(0);
    P->ActivateMenuRow(FPlayer::ControlCount);
    TestEqual(TEXT("Primary throttle"), P->EditingKey(0), EKeys::W);
    TapKey(*P, EKeys::SpaceBar);
    TestEqual(TEXT("Secondary throttle"), P->EditingKey(0), EKeys::Up);
    P->SelectDevice(FPlayer::EDevice::Keyboard);
    P->ActivateMenuRow(0);
    TapKey(*P, EKeys::S);
    TestTrue(TEXT("Shared binding requires confirmation"), P->IsCapturingBinding());
    TapKey(*P, EKeys::Escape);
    TestEqual(TEXT("Cancel preserves throttle"), P->EditingKey(0), EKeys::W);
    P->ActivateMenuRow(0);
    TapKey(*P, EKeys::I);
    TestEqual(TEXT("Changing throttle preserves pitch"), P->EditingKey(int32(EPaddleControl::PitchDown)), EKeys::W);
    P->ActivateMenuRow(int32(EPaddleControl::Jump));
    TapKey(*P, EKeys::J);
    P->SelectMenuSection(FPlayer::InterfaceTab);
    TapKey(*P, EKeys::Tab);
    TestEqual(TEXT("Audio follows interface"), P->GetSelectedRow(), int32(FPlayer::MasterRow));
    FPaddlePreferences Legacy;
    Legacy.Volume = {70, 82, 34, 0};
    Legacy.Clamp();
    TestTrue(TEXT("Old mix keeps muted spectators"), Legacy.Volume == TArray<int32>({70, 82, 34, 0, 0, FPaddlePreferences::DefaultMusic}));
    P->SetVolume(FPlayer::MasterRow, 70);
    P->SetVolume(FPlayer::EffectsRow, 34);
    P->SetVolume(FPlayer::AmbienceRow, 65);
    TapKey(*P, EKeys::Down);
    TestEqual(TEXT("Crowd is selectable"), P->GetSelectedRow(), int32(FPlayer::CrowdRow));
    P->SetVolume(FPlayer::CrowdRow, 5);
    TapKey(*P, EKeys::Left);
    P->LoadSettings();
    TestEqual(TEXT("Master persists"), P->Preferences.Volume[0], 70);
    TestEqual(TEXT("Effects persist"), P->Preferences.Volume[2], 34);
    TestEqual(TEXT("Ambience persists separately"), P->Preferences.Volume[3], 65);
    TestEqual(TEXT("Crowd mute persists"), P->Preferences.Volume[4], 0);
    TestEqual(TEXT("Keyboard persists"), P->EditingKey(0), EKeys::I);
    P->ActivateMenuRow(FPlayer::ControlCount);
    TestEqual(TEXT("Audio reset"), P->Preferences.Volume[2], 100);
    TestEqual(TEXT("Crowd reset"), P->Preferences.Volume[4], 100);
    TestEqual(TEXT("Audio reset preserves keys"), P->EditingKey(0), EKeys::I);
    TapKey(*P, EKeys::Escape);
    TapKey(*P, EKeys::Escape);
    SendKey(*P, EKeys::W, IE_Pressed);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .06));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this]
    {
        TestEqual(TEXT("Old throttle no longer drives"), Car->GetInputAxisValue(TEXT("Throttle")), 0.f);
        SendKey(*P, EKeys::W, IE_Released);
        SendKey(*P, EKeys::I, IE_Pressed);
        SendKey(*P, EKeys::J, IE_Pressed);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .16));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=,this]
    {
        TestEqual(TEXT("Remapped throttle drives"), Car->GetInputAxisValue(TEXT("Throttle")), 1.f);
        TestEqual(TEXT("Jump hold follows reassignment"), Car->GetInputAxisValue(TEXT("JumpHold")), 1.f);
        TestTrue(TEXT("New jump key launches car"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 40.);
        SendKey(*P, EKeys::I, IE_Released);
        SendKey(*P, EKeys::J, IE_Released);
        UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
        P->BindingsSlot = OriginalSlot;
        P->KeyboardBindings = OriginalKeys;
        P->Preferences = OriginalPreferences;
        P->MenuSection = Section;
        P->SelectedRow = Row;
        P->FlushPressedKeys();
        P->ApplyKeyboard();
        P->ApplyAudio();
        World->GetAuthGameMode<APaddleGameMode>()->ResetPractice(*Car);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleStickResponseTest, "PaddleLeague.Settings.StickResponse",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleStickResponseTest::RunTest(const FString& Parameters)
{
    FPaddlePreferences P;
    TestTrue(TEXT("Default axes retain independent dead zones"),
        P.StickResponse({-.5,.32},false).Equals({-1./6.,0},.0001));
    P.SteeringSensitivity = 200;
    P.AerialSensitivity = 150;
    TestTrue(TEXT("Steering and aerial gains are independent"),
        P.StickResponse({.6,0},false).Equals({2./3.,0},.0001)
        && P.StickResponse({.6,0},true).Equals({.5,0},.0001));
    TestTrue(TEXT("Aerial gain saturates without reversing"), P.StickResponse({-1,1},true).Equals({-1,1},.0001));
    P.StickShape = EPaddleStickShape::Circular;
    TestTrue(TEXT("Radial dead zone rejects drift"), P.StickResponse({.2,.2},false).IsZero());
    TestTrue(TEXT("Circular preserves diagonal direction at full travel"),
        P.StickResponse({-.8,.6},true).Equals({-.8,.6},.0001));
    P.StickShape = EPaddleStickShape::Square;
    TestTrue(TEXT("Square extends the diagonal, preserving direction"),
        P.StickResponse({-.8,.6},true).Equals({-1,.75},.0001));
    P.DeadZonePercent = 0;
    P.AerialSensitivity = 100;
    TestTrue(TEXT("Square interpolates and has a stable centre"),
        P.StickResponse({0,0},true).IsZero() && P.StickResponse({.3,.4},true).Equals({.375,.5},.0001));
    P.SteeringSensitivity = 305;
    P.AerialSensitivity = 0;
    P.StickShape = EPaddleStickShape::Count;
    P.Clamp();
    TestTrue(TEXT("Invalid settings stay in range"), P.SteeringSensitivity == 300 && P.AerialSensitivity == 100
        && P.StickShape == EPaddleStickShape::PerAxis);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleControllerTest, "PaddleLeague.Practice.ControllerBindings",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleControllerTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddlePlayerController* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("The controller drives the practice car"), Car))
    {
        return false;
    }

    const FVector CarStart = Car->GetActorLocation();
    const FString OriginalSlot = Player->BindingsSlot;
    const TArray<FKey> OriginalBindings = Player->Bindings;
    const int32 OriginalRow = Player->GetSelectedRow();
    const FPaddlePreferences SavedPreferences = Player->Preferences;
    Player->Preferences = {};
    Player->BindingsSlot = TEXT("PaddleControllerTest-") + FGuid::NewGuid().ToString();
    Player->SelectedRow = APaddlePlayerController::ControlCount - 1;

    TapKey(*Player, EKeys::Gamepad_Special_Right);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    TestTrue(TEXT("The controller menu pauses practice"), Player->IsControlsMenuOpen() && World->IsPaused());
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    TArray<FKey> ExpectedDefaults = {
        EKeys::Gamepad_RightTriggerAxis, EKeys::Gamepad_LeftTriggerAxis,
        EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right,
        EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_Special_Left,
        EKeys::Gamepad_RightShoulder, EKeys::Gamepad_FaceButton_Bottom,
        EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Up, EKeys::Invalid,
        EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick,
        EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_FaceButton_Left
    };
    ExpectedDefaults.SetNum(2 * APaddlePlayerController::ControlCount);
    TestTrue(TEXT("Fresh controller uses the full default layout"),
        GetDefault<APaddlePlayerController>()->Bindings == ExpectedDefaults);
    TestTrue(TEXT("Restore defaults uses the full default layout"), Player->Bindings == ExpectedDefaults);
    Player->SelectMenuRow(int32(EPaddleControl::PitchUp));
    TestEqual(TEXT("Air bindings share the Controls tab"), Player->GetMenuSection(), int32(APaddlePlayerController::ControlsTab));
    const int32 FirstAirRow = Player->GetSelectedRow();
    SendAxis(*Player, EKeys::Gamepad_LeftX, .64f);
    SendAxis(*Player, EKeys::Gamepad_LeftY, -.95f);
    Player->ProcessMenuStick();
    Player->ProcessMenuStick();
    TestTrue(TEXT("Dominant vertical flick moves once and stays on the same tab"),
        Player->GetMenuSection() == APaddlePlayerController::ControlsTab && Player->GetSelectedRow() == FirstAirRow + 1);
    Player->NextStickStep = 0;
    Player->ProcessMenuStick();
    TestEqual(TEXT("Holding repeats after the delay"), Player->GetSelectedRow(), FirstAirRow + 2);
    SendAxis(*Player, EKeys::Gamepad_LeftX, 0);
    SendAxis(*Player, EKeys::Gamepad_LeftY, .95f);
    Player->ProcessMenuStick();
    TestEqual(TEXT("A clean reversal needs no extra neutral sample"), Player->GetSelectedRow(), FirstAirRow + 1);
    SendAxis(*Player, EKeys::Gamepad_LeftY, 0);
    Player->SelectMenuRow(int32(EPaddleControl::PitchUp));
    using FDevice = APaddlePlayerController::EDevice;
    SendAxis(*Player, EKeys::Gamepad_LeftX, 0.85f);
    SendAxis(*Player, EKeys::Gamepad_LeftX, 0.0f);
    TestTrue(TEXT("The left stick picks the Backup slot on the same tab"),
        Player->GetMenuSection() == APaddlePlayerController::ControlsTab && Player->BindingDevice == FDevice::AlternateGamepad);
    TapKey(*Player, EKeys::Gamepad_DPad_Left);
    TestTrue(TEXT("D-pad left returns to the Main slot"),
        Player->GetMenuSection() == APaddlePlayerController::ControlsTab && Player->BindingDevice == FDevice::Gamepad);
    TapKey(*Player, EKeys::Gamepad_RightShoulder);
    TestEqual(TEXT("The right shoulder opens Camera"), Player->GetMenuSection(), int32(APaddlePlayerController::CameraTab));
    TapKey(*Player, EKeys::Gamepad_LeftShoulder);
    TestTrue(TEXT("The left shoulder returns to the first binding"),
        Player->GetMenuSection() == APaddlePlayerController::ControlsTab && Player->GetSelectedRow() == 0);
    TapKey(*Player, EKeys::Down);
    TestTrue(TEXT("A keyboard key shows keyboard bindings in the same slot"),
        Player->BindingDevice == FDevice::Keyboard && Player->GetSelectedRow() == 1);
    TapKey(*Player, EKeys::Right);
    SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, .3f);
    TestEqual(TEXT("A light trigger touch leaves the keyboard table"), Player->BindingDevice, FDevice::Alternate);
    SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.f);
    TapKey(*Player, EKeys::Gamepad_DPad_Up);
    TestTrue(TEXT("A controller button shows controller bindings in the same slot"),
        Player->BindingDevice == FDevice::AlternateGamepad && Player->GetSelectedRow() == 0);
    TapKey(*Player, EKeys::Gamepad_DPad_Left);
    TapKey(*Player, EKeys::Gamepad_RightShoulder);
    TestEqual(TEXT("The right shoulder opens Camera"), Player->GetMenuSection(), int32(APaddlePlayerController::CameraTab));
    Player->SelectMenuRow(APaddlePlayerController::AerialSensitivityRow);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    SendAxis(*Player, EKeys::Gamepad_LeftX, .8f);
    SendAxis(*Player, EKeys::Gamepad_LeftY, -.6f);
    Player->ProcessMenuStick();
    TestTrue(TEXT("Testing the left stick keeps focus and settings stable"),
        Player->IsTestingStick() && Player->GetMenuStick().Equals({.8,-.6},.001)
        && Player->GetSelectedRow() == APaddlePlayerController::AerialSensitivityRow && Player->Preferences.AerialSensitivity == 100);
    TapKey(*Player, EKeys::Gamepad_DPad_Right);
    TestEqual(TEXT("D-pad tunes during preview"), Player->Preferences.AerialSensitivity, 105);
    TapKey(*Player, EKeys::Gamepad_DPad_Left);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
    Player->ProcessMenuStick();
    TestTrue(TEXT("Back exits preview and suppresses held stick"), !Player->IsTestingStick()
        && Player->GetMenuStick().IsZero() && Player->IsControlsMenuOpen());
    SendAxis(*Player, EKeys::Gamepad_LeftX, 0.f);
    SendAxis(*Player, EKeys::Gamepad_LeftY, 0.f);
    Player->SelectMenuRow(int32(EPaddleControl::PitchUp));
    for (int32 Row = Player->GetSelectedRow(); Row < static_cast<int32>(EPaddleControl::AirRoll); ++Row)
    {
        TapKey(*Player, EKeys::Gamepad_DPad_Down);
    }
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
    TestEqual(TEXT("The unbound modifier can be assigned"), Player->GetBinding(EPaddleControl::AirRoll), EKeys::Gamepad_FaceButton_Right);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Top);
    TestEqual(TEXT("Y clears the selected gamepad action"), Player->GetBinding(EPaddleControl::AirRoll), EKeys::Invalid);

    const auto Confirm = EKeys::Gamepad_FaceButton_Bottom;
    TapKey(*Player, Confirm);
    TapKey(*Player, EKeys::Gamepad_LeftShoulder);
    TestTrue(TEXT("L1 offers a choice before editing"), Player->HasGamepadConflict() && Player->Bindings == ExpectedDefaults);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
    TestTrue(TEXT("Cancel keeps both bindings"), !Player->IsCapturingBinding() && Player->Bindings == ExpectedDefaults);
    TapKey(*Player, Confirm);
    TapKey(*Player, EKeys::Gamepad_LeftShoulder);
    TapKey(*Player, Confirm);
    TestTrue(TEXT("L1 shares powerslide and air roll"), Player->GetBinding(EPaddleControl::Powerslide) == EKeys::Gamepad_LeftShoulder
        && Player->GetBinding(EPaddleControl::AirRoll) == EKeys::Gamepad_LeftShoulder);
    TapKey(*Player, Confirm);
    SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, .8f);
    SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, .9f);
    TestTrue(TEXT("Holding L2 cannot resolve its own conflict"), Player->HasGamepadConflict());
    SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.f);
    TapKey(*Player, Confirm);
    Player->Bindings = ExpectedDefaults;
    Player->LoadSettings();
    TestTrue(TEXT("L2 shares reverse and air roll after reload"), Player->GetBinding(EPaddleControl::Reverse) == EKeys::Gamepad_LeftTriggerAxis
        && Player->GetBinding(EPaddleControl::AirRoll) == EKeys::Gamepad_LeftTriggerAxis
        && Player->GetBinding(EPaddleControl::Powerslide) == EKeys::Gamepad_LeftShoulder);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Top);
    TestTrue(TEXT("Clearing a shared action preserves its partner"), Player->Bindings == ExpectedDefaults);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Top);
    TestEqual(TEXT("Two bindings can be cleared"), Player->GetBinding(EPaddleControl::AirRollLeft), EKeys::Invalid);
    Player->SelectMenuSection(APaddlePlayerController::ControlsTab);
    TapKey(*Player, EKeys::Gamepad_Special_Right);

    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Player]
        {
            SendAxis(*Player, EKeys::Gamepad_RightTriggerAxis, 0.8f);
            SendAxis(*Player, EKeys::Gamepad_LeftX, 0.32f);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.05f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player]
        {
            TestEqual(TEXT("The default stick dead zone ignores 32% deflection"),
                Player->GetGamepadValue(EPaddleControl::SteerRight), 0.0f);
            SendAxis(*Player, EKeys::Gamepad_LeftX, 0.50f);
            SendAxis(*Player, EKeys::Gamepad_LeftY, 0.50f);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.35f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, CarStart]
        {
            const float Steering = Player->GetGamepadValue(EPaddleControl::SteerRight);
            TestTrue(FString::Printf(TEXT("Half stick gives one-sixth steering past the 40%% dead zone (%.3f)"), Steering),
                FMath::IsNearlyEqual(Steering, 1.f / 6.f, 0.001f));
            {
                TGuardValue<int32> Ground(Player->Preferences.SteeringSensitivity, 200);
                TGuardValue<int32> Air(Player->Preferences.AerialSensitivity, 150);
                TestTrue(TEXT("Steering switches gain in flight"),
                    FMath::IsNearlyEqual(Player->GetGamepadValue(EPaddleControl::SteerRight), 1.f/3.f, .001f)
                    && FMath::IsNearlyEqual(Player->GetGamepadValue(EPaddleControl::SteerRight,true), .25f, .001f));
                TGuardValue<EPaddleStickShape> Shape(Player->Preferences.StickShape, EPaddleStickShape::Square);
                TGuardValue<FKey> Roll(Player->Bindings[int32(EPaddleControl::AirRollRight)], EKeys::Gamepad_LeftStick_Right);
                const float Pitch = Player->GetGamepadValue(EPaddleControl::PitchDown);
                TestTrue(TEXT("Square uses both raw axes for pitch, yaw and remapped roll"),
                    FMath::IsNearlyEqual(Pitch, .76777f, .001f)
                    && Player->GetGamepadValue(EPaddleControl::SteerRight,true) == Pitch
                    && Player->GetGamepadValue(EPaddleControl::AirRollRight) == Pitch);
                TestEqual(TEXT("Ground steering saturates independently"), Player->GetGamepadValue(EPaddleControl::SteerRight), 1.f);
            }
            SendAxis(*Player, EKeys::Gamepad_LeftY, 0.f);
            TestTrue(TEXT("The default right trigger drives the car"), Car->GetActorLocation().X > CarStart.X + 20.0);
            TestEqual(TEXT("Rightward deflection does not steer left"),
                Player->GetGamepadValue(EPaddleControl::SteerLeft), 0.0f);

            TapKey(*Player, EKeys::Escape);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            SendAxis(*Player, EKeys::Gamepad_RightTriggerAxis, 0.8f);
            TapKey(*Player, EKeys::Gamepad_RightTrigger);
            TestTrue(TEXT("Capture ignores a trigger held before opening the menu"), Player->IsCapturingBinding());
            TapKey(*Player, EKeys::K);
            TestTrue(TEXT("A key press during a controller capture keeps the controller table"),
                Player->IsCapturingBinding() && Player->EditingGamepad());
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.35f);
            TapKey(*Player, EKeys::Gamepad_LeftTrigger);
            TestTrue(TEXT("A small trigger movement does not finish capture"), Player->IsCapturingBinding());
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.8f);
            TestTrue(TEXT("Occupied trigger awaits confirmation"), Player->HasGamepadConflict());
            TapKey(*Player, EKeys::Gamepad_FaceButton_Left);
            TestEqual(TEXT("The newly captured input is bound"), Player->GetBinding(EPaddleControl::Accelerate),
                EKeys::Gamepad_LeftTriggerAxis);
            TestEqual(TEXT("Assigning an occupied input swaps bindings"), Player->GetBinding(EPaddleControl::Reverse),
                EKeys::Gamepad_RightTriggerAxis);

            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_LeftShoulder);
            TapKey(*Player, EKeys::SpaceBar);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            SendAxis(*Player, EKeys::Gamepad_RightY, -0.75f);
            TestEqual(TEXT("A negative stick deflection captures its direction"),
                Player->GetBinding(EPaddleControl::SteerLeft), EKeys::Gamepad_RightStick_Down);

            for (int32 Row = Player->GetSelectedRow(); Row < static_cast<int32>(EPaddleControl::Boost); ++Row)
            {
                TapKey(*Player, EKeys::Gamepad_DPad_Down);
            }
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Left);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Left); // Swap with rear view.
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_DPad_Left);
            TapKey(*Player, EKeys::Gamepad_RightThumbstick);
            TestTrue(TEXT("Right stick selects the alternate controller column"),
                Player->BindingDevice == APaddlePlayerController::EDevice::AlternateGamepad);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
            TestEqual(TEXT("Alternate Jump keeps the primary"), Player->GetBinding(EPaddleControl::Jump), EKeys::Gamepad_DPad_Left);
            TestEqual(TEXT("Alternate Jump captured"), Player->EditingKey(int32(EPaddleControl::Jump)), EKeys::Gamepad_FaceButton_Right);
            TapKey(*Player, EKeys::Gamepad_Special_Right);
            SendAxis(*Player, EKeys::Gamepad_RightY, -0.75f);
            SendKey(*Player, EKeys::Gamepad_LeftShoulder, IE_Pressed);
            SendKey(*Player, EKeys::Gamepad_FaceButton_Left, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.1f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Car]
        {
            TestEqual(TEXT("The new button drives the accelerate action"),
                Player->GetGamepadValue(EPaddleControl::Accelerate), 1.0f);
            TestEqual(TEXT("A newly assigned axis waits for neutral before resuming"),
                Player->GetGamepadValue(EPaddleControl::SteerLeft), 0.0f);
            TestTrue(TEXT("A remapped gamepad button activates boost"), Car->IsBoosting());
            SendKey(*Player, EKeys::Gamepad_FaceButton_Left, IE_Released);

            SendAxis(*Player, EKeys::Gamepad_RightY, 0.0f);
            SendAxis(*Player, EKeys::Gamepad_RightY, -0.75f);

            const auto SpawnController = [World](const FString& Slot)
            {
                const FTransform SpawnTransform = FTransform::Identity;
                APaddlePlayerController* Controller = World->SpawnActorDeferred<APaddlePlayerController>(
                    APaddlePlayerController::StaticClass(), SpawnTransform);
                if (Controller)
                {
                    Controller->BindingsSlot = Slot;
                    Controller->FinishSpawning(SpawnTransform);
                }
                return Controller;
            };
            const FPaddlePreferences Original = Player->Preferences;
            const int32 Row = Player->SelectedRow;
            const int32 Section = Player->MenuSection;
            Player->Preferences = {};
            Player->SelectMenuSection(APaddlePlayerController::CameraTab);
            using FPlayer = APaddlePlayerController;
            const auto CheckViewDefaults = [this](const FPaddleCameraSettings& Camera, int32 DeadZone)
            {
                TestTrue(TEXT("Custom camera framing"), Camera.CameraPresetIndex() == INDEX_NONE
                    && Camera.FieldOfView == 110 && Camera.Distance == 270 && Camera.CameraHeight == 100 && Camera.CameraAngle == -3);
                TestTrue(TEXT("Camera movement and toggle defaults"), Camera.BallCamStiffness == 40
                    && Camera.SwivelSpeed == 70 && Camera.TransitionSpeed == 15 && Camera.bInvertSwivel
                    && !Camera.bCameraShake && !Camera.bHoldBallCam && !Camera.bHoldPadBallCam);
                TestTrue(TEXT("Respawn timing defaults"), Camera.DemoTime == 0 && Camera.PreviewTime == 25 && Camera.PreviewChangeTime == 10);
                TestEqual(TEXT("Default stick dead zone"), Camera.DeadZonePercent, DeadZone);
                TestTrue(TEXT("Default stick response"), Camera.SteeringSensitivity == 100 && Camera.AerialSensitivity == 100
                    && Camera.StickShape == EPaddleStickShape::PerAxis);
            };
            // The struct keeps the 40% that old saves rely on. Restore defaults uses the retail 20%.
            CheckViewDefaults(Player->Preferences, 40);
            Player->AdjustPreference(FPlayer::CameraPresetRow, 1);
            TestEqual(TEXT("Default preset FOV"), Player->Preferences.FieldOfView, 90);
            Player->AdjustPreference(FPlayer::CameraPresetRow, 1);
            TestEqual(TEXT("Balanced preset FOV"), Player->Preferences.FieldOfView, 100);
            Player->AdjustPreference(FPlayer::CameraPresetRow, 1);
            TestEqual(TEXT("Wide preset height"), Player->Preferences.CameraHeight, 110);
            Player->AdjustPreference(FPlayer::CameraPresetRow, 1);
            TestEqual(TEXT("Legacy preset distance"), Player->Preferences.Distance, 260);
            Player->AdjustPreference(FPlayer::CameraPresetRow, 1);
            TestTrue(TEXT("Modern enables keyboard hold only"), Player->Preferences.Distance == 290
                && Player->Preferences.bHoldBallCam && !Player->Preferences.bHoldPadBallCam);
            Player->AdjustPreference(FPlayer::CameraPresetRow, 1);
            TestTrue(TEXT("Custom keeps the last framing"), Player->Preferences.CameraPresetIndex() == INDEX_NONE && Player->Preferences.Distance == 290);
            Player->AdjustPreference(FPlayer::InvertRow, 1);
            Player->AdjustPreference(FPlayer::SteeringSensitivityRow, 1);
            Player->AdjustPreference(FPlayer::AerialSensitivityRow, 1);
            Player->AdjustPreference(FPlayer::StickShapeRow, 1);
            // Camera and Controller each restore only their own rows.
            Player->SelectMenuSection(FPlayer::CameraTab);
            Player->ActivateMenuRow(FPlayer::ControlCount);
            TestTrue(TEXT("Camera reset restores the camera"), Player->Preferences.CameraPresetIndex() == INDEX_NONE
                && Player->Preferences.Distance == 270 && Player->Preferences.bInvertSwivel);
            TestTrue(TEXT("Camera reset keeps the stick settings"), Player->Preferences.SteeringSensitivity != 100
                && Player->Preferences.AerialSensitivity != 100 && Player->Preferences.StickShape != EPaddleStickShape::PerAxis);
            Player->SelectMenuSection(FPlayer::ControllerTab);
            Player->ActivateMenuRow(FPlayer::ControlCount);
            CheckViewDefaults(Player->Preferences, FPaddleCameraSettings::FreshDeadZone);
            Player->AdjustPreference(FPlayer::DistanceRow, 1);
            Player->AdjustPreference(FPlayer::FieldOfViewRow, -1);
            Player->AdjustPreference(FPlayer::DeadZoneRow, -1);
            Player->AdjustPreference(FPlayer::SteeringSensitivityRow, 1);
            Player->AdjustPreference(FPlayer::AerialSensitivityRow, 1);
            Player->AdjustPreference(FPlayer::AerialSensitivityRow, 1);
            Player->AdjustPreference(FPlayer::StickShapeRow, -1);
            Player->AdjustPreference(FPlayer::BallCamStiffnessRow, 1);
            Player->AdjustPreference(FPlayer::HeightRow, 1);
            Player->AdjustPreference(FPlayer::AngleRow, -1);
            Player->AdjustPreference(FPlayer::SwivelRow, 1);
            Player->AdjustPreference(FPlayer::TransitionRow, 1);
            Player->AdjustPreference(FPlayer::InvertRow, 1);
            Player->AdjustPreference(FPlayer::DemoRow, 1);
            TestEqual(TEXT("Edited preset is custom"), Player->Preferences.CameraPresetIndex(), INDEX_NONE);
            FMinimalViewInfo View;
            Car->CalcCamera(0.1f, View);
            TestTrue(TEXT("Selected FOV plus speed bonus"), View.FOV >= 109.f && View.FOV <= 119.f);
            Player->Preferences = Original;
            Player->SelectedRow = Row;
            Player->MenuSection = Section;
            APaddlePlayerController* Reloaded = SpawnController(Player->BindingsSlot);
            if (TestNotNull(TEXT("A new player controller can load the saved bindings"), Reloaded))
            {
                TestEqual(TEXT("Saved controller button is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::Accelerate), EKeys::Gamepad_LeftShoulder);
                const auto& P = Reloaded->GetPreferences();
                TestTrue(TEXT("Camera framing persists"), P.Distance == 280 && P.FieldOfView == 109 && P.CameraHeight == 110 && P.CameraAngle == -4);
                TestTrue(TEXT("Independent gains and square response persist"), P.SteeringSensitivity == 105
                    && P.AerialSensitivity == 110 && P.StickShape == EPaddleStickShape::Square);
                TestTrue(TEXT("Stick and speed settings persist"), P.DeadZonePercent == 18 && P.BallCamStiffness == 45
                    && P.TransitionSpeed == 16 && P.SwivelSpeed == 71 && !P.bInvertSwivel && P.DemoTime == 5);
                TestEqual(TEXT("Saved analog stick direction is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::SteerLeft), EKeys::Gamepad_RightStick_Down);
                TestEqual(TEXT("A remapped boost button is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::Boost), EKeys::Gamepad_FaceButton_Left);
                TestEqual(TEXT("A remapped jump button is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::Jump), EKeys::Gamepad_DPad_Left);
                Reloaded->SelectDevice(APaddlePlayerController::EDevice::AlternateGamepad);
                TestEqual(TEXT("Alternate Jump survives reload"), Reloaded->EditingKey(int32(EPaddleControl::Jump)), EKeys::Gamepad_FaceButton_Right);
                TestEqual(TEXT("Clearing a binding survives save and reload"),
                    Reloaded->GetBinding(EPaddleControl::AirRoll), EKeys::Invalid);
                TestEqual(TEXT("Multiple unbound controls survive save and reload"),
                    Reloaded->GetBinding(EPaddleControl::AirRollLeft), EKeys::Invalid);
                Reloaded->SelectMenuRow(int32(EPaddleControl::Jump));
                Reloaded->SelectDevice(APaddlePlayerController::EDevice::Gamepad);
                Reloaded->ClearSelectedBinding();
                Reloaded->LoadSettings();
                TestEqual(TEXT("Primary Jump can be cleared independently"), Reloaded->GetBinding(EPaddleControl::Jump), EKeys::Invalid);
                Reloaded->SelectDevice(APaddlePlayerController::EDevice::AlternateGamepad);
                TestEqual(TEXT("Clearing primary preserves alternate Jump"), Reloaded->EditingKey(int32(EPaddleControl::Jump)), EKeys::Gamepad_FaceButton_Right);
                Reloaded->ClearSelectedBinding();
                TestFalse(TEXT("Clearing alternate releases button for shortcuts"), Reloaded->IsBoundToControl(EKeys::Gamepad_FaceButton_Right));
                Reloaded->Destroy();
            }
            // A new profile starts at the retail 20% dead zone. A profile saved on the old 40% default keeps it,
            // even though saves leave out values equal to the default.
            const FString FreshSlot = TEXT("PaddleFreshDeadZone-") + FGuid::NewGuid().ToString();
            if (APaddlePlayerController* Fresh = SpawnController(FreshSlot))
            {
                TestEqual(TEXT("A new profile uses the 20% dead zone"), Fresh->GetPreferences().DeadZonePercent, FPaddleCameraSettings::FreshDeadZone);
                Fresh->Destroy();
            }
            auto* OldSave = NewObject<UPaddleControllerSave>();
            OldSave->Preferences = {};
            if (TestTrue(TEXT("Write a save on the old default"), UGameplayStatics::SaveGameToSlot(OldSave, FreshSlot, 0)))
            {
                if (APaddlePlayerController* Old = SpawnController(FreshSlot))
                {
                    TestEqual(TEXT("An older profile keeps its 40% dead zone"), Old->GetPreferences().DeadZonePercent, 40);
                    Old->Destroy();
                }
                UGameplayStatics::DeleteGameInSlot(FreshSlot, 0);
            }

            const FString LegacySlot = Player->BindingsSlot + TEXT("-legacy");
            UPaddleControllerSave* Legacy = NewObject<UPaddleControllerSave>();
            Legacy->Bindings = Player->Bindings;
            Legacy->Bindings.SetNum(static_cast<int32>(EPaddleControl::Boost));
            Legacy->Bindings[static_cast<int32>(EPaddleControl::Powerslide)] = EKeys::Gamepad_RightShoulder;
            if (TestTrue(TEXT("The test can create a pre-boost save"), UGameplayStatics::SaveGameToSlot(Legacy, LegacySlot, 0)))
            {
                Reloaded = SpawnController(LegacySlot);
                if (TestNotNull(TEXT("A player controller can load the pre-boost save"), Reloaded))
                {
                    TestEqual(TEXT("The former brake binding carries over to powerslide"),
                        Reloaded->GetBinding(EPaddleControl::Powerslide), EKeys::Gamepad_RightShoulder);
                    TestEqual(TEXT("The existing steering binding is preserved"),
                        Reloaded->GetBinding(EPaddleControl::SteerLeft), EKeys::Gamepad_RightStick_Down);
                    TestEqual(TEXT("Boost gets a free button when its default is taken"),
                        Reloaded->GetBinding(EPaddleControl::Boost), EKeys::Gamepad_DPad_Up);
                    TestEqual(TEXT("Legacy saves leave the modifier unbound"),
                        Reloaded->GetBinding(EPaddleControl::AirRoll), EKeys::Invalid);
                    Reloaded->Destroy();
                }
            }
            Legacy->Bindings = Player->Bindings;
            Legacy->Bindings.SetNum(static_cast<int32>(EPaddleControl::Jump));
            Legacy->Bindings[static_cast<int32>(EPaddleControl::Powerslide)] = EKeys::Gamepad_FaceButton_Bottom;
            if (TestTrue(TEXT("The test can create a pre-jump save"), UGameplayStatics::SaveGameToSlot(Legacy, LegacySlot, 0)))
            {
                Reloaded = SpawnController(LegacySlot);
                if (TestNotNull(TEXT("A player controller can load the pre-jump save"), Reloaded))
                {
                    TestEqual(TEXT("The existing boost binding is preserved"),
                        Reloaded->GetBinding(EPaddleControl::Boost), EKeys::Gamepad_FaceButton_Left);
                    TestEqual(TEXT("Jump gets a free button when its default is taken"),
                        Reloaded->GetBinding(EPaddleControl::Jump), EKeys::Gamepad_RightShoulder);
                    Reloaded->Destroy();
                }
            }
            UGameplayStatics::DeleteGameInSlot(LegacySlot, 0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.1f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player]
        {
            TestTrue(TEXT("The reassigned stick responds after returning to neutral"),
                Player->GetGamepadValue(EPaddleControl::SteerLeft) > 0.5f);
            SendKey(*Player, EKeys::Gamepad_LeftShoulder, IE_Released);
            SendAxis(*Player, EKeys::Gamepad_RightY, 0.0f);
            SendKey(*Player, EKeys::Gamepad_Special_Left, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, CarStart]
        {
            TestTrue(TEXT("The gamepad reset returns the car to its starting position"),
                Car->GetActorLocation().Equals(CarStart, 10.0));
            SendKey(*Player, EKeys::Gamepad_Special_Left, IE_Released);
            SendKey(*Player, EKeys::Gamepad_DPad_Left, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car]
        {
            TestTrue(TEXT("A remapped gamepad button jumps"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 55.0);
            SendKey(*Player, EKeys::Gamepad_FaceButton_Right, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .04f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Player]
        {
            SendKey(*Player, EKeys::Gamepad_DPad_Left, IE_Released);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .04f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, ExpectedDefaults]
        {
            TestEqual(TEXT("Alternate Jump holds after primary release"), Player->GetGamepadValue(EPaddleControl::Jump), 1.f);
            TestTrue(TEXT("Overlapping jump buttons preserve the flip"), Car->HasFlipOrJump());
            SendKey(*Player, EKeys::Gamepad_FaceButton_Right, IE_Released);
            Player->Bindings = ExpectedDefaults;
            Player->Bindings[int32(EPaddleControl::AirRoll)] = EKeys::Gamepad_LeftTriggerAxis;
            // The earlier swap left this trigger held across the settings menu.
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.f);
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, .7f);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .05f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player]
        {
            const float Reverse = Player->GetGamepadValue(EPaddleControl::Reverse);
            TestTrue(FString::Printf(TEXT("Shared trigger retains partial reverse (%.3f)"), Reverse), Reverse > .5f && Reverse < 1.f);
            TestEqual(TEXT("Air roll reads the same trigger"), Player->GetGamepadValue(EPaddleControl::AirRoll), Reverse);
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.f);
            Player->Bindings[int32(EPaddleControl::AirRoll)] = EKeys::Gamepad_LeftShoulder;
            SendKey(*Player, EKeys::Gamepad_LeftShoulder, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .05f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Car, OriginalBindings, OriginalRow, OriginalSlot, SavedPreferences]
        {
            TestTrue(TEXT("Both actions read the held shoulder"), Player->GetGamepadValue(EPaddleControl::Powerslide) == 1.f
                && Player->GetGamepadValue(EPaddleControl::AirRoll) == 1.f);
            SendKey(*Player, EKeys::Gamepad_LeftShoulder, IE_Released);
            World->GetAuthGameMode<APaddleGameMode>()->ResetPractice(*Car);
            Player->FlushPressedKeys();
            UGameplayStatics::DeleteGameInSlot(Player->BindingsSlot, 0);
            Player->BindingsSlot = OriginalSlot;
            Player->Bindings = OriginalBindings;
            Player->Preferences = SavedPreferences;
            Player->SelectedRow = OriginalRow;
            return true;
        }));

    return true;
}

namespace
{
    // What a wall run shows, gathered frame by frame.
    struct FWallViewTrack
    {
        int32 Captured = 0;
        uint64 LastCaptureFrame = 0;
        FString PendingImage;
        double Began = -1.0;
        double StageAt = -1.0;
        double Settled = -1.0;
        int32 Stage = 0;
        bool bWall = false;
        bool bRoof = false;
        bool bShot = false;
        // Ball aim and car framing. Car position is in fractions of the half frame, negative is low.
        double AimError = 0.0;
        double BallFrame = 0.0;
        double Roll = 0.0;
        double CarHigh = -1.0;
        double CarLow = 0.0;
        double CarWide = 0.0;
        // Glide side and size.
        FVector Side = FVector::ZeroVector;
        int32 Flips = 0;
        int32 Choices = 0;
        double Glide = 0.0;
        TArray<double> GlideSeries;
        // Camera motion relative to the car, and turn of the view.
        bool bLast = false;
        bool bLastStep = false;
        FVector LastOffset = FVector::ZeroVector;
        FVector LastStep = FVector::ZeroVector;
        FVector LastAim = FVector::ZeroVector;
        double OffsetSpeed = 0.0;
        double OffsetJolt = 0.0;
        double TurnRate = 0.0;
        // Fading.
        TArray<double> Opacity;
        double OpacityDrop = 0.0;
        double DropAllowed = 0.0;
        int32 Faded = 0;
        int32 FarFaded = 0;
        int32 CeilingFaded = 0;
        int32 Hidden = 0;
        double Blocked = 0.0;
        double BallBlocked = 0.0;
        FString FirstBlock;
        FString FastestAt;
        FString LowestAt;
        // The old cut point: the camera crossing the plane of the wall's playing face.
        int32 Crossings = 0;
        double LastPlane = 0.0;
        int32 Frames = 0;
        // How far the eye travels: the largest |X| and |Y|, the diagonal (|X| + |Y|) / sqrt 2 and the height.
        double MaxX = 0.0;
        double MaxY = 0.0;
        double MaxDiagonal = 0.0;
        double MaxZ = 0.0;
        // The smallest distance from the eye to the recessed room's inner faces.
        double MinMargin = 1e9;
    };

    void TrackWallView(FWallViewTrack& Track, const FMinimalViewInfo& View, const APaddleCar& Car, const APaddleBall& Ball,
        const APaddleCourtStyle& Style, double DeltaSeconds, const FVector& Face, const FVector& Outward)
    {
        const FPaddleSightFade& Fade = Style.GetSightFade();
        const FVector Eye = View.Location;
        const FVector BallAt = Ball.GetActorLocation();
        const FVector CarAt = Car.GetActorLocation();
        const FVector Aim = View.Rotation.Vector();
        ++Track.Frames;
        Track.MaxX = FMath::Max(Track.MaxX, FMath::Abs(Eye.X));
        Track.MaxY = FMath::Max(Track.MaxY, FMath::Abs(Eye.Y));
        Track.MaxDiagonal = FMath::Max(Track.MaxDiagonal, (FMath::Abs(Eye.X) + FMath::Abs(Eye.Y)) / UE_SQRT_2);
        Track.MaxZ = FMath::Max(Track.MaxZ, Eye.Z);
        Track.MinMargin = FMath::Min(Track.MinMargin, Style.ViewMargin(Eye));
        Track.AimError = FMath::Max(Track.AimError,
            FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Aim, (BallAt - Eye).GetSafeNormal()), -1.0, 1.0))));
        {
            const FVector BallLocal = View.Rotation.UnrotateVector(BallAt - Eye);
            const double Half = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * FMath::Max(1.0, BallLocal.X);
            Track.BallFrame = FMath::Max(Track.BallFrame, BallLocal.X > 0.0 ? FMath::Max(FMath::Abs(BallLocal.Y) / Half, FMath::Abs(BallLocal.Z) / (Half * 9.0 / 16.0)) : 9.0);
        }
        Track.Roll = FMath::Max(Track.Roll, FMath::Abs(View.Rotation.Roll));
        const FVector Local = View.Rotation.UnrotateVector(CarAt - Eye);
        const double Width = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * FMath::Max(1.0, Local.X);
        const double Height = Local.Z / (Width * 9.0 / 16.0);
        Track.CarHigh = FMath::Max(Track.CarHigh, Height);
        if (Height < Track.CarLow) Track.LowestAt = FString::Printf(TEXT("frame %d car %s up %s ball %s eye %s"), Track.Frames,
            *CarAt.ToCompactString(), *Car.GetActorUpVector().ToCompactString(), *(BallAt - CarAt).ToCompactString(), *(Eye - CarAt).ToCompactString());
        Track.CarLow = FMath::Min(Track.CarLow, Height);
        Track.CarWide = FMath::Max(Track.CarWide, FMath::Abs(Local.Y) / Width);

        const FVector Side = Car.GetBallCamGlideSide();
        if (!Side.IsNearlyZero())
        {
            if (Track.Side.IsNearlyZero()) ++Track.Choices;
            else if (FVector::DotProduct(Side, Track.Side) < 0.0) ++Track.Flips;
            Track.Side = Side;
        }
        Track.Glide = FMath::Max(Track.Glide, Car.GetBallCamGlide());
        Track.GlideSeries.Add(Car.GetBallCamGlide());

        const FVector Offset = Eye - CarAt;
        if (Track.bLast && DeltaSeconds > 0.0)
        {
            const FVector Step = Offset - Track.LastOffset;
            if (Step.Size() / DeltaSeconds > Track.OffsetSpeed) Track.FastestAt = FString::Printf(TEXT("frame %d step %s car %s up %s ball %s glide %.3f"),
                Track.Frames, *Step.ToCompactString(), *CarAt.ToCompactString(), *Car.GetActorUpVector().ToCompactString(), *(BallAt - CarAt).ToCompactString(), Car.GetBallCamGlide());
            Track.OffsetSpeed = FMath::Max(Track.OffsetSpeed, Step.Size() / DeltaSeconds);
            if (Track.bLastStep) Track.OffsetJolt = FMath::Max(Track.OffsetJolt, (Step - Track.LastStep).Size() / FMath::Square(DeltaSeconds));
            Track.TurnRate = FMath::Max(Track.TurnRate,
                FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Aim, Track.LastAim), -1.0, 1.0))) / DeltaSeconds);
            Track.LastStep = Step;
            Track.bLastStep = true;
        }
        Track.LastOffset = Offset;
        Track.LastAim = Aim;

        if (Track.Opacity.Num() != Fade.NumPatches())
        {
            Track.Opacity.SetNum(Fade.NumPatches());
            for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch) Track.Opacity[Patch] = Fade.GetOpacity(Patch);
        }
        int32 Faded = 0, Far = 0, Ceiling = 0;
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
        {
            const double Opacity = Fade.GetOpacity(Patch);
            Track.OpacityDrop = FMath::Max(Track.OpacityDrop, Track.Opacity[Patch] - Opacity);
            Track.Opacity[Patch] = Opacity;
            if (Opacity >= 1.0) continue;
            ++Faded;
            const FBox& Box = Fade.GetPatchBox(Patch);
            if (FVector::Dist(Fade.GetPatchFrame(Patch).TransformPositionNoScale(Box.GetCenter()), Eye) > 2667.0) ++Far;
            if (Box.Min.Z > APaddleArena::RoofHeight - 10.0) ++Ceiling;
        }
        Track.DropAllowed = FMath::Max(Track.DropAllowed, FPaddleSightFade::FadeOutRate * DeltaSeconds + 1e-6);
        Track.Faded = FMath::Max(Track.Faded, Faded);
        Track.FarFaded = FMath::Max(Track.FarFaded, Far);
        Track.CeilingFaded = FMath::Max(Track.CeilingFaded, Ceiling);
        TSet<FPrimitiveComponentId> Hidden;
        Fade.AddHidden(Hidden);
        Track.Hidden = FMath::Max(Track.Hidden, Hidden.Num());
        const bool bBallBlocked = PatchBlocks(Fade, Eye, BallAt);
        if (bBallBlocked || PatchBlocks(Fade, Eye, CarAt))
        {
            Track.Blocked += DeltaSeconds;
            Track.BallBlocked += bBallBlocked ? DeltaSeconds : 0.0;
            if (Track.FirstBlock.IsEmpty()) Track.FirstBlock = FString::Printf(TEXT("frame %d eye %s car %s ball %s"),
                Track.Frames, *Eye.ToCompactString(), *CarAt.ToCompactString(), *BallAt.ToCompactString());
        }

        const double Plane = FVector::DotProduct(Eye - Face, Outward);
        if (Track.bLast && (Plane > 0.0) != (Track.LastPlane > 0.0)) ++Track.Crossings;
        Track.LastPlane = Plane;
        Track.bLast = true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleWallViewTest, "PaddleLeague.Camera.WallView",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleWallViewTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall() || !Game->GetStyle())
    {
        AddError(TEXT("Wall view test needs a practice car, a court style and ball"));
        return false;
    }
    APaddleBall* Ball = Game->GetBall();
    APaddlePlayerController* Paddle = CastChecked<APaddlePlayerController>(Player);
    const APaddleCourtStyle* Style = Game->GetStyle();
    const FPaddleSightFade* Fade = &Style->GetSightFade();
    const FPaddlePreferences SavedPreferences = Paddle->Preferences;
    const bool bOriginalCamera = Car->IsBallCameraActive();
    const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("WallViewScreens"));
    const bool bMotion = FParse::Param(FCommandLine::Get(), TEXT("WallViewMotion"));
    FString Folder;
    if (bMotion)
    {
        FString Requested;
        EPaddleVisualStyle Expected;
        if (bCapture || !FParse::Value(FCommandLine::Get(), TEXT("PaddleStyle="), Requested) ||
            !PaddleStyle::Parse(Requested, Expected) || Expected != Style->GetStyle() ||
            !GEngine->GameViewport || !GEngine->GameViewport->Viewport ||
            GEngine->GameViewport->Viewport->GetSizeXY() != FIntPoint(3840, 2160) ||
            IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->GetFloat() != 100 ||
            IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode"))->GetInt() != 0 ||
            !FApp::UseFixedTimeStep() || !FMath::IsNearlyEqual(FApp::GetFixedDeltaTime(), 1. / 60., 1.e-6))
        {
            AddError(TEXT("Wall motion needs the requested court at native 4K, fixed 60 Hz and no -WallViewScreens"));
            return false;
        }
        Folder = FPaths::ProjectSavedDir() / TEXT("StyleRuns") /
            (FDateTime::UtcNow().ToString(TEXT("%Y%m%dT%H%M%SZ_")) + FGuid::NewGuid().ToString().Left(8));
        if (!IFileManager::Get().MakeDirectory(*Folder, true))
        {
            AddError(TEXT("Cannot create the wall motion capture directory"));
            return false;
        }
        AddInfo(FString::Printf(TEXT("Style capture %s in %s"), PaddleStyle::GetName(Expected), *Folder));
    }
    // The same climb at both ends of the stiffness range must glide identically.
    const TSharedRef<TArray<double>> SoftGlide = MakeShared<TArray<double>>();

    // Settle into ball cam first, so no run includes the switch.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Paddle->Preferences = {};
        Game->ResetPractice(*Car);
        if (!Car->IsBallCameraActive()) TapKey(*Player, EKeys::V);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.6));

    enum class ERun : uint8 { Right, Left, Corner, Ceiling, GoalBack, JumpAway, Dribble, StiffRight, ChaseCam };
    // The runs, then the two climbs with the longest boom the settings allow.
    struct FRunSpec { ERun Kind; bool bFar; };
    for (const FRunSpec Spec : {FRunSpec{ERun::Right, false}, {ERun::Left, false}, {ERun::Corner, false}, {ERun::Ceiling, false},
        {ERun::GoalBack, false}, {ERun::JumpAway, false}, {ERun::Dribble, false}, {ERun::StiffRight, false}, {ERun::ChaseCam, false},
        {ERun::Right, true}, {ERun::Ceiling, true}})
    {
        const ERun Run = Spec.Kind;
        const bool bFar = Spec.bFar;
        static const TCHAR* const Names[] = {TEXT("Right"), TEXT("Left"), TEXT("Corner"), TEXT("Ceiling"), TEXT("GoalBack"),
            TEXT("JumpAway"), TEXT("Dribble"), TEXT("StiffRight"), TEXT("ChaseCam")};
        const TCHAR* Name = bFar ? (Run == ERun::Right ? TEXT("FarRight") : TEXT("FarCeiling")) : Names[static_cast<int32>(Run)];
        const bool bTrack = Run != ERun::ChaseCam;
        // Record only the seven distinct ball-cam plays. Keep the extra boom,
        // stiffness and chase-camera runs for their normal measurement checks.
        const int32 ClipFrames = bMotion && !bFar && Run != ERun::StiffRight && bTrack
            ? (Run == ERun::JumpAway || Run == ERun::Dribble ? 30 : 18) : 0;
        const bool bBoost = Run == ERun::Ceiling || Run == ERun::JumpAway;
        const bool bReverse = Run == ERun::Right || Run == ERun::Left || Run == ERun::Corner || Run == ERun::Dribble
            || Run == ERun::StiffRight || Run == ERun::ChaseCam;
        const double Side = Run == ERun::Left ? -1.0 : 1.0;
        const auto Opening = APaddleArena::GoalAt(Game->GetArena()->GetMap(), 0.);
        const FVector Outward = Run == ERun::Corner ? FVector(1, 1, 0).GetSafeNormal()
            : Run == ERun::GoalBack ? FVector(1, 0, 0) : FVector(0, Side, 0);
        const FVector Face = Run == ERun::Corner
            ? FVector(APaddleArena::HalfLength - APaddleArena::CornerCut, APaddleArena::HalfWidth - APaddleArena::CornerCut, 0) + Outward * (APaddleArena::CornerCut / UE_SQRT_2)
            : Run == ERun::GoalBack ? FVector(APaddleArena::HalfLength + APaddleArena::GoalDepth, 0, 0) : FVector(600, Side * APaddleArena::HalfWidth, 0);
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Track = FWallViewTrack()]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Track.Began < 0.0)
                {
                    Track.Began = Now;
                    Paddle->Preferences = {};
                    Paddle->Preferences.TransitionSpeed = Run == ERun::StiffRight ? 20 : 10;
                    if (bFar) Paddle->Preferences.Distance = 400;
                    Game->ResetPractice(*Car);
                    if (Run == ERun::GoalBack)
                    {
                        // Launch at the mouth height so a raised goal tests its back wall too.
                        Car->ResetTo(FTransform(FVector(APaddleArena::HalfLength - 333, Opening.CenterY + 233, Opening.Base + APaddleCar::RideHeight)));
                        Car->Launch(FVector(1733, 0, 0));
                    }
                    else
                    {
                        Car->ResetTo(FTransform(Outward.Rotation(), Face - Outward * 2490.0 + FVector(0, 0, APaddleCar::RideHeight)));
                    }
                    if (bBoost)
                    {
                        Car->RefillBoost(APaddleCar::MaxBoost);
                        SendKey(*Player, EKeys::LeftShift, IE_Pressed);
                    }
                    if (Run == ERun::Dribble) Ball->ResetTo(Car->GetActorLocation() + FVector(0, 0, APaddleBall::Radius - APaddleCar::RideHeight) + Outward * (APaddleCar::HalfLength + APaddleBall::Radius + 15.0));
                    if (Car->IsBallCameraActive() != bTrack) TapKey(*Player, EKeys::V);
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                const double Age = Now - Track.Began;
                const FVector Position = Car->GetActorLocation();
                const FVector Up = Car->GetActorUpVector();
                const bool bOnFace = FVector::DotProduct(Up, Outward) < -0.85;
                Track.bWall |= bOnFace && FVector::DotProduct(Face - Position, Outward) < 120.0;
                if (!Track.PendingImage.IsEmpty())
                {
                    if (GFrameCounter != Track.LastCaptureFrame + 1 || FScreenshotRequest::IsScreenshotRequested() ||
                        IFileManager::Get().FileSize(*Track.PendingImage) <= 0)
                        AddError(FString::Printf(TEXT("Missing wall motion frame %s"), *Track.PendingImage));
                    Track.PendingImage.Reset();
                }
                if (Track.Captured < ClipFrames && Track.Stage < 3)
                {
                    // Start slightly before takeoff or the roof turn. At the goal,
                    // start inside the net. The dribble turns back low on the bank.
                    const bool bStart = Run == ERun::GoalBack ? Position.X > APaddleArena::HalfLength + 400. :
                        Run == ERun::Ceiling ? Position.Z > APaddleArena::RoofHeight - 380. :
                        Run == ERun::Dribble ? Position.Z > APaddleCar::RideHeight + 15. :
                        Run == ERun::JumpAway ? Position.Z > 940. : Track.bWall && Position.Z > 370.;
                    if (Track.Captured || bStart)
                    {
                        Track.LastCaptureFrame = GFrameCounter;
                        Track.PendingImage = Folder / FString::Printf(TEXT("Wall_%s_%03d.png"), Name, Track.Captured++);
                        FScreenshotRequest::RequestScreenshot(Track.PendingImage, false, false);
                    }
                }
                const auto Capture = [&](const TCHAR* Moment)
                {
                    if (bCapture) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("WallView_%s_%s.png"), Name, Moment), true, false);
                };
                if (Track.Stage < 3 && Age > 0.1)
                {
                    TrackWallView(Track, Player->PlayerCameraManager->GetCameraCacheView(), *Car, *Ball, *Style,
                        World->GetDeltaSeconds(), Face, Outward);
                }
                if (Run == ERun::Dribble && Track.Stage < 3)
                {
                    // A ball pushed ahead of the nose, along the floor, up the bank and the wall and back down.
                    Ball->ResetTo(Position + Up * (APaddleBall::Radius - APaddleCar::RideHeight) + Car->GetActorForwardVector() * (APaddleCar::HalfLength + APaddleBall::Radius + 15.0));
                }

                if (Track.Stage == 0)
                {
                    if (Run == ERun::GoalBack)
                    {
                        Track.bRoof |= Track.bWall && Up.Z < -0.85 && Position.Z > Opening.Base + APaddleArena::GoalHeight - 107;
                        if (Track.bWall && !Track.bShot)
                        {
                            Capture(TEXT("Back"));
                            Track.bShot = true;
                        }
                        if ((Track.bRoof && Position.X < APaddleArena::HalfLength - 67) || Age > 3.0) Track.Stage = 3;
                    }
                    else if (Run == ERun::Ceiling)
                    {
                        if (Up.Z < -0.9 && Position.Z > APaddleArena::RoofHeight - 400.0)
                        {
                            if (!Track.bRoof) Track.StageAt = Now;
                            Track.bRoof = true;
                        }
                        if (Track.bRoof && Now - Track.StageAt > 0.7)
                        {
                            Capture(TEXT("Roof"));
                            SendKey(*Player, EKeys::W, IE_Released);
                            SendKey(*Player, EKeys::LeftShift, IE_Released);
                            Track.Stage = 1;
                            Track.StageAt = Now;
                        }
                        else if (Age > 6.0) Track.Stage = 3;
                    }
                    else if (Run == ERun::JumpAway)
                    {
                        if (Track.bWall && Position.Z > 1100.0)
                        {
                            Capture(TEXT("Takeoff"));
                            SendKey(*Player, EKeys::W, IE_Released);
                            SendKey(*Player, EKeys::LeftShift, IE_Released);
                            TapKey(*Player, EKeys::E);
                            Track.Stage = 1;
                            Track.StageAt = Now;
                        }
                        else if (Age > 4.5) Track.Stage = 3;
                    }
                    else if ((Track.bWall && Position.Z > 1700.0) || Age > 4.5)
                    {
                        Capture(TEXT("Climb"));
                        SendKey(*Player, EKeys::W, IE_Released);
                        Track.Stage = 1;
                        Track.StageAt = Now;
                    }
                }
                else if (Track.Stage == 1)
                {
                    const double Stage = Now - Track.StageAt;
                    if (bReverse)
                    {
                        // Reverse slowly: hold reverse only while coming down the wall at under 4.5 m/s.
                        const bool bSlow = -Car->GetVelocity().Z < 450.0;
                        SendKey(*Player, EKeys::S, bSlow ? IE_Pressed : IE_Released);
                        if (Track.Crossings > 0 && !Track.bShot)
                        {
                            Capture(TEXT("Reverse"));
                            Track.bShot = true;
                        }
                        if ((Up.Z > 0.9 && Position.Z < APaddleCar::RideHeight + 30.0) || Stage > 6.0)
                        {
                            SendKey(*Player, EKeys::S, IE_Released);
                            Track.Stage = 3;
                        }
                    }
                    else if (Run == ERun::JumpAway)
                    {
                        if (!Track.bShot && Stage > 0.3)
                        {
                            Capture(TEXT("Air"));
                            Track.bShot = true;
                        }
                        if (Stage > 1.2) Track.Stage = 3;
                    }
                    else if ((Up.Z > 0.9 && Position.Z < APaddleCar::RideHeight + 30.0) || Stage > 3.0)
                    {
                        Track.Stage = 3;
                    }
                }

                if (Track.Stage == 3 && Track.Settled < 0.0)
                {
                    if (ClipFrames) TestEqual(FString::Printf(TEXT("%s motion frames"), Name), Track.Captured, ClipFrames);
                    for (const FKey& Key : {EKeys::W, EKeys::S, EKeys::LeftShift}) SendKey(*Player, Key, IE_Released);
                    AddInfo(FString::Printf(TEXT("%s: wall %d roof %d frames %d aim %.4f deg roll %.3f car %.2f..%.2f wide %.2f "
                        "glide %.2f rad choices %d flips %d offset speed %.0f jolt %.0f turn %.0f deg/s "
                        "faded %d far %d ceiling %d hidden parts %d drop %.3f/%.3f blocked %.3f s (ball %.3f, first %s) crossings %d fastest %s lowest %s"),
                        Name, Track.bWall, Track.bRoof, Track.Frames, Track.AimError, Track.Roll, Track.CarLow, Track.CarHigh, Track.CarWide,
                        Track.Glide, Track.Choices, Track.Flips, Track.OffsetSpeed, Track.OffsetJolt, Track.TurnRate,
                        Track.Faded, Track.FarFaded, Track.CeilingFaded, Track.Hidden, Track.OpacityDrop, Track.DropAllowed,
                        Track.Blocked, Track.BallBlocked, *Track.FirstBlock, Track.Crossings, *Track.FastestAt, *Track.LowestAt));
                    AddInfo(FString::Printf(TEXT("%s eye travel: |X| %.0f (wall %.0f) |Y| %.0f (wall %.0f) diagonal %.0f (face %.0f) Z %.0f (roof %.0f)"),
                        Name, Track.MaxX, APaddleArena::HalfLength, Track.MaxY, APaddleArena::HalfWidth, Track.MaxDiagonal,
                        (APaddleArena::HalfLength + APaddleArena::HalfWidth - APaddleArena::CornerCut) / UE_SQRT_2, Track.MaxZ, APaddleArena::RoofHeight));
                    // The camera never gets near the recessed walls and roof, so a void never shows behind it.
                    AddInfo(FString::Printf(TEXT("%s eye is at least %.0f cm inside the recessed room (walls %.0f cm beyond the cables)"),
                        Name, Track.MinMargin, APaddleArena::RecessDistance));
                    TestTrue(FString::Printf(TEXT("%s keeps the camera well inside the recessed room (%.0f cm)"), Name, Track.MinMargin),
                        Track.MinMargin > APaddleArena::RecessDistance * 0.3);
                    TestTrue(FString::Printf(TEXT("%s reaches its wall"), Name), Track.bWall);
                    if (Run == ERun::Ceiling || Run == ERun::GoalBack) TestTrue(FString::Printf(TEXT("%s reaches the roof"), Name), Track.bRoof);
                    TestTrue(FString::Printf(TEXT("%s keeps the horizon level"), Name), Track.Roll < 0.5);
                    // At native size the goal is a two-thirds room whose net is cut into the same number of patches, so a
                    // camera leaving it passes a couple more patch edges at once.
                    TestTrue(FString::Printf(TEXT("%s fades only near patches"), Name),
                        Track.FarFaded == 0 && Track.Faded <= (Run == ERun::GoalBack ? 12 : 8));
                    TestTrue(FString::Printf(TEXT("%s fades gradually"), Name), Track.OpacityDrop <= Track.DropAllowed);
                    if (Run != ERun::Ceiling) TestTrue(FString::Printf(TEXT("%s keeps the ceiling"), Name), Track.CeilingFaded <= 2);
                    if (bTrack)
                    {
                        // The retail rule holds the pitch for a low ball and lets a sideways one lag, so the ball is not centred.
                        TestTrue(FString::Printf(TEXT("%s keeps the ball in the frame (%.2f)"), Name, Track.BallFrame), Track.BallFrame < 0.9);
                        // As in the reference game, a ball above the car may let the car sink below the frame; the camera
                        // doesn't back away to keep it in. It never rises above the middle or leaves at the side.
                        TestTrue(FString::Printf(TEXT("%s keeps the car below the middle"), Name), Track.CarHigh < 0.0 && Track.CarWide < 1.0);
                        // The longest boom is only here to measure travel. Its glide side is a camera matter, not the enclosure's.
                        TestTrue(FString::Printf(TEXT("%s holds its glide side"), Name), Track.Flips == 0 && Track.Choices <= 1);
                        TestTrue(FString::Printf(TEXT("%s sees car and ball past the walls"), Name), Track.Blocked < 0.1);
                        TestTrue(FString::Printf(TEXT("%s moves the camera smoothly"), Name), Track.OffsetSpeed < 2500.0);
                    }
                    else
                    {
                        TestEqual(TEXT("Car cam never glides"), Track.Glide, 0.0);
                    }
                    if (Run == ERun::Right && !bFar) *SoftGlide = Track.GlideSeries;
                    if (Run == ERun::StiffRight)
                    {
                        // The timer and the physics step can each straddle a render frame. Allow two
                        // physics ticks of start/end skew, even when 200 or 240 frames are drawn per second.
                        const int32 Skew = FMath::Max(2, FMath::CeilToInt(2. * PaddlePhysics::StepSeconds / World->GetDeltaSeconds()));
                        const TArray<double>& Soft = *SoftGlide;
                        const TArray<double>& Stiff = Track.GlideSeries;
                        double Difference = 1.0;
                        if (Soft.Num() > Skew && FMath::Abs(Soft.Num() - Stiff.Num()) <= Skew)
                        {
                            for (int32 Shift = -Skew; Shift <= Skew; ++Shift)
                            {
                                double Largest = 0.0;
                                for (int32 Index = FMath::Max(0, -Shift); Index < Soft.Num() && Index + Shift < Stiff.Num(); ++Index)
                                {
                                    Largest = FMath::Max(Largest, FMath::Abs(Soft[Index] - Stiff[Index + Shift]));
                                }
                                Difference = FMath::Min(Difference, Largest);
                            }
                        }
                        AddInfo(FString::Printf(TEXT("Glide at transition speeds 1 and 2 differs by %.6f rad over %d frames"), Difference, Track.GlideSeries.Num()));
                        // When the frame time doesn't divide the physics step (200 FPS), the two runs sample the
                        // smoothed car pose at slightly different points between steps: about 0.0004 rad. A transition
                        // leak between 1 and 2 would be orders of magnitude larger.
                        TestTrue(TEXT("Transition speed only changes camera switches"), Difference < 1e-3);
                    }
                    Game->ResetPractice(*Car);
                    Track.Settled = Now;
                    return false;
                }
                if (Track.Stage == 3)
                {
                    if (Now - Track.Settled < 1.2) return false;
                    TestTrue(FString::Printf(TEXT("%s restores every patch"), Name), FadeRestored(*Fade));
                    return true;
                }
                return false;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (Car->IsBallCameraActive() != bOriginalCamera) TapKey(*Player, EKeys::V);
        Paddle->Preferences = SavedPreferences;
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleLocalFadeTest, "PaddleLeague.Camera.LocalFade",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleLocalFadeTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleArena* Arena = Game ? Game->GetArena() : nullptr;
    APaddleCourtStyle* Style = Game ? Game->GetStyle() : nullptr;
    if (!Arena || !Style)
    {
        AddError(TEXT("Local fade test needs the arena and a court style"));
        return false;
    }
    FPaddleSightFade& Fade = Style->GetSightFade();
    Fade.Restore();

    TestTrue(TEXT("Goal floors and lines are independent of post fading"), GroundGoalFloorsStayVisible(*Game));
    const auto CheckFrame = [&](const FVector& Through, const FVector& Clear)
    {
        const TArray<FPaddleSightFade::FTarget> Sight = {{Through - FVector(400,0,0), 15., 20.}};
        Fade.Update(Through + FVector(200,0,0), Sight, 1.);
        bool ObstructionFaded = false, RestVisible = false;
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
        {
            if (!Fade.GetPatchFrame(Patch).Equals(FTransform::Identity)) continue;
            const auto& Box = Fade.GetPatchBox(Patch);
            if (Box.IsInsideOrOn(Through) && Fade.GetOpacity(Patch) < .5) ObstructionFaded = true;
            if (Box.IsInsideOrOn(Clear) && Fade.GetOpacity(Patch) == 1.) RestVisible = true;
        }
        TestTrue(TEXT("Only the obstructing part of the goal frame fades"), ObstructionFaded && RestVisible);
        Fade.Update(FVector(0,0,400), {}, 1.);
        TestTrue(TEXT("Goal frame restores"), FadeRestored(Fade));
    };
    const auto Mouth = APaddleArena::GoalAt(Arena->GetMap(), 0.);
    const FVector Bar(APaddleArena::HalfLength - 5., Mouth.CenterY, Mouth.Base + APaddleArena::GoalHeight + 30.);
    const FVector Post(APaddleArena::HalfLength - 5., Mouth.CenterY + Mouth.HalfWidth + 30., Mouth.Base + 145.);
    CheckFrame(Bar, Bar + FVector(0., .6 * Mouth.HalfWidth, 0.));
    CheckFrame(Post, Post + FVector(0., 0., 330.));
    // The fade material: translucent, with opacity from the alpha of its Color parameter.
    UMaterialInterface* FadeMaterial = Fade.GetFadeMaterial();
    TestNotNull(TEXT("Engine translucent material found"), FadeMaterial);
    if (FadeMaterial)
    {
        TestEqual(TEXT("Fade material is translucent"), FadeMaterial->GetBlendMode(), BLEND_Translucent);
#if WITH_EDITORONLY_DATA
        if (const UMaterial* Base = FadeMaterial->GetMaterial())
        {
            const FScalarMaterialInput& Opacity = Base->GetEditorOnlyData()->Opacity;
            const UMaterialExpressionVectorParameter* Source = Cast<UMaterialExpressionVectorParameter>(Opacity.Expression);
            AddInfo(FString::Printf(TEXT("Fade material opacity from %s output %d mask %d%d%d%d%d"),
                Opacity.Expression ? *Opacity.Expression->GetClass()->GetName() : TEXT("nothing"), Opacity.OutputIndex,
                Opacity.Mask, Opacity.MaskR, Opacity.MaskG, Opacity.MaskB, Opacity.MaskA));
            TestTrue(TEXT("Opacity reads the alpha of Color"), Source && Source->ParameterName == TEXT("Color")
                && (Opacity.OutputIndex == 4 || (Opacity.Mask && Opacity.MaskA && !Opacity.MaskR && !Opacity.MaskG && !Opacity.MaskB)));
        }
#endif
    }

    // Collision stays on hidden shapes and every fading part is visual only.
    TSet<const UPrimitiveComponent*> FadeParts;
    for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
    {
        TArray<UMeshComponent*> Parts;
        Fade.GetPatchParts(Patch, Parts);
        for (const UMeshComponent* Part : Parts) FadeParts.Add(Part);
    }
    int32 Proxies = 0, Solid = 0, BadParts = 0;
    // The court is the arena's collision and the style's visuals.
    TArray<UPrimitiveComponent*> Primitives;
    Arena->GetComponents(Primitives);
    {
        TArray<UPrimitiveComponent*> Visuals;
        Style->GetComponents(Visuals);
        Primitives.Append(Visuals);
    }
    for (const UPrimitiveComponent* Primitive : Primitives)
    {
        const bool bCollides = Primitive->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
        if (FadeParts.Contains(Primitive)) BadParts += bCollides;
        else if (bCollides)
        {
            ++Solid;
            Proxies += !Primitive->IsVisible();
        }
    }
    AddInfo(FString::Printf(TEXT("Fade: %d patches, %d parts, %d solid shapes of which %d hidden collision"),
        Fade.NumPatches(), Fade.NumParts(), Solid, Proxies));
    {
        // A fingerprint of every collision shape: where it is and how big, to a tenth of a centimetre.
        uint32 Fingerprint = 0;
        int32 Shapes = 0;
        for (const UPrimitiveComponent* Primitive : Primitives)
        {
            if (Primitive->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
            const FBoxSphereBounds Bounds = Primitive->Bounds;
            uint32 Hash = 0;
            for (const double Value : {Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z, Bounds.BoxExtent.X, Bounds.BoxExtent.Y, Bounds.BoxExtent.Z})
            {
                Hash = HashCombineFast(Hash, GetTypeHash(FMath::RoundToInt(Value * 10.0)));
            }
            Fingerprint += Hash;
            ++Shapes;
        }
        AddInfo(FString::Printf(TEXT("Collision fingerprint: %d shapes, %u"), Shapes, Fingerprint));
    }
    {
        int32 Meshes = 0, Procedural = 0, Sections = 0, Triangles = 0;
        for (const UPrimitiveComponent* Primitive : Primitives)
        {
            if (!Primitive->IsVisible() || Primitive->GetCollisionEnabled() != ECollisionEnabled::NoCollision) continue;
            if (UProceduralMeshComponent* Mesh = Cast<UProceduralMeshComponent>(const_cast<UPrimitiveComponent*>(Primitive)))
            {
                ++Procedural;
                Sections += Mesh->GetNumSections();
                for (int32 Section = 0; Section < Mesh->GetNumSections(); ++Section) Triangles += Mesh->GetProcMeshSection(Section)->ProcIndexBuffer.Num() / 3;
            }
            else Meshes += Primitive->IsA<UStaticMeshComponent>();
        }
        AddInfo(FString::Printf(TEXT("Court visuals (no collision): %d of %d primitives; %d static meshes, %d procedural meshes with %d sections, %d procedural triangles"),
            Meshes + Procedural, Primitives.Num(), Meshes, Procedural, Sections, Triangles));
    }
    TestEqual(TEXT("Fading parts have no collision"), BadParts, 0);
    TestTrue(TEXT("Walls, goals and ceiling are split into patches"), Fade.NumPatches() > 200 && Proxies > 20);

    // Rays from inside meet the same surfaces as before: walls, corner faces, goal back, crossbar, ceiling.
    struct FRay { FVector From; FVector Direction; double Expected; const TCHAR* Name; };
    const TArray<FRay> Rays = {
        {FVector(600, 0, 1500), FVector(0, 1, 0), APaddleArena::HalfWidth, TEXT("right wall")},
        {FVector(600, 0, 1500), FVector(0, -1, 0), APaddleArena::HalfWidth, TEXT("left wall")},
        {FVector(0, 2000, 1000), FVector(1, 0, 0), APaddleArena::HalfLength, TEXT("end wall")},
        {FVector(0, 0, 1500), FVector(0, 0, 1), APaddleArena::RoofHeight - 1500, TEXT("ceiling")},
        {FVector(2667, 1333, 1667), FVector(0, 0, 1), APaddleArena::RoofHeight - 1667, TEXT("ceiling by a beam")},
        {FVector(0, 0, 1500), FVector(1, 1, 0).GetSafeNormal(), 5637.9, TEXT("rounded corner")},
        {FVector(APaddleArena::HalfLength-APaddleArena::HalfWidth,0,1500), FVector(1,1,0).GetSafeNormal(),
            (2*APaddleArena::HalfWidth-APaddleArena::CornerCut)/UE_SQRT_2, TEXT("corner centre")},
        {FVector(APaddleArena::HalfLength - 200, 0, APaddleArena::GoalHeight * 0.5), FVector(1, 0, 0), APaddleArena::GoalDepth + 200, TEXT("goal back")},
        // The native goal is a flat opening in the end wall, so above it a ray meets the wall itself.
        {FVector(APaddleArena::HalfLength - 400, 0, 1000), FVector(1, 0, 0), 400, TEXT("wall above the goal")},
    };
    const auto CheckRays = [&](const TCHAR* When)
    {
        for (const FRay& Ray : Rays)
        {
            FHitResult Hit;
            const bool bHit = World->LineTraceSingleByObjectType(Hit, Ray.From, Ray.From + Ray.Direction * 20000.0,
                FCollisionObjectQueryParams(ECC_WorldStatic));
            FHitResult CameraHit;
            const bool bCameraHit = World->SweepSingleByChannel(CameraHit, Ray.From, Ray.From + Ray.Direction * 20000.0,
                FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(22.0f));
            TestTrue(FString::Printf(TEXT("%s: %s hit at %.1f (expected %.1f), camera sweep %.1f"), When, Ray.Name,
                bHit ? Hit.Distance : -1.0, Ray.Expected, bCameraHit ? CameraHit.Distance + 22.0 : -1.0),
                bHit && FMath::Abs(Hit.Distance - Ray.Expected) < 1.0 && bCameraHit && FMath::Abs(CameraHit.Distance + 22.0 - Ray.Expected) < 2.0
                && !FadeParts.Contains(Hit.GetComponent()));
        }
    };
    CheckRays(TEXT("Opaque"));

    // A camera behind the right wall fades a small patch around its sight lines, at a limited rate.
    const FVector Eye(600, APaddleArena::HalfWidth + 260, 1100);
    const TArray<FPaddleSightFade::FTarget> Targets = {{FVector(600, APaddleArena::HalfWidth - 60, 1200), 40.0, 70.0},
        {FVector(600, 1500, 600), APaddleBall::Radius * 0.9, APaddleBall::Radius}};
    Fade.Update(Eye, Targets, 1.0 / 60.0);
    double FirstFrame = 1.0;
    for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch) FirstFrame = FMath::Min(FirstFrame, Fade.GetOpacity(Patch));
    TestTrue(FString::Printf(TEXT("One frame fades by at most a step (%.3f)"), FirstFrame), FirstFrame >= 1.0 - FPaddleSightFade::FadeOutRate / 60.0 - 1e-6);
    for (int32 Frame = 0; Frame < 30; ++Frame) Fade.Update(Eye, Targets, 1.0 / 60.0);
    int32 Faded = 0, Far = 0, Ceiling = 0, Hidden = 0;
    for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
    {
        if (Fade.GetOpacity(Patch) >= 1.0) continue;
        ++Faded;
        const FBox& Box = Fade.GetPatchBox(Patch);
        const FVector Center = Fade.GetPatchFrame(Patch).TransformPositionNoScale(Box.GetCenter());
        Far += FVector::Dist(Center, Eye) > 2500.0 || Center.Y < 0.0;
        Ceiling += Box.Min.Z > APaddleArena::RoofHeight - 10.0;
        Hidden += Fade.GetOpacity(Patch) < FPaddleSightFade::HiddenBelow;
    }
    TSet<FPrimitiveComponentId> HiddenParts;
    Fade.AddHidden(HiddenParts);
    AddInfo(FString::Printf(TEXT("Behind the right wall: %d patches faded, %d hidden (%d parts), %d far, %d on the ceiling"),
        Faded, Hidden, HiddenParts.Num(), Far, Ceiling));
    TestTrue(TEXT("Only a local patch fades"), Faded >= 1 && Faded <= 4 && Far == 0 && Ceiling == 0);
    TestFalse(TEXT("Car and ball are in sight"), PatchBlocks(Fade, Eye, Targets[0].Center) || PatchBlocks(Fade, Eye, Targets[1].Center));
    TestTrue(TEXT("Fully faded parts leave the view"), Hidden >= 1 && HiddenParts.Num() > 0);
    CheckRays(TEXT("Faded"));

    // Back inside the court the patch returns gradually: translucent with its own colour, then its opaque material.
    const FVector Inside(600, 2000, 900);
    const TArray<FPaddleSightFade::FTarget> Centre = {{FVector(600, 0, 60), 40.0, 70.0}};
    int32 Watched = INDEX_NONE;
    for (int32 Patch = 0; Patch < Fade.NumPatches() && Watched == INDEX_NONE; ++Patch)
    {
        if (Fade.GetOpacity(Patch) < FPaddleSightFade::HiddenBelow) Watched = Patch;
    }
    TArray<UMeshComponent*> WatchedParts;
    if (Watched != INDEX_NONE) Fade.GetPatchParts(Watched, WatchedParts);
    auto* Original = WatchedParts.IsEmpty() ? nullptr : WatchedParts[0]->GetMaterial(0);
    const bool bGlass = Original && WatchedParts[0]->ComponentHasTag(TEXT("ClubPanel"));
    for (int32 Frame = 0; Frame < 18; ++Frame) Fade.Update(Inside, Centre, 1.0 / 60.0);
    if (Watched != INDEX_NONE && WatchedParts.Num() > 0)
    {
        const double Partial = Fade.GetOpacity(Watched);
        FLinearColor Shown = FLinearColor::Black;
        UMaterialInterface* Material = WatchedParts[0]->GetMaterial(0);
        if (Material) Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Shown);
        if (bGlass)
        {
            const auto& Data = WatchedParts[0]->GetCustomPrimitiveData().Data;
            TestTrue(TEXT("Glass retains its grid shader while fading"), Material == Original && !Data.IsEmpty());
            Shown.A = Data.IsEmpty() ? -1.f : 1.f - Data[0];
        }
        AddInfo(FString::Printf(TEXT("After 0.3 s inside: opacity %.3f, material %s alpha %.3f"), Partial,
            Material ? *Material->GetName() : TEXT("none"), Shown.A));
        TestTrue(TEXT("Opacity returns gradually"), Partial > 0.2 && Partial < 0.8);
        TestTrue(TEXT("Partly faded parts draw translucent"), Material && Material->GetBlendMode() == BLEND_Translucent
            && FMath::IsNearlyEqual(Shown.A, static_cast<float>(Partial), 1e-3f));
    }
    for (int32 Frame = 0; Frame < 30; ++Frame) Fade.Update(Inside, Centre, 1.0 / 60.0);
    TestTrue(TEXT("Every patch restores within a second"), FadeRestored(Fade));
    if (WatchedParts.Num() > 0)
    {
        UMaterialInterface* Material = WatchedParts[0]->GetMaterial(0);
        if (bGlass)
        {
            const auto& Data = WatchedParts[0]->GetCustomPrimitiveData().Data;
            TestTrue(TEXT("Glass restores its original visibility"), Material == Original && !Data.IsEmpty() && Data[0] == 0.f);
        }
        else TestTrue(TEXT("Restored parts use their opaque material"), Material && Material->GetBlendMode() == BLEND_Opaque);
    }

    // Inside the court nothing fades, wherever the camera and targets are, so nothing shimmers at a distance.
    FRandomStream Random(8);
    int32 InsideFaded = 0;
    for (int32 Sample = 0; Sample < 60; ++Sample)
    {
        const auto Point = [&](double Margin)
        {
            return FVector(Random.FRandRange(-APaddleArena::HalfLength + Margin + 1200, APaddleArena::HalfLength - Margin - 1200),
                Random.FRandRange(-APaddleArena::HalfWidth + Margin, APaddleArena::HalfWidth - Margin),
                Random.FRandRange(Margin, APaddleArena::RoofHeight - Margin));
        };
        const FVector From = Point(500.0);
        const TArray<FPaddleSightFade::FTarget> Anywhere = {{Point(450.0), 40.0, 70.0}, {Point(450.0), APaddleBall::Radius * 0.9, APaddleBall::Radius}};
        Fade.Update(From, Anywhere, 1.0);
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch) InsideFaded += Fade.GetOpacity(Patch) < 1.0;
    }
    TestEqual(TEXT("No patch fades while the camera is inside the court"), InsideFaded, 0);
    Fade.Restore();
    return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleEnclosureTest, "PaddleLeague.Camera.Enclosure",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleEnclosureTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleArena* Arena = Game ? Game->GetArena() : nullptr;
    APaddleCourtStyle* Style = Game ? Game->GetStyle() : nullptr;
    if (!Arena || !Style)
    {
        AddError(TEXT("Enclosure test needs the arena and a court style"));
        return false;
    }
    FPaddleSightFade& Fade = Style->GetSightFade();
    Fade.Restore();

    // Every cable part is visual only, ignores every trace and is built from a few sections. The court is the
    // arena's collision and the style's visuals.
    TArray<UPrimitiveComponent*> Primitives;
    Arena->GetComponents(Primitives);
    {
        TArray<UPrimitiveComponent*> Visuals;
        Style->GetComponents(Visuals);
        Primitives.Append(Visuals);
    }
    int32 Cables = 0, Sections = 0, Triangles = 0, Collides = 0, Responds = 0, Shadows = 0;
    int32 LidPatches = 0, OversizedLidPatches = 0, CeilingMarks = 0;
    int32 ClubPanels = 0;
    FBox Visible(ForceInit);
    for (UPrimitiveComponent* Primitive : Primitives)
    {
        if (Primitive->GetCollisionEnabled() != ECollisionEnabled::NoCollision) continue;
        // Nothing the player sees blocks a probe, the ball marker trace or the camera.
        for (const ECollisionChannel Channel : {ECC_Camera, ECC_Visibility, ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody})
        {
            Responds += Primitive->GetCollisionResponseToChannel(Channel) != ECR_Ignore;
        }
        if (Primitive->IsVisible()) Visible += Primitive->Bounds.GetBox();
        if (Primitive->ComponentHasTag(TEXT("CeilingBankMark")))
        {
            ++CeilingMarks;
            const auto* Paint = Primitive->GetMaterial(0);
            TestTrue(TEXT("Ceiling paint is invisible from outside the bank"), Paint && !Paint->IsTwoSided());
        }
        Shadows += Primitive->IsVisible() && Primitive->CastShadow;
    }
    TSet<const UPrimitiveComponent*> FadeParts;
    for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
    {
        TArray<UMeshComponent*> Parts;
        Fade.GetPatchParts(Patch, Parts);
        for (UMeshComponent* Part : Parts)
        {
            FadeParts.Add(Part);
            if (UProceduralMeshComponent* Mesh = Cast<UProceduralMeshComponent>(Part))
            {
                ++Cables;
                if (Mesh->ComponentHasTag(TEXT("ClubPanel")))
                {
                    ++ClubPanels;
                    TestTrue(TEXT("Clear panels use a single translucent section"), Mesh->GetNumSections() == 1
                        && Mesh->GetMaterial(0) && Mesh->GetMaterial(0)->GetBlendMode() == BLEND_Translucent);
                }
                if (FMath::IsNearlyEqual(Fade.GetPatchFrame(Patch).GetLocation().Z, PaddleCourtGeometry::LidHeight, .01))
                {
                    ++LidPatches;
                    // A rail accidentally clamped to midfield stretches its local fade
                    // bounds across several 14 m rows on the negative side of the court.
                    const FBox Bounds = Fade.GetPatchBox(Patch);
                    if (Bounds.Min.Z < -20. || Bounds.Max.Z > 1420.) ++OversizedLidPatches;
                }
                Collides += Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Mesh->ContainsPhysicsTriMeshData(true);
                Sections += Mesh->GetNumSections();
                for (int32 Section = 0; Section < Mesh->GetNumSections(); ++Section) Triangles += Mesh->GetProcMeshSection(Section)->ProcIndexBuffer.Num() / 3;
            }
        }
    }
    AddInfo(FString::Printf(TEXT("Enclosure: %d cable patches with %d mesh sections and %d triangles (%.1f sections per patch), visible extent %s to %s, %d visible shadow casters"),
        Cables, Sections, Triangles, Cables > 0 ? static_cast<double>(Sections) / Cables : 0.0, *Visible.Min.ToCompactString(), *Visible.Max.ToCompactString(), Shadows));
    TestTrue(TEXT("Every venue has clear walls and ceiling"), ClubPanels > 200 && ClubPanels >= LidPatches);
    TestTrue(TEXT("Cables cover the walls, goals and ceiling in patches"), Cables > 200);
    TestTrue(TEXT("Ceiling is split into local cable patches"), LidPatches > 0);
    TestEqual(TEXT("Ceiling has side, team and distance markings"), CeilingMarks, 4);
    TestEqual(TEXT("Each ceiling rail stays inside its own row"), OversizedLidPatches, 0);
    TestTrue(TEXT("A cable patch is a few draw calls"), Cables > 0 && Sections <= 3 * Cables);
    TestEqual(TEXT("Cable parts have no collision"), Collides, 0);
    TestEqual(TEXT("Visual-only parts ignore camera, visibility and probe channels"), Responds, 0);

    // Guard the shared court bounds. Reference.CourtGeometry also checks the profile inside them.
    uint32 Fingerprint = 0;
    int32 Shapes = 0;
    for (const UPrimitiveComponent* Primitive : Primitives)
    {
        if (Primitive->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
        const FBoxSphereBounds Bounds = Primitive->Bounds;
        uint32 Hash = 0;
        for (const double Value : {Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z, Bounds.BoxExtent.X, Bounds.BoxExtent.Y, Bounds.BoxExtent.Z})
        {
            Hash = HashCombineFast(Hash, GetTypeHash(FMath::RoundToInt(Value * 10.0)));
        }
        Fingerprint += Hash;
        ++Shapes;
        TestFalse(TEXT("Collision shapes are not drawn"), Primitive->IsVisible());
        TestTrue(TEXT("Collision belongs to the arena"), Primitive->GetOwner() == Arena);
    }
    const bool bSplit = Arena->GetMap() == EPaddleMap::SplitGoals;
    const int32 ExpectedShapes = bSplit ? 53 : Arena->HasRaisedGoals() ? 38 : 34;
    const uint32 ExpectedBounds = bSplit ? 1581818762u : Arena->HasRaisedGoals() ? 2298272471u : 4190115579u;
    TestTrue(FString::Printf(TEXT("Rounded court collision bounds (%d shapes, fingerprint %u)"), Shapes, Fingerprint),
        Shapes == ExpectedShapes && Fingerprint == ExpectedBounds);

    // The enclosure reaches every part of the boundary: walls, corner faces, goal backs and sides, above the goal and the ceiling.
    const auto Covered = [&](const FVector& Point)
    {
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
        {
            TArray<UMeshComponent*> Parts;
            Fade.GetPatchParts(Patch, Parts);
            if (Parts.IsEmpty() || !Cast<UProceduralMeshComponent>(Parts[0])) continue;
            const FVector Local = Fade.GetPatchFrame(Patch).InverseTransformPositionNoScale(Point);
            if (Fade.GetPatchBox(Patch).ExpandBy(25.0).IsInside(Local)) return true;
        }
        return false;
    };
    constexpr double Diagonal = APaddleArena::HalfLength + APaddleArena::HalfWidth - APaddleArena::CornerCut;
    const double Mouth = APaddleArena::HalfLength;
    const double Back = APaddleArena::HalfLength + APaddleArena::GoalDepth;
    constexpr double CornerX = APaddleArena::HalfLength - APaddleArena::CornerCut * .5;
    constexpr double CornerY = APaddleArena::HalfWidth - APaddleArena::CornerCut * .5;
    const TArray<TPair<const TCHAR*, FVector>> Boundary = {
        {TEXT("right wall"), FVector(600, APaddleArena::HalfWidth + 5, 1500)},
        {TEXT("left wall"), FVector(-2000, -APaddleArena::HalfWidth - 5, 1600)},
        {TEXT("right wall low"), FVector(2667, APaddleArena::HalfWidth + 5, 100)},
        {TEXT("right wall top"), FVector(-2667, APaddleArena::HalfWidth + 5, APaddleArena::RoofHeight - 200)},
        {TEXT("end wall"), FVector(Mouth + 5, 2333, 1000)},
        {TEXT("far end wall"), FVector(-Mouth - 5, -2333, 1733)},
        {TEXT("corner face"), FVector(CornerX + 3, CornerY + 3, 1500)},
        {TEXT("opposite corner"), FVector(-CornerX - 3, CornerY + 3, 900)},
        {TEXT("ceiling centre"), FVector(0, 0, APaddleArena::RoofHeight + 8)},
        {TEXT("ceiling corner"), FVector(4667, 3333, APaddleArena::RoofHeight + 8)},
        {TEXT("ceiling by the end"), FVector(-5000, 0, APaddleArena::RoofHeight + 8)},
    };
    for (const TPair<const TCHAR*, FVector>& Spot : Boundary)
    {
        TestTrue(FString::Printf(TEXT("Cables cover the %s"), Spot.Key), Covered(Spot.Value));
    }
    // Sample all two or four pockets relative to their actual mouths.
    const auto Goal = APaddleArena::GoalAt(Arena->GetMap(), 1.);
    for (double End : {-1., 1.})
    {
        for (int32 Index = 0; Index < (bSplit ? 2 : 1); ++Index)
        {
            const double Y = Index == 0 ? Goal.CenterY : -Goal.CenterY;
            const double Top = Goal.Base + APaddleArena::GoalHeight;
            const double Mid = Goal.Base + 333.;
            const FString Label = FString::Printf(TEXT("Goal at %.0f, %.0f "), End * Mouth, Y);
            TestTrue(Label + TEXT("has a panel above it"), Covered(FVector(End * (Mouth + 5), Y, Top + 200)));
            TestTrue(Label + TEXT("has a net back"), Covered(FVector(End * (Back + 5), Y, Mid)));
            TestTrue(Label + TEXT("has a net roof"), Covered(FVector(End * (Mouth + 400), Y, Top + 5)));
            for (double Side : {-1., 1.})
            {
                TestTrue(Label + TEXT("has side netting"),
                    Covered(FVector(End * (Mouth + 400), Y + Side * (Goal.HalfWidth + 15), Mid)));
            }
            TestFalse(Label + TEXT("stays open"), Covered(FVector(End * Mouth, Y, Mid)));
        }
    }
    TestFalse(TEXT("No cables across the pitch"), Covered(FVector(0, 0, 1000)));
    TestFalse(TEXT("Nothing beyond the diagonal corner"), Covered(FVector(Diagonal * 0.5 + 600, Diagonal * 0.5 + 600, 1000)));

    // The recessed room lies beyond every boundary by its distance, and visuals fill it, so no edge shows. The
    // style measures the camera's room as its view margin.
    const TArray<FVector> Edge = {FVector(600, APaddleArena::HalfWidth, 1500), FVector(600, -APaddleArena::HalfWidth, 1500),
        FVector(Back, Goal.CenterY, Goal.Base + 500), FVector(-Back, -Goal.CenterY, Goal.Base + 500), FVector(Diagonal * 0.5, Diagonal * 0.5, 1500), FVector(-Diagonal * 0.5, -Diagonal * 0.5, 1500),
        FVector(0, 0, APaddleArena::RoofHeight), FVector(0, 0, 0)};
    for (const FVector& Point : Edge)
    {
        const double Margin = Style->ViewMargin(Point);
        if (Style->GetStyle() == EPaddleVisualStyle::Classic)
        {
            TestTrue(FString::Printf(TEXT("%s is %.0f cm inside the recessed room"), *Point.ToCompactString(), Margin),
                Point.Z == 0.0 ? Margin > APaddleArena::RecessDistance : FMath::Abs(Margin - APaddleArena::RecessDistance) < 1.0);
        }
        else
        {
            TestTrue(FString::Printf(TEXT("%s has %.0f cm free before outdoor scenery"), *Point.ToCompactString(), Margin),
                Margin >= APaddleArena::RecessDistance);
        }
    }
    TestTrue(TEXT("Visuals fill the recessed room, floor to roof"),
        Visible.Min.X <= -APaddleArena::RecessHalfLength && Visible.Max.X >= APaddleArena::RecessHalfLength
        && Visible.Min.Y <= -APaddleArena::RecessHalfWidth && Visible.Max.Y >= APaddleArena::RecessHalfWidth
        && Visible.Min.Z <= -1.0 && Visible.Max.Z >= APaddleArena::RecessRoofHeight);

    // Behind the goal, and over the ceiling: only a small patch near the sight lines fades, then returns.
    struct FView { const TCHAR* Name; FVector Eye; TArray<FPaddleSightFade::FTarget> Targets; int32 MostFaded; };
    const FVector Offset(0, Goal.CenterY, Goal.Base);
    const double Post = Goal.HalfWidth;
    const TArray<FView> Views = {
        {TEXT("behind the post"), Offset + FVector(Mouth + 200, Post + 87, 300),
            {{Offset + FVector(Mouth - 200, Post - 33, 300), 40.0, 70.0}}, 5},
        {TEXT("behind the goal"), Offset + FVector(Back + 350, 300, 700),
            {{Offset + FVector(Mouth - 900, 100, 120), 40.0, 70.0}, {Offset + FVector(2000, 0, 300), APaddleBall::Radius * 0.9, APaddleBall::Radius}}, 8},
        {TEXT("above the ceiling"), FVector(600, 200, APaddleArena::RoofHeight + 300),
            {{FVector(700, 0, APaddleArena::RoofHeight - 100), 40.0, 70.0}, {FVector(900, 100, 2300), APaddleBall::Radius * 0.9, APaddleBall::Radius}}, 6},
        {TEXT("outside a corner"), FVector(Diagonal * 0.5 + 330, Diagonal * 0.5 + 330, 1200),
            {{FVector(Diagonal * 0.5 - 30, Diagonal * 0.5 - 30, 1250), 40.0, 70.0}, {FVector(2000, 2000, 400), APaddleBall::Radius * 0.9, APaddleBall::Radius}}, 8},
    };
    for (const FView& View : Views)
    {
        for (int32 Frame = 0; Frame < 40; ++Frame) Fade.Update(View.Eye, View.Targets, 1.0 / 60.0);
        int32 Faded = 0, Far = 0, Hidden = 0;
        for (int32 Patch = 0; Patch < Fade.NumPatches(); ++Patch)
        {
            if (Fade.GetOpacity(Patch) >= 1.0) continue;
            ++Faded;
            Hidden += Fade.GetOpacity(Patch) < FPaddleSightFade::HiddenBelow;
            const FBox& Box = Fade.GetPatchBox(Patch);
            Far += FVector::Dist(Fade.GetPatchFrame(Patch).TransformPositionNoScale(Box.GetCenter()), View.Eye) > 3500.0;
        }
        AddInfo(FString::Printf(TEXT("Enclosure fade %s: %d patches faded (%d hidden), %d far"), View.Name, Faded, Hidden, Far));
        TestTrue(FString::Printf(TEXT("%s: only a local patch fades (%d, %d far)"), View.Name, Faded, Far), Faded >= 1 && Faded <= View.MostFaded && Far == 0);
        TestFalse(FString::Printf(TEXT("%s: the car stays in sight"), View.Name), PatchBlocks(Fade, View.Eye, View.Targets[0].Center));
        // Back inside the court, everything returns within a couple of seconds.
        const TArray<FPaddleSightFade::FTarget> None;
        for (int32 Frame = 0; Frame < 120; ++Frame) Fade.Update(FVector(600, 1000, 1000), None, 1.0 / 60.0);
        TestTrue(FString::Printf(TEXT("%s: every patch restores"), View.Name), FadeRestored(Fade));
    }
    Fade.Restore();
    return true;
}


namespace
{
    // What the supersonic checks track from frame to frame, reset at the start of each scenario.
    struct FSuperState
    {
        double LastFast = -1e9;     // last time the car was at supersonic speed
        double MinSince = 1e9;      // slowest speed since then
        double BelowSince = -1.0;   // since when the state has held with the speed under the threshold less the grace band
        double DroppedSince = -1.0; // since when the state has been off with the speed inside the grace period
        double PrevPull = 0.0;
        double PullOn = -1.0;       // first frame the pullback starts to grow
        double PullFull = -1.0;     // first frame it is complete
        double OffAt = -1.0;        // first frame the state ends after being on
        double PullZero = -1.0;     // first frame the pullback is back to nothing after that
        double MaxLink = 0.0;
        double MaxAhead = -1e9;
        double MaxPointZ = -1e9;
        double TakeoffAt = -1.0;
        double LandingAt = -1.0;
        double ActionAt = -1.0;
        FQuat StartRotation = FQuat::Identity;
        double YawTurned = 0.0;
        double MinPullback = 1e9;
        double MaxPullback = 0.0;
        double MaxStep = 0.0;
        int32 Transitions = 0;
        int32 Errors = 0;
        int32 Restarts = 0;
        int32 MostPoints = 0;
        int32 AirGrowth = 0;
        bool bPrimed = false;
        bool bPrevSuper = false;
        bool bPrevRecording = false;
        bool bEverOn = false;
        bool bCaptured = false;
        bool bReleased = false;
        bool bTurnDone = false;
        int32 PrevCount[2] = {0, 0};
        TArray<APaddleCar::FTrailPoint> Frozen[2];
    };

    const FVector SuperPark(1000, 3467, 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSupersonicTest, "PaddleLeague.Practice.Supersonic",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSupersonicTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("The supersonic test requires the car and ball"));
        return false;
    }
    APaddlePlayerController* Paddle = CastChecked<APaddlePlayerController>(Player);
    const FPaddlePreferences SavedPreferences = Paddle->Preferences;
    const bool bOriginalCamera = Car->IsBallCameraActive();
    const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("SupersonicScreens"));
    const TSharedRef<FSuperState> S = MakeShared<FSuperState>();
    constexpr double Threshold = PaddlePhysics::Supersonic;
    constexpr double Band = PaddlePhysics::Supersonic - PaddlePhysics::SupersonicMaintain;
    constexpr double FastSpeed = 3550.0;
    constexpr double FullPullback = 114.7;
    const double Distance = FPaddlePreferences().CameraDistanceCm();
    TestEqual(TEXT("The default camera distance is 2.70 m"), Distance, 270.);

    // Put the car at a spot with the given heading, no boost, and send it off at a speed along its path.
    const auto Place = [=](const FVector& Spot, double Yaw, const FVector& Velocity)
    {
        Car->ResetTo(FTransform(FRotator(0, Yaw, 0), Spot + FVector(0, 0, APaddleCar::RideHeight)));
        Car->BoostCharge = 0.0;
        Car->Launch(Velocity);
        Ball->ResetTo(SuperPark + FVector(0, 0, APaddleBall::Radius + 1.0));
    };
    const auto Fail = [=, this](const FString& Message)
    {
        if (++S->Errors <= 4) AddError(Message);
    };

    // Checks that must hold on every frame of every scenario.
    const auto Watch = [=, this](const TCHAR* Name, double Age)
    {
        FSuperState& St = *S;
        const double Now = World->GetTimeSeconds();
        const double Dt = World->GetDeltaSeconds();
        const double Speed = Car->GetVelocity().Size();
        const bool bSuper = Car->IsSupersonic();
        const double Pull = Car->GetSupersonicPull();
        const bool bRecording = Car->IsTrailRecording();

        // The pullback and the state are both ready only once the car has been reset and has started moving.
        if (St.bPrimed)
        {
            const double Step = FMath::Abs(Pull - St.PrevPull);
            St.MaxStep = FMath::Max(St.MaxStep, Step);
            if (Step > Dt / 0.2 * 1.02 + 1e-6) Fail(FString::Printf(TEXT("%s: pullback jumped by %.3f in %.4f s (age %.3f, %.3f to %.3f, speed %.0f, state %d)"),
                Name, Step, Dt, Age, St.PrevPull, Pull, Speed, bSuper));
            if (bSuper != St.bPrevSuper) ++St.Transitions;
        }
        St.bPrimed = true;
        St.PrevPull = Pull;
        St.bPrevSuper = bSuper;
        if (Pull < 0.0 || Pull > 1.0) Fail(FString::Printf(TEXT("%s: pullback progress %.3f out of range"), Name, Pull));
        if (FMath::Abs(Car->GetCameraPullbackCm()) > FullPullback * (1. - Paddle->Preferences.BallCamStiffness * 0.01) + 0.01)
            Fail(FString::Printf(TEXT("%s: pullback %.2f cm exceeds stiffness limit"), Name, Car->GetCameraPullbackCm()));
        Car->BoostCharge = 0.0;

        // The state itself: held for the grace period after a small dip, off at once after a real drop.
        if (Speed >= Threshold + 20.0)
        {
            St.LastFast = Now;
            St.MinSince = Speed;
        }
        else St.MinSince = FMath::Min(St.MinSince, Speed);
        // Allow for the shown speed trailing the physics step by a frame or two before calling a mismatch.
        const bool bLow = Speed < Threshold - Band - 50.0;
        // The reference keeps the state under the threshold only until it has lasted a second in all, so with every
        // scenario fast for at least 0.3 s first, a dip is safely inside that for 0.55 s.
        const bool bInGrace = Now - St.LastFast < 0.55 && St.MinSince >= Threshold - Band + 50.0;
        if (bSuper && bLow) { if (St.BelowSince < 0.0) St.BelowSince = Now; } else St.BelowSince = -1.0;
        if (!bSuper && bInGrace) { if (St.DroppedSince < 0.0) St.DroppedSince = Now; } else St.DroppedSince = -1.0;
        if (Age > 0.1 && St.DroppedSince >= 0.0 && Now - St.DroppedSince > 0.12)
            Fail(FString::Printf(TEXT("%s: the state dropped at %.0f during the grace period"), Name, Speed));
        if (Age > 0.1 && St.BelowSince >= 0.0 && Now - St.BelowSince > 0.12)
            Fail(FString::Printf(TEXT("%s: the state held at %.0f after a real drop"), Name, Speed));
        if (Age > 0.1 && Now - St.LastFast > 1.25 && bSuper) Fail(FString::Printf(TEXT("%s: the state outlasted its grace period"), Name));
        if (bSuper) St.bEverOn = true;
        if (St.bEverOn && !bSuper && St.OffAt < 0.0) St.OffAt = Now;
        if (St.PullFull < 0.0 && Pull >= 1.0) St.PullFull = Now;
        if (St.PullOn < 0.0 && Pull > 0.0) St.PullOn = Now - Dt;
        if (St.OffAt >= 0.0 && St.PullZero < 0.0 && Pull <= 0.0) St.PullZero = Now;
        if (Pull > 0.999 && Car->GetBallCamGlide() < 0.002) St.MaxPullback = FMath::Max(St.MaxPullback, Car->GetCameraPullbackCm());

        // Trails: behind the car along its travel, short links only, nothing recorded off a surface, a new run after each gap.
        const FVector Here = Car->GetActorLocation();
        const FVector Travel = Car->GetVelocity().GetSafeNormal();
        int32 Count = 0;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const TArray<APaddleCar::FTrailPoint>& Points = Car->GetTrailPoints(Side);
            Count += Points.Num();
            St.MostPoints = FMath::Max(St.MostPoints, Points.Num());
            for (int32 Index = 0; Index < Points.Num(); ++Index)
            {
                St.MaxPointZ = FMath::Max(St.MaxPointZ, Points[Index].Location.Z);
                if (Speed > 600.0)
                {
                    const double Ahead = FVector::DotProduct(Points[Index].Location - Here, Travel);
                    St.MaxAhead = FMath::Max(St.MaxAhead, Ahead);
                    if (Ahead > 100.0) Fail(FString::Printf(TEXT("%s: a trail point is %.0f cm ahead of the car"), Name, Ahead));
                }
                if (Index > 0 && !Points[Index].bBreak)
                {
                    const double Link = FVector::Dist(Points[Index].Location, Points[Index - 1].Location);
                    St.MaxLink = FMath::Max(St.MaxLink, Link);
                    if (Link > 150.0) Fail(FString::Printf(TEXT("%s: a trail link spans %.0f cm"), Name, Link));
                }
            }
            if (!bRecording && !St.bPrevRecording && Points.Num() > St.PrevCount[Side]) ++St.AirGrowth;
            St.PrevCount[Side] = Points.Num();
            if (Side == 0 && bRecording && !St.bPrevRecording && !Points.IsEmpty())
            {
                ++St.Restarts;
                if (!Points.Last().bBreak) Fail(FString::Printf(TEXT("%s: a new run joins the points before the gap"), Name));
            }
        }
        St.bPrevRecording = bRecording;
    };

    // One scenario: set up on its first frame, then run the per-frame checks and its own steps until it says it is done.
    const auto Scenario = [=, this](const TCHAR* Name, TFunction<void()> Setup, TFunction<bool(double)> Frame)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0.0)
            {
                Began = Now;
                *S = FSuperState();
                Setup();
                return false;
            }
            const double Age = Now - Began;
            Watch(Name, Age);
            if (!Frame(Age)) return false;
            TestEqual(FString::Printf(TEXT("%s: frame checks"), Name), S->Errors, 0);
            AddInfo(FString::Printf(TEXT("%s: speed %.0f, state %d, pull %.2f, pullback %.2f cm, camera %.1f cm, points %d/%d, max link %.0f, max ahead %.0f, transitions %d, max pull step %.3f"),
                Name, Car->GetVelocity().Size(), Car->IsSupersonic(), Car->GetSupersonicPull(), Car->GetCameraPullbackCm(),
                Car->GetCameraDistanceCm(), Car->GetTrailPoints(0).Num(), Car->GetTrailPoints(1).Num(), S->MaxLink, S->MaxAhead,
                S->Transitions, S->MaxStep));
            return true;
        }));
    };
    const auto Shot = [=](const TCHAR* File)
    {
        if (bCapture) FScreenshotRequest::RequestScreenshot(File, true, false);
    };

    // Settle into ball cam first, so no scenario includes the switch.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Paddle->Preferences = {};
        Game->ResetPractice(*Car);
        if (!Car->IsBallCameraActive()) TapKey(*Player, EKeys::V);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.6));

    const FVector Lane(-4667, 0, 0);
    const FVector Along(1, 0, 0);

    // Measure maximum stretch with the ball straight ahead, beyond the end of the run.
    Scenario(TEXT("Ground"), [=]
    {
        Paddle->Preferences = {};
        Paddle->Preferences.BallCamStiffness = 0;
        Place(Lane, 0.0, Along * FastSpeed);
        Ball->ResetTo(FVector(1000, 0, APaddleBall::Radius + 1.0));
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        Car->Launch(Along * FastSpeed);
        if (Age > 0.7 && !St.bCaptured)
        {
            St.bCaptured = true;
            Shot(TEXT("Supersonic_Ground.png"));
        }
        if (Age < 1.0) return false;
        TestTrue(TEXT("Ground: the state is on at full speed"), Car->IsSupersonic());
        const double Dt = World->GetDeltaSeconds();
        const double Ease = St.PullFull - St.PullOn;
        TestTrue(TEXT("Ground: the supersonic lens bonus takes about 0.2 s"), Ease > 0.18 && Ease < 0.2 + 1.5 * Dt + 0.01);
        TestTrue(TEXT("Ground: full soft-camera stretch"), FMath::Abs(St.MaxPullback - FullPullback) < 0.4);
        TestTrue(TEXT("Ground: the camera reaches full extension"), FMath::Abs(Car->GetCameraDistanceCm() - Distance - FullPullback) < 0.6);
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const TArray<APaddleCar::FTrailPoint>& Points = Car->GetTrailPoints(Side);
            TestTrue(FString::Printf(TEXT("Ground: trail %d has recent points (%d)"), Side, Points.Num()), Points.Num() >= 8);
            TestTrue(FString::Printf(TEXT("Ground: trail %d is made of one run"), Side), St.Restarts <= 1);
            if (!Points.IsEmpty())
            {
                TestTrue(FString::Printf(TEXT("Ground: trail %d starts within half a second"), Side),
                    World->GetTimeSeconds() - Points[0].Time <= 0.46);
                TestTrue(FString::Printf(TEXT("Ground: trail %d lies on the floor"), Side), Points[0].Location.Z < 20.0);
            }
        }
        // The two trails are the two rear wheels, one track width apart.
        if (!Car->GetTrailPoints(0).IsEmpty() && !Car->GetTrailPoints(1).IsEmpty())
        {
            const double Gap = FMath::Abs(Car->GetTrailPoints(1).Last().Location.Y - Car->GetTrailPoints(0).Last().Location.Y);
            TestTrue(FString::Printf(TEXT("Ground: twin trails are a track width apart (%.0f)"), Gap),
                FMath::Abs(Gap - 2.0 * Car->ShownTrackHalf()) < 12.0);
        }
        // Dynamic FOV leaves the stored lens and automatic aim untouched.
        const FMinimalViewInfo View = Player->PlayerCameraManager->GetCameraCacheView();
        TestTrue(TEXT("Ground: ten additional degrees at top speed"), FMath::Abs(View.FOV - Paddle->Preferences.FieldOfView - 10.f) < 0.1f);
        const FRotator Toward = (Ball->GetActorLocation() - View.Location).Rotation();
        const FRotator Off = (View.Rotation - Toward).GetNormalized();
        TestTrue(FString::Printf(TEXT("Ground: the camera still aims at the ball (%.2f, %.2f deg off)"), Off.Pitch, Off.Yaw),
            FMath::Abs(Off.Pitch) < 0.6 && FMath::Abs(Off.Yaw) < 0.6);
        TestEqual(TEXT("Ground: saved distance"), Paddle->Preferences.Distance, FPaddlePreferences().Distance);
        TestEqual(TEXT("Ground: stiffness"), Paddle->Preferences.BallCamStiffness, 0);
        return true;
    });

    // A small dip below the threshold keeps the state for the grace period: the same pullback, with the chevrons on.
    Scenario(TEXT("Dip"), [=]
    {
        Paddle->Preferences = {};
        Place(Lane, 0.0, Along * FastSpeed);
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        // Full speed, then held a little under the threshold, inside the band that keeps the state.
        if (St.ActionAt < 0.0 && Age >= 0.3) St.ActionAt = Age;
        Car->Launch(Along * (St.ActionAt < 0.0 ? FastSpeed : Threshold - 60.0));
        const double Since = St.ActionAt < 0.0 ? -1.0 : Age - St.ActionAt;
        if (Since > 0.1 && !St.bCaptured)
        {
            St.bCaptured = true;
            TestTrue(TEXT("Dip: the state holds just after a small dip"), Car->IsSupersonic());
            TestTrue(TEXT("Dip: the pullback holds"), Car->GetSupersonicPull() > 0.999);
        }
        if (Since > 0.5 && !St.bReleased)
        {
            St.bReleased = true;
            TestTrue(TEXT("Dip: the state is still on half a second after the dip"), Car->IsSupersonic() && Car->GetSupersonicPull() > 0.999);
        }
        if (Since < 1.3) return false;
        // Under the threshold the reference keeps the state until it has lasted one second in all: the car was
        // supersonic for about 0.3 s before the dip, so it ends about 0.7 s after it.
        const double Ended = St.OffAt - (World->GetTimeSeconds() - Since);
        AddInfo(FString::Printf(TEXT("Dip: the state ended %.2f s after the dip"), Ended));
        TestTrue(TEXT("Dip: the state ends once it has lasted a second"), Ended > 0.6 && Ended < 0.8);
        TestFalse(TEXT("Dip: the state is over after the grace period"), Car->IsSupersonic());
        TestTrue(TEXT("Dip: supersonic cue ends while normal stretch remains"), Car->GetSupersonicPull() <= 0.0
            && Car->GetCameraPullbackCm() > 0.
            && Car->GetCameraPullbackCm() < FullPullback * (1. - Paddle->Preferences.BallCamStiffness * 0.01));
        return true;
    });

    // Hard braking ends the state at once, and the camera eases forward over 0.2 s.
    Scenario(TEXT("Brake"), [=]
    {
        Paddle->Preferences = {};
        Place(Lane, 0.0, Along * FastSpeed);
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        if (St.ActionAt < 0.0) Car->Launch(Along * FastSpeed);
        if (Age >= 0.35 && St.ActionAt < 0.0)
        {
            St.ActionAt = Age;
            TestTrue(TEXT("Brake: the state is on before braking"), Car->IsSupersonic() && Car->GetSupersonicPull() > 0.999);
            SendKey(*Player, EKeys::S, IE_Pressed);
        }
        if (St.PullZero < 0.0 && Age < 1.6) return false;
        SendKey(*Player, EKeys::S, IE_Released);
        const double Dt = World->GetDeltaSeconds();
        const double Gone = St.PullZero - St.OffAt;
        AddInfo(FString::Printf(TEXT("Brake: state off %.3f s after the brake, pullback gone %.3f s later"),
            St.OffAt - (World->GetTimeSeconds() - Age + St.ActionAt), Gone));
        TestTrue(TEXT("Brake: the state ends with the speed"), St.OffAt > 0.0 && St.OffAt - (World->GetTimeSeconds() - Age + St.ActionAt) < 0.4);
        TestTrue(TEXT("Brake: the camera eases forward over 0.2 s"), St.PullZero > 0.0 && Gone > 0.17 && Gone < 0.2 + 1.5 * Dt + 0.03);
        TestFalse(TEXT("Brake: chevrons are off"), Car->IsSupersonic());
        return true;
    });

    // A car sliding sideways at speed, and one travelling backwards, count as supersonic; trails stay behind the travel.
    for (const bool bBackwards : {false, true})
    {
        Scenario(bBackwards ? TEXT("Backwards") : TEXT("Sideways"), [=]
        {
            Paddle->Preferences = {};
            Paddle->Preferences.BallCamStiffness = 100;
            Place(Lane, bBackwards ? 180.0 : 90.0, Along * FastSpeed);
        },
        [=, this](double Age)
        {
            Car->Launch(Along * FastSpeed);
            if (Age < 0.5) return false;
            TestTrue(bBackwards ? TEXT("Backwards: the state is on") : TEXT("Sideways: the state is on early in the slide"),
                bBackwards ? Car->IsSupersonic() : S->bEverOn);
            if (bBackwards)
            {
                TestTrue(TEXT("Backwards: pullback in full"), Car->GetSupersonicPull() > 0.999);
                TestTrue(TEXT("Backwards: both trails are drawn"), Car->GetTrailPoints(0).Num() > 4 && Car->GetTrailPoints(1).Num() > 4);
            }
            return true;
        });
    }

    // Repeated crossings of the threshold in both directions: the state follows, the camera never jumps.
    Scenario(TEXT("Crossings"), [=]
    {
        Paddle->Preferences = {};
        Place(Lane, 0.0, Along * FastSpeed);
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        const int32 Beat = FMath::FloorToInt(Age / 0.25);
        Car->Launch(Along * (Beat % 2 == 0 ? FastSpeed : 1800.0));
        if (Beat != static_cast<int32>(St.ActionAt) && Beat >= 1 && Beat <= 6)
        {
            St.ActionAt = Beat;
            Car->Launch(Along * (Beat % 2 == 0 ? FastSpeed : 1800.0));
        }
        if (Age < 1.9) return false;
        TestTrue(FString::Printf(TEXT("Crossings: the state follows the speed (%d changes)"), S->Transitions), S->Transitions >= 4);
        TestTrue(FString::Printf(TEXT("Crossings: the pullback never jumps (largest step %.3f)"), S->MaxStep), S->MaxStep <= World->GetDeltaSeconds() / 0.2 * 1.02 + 1e-6);
        return true;
    });

    // A full-speed jump with a half turn in the air: nothing recorded off the surface, nothing swinging round with the nose.
    Scenario(TEXT("Spin"), [=]
    {
        Paddle->Preferences = {};
        Place(FVector(-4800, 0, 0), 0.0, Along * FastSpeed);
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        const double Now = World->GetTimeSeconds();
        if (St.ActionAt < 0.0) Car->Launch(Along * FastSpeed);
        if (St.ActionAt < 0.0 && Age >= 0.12)
        {
            St.ActionAt = Age;
            TapKey(*Player, EKeys::E);
        }
        if (St.ActionAt >= 0.0 && St.TakeoffAt < 0.0 && Age > St.ActionAt + 0.03 && !Car->IsTrailRecording())
        {
            // Off the surface: turn with the steering, and a little later add a flip, so the nose swings right round.
            St.TakeoffAt = Now;
            St.StartRotation = Car->GetActorQuat();
            SendKey(*Player, EKeys::D, IE_Pressed);
        }
        if (St.TakeoffAt >= 0.0 && St.LandingAt < 0.0)
        {
            St.YawTurned = FMath::Max(St.YawTurned, FMath::RadiansToDegrees(St.StartRotation.AngularDistance(Car->GetActorQuat())));
            if (!St.bReleased && Now - St.TakeoffAt > 0.15)
            {
                St.bReleased = true;
                TapKey(*Player, EKeys::E);
            }
            if (St.YawTurned >= 175.0 && !St.bTurnDone)
            {
                SendKey(*Player, EKeys::D, IE_Released);
                St.bTurnDone = true;
                AddInfo(FString::Printf(TEXT("Spin: turned %.0f degrees in %.2f s"), St.YawTurned, Now - St.TakeoffAt));
            }
        }
        if (St.TakeoffAt >= 0.0 && Now - St.TakeoffAt > 0.04 && St.Frozen[0].IsEmpty() && St.Frozen[1].IsEmpty())
        {
            // Everything recorded up to takeoff, to compare against while the car is in the air.
            for (int32 Side = 0; Side < 2; ++Side) St.Frozen[Side] = Car->GetTrailPoints(Side);
            TestTrue(TEXT("Spin: there were trails before the jump"), St.Frozen[0].Num() > 4 && St.Frozen[1].Num() > 4);
            TestFalse(TEXT("Spin: nothing is recorded in the air"), Car->IsTrailRecording());
        }
        const bool bAirborne = St.TakeoffAt >= 0.0 && St.LandingAt < 0.0 && Now - St.TakeoffAt > 0.04 && !Car->IsTrailRecording();
        if (bAirborne && !St.Frozen[0].IsEmpty())
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const TArray<APaddleCar::FTrailPoint>& Points = Car->GetTrailPoints(Side);
                if (Points.Num() > St.Frozen[Side].Num()) Fail(TEXT("Spin: a point was added in the air"));
                for (const APaddleCar::FTrailPoint& Point : Points)
                {
                    if (!St.Frozen[Side].ContainsByPredicate([&](const APaddleCar::FTrailPoint& P) { return P.Location.Equals(Point.Location, 0.01); }))
                        Fail(TEXT("Spin: a point moved in the air"));
                }
            }
            if (!St.bCaptured && St.YawTurned > 100.0)
            {
                St.bCaptured = true;
                Shot(TEXT("Supersonic_Spin.png"));
            }
        }
        // Landed upright: send it off again at speed, so the trails start a new run.
        if (St.TakeoffAt >= 0.0 && St.LandingAt < 0.0 && Now - St.TakeoffAt > 0.4 && Car->IsDriving() && Car->GetActorUpVector().Z > 0.9)
        {
            St.LandingAt = Now;
            SendKey(*Player, EKeys::D, IE_Released);
            Car->Launch(Car->GetActorForwardVector() * FastSpeed);
        }
        if (St.LandingAt < 0.0 && Age < 4.0) return false;
        if (St.LandingAt >= 0.0 && Now - St.LandingAt < 0.4 && Age < 4.5) return false;
        SendKey(*Player, EKeys::D, IE_Released);
        AddInfo(FString::Printf(TEXT("Spin: nose and body turned %.0f degrees, landed %.2f s after takeoff"), St.YawTurned, St.LandingAt - St.TakeoffAt));
        TestTrue(TEXT("Spin: the car turned half way round in the air"), St.YawTurned >= 170.0);
        TestTrue(FString::Printf(TEXT("Spin: the car landed and the trails started a new run (%d)"), St.Restarts), St.LandingAt >= 0.0 && St.Restarts >= 1);
        TestEqual(TEXT("Spin: no point was added while off the surface"), St.AirGrowth, 0);
        TestTrue(FString::Printf(TEXT("Spin: no link bridges the jump (longest %.0f cm)"), St.MaxLink), St.MaxLink < 150.0);
        TestTrue(FString::Printf(TEXT("Spin: no trail point ever ahead of the car (%.0f cm)"), St.MaxAhead), St.MaxAhead <= 100.0);
        return true;
    });

    // A ball overhead tilts the view but keeps the camera on its boom, so the pullback still applies, and only it.
    Scenario(TEXT("Overhead"), [=]
    {
        Paddle->Preferences = {};
        Place(Lane, 0.0, Along * FastSpeed);
    },
    [=, this](double Age)
    {
        Ball->ResetTo(Car->GetActorLocation() + FVector(100, 0, 1000));
        Car->Launch(Along * FastSpeed);
        if (Age < 1.0) return false;
        TestTrue(TEXT("Overhead: the state is on"), Car->IsSupersonic() && Car->GetSupersonicPull() > 0.999);
        AddInfo(FString::Printf(TEXT("Overhead: pullback %.2f cm of %.2f"), Car->GetCameraPullbackCm(), FullPullback));
        TestTrue(FString::Printf(TEXT("Overhead: the camera stays on its boom plus the pullback (%.1f cm)"), Car->GetCameraDistanceCm()),
            Car->GetCameraDistanceCm() <= Distance + FullPullback + 0.6);
        return true;
    });

    // Up a wall: the trails follow the surface up, and the ball cam keeps its view.
    Scenario(TEXT("Wall"), [=]
    {
        Paddle->Preferences = {};
        Place(FVector(-2000, 1467, 0), 90.0, FVector(0, FastSpeed, 0));
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        if (Age < 1.6 && Car->IsDriving()) Car->Launch(Car->GetActorForwardVector() * FastSpeed);
        if (Car->GetActorUpVector().Z < 0.25 && Car->GetActorLocation().Z > 333.0 && !St.bCaptured)
        {
            St.bCaptured = true;
            Shot(TEXT("Supersonic_Wall.png"));
        }
        if (Age < 1.8) return false;
        AddInfo(FString::Printf(TEXT("Wall: highest trail point %.0f, car height %.0f, pullback %.2f cm"), St.MaxPointZ, Car->GetActorLocation().Z, Car->GetCameraPullbackCm()));
        TestTrue(TEXT("Wall: trails were recorded up the wall"), St.MaxPointZ > 267.0);
        return true;
    });

    // A reset clears the history and the cues.
    Scenario(TEXT("Reset"), [=]
    {
        Paddle->Preferences = {};
        Place(Lane, 0.0, Along * FastSpeed);
    },
    [=, this](double Age)
    {
        if (Age < 0.6) { Car->Launch(Along * FastSpeed); return false; }
        TestTrue(TEXT("Reset: there is history to clear"), Car->GetTrailPoints(0).Num() > 4 && Car->GetTrailPoints(1).Num() > 4 && Car->IsSupersonic());
        Game->ResetPractice(*Car);
        TestTrue(TEXT("Reset: the trails are cleared"), Car->GetTrailPoints(0).IsEmpty() && Car->GetTrailPoints(1).IsEmpty() && !Car->IsTrailRecording());
        TestTrue(TEXT("Reset: the cues are off"), !Car->IsSupersonic() && Car->GetSupersonicPull() <= 0.0 && Car->GetCameraPullbackCm() <= 0.0);
        return true;
    });

    // The bot's trails are recorded and drawn the same way, and it gets no camera response.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Game->ResetPractice(*Car);
        Game->StartDuel();
        Game->SkipIntroduction();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1.0, bLaunched = false]() mutable
    {
        APaddleCar* Bot = Game->GetBot();
        if (!Bot) return false;
        const double Now = World->GetTimeSeconds();
        if (Game->GetPhase() != EDuelPhase::Playing && Game->GetPhase() != EDuelPhase::Kickoff) return false;
        if (!bLaunched)
        {
            bLaunched = true;
            Began = Now;
            Bot->Launch(FVector(-FastSpeed, 0, 0));
            return false;
        }
        if (Now - Began < 0.2) return false;
        const bool bOn = Bot->IsSupersonic();
        AddInfo(FString::Printf(TEXT("Bot: speed %.0f, state %d, points %d/%d, pull %.2f"), Bot->GetVelocity().Size(), bOn,
            Bot->GetTrailPoints(0).Num(), Bot->GetTrailPoints(1).Num(), Bot->GetSupersonicPull()));
        TestTrue(TEXT("Bot: reaches the supersonic state"), bOn);
        TestTrue(TEXT("Bot: both trails are recorded"), Bot->GetTrailPoints(0).Num() > 3 && Bot->GetTrailPoints(1).Num() > 3);
        TestTrue(TEXT("Bot: no camera response"), Bot->GetSupersonicPull() <= 0.0 && Bot->GetCameraPullbackCm() <= 0.0);
        const FVector Travel = Bot->GetVelocity().GetSafeNormal();
        for (int32 Side = 0; Side < 2; ++Side)
        {
            for (const APaddleCar::FTrailPoint& Point : Bot->GetTrailPoints(Side))
            {
                if (FVector::DotProduct(Point.Location - Bot->GetActorLocation(), Travel) > 100.0) AddError(TEXT("Bot: a trail point is ahead of the bot"));
            }
        }
        Game->ReturnToTraining();
        return true;
    }));

    // Put everything back.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        Paddle->Preferences = SavedPreferences;
        Game->ResetPractice(*Car);
        if (Car->IsBallCameraActive() != bOriginalCamera) TapKey(*Player, EKeys::V);
        return true;
    }));
    return true;
}

namespace
{
    // Everything a style swap must leave exactly as it was: bodies, boost, pads, the match and the clock.
    struct FSwapSnapshot
    {
        TArray<FTransform> Poses;
        TArray<FVector> Velocities;
        TArray<FVector> Spins;
        TArray<double> Masses;
        TArray<FVector> Centres;
        TArray<FVector> Inertias;
        TArray<double> Boost;
        TArray<int64> PadReady;
        TArray<bool> PadAvailable;
        double Clock = 0.0;
        double PhaseTime = 0.0;
        double WorldTime = 0.0;
        int32 Phase = 0;
        int32 PlayerGoals = 0;
        int32 BotGoals = 0;
        bool bOvertime = false;
    };

    bool SameTransform(const FTransform& A, const FTransform& B)
    {
        return A.GetTranslation() == B.GetTranslation() && A.GetRotation() == B.GetRotation() && A.GetScale3D() == B.GetScale3D();
    }

    // Every registered component in the world, to catch a swap that leaves anything behind.
    int32 CountRegisteredComponents(const UWorld* World)
    {
        int32 Count = 0;
        for (TObjectIterator<UActorComponent> It; It; ++It)
        {
            Count += It->GetWorld() == World && It->IsRegistered() && IsValid(*It);
        }
        return Count;
    }

    int32 CountStyles(UWorld* World)
    {
        int32 Count = 0;
        for (TActorIterator<APaddleCourtStyle> It(World); It; ++It) Count += IsValid(*It);
        return Count;
    }

    void CheckCourtLights(FAutomationTestBase& Test, APaddleCourtStyle& Style)
    {
        const bool bOutdoor = Style.GetStyle() != EPaddleVisualStyle::Classic;
        const auto* Post = Style.FindComponentByClass<UPostProcessComponent>();
        if (Test.TestNotNull(TEXT("Court has post-processing settings"), Post))
        {
            const auto& S = Post->Settings;
            Test.TestTrue(TEXT("Subtle bloom and faint lens flare"), Post->bUnbound &&
                S.bOverride_BloomIntensity && S.BloomIntensity <= .2f &&
                S.bOverride_LensFlareIntensity && S.LensFlareIntensity <= .05f);
            Test.TestTrue(TEXT("No film grain or gameplay focus blur"),
                S.bOverride_FilmGrainIntensity && S.FilmGrainIntensity == 0.f &&
                S.bOverride_DepthOfFieldFocalDistance && S.DepthOfFieldFocalDistance == 0.f);
            if (bOutdoor) Test.TestTrue(TEXT("Outdoor exposure stays fixed"),
                S.bOverride_AutoExposureMethod && S.AutoExposureMethod == AEM_Manual);
        }
        int32 Lights = 0, Suns = 0;
        for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
        {
            if (!IsValid(*It) || !It->IsRegistered() || It->GetWorld() != Style.GetWorld()) continue;
            ++Lights;
            Test.TestTrue(TEXT("Only the active court has directional lights"), It->GetOwner() == &Style);
            if (It->CastShadows) ++Suns;
            if (bOutdoor)
                Test.TestEqual(TEXT("Only the outdoor sun has forward shading priority"),
                    It->ForwardShadingPriority, It->CastShadows ? 1 : 0);
            if (Style.GetStyle() == EPaddleVisualStyle::Stadium && It->CastShadows)
                Test.TestTrue(TEXT("Stadium keeps a broad, warm sun"),
                    It->LightSourceAngle > 1.f && It->GetLightColor().R > It->GetLightColor().B);
        }
        Test.TestEqual(TEXT("One shadow-casting sun"), Suns, 1);
        Test.TestEqual(TEXT("Only outdoor courts have directional fill"), Lights, bOutdoor ? 2 : 1);
    }

    int32 CountComponents(const AActor* Actor)
    {
        TInlineComponentArray<UActorComponent*> Components(Actor);
        return Components.Num();
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleStyleSwapTest, "PaddleLeague.Style.Swap",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleStyleSwapTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall() || !Game->GetArena() || !Game->GetStyle())
    {
        AddError(TEXT("Style swap test needs a practice car, the arena, the ball and a court style"));
        return false;
    }
    APaddleBall* Ball = Game->GetBall();
    APaddleArena* Arena = Game->GetArena();
    // The forced load failure below logs this once.
    AddExpectedMessage(TEXT("Couldn't load"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);

    if (Game->IsDuel()) Game->ReturnToTraining();
    Game->StartDuel();
    Game->SkipIntroduction(); // This test starts at the first live pad pickup.
    APaddleCar* Bot = Game->GetBot();
    if (!TestNotNull(TEXT("The duel has a bot"), Bot)) return false;

    const auto Snapshot = [Game, Arena, World](const TArray<AActor*>& Bodies)
    {
        FSwapSnapshot State;
        for (const AActor* Actor : Bodies)
        {
            const UPrimitiveComponent* Root = CastChecked<UPrimitiveComponent>(Actor->GetRootComponent());
            State.Poses.Add(Root->GetComponentTransform());
            State.Velocities.Add(Root->GetPhysicsLinearVelocity());
            State.Spins.Add(Root->GetPhysicsAngularVelocityInRadians());
            State.Masses.Add(Root->GetMass());
            State.Centres.Add(Root->GetCenterOfMass());
            State.Inertias.Add(Root->GetInertiaTensor());
            if (const APaddleCar* Driver = Cast<APaddleCar>(Actor)) State.Boost.Add(Driver->GetBoostCharge());
        }
        for (const APaddleArena::FBoostPad& Pad : Arena->BoostPads)
        {
            State.PadReady.Add(Pad.ReadyStep);
            State.PadAvailable.Add(Pad.bAvailable);
        }
        State.Clock = Game->GetClock();
        State.PhaseTime = Game->GetPhaseTime();
        State.WorldTime = World->GetTimeSeconds();
        State.Phase = static_cast<int32>(Game->GetPhase());
        State.PlayerGoals = Game->GetPlayerGoals();
        State.BotGoals = Game->GetBotGoals();
        State.bOvertime = Game->IsOvertime();
        return State;
    };
    const auto Compare = [this](const FSwapSnapshot& A, const FSwapSnapshot& B, const TCHAR* When)
    {
        bool bSame = A.Poses.Num() == B.Poses.Num();
        for (int32 Index = 0; bSame && Index < A.Poses.Num(); ++Index)
        {
            const bool bBody = SameTransform(A.Poses[Index], B.Poses[Index]) && A.Velocities[Index] == B.Velocities[Index]
                && A.Spins[Index] == B.Spins[Index];
            const bool bMass = A.Masses[Index] == B.Masses[Index] && A.Centres[Index] == B.Centres[Index] && A.Inertias[Index] == B.Inertias[Index];
            TestTrue(FString::Printf(TEXT("%s: body %d keeps its pose and velocities bit for bit"), When, Index), bBody);
            TestTrue(FString::Printf(TEXT("%s: body %d keeps its mass, centre of mass and inertia"), When, Index), bMass);
            bSame &= bBody && bMass;
        }
        TestTrue(FString::Printf(TEXT("%s: boost is unchanged"), When), A.Boost == B.Boost);
        TestTrue(FString::Printf(TEXT("%s: pad timers are unchanged"), When), A.PadReady == B.PadReady && A.PadAvailable == B.PadAvailable);
        TestTrue(FString::Printf(TEXT("%s: clock, phase, score and world time are unchanged"), When),
            A.Clock == B.Clock && A.PhaseTime == B.PhaseTime && A.WorldTime == B.WorldTime && A.Phase == B.Phase
            && A.PlayerGoals == B.PlayerGoals && A.BotGoals == B.BotGoals && A.bOvertime == B.bOvertime);
    };

    // Count channels a primitive blocks or overlaps, and whether it collides at all.
    const auto CheckVisualOnly = [this](const TArray<UPrimitiveComponent*>& Parts, const TCHAR* What)
    {
        int32 Collides = 0, Responds = 0;
        for (const UPrimitiveComponent* Part : Parts)
        {
            Collides += Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Part->IsCollisionEnabled();
            // ECC_MAX also counts ECC_OverlapAll_Deprecated, which has no slot in the response array, so stop before it.
            for (int32 Channel = 0; Channel < ECC_OverlapAll_Deprecated; ++Channel)
            {
                Responds += Part->GetCollisionResponseToChannel(static_cast<ECollisionChannel>(Channel)) != ECR_Ignore;
            }
        }
        AddInfo(FString::Printf(TEXT("%s: %d parts, %d collide, %d channel responses"), What, Parts.Num(), Collides, Responds));
        TestTrue(FString::Printf(TEXT("%s exist"), What), Parts.Num() > 0);
        TestEqual(FString::Printf(TEXT("%s collide with nothing"), What), Collides, 0);
        TestEqual(FString::Printf(TEXT("%s respond to no channel"), What), Responds, 0);
    };
    const auto SkinParts = [](const AActor& Actor, USceneComponent* Root, const TArray<TObjectPtr<USceneComponent>>* Hubs)
    {
        // GetChildrenComponents empties its output, so collect per parent.
        TArray<USceneComponent*> Parents = {Root};
        if (Hubs) for (USceneComponent* Hub : *Hubs) Parents.Add(Hub);
        TArray<UPrimitiveComponent*> Parts;
        for (const USceneComponent* Parent : Parents)
        {
            TArray<USceneComponent*> Children;
            Parent->GetChildrenComponents(true, Children);
            for (USceneComponent* Child : Children)
            {
                if (UPrimitiveComponent* Part = Cast<UPrimitiveComponent>(Child)) Parts.Add(Part);
            }
        }
        return Parts;
    };

    enum class EStep { Kickoff, SmallPad, LargePad, Launch, Pause, Swap, Resume, Done };
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Step = EStep::Kickoff, Since = World->GetTimeSeconds(), Frames = 0, Boost = 0.0]() mutable
        {
            const double Age = World->GetTimeSeconds() - Since;
            if (Age > 8.0 && Step != EStep::Done)
            {
                AddError(FString::Printf(TEXT("Style swap step %d stalled in phase %d"), int32(Step), int32(Game->GetPhase())));
                if (World->IsPaused()) TapKey(*Player, EKeys::Escape);
                Game->ReturnToTraining();
                return true;
            }
            switch (Step)
            {
            case EStep::Kickoff:
                // Pads only count once the cars may drive.
                if (Game->GetPhase() != EDuelPhase::Kickoff && Game->GetPhase() != EDuelPhase::Playing) return false;
                Car->ResetTo(OnPad(false));
                Boost = Car->GetBoostCharge();
                break;
            case EStep::SmallPad:
                if (Age < 0.2) return false;
                TestTrue(TEXT("The car picks up a small pad"), Car->GetBoostCharge() > Boost);
                Boost = Car->GetBoostCharge();
                Car->ResetTo(OnPad(true));
                break;
            case EStep::LargePad:
                if (Age < 0.2) return false;
                TestTrue(TEXT("The car picks up a large pad"), Car->GetBoostCharge() > Boost);
                Car->Launch(FVector(300, 150, 900));
                break;
            case EStep::Launch:
                if (Age < 0.3) return false;
                TestTrue(TEXT("The car is airborne"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 100.0);
                TapKey(*Player, EKeys::Escape);
                Frames = 0;
                break;
            case EStep::Pause:
                if (++Frames < 5) return false;
                TestTrue(TEXT("The settings menu pauses the duel"), World->IsPaused());
                break;
            case EStep::Swap:
            {
                const TArray<AActor*> Bodies = {Car, Bot, Ball};
                const FSwapSnapshot Before = Snapshot(Bodies);
                int32 PadsUsed = 0;
                for (const bool bAvailable : Before.PadAvailable) PadsUsed += !bAvailable;
                TestTrue(FString::Printf(TEXT("Pads are in use (%d)"), PadsUsed), PadsUsed >= 2);
                const int32 Registered = CountRegisteredComponents(World);
                const int32 CarComponents = CountComponents(Car);
                const int32 BotComponents = CountComponents(Bot);
                const int32 BallComponents = CountComponents(Ball);
                const int32 StyleComponents = CountComponents(Game->GetStyle());
                const int32 CarSkin = SkinParts(*Car, Car->GetSkinRoot(), &Car->GetWheelHubs()).Num();
                const int32 BallSkin = SkinParts(*Ball, Ball->GetSkinRoot(), nullptr).Num();
                const FLinearColor BeforeLight = BallLight(*Ball);
                TestEqual(TEXT("One style before the swaps"), CountStyles(World), 1);
                CheckCourtLights(*this, *Game->GetStyle());

                const EPaddleVisualStyle Initial = Game->GetStyle()->GetStyle();
                TArray<EPaddleVisualStyle> Targets;
                for (int32 Slot = 0; Slot < PaddleGraphics::StyleCount; ++Slot)
                {
                    const auto Style = static_cast<EPaddleVisualStyle>(Slot);
                    if (Style != Initial) Targets.Add(Style);
                }
                Targets.Add(Initial);
                for (int32 Index = 0; Index < Targets.Num(); ++Index)
                {
                    const EPaddleVisualStyle Target = Targets[Index];
                    const FString Label = FString::Printf(TEXT("Swap %d to %s"), Index+1, PaddleStyle::GetName(Target));
                    TWeakObjectPtr<APaddleCourtStyle> Old = Game->GetStyle();
                    TestTrue(Label, Game->SetVisualStyle(Target));
                    APaddleCourtStyle* New = Game->GetStyle();
                    if (auto* Hour = Cast<APaddleBlueHour>(New))
                    {
                        const auto Original = Hour->GetDetail();
                        const double Time = Hour->Passage;
                        auto Detail = Original;
                        TestFalse(TEXT("The whale never blocks play"),Hour->Whale->IsCollisionEnabled());
                        for (int32 Level=0; Level<=2; ++Level)
                        {
                            Detail.Environment = Level;
                            Hour->Passage = 8.;
                            Hour->ApplyDetail(Detail);
                            const auto Pose = Hour->Whale->GetRelativeTransform();
                            Hour->Passage = 14.;
                            Hour->PoseWhale();
                            TestEqual(TEXT("Only low detail holds the whale still"),
                                Pose.Equals(Hour->Whale->GetRelativeTransform()), Level==0);
                            Hour->Passage = 25.;
                            Hour->PoseWhale();
                            TestEqual(TEXT("The return journey is hidden"),Hour->Whale->IsVisible(),Level==0);
                        }
                        Hour->Passage = Time;
                        Hour->ApplyDetail(Original);
                    }
                    TestTrue(Label + TEXT(" replaces the old style"),
                        New && New != Old.Get() && !Old.IsValid() && New->GetStyle() == Target);
                    TestTrue(Label + TEXT(" switches the fade"), Game->GetSightFade() == &New->GetSightFade());
                    CheckCourtLights(*this, *New);
                    Compare(Before, Snapshot(Bodies), *Label);
                    TestEqual(Label + TEXT(" has one charge per pad"), New->PadIndicators.Num(), Arena->NumBoostPads());
                    for (int32 Pad = 0; Pad < FMath::Min(New->PadIndicators.Num(), Arena->NumBoostPads()); ++Pad)
                    {
                        const auto* Charge = New->PadIndicators[Pad].Get();
                        const auto& Spot = Arena->BoostPads[Pad];
                        TestEqual(Label + TEXT(" preserves pad visibility"), Charge->IsVisible(), Spot.bAvailable);
                        TestTrue(TEXT("Pad art stays on the pickup"), FVector2D(Charge->Bounds.Origin).Equals(Spot.Position, .1));
                        TestEqual(TEXT("Only large pads have raised indicators"), Charge->Bounds.GetBox().Max.Z > 50., Spot.bLarge);
                        const double OuterRing = PaddleStadium::PadRadius(Spot.bLarge) - 20.;
                        TestTrue(Label + TEXT(" has a round charge that fits its socket"),
                            FMath::IsNearlyEqual(Charge->Bounds.BoxExtent.X, OuterRing, .1)
                            && FMath::IsNearlyEqual(Charge->Bounds.BoxExtent.Y, OuterRing, .1));
                        TestFalse(TEXT("Charges cannot collide"), Charge->IsCollisionEnabled());
                    }
                    if (Target != EPaddleVisualStyle::Classic)
                    {
                        TArray<UPrimitiveComponent*> Parts;
                        New->GetComponents(Parts);
                        CheckVisualOnly(Parts, *Label);
                        CheckVisualOnly(SkinParts(*Car, Car->GetSkinRoot(), &Car->GetWheelHubs()), TEXT("Blue skin"));
                        CheckVisualOnly(SkinParts(*Bot, Bot->GetSkinRoot(), &Bot->GetWheelHubs()), TEXT("Orange skin"));
                        CheckVisualOnly(SkinParts(*Ball, Ball->GetSkinRoot(), nullptr), TEXT("Orbit skin"));
                        TestTrue(Label + TEXT(" preserves inlays"), BallLight(*Ball).Equals(BeforeLight));
                    }
                }
                APaddleCourtStyle* Style = Game->GetStyle();
                Compare(Before, Snapshot(Bodies), TEXT("After all swaps"));
                TestTrue(TEXT("Paused swaps preserve the touch light"), BallLight(*Ball).Equals(BeforeLight));
                TestEqual(TEXT("One style after the swaps"), CountStyles(World), 1);
                TestEqual(TEXT("No component leaks in the world"), CountRegisteredComponents(World), Registered);
                TestEqual(TEXT("The car has as many components as before"), CountComponents(Car), CarComponents);
                TestEqual(TEXT("The bot has as many components as before"), CountComponents(Bot), BotComponents);
                TestEqual(TEXT("The ball has as many components as before"), CountComponents(Ball), BallComponents);
                TestEqual(TEXT("The style has as many components as before"), CountComponents(Style), StyleComponents);
                TestEqual(TEXT("The car's skin is rebuilt in full"), SkinParts(*Car, Car->GetSkinRoot(), &Car->GetWheelHubs()).Num(), CarSkin);
                TestEqual(TEXT("The ball's skin is rebuilt in full"), SkinParts(*Ball, Ball->GetSkinRoot(), nullptr).Num(), BallSkin);
                AddInfo(FString::Printf(TEXT("Swap: %d registered components, style %d, car %d (skin %d), bot %d, ball %d (skin %d), %d pads used"),
                    Registered, StyleComponents, CarComponents, CarSkin, BotComponents, BallComponents, BallSkin, PadsUsed));

                // The new style shows the paused pads as they are, and nothing it or the skins add collides.
                int32 PadMismatch = 0;
                for (int32 Index = 0; Index < Arena->NumBoostPads(); ++Index)
                {
                    PadMismatch += Style->PadIndicators[Index]->IsVisible() != Arena->IsPadAvailable(Index);
                }
                TestEqual(TEXT("The new style shows every pad's state"), PadMismatch, 0);
                TArray<UPrimitiveComponent*> StyleParts;
                Style->GetComponents(StyleParts);
                CheckVisualOnly(StyleParts, TEXT("Style parts"));
                CheckVisualOnly(SkinParts(*Car, Car->GetSkinRoot(), &Car->GetWheelHubs()), TEXT("Car skin parts"));
                CheckVisualOnly(SkinParts(*Bot, Bot->GetSkinRoot(), &Bot->GetWheelHubs()), TEXT("Bot skin parts"));
                CheckVisualOnly(SkinParts(*Ball, Ball->GetSkinRoot(), nullptr), TEXT("Ball skin parts"));

                // A style that can't load keeps the current one, untouched.
                APaddleCourtStyle::ForcedMissingAsset = FSoftObjectPath(TEXT("/Game/PaddleLeague/Styles/Missing.Missing"));
                const bool bLoaded = Game->SetVisualStyle(EPaddleVisualStyle::Classic);
                APaddleCourtStyle::ForcedMissingAsset.Reset();
                TestFalse(TEXT("A missing asset fails the swap"), bLoaded);
                TestFalse(TEXT("Unknown styles fail cleanly"), Game->SetVisualStyle(EPaddleVisualStyle::Count));
                TestTrue(TEXT("A failed swap keeps the current style"), Game->GetStyle() == Style && IsValid(Style)
                    && Game->GetSightFade() == &Style->GetSightFade());
                TestEqual(TEXT("A failed swap leaves one style"), CountStyles(World), 1);
                TestEqual(TEXT("A failed swap leaves no components behind"), CountRegisteredComponents(World), Registered);
                Compare(Before, Snapshot(Bodies), TEXT("After a failed swap"));
                TestTrue(TEXT("Still paused"), World->IsPaused());
                TapKey(*Player, EKeys::Escape);
                break;
            }
            case EStep::Resume:
                if (Age < 0.3) return false;
                TestFalse(TEXT("The duel resumes"), World->IsPaused());
                TestTrue(TEXT("The car moves on after the swaps"), Car->GetVelocity().Size() > 1.0);
                break;
            case EStep::Done:
                Game->ReturnToTraining();
                return true;
            }
            Step = static_cast<EStep>(static_cast<int32>(Step) + 1);
            Since = World->GetTimeSeconds();
            return false;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGoalShowTest, "PaddleLeague.Style.GoalShow",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGoalShowTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Game || !Game->GetStyle() || !Game->GetArena()) return false;
    const auto Original = Game->GetStyle()->GetStyle();
    const auto Detail = Game->GetStyle()->GetDetail();
    const auto Map = Game->GetArena()->GetMap();
    const int32 Goals = Game->GetGoalsScored();
    using E = EPaddleVisualStyle;
    for (int32 Index=0; Index<int32(E::Count); ++Index)
    {
        const auto Venue = E(Index);
        if (!TestTrue(TEXT("Load court"),Game->SetVisualStyle(Venue,Detail))) break;
        auto Show = Game->GetStyle()->GoalShow;
        if (!TestTrue(TEXT("Every venue has a celebration"),Show.IsValid())) break;
        TArray<UProceduralMeshComponent*> Features;
        switch (Venue)
        {
        case E::Soundcheck: Features.Add(Show->Stage.Get()); break;
        case E::BlueHour: Features.Append({Show->Fish.Get(),Show->Fins.Get()}); break;
        case E::Breakwater: Features.Append({Show->Swell.Get(),Show->Foam.Get(),Show->Spray.Get()}); break;
        case E::Kiln:
            TestEqual(TEXT("Three kiln doors"),Show->Fires.Num(),3);
            for (const auto& Fire : Show->Fires) Features.Append({Fire.Mouth.Get(),Fire.Sparks.Get()});
            break;
        case E::Totality:
            TestEqual(TEXT("Three moving dishes"),Show->Dishes.Num(),3);
            TestTrue(TEXT("Live sky"),Show->Eclipse.IsValid());
            break;
        case E::AlpineDusk:
            TestTrue(TEXT("Alpine sky"),Show->Aurora.IsValid());
            break;
        default:
            TestTrue(TEXT("Venue has moving scenery"),!Show->Scenery.IsEmpty());
            for (const auto& Pair : Show->Scenery)
            {
                auto* Mesh = Pair.Value.Get();
                if (!TestNotNull(TEXT("Scenery mesh"),Mesh)) return false;
                TestFalse(TEXT("Scenery is visual only"),Mesh->IsCollisionEnabled());
                // The brass shutters stay in the gallery between goals.
                if (Venue!=E::Glasshouse || !Mesh->IsVisible()) Features.Add(Mesh);
            }
            TestTrue(TEXT("Transient effects"),!Features.IsEmpty());
            break;
        }
        if (Features.Contains(nullptr)) { AddError(TEXT("Missing venue animation")); break; }
        for (auto* Feature : Features)
        {
            TestFalse(TEXT("No new collider"),Feature->IsCollisionEnabled());
            TestFalse(TEXT("Hidden at kickoff"),Feature->IsVisible());
        }
        // Track the actual mesh vertices as well as visibility. A component
        // can be visible even when all of its triangles are collapsed.
        const auto Pose = [&]()
        {
            TArray<FVector> Vertices;
            for (const auto& Pair : Show->Scenery)
            {
                if (!Pair.Value->IsVisible()) continue;
                if (const auto* Section = Pair.Value->GetProcMeshSection(0))
                    for (const auto& Vertex : Section->ProcVertexBuffer) Vertices.Add(Vertex.Position);
            }
            return Vertices;
        };
        const auto RestPose = Pose();
        const auto Read = [&](UMaterialInstanceDynamic* Material, FName Parameter)
        {
            FLinearColor Value = FLinearColor::Black;
            TestTrue(TEXT("Live material parameter"),Material && Material->GetVectorParameterValue(
                FHashedMaterialParameterInfo(Parameter),Value));
            return Value;
        };
        for (double End : {-1.,1.})
        for (double Direction : {-1.,1.})
        {
            const auto Goal = APaddleArena::GoalAt(Map,Direction);
            const FVector Hit(End*5240.,Goal.CenterY+Direction*160.,Goal.Base+240.);
            Show->Sample(.24,Hit);
            const auto EarlyPose = Pose();
            if (Venue==E::Kiln)
            {
                for (int32 I=0; I<Show->Fires.Num(); ++I)
                    TestEqual(TEXT("Nearest door ignites first"),Show->Fires[I].Mouth->IsVisible(),I==(End>0. ? 2 : 0));
            }
            else if (Venue==E::AlpineDusk)
                TestTrue(TEXT("Aurora follows scoring team"),Read(Show->Aurora.Get(),TEXT("Aurora")).B==End);
            else if (Venue==E::Totality)
                TestTrue(TEXT("Corona flares"),Read(Show->Eclipse.Get(),TEXT("SolarPulse")).R>.9f);
            else for (auto* Feature : Features) TestTrue(TEXT("Venue joins in"),Feature->IsVisible());
            const auto Pulse = Read(Show->Glass.Get(),TEXT("GoalWave"));
            TestTrue(TEXT("Pulse begins at the scoring end"),Pulse.R==End*APaddleArena::HalfLength && Pulse.G==Hit.Y);
            int32 Ripples = 0, Lit = 0;
            for (const auto& Net : Show->Nets)
            {
                const auto Wave = Read(Net.Material.Get(),TEXT("NetImpact"));
                if (FMath::Abs(Wave.B)<2.f) continue;
                ++Ripples;
                TestTrue(TEXT("Ripple follows the entry across the net"),
                    Wave.R==Direction*160. && Wave.G<0.f && Wave.B*End>3.f && Net.End==End && Net.Opening.CenterY==Goal.CenterY);
            }
            TestEqual(TEXT("One opening ripples"),Ripples,1);
            for (const auto& Lamp : Show->Lamps)
            {
                if (Read(Lamp.Material.Get(),TEXT("Color")).Equals(Lamp.Rest)) continue;
                ++Lit;
                TestTrue(TEXT("Light confined to the scored pocket"),Lamp.End==End && Lamp.Opening.CenterY==Goal.CenterY);
            }
            TestTrue(TEXT("Scoring lights surge"),Lit>0);
            Show->Sample(.65,Hit);
            if (!Show->Scenery.IsEmpty())
            {
                const auto PeakPose = Pose();
                TestTrue(TEXT("Scenery moves"),!PeakPose.IsEmpty() && PeakPose!=EarlyPose);
                TestEqual(TEXT("Animation preserves vertex count"),PeakPose.Num(),EarlyPose.Num());
            }
            for (auto* Feature : Features) TestTrue(TEXT("All layers active"),Feature->IsVisible());
            for (const auto& Dish : Show->Dishes)
            {
                const auto Hub = Dish.Pivot->GetRelativeLocation();
                const auto Aim = (FVector(End*APaddleArena::HalfLength,0.,0.)-Hub).GetSafeNormal2D();
                const auto Axis = Dish.Pivot->GetRelativeRotation().RotateVector(Dish.Axis);
                TestTrue(TEXT("Bowl tracks the scored end"),Axis.GetSafeNormal2D().Dot(Aim)>.99);
            }
            Show->Sample(1.6,Hit);
            TestTrue(TEXT("Scenery returns to its starting pose"),Pose()==RestPose);
            for (auto* Feature : Features) TestFalse(TEXT("Settled before kickoff"),Feature->IsVisible());
            for (const auto& Dish : Show->Dishes)
                TestTrue(TEXT("Dish returns to its mount angle"),Dish.Pivot->GetRelativeRotation().IsNearlyZero());
            if (Venue==E::AlpineDusk) TestEqual(TEXT("Aurora settles"),Read(Show->Aurora.Get(),TEXT("Aurora")).R,0.f);
            if (Venue==E::Totality) TestEqual(TEXT("Corona settles"),Read(Show->Eclipse.Get(),TEXT("SolarPulse")).R,0.f);
            TestTrue(TEXT("Glass is clear again"),Read(Show->Glass.Get(),TEXT("GoalWave")).R==0.f);
            for (const auto& Lamp : Show->Lamps)
                TestTrue(TEXT("Original lamp colour restored"),Read(Lamp.Material.Get(),TEXT("Color")).Equals(Lamp.Rest));
        }
    }
    TestTrue(TEXT("Restore venue"),Game->SetVisualStyle(Original,Detail));
    TestEqual(TEXT("Sampling never awards a goal"),Game->GetGoalsScored(),Goals);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleStyleSwitchTest, "PaddleLeague.Settings.StyleSwitch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleStyleSwitchTest::RunTest(const FString& Parameters)
{
    using FPlayer = APaddlePlayerController;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<FPlayer>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Player || !Game || !Game->GetStyle() || !Player->GetPawn()) return false;
    const auto Original = Player->Preferences;
    const auto OriginalStyle = Player->GetActiveVisualStyle();
    const auto Slot = Player->BindingsSlot;
    const int32 Row = Player->SelectedRow, Section = Player->MenuSection;
    Player->BindingsSlot = TEXT("PaddleStyleSwitch-") + FGuid::NewGuid().ToString();
    if (Game->IsDuel()) Game->ReturnToTraining();
    Game->StartDuel();
    TapKey(*Player, EKeys::Escape);
    Player->SelectMenuSection(APaddlePlayerController::VideoTab);
    const auto Clock = Game->GetClock();
    const auto Bot = Game->GetBot();
    const auto Pose = Player->GetPawn()->GetActorTransform();
    for (int32 I = 0; I < PaddleGraphics::StyleCount; ++I)
    {
        Player->SelectStyle(EPaddleVisualStyle((int32(Player->GetActiveVisualStyle()) + 1) % PaddleGraphics::StyleCount));
        const auto Active = Player->GetActiveVisualStyle();
        TestTrue(TEXT("Cycles to the next court"), int32(Active) == (int32(OriginalStyle) + I + 1) % PaddleGraphics::StyleCount);
        // Verify the live panels, not just the setting. During a paused swap a
        // material shared by the old court must not leak its finish into the new one.
        TArray<UProceduralMeshComponent*> Pieces;
        Game->GetStyle()->GetComponents(Pieces);
        const auto Finish = PaddleClub::Finish(Active);
        int32 Panels = 0, Backings = 0;
        bool bFinishMatches = true;
        for (auto* Piece : Pieces)
        {
            auto* Material = Piece->GetMaterial(0);
            if (!Material) continue;
            FLinearColor Profile;
            if (Piece->ComponentHasTag(TEXT("ClubPanel")))
            {
                ++Panels;
                bFinishMatches &= Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Fittings")),Profile)
                    && Profile.R == float(Finish.Joint) && Profile.G == Finish.ThreadWidth;
            }
            else if (Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("CordProfile")),Profile))
            {
                ++Backings;
                bFinishMatches &= Profile.R == Finish.ThreadWidth;
            }
        }
        TestTrue(FString::Printf(TEXT("%s has matching glass and goal threads"),PaddleStyle::GetName(Active)),
            Panels > 200 && Backings == (Game->GetArena()->GetMap()==EPaddleMap::SplitGoals ? 4 : 2) && bFinishMatches);
        if (auto* Outdoor = Cast<APaddleOutdoorSample>(Game->GetStyle()))
        {
            if (Outdoor->IsScenic())
            {
                TestTrue(TEXT("Scenic court loaded its panorama and has no stadium flags"),
                    Outdoor->CoastMap != nullptr && !Outdoor->Flags && Outdoor->FlagPoles.IsEmpty());
            }
            else
            {
                TestEqual(TEXT("Four flags or windsocks"), Outdoor->FlagPoles.Num(), 4);
                Outdoor->UpdateFlags(0.);
                auto* Red = Outdoor->Flags->GetProcMeshSection(0);
                auto* White = Outdoor->Flags->GetProcMeshSection(1);
                if (Red && White && !Red->ProcVertexBuffer.IsEmpty() && !White->ProcVertexBuffer.IsEmpty())
                {
                    const FVector Hoist = Red->ProcVertexBuffer[0].Position;
                    const FVector Cross = White->ProcVertexBuffer[0].Position;
                    Outdoor->UpdateFlags(.4);
                    TestTrue(TEXT("Cloth stays attached to the mast"), Red->ProcVertexBuffer[0].Position.Equals(Hoist));
                    TestTrue(TEXT("The white panel moves with the fabric"), !White->ProcVertexBuffer[0].Position.Equals(Cross));
                    if (Active == EPaddleVisualStyle::Breakwater && Outdoor->FlagPoles.Num() == 4)
                    {
                        for (const auto* Stripe : {Red, White})
                        {
                            const auto& Vertices = Stripe->ProcVertexBuffer;
                            const int32 Count = Vertices.Num()/4;
                            bool SameWind = Count*4 == Vertices.Num();
                            for (int32 Mast=1; Mast<4 && SameWind; ++Mast)
                            {
                                const FVector Offset = Outdoor->FlagPoles[Mast] - Outdoor->FlagPoles[0];
                                for (int32 V=0; V<Count && SameWind; ++V)
                                    SameWind = Vertices[Mast*Count+V].Position.Equals(Vertices[V].Position+Offset,.01);
                            }
                            TestTrue(TEXT("All four windsocks have matching stripes and direction"), SameWind);
                        }
                    }
                }
                else AddError(TEXT("Missing flag fabric or cross"));
            }
            if (Outdoor->Grass)
            {
                const auto* Driver = Player->GetPawn<APaddleCar>();
                FLinearColor Tread;
                TestTrue(TEXT("Grass contact follows the displayed wheel centres"),
                    Outdoor->Grass->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Bank")), Tread)
                    && FMath::IsNearlyEqual(double(Tread.G), -Driver->ShownAxleX(-1.), .001)
                    && FMath::IsNearlyEqual(double(Tread.B), Driver->ShownTrackHalf(), .001));
                const FTransform Flat(FVector(0,0,APaddleCar::RideHeight));
                const FVector Skid(1250,900,0);
                Outdoor->SprayGrass(Flat, Skid, 0., .05, 0);
                Outdoor->SprayGrass(Flat, FVector(1500,0,0), 1., .05, 0);
                Outdoor->SprayGrass(FTransform(FVector(0,0,500)), Skid, 1., .05, 0);
                TestTrue(TEXT("No spray in the air or without a sideways slide"), Outdoor->FlyingGrass.IsEmpty());
                Outdoor->SprayGrass(Flat, Skid, 1., .05, 0);
                Outdoor->SprayGrass(Flat, -Skid, 1., .05, 1);
                Outdoor->UpdateClippings(.01);
                TestTrue(TEXT("Both drivers throw clippings"), Outdoor->FlyingGrass.Num() == 6 && Outdoor->Clippings->IsVisible());
                for (const auto& Piece : Outdoor->FlyingGrass)
                    TestTrue(TEXT("Clippings originate at the rear tyres"),
                        FMath::IsNearlyEqual(Piece.Start.X, Driver->ShownAxleX(-1.), .001)
                        && FMath::IsNearlyEqual(FMath::Abs(Piece.Start.Y), Driver->ShownTrackHalf(), .001));
                Outdoor->UpdateClippings(.5);
                TestTrue(TEXT("Clippings expire"), Outdoor->FlyingGrass.IsEmpty() && !Outdoor->Clippings->IsVisible());
            }
        }
        Player->SelectMenuRow(FPlayer::QualityRow);
        const auto Base = Player->Preferences.GetGraphics(Active).Preset;
        for (int32 Step = 1; Step <= 3; ++Step)
        {
            TapKey(*Player, EKeys::Gamepad_DPad_Right);
            const auto Preset = EPaddleGraphicsPreset((Base + Step) % 3);
            TestTrue(TEXT("Preset applied to the active court"),
                Player->Preferences.GetGraphics(Active).GetPreset() == Preset
                && Game->GetStyle()->GetDetail() == PaddleGraphics::GetPresetDetail(Preset));
            if (auto* Outdoor = Cast<APaddleOutdoorSample>(Game->GetStyle()))
            {
                const auto Detail = Outdoor->GetDetail();
                FLinearColor Drift, Lamps;
                TestTrue(TEXT("Cloud speed follows environment detail"),
                    Outdoor->SkyInstance->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Drift")), Drift)
                    && Drift.R == Detail.Environment * .00048f);
                if (Active == EPaddleVisualStyle::Breakwater || Outdoor->IsScenic())
                {
                    TestTrue(TEXT("Venue has spectators and no stadium lamps"), !Outdoor->Crowd.IsEmpty()
                        && !Outdoor->LampHaze && Outdoor->Lamps.IsEmpty());
                    for (const auto& Group : Outdoor->Crowd)
                        TestEqual(TEXT("Venue crowd respects detail"), Group->IsVisible(), Detail.Environment > 0);
                }
                else
                {
                    TestEqual(TEXT("Low detail hides lamp haze"), Outdoor->LampHaze->IsVisible(), Detail.Environment > 0);
                    TestFalse(TEXT("Lamp haze has no collision"), Outdoor->LampHaze->IsCollisionEnabled());
                    Outdoor->RevealLamps(0.f);
                    TestTrue(TEXT("Unlit lamps have no haze"),
                        Outdoor->HazeMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Lamps")), Lamps)
                        && Lamps.R == 0.f);
                    Outdoor->RevealLamps(1.f);
                    TestTrue(TEXT("Haze follows lamp reveal and environment detail"),
                        Outdoor->HazeMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Lamps")), Lamps)
                        && Lamps.R == 1.f && Lamps.G == Detail.Environment * .085f);
                }
                Outdoor->UpdateBirds(10.);
                const bool ShowBirds = !Outdoor->IsIndoor() && Active != EPaddleVisualStyle::Totality && Detail.Environment == 2;
                TestEqual(TEXT("Flocks appear on High outdoors except during the eclipse"), Outdoor->Birds->IsVisible(), ShowBirds);
                TestFalse(TEXT("Birds have no collision"), Outdoor->Birds->IsCollisionEnabled());
                TestEqual(TEXT("Lit floors shade both bands and any blades"),
                    Outdoor->TurfMaterials.Num(), Active == EPaddleVisualStyle::AlpineDusk ? 0 : (Outdoor->Grass ? 3 : 2));
                for (UMaterialInstanceDynamic* Material : Outdoor->TurfMaterials)
                {
                    FLinearColor Footprint;
                    TestTrue(TEXT("Contact shading uses chassis dimensions"),
                        Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Footprint")), Footprint)
                        && FMath::IsNearlyEqual(double(Footprint.R), APaddleCar::HalfLength, .001)
                        && FMath::IsNearlyEqual(double(Footprint.G), APaddleCar::HalfWidth, .001));
                    const auto CheckContact = [&](FName Name, const AActor* Actor, double Height)
                    {
                        FLinearColor Position;
                        const FVector Expected = Actor->GetActorLocation() - FVector(0,0,Height);
                        TestTrue(TEXT("Paused contacts follow both cars and ball at every grass level"),
                            Material->GetVectorParameterValue(FHashedMaterialParameterInfo(Name), Position)
                            && FVector(Position.R,Position.G,Position.B).Equals(Expected,.01));
                    };
                    CheckContact(TEXT("Blue"), Player->GetPawn(), APaddleCar::RideHeight);
                    CheckContact(TEXT("Orange"), Bot, APaddleCar::RideHeight);
                    CheckContact(TEXT("Orbit"), Game->GetBall(), APaddleBall::Radius);
                }
                if (ShowBirds)
                {
                    TestTrue(TEXT("Flock clears the court"), Outdoor->Birds->Bounds.GetBox().Min.Y > APaddleArena::HalfWidth);
                    Outdoor->UpdateBirds(70.);
                    TestTrue(TEXT("Next crossing follows the other stand"), Outdoor->Birds->Bounds.GetBox().Max.Y < -APaddleArena::HalfWidth);
                }
                Outdoor->UpdateBirds(35.);
                TestFalse(TEXT("Birds leave between crossings"), Outdoor->Birds->IsVisible());
                Outdoor->UpdateBirds(World->GetTimeSeconds());
                if (!Outdoor->Grass) continue;
                TestEqual(TEXT("Flat turf hides blades"), Outdoor->TurfPatch->IsVisible(), Detail.Grass != 0);
                FLinearColor Density;
                TestTrue(TEXT("Grass density and breeze follow the preset"),
                    Outdoor->Grass->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Density")), Density)
                    && Density.R == (Detail.Grass == 2 ? 1.f : .4f) && Density.G == Detail.Environment * .5f);
            }
        }
        TapKey(*Player, EKeys::Down);
        TapKey(*Player, EKeys::Right);
        TapKey(*Player, EKeys::Down);
        const bool bGrass = PaddleGraphics::HasGrass(Active);
        TestEqual(TEXT("Grass controls follow the venue"), Player->SelectedRow, int32(bGrass ? FPlayer::GrassRow : FPlayer::ControlCount));
        if (bGrass) TapKey(*Player, EKeys::Right);
        TestTrue(TEXT("Custom detail"), Player->Preferences.GetGraphics(Active).IsCustom());
    }
    TestTrue(TEXT("Style and detail preserve the paused match"), World->IsPaused() && Game->GetClock() == Clock
        && Bot == Game->GetBot() && Pose.Equals(Player->GetPawn()->GetActorTransform()));
    const auto Saved = Player->Preferences;
    Player->Preferences = {};
    Player->LoadSettings();
    TestTrue(TEXT("All graphics choices and the active court survive a save and reload"),
        Player->Preferences.Graphics == Saved.Graphics && Player->Preferences.VisualStyle == int32(OriginalStyle));
    Player->SelectMenuRow(FPlayer::QualityRow);
    TapKey(*Player, EKeys::Enter);
    TestTrue(TEXT("Reselecting a custom base clears only its overrides"),
        !Player->Preferences.GetGraphics(OriginalStyle).IsCustom()
        && Player->Preferences.GetGraphics(OriginalStyle).Preset == Saved.GetGraphics(OriginalStyle).Preset);
    AddExpectedMessage(TEXT("Couldn't load"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
    APaddleCourtStyle::ForcedMissingAsset = FSoftObjectPath(TEXT("/Game/PaddleLeague/Styles/Missing.Missing"));
    Player->SelectStyle(EPaddleVisualStyle((int32(Player->GetActiveVisualStyle()) + 1) % PaddleGraphics::StyleCount));
    APaddleCourtStyle::ForcedMissingAsset.Reset();
    Player->LoadSettings();
    TestTrue(TEXT("Missing assets keep the selected and saved court"), Player->GetActiveVisualStyle() == OriginalStyle
        && Player->Preferences.VisualStyle == int32(OriginalStyle) && !Player->MenuFeedback.IsEmpty());
    UGameplayStatics::DeleteGameInSlot(Player->BindingsSlot, 0);
    Player->BindingsSlot = Slot;
    Player->Preferences = Original;
    Player->MenuSection = Section;
    Player->SelectedRow = Row;
    Player->ApplyGraphics();
    Game->ReturnToTraining();
    TapKey(*Player, EKeys::Escape);
    TapKey(*Player, EKeys::Escape);
    return true;
}

// Opt in to rendered checks. Never persist the sample camera or remap a real binding.
// Use the last rendered geometry so the same pointer paths run at every viewport scale.
static SWidget* FindMenuWidget(SWidget& Widget, FName Tag)
{
    if (Widget.GetTag() == Tag) return &Widget;
    if (auto* Children = Widget.GetChildren())
        for (int32 I=0; I<Children->Num(); ++I)
            if (auto* Found = FindMenuWidget(Children->GetChildAt(I).Get(),Tag)) return Found;
    return nullptr;
}

static bool ClickMenuWidget(const TSharedPtr<SWidget>& Menu, FName Tag, float Fraction = .5f)
{
    if (!Menu) return false;
    auto* Target = FindMenuWidget(*Menu,Tag);
    auto& Slate = FSlateApplication::Get();
    const auto Window = Slate.FindWidgetWindow(Menu.ToSharedRef());
    if (!Target || !Window) return false;
    const auto& G = Target->GetCachedGeometry();
    const auto Size = G.GetLocalSize();
    const FVector2D Point = G.LocalToAbsolute(FVector2D(1 + Fraction*(Size.X-2),Size.Y*.5));
    const auto Path = Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()});
    if (!Path.ContainsWidget(Target)) return false;
    const TSet<FKey> Held = {EKeys::LeftMouseButton};
    const TSet<FKey> Released;
    Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,Point,Point-FVector2D(1.,0.),Released,EKeys::Invalid,0,{}),false);
    Slate.RoutePointerDownEvent(Path,FPointerEvent(0,Point,Point,Held,EKeys::LeftMouseButton,0,{}));
    Slate.RoutePointerUpEvent(Path,FPointerEvent(0,Point,Point,Released,EKeys::LeftMouseButton,0,{}));
    Slate.RoutePointerMoveEvent(FWidgetPath(),FPointerEvent(0,Point-FVector2D(1.,0.),Point,Released,EKeys::Invalid,0,{}),false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSoundSettingsTest, "PaddleLeague.Settings.VibrationAndMusic",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSoundSettingsTest::RunTest(const FString& Parameters)
{
    using FPlayer = APaddlePlayerController;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<FPlayer>(World->GetFirstPlayerController()) : nullptr;
    auto* Rumble = World ? World->GetSubsystem<UPaddleRumble>() : nullptr;
    if (!P || !Rumble || P->IsHome() || P->IsControlsMenuOpen()) return false;
    const FString OriginalSlot = P->BindingsSlot;
    const FPaddlePreferences Original = P->Preferences;
    P->BindingsSlot = TEXT("PaddleSoundTest-") + FGuid::NewGuid().ToString();
    P->Preferences.Vibration = 60;
    P->Preferences.Volume = FPaddlePreferences{}.Volume;
    P->ShowHome();
    P->HighlightHome(FPlayer::SettingsRow);
    P->ChooseHome(FPlayer::SettingsRow);
    const auto Strength = [] { return UPaddleRumble::Master(); };
    const auto Sampled = [Rumble]
    {
        // Focus is off in automation, so read the queue before the next tick clears it.
        struct FQuiet final : IPaddleRumbleDevice { void Send(EPaddlePad, float, float) override {} } Quiet;
        const bool bAny = !Rumble->Engine.IsIdle() && Rumble->IsSampling(true) && !Rumble->IsSampling(false);
        // All presses of this test share one frame. Let the shortest gap between two samples pass.
        Rumble->Engine.Update(.2, EPaddlePad::None, true, 1., Quiet);
        return bAny;
    };

    // Keyboard: Vibration is the last row of the Controller tab, Music the last of the Audio tab.
    P->SelectMenuSection(FPlayer::ControllerTab);
    TapKey(*P, EKeys::Up);
    TapKey(*P, EKeys::Up);
    TapKey(*P, EKeys::Up);
    TestEqual(TEXT("Vibration ends the Controller tab"), P->GetSelectedRow(), int32(FPlayer::VibrationRow));
    TestFalse(TEXT("Vibration is no stick setting"), P->IsStickRow());
    TestFalse(TEXT("The row explains itself"), P->GetRowDescription(FPlayer::VibrationRow).IsEmpty() || P->GetRowDescription(FPlayer::MusicRow).IsEmpty());
    Sampled();
    TapKey(*P, EKeys::Right);
    TestTrue(TEXT("Right adds five and applies at once"), P->Preferences.Vibration == 65 && FMath::IsNearlyEqual(Strength(), .65f));
    TestTrue(TEXT("A change plays a sample, in focus only"), Sampled());
    TestTrue(TEXT("The keyboard is no pad to vibrate"), UPaddleRumble::PadOf(*P) == EPaddlePad::None);
    for (int32 I = 0; I < 9; ++I) TapKey(*P, EKeys::Right);
    TestTrue(TEXT("Stops at 100%"), P->Preferences.Vibration == 100 && Strength() == 1.f);
    Sampled();
    TapKey(*P, EKeys::Right);
    TestFalse(TEXT("No sample without a change"), Sampled());

    // Controller: D-pad and stick.
    TapKey(*P, EKeys::Gamepad_DPad_Left);
    TestTrue(TEXT("The D-pad lowers it"), P->Preferences.Vibration == 95 && UPaddleRumble::PadOf(*P) != EPaddlePad::None && Sampled());
    SendAxis(*P, EKeys::Gamepad_LeftX, -1.f);
    P->ProcessMenuStick();
    SendAxis(*P, EKeys::Gamepad_LeftX, 0.f);
    P->ProcessMenuStick();
    TestTrue(TEXT("So does the stick"), P->Preferences.Vibration == 90 && Sampled());
    TapKey(*P, EKeys::Gamepad_RightShoulder);
    P->SelectMenuSection(FPlayer::AudioTab);
    for (int32 I = 0; I < 5; ++I) TapKey(*P, EKeys::Gamepad_DPad_Down);
    TestEqual(TEXT("Music follows Crowd"), P->GetSelectedRow(), int32(FPlayer::MusicRow));
    TapKey(*P, EKeys::Gamepad_DPad_Right);
    TestEqual(TEXT("The controller raises Music"), P->Preferences.Volume[FPaddlePreferences::MusicVolume], FPaddlePreferences::DefaultMusic + 5);
    TapKey(*P, EKeys::Left);
    TapKey(*P, EKeys::Left);
    TestEqual(TEXT("The keyboard lowers it"), P->Preferences.Volume[FPaddlePreferences::MusicVolume], FPaddlePreferences::DefaultMusic - 5);
    TestFalse(TEXT("Volume rows don't vibrate"), Sampled());

    // Saved with the profile, together with everything else.
    P->Preferences = {};
    UPaddleRumble::SetMaster(10, true);
    P->LoadSettings();
    TestTrue(TEXT("Both persist"), P->Preferences.Vibration == 90 && P->Preferences.Volume[FPaddlePreferences::MusicVolume] == FPaddlePreferences::DefaultMusic - 5);

    // Each tab restores only its own rows.
    P->SelectMenuSection(FPlayer::AudioTab);
    P->ActivateMenuRow(FPlayer::ControlCount);
    TestTrue(TEXT("Audio defaults restore Music and leave Vibration"), P->Preferences.Volume == FPaddlePreferences{}.Volume && P->Preferences.Vibration == 90);
    P->SetVolume(FPlayer::MusicRow, 15);
    P->SelectMenuSection(FPlayer::ControllerTab);
    P->ActivateMenuRow(FPlayer::ControlCount);
    TestTrue(TEXT("Controller defaults restore Vibration and leave Music"), P->Preferences.Vibration == 60
        && FMath::IsNearlyEqual(Strength(), .6f) && P->Preferences.Volume[FPaddlePreferences::MusicVolume] == 15);

    // A profile written before both settings existed: five volumes and no vibration.
    auto* Old = Cast<UPaddleControllerSave>(UGameplayStatics::CreateSaveGameObject(UPaddleControllerSave::StaticClass()));
    Old->Bindings = P->Bindings;
    Old->KeyboardBindings = P->KeyboardBindings;
    Old->Preferences.Volume = {80, 70, 60, 50, 0};
    Old->Preferences.SteeringSensitivity = 135;
    TestTrue(TEXT("Old profile written"), UGameplayStatics::SaveGameToSlot(Old, P->BindingsSlot, 0));
    P->LoadSettings();
    TestTrue(TEXT("Five volumes stay as they were and Music starts at its default"),
        P->Preferences.Volume == TArray<int32>({80, 70, 60, 50, 0, FPaddlePreferences::DefaultMusic}));
    TestTrue(TEXT("The rest of the old profile is kept"), P->Preferences.SteeringSensitivity == 135 && P->Preferences.Vibration == 60);

    // Mouse, on the drawn sliders. Only a rendered menu has a layout to point at.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frame = 0]() mutable
    {
        const bool bScreens = FParse::Param(FCommandLine::Get(), TEXT("MenuScreens"));
        const int32 Hold = bScreens ? 45 : 6;
        const auto Shot = [&](const TCHAR* Name) { if (bScreens) FScreenshotRequest::RequestScreenshot(Name, true, false); };
        ++Frame;
        if (Frame == 1) P->SelectMenuRow(FPlayer::VibrationRow);
        if (Frame == Hold)
        {
            Shot(TEXT("VibrationSetting.png"));
            if (bScreens) for (const int32 Percent : {0, 50, 100})
            {
                Sampled();
                TestTrue(TEXT("Hit the vibration slider"), ClickMenuWidget(P->ControlsMenu, TEXT("VibrationTrack"), Percent * .01f));
                TestTrue(TEXT("Vibration follows the pointer"), P->Preferences.Vibration == Percent && FMath::IsNearlyEqual(Strength(), .01f * Percent));
                TestEqual(TEXT("The pointer selects the row"), P->GetSelectedRow(), int32(FPlayer::VibrationRow));
            }
        }
        if (Frame == Hold + 4) P->SelectMenuRow(FPlayer::MusicRow);
        if (Frame == 2 * Hold + 4)
        {
            Shot(TEXT("MusicSetting.png"));
            if (!bScreens) P->SetVolume(FPlayer::MusicRow, 40);
            else for (const int32 Percent : {0, 100, 40})
            {
                TestTrue(TEXT("Hit the music slider"), ClickMenuWidget(P->ControlsMenu, FName(TEXT("Volume"), FPlayer::MusicRow + 1), Percent * .01f));
                TestEqual(TEXT("Music follows the pointer"), P->Preferences.Volume[FPaddlePreferences::MusicVolume], Percent);
            }
        }
        if (Frame < 2 * Hold + 10) return false;
        // The player hears the change right away.
        const auto* Music = World->GetGameInstance()->GetSubsystem<UPaddleMusic>();
        TestTrue(TEXT("The slider reaches the music"), Music->Playing() == EPaddleMusic::Menu && FMath::IsNearlyEqual(
            Music->Volume(EPaddleMusic::Menu), .4f * .8f * Music->GetFade().Gain(EPaddleMusic::Menu), .001f));
        UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
        P->BindingsSlot = OriginalSlot;
        P->Preferences = Original;
        UPaddleRumble::SetMaster(Original.Vibration, true);
        P->ApplyAudio();
        TapKey(*P, EKeys::Escape);
        P->HighlightHome(FPlayer::FreePlayRow);
        P->ChooseHome(FPlayer::FreePlayRow);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .3));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleMenuViewsTest, "PaddleLeague.Menu.Views",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleMenuViewsTest::RunTest(const FString& Parameters)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("MenuScreens"))) return true;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || !P->GetPawn()) return false;
    const FPaddlePreferences Original = P->Preferences;
    P->ShowHome();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([this, P, Frame=0, Venue=P->GetActiveVisualStyle()]() mutable
    {
        const auto Click = [P](double X, double Y)
        {
            auto& Slate = FSlateApplication::Get();
            const auto Window = Slate.FindWidgetWindow(P->ControlsMenu.ToSharedRef());
            if (!Window.IsValid()) return;
            const auto& G = P->ControlsMenu->GetCachedGeometry();
            const FVector2D Size(G.GetLocalSize());
            const double Scale = FMath::Min(Size.X/1280.,Size.Y/720.);
            const auto Point = G.LocalToAbsolute(Size*.5 + FVector2D(X-640,Y-360)*Scale);
            const auto Path = Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()});
            const TSet<FKey> Held = {EKeys::LeftMouseButton};
            Slate.RoutePointerDownEvent(Path,FPointerEvent(0,Point,Point,Held,EKeys::LeftMouseButton,0,{}));
            Slate.RoutePointerUpEvent(Path,FPointerEvent(0,Point,Point,TSet<FKey>{},EKeys::LeftMouseButton,0,{}));
        };
        if (++Frame == 8)
        {
            Click(220,660);
            if (!TestTrue(TEXT("Court card opens the picker"), P->IsPickingCourt())) return true;
            for (int32 I=0; I<PaddleGraphics::StyleCount; ++I)
                TestNotNull(PaddleStyle::GetName(EPaddleVisualStyle(I)), P->CourtThumbnail(EPaddleVisualStyle(I)));
        }
        if (Frame == 14)
        {
            Click(960,250);
            TestTrue(TEXT("Thumbnail selects Cove"), P->GetActiveVisualStyle() == EPaddleVisualStyle::Cove);
        }
        if (Frame == 28)
        {
            TestNotNull(TEXT("Live court preview"), P->MenuCapture.Get());
            FScreenshotRequest::RequestScreenshot(TEXT("CourtPicker.png"),true,false);
        }
        if (Frame < 32) return false;
        Click(110,670);
        TestTrue(TEXT("Back discards the preview"), !P->IsPickingCourt() && P->GetActiveVisualStyle() == Venue);
        P->HighlightHome(APaddlePlayerController::PlayRow);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Game, P, Original, Stage = 0, Frame = 0, Start = 0., Captures = 0, Wait = 0]() mutable
        {
            using Player = APaddlePlayerController;
            const TCHAR* Names[] = {TEXT("Home"), TEXT("Controls"), TEXT("Binding"), TEXT("Camera"),
                TEXT("View110"), TEXT("View90"), TEXT("Stick"), TEXT("Court"), TEXT("Audio"), TEXT("Keyboard"), TEXT("Pause"), TEXT("Confirm")};
            if (P->IsHome() && Stage == 10)
            {
                if (++Wait < 360) return false;
                AddError(TEXT("Timed out entering duel from Settings"));
                return true;
            }
            if (Frame == 0)
            {
                switch (Stage)
                {
                case 1:
                    TapKey(*P, EKeys::Gamepad_FaceButton_Bottom);
                    P->SelectMenuSection(0);
                    break;
                case 2: TapKey(*P, EKeys::Gamepad_FaceButton_Bottom); break;
                case 3:
                {
                    if (P->IsCapturingBinding()) TapKey(*P, EKeys::Escape);
                    TestTrue(TEXT("Hit rendered tab"),ClickMenuWidget(P->ControlsMenu,FName(TEXT("SettingsTab"),2)));
                    TestEqual(TEXT("Pointer selects Camera"),P->GetMenuSection(),int32(Player::CameraTab));
                    break;
                }
                case 4:
                    static_cast<FPaddleCameraSettings&>(P->Preferences) = FPaddleCameraSettings{};
                    Captures = P->PreviewCaptures;
                    TapKey(*P, EKeys::Gamepad_RightShoulder);
                    TestTrue(TEXT("Controller prompts on shoulder input"), P->UsesMenuGamepad());
                    // Camera has no preview of its own. Video shows the chase view with the camera settings.
                    P->SelectMenuRow(Player::DisplayModeRow);
                    break;
                case 5: P->Preferences.CycleCameraPreset(1); break;
                case 6:
                    P->Preferences.StickShape = EPaddleStickShape::Square;
                    P->Preferences.SteeringSensitivity = 125;
                    P->Preferences.AerialSensitivity = 145;
                    P->ActivateMenuRow(Player::DeadZoneRow);
                    SendAxis(*P,EKeys::Gamepad_LeftX,.58f);
                    SendAxis(*P,EKeys::Gamepad_LeftY,.52f);
                    break;
                case 7:
                    SendAxis(*P,EKeys::Gamepad_LeftX,0.f);
                    SendAxis(*P,EKeys::Gamepad_LeftY,0.f);
                    P->SelectMenuRow(Player::QualityRow);
                    break;
                case 8:
                    P->Preferences.Volume = {100,65,85,40,0,55};
                    P->SelectMenuRow(Player::EffectsRow);
                    break;
                case 9:
                {
                    TGuardValue<FString> Slot(P->BindingsSlot,TEXT("TouringTest-") + FGuid::NewGuid().ToString());
                    const FName Track(TEXT("Volume"),Player::EngineRow+1);
                    for (int32 Percent : {0,50,100})
                    {
                        TestTrue(TEXT("Hit rendered slider"),ClickMenuWidget(P->ControlsMenu,Track,Percent*.01f));
                        TestEqual(TEXT("Volume follows pointer"),P->Preferences.Volume[1],Percent);
                        TestEqual(TEXT("Pointer selects the adjusted channel"),P->GetSelectedRow(),int32(Player::EngineRow));
                    }
                    UGameplayStatics::DeleteGameInSlot(P->BindingsSlot,0);
                    P->Preferences.Volume = Original.Volume;
                    P->ApplyAudio();
                    P->SelectDevice(Player::EDevice::Keyboard);
                    P->SelectMenuSection(0);
                    break;
                }
                case 10:
                    TapKey(*P, EKeys::Escape);
                    static_cast<FPaddleCameraSettings&>(P->Preferences) = FPaddleCameraSettings{};
                    P->SelectMenuRow(Player::DisplayModeRow);
                    break;
                case 11: TapKey(*P, EKeys::M); break;
                }
            }
            const bool bMeasure = Stage == 0 || Stage == 4;
            const int32 Count = bMeasure ? 100 : 36;
            if (Stage == 0 && Frame == Count+3)
            {
                for (int32 I = 0; I < 4; ++I) TapKey(*P, EKeys::Gamepad_DPad_Down);
                TestEqual(TEXT("Settings is the fifth row"), P->GetHomeChoice(), Player::SettingsRow);
            }
            if (Stage == 0 && Frame == Count+6)
                FScreenshotRequest::RequestScreenshot(TEXT("HomeSettings.png"), true, false);
            if (++Frame == 40) Start = FPlatformTime::Seconds();
            if (Frame == Count)
            {
                if (bMeasure)
                    UE_LOG(LogTemp, Display, TEXT("Menu sample %s: %.2f ms/frame, %.1f MiB process working set"),
                        Names[Stage], (FPlatformTime::Seconds()-Start)*1000./60., FPlatformMemory::GetStats().UsedPhysical / 1048576.);
                FScreenshotRequest::RequestScreenshot(FString(Names[Stage])+TEXT(".png"), true, false);
            }
            if (Stage == 2 && P->GetBinding(EPaddleControl::Powerslide) == EKeys::Gamepad_LeftShoulder
                && P->GetBinding(EPaddleControl::Accelerate) != EKeys::Gamepad_LeftShoulder)
            {
                if (Frame == Count+2) TapKey(*P, EKeys::Gamepad_LeftShoulder);
                if (Frame == Count+6) FScreenshotRequest::RequestScreenshot(TEXT("BindingConflict.png"), true, false);
                if (Frame == Count+9)
                {
                    TestTrue(TEXT("Hit rendered Cancel"), ClickMenuWidget(P->ControlsMenu,
                        FName(TEXT("BindingChoice"),int32(Player::EBindingChoice::Cancel)+1)));
                    TestFalse(TEXT("Cancel exits capture"), P->IsCapturingBinding());
                }
            }
            if (Frame < Count + (Stage == 0 || Stage == 2 ? 10 : 3)) return false;
            if (Stage == 6)
                TestTrue(TEXT("Stick preview keeps the sample across frames"), P->IsTestingStick()
                    && P->GetMenuStick().Equals({.58,.52},.001) && P->GetSelectedRow() == Player::DeadZoneRow);
            if (Stage == 10)
            {
                // Change only the in-memory pose, after the screenshot. The last
                // input wins even when several properties change in the same frame.
                const int32 Step = Frame - Count - 3;
                if (Step == 0)
                {
                    Captures = P->PreviewCaptures;
                    Start = FPlatformTime::Seconds();
                }
                if (Step < 40)
                {
                    P->Preferences.Distance = 200 + (Step%10)*10;
                    P->Preferences.CameraHeight = 80 + (Step%5)*10;
                    P->Preferences.CameraAngle = -1 - Step%8;
                    return false;
                }
                UE_LOG(LogTemp, Display, TEXT("Menu sample rapid adjustment: %.2f ms/frame"),
                    (FPlatformTime::Seconds()-Start)*1000./40.);
                TestEqual(TEXT("One preview update per adjustment"),P->PreviewCaptures-Captures,40);
                TestTrue(TEXT("Final chase pose displayed"), P->MenuCapture &&
                    P->MenuCapture->GetComponentLocation().Equals(APaddleGameMode::CarStart.GetLocation()+FVector(-290,0,120),.01)
                    && FMath::IsNearlyEqual(P->MenuCapture->GetComponentRotation().Pitch,-8.,.01));
                P->Preferences = Original;
            }
            TestTrue(TEXT("Menus keep play paused"), World->IsPaused());
            if (Stage >= 4 && Stage <= 7)
            {
                TestEqual(TEXT("One capture per lens change, none for idle and scrolling"),
                    P->PreviewCaptures - Captures, Stage == 4 ? 1 : 2);
                if (TestNotNull(TEXT("Preview while parked"), P->MenuCapture.Get()))
                {
                    TestEqual(TEXT("Horizontal field of view"), P->MenuCapture->FOVAngle, Stage == 4 ? 110.f : 90.f);
                    TestTrue(TEXT("Capture stays independent of parked and gameplay cars"),
                        P->MenuCapture->HiddenActors.Contains(P->ParkedCar) && P->MenuCapture->HiddenActors.Contains(P->GetPawn()));
                }
            }
            if (Stage == 10)
            {
                TestTrue(TEXT("Preview in paused duel"), Game->IsDuel() && P->MenuCapture &&
                    P->MenuCapture->HiddenActors.Contains(Game->GetBot()));
            }
            if (Stage == 11) TestNull(TEXT("Release preview before confirmation"), P->MenuCapture.Get());
            if (Stage == 9)
            {
                P->Preferences = Original;
                TapKey(*P, EKeys::Escape);
                TestEqual(TEXT("Back to Settings"), P->GetHomeChoice(), 2);
                TestNull(TEXT("Release preview before play"), P->MenuCapture.Get());
                P->ChooseHome(1);
            }
            if (Stage == 11)
            {
                TestTrue(TEXT("Confirm and stay"), P->IsConfirmingLeave() && P->GetHomeChoice() == 0);
                TapKey(*P, EKeys::Escape);
                P->SelectMenuSection(0);
                P->ToggleControlsMenu();
                Game->ReturnToTraining();
                return true;
            }
            ++Stage;
            Frame = 0;
            return false;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleShiftTest, "PaddleLeague.Practice.Shift01",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleShiftTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = P ? P->GetPawn<APaddleCar>() : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Car || !Game || Game->IsLan()) return false;
    const bool Shots = FParse::Param(FCommandLine::Get(), TEXT("ShiftScreens"));
    if (FParse::Param(FCommandLine::Get(), TEXT("TransformCar")) && FParse::Param(FCommandLine::Get(), TEXT("Training")))
        TestTrue(TEXT("Direct launch selects SHIFT-01"), Car->HasShift());
    const int32 SavedModel = P->EquippedModel();
    const auto Original = P->Preferences;
    const auto Slot = P->BindingsSlot;
    P->BindingsSlot = TEXT("ShiftGarageTest-") + FGuid::NewGuid().ToString();
    P->ShowHome();
    P->ChooseHome(APaddlePlayerController::GarageRow);
    TestEqual(TEXT("Done saves the preview"), P->HomeRows(), 1);
    const int32 ShiftIndex = PaddleSkins::ModelIndex(TEXT("Shift01"));
    for (int32 I = 0; I < PaddleSkins::Models().Num() && P->PreviewModel() != ShiftIndex; ++I)
        TapKey(*P, EKeys::Left);
    TestEqual(TEXT("Preview keeps equipped vehicle"), P->EquippedModel(), SavedModel);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, P, Car, Game, SavedModel, Original, Slot, ShiftIndex, Shots, Stage = 0, Frame = 0, Start = FVector::ZeroVector,
            Last = -1., Elapsed = 0., WalkYaw = 0.]() mutable
        {
            // A budget in game time, not frames: the stages wait about 35 s, which is 8500 frames at 240 FPS.
            Elapsed += World->GetDeltaSeconds();
            if (Elapsed > 60.) { AddError(TEXT("SHIFT-01 test timed out")); return true; }
            if (Stage == 0)
            {
                if (Shots && ++Frame == 20) FScreenshotRequest::RequestScreenshot(TEXT("ShiftGarage.png"),true,false);
                if (Shots && Frame < 24) return false;
                TapKey(*P,EKeys::Enter);
                TestTrue(TEXT("Equip stays at home"), P->IsHome() && !P->IsGarage() && Car->HasShift());
                if (SavedModel != ShiftIndex)
                {
                    P->Preferences.CarModel = NAME_None;
                    P->LoadSettings();
                    TestEqual(TEXT("Garage saves SHIFT-01"), P->Preferences.CarModel, FName(TEXT("Shift01")));
                }
                P->ChooseHome(0);
                ++Stage;
                return false;
            }
            if (World->IsPaused() || P->IsHome()) return false;
            const double Now = World->GetTimeSeconds();
            if (Last < 0) Last = Now;
            const double Wait[] = {0,.5,.1,.54,.79,.43,.32,.5,.24,1.15,.42,.3,.34,.45,1.45,
                                   .45,.50,1.05,.34,.30,.68,1.4,.66,.4,.5,1.04,.8,.42,.4,2.25,
                                   .28,1.4,.48,.46,.54,.36,.36,.40,.48,1.44,.28,1.44,.44,.30,.08,.5,1.56,.7,1.65,1.56,1.31,.28,.32,.1};
            if (Now - Last < Wait[Stage]) return false;
            Last = Now;
            auto Capture = [Shots](const TCHAR* Name)
            {
                if (Shots) FScreenshotRequest::RequestScreenshot(FString(Name)+TEXT(".png"),true,false);
            };
            auto OnTarget = [P,Game]()
            {
                const auto& View = P->PlayerCameraManager->GetCameraCacheView();
                const FVector ToBall = Game->GetBall()->GetSkinRoot()->GetComponentLocation() - View.Location;
                // Ball cam holds its pitch for a low ball, so only the bearing is exact.
                return FMath::Abs(FRotator::NormalizeAxis(ToBall.Rotation().Yaw - View.Rotation.Yaw)) < 2.5;
            };
            switch (Stage++)
            {
            case 1:
                Capture(TEXT("ShiftCar"));
                Start = Car->GetActorLocation();
                TestTrue(TEXT("Starts grounded in Standard"), Car->IsDriving() && P->GetSelectedMap() == EPaddleMap::Standard);
                break;
            case 2:
                TapKey(*P,EKeys::T);
                TestTrue(TEXT("T enters transition"), Car->IsShiftActive());
                break;
            case 3:
                Capture(TEXT("ShiftMid"));
                TapKey(*P,EKeys::T);
                break;
            case 4:
                Capture(TEXT("ShiftRobot"));
                TestTrue(TEXT("Inputs during deployment ignored"), Car->IsShiftActive());
                SendKey(*P,EKeys::W,IE_Pressed);
                break;
            case 5:
                Capture(TEXT("ShiftWalk"));
                TestTrue(TEXT("Forward walk"), Car->GetActorLocation().X > Start.X+80);
                SendKey(*P,EKeys::W,IE_Released);
                SendKey(*P,EKeys::S,IE_Pressed);
                break;
            case 6:
                SendKey(*P,EKeys::S,IE_Released);
                WalkYaw = P->PlayerCameraManager->GetCameraCacheView().Rotation.Yaw;
                SendAxis(*P, EKeys::Gamepad_RightX, 0.6f);
                break;
            case 7:
                SendAxis(*P, EKeys::Gamepad_RightX, 0.f);
                TestTrue(TEXT("Right stick orbits SHIFT-01 while walking"),
                    FRotator::NormalizeAxis(P->PlayerCameraManager->GetCameraCacheView().Rotation.Yaw - WalkYaw) > 25.);
                Capture(TEXT("ShiftFront"));
                Start = Car->GetActorLocation();
                TapKey(*P,EKeys::T);
                break;
            case 8:
                TestTrue(TEXT("Folding takes time"), Car->IsShiftActive());
                break;
            case 9:
                TestTrue(TEXT("Chassis reactivated in place"), !Car->IsShiftActive() && Car->IsDriving()
                    && FVector::Dist(Start,Car->GetActorLocation()) < 8);
                SendKey(*P,EKeys::W,IE_Pressed);
                break;
            case 10:
                SendKey(*P,EKeys::W,IE_Released);
                TestTrue(TEXT("Drives after folding"), FVector::Dist(Start,Car->GetActorLocation()) > 60);
                TapKey(*P,EKeys::T);
                TestFalse(TEXT("High speed rejected"), Car->IsShiftActive());
                Game->ResetPractice(*Car);
                break;
            case 11:
                TapKey(*P,EKeys::T);
                break;
            case 12:
                TestTrue(TEXT("Second transformation"), Car->IsShiftActive());
                TapKey(*P,EKeys::R);
                break;
            case 13:
                TestTrue(TEXT("Reset during transition"), !Car->IsShiftActive() && Car->IsDriving());
                SendKey(*P,EKeys::Gamepad_LeftThumbstick,IE_Pressed);
                SendKey(*P,EKeys::Gamepad_RightThumbstick,IE_Pressed);
                break;
            case 14:
                SendKey(*P,EKeys::Gamepad_LeftThumbstick,IE_Released);
                SendKey(*P,EKeys::Gamepad_RightThumbstick,IE_Released);
                TestTrue(TEXT("Holding both sticks transforms once"), Car->IsShiftActive());
                Start = Car->GetActorLocation();
                SendKey(*P,EKeys::D,IE_Pressed);
                SendKey(*P,EKeys::SpaceBar,IE_Pressed);
                break;
            case 15:
                Capture(TEXT("ShiftSprint"));
                TestTrue(TEXT("Running on Powerslide exceeds walking speed"), Car->GetActorLocation().Y > Start.Y+350);
                TestFalse(TEXT("Running keeps the wheels folded"), Car->ShiftHint().Contains(TEXT("Skating")));
                Start = Car->GetActorLocation();
                TapKey(*P,EKeys::E);
                break;
            case 16:
                Capture(TEXT("ShiftJump"));
                TestTrue(TEXT("Sprint jump carries momentum"), Car->GetActorLocation().Y > Start.Y+600
                    && Car->GetActorLocation().Z > Start.Z+170);
                SendKey(*P,EKeys::D,IE_Released);
                SendKey(*P,EKeys::SpaceBar,IE_Released);
                TapKey(*P,EKeys::T);
                SendKey(*P,EKeys::E,IE_Pressed);
                break;
            case 17:
                SendKey(*P,EKeys::E,IE_Released);
                TestTrue(TEXT("No double jump or folding in flight"), Car->IsShiftActive()
                    && FMath::IsNearlyEqual(Car->GetActorLocation().Z,Start.Z,.1));
                Start = Car->GetActorLocation();
                SendKey(*P,EKeys::A,IE_Pressed);
                SendAxis(*P,EKeys::Gamepad_RightTriggerAxis,1.f);
                break;
            case 18:
                TestTrue(TEXT("Accelerate trigger runs after landing"), Car->GetActorLocation().Y < Start.Y-175);
                SendKey(*P,EKeys::Gamepad_FaceButton_Bottom,IE_Pressed);
                break;
            case 19:
                SendKey(*P,EKeys::Gamepad_FaceButton_Bottom,IE_Released);
                SendAxis(*P,EKeys::Gamepad_RightTriggerAxis,0.f);
                SendKey(*P,EKeys::A,IE_Released);
                TestTrue(TEXT("Controller jump"),Car->GetActorLocation().Z > Start.Z+120);
                Game->ResetPractice(*Car);
                break;
            case 20:
                TestTrue(TEXT("Midair reset restores grounded car"),Car->IsDriving() && !Car->IsShiftActive());
                TapKey(*P,EKeys::T);
                break;
            case 21:
                // On foot only the shallow part of the bank is walkable.
                Car->SetActorLocation({0,APaddleArena::HalfWidth-320,APaddleCar::RideHeight});
                SendKey(*P,EKeys::D,IE_Pressed);
                break;
            case 22:
                SendKey(*P,EKeys::D,IE_Released);
                TestTrue(TEXT("Walker climbs shallow bank and stops before vertical"),
                    Car->GetActorLocation().Z > APaddleCar::RideHeight+5 && Car->GetActorUpVector().Z > .75);
                TapKey(*P,EKeys::T);
                TestTrue(TEXT("Blocked fold explains clearance"), Car->ShiftHint().Contains(TEXT("open space")));
                Start = Car->GetActorLocation();
                SendKey(*P,EKeys::W,IE_Pressed);
                SendKey(*P,EKeys::D,IE_Pressed);
                break;
            case 23:
                TestTrue(TEXT("Can slide along the bank"), Car->GetActorLocation().X > Start.X+60);
                SendKey(*P,EKeys::W,IE_Released);
                SendKey(*P,EKeys::D,IE_Released);
                SendKey(*P,EKeys::A,IE_Pressed);
                break;
            case 24:
                SendKey(*P,EKeys::A,IE_Released);
                TestTrue(TEXT("Can walk away from the bank"), Car->GetActorLocation().Y < Start.Y-100);
                Start = FVector(0,APaddleArena::HalfWidth-2400,APaddleCar::RideHeight);
                Car->SetActorLocation(Start);
                SendKey(*P,EKeys::D,IE_Pressed);
                SendKey(*P,EKeys::LeftShift,IE_Pressed);
                break;
            case 25:
                Capture(TEXT("ShiftSkate"));
                TestTrue(TEXT("Boost deploys the wheels"),Car->ShiftHint().Contains(TEXT("Skating"))
                    && Car->GetActorLocation().Y > Start.Y+1320);
                break;
            case 26:
                Capture(TEXT("ShiftWall"));
                Start = Car->GetActorLocation();
                TestTrue(TEXT("Bank carries skater onto side wall"), Start.Z > 350 &&
                    Car->GetActorUpVector().Y < -.96 && Car->ShiftHint().Contains(TEXT("Wall run")));
                SendKey(*P,EKeys::D,IE_Released);
                SendKey(*P,EKeys::W,IE_Pressed);
                break;
            case 27:
                Capture(TEXT("ShiftTraverse"));
                TestTrue(TEXT("Steer along wall"), Car->GetActorLocation().X > Start.X+100
                    && Car->GetActorUpVector().Y < -.96);
                Start = Car->GetActorLocation();
                TapKey(*P,EKeys::T);
                TestTrue(TEXT("No transforming on a wall"), Car->ShiftHint().Contains(TEXT("flat ground")));
                TapKey(*P,EKeys::E);
                SendKey(*P,EKeys::W,IE_Released);
                SendKey(*P,EKeys::LeftShift,IE_Released);
                TapKey(*P,EKeys::V);
                break;
            case 28:
                Capture(TEXT("ShiftWallJump"));
                TestTrue(TEXT("Wall jump keeps speed and pushes toward pitch"), Car->GetActorLocation().X > Start.X+170
                    && Car->GetActorLocation().Y < Start.Y-300 && Car->GetActorUpVector().Z > .96 && OnTarget());
                TapKey(*P,EKeys::E);
                break;
            case 29:
                TestTrue(TEXT("Lands upright with ball cam"), Car->IsShiftActive() && OnTarget()
                    && FMath::IsNearlyEqual(Car->GetActorLocation().Z,APaddleCar::RideHeight,1.));
                Game->ResetPractice(*Car);
                break;
            case 30:
                P->Preferences.bHoldBallCam = P->Preferences.bHoldPadBallCam = false;
                P->Preferences.TransitionSpeed = 15;
                if (Car->IsBallCameraActive()) TapKey(*P,EKeys::V);
                Start = Car->GetActorLocation();
                Game->GetBall()->ResetTo(FVector(Start.X, Start.Y+2400., APaddleBall::Radius));
                TapKey(*P,EKeys::T);
                break;
            case 31:
                TapKey(*P,EKeys::V);
                break;
            case 32:
                TestTrue(TEXT("Keyboard locks on to a ball to the right"), Car->IsBallCameraActive() && OnTarget());
                Capture(TEXT("ShiftBallCam"));
                SendKey(*P,EKeys::W,IE_Pressed);
                SendKey(*P,EKeys::LeftShift,IE_Pressed);
                break;
            case 33:
                TestTrue(TEXT("Skating follows ball cam bearing"), Car->GetActorLocation().Y > Start.Y+330 && OnTarget());
                TapKey(*P,EKeys::E);
                Game->GetBall()->Launch(FVector(500,0,1000));
                break;
            case 34:
                TestTrue(TEXT("Tracks a moving lob during a jump"), Car->GetActorLocation().Z > Start.Z+150 && OnTarget());
                Capture(TEXT("ShiftBallLob"));
                SendKey(*P,EKeys::W,IE_Released);
                SendKey(*P,EKeys::LeftShift,IE_Released);
                SendKey(*P,EKeys::Gamepad_FaceButton_Top,IE_Pressed);
                break;
            case 35:
                SendKey(*P,EKeys::Gamepad_FaceButton_Top,IE_Released);
                TestTrue(TEXT("Controller toggles back to free orbit"), !Car->IsBallCameraActive() && !OnTarget());
                P->Preferences.bHoldPadBallCam = true;
                break;
            case 36:
                SendKey(*P,EKeys::Gamepad_FaceButton_Top,IE_Pressed);
                break;
            case 37:
                TestTrue(TEXT("Controller hold tracks on foot"), Car->IsBallCameraActive() && OnTarget());
                SendKey(*P,EKeys::Gamepad_FaceButton_Top,IE_Released);
                break;
            case 38:
                TestFalse(TEXT("Releasing hold returns to orbit"), Car->IsBallCameraActive());
                P->Preferences.bHoldPadBallCam = false;
                TapKey(*P,EKeys::V);
                TapKey(*P,EKeys::T);
                break;
            case 39:
                TestTrue(TEXT("Ball cam survives folding"), !Car->IsShiftActive() && Car->IsBallCameraActive() && OnTarget());
                Game->ResetPractice(*Car);
                Start = FVector(0,APaddleArena::HalfWidth-320,APaddleCar::RideHeight);
                Car->ResetTo(FTransform(Start));
                Game->GetBall()->ResetTo(FVector(0,Start.Y-480,APaddleBall::Radius));
                break;
            case 40:
                TapKey(*P,EKeys::T);
                break;
            case 41:
                TestTrue(TEXT("Ball cam survives unfolding near the bank"), Car->IsShiftActive() && OnTarget());
                Capture(TEXT("ShiftBallBank"));
                break;
            case 42:
                WalkYaw = P->PlayerCameraManager->GetCameraCacheView().Rotation.Yaw;
                Game->GetBall()->ResetTo(Car->GetActorLocation() + FVector(0,-150,540));
                Game->GetBall()->Launch(FVector(0,600,0));
                break;
            case 43:
                TestTrue(TEXT("Close overhead pass holds the camera bearing"), OnTarget() &&
                    FMath::Abs(FRotator::NormalizeAxis(P->PlayerCameraManager->GetCameraCacheView().Rotation.Yaw-WalkYaw)) < 45.);
                Capture(TEXT("ShiftBallOverhead"));
                break;
            case 44:
                Start = FVector(0,-APaddleArena::HalfWidth+2000,APaddleCar::RideHeight);
                Car->SetActorLocation(Start);
                Game->GetBall()->ResetTo(FVector(0,0,APaddleBall::Radius));
                break;
            case 45:
                SendKey(*P,EKeys::S,IE_Pressed);
                SendKey(*P,EKeys::Gamepad_RightShoulder,IE_Pressed);
                break;
            case 46:
                TestTrue(TEXT("Skate up the opposite wall in ball cam"), Car->IsBallCameraActive() && Car->GetActorUpVector().Y > .96);
                {
                    const auto& View = P->PlayerCameraManager->GetCameraCacheView();
                    auto Visible = [&View](FVector Point)
                    {
                        const FVector Local = View.Rotation.UnrotateVector(Point-View.Location);
                        const double Width = Local.X * FMath::Tan(FMath::DegreesToRadians(View.FOV*.5));
                        return FMath::Abs(Local.Y) < Width && FMath::Abs(Local.Z) < Width*9./16.;
                    };
                    TestTrue(TEXT("Ball and skater share the wall view"), Visible(Game->GetBall()->GetActorLocation())
                        && Visible(Car->GetActorLocation()) && Visible(Car->GetActorLocation()+Car->GetActorUpVector()*120.));
                }
                Capture(TEXT("ShiftWallBallCam"));
                SendKey(*P,EKeys::S,IE_Released);
                SendKey(*P,EKeys::Gamepad_RightShoulder,IE_Released);
                break;
            case 47:
                TestTrue(TEXT("Releasing sprint loses grip"), Car->ShiftHint().Contains(TEXT("Sliding")));
                break;
            case 48:
                TestTrue(TEXT("Slide returns to bank or pitch"), Car->GetActorUpVector().Z > .9
                    && Car->GetActorLocation().Z < 90.);
                Car->SetActorLocationAndRotation(Start, FRotator::ZeroRotator);
                SendKey(*P,EKeys::S,IE_Pressed);
                SendKey(*P,EKeys::LeftShift,IE_Pressed);
                break;
            case 49:
                TestTrue(TEXT("Recovered traction after sliding"), Car->GetActorUpVector().Y > .96);
                break;
            case 50:
                TestTrue(TEXT("Cannot skate onto ceiling"), Car->GetActorUpVector().Z > .8
                    && Car->GetActorLocation().Z < APaddleArena::RoofHeight-200 && OnTarget());
                SendKey(*P,EKeys::S,IE_Released);
                SendKey(*P,EKeys::LeftShift,IE_Released);
                TapKey(*P,EKeys::V);
                Game->ResetPractice(*Car);
                break;
            case 51:
                Car->ResetTo(APaddleCar::PlacementFor(FVector(0,0,500),0));
                break;
            case 52:
                TapKey(*P,EKeys::T);
                TestFalse(TEXT("Airborne transition rejected"), Car->IsShiftActive());
                P->ShowHome();
                TestTrue(TEXT("Returning home retains SHIFT-01"), Car->HasShift() && P->EquippedModel() == ShiftIndex);
                TestTrue(TEXT("Raised Goals supports SHIFT-01"), Game->CycleMap(1) && Car->HasShift());
                TestTrue(TEXT("Standard restores transforming"), Game->CycleMap(-1) && Car->HasShift());
                Game->StartDuel();
                TestTrue(TEXT("Duel supports SHIFT-01"), Car->HasShift());
                Game->ReturnToTraining();
                TestTrue(TEXT("Walking available again in Free Play"), Car->HasShift());
                UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
                P->BindingsSlot = Slot;
                P->Preferences = Original;
                P->ApplyCarModel(SavedModel);
                P->ChooseHome(0);
                break;
            default:
                TestEqual(TEXT("Original vehicle restored"), Car->HasShift(), SavedModel == ShiftIndex);
                return true;
            }
            return false;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGarageTest, "PaddleLeague.Menu.Garage",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGarageTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = P ? P->GetPawn<APaddleCar>() : nullptr;
    if (!Car || !World->GetAuthGameMode<APaddleGameMode>()) return false;
    const auto Original = P->Preferences;
    const auto Slot = P->BindingsSlot;
    const int32 Start = P->EquippedModel();
    const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("GarageScreens"));
    const int32 InitialBoost = P->EquippedBoost();
    P->BindingsSlot = TEXT("PaddleGarageTest-") + FGuid::NewGuid().ToString();
    P->ShowHome();
    P->HighlightHome(APaddlePlayerController::PlayRow);
    for (int32 I = 0; I < 2; ++I) TapKey(*P, EKeys::Down);
    TestEqual(TEXT("Unknown body falls back to Kestrel"), PaddleSkins::ModelIndex(TEXT("Missing")), 0);
    TestEqual(TEXT("Older saves open the coupe as Argent"),
        PaddleSkins::Models()[PaddleSkins::ModelIndex(TEXT("NVision74"))].Id, FName(TEXT("Argent")));
    const auto DefaultId = PaddleSkins::Models()[PaddleSkins::ModelIndex(NAME_None)].Id;
    TestEqual(TEXT("Legacy save defaults to Kestrel"), DefaultId, FName(TEXT("Kestrel")));
    TestEqual(TEXT("Saved Rally choice remains valid"),
        PaddleSkins::Models()[PaddleSkins::ModelIndex(TEXT("ModernRally"))].Id, FName(TEXT("ModernRally")));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, P, Car, Original, Slot, Start, InitialBoost, bShots, Stage = 0, Frame = 0]() mutable
        {
            const auto Models = PaddleSkins::Models();
            const int32 Next = (Start + 1) % Models.Num();
            const auto HasBody = [](AActor* Actor, const FPaddleCarModel& Model)
            {
                if (!IsValid(Actor)) return false;
                if (!Model.Body) return !Actor->GetComponentsByTag(USceneComponent::StaticClass(), Model.Id).IsEmpty();
                TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
                for (const auto* Part : Parts)
                    if (GetNameSafe(Part->GetStaticMesh()) == Model.Body) return true;
                return false;
            };
            const int32 Wait = bShots ? 65 : 3;
            if (++Frame == Wait && bShots)
            {
                const TCHAR* Shots[] = {TEXT("GarageMenu"), TEXT("GarageCurrent"), TEXT("GaragePreview"), TEXT("GarageApplied")};
                const FString Shot = Stage < 4 ? FString(Shots[Stage]) :
                    TEXT("GarageBoost-") + PaddleBoost::Styles()[P->PreviewBoost()].Id.ToString();
                FScreenshotRequest::RequestScreenshot(Shot + TEXT(".png"), true, false);
            }
            if (Frame < Wait + 3) return false;
            Frame = 0;
            switch (Stage++)
            {
            case 0:
                TapKey(*P, EKeys::Enter);
                TestTrue(TEXT("Garage opens on equipped model"), P->IsGarage() && P->PreviewModel() == Start && World->IsPaused());
                return false;
            case 1:
                TestTrue(TEXT("Automatic orbit while paused"), !FMath::IsNearlyZero(P->Orbit));
                if (bShots && P->ControlsMenu.IsValid())
                {
                    // Send clicks within this Slate viewport, without moving the system pointer.
                    const auto& G = P->ControlsMenu->GetCachedGeometry();
                    const FVector2D Size(G.GetLocalSize());
                    const double Scale = FMath::Min(Size.X/1280., Size.Y/720.);
                    auto& Slate = FSlateApplication::Get();
                    if (const auto Window = Slate.FindWidgetWindow(P->ControlsMenu.ToSharedRef()))
                    {
                        auto Click = [&](double X, double Y)
                        {
                            const FVector2D Point = G.LocalToAbsolute(FVector2D(X * Scale, Size.Y*.5 + Y * Scale));
                            const auto Path = Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()});
                            const TSet<FKey> Held = {EKeys::LeftMouseButton};
                            const TSet<FKey> Released;
                            Slate.RoutePointerDownEvent(Path,FPointerEvent(0,Point,Point,Held,EKeys::LeftMouseButton,0,{}));
                            Slate.RoutePointerUpEvent(Path,FPointerEvent(0,Point,Point,Released,EKeys::LeftMouseButton,0,{}));
                        };
                        Click(285., -147.);
                        TestTrue(TEXT("Click selects Boost"), P->IsBoostTab());
                        Click(125., -147.);
                        TestFalse(TEXT("Click selects Vehicle"), P->IsBoostTab());
                        for (double X : {428., 90.})
                        {
                            Click(X, -64.);
                            TestEqual(TEXT("Arrow click previews the expected model"), P->PreviewModel(), X > 100 ? Next : Start);
                        }
                    }
                    else AddError(TEXT("Missing Garage viewport"));
                }
                TapKey(*P, EKeys::Left);
                TestEqual(TEXT("Previous wraps"), P->PreviewModel(), (Start + Models.Num() - 1) % Models.Num());
                TapKey(*P, EKeys::Right);
                for (int32 Step = 1; Step <= Models.Num(); ++Step)
                {
                    TapKey(*P, EKeys::Right);
                    const int32 Index = (Start + Step) % Models.Num();
                    TestEqual(TEXT("Body ID resolves to its roster entry"), PaddleSkins::ModelIndex(Models[Index].Id), Index);
                    TestTrue(FString::Printf(TEXT("Preview loads %s"), Models[Index].Label),
                        P->PreviewModel() == Index && HasBody(P->ParkedCar, Models[Index]));
                }
                TapKey(*P, EKeys::Gamepad_DPad_Right);
                TestTrue(TEXT("Preview changes only parked meshes"), HasBody(P->ParkedCar, Models[Next])
                    && HasBody(Car, Models[Start]) && P->EquippedModel() == Start);
                return false;
            case 2:
                TapKey(*P, EKeys::Gamepad_FaceButton_Right);
                TestTrue(TEXT("Back equips and saves the preview"), !P->IsGarage()
                    && P->GetHomeChoice() == APaddlePlayerController::GarageRow && HasBody(P->ParkedCar, Models[Next])
                    && P->EquippedModel() == Next && UGameplayStatics::DoesSaveGameExist(P->BindingsSlot, 0));
                TapKey(*P, EKeys::Gamepad_FaceButton_Bottom);
                TapKey(*P, EKeys::Left);
                SendAxis(*P, EKeys::Gamepad_LeftX, 1);
                SendAxis(*P, EKeys::Gamepad_LeftX, 1);
                SendAxis(*P, EKeys::Gamepad_LeftX, 0);
                TestEqual(TEXT("One choice per stick deflection"), P->PreviewModel(), Next);
                TapKey(*P, EKeys::Gamepad_FaceButton_Bottom);
                TestTrue(TEXT("Equipped body reaches gameplay"), !P->IsGarage() && HasBody(Car, Models[Next])
                    && !HasBody(Car, Models[Start]) && P->EquippedModel() == Next);
                P->Preferences.CarModel = NAME_None;
                P->LoadSettings();
                TestEqual(TEXT("Saved body identifier survives reload"), P->Preferences.CarModel, Models[Next].Id);
                TestTrue(TEXT("Preserves other preferences"), P->Preferences.BoostMeter == Original.BoostMeter);
                TapKey(*P, EKeys::Enter);
                TestEqual(TEXT("Reopened Garage uses saved choice"), P->PreviewModel(), Next);
                return false;
            case 3:
                TapKey(*P, EKeys::Tab);
                TestTrue(TEXT("Tab opens Boost on the active effect"), P->IsBoostTab() && P->PreviewBoost() == InitialBoost);
                TapKey(*P, EKeys::Left);
                TestEqual(TEXT("Boost wraps independently"), P->PreviewBoost(),
                    (InitialBoost + PaddleBoost::Styles().Num() - 1) % PaddleBoost::Styles().Num());
                {
                    const int32 Previous = P->PreviewBoost();
                    TapKey(*P, EKeys::Escape);
                    TestTrue(TEXT("Back saves the boost without changing the car"), !P->IsGarage()
                        && P->EquippedBoost() == Previous && !P->DisplayBoost.IsValid() && P->EquippedModel() == Next);
                }
                TapKey(*P, EKeys::Enter);
                TapKey(*P, EKeys::Gamepad_RightShoulder);
                TapKey(*P, EKeys::Right);
                TapKey(*P, EKeys::Enter);
                TapKey(*P, EKeys::Enter);
                TapKey(*P, EKeys::Gamepad_RightShoulder);
                TestTrue(TEXT("Shoulder opens Boost"), P->IsBoostTab());
                return false;
            default:
            {
                const auto Styles = PaddleBoost::Styles();
                const int32 I = P->PreviewBoost();
                TestTrue(TEXT("Preview keeps equipped car and boost intact"), P->EquippedBoost() == InitialBoost
                    && P->PreviewModel() == Next && P->EquippedModel() == Next);
                if (Styles[I].Kind == PaddleBoost::EKind::Stock)
                    TestFalse(TEXT("Stock uses the body plumes"), P->DisplayBoost.IsValid());
                else
                {
                    auto* Effect = P->DisplayBoost.Get();
                    TestTrue(TEXT("Live preview uses requested material"), Effect && Effect->Kind() == Styles[I].Kind
                        && Effect->GetMaterial(0) && Effect->GetMaterial(0)->GetName() == TEXT("M_") + Styles[I].Id.ToString());
                }
                TapKey(*P, EKeys::Gamepad_DPad_Right);
                if (Stage < 4 + Styles.Num()) return false;
                TestEqual(TEXT("One full cycle"), P->PreviewBoost(), InitialBoost);
                TapKey(*P, EKeys::Right);
                if (Styles[P->PreviewBoost()].Kind == PaddleBoost::EKind::Stock) TapKey(*P, EKeys::Right);
                const int32 Selected = P->PreviewBoost();
                TapKey(*P, EKeys::Enter);
                P->Preferences.BoostEffect = NAME_None;
                P->LoadSettings();
                TestTrue(TEXT("Boost-only equip survives reload"), P->Preferences.BoostEffect == Styles[Selected].Id
                    && P->Preferences.CarModel == Models[Next].Id);
                TapKey(*P, EKeys::Enter);
                TapKey(*P, EKeys::Left);
                TapKey(*P, EKeys::Enter);
                const auto* Active = Car->FindComponentByClass<UPaddleBoostComponent>();
                TestTrue(TEXT("Changing the body preserves the equipped effect"), Active && Active->Kind() == Styles[Selected].Kind
                    && P->EquippedModel() == Start && P->EquippedBoost() == Selected);
                TapKey(*P, EKeys::Enter);
                for (int32 Body = 0; Body < Models.Num(); ++Body)
                {
                    TapKey(*P, EKeys::Right);
                    TapKey(*P, EKeys::Tab);
                    TestTrue(TEXT("Preview follows body without equipping"), P->DisplayBoost.IsValid()
                        && P->DisplayBoost->Kind() == Styles[Selected].Kind && P->EquippedModel() == Start);
                    TapKey(*P, EKeys::Gamepad_LeftShoulder);
                }
                TapKey(*P, EKeys::Escape);
                UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
                P->BindingsSlot = Slot;
                P->Preferences = Original;
                P->ApplyLoadout(Start, InitialBoost);
                P->ChooseHome(0);
                P->FinishEntry();
                return true;
            }
            }
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleCareerMenuTest, "PaddleLeague.Menu.Career",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleCareerMenuTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!P || !P->GetPawn()) return false;
    P->ShowHome();
    const bool Screens = FParse::Param(FCommandLine::Get(), TEXT("CareerScreens"));
    const TStrongObjectPtr<UPaddleCareerSave> Original(P->Career.Get());
    // Run twice with -CareerRestart=1 then 2 in a shared test UserDir to exercise a real restart.
    int32 Restart = 0;
    FParse::Value(FCommandLine::Get(), TEXT("CareerRestart="), Restart);
    const FString Slot = Restart ? TEXT("PaddleCareerRestartTest") : TEXT("");
    if (Restart == 1) UGameplayStatics::DeleteGameInSlot(Slot, 0);
    P->Career = UPaddleCareerSave::Load(Slot);
    P->HighlightHome(APaddlePlayerController::CareerRow);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([this, P, Original, Screens, Restart, Frame = 0]() mutable
    {
        const int32 Wait = Screens ? 50 : 2;
        ++Frame;
        if (Screens && Frame == Wait) FScreenshotRequest::RequestScreenshot(TEXT("CareerHome.png"), true, false);
        if (Frame == Wait + 4)
        {
            TapKey(*P, EKeys::Enter);
            TestTrue(TEXT("Open Career from home"), P->CareerMenu.IsValid());
            TapKey(*P, EKeys::C);
            TestFalse(TEXT("Court shortcut stays in Career"), P->IsPickingCourt());
        }
        if (Screens && Restart != 2 && Frame == Wait + 9) FScreenshotRequest::RequestScreenshot(TEXT("CareerEmpty.png"), true, false);
        if (Frame == Wait + 13 && Restart != 2 && P->CareerMenu)
        {
            auto* Save = P->GetCareer();
            TapKey(*P, EKeys::Up);
            TapKey(*P, EKeys::Right);
            TapKey(*P, EKeys::Right);
            TapKey(*P, EKeys::Enter);
            for (TCHAR C : FString(TEXT("Morgan")))
                P->CareerMenu->OnKeyChar(FGeometry(), FCharacterEvent(C, FModifierKeysState(), 0u, false));
            TapKey(*P, EKeys::Enter);
            TapKey(*P, EKeys::Down);
            for (int32 I = 0; I < 9; ++I)
            {
                FPaddleLobby Lobby;
                Lobby.bDoubles = I % 2 == 0;
                for (int32 J = 0; J < Lobby.Capacity(); ++J) Lobby.Connect(J);
                FPaddleScore Score;
                Score.Phase = EDuelPhase::Finished;
                Score.Stats.MatchId = FGuid::NewGuid();
                Score.Blue = 2 + I % 3;
                Score.Orange = I % 4 == 2 ? Score.Blue + 1 : 1;
                Score.bOvertime = I == 6;
                auto& S = Score.Stats.Players[0];
                S.Goals = 1 + I % 2;
                S.Saves = I % 3;
                S.Shots = 3 + I % 4;
                S.Assists = Lobby.bDoubles ? 1 : 0;
                S.FastestKmh = 103 + I;
                Save->Record(Score, 0, I == 5 ? nullptr : &Lobby, static_cast<EPaddleMap>(I % 4));
            }
            TapKey(*P, EKeys::Right);
            TapKey(*P, EKeys::Left);
        }
        if (Screens && Frame == Wait + 20) FScreenshotRequest::RequestScreenshot(TEXT("Career.png"), true, false);
        if (Frame < Wait + 25) return false;
        if (Frame == Wait + 25)
        {
            const auto& Active = P->GetCareer()->Current();
            TestTrue(TEXT("Active player and history"), Active.Name == TEXT("Morgan") &&
                Active.Tables[0].Games() == 9 && Active.Tables[0].Recent.Num() == 9 &&
                Active.Tables[0].Totals.FastestKmh == 111 && Active.Tables[2].Wins == 3);
            TapKey(*P, EKeys::Up);
            TapKey(*P, EKeys::Enter);
            TestEqual(TEXT("Switch profiles"), P->GetCareer()->Active, 0);
            TapKey(*P, EKeys::Right);
            TapKey(*P, EKeys::Enter);
            TapKey(*P, EKeys::Escape);
            TestTrue(TEXT("Cancel rename stays in Career"), P->CareerMenu.IsValid());
            TapKey(*P, EKeys::Left);
            TapKey(*P, EKeys::Enter);
            TestEqual(TEXT("Restore selected player"), P->GetCareer()->Active, 1);
            TapKey(*P, EKeys::Escape);
            TestTrue(TEXT("Return to Career row"), !P->CareerMenu && P->GetHomeChoice() == APaddlePlayerController::CareerRow);
        }
        TestTrue(TEXT("Home uses the restored player"), P->LoadedCareer() && P->LoadedCareer()->Current().Name == TEXT("Morgan"));
        if (Screens && Frame == Wait + 40) FScreenshotRequest::RequestScreenshot(TEXT("HomeProfile.png"), true, false);
        if (Screens && Frame < Wait + 44) return false;
        if (Restart == 2) UGameplayStatics::DeleteGameInSlot(P->Career->Slot, 0);
        P->Career = Original.Get();
        P->ChooseHome(0);
        P->FinishEntry();
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHomeTest, "PaddleLeague.Menu.Flow",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleHomeTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Player || !Game || !Game->GetBall() || !Player->GetPawn()) return false;
    Player->ShowHome();
    Player->HighlightHome(APaddlePlayerController::PlayRow);
    TapKey(*Player, EKeys::Escape);
    TestTrue(TEXT("Esc asks before quitting with Stay focused"), Player->IsConfirmingQuit() && Player->GetHomeChoice() == 0);
    TapKey(*Player, EKeys::Escape);
    TestFalse(TEXT("Esc cancels quit"), Player->IsConfirmingLeave());
    TestTrue(TEXT("Play focused with no active play"), Player->IsHome() && World->IsPaused()
        && !Game->GetBot() && Player->GetHomeChoice() == APaddlePlayerController::PlayRow && Player->GetPawn()->IsHidden() && Game->GetBall()->IsHidden());
    if (TestNotNull(TEXT("Separate display body"), Player->ParkedCar.Get()))
    {
        const auto* Car = CastChecked<APaddleCar>(Player->GetPawn());
        const auto* Display = Player->ParkedCar.Get();
        TestTrue(TEXT("The parked car uses the gameplay body scale"),
            Display->GetActorScale3D().Equals(Car->GetSkinRoot()->GetComponentScale(), .001));
        TInlineComponentArray<USceneComponent*> Parts(Display);
        int32 Hubs = 0;
        for (const auto* Part : Parts)
        {
            if (!Part->ComponentHasTag(TEXT("WheelHub"))) continue;
            ++Hubs;
            const FVector Offset = Display->GetActorTransform().InverseTransformPositionNoScale(Part->GetComponentLocation());
            TestTrue(TEXT("Parked wheels match the visible axle and track"),
                FMath::IsNearlyEqual(Offset.X, Car->ShownAxleX(FMath::Sign(Offset.X)), .01)
                && FMath::IsNearlyEqual(FMath::Abs(Offset.Y), Car->ShownTrackHalf(), .01));
            TestTrue(TEXT("Parked tyres rest on the turf"),
                FMath::Abs(Part->GetComponentLocation().Z - Car->ShownWheelRadius()) < 1.5);
        }
        TestEqual(TEXT("Four parked wheels"), Hubs, 4);
        if (const auto* Outdoor = Cast<APaddleOutdoorSample>(Game->GetStyle()))
        {
            for (UMaterialInstanceDynamic* Material : Outdoor->TurfMaterials)
            {
                FLinearColor Blue, Orbit;
                TestTrue(TEXT("Menu turf follows the parked car and clears the hidden ball"),
                    Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Blue")), Blue)
                    && FVector2D(Blue.R,Blue.G).Equals(FVector2D(Display->GetActorLocation()),.01)
                    && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Orbit")), Orbit)
                    && Orbit.B > APaddleBall::Radius);
            }
        }
    }
    const double Start = World->GetTimeSeconds();
    SendAxis(*Player, EKeys::Gamepad_RightX, .9f);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Game, Start, Stage = 0, Frames = 0]() mutable
        {
            if (++Frames > 480)
            {
                AddError(TEXT("Timed out waiting for the paused menu camera"));
                if (Player->IsHome()) Player->FinishEntry();
                if (Game->IsDuel()) Game->ReturnToTraining();
                return true;
            }
            if (Stage == 0)
            {
                if (Frames < 8) return false;
                TestTrue(TEXT("Only the menu camera moves"), Player->Orbit != 0 && World->GetTimeSeconds() == Start
                    && Player->GetHomeChoice() == APaddlePlayerController::PlayRow);
                SendAxis(*Player, EKeys::Gamepad_RightX, 0);
                TapKey(*Player, EKeys::Down);
                TapKey(*Player, EKeys::Down);
                TapKey(*Player, EKeys::Gamepad_DPad_Down);
                TapKey(*Player, EKeys::Gamepad_DPad_Down);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
                TestTrue(TEXT("Settings on the parked car"), Player->IsControlsMenuOpen() && World->IsPaused());
                TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
                TestTrue(TEXT("Back restores focus"), !Player->IsControlsMenuOpen() && Player->GetHomeChoice() == 2);
                // Play, Against bots, 1v1.
                for (int32 I = 0; I < 4; ++I) TapKey(*Player, EKeys::Up);
                for (const FKey Key : {EKeys::Enter, EKeys::Down, EKeys::Enter, EKeys::Enter}) TapKey(*Player, Key);
                TestTrue(TEXT("No kickoff time lost while blending"), !Game->IsDuel() && World->IsPaused());
                ++Stage;
                return false;
            }
            if (Player->IsHome()) return false;
            if (Stage == 1)
            {
                TestTrue(TEXT("Duel starts with the full countdown"), Game->GetBot() && !World->IsPaused()
                    && Game->GetPhase() == EDuelPhase::Countdown && Game->GetPhaseTime() >= 2.9);
                TapKey(*Player, EKeys::Escape);
                const double Clock = Game->GetClock();
                TapKey(*Player, EKeys::Gamepad_Special_Left);
                TestTrue(TEXT("Stay focused by default"), Player->IsConfirmingLeave() && Player->GetHomeChoice() == 0);
                TapKey(*Player, EKeys::Right);
                TapKey(*Player, EKeys::Escape);
                TestTrue(TEXT("Back preserves the paused match"), !Player->IsConfirmingLeave()
                    && Game->IsDuel() && World->IsPaused() && Game->GetClock() == Clock);
                TapKey(*Player, EKeys::M);
                TapKey(*Player, EKeys::Right);
                TapKey(*Player, EKeys::Enter);
                TestTrue(TEXT("Confirmed return to the menu, on the row that started the match"), Player->IsHome()
                    && !Game->GetBot() && World->IsPaused() && Player->GetHomeChoice() == APaddlePlayerController::DuelRow);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
                TapKey(*Player, EKeys::Gamepad_DPad_Down);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
                ++Stage;
                return false;
            }
            SendKey(*Player, EKeys::Gamepad_FaceButton_Bottom, IE_Repeat);
            TestTrue(TEXT("Free Play restored without a jump"), !Game->IsDuel() && !World->IsPaused()
                && !Player->GetPawn()->IsHidden() && !Game->GetBall()->IsHidden() && !Player->ParkedCar
                && Player->GetGamepadValue(EPaddleControl::Jump) == 0);
            TapKey(*Player, EKeys::Enter);
            TestFalse(TEXT("Enter in Free Play cannot start a duel"), Game->IsDuel());
            Game->StartDuel();
            TapKey(*Player, EKeys::Escape);
            TapKey(*Player, EKeys::Gamepad_Special_Left);
            TapKey(*Player, EKeys::Down);
            TapKey(*Player, EKeys::Enter);
            TestTrue(TEXT("Confirmed exit to training"), !Game->IsDuel() && !World->IsPaused() && !Player->IsHome());
            return true;
        }));
    return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHomePagesTest, "PaddleLeague.Menu.Pages",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleHomePagesTest::RunTest(const FString& Parameters)
{
    using C = APaddlePlayerController;
    using E = C::EHomePage;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || !P->GetPawn() || Game->IsLan()) return false;
    const auto Original = P->Preferences;
    P->Preferences.bStartCard = false;
    P->ShowHome();
    P->HighlightHome(C::PlayRow);
    const auto At = [&](const TCHAR* What, E Page, int32 Row)
    {
        TestTrue(FString::Printf(TEXT("%s (page %d, row %d)"), What, int32(P->GetHomePage()), P->GetHomeChoice()),
            P->IsHome() && P->OnHomePage() && P->GetHomePage() == Page && P->GetHomeChoice() == Row);
    };

    // Every row can be reached from the top level, and each page wraps both ways.
    TArray<int32> Seen;
    for (int32 Page = 0; Page < int32(E::Count); ++Page)
    {
        const auto Rows = P->PageRows(E(Page));
        for (const int32 Row : Rows) Seen.AddUnique(Row);
        P->HighlightHome(Rows[0]);
        for (const FKey Down : {EKeys::Down, EKeys::Gamepad_DPad_Down})
        {
            for (int32 I = 1; I <= Rows.Num(); ++I)
            {
                TapKey(*P, Down);
                TestEqual(TEXT("Down follows the page and wraps"), P->GetHomeChoice(), Rows[I % Rows.Num()]);
            }
        }
        TapKey(*P, EKeys::Gamepad_DPad_Up);
        TestEqual(TEXT("Up wraps to the last row"), P->GetHomeChoice(), Rows.Last());
        TestTrue(TEXT("Every page below the top has Back"), Page == 0 || Rows.Contains(C::BackRow));
    }
    for (const int32 Row : {C::FreePlayRow, C::DuelRow, C::SettingsRow, C::OnlineRow, C::GarageRow, C::TutorialRow,
        C::ChallengesRow, C::CareerRow, C::QuitRow, C::MapRow, C::DoublesRow, C::RaisedGoalsRow, C::SplitGoalsRow, C::ReshuffleRow, C::ChampionshipRow})
        TestTrue(FString::Printf(TEXT("Row %d is on a page"), Row), Seen.Contains(Row));

    // Down each branch with one device and back up with every Back input.
    P->HighlightHome(C::PlayRow);
    TapKey(*P, EKeys::Enter);
    At(TEXT("Play opens on Championship"), E::Play, C::ChampionshipRow);
    TapKey(*P, EKeys::Gamepad_RightShoulder);
    TapKey(*P, EKeys::F);
    TestTrue(TEXT("Shortcuts are confined to the main page"), P->BlendRemaining <= 0);
    TapKey(*P, EKeys::Enter);
    TestTrue(TEXT("Championship opens"), P->ChampionshipMenu.IsValid());
    TapKey(*P, EKeys::C);
    TestFalse(TEXT("No court picker over the championship"), P->IsPickingCourt());
    TapKey(*P, EKeys::Gamepad_FaceButton_Right);
    TestFalse(TEXT("B closes the championship"), P->ChampionshipMenu.IsValid());
    At(TEXT("Back to Championship"), E::Play, C::ChampionshipRow);
    TapKey(*P, EKeys::Down);
    At(TEXT("Against bots comes next"), E::Play, C::BotsRow);
    TapKey(*P, EKeys::Gamepad_FaceButton_Bottom);
    At(TEXT("Against bots opens on 1v1"), E::Bots, C::DuelRow);
    TapKey(*P, EKeys::Escape);
    At(TEXT("Esc returns to Against bots"), E::Play, C::BotsRow);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Enter);
    At(TEXT("Arcade maps opens on Raised Goals"), E::Arcade, C::RaisedGoalsRow);
    TapKey(*P, EKeys::C);
    TestFalse(TEXT("No court picker where the rows choose the map"), P->IsPickingCourt());
    TapKey(*P, EKeys::Gamepad_FaceButton_Right);
    At(TEXT("B returns to Arcade maps"), E::Play, C::ArcadeRow);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Enter);
    At(TEXT("The Back row returns to Play"), E::Main, C::PlayRow);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Enter);
    At(TEXT("Practice opens on Free Play"), E::Practice, C::FreePlayRow);
    TapKey(*P, EKeys::BackSpace);
    At(TEXT("Backspace returns to Practice"), E::Main, C::PracticeRow);
    TapKey(*P, EKeys::Gamepad_FaceButton_Right);
    At(TEXT("B does nothing at the top"), E::Main, C::PracticeRow);
    TapKey(*P, EKeys::Escape);
    TestTrue(TEXT("Esc asks to quit at the top"), P->IsConfirmingQuit());
    TapKey(*P, EKeys::Gamepad_FaceButton_Right);
    At(TEXT("Staying keeps the row"), E::Main, C::PracticeRow);

    // The stick moves like the D-pad.
    SendAxis(*P, EKeys::Gamepad_LeftY, -1);
    P->ProcessMenuStick();
    SendAxis(*P, EKeys::Gamepad_LeftY, 0);
    At(TEXT("The stick moves one row"), E::Main, C::GarageRow);

    // Other screens return to the row that opened them.
    P->HighlightHome(C::OnlineRow);
    TapKey(*P, EKeys::Enter);
    TestTrue(TEXT("Online opens"), P->IsOnlineMenu() && P->GetHomeChoice() == 0);
    TapKey(*P, EKeys::Escape);
    At(TEXT("Back to Online with friends"), E::Play, C::OnlineRow);
    P->HighlightHome(C::ChallengesRow);
    TapKey(*P, EKeys::Enter);
    TestTrue(TEXT("Challenges open"), P->IsChallengeMenu() && P->GetHomeChoice() == 0);
    TapKey(*P, EKeys::Gamepad_FaceButton_Right);
    At(TEXT("Back to Challenges"), E::Practice, C::ChallengesRow);
    TapKey(*P, EKeys::Gamepad_Special_Right);
    TestTrue(TEXT("The menu button opens Settings from any page"), P->IsControlsMenuOpen());
    TapKey(*P, EKeys::Gamepad_FaceButton_Right);
    At(TEXT("Settings keeps the row"), E::Practice, C::ChallengesRow);
    TapKey(*P, EKeys::C);
    TestTrue(TEXT("C opens the court picker from Practice"), P->IsPickingCourt());
    TapKey(*P, EKeys::Escape);
    At(TEXT("The court picker keeps the row"), E::Practice, C::ChallengesRow);
    P->HighlightHome(C::GarageRow);
    TapKey(*P, EKeys::Enter);
    TestTrue(TEXT("Garage opens"), P->IsGarage() && P->GetHomeChoice() == 0);
    TapKey(*P, EKeys::Escape);
    At(TEXT("Back to Garage"), E::Main, C::GarageRow);
    P->HighlightHome(C::CareerRow);
    TapKey(*P, EKeys::Enter);
    TestTrue(TEXT("Career opens"), P->CareerMenu.IsValid());
    TapKey(*P, EKeys::Escape);
    At(TEXT("Back to Career"), E::Main, C::CareerRow);

    // Fast starts use the ordinary entry paths, with the same court, level and return focus.
    const auto Map = P->GetSelectedMap();
    const auto Level = P->GetPreferences().BotLevel;
    for (const FKey Key : {EKeys::F, EKeys::Gamepad_LeftShoulder, EKeys::One, EKeys::Gamepad_RightShoulder})
    {
        P->HighlightHome(C::PlayRow);
        const bool Duel = Key == EKeys::One || Key == EKeys::Gamepad_RightShoulder;
        TapKey(*P, Key);
        if (!TestTrue(TEXT("Quick start enters the selected mode"), P->BlendRemaining > 0 && P->bEnterDuel == Duel)) return false;
        P->FinishEntry();
        TestTrue(TEXT("The chosen court and level carry over"), P->GetSelectedMap() == Map && Game->IsDuel() == Duel &&
            (!Duel || (Game->GetBot() && Game->GetBot()->BotLevel == Level)));
        P->ShowHome();
        At(TEXT("Return to the matching row"), Duel ? E::Bots : E::Practice, Duel ? C::DuelRow : C::FreePlayRow);
    }

    // Free Play stays two confirms away. The menu then opens where the player left it.
    P->HighlightHome(C::PlayRow);
    TapKey(*P, EKeys::Down);
    TapKey(*P, EKeys::Enter);
    TapKey(*P, EKeys::Enter);
    TestTrue(TEXT("Two confirms start Free Play"), P->BlendRemaining > 0 && !P->bEnterDuel);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frames = 0]() mutable
    {
        if (P->IsHome() && ++Frames < 900) return false;
        TestTrue(TEXT("Free Play runs"), !P->IsHome() && !World->IsPaused() && !Game->IsDuel());
        P->ShowHome();
        TestTrue(TEXT("Free Play is focused on return"), P->GetHomePage() == E::Practice && P->GetHomeChoice() == C::FreePlayRow);
        P->Preferences = Original;
        P->ChooseHome(C::FreePlayRow);
        P->FinishEntry();
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFirstLaunchTest, "PaddleLeague.Menu.FirstLaunch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFirstLaunchTest::RunTest(const FString& Parameters)
{
    using C = APaddlePlayerController;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || !P->GetPawn() || Game->IsLan()) return false;
    const auto Original = P->Preferences;
    const auto Keys = P->Bindings;
    const auto Keyboard = P->KeyboardBindings;
    const FString Id = FGuid::NewGuid().ToString();
    const FString Career = TEXT("LaunchCareer-") + Id, Training = TEXT("LaunchTraining-") + Id;
    {
        // Point every save the detection reads at an empty profile.
        TGuardValue<FString> Slot(P->BindingsSlot, TEXT("LaunchTest-") + Id);
        TGuardValue<TArray<FString>> Progress(P->ProgressSlots, {Career, Training});
        const auto Launch = [&]
        {
            // What a new process does: load the profile, then open the menu with nothing remembered.
            if (P->IsHome())
            {
                P->HighlightHome(C::FreePlayRow);
                P->ChooseHome(C::FreePlayRow);
                P->FinishEntry();
            }
            P->Preferences = {};
            P->LoadSettings();
            P->HomePage = C::EHomePage::Main;
            P->HomeChoice = INDEX_NONE;
            P->ShowHome();
        };
        const auto HasCard = [&] { return P->PageRows(C::EHomePage::Main).Contains(C::StartCardRow); };

        Launch();
        TestTrue(TEXT("A new player starts on the card"), HasCard() && P->GetHomeChoice() == C::StartCardRow);
        TestEqual(TEXT("New players keep the fresh dead zone"), P->Preferences.DeadZonePercent, FPaddlePreferences::FreshDeadZone);
        TestTrue(TEXT("The first launch saves the profile"), UGameplayStatics::DoesSaveGameExist(P->BindingsSlot, 0));
        TapKey(*P, EKeys::Right);
        TestEqual(TEXT("Right reaches the dismiss button"), P->GetHomeChoice(), C::DismissCardRow);
        TapKey(*P, EKeys::Gamepad_DPad_Left);
        TestEqual(TEXT("Left returns to the card"), P->GetHomeChoice(), C::StartCardRow);

        // Played a match and a drill without touching the card: still a new player.
        UGameplayStatics::SaveGameToSlot(NewObject<UPaddleControllerSave>(), Career, 0);
        Launch();
        TestTrue(TEXT("The card survives a restart and a first match"), HasCard() && P->GetHomeChoice() == C::StartCardRow);
        TapKey(*P, EKeys::Down);
        TapKey(*P, EKeys::Enter);
        TestTrue(TEXT("Dismissing focuses Play"), !HasCard() && P->GetHomeChoice() == C::PlayRow);
        Launch();
        TestTrue(TEXT("A dismissed card stays away"), !HasCard() && P->GetHomeChoice() == C::PlayRow);

        // A profile from a build without the card. Defaults are not written, so the field is absent.
        auto* Old = NewObject<UPaddleControllerSave>();
        Old->Bindings.Append(Keys.GetData(), C::ControlCount);
        UGameplayStatics::SaveGameToSlot(Old, P->BindingsSlot, 0);
        Launch();
        TestTrue(TEXT("Saved preferences mean an existing player"), !HasCard() && P->GetHomeChoice() == C::PlayRow);
        UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
        Launch();
        TestTrue(TEXT("A career without preferences means an existing player"), !HasCard() && P->GetHomeChoice() == C::PlayRow);
        TestFalse(TEXT("No profile is written for them"), UGameplayStatics::DoesSaveGameExist(P->BindingsSlot, 0));
        UGameplayStatics::DeleteGameInSlot(Career, 0);
        UGameplayStatics::SaveGameToSlot(NewObject<UPaddleControllerSave>(), Training, 0);
        Launch();
        TestTrue(TEXT("Drill records mean an existing player"), !HasCard() && P->GetHomeChoice() == C::PlayRow);
        for (const FString& Name : {P->BindingsSlot, Career, Training}) UGameplayStatics::DeleteGameInSlot(Name, 0);
        Launch();
        TestTrue(TEXT("An empty profile shows the card again"), HasCard());
        P->ChooseHome(C::FreePlayRow);
        P->FinishEntry();
        UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
    }
    P->Preferences = Original;
    P->Bindings = Keys;
    P->KeyboardBindings = Keyboard;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFirstMatchTest, "PaddleLeague.Practice.FirstMatch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFirstMatchTest::RunTest(const FString& Parameters)
{
    using C = APaddlePlayerController;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !P->GetPawn<APaddleCar>() || !Game || !Game->GetBall() || Game->IsLan()) return false;
    const auto Original = P->Preferences;
    const FString Slot = P->BindingsSlot;
    const auto Map = P->GetSelectedMap();
    P->BindingsSlot = TEXT("FirstMatchTest-") + FGuid::NewGuid().ToString();
    P->ShowHome();
    SelectPracticeMap(*P, EPaddleMap::SplitGoals);
    // Once through to each choice on the last screen: skip to the menu, then play.
    for (const bool bPlay : {false, true})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            P->Preferences.bStartCard = true;
            P->Preferences.BotLevel = EPaddleBotLevel::Pro;
            P->HomePage = C::EHomePage::Main;
            P->HomeChoice = INDEX_NONE;
            P->ShowHome();
            return true;
        }));
        DriveTutorial(*this, P, C::StartCardRow);
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Frame = 0]() mutable
        {
            ++Frame;
            if (Frame == 24 && bPlay && FParse::Param(FCommandLine::Get(), TEXT("ControlScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("TutorialFirstMatch.png"), true, false);
            if (Frame < 30) return false;
            TestTrue(TEXT("The card's tutorial offers the first match"), P->OffersFirstMatch() && P->GetPauseChoice() == 0);
            const auto* Saved = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(P->BindingsSlot, 0));
            TestTrue(TEXT("Finishing retires the card for good"), Saved && !Saved->Preferences.bStartCard && !P->Preferences.bStartCard);
            TapKey(*P, bPlay ? EKeys::Enter : EKeys::Escape);
            if (!bPlay)
            {
                TestTrue(TEXT("Back skips to the menu"), P->IsHome() && !Game->IsDuel() && !Game->InTutorial()
                    && P->GetHomeChoice() == C::PlayRow && P->GetSelectedMap() == EPaddleMap::SplitGoals);
                return true;
            }
            TestTrue(TEXT("Confirm starts a Rookie duel on the player's court"), !P->IsHome() && !P->IsControlsMenuOpen()
                && !World->IsPaused() && Game->IsDuel() && !Game->InTutorial() && Game->GetBot()
                && Game->GetBot()->BotLevel == EPaddleBotLevel::Rookie && P->GetSelectedMap() == EPaddleMap::SplitGoals);
            TestTrue(TEXT("The HUD names a Rookie"), P->GetBotLevel() == EPaddleBotLevel::Rookie);
            const auto* After = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(P->BindingsSlot, 0));
            TestTrue(TEXT("The chosen level is kept"), P->Preferences.BotLevel == EPaddleBotLevel::Pro
                && After && After->Preferences.BotLevel == EPaddleBotLevel::Pro);
            Game->ReturnToTraining();
            P->StartBotMatch();
            TestTrue(TEXT("A rematch stays on Rookie"), Game->GetBot() && Game->GetBot()->BotLevel == EPaddleBotLevel::Rookie);
            Game->ReturnToTraining();
            P->ShowHome();
            TestTrue(TEXT("The menu opens at the top without the card"), P->GetHomePage() == C::EHomePage::Main
                && P->GetHomeChoice() == C::PlayRow);
            P->StartBotMatch();
            TestTrue(TEXT("The next match uses the chosen level"), Game->GetBot() && Game->GetBot()->BotLevel == EPaddleBotLevel::Pro);
            Game->ReturnToTraining();
            return true;
        }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (!P->IsHome()) P->ShowHome();
        UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
        P->BindingsSlot = Slot;
        P->Preferences = Original;
        SelectPracticeMap(*P, Map);
        P->ChooseHome(C::FreePlayRow);
        P->FinishEntry();
        return true;
    }));
    // The lessons leave ball cam on. The next test expects car cam.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        if (P->GetPawn<APaddleCar>()->IsBallCameraActive()) TapKey(*P, EKeys::V);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World,.1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleArcadeTest, "PaddleLeague.Menu.ArcadeMaps",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleArcadeTest::RunTest(const FString& Parameters)
{
    using C = APaddlePlayerController;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !P->GetPawn() || !Game || !Game->GetBall() || Game->IsLan()) return false;
    const auto Map = P->GetSelectedMap();
    P->ShowHome();
    SelectPracticeMap(*P, EPaddleMap::Reshuffle);
    const uint32 Seed = Game->GetArena()->GetLayoutSeed();
    const auto Saved = P->Preferences.OfflineMap;
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Stage = 0, Frames = 0]() mutable
    {
        const TPair<int32, EPaddleMap> Arcade[] = {{C::RaisedGoalsRow, EPaddleMap::RaisedGoals},
            {C::SplitGoalsRow, EPaddleMap::SplitGoals}, {C::ReshuffleRow, EPaddleMap::Reshuffle}};
        if (++Frames > 1500)
        {
            AddError(TEXT("Arcade match did not start"));
            return true;
        }
        if (P->BlendRemaining > 0) return false;
        if (!P->IsHome())
        {
            const auto& [Row, Wanted] = Arcade[Stage];
            TestTrue(TEXT("The arcade row starts a duel on its map"), Game->IsDuel() && Game->GetBot() && P->GetSelectedMap() == Wanted);
            P->RequestHome();
            TapKey(*P, EKeys::Right);
            TapKey(*P, EKeys::Enter);
            TestTrue(TEXT("The menu returns to the same row"), P->IsHome() && P->GetHomePage() == C::EHomePage::Arcade && P->GetHomeChoice() == Row);
            TestTrue(TEXT("The player's own court is back"), P->GetSelectedMap() == EPaddleMap::Reshuffle
                && Game->GetArena()->GetLayoutSeed() == Seed && P->Preferences.OfflineMap == Saved);
            if (++Stage == UE_ARRAY_COUNT(Arcade))
            {
                SelectPracticeMap(*P, Map);
                P->ChooseHome(C::FreePlayRow);
                P->FinishEntry();
                return true;
            }
        }
        P->HighlightHome(Arcade[Stage].Key);
        TapKey(*P, EKeys::Enter);
        return false;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleOfflineTeamsTest, "PaddleLeague.Menu.OfflineTeams",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleOfflineTeamsTest::RunTest(const FString& Parameters)
{
    using C = APaddlePlayerController;
    {
        UWorld* World = AutomationCommon::GetAnyGameWorld();
        auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
        if (!P || !P->GetPawn() || P->IsLan()) return false;
        P->ShowHome();
        P->HighlightHome(C::DoublesRow);
        TapKey(*P, EKeys::Enter);
    }
    // Each level has its own world, controller and game state, so look them up on every step.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([this, Stage = 0, Began = FPlatformTime::Seconds()]() mutable
    {
        if (FPlatformTime::Seconds() - Began > 60.)
        {
            AddError(FString::Printf(TEXT("Offline teams timed out in stage %d"), Stage));
            return true;
        }
        UWorld* World = AutomationCommon::GetAnyGameWorld();
        auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
        auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
        if (!P || !P->GetPawn() || !Game || !World->HasBegunPlay()) return false;
        auto* State = World->GetGameState<APaddleLanState>();
        const auto Next = [&] { ++Stage; Began = FPlatformTime::Seconds(); };
        switch (Stage)
        {
        case 0:
        {
            if (!State || !P->InLobby() || !State->Lobby.Players[0].bLoaded) return false;
            const auto& Lobby = State->Lobby;
            TestTrue(TEXT("The lobby opens as a full 2v2 with three bots"), Lobby.bDoubles && !Lobby.bUneven && Lobby.Count() == 4
                && Lobby.Humans() == 1 && Lobby.TeamSize(false) == 2 && Lobby.TeamSize(true) == 2);
            TestTrue(TEXT("The saved bot level and court carry over"), Lobby.Difficulty == P->Preferences.BotLevel
                && Lobby.Map == P->Preferences.OfflineMap);
            TestTrue(TEXT("No connection is opened"), World->GetNetMode() == NM_Standalone && !P->IsPrivateMatch());
            // A different saved level and court reach the lobby as well, without writing to the player's profile.
            const auto Saved = P->Preferences;
            P->Preferences.BotLevel = EPaddleBotLevel::Pro;
            P->Preferences.OfflineMap = EPaddleMap::SplitGoals;
            P->bSeatedBots = false;
            P->SeatBots();
            P->Preferences = Saved;
            TestTrue(TEXT("Another level and court"), Lobby.Difficulty == EPaddleBotLevel::Pro && Lobby.Map == EPaddleMap::SplitGoals
                && Lobby.Count() == 4);
            Next();
            return false;
        }
        case 1:
            if (!State->Lobby.Players[0].bLoaded) return false;
            // Ready is focused, so one more confirm starts the match.
            TapKey(*P, EKeys::Enter);
            TestTrue(TEXT("Ready starts the match"), Game->IsDuel());
            Next();
            return false;
        case 2:
            if (Game->GetPhase() != EDuelPhase::Playing) return false;
            for (int32 I = 1; I < 4; ++I)
                TestTrue(TEXT("Three Pro bots drive"), IsValid(State->Cars[I]) && State->Cars[I]->IsBotDriver()
                    && State->Cars[I]->BotLevel == EPaddleBotLevel::Pro);
            TestTrue(TEXT("Played on the chosen court"), Game->GetArena()->GetMap() == EPaddleMap::SplitGoals);
            P->RequestHome();
            P->ChooseHome(1);
            Next();
            return false;
        case 3:
            // Automated sessions do not open the menu by themselves.
            if (State) return false;
            P->ShowHome();
            TestTrue(TEXT("The menu returns to 2v2"), P->GetHomePage() == C::EHomePage::Bots && P->GetHomeChoice() == C::DoublesRow);
            // The address PlayTeams.cmd starts with.
            UGameplayStatics::OpenLevel(P, TEXT("/Engine/Maps/Entry"), true, TEXT("TeamPractice"));
            Next();
            return false;
        case 4:
            if (!State || !P->InLobby() || !State->Lobby.Players[0].bLoaded) return false;
            TestTrue(TEXT("PlayTeams still opens an empty 1v1 lobby"), State->Lobby.Count() == 1 && !State->Lobby.bDoubles);
            TapKey(*P, EKeys::Escape);
            if (P->InLobby()) P->LeaveNetworkMatch();
            Next();
            return false;
        default:
            if (State) return false;
            P->ShowHome();
            TestTrue(TEXT("A lobby opened outside the menu leaves the focus at the top"), P->GetHomeChoice() == C::PlayRow);
            P->ChooseHome(C::FreePlayRow);
            P->FinishEntry();
            return true;
        }
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHomeViewsTest, "PaddleLeague.Menu.HomeViews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Captures every home page and clicks through them. Needs -MenuScreens and rendering.
bool FPaddleHomeViewsTest::RunTest(const FString& Parameters)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("MenuScreens"))) return true;
    using C = APaddlePlayerController;
    using E = C::EHomePage;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<C>(World->GetFirstPlayerController()) : nullptr;
    if (!P || !P->GetPawn() || P->IsLan()) return false;
    const auto Original = P->Preferences;
    const FString Slot = P->BindingsSlot;
    P->BindingsSlot = TEXT("HomeViewsTest-") + FGuid::NewGuid().ToString();
    P->Preferences.bShowFPS = false;
    P->Preferences.bStartCard = true;
    P->HomePage = E::Main;
    P->HomeChoice = INDEX_NONE;
    P->ShowHome();
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Shot = 0, Frame = 0]() mutable
    {
        const auto Click = [P](double X, double Y)
        {
            auto& Slate = FSlateApplication::Get();
            const auto Window = Slate.FindWidgetWindow(P->ControlsMenu.ToSharedRef());
            if (!Window.IsValid()) return;
            const auto& G = P->ControlsMenu->GetCachedGeometry();
            const FVector2D Size(G.GetLocalSize());
            const double Scale = FMath::Min(Size.X/1280.,Size.Y/720.);
            // Negative X is measured in from the right, also on ultrawide windows.
            const auto Point = G.LocalToAbsolute(FVector2D(X < 0 ? Size.X/Scale + X : X, Size.Y/Scale*.5 + Y - 360)*Scale);
            const auto Path = Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()});
            const TSet<FKey> Held = {EKeys::LeftMouseButton};
            Slate.RoutePointerDownEvent(Path,FPointerEvent(0,Point,Point,Held,EKeys::LeftMouseButton,0,{}));
            Slate.RoutePointerUpEvent(Path,FPointerEvent(0,Point,Point,TSet<FKey>{},EKeys::LeftMouseButton,0,{}));
        };
        const auto At = [&](const TCHAR* What, E Page, int32 Row)
        {
            TestTrue(FString::Printf(TEXT("%s (page %d, row %d)"), What, int32(P->GetHomePage()), P->GetHomeChoice()),
                P->OnHomePage() && P->GetHomePage() == Page && P->GetHomeChoice() == Row);
        };
        const TCHAR* Names[] = {TEXT("HomeFirstLaunch"), TEXT("HomeFirstLaunchDismiss"), TEXT("HomeMain"), TEXT("HomePlay"),
            TEXT("HomeChampionship"), TEXT("HomePlayAgain"), TEXT("HomeBots"), TEXT("HomeArcade"), TEXT("HomePractice"),
            TEXT("HomePracticePad"), TEXT("HomeMainPad"), TEXT("HomeQuickFPS"), TEXT("HomeQuickDuel")};
        ++Frame;
        if (Frame == (Shot ? 12 : 60)) FScreenshotRequest::RequestScreenshot(FString(Names[Shot]) + TEXT(".png"), true, false);
        if (Frame < (Shot ? 18 : 66)) return false;
        Frame = 0;
        switch (Shot++)
        {
        case 0:
            At(TEXT("Card focused"), E::Main, C::StartCardRow);
            TapKey(*P, EKeys::Gamepad_LeftShoulder);
            TapKey(*P, EKeys::One);
            TestTrue(TEXT("No hidden shortcuts under the card"), P->BlendRemaining <= 0);
            P->HighlightHome(C::DismissCardRow);
            return false;
        case 1:
            Click(220,315);
            At(TEXT("Click dismisses the card"), E::Main, C::PlayRow);
            return false;
        case 2:
            Click(220,284);
            At(TEXT("Click opens Play"), E::Play, C::ChampionshipRow);
            return false;
        case 3:
            Click(220,293);
            TestTrue(TEXT("Click opens Championship"), P->ChampionshipMenu.IsValid());
            return false;
        case 4:
            TapKey(*P, EKeys::Escape);
            At(TEXT("Esc returns to Championship"), E::Play, C::ChampionshipRow);
            return false;
        case 5:
            Click(220,349);
            At(TEXT("Click opens Against bots"), E::Bots, C::DuelRow);
            P->HighlightHome(C::BotLevelRow);
            return false;
        case 6:
        {
            const auto Level = P->Preferences.BotLevel;
            Click(84,405);
            Click(360,405);
            Click(360,405);
            TestTrue(TEXT("The arrows change the level"), int32(P->Preferences.BotLevel) == (int32(Level)+1) % int32(EPaddleBotLevel::Count));
            Click(220,461);
            At(TEXT("Click goes back to Play"), E::Play, C::BotsRow);
            Click(220,461);
            At(TEXT("Click opens Arcade maps"), E::Arcade, C::RaisedGoalsRow);
            return false;
        }
        case 7:
            Click(220,517);
            At(TEXT("Click goes back to Play again"), E::Play, C::ArcadeRow);
            Click(220,517);
            At(TEXT("Click goes back to the top"), E::Main, C::PlayRow);
            Click(220,338);
            At(TEXT("Click opens Practice"), E::Practice, C::FreePlayRow);
            return false;
        case 8:
            TapKey(*P, EKeys::Gamepad_DPad_Down);
            return false;
        case 9:
            TapKey(*P, EKeys::Gamepad_FaceButton_Right);
            At(TEXT("Controller returns to the shortcuts"), E::Main, C::PracticeRow);
            return false;
        case 10:
            Click(-220,62);
            TestTrue(TEXT("The player name opens Career"), P->IsViewingCareer());
            TapKey(*P, EKeys::Escape);
            P->Preferences.bShowFPS = true;
            return false;
        case 11:
            Click(-348,164);
            if (!TestTrue(TEXT("Click into Free Play with FPS visible"), P->BlendRemaining > 0 && !P->bEnterDuel)) return true;
            P->FinishEntry();
            P->ShowHome();
            TapKey(*P, EKeys::Escape);
            P->Preferences.bShowFPS = false;
            return false;
        default:
            Click(-154,128);
            if (!TestTrue(TEXT("Click into the duel"), P->BlendRemaining > 0 && P->bEnterDuel)) return true;
            P->FinishEntry();
            P->ShowHome();
            UGameplayStatics::DeleteGameInSlot(P->BindingsSlot, 0);
            P->BindingsSlot = Slot;
            P->Preferences = Original;
            P->ChooseHome(C::FreePlayRow);
            P->FinishEntry();
            return true;
        }
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFreePlayBoostTest, "PaddleLeague.Practice.FreePlayBoost",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFreePlayBoostTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || Game->IsDuel() || Game->InGuidedPractice()) return false;
    const FPaddlePreferences Saved = Player->Preferences;
    // Boost for half a second from a reset, with the switch on (the default) and then off.
    for (const bool bUnlimited : {true, false})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            Player->Preferences = {};
            Player->Preferences.bFreePlayUnlimitedBoost = bUnlimited;
            Game->ResetPractice(*Car);
            SendKey(*Player, EKeys::LeftShift, IE_Pressed);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.5f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            SendKey(*Player, EKeys::LeftShift, IE_Released);
            const double Charge = Car->GetBoostCharge();
            AddInfo(FString::Printf(TEXT("Free Play boost %s: %.1f after 0.5 s"), bUnlimited ? TEXT("unlimited") : TEXT("limited"), Charge));
            if (bUnlimited) TestEqual(TEXT("Unlimited Free Play boost starts full and stays full"), Charge, APaddleCar::MaxBoost);
            else TestTrue(TEXT("Limited Free Play boost starts at the normal charge and drains"), Charge < APaddleCar::StartingBoost);
            return true;
        }));
    }
    // A duel keeps its own rule, even with the Free Play switch on.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        Player->Preferences = {};
        Game->ResetPractice(*Car);
        Game->StartDuel();
        TestTrue(TEXT("A duel starts"), Game->IsDuel());
        TestFalse(TEXT("A duel does not inherit unlimited boost"), Car->HasUnlimitedBoost());
        Game->ReturnToTraining();
        TestTrue(TEXT("Back in Free Play, unlimited boost returns"), Car->HasUnlimitedBoost() && Car->GetBoostCharge() == APaddleCar::MaxBoost);
        Player->Preferences = Saved;
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleOtherCarSoundTest, "PaddleLeague.Practice.OtherCarSound",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleOtherCarSoundTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || Game->IsDuel() || Game->InGuidedPractice()) return false;
    const FPaddleSoundInputs* Sound = &Car->CourtAudio->Inputs.Get();
    TestTrue(TEXT("Free Play has no other cars to hear"), Sound->Others[0].Fade.Load() == 0 && !Car->HeardCars[0].IsValid());
    Game->StartDuel();
    Game->SkipIntroduction(); // Measure the bot from the regular kickoff countdown.
    APaddleCar* Bot = Game->GetBot();
    if (!TestNotNull(TEXT("Opponent spawned"), Bot)) return false;
    // The bot drives off at kickoff. Its engine joins the player's mixer in the first slot, faded by distance.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = World->GetTimeSeconds()]
    {
        const bool bMoving = Game->GetPhase() == EDuelPhase::Playing && Bot->GetVelocity().Size() > 400.;
        if (!bMoving && World->GetTimeSeconds() - Began < 8.) return false;
        const auto& Slot = Sound->Others[0];
        AddInfo(FString::Printf(TEXT("Bot heard at fade %.2f, pan %.2f, speed %.2f, throttle %.2f"),
            Slot.Fade.Load(), Slot.Pan.Load(), Slot.Speed.Load(), Slot.Throttle.Load()));
        TestTrue(TEXT("The bot drives off"), bMoving);
        TestTrue(TEXT("The bot's engine has the first slot"), Car->HeardCars[0].Get() == Bot && Slot.Fade.Load() >= .4f
            && Slot.Speed.Load() > .1f && Slot.Throttle.Load() > 0);
        TestTrue(TEXT("The other slots stay silent"), Sound->Others[1].Fade.Load() == 0 && Sound->Others[2].Fade.Load() == 0);
        // A jump the bot's own step made is heard once.
        Bot->bHasJumped = true;
        Bot->bHeardJump = false;
        Car->UpdateOtherCarSounds(true);
        TestTrue(TEXT("The bot's jump reaches the mixer"), Sound->Others[0].Jump.Load() == 1.f);
        Bot->bHasJumped = Bot->bHeardJump = false;
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        Game->ReturnToTraining();
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.1f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TestTrue(TEXT("Back in Free Play the slot falls silent"), Sound->Others[0].Fade.Load() == 0);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGoalTintTest, "PaddleLeague.Practice.GoalLineTint",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGoalTintTest::RunTest(const FString& Parameters)
{
    // The rule on every map: the depth past the plane, only inside a goal mouth, whole when the goal counts.
    constexpr double R = APaddleBall::Radius, Line = APaddleArena::GoalLine;
    const auto Depth = [](double X, double Y, double Z, EPaddleMap Map) { return APaddleBall::GoalTintDepth({X, Y, Z}, Map); };
    TestEqual(TEXT("A ball short of the line is plain"), Depth(Line - R - 1, 0, R, EPaddleMap::Standard), 0.);
    TestEqual(TEXT("A ball centred on the line is half tinted"), Depth(Line, 0, R, EPaddleMap::Standard), R, .001);
    TestEqual(TEXT("The orange goal tints the same way"), Depth(-Line - 30, 0, R, EPaddleMap::Standard), R + 30, .001);
    for (const EPaddleMap Map : {EPaddleMap::Standard, EPaddleMap::RaisedGoals, EPaddleMap::SplitGoals})
    {
        const FPaddleGoal Goal = APaddleArena::GoalAt(Map, 1);
        const FVector Scored(Line + R + 1, Goal.CenterY, Goal.Base + APaddleArena::GoalHeight * .5);
        TestEqual(TEXT("A ball that scores is fully tinted"), APaddleBall::GoalTintDepth(Scored, Map), 2. * R);
        TestTrue(TEXT("Full tint matches the scoring rule"), APaddleGameMode::IsBallScored(Scored, Map));
        TestEqual(TEXT("Beside the goal mouth the ball stays plain"),
            Depth(Line, Goal.CenterY + Goal.HalfWidth + 40, Goal.Base + R, Map), 0.);
    }
    TestEqual(TEXT("Under a raised goal the ball stays plain"),
        Depth(Line, 0, APaddleArena::RaisedGoalBase - R, EPaddleMap::RaisedGoals), 0.);

    // In the world: a ball dropped onto the goal line shows a cap of about half the ball, in the goal's colour.
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Player = World ? World->GetFirstPlayerController() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball || Game->IsDuel()) return false;
    const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("GoalTintScreens"));
    for (const double Over : {0., R * .6})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
        {
            // From the side, where the line through the ball is easy to see.
            Car->ResetTo(FTransform(FRotator(0, 62, 0), FVector(Line - 700, -1300, APaddleCar::RestMassHeight)));
            Ball->ResetTo(FVector(Line + Over, 0, R + 1));
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .4f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            const double Shown = Ball->GetGoalTint();
            AddInfo(FString::Printf(TEXT("Ball %.0f cm past the line: tint %.1f cm deep"), Over, Shown));
            TestTrue(TEXT("The tint covers the part past the line"), FMath::IsNearlyEqual(Shown, R + Over, 6.));
            if (bShots) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GoalTint%.0f.png"), Over), true, false);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, .2f));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=]
    {
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}

#endif

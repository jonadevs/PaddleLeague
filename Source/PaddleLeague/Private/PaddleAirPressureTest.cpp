#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleCar.h"
#include "PaddleBall.h"
#include "PaddleScript.h"
#include "PaddleGameMode.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleAirPressureTest, "PaddleLeague.AirPressure.Motion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleAirPressureTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Car = PC ? Cast<APaddleCar>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Car"), Car)) return false;
    auto* Mesh = Car->AirPressure.Get();
    if (!TestNotNull(TEXT("Air pressure material"), Mesh->GetMaterial(0))) return false;
    TestFalse(TEXT("No movement collision"), Mesh->IsCollisionEnabled());
    using EKind = APaddleCar::EPressure;
    const FTransform Start = Car->GetActorTransform();
    for (int32 Hz : {30, 60, 120})
    {
        const double Dt = 1. / Hz;
        Car->ResetTo(Start);
        for (auto& Wheel : Car->Wheels)
        {
            Wheel.bContact = true;
            Wheel.Point = FVector(100.,0.,700.);
            Wheel.Normal = FVector::RightVector;
        }
        Car->QueueSurfaceWave(FQuat::Identity, 1., EKind::Takeoff);
        Car->UpdateAirPressure(Dt);
        TestTrue(TEXT("One visible batch"), Mesh->IsVisible() && Mesh->GetNumSections() == 1);
        if (!Car->Waves.IsEmpty())
            TestTrue(TEXT("Aligned with wall"), Car->Waves[0].Frame.GetUnitAxis(EAxis::Z).Equals(FVector::RightVector));
        Car->PendingWaves.Add({EKind::AirJump, Start, 1.});
        Car->UpdateAirPressure(Dt);
        TestEqual(TEXT("Rapid second jump keeps both waves"), Car->Waves.Num(), 2);
        for (int32 I = 0; I <= Hz / 4; ++I) Car->UpdateAirPressure(Dt);
        TestFalse(TEXT("Pressure dissipated"), Mesh->IsVisible());

        Car->PendingWaves.Add({EKind::Stall, FTransform::Identity, 1.});
        Car->UpdateAirPressure(Dt);
        TestTrue(TEXT("Stall draws pressure without flip torque"), Mesh->IsVisible());
        constexpr int32 Strip = 2 * (32 + 1);
        if (Car->AirVertices.Num() >= 4 * Strip)
        {
            const FVector Left = Car->AirVertices[32], Right = Car->AirVertices[32 + 2 * Strip];
            TestTrue(TEXT("Stall streaks mirror each other"), Left.Y < 0 && Right.Equals(FVector(Left.X, -Left.Y, Left.Z)));
        }
        Car->UpdateAirPressure(.21);
        TestFalse(TEXT("Stall dissipates"), Mesh->IsVisible());

        Car->ResetNoticeSteps = Car->ResetNoticeDuration;
        Car->UpdateAirPressure(Dt);
        TestTrue(TEXT("Confirmed reset lights the underbody"), Mesh->IsVisible());
        Car->ResetNoticeSteps -= PaddlePhysics::StepsFor(.30);
        Car->UpdateAirPressure(Dt);
        TestTrue(TEXT("Pulse ends before the HUD notice"), !Mesh->IsVisible() && Car->ResetNotice() > 0);
        Car->ResetNoticeSteps = 0;

        Car->bFlipping = true;
        Car->FlipTorque = FVector(-1.,0.,0.);
        for (int32 I = 0; I <= Hz / 5; ++I)
        {
            Car->PresentationRoot->SetRelativeRotation(FQuat(FVector::ForwardVector, -7. * I * Dt));
            Car->UpdateAirPressure(Dt);
        }
        TestTrue(TEXT("Roll draws a short history"), Mesh->IsVisible() && Car->Sweep.Num() <= .16 * Hz + 2);
        Car->bCancelSweep = true;
        for (int32 I = 0; I <= Hz / 5; ++I) Car->UpdateAirPressure(Dt);
        TestFalse(TEXT("Cancel drains the arc"), Mesh->IsVisible());
        Car->QueueSurfaceWave(FQuat::Identity, .8, EKind::Landing);
        Car->UpdateAirPressure(Dt);
        TestTrue(TEXT("Touchdown visible"), Mesh->IsVisible());
        Car->PresentationRoot->SetRelativeRotation(FQuat::Identity);
        Car->ResetTo(Start);
        TestTrue(TEXT("Reset clears the batch"), !Mesh->IsVisible() && Car->Sweep.IsEmpty() && Car->Waves.IsEmpty());
    }
    return !HasAnyErrors();
}

namespace
{
    // At 60 fps, record the same takeoff followed by a neutral, side, front or diagonal second press.
    class FAirPressureReview : public IAutomationLatentCommand
    {
        APaddleGameMode& Game;
        APlayerController& PC;
        APaddleCar& Car;
        ACameraActor* Camera;
        int32 Frame = -30;
        const FString Folder = FPaths::ProjectSavedDir() / TEXT("AirPressure");

        void Key(const FKey& Button, bool bDown)
        {
            PC.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                Button, bDown ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
        }

    public:
        FAirPressureReview(APaddleGameMode& Mode, APlayerController& Player, APaddleCar& Pawn)
            : Game(Mode), PC(Player), Car(Pawn)
        {
            Game.ResetPractice(Car);
            Camera = Game.GetWorld()->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            Camera->GetCameraComponent()->SetPostProcessBlendWeight(0.f);
            Camera->GetCameraComponent()->SetFieldOfView(65.f);
            IFileManager::Get().MakeDirectory(*Folder, true);
        }

        bool Update() override
        {
            if (++Frame < 0) return false;
            const int32 Take = Frame / 110;
            const int32 T = Frame % 110;
            if (Take == 6)
            {
                PC.SetViewTarget(&Car);
                Camera->Destroy();
                Game.ResetPractice(Car);
                return true;
            }
            if (T == 0)
            {
                Game.ResetPractice(Car);
                if (Take == 4) Car.ResetTo(Car.PlacementFor(FVector(-1400.,0.,370.), 0.));
            }
            if (Take != 4 && (T == 12 || T == 23 || T == 30 || T == 34)) Key(EKeys::E, T == 12 || T == 30);
            if (T == 28 || T == 34)
            {
                if (Take & 1) Key(EKeys::D, T == 28);
                if (Take & 2) Key(EKeys::W, T == 28);
                if (Take == 5) Key(EKeys::Q, T == 28);
            }
            if (Take != 3)
            {
                const FVector Target = Car.GetActorLocation();
                const FVector Eye = Target + (Take == 2 ? FVector(-210.,-260.,85.) : FVector(-340.,0.,90.));
                Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
                PC.SetViewTarget(Camera);
            }
            else PC.SetViewTarget(&Car);
            if (Take == 4 ? (T >= 61 && T <= 76) : (T == 18 || (T >= 33 && T <= 55 && T % 3 == 0)))
                FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("Take%d-%03d.png"), Take, T), false, false);
            return false;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleAirPressureReviewTest, "PaddleLeague.AirPressure.Review",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleAirPressureReviewTest::RunTest(const FString& Parameters)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("AirPressureScreens"))) return true;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Car = PC ? Cast<APaddleCar>(PC->GetPawn()) : nullptr;
    if (!Game || !Car) return false;
    auto* Mesh = Car->AirPressure.Get();
    if (!Mesh || !Mesh->GetMaterial(0)) return false;
    Mesh->GetMaterial(0)->EnsureIsComplete();
    ADD_LATENT_AUTOMATION_COMMAND(FAirPressureReview(*Game, *PC, *Car));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleResetPulseTest, "PaddleLeague.AirPressure.Reset",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FCheckResetPulse, TFunction<bool()>, Check);
bool FCheckResetPulse::Update() { return Check(); }

bool FPaddleResetPulseTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Car = PC ? Cast<APaddleCar>(PC->GetPawn()) : nullptr;
    if (!Game || !Car || !Game->GetBall()) return false;
    Game->ResetPractice(*Car);
    const FVector Pin(-1800., -900., 900.);
    const FQuat Turn = FRotator(0., 0., 180.).Quaternion();
    const FTransform Contact(Turn, Pin - FVector(8.75,0.,95.) - Turn.RotateVector(Car->MassOffset()));
    const FTransform Away(Turn, Contact.GetLocation() - FVector(0.,0.,105.));
    const auto Script = MakeShared<FPaddleScript>();
    Script->Steps = 118;
    Script->Setup = [Away, Pin](APaddleGameMode&, APaddleCar& Driver, APaddleCar*, APaddleBall& Ball)
    {
        Driver.PlaceInStep(Away);
        Ball.ResetInStep(Pin);
    };
    // Two identical wheel contacts, with a neutral second jump spent only before the latter.
    Script->Act = [Pin, Contact, Away](int64 Step, APaddleGameMode&, APaddleCar& Driver, APaddleCar*, APaddleBall& Ball)
    {
        auto* Body = Driver.GetStepBody();
        PaddlePhysics::Teleport(*Ball.GetStepBody(), FTransform(Pin));
        if (Step == 16 || Step == 68) PaddlePhysics::Teleport(*Body, Contact);
        if (Step == 19) PaddlePhysics::Teleport(*Body, Away);
        if (Step == 70) Body->SetV(FVector(0.,0.,-430.));
    };
    Script->Player = [](int64 Step, const FPaddleTraceRow*)
    {
        FPaddleControls Controls;
        Controls.bJumpHeld = Step == 29;
        return Controls;
    };
    ACameraActor* Camera = nullptr;
    const FString Folder = FPaths::ProjectSavedDir() / TEXT("ResetPulse");
    if (FParse::Param(FCommandLine::Get(), TEXT("ResetScreens")))
    {
        Camera = World->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        Camera->GetCameraComponent()->SetFieldOfView(57.f);
        const FVector Target = Pin - FVector(0.,0.,80.);
        const FVector Eye = Target + FVector(-385., -217., 94.);
        Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
        PC->SetViewTarget(Camera);
        IFileManager::Get().MakeDirectory(*Folder, true);
    }
    Game->RunScript(Script);
    ADD_LATENT_AUTOMATION_COMMAND(FCheckResetPulse([this, Game, PC, Car, Script, Camera, Folder, Frame = 0, Began = FPlatformTime::Seconds()]() mutable
    {
        if (!Script->bDone && FPlatformTime::Seconds() - Began < 120.)
        {
            if (Camera && Car->ResetNotice() > .62f)
                FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("Pulse%02d.png"), Frame++), false, false);
            return false;
        }
        if (Camera)
        {
            PC->SetViewTarget(Car);
            Camera->Destroy();
        }
        if (!Script->bDone)
        {
            AddError(TEXT("Reset scenario timed out"));
            return true;
        }
        const auto& Rows = Script->Trace;
        TestTrue(TEXT("Unspent contact stays quiet"), Rows[16].Car.WheelContacts >= 3 && Rows[16].Car.ResetNotice == 0);
        TestTrue(TEXT("Second contact restores a spent flip"), !Rows[67].Car.bFlipAvailable &&
            Rows[68].Car.bFlipAvailable && Rows[68].Car.ResetNotice == 1);
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}
#endif

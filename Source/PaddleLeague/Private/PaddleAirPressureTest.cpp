#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleCar.h"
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
            if (Take == 5)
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
            if (Take < 4 && (T == 12 || T == 23 || T == 30 || T == 34)) Key(EKeys::E, T == 12 || T == 30);
            if (T == 28 || T == 34)
            {
                if (Take & 1) Key(EKeys::D, T == 28);
                if (Take & 2) Key(EKeys::W, T == 28);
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
#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleBoost.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSunburstTest, "PaddleLeague.Sunburst.Motion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSunburstTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Car = PC ? Cast<APaddleCar>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Car"), Car)) return false;
    const bool bActive = PaddleBoost::Equipped(World, Car->GetVisualLayout().bKestrel).Kind != PaddleBoost::EKind::Stock;
    Car->UpdateBoostVisuals(.1f, true);
    TestEqual(TEXT("Selected boost is active"), Car->BoostFX && Car->BoostFX->IsComponentTickEnabled(), bActive);
    for (UStaticMeshComponent* Plume : Car->GetBoostPlumes())
        TestEqual(TEXT("Stock cones exclusive"), Plume->IsVisible(), !bActive);
    Car->ResetPresentation();
    if (!bActive || !Car->BoostFX) return !HasAnyErrors();
    auto& Jet = *Car->BoostFX;
    TestNotNull(TEXT("Boost material"), Jet.GetMaterial(0));
    TestTrue(TEXT("Active style matches selected effect"),
        Jet.Kind() == PaddleBoost::Equipped(World, Car->GetVisualLayout().bKestrel).Kind);
    Jet.bBike = Car->IsBike();
    FVector Offset = Car->MassOffset();
    Offset.Z -= Car->BodyRideHeight() - Car->RideHeight;
    const double Rear = PaddleBoost::Rear(Car->GetVisualLayout());
    for (int32 Hz : {30, 60, 120})
    {
        Jet.Reset();
        const double Dt = 1. / Hz;
        auto Roll = [&](int32 Frame, bool bHeld)
        {
            const FQuat Q(FVector::ForwardVector, UE_TWO_PI * Frame / Hz);
            const FVector Mass(2300. * Dt * Frame, 0, 700);
            Jet.Advance(FTransform(Q, Mass - Q.RotateVector(Offset)), FVector(2300,0,0), Rear, false, Dt, bHeld);
            return Jet.Last->Centre - Mass;
        };
        const FVector Start = Roll(0, true);
        TestTrue(TEXT("Both heads ignite on tap"), Jet.Heat > 0 && Jet.Particles.Num() == 4);
        TestTrue(TEXT("Full-width head leaves a 16 cm gap"), FMath::IsNearlyEqual(Start.X + Car->MassOffset().X + 13, Rear - 16, .01));
        Roll(1, false);
        for (int32 I = 2; I <= Hz; ++I)
        {
            TestTrue(TEXT("Stable through roll"), Roll(I, true).Equals(Start, .001) && Jet.Last->Right.Equals(FVector::RightVector, .001));
            TestTrue(TEXT("Bounded pool"), Jet.Particles.Num() <= 78);
        }
        TestTrue(TEXT("Full wake at speed"), Jet.Particles.Num() > 57 && Jet.Heat == 1.);
        for (int32 I = 1; I <= FMath::CeilToInt(.30 * Hz); ++I) Roll(Hz + I, false);
        TestTrue(TEXT("Release drains the wake"), Jet.Particles.IsEmpty() && Jet.Heat == 0);
        Roll(Hz * 2, true);
        Jet.Advance(FTransform::Identity, FVector::ZeroVector, Rear, true, Dt, false);
        TestTrue(TEXT("Teleport clears old particles"), Jet.Particles.IsEmpty() && Jet.Heat == 0);
        Jet.Reset();
        for (int32 I = 0; I <= Hz; ++I)
        {
            const FQuat Q(FVector::RightVector, UE_PI * I / Hz);
            Jet.Advance(FTransform(Q), FVector::ZeroVector, Rear, false, Dt, true);
            TestTrue(TEXT("Continuous over vertical"), Jet.Last->Right.Equals(FVector::RightVector, .001));
        }
    }
    Jet.Update(*Car, .016, true);
    TestTrue(TEXT("One visible batch"), Jet.IsVisible() && Jet.GetNumSections() == 1);
    Car->ResetPresentation();
    TestTrue(TEXT("Reset hides active fire"), !Jet.IsVisible() && Jet.Particles.IsEmpty());
    return !HasAnyErrors();
}

// Drive the real car using the normal boost input. Pin only the review camera
// for the close-ups, then hand back to gameplay for the jump and roll.
namespace
{
    class FSunburstReview : public IAutomationLatentCommand
    {
        FAutomationTestBase& Test;
        APaddleGameMode& Game;
        APlayerController& PC;
        APaddleCar& Car;
        ACameraActor* Camera;
        int32 Frame = -30;
        const FString Folder = FPaths::ProjectSavedDir() / TEXT("Sunburst");
        const bool bMovie = FParse::Param(FCommandLine::Get(), TEXT("SunburstMovie"));

        void Key(const FKey& Button, bool bDown)
        {
            PC.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                Button, bDown ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
        }

    public:
        FSunburstReview(FAutomationTestBase& InTest, APaddleGameMode& Mode, APlayerController& Player, APaddleCar& Pawn)
            : Test(InTest), Game(Mode), PC(Player), Car(Pawn)
        {
            Game.ResetPractice(Car);
            Car.ResetTo(Car.PlacementFor(FVector(-3550, -820, Car.RestMassHeight), 0.));
            Car.RefillBoost(100.);
            Camera = Game.GetWorld()->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            Camera->GetCameraComponent()->SetPostProcessBlendWeight(0.f);
            Camera->GetCameraComponent()->SetFieldOfView(54.f);
            IFileManager::Get().MakeDirectory(*Folder, true);
        }

        bool Update() override
        {
            ++Frame;
            if (Frame < 0) return false;
            if (Frame == 4 || Frame == 26 || Frame == 118) Key(EKeys::LeftShift, true);
            if (Frame == 12 || Frame == 97 || Frame == 183) Key(EKeys::LeftShift, false);
            if (Frame == 124 || Frame == 136) Key(EKeys::E, Frame == 124);
            if (Frame == 130 || Frame == 182) Key(EKeys::Q, Frame == 130);
            if (Frame < 116)
            {
                const bool bSide = Frame >= 65;
                const FVector Target = Car.GetActorLocation() + FVector(-87, 0, -6);
                const FVector Eye = Target + (bSide ? FVector(0,-401,27) : FVector(-287,-185,103));
                Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
                PC.SetViewTarget(Camera);
            }
            if (Frame == 116) PC.SetViewTarget(&Car);
            if (Frame == 193)
            {
                Camera->Destroy();
                Game.ResetPractice(Car);
                Test.AddInfo(FString::Printf(TEXT("Sunburst captures in %s"), *Folder));
                return true;
            }
            if (bMovie || Frame == 10 || Frame == 52 || Frame == 88 || Frame == 107 || Frame == 123 || Frame == 153)
                FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("Jet%03d.png"), Frame), false, false);
            return false;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSunburstReviewTest, "PaddleLeague.Sunburst.Review",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSunburstReviewTest::RunTest(const FString& Parameters)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("SunburstScreens"))) return true;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Car = PC ? Cast<APaddleCar>(PC->GetPawn()) : nullptr;
    if (!Game || !Car) return false;
    if (auto* Jet = Car->FindComponentByClass<UPaddleBoostComponent>())
        Jet->GetMaterial(0)->EnsureIsComplete();
    else if (PaddleBoost::Equipped(World, Car->GetVisualLayout().bKestrel).Kind != PaddleBoost::EKind::Stock) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FSunburstReview(*this, *Game, *PC, *Car));
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraTypes.h"
#include "Components/BoxComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "SceneView.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleCameraMotionTest, "PaddleLeague.Camera.Motion",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleCameraMotionTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    if (!Car || !Game || !Game->GetBall()) return false;
    APaddleBall* Ball = Game->GetBall();
    const FPaddlePreferences Saved = Player->Preferences;
    const bool bTracking = Car->bBallCamera;
    const bool bRear = Car->bRearView;
    Player->Preferences = {};

    // Feed the production camera known relative poses without advancing the physics clock.
    const FVector Origin(0., 0., APaddleCar::RideHeight);
    FMinimalViewInfo View;
    const auto Begin = [&](bool bBall, bool bAir = false)
    {
        Car->ResetTo(FTransform(bAir ? FVector(0., 0., 650.) : Origin));
        Car->bOnGround = !bAir;
        Car->bBallCamera = bBall;
        Car->bSwitchPending = Car->bRearView = false;
    };

    // Exercise Unreal's projection, not just the FOV value supplied to the camera manager.
    for (bool bBall : {false, true})
    for (int32 Degrees : {60, 90, 100, 110})
    {
        Begin(bBall);
        Ball->ResetTo(Origin + FVector(1000., 0., 60.));
        Player->Preferences.FieldOfView = Degrees;
        Player->PlayerCameraManager->UpdateCamera(0.005f);
        View = Player->PlayerCameraManager->GetCameraCacheView();
        int32 ViewWidth, ViewHeight;
        Player->GetViewportSize(ViewWidth, ViewHeight);
        if (ViewWidth > 0 && ViewHeight > 0)
        {
            FVector2D Centre = FVector2D::ZeroVector, Side = FVector2D::ZeroVector;
            const FVector Ahead = View.Location + View.Rotation.Vector() * 1000.;
            const FVector Right = View.Rotation.RotateVector(FVector(0., 500., 0.));
            if (TestTrue(TEXT("Live viewport projects camera axes"), Player->ProjectWorldLocationToScreen(Ahead, Centre) &&
                Player->ProjectWorldLocationToScreen(Ahead + Right, Side)))
            {
                const double Angle = 2. * FMath::RadiansToDegrees(FMath::Atan2(0.25 * ViewWidth, Side.X - Centre.X));
                AddInfo(FString::Printf(TEXT("Live projection %dx%d at %d degrees measured %.3f"), ViewWidth, ViewHeight, Degrees, Angle));
                TestTrue(TEXT("Rendered horizontal angle matches slider"), FMath::Abs(Angle - Degrees) < 0.01);
            }
        }
        for (int32 Width : {1920, 2560})
        {
            FSceneViewProjectionData Projection;
            const FIntRect Rect(0, 0, Width, 1080);
            Projection.SetViewRectangle(Rect);
            FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(View, AspectRatio_MaintainYFOV, Rect, Projection);
            const double Horizontal = 2. * FMath::RadiansToDegrees(FMath::Atan(1. / Projection.ProjectionMatrix.M[0][0]));
            TestTrue(FString::Printf(TEXT("%s %dx1080 FOV %d projects to %.3f degrees"),
                bBall ? TEXT("Ball") : TEXT("Chase"), Width, Degrees, Horizontal), FMath::Abs(Horizontal - Degrees) < 0.01);
        }
    }
    Player->Preferences = {};

    // A low ledge immediately behind the chassis, with space to see over it.
    auto* Ledge = NewObject<UBoxComponent>(Game);
    Ledge->InitBoxExtent({115,300,100});
    Ledge->SetWorldLocation({-185,1500,575});
    Ledge->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Ledge->SetCollisionResponseToAllChannels(ECR_Ignore);
    Ledge->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    Ledge->RegisterComponent();
    for (int32 Rate : {60, 120, 200, 240})
    {
        const float Dt = 1.f / Rate;
        Begin(false,true);
        double MaxSide = 0., MinRear = 1000., MaxLift = 0.;
        for (int32 Frame = 0; Frame < Rate; ++Frame)
        {
            const FVector Point(35.+35.*FMath::Cos(4.*PI*Frame/Rate),1500,650);
            Car->SetActorLocation(Point,false,nullptr,ETeleportType::TeleportPhysics);
            Car->bOnGround = Frame % 2 == 0;
            Car->CalcCamera(Dt,View);
            MaxSide = FMath::Max(MaxSide,FMath::Abs(View.Location.Y-Point.Y));
            MinRear = FMath::Min(MinRear,Point.X-View.Location.X);
            MaxLift = FMath::Max(MaxLift,View.Location.Z-Point.Z);
        }
        TestTrue(TEXT("Rocking against a ledge lifts the boom without a shoulder swing"),
            MaxLift > 110 && MaxSide < 1 && MinRear > 250);

        Begin(false,true);
        Car->SetActorLocationAndRotation({0,0,APaddleCar::RoofHeight}, FRotator(0,0,180),false,nullptr,ETeleportType::TeleportPhysics);
        Car->Launch({0,320,0});
        for (int32 Frame = 0; Frame < Rate; ++Frame) Car->CalcCamera(Dt,View);
        TestTrue(TEXT("Roof slide keeps a level, rear-facing chase position"),
            FMath::Abs(View.Rotation.Yaw) < .1 && FMath::Abs(View.Rotation.Roll) < .1 && View.Location.X < -250);
        // The ball crosses the yaw seam halfway through the default 0.21 s switch.
        for (int32 Side : {-1, 1})
        {
            Begin(false);
            Ball->ResetTo(Origin + FVector(-2000., -50. * Side, 60.));
            Car->CalcCamera(Dt, View);
            Car->ToggleBallCamera();
            double PeakTurn = 0., PeakStep = 0.;
            for (int32 Frame = 0; Frame < Rate / 2; ++Frame)
            {
                const FMinimalViewInfo Previous = View;
                Ball->ResetTo(Origin + FVector(-2000., Side * (double(Frame) / Rate - 0.1) * 500., 60.));
                Car->CalcCamera(Dt, View);
                PeakTurn = FMath::Max(PeakTurn, FMath::Abs((View.Rotation - Previous.Rotation).GetNormalized().Yaw));
                PeakStep = FMath::Max(PeakStep, FVector::Dist(Previous.Location, View.Location));
            }
            AddInfo(FString::Printf(TEXT("%d Hz switch %d peak %.2f degrees, %.2f cm"), Rate, Side, PeakTurn, PeakStep));
            TestTrue(TEXT("Switch follows one arc and settles on the ball"), PeakTurn < 1650. * Dt &&
                PeakStep < 7000. * Dt && View.Rotation.Vector().Equals((Ball->GetActorLocation() - View.Location).GetSafeNormal(), 1.e-5));
        }

        for (double Speed : {1200., 2300., 4000.})
        for (double Miss : {-40., 0., 40.})
        {
            Begin(true);
            double MaxAimError = 0., MaxLead = 0.;
            for (int32 Frame = 0; Frame < Rate * 3 / 2; ++Frame)
            {
                const double T = double(Frame) / Rate - 0.5;
                const double Height = Miss == 0. ? 220. : FMath::Max(60., 220. - 325. * FMath::Square(T));
                const FVector Target = Origin + FVector(-T * Speed, Miss, Height);
                Ball->ResetTo(Target);
                Car->CalcCamera(Dt, View);
                const FVector ToBall = (Target - View.Location).GetSafeNormal();
                MaxAimError = FMath::Max(MaxAimError, (View.Rotation.Vector() - ToBall).Size());

                // Before the crossing the boom may lag the ball's bearing, but must
                // never turn past it or choose a side for a straight overhead pass.
                if (T < 0.)
                {
                    const double Bearing = (Target - Car->GetActorLocation()).Rotation().Yaw;
                    const double Orbit = Car->BallCameraHeading.Rotation().Yaw;
                    const double Limit = FMath::Clamp(Orbit, FMath::Min(0., Bearing), FMath::Max(0., Bearing));
                    MaxLead = FMath::Max(MaxLead, FMath::Abs(Orbit - Limit));
                }
            }
            AddInfo(FString::Printf(TEXT("%d Hz flyover %.0f cm/s offset %.0f aim error %.6f lead %.3f degrees"),
                Rate, Speed, Miss, MaxAimError, MaxLead));
            TestTrue(TEXT("Ball cam aims at the current ball throughout the pass"), MaxAimError < 1.e-5);
            TestTrue(TEXT("The orbit never anticipates an overhead crossing"), MaxLead < 0.01);
        }

        for (int32 Side : {-1, 1})
        {
            Begin(false, true);
            Car->Launch(FVector(-1800., 5. * Side, 0.));
            for (int32 Frame = 0; Frame <= Rate; ++Frame) Car->CalcCamera(Dt, View);
            AddInfo(FString::Printf(TEXT("%d Hz reverse flight drift %.3f degrees"), Rate, View.Rotation.Yaw));
            TestTrue(TEXT("Reverse flight stays straight with a slight sideways drift"),
                FMath::Abs(View.Rotation.Yaw) < 0.2);
        }

        Begin(false, true);
        Car->CalcCamera(Dt, View);
        Car->SetActorRotation(FRotator(0., 90., 0.), ETeleportType::TeleportPhysics);
        for (int32 Frame = 0; Frame < Rate / 3; ++Frame) Car->CalcCamera(Dt, View);
        const FMinimalViewInfo Before = View;
        Car->bRearView = true;
        for (int32 Frame = 0; Frame < Rate / 4; ++Frame) Car->CalcCamera(Dt, View);
        TestTrue(TEXT("Rear view looks behind the turned car"), View.Rotation.Vector().Y < -0.98);
        Car->bRearView = false;
        Car->CalcCamera(Dt, View);
        TestTrue(TEXT("Release restores the airborne view"), View.Rotation.Equals(Before.Rotation, 0.01)
            && View.Location.Equals(Before.Location, 0.01));
    }
    Ledge->DestroyComponent();
    Car->bBallCamera = bTracking;
    Car->bRearView = bRear;
    Player->Preferences = Saved;
    Game->ResetPractice(*Car);
    return true;
}

#endif

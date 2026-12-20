#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraTypes.h"
#include "Components/BoxComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "PaddleArena.h"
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
            // Ball cam eases toward the moving ball, so the yaw trails it by its bearing rate times about 0.12 s.
            const double YawError = FMath::Abs(FRotator::NormalizeAxis((Ball->GetActorLocation() - View.Location).Rotation().Yaw - View.Rotation.Yaw));
            TestTrue(FString::Printf(TEXT("Switch follows one arc and settles on the ball (yaw error %.2f)"), YawError), PeakTurn < 1650. * Dt &&
                PeakStep < 7000. * Dt && YawError < 3.);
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
                const FVector BallLocal = View.Rotation.UnrotateVector(Target - View.Location);
                const double Half = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * FMath::Max(1., BallLocal.X);
                // As in retail, a ball that flies over the lens leaves the frame until the view swings round. Check it
                // while it approaches and once it is well past.
                const double Frame01 = BallLocal.X > 0. ? FMath::Max(FMath::Abs(BallLocal.Y) / Half, FMath::Abs(BallLocal.Z) / (Half * 9. / 16.)) : 9.;
                if (T < -0.15 || Frame == Rate * 3 / 2 - 1) MaxAimError = FMath::Max(MaxAimError, Frame01);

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
            AddInfo(FString::Printf(TEXT("%d Hz flyover %.0f cm/s offset %.0f ball reaches %.3f of the half frame, lead %.3f degrees"),
                Rate, Speed, Miss, MaxAimError, MaxLead));
            TestTrue(TEXT("Ball cam frames the ball before and after the pass"), MaxAimError < 1.);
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

    // The retail ball cam rule: a pitch dead zone for low balls and one eased rotation.
    {
        constexpr int32 Rate = 120;
        constexpr double Dt = 1. / Rate;
        Begin(true);
        Ball->ResetTo(Origin + FVector(1500., 0., 93.));
        Car->CalcCamera(Dt, View);
        // A ball bouncing well ahead stays under 22 degrees above the lens: the view holds the Angle setting.
        double PitchMove = 0.;
        for (int32 Frame = 0; Frame < Rate; ++Frame)
        {
            Ball->ResetTo(Origin + FVector(1500., 0., 93. + 250. * FMath::Abs(FMath::Sin(2. * PI * Frame / Rate))));
            Car->CalcCamera(Dt, View);
            PitchMove = FMath::Max(PitchMove, FMath::Abs(View.Rotation.Pitch - Player->Preferences.CameraAngle));
        }
        AddInfo(FString::Printf(TEXT("Small bounces move the ball cam pitch %.3f degrees"), PitchMove));
        TestTrue(TEXT("Small bounces leave the ball cam pitch unchanged"), PitchMove < 0.01);

        // A ball that steps sideways runs off centre, about 63% back after 0.12 s, and re-centres.
        Ball->ResetTo(Origin + FVector(2000., 0., 93.));
        for (int32 Frame = 0; Frame < Rate; ++Frame) Car->CalcCamera(Dt, View);
        Ball->ResetTo(Origin + FVector(2000., 400., 93.));
        const auto Error = [&] { return FMath::Abs(FRotator::NormalizeAxis((Ball->GetActorLocation() - View.Location).Rotation().Yaw - View.Rotation.Yaw)); };
        Car->CalcCamera(Dt, View);
        const double First = Error();
        for (int32 Frame = 1; Frame < Rate * 12 / 100; ++Frame) Car->CalcCamera(Dt, View);
        const double Lagged = Error();
        for (int32 Frame = 0; Frame < Rate; ++Frame) Car->CalcCamera(Dt, View);
        AddInfo(FString::Printf(TEXT("Sideways step: yaw error %.2f degrees, %.2f after 0.12 s, %.3f after 1.12 s"), First, Lagged, Error()));
        TestTrue(TEXT("A sideways ball runs off centre at first"), First > 5.);
        TestTrue(TEXT("Ball cam takes about 0.12 s to recover most of a sideways step"), Lagged > 0.25 * First && Lagged < 0.5 * First);
        TestTrue(TEXT("Ball cam re-centres a sideways ball"), Error() < 0.05);
    }

    // Wave dashes and wall dashes: a short hop off the surface, with the first frames still in contact while the
    // jump pushes. Compare each frame's view with the same drive without the hop. The hop should move the view only
    // a little, and without a kick: the largest change in per-frame camera speed stays small.
    struct FDash { const TCHAR* Name; FVector At; FVector Up; double Air; double Lift; };
    const FVector Bank = FVector(0., -1., 1.).GetSafeNormal();
    const FDash Dashes[] = {
        {TEXT("Floor wave dash"), Origin, FVector::UpVector, 0.05, 12.},
        {TEXT("Wall dash"), FVector(-1500., APaddleArena::HalfWidth - APaddleCar::RideHeight, 1000.), -FVector::RightVector, 0.12, 25.},
        {TEXT("Bank wave dash"), FVector(-1500., 2000., 900.), Bank, 0.05, 12.},
    };
    constexpr int32 DashRate = 120;
    constexpr double DashDt = 1. / DashRate;
    constexpr double Speed = 1400.;
    for (const bool bBall : {false, true})
    for (const FDash& Dash : Dashes)
    {
        TArray<FVector> Offsets[2];
        TArray<FVector> Aims[2];
        for (const bool bHop : {false, true})
        {
            Begin(bBall);
            const FRotator Pose = FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Dash.Up).Rotator();
            Ball->ResetTo(Dash.At + FVector(3000., 0., 0.) + Dash.Up * 300.);
            Car->SetActorLocationAndRotation(Dash.At, Pose, false, nullptr, ETeleportType::TeleportPhysics);
            Car->Launch(FVector(Speed, 0., 0.));
            for (int32 Frame = 0; Frame < DashRate * 3 / 2; ++Frame)
            {
                // Settle for half a second, push for three frames, fly, then land and drive on.
                const double T = Frame * DashDt - 0.5;
                const bool bPush = bHop && T >= 0. && T < 3 * DashDt;
                const double Flight = T - 3 * DashDt;
                const bool bFlying = bHop && Flight >= 0. && Flight < Dash.Air;
                const double Gap = bFlying ? Dash.Lift * FMath::Sin(PI * Flight / Dash.Air) : 0.;
                Car->bOnGround = !bFlying;
                Car->bJumping = bPush;
                // The dodge tips the nose up and back down before landing.
                const FQuat Tip(Pose.Quaternion().GetRightVector(), bFlying ? -FMath::DegreesToRadians(12.) * FMath::Sin(PI * Flight / Dash.Air) : 0.);
                Car->SetActorLocationAndRotation(Dash.At + FVector(Speed * Frame * DashDt, 0., 0.) + Dash.Up * Gap,
                    Tip * Pose.Quaternion(), false, nullptr, ETeleportType::TeleportPhysics);
                Car->CalcCamera(DashDt, View);
                Offsets[bHop].Add(View.Location - Car->GetActorLocation());
                Aims[bHop].Add(View.Rotation.Vector());
            }
        }
        double Drift = 0., Turn = 0., Kick = 0.;
        for (int32 Frame = 2; Frame < Offsets[1].Num(); ++Frame)
        {
            Drift = FMath::Max(Drift, FVector::Dist(Offsets[1][Frame], Offsets[0][Frame]));
            Turn = FMath::Max(Turn, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Aims[1][Frame] | Aims[0][Frame], -1., 1.))));
            const auto Accel = [&](int32 Run) { return Offsets[Run][Frame] - 2. * Offsets[Run][Frame - 1] + Offsets[Run][Frame - 2]; };
            Kick = FMath::Max(Kick, (Accel(1) - Accel(0)).Size() / FMath::Square(DashDt));
        }
        AddInfo(FString::Printf(TEXT("%s, %s: view moves %.1f cm and turns %.2f degrees, peak extra acceleration %.0f cm/s2"),
            Dash.Name, bBall ? TEXT("ball cam") : TEXT("car cam"), Drift, Turn, Kick));
        // Before the single ground weight, car cam moved 154 cm and turned 19.6 degrees on this wall dash.
        TestTrue(FString::Printf(TEXT("%s barely moves the view"), Dash.Name), Drift < 8. && Turn < 1.5);
        TestTrue(FString::Printf(TEXT("%s does not kick the view"), Dash.Name), Kick < 15000.);
    }

    // A real jump off the wall still hands over to the air view promptly.
    {
        Begin(false);
        const FDash& Wall = Dashes[1];
        const FRotator Pose = FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Wall.Up).Rotator();
        Car->SetActorLocationAndRotation(Wall.At, Pose, false, nullptr, ETeleportType::TeleportPhysics);
        Car->Launch(FVector(Speed, 0., 0.));
        double HandOver = -1.;
        for (int32 Frame = 0; Frame < DashRate * 3 / 2; ++Frame)
        {
            const double T = Frame * DashDt - 0.5;
            const double Away = T > 0. ? 450. * T : 0.;
            Car->bJumping = T >= 0. && T < 0.2;
            Car->bOnGround = T < 3 * DashDt;
            Car->SetActorLocation(Wall.At + FVector(Speed * Frame * DashDt, 0., 0.) + Wall.Up * Away, false, nullptr, ETeleportType::TeleportPhysics);
            Car->CalcCamera(DashDt, View);
            if (T > 0. && HandOver < 0. && Car->Chase.Bank < 0.02) HandOver = T;
        }
        AddInfo(FString::Printf(TEXT("Jump off the wall at 450 cm/s hands over to the air view after %.3f s"), HandOver));
        TestTrue(TEXT("A jump off the wall reaches the air view within 0.5 s"), HandOver > 0. && HandOver < 0.5);
    }

    Car->bJumping = false;
    Car->bBallCamera = bTracking;
    Car->bRearView = bRear;
    Player->Preferences = Saved;
    Game->ResetPractice(*Car);
    return true;
}

#endif

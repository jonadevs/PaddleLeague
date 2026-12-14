#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "Misc/Guid.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddlePhysics.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Tests/AutomationCommon.h"

namespace
{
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
}

bool FPaddlePracticeStep::Update()
{
    return RunStep();
}

bool FPaddleWaitForWorldTime::Update()
{
    return World->GetTimeSeconds() >= TargetTime;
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
            Car->Launch(FVector(950, 620, 0));
            SendKey(*Player, EKeys::SpaceBar, IE_Pressed);
            TapKey(*Player, EKeys::V);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 1.35));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, Game]
        {
            TestTrue(TEXT("Powerslide preserves lateral speed"), Car->GetVelocity().Y > 330.0);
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
    TestTrue(TEXT("Car hitbox is 181 x 130 x 58 cm"),
        (Chassis->GetScaledBoxExtent() * 2).Equals(FVector(181, 130, 58), 0.01));
    TestTrue(TEXT("Ball radius is 137 cm"), FMath::IsNearlyEqual(Sphere->GetScaledSphereRadius(), 137.0f));
    TestTrue(TEXT("Ball weighs one sixth of car"), FMath::IsNearlyEqual(Chassis->GetMass(), Sphere->GetMass() * 6, 0.01f));

    // Measure the inside faces. Wall thickness must not eat into playable space.
    const auto CheckSurface = [this, World](const TCHAR* Name, FVector Start, FVector Expected)
    {
        FHitResult Hit;
        const FVector End = Expected + (Expected - Start).GetSafeNormal() * 200;
        TestTrue(Name, World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic))
            && Hit.ImpactPoint.Equals(Expected, 1.0));
    };
    CheckSurface(TEXT("Side wall"), FVector(0, 0, 800), FVector(0, 6144, 800));
    CheckSurface(TEXT("End wall"), FVector(0, 3000, 800), FVector(7680, 3000, 800));
    CheckSurface(TEXT("Corner bevel"), FVector(5952, 4416, 800), FVector(6816, 5280, 800));
    CheckSurface(TEXT("Ceiling"), FVector(0, 0, 800), FVector(0, 0, 3066));
    CheckSurface(TEXT("Goal back"), FVector(0, 0, 500), FVector(9000, 0, 500));
    CheckSurface(TEXT("Crossbar"), FVector(7680, 0, 500), FVector(7680, 0, 964));
    CheckSurface(TEXT("Goal post"), FVector(7680, 0, 500), FVector(7680, 1339, 500));

    Game->ResetPractice(*Car);
    Car->ResetTo(FTransform(FRotator(0, 90, 0), FVector(600.0, APaddleArena::HalfWidth - 770.0, APaddleCar::RideHeight)));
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
                PeakZ > APaddleCar::RideHeight + 100.0);
            TestTrue(TEXT("The bank meets the retaining wall"),
                PeakY > APaddleArena::HalfWidth - 260.0 && PeakY < APaddleArena::HalfWidth);
            Game->ResetPractice(*Car);
            return true;
        }));

    const FVector CornerHeading = FVector(1.0, 1.0, 0.0).GetSafeNormal();
    const FVector CornerCenter(APaddleArena::HalfLength - APaddleArena::CornerCut, APaddleArena::HalfWidth - APaddleArena::CornerCut, 0.0);
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Ball, CornerCenter, CornerHeading]
        {
            Ball->ResetTo(CornerCenter + CornerHeading * 250.0 + FVector(0, 0, APaddleBall::Radius + 2.0));
            Ball->Launch(CornerHeading * 3200.0);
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
                PeakZ > APaddleBall::Radius + 165.0);
            return true;
        }));

    for (const double Side : {1.0, -1.0})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [Ball, Side]
            {
                Ball->ResetTo(FVector(Side * (APaddleArena::HalfLength - 155.0), 0.0, APaddleBall::Radius + 2.0));
                Ball->Launch(FVector(Side * 1500.0, 0, 0));
                return true;
            }));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.5f));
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
            Ball->ResetTo(FVector(0, 0, APaddleArena::RoofHeight - 190.0));
            Ball->Launch(FVector(0, 0, 1850.0));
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
                const double WallGap = FVector::DotProduct(Wall - Position, Outward);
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
                const bool bBlocked = Hits.ContainsByPredicate([&Hidden, &ToBall](const FHitResult& Hit)
                {
                    if (!Hit.GetComponent() || Hidden.Contains(Hit.GetComponent()->GetPrimitiveSceneId())) return false;
                    // The banks collide on both sides, but only the inward faces render.
                    if (auto* Mesh = Cast<UProceduralMeshComponent>(Hit.GetComponent()))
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
                if (!bLost && Now - Start > 0.1 && ((bTrack && (!bInFrame || bBlocked || !bCarVisible)) || FVector::Dist(View.Location, Position) < 225.0))
                {
                    bLost = true;
                    AddError(FString::Printf(TEXT("Run %d lost view at %s, camera %s, local ball %s, car %s, blocked %d, FOV %.1f"),
                        Run, *Position.ToString(), *View.Location.ToString(), *Local.ToString(), *LocalCar.ToString(), bBlocked, View.FOV));
                }
                if ((Stage == EDriveStage::Approach || Stage == EDriveStage::Boost)
                    && Position.Z > 730.0 && WallGap < 85.0 && FVector::DotProduct(Up, Outward) < -0.93)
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
                }
                if (Stage == EDriveStage::Jump && bCapture && !bJumpCaptured && WallGap > 165.0)
                {
                    bJumpCaptured = true;
                    FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Jump%d.png"), Run), true, false);
                    return false;
                }
                if (Stage == EDriveStage::Jump && (WallGap > 200.0 || Now - JumpAt > 0.65))
                {
                    AddInfo(FString::Printf(TEXT("Run %d peak %.0f, distance from wall %.0f"), Run, Peak, WallGap));
                    TestTrue(TEXT("Wall jump moves toward the field"),
                        WallGap > 160.0 && FVector::DotProduct(Car->GetVelocity(), Outward) < -240.0);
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
                if (Now - Start > 4.5)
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
            TestTrue(TEXT("Counter-throttle stops the car within five meters"), Distance > 300 && Distance < 500);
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
                    TestTrue(TEXT("Powerslide turns tighter than normal steering"), bDrift ? Turn > 80.0 : Turn > 35 && Turn < 70);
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
                Car->GetActorForwardVector().X < -0.90 && Car->GetVelocity().X < -400.0);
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
        TestTrue(TEXT("Fast aerial climbs under boost"), Car->GetActorLocation().Z > 790 && Car->GetVelocity().Z > 1250);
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
                    FVector(600, APaddleArena::HalfWidth - APaddleCar::RideHeight, 2000)));
                TapKey(*Player, EKeys::E);
                Began = Now;
            }
            if (Now - Began > 1.32 && Attempt < 0)
            {
                AddInfo(FString::Printf(TEXT("Timed attempt location %s, velocity %s, up %s"),
                    *Car->GetActorLocation().ToString(), *Car->GetVelocity().ToString(), *Car->GetActorUpVector().ToString()));
                TestTrue(TEXT("Wall launch is airborne"), Car->GetActorLocation().Y < APaddleArena::HalfWidth - 600 && Car->GetActorLocation().Z > 600);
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
                Body->GetPhysicsAngularVelocityInRadians().Size() < 4.0 && FMath::Abs(Car->GetVelocity().X) < 100);
            SendKey(*Player, EKeys::W, IE_Released);
            Game->ResetPractice(*Car);
            return true;
        }));

    // Cancel a backflip near the inverted position, then roll onto the wheels.
    enum class EHalfFlip { Hop, Reverse, Cancel, Countersteer, Roll, Land };
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Stage = EHalfFlip::Hop, Began = -1.0, CounterAt = 0.0]() mutable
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
            else if (Stage == EHalfFlip::Cancel && Nose.X < -0.995)
            {
                SendKey(*Player, EKeys::S, IE_Released);
                SendKey(*Player, EKeys::W, IE_Pressed);
                SendKey(*Player, EKeys::Q, IE_Pressed);
                Stage = EHalfFlip::Countersteer;
                CounterAt = Elapsed;
            }
            // Hold counter-pitch through the remaining powered part of the backflip.
            else if (Stage == EHalfFlip::Countersteer && Elapsed - CounterAt >= 0.16)
            {
                SendKey(*Player, EKeys::W, IE_Released);
                Stage = EHalfFlip::Roll;
            }
            else if (Stage == EHalfFlip::Roll && Up.Z > 0.78)
            {
                SendKey(*Player, EKeys::Q, IE_Released);
                Stage = EHalfFlip::Land;
            }
            if (Elapsed < 2.0)
            {
                return false;
            }
            SendKey(*Player, EKeys::Q, IE_Released);
            SendKey(*Player, EKeys::S, IE_Released);
            AddInfo(FString::Printf(TEXT("Half flip at landing: nose X %.2f, up Z %.2f, velocity X %.1f, height %.1f"),
                Nose.X, Up.Z, Car->GetVelocity().X, Car->GetActorLocation().Z));
            TestTrue(TEXT("Half flip lands wheels down facing the new direction"),
                Stage == EHalfFlip::Land && Nose.X < -0.88 && Up.Z > 0.93 && Car->GetVelocity().X < -100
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
        View.bContact = View.Gap < APaddleBall::RoofContactGap && Normal.Dot(Pose.GetUnitAxis(EAxis::Z)) > 0.5;
        View.Local = Pose.InverseTransformPositionNoScale(Center);
        const UPrimitiveComponent* Chassis = Cast<UPrimitiveComponent>(Car.GetRootComponent());
        const FVector Spin = Chassis ? Chassis->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
        const FVector Carried = Car.GetVelocity() + FVector::CrossProduct(Spin, Center - Pose.GetLocation());
        View.Velocity = Pose.InverseTransformVectorNoScale(Ball.GetVelocity() - Carried);
        return View;
    }

    // Holds one of two opposing keys so that, step by step, the presses average to an analog command.
    struct FKeyPulse
    {
        FKey Positive;
        FKey Negative;
        double Owed = 0.0;
        int32 Held = 0;

        void Set(APlayerController& Player, double Command, int32 Steps)
        {
            Owed += FMath::Clamp(Command, -1.0, 1.0) * Steps;
            const int32 Level = FMath::Clamp(FMath::RoundToInt32(Owed / Steps), -1, 1);
            Owed -= Level * Steps;
            Hold(Player, Level);
        }

        void Hold(APlayerController& Player, int32 Level)
        {
            if (Level == Held) return;
            if (Held > 0) SendKey(Player, Positive, IE_Released);
            if (Held < 0) SendKey(Player, Negative, IE_Released);
            if (Level > 0) SendKey(Player, Positive, IE_Pressed);
            if (Level < 0) SendKey(Player, Negative, IE_Pressed);
            Held = Level;
        }
    };

    // Physics steps since the last call, so key pulses average the same way at any frame rate.
    int32 StepsSince(int64& LastStep, double Now)
    {
        const int64 Step = FMath::FloorToInt64(Now / PaddlePhysics::StepSeconds + 0.5);
        const int32 Steps = LastStep < 0 ? 1 : static_cast<int32>(Step - LastStep);
        if (Steps > 0) LastStep = Step;
        return Steps;
    }

    // The share of throttle (or brake, below zero) that gives a forward car on its wheels this acceleration,
    // pulsing the full pedal against coasting. Mirrors the car's drive model at the given speed.
    double PedalFor(double Accel, double Speed)
    {
        const double Road = FMath::Max(Speed, 1.0);
        const double Coast = -FMath::Min(Road * 1.6, 540.0);
        const double Pull = 1600.0 * PaddlePhysics::SpeedScale * (1.0 - 0.9 * FMath::Min(1.0, Road / PaddlePhysics::MotorLimit));
        const double Full = FMath::Clamp((PaddlePhysics::MotorLimit - Road) * 20.0, 0.0, Pull) + 0.01 * Road + 27.0;
        return Accel >= Coast ? FMath::Min(1.0, (Accel - Coast) / FMath::Max(1.0, Full - Coast))
            : -FMath::Min(1.0, (Coast - Accel) / (4550.0 + Coast));
    }

    // Holds a steady road speed with a part-pressed throttle trigger and no other input, the way a player
    // matches speed with the ball. The motor holds the speed where its drive equals the car's drag.
    struct FCruise
    {
        static FKey Trigger(APlayerController& Player)
        {
            const FKey Key = CastChecked<APaddlePlayerController>(&Player)->GetBinding(EPaddleControl::Accelerate);
            return Key.IsAxis1D() ? Key : EKeys::Gamepad_RightTriggerAxis;
        }

        // Axis samples sent in one frame add up, so remember what this frame already holds.
        uint64 SentFrame = 0;
        float Sent = 0.0f;

        void Drive(APlayerController& Player, double Speed)
        {
            if (SentFrame == GFrameCounter) return;
            // Above the motor's target for a part-pressed pedal p, the car's hold term (0.01 V + 27) p
            // drives it against its linear damping 0.01 V. Balance the two to hold V.
            const double Pedal = 0.01 * Speed / (0.01 * Speed + 27.0);
            // The trigger has a 6% dead zone.
            Sent = static_cast<float>(0.06 + 0.94 * Pedal);
            SentFrame = GFrameCounter;
            SendAxis(Player, Trigger(Player), Sent);
        }

        void Release(APlayerController& Player)
        {
            const float Held = SentFrame == GFrameCounter ? Sent : 0.0f;
            SendAxis(Player, Trigger(Player), -Held);
            SentFrame = 0;
        }

        // A plain zero sample on a later frame, so the trigger also counts as back at rest.
        static void Neutral(APlayerController& Player) { SendAxis(Player, Trigger(Player), 0.0f); }
    };

    // Keeps a roof dribble the way a player does: steer toward the side the ball is rolling to and change
    // speed to stay under it. Moving the ball's resting spot off the middle turns or speeds up the car.
    struct FRoofDriver
    {
        FKeyPulse Steer{EKeys::D, EKeys::A};
        FKeyPulse Pedal{EKeys::W, EKeys::S};
        int64 LastStep = -1;
        double SteerCommand = 0.0;
        double PedalCommand = 0.0;
        int32 SteerReversals = 0;
        double SteerSum = 0.0;
        int32 Samples = 0;

        void Drive(APlayerController& Player, const APaddleCar& Car, const APaddleBall& Ball, double Now, const FVector2D& Target)
        {
            const int32 Steps = StepsSince(LastStep, Now);
            if (Steps <= 0) return;
            const FRoofView Roof = ViewRoof(Car, Ball);
            const double Speed = Car.GetVelocity().Dot(Car.GetActorForwardVector());
            // The roof pushes the ball out by RoofSpread per cm. The roof is almost frictionless, so the
            // ball slides and feels the car's acceleration in full: cancel the push, then pull toward the goal.
            constexpr double Bandwidth = 4.0;
            constexpr double Damping = 1.0;
            const auto Wanted = [&](double Offset, double Rate, double Goal)
            {
                return APaddleBall::RoofSpread * Offset
                    + Bandwidth * Bandwidth * (Offset - Goal) + 2.0 * Damping * Bandwidth * Rate;
            };
            // Turning pulls the roof out from under the ball toward the outside of the turn.
            const double Road = FMath::Max(FMath::Abs(Speed), 300.0);
            const double TurnRate = Wanted(Roof.Local.Y, Roof.Velocity.Y, Target.Y) / Road;
            const double SteerRate = FMath::Clamp(Road / 650.0, 0.0, 1.0)
                * FMath::Lerp(2.15, 1.45, FMath::SmoothStep(900.0, PaddlePhysics::MaxSpeed, Road));
            const double NewSteer = FMath::Clamp(TurnRate / SteerRate, -1.0, 1.0);
            // Speeding up slides the ball back, slowing down slides it forward.
            PedalCommand = PedalFor(Wanted(Roof.Local.X, Roof.Velocity.X, Target.X), Speed);
            if (FMath::Abs(NewSteer) > 0.05 && NewSteer * SteerCommand < 0.0) ++SteerReversals;
            if (FMath::Abs(NewSteer) > 0.05) SteerCommand = NewSteer;
            SteerSum += FMath::Abs(NewSteer);
            ++Samples;
            Steer.Set(Player, NewSteer, Steps);
            Pedal.Set(Player, PedalCommand, Steps);
        }

        void Release(APlayerController& Player)
        {
            Steer.Hold(Player, 0);
            Pedal.Hold(Player, 0);
        }
    };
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
                    Car->ResetTo(FTransform(FVector(-420, 0, APaddleCar::RideHeight)));
                    Ball->ResetTo(FVector(0, Run == 3 ? 140 : 0, APaddleBall::Radius + 1));
                    const double Speed[] = {550, 1700, 3000, 1700};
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
                }
                Peak = FMath::Max(Peak, Ball->GetActorLocation().Z);
                if (HitAt > 0.0 && Now - HitAt > 0.27 && !bShot)
                {
                    bShot = true;
                    if (Run == 2) Capture(TEXT("Strike.png"));
                    if (Run == 3) Capture(TEXT("Corner.png"));
                }
                if (Now - Began < 2.85 && (HitAt < 0.0 || Now - HitAt < (Run == 2 ? 2.55 : 0.86))) return false;
                AddInfo(FString::Printf(TEXT("Ball run %d exit %s peak %.0f end %s"), Run,
                    *Exit.ToCompactString(), Peak, *Ball->GetActorLocation().ToCompactString()));
                TestTrue(TEXT("Car makes contact"), HitAt > 0.0);
                if (Run == 0) TestTrue(TEXT("A soft push stays low"), Peak < APaddleBall::Radius + 13 && Exit.X < 650);
                if (Run == 1) TestTrue(TEXT("A medium strike lifts"), Peak > 180 && Peak < 290);
                if (Run == 2) TestTrue(TEXT("A hard strike goes high and straight"), Peak > 310 && Exit.X > PaddlePhysics::MaxSpeed && FMath::Abs(Exit.Y) < 80);
                if (Run == 2) TestEqual(TEXT("The straight shot scores once"), Game->GetGoalsScored(), StartingGoals + 1);
                if (Run == 3) TestTrue(TEXT("A glancing strike deflects sideways"), Exit.Y > 700 && Peak < APaddleBall::Radius + 80);
                return true;
            }));
    }

    const bool bOriginalCamera = Car->IsBallCameraActive();
    for (int32 Run = 0; Run < 2; ++Run)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1.0, Peak = 0.0, bActed = false, Driver = FRoofDriver()]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0.0)
                {
                    Began = Now;
                    Game->ResetPractice(*Car);
                    if (!bOriginalCamera) TapKey(*Player, EKeys::V);
                    // Catch a falling pass on the move and keep it with corrective steering and speed,
                    // then either steer away or jump.
                    Ball->ResetTo(Car->GetActorLocation() + FVector(-25, 6, APaddleCar::RoofHeight + APaddleBall::Radius + 85));
                    Car->Launch(FVector(1050, 0, 0));
                    Ball->Launch(FVector(875, 0, 0));
                    return false;
                }
                const FVector Relative = Ball->GetActorLocation() - Car->GetActorLocation();
                Peak = FMath::Max(Peak, Ball->GetActorLocation().Z);
                if (!bActed && !Ball->IsSettling() && !Car->IsSettling())
                {
                    Driver.Drive(*Player, *Car, *Ball, Now, FVector2D::ZeroVector);
                }
                if (!bActed && Now - Began > 1.10)
                {
                    Driver.Release(*Player);
                    const FRoofView Roof = ViewRoof(*Car, *Ball);
                    AddInfo(FString::Printf(TEXT("Ball carry after catch at 1.10s %s gap %.1f"), *Relative.ToCompactString(), Roof.Gap));
                    TestTrue(TEXT("Steered dribble stays on the roof"), Roof.bContact && !Roof.IsPastRim());
                    Capture(TEXT("Dribble.png"));
                    if (Run == 0)
                    {
                        SendKey(*Player, EKeys::D, IE_Pressed);
                        SendKey(*Player, EKeys::W, IE_Pressed);
                    }
                    else TapKey(*Player, EKeys::E);
                    bActed = true;
                }
                if (Now - Began < 1.9) return false;
                SendKey(*Player, EKeys::D, IE_Released);
                SendKey(*Player, EKeys::W, IE_Released);
                if (!bOriginalCamera) TapKey(*Player, EKeys::V);
                AddInfo(FString::Printf(TEXT("Ball roof %d peak %.0f end %s"), Run, Peak, *Relative.ToCompactString()));
                TestTrue(TEXT("Sharp turn drops the ball or jump pops it"), Run == 0 ? Relative.Size2D() > 145 : Peak > 390);
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    for (double Approach : {1175., 1225., 1350.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1.0, Jump = -1.0, Peak = 0.0, Touch = -1.0, bTouched = false, bPitch = false, bLevel = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0.0)
                {
                    Began = Now;
                    Car->ResetTo(FTransform(FRotator(0, 90, 0), FVector(0, APaddleArena::HalfWidth - 1700, APaddleCar::RideHeight)));
                    Ball->ResetTo(FVector(0, APaddleArena::HalfWidth - 1270, APaddleBall::Radius + 1));
                    Car->Launch(FVector(0, Approach, 0));
                    if (!bOriginalCamera) TapKey(*Player, EKeys::V);
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                const FVector B = Ball->GetActorLocation();
                const FVector C = Car->GetActorLocation();
                if (Jump < 0.0) Peak = FMath::Max(Peak, B.Z);
                if (C.Z > 535 && Jump < 0.0)
                {
                    Jump = Now;
                    TestTrue(TEXT("Car jumps from the wall"), Car->IsDriving() && Car->GetActorUpVector().Y < -0.90);
                    // How the pushed ball rolls up the bank changes a little with the frame rate (the physics step
                    // follows it), and the fixed jump height turns that into a hit or a miss. Give the aerial the
                    // same pass every time: the ball just above and off the wall, rising, where the runs that
                    // connected had it. The climb itself is still checked through the ball's peak.
                    Ball->ResetTo(C + FVector(0, -160, 270));
                    Ball->Launch(FVector(0, -20, 800));
                    SendKey(*Player, EKeys::W, IE_Released);
                    SendKey(*Player, EKeys::E, IE_Pressed);
                    Capture(TEXT("Bank.png"));
                }
                if (Jump > 0.0 && !bTouched && !Car->IsDriving() && Ball->GetLastCarHitTime() > Jump)
                {
                    Touch = Ball->GetLastCarHitTime() - Jump;
                    bTouched = true;
                }
                if (Jump > 0.0 && Now - Jump > 0.22 && !bPitch)
                {
                    bPitch = true;
                    SendKey(*Player, EKeys::E, IE_Released);
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    Capture(TEXT("Follow.png"));
                }
                if (bPitch && !bLevel && (Car->GetActorUpVector().Z > 0.92 || Now - Jump > 0.95))
                {
                    bLevel = true;
                    SendKey(*Player, EKeys::W, IE_Released);
                }
                const bool bLanded = bLevel && C.Z < APaddleCar::RideHeight + 9 && Car->IsDriving() && Car->GetActorUpVector().Z > 0.95;
                if (!bLanded && Now - Began < 6.6) return false;
                AddInfo(FString::Printf(TEXT("Ball touch at %.0f after jump %.3f, ball peak %.0f car Z %.0f up %.2f"),
                    Approach, Touch, Peak, C.Z, Car->GetActorUpVector().Z));
                SendKey(*Player, EKeys::W, IE_Released);
                if (!bOriginalCamera) TapKey(*Player, EKeys::V);
                TestTrue(TEXT("Car follows the ball up the wall"), Peak > 600 && Jump > 0);
                TestTrue(TEXT("Aerial follow-up connects"), bTouched && Touch < 0.42);
                TestTrue(TEXT("Landed wheels down after the follow-up"), bLanded);
                Game->ResetPractice(*Car);
                return true;
            }));
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("PaddleBallScreens")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player, Capture]
        {
            TapKey(*Player, EKeys::F1);
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(2);
            Capture(TEXT("Settings.png"));
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player]
        {
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(0);
            TapKey(*Player, EKeys::F1);
            return true;
        }));
    }
    return true;
}

namespace
{
    // Open pitch along the long axis, clear of the goals, the kickoff spot and the boost pads' ramps.
    const FVector RoofRunStart(-6200, -1800, APaddleCar::RideHeight);
    // A driving speed for matched-speed runs, held on the throttle alone.
    constexpr double RoofRunSpeed = 1400.0;

    struct FRoofRun
    {
        FString Name;
        FVector2D Offset;
        double Speed = 0.0;
        FVector2D From = FVector2D::ZeroVector;
        FVector2D Exit = FVector2D::ZeroVector;
        double Edge = -1.0;
        double Loss = -1.0;
        double CarAccel = 0.0;
    };

    // Puts the ball on the roof at an offset from the middle, with car and ball at the same speed.
    void PlaceOnRoof(APaddleGameMode& Game, APaddleCar& Car, APaddleBall& Ball, const FVector2D& Offset, double Speed)
    {
        Game.ResetPractice(Car);
        Car.ResetTo(FTransform(RoofRunStart));
        Ball.ResetTo(RoofRunStart + FVector(Offset.X, Offset.Y, APaddleCar::RoofHeight + APaddleBall::Radius + 0.5));
        Car.Launch(FVector(Speed, 0, 0));
        Ball.Launch(FVector(Speed, 0, 0));
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRoofBalanceTest, "PaddleLeague.Practice.RoofDribble.CenteredBalance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRoofBalanceTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("Roof balance requires the car and ball"));
        return false;
    }
    // A centered ball at matched speed balances without steering: parked, and driving straight with the
    // speed held on the throttle (the driver watches the speedometer, not the ball). Parked, nothing moves
    // it. At speed the balance is unstable by design: the carried ball tips the car about 0.25 degrees
    // nose down, a slope worth the push at half a centimetre, so it holds for a few seconds and then goes.
    for (double Speed : {0.0, RoofRunSpeed})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1.0, Start = -1.0, Lost = -1.0, Drift = 0.0, Wander = -1.0, StartSpeed = 0.0, Cruise = FCruise()]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0.0)
                {
                    Began = Now;
                    PlaceOnRoof(*Game, *Car, *Ball, FVector2D::ZeroVector, Speed);
                    return false;
                }
                if (Speed > 0.0) Cruise.Drive(*Player, Speed);
                constexpr double Hold = 4.0;
                if (Start < 0.0)
                {
                    if (Ball->IsSettling() || Car->IsSettling() || !ViewRoof(*Car, *Ball).bContact)
                    {
                        if (Now - Began < 1.0) return false;
                        const FRoofView Roof = ViewRoof(*Car, *Ball);
                        AddInfo(FString::Printf(TEXT("Roof never settled: ball %s car %s gap %.1f, ball settling %d, car settling %d"),
                            *Ball->GetActorLocation().ToCompactString(), *Car->GetActorLocation().ToCompactString(), Roof.Gap,
                            Ball->IsSettling(), Car->IsSettling()));
                        AddError(TEXT("The ball never settled on the roof"));
                        Cruise.Release(*Player);
                        return true;
                    }
                    Start = Now;
                    StartSpeed = Car->GetVelocity().X;
                    // The car loses a little speed while its reset lands. Match the ball to it, as a player would.
                    if (Speed > 0.0) Ball->Launch(FVector(Car->GetVelocity().X, Car->GetVelocity().Y, 0.0));
                }
                const FRoofView Roof = ViewRoof(*Car, *Ball);
                Drift = FMath::Max(Drift, FVector2D(Roof.Local).Size());
                if (Wander < 0.0 && FVector2D(Roof.Local).Size() > 2.0) Wander = Now - Start;
                if (Lost < 0.0 && !Roof.bContact) Lost = Now - Start;
                if (Lost < 0.0 && Now - Start < Hold) return false;
                Cruise.Release(*Player);
                const double Accel = (Car->GetVelocity().X - StartSpeed) / FMath::Max(Now - Start, 0.01);
                AddInfo(FString::Printf(TEXT("Roof balance at %.0f cm/s: off by 2 cm after %.3f s, contact lost %.3f s, widest offset %.2f cm, end %s, car pitch %.3f deg, mean car accel %.1f cm/s2"),
                    Speed, Wander, Lost, Drift, *Roof.Local.ToCompactString(), Car->GetActorRotation().Pitch, Accel));
                if (Speed == 0.0)
                {
                    TestTrue(FString::Printf(TEXT("A centered ball on a parked car stays for %.1f s"), Hold), Lost < 0.0);
                    TestTrue(TEXT("A centered ball on a parked car stays within 1 cm"), Drift < 1.0);
                }
                else
                {
                    TestTrue(TEXT("A centered ball at matched speed stays on the roof for 2 s"), Lost < 0.0 || Lost >= 2.0);
                    TestTrue(TEXT("A centered ball at matched speed stays within 2 cm for 1 s"), Wander < 0.0 || Wander >= 1.0);
                }
                return true;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=] { FCruise::Neutral(*Player); Game->ResetPractice(*Car); return true; }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRoofBankTest, "PaddleLeague.Practice.RoofDribble.Bank",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRoofBankTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("Roof bank requires the car and ball"));
        return false;
    }
    // Carry a centered ball at matched speed onto the curved side bank without steering, straight at the
    // wall and at an angle, on both sides. As the car tilts up the ball has to leave the roof smoothly and
    // the same way on both walls, never get flung by the roof push.
    struct FBankRun
    {
        double Side = 1.0;
        double Angle = 0.0;
        double CarriedOnBank = -1.0;
        double LostAt = -1.0;
        double LostUpZ = 1.0;
        FVector2D Exit = FVector2D::ZeroVector;
        double ExitSpeed = 0.0;
    };
    constexpr double Speed = 900.0;
    TSharedRef<TArray<FBankRun>> Runs = MakeShared<TArray<FBankRun>>();
    for (double Angle : {0.0, 35.0})
    {
        for (double Side : {1.0, -1.0})
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
                [=, this, Began = -1.0, Start = -1.0, Run = FBankRun(), Cruise = FCruise()]() mutable
                {
                    const double Now = World->GetTimeSeconds();
                    if (Began < 0.0)
                    {
                        Began = Now;
                        Run.Side = Side;
                        Run.Angle = Angle;
                        // Heading toward the wall on this side, turned Angle degrees along the pitch.
                        const double Yaw = Side * (90.0 - Angle);
                        const FVector Heading = FRotator(0, Yaw, 0).Vector();
                        const double Approach = 1100.0;
                        const FVector From(-1800.0 - Heading.X * Approach,
                            Side * (APaddleArena::HalfWidth - APaddleArena::BankRadius) - Heading.Y * Approach, APaddleCar::RideHeight);
                        Game->ResetPractice(*Car);
                        Car->ResetTo(FTransform(FRotator(0, Yaw, 0), From));
                        Ball->ResetTo(From + FVector(0, 0, APaddleCar::RoofHeight + APaddleBall::Radius + 0.5));
                        Car->Launch(Heading * Speed);
                        Ball->Launch(Heading * Speed);
                        return false;
                    }
                    Cruise.Drive(*Player, Speed);
                    const FRoofView Roof = ViewRoof(*Car, *Ball);
                    if (Start < 0.0)
                    {
                        if (Ball->IsSettling() || Car->IsSettling() || !Roof.bContact)
                        {
                            if (Now - Began < 1.0) return false;
                            AddError(TEXT("The ball never settled on the roof before the bank"));
                            Cruise.Release(*Player);
                            return true;
                        }
                        Start = Now;
                    }
                    const double UpZ = Car->GetActorUpVector().Z;
                    if (Run.LostAt < 0.0)
                    {
                        if (Roof.bContact)
                        {
                            if (UpZ < 0.97 && Run.CarriedOnBank < 0.0) Run.CarriedOnBank = Now - Start;
                        }
                        else
                        {
                            Run.LostAt = Now - Start;
                            Run.LostUpZ = UpZ;
                            Run.Exit = FVector2D(Roof.Local);
                            Run.ExitSpeed = FVector2D(Roof.Velocity).Size();
                        }
                    }
                    if (Run.LostAt < 0.0 && Now - Start < 3.0) return false;
                    Cruise.Release(*Player);
                    AddInfo(FString::Printf(TEXT("Bank %s %.0f deg: on the bank after %.3f s, contact lost %.3f s at car up Z %.2f, exit %s, exit speed across roof %.0f cm/s"),
                        Side > 0 ? TEXT("right wall") : TEXT("left wall"), Angle, Run.CarriedOnBank, Run.LostAt, Run.LostUpZ,
                        *Run.Exit.ToString(), Run.ExitSpeed));
                    TestTrue(TEXT("The ball is still carried when the car reaches the bank"), Run.CarriedOnBank >= 0.0);
                    TestTrue(TEXT("The ball leaves the roof as the car climbs"), Run.LostAt >= 0.0);
                    TestTrue(FString::Printf(TEXT("The ball rolls off, not launched (%.0f cm/s)"), Run.ExitSpeed), Run.ExitSpeed < 900.0);
                    Runs->Add(Run);
                    Game->ResetPractice(*Car);
                    return true;
                }));
        }
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
        {
            FCruise::Neutral(*Player);
            for (int32 Index = 0; Index + 1 < Runs->Num(); Index += 2)
            {
                const FBankRun& A = (*Runs)[Index];
                const FBankRun& B = (*Runs)[Index + 1];
                TestTrue(FString::Printf(TEXT("Mirrored bank runs at %.0f deg lose the ball at the same time (%.3f vs %.3f s)"), A.Angle, A.LostAt, B.LostAt),
                    FMath::Abs(A.LostAt - B.LostAt) <= 0.05);
                // The ball leaves over the curve in a short, sensitive contact, so mirrored runs may part by a
                // few steps at high frame rates (up to about 0.035 s and 11 cm measured at 200 FPS).
                TestTrue(FString::Printf(TEXT("Mirrored bank runs at %.0f deg leave from mirrored spots"), A.Angle),
                    FMath::Abs(A.Exit.X - B.Exit.X) < 15.0 && FMath::Abs(A.Exit.Y + B.Exit.Y) < 15.0);
            }
            return true;
        }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRoofRollTest, "PaddleLeague.Practice.RoofDribble.UncorrectedRollOff",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRoofRollTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("Roof roll-off requires the car and ball"));
        return false;
    }
    // An off-center ball rolls off toward the nearest edge without steering or throttle, the same way to
    // either side. Parked: 15, 30 and 50 cm on each axis and each diagonal. Driving: the sides, hood and rear.
    TSharedRef<TArray<FRoofRun>> Runs = MakeShared<TArray<FRoofRun>>();
    const TPair<const TCHAR*, FVector2D> Directions[] = {
        {TEXT("right"), FVector2D(0, 1)}, {TEXT("left"), FVector2D(0, -1)},
        {TEXT("hood"), FVector2D(1, 0)}, {TEXT("rear"), FVector2D(-1, 0)},
        {TEXT("hood right"), FVector2D(1, 1).GetSafeNormal()}, {TEXT("hood left"), FVector2D(1, -1).GetSafeNormal()},
        {TEXT("rear right"), FVector2D(-1, 1).GetSafeNormal()}, {TEXT("rear left"), FVector2D(-1, -1).GetSafeNormal()},
    };
    for (double Speed : {0.0, RoofRunSpeed})
    {
        for (const TPair<const TCHAR*, FVector2D>& Direction : Directions)
        {
            // 1 and 3 cm check that only contact jitter is ignored around the balance point.
            for (double Distance : {1.0, 3.0, 15.0, 30.0, 50.0})
            {
                const bool bDiagonal = Direction.Value.X * Direction.Value.Y != 0.0;
                if ((Distance < 10.0 && (Speed > 0.0 || Direction.Value.X != 0.0)) || (Speed > 0.0 && bDiagonal && Distance != 30.0)) continue;
                FRoofRun Run;
                Run.Name = FString::Printf(TEXT("%s %.0f cm at %.0f cm/s"), Direction.Key, Distance, Speed);
                Run.Offset = Direction.Value * Distance;
                Run.Speed = Speed;
                Runs->Add(Run);
            }
        }
    }
    for (int32 Index = 0; Index < Runs->Num(); ++Index)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Began = -1.0, Start = -1.0, StartSpeed = 0.0, Cruise = FCruise()]() mutable
            {
                FRoofRun& Run = (*Runs)[Index];
                const double Now = World->GetTimeSeconds();
                if (Began < 0.0)
                {
                    Began = Now;
                    PlaceOnRoof(*Game, *Car, *Ball, Run.Offset, Run.Speed);
                    return false;
                }
                if (Run.Speed > 0.0) Cruise.Drive(*Player, Run.Speed);
                const FRoofView Roof = ViewRoof(*Car, *Ball);
                if (Start < 0.0)
                {
                    if (Ball->IsSettling() || Car->IsSettling() || !Roof.bContact)
                    {
                        if (Now - Began < 1.0) return false;
                        AddError(FString::Printf(TEXT("%s: the ball never settled on the roof"), *Run.Name));
                        Cruise.Release(*Player);
                        return true;
                    }
                    Start = Now;
                    StartSpeed = Car->GetVelocity().X;
                    Run.From = FVector2D(Roof.Local);
                    // The car loses a little speed while its reset lands. Match the ball to it.
                    if (Run.Speed > 0.0) Ball->Launch(FVector(Car->GetVelocity().X, Car->GetVelocity().Y, 0.0));
                }
                if (Run.Edge < 0.0 && Roof.IsPastRim()) Run.Edge = Now - Start;
                if (Run.Loss < 0.0 && !Roof.bContact)
                {
                    Run.Loss = Now - Start;
                    Run.Exit = FVector2D(Roof.Local);
                    Run.CarAccel = (Car->GetVelocity().X - StartSpeed) / FMath::Max(Run.Loss, 0.01);
                }
                if (Run.Loss < 0.0 && Now - Start < 4.0) return false;
                Cruise.Release(*Player);
                const FVector2D Way = Run.Offset.GetSafeNormal();
                if (Run.Loss < 0.0) Run.Exit = FVector2D(Roof.Local);
                AddInfo(FString::Printf(TEXT("Roll-off %s: from %s edge %.3f s, contact lost %.3f s at %s, mean car accel %.1f"),
                    *Run.Name, *Run.From.ToString(), Run.Edge, Run.Loss, *Run.Exit.ToString(), Run.CarAccel));
                if (Run.Offset.Size() < 2.0)
                {
                    // The roof's slight grip (friction 0.02) is about the push at 2.5 cm, so a ball this close
                    // only creeps outward at first. It must never be drawn back toward the middle.
                    TestTrue(FString::Printf(TEXT("%s: the ball creeps outward"), *Run.Name), Run.Exit.Dot(Way) > Run.From.Dot(Way) + 0.25);
                    return true;
                }
                TestTrue(FString::Printf(TEXT("%s: the ball rolls off"), *Run.Name), Run.Edge > 0.0 && Run.Loss > 0.0);
                TestTrue(FString::Printf(TEXT("%s: the ball leaves toward its own edge"), *Run.Name), Run.Exit.GetSafeNormal().Dot(Way) > 0.9);
                return true;
            }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        FCruise::Neutral(*Player);
        Game->ResetPractice(*Car);
        const auto Find = [&Runs](const FVector2D& Offset, double Speed) -> const FRoofRun*
        {
            return Runs->FindByPredicate([&](const FRoofRun& Run) { return Run.Offset.Equals(Offset, 0.01) && Run.Speed == Speed; });
        };
        for (const FRoofRun& Run : *Runs)
        {
            // Compare each run on the right with its mirror image on the left.
            if (Run.Offset.Y <= 0.0 || Run.Offset.Size() < 2.0) continue;
            const FRoofRun* Mirror = Find(FVector2D(Run.Offset.X, -Run.Offset.Y), Run.Speed);
            if (!Mirror) continue;
            AddInfo(FString::Printf(TEXT("Mirror %s: edge %+.3f s, loss %+.3f s, exit %s vs %s"), *Run.Name,
                Run.Edge - Mirror->Edge, Run.Loss - Mirror->Loss, *Run.Exit.ToString(), *Mirror->Exit.ToString()));
            TestTrue(FString::Printf(TEXT("%s: mirrored starts give mirrored paths"), *Run.Name),
                FMath::Abs(Run.Edge - Mirror->Edge) <= 0.02 && FMath::Abs(Run.Loss - Mirror->Loss) <= 0.02
                && FMath::Abs(Run.Exit.X - Mirror->Exit.X) < 4.0 && FMath::Abs(Run.Exit.Y + Mirror->Exit.Y) < 4.0);
        }
        for (double Speed : {0.0, RoofRunSpeed})
        {
            for (const FVector2D& Way : {FVector2D(0, 1), FVector2D(0, -1), FVector2D(1, 0), FVector2D(-1, 0)})
            {
                const FRoofRun* Near = Find(Way * 15.0, Speed);
                const FRoofRun* Mid = Find(Way * 30.0, Speed);
                const FRoofRun* Far = Find(Way * 50.0, Speed);
                if (Mid && Speed == 0.0 && Way.Y != 0.0)
                {
                    TestTrue(FString::Printf(TEXT("%s reaches the side edge in about half a second"), *Mid->Name),
                        Mid->Edge >= 0.3 && Mid->Edge <= 0.8);
                }
                if (Mid && Far) TestTrue(TEXT("A ball further out rolls off sooner"), Far->Edge < Mid->Edge);
                if (Near && Mid) TestTrue(TEXT("A ball closer in rolls off later"), Near->Edge > Mid->Edge);
            }
        }
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRoofCarryTest, "PaddleLeague.Practice.RoofDribble.SteeredCarry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRoofCarryTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("Roof carry requires the car and ball"));
        return false;
    }
    // A driver who keeps correcting holds the ball through a long straight carry and an S-turn: placing the
    // ball a little to one side of the middle turns the car that way. Then the driver stops steering and
    // only holds the speed, and the ball soon rolls off.
    constexpr double Cruise = 1000.0;
    constexpr double Straight = 3.0;
    constexpr double Weave = 6.0;
    constexpr double Settle = 1.5;
    constexpr double LetGoLimit = 4.0;
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Began = -1.0, Start = -1.0, Driver = FRoofDriver(), Off = 0.0, LongestOff = 0.0, OffSince = -1.0,
            Drift = 0.0, StartYaw = 0.0, MostRight = 0.0, MostLeft = 0.0, SlowSpeed = 1e9, FastSpeed = 0.0,
            LetGo = -1.0, LetGoSpeed = 0.0, Hands = FCruise()]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0.0)
            {
                Began = Now;
                // Start a little off the middle so the driver has to recover it.
                PlaceOnRoof(*Game, *Car, *Ball, FVector2D(8, -10), Cruise);
                return false;
            }
            if (LetGo >= 0.0)
            {
                Hands.Drive(*Player, LetGoSpeed);
                const FRoofView Roof = ViewRoof(*Car, *Ball);
                if (Roof.bContact && Now - LetGo < LetGoLimit) return false;
                Hands.Release(*Player);
                AddInfo(FString::Printf(TEXT("Steered carry: without steering the ball left the roof after %.3f s at %s"),
                    Now - LetGo, *Roof.Local.ToCompactString()));
                TestTrue(TEXT("Without corrections the carry ends"), !Roof.bContact);
                Game->ResetPractice(*Car);
                return true;
            }
            if (Start < 0.0)
            {
                if (Ball->IsSettling() || Car->IsSettling()) return false;
                Start = Now;
                StartYaw = Car->GetActorRotation().Yaw;
            }
            const double Age = Now - Start;
            const double Speed = Car->GetVelocity().Size2D();
            FVector2D Target(FMath::Clamp(0.02 * (Cruise - Speed), -10.0, 10.0), 0.0);
            if (Age > Straight && Age < Straight + Weave)
            {
                Target.Y = 30.0 * FMath::Sin(2.0 * UE_PI * (Age - Straight) / Weave);
            }
            Driver.Drive(*Player, *Car, *Ball, Now, Target);

            const FRoofView Roof = ViewRoof(*Car, *Ball);
            const double Yaw = FRotator::NormalizeAxis(Car->GetActorRotation().Yaw - StartYaw);
            if (Roof.bContact && !Roof.IsPastRim())
            {
                OffSince = -1.0;
            }
            else
            {
                if (OffSince < 0.0) OffSince = Now;
                Off += World->GetDeltaSeconds();
                LongestOff = FMath::Max(LongestOff, Now - OffSince);
            }
            if (Age > 0.5) Drift = FMath::Max(Drift, FVector2D(Roof.Local).Size());
            if (Age > Straight)
            {
                MostRight = FMath::Max(MostRight, Yaw);
                if (Age > Straight + Weave * 0.5) MostLeft = FMath::Min(MostLeft, Yaw - MostRight);
                SlowSpeed = FMath::Min(SlowSpeed, Speed);
                FastSpeed = FMath::Max(FastSpeed, Speed);
            }
            if (Age < Straight + Weave + Settle && LongestOff < 0.25) return false;
            Driver.Release(*Player);
            AddInfo(FString::Printf(TEXT("Steered carry: %.2f s, off the roof %.3f s (longest %.3f s), widest offset %.1f cm, end %s"),
                Age, Off, LongestOff, Drift, *Roof.Local.ToCompactString()));
            AddInfo(FString::Printf(TEXT("Steered carry: turned %.1f deg right then %.1f deg back, speed %.0f to %.0f, %d steering reversals, mean steer %.2f"),
                MostRight, -MostLeft, SlowSpeed, FastSpeed, Driver.SteerReversals, Driver.SteerSum / FMath::Max(1, Driver.Samples)));
            TestTrue(TEXT("A corrected carry keeps the ball on the roof"), LongestOff < 0.1 && Roof.bContact);
            TestTrue(TEXT("Shifting the ball right turns the car right"), MostRight > 20.0);
            TestTrue(TEXT("Shifting it left reverses the turn"), MostLeft < -20.0);
            if (Roof.bContact)
            {
                LetGo = Now;
                LetGoSpeed = Car->GetVelocity().Dot(Car->GetActorForwardVector());
                return false;
            }
            Game->ResetPractice(*Car);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=] { FCruise::Neutral(*Player); return true; }));
    return true;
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
    TapKey(*Player, EKeys::Enter);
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
    const auto Launch = [](auto* Actor, FVector Velocity)
    {
        Actor->Launch(Velocity);
    };
    TapKey(*Player, EKeys::Enter);
    APaddleCar* Bot = Game->GetBot();
    if (!TestNotNull(TEXT("Bot is present"), Bot)) return false;
    const FVector Start = Car->GetActorLocation();
    SendKey(*Player, EKeys::W, IE_Pressed);
    SendKey(*Player, EKeys::LeftShift, IE_Pressed);

    enum class EStep { Countdown, Go, Play, Pause, Resume, Defence, Save, Pad, Bump, Impact, Return,
        Counter, PlayerOut, Lead, Restart,
        NewKickoff, LateShot, Final, Rematch, Extra, Expire, GoldenGoal, BotAttack, Result, Training };
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [=, this, Step = EStep::Countdown, Since = World->GetTimeSeconds(), SavedClock = 0., PausedFrames = 0]() mutable
        {
            const double Now = World->GetTimeSeconds();
            const double Age = Now - Since;
            const EDuelPhase Phase = Game->GetPhase();
            // The ball the game thread sees trails physics by a couple of steps. Read its velocity after that.
            const bool bHitSettled = Ball->GetLastCarHitTime() >= Since && Now - Ball->GetLastCarHitTime() > 0.05;
            if (Age > 9.0)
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
                    && Car->GetActorLocation().Equals(Start, 3) && Car->GetBoostCharge() == 50
                    && Bot->GetVelocity().Size() < 5);
                Capture(TEXT("Kickoff.png"));
                break;
            case EStep::Go:
                if (Phase != EDuelPhase::Kickoff) return false;
                TestTrue(TEXT("Clock waits for first contact"), Game->GetClock() == 300 && !Ball->HasKickoffTouch());
                TapKey(*Player, EKeys::R);
                TestTrue(TEXT("Training reset cannot interrupt a match"), Game->GetPhase() == EDuelPhase::Kickoff
                    && Car->GetActorLocation().Equals(Start, 8));
                break;
            case EStep::Play:
                if (Phase != EDuelPhase::Playing || Game->GetClock() > 299.8) return false;
                SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, EKeys::LeftShift, IE_Released);
                TestTrue(TEXT("Both cars contest the ball and spend boost"), Bot->GetBoostCharge() < 50
                    && Car->GetBoostCharge() < 50 && Ball->HasKickoffTouch() && Age > 0.9);
                Capture(TEXT("Challenge.png"));
                break;
            case EStep::Pause:
                if (Age < 0.15) return false;
                SavedClock = Game->GetClock();
                TapKey(*Player, EKeys::F1);
                Capture(TEXT("Pause.png"));
                break;
            case EStep::Resume:
                if (++PausedFrames < 15) return false;
                TestTrue(TEXT("Settings pause the match clock"), World->IsPaused() && Game->GetClock() == SavedClock);
                TapKey(*Player, EKeys::F1);
                break;
            case EStep::Defence:
                if (Age < 0.45) return false;
                Car->ResetTo(FTransform(FVector(-900, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 150, 0), FVector(3450, -490, APaddleCar::RideHeight)));
                Ball->ResetTo(FVector(450, 0, APaddleBall::Radius + 1));
                Launch(Ball, FVector(1670, 0, 0));
                break;
            case EStep::Save:
                if (!bHitSettled && Age < 2.4) return false;
                AddInfo(FString::Printf(TEXT("Match: defence after %.2f s at %s exit %s"), Age,
                    *Ball->GetActorLocation().ToCompactString(), *Ball->GetVelocity().ToCompactString()));
                TestTrue(TEXT("Defender intercepts shot before the goal"), Ball->GetLastCarHitTime() >= Since
                    && Ball->GetVelocity().X < 0 && Game->GetPlayerGoals() == 0);
                Capture(TEXT("Save.png"));
                break;
            case EStep::Pad:
                if (Age < 0.24) return false;
                Bot->ResetTo(FTransform(FVector(3240, 2350, APaddleCar::RideHeight)));
                break;
            case EStep::Bump:
                if (Age < 0.15) return false;
                TestTrue(TEXT("Bot can collect a pad"), Bot->GetBoostCharge() > APaddleCar::StartingBoost + 6);
                Ball->ResetTo(FVector(0, -1500, APaddleBall::Radius + 1));
                Car->ResetTo(FTransform(FVector(-2 * APaddleCar::HalfLength - 218, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(0, 0, APaddleCar::RideHeight)));
                Launch(Car, FVector(1400, 0, 0));
                break;
            case EStep::Impact:
                if (Age < 0.26) return false;
                TestTrue(TEXT("Normal bump displaces the bot without removing it"),
                    !Bot->IsOut() && Bot->GetActorLocation().X > 12);
                Car->ResetTo(FTransform(FVector(-460, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(0, 0, APaddleCar::RideHeight)));
                Launch(Car, FVector(3590, 0, 0));
                break;
            case EStep::Return:
                if (Age < 0.22) return false;
                TestTrue(TEXT("A direct top speed collision takes the bot out"), Bot->IsOut() && Bot->IsHidden());
                Capture(TEXT("Impact.png"));
                break;
            case EStep::Counter:
                if (Age < 2.55) return false;
                TestTrue(TEXT("Bot respawns in its own half"), !Bot->IsOut() && Bot->GetActorLocation().X > 2700);
                Car->ResetTo(FTransform(FVector(0, 0, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(460, 0, APaddleCar::RideHeight)));
                Launch(Bot, FVector(-3590, 0, 0));
                break;
            case EStep::PlayerOut:
                if (Age < 0.22) return false;
                TestTrue(TEXT("The bot can knock the player out too"), Car->IsOut() && !Bot->IsOut());
                Capture(TEXT("Respawn.png"));
                break;
            case EStep::Lead:
                if (Age < 2.55) return false;
                TestTrue(TEXT("Player returns wheels down in the mint half"), !Car->IsOut() && Car->GetActorLocation().X < -2700);
                Car->ResetTo(FTransform(FVector(1080, 0, APaddleCar::RideHeight)));
                Ball->ResetTo(FVector(1500, 0, APaddleBall::Radius + 1));
                Launch(Car, FVector(3000, 0, 0));
                break;
            case EStep::Restart:
                if (Phase != EDuelPhase::Goal) return false;
                SavedClock = Game->GetClock();
                TestTrue(TEXT("Copper goal gives one point to player"), Game->GetPlayerGoals() == 1 && Game->GetBotGoals() == 0);
                Capture(TEXT("Goal.png"));
                break;
            case EStep::NewKickoff:
                if (Phase != EDuelPhase::Kickoff) return false;
                TestTrue(TEXT("Goal break and countdown freeze the clock and restore both cars"),
                    Age >= 4.65 && Game->GetClock() == SavedClock && Game->GetPlayerGoals() == 1
                    && Bot->GetBoostCharge() >= 48 && Car->GetBoostCharge() == 50 && !Ball->HasKickoffTouch());
                break;
            case EStep::LateShot:
                if (Phase != EDuelPhase::Playing) return false;
                Game->Clock = 0.12;
                Ball->ResetTo(FVector(APaddleArena::HalfLength - 480, 0, 245));
                Launch(Ball, FVector(1750, 0, 60));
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
                TapKey(*Player, EKeys::Enter);
                TestTrue(TEXT("Rematch clears both scores and resets time"), Game->GetPhase() == EDuelPhase::Countdown
                    && Game->GetClock() == 300 && Game->GetBotGoals() == 0 && Game->GetPlayerGoals() == 0);
                break;
            case EStep::Expire:
                if (Phase != EDuelPhase::Playing) return false;
                Game->Clock = 0.09;
                Ball->ResetTo(FVector(0, 1600, 240));
                break;
            case EStep::GoldenGoal:
                if (!Game->IsOvertime() || Phase != EDuelPhase::Playing || Game->GetClock() < 0.2) return false;
                TestTrue(TEXT("Tie goes through another countdown and first touch"), Age > 4.0 && Age < 6.0);
                Car->ResetTo(FTransform(FRotator(0, 180, 0), FVector(-400, 900, APaddleCar::RideHeight)));
                Bot->ResetTo(FTransform(FRotator(0, 180, 0), FVector(-1900, 0, APaddleCar::RideHeight)));
                Ball->ResetTo(FVector(-2800, 0, APaddleBall::Radius + 1));
                break;
            case EStep::BotAttack:
                if (!bHitSettled) return false;
                TestTrue(TEXT("Bot shoots toward mint goal"), Ball->GetVelocity().X < -1000);
                Capture(TEXT("Overtime.png"));
                break;
            case EStep::Result:
                if (Phase != EDuelPhase::Finished) return false;
                TestTrue(TEXT("Mint goal ends overtime with a bot win"), Game->GetBotGoals() == 1 && Game->GetPlayerGoals() == 0);
                Capture(TEXT("GoldenGoal.png"));
                break;
            case EStep::Training:
                if (Age < 0.25) return false;
                TapKey(*Player, EKeys::F1);
                TapKey(*Player, EKeys::Gamepad_Special_Left);
                TestTrue(TEXT("Menu restores separate training"), !Game->IsDuel() && !Game->GetBot() && !World->IsPaused());
                return true;
            }
            Step = static_cast<EStep>(static_cast<int32>(Step) + 1);
            Since = Now;
            return false;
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
        for (const int32 Stiffness : {0, 100})
        {
            Paddle->Preferences.BallCamStiffness = Stiffness;
            Game->ResetPractice(*Car);
            Ball->ResetTo(FVector(-2100, 2000, 140));
            Car->CalcCamera(0.f, View);
            Car->ToggleBallCamera();
            Car->CalcCamera(0.1f, View);
            TestEqual(TEXT("Stiffness changes switch time to chase"), View.Rotation.Vector().GetSafeNormal2D().X > 0.98, Stiffness == 100);
            Car->CalcCamera(0.5f, View);
            Car->ToggleBallCamera();
            Car->CalcCamera(0.1f, View);
            TestEqual(TEXT("Stiffness changes switch time to ball cam"), View.Rotation.Vector().Y > 0.98, Stiffness == 100);
            Car->CalcCamera(0.5f, View);
            Ball->ResetTo(FVector(-2100, 0, 2700));
            Car->CalcCamera(0.016f, View);
            const FVector Local = View.Rotation.UnrotateVector(Car->GetActorLocation() - View.Location);
            const double Height = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * 9.0 / 16.0;
            TestTrue(TEXT("Car stays in frame under a high ball"), Local.Z < 0 && -Local.Z < Local.X * Height);
        }
        Paddle->Preferences = {};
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
                    Ball->ResetTo(FVector(-1200, -4250, 200));
                    Ball->Launch(FVector(0, 8200, 600));
                    return false;
                }
                if (Now - Began < 0.12) return false;
                const FMinimalViewInfo& View = Player->PlayerCameraManager->GetCameraCacheView();
                const FVector Target = (Ball->GetActorLocation() - View.Location).GetSafeNormal();
                AimError = FMath::Max(AimError, (View.Rotation.Vector() - Target).Size());
                const FVector Local = View.Rotation.UnrotateVector(Car->GetActorLocation() - View.Location);
                const double Height = FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5)) * 9.0 / 16.0;
                const double ScreenZ = Local.Z / (Height * FMath::Max(1., Local.X));
                HighestCar = FMath::Max(HighestCar, ScreenZ);
                LowestCar = FMath::Min(LowestCar, ScreenZ);
                if (Now - Began < 1.) return false;
                AddInfo(FString::Printf(TEXT("Fast pass stiffness %d aim error %.6f car %.3f to %.3f"),
                    Stiffness, AimError, LowestCar, HighestCar));
                TestTrue(TEXT("Ball cam tracks a fast ball exactly"), AimError < 0.0001);
                TestTrue(TEXT("Car stays in the lower half of the frame"), LowestCar > -1 && HighestCar < 0);
                Paddle->Preferences = {};
                Game->ResetPractice(*Car);
                return true;
            }));
    }

    for (double Gap : {65., 130., 25.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
            [=, this, Start = -1., Touch = -1., Peak = 0., Carry = 0., bCapture = false, bBoost = false, bCoast = false]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Start < 0)
                {
                    Start = Now;
                    Game->ResetPractice(*Car);
                    Car->ResetTo(FTransform(FVector(-APaddleCar::HalfLength - APaddleBall::Radius - Gap, 0, APaddleCar::RideHeight)));
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                if (Touch < 0 && Ball->HasKickoffTouch()) Touch = Now;
                const double Age = Now - Touch;
                if (Touch >= 0 && Age > 0.10 && !bBoost)
                {
                    SendKey(*Player, EKeys::LeftShift, IE_Pressed);
                    bBoost = true;
                }
                if (bBoost && Age > 0.35 && !bCoast)
                {
                    SendKey(*Player, EKeys::LeftShift, IE_Released);
                    SendKey(*Player, EKeys::W, IE_Released);
                    bCoast = true;
                }
                const FVector Relative = Ball->GetActorLocation() - Car->GetActorLocation();
                Peak = FMath::Max(Peak, Relative.Z);
                if (FMath::Abs(Relative.X) < APaddleCar::HalfLength && FMath::Abs(Relative.Y) < APaddleCar::HalfWidth
                    && FMath::Abs(Relative.Z - APaddleBall::Radius - APaddleCar::RoofHeight) < 20)
                    Carry += World->GetDeltaSeconds();
                if (Gap == 65 && Touch >= 0 && Age >= 0.75 && !bCapture)
                {
                    Capture(TEXT("Hood.png"));
                    bCapture = true;
                }
                if (Start + 2.0 > Now && (Touch < 0 || Age < 1.25)) return false;
                AddInfo(FString::Printf(TEXT("Control: gap %.0f peak %.0f carry %.2fs end %s"), Gap, Peak, Carry, *Relative.ToCompactString()));
                TestTrue(TEXT("A soft touch and boost set up a dribble"), Carry > 0.4);
                if (bBoost && !bCoast) SendKey(*Player, EKeys::LeftShift, IE_Released);
                if (!bCoast) SendKey(*Player, EKeys::W, IE_Released);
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
            TapKey(*Player, EKeys::F1);
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(2);
            Capture(TEXT("Stiffness.png"));
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.25f));
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([Player]
        {
            CastChecked<APaddlePlayerController>(Player)->SelectMenuSection(0);
            TapKey(*Player, EKeys::F1);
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
    TestEqual(TEXT("Normal carry height comes from the car's dimensions"), Carry, 86.0);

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
            PlaceOnRoof(*Game, *Car, *Ball, FVector2D::ZeroVector, 0.0);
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
    Sweep({0.0, 86.0, 106.0, 200.0, 400.0, 800.0, 1500.0, 2400.0},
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
                TestTrue(TEXT("The first 200 cm uses half the scale or more"),
                    State->Lob[3].Spread - Lowest >= 0.5 * (Sample.Spread - Lowest));
                const double CarrySlope = (State->Lob[2].Spread - State->Lob[1].Spread) / 20.0;
                const double HighSlope = (Sample.Spread - State->Lob[6].Spread) / 900.0;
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
    for (const double Gap : {260.0, 190.0, 150.0})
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
            TestTrue(TEXT("A quick tap lifts the car"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 70.0);
            TapKey(*Player, EKeys::E);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 0.42));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car]
        {
            TestTrue(FString::Printf(TEXT("A neutral second tap gives another upward impulse (Z velocity %.1f)"), Car->GetVelocity().Z),
                Car->GetVelocity().Z > 340.0);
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
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForWorldTime(World, StartedAt + 3.35));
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
        TestTrue(TEXT("Car rests with COM at 26 cm and the box forward and above it"),
            FMath::Abs(Mass.Z - 26) < 1 && Offset.Equals(FVector(-21, 0, -31), 0.1));
        for (UPrimitiveComponent* Part : TInlineComponentArray<UPrimitiveComponent*>(Car))
            if (Part != Body) TestFalse(TEXT("Cosmetic parts cannot collide"), Part->IsCollisionEnabled());

        int32 Tires = 0;
        for (USceneComponent* Hub : Body->GetAttachChildren())
        {
            if (!Hub->ComponentHasTag(TEXT("WheelHub"))) continue;
            for (USceneComponent* Part : Hub->GetAttachChildren())
            {
                if (!Part->GetRelativeLocation().IsNearlyZero()) continue;
                // The tire is centred on the axle. Measure the two diameters
                // in world space so non-uniform parent scaling is caught too.
                const FTransform& Pose = Part->GetComponentTransform();
                const double X = Pose.TransformVector(FVector(100, 0, 0)).Size();
                const double Y = Pose.TransformVector(FVector(0, 100, 0)).Size();
                TestTrue(TEXT("Tire is round and reaches the floor"),
                    FMath::IsNearlyEqual(X, Y, 0.01) && FMath::IsNearlyEqual(X * 0.5, Pose.GetLocation().Z, 1.0));
                ++Tires;
            }
        }
        TestEqual(TEXT("All four tires checked"), Tires, 4);
        return true;
    }));

    for (double Roll : {180., 90.})
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this, Began = -1., Stopped = -1.]() mutable
        {
            const double Now = World->GetTimeSeconds();
            if (Began < 0)
            {
                Began = Now;
                Car->ResetTo(FTransform(FRotator(0, 0, Roll), FVector(-3000, 1200, Roll == 180 ? APaddleCar::RoofHeight : APaddleCar::HalfWidth)));
                Car->Launch(FVector(1500, 0, 0));
                return false;
            }
            const double Age = Now - Began;
            if (Age < 0.1) return false;
            if (Stopped < 0 && Car->GetVelocity().Size2D() < 15) Stopped = Age;
            if (Age < 2.15) return false;
            AddInfo(FString::Printf(TEXT("Slide %.0f stopped %.2fs speed %.1f up %.2f"), Roll, Stopped,
                Car->GetVelocity().Size2D(), Car->GetActorUpVector().Z));
            TestTrue(TEXT("Body slide stops in about two seconds"), Stopped > 1.6 && Stopped < 2.1);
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
            if (FMath::Abs(Roll) > 160) TestTrue(TEXT("Roof recovery lifts the mass once"), Peak > 95 && Peak < 115);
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
                    Velocity.Dot(Direction.TravelDirection) > 745.0 && Velocity.GetSafeNormal2D().Dot(Direction.TravelDirection) > 0.99);
                if (Direction.bDiagonal) SendKey(*Player, EKeys::W, IE_Released);
                SendKey(*Player, Direction.Key, IE_Released);
                return true;
            }));
        if (Direction.Key == EKeys::W)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
                [this, World, Car, Start = 0.0]() mutable
                {
                    if (Start == 0.0)
                    {
                        Start = World->GetTimeSeconds();
                    }
                    if (World->GetTimeSeconds() < Start + 0.46)
                    {
                        return false;
                    }
                    AddInfo(FString::Printf(TEXT("Flip nose %s up %s height %.0f"),
                        *Car->GetActorForwardVector().ToCompactString(), *Car->GetActorUpVector().ToCompactString(), Car->GetActorLocation().Z));
                    TestTrue(TEXT("A capped front flip passes through inverted in flight"),
                        Car->GetActorUpVector().Z < -0.90 && Car->GetActorForwardVector().X < -0.90
                        && Car->GetActorLocation().Z > APaddleCar::RoofHeight + 50.0);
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
                [=, this, Began = -1., Flipped = -1., Countered = -1., bChecked = false]() mutable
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
                        TestTrue(TEXT("Counter-pitch halts pitch alone"), FMath::Abs(Spin.Y) < 0.1
                            && (bDiagonal ? Spin.X < -5.2 : Spin.Size() < 0.15));
                    }
                    if (Now - Flipped < 0.83) return false;
                    TestTrue(TEXT("Pitch remains locked after the torque interval"), FMath::Abs(Spin.Y) < 0.15);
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
                        Dodge == 1 ? Speed > 2860 && Speed < PaddlePhysics::Supersonic : Speed >= PaddlePhysics::Supersonic);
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
                    const FVector Start(Side * (APaddleArena::HalfLength - 500), 350, APaddleCar::RideHeight);
                    Car->ResetTo(FTransform(FRotator(0, Side > 0 ? 0 : 180, 0), Start));
                    Car->Launch(FVector(2600 * Side, 0, 0));
                    SendKey(*Player, EKeys::W, IE_Pressed);
                    return false;
                }
                const FVector P = Car->GetActorLocation();
                const FVector Up = Car->GetActorUpVector();
                bWall |= P.X * Side > APaddleArena::HalfLength + 1100 && Up.X * Side < -0.85;
                bRoof |= bWall && Up.Z < -0.85 && P.Z > APaddleArena::GoalHeight - 160;
                const bool bExited = bRoof && P.X * Side < APaddleArena::HalfLength - 100;
                if (!bExited && Now - Began < 2.5) return false;
                SendKey(*Player, EKeys::W, IE_Released);
                AddInfo(FString::Printf(TEXT("Goal %.0f wall %d roof %d exit %s speed %.0f"),
                    Side, bWall, bRoof, *P.ToCompactString(), -Side * Car->GetVelocity().X));
                TestTrue(TEXT("Car follows the back wall and roof out at speed"),
                    bExited && -Side * Car->GetVelocity().X > 0.9 * 2600);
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

    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 1.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestTrue(TEXT("Boost carries the car above its normal top speed"), Car->GetVelocity().X > 2600.0);
            TestTrue(TEXT("Holding boost spends charge"),
                Car->GetBoostCharge() > 0.0 && Car->GetBoostCharge() < APaddleCar::StartingBoost - 15.0);
            return true;
        }));

    APaddleArena* Arena = CastChecked<APaddleArena>(UGameplayStatics::GetActorOfClass(World, APaddleArena::StaticClass()));
    int32 LargeCount = 0;
    for (const auto& Pad : Arena->BoostPads) LargeCount += Pad.bLarge ? 1 : 0;
    TestEqual(TEXT("Six large pads"), LargeCount, 6);
    TestEqual(TEXT("Twenty-eight small pads"), Arena->BoostPads.Num() - LargeCount, 28);
    const FTransform PadLocation(FVector(-3240 + 215, -2350, APaddleCar::RideHeight));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.9f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, PadLocation]
        {
            TestEqual(TEXT("Boost stops at zero charge"), Car->GetBoostCharge(), 0.0);
            SendKey(*Player, EKeys::LeftShift, IE_Released);
            return true;
        }));
    // Let the release reach the physics step before the car lands on the pad.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.05f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Car, PadLocation]
        {
            Car->ResetTo(FTransform(PadLocation.GetLocation() + FVector(2, 0, 0)));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, PadLocation]
        {
            TestEqual(TEXT("217 cm is outside the small pad"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
            Car->ResetTo(PadLocation);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, PadLocation]
        {
            TestEqual(TEXT("An active arena pad refills the tank"), Car->GetBoostCharge(), APaddleCar::StartingBoost + 12.0);
            Car->ResetTo(PadLocation);
            Car->RefillBoost(45.0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestEqual(TEXT("A cooling pad cannot be picked up twice"), Car->GetBoostCharge(), 95.0);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 3.9f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, Game]
        {
            TestEqual(TEXT("The pad recharges and respects the tank limit"), Car->GetBoostCharge(), APaddleCar::MaxBoost);
            Game->ResetPractice(*Car);
            Car->ResetTo(FTransform(FVector(313, 5270, APaddleCar::RideHeight)));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestEqual(TEXT("313 cm is outside the large pad"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
            Car->ResetTo(FTransform(FVector(311, 5270, APaddleCar::RideHeight)));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestEqual(TEXT("A large pad fills the entire tank"), Car->GetBoostCharge(), APaddleCar::MaxBoost);
            Car->ResetTo(FTransform(FVector(311, 5270, APaddleCar::RideHeight)));
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 9.45f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car]
        {
            TestEqual(TEXT("Large pad is cooling before ten seconds"), Car->GetBoostCharge(), APaddleCar::StartingBoost);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.65f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Car, Game]
        {
            TestEqual(TEXT("Large pad is ready after ten seconds"), Car->GetBoostCharge(), APaddleCar::MaxBoost);
            Game->ResetPractice(*Car);
            return true;
        }));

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
    const bool bFocused = Player->bFocused;
    const int32 Section = Player->MenuSection;
    const int32 Row = Player->SelectedRow;
    Player->BindingsSlot = TEXT("PaddleVideoTest-") + FGuid::NewGuid().ToString();
    FPaddlePreferences& P = Player->Preferences;
    P = {};
    TestEqual(TEXT("Gameplay default"), P.FrameLimit(144, false, true), 200);
    TestEqual(TEXT("Menu default"), P.FrameLimit(144, true, true), 60);
    TestEqual(TEXT("Background default"), P.FrameLimit(144, false, false), 60);
    TestFalse(TEXT("VSync and counter default to off"), P.bVSync || P.bShowFPS);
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

    const bool bLive = Player->CanApplyVideo();
    Player->OnFocusChanged(true);
    Player->ApplyVideo(false);
    if (bLive) TestEqual(TEXT("Live gameplay limit"), GEngine->GetMaxFPS(), 200.f);
    TapKey(*Player, EKeys::F1);
    if (bLive) TestEqual(TEXT("Live menu limit"), GEngine->GetMaxFPS(), 60.f);
    Player->SelectMenuSection(2);
    TapKey(*Player, EKeys::Tab);
    TestEqual(TEXT("Tab opens video"), Player->MenuSection, 3);
    TapKey(*Player, EKeys::Up);
    TapKey(*Player, EKeys::Down);
    TestEqual(TEXT("Footer wraps to display mode"), Player->SelectedRow, APaddlePlayerController::FirstVideo);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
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
    }
    if (bLive)
    {
        TestEqual(TEXT("Menu cap takes effect immediately"), GEngine->GetMaxFPS(), 120.f);
        TestTrue(TEXT("VSync enabled in engine"), GEngine->GetGameUserSettings()->IsVSyncEnabled());
    }
    Player->SelectMenuSection(2);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("View reset preserves video"), P.GameFPS, 240);
    P.FieldOfView = 94;
    Player->SelectMenuSection(3);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("Video reset preserves view"), P.FieldOfView, 94);
    TestTrue(TEXT("Video reset restores defaults"), P.GameFPS == 200 && P.IdleFPS == 60 && !P.bVSync && !P.bShowFPS);
    Player->SelectMenuSection(3);
    if (FParse::Param(FCommandLine::Get(), TEXT("VideoScreens")))
    {
        FScreenshotRequest::RequestScreenshot(TEXT("Video.png"), true, false);
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.35f));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep([=, this]
    {
        TapKey(*Player, EKeys::F1);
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
        Player->Preferences = Original;
        Player->MenuSection = Section;
        Player->SelectedRow = Row;
        Player->bFocused = bFocused;
        Player->ApplyVideo(false);
        return true;
    }));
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
    Player->BindingsSlot = TEXT("PaddleControllerTest-") + FGuid::NewGuid().ToString();
    Player->SelectedRow = APaddlePlayerController::ControlCount - 1;

    TapKey(*Player, EKeys::Gamepad_Special_Right);
    TestTrue(TEXT("The controller menu pauses practice"), Player->IsControlsMenuOpen() && World->IsPaused());
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    TestEqual(TEXT("Restore defaults assigns the right trigger"),
        Player->GetBinding(EPaddleControl::Accelerate), EKeys::Gamepad_RightTriggerAxis);
    TestEqual(TEXT("Restore defaults assigns the boost button"),
        Player->GetBinding(EPaddleControl::Boost), EKeys::Gamepad_FaceButton_Right);
    TestEqual(TEXT("Restore defaults assigns the jump button"),
        Player->GetBinding(EPaddleControl::Jump), EKeys::Gamepad_FaceButton_Left);
    TapKey(*Player, EKeys::Gamepad_RightShoulder);
    TestEqual(TEXT("Right shoulder opens aerial bindings"), Player->GetMenuSection(), 1);
    SendAxis(*Player, EKeys::Gamepad_LeftX, -0.85f);
    SendAxis(*Player, EKeys::Gamepad_LeftX, 0.0f);
    TestEqual(TEXT("The left stick opens driving bindings"), Player->GetMenuSection(), 0);
    TapKey(*Player, EKeys::Gamepad_DPad_Right);
    TestEqual(TEXT("D-pad right opens aerial bindings"), Player->GetMenuSection(), 1);
    for (int32 Row = Player->GetSelectedRow(); Row < static_cast<int32>(EPaddleControl::AirRoll); ++Row)
    {
        TapKey(*Player, EKeys::Gamepad_DPad_Down);
    }
    TapKey(*Player, EKeys::Gamepad_FaceButton_Top);
    TestEqual(TEXT("Y clears the selected gamepad action"), Player->GetBinding(EPaddleControl::AirRoll), EKeys::Invalid);
    TapKey(*Player, EKeys::Gamepad_DPad_Down);
    TapKey(*Player, EKeys::Delete);
    TestEqual(TEXT("Two bindings can be cleared"), Player->GetBinding(EPaddleControl::AirRollLeft), EKeys::Invalid);
    TapKey(*Player, EKeys::Gamepad_DPad_Left);
    TapKey(*Player, EKeys::Gamepad_Special_Right);

    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [Player]
        {
            SendAxis(*Player, EKeys::Gamepad_RightTriggerAxis, 0.8f);
            SendAxis(*Player, EKeys::Gamepad_LeftX, 0.32f);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.35f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, CarStart]
        {
            const float Steering = Player->GetGamepadValue(EPaddleControl::SteerRight);
            TestTrue(FString::Printf(TEXT("A partial stick deflection gives partial steering (%.3f)"), Steering),
                Steering > 0.12f && Steering < 0.23f);
            TestTrue(TEXT("The default right trigger drives the car"), Car->GetActorLocation().X > CarStart.X + 20.0);
            TestEqual(TEXT("Rightward deflection does not steer left"),
                Player->GetGamepadValue(EPaddleControl::SteerLeft), 0.0f);

            TapKey(*Player, EKeys::F1);
            TapKey(*Player, EKeys::Enter);
            SendAxis(*Player, EKeys::Gamepad_RightTriggerAxis, 0.8f);
            TapKey(*Player, EKeys::Gamepad_RightTrigger);
            TestTrue(TEXT("Capture ignores a trigger held before opening the menu"), Player->IsCapturingBinding());
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.35f);
            TapKey(*Player, EKeys::Gamepad_LeftTrigger);
            TestTrue(TEXT("A small trigger movement does not finish capture"), Player->IsCapturingBinding());
            SendAxis(*Player, EKeys::Gamepad_LeftTriggerAxis, 0.8f);
            TestEqual(TEXT("The newly captured input is bound"), Player->GetBinding(EPaddleControl::Accelerate),
                EKeys::Gamepad_LeftTriggerAxis);
            TestEqual(TEXT("Assigning an occupied input swaps bindings"), Player->GetBinding(EPaddleControl::Reverse),
                EKeys::Gamepad_RightTriggerAxis);

            TapKey(*Player, EKeys::Enter);
            TapKey(*Player, EKeys::Gamepad_LeftShoulder);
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
            TapKey(*Player, EKeys::Gamepad_DPad_Down);
            TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
            TapKey(*Player, EKeys::Gamepad_DPad_Left);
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
            TestTrue(TEXT("A remapped gamepad button activates boost"), Car->GetBoostCharge() < APaddleCar::StartingBoost);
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
            Player->SelectMenuSection(2);
            Player->AdjustPreference(APaddlePlayerController::FirstPreference, 1);
            Player->AdjustPreference(APaddlePlayerController::FirstPreference + 1, -1);
            Player->AdjustPreference(APaddlePlayerController::FirstPreference + 2, 1);
            Player->AdjustPreference(APaddlePlayerController::FirstPreference + 3, 1);
            FMinimalViewInfo View;
            Car->CalcCamera(0.1f, View);
            TestEqual(TEXT("Camera uses the selected FOV"), View.FOV, 84.0f);
            Player->Preferences = Original;
            Player->SelectedRow = Row;
            Player->MenuSection = Section;
            APaddlePlayerController* Reloaded = SpawnController(Player->BindingsSlot);
            if (TestNotNull(TEXT("A new player controller can load the saved bindings"), Reloaded))
            {
                TestEqual(TEXT("Saved controller button is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::Accelerate), EKeys::Gamepad_LeftShoulder);
                TestEqual(TEXT("Camera distance persists"), Reloaded->GetPreferences().Distance, 635);
                TestEqual(TEXT("Field of view persists"), Reloaded->GetPreferences().FieldOfView, 84);
                TestEqual(TEXT("Stick dead zone persists"), Reloaded->GetPreferences().DeadZonePercent, 20);
                TestEqual(TEXT("Ball cam stiffness persists"), Reloaded->GetPreferences().BallCamStiffness, 85);
                TestEqual(TEXT("Saved analog stick direction is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::SteerLeft), EKeys::Gamepad_RightStick_Down);
                TestEqual(TEXT("A remapped boost button is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::Boost), EKeys::Gamepad_FaceButton_Left);
                TestEqual(TEXT("A remapped jump button is loaded on startup"),
                    Reloaded->GetBinding(EPaddleControl::Jump), EKeys::Gamepad_DPad_Left);
                TestEqual(TEXT("Clearing a binding survives save and reload"),
                    Reloaded->GetBinding(EPaddleControl::AirRoll), EKeys::Invalid);
                TestEqual(TEXT("Multiple unbound controls survive save and reload"),
                    Reloaded->GetBinding(EPaddleControl::AirRollLeft), EKeys::Invalid);
                Reloaded->Destroy();
            }

            const FString LegacySlot = Player->BindingsSlot + TEXT("-legacy");
            UPaddleControllerSave* Legacy = NewObject<UPaddleControllerSave>();
            Legacy->Bindings = Player->Bindings;
            Legacy->Bindings.SetNum(static_cast<int32>(EPaddleControl::Boost));
            Legacy->Bindings[static_cast<int32>(EPaddleControl::Powerslide)] = EKeys::Gamepad_FaceButton_Right;
            if (TestTrue(TEXT("The test can create a pre-boost save"), UGameplayStatics::SaveGameToSlot(Legacy, LegacySlot, 0)))
            {
                Reloaded = SpawnController(LegacySlot);
                if (TestNotNull(TEXT("A player controller can load the pre-boost save"), Reloaded))
                {
                    TestEqual(TEXT("The former brake binding carries over to powerslide"),
                        Reloaded->GetBinding(EPaddleControl::Powerslide), EKeys::Gamepad_FaceButton_Right);
                    TestEqual(TEXT("The existing steering binding is preserved"),
                        Reloaded->GetBinding(EPaddleControl::SteerLeft), EKeys::Gamepad_RightStick_Down);
                    TestEqual(TEXT("Boost gets a free button when its default is taken"),
                        Reloaded->GetBinding(EPaddleControl::Boost), EKeys::Gamepad_RightShoulder);
                    Reloaded->Destroy();
                }
            }
            Legacy->Bindings = Player->Bindings;
            Legacy->Bindings.SetNum(static_cast<int32>(EPaddleControl::Jump));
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
            SendKey(*Player, EKeys::Gamepad_FaceButton_Top, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.15f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, Player, Car, CarStart]
        {
            TestTrue(TEXT("The gamepad reset returns the car to its starting position"),
                Car->GetActorLocation().Equals(CarStart, 10.0));
            SendKey(*Player, EKeys::Gamepad_FaceButton_Top, IE_Released);
            SendKey(*Player, EKeys::Gamepad_DPad_Left, IE_Pressed);
            return true;
        }));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleWaitForPlay(World, 0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FPaddlePracticeStep(
        [this, World, Player, Car, OriginalBindings, OriginalRow, OriginalSlot]
        {
            TestTrue(TEXT("A remapped gamepad button jumps"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 55.0);
            SendKey(*Player, EKeys::Gamepad_DPad_Left, IE_Released);
            World->GetAuthGameMode<APaddleGameMode>()->ResetPractice(*Car);
            Player->FlushPressedKeys();
            UGameplayStatics::DeleteGameInSlot(Player->BindingsSlot, 0);
            Player->BindingsSlot = OriginalSlot;
            Player->Bindings = OriginalBindings;
            Player->SelectedRow = OriginalRow;
            return true;
        }));

    return true;
}

#endif

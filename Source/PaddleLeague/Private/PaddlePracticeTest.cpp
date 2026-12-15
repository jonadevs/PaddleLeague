#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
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
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddlePhysics.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tests/AutomationCommon.h"

namespace
{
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
                    TestTrue(TEXT("Reset restores neutral inlays"), BallLight(*Ball).Equals(FLinearColor(0.42f, 0.58f, 0.65f)));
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
                if (Run == 0) TestTrue(TEXT("A soft push stays low"), Peak < APaddleBall::Radius + 13 && Exit.X < 650);
                // Strength and angle against the reference hit model are measured in PaddleLeague.Practice.BallHits.
                if (Run == 1) TestTrue(TEXT("A medium strike lifts"), Peak > 180 && Peak < 450);
                if (Run == 2) TestTrue(TEXT("A hard strike goes high and straight"), Peak > 310 && Exit.X > PaddlePhysics::MaxSpeed && FMath::Abs(Exit.Y) < 80);
                if (Run == 2) TestEqual(TEXT("The straight shot scores once"), Game->GetGoalsScored(), StartingGoals + 1);
                if (Run == 3) TestTrue(TEXT("A glancing strike deflects sideways and rises less than a square one"), Exit.Y > 700 && Exit.Z < Exit.Size2D() * 0.36);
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
                // A faster push lifts the ball into the curve of the bank rather than rolling it up, so it climbs less far.
                TestTrue(TEXT("Car follows the ball up the wall"), Peak > 450 && Jump > 0);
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

    // Puts the ball on the roof at an offset from the middle, with car and ball at the same speed. It lands from a
    // millimetre, slower than a touch, so the hit push leaves it where it was put (APaddleBall::PushMinApproach).
    void PlaceOnRoof(APaddleGameMode& Game, APaddleCar& Car, APaddleBall& Ball, const FVector2D& Offset, double Speed)
    {
        Game.ResetPractice(Car);
        Car.ResetTo(FTransform(RoofRunStart));
        Ball.ResetTo(RoofRunStart + FVector(Offset.X, Offset.Y, APaddleCar::RoofHeight + APaddleBall::Radius + 0.1));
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
    // The first physics step of the match puts the car on the first kickoff lane.
    const FVector Start(-2450 * APaddleArena::LayoutX, -1150 * APaddleArena::LayoutY, APaddleCar::RideHeight);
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
                TapKey(*Player, EKeys::F1);
                Capture(TEXT("Pause.png"));
                break;
            case EStep::Resume:
                // A step the last frame before the pause already queued may still land; count from the paused clock.
                if (++PausedFrames == 2) SavedClock = Game->GetClock();
                if (PausedFrames < 15) return false;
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
                TestTrue(TEXT("The defending bot turns the inlays orange"), BallLight(*Ball).R >= 1.0f && BallLight(*Ball).B < 0.1f);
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

    // 180 s on the clock, compared over the first 195 s of match steps: goals, kickoffs and the final whistle. The bots'
    // first goal moves with any physics change (140 s after the stuck-car recovery), so the clock leaves room.
    constexpr double MatchClock = 180.0;
    constexpr int64 CompareSteps = 195 * PaddlePhysics::StepsPerSecond;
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
    const auto Keep = [](const FPaddleMatchTrace& Trace)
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
        [=, this, Run = 0, Runs = TArray<FRun>(), Frames = 0, WarmUntil = -1.0, Started = World->GetTimeSeconds()]() mutable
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
                Begin();
                return false;
            }
            ++Frames;
            if (Run == 1)
            {
                if (bFixedStep) FApp::SetFixedDeltaTime(Uneven[Frames % UE_ARRAY_COUNT(Uneven)]);
                else if (Frames % 7 == 0) FPlatformProcess::Sleep(0.03f);
            }
            if (Game->GetMatchTrace().Steps < CompareSteps) return false;

            FRun Done = Keep(Game->GetMatchTrace());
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
            TestTrue(TEXT("The match reached the end of regulation"), A.Events.ContainsByPredicate([](const FString& Event)
            {
                return Event.Contains(TEXT(" final ")) || Event.Contains(TEXT(" overtime"));
            }));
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
            // As in the reference game, a high ball tilts the view up and the car sinks low in the frame, or out of
            // it. The camera stays on its boom instead of backing away to keep the car in view.
            const double Boom = FVector::Dist(View.Location, Car->GetActorLocation());
            TestTrue(FString::Printf(TEXT("Ball cam stays on its boom under a high ball (%.0f cm)"), Boom),
                Boom <= Paddle->Preferences.CameraDistanceCm() + 1.0 && Local.Z < 0);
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

    // Gentle nudges, from run-ups that touch the ball at about 300, 420 and 500 cm/s. From about 600 cm/s the hit push
    // lifts the ball by itself (PaddleLeague.Practice.BallHits), so it is in the air before the boost can pop it.
    for (double Gap : {65., 45., 25.})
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
                PlaceOnRoof(*Game, *Car, *Ball, FVector2D::ZeroVector, 0.0);
                if (Car->IsBallCameraActive() != bBallCam) TapKey(*Player, EKeys::V);
                return false;
            }
            const bool bSettled = !Ball->IsSettling() && !Car->IsSettling() && ViewRoof(*Car, *Ball).bContact;
            if (!bSettled || Now - Began < 1.5)
            {
                if (Now - Began < 3.0) return false;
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
                // The imported wheel spins around local Y. Use the actual asset bounds, also
                // available when cooked, and include parent scaling in both radial directions.
                const UStaticMeshComponent* Wheel = Cast<UStaticMeshComponent>(Part);
                if (!Wheel || !Wheel->GetStaticMesh()) continue;
                const FVector Extent = Wheel->GetStaticMesh()->GetBounds().BoxExtent;
                const FTransform& Pose = Part->GetComponentTransform();
                const double X = Pose.TransformVector(FVector(Extent.X, 0, 0)).Size();
                const double Z = Pose.TransformVector(FVector(0, 0, Extent.Z)).Size();
                TestTrue(TEXT("Tire is round and reaches the floor"),
                    FMath::IsNearlyEqual(X, Z, 0.005) && FMath::IsNearlyEqual(X, APaddleCar::WheelRadius, 0.005)
                    && FMath::IsNearlyEqual(Z, Pose.GetLocation().Z, 1.0));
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
            if (Roll == 180)
            {
                TestTrue(TEXT("Roof slide stops in about two seconds"), Stopped > 1.6 && Stopped < 2.1);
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
    const TArray<FIntPoint> OriginalModes = Player->ModeOverride;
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
    const TArray<FIntPoint> Listed = FPaddlePreferences::MakeResolutionOptions({{1280, 720}, {1024, 768}, {1280, 720},
        {800, 600}, {99999, 99999}, Desktop, {1920, 1080}}, {1920, 1080});
    TestTrue(TEXT("Options: native first, sorted, deduplicated, no desktop, no tiny or oversize modes"),
        Listed == TArray<FIntPoint>({{0, 0}, {1280, 720}, {1024, 768}}));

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
    Player->SelectMenuSection(2);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("View reset preserves video"), P.GameFPS, 240);
    TestEqual(TEXT("View reset preserves render scale"), P.RenderScale, 75);
    P.FieldOfView = 94;
    Player->SelectMenuSection(3);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("Video reset preserves view"), P.FieldOfView, 94);
    TestTrue(TEXT("Video reset restores defaults"), P.GameFPS == 200 && P.IdleFPS == 60 && !P.bVSync && !P.bShowFPS);
    TestTrue(TEXT("Video reset restores native and 100%"), P.ResolutionX == 0 && P.ResolutionY == 0 && P.RenderScale == 100);
    if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
    {
        TestEqual(TEXT("Video reset reaches the renderer"), Variable->GetFloat(), 100.0f);
    }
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
    const TArray<FKey> ExpectedDefaults = {
        EKeys::Gamepad_RightTriggerAxis, EKeys::Gamepad_LeftTriggerAxis,
        EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right,
        EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_Special_Left,
        EKeys::Gamepad_RightShoulder, EKeys::Gamepad_FaceButton_Bottom,
        EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Up, EKeys::Invalid,
        EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick,
        EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_FaceButton_Left
    };
    TestTrue(TEXT("Fresh controller uses the full default layout"),
        GetDefault<APaddlePlayerController>()->Bindings == ExpectedDefaults);
    TestTrue(TEXT("Restore defaults uses the full default layout"), Player->Bindings == ExpectedDefaults);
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
    TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
    TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
    TestEqual(TEXT("The unbound modifier can be assigned"), Player->GetBinding(EPaddleControl::AirRoll), EKeys::Gamepad_FaceButton_Right);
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

namespace
{
    // What a wall run shows, gathered frame by frame.
    struct FWallViewTrack
    {
        double Began = -1.0;
        double StageAt = -1.0;
        double Settled = -1.0;
        int32 Stage = 0;
        bool bWall = false;
        bool bRoof = false;
        bool bShot = false;
        // Ball aim and car framing. Car position is in fractions of the half frame, negative is low.
        double AimError = 0.0;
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
            if (FVector::Dist(Fade.GetPatchFrame(Patch).TransformPositionNoScale(Box.GetCenter()), Eye) > 4000.0) ++Far;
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
        const bool bBoost = Run == ERun::Ceiling || Run == ERun::JumpAway;
        const bool bReverse = Run == ERun::Right || Run == ERun::Left || Run == ERun::Corner || Run == ERun::Dribble
            || Run == ERun::StiffRight || Run == ERun::ChaseCam;
        const double Side = Run == ERun::Left ? -1.0 : 1.0;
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
                    Paddle->Preferences.BallCamStiffness = Run == ERun::Right ? 0 : Run == ERun::StiffRight ? 100 : 80;
                    if (bFar) Paddle->Preferences.Distance = 810;
                    Game->ResetPractice(*Car);
                    if (Run == ERun::GoalBack)
                    {
                        Car->ResetTo(FTransform(FVector(APaddleArena::HalfLength - 500, 350, APaddleCar::RideHeight)));
                        Car->Launch(FVector(2600, 0, 0));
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
                        Track.bRoof |= Track.bWall && Up.Z < -0.85 && Position.Z > APaddleArena::GoalHeight - 160;
                        if (Track.bWall && !Track.bShot)
                        {
                            Capture(TEXT("Back"));
                            Track.bShot = true;
                        }
                        if ((Track.bRoof && Position.X < APaddleArena::HalfLength - 100) || Age > 3.0) Track.Stage = 3;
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
                    TestTrue(FString::Printf(TEXT("%s fades only near patches"), Name), Track.FarFaded == 0 && Track.Faded <= 8);
                    TestTrue(FString::Printf(TEXT("%s fades gradually"), Name), Track.OpacityDrop <= Track.DropAllowed);
                    if (Run != ERun::Ceiling) TestTrue(FString::Printf(TEXT("%s keeps the ceiling"), Name), Track.CeilingFaded <= 2);
                    if (bTrack)
                    {
                        TestTrue(FString::Printf(TEXT("%s keeps the ball centred"), Name), Track.AimError < 0.05);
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
                        // Runs start and end on a timer, so the two series can be offset by a frame or two at high frame
                        // rates. Align them at the best offset of up to two frames, then compare the frames both have.
                        const TArray<double>& Soft = *SoftGlide;
                        const TArray<double>& Stiff = Track.GlideSeries;
                        double Difference = 1.0;
                        if (FMath::Abs(Soft.Num() - Stiff.Num()) <= 2)
                        {
                            for (int32 Shift = -2; Shift <= 2; ++Shift)
                            {
                                double Largest = 0.0;
                                for (int32 Index = FMath::Max(0, -Shift); Index < Soft.Num() && Index + Shift < Stiff.Num(); ++Index)
                                {
                                    Largest = FMath::Max(Largest, FMath::Abs(Soft[Index] - Stiff[Index + Shift]));
                                }
                                Difference = FMath::Min(Difference, Largest);
                            }
                        }
                        AddInfo(FString::Printf(TEXT("Glide at stiffness 0 and 100 differs by %.6f rad over %d frames"), Difference, Track.GlideSeries.Num()));
                        // When the frame time doesn't divide the physics step (200 FPS), the two runs sample the
                        // smoothed car pose at slightly different points between steps: about 0.0004 rad. A stiffness
                        // leak between 0 and 100 would be orders of magnitude larger.
                        TestTrue(TEXT("Stiffness only changes camera switches"), Difference < 1e-3);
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
        {FVector(0, 3000, 1500), FVector(1, 0, 0), APaddleArena::HalfLength, TEXT("end wall")},
        {FVector(0, 0, 1500), FVector(0, 0, 1), APaddleArena::RoofHeight - 1500, TEXT("ceiling")},
        {FVector(4000, 2000, 2500), FVector(0, 0, 1), APaddleArena::RoofHeight - 2500, TEXT("ceiling by a beam")},
        {FVector(0, 0, 1500), FVector(1, 1, 0).GetSafeNormal(),
            (APaddleArena::HalfLength + APaddleArena::HalfWidth - APaddleArena::CornerCut) / UE_SQRT_2, TEXT("corner")},
        {FVector(APaddleArena::HalfLength - 200, 0, APaddleArena::GoalHeight * 0.5), FVector(1, 0, 0), APaddleArena::GoalDepth + 200, TEXT("goal back")},
        {FVector(APaddleArena::HalfLength - 400, 0, 1000), FVector(1, 0, 0), 400 - 153 * 0.5, TEXT("crossbar")},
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
    for (int32 Frame = 0; Frame < 18; ++Frame) Fade.Update(Inside, Centre, 1.0 / 60.0);
    if (Watched != INDEX_NONE && WatchedParts.Num() > 0)
    {
        const double Partial = Fade.GetOpacity(Watched);
        FLinearColor Shown = FLinearColor::Black;
        UMaterialInterface* Material = WatchedParts[0]->GetMaterial(0);
        if (Material) Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Shown);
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
        TestTrue(TEXT("Restored parts use their opaque material"), Material && Material->GetBlendMode() == BLEND_Opaque);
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
                Collides += Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Mesh->ContainsPhysicsTriMeshData(true);
                Sections += Mesh->GetNumSections();
                for (int32 Section = 0; Section < Mesh->GetNumSections(); ++Section) Triangles += Mesh->GetProcMeshSection(Section)->ProcIndexBuffer.Num() / 3;
            }
        }
    }
    AddInfo(FString::Printf(TEXT("Enclosure: %d cable patches with %d mesh sections and %d triangles (%.1f sections per patch), visible extent %s to %s, %d visible shadow casters"),
        Cables, Sections, Triangles, Cables > 0 ? static_cast<double>(Sections) / Cables : 0.0, *Visible.Min.ToCompactString(), *Visible.Max.ToCompactString(), Shadows));
    TestTrue(TEXT("Cables cover the walls, goals and ceiling in patches"), Cables > 300);
    TestTrue(TEXT("A cable patch is a few draw calls"), Cables > 0 && Sections <= 3 * Cables);
    TestEqual(TEXT("Cable parts have no collision"), Collides, 0);
    TestEqual(TEXT("Visual-only parts ignore camera, visibility and probe channels"), Responds, 0);

    // Collision is exactly the old set of shapes.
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
    TestTrue(FString::Printf(TEXT("Collision shapes are unchanged (%d shapes, fingerprint %u)"), Shapes, Fingerprint),
        Shapes == 33 && Fingerprint == 264075078u);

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
    const TArray<TPair<const TCHAR*, FVector>> Boundary = {
        {TEXT("right wall"), FVector(600, APaddleArena::HalfWidth + 5, 1500)},
        {TEXT("left wall"), FVector(-3000, -APaddleArena::HalfWidth - 5, 2400)},
        {TEXT("right wall low"), FVector(4000, APaddleArena::HalfWidth + 5, 100)},
        {TEXT("right wall top"), FVector(-4000, APaddleArena::HalfWidth + 5, APaddleArena::RoofHeight - 200)},
        {TEXT("end wall"), FVector(Mouth + 5, 3500, 1500)},
        {TEXT("far end wall"), FVector(-Mouth - 5, -3500, 2600)},
        {TEXT("corner face"), FVector(Diagonal * 0.5 + 5 / UE_SQRT_2 * 0.0 + 3, Diagonal * 0.5, 1500)},
        {TEXT("opposite corner"), FVector(-Diagonal * 0.5 - 3, Diagonal * 0.5, 900)},
        {TEXT("above the goal"), FVector(Mouth + 5, 0, 2000)},
        {TEXT("goal back"), FVector(Back + 5, 0, 500)},
        {TEXT("goal back, other end"), FVector(-Back - 5, 800, 700)},
        {TEXT("goal side"), FVector(8300, APaddleArena::GoalHalfWidth + 15, 500)},
        {TEXT("goal side, other"), FVector(-8300, -APaddleArena::GoalHalfWidth - 15, 500)},
        {TEXT("goal roof"), FVector(8300, 0, APaddleArena::GoalHeight + 5)},
        {TEXT("ceiling centre"), FVector(0, 0, APaddleArena::RoofHeight + 8)},
        {TEXT("ceiling corner"), FVector(7000, 5000, APaddleArena::RoofHeight + 8)},
        {TEXT("ceiling by the end"), FVector(-7500, 0, APaddleArena::RoofHeight + 8)},
    };
    for (const TPair<const TCHAR*, FVector>& Spot : Boundary)
    {
        TestTrue(FString::Printf(TEXT("Cables cover the %s"), Spot.Key), Covered(Spot.Value));
    }
    // And no cable where the court is open: the middle of the pitch, the goal mouth and the corners' outsides.
    TestFalse(TEXT("No cables across the pitch"), Covered(FVector(0, 0, 1500)));
    TestFalse(TEXT("The goal mouth stays open"), Covered(FVector(Mouth, 0, 500)));
    TestFalse(TEXT("Nothing beyond the diagonal corner"), Covered(FVector(Diagonal * 0.5 + 900, Diagonal * 0.5 + 900, 1500)));

    // The recessed room lies beyond every boundary by its distance, and visuals fill it, so no edge shows. The
    // style measures the camera's room as its view margin.
    const TArray<FVector> Edge = {FVector(600, APaddleArena::HalfWidth, 1500), FVector(600, -APaddleArena::HalfWidth, 1500),
        FVector(Back, 0, 500), FVector(-Back, 0, 500), FVector(Diagonal * 0.5, Diagonal * 0.5, 1500), FVector(-Diagonal * 0.5, -Diagonal * 0.5, 1500),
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
    const TArray<FView> Views = {
        {TEXT("behind the goal"), FVector(Back + 350, 300, 700),
            {{FVector(Mouth - 900, 100, 120), 40.0, 70.0}, {FVector(2000, 0, 300), APaddleBall::Radius * 0.9, APaddleBall::Radius}}, 8},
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

    const FVector SuperPark(1500, 5200, 0);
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
    constexpr double Band = 100.0 * PaddlePhysics::SpeedScale;
    constexpr double FastSpeed = 3550.0;
    constexpr double FullPullback = 0.03;
    const double Distance = FPaddlePreferences().CameraDistanceCm();
    TestTrue(TEXT("The default camera distance is 4.39 m"), FMath::Abs(Distance - 439.2) < 0.5);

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
            if (Step > Dt / 0.2 * 1.02 + 1e-6) Fail(FString::Printf(TEXT("%s: pullback jumped by %.3f in %.4f s"), Name, Step, Dt));
            if (bSuper != St.bPrevSuper) ++St.Transitions;
        }
        St.bPrimed = true;
        St.PrevPull = Pull;
        St.bPrevSuper = bSuper;
        if (Pull < 0.0 || Pull > 1.0) Fail(FString::Printf(TEXT("%s: pullback progress %.3f out of range"), Name, Pull));
        if (Car->GetCameraPullbackCm() > FullPullback * Distance + 0.01)
            Fail(FString::Printf(TEXT("%s: pullback %.2f cm exceeds 3%%"), Name, Car->GetCameraPullbackCm()));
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
        const bool bInGrace = Now - St.LastFast < 0.8 && St.MinSince >= Threshold - Band + 50.0;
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

    const FVector Lane(-7000, 0, 0);
    const FVector Along(1, 0, 0);

    // Steady supersonic run on the floor with the softest stiffness: the pullback arrives in 0.2 s, to 3%.
    Scenario(TEXT("Ground"), [=]
    {
        Paddle->Preferences = {};
        Paddle->Preferences.BallCamStiffness = 0;
        Place(Lane, 0.0, Along * FastSpeed);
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
        AddInfo(FString::Printf(TEXT("Ground: pullback took %.3f s, reached %.2f cm of %.2f"), Ease, St.MaxPullback, FullPullback * Distance));
        TestTrue(TEXT("Ground: the pullback takes about 0.2 s"), Ease > 0.18 && Ease < 0.2 + 1.5 * Dt + 0.01);
        TestTrue(TEXT("Ground: the pullback is 3% of the camera distance, about 13 cm"),
            FMath::Abs(St.MaxPullback - FullPullback * Distance) < 0.4 && St.MaxPullback > 12.5 && St.MaxPullback < 13.9);
        TestTrue(TEXT("Ground: the camera sits 3% further out"), FMath::Abs(Car->GetCameraDistanceCm() - Distance * 1.03) < 0.6);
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
            TestTrue(FString::Printf(TEXT("Ground: twin trails are a track width apart (%.0f)"), Gap), Gap > 90.0 && Gap < 130.0);
        }
        // Aim, field of view, saved distance and stiffness are not touched.
        const FMinimalViewInfo View = Player->PlayerCameraManager->GetCameraCacheView();
        TestEqual(TEXT("Ground: field of view is the setting"), View.FOV, static_cast<float>(Paddle->Preferences.FieldOfView));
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
        if (Since > 0.85 && !St.bReleased)
        {
            St.bReleased = true;
            TestTrue(TEXT("Dip: the state is still on most of a second after the dip"), Car->IsSupersonic() && Car->GetSupersonicPull() > 0.999);
        }
        if (Since < 1.3) return false;
        AddInfo(FString::Printf(TEXT("Dip: the state ended %.2f s after the dip"), St.OffAt - (World->GetTimeSeconds() - Since)));
        TestTrue(TEXT("Dip: the state ends within the grace period"), St.OffAt - (World->GetTimeSeconds() - Since) < 1.1);
        TestFalse(TEXT("Dip: the state is over after the grace period"), Car->IsSupersonic());
        TestTrue(TEXT("Dip: the pullback is eased back to nothing"), Car->GetSupersonicPull() <= 0.0 && Car->GetCameraPullbackCm() <= 0.0);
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
        Car->Launch(Along * (Beat % 2 == 0 ? FastSpeed : 2700.0));
        if (Beat != static_cast<int32>(St.ActionAt) && Beat >= 1 && Beat <= 6)
        {
            St.ActionAt = Beat;
            Car->Launch(Along * (Beat % 2 == 0 ? FastSpeed : 2700.0));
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
        Place(FVector(-7200, 0, 0), 0.0, Along * FastSpeed);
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
        Ball->ResetTo(Car->GetActorLocation() + FVector(150, 0, 1500));
        Car->Launch(Along * FastSpeed);
        if (Age < 1.0) return false;
        TestTrue(TEXT("Overhead: the state is on"), Car->IsSupersonic() && Car->GetSupersonicPull() > 0.999);
        AddInfo(FString::Printf(TEXT("Overhead: pullback %.2f cm of %.2f"), Car->GetCameraPullbackCm(), FullPullback * Distance));
        TestTrue(FString::Printf(TEXT("Overhead: the camera stays on its boom plus the pullback (%.1f cm)"), Car->GetCameraDistanceCm()),
            Car->GetCameraDistanceCm() <= Distance * (1.0 + FullPullback) + 0.6);
        return true;
    });

    // Up a wall: the trails follow the surface up, and the ball cam keeps its view.
    Scenario(TEXT("Wall"), [=]
    {
        Paddle->Preferences = {};
        Place(FVector(-3000, 2200, 0), 90.0, FVector(0, FastSpeed, 0));
    },
    [=, this](double Age)
    {
        FSuperState& St = *S;
        if (Age < 1.6 && Car->IsDriving()) Car->Launch(Car->GetActorForwardVector() * FastSpeed);
        if (Car->GetActorUpVector().Z < 0.25 && Car->GetActorLocation().Z > 500.0 && !St.bCaptured)
        {
            St.bCaptured = true;
            Shot(TEXT("Supersonic_Wall.png"));
        }
        if (Age < 1.8) return false;
        AddInfo(FString::Printf(TEXT("Wall: highest trail point %.0f, car height %.0f, pullback %.2f cm"), St.MaxPointZ, Car->GetActorLocation().Z, Car->GetCameraPullbackCm()));
        TestTrue(TEXT("Wall: trails were recorded up the wall"), St.MaxPointZ > 400.0);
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
        TArray<double> PadReady;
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
    TapKey(*Player, EKeys::Enter);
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
            State.PadReady.Add(Pad.ReadyAt);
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
                if (World->IsPaused()) TapKey(*Player, EKeys::F1);
                Game->ReturnToTraining();
                return true;
            }
            switch (Step)
            {
            case EStep::Kickoff:
                // Pads only count once the cars may drive.
                if (Game->GetPhase() != EDuelPhase::Kickoff && Game->GetPhase() != EDuelPhase::Playing) return false;
                Car->ResetTo(FTransform(FVector(-3240, -2350, APaddleCar::RideHeight)));
                Boost = Car->GetBoostCharge();
                break;
            case EStep::SmallPad:
                if (Age < 0.2) return false;
                TestTrue(TEXT("The car picks up a small pad"), Car->GetBoostCharge() > Boost);
                Boost = Car->GetBoostCharge();
                Car->ResetTo(FTransform(FVector(0, -5270, APaddleCar::RideHeight)));
                break;
            case EStep::LargePad:
                if (Age < 0.2) return false;
                TestTrue(TEXT("The car picks up a large pad"), Car->GetBoostCharge() > Boost);
                Car->Launch(FVector(300, 150, 900));
                break;
            case EStep::Launch:
                if (Age < 0.3) return false;
                TestTrue(TEXT("The car is airborne"), Car->GetActorLocation().Z > APaddleCar::RideHeight + 100.0);
                TapKey(*Player, EKeys::F1);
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
                for (auto Style : {EPaddleVisualStyle::Classic, EPaddleVisualStyle::Stadium, EPaddleVisualStyle::AlpineDusk})
                    if (Style != Initial) Targets.Add(Style);
                Targets.Add(Initial);
                for (int32 Index = 0; Index < Targets.Num(); ++Index)
                {
                    const EPaddleVisualStyle Target = Targets[Index];
                    const FString Label = FString::Printf(TEXT("Swap %d to %s"), Index+1, PaddleStyle::GetName(Target));
                    TWeakObjectPtr<APaddleCourtStyle> Old = Game->GetStyle();
                    TestTrue(Label, Game->SetVisualStyle(Target));
                    APaddleCourtStyle* New = Game->GetStyle();
                    TestTrue(Label + TEXT(" replaces the old style"),
                        New && New != Old.Get() && !Old.IsValid() && New->GetStyle() == Target);
                    TestTrue(Label + TEXT(" switches the fade"), Game->GetSightFade() == &New->GetSightFade());
                    CheckCourtLights(*this, *New);
                    Compare(Before, Snapshot(Bodies), *Label);
                    if (Target != EPaddleVisualStyle::Classic)
                    {
                        TArray<UPrimitiveComponent*> Parts;
                        New->GetComponents(Parts);
                        CheckVisualOnly(Parts, *Label);
                        CheckVisualOnly(SkinParts(*Car, Car->GetSkinRoot(), &Car->GetWheelHubs()), TEXT("Blue skin"));
                        CheckVisualOnly(SkinParts(*Bot, Bot->GetSkinRoot(), &Bot->GetWheelHubs()), TEXT("Orange skin"));
                        CheckVisualOnly(SkinParts(*Ball, Ball->GetSkinRoot(), nullptr), TEXT("Orbit skin"));
                        TestTrue(Label + TEXT(" preserves inlays"), BallLight(*Ball).Equals(BeforeLight));
                        for (int32 Pad = 0; Pad < Arena->NumBoostPads(); ++Pad)
                            TestEqual(Label + TEXT(" preserves pad visibility"), New->PadIndicators[Pad]->IsVisible(), Arena->IsPadAvailable(Pad));
                    }
                }
                APaddleCourtStyle* Style = Game->GetStyle();
                Compare(Before, Snapshot(Bodies), TEXT("After three swaps"));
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
                TapKey(*Player, EKeys::F1);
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
    TapKey(*Player, EKeys::F1);
    Player->SelectMenuSection(3);
    const auto Clock = Game->GetClock();
    const auto Bot = Game->GetBot();
    const auto Pose = Player->GetPawn()->GetActorTransform();
    for (int32 I = 0; I < PaddleGraphics::StyleCount; ++I)
    {
        Player->AdjustPreference(FPlayer::StyleRow, 1);
        const auto Active = Player->GetActiveVisualStyle();
        TestTrue(TEXT("Cycles to the next court"), int32(Active) == (int32(OriginalStyle) + I + 1) % 3);
        if (auto* Outdoor = Cast<APaddleOutdoorSample>(Game->GetStyle()))
        {
            TestEqual(TEXT("One flag per outdoor stand"), Outdoor->FlagPoles.Num(), 4);
            Outdoor->UpdateFlags(0.);
            auto* Red = Outdoor->Flags->GetProcMeshSection(0);
            auto* White = Outdoor->Flags->GetProcMeshSection(1);
            if (Red && White && !Red->ProcVertexBuffer.IsEmpty() && !White->ProcVertexBuffer.IsEmpty())
            {
                const FVector Hoist = Red->ProcVertexBuffer[0].Position;
                const FVector Cross = White->ProcVertexBuffer[0].Position;
                Outdoor->UpdateFlags(.4);
                TestTrue(TEXT("Cloth stays attached to the mast"), Red->ProcVertexBuffer[0].Position.Equals(Hoist));
                TestTrue(TEXT("The cross moves with the fabric"), !White->ProcVertexBuffer[0].Position.Equals(Cross));
            }
            else AddError(TEXT("Missing flag fabric or cross"));
            if (Outdoor->Grass)
            {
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
                TestEqual(TEXT("Low detail hides lamp haze"), Outdoor->LampHaze->IsVisible(), Detail.Environment > 0);
                TestFalse(TEXT("Lamp haze has no collision"), Outdoor->LampHaze->IsCollisionEnabled());
                FLinearColor Drift, Lamps;
                TestTrue(TEXT("Cloud speed follows environment detail"),
                    Outdoor->SkyInstance->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Drift")), Drift)
                    && Drift.R == Detail.Environment * .00048f);
                Outdoor->RevealLamps(0.f);
                TestTrue(TEXT("Unlit lamps have no haze"),
                    Outdoor->HazeMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Lamps")), Lamps)
                    && Lamps.R == 0.f);
                Outdoor->RevealLamps(1.f);
                TestTrue(TEXT("Haze follows lamp reveal and environment detail"),
                    Outdoor->HazeMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Lamps")), Lamps)
                    && Lamps.R == 1.f && Lamps.G == Detail.Environment * .085f);
                Outdoor->UpdateBirds(10.);
                TestEqual(TEXT("Only High shows birds"), Outdoor->Birds->IsVisible(), Detail.Environment == 2);
                TestFalse(TEXT("Birds have no collision"), Outdoor->Birds->IsCollisionEnabled());
                if (Detail.Environment == 2)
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
        TestEqual(TEXT("Only Stadium offers grass"), Player->SelectedRow, int32(bGrass ? FPlayer::GrassRow : FPlayer::ControlCount));
        if (bGrass) TapKey(*Player, EKeys::Right);
        TestTrue(TEXT("Custom detail"), Player->Preferences.GetGraphics(Active).IsCustom());
    }
    TestTrue(TEXT("Style and detail preserve the paused match"), World->IsPaused() && Game->GetClock() == Clock
        && Bot == Game->GetBot() && Pose.Equals(Player->GetPawn()->GetActorTransform()));
    const auto Saved = Player->Preferences;
    Player->Preferences = {};
    Player->LoadSettings();
    TestTrue(TEXT("All three choices and the active court survive a save and reload"),
        Player->Preferences.Graphics == Saved.Graphics && Player->Preferences.VisualStyle == int32(OriginalStyle));
    Player->SelectMenuRow(FPlayer::QualityRow);
    TapKey(*Player, EKeys::Enter);
    TestTrue(TEXT("Reselecting a custom base clears only its overrides"),
        !Player->Preferences.GetGraphics(OriginalStyle).IsCustom()
        && Player->Preferences.GetGraphics(OriginalStyle).Preset == Saved.GetGraphics(OriginalStyle).Preset);
    AddExpectedMessage(TEXT("Couldn't load"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
    APaddleCourtStyle::ForcedMissingAsset = FSoftObjectPath(TEXT("/Game/PaddleLeague/Styles/Missing.Missing"));
    Player->AdjustPreference(FPlayer::StyleRow, 1);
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
    TapKey(*Player, EKeys::F1);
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
    TestTrue(TEXT("Free Play focused with no active play"), Player->IsHome() && World->IsPaused()
        && !Game->GetBot() && Player->GetHomeChoice() == 0 && Player->GetPawn()->IsHidden() && Game->GetBall()->IsHidden());
    TestNotNull(TEXT("Separate display body"), Player->ParkedCar.Get());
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
                    && Player->GetHomeChoice() == 0);
                SendAxis(*Player, EKeys::Gamepad_RightX, 0);
                TapKey(*Player, EKeys::Down);
                TapKey(*Player, EKeys::Gamepad_DPad_Down);
                TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
                TestTrue(TEXT("Settings on the parked car"), Player->IsControlsMenuOpen() && World->IsPaused());
                TapKey(*Player, EKeys::Gamepad_FaceButton_Right);
                TestTrue(TEXT("Back restores focus"), !Player->IsControlsMenuOpen() && Player->GetHomeChoice() == 2);
                TapKey(*Player, EKeys::Up);
                TapKey(*Player, EKeys::Enter);
                TestTrue(TEXT("No kickoff time lost while blending"), !Game->IsDuel() && World->IsPaused());
                ++Stage;
                return false;
            }
            if (Player->IsHome()) return false;
            if (Stage == 1)
            {
                TestTrue(TEXT("Duel starts with the full countdown"), Game->GetBot() && !World->IsPaused()
                    && Game->GetPhase() == EDuelPhase::Countdown && Game->GetPhaseTime() >= 2.9);
                TapKey(*Player, EKeys::F1);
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
                TestTrue(TEXT("Confirmed return to the menu"), Player->IsHome() && !Game->GetBot() && World->IsPaused());
                TapKey(*Player, EKeys::Gamepad_FaceButton_Bottom);
                ++Stage;
                return false;
            }
            SendKey(*Player, EKeys::Gamepad_FaceButton_Bottom, IE_Repeat);
            TestTrue(TEXT("Free Play restored without a jump"), !Game->IsDuel() && !World->IsPaused()
                && !Player->GetPawn()->IsHidden() && !Game->GetBall()->IsHidden() && !Player->ParkedCar
                && Player->GetGamepadValue(EPaddleControl::Jump) == 0);
            TapKey(*Player, EKeys::Enter);
            TapKey(*Player, EKeys::F1);
            TapKey(*Player, EKeys::Gamepad_Special_Left);
            TapKey(*Player, EKeys::Down);
            TapKey(*Player, EKeys::Enter);
            TestTrue(TEXT("Confirmed exit to training"), !Game->IsDuel() && !World->IsPaused() && !Player->IsHome());
            return true;
        }));
    return true;
}

#endif

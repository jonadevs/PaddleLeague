#include "PaddlePlayerController.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleSkins.h"
#include "PaddleLan.h"
#include "RHI.h"

namespace
{
    AActor* DisplayCar(APaddleStyleClassic* Style, const FVector& Position, const FRotator& Rotation,
        const FPaddleCarModel& Model, bool bOrange, bool bBike)
    {
        // Only the display meshes and hubs. There is no second simulated pawn or driver.
        AActor* ParkedCar = Style->GetWorld()->SpawnActor<AActor>();
        if (!ParkedCar) return nullptr;
        FPaddleCarSkinTarget Target;
        Target.Car = ParkedCar;
        Target.Root = NewObject<USceneComponent>(ParkedCar);
        ParkedCar->AddInstanceComponent(Target.Root);
        ParkedCar->SetRootComponent(Target.Root);
        Target.Root->RegisterComponent();
        // Both the body and hubs inherit the same design-to-world scale here.
        ParkedCar->SetActorScale3D(FVector(APaddleCar::VisualScale));
        ParkedCar->SetActorLocationAndRotation(Position, Rotation);
        const FPaddleCarSkin Skin = bBike ? PaddleSkins::Bike(Style->MatchAssets())
            : PaddleSkins::ClassicCar(bOrange, Style->MatchAssets(), Model);
        const auto& Layout = Skin.Layout;
        for (double Side : {-1., 1.})
        {
            for (double Axle : {-1., 1.})
            {
                auto* Hub = NewObject<USceneComponent>(ParkedCar);
                ParkedCar->AddInstanceComponent(Hub);
                Hub->SetupAttachment(Target.Root);
                Hub->SetRelativeLocation(FVector(Axle * Layout.WheelBaseHalf, Side * Layout.TrackHalf,
                    APaddleCar::WheelRadius - (bBike ? APaddleCar::BikeRideHeight / APaddleCar::VisualScale : APaddleCar::DesignRideHeight)));
                Hub->ComponentTags.Add(TEXT("WheelHub"));
                Hub->RegisterComponent();
                Target.Hubs.Add(Hub);
            }
        }
        Skin.Build(Target);
        return ParkedCar;
    }
}

void APaddlePlayerController::BuildParkedCar()
{
    if (ParkedCar) ParkedCar->Destroy();
    ParkedCar = nullptr;
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Style = Cast<APaddleStyleClassic>(Game->GetStyle());
    if (!Style) return;
    const auto& Model = PaddleSkins::Models()[bGarage ? PreviewIndex : EquippedIndex];
    const auto* Driver = GetPawn<APaddleCar>();
    const bool bBike = Driver && Driver->IsBike();
    ParkedCar = DisplayCar(Style, FVector(-.36 * APaddleArena::HalfLength, -.59 * APaddleArena::HalfWidth,
        (bBike ? APaddleCar::BikeRideHeight : APaddleCar::RideHeight) + 1), FRotator(0, -120, 0), Model, false, bBike);
    if (ParkedCar)
    {
        if (auto* Outdoor = Cast<APaddleOutdoorSample>(Style))
        {
            Outdoor->SetWheelLayout(Model.Layout);
            Outdoor->FocusGrass(*ParkedCar);
        }
    }
}

void APaddlePlayerController::ReleaseMenuPreview()
{
    if (MenuCapture)
    {
        MenuCapture->GetOwner()->Destroy();
        MenuCapture = nullptr;
        PreviewCourt.Reset();
    }
}

// Called once per Slate tick, including when the game clock is stopped. Only submit a
// capture when its inputs change. The display meshes never join the physics simulation.
UTextureRenderTarget2D* APaddlePlayerController::RefreshMenuPreview()
{
    if (!bControlsMenuOpen || MenuSection < 2 || MenuSection == 4 || IsConfirmingLeave() || GUsingNullRHI || !FApp::CanEverRender())
    {
        ReleaseMenuPreview();
        return nullptr;
    }

    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    auto* Court = Cast<APaddleStyleClassic>(PaddleLan::LocalStyle(GetWorld()));
    if (Court != PreviewCourt.Get() || !Court) ReleaseMenuPreview();
    if (!Court) return nullptr;
    const auto& Graphics = Preferences.GetGraphics(GetActiveVisualStyle());
    const bool bBike = GetPawn<APaddleCar>() && GetPawn<APaddleCar>()->IsBike();
    const FVector Origin = APaddleGameMode::CarStart.GetLocation()
        + FVector::UpVector * (bBike ? APaddleCar::BikeRideHeight - APaddleCar::RideHeight : 0.);
    int32 Width, Height;
    GetViewportSize(Width, Height);
    const int32 TargetWidth = Width >= 3000 && Height >= 1600 ? 1920 : 960;
    // Stationary, level chase camera. CalcCamera also advances interpolation, input and
    // wall fading on the real car, which must stay frozen under the pause menu.
    const FVector Eye = Origin + FVector(-Preferences.CameraDistanceCm(), 0., Preferences.CameraHeight);
    const FRotator Aim(Preferences.CameraAngle, 0., 0.);
    if (!MenuCapture)
    {
        AActor* Display = DisplayCar(Court, Origin, FRotator::ZeroRotator, PaddleSkins::Models()[EquippedIndex],
            Lan && GetPawn<APaddleCar>() && GetPawn<APaddleCar>()->IsOrange(), bBike);
        if (!Display) return nullptr;
        PreviewCourt = Court;
        auto* Ball = NewObject<USceneComponent>(Display);
        Display->AddInstanceComponent(Ball);
        Ball->SetupAttachment(Display->GetRootComponent());
        Ball->SetAbsolute(true, true, true);
        Ball->SetWorldLocation(APaddleGameMode::BallStart);
        Ball->RegisterComponent();
        PaddleSkins::ClassicBall(Court->MatchAssets()).Build(*Display, *Ball);
        TInlineComponentArray<UPrimitiveComponent*> Parts(Display);
        for (auto* Part : Parts)
        {
            Part->SetVisibleInSceneCaptureOnly(true);
            Part->SetCastShadow(false);
        }

        MenuCapture = NewObject<USceneCaptureComponent2D>(Display);
        Display->AddInstanceComponent(MenuCapture);
        MenuCapture->bCaptureEveryFrame = false;
        MenuCapture->bCaptureOnMovement = false;
        // Even manual exposure needs a view state. Each isolated sample is a cut,
        // so don't blend it with the lens or motion history from another setting.
        MenuCapture->bAlwaysPersistRenderingState = true;
        MenuCapture->ShowFlags.SetMotionBlur(false);
        MenuCapture->ShowFlags.SetTemporalAA(false);
        MenuCapture->CaptureSource = SCS_FinalColorLDR;
        // Classic uses eye adaptation in play. A single capture has no previous
        // frames to meter, so expose the indoor court explicitly.
        auto& Post = MenuCapture->PostProcessSettings;
        Post.bOverride_AutoExposureMethod = true;
        Post.AutoExposureMethod = AEM_Manual;
        Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
        Post.AutoExposureApplyPhysicalCameraExposure = false;
        Post.bOverride_AutoExposureBias = true;
        Post.AutoExposureBias = GetActiveVisualStyle() == EPaddleVisualStyle::Classic ? 2.5f : -.5f;
        MenuCapture->HiddenActors.Add(PaddleLan::LocalBall(GetWorld()));
        if (Lan)
        {
            MenuCapture->HiddenActors.Add(Lan->HostCar);
            MenuCapture->HiddenActors.Add(Lan->GuestCar);
        }
        else if (Game)
        {
            MenuCapture->HiddenActors.Add(GetPawn());
            if (Game->GetBot()) MenuCapture->HiddenActors.Add(Game->GetBot());
        }
        if (ParkedCar) MenuCapture->HiddenActors.Add(ParkedCar);
        MenuCapture->RegisterComponent();

        auto* Target = NewObject<UTextureRenderTarget2D>(MenuCapture);
        Target->ClearColor = FLinearColor::Black;
        // Slate applies the display gamma when it composites the image.
        Target->InitCustomFormat(TargetWidth, TargetWidth * 9 / 16, PF_FloatRGBA, true);
        Target->UpdateResourceImmediate(true);
        MenuCapture->TextureTarget = Target;
    }
    else if (MenuCapture->TextureTarget->SizeX != TargetWidth)
    {
        MenuCapture->TextureTarget->ResizeTarget(TargetWidth, TargetWidth * 9 / 16);
    }
    else if (PreviewGraphics == Graphics && MenuCapture->FOVAngle == Preferences.FieldOfView
        && MenuCapture->GetComponentLocation().Equals(Eye) && MenuCapture->GetComponentRotation().Equals(Aim))
    {
        return MenuCapture->TextureTarget;
    }
    PreviewGraphics = Graphics;
    MenuCapture->SetWorldLocationAndRotation(Eye, Aim);
    MenuCapture->FOVAngle = Preferences.FieldOfView;
    MenuCapture->bCameraCutThisFrame = true;
    MenuCapture->CaptureSceneDeferred();
#if WITH_DEV_AUTOMATION_TESTS
    ++PreviewCaptures;
#endif
    return MenuCapture->TextureTarget;
}

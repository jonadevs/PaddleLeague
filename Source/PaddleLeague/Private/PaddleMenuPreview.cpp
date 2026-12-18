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
#include "PaddleBoost.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "PaddleLan.h"
#include "RHI.h"

namespace
{
    AActor* DisplayCar(APaddleStyleClassic* Style, const FVector& Position, const FRotator& Rotation,
        const FPaddleCarModel& Model, bool bOrange, bool bShowStock = false)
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
        const FPaddleCarSkin Skin = PaddleSkins::ClassicCar(bOrange, Style->MatchAssets(), Model);
        const auto& Layout = Skin.Layout;
        for (double Side : {-1., 1.})
        {
            for (double Axle : {-1., 1.})
            {
                auto* Hub = NewObject<USceneComponent>(ParkedCar);
                ParkedCar->AddInstanceComponent(Hub);
                Hub->SetupAttachment(Target.Root);
                Hub->SetRelativeLocation(FVector(Layout.AxleX(Axle), Side * Layout.TrackHalf,
                    Layout.TyreRadius - (Model.IsBike() ? APaddleCar::BikeRideHeight / APaddleCar::VisualScale : APaddleCar::DesignRideHeight)));
                Hub->ComponentTags.Add(TEXT("WheelHub"));
                Hub->RegisterComponent();
                Target.Hubs.Add(Hub);
            }
        }
        Skin.Build(Target);
        if (bShowStock)
            for (int32 I = 0; I < Target.Plumes.Num(); ++I)
                PaddleBoost::SetStockPlume(*Target.Plumes[I], I, Layout, 1.);
        return ParkedCar;
    }
}

void APaddlePlayerController::BuildParkedCar()
{
    if (ParkedCar) ParkedCar->Destroy();
    ParkedCar = nullptr;
    auto* Style = Cast<APaddleStyleClassic>(PaddleLan::LocalStyle(GetWorld()));
    if (!Style) return;
    const auto& Model = PaddleSkins::Models()[bGarage ? PreviewIndex : EquippedIndex];
    const bool bBike = Model.IsBike();
    const auto& Effect = PaddleBoost::Styles()[PreviewBoostIndex];
    ParkedCar = DisplayCar(Style, FVector(-.36 * APaddleArena::HalfLength, -.59 * APaddleArena::HalfWidth,
        (bBike ? APaddleCar::BikeRideHeight : APaddleCar::RideHeight) + 1), FRotator(0, -120, 0), Model, false,
        IsBoostTab() && Effect.Kind == PaddleBoost::EKind::Stock);
    DisplayBoost.Reset();
    DisplayBoostLight.Reset();
    if (ParkedCar && IsBoostTab())
    {
        BoostPreviewTime = 0;
        DisplayBoost = UPaddleBoostComponent::Create(*ParkedCar, Effect);
        auto* Light = NewObject<UPointLightComponent>(ParkedCar);
        ParkedCar->AddInstanceComponent(Light);
        Light->SetupAttachment(ParkedCar->GetRootComponent());
        Light->SetRelativeLocation(FVector(PaddleBoost::Rear(Model.Layout)-62., 0,
            APaddleCar::RestMassHeight - (bBike ? APaddleCar::BikeRideHeight : APaddleCar::RideHeight)) / APaddleCar::VisualScale);
        Light->SetCastShadows(false);
        Light->SetAttenuationRadius(148);
        Light->SetLightColor(Effect.Light);
        Light->SetIntensity(Effect.Intensity);
        Light->RegisterComponent();
        DisplayBoostLight = Light;
    }
    if (ParkedCar)
    {
        if (auto* Outdoor = Cast<APaddleOutdoorSample>(Style))
        {
            Outdoor->SetWheelLayout(Model.Layout);
            Outdoor->FocusGrass(*ParkedCar);
        }
    }
}

void APaddlePlayerController::UpdateBoostPreview(float Delta)
{
    // Home is paused, so use the orbit clock. Show ignition, hold and release.
    if (!DisplayBoost.IsValid()) return;
    BoostPreviewTime = FMath::Fmod(BoostPreviewTime + Delta, 3.2f);
    const auto& Model = PaddleSkins::Models()[PreviewIndex];
    const bool bHeld = BoostPreviewTime < 2.8f;
    DisplayBoost->Preview(PaddleBoost::Rear(Model.Layout), Model.IsBike(), Delta, bHeld);
    if (DisplayBoostLight.IsValid())
        DisplayBoostLight->SetIntensity(PaddleBoost::Styles()[PreviewBoostIndex].Intensity *
            FMath::Clamp(bHeld ? BoostPreviewTime * 10.f : (2.9f - BoostPreviewTime) * 10.f, 0.f, 1.f));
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
    if ((!bPickingCourt && (!bControlsMenuOpen || MenuSection < 2 || MenuSection == 4)) || IsConfirmingLeave() || GUsingNullRHI || !FApp::CanEverRender())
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
    const auto& Model = PaddleSkins::Equipped(GetWorld());
    const bool bBike = Model.IsBike();
    const FVector Origin = APaddleGameMode::CarStart.GetLocation()
        + FVector::UpVector * (bBike ? APaddleCar::BikeRideHeight - APaddleCar::RideHeight : 0.);
    int32 Width, Height;
    GetViewportSize(Width, Height);
    const int32 TargetWidth = Width >= 3000 && Height >= 1600 ? 1920 : 960;
    // Stationary, level chase camera. CalcCamera also advances interpolation, input and
    // wall fading on the real car, which must stay frozen under the pause menu.
    const FVector Eye = bPickingCourt ? FVector(-3620,-2050,1260) :
        Origin + FVector(-Preferences.CameraDistanceCm(), 0., Preferences.CameraHeight);
    const FRotator Aim = bPickingCourt ? (FVector(1500,350,380) - Eye).Rotation() : FRotator(Preferences.CameraAngle, 0., 0.);
    const float Fov = bPickingCourt ? 94.f : Preferences.FieldOfView;
    if (!MenuCapture)
    {
        AActor* Display = DisplayCar(Court, Origin, FRotator::ZeroRotator, Model,
            Lan && GetPawn<APaddleCar>() && GetPawn<APaddleCar>()->IsOrange());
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
            for (const auto& Driver : Lan->Cars) MenuCapture->HiddenActors.Add(Driver);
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
    else if (PreviewGraphics == Graphics && MenuCapture->FOVAngle == Fov
        && MenuCapture->GetComponentLocation().Equals(Eye) && MenuCapture->GetComponentRotation().Equals(Aim))
    {
        return MenuCapture->TextureTarget;
    }
    PreviewGraphics = Graphics;
    MenuCapture->SetWorldLocationAndRotation(Eye, Aim);
    MenuCapture->FOVAngle = Fov;
    MenuCapture->bCameraCutThisFrame = true;
    MenuCapture->CaptureSceneDeferred();
#if WITH_DEV_AUTOMATION_TESTS
    ++PreviewCaptures;
#endif
    return MenuCapture->TextureTarget;
}

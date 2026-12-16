#include "PaddleCar.h"

#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"

void APaddleCar::PressBallKey()
{
    if (bKeyboardCameraHeld) return;
    bKeyboardCameraHeld = true;
    const auto* Player = Cast<APaddlePlayerController>(GetController());
    if (!Player || !Player->GetPreferences().bHoldBallCam || !bBallCamera) ToggleBallCamera();
}

void APaddleCar::ReleaseBallKey()
{
    bKeyboardCameraHeld = false;
    const auto* Player = Cast<APaddlePlayerController>(GetController());
    if (Player && Player->GetPreferences().bHoldBallCam && bBallCamera && !(bGamepadCameraHeld && Player->GetPreferences().bHoldPadBallCam))
        ToggleBallCamera();
}

void APaddleCar::UpdateCameraInput(float DeltaTime, const APaddlePlayerController& Player)
{
    if (Player.IsControlsMenuOpen() || Player.IsHome()) return;
    const FPaddleCameraSettings& P = Player.GetPreferences();
    const bool bPressed = Player.GetGamepadValue(EPaddleControl::BallCam) > 0.5f;
    if (bPressed != bGamepadCameraHeld)
    {
        if (P.bHoldPadBallCam)
        {
            if (bBallCamera != (bPressed || (P.bHoldBallCam && bKeyboardCameraHeld))) ToggleBallCamera();
        }
        else if (bPressed) ToggleBallCamera();
    }
    bGamepadCameraHeld = bPressed;

    const bool bBack = Player.GetGamepadValue(EPaddleControl::RearView) > 0.5f || GetInputAxisValue(TEXT("RearView")) > 0.5f;
    if (bRearView != bBack)
    {
        bRearView = bBack;
        bCameraInitialized = false;
        CameraSide = 0.;
    }

    FVector2D Stick = Player.GetCameraStick();
    if (P.bInvertSwivel) Stick.Y *= -1.;
    const bool bAllowed = !(P.bFreeChaseOnly && bBallCamera);
    const bool bFreeStick = P.bFreePad && bAllowed;
    const double Dead = (bFreeStick ? P.FreeDeadZone : P.DeadZonePercent) * 0.01;
    const double Magnitude = FMath::Min(Stick.Size(), 1.);
    Stick = Magnitude > Dead ? Stick.GetSafeNormal() * ((Magnitude - Dead) / (1. - Dead)) : FVector2D::ZeroVector;

    // Conventional swivel follows stick position and returns on release. Free look integrates stick rate.
    constexpr double DegreesPerSecond = 90. / 1.3;
    const FVector2D Target = bFreeStick ? FVector2D::ZeroVector : Stick * FVector2D(90., 60.);
    const double Step = DeltaTime * DegreesPerSecond * P.SwivelSpeed * 0.1;
    Swivel.X += FMath::Clamp(Target.X - Swivel.X, -Step, Step);
    Swivel.Y += FMath::Clamp(Target.Y - Swivel.Y, -Step, Step);

    const bool bModifier = Player.IsInputKeyDown(EKeys::LeftAlt);
    const bool bCenter = Player.IsInputKeyDown(EKeys::MiddleMouseButton)
        || (Player.IsInputKeyDown(EKeys::Gamepad_DPad_Down) && !Player.IsBoundToControl(EKeys::Gamepad_DPad_Down));
    if (bModifier && !bModifierHeld) SavedLook = FreeLook;
    if (!bModifier && bModifierHeld)
    {
        FreeLook = SavedLook;
        FreeRate = FVector2D::ZeroVector;
    }
    bModifierHeld = bModifier;
    if (!bAllowed || bCenter || (!bFreeStick && !P.bFreeMouse && !bModifier))
    {
        SavedLook = FreeLook = FreeRate = FVector2D::ZeroVector;
        return;
    }
    if (bRearView || DeltaTime <= 0.f) return;
    const double Speed = P.FreeSpeed * 0.1;
    FVector2D Rate = bFreeStick ? Stick * (DegreesPerSecond * Speed) : FVector2D::ZeroVector;
    if (P.bFreeMouse || bModifier)
    {
        float X = 0.f, Y = 0.f;
        Player.GetInputMouseDelta(X, Y);
        const FVector2D Mouse(X, P.bInvertSwivel ? -Y : Y);
        if (Mouse.Size() > P.MouseDeadZone * 0.1)
            Rate += Mouse * (Speed / DeltaTime);
    }
    // Integrate an exponential response analytically so the mouse travels the same angle at any render rate.
    if (P.bFreeSmooth)
    {
        const double Response = P.FreeLookRate(Rate.SizeSquared() > FreeRate.SizeSquared() ? P.FreeAcceleration : P.FreeDeceleration);
        const FVector2D Change = (Rate - FreeRate) * (1. - FMath::Exp(-Response * DeltaTime));
        FreeLook += Rate * DeltaTime - Change / Response;
        FreeRate += Change;
    }
    else
    {
        FreeLook += Rate * DeltaTime;
        FreeRate = Rate;
    }
    FreeLook.X = FRotator::NormalizeAxis(FreeLook.X);
    FreeLook.Y = FMath::Clamp(FreeLook.Y, -80., 80.);
}

void APaddleCar::UpdateRespawnView(float DeltaTime, const FPaddleCameraSettings& Settings)
{
    if (!IsOut() || bBot || GetRespawnDelay() > 1.5)
    {
        bDemoView = false;
        return;
    }
    const auto* Player = Cast<APaddlePlayerController>(GetController());
    int32 Spot = INDEX_NONE;
    if (Player)
    {
        const FKey Keys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four};
        for (int32 I = 0; I < UE_ARRAY_COUNT(Keys); ++I)
            if (Player->IsInputKeyDown(Keys[I])) Spot = I;
    }
    const FVector Target = Spot == INDEX_NONE ? RespawnPreview : APaddleGameMode::RespawnPlacement(Spot, IsOrange()).GetLocation();
    if (!bDemoView || Target != DemoTarget || DemoSpot != Spot)
    {
        DemoStart = bDemoView ? DemoLocation : WreckPose.GetLocation();
        DemoDuration = 0.01 * (Spot == INDEX_NONE ? Settings.DemoTime :
            bDemoView && DemoSpot != INDEX_NONE ? Settings.PreviewChangeTime : Settings.PreviewTime);
        DemoElapsed = 0.;
        DemoTarget = Target;
        DemoSpot = Spot;
        bDemoView = true;
    }
    DemoElapsed += DeltaTime;
    const double Alpha = DemoDuration > 0. ? FMath::SmoothStep(0., DemoDuration, DemoElapsed) : 1.;
    DemoLocation = FMath::Lerp(DemoStart, DemoTarget, Alpha);
}

void APaddleCar::ApplyCameraEffects(float DeltaTime, const FPaddleCameraSettings& Settings, FMinimalViewInfo& View)
{
    // Orbit the automatic view without feeding manual offsets back into tracking or camera switches.
    const FVector2D Look = FreeLook + Swivel;
    if (!bRearView && !Look.IsNearlyZero())
    {
        const FVector Pivot = GetViewPose().GetLocation();
        const FRotator Base = View.Rotation;
        View.Rotation.Yaw = FRotator::NormalizeAxis(Base.Yaw + Look.X);
        View.Rotation.Pitch = FMath::Clamp(Base.Pitch + Look.Y, -89., 89.);
        View.Location = Pivot + View.Rotation.RotateVector(Base.UnrotateVector(View.Location - Pivot));
        View.Location.Z = FMath::Clamp(View.Location.Z, 40., APaddleArena::RoofHeight - 22.);
    }
    const FVector Velocity = GetVelocity();
    if (Settings.bCameraShake && !IsOut() && !Pending.IsSettling(GetWorld()->GetTimeSeconds()))
    {
        const double Impact = (Velocity - PreviousVelocity).Size();
        const double Pulse = FMath::Clamp((Impact - 250.) / 1300., 0., 1.);
        ShakeStrength = FMath::Max(ShakeStrength * FMath::Exp(-10. * DeltaTime), Pulse);
        const double Amplitude = ShakeStrength + (bBoosting ? 0.17 : 0.) + (bFlipping ? 0.3 : 0.);
        const double T = GetWorld()->GetTimeSeconds();
        View.Rotation.Pitch += FMath::Sin(81. * T) * Amplitude;
        View.Rotation.Yaw += FMath::Sin(107. * T) * Amplitude * 0.55;
    }
    else ShakeStrength = 0.;
    PreviousVelocity = Velocity;
}

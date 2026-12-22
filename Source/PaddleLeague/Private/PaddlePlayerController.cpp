#include "PaddlePlayerController.h"

#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "RHI.h"
#include "Scalability.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PaddleCar.h"
#include "PaddleArena.h"
#include "PaddleFreePlay.h"
#include "PaddleLan.h"
#include "PaddleOnline.h"
#include "HAL/PlatformApplicationMisc.h"
#include "PaddleAudio.h"
#include "PaddleRumble.h"
#include "PaddlePlayStation.h"
#include "EngineUtils.h"
#include "PaddleSkins.h"
#include "PaddleBoost.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleSightFade.h"
#include "PaddleBall.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/InputSettings.h"
#include "InputKeyEventArgs.h"
#include "PaddleCourtPicker.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Kismet/GameplayStatics.h"
#include "SPaddleControlsMenu.h"
#include "SPaddleCareer.h"
#include "SPaddleChampionship.h"
#include "SPaddleLobby.h"
#include "SPaddleParkControls.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
    constexpr float NeutralThreshold = 0.25f;
    constexpr float CaptureThreshold = 0.55f;

    struct FControlDefinition
    {
        const TCHAR* Label;
        FKey DefaultKey;
    };

    const FControlDefinition& GetDefinition(EPaddleControl Control)
    {
        static const FControlDefinition Definitions[] = {
            {TEXT("Accelerate"), EKeys::Gamepad_RightTriggerAxis},
            {TEXT("Reverse"), EKeys::Gamepad_LeftTriggerAxis},
            {TEXT("Steer left"), EKeys::Gamepad_LeftStick_Left},
            {TEXT("Steer right"), EKeys::Gamepad_LeftStick_Right},
            {TEXT("Powerslide"), EKeys::Gamepad_LeftShoulder},
            {TEXT("Reset practice"), EKeys::Gamepad_Special_Left},
            {TEXT("Boost"), EKeys::Gamepad_RightShoulder},
            {TEXT("Jump"), EKeys::Gamepad_FaceButton_Bottom},
            {TEXT("Pitch up"), EKeys::Gamepad_LeftStick_Down},
            {TEXT("Pitch down"), EKeys::Gamepad_LeftStick_Up},
            {TEXT("Air roll"), EKeys::Invalid},
            {TEXT("Air roll left"), EKeys::Gamepad_LeftThumbstick},
            {TEXT("Air roll right"), EKeys::Gamepad_RightThumbstick},
            {TEXT("Ball camera"), EKeys::Gamepad_FaceButton_Top},
            {TEXT("Rear view (hold)"), EKeys::Gamepad_FaceButton_Left}
        };
        static_assert(UE_ARRAY_COUNT(Definitions) == APaddlePlayerController::ControlCount);
        return Definitions[static_cast<int32>(Control)];
    }

    TArray<FKey> GetDefaultBindings()
    {
        TArray<FKey> Defaults;
        for (int32 Index = 0; Index < APaddlePlayerController::ControlCount; ++Index)
        {
            Defaults.Add(GetDefinition(static_cast<EPaddleControl>(Index)).DefaultKey);
        }
        Defaults.SetNum(2 * APaddlePlayerController::ControlCount);
        return Defaults;
    }

    // Each row can drive an axis, an action, or both (jump and jump hold).
    struct FKeyboardRow
    {
        FName Axis;
        float Scale;
        FName Action = NAME_None;
    };

    const FKeyboardRow KeyboardRows[] = {
        {TEXT("Throttle"), 1}, {TEXT("Throttle"), -1},
        {TEXT("Steer"), -1}, {TEXT("Steer"), 1},
        {TEXT("Powerslide"), 1}, {NAME_None, 0, TEXT("ResetPractice")},
        {TEXT("Boost"), 1}, {TEXT("JumpHold"), 1, TEXT("Jump")},
        {TEXT("AirPitch"), 1}, {TEXT("AirPitch"), -1},
        {TEXT("AirRoll"), 1}, {TEXT("DirectionalRoll"), -1}, {TEXT("DirectionalRoll"), 1},
        {NAME_None, 0, TEXT("BallCam")}, {TEXT("RearView"), 1}
    };
    static_assert(UE_ARRAY_COUNT(KeyboardRows) == APaddlePlayerController::ControlCount);

    TArray<FKey> DefaultKeyboard()
    {
        TArray<FKey> Result;
        const auto* Settings = GetDefault<UInputSettings>();
        for (const FKeyboardRow& Row : KeyboardRows)
        {
            const int32 First = Result.Num();
            if (!Row.Axis.IsNone())
            {
                for (const auto& Entry : Settings->GetAxisMappings())
                    if (Entry.AxisName == Row.Axis && Entry.Scale == Row.Scale && !Entry.Key.IsGamepadKey())
                        Result.Add(Entry.Key);
            }
            else
            {
                for (const auto& Entry : Settings->GetActionMappings())
                    if (Entry.ActionName == Row.Action && !Entry.Key.IsGamepadKey()) Result.Add(Entry.Key);
            }
            Result.SetNum(First + 2);
        }
        return Result;
    }

    bool KeyboardKeyAllowed(FKey Key)
    {
        return Key.IsValid() && !Key.IsGamepadKey() && !Key.IsMouseButton() && !Key.IsAnalog()
            && Key != EKeys::Escape && Key != EKeys::BackSpace
            && Key != EKeys::F1 && Key != EKeys::F3 && Key != EKeys::Tilde
            && Key != EKeys::One && Key != EKeys::Two && Key != EKeys::Three
            && Key != EKeys::Four && Key != EKeys::Five;
    }

    struct FStickAxis
    {
        FKey Axis;
        FKey OtherAxis;
        FKey Negative;
        FKey Positive;
    };

    const TArray<FStickAxis>& GetStickAxes()
    {
        static const TArray<FStickAxis> Axes = {
            {EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY, EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right},
            {EKeys::Gamepad_LeftY, EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Up},
            {EKeys::Gamepad_RightX, EKeys::Gamepad_RightY, EKeys::Gamepad_RightStick_Left, EKeys::Gamepad_RightStick_Right},
            {EKeys::Gamepad_RightY, EKeys::Gamepad_RightX, EKeys::Gamepad_RightStick_Down, EKeys::Gamepad_RightStick_Up}
        };
        return Axes;
    }

    const FStickAxis* FindStickDirection(const FKey& Key)
    {
        return GetStickAxes().FindByPredicate([&Key](const FStickAxis& Stick)
        {
            return Key == Stick.Negative || Key == Stick.Positive;
        });
    }

    FKey GetTriggerAxis(const FKey& Key)
    {
        if (Key == EKeys::Gamepad_LeftTrigger)
        {
            return EKeys::Gamepad_LeftTriggerAxis;
        }
        if (Key == EKeys::Gamepad_RightTrigger)
        {
            return EKeys::Gamepad_RightTriggerAxis;
        }
        return Key;
    }

    bool IsBindableKey(const FKey& Key)
    {
        return Key.IsValid() && Key.IsGamepadKey() && Key != EKeys::Gamepad_Special_Right
            && !Key.IsAxis2D() && !Key.IsAxis3D()
            && !GetStickAxes().ContainsByPredicate([&Key](const FStickAxis& Stick) { return Key == Stick.Axis; });
    }

    bool AreBindingsValid(const TArray<FKey>& Bindings)
    {
        if (Bindings.Num() != APaddlePlayerController::ControlCount)
        {
            return false;
        }

        return !Bindings.ContainsByPredicate([](const FKey& Key)
        {
            return Key != EKeys::Invalid && !IsBindableKey(Key);
        });
    }

    float ApplyDeadZone(float Value, float DeadZone)
    {
        return FMath::Clamp((Value - DeadZone) / (1.0f - DeadZone), 0.0f, 1.0f);
    }
}

namespace
{
    constexpr int32 GameRates[] = {30, 60, 120, 144, 165, 200, 240, 360, FPaddlePreferences::MatchMonitor, 0};
    constexpr int32 IdleRates[] = {30, 60, 120, 0};

    int32 CycleRate(TConstArrayView<int32> Rates, int32 Rate, int32 Step)
    {
        const int32 Current = Rates.IndexOfByKey(Rate);
        return Rates[(Current + Rates.Num() + Step) % Rates.Num()];
    }

    int32 MonitorRefreshRate()
    {
#if PLATFORM_WINDOWS
        const TSharedPtr<SWindow> Window = GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
        if (Window && Window->GetNativeWindow())
        {
            const HWND Handle = static_cast<HWND>(Window->GetNativeWindow()->GetOSWindowHandle());
            MONITORINFOEXW Display{};
            Display.cbSize = sizeof(Display);
            DEVMODEW Mode{};
            Mode.dmSize = sizeof(Mode);
            if (GetMonitorInfoW(MonitorFromWindow(Handle, MONITOR_DEFAULTTONEAREST), &Display)
                && EnumDisplaySettingsW(Display.szDevice, ENUM_CURRENT_SETTINGS, &Mode) && Mode.dmDisplayFrequency > 1)
            {
                return Mode.dmDisplayFrequency;
            }
        }
#endif
        return FPlatformMisc::GetMaxRefreshRate();
    }
}

int32 FPaddlePreferences::FrameLimit(int32 RefreshHz, bool bMenu, bool bActive) const
{
    const int32 Playing = GameFPS == MatchMonitor ? RefreshHz : GameFPS;
    if ((bMenu || !bActive) && IdleFPS > 0)
    {
        return Playing > 0 ? FMath::Min(Playing, IdleFPS) : IdleFPS;
    }
    return Playing;
}

namespace
{
    struct FCameraPreset
    {
        const TCHAR* Name;
        int32 Fov, Distance, Height, Angle, Stiffness, Swivel, Transition;
    };
    constexpr FCameraPreset CameraPresets[] = {
        {TEXT("Default"),    90, 270, 100, -3, 50, 25, 10},
        {TEXT("Balanced"),  100, 270, 100, -3, 50, 25, 12},
        {TEXT("Wide Angle"),110, 280, 110, -3, 50, 50, 15},
        {TEXT("Legacy"),     90, 260, 100, -3, 30, 25, 10},
        {TEXT("Modern"),     90, 290, 100, -3, 50, 25, 10}
    };
}

FVector2D FPaddleCameraSettings::StickResponse(FVector2D Raw, bool bAerial) const
{
    const float Dead = DeadZonePercent * .01f;
    const float Gain = (bAerial ? AerialSensitivity : SteeringSensitivity) * .01f;
    if (StickShape == EPaddleStickShape::PerAxis)
    {
        const auto Axis = [=](float Value)
        {
            return FMath::Sign(Value) * FMath::Min(1.f, Gain * ApplyDeadZone(FMath::Abs(Value), Dead));
        };
        return FVector2D(Axis(Raw.X), Axis(Raw.Y));
    }

    // Both radial modes preserve direction. A full diagonal reaches the corner in square mode.
    const double Radius = Raw.Size();
    if (Radius <= Dead) return FVector2D::ZeroVector;
    const double Amount = FMath::Min(1.f, Gain * ApplyDeadZone(Radius, Dead));
    return Raw * (Amount / (StickShape == EPaddleStickShape::Square ? Raw.GetAbsMax() : Radius));
}

int32 FPaddleCameraSettings::CameraPresetIndex() const
{
    if (bCustomPreset) return INDEX_NONE;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(CameraPresets); ++Index)
    {
        const auto& P = CameraPresets[Index];
        if (FieldOfView == P.Fov && Distance == P.Distance && CameraHeight == P.Height && CameraAngle == P.Angle
            && BallCamStiffness == P.Stiffness && SwivelSpeed == P.Swivel && TransitionSpeed == P.Transition)
            return Index;
    }
    return INDEX_NONE;
}

const TCHAR* FPaddleCameraSettings::CameraPresetName() const
{
    const int32 Index = CameraPresetIndex();
    return Index == INDEX_NONE ? TEXT("Custom") : CameraPresets[Index].Name;
}

void FPaddleCameraSettings::CycleCameraPreset(int32 Direction)
{
    constexpr int32 Count = UE_ARRAY_COUNT(CameraPresets);
    const int32 Current = CameraPresetIndex();
    const int32 Next = ((Current == INDEX_NONE ? Count : Current) + Direction + Count + 1) % (Count + 1);
    bCustomPreset = Next == Count;
    if (bCustomPreset) return;
    bHoldBallCam = Next == Count - 1; // Modern uses hold-to-track on the keyboard.
    const auto& P = CameraPresets[Next];
    FieldOfView = P.Fov;
    Distance = P.Distance;
    CameraHeight = P.Height;
    CameraAngle = P.Angle;
    BallCamStiffness = P.Stiffness;
    SwivelSpeed = P.Swivel;
    TransitionSpeed = P.Transition;
}

void FPaddleCameraSettings::MigrateCamera()
{
    // Old saves used a disjoint 460..810 range. Convert once, before normal slider clamping.
    if (Distance >= 460 && Distance <= 810)
    {
        Distance = 10 * FMath::RoundToInt(Distance * FPaddlePreferences::CameraScale / 10.);
        CameraHeight = 120;
        // The old 0..100 slider gave a 420..80 ms blend. Preserve the nearest switch duration.
        const double OldMs = 420. - 3.4 * FMath::Clamp(BallCamStiffness, 0, 100);
        TransitionSpeed = 20 - FMath::RoundToInt(OldMs / 42.);
        BallCamStiffness = 50;
    }
}

void FPaddlePreferences::Clamp()
{
    if (BotLevel >= EPaddleBotLevel::Count) BotLevel = EPaddleBotLevel::Amateur;
    // The old ambience control set the stadium crowd level. Preserve that choice, including mute.
    if (Volume.Num() == 4) Volume.Add(int32(Volume[3]));
    if (Volume.Num() == MusicVolume) Volume.Add(DefaultMusic);
    if (Volume.Num() != MusicVolume + 1) Volume = FPaddlePreferences{}.Volume;
    for (int32& Level : Volume) Level = FMath::Clamp(Level, 0, 100);
    Vibration = FMath::Clamp(Vibration, 0, 100);
    FieldOfView = FMath::Clamp(FieldOfView, 60, 110);
    Distance = FMath::Clamp(Distance, 100, 400);
    CameraHeight = FMath::Clamp(CameraHeight, 40, 200);
    CameraAngle = FMath::Clamp(CameraAngle, -45, 0);
    BallCamStiffness = FMath::Clamp(BallCamStiffness, 0, 100);
    SwivelSpeed = FMath::Clamp(SwivelSpeed, 10, 100);
    TransitionSpeed = FMath::Clamp(TransitionSpeed, 10, 20);
    DemoTime = FMath::Clamp(DemoTime, 0, 100);
    PreviewTime = FMath::Clamp(PreviewTime, 0, 50);
    PreviewChangeTime = FMath::Clamp(PreviewChangeTime, 0, 50);
    DeadZonePercent = FMath::Clamp(DeadZonePercent, 0, 40);
    SteeringSensitivity = FMath::Clamp(SteeringSensitivity, 100, 300);
    AerialSensitivity = FMath::Clamp(AerialSensitivity, 100, 300);
    if (StickShape >= EPaddleStickShape::Count) StickShape = EPaddleStickShape::PerAxis;
    if (!MakeArrayView(GameRates).Contains(GameFPS)) GameFPS = FPaddlePreferences{}.GameFPS;
    if (!MakeArrayView(IdleRates).Contains(IdleFPS)) IdleFPS = FPaddlePreferences{}.IdleFPS;
    if (BoostMeter >= EPaddleBoostMeter::Count) BoostMeter = EPaddleBoostMeter::RisingSegments;
    if (BallCamIndicator >= EPaddleBallCamIndicator::Count) BallCamIndicator = EPaddleBallCamIndicator::SportBadge;
    DisplayMode = FMath::Clamp(DisplayMode, 0, DisplayModeCount - 1);
    if (!MakeArrayView(RenderScales).Contains(RenderScale)) RenderScale = FPaddlePreferences{}.RenderScale;
    // A resolution needs both sides. The controller checks it against the monitor's modes.
    if (ResolutionX <= 0 || ResolutionY <= 0) ResolutionX = ResolutionY = 0;
    if (OfflineMap >= EPaddleMap::Count) OfflineMap = EPaddleMap::Standard;
    if (VisualStyle < 0 || VisualStyle >= PaddleGraphics::StyleCount) VisualStyle = NoStyleChosen;
    // Saves from before graphics settings have no entries, and a damaged one may have too few or too many.
    // Missing styles start at Quality; the styles that were saved keep their choice.
    Graphics.SetNum(PaddleGraphics::StyleCount);
    for (int32 Index = 0; Index < PaddleGraphics::StyleCount; ++Index)
    {
        Graphics[Index].Clamp(static_cast<EPaddleVisualStyle>(Index));
    }
}

FPaddleGraphicsChoice& FPaddlePreferences::GetGraphics(EPaddleVisualStyle Style)
{
    // Callers pass a real style (SetGraphicsChoice refuses others), so the clamp only guards against a crash.
    if (Graphics.Num() < PaddleGraphics::StyleCount) Graphics.SetNum(PaddleGraphics::StyleCount);
    return Graphics[FMath::Clamp(static_cast<int32>(Style), 0, PaddleGraphics::StyleCount - 1)];
}

const FPaddleGraphicsChoice& FPaddlePreferences::GetGraphics(EPaddleVisualStyle Style) const
{
    static const FPaddleGraphicsChoice Default;
    const int32 Index = static_cast<int32>(Style);
    return Graphics.IsValidIndex(Index) ? Graphics[Index] : Default;
}

TArray<FIntPoint> FPaddlePreferences::MakeResolutionOptions(const TArray<FIntPoint>& Modes, FIntPoint Desktop)
{
    TArray<FIntPoint> Options;
    for (const FIntPoint& Mode : Modes)
    {
        if (Mode.X >= 1024 && Mode.Y >= 576 && Mode.X <= Desktop.X && Mode.Y <= Desktop.Y && Mode != Desktop)
        {
            Options.AddUnique(Mode);
        }
    }
    Options.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X > B.X : A.Y > B.Y; });
    Options.Insert(FIntPoint::ZeroValue, 0);
    return Options;
}

const TCHAR* FPaddlePreferences::GetDisplayModeLabel(int32 Mode)
{
    static const TCHAR* Labels[] = {TEXT("Fullscreen"), TEXT("Borderless"), TEXT("Windowed")};
    return Labels[FMath::Clamp(Mode, 0, DisplayModeCount - 1)];
}

bool APaddlePlayerController::CanApplyVideo() const
{
    // Do not change the editor's window or override an explicitly fixed frame clock.
    return GEngine && GetLocalPlayer() && GetWorld()->WorldType == EWorldType::Game && !FApp::UseFixedTimeStep();
}

void APaddlePlayerController::RefreshFrameLimit()
{
    if (!CanApplyVideo()) return;
    const int32 Refresh = Preferences.GameFPS == FPaddlePreferences::MatchMonitor ? MonitorRefreshRate() : 0;
    // Keep the temporary menu/background cap out of the saved gameplay limit.
    GEngine->SetMaxFPS(Preferences.FrameLimit(Refresh, bControlsMenuOpen || bHome, bFocused));
}

void APaddlePlayerController::OnFocusChanged(bool bActive)
{
    bFocused = bActive;
    RefreshFrameLimit();
}

void APaddlePlayerController::OnWindowMoved(TSharedRef<SWindow> Window)
{
    if (Preferences.GameFPS == FPaddlePreferences::MatchMonitor) RefreshFrameLimit();
}

bool APaddlePlayerController::CanApplyGraphics() const
{
    // Like CanApplyVideo, but also under a fixed clock: quality levels don't touch frame timing, so screenshot and
    // frame runs can set them. In the editor only the style's own detail changes, never the editor's scalability.
    return GEngine && IsLocalController() && GetWorld()->WorldType == EWorldType::Game;
}

EPaddleVisualStyle APaddlePlayerController::GetActiveVisualStyle() const
{
    const APaddleCourtStyle* Style = PaddleLan::LocalStyle(GetWorld());
    return Style ? Style->GetStyle() : APaddleGameMode::DefaultVisualStyle;
}

void APaddlePlayerController::ApplyGraphics()
{
    const EPaddleVisualStyle Active = GetActiveVisualStyle();
    const FPaddleGraphicsChoice& Choice = Preferences.GetGraphics(Active);
    if (APaddleCourtStyle* Style = PaddleLan::LocalStyle(GetWorld()))
    {
        Style->ApplyDetail(PaddleGraphics::Resolve(Choice, Active));
    }
    if (!CanApplyGraphics()) return;
    // Keeps the render scale that ApplyRenderScale set. The levels go into the user settings too, because
    // ApplySettings and ApplyNonResolutionSettings re-apply scalability from there.
    const Scalability::FQualityLevels Levels = PaddleGraphics::ToQualityLevels(Choice, Active, Scalability::GetQualityLevels());
    Scalability::SetQualityLevels(Levels);
    if (UGameUserSettings* Settings = GEngine->GetGameUserSettings())
    {
        const float Scale = Settings->ScalabilityQuality.ResolutionQuality;
        Settings->ScalabilityQuality = Levels;
        Settings->ScalabilityQuality.ResolutionQuality = Scale;
    }
}

bool APaddlePlayerController::SelectStyle(EPaddleVisualStyle Wanted)
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (Lan)
    {
        MenuFeedback = TEXT("The host chooses the court in the match lobby.");
        return false;
    }
    if (!Game || static_cast<int32>(Wanted) >= PaddleGraphics::StyleCount) return false;
    const auto SetStyle = [&](EPaddleVisualStyle Style)
    {
        const auto Detail = PaddleGraphics::Resolve(Preferences.GetGraphics(Style), Style);
        return Game->SetVisualStyle(Style, Detail);
    };
    const auto Old = GetActiveVisualStyle();
    const int32 Saved = Preferences.VisualStyle;
    if (Old != Wanted && !SetStyle(Wanted))
    {
        MenuFeedback = TEXT("Could not load this court. Keeping the current style.");
        return false;
    }
    Preferences.VisualStyle = static_cast<int32>(Wanted);
    if (!SaveBindings(Bindings))
    {
        Preferences.VisualStyle = Saved;
        if (Old != Wanted) SetStyle(Old);
        if (bHome) BuildParkedCar();
        return false;
    }
    ApplyGraphics();
    if (bHome) BuildParkedCar();
    else if (auto* Outdoor = Cast<APaddleOutdoorSample>(PaddleLan::LocalStyle(GetWorld())))
    {
        if (GetPawn()) Outdoor->FocusGrass(*GetPawn());
    }
    return true;
}

bool APaddlePlayerController::SetGraphicsChoice(EPaddleVisualStyle Style, const FPaddleGraphicsChoice& Choice)
{
    if (static_cast<int32>(Style) < 0 || static_cast<int32>(Style) >= PaddleGraphics::StyleCount) return false;
    const FPaddlePreferences Previous = Preferences;
    FPaddleGraphicsChoice& Saved = Preferences.GetGraphics(Style);
    Saved = Choice;
    Saved.Clamp(Style);
    if (!SaveBindings(Bindings))
    {
        Preferences = Previous;
        return false;
    }
    // Another style's choice is only remembered; it applies when that style is shown.
    if (Style == GetActiveVisualStyle()) ApplyVideo(false);
    return true;
}

void APaddlePlayerController::ApplyVideo(bool bResize)
{
    // The scale and the quality levels also apply under a fixed clock, so tests can read them back.
    ApplyRenderScale();
    ApplyGraphics();
    if (!CanApplyVideo()) return;
    UGameUserSettings* Settings = GEngine->GetGameUserSettings();
    if (!Settings) return;
    Settings->SetVSyncEnabled(Preferences.bVSync);
    Settings->SetFrameRateLimit(Preferences.GameFPS == FPaddlePreferences::MatchMonitor
        ? MonitorRefreshRate() : Preferences.GameFPS);
    if (bResize)
    {
        ApplyDisplayMode();
    }
    else
    {
        Settings->ApplyNonResolutionSettings();
    }
    RefreshFrameLimit();
}

void APaddlePlayerController::ApplyDisplayMode()
{
    // In the editor the game draws inside the editor's own window, which this setting must not resize.
    if (!IsLocalController() || GetWorld()->WorldType != EWorldType::Game || !GEngine) return;
    UGameUserSettings* Settings = GEngine->GetGameUserSettings();
    if (!Settings) return;
    const EWindowMode::Type Mode = Preferences.DisplayMode == 0 ? EWindowMode::Fullscreen
        : Preferences.DisplayMode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
    ValidateResolution();
    Settings->SetFullscreenMode(Mode);
    Settings->SetScreenResolution(GetOutputResolution());
    Settings->ApplySettings(false);
}

FIntPoint APaddlePlayerController::GetOutputResolution() const
{
    const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
    const FIntPoint Desktop = Settings ? Settings->GetDesktopResolution() : FIntPoint(1920, 1080);
    const FIntPoint Chosen(Preferences.ResolutionX, Preferences.ResolutionY);
    const bool bChosen = Chosen.X > 0 && Chosen.Y > 0;
    if (Preferences.DisplayMode == 1) return Desktop;
    if (Preferences.DisplayMode == 0) return bChosen ? Chosen : Desktop;
    // A chosen size is used when its window, title bar included, fits the desktop.
    if (bChosen && Chosen.X <= Desktop.X && Chosen.Y <= Desktop.Y - 80) return Chosen;
    // Otherwise a window a step smaller than the desktop, so its title bar and edges stay on screen.
    const double Scale = FMath::Min(1.0, 1600.0 / FMath::Max(1, Desktop.X));
    return FIntPoint(FMath::RoundToInt(Desktop.X * Scale * 0.85), FMath::RoundToInt(Desktop.Y * Scale * 0.85));
}

TArray<FIntPoint> APaddlePlayerController::GetResolutionOptions() const
{
    const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
    const FIntPoint Desktop = Settings ? Settings->GetDesktopResolution() : FIntPoint(1920, 1080);
    TArray<FIntPoint> Modes = ModeOverride;
    if (Modes.IsEmpty())
    {
        FScreenResolutionArray Available;
        if (RHIGetAvailableResolutions(Available, true))
        {
            for (const FScreenResolutionRHI& Mode : Available)
            {
                Modes.Add(FIntPoint(Mode.Width, Mode.Height));
            }
        }
    }
    return FPaddlePreferences::MakeResolutionOptions(Modes, Desktop);
}

void APaddlePlayerController::ValidateResolution()
{
    // A saved size from another monitor falls back to native.
    if (Preferences.ResolutionX > 0 && !GetResolutionOptions().Contains(FIntPoint(Preferences.ResolutionX, Preferences.ResolutionY)))
    {
        Preferences.ResolutionX = Preferences.ResolutionY = 0;
    }
}

void APaddlePlayerController::ApplyRenderScale()
{
    if (!IsLocalController() || !GEngine || GetWorld()->WorldType != EWorldType::Game) return;
    UGameUserSettings* Settings = GEngine->GetGameUserSettings();
    if (!Settings) return;
    // Keep the value in the user settings too: ApplySettings re-applies scalability from them.
    // sg.ResolutionQuality maps straight onto r.ScreenPercentage, and TSR upscales the result.
    Settings->SetResolutionScaleValueEx(static_cast<float>(Preferences.RenderScale));
    Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
    Levels.ResolutionQuality = static_cast<float>(Preferences.RenderScale);
    Scalability::SetQualityLevels(Levels);
}

FString APaddlePlayerController::GetResolutionLabel() const
{
    const FIntPoint Output = GetOutputResolution();
    const bool bChosen = Preferences.ResolutionX > 0;
    const TCHAR* Prefix = IsResolutionFixed() ? TEXT("Desktop ") : bChosen ? TEXT("") : Preferences.DisplayMode == 0 ? TEXT("Native ") : TEXT("Auto ");
    return FString::Printf(TEXT("%s%dx%d"), Prefix, Output.X, Output.Y);
}

FString APaddlePlayerController::GetRenderScaleLabel() const
{
    const FIntPoint Output = GetOutputResolution();
    return FString::Printf(TEXT("%d%%  %dx%d"), Preferences.RenderScale,
        static_cast<int32>(FMath::RoundToInt(Output.X * Preferences.RenderScale / 100.0)),
        static_cast<int32>(FMath::RoundToInt(Output.Y * Preferences.RenderScale / 100.0)));
}

FString APaddlePlayerController::GetRowDescription(int32 Row) const
{
    const auto Active = GetActiveVisualStyle();
    switch (Row)
    {
    case MasterRow: return TEXT("Adjust all game and menu audio.");
    case EngineRow: return TEXT("Adjust the sound of the motor.");
    case EffectsRow: return TEXT("Driving effects, impacts, goals and menu clicks.");
    case AmbienceRow: return TEXT("Soft background wind in the arena.");
    case CrowdRow: return TEXT("Spectators and goal cheers. Set to 0% to silence the crowd.");
    case MusicRow: return TEXT("Menu music and the quiet last-minute layer in matches.");
    case VibrationRow: return TEXT("Strength of controller vibration. Each step plays a short sample on the controller in use.");
    case CameraPresetRow: return TEXT("Choose a preset or adjust the settings below for a custom view. Modern sets keyboard ball cam to Hold.");
    case ShakeRow: return TEXT("Add camera shake during boost, flips and collisions.");
    case FieldOfViewRow: return TEXT("Wider angles show more of the court.");
    case InvertRow: return TEXT("Reverse the vertical direction of the camera stick.");
    case BallModeRow: return TEXT("Hold the assigned key to track the ball or tap it to switch cameras.");
    case PadBallModeRow: return TEXT("Hold the ball cam button to track the ball or tap it to switch cameras.");
    case DotRow: return TEXT("Mark the centre of the screen during play.");
    case SteeringSensitivityRow: return TEXT("Higher values reach full steering with less stick travel on the ground and walls.");
    case AerialSensitivityRow: return TEXT("Adjust stick response for pitch, yaw and roll in flight. Higher values also reach the flip threshold sooner.");
    case StickShapeRow: return TEXT("Per axis filters each direction separately. Circular keeps the stick angle. Square extends diagonals to the corners.");
    case DeadZoneRow: return TEXT("Ignore small stick movements to prevent drift. This also sets the camera stick dead zone.");
    case HeightRow: return TEXT("Camera height above the car in centimetres.");
    case DistanceRow: return TEXT("Distance behind the car at rest in centimetres.");
    case AngleRow: return TEXT("More negative values tilt the camera down.");
    case BallCamStiffnessRow: return TEXT("Lower values let the camera pull back at speed. At 1.00 the distance stays fixed.");
    case TransitionRow: return TEXT("Switch between chase and ball cam faster. At 2.00 the switch is instant.");
    case SwivelRow: return TEXT("Right stick look speed. Release to return to the driving view.");
    case DemoRow: return TEXT("Time to move to your respawn point after a demolition. Zero cuts straight there.");
    case PreviewRow:
    case PreviewChangeRow: return TEXT("Hold 1–4 during the respawn view to preview a spot. Spawning stays random.");
    case QualityRow:
        if (Preferences.GetGraphics(Active).IsCustom())
            return FString::Printf(TEXT("Custom settings based on %s. Press Enter or A to restore that preset."),
                PaddleGraphics::GetPresetName(Preferences.GetGraphics(Active).GetPreset()));
        switch (Preferences.GetGraphics(Active).GetPreset())
        {
        case EPaddleGraphicsPreset::Performance: return TEXT("Flat turf and fewer distant details. Keeps car and ball shadows.");
        case EPaddleGraphicsPreset::Balanced: return TEXT("Keeps nearby detail and reduces distant scenery and reflections.");
        default: return TEXT("Full scenery, richer lighting and reflections. A preset resets custom detail.");
        }
    case GrassRow: return TEXT("Choose flat, sparse or dense grass near the car.");
    case EnvironmentRow: return TEXT("Adjust scenery detail independently of the quality preset.");
    case DisplayModeRow: return TEXT("Fullscreen owns the monitor. Borderless covers the desktop.");
    case ResolutionRow:
        return IsResolutionFixed() ? TEXT("Borderless always uses the desktop size. Use Fullscreen to change it.")
            : Preferences.DisplayMode == 0 ? TEXT("Picture size on the monitor. Native matches the desktop.")
            : TEXT("Window size. Auto is a little smaller than the desktop.");
    case RenderScaleRow: return TEXT("Draws 3D at a lower size and upscales with TSR. Menus stay sharp.");
    case GameFpsRow: return TEXT("Highest frame rate while playing. Render scale never changes it.");
    case VSyncRow: return TEXT("Waits for each screen refresh to avoid tearing. May add input delay.");
    case BoostMeterRow: return TEXT("Choose the boost meter for Free Play and all matches.");
    case FlipStatusRow: return TEXT("Show when a flip or jump is available by the boost meter.");
    case TeamBoostRow: return TEXT("Show your teammate's boost supply in team matches.");
    case TeamDirectionRow: return TEXT("Point toward your teammate when they are off screen. Down means behind the camera.");
    case TeamRespawnRow: return TEXT("Show the countdown while your teammate is demolished.");
    case KickoffRoleRow: return TEXT("Show whether to take the kickoff or cover your teammate.");
    case ResetNoticeRow: return TEXT("Flash a short notice when your wheels recover a spent flip on the ball.");
    case BallCamIndicatorRow: return TEXT("Show a badge or a focus icon in the lower left while ball cam is active.");
    case ShowFpsRow: return TEXT("Puts a frame counter in the upper right.");
    case IdleFpsRow: return TEXT("The lower limit applies in menus and while the window is inactive.");
    default: return {};
    }
}

APaddlePlayerController::APaddlePlayerController()
    : Bindings(GetDefaultBindings())
{
    EquippedIndex = PaddleSkins::StartupModel(NAME_None);
    BoostIndex = PaddleBoost::Startup(NAME_None, PaddleSkins::Models()[EquippedIndex].Layout.bKestrel);
}

void APaddlePlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
    // The active style's fade. After a style swap it is the new style's, so no part of the old one stays hidden.
    if (auto* Style = PaddleLan::LocalStyle(GetWorld()))
    {
        Style->GetSightFade().AddHidden(HiddenComponents);
        // Keep the high bank clear of the meter wall and telescope for the flyover only.
        if (Cinema.Shot == FPaddleCinema::EShot::Venue)
            Style->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* Part)
            {
                if (Part->ComponentHasTag(TEXT("ClubBank")) || Part->ComponentHasTag(TEXT("CeilingBankMark")))
                    HiddenComponents.Add(Part->GetPrimitiveSceneId());
            });
    }
}

void APaddlePlayerController::UpdateCameraManager(float DeltaSeconds)
{
    if (bHome || bGarage)
    {
        // The match stays paused during the entire blend, including the first kickoff.
        const float Dt = FMath::Clamp(float(FApp::GetDeltaTime()), 0.f, 0.08f);
        if (BlendRemaining <= 0) UpdateOrbit(Dt);
        Super::UpdateCameraManager(Dt);
        if (BlendRemaining > 0 && (BlendRemaining -= Dt) <= 0) FinishEntry();
        return;
    }
    if (IsLocalController())
    {
        Replay.Update(*this, DeltaSeconds);
        Cinema.Update(*this, DeltaSeconds);
    }
    Super::UpdateCameraManager(DeltaSeconds);
    if (!IsLocalController()) return;
    auto* Style = PaddleLan::LocalStyle(GetWorld());
    FPaddleSightFade* Fade = Style ? &Style->GetSightFade() : nullptr;
    if (!Fade || !PlayerCameraManager) return;
    // Keep the whole car body and the middle of the ball in sight. Each cone stops short of its target,
    // so the wall a car drives on, or a ball rolls along, stays solid when the camera is inside the court.
    TArray<FPaddleSightFade::FTarget, TInlineAllocator<2>> Targets;
    if (Cinema.Active()) Targets.Add({Cinema.Focus,80.,120.});
    else if (Replay.Active())
    {
        // Keep the frame of the goal visible as the ball passes through the opening.
        const double Depth = FMath::Max(0., FMath::Abs(Replay.Target().X) - (APaddleArena::HalfLength - 150.));
        Targets.Add({Replay.Target(), APaddleBall::Radius * 0.9, APaddleBall::Radius + 2. * Depth});
    }
    else
    {
        if (const APaddleCar* Car = Cast<APaddleCar>(GetPawn())) Targets.Add({Car->GetViewPose().GetLocation(), 40.0, 70.0});
        if (const APaddleBall* Ball = PaddleLan::LocalBall(GetWorld())) Targets.Add({Ball->GetActorLocation(), APaddleBall::Radius * 0.9, APaddleBall::Radius});
    }
    Fade->Update(PlayerCameraManager->GetCameraCacheView().Location, Targets, DeltaSeconds);
}

void APaddlePlayerController::LoadSettings()
{
    KeyboardBindings = DefaultKeyboard();
    if (UGameplayStatics::DoesSaveGameExist(BindingsSlot, 0))
    {
        const UPaddleControllerSave* Saved = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(
            BindingsSlot, 0));
        if (Saved)
        {
            if (Saved->KeyboardBindings.Num() == 2 * ControlCount &&
                !Saved->KeyboardBindings.ContainsByPredicate([](FKey K) { return K != EKeys::Invalid && !KeyboardKeyAllowed(K); }))
                KeyboardBindings = Saved->KeyboardBindings;
            Preferences = Saved->Preferences;
            Preferences.MigrateCamera();
            Preferences.Clamp();
            TArray<FKey> LoadedBindings = Saved->Bindings;
            for (FKey& Key : LoadedBindings)
            {
                Key = GetTriggerAxis(Key);
            }
            if (LoadedBindings.Num() >= static_cast<int32>(EPaddleControl::Boost))
            {
                for (int32 Index = LoadedBindings.Num(); Index < ControlCount; ++Index)
                {
                    const FKey DefaultKey = GetDefinition(static_cast<EPaddleControl>(Index)).DefaultKey;
                    for (const FKey& Key : {DefaultKey, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_LeftShoulder,
                        EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Down,
                        EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick,
                        EKeys::Gamepad_RightStick_Up, EKeys::Gamepad_RightStick_Down, EKeys::Gamepad_RightStick_Left,
                        EKeys::Gamepad_RightStick_Right, EKeys::Gamepad_Special_Left, EKeys::Gamepad_LeftStick_Up,
                        EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top,
                        EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right})
                    {
                        if (Key == EKeys::Invalid || !LoadedBindings.Contains(Key))
                        {
                            LoadedBindings.Add(Key);
                            break;
                        }
                    }
                }
            }
            if (AreBindingsValid(LoadedBindings))
            {
                Bindings = MoveTemp(LoadedBindings);
                if (AreBindingsValid(Saved->AlternateBindings)) Bindings.Append(Saved->AlternateBindings);
                else Bindings.SetNum(2 * ControlCount);
            }
        }
    }
    else
    {
        Preferences.DeadZonePercent = FPaddleCameraSettings::FreshDeadZone;
        Preferences.bStartCard = IsNewPlayer();
    }
    ValidateResolution();
}

bool APaddlePlayerController::IsNewPlayer() const
{
    // Someone who never changed a setting has no preferences, but played matches or drills leave a save of their own.
    return !UGameplayStatics::DoesSaveGameExist(BindingsSlot, 0) &&
        !ProgressSlots.ContainsByPredicate([](const FString& Slot) { return UGameplayStatics::DoesSaveGameExist(Slot, 0); });
}

#if WITH_DEV_AUTOMATION_TESTS
static bool IsPaddleStyleCapture()
{
    static const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("StyleFrames"))
        || FParse::Param(FCommandLine::Get(), TEXT("StyleScreens"));
    return bCapture;
}
#endif

void APaddlePlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_ListenServer && !IsLocalController()) return;
#if WITH_DEV_AUTOMATION_TESTS
    // Dedicated capture runs use the command-line viewport, clock and default HUD.
    // Avoid loading a player's video preferences or saving benchmark settings over them.
    if (IsPaddleStyleCapture() || FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
    {
        // Capture runs skip saved preferences but still display input prompts.
        KeyboardBindings = DefaultKeyboard();
        return;
    }
#endif
    LoadSettings();
    // Automated sessions start with predictable choices, also on an empty profile.
    if (FCString::Stristr(FCommandLine::Get(), TEXT("Automation RunTests"))) Preferences.bStartCard = false;
    ApplyKeyboard();
    ApplyAudio();
    if (IsLocalController()) UPaddleRumble::SetMaster(Preferences.Vibration, false);
    if (GetLocalPlayer()) PlayStation = FPaddlePlayStation::Start(this);
    const int32 Body = PaddleSkins::StartupModel(Preferences.CarModel);
    ApplyLoadout(Body, PaddleBoost::Startup(Preferences.BoostEffect, PaddleSkins::Models()[Body].Layout.bKestrel));
    if (CanApplyVideo() && FSlateApplication::IsInitialized())
    {
        FSlateApplication& App = FSlateApplication::Get();
        bFocused = App.IsActive();
        App.OnApplicationActivationStateChanged().AddUObject(this, &APaddlePlayerController::OnFocusChanged);
        App.OnRegularWindowMovedOrResized().AddUObject(this, &APaddlePlayerController::OnWindowMoved);
    }
    ApplyVideo(true);
}

FKey APaddlePlayerController::GetBinding(EPaddleControl Control) const
{
    return Bindings[static_cast<int32>(Control)];
}

FString APaddlePlayerController::GetControlLabel(EPaddleControl Control)
{
    return GetDefinition(Control).Label;
}

FKey APaddlePlayerController::GetPromptKey(EPaddleControl Control) const
{
    if (UsesMenuGamepad())
    {
        const FKey Primary = GetBinding(Control);
        return Primary.IsValid() ? Primary : Bindings[ControlCount + int32(Control)];
    }
    const int32 Slot = 2 * int32(Control);
    if (KeyboardBindings.IsValidIndex(Slot) && KeyboardBindings[Slot].IsValid()) return KeyboardBindings[Slot];
    return KeyboardBindings.IsValidIndex(Slot + 1) ? KeyboardBindings[Slot + 1] : EKeys::Invalid;
}

FString APaddlePlayerController::GetBindingLabel(const FKey& Key) const
{
    if (Key == EKeys::Invalid)
    {
        return TEXT("Unbound");
    }

    static const TMap<FKey, FString> ShortNames = {
        {EKeys::Gamepad_LeftTriggerAxis, TEXT("Left trigger")},
        {EKeys::Gamepad_RightTriggerAxis, TEXT("Right trigger")},
        {EKeys::Gamepad_LeftStick_Left, TEXT("Left stick left")},
        {EKeys::Gamepad_LeftStick_Right, TEXT("Left stick right")},
        {EKeys::Gamepad_LeftStick_Up, TEXT("Left stick up")},
        {EKeys::Gamepad_LeftStick_Down, TEXT("Left stick down")},
        {EKeys::Gamepad_RightStick_Left, TEXT("Right stick left")},
        {EKeys::Gamepad_RightStick_Right, TEXT("Right stick right")},
        {EKeys::Gamepad_RightStick_Up, TEXT("Right stick up")},
        {EKeys::Gamepad_RightStick_Down, TEXT("Right stick down")},
        {EKeys::Gamepad_LeftShoulder, TEXT("LB / L1")},
        {EKeys::Gamepad_RightShoulder, TEXT("RB / R1")},
        {EKeys::Gamepad_LeftThumbstick, TEXT("LS click / L3")},
        {EKeys::Gamepad_RightThumbstick, TEXT("RS click / R3")},
        {EKeys::Gamepad_Special_Left, TEXT("View / Create")},
        {EKeys::Gamepad_FaceButton_Bottom, TEXT("A / Cross")},
        {EKeys::Gamepad_FaceButton_Right, TEXT("B / Circle")},
        {EKeys::Gamepad_FaceButton_Left, TEXT("X / Square")},
        {EKeys::Gamepad_FaceButton_Top, TEXT("Y / Triangle")}
    };
    const FString* Label = ShortNames.Find(Key);
    if (!Label) return Key.GetDisplayName(false).ToString();
    FString Xbox, Sony;
    if (Label->Split(TEXT(" / "), &Xbox, &Sony)) return UsesPlayStation() ? Sony : Xbox;
    return *Label;
}

FString APaddlePlayerController::PlayBindingLabel(EPaddleControl Control) const
{
    return GetBindingLabel(GetPromptKey(Control));
}

FVector2D APaddlePlayerController::GetCameraStick() const
{
    // Use raw axes so the engine dead zone is not stacked with the player's. Ignore rebound directions.
    const auto Read = [this](const FKey& Axis, const FKey& Negative, const FKey& Positive)
    {
        if (!PlayerInput || AxesAwaitingNeutral.Contains(Axis)) return 0.f;
        const float Value = PlayerInput->GetRawKeyValue(Axis);
        return Value && !IsBoundToControl(Value < 0.f ? Negative : Positive) ? Value : 0.f;
    };
    return FVector2D(Read(EKeys::Gamepad_RightX, EKeys::Gamepad_RightStick_Left, EKeys::Gamepad_RightStick_Right),
                     Read(EKeys::Gamepad_RightY, EKeys::Gamepad_RightStick_Down, EKeys::Gamepad_RightStick_Up));
}

float APaddlePlayerController::GetGamepadValue(EPaddleControl Control, bool bAirborne) const
{
    if (bHome || bControlsMenuOpen || !PlayerInput)
    {
        return 0.0f;
    }

    // Combine before edge detection so overlapping buttons act as one continuous hold.
    const float Primary = ReadGamepadKey(Control, GetBinding(Control), bAirborne);
    const FKey& Alternate = Bindings[ControlCount + int32(Control)];
    return Alternate.IsValid() ? FMath::Max(Primary, ReadGamepadKey(Control, Alternate, bAirborne)) : Primary;
}

float APaddlePlayerController::ReadGamepadKey(EPaddleControl Control, const FKey& Key, bool bAirborne) const
{
    if (Key == EKeys::Invalid)
    {
        return 0.0f;
    }
    if (const FStickAxis* Stick = FindStickDirection(Key))
    {
        const float Sign = Key == Stick->Positive ? 1.0f : -1.0f;
        if (AxesAwaitingNeutral.Contains(Stick->Axis)) return 0.f;
        const float Value = PlayerInput->GetRawKeyValue(Stick->Axis);
        if (Sign * Value <= 0.f) return 0.f;
        const bool bSteer = Control == EPaddleControl::SteerLeft || Control == EPaddleControl::SteerRight;
        const bool bPitchOrRoll = Control == EPaddleControl::PitchUp || Control == EPaddleControl::PitchDown
            || Control == EPaddleControl::AirRollLeft || Control == EPaddleControl::AirRollRight;
        if (!bSteer && !bPitchOrRoll) return ApplyDeadZone(Sign * Value, Preferences.DeadZonePercent * .01f);

        // Both transforms are symmetric, so put the bound axis first even on a remapped stick.
        const float Other = Preferences.StickShape == EPaddleStickShape::PerAxis || AxesAwaitingNeutral.Contains(Stick->OtherAxis)
            ? 0.f : PlayerInput->GetRawKeyValue(Stick->OtherAxis);
        return Sign * Preferences.StickResponse({Value, Other}, bPitchOrRoll || bAirborne).X;
    }
    if (Key.IsAxis1D())
    {
        return AxesAwaitingNeutral.Contains(Key)
            ? 0.0f : ApplyDeadZone(PlayerInput->GetRawKeyValue(Key), 0.06f);
    }
    return IsInputKeyDown(Key) ? 1.0f : 0.0f;
}

bool APaddlePlayerController::ResultsActive() const
{
    if (Cinema.Active()) return false;
    if (const auto* State = GetWorld()->GetGameState<APaddleLanState>())
        return State->Score.Phase == EDuelPhase::Finished;
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return Game && Game->GetPhase() == EDuelPhase::Finished;
}

bool APaddlePlayerController::Navigating() const
{
    return !bCapturingBinding && (bHome || bGarage || bLobbyOpen || bControlsMenuOpen || IsConfirmingLeave() || ResultsActive());
}

bool APaddlePlayerController::ShowingResults() const
{
    return !bHome && !bGarage && !bLobbyOpen && !bControlsMenuOpen && !CareerMenu &&
        !IsConfirmingLeave() && ResultsActive();
}

void APaddlePlayerController::PostProcessInput(float DeltaTime, bool bGamePaused)
{
    Super::PostProcessInput(DeltaTime, bGamePaused);
    if (!ResultsActive())
    {
        ResultChoice = 0;
        if (bGarage && !bHome && !bLobbyOpen) CloseGarage();
    }
    // Results live on the HUD, outside the normal menu widget stack. Release
    // the cursor only while the choices are on screen, never during the film.
    const bool bPointer = ShowingResults();
    if (bPointer != bResultPointer)
    {
        bResultPointer = bPointer;
        SetShowMouseCursor(bPointer);
        if (bPointer) SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
        else SetInputMode(FInputModeGameOnly());
    }
    if (Navigating()) ProcessMenuStick();
    else
    {
        MenuStick = FVector2D::ZeroVector;
        StickDirection = EKeys::Invalid;
    }
}

void APaddlePlayerController::EndStickTest()
{
    bTestingStick = false;
    StickDirection = EKeys::Invalid;
    MenuStick = FVector2D::ZeroVector;
    AxesAwaitingNeutral = DeflectedAxes;
}

void APaddlePlayerController::ProcessMenuStick()
{
    if (bTestingStick) return;
    // Resolve both axes from the same frame. Use separate engage/release
    // thresholds so noise near a diagonal cannot edit the row just selected.
    const double X = FMath::Abs(MenuStick.X), Y = FMath::Abs(MenuStick.Y);
    if (FMath::Max(X,Y) < .32)
    {
        StickDirection = EKeys::Invalid;
        return;
    }
    // A quick reversal can cross neutral between polls. Allow a new
    // cardinal direction only after the previous axis has clearly released.
    if (StickDirection.IsValid())
    {
        const bool bVertical = StickDirection == EKeys::Gamepad_DPad_Up || StickDirection == EKeys::Gamepad_DPad_Down;
        const double Along = StickDirection == EKeys::Gamepad_DPad_Down ? -MenuStick.Y :
            StickDirection == EKeys::Gamepad_DPad_Up ? MenuStick.Y :
            StickDirection == EKeys::Gamepad_DPad_Left ? -MenuStick.X : MenuStick.X;
        if (Along < .32 && FMath::Max(X,Y) > .78 && FMath::Min(X,Y) < .24)
            StickDirection = EKeys::Invalid;
        else if (Along < .5 || (bVertical ? Y < X : X < Y)) return;
    }
    const double Now = FPlatformTime::Seconds();
    if (!StickDirection.IsValid())
    {
        if (FMath::Max(X,Y) < .60) return;
        StickDirection = Y >= X
            ? (MenuStick.Y < 0 ? EKeys::Gamepad_DPad_Down : EKeys::Gamepad_DPad_Up)
            : (MenuStick.X < 0 ? EKeys::Gamepad_DPad_Left : EKeys::Gamepad_DPad_Right);
        NextStickStep = Now + .38;
    }
    else
    {
        if (Now < NextStickStep) return;
        NextStickStep = Now + .135;
    }
    TGuardValue<bool> StickInput(bMenuStickInput,true);
    InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
        StickDirection, IE_Pressed, FPlatformTime::Cycles64()));
}

EPaddleDrill APaddlePlayerController::ResultDrill() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || Game->IsLan() || ChampionshipRival() || Game->GetPhase() != EDuelPhase::Finished ||
        Game->GetPlayerGoals() >= Game->GetBotGoals()) return EPaddleDrill::None;
    return Game->GetMatchStats().Players[0].Goals ? EPaddleDrill::Save : EPaddleDrill::Shot;
}

bool APaddlePlayerController::HasResultChoice(int32 Choice) const
{
    if (Choice == PracticeResult) return ResultDrill() != EPaddleDrill::None;
    return Choice >= 0 && Choice < PracticeResult && (!ChampionshipRival() || (Choice != 2 && Choice != 4));
}

void APaddlePlayerController::FocusResult(int32 Choice)
{
    if (ShowingResults() && HasResultChoice(Choice)) ResultChoice = Choice;
}

void APaddlePlayerController::ChooseResult(int32 Choice)
{
    if (!ShowingResults() || !HasResultChoice(Choice)) return;
    RecordCareerResult();
    PlayMenuConfirm();
    ResultChoice = Choice;
    auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (Choice == 0)
    {
        if (State) ServerLanReady(State->Score.Stats.MatchId, true);
        else if (ChampionshipRival()) RequestHome();
        else StartBotMatch();
    }
    else if (Choice == 1) OpenMatchGarage();
    else if (Choice == 2)
    {
        if (State) ServerLanReady(State->Score.Stats.MatchId, false);
        else
        {
            CareerMenu = SNew(SPaddleCareer).Player(this);
            SetMenuVisible(true);
        }
    }
    else if (Choice == 3) ToggleControlsMenu();
    else if (Choice == 4) RequestHome();
    else if (Choice == PracticeResult)
    {
        const auto Drill = ResultDrill();
        // Reuse the paused menu handoff. This also restores a borrowed arcade
        // court and clears the first-match level before a later duel.
        ShowHome();
        if (OnHomePage()) ChooseHome(ChallengesRow);
        if (IsChallengeMenu()) ChooseHome(int32(Drill));
    }
}

bool APaddlePlayerController::HandleResultInput(FKey Key)
{
    if (HasResultChoice(PracticeResult))
    {
        if (Key == EKeys::P || Key == EKeys::Gamepad_RightShoulder)
        {
            ChooseResult(PracticeResult);
            return true;
        }
        if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right)
        {
            FocusResult(PracticeResult);
            return true;
        }
        if (ResultChoice == PracticeResult && (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left))
        {
            FocusResult(0);
            return true;
        }
    }
    const bool Previous = Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder;
    if (Previous || Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder)
    {
        if (const auto* Lan = GetWorld()->GetGameState<APaddleLanState>(); Lan &&
            Lan->Series.Remaining && Lan->Lobby.Rotation == EPaddleRotation::Vote)
        {
            ServerArenaVote(Lan->Score.Stats.MatchId, Previous ? -1 : 1);
            return true;
        }
    }
    const bool Up = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
    const bool Down = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
    if (Up || Down)
    {
        // The practice button is to the right of the list. Keep the usual
        // wrap between Rematch and Main Menu for vertical navigation.
        if (ResultChoice == PracticeResult) ResultChoice = 0;
        else
        {
            do ResultChoice = (ResultChoice + (Up ? PracticeResult-1 : 1)) % PracticeResult;
            while (!HasResultChoice(ResultChoice));
        }
        return true;
    }
    if (!IsLan() && !ChampionshipRival() && (Key == EKeys::C || Key == EKeys::Gamepad_FaceButton_Top))
        ChooseResult(2);
    else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) ChooseResult(ResultChoice);
    else return false;
    return true;
}

bool APaddlePlayerController::InputKey(const FInputKeyEventArgs& Raw)
{
    FInputKeyEventArgs Args = Raw;
#if WITH_DEV_AUTOMATION_TESTS
    // Keep connected devices out of guided practice and LAN automation. Only
    // their scripted taps may change prompts or steer a neutral jump.
    static const bool bLanSmoke = FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"));
    if ((bLanSmoke || (GIsAutomationTesting && InGuidedPractice())) &&
        (Args.Viewport || (Args.Key.IsGamepadKey() && !bTestControllerInput))) return true;
    // Keep live viewport input out of offscreen captures. The wall replay
    // drives through SendKey, which supplies no viewport for scripted keys.
    static const bool bWallReplay = FParse::Param(FCommandLine::Get(), TEXT("WallViewMotion"));
    if (IsPaddleStyleCapture() && (Args.Viewport || !bWallReplay)) return true;
#endif
    if (Args.Event == IE_Pressed || (Args.Event == IE_Axis && Args.Key.IsGamepadKey()
        && FMath::Abs(Args.AmountDepressed) >= NeutralThreshold))
    {
        bMenuGamepad = Args.Key.IsGamepadKey();
        // The bindings table follows the device in use. A capture keeps the device it started on,
        // the mouse keeps the device its chips picked, and a slightly drifting stick changes nothing.
        if (bControlsMenuOpen && !bCapturingBinding && !Args.Key.IsMouseButton() && EditingGamepad() != bMenuGamepad
            && (Args.Event == IE_Pressed || FMath::Abs(Args.AmountDepressed) >= .5f))
            SelectBindingSlot(bMenuGamepad, EditingBackup());
    }
    if (Args.Event == IE_Axis && Args.Key.IsGamepadKey() && Args.Key.IsAxis1D())
    {
        if (FMath::Abs(Args.AmountDepressed) < NeutralThreshold)
        {
            DeflectedAxes.Remove(Args.Key);
            AxesAwaitingNeutral.Remove(Args.Key);
        }
        else
        {
            DeflectedAxes.Add(Args.Key);
        }
    }

    if (Cinema.Active() && !bControlsMenuOpen && !IsConfirmingLeave() && Args.Event==IE_Pressed &&
        (Args.Key==EKeys::Enter || Args.Key==EKeys::Gamepad_FaceButton_Bottom))
    {
        Cinema.Skip(*this);
        return true;
    }

    // Handle physical presses before menu auto-repeat turns them into synthetic taps.
    if (Args.Event == IE_Pressed && (Args.Key == EKeys::Tab || Args.Key == EKeys::Gamepad_Special_Left))
        Chat.Group = INDEX_NONE;
    if (!bHome && !bLobbyOpen && !bGarage && !bControlsMenuOpen && !IsConfirmingLeave() &&
        !bMenuStickInput && Args.Event == IE_Pressed && QuickChatInput(Args)) return true;
    if (Navigating())
    {
        if (Args.Event == IE_Axis && (Args.Key == EKeys::Gamepad_LeftX || Args.Key == EKeys::Gamepad_LeftY))
        {
            if (AxesAwaitingNeutral.Contains(Args.Key)) return true;
            double& Axis = Args.Key == EKeys::Gamepad_LeftX ? MenuStick.X : MenuStick.Y;
            // Do not lose a complete short flick delivered between two ticks.
            if (FMath::Abs(Axis) >= .60 && FMath::Abs(Args.AmountDepressed) < .32 && !StickDirection.IsValid())
                ProcessMenuStick();
            Axis = Args.AmountDepressed;
            if (MenuStick.GetAbsMax() < .32) StickDirection = EKeys::Invalid;
            return true;
        }
        if (Args.Event == IE_Repeat && (Args.Key == EKeys::Gamepad_DPad_Up || Args.Key == EKeys::Gamepad_DPad_Down ||
            Args.Key == EKeys::Gamepad_DPad_Left || Args.Key == EKeys::Gamepad_DPad_Right))
            Args.Event = IE_Pressed;
    }

    if (bPickingCourt)
    {
        if (Args.Event == IE_Pressed) HandleCourtInput(Args.Key);
        return true;
    }
    if (Args.Event == IE_Pressed && (Args.Key == EKeys::C || Args.Key == EKeys::Gamepad_FaceButton_Left) &&
        ((bFreePlayPause && !InGuidedPractice()) || (OnHomePage() && !bControlsMenuOpen && !CareerMenu && !ChampionshipMenu &&
            BlendRemaining <= 0 && HomeItems().Contains(MapRow))))
    {
        OpenCourtPicker();
        return true;
    }
    if (bGarage)
    {
        HandleHomeInput(Args);
        return true;
    }
    if (bLobbyOpen)
    {
        if (Args.Event == IE_Pressed) LobbyInput(Args.Key);
        return true;
    }
    if (IsConfirmingLeave() || CareerMenu || (bHome && !bControlsMenuOpen))
    {
        if (BlendRemaining <= 0) HandleHomeInput(Args);
        return true;
    }
    if (Args.Event == IE_Pressed && !bControlsMenuOpen && HandleWarmupInput(Args.Key)) return true;
    if (Args.Event == IE_Pressed && !bControlsMenuOpen && ResultsActive() && HandleResultInput(Args.Key)) return true;
    if (!bControlsMenuOpen && Args.Event == IE_Pressed &&
        (Args.Key == EKeys::Enter || Args.Key == EKeys::Gamepad_FaceButton_Bottom))
    {
        const auto* State = GetWorld()->GetGameState<APaddleLanState>();
        if (State && State->Score.Phase == EDuelPhase::Replay)
        {
            const auto& Score = State->Score;
            ServerSkipReplay(Score.Stats.MatchId, Score.Blue + Score.Orange);
            return true;
        }
        auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
        if (!State && Game && Game->GetPhase() == EDuelPhase::Replay)
        {
            Game->VoteReplay(this, Game->GetMatchStats().MatchId, Game->GetBlueGoals() + Game->GetOrangeGoals());
            return true;
        }
    }
    if (Args.Event == IE_Pressed && !bControlsMenuOpen && Args.Key == EKeys::F3)
    {
        if (auto* Driver = Cast<APaddleCar>(GetPawn()); Driver && Driver->IsBikePrototype())
        {
            Driver->ToggleBikeOverlay();
            return true;
        }
        if (auto* State = GetWorld()->GetGameState<APaddleLanState>())
        {
            State->bShowNetwork = !State->bShowNetwork;
            return true;
        }
    }
    if (Args.Event == IE_Pressed && !bControlsMenuOpen && (Args.Key == EKeys::L || Args.Key == EKeys::Gamepad_FaceButton_Top))
    {
        if (auto* State = GetWorld()->GetGameState<APaddleLanState>(); State && State->Score.Phase == EDuelPhase::Finished)
        {
            ServerLanReady(State->Score.Stats.MatchId, false);
            return true;
        }
    }
    if (Args.Event == IE_Pressed && !bCapturingBinding && !bHome
        && (Args.Key == EKeys::M || Args.Key == EKeys::Gamepad_FaceButton_Left))
    {
        const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
        auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
        if (bControlsMenuOpen || (Lan && Lan->Score.Phase == EDuelPhase::Finished) || (Game && Game->GetPhase() == EDuelPhase::Finished))
        {
            RequestHome();
            return true;
        }
    }
    // Within settings Esc belongs to capture, Back or Resume.
    if ((!bControlsMenuOpen && Args.Key == EKeys::Escape) || Args.Key == EKeys::Gamepad_Special_Right
#if WITH_EDITOR
        || (Args.Key == EKeys::F1 && GetWorld()->WorldType == EWorldType::PIE)
#endif
    )
    {
        if (Args.Event == IE_Pressed)
        {
            if (bCapturingBinding)
            {
                bCapturingBinding = false;
                MenuFeedback = TEXT("Binding unchanged");
            }
            // Every way back skips the first match. Only its own button starts it.
            else if (bFreePlayPause && OffersFirstMatch()) ShowHome();
            else ToggleControlsMenu();
        }
        return true;
    }

    if (bControlsMenuOpen)
    {
        if (!bCapturingBinding && Args.Key == EKeys::Gamepad_Special_Left && Args.Event == IE_Pressed)
        {
            SwitchMode();
            return true;
        }
        HandleMenuInput(Args);
        return true;
    }
    if (Args.Event == IE_Pressed && Args.Key == EKeys::T && !InGuidedPractice())
    {
        if (auto* Car = Cast<APaddleCar>(GetPawn()); Car && Car->HasShift())
        {
            Car->RequestShift();
            return true;
        }
    }
    if (Args.Event == IE_Pressed && PaddleFreePlay::HandlePress(*this, Args.Key)) return true;

    // A held menu confirmation can keep producing repeats after focus moves to gameplay.
    if (Args.Event == IE_Repeat && (Args.Key == EKeys::Enter || Args.Key == EKeys::Gamepad_FaceButton_Bottom)) return true;
    return Super::InputKey(Args);
}

bool APaddlePlayerController::IsInDuel() const
{
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return IsLan() || (Game && Game->IsDuel());
}

void APaddlePlayerController::SwitchMode()
{
    if (!bControlsMenuOpen || bCapturingBinding || bHome) return;
    if (IsInDuel()) RequestExit(EExit::Training);
}

bool APaddlePlayerController::InGuidedPractice() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return Game && Game->InGuidedPractice();
}

bool APaddlePlayerController::OffersFirstMatch() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return bFirstDrive && Game && Game->GetLesson() == EPaddleLesson::Rebound && Game->LessonScored();
}

void APaddlePlayerController::RetireStartCard()
{
    if (!Preferences.bStartCard) return;
    Preferences.bStartCard = false;
    SaveBindings(Bindings);
}

void APaddlePlayerController::StartBotMatch()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game) return;
    Game->StartDuel();
    // A championship rival keeps the level of the season.
    if (bRookieMatch && !ChampionshipRival() && Game->GetBot()) Game->GetBot()->BotLevel = GetBotLevel();
}

bool APaddlePlayerController::OffersStriker() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return !bFirstDrive && Game && Game->GetLesson() == EPaddleLesson::Rebound && Game->LessonScored();
}

bool APaddlePlayerController::OffersDrillMatch() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return Game && Game->Challenges.InProgress() && Game->Challenges.Finished && Game->Challenges.Score > 0;
}

int32 APaddlePlayerController::PauseRows() const
{
    return InGuidedPractice() ? (OffersDrillMatch() ? 5 : 4) : 6;
}

void APaddlePlayerController::PlayFromPractice()
{
    bRookieMatch = OffersFirstMatch();
    if (!bRookieMatch) HighlightHome(ChallengesRow);
    bFirstDrive = false;
    // Both routes restore the player's court and park seed while play is paused.
    GetWorld()->GetAuthGameMode<APaddleGameMode>()->ReturnToTraining();
    StartBotMatch();
    ToggleControlsMenu();
}

void APaddlePlayerController::ShowLessonResult()
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (Game && Game->GetLesson() == EPaddleLesson::Rebound && Game->LessonScored()) RetireStartCard();
    if (!bControlsMenuOpen && InGuidedPractice()) ToggleControlsMenu();
}

void APaddlePlayerController::ChoosePause(int32 Choice)
{
    if (!bFreePlayPause || Choice < 0 || Choice >= PauseRows()) return;
    PlayMenuConfirm();
    if (Choice == 4 && OffersDrillMatch()) return PlayFromPractice();
    // At the end of a replayed tutorial, Finish already returns to the
    // menu. Use the extra row to offer a first drill and move Settings down.
    if (Choice == 1 && OffersStriker())
    {
        auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
        Game->ReturnToTraining();
        Game->Challenges.LoadRecords(TEXT("PaddleTraining"));
        if (!Game->StartGuidedPractice(EPaddleDrill::Shot)) return ShowHome();
        ToggleControlsMenu();
        return;
    }
    // Guided practice omits Change court.
    if (Choice > 0 && InGuidedPractice() && !(Choice == 2 && OffersStriker())) ++Choice;
    if (Choice == 0) ToggleControlsMenu();
    else if (Choice == 1) OpenCourtPicker();
    else if (Choice == 2)
    {
        bFreePlayPause = false;
        SelectDevice(bMenuGamepad ? EDevice::Gamepad : EDevice::Keyboard);
        MenuFeedback.Reset();
        SetMenuVisible(true);
    }
    else if (Choice == 3) RequestHome();
    else if (Choice == 4)
    {
        if (InGuidedPractice())
        {
            auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
            auto& Drills = Game->Challenges;
            if (Drills.InProgress() && Drills.Finished)
                Drills.Active = EPaddleDrill((int32(Drills.Active)+1) % int32(EPaddleDrill::None));
            Game->ResetPractice(*GetPawn<APaddleCar>());
            ToggleControlsMenu();
            return;
        }
        Preferences.bShowBallControls = !Preferences.bShowBallControls;
        MenuFeedback.Reset();
        if (!SaveBindings(Bindings)) Preferences.bShowBallControls = !Preferences.bShowBallControls;
    }
    else if (Choice == 5 && !InGuidedPractice())
    {
        Preferences.bFreePlayUnlimitedBoost = !Preferences.bFreePlayUnlimitedBoost;
        MenuFeedback.Reset();
        if (!SaveBindings(Bindings)) Preferences.bFreePlayUnlimitedBoost = !Preferences.bFreePlayUnlimitedBoost;
        if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->ApplyBoostRule();
    }
}

void APaddlePlayerController::SetFreePlayUnlimitedBoost(bool bUnlimited)
{
    Preferences.bFreePlayUnlimitedBoost = bUnlimited;
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->ApplyBoostRule();
}

void APaddlePlayerController::BackFromSettings()
{
    if (bHome || IsInDuel()) return ToggleControlsMenu();
    bFreePlayPause = true;
    PauseChoice = InGuidedPractice() && !OffersStriker() ? 1 : 2;
    MenuFeedback.Reset();
    SetMenuVisible(true);
}

void APaddlePlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    OrbitStick = 0;
    MenuStick = FVector2D::ZeroVector;
    StickDirection = EKeys::Invalid;
    DeflectedAxes.Reset();
    AxesAwaitingNeutral.Reset();
}

void APaddlePlayerController::ToggleControlsMenu()
{
    const bool bOpening = !bControlsMenuOpen;
    if (!bOpening && bFreePlayPause && InGuidedPractice())
    {
        auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
        if (Game->Challenges.InProgress() && Game->Challenges.Finished)
            Game->ResetPractice(*GetPawn<APaddleCar>());
        if (OffersFirstMatch()) return PlayFromPractice();
        if (Game->LessonScored() && !Game->AdvanceTutorial()) return ShowHome();
    }
    if (bHome || IsLan() || SetPause(bOpening))
    {
        bControlsMenuOpen = bOpening;
        bLeaveFocused = false;
        if (bOpening) SelectDevice(bMenuGamepad ? EDevice::Gamepad : EDevice::Keyboard);
        bFreePlayPause = bOpening && !bHome && !IsInDuel();
        PauseChoice = 0;
        bCapturingBinding = false;
        MenuFeedback.Reset();
        Super::FlushPressedKeys();
        AxesAwaitingNeutral = DeflectedAxes;
        OrbitStick = 0;
        SetMenuVisible(bOpening || bHome);
        RefreshFrameLimit();
    }
}

void APaddlePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    Replay.Reset();
    Cinema.Reset();
    if (FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().OnApplicationActivationStateChanged().RemoveAll(this);
        FSlateApplication::Get().OnRegularWindowMovedOrResized().RemoveAll(this);
    }
    PlayStation.Reset();
    if (Ambience) Ambience->Stop();
    if (bHome) GetWorld()->bIsCameraMoveableWhenPaused = bOldCameraPaused;
    SetMenuVisible(false);
    Super::EndPlay(EndPlayReason);
}

void APaddlePlayerController::SetMenuVisible(bool bVisible)
{
    bResultPointer = false;
    Chat.Group = INDEX_NONE;
    EndStickTest();
    ReleaseMenuPreview();
    const ULocalPlayer* LocalPlayer = GetLocalPlayer();
    UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
    if (!Viewport)
    {
        return;
    }

    if (ControlsMenu.IsValid())
    {
        Viewport->RemoveViewportWidgetContent(ControlsMenu.ToSharedRef());
        ControlsMenu.Reset();
    }
    SetShowMouseCursor(bVisible);
    if (bVisible)
    {
        if (CareerMenu) ControlsMenu = CareerMenu;
        else if (ChampionshipMenu) ControlsMenu = ChampionshipMenu;
        else if (bPickingCourt || bGarage) ControlsMenu = SNew(SPaddleHome).Player(this);
        else if (bLobbyOpen) ControlsMenu = SNew(SPaddleLobby).Player(this);
        else if (IsConfirmingLeave() || (bHome && !bControlsMenuOpen))
            ControlsMenu = SNew(SPaddleHome).Player(this);
        else
            ControlsMenu = SNew(SPaddleControlsMenu).Player(this);
        const auto Focus = ControlsMenu;
        if (bLobbyOpen || bPickingCourt)
        {
            ControlsMenu = SNew(SOverlay)
                + SOverlay::Slot()[Focus.ToSharedRef()]
                + SOverlay::Slot()[SNew(SPaddleParkControls).Player(this)];
        }
        Viewport->AddViewportWidgetContent(ControlsMenu.ToSharedRef(), 100);
        FInputModeGameAndUI InputMode;
        InputMode.SetWidgetToFocus(Focus);
        InputMode.SetHideCursorDuringCapture(false);
        SetInputMode(InputMode);
    }
    else
    {
        SetInputMode(FInputModeGameOnly());
    }
}

void APaddlePlayerController::ApplyKeyboard()
{
    if (!PlayerInput || KeyboardBindings.Num() != 2 * ControlCount) return;
    // Rebuild only this local player's driving actions. Preserve unrelated mappings.
    for (int32 Row = 0; Row < ControlCount; ++Row)
    {
        const FKeyboardRow& Def = KeyboardRows[Row];
        PlayerInput->AxisMappings.RemoveAll([&](const FInputAxisKeyMapping& M)
        {
            return M.AxisName == Def.Axis && M.Scale == Def.Scale && !M.Key.IsGamepadKey();
        });
        PlayerInput->ActionMappings.RemoveAll([&](const FInputActionKeyMapping& M)
        {
            return M.ActionName == Def.Action && !M.Key.IsGamepadKey();
        });
        for (int32 Slot = 0; Slot < 2; ++Slot)
        {
            const FKey Key = KeyboardBindings[2 * Row + Slot];
            if (!Key.IsValid()) continue;
            if (!Def.Axis.IsNone()) PlayerInput->AxisMappings.Emplace(Def.Axis, Key, Def.Scale);
            if (!Def.Action.IsNone()) PlayerInput->ActionMappings.Emplace(Def.Action, Key);
        }
    }
    PlayerInput->ForceRebuildingKeyMaps(false);
}

void APaddlePlayerController::SelectDevice(EDevice Device)
{
    if (bCapturingBinding) return;
    BindingDevice = Device;
    MenuFeedback.Reset();
}

FKey APaddlePlayerController::EditingKey(int32 Row) const
{
    return GetSlotKey(Row, EditingGamepad(), EditingBackup());
}

FKey APaddlePlayerController::GetSlotKey(int32 Row, bool bGamepad, bool bBackup) const
{
    const TArray<FKey>& Keys = bGamepad ? Bindings : KeyboardBindings;
    const int32 Slot = bGamepad ? Row + (bBackup ? ControlCount : 0) : 2 * Row + int32(bBackup);
    return Keys.IsValidIndex(Slot) ? Keys[Slot] : EKeys::Invalid;
}

void APaddlePlayerController::SaveKeyboard(TArray<FKey> Keys)
{
    Swap(Keys, KeyboardBindings);
    if (!SaveBindings(Bindings))
    {
        Swap(Keys, KeyboardBindings);
        return;
    }
    ApplyKeyboard();
    MenuFeedback = TEXT("Keyboard bindings saved");
}

void APaddlePlayerController::BindKeyboard(FKey Key)
{
    const int32 Slot = 2 * SelectedRow + int32(BindingDevice);
    if (!KeyboardBindings.IsValidIndex(Slot)) return;
    TArray<FKey> Keys = KeyboardBindings;
    Keys[Slot] = EKeys::Invalid;
    if (Key.IsValid())
    {
        if (Keys[Slot ^ 1] == Key) Keys[Slot ^ 1] = EKeys::Invalid;
        const int32 Other = Keys.Find(Key);
        if (Other != INDEX_NONE && PendingConflict != Key && KeyboardBindings[Slot] != Key)
        {
            PendingConflict = Key;
            MenuFeedback = FString::Printf(TEXT("Also used for %s. Press the key again to share it, or Esc to cancel."),
                *GetControlLabel(EPaddleControl(Other / 2)));
            return;
        }
    }
    Keys[Slot] = Key;
    bCapturingBinding = false;
    SaveKeyboard(MoveTemp(Keys));
}

void APaddlePlayerController::ApplyAudio()
{
    if (Ambience) Ambience->Inputs->SetLevels(Preferences.Volume);
    for (TActorIterator<APaddleCar> It(GetWorld()); It; ++It)
        if (auto* Audio = It->FindComponentByClass<UPaddleAudio>()) Audio->Inputs->SetLevels(Preferences.Volume);
}

void APaddlePlayerController::SetVolume(int32 Row, int32 Percent)
{
    const int32 Index = Row - MasterRow;
    if (!Preferences.Volume.IsValidIndex(Index)) return;
    SelectMenuRow(Row);
    int32& Value = Preferences.Volume[Index];
    const int32 Previous = Value;
    Value = FMath::Clamp(Percent, 0, 100);
    if (Value == Previous) return;
    if (SaveBindings(Bindings)) ApplyAudio();
    else Value = Previous;
}

void APaddlePlayerController::SetVibration(int32 Percent)
{
    SelectMenuRow(VibrationRow);
    const int32 Previous = Preferences.Vibration;
    Preferences.Vibration = FMath::Clamp(Percent, 0, 100);
    if (Preferences.Vibration == Previous) return;
    if (!SaveBindings(Bindings))
    {
        Preferences.Vibration = Previous;
        return;
    }
    UPaddleRumble::SetMaster(Preferences.Vibration, true);
    UPaddleRumble::Sample(*this);
}

void APaddlePlayerController::SelectMenuRow(int32 Row)
{
    bLeaveFocused = false;
    if (Row != SelectedRow) MenuFeedback.Reset();
    SelectedRow = Row;
    if (bTestingStick && !IsStickRow()) EndStickTest();
    // Restore defaults and Back belong to whichever tab is open.
    if (Row < ControlCount || Row >= FirstPreference) MenuSection = SectionOf(Row);
}

void APaddlePlayerController::SelectMenuSection(int32 Section)
{
    bCapturingBinding = false;
    MenuFeedback.Reset();
    SelectMenuRow(SectionStart(FMath::Clamp(Section, 0, SectionCount - 1)));
}

void APaddlePlayerController::AdjustPreference(int32 Row, int32 Direction)
{
    SelectMenuRow(Row);
    MenuFeedback.Reset();
    if (Row >= MasterRow && Row < EndRow)
    {
        SetVolume(Row, Preferences.Volume[Row - MasterRow] + 5 * Direction);
        return;
    }
    if (Row == VibrationRow) return SetVibration(Preferences.Vibration + 5 * Direction);
    if (Row >= QualityRow && Row <= GrassRow)
    {
        const auto Active = GetActiveVisualStyle();
        const auto Next = [Direction](int32 Level) { return (Level+Direction+3)%3; };
        auto Choice = Preferences.GetGraphics(Active);
        const auto Detail = PaddleGraphics::Resolve(Choice,Active);
        if (Row == QualityRow) Choice.SelectPreset(static_cast<EPaddleGraphicsPreset>(Next(Choice.Preset)));
        if (Row == GrassRow && !Choice.SetGrass(Next(Detail.Grass),Active)) return;
        if (Row == EnvironmentRow) Choice.SetEnvironment(Next(Detail.Environment));
        SetGraphicsChoice(Active,Choice);
        return;
    }
    const FPaddlePreferences Previous = Preferences;
    if (Row == CameraPresetRow) Preferences.CycleCameraPreset(Direction);
    if (Row == ShakeRow) Preferences.bCameraShake = !Preferences.bCameraShake;
    if (Row == FieldOfViewRow) Preferences.FieldOfView += Direction;
    if (Row == DistanceRow) Preferences.Distance += Direction * 10;
    if (Row == HeightRow) Preferences.CameraHeight += Direction * 10;
    if (Row == AngleRow) Preferences.CameraAngle += Direction;
    if (Row == BallCamStiffnessRow) Preferences.BallCamStiffness += Direction * 5;
    if (Row == SwivelRow) Preferences.SwivelSpeed += Direction;
    if (Row == TransitionRow) Preferences.TransitionSpeed += Direction;
    if (Row == InvertRow) Preferences.bInvertSwivel = !Preferences.bInvertSwivel;
    if (Row == BallModeRow) Preferences.bHoldBallCam = !Preferences.bHoldBallCam;
    if (Row == PadBallModeRow) Preferences.bHoldPadBallCam = !Preferences.bHoldPadBallCam;
    if (Row == DemoRow) Preferences.DemoTime += Direction * 5;
    if (Row == PreviewRow) Preferences.PreviewTime += Direction * 5;
    if (Row == PreviewChangeRow) Preferences.PreviewChangeTime += Direction * 5;
    if (Row == DotRow) Preferences.bCenterDot = !Preferences.bCenterDot;
    if (Row == SteeringSensitivityRow) Preferences.SteeringSensitivity += Direction * 5;
    if (Row == AerialSensitivityRow) Preferences.AerialSensitivity += Direction * 5;
    if (Row == StickShapeRow)
    {
        constexpr int32 Count = int32(EPaddleStickShape::Count);
        Preferences.StickShape = EPaddleStickShape((int32(Preferences.StickShape) + Direction + Count) % Count);
    }
    if (Row == DeadZoneRow) Preferences.DeadZonePercent += Direction * 2;
    if (Row == DisplayModeRow)
    {
        Preferences.DisplayMode = (Preferences.DisplayMode + Direction + FPaddlePreferences::DisplayModeCount)
            % FPaddlePreferences::DisplayModeCount;
    }
    if (Row == ResolutionRow && !IsResolutionFixed())
    {
        const TArray<FIntPoint> Options = GetResolutionOptions();
        const int32 Current = FMath::Max(0, Options.IndexOfByKey(FIntPoint(Preferences.ResolutionX, Preferences.ResolutionY)));
        const FIntPoint Next = Options[(Current + Options.Num() + Direction) % Options.Num()];
        Preferences.ResolutionX = Next.X;
        Preferences.ResolutionY = Next.Y;
    }
    if (Row == RenderScaleRow)
    {
        Preferences.RenderScale = CycleRate(FPaddlePreferences::RenderScales, Preferences.RenderScale, Direction);
    }
    if (Row == GameFpsRow) Preferences.GameFPS = CycleRate(GameRates, Preferences.GameFPS, Direction);
    if (Row == VSyncRow) Preferences.bVSync = !Preferences.bVSync;
    if (Row == IdleFpsRow) Preferences.IdleFPS = CycleRate(IdleRates, Preferences.IdleFPS, Direction);
    if (Row == BoostMeterRow)
    {
        constexpr int32 Count = int32(EPaddleBoostMeter::Count);
        Preferences.BoostMeter = EPaddleBoostMeter((int32(Preferences.BoostMeter) + Direction + Count) % Count);
    }
    if (Row == BallCamIndicatorRow)
    {
        constexpr int32 Count = int32(EPaddleBallCamIndicator::Count);
        Preferences.BallCamIndicator = EPaddleBallCamIndicator((int32(Preferences.BallCamIndicator) + Direction + Count) % Count);
    }
    if (Row == FlipStatusRow) Preferences.bFlipStatus = !Preferences.bFlipStatus;
    if (Row == ResetNoticeRow) Preferences.bResetNotice = !Preferences.bResetNotice;
    if (Row == TeamBoostRow) Preferences.bTeamBoost = !Preferences.bTeamBoost;
    if (Row == TeamDirectionRow) Preferences.bTeamDirection = !Preferences.bTeamDirection;
    if (Row == TeamRespawnRow) Preferences.bTeamRespawn = !Preferences.bTeamRespawn;
    if (Row == KickoffRoleRow) Preferences.bKickoffRole = !Preferences.bKickoffRole;
    if (Row == ShowFpsRow) Preferences.bShowFPS = !Preferences.bShowFPS;
    Preferences.Clamp();
    MenuFeedback.Reset();
    if (!SaveBindings(Bindings))
    {
        Preferences = Previous;
    }
    else if (Row >= DisplayModeRow && Row < ShowFpsRow)
    {
        const bool bResize = Previous.DisplayMode != Preferences.DisplayMode
            || Previous.ResolutionX != Preferences.ResolutionX || Previous.ResolutionY != Preferences.ResolutionY;
        ApplyVideo(bResize);
        if (GetWorld()->WorldType != EWorldType::Game)
        {
            MenuFeedback = TEXT("Saved. Video settings apply in standalone play.");
        }
    }
    if (Row == ResolutionRow && IsResolutionFixed())
    {
        MenuFeedback = TEXT("Borderless always uses the desktop size.");
    }
}

void APaddlePlayerController::ActivateMenuRow(int32 Row)
{
    PlayMenuConfirm();
    SelectMenuRow(Row);
    bCapturingBinding = false;
    if (Row < ControlCount)
    {
        BeginBindingCapture();
    }
    else if (IsStickRow())
    {
        if (bTestingStick) EndStickTest();
        else bTestingStick = true;
    }
    else if (Row >= FirstPreference)
    {
        const bool bRestorePreset = Row == QualityRow && Preferences.GetGraphics(GetActiveVisualStyle()).IsCustom();
        AdjustPreference(Row, bRestorePreset ? 0 : 1);
    }
    else if (Row == ControlCount && MenuSection != ControlsTab)
    {
        // Each tab restores only its own rows.
        const FPaddlePreferences Previous = Preferences;
        const FPaddlePreferences Defaults;
        if (MenuSection == AudioTab) Preferences.Volume = Defaults.Volume;
        else if (MenuSection == CameraTab)
        {
            // The stick settings share this struct and belong to the Controller tab.
            FPaddleCameraSettings Camera;
            Camera.DeadZonePercent = Preferences.DeadZonePercent;
            Camera.SteeringSensitivity = Preferences.SteeringSensitivity;
            Camera.AerialSensitivity = Preferences.AerialSensitivity;
            Camera.StickShape = Preferences.StickShape;
            static_cast<FPaddleCameraSettings&>(Preferences) = Camera;
        }
        else if (MenuSection == ControllerTab)
        {
            Preferences.DeadZonePercent = FPaddleCameraSettings::FreshDeadZone;
            Preferences.SteeringSensitivity = Defaults.SteeringSensitivity;
            Preferences.AerialSensitivity = Defaults.AerialSensitivity;
            Preferences.StickShape = Defaults.StickShape;
            Preferences.Vibration = Defaults.Vibration;
        }
        else if (MenuSection == VideoTab)
        {
            Preferences.DisplayMode = Defaults.DisplayMode;
            Preferences.ResolutionX = Defaults.ResolutionX;
            Preferences.ResolutionY = Defaults.ResolutionY;
            Preferences.RenderScale = Defaults.RenderScale;
            Preferences.GameFPS = Defaults.GameFPS;
            Preferences.IdleFPS = Defaults.IdleFPS;
            Preferences.bVSync = Defaults.bVSync;
            Preferences.bShowFPS = Defaults.bShowFPS;
            // The chosen style and the other styles' graphics stay; the style on screen goes back to Quality.
            Preferences.GetGraphics(GetActiveVisualStyle()) = FPaddleGraphicsChoice();
        }
        else
        {
            Preferences.BoostMeter = Defaults.BoostMeter;
            Preferences.BallCamIndicator = Defaults.BallCamIndicator;
            Preferences.bFlipStatus = Defaults.bFlipStatus;
            Preferences.bResetNotice = Defaults.bResetNotice;
            Preferences.bTeamBoost = Defaults.bTeamBoost;
            Preferences.bTeamDirection = Defaults.bTeamDirection;
            Preferences.bTeamRespawn = Defaults.bTeamRespawn;
            Preferences.bKickoffRole = Defaults.bKickoffRole;
        }
        if (!SaveBindings(Bindings)) Preferences = Previous;
        else
        {
            if (MenuSection == AudioTab) ApplyAudio();
            if (MenuSection == ControllerTab && Preferences.Vibration != Previous.Vibration)
            {
                UPaddleRumble::SetMaster(Preferences.Vibration, true);
                UPaddleRumble::Sample(*this);
            }
            if (MenuSection == VideoTab)
            {
                ApplyVideo(Previous.DisplayMode != Preferences.DisplayMode
                    || Previous.ResolutionX != Preferences.ResolutionX || Previous.ResolutionY != Preferences.ResolutionY);
            }
            MenuFeedback = TEXT("Defaults restored");
        }
    }
    else if (Row == ControlCount)
    {
        if (!EditingGamepad()) return SaveKeyboard(DefaultKeyboard());
        if (SaveBindings(GetDefaultBindings()))
        {
            MenuFeedback = TEXT("Defaults restored");
        }
    }
    else
    {
        BackFromSettings();
    }
}

void APaddlePlayerController::ClearSelectedBinding()
{
    if (bCapturingBinding || SelectedRow >= ControlCount)
    {
        return;
    }

    if (!EditingGamepad()) return BindKeyboard(EKeys::Invalid);
    TArray<FKey> NewBindings = Bindings;
    NewBindings[GamepadSlot(SelectedRow)] = EKeys::Invalid;
    if (SaveBindings(MoveTemp(NewBindings)))
    {
        MenuFeedback = TEXT("Binding cleared");
    }
}

void APaddlePlayerController::HandleMenuInput(const FInputKeyEventArgs& Args)
{
    if (bCapturingBinding)
    {
        if (Args.Event == IE_Pressed && (Args.Key == EKeys::Escape || Args.Key == EKeys::BackSpace))
        {
            bCapturingBinding = false;
            MenuFeedback = TEXT("Binding unchanged");
            return;
        }
        if (HasGamepadConflict())
        {
            if (Args.Event != IE_Pressed) return;
            if (Args.Key == EKeys::Gamepad_FaceButton_Bottom || Args.Key == EKeys::Enter)
                ResolveGamepadConflict(EBindingChoice::Share);
            else if (Args.Key == EKeys::Gamepad_FaceButton_Left || Args.Key == EKeys::SpaceBar)
                ResolveGamepadConflict(EBindingChoice::Swap);
            else if (Args.Key == EKeys::Gamepad_FaceButton_Right)
                ResolveGamepadConflict(EBindingChoice::Cancel);
            return;
        }
        CaptureBinding(Args);
        return;
    }
    if (Args.Event != IE_Pressed) return;
    const FKey Key = Args.Key;
    if (bFreePlayPause)
    {
        const bool bUp = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
        const bool bDown = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
        const int32 Rows = PauseRows();
        const int32 FirstSwitch = InGuidedPractice() ? 3 : 4;
        if (bUp || bDown) PauseChoice = (PauseChoice + (bDown ? 1 : Rows-1)) % Rows;
        else if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) { if (PauseChoice < FirstSwitch) PauseChoice = FirstSwitch; }
        else if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) PauseChoice = 0;
        else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) ChoosePause(PauseChoice);
        else if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right)
        {
            if (OffersFirstMatch()) ShowHome();
            else ChoosePause(0);
        }
        return;
    }

    if (bTestingStick && (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right))
        return EndStickTest();
    const bool bUp = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
    const bool bDown = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
    // The top Leave button is a separate focus target, never a negative binding index.
    const int32 FirstRow = SectionStart(MenuSection);
    if (bLeaveFocused)
    {
        if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) return SwitchMode();
        if (bDown || bUp) return SelectMenuRow(bDown ? FirstRow : ControlCount + 1);
        if (Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Escape || Key == EKeys::BackSpace)
            return SelectMenuRow(FirstRow);
        if (Key != EKeys::Gamepad_LeftShoulder && Key != EKeys::Gamepad_RightShoulder && Key != EKeys::Tab) return;
    }
    if (!bHome && IsInDuel() && ((bUp && SelectedRow == FirstRow) || (bDown && SelectedRow == ControlCount + 1)))
    {
        bLeaveFocused = true;
        return;
    }
    if (bUp || bDown)
    {
        // Only wrap through this tab and the two shared footer actions. Grass is the last Video row.
        const int32 First = FirstRow;
        const int32 Count = SectionEnd(MenuSection) - First
            - (MenuSection == VideoTab && !PaddleGraphics::HasGrass(GetActiveVisualStyle()) ? 1 : 0);
        const int32 Local = SelectedRow >= First && SelectedRow < First + Count ? SelectedRow - First : Count + SelectedRow - ControlCount;
        const int32 Next = (Local + (bDown ? 1 : Count + 1)) % (Count + 2);
        SelectMenuRow(Next < Count ? First + Next : ControlCount + Next - Count);
    }
    else if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right)
    {
        const int32 Direction = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left ? -1 : 1;
        if (SelectedRow >= FirstPreference) AdjustPreference(SelectedRow, Direction);
        // On a binding row Left / Right moves between the Main and Backup slots. The shoulders change tabs.
        else if (SelectedRow < ControlCount) SelectBindingSlot(EditingGamepad(), Direction > 0);
        else SelectMenuSection((MenuSection + Direction + SectionCount) % SectionCount);
    }
    else if (MenuSection == ControlsTab && (Key == EKeys::SpaceBar || Key == EKeys::Gamepad_RightThumbstick))
    {
        SelectBindingSlot(EditingGamepad(), !EditingBackup());
    }
    else if (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder || Key == EKeys::Tab)
    {
        SelectMenuSection((MenuSection + (Key == EKeys::Gamepad_LeftShoulder ? SectionCount - 1 : 1)) % SectionCount);
    }
    else if (Key == EKeys::Delete || Key == EKeys::Gamepad_FaceButton_Top)
    {
        ClearSelectedBinding();
    }
    else if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right)
    {
        BackFromSettings();
    }
    else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
    {
        ActivateMenuRow(SelectedRow);
    }
}

void APaddlePlayerController::BeginBindingCapture()
{
    PendingConflict = EKeys::Invalid;
    bCapturingBinding = true;
    MenuFeedback.Reset();
    AxesAwaitingNeutral = DeflectedAxes;
}

void APaddlePlayerController::CaptureBinding(const FInputKeyEventArgs& Args)
{
    FKey Key = Args.Key;
    if (!EditingGamepad())
    {
        if (Args.Event == IE_Pressed && !Key.IsGamepadKey())
        {
            if (KeyboardKeyAllowed(Key)) BindKeyboard(Key);
            else MenuFeedback = TEXT("Reserved key. Choose another or press Esc.");
        }
        return;
    }
    if (!Key.IsGamepadKey())
    {
        return;
    }

    if (Args.Event == IE_Axis)
    {
        if (AxesAwaitingNeutral.Contains(Key) || FMath::Abs(Args.AmountDepressed) < CaptureThreshold)
        {
            return;
        }
        const FStickAxis* Stick = GetStickAxes().FindByPredicate([&Key](const FStickAxis& Axis)
        {
            return Key == Axis.Axis;
        });
        if (Stick)
        {
            Key = Args.AmountDepressed < 0.0f ? Stick->Negative : Stick->Positive;
        }
        else if (!Key.IsAxis1D() || Args.AmountDepressed < 0.0f)
        {
            return;
        }
    }
    // Capture stick and trigger aliases via their analog events.
    else if (Args.Event != IE_Pressed || FindStickDirection(Key) || GetTriggerAxis(Key) != Key)
    {
        return;
    }

    if (!IsBindableKey(Key))
    {
        return;
    }

    const int32 Slot = GamepadSlot(SelectedRow);
    const int32 OtherSlot = Bindings.Find(Key);
    if (OtherSlot != INDEX_NONE && Bindings[Slot] != Key)
    {
        PendingConflict = Key;
        FString Other = GetControlLabel(static_cast<EPaddleControl>(OtherSlot % ControlCount));
        if (OtherSlot >= ControlCount) Other += TEXT(" (alternate)");
        MenuFeedback = Bindings[Slot].IsValid()
            ? FString::Printf(TEXT("Share %s with %s, or swap to give %s to %s."),
                *GetBindingLabel(Key), *Other, *GetBindingLabel(Bindings[Slot]), *Other)
            : FString::Printf(TEXT("Share %s with %s, or swap to clear %s."), *GetBindingLabel(Key), *Other, *Other);
        return;
    }

    TArray<FKey> NewBindings = Bindings;
    NewBindings[Slot] = Key;
    if (SaveBindings(MoveTemp(NewBindings))) MenuFeedback = TEXT("Binding saved");
    bCapturingBinding = false;
}

void APaddlePlayerController::ResolveGamepadConflict(EBindingChoice Choice)
{
    if (!HasGamepadConflict()) return;
    bCapturingBinding = false;
    const int32 OtherSlot = Bindings.Find(PendingConflict);
    if (Choice == EBindingChoice::Cancel || OtherSlot == INDEX_NONE)
    {
        MenuFeedback = TEXT("Binding unchanged");
        return;
    }

    TArray<FKey> NewBindings = Bindings;
    // Swap only the action named in the prompt, even if several already share this input.
    if (Choice == EBindingChoice::Swap) NewBindings.Swap(OtherSlot, GamepadSlot(SelectedRow));
    else NewBindings[GamepadSlot(SelectedRow)] = PendingConflict;
    if (SaveBindings(MoveTemp(NewBindings)))
        MenuFeedback = Choice == EBindingChoice::Swap ? TEXT("Bindings swapped") : TEXT("Binding shared");
}

bool APaddlePlayerController::SaveBindings(TArray<FKey> NewBindings)
{
    if (!ensure(NewBindings.Num() == 2 * ControlCount)) return false;
    UPaddleControllerSave* Save = NewObject<UPaddleControllerSave>(this);
    Save->KeyboardBindings = KeyboardBindings;
    Save->Preferences = Preferences;
    // Preserve the original primary array for profiles shared with older builds.
    Save->Bindings.Append(NewBindings.GetData(), ControlCount);
    Save->AlternateBindings.Append(NewBindings.GetData() + ControlCount, ControlCount);
    if (!UGameplayStatics::SaveGameToSlot(Save, BindingsSlot, 0))
    {
        MenuFeedback = TEXT("Could not save your settings");
        return false;
    }
    Bindings = MoveTemp(NewBindings);
    return true;
}

void APaddlePlayerController::ApplyCarModel(int32 Index)
{
    ApplyLoadout(Index, BoostIndex);
}

void APaddlePlayerController::ApplyLoadout(int32 Index, int32 EffectIndex)
{
    if (EquippedIndex == Index && BoostIndex == EffectIndex) return;
    const bool bNewBody = Index != EquippedIndex;
    const bool bNewEffect = BoostIndex != EffectIndex;
    BoostIndex = EffectIndex;
    EquippedIndex = Index;
    if (IsLan())
    {
        // Keep replicated seat models intact. A boost-only change doesn't
        // change the seat ID, so UpdateLobby won't rebuild these skins.
        auto* State = GetWorld()->GetGameState<APaddleLanState>();
        auto* Active = PaddleLan::LocalStyle(GetWorld());
        if (bNewEffect && State && Active)
        {
            for (int32 I = 0; I < State->Lobby.Capacity(); ++I)
                if (State->Lobby.Occupied(I) && IsValid(State->Cars[I]) && State->Cars[I]->HasActorBegunPlay())
                    Active->SkinCar(*State->Cars[I], State->Lobby.Players[I].bOrange);
        }
        return;
    }
    // On startup the court can exist before the local controller loads its save.
    // Later spawns and court changes resolve this same choice in SkinCar.
    auto* Court = PaddleLan::LocalStyle(GetWorld());
    if (!Court) return;
    if (auto* Outdoor = Cast<APaddleOutdoorSample>(Court))
        Outdoor->SetWheelLayout(PaddleSkins::Equipped(GetWorld()).Layout);
    for (TActorIterator<APaddleCar> It(GetWorld()); It; ++It)
    {
        APaddleCar* Driver = *It;
        if (!Driver->HasActorBegunPlay()) continue;
        if (bNewBody) Driver->RefreshVehicle();
        Court->SkinCar(*Driver, Driver->IsOrange());
    }
}

void APaddlePlayerController::SetBoostTab(bool bBoost)
{
    if (!bGarage || bBoostTab == bBoost) return;
    if (bBoost) VehicleOrbit = Orbit;
    bBoostTab = bBoost;
    // Frame both jets from behind and keep the player's vehicle orbit for Back.
    Orbit = bBoost ? -107.f : VehicleOrbit;
    LastOrbit = FPlatformTime::Seconds();
    BuildParkedCar();
}

void APaddlePlayerController::BrowseGarage(int32 Direction)
{
    if (!bGarage) return;
    const int32 Count = bBoostTab ? PaddleBoost::Styles().Num() : PaddleSkins::Models().Num();
    int32& Index = bBoostTab ? PreviewBoostIndex : PreviewIndex;
    Index = (Index + Count + Direction) % Count;
    MenuFeedback.Reset();
    BuildParkedCar();
}

void APaddlePlayerController::OpenMatchGarage()
{
    if (bGarage || bHome || (!bLobbyOpen && !ResultsActive())) return;
    if (auto* State = GetWorld()->GetGameState<APaddleLanState>())
        ServerLobbyAction(EPaddleLobbyAction::BrowseCar, State->Lobby.Revision, {});
    bGarage = true;
    PreviewIndex = EquippedIndex;
    PreviewBoostIndex = BoostIndex;
    Orbit = OrbitStick = 0;
    LastOrbit = 0;
    GarageZoom = 1;
    MenuFeedback.Reset();
    BuildParkedCar();
    HomeCamera = GetWorld()->SpawnActor<ACameraActor>();
    HomeCamera->GetCameraComponent()->SetFieldOfView(67.f);
    HomeCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
    UpdateOrbit(0);
    SetViewTarget(HomeCamera);
    SetMenuVisible(true);
}

void APaddlePlayerController::CloseGarage()
{
    if (PreviewIndex != EquippedIndex || PreviewBoostIndex != BoostIndex)
    {
        const FName Previous = Preferences.CarModel;
        const FName PreviousBoost = Preferences.BoostEffect;
        if (PreviewIndex != EquippedIndex) Preferences.CarModel = PaddleSkins::Models()[PreviewIndex].Id;
        if (PreviewBoostIndex != BoostIndex || Preferences.BoostEffect.IsNone())
            Preferences.BoostEffect = PaddleBoost::Styles()[PreviewBoostIndex].Id;
        if (!SaveBindings(Bindings))
        {
            Preferences.CarModel = Previous;
            Preferences.BoostEffect = PreviousBoost;
            return;
        }
        ApplyLoadout(PreviewIndex, PreviewBoostIndex);
    }
    if (bBoostTab) SetBoostTab(false);
    bGarage = false;
    MenuFeedback.Reset();
    if (!bHome)
    {
        if (auto* State = GetWorld()->GetGameState<APaddleLanState>())
            ServerLobbyAction(EPaddleLobbyAction::EquipCar, State->Lobby.Revision,
                PaddleSkins::Models()[EquippedIndex].Id.ToString());
        if (GetPawn()) SetViewTarget(GetPawn());
        if (HomeCamera) HomeCamera->Destroy();
        if (ParkedCar) ParkedCar->Destroy();
        HomeCamera = nullptr;
        ParkedCar = nullptr;
        OrbitStick = 0;
        SetMenuVisible(bLobbyOpen);
    }
}

void APaddlePlayerController::ShowHome()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || bHome || !GetPawn() || (!GetWorld()->IsPaused() && !SetPause(true))) return;
    Replay.Reset();
    Cinema.Reset();
    const auto Drill = Game->Challenges.Active;
    Game->ReturnToTraining();
    RestoreOwnCourt();
    bFirstDrive = bRookieMatch = false;
    if (auto* Fade = Game->GetSightFade()) Fade->Restore();
    bHome = true;
    PendingExit = EExit::None;
    bControlsMenuOpen = bCapturingBinding = bFreePlayPause = false;
    // Keep the card for the next launch, whatever the player does first. Their first match would otherwise leave a
    // Career save that looks like an existing player.
    if (Preferences.bStartCard && !UGameplayStatics::DoesSaveGameExist(BindingsSlot, 0)) SaveBindings(Bindings);
    // The main page can show the active profile immediately after dismissing
    // the first-drive card. Never hit the disk from a paint or pointer event.
    GetCareer();
    MenuFeedback.Reset();
    bChallengeMenu = bOnlineMenu = false;
    if (auto* Memory = GetGameInstance() ? GetGameInstance()->GetSubsystem<UPaddleHomeMemory>() : nullptr;
        Memory && Memory->Row != INDEX_NONE)
    {
        HighlightHome(Memory->Row);
        Memory->Row = INDEX_NONE;
    }
    // Return to the row that started the session. The first launch, and a card that has gone, start at the top.
    if (!PageRows(HomePage).Contains(HomeChoice)) OpenHomePage(EHomePage::Main);
    if (Drill != EPaddleDrill::None)
    {
        bChallengeMenu = true;
        HomeChoice = int32(Drill);
    }
    MatchCode.Reset();
    const auto* Online = UPaddleOnline::Get(GetWorld());
    const auto* Driver = GetPawn<APaddleCar>();
    bOnlineMenu = !bChallengeMenu && !(Driver && Driver->IsBikePrototype()) && Online && !Online->Feedback().IsEmpty();
    bLanRecovery = bOnlineMenu && Online->IsLanRecovery();
    if (bOnlineMenu)
    {
        MatchCode = Online->PreviousCode();
        HomeChoice = Online->IsBusy() ? HomeRows() - 1 : MatchCode.IsEmpty() ? 0 : 1;
    }
    Orbit = OrbitStick = 0;
    GarageZoom = 0;
    Settle = 1;
    bOldCameraPaused = GetWorld()->bIsCameraMoveableWhenPaused;
    GetWorld()->bIsCameraMoveableWhenPaused = true;
    bShouldPerformFullTickWhenPaused = true;
    Super::FlushPressedKeys();
    GetPawn()->SetActorHiddenInGame(true);
    if (Game->GetBall()) Game->GetBall()->SetActorHiddenInGame(true);
    BuildParkedCar();
    HomeCamera = GetWorld()->SpawnActor<ACameraActor>();
    HomeCamera->GetCameraComponent()->SetFieldOfView(67.f);
    HomeCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
    UpdateOrbit(0);
    SetViewTarget(HomeCamera);
    StartMenuAudio();
    Ambience->Inputs->Home.Store(true);
    SetMenuVisible(true);
    RefreshFrameLimit();
    FinishChampionshipMatch();
}

APaddlePlayerController::FHomeRows APaddlePlayerController::PageRows(EHomePage Page) const
{
    switch (Page)
    {
    case EHomePage::Play: return {ChampionshipRow, BotsRow, OnlineRow, ArcadeRow, BackRow, MapRow};
    case EHomePage::Bots: return {DuelRow, DoublesRow, BotLevelRow, BackRow, MapRow};
    // These rows choose the map themselves, so the court card stays away.
    case EHomePage::Arcade: return {RaisedGoalsRow, SplitGoalsRow, ReshuffleRow, BotLevelRow, BackRow};
    case EHomePage::Practice: return {FreePlayRow, TutorialRow, ChallengesRow, BackRow, MapRow};
    default: break;
    }
    FHomeRows Rows;
    if (Preferences.bStartCard) Rows = {StartCardRow, DismissCardRow};
    Rows.Append({PlayRow, PracticeRow, GarageRow, CareerRow, SettingsRow, QuitRow, MapRow});
    return Rows;
}

APaddlePlayerController::FHomeRows APaddlePlayerController::HomeItems() const
{
    if (!bGarage && !bChallengeMenu && !IsConfirmingLeave() && !bOnlineMenu) return PageRows(HomePage);
    const int32 Count = bChallengeMenu ? ChallengeBackRow + 1 : bGarage ? 1 : IsConfirmingLeave() || bLanRecovery ? 2 : 3;
    FHomeRows Rows;
    for (int32 I = 0; I < Count; ++I) Rows.Add(I);
    return Rows;
}

void APaddlePlayerController::OpenHomePage(EHomePage Page)
{
    HomePage = Page;
    HomeChoice = PageRows(Page)[0];
    MenuFeedback.Reset();
}

void APaddlePlayerController::RememberHome(int32 Row)
{
    if (auto* Memory = GetGameInstance() ? GetGameInstance()->GetSubsystem<UPaddleHomeMemory>() : nullptr) Memory->Row = Row;
}

void APaddlePlayerController::StartArcadeMatch(EPaddleMap Map)
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || !Game->GetArena() || !Game->GetStyle()) return;
    if (GetSelectedMap() != Map)
    {
        const FHomeCourt Own{GetSelectedMap(), Game->GetArena()->GetLayoutSeed(), GetParkSettings()};
        if (!Game->SetCourt(Map, Map == EPaddleMap::Reshuffle ? FMath::Rand() : 0, Own.Park,
            Game->GetStyle()->GetStyle(), Game->GetStyle()->GetDetail()))
        {
            MenuFeedback = TEXT("Could not load this court. Try another map.");
            return;
        }
        OwnCourt = Own;
    }
    LeaveHome(true);
}

void APaddlePlayerController::RestoreOwnCourt()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!OwnCourt || !Game || !Game->GetStyle() || !Game->SetCourt(OwnCourt->Map, OwnCourt->Seed, OwnCourt->Park,
        Game->GetStyle()->GetStyle(), Game->GetStyle()->GetDetail())) return;
    OwnCourt.Reset();
    // Place the car and the ball for the court they are back on.
    Game->ReturnToTraining();
}

void APaddlePlayerController::SeatBots()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (bSeatedBots || !Game || !State || !State->Lobby.Human(0) || !GetWorld()->URL.HasOption(TEXT("SeatBots"))) return;
    bSeatedBots = true;
    // The same actions the host's own buttons send, so the lobby stays free to change everything.
    const auto Act = [&](EPaddleLobbyAction Action, int32 Option) { Game->LobbyAction(this, Action, State->Lobby.Revision, {}, Option); };
    Act(EPaddleLobbyAction::Format, 1);
    Act(EPaddleLobbyAction::Difficulty, int32(Preferences.BotLevel));
    Act(EPaddleLobbyAction::Map, int32(Preferences.OfflineMap));
    for (const bool bOrange : {false, true, true}) Act(EPaddleLobbyAction::AddBot, bOrange);
}

void APaddlePlayerController::StartMenuAudio()
{
    if (!Ambience)
    {
        Ambience = NewObject<UPaddleAudio>(this);
        AddInstanceComponent(Ambience);
        Ambience->Inputs->Menu.Store(true);
        Ambience->bIsUISound = true;
        Ambience->RegisterComponent();
    }
    Ambience->Inputs->SetLevels(Preferences.Volume);
    if (!Ambience->IsPlaying()) Ambience->Start();
}

void APaddlePlayerController::PlayMenuConfirm()
{
    StartMenuAudio();
    Ambience->Inputs->Confirm.Store(true);
}

void APaddlePlayerController::OrbitBy(float Degrees)
{
    if ((!bHome && !bGarage) || bControlsMenuOpen || BlendRemaining > 0) return;
    LastOrbit = FPlatformTime::Seconds();
    Orbit = FRotator::NormalizeAxis(Orbit + Degrees);
}

void APaddlePlayerController::UpdateOrbit(float Delta)
{
    if (!ParkedCar || !HomeCamera) return;
    if (!bControlsMenuOpen)
    {
        if (FMath::Abs(OrbitStick) > 0.18f) OrbitBy(OrbitStick * Delta * 95);
        else if (!bBoostTab && FPlatformTime::Seconds() - LastOrbit > 3.)
            Orbit = bGarage ? FRotator::NormalizeAxis(Orbit - 13.f * Delta) : FMath::FInterpTo(Orbit, 0.f, Delta, 2.8f);
    }
    GarageZoom = FMath::FInterpTo(GarageZoom, bGarage ? 1.f : 0.f, Delta, 7.f);
    Settle = FMath::FInterpTo(Settle, 0.f, Delta, 4.f);
    if (auto* Outdoor = Cast<APaddleOutdoorSample>(PaddleLan::LocalStyle(GetWorld())); Outdoor && bHome)
        Outdoor->RevealLamps(1 - Settle);
    const float Yaw = 25 + Orbit + 5 * Settle;
    // Allow room for the longer rear overhang as the car turns broadside.
    const double Broadside = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Yaw - ParkedCar->GetActorRotation().Yaw)));
    if (IsBoostTab())
    {
        const FVector Centre = ParkedCar->GetActorLocation() - 75. * ParkedCar->GetActorForwardVector();
        const FVector Eye = Centre + FVector::UpVector * 101. - FRotator(0,Yaw,0).Vector() * (328. + 55.*Broadside);
        HomeCamera->SetActorLocationAndRotation(Eye, FRotator(-16, Yaw - 11.5, 0));
        UpdateBoostPreview(Delta);
        return;
    }
    const double Distance = 335 + 55 * Settle + GarageZoom * (35 * Broadside - 29);
    const FVector Eye = ParkedCar->GetActorLocation() + APaddleCar::VisualScale *
        (FVector(0, 0, 46 + 18 * Settle + 8 * GarageZoom) -
            FRotator(0, Yaw, 0).Vector() * Distance);
    HomeCamera->SetActorLocationAndRotation(Eye, FRotator(-4 - Settle - 6 * GarageZoom, Yaw - 11.5, 0));
}

void APaddlePlayerController::LeaveHome(bool bDuel)
{
    bEnterDuel = bDuel;
    BlendRemaining = 0.4f;
    Ambience->Inputs->Home.Store(false);
    if (auto* Outdoor = Cast<APaddleOutdoorSample>(GetWorld()->GetAuthGameMode<APaddleGameMode>()->GetStyle()))
        Outdoor->RevealLamps(1);
    SetMenuVisible(false);
    GetPawn()->SetActorHiddenInGame(false);
    if (auto* Ball = GetWorld()->GetAuthGameMode<APaddleGameMode>()->GetBall()) Ball->SetActorHiddenInGame(false);
    SetViewTargetWithBlend(GetPawn(), BlendRemaining, VTBlend_Cubic, 0, true);
}

void APaddlePlayerController::FinishEntry()
{
    BlendRemaining = 0;
    bHome = false;
    SetViewTarget(GetPawn());
    HomeCamera->Destroy();
    HomeCamera = nullptr;
    if (ParkedCar) ParkedCar->Destroy();
    ParkedCar = nullptr;
    bShouldPerformFullTickWhenPaused = false;
    GetWorld()->bIsCameraMoveableWhenPaused = bOldCameraPaused;
    Super::FlushPressedKeys();
    AxesAwaitingNeutral = DeflectedAxes;
    if (bEnterDuel) StartBotMatch();
    SetPause(false);
    RefreshFrameLimit();
}

bool APaddlePlayerController::IsPrivateMatch() const
{
    const auto* Online = UPaddleOnline::Get(GetWorld());
    return Online && Online->IsPrivate();
}

void APaddlePlayerController::ClientRemovedFromLobby_Implementation()
{
    if (!HasAuthority())
        if (auto* Online = UPaddleOnline::Get(GetWorld())) Online->RemovedFromLobby();
}

void APaddlePlayerController::ClientEndConnection_Implementation(bool bHostClosed)
{
    if (HasAuthority()) return;
    if (auto* Online = UPaddleOnline::Get(GetWorld()))
    {
        if (bHostClosed) return Online->HostClosed();
        if (!Online->IsClosing()) return;
        Online->Leave();
        UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
    }
}

void APaddlePlayerController::ServerGuestLeaving_Implementation()
{
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->GuestLeaving(this);
    ClientEndConnection(false);
}

void APaddlePlayerController::LeaveNetworkMatch()
{
    // Give the guest a clean exit before the host tears down the room.
    auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (!HasAuthority() && Lan)
    {
        // Keep the connection alive until the host acknowledges the voluntary
        // departure. Otherwise travel can discard the RPC in the lag queue.
        if (auto* Online = UPaddleOnline::Get(GetWorld()))
        {
            if (Online->IsClosing()) return;
            Online->WaitForGuestExit();
            ServerGuestLeaving();
            if (auto* Link = GetNetConnection()) Link->FlushNet();
            return;
        }
    }
    if (HasAuthority() && Lan && Lan->Lobby.Humans() > 1)
    {
        if (auto* Online = UPaddleOnline::Get(GetWorld()))
        {
            if (Online->IsClosing()) return;
            Online->WaitForGuestExit();
            for (int32 I = 1; I < Lan->Lobby.Capacity(); ++I)
            {
                if (!IsValid(Lan->Cars[I])) continue;
                if (auto* Guest = Cast<APaddlePlayerController>(Lan->Cars[I]->GetController()))
                {
                    Guest->ClientEndConnection(true);
                    if (auto* Link = Guest->GetNetConnection()) Link->FlushNet();
                }
            }
            return;
        }
    }
    if (auto* Online = UPaddleOnline::Get(GetWorld())) Online->Leave();
    UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
}

void APaddlePlayerController::PasteMatchCode()
{
    auto* Service = UPaddleOnline::Get(GetWorld());
    if (!bOnlineMenu || bLanRecovery || !Service || Service->IsBusy()) return;
    FString Text;
    FPlatformApplicationMisc::ClipboardPaste(Text);
    MatchCode = UPaddleOnline::Normalize(Text);
    HomeChoice = 1;
    Service->ClearFeedback();
}

void APaddlePlayerController::RequestHome()
{
    if (!bHome && !bCapturingBinding) RequestExit(EExit::Home);
}

void APaddlePlayerController::RequestExit(EExit Destination)
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (auto* Lan = GetWorld()->GetGameState<APaddleLanState>())
    {
        if (Lan->Score.Phase == EDuelPhase::Finished || Lan->Score.Phase == EDuelPhase::Training)
            LeaveNetworkMatch();
        else
        {
            PendingExit = EExit::Home;
            LeaveChoice = 0;
            SetMenuVisible(true);
        }
        return;
    }
    if (!Game) return;
    // Every way out of a championship match leads back to the season.
    if (ChampionshipRival()) Destination = EExit::Home;
    if (Game->IsDuel() && Game->GetPhase() != EDuelPhase::Finished)
    {
        PendingExit = Destination;
        LeaveChoice = 0;
        SetMenuVisible(true);
    }
    else if (Destination == EExit::Home) ShowHome();
    else
    {
        Game->ReturnToTraining();
        ToggleControlsMenu();
    }
}

bool APaddlePlayerController::ShowParkSettings() const
{
    if (bLobbyOpen)
        if (const auto* State = GetWorld()->GetGameState<APaddleLanState>(); State && (State->Lobby.bResuming || State->Lobby.bAdvancing)) return false;
    return !bGarage && !IsConfirmingLeave() && (bLobbyOpen || bPickingCourt) && GetSelectedMap() == EPaddleMap::Reshuffle;
}

FPaddleParkSettings APaddlePlayerController::GetParkSettings() const
{
    if (const auto* State = GetWorld()->GetGameState<APaddleLanState>()) return State->Lobby.Park;
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return Game && Game->GetArena() ? Game->GetArena()->GetParkSettings() : FPaddleParkSettings{};
}

void APaddlePlayerController::SetParkStep(int32 Row, int32 Step)
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || Game->IsDuel() || !ShowParkSettings() || Row < 0 || Row >= FPaddleParkSettings::Rows) return;
    auto Settings = GetParkSettings();
    if (Row != 2 && Settings.Randomness == 100) return;
    Settings.SetStep(Row, Step);
    if (Settings == GetParkSettings()) return;
    if (Settings.Randomness == 100 && ParkSelection() >= 0)
    {
        // Skip the two disabled manual rows even when switching from keys to mouse.
        if (bLobbyOpen) LobbyChoice = PaddleLobbyUI::Count + 2;
        else CourtChoice = PaddlePicker::Park + 2;
    }
    if (bLobbyOpen)
    {
        if (auto* State = GetWorld()->GetGameState<APaddleLanState>())
        {
            State->Lobby.Park = Settings;
            State->Lobby.ResetReady();
            State->ForceNetUpdate();
        }
    }
    else if (GetWorld()->IsPaused())
    {
        Game->SetParkSettings(Settings);
        ReleaseMenuPreview();
    }
}

int32 APaddlePlayerController::ParkSelection() const
{
    return bLobbyOpen ? LobbyChoice - PaddleLobbyUI::Count : CourtChoice - PaddlePicker::Park;
}

bool APaddlePlayerController::HandleParkInput(FKey Key, int32& Choice, int32 First)
{
    if (!ShowParkSettings() || !HasAuthority()) return false;
    const int32 ReshuffleMap = int32(EPaddleMap::Reshuffle);
    const int32 ExitRow = bLobbyOpen ? 0 : ReshuffleMap;
    if (Choice >= First && (Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Escape || Key == EKeys::BackSpace))
    {
        Choice = ExitRow;
        return true;
    }
    const bool bDown = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
    const int32 Start = First + (GetParkSettings().Randomness == 100 ? 2 : 0);
    if (Key == EKeys::Tab || Key == EKeys::Gamepad_FaceButton_Top)
    {
        Choice = Choice >= First ? ExitRow : Start;
        return true;
    }
    if (Choice < First)
    {
        if (bLobbyOpen || !bDown || Choice != ReshuffleMap) return false;
        Choice = Start;
        return true;
    }
    const int32 Row = Choice - First;
    if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) SetParkStep(Row, GetParkSettings().Step(Row) - 1);
    else if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) SetParkStep(Row, GetParkSettings().Step(Row) + 1);
    else if (bDown)
    {
        if (Row + 1 < FPaddleParkSettings::Rows) ++Choice;
        else Choice = bLobbyOpen ? 0 : PaddlePicker::Scenery + int32(GetActiveVisualStyle());
    }
    else if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up)
        Choice = Choice > Start ? Choice - 1 : bLobbyOpen ? int32(PaddleLobbyUI::Map) : ReshuffleMap;
    else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) Choice = ExitRow;
    else return false;
    return true;
}

EPaddleMap APaddlePlayerController::GetSelectedMap() const
{
    if (const auto* State = GetWorld()->GetGameState<APaddleLanState>()) return State->Lobby.Map;
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return Game && Game->GetArena() ? Game->GetArena()->GetMap() : EPaddleMap::Standard;
}

void APaddlePlayerController::HighlightHome(int32 Choice)
{
    if (IsConfirmingLeave()) LeaveChoice = FMath::Clamp(Choice, 0, 1);
    else if (bGarage) return;
    else if (bChallengeMenu || bOnlineMenu) HomeChoice = FMath::Clamp(Choice, 0, HomeRows() - 1);
    else if (Choice != HomeChoice || !PageRows(HomePage).Contains(Choice))
    {
        if (!PageRows(HomePage).Contains(Choice))
        {
            int32 Page = 0;
            while (Page < int32(EHomePage::Count) && !PageRows(EHomePage(Page)).Contains(Choice)) ++Page;
            if (Page == int32(EHomePage::Count)) return;
            HomePage = EHomePage(Page);
        }
        HomeChoice = Choice;
        MenuFeedback.Reset();
    }
}

void APaddlePlayerController::CycleBotLevel(int32 Direction)
{
    if (!OnHomePage() || bPickingCourt || CareerMenu || bControlsMenuOpen || BlendRemaining > 0) return;
    constexpr int32 Count = int32(EPaddleBotLevel::Count);
    const auto Before = Preferences.BotLevel;
    Preferences.BotLevel = EPaddleBotLevel((int32(Before) + Count + Direction) % Count);
    MenuFeedback.Reset();
    if (SaveBindings(Bindings)) PlayMenuConfirm();
    else Preferences.BotLevel = Before;
}

void APaddlePlayerController::ChooseHome(int32 Choice)
{
    if (IsConfirmingLeave())
    {
        PlayMenuConfirm();
        const EExit Destination = PendingExit;
        PendingExit = EExit::None;
        if (Choice != 1) SetMenuVisible(true);
        else if (Destination == EExit::Quit) ChooseHome(QuitRow);
        else if (IsLan())
        {
            // Acknowledgement and level travel can take another frame. Remove
            // the confirmation before it can draw as a different kind of menu.
            SetMenuVisible(false);
            LeaveNetworkMatch();
        }
        else if (Destination == EExit::Home) ShowHome();
        else
        {
            GetWorld()->GetAuthGameMode<APaddleGameMode>()->ReturnToTraining();
            ToggleControlsMenu();
        }
        return;
    }
    if ((!bHome && !bGarage) || BlendRemaining > 0 || bControlsMenuOpen) return;
    PlayMenuConfirm();
    HighlightHome(Choice);
    if (bGarage) return CloseGarage();
    if (bOnlineMenu)
    {
        auto* Online = UPaddleOnline::Get(GetWorld());
        if (!Online) return;
        if (bLanRecovery && Choice == 0) return Online->RetryLan();
        if (Choice == 2 || bLanRecovery)
        {
            if (Online->IsPrivate() || (bLanRecovery && Online->IsBusy())) return LeaveNetworkMatch();
            Online->Leave();
            bOnlineMenu = bLanRecovery = false;
            HighlightHome(OnlineRow);
            MatchCode.Reset();
        }
        else
        {
            RememberHome(OnlineRow);
            Online->Start(Choice == 0, MatchCode);
        }
        return;
    }
    if (bChallengeMenu)
    {
        if (Choice == ChallengeBackRow)
        {
            bChallengeMenu = false;
            HighlightHome(ChallengesRow);
        }
        else if (Choice >= 0 && Choice < int32(EPaddleDrill::None) &&
            GetWorld()->GetAuthGameMode<APaddleGameMode>()->StartGuidedPractice(EPaddleDrill(Choice)))
        {
            bChallengeMenu = false;
            LeaveHome(false);
        }
        return;
    }
    if (Choice == PlayRow) OpenHomePage(EHomePage::Play);
    else if (Choice == PracticeRow) OpenHomePage(EHomePage::Practice);
    else if (Choice == ChampionshipRow) ShowChampionship();
    else if (Choice == BotsRow) OpenHomePage(EHomePage::Bots);
    else if (Choice == ArcadeRow) OpenHomePage(EHomePage::Arcade);
    // Back focuses the row that opened this page.
    else if (Choice == BackRow) HighlightHome(HomePage == EHomePage::Bots ? BotsRow : HomePage == EHomePage::Arcade ? ArcadeRow :
        HomePage == EHomePage::Practice ? PracticeRow : PlayRow);
    else if (Choice == BotLevelRow) CycleBotLevel(1);
    else if (Choice == RaisedGoalsRow) StartArcadeMatch(EPaddleMap::RaisedGoals);
    else if (Choice == SplitGoalsRow) StartArcadeMatch(EPaddleMap::SplitGoals);
    else if (Choice == ReshuffleRow) StartArcadeMatch(EPaddleMap::Reshuffle);
    else if (Choice == DoublesRow)
    {
        // The lobby and match rules of PlayTeams.cmd, still without opening a connection.
        RememberHome(DoublesRow);
        UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true, TEXT("TeamPractice?SeatBots"));
    }
    else if (Choice == DismissCardRow)
    {
        RetireStartCard();
        OpenHomePage(EHomePage::Main);
    }
    else if (Choice == ChallengesRow)
    {
        auto& Drills = GetWorld()->GetAuthGameMode<APaddleGameMode>()->Challenges;
        Drills.LoadRecords(TEXT("PaddleTraining"));
        bChallengeMenu = true;
        HomeChoice = 0;
    }
    else if (Choice == FreePlayRow || Choice == DuelRow) LeaveHome(Choice == DuelRow);
    else if (Choice == TutorialRow || Choice == StartCardRow)
    {
        if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>(); Game && Game->StartGuidedPractice())
        {
            bFirstDrive = Choice == StartCardRow;
            LeaveHome(false);
        }
    }
    else if (Choice == MapRow)
    {
        OpenCourtPicker();
    }
    else if (Choice == SettingsRow) ToggleControlsMenu();
    else if (Choice == OnlineRow)
    {
        if (auto* Driver = GetPawn<APaddleCar>(); Driver && Driver->IsBikePrototype()) return Driver->ToggleBikeOverlay();
        bOnlineMenu = true;
        HomeChoice = 0;
    }
    else if (Choice == GarageRow)
    {
        if (auto* Driver = GetPawn<APaddleCar>(); Driver && Driver->IsBikePrototype()) return Driver->ToggleBikeAcceleration();
        bGarage = true;
        PreviewIndex = EquippedIndex;
        PreviewBoostIndex = BoostIndex;
        LastOrbit = 0;
        MenuFeedback.Reset();
    }
    else if (Choice == CareerRow)
    {
        CareerMenu = SNew(SPaddleCareer).Player(this);
        SetMenuVisible(true);
    }
    else if (Choice == QuitRow)
    {
#if WITH_EDITOR
        if (GetWorld()->WorldType == EWorldType::PIE)
        {
            // Let the editor queue the end of this play session after the current input event.
            if (auto* Viewport = GetWorld()->GetGameViewport())
                Viewport->OnCloseRequested().Broadcast(Viewport->Viewport);
            return;
        }
#endif
        UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
    }
}

void APaddlePlayerController::CloseCareer()
{
    CareerMenu.Reset();
    SetMenuVisible(bHome);
}

void APaddlePlayerController::HandleHomeInput(const FInputKeyEventArgs& Args)
{
    FKey Key = Args.Key;
    if (auto Menu = ChampionshipMenu)
    {
        if (Args.Event == IE_Pressed) Menu->Key(Key);
        return;
    }
    if (auto Menu = CareerMenu)
    {
        if (Args.Event == IE_Pressed) Menu->Key(Key);
        return;
    }
    if (Args.Event == IE_Axis)
    {
        if (Key == EKeys::Gamepad_RightX && (bHome || bGarage)) OrbitStick = Args.AmountDepressed;
        return;
    }
    else if (Args.Event != IE_Pressed) return;
    if (bGarage)
    {
        if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right)
            return CloseGarage();
        if (Key == EKeys::Tab || Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder)
            return SetBoostTab(!bBoostTab);
        if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) return BrowseGarage(-1);
        if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) return BrowseGarage(1);
    }
    if (bOnlineMenu)
    {
        if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) return ChooseHome(2);
        auto* Service = UPaddleOnline::Get(GetWorld());
        if (Key == EKeys::Gamepad_FaceButton_Left) return PasteMatchCode();
        FString Glyph = Key.GetDisplayName().ToString();
        if (!bLanRecovery && Service && !Service->IsBusy() && (Key == EKeys::BackSpace || (Glyph.Len() == 1 && FChar::IsHexDigit(Glyph[0]))))
        {
            Service->ClearFeedback();
            HomeChoice = 1;
            if (Key == EKeys::BackSpace) MatchCode.LeftChopInline(MatchCode.IsEmpty() ? 0 : 1);
            else if (MatchCode.Len() < 20) MatchCode += Glyph.ToUpper();
            return;
        }
    }
    if (bChallengeMenu && (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right))
        return ChooseHome(ChallengeBackRow);
    const auto Items = HomeItems();
    const int32 Count = Items.Num();
    const int32 At = FMath::Max(0, Items.Find(GetHomeChoice()));
    if (OnHomePage())
    {
        if (HomePage == EHomePage::Main && !Preferences.bStartCard)
        {
            if (Key == EKeys::F || Key == EKeys::Gamepad_LeftShoulder) return ChooseHome(FreePlayRow);
            if (Key == EKeys::One || Key == EKeys::Gamepad_RightShoulder) return ChooseHome(DuelRow);
        }
        if (HomePage != EHomePage::Main && (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right))
            return ChooseHome(BackRow);
        const bool bLeft = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left;
        const bool bRight = Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right;
        // Any row of a bot page changes the level, so it can be set with the match already highlighted.
        if ((bLeft || bRight) && Items.Contains(BotLevelRow)) return CycleBotLevel(bRight ? 1 : -1);
        if (bRight && HomeChoice == StartCardRow) return HighlightHome(DismissCardRow);
        if (bLeft && HomeChoice == DismissCardRow) return HighlightHome(StartCardRow);
    }
    if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down ||
        (IsConfirmingLeave() && (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right)))
        HighlightHome(Items[(At + 1) % Count]);
    else if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up ||
        (IsConfirmingLeave() && (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left)))
        HighlightHome(Items[(At + Count - 1) % Count]);
    else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) ChooseHome(GetHomeChoice());
    else if (IsConfirmingLeave() && (Key == EKeys::Escape || Key == EKeys::BackSpace ||
        Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)) ChooseHome(0);
    // The controller's menu button opens Settings from any page and leaves the focus where it was.
    else if (OnHomePage() && Key == EKeys::Gamepad_Special_Right)
    {
        PlayMenuConfirm();
        ToggleControlsMenu();
    }
    else if (!bGarage && !bOnlineMenu && bHome && Key == EKeys::Escape)
    {
        PendingExit = EExit::Quit;
        LeaveChoice = 0;
        SetMenuVisible(true);
    }
}

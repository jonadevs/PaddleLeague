#include "PaddlePlayerController.h"

#include "Engine/Engine.h"
#include "RHI.h"
#include "Scalability.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleSightFade.h"
#include "PaddleBall.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "SPaddleControlsMenu.h"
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
        return Defaults;
    }

    struct FStickAxis
    {
        FKey Axis;
        FKey Negative;
        FKey Positive;
    };

    const TArray<FStickAxis>& GetStickAxes()
    {
        static const TArray<FStickAxis> Axes = {
            {EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right},
            {EKeys::Gamepad_LeftY, EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Up},
            {EKeys::Gamepad_RightX, EKeys::Gamepad_RightStick_Left, EKeys::Gamepad_RightStick_Right},
            {EKeys::Gamepad_RightY, EKeys::Gamepad_RightStick_Down, EKeys::Gamepad_RightStick_Up}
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

        TSet<FKey> Seen;
        for (const FKey& Key : Bindings)
        {
            if (Key == EKeys::Invalid)
            {
                continue;
            }
            if (!IsBindableKey(Key) || Seen.Contains(Key))
            {
                return false;
            }
            Seen.Add(Key);
        }
        return true;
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

void FPaddlePreferences::Clamp()
{
    Distance = FMath::Clamp(Distance, 460, 810);
    FieldOfView = FMath::Clamp(FieldOfView, 74, 110);
    DeadZonePercent = FMath::Clamp(DeadZonePercent, 0, 40);
    BallCamStiffness = FMath::Clamp(BallCamStiffness, 0, 100);
    if (!MakeArrayView(GameRates).Contains(GameFPS)) GameFPS = FPaddlePreferences{}.GameFPS;
    if (!MakeArrayView(IdleRates).Contains(IdleFPS)) IdleFPS = FPaddlePreferences{}.IdleFPS;
    DisplayMode = FMath::Clamp(DisplayMode, 0, DisplayModeCount - 1);
    if (!MakeArrayView(RenderScales).Contains(RenderScale)) RenderScale = FPaddlePreferences{}.RenderScale;
    // A resolution needs both sides. The controller checks it against the monitor's modes.
    if (ResolutionX <= 0 || ResolutionY <= 0) ResolutionX = ResolutionY = 0;
    if (VisualStyle < 0 || VisualStyle >= PaddleGraphics::StyleCount) VisualStyle = NoStyleChosen;
    // Saves from before graphics settings have no entries, and a damaged one may have too few or too many.
    // Missing styles start at Quality; the styles that were saved keep their choice.
    Graphics.SetNum(PaddleGraphics::StyleCount);
    for (int32 Index = 0; Index < PaddleGraphics::StyleCount; ++Index)
    {
        Graphics[Index].Clamp(static_cast<EPaddleVisualStyle>(Index));
    }
}

// FPaddlePreferences::Graphics starts with one Quality entry per style; add one there when a style is added.
static_assert(PaddleGraphics::StyleCount == 3, "Update the default Graphics entries in FPaddlePreferences");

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
    GEngine->SetMaxFPS(Preferences.FrameLimit(Refresh, bControlsMenuOpen, bFocused));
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
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const APaddleCourtStyle* Style = Game ? Game->GetStyle() : nullptr;
    return Style ? Style->GetStyle() : APaddleGameMode::DefaultVisualStyle;
}

void APaddlePlayerController::ApplyGraphics()
{
    const EPaddleVisualStyle Active = GetActiveVisualStyle();
    const FPaddleGraphicsChoice& Choice = Preferences.GetGraphics(Active);
    APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (APaddleCourtStyle* Style = Game ? Game->GetStyle() : nullptr)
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
    // One line each: the Video tab has little room under its seven rows.
    switch (Row)
    {
    case DisplayModeRow: return TEXT("Fullscreen owns the monitor. Borderless covers the desktop.");
    case ResolutionRow:
        return IsResolutionFixed() ? TEXT("Borderless always uses the desktop size. Use Fullscreen to change it.")
            : Preferences.DisplayMode == 0 ? TEXT("Picture size on the monitor. Native matches the desktop.")
            : TEXT("Window size. Auto is a little smaller than the desktop.");
    case RenderScaleRow: return TEXT("Draws 3D at a lower size and upscales with TSR. Menus stay sharp.");
    case GameFpsRow: return TEXT("Highest frame rate while playing. Render scale never changes it.");
    case VSyncRow: return TEXT("Waits for each screen refresh to avoid tearing. May add input delay.");
    case ShowFpsRow: return TEXT("Puts a frame counter in the upper right.");
    default: return TEXT("The lower limit applies in menus and while the window is inactive.");
    }
}

APaddlePlayerController::APaddlePlayerController()
    : Bindings(GetDefaultBindings())
{
}

void APaddlePlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
    // The active style's fade. After a style swap it is the new style's, so no part of the old one stays hidden.
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (const FPaddleSightFade* Fade = Game ? Game->GetSightFade() : nullptr) Fade->AddHidden(HiddenComponents);
}

void APaddlePlayerController::UpdateCameraManager(float DeltaSeconds)
{
    Super::UpdateCameraManager(DeltaSeconds);
    APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    FPaddleSightFade* Fade = Game ? Game->GetSightFade() : nullptr;
    if (!Fade || !PlayerCameraManager) return;
    // Keep the whole car body and the middle of the ball in sight. Each cone stops short of its target,
    // so the wall a car drives on, or a ball rolls along, stays solid when the camera is inside the court.
    TArray<FPaddleSightFade::FTarget, TInlineAllocator<2>> Targets;
    if (const APaddleCar* Car = Cast<APaddleCar>(GetPawn())) Targets.Add({Car->GetViewPose().GetLocation(), 40.0, 70.0});
    if (const APaddleBall* Ball = Game->GetBall()) Targets.Add({Ball->GetActorLocation(), APaddleBall::Radius * 0.9, APaddleBall::Radius});
    Fade->Update(PlayerCameraManager->GetCameraCacheView().Location, Targets, DeltaSeconds);
}

void APaddlePlayerController::LoadSettings()
{
    if (UGameplayStatics::DoesSaveGameExist(BindingsSlot, 0))
    {
        const UPaddleControllerSave* Saved = Cast<UPaddleControllerSave>(UGameplayStatics::LoadGameFromSlot(
            BindingsSlot, 0));
        if (Saved)
        {
            Preferences = Saved->Preferences;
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
            }
        }
    }
    ValidateResolution();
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
#if WITH_DEV_AUTOMATION_TESTS
    // Dedicated capture runs use the command-line viewport, clock and default HUD.
    // Avoid loading a player's video preferences or saving benchmark settings over them.
    if (IsPaddleStyleCapture())
    {
        return;
    }
#endif
    LoadSettings();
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

FString APaddlePlayerController::GetBindingLabel(const FKey& Key)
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
    return Label ? *Label : Key.GetDisplayName(false).ToString();
}

float APaddlePlayerController::GetGamepadValue(EPaddleControl Control) const
{
    if (bControlsMenuOpen || !PlayerInput)
    {
        return 0.0f;
    }

    const FKey Key = GetBinding(Control);
    if (Key == EKeys::Invalid)
    {
        return 0.0f;
    }
    if (const FStickAxis* Stick = FindStickDirection(Key))
    {
        const float Sign = Key == Stick->Positive ? 1.0f : -1.0f;
        return AxesAwaitingNeutral.Contains(Stick->Axis)
            ? 0.0f : ApplyDeadZone(Sign * PlayerInput->GetRawKeyValue(Stick->Axis), Preferences.DeadZonePercent * 0.01f);
    }
    if (Key.IsAxis1D())
    {
        return AxesAwaitingNeutral.Contains(Key)
            ? 0.0f : ApplyDeadZone(PlayerInput->GetRawKeyValue(Key), 0.06f);
    }
    return IsInputKeyDown(Key) ? 1.0f : 0.0f;
}

bool APaddlePlayerController::InputKey(const FInputKeyEventArgs& Args)
{
#if WITH_DEV_AUTOMATION_TESTS
    // An offscreen viewport can still receive input and open the pause menu.
    if (IsPaddleStyleCapture()) return true;
#endif
    const bool bAxisWasDeflected = DeflectedAxes.Contains(Args.Key);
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

    if (Args.Key == EKeys::F1 || Args.Key == EKeys::Gamepad_Special_Right)
    {
        if (Args.Event == IE_Pressed)
        {
            if (bCapturingBinding)
            {
                bCapturingBinding = false;
                MenuFeedback = TEXT("Binding unchanged");
            }
            else
            {
                ToggleControlsMenu();
            }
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
        HandleMenuInput(Args, bAxisWasDeflected);
        return true;
    }
    if (Args.Event == IE_Pressed && (Args.Key == EKeys::Enter || Args.Key == EKeys::Gamepad_FaceButton_Bottom))
    {
        APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
        if (Game && (Game->GetPhase() == EDuelPhase::Finished || (!Game->IsDuel() && Args.Key == EKeys::Enter)))
        {
            Game->StartDuel();
            return true;
        }
    }
    return Super::InputKey(Args);
}

bool APaddlePlayerController::IsInDuel() const
{
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    return Game && Game->IsDuel();
}

void APaddlePlayerController::SwitchMode()
{
    if (!bControlsMenuOpen || bCapturingBinding) return;
    ToggleControlsMenu();
    if (APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
    {
        if (Game->IsDuel()) Game->ReturnToTraining();
        else Game->StartDuel();
    }
}

void APaddlePlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    DeflectedAxes.Reset();
    AxesAwaitingNeutral.Reset();
}

void APaddlePlayerController::ToggleControlsMenu()
{
    const bool bOpening = !bControlsMenuOpen;
    if (SetPause(bOpening))
    {
        bControlsMenuOpen = bOpening;
        bCapturingBinding = false;
        MenuFeedback.Reset();
        Super::FlushPressedKeys();
        AxesAwaitingNeutral = DeflectedAxes;
        SetMenuVisible(bOpening);
        RefreshFrameLimit();
    }
}

void APaddlePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().OnApplicationActivationStateChanged().RemoveAll(this);
        FSlateApplication::Get().OnRegularWindowMovedOrResized().RemoveAll(this);
    }
    SetMenuVisible(false);
    Super::EndPlay(EndPlayReason);
}

void APaddlePlayerController::SetMenuVisible(bool bVisible)
{
    const ULocalPlayer* LocalPlayer = GetLocalPlayer();
    UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
    if (!Viewport)
    {
        return;
    }

    SetShowMouseCursor(bVisible);
    if (bVisible)
    {
        ControlsMenu = SNew(SPaddleControlsMenu).Player(this);
        Viewport->AddViewportWidgetContent(ControlsMenu.ToSharedRef(), 100);
        FInputModeGameAndUI InputMode;
        InputMode.SetWidgetToFocus(ControlsMenu);
        InputMode.SetHideCursorDuringCapture(false);
        SetInputMode(InputMode);
    }
    else if (ControlsMenu.IsValid())
    {
        Viewport->RemoveViewportWidgetContent(ControlsMenu.ToSharedRef());
        ControlsMenu.Reset();
        SetInputMode(FInputModeGameOnly());
    }
}

void APaddlePlayerController::SelectMenuRow(int32 Row)
{
    SelectedRow = Row;
    if (Row < ControlCount)
    {
        MenuSection = Row < DrivingCount ? 0 : 1;
    }
    else if (Row >= FirstPreference)
    {
        MenuSection = Row < FirstVideo ? 2 : 3;
    }
}

void APaddlePlayerController::SelectMenuSection(int32 Section)
{
    bCapturingBinding = false;
    MenuFeedback.Reset();
    SelectMenuRow(Section == 0 ? 0 : Section == 1 ? DrivingCount : Section == 2 ? FirstPreference : FirstVideo);
}

void APaddlePlayerController::AdjustPreference(int32 Row, int32 Direction)
{
    SelectMenuRow(Row);
    const FPaddlePreferences Previous = Preferences;
    if (Row == DistanceRow) Preferences.Distance += Direction * 25;
    if (Row == FieldOfViewRow) Preferences.FieldOfView += Direction * 2;
    if (Row == DeadZoneRow) Preferences.DeadZonePercent += Direction * 2;
    if (Row == BallCamStiffnessRow) Preferences.BallCamStiffness += Direction * 5;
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
    SelectMenuRow(Row);
    bCapturingBinding = false;
    if (Row < ControlCount)
    {
        BeginBindingCapture();
    }
    else if (Row >= FirstPreference)
    {
        AdjustPreference(Row, 1);
    }
    else if (Row == ControlCount && MenuSection >= 2)
    {
        const FPaddlePreferences Previous = Preferences;
        const FPaddlePreferences Defaults;
        if (MenuSection == 2)
        {
            Preferences.Distance = Defaults.Distance;
            Preferences.FieldOfView = Defaults.FieldOfView;
            Preferences.DeadZonePercent = Defaults.DeadZonePercent;
            Preferences.BallCamStiffness = Defaults.BallCamStiffness;
        }
        else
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
        if (!SaveBindings(Bindings)) Preferences = Previous;
        else
        {
            if (MenuSection == 3)
            {
                ApplyVideo(Previous.DisplayMode != Preferences.DisplayMode
                    || Previous.ResolutionX != Preferences.ResolutionX || Previous.ResolutionY != Preferences.ResolutionY);
            }
            MenuFeedback = TEXT("Defaults restored");
        }
    }
    else if (Row == ControlCount)
    {
        if (SaveBindings(GetDefaultBindings()))
        {
            MenuFeedback = TEXT("Defaults restored");
        }
    }
    else
    {
        ToggleControlsMenu();
    }
}

void APaddlePlayerController::ClearSelectedBinding()
{
    if (bCapturingBinding || SelectedRow >= ControlCount)
    {
        return;
    }

    TArray<FKey> NewBindings = Bindings;
    NewBindings[SelectedRow] = EKeys::Invalid;
    if (SaveBindings(MoveTemp(NewBindings)))
    {
        MenuFeedback = TEXT("Binding cleared");
    }
}

void APaddlePlayerController::HandleMenuInput(const FInputKeyEventArgs& Args, bool bAxisWasDeflected)
{
    if (bCapturingBinding)
    {
        if (Args.Event == IE_Pressed && (Args.Key == EKeys::Escape || Args.Key == EKeys::BackSpace))
        {
            bCapturingBinding = false;
            MenuFeedback = TEXT("Binding unchanged");
            return;
        }
        CaptureBinding(Args);
        return;
    }
    FKey Key = Args.Key;
    if (Args.Event == IE_Axis && !bAxisWasDeflected && FMath::Abs(Args.AmountDepressed) >= NeutralThreshold)
    {
        if (Key == EKeys::Gamepad_LeftX)
        {
            Key = Args.AmountDepressed < 0.0f ? EKeys::Left : EKeys::Right;
        }
        else if (Key == EKeys::Gamepad_LeftY)
        {
            Key = Args.AmountDepressed < 0.0f ? EKeys::Down : EKeys::Up;
        }
    }
    else if (Args.Event != IE_Pressed)
    {
        return;
    }

    const int32 RowCount = FirstPreference;
    const bool bUp = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
    const bool bDown = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
    if (MenuSection >= 2 && (bUp || bDown))
    {
        // Only wrap through this tab and the two shared footer actions.
        const int32 First = MenuSection == 2 ? FirstPreference : FirstVideo;
        const int32 Count = MenuSection == 2 ? FirstVideo - FirstPreference : VideoCount;
        const int32 Local = SelectedRow >= First ? SelectedRow - First : Count + SelectedRow - ControlCount;
        const int32 Next = (Local + (bDown ? 1 : Count + 1)) % (Count + 2);
        SelectMenuRow(Next < Count ? First + Next : ControlCount + Next - Count);
    }
    else if (bUp)
    {
        SelectMenuRow((SelectedRow + RowCount - 1) % RowCount);
    }
    else if (bDown)
    {
        SelectMenuRow((SelectedRow + 1) % RowCount);
    }
    else if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right)
    {
        const int32 Direction = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left ? -1 : 1;
        if (SelectedRow >= FirstPreference) AdjustPreference(SelectedRow, Direction);
        else SelectMenuSection((MenuSection + Direction + SectionCount) % SectionCount);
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
        ToggleControlsMenu();
    }
    else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
    {
        ActivateMenuRow(SelectedRow);
    }
}

void APaddlePlayerController::BeginBindingCapture()
{
    bCapturingBinding = true;
    MenuFeedback.Reset();
    AxesAwaitingNeutral = DeflectedAxes;
}

void APaddlePlayerController::CaptureBinding(const FInputKeyEventArgs& Args)
{
    FKey Key = Args.Key;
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

    TArray<FKey> NewBindings = Bindings;
    const int32 OtherRow = NewBindings.Find(Key);
    const bool bSwapping = OtherRow != INDEX_NONE && OtherRow != SelectedRow;
    if (bSwapping)
    {
        NewBindings.Swap(OtherRow, SelectedRow);
    }
    else
    {
        NewBindings[SelectedRow] = Key;
    }

    if (SaveBindings(MoveTemp(NewBindings)))
    {
        MenuFeedback = bSwapping
            ? FString::Printf(TEXT("Swapped with %s"), *GetControlLabel(static_cast<EPaddleControl>(OtherRow)))
            : TEXT("Binding saved");
    }
    bCapturingBinding = false;
}

bool APaddlePlayerController::SaveBindings(TArray<FKey> NewBindings)
{
    UPaddleControllerSave* Save = NewObject<UPaddleControllerSave>(this);
    Save->Preferences = Preferences;
    Save->Bindings = MoveTemp(NewBindings);
    if (!UGameplayStatics::SaveGameToSlot(Save, BindingsSlot, 0))
    {
        MenuFeedback = TEXT("Could not save your settings");
        return false;
    }
    Bindings = MoveTemp(Save->Bindings);
    return true;
}

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "PaddlePlayerController.generated.h"

class SWidget;

enum class EPaddleControl : uint8
{
    Accelerate,
    Reverse,
    SteerLeft,
    SteerRight,
    Powerslide,
    ResetPractice,
    Boost,
    Jump,
    PitchUp,
    PitchDown,
    AirRoll,
    AirRollLeft,
    AirRollRight,
    BallCam,
    RearView,
    Count
};

USTRUCT()
struct FPaddlePreferences
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Distance = 610;
    UPROPERTY()
    int32 FieldOfView = 86;
    UPROPERTY()
    int32 DeadZonePercent = 18;
    UPROPERTY()
    int32 BallCamStiffness = 80;
    // 0 fullscreen, 1 borderless window, 2 windowed.
    UPROPERTY()
    int32 DisplayMode = 0;

    // Keep saved slider positions compatible while shrinking the camera rig.
    static constexpr double CameraScale = 0.72;
    double CameraDistanceCm() const { return Distance * CameraScale; }

    static constexpr int32 DisplayModeCount = 3;
    static const TCHAR* GetDisplayModeLabel(int32 Mode);
    void Clamp();
};

UCLASS()
class UPaddleControllerSave : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY()
    TArray<FKey> Bindings;

    UPROPERTY()
    FPaddlePreferences Preferences;
};

UCLASS()
class APaddlePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    static constexpr int32 ControlCount = static_cast<int32>(EPaddleControl::Count);
    static constexpr int32 DrivingCount = static_cast<int32>(EPaddleControl::PitchUp);
    static constexpr int32 FirstPreference = ControlCount + 2;
    static constexpr int32 PreferenceCount = 5;
    const FPaddlePreferences& GetPreferences() const { return Preferences; }
    void AdjustPreference(int32 Row, int32 Direction);

    APaddlePlayerController();
    bool InputKey(const FInputKeyEventArgs& Args) override;
    void FlushPressedKeys() override;

    float GetGamepadValue(EPaddleControl Control) const;
    FKey GetBinding(EPaddleControl Control) const;
    static FString GetControlLabel(EPaddleControl Control);
    static FString GetBindingLabel(const FKey& Key);

    bool IsControlsMenuOpen() const { return bControlsMenuOpen; }
    bool IsCapturingBinding() const { return bCapturingBinding; }
    int32 GetSelectedRow() const { return SelectedRow; }
    int32 GetMenuSection() const { return MenuSection; }
    const FString& GetMenuFeedback() const { return MenuFeedback; }
    void SelectMenuSection(int32 Section);
    void ActivateMenuRow(int32 Row);
    void ClearSelectedBinding();
    void SwitchMode();
    bool IsInDuel() const;

protected:
    void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleControllerTest;
    friend class FPaddleControlTest;
#endif

    void ToggleControlsMenu();
    void SetMenuVisible(bool bVisible);
    void SelectMenuRow(int32 Row);
    void HandleMenuInput(const FInputKeyEventArgs& Args, bool bAxisWasDeflected);
    void BeginBindingCapture();
    void CaptureBinding(const FInputKeyEventArgs& Args);
    bool SaveBindings(TArray<FKey> NewBindings);
    void ApplyDisplayMode();

    FString BindingsSlot = TEXT("PaddleControllerBindings");
    FPaddlePreferences Preferences;
    TArray<FKey> Bindings;
    TSet<FKey> DeflectedAxes;
    TSet<FKey> AxesAwaitingNeutral;
    FString MenuFeedback;
    TSharedPtr<SWidget> ControlsMenu;
    int32 SelectedRow = 0;
    int32 MenuSection = 0;
    bool bControlsMenuOpen = false;
    bool bCapturingBinding = false;
};

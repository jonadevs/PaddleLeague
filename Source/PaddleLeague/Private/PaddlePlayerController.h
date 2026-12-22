#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "InputCoreTypes.h"
#include "PaddleBot.h"
#include "PaddleGraphics.h"
#include "PaddleChallenges.h"
#include "PaddleLobby.h"
#include "PaddleQuickChat.h"
#include "PaddleReplay.h"
#include "PaddleCinema.h"
#include "PaddlePlayerController.generated.h"

class SWidget;
class SWindow;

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

UENUM()
enum class EPaddleStickShape : uint8
{
    PerAxis, Circular, Square, Count
};

USTRUCT()
struct FPaddleCameraSettings
{
    GENERATED_BODY()

    // Store slider ticks as integers to avoid rounding drift while cycling presets.
    UPROPERTY()
    bool bCameraShake = false;
    UPROPERTY()
    int32 FieldOfView = 110;
    UPROPERTY()
    int32 Distance = 270;
    UPROPERTY()
    int32 CameraHeight = 100;
    UPROPERTY()
    int32 CameraAngle = -3;
    UPROPERTY()
    int32 BallCamStiffness = 40;
    UPROPERTY()
    int32 SwivelSpeed = 70;
    UPROPERTY()
    int32 TransitionSpeed = 15;
    UPROPERTY()
    bool bInvertSwivel = true;
    UPROPERTY()
    bool bHoldBallCam = false;
    UPROPERTY()
    bool bHoldPadBallCam = false;
    UPROPERTY()
    bool bCustomPreset = false;
    UPROPERTY()
    int32 DemoTime = 0;
    UPROPERTY()
    int32 PreviewTime = 25;
    UPROPERTY()
    int32 PreviewChangeTime = 10;
    UPROPERTY()
    bool bCenterDot = false;
    // Saves skip values equal to these defaults, so 40 stays the stored default and old profiles keep it.
    // New profiles and Restore defaults use FreshDeadZone, the retail controller default.
    UPROPERTY()
    int32 DeadZonePercent = 40;
    static constexpr int32 FreshDeadZone = 20;
    UPROPERTY()
    int32 SteeringSensitivity = 100;
    UPROPERTY()
    int32 AerialSensitivity = 100;
    UPROPERTY()
    EPaddleStickShape StickShape = EPaddleStickShape::PerAxis;

    FVector2D StickResponse(FVector2D Raw, bool bAerial) const;

    int32 CameraPresetIndex() const;
    const TCHAR* CameraPresetName() const;
    void CycleCameraPreset(int32 Direction);
    void MigrateCamera();
    double CameraDistanceCm() const { return Distance; }
};

UENUM()
enum class EPaddleBoostMeter : uint8
{
    SlimBar, ArcDial, RisingSegments, NumberOnly, Count
};

UENUM()
enum class EPaddleBallCamIndicator : uint8
{
    SportBadge, FocusIcon, Off, Count
};

USTRUCT()
struct FPaddlePreferences : public FPaddleCameraSettings
{
    GENERATED_BODY()

    // Master, engine, effects, ambience, crowd, music. Older saves have the first five or four.
    static constexpr int32 MusicVolume = 5;
    static constexpr int32 DefaultMusic = 60;
    UPROPERTY()
    TArray<int32> Volume = {100, 100, 100, 100, 100, DefaultMusic};
    // Strength of controller vibration in percent.
    UPROPERTY()
    int32 Vibration = 60;

    // 0 fullscreen, 1 borderless window, 2 windowed.
    UPROPERTY()
    int32 DisplayMode = 0;
    // Fullscreen or windowed output size. Zero for both means native (the desktop size).
    UPROPERTY()
    int32 ResolutionX = 0;
    UPROPERTY()
    int32 ResolutionY = 0;
    // The 3D scene as a percentage of the output size. The HUD always draws at the output size.
    UPROPERTY()
    int32 RenderScale = 100;
    // Zero disables a cap. MatchMonitor resolves the current display at runtime.
    static constexpr int32 MatchMonitor = -1;
    UPROPERTY()
    int32 GameFPS = 200;
    UPROPERTY()
    int32 IdleFPS = 60;
    UPROPERTY()
    bool bVSync = false;
    UPROPERTY()
    bool bShowFPS = false;
    UPROPERTY()
    EPaddleBoostMeter BoostMeter = EPaddleBoostMeter::RisingSegments;
    UPROPERTY()
    EPaddleBallCamIndicator BallCamIndicator = EPaddleBallCamIndicator::SportBadge;
    UPROPERTY()
    bool bFlipStatus = true;
    UPROPERTY()
    bool bResetNotice = true;
    UPROPERTY()
    bool bTeamBoost = true;
    UPROPERTY()
    bool bTeamDirection = true;
    UPROPERTY()
    bool bTeamRespawn = true;
    UPROPERTY()
    bool bKickoffRole = true;
    UPROPERTY()
    bool bShowBallControls = false;
    // Free Play only. Saves from before this option have no value and start with it on.
    UPROPERTY()
    bool bFreePlayUnlimitedBoost = true;
    UPROPERTY()
    EPaddleBotLevel BotLevel = EPaddleBotLevel::Amateur;
    // Stable across changes to the Garage display order. None uses the first body in the roster.
    UPROPERTY()
    FName CarModel;
    UPROPERTY()
    FName BoostEffect;
    // The "Start here" card on the home menu. Only a new player gets it. A profile saved before the card existed has
    // no value and loads without it.
    UPROPERTY()
    bool bStartCard = false;
    // The visual style the player chose (an EPaddleVisualStyle value), or NoStyleChosen. Saves from before graphics
    // settings load as NoStyleChosen, and so do new players: the session then uses the build's default style
    // (APaddleGameMode::DefaultVisualStyle).
    static constexpr int32 NoStyleChosen = -1;
    UPROPERTY()
    int32 VisualStyle = NoStyleChosen;
    UPROPERTY()
    EPaddleMap OfflineMap = EPaddleMap::Standard;
    // Graphics quality, one entry per style in EPaddleVisualStyle order. Each style
    // keeps its own preset and overrides. Older saves have no entries and load as Quality for every style.
    UPROPERTY()
    TArray<FPaddleGraphicsChoice> Graphics;

    FPaddlePreferences() { Graphics.SetNum(PaddleGraphics::StyleCount); }
    FPaddleGraphicsChoice& GetGraphics(EPaddleVisualStyle Style);
    const FPaddleGraphicsChoice& GetGraphics(EPaddleVisualStyle Style) const;
    int32 FrameLimit(int32 RefreshHz, bool bMenu, bool bActive) const;

    // Remaining original rig offsets and legacy save conversion.
    static constexpr double CameraScale = 0.48;

    static constexpr int32 DisplayModeCount = 3;
    static constexpr int32 RenderScales[] = {50, 60, 67, 75, 85, 100};
    // Native first, then each mode below the desktop size, largest first, without duplicates.
    static TArray<FIntPoint> MakeResolutionOptions(const TArray<FIntPoint>& Modes, FIntPoint Desktop);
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
    TArray<FKey> AlternateBindings;

    UPROPERTY()
    TArray<FKey> KeyboardBindings;

    UPROPERTY()
    FPaddlePreferences Preferences;
};

// The home row to focus after a match that opened its own level, where the controller does not survive.
UCLASS()
class UPaddleHomeMemory : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    int32 Row = INDEX_NONE;
};

UCLASS()
class APaddlePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    static constexpr int32 ControlCount = static_cast<int32>(EPaddleControl::Count);
    static constexpr int32 DrivingCount = static_cast<int32>(EPaddleControl::PitchUp);
    static constexpr int32 FirstPreference = ControlCount + 2;
    // Rows in the order the menu lists them, tab by tab. ControlCount and ControlCount + 1 are
    // the shared Restore defaults and Back actions.
    enum EPreferenceRow : int32
    {
        // Camera
        CameraPresetRow = FirstPreference,
        ShakeRow,
        FieldOfViewRow,
        DistanceRow,
        HeightRow,
        AngleRow,
        BallCamStiffnessRow,
        SwivelRow,
        TransitionRow,
        InvertRow,
        BallModeRow,
        PadBallModeRow,
        DemoRow,
        PreviewRow,
        PreviewChangeRow,
        DotRow,
        // Controller
        SteeringSensitivityRow,
        AerialSensitivityRow,
        StickShapeRow,
        DeadZoneRow,
        VibrationRow,
        // Video
        DisplayModeRow,
        ResolutionRow,
        RenderScaleRow,
        GameFpsRow,
        VSyncRow,
        IdleFpsRow,
        ShowFpsRow,
        QualityRow,
        EnvironmentRow,
        GrassRow,
        // Interface
        BoostMeterRow,
        BallCamIndicatorRow,
        FlipStatusRow,
        ResetNoticeRow,
        TeamBoostRow,
        TeamDirectionRow,
        TeamRespawnRow,
        KickoffRoleRow,
        // Audio
        MasterRow,
        EngineRow,
        EffectsRow,
        AmbienceRow,
        CrowdRow,
        MusicRow,
        EndRow
    };
    enum ESettingsTab : int32 { ControlsTab, CameraTab, ControllerTab, VideoTab, InterfaceTab, AudioTab, SectionCount };
    // The first row of a tab, and one past its last row.
    static constexpr int32 SectionStart(int32 Section)
    {
        return Section <= ControlsTab ? 0 : Section == CameraTab ? CameraPresetRow : Section == ControllerTab ? SteeringSensitivityRow
            : Section == VideoTab ? DisplayModeRow : Section == InterfaceTab ? BoostMeterRow : Section == AudioTab ? MasterRow : EndRow;
    }
    static constexpr int32 SectionEnd(int32 Section) { return Section <= ControlsTab ? ControlCount : SectionStart(Section + 1); }
    static constexpr int32 SectionOf(int32 Row)
    {
        int32 Section = ControlsTab;
        while (Section + 1 < SectionCount && Row >= SectionStart(Section + 1)) ++Section;
        return Section;
    }
    // Controls, Camera and Audio use the whole width in two columns or wide rows. The others keep a preview on the right.
    static constexpr bool HasPreview(int32 Section) { return Section != ControlsTab && Section != CameraTab && Section != AudioTab; }
    // Camera splits after Swivel speed: the chase view on the left, ball cam and the rest on the right.
    static constexpr int32 CameraSplit = TransitionRow;
    void SetVolume(int32 Row, int32 Percent);
    void ApplyAudio();
    void SetVibration(int32 Percent);
    // The bindings table shows one device at a time, with a Main and a Backup slot per action.
    // The device follows the last keyboard or controller input. Left / Right picks the slot.
    enum class EDevice : uint8 { Keyboard, Alternate, Gamepad, AlternateGamepad, Count };
    bool EditingGamepad() const { return BindingDevice == EDevice::Gamepad || BindingDevice == EDevice::AlternateGamepad; }
    bool EditingBackup() const { return BindingDevice == EDevice::Alternate || BindingDevice == EDevice::AlternateGamepad; }
    EDevice BindingDevice = EDevice::Keyboard;
    void SelectDevice(EDevice Device);
    void SelectBindingSlot(bool bGamepad, bool bBackup) { SelectDevice(EDevice(2 * int32(bGamepad) + int32(bBackup))); }
    FKey EditingKey(int32 Row) const;
    FKey GetSlotKey(int32 Row, bool bGamepad, bool bBackup) const;
    bool UsesPlayStation() const { return bPlayStation; }
    void SetPlayStation(bool bActive) { bPlayStation = bActive; }
    bool IsConfirmingQuit() const { return PendingExit == EExit::Quit; }
    const FPaddlePreferences& GetPreferences() const { return Preferences; }
    void AdjustPreference(int32 Row, int32 Direction);

    APaddlePlayerController();
    bool InputKey(const FInputKeyEventArgs& Args) override;
    void PostProcessInput(float DeltaTime, bool bGamePaused) override;
    int32 GetResultChoice() const { return ResultChoice; }
    // Standings, car and settings in a season. Other matches also offer
    // Career (or a lobby vote) and a way out to the menu.
    static constexpr int32 PracticeResult = 5;
    EPaddleDrill ResultDrill() const;
    bool HasResultChoice(int32 Choice) const;
    bool ShowingResults() const;
    void FocusResult(int32 Choice);
    void ChooseResult(int32 Choice);
    bool IsLeaveFocused() const { return bLeaveFocused; }
    void FlushPressedKeys() override;
    // After the camera moves, fade the wall and ceiling patches between it and the car or ball.
    void UpdateCameraManager(float DeltaSeconds) override;

    float GetGamepadValue(EPaddleControl Control, bool bAirborne = false) const;
    bool IsStickRow() const { return SelectedRow >= SteeringSensitivityRow && SelectedRow <= DeadZoneRow; }
    bool IsTestingStick() const { return bTestingStick; }
    FVector2D GetMenuStick() const { return MenuStick; }
    FVector2D GetCameraStick() const;
    bool IsBoundToControl(const FKey& Key) const { return Key.IsGamepadKey() ? Bindings.Contains(Key) : KeyboardBindings.Contains(Key); }
    FKey GetBinding(EPaddleControl Control) const;
    static FString GetControlLabel(EPaddleControl Control);
    FString GetBindingLabel(const FKey& Key) const;
    FKey GetPromptKey(EPaddleControl Control) const;
    FString PlayBindingLabel(EPaddleControl Control) const;

    bool IsLan() const;
    bool IsPrivateMatch() const;
    bool IsLanRecovery() const { return bLanRecovery; }
    bool IsOnlineMenu() const { return bOnlineMenu; }
    const FString& JoinCode() const { return MatchCode; }
    void PasteMatchCode();
    // Home menu rows. The numbers are names, not positions: PageRows() lists the rows of each page in order.
    // A new entry needs an id here, a place in PageRows(), its text in HomeText() (SPaddleControlsMenu.cpp) and
    // its action in ChooseHome().
    static constexpr int32 FreePlayRow = 0;
    static constexpr int32 DuelRow = 1;
    static constexpr int32 SettingsRow = 2;
    static constexpr int32 OnlineRow = 3;
    static constexpr int32 GarageRow = 4;
    static constexpr int32 TutorialRow = 5;
    static constexpr int32 ChallengesRow = 6;
    static constexpr int32 CareerRow = 7;
    static constexpr int32 QuitRow = 8;
    static constexpr int32 MapRow = 9;
    static constexpr int32 PlayRow = 10;
    static constexpr int32 PracticeRow = 11;
    static constexpr int32 BotsRow = 12;
    static constexpr int32 ArcadeRow = 13;
    static constexpr int32 DoublesRow = 14;
    static constexpr int32 BotLevelRow = 15;
    static constexpr int32 RaisedGoalsRow = 16;
    static constexpr int32 SplitGoalsRow = 17;
    static constexpr int32 ReshuffleRow = 18;
    static constexpr int32 BackRow = 19;
    static constexpr int32 StartCardRow = 20;
    static constexpr int32 DismissCardRow = 21;
    static constexpr int32 ChampionshipRow = 22;
    enum class EHomePage : uint8 { Main, Play, Bots, Arcade, Practice, Count };
    using FHomeRows = TArray<int32, TInlineAllocator<12>>;
    FHomeRows PageRows(EHomePage Page) const;
    // The rows on screen, in focus order. Challenges, the online menu and confirmations count from zero.
    FHomeRows HomeItems() const;
    EHomePage GetHomePage() const { return HomePage; }
    // One of the home pages above, without another menu in its place.
    bool OnHomePage() const { return bHome && !bChallengeMenu && !bOnlineMenu && !bGarage && !IsConfirmingLeave(); }
    static constexpr int32 ChallengeBackRow = int32(EPaddleDrill::None);
    void RecordCareerResult();
    void CloseCareer();
    bool IsViewingCareer() const { return CareerMenu.IsValid(); }
    class UPaddleCareerSave* GetCareer();
    const class UPaddleCareerSave* LoadedCareer() const;
    // Single-player championship (PaddleChampionship.cpp). Back returns to its row
    // on the Play page.
    void ShowChampionship();
    void CloseChampionship();
    class UPaddleChampionship* GetChampionship();
    bool StartChampionship(EPaddleBotLevel Level);
    bool PlayChampionshipRound();
    // The rival on the pitch, or null outside a championship match.
    const struct FPaddleRival* ChampionshipRival() const;
    void PrepareRival(class APaddleCar& Bot, const FGuid& Match);
    bool IsChallengeMenu() const { return bChallengeMenu; }
    int32 HomeRows() const { return HomeItems().Num(); }
    bool IsGarage() const { return bGarage; }
    int32 EquippedModel() const { return EquippedIndex; }
    int32 PreviewModel() const { return PreviewIndex; }
    bool IsBoostTab() const { return bGarage && bBoostTab; }
    int32 EquippedBoost() const { return BoostIndex; }
    int32 PreviewBoost() const { return PreviewBoostIndex; }
    void SetBoostTab(bool bBoost);
    void BrowseGarage(int32 Direction);
    EPaddleMap GetSelectedMap() const;
    bool ShowParkSettings() const;
    FPaddleParkSettings GetParkSettings() const;
    void SetParkStep(int32 Row, int32 Step);
    int32 ParkSelection() const;
    bool HandleParkInput(FKey Key, int32& Choice, int32 First);
    class UTexture2D* CourtThumbnail(EPaddleVisualStyle Style);
    bool IsPickingCourt() const { return bPickingCourt; }
    bool CourtResetsPlay() const;
    int32 CourtFocus() const { return CourtChoice; }
    void FocusCourt(int32 Choice) { CourtChoice = Choice; }
    void ChooseCourt(int32 Choice);
    UFUNCTION(Server, Reliable)
    void ServerLanReady(FGuid Match, bool bRematch);
    UFUNCTION(Server, Reliable)
    void ServerArenaVote(FGuid Match, int32 Direction);
    UFUNCTION(Server, Reliable)
    void ServerSkipReplay(FGuid Match, int32 Goals);
    FPaddleReplay Replay;
    FPaddleCinema Cinema;
    const PaddleChat::FChat& GetQuickChat() const { return Chat; }
    UFUNCTION(Client, Reliable)
    void ClientQuickChat(uint8 Seat, uint8 Id, uint32 Revision);
    UFUNCTION(Server, Reliable)
    void ServerTransform();
    UFUNCTION(Server, Reliable)
    void ServerGuestLeaving();
    UFUNCTION(Client, Reliable)
    void ClientEndConnection(bool bHostClosed);
    UFUNCTION(Client, Reliable)
    void ClientRemovedFromLobby();
    UFUNCTION(Server, Reliable)
    void ServerLobbyAction(EPaddleLobbyAction Action, uint32 Revision, const FString& Text);
    void ShowLobby(bool bShow);
    bool InLobby() const { return bLobbyOpen; }
    // Ready vote and the way back to the lobby panel while driving in the warm-up (PaddleWarmup.cpp).
    bool HandleWarmupInput(const FKey& Key);
    FKey WarmupReadyKey(bool bPad) const;
    void ChooseLobby(int32 Row);
    bool LobbyRowEnabled(int32 Row) const;
    void FocusLobby(int32 Row);
    int32 ConfirmRemove = INDEX_NONE;
    uint32 RemoveRevision = 0;
    double ConfirmUntil = 0.;
    int32 LobbyChoice = 0;
    // Local draft. Browsing never changes the replicated lobby.
    int32 LobbyOption = INDEX_NONE;
    int32 FirstLobbyOption = 0;
    uint32 OptionRevision = 0;
    void HighlightLobbyOption(int32 Index);
    void CloseLobbyOptions(bool bConfirm);
    bool bEditingName = false;
    FString NameDraft;
    void TypeName(TCHAR C);
    double CopiedUntil = 0;
    FString LobbyNotice;
    void SendLanControls(const struct FPaddleControls& Controls, float Delta);
    UFUNCTION(Server, Unreliable)
    void ServerDrive(uint16 Sequence, int8 Throttle, int8 Steering, int8 Pitch, int8 Roll, uint8 Buttons, uint32 JumpCount, uint32 JumpAxes);

    bool IsHome() const { return bHome; }
    // The camera is moving from the menu to the car.
    bool IsLeavingHome() const { return BlendRemaining > 0; }
    bool IsConfirmingLeave() const { return PendingExit != EExit::None; }
    int32 GetHomeChoice() const { return IsConfirmingLeave() ? LeaveChoice : bGarage ? 0 : HomeChoice; }
    void ShowHome();
    bool InGuidedPractice() const;
    void ShowLessonResult();
    void RequestHome();
    // Focuses a row, opening its page if another one is showing.
    void HighlightHome(int32 Choice);
    void CycleBotLevel(int32 Direction);
    // The offline opponent's level. The match after the tutorial is always Rookie and leaves the saved level alone.
    EPaddleBotLevel GetBotLevel() const { return bRookieMatch ? EPaddleBotLevel::Rookie : Preferences.BotLevel; }
    // True on the tutorial's last screen when it was started from the "Start here" card.
    bool OffersFirstMatch() const;
    bool OffersStriker() const;
    bool OffersDrillMatch() const;
    int32 PauseRows() const;
    void ChooseHome(int32 Choice);
    void OrbitBy(float Degrees);
    bool SelectStyle(EPaddleVisualStyle Style);
    void ApplyGraphics();
    bool IsControlsMenuOpen() const { return bControlsMenuOpen; }
    bool IsCapturingBinding() const { return bCapturingBinding; }
    enum class EBindingChoice { Share, Swap, Cancel };
    bool HasGamepadConflict() const { return bCapturingBinding && EditingGamepad() && PendingConflict.IsValid(); }
    void ResolveGamepadConflict(EBindingChoice Choice);
    int32 GetSelectedRow() const { return SelectedRow; }
    int32 GetMenuSection() const { return MenuSection; }
    const FString& GetMenuFeedback() const { return MenuFeedback; }
    void SelectMenuSection(int32 Section);
    void SelectMenuRow(int32 Row);
    void ActivateMenuRow(int32 Row);
    void ClearSelectedBinding();
    void SwitchMode();
    bool IsFreePlayPaused() const { return bFreePlayPause; }
    // Sets Free Play's boost switch without saving it and applies the rule. Tests of normal boost turn it off.
    void SetFreePlayUnlimitedBoost(bool bUnlimited);
    int32 GetPauseChoice() const { return PauseChoice; }
    void FocusPauseChoice(int32 Choice) { PauseChoice = Choice; }
    void ChoosePause(int32 Choice);
    bool IsInDuel() const;
    bool UsesMenuGamepad() const { return bMenuGamepad; }
    void UseMenuPointer() { bMenuGamepad = false; }
    class UTextureRenderTarget2D* RefreshMenuPreview();
    // Row text for the Video tab.
    FString GetResolutionLabel() const;
    FString GetRenderScaleLabel() const;
    FString GetRowDescription(int32 Row) const;
    // In Borderless the output is always the desktop size, so the Resolution row is fixed.
    bool IsResolutionFixed() const { return Preferences.DisplayMode == 1; }
    // The style on screen, whose graphics choice is applied. Before a game mode exists, the build's default.
    EPaddleVisualStyle GetActiveVisualStyle() const;
    // Saves one style's graphics choice (repaired by FPaddleGraphicsChoice::Clamp) and applies it if that style is
    // on screen. False, with nothing changed, if the save fails.
    bool SetGraphicsChoice(EPaddleVisualStyle Style, const FPaddleGraphicsChoice& Choice);

protected:
    void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    friend class APaddleLanState; // Clears chat when a new lobby opens.
#if WITH_DEV_AUTOMATION_TESTS
    bool bTestControllerInput = false;
    friend void CommitPracticeCourt(APaddlePlayerController& Player, int32 Choice);
    friend class FPaddleHomeTest;
    friend class FPaddleHomePagesTest;
    friend class FPaddleFirstLaunchTest;
    friend class FPaddleFirstMatchTest;
    friend class FPaddleProgressionTest;
    friend class FPaddleResultViewsTest;
    friend class FPaddleArcadeTest;
    friend class FPaddleOfflineTeamsTest;
    friend class FPaddleHomeViewsTest;
    friend class FPaddleCareerMenuTest;
    friend struct FPaddleChampionshipDriver;
    friend class FPaddleBotLevelTest;
    friend class FPaddleGarageTest;
    friend class FPaddleShiftTest;
    friend class FPaddleBikeTest;
    friend class FPaddleMenuViewsTest;
    friend class FPaddleStyleSwitchTest;
    friend class FPaddleVideoTest;
    friend class FPaddleGraphicsTest;
    friend class FPaddleGraphicsRestartTest;
    friend class FPaddleControllerTest;
    friend class FPaddleKeyboardTest;
    friend class FPaddleSoundSettingsTest;
    friend class FPaddleMusicTest;
    friend class FPaddleWarmupKeysTest;
    friend class FPaddleOverlayTest;
    friend class FPaddleFreePlayTest;
    friend class FPaddleFreePlayBoostTest;
    friend class FPaddleControlTest;
    friend class FPaddleCameraMotionTest;
    friend class FPaddleWallViewTest;
    friend class FPaddleSupersonicTest;
#endif

    float InputElapsed = 0;
    uint16 InputSequence = 0;
    uint32 SentJumps = 0;
    uint32 SentJumpAxes = 0;

    enum class EExit : uint8 { None, Training, Home, Quit };
    EExit PendingExit = EExit::None;
    bool bChallengeMenu = false;
    EHomePage HomePage = EHomePage::Main;
    int32 HomeChoice = INDEX_NONE;
    int32 LeaveChoice = 0;
    void OpenHomePage(EHomePage Page);
    void RememberHome(int32 Row);
    // First launch: the card, the tutorial it starts and the Rookie match that follows.
    bool bFirstDrive = false;
    bool bRookieMatch = false;
    TArray<FString> ProgressSlots = {TEXT("PaddleCareer"), TEXT("PaddleTraining")};
    bool IsNewPlayer() const;
    void RetireStartCard();
    void PlayFromPractice();
    void StartBotMatch();
    // An arcade match borrows its map. The player's own court returns with the menu.
    struct FHomeCourt { EPaddleMap Map; uint32 Seed; FPaddleParkSettings Park; };
    TOptional<FHomeCourt> OwnCourt;
    void StartArcadeMatch(EPaddleMap Map);
    void RestoreOwnCourt();
    // Offline 2v2 from the menu opens the team lobby with every seat taken.
    bool bSeatedBots = false;
    void SeatBots();
    bool bLobbyOpen = false;
    PaddleChat::FChat Chat;
    PaddleChat::FLimit HostChatLimit;
    bool bMenuStickInput = false;
    bool QuickChatInput(const FInputKeyEventArgs& Args);
    UFUNCTION(Server, Reliable)
    void ServerQuickChat(uint8 Id, uint32 Revision);
    bool bLeaveFocused = false;
    int32 ResultChoice = 0;
    bool bResultPointer = false;
    bool ResultsActive() const;
    bool HandleResultInput(FKey Key);
    bool bTestingStick = false;
    void EndStickTest();
    FVector2D MenuStick = FVector2D::ZeroVector;
    FKey StickDirection;
    double NextStickStep = 0.;
    void ProcessMenuStick();
    bool Navigating() const;
    void LobbyInput(FKey Key);
    bool bHome = false;
    UPROPERTY(Transient)
    TObjectPtr<class UPaddleCareerSave> Career;
    TSharedPtr<class SPaddleCareer> CareerMenu;
    FGuid LastCareerResult;
    UPROPERTY(Transient)
    TObjectPtr<class UPaddleChampionship> Championship;
    TSharedPtr<class SPaddleChampionship> ChampionshipMenu;
    void FinishChampionshipMatch();
    void ReturnChampionshipCourt();
    bool ApplyChampionshipCourt(EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Park, EPaddleVisualStyle Scenery);
    bool bGarage = false;
    int32 EquippedIndex = 0;
    int32 PreviewIndex = 0;
    int32 BoostIndex = 0;
    int32 PreviewBoostIndex = 0;
    bool bBoostTab = false;
    float BoostPreviewTime = 0;
    float VehicleOrbit = 0;
    void UpdateBoostPreview(float Delta);
    TWeakObjectPtr<class UPaddleBoostComponent> DisplayBoost;
    TWeakObjectPtr<class UPointLightComponent> DisplayBoostLight;
    void ApplyLoadout(int32 Index, int32 EffectIndex);
    float GarageZoom = 0;
    void ApplyCarModel(int32 Index);
    void OpenMatchGarage();
    void CloseGarage();
    bool bOnlineMenu = false;
    bool bLanRecovery = false;
    FString MatchCode;
    void LeaveNetworkMatch();
    bool bOldCameraPaused = false;
    float Orbit = 0, OrbitStick = 0;
    double LastOrbit = 0;
    float Settle = 0;
    float BlendRemaining = 0;
    bool bEnterDuel = false;
    void FinishEntry();
    UPROPERTY(Transient)
    TObjectPtr<class ACameraActor> HomeCamera;
    UPROPERTY(Transient)
    TObjectPtr<AActor> ParkedCar;
    UPROPERTY(Transient)
    TObjectPtr<class USceneCaptureComponent2D> MenuCapture;
    TWeakObjectPtr<AActor> PreviewCourt;
    FPaddleGraphicsChoice PreviewGraphics;
    void ReleaseMenuPreview();
    bool bMenuGamepad = false;
    bool bPlayStation = false;
    TSharedPtr<class FPaddlePlayStation> PlayStation;
    TArray<FKey> KeyboardBindings;
    FKey PendingConflict;
    void ApplyKeyboard();
    void SaveKeyboard(TArray<FKey> Keys);
    void BindKeyboard(FKey Key);
#if WITH_DEV_AUTOMATION_TESTS
    int32 PreviewCaptures = 0;
#endif
    UPROPERTY(Transient)
    TObjectPtr<class UPaddleAudio> Ambience;
    void StartMenuAudio();
    void PlayMenuConfirm();
    void BuildParkedCar();
    void UpdateOrbit(float Delta);
    void LeaveHome(bool bDuel);
    void HandleHomeInput(const FInputKeyEventArgs& Args);
    void RequestExit(EExit Destination);
    void ToggleControlsMenu();
    void SetMenuVisible(bool bVisible);
    void HandleMenuInput(const FInputKeyEventArgs& Args);
    void BeginBindingCapture();
    void CaptureBinding(const FInputKeyEventArgs& Args);
    // The first half holds primary controller inputs, the second holds alternates.
    int32 GamepadSlot(int32 Row) const { return Row + (BindingDevice == EDevice::AlternateGamepad ? ControlCount : 0); }
    float ReadGamepadKey(EPaddleControl Control, const FKey& Key, bool bAirborne) const;
    bool SaveBindings(TArray<FKey> NewBindings);
    bool CanApplyVideo() const;
    bool CanApplyGraphics() const;
    // Applies the active style's graphics choice: the style's own detail, then the engine quality levels.
    void ApplyVideo(bool bResize);
    void RefreshFrameLimit();
    void OnFocusChanged(bool bActive);
    void OnWindowMoved(TSharedRef<SWindow> Window);
    void ApplyDisplayMode();
    void ApplyRenderScale();
    void LoadSettings();
    TArray<FIntPoint> GetResolutionOptions() const;
    FIntPoint GetOutputResolution() const;
    void ValidateResolution();
    bool bFocused = true;
    // Replaces the monitor's modes in tests.
    TArray<FIntPoint> ModeOverride;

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
    bool bFreePlayPause = false;
    int32 PauseChoice = 0;
    UPROPERTY(Transient)
    TArray<TObjectPtr<class UTexture2D>> CourtImages;
    bool bPickingCourt = false;
    int32 CourtChoice = 0;
    EPaddleMap OriginalMap = EPaddleMap::Standard;
    EPaddleVisualStyle OriginalScenery = EPaddleVisualStyle::Stadium;
    FPaddleParkSettings OriginalPark;
    uint32 ParkSeed = 0;
    void OpenCourtPicker();
    void HandleCourtInput(FKey Key);
    bool PreviewSelection(EPaddleMap Map, EPaddleVisualStyle Scenery, const FPaddleParkSettings& Park);
    void CloseCourtPicker(bool bApply, bool bPlay);
    void BackFromSettings();
    bool bCapturingBinding = false;
};

static_assert(APaddlePlayerController::SectionOf(APaddlePlayerController::ControlCount - 1) == APaddlePlayerController::ControlsTab
    && APaddlePlayerController::SectionOf(APaddlePlayerController::DotRow) == APaddlePlayerController::CameraTab
    && APaddlePlayerController::SectionOf(APaddlePlayerController::VibrationRow) == APaddlePlayerController::ControllerTab
    && APaddlePlayerController::SectionOf(APaddlePlayerController::GrassRow) == APaddlePlayerController::VideoTab
    && APaddlePlayerController::SectionOf(APaddlePlayerController::KickoffRoleRow) == APaddlePlayerController::InterfaceTab
    && APaddlePlayerController::SectionOf(APaddlePlayerController::MusicRow) == APaddlePlayerController::AudioTab);

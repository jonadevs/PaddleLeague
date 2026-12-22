#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PaddleCourtQuery.h"
#include "PaddleStyle.h"
#include "PaddleLobby.h"
#include "PaddleMatchStats.h"
#include "PaddleReplay.h"
#include "PaddleReconnect.h"
#include "PaddleChallenges.h"
#include "PaddleWarmup.h"
#include "PaddleGameMode.generated.h"

class APaddleArena;
class APaddleBall;
class APaddleCar;
class APaddleCourtStyle;
struct FPaddleSightFade;
class FPaddleStepCallback;
struct FPaddleControls;
struct FPaddleStepInput;
namespace Chaos { class FCollisionContactModifier; }

UENUM()
enum class EDuelPhase : uint8 { Training, Countdown, Kickoff, Playing, Goal, Replay, Finished };

// What one match did, step by step, to check that the same match plays out the same way.
struct FPaddleMatchTrace
{
    int64 Steps = 0;                 // match steps so far, not counting the wait for a kickoff to arrive
    uint32 Hash = 0;                 // of the position, rotation and velocities of every body at every match step
    TArray<uint32> HashEachSecond;   // the hash after every 120 steps
    TArray<FString> Events;          // goals, kickoffs, demolitions and respawns, each with its step
    // For tests: every body's state at every match step, 3 x 13 values per step, to find where two matches part.
    static constexpr int32 ValuesPerStep = 39;
    bool bKeepStates = false;
    TArray<double> States;
};

enum class EPaddleLesson : uint8 { Off, Steer, Camera, Boost, Jump, Flip, Goal, Rebound };

UCLASS()
class APaddleGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    APaddleGameMode();
    static const FVector BallStart;
    static const FTransform CarStart;

    void StartPlay() override;
    void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& Error) override;
    void Logout(AController* Exiting) override;
    void GuestLeaving(APlayerController* Sender);
    bool RemoveLobbyGuest(APlayerController* Sender, int32 Target, uint32 Revision);
    void LanReady(APlayerController* Sender, const FGuid& Match, bool bRematch);
    void SendQuickChat(APlayerController* Sender, uint8 Id, uint32 Revision);
    void LobbyAction(APlayerController* Sender, EPaddleLobbyAction Action, uint32 Revision, const FString& Text,
        int32 Option = INDEX_NONE);
    bool IsLan() const { return bLan; }
    void RestartPlayer(AController* NewPlayer) override;
    void ResetPractice(APaddleCar& Car);
    // Free Play's boost rule: unlimited when the player's saved choice says so. Duels, LAN, lessons and drills keep theirs.
    void ApplyBoostRule();
    bool IsFreePlayGoalPending() const { return bFreePlayResetPending; }
    FPaddleChallenges Challenges;
    bool StartGuidedPractice(EPaddleDrill Drill = EPaddleDrill::None);
    bool InGuidedPractice() const { return InTutorial() || Challenges.InProgress(); }
    bool AdvanceTutorial();
    EPaddleLesson GetLesson() const { return Lesson; }
    bool InTutorial() const { return Lesson != EPaddleLesson::Off; }
    bool LessonScored() const { return bLessonScored; }
    bool ReboundReady() const { return bRebounded; }
    void StartDuel();
    void SkipIntroduction();
    void ReturnToTraining();
    APaddleCar* GetRivalCar() const { return Drivers[1].Get(); }
    APaddleCar* GetBot() const { return bLan ? nullptr : Drivers[1].Get(); }
    EDuelPhase GetPhase() const { return Phase; }
    bool IsDuel() const { return Phase != EDuelPhase::Training; }
    static bool IsLivePhase(EDuelPhase InPhase) { return InPhase == EDuelPhase::Kickoff || InPhase == EDuelPhase::Playing; }
    // The lobby warm-up. Never true together with IsDuel.
    bool IsWarmup() const { return !IsDuel() && Warmup.IsRunning(); }
    bool IsLivePlay() const { return (!bLan && !IsDuel()) || IsWarmup() || IsLivePhase(Phase); }
    bool CanDrive() const { return IsLivePlay() || Phase == EDuelPhase::Goal; }
    bool IsOvertime() const { return bOvertime; }
    int32 GetBlueGoals() const { return BlueGoals; }
    const FPaddleMatchStats& GetMatchStats() const { return MatchTracker.Stats; }
    int32 GetOrangeGoals() const { return OrangeGoals; }
    // Offline tests and training refer to the two scores by driver.
    int32 GetPlayerGoals() const { return BlueGoals; }
    int32 GetBotGoals() const { return OrangeGoals; }
    bool PlayerScoredLast() const { return bBlueScored; }
    double GetClock() const { return Clock; }
    double GetPhaseTime() const;
    uint8 GetKickoffLeads() const { return KickoffLeads; }
    const FPaddleReplayPlan& ReplayPlan() const { return Replay; }
    uint32 ReplayStep() const { return uint32(RuleSteps); }
    void VoteReplay(APlayerController* Sender, const FGuid& Match, int32 Goals);
    static constexpr double GoalSeconds = 1.75;
    FVector GetGoalCrossing() const { return GoalCrossing; }
    double GoalAge() const;
    const APaddleArena* GetArena() const { return Arena.Get(); }
    APaddleArena* GetArena() { return Arena.Get(); }
    bool CycleMap(int32 Direction);
    void SetParkSettings(const FPaddleParkSettings& Settings);
    bool SetCourt(EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Settings, EPaddleVisualStyle Wanted, const FPaddleGraphicsDetail& Detail);
    APaddleBall* GetBall() { return Ball.Get(); }
    const APaddleBall* GetBall() const { return Ball.Get(); }

    // The style a session starts in, unless -PaddleStyle=<name> asks for another.
    static constexpr EPaddleVisualStyle DefaultVisualStyle = EPaddleVisualStyle::Stadium;
    // The active visual style (PaddleCourtStyle.h) and its sight fade, which the player controller drives.
    APaddleCourtStyle* GetStyle() const { return Style.Get(); }
    FPaddleSightFade* GetSightFade() const;
    // Builds the style and swaps it in: the old fade is restored, the cars and the ball are reskinned and the old
    // style is destroyed. Only visuals change, so this works at any time, also in a paused match. Returns false
    // and keeps the current style if the new one isn't available or an asset fails to load.
    bool SetVisualStyle(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail = FPaddleGraphicsDetail());
    int32 GetGoalsScored() const { return GoalsScored; }
    float GoalAnnouncementOpacity() const;
    // The player car hands over its controls once per frame, for the physics steps of that frame.
    void SubmitStepInput(const FPaddleControls& Player);
    // One fixed physics step for the whole match, in a fixed order. The match rules are part of it.
    void RunStep(double DeltaTime, const FPaddleStepInput& Input);
    // Inside the same step's solve: the car, ball and court contact rules.
    void ModifyContacts(Chaos::FCollisionContactModifier& Modifier);
    // After the same step's solve: velocity caches and limits, supersonic, cooldowns (the reference's post tick).
    void FinishStep(double DeltaTime);
    // Kickoff spots and respawn spots are drawn from this seed, so a match with the same inputs plays the same way.
    void SetMatchSeed(int32 Seed) { MatchSeed = Seed; }
    static constexpr int32 DefaultMatchSeed = 7841;
    // The scoring rule, the five kickoff spots and the four respawn spots (actor transforms), for checks.
    static bool IsBallScored(const FVector& Location, EPaddleMap Map = EPaddleMap::Standard);
    static FTransform KickoffPlacement(int32 Index, bool bOrange);
    static FTransform RespawnPlacement(int32 Index, bool bOrange);
    static constexpr int32 KickoffCount = 5;
    static constexpr int32 RespawnCount = 4;
    const FPaddleCourtQuery& GetCourt() const { return Court; }
    // Runs a scripted scenario from the next physics step on (PaddleScript.h). Tests only.
    void RunScript(const TSharedRef<struct FPaddleScript>& Script);
    // A second car for scripted scenarios, outside a duel. Removed again by ReturnToTraining.
    APaddleCar* SpawnRival(const FTransform& Start, int32 Seat = 1);
    const FPaddleMatchTrace& GetMatchTrace() const { return Trace; }

protected:
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void Tick(float DeltaSeconds) override;

private:
    friend class APaddleLanState; // Publishes series results in all builds.
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleDuelTest;
    friend class FPaddleResultViewsTest;
    friend class FPaddleCinemaTest;
    friend class FPaddleRepeatableMatchTest;
    friend struct FPaddleChampionshipDriver;
#endif
    APaddleCar* GetPlayerCar() const;
    void TickTutorial(APaddleCar& Car, bool bScored);
    void EndGuidedPractice();
    EPaddleLesson Lesson = EPaddleLesson::Off;
    EPaddleMap PreviousMap = EPaddleMap::Standard;
    uint32 PreviousSeed = 0;
    bool bLessonScored = false;
    bool bFeedStarted = false;
    bool bRebounded = false;
    bool bSawFlip = false;
    // The match rules, once per physics step, judged from the bodies themselves.
    void StepDuel(APaddleCar& Car, APaddleCar& Rival, APaddleBall& StepBall);
    void StepRespawn(APaddleCar& Car);
    void RecordStep(const APaddleCar& Car, const APaddleCar& Rival, const APaddleBall& StepBall);
    void AddEvent(const FString& Event);
    // A countdown follows, and the next step puts everyone on their kickoff spots.
    void RequestKickoff();
    void EndRegulation();
    // Inside the step: cars and ball to their kickoff spots, pads refilled.
    void PlaceKickoff(APaddleBall& StepBall);
    // Every pad available again, shown at once.
    void ResetBoostPads();
    EDuelPhase Phase = EDuelPhase::Training;
    int32 PhaseSteps = 0;
    // The next step places the kickoff. Placing it there, rather than from a game frame, leaves nothing of
    // what came before that the two threads' timing could have changed.
    bool bKickoffPending = false;
    uint8 KickoffLeads = 0;
    void AssignKickoff(int32 Seat);
    bool bReshuffleAfterGoal = false;
    void RegeneratePark();
    // Steps since the last kickoff arrived (or since play began in training). Pad and touch timers use it, so
    // their exact values don't depend on how long the session ran before the match.
    int64 RuleSteps = 0;
    FPaddleReplayPlan Replay;
    int64 LiveStart = 0;
    FPaddleMatchTracker MatchTracker;
    double LastBallVz = 0.0;
    int32 MatchSeed = DefaultMatchSeed;
    FRandomStream MatchRandom{DefaultMatchSeed};
    FPaddleMatchTrace Trace;
    double Clock = 300;
    bool bOvertime = false;
    bool bBlueScored = false;
    int32 BlueGoals = 0;
    int32 OrangeGoals = 0;

    UPROPERTY()
    TObjectPtr<APaddleCar> Drivers[4];
    bool bLan = false;
    TWeakObjectPtr<AController> Controllers[4];
    FPaddleGuestSeat GuestSeats[4];
    TWeakObjectPtr<APlayerController> RemovingGuest;
    double RemoveDeadline = 0.;
    int32 AvailableSeat(const FString& Address) const;
    void UpdateSeries(class APaddleLanState& State, float DeltaSeconds);
    void AdvanceGame(class APaddleLanState& State);
    float BreakRemaining = 0.f;
    bool bResumeResults = false;
    int32 SeatFor(const AController* Player) const;
    struct FPaddleBodies MatchBodies() const;
    void ReleaseSeat(class APaddleLanState& State);
    // Lobby warm-up (PaddleWarmup.cpp). It keeps its own state and never touches the match rules.
    FPaddleWarmup Warmup;
    uint8 WarmupDrivers = 0;      // seats whose controls count
    uint8 WarmupPlaces = 0xF;     // seats the next warm-up step puts on a starting spot
    bool bWarmupBall = true;      // the same for the ball
    uint8 Arriving = 0;           // guests who have not loaded the lobby yet
    void UpdateWarmup(class APaddleLanState& State);
    // One seat, or every car and the ball after a court change.
    void PlaceWarmup(int32 Seat = INDEX_NONE);
    void StepWarmup(const struct FPaddleBodies& Bodies);
    static bool IsOutsideArena(const FVector& Location);
    void CheckReservation();

    int32 GoalsScored = 0;
    double GoalAnnouncementUntil = 0.0;
    bool bFreePlayResetPending = false;
    FVector GoalCrossing = FVector::ZeroVector;

    UPROPERTY()
    TObjectPtr<APaddleArena> Arena;

    UPROPERTY()
    TObjectPtr<APaddleBall> Ball;

    UPROPERTY()
    TObjectPtr<APaddleCourtStyle> Style;

    FPaddleCourtQuery Court;
    FCriticalSection ScriptLock;
    TSharedPtr<struct FPaddleScript> PendingScript;
    TSharedPtr<struct FPaddleScript> ActiveScript;
    // Inside the step: hands over a new script, records the last step and gives this step's controls.
    void StepScript(APaddleCar* Car, APaddleCar* Rival, APaddleBall* StepBall);
    FPaddleStepCallback* StepCallback = nullptr;
};

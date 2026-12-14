#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PaddleCourtQuery.h"
#include "PaddleGameMode.generated.h"

class APaddleArena;
class APaddleBall;
class APaddleCar;
class FPaddleStepCallback;
struct FPaddleControls;
struct FPaddleStepInput;

enum class EDuelPhase { Training, Countdown, Kickoff, Playing, Goal, Finished };

UCLASS()
class APaddleGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    APaddleGameMode();

    void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    void RestartPlayer(AController* NewPlayer) override;
    void ResetPractice(APaddleCar& Car);
    void StartDuel();
    void ReturnToTraining();
    APaddleCar* GetBot() const { return Bot.Get(); }
    EDuelPhase GetPhase() const { return Phase; }
    bool IsDuel() const { return Phase != EDuelPhase::Training; }
    bool CanDrive() const { return !IsDuel() || Phase == EDuelPhase::Kickoff || Phase == EDuelPhase::Playing; }
    bool IsOvertime() const { return bOvertime; }
    int32 GetPlayerGoals() const { return PlayerGoals; }
    int32 GetBotGoals() const { return BotGoals; }
    bool PlayerScoredLast() const { return bPlayerScored; }
    double GetClock() const { return Clock; }
    double GetPhaseTime() const { return PhaseTime; }
    const APaddleArena* GetArena() const { return Arena.Get(); }
    APaddleArena* GetArena() { return Arena.Get(); }
    APaddleBall* GetBall() { return Ball.Get(); }
    const APaddleBall* GetBall() const { return Ball.Get(); }
    int32 GetGoalsScored() const { return GoalsScored; }
    bool IsGoalAnnouncementVisible() const;
    // The player car hands over its controls once per frame, for the physics steps of that frame.
    void SubmitStepInput(const FPaddleControls& Player);
    // One fixed physics step for the whole match, in a fixed order.
    void RunStep(double DeltaTime, double SimTime, const FPaddleStepInput& Input);

protected:
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void Tick(float DeltaSeconds) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPaddleDuelTest;
#endif
    APaddleCar* GetPlayerCar() const;
    void SetUpKickoff(APaddleCar& Car);
    void EndRegulation(APaddleCar& Car);
    void UpdateDuel(APaddleCar& Car, double Delta);
    void UpdateRespawn(APaddleCar& Car, const APaddleCar& Other);
    EDuelPhase Phase = EDuelPhase::Training;
    double PhaseTime = 0;
    double Clock = 300;
    bool bOvertime = false;
    bool bPlayerScored = false;
    int32 PlayerGoals = 0;
    int32 BotGoals = 0;

    UPROPERTY()
    TObjectPtr<APaddleCar> Bot;

    int32 GoalsScored = 0;
    double GoalAnnouncementUntil = 0.0;

    UPROPERTY()
    TObjectPtr<APaddleArena> Arena;

    UPROPERTY()
    TObjectPtr<APaddleBall> Ball;

    FPaddleCourtQuery Court;
    FPaddleStepCallback* StepCallback = nullptr;
};

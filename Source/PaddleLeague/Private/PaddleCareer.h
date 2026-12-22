#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PaddleMatchStats.h"
#include "PaddleCareer.generated.h"

struct FPaddleScore;
struct FPaddleLobby;

UENUM()
enum class EPaddleCareerMode : uint8 { All, Singles, Doubles, Bot, WithBots, Uneven, Count };

USTRUCT()
struct FPaddleCareerMatch
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid Id;
    UPROPERTY()
    FDateTime Played;
    UPROPERTY()
    EPaddleCareerMode Mode = EPaddleCareerMode::All;
    UPROPERTY()
    EPaddleMap Map = EPaddleMap::Standard;
    UPROPERTY()
    int32 ForGoals = 0;
    UPROPERTY()
    int32 Against = 0;
    UPROPERTY()
    bool bOvertime = false;
    UPROPERTY()
    bool bMvp = false;
    UPROPERTY()
    FPaddlePlayerStats Stats;

    bool Won() const { return ForGoals > Against; }
};

USTRUCT()
struct FPaddleCareerTable
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Wins = 0;
    UPROPERTY()
    int32 Losses = 0;
    UPROPERTY()
    int32 Streak = 0;
    UPROPERTY()
    int32 BestStreak = 0;
    UPROPERTY()
    int32 Mvps = 0;
    UPROPERTY()
    FPaddlePlayerStats Totals;
    UPROPERTY()
    TArray<FPaddleCareerMatch> Recent;

    int32 Games() const { return Wins + Losses; }
    int32 WinRate() const { return Games() ? FMath::RoundToInt(100. * Wins / Games()) : 0; }
    FString HomeDetail() const;
    void Add(const FPaddleCareerMatch& Match);
};

USTRUCT()
struct FPaddleCareerProfile
{
    GENERATED_BODY()

    UPROPERTY()
    FString Name = TEXT("Player 1");
    // Names other saves of this profile, such as its championship. Empty until something needs it.
    UPROPERTY()
    FGuid Id;
    // All matches has its own chronological streak and history across modes.
    UPROPERTY()
    FPaddleCareerTable Tables[6];
};

// A comparison with the all-matches table immediately before the final whistle.
// Only this session can know what the old records were. Never infer them from
// the 12 most recent matches on a reload or a reconnect.
struct FPaddleCareerRecap
{
    FGuid MatchId;
    FString Highlight;
    FString Detail;
    FString Progress;
    FString ProgressDetail;
    bool bFaster = false;
    bool bLongerStreak = false;

    static FPaddleCareerRecap Make(const FPaddleCareerTable& Table, int32 PreviousSpeed, int32 PreviousStreak);
};

UCLASS()
class UPaddleCareerSave : public USaveGame
{
    GENERATED_BODY()

public:
    static UPaddleCareerSave* Load(const FString& SlotName);
    bool Store();
    bool SetName(const FString& Text, bool bNew);
    // Gives the active profile a stored Id. False if it can't be saved.
    bool Identify();
    bool Record(const FPaddleScore& Score, int32 Seat, const FPaddleLobby* Lobby, EPaddleMap Map);
    const FPaddleCareerProfile& Current() const { return Profiles[Active]; }
    const FPaddleCareerRecap* RecapFor(const FGuid& Match) const;

    UPROPERTY()
    TArray<FPaddleCareerProfile> Profiles;
    UPROPERTY()
    int32 Active = 0;

    FString Slot;
    bool bReadOnly = false;
    bool bSaveFailed = false;

private:
    FPaddleCareerRecap Recap;
};

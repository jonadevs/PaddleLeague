#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PaddleMap.h"
#include "PaddleSeason.h"
#include "PaddleStyle.h"
#include "PaddleChampionship.generated.h"

struct FPaddleRival;

// One slot per Career profile, so a damaged file never costs another player their season.
UCLASS()
class UPaddleChampionshipSave : public USaveGame
{
    GENERATED_BODY()

public:
    // 1: the first release, rounds only.
    static constexpr int32 CurrentVersion = 1;
    UPROPERTY()
    FPaddleSeason Season;

    // The file is a magic number, the version, a checksum and then the save game. Unreal's own loader crashes on
    // scrambled bytes, so nothing reaches it before the checksum fits. Later versions must keep this header.
    static TArray<uint8> Pack(const FPaddleSeason& Season, int32 Version = CurrentVersion);
    // Null when the bytes are damaged or come from a newer version. Version stays INDEX_NONE when damaged.
    static UPaddleChampionshipSave* Unpack(const TArray<uint8>& Bytes, int32& Version);
};

// The active profile's season and the match being played for it. Owned by the player controller.
UCLASS()
class UPaddleChampionship : public UObject
{
    GENERATED_BODY()

public:
    enum class EFile : uint8 { None, Season, Unreadable, Newer };

    static const TCHAR* DefaultSlot() { return TEXT("PaddleChampionship"); }
    // Loads this profile's season. An empty base keeps seasons in memory only. Does nothing for the profile
    // already open, or while a match is under way.
    void Open(const FString& BaseSlot, const FGuid& Profile);
    EFile File() const { return State; }
    bool HasSeason() const { return State == EFile::Season; }
    const FPaddleSeason& Season() const { return Current; }
    bool SaveFailed() const { return bSaveFailed; }
    // Replaces any season. A file this build can't read is copied to <slot>_Backup first.
    bool Start(EPaddleBotLevel Level, int32 Seed);
    bool Store();

    // The next round's match, from choosing Play until the player is back in the championship. Only Record changes
    // the season, so leaving or closing the game in between leaves the round to be played again.
    bool Prepare();
    const FPaddleRival* Kickoff(const FGuid& Match);
    bool Record(const FGuid& Match, int32 For, int32 Against, bool bOvertime);
    bool EndMatch();
    bool InMatch() const { return Stage != EStage::Idle; }
    int32 MatchRound() const { return PlayingRound; }
    // Computed once when this round settles, using the same table as Standings.
    const FString& RoundSummary() const { return Summary; }
    const FPaddleRival* Rival() const;

    // The player's own court, put back on leaving the championship.
    struct FCourt
    {
        bool bBorrowed = false;
        EPaddleMap Map = EPaddleMap::Standard;
        uint32 Seed = 0;
        FPaddleParkSettings Park;
        EPaddleVisualStyle Scenery = EPaddleVisualStyle::Stadium;
    };
    FCourt Court;

private:
    enum class EStage : uint8 { Idle, Prepared, Playing, Recorded };
    EFile State = EFile::None;
    EStage Stage = EStage::Idle;
    FPaddleSeason Current;
    FString Slot;
    FGuid Owner;
    FGuid MatchId;
    int32 PlayingRound = 0;
    int32 PlayingRival = 1;
    FString Summary;
    bool bOpened = false;
    bool bSaveFailed = false;
};

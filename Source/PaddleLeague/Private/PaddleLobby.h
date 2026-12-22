#pragma once

#include "CoreMinimal.h"
#include "PaddleStyle.h"
#include "PaddleBot.h"
#include "PaddleMap.h"
#include "PaddleLobby.generated.h"

UENUM()
enum class EPaddleRotation : uint8 { Fixed, Random, Vote };

UENUM()
enum class EPaddleLobbyAction : uint8
{
    Loaded, Ready, Unready, SwapTeams, Rename, Arena, Duration, Boost, Map, Release, Format, BrowseCar, EquipCar, Replays, Difficulty, AddBot, RemoveBot,
    SeriesLength, Rotation, BreakTime, TeamRotation,
    WarmUp, Drive, Park
};

USTRUCT()
struct FPaddleSeat
{
    GENERATED_BODY()

    UPROPERTY()
    FString Name;
    UPROPERTY()
    bool bOrange = false;
    UPROPERTY()
    bool bBot = false;
    UPROPERTY()
    bool bLoaded = false;
    UPROPERTY()
    bool bReady = false;
    UPROPERTY()
    int32 Ping = -1;
    UPROPERTY()
    FName CarModel;
    UPROPERTY()
    bool bChoosingCar = false;
    // On the pitch in the lobby warm-up (PaddleWarmup.h). False in the lobby panel and in every match.
    UPROPERTY()
    bool bDriving = false;
};

// The server assigns stable seats. A vacant slot has an empty name so that
// disconnecting a guest never renumbers another player's car or votes.
USTRUCT()
struct FPaddleLobby
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FPaddleSeat> Players;
    UPROPERTY()
    uint32 Revision = 0;
    UPROPERTY()
    uint8 Arena = 0;
    UPROPERTY()
    EPaddleMap Map = EPaddleMap::Standard;
    // The host changes the seed between rounds without invalidating the ready votes.
    UPROPERTY()
    uint32 LayoutSeed = 0;
    UPROPERTY()
    FPaddleParkSettings Park;
    UPROPERTY()
    int32 Minutes = 5;
    UPROPERTY()
    bool bUnlimited = false;
    UPROPERTY()
    bool bReplays = true;
    UPROPERTY()
    bool bResuming = false;

    UPROPERTY()
    bool bDoubles = false;

    UPROPERTY()
    bool bUneven = false;
    UPROPERTY()
    EPaddleBotLevel Difficulty = EPaddleBotLevel::Amateur;

    UPROPERTY()
    int32 BestOf = 1;
    UPROPERTY()
    EPaddleRotation Rotation = EPaddleRotation::Fixed;
    UPROPERTY()
    int32 BreakSeconds = 20;
    UPROPERTY()
    bool bShuffle = false;
    UPROPERTY()
    bool bAdvancing = false;
    // The host's choice whether players may drive on the court while the seats fill.
    UPROPERTY()
    bool bWarmup = true;

    int32 Driving() const;
    void ParkDrivers() { for (auto& Player : Players) Player.bDriving = false; }
    void ShuffleTeams();
    int32 Capacity() const { return bUneven ? 3 : bDoubles ? 4 : 2; }
    int32 TeamSize(bool Orange) const;
    bool CanAddBot(bool Orange) const;
    bool Human(int32 Seat) const { return Occupied(Seat) && !Players[Seat].bBot; }
    uint8 HumanMask() const;
    int32 Humans() const { return int32(FMath::CountBits64(HumanMask())); }
    bool Occupied(int32 Seat) const { return Players.IsValidIndex(Seat) && !Players[Seat].Name.IsEmpty(); }
    bool CanRemove(int32 Target, uint32 Seen) const
    {
        return !bAdvancing && !bResuming && Target > 0 && Target < Capacity() && Occupied(Target) && Seen == Revision;
    }
    int32 Count() const;
    void Connect(int32 Seat);
    void DisconnectGuest(int32 Seat = 1);
    void ResetReady();
    static int32 OptionCount(EPaddleLobbyAction Action);
    int32 CurrentOption(EPaddleLobbyAction Action) const;
    static FString OptionLabel(EPaddleLobbyAction Action, int32 Option);
    bool Apply(int32 Seat, EPaddleLobbyAction Action, uint32 Seen, const FString& Text = {}, int32 Option = INDEX_NONE);
    bool CanStart() const;
    static FString CleanName(const FString& Text);
};

#pragma once

#include "CoreMinimal.h"
#include "PaddleStyle.h"
#include "PaddleMap.h"
#include "PaddleLobby.generated.h"

UENUM()
enum class EPaddleLobbyAction : uint8
{
    Loaded, Ready, Unready, SwapTeams, Rename, Arena, Duration, Boost, Return, Map, Release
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
    bool bLoaded = false;
    UPROPERTY()
    bool bReady = false;
    UPROPERTY()
    int32 Ping = -1;
};

// Players keep their seat when switching teams. The active 1v1 rules admit
// exactly two seats. Neither the UI nor the RPC accepts a player-supplied slot.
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
    bool bResuming = false;

    void Connect(int32 Seat);
    void DisconnectGuest();
    void ResetReady();
    bool Apply(int32 Seat, EPaddleLobbyAction Action, uint32 Seen, const FString& Text = {});
    bool CanStart() const;
    static FString CleanName(const FString& Text);
};

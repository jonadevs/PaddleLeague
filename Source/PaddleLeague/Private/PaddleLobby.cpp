#include "PaddleLobby.h"

void FPaddleLobby::Connect(int32 Seat)
{
    if (Seat != Players.Num() || Seat > 1) return;
    auto& Player = Players.AddDefaulted_GetRef();
    Player.Name = Seat ? TEXT("Player 2") : TEXT("Player 1");
    Player.bOrange = Seat && !Players[0].bOrange;
    ResetReady();
}

void FPaddleLobby::DisconnectGuest()
{
    if (Players.Num() > 1) Players.SetNum(1);
    ResetReady();
}

void FPaddleLobby::ResetReady()
{
    ++Revision;
    for (auto& Player : Players)
    {
        Player.bReady = false;
        Player.bLoaded = false;
    }
}

FString FPaddleLobby::CleanName(const FString& Text)
{
    FString Name;
    for (TCHAR C : Text)
    {
        if (Name.Len() >= 16) break;
        if (FChar::IsAlnum(C) || C == '-' || C == '_' || C == ' ') Name.AppendChar(C);
    }
    return Name.TrimStartAndEnd();
}

bool FPaddleLobby::Apply(int32 Seat, EPaddleLobbyAction Action, uint32 Seen, const FString& Text)
{
    if (!Players.IsValidIndex(Seat) || Seen != Revision) return false;
    if (bResuming && Action != EPaddleLobbyAction::Loaded && Action != EPaddleLobbyAction::Ready &&
        Action != EPaddleLobbyAction::Unready && Action != EPaddleLobbyAction::Rename) return false;
    auto& Player = Players[Seat];
    switch (Action)
    {
    case EPaddleLobbyAction::Loaded:
        Player.bLoaded = true;
        return true;
    case EPaddleLobbyAction::Ready:
    case EPaddleLobbyAction::Unready:
        if (!Player.bLoaded) return false;
        Player.bReady = Action == EPaddleLobbyAction::Ready;
        return true;
    case EPaddleLobbyAction::Rename:
    {
        if (Text.Len() > 16) return false;
        const FString Name = CleanName(Text);
        if (Name.IsEmpty()) return false;
        Player.Name = Name;
        return true;
    }
    case EPaddleLobbyAction::SwapTeams:
        for (auto& Other : Players) Other.bOrange = !Other.bOrange;
        break;
    case EPaddleLobbyAction::Arena:
        if (Seat != 0) return false;
        Arena = (Arena + 1) % static_cast<int32>(EPaddleVisualStyle::Count);
        break;
    case EPaddleLobbyAction::Map:
        if (Seat != 0) return false;
        Map = PaddleMap::Cycle(Map);
        LayoutSeed = Map == EPaddleMap::Reshuffle ? FMath::Rand() : 0;
        break;
    case EPaddleLobbyAction::Duration:
        if (Seat != 0) return false;
        Minutes = Minutes == 5 ? 10 : Minutes == 10 ? 3 : 5;
        break;
    case EPaddleLobbyAction::Boost:
        if (Seat != 0) return false;
        bUnlimited = !bUnlimited;
        break;
    default: return false;
    }
    // A ready vote only applies to the exact settings and sides the driver saw.
    ResetReady();
    return true;
}

bool FPaddleLobby::CanStart() const
{
    return Players.Num() == 2 && Players[0].bOrange != Players[1].bOrange &&
        Players[0].bLoaded && Players[1].bLoaded && Players[0].bReady && Players[1].bReady;
}

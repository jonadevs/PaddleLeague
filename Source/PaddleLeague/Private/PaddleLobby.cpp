#include "PaddleLobby.h"

int32 FPaddleLobby::Count() const
{
    int32 Result = 0;
    for (const auto& Player : Players) Result += !Player.Name.IsEmpty();
    return Result;
}

void FPaddleLobby::Connect(int32 Seat)
{
    if (Seat < 0 || Seat >= Capacity() || Occupied(Seat)) return;
    if (Players.Num() <= Seat) Players.SetNum(Seat + 1);
    auto& Player = Players[Seat];
    int32 Balance = 0;
    for (const auto& Other : Players)
        if (!Other.Name.IsEmpty()) Balance += Other.bOrange ? -1 : 1;
    Player.bOrange = Balance == 0 ? Players[0].bOrange : Balance > 0;
    Player.Name = FString::Printf(TEXT("Player %d"), Seat + 1);
    ResetReady();
}

void FPaddleLobby::DisconnectGuest(int32 Seat)
{
    if (Seat <= 0 || !Occupied(Seat)) return;
    Players[Seat] = {};
    while (!Players.IsEmpty() && Players.Last().Name.IsEmpty()) Players.Pop();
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
    if (!Occupied(Seat) || Seen != Revision) return false;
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
    {
        // Swap with the next opponent, keeping both teams within capacity.
        for (int32 Offset = 1; Offset < Capacity(); ++Offset)
        {
            const int32 Other = (Seat + Offset) % Capacity();
            if (!Occupied(Other) || Players[Other].bOrange == Player.bOrange) continue;
            Players[Other].bOrange = Player.bOrange;
            break;
        }
        Player.bOrange = !Player.bOrange;
        break;
    }
    case EPaddleLobbyAction::Format:
        if (Seat != 0 || Players.Num() > 2) return false;
        bDoubles = !bDoubles;
        if (!bDoubles && Occupied(1)) Players[1].bOrange = !Players[0].bOrange;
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
    if (Players.Num() != Capacity()) return false;
    int32 Orange = 0;
    for (const auto& Player : Players)
    {
        if (Player.Name.IsEmpty() || !Player.bLoaded || !Player.bReady) return false;
        Orange += Player.bOrange;
    }
    return Orange * 2 == Capacity();
}

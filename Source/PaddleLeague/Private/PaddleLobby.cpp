#include "PaddleLobby.h"
#include "PaddleSkins.h"

int32 FPaddleLobby::Count() const
{
    int32 Result = 0;
    for (const auto& Player : Players) Result += !Player.Name.IsEmpty();
    return Result;
}

int32 FPaddleLobby::Driving() const
{
    int32 Result = 0;
    for (int32 I = 0; I < Players.Num(); ++I) Result += Human(I) && Players[I].bDriving;
    return Result;
}

int32 FPaddleLobby::TeamSize(bool Orange) const
{
    int32 Size = 0;
    for (const auto& Player : Players)
        Size += !Player.Name.IsEmpty() && Player.bOrange == Orange;
    return Size;
}

bool FPaddleLobby::CanAddBot(bool Orange) const
{
    return !bAdvancing && !bResuming && Human(0) && Count() < Capacity() && TeamSize(Orange) < (bDoubles ? 2 : 1);
}

uint8 FPaddleLobby::HumanMask() const
{
    uint8 Mask = 0;
    for (int32 I = 0; I < Capacity(); ++I)
        if (Human(I)) Mask |= 1 << I;
    return Mask;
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

void FPaddleLobby::ShuffleTeams()
{
    if (!bShuffle || BestOf != 1 || Count() != Capacity()) return;
    // Trade one seat on each side so every rematch changes the pairing.
    TArray<int32> Blue, Orange;
    for (int32 I = 0; I < Capacity(); ++I)
        (Players[I].bOrange ? Orange : Blue).Add(I);
    if (Blue.IsEmpty() || Orange.IsEmpty()) return;
    Players[Blue[FMath::RandHelper(Blue.Num())]].bOrange = true;
    Players[Orange[FMath::RandHelper(Orange.Num())]].bOrange = false;
}

void FPaddleLobby::ResetReady()
{
    ++Revision;
    for (auto& Player : Players)
    {
        Player.bReady = Player.bLoaded = Player.bBot;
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

namespace
{
    constexpr int32 MatchMinutes[] = {3, 5, 10};
}

int32 FPaddleLobby::OptionCount(EPaddleLobbyAction Action)
{
    switch (Action)
    {
    case EPaddleLobbyAction::Arena: return int32(EPaddleVisualStyle::Count);
    case EPaddleLobbyAction::Map: return int32(EPaddleMap::Count);
    case EPaddleLobbyAction::Duration: return UE_ARRAY_COUNT(MatchMinutes);
    case EPaddleLobbyAction::SeriesLength: return 4;
    case EPaddleLobbyAction::TeamRotation: return 2;
    case EPaddleLobbyAction::Rotation:
    case EPaddleLobbyAction::BreakTime:
    case EPaddleLobbyAction::Format: return 3;
    case EPaddleLobbyAction::Difficulty: return int32(EPaddleBotLevel::Count);
    case EPaddleLobbyAction::Replays:
    case EPaddleLobbyAction::WarmUp:
    case EPaddleLobbyAction::Boost: return 2;
    default: return 0;
    }
}

int32 FPaddleLobby::CurrentOption(EPaddleLobbyAction Action) const
{
    switch (Action)
    {
    case EPaddleLobbyAction::SeriesLength: return BestOf / 2;
    case EPaddleLobbyAction::Rotation: return int32(Rotation);
    case EPaddleLobbyAction::BreakTime: return BreakSeconds / 10 - 1;
    case EPaddleLobbyAction::TeamRotation: return bShuffle;
    case EPaddleLobbyAction::Arena: return Arena;
    case EPaddleLobbyAction::Map: return int32(Map);
    case EPaddleLobbyAction::Duration: return MakeArrayView(MatchMinutes).IndexOfByKey(Minutes);
    case EPaddleLobbyAction::Format: return bUneven ? 2 : int32(bDoubles);
    case EPaddleLobbyAction::Difficulty: return int32(Difficulty);
    case EPaddleLobbyAction::Boost: return bUnlimited;
    case EPaddleLobbyAction::Replays: return !bReplays;
    case EPaddleLobbyAction::WarmUp: return !bWarmup;
    default: return INDEX_NONE;
    }
}

FString FPaddleLobby::OptionLabel(EPaddleLobbyAction Action, int32 Option)
{
    if (Option < 0 || Option >= OptionCount(Action)) return {};
    switch (Action)
    {
    case EPaddleLobbyAction::SeriesLength: return Option ? FString::Printf(TEXT("Best of %d"), Option * 2 + 1) : FString(TEXT("Single match"));
    case EPaddleLobbyAction::Rotation: return Option == 2 ? TEXT("Player vote") : Option ? TEXT("Random") : TEXT("Fixed");
    case EPaddleLobbyAction::BreakTime: return FString::Printf(TEXT("%d seconds"), (Option + 1) * 10);
    case EPaddleLobbyAction::TeamRotation: return Option ? TEXT("Shuffle") : TEXT("Fixed");
    case EPaddleLobbyAction::Arena: return PaddleStyle::GetName(EPaddleVisualStyle(Option));
    case EPaddleLobbyAction::Map: return PaddleMap::Name(EPaddleMap(Option));
    case EPaddleLobbyAction::Duration: return FString::Printf(TEXT("%d minutes"), MatchMinutes[Option]);
    case EPaddleLobbyAction::Difficulty: return PaddleBotName(EPaddleBotLevel(Option));
    case EPaddleLobbyAction::Format: return Option == 2 ? TEXT("1v2") : Option ? TEXT("2v2") : TEXT("1v1");
    case EPaddleLobbyAction::Boost: return Option ? TEXT("Unlimited") : TEXT("Standard");
    case EPaddleLobbyAction::WarmUp:
    case EPaddleLobbyAction::Replays: return Option ? TEXT("Off") : TEXT("On");
    default: return {};
    }
}

bool FPaddleLobby::Apply(int32 Seat, EPaddleLobbyAction Action, uint32 Seen, const FString& Text, int32 Option)
{
    if (!Human(Seat)) return false;
    if (bAdvancing && Action != EPaddleLobbyAction::Loaded) return false;
    auto& Player = Players[Seat];
    // Browsing is per seat and survives unrelated host edits to room settings.
    if (Action == EPaddleLobbyAction::BrowseCar)
    {
        Player.bChoosingCar = true;
        Player.bReady = Player.bDriving = false;
        return true;
    }
    // So is walking between the panel and the pitch. A ready vote stays as it is.
    if (Action == EPaddleLobbyAction::Drive || Action == EPaddleLobbyAction::Park)
    {
        const bool bDrive = Action == EPaddleLobbyAction::Drive;
        if (Player.bDriving == bDrive || (bDrive && (!bWarmup || bResuming || Player.bChoosingCar))) return false;
        Player.bDriving = bDrive;
        return true;
    }
    const bool bEquip = Action == EPaddleLobbyAction::EquipCar;
    if (bEquip && !Player.bChoosingCar) return false;
    if (!bEquip && Seen != Revision) return false;
    if (!bEquip && bResuming && Action != EPaddleLobbyAction::Loaded && Action != EPaddleLobbyAction::Ready &&
        Action != EPaddleLobbyAction::Unready && Action != EPaddleLobbyAction::Rename) return false;
    const int32 Options = OptionCount(Action);
    if (Options && (Seat != 0 || Option < 0 || Option >= Options || Option == CurrentOption(Action))) return false;
    switch (Action)
    {
    case EPaddleLobbyAction::EquipCar:
    case EPaddleLobbyAction::Loaded:
        // Only accept roster IDs. A network seat always uses a car hitbox.
        if (bEquip || !Player.bLoaded)
        {
            const auto Models = PaddleSkins::Models();
            Player.CarModel = Models[0].Id;
            for (const auto& Model : Models)
                if (!Model.IsBike() && Model.Id.ToString() == Text) Player.CarModel = Model.Id;
        }
        if (bEquip) Player.bChoosingCar = false;
        else Player.bLoaded = true;
        if (bAdvancing) Player.bReady = true;
        return true;
    case EPaddleLobbyAction::Ready:
    case EPaddleLobbyAction::Unready:
        if (!Player.bLoaded || Player.bChoosingCar) return false;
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
        // Join a friend in a vacant slot, or trade places when the other side is full.
        if (bDoubles && TeamSize(!Player.bOrange) < 2 && (Count() < Capacity() || TeamSize(Player.bOrange) == 2))
        {
            Player.bOrange = !Player.bOrange;
            break;
        }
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
    case EPaddleLobbyAction::AddBot:
    {
        if (Seat != 0 || (Option != 0 && Option != 1) || !CanAddBot(Option == 1)) return false;
        int32 Free = 1;
        while (Occupied(Free)) ++Free;
        Connect(Free);
        auto& Bot = Players[Free];
        Bot.bBot = Bot.bReady = Bot.bLoaded = true;
        Bot.bOrange = Option == 1;
        Bot.CarModel = PaddleSkins::Models()[0].Id;
        Bot.Name = FString::Printf(TEXT("BOT %d"), Free);
        return true;
    }
    case EPaddleLobbyAction::RemoveBot:
        if (Seat != 0 || !CanRemove(Option, Seen) || !Players[Option].bBot) return false;
        DisconnectGuest(Option);
        return true;
    case EPaddleLobbyAction::SeriesLength:
        BestOf = 2 * Option + 1;
        bShuffle = false;
        break;
    case EPaddleLobbyAction::Rotation:
        if (BestOf == 1) return false;
        Rotation = EPaddleRotation(Option);
        break;
    case EPaddleLobbyAction::BreakTime:
        if (BestOf == 1) return false;
        BreakSeconds = 10 * (Option + 1);
        break;
    case EPaddleLobbyAction::TeamRotation:
        if (BestOf != 1) return false;
        bShuffle = Option != 0;
        break;
    case EPaddleLobbyAction::Difficulty:
        Difficulty = EPaddleBotLevel(Option);
        break;
    case EPaddleLobbyAction::Format:
        if (Players.Num() > (Option == 0 ? 2 : Option == 2 ? 3 : 4)) return false;
        bUneven = Option == 2;
        bDoubles = Option != 0;
        if (!bDoubles && Occupied(1)) Players[1].bOrange = !Players[0].bOrange;
        break;
    case EPaddleLobbyAction::Arena:
        Arena = uint8(Option);
        break;
    case EPaddleLobbyAction::Map:
        Map = EPaddleMap(Option);
        LayoutSeed = Map == EPaddleMap::Reshuffle ? FMath::Rand() : 0;
        break;
    case EPaddleLobbyAction::Duration:
        Minutes = MatchMinutes[Option];
        break;
    case EPaddleLobbyAction::Boost:
        bUnlimited = Option != 0;
        break;
    case EPaddleLobbyAction::Replays:
        bReplays = Option == 0;
        break;
    case EPaddleLobbyAction::WarmUp:
        bWarmup = Option == 0;
        if (!bWarmup) ParkDrivers();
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
        if (Player.Name.IsEmpty() || !Player.bLoaded || Player.bChoosingCar || !Player.bReady) return false;
        Orange += Player.bOrange;
    }
    return bUneven ? Orange == 1 || Orange == 2 : Orange * 2 == Capacity();
}

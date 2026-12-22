#include "PaddleCareer.h"
#include "PaddleArena.h"
#include "PaddleChampionship.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void FPaddleCareerTable::Add(const FPaddleCareerMatch& Match)
{
    if (Match.Won())
    {
        ++Wins;
        ++Streak;
        BestStreak = FMath::Max(BestStreak, Streak);
    }
    else
    {
        ++Losses;
        Streak = 0;
    }
    if (Match.bMvp) ++Mvps;
    Totals.Goals += Match.Stats.Goals;
    Totals.Assists += Match.Stats.Assists;
    Totals.Saves += Match.Stats.Saves;
    Totals.Shots += Match.Stats.Shots;
    Totals.FastestKmh = FMath::Max(Totals.FastestKmh, Match.Stats.FastestKmh);
    Recent.Insert(Match, 0);
    if (Recent.Num() > 12) Recent.SetNum(12, EAllowShrinking::No);
}

namespace
{
    FString CountStat(int32 Count, const TCHAR* Stat)
    {
        return FString::Printf(TEXT("%d %s%s"), Count, Stat, Count == 1 ? TEXT("") : TEXT("s"));
    }
}

FString FPaddleCareerTable::HomeDetail() const
{
    // The W/L record is already visible. Keep something personal here
    // even for a new player who hasn't scored yet.
    if (Streak >= 2) return FString::Printf(TEXT("%d wins in a row"), Streak);
    if (Totals.FastestKmh) return FString::Printf(TEXT("Fastest  ·  %d km/h"), Totals.FastestKmh);
    if (Totals.Goals) return CountStat(Totals.Goals, TEXT("goal"));
    if (Totals.Saves) return CountStat(Totals.Saves, TEXT("save"));
    if (Totals.Assists) return CountStat(Totals.Assists, TEXT("assist"));
    if (Totals.Shots) return CountStat(Totals.Shots, TEXT("shot"));
    return TEXT("Next up  ·  first goal");
}

FPaddleCareerRecap FPaddleCareerRecap::Make(const FPaddleCareerTable& Table, int32 PreviousSpeed, int32 PreviousStreak)
{
    const auto& Match = Table.Recent[0];
    const auto& Stats = Match.Stats;
    FPaddleCareerRecap Result;
    Result.MatchId = Match.Id;
    Result.bFaster = PreviousSpeed > 0 && Stats.FastestKmh > PreviousSpeed;
    Result.bLongerStreak = Table.Streak >= 2 && Table.Streak > PreviousStreak;

    // A personal best belongs to the driver, including in a losing match.
    if (Stats.FastestKmh)
    {
        Result.Highlight = FString::Printf(TEXT("%d km/h"), Stats.FastestKmh);
        if (Result.bFaster)
            Result.Detail = FString::Printf(TEXT("New best  ·  up from %d km/h"), PreviousSpeed);
        else if (!PreviousSpeed)
            Result.Detail = Table.Totals.Goals == 1 ? FString(TEXT("First career goal")) :
                FString::Printf(TEXT("Career goals  ·  %d"), Table.Totals.Goals);
        else if (Stats.FastestKmh == PreviousSpeed)
            Result.Detail = TEXT("Matched your career best");
        else
            Result.Detail = FString::Printf(TEXT("Career best  ·  %d km/h"), Table.Totals.FastestKmh);
    }
    else if (Stats.Goals)
    {
        // A ball that barely crosses the line can round down to 0 km/h.
        Result.Highlight = CountStat(Stats.Goals, TEXT("goal"));
        Result.Detail = Table.Totals.Goals == 1 ? FString(TEXT("First career goal")) :
            FString::Printf(TEXT("Career goals  ·  %d"), Table.Totals.Goals);
    }
    else if (Stats.Saves)
    {
        Result.Highlight = CountStat(Stats.Saves, TEXT("save"));
        Result.Detail = Stats.Saves == Table.Totals.Saves ?
            FString(TEXT("First match with a save")) :
            FString::Printf(TEXT("Career saves  ·  %d"), Table.Totals.Saves);
    }
    else if (Stats.Assists)
    {
        Result.Highlight = CountStat(Stats.Assists, TEXT("assist"));
        Result.Detail = Stats.Assists == Table.Totals.Assists ? FString(TEXT("First match with an assist")) :
            FString::Printf(TEXT("Career assists  ·  %d"), Table.Totals.Assists);
    }
    else if (Stats.Shots)
    {
        Result.Highlight = CountStat(Stats.Shots, TEXT("shot"));
        Result.Detail = Stats.Shots == Table.Totals.Shots ? FString(TEXT("First shot on target")) :
            FString::Printf(TEXT("Career shots  ·  %d"), Table.Totals.Shots);
    }
    else
    {
        Result.Highlight = Match.bOvertime ? TEXT("Overtime") : Match.Won() ? TEXT("Team victory") : TEXT("Full time");
        Result.Detail = Match.bOvertime ? FString(TEXT("Decided by one goal")) :
            FString::Printf(TEXT("%d goals for   /   %d against"),Match.ForGoals,Match.Against);
    }

    if (Table.Streak >= 2)
    {
        Result.Progress = FString::Printf(TEXT("%d wins in a row"), Table.Streak);
        Result.ProgressDetail = Result.bLongerStreak ? FString(TEXT("New best win streak")) :
            FString::Printf(TEXT("Best streak  ·  %d"), Table.BestStreak);
    }
    else
    {
        if (Match.Won() && Table.Wins == 1) Result.Progress = TEXT("First win");
        else if (Table.Games() == 1) Result.Progress = TEXT("First match");
        else Result.Progress = FString::Printf(TEXT("%d matches"), Table.Games());
        Result.ProgressDetail = Table.Wins == 0 ? FString(TEXT("Next up  ·  your first win")) :
            FString::Printf(TEXT("%d W   /   %d L    ·    %d%% wins"), Table.Wins, Table.Losses, Table.WinRate());
    }
    return Result;
}

const FPaddleCareerRecap* UPaddleCareerSave::RecapFor(const FGuid& Match) const
{
    const auto& Recent = Current().Tables[0].Recent;
    return Recap.MatchId == Match && !Recent.IsEmpty() && Recent[0].Id == Match ? &Recap : nullptr;
}

UPaddleCareerSave* UPaddleCareerSave::Load(const FString& SlotName)
{
    const bool bExists = !SlotName.IsEmpty() && UGameplayStatics::DoesSaveGameExist(SlotName, 0);
    // Home reads the active player at startup. All Paddle League careers are
    // UE5 saves. Reject a missing file tag here, before Unreal treats unrelated
    // bytes as a legacy class name. Keep the existing file format on disk.
    TArray<uint8> Data;
    constexpr uint32 FileTag = 0x53415647; // UE_SAVEGAME_FILE_TYPE_TAG
    const bool bHeader = bExists && UGameplayStatics::LoadDataFromSlot(Data, SlotName, 0) &&
        Data.Num() >= 16 && !FMemory::Memcmp(Data.GetData(), &FileTag, sizeof(FileTag));
    auto* Save = bHeader ? Cast<UPaddleCareerSave>(UGameplayStatics::LoadGameFromMemory(Data)) : nullptr;
    if (!Save || !Save->Profiles.IsValidIndex(Save->Active))
    {
        Save = NewObject<UPaddleCareerSave>();
        Save->Profiles.AddDefaulted();
        Save->bReadOnly = bExists; // Never replace an unreadable career with a blank one.
    }
    Save->Slot = SlotName;
    return Save;
}

bool UPaddleCareerSave::Store()
{
    if (bReadOnly) return false;
    bSaveFailed = !Slot.IsEmpty() && !UGameplayStatics::SaveGameToSlot(this, Slot, 0);
    return !bSaveFailed;
}

bool UPaddleCareerSave::SetName(const FString& Text, bool bNew)
{
    const FString Name = FPaddleLobby::CleanName(Text);
    if (bReadOnly || Name.IsEmpty()) return false;
    for (int32 I = 0; I < Profiles.Num(); ++I)
        if ((bNew || I != Active) && Name.Equals(Profiles[I].Name, ESearchCase::IgnoreCase)) return false;
    if (bNew) Active = Profiles.AddDefaulted();
    Profiles[Active].Name = Name;
    return true;
}

bool UPaddleCareerSave::Identify()
{
    if (bReadOnly) return false;
    auto& Id = Profiles[Active].Id;
    if (Id.IsValid() && !bSaveFailed) return true;
    if (!Id.IsValid()) Id = FGuid::NewGuid();
    return Store();
}

bool UPaddleCareerSave::Record(const FPaddleScore& Score, int32 Seat, const FPaddleLobby* Lobby, EPaddleMap Map)
{
    if (bReadOnly || Score.Phase != EDuelPhase::Finished || Score.Blue == Score.Orange ||
        !Score.Stats.MatchId.IsValid() || Seat < 0 || Seat >= (Lobby ? Lobby->Capacity() : 1)) return false;

    uint8 Orange = 2;
    if (Lobby)
    {
        if (!Lobby->Human(Seat)) return false;
        Orange = 0;
        for (int32 I = 0; I < Lobby->Capacity(); ++I)
        {
            if (!Lobby->Occupied(I)) return false;
            if (Lobby->Players[I].bOrange) Orange |= 1 << I;
        }
    }
    // A reconnect or map travel can deliver a final score to a new controller.
    for (const auto& Profile : Profiles)
        for (const auto& Entry : Profile.Tables[0].Recent)
            if (Entry.Id == Score.Stats.MatchId) return false;

    const uint8 All = Lobby ? (1 << Lobby->Capacity()) - 1 : 3;
    const uint8 Winners = Score.Orange > Score.Blue ? Orange : All ^ Orange;
    FPaddleCareerMatch Match;
    Match.Id = Score.Stats.MatchId;
    Match.Played = FDateTime::Now();
    Match.Mode = !Lobby ? EPaddleCareerMode::Bot :
        Lobby->Humans() < Lobby->Capacity() ? EPaddleCareerMode::WithBots :
        Lobby->bUneven ? EPaddleCareerMode::Uneven :
        Lobby->bDoubles ? EPaddleCareerMode::Doubles : EPaddleCareerMode::Singles;
    Match.Map = Map;
    Match.ForGoals = Orange & (1 << Seat) ? Score.Orange : Score.Blue;
    Match.Against = Orange & (1 << Seat) ? Score.Blue : Score.Orange;
    Match.bOvertime = Score.bOvertime;
    Match.bMvp = (Score.Stats.MvpMask(Winners) & (1 << Seat)) != 0;
    Match.Stats = Score.Stats.Players[Seat];
    auto& Profile = Profiles[Active];
    auto& Overall = Profile.Tables[0];
    const int32 PreviousSpeed = Overall.Totals.FastestKmh;
    const int32 PreviousStreak = Overall.BestStreak;
    Overall.Add(Match);
    Profile.Tables[static_cast<int32>(Match.Mode)].Add(Match);
    Recap = FPaddleCareerRecap::Make(Overall, PreviousSpeed, PreviousStreak);
    return true;
}

const UPaddleCareerSave* APaddlePlayerController::LoadedCareer() const
{
    return Career.Get();
}

UPaddleCareerSave* APaddlePlayerController::GetCareer()
{
    if (!Career)
    {
        FString Slot = TEXT("PaddleCareer");
#if WITH_DEV_AUTOMATION_TESTS
        if (GIsAutomationTesting) Slot.Reset();
        if (FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"))) Slot = TEXT("PaddleCareerSmoke");
#endif
        Career = UPaddleCareerSave::Load(Slot);
    }
    return Career.Get();
}

void APaddlePlayerController::RecordCareerResult()
{
    if (!IsLocalController()) return;
    auto* State = GetWorld()->GetGameState<APaddleLanState>();
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    FPaddleScore Offline;
    if (!State)
    {
        if (!Game || !Game->GetArena() || Game->GetPhase() != EDuelPhase::Finished) return;
        // Independent of Career, which may have this match already or be unable to save it.
        if (Championship) Championship->Record(Game->GetMatchStats().MatchId, Game->GetPlayerGoals(), Game->GetBotGoals(), Game->IsOvertime());
        if (LastCareerResult == Game->GetMatchStats().MatchId) return;
        Offline.Capture(*Game);
    }
    const auto& Score = State ? State->Score : Offline;
    if (Score.Phase != EDuelPhase::Finished || LastCareerResult == Score.Stats.MatchId) return;
    auto* Save = GetCareer();
    if (Save->Record(Score, State ? State->LocalSeat() : 0, State ? &State->Lobby : nullptr,
        State ? State->Lobby.Map : Game->GetArena()->GetMap()))
    {
        LastCareerResult = Score.Stats.MatchId;
        Save->Store();
    }
}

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

UPaddleCareerSave* UPaddleCareerSave::Load(const FString& SlotName)
{
    const bool bExists = !SlotName.IsEmpty() && UGameplayStatics::DoesSaveGameExist(SlotName, 0);
    auto* Save = bExists ? Cast<UPaddleCareerSave>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)) : nullptr;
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
    Profile.Tables[0].Add(Match);
    Profile.Tables[static_cast<int32>(Match.Mode)].Add(Match);
    return true;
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

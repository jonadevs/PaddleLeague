#include "PaddleChampionship.h"

#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "PaddleArena.h"
#include "PaddleCar.h"
#include "PaddleCareer.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddleRivals.h"
#include "PaddleSkins.h"
#include "SPaddleChampionship.h"

DEFINE_LOG_CATEGORY_STATIC(LogPaddleSeason, Log, All);

namespace
{
    struct FSeasonFileHeader
    {
        uint32 Magic = 0x48434c50; // PLCH
        int32 Version = 0;
        uint32 Checksum = 0;
    };
    static_assert(sizeof(FSeasonFileHeader) == 12);
}

TArray<uint8> UPaddleChampionshipSave::Pack(const FPaddleSeason& Season, int32 Version)
{
    auto* Save = NewObject<UPaddleChampionshipSave>();
    Save->Season = Season;
    TArray<uint8> Data;
    if (!UGameplayStatics::SaveGameToMemory(Save, Data)) return {};
    FSeasonFileHeader Header;
    Header.Version = Version;
    Header.Checksum = FCrc::MemCrc32(Data.GetData(), Data.Num(), uint32(Version));
    TArray<uint8> Bytes(reinterpret_cast<const uint8*>(&Header), sizeof(Header));
    Bytes.Append(Data);
    return Bytes;
}

UPaddleChampionshipSave* UPaddleChampionshipSave::Unpack(const TArray<uint8>& Bytes, int32& Version)
{
    Version = INDEX_NONE;
    FSeasonFileHeader Header;
    const uint32 Magic = Header.Magic;
    if (Bytes.Num() <= int32(sizeof(Header))) return nullptr;
    FMemory::Memcpy(&Header, Bytes.GetData(), sizeof(Header));
    const TArray<uint8> Data(Bytes.GetData() + sizeof(Header), Bytes.Num() - sizeof(Header));
    if (Header.Magic != Magic || Header.Version < 0 ||
        Header.Checksum != FCrc::MemCrc32(Data.GetData(), Data.Num(), uint32(Header.Version))) return nullptr;
    Version = Header.Version;
    // Unknown properties are skipped and missing ones keep their defaults. Convert older versions here.
    return Version > CurrentVersion ? nullptr : Cast<UPaddleChampionshipSave>(UGameplayStatics::LoadGameFromMemory(Data));
}

void UPaddleChampionship::Open(const FString& BaseSlot, const FGuid& Profile)
{
    const FString Wanted = BaseSlot.IsEmpty() || !Profile.IsValid() ? FString() : BaseSlot + TEXT("_") + Profile.ToString();
    if (InMatch() || (bOpened && Owner == Profile && Slot == Wanted)) return;
    bOpened = true;
    bSaveFailed = false;
    Owner = Profile;
    Slot = Wanted;
    Current = {};
    State = EFile::None;
    if (Slot.IsEmpty() || !UGameplayStatics::DoesSaveGameExist(Slot, 0)) return;
    TArray<uint8> Bytes;
    UGameplayStatics::LoadDataFromSlot(Bytes, Slot, 0);
    int32 Version;
    const auto* Save = UPaddleChampionshipSave::Unpack(Bytes, Version);
    State = Version > UPaddleChampionshipSave::CurrentVersion ? EFile::Newer :
        Save && Save->Season.IsIntact() ? EFile::Season : EFile::Unreadable;
    if (HasSeason()) Current = Save->Season;
    else UE_LOG(LogPaddleSeason, Warning, TEXT("Season %s can't be used: %s"), *Slot,
        State == EFile::Newer ? TEXT("written by a newer version") : TEXT("unreadable or damaged"));
}

bool UPaddleChampionship::Start(EPaddleBotLevel Level, int32 Seed)
{
    if (InMatch() || !Owner.IsValid() || Level >= EPaddleBotLevel::Count) return false;
    TArray<uint8> Old;
    if ((State == EFile::Unreadable || State == EFile::Newer) && UGameplayStatics::LoadDataFromSlot(Old, Slot, 0))
        UGameplayStatics::SaveDataToSlot(Old, Slot + TEXT("_Backup"), 0);
    const auto OldState = State;
    const auto OldSeason = Current;
    Current = FPaddleSeason::Create(Seed, Level);
    State = EFile::Season;
    if (Store()) return true;
    // Keep the running season on screen when its replacement can't be saved.
    Current = OldSeason;
    State = OldState;
    return false;
}

bool UPaddleChampionship::Store()
{
    if (!HasSeason()) return false;
    if (Slot.IsEmpty()) return true;
    const TArray<uint8> Bytes = UPaddleChampionshipSave::Pack(Current);
    bSaveFailed = Bytes.IsEmpty() || !UGameplayStatics::SaveDataToSlot(Bytes, Slot, 0);
    return !bSaveFailed;
}

bool UPaddleChampionship::Prepare()
{
    const auto* Fixture = HasSeason() && !InMatch() && !Current.IsFinished() ? Current.PlayerFixture(Current.Round()) : nullptr;
    if (!Fixture) return false;
    PlayingRound = Current.Round();
    PlayingRival = Fixture->Opponent(0);
    Summary.Reset();
    MatchId.Invalidate();
    Stage = EStage::Prepared;
    return true;
}

const FPaddleRival* UPaddleChampionship::Rival() const
{
    return InMatch() ? &PaddleRivals::Get(PlayingRival) : nullptr;
}

const FPaddleRival* UPaddleChampionship::Kickoff(const FGuid& Match)
{
    // Anything started later in the same visit is an ordinary duel.
    if (Stage != EStage::Prepared) Stage = EStage::Idle;
    else
    {
        Stage = EStage::Playing;
        MatchId = Match;
    }
    return Rival();
}

bool UPaddleChampionship::Record(const FGuid& Match, int32 For, int32 Against, bool bOvertime)
{
    if (Stage != EStage::Playing || Match != MatchId || !Current.Apply(PlayingRound, Match, For, Against, bOvertime)) return false;
    Stage = EStage::Recorded;
    const auto Table = Current.Standings();
    const int32 Place = Table.IndexOfByPredicate([](const FPaddleStanding& Row) { return Row.Driver == 0; });
    Summary = FString::Printf(TEXT("Rank %d of %d   ·   %d pts"), Place + 1, Table.Num(), Table[Place].Points);
    if (!Store()) Summary = TEXT("Season could not be saved");
    UE_LOG(LogPaddleSeason, Display, TEXT("Championship round %d recorded: %d-%d against %s"), PlayingRound + 1, For, Against, Rival()->Name);
    return true;
}

bool UPaddleChampionship::EndMatch()
{
    const bool bWas = InMatch();
    Stage = EStage::Idle;
    MatchId.Invalidate();
    return bWas;
}

UPaddleChampionship* APaddlePlayerController::GetChampionship()
{
    if (!Championship) Championship = NewObject<UPaddleChampionship>(this);
    const auto* Save = GetCareer();
    Championship->Open(Save->Slot.IsEmpty() ? FString() : FString(UPaddleChampionship::DefaultSlot()), Save->Current().Id);
    return Championship.Get();
}

const FPaddleRival* APaddlePlayerController::ChampionshipRival() const
{
    return Championship ? Championship->Rival() : nullptr;
}

bool APaddlePlayerController::StartChampionship(EPaddleBotLevel Level)
{
    // The season belongs to a profile, so the profile needs a lasting identity first.
    return GetCareer()->Identify() && GetChampionship()->Start(Level, FMath::Rand32());
}

void APaddlePlayerController::ShowChampionship()
{
    if (!bHome || bControlsMenuOpen || bGarage || bOnlineMenu || bChallengeMenu || bPickingCourt || CareerMenu ||
        ChampionshipMenu || IsConfirmingLeave() || BlendRemaining > 0 || IsLan()) return;
    GetChampionship();
    ChampionshipMenu = SNew(SPaddleChampionship).Player(this);
    SetMenuVisible(true);
    UE_LOG(LogPaddleSeason, Display, TEXT("Championship opened: %s"), !Championship->HasSeason() ? TEXT("no season") :
        *FString::Printf(TEXT("%d of %d rounds played"), Championship->Season().Round(), FPaddleSeason::Rounds));
}

bool APaddlePlayerController::ApplyChampionshipCourt(EPaddleMap Map, uint32 Seed, const FPaddleParkSettings& Park, EPaddleVisualStyle Scenery)
{
    // Never touches the saved court choice, unlike the court picker.
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || !Game->GetArena()) return false;
    if (Map != GetSelectedMap() || Scenery != GetActiveVisualStyle() || (Map == EPaddleMap::Reshuffle &&
        (Seed != Game->GetArena()->GetLayoutSeed() || Park != GetParkSettings())))
    {
        if (!Game->SetCourt(Map, Seed, Park, Scenery, PaddleGraphics::Resolve(Preferences.GetGraphics(Scenery), Scenery))) return false;
        ApplyGraphics();
        BuildParkedCar();
    }
    return true;
}

bool APaddlePlayerController::PlayChampionshipRound()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto& Title = *GetChampionship();
    if (!Game || !Game->GetArena() || !bHome || BlendRemaining > 0 || !ChampionshipMenu || !Title.Prepare()) return false;
    const auto Scenery = GetActiveVisualStyle();
    const UPaddleChampionship::FCourt Own{true, GetSelectedMap(), Game->GetArena()->GetLayoutSeed(), GetParkSettings(), Scenery};
    const auto Venue = EPaddleVisualStyle(Title.Season().Venues[Title.MatchRound()]);
    // Without the venue's art the round still counts, played in the scenery on screen.
    if (!ApplyChampionshipCourt(EPaddleMap::Standard, 0, Own.Park, Venue) &&
        !ApplyChampionshipCourt(EPaddleMap::Standard, 0, Own.Park, Scenery))
    {
        Title.EndMatch();
        return false;
    }
    if (!Title.Court.bBorrowed) Title.Court = Own;
    PlayMenuConfirm();
    ChampionshipMenu.Reset();
    LeaveHome(true);
    return true;
}

void APaddlePlayerController::CloseChampionship()
{
    if (!ChampionshipMenu) return;
    ReturnChampionshipCourt();
    ChampionshipMenu.Reset();
    HighlightHome(ChampionshipRow);
    SetMenuVisible(true);
}

void APaddlePlayerController::ReturnChampionshipCourt()
{
    auto& Own = Championship->Court;
    if (!Own.bBorrowed) return;
    ApplyChampionshipCourt(Own.Map, Own.Seed, Own.Park, Own.Scenery);
    Own = {};
}

void APaddlePlayerController::FinishChampionshipMatch()
{
    if (!Championship || !Championship->EndMatch()) return;
    ShowChampionship();
    // Something else may own the menu, such as a message about an online match.
    if (!ChampionshipMenu) ReturnChampionshipCourt();
}

void APaddlePlayerController::PrepareRival(APaddleCar& Bot, const FGuid& Match)
{
    const auto* Opponent = Championship ? Championship->Kickoff(Match) : nullptr;
    int32 Model = INDEX_NONE;
    Bot.BotProfile.Reset();
    if (Opponent)
    {
        const int32 Driver = UE_PTRDIFF_TO_INT32(Opponent - PaddleRivals::All().GetData()) + 1;
        Bot.BotLevel = Championship->Season().Level;
        Bot.BotProfile = PaddleRivals::Profile(Driver, Bot.BotLevel);
        Model = PaddleSkins::ModelIndex(Opponent->Car);
    }
    if (Bot.SeatModel == Model) return;
    Bot.SeatModel = Model;
    if (const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>(); Game && Game->GetStyle())
        Game->GetStyle()->SkinCar(Bot, Bot.IsOrange());
}

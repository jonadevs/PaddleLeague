#include "PaddleCourtPicker.h"
#include "PaddlePlayerController.h"
#include "PaddleArena.h"
#include "PaddleGameMode.h"
#include "PaddleStyle.h"
#include "Engine/World.h"

void APaddlePlayerController::OpenCourtPicker()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || !Game->GetArena() || IsLan() || bChallengeMenu || Game->InGuidedPractice() || Game->IsDuel() || !GetWorld()->IsPaused() ||
        bPickingCourt || (!bHome && !bFreePlayPause)) return;
    OriginalMap = GetSelectedMap();
    OriginalScenery = GetActiveVisualStyle();
    OriginalPark = GetParkSettings();
    ParkSeed = OriginalMap == EPaddleMap::Reshuffle ? Game->GetArena()->GetLayoutSeed() : FMath::Rand();
    CourtChoice = PaddlePicker::Scenery + int32(OriginalScenery);
    bPickingCourt = true;
    MenuFeedback.Reset();
    SetMenuVisible(true);
}

bool APaddlePlayerController::CourtResetsPlay() const
{
    return GetSelectedMap() != OriginalMap ||
        (OriginalMap == EPaddleMap::Reshuffle && GetParkSettings() != OriginalPark);
}

// The simulation stays paused. Rebuild only on explicit selection, never on hover.
// Keep the original seed through a round trip to another map and back.
bool APaddlePlayerController::PreviewSelection(EPaddleMap Map, EPaddleVisualStyle Scenery, const FPaddleParkSettings& Park)
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || !bPickingCourt || !GetWorld()->IsPaused()) return false;
    MenuFeedback.Reset();
    if (Map == GetSelectedMap() && Scenery == GetActiveVisualStyle() && Park == GetParkSettings()) return true;
    const auto Detail = PaddleGraphics::Resolve(Preferences.GetGraphics(Scenery), Scenery);
    if (!Game->SetCourt(Map, Map == EPaddleMap::Reshuffle ? ParkSeed : 0, Park, Scenery, Detail))
    {
        MenuFeedback = TEXT("Could not load this court. Try another selection.");
        return false;
    }
    ReleaseMenuPreview();
    return true;
}

void APaddlePlayerController::CloseCourtPicker(bool bApply, bool bPlay)
{
    if (!bPickingCourt) return;
    if (!bApply)
    {
        if (!PreviewSelection(OriginalMap, OriginalScenery, OriginalPark)) return;
    }
    else
    {
        const auto SavedMap = Preferences.OfflineMap;
        Preferences.OfflineMap = GetSelectedMap();
        // The preview already loaded the scenery. Commit its graphics preset
        // and both choices together through the existing profile save path.
        if (!SelectStyle(GetActiveVisualStyle()))
        {
            Preferences.OfflineMap = SavedMap;
            return;
        }
        // Only a committed layout change replaces a pending Free Play goal and its park seed.
        if (CourtResetsPlay()) GetWorld()->GetAuthGameMode<APaddleGameMode>()->ReturnToTraining();
        // The choice replaces the court an arcade match would have brought back.
        OwnCourt.Reset();
    }
    bPickingCourt = false;
    MenuFeedback.Reset();
    if (bHome)
    {
        if (!bApply) BuildParkedCar();
        // Otherwise the focus stays on the row that was highlighted before.
        if (bPlay)
        {
            HighlightHome(FreePlayRow);
            return LeaveHome(false);
        }
    }
    else if (bPlay) return ToggleControlsMenu();
    else PauseChoice = 1;
    SetMenuVisible(true);
}

void APaddlePlayerController::ChooseCourt(int32 Choice)
{
    using namespace PaddlePicker;
    if (!bPickingCourt || Choice < 0 || Choice >= Park) return;
    PlayMenuConfirm();
    CourtChoice = Choice;
    if (Choice == Back) return CloseCourtPicker(false, false);
    if (Choice == Apply || Choice == Play) return CloseCourtPicker(true, Choice == Play);
    auto Map = GetSelectedMap();
    auto Style = GetActiveVisualStyle();
    if (Choice < Scenery) Map = EPaddleMap(Choice);
    else if (Choice == Random)
    {
        constexpr int32 Count = int32(EPaddleVisualStyle::Count);
        Style = EPaddleVisualStyle((int32(Style) + FMath::RandRange(1, Count - 1)) % Count);
    }
    else Style = EPaddleVisualStyle(Choice - Scenery);
    PreviewSelection(Map, Style, GetParkSettings());
}

void APaddlePlayerController::HandleCourtInput(FKey Key)
{
    using namespace PaddlePicker;
    if (Key == EKeys::C || Key == EKeys::Gamepad_FaceButton_Left) return ChooseCourt(Play);
    if (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder)
        return ChooseCourt(int32(PaddleMap::Cycle(GetSelectedMap(), Key == EKeys::Gamepad_LeftShoulder ? -1 : 1)));
    if (HandleParkInput(Key, CourtChoice, Park)) return;
    if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right ||
        Key == EKeys::Gamepad_Special_Right) return ChooseCourt(Back);
    if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) return ChooseCourt(CourtChoice);

    const bool Left = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left;
    const bool Right = Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right;
    const bool Up = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
    const bool Down = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
    if (!Left && !Right && !Up && !Down) return;
    const int32 Step = Left ? -1 : 1;
    const int32 Current = Scenery + int32(GetActiveVisualStyle());
    if (CourtChoice < Scenery)
    {
        if (Left || Right) CourtChoice = (CourtChoice + Scenery + Step) % Scenery;
        else CourtChoice = Up ? Back : Current;
    }
    else if (CourtChoice <= Random)
    {
        if (Left || Right)
        {
            if (Left && (CourtChoice - Scenery) % Columns == 0) CourtChoice = int32(GetSelectedMap());
            else if (Right && CourtChoice == Random) CourtChoice = Play;
            else CourtChoice += Step;
        }
        else if (Up) CourtChoice = CourtChoice < Scenery + Columns ? int32(GetSelectedMap()) : CourtChoice - Columns;
        else CourtChoice = CourtChoice + Columns > Random ? Play : CourtChoice + Columns;
    }
    else if (Up || Down) CourtChoice = Up ? Current : int32(GetSelectedMap());
    else if (!bHome) CourtChoice = CourtChoice == Back ? Play : Back;
    else CourtChoice = Back + (CourtChoice - Back + Step + 3) % 3;
}

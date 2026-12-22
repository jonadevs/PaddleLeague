#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleLan.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "PaddleArena.h"
#include "PaddleReshuffle.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleAudio.h"
#include "PaddleDemolition.h"
#include "EngineUtils.h"
#include "PaddleSkins.h"
#include "Components/SceneComponent.h"
#include "PaddlePhysics.h"
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"
#include "PaddleCareer.h"
#include "SPaddleLobby.h"
#include "PaddleTeam.h"

static void CheckTeamKickoff(const APaddleLanState& State)
{
    const auto& Lobby = State.Lobby;
    const auto Leads = State.Score.KickoffLeads;
    int32 Count[2] = {};
    for (int32 I = 0; I < Lobby.Capacity(); ++I)
    {
        const bool Goes = !!(Leads & (1 << I));
        Count[Lobby.Players[I].bOrange] += Goes;
        if (State.HasAuthority() && Lobby.Players[I].bBot && State.Cars[I]->bCoverTeammate == Goes)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST bot ignored kickoff role"));
    }
    const int32 Local = State.LocalSeat();
    const int32 Mate = PaddleTeam::Partner(Lobby,Local);
    if (Count[0] != 1 || Count[1] != 1 || (Mate != INDEX_NONE && !!(Leads & (1 << Mate)) == !!(Leads & (1 << Local))))
        UE_LOG(LogTemp, Error, TEXT("LAN TEST kickoff role mismatch"));
    UE_LOG(LogTemp, Display, TEXT("LAN TEST team roles seat %d partner %d leads %u"), Local, Mate, Leads);
}

// Before the first goal replay, every hit the host decided shows exactly once on each side. A guest shows its own
// hits early, so it may be ahead by those the host has not confirmed.
static void CheckHitBursts(const APaddleBall& Ball, const TCHAR* When)
{
    const bool bHost = Ball.HasAuthority();
    const int32 Open = Ball.GetHitLedger().Open();
    UE_LOG(LogTemp, Display, TEXT("LAN TEST hit bursts %s on %s: decided %d shown %d predicted %d confirmed %d"), When,
        bHost ? TEXT("host") : TEXT("guest"), Ball.GetHitsSeen(), Ball.GetHitsShown(), Ball.GetHitLedger().Predicted, Ball.GetHitLedger().Matched);
    if (Ball.GetHitsShown() < 1) UE_LOG(LogTemp, Error, TEXT("LAN TEST the kickoff hit showed no burst"));
    if (Ball.GetHitsShown() != Ball.GetHitsSeen() + Open || (bHost && Open))
        UE_LOG(LogTemp, Error, TEXT("LAN TEST hit bursts repeated or missing"));
}

static void CheckCareerResult(APaddlePlayerController& Player, APaddleLanState& State)
{
    const auto& Score = State.Score;
    const int32 Seat = State.LocalSeat();
    const auto* Saved = UPaddleCareerSave::Load(Player.GetCareer()->Slot);
    const auto& Table = Saved->Current().Tables[State.Lobby.bDoubles ? 2 : 1];
    if (!State.Lobby.Occupied(Seat) || Table.Recent.IsEmpty() || Table.Games() != 1 ||
        Saved->Current().Tables[0].Games() != 1 || Table.Recent[0].Id != Score.Stats.MatchId ||
        Table.Recent[0].Won() != (State.Lobby.Players[Seat].bOrange == (Score.Orange > Score.Blue)) ||
        Table.Totals.Points() != Score.Stats.Players[Seat].Points() ||
        Table.Totals.FastestKmh != Score.Stats.Players[Seat].FastestKmh ||
        (State.Lobby.bDoubles && (Table.Mvps != (Seat == 1 ? 1 : 0) ||
            (Seat == 1 && Table.Totals.FastestKmh != Score.Stats.GoalKmh))))
    {
        UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong saved career seat %d"), Seat);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("LAN TEST career saved seat %d wins %d points %d"), Seat, Table.Wins, Table.Totals.Points());
}

// Tools/TestLan.ps1 launches two independent processes. Use the actual keyboard bindings,
// possession, input RPCs and replicated views. Script the goal, clock and setup for the demolition.
void APaddleLanState::RunSmokeTest()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    // The guest can go back to driving view while the host watches the
    // other team. Both must still see the full shared countdown.
    if (Score.Phase == EDuelPhase::Countdown && Score.PhaseTime > FPaddleCinema::Countdown)
    {
        auto* Local = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
        static FGuid Skipped;
        if (Local && !Game && Local->Cinema.Shot == FPaddleCinema::EShot::Blue && Skipped != Score.Stats.MatchId)
        {
            Skipped = Score.Stats.MatchId;
            for (const auto Event : {IE_Pressed, IE_Released})
                Local->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                    EKeys::Enter, Event, FPlatformTime::Cycles64()));
            if (Local->Cinema.Active()) UE_LOG(LogTemp, Error, TEXT("LAN TEST could not leave opening"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST local intro skip at %.2f"), Score.PhaseTime);
        }
        if (Local && Game && Local->Cinema.Shot == FPaddleCinema::EShot::Orange && Local->Cinema.Progress >= .5)
        {
            static FGuid Seen;
            if (Seen != Score.Stats.MatchId)
            {
                Seen = Score.Stats.MatchId;
                UE_LOG(LogTemp, Display, TEXT("LAN TEST host lineup at %.2f"), Score.PhaseTime);
                if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                    FScreenshotRequest::RequestScreenshot(TEXT("LanLineup.png"), true, false);
            }
        }
    }
    // Wait for the local winner shot before driving the results controls.
    // The first replicated finish can arrive before the camera has ticked.
    if (Score.Phase == EDuelPhase::Finished && FPaddleCinema::Supports(EPaddleVisualStyle(Lobby.Arena)))
    {
        static FGuid Observed;
        const auto* PC = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
        if (!PC) return;
        if (Observed != Score.Stats.MatchId)
        {
            Observed = Score.Stats.MatchId;
            return;
        }
        const auto& Film = PC->Cinema;
        static FGuid Checked;
        if (Film.Shot == FPaddleCinema::EShot::Victory && Checked != Observed)
        {
            Checked = Observed;
            uint8 Winners = 0;
            for (int32 I = 0; I < Lobby.Capacity(); ++I)
                if (Lobby.Occupied(I) && Lobby.Players[I].bOrange == (Score.Orange > Score.Blue))
                    Winners |= 1 << I;
            if (Film.Team != Winners || Film.Mvp != Score.Stats.MvpMask(Winners))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong winner lineup"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST winner seats %d MVP %d"), Film.Team, Film.Mvp);
        }
        if (Film.Active()) return;
    }
    static const bool Disable = FParse::Param(FCommandLine::Get(), TEXT("TestNoReplays"));
    if (Score.Phase == EDuelPhase::Replay)
    {
        static uint32 Voted = 0;
        const auto& Plan = Score.Replay;
        if (Voted == Plan.EndStep || Plan.Duration() * PaddlePhysics::StepSeconds - Score.PhaseTime < .45) return;
        const int32 Local = LocalSeat();
        auto* PC = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
        if (!PC || Local < 0 || !PC->Replay.Active()) return;
        // The host waits until every guest has voted, proving a partial vote cannot skip.
        if (Game && Plan.Votes != (Lobby.HumanMask() & ~1)) return;
        // The standard singles fixture teleports a stationary ball over the line.
        if (Disable || !Lobby.bReplays || Plan.Length <= 0 || Plan.Length > FPaddleReplayPlan::MaxLength ||
            FMath::Abs(Score.GoalCrossing.X) < APaddleArena::GoalLine || (Lobby.bDoubles && Score.Stats.GoalKmh <= 0))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong replay metadata"));
        if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
        {
            // Capture the slow-motion shot before the final Enter advances to results.
            static uint32 Captured = 0;
            if (Score.PhaseTime > .83f) return;
            if (Captured != Plan.EndStep)
            {
                Captured = Plan.EndStep;
                FScreenshotRequest::RequestScreenshot(TEXT("LanReplay.png"), true, false);
                return;
            }
        }
        Voted = Plan.EndStep;
        PC->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), EKeys::Enter,
            IE_Pressed, FPlatformTime::Cycles64()));
        PC->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), EKeys::Enter,
            IE_Released, FPlatformTime::Cycles64()));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST replay vote seat %d goal %d-%d mask %u"), Local, Score.Blue, Score.Orange, Plan.Votes);
        return;
    }
    // Every run: the lobby of a paused match, a series break or a held result never offers the warm-up.
    if (Warmup.IsOffered() && (Score.Phase != EDuelPhase::Training || Lobby.bResuming || Lobby.bAdvancing || Score.Stats.MatchId.IsValid()))
        UE_LOG(LogTemp, Error, TEXT("LAN TEST warm-up offered while a match exists"));
    int32 Humans = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("FlexHumans="), Humans))
        return RunFlexibleTest(Humans, FParse::Param(FCommandLine::Get(), TEXT("TestUneven")));
    if (FParse::Value(FCommandLine::Get(), TEXT("WarmupHumans="), Humans)) return RunWarmupTest(Humans);
    static const bool bDoubles = FParse::Param(FCommandLine::Get(), TEXT("TestDoubles"));
    if (bDoubles) return RunDoublesTest();
    if (FParse::Param(FCommandLine::Get(), TEXT("TestRemove")))
    {
        auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
        if (!Player || !Player->InLobby()) return;
        if (!Game)
        {
            if (Player->LobbyRowEnabled(PaddleLobbyUI::Remove1))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST guest can remove"));
            return;
        }
        if (!SmokeStep && Lobby.Occupied(1) && Lobby.Players[1].bLoaded)
        {
            Player->FocusLobby(PaddleLobbyUI::Garage);
            Player->LobbyInput(EKeys::Gamepad_DPad_Up);
            Player->LobbyInput(EKeys::Gamepad_DPad_Up);
            Player->LobbyInput(EKeys::Gamepad_DPad_Up);
            if (Player->LobbyChoice != PaddleLobbyUI::Remove1)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST cannot navigate to removal"));
            Player->LobbyInput(EKeys::Gamepad_FaceButton_Bottom);
            if (Player->ConfirmRemove != 1 || Game->RemovingGuest.IsValid())
                UE_LOG(LogTemp, Error, TEXT("LAN TEST removal did not require confirmation"));
            Player->LobbyInput(EKeys::Gamepad_DPad_Down);
            if (Player->ConfirmRemove != INDEX_NONE || Player->LobbyChoice != PaddleLobbyUI::Difficulty)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST cannot cancel removal with controller"));
            Player->ChooseLobby(PaddleLobbyUI::Remove1);
            if (Game->RemovingGuest.IsValid()) UE_LOG(LogTemp, Error, TEXT("LAN TEST stale confirmation"));
            Player->ChooseLobby(PaddleLobbyUI::Remove1);
            ++SmokeStep;
        }
        if (SmokeStep && !Lobby.Occupied(1))
        {
            if (Lobby.bResuming || ReservedSeconds || Lobby.Count() != 1 || Lobby.Players[0].bReady)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST removed seat reserved"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST removal released seat"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    // Two straight centre kickoffs so the smoke drivers can contest both by holding W.
    if (Game && SmokeStep == 0 && !Game->IsDuel()) Game->SetMatchSeed(16);
    static const bool bReconnect = FParse::Param(FCommandLine::Get(), TEXT("TestReconnect"));
    static const bool bVehicles = FParse::Param(FCommandLine::Get(), TEXT("TestVehicles"));
    static const bool bGuestExit = FParse::Param(FCommandLine::Get(), TEXT("TestGuestExit"));
    static const bool bExpire = FParse::Param(FCommandLine::Get(), TEXT("TestSeatExpiry"));
    static const bool bRelease = FParse::Param(FCommandLine::Get(), TEXT("TestSeatRelease"));
    const bool bResume = !bExpire && !bRelease;
    static const bool bRaised = FParse::Param(FCommandLine::Get(), TEXT("TestRaisedGoals"));
    static const bool bSplit = FParse::Param(FCommandLine::Get(), TEXT("TestSplitGoals"));
    static const bool bPark = FParse::Param(FCommandLine::Get(), TEXT("TestReshuffle"));
    const auto ExpectedMap = bSplit ? EPaddleMap::SplitGoals : bPark ? EPaddleMap::Reshuffle : bRaised ? EPaddleMap::RaisedGoals : EPaddleMap::Standard;
    static bool bDropped = false;
    static uint32 FirstPark = 0;
    constexpr int32 ParkKickoff = -1;
    constexpr int32 ParkWinner = -2;
    constexpr int32 Celebrate = -3;
    if (Game && SmokeStep == 8 && !Cars[1] && Score.Phase == EDuelPhase::Training)
    {
        if (bReconnect)
        {
            if (Lobby.Players.Num() != 1 || Lobby.Players[0].bReady || RematchVotes || LobbyVotes ||
                !Lobby.bResuming || ReservedSeconds <= 0 || Score.Blue != 2 || Score.Orange != 1 || Score.Clock != 87.25f ||
                Game->GuestSeats[1].Allows(TEXT("192.0.2.77")))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST stale host lobby after drop"));
            if (bExpire)
            {
                Game->GuestSeats[1].Until = FPlatformTime::Seconds();
                Game->CheckReservation();
            }
            else if (bRelease)
            {
                CastChecked<APaddlePlayerController>(Cars[0]->GetController())->ChooseLobby(PaddleLobbyUI::Team);
            }
            else if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("SeatReserved.png"), true, false);
            if (!bResume && (Game->GuestSeats[1].Waiting() || ReservedSeconds || Lobby.bResuming || Score.Blue || Score.Orange))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST seat still held after reset"));
            SmokeStep = 12;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST host waiting for rejoin"));
            return;
        }
        if (bGuestExit)
        {
            if (Lobby.bResuming || ReservedSeconds || Game->GuestSeats[1].Waiting() || Score.Blue || Score.Orange)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST deliberate departure held the seat"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST voluntary exit released seat"));
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST host passed"));
        FPlatformMisc::RequestExit(false);
        ++SmokeStep;
        return;
    }
    if (!Cars[0] || !Cars[1] || !Ball || (!Game && (!bReady || !ClientStyle))) return;
    auto* Car = Game ? Cars[0].Get() : Cars[1].Get();
    auto* Player = Cast<APaddlePlayerController>(Car->GetController());
    if (!Player || !Player->IsLocalController() || Player->GetPawn() != Car || Cars[0]->IsBotDriver() || Cars[1]->IsBotDriver()) return;
    auto Key = [Player](FKey Button, EInputEvent Event)
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Button, Event, FPlatformTime::Cycles64()));
    };
    const auto CheckExplosion = [this]()
    {
        int32 Count = 0;
        for (TActorIterator<APaddleDemolition> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != Cars[1].Get()) continue;
            ++Count;
            if (!It->GetActorLocation().Equals(Frame.Cars[1].Body.Position, 1.) || It->GetActorLocation().Z < -100.)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST misplaced demolition"));
        }
        if (Count != 1) UE_LOG(LogTemp, Error, TEXT("LAN TEST expected one demolition burst, saw %d"), Count);
        if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
            FScreenshotRequest::RequestScreenshot(TEXT("LanDemolition.png"), true, false);
    };
    const bool bPrivate = Player->IsPrivateMatch();
    TGuardValue<bool> AllowController(Player->bTestControllerInput, true);
    const auto Tap = [&](FKey Button) { Key(Button,IE_Pressed); Key(Button,IE_Released); };
    const auto Flick = [&](FKey Axis, float Value)
    {
        for (float V : {Value,Value,0.f})
            Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                Axis, V, 1.f/60.f, 1, FPlatformTime::Cycles64()));
    };
    const auto LeaveButton = [&](bool bConfirm)
    {
        Player->SelectMenuSection(2);
        Flick(EKeys::Gamepad_LeftY,1);
        if (!Player->IsLeaveFocused()) UE_LOG(LogTemp, Error, TEXT("LAN TEST cannot focus Leave"));
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        if (!Player->IsConfirmingLeave() || Player->GetHomeChoice()!=0)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST no safe leave confirmation"));
        if (bConfirm) Flick(EKeys::Gamepad_LeftY,-1);
        Tap(bConfirm ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Gamepad_FaceButton_Right);
    };
    const float Duration = bPrivate ? 600.f : 300.f;
    const auto CheckPark = [&]
    {
        const auto* Arena = Game ? Game->GetArena() : ClientArena.Get();
        const auto Pieces = PaddleReshuffle::Generate(Lobby.LayoutSeed, Lobby.Park);
        const auto& First = Pieces[0];
        const double Height = First.Shape == PaddleReshuffle::EShape::Kicker ? First.Height * .25 : First.Height;
        if (Lobby.Park.Size != 120 || Lobby.Park.Count != 10 || Lobby.Park.Randomness != 30 ||
            Arena->GetParkSettings() != Lobby.Park)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong Reshuffle settings"));
        FHitResult Hit;
        if (Arena->GetLayoutSeed() != Lobby.LayoutSeed ||
            !GetWorld()->LineTraceSingleByObjectType(Hit, FVector(First.Center, 1200), FVector(First.Center, 0),
                FCollisionObjectQueryParams(ECC_WorldStatic)) || !FMath::IsNearlyEqual(Hit.ImpactPoint.Z, Height, 1.))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong Reshuffle collision"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST park seed %u"), Lobby.LayoutSeed);
    };
    const auto CheckMap = [&]
    {
        const auto* Arena = Game ? Game->GetArena() : ClientArena.Get();
        if (Lobby.Map != ExpectedMap || Arena->GetMap() != ExpectedMap ||
            Player->LobbyRowEnabled(PaddleLobbyUI::Map) != (HasAuthority() && !Lobby.bResuming))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong map or map permissions"));
        for (double Side : {-1., 1.})
        {
            const auto WallAt = [&](double Z, double X, double Y = 0.)
            {
                FHitResult Hit;
                return GetWorld()->LineTraceSingleByObjectType(Hit, {0,Y,Z}, {Side*6200,Y,Z},
                    FCollisionObjectQueryParams(ECC_WorldStatic)) && FMath::IsNearlyEqual(Hit.ImpactPoint.X, Side*X, 1.);
            };
            if (!WallAt(320, bRaised || bSplit ? 5120 : 6000) || !WallAt(1024, bRaised ? 6000 : 5120)
                || (bSplit && (!WallAt(320, 6000, -1300) || !WallAt(320, 6000, 1300))))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong goal collision on side %.0f"), Side);
        }
        if (bPark) CheckPark();
        UE_LOG(LogTemp, Display, TEXT("LAN TEST map %s"), PaddleMap::Name(ExpectedMap));
    };
    if (bReconnect && ((Game && SmokeStep >= 12) || (!Game && bDropped)))
    {
        if (!Game && SmokeStep == 11) return; // Closing the previous connection.
        const bool bScoreMatches = bResume ? Score.Blue == 2 && Score.Orange == 1 && Score.Clock == 87.25f
            : Score.Blue == 0 && Score.Orange == 0 && Score.Clock == Duration;
        if (Score.Phase == EDuelPhase::Training && (SmokeStep == 12 || SmokeStep == 0))
        {
            if (!Player->InLobby() || Lobby.Players.Num() != 2 || !Lobby.Players[0].bLoaded || !Lobby.Players[1].bLoaded) return;
            if (Lobby.Minutes * 60 != Duration || Lobby.bUnlimited != bPrivate ||
                Cars[0]->IsOrange() != bPrivate || Cars[1]->IsOrange() == bPrivate || Lobby.bResuming != bResume ||
                Lobby.Players[1].Name != (bResume ? TEXT("Sam") : TEXT("Player 2")) ||
                Player->LobbyRowEnabled(PaddleLobbyUI::Team) == bResume || !bScoreMatches)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST stale settings or score on rejoin"));
            CheckMap();
            Player->ChooseLobby(PaddleLobbyUI::Ready);
            SmokeStep = 13;
        }
        else if (SmokeStep == 13 && Score.Phase == EDuelPhase::Countdown)
        {
            if (bVehicles && (!Cars[1]->HasShift() || Cars[0]->HasShift()))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST stale model after rejoin"));
            if (!bScoreMatches || Lobby.bResuming)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong match after rejoin"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST %s after rejoin"), bResume ?
                TEXT("resumed 2-1 with 87.25 seconds") : TEXT("fresh kickoff"));
            SmokeStep = 14;
        }
        else if (Game && SmokeStep == 14 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 1.5)
        {
            SmokeStep = 15;
            Player->RequestHome();
            Player->ChooseHome(1);
        }
        return;
    }
    if ((SmokeStep == 0 || SmokeStep == 5) && Score.Phase == EDuelPhase::Training && Player->InLobby())
    {
        if (Lobby.Players.Num() != 2 || !Lobby.Players[0].bLoaded || !Lobby.Players[1].bLoaded) return;
        static int32 Setup = 0;
        constexpr int32 Rows[] = {PaddleLobbyUI::Arena, PaddleLobbyUI::Duration, PaddleLobbyUI::Boost, PaddleLobbyUI::Team};
        if (Game && bPrivate && SmokeStep == 0 && Setup < UE_ARRAY_COUNT(Rows))
        {
            const int32 Row = Rows[Setup++];
            Player->FocusLobby(Row);
            Tap(EKeys::Gamepad_FaceButton_Bottom);
            if (Row != PaddleLobbyUI::Team)
            {
                Tap(EKeys::Gamepad_DPad_Down);
                Tap(EKeys::Gamepad_FaceButton_Bottom);
            }
            return;
        }
        if (bPrivate && (!Lobby.Players[0].bOrange || !Lobby.bUnlimited || Lobby.Minutes != 10)) return;
        if (Disable && Lobby.bReplays)
        {
            if (Game)
            {
                Player->FocusLobby(PaddleLobbyUI::Replays);
                Tap(EKeys::Enter);
                Tap(EKeys::Down);
                Tap(EKeys::Enter);
            }
            return;
        }
        if (SmokeStep == 0 && Lobby.Map != ExpectedMap)
        {
            if (Game)
            {
                Player->FocusLobby(PaddleLobbyUI::Map);
                Tap(EKeys::Enter);
                for (int32 I = 0; I < int32(ExpectedMap); ++I) Tap(EKeys::Down);
                Tap(EKeys::Enter);
            }
            return;
        }
        if (bPark && SmokeStep == 0 && Lobby.Park.Randomness != 30)
        {
            if (Game)
            {
                Player->SetParkStep(0, 7);
                Player->SetParkStep(1, 4);
                Player->SetParkStep(2, 3);
            }
            return;
        }
        if (bPark && !Game) Player->SetParkStep(1, 0); // Guests cannot override the host.
        const int32 Seat = Game ? 0 : 1;
        const FString Driver = Game ? TEXT("Riley") : TEXT("Sam");
        static bool bRenamed = false;
        if (!bRenamed)
        {
            bRenamed = true;
            Player->ChooseLobby(PaddleLobbyUI::Name);
            for (TCHAR C : Driver) Player->TypeName(C);
            Key(EKeys::Enter, IE_Pressed);
            Key(EKeys::Enter, IE_Released);
            return;
        }
        if (Lobby.Players[0].Name != TEXT("Riley") || Lobby.Players[1].Name != TEXT("Sam")) return;
        if (bVehicles && SmokeStep == 0)
        {
            static bool bSelected = false;
            if (!Game && !bSelected && Lobby.Players[0].bReady)
            {
                bSelected = true;
                Player->FocusLobby(PaddleLobbyUI::Ready);
                for (int32 Row : {PaddleLobbyUI::Team,PaddleLobbyUI::Name,PaddleLobbyUI::Garage})
                {
                    Flick(EKeys::Gamepad_LeftX,1);
                    if (Player->LobbyChoice != Row) UE_LOG(LogTemp, Error, TEXT("LAN TEST stick skipped a lobby field"));
                }
                Tap(EKeys::Gamepad_FaceButton_Bottom);
                if (!Player->IsGarage()) UE_LOG(LogTemp, Error, TEXT("LAN TEST garage did not open"));
                const int32 Target = PaddleSkins::ModelIndex(TEXT("Shift01"));
                for (int32 I=0; I<PaddleSkins::Models().Num() && Player->PreviewModel()!=Target; ++I)
                    Player->BrowseGarage(1);
                Key(EKeys::Escape, IE_Pressed);
                Key(EKeys::Escape, IE_Released);
                UE_LOG(LogTemp, Display, TEXT("LAN TEST chose SHIFT-01 in lobby"));
                return;
            }
            if (!Game && (!Cars[1]->HasShift() || Lobby.Players[1].bChoosingCar)) return;
        }
        if (Cars[0]->IsOrange() != bPrivate || Cars[1]->IsOrange() == bPrivate ||
            Player->GetActiveVisualStyle() != static_cast<EPaddleVisualStyle>(Lobby.Arena))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong team or arena"));
        if (Lobby.Players[Seat].bReady) return;
        static int32 LastVote = -1;
        if (LastVote == SmokeStep) return;
        if (!Game && !Lobby.Players[0].bReady) return;
        if (SmokeStep == 0)
        {
            // Exercise the same paths as a host browsing while the other driver watches.
            static int32 Picker = 0;
            constexpr int32 Fields[] = {PaddleLobbyUI::Format, PaddleLobbyUI::Arena, PaddleLobbyUI::Map,
                PaddleLobbyUI::Duration, PaddleLobbyUI::Boost, PaddleLobbyUI::Difficulty, PaddleLobbyUI::Replays};
            if (Game && Picker < UE_ARRAY_COUNT(Fields))
            {
                const int32 Row = Fields[Picker];
                static uint32 Seen = 0;
                static int32 Frames = 0;
                const bool Capture = FParse::Param(FCommandLine::Get(), TEXT("LanScreens"));
                if (!Frames)
                {
                    Seen = Lobby.Revision;
                    Player->FocusLobby(Row);
                    Tap(EKeys::Gamepad_FaceButton_Bottom);
                    const int32 Initial = Player->LobbyOption;
                    if (Initial == INDEX_NONE) UE_LOG(LogTemp, Error, TEXT("LAN TEST picker failed to open"));
                    if (Row == PaddleLobbyUI::Arena)
                        for (int32 I = 0; I < int32(EPaddleVisualStyle::Count); ++I) Tap(EKeys::Gamepad_DPad_Down);
                    else Tap(Initial ? EKeys::Gamepad_DPad_Up : EKeys::Gamepad_DPad_Down);
                    Tap(EKeys::Gamepad_DPad_Right);
                    if (Initial == Player->LobbyOption || Row != Player->LobbyChoice)
                        UE_LOG(LogTemp, Error, TEXT("LAN TEST picker did not capture navigation"));
                }
                ++Frames;
                if (Capture && Frames < 6) return;
                if (Capture && Frames == 6)
                {
                    FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("LobbyPicker%d.png"), Picker), true, false);
                    return;
                }
                if (Capture && FScreenshotRequest::IsScreenshotRequested()) return;
                Tap(EKeys::Gamepad_FaceButton_Right);
                Tap(EKeys::Enter);
                Tap(EKeys::Enter); // Accept the current value.
                if (Player->LobbyOption != INDEX_NONE || Player->LobbyChoice != Row || Lobby.Revision != Seen)
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST picker changed lobby on cancel or reselect"));
                if (Capture && Row == PaddleLobbyUI::Arena)
                {
                    // Use the lobby's design resolution to check hit testing with and without the park row.
                    const auto Widget = SNew(SPaddleLobby).Player(Player);
                    const float Extra = Player->ShowParkSettings() ? 82.f : 0.f;
                    const auto G = FGeometry::MakeRoot(FVector2f(1120,760+Extra), FSlateLayoutTransform());
                    const auto Click = [&](FVector2D P)
                    {
                        Widget->OnMouseButtonDown(G,FPointerEvent(0,P,P,TSet<FKey>{EKeys::LeftMouseButton},
                            EKeys::LeftMouseButton,0,{}));
                    };
                    Click({200,397});
                    const FVector2D Top(200,113);
                    Widget->OnMouseWheel(G,FPointerEvent(0,Top,Top,TSet<FKey>{},EKeys::Invalid,-1,{}));
                    if (Player->FirstLobbyOption != 1 || Player->LobbyOption != 1)
                        UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect arena scroll"));
                    Click({200,607+Extra}); // Clicking over Ready cancels without voting.
                    if (Player->LobbyOption != INDEX_NONE || Player->LobbyChoice != Row ||
                        Lobby.Revision != Seen || Lobby.Players[Seat].bReady)
                        UE_LOG(LogTemp, Error, TEXT("LAN TEST click passed through picker"));
                }
                Frames = 0;
                ++Picker;
                return;
            }
            static const double Start = FPlatformTime::Seconds();
            static bool bShot = false;
            if (!bShot && FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("LanLobby.png"), true, false);
            bShot = true;
            if (FPlatformTime::Seconds() - Start < .65) return;
        }
        LastVote = SmokeStep;
        CheckMap();
        Player->FocusLobby(PaddleLobbyUI::Ready);
        Key(EKeys::Enter, IE_Pressed);
        Key(EKeys::Enter, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST ready in lobby, seat %d, minutes %d, arena %d, guest ping %d"),
            Seat, Lobby.Minutes, Lobby.Arena, Lobby.Players[1].Ping);
        return;
    }
    if (SmokeStep == 1 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 2.)
    {
        static bool SentChat = false;
        if (!SentChat)
        {
            SentChat = true;
            Tap(Game ? EKeys::Two : EKeys::Gamepad_DPad_Right);
            Tap(Game ? EKeys::Two : EKeys::Gamepad_DPad_Up);
        }
    }
    if (SmokeStep == 1 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 1.5 &&
        FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
    {
        static bool bCaptured = false;
        if (!bCaptured) FScreenshotRequest::RequestScreenshot(TEXT("LanKickoff.png"), true, false);
        bCaptured = true;
    }
    if (GFrameCounter % 400 == 0)
        UE_LOG(LogTemp, Display, TEXT("LAN TEST phase %d clock %.2f boost %.1f/%.1f x %.0f/%.0f"),
            int32(Score.Phase), Score.Clock, Cars[0]->GetBoostCharge(), Cars[1]->GetBoostCharge(),
            Cars[0]->GetActorLocation().X, Cars[1]->GetActorLocation().X);
    if (SmokeStep == 0 && Score.Phase == EDuelPhase::Countdown)
    {
        if (bVehicles && (!Cars[1]->HasShift() || Cars[0]->HasShift()))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect car assignment at kickoff"));
        FirstPark = Lobby.LayoutSeed;
        if (Score.Clock != Duration || Player->InLobby()) UE_LOG(LogTemp, Error, TEXT("LAN TEST invalid kickoff"));
        if (Game)
        {
            Tap(EKeys::Four);
            Tap(EKeys::One); // Silence the guest on this PC only.
            const uint32 Revision = Lobby.Revision;
            Game->LobbyAction(Player, EPaddleLobbyAction::Map, Revision, {}, int32(PaddleMap::Cycle(Lobby.Map)));
            if (Lobby.Revision != Revision) UE_LOG(LogTemp, Error, TEXT("LAN TEST changed map after kickoff"));
        }
        Key(EKeys::F3, IE_Pressed);
        Key(EKeys::F3, IE_Released);
        if (!bShowNetwork) UE_LOG(LogTemp, Error, TEXT("LAN TEST cannot show network diagnostics"));
        const auto OtherCourt = static_cast<EPaddleVisualStyle>((Lobby.Arena + 1) % static_cast<int32>(EPaddleVisualStyle::Count));
        if (Player->SelectStyle(OtherCourt) || Player->GetActiveVisualStyle() != static_cast<EPaddleVisualStyle>(Lobby.Arena))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST changed the shared court during play"));
        Key(EKeys::W, IE_Pressed);
        Key(EKeys::LeftShift, IE_Pressed);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST driving"));
        ++SmokeStep;
    }
    else if (SmokeStep == 1 && Score.Phase == EDuelPhase::Playing &&
        (bPrivate ? Cars[0]->GetBoostCharge() > 99 && Cars[1]->GetBoostCharge() > 99 :
            Cars[0]->GetBoostCharge() < 30 && Cars[1]->GetBoostCharge() < 30) && Score.Clock < Duration - .2)
    {
        if (!Game)
        {
            // The same correction must reach all four hubs on the same frame.
            const auto* Skin = Car->GetSkinRoot();
            for (const auto& Hub : Car->GetWheelHubs())
            {
                const FVector Expected = Car->GetPresentationRoot()->GetComponentTransform().TransformPosition(Hub->GetRelativeLocation());
                if (Hub->GetAttachParent()!=Skin->GetAttachParent() || !Expected.Equals(Hub->GetComponentLocation(),.05))
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST detached wheel during prediction"));
            }
            UE_LOG(LogTemp, Display, TEXT("LAN TEST guest hubs aligned"));
        }
        if (!Game && !Ball->HasKickoffTouch())
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest did not simulate the kickoff hit"));
        if (!Game)
        {
            UE_LOG(LogTemp, Display, TEXT("LAN TEST kickoff correction car %.1f cm ball %.1f cm"), CarCorrectionCm, BallCorrectionCm);
            if (!FMath::IsFinite(CarCorrectionCm) || !FMath::IsFinite(BallCorrectionCm))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST invalid correction stats"));
        }
        Key(EKeys::F3, IE_Pressed);
        Key(EKeys::F3, IE_Released);
        if (bShowNetwork) UE_LOG(LogTemp, Error, TEXT("LAN TEST cannot hide network diagnostics"));
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
        const auto& Feed = Player->Chat.Lines;
        if (Feed.Num() != (Game ? 1 : 2) ||
            !Feed.ContainsByPredicate([](const auto& Line){ return Line.Seat == 0 && Line.Id == 5; }) ||
            (!Game && !Feed.ContainsByPredicate([](const auto& Line){ return Line.Seat == 1 && Line.Id == 4; })))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST quick chat global or mute failed"));
        if (Game)
        {
            Tap(EKeys::Four);
            Tap(EKeys::One);
            if (Player->Chat.MutedSeats) UE_LOG(LogTemp, Error, TEXT("LAN TEST unmute failed"));
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST quick chat global and mute"));
        // Each side hears the other car in its own mix: the host from its steps, the guest from its prediction.
        if (const auto* Mine = Cast<APaddleCar>(Player->GetPawn()))
        {
            const auto& Other = Mine->GetSoundInputs().Others[0];
            UE_LOG(LogTemp, Display, TEXT("LAN TEST %s hears the other car at fade %.2f, speed %.2f, throttle %.2f"),
                Game ? TEXT("host") : TEXT("guest"), Other.Fade.Load(), Other.Speed.Load(), Other.Throttle.Load());
            if (Other.Fade.Load() <= 0 || Other.Speed.Load() <= 0) UE_LOG(LogTemp, Error, TEXT("LAN TEST other car is silent"));
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST contact and boost on both cars"));
        ++SmokeStep;
    }
    else if (SmokeStep == 2 && Score.Clock < Duration - 1 && Score.Phase == EDuelPhase::Playing && Game)
    {
        if (bRaised || bSplit)
        {
            Ball->ResetTo(FVector(-4800, bSplit ? -1300 : 0, bSplit ? 250. : APaddleArena::RoofHeight * .5));
            Ball->Launch(FVector(-1200, 0, 0));
        }
        else Ball->ResetTo(FVector(-5400, 0, 140));
        ++SmokeStep;
    }
    else if ((SmokeStep == 2 || SmokeStep == 3) && Score.Phase == EDuelPhase::Goal &&
        Score.Blue == 0 && Score.Orange == 1 && !Score.bBlueScored)
    {
        if (Score.GoalCrossing.X >= -APaddleArena::HalfLength ||
            (bSplit && FMath::Abs(Score.GoalCrossing.Y+APaddleArena::SplitOffset)>100.) ||
            (bRaised && Score.GoalCrossing.Z<APaddleArena::RaisedGoalBase))
        {
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong goal crossing %s"), *Score.GoalCrossing.ToCompactString());
            return;
        }
        // Allow a physics step for the guest to reconcile the scripted teleport.
        if (!Game && Ball->GetActorLocation().X > -5000) return;
        if (Game && !bPark) Game->Clock = 0;
        CheckHitBursts(*Ball, TEXT("at the goal"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST orange scored"));
        // Private loopback guarantees both players have boost left after kickoff.
        SmokeStep = bPrivate ? Celebrate : 4;
        if (bPrivate) Key(EKeys::LeftShift, IE_Pressed);
    }
    else if (SmokeStep == Celebrate && (Score.Phase != EDuelPhase::Goal || Score.PhaseTime < .6))
    {
        if (Score.Phase != EDuelPhase::Goal || !Car->IsBoosting() || (Game && !Cars[1]->IsBoosting()))
        {
            UE_LOG(LogTemp, Error, TEXT("LAN TEST driver locked during celebration"));
        }
        else
        {
            UE_LOG(LogTemp, Display, TEXT("LAN TEST celebration boost"));
        }
        Key(EKeys::LeftShift, IE_Released);
        SmokeStep = 4;
    }
    else if (bPark && SmokeStep == 4 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 2.)
    {
        CheckPark();
        // Take the new kickoff. The next score also checks regeneration on a match winner.
        if (Game)
        {
            Key(EKeys::W, IE_Pressed);
            Key(EKeys::LeftShift, IE_Pressed);
        }
        SmokeStep = ParkKickoff;
    }
    else if (SmokeStep == ParkKickoff && Game && Score.Phase == EDuelPhase::Playing)
    {
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
        Ball->ResetTo(FVector(-5400, 0, 140));
        SmokeStep = ParkWinner;
    }
    else if (SmokeStep == ParkWinner && Game && Score.Phase == EDuelPhase::Goal)
    {
        Game->Clock = 0;
        SmokeStep = ParkKickoff;
    }
    else if (SmokeStep == ParkKickoff && Score.Phase == EDuelPhase::Finished && Lobby.LayoutSeed == FirstPark + 2)
    {
        CheckPark();
        SmokeStep = 4;
    }
    else if (SmokeStep == 4 && Score.Phase == EDuelPhase::Finished && Score.Orange == (bPark ? 2 : 1))
    {
        static bool SaidGG = false;
        if (!SaidGG)
        {
            CheckCareerResult(*Player, *this);
            SaidGG = true;
            Tap(EKeys::Gamepad_DPad_Right);
            Tap(EKeys::Gamepad_DPad_Left);
            if (Player->Chat.Group != INDEX_NONE || Player->GetResultChoice() != 0)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST chat changed results selection"));
        }
        static bool bResultShot = false;
        if (!bResultShot && FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
        {
            bResultShot = true;
            FScreenshotRequest::RequestScreenshot(TEXT("LanResults.png"), true, false);
            return;
        }
        // The guest votes first. The host can still preview and equip a
        // different car without clearing the guest's choice or the score.
        if (bVehicles && Game)
        {
            if (!(RematchVotes & 2)) return;
            static bool bChanged = false;
            if (!bChanged)
            {
                bChanged = true;
                Flick(EKeys::Gamepad_LeftY,-1);
                Tap(EKeys::Gamepad_FaceButton_Bottom);
                if (!Player->IsGarage() || !Lobby.Players[0].bChoosingCar)
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST missing results garage"));
                Flick(EKeys::Gamepad_LeftX,1);
                Tap(EKeys::Gamepad_FaceButton_Right);
                Flick(EKeys::Gamepad_LeftY,1);
                if (Player->IsGarage() || Player->GetResultChoice()!=0 || !(RematchVotes & 2))
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST lost selection or opponent vote"));
                return;
            }
            if (Cars[0]->SeatModel != PaddleSkins::ModelIndex(TEXT("ModernRally"))) return;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST changed car on results screen"));
        }
        // A split decision must return both players to the lobby.
        const FKey Result = bPrivate && Game ? EKeys::L : EKeys::Enter;
        Key(Result, IE_Pressed);
        Key(Result, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST final, %s"), Result == EKeys::L ? TEXT("return to lobby") : TEXT("vote"));
        ++SmokeStep;
    }
    else if (SmokeStep == 5 && Game && bVehicles && Score.Phase == EDuelPhase::Countdown)
    {
        // Face the same clear stretch of side bank for every random kickoff.
        static bool Placed = false;
        if (!Placed && Score.PhaseTime < 2.5)
        {
            Cars[1]->ResetTo(APaddleCar::PlacementFor(FVector(1200,500,APaddleCar::RestMassHeight),90));
            Placed = true;
        }
    }
    else if (SmokeStep == 5 && Game && Score.Phase == EDuelPhase::Kickoff && Cars[1]->GetVelocity().Z > 150)
    {
        JumpStarted = FPlatformTime::Seconds();
        ++SmokeStep;
    }
    else if (SmokeStep == 6 && Game && FPlatformTime::Seconds() - JumpStarted > 3)
    {
        // The reference test's side impact, away from the kickoff ball. Let the
        // regular host contact and respawn rules decide what happens.
        FVector Victim(0, 1400, APaddleCar::RestMassHeight);
        if (bVehicles)
        {
            static bool bSawSprint = false;
            if (Cars[1]->FormStep != APaddleCar::WalkStep) return;
            if (!bSawSprint && Cars[1]->GetVelocity().Size2D() > 610)
            {
                bSawSprint = true;
                UE_LOG(LogTemp, Display, TEXT("LAN TEST SHIFT-01 sprint on host"));
            }
            static bool Skated = false, Climbed = false, Jumped = false;
            const auto& Runner = *Cars[1];
            Skated |= Runner.Walker.SprintTime >= .5 && Runner.GetVelocity().Size2D() > 1750.;
            Climbed |= Skated && Runner.GetActorUpVector().Y < -.95 && !Runner.Walker.bAirborne;
            Jumped |= Climbed && Runner.Walker.bAirborne && Runner.GetVelocity().Y < -700.;
            if (!Jumped || Runner.Walker.bAirborne || Runner.GetVelocity().Size() > 15) return;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST SHIFT-01 skate wall jump landed on host"));
            Victim = Cars[1]->GetActorLocation();
        }
        else Cars[1]->ResetTo(APaddleCar::PlacementFor(Victim, 90));
        const FVector Attack = bVehicles ? FVector::RightVector : FVector::ForwardVector;
        Cars[0]->ResetTo(APaddleCar::PlacementFor(Victim - Attack * 500., bVehicles ? 90 : 0));
        Cars[0]->Launch(Attack * 2250.);
        Key(EKeys::W, IE_Pressed);
        Key(EKeys::LeftShift, IE_Pressed);
        ++SmokeStep;
    }
    else if (SmokeStep == 7 && Game && Cars[1]->IsOut() && Cars[1]->IsHidden() && Frame.Cars[1].Respawn)
    {
        // The replicated hidden flag can arrive before the local car's presentation tick.
        if (Cars[1]->GetRespawnDelay() > 2.9) return;
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
        CheckExplosion();
        UE_LOG(LogTemp, Display, TEXT("LAN TEST host demolition"));
        // The kickoff ball is untouched during the jump and demolition.
        // Seed an exact, non-default clock and score before dropping the link.
        if (bReconnect)
        {
            Game->BlueGoals = 2;
            Game->OrangeGoals = 1;
            Game->Clock = 87.25;
        }
        ++SmokeStep;
    }
    // After the opening shots: an open menu keeps Enter, which the guest needs to skip them.
    else if (SmokeStep == 5 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime <= FPaddleCinema::Countdown && !Game &&
        Score.Blue == 0 && Score.Orange == 0 && Score.Clock == Duration && !RematchVotes)
    {
        if (bVehicles && Cars[0]->SeatModel != PaddleSkins::ModelIndex(TEXT("ModernRally")))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST remote result car never arrived"));
        Tap(EKeys::Gamepad_Special_Right);
        LeaveButton(false);
        Player->SelectMenuSection(APaddlePlayerController::VideoTab);
        if (!Player->IsControlsMenuOpen() || GetWorld()->IsPaused() ||
            (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")) && !Player->RefreshMenuPreview()))
        {
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest settings or preview failed"));
        }
        ++SmokeStep;
    }
    else if (SmokeStep == 6 && !Game && Score.PhaseTime < 2.4)
    {
        Key(EKeys::Escape, IE_Pressed);
        Key(EKeys::Escape, IE_Released);
        ++SmokeStep;
    }
    else if (SmokeStep == 7 && !Game && Score.Phase == EDuelPhase::Kickoff)
    {
        JumpStarted = FPlatformTime::Seconds();
        Key(EKeys::E, IE_Pressed);
        ++SmokeStep;
    }
    else if ((SmokeStep == 8 || SmokeStep == 9) && !Game)
    {
        const double Elapsed = (FPlatformTime::Seconds() - JumpStarted) * 1000.;
        static const bool bFlip = FParse::Param(FCommandLine::Get(), TEXT("TestRapidFlip"));
        static const bool bDouble = FParse::Param(FCommandLine::Get(), TEXT("TestDoubleJump"));
        const bool bRapid = bFlip || bDouble;
        if (LocalJumpMs < 0 && Cars[1]->GetVelocity().Z > 150) LocalJumpMs = Elapsed;
        if (ServerJumpMs < 0 && Frame.Cars[1].Body.Velocity.Z > 150) ServerJumpMs = Elapsed;
        if (bRapid)
        {
            if (RapidStage == 0 && Elapsed >= 30)
            {
                Key(EKeys::E, IE_Released);
                if (bFlip) Key(EKeys::W, IE_Pressed);
                ++RapidStage;
            }
            else if (RapidStage == 1 && Elapsed >= 65)
            {
                Key(EKeys::E, IE_Pressed);
                ++RapidStage;
            }
            else if (RapidStage == 2 && Elapsed >= 95)
            {
                Key(EKeys::E, IE_Released);
                if (bFlip) Key(EKeys::W, IE_Released);
                ++RapidStage;
                ++SmokeStep;
            }
            auto Moved = [](const FVector& V) { return bFlip ? V.Size2D() > 350 : V.Z > 500; };
            bSawLocalMove |= Moved(Cars[1]->GetVelocity());
            bSawServerMove |= Moved(Frame.Cars[1].Body.Velocity);
        }
        else if (SmokeStep == 8 && Elapsed >= 100)
        {
            Key(EKeys::E, IE_Released);
            ++SmokeStep;
        }
        if (Elapsed < 2000) return;
        const double Error = FVector::Dist(Cars[1]->GetActorLocation(), Frame.Cars[1].Body.Position);
        // A dropped input burst can leave the host still descending when the
        // guest lands. Keep the two-second sample, then check settled distance
        // after both simulations have had two seconds to perform the jump.
        if (bDouble)
        {
            const double LocalZ = Cars[1]->GetVelocity().Z;
            const double HostZ = Frame.Cars[1].Body.Velocity.Z;
            if (!bCheckedLanding)
            {
                UE_LOG(LogTemp, Display, TEXT("LAN TEST double at 2s error %.1f cm vertical speed local %.1f host %.1f cm/s"),
                    Error, LocalZ, HostZ);
                bCheckedLanding = true;
            }
            if (Elapsed < 2000. + FMath::Min(ServerJumpMs, 500.)) return;
            if (FMath::Abs(LocalZ) > 150. || FMath::Abs(HostZ) > 150.)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST double jump failed to land"));
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST replayed hit bursts %d"), Ball->GetReplayHitsShown());
        // Without screenshots both players may skip the replay before it reaches the kickoff hit.
        if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")) && Lobby.bReplays && !Ball->GetReplayHitsShown())
            UE_LOG(LogTemp, Error, TEXT("LAN TEST the goal replay showed no hit"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST jump local %.1f ms host reply %.1f ms settled error %.1f cm"),
            LocalJumpMs, ServerJumpMs, Error);
        int32 Rtt = 0;
        FParse::Value(FCommandLine::Get(), TEXT("LanTestRtt="), Rtt);
        if (bRapid)
        {
            UE_LOG(LogTemp, Display, TEXT("LAN TEST rapid %s local %d host %d"), bFlip ? TEXT("flip") : TEXT("double jump"),
                bSawLocalMove, bSawServerMove);
            if (RapidStage != 3 || !bSawLocalMove || !bSawServerMove || Frame.Cars[1].ConsumedJumps != 2)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST rapid jump mismatch, host consumed %u"), Frame.Cars[1].ConsumedJumps);
        }
        const double Travel = bFlip ? Frame.Cars[1].Body.Velocity.Size() * Rtt * .001 : 0.;
        if (LocalJumpMs < 0 || ServerJumpMs < 0 || (Rtt >= 60 && LocalJumpMs >= ServerJumpMs) || !(Error < 15 + Travel))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest jump prediction or convergence failed"));
        ++SmokeStep;
    }
    else if (bVehicles && SmokeStep == 10 && !Game && !Cars[1]->IsOut())
    {
        static int32 Stage = 0;
        static double Charge = 0.;
        if (Stage == 0)
        {
            Key(EKeys::T, IE_Pressed);
            Key(EKeys::T, IE_Released);
            UE_LOG(LogTemp, Display, TEXT("LAN TEST requested transformation"));
            ++Stage;
        }
        else if (Stage == 1 && Frame.Cars[1].FormStep == APaddleCar::WalkStep)
        {
            Tap(EKeys::T);
            ++Stage;
        }
        else if (Stage == 2 && !Frame.Cars[1].FormStep && !Cars[1]->IsShiftActive())
        {
            UE_LOG(LogTemp, Display, TEXT("LAN TEST folded back to driving"));
            Tap(EKeys::T);
            ++Stage;
        }
        else if (Stage == 3 && Cars[1]->FormStep == APaddleCar::WalkStep)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("LanWalker.png"), true, false);
            Charge = Cars[1]->GetBoostCharge();
            if (Cars[1]->IsBallCameraActive()) Tap(EKeys::V);
            Key(EKeys::W, IE_Pressed);
            Key(EKeys::LeftShift, IE_Pressed);
            ++Stage;
        }
        else if (Stage == 4 && Frame.Cars[1].Body.Velocity.Size2D() > 610)
        {
            if (Cars[1]->GetBoostCharge() < Charge)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST sprint spent boost"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST SHIFT-01 sprint on guest"));
            ++Stage;
        }
        else if (Stage == 5 && Frame.Cars[1].Body.Velocity.Size2D() > 1750. && Cars[1]->Walker.SprintTime >= .5)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("LanSkate.png"), true, false);
            ++Stage;
        }
        else if (Stage == 6 && Cars[1]->GetActorUpVector().Y < -.95 &&
            Frame.Cars[1].Body.Position.Z > 450. && Frame.Cars[1].Body.Rotation.Quaternion().GetUpVector().Y < -.95)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("LanWallRun.png"), true, false);
            Key(EKeys::W, IE_Released);
            Key(EKeys::LeftShift, IE_Released);
            Tap(EKeys::E);
            Tap(EKeys::V);
            ++Stage;
        }
        else if (Stage == 7 && Cars[1]->Walker.bAirborne && Cars[1]->GetVelocity().Y < -700.)
        {
            if (!Cars[1]->IsBallCameraActive() || Cars[1]->GetBoostCharge() < Charge)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST lost ball cam or boost on wall jump"));
            ++Stage;
        }
        else if (Stage == 8 && Frame.Cars[1].Body.Velocity.Y < -700. && Cars[1]->GetActorUpVector().Z > .96)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("LanWallJump.png"), true, false);
            UE_LOG(LogTemp, Display, TEXT("LAN TEST SHIFT-01 skate wall jump confirmed on guest"));
            ++Stage;
        }
    }
    else if (SmokeStep == 10 && !Game && Cars[1]->IsOut() && Cars[1]->IsHidden() && Frame.Cars[1].Respawn)
    {
        // The replicated hidden flag can arrive before the local car's presentation tick.
        if (Cars[1]->GetRespawnDelay() > 2.9) return;
        CheckExplosion();
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest demolition"));
        ++SmokeStep;
    }
    else if (SmokeStep == 11 && !Game && !Cars[1]->IsOut() && !Cars[1]->IsHidden() && !Frame.Cars[1].Respawn &&
        Cars[1]->GetActorLocation().X * (bPrivate ? -1 : 1) > 4000 && FVector::Dist(Cars[1]->GetActorLocation(), Frame.Cars[1].Body.Position) < 15)
    {
        if (bVehicles && (!Cars[1]->HasShift() || Cars[1]->IsShiftActive()))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong respawn form"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest respawn"));
        if (bGuestExit)
        {
            ++SmokeStep;
            Tap(EKeys::Gamepad_Special_Right);
            LeaveButton(true);
            return;
        }
        if (bReconnect)
        {
            if (Score.Blue != 2 || Score.Orange != 1 || Score.Clock != 87.25f)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST guest did not see score before loss"));
            bDropped = true;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST closing guest transport"));
            GetWorld()->GetNetDriver()->ServerConnection->Close();
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest passed"));
        FPlatformMisc::RequestExit(false);
        ++SmokeStep;
    }
}
// Exercise the real lobby and listen host. Add the first bot before the
// guests join so human votes have a gap between seat 0 and seat 2.
void APaddleLanState::RunFlexibleTest(int32 Humans, bool Uneven)
{
    using namespace PaddleLobbyUI;
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
    const int32 Seat = LocalSeat();
    if (!Player || Seat < 0 || !Ball || (!Game && (!bReady || !ClientStyle))) return;
    const bool TestSeries = FParse::Param(FCommandLine::Get(), TEXT("TestSeries"));
    const bool Recovery = TestSeries && FParse::Param(FCommandLine::Get(), TEXT("TestReconnect"));
    const bool Screens = Game && FParse::Param(FCommandLine::Get(), TEXT("LanScreens"));
    if (Game && FPlatformTime::Seconds() > SoakLastUpdate + 3.)
    {
        SoakLastUpdate = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("LAN TEST flex stage %d phase %d clock %.2f ball %s"), SmokeStep,
            int32(Score.Phase), Score.Clock, *Ball->GetActorLocation().ToCompactString());
    }
    if (Score.Phase == EDuelPhase::Training && Player->InLobby())
    {
        if (Recovery && Lobby.bResuming)
        {
            if (Lobby.Count() != Lobby.Capacity() || !Lobby.Players[Seat].bLoaded || Lobby.Players[Seat].bReady || SmokeStep == 9) return;
            if (Series.Orange != 1 || Series.Count(2) != Humans || Series.Totals.Players[1].Goals != 1 ||
                Score.Stats.MatchId != Series.Totals.MatchId || !Series.Remaining)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST lost series on reconnect"));
            Player->ChooseLobby(Ready);
            SmokeStep = 9;
            return;
        }
        if (Game && SmokeStep == 0)
        {
            Game->SetMatchSeed(16);
            Player->ChooseLobby(Format);
            Player->HighlightLobbyOption(Uneven ? 2 : 1);
            Player->LobbyInput(EKeys::Enter);
            if (TestSeries)
            {
                for (int32 Row : {SeriesLength, Rotation, BreakTime})
                {
                    Player->ChooseLobby(Row);
                    Player->HighlightLobbyOption(Row == SeriesLength ? 1 : Row == Rotation ? 2 : 0);
                    Player->LobbyInput(EKeys::Enter);
                }
                if (Lobby.BestOf != 3 || Lobby.BreakSeconds != 10 || Lobby.Rotation != EPaddleRotation::Vote ||
                    Player->LobbyRowEnabled(TeamRotation)) UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong series options"));
            }
            Player->ChooseLobby(Difficulty);
            Player->HighlightLobbyOption(int32(EPaddleBotLevel::Pro));
            Player->LobbyInput(EKeys::Enter);
            Player->ChooseLobby(BlueBot);
            Player->ChooseLobby(Remove1);
            Player->ChooseLobby(Remove1);
            if (Cars[1] || Lobby.Occupied(1)) UE_LOG(LogTemp, Error, TEXT("LAN TEST bot removal failed"));
            if (!Uneven) Player->ChooseLobby(OrangeBot);
            SmokeStep = 1;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST flexible open"));
            return;
        }
        if (Lobby.Humans() != Humans || SmokeStep >= 2) return;
        if (Lobby.Count() != Lobby.Capacity())
        {
            if (Game) Player->ChooseLobby(Lobby.TeamSize(false) < 2 ? BlueBot : OrangeBot);
            return;
        }
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (!IsValid(Cars[I]) || !Lobby.Players[I].bLoaded) return;
        if (Lobby.bUneven != Uneven || Lobby.Difficulty != EPaddleBotLevel::Pro ||
            (!Uneven && Lobby.Human(1)) || (Humans == 2 && Lobby.Players[2].bOrange))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect flexible roster"));
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (Cars[I]->IsOrange() != Lobby.Players[I].bOrange ||
                Cars[I]->IsBotDriver() != (Game && !Lobby.Human(I)) ||
                (Cars[I]->IsBotDriver() && Cars[I]->BotLevel != Lobby.Difficulty))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect bot authority or team %d"), I);
        if (Screens)
        {
            static const double Start = FPlatformTime::Seconds();
            static bool Captured = false;
            if (FPlatformTime::Seconds() - Start < .75) return;
            if (!Captured)
            {
                Captured = true;
                FScreenshotRequest::RequestScreenshot(TEXT("FlexLobby.png"), true, false);
                return;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST flex ready seat %d mask %u"), Seat, Lobby.HumanMask());
        Player->ChooseLobby(Ready);
        SmokeStep = 2;
    }
    else if (SmokeStep == 9 && Score.Phase == EDuelPhase::Finished)
    {
        if (Series.Orange != 1 || Series.Totals.Players[1].Goals != 1 || !Series.Remaining)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST double-counted series win"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST series resumed seat %d"), Seat);
        SmokeStep = 8;
    }
    else if (SmokeStep == 8 && Score.Phase == EDuelPhase::Countdown)
    {
        if (Series.Orange != 1 || Lobby.Arena != Series.Arenas[2] || Series.Count(2) != Humans ||
            Score.Stats.MatchId == Series.Totals.MatchId || Score.Orange || Score.Blue)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong game two court, votes or score"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST series game two seat %d"), Seat);
        SmokeStep = 2;
    }
    else if (Screens && SmokeStep == 2 && Score.Phase == EDuelPhase::Countdown && Humans == 1)
    {
        // The paired driver starts in front of this camera. Look back to test the off-screen cue.
        static int32 Rear = 0;
        const auto Look = [&](EInputEvent Event) {
            Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                EKeys::B, Event, FPlatformTime::Cycles64()));
        };
        if (Rear == 0 && Score.PhaseTime < 2.5f)
        {
            Look(IE_Pressed);
            Rear = 1;
        }
        else if (Rear == 1 && Score.PhaseTime < 1.8f)
        {
            FScreenshotRequest::RequestScreenshot(TEXT("TeamRear.png"), true, false);
            Rear = 2;
        }
        else if (Rear == 2 && Score.PhaseTime < 1.2f)
        {
            Look(IE_Released);
            Rear = 3;
        }
    }
    else if (SmokeStep == 2 && Score.Phase == EDuelPhase::Kickoff)
    {
        for (int32 I = 1; I < Lobby.Capacity(); ++I)
            if (!Lobby.Human(I) && !Frame.Cars[I].Throttle) return;
        if (Game && Humans < 3 && Cars[1]->bCoverTeammate == Cars[3]->bCoverTeammate)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST both bots took same role"));
        CheckTeamKickoff(*this);
        // Keep both the initial teammate panel and the series scoreboard capture.
        if (Screens) FScreenshotRequest::RequestScreenshot(
            TestSeries && Series.Orange == 1 ? TEXT("SeriesKickoff.png") : TEXT("TeamBots.png"), true, false);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST flex kickoff seats %d"), Lobby.Capacity());
        SmokeStep = 3;
    }
    else if (SmokeStep == 3 && Game && Score.Phase == EDuelPhase::Kickoff && Uneven)
    {
        Cars[1]->ResetTo(APaddleCar::PlacementFor(FVector(400,0,APaddleCar::RestMassHeight),180));
        Cars[1]->Launch(FVector(-1800,0,0));
        SmokeStep = 4;
    }
    else if ((SmokeStep == 3 || SmokeStep == 4) && Game && Score.Phase == EDuelPhase::Playing && Score.Clock < 299.)
    {
        // Clear the goal mouth even if an idle human drew the central kickoff spot.
        UE_LOG(LogTemp, Display, TEXT("LAN TEST flex attacking after live kickoff"));
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (I != 1) Cars[I]->ResetTo(APaddleCar::PlacementFor(FVector(800*I,2200,APaddleCar::RestMassHeight),0));
        // The orange driver makes real contact and scores.
        Game->MatchTracker.Kickoff();
        Ball->ResetTo(FVector(-4550,0,APaddleBall::Radius));
        Cars[1]->ResetTo(APaddleCar::PlacementFor(FVector(-4150,0,APaddleCar::RestMassHeight),180));
        Cars[1]->Launch(FVector(-2250,0,0));
        SmokeStep = 5;
    }
    else if (Game && Score.Phase == EDuelPhase::Goal) Game->Clock = 0;
    else if (Score.Phase == EDuelPhase::Finished && SmokeStep < 6)
    {
        const auto* Saved = UPaddleCareerSave::Load(Player->GetCareer()->Slot);
        const auto& Tables = Saved->Current().Tables;
        const auto Mode = Uneven ? EPaddleCareerMode::Uneven : EPaddleCareerMode::WithBots;
        const int32 Games = TestSeries ? Series.Orange : 1;
        if (Score.Stats.Scorer != 1 || Score.Orange != 1 || Tables[0].Games() != Games ||
            Tables[int32(Mode)].Games() != Games || Tables[1].Games() || Tables[2].Games() || Tables[3].Games())
            UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect flexible goal or career"));
        if (TestSeries && Games == 1)
        {
            if (Series.Totals.Players[1].Goals != 1 || Series.Arenas[2] == Lobby.Arena)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect first game"));
            if (Series.Votes[Seat] != 3)
            {
                static bool Sent = false;
                if (!Sent)
                {
                    Sent = true;
                    for (const auto Event : {IE_Pressed, IE_Released})
                        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                            EKeys::Q, Event, FPlatformTime::Cycles64()));
                }
                return;
            }
            if (Series.Count(2) != Humans || Series.Remaining > 9) return;
            static bool VoteCaptured = false;
            if (Screens && !VoteCaptured)
            {
                // Give Slate a frame to draw the votes before the solo host
                // opens the Garage and immediately advances to the next game.
                VoteCaptured = true;
                FScreenshotRequest::RequestScreenshot(TEXT("SeriesVote.png"), true, false);
                return;
            }
            SmokeStep = 8;
            // Solo exercises an early start after the Garage. Network runs use the timer.
            if (Humans == 1)
            {
                Player->OpenMatchGarage();
                if (!Player->IsGarage() || !Lobby.Players[Seat].bChoosingCar)
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST series garage did not open"));
                Player->BrowseGarage(1);
                Player->CloseGarage();
                Player->ServerLanReady(Score.Stats.MatchId, true);
                if (!Lobby.bAdvancing) UE_LOG(LogTemp, Error, TEXT("LAN TEST early start failed"));
            }
            if (Recovery && !Game)
            {
                UE_LOG(LogTemp, Display, TEXT("LAN TEST closing guest transport"));
                GetWorld()->GetNetDriver()->ServerConnection->Close();
            }
            return;
        }
        if (Screens)
        {
            static const double Start = FPlatformTime::Seconds();
            if (FPlatformTime::Seconds() - Start < .4) return;
            static bool Captured = false;
            if (!Captured)
            {
                Captured = true;
                FScreenshotRequest::RequestScreenshot(TEXT("FlexStats.png"), true, false);
                return;
            }
        }
        if (TestSeries)
        {
            if (Games != 2 || !Series.Complete(Lobby.BestOf) || Series.Remaining ||
                Series.Totals.Players[1].Goals != 2 || Series.Totals.MatchId != Score.Stats.MatchId)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect series totals"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST series clinch seat %d"), Seat);
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST flex career seat %d"), Seat);
        for (const auto Event : {IE_Pressed, IE_Released})
            Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                EKeys::Enter, Event, FPlatformTime::Cycles64()));
        SmokeStep = 6;
    }
    else if (SmokeStep == 6 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < (Game ? 1.f : 2.5f))
    {
        if (Score.Blue || Score.Orange || RematchVotes || Series.Orange || Series.Totals.MatchId.IsValid())
            UE_LOG(LogTemp, Error, TEXT("LAN TEST stale rematch"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST flex rematch seat %d"), Seat);
        SmokeStep = 7;
        if (Game)
        {
            Player->RequestHome();
            Player->ChooseHome(1);
            if (Player->IsConfirmingLeave() || Player->bShowMouseCursor)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST stale confirmation during travel"));
        }
    }
}

// Four independent processes. Seat 3 changes sides, every car drives, then
// the first guest drops mid-rematch while seats 2 and 3 stay connected.
void APaddleLanState::RunDoublesTest()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
    static const bool bSplit = FParse::Param(FCommandLine::Get(), TEXT("TestSplitGoals"));
    static const bool bVehicles = FParse::Param(FCommandLine::Get(), TEXT("TestVehicles"));
    static uint8 DrivingSeats = 0;
    static const int32 SoakSeconds = []()
    {
        int32 Seconds = 0;
        FParse::Value(FCommandLine::Get(), TEXT("LanSoakSeconds="), Seconds);
        return Seconds;
    }();
    static double RespawnObserved = 0.;
    const bool Screens = Game && FParse::Param(FCommandLine::Get(), TEXT("LanScreens"));
    const int32 Seat = LocalSeat();
    if (!Player || Seat < 0 || !Ball || (!Game && (!bReady || !ClientStyle))) return;
    TGuardValue<bool> AllowController(Player->bTestControllerInput, true);
    auto Key = [Player](FKey Button, EInputEvent Event)
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Button, Event, FPlatformTime::Cycles64()));
    };
    if (Score.Phase == EDuelPhase::Training && Player->InLobby())
    {
        if (bSplit && Lobby.Map != EPaddleMap::SplitGoals)
        {
            if (Game && !Lobby.bResuming)
            {
                Player->ChooseLobby(PaddleLobbyUI::Map);
                for (int32 I = 0; I < int32(EPaddleMap::SplitGoals); ++I) Player->LobbyInput(EKeys::Down);
                Player->LobbyInput(EKeys::Enter);
            }
            return;
        }
        if (Game && !Lobby.bDoubles)
        {
            DrivingSeats = 0;
            Game->SetMatchSeed(16);
            Player->ChooseLobby(PaddleLobbyUI::Format);
            Player->LobbyInput(EKeys::Gamepad_DPad_Down);
            Player->LobbyInput(EKeys::Gamepad_FaceButton_Bottom);
            UE_LOG(LogTemp, Display, TEXT("LAN TEST doubles open"));
            return;
        }
        if (Lobby.bResuming && Lobby.Count() == 3 && SmokeStep == 13)
        {
            if (Cars[1] || !Cars[2] || !Cars[3] || Lobby.Occupied(1) || Lobby.CanStart())
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong vacancy"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST first guest reserved, remaining seats stable"));
            SmokeStep = 6;
        }
        if (Lobby.Count() != 4) return;
        for (int32 I = 0; I < 4; ++I)
            if (!IsValid(Cars[I]) || !Lobby.Players[I].bLoaded) return;
        if (!Lobby.Players[0].bOrange)
        {
            if (Seat == 3 && SmokeStep == 0)
            {
                Player->ChooseLobby(PaddleLobbyUI::Team);
                SmokeStep = 1;
            }
            return;
        }
        if (SmokeStep == 2 || SmokeStep == 7) return;
        if (bSplit)
        {
            const auto* Arena = Game ? Game->GetArena() : ClientArena.Get();
            if (!Arena || Arena->GetMap() != Lobby.Map)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong doubles map"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST map %s"), PaddleMap::Name(Lobby.Map));
        }
        for (int32 I = 0; I < 4; ++I)
            if (Cars[I]->IsOrange() != (I < 2) || Cars[I]->IsBotDriver() || Lobby.Players[I].bOrange != (I < 2))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST bad doubles team for %d"), I);
        if (Lobby.bResuming && (Score.Blue != 2 || Score.Orange != 1 || Score.Clock != 87.25f))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST score lost on reconnect"));
        if (Screens && !Lobby.bResuming)
            FScreenshotRequest::RequestScreenshot(TEXT("LanLobby.png"), true, false);
        SmokeStep = Lobby.bResuming ? 7 : 2;
        UE_LOG(LogTemp, Display, TEXT("LAN TEST doubles ready seat %d"), Seat);
        Player->ChooseLobby(PaddleLobbyUI::Ready);
    }
    else if (SmokeStep == 2 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 2)
    {
        for (int32 I = 0; I < 4; ++I)
        {
            if (Cars[I]->GetActorLocation().X * (I < 2 ? 1 : -1) < 2000)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong kickoff side %d"), I);
            for (int32 J = 0; J < I; ++J)
                if (FVector::Dist(Cars[I]->GetActorLocation(), Cars[J]->GetActorLocation()) < 300)
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST overlapping kickoff"));
        }
        // After the swap, only seats 0 and 1 belong to Orange. The host
        // must never see the other pair's private call on its own client.
        const auto Tap = [&](FKey Button) { Key(Button,IE_Pressed); Key(Button,IE_Released); };
        CheckTeamKickoff(*this);
        if (Seat == 0) { Tap(EKeys::Five); Tap(EKeys::One); }
        if (Seat == 1) { Tap(EKeys::One); Tap(EKeys::Three); }
        if (Seat == 2) { Tap(EKeys::Gamepad_DPad_Up); Tap(EKeys::Gamepad_DPad_Up); }
        if (Seat == 3) { Tap(EKeys::Two); Tap(EKeys::Two); }
        if (Screens) FScreenshotRequest::RequestScreenshot(TEXT("LanKickoff.png"), true, false);
        Key(EKeys::W, IE_Pressed);
        Key(EKeys::LeftShift, IE_Pressed);
        SmokeStep = 3;
    }
    else if (SmokeStep == 3 && Screens && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 1.)
    {
        static bool Captured = false;
        if (!Captured)
        {
            Captured = true;
            Key(EKeys::Gamepad_FaceButton_Right,IE_Pressed);
            Key(EKeys::Gamepad_FaceButton_Right,IE_Released);
            if (Player->Chat.Group != PaddleChat::Tactics) UE_LOG(LogTemp, Error, TEXT("LAN TEST tactics shortcut"));
            FScreenshotRequest::RequestScreenshot(TEXT("LanChat.png"), true, false);
        }
    }
    else if (SmokeStep == 3 && Score.Phase == EDuelPhase::Kickoff)
    {
        for (int32 I = 0; I < 4; ++I)
        {
            const auto& View = Frame.Cars[I];
            if (View.Throttle > 0 && (View.Buttons & 4) && (I == 0 || View.Sequence) && View.Body.Velocity.Size() > 200.)
                DrivingSeats |= 1 << I;
        }
    }
    else if (SmokeStep == 3 && Score.Phase == EDuelPhase::Playing && Score.Clock < 299.8f)
    {
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
        for (int32 I = 0; I < 4; ++I)
            if (!(DrivingSeats & (1 << I)) || (Lobby.bUnlimited ? Frame.Cars[I].Boost != 10000 : Frame.Cars[I].Boost >= 3300))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST missing input for %d"), I);
        const auto& Feed = Player->Chat.Lines;
        const bool Pass = Feed.ContainsByPredicate([](const auto& Line){
            return Line.Seat == 0 && Line.Id == PaddleChat::Tactics * PaddleChat::Choices;
        });
        if (Pass != (Seat < 2) || Feed.Num() != (Seat < 2 ? 3 : 2) || !Feed.ContainsByPredicate([](const auto& Line){ return Line.Seat == 3 && Line.Id == 5; }) ||
            !Feed.ContainsByPredicate([Seat](const auto& Line){
                return Seat < 2 ? Line.Seat == 1 && Line.Id == 2 : Line.Seat == 2 && Line.Id == 0;
            }))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST team chat routing failed for seat %d"),Seat);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST quick chat teams and global seat %d"),Seat);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST four cars drove"));
        CheckHitBursts(*Ball, TEXT("after kickoff"));
        if (Screens && !SoakSeconds) Key(EKeys::Tab, IE_Pressed);
        SmokeStep = SoakSeconds ? 20 : 4;
        SoakLastUpdate = SoakStarted = FPlatformTime::Seconds();
        if (SoakSeconds) UE_LOG(LogTemp, Display, TEXT("LAN TEST soak started for %d s"), SoakSeconds);
    }
    else if (SmokeStep == 20)
    {
        // Keep four independent input streams active through real physics, goals
        // and kickoffs. The host signals the end using the final ten seconds.
        const double Now = FPlatformTime::Seconds();
        if (Frame.Step != SoakFrame)
        {
            SoakFrame = Frame.Step;
            SoakLastUpdate = Now;
        }
        if (Now - SoakLastUpdate > 3. || Frame.Ball.Position.ContainsNaN() || Lobby.Count() != 4)
        {
            UE_LOG(LogTemp, Error, TEXT("LAN TEST stalled doubles soak or invalid ball"));
            SoakLastUpdate = Now;
        }
        const int32 Pulse = int32((Now - SoakStarted) * 2.);
        if (Pulse != SoakPulse)
        {
            SoakPulse = Pulse;
            if (Pulse % 20 == 0)
                UE_LOG(LogTemp, Display, TEXT("LAN TEST soak %.0f s phase %d clock %.1f frame %u"),
                    Now - SoakStarted, int32(Score.Phase), Score.Clock, Frame.Step);
            for (int32 I = 0; I < 4; ++I)
                if (!IsValid(Cars[I]) || Frame.Cars[I].Body.Position.ContainsNaN() || Frame.Cars[I].Body.Velocity.ContainsNaN())
                    UE_LOG(LogTemp, Error, TEXT("LAN TEST invalid driver %d"), I);
            // After a natural goal, drive straight to the next kickoff ball.
            // Circling here can leave all four cars missing it indefinitely.
            if (Score.Phase != EDuelPhase::Playing)
            {
                if (Game && Score.Phase == EDuelPhase::Goal) Game->MatchRandom.Initialize(16);
                Key(EKeys::W, IE_Pressed);
                Key(Seat % 2 ? EKeys::A : EKeys::D, IE_Released);
                Key(EKeys::E, IE_Released);
            }
            else
            {
                if (Pulse % 8 == 0) Key(EKeys::W, IE_Pressed);
                if (Pulse % 8 == 6) Key(EKeys::W, IE_Released);
                if (Pulse % 4 == 0) Key(Seat % 2 ? EKeys::A : EKeys::D, IE_Pressed);
                if (Pulse % 4 == 2) Key(Seat % 2 ? EKeys::A : EKeys::D, IE_Released);
                if ((Pulse + Seat) % 10 == 0) Key(EKeys::E, IE_Pressed);
                if ((Pulse + Seat) % 10 == 1) Key(EKeys::E, IE_Released);
            }
        }
        if (Game && Score.Clock < 30 && Score.Clock > 11) Game->Clock = 240;
        if (Game && Now - SoakStarted >= SoakSeconds && Score.Phase == EDuelPhase::Playing && Score.Clock > 11)
        {
            Game->BlueGoals = Game->OrangeGoals = 0;
            Ball->ResetTo(FVector(0,0,500));
            Game->Clock = 10.;
        }
        if (Score.Clock <= 11)
        {
            Key(EKeys::W, IE_Released);
            Key(Seat % 2 ? EKeys::A : EKeys::D, IE_Released);
            Key(EKeys::E, IE_Released);
            for (int32 I = 1; I < 4; ++I)
                if (Lobby.Players[I].Ping < 0) UE_LOG(LogTemp, Error, TEXT("LAN TEST missing live ping %d"), I);
            UE_LOG(LogTemp, Display, TEXT("LAN TEST soak complete %.1f s, pings %d %d %d"),
                Now - SoakStarted, Lobby.Players[1].Ping, Lobby.Players[2].Ping, Lobby.Players[3].Ping);
            SmokeStep = 4;
        }
    }
    else if (SmokeStep == 4 && Screens && !SoakSeconds && Score.Clock < 299.5f && Score.Clock >= 299.f)
    {
        static bool Captured = false;
        if (!Captured) FScreenshotRequest::RequestScreenshot(TEXT("LanLive.png"), true, false);
        Captured = true;
    }
    else if (SmokeStep == 4 && Game && Score.Phase == EDuelPhase::Playing && Score.Clock < (SoakSeconds ? 9.f : 299.f))
    {
        if (Screens && !SoakSeconds) Key(EKeys::Tab, IE_Released);
        // Feed the ball across goal. The guest's actual car contact must earn
        // the shot and goal, and the host should receive the assist.
        const double Y = bSplit ? APaddleArena::SplitOffset : 0.;
        Game->MatchTracker.Kickoff();
        for (auto& Driver : Game->MatchTracker.Stats.Players) Driver = {};
        Game->MatchTracker.Touch(0,true,Game->RuleSteps * PaddlePhysics::StepSeconds,Lobby.Map,
            FVector(-4550,Y-400,100),FVector::ZeroVector,FVector(0,800,0));
        Ball->ResetTo(FVector(-4550,Y,APaddleBall::Radius));
        Cars[1]->ResetTo(APaddleCar::PlacementFor(FVector(-4150,Y,APaddleCar::RestMassHeight),180));
        Cars[1]->Launch(FVector(-2250,0,0));
        SmokeStep = 14;
    }
    else if (SmokeStep == 14 && Game && Score.Phase == EDuelPhase::Goal)
    {
        Game->Clock = 0;
        static bool Captured = false;
        if (!Captured && Score.PhaseTime < 1.f && Screens)
        {
            FScreenshotRequest::RequestScreenshot(TEXT("LanGoal.png"), true, false);
            Captured = true;
        }
    }
    else if ((SmokeStep == 4 || SmokeStep == 14) && Score.Phase == EDuelPhase::Finished && Score.Orange == 1 && !Score.Blue)
    {
        if (Screens)
        {
            static const double Start = FPlatformTime::Seconds();
            if (FPlatformTime::Seconds() - Start < .25) return;
            // Let the renderer capture the results before the last vote resets the match.
            static bool Captured = false;
            if (!Captured)
            {
                FScreenshotRequest::RequestScreenshot(TEXT("LanStats.png"), true, false);
                Captured = true;
                return;
            }
        }
        const auto& Stats = Score.Stats;
        CheckCareerResult(*Player, *this);
        if (Stats.Scorer != 1 || Stats.Assist != 0 || Stats.Players[0].Assists != 1 ||
            Stats.Players[1].Goals != 1 || Stats.Players[1].Shots != 1 || Stats.GoalKmh <= 0 ||
            Stats.MvpMask(3) != 2)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong guest goal or host assist"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST stats guest goal %d km/h host assist"), Stats.GoalKmh);
        // Drivers on opposite teams browse at the same time. Everyone can
        // still vote independently, including while both Garages are open.
        if (bVehicles && (Seat == 0 || Seat == 3))
        {
            Player->OpenMatchGarage();
            const int32 Target = PaddleSkins::ModelIndex(TEXT("Shift01"));
            for (int32 I = 0; I < PaddleSkins::Models().Num() && Player->PreviewModel() != Target; ++I)
                Player->BrowseGarage(1);
            Player->CloseGarage();
        }
        Key(EKeys::Enter, IE_Pressed);
        Key(EKeys::Enter, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST doubles rematch vote"));
        SmokeStep = 5;
    }
    else if (bVehicles && SmokeStep == 5 && Score.Phase == EDuelPhase::Kickoff)
    {
        for (int32 I = 0; I < 4; ++I)
            if (Cars[I]->HasShift() != (I == 0 || I == 3))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong SHIFT-01 assignment for seat %d"), I);
        Key(EKeys::T, IE_Pressed);
        Key(EKeys::T, IE_Released);
        SmokeStep = 15;
    }
    else if ((SmokeStep == 5 || SmokeStep == 15) && Score.Phase == EDuelPhase::Kickoff)
    {
        if (bVehicles)
        {
            if (Frame.Cars[0].FormStep != APaddleCar::WalkStep || Frame.Cars[3].FormStep != APaddleCar::WalkStep) return;
            if (Frame.Cars[1].FormStep || Frame.Cars[2].FormStep)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST non-transforming car changed shape"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST simultaneous host and guest SHIFT-01"));
        }
        if (Score.Stats.Players[0].Points() || Score.Stats.Players[1].Points() || Score.Stats.GoalKmh)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST stats leaked into rematch"));
        if (Seat == 2)
        {
            Key(EKeys::W, IE_Pressed);
            Key(EKeys::LeftShift, IE_Pressed);
        }
        SmokeStep = 10;
    }
    else if (SmokeStep == 10 && Game && Frame.Cars[2].Throttle > 0)
    {
        // Check a pair that never includes the host. Keep the kickoff ball untouched.
        Cars[2]->ResetTo(APaddleCar::PlacementFor(FVector(-500, 1400, APaddleCar::RestMassHeight), 0));
        Cars[2]->Launch(FVector(2250, 0, 0));
        Cars[1]->ResetTo(APaddleCar::PlacementFor(FVector(0, 1400, APaddleCar::RestMassHeight), 90));
        SmokeStep = 11;
    }
    else if ((SmokeStep == 10 || SmokeStep == 11) && Cars[1]->IsOut() && Frame.Cars[1].Respawn)
    {
        if (Seat == 2)
        {
            Key(EKeys::W, IE_Released);
            Key(EKeys::LeftShift, IE_Released);
        }
        if (Screens) FScreenshotRequest::RequestScreenshot(TEXT("TeamRespawn.png"), true, false);
        SmokeStep = 12;
    }
    else if (SmokeStep == 12 && !Cars[1]->IsOut() && !Frame.Cars[1].Respawn && Cars[1]->GetActorLocation().X > 4000)
    {
        RespawnObserved = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest pair demolition and respawn"));
        SmokeStep = 13;
    }
    else if (SmokeStep == 13 && Score.Phase == EDuelPhase::Kickoff)
    {
        if (Game)
        {
            Game->MatchTracker.Stats.Players[1].Saves = 2;
            Game->BlueGoals = 2;
            Game->OrangeGoals = 1;
            Game->Clock = 87.25;
        }
        // Give the other clients time to observe the respawn before the scripted
        // disconnect removes this car and switches them back to the lobby.
        if (Seat == 1 && Score.Clock == 87.25f && Score.Blue == 2 && Score.Orange == 1
            && FPlatformTime::Seconds() - RespawnObserved >= .35)
        {
            SmokeStep = 9;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST closing guest transport"));
            GetWorld()->GetNetDriver()->ServerConnection->Close();
        }
    }
    // RequestKickoff starts the clock before the physics step places the
    // cars. Check both the fresh host frame and the applied client pose.
    else if (SmokeStep == 7 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 2.5)
    {
        if (bVehicles && (!Cars[0]->HasShift() || !Cars[3]->HasShift() ||
            Cars[0]->FormStep || Cars[3]->FormStep || Frame.Cars[0].FormStep || Frame.Cars[3].FormStep))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST incorrect doubles model or form after reconnect: models %d/%d steps %d/%d frame %d/%d"),
                Cars[0]->SeatModel, Cars[3]->SeatModel, Cars[0]->FormStep, Cars[3]->FormStep,
                Frame.Cars[0].FormStep, Frame.Cars[3].FormStep);
        if (Score.Stats.Players[1].Saves != 2)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST missing saves after rejoin"));
        if (Score.Blue != 2 || Score.Orange != 1 || Score.Clock != 87.25f || Lobby.bResuming)
            UE_LOG(LogTemp, Error, TEXT("LAN TEST invalid doubles resume"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST resumed 2-1 with 87.25 seconds after rejoin"));
        SmokeStep = 8;
    }
    else if (Game && SmokeStep == 8 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 1.5)
    {
        SmokeStep = 9;
        Player->RequestHome();
        Player->ChooseHome(1);
    }
}
#endif

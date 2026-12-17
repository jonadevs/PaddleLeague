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
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"
#include "SPaddleLobby.h"

// Tools/TestLan.ps1 launches two independent processes. Use the actual keyboard bindings,
// possession, input RPCs and replicated views. Script the goal, clock and setup for the demolition.
void APaddleLanState::RunSmokeTest()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    // Two straight centre kickoffs so the smoke drivers can contest both by holding W.
    if (Game && SmokeStep == 0 && !Game->IsDuel()) Game->SetMatchSeed(16);
    static const bool bReconnect = FParse::Param(FCommandLine::Get(), TEXT("TestReconnect"));
    static const bool bGuestExit = FParse::Param(FCommandLine::Get(), TEXT("TestGuestExit"));
    static const bool bExpire = FParse::Param(FCommandLine::Get(), TEXT("TestSeatExpiry"));
    static const bool bRelease = FParse::Param(FCommandLine::Get(), TEXT("TestSeatRelease"));
    const bool bResume = !bExpire && !bRelease;
    static const bool bRaised = FParse::Param(FCommandLine::Get(), TEXT("TestRaisedGoals"));
    static const bool bPark = FParse::Param(FCommandLine::Get(), TEXT("TestReshuffle"));
    const auto ExpectedMap = bPark ? EPaddleMap::Reshuffle : bRaised ? EPaddleMap::RaisedGoals : EPaddleMap::Standard;
    static bool bDropped = false;
    static uint32 FirstPark = 0;
    constexpr int32 ParkKickoff = -1;
    constexpr int32 ParkWinner = -2;
    if (Game && SmokeStep == 8 && !GuestCar && Score.Phase == EDuelPhase::Training)
    {
        if (bReconnect)
        {
            if (Lobby.Players.Num() != 1 || Lobby.Players[0].bReady || RematchVotes || LobbyVotes ||
                !Lobby.bResuming || ReservedSeconds <= 0 || Score.Blue != 2 || Score.Orange != 1 || Score.Clock != 87.25f ||
                Game->GuestSeat.Allows(TEXT("192.0.2.77")))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST stale host lobby after drop"));
            if (bExpire)
            {
                Game->GuestSeat.Until = FPlatformTime::Seconds();
                Game->CheckReservation();
            }
            else if (bRelease)
            {
                CastChecked<APaddlePlayerController>(HostCar->GetController())->ChooseLobby(PaddleLobbyUI::Team);
            }
            else if (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("SeatReserved.png"), true, false);
            if (!bResume && (Game->GuestSeat.Waiting() || ReservedSeconds || Lobby.bResuming || Score.Blue || Score.Orange))
                UE_LOG(LogTemp, Error, TEXT("LAN TEST seat still held after reset"));
            SmokeStep = 12;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST host waiting for rejoin"));
            return;
        }
        if (bGuestExit)
        {
            if (Lobby.bResuming || ReservedSeconds || Game->GuestSeat.Waiting() || Score.Blue || Score.Orange)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST deliberate departure held the seat"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST voluntary exit released seat"));
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST host passed"));
        FPlatformMisc::RequestExit(false);
        ++SmokeStep;
        return;
    }
    if (!HostCar || !GuestCar || !Ball || (!Game && (!bReady || !ClientStyle))) return;
    auto* Car = Game ? HostCar.Get() : GuestCar.Get();
    auto* Player = Cast<APaddlePlayerController>(Car->GetController());
    if (!Player || !Player->IsLocalController() || Player->GetPawn() != Car || HostCar->IsBotDriver() || GuestCar->IsBotDriver()) return;
    auto Key = [Player](FKey Button, EInputEvent Event)
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Button, Event, FPlatformTime::Cycles64()));
    };
    const bool bPrivate = Player->IsPrivateMatch();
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
            const auto WallAt = [&](double Z, double X)
            {
                FHitResult Hit;
                return GetWorld()->LineTraceSingleByObjectType(Hit, {0,0,Z}, {Side*6200,0,Z},
                    FCollisionObjectQueryParams(ECC_WorldStatic)) && FMath::IsNearlyEqual(Hit.ImpactPoint.X, Side*X, 1.);
            };
            if (!WallAt(320, bRaised ? 5120 : 6000) || !WallAt(1024, bRaised ? 6000 : 5120))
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
                HostCar->IsOrange() != bPrivate || GuestCar->IsOrange() == bPrivate || Lobby.bResuming != bResume ||
                Lobby.Players[1].Name != (bResume ? TEXT("Sam") : TEXT("Player 2")) ||
                Player->LobbyRowEnabled(PaddleLobbyUI::Team) == bResume || !bScoreMatches)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST stale settings or score on rejoin"));
            CheckMap();
            Player->ChooseLobby(PaddleLobbyUI::Ready);
            SmokeStep = 13;
        }
        else if (SmokeStep == 13 && Score.Phase == EDuelPhase::Countdown)
        {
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
            Player->ChooseLobby(Rows[Setup++]);
            return;
        }
        if (bPrivate && (!Lobby.Players[0].bOrange || !Lobby.bUnlimited || Lobby.Minutes != 10)) return;
        if (SmokeStep == 0 && Lobby.Map != ExpectedMap)
        {
            if (Game)
            {
                Player->FocusLobby(PaddleLobbyUI::Map);
                Key(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed);
                Key(EKeys::Gamepad_FaceButton_Bottom, IE_Released);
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
        if (HostCar->IsOrange() != bPrivate || GuestCar->IsOrange() == bPrivate ||
            Player->GetActiveVisualStyle() != static_cast<EPaddleVisualStyle>(Lobby.Arena))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST wrong team or arena"));
        if (Lobby.Players[Seat].bReady) return;
        static int32 LastVote = -1;
        if (LastVote == SmokeStep) return;
        if (!Game && !Lobby.Players[0].bReady) return;
        if (SmokeStep == 0)
        {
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
    if (SmokeStep == 1 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 1.5 &&
        FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
    {
        static bool bCaptured = false;
        if (!bCaptured) FScreenshotRequest::RequestScreenshot(TEXT("LanKickoff.png"), true, false);
        bCaptured = true;
    }
    if (GFrameCounter % 400 == 0)
        UE_LOG(LogTemp, Display, TEXT("LAN TEST phase %d clock %.2f boost %.1f/%.1f x %.0f/%.0f"),
            int32(Score.Phase), Score.Clock, HostCar->GetBoostCharge(), GuestCar->GetBoostCharge(),
            HostCar->GetActorLocation().X, GuestCar->GetActorLocation().X);
    if (SmokeStep == 0 && Score.Phase == EDuelPhase::Countdown)
    {
        FirstPark = Lobby.LayoutSeed;
        if (Score.Clock != Duration || Player->InLobby()) UE_LOG(LogTemp, Error, TEXT("LAN TEST invalid kickoff"));
        if (Game)
        {
            const uint32 Revision = Lobby.Revision;
            Player->ServerLobbyAction(EPaddleLobbyAction::Map, Revision, {});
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
        (bPrivate ? HostCar->GetBoostCharge() > 99 && GuestCar->GetBoostCharge() > 99 :
            HostCar->GetBoostCharge() < 30 && GuestCar->GetBoostCharge() < 30) && Score.Clock < Duration - .2)
    {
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
        UE_LOG(LogTemp, Display, TEXT("LAN TEST contact and boost on both cars"));
        ++SmokeStep;
    }
    else if (SmokeStep == 2 && Score.Clock < Duration - 1 && Score.Phase == EDuelPhase::Playing && Game)
    {
        if (bRaised)
        {
            Ball->ResetTo(FVector(-4800, 0, APaddleArena::RoofHeight * .5));
            Ball->Launch(FVector(-1200, 0, 0));
        }
        else Ball->ResetTo(FVector(-5400, 0, 140));
        ++SmokeStep;
    }
    else if ((SmokeStep == 2 || SmokeStep == 3) && Score.Phase == EDuelPhase::Goal &&
        Score.Blue == 0 && Score.Orange == 1 && !Score.bBlueScored)
    {
        // Allow a physics step for the guest to reconcile the scripted teleport.
        if (!Game && Ball->GetActorLocation().X > -5000) return;
        if (Game && !bPark) Game->Clock = 0;
        UE_LOG(LogTemp, Display, TEXT("LAN TEST orange scored"));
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
        // A split decision must return both players to the lobby.
        const FKey Result = bPrivate && Game ? EKeys::L : EKeys::Enter;
        Key(Result, IE_Pressed);
        Key(Result, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST final, %s"), Result == EKeys::L ? TEXT("return to lobby") : TEXT("vote"));
        ++SmokeStep;
    }
    else if (SmokeStep == 5 && Game && Score.Phase == EDuelPhase::Kickoff && GuestCar->GetVelocity().Z > 150)
    {
        JumpStarted = FPlatformTime::Seconds();
        ++SmokeStep;
    }
    else if (SmokeStep == 6 && Game && FPlatformTime::Seconds() - JumpStarted > 3)
    {
        // The reference test's side impact, away from the kickoff ball. Let the
        // regular host contact and respawn rules decide what happens.
        HostCar->ResetTo(APaddleCar::PlacementFor(FVector(-500, 1400, APaddleCar::RestMassHeight), 0));
        HostCar->Launch(FVector(2250, 0, 0));
        GuestCar->ResetTo(APaddleCar::PlacementFor(FVector(0, 1400, APaddleCar::RestMassHeight), 90));
        Key(EKeys::W, IE_Pressed);
        Key(EKeys::LeftShift, IE_Pressed);
        ++SmokeStep;
    }
    else if (SmokeStep == 7 && Game && GuestCar->IsOut())
    {
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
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
    else if (SmokeStep == 5 && Score.Phase == EDuelPhase::Countdown && !Game &&
        Score.Blue == 0 && Score.Orange == 0 && Score.Clock == Duration && !RematchVotes)
    {
        Key(EKeys::Escape, IE_Pressed);
        Key(EKeys::Escape, IE_Released);
        Player->SelectMenuSection(2);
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
        if (LocalJumpMs < 0 && GuestCar->GetVelocity().Z > 150) LocalJumpMs = Elapsed;
        if (ServerJumpMs < 0 && Frame.Guest.Body.Velocity.Z > 150) ServerJumpMs = Elapsed;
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
            bSawLocalMove |= Moved(GuestCar->GetVelocity());
            bSawServerMove |= Moved(Frame.Guest.Body.Velocity);
        }
        else if (SmokeStep == 8 && Elapsed >= 100)
        {
            Key(EKeys::E, IE_Released);
            ++SmokeStep;
        }
        if (Elapsed < 2000) return;
        const double Error = FVector::Dist(GuestCar->GetActorLocation(), Frame.Guest.Body.Position);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST jump local %.1f ms host reply %.1f ms settled error %.1f cm"),
            LocalJumpMs, ServerJumpMs, Error);
        int32 Rtt = 0;
        FParse::Value(FCommandLine::Get(), TEXT("LanTestRtt="), Rtt);
        if (bRapid)
        {
            UE_LOG(LogTemp, Display, TEXT("LAN TEST rapid %s local %d host %d"), bFlip ? TEXT("flip") : TEXT("double jump"),
                bSawLocalMove, bSawServerMove);
            if (RapidStage != 3 || !bSawLocalMove || !bSawServerMove || Frame.Guest.ConsumedJumps != 2)
                UE_LOG(LogTemp, Error, TEXT("LAN TEST rapid jump mismatch, host consumed %u"), Frame.Guest.ConsumedJumps);
        }
        const double Travel = bFlip ? Frame.Guest.Body.Velocity.Size() * Rtt * .001 : 0.;
        if (LocalJumpMs < 0 || ServerJumpMs < 0 || (Rtt >= 60 && LocalJumpMs >= ServerJumpMs) || !(Error < 15 + Travel))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest jump prediction or convergence failed"));
        ++SmokeStep;
    }
    else if (SmokeStep == 10 && !Game && GuestCar->IsOut() && GuestCar->IsHidden() && Frame.Guest.Respawn)
    {
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest demolition"));
        ++SmokeStep;
    }
    else if (SmokeStep == 11 && !Game && !GuestCar->IsOut() && !GuestCar->IsHidden() && !Frame.Guest.Respawn &&
        GuestCar->GetActorLocation().X * (bPrivate ? -1 : 1) > 4000 && FVector::Dist(GuestCar->GetActorLocation(), Frame.Guest.Body.Position) < 15)
    {
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest respawn"));
        if (bGuestExit)
        {
            ++SmokeStep;
            Player->RequestHome();
            Player->ChooseHome(1);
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
#endif

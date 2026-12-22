#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleWarmup.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePhysics.h"
#include "PaddlePlayerController.h"
#include "SPaddleLobby.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleWarmupRulesTest, "PaddleLeague.Online.WarmupRules",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleWarmupRulesTest::RunTest(const FString& Parameters)
{
    FPaddleLobby Lobby;
    TestTrue(TEXT("On by default"), Lobby.bWarmup && FPaddleWarmup::Allowed(Lobby, EDuelPhase::Training, false));
    for (const EDuelPhase Phase : {EDuelPhase::Countdown, EDuelPhase::Kickoff, EDuelPhase::Playing, EDuelPhase::Goal,
        EDuelPhase::Replay, EDuelPhase::Finished})
        TestFalse(TEXT("Never during a match"), FPaddleWarmup::Allowed(Lobby, Phase, false));
    TestFalse(TEXT("Never while a match is held"), FPaddleWarmup::Allowed(Lobby, EDuelPhase::Training, true));
    Lobby.bResuming = true;
    TestFalse(TEXT("Never while a match resumes"), FPaddleWarmup::Allowed(Lobby, EDuelPhase::Training, false));
    Lobby.bResuming = false;
    Lobby.bAdvancing = true;
    TestFalse(TEXT("Never between the games of a series"), FPaddleWarmup::Allowed(Lobby, EDuelPhase::Training, false));
    Lobby.bAdvancing = false;
    Lobby.bWarmup = false;
    TestFalse(TEXT("The host switched it off"), FPaddleWarmup::Allowed(Lobby, EDuelPhase::Training, false));

    FPaddleWarmup Warmup;
    TestFalse(TEXT("Closed at first"), Warmup.IsOffered());
    TestFalse(TEXT("Offered, nobody drives"), Warmup.Update(true, false));
    TestTrue(TEXT("Open"), Warmup.IsOffered() && !Warmup.IsRunning());
    TestFalse(TEXT("No goal while it stands still"), Warmup.StepBall(true, true, true));
    TestTrue(TEXT("The first driver starts it"), Warmup.Update(true, true) && Warmup.IsRunning());
    TestFalse(TEXT("The second only joins"), Warmup.Update(true, true));
    TestFalse(TEXT("Play goes on"), Warmup.StepBall(false, false, false));
    TestTrue(TEXT("A lost ball comes straight back"), Warmup.StepBall(false, false, true));
    TestFalse(TEXT("A goal waits"), Warmup.StepBall(true, true, false));
    TestTrue(TEXT("Blue scored"), Warmup.State == EPaddleWarmup::Goal && Warmup.bBlueScored && Warmup.IsRunning());
    int32 Steps = 1;
    while (!Warmup.StepBall(true, true, false) && Steps < 1000) ++Steps;
    TestEqual(TEXT("Then the ball returns"), Steps, PaddlePhysics::StepsFor(FPaddleWarmup::GoalSeconds));
    TestTrue(TEXT("And play goes on"), Warmup.State == EPaddleWarmup::Live);
    Warmup.StepBall(true, false, false);
    TestFalse(TEXT("Orange scored"), Warmup.bBlueScored);
    TestFalse(TEXT("A match ends it at once"), Warmup.Update(false, true));
    TestTrue(TEXT("Nothing of it remains"), !Warmup.IsOffered() && !Warmup.GoalSteps);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleWarmupLobbyTest, "PaddleLeague.Online.WarmupLobby",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleWarmupLobbyTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    TestTrue(TEXT("Drive alone"), Lobby.Apply(0, A::Drive, 0) && Lobby.Driving() == 1);
    TestFalse(TEXT("Already driving"), Lobby.Apply(0, A::Drive, 0));
    TestFalse(TEXT("An empty seat stays empty"), Lobby.Apply(1, A::Drive, 0));
    Lobby.Connect(1);
    TestTrue(TEXT("A new friend leaves the driver alone"), Lobby.Players[0].bDriving && !Lobby.Players[1].bDriving);
    const uint32 Seen = Lobby.Revision;
    Lobby.Apply(0, A::Loaded, Seen);
    Lobby.Apply(1, A::Loaded, Seen);
    TestTrue(TEXT("Ready on the pitch"), Lobby.Apply(0, A::Ready, Seen) && Lobby.Players[0].bReady);
    TestTrue(TEXT("Park"), Lobby.Apply(0, A::Park, Seen) && !Lobby.Players[0].bDriving);
    TestTrue(TEXT("Parking keeps the vote"), Lobby.Players[0].bReady && Lobby.Revision == Seen);
    TestTrue(TEXT("Back again with a stale revision"), Lobby.Apply(0, A::Drive, Seen - 1) && Lobby.Players[0].bReady);
    TestTrue(TEXT("Take it back"), Lobby.Apply(0, A::Unready, Seen) && !Lobby.Players[0].bReady);
    TestTrue(TEXT("The garage leaves the pitch"), Lobby.Apply(0, A::BrowseCar, Seen) && !Lobby.Players[0].bDriving);
    TestFalse(TEXT("Not from the garage"), Lobby.Apply(0, A::Drive, Seen));
    TestTrue(TEXT("Leave the garage"), Lobby.Apply(0, A::EquipCar, Seen) && Lobby.Apply(0, A::Drive, Seen));

    // Every room setting keeps the drivers where they are and asks for new votes.
    Lobby.Apply(1, A::Drive, Seen);
    for (const auto& [Action, Option] : {TPair<A, int32>{A::Map, 1}, {A::Arena, 1}, {A::Duration, 0}, {A::Boost, 1},
        {A::Format, 1}, {A::SwapTeams, 0}})
    {
        Lobby.Apply(0, A::Loaded, Lobby.Revision);
        Lobby.Apply(0, A::Ready, Lobby.Revision);
        TestTrue(TEXT("Change a setting"), Lobby.Apply(0, Action, Lobby.Revision, {}, Option));
        TestTrue(TEXT("Everyone drives on, nobody is ready"), Lobby.Driving() == 2 && !Lobby.Players[0].bReady);
    }
    TestTrue(TEXT("Add a bot"), Lobby.Apply(0, A::AddBot, Lobby.Revision, {}, 0) || Lobby.Apply(0, A::AddBot, Lobby.Revision, {}, 1));
    TestEqual(TEXT("A bot does not count as a driver"), Lobby.Driving(), 2);
    TestFalse(TEXT("A bot can't be sent out"), Lobby.Apply(2, A::Drive, Lobby.Revision));
    TestFalse(TEXT("A guest can't switch it off"), Lobby.Apply(1, A::WarmUp, Lobby.Revision, {}, 1));
    TestTrue(TEXT("The host can"), Lobby.Apply(0, A::WarmUp, Lobby.Revision, {}, 1) && !Lobby.bWarmup && !Lobby.Driving());
    TestFalse(TEXT("Then nobody drives"), Lobby.Apply(1, A::Drive, Lobby.Revision));
    TestTrue(TEXT("On again"), Lobby.Apply(0, A::WarmUp, Lobby.Revision, {}, 0) && Lobby.Apply(1, A::Drive, Lobby.Revision));
    Lobby.DisconnectGuest(1);
    TestEqual(TEXT("Leaving frees the seat"), Lobby.Driving(), 0);
    Lobby.bResuming = true;
    TestFalse(TEXT("Not while a match resumes"), Lobby.Apply(0, A::Drive, Lobby.Revision));
    Lobby.bResuming = false;
    Lobby.bAdvancing = true;
    TestFalse(TEXT("Not between games"), Lobby.Apply(0, A::Drive, Lobby.Revision));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleWarmupKeysTest, "PaddleLeague.Online.WarmupKeys",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleWarmupKeysTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!TestNotNull(TEXT("Player"), Player)) return false;
    const TArray<FKey> Pad = Player->Bindings, Keys = Player->KeyboardBindings;
    ON_SCOPE_EXIT { Player->Bindings = Pad; Player->KeyboardBindings = Keys; };
    Player->Bindings = GetDefault<APaddlePlayerController>()->Bindings;
    // Whatever this profile has bound, start with both keys free, as by default.
    for (FKey& Key : Player->KeyboardBindings)
        if (Key == EKeys::Enter || Key == EKeys::BackSpace) Key = EKeys::Invalid;
    const auto Free = [&](bool bPad)
    {
        const FKey Key = Player->WarmupReadyKey(bPad);
        // The practice reset is idle in a room, so it may share its button.
        return !Key.IsValid() || Key == Player->Bindings[int32(EPaddleControl::ResetPractice)] || !Player->IsBoundToControl(Key);
    };
    TestTrue(TEXT("Default keys"), Player->WarmupReadyKey(false) == EKeys::Enter && Player->WarmupReadyKey(true) == EKeys::Gamepad_Special_Left);
    TestTrue(TEXT("Default keys drive nothing"), Free(false) && Free(true));
    Player->KeyboardBindings[int32(EPaddleControl::Jump)] = EKeys::Enter;
    Player->Bindings[int32(EPaddleControl::Jump)] = EKeys::Gamepad_Special_Left;
    TestTrue(TEXT("Jump keeps its keys"), Player->WarmupReadyKey(false) == EKeys::BackSpace &&
        Player->WarmupReadyKey(true) == EKeys::Gamepad_FaceButton_Right && Free(false) && Free(true));
    Player->Bindings[int32(EPaddleControl::Boost)] = EKeys::Gamepad_FaceButton_Right;
    TestFalse(TEXT("Both taken, so the lobby panel has to do"), Player->WarmupReadyKey(true).IsValid());
    TestFalse(TEXT("Nothing to answer outside a room"), Player->HandleWarmupInput(EKeys::Enter) || Player->HandleWarmupInput(EKeys::Escape));
    return true;
}

// Tools/TestLan.ps1 -Warmup. The host warms up alone, friends join one by one straight onto the pitch, one of them
// drops out and returns, the court and teams change, and everyone readies up at full speed. The match must then start
// clean. Later a guest drops out of the running match, which must resume and never turn into a warm-up. At the end
// everyone votes for the lobby, where a new warm-up is open.
// Guests report each finished part through their driver name, which is the only thing the host needs from them.
void APaddleLanState::RunWarmupTest(int32 Humans)
{
    using namespace PaddleLobbyUI;
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
    const int32 Seat = LocalSeat();
    // The world and this state are new after a reconnect. These tell a returning guest what it has already done.
    static bool bLeftWarmup = false, bLeftMatch = false;
    static double Since = 0;
    static bool bGoalSeen = false;
    static const bool bBots = FParse::Param(FCommandLine::Get(), TEXT("WarmupBots"));
    // The guest who drops out. Bots fill the first seats.
    const int32 Leaver = bBots ? 3 : 1;
    static const bool bScreens = FParse::Param(FCommandLine::Get(), TEXT("LanScreens"));
    if (!Player || Seat < 0 || !Ball || !IsValid(Cars[Seat]) || (!Game && (!bReady || !ClientStyle))) return;
    TGuardValue<bool> AllowController(Player->bTestControllerInput, true);
    auto& Car = *Cars[Seat];
    const double Now = FPlatformTime::Seconds();
    const auto Key = [Player](const FKey& Button, EInputEvent Event)
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Button, Event, FPlatformTime::Cycles64()));
    };
    const auto Tap = [&](const FKey& Button) { Key(Button, IE_Pressed); Key(Button, IE_Released); };
    const auto Drive = [&](bool bOn)
    {
        for (const FKey& Button : {EKeys::W, EKeys::LeftShift}) Key(Button, bOn ? IE_Pressed : IE_Released);
    };
    const auto Fail = [Seat](const TCHAR* What) { UE_LOG(LogTemp, Error, TEXT("LAN TEST warm-up seat %d: %s"), Seat, What); };
    const auto Next = [&](int32 Step) { SmokeStep = Step; Since = Now; };
    const auto Pick = [&](int32 Row, int32 Option)
    {
        Player->ChooseLobby(Row);
        Player->HighlightLobbyOption(Option);
        Player->LobbyInput(EKeys::Enter);
    };
    // A vote or a name can meet a room change on the way. Ask again until the host has it.
    static double Asked = 0;
    const auto Ask = [&] { if (Now - Asked < .6) return false; Asked = Now; return true; };
    const auto Report = [&](const TCHAR* Name)
    {
        if (Lobby.Players[Seat].Name == Name) return true;
        if (Ask()) Player->ServerLobbyAction(EPaddleLobbyAction::Rename, Lobby.Revision, Name);
        return false;
    };
    const auto Guests = [&](const TCHAR* Name)
    {
        for (int32 I = 1; I < Lobby.Capacity(); ++I)
            if (Lobby.Human(I) && Lobby.Players[I].Name != Name) return false;
        return Lobby.Humans() == Humans;
    };
    const auto Everyone = [&]
    {
        if (Lobby.Humans() != Humans || Lobby.Driving() != Humans || Lobby.Count() != Lobby.Capacity()) return false;
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (!IsValid(Cars[I]) || !Lobby.Players[I].bLoaded) return false;
        return true;
    };
    static double Told = 0;
    if (Now - Told > 3.)
    {
        Told = Now;
        UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up stage %d state %d phase %d humans %d driving %d revision %u car %s ball %s"),
            SmokeStep, int32(Warmup.State), int32(Score.Phase), Lobby.Humans(), Lobby.Driving(), Lobby.Revision,
            *Car.GetActorLocation().ToCompactString(), *Ball->GetActorLocation().ToCompactString());
    }

    // True at every moment of the run, on every PC.
    if (Warmup.IsOffered() && (Score.Phase != EDuelPhase::Training || Lobby.bResuming || Lobby.bAdvancing ||
        Score.Blue || Score.Orange || Score.Stats.MatchId.IsValid()))
        Fail(TEXT("offered while a match exists"));
    if (Lobby.bResuming && (Lobby.Driving() || OnPitch(Seat) || (Player->InLobby() && Player->LobbyRowEnabled(PaddleLobbyUI::Drive))))
        Fail(TEXT("drove during a paused match"));
    // Under packet loss the kickoff's frame can overtake the phase that belongs to it, as at any kickoff. Then the
    // phase must follow at once.
    static uint32 Round = 0;
    static double RoundAt = 0;
    if (Round != Frame.Round)
    {
        Round = Frame.Round;
        RoundAt = Now;
        if (Warmup.IsRunning()) UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up seat %d sees kickoff frame %u before its phase, boost %.1f"), Seat, Round, Car.GetBoostCharge());
    }
    if (Warmup.IsRunning())
    {
        for (const auto& Driver : Score.Stats.Players)
            if (Driver.Goals || Driver.Shots || Driver.Saves || Driver.Assists) Fail(TEXT("counted a statistic"));
        if (OnPitch(Seat) && !Player->InLobby() && Car.GetBoostCharge() < 99. && Now - RoundAt > .5) Fail(TEXT("boost ran down"));
        if (Warmup.State == EPaddleWarmup::Goal)
        {
            static bool bShot = false;
            if (bScreens && !bShot && OnPitch(Seat)) FScreenshotRequest::RequestScreenshot(TEXT("WarmupGoal.png"), true, false);
            bGoalSeen = bShot = true;
        }
    }

    constexpr int32 Kickoff = 20, Resumed = 30;
    if (SmokeStep < Kickoff && Score.Phase == EDuelPhase::Countdown && !bLeftMatch)
    {
        // The next physics step places the bodies, and a guest sees that frame a moment after the phase.
        static double Began = 0;
        if (!Began) Began = Now;
        if (Now - Began < 1.) return;
        if (!Frame.Round) Fail(TEXT("no kickoff frame"));
        if (SmokeStep != 9) Fail(TEXT("the match started early"));
        if (Warmup.IsOffered() || Lobby.Driving() || Player->InLobby()) Fail(TEXT("still open at kickoff"));
        if (Score.Blue || Score.Orange || Score.Clock != Lobby.Minutes * 60.f || !Score.Stats.MatchId.IsValid()) Fail(TEXT("wrong score or clock"));
        if (Lobby.bUnlimited || Ball->HasKickoffTouch()) Fail(TEXT("a warm-up touch or boost rule is left"));
        // The ball still settles by a few millimetres, as at every kickoff. Anything left of the warm-up moves sideways.
        const FVector BallAt = Ball->GetActorLocation(), BallV = Ball->GetVelocity();
        UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up seat %d kickoff ball %s speed %s, host %s speed %s"), Seat, *BallAt.ToCompactString(),
            *BallV.ToCompactString(), *FVector(Frame.Ball.Position).ToCompactString(), *FVector(Frame.Ball.Velocity).ToCompactString());
        if (Frame.Ball.Velocity.Size2D() > 5. || Frame.Ball.Position.Size2D() > 5. || BallV.Size2D() > 5. || BallAt.Size2D() > 5. ||
            FMath::Abs(BallAt.Z - APaddleBall::Radius) > 3. || FMath::Abs(BallV.Z) > 40.)
            Fail(TEXT("the ball is not at rest in the middle"));
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
        {
            const auto& View = Frame.Cars[I];
            const double Side = Lobby.Players[I].bOrange ? 1. : -1.;
            if (View.Boost != FMath::RoundToInt(APaddleCar::StartingBoost * 100.) ||
                !FMath::IsNearlyEqual(Cars[I]->GetBoostCharge(), APaddleCar::StartingBoost, .1)) Fail(TEXT("wrong starting boost"));
            if (View.Body.Velocity.Size2D() > 5. || View.Respawn || View.FormStep) Fail(TEXT("a car still moves"));
            if (View.Body.Position.X * Side < 2000. || Cars[I]->IsOrange() != Lobby.Players[I].bOrange ||
                FVector::Dist2D(Cars[I]->GetActorLocation(), View.Body.Position) > 30.) Fail(TEXT("wrong kickoff spot or team"));
            for (int32 J = 0; J < I; ++J)
                if (FVector::Dist2D(View.Body.Position, Frame.Cars[J].Body.Position) < 300.) Fail(TEXT("two cars on one spot"));
        }
        UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up clean kickoff seat %d countdown %.2f round %u"), Seat, Score.PhaseTime, Frame.Round);
        Next(Kickoff);
        return;
    }
    if (SmokeStep == Kickoff && Score.Phase == EDuelPhase::Kickoff)
    {
        Drive(true);
        Next(Kickoff + 1);
        return;
    }
    // A bot may coast at any one moment, so remember which ones have moved since the kickoff.
    static uint8 BotsMoved = 0;
    if (SmokeStep == Kickoff + 1)
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (!Lobby.Human(I) && Frame.Cars[I].Throttle && Frame.Cars[I].Body.Velocity.Size2D() > 300.) BotsMoved |= 1 << I;
    if (SmokeStep == Kickoff + 1 && Score.Phase == EDuelPhase::Playing && Score.Clock < Lobby.Minutes * 60.f - 3.f)
    {
        if (Car.GetBoostCharge() > 30.) Fail(TEXT("the match gave unlimited boost"));
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (!Lobby.Human(I) && !(BotsMoved & (1 << I))) Fail(TEXT("a bot stayed parked in the match"));
        Drive(false);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up match runs seat %d boost %.1f"), Seat, Car.GetBoostCharge());
        Next(Kickoff + 2);
        return;
    }
    if (SmokeStep == Kickoff + 2)
    {
        if (Game && Now - Since > .5 && Score.Phase == EDuelPhase::Playing && Score.Clock != 87.25f)
        {
            Game->BlueGoals = 2;
            Game->OrangeGoals = 1;
            Game->Clock = 87.25;
        }
        if (Seat == Leaver && Score.Blue == 2 && Score.Orange == 1 && Score.Clock <= 87.25f && Now - Since > 1.5)
        {
            bLeftMatch = true;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST closing guest transport"));
            GetWorld()->GetNetDriver()->ServerConnection->Close();
            Next(Kickoff + 3);
            return;
        }
        if (Lobby.bResuming) Next(Kickoff + 3);
        return;
    }
    if ((SmokeStep == Kickoff + 3 || (bLeftMatch && SmokeStep == 0)) && Lobby.bResuming)
    {
        if (Score.Phase != EDuelPhase::Training || Score.Blue != 2 || Score.Orange != 1 || Warmup.IsOffered())
            Fail(TEXT("the paused match changed"));
        // Asking all the same must change nothing.
        static bool bTried = false;
        if (!bTried) Player->ServerLobbyAction(EPaddleLobbyAction::Drive, Lobby.Revision, {});
        bTried = true;
        if (Lobby.Count() != Lobby.Capacity() || !Player->InLobby()) { Since = Now; return; }
        for (int32 I = 0; I < Lobby.Capacity(); ++I)
            if (!IsValid(Cars[I]) || !Lobby.Players[I].bLoaded) { Since = Now; return; }
        if (Now - Since < 1. || Lobby.Players[Seat].bReady || !Ask()) return;
        Player->ChooseLobby(Ready);
        return;
    }
    if (SmokeStep != Resumed && (SmokeStep == Kickoff + 3 || (bLeftMatch && SmokeStep == 0)) && Score.Phase == EDuelPhase::Countdown)
    {
        if (Score.Blue != 2 || Score.Orange != 1 || Score.Clock > 87.25f || Score.Clock < 80.f || Lobby.bResuming || Warmup.IsOffered())
            Fail(TEXT("the match did not resume as it was"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up match resumed 2-1 with %.2f seconds"), Score.Clock);
        Next(Resumed);
        return;
    }
    if (SmokeStep == Resumed)
    {
        // Play the match out.
        static FGuid Voted;
        if (Score.Phase == EDuelPhase::Kickoff) Drive(true);
        if (Score.Phase == EDuelPhase::Finished) Drive(false);
        if (Game && Score.Phase == EDuelPhase::Playing && Game->Clock > 1.) Game->Clock = .5;
        if (Score.Phase == EDuelPhase::Finished && Score.Stats.MatchId != Voted && Now - Since > 1.)
        {
            if (Score.Blue != 2 || Score.Orange != 1) Fail(TEXT("wrong final score"));
            Voted = Score.Stats.MatchId;
            Player->ServerLanReady(Voted, false);
        }
        if (Score.Phase == EDuelPhase::Training && Warmup.IsOffered())
        {
            if (Warmup.IsRunning() || Lobby.Driving() || !Player->InLobby() || !Player->LobbyRowEnabled(PaddleLobbyUI::Drive))
                Fail(TEXT("the next lobby is not a fresh one"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up open again after the match seat %d"), Seat);
            Next(Resumed + 1);
        }
        return;
    }
    if (SmokeStep == Resumed + 1)
    {
        if (Game ? Lobby.Humans() > 1 : Now - Since < 1.5) return;
        UE_LOG(LogTemp, Display, TEXT("LAN TEST %s passed"), Game ? TEXT("host") : TEXT("guest"));
        FPlatformMisc::RequestExit(false);
        Next(Resumed + 2);
        return;
    }
    if (Score.Phase != EDuelPhase::Training || bLeftMatch) return;

    static uint8 HostPlaced = 0;
    static FVector Start;
    const auto Moved = [&](double Distance) { return FVector::Dist2D(Car.GetActorLocation(), Start) > Distance; };
    if (Game)
    {
        switch (SmokeStep)
        {
        case 0: // Alone in a new room.
            if (!Player->InLobby() || !Lobby.Players[0].bLoaded || !Warmup.IsOffered()) return;
            Game->SetMatchSeed(16);
            if (Humans > 2 || bBots) Pick(Format, 1);
            Pick(PaddleLobbyUI::WarmUp, 1);
            return Next(1);
        case 1: // Switched off, the lobby is as it was before the warm-up existed.
            if (Now - Since < .4) return;
            if (Warmup.IsOffered() || Lobby.bWarmup || Player->LobbyRowEnabled(PaddleLobbyUI::Drive)) Fail(TEXT("offered though switched off"));
            Player->ServerLobbyAction(EPaddleLobbyAction::Drive, Lobby.Revision, {});
            if (Lobby.Driving() || !Player->InLobby() || Game->CanDrive()) Fail(TEXT("drove though switched off"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up switched off"));
            Pick(PaddleLobbyUI::WarmUp, 0);
            return Next(2);
        case 2:
            if (Now - Since < .6 || !Lobby.Players[0].bLoaded) return;
            if (bScreens && !FScreenshotRequest::IsScreenshotRequested() && Now - Since < 1.)
                FScreenshotRequest::RequestScreenshot(TEXT("LanLobby.png"), true, false);
            if (bScreens && Now - Since < 1.6) return;
            if (bBots)
            {
                Player->ChooseLobby(BlueBot);
                Player->ChooseLobby(OrangeBot);
                if (Lobby.Count() != 3) Fail(TEXT("no bots"));
            }
            Player->ChooseLobby(PaddleLobbyUI::Drive);
            return Next(3);
        case 3: // Onto the pitch.
            if (Player->InLobby() || Warmup.State != EPaddleWarmup::Live || Now - Since < .5) return;
            Start = Car.GetActorLocation();
            Drive(true);
            return Next(4);
        case 4:
            if (!Moved(900.)) return;
            Drive(false);
            if (Lobby.Players[0].bReady) Fail(TEXT("driving counted as a vote"));
            Ball->ResetTo(FVector(-5400, 0, 140));
            return Next(5);
        case 5: // The goal must not count.
            if (!bGoalSeen || Warmup.State != EPaddleWarmup::Live || Ball->GetActorLocation().Size2D() > 400.) return;
            if (Score.Blue || Score.Orange || Score.Stats.MatchId.IsValid() || Series.Orange || Series.Blue || LobbyVotes || RematchVotes)
                Fail(TEXT("a goal counted"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up goal did not count"));
            for (int32 I = 1; I < Lobby.Capacity(); ++I)
                if (Cars[I] && Cars[I]->GetVelocity().Size2D() > 40.) Fail(TEXT("a bot drove in the warm-up"));
            if (bScreens) FScreenshotRequest::RequestScreenshot(TEXT("WarmupAlone.png"), true, false);
            HostPlaced = Frame.Cars[0].Placed;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up open"));
            return Next(6);
        case 6: // Friends arrive and test the panel while the host keeps driving.
            if (!Guests(TEXT("One"))) return;
            if (Frame.Cars[0].Placed != HostPlaced) Fail(TEXT("a joining friend moved the host"));
            if (!Everyone()) return;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up friends joined"));
            if (bScreens)
            {
                FScreenshotRequest::RequestScreenshot(TEXT("WarmupKeyboard.png"), true, false);
            }
            Ball->ResetTo(FVector(5400, 0, 140));
            return Next(7);
        case 7: // Change court and teams with everyone on the pitch, from the lobby panel.
            if (Now - Since < 2.5) return;
            if (bScreens && Now - Since < 4.5)
            {
                static bool bPad = false, bXbox = false, bSony = false;
                if (!bPad)
                {
                    // Any stick or button switches the prompts.
                    Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                        EKeys::Gamepad_RightX, .8f, 1.f/60.f, 1, FPlatformTime::Cycles64()));
                    Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                        EKeys::Gamepad_RightX, 0.f, 1.f/60.f, 1, FPlatformTime::Cycles64()));
                    Tap(EKeys::Gamepad_Special_Left);
                }
                else if (Now - Since > 3.2 && !bXbox)
                {
                    bXbox = true;
                    FScreenshotRequest::RequestScreenshot(TEXT("WarmupGamepad.png"), true, false);
                }
                else if (Now - Since > 3.6 && !FScreenshotRequest::IsScreenshotRequested())
                {
                    Player->SetPlayStation(true);
                    if (Now - Since > 3.9 && !bSony)
                    {
                        bSony = true;
                        FScreenshotRequest::RequestScreenshot(TEXT("WarmupPlayStation.png"), true, false);
                    }
                }
                bPad = true;
                return;
            }
            Player->SetPlayStation(false);
            Tap(EKeys::Escape);
            return Next(8);
        case 8:
            if (!Player->InLobby() || Now - Since < .4) return;
            if (Lobby.Driving() != Humans - 1 || !Warmup.IsRunning()) Fail(TEXT("the others stopped with the host"));
            HostPlaced = Frame.Cars[Leaver].Placed;
            Pick(PaddleLobbyUI::Map, int32(EPaddleMap::RaisedGoals));
            Player->ChooseLobby(Team);
            return Next(10);
        case 10:
            if (Now - Since < .5) return;
            if (Lobby.Map != EPaddleMap::RaisedGoals || Game->GetArena()->GetMap() != Lobby.Map || Frame.Cars[Leaver].Placed == HostPlaced)
                Fail(TEXT("the court change did not place the cars"));
            Player->ChooseLobby(PaddleLobbyUI::Drive);
            return Next(11);
        case 11: // One guest drops out after this and comes back.
            if (Lobby.Occupied(Leaver) && Lobby.Players[Leaver].Name != TEXT("Three")) return;
            if (!Lobby.Occupied(Leaver))
            {
                static bool bGone = false;
                if (!bGone)
                {
                    if (!Warmup.IsRunning() || Lobby.bResuming || ReservedSeconds > 0 || Player->InLobby()) Fail(TEXT("a drop paused the warm-up"));
                    UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up went on after a drop"));
                }
                bGone = true;
                return;
            }
            if (!Guests(TEXT("Three")) || !Everyone()) return;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up everyone back"));
            Drive(true);
            Ball->Launch(FVector(900, 700, 500));
            return Next(9);
        default:
            break;
        }
    }
    else
    {
        switch (SmokeStep)
        {
        case 0: // Straight onto the pitch.
            if (!OnPitch(Seat) || Player->InLobby() || !Warmup.IsRunning()) return;
            Start = Car.GetActorLocation();
            Drive(true);
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up seat %d joined on the pitch"), Seat);
            return Next(1);
        case 1:
        {
            if (!Moved(900.) || Now - Since < 1.) return;
            Drive(false);
            const double Error = FVector::Dist(Car.GetActorLocation(), Frame.Cars[Seat].Body.Position);
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up seat %d drove, host is %.0f cm behind, correction %.1f cm"), Seat, Error, CarCorrectionCm);
            // A reconnected guest is done here. The first time it goes on to the panel.
            return Next(bLeftWarmup ? 8 : 2);
        }
        case 2: // To the lobby panel and back.
            if (Now - Since < .5 || !Everyone()) return;
            Tap(Seat % 2 ? EKeys::Escape : EKeys::Gamepad_Special_Right);
            return Next(3);
        case 3:
            if (!Player->InLobby()) { if (Now - Since > 5.) Fail(TEXT("no way back to the lobby")); return; }
            if (!Warmup.IsRunning()) Fail(TEXT("leaving stopped the others"));
            Player->ChooseLobby(PaddleLobbyUI::Drive);
            return Next(4);
        case 4: // Ready from the pitch on either device, and take it back on the other.
            if (Player->InLobby() || Now - Since < .3 || !Everyone()) return;
            if (!Lobby.Players[Seat].bReady) { if (Ask()) Tap(Seat % 2 ? EKeys::Enter : EKeys::Gamepad_Special_Left); return; }
            Asked = Now;
            return Next(5);
        case 5:
            if (Now - Since < .5) return;
            if (Lobby.Players[Seat].bReady) { if (Ask()) Tap(Seat % 2 ? EKeys::Gamepad_Special_Left : EKeys::Enter); return; }
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up ready and back seat %d"), Seat);
            bGoalSeen = false;
            return Next(6);
        case 6: // The host scores, then changes the court and the teams.
            Report(TEXT("One"));
            if (!bGoalSeen || Lobby.Map != EPaddleMap::RaisedGoals || !ClientArena || ClientArena->GetMap() != Lobby.Map ||
                !Lobby.Players[0].bOrange || !Lobby.Players[Seat].bLoaded) { Since = Now; return; }
            if (Now - Since < 1.) return;
            if (!OnPitch(Seat) || Player->InLobby()) Fail(TEXT("the court change left the pitch"));
            for (int32 I = 0; I < Lobby.Capacity(); ++I)
                if (Cars[I] && Cars[I]->IsOrange() != Lobby.Players[I].bOrange) Fail(TEXT("wrong team colour"));
            if (Lobby.Players[Seat].bReady) Fail(TEXT("the vote outlived the court"));
            if (FVector::Dist(Car.GetActorLocation(), Frame.Cars[Seat].Body.Position) > 60. || FMath::Abs(Car.GetActorLocation().X) < 3000.)
                Fail(TEXT("not on a starting spot after the court change"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST warm-up court and teams changed seat %d"), Seat);
            return Next(7);
        case 7:
            if (Seat != Leaver)
            {
                // Wait for the friend who drops out.
                if (Lobby.Occupied(Leaver) && Lobby.Players[Leaver].Name == TEXT("Three")) Next(8);
                return;
            }
            // Leave time for the others to finish the last part.
            if (Now - Since < 3. || !Everyone()) return;
            bLeftWarmup = true;
            UE_LOG(LogTemp, Display, TEXT("LAN TEST closing guest transport"));
            GetWorld()->GetNetDriver()->ServerConnection->Close();
            return Next(99);
        case 8:
            if (!Report(TEXT("Three")) || !Everyone()) return;
            Drive(true);
            return Next(9);
        default:
            break;
        }
    }
    if (SmokeStep == 9)
    {
        // Everyone votes at full speed, so any leftover shows at the kickoff.
        if (!Guests(TEXT("Three")) || !Everyone() || Now - Since < .5 || Lobby.Players[Seat].bReady || !Ask()) return;
        Tap(Seat % 2 ? EKeys::Gamepad_Special_Left : EKeys::Enter);
    }
}
#endif

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleBot.h"
#include "PaddleCar.h"
#include "PaddleCareer.h"
#include "PaddleChampionship.h"
#include "PaddleCinema.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddleRivals.h"
#include "PaddleSeason.h"
#include "PaddleSkins.h"
#include "SPaddleChampionship.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Tests/AutomationCommon.h"
#include "UObject/StrongObjectPtr.h"
#include "UnrealClient.h"

namespace
{
    // Drives one bot through a long scripted stream of situations on every map. The car follows the bot's own
    // outputs with simple kinematics, so an early difference grows instead of averaging out.
    uint32 BotSignature(EPaddleBotLevel Level, const FPaddleBotProfile* Profile, int32& Boosts, int32& Jumps)
    {
        FRandomStream Random(9127);
        uint32 Hash = 0;
        Boosts = Jumps = 0;
        const TArray<FSphere> Pillars = {FSphere({900,300,0},180), FSphere({-900,-300,0},180), FSphere({2100,-1500,0},220)};
        for (int32 Scene = 0; Scene < 600; ++Scene)
        {
            FPaddleBot Driver;
            FPaddleBotView View;
            View.Level = Level;
            View.Profile = Profile;
            View.Map = EPaddleMap(Scene % int32(EPaddleMap::Count));
            if (View.Map == EPaddleMap::Reshuffle) View.Obstacles = Pillars;
            View.bCover = Scene % 11 == 7;
            View.Boost = Random.FRandRange(0,100);
            View.Position = {Random.FRandRange(-4800,4800), Random.FRandRange(-3700,3700), 38};
            View.BallCenter = {Random.FRandRange(-4800,4800), Random.FRandRange(-3700,3700), Random.FRandRange(93,900)};
            if (Scene % 3 == 0)
            {
                // Lined up behind the ball on a goal-bound run, for strikes and aerials.
                View.Position = {Random.FRandRange(0,4000), Random.FRandRange(-400,400), 38};
                View.BallCenter = {View.Position.X - Random.FRandRange(500,1900), View.Position.Y,
                    Scene % 2 ? 93. : Random.FRandRange(250,1000)};
            }
            View.BallVelocity = {Random.FRandRange(-1800,1800), Random.FRandRange(-900,900), Random.FRandRange(-200,500)};
            double Yaw = Scene % 3 == 0 ? UE_PI : Random.FRandRange(-UE_PI,UE_PI);
            double Speed = Random.FRandRange(0,1700), Tilt = 0, Air = 0;
            const bool bKickoff = Scene % 17 == 0;
            for (int32 Step = 0; Step < 480; ++Step)
            {
                constexpr double Dt = 1. / 120.;
                View.Forward = FVector(FMath::Cos(Yaw)*FMath::Cos(Tilt), FMath::Sin(Yaw)*FMath::Cos(Tilt), FMath::Sin(Tilt));
                View.Right = FVector(-FMath::Sin(Yaw), FMath::Cos(Yaw), 0);
                View.Up = View.Forward.Cross(View.Right);
                View.Velocity = View.Forward * Speed;
                View.bDriving = Air <= 0;
                Driver.Drive(View, bKickoff, Dt);
                const int32 Out[] = {FMath::RoundToInt(Driver.Throttle*4096), FMath::RoundToInt(Driver.Steering*4096),
                    FMath::RoundToInt(Driver.Pitch*4096), FMath::RoundToInt(Driver.Roll*4096),
                    int32(Driver.bBoost) + 2*int32(Driver.bSlide) + 4*int32(Driver.bJump)};
                Hash = FCrc::MemCrc32(Out,sizeof(Out),Hash);
                Boosts += Driver.bBoost;
                Jumps += Driver.bJump;
                if (Driver.bJump && Air <= 0) Air = .9;
                Air = FMath::Max(0., Air - Dt);
                Tilt = Air > 0 ? FMath::Clamp(Tilt + Driver.Pitch*3*Dt, -1.2, 1.2) : 0;
                Speed = FMath::Clamp(Speed + (Driver.Throttle*1400 + (Driver.bBoost && View.Boost > 0 ? 991 : 0))*Dt, -900., 2300.);
                View.Boost = FMath::Max(0., View.Boost - (Driver.bBoost ? 33.3*Dt : 0));
                Yaw += Driver.Steering * Dt * (Speed > 0 ? 2.4 : -1.5);
                View.Position += View.Forward * Speed * Dt;
                View.Position.X = FMath::Clamp(View.Position.X,-5000.,5000.);
                View.Position.Y = FMath::Clamp(View.Position.Y,-3900.,3900.);
                View.Position.Z = Air > 0 ? 200 : 38;
                View.BallVelocity.Z -= 650*Dt;
                View.BallCenter += View.BallVelocity*Dt;
                if (View.BallCenter.Z < 93) { View.BallCenter.Z = 93; View.BallVelocity.Z *= -.6; }
                if (FMath::Abs(View.BallCenter.X) > 5000) View.BallVelocity.X *= -1;
                if (FMath::Abs(View.BallCenter.Y) > 3900) View.BallVelocity.Y *= -1;
                if (FVector::DistSquared(View.Position,View.BallCenter) < 200*200)
                {
                    View.LastCarHit = Step*Dt;
                    View.BallVelocity = View.Forward*(Speed+300) + FVector(0,0,300);
                }
            }
        }
        return Hash;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBotSignatureTest, "PaddleLeague.Championship.BotSignature",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBotSignatureTest::RunTest(const FString& Parameters)
{
    for (int32 Level = 0; Level < int32(EPaddleBotLevel::Count); ++Level)
    {
        int32 Boosts, Jumps;
        const uint32 Hash = BotSignature(EPaddleBotLevel(Level), nullptr, Boosts, Jumps);
        AddInfo(FString::Printf(TEXT("Signature %s %08x boost %d jump %d"), PaddleBotName(EPaddleBotLevel(Level)), Hash, Boosts, Jumps));
    }
    return true;
}

// Reaches the parts of the controller and match that only a player's input normally drives.
struct FPaddleChampionshipDriver
{
    static void UseCareer(APaddlePlayerController& Player, UPaddleCareerSave* Save)
    {
        Player.Career = Save;
        Player.Championship = nullptr;
    }
    static UPaddleCareerSave* Career(APaddlePlayerController& Player) { return Player.Career.Get(); }
    static SPaddleChampionship* Menu(APaddlePlayerController& Player) { return Player.ChampionshipMenu.Get(); }
    static bool SetCourt(APaddlePlayerController& Player, EPaddleMap Map, uint32 Seed, EPaddleVisualStyle Scenery)
    {
        return Player.ApplyChampionshipCourt(Map, Seed, Player.GetParkSettings(), Scenery);
    }
    static void ForceRookie(APaddlePlayerController& Player) { Player.bRookieMatch = true; }
    static void ShortenMatch(APaddleGameMode& Game, double Seconds) { Game.Clock = Seconds; }
};

namespace
{
    // Makes up one result between two drivers, whichever round they meet in.
    void SetScore(FPaddleSeason& Season, int32 A, int32 B, int32 GoalsA, int32 GoalsB)
    {
        for (auto& Fixture : Season.Fixtures)
        {
            if (!Fixture.Has(A) || !Fixture.Has(B)) continue;
            Fixture.HomeGoals = Fixture.Home == A ? GoalsA : GoalsB;
            Fixture.AwayGoals = Fixture.Home == A ? GoalsB : GoalsA;
            Fixture.bPlayed = true;
            if (Fixture.Has(0)) Fixture.Match = FGuid::NewGuid();
        }
    }

    FString TableText(const FPaddleSeason& Season)
    {
        FString Result;
        for (const auto& Row : Season.Standings())
            Result += FString::Printf(TEXT("%d:%d/%d/%d-%d "), Row.Driver, Row.Points, Row.Played, Row.For, Row.Against);
        return Result;
    }

    FString ResultText(const FPaddleSeason& Season)
    {
        FString Result;
        for (const auto& F : Season.Fixtures)
            Result += FString::Printf(TEXT("%d %d-%d %d%d:%d%s "), F.Round, F.Home, F.Away, F.bPlayed, F.HomeGoals, F.AwayGoals, F.bOvertime ? TEXT("+") : TEXT(""));
        return Result;
    }

    void SeasonKey(APlayerController& Player, const FKey& Key)
    {
        for (const auto Event : {IE_Pressed, IE_Released})
            Player.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), Key, Event, FPlatformTime::Cycles64()));
    }

    // Plays the next round without a pitch.
    bool PlayOnPaper(UPaddleChampionship& Title, int32 For, int32 Against)
    {
        const FGuid Match = FGuid::NewGuid();
        const bool bDone = Title.Prepare() && Title.Kickoff(Match) && Title.Record(Match, For, Against, false);
        Title.EndMatch();
        return bDone;
    }

    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleSeasonStep, TFunction<bool()>, RunStep);
    bool FPaddleSeasonStep::Update() { return RunStep(); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRivalTest, "PaddleLeague.Championship.Rivals",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRivalTest::RunTest(const FString& Parameters)
{
    TSet<FString> Names;
    TSet<uint32> Styles;
    int32 Boosts, Jumps;
    for (int32 I = 0; I < int32(EPaddleBotLevel::Count); ++I)
    {
        const auto Level = EPaddleBotLevel(I);
        const auto Plain = FPaddleBotProfile::ForLevel(Level);
        const uint32 Base = BotSignature(Level, nullptr, Boosts, Jumps);
        TestEqual(TEXT("A level drives the same by name and by profile"), BotSignature(Level, &Plain, Boosts, Jumps), Base);
        for (int32 Driver = 1; Driver <= PaddleRivals::Count; ++Driver)
            TestTrue(FString::Printf(TEXT("%s names a level, not a rival"), PaddleBotName(Level)),
                FCString::Stricmp(PaddleRivals::Get(Driver).Name, PaddleBotName(Level)) != 0);
        int32 BaseBoosts = 0, BaseJumps = 0;
        BotSignature(Level, nullptr, BaseBoosts, BaseJumps);
        Styles.Add(Base);
        for (int32 Driver = 1; Driver <= PaddleRivals::Count; ++Driver)
        {
            const auto& Rival = PaddleRivals::Get(Driver);
            const auto Profile = PaddleRivals::Profile(Driver, Level);
            bool bSame = false;
            Styles.Add(BotSignature(Level, &Profile, Boosts, Jumps), &bSame);
            TestFalse(FString::Printf(TEXT("%s drives differently from everyone else at %s"), Rival.Name, PaddleBotName(Level)), bSame);
            AddInfo(FString::Printf(TEXT("%s %s: boost %d (level %d), jumps %d (level %d)"), PaddleBotName(Level), Rival.Name, Boosts, BaseBoosts, Jumps, BaseJumps));
        }
    }
    for (const auto& Rival : PaddleRivals::All())
    {
        bool bTaken = false;
        Names.Add(Rival.Name, &bTaken);
        TestFalse(TEXT("Every rival has a name of their own"), bTaken);
        TestTrue(FString::Printf(TEXT("%s has a Garage car"), Rival.Name), PaddleSkins::Models().ContainsByPredicate(
            [&](const FPaddleCarModel& Model) { return Model.Id == Rival.Car && !Model.IsBike() && !Model.IsShift(); }));
        TestTrue(FString::Printf(TEXT("%s is described"), Rival.Name), FCString::Strlen(Rival.About) > 20 && FCString::Strlen(Rival.Hint) > 20);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleScheduleTest, "PaddleLeague.Championship.Schedule",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleScheduleTest::RunTest(const FString& Parameters)
{
    TSet<int32> FirstRivals;
    for (int32 Seed = 0; Seed < 300; ++Seed)
    {
        const auto Season = FPaddleSeason::Create(Seed * 7919 - 1000000, EPaddleBotLevel::Pro);
        TSet<int32> Pairs;
        TSet<uint8> Venues(Season.Venues);
        bool bOnce = Season.Fixtures.Num() == 28 && Venues.Num() == 7;
        for (int32 Round = 0; Round < FPaddleSeason::Rounds; ++Round)
        {
            const auto Fixtures = Season.RoundFixtures(Round);
            TSet<int32> Drivers;
            for (const auto* Fixture : Fixtures)
            {
                Drivers.Append({int32(Fixture->Home), int32(Fixture->Away)});
                Pairs.Add(FMath::Min(Fixture->Home, Fixture->Away) * 8 + FMath::Max(Fixture->Home, Fixture->Away));
            }
            bOnce &= Fixtures.Num() == 4 && Drivers.Num() == 8 && Fixtures[0]->Home == 0;
        }
        if (!bOnce || Pairs.Num() != 28 || !Season.IsIntact())
        {
            AddError(FString::Printf(TEXT("Seed %d repeats a pairing, a driver or a venue"), Season.Seed));
            break;
        }
        FirstRivals.Add(Season.PlayerFixture(0)->Opponent(0));
    }
    TestEqual(TEXT("Any rival can come first"), FirstRivals.Num(), PaddleRivals::Count);
    const auto Again = FPaddleSeason::Create(55, EPaddleBotLevel::Pro), Same = FPaddleSeason::Create(55, EPaddleBotLevel::Pro);
    TestEqual(TEXT("The seed decides the schedule"), ResultText(Again), ResultText(Same));
    TestTrue(TEXT("Seasons still have their own identity"), Again.Id != Same.Id);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleTieBreakTest, "PaddleLeague.Championship.TieBreaks",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleTieBreakTest::RunTest(const FString& Parameters)
{
    using ETie = EPaddleTieBreak;
    const auto Fresh = []{ return FPaddleSeason::Create(41, EPaddleBotLevel::Amateur); };
    const auto Check = [this](const TCHAR* What, const FPaddleSeason& Season, std::initializer_list<int32> Drivers, std::initializer_list<ETie> Deciders)
    {
        const auto Table = Season.Standings();
        int32 Place = 0;
        for (const int32 Driver : Drivers) TestEqual(FString::Printf(TEXT("%s, place %d"), What, Place + 1), Table[Place].Driver, Driver), ++Place;
        Place = 1;
        for (const ETie Decider : Deciders) TestTrue(FString::Printf(TEXT("%s, reason at place %d"), What, Place + 1), Table[Place].Decider == Decider), ++Place;
    };
    auto Season = Fresh();
    SetScore(Season, 1, 2, 1, 0);
    SetScore(Season, 2, 3, 9, 0);
    Check(TEXT("Head to head beats a better goal difference"), Season, {1,2}, {ETie::HeadToHead});

    Season = Fresh();
    SetScore(Season, 2, 4, 5, 3);
    SetScore(Season, 1, 3, 3, 0);
    Check(TEXT("Goal difference beats goals scored"), Season, {1,2}, {ETie::GoalDifference});

    Season = Fresh();
    SetScore(Season, 2, 4, 2, 0);
    SetScore(Season, 1, 3, 4, 2);
    Check(TEXT("Goals scored"), Season, {1,2}, {ETie::GoalsScored});

    Season = Fresh();
    SetScore(Season, 1, 3, 2, 0);
    SetScore(Season, 2, 4, 2, 0);
    Season.Order = {7,6,5,4,3,2,1,0};
    Check(TEXT("The draw"), Season, {2,1}, {ETie::DrawOrder});
    Season.Order = {0,1,2,3,4,5,6,7};
    Check(TEXT("The other draw"), Season, {1,2}, {ETie::DrawOrder});

    Season = Fresh();
    SetScore(Season, 1, 2, 2, 1);
    SetScore(Season, 2, 3, 5, 1);
    SetScore(Season, 3, 1, 3, 1);
    // One win each in the circle, so goal difference orders all three: +3, -1, -2.
    Check(TEXT("A circle of three"), Season, {2,1,3}, {ETie::GoalDifference, ETie::GoalDifference});

    Season = Fresh();
    SetScore(Season, 1, 2, 1, 0);
    SetScore(Season, 1, 3, 1, 0);
    SetScore(Season, 4, 1, 1, 0);
    SetScore(Season, 2, 3, 9, 0);
    SetScore(Season, 2, 4, 9, 0);
    SetScore(Season, 3, 4, 1, 0);
    SetScore(Season, 3, 5, 1, 0);
    SetScore(Season, 4, 5, 9, 0);
    // 1 and 2 lead the mini-table, then their own match separates them. The same goes for 3 and 4.
    Check(TEXT("Four level, split twice"), Season, {1,2,3,4}, {ETie::HeadToHead, ETie::HeadToHead, ETie::HeadToHead});

    // A whole season in which the better driver of each pair wins, except that the last one beats the fourth.
    Season = Fresh();
    const int32 Ladder[] = {6,3,1,0,5,2,7,4};
    for (int32 A = 0; A < 8; ++A)
        for (int32 B = A + 1; B < 8; ++B) SetScore(Season, Ladder[A], Ladder[B], A == 4 ? 8 : 2, 1);
    SetScore(Season, 4, 0, 6, 0);
    TestTrue(TEXT("The made-up season is complete"), Season.IsIntact() && Season.IsFinished());
    const auto Table = Season.Standings();
    TestTrue(TEXT("Fourth and fifth are level on points"), Table[3].Points == Table[4].Points && Table[2].Points > Table[3].Points && Table[5].Points < Table[4].Points);
    TestTrue(TEXT("Fifth has the better goal difference"), Table[4].Difference() > Table[3].Difference());
    TestTrue(TEXT("The player takes fourth on the head to head"), Table[3].Driver == 0 && Table[4].Driver == 5 && Table[4].Decider == ETie::HeadToHead);
    TestTrue(TEXT("Seventh and eighth are level too"), Table[6].Driver == 7 && Table[7].Decider == ETie::HeadToHead);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSimulationTest, "PaddleLeague.Championship.Simulation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSimulationTest::RunTest(const FString& Parameters)
{
    auto A = FPaddleSeason::Create(2468, EPaddleBotLevel::Rookie);
    auto B = A;
    for (int32 Round = 0; Round < FPaddleSeason::Rounds; ++Round)
    {
        TestTrue(TEXT("Play a round"), A.Apply(Round, FGuid::NewGuid(), 3, 1, false));
        TestEqual(TEXT("One round at a time"), A.Round(), Round + 1);
        TestTrue(TEXT("Play it again elsewhere"), B.Apply(Round, FGuid::NewGuid(), 3, 1, false));
        TestTrue(TEXT("Intact after every round"), A.IsIntact());
    }
    TestEqual(TEXT("The seed decides the other results"), ResultText(A), ResultText(B));
    TestTrue(TEXT("Seven wins top the table"), A.Standings()[0].Driver == 0 && A.Standings()[0].Points == 21);
    // The player's own score has no say in the other fixtures.
    auto C = FPaddleSeason::Create(2468, EPaddleBotLevel::Rookie);
    C.Apply(0, FGuid::NewGuid(), 0, 9, true);
    bool bSame = true;
    for (int32 I = 0; I < 4; ++I)
        bSame &= C.Fixtures[I].Has(0) || (C.Fixtures[I].HomeGoals == A.Fixtures[I].HomeGoals && C.Fixtures[I].AwayGoals == A.Fixtures[I].AwayGoals);
    TestTrue(TEXT("Other fixtures ignore the player's score"), bSame);

    int32 Titles[FPaddleSeason::Drivers] = {}, Goals = 0, Draws = 0, Games = 0, Most = 0, Extra = 0;
    for (int32 Seed = 0; Seed < 600; ++Seed)
    {
        auto Season = FPaddleSeason::Create(Seed, EPaddleBotLevel::Amateur);
        for (auto& Fixture : Season.Fixtures)
        {
            if (Fixture.Has(0)) continue;
            FPaddleSeason::Simulate(Season.Seed, Fixture);
            Goals += Fixture.HomeGoals + Fixture.AwayGoals;
            Draws += Fixture.HomeGoals == Fixture.AwayGoals;
            Extra += Fixture.bOvertime;
            Most = FMath::Max3(Most, Fixture.HomeGoals, Fixture.AwayGoals);
            ++Games;
            ++Titles[Fixture.Winner()];
        }
    }
    AddInfo(FString::Printf(TEXT("%.2f goals a game, highest %d, %.0f%% overtime. Win rates: Apex %.0f%%, Nova %.0f%%, Blitz %.0f%%, Vortex %.0f%%, Echo %.0f%%, Drift %.0f%%, Juno %.0f%%"),
        double(Goals) / Games, Most, 100. * Extra / Games, Titles[1] / 36., Titles[2] / 36., Titles[3] / 36., Titles[4] / 36., Titles[5] / 36., Titles[6] / 36., Titles[7] / 36.));
    TestTrue(TEXT("Every simulated match has a winner"), Draws == 0);
    TestTrue(TEXT("Stronger rivals win more often, but not always"), Titles[1] > Titles[5] && Titles[5] > Titles[7] && Titles[7] > 360 && Titles[1] < 3240);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSeasonOnceTest, "PaddleLeague.Championship.ExactlyOnce",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSeasonOnceTest::RunTest(const FString& Parameters)
{
    const FString Base = TEXT("ChampionshipOnceTest-") + FGuid::NewGuid().ToString();
    const FGuid Profile = FGuid::NewGuid();
    const TStrongObjectPtr<UPaddleChampionship> Title(NewObject<UPaddleChampionship>());
    Title->Open(Base, Profile);
    TestFalse(TEXT("Nothing to play without a season"), Title->Prepare());
    TestTrue(TEXT("Start"), Title->Start(EPaddleBotLevel::Pro, 77));

    // Choosing Play and leaving, before or after kickoff, changes nothing.
    const FString Untouched = ResultText(Title->Season());
    TestTrue(TEXT("Prepare"), Title->Prepare());
    TestFalse(TEXT("Only one match at a time"), Title->Prepare());
    TestFalse(TEXT("No new season during a match"), Title->Start(EPaddleBotLevel::Rookie, 1));
    TestTrue(TEXT("Leave before kickoff"), Title->EndMatch() && !Title->InMatch());
    const FGuid Left = FGuid::NewGuid();
    Title->Prepare();
    TestTrue(TEXT("The rival is on the pitch"), Title->Kickoff(Left) && Title->Rival());
    TestFalse(TEXT("Another match's result is ignored"), Title->Record(FGuid::NewGuid(), 4, 1, false));
    TestFalse(TEXT("A level score is no result"), Title->Record(Left, 2, 2, false));
    Title->EndMatch();
    TestFalse(TEXT("A match that was left can't count later"), Title->Record(Left, 4, 1, false));
    TestEqual(TEXT("Leaving costs nothing"), ResultText(Title->Season()), Untouched);

    const FGuid First = FGuid::NewGuid();
    Title->Prepare();
    Title->Kickoff(First);
    TestTrue(TEXT("Count the result"), Title->Record(First, 4, 1, false));
    const FString Once = ResultText(Title->Season());
    TestFalse(TEXT("Every later frame of the results screen"), Title->Record(First, 4, 1, false));
    TestTrue(TEXT("The rival stays named on the results screen"), Title->Rival() != nullptr);
    const FGuid Rematch = FGuid::NewGuid();
    TestTrue(TEXT("A rematch is an ordinary duel"), !Title->Kickoff(Rematch) && !Title->Record(Rematch, 5, 0, false));
    Title->EndMatch();
    TestFalse(TEXT("Back from the results screen"), Title->Record(First, 4, 1, false));

    const TStrongObjectPtr<UPaddleChampionship> Reloaded(NewObject<UPaddleChampionship>());
    Reloaded->Open(Base, Profile);
    TestEqual(TEXT("Reload gives the same season"), ResultText(Reloaded->Season()), Once);
    TestEqual(TEXT("Reload gives the same table"), TableText(Reloaded->Season()), TableText(Title->Season()));
    Reloaded->Prepare();
    TestEqual(TEXT("On to round two"), Reloaded->MatchRound(), 1);
    Reloaded->Kickoff(First);
    TestFalse(TEXT("The same match never counts for a second round"), Reloaded->Record(First, 4, 1, false));
    Reloaded->EndMatch();
    // The unsaved copy plays round two with the same outcome elsewhere as the reloaded one.
    TestTrue(TEXT("Round two, before and after reload"), PlayOnPaper(*Title, 1, 2) && PlayOnPaper(*Reloaded, 1, 2));
    TestEqual(TEXT("Reloading never changes a result"), ResultText(Reloaded->Season()), ResultText(Title->Season()));
    for (int32 I = 2; I < FPaddleSeason::Rounds; ++I) TestTrue(TEXT("Finish the season"), PlayOnPaper(*Title, 2, 0));
    TestTrue(TEXT("Finished"), Title->Season().IsFinished() && Title->Season().IsIntact());
    TestFalse(TEXT("No eighth round"), Title->Prepare());
    UGameplayStatics::DeleteGameInSlot(Base + TEXT("_") + Profile.ToString(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSeasonProfilesTest, "PaddleLeague.Championship.Profiles",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSeasonProfilesTest::RunTest(const FString& Parameters)
{
    const FString CareerSlot = TEXT("ChampionshipCareerTest-") + FGuid::NewGuid().ToString();
    const FString Base = TEXT("ChampionshipProfileTest-") + FGuid::NewGuid().ToString();
    TStrongObjectPtr<UPaddleCareerSave> Career(UPaddleCareerSave::Load(CareerSlot));
    const TStrongObjectPtr<UPaddleChampionship> Title(NewObject<UPaddleChampionship>());
    Title->Open(Base, Career->Current().Id);
    TestFalse(TEXT("A profile without an identity can't hold a season"), Title->Start(EPaddleBotLevel::Pro, 3));
    TestTrue(TEXT("Identify the first profile"), Career->Identify());
    const FGuid One = Career->Current().Id;
    TestTrue(TEXT("Identity lasts"), Career->Identify() && Career->Current().Id == One);
    Title->Open(Base, One);
    TestTrue(TEXT("First player's season"), Title->Start(EPaddleBotLevel::Pro, 3) && PlayOnPaper(*Title, 3, 2));
    const FString First = ResultText(Title->Season());

    TestTrue(TEXT("Second profile"), Career->SetName(TEXT("Morgan"), true) && Career->Identify());
    const FGuid Two = Career->Current().Id;
    TestTrue(TEXT("Profiles differ"), Two != One);
    Title->Open(Base, Two);
    TestFalse(TEXT("The second player starts without a season"), Title->HasSeason());
    TestTrue(TEXT("Second player's season"), Title->Start(EPaddleBotLevel::Rookie, 9) && PlayOnPaper(*Title, 0, 1) && PlayOnPaper(*Title, 0, 1));
    const FString Second = ResultText(Title->Season());

    Career.Reset(UPaddleCareerSave::Load(CareerSlot));
    TestTrue(TEXT("Identities survive a restart"), Career->Profiles.Num() == 2 && Career->Profiles[0].Id == One && Career->Profiles[1].Id == Two);
    Title->Open(Base, One);
    TestTrue(TEXT("Back to the first season"), ResultText(Title->Season()) == First && Title->Season().Round() == 1 && Title->Season().Level == EPaddleBotLevel::Pro);
    Title->Prepare();
    Title->Open(Base, Two);
    TestTrue(TEXT("A match keeps its season"), Title->Season().Round() == 1);
    Title->EndMatch();
    Title->Open(Base, Two);
    TestTrue(TEXT("And the second"), ResultText(Title->Season()) == Second && Title->Season().Level == EPaddleBotLevel::Rookie);
    for (const FGuid& Id : {One, Two}) UGameplayStatics::DeleteGameInSlot(Base + TEXT("_") + Id.ToString(), 0);
    UGameplayStatics::DeleteGameInSlot(CareerSlot, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSeasonFilesTest, "PaddleLeague.Championship.Files",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleSeasonFilesTest::RunTest(const FString& Parameters)
{
    using EFile = UPaddleChampionship::EFile;
    const FString Base = TEXT("ChampionshipFileTest-") + FGuid::NewGuid().ToString();
    const FGuid Profile = FGuid::NewGuid();
    const FString Slot = Base + TEXT("_") + Profile.ToString();
    AddExpectedMessagePlain(TEXT("can't be used"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
    const auto Load = [&]
    {
        auto* Title = NewObject<UPaddleChampionship>();
        Title->Open(Base, Profile);
        return TStrongObjectPtr<UPaddleChampionship>(Title);
    };
    const auto Write = [&](int32 Version, TFunctionRef<void(FPaddleSeason&)> Change)
    {
        auto Season = FPaddleSeason::Create(12, EPaddleBotLevel::AllStar);
        Season.Apply(0, FGuid::NewGuid(), 2, 1, true);
        Change(Season);
        UGameplayStatics::SaveDataToSlot(UPaddleChampionshipSave::Pack(Season, Version), Slot, 0);
    };
    const auto Untouched = [](FPaddleSeason&) {};
    TestTrue(TEXT("No file, no season"), Load()->File() == EFile::None);

    Write(0, Untouched);
    auto Title = Load();
    TestTrue(TEXT("An older file loads"), Title->HasSeason() && Title->Season().Round() == 1);
    TestTrue(TEXT("And carries on"), PlayOnPaper(*Title, 3, 0));
    TArray<uint8> Bytes;
    int32 Version = INDEX_NONE;
    UGameplayStatics::LoadDataFromSlot(Bytes, Slot, 0);
    const auto* Upgraded = UPaddleChampionshipSave::Unpack(Bytes, Version);
    TestTrue(TEXT("Saving upgrades it"), Upgraded && Version == UPaddleChampionshipSave::CurrentVersion && Upgraded->Season.Round() == 2);

    Write(UPaddleChampionshipSave::CurrentVersion + 1, Untouched);
    Title = Load();
    TestTrue(TEXT("A newer file is left alone"), Title->File() == EFile::Newer && !Title->Prepare() && !Title->Store());

    const TPair<const TCHAR*, TFunction<void(FPaddleSeason&)>> Damage[] = {
        {TEXT("missing fixture"), [](FPaddleSeason& S) { S.Fixtures.Pop(); }},
        {TEXT("repeated pairing"), [](FPaddleSeason& S) { S.Fixtures[9].Home = S.Fixtures[1].Home; S.Fixtures[9].Away = S.Fixtures[1].Away; }},
        {TEXT("driver out of range"), [](FPaddleSeason& S) { S.Fixtures[5].Away = 200; }},
        {TEXT("round out of range"), [](FPaddleSeason& S) { S.Fixtures[5].Round = 9; }},
        {TEXT("venue out of range"), [](FPaddleSeason& S) { S.Venues[6] = 250; }},
        {TEXT("drawn result"), [](FPaddleSeason& S) { S.Fixtures[1].HomeGoals = S.Fixtures[1].AwayGoals; }},
        {TEXT("half a round"), [](FPaddleSeason& S) { for (auto& F : S.Fixtures) if (F.Round == 1 && !F.Has(0)) { FPaddleSeason::Simulate(S.Seed, F); break; } }},
        {TEXT("no draw order"), [](FPaddleSeason& S) { S.Order.Reset(); }},
        {TEXT("unknown level"), [](FPaddleSeason& S) { S.Level = EPaddleBotLevel::Count; }}
    };
    for (const auto& Case : Damage)
    {
        Write(UPaddleChampionshipSave::CurrentVersion, Case.Value);
        TestTrue(FString::Printf(TEXT("Damage is noticed: %s"), Case.Key), Load()->File() == EFile::Unreadable);
    }

    // A file cut short, as after a crash or a full disk, single flipped bytes, and one that was never a save.
    Write(UPaddleChampionshipSave::CurrentVersion, Untouched);
    UGameplayStatics::LoadDataFromSlot(Bytes, Slot, 0);
    for (const int32 Part : {3, 2})
    {
        TArray<uint8> Short(Bytes.GetData(), Bytes.Num() * (Part - 1) / Part);
        UGameplayStatics::SaveDataToSlot(Short, Slot, 0);
        TestTrue(TEXT("A file cut short is noticed"), Load()->File() == EFile::Unreadable);
    }
    for (int32 At = 0; At < Bytes.Num(); At += 97)
    {
        auto Flipped = Bytes;
        Flipped[At] ^= 0x20;
        if (UPaddleChampionshipSave::Unpack(Flipped, Version)) AddError(FString::Printf(TEXT("A changed byte at %d goes unnoticed"), At));
    }
    UGameplayStatics::SaveDataToSlot({}, Slot, 0);
    TestTrue(TEXT("An empty file is noticed"), Load()->File() == EFile::Unreadable);
    TArray<uint8> Junk;
    for (int32 I = 0; I < 300; ++I) Junk.Add(uint8(I * 37 + 11));
    UGameplayStatics::SaveDataToSlot(Junk, Slot, 0);
    Title = Load();
    TestTrue(TEXT("Junk is noticed"), Title->File() == EFile::Unreadable && !Title->Prepare());
    TArray<uint8> After;
    UGameplayStatics::LoadDataFromSlot(After, Slot, 0);
    TestTrue(TEXT("Looking changes nothing"), After == Junk);
    TestTrue(TEXT("A new season can replace it"), Title->Start(EPaddleBotLevel::Pro, 5) && Load()->HasSeason());
    UGameplayStatics::LoadDataFromSlot(After, Slot + TEXT("_Backup"), 0);
    TestTrue(TEXT("The old file is kept"), After == Junk);
    UGameplayStatics::DeleteGameInSlot(Slot, 0);
    UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_Backup"), 0);

    const TStrongObjectPtr<UPaddleCareerSave> Career(NewObject<UPaddleCareerSave>());
    Career->Profiles.AddDefaulted();
    Career->bReadOnly = true;
    TestFalse(TEXT("An unreadable Career can't own a season"), Career->Identify());
    return true;
}

// The whole visit through the real menus and matches, with a bot in the player's car. Normally the matches are cut
// short. -ChampionshipFull plays all five minutes, -ChampionshipSeason all seven rounds. -ChampionshipRestart=1 and
// then 2 in the same -UserDir plays round one, restarts the game and continues at round two.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleChampionshipFlowTest, "PaddleLeague.Championship.Flow",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleChampionshipFlowTest::RunTest(const FString& Parameters)
{
    using FDriver = FPaddleChampionshipDriver;
    using SMenu = SPaddleChampionship;
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!P || !Game || Game->IsLan() || !P->GetPawn<APaddleCar>()) return false;
    const TCHAR* Args = FCommandLine::Get();
    const bool bScreens = FParse::Param(Args, TEXT("ControlScreens"));
    const bool bFull = FParse::Param(Args, TEXT("ChampionshipFull"));
    int32 Restart = 0;
    FParse::Value(Args, TEXT("ChampionshipRestart="), Restart);
    const int32 Target = Restart == 2 ? 2 : FParse::Param(Args, TEXT("ChampionshipSeason")) ? FPaddleSeason::Rounds : 1;
    P->GetCareer();
    const TStrongObjectPtr<UPaddleCareerSave> Original(FDriver::Career(*P));
    const FString Slot = Restart ? TEXT("ChampionshipRestartCareer") : TEXT("");
    if (Restart == 1) UGameplayStatics::DeleteGameInSlot(Slot, 0);
    FDriver::UseCareer(*P, UPaddleCareerSave::Load(Slot));
    P->ShowHome();
    const auto Map = P->GetSelectedMap();
    const auto Scenery = P->GetActiveVisualStyle();
    const uint32 Layout = Game->GetArena()->GetLayoutSeed();
    // A court of the player's own that no round uses, to see it come back.
    constexpr uint32 OwnLayout = 4711;
    TestTrue(TEXT("The player has a Reshuffle court"), FDriver::SetCourt(*P, EPaddleMap::Reshuffle, OwnLayout, Scenery));
    if (Restart == 2)
    {
        const auto& Season = P->GetChampionship()->Season();
        TestEqual(TEXT("The game remembers round one after a restart"), Season.Round(), 1);
        AddInfo(TEXT("After restart: ") + TableText(Season));
        auto Again = Season;
        for (auto& Fixture : Again.Fixtures) if (Fixture.bPlayed && !Fixture.Has(0)) FPaddleSeason::Simulate(Again.Seed, Fixture);
        TestEqual(TEXT("Simulating again gives the saved results"), ResultText(Again), ResultText(Season));
    }
    const auto Shoot = [bScreens](const FString& Name) { if (bScreens) FScreenshotRequest::RequestScreenshot(Name + TEXT(".png"), true, false); };
    // Rendered frames need time to load art before each picture.
    const int32 Pause = bScreens ? 90 : 3;
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleSeasonStep([=, this, Stage = 0, Frame = 0, Total = 0, bLeft = Restart == 2, Round = 0]() mutable
    {
        const auto Next = [&](int32 To) { Stage = To; Frame = 0; return false; };
        auto* Menu = FDriver::Menu(*P);
        auto* Bot = Game->GetBot();
        if (++Total > 700000)
        {
            AddError(FString::Printf(TEXT("Championship walkthrough timed out in stage %d"), Stage));
            return true;
        }
        ++Frame;
        if (Stage == 0)
        {
            if (Frame < Pause) return false;
            P->ChooseHome(APaddlePlayerController::ChampionshipRow);
            Menu = FDriver::Menu(*P);
            if (!TestNotNull(TEXT("The Play page opens the championship"), Menu)) return true;
            P->ShowChampionship();
            TestTrue(TEXT("Opening twice changes nothing"), FDriver::Menu(*P) == Menu);
            SeasonKey(*P, EKeys::C);
            TestFalse(TEXT("The court shortcut stays closed"), P->IsPickingCourt());
            if (Restart == 2) return Next(4);
            TestTrue(TEXT("A new player chooses a level first"), Menu->GetView() == SMenu::EView::Setup);
            return Next(1);
        }
        if (Stage == 1)
        {
            if (Frame == Pause) Shoot(TEXT("ChampionshipSetup"));
            if (Frame < Pause + 4) return false;
            // Amateur to Pro, then on to Start with the controller.
            SeasonKey(*P, EKeys::Right);
            SeasonKey(*P, EKeys::Gamepad_DPad_Right);
            SeasonKey(*P, EKeys::Left);
            SeasonKey(*P, EKeys::Gamepad_DPad_Down);
            TestEqual(TEXT("Down reaches Start"), Menu->GetFocus(), int32(SMenu::Begin));
            SeasonKey(*P, EKeys::Gamepad_FaceButton_Bottom);
            const auto& Title = *P->GetChampionship();
            if (!TestTrue(TEXT("The season starts at the chosen level"), Title.HasSeason() && Title.Season().Level == EPaddleBotLevel::Pro)) return true;
            TestTrue(TEXT("The menu difficulty is separate"), P->GetPreferences().BotLevel == EPaddleBotLevel::Amateur);
            TestTrue(TEXT("The table opens with Play selected"), Menu->GetView() == SMenu::EView::Season && Menu->GetFocus() == SMenu::Play);
            return Next(2);
        }
        if (Stage == 2)
        {
            if (Frame == Pause) Shoot(TEXT("ChampionshipStart"));
            if (Frame < Pause + 4) return false;
            const FGuid Season = P->GetChampionship()->Season().Id;
            SeasonKey(*P, EKeys::Up);
            TestEqual(TEXT("Up reaches New season"), Menu->GetFocus(), int32(SMenu::NewSeason));
            SeasonKey(*P, EKeys::Enter);
            SeasonKey(*P, EKeys::Enter);
            SeasonKey(*P, EKeys::Enter);
            TestTrue(TEXT("Replacing a running season asks first, with Keep selected"),
                Menu->GetView() == SMenu::EView::Confirm && Menu->GetFocus() == SMenu::Keep);
            return Next(3);
        }
        if (Stage == 3)
        {
            if (Frame == Pause) Shoot(TEXT("ChampionshipReplace"));
            if (Frame < Pause + 4) return false;
            const FGuid Season = P->GetChampionship()->Season().Id;
            SeasonKey(*P, EKeys::Enter);
            TestTrue(TEXT("Keep season keeps it"), Menu->GetView() == SMenu::EView::Season && P->GetChampionship()->Season().Id == Season);
            Menu->Activate(SMenu::NewSeason);
            Menu->Activate(SMenu::Begin);
            SeasonKey(*P, EKeys::Right);
            SeasonKey(*P, EKeys::Enter);
            TestTrue(TEXT("Start new replaces it"), Menu->GetView() == SMenu::EView::Season && P->GetChampionship()->Season().Id != Season);
            return Next(4);
        }
        if (Stage == 4)
        {
            // Championship screen, before a round.
            if (Frame == Pause && Round && Round < 3) Shoot(FString::Printf(TEXT("ChampionshipRound%d"), Round));
            if (Frame < Pause + 4) return false;
            Round = P->GetChampionship()->Season().Round();
            SeasonKey(*P, EKeys::Enter);
            TestTrue(TEXT("Play leaves the menu"), !FDriver::Menu(*P) && P->GetChampionship()->InMatch());
            // The Rookie match after the tutorial must never soften a rival.
            FDriver::ForceRookie(*P);
            return Next(5);
        }
        if (Stage == 5)
        {
            if (!Bot || (Game->GetPhase() != EDuelPhase::Playing && Game->GetPhase() != EDuelPhase::Kickoff))
            {
                if (bScreens && !Round && bLeft && Bot && Game->GetPhase() == EDuelPhase::Countdown && P->Cinema.Active())
                {
                    if (Frame % 60 == 30 && P->Cinema.Shot == FPaddleCinema::EShot::Venue) Shoot(TEXT("ChampionshipVenue"));
                    if (Frame % 60 == 30 && P->Cinema.Shot == FPaddleCinema::EShot::Orange) Shoot(TEXT("ChampionshipRival"));
                }
                return false;
            }
            const auto& Season = P->GetChampionship()->Season();
            const auto* Rival = P->ChampionshipRival();
            if (!TestNotNull(TEXT("A named rival"), Rival)) return true;
            const auto Venue = EPaddleVisualStyle(Season.Venues[Round]);
            TestTrue(TEXT("The round's venue on the Standard court"), P->GetActiveVisualStyle() == Venue && P->GetSelectedMap() == EPaddleMap::Standard);
            TestTrue(TEXT("The rival drives their own car in their own way"), Bot->BotLevel == Season.Level && Bot->BotProfile.IsSet() &&
                Bot->SeatModel == PaddleSkins::ModelIndex(Rival->Car));
            if (!bLeft)
            {
                // Walk out of the first match through the real pause menu.
                bLeft = true;
                SeasonKey(*P, EKeys::Escape);
                TestTrue(TEXT("Pause during the round"), P->IsControlsMenuOpen() && World->IsPaused());
                return Next(9);
            }
            P->GetPawn<APaddleCar>()->SetBotDriver(true);
            if (!bFull) FDriver::ShortenMatch(*Game, 25.);
            return Next(6);
        }
        if (Stage == 9)
        {
            if (Frame == Pause) Shoot(TEXT("ChampionshipPause"));
            if (Frame < Pause + 4) return false;
            SeasonKey(*P, EKeys::Gamepad_Special_Left);
            TestTrue(TEXT("Back to season asks first"), P->IsConfirmingLeave());
            return Next(10);
        }
        if (Stage == 10)
        {
            if (Frame == Pause) Shoot(TEXT("ChampionshipLeave"));
            if (Frame < Pause + 4) return false;
            SeasonKey(*P, EKeys::Right);
            SeasonKey(*P, EKeys::Enter);
            TestTrue(TEXT("Leaving returns to the season with the round unplayed"), FDriver::Menu(*P) && !Game->IsDuel() &&
                !P->GetChampionship()->InMatch() && P->GetChampionship()->Season().Round() == Round);
            return Next(4);
        }
        if (Stage == 6)
        {
            if (Frame == 240 && !Round) Shoot(TEXT("ChampionshipMatch"));
            if (Game->GetPhase() != EDuelPhase::Finished) return false;
            AddInfo(FString::Printf(TEXT("Round %d: %d-%d%s against %s"), Round + 1, Game->GetPlayerGoals(), Game->GetBotGoals(),
                Game->IsOvertime() ? TEXT(" after overtime") : TEXT(""), P->ChampionshipRival()->Name));
            P->GetPawn<APaddleCar>()->SetPlayerDriver();
            return Next(7);
        }
        if (Stage == 7)
        {
            // The winner's shot ends on its own after four seconds.
            if (P->Cinema.Active()) { Frame = FMath::Min(Frame, 5); return false; }
            if (Frame == Pause && !Round) Shoot(TEXT("ChampionshipResult"));
            if (Frame < Pause + 4) return false;
            const auto& Season = P->GetChampionship()->Season();
            TestEqual(TEXT("The result counted once, over many frames"), Season.Round(), Round + 1);
            const auto* Mine = Season.PlayerFixture(Round);
            TestTrue(TEXT("With the score on the board"), Mine->HomeGoals == Game->GetPlayerGoals() && Mine->AwayGoals == Game->GetBotGoals());
            const auto& Bots = P->GetCareer()->Current().Tables[int32(EPaddleCareerMode::Bot)];
            TestEqual(TEXT("Career counts it as a bot match"), Bots.Games(), Round + 1);
            TestTrue(TEXT("The rival is still named"), P->ChampionshipRival() != nullptr);
            for (int32 I = 0; I < 3; ++I) SeasonKey(*P, EKeys::Down);
            TestEqual(TEXT("Standings, Change car and Settings are the choices"), P->GetResultChoice(), 0);
            TestTrue(TEXT("Full time shows the settled position"), !P->GetChampionship()->RoundSummary().IsEmpty());
            SeasonKey(*P, EKeys::Enter);
            Menu = FDriver::Menu(*P);
            if (!TestTrue(TEXT("Standings leads to the updated table"), Menu && Menu->GetView() == SMenu::EView::Season && !P->GetChampionship()->InMatch())) return true;
            int32 Settled = 0;
            for (const auto* Fixture : Season.RoundFixtures(Round)) Settled += Fixture->bPlayed;
            TestTrue(TEXT("All four fixtures are in"), Settled == 4 && Season.Round() == Round + 1);
            ++Round;
            if (Round < Target) return Next(4);
            AddInfo(FString::Printf(TEXT("After round %d: "), Round) + TableText(Season));
            return Next(8);
        }
        if (Stage == 11)
        {
            if (Frame == Pause) Shoot(TEXT("ChampionshipHome"));
            if (Frame < Pause + 4) return false;
            FDriver::SetCourt(*P, Map, Layout, Scenery);
            FDriver::UseCareer(*P, Original.Get());
            P->ChooseHome(APaddlePlayerController::FreePlayRow);
            return Next(12);
        }
        if (Stage == 12)
        {
            // Let the camera finish moving from Home to the car. Forcing
            // FinishEntry leaves a pending view blend for the next test.
            if (P->IsHome() && Frame < 240) return false;
            TestTrue(TEXT("Free Play starts after leaving the table"),
                !P->IsHome() && !P->IsInDuel() && !World->IsPaused());
            return true;
        }
        if (Frame == Pause) Shoot(Round == FPaddleSeason::Rounds ? TEXT("ChampionshipFinal") : TEXT("ChampionshipTable"));
        if (Frame < Pause + 4) return false;
        if (Round == FPaddleSeason::Rounds)
        {
            SeasonKey(*P, EKeys::Enter);
            TestTrue(TEXT("A finished season offers a new one"), Menu->GetView() == SMenu::EView::Setup);
            SeasonKey(*P, EKeys::Escape);
        }
        SeasonKey(*P, EKeys::Gamepad_FaceButton_Right);
        TestTrue(TEXT("Back closes the championship and restores the court"), !FDriver::Menu(*P) && P->IsHome() && !P->IsConfirmingLeave() &&
            P->GetSelectedMap() == EPaddleMap::Reshuffle && Game->GetArena()->GetLayoutSeed() == OwnLayout && P->GetActiveVisualStyle() == Scenery);
        TestTrue(TEXT("The menu is back on Championship"), P->GetHomePage() == APaddlePlayerController::EHomePage::Play &&
            P->GetHomeChoice() == APaddlePlayerController::ChampionshipRow);
        TestTrue(TEXT("Play 1v1 keeps its own level"), P->GetBotLevel() == P->GetPreferences().BotLevel);
        return Next(11);
    }));
    return true;
}

// Measures how strong the rivals really are, which the walkthrough cannot: full matches against a plain bot, each from
// its own kickoff order. Takes minutes, so it only plays with -RivalDuels=<seeds>. -RivalDriver=<n> picks one rival,
// 0 the level itself for comparison, and -RivalLast=<n> extends that to a range. -RivalLevel and -RivalOpponent set the two levels, Pro by default.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRivalStrengthTest, "PaddleLeague.Championship.Strength",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRivalStrengthTest::RunTest(const FString& Parameters)
{
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* P = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    const TCHAR* Args = FCommandLine::Get();
    int32 Seeds = 0, First = 0, Last = PaddleRivals::Count, Level = int32(EPaddleBotLevel::Pro), Against = Level;
    if (!FParse::Value(Args, TEXT("RivalDuels="), Seeds) || Seeds <= 0)
    {
        AddInfo(TEXT("Not measured. Add -RivalDuels=<seeds> to play the matches."));
        return true;
    }
    if (FParse::Value(Args, TEXT("RivalDriver="), First)) Last = First;
    FParse::Value(Args, TEXT("RivalLast="), Last);
    FParse::Value(Args, TEXT("RivalLevel="), Level);
    FParse::Value(Args, TEXT("RivalOpponent="), Against);
    if (!TestTrue(TEXT("A local game and valid choices"), Game && P && !Game->IsLan() && P->GetPawn<APaddleCar>() && First >= 0 && First <= Last && Last <= PaddleRivals::Count &&
        FMath::IsWithin(Level, 0, int32(EPaddleBotLevel::Count)) && FMath::IsWithin(Against, 0, int32(EPaddleBotLevel::Count)))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleSeasonStep([=, this, Driver = First, Seed = 0, Wins = 0, For = 0, Lost = 0,
        bPlaying = false, Scores = FString()]() mutable
    {
        auto* Car = P->GetPawn<APaddleCar>();
        if (!bPlaying)
        {
            Game->ReturnToTraining();
            Game->SetMatchSeed(1000 + Seed * 97);
            Game->StartDuel();
            Game->SkipIntroduction();
            auto* Bot = Game->GetBot();
            Bot->BotLevel = EPaddleBotLevel(Level);
            if (Driver) Bot->BotProfile = PaddleRivals::Profile(Driver, Bot->BotLevel);
            Car->BotLevel = EPaddleBotLevel(Against);
            Car->SetBotDriver(true);
            bPlaying = true;
            return false;
        }
        if (Game->GetPhase() != EDuelPhase::Finished) return false;
        bPlaying = false;
        const int32 Own = Game->GetBotGoals(), Other = Game->GetPlayerGoals();
        Wins += Own > Other;
        For += Own;
        Lost += Other;
        Scores += FString::Printf(TEXT(" %d-%d"), Own, Other);
        if (++Seed < Seeds) return false;
        // Logged at once, since a test's own messages only appear when it ends.
        UE_LOG(LogTemp, Display, TEXT("Strength %s on %s against %s: %d of %d won, %d-%d,%s"), Driver ? PaddleRivals::Get(Driver).Name : TEXT("plain"),
            PaddleBotName(EPaddleBotLevel(Level)), PaddleBotName(EPaddleBotLevel(Against)), Wins, Seeds, For, Lost, *Scores);
        Seed = Wins = For = Lost = 0;
        Scores.Reset();
        if (++Driver <= Last) return false;
        Car->BotLevel = EPaddleBotLevel::Amateur;
        Car->SetPlayerDriver();
        Game->SetMatchSeed(APaddleGameMode::DefaultMatchSeed);
        Game->ReturnToTraining();
        return true;
    }));
    return true;
}

#endif

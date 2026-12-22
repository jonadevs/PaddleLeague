#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleMatchStats.h"
#include "PaddleCareer.h"
#include "PaddleLan.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleMatchStatsTest, "PaddleLeague.Online.MatchStats",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleMatchStatsTest::RunTest(const FString& Parameters)
{
    using Tracker = FPaddleMatchTracker;
    constexpr auto Map = EPaddleMap::Standard;
    const FVector Position(4500,0,200), Shot(1800,0,0), Pass(0,600,0), Stop(0,0,0);
    TestTrue(TEXT("Direct shot"),Tracker::OnTarget(false,Map,Position,Shot));
    TestTrue(TEXT("Rolling orange shot"),Tracker::OnTarget(true,Map,{-4500,0,92},-Shot));
    TestFalse(TEXT("Wrong end"),Tracker::OnTarget(true,Map,Position,Shot));
    TestFalse(TEXT("Post"),Tracker::OnTarget(false,Map,{4500,900,200},Shot));
    TestFalse(TEXT("Outside forecast"),Tracker::OnTarget(false,Map,Position,{120,0,0}));
    TestTrue(TEXT("Raised goal"),Tracker::OnTarget(false,EPaddleMap::RaisedGoals,{4500,0,1050},Shot));
    TestFalse(TEXT("Under raised goal"),Tracker::OnTarget(false,EPaddleMap::RaisedGoals,Position,Shot));
    TestTrue(TEXT("Split goal"),Tracker::OnTarget(false,EPaddleMap::SplitGoals,{4500,-1300,200},Shot));
    TestFalse(TEXT("Between split goals"),Tracker::OnTarget(false,EPaddleMap::SplitGoals,Position,Shot));

    Tracker Match;
    auto& Stats = Match.Stats;
    TestEqual(TEXT("No MVP without points"),int32(Stats.MvpMask(15)),0);
    Match.Touch(2,false,1.,Map,Position,Stop,Pass);
    Match.Touch(0,false,2.,Map,Position,Pass,Shot);
    Match.Touch(0,false,2.1,Map,Position,Shot,Shot);
    Match.Touch(1,true,2.2,Map,Position,Shot,Shot*.9);
    Match.Goal(true,2.5,2500.);
    TestEqual(TEXT("Deflection keeps scorer"),Stats.Scorer,0);
    TestEqual(TEXT("Assist survives repeated touches"),Stats.Assist,2);
    TestEqual(TEXT("One shot"),Stats.Players[0].Shots,1);
    TestEqual(TEXT("No false save"),Stats.Players[1].Saves,0);
    TestEqual(TEXT("Goal speed"),Stats.GoalKmh,90);
    TestEqual(TEXT("Goal and shot points"),Stats.Players[0].Points(),110);
    TestEqual(TEXT("Assist points"),Stats.Players[2].Points(),50);
    Match.Kickoff();
    TestEqual(TEXT("New kickoff clears scorer"),Stats.Scorer,INDEX_NONE);
    TestEqual(TEXT("Personal speed record survives kickoff"),Stats.Players[0].FastestKmh,90);
    Match.Touch(0,false,1.,Map,Position,Stop,Shot);
    Match.Touch(1,true,1.1,Map,Position,Shot,Pass);
    TestEqual(TEXT("Save"),Stats.Players[1].Saves,1);
    Match.Touch(2,false,1.2,Map,Position,Pass,Pass);
    Match.Goal(true,2.,1000.);
    TestEqual(TEXT("Opponent breaks assist chain"),Stats.Assist,INDEX_NONE);
    TestEqual(TEXT("Bank goal counts as shot"),Stats.Players[2].Shots,1);
    TestEqual(TEXT("MVP uses winner seats"),int32(Stats.MvpMask(5)),4);
    TestEqual(TEXT("Loser excluded"),int32(Stats.MvpMask(10)),2);
    Match.Kickoff();
    Match.Touch(1,true,1.,Map,Position,Stop,Pass);
    Match.Goal(true,2.,1000.);
    TestEqual(TEXT("Own goal identified"),Stats.OwnGoal,1);
    TestEqual(TEXT("No attacking credit"),Stats.Scorer,INDEX_NONE);
    TestEqual(TEXT("No own goal points"),Stats.Players[1].Goals,0);
    TestEqual(TEXT("No speed record for an own goal"),Stats.Players[1].FastestKmh,0);
    Match.Kickoff();
    Match.Touch(0,false,1.,Map,Position,Stop,Pass);
    Match.Touch(2,false,6.,Map,Position,Pass,Shot);
    Match.Goal(true,6.1,1000.);
    TestEqual(TEXT("Old pass expires"),Stats.Assist,INDEX_NONE);
    Match.Kickoff();
    Match.Goal(false,3.,0.);
    TestEqual(TEXT("No stale touch"),Stats.Scorer,INDEX_NONE);
    Stats.Players[0] = Stats.Players[2];
    TestEqual(TEXT("Shared MVP"),int32(Stats.MvpMask(5)),5);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleCareerTest, "PaddleLeague.Online.Career",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleCareerTest::RunTest(const FString& Parameters)
{
    const FString Slot = TEXT("PaddleCareerTest-") + FGuid::NewGuid().ToString();
    auto* Save = UPaddleCareerSave::Load(Slot);
    TestFalse(TEXT("Reject empty profile"), Save->SetName(TEXT("   !"), true));
    TestTrue(TEXT("Create profile"), Save->SetName(TEXT("  Driver 2 "), true));
    TestFalse(TEXT("Unique local names"), Save->SetName(TEXT("player 1"), false));
    TestTrue(TEXT("Rename"), Save->SetName(TEXT("Racer"), false));
    FPaddleLobby Lobby;
    Lobby.bDoubles = true;
    for (int32 I = 0; I < 4; ++I) Lobby.Connect(I);
    Lobby.Players[0].bOrange = Lobby.Players[1].bOrange = true;
    Lobby.Players[2].bOrange = Lobby.Players[3].bOrange = false;
    FPaddleScore Score;
    Score.Orange = 3;
    Score.Blue = 2;
    Score.bOvertime = true;
    Score.Stats.MatchId = FGuid::NewGuid();
    auto& Stats = Score.Stats.Players[1];
    Stats.Goals = Stats.Assists = Stats.Saves = 1;
    Stats.Shots = 4;
    Stats.FastestKmh = 112;
    const auto Finish = [&] { return Save->Record(Score, 1, &Lobby, EPaddleMap::SplitGoals); };
    TestFalse(TEXT("Unfinished games ignored"), Finish());
    Score.Phase = EDuelPhase::Finished;
    TestTrue(TEXT("Swapped team result"), Finish());
    const auto* First = Save->RecapFor(Score.Stats.MatchId);
    TestTrue(TEXT("Orange gets its own first win and speed, without a previous record"),
        First && First->Progress == TEXT("First win") && First->Highlight == TEXT("112 km/h") && !First->bFaster);
    TestFalse(TEXT("Repeated results ignored"), Finish());
    TestTrue(TEXT("Repeated results leave the comparison intact"), Save->RecapFor(Score.Stats.MatchId) == First);
    TestTrue(TEXT("Save profile"), Save->Store());
    Save = UPaddleCareerSave::Load(Slot);
    TestEqual(TEXT("Active profile restored"), Save->Current().Name, FString(TEXT("Racer")));
    TestFalse(TEXT("Returning to same result ignored"), Finish());
    TestNull(TEXT("Reloading cannot invent a record"), Save->RecapFor(Score.Stats.MatchId));
    const auto& Tables = Save->Current().Tables;
    TestTrue(TEXT("Saved counters"), Tables[2].Wins == 1 && Tables[2].Mvps == 1 &&
        Tables[2].Totals.FastestKmh == 112 && Tables[2].Totals.Points() == 240);
    TestTrue(TEXT("Round-trip history"), Tables[0].Recent.Num() == 1 && Tables[0].Recent[0].bOvertime &&
        Tables[0].Recent[0].Map == EPaddleMap::SplitGoals && Tables[0].Recent[0].ForGoals == 3);
    Lobby.bDoubles = false;
    Lobby.Players[0].bOrange = false;
    Score.Stats.MatchId = FGuid::NewGuid();
    TestTrue(TEXT("New match with identical score counts"), Finish());
    const auto* Second = Save->RecapFor(Score.Stats.MatchId);
    TestTrue(TEXT("A tied speed and a new streak across modes"), Second && !Second->bFaster &&
        Second->bLongerStreak && Second->Progress == TEXT("2 wins in a row"));
    TestEqual(TEXT("Home favours a live streak"), Tables[0].HomeDetail(), FString(TEXT("2 wins in a row")));
    TestNull(TEXT("Results cannot leak into the next match"), Save->RecapFor(FGuid::NewGuid()));
    Score.Stats.MatchId = FGuid::NewGuid();
    TestTrue(TEXT("Bot match"), Save->Record(Score, 0, nullptr, EPaddleMap::Standard));
    TestTrue(TEXT("Separate modes"), Tables[1].Wins == 1 && Tables[2].Wins == 1 && Tables[3].Losses == 1);
    TestTrue(TEXT("Streak and win rate"), Tables[0].WinRate() == 67 && !Tables[0].Streak &&
        Tables[0].BestStreak == 2 && Tables[2].Streak == 1);
    for (int32 I = 0; I < 15; ++I)
    {
        Score.Stats.MatchId = FGuid::NewGuid();
        Finish();
    }
    TestTrue(TEXT("History bounded separately from totals"), Tables[0].Games() == 18 &&
        Tables[0].Recent.Num() == 12 && Tables[0].Recent[0].Id == Score.Stats.MatchId &&
        Tables[2].Recent.Num() == 1 && Tables[0].BestStreak == 15);
    TestEqual(TEXT("Other profile unchanged"), Save->Profiles[0].Tables[0].Games(), 0);
    Score.Orange = 1;
    Score.Stats.MatchId = FGuid::NewGuid();
    Stats.FastestKmh = 118;
    TestTrue(TEXT("Loss can still set a record"), Finish());
    const auto* Loss = Save->RecapFor(Score.Stats.MatchId);
    TestTrue(TEXT("Improve the speed without extending the winning streak"), Loss && Loss->bFaster &&
        Loss->Highlight == TEXT("118 km/h") && Loss->Detail.Contains(TEXT("112")) && !Loss->bLongerStreak);
    TestTrue(TEXT("Home keeps the faster goal after a loss"), Tables[0].HomeDetail().Contains(TEXT("118 km/h")));
    Save->Active = 0;
    TestNull(TEXT("Comparison belongs to the player who played"), Save->RecapFor(Score.Stats.MatchId));
    Stats = {};
    Stats.Saves = 2;
    Score.Orange = 0;
    Score.Stats.MatchId = FGuid::NewGuid();
    TestTrue(TEXT("Scoreless first result"), Finish());
    const auto* Defence = Save->RecapFor(Score.Stats.MatchId);
    TestEqual(TEXT("Home recognises saves before the first goal"), Save->Current().Tables[0].HomeDetail(), FString(TEXT("2 saves")));
    FPaddleCareerTable Newcomer;
    Newcomer.Losses = 2;
    TestTrue(TEXT("Home offers a target after two empty games"), Newcomer.HomeDetail().Contains(TEXT("first goal")));
    Newcomer.Totals.Shots = 1;
    TestEqual(TEXT("One shot is progress"), Newcomer.HomeDetail(), FString(TEXT("1 shot")));
    TestTrue(TEXT("Defensive credit for a scoreless match"), Defence && Defence->Highlight == TEXT("2 saves") &&
        Defence->Progress == TEXT("First match") && !Defence->bFaster);
    Stats = {};
    Stats.Goals = Stats.Shots = 1;
    Score.Stats.MatchId = FGuid::NewGuid();
    Score.Orange = 1;
    TestTrue(TEXT("A slow goal can have no rounded speed"), Finish());
    const auto* Slow = Save->RecapFor(Score.Stats.MatchId);
    TestTrue(TEXT("A goal takes precedence over a shot"), Slow && Slow->Highlight == TEXT("1 goal") && !Slow->bFaster);
    // The title screen can now be the first reader of the file.
    TArray<uint8> Damaged;
    Damaged.Init(0xf1, 150);
    TestTrue(TEXT("Seed damaged slot"), UGameplayStatics::SaveDataToSlot(Damaged, Slot, 0));
    auto* Unreadable = UPaddleCareerSave::Load(Slot);
    TestTrue(TEXT("Keep the damaged file read only"), Unreadable->bReadOnly && !Unreadable->Store());
    TArray<uint8> Check;
    TestTrue(TEXT("Never replace it with an empty career"), UGameplayStatics::LoadDataFromSlot(Check, Slot, 0) && Check == Damaged);
    UGameplayStatics::DeleteGameInSlot(Slot, 0);
    return true;
}

#endif

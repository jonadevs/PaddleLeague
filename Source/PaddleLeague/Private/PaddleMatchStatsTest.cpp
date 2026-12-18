#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleMatchStats.h"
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

#endif

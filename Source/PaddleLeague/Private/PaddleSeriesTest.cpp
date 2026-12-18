#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleLan.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleSeriesTest, "PaddleLeague.Online.Series",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleSeriesTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    FPaddleLobby Lobby;
    Lobby.bDoubles = true;
    for (int32 I = 0; I < 4; ++I) Lobby.Connect(I);
    Lobby.Players[1].bBot = true;
    TestTrue(TEXT("Shuffle casual teams"), Lobby.Apply(0,A::TeamRotation,Lobby.Revision,{},1));
    Lobby.ShuffleTeams();
    TestTrue(TEXT("New pairs, same seats"), Lobby.TeamSize(true) == 2 && Lobby.Players[1].bBot &&
        Lobby.Players[0].bOrange != Lobby.Players[2].bOrange);
    TestFalse(TEXT("Break requires series"), Lobby.Apply(0,A::BreakTime,Lobby.Revision,{},0));
    for (int32 Length = 1; Length <= 3; ++Length)
    {
        TestTrue(TEXT("Host sets series"), Lobby.Apply(0,A::SeriesLength,Lobby.Revision,{},Length));
        TestTrue(TEXT("Fixed teams"), !Lobby.bShuffle && !Lobby.Apply(0,A::TeamRotation,Lobby.Revision,{},1));
        Lobby.Rotation = EPaddleRotation::Vote;
        FPaddleSeries Series;
        FPaddleScore Score;
        Score.Stats.MatchId = FGuid::NewGuid();
        Score.Blue = 1;
        TestFalse(TEXT("No premature wins"), Series.Record(Lobby,Score));
        Score.Phase = EDuelPhase::Finished;
        for (int32 I = 1; I <= Lobby.BestOf; ++I)
        {
            Score.Stats.MatchId = FGuid::NewGuid();
            Score.Blue = I % 2;
            Score.Orange = 1 - Score.Blue;
            auto& Player = Score.Stats.Players[0];
            Player.Goals = Score.Blue;
            Player.Saves = Player.Shots = Player.Assists = 1;
            Player.FastestKmh = 120 - I;
            TestTrue(TEXT("Count finished game"), Series.Record(Lobby,Score));
            TestFalse(TEXT("Resumed result is idempotent"), Series.Record(Lobby,Score));
            TestEqual(TEXT("Standings"), Series.Blue + Series.Orange, I);
            TestEqual(TEXT("Play to clinch"), Series.Complete(Lobby.BestOf), I == Lobby.BestOf);
            TestEqual(TEXT("Fresh ballot"), Series.Count(0) + Series.Count(1) + Series.Count(2), 0);
            if (I == Lobby.BestOf) break;
            const auto& Choices = Series.Arenas;
            TestTrue(TEXT("Three new choices"), Choices[0] != Lobby.Arena && Choices[1] != Lobby.Arena &&
                Choices[2] != Lobby.Arena && Choices[0] != Choices[1] && Choices[0] != Choices[2] && Choices[1] != Choices[2]);
            TestFalse(TEXT("Exclude bots"), Series.Vote(Lobby,1,1));
            TestFalse(TEXT("Reject invalid direction"), Series.Vote(Lobby,0,42));
            Series.Vote(Lobby,0,1);
            Series.Vote(Lobby,2,-1);
            TestEqual(TEXT("First drawn wins tie"), Series.NextArena(), Choices[0]);
            Series.Vote(Lobby,0,-1);
            TestEqual(TEXT("Replace vote"), Series.NextArena(), Choices[2]);
            Lobby.Arena = Series.NextArena();
        }
        TestFalse(TEXT("Voting closed"), Series.Vote(Lobby,0,1));
        Score.Stats.MatchId = FGuid::NewGuid();
        TestFalse(TEXT("No extra games"), Series.Record(Lobby,Score));
        const auto& Sum = Series.Totals.Players[0];
        TestTrue(TEXT("Totals and peak speed"), Sum.Goals == Length+1 && Sum.Saves == Lobby.BestOf &&
            Sum.Shots == Lobby.BestOf && Sum.Assists == Lobby.BestOf && Sum.FastestKmh == 119 &&
            Series.Totals.MvpMask(15) == 1);
        for (auto Mode : {EPaddleRotation::Random, EPaddleRotation::Fixed})
        {
            Lobby.Rotation = Mode;
            Series = {};
            Series.Record(Lobby,Score);
            TestEqual(TEXT("Arena rotation"), Series.NextArena() == Lobby.Arena, Mode == EPaddleRotation::Fixed);
        }
    }
    Lobby.bAdvancing = true;
    Lobby.ResetReady();
    TestFalse(TEXT("No switches during loading"), Lobby.Apply(0,A::SwapTeams,Lobby.Revision));
    TestFalse(TEXT("No removal during loading"), Lobby.CanRemove(1,Lobby.Revision));
    for (int32 I : {0,2,3})
    {
        TestFalse(TEXT("Wait for each human"), Lobby.CanStart());
        Lobby.Apply(I,A::Loaded,Lobby.Revision);
    }
    TestTrue(TEXT("Automatic kickoff"), Lobby.CanStart());
    return true;
}
#endif

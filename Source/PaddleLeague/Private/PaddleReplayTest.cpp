#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleReplay.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleReplayTest, "PaddleLeague.Online.InstantReplay",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleReplayTest::RunTest(const FString& Parameters)
{
    FPaddleReplayPlan Plan;
    Plan.Begin(1050, 1000, 120);
    TestEqual(TEXT("Bounded window"), Plan.Length, 660);
    TestEqual(TEXT("Half speed through contact"), Plan.SourceStep(Plan.SlowStart + 72.), 540.);
    TestEqual(TEXT("Finish on the crossing"), Plan.SourceStep(Plan.Duration()), 660.);
    TestFalse(TEXT("Reject invalid seat"), Plan.Vote(4,15));
    TestFalse(TEXT("First vote"), Plan.Vote(0,15));
    TestFalse(TEXT("Repeated vote"), Plan.Vote(0,15));
    TestFalse(TEXT("Second vote"), Plan.Vote(2,15));
    TestFalse(TEXT("Third vote"), Plan.Vote(3,15));
    TestTrue(TEXT("All drivers voted"), Plan.Vote(1,15));
    Plan.Begin(30, 30, 0);
    TestTrue(TEXT("Early goal resets votes and never crosses kickoff"),
        !Plan.Votes && Plan.SlowStart == 0 && Plan.SourceStep(60.) == 30.);
    TestTrue(TEXT("Solo skip"), Plan.Vote(0,1));
    Plan.Votes = 0;
    TestTrue(TEXT("Bots neither vote nor block a skip"), !Plan.Vote(1,5) && !Plan.Votes &&
        !Plan.Vote(2,5) && Plan.Vote(0,5));

    FPaddleReplay Buffer;
    FPaddleReplay::FSample Frame;
    for (uint32 I = 0; I <= 1000; I += 1)
    {
        Frame.Step = I;
        Frame.Ball.SetLocation(FVector(I,0,100));
        Frame.Cars[3].SetLocation(FVector(-double(I),0,100));
        Frame.Visible = 15;
        Buffer.Record(Frame);
    }
    const auto Half = Buffer.Sample(1000, 243.5);
    TestEqual(TEXT("Wrapped ball interpolation"), Half.Ball.GetLocation().X, 756.5);
    TestEqual(TEXT("Fourth driver interpolation"), Half.Cars[3].GetLocation().X, -756.5);
    Buffer.Reset();
    Frame.Step = 9;
    Buffer.Record(Frame);
    Frame.Step = 13;
    Frame.Ball.SetLocation(FVector(1008,0,100));
    Frame.Visible = 7;
    Buffer.Record(Frame);
    TestEqual(TEXT("Interpolate dropped snapshots"), Buffer.Sample(13,2.).Ball.GetLocation().X, 1004.);
    TestEqual(TEXT("Demolition at crossing"), int32(Buffer.Sample(13,0.).Visible), 7);
    return true;
}
#endif

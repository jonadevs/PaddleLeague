#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleReconciliation.h"
#include "PaddleJumpInput.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRapidJumpTest, "PaddleLeague.Online.RapidGuestJump",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleRapidJumpTest::RunTest(const FString& Parameters)
{
    using namespace PaddleJumpInput;
    uint32 Used = 10;
    TestTrue(TEXT("Coalesced pair launches"), Consume(12, Used, true, false));
    TestEqual(TEXT("One press remains"), Used, 11u);
    TestFalse(TEXT("Suspension still in contact"), Consume(12, Used, true, true));
    TestTrue(TEXT("Second press on takeoff"), Consume(12, Used, false, true));
    TestFalse(TEXT("Repeated packet cannot retrigger"), Consume(12, Used, false, false));
    TestFalse(TEXT("Late packet cannot rewind"), Consume(11, Used, true, false));
    TestTrue(TEXT("Counter gap cannot queue a burst"), Consume(500, Used, true, false) && Used == 500);
    TestTrue(TEXT("Neutral press has an explicit value"), Pack(0,0,0) && Unpack(Pack(0,0,0)).IsZero());
    TestTrue(TEXT("Diagonal flip retains stick"), Unpack(Pack(-1,.6,-.3)).Equals(FVector(-1,.6,-.3), .004));
    TestTrue(TEXT("Malformed axes stay bounded"), Unpack(MAX_uint32).Equals(FVector::OneVector));

    FPaddleCarView History[12];
    for (int32 I = 0; I < 12; ++I) History[I].ConsumedJumps = I < 4 ? 2 : I < 9 ? 1 : 0;
    auto Sample = [&](int32 I) -> const FPaddleCarView& { return History[I]; };
    using PaddleReconciliation::AlignGuestJump;
    TestEqual(TEXT("Held input cannot cancel second jump"), AlignGuestJump(1, 2, 12, Sample), 4);
    TestEqual(TEXT("Flip impulse is not applied twice"), AlignGuestJump(2, 6, 12, Sample), 3);
    TestEqual(TEXT("Matching step stays unchanged"), AlignGuestJump(1, 6, 12, Sample), 6);
    TestEqual(TEXT("Delayed pair preserves launch across 75 ms"), AlignGuestJump(0, 0, 12, Sample), 9);
    TestEqual(TEXT("Large counter mismatch is not a tap pair"), AlignGuestJump(5, 0, 12, Sample), 0);
    TestEqual(TEXT("Missing sample"), AlignGuestJump(0, 6, 9, Sample), 6);
    History[4].Respawn = 1;
    TestEqual(TEXT("No jump matching across respawn"), AlignGuestJump(2, 6, 12, Sample), 6);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleReconciliationTest, "PaddleLeague.Online.Reconciliation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleReconciliationTest::RunTest(const FString& Parameters)
{
    using namespace PaddleReconciliation;
    FPaddleRigidFrame History[10];
    auto Sample = [&](int32 I) -> const FPaddleRigidFrame& { return History[I]; };
    for (int32 I = 0; I < 10; ++I)
    {
        History[I].Position = FVector(10 * FMath::Abs(I - 4), 0, 0);
        History[I].Velocity = FVector(I <= 4 ? 1200 : -1200, 0, 0);
    }
    TestEqual(TEXT("Late guest hit does not get applied twice"), AlignImpact(History[4], 6, 10, Sample), 4);
    TestEqual(TEXT("Early guest hit is not undone"), AlignImpact(History[5], 3, 10, Sample), 5);
    TestEqual(TEXT("Matching motion keeps input time"), AlignImpact(History[0], 4, 10, Sample), 4);
    FPaddleRigidFrame Miss = History[4];
    Miss.Position = FVector(800, 0, 0);
    TestEqual(TEXT("Distant hit uses host correction"), AlignImpact(Miss, 6, 10, Sample), 6);
    Miss = History[4];
    Miss.Velocity = FVector(0, 1200, 0);
    TestEqual(TEXT("Disputed direction uses host correction"), AlignImpact(Miss, 6, 10, Sample), 6);
    TestEqual(TEXT("Does not search expired samples"), AlignImpact(History[5], 3, 4, Sample), 3);
    TestEqual(TEXT("No later impulse"), BallTravelSteps(4, Sample), 4);
    TestEqual(TEXT("Travel ends at rebound"), BallTravelSteps(7, Sample), 2);
    History[6].Velocity = FVector(0, 1600, 0);
    TestEqual(TEXT("First of two hits bounds projection"), BallTravelSteps(7, Sample), 0);
    History[2].Position = FVector(4500, 0, 0);
    TestEqual(TEXT("Never extrapolate across a reset"), BallTravelSteps(4, Sample), 1);

    const FVector Impact(2400, 0, 0);
    TestTrue(TEXT("80 ms of impact prediction is bounded"),
        PositionStep(FVector::ZeroVector, Impact, .08).Equals(FVector(24, 0, 0), .001));
    TestTrue(TEXT("Small corrections retain their timing"),
        PositionStep(FVector(10, 0, 0), FVector(100, 0, 0), .02).Equals(FVector(4.8, 0, 0), .001));
    FVector Error(195, 0, 0);
    for (int32 I = 0; I < 20; ++I)
    {
        const FVector Shift = PositionStep(Error, FVector::ZeroVector, .08);
        TestTrue(TEXT("Ordinary correction stays bounded"), Shift.Size() <= 45.001);
        Error -= Shift;
    }
    TestTrue(TEXT("Repeated updates converge"), Error.Size() < 1.);
    const FVector Reset(5400, 0, 0);
    TestTrue(TEXT("Teleports skip impact projection"), PositionStep(Reset, Impact, .08).Equals(Reset));

    FVisualOffset View;
    View.Correct(FVector(20, 0, 0), 24.);
    const double Shown = 20. + View.Advance(1. / 60.).X;
    TestTrue(TEXT("First frame softens a 20 cm correction"), Shown > 0. && Shown < 8.);
    View.Correct(FVector(50, 0, 0), 24.);
    TestTrue(TEXT("Repeated corrections stay bounded"), View.Residual.Size() <= 24.);
    FVisualOffset Slow = View;
    for (int32 I = 0; I < 12; ++I) View.Advance(1. / 120.);
    for (int32 I = 0; I < 3; ++I) Slow.Advance(1. / 30.);
    TestTrue(TEXT("Decay independent of display rate"), View.Residual.Equals(Slow.Residual, .001));
    TestTrue(TEXT("Settles completely"), View.Advance(.2).IsZero());
    View.Correct(FVector(18, 0, 0), 24.);
    View.Correct(FVector(0, 2000, 0), 24.);
    TestTrue(TEXT("Teleport clears smoothing"), View.Residual.IsZero());
    const FQuat SmallTurn(FVector::UpVector, .12);
    View.Correct(FVector::ZeroVector, 24., SmallTurn);
    TestTrue(TEXT("Skin cancels immediate rotation pop"), (View.Turn * SmallTurn).IsIdentity(.0001));
    View.Correct(FVector::ZeroVector, 24., SmallTurn);
    TestTrue(TEXT("Angular smoothing stays within ten degrees"), View.Turn.GetAngle() <= .175);
    Slow = View;
    for (int32 I = 0; I < 8; ++I) View.Advance(1. / 120.);
    Slow.Advance(1. / 15.);
    TestTrue(TEXT("Turn decay is frame independent"), View.Turn.Equals(Slow.Turn, .0001));
    View.Correct(Reset, 24., SmallTurn);
    TestTrue(TEXT("Teleport clears turn"), View.Turn.IsIdentity());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleTimelineTest, "PaddleLeague.Online.Timeline",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleTimelineTest::RunTest(const FString& Parameters)
{
    using namespace PaddleReconciliation;
    FWorldClock Clock;
    TestEqual(TEXT("No initial acknowledgment"), Clock.Observe(70, 5, INDEX_NONE, 20), 0);
    TestEqual(TEXT("First input anchors history"), Clock.Observe(72, 7, 9, 20), 9);
    TestEqual(TEXT("Late snapshot uses older sample"), Clock.Observe(77, 9, 12, 20), 12);
    TestEqual(TEXT("Burst catches up without a local ack"), Clock.Observe(78, 13, INDEX_NONE, 20), 9);
    TestEqual(TEXT("One held input cannot retime the ball"), Clock.Observe(80, 15, 1, 20), 9);
    TestEqual(TEXT("No negative age"), Clock.Observe(81, 35, INDEX_NONE, 20), 0);
    TestEqual(TEXT("Never exceed available history"), Clock.Observe(121, 36, 20, 6), 5);
    Clock = {};
    Clock.Observe(MAX_uint32 - 1, MAX_uint32, 8, 24);
    TestEqual(TEXT("Unsigned step rollover"), Clock.Observe(1, 2, INDEX_NONE, 24), 8);

    FPaddleCorrections Stats;
    Stats.Record(.5, 1., 0., 2.);
    Stats.Record(25., 3., 1., 1.);
    TestTrue(TEXT("Count corrections at one cm per update"), Stats.Updates == 2 && Stats.Local == 1 &&
        Stats.Remote == 2 && Stats.Ball == 1 && Stats.LocalPeak == 25. && Stats.TurnPeak == 2.);
    return true;
}
#endif

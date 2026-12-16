#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleOnline.h"
#include "PaddlePlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

void UPaddleOnline::RunMenuTest()
{
    static const bool bSmoke = FParse::Param(FCommandLine::Get(), TEXT("PrivateLoopback")) &&
        FParse::Param(FCommandLine::Get(), TEXT("LanSmoke"));
    if (FParse::Param(FCommandLine::Get(), TEXT("TestReconnect")) && FParse::Param(FCommandLine::Get(), TEXT("LanSmoke")) && GetWorld())
    {
        static bool bShot = false;
        if (Recovery.RetryAt && !bShot && FParse::Param(FCommandLine::Get(), TEXT("LanScreens")) &&
            GetWorld()->GetNetMode() == NM_Standalone && Message.Contains(TEXT("Retry 1/")))
        {
            FScreenshotRequest::RequestScreenshot(TEXT("Reconnecting.png"), true, false);
            bShot = true;
        }
        static bool bHosted = false;
        if (GetWorld()->GetNetMode() == NM_ListenServer) bHosted = true;
        const auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
        if (Player && Player->IsHome() && !IsBusy() && (bHosted || Message == TEXT("The host closed the match.")))
        {
            if (bTravel || Recovery.HasTarget()) UE_LOG(LogTemp, Error, TEXT("LAN TEST intentional leave kept retry state"));
            UE_LOG(LogTemp, Display, TEXT("LAN TEST %s passed"), bHosted ? TEXT("host") : TEXT("guest"));
            FPlatformMisc::RequestExit(false);
            return;
        }
    }
    if (bSmoke && !bTravel && GetWorld())
    {
        static int32 Step = 0;
        auto* Player = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController());
        if (Player && Player->IsHome() && Step < 5)
        {
            const bool bCreate = FParse::Param(FCommandLine::Get(), TEXT("PrivateHost"));
            if (++Step == 1)
            {
                if (!TransportInstalled()) UE_LOG(LogTemp, Error, TEXT("Epic transport unavailable in build"));
                Player->ChooseHome(3);
                if (!Player->IsOnlineMenu()) UE_LOG(LogTemp, Error, TEXT("Online menu failed to open"));
                if (!bCreate)
                {
                    Player->ChooseHome(1);
                    if (Message.IsEmpty() || bTravel) UE_LOG(LogTemp, Error, TEXT("Empty code accepted"));
                    for (int32 I = 0; I < 20; ++I)
                        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                            I % 2 == 0 ? EKeys::A : EKeys::Three, IE_Pressed, FPlatformTime::Cycles64()));
                    if (Player->JoinCode() != TEXT("A3A3A3A3A3A3A3A3A3A3")) UE_LOG(LogTemp, Error, TEXT("Code entry failed"));
                }
            }
            if (Step == 3 && FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
                FScreenshotRequest::RequestScreenshot(TEXT("PrivateMenu.png"), true, false);
            if (Step == 5) Player->ChooseHome(bCreate ? 0 : 1);
        }
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleOnlineRecoveryTest, "PaddleLeague.Online.Recovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleOnlineRecoveryTest::RunTest(const FString& Parameters)
{
    FPaddleReconnect Plan;
    TestFalse(TEXT("No retries before arrival"), Plan.Schedule(10));
    Plan.PrivateCode = TEXT("ABCD1234ABCD1234ABCD");
    double Now = 10.;
    for (double Delay : {2., 4., 8.})
    {
        TestTrue(TEXT("Schedule retry"), Plan.Schedule(Now));
        TestTrue(TEXT("Repeated error is idempotent"), Plan.Schedule(Now + 1.));
        Now += Delay;
        TestFalse(TEXT("Wait until due"), Plan.BeginIfDue(Now - .01));
        TestTrue(TEXT("Start one attempt"), Plan.BeginIfDue(Now));
        TestFalse(TEXT("No duplicate travel"), Plan.BeginIfDue(Now));
    }
    TestFalse(TEXT("Stop after third attempt"), Plan.Schedule(Now));
    Plan = {};
    Plan.LanAddress = TEXT("127.0.0.1:7777");
    TestTrue(TEXT("LAN retry"), Plan.Schedule(Now));
    Plan = {};
    TestFalse(TEXT("Cancel clears target and timer"), Plan.HasTarget() || Plan.BeginIfDue(Now + 60.));
    TestTrue(TEXT("Reject older guest"), FPaddleReconnect::IsMismatch(ENetworkFailure::OutdatedClient));
    TestTrue(TEXT("Reject older host"), FPaddleReconnect::IsMismatch(ENetworkFailure::OutdatedServer));
    TestFalse(TEXT("Timeout can recover"), FPaddleReconnect::IsMismatch(ENetworkFailure::ConnectionTimeout));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddlePrivateTest, "PaddleLeague.Online.PrivateMatch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddlePrivateTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("EOS SDK, driver and connection"), UPaddleOnline::TransportInstalled());
    const FString Code = TEXT("3ABE156722AE9D7ECB20");
    TestEqual(TEXT("Human readable"), UPaddleOnline::Format(Code), FString(TEXT("3ABE-1567-22AE-9D7E-CB20")));
    TestEqual(TEXT("Lowercase clipboard"), UPaddleOnline::Normalize(TEXT(" 3abe-1567-22ae-9d7e-cb20\r\n")), Code);
    TestTrue(TEXT("Incomplete"), UPaddleOnline::Normalize(Code.Left(19)).IsEmpty());
    TestTrue(TEXT("Too long"), UPaddleOnline::Normalize(Code + TEXT("1")).IsEmpty());
    TestTrue(TEXT("No URL options"), UPaddleOnline::Normalize(Code + TEXT("?listen")).IsEmpty());
    TestTrue(TEXT("No arbitrary hosts"), UPaddleOnline::Destination(TEXT("127.0.0.1")).IsEmpty());
    const FString Id = TEXT("0123456789abcdef0123456789abcdef");
    const FURL Url(nullptr, *UPaddleOnline::Destination(Id), TRAVEL_Absolute);
    TestTrue(TEXT("EOS survives Unreal URL parsing"), Url.Valid && Url.Host == TEXT("EOS:") + Id && Url.IsInternal());
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType != EWorldType::Game) continue;
        auto* Online = UPaddleOnline::Get(Context.World());
        if (!TestNotNull(TEXT("Private match service"), Online)) return false;
        TestFalse(TEXT("Closed to direct peers"), Online->Accepts(TEXT("EOS:") + Id));
        if (!UPaddleOnline::Configured())
        {
            Online->Start(true, {});
            TestTrue(TEXT("Missing credentials fail before travel"), !Online->IsBusy() && !Online->IsPrivate() &&
                Online->Feedback().Contains(TEXT("PaddleOnline.ini")));
            Online->Leave();
        }
    }
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleLobby.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleLobbyTest, "PaddleLeague.Online.Lobby",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleLobbyTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    auto Act = [&](int32 I, A Action){ return Lobby.Apply(I, Action, Lobby.Revision); };
    Act(0, A::Loaded);
    Act(0, A::Ready);
    TestFalse(TEXT("No solo kickoff"), Lobby.CanStart());
    Lobby.Connect(1);
    Lobby.Connect(2);
    TestEqual(TEXT("Two seats"), Lobby.Players.Num(), 2);
    TestFalse(TEXT("Cannot mark ready before loading"), Act(1, A::Ready));
    TestFalse(TEXT("Guest cannot change arena"), Act(1, A::Arena));
    TestFalse(TEXT("Guest cannot change duration"), Act(1, A::Duration));
    TestFalse(TEXT("Guest cannot change boost"), Act(1, A::Boost));
    Act(0, A::Loaded);
    Act(1, A::Loaded);
    Act(0, A::Ready);
    Act(0, A::Unready);
    Act(1, A::Ready);
    TestFalse(TEXT("Unready cancels vote"), Lobby.CanStart());
    Act(0, A::Ready);
    TestTrue(TEXT("Both ready"), Lobby.CanStart());
    const uint32 Old = Lobby.Revision;
    Act(1, A::SwapTeams);
    TestTrue(TEXT("Swap resets both"), Lobby.Players[0].bOrange && !Lobby.Players[1].bOrange &&
        !Lobby.Players[0].bReady && !Lobby.Players[1].bReady);
    Act(1, A::Loaded);
    TestFalse(TEXT("Reject delayed vote"), Lobby.Apply(1, A::Ready, Old));
    TestFalse(TEXT("No blank names"), Lobby.Apply(0, A::Rename, Lobby.Revision, TEXT(" \n ")));
    TestEqual(TEXT("Sanitize names"), FPaddleLobby::CleanName(TEXT(" Sam\n!  ")), FString(TEXT("Sam")));
    Act(0, A::Duration);
    Act(0, A::Boost);
    Act(0, A::Arena);
    Lobby.DisconnectGuest();
    Lobby.Connect(1);
    TestTrue(TEXT("Replacement inherits open side and settings"), !Lobby.Players[1].bOrange &&
        Lobby.Minutes == 10 && Lobby.bUnlimited && Lobby.Arena == 1 && !Lobby.CanStart());
    return true;
}
#endif

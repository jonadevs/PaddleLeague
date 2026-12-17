#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleLobby.h"
#include "PaddleStyle.h"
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
    TestTrue(TEXT("Standard is the default"), Lobby.Map == EPaddleMap::Standard);
    TestFalse(TEXT("Guest cannot change map"), Act(1, A::Map));
    TestFalse(TEXT("Guest cannot change duration"), Act(1, A::Duration));
    TestFalse(TEXT("Guest cannot change boost"), Act(1, A::Boost));
    Act(0, A::Loaded);
    Act(1, A::Loaded);
    Lobby.bResuming = true;
    TestFalse(TEXT("Host cannot change score context"), Act(0, A::Duration) || Act(0, A::Map) ||
        Act(0, A::Boost) || Act(0, A::Arena));
    TestFalse(TEXT("Resume keeps sides"), Act(0, A::SwapTeams) || Act(1, A::SwapTeams));
    TestTrue(TEXT("Both can ready on resume"), Act(0, A::Ready) && Act(1, A::Ready) && Lobby.CanStart());
    Act(1, A::Unready);
    Lobby.bResuming = false;
    Act(0, A::Ready);
    Act(0, A::Unready);
    Act(1, A::Ready);
    TestFalse(TEXT("Unready cancels vote"), Lobby.CanStart());
    Act(0, A::Ready);
    TestTrue(TEXT("Both ready"), Lobby.CanStart());
    const uint32 Standard = Lobby.Revision;
    TestTrue(TEXT("Host selects Raised Goals"), Act(0, A::Map) && Lobby.Map == EPaddleMap::RaisedGoals);
    TestTrue(TEXT("New map requires both drivers to load and vote again"),
        !Lobby.CanStart() && !Lobby.Players[0].bReady && !Lobby.Players[1].bReady &&
        !Lobby.Players[0].bLoaded && !Lobby.Players[1].bLoaded && !Act(0, A::Ready));
    TestFalse(TEXT("Old map load cannot unlock ready"), Lobby.Apply(1, A::Loaded, Standard));
    TestTrue(TEXT("Host selects Reshuffle"), Act(0, A::Map) && Lobby.Map == EPaddleMap::Reshuffle);
    TestTrue(TEXT("Host can return to Standard"), Act(0, A::Map) && Lobby.Map == EPaddleMap::Standard);
    Act(0, A::Map);
    Act(0, A::Loaded);
    Act(1, A::Loaded);
    Act(0, A::Ready);
    Act(1, A::Ready);
    TestTrue(TEXT("Both ready on Raised Goals"), Lobby.CanStart());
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
        Lobby.Minutes == 10 && Lobby.bUnlimited && Lobby.Arena == 1 && Lobby.Map == EPaddleMap::RaisedGoals && !Lobby.CanStart());
    Act(0, A::Arena);
    TestTrue(TEXT("Host can select Breakwater without changing layout"), Act(0, A::Arena)
        && Lobby.Arena == static_cast<uint8>(EPaddleVisualStyle::Breakwater) && Lobby.Map == EPaddleMap::RaisedGoals);
    TestTrue(TEXT("Arena wraps to Stadium"), Act(0, A::Arena)
        && Lobby.Arena == static_cast<uint8>(EPaddleVisualStyle::Stadium));
    return true;
}
#endif

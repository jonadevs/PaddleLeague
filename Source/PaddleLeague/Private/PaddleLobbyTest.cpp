#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleLobby.h"
#include "PaddleStyle.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleOptionsTest, "PaddleLeague.Online.LobbyOptions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleOptionsTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    for (const A Action : {A::Format, A::Arena, A::Map, A::Duration, A::Boost, A::Replays, A::Difficulty,
        A::SeriesLength, A::Rotation, A::BreakTime, A::TeamRotation, A::WarmUp})
    {
        FPaddleLobby Lobby;
        Lobby.Connect(0);
        Lobby.Connect(1);
        if (Action == A::Rotation || Action == A::BreakTime) Lobby.BestOf = 3;
        const uint32 Seen = Lobby.Revision;
        Lobby.Apply(1, A::Loaded, Seen);
        Lobby.Apply(1, A::Ready, Seen);
        const int32 Count = Lobby.OptionCount(Action);
        const int32 Current = Lobby.CurrentOption(Action);
        const int32 Target = Count - 1;
        TestFalse(TEXT("Reject a guest selection"), Lobby.Apply(1, Action, Seen, {}, Target));
        TestFalse(TEXT("Reject stale selection"), Lobby.Apply(0, Action, Seen-1, {}, Target));
        TestFalse(TEXT("Reject missing option"), Lobby.Apply(0, Action, Seen));
        TestFalse(TEXT("Reject past end"), Lobby.Apply(0, Action, Seen, {}, Count));
        TestFalse(TEXT("Reselect is a no-op"), Lobby.Apply(0, Action, Seen, {}, Current));
        TestTrue(TEXT("Preserve vote and court"), Lobby.Revision == Seen && Lobby.Players[1].bReady &&
            Lobby.Players[1].bLoaded && Lobby.CurrentOption(Action) == Current);
        TestTrue(TEXT("Select last directly"), Lobby.Apply(0, Action, Seen, {}, Target) &&
            Lobby.Revision == Seen+1 && Lobby.CurrentOption(Action) == Target && !Lobby.Players[1].bReady);
        for (int32 I = 0; I < Count; ++I)
        {
            const FString Label = Lobby.OptionLabel(Action,I);
            TestFalse(TEXT("Every option has a label"), Label.IsEmpty());
            if (Action == A::Arena || Action == A::Map)
            {
                const FString Path = FPaths::ProjectContentDir()/TEXT("PaddleLeague/LobbyPreviews")/
                    (Label.Replace(TEXT(" "), TEXT("")) + TEXT(".png"));
                TestTrue(*Path, IFileManager::Get().FileSize(*Path) > 1024);
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRemoveTest, "PaddleLeague.Online.LobbyRemoval",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleRemoveTest::RunTest(const FString& Parameters)
{
    FPaddleLobby Lobby;
    Lobby.bDoubles = true;
    for (int32 I = 0; I < 4; ++I) Lobby.Connect(I);
    const uint32 Seen = Lobby.Revision;
    TestFalse(TEXT("Protect host"), Lobby.CanRemove(0, Seen));
    TestFalse(TEXT("Outside roster"), Lobby.CanRemove(4, Seen));
    TestTrue(TEXT("Last guest"), Lobby.CanRemove(3, Seen));
    Lobby.bResuming = true;
    TestFalse(TEXT("Protect paused match"), Lobby.CanRemove(1, Seen));
    Lobby.bResuming = false;
    Lobby.DisconnectGuest(1);
    TestFalse(TEXT("Vacant seat"), Lobby.CanRemove(1, Lobby.Revision));
    Lobby.Connect(1);
    TestFalse(TEXT("Confirmation cannot remove a replacement"), Lobby.CanRemove(1, Seen));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleLobbyTest, "PaddleLeague.Online.Lobby",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleLobbyTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    auto Act = [&](int32 I, A Action, int32 Option = INDEX_NONE){ return Lobby.Apply(I, Action, Lobby.Revision, {}, Option); };
    Act(0, A::Loaded);
    Act(0, A::Ready);
    TestFalse(TEXT("No solo kickoff"), Lobby.CanStart());
    Lobby.Connect(1);
    Lobby.Connect(2);
    TestEqual(TEXT("Two seats"), Lobby.Players.Num(), 2);
    TestFalse(TEXT("Cannot mark ready before loading"), Act(1, A::Ready));
    TestFalse(TEXT("Guest cannot change arena"), Act(1, A::Arena, 1));
    TestTrue(TEXT("Standard is the default"), Lobby.Map == EPaddleMap::Standard);
    TestFalse(TEXT("Guest cannot change map"), Act(1, A::Map, 1));
    TestFalse(TEXT("Guest cannot change duration"), Act(1, A::Duration, 2));
    TestFalse(TEXT("Guest cannot change boost"), Act(1, A::Boost, 1));
    Act(0, A::Loaded);
    Act(1, A::Loaded);
    Lobby.bResuming = true;
    TestFalse(TEXT("Host cannot change score context"), Act(0, A::Duration, 2) || Act(0, A::Map, 1) ||
        Act(0, A::Boost, 1) || Act(0, A::Arena, 1) || Act(0, A::Replays, 1));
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
    TestTrue(TEXT("Browsing withdraws only the chooser's ready vote"),
        Act(1, A::BrowseCar) && !Lobby.CanStart() && Lobby.Players[0].bReady &&
        Lobby.Players[1].bChoosingCar && !Act(1, A::Ready));
    TestTrue(TEXT("Equipping restores lobby access without readying up"),
        Lobby.Apply(1, A::EquipCar, Lobby.Revision, TEXT("Shift01")) &&
        Lobby.Players[1].CarModel == TEXT("Shift01") && !Lobby.Players[1].bChoosingCar &&
        !Lobby.CanStart() && Act(1, A::Ready) && Lobby.CanStart());
    TestTrue(TEXT("Unsupported models use a normal car"), Act(1, A::BrowseCar) &&
        Lobby.Apply(1, A::EquipCar, Lobby.Revision, TEXT("Bike")) && Lobby.Players[1].CarModel == TEXT("Kestrel"));
    const uint32 Standard = Lobby.Revision;
    TestTrue(TEXT("Host selects Raised Goals"), Act(0, A::Map, int32(EPaddleMap::RaisedGoals)) && Lobby.Map == EPaddleMap::RaisedGoals);
    TestTrue(TEXT("New map requires both drivers to load and vote again"),
        !Lobby.CanStart() && !Lobby.Players[0].bReady && !Lobby.Players[1].bReady &&
        !Lobby.Players[0].bLoaded && !Lobby.Players[1].bLoaded && !Act(0, A::Ready));
    TestFalse(TEXT("Old map load cannot unlock ready"), Lobby.Apply(1, A::Loaded, Standard));
    TestTrue(TEXT("Host selects Reshuffle"), Act(0, A::Map, int32(EPaddleMap::Reshuffle)) && Lobby.Map == EPaddleMap::Reshuffle);
    TestTrue(TEXT("Host selects Split Goals"), Act(0, A::Map, int32(EPaddleMap::SplitGoals)) && Lobby.Map == EPaddleMap::SplitGoals);
    TestTrue(TEXT("Host can return to Standard"), Act(0, A::Map, int32(EPaddleMap::Standard)) && Lobby.Map == EPaddleMap::Standard);
    Act(0, A::Map, 1);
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
    Act(0, A::Duration, 2);
    Act(0, A::Boost, 1);
    Act(0, A::Arena, 1);
    Lobby.DisconnectGuest();
    Lobby.Connect(1);
    TestTrue(TEXT("Replacement inherits open side and settings"), !Lobby.Players[1].bOrange &&
        Lobby.Minutes == 10 && Lobby.bUnlimited && Lobby.Arena == 1 && Lobby.Map == EPaddleMap::RaisedGoals && !Lobby.CanStart());
    TestTrue(TEXT("A replacement brings their own model and late load cannot replace it"),
        Lobby.Apply(1, A::Loaded, Lobby.Revision, TEXT("Shift01")) &&
        Lobby.Apply(1, A::Loaded, Lobby.Revision, TEXT("Kestrel")) && Lobby.Players[1].CarModel == TEXT("Shift01"));
    TestTrue(TEXT("Simultaneous browsing does not cross seats"),
        Act(0, A::BrowseCar) && Act(1, A::BrowseCar) &&
        Lobby.Apply(0, A::EquipCar, Lobby.Revision, TEXT("ModernRally")) && Lobby.Players[1].bChoosingCar &&
        Lobby.Apply(1, A::EquipCar, Lobby.Revision, TEXT("Shift01")) &&
        Lobby.Players[0].CarModel == TEXT("ModernRally") && Lobby.Players[1].CarModel == TEXT("Shift01"));
    TestTrue(TEXT("Host can select Breakwater without changing layout"), Act(0, A::Arena, int32(EPaddleVisualStyle::Breakwater))
        && Lobby.Arena == static_cast<uint8>(EPaddleVisualStyle::Breakwater) && Lobby.Map == EPaddleMap::RaisedGoals);
    for (uint8 Venue = uint8(EPaddleVisualStyle::Cove); Venue < uint8(EPaddleVisualStyle::Count); ++Venue)
        TestTrue(TEXT("Venue changes keep the selected map"), Act(0, A::Arena, Venue)
            && Lobby.Arena == Venue && Lobby.Map == EPaddleMap::RaisedGoals);
    TestTrue(TEXT("Host returns to Stadium"), Act(0, A::Arena, 0)
        && Lobby.Arena == static_cast<uint8>(EPaddleVisualStyle::Stadium));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleDoublesTest, "PaddleLeague.Online.Doubles",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleDoublesTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    Lobby.Connect(1);
    auto Act = [&](int32 I, A Action, int32 Option = INDEX_NONE){ return Lobby.Apply(I, Action, Lobby.Revision, {}, Option); };
    TestFalse(TEXT("Only host opens extras"), Act(1, A::Format, 1));
    TestTrue(TEXT("Host opens extras"), Act(0, A::Format, 1) && Lobby.Capacity() == 4);
    Lobby.Connect(2);
    TestFalse(TEXT("No shrinking an occupied room"), Act(0, A::Format, 0));
    Lobby.Connect(3);
    Lobby.Connect(4);
    TestEqual(TEXT("Only four seats"), Lobby.Count(), 4);
    for (int32 I = 0; I < 4; ++I)
    {
        TestTrue(TEXT("Automatic pairing"), Lobby.Players[I].bOrange == (I % 2 != 0));
        TestFalse(TEXT("Missing ready vote"), Lobby.CanStart());
        TestTrue(TEXT("Ready after load"), Act(I, A::Loaded) && Act(I, A::Ready));
    }
    TestTrue(TEXT("Full match"), Lobby.CanStart());
    const uint32 Revision = Lobby.Revision;
    TestTrue(TEXT("Last guest trades with host"), Act(3, A::SwapTeams) && Lobby.Players[0].bOrange &&
        Lobby.Players[1].bOrange && !Lobby.Players[2].bOrange && !Lobby.Players[3].bOrange);
    TestFalse(TEXT("No stale votes"), Lobby.CanStart() || Lobby.Apply(2, A::Loaded, Revision));
    Lobby.DisconnectGuest(1);
    TestTrue(TEXT("Vacancy keeps other seats"), !Lobby.Occupied(1) && Lobby.Count() == 3 &&
        Lobby.Players[3].Name == TEXT("Player 4") && !Act(1, A::Loaded));
    Lobby.Connect(1);
    TestTrue(TEXT("Replacement balances teams"), Lobby.Players[1].bOrange);
    Lobby.bResuming = true;
    TestFalse(TEXT("No rule changes on resume"), Act(0, A::Format, 0) || Act(3, A::SwapTeams));
    Lobby.bResuming = false;
    Lobby.DisconnectGuest(3);
    Lobby.DisconnectGuest(2);
    TestTrue(TEXT("Return to 1v1"), Act(0, A::Format, 0) && Lobby.Capacity() == 2 &&
        Lobby.Players[0].bOrange != Lobby.Players[1].bOrange);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFlexibleTeamsTest, "PaddleLeague.Online.FlexibleTeams",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleFlexibleTeamsTest::RunTest(const FString& Parameters)
{
    using A = EPaddleLobbyAction;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    const auto Act = [&](int32 I, A Action, int32 Option = INDEX_NONE)
    {
        return Lobby.Apply(I, Action, Lobby.Revision, {}, Option);
    };
    const auto Ready = [&](int32 I) { return Act(I, A::Loaded) && Act(I, A::Ready); };
    TestTrue(TEXT("Solo duel"), !Act(0, A::AddBot, 0) && Act(0, A::AddBot, 1) &&
        Ready(0) && Lobby.CanStart() && Lobby.HumanMask() == 1);
    TestFalse(TEXT("Bot cannot change teams or ready"), Act(1, A::SwapTeams) || Act(1, A::Ready));
    TestTrue(TEXT("Solo doubles"), Act(0, A::Format, 1) && Act(0, A::AddBot, 0) && Act(0, A::AddBot, 1) &&
        Ready(0) && Lobby.CanStart() && Lobby.Humans() == 1 && Lobby.Count() == 4);
    TestFalse(TEXT("No overfill"), Act(0, A::AddBot, 0) || Act(0, A::AddBot, 1));
    TestTrue(TEXT("Host replaces a bot"), Act(0, A::RemoveBot, 2) && !Lobby.CanStart());
    const uint32 Stale = Lobby.Revision;
    Lobby.Connect(2);
    TestTrue(TEXT("Two friends co-op"), Lobby.HumanMask() == 5 && !Lobby.Players[2].bOrange &&
        Ready(2) && Ready(0) && Lobby.CanStart());
    TestFalse(TEXT("No human removal or stale changes"), Act(0, A::RemoveBot, 2) ||
        Lobby.Apply(0,A::RemoveBot,Stale,{},3) || Act(2,A::RemoveBot,3));
    TestTrue(TEXT("Level change clears humans only"), Act(0,A::Difficulty,3) &&
        !Lobby.Players[2].bReady && Lobby.Players[3].bReady && !Lobby.CanStart());
    Lobby.bResuming = true;
    TestFalse(TEXT("No bot edits on reconnect"), Act(0,A::RemoveBot,3) || Act(0,A::Difficulty,1));
    Lobby.bResuming = false;
    TestTrue(TEXT("One bot plus three players"), Act(0,A::RemoveBot,3));
    Lobby.Connect(3);
    TestTrue(TEXT("Three human votes"), Ready(0) && Ready(2) && Ready(3) && Lobby.CanStart() &&
        Lobby.HumanMask() == 13 && !Act(0,A::Format,2));
    Lobby.DisconnectGuest(3);
    TestFalse(TEXT("Guests cannot add bots"), Act(2,A::AddBot,1));
    TestTrue(TEXT("Switch to three seats"), Act(0,A::Format,2) && Lobby.Capacity() == 3 &&
        Act(0,A::RemoveBot,1));
    Lobby.Connect(1);
    TestTrue(TEXT("Human 1v2"), Ready(0) && Ready(1) && Ready(2) && Lobby.CanStart() &&
        Lobby.TeamSize(false) == 2 && Lobby.TeamSize(true) == 1 && Lobby.HumanMask() == 7);
    TestTrue(TEXT("Change solo driver"), Act(0,A::SwapTeams) && !Lobby.CanStart() &&
        Lobby.TeamSize(true) == 2 && Ready(0) && Ready(1) && Ready(2) && Lobby.CanStart());
    return true;
}
#endif

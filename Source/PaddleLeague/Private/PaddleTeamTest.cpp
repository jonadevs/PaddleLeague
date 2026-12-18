#if WITH_DEV_AUTOMATION_TESTS
#include "PaddleTeam.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleTeamTest, "PaddleLeague.Online.TeamAwareness",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleTeamTest::RunTest(const FString& Parameters)
{
    using namespace PaddleTeam;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    Lobby.Connect(1);
    TestEqual(TEXT("Singles have no partner"), Partner(Lobby,0), INDEX_NONE);
    Lobby.bDoubles = Lobby.bUneven = true;
    Lobby.Connect(2);
    TestEqual(TEXT("Solo side stays clear"), Partner(Lobby,1), INDEX_NONE);
    TestEqual(TEXT("Two-driver side"), Partner(Lobby,2), 0);
    Lobby.Players[2].bBot = true;
    TestEqual(TEXT("Bot teammate"), Partner(Lobby,0), 2);
    Lobby.bUneven = false;
    Lobby.Connect(3);
    Lobby.Apply(0,EPaddleLobbyAction::SwapTeams,Lobby.Revision);
    TestEqual(TEXT("Swapping changes partner"), Partner(Lobby,0), 3);
    TestEqual(TEXT("New bot teammate"), Partner(Lobby,1), 2);
    Lobby.DisconnectGuest(3);
    TestEqual(TEXT("No stale target"), Partner(Lobby,0), INDEX_NONE);
    TestEqual(TEXT("No local seat"), Partner(Lobby,INDEX_NONE), INDEX_NONE);
    TestTrue(TEXT("Left takes an equal kickoff"), FirstGoes({-2560,-2048},{-2560,2048}));
    TestFalse(TEXT("Right covers when tied"), FirstGoes({-3840,256},{-3840,-256}));
    TestFalse(TEXT("Centre covers a closer diagonal"), FirstGoes({-4608,0},{-2560,2048}));
    TestTrue(TEXT("Behind points down"), Bearing({-200,0,0},FRotator::ZeroRotator).Equals({0,1},.001f));
    TestTrue(TEXT("Screen right"), Bearing({0,300,0},FRotator::ZeroRotator).Equals({1,0},.001f));
    TestTrue(TEXT("Rear view reverses sides"), Bearing({0,300,0},FRotator(0,180,0)).Equals({-1,0},.001f));
    TestTrue(TEXT("Camera swivel"), Bearing({250,0,0},FRotator(0,90,0)).Equals({-1,0},.001f));
    return true;
}
#endif

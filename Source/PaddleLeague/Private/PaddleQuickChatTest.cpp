#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleQuickChat.h"
#include "PaddleLobby.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleQuickChatTest, "PaddleLeague.Online.QuickChat",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleQuickChatTest::RunTest(const FString& Parameters)
{
    using namespace PaddleChat;
    FPaddleLobby Lobby;
    Lobby.Connect(0);
    Lobby.Connect(1);
    TestEqual(TEXT("No team messages in singles"),int32(Recipients(Lobby,0,0)),0);
    TestEqual(TEXT("Global message in singles"),int32(Recipients(Lobby,1,7)),3);
    Lobby.bDoubles = true;
    Lobby.Connect(2);
    Lobby.Connect(3);
    for (int32 I=0; I<4; ++I) Lobby.Players[I].bOrange = I == 0 || I == 3;
    TestEqual(TEXT("Team after side swap"),int32(Recipients(Lobby,3,1)),9);
    TestEqual(TEXT("Opponent host excluded"),int32(Recipients(Lobby,1,2)),6);
    TestEqual(TEXT("Global message reaches every driver"),int32(Recipients(Lobby,3,11)),15);
    TestEqual(TEXT("Local options never broadcast"),int32(Recipients(Lobby,0,12)),0);
    for (int32 Choice = 0; Choice < Choices; ++Choice)
    {
        const int32 Id = Tactics * Choices + Choice;
        TestNotNull(TEXT("Tactics preset"), Phrase(Id));
        TestEqual(TEXT("Only the other human teammate and sender"), int32(Recipients(Lobby,1,Id)),6);
        TestEqual(TEXT("Mute actions stay local"), int32(Recipients(Lobby,1,Mute*Choices+Choice)),0);
    }
    TestEqual(TEXT("Pass request"), FString(Phrase(Tactics*Choices)),FString(TEXT("Pass here!")));
    Lobby.Players[2].bBot = true;
    TestEqual(TEXT("Bot never receives a call"),int32(Recipients(Lobby,1,Tactics*Choices)),2);
    Lobby.Players[2].bBot = false;
    TestEqual(TEXT("Invalid preset"),int32(Recipients(Lobby,3,255)),0);
    TestEqual(TEXT("Invalid sender"),int32(Recipients(Lobby,4,5)),0);
    Lobby.DisconnectGuest(2);
    TestEqual(TEXT("Vacant seat excluded"),int32(Recipients(Lobby,0,4)),11);
    TestEqual(TEXT("Vacant seat cannot send"),int32(Recipients(Lobby,2,4)),0);

    FLimit Limit;
    TestTrue(TEXT("First call"),Limit.Accept(0.));
    TestFalse(TEXT("No rapid repeat"),Limit.Accept(.1));
    TestTrue(TEXT("Second call"),Limit.Accept(.5));
    TestTrue(TEXT("Third call"),Limit.Accept(1.));
    TestFalse(TEXT("Burst limit"),Limit.Accept(3.9));
    TestTrue(TEXT("Oldest call expires"),Limit.Accept(4.));
    TestFalse(TEXT("Rolling window"),Limit.Accept(4.45));

    FChat Chat;
    Chat.Group = Mute;
    Chat.PickUntil = 3.;
    TestTrue(TEXT("Menu active"),Chat.Open(2.,false));
    TestFalse(TEXT("Timeout"),Chat.Open(3.,false));
    TestFalse(TEXT("Do not carry a selection into results"),Chat.Open(2.,true));
    TestEqual(TEXT("Skip self and empty seat"),Chat.Target(Lobby,1,1),3);
    Chat.Receive(3,1,4,0.);
    Chat.ToggleMute(Lobby,1,1,.5);
    Chat.Receive(3,1,5,1.);
    TestTrue(TEXT("Mute removes existing and future lines"),Chat.Lines.IsEmpty());
    Chat.Receive(0,1,6,1.);
    TestEqual(TEXT("Others still visible"),Chat.Lines.Num(),1);
    Chat.ToggleMute(Lobby,1,3,1.);
    Chat.Receive(0,1,6,1.);
    TestTrue(TEXT("Mute all"),Chat.Lines.IsEmpty());
    Chat.ToggleMute(Lobby,1,3,2.);
    Chat.Receive(3,1,6,2.);
    TestTrue(TEXT("Individual mute survives global toggle"),Chat.Lines.IsEmpty());
    Chat.ToggleMute(Lobby,1,1,3.);
    for (int32 I=0; I<4; ++I) Chat.Receive(3,1,I+4,3.+I);
    TestEqual(TEXT("Feed bounded"),Chat.Lines.Num(),3);
    if (Chat.Lines.Num() == 3)
    {
        TestEqual(TEXT("Retain newest three"),Chat.Lines[0].Id,5);
        TestEqual(TEXT("Last line timeout"),Chat.Lines[2].Until,6.+DisplaySeconds);
    }
    Chat.ToggleMute(Lobby,1,1,7.);
    Chat.LeaveMatch();
    TestTrue(TEXT("Lobby clears messages and seat mutes"),Chat.Lines.IsEmpty() && !Chat.MutedSeats);
    return true;
}

#endif

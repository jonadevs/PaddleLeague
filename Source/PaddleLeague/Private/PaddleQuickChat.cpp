#include "PaddleQuickChat.h"

#include "Engine/World.h"
#include "InputKeyEventArgs.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"

namespace PaddleChat
{
    FKey Direction(int32 Index)
    {
        static const FKey Directions[] = { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Right,
            EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left };
        return Directions[Index];
    }

    const TCHAR* Phrase(int32 Id)
    {
        static const TCHAR* Phrases[] = {
            TEXT("I got it!"), TEXT("Take the shot!"), TEXT("Defending!"), TEXT("Need boost!"),
            TEXT("Nice shot!"), TEXT("Great pass!"), TEXT("What a save!"), TEXT("GG!"),
            TEXT("Thanks!"), TEXT("Sorry!"), TEXT("No problem!"), TEXT("Well played!"),
            nullptr, nullptr, nullptr, nullptr, // Mute stays local.
            TEXT("Pass here!"), TEXT("Centering!"), TEXT("Rotating back!"), TEXT("Leaving boost!")
        };
        static_assert(UE_ARRAY_COUNT(Phrases) == (Tactics + 1) * Choices);
        return Id >= 0 && Id < UE_ARRAY_COUNT(Phrases) ? Phrases[Id] : nullptr;
    }

    uint8 Recipients(const FPaddleLobby& Lobby, int32 Sender, int32 Id)
    {
        if (!Phrase(Id) || !Lobby.Human(Sender) || Sender >= Lobby.Capacity()) return 0;
        const bool bPrivate = TeamOnly(Id / Choices);
        if (bPrivate && !Lobby.bDoubles) return 0;
        uint8 Mask = 0;
        for (int32 I=0; I<Lobby.Capacity(); ++I)
            if (Lobby.Human(I) && (!bPrivate || Lobby.Players[I].bOrange == Lobby.Players[Sender].bOrange))
                Mask |= 1 << I;
        return Mask;
    }

    bool FLimit::Accept(double Now)
    {
        // At most three messages in a rolling four seconds, with a minimum gap.
        if (Now - Times[0] < 4. || Now - Times[2] < .4) return false;
        Times[0] = Times[1];
        Times[1] = Times[2];
        Times[2] = Now;
        return true;
    }

    void FChat::Notify(FString Text, double Now)
    {
        Notice = MoveTemp(Text);
        NoticeUntil = Now + 2.;
    }

    void FChat::Receive(int32 Seat, int32 Local, int32 Id, double Now)
    {
        if (Seat < 0 || Seat >= 4 || !Phrase(Id)) return;
        if (Seat != Local && (MuteAll || (MutedSeats & (1 << Seat)))) return;
        if (Lines.Num() == 3) Lines.RemoveAt(0);
        Lines.Add({Seat,Id,Now + DisplaySeconds});
    }

    int32 FChat::Target(const FPaddleLobby& Lobby, int32 Local, int32 Choice) const
    {
        if (Choice == Choices - 1) return INDEX_NONE;
        for (int32 I=0; I<Lobby.Capacity(); ++I)
            if (I != Local && Lobby.Human(I) && Choice-- == 0) return I;
        return INDEX_NONE;
    }

    FString FChat::Option(const FPaddleLobby& Lobby, int32 Local, int32 Choice) const
    {
        if (Group != Mute)
        {
            const TCHAR* Text = Phrase(Group * Choices + Choice);
            return Text ? Text : TEXT("");
        }
        if (Choice == Choices - 1) return MuteAll ? TEXT("Turn chat back on") : TEXT("Mute all players");
        const int32 Seat = Target(Lobby,Local,Choice);
        if (Seat == INDEX_NONE || MuteAll) return {};
        return FString(MutedSeats & (1 << Seat) ? TEXT("Unmute ") : TEXT("Mute ")) + Lobby.Players[Seat].Name;
    }

    void FChat::ToggleMute(const FPaddleLobby& Lobby, int32 Local, int32 Choice, double Now)
    {
        if (Choice == Choices - 1)
        {
            MuteAll = !MuteAll;
            Notify(MuteAll ? TEXT("All incoming chat muted") : TEXT("Chat back on"),Now);
        }
        else
        {
            const int32 Seat = Target(Lobby,Local,Choice);
            if (Seat == INDEX_NONE || MuteAll) return;
            MutedSeats ^= 1 << Seat;
            Notify(Lobby.Players[Seat].Name + (MutedSeats & (1 << Seat) ? TEXT(" muted") : TEXT(" unmuted")),Now);
        }
        Lines.RemoveAll([&](const FLine& Line) {
            return Line.Seat != Local && (MuteAll || (MutedSeats & (1 << Line.Seat)));
        });
    }

    void FChat::LeaveMatch()
    {
        Group = INDEX_NONE;
        Lines.Reset();
        MutedSeats = 0; // A new driver may take the seat. Keep the room-wide preference.
        NoticeUntil = 0.;
    }
}

bool APaddlePlayerController::QuickChatInput(const FInputKeyEventArgs& Args)
{
    using namespace PaddleChat;
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (!State || State->Score.Phase == EDuelPhase::Training) return false;
    const int32 Local = State->LocalSeat();
    if (!State->Lobby.Human(Local) || State->Lobby.Humans() < 2) return false;
    const double Now = FPlatformTime::Seconds();
    const bool Finished = State->Score.Phase == EDuelPhase::Finished;
    const bool Open = Chat.Open(Now,Finished);
    const FKey Key = Args.Key;
    if (Open && (Key == EKeys::Escape || (Key == EKeys::Gamepad_FaceButton_Right && !IsBoundToControl(Key))))
    {
        Chat.Group = INDEX_NONE;
        return true;
    }
    static const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
    int32 Choice = INDEX_NONE;
    for (int32 I=0; I<Choices; ++I)
        if (Key == Numbers[I] || Key == Direction(I)) Choice = I;
    if (!Open && !Finished && (Key == EKeys::Five || Key == EKeys::Gamepad_FaceButton_Right))
        Choice = Tactics;
    if (Choice == INDEX_NONE || (!Finished && IsBoundToControl(Key))) return false;
    if (!Open)
    {
        // Leave vertical results navigation available until a group opens.
        if (Finished && Key.IsGamepadKey() && (Choice == 0 || Choice == 2)) return false;
        if (TeamOnly(Choice) && !(Recipients(State->Lobby, Local, 0) & ~(1 << Local)))
        {
            Chat.Notify(TEXT("No human teammate for team chat"),Now);
            return true;
        }
        Chat.Group = Choice;
        Chat.Pad = Key.IsGamepadKey();
        Chat.Finished = Finished;
        Chat.PickUntil = Now + PickSeconds;
        Chat.NoticeUntil = 0.;
        return true;
    }
    const int32 Group = Chat.Group;
    Chat.Group = INDEX_NONE;
    if (Group == Mute) Chat.ToggleMute(State->Lobby,Local,Choice,Now);
    else if (!Chat.LocalLimit.Accept(Now)) Chat.Notify(TEXT("Quick chat cooldown"),Now);
    else ServerQuickChat(Group * Choices + Choice,State->Lobby.Revision);
    return true;
}

void APaddlePlayerController::ServerQuickChat_Implementation(uint8 Id, uint32 Revision)
{
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
        if (HostChatLimit.Accept(FPlatformTime::Seconds())) Game->SendQuickChat(this,Id,Revision);
}

void APaddleGameMode::SendQuickChat(APlayerController* Sender, uint8 Id, uint32 Revision)
{
    const auto* State = GetGameState<APaddleLanState>();
    if (!State || !IsDuel() || State->Lobby.Revision != Revision) return;
    const int32 From = SeatFor(Sender);
    if (From == INDEX_NONE || !Sender->GetPawn() || Sender->GetPawn() != Drivers[From].Get()) return;
    // Never multicast team messages. An opposing listen host can run the
    // simulation without receiving an opponent's team call on its HUD.
    const uint8 Mask = PaddleChat::Recipients(State->Lobby,From,Id);
    for (int32 I=0; I<UE_ARRAY_COUNT(Controllers); ++I)
        if (Mask & (1 << I))
            if (auto* Target = Cast<APaddlePlayerController>(Controllers[I].Get()))
                Target->ClientQuickChat(From,Id,Revision);
}

void APaddlePlayerController::ClientQuickChat_Implementation(uint8 Seat, uint8 Id, uint32 Revision)
{
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (!State || State->Score.Phase == EDuelPhase::Training || State->Lobby.Revision != Revision) return;
    const int32 Local = State->LocalSeat();
    if (Local == INDEX_NONE) return;
    if (!(PaddleChat::Recipients(State->Lobby,Seat,Id) & (1 << Local)))
    {
#if WITH_DEV_AUTOMATION_TESTS
        UE_LOG(LogTemp, Error, TEXT("Unexpected Quick Chat recipient"));
#endif
        return;
    }
    Chat.Receive(Seat,Local,Id,FPlatformTime::Seconds());
}

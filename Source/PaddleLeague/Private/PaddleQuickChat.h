#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

struct FPaddleLobby;

// Only preset IDs cross the wire. The fourth group is entirely local.
namespace PaddleChat
{
    constexpr int32 Team = 0;
    constexpr int32 Praise = 1;
    constexpr int32 Reactions = 2;
    constexpr int32 Mute = 3;
    constexpr int32 Tactics = 4;
    constexpr int32 Choices = 4;
    inline bool TeamOnly(int32 Group) { return Group == Team || Group == Tactics; }
    constexpr double PickSeconds = 3.;
    constexpr double DisplaySeconds = 5.;
    const TCHAR* Phrase(int32 Id);
    FKey Direction(int32 Index);
    uint8 Recipients(const FPaddleLobby& Lobby, int32 Sender, int32 Id);

    struct FLimit
    {
        bool Accept(double Now);
    private:
        double Times[3] = {-10.,-10.,-10.};
    };

    struct FLine
    {
        int32 Seat;
        int32 Id;
        double Until;
    };

    struct FChat
    {
        TArray<FLine, TInlineAllocator<3>> Lines;
        FLimit LocalLimit;
        int32 Group = INDEX_NONE;
        double PickUntil = 0.;
        bool Pad = false;
        bool Finished = false;
        uint8 MutedSeats = 0;
        bool MuteAll = false;
        FString Notice;
        double NoticeUntil = 0.;

        bool Open(double Now, bool AtResults) const
        {
            return Group != INDEX_NONE && Now < PickUntil && Finished == AtResults;
        }
        void Notify(FString Text, double Now);
        void Receive(int32 Seat, int32 Local, int32 Id, double Now);
        int32 Target(const FPaddleLobby& Lobby, int32 Local, int32 Choice) const;
        FString Option(const FPaddleLobby& Lobby, int32 Local, int32 Choice) const;
        void ToggleMute(const FPaddleLobby& Lobby, int32 Local, int32 Choice, double Now);
        void LeaveMatch();
    };
}

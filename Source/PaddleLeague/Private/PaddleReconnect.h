#pragma once

#include "CoreMinimal.h"

// Host only. Use Unreal's transport address without its ephemeral port. For
// private games this is the EOS peer checked against the lobby in PreLogin.
// On a trusted LAN it is the guest's IP. Never accept a name or URL option.
struct FPaddleGuestSeat
{
    static constexpr int32 GraceSeconds = 60;
    FString Peer;
    FString Name;
    bool bOrange = false;
    double Until = 0;

    bool Waiting() const { return Until > 0; }
    int32 SecondsLeft(double Now) const { return FMath::CeilToInt32(FMath::Max(0., Until - Now)); }
    bool Allows(const FString& Address) const { return !Waiting() || (!Peer.IsEmpty() && Peer == Address); }

    void Arrive(const FString& Address)
    {
        Peer = Address;
        Until = 0;
    }

    bool Hold(const FString& Driver, double Now)
    {
        if (Peer.IsEmpty()) return false;
        Name = Driver;
        Until = Now + GraceSeconds;
        return true;
    }
};

// The endpoint is learned only after a guest successfully loads a court.
// Discard it on explicit leave. Never interpret a room code as a LAN address.
struct FPaddleReconnect
{
    FString PrivateCode;
    FString LanAddress;
    int32 Attempts = 0;
    double RetryAt = 0;
    static constexpr int32 MaxAttempts = 3;

    bool HasTarget() const { return !PrivateCode.IsEmpty() || !LanAddress.IsEmpty(); }

    bool Schedule(double Now)
    {
        if (!HasTarget() || Attempts >= MaxAttempts) return false;
        if (RetryAt == 0) RetryAt = Now + (2 << Attempts);
        return true;
    }

    bool BeginIfDue(double Now)
    {
        if (!RetryAt || Now < RetryAt) return false;
        RetryAt = 0;
        ++Attempts;
        return true;
    }

    static bool IsMismatch(ENetworkFailure::Type Error)
    {
        return Error == ENetworkFailure::OutdatedClient || Error == ENetworkFailure::OutdatedServer ||
            Error == ENetworkFailure::NetChecksumMismatch || Error == ENetworkFailure::NetGuidMismatch;
    }
};

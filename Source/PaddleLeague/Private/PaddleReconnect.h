#pragma once

#include "CoreMinimal.h"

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

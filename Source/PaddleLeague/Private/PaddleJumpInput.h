#pragma once

#include "CoreMinimal.h"

namespace PaddleJumpInput
{
    // Repeat the stick at press time with the cumulative count. A subsequent
    // steer or release may otherwise overwrite a dodge before host physics runs.
    inline uint32 Pack(double Pitch, double Yaw, double Roll)
    {
        auto Axis = [](double Value) { return uint32(127 + FMath::RoundToInt(FMath::Clamp(Value, -1., 1.) * 127)); };
        return (1u << 24) | Axis(Pitch) | (Axis(Yaw) << 8) | (Axis(Roll) << 16);
    }

    inline FVector Unpack(uint32 Press)
    {
        auto Axis = [](uint32 Value) { return FMath::Min(1., (int32(Value & 255) - 127) / 127.); };
        return FVector(Axis(Press), Axis(Press >> 8), Axis(Press >> 16));
    }

    // When two packets arrive together, launch now and consume the second
    // edge when the wheels clear the floor. Never queue arbitrary counter gaps.
    inline bool Consume(uint32 Presses, uint32& Used, bool bGrounded, bool bTakingOff)
    {
        if (Presses <= Used || (bGrounded && bTakingOff)) return false;
        Used = bGrounded && Presses - Used == 2 ? Presses - 1 : Presses;
        return true;
    }
}

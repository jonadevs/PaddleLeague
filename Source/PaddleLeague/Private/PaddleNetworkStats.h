#pragma once

#include "CoreMinimal.h"

class APaddleLanState;

struct FPaddleCorrections
{
    int32 Updates = 0;
    int32 Local = 0, Remote = 0, Ball = 0;
    double LocalPeak = 0, RemotePeak = 0, BallPeak = 0;
    double TurnPeak = 0;

    // At most one event per category per host update, even in doubles.
    void Record(double LocalCm, double RemoteCm, double BallCm, double LocalDegrees)
    {
        ++Updates;
        Local += LocalCm >= 1.;
        Remote += RemoteCm >= 1.;
        Ball += BallCm >= 1.;
        LocalPeak = FMath::Max(LocalPeak, LocalCm);
        RemotePeak = FMath::Max(RemotePeak, RemoteCm);
        BallPeak = FMath::Max(BallPeak, BallCm);
        TurnPeak = FMath::Max(TurnPeak, LocalDegrees);
    }
};

// One local trace per match or reconnect segment. No device, room, address
// or name data. Only the game thread formats rows and writes the file.
struct FPaddleNetworkStats
{
    FPaddleCorrections Pending, Last;
    void Tick(const APaddleLanState& State, double Seconds, bool bEnding = false);

private:
    FString File, Rows;
    double Elapsed = 0, Window = 0;
    int32 GapMs = 0;
};

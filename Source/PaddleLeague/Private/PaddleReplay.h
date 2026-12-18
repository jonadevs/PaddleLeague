#pragma once

#include "CoreMinimal.h"
#include "PaddleReplay.generated.h"

class APaddlePlayerController;
class APaddleCar;
class APaddleBall;
struct FMinimalViewInfo;

// Times are in 120 Hz match steps. The host chooses the playback interval once.
USTRUCT()
struct FPaddleReplayPlan
{
    GENERATED_BODY()

    UPROPERTY()
    uint32 EndStep = 0;
    UPROPERTY()
    int32 Length = 0;
    UPROPERTY()
    int32 SlowStart = 0;
    UPROPERTY()
    uint8 Votes = 0;

    static constexpr int32 MaxLength = 660;
    static constexpr int32 SlowSteps = 72;
    static constexpr int32 HoldSteps = 36;
    void Begin(uint32 End, int32 Available, int32 SinceTouch);
    int32 SlowLength() const { return FMath::Min(Length, SlowSteps); }
    int32 Duration() const { return Length + SlowLength() + HoldSteps; }
    double SourceStep(double Elapsed) const;
    bool Vote(int32 Seat, int32 Players);
};

// The buffer contains only visual poses. No replay sample is fed back to Chaos or prediction.
struct FPaddleReplay
{
    struct FSample
    {
        uint32 Step = 0;
        FTransform Ball;
        FTransform Cars[4];
        uint8 Visible = 0;
    };

    void Update(APaddlePlayerController& Player, float Delta);
    void Restore();
    bool Camera(FMinimalViewInfo& View) const;
    bool Active() const { return bShowing; }
    FVector Target() const { return BallPosition; }
    void Record(const FSample& Frame);
    FSample Sample(uint32 End, double Before) const;
    void Reset();

private:
    TArray<FSample> Frames;
    int32 Write = 0;
    bool bShowing = false;
    bool bSealed = false;
    FVector BallPosition = FVector::ZeroVector;
    FVector CameraPosition = FVector::ZeroVector;
    double Elapsed = 0.;
    TWeakObjectPtr<APaddleBall> BallActor;
    TWeakObjectPtr<APaddleCar> Drivers[4];
};

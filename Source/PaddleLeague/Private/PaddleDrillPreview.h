#pragma once

#include "CoreMinimal.h"
#include "PaddleChallenges.h"

// Choreography for the looping move diagrams in the Challenges menu. Units match the 436 x 151
// stage: x runs from the blue end to the orange end, y runs down and the floor surface is y = 132.
// The car is drawn 34 wide with its wheels 10.5 below its centre, and the ball has a radius of 9.
struct FPaddleDrillPose
{
    FVector2f Car = FVector2f::ZeroVector;
    float Angle = 0;          // Degrees, clockwise on screen. Positive tips the nose down.
    float Roll = 0;           // 0 upright, 1 rolled onto its roof with the wheels on top.
    FVector2f Ball = FVector2f::ZeroVector;
    bool Boost = false;
    bool FlipReady = true;    // Flip Reset shows when the car holds a flip.
    const TCHAR* Caption = TEXT("");
};

enum class EPaddleDrillMoment : uint8 { Touch, Bounce, Takeoff, Goal };

// A beat the diagram highlights: a contact flash, the direction the ball leaves in and an optional label.
struct FPaddleDrillMoment
{
    float Time;
    EPaddleDrillMoment Kind;
    FVector2f At;
    FVector2f Push = FVector2f::ZeroVector;
    const TCHAR* Label = TEXT("");
};

namespace PaddleDrillPreview
{
    constexpr float Floor = 132.f;
    constexpr float BallRadius = 9.f;
    constexpr float WheelDrop = 10.5f;
    // The move plays for Play seconds, holds, then fades before the loop restarts.
    constexpr double Loop = 4.4;
    constexpr double Play = 3.7;

    // Automation can freeze the loop at a phase from 0 to 1 for screenshots. Negative plays normally.
    inline float FrozenPhase = -1.f;

    // Phase from 0 to 1 and the opacity of the moving parts at this time.
    void Clock(double Seconds, float& Phase, float& Opacity);
    FPaddleDrillPose PoseAt(EPaddleDrill Id, float Phase);
    TConstArrayView<FPaddleDrillMoment> Moments(EPaddleDrill Id);
    // The path the ball would take without a save, drawn until the car intercepts it.
    TArray<FVector2f> Threat(EPaddleDrill Id);
    // The rideable surface: the floor, plus the curve and side wall in Wall Ride.
    TArray<FVector2f> Track(EPaddleDrill Id);
    // Vertical scale of the drawn car: 1 upright, negative once it has rolled onto its roof.
    float Squash(const FPaddleDrillPose& Pose);
    // Distance from a point to the drawn car, negative inside it.
    float CarDistance(const FPaddleDrillPose& Pose, FVector2f Point);
    // The lowest drawn point of the car.
    float CarBottom(const FPaddleDrillPose& Pose);
    FVector2f Rotate(FVector2f Offset, float Degrees);
}

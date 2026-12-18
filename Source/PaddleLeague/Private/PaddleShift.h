#pragma once

#include "CoreMinimal.h"

class APaddleCar;
class APaddlePlayerController;
class UCapsuleComponent;
class USceneComponent;
struct FPaddleCarSkinTarget;
struct FPaddleSkinAssets;
struct FMinimalViewInfo;

// The Garage builds the folded pose on a display actor without gameplay or physics.
struct FPaddleShiftRig
{
    void Build(FPaddleCarSkinTarget& Target, const FPaddleSkinAssets& Assets, bool bOrange);
    void Pose(double WheelAngle = 0, double SteerAngle = 0);
    double Progress = 0;
    double Stride = 0, Gait = 0, IdleTime = 0;
    double Run = 0, Height = 0, Landing = 0;
    double Skate = 0, WheelRoll = 0;

private:
    struct FSide
    {
        USceneComponent *Shoulder, *Arm, *Forearm, *Hand, *Thigh, *Shin, *Foot;
        USceneComponent *FrontWheel, *RearWheel;
    };
    FSide Sides[2]{};
    // Telescoping members join the moving panels throughout the fold.
    struct FLink
    {
        USceneComponent *From, *To, *Strut;
        double Width, Depth;
    };
    TArray<FLink> Links;
    USceneComponent *Hips = nullptr, *Chest = nullptr, *Glass = nullptr, *Roof = nullptr, *Head = nullptr;
};

// Components are owned by the actor.
// The style may rebuild the visuals mid-stride without resetting gameplay.
struct FPaddleShift : FPaddleShiftRig
{
    static constexpr float Radius = 43;
    explicit FPaddleShift(APaddleCar& Owner) : Car(Owner) {}
    enum class EForm { Driving, Unfolding, Walking, Folding };
    bool Active() const { return Form != EForm::Driving; }
    void Request();
    void Tick(float Delta, APaddlePlayerController& Player);
    void MatchTick(float Delta, APaddlePlayerController* Local);
    bool Kinematic() const { return Capsule != nullptr; }
    void Reset();
    double DistanceToBody(const FTransform& Pose, const FVector& Point, FVector& OutNormal) const;
    void Camera(FMinimalViewInfo& View, float Delta, float SwitchSeconds, bool bTracking);

    APaddleCar& Car;
    EForm Form = EForm::Driving;
    bool bBraking = false;
    bool bChord = false;
    double HintTime = 0;
    FString Hint;
    double OrbitYaw = 0, Pitch = -13;
    double Focus = 0;
    // Free Play uses a swept capsule. Match movement stays on the physics body.
    double SprintTime = 0, GripTime = 0, DetachTime = 0;
    bool bAirborne = false;
    bool bSliding = false;
    FVector Velocity = FVector::ZeroVector;

private:
    FVector MoveInput(float Delta, APaddlePlayerController& Player);
    void Walk(float Delta, APaddlePlayerController& Player);
    void MoveStep(double Dt, const FVector& Input, bool Sprint);
    void ResetMovement();
    bool HasRoom() const;
    void Block(const TCHAR* Reason);
    void TakeOver();
    void Release();
    UCapsuleComponent* Capsule = nullptr;
};

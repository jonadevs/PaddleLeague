#pragma once

#include "CoreMinimal.h"

class APaddleCar;
class APaddlePlayerController;
class UCapsuleComponent;
class USceneComponent;
struct FPaddleCarSkinTarget;
struct FMinimalViewInfo;

// Owned only by the local SHIFT-01 pawn. Components are owned by the actor.
// The style may rebuild the visuals mid-stride without resetting gameplay.
struct FPaddleShift
{
    explicit FPaddleShift(APaddleCar& Owner) : Car(Owner) {}
    enum class EForm { Driving, Unfolding, Walking, Folding };
    bool Active() const { return Form != EForm::Driving; }
    void Request();
    void Tick(float Delta, APaddlePlayerController& Player);
    void Reset();
    void Camera(FMinimalViewInfo& View) const;
    void Build(FPaddleCarSkinTarget& Target);
    void Pose();

    APaddleCar& Car;
    EForm Form = EForm::Driving;
    bool bBraking = false;
    bool bChord = false;
    double Progress = 0;
    double HintTime = 0;
    FString Hint;
    double OrbitYaw = 0, Pitch = -13;
    double Stride = 0, Gait = 0, IdleTime = 0;
    double Run = 0, Height = 0, VerticalSpeed = 0, Landing = 0;
    FVector Velocity = FVector::ZeroVector;

private:
    void Walk(float Delta, APaddlePlayerController& Player);
    bool HasRoom() const;
    void Block(const TCHAR* Reason);
    void TakeOver();
    void Release();
    UCapsuleComponent* Capsule = nullptr;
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

#pragma once

#include "CoreMinimal.h"

class AActor;
struct FPaddleShiftRig;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

// Car and ball skins (Planung/VisualStyles.md 1.6). A skin is only what is drawn. The car keeps its collision
// box, wheel hubs, effect pools (embers, trails, jump burst) and boost light; the ball keeps its sphere and its
// height marker meshes. A skin hangs visual-only parts under a root scene component (and the car's wheel hubs),
// so nothing it adds welds to the simulating body: mass, centre of mass and inertia never change.
// APaddleCar::ApplySkin and APaddleBall::ApplySkin replace the previous skin and can run at any time.

// The shapes and materials a skin builds from. The style that builds the skin holds them.
struct FPaddleSkinAssets
{
    UMaterialInterface* Surface = nullptr;
    UMaterialInterface* Glow = nullptr;
    UStaticMesh* Cube = nullptr;
    UStaticMesh* Cylinder = nullptr;
    UStaticMesh* Cone = nullptr;
    UStaticMesh* Sphere = nullptr;
    // Optional review materials for the imported match pieces only.
    UMaterialInterface* Cel = nullptr;
    UMaterialInterface* Ink = nullptr;
};

// What a car skin builds on, and what it hands back.
struct FPaddleCarSkinTarget
{
    AActor* Car = nullptr;
    FPaddleShiftRig* ShiftRig = nullptr;
    // At the chassis, unscaled. Body parts go here.
    USceneComponent* Root = nullptr;
    // Left rear, left front, right rear, right front, at the wheel centres. They spin and steer; tyres go here.
    TArray<USceneComponent*> Hubs;
    // Filled by the skin: the boost plumes, outer then core on the left, then on the right. Hidden; the car shows
    // and scales them with the boost (relative to Root, starting at the exhaust).
    TArray<UStaticMeshComponent*> Plumes;
};

// Visual coordinates before APaddleCar::VisualScale. Never used for suspension or collision.
struct FPaddleBodyBounds
{
    double FrontX = 0;
    double RearX = 0;
    double HalfWidth = 0;
    double RoofZ = 0;
};

struct FPaddleCarLayout
{
    double WheelBaseHalf = 78.0 * 90.5 / 126.0;
    double TrackHalf = 75.0 * 65.0 / 91.0;
    double ExhaustX = -89.5;
    double ExhaustOffset = 30.0;
    double ExhaustZ = -11.5;
    bool bKestrel = false;
    double TyreRadius = 25.;
    double AxleOffset = 0.;
    // Fit-test targets for bodies with overhangs. Zero keeps the collision box as the target.
    FPaddleBodyBounds BodyBounds = {};

    double AxleX(double Direction) const { return AxleOffset + Direction * WheelBaseHalf; }
};

struct FPaddleCarModel
{
    FName Id;
    const TCHAR* Label;
    const TCHAR* Body;
    const TCHAR* Wheel;
    const TCHAR* Outlet;
    FPaddleCarLayout Layout;
    bool IsShift() const { return Id == TEXT("Shift01"); }
    bool IsBike() const { return Id == TEXT("Bike"); }
};

struct FPaddleCarSkin
{
    FPaddleCarLayout Layout;
    // Colours of the effect pools the car keeps. Raised above 1 so the effects bloom.
    FLinearColor Embers;
    FLinearColor Trails;
    FLinearColor JumpBurst;
    FColor BoostLight;
    bool bShift = false;
    TFunction<void(FPaddleCarSkinTarget&)> Build;
};

struct FPaddleBallSkin
{
    // The height marker's footprint ring, height arcs and carry notch (PaddleBall.h).
    FLinearColor MarkerRing;
    FLinearColor MarkerArcs;
    FLinearColor MarkerNotch;
    // Builds the ball's look under Root, which sits at the ball's centre and turns with it.
    TFunction<void(AActor& Ball, USceneComponent& Root)> Build;
};

namespace PaddleSkins
{
    // The team determines the paint and effects for both human and computer drivers.
    FLinearColor CarPaint(bool bOrange);

    TConstArrayView<FPaddleCarModel> Models();
    int32 ModelIndex(FName Id);
    int32 StartupModel(FName SavedId);
    const FPaddleCarModel& Equipped(const UWorld* World, bool bAllowBike = true);
    FPaddleCarSkin Bike(const FPaddleSkinAssets& Assets);
    FPaddleCarSkin ClassicCar(bool bOrange, const FPaddleSkinAssets& Assets, const FPaddleCarModel& Model);
    FPaddleBallSkin ClassicBall(const FPaddleSkinAssets& Assets);
}

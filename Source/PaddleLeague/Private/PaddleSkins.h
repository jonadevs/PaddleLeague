#pragma once

#include "CoreMinimal.h"

class AActor;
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
    // At the chassis, unscaled. Body parts go here.
    USceneComponent* Root = nullptr;
    // Left rear, left front, right rear, right front, at the wheel centres. They spin and steer; tyres go here.
    TArray<USceneComponent*> Hubs;
    bool bBot = false;
    // Filled by the skin: the boost plumes, outer then core on the left, then on the right. Hidden; the car shows
    // and scales them with the boost (relative to Root, starting at the exhaust).
    TArray<UStaticMeshComponent*> Plumes;
};

struct FPaddleCarSkin
{
    // Colours of the effect pools the car keeps. Raised above 1 so the effects bloom.
    FLinearColor Embers;
    FLinearColor Trails;
    FLinearColor JumpBurst;
    FColor BoostLight;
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
    // The player's car is blue and the bot's orange in every style (decided 14 December 2026).
    FLinearColor CarPaint(bool bBot);

    FPaddleCarSkin ClassicCar(bool bBot, const FPaddleSkinAssets& Assets);
    FPaddleBallSkin ClassicBall(const FPaddleSkinAssets& Assets);
}

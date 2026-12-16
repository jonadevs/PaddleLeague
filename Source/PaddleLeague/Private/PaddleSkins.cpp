#include "PaddleSkins.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleVisuals.h"

const FPaddleCarLayout& FPaddleCarLayout::Selected()
{
    // One session-wide choice keeps the menu, all courts and the grass shader in sync.
    static const FPaddleCarLayout Layout = FParse::Param(FCommandLine::Get(), TEXT("Kestrel"))
        ? FPaddleCarLayout{65., 45., -114.5, 28., -22., true}
        : FPaddleCarLayout{};
    return Layout;
}

namespace
{
    // Cooked as a set in DefaultGame.ini. Components own the loaded meshes, even across a style swap.
    UStaticMesh* MatchMesh(const FString& Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/PaddleLeague/Styles/Match/%s.%s"), *Name, *Name);
        return LoadObject<UStaticMesh>(nullptr, *Path);
    }

    UStaticMeshComponent* MatchPart(AActor& Owner, UStaticMesh* Shape, const FTransform& Pose,
        const FLinearColor& Color, USceneComponent* Parent, const FPaddleSkinAssets& Assets)
    {
        auto* Part = PaddleVisuals::AddDecoration(Owner, Shape, Pose,
            Assets.Cel ? Assets.Cel : Shape->GetMaterial(0), Color, Parent);
        if (Assets.Ink)
        {
            auto* Outline = PaddleVisuals::AddDecoration(Owner, Shape, Pose, Assets.Ink,
                FLinearColor::FromSRGBColor(FColor(13,11,37)), Parent);
            Outline->SetReverseCulling(true);
            Outline->SetCastShadow(false);
            Outline->ComponentTags.Add(TEXT("PaddleInk"));
        }
        return Part;
    }

    void BuildClassicCar(FPaddleCarSkinTarget& Target, const FPaddleSkinAssets& Assets, bool bOrange)
    {
        AActor& Car = *Target.Car;
        USceneComponent* Root = Target.Root;
        const FLinearColor Paint = PaddleSkins::CarPaint(bOrange);
        const auto& Layout = FPaddleCarLayout::Selected();
        UStaticMesh* Body = MatchMesh(Layout.bKestrel ? TEXT("SM_Kestrel") : TEXT("SM_ModernRally"));
        UStaticMesh* Wheel = MatchMesh(Layout.bKestrel ? TEXT("SM_KestrelWheel") : TEXT("SM_RallyWheel"));
        UStaticMesh* Outlet = MatchMesh(Layout.bKestrel ? TEXT("SM_KestrelOutlet") : TEXT("SM_RallyOutlet"));
        if (Body)
        {
            MatchPart(Car, Body, FTransform::Identity, Paint, Root, Assets);
        }
        else
        {
            PaddleVisuals::AddDecoration(Car, Assets.Cube, FTransform(FQuat::Identity, FVector::ZeroVector,
                FVector(1.81, 1.30, 0.58)), Assets.Surface, Paint, Root);
        }

        for (USceneComponent* Hub : Target.Hubs)
        {
            // The authored rim faces +Y. Turn the whole wheel on the left without mirroring its normals.
            const double Yaw = Hub->GetRelativeLocation().Y < 0.0 ? 180.0 : 0.0;
            if (Wheel)
            {
                MatchPart(Car, Wheel, FTransform(FRotator(0, Yaw, 0)), Paint, Hub, Assets);
            }
        }

        const double ExhaustX = Layout.ExhaustX;
        const double ExhaustOffset = Layout.ExhaustOffset;
        const double ExhaustZ = Layout.ExhaustZ;
        for (const double Side : {-1.0, 1.0})
        {
            if (Outlet)
            {
                const FTransform Lip(FVector(ExhaustX, Side * ExhaustOffset, ExhaustZ));
                MatchPart(Car, Outlet, Lip, Paint, Root, Assets)
                    ->ComponentTags.Add(TEXT("PaddleExhaust"));
            }
            for (const bool bCore : {false, true})
            {
                UStaticMeshComponent* Plume = PaddleVisuals::AddDecoration(Car, Assets.Cone,
                    FTransform(FRotator(90, 0, 0), FVector(ExhaustX, Side * ExhaustOffset, ExhaustZ)),
                    bCore && Assets.Glow ? Assets.Glow : Assets.Surface,
                    bCore ? FLinearColor(0.60f, 1.80f, 2.7f) : FLinearColor(0.06f, 0.6f, 1.0f), Root);
                Plume->SetCastShadow(false);
                Plume->SetVisibility(false);
                Target.Plumes.Add(Plume);
            }
        }
    }

    void BuildClassicBall(AActor& Ball, USceneComponent& Root, const FPaddleSkinAssets& Assets)
    {
        if (UStaticMesh* Orbit = MatchMesh(TEXT("SM_Orbit")))
        {
            // Orbit was authored for the previous court. Fit the mesh and ink
            // together, leaving the collision sphere and marker at native scale.
            const double MeshRadius = Orbit->GetBoundingBox().GetExtent().GetMax();
            const double Scale = MeshRadius > UE_SMALL_NUMBER ? APaddleBall::Radius / MeshRadius : 1.;
            MatchPart(Ball, Orbit, FTransform(FQuat::Identity, FVector::ZeroVector, FVector(Scale)),
                FLinearColor::White, &Root, Assets)->ComponentTags.Add(TEXT("TouchInlays"));
        }
        else
        {
            PaddleVisuals::AddDecoration(Ball, Assets.Sphere, FTransform(FQuat::Identity, FVector::ZeroVector,
                FVector(APaddleBall::Radius / 50.0)), Assets.Surface, FLinearColor::White, &Root);
        }
    }
}

FLinearColor PaddleSkins::CarPaint(bool bOrange)
{
    return FLinearColor::FromSRGBColor(bOrange ? FColor(234, 84, 9) : FColor(9, 52, 154));
}

FPaddleCarSkin PaddleSkins::ClassicCar(bool bOrange, const FPaddleSkinAssets& Assets)
{
    FPaddleCarSkin Skin;
    Skin.Layout = FPaddleCarLayout::Selected();
    Skin.Embers = FLinearColor(0.4f, 1.55f, 2.8f);
    Skin.Trails = bOrange ? FLinearColor(2.8f, 1.2f, 0.35f) : FLinearColor(0.4f, 2.6f, 2.0f);
    Skin.JumpBurst = bOrange ? FLinearColor(2.6f, 1.1f, 0.4f) : FLinearColor(0.9f, 2.2f, 2.8f);
    Skin.BoostLight = FColor(68, 208, 255);
    Skin.Build = [Assets, bOrange](FPaddleCarSkinTarget& Target) { BuildClassicCar(Target, Assets, bOrange); };
    return Skin;
}

FPaddleBallSkin PaddleSkins::ClassicBall(const FPaddleSkinAssets& Assets)
{
    FPaddleBallSkin Skin;
    Skin.MarkerRing = FLinearColor(0.66f, 0.94f, 1.0f);
    Skin.MarkerArcs = FLinearColor(1.0f, 0.72f, 0.04f);
    Skin.MarkerNotch = FLinearColor(1.0f, 0.12f, 0.45f);
    Skin.Build = [Assets](AActor& Ball, USceneComponent& Root) { BuildClassicBall(Ball, Root, Assets); };
    return Skin;
}

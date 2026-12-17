#include "PaddleSkins.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddlePlayerController.h"
#include "Engine/World.h"
#include "PaddleVisuals.h"

TConstArrayView<FPaddleCarModel> PaddleSkins::Models()
{
    static const FPaddleCarModel Roster[] = {
        {TEXT("ModernRally"), TEXT("Modern Rally"), TEXT("SM_ModernRally"), TEXT("SM_RallyWheel"), TEXT("SM_RallyOutlet"), {}},
        {TEXT("Kestrel"), TEXT("Kestrel"), TEXT("SM_Kestrel"), TEXT("SM_KestrelWheel"), TEXT("SM_KestrelOutlet"),
            {65., 45., -114.5, 28., -22., true, {98.75, -114.5, 54.45}}},
        {TEXT("Vesper"), TEXT("Vesper"), TEXT("SM_Vesper"), TEXT("SM_RallyWheel"), TEXT("SM_RallyOutlet"),
            {68.27, 43.5, -103.08, 24.3, -11.5, false, {106., -104.46, 52.89}}},
        {TEXT("Rampart"), TEXT("Rampart"), TEXT("SM_Rampart"), TEXT("SM_RallyWheel"), TEXT("SM_RallyOutlet"),
            {63.77, 46.5, -98.58, 26.25, -11.5, false, {101.7, -100.87, 56.7}}},
        {TEXT("Manta"), TEXT("Manta"), TEXT("SM_Manta"), TEXT("SM_KestrelWheel"), TEXT("SM_RallyOutlet"),
            {67.27, 44.5, -102.08, 25.05, -11.5, false, {104.68, -104.14, 54.43}}}
    };
    return MakeArrayView(Roster);
}

int32 PaddleSkins::ModelIndex(FName Id)
{
    const auto Roster = Models();
    for (int32 I = 0; I < Roster.Num(); ++I)
        if (Roster[I].Id == Id) return I;
    return 0;
}

int32 PaddleSkins::StartupModel(FName SavedId)
{
    FString Body;
    if (FParse::Value(FCommandLine::Get(), TEXT("CarBody="), Body)) return ModelIndex(FName(*Body));
    return FParse::Param(FCommandLine::Get(), TEXT("Kestrel")) ? ModelIndex(TEXT("Kestrel")) : ModelIndex(SavedId);
}

const FPaddleCarModel& PaddleSkins::Equipped(const UWorld* World)
{
    // Both teams share the local choice. Never share mutable state between PIE worlds.
    const auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    return Models()[Player ? Player->EquippedModel() : StartupModel(NAME_None)];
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

    void BuildClassicCar(FPaddleCarSkinTarget& Target, const FPaddleSkinAssets& Assets, bool bOrange, const FPaddleCarModel& Model)
    {
        AActor& Car = *Target.Car;
        USceneComponent* Root = Target.Root;
        const FLinearColor Paint = PaddleSkins::CarPaint(bOrange);
        const auto& Layout = Model.Layout;
        UStaticMesh* Body = MatchMesh(Model.Body);
        UStaticMesh* Wheel = MatchMesh(Model.Wheel);
        UStaticMesh* Outlet = MatchMesh(Model.Outlet);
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

FPaddleCarSkin PaddleSkins::ClassicCar(bool bOrange, const FPaddleSkinAssets& Assets, const FPaddleCarModel& Model)
{
    FPaddleCarSkin Skin;
    Skin.Layout = Model.Layout;
    Skin.Embers = FLinearColor(0.4f, 1.55f, 2.8f);
    Skin.Trails = bOrange ? FLinearColor(2.8f, 1.2f, 0.35f) : FLinearColor(0.4f, 2.6f, 2.0f);
    Skin.JumpBurst = bOrange ? FLinearColor(2.6f, 1.1f, 0.4f) : FLinearColor(0.9f, 2.2f, 2.8f);
    Skin.BoostLight = FColor(68, 208, 255);
    Skin.Build = [Assets, bOrange, Model](FPaddleCarSkinTarget& Target) { BuildClassicCar(Target, Assets, bOrange, Model); };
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

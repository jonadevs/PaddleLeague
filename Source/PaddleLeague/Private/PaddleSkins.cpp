#include "PaddleSkins.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleShift.h"
#include "PaddlePlayerController.h"
#include "Engine/World.h"
#include "PaddleVisuals.h"

TConstArrayView<FPaddleCarModel> PaddleSkins::Models()
{
    static const FPaddleCarModel Roster[] = {
        {TEXT("Kestrel"), TEXT("Kestrel"), TEXT("SM_Kestrel"), TEXT("SM_KestrelWheel"), TEXT("SM_KestrelOutlet"),
            {69.56, 38.07, -115.804, 25.603, -40.308, true, 20.975, -8.5, {104.36, -118.52, 48.19, 13.70}}},
        {TEXT("ModernRally"), TEXT("Modern Rally"), TEXT("SM_ModernRally"), TEXT("SM_RallyWheel"), TEXT("SM_RallyOutlet"), {}},
        {TEXT("Vesper"), TEXT("Vesper"), TEXT("SM_Vesper"), TEXT("SM_RallyWheel"), TEXT("SM_RallyOutlet"),
            {68.27, 43.5, -103.08, 24.3, -11.5, false, 25., 0., {106., -104.46, 52.89}}},
        {TEXT("Rampart"), TEXT("Rampart"), TEXT("SM_Rampart"), TEXT("SM_RallyWheel"), TEXT("SM_RallyOutlet"),
            {63.77, 46.5, -98.58, 26.25, -11.5, false, 25., 0., {101.7, -100.87, 56.7}}},
        {TEXT("Manta"), TEXT("Manta"), TEXT("SM_Manta"), TEXT("SM_MantaWheel"), TEXT("SM_RallyOutlet"),
            {67.27, 44.5, -102.08, 25.05, -11.5, false, 25., 0., {104.68, -104.14, 54.43}}},
        {TEXT("Argent"), TEXT("Argent"), TEXT("SM_Argent"), TEXT("SM_ArgentWheel"), TEXT("SM_RallyOutlet"),
            {65., 40., -109., 25., -22., false, 20., 0., {107., -111.5, 51.3, 14.5}}},
        {TEXT("Shift01"), TEXT("SHIFT-01"), nullptr, nullptr, nullptr,
            {38. / APaddleCar::VisualScale, 37. / APaddleCar::VisualScale, -89.5, 30., -11.5, false, 16.5 / APaddleCar::VisualScale}},
        {TEXT("Bike"), TEXT("Bike"), nullptr, nullptr, nullptr,
            {43.0 / APaddleCar::VisualScale, 0, -62.0 / APaddleCar::VisualScale, 0, 5.0 / APaddleCar::VisualScale}}
    };
    return MakeArrayView(Roster);
}

int32 PaddleSkins::ModelIndex(FName Id)
{
    // Argent replaced this coupe. Saves from 0.16.3 and earlier keep an equivalent car.
    if (Id == TEXT("NVision74")) Id = TEXT("Argent");
    const auto Roster = Models();
    for (int32 I = 0; I < Roster.Num(); ++I)
        if (Roster[I].Id == Id) return I;
    return 0;
}

int32 PaddleSkins::StartupModel(FName SavedId)
{
    // Playtest overrides never write the Garage save.
    FString Body;
    if (FParse::Value(FCommandLine::Get(), TEXT("CarBody="), Body)) return ModelIndex(FName(*Body));
    if (FParse::Param(FCommandLine::Get(), TEXT("TransformCar"))) return ModelIndex(TEXT("Shift01"));
    if (FParse::Param(FCommandLine::Get(), TEXT("BikePrototype"))) return ModelIndex(TEXT("Bike"));
    if (FParse::Param(FCommandLine::Get(), TEXT("Kestrel"))) return ModelIndex(TEXT("Kestrel"));
    if (FParse::Param(FCommandLine::Get(), TEXT("ModernRally"))) return ModelIndex(TEXT("ModernRally"));
    return ModelIndex(SavedId);
}

const FPaddleCarModel& PaddleSkins::Equipped(const UWorld* World, bool bAllowBike)
{
    // Local default for previews and the initial spawn. Online seats supply their own model.
    const auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    const auto& Choice = Models()[Player ? Player->EquippedModel() : StartupModel(NAME_None)];
    if (Choice.IsBike() && (!bAllowBike || !World || World->GetNetMode() != NM_Standalone))
        return Models()[ModelIndex(NAME_None)];
    return Choice;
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
            if (Layout.bKestrel)
            {
                if (UStaticMesh* Glass = MatchMesh(TEXT("SM_KestrelGlass")))
                {
                    PaddleVisuals::AddDecoration(Car, Glass, FTransform::Identity, Glass->GetMaterial(0),
                        Paint, Root)->SetCastShadow(false);
                }
            }
        }
        else
        {
            PaddleVisuals::AddDecoration(Car, Assets.Cube, FTransform(FQuat::Identity, FVector::ZeroVector,
                FVector(1.81, 1.30, 0.58)), Assets.Surface, Paint, Root);
        }

        UStaticMesh* Brake = Layout.bKestrel ? MatchMesh(TEXT("SM_KestrelBrake")) : nullptr;
        for (USceneComponent* Hub : Target.Hubs)
        {
            // The authored rim faces +Y. Turn the whole wheel on the left without mirroring its normals.
            const double Yaw = Hub->GetRelativeLocation().Y < 0.0 ? 180.0 : 0.0;
            if (Wheel)
            {
                const double Phase = Layout.bKestrel && Hub->GetRelativeLocation().X > 0. ? 6.3 : 0.;
                // The imported Kestrel tyre measures 41.93 by 41.95 cm.
                // Match both radial axes to its rolling radius before hub spin.
                FVector Scale = FVector::OneVector;
                if (Layout.bKestrel)
                {
                    const FVector Extent = Wheel->GetBounds().BoxExtent;
                    Scale = FVector(Layout.TyreRadius / Extent.X, 1., Layout.TyreRadius / Extent.Z);
                }
                MatchPart(Car, Wheel, FTransform(FRotator(Phase, Yaw, 0), FVector::ZeroVector, Scale), Paint, Hub, Assets);
            }
            if (Brake)
            {
                // The bracket follows steering. PaddleCar cancels hub spin on this child.
                auto* Bracket = NewObject<USceneComponent>(&Car);
                Car.AddInstanceComponent(Bracket);
                Bracket->SetupAttachment(Hub);
                Bracket->ComponentTags.Add(TEXT("PaddleBrake"));
                Bracket->RegisterComponent();
                const bool bFront = Hub->GetRelativeLocation().X > 0.;
                const double Flip = bFront == (Yaw == 0.) ? 0. : 180.;
                MatchPart(Car, Brake, FTransform(FRotator(Flip, Yaw, 0)), Paint, Bracket, Assets);
            }
        }

        const double ExhaustX = Layout.ExhaustX;
        const double ExhaustOffset = Layout.ExhaustOffset;
        const double ExhaustZ = Layout.ExhaustZ;
        for (const double Side : {-1.0, 1.0})
        {
            if (Outlet)
            {
                const FVector Mirror(1., Layout.bKestrel ? Side : 1., 1.);
                const FTransform Lip(FQuat::Identity, FVector(ExhaustX, Side * ExhaustOffset, ExhaustZ), Mirror);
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
    if (Model.IsBike()) return Bike(Assets);
    FPaddleCarSkin Skin;
    Skin.Layout = Model.Layout;
    Skin.Embers = FLinearColor(0.4f, 1.55f, 2.8f);
    Skin.Trails = bOrange ? FLinearColor(2.8f, 1.2f, 0.35f) : FLinearColor(0.4f, 2.6f, 2.0f);
    Skin.BoostLight = FColor(68, 208, 255);
    if (Model.IsShift())
    {
        Skin.bShift = true;
        Skin.Build = [Assets, bOrange](FPaddleCarSkinTarget& Target)
        {
            FPaddleShiftRig Preview;
            auto& Rig = Target.ShiftRig ? *Target.ShiftRig : Preview;
            Rig.Build(Target, Assets, bOrange);
        };
        return Skin;
    }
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

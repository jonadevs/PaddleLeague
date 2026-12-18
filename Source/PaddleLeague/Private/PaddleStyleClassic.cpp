#include "PaddleCourtStyle.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleSkins.h"
#include "PaddleVisuals.h"
#include "PaddleSceneryFinish.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    using namespace PaddleCourtGeometry;
    constexpr double HalfLength = APaddleArena::HalfLength;
    constexpr double HalfWidth = APaddleArena::HalfWidth;
    constexpr double RoofHeight = APaddleArena::RoofHeight;

    const FLinearColor Ceiling = FLinearColor::FromSRGBColor(FColor(42, 59, 76));
    const FLinearColor Beam = FLinearColor::FromSRGBColor(FColor(26, 40, 58));
    const FLinearColor Diffuser = FLinearColor::FromSRGBColor(FColor(198, 239, 252));
    // The roof's light strips: a row of four across the court every 20 m.
    const double StripRows[] = {-6000.0, -4000.0, -2000.0, 0.0, 2000.0, 4000.0, 6000.0};
    const double StripColumns[] = {-4200.0, -1400.0, 1400.0, 4200.0};

    // Meshes that share a colour, merged so a whole wall of trim is one component.
    struct FColorMeshes
    {
        struct FItem
        {
            FLinearColor Color;
            PaddleVisuals::FMesh Mesh;
        };
        TArray<FItem> Items;

        PaddleVisuals::FMesh& Find(const FLinearColor& Color)
        {
            for (FItem& Item : Items)
            {
                if (Item.Color == Color) return Item.Mesh;
            }
            return Items.Add_GetRef({Color, {}}).Mesh;
        }
    };
}

APaddleStyleClassic::APaddleStyleClassic()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    CylinderMesh = Cylinder.Object;
    ConeMesh = Cone.Object;
    SphereMesh = Sphere.Object;
    // The default palette is Classic's.
    Palette = FPaddleStylePalette();
    Palette.Strand = Palette.Strand * FLinearColor(.34f,.34f,.34f,1.f);
}

double APaddleStyleClassic::ViewMargin(const FVector& Eye) const
{
    return APaddleArena::RecessMargin(Eye);
}

FPaddleSkinAssets APaddleStyleClassic::MatchAssets() const
{
    return {ColorMaterial, GlowMaterial, CubeMesh, CylinderMesh, ConeMesh, SphereMesh};
}

void APaddleStyleClassic::SkinCar(APaddleCar& Car, bool bOrange) const
{
    Car.ApplySkin(PaddleSkins::ClassicCar(bOrange, MatchAssets(), Car.SeatModel != INDEX_NONE
        ? PaddleSkins::Models()[Car.SeatModel] : PaddleSkins::Equipped(GetWorld(), Car.IsBike())));
}

void APaddleStyleClassic::SkinBall(APaddleBall& Ball) const
{
    Ball.ApplySkin(PaddleSkins::ClassicBall(MatchAssets()));
}

void APaddleStyleClassic::BuildLighting()
{
    const auto Attach = [this](USceneComponent* Component)
    {
        AddInstanceComponent(Component);
        Component->SetupAttachment(GetRootComponent());
    };

    USkyAtmosphereComponent* Atmosphere = NewObject<USkyAtmosphereComponent>(this, TEXT("Atmosphere"));
    Attach(Atmosphere);
    Atmosphere->RegisterComponent();

    UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this, TEXT("Sun"));
    Attach(Sun);
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetRelativeRotation(FRotator(-63.0, -32.0, 0.0));
    Sun->SetIntensity(1.45f);
    Sun->SetAtmosphereSunLight(true);
    Sun->SetCastShadows(true);
    Sun->RegisterComponent();

    USkyLightComponent* Sky = NewObject<USkyLightComponent>(this, TEXT("SkyFill"));
    Attach(Sky);
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SetIntensity(0.8f);
    Sky->SetRealTimeCapture(true);
    Sky->RegisterComponent();

    // Soft reflected court light keeps the inverted car and the top of the banks visible.
    // One light at the centre at twice the strength of the former pair. Its sphere covers
    // the whole arena either way, and the second pass cost about 0.4 ms at 4K.
    {
        URectLightComponent* Bounce = NewObject<URectLightComponent>(this);
        Attach(Bounce);
        Bounce->SetRelativeLocationAndRotation(FVector(0, 0, -160), FRotator(90, 0, 0));
        Bounce->SetSourceWidth(3800.0f);
        Bounce->SetSourceHeight(3800.0f);
        Bounce->SetAttenuationRadius(8500.0f);
        // Keep the fill below the tyres. A bright emitter through the hubs paints a horizontal
        // stripe across the new metallic finish as the car crosses the light.
        Bounce->SetIntensity(76000.0f);
        // Half the former specular scale at twice the intensity keeps that reflection as it was.
        Bounce->SetSpecularScale(0.05f);
        Bounce->SetCastShadows(false);
        Bounce->RegisterComponent();
    }

    // Strip lights under the roof's diffusers. Every pixel inside a light's radius pays for it, so
    // the radius stops at 36 m and the intensity rises to keep the floor about as bright as
    // with 48 m. The sun's shadow gives the ball and cars their contact shadows; strip shadows
    // cost up to 3 ms at 4K. See Planung/ClassicBaseline/PerformanceReport.md.
    for (const double X : StripRows)
    {
        for (const double Y : StripColumns)
        {
            URectLightComponent* Light = NewObject<URectLightComponent>(this);
            Attach(Light);
            Light->SetRelativeLocationAndRotation(FVector(X, Y, RoofHeight - 95.0), FRotator(-90, 0, 0));
            Light->SetSourceWidth(820.0f);
            Light->SetSourceHeight(66.0f);
            Light->SetAttenuationRadius(3600.0f);
            Light->SetIntensity(167500.0f);
            Light->SetCastShadows(false);
            Light->RegisterComponent();
        }
    }
}

void APaddleStyleClassic::BuildVenue()
{
    BuildRoof();
    BuildCableLid();
    BuildRecess();
}

void APaddleStyleClassic::BuildRoof()
{
    // Ceiling patches of 10 x 14 m, each with a beam across its middle and the light strips clear of the cuts.
    FFadeGrid Patches;
    for (double X = 500.0; X < HalfLength + APaddleArena::GoalDepth + 110.0; X += 1000.0) Patches.Cuts[0].Append({-X, X});
    for (double Y = 700.0; Y < HalfWidth + 85.0; Y += 1400.0) Patches.Cuts[1].Append({-Y, Y});
    Patches.Cuts[0].Sort();
    Patches.Cuts[1].Sort();
    Grid = MoveTemp(Patches);
    for (const double X : StripRows)
    {
        AddBox(FVector(X, 0, RoofHeight), FVector(136, 2 * HalfWidth, 2), Beam);
        for (const double Y : StripColumns)
        {
            AddBox(FVector(X, Y, RoofHeight - 1.0), FVector(80, 837, 2), Diffuser);
        }
    }
    Grid.Reset();
}

void APaddleStyleClassic::ApplyDetail(const FPaddleGraphicsDetail& Detail)
{
    Super::ApplyDetail(Detail);
    for (int32 I = 0; I < Gallery.Num(); ++I)
        Gallery[I]->SetVisibility(Detail.Environment == 2 || (Detail.Environment == 1 && I % 2 == 0));
}

void APaddleStyleClassic::BuildRecess()
{
    const FLinearColor& Slate = Palette.Slate;
    const FLinearColor& Rail = Palette.Rail;
    const FLinearColor& Copper = Palette.Copper;
    const FLinearColor& Mint = Palette.Mint;

    // The room's inner faces, counter clockwise like the court's walls.
    constexpr double S = APaddleArena::RecessHalfWidth, E = APaddleArena::RecessHalfLength, D = APaddleArena::RecessDiagonal;
    const TArray<FVector2D> Face = {{D - S, -S}, {E, -(D - E)}, {E, D - E}, {D - S, S},
        {-(D - S), S}, {-E, D - E}, {-E, -(D - E)}, {-(D - S), -S}};
    const int32 Count = Face.Num();
    const auto Inward = [&](int32 Index)
    {
        const FVector2D Along = (Face[(Index + 1) % Count] - Face[Index]).GetSafeNormal();
        return FVector2D(-Along.Y, Along.X);
    };
    // Wall centre lines: the faces moved out half a thickness, mitred.
    TArray<FVector2D> Centre;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FVector2D Before = Inward((Index + Count - 1) % Count);
        const FVector2D After = Inward(Index);
        Centre.Add(Face[Index] - (Before + After) / (1.0 + FVector2D::DotProduct(Before, After)) * (WallThickness * 0.5));
    }

    const double Top = APaddleArena::RecessRoofHeight;
    FColorMeshes Trim, Detail;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FVector2D A = Centre[Index];
        const FVector2D B = Centre[(Index + 1) % Count];
        const FVector2D Middle = (A + B) * 0.5;
        const FLinearColor Accent = FMath::Abs(Middle.X) > E - 1.0 ? (Middle.X > 0.0 ? Copper : Mint) : Rail;
        // The old wall dressing, now on the room: bands, the recessed gallery and its uprights.
        AddStripMesh(Trim.Find(Slate), A, B, Top * 0.5, WallThickness, Top, 34);
        AddStripMesh(Trim.Find(Slate*.22f), A, B, 655, WallThickness + 8, 42, 10);
        AddStripMesh(Trim.Find(Accent*.80f), A, B, 655, WallThickness + 10, 22, 10);
        AddStripMesh(Trim.Find(FLinearColor(0.055f, 0.11f, 0.15f)), A, B, 1650, WallThickness + 26, 22, 16);
        AddStripMesh(Trim.Find(Accent * 0.70f), A, B, 2200, WallThickness + 26, 16, 12);
        AddStripMesh(Trim.Find(Slate * 0.24f), A, B, 1430, WallThickness + 6, 398, 5);
        AddStripMesh(Trim.Find(Accent * 0.4f), A, B, 1230, WallThickness + 18, 19, 10);
        AddStripMesh(Trim.Find(Accent * 0.7f), A, B, Top - 40.0, WallThickness + 12, 18, 12);
        const int32 Bays = FMath::Max(1, FMath::RoundToInt((B - A).Size() / 460.0));
        for (int32 Bay = 0; Bay < Bays; ++Bay)
        {
            const auto Point = [&](double Fraction) { return FMath::Lerp(A, B, (Bay + Fraction) / Bays); };
            AddStripMesh(Trim.Find(Slate), Point(0), Point(0.055), 1430, WallThickness + 14, 390, 0);
            AddStripMesh(Detail.Find(Accent * 0.65f), Point(0.13), Point(0.92), 1580, WallThickness + 10, 16, 0);
            AddStripMesh(Detail.Find(Slate * 0.58f), Point(0.09), Point(0.96), 930, WallThickness + 4, 396, 0);
        }
    }
    for (FColorMeshes::FItem& Item : Trim.Items) PaddleScenery::Add(*this,Item.Mesh,ColorMaterial,Item.Color,PaddleScenery::EFinish::Enamel);

    for (FColorMeshes::FItem& Item : Detail.Items)
        Gallery.Add(PaddleScenery::Add(*this,Item.Mesh,ColorMaterial,Item.Color,PaddleScenery::EFinish::Enamel));

    // The roof, lit by rows of panels like the court's.
    AddBox(FVector(0, 0, Top + 50), FVector(2 * (E + 130), 2 * (S + 130), 100), Ceiling);
    PaddleVisuals::FMesh Panels;
    for (double X = -8000.0; X <= 8000.0; X += 2000.0)
    {
        for (const double Y : {-4200.0, -1400.0, 1400.0, 4200.0})
        {
            Panels.AddBox(FVector(X, Y, Top - 1.0), FQuat::Identity, FVector(80, 837, 2) * 0.5);
        }
    }
    PaddleVisuals::AddMesh(*this, Panels, GlowMaterial ? GlowMaterial.Get() : ColorMaterial.Get(),
        Diffuser * 0.9f);
}

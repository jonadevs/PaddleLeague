#include "PaddleSkins.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleVisuals.h"

namespace
{
    struct FBodySection
    {
        double X;
        double HalfWidth;
        double Bottom;
        double Top;
    };

    PaddleVisuals::FMesh BuildLoft(TArrayView<const FBodySection> Sections, double Chamfer)
    {
        using FCrossSection = TStaticArray<FVector, 8>;
        const auto Ring = [Chamfer](const FBodySection& Section) -> FCrossSection
        {
            const double W = Section.HalfWidth;
            const double B = Section.Bottom;
            const double T = Section.Top;
            const double X = Section.X;
            return { FVector(X, -W + Chamfer, B), FVector(X, W - Chamfer, B), FVector(X, W, B + Chamfer),
                FVector(X, W, T - Chamfer), FVector(X, W - Chamfer, T), FVector(X, -W + Chamfer, T),
                FVector(X, -W, T - Chamfer), FVector(X, -W, B + Chamfer) };
        };
        PaddleVisuals::FMesh Hull;
        FCrossSection Previous = Ring(Sections[0]);
        for (int32 Section = 1; Section < Sections.Num(); ++Section)
        {
            const FCrossSection Current = Ring(Sections[Section]);
            for (int32 Side = 0; Side < 8; ++Side)
            {
                const int32 Next = (Side + 1) % 8;
                Hull.AddFace(Previous[Side], Previous[Next], Current[Next], Current[Side]);
            }
            Previous = Current;
        }
        for (const int32 End : {0, Sections.Num() - 1})
        {
            const FCrossSection Section = Ring(Sections[End]);
            const FVector Center = (Section[0] + Section[4]) * 0.5;
            for (int32 Side = 0; Side < 8; ++Side)
            {
                const int32 Next = (Side + 1) % 8;
                Hull.AddTriangle(Center, Section[End == 0 ? Next : Side], Section[End == 0 ? Side : Next]);
            }
        }
        return Hull;
    }

    // The current loft car: a low wedge with a tapered canopy, floating wing and open wheels.
    void BuildClassicCar(FPaddleCarSkinTarget& Target, const FPaddleSkinAssets& Assets)
    {
        constexpr double HalfWidth = APaddleCar::HalfWidth;
        constexpr double RideHeight = APaddleCar::RideHeight;
        constexpr double LengthScale = APaddleCar::LengthScale;
        constexpr double WheelBaseHalf = APaddleCar::WheelBaseHalf;
        constexpr double TrackHalf = APaddleCar::TrackHalf;
        constexpr double WheelRadius = APaddleCar::WheelRadius;
        constexpr double ExhaustX = APaddleCar::ExhaustX;
        constexpr double ExhaustOffset = APaddleCar::ExhaustOffset;
        constexpr double ExhaustZ = APaddleCar::ExhaustZ;
        AActor& Car = *Target.Car;
        USceneComponent* Root = Target.Root;
        UMaterialInterface* ColorMaterial = Assets.Surface;
        UMaterialInterface* GlowMaterial = Assets.Glow;

        const FLinearColor Paint = PaddleSkins::CarPaint(Target.bBot);
        const FLinearColor Roof = FLinearColor::FromSRGBColor(FColor(209, 224, 225));
        const FLinearColor Glass = FLinearColor::FromSRGBColor(FColor(29, 48, 65));
        const FLinearColor Trim = FLinearColor::FromSRGBColor(FColor(27, 36, 49));
        const FLinearColor Rubber = FLinearColor::FromSRGBColor(FColor(17, 22, 32));
        const FLinearColor Metal = FLinearColor::FromSRGBColor(FColor(119, 144, 156));
        const FLinearColor Orange = FLinearColor::FromSRGBColor(FColor(255, 147, 72));
        const FLinearColor Red = FLinearColor::FromSRGBColor(FColor(255, 75, 58));

        // Shell coordinates are centimetres relative to the unchanged collision box.
        // The full track stays visible outside the waist and the tapered canopy.
        const FBodySection Body[] = {
            {-88, 39, -23, -5}, {-76, 44, -28, 1}, {-48, 42, -28, 3},
            {-12, 39, -27, 0}, {36, 41, -26, -6}, {68, 43, -26, -9}, {88, 37, -23, -13}
        };
        const FBodySection Cabin[] = {
            {-66, 32, -2, 6}, {-42, 30, -1, 25}, {-7, 28, -3, 26}, {32, 34, -9, -1}
        };
        PaddleVisuals::AddMesh(Car, BuildLoft(Body, 4), ColorMaterial, Paint, PaddleVisuals::EMeshRole::Visual, Root);
        PaddleVisuals::AddMesh(Car, BuildLoft(Cabin, 3), ColorMaterial, Glass, PaddleVisuals::EMeshRole::Visual, Root);

        const auto Panel = [&](const FVector& Center, const FVector& Size, const FLinearColor& Color,
            const FRotator& Rotation = FRotator::ZeroRotator)
        {
            PaddleVisuals::AddDecoration(Car, Assets.Cube, FTransform(Rotation, Center, Size / 100.0), ColorMaterial, Color, Root);
        };

        // Floating wing, centre racing stripe and recessed rear valance.
        Panel(FVector(-24, 0, 26), FVector(39, 52, 3), Roof, FRotator(1.5, 0, 0));
        Panel(FVector(-24, 0, 27.6), FVector(39, 13, 0.6), Paint, FRotator(1.5, 0, 0));
        Panel(FVector(-24, 0, 28), FVector(39, 3, 0.5), Orange, FRotator(1.5, 0, 0));
        Panel(FVector(-78, 0, 14), FVector(14, 96, 3), Trim, FRotator(-7, 0, 0));
        Panel(FVector(-78, 0, 15.5), FVector(11, 92, 1), Paint, FRotator(-7, 0, 0));
        Panel(FVector(-86, 0, -19), FVector(8, 77, 12), Trim);
        Panel(FVector(-89, 0, -12), FVector(2, 36, 8), Trim);
        Panel(FVector(-90, 0, -11), FVector(0.7, 22, 2), Orange);

        Panel(FVector(86, 0, -24), FVector(9, 81, 5), Trim);
        Panel(FVector(88, 0, -17), FVector(3, 39, 8), Trim);
        Panel(FVector(51, 0, -7), FVector(31, 14, 1), Trim, FRotator(-5, 0, 0));
        for (double X : {42., 49., 56.})
            Panel(FVector(X, 0, -6 + (51 - X) * 0.09), FVector(2, 12, 1), Metal);

        PaddleVisuals::FMesh Arches;
        PaddleVisuals::FMesh Lips;
        int32 HubIndex = 0;
        for (const double Side : {-1.0, 1.0})
        {
            Panel(FVector(-77, Side * 28, 6), FVector(5, 4, 17), Trim, FRotator(12, 0, 0));
            Panel(FVector(-78, Side * 47, 14), FVector(16, 2, 8), Paint, FRotator(-7, 0, 0));
            Panel(FVector(-87, Side * 28, -6), FVector(5, 20, 7), Trim);
            Panel(FVector(-89.5, Side * 28, -5), FVector(1, 17, 3), Red);
            Panel(FVector(87, Side * 29, -14), FVector(5, 16, 5), Roof, FRotator(0, -Side * 14, 0));
            Panel(FVector(-22, Side * 30, 12), FVector(4, 3, 25), Paint, FRotator(-9, 0, 0));
            Panel(FVector(0, Side * 41, -23), FVector(55, 9, 9), Trim);
            Panel(FVector(0, Side * 45, -19), FVector(52, 2, 2), Orange);
            Panel(FVector(-12, Side * 41, -10), FVector(19, 5, 10), Trim, FRotator(13, 0, 0));

            // Keep the lip, bore and bumper on distinct planes even when the boost is off.
            PaddleVisuals::AddDecoration(Car, Assets.Cylinder,
                FTransform(FRotator(90, 0, 0), FVector(ExhaustX + 6.0, Side * ExhaustOffset, ExhaustZ), FVector(0.23, 0.23, 0.18) * LengthScale), ColorMaterial, Metal, Root);
            PaddleVisuals::AddDecoration(Car, Assets.Cylinder,
                FTransform(FRotator(90, 0, 0), FVector(ExhaustX, Side * ExhaustOffset, ExhaustZ), FVector(0.17, 0.17, 0.024) * LengthScale), ColorMaterial, Trim, Root);
            for (const bool bCore : {false, true})
            {
                UStaticMeshComponent* Plume = PaddleVisuals::AddDecoration(Car, Assets.Cone,
                    FTransform(FRotator(-90, 0, 0), FVector(ExhaustX, Side * ExhaustOffset, ExhaustZ)),
                    bCore && GlowMaterial ? GlowMaterial : ColorMaterial,
                    bCore ? FLinearColor(0.60f, 1.80f, 2.7f) : FLinearColor(0.06f, 0.6f, 1.0f), Root);
                Plume->SetCastShadow(false);
                Plume->SetVisibility(false);
                Target.Plumes.Add(Plume);
            }

            for (const double Axle : {-1.0, 1.0})
            {
                const FRotator WheelRotation(0, 0, 90);
                const FVector WheelCenter(Axle * WheelBaseHalf, Side * TrackHalf, WheelRadius - RideHeight);
                // Separate curved fenders leave the spinning wheel assembly untouched.
                const auto Arc = [&](double Angle, double Radius, double Y)
                {
                    return FVector(WheelCenter.X + Radius * FMath::Cos(Angle), Y,
                        WheelCenter.Z + Radius * FMath::Sin(Angle));
                };
                const double Inner = Side * 36;
                const double Outer = Side * (HalfWidth - 1);
                for (int32 Segment = 0; Segment < 16; ++Segment)
                {
                    const double A = Segment * UE_DOUBLE_PI / 16;
                    const double B = (Segment + 1) * UE_DOUBLE_PI / 16;
                    const double Left = FMath::Min(Inner, Outer);
                    const double Right = FMath::Max(Inner, Outer);
                    Arches.AddFace(Arc(A, 31, Left), Arc(A, 31, Right), Arc(B, 31, Right), Arc(B, 31, Left));
                    Lips.AddFace(Arc(A, 27, Right), Arc(A, 27, Left), Arc(B, 27, Left), Arc(B, 27, Right));
                    const double Start = Side > 0 ? A : B;
                    const double End = Side > 0 ? B : A;
                    Lips.AddFace(Arc(Start, 27, Outer), Arc(End, 27, Outer), Arc(End, 31, Outer), Arc(Start, 31, Outer));
                }
                USceneComponent* Hub = Target.Hubs.IsValidIndex(HubIndex) ? Target.Hubs[HubIndex] : nullptr;
                ++HubIndex;
                if (!Hub) continue;
                // Keep the spinning hub at unit scale. A cylinder's circular face
                // is local XY, even after it has been turned onto the axle.
                constexpr double HalfWidthOnAxle = HalfWidth - TrackHalf;
                const auto Disc = [&](double Radius, double Depth, double Offset, const FLinearColor& Color)
                {
                    const FVector Size(2 * Radius, 2 * Radius, Depth);
                    PaddleVisuals::AddDecoration(Car, Assets.Cylinder,
                        FTransform(WheelRotation, FVector(0, Side * Offset, 0), Size / 100.0), ColorMaterial, Color, Hub);
                };
                Disc(WheelRadius, 1.5 * HalfWidthOnAxle, 0, Rubber);
                Disc(WheelRadius * 0.67, 0.2 * HalfWidthOnAxle, 0.75 * HalfWidthOnAxle, Trim);
                for (double Angle : {0.0, 60.0, 120.0})
                {
                    const FVector Size(1.2 * WheelRadius, 0.1 * HalfWidthOnAxle, 0.15 * WheelRadius);
                    PaddleVisuals::AddDecoration(Car, Assets.Cube,
                        FTransform(FRotator(Angle, 0, 0), FVector(0, Side * 0.89 * HalfWidthOnAxle, 0), Size / 100.0),
                        ColorMaterial, Angle == 0 ? Orange : Metal, Hub);
                }
                Disc(WheelRadius * 0.2, 0.12 * HalfWidthOnAxle, 0.94 * HalfWidthOnAxle, Roof);
            }
        }
        PaddleVisuals::AddMesh(Car, Arches, ColorMaterial, Paint, PaddleVisuals::EMeshRole::Visual, Root);
        PaddleVisuals::AddMesh(Car, Lips, ColorMaterial, Trim, PaddleVisuals::EMeshRole::Visual, Root);
    }

    // The current ball: ivory with teal and ink patches, copper dots and two crossed seams.
    void BuildClassicBall(AActor& Ball, USceneComponent& Root, const FPaddleSkinAssets& Assets)
    {
        constexpr double Radius = APaddleBall::Radius;
        UMaterialInterface* ColorMaterial = Assets.Surface;
        const FLinearColor Ivory = FLinearColor::FromSRGBColor(FColor(241, 238, 216));
        const FLinearColor Teal = FLinearColor::FromSRGBColor(FColor(10, 56, 70));
        const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(28, 42, 55));
        const FVector Scale(Radius / 50.0);
        PaddleVisuals::AddDecoration(Ball, Assets.Sphere,
            FTransform(FRotator::ZeroRotator, FVector::ZeroVector, Scale), ColorMaterial, Ivory, &Root);

        const FVector Normals[] = {
            FVector::ForwardVector, -FVector::ForwardVector,
            FVector::RightVector, -FVector::RightVector,
            FVector::UpVector, -FVector::UpVector
        };
        constexpr int32 NormalCount = UE_ARRAY_COUNT(Normals);
        for (int32 Index = 0; Index < NormalCount; ++Index)
        {
            const FVector Normal = Normals[Index];
            PaddleVisuals::AddDecoration(Ball, Assets.Sphere,
                FTransform(Normal.Rotation(), Normal * (Radius - 10.0), FVector(0.24, 0.80, 0.80)),
                ColorMaterial, Index < 4 ? Teal : Ink, &Root);
            PaddleVisuals::AddDecoration(Ball, Assets.Sphere,
                FTransform(Normal.Rotation(), Normal * (Radius + 1.0), FVector(0.043, 0.25, 0.25)),
                ColorMaterial, FLinearColor(1.0f, 0.39f, 0.08f), &Root);
        }

        PaddleVisuals::FMesh Seams;
        constexpr int32 Segments = 56;
        for (int32 Segment = 0; Segment < Segments; ++Segment)
        {
            const double Start = Segment * 2.0 * UE_PI / Segments;
            const double End = (Segment + 1) * 2.0 * UE_PI / Segments;
            const FVector A(FMath::Cos(Start), FMath::Sin(Start), 0);
            const FVector B(FMath::Cos(End), FMath::Sin(End), 0);
            for (double Angle : {-45.0, 45.0})
            {
                const FQuat Tilt(FVector::RightVector, FMath::DegreesToRadians(Angle));
                const FVector Width(0, 0, 5);
                const double BandRadius = Radius + 0.6;
                Seams.AddFace(Tilt.RotateVector(A * BandRadius - Width), Tilt.RotateVector(B * BandRadius - Width),
                    Tilt.RotateVector(B * BandRadius + Width), Tilt.RotateVector(A * BandRadius + Width));
            }
        }
        // Drawn twice, as the ball always has been: identical copies, so the look doesn't change.
        PaddleVisuals::AddMesh(Ball, Seams, ColorMaterial, Ink, PaddleVisuals::EMeshRole::Visual, &Root);
        PaddleVisuals::AddMesh(Ball, Seams, ColorMaterial, Ink, PaddleVisuals::EMeshRole::Visual, &Root);
    }
}

FLinearColor PaddleSkins::CarPaint(bool bBot)
{
    return FLinearColor::FromSRGBColor(bBot ? FColor(230, 92, 26) : FColor(49, 127, 163));
}

FPaddleCarSkin PaddleSkins::ClassicCar(bool bBot, const FPaddleSkinAssets& Assets)
{
    FPaddleCarSkin Skin;
    Skin.Embers = FLinearColor(0.4f, 1.55f, 2.8f);
    Skin.Trails = bBot ? FLinearColor(2.8f, 1.2f, 0.35f) : FLinearColor(0.4f, 2.6f, 2.0f);
    Skin.JumpBurst = bBot ? FLinearColor(2.6f, 1.1f, 0.4f) : FLinearColor(0.9f, 2.2f, 2.8f);
    Skin.BoostLight = FColor(68, 208, 255);
    Skin.Build = [Assets](FPaddleCarSkinTarget& Target) { BuildClassicCar(Target, Assets); };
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

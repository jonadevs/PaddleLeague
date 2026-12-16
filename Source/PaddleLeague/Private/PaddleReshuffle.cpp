#include "PaddleReshuffle.h"

#include "PaddleArena.h"
#include "PaddleCourtQuery.h"
#include "PaddleVisuals.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace PaddleReshuffle
{
    TArray<FPiece> Generate(uint32 Seed, const FPaddleParkSettings& Settings)
    {
        // One side of the court. Reserve the five kickoff approaches, pads, goal boxes
        // and respawns even at full jitter. Rotate each piece 180 degrees for its twin.
        FVector2D Sites[] = {{0, 2260}, {1150, 2960}, {-1150, 2960},
            {3270, 2480}, {-3270, 2480}, {2590, 1030}, {-2590, 1030}};
        FRandomStream Random(int32(Seed ^ 0x952D6A31u));
        // Draw the optional variations separately so tuning size alone never rerolls the sites.
        FRandomStream Variation(int32(Seed * 2654435761u + 0x912A15u));
        const double Mix = Settings.Randomness / 100.;
        const int32 Pairs = FMath::RoundToInt(FMath::Lerp(Settings.Count * .5,
            double(Variation.RandRange(1, UE_ARRAY_COUNT(Sites))), Mix));
        // Larger footprints have less room to move near the boost pads.
        const double MaxSize = FMath::Lerp(double(Settings.Size), 130., Mix);
        const int32 Jitter = FMath::Clamp(FMath::FloorToInt(75. - 2. * (MaxSize - 100.)), 0, 75);
        const bool bSlalom = (Seed & 1u) != 0;
        const EShape Shapes[] = {EShape::Pillar, EShape::Kicker, EShape::Block,
            EShape::Table, bSlalom ? EShape::Pillar : EShape::Volcano,
            bSlalom ? EShape::Pillar : EShape::Kicker, EShape::Volcano};
        TArray<FPiece> Pieces;
        for (int32 I = 0; I < Pairs; ++I)
        {
            const int32 Pick = Random.RandRange(I, UE_ARRAY_COUNT(Sites) - 1);
            Swap(Sites[I], Sites[Pick]);
            const auto Shape = Variation.RandRange(0, 99) < Settings.Randomness
                ? EShape(Variation.RandRange(0, int32(EShape::Volcano))) : Shapes[I];
            const double Scale = FMath::Lerp(double(Settings.Size), double(Variation.RandRange(50, 130)), Mix) / 100.;
            const double X = Sites[I].X + Random.RandRange(-Jitter, Jitter);
            const double Y = Sites[I].Y + Random.RandRange(-Jitter, Jitter);
            const double Yaw = Random.RandRange(0, 23) * 15.;
            const double Height = Shape == EShape::Pillar ? Random.RandRange(490, 780) :
                Shape == EShape::Block ? Random.RandRange(145, 275) : Random.RandRange(125, 185);
            Pieces.Add({Shape, {X, Y}, Yaw, Height * Scale, Scale});
            Pieces.Add({Shape, {-X, -Y}, Yaw + 180., Height * Scale, Scale});
        }
        return Pieces;
    }

    struct FPark
    {
        PaddleVisuals::FMesh Concrete, Teal, Yellow;

        // Revolve the profile around Z. The same surface is used by wheels, rigid
        // bodies, camera sweeps and the renderer.
        void Round(const FPiece& Piece)
        {
            constexpr int32 Sides = 32;
            const bool bPillar = Piece.Shape == EShape::Pillar;
            const double H = Piece.Height;
            const FVector Origin(Piece.Center, 0);
            for (int32 I = 0; I < Sides; ++I)
            {
                const auto Radial = [](int32 Index)
                {
                    const double Angle = (Index % Sides) * (2. * UE_PI / Sides);
                    return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
                };
                const FVector A = Radial(I) * Piece.Scale, B = Radial(I + 1) * Piece.Scale;
                double R = bPillar ? 285. : 410.;
                double Z = 0.;
                auto Ring = [&](double NextR, double NextZ, PaddleVisuals::FMesh& Mesh)
                {
                    const FVector Start = Origin + FVector(0, 0, Z);
                    const FVector End = Origin + FVector(0, 0, NextZ);
                    Mesh.AddFace(Start + A * R, Start + B * R, End + B * NextR, End + A * NextR);
                    R = NextR;
                    Z = NextZ;
                };
                if (bPillar)
                {
                    for (int32 J = 1; J <= 8; ++J)
                    {
                        const double Angle = J * UE_PI / 16.;
                        Ring(285. - 100. * FMath::Sin(Angle), 100. * Piece.Scale * (1. - FMath::Cos(Angle)), Concrete);
                    }
                    Ring(185., H * .48, Teal);
                    Ring(185., H * .72, Yellow);
                    Ring(185., H - 10. * Piece.Scale, Concrete);
                    Ring(175., H, Yellow);
                }
                else
                {
                    for (int32 J = 1; J <= 14; ++J)
                    {
                        const double T = J / 14.;
                        Ring(410. - 290. * T, H * T * T, I % 8 < 2 ? Teal : Concrete);
                    }
                    Ring(105., H, Yellow);
                }
                const FVector Top = Origin + FVector(0, 0, H);
                Concrete.AddTriangle(Top, Top + A * R, Top + B * R);
            }
        }

        // Extrude the riding surface across the lane, closing its sides down to the turf.
        void Straight(const FPiece& Piece)
        {
            const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Piece.Yaw));
            const FVector Origin(Piece.Center, 0.);
            const double H = Piece.Height;
            const FVector Across = Rotation.GetAxisY() * (230. * Piece.Scale);
            const auto Point = [&](double X, double Z) { return Origin + Rotation.GetAxisX() * (X * Piece.Scale) + FVector(0,0,Z); };
            const bool bBlock = Piece.Shape == EShape::Block;
            const bool bTable = Piece.Shape == EShape::Table;
            const double Start = bBlock ? -290. : -340.;
            FVector A = Point(Start, bBlock ? H : 0.);
            if (bBlock)
                Yellow.AddFace(A - Across, A + Across, Point(Start,0) + Across, Point(Start,0) - Across);
            auto Strip = [&](double X, double Z, PaddleVisuals::FMesh& Top)
            {
                const FVector B = Point(X, Z);
                Top.AddFace(A - Across, B - Across, B + Across, A + Across);
                const FVector LowA(A.X, A.Y, 0.), LowB(B.X, B.Y, 0.);
                for (double Sign : {-1., 1.})
                {
                    const FVector D = Across * Sign;
                    const auto Triangle = [&](FVector P, FVector Q, FVector R)
                    {
                        if (Sign < 0.) Teal.AddTriangle(P + D, Q + D, R + D);
                        else Teal.AddTriangle(P + D, R + D, Q + D);
                    };
                    if (B.Z > 0.) Triangle(LowA, LowB, B);
                    if (A.Z > 0.) Triangle(LowA, B, A);
                }
                A = B;
            };
            if (bBlock) Strip(290., H, Concrete);
            else if (bTable)
            {
                Strip(-90., H, Concrete);
                Strip(-65., H, Yellow);
                Strip(65., H, Concrete);
                Strip(90., H, Yellow);
                Strip(340., 0., Concrete);
            }
            else
            {
                for (int32 J = 1; J <= 16; ++J)
                {
                    const double T = J / 16.;
                    Strip(-340. + 680. * T, H * T * T, J == 16 ? Yellow : Concrete);
                }
            }
            if (!bTable)
            {
                const FVector Base(A.X, A.Y, 0.);
                Yellow.AddFace(Base - Across, Base + Across, A + Across, A - Across);
            }
        }
    };
}

void APaddleArena::BuildObstacles()
{
    using namespace PaddleReshuffle;
    FPark Park;
    BotObstacles.Reset();
    for (const FPiece& Piece : Generate(LayoutSeed, ParkSettings))
    {
        if (Piece.Shape == EShape::Pillar || Piece.Shape == EShape::Volcano) Park.Round(Piece);
        else Park.Straight(Piece);
        // Keep the riding lines open. Only pillars and vertical blocks need a detour.
        if (Piece.Shape == EShape::Pillar || Piece.Shape == EShape::Block)
            BotObstacles.Emplace(FVector(Piece.Center, 0), (Piece.Shape == EShape::Pillar ? 285. : 371.) * Piece.Scale);
    }

    // One static body for the whole park. Keep the solid sections visible so even
    // a mid-match graphics change cannot separate the art from the contacts.
    Obstacles = PaddleVisuals::AddMesh(*this, Park.Concrete, ColorMaterial,
        FLinearColor::FromSRGBColor(FColor(202, 205, 200)), PaddleVisuals::EMeshRole::Solid);
    Park.Teal.WriteTo(*Obstacles, true, 1);
    Park.Yellow.WriteTo(*Obstacles, true, 2);
    PaddleVisuals::SetColor(*Obstacles, ColorMaterial, FLinearColor::FromSRGBColor(FColor(12, 160, 169)), 1);
    PaddleVisuals::SetColor(*Obstacles, ColorMaterial, FLinearColor::FromSRGBColor(FColor(255, 190, 24)), 2);
    Obstacles->SetPhysMaterialOverride(Surface);
}

void APaddleArena::RefreshObstacles(uint32 Seed, FPaddleCourtQuery& Query, const FPaddleParkSettings& Settings)
{
    if (Layout != EPaddleMap::Reshuffle || (LayoutSeed == Seed && ParkSettings == Settings)) return;
    ParkSettings = Settings;
    LayoutSeed = Seed;
    Obstacles->DestroyComponent();
    BuildObstacles();
    Query.Gather(*this);
}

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
        // A random park has at least three pairs, usually four or five and now and then
        // a dense seven. Randomness blends from the manual count toward this draw.
        const int32 Roll = Variation.RandRange(0, 99);
        const int32 Drawn = Roll < 15 ? 3 : Roll < 45 ? 4 : Roll < 75 ? 5 : Roll < 90 ? 6 : 7;
        const int32 Pairs = FMath::RoundToInt(FMath::Lerp(Settings.Count * .5, double(Drawn), Mix));
        // Random sizes cluster around medium. Sparse parks start larger so a few pieces
        // never end up as pebbles, and one park in five leans large as a whole.
        const int32 Smallest = Drawn <= 3 ? 80 : Drawn == 4 ? 70 : 60;
        const int32 Lean = Variation.RandRange(0, 99) < 20 ? Variation.RandRange(10, 25) : 0;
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
            const double Rolled = FMath::Min(130., Lean + .5 * (Variation.RandRange(Smallest, 130) + Variation.RandRange(Smallest, 130)));
            const double Scale = FMath::Lerp(double(Settings.Size), Rolled, Mix) / 100.;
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
        PaddleVisuals::FMesh Stone;

        // Work in unscaled piece coordinates. Rotated twins share the same mineral
        // seams, and the paint stays attached to the face at every slider setting.
        void Add(const FPiece& Piece)
        {
            const int32 First = Stone.Vertices.Num();
            if (Piece.Shape == EShape::Pillar || Piece.Shape == EShape::Volcano) Round(Piece);
            else Straight(Piece);

            const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Piece.Yaw));
            const double Height = Piece.Height / Piece.Scale;
            const double Seed = FMath::Fmod(Piece.Yaw, 180.) / 15.;
            const FVector2D ToCenter = -Piece.Center.GetSafeNormal();
            for (int32 I = First; I < Stone.Vertices.Num(); ++I)
            {
                const FVector P = Rotation.UnrotateVector(Stone.Vertices[I] - FVector(Piece.Center, 0.)) / Piece.Scale;
                const FVector N = Rotation.UnrotateVector(Stone.Normals[I]);
                Stone.UV0.Emplace(P.X, P.Y);
                Stone.UV1.Emplace(P.Z, Seed);
                // Face-local coordinates for a painted trail blaze on vertical
                // faces only. No extra geometry in the wheel or ball queries.
                FVector2D Mark(1000., 1000.);
                if (FMath::Abs(N.Z) < .001)
                {
                    const bool bEnd = FMath::Abs(N.X) > FMath::Abs(N.Y);
                    const bool bKickerSide = Piece.Shape == EShape::Kicker && !bEnd;
                    if (Piece.Shape == EShape::Pillar)
                    {
                        // One blaze toward midfield, one toward the wall.
                        const FVector2D Offset = FVector2D(Stone.Vertices[I]) - Piece.Center;
                        Mark = FVector2D(FVector2D::CrossProduct(ToCenter, Offset) / Piece.Scale,
                            P.Z - Height * .60) / 105.;
                    }
                    else if (!bEnd)
                    {
                        Mark = bKickerSide ? FVector2D(P.X - 254., P.Z - Height * .37) / 68. :
                            FVector2D(P.X, P.Z - Height * .55) / 82.;
                    }
                }
                Stone.UV2.Add(Mark);
            }
        }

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
                auto Ring = [&](double NextR, double NextZ)
                {
                    const FVector Start = Origin + FVector(0, 0, Z);
                    const FVector End = Origin + FVector(0, 0, NextZ);
                    Stone.AddFace(Start + A * R, Start + B * R, End + B * NextR, End + A * NextR);
                    // Shade broad chiseled facets without reducing the 32-sided
                    // collision profile the wheels follow around each bank.
                    if (bPillar)
                    {
                        const FVector Axis = Radial((I / 4) * 4 + 2);
                        const FVector Normal = (Axis * (NextZ - Z) + FVector::UpVector * (R - NextR)).GetSafeNormal();
                        for (int32 J = Stone.Normals.Num() - 4; J < Stone.Normals.Num(); ++J) Stone.Normals[J] = Normal;
                    }
                    R = NextR;
                    Z = NextZ;
                };
                if (bPillar)
                {
                    for (int32 J = 1; J <= 8; ++J)
                    {
                        const double Angle = J * UE_PI / 16.;
                        Ring(285. - 100. * FMath::Sin(Angle), 100. * Piece.Scale * (1. - FMath::Cos(Angle)));
                    }
                    Ring(185., H * .48);
                    Ring(185., H * .72);
                    Ring(185., H - 10. * Piece.Scale);
                    Ring(175., H);
                }
                else
                {
                    for (int32 J = 1; J <= 14; ++J)
                    {
                        const double T = J / 14.;
                        Ring(410. - 290. * T, H * T * T);
                    }
                    Ring(105., H);
                }
                const FVector Top = Origin + FVector(0, 0, H);
                Stone.AddTriangle(Top, Top + A * R, Top + B * R);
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
                Stone.AddFace(A - Across, A + Across, Point(Start,0) + Across, Point(Start,0) - Across);
            auto Strip = [&](double X, double Z)
            {
                const FVector B = Point(X, Z);
                Stone.AddFace(A - Across, B - Across, B + Across, A + Across);
                const FVector LowA(A.X, A.Y, 0.), LowB(B.X, B.Y, 0.);
                for (double Sign : {-1., 1.})
                {
                    const FVector D = Across * Sign;
                    const auto Triangle = [&](FVector P, FVector Q, FVector R)
                    {
                        if (Sign < 0.) Stone.AddTriangle(P + D, Q + D, R + D);
                        else Stone.AddTriangle(P + D, R + D, Q + D);
                    };
                    if (B.Z > 0.) Triangle(LowA, LowB, B);
                    if (A.Z > 0.) Triangle(LowA, B, A);
                }
                A = B;
            };
            if (bBlock) Strip(290., H);
            else if (bTable)
            {
                Strip(-90., H);
                Strip(-65., H);
                Strip(65., H);
                Strip(90., H);
                Strip(340., 0.);
            }
            else
            {
                for (int32 J = 1; J <= 16; ++J)
                {
                    const double T = J / 16.;
                    Strip(-340. + 680. * T, H * T * T);
                }
            }
            if (!bTable)
            {
                const FVector Base(A.X, A.Y, 0.);
                Stone.AddFace(Base - Across, Base + Across, A + Across, A - Across);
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
        Park.Add(Piece);
        // Keep the riding lines open. Only pillars and vertical blocks need a detour.
        if (Piece.Shape == EShape::Pillar || Piece.Shape == EShape::Block)
            BotObstacles.Emplace(FVector(Piece.Center, 0), (Piece.Shape == EShape::Pillar ? 285. : 371.) * Piece.Scale);
    }

    // The entire park shares one lit material and one static collision body.
    UMaterialInterface* Granite = GraniteMaterial();
    Obstacles = PaddleVisuals::AddMesh(*this, Park.Stone, Granite ? Granite : ColorMaterial.Get(),
        FLinearColor::FromSRGBColor(FColor(136, 146, 161)), PaddleVisuals::EMeshRole::Solid);
    Obstacles->SetPhysMaterialOverride(Surface);
}

void APaddleArena::RefreshObstacles(uint32 Seed, FPaddleCourtQuery& Query, const FPaddleParkSettings& Settings)
{
    if (LayoutSeed == Seed && ParkSettings == Settings) return;
    if (Layout != EPaddleMap::Reshuffle)
    {
        ParkSettings = Settings;
        return;
    }
    ParkSettings = Settings;
    LayoutSeed = Seed;
    Obstacles->DestroyComponent();
    BuildObstacles();
    Query.Gather(*this);
}

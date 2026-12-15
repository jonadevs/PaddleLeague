#include "PaddleCourtGeometry.h"

namespace PaddleCourtGeometry
{
    TArray<FWallSegment> WallSegments()
    {
        constexpr double HalfLength = APaddleArena::HalfLength;
        constexpr double HalfWidth = APaddleArena::HalfWidth;
        constexpr double GoalHalfWidth = APaddleArena::GoalHalfWidth;

        // Trace wall centre lines outside the playing area. Offset the diagonal
        // by the same perpendicular distance so the inner bevel has the specified leg.
        constexpr double Offset = WallThickness * 0.5;
        constexpr double X = HalfLength + Offset;
        constexpr double Y = HalfWidth + Offset;
        constexpr double Cut = APaddleArena::CornerCut + (2.0 - UE_SQRT_2) * Offset;
        const TArray<FVector2D> Boundary = {
            {X - Cut, -Y}, {X, -Y + Cut}, {X, Y - Cut}, {X - Cut, Y},
            {-X + Cut, Y}, {-X, Y - Cut}, {-X, -Y + Cut}, {-X + Cut, -Y}
        };

        const auto Inward = [](const FVector2D& A, const FVector2D& B)
        {
            const FVector2D Along = (B - A).GetSafeNormal();
            return FVector2D(-Along.Y, Along.X);
        };

        TArray<FWallSegment> Walls;
        const int32 Count = Boundary.Num();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const FVector2D Previous = Boundary[(Index + Count - 1) % Count];
            FWallSegment& Wall = Walls.AddDefaulted_GetRef();
            Wall.A = Boundary[Index];
            Wall.B = Boundary[(Index + 1) % Count];
            const FVector2D Next = Boundary[(Index + 2) % Count];
            Wall.Inside = Inward(Wall.A, Wall.B);
            const FVector2D Before = Inward(Previous, Wall.A);
            const FVector2D After = Inward(Wall.B, Next);
            Wall.InsetA = (Before + Wall.Inside) / (1.0 + FVector2D::DotProduct(Before, Wall.Inside));
            Wall.InsetB = (Wall.Inside + After) / (1.0 + FVector2D::DotProduct(Wall.Inside, After));
            Wall.bGoalLine = FMath::IsNearlyEqual(FMath::Abs(Wall.A.X), X)
                && FMath::IsNearlyEqual(Wall.A.X, Wall.B.X) && Wall.A.Y * Wall.B.Y < 0.0;
            if (Wall.bGoalLine)
            {
                Wall.PostA = FVector2D(Wall.A.X, FMath::Sign(Wall.A.Y) * (GoalHalfWidth + GoalPostWidth * 0.5));
                Wall.PostB = FVector2D(Wall.B.X, FMath::Sign(Wall.B.Y) * (GoalHalfWidth + GoalPostWidth * 0.5));
            }
        }
        return Walls;
    }

    bool ClipToRegion(const FVector2D& From, const FVector2D& To, TConstArrayView<FHalfPlane> Region, double& T0, double& T1)
    {
        T0 = 0.0;
        T1 = 1.0;
        const FVector2D Delta = To - From;
        for (const FHalfPlane& Plane : Region)
        {
            const double Room = Plane.C - (Plane.A * From.X + Plane.B * From.Y);
            const double Rate = Plane.A * Delta.X + Plane.B * Delta.Y;
            if (FMath::Abs(Rate) < 1e-9)
            {
                if (Room < -1e-6) return false;
                continue;
            }
            const double T = Room / Rate;
            if (Rate > 0.0) T1 = FMath::Min(T1, T);
            else T0 = FMath::Max(T0, T);
            if (T0 >= T1) return false;
        }
        return true;
    }

    TArray<FVector2D> ClipPolygon(TArray<FVector2D> Polygon, TConstArrayView<FHalfPlane> Planes)
    {
        for (const FHalfPlane& Plane : Planes)
        {
            TArray<FVector2D> Kept;
            for (int32 Index = 0; Index < Polygon.Num(); ++Index)
            {
                const FVector2D& Current = Polygon[Index];
                const FVector2D& Next = Polygon[(Index + 1) % Polygon.Num()];
                const double Now = Plane.C - (Plane.A * Current.X + Plane.B * Current.Y);
                const double Then = Plane.C - (Plane.A * Next.X + Plane.B * Next.Y);
                if (Now >= 0.0) Kept.Add(Current);
                if ((Now >= 0.0) != (Then >= 0.0)) Kept.Add(Current + (Next - Current) * (Now / (Now - Then)));
            }
            Polygon = MoveTemp(Kept);
            if (Polygon.Num() < 3) break;
        }
        return Polygon;
    }

    TArray<FHalfPlane> CourtPlanes()
    {
        constexpr double HalfLength = APaddleArena::HalfLength;
        constexpr double HalfWidth = APaddleArena::HalfWidth;
        constexpr double Diagonal = HalfLength + HalfWidth - APaddleArena::CornerCut;
        return {{1, 0, HalfLength}, {-1, 0, HalfLength}, {0, 1, HalfWidth},
            {0, -1, HalfWidth}, {1, 1, Diagonal}, {1, -1, Diagonal}, {-1, 1, Diagonal}, {-1, -1, Diagonal}};
    }

    void AddStripMesh(PaddleVisuals::FMesh& Mesh, const FVector2D& From, const FVector2D& To, double Height, double Width,
        double Thickness, double Overlap)
    {
        const FVector2D Center = (From + To) * 0.5;
        const FVector2D Delta = To - From;
        const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
        Mesh.AddBox(FVector(Center, Height), FRotator(0, Yaw, 0).Quaternion(), FVector(Delta.Size() + Overlap, Width, Thickness) * 0.5);
    }

    void AddRamp(PaddleVisuals::FMesh& Mesh, const FVector2D& A, const FVector2D& B,
        const FVector2D& InsetA, const FVector2D& InsetB, bool bCeiling, double CeilingHeight)
    {
        // Both the tires and the ball use the visible surface. No internal hull edges.
        constexpr int32 Steps = 192;
        // The goal uses a continuous half-circle for a gentler turn at speed.
        const double Radius = CeilingHeight < APaddleArena::RoofHeight ? CeilingHeight * 0.5 : APaddleArena::BankRadius;
        const int32 First = Mesh.Vertices.Num();
        for (int32 Step = 0; Step <= Steps; ++Step)
        {
            const double Angle = static_cast<double>(Step) * UE_PI * 0.5 / Steps;
            const double Offset = WallThickness * 0.5 + Radius * (1.0 - FMath::Sin(Angle));
            const double Rise = Radius * (1.0 - FMath::Cos(Angle));
            const double Height = bCeiling ? CeilingHeight - Rise : Rise;
            const double NormalZ = bCeiling ? -FMath::Cos(Angle) : FMath::Cos(Angle);
            Mesh.Vertices.Append({FVector(A + InsetA * Offset, Height), FVector(B + InsetB * Offset, Height)});
            Mesh.Normals.Append({ FVector(InsetA.GetSafeNormal() * FMath::Sin(Angle), NormalZ),
                FVector(InsetB.GetSafeNormal() * FMath::Sin(Angle), NormalZ) });
            if (Step > 0)
            {
                const int32 Low = First + (Step - 1) * 2;
                if (bCeiling)
                {
                    Mesh.Triangles.Append({Low, Low + 3, Low + 2, Low, Low + 1, Low + 3});
                }
                else
                {
                    Mesh.Triangles.Append({Low, Low + 2, Low + 3, Low, Low + 3, Low + 1});
                }
            }
        }
    }

    void AddBankLine(PaddleVisuals::FMesh& Line, PaddleVisuals::FMesh& Ticks, const FVector2D& P, const FVector2D& Q,
        const FVector2D& InsetP, const FVector2D& InsetQ, bool bCeiling)
    {
        constexpr double BankRadius = APaddleArena::BankRadius;
        // A point on the bank, a given distance along the wall and at an angle round the curve, lifted off the surface.
        const double Length = (Q - P).Size();
        const auto Surface = [&](double Along, double Angle, double Lift, FVector* OutNormal = nullptr)
        {
            const double T = Along / Length;
            const double Offset = WallThickness * 0.5 + BankRadius * (1.0 - FMath::Sin(Angle));
            const double Rise = BankRadius * (1.0 - FMath::Cos(Angle));
            const FVector2D Flat = FMath::Lerp(P + InsetP * Offset, Q + InsetQ * Offset, T);
            const FVector2D Direction = FMath::Lerp(InsetP.GetSafeNormal(), InsetQ.GetSafeNormal(), T).GetSafeNormal();
            const FVector Normal(Direction * FMath::Sin(Angle), bCeiling ? -FMath::Cos(Angle) : FMath::Cos(Angle));
            if (OutNormal) *OutNormal = Normal;
            return FVector(Flat, bCeiling ? APaddleArena::RoofHeight - Rise : Rise) + Normal * Lift;
        };
        // Faces look into the court like the bank itself.
        const auto Quad = [&](PaddleVisuals::FMesh& Mesh, double From, double To, double Angle, double HalfArc, double Lift)
        {
            FVector Normal;
            const double Spread = HalfArc / BankRadius;
            const FVector A = Surface(From, Angle - Spread, Lift, &Normal);
            const FVector B = Surface(From, Angle + Spread, Lift);
            const FVector C = Surface(To, Angle + Spread, Lift);
            const FVector D = Surface(To, Angle - Spread, Lift);
            if (FVector::DotProduct(FVector::CrossProduct(B - A, C - A), Normal) >= 0.0) Mesh.AddFace(A, B, C, D);
            else Mesh.AddFace(A, D, C, B);
        };
        constexpr double TickEvery = 500.0;
        constexpr double TickMajorEvery = 4;
        constexpr double LineHalf = 7.0;
        Quad(Line, 0.0, Length, BankLineAngle, LineHalf, 1.2);
        // Marks on a regular spacing measured from the start of each wall, long on every fourth. Stay clear of the corners.
        int32 Index = 1;
        for (double Along = TickEvery; Along < Length - 200.0; Along += TickEvery, ++Index)
        {
            const bool bMajor = Index % static_cast<int32>(TickMajorEvery) == 0;
            Quad(Ticks, Along - 5.0, Along + 5.0, BankLineAngle, bMajor ? 70.0 : 38.0, 2.4);
        }
    }

    PaddleVisuals::FMesh BankMesh()
    {
        // Wall by wall: the ceiling bank, then the floor bank (split around the goal mouth on the end walls).
        // The order is the one the collision has always used, so the collision mesh stays identical.
        PaddleVisuals::FMesh Banks;
        for (const FWallSegment& Wall : WallSegments())
        {
            AddRamp(Banks, Wall.A, Wall.B, Wall.InsetA, Wall.InsetB, true);
            if (Wall.bGoalLine)
            {
                AddRamp(Banks, Wall.A, Wall.PostA, Wall.InsetA, Wall.Inside);
                AddRamp(Banks, Wall.PostB, Wall.B, Wall.Inside, Wall.InsetB);
            }
            else
            {
                AddRamp(Banks, Wall.A, Wall.B, Wall.InsetA, Wall.InsetB);
            }
        }
        return Banks;
    }

    PaddleVisuals::FMesh GoalCurves(double Side)
    {
        // Use the same curvature as the outer banks, with reversed endpoints
        // in the mint goal to keep both playing faces inward.
        const double Back = Side * (APaddleArena::HalfLength + APaddleArena::GoalDepth);
        const double WallCenter = Back + Side * WallThickness * 0.5;
        const FVector2D A(WallCenter, -Side * (APaddleArena::GoalHalfWidth + GoalPostWidth * 0.5));
        const FVector2D B(WallCenter, -A.Y);
        const FVector2D Inward(-Side, 0);
        PaddleVisuals::FMesh Curves;
        AddRamp(Curves, A, B, Inward, Inward, false, APaddleArena::GoalHeight);
        AddRamp(Curves, A, B, Inward, Inward, true, APaddleArena::GoalHeight);
        return Curves;
    }

    TArray<FPadSpot> BoostPadLayout()
    {
        // The reference's 28 small and 6 big pads (RocketSim c2baacb RLConst.h), turned onto our court: our X is its
        // Y and our Y is minus its X.
        static constexpr double Small[][2] = {{0, -4240}, {-1792, -4184}, {1792, -4184}, {-940, -3308}, {940, -3308},
            {0, -2816}, {-3584, -2484}, {3584, -2484}, {-1788, -2300}, {1788, -2300}, {-2048, -1036}, {0, -1024},
            {2048, -1036}, {-1024, 0}, {1024, 0}, {-2048, 1036}, {0, 1024}, {2048, 1036}, {-1788, 2300}, {1788, 2300},
            {-3584, 2484}, {3584, 2484}, {0, 2816}, {-940, 3308}, {940, 3308}, {-1792, 4184}, {1792, 4184}, {0, 4240}};
        static constexpr double Big[][2] = {{-3584, 0}, {3584, 0}, {-3072, 4096}, {3072, 4096}, {-3072, -4096}, {3072, -4096}};
        TArray<FPadSpot> Pads;
        for (const auto& Spot : Small) Pads.Add({{Spot[1], -Spot[0]}, false});
        for (const auto& Spot : Big) Pads.Add({{Spot[1], -Spot[0]}, true});
        return Pads;
    }
}

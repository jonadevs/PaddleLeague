#include "PaddleCourtGeometry.h"

namespace PaddleCourtGeometry
{
    TArray<FWallSegment> WallSegments(EPaddleMap Map)
    {
        constexpr double HalfLength = APaddleArena::HalfLength;
        constexpr double HalfWidth = APaddleArena::HalfWidth;

        // Trace wall centre lines outside the playing area. Offset the diagonal
        // by the same perpendicular distance so the inner bevel has the specified leg.
        constexpr double Offset = WallThickness * 0.5;
        constexpr double X = HalfLength + Offset;
        constexpr double Y = HalfWidth + Offset;
        constexpr double Cut = APaddleArena::CornerCut + (2.0 - UE_SQRT_2) * Offset;
        const TArray<FVector2D> Corners = {
            {X - Cut, -Y}, {X, -Y + Cut}, {X, Y - Cut}, {X - Cut, Y},
            {-X + Cut, Y}, {-X, Y - Cut}, {-X, -Y + Cut}, {-X + Cut, -Y}
        };

        const auto Inward = [](const FVector2D& A, const FVector2D& B)
        {
            const FVector2D Along = (B - A).GetSafeNormal();
            return FVector2D(-Along.Y, Along.X);
        };

        // Each old intersection joins two lines at 45 degrees. Move back
        // along the first by R tan(22.5), then rotate around its inward normal.
        // Offset the centre line so the driving face has the intended radius.
        constexpr double Radius = TurnRadius + Offset;
        constexpr double Trim = Radius * (UE_SQRT_2 - 1.);
        TArray<FVector2D> Boundary;
        for (int32 I=0; I<Corners.Num(); ++I)
        {
            const FVector2D V = Corners[I];
            const FVector2D Previous = Corners[(I + Corners.Num() - 1) % Corners.Num()];
            const FVector2D Start = V - (V-Previous).GetSafeNormal() * Trim;
            const FVector2D Centre = Start + Inward(Previous,V) * Radius;
            // Keep the four principal walls exactly axis-aligned. Trig
            // round-off at either tangent must never close a goal opening.
            Boundary.Add(Start);
            for (int32 J=1; J<TurnSteps; ++J)
                Boundary.Add(Centre + (Start-Centre).GetRotated(45. * J / TurnSteps));
            const FVector2D Next = Corners[(I+1)%Corners.Num()];
            Boundary.Add(V + (Next-V).GetSafeNormal() * Trim);
        }

        TArray<FWallSegment> Walls;
        const int32 Count = Boundary.Num();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const FVector2D Previous = Boundary[(Index + Count - 1) % Count];
            FWallSegment Wall{};
            const int32 Turn = Index % (TurnSteps + 1);
            Wall.TurnStep = Turn == TurnSteps ? INDEX_NONE : Turn;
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
            if (!Wall.bGoalLine)
            {
                Walls.Add(Wall);
                continue;
            }

            // Give each bay its own span. The divider has no corner at Y = 0.
            const auto AddEnd = [&](FWallSegment Span)
            {
                Span.Goal = APaddleArena::GoalAt(Map, Span.A.Y + Span.B.Y);
                const double Reach = FMath::Sign(Span.B.Y - Span.A.Y) * (Span.Goal.HalfWidth + GoalPostWidth * .5);
                Span.PostA = FVector2D(Span.A.X, Span.Goal.CenterY - Reach);
                Span.PostB = FVector2D(Span.B.X, Span.Goal.CenterY + Reach);
                Walls.Add(Span);
            };
            if (Map == EPaddleMap::SplitGoals)
            {
                FWallSegment First = Wall;
                First.B.Y = Wall.A.Y = 0.;
                First.InsetB = Wall.InsetA = Wall.Inside;
                AddEnd(First);
            }
            AddEnd(Wall);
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
        TArray<FHalfPlane> Planes;
        for (const auto& Wall : WallSegments(EPaddleMap::Standard))
        {
            const FVector2D Out = -Wall.Inside;
            Planes.Add({Out.X, Out.Y, FVector2D::DotProduct(Wall.A, Out) - WallThickness * .5});
        }
        return Planes;
    }

    void AddStripMesh(PaddleVisuals::FMesh& Mesh, const FVector2D& From, const FVector2D& To, double Height, double Width,
        double Thickness, double Overlap)
    {
        const FVector2D Center = (From + To) * 0.5;
        const FVector2D Delta = To - From;
        const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
        Mesh.AddBox(FVector(Center, Height), FRotator(0, Yaw, 0).Quaternion(), FVector(Delta.Size() + Overlap, Width, Thickness) * 0.5);
    }

    constexpr int32 BankSteps = 192;

    void AddRamp(PaddleVisuals::FMesh& Mesh, const FVector2D& A, const FVector2D& B,
        const FVector2D& InsetA, const FVector2D& InsetB, bool bCeiling, double CeilingHeight)
    {
        // Both the tires and the ball use the visible surface. No internal hull edges.
        constexpr int32 Steps = BankSteps;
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

    // Reduce the radius continuously to zero at the post. Each cross section
    // remains tangent to both the turf and wall, with no side cap to hit.
    static void AddPostBank(PaddleVisuals::FMesh& Mesh, FVector2D Post, FVector2D Away, FVector2D Inside)
    {
        constexpr int32 Strips = 12;
        constexpr double R = APaddleArena::BankRadius;
        const bool Reverse = FVector2D::CrossProduct(Away, Inside) < 0;
        const int32 Tip = Mesh.Vertices.Num();
        Mesh.Vertices.Add(FVector(Post + Inside * (WallThickness * .5), 0));
        Mesh.Normals.Add(FVector::UpVector);
        for (int32 J = 1; J <= Strips; ++J)
        {
            const double T = double(J) / Strips;
            const double Radius = R * T * T * (3 - 2 * T);
            const double Slope = R * 6 * T * (1 - T) / PostTaper;
            const FVector2D Center = Post + Away * (T * PostTaper) + Inside * (WallThickness * .5);
            for (int32 I = 0; I <= BankSteps; ++I)
            {
                const double Angle = double(I) * UE_HALF_PI / BankSteps;
                const double S = FMath::Sin(Angle), C = FMath::Cos(Angle);
                const int32 V = Mesh.Vertices.Add(FVector(Center + Inside * (Radius * (1 - S)), Radius * (1 - C)));
                Mesh.Normals.Add(FVector(Inside * S - Away * (Slope * (S + C - 1)), C).GetSafeNormal());
                if (I == 0) continue;
                const int32 Prev = J == 1 ? Tip : V - BankSteps - 1;
                if (Reverse) Mesh.Triangles.Append({Prev, V-1, V});
                else Mesh.Triangles.Append({Prev, V, V-1});
                if (J > 1)
                {
                    if (Reverse) Mesh.Triangles.Append({Prev-1, V-1, Prev});
                    else Mesh.Triangles.Append({Prev-1, Prev, V-1});
                }
            }
        }
    }

    TArray<PaddleVisuals::FMesh> BankMeshes(EPaddleMap Map)
    {
        // Keep straight walls and goal tapers in the original groups. Each
        // quadrant's two round blends fit under 32k triangles at full detail.
        const auto Walls = WallSegments(Map);
        const int32 StraightGroups = Map == EPaddleMap::SplitGoals ? 2 : 1;
        TArray<PaddleVisuals::FMesh> Meshes;
        Meshes.SetNum(StraightGroups + 4);
        int32 Curve = 0;
        for (int32 I=0; I<Walls.Num(); ++I)
        {
            const auto& Wall = Walls[I];
            const int32 Group = Wall.TurnStep == INDEX_NONE ? I * StraightGroups / Walls.Num()
                : StraightGroups + Curve++ / (2 * TurnSteps);
            auto& Banks = Meshes[Group];
            AddRamp(Banks, Wall.A, Wall.B, Wall.InsetA, Wall.InsetB, true);
            if (Wall.bGoalLine && Wall.Goal.Base == 0.)
            {
                const FVector2D Along = (Wall.B - Wall.A).GetSafeNormal();
                // Span the whole divider once so a centre run never follows a mesh seam.
                const FVector2D Start = Wall.PostA - Along * PostTaper;
                const FVector2D End = Wall.PostB + Along * PostTaper;
                if (Wall.A.Y == 0.)
                    AddRamp(Banks, {Start.X, -Start.Y}, Start, Wall.Inside, Wall.Inside);
                else
                    AddRamp(Banks, Wall.A, Start, Wall.InsetA, Wall.Inside);
                if (Wall.B.Y != 0.)
                    AddRamp(Banks, End, Wall.B, Wall.Inside, Wall.InsetB);
                AddPostBank(Banks, Wall.PostA, -Along, Wall.Inside);
                AddPostBank(Banks, Wall.PostB, Along, Wall.Inside);
            }
            else
            {
                AddRamp(Banks, Wall.A, Wall.B, Wall.InsetA, Wall.InsetB);
            }
        }
        return Meshes;
    }

    TArray<FGoalSlice> GoalSlices(const FPaddleGoal& Goal, int32 Section)
    {
        const bool Bar = Section == 2 || Section == 7;
        if (!Bar && Section != 0 && Section != 4) return {FGoalSlice{}}; // Rounded shoulder
        const double Reach = Goal.HalfWidth - GoalShoulderRadius;
        const double Start = Bar ? Goal.CenterY - Reach : Goal.Base + (Goal.Base > 0 ? GoalShoulderRadius : 0.);
        const double End = Bar ? Goal.CenterY + Reach : Goal.Base + APaddleArena::GoalHeight - GoalShoulderRadius;
        const int32 Count = FMath::CeilToInt((End-Start) / (Bar ? 320. : 210.));
        TArray<FGoalSlice> Slices;
        for (int32 I=0; I<Count; ++I)
        {
            // The outer pieces include any trim extending past the lip.
            auto& Slice = Slices.AddDefaulted_GetRef();
            Slice.Axis = Bar ? 1 : 2;
            if (I > 0) Slice.Low = FMath::Lerp(Start,End,double(I)/Count);
            if (I+1 < Count) Slice.High = FMath::Lerp(Start,End,double(I+1)/Count);
        }
        return Slices;
    }

    PaddleVisuals::FMesh FGoalSlice::Clip(const PaddleVisuals::FMesh& Mesh) const
    {
        if (Axis == 0) return Mesh;
        PaddleVisuals::FMesh Result;
        for (int32 I=0; I<Mesh.Triangles.Num(); I+=3)
        {
            TArray<FVector,TInlineAllocator<6>> Face;
            for (int32 J=0; J<3; ++J) Face.Add(Mesh.Vertices[Mesh.Triangles[I+J]]);
            // Assign a face lying exactly on a seam to one side only.
            if (Face[0][Axis] == High && Face[1][Axis] == High && Face[2][Axis] == High) continue;
            for (const double Cut : {Low,High})
            {
                if (Face.Num()<3) break;
                TArray<FVector,TInlineAllocator<6>> Inside;
                FVector A = Face.Last();
                for (const FVector& B : Face)
                {
                    if ((A[Axis]<Cut && B[Axis]>Cut) || (A[Axis]>Cut && B[Axis]<Cut))
                        Inside.Add(FMath::Lerp(A,B,(Cut-A[Axis])/(B[Axis]-A[Axis])));
                    if (Cut == Low ? B[Axis] >= Cut : B[Axis] <= Cut) Inside.Add(B);
                    A = B;
                }
                Face = MoveTemp(Inside);
            }
            for (int32 J=2; J<Face.Num(); ++J) Result.AddTriangle(Face[0],Face[J-1],Face[J]);
        }
        return Result;
    }

    PaddleVisuals::FMesh GoalFrame(double Side, const FPaddleGoal& Goal, TArray<FGoalSection>* Sections)
    {
        // Sweep one cross section up one post, over the bar and down the other post.
        // Mirroring both court axes keeps the triangles facing play at either end.
        const double W = Goal.HalfWidth;
        const double Base = Goal.Base;
        constexpr double H = APaddleArena::GoalHeight;
        constexpr double R = GoalShoulderRadius;
        constexpr double Lip = GoalLipRadius;
        constexpr int32 CornerSteps = 32;
        constexpr int32 LipSteps = 12;
        struct FStation
        {
            FVector2D Edge, Out;
            FVector At(double End, double CenterY, double Depth, double Offset) const
            {
                const FVector2D P = Edge + Out * Offset;
                return FVector(End * (APaddleArena::HalfLength + Depth), CenterY + End * P.X, P.Y);
            }
        };
        TArray<FStation> Arch;
        const bool bRaised = Base > 0;
        const auto Corner = [&](double YSign, double ZSign)
        {
            const FVector2D Center(YSign * (W - R), Base + H * .5 + ZSign * (H * .5 - R));
            for (int32 I = 0; I <= CornerSteps; ++I)
            {
                const double Angle = (YSign * ZSign < 0 ? I : CornerSteps - I) * UE_HALF_PI / CornerSteps;
                const FVector2D Normal(YSign * FMath::Cos(Angle), ZSign * FMath::Sin(Angle));
                Arch.Add({Center + Normal * R, Normal});
            }
        };
        if (bRaised) Corner(-1, -1);
        else Arch.Add({{-W, 0}, {-1, 0}});
        Corner(-1, 1);
        Corner(1, 1);
        if (bRaised)
        {
            Corner(1, -1);
            const FStation Start = Arch[0];
            Arch.Add(Start);
        }
        else Arch.Add({{W, 0}, {1, 0}});

        PaddleVisuals::FMesh Collision;
        if (Sections) Sections->SetNum(bRaised ? 8 : 5);
        for (int32 I = 1; I < Arch.Num(); ++I)
        {
            const FStation& A = Arch[I - 1];
            const FStation& B = Arch[I];
            const bool bCorner = !A.Out.Equals(B.Out, 1.e-6);
            const int32 Part = bCorner ? (A.Edge.Y < Base + H * .5 ? (A.Edge.X < 0 ? 5 : 6) : (A.Edge.X < 0 ? 1 : 3))
                : A.Out.Y < -.99 ? 7 : A.Out.Y > .99 ? 2 : A.Out.X < 0 ? 0 : 4;
            auto* Section = Sections ? &(*Sections)[Part] : nullptr;
            auto& Frame = Section ? Section->Frame : Collision;
            auto* Paint = Section ? &Section->Paint : nullptr;
            auto* Light = Section ? &Section->Light : nullptr;
            const auto Band = [&](double D0, double W0, double D1, double W1, PaddleVisuals::FMesh* Material = nullptr)
            {
                (Material ? *Material : Frame).AddFace(A.At(Side, Goal.CenterY, D0, W0), B.At(Side, Goal.CenterY, D0, W0),
                    B.At(Side, Goal.CenterY, D1, W1), A.At(Side, Goal.CenterY, D1, W1));
            };
            // Fill the shoulder out to the square opening in the wall. There is no separate box
            // under the round edge for a glancing shot or a wheel to catch on.
            const auto Outer = [Side, &Goal](const FStation& S)
            {
                const double Extent = FMath::Max(FMath::Abs(S.Out.X), FMath::Abs(S.Out.Y));
                return S.At(Side, Goal.CenterY, 0., (R + GoalPostWidth) / Extent - R);
            };
            Frame.AddFace(Outer(A), Outer(B), B.At(Side, Goal.CenterY, -Lip, 54.), A.At(Side, Goal.CenterY, -Lip, 54.));
            Band(-Lip, 54., -Lip, 44., Paint);
            Band(-Lip, 44., -Lip, 37.);
            Band(-Lip, 37., -Lip, 27., Light);
            Band(-Lip, 27., -Lip, Lip, Paint);
            for (int32 J = 0; J < LipSteps; ++J)
            {
                const double U = J * UE_HALF_PI / LipSteps;
                const double V = (J + 1) * UE_HALF_PI / LipSteps;
                Band(-Lip * FMath::Cos(U), Lip * (1. - FMath::Sin(U)),
                    -Lip * FMath::Cos(V), Lip * (1. - FMath::Sin(V)), Paint);
            }
            Band(0., 0., GoalReturn, 0.);
            // Carry the shoulders through the pocket. The straight spans stay open to the cable net.
            if (bCorner)
                Band(GoalReturn, 0., APaddleArena::GoalDepth, 0., Section ? &Section->Return : nullptr);
        }
        return Collision;
    }

    PaddleVisuals::FMesh GoalCurves(double Side, const FPaddleGoal& Goal)
    {
        // Use the same curvature as the outer banks, with reversed endpoints
        // in the mint goal to keep both playing faces inward.
        const double Back = Side * (APaddleArena::HalfLength + APaddleArena::GoalDepth);
        const double WallCenter = Back + Side * WallThickness * 0.5;
        const FVector2D A(WallCenter, -Side * (Goal.HalfWidth + GoalPostWidth * 0.5));
        const FVector2D B(WallCenter, -A.Y);
        const FVector2D Inward(-Side, 0);
        PaddleVisuals::FMesh Curves;
        AddRamp(Curves, A, B, Inward, Inward, false, APaddleArena::GoalHeight);
        AddRamp(Curves, A, B, Inward, Inward, true, APaddleArena::GoalHeight);
        // In plan, the pocket narrows at both rear corners. Intersect these panels with the
        // existing floor-to-roof arc so cars still drive continuously around the back.
        for (const double Sign : {-1., 1.})
        {
            const FVector Front(Back - Side * GoalBackCut, Sign * Goal.HalfWidth, 0);
            const FVector Rear(Back, Sign * (Goal.HalfWidth - GoalBackCut), 0);
            const FVector Up(0, 0, APaddleArena::GoalHeight);
            if (Sign == Side) Curves.AddFace(Front, Rear, Rear + Up, Front + Up);
            else Curves.AddFace(Rear, Front, Front + Up, Rear + Up);
        }
        for (FVector& Vertex : Curves.Vertices) Vertex += FVector(0, Goal.CenterY, Goal.Base);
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

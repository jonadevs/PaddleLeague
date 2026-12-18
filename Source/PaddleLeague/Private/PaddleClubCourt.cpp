#include "PaddleCourtStyle.h"

#include "PaddleSceneryFinish.h"
#include "PaddleStadiumMaterials.h"

using namespace PaddleCourtGeometry;

void APaddleCourtStyle::AddClubPanels(const FCableSpec& Spec)
{
    // One translucent surface per existing sight patch. The seam pattern belongs
    // to the whole wall, including the small faces around each rounded turn.
    const FQuat Rotation = FRotationMatrix::MakeFromXZ(Spec.U, Spec.V).ToQuat();
    const double Kind = Spec.bGoalNet ? 2. : Spec.Origin.Z == LidHeight ? 1. : 0.;
    const FVector2D Profile(Kind, FMath::Sign(Spec.Origin.X));
    for (int32 I = 1; I < Spec.UCuts.Num(); ++I)
    for (int32 J = 1; J < Spec.VCuts.Num(); ++J)
    {
        const double U0 = Spec.UCuts[I-1], U1 = Spec.UCuts[I], V0 = Spec.VCuts[J-1], V1 = Spec.VCuts[J];
        const FTransform Frame(Rotation, Spec.Origin + Spec.U * U0 + Spec.V * V0);
        PaddleVisuals::FMesh Surface;
        if (Spec.Turn.IsEmpty())
        {
            auto Outline = ClipPolygon({{U0,V0},{U1,V0},{U1,V1},{U0,V1}}, Spec.Region);
            for (int32 K = 2; K < Outline.Num(); ++K)
            {
                const auto Local = [&](FVector2D P) { return FVector(P.X-U0,0.,P.Y-V0); };
                Surface.AddTriangle(Local(Outline[0]), Local(Outline[K]), Local(Outline[K-1]));
                Surface.UV0.Append({Outline[0],Outline[K],Outline[K-1]});
            }
        }
        else
        {
            // Each turn has one U interval and the same vertical tiers as its neighbours.
            const double Step = U1 / (Spec.Turn.Num()-1);
            for (int32 K = 1; K < Spec.Turn.Num(); ++K)
            {
                const FVector A = Frame.InverseTransformPosition(FVector(Spec.Turn[K-1],V0));
                const FVector B = Frame.InverseTransformPosition(FVector(Spec.Turn[K],V0));
                const FVector Up(0.,0.,V1-V0);
                Surface.AddFace(A,A+Up,B+Up,B);
                Surface.UV0.Append({{Step*(K-1),V0},{Step*(K-1),V1},{Step*K,V1},{Step*K,V0}});
            }
        }
        if (Surface.Vertices.IsEmpty()) continue;
        Surface.UV1.Init(Profile, Surface.Vertices.Num());
        auto* Panel = NewObject<UProceduralMeshComponent>(this);
        AddInstanceComponent(Panel);
        Panel->SetupAttachment(GetRootComponent());
        Panel->SetMobility(EComponentMobility::Movable);
        Panel->SetRelativeTransform(Frame);
        Panel->SetCollisionProfileName(TEXT("NoCollision"));
        Panel->SetCollisionResponseToAllChannels(ECR_Ignore);
        Panel->SetGenerateOverlapEvents(false);
        Panel->SetCanEverAffectNavigation(false);
        Panel->SetCastShadow(false);
        Surface.WriteTo(*Panel,false);
        Panel->ComponentTags.Add(TEXT("ClubPanel"));
        Panel->SetMaterial(0,ClubGlass);
        Panel->RegisterComponent();
        GetSightFade().AddPart(GetSightFade().AddPatch(Frame), Panel, true);
    }
}

void APaddleCourtStyle::AddMotorBacking(double Side, const FPaddleGoal& Goal, const FLinearColor& Accent)
{
    auto Bank = GoalCurves(Side, Goal);
    constexpr double Radius = APaddleArena::GoalHeight * .5;
    for (const FVector& P : Bank.Vertices)
    {
        const double Height = P.Z - Goal.Base - Radius;
        // Interpolate height first, then unroll it per pixel. The rear corner
        // panels have only four vertices and intersect both banks.
        Bank.UV0.Add({P.Y - Goal.CenterY, Height / Radius});
    }
    Bank.UV1.Init({Goal.HalfWidth,Radius},Bank.Vertices.Num());
    PaddleVisuals::AddMesh(*this, Bank, PaddleScenery::MotorNetMaterial(), Accent, PaddleVisuals::EMeshRole::Shaded);
}

// Trim sits on the outside of the existing rolled lip. Keep the original frame
// sections and sight patches, including the extra sill on a raised goal.
void APaddleCourtStyle::AddMotorTrim(double Side, const FPaddleGoal& Goal, int32 Section, int32 Patch,
    const FLinearColor& Accent)
{
    constexpr double R = GoalShoulderRadius;
    constexpr double H = APaddleArena::GoalHeight;
    const double W = Goal.HalfWidth;
    const double Reach = W - R;
    const double End = Section == 0 || Section == 1 || Section == 5 ? -1. : 1.;
    const auto Point = [&](double Y, double Z, double Lift)
    {
        return FVector(Side*(APaddleArena::HalfLength-Lift), Goal.CenterY+Side*Y, Goal.Base+Z);
    };
    PaddleVisuals::FMesh Shell, Silver, Lamps;
    // Sweep a chamfered bright edge and a graphite shoulder around each segment.
    const bool bCorner = Section == 1 || Section == 3 || Section == 5 || Section == 6;
    const int32 Steps = bCorner ? 32 : 1;
    const auto Rim = [&](int32 I, double Offset, double Lift)
    {
        const double T = double(I)/Steps;
        if (bCorner)
        {
            const bool bTop = Section == 1 || Section == 3;
            const double Angle = ((End < 0.) == bTop ? T : 1.-T)*UE_HALF_PI;
            const double Arc = R + Offset;
            return Point(End*(Reach+Arc*FMath::Cos(Angle)),
                bTop ? H-R+Arc*FMath::Sin(Angle) : R-Arc*FMath::Sin(Angle), Lift);
        }
        if (Section == 2) return Point(Reach*(2.*T-1.),H+Offset,Lift);
        if (Section == 7) return Point(Reach*(1.-2.*T),-Offset,Lift);
        const double Low = Goal.Base > 0. ? R : 0.;
        return Point(End*(W+Offset),FMath::Lerp(Low,H-R,End < 0. ? T : 1.-T),Lift);
    };
    for (int32 I = 0; I < Steps; ++I)
    {
        const auto Strip = [&](PaddleVisuals::FMesh& Mesh, double A, double Z, double B, double Z2)
        {
            Mesh.AddFace(Rim(I,B,Z2),Rim(I+1,B,Z2),Rim(I+1,A,Z),Rim(I,A,Z));
        };
        Strip(Silver,42.,16.8,46.,22.);
        Strip(Silver,46.,22.,50.,22.);
        Strip(Shell,50.,22.,59.,21.);
        Strip(Shell,59.,21.,67.,5.);
    }
    if (Section == 1 || Section == 3)
    {
        // Close the side of the shoulder all the way to the rear of the fascia.
        const auto Cheek = [&](double Z0, double Z1)
        {
            const double Y = End*(W+GoalPostWidth);
            const FVector A = Point(Y,Z0,0.), B = Point(Y,Z1,0.);
            const FVector Back(Side*WallThickness,0.,0.);
            if (End > 0.) Shell.AddFace(A,B,B+Back,A+Back);
            else Shell.AddFace(A,A+Back,B+Back,B);
        };
        Cheek(H-R,H+GoalPostWidth);
        // A recessed pair of slant-cut rear lights, mirrored on the two shoulders.
        for (double Rise : {157.,184.})
        {
            const auto Bar = [&](PaddleVisuals::FMesh& Mesh, double Lift, double Extend)
            {
                const auto At = [&](double X, double Z)
                {
                    return Point(End*(Reach+X+Z*.38), H-R+Rise+Z-(X-140.)*.21,Lift);
                };
                const double A = 111.-Extend, B = 169.+Extend, D = 5.+Extend;
                const FVector P = At(A,-D), Q = At(A,D), S = At(B,D), T = At(B,-D);
                if (End > 0.) Mesh.AddFace(P,Q,S,T);
                else Mesh.AddFace(T,S,Q,P);
            };
            Bar(Shell,24.,4.);
            Bar(Lamps,25.,0.);
        }
    }
    if (Section == 2)
    {
        // Roll the outer corners of the fascia into the shoulders. The face
        // stays flush with the solid wall, behind the existing rounded lip.
        constexpr double Cap = WallHeight-H-GoalPostWidth;
        const double Flat = W+GoalPostWidth-Cap;
        const auto Crown = [&](double A, double B, double ZA, double ZB)
        {
            const FVector P = Point(A,ZA,0.), Q = Point(B,ZB,0.);
            const FVector Back(Side*WallThickness,0.,0.);
            const FVector L = Point(A,H+GoalPostWidth,0.), M = Point(B,H+GoalPostWidth,0.);
            Shell.AddFace(L,P,Q,M);
            Shell.AddFace(M+Back,Q+Back,P+Back,L+Back);
            Shell.AddFace(P,P+Back,Q+Back,Q);
        };
        Crown(-Flat,Flat,WallHeight,WallHeight);
        for (int32 I=0; I<12; ++I)
        {
            const double A = I*UE_HALF_PI/12., B = (I+1)*UE_HALF_PI/12.;
            const double X0 = Flat+Cap*FMath::Sin(A), X1 = Flat+Cap*FMath::Sin(B);
            const double Z0 = H+GoalPostWidth+Cap*FMath::Cos(A), Z1 = H+GoalPostWidth+Cap*FMath::Cos(B);
            Crown(X0,X1,Z0,Z1);
            Crown(-X1,-X0,Z1,Z0);
        }
        // A stepped brow, inset into the lintel above the scoring surface.
        const auto Brow = [&](PaddleVisuals::FMesh& Mesh, double A, double ZA, double LA, double B, double ZB, double LB)
        {
            Mesh.AddFace(Point(-A,H+ZA,LA), Point(A,H+ZA,LA), Point(B,H+ZB,LB), Point(-B,H+ZB,LB));
        };
        Brow(Shell,Reach*.69,106.,6.,Reach*.64,83.,19.);
        Brow(Shell,Reach*.64,83.,19.,Reach*.61,72.,7.);
        Brow(Silver,Reach*.64,84.,20.,Reach*.635,80.,16.);
    }

    auto* Metal = PaddleStadium::Material(PaddleStadium::EFinish::Metal);
    const auto Attach = [&](const PaddleVisuals::FMesh& Mesh, UMaterialInterface* Material, FLinearColor Color)
    {
        if (!Mesh.Vertices.IsEmpty())
            GetSightFade().AddPart(Patch,PaddleVisuals::AddMesh(*this,Mesh,Material,Color));
    };
    Attach(Shell,Metal,FLinearColor(.028f,.039f,.059f));
    Attach(Silver,Metal,FLinearColor(.62f,.72f,.81f));
    Attach(Lamps,GlowMaterial ? GlowMaterial.Get() : ColorMaterial.Get(),Accent*5.f);
}

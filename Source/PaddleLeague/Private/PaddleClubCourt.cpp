#include "PaddleCourtStyle.h"

#include "PaddleClubFinish.h"
#include "PaddleGoalShow.h"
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
    auto* Back = PaddleVisuals::AddMesh(*this, Bank, PaddleScenery::MotorNetMaterial(), Accent, PaddleVisuals::EMeshRole::Shaded);
    if (GoalShow) GoalShow->AddNet(Side, Goal, *Back);
    const auto Finish = PaddleClub::Finish(GetStyle());
    const float White = GetStyle()==EPaddleVisualStyle::Classic ? .55f : GetStyle()==EPaddleVisualStyle::PocketLeague ? .35f : 0.f;
    CastChecked<UMaterialInstanceDynamic>(Back->GetMaterial(0))->SetVectorParameterValue(
        TEXT("CordProfile"), FLinearColor(Finish.ThreadWidth,White,0.f));
}

// Lay out the trim once along the whole lip before dividing it into visibility patches.
APaddleCourtStyle::FGoalTrim APaddleCourtStyle::BuildMotorTrim(double Side, const FPaddleGoal& Goal, int32 Section) const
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
    using V = EPaddleVisualStyle;
    const auto Venue = GetStyle();
    FGoalTrim Trim;
    auto& [Shell, Silver, Lamps, Livery] = Trim;
    // Inlays use the same local coordinates and fade patch as the panel under
    // them. Heights and widths here are in cm, including on the shorter split bar.
    using FMesh = PaddleVisuals::FMesh;
    const auto Band = [&](FMesh& Mesh, double Y, double Z, double Width, double Height, double Slope = 0., double Lift = 23.)
    {
        const double L = Y-Width*.5, Rgt = Y+Width*.5, Low = Z-Height*.5, High = Z+Height*.5;
        Mesh.AddFace(Point(L,Low-Slope,Lift),Point(L,High-Slope,Lift),
            Point(Rgt,High+Slope,Lift),Point(Rgt,Low+Slope,Lift));
    };
    const auto Ring = [&](FMesh& Mesh, double Y, double Z, double Outer, double Inner, double Lift)
    {
        const auto At = [&](int32 I, double Radius)
        {
            const double T = I * UE_PI / 16.;
            return Point(Y+Radius*FMath::Cos(T),Z+Radius*FMath::Sin(T),Lift);
        };
        for (int32 I=0; I<32; ++I)
            Mesh.AddFace(At(I,Inner),At(I+1,Inner),At(I+1,Outer),At(I,Outer));
    };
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
    if (Section == 0 || Section == 4)
    {
        const double Y = End*(W+49.);
        const double Z = H-R-70.;
        if (Venue==V::Cove || Venue==V::Breakwater || Venue==V::PocketLeague)
        {
            Band(Livery,Y,Z,36.,29.,End*5.,24.);
            Band(Livery,Y,Z-34.,36.,12.,End*5.,24.);
        }
        if (Venue==V::Glasshouse || Venue==V::Classic || Venue==V::NightMail)
        {
            for (double Elevation : {Z,H-Z})
                Band(Silver,Y,Elevation,34.,13.,0.,24.);
        }
        if (Venue==V::Soundcheck)
        {
            for (int32 I=0; I<7; ++I) Band(Lamps,Y,Z-24.*I,15.,11.,0.,24.);
        }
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
        if (Venue==V::NightMail || Venue==V::PocketLeague || Venue==V::Breakwater)
        {
            // Railway signal housings, moulded studs or marine eyelets.
            for (double X : {127.,166.})
            {
                const double Y = End*(Reach+X), Z = H+50.-(X-145.)*.18;
                Ring(Silver,Y,Z,17.,12.,24.);
                Ring(Lamps,Y,Z,12.,Venue==V::Breakwater ? 7. : 1.,25.);
            }
        }
        else for (double Rise : {157.,184.})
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

        // Signatures fit inside the crown, clear of the play surface and the sky.
        const double Z = H+96.;
        switch (Venue)
        {
        case V::Classic:
            // Carry the indoor hall's diamond crest onto the steel brow.
            for (double S : {-1.,1.})
            {
                Band(Silver,104.*S,Z,115.,7.);
                Band(Livery,14.*S,Z+10.,28.,7.,-S*10.);
                Band(Livery,14.*S,Z-10.,28.,7., S*10.);
            }
            break;
        case V::AlpineDusk:
            for (double S : {-1.,1.})
            {
                Band(Silver,27.*S,Z,54.,10.,-S*17.);
                Band(Livery,69.*S,Z-6.,40.,9.,-S*11.);
            }
            break;
        case V::Stadium:
            for (double S : {-1.,1.})
            for (int32 I=0; I<5; ++I)
                Band(I==0 ? Lamps : Silver,S*(Reach*.72+I*18.),Z,11.,28.,S*6.);
            break;
        case V::Cove:
        case V::Breakwater:
            for (double S : {-1.,1.})
            {
                Band(Livery,S*Reach*.49,Z,Reach*.48,9.);
                Band(Silver,S*Reach*.49,Z+14.,Reach*.48,5.);
                if (Venue==V::Breakwater) Ring(Silver,38.*S,Z,19.,10.,24.);
            }
            break;
        case V::Glasshouse:
            for (double S : {-1.,1.})
            {
                Band(Silver,Reach*.49*S,Z,Reach*.63,6.);
                for (int32 I=0; I<3; ++I)
                    Band(Silver,S*(20.+I*26.),Z,9.,39.-I*10.,-S*7.);
            }
            break;
        case V::PocketLeague:
            for (int32 I=-6; I<=6; ++I)
                Band(Silver,I*32.,Z,9.,I%3==0 ? 34. : 16.);
            break;
        case V::BlueHour:
            for (int32 I=-16; I<16; ++I)
            {
                const double A = FMath::Sin(I*UE_PI/8.)*10., B = FMath::Sin((I+1)*UE_PI/8.)*10.;
                Band(Silver,(I+.5)*12.,Z+(A+B)*.5,12.,7.,(B-A)*.5);
            }
            break;
        case V::Soundcheck:
            for (int32 I=-11; I<=11; ++I)
            {
                const int32 Count = 1+((3*FMath::Abs(I)+2)%5);
                for (int32 J=0; J<Count; ++J)
                    Band(J==Count-1 ? Lamps : Livery,I*18.,Z-16.+J*8.,12.,5.);
            }
            break;
        case V::NightMail:
            for (double S : {-1.,1.})
            {
                Band(Silver,Reach*.48*S,Z,Reach*.72,6.);
                Band(Silver,Reach*.48*S,Z+14.,Reach*.72,4.);
                Ring(Lamps,S*22.,Z+5.,13.,2.,24.);
            }
            break;
        case V::Kiln:
            for (int32 I=-6; I<=6; ++I)
            {
                const double Y = I*Reach*.108;
                Band(Silver,Y,Z,Reach*.098,30.,I%2 ? 3. : -3.);
                Band(Livery,Y,Z,Reach*.075,12.,0.,24.);
            }
            break;
        case V::PaperValley:
            for (int32 I=-5; I<5; ++I)
            {
                const double A = I*Reach*.14, B = (I+1)*Reach*.14;
                // Two facets of each pleat meet above the flat face.
                Silver.AddTriangle(Point(A,Z-20.,22.),Point((A+B)*.5,Z+20.,30.),Point(B,Z-20.,22.));
                Livery.AddTriangle(Point(A,Z-20.,22.),Point(A,Z+20.,22.),Point((A+B)*.5,Z+20.,30.));
            }
            break;
        case V::Totality:
            Ring(Silver,0.,Z,27.,19.,25.);
            Ring(Lamps,0.,Z,18.,15.,26.);
            for (double S : {-1.,1.})
                Band(Silver,S*(38.+Reach*.26),Z,Reach*.52,4.);
            break;
        default: checkNoEntry();
        }
    }

    return Trim;
}

void APaddleCourtStyle::AddMotorTrim(double Side, const FPaddleGoal& Goal, const FGoalTrim& Trim, int32 Patch,
    const FGoalSlice& Slice, const FLinearColor& Accent)
{
    const auto Finish = PaddleClub::Finish(GetStyle());
    const auto Attach = [&](const PaddleVisuals::FMesh& Mesh, PaddleScenery::EFinish Surface, FLinearColor Color)
    {
        if (Mesh.Vertices.IsEmpty()) return;
        auto* Base = ColorMaterial.Get();
        if (GetStyle()==EPaddleVisualStyle::Stadium)
        {
            Base = PaddleStadium::Material(PaddleStadium::EFinish::Metal);
            Surface = PaddleScenery::EFinish::Plain;
        }
        GetSightFade().AddPart(Patch,PaddleScenery::Add(*this,Mesh,Base,Color,Surface));
    };
    const auto Livery = Slice.Clip(Trim.Livery);
    const auto Lamps = Slice.Clip(Trim.Lamps);
    Attach(Slice.Clip(Trim.Shell),Finish.Shell,PaddleClub::Linear(Finish.Body)*.85f);
    Attach(Slice.Clip(Trim.Silver),Finish.Edge,PaddleClub::Linear(Finish.Inlay));
    if (!Livery.Vertices.IsEmpty())
        GetSightFade().AddPart(Patch,PaddleVisuals::AddMesh(*this,Livery,ColorMaterial,Accent));
    if (!Lamps.Vertices.IsEmpty())
    {
        auto* Lights = PaddleVisuals::AddMesh(*this,Lamps,GlowMaterial ? GlowMaterial.Get() : ColorMaterial.Get(),Accent*5.f);
        GetSightFade().AddPart(Patch,Lights);
        if (GoalShow) GoalShow->AddLamp(Side, Goal, *Lights, Accent*5.f);
    }
}

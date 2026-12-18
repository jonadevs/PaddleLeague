#include "PaddleCourtStyle.h"
#include "PaddleGoalShow.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "PaddleArena.h"
#include "PaddleSceneryFinish.h"

// Breakwater faces the sea at +X. All distances in centimetres. Keep the centre
// clear for the camera, including the recess behind each goal.
namespace
{
    using PaddleVisuals::FMesh;
    constexpr double ShoreX = APaddleArena::RecessHalfLength + 200.;
    constexpr double ShoreY = APaddleArena::RecessHalfWidth + 200.;
    const FColor Chalk(236,231,211), Slate(50,61,72), Rail(134,102,72), Iron(35,42,45), Red(202,51,39);
    const FColor Roofing(53,66,79), Timber(49,67,72), Render(204,193,166), Lip(67,66,56);
    const FColor Meadow[] = {{115,130,67},{111,125,64},{121,134,69},{109,121,62},{125,133,67}};
    const FColor Stone[] = {{100,98,93},{120,116,100},{135,128,110},{89,90,82}};
    const FVector Up = FVector::UpVector;

    // Batch the individual timbers, stones and figures by finish rather than
    // giving each one a scene component.
    struct FCoast
    {
        TMap<FColor, FMesh> Parts;
        FMesh Glass;
        FRandomStream Random{1824};

        void Box(FVector Center, FVector Size, FColor Color, FRotator Rotation = FRotator::ZeroRotator)
        {
            Parts.FindOrAdd(Color).AddBox(Center, Rotation.Quaternion(), Size*.5);
        }

        void Beam(FVector A, FVector B, double Width, FColor Color)
        {
            const FVector Delta = B-A;
            Box((A+B)*.5, {Delta.Size()+1.,Width,Width}, Color, Delta.Rotation());
        }

        // Two rings give a tapered wall, an overhanging cornice or a cone.
        void Drum(FVector Base, double Height, double Bottom, double Top, FColor Color, int Sides = 32)
        {
            auto& Mesh = Parts.FindOrAdd(Color);
            const FVector End = Base + Height*Up;
            FVector A(1,0,0);
            for (int I=1; I<=Sides; ++I)
            {
                const double T = UE_TWO_PI*I/Sides;
                const FVector B(FMath::Cos(T),FMath::Sin(T),0);
                Mesh.AddFace(Base+Bottom*A,Base+Bottom*B,End+Top*B,End+Top*A);
                Mesh.AddTriangle(End,End+Top*A,End+Top*B);
                Mesh.AddTriangle(Base,Base+Bottom*B,Base+Bottom*A);
                A = B;
            }
        }

        // Tilted, broken rims give the granite a common bedding plane.
        void Outcrop(FVector P,double Width,double Height,double Phase,bool bGrass)
        {
            constexpr int Sides = 8;
            const auto Point = [&](int K,double H)
            {
                const double A = K*UE_TWO_PI/Sides;
                const double R = Width*(.56+.09*FMath::Cos(3.*A+Phase)-.092*H);
                return P+FVector(R*FMath::Cos(A)+Width*.12*H,R*1.15*FMath::Sin(A),
                    Height*(H+.085*FMath::Sin(A+Phase)+.037*FMath::Cos(3.*A)));
            };
            for (int K=0; K<Sides; ++K)
            {
                const FVector A = Point(K,.42), B = Point(K+1,.42);
                auto& Rock = Parts.FindOrAdd(Stone[K%3]);
                Rock.AddFace(Point(K,-.53),Point(K+1,-.53),B,A);
                if (bGrass)
                    Parts.FindOrAdd(Lip).AddFace(A,B,B+14*Up,A+14*Up);
                const double H = bGrass ? 14. : 0.;
                Parts.FindOrAdd(bGrass ? Meadow[3] : Stone[2]).AddTriangle(A+H*Up,B+H*Up,P+(.48*Height+H)*Up);
            }
        }

        void Tower(FVector P)
        {
            const auto Ring = [&](double Z, double H, double R, double R2, FColor Color)
            {
                Drum(P+Z*Up,H,R,R2,Color);
            };
            Ring(-120,225,475,465,Stone[0]);
            Ring(105,620,435,388,Chalk);
            Ring(725,492,388,351,Red);
            Ring(1217,523,351,312,Chalk);
            Ring(1740,85,312,405,Chalk);
            Ring(1825,39,418,418,Iron);
            Ring(1864,104,247,247,Slate);
            Ring(1968,268,217,217,FColor(93,143,156));
            Ring(2236,31,264,264,Iron);
            Ring(2267,146,265,50,Slate);
            Ring(2413,52,54,23,Iron);
            Ring(2465,96,10,7,Iron);
            // Lantern mullions, illuminated panes and a walk-around gallery.
            FVector Prev(1,0,0);
            for (int I=1; I<=16; ++I)
            {
                const double A = I*UE_TWO_PI/16;
                const FVector N(FMath::Cos(A),FMath::Sin(A),0);
                Beam(P+N*399+1864*Up,P+N*399+1976*Up,10,Iron);
                for (int Z : {1914,1976}) Beam(P+N*399+Z*Up,P+Prev*399+Z*Up,10,Iron);
                Beam(P+N*220+1968*Up,P+N*220+2236*Up,16,Iron);
                Glass.AddFace(P+Prev*219+1984*Up,P+N*219+1984*Up,P+N*219+2206*Up,P+Prev*219+2206*Up);
                Prev = N;
            }
            const FVector Front(-.8,.6,0);
            Box(P+Front*431+214*Up,{30,132,226},Iron,Front.Rotation());
            for (double Z : {533.,962.,1445.})
                Box(P+Front*(443.-Z*.075)+Z*Up,{26,80,123},Slate,Front.Rotation());
        }

        // Whitewashed keeper's cottage, crofts and a dark timber pavilion.
        // Fronts face the pitch across the local Y axis.
        void House(FVector P, double Width, double Face, bool bClub = false)
        {
            const double D = 454, H = 474;
            const FColor Wall = bClub ? Timber : Render;
            Box(P-Up*400,{Width+30,2*D+30,840},Stone[1]);
            Box(P+Up*H*.5,{Width,2*D,H},Wall);
            for (double S : {-1.,1.})
            {
                const FVector G = P+FVector(S*Width*.5,0,H);
                Parts.FindOrAdd(Wall).AddTriangle(G-FVector(0,S*D,0),G+FVector(0,S*D,0),G+Up*272);
                for (int I=-1; I<=1; ++I)
                {
                    const FVector Window = G+FVector(S*10,240*I,I==0?40.:-231.);
                    Box(Window,{22,107,148},Slate);
                    for (double Pane : {-1.,1.})
                        Glass.AddBox(Window+FVector(13*S,Pane*22,0),FQuat::Identity,{3,18,62});
                }
                Box(P+FVector(0,S*237,600),{Width+96,589,38},Roofing,FRotator(0,0,S*31));
                Box(P+FVector(0,S*481,450),{Width+106,17,28},Chalk);
                const FVector Stack = P+FVector(S*(Width*.5-172),-80,746);
                Box(Stack,{98,121,312},Stone[2]);
                Box(Stack+Up*148,{116,140,34},Slate);
                for (double DX : {-26.,26.}) Drum(Stack+FVector(DX,0,160),61,21,24,Red,8);
            }
            Box(P+Up*750,{Width+100,47,38},Iron);
            const int Bays = bClub ? 7 : 5;
            for (int I=0; I<Bays; ++I)
            {
                const bool Door = I==Bays/2;
                const FVector Frame = P+FVector(Width*((I+.5)/Bays-.5),Face*(D+8),Door?156.:244.);
                Box(Frame,{147,28,Door?312.:203.},Chalk);
                Box(Frame+FVector(0,Face*16,0),{124,14,Door?305.:183.},Iron);
                for (double S : {-1.,1.})
                for (double T : {-1.,1.})
                    Glass.AddBox(Frame+FVector(S*30,Face*24,(Door?65.:0.)+T*42),FQuat::Identity,{26,3,37});
            }
            if (!bClub) return;
            for (int I=1; I<=6; ++I)
                Box(P+FVector(0,Face*(D+1),65.*I),{Width,9,10},Timber);
            for (int I=0; I<16; ++I)
                Box(P+FVector(0,-D-1,18+I*28),{Width,9,4},Iron);
            Box(P+FVector(0,-670,-49),{Width+186,452,104},Rail);
            Box(P+FVector(0,-670,-331),{Width,430,470},Stone[0]);
            for (int I=-5; I<=5; ++I)
                Box(P+FVector(Width*.094*I,-891,-326),{22,22,472},Rail);
            for (int I=0; I<12; ++I)
                Box(P+FVector(-Width*.5-108-I*35,-671,-30-I*21),{36,212,59},Rail);
            for (int I=-10; I<=10; ++I)
                Box(P+FVector(I*Width/20.,-877,73),{12,12,146},Chalk);
            for (double Z : {36.,143.}) Box(P+FVector(0,-877,Z),{Width+52,18,14},Chalk);
            for (double S : {-1.,1.})
            {
                Box(P+FVector(S*Width*.5,-664,143),{15,437,15},Chalk);
                Box(P+FVector(S*Width*.5,-664,64),{15,15,145},Chalk);
            }
        }

        // Seated figures rest on the top face, with their shins clear of the front edge.
        void Seat(const FVector& Center, const FRotator& Rotation, const FVector& Extent, const FVector& Forward)
        {
            const FVector Edge = Extent * (Forward + Up);
            const FVector Surface = Center + Rotation.RotateVector(Edge - Forward*24.);
            Fan(Surface + Up*8., Rotation.RotateVector(Forward).GetSafeNormal2D());
        }

        void Fan(FVector Base, FVector Facing = FVector::ZeroVector)
        {
            const FColor Coats[] = {{215,147,37},{43,81,116},{153,65,41},{45,65,82},{192,172,137},{64,96,83}};
            const FColor Coat = Coats[Random.RandRange(0,5)];
            const FColor Skin = Random.FRand()<.3f ? FColor(150,95,67) : FColor(212,157,117);
            const bool bSitting = !Facing.IsZero();
            const FVector F = bSitting ? Facing : (-Base).GetSafeNormal2D(), R(-F.Y,F.X,0);
            const FVector Hip = bSitting ? Base : Base + 88.*Up;
            const FVector Neck = Hip + Up*59 + F*(bSitting?14.:4.);
            Beam(Hip,Neck,36,Coat);
            Drum(Neck,28,14,15,Skin,8);
            Drum(Neck+Up*21,12,17,13,Random.FRand()<.45f ? Coat : Iron,8);
            for (double S : {-1.,1.})
            {
                const FVector Knee = Hip + F*(bSitting?43.:5.) + R*(S*14) - Up*(bSitting?4.:42.);
                Beam(Hip+R*(S*10),Knee,18,Slate);
                Beam(Knee,Knee-42*Up,17,Slate);
                Beam(Knee-42*Up,Knee-42*Up+F*20,13,Iron);
                const FVector Arm = Neck + R*(S*22)-Up*12;
                const FVector Elbow = Arm + F*(bSitting?19.:7.) - Up*29;
                Beam(Arm,Elbow,16,Coat);
                Beam(Elbow,Elbow+F*24-R*(S*8)-Up*13,14,Coat);
            }
        }
    };

    // The spit projects out to sea under the light and its keeper's cottage.
    double Shoreline(double Y)
    {
        return ShoreX + 1080. + 9160.*FMath::SmoothStep(3100.,8300.,-Y)
            + 321.*FMath::Sin(Y*.0023) + 145.*FMath::Sin(Y*.0063);
    }

    double Ground(double X, double Y)
    {
        const double Inland = FMath::Max(-X-ShoreX,0.);
        const double Side = FMath::Max(FMath::Abs(Y)-ShoreY,0.);
        const double Depth = FMath::Max(Side,Inland);
        const double Roll = FMath::PerlinNoise2D(FVector2D(X,Y)*.00014)
            + .35*FMath::PerlinNoise2D(FVector2D(X,Y)*.00038);
        const double Height = 290. + FMath::Min(Depth*.164,2400.) + (183+Depth*.045)*Roll;
        const double Hill = 1060. - FMath::Max(0.,FVector2D(X-13200,Y+8500).Size()-970.)*.24;
        const double Shore = FMath::SmoothStep(0.,650.,Shoreline(Y)-X);
        const double Land = -24. + FMath::SmoothStep(0.,1010.,Depth)*FMath::Max(Height,Hill);
        return FMath::Lerp(-650.,Land,Shore);
    }

    void Landscape(FCoast& Site, FCoast& People)
    {
        auto& Random = Site.Random;
        constexpr int Step = 420;
        const auto Point = [](int I, int J)
        {
            const double Y = J*Step;
            const double X = FMath::Min(I*double(Step),Shoreline(Y));
            return FVector(X,Y,Ground(X,Y));
        };
        for (int I=-90; I<46; ++I)
        for (int J=-74; J<74; ++J)
        {
            // Continue the meadow under the apron so the ocean never shows through
            // the diagonal corners when viewed from above the enclosure.
            const FVector A = Point(I,J), B = Point(I+1,J), C = Point(I+1,J+1), D = Point(I,J+1);
            if (A.X==B.X && C.X==D.X) continue;
            const int Band = FMath::Clamp(FMath::RoundToInt(1.7 + FMath::Sin(I*.31+J*.23) + FMath::Sin(J*.54)),0,4);
            auto& Surface = Site.Parts.FindOrAdd(B.Z < -150. || C.Z < -150. ? Stone[FMath::Abs(I)%4] : Meadow[Band]);
            if (A.X!=B.X) Surface.AddTriangle(A,B,C);
            if (C.X!=D.X) Surface.AddTriangle(A,C,D);
        }
        for (int I=0; I<220; ++I)
        {
            const double Y = Random.FRandRange(-16500,14200);
            const double X = Shoreline(Y)+Random.FRandRange(-490,165);
            const double W = Random.FRandRange(135,410);
            const double Z = Ground(X,Y);
            const double Slope = Random.FRandRange(-24,17);
            const double Phase = Random.FRandRange(-18,37);
            Site.Outcrop({X,Y,Z-64},W,1.5*W+Slope,Phase,Z>40 && I%3==0);
        }
        // Low granite outcrops and gorse along the upper slopes.
        for (int I=0; I<560; ++I)
        {
            const double X = Random.FRandRange(-14700,15100);
            const double Y = Random.FRandRange(7350,14300)*(I%2?1.:-1.);
            const double Z = Ground(X,Y);
            if (Z<150 || FVector2D(X-13200,Y+8500).Size()<1280.) continue;
            const double W = Random.FRandRange(74,346);
            Site.Outcrop({X,Y,Z-38},W,.62*W,Random.FRandRange(-21,24),I%4==0);
            if (I%3==0) Site.Drum({X-80,Y,Z},97,125,72,FColor(187,151,46),7);
        }
        // A worn footpath connects the top of the terraces with the light.
        const auto Path = [](double X, double Offset)
        {
            const double Y = -7770. - 1110.*FMath::SmoothStep(4650.,12400.,X) + 243.*FMath::Sin(X*.00072) + Offset;
            return FVector(X,Y,Ground(X,Y)+24.);
        };
        auto& PathMesh = Site.Parts.FindOrAdd(FColor(181,156,111));
        for (int X=-6900; X<12900; X+=150)
            PathMesh.AddFace(Path(X,-89),Path(X+150,-89),Path(X+150,89),Path(X,89));

        // Field boundaries on the landward side, leaving a lane to the blue end.
        for (double Side : {-1.,1.})
        for (int I=0; I<86; ++I)
        {
            const double X = -7850. - I*9. + 126.*FMath::Sin(I*.099+Side);
            const double Y = Side*(1260. + 114.*I);
            const double Z = Ground(X,Y);
            for (int K=0; K<3; ++K)
            {
                const FVector Center(X,Y+30*K,Z+K*46), Size(88,113,58);
                const FRotator Rotation(0,Random.FRandRange(-6,6),Random.FRandRange(-8,8));
                Site.Box(Center,Size,Stone[Random.RandRange(0,3)],Rotation);
                if (K==2 && (Side>0 ? I>=3 && I<=5 : I>=12 && I<=15))
                    People.Seat(Center,Rotation,Size*.5,FVector::ForwardVector);
            }
            if (I%7==0) Site.Drum({X-74,Y,Z-34},174,102,54,Meadow[3],7);
        }
        // A post and rail fence on one side and fieldstone terraces on the other.
        for (int I=-20; I<=37; ++I)
        {
            const double X = I*210.;
            if (I<=26)
            {
                const double Z = Ground(X,5590.);
                Site.Box({X,5590,Z+44},{20,20,214},Rail);
                if (I<26)
                    for (double H : {56.,136.})
                        Site.Beam({X,5590,Z+H},{X+210,5590,Ground(X+210,5590.)+H},14,Rail);
            }
            for (double Y : {-5810.,-6890.})
            for (int K=0; K<3; ++K)
            for (int J=0; J<2; ++J)
            {
                const double XX = X+J*105+K*24;
                const FVector Center(XX,Y,Ground(XX,Y)+K*47+7), Size(104,104,52);
                const FRotator Rotation(Random.FRandRange(-6,6),Random.FRandRange(-5,5),0);
                Site.Box(Center,Size,Stone[Random.RandRange(0,3)],Rotation);
                // Alternate groups of three to five between the two terrace rows.
                if (K!=2) continue;
                const int Index = 2*I+J;
                const int Group = FMath::FloorToInt(Index/11.);
                if (Group>=-3 && Group<=6 && Y==(Group%2 ? -5810. : -6890.) && Index-Group*11 < 3+FMath::Abs(Group)%3)
                    People.Seat(Center,Rotation,Size*.5,FVector::RightVector);
            }
        }
        for (int I=0; I<1250; ++I)
        {
            const double X = Random.FRandRange(-6600,6800);
            const double Y = Random.FRandRange(5300,8200)*(I%2?1.:-1.);
            const FVector P(X,Y,Ground(X,Y)-8);
            for (int J=0; J<4; ++J)
            {
                const FVector Tip = P+FVector(-18,Random.FRandRange(-30,30),Random.FRandRange(39,77));
                Site.Parts.FindOrAdd(Meadow[J]).AddTriangle(P,P+FVector(13,0,0),Tip);
                if (J==0 && I%5==0) Site.Box(Tip,{14,14,14},I%3?Chalk:FColor(202,114,124));
            }
        }
    }
}

bool APaddleBreakwater::LoadScenery()
{
    static TWeakObjectPtr<UTexture2D> Cached;
    if (!Cached.IsValid())
        Cached = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir() / TEXT("PaddleLeague/Coast/Headlands.png"));
    CoastMap = Cached.Get();
    return CoastMap != nullptr;
}

double APaddleBreakwater::ViewMargin(const FVector& Eye) const
{
    return FMath::Min(ShoreX-FMath::Abs(Eye.X),ShoreY-FMath::Abs(Eye.Y));
}

void APaddleOutdoorSample::BuildBreakwater()
{
    FCoast Site, People;
    Landscape(Site,People);
    Site.Tower({13200,-8500,970});
    Site.House({12100,-10100,1210},1650,1);
    Site.House({-9290,2870,Ground(-9290,2870)+65},1800,-1);
    Site.House({-10300,-3940,Ground(-10300,-3940)+45},1400,1);
    const FVector Club(6340,6840,750);
    Site.House(Club,2620,-1,true);
    for (double Side : {-1.,1.})
    for (double End : {-1.,1.})
    {
        const FVector Mast(End*4750,Side*5110,754);
        Site.Beam(Mast-Up*804,Mast,13,Slate);
        FlagPoles.Add(Mast);
    }
    for (const auto& Pair : Site.Parts)
    {
        using E = PaddleScenery::EFinish;
        const FColor C = Pair.Key;
        E Kind = E::Plain;
        if (C==Chalk || C==Render || C==Red) Kind = E::Plaster;
        if (C==Iron || C==Slate) Kind = E::Alloy;
        if (C==Rail || C==Timber) Kind = E::Wood;
        if (C==Roofing) Kind = E::Slate;
        for (const FColor Shade : Stone) if (C==Shade) Kind = E::Stone;
        for (const FColor Shade : Meadow) if (C==Shade) Kind = E::Meadow;
        PaddleScenery::Add(*this,Pair.Value,ColorMaterial,FLinearColor::FromSRGBColor(C),Kind)->SetCastShadow(true);
    }
    PaddleVisuals::AddMesh(*this,Site.Glass,GlowMaterial,FLinearColor(3.2f,1.56f,.41f));

    for (int I=-5; I<=5; ++I) People.Fan(Club+FVector(I*192,-796,4));
    for (int Group=-3; Group<5; ++Group)
    for (int I=0; I<3+FMath::Abs(Group)%3; ++I)
    {
        const double X = Group*1120. + I*104.;
        People.Fan({X-180,5640,Ground(X-180,5640)});
    }
    for (const auto& Pair : People.Parts)
        Crowd.Add(PaddleVisuals::AddMesh(*this,Pair.Value,ColorMaterial,FLinearColor::FromSRGBColor(Pair.Key)));
}

// The two fabric sections share the outdoor detail switch and update path.
void APaddleOutdoorSample::UpdateWindsocks(double Time)
{
    for (auto& Panel : Cloth)
    {
        Panel.Vertices.Reset();
        Panel.Normals.Reset();
        Panel.Triangles.Reset();
    }
    // One wind field for every mast. Build the rings across the wind so the
    // red and white bands wrap around the tube evenly from every viewpoint.
    const FVector Wind(-182,293,0);
    const FVector Across = FVector::CrossProduct(Up,Wind).GetSafeNormal();
    FVector Rings[8][12];
    for (int Band=0; Band<=7; ++Band)
    {
        const double T = Band/7.;
        const double Wave = FMath::Sin(4.5*Time-5.*T);
        const FVector Centre = T*(Wind + Across*(Wave*15) + Up*(Wave*29-85));
        for (int Segment=0; Segment<12; ++Segment)
        {
            const double Angle = Segment*UE_TWO_PI/12;
            Rings[Band][Segment] = Centre + (48.-25.*T)*(Across*FMath::Cos(Angle) + Up*FMath::Sin(Angle));
        }
    }
    for (const FVector& Pole : FlagPoles)
    {
        const auto Point = [&](int Band, int Segment) { return Pole+Rings[Band][Segment%12]; };
        for (int I=0; I<7; ++I)
        for (int J=0; J<12; ++J)
        {
            const FVector A = Point(I,J), B = Point(I+1,J), C = Point(I+1,J+1), D = Point(I,J+1);
            Cloth[I%2].AddFace(A,B,C,D);
            Cloth[I%2].AddFace(D,C,B,A);
        }
    }
}

namespace
{
    // Use the same sea level and winding shoreline as Landscape. The swell
    // moves landward and spills across the rocks, never through the court.
    void Breaker(double T, double End, double EntryY, FMesh& Water, FMesh& White, FMesh& Spray)
    {
        const double Centre = FMath::Clamp(EntryY,-1100.,1100.);
        const auto Crest = [&](double U, double Time)
        {
            const double Y = Centre+U*3180.;
            const double Delay = .12*U*End+.047*FMath::Sin(U*9.);
            const double Age = Time-Delay;
            const double Fold = FMath::SmoothStep(.18,.67,Age);
            const double Rise = FMath::SmoothStep(.02,.48,Age)*(1.-FMath::SmoothStep(.51,1.14,Age));
            const double Ridge = .78+.11*FMath::Cos(12.*U)+.07*FMath::Sin(25.*U+Time*9.)+.045*FMath::Sin(75.*U);
            const double Height = 2280.*Rise*Ridge*(1.-FMath::SmoothStep(.56,1.,FMath::Abs(U)));
            return FVector(Shoreline(Y)+1770.-2020.*Fold,Y,-660.+Height);
        };
        constexpr int32 Steps = 112;
        for (int32 I=0; I<Steps; ++I)
        {
            const auto Section = [&](int32 J, double H)
            {
                const double U = 2.*J/Steps-1.;
                const FVector Peak = Crest(U,T);
                const double Depth = Peak.Z+660.;
                return Peak+Depth*FVector(.33*FMath::Sin(H*2.7)-.16*(1.-H),0.,H-1.);
            };
            for (int32 K=0; K<9; ++K)
            {
                const double A=K/9., B=(K+1)/9.;
                auto& Batch = K==8 ? White : Water;
                Batch.AddFace(Section(I,A),Section(I,B),Section(I+1,B),Section(I+1,A));
            }
            // Ragged foam streaming back from the lip.
            const double Height = .79+.09*FMath::Sin(I*1.72+T*8.)+.06*FMath::Sin(I*.43);
            const FVector Offset(-17.,0.,0.);
            White.AddTriangle(Section(I,Height)+Offset,Section(I,.92)+Offset,Section(I+1,.92)+Offset);
        }
        // Ballistic fans break up into finer drops as they fall back to sea.
        FRandomStream Stream(7201);
        for (int32 I=0; I<490; ++I)
        {
            const double U = Stream.FRandRange(-.88f,.88f);
            const double Born = .44+.12*U*End+.047*FMath::Sin(U*9.)+Stream.FRandRange(-.055f,.16f);
            const double Age = FMath::Max(0.,T-Born);
            const double Kick = Stream.FRandRange(820.f,3100.f);
            const FVector Velocity(-Stream.FRandRange(80.f,790.f),U*1120.+Stream.FRandRange(-500.f,500.f),Kick);
            const FVector P = Crest(U,Born)+Age*Velocity-Up*(4190.*Age*Age);
            const double Size = Stream.FRandRange(5.f,27.f)*FMath::SmoothStep(0.,.04,Age)*(1.-FMath::SmoothStep(.49,.81,Age));
            const FVector V = Velocity-Up*(8380.*Age);
            Spray.AddBox(P,V.Rotation().Quaternion(),FVector(Size*(1.15+.00048*V.Size()),Size,Size));
        }
    }
}

void FPaddleGoalShow::BuildWave(APaddleCourtStyle& Court, UMaterialInterface* Glow)
{
    FMesh Water, White, Drops;
    Breaker(.55,1.,0.,Water,White,Drops);
    Swell = PaddleVisuals::AddMesh(Court,Water,Glow,FLinearColor::Black);
    Foam = PaddleVisuals::AddMesh(Court,White,Glow,FLinearColor::Black);
    Spray = PaddleVisuals::AddMesh(Court,Drops,Glow,FLinearColor::Black);
    for (auto Part : {Swell,Foam,Spray}) Part->SetVisibility(false);
}

void FPaddleGoalShow::UpdateWave(double T, double End, double EntryY, bool Active)
{
    if (!Active)
    {
        for (auto Part : {Swell,Foam,Spray}) Part->SetVisibility(false);
        return;
    }
    FMesh Water, White, Drops;
    Breaker(T,End,EntryY,Water,White,Drops);
    Animate(*Swell,Water,FLinearColor(.028f,.42f,.58f));
    Animate(*Foam,White,FLinearColor(.88f,1.62f,1.82f));
    Animate(*Spray,Drops,FLinearColor(1.58f,2.1f,2.35f));
}

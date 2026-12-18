#include "PaddleCourtStyle.h"
#include "PaddleSceneryFinish.h"
#include "PaddleVisuals.h"
#include "Engine/Texture2D.h"

namespace PaddleHumpback
{
    // One skin, in body lengths from the tail stock to the tip of the jaw.
    // Each section sweeps an ellipse between stations. UVs carry the spine
    // coordinate, throat angle, appendage, joint weight and local YZ.
    constexpr double Length = 18500.; // Centimetres
    enum EPart { Body, Flipper, Fluke, Hump, Eye, Nodule };

    struct FStation
    {
        double X, Y, Z, Width, Height;
    };

    static void Sweep(PaddleVisuals::FMesh& Mesh, EPart Part, double Side,
        std::initializer_list<FStation> Stations, int32 Sides, int32 Steps)
    {
        const FStation* Points = Stations.begin();
        const int32 Count = int32(Stations.size())-1;
        const int32 First = Mesh.Vertices.Num();
        const bool Wing = Part==Fluke || Part==Flipper;
        for (int32 I=0; I<=Count*Steps; ++I)
        {
            const int32 K = FMath::Min(I/Steps,Count-1);
            const double T = double(I)/Steps-K;
            const auto Interp = [&](double FStation::*Field)
            {
                const double A = Points[K].*Field, B = Points[K+1].*Field;
                const double In = .5*(B-Points[FMath::Max(K-1,0)].*Field);
                const double Out = .5*(Points[FMath::Min(K+2,Count)].*Field-A);
                return FMath::CubicInterp(A,In,B,Out,T);
            };
            const FVector Center(Interp(&FStation::X),Side*Interp(&FStation::Y),Interp(&FStation::Z));
            const double Span = double(I)/(Count*Steps);
            const FVector Across = Wing ? FVector(-Side,0,0) : FVector(0,1,0);
            const double Width = FMath::Max(.0001,Interp(&FStation::Width));
            const double Height = FMath::Max(.0001,Interp(&FStation::Height));
            for (int32 J=0; J<Sides; ++J)
            {
                const double Angle = UE_TWO_PI*J/Sides;
                const double C = FMath::Cos(Angle), S = FMath::Sin(Angle);
                FVector P = Center + Across*(C*Width) + FVector(0,0,S*Height);
                if (Part==Flipper) P.Z -= .19*(P.X-Center.X);
                if (Part==Fluke && P.X<Center.X)
                    P.X += .003*FMath::Sin(Span*44.)*FMath::Abs(C);
                Mesh.Vertices.Add((P-FVector(.5,0,0))*Length);
                Mesh.Normals.Add(FVector::ZeroVector);
                Mesh.UV0.Emplace(P.X,S);
                Mesh.UV1.Emplace(double(Part),Span);
                Mesh.UV2.Emplace(P.Y,P.Z);
                if (I==0) continue;
                const int32 A=First+(I-1)*Sides+J, B=First+(I-1)*Sides+(J+1)%Sides;
                Mesh.Triangles.Append({A,B,B+Sides,A,B+Sides,A+Sides});
            }
        }
        // Close both ends of each sweep, including the roots of the fins.
        const int32 Last = Mesh.Vertices.Num()-Sides;
        for (int32 J=1; J<Sides-1; ++J)
            Mesh.Triangles.Append({First,First+J+1,First+J,Last,Last+J,Last+J+1});
    }

    static PaddleVisuals::FMesh MakeSkin()
    {
        PaddleVisuals::FMesh Mesh;
        constexpr int32 BodySides = 48;
        Sweep(Mesh,Body,1.,{
            {0,0,.011,.002,.003},{.04,0,.010,.025,.014},{.11,0,.001,.019,.027},
            {.23,0,-.013,.028,.044},{.34,0,-.010,.041,.063},{.46,0,.001,.065,.080},
            {.59,0,.004,.083,.093},{.69,0,.006,.090,.096},{.78,0,.011,.086,.084},
            {.86,0,.017,.075,.065},{.94,0,.022,.050,.042},{.985,0,.027,.026,.023},
            {1,0,.031,.0002,.0002}},BodySides,5);
        // Anchor tubercles to the actual rings so they follow the curvature
        // of the jaw, even where the head tapers sharply at the snout.
        const auto Jaw = [&](int32 Ring)
        {
            return Mesh.Vertices[Ring*BodySides+BodySides/8]/Length+FVector(.5,0,0);
        };
        // Low hooked dorsal fin, swept back from the hump.
        Sweep(Mesh,Hump,1.,{{.256,0,.087,.0003,.0004},{.274,0,.077,.006,.014},
            {.298,0,.064,.012,.021},{.332,0,.052,.017,.020},{.394,0,.049,.008,.003}},16,3);
        for (double Side : {-1.,1.})
        {
            Sweep(Mesh,Fluke,Side,{{.032,0,.011,.016,.009},{.032,.021,.011,.030,.012},
                {.023,.054,.013,.046,.014},{.004,.095,.019,.046,.010},
                {-.023,.14,.012,.028,.006},{-.067,.179,-.003,.0003,.0003}},20,5);
            Sweep(Mesh,Flipper,Side,{{.684,.057,-.014,.033,.016},
                {.662,.095,-.038,.052,.019},{.610,.148,-.078,.048,.014},
                {.535,.207,-.112,.034,.010},{.468,.253,-.132,.021,.006},
                {.405,.274,-.135,.0003,.0003}},20,5);
            auto Bead = [&](EPart Part, double X, double Y, double Z, double R)
            {
                Sweep(Mesh,Part,Side,{{X-R,Y,Z,.0001,.0001},{X,Y,Z,R,R},
                    {X+R,Y,Z,.0001,.0001}},10,3);
            };
            Bead(Eye,.785,.085,.009,.005);
            for (int32 I=0; I<8; ++I)
            {
                const FVector P = Jaw(45+I*2);
                Bead(Nodule,P.X,P.Y,P.Z,.0038-.0015*I/7.);
            }
        }
        // Smooth within each sweep. Separate rings keep the fluke notch and fin roots sharp.
        for (int32 I=0; I<Mesh.Triangles.Num(); I+=3)
        {
            const int32* Index = &Mesh.Triangles[I];
            const FVector A = Mesh.Vertices[Index[0]];
            const FVector N = (Mesh.Vertices[Index[1]]-A).Cross(Mesh.Vertices[Index[2]]-A);
            for (int32 J=0; J<3; ++J) Mesh.Normals[Index[J]]+=N;
        }
        for (FVector& N : Mesh.Normals) N.Normalize();
        return Mesh;
    }
}

void APaddleBlueHour::BuildVenue()
{
    Super::BuildVenue();
    Whale = PaddleVisuals::AddMesh(*this,PaddleHumpback::MakeSkin(),PaddleScenery::WhaleMaterial(),FLinearColor::White);
    Whale->SetBoundsScale(1.35f);
    Skin = CastChecked<UMaterialInstanceDynamic>(Whale->GetMaterial(0));
    Skin->SetTextureParameterValue(TEXT("SkyMap"),CoastMap);
    Skin->SetScalarParameterValue(TEXT("BodyLength"),float(PaddleHumpback::Length));
}

void APaddleBlueHour::ApplyDetail(const FPaddleGraphicsDetail& Detail)
{
    Super::ApplyDetail(Detail);
    PoseWhale();
}

void APaddleBlueHour::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetDetail().Environment>0)
    {
        Passage = FMath::Fmod(Passage+DeltaSeconds,72.);
        PoseWhale();
    }
}

void APaddleBlueHour::PoseWhale()
{
    const int32 Level = GetDetail().Environment;
    const double T = Level ? Passage : 8.;
    // Let the player see the first pass on arrival. The 50 second return
    // through distant water is hidden, including the reset of the spine rig.
    if (T>=22.)
    {
        if (Whale->IsVisible()) Whale->SetVisibility(false);
        return;
    }
    const double Near = FMath::SmoothStep(0.,6.,T);
    const double Turn = FMath::SmoothStep(12.,22.,T);
    const double Fade = FMath::SmoothStep(0.,4.,T)*(1.-FMath::SmoothStep(15.,22.,T));
    // The flukes pass above the near rail from the chase camera. The turn
    // leads up and away from the dome as the head crosses the central bay.
    const FVector Position(22800.-1750.*Near+14800.*Turn,
        -17800.+1080.*T-4500.*Turn,13400.-1600.*Near+5050.*Turn+180.*FMath::Sin(T*.51));
    const FRotator Rotation(1.5+Turn*14.,94.-Near*7.-Turn*74.,-6.+Turn*31.);
    Whale->SetRelativeLocationAndRotation(Position,Rotation);
    Skin->SetVectorParameterValue(TEXT("Stroke"),FLinearColor(float(T),float(Fade),Level==2 ? 1.f : 0.f));
    if (!Whale->IsVisible()) Whale->SetVisibility(true);
}

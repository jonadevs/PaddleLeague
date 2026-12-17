#include "PaddleCourtStyle.h"
#include "PaddleCourtGeometry.h"
#include "PaddleStadiumMaterials.h"

namespace
{
    // An apron of rising meadow hides the flat ground visible on wall runs.
    double Meadow(double Radius, double Angle)
    {
        const double Rise = FMath::SmoothStep(7260.,12100.,Radius);
        return -63. + Rise*(330.+95.*FMath::Sin(11.*Angle)+65.*FMath::Cos(23.*Angle));
    }
}

// Each detail level adds whole trees. Vary the height envelope in groups,
// keeping a short, broken tree line in both goal sightlines.
void APaddleStadiumSample::BuildTreeLine(double InnerRadius)
{
    PaddleVisuals::FMesh Trees[3], Trunks[3];
    FRandomStream Random(728);
    for (int32 I=0; I<PaddleStadium::TreeCount; ++I)
    {
        const auto Site = PaddleStadium::TreeSite(I,InnerRadius);
        const double A = Site.X, Radius = Site.Y;
        const double Grove = .5+.27*FMath::Sin(13*A)+.23*FMath::Cos(29*A);
        const double Shoulder = FMath::SmoothStep(.11,.38,FMath::Abs(FMath::Sin(A)));
        const double H = Random.FRandRange(550.f,1220.f)*(.53+.52*Grove)*(.62+.52*Shoulder);
        const FVector Base(Radius*FMath::Cos(A),Radius*FMath::Sin(A),Meadow(Radius,A)-14.);
        const double Spread = FMath::Min(224.,H*Random.FRandRange(.126f,.207f));
        const double Skirt = Random.FRandRange(.085f,.21f);
        const double Droop = Random.FRandRange(.027f,.073f);
        const int32 Layer = I%3;
        auto& Mesh = Trees[Layer];
        const bool bNear = Radius<9800.;
        const int32 Tiers = bNear ? 9 : 6, Points = bNear ? 22 : 14;
        // Trunks and boughs are part of the same visibility group.
        Trunks[Layer].AddBox(Base+FVector(0,0,.17*H),FQuat::Identity,FVector(.013,.013,.18)*H);
        for (int32 Tier=0; Tier<Tiers; ++Tier)
        {
            const double T = double(Tier)/Tiers;
            const double Z = Skirt+(1.-Skirt)*T;
            const FVector Tip = Base+FVector(0,0,H*FMath::Min(1.,Z+(1.-Z)*.22+.12));
            FVector First = Base, Previous = Base;
            for (int32 J=0; J<=Points; ++J)
            {
                const double Angle = J*UE_TWO_PI/Points+Tier*2.39+A;
                const double R = Spread*FMath::Pow(1.-T,.74)*(J%2 ? .59 : 1.)*Random.FRandRange(.81f,1.14f);
                const double Dip = (J%2 ? -.02 : Droop)*(1.-T)+Random.FRandRange(-.024f,.024f);
                const FVector Point = J==Points ? First : Base+FVector(R*FMath::Cos(Angle),R*FMath::Sin(Angle),H*(Z-Dip));
                if (!J) First = Point;
                else Mesh.AddTriangle(Previous,Point,Tip);
                Previous = Point;
            }
        }
    }
    const FColor Shades[] = {{26,63,59}, {51,84,66}, {72,101,70}};
    for (int32 I=0; I<3; ++I)
    {
        auto* Part = PaddleVisuals::AddMesh(*this,Trees[I],ColorMaterial,FLinearColor::FromSRGBColor(Shades[I]));
        Trunks[I].WriteTo(*Part,false,1);
        PaddleVisuals::SetColor(*Part,ColorMaterial,FLinearColor::FromSRGBColor(FColor(73,57,43)),1);
        Forest.Add(Part);
    }
}

void APaddleStadiumSample::BuildVenue()
{
    Super::BuildVenue();
    PaddleVisuals::FMesh MeadowMesh;
    auto GrassPoint = [](int32 I, int32 Ring)
    {
        const double A = I*UE_TWO_PI/192;
        const double R = 7260.+Ring*450.;
        return FVector(R*FMath::Cos(A),R*FMath::Sin(A),Meadow(R,A));
    };
    for (int32 I=0; I<192; ++I)
    for (int32 Ring=0; Ring<16; ++Ring)
        MeadowMesh.AddFace(GrassPoint(I,Ring),GrassPoint(I,Ring+1),GrassPoint(I+1,Ring+1),GrassPoint(I+1,Ring));
    PaddleVisuals::AddMesh(*this,MeadowMesh,PaddleStadium::Material(PaddleStadium::EFinish::Meadow),FLinearColor::FromSRGBColor(FColor(62,95,63)));
}

void APaddleStadiumSample::BuildPads()
{
    using namespace PaddleStadium;
    using PaddleVisuals::FMesh;
    FMesh Rubber, Alloy, Recess, Engraving;
    for (const auto& Spot : PaddleCourtGeometry::BoostPadLayout())
    {
        const double Radius = PadRadius(Spot.bLarge);
        const FVector Origin(Spot.Position,0.);
        FMesh Amber, Lens;
        constexpr int32 Segments = 64;
        for (int32 I=0; I<Segments; ++I)
        {
            auto Axis = [](int32 K)
            {
                const double Angle = K*UE_TWO_PI/Segments;
                return FVector(FMath::Cos(Angle),FMath::Sin(Angle),0);
            };
            const FVector A = Axis(I), B = Axis(I+1);
            // Revolve the profile from the grass towards the centre. The
            // radiused lip and undercut catch highlights at chase height.
            auto Band = [&](FMesh& Mesh, double Outer, double From, double Inner, double To)
            {
                const FVector P = Origin+FVector(0,0,From), Q = Origin+FVector(0,0,To);
                if (Inner==0.) Mesh.AddTriangle(P+A*Outer,P+B*Outer,Q);
                else Mesh.AddFace(P+A*Outer,P+B*Outer,Q+B*Inner,Q+A*Inner);
            };
            Band(Rubber,Radius,0,Radius-2,3);
            Band(Rubber,Radius-2,3,Radius-6,5);
            Band(Alloy,Radius-6,5,Radius-9,6.6);
            Band(Alloy,Radius-9,6.6,Radius-14,6.8);
            Band(Alloy,Radius-14,6.8,Radius-16,5.6);
            Band(Recess,Radius-16,5.6,Radius-19,3.8);
            Band(Rubber,Radius-19,3.8,0,3.8);
            if (I%8==0) Band(Engraving,Radius-9,6.91,Radius-14,6.91);
            // Satin grooves are visible even when the light is out.
            if (I%16>=2 && I%16<14)
            {
                Band(Recess,Radius-34,4.0,Radius-41,4.0);
                Band(Engraving,Radius-34,4.1,Radius-35.5,4.1);
            }
            Band(Amber,Radius-20,4.2,Radius-22,5.2);
            Band(Lens,Radius-22,5.2,Radius-27,5.2);
            Band(Amber,Radius-27,5.2,Radius-29,4.2);
            if (Spot.bLarge)
            {
                Band(Alloy,99,4,94,5);
                Band(Amber,90,4.3,78,4.3);
                Band(Lens,87,4.6,82,4.6);
                Band(Recess,65,4,55,7);
                Band(Amber,52,7,43,9);
                // Suspended rounded beacon with a pale glass waist.
                for (int32 J=-8; J<8; ++J)
                {
                    const double U = J*UE_PI/16, V = (J+1)*UE_PI/16;
                    const double R0 = J==-8 ? 0. : 39.*FMath::Cos(U);
                    const double R1 = J==7 ? 0. : 39.*FMath::Cos(V);
                    auto& Shell = J==-1 || J==0 ? Lens : Amber;
                    if (J==-8)
                    {
                        const FVector Edge = Origin+FVector(0,0,71.+39.*FMath::Sin(V));
                        Shell.AddTriangle(Origin+FVector(0,0,32.),Edge+B*R1,Edge+A*R1);
                    }
                    else Band(Shell,R0,71.+39.*FMath::Sin(U),R1,71.+39.*FMath::Sin(V));
                }
            }
            else
            {
                Band(Alloy,48,4.,44,5.8);
                Band(Amber,43,5.6,35,9);
                Band(Lens,35,9,30,10.6);
                Band(Amber,30,10.6,27,11.3);
                Band(Lens,27,11.3,17,13.4);
                Band(Lens,17,13.4,0,14.);
            }
        }
        auto* Glass = Material(EFinish::Lens);
        auto* Indicator = PaddleVisuals::AddMesh(*this,Amber,Glass,FLinearColor(1.58f,.39f,.016f));
        Lens.WriteTo(*Indicator,false,1);
        PaddleVisuals::SetColor(*Indicator,Glass,FLinearColor(2.45f,1.24f,.24f),1);
        RegisterPadIndicator(Indicator);
    }
    auto Part = [&](const FMesh& Mesh, EFinish Finish, FColor Color)
    {
        PaddleVisuals::AddMesh(*this,Mesh,Material(Finish),FLinearColor::FromSRGBColor(Color));
    };
    Part(Rubber,EFinish::Rubber,{45,52,55});
    Part(Alloy,EFinish::Metal,{172,162,136});
    Part(Recess,EFinish::Rubber,{23,27,34});
    Part(Engraving,EFinish::Metal,{66,64,59});
}

#include "PaddleCourtStyle.h"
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

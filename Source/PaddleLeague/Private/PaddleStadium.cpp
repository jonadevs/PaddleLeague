#include "PaddleCourtStyle.h"
#include "Engine/World.h"

namespace
{
    const FVector2D Lodge(8880,3860);
    const FVector2D Annex(10040,5880);
    // One section per finish, shared by every building along the tree line.
    enum EFinish { Timber, Cedar, Slate, Plaster, Glass, Red, Cream, Brass, FinishCount };
    const FColor Finishes[FinishCount] = {
        {80,45,33}, {165,89,48}, {47,61,73}, {229,206,169},
        {64,104,126}, {206,32,34}, {255,244,218}, {246,170,77}
    };

    struct FScenery
    {
        PaddleVisuals::FMesh Parts[FinishCount];

        void Beam(EFinish Finish, FVector A, FVector B, double HalfWidth, double HalfHeight)
        {
            const FVector Span = B-A;
            Parts[Finish].AddBox((A+B)*.5,Span.Rotation().Quaternion(),{Span.Size()*.5,HalfWidth,HalfHeight});
        }

        UProceduralMeshComponent* Build(AActor& Owner, UMaterialInterface* Material) const
        {
            UProceduralMeshComponent* Mesh = nullptr;
            int32 Slot = 0;
            for (int32 I=0; I<FinishCount; ++I)
            {
                if (Parts[I].Vertices.IsEmpty()) continue;
                const auto Tint = FLinearColor::FromSRGBColor(Finishes[I]);
                if (!Mesh) Mesh = PaddleVisuals::AddMesh(Owner,Parts[I],Material,Tint);
                else
                {
                    Parts[I].WriteTo(*Mesh,false,Slot);
                    PaddleVisuals::SetColor(*Mesh,Material,Tint,Slot);
                }
                ++Slot;
            }
            return Mesh;
        }

        // Slate spire, timber belfry and clock above the smaller inns.
        void ClockTower(FVector Origin, double Yaw)
        {
            const FQuat Facing(FVector::UpVector,Yaw);
            auto P = [&](double X, double Y, double Z)
            {
                return Origin + Facing.RotateVector({X,Y,Z});
            };
            Parts[Plaster].AddBox(P(0,0,524),Facing,{225,225,566});
            Parts[Timber].AddBox(P(0,0,1200),Facing,{238,238,116});
            Parts[Slate].AddBox(P(0,0,1316),Facing,{285,285,22});
            for (double S : {-1.,1.})
            {
                Parts[Slate].AddTriangle(P(285*S,285*S,1336),P(-285*S,285*S,1336),P(0,0,1900));
                Parts[Slate].AddTriangle(P(285*S,-285*S,1336),P(285*S,285*S,1336),P(0,0,1900));
                for (int32 I=-1; I<=1; ++I)
                {
                    Parts[Slate].AddBox(P(I*119.,S*240,1205),Facing,{36,6,76});
                    Parts[Slate].AddBox(P(S*240,I*119.,1205),Facing,{6,36,76});
                }
            }
            Parts[Brass].AddBox(P(0,0,1910),Facing,{14,14,54});
            for (int32 I=0; I<24; ++I)
            {
                const double A = I*UE_TWO_PI/24, B = (I+1)*UE_TWO_PI/24;
                auto Dial = [&](double Angle) { return P(140*FMath::Cos(Angle),-229,859+140*FMath::Sin(Angle)); };
                Parts[Slate].AddTriangle(P(0,-229,859),Dial(A),Dial(B));
            }
            Beam(Cream,P(-68,-240,909),P(0,-240,859),12,12);
            Beam(Cream,P(0,-240,859),P(90,-240,924),10,10);
        }

        // Local +X runs along the balcony. The eaves project past the balcony
        // and the foundation extends down to the valley floor.
        void Chalet(FVector Origin, double Yaw, double Scale, bool bLodge)
        {
            const FQuat Facing(FVector::UpVector,Yaw);
            auto Point = [&](double X, double Y, double Z)
            {
                return Origin + Facing.RotateVector(FVector(X,Y,Z)*Scale);
            };
            auto Box = [&](EFinish Finish, FVector Center, FVector Half)
            {
                Parts[Finish].AddBox(Point(Center.X,Center.Y,Center.Z), Facing, Half*Scale);
            };
            Box(Plaster,{0,0,132},{620,475,238});
            Box(bLodge ? Cedar : Timber,{0,0,675},{620,475,305});
            for (double Sign : {-1.,1.})
            {
                const double Y = Sign*475;
                Parts[Timber].AddTriangle(Point(Sign*620,Y,980),Point(-Sign*620,Y,980),Point(0,Y,1290));
                const FVector Ridge = Point(0,-50,1300);
                const FVector Eave = Point(Sign*765,-50,917.5);
                Beam(Slate,Ridge,Eave,636*Scale,28*Scale);
                Beam(Cream,Point(0,-688,1300),Point(Sign*765,-688,917.5),9*Scale,15*Scale);
                Box(Timber,{Sign*756,-50,901},{17,637,34});
                if (Sign>0 || bLodge)
                {
                    Box(Plaster,{Sign*320,130,1145},{60,60,220});
                    Box(Slate,{Sign*320,130,1370},{75,75,18});
                }
            }
            for (int32 Floor=0; Floor<3; ++Floor)
            {
                const double Z = 198+Floor*304;
                for (int32 Bay=-2; Bay<=2; ++Bay)
                {
                    const double X = Bay*240.;
                    Box(Cream,{X,-482,Z},{65,9,92});
                    Box((Bay+Floor)%3 ? Glass : Brass,{X,-494,Z},{50,6,74});
                    Box(Cream,{X,-502,Z},{6,5,75});
                    for (double S : {-1.,1.})
                        Box(bLodge ? Red : Cedar,{X+S*90,-484,Z},{21,10,90});
                }
                if (!Floor) continue;
                Box(Timber,{0,-555,Z-134},{658,104,17});
                Box(Cedar,{0,-650,Z-32},{656,13,12});
                for (int32 I=-16; I<=16; ++I)
                    Box(Timber,{I*39.,-648,Z-79},{13,10,45});
                for (int32 I=-2; I<=2; ++I)
                    Box(Red,{I*240.,-670,Z-46},{78,17,17});
            }
            Box(Timber,{0,-498,138},{81,30,142});
            Box(Cream,{0,-485,1110},{57,13,60});
            Box(Glass,{0,-500,1110},{40,6,43});
        }
    };

    // An apron of rising meadow hides the flat ground visible on wall runs.
    double Meadow(double Radius, double Angle)
    {
        const double Rise = FMath::SmoothStep(7260.,12100.,Radius);
        return -63. + Rise*(330.+95.*FMath::Sin(11.*Angle)+65.*FMath::Cos(23.*Angle));
    }

    // The two tracks follow the same sag. Use this curve for both the static
    // cable spans and the moving grips so there is no drift between them.
    FVector LiftPoint(double T, double Track)
    {
        return FVector(-11700.+23400.*T,9900.+Track*265.,2350.+2050.*T-2200.*T*(1.-T));
    }
}

// Plant entire firs at each detail level, keeping the clearings around the
// chalets open even when the outer rows of trees are visible.
void APaddleStadiumSample::BuildTreeLine(double InnerRadius)
{
    PaddleVisuals::FMesh Trees[3];
    FRandomStream Random(728);
    for (int32 I=0; I<890; ++I)
    {
        const double Angle = Random.FRandRange(-UE_PI,UE_PI);
        const double Distance = Random.FRandRange(InnerRadius,12270.);
        const FVector Base(Distance*FMath::Cos(Angle),Distance*FMath::Sin(Angle),Meadow(Distance,Angle)-19.);
        const double X = FMath::Abs(Base.X), Y = FMath::Abs(Base.Y);
        if ((FMath::Abs(X-Lodge.X)<1040 && FMath::Abs(Y-Lodge.Y)<1080)
            || (FMath::Abs(X-Annex.X)<1060 && FMath::Abs(Y-Annex.Y)<1040)) continue;
        const double Clearing = FMath::SmoothStep(.08,.24,FMath::Abs(Y/FMath::Max(1.,X)-.48));
        const double Height = Random.FRandRange(515.f,1260.f)*(X<10500 ? .40+.60*Clearing : 1.);
        const int32 Layer = I%3;
        auto& Mesh = Trees[Layer];
        Mesh.AddBox(Base+FVector(0,0,.13*Height),FQuat::Identity,FVector(.015,.015,.13)*Height);
        const double Width = FMath::Min(246.,Random.FRandRange(.115f,.19f)*Height);
        for (int32 Tier=0; Tier<8; ++Tier)
        {
            // Alternating long and short boughs break up each skirt. Offset
            // successive tiers so the gaps reveal shadowed branches below.
            const double T = Tier/8.;
            const FVector Tip = Base + FVector(0,0,(.37+.72*T)*Height);
            FVector First = Base, Previous = Base;
            for (int32 J=0; J<=18; ++J)
            {
                const double A = J*UE_TWO_PI/18 + Tier*.37;
                const double R = Width*(1.-T*.86)*(J%2 ? .56 : 1.)*Random.FRandRange(.79f,1.14f);
                const FVector Point = J==18 ? First : Base + FVector(R*FMath::Cos(A),R*FMath::Sin(A),
                    (.095+.85*T+(J%2 ? .06 : 0.)+Random.FRandRange(-.038f,.038f))*Height);
                if (J==0) First = Point;
                else Mesh.AddTriangle(Previous,Point,Tip);
                Previous = Point;
            }
        }
    }
    const FColor Shades[] = {{26,63,59}, {51,84,66}, {72,101,70}};
    for (int32 I=0; I<3; ++I)
        Forest.Add(PaddleVisuals::AddMesh(*this,Trees[I],ColorMaterial,FLinearColor::FromSRGBColor(Shades[I])));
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
    PaddleVisuals::AddMesh(*this,MeadowMesh,ColorMaterial,FLinearColor::FromSRGBColor(FColor(62,95,63)));

    FScenery Village;
    for (double End : {-1.,1.})
    for (double Side : {-1.,1.})
    {
        const double Yaw = -End*UE_HALF_PI + End*Side*.39;
        auto Site = [&](FVector2D XY)
        {
            const double X = End*XY.X, Y = Side*XY.Y;
            return FVector(X,Y,Meadow(XY.Size(),FMath::Atan2(Y,X))-48.);
        };
        Village.Chalet(Site(Lodge),Yaw,Side==End ? 1.01 : .83,Side==End);
        if (Side==End) Village.Chalet(Site(Annex),Yaw+.18,.69,false);
        else Village.ClockTower(Site(Annex),Yaw);
    }

    for (double Track : {-1.,1.})
    {
        for (int32 I=0; I<36; ++I)
            Village.Beam(Slate,LiftPoint(I/36.,Track),LiftPoint((I+1)/36.,Track),5.,5.);
        const auto Top = LiftPoint(Track>0 ? 1. : 0.,0.);
        for (double S : {-1.,1.})
        {
            const auto Foot = FVector(Top.X,Top.Y+S*390.,-65.);
            Village.Beam(Slate,Foot,Top+FVector(0,S*145.,0),28,28);
            for (int32 I=0; I<6; ++I)
            {
                const double T = I/6.;
                Village.Beam(Slate,Top+FVector(0,S*(145.+245.*T),-Top.Z*T),
                    Top+FVector(0,-S*(145.+245.*(T+1./6.)),-Top.Z*(T+1./6.)),12,12);
            }
        }
        Village.Parts[Slate].AddBox(Top,FQuat::Identity,{95,358,37});
    }
    Village.Build(*this,ColorMaterial);

    FScenery Cabin;
    auto Box = [&](EFinish Finish, FVector Center, FVector Half)
    {
        Cabin.Parts[Finish].AddBox(Center,FQuat::Identity,Half);
    };
    Box(Slate,{0,0,0},{56,15,12});
    Box(Slate,{0,0,-88},{12,12,88});
    Box(Cream,{0,0,-182},{203,133,14});
    Box(Glass,{0,0,-265},{183,115,70});
    for (int32 I=-2; I<=2; ++I)
        Box(Slate,{I*90.,0,-265},{7,121,73});
    Box(Red,{0,0,-399},{192,126,69});
    Box(Slate,{0,0,-476},{168,116,10});
    for (double S : {-1.,1.})
    {
        Box(Cream,{0,S*128.,-399},{44,3,14});
        Box(Cream,{0,S*128.,-399},{14,3,44});
    }
    for (int32 I=0; I<2; ++I) Gondolas.Add(Cabin.Build(*this,ColorMaterial));
}

void APaddleStadiumSample::PositionLift(double Time)
{
    const double Travel = .5 + .47*FMath::Sin(Time*.069+.82);
    for (int32 I=0; I<Gondolas.Num(); ++I)
        Gondolas[I]->SetRelativeLocation(LiftPoint(I ? Travel : 1.-Travel,I ? 1. : -1.));
}

void APaddleStadiumSample::ApplyDetail(const FPaddleGraphicsDetail& Detail)
{
    Super::ApplyDetail(Detail);
    PositionLift(Detail.Environment==2 ? GetWorld()->GetTimeSeconds() : 0.);
}

void APaddleStadiumSample::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetDetail().Environment==2) PositionLift(GetWorld()->GetTimeSeconds());
}

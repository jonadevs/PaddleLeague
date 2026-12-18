#include "PaddleVenue.h"
#include "PaddleCourtStyle.h"
#include "PaddleGoalShow.h"
#include "Components/PointLightComponent.h"

namespace
{
    struct FKilnPlacement
    {
        explicit FKilnPlacement(int32 Index)
            : Base(Index*3480.,-7340.,419.), Scale(1.-Index*.117) {}
        FVector Base;
        double Scale;
        // The mouth stands proud of the dome so the firebox behind it clears the kiln wall.
        static constexpr double Firebox = 148.;
        FVector Door() const { return Base+Scale*FVector(0,1430,324); }
        FVector Stack() const { return Base+Scale*FVector(0,0,2220); }
    };
}

void PaddleVenue::FScene::Kiln()
{
    const C Stone(196,145,113), Stucco(242,186,134), Brick(143,63,46), Deep(80,48,54),
        Coal(255,91,16), Honey(255,175,59), Olive(94,103,54);
    // A quad that faces Toward, whichever order its corners arrive in.
    auto Panel = [&](C Tint, V A, V B, V E, V F, V Toward)
    {
        auto& Mesh = Parts.FindOrAdd(Tint);
        if ((((B-A)^(E-A))|Toward) >= 0) Mesh.AddFace(A,B,E,F);
        else Mesh.AddFace(F,E,B,A);
    };
    Box({-1650,0,-682},{17800,18200,1320},Stone);
    for (int I=0; I<4; ++I)
    {
        Box({0,-7240.-I*490,29.+I*102},{13100,3540,194},I%2 ? Stone : Stucco);
        const double Level = 470.+I*580;
        Box({-4900,-10800.-I*1800,Level-1870},{29500,4480,3740},Stone);
        for (int J=-10; J<=9; ++J)
        {
            const V Tree(J*1490.-4900,-10350.-I*1800,Level);
            Round(Tree,{1410,1540,716.+Jitter(273)},(J+I)%3 ? Olive : Leaf);
            if ((J+I)%4==0) Round(Tree+1100*Z,{285,279,1370},Pine);
        }
    }
    // The village steps down into olive groves on all sides of the square.
    Box({0,0,-5820},{238000,238000,4100},C(88,78,94));
    for (int I=0; I<127; ++I)
    {
        const double A = I*2.4;
        const V R = Radial(A);
        const V P = R*(16100+Jitter(3770))+V(-1120,0,-4160);
        const double H = 2820-1510*R.Y+Jitter(660);
        Round(P,{4780,4810,H},I%2 ? Olive : C(107,89,82),11);
        const V Top = P+H*Z;
        if (I%4==0)
        {
            Box(Top+310*Z,{1220,1620,1090},Stone);
            for (double D : {-1.,1.})
                Box(Top+D*321*X+865*Z,{725,1730,118},Brick,FRotator(-19*D,0,0));
        }
        else Round(Top+532*Z,{211,202,1050+Jitter(421)},Pine);
    }
    for (int I=-7; I<=7; ++I)
    {
        const V P(6220,I*1170.,-23);
        if (FMath::Abs(I)==3) Pot(P,182,true);
        if (FMath::Abs(I)>=4) continue;
        Box(P+835*X+38*Z,{116,1175,112},Stucco);
        Box(P+835*X+190*Z,{136,124,413},Stone);
        Beam(P+835*X-584*Y+391*Z,P+835*X+584*Y+391*Z,65,Stucco);
    }
    // Wood-fired beehive kilns. The arch is a ring of individual wedge bricks.
    for (int I=-1; I<=1; ++I)
    {
        const FKilnPlacement KilnSite(I);
        const V P = KilnSite.Base;
        const double S = KilnSite.Scale;
        auto Tier = [&](double A,double B,double R,double T,C Tint)
        {
            Lathe(P+A*S*Z,P+B*S*Z,R*S,T*S,Tint,28);
        };
        Tier(-80,770,1280,1170,Clay);
        Tier(770,1220,1170,968,Clay);
        Tier(1220,1820,968,401,Clay);
        Tier(1820,2090,401,267,Brick);
        Tier(2080,2180,335,335,Clay);
        Tier(2180,2220,255,255,Deep);
        for (int J=0; J<4; ++J)
            Tier(70+J*211,88+J*211,1279-30*J,1277-30*J,Brick);
        const V Door = KilnSite.Door();
        const V Back = Door-FKilnPlacement::Firebox*S*Y;
        // An open collar: a front ring and an inward-facing lining around a real firebox.
        Lathe(Door,Door-450*Y,521*S,521*S,Deep,32,false);
        for (int K=0; K<32; ++K)
        {
            const V A = X*FMath::Cos(K*UE_TWO_PI/32)+Z*FMath::Sin(K*UE_TWO_PI/32);
            const V B = X*FMath::Cos((K+1)*UE_TWO_PI/32)+Z*FMath::Sin((K+1)*UE_TWO_PI/32);
            Panel(Deep,Door+521*S*A,Door+521*S*B,Door+411*S*B,Door+411*S*A,Y);
            Panel(C(74,33,32),Door+411*S*A,Door+411*S*B,Back+411*S*B,Back+411*S*A,-(A+B));
        }
        // Warm firebrick at the back and a dark sooty crown.
        Lathe(Back,Back-6*Y,411*S,411*S,C(47,25,30),32);
        // The coals light the lower bricks more than the crown of the arch.
        for (int Ring=0; Ring<5; ++Ring)
        {
            const V Centre = Back+(1.+2.*Ring)*Y-29.*Ring*S*Z;
            const double R = (352.-Ring*36.)*S;
            Lights.Lathe(Centre,Centre+Y,R,R,C(56+Ring*20,13+Ring*6,10),32);
        }
        // A flat hearth inside the mouth carries the logs, coals and flames.
        // It fills the bottom of the round mouth, so its front reads as a sill.
        Box(Door+S*V(0,-75,-360),S*V(540,142,120),C(96,44,38));
        for (int J=-7; J<=7; ++J)
        {
            const double A = J*.212;
            const V Paver = Door+S*V(389*FMath::Sin(A),28,389*FMath::Cos(A));
            Box(Paver,V(74,49,60)*S,J%2 ? Brick : C(168,72,32),FRotator(-A*57.29578,0,0));
        }
        for (int J=0; J<13; ++J)
        {
            const double A = (J-6)*.24166;
            Box(Door+(516*S*Z).RotateAngleAxis(A*57.29578,Y),V(121,285,182)*S,J%2 ? Brick : Stone,
                FRotator(-A*57.29578,0,0));
        }
        // Layers of curved tongues rise from the logs inside the firebox.
        // Generate sections in parallel planes so each ribbon curls to a tip.
        for (int Layer=0; Layer<3; ++Layer)
        for (int J=-3; J<=3; ++J)
        {
            const double X0 = J*66.+Jitter(15);
            const double H = (450.-93.*Layer-41.*FMath::Abs(J)+Jitter(66))*S;
            const double Bend = Jitter(44);
            const double Phase = Jitter(3.);
            const V Root = Door+S*V(X0,-122+Layer*36.,-288.+Jitter(10));
            auto Point = [&](double T, double Side)
            {
                const double Width = S*(78.-Layer*11.)*FMath::Pow(1.-T,.66)*(.76+.24*FMath::Sin(9*T+Phase));
                return Root + X*(Side*Width+T*(Bend+33*FMath::Sin(7*T+Phase))) + Z*(H*T);
            };
            auto& Mesh = Flames.Parts.FindOrAdd(Layer == 0 ? Coal : Layer == 1 ? Honey : C(255,230,136));
            for (int K=0; K<9; ++K)
            {
                const double A=K*.1, B=A+.1;
                Mesh.AddFace(Point(A,-1),Point(B,-1),Point(B,1),Point(A,1));
            }
            Mesh.AddTriangle(Point(.9,-1),Point(1.,0),Point(.9,1));
        }
        // Split logs on the hearth, glowing coals between them and a low iron fender at the front.
        const C Bark(74,44,35);
        Lathe(Door+S*V(-235,-50,-274),Door+S*V(235,-60,-274),26*S,24*S,Walnut,8);
        Lathe(Door+S*V(-215,-108,-274),Door+S*V(225,-98,-274),25*S,25*S,Bark,8);
        Lathe(Door+S*V(-160,-122,-230),Door+S*V(130,-34,-238),23*S,21*S,Walnut,8);
        for (int J=-6; J<=6; ++J)
        {
            const V Ember = Door+S*V(J*34.,-80+Jitter(40),-296.+Jitter(4));
            Lights.Round(Ember,S*V(30,20,14),J%2 ? Coal : Honey,7);
        }
        Beam(Door+S*V(-262,-14,-282),Door+S*V(262,-14,-282),30*S,Iron);
        for (int J=-2; J<=2; ++J)
        {
            const V Bar = Door+S*V(110.*J,-14,-300);
            Beam(Bar,Bar+S*Z*(104+J%2*22),18*S,Iron);
        }
        for (double D : {-1.,1.}) Pot(P+D*1480*X+1010*Y-191*Z,125,true);
    }
    auto Vessel = [&](V P,double R,C Glaze)
    {
        Lathe(P,P+.96*R*Z,.46*R,R,Glaze);
        Lathe(P+.96*R*Z,P+1.69*R*Z,R,.43*R,Glaze);
        Lathe(P+1.69*R*Z,P+2.*R*Z,.43*R,.56*R,Glaze);
        Lathe(P+2.*R*Z,P+2.03*R*Z,.4*R,.4*R,Deep);
    };
    // Two open workshops, shelves of pots and a vine-covered loggia.
    for (double D : {-1.,1.})
    {
        const V P(4260*D,5610,-18);
        Box(P+1590*Y+1170*Z,{4910,280,2350},Stucco);
        Box(P+1590*Y+2480*Z,{4910,281,546},Stone);
        for (double L : {-1.,1.})
        {
            Box(P+2400*L*X+877*Y+1144*Z,{183,1700,2290},Stucco);
            Pot(P+2570*L*X-288*Y,146,true);
        }
        Box(P+740*Y+1035*Z,{5130,2140,127},Stucco);
        Rail(P-2500*X-274*Y+1104*Z,P+2500*X-274*Y+1104*Z,215,Iron,42);
        for (int J=-2; J<=2; ++J)
        {
            const V Post = P+J*1190*X;
            Box(Post+1200*Z,{183,198,2410},Stone);
            for (double H : {150.,873.,2050.}) Box(Post+H*Z,{246,243,103},Stucco);
            if (J==2) continue;
            const V Bay = Post+597*X;
            for (int K=-5; K<=5; ++K)
            {
                const double H = 122.+304*FMath::Square(K*.18);
                Box(Bay+K*96*X+(1050-H*.5)*Z,{99,183,H},Stucco);
            }
            Lights.Ball(Bay+430*Y+728*Z,64,Honey);
            for (int L=0; L<3; ++L)
            {
                V Shelf = Bay+1050*Y+(42.+L*290)*Z;
                Box(Shelf,{1130,333,37},Walnut);
                for (int K=-2; K<=2; ++K)
                    Vessel(Shelf+200*K*X+20*Z,83+Jitter(17),K==L ? Sea : K%2 ? Linen : Clay);
            }
            Watch(Bay-118*Y+1103*Z,-Y,1.86,true);
            if (J%2) Watch(Bay-205*X+10*Y+1103*Z,-Y,1.73,true);
        }
        for (int J=-23; J<=23; ++J)
        {
            const V Eave = P+J*116*X-485*Y+2190*Z;
            Lathe(Eave,Eave+2440*Y+719*Z,83,83,J%3 ? Clay : Brick,8);
            Round(Eave-129*Z,{188,194,163+Jitter(127)},J%2 ? Olive : Leaf);
            if (J%4==0) Round(Eave-368*Z,{72,78,144},C(140,46,87));
        }
    }
    // Hilltop houses, tile roofs, olive trees and narrow cypresses.
    for (int I=0; I<29; ++I)
    {
        V P(-13300.+I*832,-10070-Jitter(960),628+Jitter(387));
        const double H = 1500+Jitter(650);
        Box(P+H*.5*Z-461*Z,{1590,1780,H+922},I%2 ? Stone : Stucco);
        for (double D : {-1.,1.})
        {
            Box(P+419*D*Y+(H+75)*Z,{1790,1040,142},Brick,FRotator(0,0,21*D));
            Box(P+321*D*X+899*Y+(H-520)*Z,{239,46,422},I%3 ? Deep : Honey);
        }
        if (I%2) Round(P+840*X+740*Y+1350*Z,{269,267,1960},Pine);
    }
    for (int I=-3; I<=3; ++I)
    {
        const V P(-8260,I*1970.,-19);
        Lathe(P,P+1100*Z+184*X,149,67,Walnut);
        for (int J=0; J<7; ++J)
            Round(P+1240*Z+526*Radial(J*2.4)+Jitter(255)*Z,{639,572,487},J%3 ? Olive : Leaf);
        Pot(P+886*X,159,true);
        if (I%2) Watch(P+1060*X+313*Y,X,1.93,true);
    }
    for (int I=-14; I<=14; ++I)
    {
        if (I%5 && I%5!=1) Watch({I*398.,-5516,124},Y,1.86);
        if (I%4==0) Pot({I*430.,-5050,-20},132,true);
    }
}

namespace
{
    void Stoking(const FKilnPlacement& Kiln, double Age, double Heat,
        PaddleVisuals::FMesh& Mouth, PaddleVisuals::FMesh& Sparks)
    {
        // A second bank of flame inside the firebox, behind the iron fender. Shorter outer
        // tongues follow the arch and leave the original coal bed visible as they die.
        for (int32 J=-4; J<=4; ++J)
        {
            const double Phase = Age*18.+J*2.7;
            const auto Point = [&](double U, double Side)
            {
                const double Width = (1.-U)*65.*(1.+.14*FMath::Sin(Phase+U*7.));
                const double Rise = Heat*(530.-J*J*13.+43.*FMath::Cos(Phase));
                return Kiln.Door()+Kiln.Scale*FVector(J*52.+Side*Width+U*37.*FMath::Sin(Phase+U*4.),
                    -40.+J*2.,-292.+U*Rise);
            };
            for (int32 K=0; K<8; ++K)
            {
                const double A=K*.125, B=A+.125;
                Mouth.AddFace(Point(A,-1.),Point(B,-1.),Point(B,1.),Point(A,1.));
            }
        }
        FRandomStream Random(149);
        for (int32 I=0; I<88; ++I)
        {
            const double T = FMath::Max(0.,Age-Random.FRandRange(.05f,.32f));
            const double Speed = Random.FRandRange(1500.f,4150.f);
            const FVector Velocity(Random.FRandRange(-1350.f,1350.f),Random.FRandRange(-530.f,530.f),Speed);
            const FVector P = Kiln.Stack()+Kiln.Scale*(PaddleVenue::Radial(I*2.4)*155.+T*Velocity+FVector(235.*T*T,0,-2530.*T*T));
            const FVector V = Velocity+FVector(470.*T,0,-5060.*T);
            const double Size = Random.FRandRange(6.f,18.f)*FMath::SmoothStep(0.,.04,T)*(1.-FMath::SmoothStep(.38,.76,T));
            Sparks.AddBox(P,V.Rotation().Quaternion(),FVector(3.2*Size,Size,Size));
        }
    }
}

void FPaddleGoalShow::BuildFires(APaddleCourtStyle& Court, UMaterialInterface* Glow)
{
    for (int32 I=-1; I<=1; ++I)
    {
        const FKilnPlacement Kiln(I);
        PaddleVisuals::FMesh Mouth, Sparks;
        Stoking(Kiln,.32,1.,Mouth,Sparks);
        auto& Fire = Fires.AddDefaulted_GetRef();
        Fire.Mouth = PaddleVisuals::AddMesh(Court,Mouth,Glow,FLinearColor::Black);
        Fire.Sparks = PaddleVisuals::AddMesh(Court,Sparks,Glow,FLinearColor::Black);
        Fire.Mouth->SetVisibility(false);
        Fire.Sparks->SetVisibility(false);
        auto* Light = NewObject<UPointLightComponent>(&Court);
        Court.AddInstanceComponent(Light);
        Light->SetupAttachment(Court.GetRootComponent());
        Light->SetRelativeLocation(Kiln.Door()+FVector(0,410,80));
        Light->SetCastShadows(false);
        Light->bUseInverseSquaredFalloff = false;
        Light->SetAttenuationRadius(1540.f);
        Light->SetLightColor(FLinearColor(1.f,.19f,.025f));
        Light->SetIntensity(0.f);
        Light->RegisterComponent();
        Fire.Light = Light;
    }
}

void FPaddleGoalShow::UpdateFires(double T, double End)
{
    for (int32 I=0; I<Fires.Num(); ++I)
    {
        const auto& Fire = Fires[I];
        const double Age = T-.245*(End>0. ? 2-I : I);
        const double Heat = FMath::SmoothStep(.0,.115,Age)*(1.-FMath::SmoothStep(.45,.99,Age));
        Fire.Light->SetIntensity(Heat*(31.+3.5*FMath::Sin(35.*Age)));
        if (Heat<=0.)
        {
            Fire.Mouth->SetVisibility(false);
            Fire.Sparks->SetVisibility(false);
            continue;
        }
        PaddleVisuals::FMesh Mouth, Sparks;
        Stoking(FKilnPlacement(I-1),Age,Heat,Mouth,Sparks);
        Animate(*Fire.Mouth,Mouth,FLinearColor(8.f,1.84f,.12f)*float(Heat));
        Animate(*Fire.Sparks,Sparks,FLinearColor(12.f,3.8f,.42f)*float(Heat));
    }
}

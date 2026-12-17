#include "PaddleVenue.h"

void PaddleVenue::FScene::Kiln()
{
    const C Stone(196,145,113), Stucco(242,186,134), Brick(143,63,46), Deep(80,48,54),
        Coal(255,91,16), Honey(255,175,59), Olive(94,103,54);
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
        const V P(I*3480.,-7340,419);
        const double S = 1.-I*.117;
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
        const V Door = P+S*(1370*Y+324*Z);
        Lathe(Door,Door-450*Y,521*S,521*S,Deep,24);
        Lights.Lathe(Door,Door+14*Y,371*S,371*S,Coal,24);
        for (int J=0; J<13; ++J)
        {
            const double A = (J-6)*.24166;
            Box(Door+(516*S*Z).RotateAngleAxis(A*57.29578,Y),V(121,285,182)*S,J%2 ? Brick : Stone,
                FRotator(-A*57.29578,0,0));
        }
        for (int J=-3; J<=3; ++J)
        {
            const V Fire = Door+S*V(J*78.,33,-206);
            Lights.Lathe(Fire,Fire+Z*(312+Jitter(128))*S,54*S,0,Honey,7);
            Beam(Fire+95*Y,Fire+95*Y+504*S*Z,17,Iron);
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

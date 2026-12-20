#include "PaddleVenue.h"

void PaddleVenue::FScene::BlueHour()
{
    const C Porcelain(203,219,202), Steel(74,110,123), Teal(23,67,81), Light(255,195,96);
    const C Gasket(23,51,65), Brushed(102,143,156), Kelp(27,98,91), KelpTip(82,138,88);
    Coat(Finish::Enamel,{Porcelain,Teal});
    Coat(Finish::Alloy,{Steel,Brushed});
    Coat(Finish::Rubber,{Gasket});
    Coat(Finish::Foliage,{Kelp,KelpTip});
    Lathe({0,0,-580},{0,0,-23},12400,12200,Steel,64);
    // A pressure dome with a narrow crown ring and broad laminated ribs.
    const auto Shell = [](double A, double T)
    {
        return V(10600,8660,9900)*Radial(A)*FMath::Cos(T) + Z*(300+9900*FMath::Sin(T));
    };
    for (int I=0; I<12; ++I)
    {
        const double A = (I+.5)*UE_TWO_PI/12;
        for (int J=0; J<21; ++J)
        {
            const V P = Shell(A,J*.066), Q = Shell(A,(J+1)*.066);
            Unshadowed.Beam(P,Q,165,Steel);
            Unshadowed.Beam(.993*P,.993*Q,132,Gasket);
            Unshadowed.Beam(.989*P,.989*Q,94,Porcelain);
            if (J%3==0)
            {
                const V D = (Q-P).GetSafeNormal();
                Unshadowed.Beam(P*.989-25*D,P*.989+25*D,128,Brushed);
            }
            if (J%3==0) Lights.Box(P*.985,{47,47,63},Light);
        }
    }
    for (double T : {.016,.59,1.08,1.386})
    for (int I=0; I<96; ++I)
    {
        const V P = Shell(I*UE_TWO_PI/96,T), Q = Shell((I+1)*UE_TWO_PI/96,T);
        Unshadowed.Beam(P,Q,T>1.3 ? 142 : 32,Steel);
        if (T<.02) Lights.Beam(P-27*Z,Q-27*Z,17,Light);
    }
    // A steel sill carries the ribs down to the deck, closing the gap at the base of the dome.
    // Its top stops just under the lowest light strip.
    for (int I=0; I<128; ++I)
    {
        const V P = Shell(I*UE_TWO_PI/128,0)-126*Z, Q = Shell((I+1)*UE_TWO_PI/128,0)-126*Z;
        const V D = (Q-P).GetSafeNormal()*12;
        Unshadowed.Beam(P-D,Q+D,300,Steel,488);
    }
    // A sluice with radial fasteners and an observation port at the blue end.
    const V Hatch(-8810,0,580);
    Lathe(Hatch,Hatch-2890*X,1490,1490,Teal,36);
    Lathe(Hatch,Hatch+80*X,1530,1410,Porcelain,36);
    Lathe(Hatch+81*X,Hatch+185*X,1160,1030,Steel,36);
    Lathe(Hatch+188*X,Hatch+216*X,635,610,Teal,36);
    for (int I=0; I<16; ++I)
    {
        const V P = Hatch+124*X+(1217*Y).RotateAngleAxis(I*22.5,X);
        Lights.Ball(P,38,Light);
    }
    for (int J=0; J<4; ++J)
    {
        const V P(0,-5100.-J*360,148.+154*J);
        const double Width = 9900.-430*J;
        Box(P-405*Z,{Width,411,810},Walnut);
        Box(P,{Width+45,420,59},Oak);
        Lights.Box(P+207*Y-38*Z,{Width,14,18},Light);
        for (int I=-10; I<=10; ++I)
            if (Random.FRand()<.58 && I!=0) Watch(P+I*Width/22.*X+147*Y+30*Z,Y,1.85);
    }
    // Two tiers curve along the viewing window. Each café table has a lamp.
    auto Arc = [](double A,double R) { return V(R*FMath::Sin(A),14200-R*FMath::Cos(A),0); };
    for (int I=-14; I<14; ++I)
    {
        const double A = .05*I;
        const V P = Arc(A,9250), Q = Arc(A+.05,9250);
        const V F = Radial(A+.025-UE_HALF_PI);
        for (double H : {0.,1000.})
        {
            const V B = P+H*Z, E = Q+H*Z;
            Beam(B-1140*F,E-1140*F,2280,Porcelain,148);
            Beam(B+77*Z,E+77*Z,46,Brass);
            Lights.Beam(B-39*Z,E-39*Z,19,Light);
            Rail(B+81*Z,E+81*Z,184,Steel,3);
            if (I%4==0)
            {
                const V Table = B-724*F+78*Z;
                Lathe(Table,Table+161*Z,28,28,Brass);
                Lathe(Table+161*Z,Table+182*Z,196,196,Oak);
                Lights.Lathe(Table+210*Z,Table+302*Z,56,31,Light);
                Plant(B-1420*F,450);
            }
            if ((I+(H>0 ? 1 : 0))%3)
                Watch((B+E)*.5-131*F+75*Z,F,1.72,true);
        }
        if (I%4==0) Lathe(P-1210*F,P-1210*F+995*Z,89,89,Steel);
    }
    // Planter beds fill the corners between the curved rail and the airlocks.
    for (double D : {-1.,1.})
    for (int I=0; I<30; ++I)
    {
        const double T = I*.032;
        const V P(8090-3040*T+Jitter(213),D*(3220+3090*T)+Jitter(172),-21);
        Round(P,{491,409,280+Jitter(128)},I%2 ? Teal : Steel);
        Plant(P+185*Z,447+Jitter(287));
        if (I%7==0) Lights.Ball(P+386*Z,61,Light);
    }
    // Kelp beds outside the pressure hull, with a quiet opening at each goal.
    for (int I=0; I<103; ++I)
    {
        const double A = I*2.4;
        if (FMath::Abs(FMath::Sin(A))<.5) continue;
        V P = Radial(A)*(13200+Jitter(950))-1200*Z;
        const double H = 4600+Jitter(2600);
        for (int J=0; J<10; ++J)
        {
            V Q = P+H*.1*Z+132*Radial(A+J*.52);
            Unshadowed.Beam(P,Q,23,Teal);
            // Each blade unfurls from the stem and turns towards the light.
            // A narrow twist breaks the silhouette against the water.
            const double Phi = A+J*2.4;
            const double Span = 650.+235.*FMath::Sin(A+J);
            V L=P-5.*Radial(Phi+1.23),R=P+5.*Radial(Phi+1.23);
            for (int K=1; K<=7; ++K)
            {
                const double T = K/7.;
                const V Mid = P + Span*(Radial(Phi+.72*T)*(.51*T+.17*FMath::Sin(5*T))
                    + Z*(T*T*.54+T*.51));
                const V Edge = (5.+96.*FMath::Sin(T*UE_PI))*Radial(Phi+1.23+1.85*T);
                auto& Blade = Unshadowed.Parts.FindOrAdd(K>5 && J%2 ? KelpTip : J%3 ? Kelp : Teal);
                Blade.AddFace(L,R,Mid+Edge,Mid-Edge);
                Blade.AddFace(R,L,Mid-Edge,Mid+Edge);
                L=Mid-Edge;
                R=Mid+Edge;
            }
            P = Q;
        }
    }
    for (double D : {-1.,1.})
    for (int J=0; J<18; ++J)
    {
        const V P(-7280+Jitter(720),D*(3180+J*229),-13);
        Round(P,{440,366,263+Jitter(125)},Teal);
        Plant(P+119*Z,281+Jitter(182));
        if (J%4==0) Lights.Ball(P+337*Z,48,Light);
    }
}

#include "PaddleVenue.h"

void PaddleVenue::FScene::BlueHour()
{
    const C Porcelain(203,219,202), Steel(74,110,123), Teal(23,67,81), Light(255,195,96);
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
            Unshadowed.Beam(.991*P,.991*Q,96,Porcelain);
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
            Unshadowed.Beam(P,Q,38,Teal);
            const V Tip = Q+Radial(J*2.4)*453+417*Z;
            Unshadowed.Lathe(Q,Tip,127,0,J%2 ? Leaf : Pine,6);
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

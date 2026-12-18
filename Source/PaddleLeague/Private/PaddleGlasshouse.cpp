#include "PaddleVenue.h"
#include "PaddleGoalProps.h"

void PaddleVenue::FScene::Glasshouse()
{
    const C Frame(88,124,111), Edge(142,165,137), Stone(177,163,127), Soil(68,63,45),
        Lamp(255,215,127), Fern(53,118,69);
    Coat(Finish::Enamel,{Frame,Edge});
    Coat(Finish::Plaster,{Stone,Soil});
    Coat(Finish::Foliage,{Fern});
    Box({0,0,-169},{20800,17600,300},Stone);
    // The paths continue outside the glazing, below the misted skyline.
    Box({0,0,-332},{68000,68000,280},Leaf);
    for (double D : {-1.,1.})
    {
        Box({0,9650*D,-123},{25100,1320,165},Stone);
        Box({11850*D,0,-127},{1250,26400,167},Stone);
        for (int I=-15; I<=15; ++I)
        {
            const V P(10650*D,770*I+Jitter(200),-220);
            if (FMath::Abs(I)>2)
                Round(P,{807,794,534+Jitter(230)},I%2 ? Fern : Leaf,10);
            Round({I*1060.,11100*D+Jitter(245),-220},{980,900,740+Jitter(218)},I%3 ? Pine : Leaf,10);
            if (I%3==0)
            {
                Round({13750*D,1140*I+Jitter(507),-250},{1390,1540,1520+Jitter(725)},I%2 ? Leaf : Pine,12);
            }
        }
        for (int I=-4; I<=4; ++I)
            Pot({2160.*I,7350*D,-18},145,I%2==0);
    }
    // Vaulted palm house. The actual play ceiling is still the cable lattice.
    // Thin glazing bars cast long shadows across the oak at morning light.
    constexpr int Steps = 36;
    const auto Vault = [](double A) { return V(0,8210*FMath::Cos(A),2460+7390*FMath::Sin(A)); };
    for (int I=0; I<=Steps; ++I)
    {
        const V P = Vault(UE_PI*I/Steps);
        Beam(P-9700*X,P+9700*X,I%6 ? 14 : 29,Frame);
    }
    for (int I=-16; I<=16; ++I)
    {
        const bool Rib = I%4==0;
        const double W = Rib ? 76. : 15.;
        const V Center = I*603.*X;
        for (int J=0; J<Steps; ++J)
        {
            const V A = Vault(UE_PI*J/Steps), B = Vault(UE_PI*(J+1)/Steps);
            Beam(Center+A,Center+B,W,Frame);
            if (Rib) Beam(Center+.979*A,Center+.979*B,27,Edge);
        }
        for (double D : {-1.,1.})
        {
            const V Foot = Center+8210*D*Y;
            Beam(Foot,Foot+2460*Z,W,Frame);
            if (Rib)
            {
                Box(Foot+345*Z,{274,302,720},Pine);
                Beam(Foot+1500*Z,Foot+3630*Z-476*D*Y,39,Frame);
            }
        }
    }
    for (double D : {-1.,1.})
    {
        for (int J=0; J<4; ++J)
        {
            const V P(0,8210*D,610.*J);
            Beam(P-9700*X,P+9700*X,17,Frame);
        }
        // End fanlights. The morning sky remains visible through the glazing.
        for (int I=-13; I<=13; ++I)
        {
            const double T = FMath::Acos(I*600./8210.);
            const V A(9650*D,I*600.,0);
            Beam(A,A+Vault(T).Z*Z,I%5==0 ? 34 : 18,Frame);
        }
        for (int I=0; I<16; ++I)
        {
            const double H = 610.*I;
            const double Span = 8210*FMath::Sqrt(1.-FMath::Square(FMath::Max(H-2460.,0.)/7390.));
            Beam({9650*D,-Span,H},{9650*D,Span,H},I==4 ? 47 : 15,Frame);
        }

        // Short galleries nested between columns. Each planter doubles as a
        // retaining wall for the next bank of timber seats.
        for (int Bay=-2; Bay<2; ++Bay)
        {
            const double Mid = (Bay+.5)*2412.;
            const V Hinges = VentBay(Bay+2,D);
            for (double S : {-1.,1.})
                Box(Hinges+S*984*X-382*Z,{78,97,861},Frame);
            for (double H : {-790.,30.}) Box(Hinges+H*Z,{2050,116,74},Edge);
            const V Front(Mid,4910*D,0);
            Box(Front+144*Z,{2350,172,327},Pine);
            Beam(Front-1190*X+330*Z,Front+1190*X+330*Z,39,Brass);
            for (int K=-2; K<=2; ++K)
            {
                const V P = Front+K*440*X-94*D*Y+177*Z;
                Lathe(P,P-28*D*Y,47,45,Brass);
                Lights.Ball(P-38*D*Y,33,Lamp);
            }
            for (int Row=0; Row<3; ++Row)
            {
                const V Deck = Front+D*(275+Row*294)*Y+(329+Row*172)*Z;
                Box(Deck-360*Z,{1930,312,717},Frame);
                Box(Deck+32*Z,{1840,104,64},Walnut);
                for (int L=-1; L<=1; ++L)
                    Box(Deck+65*Z+L*36*Y,{1920,33,16},Oak);
                Beam(Deck-930*X+58*D*Y+130*Z,Deck+930*X+58*D*Y+130*Z,29,Oak,74);
                for (int J=-7; J<=7; ++J)
                {
                    if ((J+Row*2+Bay*3)%7==0 || (J>3 && Row==1)) continue;
                    Watch(Deck+(J*115+Jitter(12))*X-34*D*Y+74*Z,-D*Y,1.34);
                }
            }
            for (double S : {-1.,1.})
            {
                const V Base = Front+S*1080*X+177*D*Y;
                Box(Base+196*Z,{243,599,419},Pine);
                Plant(Base+416*Z,369);
                for (int J=0; J<4; ++J)
                    Ball(Base+Jitter(94)*X-280*D*Y+(375-J*62)*Z,74,Fern);
            }
            Plant(Front+1520*D*Y,1970+Jitter(460),true);
        }
        for (int I=-2; I<=2; ++I)
        {
            const V A(I*2412.,6120*D,0);
            Lathe(A,A+2520*Z,64,43,Frame);
            for (double H : {150.,896.,2330.}) Lathe(A+H*Z,A+(H+52)*Z,94,93,Edge);
            Beam(A+2020*Z,A+4320*Z+1750*D*Y,60,Frame);
            Plant(A+1080*D*Y,2640+Jitter(740),true);
        }
        // A densely planted screen beyond the orange goal. The reverse side
        // leaves room for the café kiosk and a path to the arched entrance.
        for (int I=-15; I<=15; ++I)
        {
            if (D<0 && FMath::Abs(I)<6) continue;
            const V A(7160*D,I*445.,0);
            Box(A+116*Z,{889,458,263},Pine);
            Box(A+251*Z,{823,450,31},Soil);
            Plant(A+260*Z+Jitter(141)*X,430+Jitter(182));
            Plant(A+268*Z+248*D*X+211*Y,870+Jitter(280));
            if (I%4==0 && FMath::Abs(I)>2)
                Plant(A+437*D*X,2090+Jitter(801),true);
            if (I%3==0) Pot(A-273*D*X+255*Z,68,true);
        }
        for (double S : {-1.,1.})
        {
            for (int I=0; I<6; ++I)
            {
                V A((5060+I*267)*S,(5460+Jitter(309))*D,0);
                Round(A,{360,337,196},Stone);
                Plant(A+115*Z,638+Jitter(267));
            }
            Plant({5790*S,6170*D,0},2410,true);
        }
    }

    for (double Side : {-1.,1.})
    {
        for (int I=0; I<3; ++I)
        {
            const V A(-7100.-I*595,Side*1510.,-18);
            Lathe(A,A+145*Z,29,21,Brass);
            Lathe(A+139*Z,A+165*Z,142,142,Linen);
            for (double D : {-1.,1.})
            {
                const V Chair = A+D*192*X;
                Lathe(Chair,Chair+67*Z,33,39,Frame);
                Lathe(Chair+67*Z,Chair+85*Z,62,62,Oak);
                if (I!=0 || D<0) Watch(Chair+85*Z,X,1.52);
            }
        }
    }
    const V Gate(-9220,0,0);
    for (double S : {-1.,1.})
    {
        Beam(Gate+966*S*Y,Gate+966*S*Y+1260*Z,103,Pine);
        for (int I=1; I<=4; ++I)
            Beam(Gate+232*I*S*Y,Gate+232*I*S*Y+1260*Z,24,Pine);
        Pot(Gate+990*X+1230*S*Y,166);
    }
    for (int I=0; I<24; ++I)
    {
        const auto Arc = [&](double A){ return Gate+1260*Z+966*V(0,FMath::Cos(A),FMath::Sin(A)); };
        const V A = Arc(UE_PI*I/24);
        Beam(A,Arc(UE_PI*(I+1)/24),96,Pine);
        if (I%3==0) Beam(Gate+1260*Z,A,21,Frame);
    }
    Beam(Gate-961*Y+1260*Z,Gate+961*Y+1260*Z,66,Pine);
    Beam(Gate,Gate+1260*Z,39,Pine);
    const V Bar(-8100,-2490,0);
    Lathe(Bar,Bar+227*Z,598,598,Walnut,24);
    Lathe(Bar+225*Z,Bar+268*Z,644,644,Oak,24);
    Lathe(Bar+780*Z,Bar+1080*Z,835,142,Frame,24);
    for (int I=0; I<12; ++I)
    {
        const V P = Bar+Radial(UE_TWO_PI*I/12)*562;
        Beam(P,P+807*Z,32,Brass);
        Lights.Ball(P+700*Z,40,Lamp);
    }
}

#include "PaddleVenue.h"

// The two industrial halls use the same timber spans. Roof and high windows
// receive light without shadowing the pitch. The cable lid stays at play height.
void PaddleVenue::FScene::Hall(bool SortingOffice)
{
    const C BeamWood(134,78,43), Roof(54,41,43), Metal(39,44,55), Glow(255,176,77);
    Coat(Finish::Wood,{BeamWood,Roof});
    Coat(Finish::Alloy,{Metal});
    Box({0,0,-160},{18100,15200,269},SortingOffice ? Walnut : C(85,67,61));
    for (double D : {-1.,1.})
    {
        Unshadowed.Box({0,D*3800,8750},{18100,8290,120},Roof,FRotator(0,0,D*21.54));
        for (int I=0; I<10; ++I)
            Unshadowed.Box({0,D*760*I,10150-300.*I},{18100,82,96},Walnut);
        // Tall steel casements and a timber dado below them.
        Unshadowed.Box({0,D*7570,670},{18100,120,1430},Walnut);
        for (int I=-22; I<=22; ++I)
        {
            Unshadowed.Box({400.*I,7500*D,4200},{23,42,6870},Metal);
            const double H = 10150-158*FMath::Abs(I);
            Unshadowed.Box({8980*D,I*340.,H*.5},{52,28,H},Metal);
        }
        for (int I=1; I<=12; ++I)
        {
            if (I<=9) Unshadowed.Box({0,7510*D,800.*I},{18000,54,30},Metal);
            Unshadowed.Box({8980*D,0,800.*I},{49,FMath::Min(15000.,(10250-800.*I)*5.07),27},Metal);
        }
        for (int I=-3; I<=3; ++I)
        {
            const V P(2560.*I,D*7350,0);
            Unshadowed.Beam(P,P+7460*Z,163,BeamWood);
            Unshadowed.Beam(P+7250*Z,2560.*I*X+10140*Z,163,BeamWood);
            Unshadowed.Beam(P+3450*Z,P+6960*Z-D*2820*Y,127,BeamWood);
            Unshadowed.Beam(P+6410*Z,2560.*I*X+6410*Z,124,BeamWood);
            Unshadowed.Beam(P+6480*Z-4600*D*Y,2560.*I*X+10000*Z,105,BeamWood);
            for (double H : {460.,3390.,6290.}) Box(P+H*Z,{191,188,119},Metal);
            // Pendant pools alternate with the beams to keep the middle open.
            if (I%2==0) continue;
            const V Lamp(FMath::Sign(I)*(2540.+1350*FMath::Abs(I)),3150*D,4230);
            Unshadowed.Beam(Lamp,Lamp+3370*Z,19,Metal);
            Unshadowed.Lathe(Lamp,Lamp+245*Z,375,116,Metal,24);
            // The brass rim wraps the shade's lower edge. Separate caps keep the two from flickering.
            Unshadowed.Lathe(Lamp-8*Z,Lamp+30*Z,383,383,Brass,24);
            Lights.Lathe(Lamp-19*Z,Lamp,324,324,Glow,24);
            Lights.Round(Lamp-15*Z,{140,140,67},Linen);
        }
    }
}

void PaddleVenue::FScene::Soundcheck()
{
    Hall(false);
    const C Velvet(96,23,42), Indigo(35,47,83), Stage(56,44,49), Black(24,25,33),
        Silver(152,147,133), Lamp(226,148,62);
    Coat(Finish::Velvet,{Velvet,Indigo});
    Coat(Finish::Rubber,{Black,Stage});
    Coat(Finish::Alloy,{Silver});
    Coat(Finish::Meter,{Lamp});
    // Continuous folds flare out at the hem. The return curtain wraps the blue end.
    auto Drape = [&](V Center,V Along,V Out,double Width,double Height,int Folds)
    {
        const auto Point = [&](int I,double H)
        {
            const double A = I*UE_TWO_PI/10.;
            const double T = double(I)/(10*Folds);
            const double Wave = FMath::Cos(A+.48*H+.41*FMath::Sin(3.*T))+.37*FMath::Sin(.19*A);
            return Center+(T-.5)*Width*Along + Wave*(89.-32.*H)*Out
                +(H*Height+26.*(1.-H)*FMath::Cos(A))*Z;
        };
        for (int I=0; I<10*Folds; ++I)
        {
            auto& Cloth = Parts.FindOrAdd(Out.X>0 || FMath::Abs(I-5*Folds)>3.4*Folds ? Velvet : Indigo);
            for (int J=0; J<4; ++J)
                Cloth.AddFace(Point(I,J*.25),Point(I,(J+1)*.25),Point(I+1,(J+1)*.25),Point(I+1,J*.25));
        }
    };
    Drape({0,-7030,0},X,Y,17200,5900,43);
    Drape({-8740,0,0},-Y,X,14100,5680,28);
    // Analogue VU meters. The scale and needles sit in front of the lit faces.
    Box({8750,0,2530},{270,14920,5190},Stage);
    for (int I=-2; I<=2; ++I)
    {
        const V P(8470,I*1970.,1480);
        const V Dial = P+498*Z-178*X;
        Box(P+498*Z,{249,1925,1320},Walnut);
        Box(Dial+36*X,{60,1840,1210},Black);
        for (double D : {-1.,1.})
        {
            Box(Dial+D*619*Z,{152,1910,75},Walnut);
            Box(Dial+D*927*Y,{152,76,1210},Walnut);
            Box(Dial+D*570*Z,{98,1776,22},Brass);
            Box(Dial+D*878*Y,{98,22,1130},Brass);
        }
        auto& Face = Parts.FindOrAdd(Lamp);
        Face.AddFace(Dial+858*Y-542*Z,Dial-858*Y-542*Z,Dial-858*Y+542*Z,Dial+858*Y+542*Z);
        Face.UV0.Append({FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)});
        Box(Dial-52*X+542*Z,{12,1670,12},Silver);
        const V Hub = P-212*X;
        for (int J=-12; J<=12; ++J)
        {
            const double A = .068*J;
            const V R = Z*FMath::Cos(A)+Y*FMath::Sin(A);
            const V End = Hub+886*R;
            Beam(End,End-(J%3 ? 54 : 118)*R,23,J>7 ? Red : Black);
            if (J<12) Beam(End,Hub+886*(Z*FMath::Cos(A+.068)+Y*FMath::Sin(A+.068)),13,Black);
        }
        // The moving needles are a separate batch in FPaddleGoalShow.
        Lathe(Hub,Hub-35*X,94,94,Black,24);
        Lathe(Hub-35*X,Hub-46*X,51,43,Brass,20);
    }
    Box({0,-5960,155},{14600,2100,342},Oak);
    Box({0,-5960,95},{14630,2120,210},Stage);
    Lights.Box({0,-4894,277},{14600,12,16},Lamp);
    const auto Case = [&](V P)
    {
        Box(P+157*Z,{614,407,307},Black);
        for (double D : {-1.,1.})
        {
            for (double E : {-1.,1.})
                Box(P+292*D*X+199*E*Y+155*Z,{36,31,310},Silver);
            Box(P+155*Z+141*D*Z,{633,425,24},Silver);
            Box(P+207*D*Y+167*Z,{168,16,82},Iron);
            Box(P+221*D*Y+178*Z,{119,19,21},Silver);
            for (double E : {-1.,1.})
                Box(P+E*277*X+D*191*Y+293*Z,{76,54,49},Silver);
        }
    };
    for (double D : {-1.,1.})
    {
        for (int I=0; I<3; ++I)
        {
            const V P(7720*D,5360+I*594.,0);
            Case(P);
            if (I==1) Case(P+315*Z);
            const V Stack(D*7650, D*(5320.+I*720),0);
            for (int J=0; J<=2-I/2; ++J)
            {
                const V Speaker = Stack+(414.+J*847)*Z;
                Box(Speaker,{626,697,830},Black);
                // A shallow surround, cone and dust cap stay close to the cabinet face.
                const V Face = Speaker-D*317*X;
                Lathe(Face,Face-16*D*X,297,297,Iron,24);
                Lathe(Face-16*D*X,Face-22*D*X,243,226,Black,24);
                Round(Face-22*D*X,{20,92,92},Stage,12);
            }
        }
        for (int I=0; I<5; ++I)
        {
            const V P((1860+I*762)*D,-5520,326);
            Case(P);
            Watch(P+179*Y+324*Z,Y,1.8);
            if (I%2) Watch(P+239*X-420*Y,Y,1.86,true);
        }
        Pot({D*5250,5430,-18},167);
    }
    // A bass drum, toms, cymbals and their tripod stands.
    const V Kit(0,-5790,640);
    Lathe(Kit,Kit+455*Y,305,305,Red,24);
    Lathe(Kit+455*Y,Kit+467*Y,289,289,Linen,24);
    for (double D : {-1.,1.})
    {
        Lathe(Kit+196*D*X+247*Z,Kit+196*D*X+463*Z,165,165,Clay);
        const V Stand = Kit+D*670*X-314*Z;
        Beam(Stand,Stand+930*Z,19,Silver);
        for (int J=0; J<3; ++J) Beam(Stand+185*Z,Stand+207*Radial(J*UE_TWO_PI/3),16,Silver);
        Lathe(Stand+913*Z,Stand+961*Z,261,53,Brass,24);
    }
    // Mixing gallery, console, indicator lamps and record shelves.
    Box({0,6340,355},{9310,2450,736},Stage);
    Box({0,6340,722},{9360,2500,62},Oak);
    Rail({-4640,5090,751},{4640,5090,751},191,Brass,24);
    Box({0,6590,1850},{7360,1800,127},Walnut);
    for (int I=-4; I<=4; ++I)
    {
        Box({880.*I,5800,1270},{45,45,1090},Black);
        Lights.Box({880.*I,6180,1760},{441,71,22},Lamp);
        if (I%3) Watch({880.*I+207,5990,752},-Y,1.9,true);
        Box({880.*I,5620,868},{810,425,231},Black);
        for (int J=-6; J<=6; ++J)
            Lights.Box({880.*I+54*J,5550+Jitter(63),990},{25,44,13},J%4 ? Lamp : Sea);
    }
    for (int I=-6; I<=6; ++I)
        if (I%3) Watch({I*670.,5200,754},-Y,1.8,true);
}

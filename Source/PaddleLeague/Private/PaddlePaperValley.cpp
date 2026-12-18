#include "PaddleVenue.h"

void PaddleVenue::FScene::PaperValley()
{
    const C Moss(143,149,81), Sage(109,131,95), Spruce(44,81,75), Kraft(185,132,81),
        Cream(247,223,174), Shadow(67,54,46), Gold(239,170,54);
    const C Cut(218,173,104), Deep(50,72,61);
    Coat(Finish::Paper,{Moss,Sage,Spruce,Kraft,Cream,Cut,Deep,Pine,Sea,Shadow,Oak,Walnut});
    Coat(Finish::Brass,{Gold});
    Box({0,0,-450},{61200,62100,829},Sage);
    Box({0,0,-410},{27600,22600,770},Moss);
    Box({0,0,-133},{14400,10200,234},Cream);
    // Stiff strips folded along alternating creases. The pale edge is the cut paper core.
    auto Fir = [&](V P,double H)
    {
        Box(P+.21*H*Z,V(.074,.064,.42)*H,Walnut);
        for (int J=0; J<4; ++J)
        {
            const V Tip = P+H*(1.-J*.169)*Z;
            const double W = H*(.112+.032*J);
            for (int K=0; K<12; ++K)
            {
                auto Corner = [&](int N)
                {
                    return Tip+W*(N%2 ? .54 : 1.)*Radial(N*UE_PI/6)-(N%2 ? .257 : .332)*H*Z;
                };
                const V A = Corner(K), B = Corner(K+1);
                auto& M = Parts.FindOrAdd(K%2 ? Spruce : J%2 ? Sage : Pine);
                M.AddTriangle(A,B,Tip);
                M.AddTriangle(Tip,B,A);
                // The exposed cream core sits in front of a recessed fold.
                Beam(A,B,11,Cream);
                Beam(A-12*Z,B-12*Z,8,Deep);
            }
        }
    };
    for (double D : {-1.,1.})
    for (int I=-7; I<=7; ++I)
    {
        V P(1540.*I,D*(8830+Jitter(729)),-110);
        const double H = 1070+Jitter(502);
        Round(P,{2230,2160,H},I%2 ? Moss : Sage);
        if (I%3 || D>0) Fir(P+H*.69*Z,1880+Jitter(1040));
        if (I%2) Fir(P-D*1280*Y+H*.37*Z,1090+Jitter(433));
    }
    // A little arched bridge spanning a strip of painted blue card.
    // The stream curves behind the orange goal and disappears into the hills.
    V Last(8580,-12800,-14);
    for (int I=-15; I<=15; ++I)
    {
        // Bend east under the crown of the bridge, perpendicular to its deck.
        const V Next = I<=4 ? V(7960+490*FMath::Cos(.43*I),760.*I,-14)
            : V(7660.+(I-5)*856,3630+420*FMath::Sin((I-5)*.51),-14);
        const V Mid = (Next+Last)*.5;
        Box(Mid,{(Next-Last).Size()+361.,1380,33},Sea,(Next-Last).Rotation());
        if (I%2) Beam(Last+37*Z+144*X,Mid+37*Z+144*X,13,Cream);
        Last = Next;
    }
    for (int I=-7; I<=7; ++I)
    {
        const V Foot(12240+Jitter(313),I*1690.,-180);
        Round(Foot,{2370,2260,1340+Jitter(627)},I%2 ? Sage : Moss);
        Fir(Foot+838*Z,1810+Jitter(880));
        if (I%2 && FMath::Abs(I)>1) Fir({-7230+Jitter(330),I*1200.,-30},2300+Jitter(980));
    }
    // Successive layers of card recede into the painted ridges.
    for (int J=0; J<4; ++J)
    for (int I=-11; I<=11; ++I)
    {
        const V Base(I*2640.,-12000.-J*2970-I*38,-419);
        const double H = 2070.+J*858+Jitter(1020);
        const V Peak = Base+Jitter(836)*X+H*Z;
        const V L = Base-3680*X, R = Base+3680*X;
        auto& Sheet = Unshadowed.Parts.FindOrAdd(J%2 ? Sea : Sage);
        Sheet.AddTriangle(L,Peak,R);
        Sheet.AddTriangle(L,R,Peak);
        // A torn fiber edge on the distant sheets only.
        for (const V Edge : {L,R})
        {
            V From = Edge;
            for (int K=1; K<=16; ++K)
            {
                const V To = FMath::Lerp(Edge,Peak,K/16.) + (K==16 ? 0. : 17.*FMath::Sin(7*I+K*5.7+J))*Z;
                Unshadowed.Beam(From,To,34,Cream);
                From=To;
            }
        }
    }
    auto Bridge = [](double T) { return V(8760,3670+2770*T,81+967*(1.-T*T)); };
    for (int I=-16; I<16; ++I)
    {
        V A = Bridge(I/16.), B = Bridge((I+1)/16.);
        Beam(A,B,878,Cream,247);
        Beam(A-135*Z,B-135*Z,851,Cut,45);
        Beam(A-164*Z,B-164*Z,832,Cream,20);
        for (double D : {-1.,1.})
        {
            const V L = A+435*D*X, R = B+435*D*X;
            Beam(L-87*Z,R-87*Z,33,Kraft);
            Rail(L+102*Z,R+102*Z,204,Kraft,2);
        }
        if (I%4==0 || I==2) Watch(A+132*Z-228*X,-X,1.93,true);
    }
    for (int I=0; I<4; ++I)
    {
        const V P(1100,-5130.-I*410,134.+I*190);
        Box(P-439*Z,{5780,419,863},Kraft);
        Box(P,{5840,446,42},Cream);
        for (int J=-8; J<=8; ++J)
            if (Random.FRand()<.64) Watch(P+J*320*X+162*Y+24*Z,Y,2.1);
    }
    // A cutaway corrugated canopy with folded triangular ends.
    for (int J=0; J<48; ++J)
    {
        const V P(-1990.+J*131,-5870,1600);
        Box(P,{142,2240,57},J%2 ? Kraft : Oak,FRotator(J%2 ? 19 : -19,0,0));
        Box(P+1125*Y,{139,23,34},Cream,FRotator(J%2 ? 19 : -19,0,0));
    }
    for (double D : {-1.,1.})
    {
        const V P(1100+2940*D,-6760,0);
        Beam(P,P+1600*Z,112,Kraft);
        Beam(P+1600*Z,P+1740*Y,111,Kraft);
        Beam(P+1600*Z,P+1900*Y+1600*Z,99,Cream);
        for (int J=0; J<3; ++J) Fir({-6500+J*997.,D*(5620+J*277),0},2170+Jitter(960));
    }
    // A dark tunnel and its sandstone paper lining at the foot of the pass.
    Round({-10060,0,-220},{2510,5360,2490},Sage,16);
    for (int I=0; I<2; ++I)
        Lathe({-8440.,0,0},{-7500.+I*83,0,0},1660-242*I,1660-242*I,I ? Shadow : Cream,32);
    for (int I=-6; I<=6; ++I)
    {
        V P(I*836.,5750+Jitter(192),-40);
        Round(P,{873,731,376},I%3 ? Moss : Sage);
        if (I%3)
        {
            Watch(P+342*Z,-Y,2.);
            Watch(P+332*Z+217*X,-Y,1.74);
        }
        Plant(P+403*X,297);
    }
    // A spun brass sun with a wire hanger running along the theatre track.
    const V Sun(10100,5640,5270);
    const V Axis = V(-1,-.38,0).GetSafeNormal();
    for (int I=0; I<36; ++I)
    {
        const V A = (Z*864).RotateAngleAxis(I*10,Axis);
        const V B = (Z*864).RotateAngleAxis((I+1)*10,Axis);
        auto& Disc = Parts.FindOrAdd(Gold);
        Disc.AddTriangle(Sun+94*Axis,Sun+A,Sun+B);
        const auto Polar = [](double Angle)
        {
            return FVector2D(.5+.5*FMath::Cos(Angle),.5+.5*FMath::Sin(Angle));
        };
        Disc.UV0.Append({FVector2D(.5,.5),Polar(I*UE_PI/18),Polar((I+1)*UE_PI/18)});
        Beam(Sun+A,Sun+B,38,Brass);
    }
    Unshadowed.Lathe(Sun-37*Axis,Sun,855,855,Brass,36);
    Beam(Sun+860*Z,Sun+1830*Z,42,Brass);
    Lathe(Sun+1770*Z,Sun+1770*Z+107*Axis,179,179,Brass);
    for (int I=-12; I<12; ++I)
    {
        auto Track = [&](double T) { return Sun+V(0,T*747,1890+12*T*T); };
        Unshadowed.Beam(Track(I),Track(I+1),69,Brass);
    }
}

#include "PaddleVenue.h"

void PaddleVenue::FScene::Cove()
{
    const C Stucco(237,201,155), Sand(204,166,123), Tile(161,71,41), Shutter(46,93,82),
        Pink(208,50,109), Stone(151,123,101), Lamp(255,172,78);
    // The stone quay stops just beyond the orange pocket. Its outside edge
    // stays low so a driver at either kickoff can see the sail and the horizon.
    Box({-4700,0,-410},{24000,19700,780},Sand);
    for (double D : {-1.,1.})
    {
        Box({-4400,7380*D,150},{23200,5100,334},Stucco);
        Box({-4400,4850*D,322},{23200,86,40},Sand);
        for (int I=0; I<57; ++I)
            Box({6950.-I*332,4820*D,143},{322,41,300},I%2 ? Sand : C(188,151,115));
        for (int I=-7; I<=7; ++I)
        {
            const V P(I*912,4990*D,320);
            if (I%3==0 || D>0) Pot(P,53,I%2==0);
            if (I%2==0) Lights.Box(P-200*D*Y-140*Z,{42,9,24},Lamp);
        }
    }
    for (int I=-42; I<=42; ++I)
    {
        const double R = 165+Jitter(90);
        Round({7350+Jitter(180),I*228.,-210+Jitter(75)},{R*1.6,R,R},I%2 ? Stone : Sand);
    }
    auto Cypress = [&](V P, double H)
    {
        Lathe(P,P+H*.5*Z,40,22,Walnut);
        Round(P+.57*H*Z,{H*.103,H*.11,H*.53},Pine,9);
        Round(P+.72*H*Z+30*Y,{H*.08,H*.09,H*.39},C(61,97,51),9);
    };
    auto Tree = [&](V P, double H, bool Umbrella)
    {
        const V Fork = P+.57*H*Z+.09*H*X;
        Lathe(P,Fork,.052*H,.029*H,Walnut,9);
        for (int I=0; I<10; ++I)
        {
            const V A = Fork+.22*H*Radial(I*2.4)+H*.13*Z;
            const V B = P+H*((Umbrella ? .61 : .28)*Radial(I*2.4)+(.93+Jitter(.11))*Z);
            Lathe(Fork,A,H*.028,H*.018,Walnut,7);
            Lathe(A,B,H*.018,H*.011,Walnut,7);
            const double R = H*(Umbrella ? .38 : .27);
            Round(B,{R,R,R*.58},I%2 ? Pine : C(81,105,48),10);
            Round(B+.12*H*Z,{R*.88,R*.86,R*.55},I%3 ? Leaf : C(116,139,56),9);
            if (!Umbrella)
                for (int J=0; J<5; ++J)
                    Ball(B+R*(.93*Radial(2.4*J)+Jitter(.3)*Z),15,C(248,161,29));
        }
    };
    // Façades face the sidelines. Each has a tiled pitched roof, shutters,
    // a projecting cornice, chimney and a flowering vine climbing one corner.
    auto Villa = [&](V P, double W, double D, int Floors, C Paint, bool Balcony)
    {
        const double H = Floors*462., Depth = 1380.;
        const V Front = P-Depth*.5*D*Y, Eaves = P+H*Z;
        Box(P+H*.5*Z,{W,Depth,H},Paint);
        Box(Eaves,{W+60,Depth+55,48},Linen);
        for (double Roof : {-1.,1.})
        {
            const V A = Eaves+300*Z, B = Eaves+780*Roof*Y+28*Z;
            const V Span = B-A;
            Box((A+B)*.5,{W+158,Span.Size(),47},Tile,FRotator(0,0,Roof*19.2));
            const int N = int(W/42);
            for (int I=0; I<=N; ++I)
            {
                const V Offset = ((I/double(N)-.5)*(W+110))*X+26*Z;
                Beam(A+Offset,B+Offset,17,I%3==0 ? Clay : C(197,99,61));
            }
        }
        Beam(Eaves-W*.54*X+317*Z,Eaves+W*.54*X+317*Z,53,Clay);
        for (double Side : {-1.,1.})
        {
            const V A = Eaves+Side*W*.5*X;
            auto& Wall = Parts.FindOrAdd(Paint);
            Wall.AddTriangle(A-690*Y,A+690*Y,A+300*Z);
            Wall.AddTriangle(A+690*Y,A-690*Y,A+300*Z);
        }
        Box(Eaves+W*.29*X+258*Z,{149,146,485},Paint);
        Box(Eaves+W*.29*X+510*Z,{185,178,42},Tile);
        const int Windows = int(W/441);
        for (int J=0; J<Floors; ++J)
        for (int I=0; I<Windows; ++I)
        {
            const bool Door = J==0 && I==Windows/2;
            const V A = Front+W*((I+.5)/Windows-.5)*X+(J*462.+(Door?151:222))*Z;
            const double Size = Door ? 300. : 210.;
            Box(A,{168,37,Size+44},Linen);
            const V Glass = A-22*D*Y;
            if ((J+I)%3!=0 || Door) Lights.Box(Glass,{137,14,Size},Lamp);
            else Box(Glass,{137,14,Size},Iron);
            Box(Glass-8*D*Y,{10,16,Size},Walnut);
            Box(Glass-8*D*Y,{142,16,10},Walnut);
            for (double S : {-1.,1.}) Box(A+S*121*X-15*D*Y,{66,27,Size+11},Shutter);
        }
        if (Balcony)
        {
            const V Ledge = Front-181*D*Y+456*Z;
            Box(Ledge,{W*.86,385,38},Sand);
            Rail(Ledge-W*.42*X-174*D*Y+19*Z,Ledge+W*.42*X-174*D*Y+19*Z,105,Iron,49);
            for (int I=-6; I<=6; ++I)
                if (I!=-3 && I!=2) Watch(Ledge+I*W*.055*X-110*D*Y+20*Z,-D*Y,1.3,true);
        }
        for (int I=0; I<41; ++I)
        {
            const V A = Front+(.45*W-22*FMath::Max(0,I-23)+Jitter(55))*X
                -(71+Jitter(33))*D*Y+(FMath::Min(1.,I/23.)*H+Jitter(65))*Z;
            Ball(A,72,Pine);
            Ball(A-49*D*Y+30*Z,55,I%3 ? Pink : C(234,96,129));
        }
    };

    Villa({2430,-7390,315},4160,-1,1,Stucco,false);
    Villa({4550,6810,315},3160,1,2,Linen,true);
    Villa({-2570,7220,315},2170,1,2,Stucco,true);
    Villa({-3610,-7460,315},2520,-1,2,C(224,160,103),true);
    Tree({5460,-6110,312},1270,true);
    // Upper retaining walls, garden beds and a second tier of roofs frame the
    // horizon at the edges without closing off the sunset behind the goal.
    for (double D : {-1.,1.})
    {
        Box({-3460,9600*D,470},{21300,1000,818},Stone);
        Box({-3470,9600*D,903},{21300,1130,64},Linen);
        for (int I=-4; I<=2; ++I)
        {
            const V P(I*2270.,10320*D,260);
            const double Height = 1050+Jitter(320);
            Box(P+Z*Height*.5,{2230,1750,Height},I%2 ? Sand : Stucco);
            Box(P+Z*Height,{2370,1880,153},Tile);
            for (int K=-2; K<=2; ++K)
                Lights.Box(P+K*354*X-899*D*Y+(Height-241)*Z,{135,72,187},Lamp);
        }
        for (int I=-8; I<=8; ++I)
        {
            const V Bed(I*796.,5290*D,318);
            if (D<0 && I>0 && I<7) continue;
            Box(Bed+84*Z,{780,427,165},Sand);
            for (int K=-3; K<=3; ++K)
            {
                const V Stem = Bed+K*117*X+Z*(190+Jitter(65));
                Ball(Stem,114,Pine);
                Ball(Stem-76*D*Y+Z*64,62,(I+K)%3 ? Pink : C(255,154,92));
            }
        }
    }
    // Café terrace with a canvas awning, scalloped edge and small table lamps.
    for (int I=0; I<29; ++I)
    {
        const V A(920+I*105.,-6690,747), B = A+930*Y-117*Z;
        const C Canvas = I%2 ? Linen : C(186,102,57);
        Box((A+B)*.5,{106,945,25},Canvas,FRotator(0,0,7.2));
        Box(B-31*Z,{105,19,64},Canvas);
        Round(B-57*Z,{52,11,30},Canvas);
    }
    for (double A : {879.,3914.}) Beam({A,-5760,315},{A,-5760,630},18,Iron);
    Rail({680,-4880,340},{5650,-4880,340},91,Iron,87);
    for (int I=0; I<9; ++I)
    {
        const V A(938+I*527.,-5300+Jitter(120),320);
        Lathe(A,A+99*Z,16,11,Iron);
        Lathe(A+95*Z,A+110*Z,108,108,Linen);
        Lights.Ball(A+130*Z,16,Lamp);
        for (double S : {-1.,1.})
        {
            const V Chair = A+144*S*X;
            Box(Chair+32*Z,{75,72,65},Walnut);
            Watch(Chair+64*Z,Y,1.35);
        }
    }
    // Steps run down from the inland fountain square.
    for (int I=0; I<9; ++I)
        Box({-6740-I*119.,0,20.*I},{120,9630,104.+40*I},I%2 ? Sand : Stucco);
    Box({-11280,0,188},{7080,9880,371},Sand);
    for (double S : {-1.,1.})
    {
        Tree({-8250,S*2650,359},952,false);
        for (int I=0; I<8; ++I)
            Watch({-7010.-(I%2)*360,S*(1320+I*196.),I%2 ? 258. : 138.},X,1.26);
        for (int I=-3; I<3; ++I)
            Cypress({I*1820.+Jitter(360),S*8650,320},1480+Jitter(424));
        for (double A : {-5560.,-960.,-240.}) Tree({A,5670*S,320},693,false);
        Villa({-9580,S*6020,340},3310,S,3,Stucco,false);
    }
    const V Pool(-8590,0,360);
    Lathe(Pool,Pool+158*Z,710,735,Stucco,28);
    Lathe(Pool+158*Z,Pool+164*Z,654,660,Sea,28);
    Lathe(Pool,Pool+503*Z,158,50,Sand);
    Lathe(Pool+346*Z,Pool+431*Z,91,359,Linen,26);
    Ball(Pool+536*Z,56,Brass);
    // A lower orchard carries the land out beyond the village walls.
    Box({-15200,0,-805},{38700,54500,902},C(118,134,74));
    for (double D : {-1.,1.})
    {
        for (int I=-8; I<=2; ++I)
        {
            const V A(I*2110.,13400*D+Jitter(695),-400);
            Round(A,{2310,2180,1270+Jitter(442)},C(122,130,68),10);
            for (int J=0; J<4; ++J)
            {
                const V B = A+Jitter(988)*X+Jitter(1170)*Y+1360*Z;
                Round(B,{782,753,604+Jitter(180)},J%2 ? Leaf : Pine,10);
            }
        }
        for (double K : {-6520.,-5590.,-1310.,1150.,2530.})
        {
            const V A(K,7880*D,318);
            if (D<0 && K>0) continue;
            Tree(A,917+Jitter(186),false);
            Pot(A+529*X-494*D*Y,77,true);
        }
    }
    for (int I=-10; I<=10; ++I)
    {
        const V A(-10800.,I*458.,360);
        Box(A+130*Z,{429,472,246},Stone);
        Ball(A+315*Z,265,I%2 ? Pine : Leaf);
        if (I%3==0) Cypress(A,1545+Jitter(333));
    }
    // A scalloped rock line and trees break up the outer edge of the orchard.
    for (double D : {-1.,1.})
    for (int I=0; I<42; ++I)
    {
        const double A = 11100+I*381.;
        const double B = 4490+1240*FMath::Sin(I*.31)+Jitter(288);
        Round({B,A*D,-310},{1860,1010,553+Jitter(128)},I%3 ? Stone : Sand);
        Round({B-959,A*D,92},{1040,963,935+Jitter(303)},I%2 ? Pine : Leaf,10);
        if (I%2==0)
            for (int J=0; J<9; ++J)
                Round({B-2200-1940*J+Jitter(720),D*A,-63},{1280,1240,882+Jitter(498)},J%3 ? C(105,124,62) : Pine);
    }
    // Hillside houses soften the inland edge of the painted bay.
    for (int J=0; J<4; ++J)
    for (int I=-5; I<=5; ++I)
    {
        const V P(-13600-J*2340.+Jitter(659),I*2180.+Jitter(473),J*684.);
        const double H = 1270+Jitter(460);
        Box(P+Z*(H*.5-2000),{2900,2400,H+4000},I%2 ? Stucco : Sand);
        Box(P+Z*H,{3020,2570,160},Tile);
        Cypress(P+1510*X+688*Y,H*1.55);
        for (int K=-2; K<=2; ++K) Lights.Box(P+1451*X+K*386*Y+(H-310)*Z,{32,114,180},Lamp);
    }
}

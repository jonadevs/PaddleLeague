#include "PaddleVenue.h"

void PaddleVenue::FScene::PocketLeague()
{
    const C Maple(218,162,94), Stain(97,52,34), Wood(134,75,47), Ink(49,39,33),
        Yellow(252,160,29), Gilt(222,160,53), Cream(255,230,152), Teal(38,88,84);
    // Walnut desktop and the ash lip of the handmade board.
    Box({0,0,-439},{23600,19200,568},Stain);
    for (int I=-7; I<=7; ++I)
    {
        const double A = I*1276.;
        Box({0,A,-143},{23600,1269,204},I%2 ? Wood : C(124,67,43));
        for (int J=0; J<18; ++J)
        {
            const V P(Jitter(7900),A+Jitter(586),-40);
            Box(P,{3100+Jitter(2790),3+Jitter(2),2},J%3 ? Stain : Wood);
        }
    }
    Box({0,0,-29},{13630,9830,27},Oak);
    for (double D : {-1.,1.})
    {
        Box({0,4860*D,0},{13650,126,56},Maple);
        Box({6760*D,0,0},{116,9660,56},Maple);
        for (int I=-4; I<=4; ++I)
            Lathe({I*1520.,4860*D,25},{I*1520.,4860*D,32},18,18,Brass);
    }

    // One long wooden ruler, worn brass eyelet, engraved divisions.
    Box({0,5560,43},{8730,650,166},Maple);
    Lathe({-4100,5550,124},{-4100,5550,138},123,123,Brass);
    Lathe({-4100,5550,138},{-4100,5550,142},81,81,Ink);
    for (int I=0; I<163; ++I)
    {
        const double L = I%10==0 ? 230 : I%5==0 ? 152 : 85;
        Box({-3820.+I*49,5870-L*.5,128},{I%5 ? 7. : 15.,L,4},Ink);
    }
    for (int I=-10; I<=10; ++I)
        if (I%4!=0) Watch({I*337.,5302,127},-Y,2.77);

    // Gilt-edged books. Figures sit with their legs hanging over the cover.
    const C Covers[] = {Red,Teal,Navy};
    for (int I=0; I<3; ++I)
    {
        const double W = 4140-I*425., H = 391.;
        const V Base(4320+I*108,-6280-I*314,-40+I*441.0);
        const V Edge = Base+1130*Y;
        Box(Base+H*.5*Z,{W-60,2220,H},Linen);
        for (int J=1; J<8; ++J)
            Box(Edge+H*(J/8.)*Z-17*Y,{W-73,12,4},Maple);
        for (double Height : {0.,H}) Box(Base+Height*Z,{W+63,2330,50},Covers[I]);
        Box(Base-W*.5*X+H*.5*Z,{91,2310,H+33},Covers[I]);
        for (double D : {-1.,1.}) Box(Base-(W*.5+49)*X+759*D*Y+H*.5*Z,{11,72,H},Brass);
        for (int J=-5; J<=5; ++J)
            if (J!=I-4) Watch(Edge+(J*W/12.)*X-18*Y+(H+26)*Z,Y,2.58);
    }

    // Articulated anglepoise with twin links, tension spring, pivot screws
    // and a tilted enamel shade. The warm disk is visible from the pitch.
    const V Base(1090,-7440,-38), Hinge = Base+445*Z;
    const V Elbow = Hinge-1320*X+2240*Z, Head = Elbow+3730*X+1380*Y+1021*Z;
    Unshadowed.Lathe(Base,Base+210*Z,1100,1060,Yellow,44);
    Unshadowed.Lathe(Base+210*Z,Base+307*Z,1035,818,Gilt,44);
    Unshadowed.Lathe(Base+300*Z,Hinge+170*Z,298,228,Yellow,22);
    for (double D : {-1.,1.})
    {
        Unshadowed.Beam(Hinge+D*128*X,Elbow+D*128*X,92,Yellow);
        Unshadowed.Beam(Elbow+127*D*Z,Head+127*D*Z,89,Yellow);
    }
    for (const V P : {Hinge,Elbow,Head})
    {
        Unshadowed.Lathe(P-198*Y,P+198*Y,247,247,Yellow,24);
        Unshadowed.Lathe(P+198*Y,P+233*Y,144,144,Iron);
        Unshadowed.Lathe(P+233*Y,P+264*Y,84,84,Brass,8);
    }
    const V Spring = Hinge+295*X+160*Z, End = FMath::Lerp(Hinge,Elbow,.74)+159*X;
    Unshadowed.Beam(Hinge,Spring,81,Iron);
    V Last = Spring;
    for (int I=1; I<=124; ++I)
    {
        const V Next = FMath::Lerp(Spring,End,I/124.)+72*Radial(I*.94);
        Unshadowed.Beam(Last,Next,21,Iron);
        Last = Next;
    }
    const V Axis = V(.42,.59,-1).GetSafeNormal();
    const V Cap = Head+Axis*603, Rim = Cap+Axis*886;
    Unshadowed.Lathe(Head,Cap,337,348,Yellow,32);
    Unshadowed.Lathe(Head+Axis*231,Head+Axis*292,349,352,Iron,32);
    Unshadowed.Lathe(Cap,Cap+Axis*360,372,855,Yellow,42,false);
    Unshadowed.Lathe(Cap+Axis*360,Rim,855,1165,Yellow,42,false);
    Unshadowed.Lathe(Rim,Rim+Axis*74,1180,1180,Gilt,42,false);
    Lights.Lathe(Rim+Axis*48,Rim+Axis*60,1144,1144,Cream,44);
    Lights.Ball(Rim,277,Cream);

    // A dovetailed cabinet at the right corner. Bottom two drawers pulled
    // out by different amounts to let each row see the game.
    const V Chest(7970,6550,-36);
    Box(Chest+1280*Z,{2210,3120,2570},Stain);
    Box(Chest+2592*Z,{2360,3260,107},Wood);
    for (int I=0; I<3; ++I)
    {
        const double Extension = (2-I)*574.;
        const V Front = Chest-(1120+Extension)*X+(461+I*836)*Z;
        Box(Front,{122,2990,753},Wood);
        Box(Front-63*X,{27,2820,620},Stain);
        Box(Front-85*X,{34,2770,584},Wood);
        Lathe(Front-110*X,Front-230*X,100,103,Brass);
        Round(Front-245*X,{91,208,129},Gilt,14);
        if (I==2) continue;
        for (double D : {-1.,1.}) Box(Front+Extension*.5*X+D*1460*Y,{Extension,80,728},Maple);
        Box(Front+Extension*.5*X,{Extension,2850,307},Ink);
        for (int J=-3; J<=3; ++J) Watch(Front+J*378*Y+402*Z,-X,2.62);
    }

    // Two pencil boxes at the blue end and a glazed pencil cup.
    for (int Row=0; Row<2; ++Row)
    {
        const V P(-8270-Row*600.,-270,Row*613.-40);
        Box(P+301*Z,{2130,4650,604},Oak);
        Box(P+605*Z,{2210,4720,68},Maple);
        Box(P+1070*X+316*Z,{20,517,205},Brass);
        for (double S : {-1.,1.})
            for (int I=0; I<4; ++I) Box(P+1074*X+2238*S*Y+(84+I*132)*Z,{22,170,57},Walnut);
        for (int I=-6; I<=6; ++I)
            if (I%5!=0) Watch(P+1010*X+I*315*Y+640*Z,X,2.66);
    }
    const V Cup(-8740,-4240,-39);
    Lathe(Cup,Cup+1610*Z,617,782,Teal,36);
    Lathe(Cup+1610*Z,Cup+1690*Z,799,799,Linen,36);
    Lathe(Cup+1690*Z,Cup+1695*Z,728,728,Ink,36);
    for (int I=0; I<5; ++I)
    {
        const V Dir = Radial(I*2.39);
        const V A = Cup+1630*Z+377*Dir;
        const V B = A+(2040+Jitter(418))*Z+648*Dir;
        const V Tip = (B-A).GetSafeNormal();
        Lathe(A,B,129,129,I%2 ? Yellow : Red,6);
        Lathe(B,B+434*Tip,129,33,Maple,6);
        Lathe(B+434*Tip,B+546*Tip,34,0,Ink,6);
    }
    for (const V P : {V(-6530,7080,0),V(7640,-6730,0),V(6090,7990,0)})
    {
        Round(P,{1330,904,336},Walnut,12);
        for (int I=-1; I<=1; ++I)
        {
            const V A = P+I*550*X+Jitter(244)*Y+170*Z;
            const double H = 1630+Jitter(603);
            Lathe(A,A+H*.8*Z,76,46,Walnut);
            for (int J=0; J<6; ++J)
                Lathe(A+H*(.15+.115*J)*Z,A+H*(.55+.115*J)*Z,H*(.248-.023*J),0,J%2 ? Pine : Teal,11);
        }
    }
    // A rain-streaked view beyond the orange goal and shelves in the room.
    for (int I=-2; I<=2; ++I) Box({12500,I*6200.+1840,4340},{340,247,15500},Ink);
    for (double H : {-480.,7190.}) Box({12500,0,H},{440,27700,390},Stain);
    // The window occupies one wall. A pair of dark bookcases flank the desk.
    for (double D : {-1.,1.})
    {
        Box({0,14000*D,1400},{31500,500,17400},Ink);
        for (int J=0; J<4; ++J)
        {
            const V Shelf(0,12800*D,-1860+J*2710.);
            Box(Shelf,{27800,2110,240},Walnut);
            for (int I=-22; I<=22; ++I)
            {
                const double H = 1790+Jitter(483);
                const V A = Shelf+I*602*X;
                Box(A+(H*.5+128)*Z,{575,1680,H},Covers[Random.RandRange(0,2)]);
                for (double T : {.24,.83}) Box(A-842*D*Y+H*T*Z,{575,17,47},Brass);
            }
        }
    }
    Box({-15100,0,2740},{710,34700,20400},Ink);
    for (int J=0; J<4; ++J)
    {
        const V Shelf(-13960,0,-1210+J*2690.);
        Box(Shelf,{2010,26700,260},Walnut);
        for (int I=-24; I<=24; ++I)
        {
            const double H = 1860+Jitter(371);
            const V A = Shelf+I*529*Y;
            Box(A+(H*.5+139)*Z,{1540,506,H},Covers[Random.RandRange(0,2)]);
            for (double L : {.23,.85}) Box(A+775*X+L*H*Z,{25,506,64},Brass);
        }
    }
}

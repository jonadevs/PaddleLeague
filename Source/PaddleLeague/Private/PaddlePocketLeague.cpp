#include "PaddleVenue.h"
#include "PaddleGoalProps.h"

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
    // and a tilted enamel shade with a recessed, shaded bulb.
    const V Base(810,-8110,-38), Hinge = Base+445*Z;
    const V Elbow = Hinge-1320*X+2240*Z, Head = Elbow+3240*X+870*Y+1630*Z;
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
    const V Axis = V(.31,.38,-1).GetSafeNormal();
    const V Cap = Head+Axis*603, Rim = Cap+Axis*886;
    Unshadowed.Lathe(Head,Cap,337,348,Yellow,32);
    Unshadowed.Lathe(Head+Axis*231,Head+Axis*292,349,352,Iron,32);
    Unshadowed.Lathe(Cap,Cap+Axis*360,372,855,Yellow,42,false);
    Unshadowed.Lathe(Cap+Axis*360,Rim,855,1165,Yellow,42,false);
    Unshadowed.Lathe(Rim,Rim+Axis*74,1180,1180,Gilt,42,false);
    Unshadowed.Lathe(Rim-Axis*148,Rim-Axis*142,1058,1058,Maple,42);
    Unshadowed.Lathe(Rim-Axis*142,Rim-Axis*126,690,680,C(227,173,105),32);
    Lights.Ball(Rim-Axis*173,207,C(203,149,79));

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

    // A modeller's pegboard above the cabinet. Hooks, pliers, a folding
    // rule and a row of shallow drawers give the tools a familiar scale.
    const V Board(10200,6300,4790);
    Box(Board,{247,7740,5220},Stain);
    for (double D : {-1.,1.})
    {
        Box(Board+D*3850*Y,{364,160,5430},Oak);
        Box(Board+D*2630*Z,{364,7900,166},Oak);
    }
    for (int I=-15; I<=15; ++I)
    for (int J=-10; J<=10; ++J)
    {
        const V Hole = Board+I*234*Y+J*233*Z;
        Lathe(Hole-121*X,Hole-132*X,42,42,Ink,7);
    }
    for (int I=-2; I<=2; ++I)
    {
        const V Hook = Board-377*X+I*1398*Y+(I%2 ? 905 : 1277)*Z;
        Beam(Hook+366*Z+266*X,Hook+366*Z-55*X,77,Brass);
        if (I==0)
        {
            Box(Hook-459*Z,{106,204,2580},Maple);
            Box(Hook+590*Z,{159,1180,237},Gilt);
            for (int J=0; J<28; ++J)
                Box(Hook-58*X+(342-J*73)*Z-41*Y,{14,J%5 ? 63. : 120.,12},Ink);
            continue;
        }
        const C Grip = I%2 ? Red : Teal;
        for (double D : {-1.,1.})
        {
            const V Bend = Hook+D*356*Y-698*Z;
            Beam(Hook+D*190*Y+332*Z,Hook+D*72*Y+641*Z,149,Iron);
            Beam(Hook+D*190*Y+332*Z,Hook,178,Iron);
            Beam(Hook,Bend,132,Iron);
            Lathe(Bend+D*33*Y-715*Z,Bend+255*Z-D*113*Y,111,113,Grip,10);
        }
        Lathe(Hook+128*X,Hook-132*X,203,203,Iron);
        Lathe(Hook-131*X,Hook-154*X,98,98,Brass);
    }
    // The shallow drawers sit on a continuous bench under the pegboard.
    Box({9670,6370,605},{1150,7230,1300},Stain);
    Box({9630,6370,1207},{1390,7410,103},Maple);
    Box({10090,6370,2076},{301,7240,1740},Walnut);
    for (int I=-2; I<=2; ++I)
    for (int J=0; J<3; ++J)
    {
        const V Drawer(9510,6370+I*1410.,1530+J*551.);
        Box(Drawer,{924,1370,537},Wood);
        Box(Drawer-466*X,{47,839,280},Brass);
        Box(Drawer-501*X,{32,710,177},Linen);
        Beam(Drawer-577*X-223*Y,Drawer-577*X+223*Y,86,Iron);
    }

    // Elevated clockwork railway, visible across the right touchline.
    const V Track(0,6570,1450);
    Box(Track-84*Z,{10440,847,163},Walnut);
    for (int I=-5; I<=5; ++I)
    {
        const V Pier = Track+I*987*X-145*Z;
        for (double D : {-1.,1.})
        {
            Beam(Pier+D*335*Y,Pier+D*501*Y-1340*Z,118,Wood);
            if (I<5) Beam(Pier+D*338*Y, Pier+987*X+D*502*Y-1290*Z,77,Oak);
            if (I>-5) Beam(Pier+D*338*Y, Pier-987*X+D*502*Y-1290*Z,77,Oak);
        }
        Box(Pier,{212,1000,171},Maple);
    }
    for (int I=-26; I<=26; ++I) Box(Track+193*I*X+32*Z,{97,785,66},Oak);
    for (double D : {-1.,1.}) Box(Track+D*261*Y+88*Z,{10370,48,59},Iron);
    const C Maroon(151,35,29), Glass(48,65,68);
    for (int I=0; I<4; ++I)
    {
        const V Carriage = Track+(3480-I*2210)*X+246*Z;
        Box(Carriage+86*Z,{2130,715,145},Iron);
        Box(Carriage+452*Z,{2048,773,631},Maroon);
        Box(Carriage+245*Z,{2067,799,138},Cream);
        Box(Carriage+765*Z,{2050,808,102},Navy);
        Round(Carriage+801*Z,{1010,406,122},Iron,16);
        for (double D : {-1.,1.})
        {
            for (int J=-4; J<=4; ++J)
            {
                const V Window = Carriage+D*394*Y+J*210*X+555*Z;
                Box(Window,{168,37,266},Brass);
                if (I==0 && J<3) Box(Window+D*18*Y,{129,29,221},Glass);
                else Lights.Box(Window+D*18*Y,{129,29,221},C(171,116,54));
            }
            for (int J : {-4,-3,3,4})
            {
                const V Hub = Carriage+D*337*Y+J*212*X;
                Lathe(Hub-103*D*Y,Hub+65*D*Y,127,127,Iron);
                Lathe(Hub+64*D*Y,Hub+79*D*Y,77,77,Brass);
            }
            if (!I)
            {
                const V Nose = Carriage+1040*X+D*199*Y;
                Box(Nose+573*Z,{45,304,231},Glass);
                Lathe(Nose+340*Z,Nose+42*X+340*Z,91,91,Brass);
                Lights.Ball(Nose+60*X+340*Z,66,C(194,142,71));
            }
        }
        if (!I) Round(Carriage+1003*X+304*Z,{231,380,212},Maroon,16);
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
    // A short second route between two stacks of hollow book covers.
    const V Viaduct = Railway::Deck;
    Box(Viaduct,{761,7300,118},Wood);
    for (double D : {-1.,1.})
    {
        Box(Viaduct+212*D*X+84*Z,{42,7310,46},Brass);
        for (int I=0; I<3; ++I)
            Box(Viaduct+D*(716+I*1082)*Y-489*Z,{561,208,893},Walnut);
        const V Portal = Viaduct+Railway::PortalY*D*Y;
        Box(Portal-495*X+542*Z,{150,2150,3130},Teal);
        Box(Portal+2110*Z,{1340,2220,101},Stain);
        Box(Portal+2040*Z,{1211,2180,73},Linen);
        for (double H : {68.,1650.,1770.})
            Box(Portal-577*X+H*Z,{24,2166,53},Brass);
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

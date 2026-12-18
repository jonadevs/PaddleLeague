#include "PaddleVenue.h"
#include "PaddleGoalProps.h"

void PaddleVenue::FScene::NightMail()
{
    Hall(true);
    const C Snow(162,192,218), Ink(27,39,55), Glow(255,154,56), Twine(239,205,158),
        Van(182,33,32), Metal(89,101,109), Canvas(201,170,127);
    const C Kraft(183,125,68), Shadow(33,24,28);
    Coat(Finish::Canvas,{Canvas});
    Coat(Finish::Paper,{Kraft,Twine});
    Coat(Finish::Enamel,{Van,Red});
    Coat(Finish::Alloy,{Metal});
    Box({0,0,-432},{38100,33100,598},Snow);
    for (int I=0; I<28; ++I)
    {
        const double A = I*2.4;
        if (FMath::Cos(A)>.54) continue;
        V P = Radial(A)*(14300+Jitter(2040))-143*Z;
        for (int J=0; J<4; ++J)
        {
            V B = P+J*599*Z;
            Lathe(B,B+1720*Z,1030-145*J,0,Ink,10);
            Lathe(B+227*Z,B+1790*Z,930-129*J,0,Snow,10);
        }
    }
    // A red postal van parked across the glass gable. Headlights point along the dock.
    const V Car(10700,-4830,-127);
    Box(Car+464*Z,{924,2160,569},Van);
    Box(Car+879*Z-338*Y,{914,1489,587},Van);
    Box(Car+1173*Z-335*Y,{946,1532,77},Snow);
    Box(Car+870*Z+533*Y,{880,737,426},Ink);
    Box(Car+1110*Z+559*Y,{925,815,84},Van);
    Box(Car+246*Z+1065*Y,{979,105,117},Metal);
    Box(Car+750*Z+972*Y,{940,325,52},Snow);
    for (double D : {-1.,1.})
    {
        for (double L : {-1.,1.})
        {
            const V P = Car+D*389*X+L*690*Y+218*Z;
            Lathe(P,P+D*112*X,216,216,Ink,18);
            Lathe(P+D*112*X,P+D*127*X,127,127,Metal,18);
        }
        Lights.Box(Car+D*319*X+1087*Y+521*Z,{178,37,139},Glow);
        const V Emblem = Car+D*469*X-362*Y+723*Z;
        Box(Emblem,{18,566,324},Linen);
        for (double L : {-1.,1.}) Beam(Emblem+21*D*X+259*L*Y+157*Z,Emblem+21*D*X-34*Z,28,Van);
    }
    auto Parcel = [&](V P,double S)
    {
        Box(P+97*S*Z,V(283,197,194)*S,Random.FRand()>.27 ? Kraft : Twine);
        Box(P+97*S*Z,V(10,202,199)*S,Linen);
        Box(P+97*S*Z,V(287,10,197)*S,Linen);
        Box(P+S*V(71,45,99),V(77,47,202)*S,Red);
    };
    // Raised parcel chute and open receiving bin at the glazed end.
    using namespace MailChute;
    Beam(Entry,Exit,839,Metal,83);
    for (double D : {-1.,1.})
    {
        const V Lip = 397*D*X+100*Z;
        Beam(Entry+Lip,Exit+Lip,53,Red,145);
        Beam(Entry+397*D*X,Entry+397*D*X-(Entry.Z+40)*Z,75,Iron);
        Box(Bin+480*D*X+350*Z,{77,1480,839},Oak);
        Box(Bin+480*D*X+784*Z,{103,1514,82},Red);
        Box(Bin+714*D*Y+350*Z,{928,71,838},Walnut);
    }
    Box(Entry-600*Y+320*Z,{860,565,879},Iron);
    Box(Entry-600*Y+740*Z,{930,635,108},Red);

    // Dock scales, the work bench and rows of sorting pigeonholes.
    for (double D : {-1.,1.})
    {
        const V P(0,5810*D,D>0 ? 1080 : 210);
        Box(P-132*Z,{13230,1840,260},Walnut);
        Box(P,{13300,1870,72},Oak);
        Rail(P-926*D*Y-6600*X+37*Z,P-926*D*Y+6600*X+37*Z,184,D>0 ? Red : Iron,48);
        for (int I=-3; I<=3; ++I)
        {
            const V Bay = P+I*1830*X;
            Box(Bay-582*Z+624*D*Y,{148,169,1161},Walnut);
            if (D>0 || I%2)
            {
                Box(Bay+1020*D*Y+769*Z,{1720,103,1590},Shadow);
                for (int J=0; J<=5; ++J)
                {
                    Box(Bay+V(0,847*D,46.+311*J),{1730,350,42},Walnut);
                    Box(Bay+V(0,672*D,49.+311*J),{1730,28,34},Oak);
                    Box(Bay+V(-853.+341*J,847*D,804),{38,333,1550},Walnut);
                    for (int K=-2; K<=2 && J<5; ++K)
                        if (Random.FRand()<.52) Parcel(Bay+V(K*341.,819*D,69.+311*J),.74);
                }
                Lights.Box(Bay+V(0,540*D,1720),{979,103,46},Glow);
            }
            if (I%2==0 || D>0)
            {
                Watch(Bay-705*D*Y+36*Z,-D*Y,1.96,true);
                Watch(Bay-599*D*Y+254*X+36*Z,-D*Y,1.8,true);
            }
            if (D<0)
            {
                const V Sack = Bay-185*D*Y+35*Z-580*X;
                // A flat foot, one slouched shoulder and deep flutes at the drawstring.
                const V Lean = X*(23.*FMath::Sin(I*2.7))+Y*19.;
                const auto Fold = [&](int J,int K)
                {
                    constexpr double Heights[] = {0,20,85,217,338,418,467,501,562};
                    constexpr double Radii[] = {139,184,205,202,173,116,67,81,120};
                    const double A = K*UE_TWO_PI/32., T = Heights[J]/562.;
                    const double Gather = .024+.092*T*T;
                    const double Wrinkle = FMath::Cos(6.*A+T*3.+I)+.53*FMath::Sin(9.*A-.7*T);
                    const double W = Radii[J]*(1.+Gather*Wrinkle+.065*FMath::Cos(3.*A+I+T));
                    return Sack+Lean*T+W*Radial(A)*V(1.,.89,0.)+
                        Z*(Heights[J]+(J==8 ? 12.*Wrinkle : 14.*FMath::Sin(T*3.8)*FMath::Sin(A+I)));
                };
                auto& Bag = Parts.FindOrAdd(Canvas);
                for (int K=0; K<32; ++K)
                {
                    for (int J=0; J<8; ++J)
                        Bag.AddFace(Fold(J,K),Fold(J,K+1),Fold(J+1,K+1),Fold(J+1,K));
                    Bag.AddTriangle(Fold(8,K),Fold(8,K+1),Sack+Lean+520*Z);
                }
                const V Tie = Sack+Lean*.83+466*Z;
                Lathe(Tie-12*Z,Tie+14*Z,84,82,Red,20);
                Ball(Tie+84*Y,21,Twine);
                Beam(Tie+84*Y,Tie+117*Y-62*Z-26*X,11,Twine);
                Parcel(Sack-395*X,1.15);
            }
        }
    }
    // Parcels on a roller conveyor underneath the gallery. The belt
    // turns toward the loading doors beyond the blue goal.
    auto Belt = [&](V P,V Along,int Count)
    {
        const V Side = Z.Cross(Along);
        for (double D : {-1.,1.})
            Beam(P+D*282*Side,P+D*282*Side+Count*74*Along,57,Iron,165);
        for (int I=0; I<Count; ++I)
        {
            const V B = P+74*I*Along;
            Lathe(B-259*Side,B+259*Side,34,34,Metal,8,false);
            if (I%15==0) Beam(B-260*Z,B,85,Iron);
            if (I%9==4) Parcel(B+34*Z,1.+Jitter(.36));
        }
    };
    Belt({-7070,5250,212},X,188);
    Belt({-7380,-5880,212},Y,155);
    Box({-8780,0,1350},{228,14500,2770},Walnut);
    for (int I=-2; I<=2; ++I)
    {
        const V P(-8560,I*2610.,0);
        Box(P+1060*Z,{187,2480,2140},Oak);
        for (double D : {-1.,1.})
        {
            Beam(P+130*X+D*1150*Y,P+130*X+2050*Z-D*1150*Y,92,Walnut);
            Box(P+133*X+D*1030*Y+1080*Z,{128,117,2160},Walnut);
        }
        Lights.Box(P+180*X+2460*Z,{94,661,146},Glow);
    }
    for (int J=0; J<17; ++J)
        Box({6950,4900.+J*116,66.*J},{565,124,69},Oak);
    for (double D : {-1.,1.})
        Rail({6950+283*D,4900,30},{6950+283*D,6756,1086},192,Red,9);
}

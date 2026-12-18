#include "PaddleGoalShow.h"
#include "PaddleCourtStyle.h"
#include "PaddleVenue.h"
#include "PaddleGoalProps.h"

// The moving parts share a mesh per finish. Keep the vertex order fixed and
// derive every pose from goal time, including late arrivals on a client.
namespace PaddleCelebration
{
    using namespace PaddleVenue;
    using E = EPaddleVisualStyle;
    const C TeamLight(0,0,255), Pearl(255,251,225), Gold(255,172,46);
    const C Petal(247,153,98), Jade(42,176,112);

    double Window(double T, double Attack, double Hold, double Release)
    {
        return FMath::SmoothStep(0.,Attack,T)*(1.-FMath::SmoothStep(Hold,Release,T));
    }

    void Sheet(FShapes& Art, C Color, V A, V B, V Tip)
    {
        auto& Mesh = Art.Parts.FindOrAdd(Color);
        Mesh.AddTriangle(A,B,Tip);
        Mesh.AddTriangle(B,A,Tip);
    }

    // Classic's recessed gallery becomes a pair of outward-running marquees.
    void Chase(FShapes& Art, double T, double End)
    {
        const V Wall(End*(APaddleArena::RecessHalfLength-75.),0,1430);
        for (double D : {-1.,1.})
        for (int I=0; I<12; ++I)
        {
            const double Age = T-.046*I;
            const double Scale = Window(Age,.09,.36,.91);
            const V P = Wall+D*(90.+I*157.)*Y;
            for (double S : {-1.,1.})
            {
                const V Tip = P+57.*D*Y;
                const V Tail = Tip+Scale*(S*138.*Z-99.*D*Y);
                Art.Beam(Tail,Tip,39.*Scale,TeamLight);
                Art.Beam(Tail-22.*End*X,Tip-22.*End*X,10.*Scale,Pearl);
            }
        }
    }

    // Launch from just beyond the end boards. Ribbon samples trail the
    // ballistic head and curl as they lose speed.
    void Streamers(FShapes& Art, double T, double End)
    {
        FRandomStream Stream(517);
        for (double D : {-1.,1.})
        for (int I=0; I<34; ++I)
        {
            const double Age = T-Stream.FRandRange(.015f,.22f);
            const V Mouth(End*6310.,D*2050.,220.);
            const V Launch(End*Stream.FRandRange(80.f,930.f),D*Stream.FRandRange(-2090.f,2350.f),
                Stream.FRandRange(3450.f,6420.f));
            const double Phase = I*4.3;
            const auto Point = [&](double At)
            {
                const double U = FMath::Max(0.,At);
                return Mouth+U*Launch-5170.*U*U*Z+79.*FMath::Sin(Phase+23.*U)*Y;
            };
            const C Color = I%2 ? TeamLight : I%4 ? Pearl : Gold;
            const double W = Stream.FRandRange(18.f,36.f)*Window(Age,.07,.8,1.26);
            auto& Mesh = Art.Parts.FindOrAdd(Color);
            for (int J=0; J<12; ++J)
            {
                const auto Edge = [&](int K,double Side)
                {
                    const double At = Age-.023*K;
                    return Point(At)+Side*W*(1.-K*.075)*Radial(Phase+31.*At);
                };
                const V A=Edge(J,1), B=Edge(J,-1), P=Edge(J+1,-1), Q=Edge(J+1,1);
                Mesh.AddFace(A,B,P,Q);
                Mesh.AddFace(Q,P,B,A);
            }
            // Small squares separate from the ribbon and tumble more slowly.
            for (int J=0; J<3; ++J)
            {
                const double U = FMath::Max(0.,Age-.037*J);
                const V P = Mouth+U*(Launch+Y*(J-1)*580.)-4950.*U*U*Z;
                Art.Box(P,{W*1.12,W*.16,W*1.64},Color,FRotator(U*680.+I*31.,I*131.,U*421.+J*62.));
            }
        }
    }

    // Gulls lift from the quay in two staggered groups, bank and glide.
    void Gulls(FShapes& Art, double T, double End)
    {
        for (int I=0; I<17; ++I)
        {
            const double D = I%2 ? 1. : -1.;
            const double Age = FMath::Max(0.,T-.018*I);
            const double Size = Window(Age,.21,.9,1.46-.018*I)*(.91+.19*FMath::Sin(17.*I));
            const double Wing = .46*FMath::Sin(20.*Age+I*3.)*(1.-FMath::SmoothStep(.72,1.17,Age));
            const V P(7620.+92.*I+Age*1690.,D*(380.+I*132.+Age*(2050.+620.*FMath::Sin(5.*I)))-480.*End*Age,
                70.+(1680.+65.*I)*(1.-FMath::Exp(-2.2*Age))+310.*FMath::Cos(4.*I+Age));
            const V Forward = V(.83,D,.22).GetSafeNormal()*Size;
            const V Span = V(-D,.83,.25*FMath::Cos(5.*Age+I)).GetSafeNormal()*Size;
            const V Up = Size*Z;
            Art.Round(P,{83.*Size,44.*Size,35.*Size},Pearl,6);
            for (double S : {-1.,1.})
            {
                const V Joint = P+S*157.*Span+(74.+Wing*195.)*Up;
                const V Tip = P+S*352.*Span-63.*Forward+(32.+Wing*423.)*Up;
                Sheet(Art,Pearl,P-102.*Forward,P+53.*Forward,Joint);
                Sheet(Art,Pearl,P-102.*Forward,Joint,Joint-83.*Forward);
                Sheet(Art,Pearl,Joint-83.*Forward,Joint,FMath::Lerp(Joint,Tip,.76)-22.*Forward);
                Sheet(Art,Navy,Joint-79.*Forward,FMath::Lerp(Joint,Tip,.76),Tip);
                Sheet(Art,Pearl,P,P-131.*Forward+S*58.*Span,P-87.*Forward);
            }
        }
    }

    // Vents sit between the brass columns. Turn each bank about its top
    // hinges and let the gust pick up individual leaves from the planters.
    void Vents(FShapes& Art, double T, double End)
    {
        for (double D : {-1.,1.})
        for (int I=0; I<4; ++I)
        {
            const double Age = T-.115*(End>0. ? 3-I : I);
            const V Bay = VentBay(I,D);
            const double Open = Window(Age,.24,.68,1.14);
            const double Angle = Open*1.29;
            for (int J=0; J<4; ++J)
            {
                const V Pin = Bay-J*191.*Z;
                const V Drop = -D*FMath::Sin(Angle)*Y-FMath::Cos(Angle)*Z;
                Art.Box(Pin+89.*Drop,{1920,35,177},Brass,FRotator(0,0,D*FMath::RadiansToDegrees(Angle)));
                Art.Beam(Pin+173.*Drop-961.*X,Pin+173.*Drop+961.*X,26.,Gold);
            }
            for (int J=0; J<21; ++J)
            {
                const double U = FMath::Max(0.,Age-.008*J);
                const double A = J*13.7+U*8.;
                const double Size = 1.36*Window(U,.13,.61,.97);
                const V P = Bay+X*(893.*FMath::Sin(J*2.7)-End*U*1040.)-D*(648.+307.*FMath::Sin(A))*Y
                    +(-1620.+U*(4570.+790.*FMath::Sin(J*8.))-3280.*U*U)*Z;
                const V Tip = Size*V(91.*FMath::Cos(A),44.*FMath::Sin(A),76.*FMath::Sin(A));
                const V Side = 42.*Size*V(-FMath::Sin(A),.45,FMath::Cos(A));
                for (double S : {-1.,1.})
                    Sheet(Art,J%3 ? Jade : Petal,P-Tip,P+Tip,P+S*Side);
            }
        }
    }

    // A toothed crank lifts a concertina of card. Each fold shares its
    // bottom edge with the next, with a second ink for the shaded face.
    void Valley(FShapes& Art, double T, double End)
    {
        const double Open = Window(T,.53,.93,1.48);
        const V Hub(6790.*End,-2730.,810.);
        for (int I=0; I<12; ++I)
        {
            const double A = I*UE_TWO_PI/12.+UE_TWO_PI*FMath::SmoothStep(0.,1.45,T);
            const V Radius = Y*FMath::Cos(A)+Z*FMath::Sin(A);
            const V Next = Y*FMath::Cos(A+UE_TWO_PI/12.)+Z*FMath::Sin(A+UE_TWO_PI/12.);
            Art.Beam(Hub+Radius*379.,Hub+Next*379.,Open*81.,Brass);
            if (I%2==0) Art.Beam(Hub,Hub+Radius*375.,Open*42.,Gold);
            Art.Beam(Hub+Radius*368.,Hub+Radius*467.,Open*93.,Brass);
            if (!I)
            {
                const V Handle = Hub-136.*End*X+Radius*287.;
                Art.Beam(Hub-136.*End*X,Handle,Open*93.,Walnut);
                Art.Round(Handle-108.*End*X,V(144,93,93)*Open,Red,10);
            }
        }
        Art.Beam(Hub+98.*End*X,Hub+98.*End*X-850.*Z,Open*128.,Walnut);
        Art.Box(Hub-49.*End*X,{110.*Open,172.*Open,172.*Open},Brass);
        for (int I=-3; I<=3; ++I)
        {
            const double Lift = Window(T-.074*FMath::Abs(I),.48,.87,1.25);
            const V Base(7460.*End,I*1100.,-50.);
            const double Angle = 1.56*Lift;
            const V Up = FMath::Cos(Angle)*End*X+FMath::Sin(Angle)*Z;
            const V Peak = Base+Up*(1670.+589.*FMath::Cos(3.*I)+I*91.);
            for (double D : {-1.,1.})
            {
                const V Foot = Base+D*1090.*Y+289.*End*X;
                const C Color = D>0. ? C(51,123,128) : C(107,177,150);
                Sheet(Art,Color,Base,Foot,Peak);
                const V Cap = Peak-18.*X*End;
                Sheet(Art,Linen,Cap,FMath::Lerp(Cap,Foot,.28)-15.*End*X,FMath::Lerp(Cap,Base,.36)-12.*End*X);
                const V Tree = Base-End*341.*X+D*404.*Y;
                for (int J=0; J<3; ++J)
                {
                    const V P = Tree+J*229.*Up;
                    const V Spread = (339.-72.*J)*Y;
                    Sheet(Art,J%2 ? Jade : Pine,P-Spread,P+Spread,P+492.*Up);
                }
            }
        }
    }

    // A stamped parcel slides along the gable chute, then throws up
    // a handful of labels as it drops into the hopper.
    void Delivery(FShapes& Art, double T)
    {
        const double U = FMath::Clamp((T-.09)/.79,0.,1.);
        const double Fall = FMath::Max(0.,T-.88);
        const double Size = Window(T,.13,1.08,1.22);
        using namespace MailChute;
        const V Center = FMath::Lerp(Entry,Exit,U*U)+350.*Z+Fall*(2250.*Y-(3000.+6200.*Fall)*Z);
        const double R = FMath::Atan2(Entry.Z-Exit.Z,Exit.Y-Entry.Y)+.046*FMath::Sin(19.*T)+2.4*Fall;
        const FRotator Rotation(0.,0.,FMath::RadiansToDegrees(R));
        const auto Box = [&](V Offset,V Extent,C Color)
        {
            Art.Box(Center+Rotation.RotateVector(Size*Offset),Extent*Size,Color,Rotation);
        };
        Box(V::ZeroVector,{534,760,582},TeamLight);
        Box(V::ZeroVector,{552,72,600},Linen);
        Box(V::ZeroVector,{547,770,49},Linen);
        Box({-278,-164,155},{19,202,130},Pearl);
        for (int J=0; J<3; ++J) Box({-292,-164,130.+J*29},{10,143,12},Iron);
        Box({-278,226,154},{19,110,110},Red);
        for (int I=0; I<17; ++I)
        {
            const double A = I*2.4;
            const double Age = FMath::Max(0.,T-.98);
            const V P = Bin+855.*Z+Age*(1820.*Radial(A)+Z*(2550.+657.*FMath::Sin(I*3.)))-6020.*Age*Age*Z;
            Art.Box(P,V(24,67,133)*Window(Age,.06,.24,.49),I%2 ? Gold : Pearl,FRotator(Age*690.,I*27.,Age*370.));
        }
    }

    // Clockwork express between the book tunnels on the end viaduct.
    void Express(FShapes& Art, double T, double End)
    {
        const double U = T/1.49;
        const V Front = Railway::Deck+End*(-4670.+U*11260.)*Y+373.*Z;
        for (int I=0; I<2; ++I)
        {
            const V P = Front-1760.*I*End*Y;
            Art.Box(P,{614,1690,153},Iron);
            Art.Box(P+318.*Z,{610,1600,515},I ? TeamLight : Red);
            Art.Box(P+208.*Z,{636,1630,59},Gold);
            Art.Box(P+623.*Z,{707,1700,105},Navy);
            for (int J=-2; J<=2; ++J)
            {
                const V WindowCenter = P+J*303.*Y+423.*Z;
                Art.Box(WindowCenter,{628,243,235},Iron);
                Art.Box(WindowCenter,{645,168,173},Pearl);
            }
            for (double D : {-1.,1.})
            for (double S : {-1.,1.})
            {
                const V Axle = P+D*515.*Y-137.*Z;
                Art.Lathe(Axle,Axle+S*329.*X,178.,178.,Iron,12);
                Art.Lathe(Axle+S*335.*X,Axle+S*354.*X,80.,80.,Gold,10);
            }
        }
        const V Stack = Front+End*505.*Y+676.*Z;
        Art.Lathe(Stack,Stack+207.*Z,93.,148.,Brass);
        Art.Ball(Front+End*846.*Y+365.*Z,111.,Gold);
        for (int J=0; J<10; ++J)
        {
            const double Age = FMath::Max(0.,T-.19-J*.102);
            const V P = Stack+Z*(190.+1920.*Age)-End*Y*Age*5650.;
            Art.Round(P,V(196,287,197)*Window(Age,.22,.29,.46),Pearl,8);
        }
        // Keep the train inside the book covers at both extremes. Collapse
        // hidden sections behind the tunnel walls without changing topology.
        for (auto& Pair : Art.Parts)
            for (auto& Point : Pair.Value.Vertices)
                Point.Y = FMath::Clamp(Point.Y,-Railway::PortalY,Railway::PortalY);
    }

    void Pose(FShapes& Art, E Venue, double T, double End)
    {
        switch (Venue)
        {
        case E::Classic: Chase(Art,T,End); break;
        case E::Stadium: Streamers(Art,T,End); break;
        case E::Cove: Gulls(Art,T,End); break;
        case E::Glasshouse: Vents(Art,T,End); break;
        case E::PaperValley: Valley(Art,T,End); break;
        case E::NightMail: Delivery(Art,T); break;
        case E::PocketLeague: Express(Art,T,End); break;
        default: checkNoEntry(); break;
        }
    }

    bool Lit(C Key) { return Key==TeamLight || Key==Pearl || Key==Gold; }
    FLinearColor Tint(C Key, FLinearColor Team)
    {
        if (Key==TeamLight) return Team;
        return FLinearColor::FromSRGBColor(Key)*(Lit(Key) ? 1.55f : 1.f);
    }
}

void FPaddleGoalShow::BuildScenery(APaddleCourtStyle& Court, UMaterialInterface* Paint, UMaterialInterface* Glow)
{
    using namespace PaddleCelebration;
    FShapes Art;
    Pose(Art,Venue,0.,1.);
    for (const auto& Pair : Art.Parts)
    {
        auto* Mesh = PaddleVisuals::AddMesh(Court,Pair.Value,Lit(Pair.Key) ? Glow : Paint,Tint(Pair.Key,FLinearColor::Black));
        Mesh->SetVisibility(Venue==E::Glasshouse && (Pair.Key==Brass || Pair.Key==Gold));
        Scenery.Add(Pair.Key,Mesh);
    }
}

void FPaddleGoalShow::UpdateScenery(double T, double End, FLinearColor Team, bool Active)
{
    using namespace PaddleCelebration;
    FShapes Art;
    if (Active || Venue==E::Glasshouse) Pose(Art,Venue,T,End);
    if (Venue==E::PocketLeague || Venue==E::NightMail || Venue==E::Stadium) Team *= .36f;
    for (const auto& Pair : Scenery)
    {
        if (Active || (Venue==E::Glasshouse && (Pair.Key==Brass || Pair.Key==Gold)))
            Animate(*Pair.Value,Art.Parts.FindChecked(Pair.Key),Tint(Pair.Key,Team));
        else Pair.Value->SetVisibility(false);
    }
}

#include "PaddleVenue.h"
#include "PaddleGoalShow.h"

void PaddleVenue::FScene::Totality()
{
    const C Sand(167,112,92), Rock(114,76,80), Dust(196,139,112), Stucco(211,185,158),
        Panel(217,207,191), Rim(167,162,165), Metal(65,61,83), Glow(255,154,58);
    Coat(Finish::Stone,{Sand,Rock,Dust});
    Coat(Finish::Plaster,{Stucco});
    Coat(Finish::Enamel,{Panel,Rim});
    Coat(Finish::Alloy,{Metal});
    Lathe({0,0,-3320},{0,0,-35},23100,13900,Sand,41);
    // Long eroded shelves beyond the observatory break up the mesa edge.
    Box({0,0,-6820},{286000,286000,4890},Rock);
    for (int I=-10; I<=10; ++I)
    {
        const V Mesa(I*3420.,-24500+Jitter(4600),-4410);
        const double H = 3780+Jitter(2140);
        const double W = 3940+Jitter(2140);
        Lathe(Mesa,Mesa+.66*H*Z,W*1.6,W,Sand,9);
        Lathe(Mesa+.66*H*Z,Mesa+H*Z,W,W*.87,Rock,9);
        Lathe(Mesa+H*Z,Mesa+(H+161)*Z,W*.91,W*.91,Dust,9);
    }
    for (int I=0; I<145; ++I)
    {
        const double A = I*2.4;
        const double R = 15100+Jitter(4100);
        const V P = R*Radial(A);
        const double H = 2700+Jitter(1200);
        const double W = 2130+Jitter(1480);
        Lathe(P-4800*Z,P+(H-4800)*Z,W*1.6,W,Sand,8);
        Lathe(P+(H-4800)*Z,P+(H-4420)*Z,W,W*.88,I%3 ? Rock : Dust,8);
    }
    // Each telescope is a parabolic bowl with radial seams and a braced
    // truss under the panels. The feed sits on the axis above its focus.
    auto Telescope = [&](V P, double R, V Axis)
    {
        Axis.Normalize();
        const V U = Axis.Cross(Z).GetSafeNormal(), W = Axis.Cross(U);
        Lathe(P-600*Z,P+.17*R*Z,R*.69,R*.6,Rock,24);
        Lathe(P+.17*R*Z,P+.76*R*Z,.28*R,.17*R,Stucco,12);
        Lathe(P+.64*R*Z,P+.69*R*Z,R*.32,R*.32,Metal,24);
        const V Hub = P+.92*R*Z;
        const V Feed = Hub+R*.93*Axis;
        Lathe(P+.69*R*Z,Hub,R*.125,R*.16,Metal);
        // The pedestal stays fixed while the bowl, truss and feed turn together.
        auto& Head = Dishes.AddDefaulted_GetRef();
        Head.Hub = Hub;
        Head.Axis = Axis;
        Head.Beacon.Ball(Feed,.022*R,Red);
        Head.Lathe(Feed-.17*R*Axis,Feed,.049*R,.035*R,Rim);
        for (int I=0; I<32; ++I)
        {
            auto Dish = [&](int J,double F)
            {
                const double A = J*UE_TWO_PI/32;
                return Hub+R*F*(FMath::Cos(A)*U+FMath::Sin(A)*W+.286*F*Axis);
            };
            for (int J=0; J<6; ++J)
            {
                const double F = J/6., T = (J+1)/6.;
                V A = Dish(I,F), B = Dish(I,T), Q = Dish(I+1,T), S = Dish(I+1,F);
                {
                    auto& M = Head.Parts.FindOrAdd((I+J)%7==0 ? Rim : Panel);
                    if (J==0) M.AddTriangle(A,B,Q);
                    else M.AddFace(A,B,Q,S);
                }
                const V Drop = Axis*21;
                {
                    auto& Back = Head.Parts.FindOrAdd(Rim);
                    if (J==0) Back.AddTriangle(A-Drop,Q-Drop,B-Drop);
                    else Back.AddFace(S-Drop,Q-Drop,B-Drop,A-Drop);
                }
                Head.Beam(A,B,12,Rim);
                Head.Beam(B,Q,J==5 ? 41 : 10,Rim);
            }
            if (I%2) continue;
            const V Knee = Dish(I,.72)-.147*R*Axis;
            Head.Beam(Hub-80*Z,Knee,35,Metal);
            Head.Beam(Knee,Dish(I,1.),24,Metal);
            Head.Beam(Knee,Dish(I+2,.72),19,Metal);
            Head.Beam(Knee,Dish(I,.46),23,Metal);
            Head.Beam(Knee,Dish(I+2,.72)-.147*R*Axis,24,Metal);
            if (I%8==0) Head.Beam(Dish(I,.75),Feed,27,Rim);
        }
    };
    Telescope({-1740,-9210,603},2950,{.47,.78,.61});
    Telescope({10020,-8510,750},2530,{-.23,.48,.84});
    Telescope({-13400,4480,450},1980,{-.27,-.63,.88});
    for (int I=-15; I<=15; ++I)
    {
        const V P(I*857.,-8610+Jitter(712),-249);
        Round(P,{1660,2170,1360+Jitter(477)},I%3 ? Rock : Sand,9);
        Round(P+1930*Y,{930,966,742+Jitter(231)},I%2 ? Dust : Sand);
    }
    for (int I=0; I<4; ++I)
    {
        const V P(1240,-5100.-I*308,104.+I*122);
        Box(P-392*Z,{6310,362,765},I%2 ? Sand : Dust);
        Box(P,{6310,369,46},Stucco);
        for (int J=-10; J<=10; ++J)
            if (Random.FRand()<.41) Watch(P+J*294*X+139*Y+26*Z,Y,1.9);
        for (double D : {-1.,1.}) Lights.Box(P+D*3030*X+182*Y-58*Z,{93,13,28},Glow);
    }
    // A ribbon window below the viewing terrace and a small telescope on the roof.
    for (double D : {-1.,1.})
    {
        V P(3380*D,5280,-31);
        Box(P+1590*Y+353*Z,{5710,810,724},Stucco);
        Box(P+70*Y+363*Z,{5550,119,663},Metal);
        Box(P+860*Y+93*Z,{5980,1990,213},Stucco);
        Box(P+860*Y+752*Z,{5990,1980,187},Stucco);
        for (int I=-5; I<=5; ++I)
        {
            V PanelBase = P+I*490*X;
            Lights.Box(PanelBase+415*Z,{468,59,441},I%3 ? C(148,95,54) : C(92,70,56));
            Box(PanelBase-47*Y+617*Z,{491,58,14},Metal);
            Box(PanelBase-46*Y+286*Z,{239,37,194},Walnut);
            Box(PanelBase-68*Y+551*Z,{506,44,21},Metal);
            if (I%3) Watch(PanelBase+380*Y+848*Z,-Y,1.9,true);
        }
        for (double L : {-1.,1.})
        {
            Box(P+L*2790*X+V(0,489,401),{373,1280,716},Stucco);
            Lights.Box(P+L*2790*X+V(0,-153,407),{85,42,183},Glow);
        }
        Rail(P-2960*X+842*Z,P+2960*X+842*Z,196,Metal,34);
        const V Scope = P+718*Y+1200*Z;
        for (int J=0; J<3; ++J) Beam(Scope,Scope-352*Z+228*Radial(J*2.094),18,Metal);
        Lathe(Scope-142*X-71*Z,Scope+321*X+161*Z,81,91,Panel);
    }
    for (int J=-7; J<=7; ++J)
    {
        const V P(J*1040.,8770,-37);
        Round(P,{1330,820,504+Jitter(314)},J%2 ? Rock : Dust);
        Plant(P-476*Y,411);
    }
    for (int I=0; I<155; ++I)
    {
        const V P = V(9450,6770,0)*Radial(I*2.4)+Jitter(1010)*X+Jitter(905)*Y-39*Z;
        if (FMath::Abs(P.Y)<5280 && FMath::Abs(P.X)<7450) continue;
        if (P.Y>4740 && FMath::Abs(P.X)<6470) continue;
        const double R = 219+Jitter(145);
        Round(P,{1.44*R,R,R*.76},I%3 ? Sand : Rock);
        Plant(P+1.24*R*X,R*.74);
        if (I%9==0)
        {
            Beam(P+R*Y,P+R*Y+224*Z,63,Metal);
            Lights.Ball(P+R*Y+212*Z,46,Glow);
        }
    }
}

void FPaddleGoalShow::SetSky(UMaterialInstanceDynamic& Sky)
{
    Eclipse = &Sky;
    Sky.SetVectorParameterValue(TEXT("SolarPulse"),FLinearColor::Black);
}

void FPaddleGoalShow::AddDish(USceneComponent& Pivot, FVector Axis, UMaterialInstanceDynamic& Beacon)
{
    Dishes.Add({&Pivot,Axis,&Beacon});
}

void FPaddleGoalShow::UpdateEclipse(double T, double End, FLinearColor Team)
{
    const float Burst = FMath::SmoothStep(.02,.23,T)*(1.-FMath::SmoothStep(.45,1.47,T));
    Eclipse->SetVectorParameterValue(TEXT("SolarPulse"),FLinearColor(Burst,T,End));
    for (const auto& Head : Dishes)
    {
        const FVector Hub = Head.Pivot->GetRelativeLocation();
        const FVector ToGoal = FVector(End*APaddleArena::HalfLength-Hub.X,-Hub.Y,0.).GetSafeNormal();
        // Keep the rim clear of the pedestal. Slew from the original attitude
        // every frame so interrupted goals and rematches cannot accumulate error.
        const FVector Aim = (ToGoal+FVector(0,0,.68)).GetSafeNormal();
        const double Turn = FMath::SmoothStep(.04,.66,T)*(1.-FMath::SmoothStep(.83,1.49,T));
        Head.Pivot->SetRelativeRotation(FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Head.Axis,Aim),Turn));
        const auto Rest = FLinearColor::FromSRGBColor(PaddleVenue::Red)*4.f;
        Head.Beacon->SetVectorParameterValue(TEXT("Color"),FMath::Lerp(Rest,Team*7.f,Burst));
    }
}

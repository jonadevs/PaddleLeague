#include "PaddleGoalShow.h"

#include "Engine/World.h"
#include "PaddleCourtStyle.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"
#include "PaddleVisuals.h"
#include "PaddleVenue.h"

namespace
{
    using FMesh = PaddleVisuals::FMesh;
    void Meters(FMesh& Hands, FMesh& Lamps, double T, double Strength)
    {
        const FVector X = FVector::ForwardVector, Y = FVector::RightVector, Z = FVector::UpVector;
        for (int32 I=-2; I<=2; ++I)
        {
            const FVector Hub(8258.,1970.*I,1480.);
            const double Rest = .56*FMath::Sin(2.4*I+.65);
            const double Beat = .5+.5*FMath::Cos(UE_TWO_PI*(T-.105)/.18-.64*I);
            const double Angle = FMath::Lerp(Rest,.38+.39*Beat,Strength);
            const FVector Tip = Z*FMath::Cos(Angle)+Y*FMath::Sin(Angle);
            Hands.AddBox(Hub+431.*Tip,FQuat(X,-Angle),{16.,16.,431.});
            // Level bars over the five dials and their counterparts on the velvet wall.
            for (double End : {-1.,1.})
            {
                const double Height = 30.+275.*Beat;
                const FVector Base(End>0. ? 8220. : -8170.,Hub.Y,End>0. ? 2700. : 1200.);
                for (int32 J=-4; J<=4; ++J)
                {
                    const double H = Height*(1.-FMath::Abs(J)*.16);
                    Lamps.AddBox(Base+J*166.*Y+H*Z,FQuat::Identity,{13.,61.,H});
                }
            }
        }
        // Chase the chord along both edges of the stage, behind the glass.
        for (double Side : {-1.,1.})
        for (int32 I=-15; I<=15; ++I)
        {
            const double H = 28.+100.*FMath::Square(FMath::Cos(9.*T-.32*I));
            Lamps.AddBox({I*398.,Side*4760.,H+385.},FQuat::Identity,{158.,14.,H});
        }
    }

    // A ribbon of fish swims beyond the pressure dome. Each body bends
    // progressively from gills to tail, with a separate flash of silver flank.
    void Shoal(FMesh& Bodies, FMesh& Details, double T, double End)
    {
        const FVector X = FVector::ForwardVector, Y = FVector::RightVector, Z = FVector::UpVector;
        FRandomStream Stream(1707);
        for (int32 I=0; I<52; ++I)
        {
            const double Lane = Stream.FRandRange(-1.f,1.f);
            const double Along = Stream.FRandRange(-1.f,1.f);
            const double Scale = Stream.FRandRange(.62f,1.22f);
            const double Travel = (T-.77)*15900. + 3380.*Along;
            const double Curve = Travel*.00051 + 3.8*T;
            const double Height = (End>0. ? 1750. : 3000.)+540.*Lane+355.*FMath::Sin(Curve)
                + 175.*FMath::Sin(4.*Along+T*7.);
            const FVector Centre(End*(11100.+620.*Lane+Stream.FRandRange(0.f,700.f)), End*Travel, Height);
            const FVector Ahead = End*Y, Across = -End*X;
            const double Beat = 22.*T + 2.4*I;
            const auto Point = [&](double U,double V,double H)
            {
                const double Bend = FMath::Square(FMath::Max(0.,.4-U))*24.*FMath::Sin(Beat+3.*U);
                return Centre+Scale*(Ahead*(222.*U)+Across*(V+Bend)+Z*(H+U*49.*FMath::Cos(Curve)));
            };
            for (double Face : {-1.,1.})
            {
                // Outward winding on both flanks, with a raised lateral stripe.
                const FVector Nose = Point(1.,0.,0.), Top = Point(.3,0.,69.), Belly = Point(.3,0.,-58.);
                const FVector Tail = Point(-.71,0.,0.), Ridge = Point(.32,Face*48.,2.);
                const FVector A = Face>0. ? Top : Belly, B = Face>0. ? Belly : Top;
                Bodies.AddTriangle(Nose,A,Ridge);
                Bodies.AddTriangle(A,Tail,Ridge);
                Bodies.AddTriangle(Tail,B,Ridge);
                Bodies.AddTriangle(B,Nose,Ridge);
                Details.AddTriangle(Point(.82,Face*16.,2.),Point(.31,Face*52.,Face*16.),Point(-.63,Face*8.,0.));
                for (double D : {-1.,1.})
                {
                    const FVector Root = Point(-.66,0.,0.), Fork = Point(-1.19,0.,D*78.);
                    Details.AddTriangle(Face*D>0. ? Root : Fork,Face*D>0. ? Fork : Root,Point(-1.,0.,0.));
                }
            }
        }
    }
}

void FPaddleGoalShow::Animate(UProceduralMeshComponent& Mesh, const FMesh& Shape, FLinearColor Color)
{
    Mesh.UpdateMeshSection_LinearColor(0,Shape.Vertices,Shape.Normals,{},{},{});
    CastChecked<UMaterialInstanceDynamic>(Mesh.GetMaterial(0))->SetVectorParameterValue(TEXT("Color"),Color);
    Mesh.SetVisibility(true);
}

void FPaddleGoalShow::Build(APaddleCourtStyle& Court, UMaterialInstanceDynamic* Panels,
    UMaterialInterface* Paint, UMaterialInterface* Glow)
{
    Glass = Panels;
    Venue = Court.GetStyle();
    FMesh Main, Detail;
    if (Court.GetStyle()==EPaddleVisualStyle::Soundcheck)
    {
        Meters(Main,Detail,0.,0.);
        Needles = PaddleVisuals::AddMesh(Court,Main,Paint,FLinearColor::FromSRGBColor(FColor(24,25,33)));
        Stage = PaddleVisuals::AddMesh(Court,Detail,Glow,FLinearColor::Black);
        Stage->SetVisibility(false);
    }
    else if (Court.GetStyle()==EPaddleVisualStyle::Breakwater) BuildWave(Court,Glow);
    else if (Court.GetStyle()==EPaddleVisualStyle::Kiln) BuildFires(Court,Glow);
    else if (Court.GetStyle()==EPaddleVisualStyle::BlueHour)
    {
        Shoal(Main,Detail,.77,1.);
        Fish = PaddleVisuals::AddMesh(Court,Main,Glow,FLinearColor::Black);
        Fins = PaddleVisuals::AddMesh(Court,Detail,Glow,FLinearColor::Black);
        Fish->SetVisibility(false);
        Fins->SetVisibility(false);
    }
    else if (!Aurora.IsValid() && !Eclipse.IsValid()) BuildScenery(Court,Paint,Glow);
}

void FPaddleGoalShow::AddLamp(double Side, const FPaddleGoal& Goal, UProceduralMeshComponent& Mesh, FLinearColor Rest)
{
    Lamps.Add({Side,Goal,CastChecked<UMaterialInstanceDynamic>(Mesh.GetMaterial(0)),Rest});
}

void FPaddleGoalShow::AddNet(double Side, const FPaddleGoal& Goal, UProceduralMeshComponent& Mesh)
{
    Nets.Add({Side,Goal,CastChecked<UMaterialInstanceDynamic>(Mesh.GetMaterial(0)),FLinearColor::Black});
}

void FPaddleGoalShow::Tick(UWorld& World)
{
    if (const auto* Game = World.GetAuthGameMode<APaddleGameMode>())
        Sample(Game->GoalAge(),Game->GetGoalCrossing());
    else if (const auto* State = World.GetGameState<APaddleLanState>())
    {
        const auto& Score = State->Score;
        Sample(Score.Phase==EDuelPhase::Goal ? APaddleGameMode::GoalSeconds-Score.PhaseTime : -1.,Score.GoalCrossing);
    }
    if (!FPaddleCinema::Supports(Venue)) return;
    if (bPlaying)
    {
        bAccent = bFlyover = false; // The goal show owns the lamps and scenery.
        return;
    }
    const auto* Player = Cast<APaddlePlayerController>(World.GetFirstPlayerController());
    using E = FPaddleCinema::EShot;
    const auto* Film = Player ? &Player->Cinema : nullptr;
    // Use the court's own moving props at a slower tempo without firing a
    // goal, shaking the net or playing a scoring cue. Reset on a cut or skip.
    const bool Opening = Film && Film->Venue==Venue && Film->Shot==E::Venue;
    if ((Opening || bFlyover) && !Needles.IsValid() && !Eclipse.IsValid())
    {
        const double T = Opening ? Film->Progress*1.48 : 0.;
        const auto Light = FLinearColor::FromSRGBColor(FPaddleCinema::Profile(Venue).Accent);
        Feature(T,1.,Light*3.f,0.,Opening);
        bFlyover = Opening;
    }
    if (Film && Film->Venue==Venue && (Film->Active() || Film->bOvertime))
    {
        const auto& Court = FPaddleCinema::Profile(Venue);
        const double Time = World.GetTimeSeconds();
        const float Pulse = .5f+.5f*FMath::Sin(Court.PulseRate*float(Time));
        const auto Color = Film->bOvertime ? FLinearColor(1.f,.49f,.07f) :
            Opening ? FLinearColor::FromSRGBColor(Court.Accent) :
            Film->bOrange ? FLinearColor(1.f,.22f,.03f) : FLinearColor(.04f,.46f,1.f);
        // Keep live overtime quieter than the pre-match and victory lighting.
        const float Amount = Film->bOvertime ? .16f+.12f*Pulse :
            Film->Shot==E::Victory ? .71f+.26f*Pulse : .38f+.21f*Pulse;
        Accent(Time,Amount,Color);
    }
    else if (bAccent) Accent(0.,0.f,FLinearColor::Black);
}

void FPaddleGoalShow::Accent(double Time, float Amount, FLinearColor Color)
{
    bAccent = Amount>0.f;
    for (const auto& Lamp : Lamps)
        Lamp.Material->SetVectorParameterValue(TEXT("Color"),Lamp.Rest+Color*(Amount*2.f));
    if (Needles.IsValid())
    {
        FMesh Hands, Lights;
        Meters(Hands,Lights,Time,Amount);
        Needles->UpdateMeshSection_LinearColor(0,Hands.Vertices,Hands.Normals,{},{},{});
        if (bAccent) Animate(*Stage,Lights,Color*(Amount*2.7f));
        else Stage->SetVisibility(false);
    }
    if (Eclipse.IsValid())
    {
        // The slow corona has no expanding goal shockwave.
        Eclipse->SetVectorParameterValue(TEXT("SolarPulse"),
            bAccent ? FLinearColor(Amount,1.f+float(Time)*.23f,Color.R>Color.B ? -1.f : 1.f) : FLinearColor::Black);
        const auto Rest = FLinearColor::FromSRGBColor(PaddleVenue::Red)*4.f;
        for (const auto& Dish : Dishes)
            Dish.Beacon->SetVectorParameterValue(TEXT("Color"),FMath::Lerp(Rest,Color*5.f,Amount));
    }
}

void FPaddleGoalShow::Sample(double Age, const FVector& Crossing)
{
    const bool Active = Age>=0. && Age<1.52 && !Crossing.IsNearlyZero();
    if (!Active && !bPlaying) return;
    bPlaying = Active;
    const double T = Active ? Age : 0.;
    const double End = Crossing.X>0. ? 1. : -1.;
    const FLinearColor Team = End>0. ? FLinearColor(.025f,.54f,2.4f) : FLinearColor(2.5f,.39f,.025f);
    const auto Scored = [&](const FSurface& Part)
    {
        return Active && End==Part.End && FMath::Abs(Crossing.Y-Part.Opening.CenterY)<=Part.Opening.HalfWidth;
    };
    const float Flash = float(FMath::SmoothStep(0.,.075,T)*(1.-FMath::SmoothStep(.18,1.05,T)));
    for (const auto& Lamp : Lamps)
    {
        const auto Color = Scored(Lamp) ? FMath::Lerp(Lamp.Rest,Team*5.f+FLinearColor(1.6f,1.6f,1.6f),Flash) : Lamp.Rest;
        Lamp.Material->SetVectorParameterValue(TEXT("Color"),Color);
    }
    for (const auto& Net : Nets)
    {
        const double R = APaddleArena::GoalHeight*.5;
        const double H = FMath::Clamp((Crossing.Z-Net.Opening.Base-R)/R,-1.,1.);
        const FLinearColor Impact(Crossing.Y-Net.Opening.CenterY,R*FMath::Asin(H),End*(T+3.));
        Net.Material->SetVectorParameterValue(TEXT("NetImpact"),Scored(Net) ? Impact : FLinearColor::Black);
    }
    if (Glass.IsValid())
        Glass->SetVectorParameterValue(TEXT("GoalWave"),Active ?
            FLinearColor(End*APaddleArena::HalfLength,Crossing.Y,T) : FLinearColor::Black);

    Feature(T,End,Team,Crossing.Y,Active);
}

void FPaddleGoalShow::Feature(double T, double End, FLinearColor Team, double EntryY, bool Active)
{
    FMesh Main, Detail;
    const double Strength = FMath::SmoothStep(0.,.15,T)*(1.-FMath::SmoothStep(.92,1.51,T));
    if (!Scenery.IsEmpty()) UpdateScenery(T,End,Team,Active);
    else if (Aurora.IsValid())
        Aurora->SetVectorParameterValue(TEXT("Aurora"),FLinearColor(Strength,T,End));
    else if (Eclipse.IsValid()) UpdateEclipse(T,End,Team);
    else if (Swell.IsValid()) UpdateWave(T,End,EntryY,Active);
    else if (!Fires.IsEmpty()) UpdateFires(T,End);
    else if (Needles.IsValid())
    {
        Meters(Main,Detail,T,Strength);
        Needles->UpdateMeshSection_LinearColor(0,Main.Vertices,Main.Normals,{},{},{});
        if (Active)
            Animate(*Stage,Detail,Team*float(Strength*(1.9+.68*FMath::Cos(UE_TWO_PI*(T-.105)/.18))));
        else Stage->SetVisibility(false);
    }
    else if (Fish.IsValid() && Active)
    {
        Shoal(Main,Detail,T,End);
        Animate(*Fish,Main,FLinearColor(.006f,.095f,.155f)+Team*float(.11*Strength));
        Animate(*Fins,Detail,(FLinearColor(.36f,.91f,1.f)+Team*.45f)*float(Strength));
    }
    else if (Fish.IsValid())
    {
        Fish->SetVisibility(false);
        Fins->SetVisibility(false);
    }
}

#include "PaddleShift.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PaddleCar.h"
#include "PaddleVisuals.h"

void FPaddleShiftRig::Build(FPaddleCarSkinTarget& Target, const FPaddleSkinAssets& Assets, bool bOrange)
{
    AActor& Car = *Target.Car;
    // All joints use centimetres above the soles. Undo the legacy skin scale once.
    auto Pivot = [&](USceneComponent* Parent)
    {
        auto* Node = NewObject<USceneComponent>(&Car);
        Car.AddInstanceComponent(Node);
        Node->SetupAttachment(Parent);
        Node->RegisterComponent();
        return Node;
    };
    auto* Base = Pivot(Target.Root);
    Base->ComponentTags.Add(TEXT("Shift01"));
    Base->SetRelativeTransform(FTransform(FQuat::Identity,FVector(0,0,-APaddleCar::RideHeight / APaddleCar::VisualScale),
        FVector(1. / APaddleCar::VisualScale)));
    const FLinearColor Paint = bOrange ? PaddleSkins::CarPaint(true) : FLinearColor(.025f,.19f,.78f);
    const FLinearColor Edge = bOrange ? FLinearColor(1,.35f,.04f) : FLinearColor(.045f,.44f,1);
    const FLinearColor Ice(.68f,.85f,.98f);
    const FLinearColor Tire(.011f,.016f,.028f), Steel(.10f,.15f,.22f), Window(.009f,.049f,.10f);
    const FLinearColor Cyan(.08f,2.1f,3.8f), Red(3,.05f,.01f);
    auto Box = [&](USceneComponent* Joint, FVector P, FVector Size, FLinearColor Color, double Tilt = 0)
    {
        const FTransform T(FRotator(Tilt,0,0),P,Size*.01);
        const bool Lit = Color.R > 1 || Color.B > 1;
        PaddleVisuals::AddDecoration(Car,Assets.Cube,T,Lit ? Assets.Glow : Assets.Surface,Color,Joint);
    };
    auto Disc = [&](USceneComponent* Joint, FVector P, double Diameter, double Width, FLinearColor Color)
    {
        PaddleVisuals::AddDecoration(Car,Assets.Cylinder,
            FTransform(FRotator(0,0,90),P,FVector(Diameter,Diameter,Width)*.01),Assets.Surface,Color,Joint);
    };

    Links.Reset();
    auto Connect = [&](USceneComponent* From, USceneComponent* To, double Width, double Depth)
    {
        auto* Strut = PaddleVisuals::AddDecoration(Car,Assets.Cube,FTransform::Identity,Assets.Surface,Steel,Base);
        Links.Add({From,To,Strut,Width,Depth});
    };
    Hips = Pivot(Base);
    Box(Hips,{0,0,0},{25,40,17},Steel);
    Box(Hips,{11,0,0},{6,26,12},Paint);
    Box(Hips,{15,0,0},{2,10,5},Ice);
    Chest = Pivot(Base);
    Connect(Hips,Chest,28,18);
    for (double H : {11.,17.,23.}) Box(Hips,{0,0,H},{20,31,4},Tire);
    Box(Chest,{0,0,0},{22,43,40},Tire);
    Box(Chest,{8,0,3},{14,54,34},Paint);
    Box(Chest,{16,0,3},{2,9,34},Ice);
    Box(Chest,{15,0,-12},{5,56,7},Steel);
    Box(Chest,{18,0,-11},{1,22,4},Tire);
    Glass = Pivot(Base);
    Box(Glass,{0,0,0},{9,47,19},Window);
    Box(Glass,{4.6,0,6},{1,42,1.3},Edge);
    Roof = Pivot(Base);
    Box(Roof,{0,0,0},{7,48,37},Paint);
    Box(Roof,{-4,0,0},{2,9,37},Ice);
    Box(Roof,{-3,0,-15},{4,49,6},Steel);
    Box(Roof,{5,0,-18},{14,43,6},Window,-26);
    Box(Roof,{10,0,-21},{4,41,4},Paint);
    Head = Pivot(Base);
    Connect(Chest,Head,10,9);
    Box(Head,{0,0,-10},{13,13,16},Steel);
    Box(Head,{0,0,0},{21,24,22},Paint);
    Box(Head,{6,0,-5},{12,17,13},Steel);
    Box(Head,{11,0,2},{3,23,9},Tire);
    Box(Head,{13,0,2},{2,19,4},Cyan);
    Box(Head,{0,0,11},{21,6,2},Ice);
    Box(Head,{-11,0,2},{1,14,2},Cyan);

    for (int32 I=0; I<2; ++I)
    {
        const double S = I ? 1. : -1.;
        auto& Side = Sides[I];
        Box(Chest,{16,S*19,-6},{3,12,5},Cyan);
        Box(Head,{0,S*13,0},{9,4,13},Edge);
        Box(Roof,{-4,S*14,0},{3,11,24},Window);
        for (int32 J=0; J<3; ++J) Box(Roof,{-6,S*14,-7.+7*J},{2,11,2},Steel);

        Side.Shoulder = Pivot(Base);
        Box(Side.Shoulder,{0,0,0},{27,20,19},Paint);
        Box(Side.Shoulder,{0,0,10},{26,21,4},Edge);
        Box(Side.Shoulder,{-13,0,2},{3,17,4},Cyan);
        Side.Arm = Pivot(Base);
        Box(Side.Arm,{0,0,0},{12,13,27},Steel);
        Box(Side.Arm,{0,3*S,1},{16,11,17},Ice);
        Disc(Side.Arm,{0,0,-13},13,15,Tire);
        Side.Forearm = Pivot(Base);
        Box(Side.Forearm,{0,0,0},{17,17,23},Paint);
        Box(Side.Forearm,{0,S*8,1},{11,3,17},Edge);
        Box(Side.Forearm,{0,0,-11},{16,16,5},Steel);
        Side.Hand = Pivot(Base);
        Box(Side.Hand,{0,0,0},{14,11,13},Tire);
        Box(Side.Hand,{7,-4*S,2},{6,6,9},Steel);
        for (int32 J=0; J<3; ++J) Box(Side.Hand,{-5.+5*J,5*S,-1},{3.6,3,9},Steel);

        Side.Thigh = Pivot(Base);
        Box(Side.Thigh,{0,0,0},{15,17,40},Steel);
        Box(Side.Thigh,{4,0,1},{13,19,26},Ice);
        Disc(Side.Thigh,{0,0,-19},16,18,Tire);
        Side.Shin = Pivot(Base);
        Box(Side.Shin,{0,0,0},{20,21,37},Paint);
        Box(Side.Shin,{10,0,10},{6,20,15},Edge);
        Box(Side.Shin,{-10,0,2},{3,14,29},Steel);
        Box(Side.Shin,{-12,0,10},{2,11,3},Red);
        Side.Foot = Pivot(Base);
        Box(Side.Foot,{4,0,-1},{30,21,12},Steel);
        Box(Side.Foot,{4,0,-7},{31,22,4},Tire);
        Box(Side.Foot,{10,0,4},{17,20,6},Paint);
        Box(Side.Foot,{19,0,2},{2,16,4},Red);

        Connect(Chest,Side.Shoulder,12,12);
        Connect(Side.Shoulder,Side.Arm,10,10);
        Connect(Side.Arm,Side.Forearm,10,10);
        Connect(Side.Forearm,Side.Hand,8,8);
        Connect(Hips,Side.Thigh,12,12);
        Connect(Side.Thigh,Side.Shin,12,12);
        Connect(Side.Shin,Side.Foot,10,10);
        Side.FrontWheel = Pivot(Base);
        Side.RearWheel = Pivot(Base);
        Connect(Side.Shoulder,Side.FrontWheel,10,9);
        Connect(Side.Shin,Side.RearWheel,10,9);
        for (auto* Wheel : {Side.FrontWheel,Side.RearWheel})
        {
            Disc(Wheel,{},33,13,Tire);
            Disc(Wheel,{0,S*6.6,0},24,1.5,Steel);
            Disc(Wheel,{0,S*7.5,0},18,1,Tire);
            for (int32 J=0; J<3; ++J) Box(Wheel,{0,S*8,0},{19,1.5,3},Ice,60.*J);
            Disc(Wheel,{0,S*9,0},8,2,Edge);
        }
        for (bool Core : {false,true})
        {
            auto* Plume = PaddleVisuals::AddDecoration(Car, Assets.Cone, FTransform(FRotator(90,0,0)),
                Core ? Assets.Glow : Assets.Surface,Core ? Cyan : Edge,Target.Root);
            Plume->SetCastShadow(false);
            Plume->SetVisibility(false);
            Target.Plumes.Add(Plume);
        }
    }
    Pose();
}

void FPaddleShiftRig::Pose(double WheelAngle, double SteerAngle)
{
    if (!Hips) return;
    // Each pivot travels on its own track. Evaluate from absolute progress in
    // either direction so reversing the sequence never accumulates pose error.
    auto Ease = [this](double A, double B) { return FMath::SmoothStep(A,B,Progress); };
    auto Joint = [](USceneComponent* Part, FVector Folded, double FoldPitch, FVector Open, double OpenPitch,
                    double T, FVector Arc = FVector::ZeroVector, double Yaw = 0.)
    {
        Part->SetRelativeLocationAndRotation(FMath::Lerp(Folded,Open,T) + Arc*(4*T*(1-T)),
            FRotator(FMath::Lerp(FoldPitch,OpenPitch,T),Yaw,0));
    };
    const double Rise = Ease(.10,.78), Spread = Ease(.03,.61), Reach = Ease(.27,.83);
    const double Wave = FMath::Sin(Stride * UE_TWO_PI);
    const double Settle = 5 * FMath::Sin(UE_PI*Ease(.76,1));
    const double Sway = 3 * Wave * Gait;
    // Compress the suspension on landing. Tuck both legs and spread the arms
    // through the jump, blending out again as the feet approach the ground.
    const double Tuck = FMath::SmoothStep(0., 155., Height);
    const double Compression = 13 * FMath::Sin(UE_PI * Landing);
    const double Z = 84 - Settle - (5 - 2*Wave*Wave)*Gait - Compression - 6*Run - 9*Skate;
    const double Breathe = FMath::Sin(IdleTime*2.7)*(1-Gait);
    const FVector Hip(0,Sway,Z), Body = Hip + FVector(9*Run + 10*Skate,0,40+Breathe);
    Joint(Hips,{0,0,24},0,Hip,0,Rise);
    Joint(Chest,{37,0,29},90,Body,0,Rise,{19,0,3});
    Joint(Glass,{13,0,48},48,Body+FVector(11,0,19),-17,Ease(.15,.81),{16,0,9});
    Joint(Roof,{-12,0,57},-90,Body+FVector(-15,0,3),0,Ease(.08,.74),{-20,0,18});
    Joint(Head,{-4,0,39},-90,Body+FVector(0,0,40),0,Ease(.18,.93),{-8,0,-13});

    for (int32 I=0; I<2; ++I)
    {
        const double S = I ? 1. : -1.;
        const auto& Side = Sides[I];
        const FVector Shoulder = Body + FVector(0,S*(37 + 4*Tuck),11);
        const double Swing = S * FMath::Cos(Stride * UE_TWO_PI) * Gait * (28 + 20*Run) + (26 + S*32)*Tuck - (28 + S*16)*Skate;
        const double BendArm = Swing + 17 + 32*Run + 30*Tuck;
        const FVector Upper = FRotator(Swing-5,0,0).RotateVector({0,0,-29});
        const FVector Lower = FRotator(BendArm,0,0).RotateVector({0,0,-27});
        const FVector Elbow = Shoulder + Upper;
        Joint(Side.Shoulder,{39,S*35,38},0,Shoulder,0,Spread,{15,S*14,0});
        Joint(Side.Arm,{15,S*31,28},-90,Shoulder+Upper*.5,Swing-5,Ease(.08,.7),{11,S*21,4});
        Joint(Side.Forearm,{-7,S*34,25},90,Elbow+Lower*.5,BendArm,Reach,{0,S*22,12});
        Joint(Side.Hand,{-14,S*32,25},90,Elbow+Lower*1.22,BendArm-2,Ease(.34,.88),{2,S*22,6});

        // Plant each foot through the stance half, then lift it on the return.
        // Equal-length thigh and shin give a closed-form forward knee position.
        const double Phase = FMath::Fmod(Stride + I*.5,1.);
        const double Travel = Phase < .5 ? 31-124*Phase : 31*FMath::Cos(Phase*UE_TWO_PI);
        const double Lift = Phase < .5 ? 0 : -14*FMath::Sin(Phase*UE_TWO_PI);
        const FVector Ankle(Travel*Gait*(1 + .26*Run) + S*(14*Tuck + 12*Skate),S*(15 + 4*Skate),
            9 + Lift*Gait*(1 + .8*Run) + (18 + S*6)*Tuck + 5*Skate);
        const FVector Socket = Hip + FVector(0,S*15,0);
        const FVector Axis = Ankle-Socket;
        const FVector Bend = FVector(Axis.Z*-1,0,Axis.X).GetSafeNormal();
        const FVector Knee = (Socket+Ankle)*.5 + Bend * FMath::Sqrt(FMath::Max(0.,40.*40.-Axis.SizeSquared()*.25));
        auto Angle = [](FVector V) { return FMath::RadiansToDegrees(FMath::Atan2(V.X,-V.Z)); };
        const double ShinAngle = Angle(Ankle-Knee);
        Joint(Side.Thigh,{-9,S*13,21},-90,(Socket+Knee)*.5,Angle(Knee-Socket),Rise,{9,0,8});
        Joint(Side.Shin,{-37,S*15,30},-90,(Knee+Ankle)*.5,ShinAngle,Ease(.14,.72),{-6,S*4,11});
        Joint(Side.Foot,{-53,S*12,27},90,Ankle,0,Ease(.18,.69),{-10,0,7});

        const double Lock = Ease(0,.22);
        const double Spin = WheelAngle*(1-Lock);
        Joint(Side.FrontWheel,{38,S*37,16.5},Spin,Shoulder+FVector(-3,S*13,0),90,Spread,
            {19,S*15,0},SteerAngle*(1-Lock));
        // Slide the calf wheels onto the ground just outside each boot. Roll
        // is integrated from travel, so retracting never unwinds the wheels.
        const FVector Calf = (Knee+Ankle)*.5+FVector(-5,S*16,0);
        const FVector SkateHub(Ankle.X, Ankle.Y+S*16, 16.5);
        Joint(Side.RearWheel,{-38,S*37,16.5},Spin,FMath::Lerp(Calf,SkateHub,Skate),ShinAngle+WheelRoll,
            Ease(.13,.74),{-7,S*5,3});
    }
    for (const FLink& Link : Links)
    {
        const FVector A = Link.From->GetRelativeLocation(), B = Link.To->GetRelativeLocation();
        const FVector Axis = B - A;
        Link.Strut->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromXY(Axis,FVector::RightVector).ToQuat(),
            (A+B)*.5,FVector(Axis.Size(),Link.Width,Link.Depth)*.01));
    }
}

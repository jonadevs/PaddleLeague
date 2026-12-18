#include "PaddleDrillPreview.h"

namespace
{
    using V = FVector2f;
    using D = EPaddleDrill;
    using M = EPaddleDrillMoment;
    using namespace PaddleDrillPreview;

    constexpr float Ground = Floor - WheelDrop;   // Car centre with its wheels on the floor.
    constexpr float Rest = Floor - BallRadius;    // Ball centre resting on the floor.
    constexpr float Nose = 17.f + BallRadius;     // Car centre to the ball touching its nose.

    // Wall Ride's floor bends into a quarter curve and then a vertical side wall.
    constexpr float WallBend = 372.f;
    constexpr float WallRadius = 46.f;
    constexpr float WallX = WallBend + WallRadius;
    constexpr float WallFlat = WallBend - 16.f;
    constexpr float WallCurve = HALF_PI * WallRadius;
    constexpr float WallHit = WallFlat + WallCurve + 50.f;

    // Car parts in its own frame: x forward, y toward the wheels.
    struct FPart { V Centre; V Half; };
    const FPart Body{{0,0},{17,5}};
    const FPart Cabin{{-2,-7},{9,3}};
    constexpr float WheelX = 10.f, WheelY = 5.f, WheelRadius = 5.5f;

    float Span(float T, float A, float B) { return FMath::Clamp((T-A)/(B-A),0.f,1.f); }
    float Smooth(float S) { return S*S*(3.f-2.f*S); }
    float EaseOut(float S) { return 1.f-(1.f-S)*(1.f-S); }
    V Bezier(V A, V B, V C, float S) { const float R = 1.f-S; return A*(R*R) + B*(2.f*R*S) + C*(S*S); }
    V Unit(V Direction) { return Direction.GetSafeNormal(); }

    // A point Height above the Wall Ride surface, Distance along it, and the surface angle there.
    V WallTrack(float Distance, float Height, float& Angle)
    {
        if (Distance <= WallFlat)
        {
            Angle = 0;
            return V(16.f+Distance,Floor-Height);
        }
        if (Distance <= WallFlat+WallCurve)
        {
            const float Theta = (Distance-WallFlat)/WallRadius;
            Angle = -FMath::RadiansToDegrees(Theta);
            return V(WallBend,Floor-WallRadius) + V(FMath::Sin(Theta),FMath::Cos(Theta))*(WallRadius-Height);
        }
        Angle = -90;
        return V(WallX-Height,Floor-WallRadius-(Distance-WallFlat-WallCurve));
    }

    // Shot: drive through the ball's centre and score.
    constexpr float ShotHit = .42f, ShotGoal = .72f;
    const V ShotSpot{210,Rest};
    // Save: meet a dropping shot before it reaches the blue goal.
    constexpr float SaveHit = .42f;
    const V SaveMeet{170,Rest};
    // Aerial: jump, boost and touch the lob above the 2 m line.
    constexpr float AirJump = .22f, AirHit = .6f, AirPitch = -30.f;
    const V AirBall{235,62};
    // Flick: carry, jump and flip forward under the ball.
    constexpr float FlickJump = .4f, FlickFlip = .46f, FlickRelease = .46f, FlickFlipEnd = .66f, FlickLand = .78f;
    const V Seat{-2,-19};
    // Double Touch: hit high, rebound off the backboard and touch it again into the goal.
    constexpr float DoubleFirst = .25f, DoubleJump = .42f, DoubleWall = .52f, DoubleSecond = .7f, DoubleGoal = .86f;
    constexpr float DoublePitch = -35.f;
    const V DoubleSpot{190,Rest}, DoubleBoard{WallX-BallRadius,40}, DoubleMeet{345,72}, DoubleNet{404,112};
    // Flip Reset: spend the flip, roll wheels up under the ball and earn it back.
    constexpr float ResetJump = .1f, ResetSpend = .2f, ResetDodge = .28f, ResetHit = .55f, ResetUse = .72f, ResetUsed = .86f;
    const V ResetBall{240,48};
}

namespace PaddleDrillPreview
{
    FVector2f Rotate(FVector2f Offset, float Degrees)
    {
        float Sin, Cos;
        FMath::SinCos(&Sin,&Cos,FMath::DegreesToRadians(Degrees));
        return FVector2f(Offset.X*Cos-Offset.Y*Sin, Offset.X*Sin+Offset.Y*Cos);
    }

    void Clock(double Seconds, float& Phase, float& Opacity)
    {
        if (FrozenPhase >= 0)
        {
            Phase = FMath::Min(FrozenPhase,1.f);
            Opacity = 1;
            return;
        }
        const double Time = FMath::Fmod(FMath::Max(Seconds,0.),Loop);
        Phase = float(FMath::Min(1.,Time/Play));
        Opacity = float(FMath::Min(Time/.15,1.-FMath::Clamp((Time-Play-.2)/(Loop-Play-.2),0.,1.)));
    }

    FPaddleDrillPose PoseAt(EPaddleDrill Id, float T)
    {
        FPaddleDrillPose Pose;
        switch (Id)
        {
        case D::Shot:
        {
            const float Contact = ShotSpot.X-Nose;
            if (T < ShotHit)
            {
                Pose.Car = V(40.f+(Contact-40.f)*FMath::Pow(T/ShotHit,1.6f),Ground);
                Pose.Ball = ShotSpot;
                Pose.Boost = T > .12f;
            }
            else
            {
                const float U = Span(T,ShotHit,ShotGoal);
                Pose.Car = V(Contact+60.f*EaseOut(Span(T,ShotHit,.8f)),Ground);
                Pose.Ball = V(ShotSpot.X+194.f*U,Rest-19.f*U-14.f*FMath::Sin(PI*U));
            }
            Pose.Caption = T < .12f ? TEXT("LINE IT UP") : T < ShotHit ? TEXT("BOOST IN") :
                T < ShotGoal ? TEXT("HIT THROUGH THE CENTRE") : TEXT("GOAL");
            break;
        }
        case D::Save:
        {
            const float Contact = SaveMeet.X-Nose;
            if (T < SaveHit)
            {
                const float U = T/SaveHit;
                Pose.Ball = V(408.f-(408.f-SaveMeet.X)*U,Rest-62.f*FMath::Square(1.f-U));
                Pose.Car = V(48.f+(Contact-48.f)*FMath::Pow(Span(T,.08f,SaveHit),1.4f),Ground);
                Pose.Boost = T > .2f;
            }
            else
            {
                const float U = Span(T,SaveHit,.85f);
                Pose.Ball = V(SaveMeet.X+230.f*U,Rest-120.f*U+40.f*U*U);
                Pose.Car = V(Contact+40.f*EaseOut(Span(T,SaveHit,.7f)),Ground);
            }
            Pose.Caption = T < .08f ? TEXT("READ THE SHOT") : T < SaveHit ? TEXT("DRIVE OUT TO MEET IT") : TEXT("CLEAR IT UPFIELD");
            break;
        }
        case D::Aerial:
        {
            const V Takeoff(120,Ground);
            const V Reach = AirBall-Rotate({Nose,0},AirPitch);
            if (T < AirJump) Pose.Car = V(60.f+(Takeoff.X-60.f)*T/AirJump,Ground);
            else if (T < AirHit)
            {
                Pose.Car = Bezier(Takeoff,V(140,98),Reach,Span(T,AirJump,AirHit));
                // Tip the nose up once the wheels have left the floor.
                Pose.Angle = AirPitch*Smooth(Span(T,.25f,.33f));
                Pose.Boost = T > .26f;
            }
            else
            {
                const float U = Span(T,AirHit,1);
                Pose.Car = Reach + V(70.f*U,(Ground-Reach.Y+10.f)*U*U-10.f*U);
                Pose.Angle = AirPitch*(1.f-Smooth(U));
            }
            if (T < AirHit) Pose.Ball = Bezier(V(395,Rest),V(300,-10),AirBall,T/AirHit);
            else
            {
                const float U = Span(T,AirHit,1);
                Pose.Ball = AirBall + V(150.f*U,8.f*U*U-46.f*U);
            }
            Pose.Caption = T < AirJump ? TEXT("DRIVE AT THE LOB") : T < .3f ? TEXT("JUMP") :
                T < AirHit ? TEXT("BOOST UP") : TEXT("HIT IT ABOVE 2 M");
            break;
        }
        case D::Carry:
            Pose.Car = V(36.f+T*360.f,Ground);
            Pose.Ball = Pose.Car + Seat;
            Pose.Caption = T < .5f ? TEXT("MATCH ITS SPEED") : TEXT("KEEP IT ON THE ROOF");
            break;
        case D::Wall:
        {
            float BallAngle = 0;
            float Distance;
            if (T < .7f)
            {
                const float X = T/.7f;
                Distance = 20.f+(WallHit-Nose-20.f)*FMath::Pow(X,1.5f);
                Pose.Ball = WallTrack(150.f+(WallHit-150.f)*EaseOut(X),BallRadius,BallAngle);
                Pose.Boost = X > .3f;
            }
            else
            {
                const float U = Span(T,.7f,1);
                Distance = WallHit-Nose+20.f*EaseOut(U);
                Pose.Ball = V(WallX-BallRadius-120.f*U,36.f-20.f*U+40.f*U*U);
            }
            // Both wheels rest on the curve, so the car sits slightly higher there than on a flat surface.
            const float Curve = FMath::Clamp(FMath::Min(Distance-WallFlat+12.f,WallFlat+WallCurve+12.f-Distance)/12.f,0.f,1.f);
            Pose.Car = WallTrack(Distance,WheelDrop+1.4f*Curve,Pose.Angle);
            Pose.Caption = T >= .7f ? TEXT("HIT IT ON THE WALL") : Distance < WallFlat-40.f ? TEXT("CHASE THE BALL") :
                Distance < WallFlat+WallCurve-10.f ? TEXT("DRIVE UP THE CURVE") : TEXT("STAY ON YOUR WHEELS");
            break;
        }
        case D::Flick:
        {
            const auto Carry = [](float Time, float& Angle)
            {
                Angle = 360.f*Smooth(Span(Time,FlickFlip,FlickFlipEnd));
                const float X = Time < FlickLand ? 40.f+325.f*Time : 40.f+325.f*FlickLand+30.f*EaseOut(Span(Time,FlickLand,1));
                return V(X,Ground-24.f*FMath::Sin(PI*Span(Time,FlickJump,FlickLand)));
            };
            Pose.Car = Carry(T,Pose.Angle);
            // The ball rides the roof until the nose starts to dip, then the flip fires it away.
            float Angle;
            const V Release = Carry(FlickRelease,Angle) + Seat;
            Pose.Ball = T < FlickRelease ? Pose.Car + Seat :
                Bezier(Release,V(330,10),V(405,58),EaseOut(Span(T,FlickRelease,.92f)));
            Pose.Caption = T < FlickJump ? TEXT("CARRY IT") : T < FlickFlip ? TEXT("JUMP") :
                T < FlickFlipEnd ? TEXT("FLIP FORWARD NOW") : TEXT("FLICKED");
            break;
        }
        case D::DoubleTouch:
        {
            const V Reach = DoubleMeet-Rotate({Nose,0},DoublePitch);
            const float Contact = DoubleSpot.X-Nose;
            if (T < DoubleFirst) Pose.Car = V(40.f+(Contact-40.f)*FMath::Pow(T/DoubleFirst,1.3f),Ground);
            else if (T < DoubleJump) Pose.Car = V(Contact+90.f*Span(T,DoubleFirst,DoubleJump),Ground);
            else if (T < DoubleSecond)
            {
                Pose.Car = Bezier(V(Contact+90.f,Ground),V(Contact+121.f,100),Reach,Span(T,DoubleJump,DoubleSecond));
                Pose.Angle = DoublePitch*Smooth(Span(T,DoubleJump,.5f));
                Pose.Boost = T > .46f;
            }
            else
            {
                const float U = Span(T,DoubleSecond,1);
                Pose.Car = Reach + V(40.f*U,(Ground-Reach.Y)*U*U);
                Pose.Angle = DoublePitch*(1.f-Smooth(U));
            }
            Pose.Ball = T < DoubleFirst ? DoubleSpot :
                T < DoubleWall ? Bezier(DoubleSpot,V(300,20),DoubleBoard,Span(T,DoubleFirst,DoubleWall)) :
                T < DoubleSecond ? Bezier(DoubleBoard,V(380,45),DoubleMeet,Span(T,DoubleWall,DoubleSecond)) :
                Bezier(DoubleMeet,V(380,85),DoubleNet,Span(T,DoubleSecond,DoubleGoal));
            Pose.Caption = T < DoubleFirst ? TEXT("HIT IT HIGH") : T < DoubleWall ? TEXT("OFF THE BACKBOARD") :
                T < DoubleSecond ? TEXT("MEET THE REBOUND") : T < DoubleGoal ? TEXT("TOUCH IT AGAIN") : TEXT("GOAL");
            break;
        }
        case D::Reset:
        {
            const V Lift(150,98);
            const V Reach = ResetBall + V(0,BallRadius+WheelY+1.5f);
            if (T < ResetJump) Pose.Car = V(40.f+55.f*T/ResetJump,Ground);
            else if (T < ResetDodge)
            {
                const float S = Span(T,ResetJump,ResetDodge);
                Pose.Car = Bezier(V(95,Ground),V(115,95),Lift,S);
                Pose.Angle = 360.f*Smooth(S);
            }
            else if (T < ResetHit)
            {
                Pose.Car = Bezier(Lift,V(200,96),Reach,Span(T,ResetDodge,ResetHit));
                Pose.Angle = -30.f*FMath::Sin(PI*Span(T,ResetDodge,ResetHit));
                Pose.Roll = Smooth(Span(T,.34f,.5f));
                Pose.Boost = T > .3f && T < .48f;
            }
            else
            {
                Pose.Car = Bezier(Reach,V(285,60),V(330,Ground),Span(T,ResetHit,1));
                Pose.Roll = 1.f-Smooth(Span(T,.6f,.7f));
                Pose.Angle = 360.f*Smooth(Span(T,ResetUse,ResetUsed));
            }
            if (T < ResetHit) Pose.Ball = Bezier(V(400,Rest),V(330,-30),ResetBall,T/ResetHit);
            else
            {
                const float U = Span(T,ResetHit,1);
                Pose.Ball = ResetBall + V(90.f*U,30.f*U*U-18.f*U);
            }
            Pose.FlipReady = T < ResetSpend || (T >= ResetHit && T < ResetUse);
            Pose.Caption = T < ResetJump ? TEXT("JUMP") : T < ResetDodge ? TEXT("SPEND YOUR FLIP") :
                T < ResetHit ? TEXT("WHEELS ON THE BALL") : T < ResetUse ? TEXT("FLIP REGAINED") : TEXT("USE IT");
            break;
        }
        default: break;
        }
        return Pose;
    }

    TConstArrayView<FPaddleDrillMoment> Moments(EPaddleDrill Id)
    {
        static const FPaddleDrillMoment Shot[] = {
            {ShotHit,M::Touch,ShotSpot-V(BallRadius,0),Unit(V(194,-19-14*PI))},
            {ShotGoal,M::Goal,V(404,104)}};
        static const FPaddleDrillMoment Save[] = {
            {SaveHit,M::Touch,SaveMeet-V(BallRadius,0),Unit(V(230,-120))}};
        static const FPaddleDrillMoment Air[] = {
            {AirJump,M::Takeoff,V(120,Floor)},
            {AirHit,M::Touch,AirBall-Rotate({BallRadius,0},AirPitch),Unit(V(150,-46))}};
        static const FPaddleDrillMoment Wall[] = {
            {.7f,M::Touch,V(WallX-BallRadius,36+BallRadius),Unit(V(-120,-20))}};
        static const FPaddleDrillMoment Flick[] = {
            {FlickJump,M::Takeoff,V(40+325*FlickJump,Floor)},
            {FlickRelease,M::Touch,FVector2f::ZeroVector,Unit(V(142,-75))}};
        static const FPaddleDrillMoment Double[] = {
            {DoubleFirst,M::Touch,DoubleSpot-V(BallRadius,0),Unit(V(110,-103)),TEXT("1")},
            {DoubleWall,M::Bounce,DoubleBoard+V(BallRadius,0)},
            {DoubleSecond,M::Touch,DoubleMeet-Rotate({BallRadius,0},DoublePitch),Unit(V(35,13)),TEXT("2")},
            {DoubleGoal,M::Goal,DoubleNet}};
        static const FPaddleDrillMoment Reset[] = {
            {ResetJump,M::Takeoff,V(95,Floor)},
            {ResetHit,M::Touch,ResetBall+V(0,BallRadius),Unit(V(90,-18))}};
        // The flick releases from a rotating roof, so its flash follows the pose.
        static const FPaddleDrillMoment FlickReady[] = {Flick[0],{FlickRelease,M::Touch,
            [] { const auto Pose = PaddleDrillPreview::PoseAt(D::Flick,FlickRelease);
                 return Pose.Car + V(-2,-10); }(),Flick[1].Push}};
        switch (Id)
        {
        case D::Shot: return Shot;
        case D::Save: return Save;
        case D::Aerial: return Air;
        case D::Wall: return Wall;
        case D::Flick: return FlickReady;
        case D::DoubleTouch: return Double;
        case D::Reset: return Reset;
        default: return {};
        }
    }

    TArray<FVector2f> Threat(EPaddleDrill Id)
    {
        TArray<V> Points;
        if (Id != D::Save) return Points;
        for (int32 I = 0; I <= 16; ++I)
        {
            const float U = I/16.f;
            Points.Add(V(408.f-(408.f-SaveMeet.X)*U,Rest-62.f*FMath::Square(1.f-U)));
        }
        Points.Add(V(24,Rest));
        return Points;
    }

    TArray<FVector2f> Track(EPaddleDrill Id)
    {
        if (Id != D::Wall) return {V(16,Floor),V(420,Floor)};
        TArray<V> Points{V(16,Floor)};
        float Angle;
        for (int32 I = 0; I <= 12; ++I) Points.Add(WallTrack(WallFlat+WallCurve*I/12.f,0,Angle));
        Points.Add(V(WallX,10));
        return Points;
    }

    float Squash(const FPaddleDrillPose& Pose)
    {
        // A roll seen from the side flattens the car, then shows its wheels on top.
        const float Lift = FMath::Cos(PI*Pose.Roll);
        return (Lift < 0 ? -1.f : 1.f) * FMath::Max(FMath::Abs(Lift),.35f);
    }

    float CarDistance(const FPaddleDrillPose& Pose, FVector2f Point)
    {
        const float Y = Squash(Pose);
        const V Local = Rotate(Point-Pose.Car,-Pose.Angle);
        float Best = TNumericLimits<float>::Max();
        for (const FPart& Part : {Body,Cabin})
        {
            const V Half(Part.Half.X,Part.Half.Y*FMath::Abs(Y));
            const V Gap(FMath::Abs(Local.X-Part.Centre.X)-Half.X,FMath::Abs(Local.Y-Part.Centre.Y*Y)-Half.Y);
            const float Outside = V(FMath::Max(Gap.X,0.f),FMath::Max(Gap.Y,0.f)).Size();
            Best = FMath::Min(Best,Outside+FMath::Min(FMath::Max(Gap.X,Gap.Y),0.f));
        }
        for (const float X : {-WheelX,WheelX})
            Best = FMath::Min(Best,(Local-V(X,WheelY*Y)).Size()-WheelRadius);
        return Best;
    }

    float CarBottom(const FPaddleDrillPose& Pose)
    {
        const float Y = Squash(Pose);
        float Bottom = -TNumericLimits<float>::Max();
        for (const FPart& Part : {Body,Cabin})
            for (const float SX : {-1.f,1.f})
                for (const float SY : {-1.f,1.f})
                    Bottom = FMath::Max(Bottom,Pose.Car.Y+Rotate(V(Part.Centre.X+SX*Part.Half.X,
                        (Part.Centre.Y+SY*Part.Half.Y)*Y),Pose.Angle).Y);
        for (const float X : {-WheelX,WheelX})
            Bottom = FMath::Max(Bottom,Pose.Car.Y+Rotate(V(X,WheelY*Y),Pose.Angle).Y+WheelRadius);
        return Bottom;
    }
}

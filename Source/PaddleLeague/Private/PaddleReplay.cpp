#include "PaddleReplay.h"
#include "Camera/CameraTypes.h"
#include "Components/SceneComponent.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePhysics.h"
#include "PaddlePlayerController.h"

void FPaddleReplayPlan::Begin(uint32 End, int32 Available, int32 SinceTouch)
{
    EndStep = End;
    Length = FMath::Clamp(Available, 0, MaxLength);
    // If the shot began before this clip, slow down the crossing instead.
    const int32 Touch = Length - (SinceTouch >= Length ? 0 : SinceTouch);
    SlowStart = FMath::Clamp(Touch - SlowLength() / 2, 0, Length - SlowLength());
    Votes = 0;
}

double FPaddleReplayPlan::SourceStep(double Elapsed) const
{
    const double SlowTime = FMath::Clamp(Elapsed - SlowStart, 0., 2. * SlowLength());
    return FMath::Clamp(Elapsed - SlowTime * .5, 0., double(Length));
}

bool FPaddleReplayPlan::Vote(int32 Seat, uint8 Voters)
{
    if (Seat < 0 || Seat >= 4 || !(Voters & (1 << Seat))) return false;
    Votes |= 1 << Seat;
    return Votes == Voters;
}

void FPaddleReplay::Record(const FSample& Frame)
{
    constexpr int32 Capacity = FPaddleReplayPlan::MaxLength + 2;
    if (Frames.Num() && Frames[(Write + Frames.Num() - 1) % Frames.Num()].Step == Frame.Step) return;
    if (Frames.Num() < Capacity)
    {
        if (Frames.IsEmpty()) Frames.Reserve(Capacity);
        Frames.Add(Frame);
    }
    else Frames[Write] = Frame;
    Write = (Write + 1) % Capacity;
}

FPaddleReplay::FSample FPaddleReplay::Sample(uint32 End, double Before) const
{
    if (Frames.IsEmpty()) return {};
    const auto At = [&](int32 I) -> const FSample& { return Frames[(Write + I) % Frames.Num()]; };
    // Unsigned step differences also work across a network frame counter wrap.
    int32 Lo = 0, Hi = Frames.Num() - 1;
    while (Hi - Lo > 1)
    {
        const int32 Mid = (Lo + Hi) / 2;
        if (End - At(Mid).Step > Before) Lo = Mid;
        else Hi = Mid;
    }
    const auto& A = At(Lo);
    const auto& B = At(Hi);
    if (A.Step == B.Step || Before >= End - A.Step) return A;
    if (Before <= End - B.Step) return B;
    const double Alpha = (double(End - A.Step) - Before) / (B.Step - A.Step);
    FSample Result = A;
    // Snap across teleports and respawns instead of flying through the court.
    const auto Blend = [Alpha](FTransform& Pose, const FTransform& Next)
    {
        if (FVector::DistSquared(Pose.GetLocation(), Next.GetLocation()) > FMath::Square(1200.)) return;
        Pose.SetLocation(FMath::Lerp(Pose.GetLocation(), Next.GetLocation(), Alpha));
        Pose.SetRotation(FQuat::Slerp(Pose.GetRotation(), Next.GetRotation(), Alpha));
    };
    Blend(Result.Ball, B.Ball);
    for (int32 I = 0; I < 4; ++I)
        if ((A.Visible & B.Visible) & (1 << I)) Blend(Result.Cars[I], B.Cars[I]);
    return Result;
}

void FPaddleReplay::Restore()
{
    if (!bShowing) return;
    if (auto* Ball = BallActor.Get())
        Ball->GetSkinRoot()->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
    for (int32 I = 0; I < 4; ++I)
    {
        if (auto* Car = Drivers[I].Get())
        {
            Car->GetPresentationRoot()->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
            Car->SetActorHiddenInGame(Car->IsOut());
        }
    }
    bShowing = false;
}

void FPaddleReplay::Reset()
{
    Restore();
    Frames.Reset();
    Write = 0;
    bSealed = false;
    Elapsed = 0.;
}

bool FPaddleReplay::Camera(FMinimalViewInfo& View) const
{
    if (!bShowing) return false;
    View.Location = CameraPosition;
    View.Rotation = (BallPosition - CameraPosition).Rotation();
    View.FOV = 78.f;
    return true;
}

void FPaddleReplay::Update(APaddlePlayerController& Player, float Delta)
{
    UWorld* World = Player.GetWorld();
    auto* Lan = World->GetGameState<APaddleLanState>();
    auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    auto* Ball = PaddleLan::LocalBall(World);
    if ((!Lan && !Game) || !IsValid(Ball)) return Reset();
    const auto Phase = Lan ? Lan->Score.Phase : Game->GetPhase();
    const bool Live = Phase == EDuelPhase::Kickoff || Phase == EDuelPhase::Playing;
    if ((!Live && Phase != EDuelPhase::Goal && Phase != EDuelPhase::Replay) ||
        (Lan && !Lan->Lobby.bReplays)) return Reset();
    if (Live && bSealed) Reset();
    const auto& Plan = Lan ? Lan->Score.Replay : Game->ReplayPlan();
    const int32 Count = Lan ? Lan->Lobby.Capacity() : 2;
    auto Driver = [&](int32 I) -> APaddleCar*
    {
        return Lan ? Lan->Cars[I].Get() : I ? Game->GetRivalCar() : Player.GetPawn<APaddleCar>();
    };
    if (!bSealed)
    {
        // Use the host snapshots already sent for prediction, never a guest's extrapolated pose.
        const auto* Frame = Lan ? &Lan->LatestFrame() : nullptr;
        FSample Current;
        Current.Step = Live ? (Frame ? Frame->Step : Game->ReplayStep()) : Plan.EndStep;
        Current.Ball = Frame ? FTransform(Frame->Ball.Rotation, Frame->Ball.Position) : Ball->GetActorTransform();
        for (int32 I = 0; I < Count; ++I)
        {
            auto* Car = Driver(I);
            if (!IsValid(Car)) continue;
            if (Frame)
            {
                const auto& View = Frame->Cars[I];
                Current.Cars[I] = FTransform(View.Body.Rotation, View.Body.Position);
                if (!View.Respawn) Current.Visible |= 1 << I;
            }
            else
            {
                Current.Cars[I] = Car->GetActorTransform();
                if (!Car->IsOut()) Current.Visible |= 1 << I;
            }
        }
        if (!Live)
        {
            Current.Ball.SetLocation(Lan ? FVector(Lan->Score.GoalCrossing) : Game->GetGoalCrossing());
            bSealed = true;
        }
        Record(Current);
    }
    if (Phase != EDuelPhase::Replay || !Plan.Length) return;
    const double Remaining = Lan ? Lan->Score.PhaseTime : Game->GetPhaseTime();
    const double HostElapsed = Plan.Duration() - Remaining * PaddlePhysics::StepsPerSecond;
    // Smooth the 60 Hz replicated countdown between packets without accumulating clock drift.
    Elapsed = !Lan || !bShowing ? HostElapsed :
        FMath::Clamp(Elapsed + Delta * PaddlePhysics::StepsPerSecond, HostElapsed, HostElapsed + 4.);
    const double Before = Plan.Length - Plan.SourceStep(Elapsed);
    const auto Pose = Sample(Plan.EndStep, Before);
    BallActor = Ball;
    BallPosition = Pose.Ball.GetLocation();
    Ball->GetSkinRoot()->SetWorldLocationAndRotation(BallPosition, Pose.Ball.GetRotation());
    Ball->ReplayHits(Plan.EndStep, Before);
    for (int32 I = 0; I < Count; ++I)
    {
        auto* Car = Driver(I);
        if (!IsValid(Car)) continue;
        Drivers[I] = Car;
        Car->SetActorHiddenInGame(!(Pose.Visible & (1 << I)));
        Car->GetPresentationRoot()->SetWorldLocationAndRotation(Pose.Cars[I].GetLocation(), Pose.Cars[I].GetRotation());
    }
    // A trailing, elevated three-quarter view. Stay on the field side of the goal line.
    const double Side = (Lan ? Lan->Score.bBlueScored : Game->PlayerScoredLast()) ? 1. : -1.;
    const double Zoom = FMath::Clamp(Before / 180., 0., 1.);
    const FVector Trailing = Sample(Plan.EndStep, Before + 20.).Ball.GetLocation();
    const FVector Desired = FMath::Lerp(BallPosition, Trailing, .6) +
        FVector(-Side * (990. + 550. * Zoom), Side * (790. + 420. * Zoom), 620. + 400. * Zoom);
    FVector Camera(FMath::Clamp(Desired.X,-4160.,4160.), FMath::Clamp(Desired.Y,-3200.,3200.),
        FMath::Clamp(Desired.Z,640.,APaddleArena::RoofHeight - 190.));
    // Drop to the height of the actual opening as the shot arrives, including elevated and split goals.
    const FVector Crossing = Lan ? FVector(Lan->Score.GoalCrossing) : Game->GetGoalCrossing();
    const auto Mouth = APaddleArena::GoalAt(Lan ? Lan->Lobby.Map : Game->GetArena()->GetMap(), Crossing.Y);
    const double Finish = FMath::SmoothStep(0., 1., 1. - Before / 90.);
    Camera = FMath::Lerp(Camera, FVector(Side * 3920., Mouth.CenterY + Side * 480., Mouth.Base + 425.), Finish);
    CameraPosition = bShowing ? FMath::Lerp(CameraPosition, Camera, 1. - FMath::Exp(-12. * Delta)) : Camera;
    bShowing = true;
}

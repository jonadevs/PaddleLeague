#include "PaddleLan.h"
#include "PaddleReconciliation.h"
#include "Components/SceneComponent.h"

#include "Chaos/SimCallbackObject.h"
#include "Engine/World.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleMatchStep.h"

namespace
{
    struct FGuestInput : Chaos::FSimCallbackInput
    {
        FPaddleControls Driver;
        void Reset() { Driver = {}; }
    };

    // Apply error measured at the acknowledged input, not the distance to the
    // delayed server pose. Carry newer motion forward, including unconfirmed jumps.
    struct FCorrection
    {
        FVector Position, Velocity, Spin;
        FQuat Rotation;

        FCorrection(const FPaddleRigidFrame& Server, const FPaddleRigidFrame& Past)
        {
            Position = Server.Position - Past.Position;
            const FVector DeltaV = Server.Velocity - Past.Velocity;
            const bool bImpact = DeltaV.SizeSquared() > FMath::Square(400.);
            Velocity = DeltaV * (bImpact ? 1. : 0.36);
            Spin = (Server.Spin - Past.Spin) * 0.4;
            Rotation = FQuat::Slerp(FQuat::Identity, Server.Rotation.Quaternion() * Past.Rotation.Quaternion().Inverse(), 0.32);
            if (Position.SizeSquared() < FMath::Square(.2 / .28)) Position = FVector::ZeroVector;
            if (Velocity.SizeSquared() < 1.) Velocity = FVector::ZeroVector;
            if (Spin.SizeSquared() < 0.0001) Spin = FVector::ZeroVector;
            if (Rotation.GetAngle() < 0.001) Rotation = FQuat::Identity;
        }

        FVector Offset(double Age) const { return PaddleReconciliation::PositionStep(Position, Velocity, Age); }

        void Apply(PaddlePhysics::FBody& Body, double Age, double Limit, double SpinLimit) const
        {
            const FVector V = FVector(Body.V()) + Velocity;
            const FVector W = FVector(Body.W()) + Spin;
            const FVector Shift = Offset(Age);
            if (!Shift.IsZero() || !Rotation.IsIdentity())
            {
                const FTransform Pose(Rotation * FQuat(Body.R()), FVector(Body.X()) + Shift);
                PaddlePhysics::Teleport(Body, Pose);
            }
            Body.SetV(V.GetClampedToMaxSize(Limit));
            Body.SetW(W.GetClampedToMaxSize(SpinLimit));
        }

        void Rebase(FPaddleRigidFrame& Later, double Age) const
        {
            Later.Position += Offset(Age);
            Later.Velocity += Velocity;
            Later.Spin += Spin;
            Later.Rotation = (Rotation * Later.Rotation.Quaternion()).Rotator();
        }
    };
}

// The same Chaos callbacks as the host. A bounded history is indexed by the input
// actually consumed by physics, including steps where a slower render frame held it.
class FPaddleGuestPrediction final : public Chaos::TSimCallbackObject<FGuestInput, Chaos::FSimCallbackNoOutput,
    Chaos::ESimCallbackOptions::Presimulate | Chaos::ESimCallbackOptions::ContactModification
        | Chaos::ESimCallbackOptions::PostSolve | Chaos::ESimCallbackOptions::RunOnFrozenGameThread>
{
public:
    TWeakObjectPtr<APaddleLanState> State;
    PaddleReconciliation::FVisualOffset HostView, GuestView, BallView;
    double CarPeak = 0, BallPeak = 0;
    int32 GapSteps = 0;

private:
    FPaddleControls Local;
    FPaddleBodies Bodies{};
    bool bActive = false;
    bool bCanDrive = false;
    uint32 ReceivedStep = 0;
    uint32 Round = 0;
    uint32 Steps = 0;
    int32 StaleSteps = 0;
    static constexpr int32 Capacity = 64;
    FPaddlePhysicsFrame History[Capacity];
    int32 Count = 0;

    FPaddlePhysicsFrame& Ago(int32 Age) { return History[(Steps - Age) % Capacity]; }

    void Record()
    {
        auto& Entry = Ago(0);
        const uint16 Held = Count && Ago(1).Sequence == Local.Sequence ? Ago(1).HeldSteps + 1 : 0;
        Entry.Capture(Bodies, Local.Sequence);
        Entry.HeldSteps = Held;
        Count = FMath::Min(Capacity, Count + 1);
    }

    int32 Find(const FPaddlePhysicsFrame& Host)
    {
        for (int32 Age = 0; Age < Count; ++Age)
        {
            const auto& Past = Ago(Age);
            if (Past.Sequence != Host.Sequence || Past.HeldSteps > Host.HeldSteps) continue;
            // Under loss, host time keeps advancing even when the last input is held.
            return FMath::Max(0, Age - (int32(Host.HeldSteps) - Past.HeldSteps));
        }
        return INDEX_NONE;
    }

    void Place(APaddleCar& Car, const FPaddleCarView& Truth)
    {
        if (Truth.Respawn)
        {
            if (!Car.IsOut()) Car.Demolish();
            Car.RespawnSteps = Truth.Respawn;
            Car.RespawnPreview = Truth.Preview;
            return;
        }
        Car.PlaceInStep(FTransform(Truth.Body.Rotation, Truth.Body.Position));
        Car.GetStepBody()->SetV(Truth.Body.Velocity);
        Car.GetStepBody()->SetW(Truth.Body.Spin);
        Car.BoostCharge = 0.01 * Truth.Boost;
    }

    void Reconcile(const FPaddlePhysicsFrame& Truth)
    {
        if (Round != Truth.Round || Count == 1 || StaleSteps >= Capacity)
        {
            Round = Truth.Round;
            HostView = GuestView = BallView = {};
            CarPeak = BallPeak = 0;
            Place(*Bodies.Cars[0], Truth.Host);
            Place(*Bodies.Cars[1], Truth.Guest);
            Bodies.Ball->ResetInStep(Truth.Ball.Position);
            auto& Ball = *Bodies.Ball->GetStepBody();
            Ball.SetV(Truth.Ball.Velocity);
            Ball.SetW(Truth.Ball.Spin);
            Count = 0;
            Record();
            return;
        }
        const int32 Age = Find(Truth);
        // Packet loss can make the server hold an old control longer. If its
        // history has expired, converge from the current state instead.
        const int32 Delay = Age == INDEX_NONE ? 0 : Age;
        constexpr double Dt = PaddlePhysics::StepSeconds;
        auto CorrectCar = [&](APaddleCar& Car, const FPaddleCarView& Target, FPaddleCarView FPaddlePhysicsFrame::* Slot,
            PaddleReconciliation::FVisualOffset& View)
        {
            const auto& Old = Ago(Delay).*Slot;
            if (Target.Respawn || Car.IsOut())
            {
                View = {};
                Place(Car, Target);
                return;
            }
            // An acknowledgement can still point into the wreck interval for a
            // few frames after respawning. Don't reset newly applied controls.
            if (Old.Respawn) return;
            const int32 Impact = PaddleReconciliation::AlignImpact(Target.Body, Delay, Count,
                [&](int32 I) -> const FPaddleRigidFrame& { return (Ago(I).*Slot).Body; });
            const int32 Index = Slot == &FPaddlePhysicsFrame::Guest
                ? PaddleReconciliation::AlignGuestJump(Target.ConsumedJumps, Impact, Count,
                    [&](int32 I) -> const FPaddleCarView& { return Ago(I).Guest; })
                : Impact;
            const FCorrection Error(Target.Body, (Ago(Index).*Slot).Body);
            const int32 Fuel = int32(Target.Boost) - Old.Boost;
            Car.BoostCharge = FMath::Clamp(Car.BoostCharge + 0.01 * Fuel, 0., APaddleCar::MaxBoost);
            const FVector Shift = Error.Offset(Index * Dt);
            View.Correct(Shift, 24.);
            CarPeak = FMath::Max(CarPeak, Shift.Size());
            Error.Apply(*Car.GetStepBody(), Index * Dt, PaddlePhysics::MaxSpeed, PaddlePhysics::CarMaxSpin);
            // Do not apply the same historical error again on the next acknowledgement.
            for (int32 I = 0; I <= Index; ++I)
                Error.Rebase((Ago(I).*Slot).Body, (Index - I) * Dt);
            for (int32 I = 0; I <= Delay; ++I)
            {
                auto& Later = Ago(I).*Slot;
                Later.Boost = FMath::Clamp(Later.Boost + Fuel, 0, 10000);
            }
        };
        CorrectCar(*Bodies.Cars[0], Truth.Host, &FPaddlePhysicsFrame::Host, HostView);
        CorrectCar(*Bodies.Cars[1], Truth.Guest, &FPaddlePhysicsFrame::Guest, GuestView);
        const int32 Index = PaddleReconciliation::AlignImpact(Truth.Ball, Delay, Count,
            [&](int32 I) -> const FPaddleRigidFrame& { return Ago(I).Ball; });
        const FCorrection Error(Truth.Ball, Ago(Index).Ball);
        const FVector Shift = Error.Offset(Index * Dt);
        BallView.Correct(Shift, 32.);
        BallPeak = FMath::Max(BallPeak, Shift.Size());
        auto& BallBody = *Bodies.Ball->GetStepBody();
        const FVector Before = BallBody.V();
        Error.Apply(BallBody, Index * Dt, PaddlePhysics::BallLimit, PaddlePhysics::BallMaxSpin);
        // A reconciliation impulse isn't an additional bounce.
        Bodies.Ball->ExpectedVelocity += FVector(BallBody.V()) - Before;
        for (int32 I = 0; I <= Index; ++I) Error.Rebase(Ago(I).Ball, (Index - I) * Dt);
    }

    void OnPreSimulate_Internal() override
    {
        bActive = false;
        APaddleLanState* Lan = State.Get();
        if (!Lan || !Lan->Frame.Step) return;
        Bodies = {{Lan->HostCar.Get(), Lan->GuestCar.Get()}, Lan->Ball.Get()};
        if (!Bodies.Ready()) return;
        if (const auto* Input = GetConsumerInput_Internal()) Local = Input->Driver;
        const auto& Server = Lan->Frame;
        ++Steps;
        Record();
        if (Server.Step != ReceivedStep)
        {
            ReceivedStep = Server.Step;
            Reconcile(Server);
            StaleSteps = 0;
        }
        else ++StaleSteps;
        GapSteps = StaleSteps;
        const auto Phase = Lan->Score.Phase;
        bActive = true;
        bCanDrive = StaleSteps < 30 && (Phase == EDuelPhase::Kickoff || Phase == EDuelPhase::Playing);
        FPaddleControls Remote;
        Remote.Steering = Server.Steering / 127.;
        Remote.Throttle = Server.Throttle / 127.;
        Remote.Pitch = Server.Pitch / 127.;
        Remote.Roll = Server.Roll / 127.;
        Remote.bFreeRoll = Server.Buttons & 1;
        Remote.bBoost = Server.Buttons & 4;
        Remote.bPowerslide = Server.Buttons & 2;
        Remote.bJumpHeld = Server.Buttons & 8;
        Remote.JumpPresses = Server.Jumps;
        Bodies.Cars[0]->SetStepControls(Remote);
        Bodies.Cars[0]->Controls = Remote;
        Bodies.Cars[1]->SetStepControls(Local);
        Bodies.Drive(GetDeltaTime_Internal(), Steps * PaddlePhysics::StepSeconds, Lan->ClientCourt, bCanDrive, Phase == EDuelPhase::Kickoff);
    }

    void OnContactModification_Internal(Chaos::FCollisionContactModifier& Modifier) override
    {
        if (bActive) Bodies.Contacts(Modifier, bCanDrive, false);
    }

    void OnPostSolve_Internal() override
    {
        if (bActive) Bodies.Finish(GetDeltaTime_Internal());
    }

    FName GetFNameForStatId() const override
    {
        static const FLazyName Name("FPaddleGuestPrediction");
        return Name;
    }
};

void APaddleLanState::StartPrediction()
{
    auto* Solver = GetWorld()->GetPhysicsScene()->GetSolver();
    Solver->SetIsDeterministic(true);
    Prediction = Solver->CreateAndRegisterSimCallbackObject_External<FPaddleGuestPrediction>();
    ClientCourt.Gather(*ClientArena);
    Prediction->State = this;
}

void APaddleLanState::Predict(const FPaddleControls& Controls, uint16 Sequence)
{
    if (!Prediction) return;
    auto& Driver = Prediction->GetProducerInputData_External()->Driver;
    Driver = Controls;
    Driver.Sequence = Sequence;
}

// The ball's post-physics tick runs after Chaos has published the new actor poses.
void APaddleLanState::PresentPrediction(float DeltaSeconds)
{
    if (!Prediction || !IsValid(HostCar) || !IsValid(GuestCar) || !IsValid(Ball)) return;
    const bool bPlaying = Score.Phase == EDuelPhase::Kickoff || Score.Phase == EDuelPhase::Playing;
    auto Present = [&](USceneComponent* Skin, PaddleReconciliation::FVisualOffset& View, bool bOutOfPlay)
    {
        if (!bPlaying || bOutOfPlay) View = {};
        const FVector Shift = View.Advance(DeltaSeconds);
        if (!Shift.IsZero() || !Skin->GetRelativeLocation().IsZero())
            Skin->SetRelativeLocation(Skin->GetAttachParent()->GetComponentTransform().InverseTransformVector(Shift));
    };
    Present(HostCar->GetSkinRoot(), Prediction->HostView, HostCar->IsOut());
    Present(GuestCar->GetSkinRoot(), Prediction->GuestView, GuestCar->IsOut());
    Present(Ball->GetSkinRoot(), Prediction->BallView, false);
    const double Decay = FMath::Exp(-2. * DeltaSeconds);
    CarCorrectionCm = bPlaying ? FMath::Max(CarCorrectionCm * Decay, Prediction->CarPeak) : 0.;
    BallCorrectionCm = bPlaying ? FMath::Max(BallCorrectionCm * Decay, Prediction->BallPeak) : 0.;
    Prediction->CarPeak = Prediction->BallPeak = 0.;
    UpdateGapMs = FMath::RoundToInt(1000. * Prediction->GapSteps * PaddlePhysics::StepSeconds);
}

void APaddleLanState::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Prediction)
    {
        if (auto* Scene = GetWorld()->GetPhysicsScene())
            Scene->GetSolver()->UnregisterAndFreeSimCallbackObject_External(Prediction);
        Prediction = nullptr;
    }
    Super::EndPlay(Reason);
}

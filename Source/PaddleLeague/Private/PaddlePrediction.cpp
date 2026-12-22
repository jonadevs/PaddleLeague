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
#include "PaddleAudio.h"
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
    PaddleReconciliation::FVisualOffset Views[4], BallView;
    int32 Seat = INDEX_NONE;
    double CarPeak = 0, BallPeak = 0;
    double RemoteDecay = .045;
    int32 GapSteps = 0;

private:
    FPaddleControls Local;
    FPaddleBodies Bodies{};
    bool bActive = false;
    bool bLiveContacts = false;
    uint32 ReceivedStep = 0;
    uint32 Round = 0;
    uint32 Steps = 0;
    int32 StaleSteps = 0;
    static constexpr int32 Capacity = 64;
    FPaddlePhysicsFrame History[Capacity];
    int32 Count = 0;
    PaddleReconciliation::FWorldClock WorldClock;
    // The next host frame places every body, whatever this guest predicted before.
    bool bResync = true;
    // Lobby warm-up: the cars seen so far and the host's placement counts already followed.
    TWeakObjectPtr<APaddleCar> Known[4];
    uint8 Placed[4] = {};
    uint8 BallPlaced = 0;

    FPaddlePhysicsFrame& Ago(int32 Age) { return History[(Steps - Age) % Capacity]; }

    void Record()
    {
        auto& Entry = Ago(0);
        const auto& Previous = Ago(1).Cars[Seat];
        const uint16 Held = Count && Previous.Sequence == Local.Sequence ? Previous.HeldSteps + 1 : 0;
        Entry.Capture(Bodies);
        Entry.Cars[Seat].Sequence = Local.Sequence;
        Entry.Cars[Seat].HeldSteps = Held;
        Count = FMath::Min(Capacity, Count + 1);
    }

    int32 Find(const FPaddleCarView& Host)
    {
        for (int32 Age = 0; Age < Count; ++Age)
        {
            const auto& Past = Ago(Age).Cars[Seat];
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
            if (!Car.IsOut())
            {
                Car.DemolitionPoint = Truth.Body.Position;
                Car.Demolish();
            }
            Car.RespawnSteps = Truth.Respawn;
            Car.RespawnPreview = Truth.Preview;
            return;
        }
        Car.PlaceInStep(FTransform(Truth.Body.Rotation, Truth.Body.Position));
        Car.FormStep = Truth.FormStep;
        Car.Walker.Restore(Truth.WalkerState);
        if (Truth.FormStep) Car.JumpPressesUsed = Truth.ConsumedJumps;
        Car.GetStepBody()->SetV(Truth.Body.Velocity);
        Car.GetStepBody()->SetW(Truth.Body.Spin);
        Car.BoostCharge = 0.01 * Truth.Boost;
    }

    void PlaceBall(const FPaddleRigidFrame& Truth)
    {
        Bodies.Ball->ResetInStep(Truth.Position);
        auto& Ball = *Bodies.Ball->GetStepBody();
        Ball.SetV(Truth.Velocity);
        Ball.SetW(Truth.Spin);
    }

    void Reconcile(const FPaddlePhysicsFrame& Truth, FPaddleCorrections& Stats)
    {
        if (Round != Truth.Round || Count == 1 || StaleSteps >= Capacity || bResync || Placed[Seat] != Truth.Cars[Seat].Placed)
        {
            Round = Truth.Round;
            bResync = false;
            BallPlaced = Truth.BallPlaced;
            for (int32 I = 0; I < UE_ARRAY_COUNT(Bodies.Cars); ++I)
            {
                Known[I] = Bodies.Cars[I];
                Placed[I] = Truth.Cars[I].Placed;
            }
            for (auto& View : Views) View = {};
            BallView = {};
            CarPeak = BallPeak = 0;
            WorldClock = {};
            RemoteDecay = .045;
            for (int32 I = 0; I < UE_ARRAY_COUNT(Bodies.Cars); ++I)
                if (Bodies.Cars[I]) Place(*Bodies.Cars[I], Truth.Cars[I]);
            PlaceBall(Truth.Ball);
            Count = 0;
            Record();
            return;
        }
        // The warm-up moves one body at a time. The history has to agree, or the jump would count as an error.
        uint8 Skip = 0;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Bodies.Cars); ++I)
        {
            if (!Bodies.Cars[I] || I == Seat) continue;
            const bool bNew = Known[I] != Bodies.Cars[I];
            if (Placed[I] == Truth.Cars[I].Placed)
            {
                // A friend's new car. Until the host has placed it, the frame still describes the last one.
                if (bNew) Skip |= 1 << I;
                continue;
            }
            Known[I] = Bodies.Cars[I];
            Placed[I] = Truth.Cars[I].Placed;
            Views[I] = {};
            Place(*Bodies.Cars[I], Truth.Cars[I]);
            for (int32 Back = 0; Back < Count; ++Back) Ago(Back).Cars[I] = Truth.Cars[I];
        }
        if (BallPlaced != Truth.BallPlaced)
        {
            BallPlaced = Truth.BallPlaced;
            BallView = {};
            PlaceBall(Truth.Ball);
            for (int32 Back = 0; Back < Count; ++Back) Ago(Back).Ball = Truth.Ball;
        }
        const int32 Age = Find(Truth.Cars[Seat]);
        const int32 WorldAge = WorldClock.Observe(Steps, Truth.Step, Age, Count);
        // Ease other cars over longer gaps without delaying local steering.
        const double Interval = (StaleSteps + 1) * PaddlePhysics::StepSeconds;
        RemoteDecay = FMath::Lerp(RemoteDecay, FMath::Clamp(Interval * 2., .045, .085), .2);
        double LocalCm = 0, RemoteCm = 0, TurnDegrees = 0;
        constexpr double Dt = PaddlePhysics::StepSeconds;
        auto CorrectCar = [&](int32 Slot)
        {
            const int32 Delay = Slot == Seat && Age != INDEX_NONE ? Age : WorldAge;
            auto& Car = *Bodies.Cars[Slot];
            const auto& Target = Truth.Cars[Slot];
            auto& View = Views[Slot];
            const auto& Old = Ago(Delay).Cars[Slot];
            if (Target.Respawn || Car.IsOut())
            {
                View = {};
                Place(Car, Target);
                return;
            }
            // Compare at the acknowledged step, not against the predicted
            // present. An older ground frame must not undo a local wall jump.
            if (Car.FormStep != Target.FormStep ||
                (Old.WalkerState != Target.WalkerState && Car.JumpPressesUsed <= Target.ConsumedJumps))
            {
                Car.Walker.Restore(Target.WalkerState);
                if (Target.FormStep)
                    Car.JumpPressesUsed = FMath::Max(Car.JumpPressesUsed, Target.ConsumedJumps);
            }
            Car.FormStep = Target.FormStep;
            // An acknowledgement can still point into the wreck interval for a
            // few frames after respawning. Don't reset newly applied controls.
            if (Old.Respawn) return;
            const int32 Impact = PaddleReconciliation::AlignImpact(Target.Body, Delay, Count,
                [&](int32 I) -> const FPaddleRigidFrame& { return (Ago(I).Cars[Slot]).Body; });
            const int32 Index = Slot == Seat
                ? PaddleReconciliation::AlignGuestJump(Target.ConsumedJumps, Impact, Count,
                    [&](int32 I) -> const FPaddleCarView& { return Ago(I).Cars[Seat]; })
                : Impact;
            const FCorrection Error(Target.Body, (Ago(Index).Cars[Slot]).Body);
            const int32 Fuel = int32(Target.Boost) - Old.Boost;
            Car.BoostCharge = FMath::Clamp(Car.BoostCharge + 0.01 * Fuel, 0., APaddleCar::MaxBoost);
            const FVector Shift = Error.Offset(Index * Dt);
            View.Correct(Shift, Slot == Seat ? 24. : 32., Error.Rotation);
            if (Slot == Seat)
            {
                LocalCm = Shift.Size();
                TurnDegrees = FMath::RadiansToDegrees(Error.Rotation.AngularDistance(FQuat::Identity));
            }
            else RemoteCm = FMath::Max(RemoteCm, Shift.Size());
            CarPeak = FMath::Max(CarPeak, Shift.Size());
            Error.Apply(*Car.GetStepBody(), Index * Dt, PaddlePhysics::MaxSpeed, PaddlePhysics::CarMaxSpin);
            // Do not apply the same historical error again on the next acknowledgement.
            for (int32 I = 0; I <= Index; ++I)
                Error.Rebase((Ago(I).Cars[Slot]).Body, (Index - I) * Dt);
            for (int32 I = 0; I <= Delay; ++I)
            {
                auto& Later = Ago(I).Cars[Slot];
                Later.Boost = FMath::Clamp(Later.Boost + Fuel, 0, 10000);
            }
        };
        for (int32 I = 0; I < UE_ARRAY_COUNT(Bodies.Cars); ++I)
            if (Bodies.Cars[I] && !(Skip & (1 << I))) CorrectCar(I);
        const auto SampleBall = [&](int32 I) -> const FPaddleRigidFrame& { return Ago(I).Ball; };
        const int32 Index = PaddleReconciliation::AlignImpact(Truth.Ball, WorldAge, Count, SampleBall);
        const int32 Travel = PaddleReconciliation::BallTravelSteps(Index, SampleBall);
        const FCorrection Error(Truth.Ball, Ago(Index).Ball);
        const FVector Shift = Error.Offset(Travel * Dt);
        Stats.Record(LocalCm, RemoteCm, Shift.Size(), TurnDegrees);
        BallView.Correct(Shift, 32.);
        BallPeak = FMath::Max(BallPeak, Shift.Size());
        auto& BallBody = *Bodies.Ball->GetStepBody();
        const FVector Before = BallBody.V();
        Error.Apply(BallBody, Travel * Dt, PaddlePhysics::BallLimit, PaddlePhysics::BallMaxSpin);
        // A reconciliation impulse isn't an additional bounce.
        Bodies.Ball->ExpectedVelocity += FVector(BallBody.V()) - Before;
        for (int32 I = 0; I <= Index; ++I) Error.Rebase(Ago(I).Ball, FMath::Min(Travel, Index - I) * Dt);
    }

    void OnPreSimulate_Internal() override
    {
        bActive = false;
        APaddleLanState* Lan = State.Get();
        if (!Lan || !Lan->Frame.Step) return;
        // Besides a match, only the lobby warm-up is predicted, and only on the host's court.
        const bool bWarmup = Lan->Score.Phase == EDuelPhase::Training && Lan->Warmup.IsRunning();
        const auto* Court = Lan->ClientArena.Get();
        if (Lan->Score.Phase == EDuelPhase::Training && (!bWarmup || !Court ||
            Court->GetMap() != Lan->Lobby.Map || Court->GetLayoutSeed() != Lan->Lobby.LayoutSeed))
        {
            Count = GapSteps = StaleSteps = 0;
            bResync = true;
            return;
        }
        Bodies = {};
        Bodies.Ball = Lan->Ball.Get();
        for (int32 I = 0; I < Lan->Lobby.Capacity(); ++I)
        {
            if (!IsValid(Lan->Cars[I]))
            {
                if (!bWarmup) return;
                continue;
            }
            Bodies.Cars[I] = Lan->Cars[I].Get();
        }
        // Friends join the warm-up one at a time, so it runs with the cars that are here.
        if (bWarmup) Bodies.DropUnready();
        if (Seat <= 0 || !Bodies.Cars[Seat]) return;
        if (bWarmup ? !Bodies.Ball : !Bodies.Ready()) return;
        if (const auto* Input = GetConsumerInput_Internal()) Local = Input->Driver;
        const auto& Server = Lan->Frame;
        ++Steps;
        Record();
        if (Server.Step != ReceivedStep)
        {
            APaddleCar& Guest = *Bodies.Cars[Seat];
            if (ReceivedStep && Guest.PadPickups != Server.Cars[Seat].PadPickups)
                Guest.CourtAudio->Inputs->Pickup.Store(true);
            if (ReceivedStep && Guest.SmallPadPickups != Server.Cars[Seat].SmallPadPickups)
                Guest.CourtAudio->Inputs->SmallPickup.Store(true);
            Guest.PadPickups = Server.Cars[Seat].PadPickups;
            Guest.SmallPadPickups = Server.Cars[Seat].SmallPadPickups;
            ReceivedStep = Server.Step;
            Reconcile(Server, Lan->NetworkStats.Pending);
            // Every visible car uses the confirmed notice for its underbody pulse.
            for (int32 I = 0; I < Lan->Lobby.Capacity(); ++I)
                if (Bodies.Cars[I]) Bodies.Cars[I]->ResetNoticeSteps = Server.Cars[I].ResetNoticeSteps;
            StaleSteps = 0;
        }
        else ++StaleSteps;
        GapSteps = StaleSteps;
        const auto Phase = Lan->Score.Phase;
        bActive = true;
        bLiveContacts = StaleSteps < 30 && (bWarmup || APaddleGameMode::IsLivePhase(Phase));
        const bool bCanDrive = bLiveContacts || (StaleSteps < 30 && Phase == EDuelPhase::Goal);
        uint8 Idle = 0;
        for (int32 I = 0; I < Lan->Lobby.Capacity(); ++I)
        {
            if (!Bodies.Cars[I]) continue;
            if (bWarmup && !Lan->OnPitch(I)) Idle |= 1 << I;
            if (I == Seat)
            {
                Bodies.Cars[I]->SetStepControls(Local);
                continue;
            }
            const auto& View = Server.Cars[I];
            FPaddleControls Remote;
            Remote.Steering = View.Steering / 127.;
            Remote.Throttle = View.Throttle / 127.;
            Remote.Pitch = View.Pitch / 127.;
            Remote.Roll = View.Roll / 127.;
            Remote.bFreeRoll = View.Buttons & 1;
            Remote.bBoost = View.Buttons & 4;
            Remote.bPowerslide = View.Buttons & 2;
            Remote.bJumpHeld = View.Buttons & 8;
            Remote.bRun = View.Buttons & 16;
            Remote.JumpPresses = View.Jumps;
            Remote.JumpAxes = View.JumpAxes;
            Bodies.Cars[I]->SetStepControls(Remote);
            Bodies.Cars[I]->Controls = Remote;
        }
        Bodies.Drive(GetDeltaTime_Internal(), Steps * PaddlePhysics::StepSeconds, Lan->ClientCourt, bCanDrive, Phase == EDuelPhase::Kickoff, Idle);
    }

    void OnContactModification_Internal(Chaos::FCollisionContactModifier& Modifier) override
    {
        if (bActive) Bodies.Contacts(Modifier, bLiveContacts, false);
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
    Prediction->Seat = LocalSeat();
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
    if (Score.Phase == EDuelPhase::Replay) return;
    if (!Prediction || !IsValid(Ball)) return;
    const bool bPlaying = APaddleGameMode::IsLivePhase(Score.Phase) || Score.Phase == EDuelPhase::Goal || Warmup.IsRunning();
    auto Present = [&](USceneComponent* Skin, PaddleReconciliation::FVisualOffset& View, bool bOutOfPlay, double DecayTime)
    {
        if (!bPlaying || bOutOfPlay) View = {};
        const FVector Shift = View.Advance(DeltaSeconds, DecayTime);
        const auto& Parent = Skin->GetAttachParent()->GetComponentTransform();
        if (!Shift.IsZero() || !Skin->GetRelativeLocation().IsZero())
            Skin->SetRelativeLocation(Parent.InverseTransformVector(Shift));
        if (!View.Turn.IsIdentity() || !Skin->GetRelativeRotation().IsZero())
        {
            const FQuat Base = Parent.GetRotation();
            Skin->SetRelativeRotation(Base.Inverse() * View.Turn * Base);
        }
    };
    for (int32 I = 0; I < UE_ARRAY_COUNT(Cars); ++I)
        if (IsValid(Cars[I])) Present(Cars[I]->GetPresentationRoot(), Prediction->Views[I], Cars[I]->IsOut(),
            I == Prediction->Seat ? .045 : Prediction->RemoteDecay);
    Present(Ball->GetSkinRoot(), Prediction->BallView, false, .045);
    const double Decay = FMath::Exp(-2. * DeltaSeconds);
    CarCorrectionCm = bPlaying ? FMath::Max(CarCorrectionCm * Decay, Prediction->CarPeak) : 0.;
    BallCorrectionCm = bPlaying ? FMath::Max(BallCorrectionCm * Decay, Prediction->BallPeak) : 0.;
    Prediction->CarPeak = Prediction->BallPeak = 0.;
    UpdateGapMs = FMath::RoundToInt(1000. * Prediction->GapSteps * PaddlePhysics::StepSeconds);
}

void APaddleLanState::EndPlay(const EEndPlayReason::Type Reason)
{
    NetworkStats.Tick(*this, 0., true);
    if (Prediction)
    {
        if (auto* Scene = GetWorld()->GetPhysicsScene())
            Scene->GetSolver()->UnregisterAndFreeSimCallbackObject_External(Prediction);
        Prediction = nullptr;
    }
    Super::EndPlay(Reason);
}

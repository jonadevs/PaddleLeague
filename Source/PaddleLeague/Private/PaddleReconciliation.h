#pragma once

#include "PaddleLan.h"

namespace PaddleReconciliation
{
    // The local car follows its exact input acknowledgment. The world follows
    // the host's fixed-step timeline. A delayed or missing control packet must
    // not drag all the other bodies backwards and forwards in history.
    struct FWorldClock
    {
        double Age = 0;
        uint32 LastLocal = 0, LastHost = 0;
        bool bStarted = false;

        int32 Observe(uint32 Local, uint32 Host, int32 InputAge, int32 Count)
        {
            if (!bStarted)
            {
                if (InputAge == INDEX_NONE) return 0;
                Age = InputAge;
                bStarted = true;
            }
            else
            {
                // Subtract unsigned clocks separately so each can wrap.
                Age += double(Local - LastLocal) - double(Host - LastHost);
                if (InputAge != INDEX_NONE)
                    Age += FMath::Clamp((InputAge - Age) * .125, -.25, .25);
            }
            LastLocal = Local;
            LastHost = Host;
            Age = FMath::Clamp(Age, 0., double(Count - 1));
            return FMath::RoundToInt(Age);
        }
    };

    // Both poses are captured BEFORE consuming the step's input. A held packet
    // can advance across an unacknowledged press, even for an ordinary jump
    // whose vertical impulse is too small to be classified as an impact.
    template <typename TSample>
    int32 AlignGuestJump(uint32 Used, int32 Age, int32 Count, TSample Sample)
    {
        const uint32 Past = Sample(Age).ConsumedJumps;
        if (Past == Used) return Age;
        const int32 Direction = Past > Used ? 1 : -1;
        // A dropped pair of taps can reach the host together well after the
        // guest started flipping. Search up to 200 ms, only across that pair.
        if (FMath::Max(Past, Used) - FMath::Min(Past, Used) > 2) return Age;
        for (int32 I = 1; I <= 24; ++I)
        {
            const int32 Index = Age + Direction * I;
            if (Index < 0 || Index >= Count || Sample(Index).Respawn) break;
            if (Sample(Index).ConsumedJumps == Used) return Index;
        }
        return Age;
    }

    // An input acknowledgement can land just across a collision from the matching
    // guest sample. Only move to the other side of a sharp velocity change if the
    // pose is nearby and the candidate explains most of the velocity disagreement.
    template <typename TSample>
    int32 AlignImpact(const FPaddleRigidFrame& Target, int32 Age, int32 Count, TSample Sample)
    {
        const auto& Original = Sample(Age);
        const double Error = FVector::DistSquared(Target.Velocity, Original.Velocity);
        if (Error < FMath::Square(400.)) return Age;
        int32 Best = Age;
        double Cost = TNumericLimits<double>::Max();
        for (int32 Direction : {-1, 1})
        {
            bool bCrossedImpact = false;
            for (int32 I = 1; I <= 6; ++I)
            {
                const int32 Index = Age + Direction * I;
                if (Index < 0 || Index >= Count) break;
                const auto& Candidate = Sample(Index);
                const auto& Previous = Sample(Index - Direction);
                if (FVector::DistSquared(Candidate.Position, Previous.Position) > FMath::Square(80.)) break;
                bCrossedImpact |= FVector::DistSquared(Candidate.Velocity, Previous.Velocity) > FMath::Square(300.);
                if (!bCrossedImpact) continue;
                const double DeltaV = FVector::DistSquared(Target.Velocity, Candidate.Velocity);
                const double DeltaX = FVector::DistSquared(Target.Position, Candidate.Position);
                if (DeltaV >= 0.25 * Error || DeltaX > FMath::Square(80.)) continue;
                const double Score = DeltaX + DeltaV * FMath::Square(.04) + FMath::Square(4. * I);
                if (Score < Cost)
                {
                    Best = Index;
                    Cost = Score;
                }
            }
        }
        return Best;
    }

    // Don't extrapolate a disputed ball impulse through a subsequent hit or
    // rebound. Apply the velocity correction now, but stop projecting its travel
    // at the next contact in the predicted history.
    template <typename TSample>
    int32 BallTravelSteps(int32 Age, TSample Sample)
    {
        for (int32 I = Age; I > 0; --I)
        {
            const auto& A = Sample(I);
            const auto& B = Sample(I - 1);
            if (FVector::DistSquared(A.Velocity, B.Velocity) > FMath::Square(300.) ||
                FVector::DistSquared(A.Position, B.Position) > FMath::Square(80.))
                return Age - I;
        }
        return Age;
    }

    // The time of an impact within the unconfirmed interval is unknown. Applying
    // the whole impulse for the entire interval can move the ball several metres.
    // Keep velocity authoritative and let later snapshots close the position gap.
    inline FVector PositionStep(const FVector& Error, const FVector& DeltaV, double Age)
    {
        if (Error.SizeSquared() > FMath::Square(400.)) return Error;
        const FVector Travel = (DeltaV * FMath::Min(.08, Age)).GetClampedToMaxSize(24.);
        return (Error * .28 + Travel).GetClampedToMaxSize(45.);
    }

    // Only the rendered skin carries the residual. Never delay controls, contacts
    // or server corrections. Large jumps are deliberate resets or lost history.
    struct FVisualOffset
    {
        FVector Residual = FVector::ZeroVector;
        FQuat Turn = FQuat::Identity;

        void Correct(const FVector& Shift, double Limit, const FQuat& Rotation = FQuat::Identity)
        {
            if (Shift.SizeSquared() > FMath::Square(100.))
            {
                *this = {};
                return;
            }
            Residual = (Residual - Shift).GetClampedToMaxSize(Limit);
            Turn = (Turn * Rotation.Inverse()).GetNormalized();
            const double Angle = Turn.AngularDistance(FQuat::Identity);
            constexpr double MaxTurn = UE_DOUBLE_PI / 18.;
            if (Angle > MaxTurn) Turn = FQuat::Slerp(FQuat::Identity, Turn, MaxTurn / Angle);
        }

        FVector Advance(double Seconds, double DecayTime = .045)
        {
            const double Fraction = FMath::Exp(-Seconds / DecayTime);
            Residual *= Fraction;
            Turn = FQuat::Slerp(FQuat::Identity, Turn, Fraction);
            if (Turn.IsIdentity(.0001)) Turn = FQuat::Identity;
            if (Residual.SizeSquared() < .01) Residual = FVector::ZeroVector;
            return Residual;
        }
    };
}

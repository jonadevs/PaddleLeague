#pragma once

#include "PaddleLan.h"

namespace PaddleReconciliation
{
    // Both poses are captured BEFORE consuming the step's input. A held packet
    // can advance across an unacknowledged press, even for an ordinary jump
    // whose vertical impulse is too small to be classified as an impact.
    template <typename TSample>
    int32 AlignGuestJump(uint32 Used, int32 Age, int32 Count, TSample Sample)
    {
        const uint32 Past = Sample(Age).ConsumedJumps;
        if (Past == Used) return Age;
        const int32 Direction = Past > Used ? 1 : -1;
        for (int32 I = 1; I <= 6; ++I)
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

        void Correct(const FVector& Shift, double Limit)
        {
            if (Shift.SizeSquared() > FMath::Square(100.)) Residual = FVector::ZeroVector;
            else Residual = (Residual - Shift).GetClampedToMaxSize(Limit);
        }

        FVector Advance(double Seconds)
        {
            Residual *= FMath::Exp(-Seconds / .045);
            if (Residual.SizeSquared() < .01) Residual = FVector::ZeroVector;
            return Residual;
        }
    };
}

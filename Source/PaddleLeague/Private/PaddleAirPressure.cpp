#include "PaddleCar.h"
#include "ProceduralMeshComponent.h"

// Physics only queues the contact frame. Keep the wave at the launch point even at full speed.
void APaddleCar::QueueSurfaceWave(const FQuat& Rotation, double Strength, EPressure Kind)
{
    FVector Point = FVector::ZeroVector, Normal = FVector::ZeroVector;
    int32 Count = 0;
    for (const FWheelState& Wheel : Wheels)
    {
        if (!Wheel.bContact) continue;
        Point += Wheel.Point;
        Normal += Wheel.Normal;
        ++Count;
    }
    if (!Count || !Normal.Normalize()) return;
    const FQuat Frame = FRotationMatrix::MakeFromZX(Normal, Rotation.GetForwardVector()).ToQuat();
    PendingWaves.Add({Kind, FTransform(Frame, Point / Count), Strength});
}

void APaddleCar::ClearAirPressure()
{
    PendingWaves.Reset();
    Waves.Reset();
    Sweep.Reset();
    AirPressure->SetVisibility(false);
}

void APaddleCar::UpdateAirPressure(double Dt)
{
    // The host's existing notice counts down once per physics step. Only its leading
    // quarter-second lights the wheels, independent of the player's HUD preference.
    constexpr int32 PulseSteps = PaddlePhysics::StepsFor(.275);
    const int32 Elapsed = ResetNoticeDuration - ResetNoticeSteps;
    const bool bPulse = Elapsed < PulseSteps;
    if (!bPulse && !bFlipping && PendingWaves.IsEmpty() && Waves.IsEmpty() && Sweep.IsEmpty())
    {
        if (AirPressure->IsVisible()) AirPressure->SetVisibility(false);
        return;
    }
    if (IsOut() || !AirPressure->GetMaterial(0))
    {
        ClearAirPressure();
        return;
    }
    constexpr int32 MaxWaves = 3;
    constexpr int32 Segments = 32;
    constexpr int32 StripSize = (Segments + 1) * 2;
    constexpr int32 Capacity = (MaxWaves * 4 + 2 + 4) * StripSize; // waves, flip, reset
    for (FPressureWave& Wave : Waves)
        Wave.Age += Dt / (Wave.Kind == EPressure::Takeoff ? .25 : .18);
    Waves.RemoveAll([](const FPressureWave& Wave) { return Wave.Age >= 1.; });
    Waves.Append(PendingWaves);
    PendingWaves.Reset();
    if (Waves.Num() > MaxWaves) Waves.RemoveAt(0, Waves.Num() - MaxWaves, EAllowShrinking::No);

    // Follow the displayed rotation, ignoring translation so a fast flip never draws a long boost trail.
    const FTransform Pose = PresentationRoot->GetComponentTransform();
    constexpr double SweepLifetime = .16;
    for (FSweepSample& Sample : Sweep) Sample.Age += Dt;
    while (Sweep.Num() > 1 && Sweep[1].Age >= SweepLifetime) Sweep.RemoveAt(0, 1, EAllowShrinking::No);
    if (bOnGround || (!Sweep.IsEmpty() && Sweep.Last().Age >= SweepLifetime)) Sweep.Reset();
    if (bFlipping && !bCancelSweep && !FlipTorque.IsNearlyZero() && Dt > 0.)
        Sweep.Add({Pose.GetRotation(), 0.});
    if (!bPulse && Waves.IsEmpty() && Sweep.Num() < 2)
    {
        AirPressure->SetVisibility(false);
        return;
    }

    AirVertices.Reset(Capacity);
    AirStates.Reset(Capacity);
    AirStyles.Reset(Capacity);
    auto Pair = [&](FVector Centre, FVector Span, double Age, double Alpha, double Profile)
    {
        AirVertices.Append({Centre - Span, Centre + Span});
        for (int32 I = 0; I < 2; ++I)
        {
            AirStates.Emplace(Age, Alpha);
            AirStyles.Emplace(Profile, bOrange ? 1. : 0.);
        }
    };

    if (bPulse)
    {
        // Four hooked strokes race out from the belly and curl round the tyres.
        // Follow the rendered car as it separates from the ball or spends the new flip.
        const double T = double(Elapsed) / PulseSteps;
        const double Reach = 1. - FMath::Square(1. - FMath::Min(1., T * 2.6));
        const double Tail = FMath::SmoothStep(.16, 1., T);
        const double Alpha = 2.3 * (1. - FMath::SmoothStep(.24, 1., T));
        for (double Axle : {-1., 1.})
        {
            for (double Side : {-1., 1.})
            {
                const double X = ShownAxleX(Axle);
                const double Y = ShownTrackHalf() + 22.;
                for (int32 I = 0; I <= Segments; ++I)
                {
                    const double U = double(I) / Segments;
                    const double S = FMath::Lerp(.08 + .76 * Tail, .94 + .24 * Reach, U);
                    const double Curl = FMath::Square(FMath::Max(0., S - .78) / .4);
                    const FVector Point(X * S, Side * Y * (S - .12 * Curl),
                        -BodyRideHeight() + 11. - 14. * S * S + 19. * Curl);
                    const FVector Span(-Axle * 10., Side * 6., 8. - 14. * Curl);
                    Pair(Pose.TransformPositionNoScale(Point), Pose.TransformVectorNoScale(Span), T, Alpha, 2.);
                }
            }
        }
    }

    for (const FPressureWave& Wave : Waves)
    {
        const double T = Wave.Age;
        const double Ease = T * (2. - T);
        const double Alpha = Wave.Strength * (1. - FMath::SmoothStep(.13, 1., T));
        const FVector Up = Wave.Frame.GetUnitAxis(EAxis::Z);
        const FVector Forward = Wave.Frame.GetUnitAxis(EAxis::X);
        const FVector Right = Wave.Frame.GetUnitAxis(EAxis::Y);
        const bool bLanding = Wave.Kind == EPressure::Landing;
        const bool bAir = Wave.Kind == EPressure::AirJump;
        for (double Side : {-1., 1.})
        {
            for (int32 Layer = 0; Layer < 2; ++Layer)
            {
                FVector Origin = Wave.Frame.GetLocation();
                if (Wave.Kind == EPressure::Stall)
                {
                    // Matched streaks off both flanks, with an open centre above the roof.
                    for (int32 I=0; I<=Segments; ++I)
                    {
                        const double U = double(I)/Segments;
                        const FVector Out = Side*Right + (Layer ? -.33 : .33)*Forward;
                        const double Reach = 44.+Ease*115.+(U-.5)*(86.-38.*T);
                        const FVector Center = Origin + Out*Reach - Up*(12.+T*24.-9.*FMath::Sin(U*UE_PI));
                        Pair(Center,(Up*10.+Forward*7.)*FMath::Sin(U*UE_PI),T,Alpha*1.6,2.);
                    }
                    continue;
                }
                if (bLanding)
                    Origin += Side * ShownTrackHalf() * Right + ShownAxleX(Layer ? 1. : -1.) * Forward;
                for (int32 I = 0; I <= Segments; ++I)
                {
                    const double U = double(I) / Segments;
                    const double Angle = (U - .5) * (bLanding ? 2. : 3.06) + .17 * Layer;
                    const FVector Out = Side * FMath::Cos(Angle) * Right + FMath::Sin(Angle) * Forward;
                    if (bLanding)
                    {
                        Pair(Origin + Out * (9. + 48. * Ease) + Up * (6. + 7. * Ease),
                            Out * 16. + Up * (7. + 11. * Ease), T, Alpha * 1.35, 1.);
                    }
                    else if (bAir)
                    {
                        const double Radius = 22. + 53. * Ease - Layer * 13.;
                        Pair(Origin + Out * Radius - Up * (7. + 38. * T + Layer * 13.),
                            Out * (10. + 16. * T) - Up * (10. + 14. * T), T, Alpha * (Layer ? 1.15 : .93), Layer);
                    }
                    else
                    {
                        const double Radius = 41. + 104. * Ease - Layer * (8. + 21. * Ease);
                        // Turn the soft inner lip upwards to keep the wave readable at a low chase angle.
                        const FVector Lip = Layer ? Up * (11. + 18. * T) - Out * 14. : Up * 6. + Out * 19.;
                        Pair(Origin + Out * Radius + Up * (Layer ? 10. + 9. * T : 4.),
                            Lip, T, Alpha * (Layer ? .82 : 1.), Layer);
                    }
                }
            }
        }
    }

    if (Sweep.Num() >= 2)
    {
        // The rising edge is opposite the direction of the dodge. Split pitch sweeps over the
        // two rear/front corners so they remain visible when seen end-on from chase camera.
        const FVector Axis = FlipTorque.GetSafeNormal();
        const FVector Edge = FVector::CrossProduct(FVector::UpVector, Axis);
        const FVector Extent = BodyExtent();
        const double Radius = FMath::Abs(Edge.X) * Extent.X + FMath::Abs(Edge.Y) * Extent.Y;
        const bool bPitch = FMath::Abs(Axis.Y) > .85;
        const double Oldest = FMath::Min(SweepLifetime, Sweep[0].Age);
        const double Newest = Sweep.Last().Age;
        const double Alpha = (1. - FMath::SmoothStep(0., SweepLifetime, Newest))
            * FMath::SmoothStep(0., .055, Oldest - Newest);
        for (int32 Strip = 0; Strip < (bPitch ? 2 : 1); ++Strip)
        {
            int32 Next = 1;
            for (int32 I = 0; I <= Segments; ++I)
            {
                const double U = double(I) / Segments;
                const double Age = FMath::Lerp(Oldest, Newest, U);
                while (Next < Sweep.Num() - 1 && Sweep[Next].Age > Age) ++Next;
                const FSweepSample& A = Sweep[Next - 1];
                const FSweepSample& B = Sweep[Next];
                const FQuat Rotation = FQuat::Slerp(A.Rotation, B.Rotation,
                    FMath::Clamp((A.Age - Age) / (A.Age - B.Age), 0., 1.));
                const FVector Offset = Edge * (Radius + 6. + 24. * (1. - U)) + FVector::UpVector * Extent.Z
                    + Axis * (bPitch ? (Strip ? 1. : -1.) * Extent.Y * .91 : 0.);
                const FVector Span = bPitch ? Axis * 10. + Edge * 7. : Edge * 16. + Axis * 6.;
                Pair(Pose.GetLocation() + Rotation.RotateVector(Offset), Rotation.RotateVector(Span), Age, Alpha, 2.);
            }
        }
    }

    // One translucent batch per car. Collapse unused strips without changing the index buffer.
    while (AirVertices.Num() < Capacity) AirVertices.Add(Pose.GetLocation());
    AirStates.SetNumZeroed(Capacity);
    AirStyles.SetNumZeroed(Capacity);
    if (!AirPressure->GetNumSections())
    {
        TArray<int32> Indices;
        TArray<FVector2D> UV;
        for (int32 I = 0; I < Capacity; I += 2)
        {
            const double U = double(I % StripSize) / (2 * Segments);
            UV.Append({FVector2D(U, -1.), FVector2D(U, 1.)});
            if (I % StripSize != 0) Indices.Append({I-2,I-1,I, I,I-1,I+1});
        }
        AirPressure->CreateMeshSection(0, AirVertices, Indices, {}, UV, AirStates, AirStyles, {}, {}, {}, false);
    }
    else AirPressure->UpdateMeshSection(0, AirVertices, {}, {}, AirStates, AirStyles, {}, {}, {});
    AirPressure->SetVisibility(true);
}

#include "PaddleSunburst.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "PaddleCar.h"

namespace
{
    constexpr double Gap = 16.;
    constexpr double HalfSpacing = 17.5;
    constexpr double Radius = 13.;
    constexpr double CurlInterval = 1. / 108.;
    constexpr double SparkInterval = 1. / 62.;
    constexpr double CurlLife = .174;
    constexpr double SparkLife = .285;
    // Two heads plus at most 19 curls and 18 sparks per side.
    constexpr int32 Capacity = 80;
}

UPaddleSunburstComponent::UPaddleSunburstComponent(const FObjectInitializer& Initializer) : Super(Initializer)
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    SetAbsolute(true, true, true);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCollisionResponseToAllChannels(ECR_Ignore);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetVisibility(false);
}

UPaddleSunburstComponent* UPaddleSunburstComponent::Create(APaddleCar& Car)
{
    if (Car.GetNetMode() == NM_DedicatedServer) return nullptr;
    auto* Fire = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/PaddleLeague/Styles/Match/M_Sunburst.M_Sunburst"));
    if (!Fire) return nullptr;

    auto* Effect = NewObject<UPaddleSunburstComponent>(&Car);
    Car.AddInstanceComponent(Effect);
    Effect->SetupAttachment(Car.GetPresentationRoot());
    Effect->SetMaterial(0, Fire);
    Effect->RegisterComponent();
    return Effect;
}

void UPaddleSunburstComponent::Reset()
{
    SetVisibility(false);
    Last.Reset();
    Particles.Reset();
    Heat = Clock = SparkTime = CurlTime = 0;
    bFiring = bRequested = false;
}

void UPaddleSunburstComponent::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Dt, TickType, Tick);
    Update(*CastChecked<APaddleCar>(GetOwner()), Dt, bRequested);
}

void UPaddleSunburstComponent::Update(const APaddleCar& Car, double Dt, bool bHeld)
{
    Advance(Car.GetPresentationRoot()->GetComponentTransform(), Car.GetVelocity(), Car.GetVisualLayout().BodyBounds.RearX * Car.VisualScale,
        Car.IsDriving(), Dt, bHeld);
    if (Heat > 0 || !Particles.IsEmpty()) Draw(Car);
    else if (IsVisible()) SetVisibility(false);
}

void UPaddleSunburstComponent::Advance(const FTransform& Pose, const FVector& Velocity, double Rear,
    bool bGrounded, double Dt, bool bHeld)
{
    // Transport the pair around turns and over the vertical, ignoring spin about
    // the car's longitudinal axis. The chassis origin itself orbits the mass.
    const FVector Offset = APaddleCar::MassOffset();
    const FVector Forward = Pose.GetUnitAxis(EAxis::X);
    const FVector Axis = Pose.TransformPosition(Offset) + Forward * (Rear - Offset.X - Gap - Radius);
    if (Last && (Dt > .25 || FVector::DistSquared(Axis, Last->Centre) > FMath::Square(130. + 3000. * Dt)))
    {
        Particles.Reset();
        Last.Reset();
        Heat = 0;
        bFiring = false;
    }
    const FVector BodyRight = Pose.GetUnitAxis(EAxis::Y);
    FVector Right = BodyRight;
    if (Last)
    {
        const FQuat Swing = FQuat::FindBetweenNormals(Last->Forward, Forward);
        Right = FVector::VectorPlaneProject(Swing.RotateVector(Last->Right), Forward).GetSafeNormal();
        if (Right.IsNearlyZero()) Right = BodyRight;
        if (bGrounded)
        {
            const double Roll = FMath::Atan2(Forward.Dot(Right.Cross(BodyRight)), Right.Dot(BodyRight));
            Right = FQuat(Forward, Roll * (1. - FMath::Exp(-11. * Dt))).RotateVector(Right);
        }
    }
    const FVector Up = Forward.Cross(Right);
    const FFrame Now{Axis + Up * 6.5, Forward, Right};
    Clock = FMath::Fmod(Clock + Dt, 60.);
    for (FParticle& P : Particles) P.Age += Dt;
    Particles.RemoveAllSwap([](const FParticle& P) { return P.Age >= P.Lifetime; }, EAllowShrinking::No);

    if (bHeld)
    {
        Heat = FMath::Min(1., FMath::Max(.43, Heat) + Dt / .105);
        const FFrame& Previous = Last && bFiring ? Last.GetValue() : Now;
        // Interpolate across frames, including at 30 Hz. Give each parcel
        // the velocity at birth so the jet has a finite length at top speed.
        const auto Emit = [&](double& Timer, double Interval, bool bSpark)
        {
            Timer = bFiring ? Timer + Dt : Interval;
            while (Timer >= Interval)
            {
                Timer -= Interval;
                if (Timer >= (bSpark ? SparkLife : CurlLife) || Particles.Num() + 4 > Capacity) continue;
                const double T = Dt > 0 ? Timer / Dt : 0.;
                const FVector Centre = FMath::Lerp(Now.Centre, Previous.Centre, T);
                const FVector F = FMath::Lerp(Forward, Previous.Forward, T).GetSafeNormal();
                const FVector R = FMath::Lerp(Right, Previous.Right, T).GetSafeNormal();
                const FVector U = F.Cross(R);
                for (double Side : {-1., 1.})
                {
                    const double Seed = Random.FRand();
                    const FVector Out = Side * R;
                    const FVector Start = Centre + Out * HalfSpacing;
                    if (bSpark)
                    {
                        const FVector Drift = Out * Random.FRandRange(14, 135) + U * Random.FRandRange(-62, 115);
                        Particles.Add({Start - F * 15 + Out * 6, Velocity - F * Random.FRandRange(510, 895) + Drift,
                            FVector::ZeroVector, Timer, Random.FRandRange(.185, SparkLife), Seed, true});
                    }
                    else
                    {
                        const FVector Curl = Out * Random.FRandRange(3, 8) + U * Random.FRandRange(-3, 4);
                        Particles.Add({Start, Velocity - F * (697. + 16. * Seed), Curl, Timer, CurlLife, Seed, false});
                    }
                }
            }
        };
        Emit(CurlTime, CurlInterval, false);
        Emit(SparkTime, SparkInterval, true);
    }
    else Heat = FMath::Max(0., Heat - Dt / .070);
    Last = Now;
    bFiring = bHeld;
}

void UPaddleSunburstComponent::Draw(const APaddleCar& Car)
{
    const APlayerController* PC = Car.GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const auto& View = PC->PlayerCameraManager->GetCameraCacheView();
    const FRotationMatrix Axes(View.Rotation);
    const FVector Across = Axes.GetUnitAxis(EAxis::Y), Up = Axes.GetUnitAxis(EAxis::Z);
    struct FSprite
    {
        FVector Point;
        double Size, Angle, Age, Seed, Intensity, Kind;
    };
    TArray<FSprite, TInlineAllocator<Capacity>> Sprites;
    if (Heat > 0)
    {
        for (double Side : {-1., 1.})
        {
            const double Size = Radius * FMath::Sqrt(Heat);
            const FVector Head = Last->Centre + Last->Right * (Side * HalfSpacing) + Last->Forward * (Radius - Size);
            Sprites.Add({Head, Size, Side * Clock * UE_TWO_PI, 0., Side < 0 ? .22 : .84, Heat, 1.});
        }
    }
    for (const FParticle& P : Particles)
    {
        const double A = P.Age / P.Lifetime;
        const FVector Point = P.Start + P.Velocity * P.Age + P.Curl * A;
        if (P.bSpark)
        {
            Sprites.Add({Point, (.78 + 1.56 * P.Seed) * (1. - .68*A*A), P.Seed * 8. + A * 3., A, P.Seed, 1.-A*A, 2.});
        }
        else
        {
            const double Ignition = bFiring ? FMath::Sqrt(FMath::Max(Heat, FMath::Min(1., P.Age / .06))) : 1.;
            const double Size = Ignition * (11.4 + 1.5 * P.Seed + FMath::Sin(UE_PI * A)) * (1. - .44 * A * A);
            Sprites.Add({Point, Size, P.Seed * UE_TWO_PI + A * (P.Seed < .5 ? 2. : -2.), A, P.Seed, 1., 0.});
        }
    }
    Sprites.Sort([&](const FSprite& A, const FSprite& B)
    {
        return FVector::DistSquared(A.Point, View.Location) > FVector::DistSquared(B.Point, View.Location);
    });
    Positions.Reset(Capacity * 4);
    States.Reset(Capacity * 4);
    Styles.Reset(Capacity * 4);
    for (const FSprite& S : Sprites)
    {
        check(Positions.Num() < Capacity * 4);
        double Sin, Cos;
        FMath::SinCos(&Sin, &Cos, S.Angle);
        const FVector X = (Across * Cos + Up * Sin) * S.Size * 1.42;
        const FVector Y = (Up * Cos - Across * Sin) * S.Size * 1.42;
        Positions.Append({S.Point-X-Y, S.Point+X-Y, S.Point+X+Y, S.Point-X+Y});
        for (int32 I = 0; I < 4; ++I)
        {
            States.Emplace(S.Age, S.Seed);
            Styles.Emplace(S.Intensity, S.Kind);
        }
    }
    // Collapse unused slots at the jet, keeping bounds local and indices static.
    while (Positions.Num() < Capacity * 4) Positions.Add(Last->Centre);
    States.SetNumZeroed(Capacity * 4);
    Styles.SetNumZeroed(Capacity * 4);
    if (!GetNumSections())
    {
        TArray<int32> Indices;
        TArray<FVector2D> UV;
        for (int32 I = 0; I < Capacity * 4; I += 4)
        {
            Indices.Append({I,I+1,I+2, I,I+2,I+3});
            UV.Append({FVector2D(0,0), FVector2D(1,0), FVector2D(1,1), FVector2D(0,1)});
        }
        CreateMeshSection(0, Positions, Indices, {}, UV, States, Styles, {}, {}, {}, false);
    }
    else UpdateMeshSection(0, Positions, {}, {}, States, Styles, {}, {}, {});
    SetVisibility(true);
}

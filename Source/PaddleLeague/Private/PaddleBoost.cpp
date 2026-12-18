#include "PaddleBoost.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "PaddleCar.h"
#include "PaddlePlayerController.h"

using PaddleBoost::EKind;

TConstArrayView<PaddleBoost::FStyle> PaddleBoost::Styles()
{
    static const FStyle Effects[] = {
        {EKind::Sunburst, TEXT("Sunburst"), TEXT("Sunburst"), FColor(255,142,31), 5200},
        {EKind::Riptide, TEXT("Riptide"), TEXT("Riptide"), FColor(28,197,255), 3900},
        {EKind::StarNursery, TEXT("StarNursery"), TEXT("Star Nursery"), FColor(255,78,194), 3900},
        {EKind::Brushfire, TEXT("Brushfire"), TEXT("Brushfire"), FColor(255,62,18), 3100},
        {EKind::TwinWraiths, TEXT("TwinWraiths"), TEXT("Twin Wraiths"), FColor(35,255,140), 3400},
        {EKind::Stock, TEXT("Stock"), TEXT("Stock"), FColor(68,208,255), 2600}
    };
    return MakeArrayView(Effects);
}

int32 PaddleBoost::Startup(FName Saved, bool bKestrel)
{
    FString Override;
    if (FParse::Param(FCommandLine::Get(), TEXT("StockBoost"))) Saved = TEXT("Stock");
    else if (FParse::Value(FCommandLine::Get(), TEXT("BoostEffect="), Override)) Saved = FName(*Override);
    const auto Options = Styles();
    for (int32 I = 0; I < Options.Num(); ++I)
        if (Options[I].Id == Saved) return I;
    // Keep the old look for saves without a selection.
    return bKestrel ? 0 : Options.Num() - 1;
}

const PaddleBoost::FStyle& PaddleBoost::Equipped(const UWorld* World, bool bKestrel)
{
    const auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    return Styles()[Player ? Player->EquippedBoost() : Startup(NAME_None, bKestrel)];
}

double PaddleBoost::Rear(const FPaddleCarLayout& Layout)
{
    // Bodies with no explicit visual bounds use the nozzle or chassis edge.
    return Layout.BodyBounds.RearX < 0 ? Layout.BodyBounds.RearX * APaddleCar::VisualScale
        : FMath::Min(-APaddleCar::HalfLength, Layout.ExhaustX * APaddleCar::VisualScale);
}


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
    constexpr int32 Capacity = 84;
}

UPaddleBoostComponent::UPaddleBoostComponent(const FObjectInitializer& Initializer) : Super(Initializer)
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

UPaddleBoostComponent* UPaddleBoostComponent::Create(AActor& Owner, const PaddleBoost::FStyle& Style)
{
    if (Owner.GetNetMode() == NM_DedicatedServer || Style.Kind == EKind::Stock) return nullptr;
    const FString Name = TEXT("M_") + Style.Id.ToString();
    const FString Path = FString::Printf(TEXT("/Game/PaddleLeague/Styles/Match/%s.%s"), *Name, *Name);
    auto* Material = LoadObject<UMaterialInterface>(nullptr, *Path);
    if (!Material) return nullptr;
#if WITH_EDITOR
    // A cold editor may still be compiling the transparent material the
    // first time a tab opens. Do not start a preview with only the light.
    if (!Owner.IsA<APaddleCar>() && FApp::CanEverRender()) Material->EnsureIsComplete();
#endif

    auto* Jet = NewObject<UPaddleBoostComponent>(&Owner);
    Jet->Effect = Style.Kind;
    Owner.AddInstanceComponent(Jet);
    auto* Car = Cast<APaddleCar>(&Owner);
    Jet->SetupAttachment(Car ? Car->GetPresentationRoot() : Owner.GetRootComponent());
    Jet->SetMaterial(0, Material);
    Jet->RegisterComponent();
    Jet->SetComponentTickEnabled(Car != nullptr);
    return Jet;
}

void UPaddleBoostComponent::Preview(double Rear, bool bIsBike, double Dt, bool bHeld)
{
    // The parked mesh has design scale. The effect uses world centimetres.
    const AActor* Display = GetOwner();
    bBike = bIsBike;
    Advance(FTransform(Display->GetActorQuat(), Display->GetActorLocation()), FVector::ZeroVector,
        Rear, true, Dt, bHeld);
    if (Heat > 0 || !Particles.IsEmpty()) Draw();
    else SetVisibility(false);
}

void UPaddleBoostComponent::Reset()
{
    SetVisibility(false);
    Last.Reset();
    Particles.Reset();
    HeldTime = Heat = Clock = SparkTime = CurlTime = 0;
    bFiring = bRequested = false;
}

void UPaddleBoostComponent::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Dt, TickType, Tick);
    if (const auto* Car = Cast<APaddleCar>(GetOwner())) Update(*Car, Dt, bRequested);
}

void UPaddleBoostComponent::Update(const APaddleCar& Car, double Dt, bool bHeld)
{
    bBike = Car.IsBike();
    Advance(Car.GetPresentationRoot()->GetComponentTransform(), Car.GetVelocity(), PaddleBoost::Rear(Car.GetVisualLayout()),
        Car.IsDriving(), Dt, bHeld);
    if (Heat > 0 || !Particles.IsEmpty()) Draw();
    else if (IsVisible()) SetVisibility(false);
}

void UPaddleBoostComponent::Advance(const FTransform& Pose, const FVector& Velocity, double Rear,
    bool bGrounded, double Dt, bool bHeld)
{
    // Transport the pair around turns and over the vertical, ignoring spin about
    // the car's longitudinal axis. The chassis origin itself orbits the mass.
    FVector Offset = APaddleCar::MassOffset();
    if (bBike) Offset.Z -= APaddleCar::BikeRideHeight - APaddleCar::RideHeight;
    const FVector Forward = Pose.GetUnitAxis(EAxis::X);
    const FVector Axis = Pose.TransformPosition(Offset) + Forward * (Rear - Offset.X - Gap - Radius);
    if (Last && (Dt > .25 || FVector::DistSquared(Axis, Last->Centre) > FMath::Square(130. + 3000. * Dt)))
    {
        Particles.Reset();
        Last.Reset();
        HeldTime = Heat = 0;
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

    HeldTime = bHeld ? HeldTime + Dt : FMath::Max(0., HeldTime - Dt * 6.);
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
                if (Timer >= (bSpark ? SparkLife : CurlLife) || Particles.Num() + 6 > Capacity) continue;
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
                            FVector::ZeroVector, Timer, Random.FRandRange(.185, SparkLife), Seed, true, Side});
                    }
                    else
                    {
                        const FVector Curl = Out * Random.FRandRange(3, 8) + U * Random.FRandRange(-3, 4);
                        Particles.Add({Start, Velocity - F * (697. + 16. * Seed), Curl, Timer, CurlLife, Seed, false, Side});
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

void UPaddleBoostComponent::Draw()
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const auto& View = PC->PlayerCameraManager->GetCameraCacheView();
    const FRotationMatrix Axes(View.Rotation);
    const FVector Across = Axes.GetUnitAxis(EAxis::Y), Up = Axes.GetUnitAxis(EAxis::Z);
    struct FSprite
    {
        FVector Point;
        double Size, Angle, Age, Seed, Intensity, Kind;
        double Stretch = 1.;
        double Mirror = 1.;
    };
    TArray<FSprite, TInlineAllocator<Capacity>> Sprites;
    // Keep crests, bristles and manes aligned with the wake in screen space.
    const double DX = -Last->Forward.Dot(Across), DY = -Last->Forward.Dot(Up);
    const double Facing = FMath::Sqrt(DX*DX + DY*DY);
    const double Mirror = DX < 0 ? -1. : 1.;
    const double Tilt = FMath::Atan2(DY * Mirror, FMath::Max(.32, FMath::Abs(DX)));
    const bool bAligned = Effect == EKind::Brushfire || Effect == EKind::Riptide || Effect == EKind::TwinWraiths;
    const bool bStars = Effect == EKind::StarNursery;
    const bool bGhost = Effect == EKind::TwinWraiths;
    if (Heat > 0)
    {
        for (double Side : {-1., 1.})
        {
            const double Size = Radius * FMath::Sqrt(Heat);
            const FVector Head = Last->Centre + Last->Right * (Side * HalfSpacing) + Last->Forward * (Radius - Size);
            Sprites.Add({Head, Size, bAligned ? Tilt : Side * Clock * UE_TWO_PI, 0.,
                (Side < 0 ? .22 : .84) + (bAligned ? .06*FMath::Sin(Clock*12.) : 0.), Heat, 1., 1., Mirror});
        }
    }
    for (const FParticle& P : Particles)
    {
        const double A = P.Age / P.Lifetime;
        FVector Point = P.Start + P.Velocity * P.Age + P.Curl * A;
        if (bAligned && !P.bSpark)
        {
            const double Wave = FMath::Sin(16.*A - Clock*13. + P.Side);
            Point += Last->Forward.Cross(Last->Right) * (Wave * A * (bGhost ? 6. : 3.));
        }
        if (P.bSpark)
        {
            const double Size = (.78 + 1.56 * P.Seed) * (1. - .68*A*A);
            if (bStars && P.Seed < .67) continue;
            Sprites.Add({Point, Size * (bStars ? 3.9 : 1.), bStars ? .1*P.Seed : P.Seed * 8. + A * 3.,
                A, P.Seed, 1.-A*A, 2., Effect == EKind::Brushfire ? 1.9 : 1.});
        }
        else
        {
            const double Ignition = bFiring ? FMath::Sqrt(FMath::Max(Heat, FMath::Min(1., P.Age / .06))) : 1.;
            const double Size = Ignition * (11.4 + 1.5 * P.Seed + FMath::Sin(UE_PI * A)) * (1. - .44 * A * A);
            const double Angle = bAligned ? Tilt : P.Seed * UE_TWO_PI + A * (P.Seed < .5 ? 2. : -2.);
            const double Stretch = bAligned ? 1. + Facing * FMath::Min(1., A*5.) *
                (Effect == EKind::Riptide ? .46 : 1.1) : 1.;
            // Vary adjacent samples gradually so the strokes flow instead
            // of changing to a different pattern at every emission.
            const double Phase = bAligned ? .5 + .31*FMath::Sin(Clock*5. - A*3. + P.Side)
                + .10*P.Seed : P.Seed;
            Sprites.Add({Point, Size, Angle, A, Phase, 1., 0., Stretch, Mirror});
        }
    }
    Sprites.Sort([&](const FSprite& A, const FSprite& B)
    {
        return FVector::DistSquared(A.Point, View.Location) > FVector::DistSquared(B.Point, View.Location);
    });
    // Reveal the faces in sequence. Follow the actual drift of the smoke
    // mid-trail rather than attaching a rigid pair of heads to the bumper.
    if (bGhost && Heat > 0)
    {
        for (double Side : {-1., 1.})
        {
            const double Reveal = FMath::SmoothStep(.0, .24, HeldTime - (Side < 0 ? .19 : .29)) * Heat;
            if (Reveal <= 0.) continue;
            FVector Sum = FVector::ZeroVector;
            double Weight = 0;
            for (const FParticle& P : Particles)
            {
                if (P.bSpark || P.Side != Side) continue;
                const double A = P.Age / P.Lifetime;
                const double W = FMath::Max(0., 1. - FMath::Abs(A - .67 - Side*.045)*6.);
                Sum += (P.Start + P.Velocity * P.Age + P.Curl * A) * W;
                Weight += W;
            }
            if (Weight < .01) continue;
            const double Sign = FMath::Abs(DX) < .27 ? Side * FMath::Sign(Last->Right.Dot(Across)) : Mirror;
            Sprites.Add({Sum / Weight, 13., .29*FMath::Sin(Clock*7.+Side) + Tilt*.55,
                0., .5+.21*FMath::Sin(Clock*9.+Side), Reveal, 3., 1.22+.79*Facing, Sign});
        }
    }
    Positions.Reset(Capacity * 4);
    States.Reset(Capacity * 4);
    Styles.Reset(Capacity * 4);
    for (const FSprite& S : Sprites)
    {
        check(Positions.Num() < Capacity * 4);
        double Sin, Cos;
        FMath::SinCos(&Sin, &Cos, S.Angle);
        const FVector X = (Across * Cos + Up * Sin) * S.Size * 1.42 * S.Stretch * S.Mirror;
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

void PaddleBoost::SetStockPlume(UStaticMeshComponent& Plume, int32 Index, const FPaddleCarLayout& VisualLayout, double Strength)
{
    const bool bCore = Index % 2 == 1;
    const double Length = (bCore ? 1.32 : 1.85) * Strength;
    Plume.SetVisibility(Strength > 0.018);
    Plume.SetRelativeLocation(FVector(VisualLayout.ExhaustX - 50.0 * Length,
        (Index < 2 ? -1.0 : 1.0) * VisualLayout.ExhaustOffset, VisualLayout.ExhaustZ));
    const double Width = (bCore ? 0.095 : 0.124) * FMath::Sqrt(Strength);
    const double Height = VisualLayout.bKestrel ? Width * .48 : Width;
    Plume.SetRelativeScale3D(FVector(Height, VisualLayout.bKestrel ? Width * 1.5 : Width, FMath::Max(0.01, Length)));
}

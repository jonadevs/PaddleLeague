#include "PaddleHitFeel.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "PaddleBall.h"
#include "PaddleVisuals.h"
#include "ProceduralMeshComponent.h"

double PaddleHitFeel::Strength(double Change)
{
    return FMath::Clamp((Change - Softest) / (Hardest - Softest), 0., 1.);
}

double PaddleHitFeel::Reach(double S) { return FMath::Lerp(112., 330., FMath::Pow(FMath::Clamp(S, 0., 1.), .85)); }
double PaddleHitFeel::Life(double S) { return FMath::Lerp(.13, .5, FMath::Clamp(S, 0., 1.)); }
double PaddleHitFeel::Glow(double S) { return FMath::Lerp(.16, 1., FMath::Pow(FMath::Clamp(S, 0., 1.), .7)); }
double PaddleHitFeel::SeamFlash(double S) { return FMath::SmoothStep(.1, .9, S); }
double PaddleHitFeel::SeamLife(double S) { return FMath::Lerp(.12, .25, FMath::Clamp(S, 0., 1.)); }
double PaddleHitFeel::CrowdLevel(double S) { return FMath::Clamp((S - .55) / .45, 0., 1.); }

bool FPaddleHitGate::Accept(double Time, double Strength)
{
    if (Strength <= 0.) return false;
    const double Since = Time - Last;
    if (Last >= 0. && Since >= 0. && Since < Gap(Strength) && Strength < LastStrength + Louder) return false;
    Last = Time;
    LastStrength = Strength;
    return true;
}

void FPaddleHitLedger::Add(uint16 Sequence, double Strength, bool bOpen)
{
    Entries[Next] = {Sequence, float(Strength), true, bOpen};
    Next = (Next + 1) % UE_ARRAY_COUNT(Entries);
}

bool FPaddleHitLedger::Predict(uint16 Sequence, double Strength)
{
    for (const FEntry& Entry : Entries)
        if (Entry.bUsed && FMath::Abs(int32(int16(Sequence - Entry.Sequence))) <= Window
            && Strength < Entry.Strength + FPaddleHitGate::Louder) return false;
    Add(Sequence, Strength, true);
    ++Predicted;
    return true;
}

bool FPaddleHitLedger::Match(uint16 Sequence, int32 Within)
{
    FEntry* Nearest = nullptr;
    int32 Best = Within + 1;
    for (FEntry& Entry : Entries)
    {
        const int32 Distance = FMath::Abs(int32(int16(Sequence - Entry.Sequence)));
        if (!Entry.bUsed || !Entry.bOpen || Distance >= Best) continue;
        Best = Distance;
        Nearest = &Entry;
    }
    if (!Nearest) return false;
    Nearest->bOpen = false;
    ++Matched;
    return true;
}

bool FPaddleHitLedger::Confirm(uint16 Sequence, double Strength)
{
    if (Match(Sequence, Window)) return false;
    Add(Sequence, Strength, false);
    return true;
}

bool FPaddleHitLedger::ConfirmOther(uint16 Sequence)
{
    return !Match(Sequence, PinchWindow);
}

void FPaddleHitBursts::Build(AActor& Owner, UMaterialInterface* Material)
{
    if (!Material) return;
    // A bowl around the contact normal (X), one unit across. The material draws the ring and the rays on it.
    // UV0 runs around it and outwards. UV1 and UV2 carry the position on the mesh for the outline of the ball.
    constexpr int32 Rings = 5, Segments = 40;
    const auto Point = [](int32 Ring, int32 Segment)
    {
        const double R = FMath::Lerp(.06, 1., double(Ring) / Rings);
        const double Angle = UE_TWO_PI * Segment / Segments;
        return FVector(.72 * FMath::Pow(R, 1.5), R * FMath::Cos(Angle), R * FMath::Sin(Angle));
    };
    PaddleVisuals::FMesh Bowl;
    for (int32 Ring = 0; Ring < Rings; ++Ring)
        for (int32 Segment = 0; Segment < Segments; ++Segment)
        {
            const int32 Corners[4][2] = {{Ring, Segment}, {Ring + 1, Segment}, {Ring + 1, Segment + 1}, {Ring, Segment + 1}};
            const auto P = [&](int32 I) { return Point(Corners[I][0], Corners[I][1]); };
            Bowl.AddFace(P(0), P(1), P(2), P(3));
            for (int32 I = 0; I < 4; ++I)
            {
                const FVector V = P(I);
                Bowl.UV0.Emplace(double(Corners[I][1]) / Segments, FVector2D(V.Y, V.Z).Size());
                Bowl.UV1.Emplace(V.X, V.Y);
                Bowl.UV2.Emplace(V.Z, 0.);
            }
        }
    for (FBurst& Burst : Pool)
    {
        UProceduralMeshComponent* Mesh = PaddleVisuals::AddMesh(Owner, Bowl, Material, FLinearColor::White);
        Mesh->ComponentTags.Add(TEXT("HitBurst"));
        Mesh->SetAbsolute(true, true, true);
        Mesh->SetTranslucentSortPriority(-1);
        Burst.Mesh = Mesh;
        Burst.Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        Park(Burst);
    }
}

void FPaddleHitBursts::Park(FBurst& Burst)
{
    Burst.Age = -1.;
    Burst.Seat = INDEX_NONE;
    // Out of every view rather than hidden: changing visibility would rebuild the render proxy on each hit.
    if (auto* Mesh = Burst.Mesh.Get())
        Mesh->SetWorldTransform(FTransform(FQuat::Identity, FVector(0., 0., -60000.), FVector(1.)));
}

void FPaddleHitBursts::Show(const FPaddleHit& Hit)
{
    // A shot that follows a soft touch at once grows out of the same burst instead of drawing a second one.
    FBurst* Slot = nullptr;
    for (FBurst& Burst : Pool)
        if (Burst.Age >= 0. && Burst.Age < FPaddleHitGate::Gap(1.) && Burst.Seat == Hit.Seat) Slot = &Burst;
    for (FBurst& Burst : Pool)
        if (!Slot && Burst.Age < 0.) Slot = &Burst;
    if (!Slot)
    {
        Slot = &Pool[0];
        for (FBurst& Burst : Pool)
            if (Burst.Age > Slot->Age) Slot = &Burst;
    }
    Slot->Age = 0.;
    Slot->Strength = Hit.Strength();
    Slot->Seat = Hit.Seat;
    Slot->Point = Hit.Point;
    Slot->Frame = FRotationMatrix::MakeFromX(FVector(Hit.Normal)).ToQuat();
    if (auto* Material = Slot->Material.Get())
    {
        Material->SetVectorParameterValue(TEXT("Team"), Hit.bOrange ? FLinearColor(1.f, .3f, .05f) : FLinearColor(.06f, .42f, 1.f));
        Material->SetScalarParameterValue(TEXT("Strength"), Slot->Strength);
        Material->SetScalarParameterValue(TEXT("Glow"), PaddleHitFeel::Glow(Slot->Strength));
        // Differs from hit to hit, and is the same on every screen and in the replay.
        Material->SetScalarParameterValue(TEXT("Seed"), Hit.Serial % 61);
    }
}

void FPaddleHitBursts::Advance(double Seconds, const FVector& Ball)
{
    // The sparks keep part of the ball's motion, so a burst stays in front of the car that made it instead of
    // rushing past the camera. A teleport carries nothing along.
    FVector Carry = (Ball - LastBall) * .55;
    if (Carry.SizeSquared() > FMath::Square(150.)) Carry = FVector::ZeroVector;
    LastBall = Ball;
    for (FBurst& Burst : Pool)
    {
        if (Burst.Age < 0.) continue;
        // The first frame shows the burst from its start.
        const double Life = PaddleHitFeel::Life(Burst.Strength);
        if (Burst.Age >= Life)
        {
            Park(Burst);
            continue;
        }
        const double Scale = PaddleHitFeel::Reach(Burst.Strength);
        if (Burst.Age > 0.) Burst.Point += Carry;
        const FTransform Pose(Burst.Frame, Burst.Point, FVector(Scale));
        if (auto* Mesh = Burst.Mesh.Get()) Mesh->SetWorldTransform(Pose);
        if (auto* Material = Burst.Material.Get())
        {
            Material->SetScalarParameterValue(TEXT("Age"), Burst.Age / Life);
            const FVector Local = Pose.InverseTransformPosition(Ball);
            Material->SetVectorParameterValue(TEXT("Ball"), FLinearColor(Local.X, Local.Y, Local.Z));
            Material->SetScalarParameterValue(TEXT("BallRadius"), APaddleBall::Radius / Scale);
        }
        Burst.Age += FMath::Max(Seconds, 0.);
    }
}

void FPaddleHitBursts::Clear()
{
    for (FBurst& Burst : Pool)
        if (Burst.Age >= 0.) Park(Burst);
}

int32 FPaddleHitBursts::Active() const
{
    int32 Result = 0;
    for (const FBurst& Burst : Pool) Result += Burst.Age >= 0.;
    return Result;
}

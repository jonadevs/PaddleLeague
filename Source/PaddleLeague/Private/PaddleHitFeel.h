#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "PaddleHitFeel.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;

// How strong a car's hit on the ball looks, sounds and feels. Presentation only: nothing here reaches physics.
namespace PaddleHitFeel
{
    // Velocity change along the contact, cm/s. Below the first value a touch is only rolling or resting contact.
    constexpr double Softest = 200.;
    constexpr double Hardest = 3400.;

    // 0 for contact that shows nothing, then rising without a step to 1.
    double Strength(double Change);
    // Outer radius of the burst in cm, its lifetime in seconds and its brightness.
    double Reach(double Strength);
    double Life(double Strength);
    double Glow(double Strength);
    // The seams stay steady on dribble touches. Amplitude 0..1 and seconds.
    double SeamFlash(double Strength);
    double SeamLife(double Strength);
    // The crowd reacts to big hits only, 0..1.
    double CrowdLevel(double Strength);
    constexpr double CrowdGap = 2.5; // seconds between two reactions
}

// One firm contact between a car and the ball, decided by the host.
USTRUCT()
struct FPaddleHit
{
    GENERATED_BODY()

    // 0 is an empty slot.
    UPROPERTY()
    uint16 Serial = 0;
    UPROPERTY()
    uint8 Seat = 0;
    UPROPERTY()
    bool bOrange = false;
    UPROPERTY()
    uint8 Power = 0;
    UPROPERTY()
    uint32 Step = 0;
    UPROPERTY()
    FVector_NetQuantize Point = FVector::ZeroVector;
    // From the car towards the ball.
    UPROPERTY()
    FVector_NetQuantizeNormal Normal = FVector::UpVector;

    double Strength() const { return Power / 255.; }
    void SetStrength(double Strength) { Power = uint8(FMath::Clamp(FMath::RoundToInt(Strength * 255.), 1, 255)); }
};

// Limits how often one car's contacts show. Soft touches of a carry come rarely, and only a clearly harder hit
// may follow at once, so a shot out of a dribble is never swallowed by the touch before it.
struct FPaddleHitGate
{
    static constexpr double Louder = .25;
    static double Gap(double Strength) { return FMath::Lerp(.45, .12, FMath::Clamp(Strength, 0., 1.)); }
    bool Accept(double Time, double Strength);
    void Reset() { Last = -1.; }

private:
    double Last = -1.;
    double LastStrength = 0.;
};

// A guest shows its own hits at once, from prediction, and later hears about the same hits from the host. This
// pairs the two through the guest's input numbers, so each hit shows once: a corrected prediction that touches the
// ball again adds nothing, and a hit the prediction missed still shows when the host confirms it.
struct FPaddleHitLedger
{
    static constexpr int32 Window = 12;     // inputs at 60 a second
    static constexpr int32 PinchWindow = 5; // for another car's hit at the same moment
    // True when the hit should show now.
    bool Predict(uint16 Sequence, double Strength);
    bool Confirm(uint16 Sequence, double Strength);
    // Another car's hit. When two cars meet at the ball, the host names one of them while the guest has already
    // shown its own. That is one hit, so it uses up the guest's prediction.
    bool ConfirmOther(uint16 Sequence);
    // Predicted hits the host has not confirmed (yet).
    int32 Open() const { return Predicted - Matched; }
    int32 Predicted = 0, Matched = 0;

private:
    struct FEntry
    {
        uint16 Sequence = 0;
        float Strength = 0.f;
        bool bUsed = false, bOpen = false;
    };
    FEntry Entries[8];
    int32 Next = 0;
    void Add(uint16 Sequence, double Strength, bool bOpen);
    bool Match(uint16 Sequence, int32 Within);
};

// A fixed set of contact bursts. Showing one only moves an existing mesh and sets material values.
struct FPaddleHitBursts
{
    static constexpr int32 Count = 4;
    struct FBurst
    {
        TWeakObjectPtr<UProceduralMeshComponent> Mesh;
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        FVector Point = FVector::ZeroVector;
        FQuat Frame = FQuat::Identity;
        double Age = -1.; // seconds, negative while unused
        double Strength = 0.;
        int32 Seat = INDEX_NONE;
    };

    void Build(AActor& Owner, UMaterialInterface* Material);
    void Show(const FPaddleHit& Hit);
    // Moves time on and keeps each burst clear of the ball's outline as seen by the camera.
    void Advance(double Seconds, const FVector& Ball);
    void Clear();
    int32 Active() const;
    const FBurst& Get(int32 Index) const { return Pool[Index]; }

private:
    FBurst Pool[Count];
    FVector LastBall = FVector::ZeroVector;
    void Park(FBurst& Burst);
};

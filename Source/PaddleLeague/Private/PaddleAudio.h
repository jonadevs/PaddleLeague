#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "PaddleStyle.h"
#include "PaddleAudio.generated.h"

// How a sound at a distance reaches the listener. Fades gently, keeping about 40% at the far
// end of the pitch, and never pans fully, so a far shot still reaches both ears.
namespace PaddleSound
{
    inline float Fade(double Distance)
    {
        return .4f + .6f / (1.f + FMath::Square(float(Distance) / 3000.f));
    }
    // Side: -1 straight to the left of the camera, 1 straight to the right. Sounds near the
    // camera stay centred, as most of them are the player's own car.
    inline float Pan(double Distance, double Side)
    {
        return .55f * float(FMath::Clamp(Side, -1., 1.)) * FMath::SmoothStep(150.f, 900.f, float(Distance));
    }
}

// Shared by the game and audio threads. No actor references in the mixer.
struct FPaddleSoundInputs
{
    TAtomic<float> Master{1}, Engine{1}, Effects{1}, Ambience{1}, Crowd{1};
    void SetLevels(const TArray<int32>& Levels)
    {
        Master.Store(Levels[0] * .01f);
        Engine.Store(Levels[1] * .01f);
        Effects.Store(Levels[2] * .01f);
        Ambience.Store(Levels[3] * .01f);
        Crowd.Store(Levels[4] * .01f);
    }

    TAtomic<bool> OnFoot{false};
    TAtomic<float> Servo{0}, Clank{0}, Footstep{0}, Skate{0};
    TAtomic<float> Speed{0};
    TAtomic<float> Throttle{0};
    TAtomic<float> Boost{0};
    // A car hitting the ball: 0..1 by speed. Store StrikeFade and StrikePan first.
    TAtomic<float> Strike{0}, StrikeFade{1}, StrikePan{0};
    // The ball hitting the floor, a wall or the ceiling: 0..1, already faded with distance from the listener.
    TAtomic<float> Bounce{0}, BouncePan{0};
    // Where the last demolition was heard. Store before Demolition.
    TAtomic<float> DemolitionFade{1}, DemolitionPan{0};
    TAtomic<float> Jump{0};
    TAtomic<float> Dodge{0}, Landing{0}, Slide{0};
    TAtomic<bool> Out{false}, Pickup{false}, SmallPickup{false}, Demolition{false};
    TAtomic<bool> Menu{false}, Home{false}, Confirm{false};
    TAtomic<bool> Goal{false};
    TAtomic<float> CrowdLift{0};
    // A big hit on the ball: the spectators swell for a moment, 0..1.
    TAtomic<float> CrowdHit{0};
    TAtomic<EPaddleVisualStyle> Venue{EPaddleVisualStyle::Classic};
    // The nearest other cars, bots and online players alike, each a quiet engine and boost under the local car.
    // Fade 0 silences a slot. Store Fade and Pan before the one-shots, which carry their own strength.
    struct FOtherCar
    {
        TAtomic<float> Speed{0}, Throttle{0}, Boost{0}, Fade{0}, Pan{0};
        TAtomic<float> Jump{0}, Dodge{0}, Landing{0};
    };
    static constexpr int32 OtherCarCount = 3;
    FOtherCar Others[OtherCarCount];
    // Blocks the mixer has rendered, so tests can tell the output is still being pulled.
    TAtomic<uint64> Rendered{0};
};

UCLASS()
class UPaddleAudio : public USynthComponent
{
    GENERATED_BODY()

public:
    TSharedRef<FPaddleSoundInputs> Inputs = MakeShared<FPaddleSoundInputs>();

protected:
    bool Init(int32& SampleRate) override;
    ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;
};

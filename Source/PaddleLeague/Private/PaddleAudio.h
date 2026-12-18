#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "PaddleStyle.h"
#include "PaddleAudio.generated.h"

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
    TAtomic<float> Strike{0};
    // The ball hitting the floor, a wall or the ceiling: 0..1, already faded with distance from the listener.
    TAtomic<float> Bounce{0};
    TAtomic<float> Jump{0};
    TAtomic<float> Dodge{0}, Landing{0}, Slide{0};
    TAtomic<bool> Out{false}, Pickup{false}, SmallPickup{false}, Demolition{false};
    TAtomic<bool> Menu{false}, Home{false}, Confirm{false};
    TAtomic<bool> Goal{false};
    TAtomic<float> CrowdLift{0};
    TAtomic<EPaddleVisualStyle> Venue{EPaddleVisualStyle::Classic};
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

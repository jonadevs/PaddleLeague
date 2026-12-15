#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "PaddleAudio.generated.h"

// Shared by the game and audio threads. No actor references in the mixer.
struct FPaddleSoundInputs
{
    TAtomic<float> Speed{0};
    TAtomic<float> Throttle{0};
    TAtomic<float> Boost{0};
    TAtomic<float> Strike{0};
    // The ball hitting the floor, a wall or the ceiling: 0..1, already faded with distance from the listener.
    TAtomic<float> Bounce{0};
    TAtomic<float> Jump{0};
    TAtomic<bool> Menu{false};
    TAtomic<bool> Goal{false};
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

#include "PaddleAudio.h"

namespace
{
    class FCourtMixer final : public ISoundGenerator
    {
    public:
        FCourtMixer(TSharedRef<FPaddleSoundInputs> In, float Rate)
            : Inputs(In), Dt(1.0f / Rate) {}

        int32 GetNumChannels() const override { return 1; }

        int32 OnGenerateAudio(float* Output, int32 Count) override
        {
            const float Speed = Inputs->Speed.Load();
            const float Pedal = Inputs->Throttle.Load();
            const float Thrust = Inputs->Boost.Load();
            // Stagger the shift points to avoid hunting at a constant road speed.
            if (Gear < 2 && Speed > (Gear == 0 ? 0.32f : 0.59f)) ++Gear;
            if (Gear > 0 && Speed < (Gear == 1 ? 0.25f : 0.50f)) --Gear;
            const float RoadRpm = Speed * (Gear == 0 ? 2.15f : Gear == 1 ? 1.34f : 0.89f);
            const float Hit = Inputs->Strike.Exchange(0.0f);
            if (Hit > 0) { Strength = Hit; HitAge = 0; }
            if (Inputs->Goal.Exchange(false)) GoalAge = 0;
            for (int32 I = 0; I < Count; ++I)
            {
                Load += (Pedal - Load) * (Dt * (Pedal > Load ? 28 : 10));
                Rpm += (RoadRpm + 0.18f * Load - Rpm) * (Dt * 13);
                Boost += (Thrust - Boost) * (Dt * (Thrust > Boost ? 14 : 7));
                const float Noise = Random.FRand() * 2 - 1;
                Rumble += (Noise - Rumble) * (Dt * 700);
                Phase += Dt * (20 + 71 * Rpm + 4 * Rumble);
                if (Phase >= 1) Phase -= 1;
                const float P = Phase * UE_TWO_PI;
                // Two exhaust pulses per crank revolution, with stronger harmonics under load.
                const float Exhaust = 0.38f * FMath::Sin(P) + FMath::Sin(2 * P)
                    + 0.47f * FMath::Sin(4 * P + 0.35f) + 0.26f * FMath::Sin(3 * P)
                    + Load * (0.31f * FMath::Sin(6 * P) + 0.16f * FMath::Sin(8 * P + 0.9f));
                float Sample = (0.017f + 0.025f * Rpm + 0.052f * Load) * Exhaust;
                Sample += Load * Rumble * (0.12f + 0.08f * FMath::Sin(2 * P));

                // Round off the jet with two low-pass stages and a longer release.
                Air += (Noise - Air) * FMath::Min(1.0f, 6200 * Dt);
                Jet += (Air - Jet) * FMath::Min(1.0f, 3200 * Dt);
                Sample += Boost * (0.32f * Jet + 0.14f * Rumble + 0.019f * FMath::Sin(P));
                if (HitAge < 0.32f)
                {
                    // Sharp attack, then a short hollow thump with a falling pitch.
                    const float Tone = FMath::Sin(UE_TWO_PI * (91 * HitAge + 1.6f * (1 - FMath::Exp(-52 * HitAge))));
                    Sample += Strength * (0.43f * Tone * FMath::Exp(-21 * HitAge) + 0.16f * Noise * FMath::Exp(-130 * HitAge));
                    HitAge += Dt;
                }
                if (GoalAge < 1.2f)
                {
                    int32 Note = 0;
                    for (float Hz : {392.0f, 493.88f, 587.33f, 783.99f})
                    {
                        const float T = GoalAge - Note++ * 0.092f;
                        if (T > 0)
                        {
                            Sample += 0.15f * FMath::Min(T * 175, 1.0f) * FMath::Exp(-6 * T) * FMath::Sin(UE_TWO_PI * Hz * T);
                        }
                    }
                    GoalAge += Dt;
                }
                Output[I] = FMath::Clamp(Sample, -0.98f, 0.98f);
            }
            return Count;
        }

    private:
        TSharedRef<FPaddleSoundInputs> Inputs;
        const float Dt;
        FRandomStream Random{738};
        int32 Gear = 0;
        float Phase = 0, Rpm = 0, Load = 0, Boost = 0, Air = 0, Jet = 0, Rumble = 0;
        float HitAge = 1, Strength = 0, GoalAge = 2;
    };
}

bool UPaddleAudio::Init(int32& SampleRate)
{
    NumChannels = 1;
    return SampleRate > 0;
}

ISoundGeneratorPtr UPaddleAudio::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
    return MakeShared<FCourtMixer>(Inputs, Params.SampleRate);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Audio.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleAudioTest, "PaddleLeague.Practice.CourtAudio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleAudioTest::RunTest(const FString& Parameters)
{
    TSharedRef<FPaddleSoundInputs> Inputs = MakeShared<FPaddleSoundInputs>();
    FCourtMixer Mixer(Inputs, 48000);
    auto Measure = [&]()
    {
        float Buffer[2048];
        Mixer.OnGenerateAudio(Buffer, UE_ARRAY_COUNT(Buffer));
        float Sum = 0;
        for (const float Sample : Buffer) Sum += Sample * Sample;
        return FMath::Sqrt(Sum / UE_ARRAY_COUNT(Buffer));
    };
    auto AverageLevel = [&]()
    {
        float Total = 0;
        for (int32 I = 0; I < 8; ++I) Total += Measure();
        return Total / 8;
    };
    const float Idle = AverageLevel();
    Inputs->Speed.Store(1);
    for (int32 I = 0; I < 10; ++I) Measure();
    const float Coast = AverageLevel();
    Inputs->Throttle.Store(1);
    for (int32 I = 0; I < 10; ++I) Measure();
    const float Engine = AverageLevel();
    Inputs->Boost.Store(1);
    for (int32 I = 0; I < 5; ++I) Measure();
    const float Boost = AverageLevel();
    Inputs->Boost.Store(0);
    Inputs->Throttle.Store(0);
    Inputs->Speed.Store(0);
    for (int32 I = 0; I < 15; ++I) Measure();
    Inputs->Strike.Store(1);
    const float Strike = Measure();
    for (int32 I = 0; I < 10; ++I) Measure();
    Inputs->Goal.Store(true);
    const float Goal = Measure();
    AddInfo(FString::Printf(TEXT("Audio RMS idle %.3f drive %.3f boost %.3f strike %.3f goal %.3f"),
        Idle, Engine, Boost, Strike, Goal));
    TestTrue(TEXT("Throttle adds engine load at the same speed"), Idle > 0 && Coast > Idle && Engine > Coast * 1.6f);
    TestTrue(TEXT("Boost is audible over the motor"), Boost > Engine * 1.08f);
    TestTrue(TEXT("Strike and goal rise above idle"), Strike > Idle * 3 && Goal > Idle * 2);
    for (int32 I = 0; I < 30; ++I) Measure();
    TestTrue(TEXT("Transient sounds decay"), AverageLevel() < Idle * 1.2f);
    if (FParse::Param(FCommandLine::Get(), TEXT("MotorPreview")))
    {
        TArray<int16> Samples;
        for (int32 Frame = 0; Frame < 360; ++Frame)
        {
            Inputs->Throttle.Store(Frame >= 30 && Frame < 252 ? 1 : 0);
            Inputs->Boost.Store(Frame >= 150 && Frame < 222 ? 1 : 0);
            Inputs->Speed.Store(FMath::Clamp((Frame - 30) / 180.f, 0.f, 1.f)
                - FMath::Clamp((Frame - 252) / 90.f, 0.f, 1.f));
            float Block[800];
            Mixer.OnGenerateAudio(Block, UE_ARRAY_COUNT(Block));
            for (float S : Block) Samples.Add(static_cast<int16>(S * 32767));
        }
        TArray<uint8> Wave;
        SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16), 1, 48000);
        TestTrue(TEXT("Saved sound preview"), FFileHelper::SaveArrayToFile(Wave, *(FPaths::ProjectSavedDir() / TEXT("Motor.wav"))));
    }
    return true;
}
#endif

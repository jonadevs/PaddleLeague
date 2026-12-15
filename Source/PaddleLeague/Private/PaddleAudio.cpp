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
            if (Inputs->Menu.Load())
            {
                // A slow swell in the stands above a lower band of wind and the lamp hum.
                for (int32 I = 0; I < Count; ++I)
                {
                    MenuTime += Dt;
                    const float Noise = Random.FRand() * 2 - 1;
                    Rumble += (Noise - Rumble) * FMath::Min(1.f, 950 * Dt);
                    Air += (Noise - Air) * FMath::Min(1.f, 5800 * Dt);
                    Jet += (Air - Jet) * FMath::Min(1.f, 4300 * Dt);
                    const float Crowd = 0.042f + 0.013f * FMath::Sin(MenuTime * 0.74);
                    const float Wind = 0.066f + 0.019f * FMath::Sin(MenuTime * 1.24);
                    Output[I] = FMath::Min(1., MenuTime * 2.) * (Crowd * (Jet - Rumble)
                        + Wind * Rumble + 0.002f * FMath::Sin(MenuTime * 100. * UE_TWO_PI));
                }
                return Count;
            }
            const float Speed = Inputs->Speed.Load();
            const float Pedal = Inputs->Throttle.Load();
            const float Thrust = Inputs->Boost.Load();
            // Stagger the shift points to avoid hunting at a constant road speed.
            if (Gear < 2 && Speed > (Gear == 0 ? 0.32f : 0.59f)) ++Gear;
            if (Gear > 0 && Speed < (Gear == 1 ? 0.25f : 0.50f)) --Gear;
            const float RoadRpm = Speed * (Gear == 0 ? 2.15f : Gear == 1 ? 1.34f : 0.89f);
            const float Hit = Inputs->Strike.Exchange(0.0f);
            if (Hit > 0) { Strength = Hit; HitAge = 0; HitPhase = SubPhase = 0; }
            const float Hop = Inputs->Jump.Exchange(0.0f);
            if (Hop > 0) { JumpStrength = Hop; JumpAge = 0; JumpPhase = 0; }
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
                if (HitAge < 0.5f)
                {
                    // A rounded, rubbery thump: soft attack, a body tone that drops in pitch,
                    // a sub layer for weight and a filtered slap instead of a raw noise click.
                    const float Attack = FMath::Min(HitAge / 0.004f, 1.0f);
                    HitPhase += Dt * (64 + (80 + 70 * Strength) * FMath::Exp(-36 * HitAge));
                    SubPhase += Dt * 47;
                    HitPhase -= FMath::FloorToFloat(HitPhase);
                    SubPhase -= FMath::FloorToFloat(SubPhase);
                    const float Body = FMath::Sin(UE_TWO_PI * HitPhase);
                    const float Ring = FMath::Sin(2 * UE_TWO_PI * HitPhase + 0.6f);
                    const float Sub = FMath::Sin(UE_TWO_PI * SubPhase);
                    Slap += (Noise - Slap) * FMath::Min(1.0f, UE_TWO_PI * (700 + 1900 * Strength) * Dt);
                    const float Level = 0.62f * FMath::Pow(Strength, 0.8f);
                    Sample += Level * Attack * (0.50f * Body * FMath::Exp(-12 * HitAge)
                        + 0.13f * Ring * FMath::Exp(-22 * HitAge)
                        + 0.30f * Sub * FMath::Exp(-8 * HitAge)
                        + 0.55f * Slap * FMath::Exp(-48 * HitAge));
                    HitAge += Dt;
                }
                if (JumpAge < 0.35f)
                {
                    // Pneumatic pop: a low punch under a rising band of air.
                    const float Attack = FMath::Min(JumpAge / 0.006f, 1.0f);
                    const float Cutoff = 380 + 2300 * FMath::Min(JumpAge / 0.11f, 1.0f);
                    Whoosh += (Noise - Whoosh) * FMath::Min(1.0f, UE_TWO_PI * Cutoff * Dt);
                    WhooshLow += (Whoosh - WhooshLow) * FMath::Min(1.0f, UE_TWO_PI * Cutoff * 0.3f * Dt);
                    JumpPhase += Dt * (72 + 70 * FMath::Exp(-30 * JumpAge));
                    JumpPhase -= FMath::FloorToFloat(JumpPhase);
                    Sample += JumpStrength * Attack * (0.30f * FMath::Sin(UE_TWO_PI * JumpPhase) * FMath::Exp(-26 * JumpAge)
                        + 0.85f * (Whoosh - WhooshLow) * FMath::Exp(-13 * JumpAge));
                    JumpAge += Dt;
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
                // Soft clip so loud overlaps round off instead of cracking.
                const float X = FMath::Clamp(Sample, -3.0f, 3.0f);
                Output[I] = X * (27 + X * X) / (27 + 9 * X * X);
            }
            return Count;
        }

    private:
        TSharedRef<FPaddleSoundInputs> Inputs;
        const float Dt;
        double MenuTime = 0;
        FRandomStream Random{738};
        int32 Gear = 0;
        float Phase = 0, Rpm = 0, Load = 0, Boost = 0, Air = 0, Jet = 0, Rumble = 0;
        float HitAge = 1, Strength = 0, GoalAge = 2;
        float HitPhase = 0, SubPhase = 0, Slap = 0;
        float JumpAge = 1, JumpStrength = 0, JumpPhase = 0, Whoosh = 0, WhooshLow = 0;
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
    Inputs->Jump.Store(1);
    const float Jump = Measure();
    for (int32 I = 0; I < 10; ++I) Measure();
    Inputs->Goal.Store(true);
    const float Goal = Measure();
    AddInfo(FString::Printf(TEXT("Audio RMS idle %.3f drive %.3f boost %.3f strike %.3f jump %.3f goal %.3f"),
        Idle, Engine, Boost, Strike, Jump, Goal));
    TestTrue(TEXT("Throttle adds engine load at the same speed"), Idle > 0 && Coast > Idle && Engine > Coast * 1.6f);
    TestTrue(TEXT("Boost is audible over the motor"), Boost > Engine * 1.08f);
    TestTrue(TEXT("Strike, jump and goal rise above idle"), Strike > Idle * 3 && Jump > Idle * 2 && Goal > Idle * 2);
    for (int32 I = 0; I < 30; ++I) Measure();
    TestTrue(TEXT("Transient sounds decay"), AverageLevel() < Idle * 1.2f);
    Inputs->Menu.Store(true);
    const float FadeIn = AverageLevel();
    const float Crowd = AverageLevel();
    TestTrue(TEXT("Ambience fades in below the idle engine"), FadeIn > 0 && Crowd > FadeIn && Crowd < Idle);
    Inputs->Menu.Store(false);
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

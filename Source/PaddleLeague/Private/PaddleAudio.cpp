#include "PaddleAudio.h"

namespace
{
    // A small Schroeder room: four damped feedback delays in parallel, then two allpass stages to thicken the tail.
    // The delays are long enough for a large hall, and the tail falls by 60 dB in about 1.3 s.
    class FCourtRoom
    {
    public:
        explicit FCourtRoom(float Rate)
        {
            for (const float Ms : {50.1f, 56.3f, 61.7f, 68.9f}) Combs.Add({Lines(Rate, Ms)});
            for (const float Ms : {6.0f, 1.9f}) Allpasses.Add({Lines(Rate, Ms)});
        }

        float Process(float In)
        {
            float Out = 0;
            for (FDelay& Comb : Combs)
            {
                const float Delayed = Comb.Line[Comb.Pos];
                // Damp the highs on each pass, as soft surfaces and air do.
                Comb.Low = Delayed + (Comb.Low - Delayed) * 0.3f;
                Comb.Line[Comb.Pos] = In + Comb.Low * 0.74f;
                Comb.Pos = (Comb.Pos + 1) % Comb.Line.Num();
                Out += Delayed;
            }
            Out *= 0.25f;
            for (FDelay& Pass : Allpasses)
            {
                const float Delayed = Pass.Line[Pass.Pos];
                Pass.Line[Pass.Pos] = Out + Delayed * 0.6f;
                Pass.Pos = (Pass.Pos + 1) % Pass.Line.Num();
                Out = Delayed - Out;
            }
            return Out;
        }

    private:
        struct FDelay
        {
            TArray<float> Line;
            int32 Pos = 0;
            float Low = 0;
        };
        static TArray<float> Lines(float Rate, float Ms)
        {
            TArray<float> Line;
            Line.SetNumZeroed(FMath::Max(1, FMath::RoundToInt(Rate * Ms * 0.001f)));
            return Line;
        }
        TArray<FDelay> Combs;
        TArray<FDelay> Allpasses;
    };

    class FCourtMixer final : public ISoundGenerator
    {
    public:
        FCourtMixer(TSharedRef<FPaddleSoundInputs> In, float Rate)
            : Inputs(In), Dt(1.0f / Rate), Room(Rate) {}

        int32 GetNumChannels() const override { return 1; }

        int32 OnGenerateAudio(float* Output, int32 Count) override
        {
            // Ramp gain changes over a buffer to avoid clicks, including on mute.
            const float MasterTarget = Inputs->Master.Load();
            const float EngineTarget = Inputs->OnFoot.Load() ? 0.f : Inputs->Engine.Load();
            const float EffectsTarget = Inputs->Effects.Load();
            const float AmbientTarget = Inputs->Ambience.Load();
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
                    const float T = float(I + 1) / Count;
                    Output[I] = FMath::Lerp(Master, MasterTarget, T) * FMath::Lerp(Ambient, AmbientTarget, T)
                        * FMath::Min(1., MenuTime * 2.) * (Crowd * (Jet - Rumble)
                        + Wind * Rumble + 0.002f * FMath::Sin(MenuTime * 100. * UE_TWO_PI));
                }
                Master = MasterTarget;
                Ambient = AmbientTarget;
                return Count;
            }
            const float Servo = Inputs->Servo.Load();
            const float Lock = Inputs->Clank.Exchange(0.f);
            if (Lock > 0) { MetalAge = 0; MetalGain = Lock; }
            const float Speed = Inputs->Speed.Load();
            const float Pedal = Inputs->Throttle.Load();
            const float Thrust = Inputs->Boost.Load();
            // Stagger the shift points to avoid hunting at a constant road speed.
            if (Gear < 2 && Speed > (Gear == 0 ? 0.32f : 0.59f)) ++Gear;
            if (Gear > 0 && Speed < (Gear == 1 ? 0.25f : 0.50f)) --Gear;
            const float RoadRpm = Speed * (Gear == 0 ? 2.15f : Gear == 1 ? 1.34f : 0.89f);
            const float Hit = Inputs->Strike.Exchange(0.0f);
            if (Hit > 0)
            {
                // No two hits sound quite the same: up to 5% pitch and 2 dB level either way.
                Strength = Hit;
                HitAge = 0;
                HitPhase = SubPhase = 0;
                HitPitch = 1 + Random.FRandRange(-0.05f, 0.05f);
                HitGain = FMath::Pow(10.0f, Random.FRandRange(-2.0f, 2.0f) / 20);
            }
            const float Knock = Inputs->Bounce.Exchange(0.0f);
            if (Knock > 0)
            {
                BounceStrength = Knock;
                BounceAge = 0;
                BouncePhase = 0;
                BouncePitch = 1 + Random.FRandRange(-0.06f, 0.06f);
            }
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
                const float Mix = float(I + 1) / Count;
                const float FxGain = FMath::Lerp(Effects, EffectsTarget, Mix);
                const float Motor = Sample * FMath::Lerp(Engine, EngineTarget, Mix);
                Sample = Boost * (0.32f * Jet + 0.14f * Rumble + 0.019f * FMath::Sin(P));

                // Hits, bounces and the goal cut through: the motor dips under them and comes back over half a second.
                float Duck = 1;
                if (HitAge < 0.5f) Duck -= 0.4f * Strength * FMath::Exp(-7 * HitAge);
                if (GoalAge < 1.2f) Duck -= 0.35f * FMath::Exp(-2 * GoalAge);
                Duck = FMath::Lerp(1.f, FMath::Max(0.3f, Duck), FxGain);
                Sample *= Duck;
                // What the hall echoes: the impacts and the goal, not the motor.
                float Send = 0;
                if (Servo > 0)
                {
                    MotorPhase += Dt * (185 + 360 * Servo);
                    MotorPhase -= FMath::FloorToFloat(MotorPhase);
                    Sample += Servo * (.035f * FMath::Sin(UE_TWO_PI * MotorPhase) + .038f * Jet);
                }
                if (MetalAge < .22f)
                {
                    const float Clack = MetalGain * (.32f * FMath::Exp(-55 * MetalAge) * Noise
                        + .13f * FMath::Exp(-22 * MetalAge) * FMath::Sin(UE_TWO_PI * 128 * MetalAge)
                        + .048f * FMath::Exp(-18 * MetalAge) * FMath::Sin(UE_TWO_PI * 1240 * MetalAge));
                    Sample += Clack;
                    Send += Clack;
                    MetalAge += Dt;
                }
                if (HitAge < 0.5f)
                {
                    // A rounded, rubbery thump: soft attack, a body tone that drops in pitch,
                    // a sub layer for weight and a filtered slap instead of a raw noise click.
                    const float Attack = FMath::Min(HitAge / 0.004f, 1.0f);
                    HitPhase += Dt * HitPitch * (64 + (80 + 70 * Strength) * FMath::Exp(-36 * HitAge));
                    SubPhase += Dt * HitPitch * 47;
                    HitPhase -= FMath::FloorToFloat(HitPhase);
                    SubPhase -= FMath::FloorToFloat(SubPhase);
                    const float Body = FMath::Sin(UE_TWO_PI * HitPhase);
                    const float Ring = FMath::Sin(2 * UE_TWO_PI * HitPhase + 0.6f);
                    const float Sub = FMath::Sin(UE_TWO_PI * SubPhase);
                    Slap += (Noise - Slap) * FMath::Min(1.0f, UE_TWO_PI * HitPitch * (700 + 1900 * Strength) * Dt);
                    const float Level = 0.62f * HitGain * FMath::Pow(Strength, 0.8f);
                    float Thump = Level * Attack * (0.50f * Body * FMath::Exp(-12 * HitAge)
                        + 0.13f * Ring * FMath::Exp(-22 * HitAge)
                        + 0.30f * Sub * FMath::Exp(-8 * HitAge)
                        + 0.55f * Slap * FMath::Exp(-48 * HitAge));
                    // A hard hit adds a short bright crack over the thump: the high part of the noise, gone in 30 ms.
                    CrackLow += (Noise - CrackLow) * FMath::Min(1.0f, UE_TWO_PI * 2500 * Dt);
                    if (Strength > 0.55f)
                    {
                        Thump += HitGain * 0.5f * (Strength - 0.55f) / 0.45f * FMath::Min(HitAge / 0.0015f, 1.0f)
                            * (Noise - CrackLow) * FMath::Exp(-110 * HitAge);
                    }
                    Sample += Thump;
                    Send += Thump;
                    HitAge += Dt;
                }
                if (BounceAge < 0.4f)
                {
                    // The ball on the floor or a wall: lower and duller than a car hit, with no sub layer.
                    const float Attack = FMath::Min(BounceAge / 0.003f, 1.0f);
                    BouncePhase += Dt * BouncePitch * (52 + 60 * BounceStrength * FMath::Exp(-30 * BounceAge));
                    BouncePhase -= FMath::FloorToFloat(BouncePhase);
                    BounceSlap += (Noise - BounceSlap) * FMath::Min(1.0f, UE_TWO_PI * BouncePitch * (400 + 1200 * BounceStrength) * Dt);
                    const float Thud = 0.45f * FMath::Pow(BounceStrength, 0.8f) * Attack
                        * (0.55f * FMath::Sin(UE_TWO_PI * BouncePhase) * FMath::Exp(-14 * BounceAge)
                        + 0.45f * BounceSlap * FMath::Exp(-40 * BounceAge));
                    Sample += Thud;
                    Send += Thud;
                    BounceAge += Dt;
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
                            const float Tone = 0.15f * FMath::Min(T * 175, 1.0f) * FMath::Exp(-6 * T) * FMath::Sin(UE_TWO_PI * Hz * T);
                            Sample += Tone;
                            Send += Tone;
                        }
                    }
                    GoalAge += Dt;
                }
                Sample = Motor * Duck + FxGain * (Sample + 0.3f * Room.Process(Send));
                // Soft clip so loud overlaps round off instead of cracking.
                const float X = FMath::Clamp(Sample, -3.0f, 3.0f);
                Output[I] = FMath::Lerp(Master, MasterTarget, Mix) * X * (27 + X * X) / (27 + 9 * X * X);
            }
            Master = MasterTarget;
            Engine = EngineTarget;
            Effects = EffectsTarget;
            return Count;
        }

    private:
        float MetalAge = 1, MetalGain = 0, MotorPhase = 0;
        float Master = 1, Engine = 1, Effects = 1, Ambient = 1;
        TSharedRef<FPaddleSoundInputs> Inputs;
        const float Dt;
        double MenuTime = 0;
        FRandomStream Random{738};
        FCourtRoom Room;
        int32 Gear = 0;
        float Phase = 0, Rpm = 0, Load = 0, Boost = 0, Air = 0, Jet = 0, Rumble = 0;
        float HitAge = 1, Strength = 0, GoalAge = 2;
        float HitPhase = 0, SubPhase = 0, Slap = 0, CrackLow = 0, HitPitch = 1, HitGain = 1;
        float BounceAge = 1, BounceStrength = 0, BouncePhase = 0, BounceSlap = 0, BouncePitch = 1;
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
    for (int32 I = 0; I < 40; ++I) Measure();
    Inputs->Bounce.Store(0.6f);
    const float Bounce = Measure();
    for (int32 I = 0; I < 40; ++I) Measure();
    Inputs->Strike.Store(1);
    const float Again = Measure();
    AddInfo(FString::Printf(TEXT("Audio RMS idle %.3f drive %.3f boost %.3f strike %.3f again %.3f bounce %.3f jump %.3f goal %.3f"),
        Idle, Engine, Boost, Strike, Again, Bounce, Jump, Goal));
    TestTrue(TEXT("A bounce off the arena is audible"), Bounce > Idle * 2);
    TestTrue(TEXT("Two equal hits don't sound identical"), FMath::Abs(Again - Strike) > Strike * 0.01f);
    TestTrue(TEXT("Throttle adds engine load at the same speed"), Idle > 0 && Coast > Idle && Engine > Coast * 1.6f);
    TestTrue(TEXT("Boost is audible over the motor"), Boost > Engine * 1.08f);
    TestTrue(TEXT("Strike, jump and goal rise above idle"), Strike > Idle * 3 && Jump > Idle * 2 && Goal > Idle * 2);
    for (int32 I = 0; I < 30; ++I) Measure();
    TestTrue(TEXT("Transient sounds decay"), AverageLevel() < Idle * 1.2f);
    Inputs->Menu.Store(true);
    const float FadeIn = AverageLevel();
    const float Crowd = AverageLevel();
    TestTrue(TEXT("Ambience fades in below the idle engine"), FadeIn > 0 && Crowd > FadeIn && Crowd < Idle);
    Inputs->Ambience.Store(0);
    Measure();
    TestEqual(TEXT("Ambience mutes independently"), Measure(), 0.f);
    Inputs->Menu.Store(false);
    Inputs->Engine.Store(0);
    Inputs->Effects.Store(0);
    Inputs->Strike.Store(1);
    Measure();
    TestEqual(TEXT("Motor, effects and room tail mute"), Measure(), 0.f);
    Inputs->Effects.Store(1);
    Inputs->Goal.Store(true);
    TestTrue(TEXT("Effects work with motor muted"), Measure() > 0);
    Inputs->Master.Store(0);
    Measure();
    TestEqual(TEXT("Master mutes gameplay"), Measure(), 0.f);
    Inputs->SetLevels({100,100,100,100});
    Measure();
    if (FParse::Param(FCommandLine::Get(), TEXT("HitPreview")))
    {
        // Saved/Hits.wav: soft, medium and hard car hits, then soft and firm bounces, then a goal, over a slow cruise.
        TArray<int16> Samples;
        Inputs->Speed.Store(0.3f);
        Inputs->Throttle.Store(0.4f);
        for (int32 Frame = 0; Frame < 330; ++Frame)
        {
            if (Frame == 20) Inputs->Strike.Store(0.25f);
            if (Frame == 70) Inputs->Strike.Store(0.6f);
            if (Frame == 120) Inputs->Strike.Store(1.0f);
            if (Frame == 170) Inputs->Bounce.Store(0.3f);
            if (Frame == 205) Inputs->Bounce.Store(0.8f);
            if (Frame == 250) Inputs->Goal.Store(true);
            float Block[800];
            Mixer.OnGenerateAudio(Block, UE_ARRAY_COUNT(Block));
            for (float S : Block) Samples.Add(static_cast<int16>(S * 32767));
        }
        Inputs->Speed.Store(0);
        Inputs->Throttle.Store(0);
        TArray<uint8> Wave;
        SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16), 1, 48000);
        TestTrue(TEXT("Saved hit preview"), FFileHelper::SaveArrayToFile(Wave, *(FPaths::ProjectSavedDir() / TEXT("Hits.wav"))));
    }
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

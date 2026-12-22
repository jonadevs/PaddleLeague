#include "PaddleAudio.h"
#include "Audio.h"
#include "Misc/FileHelper.h"

namespace
{
    // Mono PCM stems. Decode once on the game thread before starting a synth.
    // The audio callback only reads immutable samples and uses fixed voice storage.
    struct FCourtClip
    {
        TArray<float> Samples;

        void Load(const TCHAR* Name)
        {
            const FString Path = FPaths::ProjectDir() / TEXT("Audio") / (FString(Name) + TEXT(".wav"));
            TArray<uint8> Bytes;
            FWaveModInfo Info;
            if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !Info.ReadWaveInfo(Bytes.GetData(), Bytes.Num())
                || *Info.pFormatTag != FWaveModInfo::WAVE_INFO_FORMAT_PCM || *Info.pChannels != 1
                || *Info.pBitsPerSample != 16 || *Info.pSamplesPerSec != 44100 || Info.SampleDataSize < 4)
            {
                UE_LOG(LogTemp, Error, TEXT("Missing or invalid court recording %s"), *Path);
                Samples.SetNumZeroed(2);
                return;
            }
            Samples.SetNumUninitialized(Info.SampleDataSize / 2);
            for (int32 I = 0; I < Samples.Num(); ++I)
            {
                int16 Sample;
                FMemory::Memcpy(&Sample, Info.SampleDataStart + 2 * I, sizeof(Sample));
                Samples[I] = Sample / 32768.f;
            }
        }

        float Read(double& Position, double Step) const
        {
            const int32 I = int32(Position);
            const float X = FMath::Lerp(Samples[I], Samples[I + 1 == Samples.Num() ? 0 : I + 1], float(Position - I));
            Position += Step;
            return X;
        }

        float Loop(double& Position, double Step) const
        {
            const float X = Read(Position, Step);
            if (Position >= Samples.Num()) Position = FMath::Fmod(Position, double(Samples.Num()));
            return X;
        }
    };

    struct FCourtSounds
    {
        FCourtClip Engine, Idle, Boost, Ignition, Slide, Arena, Wind, Cheer;
        FCourtClip Touch, Shot, Bounce, Jump, Dodge, Landing, Pickup, SmallPickup, Demolition, Goal, Confirm;

        FCourtSounds()
        {
            Engine.Load(TEXT("Engine"));
            Idle.Load(TEXT("Idle"));
            Boost.Load(TEXT("Boost"));
            Ignition.Load(TEXT("Ignition"));
            Slide.Load(TEXT("Slide"));
            Arena.Load(TEXT("Arena"));
            Wind.Load(TEXT("Wind"));
            Cheer.Load(TEXT("Cheer"));
            Touch.Load(TEXT("Touch"));
            Shot.Load(TEXT("Shot"));
            Bounce.Load(TEXT("Bounce"));
            Jump.Load(TEXT("Jump"));
            Dodge.Load(TEXT("Dodge"));
            Landing.Load(TEXT("Landing"));
            Pickup.Load(TEXT("Pickup"));
            // The recording opens with a quiet lead-in. Take a short cue
            // from the first chime and taper both ends to avoid a click.
            const int32 Start = FMath::Min(Pickup.Samples.Num()-2, 2646);
            const int32 Count = FMath::Min(Pickup.Samples.Num()-Start, 5292);
            SmallPickup.Samples.Append(Pickup.Samples.GetData()+Start, Count);
            for (int32 I = 0; I < Count; ++I)
            {
                const float T = float(I+1)/Count;
                SmallPickup.Samples[I] *= FMath::SmoothStep(0.f,.06f,T) * (1.f-FMath::SmoothStep(.5f,1.f,T));
            }
            Demolition.Load(TEXT("Demolition"));
            Goal.Load(TEXT("Goal"));
            Confirm.Load(TEXT("Confirm"));
        }
    };

    const FCourtSounds& CourtSounds()
    {
        static const FCourtSounds Bank;
        return Bank;
    }

    struct FVoice
    {
        const FCourtClip* Clip;
        double Position, Step;
        float Gain, Pan, Sweep;
    };

    class FCourtMixer final : public ISoundGenerator
    {
    public:
        FCourtMixer(TSharedRef<FPaddleSoundInputs> In, float Rate)
            : Inputs(In), Bank(CourtSounds()), Dt(1.f / Rate), Step(44100. / Rate)
        {
            // Start each other car at its own point in the loops.
            for (int32 I = 0; I < FPaddleSoundInputs::OtherCarCount; ++I)
            {
                OtherEngines[I].MotorPos = Bank.Engine.Samples.Num() * (.2 + .27 * I);
                OtherEngines[I].IdlePos = Bank.Idle.Samples.Num() * (.35 + .21 * I);
                OtherEngines[I].BoostPos = Bank.Boost.Samples.Num() * (.1 + .3 * I);
            }
        }

        int32 GetNumChannels() const override { return 2; }

        int32 OnGenerateAudio(float* Output, int32 Count) override
        {
            ++Inputs->Rendered;
            const bool bMenu = Inputs->Menu.Load();
            const float MasterTarget = Inputs->Master.Load();
            const float EngineTarget = Inputs->OnFoot.Load() ? 0.f : Inputs->Engine.Load();
            const float Servo = Inputs->Servo.Load();
            const float Lock = Inputs->Clank.Exchange(0.f);
            const float Foot = Inputs->Footstep.Exchange(0.f);
            if (Foot > 0) { FootAge = 0; FootGain = Foot; }
            const float SkateTarget = Inputs->Skate.Load();
            if (Lock > 0) { MetalAge = 0; MetalGain = Lock; }
            const float FxTarget = Inputs->Effects.Load();
            const float AmbientTarget = Inputs->Ambience.Load();
            const float CrowdTarget = Inputs->Crowd.Load() * (1.f + .72f * Inputs->CrowdLift.Load());
            const float Pedal = Inputs->Throttle.Load();
            const float Speed = Inputs->Speed.Load();
            const float Thrust = Inputs->Boost.Load();
            const float Slip = Inputs->Slide.Load();
            const float RoomTarget = bMenu ? (Inputs->Home.Load() ? .55f : 0.f) : .48f;
            const float MotorTarget = Inputs->Out.Load() ? 0.f : 1.f;
            const float OtherEngineLevel = Inputs->Engine.Load();
            if (bMenu)
            {
                if (Inputs->Confirm.Exchange(false)) Play(Bank.Confirm, .95f);
                // Remain available for pause-menu clicks without mixing a second crowd during play.
                if (RoomTarget == 0 && Room < .0001f && VoiceCount == 0)
                {
                    Room = 0;
                    Master = MasterTarget;
                    Effects = FxTarget;
                    Ambient = AmbientTarget;
                    Crowd = CrowdTarget;
                    FMemory::Memzero(Output, Count * sizeof(float));
                    return Count;
                }
            }
            else
            {
                Events(Thrust);
                OtherEvents();
                // Stagger shifts so the engine won't hunt at a constant road speed.
                if (Gear < 2 && Speed > (Gear == 0 ? .32f : .59f)) ++Gear;
                if (Gear > 0 && Speed < (Gear == 1 ? .25f : .5f)) --Gear;
            }
            const float RoadRpm = Speed * (Gear == 0 ? 2.15f : Gear == 1 ? 1.34f : .89f);
            for (int32 I = 0; I + 1 < Count; I += 2)
            {
                const float T = float(I + 2) / Count;
                const float Fx = FMath::Lerp(Effects, FxTarget, T);
                const float Gain = FMath::Lerp(Master, MasterTarget, T);
                const float Duck = 1 - Dip * Fx;
                Dip -= Dip * Dt * 6;
                Room += (RoomTarget - Room) * Dt * (RoomTarget > Room ? 3 : 16);
                const float Fans = FMath::Lerp(Crowd, CrowdTarget, T);
                const float Wind = FMath::Lerp(Ambient, AmbientTarget, T);
                float Bed = Room * (Fans * Bank.Arena.Loop(CrowdPos, Step) + Wind * Bank.Wind.Loop(WindPos, Step));
                float OtherLeft = 0, OtherRight = 0;
                if (!bMenu)
                {
                    Load += (Pedal - Load) * Dt * (Pedal > Load ? 28 : 10);
                    Rpm += (RoadRpm + .18f * Load - Rpm) * Dt * 13;
                    // The nozzle opens first. Give the spray a short tail so taps stay separate.
                    Boost += (Thrust - Boost) * Dt * (Thrust > Boost ? 29 : 28);
                    Slide += (Slip - Slide) * Dt * 15;
                    Running += (MotorTarget - Running) * Dt * 16;
                    const float Motor = Bank.Engine.Loop(MotorPos, Step * (.83 + .82 * Rpm))
                        * (.18f + .23f * Rpm + .52f * Load) + .57f * Bank.Idle.Loop(IdlePos, Step * (1 + .21 * Rpm));
                    Bed += MotorGain * Motor * Running * FMath::Lerp(Engine, EngineTarget, T);
                    Bed += Fx * (BoostGain * Boost * Bank.Boost.Loop(BoostPos, Step) + Slide * Bank.Slide.Loop(SlidePos, Step));
                    OtherCars(Fx, OtherEngineLevel, OtherLeft, OtherRight);
                }
                const float Cue = CueAge < 1.48f ? Fx * GoalCue() : 0.f;
                float Left = Bed * Duck + Cue + (SwellAge < SwellSeconds ? Fans * CrowdSwell() : 0.f), Right = Left;
                Left += Duck * OtherLeft;
                Right += Duck * OtherRight;
                Roll += (SkateTarget - Roll) * Dt * 26;
                if (!bMenu && (Servo > 0 || MetalAge < .22f || FootAge < .14f || Roll > .001f))
                {
                    const float Shift = Fx * ShiftSound(Servo);
                    Left += Shift;
                    Right += Shift;
                }
                for (int32 V = VoiceCount - 1; V >= 0; --V)
                {
                    FVoice& Voice = Voices[V];
                    const float Pan = Voice.Pan + Voice.Sweep * float(Voice.Position / Voice.Clip->Samples.Num());
                    const float Bus = Voice.Clip == &Bank.Cheer ? Fans : Fx;
                    const float S = Bus * Voice.Gain * Voice.Clip->Read(Voice.Position, Voice.Step);
                    Left += S * (1 - Pan);
                    Right += S * (1 + Pan);
                    if (Voice.Position >= Voice.Clip->Samples.Num()) Voices[V] = Voices[--VoiceCount];
                }
                Output[I] = Gain * Limit(Left);
                Output[I + 1] = Gain * Limit(Right);
            }
            Master = MasterTarget;
            Engine = EngineTarget;
            Effects = FxTarget;
            Ambient = AmbientTarget;
            Crowd = CrowdTarget;
            return Count;
        }
    private:
        // Leave the user sliders at unity. Lower both stages of boost together.
        static constexpr float MotorGain = .79f; // -2 dB
        static constexpr float BoostGain = .75f; // -2.5 dB

        // Other cars share the engine and boost recordings, quieter than the local car and slightly detuned so the
        // same loop never phases against it.
        struct FOtherEngine
        {
            float Speed = 0, Pedal = 0, Thrust = 0, FadeTarget = 0, PanTarget = 0;
            float Rpm = 0, Load = 0, Boost = 0, Level = 0, Pan = 0;
            int32 Gear = 0;
            bool bBoosting = false;
            double MotorPos = 0, IdlePos = 0, BoostPos = 0;
        };
        static constexpr float OtherGain = .42f; // -7.5 dB under the local car at the same distance
        static constexpr float OtherDetune[FPaddleSoundInputs::OtherCarCount] = {.96f, 1.04f, 1.01f};

        void OtherEvents()
        {
            for (int32 I = 0; I < FPaddleSoundInputs::OtherCarCount; ++I)
            {
                FPaddleSoundInputs::FOtherCar& In = Inputs->Others[I];
                FOtherEngine& E = OtherEngines[I];
                E.Speed = In.Speed.Load();
                E.Pedal = In.Throttle.Load();
                E.Thrust = In.Boost.Load();
                E.FadeTarget = In.Fade.Load();
                E.PanTarget = In.Pan.Load();
                const float Gain = OtherGain * E.FadeTarget, Pitch = OtherDetune[I];
                if (E.Thrust > 0 && !E.bBoosting)
                    Play(Bank.Ignition, Gain * BoostGain * (.88f - .42f * E.Boost), Pitch * Random.FRandRange(.965f, 1.035f), E.PanTarget);
                E.bBoosting = E.Thrust > 0;
                Play(Bank.Jump, Gain * In.Jump.Exchange(0), Pitch, E.PanTarget);
                Play(Bank.Dodge, Gain * .88f * FMath::Abs(In.Dodge.Exchange(0)), Pitch, E.PanTarget);
                Play(Bank.Landing, Gain * In.Landing.Exchange(0), Pitch, E.PanTarget);
                if (E.Gear < 2 && E.Speed > (E.Gear == 0 ? .32f : .59f)) ++E.Gear;
                if (E.Gear > 0 && E.Speed < (E.Gear == 1 ? .25f : .5f)) --E.Gear;
            }
        }

        void OtherCars(float Fx, float EngineLevel, float& Left, float& Right)
        {
            for (int32 I = 0; I < FPaddleSoundInputs::OtherCarCount; ++I)
            {
                FOtherEngine& E = OtherEngines[I];
                if (E.FadeTarget <= 0 && E.Level < .0001f)
                {
                    E.Level = 0;
                    continue;
                }
                E.Level += (E.FadeTarget - E.Level) * Dt * 8;
                E.Pan += (E.PanTarget - E.Pan) * Dt * 8;
                E.Load += (E.Pedal - E.Load) * Dt * (E.Pedal > E.Load ? 28 : 10);
                const float RoadRpm = E.Speed * (E.Gear == 0 ? 2.15f : E.Gear == 1 ? 1.34f : .89f);
                E.Rpm += (RoadRpm + .18f * E.Load - E.Rpm) * Dt * 13;
                E.Boost += (E.Thrust - E.Boost) * Dt * (E.Thrust > E.Boost ? 29 : 28);
                const double Pitch = Step * OtherDetune[I];
                const float Motor = Bank.Engine.Loop(E.MotorPos, Pitch * (.83 + .82 * E.Rpm)) * (.18f + .23f * E.Rpm + .52f * E.Load)
                    + .57f * Bank.Idle.Loop(E.IdlePos, Pitch * (1 + .21 * E.Rpm));
                float S = MotorGain * Motor * EngineLevel;
                if (E.Boost > .0001f) S += Fx * BoostGain * E.Boost * Bank.Boost.Loop(E.BoostPos, Step);
                S *= OtherGain * E.Level;
                Left += S * (1 - E.Pan);
                Right += S * (1 + E.Pan);
            }
        }

        // SHIFT-01 keeps its servo and metal catches on the effects slider while on foot.
        float ShiftSound(float Servo)
        {
            const float Noise = ShiftNoise.FRand() * 2 - 1;
            float Sample = 0;
            if (Servo > 0)
            {
                MotorPhase += Dt * (185 + 360 * Servo);
                MotorPhase -= FMath::FloorToFloat(MotorPhase);
                Air += (Noise - Air) * FMath::Min(1.f, 6200 * Dt);
                Jet += (Air - Jet) * FMath::Min(1.f, 3200 * Dt);
                Sample += Servo * (.035f * FMath::Sin(UE_TWO_PI * MotorPhase) + .038f * Jet);
            }
            // A short, damped sole impact instead of firing the folding latch
            // on every stride. Filtered tread noise takes over on the wheels.
            Tread += (Noise - Tread) * FMath::Min(1.f, (4000 + 3000 * Roll) * Dt);
            Sample += .045f * Roll * Tread;
            if (FootAge < .14f)
            {
                const float Envelope = FMath::Min(1.f, FootAge * 500) * FMath::Exp(-38 * FootAge);
                Sample += FootGain * Envelope * (.076f * FMath::Sin(UE_TWO_PI * 108 * FootAge) + .09f * Tread);
                FootAge += Dt;
            }
            if (MetalAge < .22f)
            {
                Sample += MetalGain * (.32f * FMath::Exp(-55 * MetalAge) * Noise
                    + .13f * FMath::Exp(-22 * MetalAge) * FMath::Sin(UE_TWO_PI * 128 * MetalAge)
                    + .048f * FMath::Exp(-18 * MetalAge) * FMath::Sin(UE_TWO_PI * 1240 * MetalAge));
                MetalAge += Dt;
            }
            return Sample;
        }

        static float Limit(float X)
        {
            X = FMath::Clamp(X, -3.f, 3.f);
            return X * (27 + X * X) / (27 + 9 * X * X);
        }

        void Play(const FCourtClip& Clip, float Gain, float Pitch = 1, float Pan = 0, float Sweep = 0)
        {
            if (Gain > 0 && VoiceCount < UE_ARRAY_COUNT(Voices))
                Voices[VoiceCount++] = {&Clip, 0, Step * Pitch, Gain, Pan, Sweep};
        }

        void Events(float Thrust)
        {
            // Even a quick re-press gets a puff, softened by any remaining pressure.
            if (Thrust > 0 && !bBoosting)
            {
                const float Opening = .88f - .42f * Boost;
                Play(Bank.Ignition, Opening * BoostGain, Random.FRandRange(.965f, 1.035f));
            }
            bBoosting = Thrust > 0;
            const float Hit = Inputs->Strike.Exchange(0);
            if (Hit > 0)
            {
                const float Power = FMath::SmoothStep(.25f, .8f, Hit);
                const float Pitch = Random.FRandRange(.95f, 1.05f);
                const float Fade = Inputs->StrikeFade.Load(), Pan = Inputs->StrikePan.Load();
                const float Gain = (.58f + .46f * Hit) * Random.FRandRange(.93f, 1.07f) * Fade;
                Play(Bank.Touch, Gain * (1 - Power), Pitch, Pan);
                Play(Bank.Shot, Gain * Power, Pitch, Pan);
                Dip = FMath::Max(Dip, .56f * Hit * Fade * Fade);
            }
            const float Bounce = Inputs->Bounce.Exchange(0);
            if (Bounce > 0)
            {
                Play(Bank.Bounce, .73f * FMath::Sqrt(Bounce), Random.FRandRange(.93f, 1.07f), Inputs->BouncePan.Load());
                Dip = FMath::Max(Dip, .22f * Bounce);
            }
            Play(Bank.Jump, Inputs->Jump.Exchange(0));
            const float Dodge = Inputs->Dodge.Exchange(0);
            if (Dodge != 0) Play(Bank.Dodge, .88f, 1, -.46f * Dodge, .92f * Dodge);
            Play(Bank.Landing, Inputs->Landing.Exchange(0));
            if (Inputs->SmallPickup.Exchange(false)) Play(Bank.SmallPickup, .28f);
            if (Inputs->Pickup.Exchange(false)) Play(Bank.Pickup, .9f);
            if (Inputs->Demolition.Exchange(false))
            {
                const float Fade = Inputs->DemolitionFade.Load();
                Play(Bank.Demolition, .91f * Fade, 1, Inputs->DemolitionPan.Load());
                Dip = FMath::Max(Dip, .5f * Fade * Fade);
            }
            const float Swell = Inputs->CrowdHit.Exchange(0);
            if (Swell > 0)
            {
                SwellAge = SwellFade = 0;
                SwellGain = .2f + .34f * FMath::Min(Swell, 1.f);
                // Begin where the recorded cheer is already up, at a different spot each time.
                SwellPos = Bank.Cheer.Samples.Num() * Random.FRandRange(.18f, .3f);
            }
            if (Inputs->Goal.Exchange(false))
            {
                Play(Bank.Goal, .95f);
                CueVenue = Inputs->Venue.Load();
                CuePhase = 0.;
                CueNoise.Reset();
                Surf = Hiss = 0.f;
                CueAge = PaddleStyle::HasGoalShow(CueVenue) ? 0.f : 2.f;
                Play(Bank.Cheer, .95f);
                Dip = .65f;
                // The goal's own cheer takes over.
                SwellFade = 24.f;
            }
        }

        // Short, independently enveloped notes keep repeated goals deterministic.
        float SceneryCue(double T)
        {
            using E = EPaddleVisualStyle;
            const auto Strike = [T](double Delay,double Hz,double Decay,double Partial)
            {
                const double Age = T-Delay;
                if (Age<=0.) return 0.;
                const double P = UE_TWO_PI*Hz*Age;
                return FMath::SmoothStep(0.,.006,Age)*FMath::Exp(-Decay*Age)*
                    (FMath::Sin(P)+.35*FMath::Sin(Partial*P)+.13*FMath::Sin(3.01*P));
            };
            const auto Whistle = [T](double Start,double Length,double Pitch,double Bend)
            {
                const double A = (T-Start)/Length;
                if (A<=0. || A>=1.) return 0.;
                const double P = UE_TWO_PI*Length*A*(Pitch+Bend*A*.5)+.46*FMath::Sin(A*21.);
                return FMath::SmoothStep(0.,.19,A)*(1.-FMath::SmoothStep(.52,1.,A))*
                    (FMath::Sin(P)+.21*FMath::Sin(2.*P));
            };
            double Out = 0.;
            switch (CueVenue)
            {
            case E::Classic: // two arcade chirps followed by a bass octave
                Out = .11*(Strike(0.,440.,9.,2.)+Strike(.11,660.,8.,2.)+Strike(.22,880.,6.,2.))
                    +.14*Strike(.22,220.,4.,2.);
                break;
            case E::Stadium: // paired brass calls
                for (double Start : {0.,.24})
                {
                    const double Length = Start==0. ? .21 : .79;
                    Out += .093*Whistle(Start,Length,Start==0. ? 293.66 : 392.,3.)
                        +.082*Whistle(Start,Length,Start==0. ? 440. : 587.33,4.);
                }
                break;
            case E::AlpineDusk: // inharmonic bell and a quieter echo
                Out = .14*Strike(.02,523.25,3.8,2.69)+.104*Strike(.24,784.,3.4,2.67)
                    +.044*Strike(.61,523.25,5.,2.69);
                break;
            case E::Cove:
                Out = .091*Whistle(.06,.48,1080.,-581.)+.064*Whistle(.48,.41,1260.,-550.)
                    +.042*Whistle(.68,.4,866.,-405.);
                break;
            case E::PocketLeague:
                Out = .135*Strike(.02,282.,29.,3.5)+.078*Whistle(.1,.77,645.,-14.)
                    +.071*Whistle(.1,.74,805.,-17.)+.05*Whistle(.14,.66,960.,-22.);
                break;
            case E::NightMail:
                Out = .12*Strike(.08,784.,9.,2.)+.105*Strike(.22,1046.5,7.,2.)
                    +.24*Strike(.87,92.,17.,1.77)+.12*Strike(.96,143.,24.,2.7);
                break;
            case E::PaperValley:
            case E::Glasshouse:
            {
                const bool Paper = CueVenue==E::PaperValley;
                Hiss += .21f*(CueNoise.FRand()*2.f-1.f-Hiss);
                for (int I=0; I<4; ++I)
                {
                    const double Age = T-I*.115;
                    if (Age<=0.) break;
                    Out += .064*Strike(I*.115,(Paper ? 261.63 : 659.25)*FMath::Pow(2.,I*.25),
                        Paper ? 17. : 6.,Paper ? 2.85 : 2.02);
                    Out += Hiss*(Paper ? .2 : .082)*FMath::SmoothStep(0.,.043,Age)*FMath::Exp(-(Paper ? 12. : 4.)*Age);
                }
                break;
            }
            default: break;
            }
            return float(Out*(1.-FMath::SmoothStep(1.05,1.35,T)));
        }

        // The cheer recording again, cut to a short rise and fall by its own envelope.
        float CrowdSwell()
        {
            SwellAge += Dt;
            SwellGain -= SwellGain * Dt * SwellFade;
            const float Rise = FMath::SmoothStep(0.f, .16f, SwellAge);
            const float Fall = 1.f - FMath::SmoothStep(.3f, SwellSeconds, SwellAge);
            return SwellGain * Rise * Fall * Bank.Cheer.Loop(SwellPos, Step);
        }

        // Leave the initial goal impact clear. All venue voices decay before kickoff.
        float GoalCue()
        {
            CueAge += Dt;
            const double T = CueAge - .105;
            if (T <= 0.) return 0.f;
            if (CueVenue == EPaddleVisualStyle::BlueHour)
            {
                // A slow rising moan, bending down with a soft second formant.
                const double Swell = FMath::SmoothStep(0.,.36,T)*(1.-FMath::SmoothStep(.73,1.35,T));
                const double Pitch = 159. + 126.*FMath::SmoothStep(.02,.53,T)
                    - 148.*FMath::SmoothStep(.52,1.32,T) + 3.2*FMath::Sin(29.*T);
                CuePhase += UE_TWO_PI*Pitch*Dt;
                return float(.17*Swell*(FMath::Sin(CuePhase) + .42*FMath::Sin(2.*CuePhase+.7*FMath::Sin(9.*T))
                    + .15*FMath::Sin(3.*CuePhase)));
            }
            if (CueVenue == EPaddleVisualStyle::Totality)
            {
                // A rising harmonic sweep opens into a sustained fifth.
                const double Lift = FMath::SmoothStep(.0,.48,T);
                CuePhase += UE_TWO_PI*(104.+61.*Lift)*Dt;
                const double Ring = FMath::Sin(CuePhase)+.58*FMath::Sin(CuePhase*1.5)
                    +.34*FMath::Sin(3.*CuePhase+.74*FMath::Sin(8.*T));
                return float(.12*FMath::SmoothStep(0.,.16,T)*(1.-FMath::SmoothStep(.48,1.34,T))*Ring);
            }
            if (CueVenue == EPaddleVisualStyle::Breakwater || CueVenue == EPaddleVisualStyle::Kiln)
            {
                // Independent noise keeps the goal from changing later hit variations.
                const float Noise = CueNoise.FRand()*2.f-1.f;
                Hiss += (Noise-Hiss)*FMath::Min(1.f,14200.f*Dt);
                Surf += (Hiss-Surf)*FMath::Min(1.f,1650.f*Dt);
                if (CueVenue == EPaddleVisualStyle::Breakwater)
                {
                    const double Crash = FMath::SmoothStep(.0,.39,T)*(1.-FMath::SmoothStep(.52,1.32,T));
                    const double Mist = FMath::SmoothStep(.25,.55,T)*(1.-FMath::SmoothStep(.58,1.35,T));
                    return float(.76*Surf*Crash+.22*(Hiss-Surf)*Mist);
                }
                double Roar = 0.;
                for (int32 I=0; I<3; ++I)
                {
                    const double Age = T-.245*I;
                    if (Age<=0.) break;
                    const double Flame = FMath::SmoothStep(0.,.037,Age)*FMath::Exp(-6.5*Age);
                    Roar += Flame*(.83*Surf+.14*Hiss+.09*FMath::Sin(UE_TWO_PI*(106.+I*19.)*Age));
                }
                return float(Roar*(1.-FMath::SmoothStep(.95,1.33,T)));
            }
            if (CueVenue != EPaddleVisualStyle::Soundcheck) return SceneryCue(T);
            // A picked major-sixth arpeggio with overlapping, damped strings.
            constexpr double Notes[] = {220.,329.63,369.99,554.37};
            double Out = 0.;
            for (int32 I=0; I<4; ++I)
            {
                const double Age = T - .18*I;
                if (Age <= 0.) break;
                const double Phase = UE_TWO_PI*Notes[I]*Age;
                Out += FMath::SmoothStep(0.,.008,Age)*FMath::Exp(-5.*Age)
                    *(FMath::Sin(Phase) + .33*FMath::Sin(2.003*Phase) + .12*FMath::Sin(3.008*Phase));
            }
            return float(.145*Out*(1.-FMath::SmoothStep(1.,1.35,T)));
        }

        EPaddleVisualStyle CueVenue = EPaddleVisualStyle::Classic;
        float CueAge = 2.f;
        static constexpr float SwellSeconds = 1.25f;
        float SwellAge = SwellSeconds, SwellGain = 0.f, SwellFade = 0.f;
        double SwellPos = 0.;
        double CuePhase = 0.;
        FRandomStream CueNoise{652};
        float Surf = 0.f, Hiss = 0.f;
        TSharedRef<FPaddleSoundInputs> Inputs;
        const FCourtSounds& Bank;
        const float Dt;
        const double Step;
        FRandomStream Random{738}, ShiftNoise{104};
        float FootAge = 1, FootGain = 0, Roll = 0, Tread = 0;
        float MetalAge = 1, MetalGain = 0, MotorPhase = 0, Air = 0, Jet = 0;
        FVoice Voices[24];
        FOtherEngine OtherEngines[FPaddleSoundInputs::OtherCarCount];
        int32 VoiceCount = 0, Gear = 0;
        bool bBoosting = false;
        double MotorPos = 0, IdlePos = 0, BoostPos = 0, SlidePos = 0, CrowdPos = 0, WindPos = 0;
        float Master = 0, Engine = 0, Effects = 0, Ambient = 0, Crowd = 0;
        float Rpm = 0, Load = 0, Boost = 0, Slide = 0, Running = 1, Room = 0, Dip = 0;
    };
}

bool UPaddleAudio::Init(int32& SampleRate)
{
    CourtSounds();
    NumChannels = 2;
    return SampleRate > 0;
}

ISoundGeneratorPtr UPaddleAudio::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
    return MakeShared<FCourtMixer>(Inputs, Params.SampleRate);
}


#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"

// The offscreen cinema review runs without an audio device.
ISoundGeneratorPtr MakePaddleReviewMixer(const UPaddleAudio& Audio)
{
    return MakeShared<FCourtMixer>(Audio.Inputs,48000.f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleAudioTest, "PaddleLeague.Practice.CourtAudio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleAudioTest::RunTest(const FString& Parameters)
{
    // Exercise the same recording loader, resampling, mixing and gain ramps as a live game.
    TSharedRef<FPaddleSoundInputs> Inputs = MakeShared<FPaddleSoundInputs>();
    FCourtMixer Mixer(Inputs, 48000);
    TestEqual(TEXT("Stereo output"), Mixer.GetNumChannels(), 2);
    float Peak = 0;
    auto Measure = [&](int32 Blocks = 1)
    {
        float Buffer[2048];
        double Sum = 0;
        for (int32 I = 0; I < Blocks; ++I)
        {
            Mixer.OnGenerateAudio(Buffer, UE_ARRAY_COUNT(Buffer));
            for (float S : Buffer)
            {
                Sum += S * S;
                Peak = FMath::Max(Peak, FMath::Abs(S));
            }
        }
        return FMath::Sqrt(Sum / (Blocks * UE_ARRAY_COUNT(Buffer)));
    };
    Inputs->Ambience.Store(0);
    Inputs->Crowd.Store(0);
    Measure(2);
    const double Idle = Measure(20);
    Inputs->OnFoot.Store(true);
    Measure();
    TestEqual(TEXT("SHIFT-01 silences the engine on foot"), Measure(), 0.);
    Inputs->Servo.Store(.6f);
    TestTrue(TEXT("Transformation servo remains audible"), Measure() > .005);
    Inputs->Servo.Store(0);
    Inputs->Clank.Store(1);
    const double Latch = Measure();
    TestTrue(TEXT("Metal catches remain audible"), Latch > .01);
    Measure(12);
    Inputs->Footstep.Store(.64f);
    const double Foot = Measure();
    TestTrue(TEXT("Footsteps are audible and quieter than the old sprint clank"), Foot > .003 && Foot < Latch * .32);
    Measure(8);
    Inputs->Skate.Store(1);
    TestTrue(TEXT("Wheels roll under the footstep level"), Measure(8) > .002 && Measure() < Foot);
    Inputs->Skate.Store(0);
    Measure(16);
    TestEqual(TEXT("Wheel sound fades out"), Measure(), 0.);
    Inputs->OnFoot.Store(false);
    Inputs->Speed.Store(1);
    Measure(20);
    const double Coast = Measure(20);
    Inputs->Throttle.Store(1);
    Measure(20);
    const double Engine = Measure(20);
    TestTrue(TEXT("Throttle adds load at the same speed"), Idle > 0 && Coast > Idle && Engine > Coast * 1.4);
    Inputs->Boost.Store(1);
    const double Boost = Measure(20);
    TestTrue(TEXT("Boost rises above the motor"), Boost > Engine * 1.08);
    Inputs->Engine.Store(0);
    const double Spray = Measure(160);
    TestTrue(TEXT("Sustained boost crosses the loop seam"), Spray > .02);
    for (int32 TapIndex = 0; TapIndex < 3; ++TapIndex)
    {
        Inputs->Boost.Store(0);
        Measure(TapIndex == 0 ? 10 : 2);
        Inputs->Boost.Store(1);
        const double Puff = Measure(2);
        TestTrue(TEXT("Each tap has a distinct, controlled opening"), Puff > Spray * 1.08 && Puff < Spray * 2.6);
        Measure(3);
    }
    Inputs->Boost.Store(0);
    Inputs->Throttle.Store(0);
    Inputs->Speed.Store(0);
    Measure(7);
    TestTrue(TEXT("Spray clears between taps"), Measure() < .001);
    Measure(53);
    Inputs->Slide.Store(1);
    TestTrue(TEXT("Sliding tyres"), Measure(100) > .01);
    Inputs->Slide.Store(0);
    Measure(60);

    auto CheckCue = [&](const TCHAR* Name)
    {
        const double Level = Measure(15);
        TestTrue(Name, Level > .002);
        Measure(230);
        TestTrue(TEXT("Transient decayed"), Measure() < .00001);
        return Level;
    };
    Inputs->Strike.Store(.25f);
    const double Tap = CheckCue(TEXT("Soft touch"));
    Inputs->Strike.Store(1);
    const double Shot = CheckCue(TEXT("Power shot"));
    Inputs->Strike.Store(1);
    const double Again = CheckCue(TEXT("Repeated shot"));
    TestTrue(TEXT("Shots have more weight and vary"), Shot > Tap && FMath::Abs(Shot - Again) > .00001);
    Inputs->Bounce.Store(.6f);
    CheckCue(TEXT("Wall bounce"));
    // Directional sound: a gentle fade that keeps about 40% across the pitch, and a partial pan.
    TestTrue(TEXT("Nearby sounds keep full volume"), PaddleSound::Fade(400.) > .97f);
    TestTrue(TEXT("Sounds at midfield range keep most of their volume"), FMath::IsWithin(PaddleSound::Fade(3000.), .65f, .75f));
    TestTrue(TEXT("Sounds across the pitch keep about 40%"), FMath::IsWithin(PaddleSound::Fade(10240.), .4f, .5f));
    TestTrue(TEXT("Sounds by the camera stay centred"), FMath::Abs(PaddleSound::Pan(120., 1.)) < .001f);
    TestTrue(TEXT("Far sounds never pan fully"), FMath::IsNearlyEqual(PaddleSound::Pan(5000., -1.), -.55f, .001f));
    const auto Sides = [&](int32 Blocks)
    {
        float Buffer[2048];
        FVector2D Sum = FVector2D::ZeroVector;
        for (int32 I = 0; I < Blocks; ++I)
        {
            Mixer.OnGenerateAudio(Buffer, UE_ARRAY_COUNT(Buffer));
            for (int32 S = 0; S < UE_ARRAY_COUNT(Buffer); S += 2)
            {
                Sum.X += FMath::Square(Buffer[S]);
                Sum.Y += FMath::Square(Buffer[S + 1]);
            }
        }
        return Sum;
    };
    Inputs->StrikeFade.Store(PaddleSound::Fade(4000.));
    Inputs->StrikePan.Store(PaddleSound::Pan(4000., .8));
    Inputs->Strike.Store(1);
    const FVector2D Right = Sides(15);
    Measure(230);
    TestTrue(TEXT("A hit to the right is louder on the right and still heard on the left"),
        Right.Y > Right.X * 3 && Right.X > Right.Y * .05);
    Inputs->StrikeFade.Store(PaddleSound::Fade(9000.));
    Inputs->StrikePan.Store(0);
    Inputs->Strike.Store(1);
    const double Far = Measure(15);
    Measure(230);
    TestTrue(TEXT("A far hit is quieter but not lost"), Far < Shot * .65 && Far > Shot * .3);
    Inputs->StrikeFade.Store(1);
    Inputs->BouncePan.Store(-.5f);
    Inputs->Bounce.Store(.6f);
    const FVector2D Left = Sides(15);
    Measure(230);
    Inputs->BouncePan.Store(0);
    TestTrue(TEXT("A bounce to the left is louder on the left"), Left.X > Left.Y * 2);
    Inputs->DemolitionFade.Store(PaddleSound::Fade(8000.));
    Inputs->DemolitionPan.Store(.5f);
    Inputs->Demolition.Store(true);
    const FVector2D Wreck = Sides(15);
    Measure(230);
    Inputs->DemolitionFade.Store(1);
    Inputs->DemolitionPan.Store(0);
    TestTrue(TEXT("A demolition to the right is louder on the right"), Wreck.Y > Wreck.X * 2);
    Inputs->Jump.Store(1);
    CheckCue(TEXT("Jump"));
    Inputs->Dodge.Store(-1);
    CheckCue(TEXT("Dodge"));
    Inputs->Landing.Store(1);
    CheckCue(TEXT("Landing"));
    Inputs->Pickup.Store(true);
    const double Large = CheckCue(TEXT("Boost pickup"));
    Inputs->SmallPickup.Store(true);
    TestTrue(TEXT("Small pads are quieter"), CheckCue(TEXT("Small pickup")) < Large * .5);
    Inputs->Demolition.Store(true);
    CheckCue(TEXT("Demolition"));
    Inputs->Goal.Store(true);
    TestTrue(TEXT("Goal impact survives crowd mute"), Measure(15) > .01);
    Measure(70);
    TestEqual(TEXT("No goal cheer with spectators muted"), Measure(20), 0.);
    Measure(140);
    Inputs->Effects.Store(0);
    Inputs->Crowd.Store(1);
    Measure(40);
    const double CrowdOnly = Measure(20);
    TestTrue(TEXT("In-game crowd independent of effects and wind"), CrowdOnly > .001);
    Inputs->CrowdLift.Store(1.f);
    TestTrue(TEXT("Winner shot lifts the crowd"), Measure(20) > CrowdOnly * 1.15);
    Inputs->Crowd.Store(0.f);
    Measure();
    TestEqual(TEXT("Crowd mute holds during winner shot"), Measure(), 0.);
    Inputs->CrowdLift.Store(0.f);
    Inputs->CrowdHit.Store(1.f);
    Measure(10);
    TestEqual(TEXT("Crowd mute covers the answer to a big hit"), Measure(20), 0.);
    Measure(60);
    Inputs->Crowd.Store(1.f);
    Measure(20);
    const double Calm = Measure(20);
    Inputs->CrowdHit.Store(.2f);
    Measure(6);
    const double Murmur = Measure(20);
    Measure(80);
    Inputs->CrowdHit.Store(1.f);
    Measure(6);
    const double Swell = Measure(20);
    TestTrue(FString::Printf(TEXT("A bigger hit lifts the crowd further with effects muted (%.4f, %.4f, %.4f)"), Calm, Murmur, Swell),
        Murmur > Calm * 1.1 && Swell > Murmur * 1.2);
    Measure(80);
    TestTrue(TEXT("The crowd settles again"), Measure(20) < Calm * 1.25);
    Inputs->Goal.Store(true);
    Measure(40);
    TestTrue(TEXT("Cheer follows crowd with effects muted"), Measure(20) > CrowdOnly * 2);
    Inputs->Crowd.Store(0);
    Measure();
    TestEqual(TEXT("Crowd mute stops an ongoing cheer"), Measure(20), 0.);
    Inputs->Ambience.Store(1);
    TestTrue(TEXT("Wind survives crowd mute"), Measure(20) > .0005);
    Inputs->Ambience.Store(0);
    Inputs->Strike.Store(1);
    Measure();
    TestEqual(TEXT("Motor, crowd and effects muted"), Measure(), 0.);
    Measure(180);
    Inputs->Menu.Store(true);
    Inputs->Home.Store(true);
    Inputs->Crowd.Store(1);
    Measure(40);
    TestTrue(TEXT("Menu crowd"), Measure(20) > .001);
    Inputs->Crowd.Store(0);
    Inputs->Effects.Store(1);
    Measure();
    TestEqual(TEXT("Menu crowd mutes independently"), Measure(), 0.);
    Inputs->Confirm.Store(true);
    CheckCue(TEXT("Menu confirmation"));
    Inputs->Menu.Store(false);
    Inputs->SetLevels({0,100,100,100,100});
    Inputs->Goal.Store(true);
    Measure();
    TestEqual(TEXT("Master mutes gameplay"), Measure(), 0.);
    Measure(240);
    Inputs->SetLevels({100,100,100,100,100});
    Inputs->Strike.Store(1);
    Inputs->Boost.Store(1);
    Inputs->Goal.Store(true);
    Inputs->Demolition.Store(true);
    TestTrue(TEXT("Simultaneous effects remain bounded"), Measure(250) > .01 && Peak <= 1);
    Inputs->Boost.Store(0);
    Measure(60);
    // Other cars: a quieter engine each, faded and panned from where they are, with their own one-shots.
    Inputs->Ambience.Store(0);
    Inputs->Crowd.Store(0);
    Inputs->Speed.Store(.6f);
    Inputs->Throttle.Store(1);
    Measure(40);
    const double LocalEngine = Measure(20);
    Inputs->OnFoot.Store(true);
    Measure(20);
    FPaddleSoundInputs::FOtherCar& Rival = Inputs->Others[0];
    Rival.Speed.Store(.6f);
    Rival.Throttle.Store(1);
    Rival.Pan.Store(.5f);
    Rival.Fade.Store(1);
    Measure(40);
    const FVector2D RivalSides = Sides(20);
    const double RivalEngine = Measure(20);
    TestTrue(TEXT("Another car's engine is heard from its side"), RivalSides.Y > RivalSides.X * 2);
    TestTrue(TEXT("The local car stays on top of the mix"), RivalEngine > LocalEngine * .25 && RivalEngine < LocalEngine * .65);
    Rival.Boost.Store(1);
    Measure(20);
    TestTrue(TEXT("Another car's boost"), Measure(20) > RivalEngine * 1.05);
    Rival.Boost.Store(0);
    Rival.Fade.Store(0);
    Measure(80);
    TestTrue(TEXT("A car leaving the mix goes quiet"), Measure(20) < .00001);
    Inputs->Engine.Store(0);
    FPaddleSoundInputs::FOtherCar& Second = Inputs->Others[1];
    Second.Fade.Store(1);
    Measure(20);
    Second.Jump.Store(1);
    CheckCue(TEXT("Another car's jump"));
    Second.Dodge.Store(1);
    CheckCue(TEXT("Another car's dodge"));
    Second.Landing.Store(1);
    CheckCue(TEXT("Another car's landing"));
    Second.Fade.Store(0);
    Inputs->Engine.Store(1);
    // The mixer runs on the audio thread. Three busy opponents must stay a small part of each block's budget.
    const auto Time = [&](int32 Blocks)
    {
        const double Begin = FPlatformTime::Seconds();
        Measure(Blocks);
        return (FPlatformTime::Seconds() - Begin) / Blocks;
    };
    Measure(80);
    const double Alone = Time(200);
    for (FPaddleSoundInputs::FOtherCar& Other : Inputs->Others)
    {
        Other.Speed.Store(.8f);
        Other.Throttle.Store(1);
        Other.Boost.Store(1);
        Other.Fade.Store(.8f);
    }
    Measure(20);
    const double Crowded = Time(200);
    const double Budget = 1024. / 48000.;
    AddInfo(FString::Printf(TEXT("Mixer %.0f us per block alone, %.0f us with three other cars, of a %.0f us block"),
        Alone * 1e6, Crowded * 1e6, Budget * 1e6));
    TestTrue(TEXT("Three other cars stay within 5% of the audio block"), Crowded - Alone < Budget * .05);
    for (FPaddleSoundInputs::FOtherCar& Other : Inputs->Others)
    {
        Other.Boost.Store(0);
        Other.Fade.Store(0);
    }
    Inputs->OnFoot.Store(false);
    Inputs->Speed.Store(0);
    Inputs->Throttle.Store(0);
    Measure(80);
    AddInfo(FString::Printf(TEXT("RMS idle %.3f cruise %.3f loaded %.3f boost %.3f tap %.3f shot %.3f peak %.3f"),
        Idle, Coast, Engine, Boost, Tap, Shot, Peak));
    // Identical goal, engine and crowd streams isolate the venue layer.
    const bool bFilm = FParse::Param(FCommandLine::Get(), TEXT("GoalShowAudio"));
    const auto GoalMix = [&](EPaddleVisualStyle Venue, bool bMute)
    {
        auto MixInputs = MakeShared<FPaddleSoundInputs>();
        MixInputs->Venue.Store(Venue);
        MixInputs->Effects.Store(bMute ? 0.f : 1.f);
        FCourtMixer Mix(MixInputs,48000);
        TArray<int16> Samples;
        for (int32 Frame=0; Frame<78; ++Frame)
        {
            if (Frame==15) MixInputs->Goal.Store(true);
            float Block[3200];
            Mix.OnGenerateAudio(Block,UE_ARRAY_COUNT(Block));
            for (float S : Block) Samples.Add(static_cast<int16>(S*32767));
        }
        if (bFilm && !bMute && PaddleStyle::HasGoalShow(Venue))
        {
            TArray<uint8> Wave;
            SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16),2,48000);
            const FString Name = FString(PaddleStyle::GetName(Venue)).Replace(TEXT(" "),TEXT(""))+TEXT(".wav");
            TestTrue(TEXT("Saved goal mix"),FFileHelper::SaveArrayToFile(Wave,*(FPaths::ProjectSavedDir()/Name)));
        }
        return Samples;
    };
    const auto Plain = GoalMix(EPaddleVisualStyle::Count,false);
    const auto Muted = GoalMix(EPaddleVisualStyle::Count,true);
    for (int32 Index=0; Index<int32(EPaddleVisualStyle::Count); ++Index)
    {
        const auto Venue = EPaddleVisualStyle(Index);
        const auto Mix = GoalMix(Venue,false);
        TestTrue(TEXT("Venue voice plays after the goal"),Mix!=Plain);
        TestTrue(TEXT("Venue voice follows the effects slider"),GoalMix(Venue,true)==Muted);
        TestTrue(TEXT("Quiet before the shot and settled before kickoff"),
            FMemory::Memcmp(Mix.GetData(),Plain.GetData(),15*3200*sizeof(int16))==0 &&
            FMemory::Memcmp(Mix.GetData()+66*3200,Plain.GetData()+66*3200,12*3200*sizeof(int16))==0);
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("HitPreview")))
    {
        // Saved/Hits.wav: soft, medium and hard car hits, then soft and firm bounces, then a goal, over a slow cruise.
        TArray<int16> Samples;
        Inputs->Speed.Store(0.3f);
        Inputs->Throttle.Store(0.4f);
        for (int32 Frame = 0; Frame < 555; ++Frame)
        {
            if (Frame == 20) Inputs->Strike.Store(0.25f);
            if (Frame == 70) Inputs->Strike.Store(0.6f);
            if (Frame == 120) Inputs->Strike.Store(1.0f);
            if (Frame == 170) Inputs->Bounce.Store(0.3f);
            if (Frame == 205) Inputs->Bounce.Store(0.8f);
            if (Frame == 250) Inputs->Goal.Store(true);
            float Block[1600];
            Mixer.OnGenerateAudio(Block, UE_ARRAY_COUNT(Block));
            for (float S : Block) Samples.Add(static_cast<int16>(S * 32767));
        }
        Inputs->Speed.Store(0);
        Inputs->Throttle.Store(0);
        TArray<uint8> Wave;
        SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16), 2, 48000);
        TestTrue(TEXT("Saved hit preview"), FFileHelper::SaveArrayToFile(Wave, *(FPaths::ProjectSavedDir() / TEXT("Hits.wav"))));
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("MotorPreview")))
    {
        TArray<int16> Samples;
        // Brief taps during the run-up followed by one continuous press.
        for (int32 Frame = 0; Frame < 360; ++Frame)
        {
            Inputs->Throttle.Store(Frame >= 30 && Frame < 252 ? 1 : 0);
            const bool bTap = Frame >= 52 && Frame < 112 && (Frame - 52) % 20 < 7;
            Inputs->Boost.Store(bTap || (Frame >= 150 && Frame < 222) ? 1 : 0);
            Inputs->Speed.Store(FMath::Clamp((Frame - 30) / 180.f, 0.f, 1.f)
                - FMath::Clamp((Frame - 252) / 90.f, 0.f, 1.f));
            float Block[1600];
            Mixer.OnGenerateAudio(Block, UE_ARRAY_COUNT(Block));
            for (float S : Block) Samples.Add(static_cast<int16>(S * 32767));
        }
        TArray<uint8> Wave;
        SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16), 2, 48000);
        TestTrue(TEXT("Saved sound preview"), FFileHelper::SaveArrayToFile(Wave, *(FPaths::ProjectSavedDir() / TEXT("Motor.wav"))));
    }
    return true;
}
#endif

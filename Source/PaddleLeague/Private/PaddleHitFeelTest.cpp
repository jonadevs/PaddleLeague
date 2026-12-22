#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleHitFeel.h"
#include "PaddlePhysics.h"
#include "PaddleScript.h"
#include "ProceduralMeshComponent.h"
#include "RenderTimer.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace
{
    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleFeelStep, TFunction<bool()>, RunStep);

    struct FFeelScene
    {
        UWorld* World = nullptr;
        APlayerController* Player = nullptr;
        APaddleCar* Car = nullptr;
        APaddleGameMode* Game = nullptr;
        APaddleBall* Ball = nullptr;

        FFeelScene()
        {
            World = AutomationCommon::GetAnyGameWorld();
            Player = World ? World->GetFirstPlayerController() : nullptr;
            Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
            Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
            Ball = Game ? Game->GetBall() : nullptr;
        }
        bool Ready() const { return Car && Ball; }
        int32 Components() const
        {
            TArray<UActorComponent*> List;
            Ball->GetComponents(List);
            return List.Num();
        }
        // A straight run at the resting or oncoming ball.
        void Shoot(double CarSpeed, double BallSpeed, double Gap) const
        {
            Game->ResetPractice(*Car);
            Car->ResetTo(FTransform(FVector(-APaddleCar::HalfLength - APaddleBall::Radius - Gap, 0, APaddleCar::RideHeight)));
            Ball->ResetTo(FVector(0, 0, APaddleBall::Radius + 1));
            Car->Launch(FVector(CarSpeed, 0, 0));
            if (BallSpeed > 0.) Ball->Launch(FVector(-BallSpeed, 0, 0));
        }
    };
}

bool FPaddleFeelStep::Update() { return RunStep(); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHitScaleTest, "PaddleLeague.Feel.Strength",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleHitScaleTest::RunTest(const FString& Parameters)
{
    using namespace PaddleHitFeel;
    TestEqual(TEXT("Resting contact shows nothing"), Strength(Softest), 0.);
    TestEqual(TEXT("Rolling contact shows nothing"), Strength(60.), 0.);
    TestEqual(TEXT("The hardest hits reach the top"), Strength(Hardest + 900.), 1.);
    // One continuous scale: every value rises with the hit, and no step between neighbours stands out.
    double (*const Scales[])(double) = {&Reach, &Life, &Glow, &SeamFlash, &SeamLife};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Scales); ++I)
    {
        const double Range = Scales[I](1.) - Scales[I](0.);
        double Largest = 0.;
        bool bRises = true;
        for (double Change = Softest; Change < Hardest; Change += 10.)
        {
            const double Rise = Scales[I](Strength(Change + 10.)) - Scales[I](Strength(Change));
            bRises &= Rise >= 0.;
            if (Change > Softest) Largest = FMath::Max(Largest, Rise);
        }
        TestTrue(FString::Printf(TEXT("Scale %d rises with the hit"), I), bRises && Range > 0.);
        TestTrue(FString::Printf(TEXT("Scale %d has no steps (%.3f of its range)"), I, Largest / Range), Largest < .02 * Range);
    }
    TestTrue(TEXT("A dribble touch is small, short and faint"), Reach(.03) < 130. && Life(.03) < .16 && Glow(.03) < .25);
    TestTrue(TEXT("A rocket is at least two and a half times as wide, long and bright"),
        Reach(1.) > 2.5 * Reach(.03) && Life(1.) > 2.5 * Life(.03) && Glow(1.) > 2.5 * Glow(.03));
    TestEqual(TEXT("Seams stay steady on a dribble touch"), SeamFlash(.08), 0.);
    TestTrue(TEXT("The crowd waits for big hits"), CrowdLevel(.5) == 0. && CrowdLevel(.7) > 0. && FMath::IsNearlyEqual(CrowdLevel(1.), 1.));

    FPaddleHit Hit;
    Hit.SetStrength(.004);
    TestTrue(TEXT("The faintest hit survives the network format"), Hit.Power > 0);
    Hit.SetStrength(1.);
    TestEqual(TEXT("So does the hardest"), Hit.Strength(), 1.);

    // A carry: small touches on every other physics step for two seconds.
    FPaddleHitGate Gate;
    int32 Shown = 0;
    for (int32 Step = 0; Step < 240; Step += 2) Shown += Gate.Accept(Step * PaddlePhysics::StepSeconds, .04 + .02 * (Step % 3));
    TestTrue(FString::Printf(TEXT("A carry blinks at most a few times (%d)"), Shown), Shown >= 4 && Shown <= 5);
    Gate.Reset();
    TestFalse(TEXT("No strength, no burst"), Gate.Accept(1., 0.));
    TestTrue(TEXT("Soft touch"), Gate.Accept(1., .05));
    TestFalse(TEXT("The same contact again"), Gate.Accept(1.02, .06));
    TestTrue(TEXT("A shot out of the dribble shows at once"), Gate.Accept(1.03, .7));
    TestFalse(TEXT("The shot's own follow-up does not"), Gate.Accept(1.04, .8));
    TestTrue(TEXT("Next hard hit"), Gate.Accept(1.3, .7));
    TestTrue(TEXT("A restarted clock does not block hits"), Gate.Accept(.1, .05));

    // Prediction and host in every order a match produces.
    FPaddleHitLedger Ledger;
    TestTrue(TEXT("A predicted hit shows at once"), Ledger.Predict(100, .5));
    TestFalse(TEXT("A correction that repeats the contact adds nothing"), Ledger.Predict(103, .55));
    TestFalse(TEXT("The host's word on the same hit adds nothing"), Ledger.Confirm(101, .5));
    TestFalse(TEXT("Nor does a late repeat"), Ledger.Predict(106, .5));
    TestEqual(TEXT("Nothing left open"), Ledger.Open(), 0);
    TestTrue(TEXT("A hit the prediction missed shows when confirmed"), Ledger.Confirm(200, .6));
    TestFalse(TEXT("A correction may then touch the ball too"), Ledger.Predict(202, .6));
    TestTrue(TEXT("The next hit is its own"), Ledger.Predict(230, .6));
    TestFalse(TEXT("And pairs up"), Ledger.Confirm(229, .6));
    TestTrue(TEXT("A tap"), Ledger.Predict(300, .05));
    TestTrue(TEXT("Then a shot at once"), Ledger.Predict(302, .8));
    TestFalse(TEXT("Host: tap"), Ledger.Confirm(300, .05));
    TestFalse(TEXT("Host: shot"), Ledger.Confirm(302, .8));
    TestTrue(TEXT("Before the input counter wraps"), Ledger.Predict(65534, .5));
    TestFalse(TEXT("After it wraps"), Ledger.Confirm(1, .5));
    TestTrue(TEXT("A hit the host never saw stays open"), Ledger.Predict(500, .5));
    TestEqual(TEXT("One open"), Ledger.Open(), 1);
    TestTrue(TEXT("It does not swallow a later one"), Ledger.Confirm(540, .5));
    TestTrue(TEXT("A 50-50, as predicted"), Ledger.Predict(700, .9));
    TestFalse(TEXT("The host names the other car: still one hit"), Ledger.ConfirmOther(702));
    TestTrue(TEXT("If it names both, the second is a second hit"), Ledger.Confirm(703, .9));
    TestTrue(TEXT("Another car's own hit always shows"), Ledger.ConfirmOther(800));
    TestTrue(TEXT("And does not hold back mine right after"), Ledger.Predict(803, .5));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHitBurstTest, "PaddleLeague.Feel.Bursts",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleHitBurstTest::RunTest(const FString& Parameters)
{
    const FFeelScene S;
    if (!TestTrue(TEXT("Car and ball"), S.Ready())) return false;
    TestTrue(TEXT("The burst material is in the build"), S.Ball->GetHitBursts().Get(0).Material.IsValid());
    struct FCase { const TCHAR* Name; double Car, Ball, Gap; };
    static const FCase Cases[] = {{TEXT("nudge"), 300, 0, 60}, {TEXT("push"), 500, 0, 100}, {TEXT("tap"), 1000, 0, 100},
        {TEXT("hit"), 1400, 0, 100}, {TEXT("shot"), 2300, 0, 267}, {TEXT("rocket"), 2300, 1500, 500}};
    TSharedRef<TArray<double>> Strengths = MakeShared<TArray<double>>();
    const int32 Components = S.Components();
    for (const FCase& Case : Cases)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, this, Began = -1., HitAt = -1., Before = 0, Decided = 0, Longest = 0.]() mutable
        {
            const double Now = S.World->GetTimeSeconds();
            if (Began < 0.)
            {
                Began = Now;
                S.Shoot(Case.Car, Case.Ball, Case.Gap);
                TestEqual(TEXT("A reset clears the last burst"), S.Ball->GetHitBursts().Active(), 0);
                Before = S.Ball->GetHitsShown();
                Decided = S.Ball->GetHitsSeen();
                return false;
            }
            if (HitAt < 0.)
            {
                if (S.Ball->GetHitsShown() > Before)
                {
                    HitAt = Now;
                    const FPaddleHit& Hit = S.Ball->GetLastHit();
                    Strengths->Add(Hit.Strength());
                    TestEqual(TEXT("The player's hit"), int32(Hit.Seat), 0);
                    TestTrue(TEXT("In the player's colour"), Hit.bOrange == S.Car->IsOrange());
                    TestTrue(TEXT("Facing from the car to the ball"), Hit.Normal.X > .5);
                    TestTrue(TEXT("At the point of contact"), FVector::Dist(Hit.Point, S.Car->GetActorLocation()) < 260.);
                    AddInfo(FString::Printf(TEXT("Hit feel %s: car %.0f ball %.0f strength %.2f reach %.0f cm life %.2f s"),
                        Case.Name, Case.Car, Case.Ball, Hit.Strength(), PaddleHitFeel::Reach(Hit.Strength()), PaddleHitFeel::Life(Hit.Strength())));
                }
                if (Now - Began > 2.)
                {
                    AddError(FString::Printf(TEXT("%s: no burst"), Case.Name));
                    return true;
                }
                return false;
            }
            if (S.Ball->GetHitBursts().Active()) Longest = Now - HitAt;
            if (Now - HitAt < .7) return false;
            // A slow car keeps rolling into the ball it pushed, so soft contacts may follow at the limited rate.
            const int32 Shown = S.Ball->GetHitsShown() - Before;
            TestTrue(FString::Printf(TEXT("%s: one burst for one hit (%d)"), Case.Name, Shown), Case.Car < 1000 ? Shown <= 2 : Shown == 1);
            TestEqual(TEXT("Every decided hit was shown"), Shown, S.Ball->GetHitsSeen() - Decided);
            if (Case.Car >= 1000)
                TestTrue(FString::Printf(TEXT("%s: gone after its lifetime (%.2f s)"), Case.Name, Longest),
                    FMath::Abs(Longest - PaddleHitFeel::Life(Strengths->Last())) < .05);
            return true;
        }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, this]
    {
        if (!TestEqual(TEXT("Every case hit"), Strengths->Num(), int32(UE_ARRAY_COUNT(Cases)))) return true;
        for (int32 I = 1; I < Strengths->Num(); ++I)
            TestTrue(FString::Printf(TEXT("%s is stronger than %s"), Cases[I].Name, Cases[I - 1].Name), (*Strengths)[I] > (*Strengths)[I - 1]);
        TestTrue(TEXT("From faint to nearly full"), (*Strengths)[0] < .1 && Strengths->Last() > .9);
        TestEqual(TEXT("Hits create no components"), S.Components(), Components);

        // The replay path, over the hits just made. The buffer keeps the host's steps.
        const int32 Live = S.Ball->GetHitsShown(), Replayed = S.Ball->GetReplayHitsShown();
        const uint32 End = S.Ball->GetLastHit().Step + 30;
        for (double Before = 60.; Before >= 0.; Before -= .5)
        {
            ++GFrameCounter;
            S.Ball->ReplayHits(End, Before);
        }
        TestEqual(TEXT("A replay shows the hit in its window once"), S.Ball->GetReplayHitsShown() - Replayed, 1);
        TestEqual(TEXT("Not as a live hit"), S.Ball->GetHitsShown(), Live);
        S.Game->ResetPractice(*S.Car);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleCarryBurstTest, "PaddleLeague.Feel.Carry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleCarryBurstTest::RunTest(const FString& Parameters)
{
    const FFeelScene S;
    if (!TestTrue(TEXT("Car and ball"), S.Ready())) return false;
    // The ball drops a hand's width onto the roof of a rolling car, bounces and settles.
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, this, Began = -1., Before = 0, Strongest = 0., Last = -10., Closest = 10.]() mutable
    {
        const double Now = S.World->GetTimeSeconds();
        if (Began < 0.)
        {
            Began = Now;
            S.Game->ResetPractice(*S.Car);
            const FVector At(-1500, 0, APaddleCar::RideHeight);
            S.Car->ResetTo(FTransform(At));
            S.Ball->ResetTo(At + FVector(0, 0, APaddleCar::RoofHeight + APaddleBall::Radius + 30));
            S.Car->Launch(FVector(600, 0, 0));
            S.Ball->Launch(FVector(600, 0, 0));
            Before = S.Ball->GetHitsShown();
            return false;
        }
        if (S.Ball->GetHitsShown() > Before)
        {
            ++Before;
            Strongest = FMath::Max(Strongest, S.Ball->GetLastHit().Strength());
            Closest = FMath::Min(Closest, Now - Last);
            Last = Now;
        }
        if (Now - Began < 2.5) return false;
        AddInfo(FString::Printf(TEXT("Carry: strongest %.3f, closest bursts %.2f s apart"), Strongest, Closest));
        TestTrue(TEXT("A carry stays faint"), Strongest < .2);
        TestTrue(TEXT("A carry never flickers"), Closest > .3);
        S.Game->ResetPractice(*S.Car);
        return true;
    }));
    return true;
}

// Images: -HitScreens. Soft, medium and hard hits from the player's own camera and from the side.
// Cost: -HitCost, with every burst of the pool held at full strength in front of the camera.
class FPaddleHitCostAccess
{
public:
    static void Fill(APaddleBall& Ball, const FVector& Center, const FVector& Normal)
    {
        for (int32 I = 0; I < FPaddleHitBursts::Count; ++I)
        {
            FPaddleHit Hit;
            Hit.Serial = I + 1;
            Hit.Seat = I;
            Hit.SetStrength(1.);
            Hit.Point = Center + FVector(0, 260. * (I - 1.5), 0);
            Hit.Normal = Normal;
            Ball.Bursts.Show(Hit);
        }
    }
    static void Clear(APaddleBall& Ball) { Ball.Bursts.Clear(); }
    static void Mute(APaddleBall& Ball, bool bMute) { Ball.bMuteHits = bMute; }
    static double Advance(APaddleBall& Ball)
    {
        const double Start = FPlatformTime::Seconds();
        for (int32 I = 0; I < 1000; ++I) Ball.Bursts.Advance(0., Ball.GetActorLocation());
        return (FPlatformTime::Seconds() - Start) * 1000.; // microseconds per call
    }
};

// The same inputs with the feedback on, off, and on again must leave every body in the same place to the last bit.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHitPhysicsTest, "PaddleLeague.Feel.PhysicsUntouched",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleHitPhysicsTest::RunTest(const FString& Parameters)
{
    const FFeelScene S;
    if (!TestTrue(TEXT("The practice car and ball are there"), S.Ready())) return false;
    struct FRun
    {
        TSharedRef<FPaddleScript> Script = MakeShared<FPaddleScript>();
        int32 Before = 0, Shown = 0;
    };
    const auto Runs = MakeShared<TArray<FRun>>();
    // The last run steers one step longer, so the comparison is known to notice a difference.
    for (int32 I = 0; I < 4; ++I)
    {
        FRun Run;
        Run.Script->Steps = 480;
        Run.Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            Car.PlaceInStep(FTransform(FVector(-1600, 30, APaddleCar::RideHeight)));
            Ball.ResetInStep(FVector(-900, 0, APaddleBall::Radius + 1));
        };
        // Serve the ball in front of the moving car twice more, for a medium and a hard hit.
        Run.Script->Act = [](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            if (Step != 160 && Step != 320) return;
            Car.PlaceInStep(FTransform(FVector(-1600, 30, APaddleCar::RideHeight)));
            Ball.ResetInStep(FVector(-700, 0, APaddleBall::Radius + 1));
            if (auto* Body = Car.GetStepBody()) Body->SetV(FVector(Step == 160 ? 1300 : 2200, 0, 0));
            if (auto* Body = Ball.GetStepBody()) Body->SetV(FVector(Step == 160 ? 0 : -1200, 0, 0));
        };
        Run.Script->Player = [Last = I == 3 ? 21 : 20](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = 1.;
            Controls.bBoost = Step > 320;
            Controls.Steering = Step > 10 && Step <= Last ? .5 : 0.;
            return Controls;
        };
        Runs->Add(Run);
    }
    for (int32 I = 0; I < Runs->Num(); ++I)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([S, Runs, I, bStarted = false, Began = 0.]() mutable
        {
            FRun& Run = (*Runs)[I];
            if (!bStarted)
            {
                bStarted = true;
                Began = FPlatformTime::Seconds();
                FPaddleHitCostAccess::Mute(*S.Ball, I == 1);
                Run.Before = S.Ball->GetHitsShown();
                S.Game->RunScript(Run.Script);
                return false;
            }
            if (!Run.Script->bDone && FPlatformTime::Seconds() - Began < 60.) return false;
            Run.Shown = S.Ball->GetHitsShown() - Run.Before;
            return true;
        }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([this, S, Runs]
    {
        FPaddleHitCostAccess::Mute(*S.Ball, false);
        const auto Same = [](const FPaddleCarSnapshot& A, const FPaddleCarSnapshot& B)
        {
            return A.Position == B.Position && A.Rotation == B.Rotation && A.Velocity == B.Velocity && A.Spin == B.Spin
                && A.Boost == B.Boost && A.WheelContacts == B.WheelContacts;
        };
        const auto Split = [&](const FPaddleScript& A, const FPaddleScript& B)
        {
            for (int32 Row = 0; Row < A.Trace.Num() && Row < B.Trace.Num(); ++Row)
            {
                const FPaddleTraceRow& X = A.Trace[Row];
                const FPaddleTraceRow& Y = B.Trace[Row];
                if (!Same(X.Car, Y.Car) || X.BallPosition != Y.BallPosition || X.BallVelocity != Y.BallVelocity || X.BallSpin != Y.BallSpin)
                    return Row;
            }
            return int32(INDEX_NONE);
        };
        const auto& R = *Runs;
        for (const FRun& Run : R) TestTrue(TEXT("The script finished"), Run.Script->bDone && Run.Script->Trace.Num() == Run.Script->Steps);
        AddInfo(FString::Printf(TEXT("Bursts shown: on %d, off %d, on again %d"), R[0].Shown, R[1].Shown, R[2].Shown));
        TestTrue(TEXT("The script really hits the ball"), R[0].Shown >= 3);
        TestEqual(TEXT("Muted means no feedback at all"), R[1].Shown, 0);
        TestEqual(TEXT("Feedback on and off: every step is identical to the last bit"), Split(*R[0].Script, *R[1].Script), int32(INDEX_NONE));
        TestEqual(TEXT("And again"), Split(*R[1].Script, *R[2].Script), int32(INDEX_NONE));
        TestTrue(TEXT("One extra step of steering is noticed"), Split(*R[0].Script, *R[3].Script) >= 19);
        S.Game->ResetPractice(*S.Car);
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleHitReviewTest, "PaddleLeague.Feel.Review",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleHitReviewTest::RunTest(const FString& Parameters)
{
    const bool bScreens = FParse::Param(FCommandLine::Get(), TEXT("HitScreens"));
    const bool bCost = FParse::Param(FCommandLine::Get(), TEXT("HitCost"));
    if (!bScreens && !bCost) return true;
    const FFeelScene S;
    if (!TestTrue(TEXT("Car and ball"), S.Ready())) return false;
    FString Venue = TEXT("Classic");
    FParse::Value(FCommandLine::Get(), TEXT("PaddleStyle="), Venue);
    struct FShot { const TCHAR* Name; double Car, Ball, Gap; };
    static const FShot Shots[] = {{TEXT("1Soft"), 500, 0, 100}, {TEXT("2Medium"), 1400, 0, 100}, {TEXT("3Hard"), 2300, 1500, 500}};
    if (bScreens)
    {
        for (const bool bSide : {false, true})
            for (const FShot& Shot : Shots)
            {
                ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, Settled = 0]() mutable
                {
                    // Give the shaders and temporal history a moment before the first image.
                    if (Settled == 0) S.Game->ResetPractice(*S.Car);
                    if (bSide && Settled == 0)
                    {
                        auto* Camera = S.World->SpawnActor<ACameraActor>(FVector(-150, -900, 330), FRotator(-14, 90, 0));
                        Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
                        S.Player->SetViewTarget(Camera);
                    }
                    return ++Settled > 180;
                }));
                ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, Began = false, Before = 0, HitAt = -1., Taken = 0]() mutable
                {
                    const double Now = S.World->GetTimeSeconds();
                    if (!Began)
                    {
                        Began = true;
                        Before = S.Ball->GetHitsShown();
                        S.Shoot(Shot.Car, Shot.Ball, Shot.Gap);
                        return false;
                    }
                    if (HitAt < 0.)
                    {
                        if (S.Ball->GetHitsShown() == Before) return false;
                        HitAt = Now;
                    }
                    static constexpr double Times[] = {.04, .1, .2};
                    if (Now - HitAt >= Times[Taken])
                    {
                        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(
                            TEXT("HitFeedback/Shots/%s_%s_%s_%03dms.png"), *Venue, bSide ? TEXT("Side") : TEXT("Chase"), Shot.Name,
                            FMath::RoundToInt32(Times[Taken] * 1000.)), false, false);
                        ++Taken;
                    }
                    return Taken == UE_ARRAY_COUNT(Times);
                }));
                ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, Wait = 0]() mutable { return ++Wait > 5; }));
            }
    }
    if (bCost)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleFeelStep([=, this, Frame = 0, On = TArray<double>(), Off = TArray<double>()]() mutable
        {
            if (Frame == 0)
            {
                S.Game->ResetPractice(*S.Car);
                S.Car->ResetTo(FTransform(FVector(-900, 0, APaddleCar::RideHeight)));
                S.Player->SetViewTarget(S.Car);
            }
            ++Frame;
            if (Frame < 400) return false;
            // Alternate blocks so clock and temperature drift cancel out. Skip the frames in flight at each change.
            const int32 Block = (Frame - 400) / 60, In = (Frame - 400) % 60;
            const bool bShow = Block % 2 == 1;
            if (Block >= 40)
            {
                On.Sort();
                Off.Sort();
                FPaddleHitCostAccess::Fill(*S.Ball, FVector(-250, 0, 130), FVector(-1, 0, .2).GetSafeNormal());
                const double Cpu = FPaddleHitCostAccess::Advance(*S.Ball);
                FPaddleHitCostAccess::Clear(*S.Ball);
                const double A = On[On.Num() / 2], B = Off[Off.Num() / 2];
                AddInfo(FString::Printf(TEXT("Hit cost in %s: GPU median %.3f ms with four full bursts, %.3f ms without, difference %.3f ms. Game thread %.2f us per frame"),
                    *Venue, A, B, A - B, Cpu));
                TestTrue(TEXT("Four full bursts cost less than half a millisecond"), A - B < .5);
                TestTrue(TEXT("Moving them costs next to nothing"), Cpu < 100.);
                return true;
            }
            if (bShow) FPaddleHitCostAccess::Fill(*S.Ball, FVector(-250, 0, 130), FVector(-1, 0, .2).GetSafeNormal());
            else if (In == 0) FPaddleHitCostAccess::Clear(*S.Ball);
            const double Ms = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
            if (In >= 12 && Ms > 0.) (bShow ? On : Off).Add(Ms);
            return false;
        }));
    }
    return true;
}
#endif

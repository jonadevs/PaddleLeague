#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddleRumble.h"
#include "Tests/AutomationCommon.h"

namespace
{
    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleRumbleStep, TFunction<bool()>, RunStep);

    // Stands in for both drivers and remembers what each pad was last told.
    struct FFakePad final : IPaddleRumbleDevice
    {
        FVector2f Motors[3] = {FVector2f::ZeroVector, FVector2f::ZeroVector, FVector2f::ZeroVector};
        int32 Calls[3] = {};
        void Send(EPaddlePad Pad, float Low, float High) override
        {
            Motors[int32(Pad)] = {Low, High};
            ++Calls[int32(Pad)];
        }
        FVector2f& Xbox() { return Motors[int32(EPaddlePad::Xbox)]; }
        FVector2f& PlayStation() { return Motors[int32(EPaddlePad::PlayStation)]; }
        bool Still() const { return Motors[1].IsZero() && Motors[2].IsZero(); }
    };
}

bool FPaddleRumbleStep::Update() { return RunStep(); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRumbleTest, "PaddleLeague.Feel.Vibration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleRumbleTest::RunTest(const FString& Parameters)
{
    constexpr double Dt = 1. / 60.;
    constexpr auto Xbox = EPaddlePad::Xbox, Sony = EPaddlePad::PlayStation, None = EPaddlePad::None;
    // The strongest level of one event, and how long the pad ran.
    const auto Run = [&](TFunctionRef<void(FPaddleRumble&)> Event, double Master, double& Seconds)
    {
        FPaddleRumble Engine;
        FFakePad Pad;
        Event(Engine);
        double Peak = 0.;
        Seconds = 0.;
        for (int32 I = 0; I < 200; ++I)
        {
            Engine.Update(Dt, Xbox, false, Master, Pad);
            Peak = FMath::Max(Peak, double(FMath::Max(Pad.Xbox().X, Pad.Xbox().Y)));
            if (!Pad.Still()) Seconds += Dt;
        }
        TestTrue(TEXT("Every event ends with still motors"), Pad.Still() && Engine.IsIdle());
        TestTrue(TEXT("Nothing reaches the other driver"), Pad.Calls[int32(Sony)] == 0);
        return Peak;
    };
    double Short, Long, Ignore;
    const double Soft = Run([](FPaddleRumble& E) { E.BallHit(.2, .1); }, 1., Short);
    const double Hard = Run([](FPaddleRumble& E) { E.BallHit(1., .3); }, 1., Long);
    TestTrue(TEXT("Harder hits run stronger and longer"), Hard > 4.5 * Soft && Long > 2.5 * Short);
    TestTrue(TEXT("Length follows the call"), FMath::Abs(Long - .3) < .04);
    TestTrue(TEXT("Master scales the result"), FMath::IsNearlyEqual(
        Run([](FPaddleRumble& E) { E.BallHit(1., .3); }, .6, Ignore), .6 * Hard, .001));
    TestEqual(TEXT("Master zero is off"), Run([](FPaddleRumble& E) { E.BallHit(1., .3); }, 0., Ignore), 0.);
    TestTrue(TEXT("Master never exceeds full"), Run([](FPaddleRumble& E) { E.BallHit(5., .3); }, 7., Ignore) <= 1.);
    TestEqual(TEXT("A broken master is off"), Run([](FPaddleRumble& E) { E.Goal(); }, NAN, Ignore), 0.);
    TestTrue(TEXT("Each event can be felt"), Run([](FPaddleRumble& E) { E.CarBump(.5); }, 1., Ignore) > .1
        && Run([](FPaddleRumble& E) { E.Demolition(1.); }, 1., Ignore) > .9 && Run([](FPaddleRumble& E) { E.BoostStart(); }, 1., Ignore) > .1
        && Run([](FPaddleRumble& E) { E.Landing(.5); }, 1., Ignore) > .1 && Run([](FPaddleRumble& E) { E.Goal(); }, 1., Ignore) > .5);

    {
        // Feathered boost: twelve presses in a second.
        FPaddleRumble Engine;
        FFakePad Pad;
        int32 Starts = 0;
        float Before = 0.f;
        for (int32 I = 0; I < 60; ++I)
        {
            if (I % 5 == 0) Engine.BoostStart();
            Engine.Update(Dt, Xbox, false, 1., Pad);
            Starts += Before == 0.f && Pad.Xbox().Y > 0.f;
            Before = Pad.Xbox().Y;
        }
        TestTrue(FString::Printf(TEXT("Feathering does not buzz (%d)"), Starts), Starts >= 2 && Starts <= 4);
    }
    // Every way to leave the game stops the pad on the same frame, and the rest of the pulse never comes back.
    for (int32 Case = 0; Case < 4; ++Case)
    {
        FPaddleRumble Engine;
        FFakePad Pad;
        Engine.Goal();
        Engine.Update(Dt, Xbox, false, 1., Pad);
        TestFalse(TEXT("Running"), Pad.Still());
        if (Case == 0) Engine.Update(Dt, Xbox, true, 1., Pad);        // pause, focus loss, menu or replay
        else if (Case == 1) Engine.Update(Dt, None, false, 1., Pad);  // keyboard, or the pad is gone
        else if (Case == 2) Engine.Update(Dt, Xbox, false, 0., Pad);  // vibration turned off
        else Engine.Stop(Pad);                                        // level change
        TestTrue(FString::Printf(TEXT("Stopped at once (%d)"), Case), Pad.Still());
        const int32 Calls = Pad.Calls[int32(Xbox)];
        Engine.Update(Dt, Xbox, false, 1., Pad);
        TestTrue(TEXT("Stays stopped, without further calls"), Pad.Still() && Pad.Calls[int32(Xbox)] == Calls);
    }
    {
        FPaddleRumble Engine;
        FFakePad Pad;
        Engine.Update(Dt, Xbox, true, 1., Pad);
        Engine.BallHit(1., .3);
        Engine.Update(Dt, Xbox, true, 1., Pad);
        Engine.Update(Dt, Xbox, false, 1., Pad);
        TestTrue(TEXT("A hit during a pause is not saved up"), Pad.Still());
    }
    {
        FPaddleRumble Engine;
        FFakePad Pad;
        Engine.Goal();
        Engine.Update(Dt, Xbox, false, 1., Pad);
        Engine.Update(Dt, Sony, false, 1., Pad);
        TestTrue(TEXT("Changing pads moves the vibration and stops the old one"), Pad.Xbox().IsZero() && Pad.PlayStation().X > 0.f);
    }
    const auto* Strength = IConsoleManager::Get().FindTConsoleVariableDataFloat(TEXT("Paddle.Vibration"));
    TestTrue(TEXT("Paddle.Vibration starts at 0.6"), Strength && FMath::IsNearlyEqual(Strength->GetValueOnGameThread(), .6f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRumbleRouteTest, "PaddleLeague.Feel.VibrationRouting",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRumbleRouteTest::RunTest(const FString& Parameters)
{
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    auto* Rumble = World ? World->GetSubsystem<UPaddleRumble>() : nullptr;
    if (!TestTrue(TEXT("Player, car and vibration"), Car && Game && Rumble)) return false;
    const auto Press = [Player](FKey Key)
    {
        for (const EInputEvent Event : {IE_Pressed, IE_Released})
            Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), Key, Event, FPlatformTime::Cycles64()));
    };
    const bool bWasSony = Player->UsesPlayStation();
    Player->SetPlayStation(false);
    Press(EKeys::Gamepad_LeftShoulder);
    TestTrue(TEXT("Last input from a pad: Xbox route"), UPaddleRumble::PadOf(*Player) == EPaddlePad::Xbox);
    Player->SetPlayStation(true);
    TestTrue(TEXT("With a PlayStation pad open: SDL route"), UPaddleRumble::PadOf(*Player) == EPaddlePad::PlayStation);
    Press(EKeys::ScrollLock);
    TestTrue(TEXT("Last input from the keyboard: no vibration"), UPaddleRumble::PadOf(*Player) == EPaddlePad::None);
    Player->SetPlayStation(bWasSony);

    TestFalse(TEXT("Driving in focus may vibrate"), UPaddleRumble::IsSuspended(*Player, true));
    TestTrue(TEXT("Never out of focus"), UPaddleRumble::IsSuspended(*Player, false));
    Car->SetBotDriver();
    TestTrue(TEXT("Never for a bot"), UPaddleRumble::IsSuspended(*Player, true));
    Car->SetPlayerDriver();
    UGameplayStatics::SetGamePaused(World, true);
    TestTrue(TEXT("Never while paused"), UPaddleRumble::IsSuspended(*Player, true));
    TestTrue(TEXT("But still ticking, to stop the pad"), Rumble->IsTickableWhenPaused());
    UGameplayStatics::SetGamePaused(World, false);
    Player->UnPossess();
    TestTrue(TEXT("Never without a car"), UPaddleRumble::IsSuspended(*Player, true));
    Player->Possess(Car);

    // The hooks in the game reach the engine for the player's own events only. Focus is off in automation, so read
    // the queue before the next tick clears it.
    FFakePad Pad;
    const auto Felt = [&] { const bool bAny = !Rumble->Engine.IsIdle(); Rumble->Engine.Stop(Pad); return bAny; };
    Rumble->Engine.Stop(Pad);
    Car->PlayGoal();
    TestTrue(TEXT("A goal is felt"), Felt());
    UPaddleRumble::BallHit(*Car, .5);
    TestTrue(TEXT("A ball hit is felt"), Felt());
    TestTrue(TEXT("Nothing is left"), Rumble->Engine.IsIdle());
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "PaddleBall.h"
#include "PaddleArena.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "Tests/AutomationCommon.h"

// A car dropped in an awkward pose must get back onto its wheels. The reference game (Planung/RLFeelResearch.md)
// rolls the car toward the surface while the player holds throttle, and a jump press on the roof flips it over.
namespace
{
    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleRecoveryStep, TFunction<bool()>, RunStep);

    void RecoveryKey(APlayerController& Player, const FKey& Key, EInputEvent Event)
    {
        Player.InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Key, Event, FPlatformTime::Cycles64()));
    }

    enum class ERecoveryInput { None, Throttle, Reverse, Jump };

    struct FRecoveryPose
    {
        const TCHAR* Name;
        FRotator Rotation;
        // A spot on the bank by the side wall. The car is dropped there and left to come to rest.
        bool bBank = false;
    };

    // Open floor clear of the pads, the goals and the kickoff spot.
    const FVector RecoverySpot(-6200, -1800, 0);
    constexpr double RecoveryLimit = 3.0;
    // Partway up the bank by the +Y wall, where the curve rises about 25 cm. Dropped from about 60 cm.
    const FVector BankSpot(-3000, APaddleArena::HalfWidth - 250, 150);

    // The centre height at which the lowest corner of the box just touches the floor.
    double RestHeight(const FRotator& Rotation)
    {
        const FQuat Turn(Rotation);
        return FMath::Abs(Turn.GetAxisX().Z) * APaddleCar::HalfLength + FMath::Abs(Turn.GetAxisY().Z) * APaddleCar::HalfWidth
            + FMath::Abs(Turn.GetAxisZ().Z) * APaddleCar::RoofHeight;
    }
}

bool FPaddleRecoveryStep::Update()
{
    return RunStep();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleStuckRecoveryTest, "PaddleLeague.Practice.StuckRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleStuckRecoveryTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    if (!Car || !Game)
    {
        AddError(TEXT("Recovery requires the car"));
        return false;
    }

    static const FRecoveryPose Poses[] = {
        {TEXT("right side"), FRotator(0, 0, 90)},
        {TEXT("left side"), FRotator(0, 0, -90)},
        {TEXT("tilted 70"), FRotator(0, 0, 70)},
        {TEXT("tilted 60"), FRotator(0, 0, 60)},
        {TEXT("side and nose"), FRotator(-30, 0, 90)},
        {TEXT("on the nose"), FRotator(-90, 0, 0)},
        {TEXT("on the tail"), FRotator(90, 0, 0)},
        {TEXT("nose down 60"), FRotator(-60, 0, 0)},
        {TEXT("roof"), FRotator(0, 0, 180)},
        {TEXT("roof tilted"), FRotator(0, 0, 150)},
        {TEXT("bank, wheels in"), FRotator(0, 0, 90), true},
        {TEXT("bank, roof in"), FRotator(0, 0, -90), true},
        {TEXT("bank, nose in"), FRotator(0, 90, 90), true},
    };
    static const TCHAR* InputNames[] = {TEXT("no input"), TEXT("throttle"), TEXT("reverse"), TEXT("jump")};

    for (const FRecoveryPose& Pose : Poses)
    {
        for (const ERecoveryInput Input : {ERecoveryInput::None, ERecoveryInput::Throttle, ERecoveryInput::Reverse, ERecoveryInput::Jump})
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPaddleRecoveryStep(
                [=, this, Began = -1.0, Settled = -1.0, Righted = -1.0, bPressed = false]() mutable
                {
                    const double Now = World->GetTimeSeconds();
                    if (Began < 0.0)
                    {
                        Began = Now;
                        Game->ResetPractice(*Car);
                        if (APaddleBall* Ball = Game->GetBall()) Ball->ResetTo(FVector(3000, 3000, APaddleBall::Radius + 1));
                        Car->ResetTo(FTransform(Pose.Rotation,
                            Pose.bBank ? BankSpot : RecoverySpot + FVector(0, 0, RestHeight(Pose.Rotation) + 1.0)));
                        return false;
                    }
                    if (Settled < 0.0)
                    {
                        // Let the pose land and come to rest first, as a stuck car would be.
                        if (Car->IsSettling() || Now - Began < 0.5) return false;
                        if (Pose.bBank && Now - Began < 3.0 && Car->GetVelocity().Size() > 20.0) return false;
                        Settled = Now;
                        if (Input == ERecoveryInput::Throttle) RecoveryKey(*Player, EKeys::W, IE_Pressed);
                        if (Input == ERecoveryInput::Reverse) RecoveryKey(*Player, EKeys::S, IE_Pressed);
                        return false;
                    }
                    const double Age = Now - Settled;
                    if (Input == ERecoveryInput::Jump && !bPressed)
                    {
                        RecoveryKey(*Player, EKeys::E, IE_Pressed);
                        bPressed = true;
                    }
                    else if (Input == ERecoveryInput::Jump && Age > 0.1)
                    {
                        RecoveryKey(*Player, EKeys::E, IE_Released);
                    }
                    if (Righted < 0.0 && Car->IsDriving() && Car->GetActorUpVector().Z > 0.9) Righted = Age;
                    if (Righted < 0.0 && Age < RecoveryLimit) return false;
                    RecoveryKey(*Player, EKeys::W, IE_Released);
                    RecoveryKey(*Player, EKeys::S, IE_Released);
                    RecoveryKey(*Player, EKeys::E, IE_Released);
                    AddInfo(FString::Printf(TEXT("Recovery %-16s %-9s wheels down after %6.3f s, up %s"), Pose.Name,
                        InputNames[int32(Input)], Righted, *Car->GetActorUpVector().ToCompactString()));
                    if (Input == ERecoveryInput::Throttle || Input == ERecoveryInput::Reverse)
                    {
                        TestTrue(FString::Printf(TEXT("%s: %s puts the car back on its wheels (%.2f s)"), Pose.Name, InputNames[int32(Input)], Righted),
                            Righted >= 0.0 && Righted < 1.0);
                    }
                    if (Input == ERecoveryInput::Jump && FMath::Abs(Pose.Rotation.Roll) >= 150.0)
                    {
                        TestTrue(FString::Printf(TEXT("%s: a jump turns the car over (%.2f s)"), Pose.Name, Righted),
                            Righted >= 0.0 && Righted < 1.5);
                    }
                    return true;
                }));
        }
    }
    ADD_LATENT_AUTOMATION_COMMAND(FPaddleRecoveryStep([=] { Game->ResetPractice(*Car); return true; }));
    return true;
}

#endif

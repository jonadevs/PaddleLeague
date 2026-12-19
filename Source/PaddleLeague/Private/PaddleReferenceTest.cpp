#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtGeometry.h"
#include "PaddleCourtQuery.h"
#include "PaddleGameMode.h"
#include "PaddlePhysics.h"
#include "PaddleReference.h"
#include "PaddleScript.h"
#include "Tests/AutomationCommon.h"

// P01: scripted scenarios against the reference values in PaddleReference.h. Each scenario drives the bodies by
// physics step (PaddleScript.h) and checks the trace. Tolerances follow the plan in TODO.md: discrete outcomes
// exact or within one tick, nonzero speeds and distances within 2% unless a case says otherwise, directions
// within 2 degrees. Where a value is an analytic estimate rather than a constant, the check says so.
namespace
{
    namespace Ref = PaddleReference;

    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleRefStep, TFunction<bool()>, RunStep);

    // Open floor clear of the pads, the kickoff spots and the ball's parking place.
    constexpr double LaneY = -1400.0;
    const FVector BallParking(0.0, 2500.0, Ref::BallRadius);

    struct FRefWorld
    {
        UWorld* World = nullptr;
        APaddleGameMode* Game = nullptr;
        APaddleCar* Car = nullptr;
        APaddleBall* Ball = nullptr;
    };

    bool FindWorld(FAutomationTestBase& Test, FRefWorld& Out)
    {
        Out.World = AutomationCommon::GetAnyGameWorld();
        APlayerController* Player = Out.World ? Out.World->GetFirstPlayerController() : nullptr;
        Out.Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
        Out.Game = Out.World ? Out.World->GetAuthGameMode<APaddleGameMode>() : nullptr;
        Out.Ball = Out.Game ? Out.Game->GetBall() : nullptr;
        if (!Out.Car || !Out.Ball)
        {
            Test.AddError(TEXT("The reference scenarios need the practice car and ball"));
            return false;
        }
        return true;
    }

    // Inside a step: the car with its centre of mass at Mass, turned by Rotation, moving and spinning as given.
    void PlaceCar(APaddleCar& Car, const FVector& Mass, const FRotator& Rotation, const FVector& Velocity = FVector::ZeroVector,
        const FVector& Spin = FVector::ZeroVector)
    {
        const FQuat Turn = Rotation.Quaternion();
        Car.PlaceInStep(FTransform(Turn, Mass - Turn.RotateVector(APaddleCar::MassOffset())));
        if (PaddlePhysics::FBody* Body = Car.GetStepBody())
        {
            Body->SetV(Velocity);
            Body->SetW(Spin);
        }
    }

    void PlaceBall(APaddleBall& Ball, const FVector& Location, const FVector& Velocity = FVector::ZeroVector,
        const FVector& Spin = FVector::ZeroVector)
    {
        Ball.ResetInStep(Location);
        if (PaddlePhysics::FBody* Body = Ball.GetStepBody())
        {
            Body->SetV(Velocity);
            Body->SetW(Spin);
        }
    }

    // Queue the script, wait for its last step, then check the trace.
    void RunScript(FAutomationTestBase& Test, const FRefWorld& W, const TSharedRef<FPaddleScript>& Script,
        TFunction<void(const FPaddleScript&)> Check)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleRefStep(
            [&Test, W, Script, Check, bStarted = false, Began = 0.0]() mutable
            {
                if (!bStarted)
                {
                    W.Game->RunScript(Script);
                    bStarted = true;
                    Began = FPlatformTime::Seconds();
                    return false;
                }
                if (!Script->bDone)
                {
                    if (FPlatformTime::Seconds() - Began < 120.0) return false;
                    Test.AddError(TEXT("A scripted scenario never finished"));
                    return true;
                }
                Check(*Script);
                return true;
            }));
    }

    void Then(TFunction<void()> Action)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleRefStep([Action] { Action(); return true; }));
    }

    bool Near(double Value, double Expected, double Relative, double Absolute = 0.0)
    {
        return FMath::Abs(Value - Expected) <= FMath::Max(Absolute, FMath::Abs(Expected) * Relative);
    }

    FString Show(double Value, double Expected) { return FString::Printf(TEXT("%.3f, expected %.3f"), Value, Expected); }

    double ForwardSpeed(const FPaddleCarSnapshot& Car) { return Car.Velocity.Dot(Car.Rotation.GetForwardVector()); }

    FPaddleControls Idle() { return {}; }
}

bool FPaddleRefStep::Update()
{
    return RunStep();
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefBallTest, "PaddleLeague.Reference.Ball",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefBallTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;

    // Free flight: gravity, and drag keeping 97% of the speed per second (P03).
    {
        const FVector Start(0, 0, 1200);
        const FVector Velocity(1000, 300, 0);
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 120;
        Script->Setup = [Start, Velocity](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-2000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
            PlaceBall(Ball, Start, Velocity);
        };
        RunScript(*this, W, Script, [this, Start, Velocity](const FPaddleScript& S)
        {
            // The trace's first row is the state after the first step.
            const Ref::FFreeBall Expected = Ref::FreeBall(Start, Velocity, S.Trace.Num());
            const FPaddleTraceRow& Last = S.Trace.Last();
            TestTrue(FString::Printf(TEXT("Ball keeps 97%% of its horizontal speed after 1 s (%s)"), *Show(Last.BallVelocity.X, Expected.Velocity.X)),
                Near(Last.BallVelocity.X, Expected.Velocity.X, 0.0005));
            TestTrue(FString::Printf(TEXT("Ball falls under -650 cm/s^2 with drag (vz %s)"), *Show(Last.BallVelocity.Z, Expected.Velocity.Z)),
                Near(Last.BallVelocity.Z, Expected.Velocity.Z, 0.002));
            TestTrue(FString::Printf(TEXT("Ball's height after 1 s (%s)"), *Show(Last.BallPosition.Z, Expected.Position.Z)),
                Near(Last.BallPosition.Z, Expected.Position.Z, 0.0, 0.5));
            TestTrue(TEXT("A free ball keeps no spin it wasn't given"), Last.BallSpin.Size() < 1e-3);
        });
    }

    // Speed and spin limits after the solve, on the same step.
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 2;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-2000, LaneY, 900), FRotator::ZeroRotator, FVector(3000, 0, 0), FVector(0, 0, 9));
            PlaceBall(Ball, FVector(0, 0, 1200), FVector(8000, 0, 0), FVector(0, 0, 10));
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            const FPaddleTraceRow& Row = S.Trace[0];
            TestTrue(FString::Printf(TEXT("Ball speed is capped at 6000 (%s)"), *Show(Row.BallVelocity.Size(), Ref::BallMaxSpeed)),
                Near(Row.BallVelocity.Size(), Ref::BallMaxSpeed, 0.0, 0.01));
            TestTrue(FString::Printf(TEXT("Ball spin is capped at 6 rad/s (%s)"), *Show(Row.BallSpin.Size(), Ref::BallMaxSpin)),
                Near(Row.BallSpin.Size(), Ref::BallMaxSpin, 0.0, 1e-4));
            TestTrue(FString::Printf(TEXT("Car speed is capped at 2300 (%s)"), *Show(Row.Car.Velocity.Size(), Ref::CarMaxSpeed)),
                Near(Row.Car.Velocity.Size(), Ref::CarMaxSpeed, 0.0, 0.01));
            TestTrue(FString::Printf(TEXT("Car spin is capped at 5.5 rad/s (%s)"), *Show(Row.Car.Spin.Size(), Ref::CarMaxSpin)),
                Near(Row.Car.Spin.Size(), Ref::CarMaxSpin, 0.0, 1e-4));
        });
    }

    // A drop onto the floor rebounds with restitution 0.6 (the higher of 0.6 and the court's 0.3).
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 200;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-2000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
            PlaceBall(Ball, FVector(0, 0, 600));
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            int32 Bounce = INDEX_NONE;
            for (int32 Index = 1; Index < S.Trace.Num(); ++Index)
            {
                if (S.Trace[Index - 1].BallVelocity.Z < 0.0 && S.Trace[Index].BallVelocity.Z > 0.0)
                {
                    Bounce = Index;
                    break;
                }
            }
            if (!TestTrue(TEXT("The dropped ball bounces"), Bounce != INDEX_NONE)) return;
            // Before the bounce, one more step of gravity; after it, the rebound less one step of gravity.
            const double In = -(S.Trace[Bounce - 1].BallVelocity.Z + Ref::Gravity * Ref::Tick);
            const double Out = S.Trace[Bounce].BallVelocity.Z - Ref::Gravity * Ref::Tick;
            AddInfo(FString::Printf(TEXT("Ball bounce in %.1f out %.1f ratio %.3f at step %d"), In, Out, Out / In, Bounce));
            TestTrue(FString::Printf(TEXT("Rebound keeps 60%% of the impact speed (%.3f)"), Out / In), Near(Out / In, Ref::BallRestitution, 0.05));
            TestTrue(TEXT("The ball doesn't sink into the floor"), S.Trace[Bounce].BallPosition.Z > Ref::BallRadius - 3.0);
        });
    }

    // Independent RocketSim c2baacb plane rebounds, including opposite spin.
    // Compare each exit at the event itself so accumulated timing drift is visible separately.
    for (double Spin : {-5., 5.})
    for (bool bWall : {false, true})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = bWall ? 20 : 400;
        Script->Setup = [Spin, bWall](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-2000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
            if (bWall) PlaceBall(Ball, FVector(0, 3700, 1000), FVector(750, 4200, 0), FVector(0, 0, Spin));
            else PlaceBall(Ball, FVector(0, LaneY, 500), FVector(1300, 0, -500), FVector(0, Spin, 0));
        };
        RunScript(*this, W, Script, [this, Spin, bWall](const FPaddleScript& S)
        {
            const FVector Normal = bWall ? -FVector::RightVector : FVector::UpVector;
            const FVector Wall(Spin < 0 ? 404. : 664.71, -2513.61, -38.65);
            const FVector FloorExits[] = {
                {Spin < 0 ? 786.22 : 1042.11, 0, 523.22},
                {Spin < 0 ? 691.17 : 865.21, 0, 310.04},
                {Spin < 0 ? 635.92 : 756.66, 0, 184.47}
            };
            const int32 Count = bWall ? 1 : 3;
            int32 Bounce = 0;
            for (int32 I = 1; I < S.Trace.Num() && Bounce < Count; ++I)
            {
                const FVector V = S.Trace[I].BallVelocity;
                if (S.Trace[I - 1].BallVelocity.Dot(Normal) >= 0. || V.Dot(Normal) <= 0.) continue;
                const FVector Target = bWall ? Wall : FloorExits[Bounce];
                const FString Label = FString::Printf(TEXT("%s spin %.0f rebound %d at tick %d got %s expected %s"),
                    bWall ? TEXT("Wall") : TEXT("Floor"), Spin, Bounce + 1, I, *V.ToCompactString(), *Target.ToCompactString());
                AddInfo(Label);
                if (!Bounce) TestTrue(Label + TEXT(" timing"), FMath::Abs(I - (bWall ? 9 : 71)) <= 1);
                TestTrue(Label + TEXT(" velocity"), (V - Target).Size() <= Target.Size() * .02);
                ++Bounce;
            }
            TestEqual(TEXT("All expected rebounds occurred"), Bounce, Count);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefRestTest, "PaddleLeague.Reference.CarAtRest",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefRestTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;

    // Mass properties straight from the solver: 180 kg, centre of mass behind and below the box centre, and the
    // box's own inertia about it (no parallel-axis shift for the offset, as in the reference).
    auto Mass = MakeShared<FVector>();
    auto Inertia = MakeShared<FVector>();
    auto Center = MakeShared<FVector>();
    auto Script = MakeShared<FPaddleScript>();
    Script->Steps = 240;
    Script->Setup = [Mass, Inertia, Center](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
    {
        PlaceCar(Car, FVector(0, LaneY, Ref::CarRestHeight + 2.0), FRotator::ZeroRotator);
        PlaceBall(Ball, BallParking);
        if (const PaddlePhysics::FBody* Body = Car.GetStepBody())
        {
            *Mass = FVector(Body->M(), 0, 0);
            *Inertia = FVector(Body->I());
            *Center = FVector(Body->CenterOfMass());
        }
    };
    RunScript(*this, W, Script, [this, Mass, Inertia, Center](const FPaddleScript& S)
    {
        TestTrue(FString::Printf(TEXT("Car mass is 180 kg (%.2f)"), Mass->X), Near(Mass->X, 180.0, 0.0, 0.01));
        TestTrue(FString::Printf(TEXT("Centre of mass is 13.8757 behind and 20.755 below the box centre (%s)"), *Center->ToString()),
            Center->Equals(APaddleCar::MassOffset(), 0.01));
        // Chaos may store the principal axes in any order; the box's axes are its principal axes.
        TArray<double> Got = {Inertia->X, Inertia->Y, Inertia->Z};
        TArray<double> Want = {Ref::InertiaRoll, Ref::InertiaPitch, Ref::InertiaYaw};
        Got.Sort();
        Want.Sort();
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            TestTrue(FString::Printf(TEXT("Principal inertia %d (%s)"), Axis, *Show(Got[Axis], Want[Axis])), Near(Got[Axis], Want[Axis], 0.01));
        }

        const FPaddleCarSnapshot& Rest = S.Trace.Last().Car;
        const double Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Rest.Rotation.GetForwardVector().Z, -1.0, 1.0)));
        AddInfo(FString::Printf(TEXT("Car at rest: centre of mass %.3f, pitch %.3f degrees, %d wheels"), Rest.Position.Z, Pitch, Rest.WheelContacts));
        TestEqual(TEXT("All four wheels touch at rest"), Rest.WheelContacts, 4);
        TestTrue(TEXT("The car counts as on the ground"), Rest.bOnGround);
        TestTrue(FString::Printf(TEXT("Rest height near the reference's 17 (analytic %.2f; %s)"), Ref::RestHeightEstimate, *Show(Rest.Position.Z, Ref::CarRestHeight)),
            Near(Rest.Position.Z, Ref::RestHeightEstimate, 0.0, 0.3));
        TestTrue(FString::Printf(TEXT("Rest pitch from the spring loads (analytic; %s)"), *Show(Pitch, Ref::RestPitchDegrees)),
            Near(Pitch, Ref::RestPitchDegrees, 0.0, 0.2));
        TestTrue(TEXT("The car stays put"), Rest.Velocity.Size() < 0.5 && FMath::Abs(Rest.Position.X) < 1.0);
    });
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefDriveTest, "PaddleLeague.Reference.DriveBrakeBoost",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefDriveTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    const auto Settle = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
    {
        PlaceCar(Car, FVector(-3000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
        PlaceBall(Ball, BallParking);
    };

    // Full throttle from rest on flat ground (P05).
    for (const bool bBoost : {false, true})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 120;
        Script->Setup = Settle;
        Script->Player = [bBoost](int64, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = 1.0;
            Controls.bBoost = bBoost;
            return Controls;
        };
        RunScript(*this, W, Script, [this, bBoost](const FPaddleScript& S)
        {
            const TArray<double> Expected = Ref::ThrottleRun(S.Trace.Num(), bBoost ? Ref::BoostGround : 0.0);
            for (const int32 Row : {29, 59, 119})
            {
                const double Speed = ForwardSpeed(S.Trace[Row].Car);
                TestTrue(FString::Printf(TEXT("%s speed after %d steps (analytic; %s)"), bBoost ? TEXT("Boost") : TEXT("Throttle"), Row + 1,
                    *Show(Speed, Expected[Row])), Near(Speed, Expected[Row], 0.02, 2.0));
            }
            if (bBoost)
            {
                // A spawn charge of 33 1/3 lasts one second at 33 1/3 per second.
                int32 Boosting = 0;
                for (const FPaddleTraceRow& Row : S.Trace) Boosting += Row.Car.bBoosting;
                TestTrue(FString::Printf(TEXT("The spawn charge boosts for 120 steps (%d)"), Boosting), FMath::Abs(Boosting - 120) <= 1);
                TestTrue(TEXT("The tank is empty after one second"), S.Trace.Last().Car.Boost < 0.01);
            }
            TestTrue(TEXT("Driving straight keeps the car on its wheels"), S.Trace.Last().Car.WheelContacts == 4);
        });
    }

    // Braking and coasting from 1000 cm/s: 3500 and 525 cm/s^2 once the wheels have their settings.
    for (const bool bBrake : {true, false})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 20;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-3000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator, FVector(1000, 0, 0));
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [bBrake](int64, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = bBrake ? -1.0 : 0.0;
            return Controls;
        };
        RunScript(*this, W, Script, [this, bBrake](const FPaddleScript& S)
        {
            const double Loss = ForwardSpeed(S.Trace[5].Car) - ForwardSpeed(S.Trace[15].Car);
            const double Expected = (bBrake ? Ref::BrakeDeceleration : Ref::BrakeDeceleration * Ref::CoastingBrake) * 10.0 * Ref::Tick;
            TestTrue(FString::Printf(TEXT("%s takes off the reference rate over 10 steps (%s)"), bBrake ? TEXT("Braking") : TEXT("Coasting"),
                *Show(Loss, Expected)), Near(Loss, Expected, 0.02, 0.5));
        });
    }

    // Boost in the air: 3175/3 cm/s^2 along the nose, no throttle.
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 30;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-3000, LaneY, 1000), FRotator::ZeroRotator);
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [](int64, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.bBoost = true;
            return Controls;
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            const double Gain = S.Trace[20].Car.Velocity.X - S.Trace[10].Car.Velocity.X;
            const double Fall = S.Trace[20].Car.Velocity.Z - S.Trace[10].Car.Velocity.Z;
            TestTrue(FString::Printf(TEXT("Air boost over 10 steps (%s)"), *Show(Gain, Ref::BoostAir * 10.0 * Ref::Tick)),
                Near(Gain, Ref::BoostAir * 10.0 * Ref::Tick, 0.01));
            TestTrue(FString::Printf(TEXT("Gravity in free flight over 10 steps (%s)"), *Show(Fall, Ref::Gravity * 10.0 * Ref::Tick)),
                Near(Fall, Ref::Gravity * 10.0 * Ref::Tick, 0.01));
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefTurnTest, "PaddleLeague.Reference.Turning",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefTurnTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    // Full steering at 1400 cm/s, where the motor holds the speed: with grip, then powersliding.
    constexpr double Speed = 1400.0;
    auto Results = MakeShared<TArray<double>>();
    for (const bool bSlide : {false, true})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 150;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-1500, -2500, Ref::CarRestHeight), FRotator::ZeroRotator, FVector(Speed, 0, 0));
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [bSlide](int64, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = 1.0;
            Controls.Steering = 1.0;
            Controls.bPowerslide = bSlide;
            return Controls;
        };
        RunScript(*this, W, Script, [this, bSlide, Results](const FPaddleScript& S)
        {
            const FPaddleCarSnapshot& Early = S.Trace[59].Car;
            const FPaddleCarSnapshot& Late = S.Trace[119].Car;
            const double Yaw = FMath::RadiansToDegrees(Early.Rotation.GetForwardVector().HeadingAngle());
            const double Rate = Late.Spin.Z;
            const double Ground = FVector(Late.Velocity.X, Late.Velocity.Y, 0.0).Size();
            const double Slip = FMath::Abs(Late.Velocity.Dot(Late.Rotation.GetRightVector()));
            AddInfo(FString::Printf(TEXT("Turn %s: heading %.1f deg after 0.5 s, yaw rate %.3f rad/s at 1 s, speed %.0f, side slip %.0f"),
                bSlide ? TEXT("powerslide") : TEXT("grip"), Yaw, Rate, Ground, Slip));
            Results->Add(Rate);
            Results->Add(Yaw);
            if (!bSlide)
            {
                // A wheel that doesn't slip turns the car at v tan(steer) / wheelbase. Tyres slip a little.
                const double Kinematic = Ground * FMath::Tan(Ref::SteerAngle(Ground)) / Ref::Wheelbase;
                TestTrue(FString::Printf(TEXT("Grip turn near the no-slip rate (analytic; %s)"), *Show(Rate, Kinematic)), Near(Rate, Kinematic, 0.15));
                TestTrue(FString::Printf(TEXT("Grip turn keeps the tyres gripping (side slip %.0f cm/s)"), Slip), Slip < 150.0);
                TestEqual(TEXT("Grip turn stays on four wheels"), Late.WheelContacts, 4);
            }
            else
            {
                TestTrue(FString::Printf(TEXT("Powerslide turns faster than grip (%.1f vs %.1f degrees after 0.5 s)"), Yaw, (*Results)[1]), Yaw > (*Results)[1] + 5.0);
                TestTrue(FString::Printf(TEXT("Powerslide slides (side slip %.0f cm/s)"), Slip), Slip > 150.0);
                TestTrue(TEXT("Handbrake is fully on"), Late.Handbrake > 0.999);
            }
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefReversalTest, "PaddleLeague.Reference.TurnReversal",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefReversalTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    // Full left, then full right at the flip step, from four speeds, with grip and powersliding. The steer angle
    // follows the input at once in both models, so any delay comes from the chassis and tyres.
    constexpr int64 Flip = 90, Steps = 210;
    for (const double Speed : {500.0, 1000.0, 1500.0, 2300.0})
    {
        for (const bool bSlide : {false, true})
        {
            auto Script = MakeShared<FPaddleScript>();
            Script->Steps = Steps;
            Script->Setup = [Speed](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
            {
                PlaceCar(Car, FVector(-3000, 0, Ref::CarRestHeight), FRotator::ZeroRotator, FVector(Speed, 0, 0));
                PlaceBall(Ball, BallParking);
            };
            Script->Player = [Speed, bSlide](int64 Step, const FPaddleTraceRow*)
            {
                FPaddleControls Controls;
                Controls.Throttle = Speed > 1500.0 ? 1.0 : Speed / 1500.0;
                Controls.bBoost = Speed > 2000.0;
                Controls.Steering = Step < Flip ? -1.0 : 1.0;
                Controls.bPowerslide = bSlide;
                return Controls;
            };
            RunScript(*this, W, Script, [this, Speed, bSlide](const FPaddleScript& S)
            {
                const double Before = S.Trace[Flip - 1].Car.Spin.Z;
                const double After = S.Trace[Steps - 1].Car.Spin.Z;
                int64 Cross = INDEX_NONE, Settled = INDEX_NONE;
                for (int64 Step = Flip; Step < Steps; ++Step)
                {
                    const double Rate = S.Trace[Step].Car.Spin.Z * FMath::Sign(After);
                    if (Cross == INDEX_NONE && Rate > 0.0) Cross = Step;
                    if (Settled == INDEX_NONE && Rate >= 0.9 * FMath::Abs(After)) Settled = Step;
                }
                const auto Ms = [](int64 Step) { return Step == INDEX_NONE ? -1.0 : (Step - Flip + 1) * Ref::Tick * 1000.0; };
                const FString Case = FString::Printf(TEXT("%s at %.0f cm/s"), bSlide ? TEXT("powerslide") : TEXT("grip"), Speed);
                AddInfo(FString::Printf(TEXT("Reversal %s: yaw rate %.2f -> %.2f rad/s, zero after %.0f ms, 90%% after %.0f ms"),
                    *Case, Before, After, Ms(Cross), Ms(Settled)));
                // Powerslides keep a tenth of the lateral grip, so they carry their spin far longer. Only log them.
                if (bSlide) return;
                // A guard against input or solver lag creeping in. RocketSim cannot run here; see PhysicsComparison.md.
                TestTrue(FString::Printf(TEXT("Reversal %s crosses zero within 75 ms (%.0f)"), *Case, Ms(Cross)),
                    Cross != INDEX_NONE && Ms(Cross) <= 75.0);
                TestTrue(FString::Printf(TEXT("Reversal %s reaches 90%% of the new yaw rate within 260 ms (%.0f)"), *Case, Ms(Settled)),
                    Settled != INDEX_NONE && Ms(Settled) <= 260.0);
            });
        }
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefJumpTest, "PaddleLeague.Reference.Jumps",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefJumpTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    constexpr int64 JumpAt = 60;
    const auto Settle = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
    {
        PlaceCar(Car, FVector(0, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
        PlaceBall(Ball, BallParking);
    };

    // A full jump, held, then a second neutral press.
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 140;
        Script->Setup = Settle;
        Script->Player = [](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.bJumpHeld = (Step >= JumpAt && Step < JumpAt + 30) || Step == JumpAt + 60;
            return Controls;
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            const auto Vz = [&S](int64 Row) { return S.Trace[Row].Car.Velocity.Z; };
            // The press step: the impulse plus the early hold at 62%; the springs still carry the car's weight.
            const double Launch = Vz(JumpAt) - Vz(JumpAt - 1);
            const double Expected = Ref::JumpImpulse + Ref::JumpAcceleration * Ref::JumpEarlyScale * Ref::Tick;
            TestTrue(FString::Printf(TEXT("Jump press adds the impulse and the early hold (analytic; %s)"), *Show(Launch, Expected)),
                Near(Launch, Expected, 0.02));
            TestTrue(TEXT("The car is jumping"), S.Trace[JumpAt].Car.bJumping);
            // Off the ground and still holding: the full hold less gravity.
            const double Hold = Vz(JumpAt + 18) - Vz(JumpAt + 10);
            const double HoldExpected = (Ref::JumpAcceleration + Ref::Gravity) * 8.0 * Ref::Tick;
            TestTrue(FString::Printf(TEXT("Held jump accelerates at 1458 - 650 cm/s^2 (%s)"), *Show(Hold, HoldExpected)), Near(Hold, HoldExpected, 0.01));
            TestEqual(TEXT("Wheels are off the ground while the jump is held"), S.Trace[JumpAt + 10].Car.WheelContacts, 0);
            // The hold ends at 0.2 s (24 steps).
            int32 HeldSteps = 0;
            for (int64 Row = JumpAt; Row < JumpAt + 40; ++Row) HeldSteps += S.Trace[Row].Car.bJumping;
            TestTrue(FString::Printf(TEXT("The jump holds for 24 steps (%d)"), HeldSteps), FMath::Abs(HeldSteps - 24) <= 1);
            const double Coast = Vz(JumpAt + 50) - Vz(JumpAt + 40);
            TestTrue(FString::Printf(TEXT("After the jump only gravity acts (%s)"), *Show(Coast, Ref::Gravity * 10.0 * Ref::Tick)),
                Near(Coast, Ref::Gravity * 10.0 * Ref::Tick, 0.01));
            // The second press: the impulse along the car's up axis.
            const int64 Second = JumpAt + 60;
            const double Double = Vz(Second) - Vz(Second - 1) - Ref::Gravity * Ref::Tick;
            const double DoubleExpected = Ref::JumpImpulse * S.Trace[Second - 1].Car.Rotation.GetUpVector().Z;
            TestTrue(FString::Printf(TEXT("A neutral second press is a double jump (%s)"), *Show(Double, DoubleExpected)), Near(Double, DoubleExpected, 0.02));
            TestTrue(TEXT("The double jump is spent"), S.Trace[Second].Car.bHasDoubleJumped && !S.Trace[Second].Car.bHasFlipped);
        });
    }

    // The second-jump window: 1.25 s after the jump stops, measured from the step the press lands on. The car is
    // given a tall climb so it is still in the air.
    for (const int32 Late : {0, 1})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 260;
        Script->Setup = Settle;
        auto PressedAt = MakeShared<int64>(-1);
        Script->Act = [](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall&)
        {
            if (Step == JumpAt + 5)
            {
                if (PaddlePhysics::FBody* Body = Car.GetStepBody()) PaddlePhysics::AddVelocity(*Body, FVector(0, 0, 700));
            }
        };
        Script->Player = [Late, PressedAt](int64 Step, const FPaddleTraceRow* Last)
        {
            FPaddleControls Controls;
            Controls.bJumpHeld = Step == JumpAt;
            // This step adds one more tick to the time since the jump before it checks the window. Exactly 1.25 s
            // depends on rounding (the reference sums floats), so the check is one tick either side of it.
            const double Target = Ref::DoubleJumpWindow + (Late ? Ref::Tick : -Ref::Tick);
            if (Last && *PressedAt < 0 && Step > JumpAt + 10 && FMath::Abs(Last->Car.AirTimeSinceJump + Ref::Tick - Target) < Ref::Tick * 0.5)
            {
                *PressedAt = Step;
                Controls.bJumpHeld = true;
            }
            return Controls;
        };
        RunScript(*this, W, Script, [this, Late, PressedAt](const FPaddleScript& S)
        {
            if (!TestTrue(TEXT("The window test pressed"), *PressedAt > 0 && *PressedAt < S.Trace.Num())) return;
            const FPaddleCarSnapshot& After = S.Trace[*PressedAt].Car;
            AddInfo(FString::Printf(TEXT("Second press at %.4f s after the jump, wheels %d"), S.Trace[*PressedAt - 1].Car.AirTimeSinceJump + Ref::Tick, After.WheelContacts));
            TestEqual(Late ? TEXT("A step past 1.25 s there is no double jump") : TEXT("A step before 1.25 s the double jump works"),
                After.bHasDoubleJumped, Late == 0);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefAirTest, "PaddleLeague.Reference.AirControl",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefAirTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    struct FAxis
    {
        const TCHAR* Name;
        FPaddleControls Controls;
        double Torque;
        double Damping;
    };
    FPaddleControls Pitch, Yaw, Roll;
    Pitch.Pitch = 1.0;
    Yaw.Steering = 1.0;
    Roll.Roll = 1.0;
    const FAxis Axes[] = {{TEXT("Pitch"), Pitch, Ref::AirTorquePitch, Ref::AirDampPitch}, {TEXT("Yaw"), Yaw, Ref::AirTorqueYaw, Ref::AirDampYaw},
        {TEXT("Roll"), Roll, Ref::AirTorqueRoll, Ref::AirDampRoll}};
    for (const FAxis& Axis : Axes)
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 240;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(0, LaneY, 1300), FRotator::ZeroRotator);
            PlaceBall(Ball, BallParking);
        };
        // Keep the car high: it may fall, but it never lands in this script.
        Script->Act = [](int64, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall&)
        {
            if (PaddlePhysics::FBody* Body = Car.GetStepBody()) Body->SetV(FVector::ZeroVector);
        };
        const FPaddleControls Held = Axis.Controls;
        Script->Player = [Held](int64 Step, const FPaddleTraceRow*) { return Step < 120 ? Held : FPaddleControls(); };
        RunScript(*this, W, Script, [this, Axis](const FPaddleScript& S)
        {
            // The local axes: pitch turns about minus right, yaw about up, roll about minus forward.
            const auto Rate = [&](int64 Row)
            {
                const FPaddleCarSnapshot& Car = S.Trace[Row].Car;
                const FVector Spin = Car.Rotation.UnrotateVector(Car.Spin);
                return Axis.Name[0] == 'P' ? -Spin.Y : (Axis.Name[0] == 'Y' ? Spin.Z : -Spin.X);
            };
            const double First = Rate(0);
            const double Expected = Axis.Torque * Ref::TorqueScale * Ref::Tick;
            TestTrue(FString::Printf(TEXT("%s: first step of full input (%s)"), Axis.Name, *Show(First, Expected)), Near(First, Expected, 0.01));
            // Held long enough to settle: pitch and yaw aren't damped while held, so they run into the 5.5 cap;
            // roll is always damped, settling at 400/50 = 8 rad/s, also above the cap.
            double Peak = 0.0;
            for (int64 Row = 0; Row < 120; ++Row) Peak = FMath::Max(Peak, S.Trace[Row].Car.Spin.Size());
            TestTrue(FString::Printf(TEXT("%s: the spin stops at 5.5 rad/s (%.4f)"), Axis.Name, Peak), Near(Peak, Ref::CarMaxSpin, 0.0, 0.01));
            // Let go: the axis's damping alone, per step w *= 1 - d * scale * dt.
            const double Start = Rate(129);
            const double End = Rate(149);
            const double Decay = FMath::Pow(1.0 - Axis.Damping * Ref::TorqueScale * Ref::Tick, 20.0);
            TestTrue(FString::Printf(TEXT("%s: released spin decays with damping %.0f (%s)"), Axis.Name, Axis.Damping, *Show(End / Start, Decay)),
                Near(End / Start, Decay, 0.01));
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefDodgeTest, "PaddleLeague.Reference.Dodges",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefDodgeTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    constexpr int64 JumpAt = 60;
    constexpr int64 DodgeAt = 72;
    struct FDodge
    {
        const TCHAR* Name;
        double Pitch;
        double Steer;
        double Speed;
    };
    const FDodge Dodges[] = {{TEXT("Forward"), -1, 0, 0}, {TEXT("Backward"), 1, 0, 0}, {TEXT("Right"), 0, 1, 0}, {TEXT("Diagonal"), -1, 1, 0},
        {TEXT("Forward at speed"), -1, 0, 1150}, {TEXT("Backward at speed"), 1, 0, 1150}, {TEXT("Right at speed"), 0, 1, 1150},
        {TEXT("Stall"), 0, 0.3, 0}};
    for (const FDodge& Dodge : Dodges)
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = DodgeAt + 60;
        Script->Setup = [Dodge](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-2500, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
            PlaceBall(Ball, BallParking);
        };
        Script->Act = [Dodge](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall&)
        {
            // Get up to speed just before the jump, so the dodge sees it.
            if (Step == JumpAt - 1 && Dodge.Speed > 0.0)
            {
                if (PaddlePhysics::FBody* Body = Car.GetStepBody()) PaddlePhysics::AddVelocity(*Body, FVector(Dodge.Speed, 0, 0));
            }
        };
        Script->Player = [Dodge](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.bJumpHeld = Step == JumpAt || Step == DodgeAt;
            if (Step == DodgeAt)
            {
                Controls.Pitch = Dodge.Pitch;
                Controls.Steering = Dodge.Steer;
            }
            return Controls;
        };
        RunScript(*this, W, Script, [this, Dodge](const FPaddleScript& S)
        {
            const FPaddleCarSnapshot& Before = S.Trace[DodgeAt - 1].Car;
            const FPaddleCarSnapshot& After = S.Trace[DodgeAt].Car;
            const FVector Change = After.Velocity - Before.Velocity;
            if (Dodge.Steer == 0.3)
            {
                TestTrue(TEXT("Stall: a small input below the 0.5 dead zone is a double jump"), After.bHasDoubleJumped && !After.bHasFlipped);
                return;
            }
            TestTrue(FString::Printf(TEXT("%s: the press is a dodge"), Dodge.Name), After.bHasFlipped && After.bFlipping);
            // Expected kick (CarState::_UpdateDoubleJumpOrFlip), from the forward speed at the start of the step.
            const FVector Heading = Before.Rotation.GetForwardVector().GetSafeNormal2D();
            const FVector Side(-Heading.Y, Heading.X, 0.0);
            const double Forward = ForwardSpeed(Before);
            const double Ratio = FMath::Abs(Forward) / Ref::CarMaxSpeed;
            FVector2D Direction = FVector2D(-Dodge.Pitch, Dodge.Steer).GetSafeNormal();
            const bool bBackwards = FMath::Abs(Forward) < 100.0 ? Direction.X < 0.0 : (Direction.X >= 0.0) != (Forward >= 0.0);
            FVector2D Kick = Direction * Ref::FlipImpulse;
            Kick.X *= ((bBackwards ? Ref::FlipBackwardMaxSpeedScale : 1.0) - 1.0) * Ratio + 1.0;
            Kick.Y *= (Ref::FlipSideMaxSpeedScale - 1.0) * Ratio + 1.0;
            if (bBackwards) Kick.X *= Ref::FlipBackwardScale;
            const FVector Expected = Heading * Kick.X + Side * Kick.Y;
            const FVector Horizontal(Change.X, Change.Y, 0.0);
            AddInfo(FString::Printf(TEXT("%s: speed %.0f kick %s expected %s"), Dodge.Name, Forward, *Horizontal.ToCompactString(), *Expected.ToCompactString()));
            TestTrue(FString::Printf(TEXT("%s: kick size (%s)"), Dodge.Name, *Show(Horizontal.Size(), Expected.Size())), Near(Horizontal.Size(), Expected.Size(), 0.02, 2.0));
            const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Horizontal.GetSafeNormal().Dot(Expected.GetSafeNormal()), -1.0, 1.0)));
            TestTrue(FString::Printf(TEXT("%s: kick direction within 2 degrees (%.2f)"), Dodge.Name, Angle), Angle < 2.0);
            // A dodge rotates at the cap within a few steps, about the axis it names.
            const FPaddleCarSnapshot& Turning = S.Trace[DodgeAt + 10].Car;
            const FVector Local = Turning.Rotation.UnrotateVector(Turning.Spin);
            TestTrue(FString::Printf(TEXT("%s: spins at 5.5 rad/s (%.3f)"), Dodge.Name, Turning.Spin.Size()), Near(Turning.Spin.Size(), Ref::CarMaxSpin, 0.0, 0.05));
            if (Dodge.Steer == 0.0)
            {
                TestTrue(FString::Printf(TEXT("%s: turns about the right axis (%s)"), Dodge.Name, *Local.ToCompactString()),
                    FMath::Abs(Local.Y) > 0.98 * Local.Size() && FMath::Sign(Local.Y) == FMath::Sign(-Dodge.Pitch));
            }
            // Vertical damping 0.15–0.21 s after the dodge: per step vz *= 0.65 before gravity.
            const double Damped = S.Trace[DodgeAt + 20].Car.Velocity.Z;
            const double DampedExpected = S.Trace[DodgeAt + 19].Car.Velocity.Z * (1.0 - Ref::FlipZDamp) + Ref::Gravity * Ref::Tick;
            TestTrue(FString::Printf(TEXT("%s: vertical speed is damped mid-dodge (%s)"), Dodge.Name, *Show(Damped, DampedExpected)),
                Near(Damped, DampedExpected, 0.0, 0.5));
        });
    }

    // Flip reset: spend the dodge, touch a ball with all four wheels upside down, and dodge again.
    {
        const FVector Pin(-2000, LaneY, 900);
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 160;
        Script->Setup = [Pin](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-2500, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
            PlaceBall(Ball, Pin);
        };
        constexpr int64 Touch = 110;
        Script->Act = [Pin](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            if (PaddlePhysics::FBody* BallBody = Ball.GetStepBody()) PaddlePhysics::Teleport(*BallBody, FTransform(Pin));
            if (Step == Touch)
            {
                // Upside down below the ball, wheels up, the ball's surface inside every wheel's ray.
                const FQuat Turn = FRotator(0, 0, 180).Quaternion();
                const FVector Mass = Pin - FVector(8.75, 0, 95.0);
                if (PaddlePhysics::FBody* Body = Car.GetStepBody())
                {
                    PaddlePhysics::Teleport(*Body, FTransform(Turn, Mass - Turn.RotateVector(APaddleCar::MassOffset())));
                }
            }
            // Then away from the ball, so the wheels leave it before the second dodge.
            if (Step == Touch + 2)
            {
                if (PaddlePhysics::FBody* Body = Car.GetStepBody()) Body->SetV(FVector(0, 0, -400));
            }
        };
        Script->Player = [](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.bJumpHeld = Step == JumpAt || Step == DodgeAt || Step == Touch + 15;
            if (Step == DodgeAt || Step == Touch + 15) Controls.Pitch = -1.0;
            return Controls;
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            TestTrue(TEXT("Flip reset: the first dodge is spent"), S.Trace[Touch - 1].Car.bHasFlipped);
            const FPaddleCarSnapshot& Reset = S.Trace[Touch].Car;
            AddInfo(FString::Printf(TEXT("Flip reset touch: %d wheels on the ball"), Reset.WheelContacts));
            TestTrue(TEXT("Flip reset: all four wheels touch the ball"), Reset.WheelContacts == 4 && Reset.bOnGround);
            TestTrue(TEXT("Flip reset: the dodge is back after the touch"), !S.Trace[Touch].Car.bHasFlipped && !S.Trace[Touch + 14].Car.bHasFlipped);
            TestTrue(TEXT("Reset notice is earned once and decays"), S.Trace[Touch-1].Car.ResetNotice == 0 &&
                Reset.ResetNotice == 1 && S.Trace[Touch+1].Car.ResetNotice < 1 && S.Trace[Touch+15].Car.ResetNotice > 0);
            TestTrue(TEXT("Flip availability tracks both dodges"), !S.Trace[Touch-1].Car.bFlipAvailable &&
                S.Trace[Touch+14].Car.bFlipAvailable && !S.Trace[Touch+15].Car.bFlipAvailable);
            TestEqual(TEXT("Flip reset: the wheels have left the ball"), S.Trace[Touch + 14].Car.WheelContacts, 0);
            TestTrue(TEXT("Flip reset: the restored dodge works"), S.Trace[Touch + 15].Car.bHasFlipped);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefSupersonicTest, "PaddleLeague.Reference.SupersonicState",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefSupersonicTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    // The speed each step, set before the step (held level in the air), and whether the car should be supersonic
    // after it: in from 2200, kept down to 2100 for the first second, then 2200 again.
    struct FPhase
    {
        int64 Until;
        double Speed;
    };
    const TArray<FPhase> Profile = {{20, 2150}, {40, 2250}, {70, 2150}, {90, 2050}, {100, 2250}, {260, 2150}, {280, 2250}};
    auto Script = MakeShared<FPaddleScript>();
    Script->Steps = 280;
    Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
    {
        PlaceCar(Car, FVector(-4000, LaneY, 1400), FRotator::ZeroRotator);
        PlaceBall(Ball, BallParking);
    };
    Script->Act = [Profile](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall&)
    {
        double Speed = 0.0;
        for (const FPhase& Phase : Profile)
        {
            if (Step < Phase.Until)
            {
                Speed = Phase.Speed;
                break;
            }
        }
        if (PaddlePhysics::FBody* Body = Car.GetStepBody())
        {
            Body->SetV(FVector(Speed, 0, 0));
            Body->SetW(FVector::ZeroVector);
            PaddlePhysics::Teleport(*Body, FTransform(FVector(-4000 + Step * 0.0, LaneY, 1400)));
            Body->SetV(FVector(Speed, 0, 0));
        }
    };
    RunScript(*this, W, Script, [this](const FPaddleScript& S)
    {
        // The reference's rule, run over the same speeds.
        bool bState = false;
        double Time = 0.0;
        int32 Misses = 0;
        for (const FPaddleTraceRow& Row : S.Trace)
        {
            const double Speed = Row.Car.Velocity.Size();
            bState = bState && Time < Ref::SupersonicMaintainTime ? Speed >= Ref::SupersonicMaintain : Speed >= Ref::SupersonicStart;
            Time = bState ? Time + Ref::Tick : 0.0;
            if (Row.Car.bSupersonic != bState) ++Misses;
        }
        TestEqual(TEXT("Supersonic state follows the reference rule step by step"), Misses, 0);
        TestTrue(TEXT("Dipping to 2150 within the first second keeps supersonic"), S.Trace[50].Car.bSupersonic);
        TestTrue(TEXT("Dropping to 2050 ends it"), !S.Trace[80].Car.bSupersonic);
        TestTrue(TEXT("After a second, 2150 is no longer enough"), !S.Trace[255].Car.bSupersonic);
    });
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefRecoveryTest, "PaddleLeague.Reference.Recovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefRecoveryTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;

    // Upside down on the floor, a jump press turns the car back over (auto-flip): 200 cm/s away from the floor and
    // a roll for 0.4 s, no jump.
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 300;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(0, LaneY, 45), FRotator(0, 0, 180));
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.bJumpHeld = Step == 120;
            return Controls;
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            const FPaddleCarSnapshot& Down = S.Trace[119].Car;
            TestTrue(TEXT("Auto-flip: the car lies on its roof"), Down.Rotation.GetUpVector().Z < -0.95 && Down.WheelContacts == 0);
            const double Lift = S.Trace[120].Car.Velocity.Z - Down.Velocity.Z;
            TestTrue(FString::Printf(TEXT("Auto-flip: 200 cm/s off the floor (%.1f)"), Lift), Lift > 150.0 && Lift < 260.0);
            TestTrue(TEXT("Auto-flip: the press starts it"), S.Trace[120].Car.bAutoFlipping && !S.Trace[120].Car.bJumping);
            const FPaddleCarSnapshot& Up = S.Trace.Last().Car;
            TestTrue(FString::Printf(TEXT("Auto-flip: back on its wheels (up %.2f, %d wheels)"), Up.Rotation.GetUpVector().Z, Up.WheelContacts),
                Up.Rotation.GetUpVector().Z > 0.95 && Up.WheelContacts >= 3);
        });
    }

    // On its side with the throttle held, auto-roll turns the car onto its wheels.
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 480;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(0, LaneY, 60), FRotator(0, 0, 90));
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = Step >= 60 ? 1.0 : 0.0;
            return Controls;
        };
        RunScript(*this, W, Script, [this](const FPaddleScript& S)
        {
            const FPaddleCarSnapshot& Side = S.Trace[59].Car;
            TestTrue(FString::Printf(TEXT("Auto-roll: the car lies on its side (up %.2f)"), Side.Rotation.GetUpVector().Z), FMath::Abs(Side.Rotation.GetUpVector().Z) < 0.3);
            int32 Upright = INDEX_NONE;
            for (int32 Row = 60; Row < S.Trace.Num(); ++Row)
            {
                if (S.Trace[Row].Car.Rotation.GetUpVector().Z > 0.95 && S.Trace[Row].Car.WheelContacts >= 3)
                {
                    Upright = Row;
                    break;
                }
            }
            AddInfo(FString::Printf(TEXT("Auto-roll: upright after %.2f s"), Upright == INDEX_NONE ? -1.0 : (Upright - 59) * Ref::Tick));
            TestTrue(TEXT("Auto-roll: back on its wheels within 3 s of throttle"), Upright != INDEX_NONE);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefTouchTest, "PaddleLeague.Reference.BallTouch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefTouchTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    // A car at a steady speed meets a resting ball square on, or a little to the side. The reference (Arena.cpp
    // _OnHit) adds an extra push once per touch, at most every other step: from the relative speed, by a curve,
    // along the line between the centres with its height and forward part reduced.
    struct FTouch
    {
        double Speed;
        double Offset;
    };
    const FTouch Touches[] = {{500, 0}, {1000, 0}, {1400, 0}, {1400, 3}, {1400, 67}, {2300, 0}, {2300, 107}};
    for (const FTouch& Touch : Touches)
    {
        auto Pushes = MakeShared<TArray<FVector>>();
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 60;
        Script->Setup = [Touch](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            // A gap that isn't a whole number of steps' travel, different per case.
            const double Start = APaddleCar::HalfLength + Ref::BallRadius + 30.0 + Touch.Offset * 0.37 + Touch.Speed / 997.0 - APaddleCar::MassOffset().X;
            PlaceCar(Car, FVector(-Start, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator, FVector(Touch.Speed, 0, 0));
            PlaceBall(Ball, FVector(0, LaneY + Touch.Offset, Ref::BallRadius));
        };
        // Hold the car's speed until it meets the ball.
        Script->Act = [Touch, Pushes](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            Pushes->Add(Ball.GetLastPush());
            if (Step < 1) return;
            PaddlePhysics::FBody* Body = Car.GetStepBody();
            const PaddlePhysics::FBody* BallBody = Ball.GetStepBody();
            if (Body && BallBody && FVector(BallBody->V()).Size() < 1.0) Body->SetV(FVector(Touch.Speed, 0, 0));
        };
        RunScript(*this, W, Script, [this, Touch, Pushes](const FPaddleScript& S)
        {
            int32 First = INDEX_NONE;
            for (int32 Row = 0; Row < S.Trace.Num(); ++Row)
            {
                if (S.Trace[Row].BallVelocity.Size() > 1.0)
                {
                    First = Row;
                    break;
                }
            }
            if (!TestTrue(TEXT("The car touches the ball"), First != INDEX_NONE)) return;
            int32 PushCount = 0;
            FString Steps;
            for (int32 Row = First; Row < FMath::Min(First + 6, S.Trace.Num()); ++Row)
            {
                const FVector Push = Row + 1 < Pushes->Num() ? (*Pushes)[Row + 1] : FVector::ZeroVector;
                Steps += FString::Printf(TEXT(" [%d ball %s push %s]"), Row - First, *S.Trace[Row].BallVelocity.ToCompactString(), *Push.ToCompactString());
            }
            const FVector Exit = S.Trace[FMath::Min(First + 10, S.Trace.Num() - 1)].BallVelocity;
            AddInfo(FString::Printf(TEXT("Touch %.0f offset %.0f: exit %s ratio %.2f;%s"), Touch.Speed, Touch.Offset, *Exit.ToCompactString(),
                Exit.Size() / Touch.Speed, *Steps));
            // The analytic square hit (PaddleHitTest's reference): the bumper's top edge carries the ball with the car
            // along its normal, less what the ball's mass takes, plus the push. Glancing hits only need the push.
            if (Touch.Offset < 10.0)
            {
                const double Rest = Ref::BallRadius;
                const double Top = Ref::CarRestHeight - APaddleCar::MassOffset().Z + APaddleCar::RoofHeight;
                const double Sine = FMath::Clamp((Rest - Top) / Ref::BallRadius, 0.0, 1.0);
                const double Cosine = FMath::Sqrt(1.0 - Sine * Sine);
                const FVector Contact = FVector(Cosine, 0.0, Sine) * (Cosine * 180.0 / 210.0);
                const FVector Centre = FVector(APaddleCar::HalfLength + Ref::BallRadius * Cosine, 0.0, Rest - Top + APaddleCar::RoofHeight)
                    - APaddleCar::MassOffset();
                FVector Push = (Centre * FVector(1.0, 1.0, 0.35)).GetSafeNormal();
                Push = (Push - FVector::ForwardVector * (Push.X * 0.35)).GetSafeNormal();
                const double Scale = Ref::PiecewiseCurve({{0, 0.65}, {500, 0.65}, {2300, 0.55}, {4600, 0.30}}, Touch.Speed);
                const double Expected = (Contact + Push * Scale).Size();
                TestTrue(FString::Printf(TEXT("Touch %.0f square: exit speed ratio (analytic; %s)"), Touch.Speed, *Show(Exit.Size() / Touch.Speed, Expected)),
                    Near(Exit.Size() / Touch.Speed, Expected, 0.08));
            }
            const bool bPushed = Pushes->ContainsByPredicate([](const FVector& Push) { return !Push.IsNearlyZero(); });
            TestTrue(FString::Printf(TEXT("Touch %.0f offset %.0f: the touch pushes"), Touch.Speed, Touch.Offset), bPushed);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Independent flat-floor measurements from RocketSim c2baacb. See Planung/PhysicsComparison.md.
// Consecutive IDs around the weak hits differ only in the fraction of a tick before impact.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefImpactTest, "PaddleLeague.Reference.Impact",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefImpactTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    struct FShot
    {
        int32 Id;
        double Speed, Offset, Start, CarZ, BallZ, BallXSpeed, BallYSpeed, BallSpinY, CarSpinY;
        int32 HitTick;
        FVector Exit;
        double Spin, CarExitX;
    };
    const FShot Shots[] = {
        {0, 500, 0, 195.880705, 17, 91.25, 0, 0, 0, 0, 9, {683.85, 0.00, 195.98}, 1.05, 433.68},
        {2, 1400, 0, 196.783413, 17, 91.25, 0, 0, 0, 0, 4, {1838.59, 0.00, 561.36}, 3.36, 1224.07},
        {5, 2300, 0, 197.686121, 17, 91.25, 0, 0, 0, 0, 2, {2947.24, 0.00, 844.26}, 4.54, 2008.59},
        {6, 2300, 107, 237.276121, 17, 91.25, 0, 0, 0, 0, 6, {1757.27, 1552.54, 551.86}, 6.00, 2126.09},
        {37, 2300, 107, 224.375, 17, 91.25, 0, 0, 0, 0, 5, {1847.34, 1558.54, 559.62}, 6.00, 2115.09},
        {39, 2300, 125, 210, 17, 91.25, 0, 0, 0, 0, 6, {1235.57, 1439.41, 373.47}, 6.00, 2181.54},
        {40, 2300, 125, 212.395833, 17, 91.25, 0, 0, 0, 0, 6, {1263.10, 1454.38, 381.24}, 6.00, 2178.80},
        {41, 2300, 125, 214.791667, 17, 91.25, 0, 0, 0, 0, 7, {1002.42, 1329.41, 319.07}, 6.00, 2208.73},
        {46, 2300, 125, 226.770833, 17, 91.25, 0, 0, 0, 0, 7, {1209.15, 1423.90, 366.12}, 6.00, 2184.09},
        {49, 1400, 0, 216.25, 800, 820, -1600, 0, 0, 0, 2, {2284.39, 0.00, 75.64}, 0.00, 989.24},
        {55, 1400, 80, 210, 800, 820, -1600, 0, 0, 0, 3, {1428.12, 1732.25, 61.99}, 6.00, 1070.37},
        {65, 1400, 0, 212.916667, 800, 875, 0, 0, 0, 0, 5, {1850.64, 0.00, 520.81}, 3.09, 1227.01},
        {71, 1400, 0, 210, 800, 820, 0, 0, 5, 0, 4, {1980.23, -0.00, -27.96}, 3.46, 1209.66},
        {85, 2300, 0, 190, 800, 820, -3800, 0, 0, 0, 1, {2589.59, 0.00, 95.63}, 0.00, 1464.70},
        {96, 2300, 80, 209.0625, 800, 820, -3800, 0, 0, 0, 1, {1611.49, 2218.44, 63.20}, 6.00, 1579.69},
        {101, 2300, 100, 190, 800, 820, 1300, 0, 0, 0, 6, {2298.29, 739.09, -5.66}, 4.65, 2202.82},
        {117, 1400, 0, 190, 800, 875, 0, 0, 0, 5, 3, {1801.68, 0.00, 500.87}, 6.00, 1233.18},
        {120, 1400, 0, 194.375, 800, 875, 0, 0, 0, 5, 3, {1822.01, 0.00, 491.02}, 6.00, 1230.05},
        {125, 1400, 0, 190, 800, 875, 0, 0, 0, -5, 3, {1762.81, 0.00, 486.37}, 1.06, 1243.58},
        {133, 1400, 0, 190, 800, 820, 0, 1000, 0, 0, 2, {2096.41, 945.55, 47.58}, 5.63, 1215.23},
        {143, 2300, 100, 198.125, 17, 91.25, -1600, 0, 0, 0, 2, {1355.79, 2095.94, 901.71}, 6.00, 1956.54},
        {144, 2300, 100, 202.1875, 17, 91.25, -1600, 0, 0, 0, 2, {1438.08, 2090.80, 903.46}, 6.00, 1945.59},
        {145, 2300, 100, 206.25, 17, 91.25, -1600, 0, 0, 0, 3, {773.02, 2011.29, 820.83}, 6.00, 2030.91},
    };

    for (const FShot& Shot : Shots)
    for (const double Side : {1., -1.})
    {
        if (Side < 0 && Shot.Offset == 0. && Shot.BallYSpeed == 0.) continue;
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = Shot.HitTick + 13;
        Script->Setup = [Shot, Side](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-Shot.Start, LaneY, Shot.CarZ), FRotator::ZeroRotator,
                FVector(Shot.Speed, 0, 0), FVector(0, Shot.CarSpinY, 0));
            // RocketSim sleeps a motionless ball even in mid-air. Start the
            // falling targets with the same small downward speed in both games.
            const double Fall = Shot.BallZ > Ref::BallRadius && Shot.BallXSpeed == 0. && Shot.BallYSpeed == 0.
                && Shot.BallSpinY == 0. ? -.01 : 0.;
            PlaceBall(Ball, FVector(0, LaneY + Side * Shot.Offset, Shot.BallZ),
                FVector(Shot.BallXSpeed, Side * Shot.BallYSpeed, Fall), FVector(0, Shot.BallSpinY, 0));
        };
        auto Hit = MakeShared<int32>(INDEX_NONE);
        Script->Act = [Shot, Hit](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            if (Step == 0) return;
            // PlaceBall clears the previous push. Act sees each tick's result one step later.
            if (!Ball.GetLastPush().IsNearlyZero() && *Hit == INDEX_NONE) *Hit = int32(Step) - 1;
            // Same approach as BallTouch for a stationary ground ball.
            if (Shot.CarZ == Ref::CarRestHeight && *Hit == INDEX_NONE && Shot.BallXSpeed == 0.)
            {
                if (auto* Body = Car.GetStepBody()) Body->SetV(FVector(Shot.Speed, 0, 0));
            }
        };
        RunScript(*this, W, Script, [this, Shot, Side, Hit](const FPaddleScript& S)
        {
            const FString Label = FString::Printf(TEXT("Impact %d side %+.0f"), Shot.Id, Side);
            if (!TestTrue(Label + TEXT(" touch within one tick"), *Hit >= 0 && FMath::Abs(*Hit - Shot.HitTick) <= 1)) return;
            const auto& Row = S.Trace[*Hit];
            const FVector Expected = Shot.Exit * FVector(1., Side, 1.);
            for (int32 After : {0, 10})
            {
                const FVector V = S.Trace[*Hit + After].BallVelocity;
                const FVector Target = Ref::FreeBall(FVector::ZeroVector, Expected, After).Velocity;
                const FString Detail = FString::Printf(TEXT("%s +%d got %s expected %s"), *Label, After,
                    *V.ToCompactString(), *Target.ToCompactString());
                TestTrue(Detail + TEXT(" speed"), Near(V.Size(), Target.Size(), .02));
                TestTrue(Detail + TEXT(" direction"), V.GetSafeNormal().Dot(Target.GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(2.)));
            }
            TestTrue(Label + TEXT(" car recoil ") + Show(Row.Car.Velocity.X, Shot.CarExitX), Near(Row.Car.Velocity.X, Shot.CarExitX, .02));
            TestTrue(Label + TEXT(" ball spin ") + Show(Row.BallSpin.Size(), Shot.Spin), Near(Row.BallSpin.Size(), Shot.Spin, .02, .15));
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefRoofTest, "PaddleLeague.Reference.RoofCarry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefRoofTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    // A ball resting on the roof of a car held at a steady speed, over its centre of mass. The car-ball friction (2)
    // keeps the contact from slipping, so the relative speed and with it the extra push stay small; the ball only
    // rolls back under its drag (0.0305/s of its speed, 5/7 of that as rolling), about 22 cm/s^2 at 1000 cm/s.
    for (const double Speed : {0.0, 1000.0})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 120;
        const FVector Mass(-2000, LaneY, Ref::CarRestHeight);
        const double Above = -APaddleCar::MassOffset().Z + APaddleCar::RoofHeight + Ref::BallRadius + 0.05;
        Script->Setup = [=](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, Mass, FRotator::ZeroRotator, FVector(Speed, 0, 0));
            PlaceBall(Ball, Mass + FVector(0, 0, Above), FVector(Speed, 0, 0));
        };
        Script->Act = [Speed](int64 Step, APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall&)
        {
            if (PaddlePhysics::FBody* Body = Car.GetStepBody())
            {
                Body->SetV(FVector(Speed, 0, FVector(Body->V()).Z));
            }
        };
        RunScript(*this, W, Script, [this, Speed, Above](const FPaddleScript& S)
        {
            FString Trace;
            double Farthest = 0.0, Highest = 0.0;
            for (int32 Row = 0; Row < S.Trace.Num(); ++Row)
            {
                const FVector Relative = S.Trace[Row].BallPosition - S.Trace[Row].Car.Position;
                Farthest = FMath::Max(Farthest, FMath::Abs(Relative.X));
                Highest = FMath::Max(Highest, Relative.Z - Above);
                if (Row % 12 == 0)
                {
                    Trace += FString::Printf(TEXT(" [%d rel %s v %s w %s]"), Row, *Relative.ToCompactString(),
                        *(S.Trace[Row].BallVelocity - S.Trace[Row].Car.Velocity).ToCompactString(), *S.Trace[Row].BallSpin.ToCompactString());
                }
            }
            AddInfo(FString::Printf(TEXT("Roof carry at %.0f: farthest %.1f cm, highest %.2f cm;%s"), Speed, Farthest, Highest, *Trace));
            TestTrue(FString::Printf(TEXT("At %.0f cm/s the ball stays over the roof for a second"), Speed), Farthest < 20.0);
            TestTrue(FString::Printf(TEXT("At %.0f cm/s the ball stays on the roof"), Speed), Highest < 2.0);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleCornerDriveTest, "PaddleLeague.Reference.CornerDrive",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleCornerDriveTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this,W)) return false;
    using namespace PaddleCourtGeometry;
    for (EPaddleMap Map : {EPaddleMap::Standard, EPaddleMap::RaisedGoals, EPaddleMap::SplitGoals, EPaddleMap::Reshuffle})
    {
        const auto Walls = WallSegments(Map);
        int32 Goals = 0;
        double Worst = 1.;
        for (int32 I=0; I<Walls.Num(); ++I)
        {
            if (Walls[I].bGoalLine) ++Goals;
            const auto& A = Walls[I];
            const auto& B = Walls[(I+1)%Walls.Num()];
            Worst = FMath::Min(Worst,FVector2D::DotProduct(A.Inside,B.Inside));
            TestTrue(TEXT("Playing edges and banks meet"), A.B.Equals(B.A,.01) && A.InsetB.Equals(B.InsetA,.001));
        }
        TestEqual(TEXT("Rounded tangents leave every goal open"), Goals, Map==EPaddleMap::SplitGoals ? 4 : 2);
        TestTrue(TEXT("No heading discontinuity above three degrees"), Worst > FMath::Cos(UE_PI/60.));
    }
    // Both routes over each corner, starting high enough to clear the goal.
    for (double X : {-1.,1.})
    for (double Y : {-1.,1.})
    for (bool FromEnd : {false,true})
    for (double Entry : {1000., 2000., 2100.})
    {
        const bool bBoost = Entry > 2000.;
        const FVector Forward = FromEnd ? FVector(0,Y,0) : FVector(X,0,0);
        const FVector Up = FromEnd ? FVector(-X,0,0) : FVector(0,-Y,0);
        const double Rest = Ref::CarRestHeight;
        const FVector Start = FromEnd ? FVector(X*(APaddleArena::HalfLength-Rest),Y*2110,1420) :
            FVector(X*3134,Y*(APaddleArena::HalfWidth-Rest),1420);
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = bBoost ? 198 : Entry == 2000. ? 222 : 322;
        Script->Setup = [=](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, Start, FRotationMatrix::MakeFromXZ(Forward,Up).Rotator(), Forward*Entry);
            PlaceBall(Ball,FVector(0,0,Ref::BallRadius));
        };
        Script->Player = [bBoost](int64, const FPaddleTraceRow*)
        {
            FPaddleControls C;
            C.Throttle = 1.;
            C.bBoost = bBoost;
            return C;
        };
        RunScript(*this,W,Script,[=,this](const FPaddleScript& S)
        {
            int32 Gap=0, Longest=0;
            double Slowest=2300.;
            for (const auto& Row : S.Trace)
            {
                if (Row.Car.WheelContacts < 2) ++Gap;
                else Gap=0;
                Longest=FMath::Max(Longest,Gap);
                Slowest=FMath::Min(Slowest, Row.Car.Velocity.Size2D());
            }
            const auto& Exit = S.Trace.Last().Car;
            AddInfo(FString::Printf(TEXT("Corner %.0f %.0f from end %d entry %.0f gap %d min %.0f exit %s speed %s"),
                X,Y,FromEnd,Entry,Longest,Slowest,*Exit.Position.ToCompactString(),*Exit.Velocity.ToCompactString()));
            TestTrue(TEXT("No launch or snag through wall turn"), Longest <= 3 && Slowest > (Entry < 2000. ? 800. : 1600.));
            TestTrue(TEXT("Drives onto the adjoining wall"), Exit.Velocity.Dot(Up) > (Entry < 2000. ? 1000. : 1600.) &&
                Exit.Rotation.GetUpVector().Dot(-Forward) > .95);
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddlePinchTest, "PaddleLeague.Reference.Pinches",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddlePinchTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    Then([W] { W.Game->SpawnRival(APaddleCar::PlacementFor(FVector(0, LaneY, Ref::CarRestHeight), 90.)); });
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.3f));

    // Approach with the bumper off-centre, leaving a tangent for the ball
    // to escape along. Compare each squeeze to the same hit in open air.
    enum class ECase { Wall, Floor, Pair };
    for (ECase Kind : {ECase::Wall, ECase::Floor, ECase::Pair})
    {
        const FString Name = Kind == ECase::Wall ? TEXT("Wall") : Kind == ECase::Floor ? TEXT("Floor") : TEXT("Pair");
        const FVector Axis = Kind == ECase::Wall ? FVector::RightVector :
            Kind == ECase::Floor ? -FVector::UpVector : FVector::ForwardVector;
        const FVector Escape = Kind == ECase::Wall ? FVector::ForwardVector : FVector::RightVector;
        auto Single = MakeShared<double>(0.);
        for (int32 Trial : {0, 1, 2, 3, 4})
        {
            const double Offset = Trial == 1 ? 210. : Trial == 3 ? 90. : 65.;
            const double Speed = Trial == 4 ? 1450. : 2150.;
            auto Script = MakeShared<FPaddleScript>();
            Script->Steps = 32;
            Script->Setup = [=](APaddleGameMode&, APaddleCar& Car, APaddleCar* Rival, APaddleBall& Ball)
            {
                FVector Pin(0,0,900);
                if (Trial && Kind == ECase::Wall) Pin.Y = APaddleArena::HalfWidth - Ref::BallRadius;
                if (Trial && Kind == ECase::Floor) Pin.Z = Ref::BallRadius;
                PlaceBall(Ball, Pin);
                PlaceCar(Car, Pin - Axis * 330. - Escape * Offset, Axis.Rotation(), Axis * Speed);
                if (!Rival) return;
                if (Trial && Kind == ECase::Pair)
                    PlaceCar(*Rival, Pin + Axis * 330. - Escape * Offset, (-Axis).Rotation(), -Axis * Speed);
                else PlaceCar(*Rival, FVector(2000,LaneY,Ref::CarRestHeight), FRotator::ZeroRotator);
            };
            RunScript(*this, W, Script, [=,this](const FPaddleScript& S)
            {
                const FVector Out = S.Trace.Last().BallVelocity;
                int32 First = INDEX_NONE;
                for (int32 I=0; I<S.Trace.Num(); ++I)
                    if (S.Trace[I].BallVelocity.Size() > 350.) { First = I; break; }
                if (!Trial) *Single = Out.Size();
                if (Trial == 2)
                {
                    TestTrue(TEXT("A well-timed pinch beats a single hit"), Out.Size() > *Single*1.05);
                    TestTrue(TEXT("The ball escapes sideways"), Out.Dot(Escape) > Out.Size()*.85);
                }
                const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Out.Dot(Escape), Out.Dot(Axis)));
                AddInfo(FString::Printf(TEXT("Pinch %s trial %d input %.0f offset %.0f step %d exit %.0f tangent %.0f angle %.1f"),
                    *Name, Trial, Speed, Offset, First, Out.Size(), Out.Dot(Escape), Angle));
                TestTrue(TEXT("Bounded exit velocity"), !Out.ContainsNaN() && Out.Size() <= PaddlePhysics::BallLimit + 10.);
                if (Trial == 1) TestEqual(TEXT("Wide miss has no hit"), First, INDEX_NONE);
                else TestTrue(TEXT("Ball struck"), First != INDEX_NONE);
            });
        }
    }
    Then([W] { W.Game->ReturnToTraining(); });
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefCarsTest, "PaddleLeague.Reference.BumpsAndDemolitions",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefCarsTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    Then([W] { W.Game->SpawnRival(APaddleCar::PlacementFor(FVector(0, LaneY, Ref::CarRestHeight), 90.0)); });
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.3f));

    for (const bool bDemolish : {false, true})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = bDemolish ? 480 : 90;
        const double Speed = bDemolish ? 2250.0 : 1000.0;
        Script->Setup = [Speed](APaddleGameMode&, APaddleCar& Car, APaddleCar* Rival, APaddleBall& Ball)
        {
            // Nose first into the rival's side, along the line between the centres of mass.
            PlaceCar(Car, FVector(-500, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator, FVector(Speed, 0, 0));
            if (Rival) PlaceCar(*Rival, FVector(0, LaneY, Ref::CarRestHeight), FRotator(0, 90, 0));
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [bDemolish](int64, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = 1.0;
            Controls.bBoost = bDemolish;
            return Controls;
        };
        RunScript(*this, W, Script, [this, bDemolish](const FPaddleScript& S)
        {
            int32 Hit = INDEX_NONE;
            for (int32 Row = 1; Row < S.Trace.Num(); ++Row)
            {
                const FPaddleCarSnapshot& Rival = S.Trace[Row].Rival;
                if (Rival.bOut || (Rival.Velocity - S.Trace[Row - 1].Rival.Velocity).Size() > 100.0)
                {
                    Hit = Row;
                    break;
                }
            }
            if (!TestTrue(TEXT("The cars meet"), Hit != INDEX_NONE)) return;
            const FPaddleCarSnapshot& Before = S.Trace[Hit - 1].Car;
            const double Toward = Before.Velocity.Dot((S.Trace[Hit - 1].Rival.Position - Before.Position).GetSafeNormal());
            if (!bDemolish)
            {
                const FPaddleCarSnapshot& Rival = S.Trace[Hit].Rival;
                const double Up = Rival.Velocity.Z - S.Trace[Hit - 1].Rival.Velocity.Z;
                const double Along = FVector(Rival.Velocity.X, Rival.Velocity.Y, 0.0).Size();
                AddInfo(FString::Printf(TEXT("Bump at %.0f cm/s: rival %s"), Toward, *Rival.Velocity.ToCompactString()));
                TestTrue(FString::Printf(TEXT("Bump lifts the rival by the reference curve (%s)"), *Show(Up, Ref::BumpUp(Toward))), Near(Up, Ref::BumpUp(Toward), 0.1));
                TestTrue(FString::Printf(TEXT("Bump pushes at least the reference's ground amount (%.0f of %.0f)"), Along, Ref::BumpGround(Toward)),
                    Along > Ref::BumpGround(Toward) * 0.98 && Along < Ref::BumpGround(Toward) + Toward);
                int32 Bumps = 0;
                for (int32 Row = 1; Row < S.Trace.Num(); ++Row) Bumps += S.Trace[Row].Rival.Velocity.Z - S.Trace[Row - 1].Rival.Velocity.Z > 100.0;
                TestEqual(TEXT("One contact bumps once (0.25 s cooldown)"), Bumps, 1);
                TestTrue(TEXT("A bump below supersonic doesn't demolish"), !S.Trace.Last().Rival.bOut);
                return;
            }
            TestTrue(TEXT("The hitter is supersonic"), Before.bSupersonic);
            int32 Out = 0;
            int32 Back = INDEX_NONE;
            for (int32 Row = Hit; Row < S.Trace.Num(); ++Row)
            {
                if (S.Trace[Row].Rival.bOut) ++Out;
                else if (Back == INDEX_NONE && Out > 0) Back = Row;
            }
            TestTrue(FString::Printf(TEXT("Demolished for 3 s (%d steps)"), Out), FMath::Abs(Out - 360) <= 2);
            if (!TestTrue(TEXT("The rival comes back"), Back != INDEX_NONE)) return;
            const FPaddleCarSnapshot& Spawn = S.Trace[Back].Rival;
            bool bSpot = false;
            for (const Ref::FSpot& Spot : Ref::Respawns)
            {
                bSpot |= FVector2D(Spawn.Position).Equals(Ref::ToOurs(Spot, true), 2.0);
            }
            AddInfo(FString::Printf(TEXT("Respawned at %s"), *Spawn.Position.ToCompactString()));
            TestTrue(TEXT("Respawn at one of the reference's four orange spots"), bSpot);
            TestTrue(FString::Printf(TEXT("Respawn height (%.1f)"), Spawn.Position.Z), Near(Spawn.Position.Z, Ref::CarRespawnHeight, 0.0, 2.0));
            TestTrue(TEXT("Respawn faces the far goal"), Spawn.Rotation.GetForwardVector().X < -0.999);
            TestTrue(TEXT("Respawn restores the spawn charge"), Near(Spawn.Boost, Ref::BoostSpawn, 0.0, 0.01));
        });
    }
    // Exercise the same contact path with the match capsule. At sprint
    // speed a square hit bumps both a car and another walking opponent.
    for (const bool bBothWalking : {false, true})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 70;
        Script->Setup = [bBothWalking](APaddleGameMode&, APaddleCar& Car, APaddleCar* Rival, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-420, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator, FVector(1350, 0, 0));
            Car.FormStep = APaddleCar::WalkStep;
            if (Rival)
            {
                PlaceCar(*Rival, FVector(0, LaneY, Ref::CarRestHeight), FRotator(0, 90, 0));
                if (bBothWalking) Rival->FormStep = APaddleCar::WalkStep;
            }
            PlaceBall(Ball, BallParking);
        };
        Script->Player = [](int64, const FPaddleTraceRow*)
        {
            FPaddleControls C;
            C.Throttle = 1.;
            C.bRun = true;
            return C;
        };
        RunScript(*this, W, Script, [this,bBothWalking](const FPaddleScript& S)
        {
            double Lift = 0.;
            bool bOut = false;
            for (const auto& Row : S.Trace)
            {
                Lift = FMath::Max(Lift, Row.Rival.Velocity.Z);
                bOut |= Row.Rival.bOut;
            }
            TestTrue(FString::Printf(TEXT("Sprint bumps a %s without a demo (lift %.1f)"),
                bBothWalking ? TEXT("walker") : TEXT("car"), Lift), Lift > 150. && !bOut);
        });
    }
    Then([W] { W.Game->ReturnToTraining(); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleWalkerTest, "PaddleLeague.Reference.ShiftMobility",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleWalkerTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this,W)) return false;
    for (const int32 Side : {-1,1})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 680; // Skating from the press reaches the wall sooner and climbs higher.
        Script->Setup = [Side](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(1200,Side*500,Ref::CarRestHeight), FRotator(0,Side*90.,0));
            Car.FormStep = APaddleCar::WalkStep;
            PlaceBall(Ball,BallParking);
        };
        Script->Player = [Side](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls C;
            C.bBoost = Step < 285;
            if (C.bBoost) C.Steering = Side;
            C.bJumpHeld = Side > 0 && (Step == 285 || Step == 310);
            return C;
        };
        RunScript(*this,W,Script,[this,Side](const FPaddleScript& S)
        {
            const auto& Flat = S.Trace[140].Car;
            const auto& Wall = S.Trace[284].Car;
            const auto& Exit = S.Trace[320].Car;
            const auto& Land = S.Trace.Last().Car;
            AddInfo(FString::Printf(TEXT("Side %d: wall %s, speed %s, exit %s, landing %s"), Side,
                *Wall.Position.ToCompactString(), *Wall.Velocity.ToCompactString(),
                *Exit.Velocity.ToCompactString(), *Land.Position.ToCompactString()));
            TestTrue(TEXT("Skates without burning fuel"), Side*Flat.Velocity.Y > 1900. && !Flat.bBoosting &&
                Flat.Boost >= S.Trace[0].Car.Boost);
            TestTrue(TEXT("Capsule follows the bank"), Wall.bOnGround && Wall.Rotation.GetUpVector().Y*Side < -.95
                && Wall.Position.Z > 350. && Wall.Velocity.Z > 800.);
            if (Side > 0)
                TestTrue(TEXT("One launch preserves vertical momentum"), !Exit.bOnGround && Exit.Velocity.Y < -900.
                    && Exit.Velocity.Z > 400. && Exit.Velocity.Z < Wall.Velocity.Z-200.);
            else
                TestTrue(TEXT("Release slides without launching"), Exit.bOnGround && FMath::Abs(Exit.Velocity.Y) < 100.);
            TestTrue(TEXT("Recovers upright on the pitch"), Land.bOnGround && Land.Rotation.GetUpVector().Z > .98
                && Land.Position.Z < 40.);
        });
    }
    // Run and skate are separate buttons. Running holds 15 m/s with the wheels folded, and skating deploys them on
    // the press, so it passes running speed within half a second from a standstill.
    for (const bool bSkate : {false, true})
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 120;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-1500,-1500,Ref::CarRestHeight), FRotator::ZeroRotator);
            Car.FormStep = APaddleCar::WalkStep;
            PlaceBall(Ball,BallParking);
        };
        Script->Player = [bSkate](int64, const FPaddleTraceRow*)
        {
            FPaddleControls C;
            C.Throttle = 1.;
            (bSkate ? C.bBoost : C.bRun) = true;
            return C;
        };
        RunScript(*this,W,Script,[this,bSkate](const FPaddleScript& S)
        {
            const double Half = S.Trace[60].Car.Velocity.Size2D(), End = S.Trace.Last().Car.Velocity.Size2D();
            AddInfo(FString::Printf(TEXT("%s: %.0f after 0.5 s, %.0f after 1 s"), bSkate ? TEXT("Skate") : TEXT("Run"), Half, End));
            if (bSkate)
                TestTrue(TEXT("Skating starts on the press"), Half > 1900. && End > 1980. && !S.Trace.Last().Car.bBoosting);
            else
                TestTrue(TEXT("Running holds 15 m/s"), Half > 1450. && FMath::Abs(End - 1500.) < 15.);
        });
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefPadsTest, "PaddleLeague.Reference.Pads",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefPadsTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;

    // All 34 pads at the reference's spots, in our axes.
    {
        const TArray<PaddleCourtGeometry::FPadSpot> Pads = PaddleCourtGeometry::BoostPadLayout();
        int32 Small = 0, Big = 0;
        for (const PaddleCourtGeometry::FPadSpot& Pad : Pads) (Pad.bLarge ? Big : Small) += 1;
        TestEqual(TEXT("28 small pads"), Small, 28);
        TestEqual(TEXT("6 big pads"), Big, 6);
        TestTrue(TEXT("A small pad at the reference's (0, -1024), ours (-1024, 0)"),
            Pads.ContainsByPredicate([](const auto& Pad) { return !Pad.bLarge && Pad.Position.Equals(FVector2D(-1024, 0), 0.01); }));
        TestTrue(TEXT("A big pad at the reference's (-3584, 0), ours (0, 3584)"),
            Pads.ContainsByPredicate([](const auto& Pad) { return Pad.bLarge && Pad.Position.Equals(FVector2D(0, 3584), 0.01); }));
    }

    // Pickup by the centre of mass inside the pad's cylinder; a car that stays on the pad takes it again when it
    // comes back after its cooldown.
    struct FPadCase
    {
        FVector2D Pad;
        double Radius;
        double Distance;
        double Expected;
    };
    const FPadCase Cases[] = {{{-1024, 0}, Ref::SmallPadRadius, Ref::SmallPadRadius - 1.0, Ref::BoostSpawn + Ref::SmallPadBoost},
        {{-1024, 0}, Ref::SmallPadRadius, Ref::SmallPadRadius + 1.0, Ref::BoostSpawn},
        {{0, 3584}, Ref::BigPadRadius, Ref::BigPadRadius - 1.0, 100.0}, {{0, 3584}, Ref::BigPadRadius, Ref::BigPadRadius + 1.0, Ref::BoostSpawn}};
    for (const FPadCase& Case : Cases)
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = Case.Radius < 200.0 ? 500 : 20;
        Script->Setup = [Case](APaddleGameMode& Game, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            if (APaddleArena* Arena = Game.GetArena()) Arena->ResetBoostPads();
            PlaceCar(Car, FVector(Case.Pad.X - Case.Distance, Case.Pad.Y, Ref::CarRestHeight), FRotator::ZeroRotator);
            PlaceBall(Ball, BallParking);
        };
        RunScript(*this, W, Script, [this, Case](const FPaddleScript& S)
        {
            TestTrue(FString::Printf(TEXT("Pad pickup at %.0f cm from a %.0f cm pad (%s)"), Case.Distance, Case.Radius, *Show(S.Trace[0].Car.Boost, Case.Expected)),
                Near(S.Trace[0].Car.Boost, Case.Expected, 0.0, 0.01));
            if (Case.Radius < 200.0 && Case.Distance < Case.Radius)
            {
                int32 Again = INDEX_NONE;
                for (int32 Row = 1; Row < S.Trace.Num(); ++Row)
                {
                    if (S.Trace[Row].Car.Boost > S.Trace[Row - 1].Car.Boost + 1.0)
                    {
                        Again = Row;
                        break;
                    }
                }
                TestTrue(FString::Printf(TEXT("A car resting on a small pad takes it again after 4 s (step %d)"), Again), FMath::Abs(Again - 480) <= 1);
            }
        });
    }
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefRulesTest, "PaddleLeague.Reference.ScoringAndSpots",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefRulesTest::RunTest(const FString& Parameters)
{
    // The scoring line: the ball's centre strictly past 5124.25 + 91.25 on either end.
    const double Line = Ref::GoalScoreLine + Ref::BallRadius;
    for (const double End : {-1.0, 1.0})
    {
        TestFalse(TEXT("Just before the scoring line"), APaddleGameMode::IsBallScored(FVector(End * (Line - 0.01), 0, 300)));
        TestFalse(TEXT("On the scoring line"), APaddleGameMode::IsBallScored(FVector(End * Line, 0, 300)));
        TestTrue(TEXT("Strictly past the scoring line"), APaddleGameMode::IsBallScored(FVector(End * (Line + 0.01), 0, 300)));
    }
    // Kickoff and respawn spots against the reference's table, turned into our axes independently.
    for (const bool bOrange : {false, true})
    {
        for (int32 Index = 0; Index < APaddleGameMode::KickoffCount; ++Index)
        {
            const FTransform Pose = APaddleGameMode::KickoffPlacement(Index, bOrange);
            const FVector Mass = Pose.TransformPositionNoScale(APaddleCar::MassOffset());
            const Ref::FSpot& Spot = Ref::Kickoffs[Index];
            TestTrue(FString::Printf(TEXT("Kickoff %d %s at the reference spot (%s)"), Index, bOrange ? TEXT("orange") : TEXT("blue"), *Mass.ToCompactString()),
                FVector2D(Mass).Equals(Ref::ToOurs(Spot, bOrange), 0.01) && Near(Mass.Z, Ref::CarRestHeight, 0.0, 0.01));
            const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Pose.GetUnitAxis(EAxis::X).Y, Pose.GetUnitAxis(EAxis::X).X));
            TestTrue(FString::Printf(TEXT("Kickoff %d heading (%.2f, expected %.2f)"), Index, Yaw, Ref::OurYawDegrees(Spot, bOrange)),
                FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Ref::OurYawDegrees(Spot, bOrange))) < 0.01);
        }
        for (int32 Index = 0; Index < APaddleGameMode::RespawnCount; ++Index)
        {
            const FTransform Pose = APaddleGameMode::RespawnPlacement(Index, bOrange);
            const FVector Mass = Pose.TransformPositionNoScale(APaddleCar::MassOffset());
            TestTrue(FString::Printf(TEXT("Respawn %d at the reference spot (%s)"), Index, *Mass.ToCompactString()),
                FVector2D(Mass).Equals(Ref::ToOurs(Ref::Respawns[Index], bOrange), 0.01) && Near(Mass.Z, Ref::CarRespawnHeight, 0.0, 0.01));
        }
    }
    TestTrue(TEXT("A 5120 cm run at 2300 cm/s takes 2.226 s"), Near(Ref::HalfLength / Ref::CarMaxSpeed, 2.226, 0.0, 0.001));
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefCourtTest, "PaddleLeague.Reference.CourtGeometry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefCourtTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    TestTrue(TEXT("Gravity in the live world is -650"), Near(W.World->GetGravityZ(), Ref::Gravity, 0.0, 0.01));

    // Rays against the live court collision, cast inside a step. Each: start, end, expected hit and normal.
    struct FProbe
    {
        const TCHAR* Name;
        FVector Start;
        FVector End;
        FVector Hit;
        FVector Normal;
        int32 Axis;   // the coordinate the hit is checked on
        // Without the reference's goal meshes (not used here) the net's back is only known by its depth: our
        // net leans back a little, so it gets a looser check.
        double Tolerance = 0.05;
        double Degrees = 0.5;
    };
    // Ray along the bisector of the old side/end intersection.
    const double CX = Ref::HalfLength - APaddleArena::CornerCut*.5;
    const double CY = Ref::CornerSum - CX;
    const TArray<FProbe> Probes = {
        {TEXT("Floor"), {0, 0, 300}, {0, 0, -100}, {0, 0, 0}, {0, 0, 1}, 2},
        {TEXT("Ceiling"), {0, 0, 1000}, {0, 0, 3000}, {0, 0, Ref::Ceiling}, {0, 0, -1}, 2},
        {TEXT("Side wall +Y"), {0, 0, 1000}, {0, 6000, 1000}, {0, Ref::HalfWidth, 1000}, {0, -1, 0}, 1},
        {TEXT("Side wall -Y"), {0, 0, 1000}, {0, -6000, 1000}, {0, -Ref::HalfWidth, 1000}, {0, 1, 0}, 1},
        {TEXT("End wall above the +X goal"), {0, 0, 1000}, {7000, 0, 1000}, {Ref::HalfLength, 0, 1000}, {-1, 0, 0}, 0},
        {TEXT("End wall above the -X goal"), {0, 0, 1000}, {-7000, 0, 1000}, {-Ref::HalfLength, 0, 1000}, {1, 0, 0}, 0},
        {TEXT("End wall beside the +X goal"), {0, 2000, 300}, {7000, 2000, 300}, {Ref::HalfLength, 2000, 300}, {-1, 0, 0}, 0},
        {TEXT("Back of the +X goal"), {0, 0, 300}, {7000, 0, 300}, {Ref::GoalBack, 0, 300}, {-1, 0, 0}, 0, 2.0, 5.0},
        {TEXT("Back of the -X goal"), {0, 0, 300}, {-7000, 0, 300}, {-Ref::GoalBack, 0, 300}, {1, 0, 0}, 0, 2.0, 5.0},
        {TEXT("Underside of the +X bar"), {5400, 0, 300}, {5400, 0, 1500}, {5400, 0, Ref::GoalHeight}, {0, 0, -1}, 2},
        {TEXT("Inner face of the +X post"), {5140, 0, 300}, {5140, 3000, 300}, {5140, Ref::GoalHalfWidth, 300}, {0, -1, 0}, 1},
        {TEXT("Inner face of the -X post"), {-5140, 0, 300}, {-5140, -3000, 300}, {-5140, -Ref::GoalHalfWidth, 300}, {0, 1, 0}, 1},
        {TEXT("Rounded +X shoulder"), {5140, 764.755, 514.775}, {5140, 964.755, 714.775},
            {5140, 855.265, 605.285}, FVector(0, -1, -1).GetSafeNormal(), 2, 0.1, 1.5},
        {TEXT("Rounded -X shoulder"), {-5140, -764.755, 514.775}, {-5140, -964.755, 714.775},
            {-5140, -855.265, 605.285}, FVector(0, 1, -1).GetSafeNormal(), 2, 0.1, 1.5},
        {TEXT("Front of the +X post"), {4800, 926, 300}, {5300, 926, 300}, {5104, 926, 300}, {-1, 0, 0}, 0},
        // Halfway through the 520 cm taper the radius is 128 cm. At 40 cm
        // from the wall the surface is 128 - sqrt(128^2 - 88^2) high.
        {TEXT("Taper beside the post"), {5080, 1186.755, 200}, {5080, 1186.755, -20},
            {5080, 1186.755, 35.0484}, FVector(-.6875, -.305, .7262).GetSafeNormal(), 2, .1, 2.},
        {TEXT("Bevel inside the +X pocket"), {5400, 817.755, 320}, {6100, 817.755, 320},
            {5925, 817.755, 320}, FVector(-1, -1, 0).GetSafeNormal(), 0},
        {TEXT("Corner +X +Y"), {4024,3000,1000}, {6024,5000,1000}, {CX,CY,1000}, FVector(-1,-1,0).GetSafeNormal(),0},
        {TEXT("Corner -X -Y"), {-4024,-3000,1000}, {-6024,-5000,1000}, {-CX,-CY,1000}, FVector(1,1,0).GetSafeNormal(),0},
        {TEXT("Corner +X -Y"), {4024,-3000,1000}, {6024,-5000,1000}, {CX,-CY,1000}, FVector(-1,1,0).GetSafeNormal(),0},
        {TEXT("Side to bevel blend"), {3000,3000,1000}, {5000,5000,1000}, {3986.60,3986.60,1000},
            FVector(-.45,-.89,0).GetSafeNormal(),0,.5,1.5},
    };
    auto Hits = MakeShared<TArray<TOptional<FPaddleCourtQuery::FHit>>>();
    auto Script = MakeShared<FPaddleScript>();
    Script->Steps = 1;
    Script->Setup = [Probes, Hits](APaddleGameMode& Game, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
    {
        PlaceCar(Car, FVector(-2000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
        PlaceBall(Ball, BallParking);
        for (const FProbe& Probe : Probes)
        {
            FPaddleCourtQuery::FHit Hit;
            Hits->Add(Game.GetCourt().Raycast(Probe.Start, Probe.End, Hit) ? TOptional<FPaddleCourtQuery::FHit>(Hit) : NullOpt);
        }
    };
    RunScript(*this, W, Script, [this, Probes, Hits](const FPaddleScript&)
    {
        for (int32 Index = 0; Index < Probes.Num(); ++Index)
        {
            const FProbe& Probe = Probes[Index];
            const TOptional<FPaddleCourtQuery::FHit>& Hit = (*Hits)[Index];
            if (!TestTrue(FString::Printf(TEXT("%s: the ray hits"), Probe.Name), Hit.IsSet())) continue;
            const double Got = Hit->Point[Probe.Axis];
            const double Want = Probe.Hit[Probe.Axis];
            AddInfo(FString::Printf(TEXT("%s: hit %s normal %s"), Probe.Name, *Hit->Point.ToCompactString(), *Hit->Normal.ToCompactString()));
            TestTrue(FString::Printf(TEXT("%s: at %s"), Probe.Name, *Show(Got, Want)), Near(Got, Want, 0.0, Probe.Tolerance));
            TestTrue(FString::Printf(TEXT("%s: facing the court"), Probe.Name), Hit->Normal.Dot(Probe.Normal) > FMath::Cos(FMath::DegreesToRadians(Probe.Degrees)));
        }
    });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleRefReplayTest, "PaddleLeague.Reference.ReplayAtFrameRates",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleRefReplayTest::RunTest(const FString& Parameters)
{
    FRefWorld W;
    if (!FindWorld(*this, W)) return false;
    // Drive, turn, slide, jump, dodge and boost, then land: the same inputs by step at four frame rates, and once
    // with the jump a step late, which must show.
    const auto MakeRun = [](int64 JumpAt)
    {
        auto Script = MakeShared<FPaddleScript>();
        Script->Steps = 300;
        Script->Setup = [](APaddleGameMode&, APaddleCar& Car, APaddleCar*, APaddleBall& Ball)
        {
            PlaceCar(Car, FVector(-3000, LaneY, Ref::CarRestHeight), FRotator::ZeroRotator);
            PlaceBall(Ball, FVector(-1200, LaneY + 150, 300), FVector(-300, 0, 400));
        };
        Script->Player = [JumpAt](int64 Step, const FPaddleTraceRow*)
        {
            FPaddleControls Controls;
            Controls.Throttle = 1.0;
            Controls.Steering = Step > 40 && Step < 90 ? 0.6 : 0.0;
            Controls.bPowerslide = Step > 60 && Step < 80;
            Controls.bBoost = Step > 20 && Step < 140;
            Controls.bJumpHeld = (Step >= JumpAt && Step < JumpAt + 10) || Step == JumpAt + 20;
            Controls.Pitch = Step == JumpAt + 20 ? -1.0 : 0.0;
            return Controls;
        };
        return Script;
    };
    auto Runs = MakeShared<TArray<TSharedRef<FPaddleScript>>>();
    const double Rates[] = {60.0, 120.0, 200.0, 240.0};
    for (const double Rate : Rates)
    {
        Then([Rate] { FApp::SetFixedDeltaTime(1.0 / Rate); });
        auto Script = MakeRun(100);
        Runs->Add(Script);
        RunScript(*this, W, Script, [](const FPaddleScript&) {});
    }
    Then([] { FApp::SetFixedDeltaTime(1.0 / 120.0); });
    auto Shifted = MakeRun(101);
    RunScript(*this, W, Shifted, [this, Runs, Rates](const FPaddleScript& Late)
    {
        const auto Differ = [](const FPaddleScript& A, const FPaddleScript& B) -> int32
        {
            for (int32 Row = 0; Row < FMath::Min(A.Trace.Num(), B.Trace.Num()); ++Row)
            {
                const FPaddleTraceRow& X = A.Trace[Row];
                const FPaddleTraceRow& Y = B.Trace[Row];
                if (!X.Car.Position.Equals(Y.Car.Position, 1e-6) || !X.Car.Velocity.Equals(Y.Car.Velocity, 1e-6)
                    || !X.BallPosition.Equals(Y.BallPosition, 1e-6) || X.Car.WheelContacts != Y.Car.WheelContacts) return Row;
            }
            return INDEX_NONE;
        };
        const FPaddleScript& Base = *(*Runs)[1];
        for (int32 Index = 0; Index < Runs->Num(); ++Index)
        {
            const int32 Split = Differ(Base, *(*Runs)[Index]);
            TestEqual(FString::Printf(TEXT("%.0f FPS replays the 120 FPS trace (first difference at step %d)"), Rates[Index], Split), Split, int32(INDEX_NONE));
        }
        const int32 Split = Differ(Base, Late);
        TestTrue(FString::Printf(TEXT("A jump one step late is detected (first difference at step %d)"), Split), Split >= 100 && Split <= 101);
    });
    Then([W] { W.Game->ResetPractice(*W.Car); });
    return true;
}

#endif

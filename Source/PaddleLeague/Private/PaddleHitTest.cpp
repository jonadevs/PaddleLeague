#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddlePhysics.h"
#include "Tests/AutomationCommon.h"

// Car hits on a resting ball, measured against the hit model of the reference game (Planung/RLFeelResearch.md):
// the contact itself is dead, and the ball gets an extra push of |relative velocity| * s(|relative velocity|)
// along the flattened line between the centres. Speeds are given in the reference game's units and scaled here.
namespace
{
    DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPaddleHitStep, TFunction<bool()>, RunStep);

    // The reference game's square hit on a resting ball, per unit of car speed. The ball meets the top edge of the
    // bumper, so the contact pushes along that edge's normal. Being dead, it leaves the ball moving with the car
    // along it, less what the ball's mass (a sixth of the car's) takes off the car. The extra push adds s along the
    // flattened, forward-reduced line from the car's centre of mass to the ball's centre.
    FVector ReferenceSquareHit(double CarSpeed)
    {
        const double Rest = APaddleBall::Radius + 1.0;
        const double Top = APaddleCar::RideHeight + APaddleCar::RoofHeight;
        const double Sine = FMath::Clamp((Rest - Top) / APaddleBall::Radius, 0.0, 1.0);
        const double Cosine = FMath::Sqrt(1.0 - Sine * Sine);
        const double Share = PaddlePhysics::CarMassKg / (PaddlePhysics::CarMassKg + PaddlePhysics::BallMassKg);
        const FVector Contact = FVector(Cosine, 0.0, Sine) * (Cosine * Share);
        const FVector Centre = FVector(APaddleCar::HalfLength + APaddleBall::Radius * Cosine, 0.0, Rest - APaddleCar::RideHeight)
            - APaddleCar::MassOffset();
        FVector Push = (Centre * FVector(1.0, 1.0, APaddleBall::PushHeightScale)).GetSafeNormal();
        Push = (Push - FVector::ForwardVector * (Push.X * (1.0 - APaddleBall::PushForwardScale))).GetSafeNormal();
        return Contact + Push * APaddleBall::PushScale(CarSpeed);
    }

    double ElevationOf(const FVector& Velocity)
    {
        return FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, Velocity.Size2D()));
    }
    struct FHitCase
    {
        const TCHAR* Name;
        double Speed;      // car speed, cm/s
        double Offset;     // ball to the side of the car's path, cm
        double Gap;        // distance the car rolls before the bumper reaches the ball, cm
    };

    struct FHitOutcome
    {
        double CarSpeed = 0.0;
        FVector Exit = FVector::ZeroVector;
        double Ratio() const { return CarSpeed > 0.0 ? Exit.Size() / CarSpeed : 0.0; }
        double Elevation() const { return ElevationOf(Exit); }
        double Azimuth() const { return FMath::RadiansToDegrees(FMath::Atan2(Exit.Y, Exit.X)); }
    };
}

bool FPaddleHitStep::Update()
{
    return RunStep();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleBallHitTest, "PaddleLeague.Practice.BallHits",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleBallHitTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    APaddleCar* Car = Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr;
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!Car || !Ball)
    {
        AddError(TEXT("Ball hits require the car and ball"));
        return false;
    }

    static const FHitCase Cases[] = {
        {TEXT("Square 500"), 500.0, 0.0, 100.0},
        {TEXT("Square 1000"), 1000.0, 0.0, 100.0},
        {TEXT("Square 1400"), 1400.0, 0.0, 100.0},
        // At full speed a short run-up can reach the ball before the reset has settled. Start these farther back.
        {TEXT("Square 2300"), 2300.0, 0.0, 267.0},
        // The same hit with the ball a little to the side and the contact on another step.
        {TEXT("Square 1400 left"), 1400.0, -3.0, 105.0},
        {TEXT("Square 1400 right"), 1400.0, 3.0, 109.0},
        {TEXT("Offset 1400 67"), 1400.0, 67.0, 100.0},
        {TEXT("Corner 1400 107"), 1400.0, 107.0, 100.0},
        {TEXT("Corner 2300 107"), 2300.0, 107.0, 267.0},
    };
    TSharedRef<TArray<FHitOutcome>> Results = MakeShared<TArray<FHitOutcome>>();
    Results->SetNum(UE_ARRAY_COUNT(Cases));

    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Cases); ++Index)
    {
        const FHitCase Case = Cases[Index];
        ADD_LATENT_AUTOMATION_COMMAND(FPaddleHitStep(
            [=, this, Began = -1.0, HitAt = -1.0, CarVelocity = FVector::ZeroVector]() mutable
            {
                const double Now = World->GetTimeSeconds();
                if (Began < 0.0)
                {
                    Began = Now;
                    Game->ResetPractice(*Car);
                    const double Start = APaddleCar::HalfLength + APaddleBall::Radius + Case.Gap;
                    Car->ResetTo(FTransform(FVector(-Start, 0, APaddleCar::RideHeight)));
                    Ball->ResetTo(FVector(0, Case.Offset, APaddleBall::Radius + 1));
                    Car->Launch(FVector(Case.Speed, 0, 0));
                    return false;
                }
                if (HitAt < 0.0)
                {
                    if (Ball->GetLastCarHitTime() > Began) HitAt = Now;
                    else if (!Car->IsSettling()) CarVelocity = Car->GetVelocity();
                    if (Now - Began > 2.0)
                    {
                        AddError(FString::Printf(TEXT("%s: the car never hit the ball"), Case.Name));
                        return true;
                    }
                    return false;
                }
                // The step that handled the hit has finished by the next frame.
                if (Now - HitAt < 0.03) return false;
                if (CarVelocity.IsZero())
                {
                    AddError(FString::Printf(TEXT("%s: the car's speed was never read before the hit"), Case.Name));
                    return true;
                }
                FHitOutcome& Result = (*Results)[Index];
                Result.CarSpeed = CarVelocity.Size();
                Result.Exit = Ball->GetLastHitVelocity();
                const FVector Reference = ReferenceSquareHit(Result.CarSpeed);
                AddInfo(FString::Printf(TEXT("Hit %-18s car %5.0f exit %5.0f ratio %.2f elevation %5.1f azimuth %5.1f (square reference %.2f at %.1f, push %.2f)"),
                    Case.Name, Result.CarSpeed, Result.Exit.Size(), Result.Ratio(), Result.Elevation(), Result.Azimuth(),
                    Reference.Size(), ElevationOf(Reference), APaddleBall::PushScale(Result.CarSpeed)));
                AddInfo(FString::Printf(TEXT("   now %s, last push %s"), *Ball->GetVelocity().ToCompactString(), *Ball->GetLastPush().ToCompactString()));
                return true;
            }));
    }

    ADD_LATENT_AUTOMATION_COMMAND(FPaddleHitStep([=, this]
    {
        const TArray<FHitOutcome>& R = *Results;
        auto Scale = [](const FHitOutcome& Hit) { return APaddleBall::PushScale(Hit.CarSpeed); };
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FVector Reference = ReferenceSquareHit(R[Index].CarSpeed);
            TestTrue(FString::Printf(TEXT("%s has the reference strength (%.2f of %.2f)"), Cases[Index].Name, R[Index].Ratio(), Reference.Size()),
                FMath::Abs(R[Index].Ratio() / Reference.Size() - 1.0) < 0.08);
            TestTrue(FString::Printf(TEXT("%s rises like the reference (%.1f of %.1f degrees)"), Cases[Index].Name, R[Index].Elevation(), ElevationOf(Reference)),
                FMath::Abs(R[Index].Elevation() - ElevationOf(Reference)) < 5.0);
        }
        // The same approach gives the same shot.
        for (int32 Index : {4, 5})
        {
            const double Speed = FMath::Abs(R[Index].Exit.Size() / R[2].Exit.Size() - 1.0);
            const double Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(R[Index].Exit.GetSafeNormal().Dot(R[2].Exit.GetSafeNormal()), -1.0, 1.0)));
            TestTrue(FString::Printf(TEXT("%s matches the centred hit (speed %.1f%%, direction %.1f degrees)"), Cases[Index].Name, Speed * 100.0, Turn),
                Speed < 0.05 && Turn < 3.0);
        }
        // Off-centre: the push alone is s * the relative speed, along the line between the centres, and the contact adds to it.
        for (int32 Index : {6, 7, 8})
        {
            TestTrue(FString::Printf(TEXT("%s is no weaker than the push alone (%.2f of the car's speed, push %.2f)"), Cases[Index].Name, R[Index].Ratio(), Scale(R[Index])),
                R[Index].Ratio() > Scale(R[Index]) + 0.25);
            TestTrue(FString::Printf(TEXT("%s goes off to the side (%.1f degrees)"), Cases[Index].Name, R[Index].Azimuth()),
                R[Index].Azimuth() > 8.0);
        }
        TestTrue(TEXT("Further off-centre angles the ball further"), R[7].Azimuth() > R[6].Azimuth());
        Game->ResetPractice(*Car);
        return true;
    }));
    return true;
}

#endif

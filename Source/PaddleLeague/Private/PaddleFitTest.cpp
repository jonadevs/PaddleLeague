#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Count.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleFitCheck.h"
#include "PaddleGameMode.h"
#include "PaddleSkins.h"
#include "PaddleVisuals.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Tests/AutomationCommon.h"

DEFINE_LOG_CATEGORY_STATIC(LogPaddleFit, Log, All);

namespace PaddleFitFixtures
{
    // One deliberate mistake per fixture; None is a car built exactly to the rules.
    enum class EFault : uint8
    {
        None, OvalWheel, OffsetWheel, WideWheel, BodyInWheel, LongBody, ExhaustOff, CollidingPart, NoExhaustMarks
    };

    struct FAssets
    {
        UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
        UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        bool IsValid() const { return Cube && Cone && Sphere && Material; }
    };

    // A tyre as an imported mesh would be: real vertices, round, centred on its pivot, axle along Y.
    PaddleVisuals::FMesh Tyre(double Radius, double HalfWidth)
    {
        PaddleVisuals::FMesh Mesh;
        constexpr int32 Segments = 32;
        for (int32 Segment = 0; Segment < Segments; ++Segment)
        {
            const double A = Segment * 2 * UE_DOUBLE_PI / Segments, B = (Segment + 1) * 2 * UE_DOUBLE_PI / Segments;
            const FVector P(Radius * FMath::Cos(A), 0, Radius * FMath::Sin(A)), Q(Radius * FMath::Cos(B), 0, Radius * FMath::Sin(B));
            const FVector W(0, HalfWidth, 0);
            Mesh.AddFace(P - W, Q - W, Q + W, P + W);
            Mesh.AddTriangle(-W, Q - W, P - W);
            Mesh.AddTriangle(W, P + W, Q + W);
        }
        return Mesh;
    }

    FPaddleCarSkin Car(EFault Fault, const FAssets& Assets)
    {
        FPaddleCarSkin Skin;
        Skin.Build = [Fault, Assets](FPaddleCarSkinTarget& Target)
        {
            AActor& Car = *Target.Car;
            const FPaddleCarLayout Layout; // Synthetic fixtures use the original box-filling skin.
            const auto Box = [&](const FVector& Min, const FVector& Max)
            {
                return PaddleVisuals::AddDecoration(Car, Assets.Cube, FTransform(FRotator::ZeroRotator, (Min + Max) * 0.5, (Max - Min) / 100.0),
                    Assets.Material, FLinearColor::Gray, Target.Root);
            };
            // A body with wheel wells: a deck over the wheels, a centre block between them and the bumpers.
            const double Front = Fault == EFault::LongBody ? 95.0 : 90.5;
            UStaticMeshComponent* Deck = Box({-90.5, -65, -4}, {Front, 65, 29});
            Box({-27, -65, -29}, {27, 65, -4});
            Box({87, -65, -29}, {Front, 65, -4});
            Box({-90.5, -65, -29}, {-87, 65, -4});
            if (Fault == EFault::BodyInWheel) Box({60, -60, -20}, {70, -50, -10});
            if (Fault == EFault::CollidingPart)
            {
                Deck->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                Deck->SetCollisionResponseToAllChannels(ECR_Overlap);
                Deck->SetGenerateOverlapEvents(true);
            }
            for (const double Side : {-1.0, 1.0})
            {
                const double OutletY = Side * (Fault == EFault::ExhaustOff ? 36.0 : Layout.ExhaustOffset);
                if (Fault != EFault::NoExhaustMarks)
                {
                    UStaticMeshComponent* Outlet = PaddleVisuals::AddDecoration(Car, Assets.Cube,
                        FTransform(FRotator::ZeroRotator, FVector(Layout.ExhaustX, OutletY, Layout.ExhaustZ), FVector(0.02, 0.08, 0.08)),
                        Assets.Material, FLinearColor::Black, Target.Root);
                    Outlet->ComponentTags.Add(TEXT("PaddleExhaust"));
                }
                for (int32 Plume = 0; Plume < 2; ++Plume)
                {
                    UStaticMeshComponent* Cone = PaddleVisuals::AddDecoration(Car, Assets.Cone,
                        FTransform(FRotator(-90, 0, 0), FVector(Layout.ExhaustX, Side * Layout.ExhaustOffset, Layout.ExhaustZ)),
                        Assets.Material, FLinearColor::White, Target.Root);
                    Cone->SetVisibility(false);
                    Target.Plumes.Add(Cone);
                }
            }
            for (int32 Index = 0; Index < Target.Hubs.Num(); ++Index)
            {
                const double Radius = Fault == EFault::WideWheel ? 27.0 : Layout.TyreRadius;
                UProceduralMeshComponent* Wheel = PaddleVisuals::AddMesh(Car, Tyre(Radius, 8.5), Assets.Material, FLinearColor::Black,
                    PaddleVisuals::EMeshRole::Visual, Target.Hubs[Index]);
                if (Fault == EFault::OvalWheel && Index == 3) Wheel->SetRelativeScale3D(FVector(1.0, 1.0, 0.9));
                if (Fault == EFault::OffsetWheel && Index == 0) Wheel->SetRelativeLocation(FVector(3.0, 0, 0));
            }
        };
        return Skin;
    }

    enum class EBallFault : uint8 { None, Oval, Large, Offset, Colliding };

    FPaddleBallSkin Ball(EBallFault Fault, const FAssets& Assets)
    {
        FPaddleBallSkin Skin;
        Skin.Build = [Fault, Assets](AActor& Ball, USceneComponent& Root)
        {
            const double Radius = Fault == EBallFault::Large ? 140.0 : APaddleBall::Radius;
            FVector Scale(Radius / 50.0);
            if (Fault == EBallFault::Oval) Scale.Z *= 0.9;
            UStaticMeshComponent* Shell = PaddleVisuals::AddDecoration(Ball, Assets.Sphere,
                FTransform(FRotator::ZeroRotator, Fault == EBallFault::Offset ? FVector(0, 0, 2) : FVector::ZeroVector, Scale),
                Assets.Material, FLinearColor::White, &Root);
            if (Fault == EBallFault::Colliding)
            {
                Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                Shell->SetCollisionResponseToAllChannels(ECR_Overlap);
                Shell->SetGenerateOverlapEvents(true);
            }
        };
        return Skin;
    }

    struct FMassState
    {
        float Mass = 0;
        FVector Centre = FVector::ZeroVector;
        FVector Inertia = FVector::ZeroVector;
    };

    FMassState Mass(const APaddleCar& Car)
    {
        FMassState State;
        if (const auto* Box = Cast<UBoxComponent>(Car.GetRootComponent()))
        {
            if (const FBodyInstance* Body = Box->GetBodyInstance())
            {
                State.Mass = Body->GetBodyMass();
                State.Centre = Body->GetMassSpaceLocal().GetLocation();
                State.Inertia = Body->GetBodyInertiaTensor();
            }
        }
        return State;
    }

    void Log(const TCHAR* What, const FPaddleFitReport& Report)
    {
        TArray<FString> Lines;
        Report.ToText().ParseIntoArrayLines(Lines);
        UE_LOG(LogPaddleFit, Display, TEXT("%s: %s"), What, Lines.IsEmpty() ? TEXT("") : *Lines[0]);
        for (int32 Index = 1; Index < Lines.Num(); ++Index) UE_LOG(LogPaddleFit, Display, TEXT("%s"), *Lines[Index]);
    }
}

// The fixtures are engine basic shapes, whose vertices are only readable on the CPU in editor builds: a cooked game
// drops that copy, so every geometry check would be unavailable. This test therefore exists only in editor builds.
#if WITH_EDITOR
// Proves each check with fixtures: a car and ball built to the rules pass, and one deliberate fault each fails the
// check meant to catch it. Uses the player's car and the ball, then puts the style's own skins back.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFitChecksTest, "PaddleLeague.Fit.Checks",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFitChecksTest::RunTest(const FString& Parameters)
{
    using namespace PaddleFitFixtures;
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleCar* Car = World && World->GetFirstPlayerController() ? Cast<APaddleCar>(World->GetFirstPlayerController()->GetPawn()) : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    const FAssets Assets;
    if (!TestNotNull(TEXT("Car"), Car) || !TestNotNull(TEXT("Ball"), Ball) || !TestNotNull(TEXT("Style"), Game->GetStyle())
        || !TestTrue(TEXT("Engine shapes"), Assets.IsValid())) return false;

    // Pure measurements.
    const PaddleVisuals::FMesh Round = Tyre(25, 8.5);
    PaddleFit::FWheelShape Shape = PaddleFit::MeasureWheel(Round.Vertices);
    TestTrue(TEXT("A 32-sided tyre measures 25 cm and round"), Shape.bValid && FMath::IsNearlyEqual(Shape.Radius, 25.0, 0.01)
        && Shape.Roundness < 0.01 && Shape.Centre.Size() < 0.01 && FMath::IsNearlyEqual(Shape.AxleMax, 8.5, 0.01));
    TArray<FVector> Oval = Round.Vertices;
    for (FVector& Vertex : Oval) Vertex.Z *= 0.9;
    Shape = PaddleFit::MeasureWheel(Oval);
    TestTrue(FString::Printf(TEXT("An oval measures out of round (%.2f cm)"), Shape.Roundness), Shape.Roundness > 2.0);
    TestTrue(TEXT("Inside a tyre is negative"), PaddleFit::DistanceToTyre(FVector(0, 0, 10), PaddleFit::MeasureWheel(Round.Vertices)) < 0);
    TestTrue(TEXT("Clear of a tyre is positive"), FMath::IsNearlyEqual(PaddleFit::DistanceToTyre(FVector(0, 0, 30), PaddleFit::MeasureWheel(Round.Vertices)), 5.0, 0.01));

    const FMassState Before = Mass(*Car);
    const auto Run = [&](EFault Fault)
    {
        Car->ApplySkin(PaddleFitFixtures::Car(Fault, Assets));
        FPaddleFitReport Report;
        PaddleFit::CheckCar(*Car, Report);
        return Report;
    };
    const auto Failed = [](const FPaddleFitReport& Report)
    {
        TArray<FString> Names;
        for (const FPaddleFitCheck& Check : Report.Checks)
        {
            if (Check.Status == EPaddleFitStatus::Fail) Names.Add(Check.Name);
        }
        return Names;
    };
    // The right checks fail, and nothing else does.
    const auto Expect = [&](const TCHAR* Fault, const FPaddleFitReport& Report, const TArray<FString>& Wanted)
    {
        const TArray<FString> Names = Failed(Report);
        for (const FString& Name : Wanted)
        {
            TestTrue(FString::Printf(TEXT("%s fails \"%s\""), Fault, *Name), Names.Contains(Name));
        }
        for (const FString& Name : Names)
        {
            TestTrue(FString::Printf(TEXT("%s fails only what it should, not \"%s\""), Fault, *Name), Wanted.Contains(Name));
        }
        Log(Fault, Report);
    };

    const FPaddleFitReport Good = Run(EFault::None);
    Expect(TEXT("Car built to the rules"), Good, {});
    TestEqual(TEXT("Car built to the rules: nothing unavailable"), Good.Count(EPaddleFitStatus::Unavailable), 0);
    const FMassState Skinned = Mass(*Car);
    TestTrue(TEXT("A skin never changes mass, centre of mass or inertia"), Skinned.Mass == Before.Mass
        && Skinned.Centre.Equals(Before.Centre, 1e-4) && Skinned.Inertia.Equals(Before.Inertia, 1e-3));

    Expect(TEXT("Oval wheel"), Run(EFault::OvalWheel), {TEXT("Wheel right front uniform scale"), TEXT("Wheel right front roundness"),
        TEXT("Wheel right front ground contact through a full turn")});
    Expect(TEXT("Off-centre wheel"), Run(EFault::OffsetWheel), {TEXT("Wheel left rear radius"), TEXT("Wheel left rear roundness"),
        TEXT("Wheel left rear centred on hub"), TEXT("Wheel left rear ground contact through a full turn")});
    {
        const FPaddleFitReport Report = Run(EFault::WideWheel);
        TArray<FString> Wanted;
        for (const TCHAR* Hub : {TEXT("left rear"), TEXT("left front"), TEXT("right rear"), TEXT("right front")})
        {
            Wanted.Add(FString::Printf(TEXT("Wheel %s radius"), Hub));
            Wanted.Add(FString::Printf(TEXT("Wheel %s ground contact through a full turn"), Hub));
        }
        // A bigger tyre may also reach the body; that is a real finding, so accept it but don't require it.
        for (const FString& Name : Failed(Report))
        {
            if (Name.Contains(TEXT("clearance"))) Wanted.Add(Name);
        }
        Expect(TEXT("27 cm wheels"), Report, Wanted);
    }
    Expect(TEXT("Body in the wheel well"), Run(EFault::BodyInWheel), {TEXT("Wheel left front clearance to the body through steering")});
    Expect(TEXT("Long front bumper"), Run(EFault::LongBody), {TEXT("Body front bumper against the collision box")});
    Expect(TEXT("Exhaust outlets 6 cm too wide"), Run(EFault::ExhaustOff), {TEXT("Exhaust outlets on the boost origins")});
    Expect(TEXT("Colliding body part"), Run(EFault::CollidingPart), {TEXT("Car visual-only: collision"),
        TEXT("Car visual-only: channel responses"), TEXT("Car visual-only: overlap events")});
    {
        const FPaddleFitReport Report = Run(EFault::NoExhaustMarks);
        Expect(TEXT("Unmarked exhausts"), Report, {});
        const TArray<const FPaddleFitCheck*> Exhaust = Report.Find(TEXT("Exhaust outlets"));
        TestTrue(TEXT("Unmarked exhausts are reported unavailable, never passed"),
            Exhaust.Num() == 1 && Exhaust[0]->Status == EPaddleFitStatus::Unavailable && Exhaust[0]->bRequired);
        // Strict validation can't pass a car whose exhausts can't be measured; the normal report stays quiet.
        const PaddleFit::FVerdict Strict = PaddleFit::Judge(Report, TEXT("Fixture car"), true);
        TestTrue(TEXT("Strict: unmarked exhausts are an error naming the fix"), Strict.Errors.Num() == 1
            && Strict.Errors[0].Contains(TEXT("Exhaust outlets")) && Strict.Errors[0].Contains(TEXT("Exhaust_L")));
        const PaddleFit::FVerdict Normal = PaddleFit::Judge(Report, TEXT("Fixture car"), false);
        TestTrue(TEXT("Not strict: unmarked exhausts raise no error or warning"), Normal.Errors.IsEmpty() && Normal.Warnings.IsEmpty());
    }
    TestTrue(TEXT("Strict: a car built to the rules has no errors"), PaddleFit::Judge(Good, TEXT("Fixture car"), true).Errors.IsEmpty());
    // An offset skin root: the pivot check and every part measured through it notice.
    {
        Car->ApplySkin(PaddleFitFixtures::Car(EFault::None, Assets));
        USceneComponent* Root = Car->GetSkinRoot();
        const FVector Rest = Root->GetRelativeLocation();
        Root->SetRelativeLocation(Rest + FVector(2, 0, 0));
        FPaddleFitReport Report;
        PaddleFit::CheckCar(*Car, Report);
        Root->SetRelativeLocation(Rest);
        TestTrue(TEXT("Offset skin root fails the pivot check"), Failed(Report).Contains(TEXT("Skin root at chassis origin")));
        Log(TEXT("Offset skin root"), Report);
    }

    // Ball.
    const auto RunBall = [&](EBallFault Fault)
    {
        Ball->ApplySkin(PaddleFitFixtures::Ball(Fault, Assets));
        FPaddleFitReport Report;
        PaddleFit::CheckBall(*Ball, Report);
        return Report;
    };
    Expect(TEXT("Ball built to the rules"), RunBall(EBallFault::None), {});
    Expect(TEXT("Oval ball"), RunBall(EBallFault::Oval), {TEXT("Ball shell radius"), TEXT("Ball shell has no flat spots")});
    Expect(TEXT("140 cm ball"), RunBall(EBallFault::Large), {TEXT("Ball shell radius"), TEXT("Ball details stand proud by at most")});
    Expect(TEXT("Ball shell 2 cm off centre"), RunBall(EBallFault::Offset), {TEXT("Ball shell centred"), TEXT("Ball shell has no flat spots")});
    Expect(TEXT("Colliding ball shell"), RunBall(EBallFault::Colliding), {TEXT("Ball visual-only: collision"), TEXT("Ball visual-only: channel responses"),
        TEXT("Ball visual-only: overlap events")});

    // Put the style's skins back.
    Game->GetStyle()->SkinCar(*Car, false);
    Game->GetStyle()->SkinBall(*Ball);
    const FMassState After = Mass(*Car);
    TestTrue(TEXT("Mass properties unchanged after the fixtures"), After.Mass == Before.Mass && After.Centre.Equals(Before.Centre, 1e-4));
    return true;
}
#endif // WITH_EDITOR

// How a report turns into errors and warnings, from synthetic reports, so it runs in packaged builds too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFitStrictTest, "PaddleLeague.Fit.Strict",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFitStrictTest::RunTest(const FString& Parameters)
{
    FPaddleFitReport Report;
    Report.Add(TEXT("Wheel left front radius"), true, TEXT("25 cm"), TEXT("25 cm"));
    Report.Add(TEXT("Body roof against the collision box"), false, TEXT("within 2 cm"), TEXT("3 cm out"));
    Report.AddUnavailable(TEXT("Body geometry"), TEXT("readable body vertices"), TEXT("no CPU copy of any body mesh (run in the editor, or enable Allow CPU Access)"));
    Report.AddUnavailable(TEXT("Wheel left front uniform scale"), TEXT("uniform scale on imported meshes"), TEXT("engine primitives"), false);
    TestEqual(TEXT("One required check is unmeasured"), Report.MissingRequired().Num(), 1);
    TestTrue(TEXT("The text marks required and optional gaps"), Report.ToText().Contains(TEXT("N/A (required)  Body geometry"))
        && Report.ToText().Contains(TEXT("N/A (optional)  Wheel left front uniform scale")));

    const PaddleFit::FVerdict Normal = PaddleFit::Judge(Report, TEXT("Test car"), false);
    TestTrue(TEXT("Not strict: the miss is a warning, nothing is an error"), Normal.Errors.IsEmpty() && Normal.Warnings.Num() == 1
        && Normal.Warnings[0].Contains(TEXT("Body roof")));
    const PaddleFit::FVerdict Strict = PaddleFit::Judge(Report, TEXT("Test car"), true);
    TestTrue(TEXT("Strict: the miss and the unmeasured required check are errors"), Strict.Warnings.IsEmpty() && Strict.Errors.Num() == 2);
    TestTrue(TEXT("Strict: the unmeasured error says what is missing and how to fix it"), Strict.Errors.ContainsByPredicate([](const FString& Error)
        { return Error.Contains(TEXT("Test car Body geometry could not be measured")) && Error.Contains(TEXT("Allow CPU Access")); }));
    TestFalse(TEXT("Strict: an optional check that doesn't apply is never an error"), Strict.Errors.ContainsByPredicate([](const FString& Error)
        { return Error.Contains(TEXT("uniform scale")); }));

    FPaddleFitReport OnlyOptional;
    OnlyOptional.Add(TEXT("Ball shell radius"), true, TEXT("137 cm"), TEXT("137 cm"));
    OnlyOptional.AddUnavailable(TEXT("Wheel right rear uniform scale"), TEXT("uniform scale on imported meshes"), TEXT("engine primitives"), false);
    TestTrue(TEXT("Strict: passing checks plus optional gaps pass"), PaddleFit::Judge(OnlyOptional, TEXT("Test car"), true).Errors.IsEmpty());
    TestEqual(TEXT("Strict: an empty report is an error, not a pass"), PaddleFit::Judge(FPaddleFitReport(), TEXT("Test car"), true).Errors.Num(), 1);
    TestTrue(TEXT("Not strict: an empty report is only reported"), PaddleFit::Judge(FPaddleFitReport(), TEXT("Test car"), false).Errors.IsEmpty());
    return true;
}

// Measures the live car, bot and ball of the style on screen, and logs every measurement with expected and actual
// values. Run it with the new car and ball to see exactly what is off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleFitCurrentTest, "PaddleLeague.Fit.Current",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleFitCurrentTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddleGameMode* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
    APaddleCar* Car = World && World->GetFirstPlayerController() ? Cast<APaddleCar>(World->GetFirstPlayerController()->GetPawn()) : nullptr;
    APaddleBall* Ball = Game ? Game->GetBall() : nullptr;
    if (!TestNotNull(TEXT("Car"), Car) || !TestNotNull(TEXT("Ball"), Ball) || !TestNotNull(TEXT("Style"), Game->GetStyle())) return false;
    const FString Style = PaddleStyle::GetName(Game->GetStyle()->GetStyle());
    const auto& Model = PaddleSkins::Equipped(World);
    const TInlineComponentArray<UStaticMeshComponent*> Parts(Car);
    TestTrue(FString::Printf(TEXT("Equipped body %s is present"), Model.Label),
        !Model.Body ? !Car->GetComponentsByTag(USceneComponent::StaticClass(), Model.Id).IsEmpty() :
        Parts.ContainsByPredicate([&Model](const UStaticMeshComponent* Part)
        {
            return GetNameSafe(Part->GetStaticMesh()) == Model.Body;
        }));
    TestEqual(TEXT("Active layout follows the equipped car"), Car->GetVisualLayout().bKestrel, Model.Layout.bKestrel);
    TestEqual(TEXT("Active width follows the equipped car"), Car->GetVisualLayout().BodyBounds.HalfWidth,
        Model.Layout.BodyBounds.HalfWidth);
    if (Model.Layout.bKestrel)
    {
        // Missing separate pieces can leave the overall body bounds unchanged.
        const auto Instances = [&Parts](FName Name) -> int32
        {
            return Algo::CountIf(Parts, [Name](const UStaticMeshComponent* Part)
            {
                return !Part->ComponentHasTag(TEXT("PaddleInk")) && Part->GetStaticMesh()
                    && Part->GetStaticMesh()->GetFName() == Name;
            });
        };
        TestEqual(TEXT("Kestrel glazing"), Instances(TEXT("SM_KestrelGlass")), 1);
        TestEqual(TEXT("Kestrel outlets"), Instances(TEXT("SM_KestrelOutlet")), 2);
        TestEqual(TEXT("Kestrel wheels"), Instances(TEXT("SM_KestrelWheel")), 4);
        TestEqual(TEXT("Kestrel fixed brakes"), Instances(TEXT("SM_KestrelBrake")), 4);
        for (const USceneComponent* Hub : Car->GetWheelHubs())
        {
            const auto Bracket = Hub->GetAttachChildren().FindByPredicate([](const USceneComponent* Child)
            {
                return Child->ComponentHasTag(TEXT("PaddleBrake"));
            });
            if (TestTrue(TEXT("Each hub carries a brake bracket"), Bracket != nullptr))
            {
                TestTrue(TEXT("Brake remains upright as the hub turns"),
                    (*Bracket)->GetUpVector().Equals(Car->GetActorUpVector(), .001));
            }
        }
    }
    FPaddleFitReport CarReport, BallReport;
    PaddleFit::CheckCar(*Car, CarReport);
    PaddleFit::CheckBall(*Ball, BallReport);
    PaddleFitFixtures::Log(*FString::Printf(TEXT("%s car"), *Style), CarReport);
    PaddleFitFixtures::Log(*FString::Printf(TEXT("%s ball"), *Style), BallReport);
    // Classic predates the fit rules, so by default a miss is a visible warning. Pass -FitStrict when checking the
    // new car and ball: then every miss fails the test.
    // In strict mode a required check that could not be measured (no CPU mesh data, no exhaust marks, ...) is an
    // error too, so strict validation never passes without measuring. Packaged builds normally run without
    // -FitStrict: there missing CPU data is expected and only logged.
    const bool bStrict = FParse::Param(FCommandLine::Get(), TEXT("FitStrict"));
    int32 Misses = 0, Unmeasured = 0;
    for (const TPair<const FPaddleFitReport*, const TCHAR*>& Part : {TPair<const FPaddleFitReport*, const TCHAR*>(&CarReport, TEXT("car")),
        TPair<const FPaddleFitReport*, const TCHAR*>(&BallReport, TEXT("ball"))})
    {
        const PaddleFit::FVerdict Verdict = PaddleFit::Judge(*Part.Key, FString::Printf(TEXT("%s %s"), *Style, Part.Value), bStrict);
        for (const FString& Message : Verdict.Errors) AddError(Message);
        for (const FString& Message : Verdict.Warnings) AddWarning(Message);
        Misses += Part.Key->Count(EPaddleFitStatus::Fail);
        Unmeasured += Part.Key->MissingRequired().Num();
    }
    UE_LOG(LogPaddleFit, Display, TEXT("Fit.Current %s: %d checks missed, %d required checks not measured (%s)"), *Style, Misses, Unmeasured,
        bStrict ? TEXT("strict: both are errors") : TEXT("report only; -FitStrict makes them errors"));
    return true;
}

#endif

#include "PaddleCar.h"

#include "Camera/CameraTypes.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCourtQuery.h"
#include "PaddleAudio.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddlePhysics.h"
#include "PaddleVisuals.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr double DriveAcceleration = 1600.0 * PaddlePhysics::SpeedScale;
    constexpr double CounterThrottleAcceleration = 4550.0;
    constexpr double BoostAcceleration = 1040.0 * PaddlePhysics::SpeedScale;
    constexpr double AirBoostAcceleration = 3000.0;
    constexpr double BoostPerSecond = 32.0;
    constexpr double JumpSpeed = 485.0;
    constexpr double JumpHoldAcceleration = 1050.0;
    constexpr double JumpHoldDuration = 0.16;
    constexpr double SecondJumpWindow = 1.25;
    constexpr double AirJumpSpeed = 415.0;
    constexpr double MaxFlipSpin = 5.5;
    constexpr double DodgeSpeed = 500.0 * PaddlePhysics::SpeedScale;
    constexpr double DodgeDeadZone = 0.28;
    constexpr double WheelTravel = 33.0;
    constexpr double GroundAdhesion = 420.0;
    constexpr double LengthScale = APaddleCar::HalfLength / 126.0;
    constexpr double WheelBaseHalf = 78.0 * LengthScale;
    constexpr double WidthScale = APaddleCar::HalfWidth / 91.0;
    constexpr double WheelRadius = 25.0;
    constexpr double CameraScale = FPaddlePreferences::CameraScale;
    constexpr double TrackHalf = 75.0 * WidthScale;
    constexpr double ExhaustX = -APaddleCar::HalfLength + 1.0;
    constexpr double ExhaustOffset = 42.0 * WidthScale;
    constexpr double EmberLifetime = 0.29;
    constexpr double EmberInterval = 0.016;
    // Rear-wheel trails: seconds a point lasts, travel between points, most points per side, and ribbon size.
    constexpr double TrailLife = 0.45;
    constexpr double TrailSpacing = 30.0;
    constexpr int32 MaxTrailPoints = 80;
    constexpr double TrailWidth = 9.0;
    constexpr double TrailThickness = 4.0;
    // Camera pullback at supersonic speed: fraction of the camera distance, seconds to ease in or out.
    constexpr double PullbackFraction = 0.03;
    constexpr double PullbackSeconds = 0.2;

    struct FBodySection
    {
        double X;
        double HalfWidth;
        double Bottom;
        double Top;
    };

    PaddleVisuals::FMesh BuildLoft(TArrayView<const FBodySection> Sections, double Chamfer)
    {
        using FCrossSection = TStaticArray<FVector, 8>;
        const auto Ring = [Chamfer](const FBodySection& Section) -> FCrossSection
        {
            const double W = Section.HalfWidth;
            const double B = Section.Bottom;
            const double T = Section.Top;
            const double X = Section.X;
            return { FVector(X, -W + Chamfer, B), FVector(X, W - Chamfer, B), FVector(X, W, B + Chamfer),
                FVector(X, W, T - Chamfer), FVector(X, W - Chamfer, T), FVector(X, -W + Chamfer, T),
                FVector(X, -W, T - Chamfer), FVector(X, -W, B + Chamfer) };
        };
        PaddleVisuals::FMesh Hull;
        FCrossSection Previous = Ring(Sections[0]);
        for (int32 Section = 1; Section < Sections.Num(); ++Section)
        {
            const FCrossSection Current = Ring(Sections[Section]);
            for (int32 Side = 0; Side < 8; ++Side)
            {
                const int32 Next = (Side + 1) % 8;
                Hull.AddFace(Previous[Side], Previous[Next], Current[Next], Current[Side]);
            }
            Previous = Current;
        }
        for (const int32 End : {0, Sections.Num() - 1})
        {
            const FCrossSection Section = Ring(Sections[End]);
            const FVector Center = (Section[0] + Section[4]) * 0.5;
            for (int32 Side = 0; Side < 8; ++Side)
            {
                const int32 Next = (Side + 1) % 8;
                Hull.AddTriangle(Center, Section[End == 0 ? Next : Side], Section[End == 0 ? Side : Next]);
            }
        }
        return Hull;
    }
}

APaddleCar::APaddleCar()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    bUseControllerRotationYaw = false;
    bUseControllerRotationPitch = false;
    bUseControllerRotationRoll = false;

    Chassis = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
    SetRootComponent(Chassis);
    CourtAudio = CreateDefaultSubobject<UPaddleAudio>(TEXT("CourtAudio"));
    CourtAudio->SetupAttachment(Chassis);
    CourtAudio->bAutoActivate = false;
    Chassis->InitBoxExtent(FVector(HalfLength, HalfWidth, RoofHeight));
    Chassis->SetCollisionProfileName(TEXT("Pawn"));
    Chassis->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Chassis->SetCollisionObjectType(ECC_Pawn);
    Chassis->SetCollisionResponseToAllChannels(ECR_Block);
    Chassis->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Chassis->SetGenerateOverlapEvents(false);
    Chassis->BodyInstance.bUseCCD = true;
    Chassis->SetNotifyRigidBodyCollision(true);
    Chassis->SetLinearDamping(0.01f);
    Chassis->SetAngularDamping(0.45f);
    Chassis->SetSimulatePhysics(true);

    BoostLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BoostLight"));
    BoostLight->SetupAttachment(Chassis);
    BoostLight->SetRelativeLocation(FVector(-175 * LengthScale, 0, 2));
    BoostLight->SetLightColor(FColor(68, 208, 255));
    BoostLight->SetAttenuationRadius(400.0f);
    BoostLight->SetIntensity(0.0f);
    BoostLight->SetCastShadows(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
    CubeMesh = Cube.Object;
    CylinderMesh = Cylinder.Object;
    ConeMesh = Cone.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();
    GlowMaterial = PaddleVisuals::FindGlowMaterial();

    BoostEmbers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BoostEmbers"));
    BoostEmbers->SetupAttachment(Chassis);
    BoostEmbers->SetAbsolute(true, true, true);
    BoostEmbers->SetStaticMesh(CubeMesh);
    BoostEmbers->SetCollisionProfileName(TEXT("NoCollision"));
    BoostEmbers->SetCanEverAffectNavigation(false);
    BoostEmbers->SetCastShadow(false);
    BoostEmbers->SetVisibility(false);

    SpeedTrailRibbons = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SpeedTrailRibbons"));
    SpeedTrailRibbons->SetupAttachment(Chassis);
    SpeedTrailRibbons->SetAbsolute(true, true, true);
    SpeedTrailRibbons->SetStaticMesh(CubeMesh);
    SpeedTrailRibbons->SetCollisionProfileName(TEXT("NoCollision"));
    SpeedTrailRibbons->SetCanEverAffectNavigation(false);
    SpeedTrailRibbons->SetCastShadow(false);
    SpeedTrailRibbons->SetVisibility(false);

    JumpBurst = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("JumpBurst"));
    JumpBurst->SetupAttachment(Chassis);
    JumpBurst->SetAbsolute(true, true, true);
    JumpBurst->SetStaticMesh(CubeMesh);
    JumpBurst->SetCollisionProfileName(TEXT("NoCollision"));
    JumpBurst->SetCanEverAffectNavigation(false);
    JumpBurst->SetCastShadow(false);
    JumpBurst->SetVisibility(false);
}

void APaddleCar::BeginPlay()
{
    Super::BeginPlay();

    UPhysicalMaterial* Surface = NewObject<UPhysicalMaterial>(this);
    Surface->Friction = 0.02f;
    Surface->bOverrideFrictionCombineMode = true;
    Surface->FrictionCombineMode = EFrictionCombineMode::Min;
    Surface->Restitution = 0.0f;
    Surface->bOverrideRestitutionCombineMode = true;
    Surface->RestitutionCombineMode = EFrictionCombineMode::Min;
    Chassis->SetPhysMaterialOverride(Surface);
    Chassis->SetMassOverrideInKg(NAME_None, PaddlePhysics::CarMassKg, true);
    Chassis->SetCenterOfMass(MassOffset());
    PaddlePhysics::SetSpeedLimit(Chassis->BodyInstance, PaddlePhysics::MaxSpeed);
    BuildBodywork();
    if (!bBot) CourtAudio->Start();
}

void APaddleCar::PlayContact(double Speed) const
{
    if (bBot)
    {
        const APlayerController* Local = GetWorld()->GetFirstPlayerController();
        if (const APaddleCar* Player = Local ? Cast<APaddleCar>(Local->GetPawn()) : nullptr)
        {
            if (Player != this) Player->PlayContact(Speed * 0.45);
        }
        return;
    }
    CourtAudio->Inputs->Strike.Store(FMath::Clamp(Speed / 2600.0, 0.18, 1.0));
}

void APaddleCar::PlayGoal() const
{
    CourtAudio->Inputs->Goal.Store(true);
}

void APaddleCar::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    PlayerInputComponent->BindAxis(TEXT("Throttle"));
    PlayerInputComponent->BindAxis(TEXT("Steer"));
    PlayerInputComponent->BindAxis(TEXT("Powerslide"));
    PlayerInputComponent->BindAxis(TEXT("AirPitch"));
    PlayerInputComponent->BindAxis(TEXT("AirRoll"));
    PlayerInputComponent->BindAxis(TEXT("DirectionalRoll"));
    PlayerInputComponent->BindAxis(TEXT("Boost"));
    PlayerInputComponent->BindAxis(TEXT("RearView"));
    PlayerInputComponent->BindAxis(TEXT("JumpHold"));
    PlayerInputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &APaddleCar::QueueJump);
    PlayerInputComponent->BindAction(TEXT("ResetPractice"), IE_Pressed, this, &APaddleCar::ResetPractice);
    PlayerInputComponent->BindAction(TEXT("BallCam"), IE_Pressed, this, &APaddleCar::ToggleBallCamera);
}

double APaddleCar::GetRespawnDelay() const
{
    return FMath::Max(0.0, RespawnAt - GetWorld()->GetTimeSeconds());
}

bool APaddleCar::TryDemolish(APaddleCar& Victim, double DeltaSeconds)
{
    const PaddlePhysics::FBody* Self = GetStepBody();
    const PaddlePhysics::FBody* Other = Victim.GetStepBody();
    if (!Self || !Other || IsOut() || Victim.IsOut() || SupersonicGrace <= 0) return false;
    // Runs before the step solves contacts, so both velocities are from before the crash.
    const FTransform Pose = PaddlePhysics::Pose(*Self);
    const FTransform VictimPose = PaddlePhysics::Pose(*Other);
    const FVector Nose = Pose.GetUnitAxis(EAxis::X);
    const FVector Velocity = Self->V();
    const double Closing = (Velocity - FVector(Other->V())).Dot(Nose);
    if (Velocity.Dot(Nose) < 3200 || Closing < 2000
        || Nose.Dot((VictimPose.GetLocation() - Pose.GetLocation()).GetSafeNormal()) < 0.85)
    {
        return false;
    }
    FVector Face;
    const double Gap = Victim.DistanceToBody(VictimPose, Pose.GetLocation() + Nose * HalfLength, Face);
    if (Gap > Closing * DeltaSeconds + 2.0 || Nose.Dot(-Face) < 0.85) return false;
    Victim.RespawnAt = GetWorld()->GetTimeSeconds() + 2.5;
    Victim.bRemovePending = true;
    PlayContact(3000);
    return true;
}

void APaddleCar::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bRemovePending)
    {
        // A demolition from the physics step. Collision changes have to happen out here.
        bRemovePending = false;
        SetActorHiddenInGame(true);
        Chassis->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Chassis->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
    }
    for (const FPendingBurst& Burst : PendingBursts)
    {
        SpawnJumpBurst(Burst.Origin, Burst.Normal, Burst.Strength);
    }
    PendingBursts.Reset();
    UpdateJumpBurst(DeltaSeconds);

    APaddleGameMode* Mode = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (IsOut() || (Mode && !Mode->CanDrive()))
    {
        if (!bBot && Mode) Mode->SubmitStepInput(Controls);
        CourtAudio->Inputs->Speed.Store(0);
        CourtAudio->Inputs->Throttle.Store(0);
        CourtAudio->Inputs->Boost.Store(0);
        UpdateBoostVisuals(DeltaSeconds, false);
        return;
    }
    const auto Axis = [this](FName Name) { return bBot ? 0.0f : GetInputAxisValue(Name); };
    const APaddlePlayerController* Player = Cast<APaddlePlayerController>(GetController());
    const auto Gamepad = [Player](EPaddleControl Control)
    {
        return Player ? Player->GetGamepadValue(Control) : 0.0f;
    };

    // Sample the controls for the physics steps until the next frame. The bot sets its own inside the step.
    if (!bBot)
    {
        Controls.Throttle = FMath::Clamp(Axis(TEXT("Throttle"))
            + Gamepad(EPaddleControl::Accelerate) - Gamepad(EPaddleControl::Reverse), -1.0f, 1.0f);
        Controls.Steering = FMath::Clamp(Axis(TEXT("Steer"))
            + Gamepad(EPaddleControl::SteerRight) - Gamepad(EPaddleControl::SteerLeft), -1.0f, 1.0f);
        Controls.Pitch = FMath::Clamp(Axis(TEXT("AirPitch"))
            + Gamepad(EPaddleControl::PitchUp) - Gamepad(EPaddleControl::PitchDown), -1.0f, 1.0f);
        Controls.bFreeRoll = Axis(TEXT("AirRoll")) > 0.5f || Gamepad(EPaddleControl::AirRoll) > 0.5f;
        Controls.Roll = FMath::Clamp(Axis(TEXT("DirectionalRoll")) + (Controls.bFreeRoll ? Controls.Steering : 0.0)
            + Gamepad(EPaddleControl::AirRollRight) - Gamepad(EPaddleControl::AirRollLeft), -1.0f, 1.0f);
        Controls.bPowerslide = Axis(TEXT("Powerslide")) > 0.5f || Gamepad(EPaddleControl::Powerslide) > 0.5f;
        Controls.bBoost = Axis(TEXT("Boost")) > 0.5f || Gamepad(EPaddleControl::Boost) > 0.5f;
        const bool bPadJump = Gamepad(EPaddleControl::Jump) > 0.5f;
        if (bPadJump && !bGamepadJumpHeld) ++Controls.JumpPresses;
        bGamepadJumpHeld = bPadJump;
        Controls.bJumpHeld = bPadJump || Axis(TEXT("JumpHold")) > 0.5f;
        if (Mode) Mode->SubmitStepInput(Controls);
    }

    const bool bCameraPressed = Gamepad(EPaddleControl::BallCam) > 0.5f;
    const bool bLookBack = Gamepad(EPaddleControl::RearView) > 0.5f || Axis(TEXT("RearView")) > 0.5f;
    if (bRearView != bLookBack)
    {
        bRearView = bLookBack;
        bCameraInitialized = false;
        CameraSide = 0.0;
    }
    if (bCameraPressed && !bGamepadCameraHeld)
    {
        ToggleBallCamera();
    }
    bGamepadCameraHeld = bCameraPressed;

    const bool bResetPressed = Gamepad(EPaddleControl::ResetPractice) > 0.5f;
    if (bResetPressed && !bGamepadResetHeld)
    {
        ResetPractice();
    }
    bGamepadResetHeld = bResetPressed;

    // Wheels, sound and boost effects follow the smoothed car the player sees.
    const FVector Velocity = GetVelocity();
    const double ForwardSpeed = FVector::DotProduct(Velocity, GetActorForwardVector());
    WheelAngle = FMath::UnwindDegrees(WheelAngle - FMath::RadiansToDegrees(ForwardSpeed * DeltaSeconds / WheelRadius));
    SteerAngle = FMath::FInterpTo(SteerAngle, (bBot ? StepControls : Controls).Steering * 28.0, DeltaSeconds, 14.0);
    for (USceneComponent* Hub : WheelHubs)
    {
        const double Yaw = Hub->GetRelativeLocation().X > 0.0 ? SteerAngle : 0.0;
        Hub->SetRelativeRotation(FRotator(WheelAngle, Yaw, 0));
    }
    UpdateBoostVisuals(DeltaSeconds, bBoosting);
    CourtAudio->Inputs->Throttle.Store(FMath::Abs(Pedal));
    CourtAudio->Inputs->Speed.Store(FMath::Min(1.0, Velocity.Size() / PaddlePhysics::MaxSpeed));
    CourtAudio->Inputs->Boost.Store(bBoosting ? 1.0f : 0.0f);
}

void APaddleCar::StepPhysics(double DeltaSeconds, const FPaddleCourtQuery& Court, APaddleBall* Ball, bool bCanDrive, bool bKickoff)
{
    PaddlePhysics::FBody* Body = GetStepBody();
    if (!Body || IsOut())
    {
        // Keep a press made together with a reset for the first step at the new spot.
        if (Pending.IsReady()) JumpPressesUsed = FMath::Max(JumpPressesUsed, StepControls.JumpPresses);
        bBoosting = false;
        Pedal = 0.0;
        return;
    }
    const FTransform Pose = PaddlePhysics::Pose(*Body);
    const FVector ActorUp = Pose.GetUnitAxis(EAxis::Z);
    const FVector ActorForward = Pose.GetUnitAxis(EAxis::X);
    const FVector ActorRight = Pose.GetUnitAxis(EAxis::Y);
    // Keep suspension working while input is locked during a countdown.
    if (!bCanDrive)
    {
        JumpPressesUsed = FMath::Max(JumpPressesUsed, StepControls.JumpPresses);
        StepControls = {};
        StepControls.JumpPresses = JumpPressesUsed;
    }
    else if (bBot && Ball)
    {
        DriveBot(*Body, Pose, *Ball, bKickoff, DeltaSeconds);
    }
    const double Throttle = StepControls.Throttle;
    const double Steering = StepControls.Steering;
    const double Pitch = StepControls.Pitch;
    const FVector2D DodgeInput(-Pitch, Steering);
    const bool bPowerslide = StepControls.bPowerslide;
    // Input from before a reset can still arrive. Only a count above the last used one is a new press.
    const bool bJumpPressed = StepControls.JumpPresses > JumpPressesUsed;
    JumpPressesUsed = FMath::Max(JumpPressesUsed, StepControls.JumpPresses);

    if ((TurnOverRemaining > 0.0 || JumpState != EJumpState::Grounded)
        && StepBodyContact(*Body, Pose, Court, bJumpPressed, DeltaSeconds))
    {
        bOnDrivingSurface = bBoosting = false;
        Pedal = 0.0;
        return;
    }

    const FVector Velocity = Body->V();
    const double TotalSpeed = Velocity.Size();
    if (TotalSpeed >= PaddlePhysics::Supersonic) SupersonicGrace = 1.0;
    else if (TotalSpeed < PaddlePhysics::Supersonic - 100 * PaddlePhysics::SpeedScale) SupersonicGrace = 0;
    else SupersonicGrace = FMath::Max(0.0, SupersonicGrace - DeltaSeconds);
    bool bTouchingGround = false;
    double Clearance = RideHeight + WheelTravel;
    FVector SurfaceTurnRate;
    const FVector GroundNormal = FindGroundNormal(Pose, Velocity, Court, bTouchingGround, Clearance, SurfaceTurnRate);
    // The curve is built from flat strips, so the measured turn rate steps each time a wheel probe
    // crosses a seam. A short filter removes that buzz without delaying the turn into the bank.
    FilteredTurnRate = FMath::Lerp(FilteredTurnRate, SurfaceTurnRate, 1.0 - FMath::Exp(-40.0 * DeltaSeconds));
    const double NormalSpeed = FVector::DotProduct(Velocity, GroundNormal);
    if (JumpState == EJumpState::Launching && !bTouchingGround)
    {
        JumpState = EJumpState::Timed;
    }
    if (JumpState == EJumpState::Timed || JumpState == EJumpState::Launching)
    {
        SecondJumpRemaining -= DeltaSeconds;
        if (SecondJumpRemaining <= 0.0)
        {
            JumpState = EJumpState::Spent;
        }
    }
    // Keep traction over small seams, but only renew a jump on actual wheel contact.
    if (JumpState == EJumpState::Grounded && GroundNormal.IsNearlyZero())
    {
        JumpState = EJumpState::Free;
    }
    const bool bLanding = bTouchingGround && NormalSpeed < 70.0
        && JumpState != EJumpState::Launching && JumpState != EJumpState::Grounded;
    if (bLanding)
    {
        JumpState = EJumpState::Grounded;
        FlipStep = PitchLockSteps;
        JumpHoldRemaining = 0.0;
    }
    const bool bGrounded = JumpState == EJumpState::Grounded;
    const FVector Up = bGrounded ? GroundNormal : FVector::UpVector;
    const FVector Forward = bGrounded
        ? FVector::VectorPlaneProject(ActorForward, Up).GetSafeNormal()
        : ActorForward;
    const FVector Right = FVector::CrossProduct(Up, Forward);
    const double ForwardSpeed = FVector::DotProduct(Velocity, Forward);
    const double SidewaysSpeed = FVector::DotProduct(Velocity, Right);

    if (bGrounded && bTouchingGround && bJumpPressed)
    {
        JumpDirection = GroundNormal;
        JumpHoldRemaining = JumpHoldDuration;
        JumpState = EJumpState::Launching;
        SecondJumpRemaining = SecondJumpWindow;
        PaddlePhysics::AddVelocity(*Body, JumpDirection * JumpSpeed);
        PendingBursts.Add({Pose.GetLocation() - GroundNormal * RideHeight, GroundNormal, 1.0});
        if (!bBot) CourtAudio->Inputs->Jump.Store(1.0f);
    }
    else if (bJumpPressed && !bGrounded && JumpState != EJumpState::Spent)
    {
        UseSecondJump(*Body, Pose, DodgeInput);
    }
    bOnDrivingSurface = JumpState == EJumpState::Grounded;
    const double BoostFrameCost = BoostPerSecond * DeltaSeconds;
    const double BoostUsed = StepControls.bBoost ? FMath::Min(BoostCharge, BoostFrameCost) : 0.0;
    if (bOnDrivingSurface && Ball)
    {
        Ball->ApplyBallControl(*this, Pose, Velocity, BoostUsed > 0.0);
    }

    double ForwardAcceleration = bGrounded ? -FMath::Clamp(ForwardSpeed * 1.6, -540.0, 540.0) : 0.0;
    Pedal = BoostUsed > 0.0 ? 1.0 : Throttle;
    if (bGrounded && !FMath::IsNearlyZero(Pedal))
    {
        if (Pedal * ForwardSpeed < 0.0)
        {
            ForwardAcceleration = Pedal * CounterThrottleAcceleration;
        }
        else
        {
            // Motor torque falls with road speed. Keep momentum gained from a dodge or boost.
            const double RoadSpeed = FMath::Abs(ForwardSpeed);
            const double Demand = PaddlePhysics::MotorLimit * FMath::Abs(Pedal) - RoadSpeed;
            const double Pull = DriveAcceleration * (1.0 - 0.9 * FMath::Min(1.0, RoadSpeed / PaddlePhysics::MotorLimit));
            const double Hold = 0.01 * RoadSpeed + 27.0;
            ForwardAcceleration = FMath::Sign(Pedal) * (FMath::Clamp(Demand * 20.0, 0.0, Pull) + Hold * FMath::Abs(Pedal));
        }
    }

    bBoosting = BoostUsed > 0.0;
    if (bBoosting)
    {
        BoostCharge -= BoostUsed;
        ForwardAcceleration += (bOnDrivingSurface ? BoostAcceleration : AirBoostAcceleration) * BoostUsed / BoostFrameCost;
    }

    const double HeldThisStep = StepControls.bJumpHeld ? FMath::Min(JumpHoldRemaining, DeltaSeconds) : 0.0;
    JumpHoldRemaining = StepControls.bJumpHeld ? JumpHoldRemaining - HeldThisStep : 0.0;
    const double JumpThrust = HeldThisStep > 0.0 ? JumpHoldAcceleration * HeldThisStep / DeltaSeconds : 0.0;
    SlideBlend = bPowerslide ? 1.0 : FMath::Max(0.0, SlideBlend - DeltaSeconds / 0.14);
    const double Grip = FMath::Lerp(10.0, 1.15, SlideBlend);
    const double SidewaysAcceleration = bGrounded ? FMath::Clamp(-SidewaysSpeed * Grip, -6000.0, 6000.0) : 0.0;
    // Let a slow car slide back down. At speed the tires hold a line across a bank or wall.
    const double Traction = FMath::Clamp(Velocity.Size() / 850.0, 0.0, 1.0);
    FVector Adhesion = FVector::ZeroVector;
    if (bOnDrivingSurface)
    {
        const FVector Gravity(0, 0, GetWorld()->GetGravityZ());
        // The upper curve guides the car onto the ceiling. Gravity peels it off the flat part.
        const double Hold = FMath::SmoothStep(-0.99, -0.65, Up.Z);
        Adhesion = -Up * (GroundAdhesion + 1250.0 * Traction * (1.0 - Up.Z)) * Hold
            - FVector::VectorPlaneProject(Gravity, Up) * Traction;

        // The box sits above the floor. A unilateral wheel reaction supports the
        // mass against gravity and adhesion, without pulling a jump back down.
        const double Restore = FMath::Clamp((RideHeight - Clearance) * 28.0, -500.0, 500.0);
        const double NormalForce = Adhesion.Dot(Up) + GetWorld()->GetGravityZ() * Up.Z;
        const double Support = (Restore - NormalSpeed) / DeltaSeconds - NormalForce;
        Adhesion += Up * FMath::Max(0.0, Support);
    }
    // On the new half-pipe, each fixed step projects the previous tangent
    // onto the next one. Return only that geometric loss, never the impulse
    // from a landing or the energy lost to braking, steering or drag.
    if (bOnDrivingSurface && !bLanding && NormalSpeed < 0.0
        && FMath::Abs(Pose.GetLocation().X) > APaddleArena::HalfLength + APaddleArena::GoalDepth - APaddleArena::GoalHeight * 0.5
        && FMath::Abs(Pose.GetLocation().Y) < APaddleArena::GoalHalfWidth && Pose.GetLocation().Z < APaddleArena::GoalHeight)
    {
        const FVector Tangent = FVector::VectorPlaneProject(Velocity, Up);
        const double BendSpeed = FMath::Min(-NormalSpeed, FMath::Abs(SurfaceTurnRate.Y * Tangent.Size() * DeltaSeconds));
        const double PreservedSpeed = FMath::Sqrt(Tangent.SizeSquared() + FMath::Square(BendSpeed));
        PaddlePhysics::AddVelocity(*Body, Tangent.GetSafeNormal() * (PreservedSpeed - Tangent.Size()));
    }
    const FVector Acceleration = Forward * ForwardAcceleration + Right * SidewaysAcceleration
        + JumpDirection * JumpThrust + Adhesion;
    if (!Acceleration.IsNearlyZero(2.0))
    {
        PaddlePhysics::AddAcceleration(*Body, Acceleration);
    }

    FVector AngularVelocity = Body->W();
    FVector Torque;
    if (bGrounded)
    {
        if (bLanding && FVector::DotProduct(ActorUp, Up) > 0.8)
        {
            // Settle a wheels-first landing without killing the spin around the surface normal.
            AngularVelocity -= FVector::VectorPlaneProject(AngularVelocity, Up) * 0.65;
            Body->SetW(AngularVelocity);
        }
        const double Speed = FMath::Abs(ForwardSpeed);
        const double PlanarSpeed = FMath::Sqrt(ForwardSpeed * ForwardSpeed + SidewaysSpeed * SidewaysSpeed);
        const double SpeedFactor = FMath::Clamp((bPowerslide ? PlanarSpeed : Speed) / 650.0, 0.0, 1.0);
        const double Fast = FMath::SmoothStep(900.0, PaddlePhysics::MaxSpeed, Speed);
        const double SteeringRate = bPowerslide ? 3.95 : FMath::Lerp(2.15, 1.45, Fast);
        // A slide can carry the car past sideways. Keep steering in the entry direction.
        if (!bPowerslide || PlanarSpeed < 100.0)
        {
            SlideDirection = 0.0;
        }
        else if (SlideDirection == 0.0)
        {
            SlideDirection = ForwardSpeed < 0.0 ? -1.0 : 1.0;
        }
        const double Direction = SlideDirection != 0.0 ? SlideDirection : FMath::Sign(ForwardSpeed);
        const double DesiredYawRate = Steering * Direction * SpeedFactor * SteeringRate;
        const double YawRate = FVector::DotProduct(AngularVelocity, Up);
        const double YawAcceleration = FMath::Clamp((DesiredYawRate - YawRate) * 12.0, -24.0, 24.0);
        const FVector TiltError = FVector::CrossProduct(ActorUp, Up);
        const FVector TiltRate = FVector::VectorPlaneProject(AngularVelocity, Up);
        Torque = Up * YawAcceleration + TiltError * 240.0 + (FilteredTurnRate - TiltRate) * 23.0;
    }
    else if (FlipStep < PitchLockSteps)
    {
        Torque = StepFlip(*Body, Pose, DeltaSeconds);
    }
    else
    {
        const FVector AirRate = ActorUp * (StepControls.bFreeRoll ? 0.0 : Steering * 2.65)
            - ActorRight * (Pitch * 3.1) - ActorForward * (StepControls.Roll * 4.65);
        Torque = (AirRate - AngularVelocity) * 7.7;
    }
    if (!Torque.IsNearlyZero(0.01))
    {
        PaddlePhysics::AddAngularAcceleration(*Body, Torque);
    }
}

FVector APaddleCar::FindGroundNormal(const FTransform& Pose, const FVector& Velocity, const FPaddleCourtQuery& Court,
    bool& bTouchingGround, double& Clearance, FVector& SurfaceTurnRate) const
{
    const FVector Center = Pose.GetLocation();
    const FVector Forward = Pose.GetUnitAxis(EAxis::X);
    const FVector Sideways = Pose.GetUnitAxis(EAxis::Y);
    const FVector Up = Pose.GetUnitAxis(EAxis::Z);
    const FVector Axle = Forward * WheelBaseHalf;
    const FVector Side = Sideways * TrackHalf;
    const FVector Probe = Up * (RideHeight + WheelTravel);
    const FVector Starts[] = {Center + Axle + Side, Center + Axle - Side,
        Center - Axle + Side, Center - Axle - Side, Center};
    FVector Normal = FVector::ZeroVector;
    FVector WheelNormals[4] = {};
    int32 Wheels = 0;
    SurfaceTurnRate = FVector::ZeroVector;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Starts); ++Index)
    {
        const FVector& Start = Starts[Index];
        FPaddleCourtQuery::FHit Hit;
        if (Court.Raycast(Start, Start - Probe, Hit) && FVector::DotProduct(Hit.Normal, Up) > 0.55)
        {
            Normal += Hit.Normal;
            if (Index == 4) Clearance = Hit.Distance;
            bTouchingGround |= Hit.Distance <= RideHeight + 12.0;
            if (Index < 4)
            {
                WheelNormals[Index] = Hit.Normal;
                ++Wheels;
            }
        }
    }
    Normal.Normalize();
    if (Wheels == 4)
    {
        // Follow the curvature under the tires before the chassis hits the next ramp segment.
        const FVector Along = (WheelNormals[0] + WheelNormals[1] - WheelNormals[2] - WheelNormals[3]) / (4.0 * WheelBaseHalf);
        const FVector Across = (WheelNormals[0] + WheelNormals[2] - WheelNormals[1] - WheelNormals[3]) / (4.0 * TrackHalf);
        const FVector NormalRate = Along * FVector::DotProduct(Velocity, Forward)
            + Across * FVector::DotProduct(Velocity, Sideways);
        SurfaceTurnRate = FVector::CrossProduct(Normal, NormalRate).GetClampedToMaxSize(9.0);
    }
    return Normal;
}

void APaddleCar::DriveBot(const PaddlePhysics::FBody& Body, const FTransform& Pose, const APaddleBall& Ball, bool bKickoff, double DeltaSeconds)
{
    FPaddleBotView View;
    View.Position = Pose.GetLocation();
    View.Velocity = Body.V();
    View.Forward = Pose.GetUnitAxis(EAxis::X);
    View.Right = Pose.GetUnitAxis(EAxis::Y);
    View.Up = Pose.GetUnitAxis(EAxis::Z);
    View.bDriving = bOnDrivingSurface;
    if (const PaddlePhysics::FBody* BallBody = Ball.GetStepBody())
    {
        View.BallCenter = BallBody->X();
        View.BallVelocity = BallBody->V();
    }
    View.LastCarHit = Ball.GetLastCarHitStep();
    Driver.Drive(View, bKickoff, DeltaSeconds);
    StepControls.Throttle = Driver.Throttle;
    StepControls.Steering = Driver.Steering;
    StepControls.Pitch = Driver.Pitch;
    StepControls.Roll = Driver.Roll;
    StepControls.bFreeRoll = false;
    StepControls.bPowerslide = Driver.bSlide;
    StepControls.bBoost = Driver.bBoost;
    if (Driver.bJump && !bGamepadJumpHeld) ++StepControls.JumpPresses;
    bGamepadJumpHeld = Driver.bJump;
    StepControls.bJumpHeld = Driver.bJump;
}

PaddlePhysics::FBody* APaddleCar::GetStepBody() const
{
    // Until a reset has reached the body, it still shows the old spot, so leave the car out of the step.
    return Pending.IsReady() ? PaddlePhysics::StepBody(Chassis->BodyInstance) : nullptr;
}

void APaddleCar::ApplyPendingMove()
{
    if (PaddlePhysics::FBody* Body = PaddlePhysics::StepBody(Chassis->BodyInstance)) Pending.Apply(*Body);
}

void APaddleCar::Launch(const FVector& Velocity)
{
    Pending.Launch(Velocity);
}

double APaddleCar::DistanceToBody(const FTransform& Pose, const FVector& Point, FVector& OutNormal) const
{
    const FVector Extent = Chassis->GetUnscaledBoxExtent();
    const FVector Local = Pose.InverseTransformPositionNoScale(Point);
    const FVector Delta = Local - Local.BoundToBox(-Extent, Extent);
    OutNormal = Pose.TransformVectorNoScale(Delta.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
    return Delta.Size();
}

void APaddleCar::QueueJump()
{
    ++Controls.JumpPresses;
}

void APaddleCar::UseSecondJump(PaddlePhysics::FBody& Body, const FTransform& Pose, const FVector2D& DodgeInput)
{
    const FVector ActorUp = Pose.GetUnitAxis(EAxis::Z);
    const FVector ActorForward = Pose.GetUnitAxis(EAxis::X);
    const FVector ActorRight = Pose.GetUnitAxis(EAxis::Y);
    JumpState = EJumpState::Spent;
    JumpHoldRemaining = 0.0;
    PendingBursts.Add({Pose.GetLocation() - ActorUp * (RideHeight * 0.6), ActorUp, 0.65});
    if (!bBot) CourtAudio->Inputs->Jump.Store(0.7f);
    if (DodgeInput.SizeSquared() < FMath::Square(DodgeDeadZone))
    {
        PaddlePhysics::AddVelocity(Body, ActorUp * AirJumpSpeed);
        return;
    }

    FlipInput = DodgeInput.GetSafeNormal();
    FlipStep = 0;
    // A dodge follows the heading at takeoff even when the nose is pitched down.
    const FVector Heading = ActorForward.GetSafeNormal2D(0.001,
        FVector::CrossProduct(ActorRight, FVector::UpVector).GetSafeNormal());
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Heading);
    const double Along = FVector(Body.V()).Dot(Heading);
    const double Fraction = FMath::Min(1.0, FMath::Abs(Along) / PaddlePhysics::MaxSpeed);
    const bool bOpposing = FMath::Abs(Along) < 100.0 ? FlipInput.X < 0 : FlipInput.X * Along < 0;
    const double Longitudinal = bOpposing ? (16.0 / 15.0) * (1.0 + 1.5 * Fraction) : 1.0;
    const FVector Kick = Heading * (FlipInput.X * Longitudinal) + Side * (FlipInput.Y * (1.0 + 0.9 * Fraction));
    PaddlePhysics::AddVelocity(Body, Kick * DodgeSpeed);
}

FVector APaddleCar::StepFlip(PaddlePhysics::FBody& Body, const FTransform& Pose, double DeltaSeconds)
{
    // Count fixed ticks so both boundaries of the damping window are exact.
    ++FlipStep;
    const double Vertical = Body.V().Z;
    constexpr int32 DampStart = 18;    // 0.15 s
    constexpr int32 RisingEnd = 26;    // first step at or after 0.21 s
    if (FlipStep >= DampStart && FlipStep <= TorqueSteps && (Vertical < 0 || FlipStep < RisingEnd))
    {
        PaddlePhysics::AddVelocity(Body, FVector(0, 0, -0.35 * Vertical));
    }

    const FQuat Rotation = Pose.GetRotation();
    FVector LocalSpin = Rotation.UnrotateVector(FVector(Body.W()));
    FVector Acceleration = FVector::ZeroVector;
    const bool bPowered = FlipStep <= TorqueSteps;
    const double Counter = FlipInput.X * StepControls.Pitch > 0.0
        ? FMath::Min(1.0, FMath::Abs(StepControls.Pitch)) : 0.0;
    if (bPowered)
    {
        // Counter-pitch acts on pitch only. A diagonal dodge keeps rolling.
        LocalSpin.Y *= 1.0 - Counter;
        Acceleration.X = -260.0 * FlipInput.Y;
        Acceleration.Y = 224.0 * FlipInput.X * (1.0 - Counter);
    }
    if (!bPowered || (Counter > 0 && FlipInput.Y == 0))
    {
        // A cancelled backflip can be rolled onto the wheels during pitch lock.
        if (StepControls.Roll != 0 || FlipInput.Y == 0)
            Acceleration.X = (-4.65 * StepControls.Roll - LocalSpin.X) * 7.7;
        Acceleration.Z = ((StepControls.bFreeRoll ? 0.0 : StepControls.Steering * 2.65) - LocalSpin.Z) * 7.7;
    }
    // Limit this step's integrated spin before converting acceleration to torque
    // through the body's inertia. Collisions still resolve in the Chaos solver.
    const FVector NextSpin = (LocalSpin + Acceleration * DeltaSeconds).GetClampedToMaxSize(MaxFlipSpin);
    return (Rotation.RotateVector(NextSpin) - FVector(Body.W())) / DeltaSeconds;
}

bool APaddleCar::StepBodyContact(PaddlePhysics::FBody& Body, const FTransform& Pose,
    const FPaddleCourtQuery& Court, bool bJumpPressed, double DeltaSeconds)
{
    const FVector Forward = Pose.GetUnitAxis(EAxis::X);
    const FVector Right = Pose.GetUnitAxis(EAxis::Y);
    const FVector Up = Pose.GetUnitAxis(EAxis::Z);
    if (TurnOverRemaining <= 0.0)
    {
        // Check the supporting face even when the wheel rays point away from the floor.
        const FVector Center = Pose.GetLocation();
        const FVector Extent = Chassis->GetUnscaledBoxExtent();
        FPaddleCourtQuery::FHit Hit;
        bool bContact = false;
        for (const FVector& Direction : {FVector::DownVector, Up, Right, -Right, Forward, -Forward})
        {
            if (!Court.Raycast(Center, Center + Direction * 120.0, Hit)) continue;
            const double Reach = Pose.InverseTransformVectorNoScale(Hit.Normal).GetAbs().Dot(Extent);
            if ((Center - Hit.Point).Dot(Hit.Normal) <= Reach + 2.0 && Up.Dot(Hit.Normal) < 0.55)
            {
                bContact = true;
                break;
            }
        }
        if (!bContact) return false;

        const FVector Slide = FVector::VectorPlaneProject(Body.V(), Hit.Normal);
        PaddlePhysics::AddVelocity(Body, -Slide.GetClampedToMaxSize(750.0 * DeltaSeconds));
        const double RollAngle = FMath::Atan2(-Right.Dot(Hit.Normal), Up.Dot(Hit.Normal));
        if (Hit.Normal.Z > UE_DOUBLE_INV_SQRT_2 && FMath::Abs(RollAngle) > FMath::DegreesToRadians(160.0)
            && (bJumpPressed || StepControls.Throttle > 0))
        {
            TurnOverRemaining = 0.4 * FMath::Abs(RollAngle) / UE_DOUBLE_PI;
            TurnOverSign = FMath::Sign(RollAngle);
            PaddlePhysics::AddVelocity(Body, Hit.Normal * 300.0);
            JumpState = EJumpState::Spent;
            JumpHoldRemaining = 0.0;
            FlipStep = PitchLockSteps;
        }
        else
        {
            const double Side = Right.Dot(Hit.Normal);
            if (FMath::Abs(Side) > 0.45 && FlipStep >= PitchLockSteps)
            {
                // A sliding flank resists rolling about its contact edge. Throttle
                // releases this resistance and helps the low mass tip onto the tires.
                const double Roll = StepControls.Throttle > 0 ? -Side * 32.0 : -Forward.Dot(Body.W()) * 40.0;
                PaddlePhysics::AddAngularAcceleration(Body, Forward * Roll);
            }
            return false;
        }
    }

    const double Portion = FMath::Min(TurnOverRemaining, DeltaSeconds) / DeltaSeconds;
    const double RollSpeed = Forward.Dot(Body.W());
    const double Next = FMath::Clamp(RollSpeed + TurnOverSign * 50.0 * Portion * DeltaSeconds, -MaxFlipSpin, MaxFlipSpin);
    PaddlePhysics::AddAngularAcceleration(Body, Forward * ((Next - RollSpeed) / DeltaSeconds));
    TurnOverRemaining = FMath::Max(0.0, TurnOverRemaining - DeltaSeconds);
    return true;
}

void APaddleCar::ResetTo(const FTransform& Start)
{
    if (IsOut())
    {
        RespawnAt = 0;
        SetActorHiddenInGame(false);
        Chassis->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
        Chassis->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    }
    Driver = {};
    bRemovePending = false;
    SetActorLocationAndRotation(Start.GetLocation(), Start.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
    Pending.Teleport(Start.GetLocation(), GetWorld()->GetTimeSeconds());
    BoostCharge = StartingBoost;
    WheelAngle = SteerAngle = 0.0;
    JumpHoldRemaining = 0.0;
    FlipStep = PitchLockSteps;
    TurnOverRemaining = 0.0;
    JumpPressesUsed = Controls.JumpPresses;
    bBoosting = false;
    Pedal = 0.0;
    PendingBursts.Reset();
    JumpState = EJumpState::Spent;
    SecondJumpRemaining = 0.0;
    SlideBlend = 0.0;
    SlideDirection = 0.0;
    FilteredTurnRate = FVector::ZeroVector;
    SupersonicGrace = 0.0;
    SupersonicPull = PullbackCm = 0.0;
    ClearSpeedTrails();
    bCameraInitialized = false;
    bOnDrivingSurface = false;
    CameraSide = 0.0;
    ResetGlide();
    BoostVisualStrength = 0.0;
    EmberDelay = 0.0;
    for (FBoostEmber& Ember : Embers)
    {
        Ember.Life = 0.0;
    }
    for (FJumpSpark& Spark : JumpSparks)
    {
        Spark.Life = 0.0;
    }
    UpdateJumpBurst(0.0f);
    UpdateBoostVisuals(0.0f, false);
}

void APaddleCar::ToggleBallCamera()
{
    bBallCamera = !bBallCamera;
    bSwitchPending = true;
    if (bBallCamera) BallCameraHeading = CameraOrbit.Vector();
}

FVector APaddleCar::ResolveChasePosition(const FVector& DesiredPosition, float DeltaTime)
{
    const FVector Origin = GetActorLocation();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PaddleChaseCamera), false, this);
    const FCollisionShape Probe = FCollisionShape::MakeSphere(22.0f);
    auto Slide = [&](FVector Offset)
    {
        // Sweep from the chassis so the start stays inside the arena even on steep banks.
        for (int32 Step = 0; Step < 4; ++Step)
        {
            FHitResult Hit;
            if (!GetWorld()->SweepSingleByChannel(Hit, Origin, Origin + Offset, FQuat::Identity, ECC_Camera, Probe, Query))
            {
                break;
            }
            const FVector Normal = Hit.ImpactNormal;
            Offset = Hit.Location - Origin + Normal * 3.0
                + FVector::VectorPlaneProject(Offset * (1.0 - Hit.Time), Normal);
        }
        return Offset;
    };

    const FVector DesiredOffset = DesiredPosition - Origin;
    FVector Offset = Slide(DesiredOffset);
    const double Distance = Offset.Size();
    const double ClearDistance = FMath::Min(570.0 * CameraScale, (DesiredPosition - Origin).Size());
    const double Shift = 870.0 * FMath::SmoothStep(0.0, 1.0, (ClearDistance - Distance) / 255.0);
    if (Shift > 0.0)
    {
        // Keep the same shoulder until there is room behind the car again.
        const FVector Side = CameraOrbit.RotateVector(FVector::RightVector);
        if (CameraSide == 0.0)
        {
            const double Lateral = FVector::DotProduct(Offset, Side);
            CameraSide = FMath::Abs(Lateral) > 15.0 ? FMath::Sign(Lateral) : 1.0;
        }
        Offset = Slide(Offset + Side * (CameraSide * Shift));
    }
    else if (Distance > 610.0 * CameraScale && bOnDrivingSurface)
    {
        CameraSide = 0.0;
    }
    CameraOffset = bCameraInitialized && CameraSwitchRemaining <= 0.f
        ? Slide(FMath::VInterpTo(CameraOffset, Offset, DeltaTime, 12.0)) : Offset;
    return Origin + CameraOffset;
}

void APaddleCar::ResetGlide()
{
    GlideAngle = 0.0;
    GlideRate = 0.0;
    GlideSide = FVector::ZeroVector;
    GlideSurface = 0.0;
    RecentGlideSide = FVector::ZeroVector;
    RecentGlideAge = 0.0;
    HeadingSwing = -1.0;
}

// Ball cam orbits sideways around the car, just far enough that the car doesn't cover the middle of the ball
// and, on a wall or the ceiling, the view doesn't look flat onto the underside, but never so far that the car
// leaves the lower middle of the frame. The side is chosen once, where less movement clears the view, and held
// in world space until the view is clear and the camera is back. The aim stays on the ball, so the horizon
// stays level, and the glide eases with a critically damped spring, so it never jumps.
FVector APaddleCar::GlideBallCamera(const FVector& Offset, const FVector& BallPosition, double FrameWide, double FrameHigh,
    float DeltaTime)
{
    constexpr double MostGlide = 0.7;           // 40 degrees
    constexpr double FlattestView = 0.9;        // cosine of the steepest allowed view onto the underside
    constexpr double WidestCar = 0.4;           // the car stays within 40% of the half frame from the middle
    constexpr double HighestCar = -0.2;         // and in the lower half
    constexpr double Response = 6.0;            // critically damped, settles in about 0.6 s
    const FVector Position = GetActorLocation();
    const FVector Axis = FVector::CrossProduct(FVector::UpVector, BallCameraHeading).GetSafeNormal();
    if (Axis.IsNearlyZero()) return Offset;

    // Ease the underside rule in and out with wall or ceiling contact, so a takeoff doesn't jump the camera.
    const double Steep = bOnDrivingSurface ? 1.0 - FMath::SmoothStep(0.35, 0.7, CameraUp.Z) : 0.0;
    GlideSurface = FMath::FInterpConstantTo(GlideSurface, Steep, static_cast<double>(DeltaTime), 3.0);
    const FTransform Body(GetActorQuat(), Position);
    const FBox Hull(-FVector(HalfLength + 5.0, HalfWidth + 3.0, RoofHeight + 3.0), FVector(HalfLength + 5.0, HalfWidth + 3.0, RoofHeight + 3.0));
    const double Reach = Offset.Size();
    const auto EyeAt = [&](double Angle, double Side)
    {
        return Position + Offset * FMath::Cos(Angle) + Axis * (Side * Reach * FMath::Sin(Angle));
    };
    // Car position in fractions of the half frame, with the camera aimed at the ball.
    const auto Framing = [&](double Angle, double Side)
    {
        const FVector Eye = EyeAt(Angle, Side);
        const FVector Local = (BallPosition - Eye).Rotation().UnrotateVector(Position - Eye);
        const double Depth = FMath::Max(1.0, Local.X);
        return FVector2D(FMath::Abs(Local.Y) / (Depth * FrameWide), Local.Z / (Depth * FrameHigh));
    };
    const FVector2D Unmoved = Framing(0.0, 1.0);
    const double WideLimit = FMath::Max(WidestCar, Unmoved.X + 0.01);
    const double HighLimit = FMath::Max(HighestCar, Unmoved.Y + 0.01);
    const auto IsFramed = [&](double Angle, double Side)
    {
        const FVector2D Car = Framing(Angle, Side);
        return Car.X <= WideLimit && Car.Y <= HighLimit;
    };
    const auto IsClear = [&](double Angle, double Side)
    {
        const FVector Eye = EyeAt(Angle, Side);
        const FVector ToBall = BallPosition - Eye;
        const double Range = ToBall.Size();
        if (Range > APaddleBall::Radius + 1.0)
        {
            const FVector Front = Eye + ToBall * ((Range - APaddleBall::Radius) / Range);
            if (FPaddleSightFade::ConeClearance(Eye, Front, 0.0, APaddleBall::Radius * 0.5, Body, Hull) < 0.0) return false;
        }
        const double Facing = FVector::DotProduct((Eye - Position).GetSafeNormal(), CameraUp);
        return Facing >= -1.0 + (1.0 - FlattestView) * GlideSurface;
    };
    // The least glide that clears the view, limited to the most that keeps the car framed below the ball.
    const auto Needed = [&](double Side)
    {
        if (IsClear(0.0, Side)) return 0.0;
        double Low = 0.0, High = MostGlide;
        if (IsClear(MostGlide, Side))
        {
            for (int32 Step = 0; Step < 14; ++Step)
            {
                const double Mid = (Low + High) * 0.5;
                (IsClear(Mid, Side) ? High : Low) = Mid;
            }
        }
        const double Need = High;
        Low = 0.0;
        High = Need;
        if (IsFramed(Need, Side)) return Need;
        for (int32 Step = 0; Step < 14; ++Step)
        {
            const double Mid = (Low + High) * 0.5;
            (IsFramed(Mid, Side) ? Low : High) = Mid;
        }
        return Low;
    };

    double Side = 0.0;
    double Target = 0.0;
    if (!GlideSide.IsNearlyZero())
    {
        // Follow the heading as it turns, keeping the same world side.
        Side = FVector::DotProduct(GlideSide, Axis) >= 0.0 ? 1.0 : -1.0;
        Target = Needed(Side);
    }
    else
    {
        // A side released moments ago is still the player's side: an obstruction that returns within the hold
        // time, as when the view clears briefly during a long climb, goes back to it instead of choosing again.
        constexpr double SideMemory = 2.0;
        RecentGlideAge += DeltaTime;
        if (RecentGlideAge > SideMemory) RecentGlideSide = FVector::ZeroVector;
        const double Right = Needed(1.0);
        const double Left = Needed(-1.0);
        if (FMath::Max(Right, Left) > 0.0)
        {
            if (!RecentGlideSide.IsNearlyZero())
            {
                Side = FVector::DotProduct(RecentGlideSide, Axis) >= 0.0 ? 1.0 : -1.0;
            }
            else
            {
                const double Centre = FVector::DotProduct(Axis, -FVector(Position.X, Position.Y, 0.0));
                Side = FMath::Abs(Right - Left) > 0.05 ? (Right < Left ? 1.0 : -1.0) : (Centre < 0.0 ? -1.0 : 1.0);
            }
            Target = Side > 0.0 ? Right : Left;
        }
    }

    const double Gap = GlideAngle - Target;
    const double Pull = GlideRate + Response * Gap;
    const double Decay = FMath::Exp(-Response * DeltaTime);
    GlideAngle = Target + (Gap + Pull * DeltaTime) * Decay;
    GlideRate = (GlideRate - Response * Pull * DeltaTime) * Decay;
    if (GlideAngle < 0.0)
    {
        GlideAngle = 0.0;
        GlideRate = FMath::Max(0.0, GlideRate);
    }
    if (Side != 0.0) GlideSide = Axis * Side;
    if (Target <= 0.0 && GlideAngle < 0.005 && FMath::Abs(GlideRate) < 0.05)
    {
        // Clear and back in place: after the hold time the next obstruction may pick either side again.
        if (!GlideSide.IsNearlyZero())
        {
            RecentGlideSide = GlideSide;
            RecentGlideAge = 0.0;
        }
        GlideSide = FVector::ZeroVector;
        GlideAngle = GlideRate = 0.0;
        return Offset;
    }
    return Offset * FMath::Cos(GlideAngle) + Axis * (Side * Reach * FMath::Sin(GlideAngle));
}

void APaddleCar::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    const FVector Position = GetActorLocation();
    if (bCameraInitialized)
    {
        // Contacts on banks and walls rock the chassis by a degree or two. The wall view sits on a long
        // lever above the car, so follow the car's axes through a short filter rather than raw.
        const double Follow = 1.0 - FMath::Exp(-11.0 * DeltaTime);
        CameraUp = FMath::Lerp(CameraUp, GetActorUpVector(), Follow).GetSafeNormal(UE_SMALL_NUMBER, GetActorUpVector());
        CameraNose = FMath::Lerp(CameraNose, GetActorForwardVector(), Follow).GetSafeNormal(UE_SMALL_NUMBER, GetActorForwardVector());
    }
    else
    {
        CameraUp = GetActorUpVector();
        CameraNose = GetActorForwardVector();
    }
    const FVector Nose = CameraNose;
    const FVector FlatForward = Nose.SizeSquared2D() > 0.04 ? Nose.GetSafeNormal2D() : FVector::ZeroVector;
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const APaddlePlayerController* Player = Cast<APaddlePlayerController>(GetController());
    const FPaddlePreferences Settings = Player ? Player->GetPreferences() : FPaddlePreferences{};
    const APaddleBall* Ball = ((bBallCamera && !bRearView) || IsOut()) && Game ? Game->GetBall() : nullptr;
    FVector OrbitDirection = FlatForward.IsNearlyZero() || (bCameraInitialized && CameraUp.Z < 0.0)
        ? CameraOrbit.Vector() : FlatForward;
    const double Stiffness = Settings.BallCamStiffness * 0.01;
    const float SwitchSeconds = FMath::Lerp(0.42, 0.08, Stiffness);
    if (!bCameraInitialized || bRearView || IsOut())
    {
        CameraSwitchRemaining = 0;
    }
    else if (bSwitchPending)
    {
        CameraSwitchRemaining = SwitchSeconds;
        SwitchOffset = CameraOffset;
        SwitchRotation = CameraView;
    }
    bSwitchPending = false;
    const float Remaining = FMath::Max(0.f, CameraSwitchRemaining - DeltaTime);
    const double Blend = FMath::SmoothStep(0., 1., 1. - Remaining / SwitchSeconds);
    const FVector TargetAnchor = Position + FVector(0, 0, 96.0 * CameraScale);
    const double Distance = Settings.CameraDistanceCm();
    FVector Destination;
    FVector ChaseTarget;
    FVector BallPosition;
    double Constraint = 0.;
    if (Ball)
    {
        BallPosition = Ball->GetActorLocation();
        const FVector Delta = BallPosition - Position;
        // Keep yaw continuous through the instant a ball passes directly overhead.
        // This only limits the orbit of the boom. Aim still follows the ball exactly.
        if (!bCameraInitialized) BallCameraHeading = OrbitDirection;
        if (Delta.Size2D() > 115.0)
        {
            const double TargetYaw = Delta.Rotation().Yaw;
            const double CurrentYaw = BallCameraHeading.Rotation().Yaw;
            double Yaw = TargetYaw;
            if (!bCameraInitialized || Delta.Z > 200. || CameraSwitchRemaining > 0.f)
            {
                // A camera switch blends the whole view already.
                HeadingSwing = -1.0;
                if (bCameraInitialized && Delta.Z > 200.) Yaw = FMath::FixedTurn(CurrentYaw, TargetYaw, 720. * DeltaTime);
            }
            else
            {
                // A ball that crosses over the car, like one carried on the roof onto a wall, turns the heading
                // most of a half turn at once. Swing the boom round with an eased start and stop instead of cutting.
                const double Turn = FRotator::NormalizeAxis(TargetYaw - CurrentYaw);
                if (HeadingSwing < 0.0 && FMath::Abs(Turn) > 45.0)
                {
                    HeadingSwing = 0.0;
                    SwingStartYaw = CurrentYaw;
                    SwingSign = Turn >= 0.0 ? 1.0 : -1.0;
                    SwingSeconds = 0.25 + 0.45 * FMath::Abs(Turn) / 180.0;
                }
                if (HeadingSwing >= 0.0)
                {
                    HeadingSwing += DeltaTime;
                    double Whole = FRotator::NormalizeAxis(TargetYaw - SwingStartYaw);
                    if (Whole * SwingSign < -90.0) Whole += 360.0 * SwingSign;
                    const double Progress = FMath::SmoothStep(0.0, 1.0, HeadingSwing / SwingSeconds);
                    Yaw = SwingStartYaw + Whole * Progress;
                    if (Progress >= 1.0) HeadingSwing = -1.0;
                }
            }
            BallCameraHeading = FRotator(0, Yaw, 0).Vector();
        }
        else HeadingSwing = -1.0;
        CameraOrbit = BallCameraHeading.Rotation();
        CameraAnchor = TargetAnchor;
        // Solve the viewing triangle for the angle between the car and ball
        // at the camera. Elevate the boom when the car is above the ball.
        int32 Width = 0, Height = 0;
        if (Player) Player->GetViewportSize(Width, Height);
        const double Aspect = Width > 0 && Height > 0 ? double(Height) / Width : 9.0 / 16.0;
        const double HalfVertical = FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Settings.FieldOfView * 0.5)) * Aspect);
        const double Separation = FMath::Min(0.31, HalfVertical * 0.63);
        // While the heading holds for a ball near overhead, or swings round, the ball can be behind the boom's
        // plane. Measure its elevation in that plane once it is above the car, so the triangle stays on the right side.
        const double Above = FMath::SmoothStep(0., 100., Delta.Z);
        const double Elevation = FMath::Lerp(FMath::Atan2(Delta.Z, Delta.Size2D()),
            FMath::Atan2(Delta.Z, FVector::DotProduct(Delta, BallCameraHeading)), Above);
        const double Angle = FMath::Clamp(Separation - Elevation
            + FMath::Asin(FMath::Min(0.9, Distance * FMath::Sin(Separation) / FMath::Max(1., Delta.Size()))), -1.15, 1.45);
        const FVector Boom = FVector::UpVector * FMath::Sin(Angle) - BallCameraHeading * FMath::Cos(Angle);
        Destination = Position + Boom * Distance;
        // If a high ball needs a camera below the floor, slide back along the floor instead, just far enough to
        // keep the car within the lower three quarters of the frame. Ease into and out of the slide over a quarter
        // second, and ease the slide distance too, so the camera never jumps back the moment the boom reaches the
        // floor or the car climbs past the ball on a wall. A reset of the ball or a camera switch is a cut.
        const bool bBelowFloor = Destination.Z < 40.;
        const bool bCut = !bCameraInitialized || CameraSwitchRemaining > 0.f || FVector::Dist(BallPosition, LastBallPosition) > 1000.;
        LastBallPosition = BallPosition;
        const double OnBoom = Distance * FMath::Cos(Angle);
        double Back = OnBoom;
        if (bBelowFloor)
        {
            const double Lowest = HalfVertical * 0.74;
            const double Along = FVector::DotProduct(Delta, BallCameraHeading);
            const auto Spread = [&](double Away)
            {
                return FMath::Atan2(BallPosition.Z - 40., Away + Along) - FMath::Atan2(Position.Z - 40., Away);
            };
            double Far = FMath::Max(Back, 9000.);
            if (Spread(Back) > Lowest)
            {
                if (Spread(Far) > Lowest) Back = Far;
                for (int32 Step = 0; Step < 30 && Back < Far; ++Step)
                {
                    const double Mid = (Back + Far) * 0.5;
                    (Spread(Mid) > Lowest ? Back : Far) = Mid;
                }
            }
        }
        if (bCut)
        {
            FloorSlide = bBelowFloor ? 1. : 0.;
            SlideBack = Back;
        }
        else
        {
            FloorSlide = FMath::FInterpConstantTo(FloorSlide, bBelowFloor ? 1. : 0., static_cast<double>(DeltaTime), 4.);
            SlideBack = FMath::Max(OnBoom, FMath::FInterpTo(SlideBack, Back, static_cast<double>(DeltaTime), 6.));
        }
        Destination.Z = FMath::Max(Destination.Z, 40.);
        if (FloorSlide > 0.)
        {
            FVector Slide = Position - BallCameraHeading * SlideBack;
            Slide.Z = 40.;
            Destination = FMath::Lerp(Destination, Slide, FMath::SmoothStep(0., 1., FloorSlide));
        }
        Destination = Position + GlideBallCamera(Destination - Position, BallPosition,
            FMath::Tan(FMath::DegreesToRadians(Settings.FieldOfView * 0.5)), FMath::Tan(HalfVertical), DeltaTime);
        // The view is already constrained while the camera slides back for a high ball, glides round the car,
        // or looks along a wall or the ceiling. Those states each ease in and out, so the pullback does too.
        Constraint = FMath::Max3(FMath::SmoothStep(0., 1., FloorSlide), FMath::SmoothStep(0., 0.05, GlideAngle), GlideSurface);
    }
    else
    {
        ResetGlide();
        if (bRearView && !FlatForward.IsNearlyZero()) OrbitDirection = -FlatForward;
        CameraAnchor = bCameraInitialized ? FMath::VInterpTo(CameraAnchor, TargetAnchor, DeltaTime, 18.0f) : TargetAnchor;
        CameraAnchor = TargetAnchor + (CameraAnchor - TargetAnchor).GetClampedToMaxSize(64.0);
        const FRotator TargetOrbit = OrbitDirection.Rotation();
        CameraOrbit = bCameraInitialized && CameraSwitchRemaining <= 0.f ? FMath::RInterpTo(CameraOrbit, TargetOrbit, DeltaTime, 8.f) : TargetOrbit;
        const FVector Forward = CameraOrbit.Vector();
        Destination = CameraAnchor - Forward * Distance + FVector(0, 0, 158.0 * CameraScale);
        ChaseTarget = CameraAnchor + (Forward * 445.0 - FVector(0, 0, 104.0)) * CameraScale;
        if (bOnDrivingSurface)
        {
            const double Bank = FMath::SmoothStep(0.0, 1.0, (0.95 - CameraUp.Z) / 0.85);
            const FVector WallView = Position - Nose * ((bRearView ? -1.0 : 1.0) * Distance * 0.885) + CameraUp * (440.0 * CameraScale);
            Destination = FMath::Lerp(Destination, WallView, Bank);
            ChaseTarget = FMath::Lerp(ChaseTarget, Position + Nose * (bRearView ? -330.0 : 330.0) * CameraScale, Bank);
            Constraint = Bank;
        }
    }

    // Supersonic pullback: a few percent more distance, eased in and out over a fixed time whatever the frame
    // rate or ball cam stiffness. Aim, field of view and the saved distance are untouched, and it fades out
    // wherever the view is already constrained, so it is never stacked on the extra distance for a high ball.
    SupersonicPull = FMath::FInterpConstantTo(SupersonicPull, !bBot && IsSupersonic() ? 1.0 : 0.0,
        static_cast<double>(DeltaTime), 1.0 / PullbackSeconds);
    {
        const double Roof = FMath::SmoothStep(APaddleArena::RoofHeight - 300., APaddleArena::RoofHeight - 60., Destination.Z);
        const double Stretch = PullbackFraction * FMath::SmoothStep(0., 1., SupersonicPull)
            * (1. - FMath::Clamp(FMath::Max(Constraint, Roof), 0., 1.));
        const FVector Boom = Destination - Position;
        PullbackCm = Boom.Size() * Stretch;
        Destination = Position + Boom * (1. + Stretch);
    }

    if (Blend < 1.)
    {
        // Swing around the car instead of cutting through it on a 180 degree switch.
        const FVector End = Destination - Position;
        const FQuat Arc = FQuat::Slerp(SwitchOffset.Rotation().Quaternion(), End.Rotation().Quaternion(), Blend);
        Destination = Position + Arc.GetForwardVector() * FMath::Lerp(SwitchOffset.Size(), End.Size(), Blend);
    }
    if (Ball)
    {
        CameraOffset = Destination - Position;
        OutResult.Location = Destination;
    }
    else OutResult.Location = ResolveChasePosition(Destination, DeltaTime);
    OutResult.FOV = Settings.FieldOfView;
    OutResult.PostProcessBlendWeight = 1.0f;
    OutResult.PostProcessSettings.bOverride_AutoExposureBias = true;
    OutResult.PostProcessSettings.AutoExposureBias = -0.5f;
    const FVector Aim = (Ball ? BallPosition : ChaseTarget) - OutResult.Location;
    const FRotator DesiredView = Aim.Rotation();
    if (Blend < 1.)
        CameraView = SwitchRotation + (DesiredView - SwitchRotation).GetNormalized() * Blend;
    else if (Ball || !bCameraInitialized || CameraSwitchRemaining > 0.f)
        CameraView = DesiredView;
    else
        CameraView = FMath::RInterpTo(CameraView, DesiredView, DeltaTime, 15.0f);
    bCameraInitialized = true;
    CameraSwitchRemaining = Remaining;
    OutResult.Rotation = CameraView;

}

void APaddleCar::ClearSpeedTrails()
{
    TrailPoints[0].Reset();
    TrailPoints[1].Reset();
    bTrailRecording = false;
    SpeedTrailRibbons->SetVisibility(false);
}

// Twin trails from the rear wheels, in world space. Points come from the smoothed position the player sees, one
// every few tens of cm of travel, so the shape doesn't depend on the frame rate. They are recorded only while
// driving on a surface at supersonic speed. Leaving the surface closes the run, and the next one starts afresh,
// so a landing never joins the last point before a jump. Points fade in place by thinning with their age, then drop.
void APaddleCar::UpdateSpeedTrails()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bRecord = IsSupersonic() && bOnDrivingSurface;
    const FTransform Pose = GetActorTransform();
    const FVector Up = Pose.GetUnitAxis(EAxis::Z);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        TArray<FTrailPoint>& Points = TrailPoints[Index];
        if (bRecord)
        {
            const FVector Wheel = Pose.TransformPositionNoScale(FVector(-WheelBaseHalf, (Index == 0 ? -1.0 : 1.0) * TrackHalf, 6.0 - RideHeight));
            if (!bTrailRecording || Points.IsEmpty())
            {
                FTrailPoint Start;
                Start.Location = Wheel;
                Start.Normal = Up;
                Start.Time = Now;
                Points.Add(Start);
            }
            else if (FVector::DistSquared(Wheel, Points.Last().Location) >= TrailSpacing * TrailSpacing)
            {
                FTrailPoint Next;
                Next.Location = Wheel;
                Next.Normal = Up;
                Next.Time = Now;
                Next.bBreak = false;
                Points.Add(Next);
            }
            TrailWheel[Index] = Wheel;
        }
        else if (bTrailRecording && !Points.IsEmpty() && FVector::DistSquared(TrailWheel[Index], Points.Last().Location) > 1.0)
        {
            // Takeoff: close the run at the last wheel position on the surface.
            FTrailPoint End;
            End.Location = TrailWheel[Index];
            End.Normal = TrailNormal;
            End.Time = TrailTime;
            End.bBreak = false;
            Points.Add(End);
        }
        while (!Points.IsEmpty() && (Now - Points[0].Time > TrailLife || Points.Num() > MaxTrailPoints))
        {
            Points.RemoveAt(0, EAllowShrinking::No);
            if (!Points.IsEmpty()) Points[0].bBreak = true;
        }
    }
    if (bRecord)
    {
        TrailNormal = Up;
        TrailTime = Now;
    }
    bTrailRecording = bRecord;

    // One flat ribbon per link, thinned by the age of its middle. The live link joins the last point to the wheel.
    int32 Used = 0;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const TArray<FTrailPoint>& Points = TrailPoints[Index];
        const auto AddRibbon = [&](const FVector& From, const FVector& To, const FVector& Normal, double Age)
        {
            const FVector Along = To - From;
            const double Length = Along.Size();
            const double Fade = 1.0 - FMath::SmoothStep(0.0, 1.0, Age / TrailLife);
            if (Length < 0.5 || Fade <= 0.02 || Used >= SpeedTrailTransforms.Num()) return;
            const FQuat Turn = FRotationMatrix::MakeFromXZ(Along / Length, Normal).ToQuat();
            SpeedTrailTransforms[Used++] = FTransform(Turn, (From + To) * 0.5,
                FVector(Length + 2.0, TrailWidth * Fade, TrailThickness * Fade) * 0.01);
        };
        for (int32 Point = 1; Point < Points.Num(); ++Point)
        {
            if (Points[Point].bBreak) continue;
            const FTrailPoint& A = Points[Point - 1];
            const FTrailPoint& B = Points[Point];
            AddRibbon(A.Location, B.Location, (A.Normal + B.Normal).GetSafeNormal(UE_SMALL_NUMBER, B.Normal),
                Now - (A.Time + B.Time) * 0.5);
        }
        if (bRecord && !Points.IsEmpty())
        {
            AddRibbon(Points.Last().Location, TrailWheel[Index], Up, (Now - Points.Last().Time) * 0.5);
        }
    }
    const bool bWasVisible = SpeedTrailRibbons->IsVisible();
    SpeedTrailRibbons->SetVisibility(Used > 0);
    if (Used > 0 || bWasVisible)
    {
        for (int32 Index = Used; Index < SpeedTrailTransforms.Num(); ++Index)
        {
            SpeedTrailTransforms[Index] = FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001));
        }
        SpeedTrailRibbons->BatchUpdateInstancesTransforms(0, SpeedTrailTransforms, true, true, true);
    }
}

void APaddleCar::UpdateBoostVisuals(float DeltaSeconds, bool bBoostActive)
{
    UpdateSpeedTrails();
    BoostVisualStrength = FMath::FInterpTo(BoostVisualStrength, bBoostActive ? 1.0 : 0.0, DeltaSeconds, 18.0);
    for (int32 Index = 0; Index < BoostPlumes.Num(); ++Index)
    {
        UStaticMeshComponent* Plume = BoostPlumes[Index];
        const bool bCore = Index % 2 == 1;
        const double Length = (bCore ? 1.94 : 1.72) * BoostVisualStrength;
        Plume->SetVisibility(BoostVisualStrength > 0.018);
        Plume->SetRelativeLocation(FVector(ExhaustX - 50.0 * Length, Index < 2 ? -ExhaustOffset : ExhaustOffset, -11.5));
        const double Width = (bCore ? 0.13 : 0.18) * FMath::Sqrt(BoostVisualStrength);
        Plume->SetRelativeScale3D(FVector(Width, Width, FMath::Max(0.01, Length)));
    }
    BoostLight->SetIntensity(static_cast<float>(BoostVisualStrength * 2600.0));

    bool bVisible = false;
    for (int32 Index = 0; Index < Embers.Num(); ++Index)
    {
        FBoostEmber& Ember = Embers[Index];
        Ember.Life = FMath::Max(0.0, Ember.Life - DeltaSeconds);
        Ember.Location += Ember.Velocity * DeltaSeconds;
        bVisible |= Ember.Life > 0.0;
        // Grow in over the first few frames and shrink out, so sparks never pop on or off.
        const double Age = (EmberLifetime - Ember.Life) / EmberLifetime;
        const double Fade = FMath::SmoothStep(0.0, 0.18, Age) * (1.0 - FMath::SmoothStep(0.45, 1.0, Age));
        const double Size = FMath::Max(0.0001, 0.032 * Fade);
        EmberTransforms[Index] = FTransform(Ember.Velocity.Rotation(), Ember.Location, FVector(Size * 4.0, Size, Size));
    }

    // Emit at a steady rate whatever the frame rate, spreading each frame's sparks along the
    // distance the exhaust travelled, instead of a clump every few frames.
    EmberDelay = bBoostActive ? FMath::Min(EmberDelay + DeltaSeconds, EmberLifetime) : 0.0;
    if (bBoostActive && !Embers.IsEmpty() && DeltaSeconds > 0.0f)
    {
        const FTransform CarTransform = GetActorTransform();
        const FVector Travel = GetVelocity() * DeltaSeconds;
        while (EmberDelay >= EmberInterval)
        {
            EmberDelay -= EmberInterval;
            const double Behind = EmberDelay / DeltaSeconds;
            for (const double Side : {-1.0, 1.0})
            {
                const int32 Index = NextEmber;
                FBoostEmber& Ember = Embers[Index];
                NextEmber = (NextEmber + 1) % Embers.Num();
                Ember.Velocity = GetVelocity() * 0.22 + CarTransform.TransformVectorNoScale(
                    FVector(-480.0, Side * FMath::FRandRange(10.0, 58.0), FMath::FRandRange(-32.0, 60.0)));
                Ember.Life = EmberLifetime - EmberDelay;
                Ember.Location = CarTransform.TransformPosition(FVector(ExhaustX - 10.0, Side * ExhaustOffset, -11.5))
                    - Travel * Behind + Ember.Velocity * EmberDelay;
                EmberTransforms[Index] = FTransform(Ember.Velocity.Rotation(), Ember.Location, FVector(0.0001));
                bVisible = true;
            }
        }
    }
    BoostEmbers->SetVisibility(bVisible);
    if (bVisible)
    {
        // Keep motion vectors so temporal anti-aliasing doesn't shimmer the sparks.
        BoostEmbers->BatchUpdateInstancesTransforms(0, EmberTransforms, true, true, false);
    }
}

void APaddleCar::SpawnJumpBurst(const FVector& Origin, const FVector& Normal, double Strength)
{
    if (JumpSparks.IsEmpty()) return;
    // A flat ring of streaks thrown out along the surface, plus a few slower puffs lifting off it.
    const FVector Tangent = FVector::CrossProduct(Normal, FMath::Abs(Normal.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
    const FVector Bitangent = FVector::CrossProduct(Normal, Tangent);
    constexpr int32 Streaks = 18;
    constexpr int32 Puffs = 8;
    const FVector Carry = GetVelocity() * 0.15;
    for (int32 Index = 0; Index < Streaks + Puffs; ++Index)
    {
        FJumpSpark& Spark = JumpSparks[NextJumpSpark];
        NextJumpSpark = (NextJumpSpark + 1) % JumpSparks.Num();
        const bool bStreak = Index < Streaks;
        const double Angle = bStreak ? (Index + FMath::FRandRange(-0.2, 0.2)) * UE_TWO_PI / Streaks : FMath::FRandRange(0.0, UE_TWO_PI);
        const FVector Out = Tangent * FMath::Cos(Angle) + Bitangent * FMath::Sin(Angle);
        Spark.Location = Origin + Out * (bStreak ? 95.0 : 60.0) + Normal * 6.0;
        Spark.Velocity = Carry + (bStreak ? Out * FMath::FRandRange(820.0, 1050.0) * Strength
            : Out * FMath::FRandRange(220.0, 380.0) + Normal * FMath::FRandRange(160.0, 280.0) * Strength);
        Spark.MaxLife = Spark.Life = bStreak ? FMath::FRandRange(0.22, 0.30) : FMath::FRandRange(0.32, 0.44);
        Spark.Size = (bStreak ? 0.055 : 0.13) * FMath::Sqrt(Strength);
        Spark.Stretch = bStreak ? 4.5 : 1.0;
    }
    JumpBurst->SetVisibility(true);
}

void APaddleCar::UpdateJumpBurst(float DeltaSeconds)
{
    if (!JumpBurst->IsVisible()) return;
    bool bAlive = false;
    const double Drag = FMath::Exp(-5.5 * DeltaSeconds);
    for (int32 Index = 0; Index < JumpSparks.Num(); ++Index)
    {
        FJumpSpark& Spark = JumpSparks[Index];
        Spark.Life = FMath::Max(0.0, Spark.Life - DeltaSeconds);
        Spark.Velocity *= Drag;
        Spark.Location += Spark.Velocity * DeltaSeconds;
        bAlive |= Spark.Life > 0.0;
        // Shrink with an eased curve so each spark pops out full size and dwindles away.
        const double Remaining = Spark.Life / Spark.MaxLife;
        const double Size = FMath::Max(0.0001, Spark.Size * Remaining * (2.0 - Remaining));
        JumpSparkTransforms[Index] = FTransform(Spark.Velocity.Rotation(), Spark.Location,
            FVector(Size * Spark.Stretch, Size, Size));
    }
    JumpBurst->BatchUpdateInstancesTransforms(0, JumpSparkTransforms, true, true, true);
    JumpBurst->SetVisibility(bAlive);
}

bool APaddleCar::RefillBoost(double Amount)
{
    const double AddedCharge = FMath::Clamp(Amount, 0.0, MaxBoost - BoostCharge);
    BoostCharge += AddedCharge;
    return AddedCharge > 0.0;
}

void APaddleCar::ResetPractice()
{
    if (APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
    {
        Game->ResetPractice(*this);
    }
}

void APaddleCar::BuildBodywork()
{
    Embers.SetNum(40);
    EmberTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), Embers.Num());
    BoostEmbers->AddInstances(EmberTransforms, false, true);
    PaddleVisuals::SetColor(*BoostEmbers, ColorMaterial, FLinearColor(0.4f, 1.55f, 2.8f));
    SpeedTrailTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), 2 * (MaxTrailPoints + 1));
    SpeedTrailRibbons->AddInstances(SpeedTrailTransforms, false, true);
    PaddleVisuals::SetColor(*SpeedTrailRibbons, ColorMaterial,
        bBot ? FLinearColor(2.8f, 1.2f, 0.35f) : FLinearColor(0.4f, 2.6f, 2.0f));
    JumpSparks.SetNum(52);
    JumpSparkTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), JumpSparks.Num());
    JumpBurst->AddInstances(JumpSparkTransforms, false, true);
    // The emissive engine material isn't enabled for instanced meshes, so use the same shape material as the embers.
    PaddleVisuals::SetColor(*JumpBurst, ColorMaterial,
        bBot ? FLinearColor(2.6f, 1.1f, 0.4f) : FLinearColor(0.9f, 2.2f, 2.8f));
    const FLinearColor Paint = FLinearColor::FromSRGBColor(bBot ? FColor(230, 92, 26) : FColor(49, 127, 163));
    const FLinearColor Roof = FLinearColor::FromSRGBColor(FColor(209, 224, 225));
    const FLinearColor Glass = FLinearColor::FromSRGBColor(FColor(29, 48, 65));
    const FLinearColor Trim = FLinearColor::FromSRGBColor(FColor(27, 36, 49));
    const FLinearColor Rubber = FLinearColor::FromSRGBColor(FColor(17, 22, 32));
    const FLinearColor Metal = FLinearColor::FromSRGBColor(FColor(119, 144, 156));
    const FLinearColor Orange = FLinearColor::FromSRGBColor(FColor(255, 147, 72));
    const FLinearColor Red = FLinearColor::FromSRGBColor(FColor(255, 75, 58));

    // Shell coordinates are centimetres relative to the unchanged collision box.
    // The full track stays visible outside the waist and the tapered canopy.
    const FBodySection Body[] = {
        {-88, 39, -23, -5}, {-76, 44, -28, 1}, {-48, 42, -28, 3},
        {-12, 39, -27, 0}, {36, 41, -26, -6}, {68, 43, -26, -9}, {88, 37, -23, -13}
    };
    const FBodySection Cabin[] = {
        {-66, 32, -2, 6}, {-42, 30, -1, 25}, {-7, 28, -3, 26}, {32, 34, -9, -1}
    };
    PaddleVisuals::AddMesh(*this, BuildLoft(Body, 4), ColorMaterial, Paint);
    PaddleVisuals::AddMesh(*this, BuildLoft(Cabin, 3), ColorMaterial, Glass);

    const auto Panel = [this](const FVector& Center, const FVector& Size, const FLinearColor& Color,
        const FRotator& Rotation = FRotator::ZeroRotator)
    {
        PaddleVisuals::AddDecoration(*this, CubeMesh, FTransform(Rotation, Center, Size / 100.0), ColorMaterial, Color);
    };

    // Floating wing, centre racing stripe and recessed rear valance.
    Panel(FVector(-24, 0, 26), FVector(39, 52, 3), Roof, FRotator(1.5, 0, 0));
    Panel(FVector(-24, 0, 27.6), FVector(39, 13, 0.6), Paint, FRotator(1.5, 0, 0));
    Panel(FVector(-24, 0, 28), FVector(39, 3, 0.5), Orange, FRotator(1.5, 0, 0));
    Panel(FVector(-78, 0, 14), FVector(14, 96, 3), Trim, FRotator(-7, 0, 0));
    Panel(FVector(-78, 0, 15.5), FVector(11, 92, 1), Paint, FRotator(-7, 0, 0));
    Panel(FVector(-86, 0, -19), FVector(8, 77, 12), Trim);
    Panel(FVector(-89, 0, -12), FVector(2, 36, 8), Trim);
    Panel(FVector(-90, 0, -11), FVector(0.7, 22, 2), Orange);

    Panel(FVector(86, 0, -24), FVector(9, 81, 5), Trim);
    Panel(FVector(88, 0, -17), FVector(3, 39, 8), Trim);
    Panel(FVector(51, 0, -7), FVector(31, 14, 1), Trim, FRotator(-5, 0, 0));
    for (double X : {42., 49., 56.})
        Panel(FVector(X, 0, -6 + (51 - X) * 0.09), FVector(2, 12, 1), Metal);

    PaddleVisuals::FMesh Arches;
    PaddleVisuals::FMesh Lips;
    for (const double Side : {-1.0, 1.0})
    {
        Panel(FVector(-77, Side * 28, 6), FVector(5, 4, 17), Trim, FRotator(12, 0, 0));
        Panel(FVector(-78, Side * 47, 14), FVector(16, 2, 8), Paint, FRotator(-7, 0, 0));
        Panel(FVector(-87, Side * 28, -6), FVector(5, 20, 7), Trim);
        Panel(FVector(-89.5, Side * 28, -5), FVector(1, 17, 3), Red);
        Panel(FVector(87, Side * 29, -14), FVector(5, 16, 5), Roof, FRotator(0, -Side * 14, 0));
        Panel(FVector(-22, Side * 30, 12), FVector(4, 3, 25), Paint, FRotator(-9, 0, 0));
        Panel(FVector(0, Side * 41, -23), FVector(55, 9, 9), Trim);
        Panel(FVector(0, Side * 45, -19), FVector(52, 2, 2), Orange);
        Panel(FVector(-12, Side * 41, -10), FVector(19, 5, 10), Trim, FRotator(13, 0, 0));

        // Keep the lip, bore and bumper on distinct planes even when the boost is off.
        PaddleVisuals::AddDecoration(*this, CylinderMesh,
            FTransform(FRotator(90, 0, 0), FVector(ExhaustX + 6.0, Side * ExhaustOffset, -11.5), FVector(0.23, 0.23, 0.18) * LengthScale), ColorMaterial, Metal);
        PaddleVisuals::AddDecoration(*this, CylinderMesh,
            FTransform(FRotator(90, 0, 0), FVector(ExhaustX, Side * ExhaustOffset, -11.5), FVector(0.17, 0.17, 0.024) * LengthScale), ColorMaterial, Trim);
        for (const bool bCore : {false, true})
        {
            UStaticMeshComponent* Plume = PaddleVisuals::AddDecoration(*this, ConeMesh,
                FTransform(FRotator(-90, 0, 0), FVector(ExhaustX, Side * ExhaustOffset, -11.5)),
                bCore && GlowMaterial ? GlowMaterial.Get() : ColorMaterial.Get(),
                bCore ? FLinearColor(0.60f, 1.80f, 2.7f) : FLinearColor(0.06f, 0.6f, 1.0f));
            Plume->SetCastShadow(false);
            Plume->SetVisibility(false);
            BoostPlumes.Add(Plume);
        }

        for (const double Axle : {-1.0, 1.0})
        {
            const FRotator WheelRotation(0, 0, 90);
            const FVector WheelCenter(Axle * WheelBaseHalf, Side * TrackHalf, WheelRadius - RideHeight);
            // Separate curved fenders leave the spinning wheel assembly untouched.
            const auto Arc = [&](double Angle, double Radius, double Y)
            {
                return FVector(WheelCenter.X + Radius * FMath::Cos(Angle), Y,
                    WheelCenter.Z + Radius * FMath::Sin(Angle));
            };
            const double Inner = Side * 36;
            const double Outer = Side * (HalfWidth - 1);
            for (int32 Segment = 0; Segment < 16; ++Segment)
            {
                const double A = Segment * UE_DOUBLE_PI / 16;
                const double B = (Segment + 1) * UE_DOUBLE_PI / 16;
                const double Left = FMath::Min(Inner, Outer);
                const double Right = FMath::Max(Inner, Outer);
                Arches.AddFace(Arc(A, 31, Left), Arc(A, 31, Right), Arc(B, 31, Right), Arc(B, 31, Left));
                Lips.AddFace(Arc(A, 27, Right), Arc(A, 27, Left), Arc(B, 27, Left), Arc(B, 27, Right));
                const double Start = Side > 0 ? A : B;
                const double End = Side > 0 ? B : A;
                Lips.AddFace(Arc(Start, 27, Outer), Arc(End, 27, Outer), Arc(End, 31, Outer), Arc(Start, 31, Outer));
            }
            USceneComponent* Hub = NewObject<USceneComponent>(this);
            AddInstanceComponent(Hub);
            Hub->SetupAttachment(Chassis);
            Hub->SetRelativeLocation(WheelCenter);
            Hub->ComponentTags.Add(TEXT("WheelHub"));
            Hub->RegisterComponent();
            WheelHubs.Add(Hub);
            // Keep the spinning hub at unit scale. A cylinder's circular face
            // is local XY, even after it has been turned onto the axle.
            constexpr double HalfWidthOnAxle = HalfWidth - TrackHalf;
            const auto Disc = [&](double Radius, double Depth, double Offset, const FLinearColor& Color)
            {
                const FVector Size(2 * Radius, 2 * Radius, Depth);
                PaddleVisuals::AddDecoration(*this, CylinderMesh,
                    FTransform(WheelRotation, FVector(0, Side * Offset, 0), Size / 100.0), ColorMaterial, Color, Hub);
            };
            Disc(WheelRadius, 1.5 * HalfWidthOnAxle, 0, Rubber);
            Disc(WheelRadius * 0.67, 0.2 * HalfWidthOnAxle, 0.75 * HalfWidthOnAxle, Trim);
            for (double Angle : {0.0, 60.0, 120.0})
            {
                const FVector Size(1.2 * WheelRadius, 0.1 * HalfWidthOnAxle, 0.15 * WheelRadius);
                PaddleVisuals::AddDecoration(*this, CubeMesh,
                    FTransform(FRotator(Angle, 0, 0), FVector(0, Side * 0.89 * HalfWidthOnAxle, 0), Size / 100.0),
                    ColorMaterial, Angle == 0 ? Orange : Metal, Hub);
            }
            Disc(WheelRadius * 0.2, 0.12 * HalfWidthOnAxle, 0.94 * HalfWidthOnAxle, Roof);
        }
    }
    PaddleVisuals::AddMesh(*this, Arches, ColorMaterial, Paint);
    PaddleVisuals::AddMesh(*this, Lips, ColorMaterial, Trim);
}

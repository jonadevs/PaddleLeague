#include "PaddleCar.h"
#include "PaddleDemolition.h"
#include "PaddleJumpInput.h"
#include "PaddleShift.h"
#include "PaddleBoost.h"
#include "PaddleLan.h"
#include "PaddleScript.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "DrawDebugHelpers.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCourtQuery.h"
#include "PaddleCourtStyle.h"
#include "PaddleAudio.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "PaddlePhysics.h"
#include "PaddleRumble.h"
#include "PaddleSightFade.h"
#include "PaddleSkins.h"
#include "PaddleVisuals.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr double CameraScale = FPaddlePreferences::CameraScale;
    constexpr double RespawnSeconds = 3.0;
    constexpr double EmberLifetime = 0.29;
    constexpr double EmberInterval = 0.016;
    // Rear-wheel trails: seconds a point lasts, travel between points, most points per side, and ribbon size.
    constexpr double TrailLife = 0.45;
    constexpr double TrailSpacing = 30.0 * APaddleCar::VisualScale;
    constexpr int32 MaxTrailPoints = 80;
    constexpr double TrailWidth = 9.0 * APaddleCar::VisualScale;
    constexpr double TrailThickness = 4.0 * APaddleCar::VisualScale;
    constexpr double PullbackSeconds = 0.2;
    // Car cam heading follow on the ground, from the retail camera reference (Planung/RLFeelResearch.md).
    constexpr double CarCamTurnRate = 13.39;
    constexpr double CarCamStiffTurnScale = 3.427;
    // Retail ball cam, kept together: the ball pitch where the view starts to follow, the pitch of the full share, that
    // share, how far the focus rises per degree of ball pitch (0.005 uu per rotator unit) and the rotation ease per second.
    constexpr double BallCamPitchStart = 22.0;
    constexpr double BallCamPitchFull = 43.9;
    constexpr double BallCamPitchShare = 0.8;
    constexpr double BallCamFocusRise = 0.91;
    constexpr double BallCamEase = 8.59;

    // How loud and how far left or right a sound at Where is for the local player, heard from the camera.
    void Hear(const UWorld* World, const FVector& Where, float& Fade, float& Pan)
    {
        Fade = 1.f;
        Pan = 0.f;
        const APlayerController* Local = World ? World->GetFirstPlayerController() : nullptr;
        if (!Local || !Local->PlayerCameraManager) return;
        const FVector Ear = Local->PlayerCameraManager->GetCameraLocation();
        const FVector Right = Local->PlayerCameraManager->GetCameraRotation().RotateVector(FVector::RightVector);
        const FVector Offset = Where - Ear;
        const double Distance = Offset.Size();
        Fade = PaddleSound::Fade(Distance);
        Pan = PaddleSound::Pan(Distance, Distance > 1. ? Offset.Dot(Right) / Distance : 0.);
    }
}

APaddleCar::APaddleCar()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(false);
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
    // The reference car has no damping of its own; air control damps its spin (UpdateAirTorque).
    Chassis->SetLinearDamping(0.0f);
    Chassis->SetAngularDamping(0.0f);
    Chassis->SetSimulatePhysics(true);

    // Not a primitive, so it can never weld to the chassis or change its mass.
    // Apply each prediction correction once, above all visible vehicle parts.
    // The chassis and suspension queries keep their physics poses.
    PresentationRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PresentationRoot"));
    PresentationRoot->SetupAttachment(Chassis);
    SkinRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SkinRoot"));
    SkinRoot->SetupAttachment(PresentationRoot);
    SkinRoot->SetRelativeScale3D(FVector(VisualScale));

    BoostLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BoostLight"));
    BoostLight->SetupAttachment(PresentationRoot);
    BoostLight->SetRelativeLocation(FVector(-175 * LengthScale * VisualScale, 0, 2));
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

    AirPressure = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("AirPressure"));
    AirPressure->SetupAttachment(PresentationRoot);
    AirPressure->SetAbsolute(true, true, true);
    AirPressure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AirPressure->SetCollisionResponseToAllChannels(ECR_Ignore);
    AirPressure->SetGenerateOverlapEvents(false);
    AirPressure->SetCanEverAffectNavigation(false);
    AirPressure->SetCastShadow(false);
    AirPressure->SetVisibility(false);
}

bool APaddleCar::IsBikePrototype() const
{
    // Only the explicit development launcher substitutes test controls for the main menu.
    static const bool bPrototype = FParse::Param(FCommandLine::Get(), TEXT("BikePrototype"));
    return bBike && bPrototype;
}

void APaddleCar::RefreshVehicle()
{
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const bool bUseBike = !bRival && !bBot && Game && !Game->IsLan() && PaddleSkins::Equipped(GetWorld()).IsBike();
    if (bBike == bUseBike) return;
    bBike = bUseBike;
    Chassis->SetBoxExtent(BodyExtent());
    BoostLight->SetRelativeLocation(bBike ? FVector(-73, 0, 5) : FVector(-175 * LengthScale * VisualScale, 0, 2));
    if (HasActorBegunPlay())
    {
        // The Garage equips while parked. Rebase at the same mass centre and discard old suspension state.
        Chassis->SetCenterOfMass(MassOffset() - FVector::UpVector * (BodyRideHeight() - RideHeight));
        ResetTo(APaddleGameMode::CarStart);
    }
    else
    {
        SetActorTransform(AdjustPlacement(GetActorTransform()), false, nullptr, ETeleportType::TeleportPhysics);
    }
}

void APaddleCar::BeginPlay()
{
    Super::BeginPlay();

    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    RefreshVehicle();
    UPhysicalMaterial* Surface = NewObject<UPhysicalMaterial>(this);
    // The reference's chassis against the court: friction 0.3, restitution 0.3 (the lower friction and the higher
    // restitution win against the court's 0.6 and 0.3). Car–car and car–ball pairs are set per contact.
    Surface->Friction = 0.3f;
    Surface->bOverrideFrictionCombineMode = true;
    Surface->FrictionCombineMode = EFrictionCombineMode::Min;
    Surface->Restitution = 0.3f;
    Surface->bOverrideRestitutionCombineMode = true;
    Surface->RestitutionCombineMode = EFrictionCombineMode::Max;
    Chassis->SetPhysMaterialOverride(Surface);
    Chassis->SetMassOverrideInKg(NAME_None, PaddlePhysics::CarMassKg, true);
    Chassis->SetCenterOfMass(MassOffset() - FVector::UpVector * (BodyRideHeight() - RideHeight));
    // The limit itself is applied after the solve (FinishStep); this only stops a runaway inside it.
    PaddlePhysics::SetSpeedLimit(Chassis->BodyInstance, PaddlePhysics::MaxSpeed * 2.0);
    PaddlePhysics::NeverSleep(Chassis->BodyInstance);
    BuildEffects();
    // The active style skins the car. Without the game mode (another level), use the Classic look.
    if (const APaddleCourtStyle* Style = Game ? Game->GetStyle() : nullptr)
    {
        Style->SkinCar(*this, bOrange);
    }
    else
    {
        ApplySkin(PaddleSkins::ClassicCar(bOrange, {ColorMaterial, GlowMaterial, CubeMesh, CylinderMesh, ConeMesh, nullptr},
            PaddleSkins::Equipped(GetWorld(), bBike)));
    }
    if (const auto* Local = Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController()))
        CourtAudio->Inputs->SetLevels(Local->GetPreferences().Volume);
    if (!bBot && HasAuthority()) CourtAudio->Start();
}

void APaddleCar::SetRival()
{
    bRival = true;
    bOrange = true;
    if (!HasAuthority()) CourtAudio->Start();
    else if (HasActorBegunPlay()) CourtAudio->Stop();
}

void APaddleCar::PlayContact(double Speed, const FVector& Where) const
{
    const APaddleCar* Player = this;
    if (bBot || HasAuthority() == bRival)
    {
        // Another car's hit plays through the local player's mixer, from where it happened.
        const APlayerController* Local = GetWorld()->GetFirstPlayerController();
        Player = Local ? Cast<APaddleCar>(Local->GetPawn()) : nullptr;
        if (!Player || Player == this) return;
    }
    float Fade = 1.f, Pan = 0.f;
    if (Player != this) Hear(GetWorld(), Where, Fade, Pan);
    FPaddleSoundInputs& Sound = *Player->CourtAudio->Inputs;
    Sound.StrikeFade.Store(Fade);
    Sound.StrikePan.Store(Pan);
    Sound.Strike.Store(FMath::Clamp(Speed / 2600.0, 0.18, 1.0));
}

void APaddleCar::PlayGoal() const
{
    CourtAudio->Inputs->Goal.Store(true);
    UPaddleRumble::Goal(*this);
}

void APaddleCar::PlayCrowd(double Level) const
{
    CourtAudio->Inputs->CrowdHit.Store(Level);
}

void APaddleCar::PlayBounce(double Speed, const FVector& Where) const
{
    if (bBot || HasAuthority() == bRival) return;
    // Louder for a harder bounce, quieter and to one side the farther off it is.
    float Fade, Pan;
    Hear(GetWorld(), Where, Fade, Pan);
    CourtAudio->Inputs->BouncePan.Store(Pan);
    CourtAudio->Inputs->Bounce.Store(FMath::Clamp(Speed / 3000.0, 0.1, 1.0) * Fade);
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
    PlayerInputComponent->BindAction(TEXT("BallCam"), IE_Pressed, this, &APaddleCar::PressBallKey);
    PlayerInputComponent->BindAction(TEXT("BallCam"), IE_Released, this, &APaddleCar::ReleaseBallKey);
}

void APaddleCar::ReceiveControls(const FPaddleControls& Input)
{
    Controls = Input;
    LastPacket = GetWorld()->GetTimeSeconds();
}

FPaddleControls APaddleCar::RemoteInput() const
{
    if (GetWorld()->GetTimeSeconds() - LastPacket < 0.25) return Controls;
    FPaddleControls Neutral;
    Neutral.JumpPresses = Controls.JumpPresses;
    Neutral.JumpAxes = Controls.JumpAxes;
    Neutral.Sequence = Controls.Sequence;
    return Neutral;
}

void APaddleCar::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bRemovePending)
    {
        // A demolition from the physics step, which already moved the body out of play.
        bRemovePending = false;
        // A reconnect can first see a wreck long after the impact.
        if (GetRespawnDelay() > RespawnSeconds - .5 && GetNetMode() != NM_DedicatedServer)
        {
            FActorSpawnParameters Params;
            Params.Owner = this;
            GetWorld()->SpawnActor<APaddleDemolition>(DemolitionPoint, FRotator::ZeroRotator, Params);
            UPaddleRumble::Demolition(*this, DemolitionPoint);
        }
        if (const APlayerController* Local = GetWorld()->GetFirstPlayerController())
            if (const auto* PlayerCar = Cast<APaddleCar>(Local->GetPawn()))
            {
                float Fade, Pan;
                Hear(GetWorld(), DemolitionPoint, Fade, Pan);
                PlayerCar->CourtAudio->Inputs->DemolitionFade.Store(Fade);
                PlayerCar->CourtAudio->Inputs->DemolitionPan.Store(Pan);
                PlayerCar->CourtAudio->Inputs->Demolition.Store(true);
            }
        SetActorHiddenInGame(true);
        ClearSpeedTrails();
    }
    if (bShowPending && FVector::DistSquared(GetActorLocation(), ShowTarget) < FMath::Square(60.0))
    {
        // A respawn from the physics step. Show the car once the smoothed position has arrived,
        // so it never appears on its way from below the court.
        bShowPending = false;
        ResetPresentation();
        SetActorHiddenInGame(false);
    }
    UpdateAirPressure(DeltaSeconds);

    APaddleGameMode* Mode = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Player = Cast<APaddlePlayerController>(GetController());
    const bool bLocal = Player && Player->IsLocalController() && !bBot;
    if (bLocal)
    {
        if (const auto* Style = PaddleLan::LocalStyle(GetWorld()))
            CourtAudio->Inputs->Venue.Store(Style->GetStyle());
        const auto& Cinema = Player->Cinema;
        CourtAudio->Inputs->CrowdLift.Store(Cinema.Shot==FPaddleCinema::EShot::Victory ? 1.f :
            Cinema.bOvertime ? .72f : Cinema.Active() ? .38f : 0.f);
        UpdateCameraInput(DeltaSeconds, *Player);
    }
    if (bLocal && Player->IsLan() && (Player->InLobby() || Player->IsControlsMenuOpen() || IsOut()))
    {
        const uint32 Presses = Controls.JumpPresses;
        Controls = {};
        Controls.JumpPresses = Presses;
        if (!Mode) Player->SendLanControls(Controls, DeltaSeconds);
    }
    CourtAudio->Inputs->Out.Store(IsOut());
    if (Shift && !FormStep && !Shift->Kinematic() && Shift->Active()) Shift->Reset();
    if (IsOut() || (Mode && !Mode->CanDrive()))
    {
        if (bLocal && Mode) Mode->SubmitStepInput(Controls);
        CourtAudio->Inputs->Slide.Store(0);
        CourtAudio->Inputs->Speed.Store(0);
        CourtAudio->Inputs->Throttle.Store(0);
        CourtAudio->Inputs->Boost.Store(0);
        UpdateBoostVisuals(DeltaSeconds, false);
        // A demolished player still hears the others. Nobody drives during a replay or before kickoff.
        if (bLocal) UpdateOtherCarSounds(!Mode || Mode->CanDrive());
        return;
    }
    const auto Axis = [this](FName Name) { return bBot ? 0.0f : GetInputAxisValue(Name); };
    const auto Gamepad = [Player, this](EPaddleControl Control)
    {
        return Player ? Player->GetGamepadValue(Control, !bOnGround) : 0.0f;
    };

    // Sample the controls for the physics steps until the next frame. The bot sets its own inside the step.
    if (bLocal && !Player->InLobby() && !Player->IsControlsMenuOpen())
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
        // SHIFT-01 runs on the Powerslide key or the Accelerate trigger, since W and the stick already walk.
        Controls.bRun = Axis(TEXT("Powerslide")) > 0.5f || Gamepad(EPaddleControl::Accelerate) > 0.5f;
        const bool bPadJump = Gamepad(EPaddleControl::Jump) > 0.5f;
        if (bPadJump && !bGamepadJumpHeld) ++Controls.JumpPresses;
        bGamepadJumpHeld = bPadJump;
        Controls.bJumpHeld = bPadJump || Axis(TEXT("JumpHold")) > 0.5f;
    }
    const bool bMatch = !Mode || Mode->IsDuel() || Mode->IsLan();
    const bool bReadInput = bLocal && !Player->InLobby() && !Player->IsControlsMenuOpen() && !Player->IsGarage();
    if (Shift && !bBot && bMatch) Shift->MatchTick(DeltaSeconds, bReadInput ? Player : nullptr);
    else if (bReadInput && HasShift() && !Mode->InGuidedPractice()) Shift->Tick(DeltaSeconds, *Player);
    if (bReadInput && !Mode) Player->SendLanControls(Controls, DeltaSeconds);
    if (Shift && !bMatch && (Shift->Active() || Shift->bBraking))
    {
        const uint32 Presses = Controls.JumpPresses;
        Controls = {};
        Controls.JumpPresses = Presses;
        JumpPressesUsed = Presses;
    }
    if (bLocal && Mode) Mode->SubmitStepInput(Controls);

    const bool bResetPressed = bLocal && !Player->IsLan() && Gamepad(EPaddleControl::ResetPractice) > 0.5f;
    if (bResetPressed && !bGamepadResetHeld)
    {
        ResetPractice();
    }
    bGamepadResetHeld = bResetPressed;

    // Wheels, sound and boost effects follow the smoothed car the player sees.
    const FVector Velocity = GetVelocity();
    if (bBike && bBikeOverlay && !IsOut())
    {
        DrawDebugBox(GetWorld(), GetActorLocation(), BodyExtent(), GetActorQuat(), FColor::Cyan, false, 0, 0, 1.4f);
    }
    const double ForwardSpeed = FVector::DotProduct(Velocity, GetActorForwardVector());
    WheelAngle = FMath::UnwindDegrees(WheelAngle - FMath::RadiansToDegrees(ForwardSpeed * DeltaSeconds / ShownWheelRadius()));
    SteerAngle = FMath::FInterpTo(SteerAngle, (bBot ? StepControls : Controls).Steering * 28.0, DeltaSeconds, 14.0);
    for (USceneComponent* Hub : WheelHubs)
    {
        const double Yaw = !bBike && Hub->GetRelativeLocation().X > 0.0 ? SteerAngle : 0.0;
        Hub->SetRelativeRotation(FRotator(WheelAngle, Yaw, 0));
        if (VisualLayout.bKestrel)
        {
            for (USceneComponent* Child : Hub->GetAttachChildren())
                if (Child->ComponentHasTag(TEXT("PaddleBrake")))
                    Child->SetRelativeRotation(FRotator(-WheelAngle, 0, 0));
        }
    }
    if (Shift) Shift->Pose(WheelAngle, SteerAngle);
    UpdateBoostVisuals(DeltaSeconds, bBoosting);
    CourtAudio->Inputs->Throttle.Store(FMath::Abs(HasAuthority() ? Pedal : Controls.Throttle));
    CourtAudio->Inputs->Speed.Store(FMath::Min(1.0, Velocity.Size() / PaddlePhysics::MaxSpeed));
    CourtAudio->Inputs->Boost.Store(bBoosting ? 1.0f : 0.0f);
    const double Lateral = FMath::Abs(Velocity.Dot(GetActorRightVector()));
    CourtAudio->Inputs->Slide.Store(bOnGround ? Handbrake * FMath::SmoothStep(60., 680., Lateral) : 0.);
    if (bLocal) UpdateOtherCarSounds(true);
}

const FPaddleSoundInputs& APaddleCar::GetSoundInputs() const
{
    return *CourtAudio->Inputs;
}

void APaddleCar::UpdateOtherCarSounds(bool bAudible)
{
    static_assert(UE_ARRAY_COUNT(HeardCars) == FPaddleSoundInputs::OtherCarCount);
    struct FHeard
    {
        APaddleCar* Car;
        float Fade, Pan, Jump, Dodge, Landing;
    };
    TArray<FHeard, TInlineAllocator<8>> Nearby;
    for (TActorIterator<APaddleCar> It(GetWorld()); It; ++It)
    {
        APaddleCar* Other = *It;
        if (Other == this) continue;
        // One-shots come from the state the other car's own steps already set, so they work the same for bots,
        // the host's copy of a guest and a guest's predicted opponents.
        FHeard Heard{Other, 0, 0, 0, 0, 0};
        if (Other->bHasJumped && !Other->bHeardJump) Heard.Jump = 1;
        if (Other->bHasDoubleJumped && !Other->bHeardDoubleJump) Heard.Jump = .7f;
        if (Other->bHasFlipped && !Other->bHeardFlip) Heard.Dodge = 1;
        if (Other->bOnGround && !Other->bHeardGround)
            Heard.Landing = .32 + .65 * FMath::SmoothStep(60., 950., -Other->HeardVelocity.Dot(Other->GetActorUpVector()));
        Other->bHeardJump = Other->bHasJumped;
        Other->bHeardDoubleJump = Other->bHasDoubleJumped;
        Other->bHeardFlip = Other->bHasFlipped;
        Other->bHeardGround = Other->bOnGround;
        Other->HeardVelocity = Other->GetVelocity();
        // SHIFT-01 on foot has no engine. Its footsteps stay with its own player.
        if (!bAudible || Other->IsHidden() || Other->IsOut() || Other->FormStep) continue;
        Hear(GetWorld(), Other->GetActorLocation(), Heard.Fade, Heard.Pan);
        Nearby.Add(Heard);
    }
    // Keep the loudest cars, by distance from the camera. A car keeps its slot while it stays among them, so its
    // engine never jumps to another voice.
    Nearby.Sort([](const FHeard& A, const FHeard& B) { return A.Fade > B.Fade; });
    if (Nearby.Num() > FPaddleSoundInputs::OtherCarCount) Nearby.SetNum(FPaddleSoundInputs::OtherCarCount);
    for (TWeakObjectPtr<APaddleCar>& Slot : HeardCars)
        if (!Nearby.ContainsByPredicate([&Slot](const FHeard& Heard) { return Heard.Car == Slot.Get(); })) Slot = nullptr;
    for (const FHeard& Heard : Nearby)
    {
        bool bPlaced = false;
        for (const TWeakObjectPtr<APaddleCar>& Slot : HeardCars) bPlaced |= Slot.Get() == Heard.Car;
        for (TWeakObjectPtr<APaddleCar>& Slot : HeardCars)
            if (!bPlaced && !Slot.IsValid())
            {
                Slot = Heard.Car;
                bPlaced = true;
            }
    }
    FPaddleSoundInputs& Sound = *CourtAudio->Inputs;
    for (int32 I = 0; I < FPaddleSoundInputs::OtherCarCount; ++I)
    {
        FPaddleSoundInputs::FOtherCar& Out = Sound.Others[I];
        const FHeard* Heard = Nearby.FindByPredicate([this, I](const FHeard& Entry) { return Entry.Car == HeardCars[I].Get(); });
        if (!Heard)
        {
            Out.Fade.Store(0);
            Out.Boost.Store(0);
            continue;
        }
        const APaddleCar& Other = *Heard->Car;
        Out.Speed.Store(FMath::Min(1.0, Other.GetVelocity().Size() / PaddlePhysics::MaxSpeed));
        Out.Throttle.Store(FMath::Abs(Other.Pedal));
        Out.Boost.Store(Other.bBoosting ? 1.f : 0.f);
        Out.Pan.Store(Heard->Pan);
        Out.Fade.Store(Heard->Fade);
        if (Heard->Jump > 0) Out.Jump.Store(Heard->Jump);
        if (Heard->Dodge > 0) Out.Dodge.Store(Heard->Dodge);
        if (Heard->Landing > 0) Out.Landing.Store(Heard->Landing);
    }
}

namespace
{
    using PaddlePhysics::FCurvePoint;
    // Reference tables (RocketSim RLConst.h). Speeds are forward speeds in cm/s.
    constexpr FCurvePoint SteerAngleCurve[] = {{0, 0.53356}, {500, 0.31930}, {1000, 0.18203}, {1500, 0.10570},
        {1750, 0.08507}, {3000, 0.03454}};
    constexpr FCurvePoint SlideSteerAngleCurve[] = {{0, 0.39235}, {2500, 0.12610}};
    constexpr FCurvePoint DriveTorqueCurve[] = {{0, 1.0}, {1400, 0.1}, {1410, 0.0}};
    // Input: the contact normal's Z. Scales friction when no throttle is held.
    constexpr FCurvePoint NonStickyFrictionCurve[] = {{0, 0.1}, {0.7075, 0.5}, {1, 1.0}};
    // Input: the share of the hard point's slip along the wheel's rolling direction.
    constexpr FCurvePoint LatFrictionCurve[] = {{0, 1.0}, {1, 0.2}};
    constexpr FCurvePoint HandbrakeLongFrictionCurve[] = {{0, 0.5}, {1, 0.9}};
    constexpr double HandbrakeLatFriction = 0.1;
    constexpr FCurvePoint BumpGroundCurve[] = {{0, 5.0 / 6.0}, {1400, 1100}, {2200, 1530}};
    constexpr FCurvePoint BumpAirCurve[] = {{0, 5.0 / 6.0}, {1400, 1390}, {2200, 1945}};
    constexpr FCurvePoint BumpUpCurve[] = {{0, 2.0 / 6.0}, {1400, 278}, {2200, 417}};

    constexpr double Mass = PaddlePhysics::CarMassKg;
    // Engine and brake force per wheel (kg cm/s^2), and the friction scale of the reference's vehicle (mass / 3).
    constexpr double ThrottleForce = Mass * 400.0;
    constexpr double BrakeForce = Mass * (14.25 + 1.0 / 3.0);
    constexpr double FrictionScale = Mass / 3.0;
    constexpr double RollingFrictionScale = 113.73963;
    constexpr double StoppingSpeed = 25.0;
    constexpr double CoastingBrake = 0.15;
    constexpr double BrakingNoThrottleSpeed = 0.01;
    constexpr double ThrottleDeadZone = 0.001;
    constexpr double AirThrottleAcceleration = 200.0 / 3.0;
    constexpr double PowerslideRise = 5.0;
    constexpr double PowerslideFall = 2.0;
    // Suspension (the reference's btVehicleRL settings). Lengths in cm.
    constexpr double SuspensionStiffness = 500.0;
    constexpr double DampingCompression = 25.0;
    constexpr double DampingRelaxation = 40.0;
    constexpr double SuspensionSubtraction = 0.05 * 50.0;
    // Bullet's default error reduction for the wheel's penetration push.
    constexpr double ContactErp = 0.2;

    constexpr double JumpAcceleration = 4375.0 / 3.0;
    constexpr double JumpImpulse = 875.0 / 3.0;
    constexpr double JumpMinTime = 0.025;
    constexpr double JumpResetPad = 1.0 / 40.0;
    constexpr double JumpMaxTime = 0.2;
    constexpr double JumpMinScale = 0.62;
    constexpr double DoubleJumpMaxDelay = 1.25;
    constexpr double DodgeDeadZone = 0.5;
    constexpr double FlipZDamp = 0.35;
    constexpr double FlipZDampStart = 0.15;
    constexpr double FlipZDampEnd = 0.21;
    constexpr double FlipTorqueTime = 0.65;
    constexpr double FlipPitchLockExtra = 0.3;
    constexpr double FlipInitialSpeed = 500.0;
    constexpr double FlipTorqueRoll = 260.0;
    constexpr double FlipTorquePitch = 224.0;
    constexpr double FlipForwardMaxScale = 1.0;
    constexpr double FlipSideMaxScale = 1.9;
    constexpr double FlipBackwardMaxScale = 2.5;
    constexpr double FlipBackwardScale = 16.0 / 15.0;
    // Air control: torque and damping per axis (pitch, yaw, roll), times the reference's torque scale.
    constexpr double TorqueScale = 2.0 * UE_DOUBLE_PI / 65536.0 * 1000.0;
    constexpr double AirTorquePitch = 130.0, AirTorqueYaw = 95.0, AirTorqueRoll = 400.0;
    constexpr double AirDampPitch = 30.0, AirDampYaw = 20.0, AirDampRoll = 50.0;
    constexpr double AutoFlipImpulse = 200.0;
    constexpr double AutoFlipTorque = 50.0;
    constexpr double AutoFlipTime = 0.4;
    constexpr double AutoFlipNormalZ = UE_DOUBLE_INV_SQRT_2;
    constexpr double AutoFlipRoll = 2.8;
    constexpr double AutoRollForce = 100.0;
    constexpr double AutoRollTorque = 80.0;
    constexpr double BoostPerSecond = 100.0 / 3.0;
    constexpr double BoostMinTime = 0.1;
    constexpr double BoostGroundAcceleration = 2975.0 / 3.0;
    constexpr double BoostAirAcceleration = 3175.0 / 3.0;
    constexpr double BumpCooldownSeconds = 0.25;
    constexpr double BumpMinForward = 64.5;

    // Front right, front left, rear right, rear left, as the reference numbers them.
    const APaddleCar::FWheelSpec WheelSpecs[4] = {
        {FVector(51.25, 25.90, 20.755), 12.5, 38.755 - APaddleCar::SuspensionTravel, 36.0 - 0.25},
        {FVector(51.25, -25.90, 20.755), 12.5, 38.755 - APaddleCar::SuspensionTravel, 36.0 - 0.25},
        {FVector(-33.75, 29.50, 20.755), 15.0, 37.055 - APaddleCar::SuspensionTravel, 54.0 + 0.25 + 0.015},
        {FVector(-33.75, -29.50, 20.755), 15.0, 37.055 - APaddleCar::SuspensionTravel, 54.0 + 0.25 + 0.015}};

    double Sign(double Value) { return Value > 0.0 ? 1.0 : (Value < 0.0 ? -1.0 : 0.0); }
}

const APaddleCar::FWheelSpec& APaddleCar::WheelSpec(int32 Index)
{
    return WheelSpecs[Index];
}

bool APaddleCar::HasFlipOrJump() const
{
    return bOnGround || (!bHasFlipped && !bHasDoubleJumped && AirTimeSinceJump < DoubleJumpMaxDelay);
}

void APaddleCar::Demolish()
{
    PaddlePhysics::FBody* Body = PaddlePhysics::StepBody(Chassis->BodyInstance);
    bDemolishPending = false;
    if (!Body || bOut) return;
    bOut = true;
    RespawnSteps = PaddlePhysics::StepsFor(RespawnSeconds);
    WreckPose = PaddlePhysics::Pose(*Body);
    bShowPending = false;
    bRemovePending = true;
    // Out of play on this very step: the body waits far below the court, each car at its own spot.
    // Changing its collision from the game thread would only reach the physics a few steps later.
    Pending = {};
    PaddlePhysics::Teleport(*Body, FTransform(FVector(bOrange ? 6000.0 : -6000.0, 0.0, -40000.0)));
    ResetDrivingState();
}

APaddleCar* APaddleCar::ResolveCarContact(APaddleCar& First, APaddleCar& Second, const FVector& Point, bool bAllowDemo)
{
    APaddleCar* Victim = nullptr;
    for (int32 Round = 0; Round < 2; ++Round)
    {
        APaddleCar& Hitter = Round == 0 ? First : Second;
        APaddleCar& Other = Round == 0 ? Second : First;
        const PaddlePhysics::FBody* Self = Hitter.GetStepBody();
        const PaddlePhysics::FBody* Them = Other.GetStepBody();
        if (!Self || !Them || Hitter.IsOut() || Other.IsOut() || Hitter.bDemolishPending || Other.bDemolishPending) return Victim;
        if (Hitter.BumpedCar == &Other && Hitter.BumpCooldown > 0.0) continue;
        const FVector Center = PaddlePhysics::MassCenter(*Self);
        const FVector Delta = PaddlePhysics::MassCenter(*Them) - Center;
        const FVector Velocity = Self->V();
        if (Velocity.Dot(Delta) <= 0.0) continue;
        const FVector Direction = Velocity.GetSafeNormal();
        const double Toward = Velocity.Dot(Delta.GetSafeNormal());
        const double Away = FVector(Them->V()).Dot(Direction);
        if (Toward <= Away) continue;
        // Only the front bumper bumps or demolishes.
        const FVector Forward = FQuat(Self->R()).GetForwardVector();
        // Keep the same front contact region on the shorter walking shape.
        // The mass centre remains behind the origin in both forms.
        const double MinForward = Hitter.FormStep
            ? (BumpMinForward + MassOffset().X) * FPaddleShift::Radius / HalfLength - MassOffset().X
            : BumpMinForward;
        if ((Point - Center).Dot(Forward) <= MinForward) continue;
        // Teammates can bump each other but only opponents can be demolished.
        if (Hitter.bSupersonic && Hitter.IsOrange() != Other.IsOrange())
        {
            if (!bAllowDemo) return nullptr;
            Other.DemolitionPoint = Point;
            Other.bDemolishPending = true;
            Victim = &Other;
        }
        else
        {
            const FVector HitUp = Other.bOnGround ? FQuat(Them->R()).GetUpVector() : FVector::UpVector;
            Other.VelocityCache += Direction * PaddlePhysics::Curve(Other.bOnGround ? BumpGroundCurve : BumpAirCurve, Toward)
                + HitUp * PaddlePhysics::Curve(BumpUpCurve, Toward);
            UPaddleRumble::Bump(Hitter, Other, Toward);
        }
        Hitter.BumpedCar = &Other;
        Hitter.BumpCooldown = BumpCooldownSeconds;
    }
    return Victim;
}

void APaddleCar::StepPhysics(double DeltaSeconds, const FPaddleCourtQuery& Court, APaddleBall* Ball,
    TArrayView<APaddleCar* const> Others, bool bCanDrive, bool bKickoff)
{
    if (bDemolishPending) Demolish();
    PaddlePhysics::FBody* Body = GetStepBody();
    if (!Body || IsOut())
    {
        // Keep a press made together with a reset for the first step at the new spot.
        if (Pending.IsReady()) JumpPressesUsed = FMath::Max(JumpPressesUsed, StepControls.JumpPresses);
        bBoosting = false;
        Pedal = 0.0;
        return;
    }
    if (ResetNoticeSteps) --ResetNoticeSteps;
    UpdateMatchShape(*Body);
    EnforceReferenceInertia(*Body);
    const FTransform Pose = PaddlePhysics::Pose(*Body);
    // Keep the suspension working while input is locked during a countdown.
    if (!bCanDrive)
    {
        JumpPressesUsed = FMath::Max(JumpPressesUsed, StepControls.JumpPresses);
        StepControls = {};
        StepControls.JumpPresses = JumpPressesUsed;
    }
    else if (bBot && Ball && !bScriptDriven)
    {
        DriveBot(*Body, Pose, *Ball, Court, bKickoff, DeltaSeconds);
    }
    if (FormStep)
    {
        StepWalker(*Body, DeltaSeconds, Court);
        return;
    }
    if (Shift && Shift->bBraking)
    {
        StepControls.Throttle = StepControls.Steering = 0.;
        StepControls.bBoost = StepControls.bPowerslide = StepControls.bRun = false;
    }
    // The bodies the wheels can rest on besides the court: the ball and the other cars.
    TArray<const PaddlePhysics::FBody*, TInlineAllocator<4>> Dynamic;
    const auto* BallBody = Ball ? Ball->GetStepBody() : nullptr;
    if (BallBody) Dynamic.Add(BallBody);
    for (const APaddleCar* Other : Others)
    {
        const PaddlePhysics::FBody* OtherBody = Other && Other != this && !Other->IsOut() ? Other->GetStepBody() : nullptr;
        if (OtherBody) Dynamic.Add(OtherBody);
    }
    CastWheels(*Body, Court, Dynamic, DeltaSeconds);
    // Only the authority announces a recovered dodge. Resting on the pitch,
    // a car or the ball and client prediction corrections cannot retrigger it.
    if (BallBody && WheelContacts >= 3 && !HasFlipOrJump() && HasAuthority())
    {
        int32 OnBall = 0;
        for (const FWheelState& Wheel : Wheels) OnBall += Wheel.Ground == BallBody;
        if (OnBall >= 3) ResetNoticeSteps = ResetNoticeDuration;
    }
    const bool bLanded = !bOnGround && WheelContacts >= 3 && AirTime > .12;
    bOnGround = WheelContacts >= 3;
    // Both guest simulations wait for wheel clearance before consuming a buffered second tap.
    const bool bNetworkJump = StepControls.JumpAxes != 0;
    const bool bJumpPressed = PaddleJumpInput::Consume(StepControls.JumpPresses, JumpPressesUsed,
        bNetworkJump && bOnGround, bJumping && JumpTime < JumpMinTime + JumpResetPad);
    // A tap shorter than a step still holds the button for that step.
    StepControls.bJumpHeld |= bJumpPressed;
    if (bLanded)
    {
        const double Closing = -FVector(Body->V()).Dot(Pose.GetUnitAxis(EAxis::Z));
        if (Closing > 380.) QueueSurfaceWave(Pose.GetRotation(), FMath::SmoothStep(330., 850., Closing), EPressure::Landing);
        if (!bBot) CourtAudio->Inputs->Landing.Store(.32 + .65 * FMath::SmoothStep(60., 950., Closing));
    }
    const double ForwardSpeed = FVector(Body->V()).Dot(Pose.GetUnitAxis(EAxis::X));
    if (bBike) UpdateBike(*Body, FMath::Abs(ForwardSpeed), DeltaSeconds);
    UpdateWheels(*Body, ForwardSpeed, DeltaSeconds);
    if (WheelContacts < 3) UpdateAirTorque(*Body, WheelContacts == 0);
    else bFlipping = false;
    UpdateJump(*Body, bJumpPressed, DeltaSeconds);
    UpdateAutoFlip(*Body, bJumpPressed, DeltaSeconds);
    UpdateDoubleJumpOrFlip(*Body, bJumpPressed, ForwardSpeed, DeltaSeconds);
    if (!(bBike && bOnGround) && StepControls.Throttle != 0.0 && ((WheelContacts > 0 && WheelContacts < 4) || bWorldContact)) UpdateAutoRoll(*Body);
    bWorldContact = false;
    ApplySuspensionAndFriction(*Body, DeltaSeconds);
    UpdateBoost(*Body, DeltaSeconds);
}

void APaddleCar::EnforceReferenceInertia(PaddlePhysics::FBody& Body)
{
    // The reference takes the hitbox's own inertia about the centre of mass, with no shift for the offset (Bullet's
    // compound shape uses its bounding box). Chaos adds the shift, which also tilts the principal axes, so the box
    // values are set here, in the body's own axes.
    const FVector Half = BodyExtent();
    const double Scale = PaddlePhysics::CarMassKg / 3.0;
    const Chaos::TVec3<Chaos::FRealSingle> Inertia(
        Scale * (Half.Y * Half.Y + Half.Z * Half.Z), Scale * (Half.X * Half.X + Half.Z * Half.Z), Scale * (Half.X * Half.X + Half.Y * Half.Y));
    if (FVector(Body.I()).Equals(FVector(Inertia), 1.0) && FQuat(Body.RotationOfMass()).Equals(FQuat::Identity, 1e-6)) return;
    Body.SetI(Inertia);
    Body.SetInvI(Chaos::TVec3<Chaos::FRealSingle>(1.0f / Inertia.X, 1.0f / Inertia.Y, 1.0f / Inertia.Z));
    Body.SetRotationOfMass(Chaos::FRotation3::Identity);
}

void APaddleCar::CastWheels(PaddlePhysics::FBody& Body, const FPaddleCourtQuery& Court,
    TArrayView<const PaddlePhysics::FBody* const> Dynamic, double DeltaSeconds)
{
    const FQuat Rotation = WheelFrame(FQuat(Body.R()));
    const FVector Center = PaddlePhysics::MassCenter(Body);
    const FVector Up = Rotation.GetUpVector();
    const FVector Right = Rotation.GetRightVector();
    WheelContacts = 0;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FWheelSpec& Spec = WheelSpecs[Index];
        FWheelState& Wheel = Wheels[Index];
        const FVector HardPoint = Center + Rotation.RotateVector(ProbeConnection(Index));
        const double RayLength = Spec.RestLength + SuspensionTravel + Spec.Radius - SuspensionSubtraction;
        const FVector End = HardPoint - Up * RayLength;
        FPaddleCourtQuery::FHit Hit;
        bool bHit = Court.Raycast(HardPoint, End, Hit);
        const PaddlePhysics::FBody* Ground = nullptr;
        for (const PaddlePhysics::FBody* Other : Dynamic)
        {
            FPaddleCourtQuery::FHit OtherHit;
            if (FPaddleCourtQuery::RaycastBody(*Other, HardPoint, End, OtherHit) && (!bHit || OtherHit.Distance < Hit.Distance))
            {
                Hit = OtherHit;
                bHit = true;
                Ground = Other;
            }
        }
        Wheel.bContact = bHit;
        Wheel.bWorld = bHit && !Ground;
        Wheel.Ground = Ground;
        Wheel.Pushback = 0.0;
        if (!bHit)
        {
            Wheel.Point = End;
            Wheel.Normal = Up;
            Wheel.Length = Spec.RestLength + SuspensionTravel;
            Wheel.RelativeSpeed = 0.0;
            Wheel.InvContactDot = 1.0;
            continue;
        }
        ++WheelContacts;
        Wheel.Point = Hit.Point;
        Wheel.Normal = Hit.Normal;
        const double Trace = (HardPoint - Hit.Point).Dot(Up);
        Wheel.Length = FMath::Clamp(Trace - Spec.Radius, Spec.RestLength - SuspensionTravel, Spec.RestLength + SuspensionTravel);
        const double Denominator = Hit.Normal.Dot(Up);
        const FVector Offset = Hit.Point - Center;
        const double Approach = Hit.Normal.Dot(PaddlePhysics::PointVelocity(Body, Offset));
        if (Denominator > 0.1)
        {
            Wheel.RelativeSpeed = Approach / Denominator;
            Wheel.InvContactDot = 1.0 / Denominator;
        }
        else
        {
            Wheel.RelativeSpeed = 0.0;
            Wheel.InvContactDot = 10.0;
        }
        // A wheel pressed into the court beyond its travel pushes back like a contact (Bullet's resolveSingleCollision).
        const double Threshold = Spec.RestLength + Spec.Radius - SuspensionSubtraction;
        if (Wheel.bWorld && Trace < Threshold)
        {
            const double Correction = ContactErp * (Threshold - Trace) / DeltaSeconds - Approach;
            const double Impulse = FMath::Max(0.0, Correction / PaddlePhysics::InverseMassAlong(Body, Offset, Hit.Normal));
            Wheel.Pushback = Impulse / 4.0;
        }
    }

    // Friction impulses with the wheel settings of the previous step, as the reference computes them before its
    // wheel update.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FWheelState& Wheel = Wheels[Index];
        Wheel.Impulse = FVector::ZeroVector;
        if (!Wheel.bContact) continue;
        FVector Axle = FQuat(Up, Wheel.SteerAngle).RotateVector(Right);
        Axle = (Axle - Wheel.Normal * Axle.Dot(Wheel.Normal)).GetSafeNormal();
        const FVector Forward = FVector::CrossProduct(Wheel.Normal, Axle).GetSafeNormal();
        const FVector Offset = Wheel.Point - Center;
        FVector PointVelocity = PaddlePhysics::PointVelocity(Body, Offset);
        if (bBike)
        {
            // The virtual contact patches stay on the ground as the chassis banks.
            const FVector Axis = Rotation.GetForwardVector();
            PointVelocity -= FVector::CrossProduct(Axis * FVector(Body.W()).Dot(Axis), Offset);
        }
        FVector GroundVelocity = FVector::ZeroVector;
        double InverseMass = PaddlePhysics::InverseMassAlong(Body, Offset, Axle);
        if (Wheel.Ground)
        {
            const FVector GroundOffset = Wheel.Point - PaddlePhysics::MassCenter(*Wheel.Ground);
            GroundVelocity = PaddlePhysics::PointVelocity(*Wheel.Ground, GroundOffset);
            InverseMass += PaddlePhysics::InverseMassAlong(*Wheel.Ground, GroundOffset, Axle);
        }
        const double SideImpulse = -0.2 * Axle.Dot(PointVelocity - GroundVelocity) / InverseMass;
        double Rolling = 0.0;
        if (Wheel.EngineForce != 0.0)
        {
            Rolling = -Wheel.EngineForce / FrictionScale;
        }
        else if (Wheel.Brake != 0.0)
        {
            // The reference reads the ground's velocity at the car's offset here.
            const FVector Under = Wheel.Ground ? PaddlePhysics::PointVelocity(*Wheel.Ground, Offset) : FVector::ZeroVector;
            Rolling = FMath::Clamp(-(PointVelocity - Under).Dot(Forward) * RollingFrictionScale, -Wheel.Brake, Wheel.Brake);
        }
        Wheel.Impulse = (Forward * (Rolling * Wheel.LongFriction) + Axle * (SideImpulse * Wheel.LatFriction)) * FrictionScale;
    }
}

void APaddleCar::UpdateWheels(PaddlePhysics::FBody& Body, double ForwardSpeed, double DeltaSeconds)
{
    const double Speed = FMath::Abs(ForwardSpeed);
    // The wheels were cast with last step's steering; their friction this step uses those directions.
    const double CastSteer = Wheels[0].SteerAngle;
    const bool bPowerslide = !bBike && StepControls.bPowerslide;
    Handbrake = FMath::Clamp(Handbrake + (bPowerslide ? PowerslideRise : -PowerslideFall) * DeltaSeconds, 0.0, 1.0);

    double RealThrottle = StepControls.Throttle;
    double RealBrake = 0.0;
    if (StepControls.bBoost && BoostCharge > 0.0) RealThrottle = 1.0;
    double DriveScale = PaddlePhysics::Curve(DriveTorqueCurve, Speed);
    double EngineThrottle = RealThrottle;
    if (!bPowerslide)
    {
        if (FMath::Abs(RealThrottle) >= ThrottleDeadZone)
        {
            if (Speed > StoppingSpeed && Sign(RealThrottle) != Sign(ForwardSpeed))
            {
                // Driving against the motion brakes fully, without throttle.
                RealBrake = 1.0;
                if (Speed > BrakingNoThrottleSpeed) EngineThrottle = 0.0;
            }
        }
        else
        {
            // Coasting brakes lightly, and fully when nearly stopped.
            EngineThrottle = 0.0;
            RealBrake = Speed < StoppingSpeed ? 1.0 : CoastingBrake;
        }
    }
    if (bBike && bBikeAcceleration && bOnGround && EngineThrottle > 0) DriveScale *= 1.10;
    if (WheelContacts < 3) DriveScale /= 4.0;
    Pedal = EngineThrottle;
    for (FWheelState& Wheel : Wheels)
    {
        Wheel.EngineForce = EngineThrottle * ThrottleForce * DriveScale;
        Wheel.Brake = RealBrake * BrakeForce;
    }

    double Steer = PaddlePhysics::Curve(SteerAngleCurve, Speed);
    if (Handbrake > 0.0) Steer += (PaddlePhysics::Curve(SlideSteerAngleCurve, Speed) - Steer) * Handbrake;
    Steer *= bBike ? BikeTurn : StepControls.Steering;
    Wheels[0].SteerAngle = Wheels[1].SteerAngle = Steer;

    const FQuat Rotation = WheelFrame(FQuat(Body.R()));
    const FVector Center = PaddlePhysics::MassCenter(Body);
    const FVector Up = Rotation.GetUpVector();
    bool bWorldWheels = false;
    FVector NormalSum = FVector::ZeroVector;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FWheelState& Wheel = Wheels[Index];
        bWorldWheels |= Wheel.bWorld;
        if (!Wheel.bContact) continue;
        NormalSum += Wheel.Normal;
        // The reference feeds its friction curves with the share of the hard point's slip that runs sideways,
        // along the wheel's axle (its wheel basis column 1 is the axle: the vehicle's right axis is index 1),
        // as cast this step, before the new steering angle.
        const FVector Axle = FQuat(Up, Index < 2 ? CastSteer : 0.0).RotateVector(Rotation.GetRightVector());
        const FVector Rolling = FVector::CrossProduct(Axle, Wheel.Normal);
        const FVector HardPoint = Center + Rotation.RotateVector(ProbeConnection(Index));
        const FVector Slip = PaddlePhysics::PointVelocity(Body, HardPoint - Center);
        const double Sideways = FMath::Abs(Slip.Dot(Axle));
        const double Input = Sideways > 5.0 ? Sideways / (FMath::Abs(Slip.Dot(Rolling)) + Sideways) : 0.0;
        double Lat = PaddlePhysics::Curve(LatFrictionCurve, Input);
        double Long = 1.0;
        if (Handbrake > 0.0)
        {
            Lat *= (HandbrakeLatFriction - 1.0) * Handbrake + 1.0;
            Long *= (PaddlePhysics::Curve(HandbrakeLongFrictionCurve, Input) - 1.0) * Handbrake + 1.0;
        }
        if (RealThrottle == 0.0)
        {
            const double NonSticky = PaddlePhysics::Curve(NonStickyFrictionCurve, Wheel.Normal.Z);
            Lat *= NonSticky;
            Long *= NonSticky;
        }
        Wheel.LatFriction = Lat;
        Wheel.LongFriction = Long;
    }

    // Stick to the surface under the wheels: half of gravity, more on a steep surface while driving.
    if (bWorldWheels)
    {
        const FVector Upwards = NormalSum.IsNearlyZero() ? Up : NormalSum.GetSafeNormal();
        const bool bFullStick = RealThrottle != 0.0 || Speed > StoppingSpeed;
        const double Scale = 0.5 + (bFullStick ? 1.0 - FMath::Abs(Upwards.Z) : 0.0);
        PaddlePhysics::AddAcceleration(Body, Upwards * (Scale * PaddlePhysics::GravityZ));
    }
}

void APaddleCar::UpdateAirTorque(PaddlePhysics::FBody& Body, bool bAirControl)
{
    const FQuat Rotation(Body.R());
    const FVector Forward = Rotation.GetForwardVector();
    const FVector PitchAxis = -Rotation.GetRightVector();
    const FVector YawAxis = Rotation.GetUpVector();
    const FVector RollAxis = -Forward;
    const double Pitch = StepControls.Pitch;
    const double Yaw = StepControls.bFreeRoll ? 0.0 : StepControls.Steering;
    const double Roll = StepControls.Roll;

    bool bControl = false;
    if (bFlipping) bFlipping = bHasFlipped && FlipTime < FlipTorqueTime;
    if (bFlipping)
    {
        FVector Torque = FlipTorque;
        if (!Torque.IsZero())
        {
            // Holding the stick against the dodge's pitch cancels that part of it and gives back air control.
            double PitchScale = 1.0;
            if (Torque.Y != 0.0 && Pitch != 0.0 && Sign(Torque.Y) == Sign(Pitch))
            {
                PitchScale = 1.0 - FMath::Min(FMath::Abs(Pitch), 1.0);
                bControl = true;
            }
            Torque.Y *= PitchScale;
            if (Torque.IsNearlyZero()) bCancelSweep = true;
            PaddlePhysics::AddAngularAcceleration(Body,
                Rotation.RotateVector(FVector(Torque.X * FlipTorqueRoll, Torque.Y * FlipTorquePitch, 0.0)));
        }
        else
        {
            // A stall: no dodge torque, air control stays.
            bControl = true;
        }
    }
    else
    {
        bControl = true;
    }
    bControl = bControl && !bAutoFlipping && bAirControl;
    if (bControl)
    {
        double PitchScale = 1.0;
        FVector Torque = FVector::ZeroVector;
        if (Pitch != 0.0 || Yaw != 0.0 || Roll != 0.0)
        {
            if (bFlipping || (bHasFlipped && FlipTime < FlipTorqueTime + FlipPitchLockExtra)) PitchScale = 0.0;
            Torque = PitchAxis * (Pitch * PitchScale * AirTorquePitch) + YawAxis * (Yaw * AirTorqueYaw)
                + RollAxis * (Roll * AirTorqueRoll);
        }
        const FVector Spin = Body.W();
        const FVector Damping = YawAxis * (YawAxis.Dot(Spin) * AirDampYaw * (1.0 - FMath::Abs(Yaw)))
            + PitchAxis * (PitchAxis.Dot(Spin) * AirDampPitch * (1.0 - FMath::Abs(Pitch * PitchScale)))
            + RollAxis * (RollAxis.Dot(Spin) * AirDampRoll);
        PaddlePhysics::AddAngularAcceleration(Body, (Torque - Damping) * TorqueScale);
    }
    if (StepControls.Throttle != 0.0)
    {
        PaddlePhysics::AddAcceleration(Body, Forward * (StepControls.Throttle * AirThrottleAcceleration));
    }
}

void APaddleCar::UpdateJump(PaddlePhysics::FBody& Body, bool bJumpPressed, double DeltaSeconds)
{
    const FVector Up = FQuat(Body.R()).GetUpVector();
    if (bOnGround && !bJumping && !(bHasJumped && JumpTime < JumpMinTime + JumpResetPad))
    {
        // Wait a moment after a short jump, so the jump isn't renewed before the wheels have left.
        bHasJumped = false;
        JumpTime = 0.0;
    }
    if (bJumping)
    {
        bJumping = JumpTime < JumpMinTime || (StepControls.bJumpHeld && JumpTime < JumpMaxTime);
    }
    else if (bOnGround && bJumpPressed)
    {
        bJumping = true;
        JumpTime = 0.0;
        PaddlePhysics::AddVelocity(Body, Up * JumpImpulse);
        QueueSurfaceWave(FQuat(Body.R()), 1., EPressure::Takeoff);
        if (!bBot) CourtAudio->Inputs->Jump.Store(1.0f);
    }
    if (bJumping)
    {
        bHasJumped = true;
        PaddlePhysics::AddAcceleration(Body, Up * (JumpAcceleration * (JumpTime < JumpMinTime ? JumpMinScale : 1.0)));
    }
    if (bJumping || bHasJumped) JumpTime += DeltaSeconds;
}

void APaddleCar::UpdateAutoFlip(PaddlePhysics::FBody& Body, bool bJumpPressed, double DeltaSeconds)
{
    const FQuat Rotation(Body.R());
    if (bJumpPressed && bWorldContact && WorldContactNormal.Z > AutoFlipNormalZ)
    {
        // Upside down on a floor: a jump flips the car back over (the reference's auto-flip).
        const double RollAngle = FMath::Atan2(-Rotation.GetRightVector().Z, Rotation.GetUpVector().Z);
        if (FMath::Abs(RollAngle) > AutoFlipRoll)
        {
            AutoFlipTimer = AutoFlipTime * FMath::Abs(RollAngle) / UE_DOUBLE_PI;
            AutoFlipScale = RollAngle > 0.0 ? 1.0 : -1.0;
            bAutoFlipping = true;
            PaddlePhysics::AddVelocity(Body, -Rotation.GetUpVector() * AutoFlipImpulse);
        }
    }
    if (!bAutoFlipping) return;
    if (AutoFlipTimer <= 0.0)
    {
        bAutoFlipping = false;
        AutoFlipTimer = 0.0;
        return;
    }
    PaddlePhysics::AddAngularVelocity(Body, Rotation.GetForwardVector() * (AutoFlipTorque * AutoFlipScale * DeltaSeconds));
    AutoFlipTimer -= DeltaSeconds;
}

void APaddleCar::UpdateDoubleJumpOrFlip(PaddlePhysics::FBody& Body, bool bJumpPressed, double ForwardSpeed, double DeltaSeconds)
{
    const FQuat Rotation(Body.R());
    if (bOnGround)
    {
        bHasDoubleJumped = bHasFlipped = false;
        AirTime = AirTimeSinceJump = FlipTime = 0.0;
    }
    else
    {
        AirTime += DeltaSeconds;
        AirTimeSinceJump = bHasJumped && !bJumping ? AirTimeSinceJump + DeltaSeconds : 0.0;
        if (bJumpPressed && AirTimeSinceJump < DoubleJumpMaxDelay && !bHasDoubleJumped && !bHasFlipped && !bAutoFlipping)
        {
            const FVector Axes = StepControls.JumpAxes ? PaddleJumpInput::Unpack(StepControls.JumpAxes)
                : FVector(StepControls.Pitch, StepControls.bFreeRoll ? 0.0 : StepControls.Steering, StepControls.Roll);
            const double Pitch = Axes.X;
            const double Yaw = Axes.Y;
            const double Roll = Axes.Z;
            const FVector Up = Rotation.GetUpVector();
            if (FMath::Abs(Pitch) + FMath::Abs(Yaw) + FMath::Abs(Roll) >= DodgeDeadZone)
            {
                bCancelSweep = false;
                FlipTime = 0.0;
                bHasFlipped = bFlipping = true;
                if (!bBot) CourtAudio->Inputs->Dodge.Store(Yaw + Roll < 0 ? -1.f : 1.f);
                const double Ratio = FMath::Abs(ForwardSpeed) / PaddlePhysics::MaxSpeed;
                FVector2D Direction(-Pitch, Yaw + Roll);
                Direction = FMath::Abs(Yaw + Roll) < 0.1 && FMath::Abs(Pitch) < 0.1 ? FVector2D::ZeroVector : Direction.GetSafeNormal();
                FlipTorque = FVector(-Direction.Y, Direction.X, 0.0);
                if (FMath::Abs(Direction.X) < 0.1) Direction.X = 0.0;
                if (FMath::Abs(Direction.Y) < 0.1) Direction.Y = 0.0;
                if (Direction.IsZero())
                    PendingWaves.Add({EPressure::Stall, FTransform(Rotation, PaddlePhysics::MassCenter(Body)), 1.});
                else
                {
                    const bool bBackwards = FMath::Abs(ForwardSpeed) < 100.0
                        ? Direction.X < 0.0 : (Direction.X >= 0.0) != (ForwardSpeed >= 0.0);
                    FVector2D Kick = Direction * FlipInitialSpeed;
                    Kick.X *= ((bBackwards ? FlipBackwardMaxScale : FlipForwardMaxScale) - 1.0) * Ratio + 1.0;
                    Kick.Y *= (FlipSideMaxScale - 1.0) * Ratio + 1.0;
                    if (bBackwards) Kick.X *= FlipBackwardScale;
                    const FVector Heading = FVector(Rotation.GetForwardVector().X, Rotation.GetForwardVector().Y, 0.0).GetSafeNormal();
                    const FVector Side(-Heading.Y, Heading.X, 0.0);
                    PaddlePhysics::AddVelocity(Body, Heading * Kick.X + Side * Kick.Y);
                }
            }
            else
            {
                PaddlePhysics::AddVelocity(Body, Up * JumpImpulse);
                PendingWaves.Add({EPressure::AirJump, FTransform(Rotation, PaddlePhysics::MassCenter(Body)), 1.});
                bHasDoubleJumped = true;
                if (!bBot) CourtAudio->Inputs->Jump.Store(.7f);
            }
        }
    }
    if (bFlipping)
    {
        FlipTime += DeltaSeconds;
        const FVector Velocity = Body.V();
        if (FlipTime <= FlipTorqueTime && FlipTime >= FlipZDampStart && (Velocity.Z < 0.0 || FlipTime < FlipZDampEnd))
        {
            Body.SetV(FVector(Velocity.X, Velocity.Y, Velocity.Z * (1.0 - FlipZDamp)));
        }
    }
    else if (bHasFlipped)
    {
        // Keep counting for the pitch lock after the dodge.
        FlipTime += DeltaSeconds;
    }
}

void APaddleCar::UpdateAutoRoll(PaddlePhysics::FBody& Body)
{
    const FQuat Rotation(Body.R());
    const FVector Forward = Rotation.GetForwardVector();
    const FVector Right = Rotation.GetRightVector();
    FVector GroundUp = WorldContactNormal;
    if (WheelContacts > 0)
    {
        FVector Sum = FVector::ZeroVector;
        for (const FWheelState& Wheel : Wheels) if (Wheel.bContact) Sum += Wheel.Normal;
        GroundUp = Sum.GetSafeNormal(UE_SMALL_NUMBER, Rotation.GetUpVector());
    }
    const FVector GroundDown = -GroundUp;
    const FVector CrossRight = FVector::CrossProduct(GroundUp, Forward);
    const FVector CrossForward = FVector::CrossProduct(GroundDown, CrossRight);
    const double RightFactor = 1.0 - FMath::Clamp(Right.Dot(CrossRight), 0.0, 1.0);
    const double ForwardFactor = 1.0 - FMath::Clamp(Forward.Dot(CrossForward), 0.0, 1.0);
    const FVector TorqueRight = Forward * ((Right.Dot(GroundUp) >= 0.0 ? -1.0 : 1.0) * RightFactor);
    const FVector TorqueForward = Right * ((Forward.Dot(GroundUp) >= 0.0 ? 1.0 : -1.0) * ForwardFactor);
    PaddlePhysics::AddAcceleration(Body, GroundDown * AutoRollForce);
    PaddlePhysics::AddAngularAcceleration(Body, (TorqueForward + TorqueRight) * AutoRollTorque);
}

void APaddleCar::ApplySuspensionAndFriction(PaddlePhysics::FBody& Body, double DeltaSeconds)
{
    const FVector Center = PaddlePhysics::MassCenter(Body);
    double Forces[4] = {};
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FWheelState& Wheel = Wheels[Index];
        if (!Wheel.bContact) continue;
        const FWheelSpec& Spec = WheelSpecs[Index];
        const double Spring = (Spec.RestLength - Wheel.Length) * SuspensionStiffness * Wheel.InvContactDot;
        const double Damping = Wheel.RelativeSpeed < 0.0 ? DampingCompression : DampingRelaxation;
        // The wheels only ever push.
        Forces[Index] = FMath::Max(0.0, (Spring - Damping * Wheel.RelativeSpeed) * Spec.ForceScale);
    }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        if (Forces[Index] == 0.0) continue;
        const FWheelState& Wheel = Wheels[Index];
        PaddlePhysics::AddImpulseAt(Body, Wheel.Normal * (Forces[Index] * DeltaSeconds + Wheel.Pushback), Wheel.Point - Center);
    }
    // Tire friction acts at the contact point moved level with the centre of mass, so it doesn't tip the car.
    const FVector Up = WheelFrame(FQuat(Body.R())).GetUpVector();
    for (const FWheelState& Wheel : Wheels)
    {
        if (Wheel.Impulse.IsZero()) continue;
        const FVector Offset = Wheel.Point - Center;
        PaddlePhysics::AddImpulseAt(Body, Wheel.Impulse * DeltaSeconds, Offset - Up * Up.Dot(Offset));
    }
}

void APaddleCar::UpdateBoost(PaddlePhysics::FBody& Body, double DeltaSeconds)
{
    if (BoostCharge > 0.0)
    {
        // Once started, a boost lasts at least 0.1 s while fuel remains.
        if (bBoostActive) bBoostActive = StepControls.bBoost || BoostingTime < BoostMinTime;
        else bBoostActive = StepControls.bBoost;
    }
    else
    {
        bBoostActive = false;
    }
    BoostingTime = bBoostActive ? BoostingTime + DeltaSeconds : 0.0;
    bBoosting = bBoostActive;
    if (bBoostActive)
    {
        if (!bUnlimitedBoost) BoostCharge = FMath::Max(0.0, BoostCharge - BoostPerSecond * DeltaSeconds);
        PaddlePhysics::AddAcceleration(Body,
            FQuat(Body.R()).GetForwardVector() * (bOnGround ? BoostGroundAcceleration : BoostAirAcceleration));
        Pedal = 1.0;
    }
    BoostCharge = FMath::Min(BoostCharge, MaxBoost);
}

void APaddleCar::SetScriptedControls(const FPaddleControls& Scripted)
{
    bScriptDriven = true;
    StepControls = Scripted;
    StepControls.JumpPresses = JumpPressesUsed + (Scripted.bJumpHeld && !bScriptJumpHeld ? 1 : 0);
    bScriptJumpHeld = Scripted.bJumpHeld;
}

void APaddleCar::EndScript()
{
    bScriptDriven = false;
    bScriptJumpHeld = false;
    StepControls = {};
    JumpPressesUsed = bBot ? 0 : Controls.JumpPresses;
}

FPaddleCarSnapshot APaddleCar::Snapshot() const
{
    FPaddleCarSnapshot Shot;
    Shot.bOut = IsOut();
    if (const PaddlePhysics::FBody* Body = GetStepBody())
    {
        Shot.Position = PaddlePhysics::MassCenter(*Body);
        Shot.Rotation = FQuat(Body->R());
        Shot.Velocity = Body->V();
        Shot.Spin = Body->W();
    }
    Shot.WheelContacts = WheelContacts;
    for (int32 Index = 0; Index < 4; ++Index) Shot.bWheelContact[Index] = Wheels[Index].bContact;
    Shot.bOnGround = bOnGround;
    Shot.bJumping = bJumping;
    Shot.bHasJumped = bHasJumped;
    Shot.bHasDoubleJumped = bHasDoubleJumped;
    Shot.bHasFlipped = bHasFlipped;
    Shot.ResetNotice = ResetNotice();
    Shot.bFlipAvailable = HasFlipOrJump();
    Shot.bFlipping = bFlipping;
    Shot.bAutoFlipping = bAutoFlipping;
    Shot.bSupersonic = bSupersonic;
    Shot.bBoosting = bBoostActive;
    Shot.Boost = BoostCharge;
    Shot.Handbrake = Handbrake;
    Shot.AirTimeSinceJump = AirTimeSinceJump;
    return Shot;
}

void APaddleCar::FinishStep(double DeltaSeconds)
{
    PaddlePhysics::FBody* Body = GetStepBody();
    if (BumpCooldown > 0.0) BumpCooldown = FMath::Max(0.0, BumpCooldown - DeltaSeconds);
    if (!Body || IsOut())
    {
        VelocityCache = FVector::ZeroVector;
        return;
    }
    // Supersonic from the solved speed, then the queued bumps and the limits (the reference's post-tick order).
    const double Speed = FVector(Body->V()).Size();
    bSupersonic = bSupersonic && SupersonicTime < PaddlePhysics::SupersonicMaintainSeconds
        ? Speed >= PaddlePhysics::SupersonicMaintain : Speed >= PaddlePhysics::Supersonic;
    SupersonicTime = bSupersonic ? SupersonicTime + DeltaSeconds : 0.0;
    FVector Velocity = FVector(Body->V()) + VelocityCache;
    VelocityCache = FVector::ZeroVector;
    Body->SetV(Velocity.GetClampedToMaxSize(PaddlePhysics::MaxSpeed));
    Body->SetW(FVector(Body->W()).GetClampedToMaxSize(PaddlePhysics::CarMaxSpin));
}

void APaddleCar::DriveBot(const PaddlePhysics::FBody& Body, const FTransform& Pose, const APaddleBall& Ball,
    const FPaddleCourtQuery& Court, bool bKickoff, double DeltaSeconds)
{
    FPaddleBotView View;
    View.Position = Pose.GetLocation();
    View.Velocity = Body.V();
    View.Forward = Pose.GetUnitAxis(EAxis::X);
    View.Right = Pose.GetUnitAxis(EAxis::Y);
    View.Up = Pose.GetUnitAxis(EAxis::Z);
    View.bDriving = bOnGround;
    View.Level = BotLevel;
    View.Profile = BotProfile.GetPtrOrNull();
    View.bCover = bCoverTeammate;
    View.Boost = BoostCharge;
    View.Map = Court.GetMap();
    View.Obstacles = Court.GetBotObstacles();
    if (const PaddlePhysics::FBody* BallBody = Ball.GetStepBody())
    {
        View.BallCenter = BallBody->X();
        View.BallVelocity = BallBody->V();
    }
    View.LastCarHit = Ball.GetLastCarHitStep();
    if (bMintBot)
    {
        // The bot plans for the copper side. Show it the court turned half round about the centre spot; its
        // controls act relative to the car, so they need no change.
        for (FVector* Vector : {&View.Position, &View.Velocity, &View.Forward, &View.Right, &View.Up,
            &View.BallCenter, &View.BallVelocity})
        {
            Vector->X = -Vector->X;
            Vector->Y = -Vector->Y;
        }
    }
    Driver.Drive(View, bKickoff, DeltaSeconds);
    StepControls.Throttle = Driver.Throttle;
    StepControls.Steering = Driver.Steering;
    StepControls.Pitch = Driver.Pitch;
    StepControls.Roll = Driver.Roll;
    StepControls.bFreeRoll = false;
    StepControls.bPowerslide = Driver.bSlide;
    StepControls.bBoost = Driver.bBoost;
    if (Driver.bJump && !bBotJumpHeld) ++StepControls.JumpPresses;
    bBotJumpHeld = Driver.bJump;
    StepControls.bJumpHeld = Driver.bJump;
}

PaddlePhysics::FBody* APaddleCar::GetStepBody() const
{
    // Until a reset has reached the body, it still shows the old spot, so leave the car out of the step.
    return !(Shift && Shift->Kinematic()) && Pending.IsReady() ? PaddlePhysics::StepBody(Chassis->BodyInstance) : nullptr;
}

Chaos::FGeometryParticleHandle* APaddleCar::GetStepHandle() const
{
    return !(Shift && Shift->Kinematic()) && Pending.IsReady() ? PaddlePhysics::StepHandle(Chassis->BodyInstance) : nullptr;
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
    if (Shift && FormStep) return Shift->DistanceToBody(Pose, Point, OutNormal);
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

FTransform APaddleCar::AdjustPlacement(const FTransform& Start) const
{
    // Match spots use the stock chassis origin. Preserve the intended centre of mass.
    FTransform Result = Start;
    if (bBike) Result.AddToTranslation(Start.GetUnitAxis(EAxis::Z) * (BikeRideHeight - RideHeight));
    return Result;
}

void APaddleCar::ResetTo(const FTransform& Placement)
{
    const FTransform Start = AdjustPlacement(Placement);
    if (Shift) Shift->Reset();
    if (IsOut() || bShowPending) SetActorHiddenInGame(false);
    bOut = false;
    RespawnSteps = 0;
    bShowPending = false;
    bRemovePending = false;
    SetActorLocationAndRotation(Start.GetLocation(), Start.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
    Pending.Teleport(Start.GetLocation(), GetWorld()->GetTimeSeconds());
    ResetDrivingState();
    ResetPresentation();
}

void APaddleCar::ResetDrivingState()
{
    FormStep = 0;
    Walker = {};
    ResetNoticeSteps = 0;
    Driver = {};
    BoostCharge = bUnlimitedBoost ? MaxBoost : StartingBoost;
    if (bBot)
    {
        // The bot presses its own buttons inside the step, so its count starts over with the car.
        StepControls = {};
        JumpPressesUsed = 0;
        bBotJumpHeld = false;
    }
    else
    {
        JumpPressesUsed = Controls.JumpPresses;
    }
    bBoosting = false;
    Pedal = 0.0;
    PendingWaves.Reset();
    bCancelSweep = false;
    for (FWheelState& Wheel : Wheels) Wheel = {};
    WheelContacts = 0;
    bOnGround = false;
    Handbrake = 0.0;
    BikeLean = BikeTurn = 0.0;
    SupportNormal = FVector::UpVector;
    bJumping = bHasJumped = bHasDoubleJumped = bHasFlipped = bFlipping = false;
    JumpTime = FlipTime = AirTime = AirTimeSinceJump = 0.0;
    FlipTorque = FVector::ZeroVector;
    bAutoFlipping = false;
    AutoFlipTimer = AutoFlipScale = 0.0;
    bWorldContact = false;
    WorldContactNormal = FVector::UpVector;
    bBoostActive = false;
    BoostingTime = 0.0;
    bSupersonic = false;
    SupersonicTime = 0.0;
    VelocityCache = FVector::ZeroVector;
    BumpedCar = nullptr;
    BumpCooldown = 0.0;
    bScriptJumpHeld = false;
}

void APaddleCar::ResetPresentation()
{
    WheelAngle = SteerAngle = 0.0;
    SupersonicPull = PullbackCm = SpeedRatio = ShakeStrength = 0.;
    PreviousVelocity = FVector::ZeroVector;
    Swivel = FVector2D::ZeroVector;
    bDemoView = false;
    ClearSpeedTrails();
    bCameraInitialized = false;
    Chase = {};
    bRearInitialized = false;
    ResetGlide();
    if (BoostFX) BoostFX->Reset();
    BoostVisualStrength = 0.0;
    EmberDelay = 0.0;
    for (FBoostEmber& Ember : Embers)
    {
        Ember.Life = 0.0;
    }
    ClearAirPressure();
    UpdateBoostVisuals(0.0f, false);
}

bool APaddleCar::StepRespawnWait()
{
    if (!bOut) return false;
    if (RespawnSteps > 0) --RespawnSteps;
    return RespawnSteps == 0;
}

void APaddleCar::PlaceInStep(const FTransform& Placement)
{
    const FTransform Start = AdjustPlacement(Placement);
    PaddlePhysics::FBody* Body = PaddlePhysics::StepBody(Chassis->BodyInstance);
    if (!Body) return;
    // Keep a valid view origin while the car is hidden.
    if (!bOut && !bShowPending) WreckPose = PaddlePhysics::Pose(*Body);
    Pending = {};
    PaddlePhysics::Teleport(*Body, Start);
    bOut = false;
    RespawnSteps = 0;
    ResetDrivingState();
    // Out of sight until the shown car arrives (Tick), then the camera and effects start over there.
    bShowPending = true;
    ShowTarget = Start.GetLocation();
}

FTransform APaddleCar::GetViewPose() const
{
    if (bShowPending) return FTransform(ShowTarget);
    if (bOut && bDemoView) return FTransform(WreckPose.GetRotation(), DemoLocation);
    if (bOut) return WreckPose;
    FTransform Pose = GetActorTransform();
    if (!HasAuthority()) Pose.SetLocation(SkinRoot->GetComponentLocation());
    return Pose;
}

void APaddleCar::ToggleBallCamera()
{
    bBallCamera = !bBallCamera;
    bSwitchPending = true;
    if (bBallCamera) BallCameraHeading = Chase.Orbit.Vector();
}

FVector APaddleCar::ResolveChasePosition(FChaseState& State, const FVector& DesiredPosition, float DeltaTime)
{
    const FVector Origin = GetViewPose().GetLocation();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PaddleChaseCamera), false, this);
    // The box centre is only 19.3 cm above a flat floor when resting on the roof.
    // Keep the probe inside the chassis so contact alone cannot force a shoulder view.
    const FCollisionShape Probe = FCollisionShape::MakeSphere(16.0f);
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
    // A low lip can block the rear sweep on alternate frames as the wheels cross it.
    // Prefer a small vertical correction to a long sideways detour around the obstacle.
    const double ClearDistance = FMath::Min(570.0 * CameraScale, DesiredOffset.Size());
    if (Offset.Size() < ClearDistance && State.Bank == 0. && DesiredOffset.Z > 0.)
    {
        for (double Lift : {40., 80., 120.})
        {
            const FVector Higher = DesiredOffset + FVector(0,0,Lift);
            if (GetWorld()->SweepTestByChannel(Origin, Origin+Higher, FQuat::Identity, ECC_Camera, Probe, Query)) continue;
            Offset = Higher;
            // Clear the edge immediately. Smooth the return when the car moves away.
            State.Correction.Z = FMath::Max(State.Correction.Z, Lift);
            break;
        }
    }
    const double Distance = Offset.Size();
    const double SideShift = 870.0 * FMath::SmoothStep(0.0, 1.0, (ClearDistance - Distance) / 255.0);
    if (SideShift > 0.0)
    {
        // Keep the same shoulder until there is room behind the car again.
        const FVector Side = State.Orbit.RotateVector(FVector::RightVector);
        if (State.Side == 0.0)
        {
            const double Lateral = FVector::DotProduct(Offset, Side);
            State.Side = FMath::Abs(Lateral) > 15.0 ? FMath::Sign(Lateral) : 1.0;
        }
        Offset = Slide(Offset + Side * (State.Side * SideShift));
    }
    else if (Distance > 610.0 * CameraScale && bOnGround)
    {
        State.Side = 0.0;
    }
    // Ease only the extra displacement needed for obstacles. Filtering the whole offset
    // cuts the corner on every turn, shortening the boom even on an empty field.
    const FVector Correction = Offset - DesiredOffset;
    const bool bCut = DeltaTime <= 0.f;
    State.Correction = bCut ? Correction : FMath::Lerp(State.Correction, Correction, 1. - FMath::Exp(-12. * DeltaTime));
    return Origin + (State.Correction.IsNearlyZero() ? Offset : Slide(DesiredOffset + State.Correction));
}

void APaddleCar::ResetGlide()
{
    GlideAngle = 0.0;
    GlideRate = 0.0;
    GlideSide = FVector::ZeroVector;
    GlideSurface = 0.0;
    RecentGlideSide = FVector::ZeroVector;
    RecentGlideAge = 0.0;
}

// Ball cam orbits sideways around its focus above the car, just far enough that the car doesn't cover the middle of the ball
// and, on a wall or the ceiling, the view doesn't look flat onto the underside, but never so far that the car
// leaves the lower middle of the frame. The side is chosen once, where less movement clears the view, and held
// in world space until the view is clear and the camera is back. The aim stays on the ball, so the horizon
// stays level, and the glide eases with a critically damped spring, so it never jumps.
FVector APaddleCar::GlideBallCamera(const FVector& Offset, const FVector& Pivot, const FVector& BallPosition, double FrameWide, double FrameHigh,
    float DeltaTime)
{
    constexpr double MostGlide = 0.7;           // 40 degrees
    constexpr double FlattestView = 0.9;        // cosine of the steepest allowed view onto the underside
    constexpr double WidestCar = 0.4;           // the car stays within 40% of the half frame from the middle
    constexpr double HighestCar = -0.2;         // and in the lower half
    constexpr double Response = 6.0;            // critically damped, settles in about 0.6 s
    const FTransform ViewPose = GetViewPose();
    const FVector Position = ViewPose.GetLocation();
    const FVector Axis = FVector::CrossProduct(FVector::UpVector, BallCameraHeading).GetSafeNormal();
    if (Axis.IsNearlyZero()) return Offset;

    // Ease the underside rule in and out with wall or ceiling contact, so a takeoff doesn't jump the camera.
    const double Steep = FMath::SmoothStep(0.0, 1.0, CameraGround) * (1.0 - FMath::SmoothStep(0.35, 0.7, CameraUp.Z));
    GlideSurface = FMath::FInterpConstantTo(GlideSurface, Steep, static_cast<double>(DeltaTime), 3.0);
    const FTransform Body(ViewPose.GetRotation(), Position);
    const FVector CameraExtent = BodyExtent() + FVector(5, 3, 3);
    const FBox Hull(-CameraExtent, CameraExtent);
    const double Reach = Offset.Size();
    const auto EyeAt = [&](double Angle, double Side)
    {
        return Pivot + Offset * FMath::Cos(Angle) + Axis * (Side * Reach * FMath::Sin(Angle));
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
    const auto* Player = Cast<APaddlePlayerController>(GetController());
    if (Player && (Player->Replay.Camera(OutResult) || Player->Cinema.Camera(OutResult)))
    {
        bCameraInitialized = false;
        return;
    }
    const FPaddleCameraSettings Defaults;
    const FPaddleCameraSettings& Settings = Player ? static_cast<const FPaddleCameraSettings&>(Player->GetPreferences()) : Defaults;
    UpdateRespawnView(DeltaTime, Settings);
    const double Stiffness = Settings.BallCamStiffness * 0.01;
    // One ground weight for every surface rule, as in retail: it rises at 2/s with wheel contact and falls at 4/s in
    // the air, and a jump counts as air from the press. Retail alone would still drop a 0.12 s wall dash halfway to the
    // air view, which differs far more from our wall view, so in the air the target stays near 1 while the car is within
    // about 15 cm of the surface it left and has left it within 0.15 s. Moving away or flying on drops it. The applied
    // weight eases in and out, so neither a takeoff nor a landing kicks the camera.
    const bool bSurface = bOnGround && !bJumping;
    const FVector Contact = GetViewPose().GetLocation();
    if (bSurface)
    {
        CameraContact = Contact;
        CameraContactUp = GetViewPose().GetUnitAxis(EAxis::Z);
        CameraContactNose = GetViewPose().GetUnitAxis(EAxis::X);
        CameraAirTime = 0.;
    }
    // A view that starts in the air has no surface to stay with.
    else CameraAirTime = bCameraInitialized ? CameraAirTime + DeltaTime : 1.;
    const double Gap = FMath::Abs(FVector::DotProduct(Contact - CameraContact, CameraContactUp));
    const double Stay = bSurface ? 1. : (1. - FMath::SmoothStep(15., 90., Gap)) * (1. - FMath::SmoothStep(0.15, 0.4, CameraAirTime));
    const double PreviousGround = bCameraInitialized ? CameraGround : (bSurface ? 1. : 0.);
    CameraGround = FMath::FInterpConstantTo(PreviousGround, Stay, double(DeltaTime), Stay > PreviousGround ? 2. : 4.);
    const double Ground = FMath::SmoothStep(0., 1., CameraGround);
    const FTransform ViewPose = GetViewPose();
    const FVector Position = ViewPose.GetLocation();
    // A bank changes ball reach, not the camera horizon or wall-follow blend.
    const FVector ActorUp = bBike && bOnGround ? SupportNormal : ViewPose.GetUnitAxis(EAxis::Z);
    const FVector ActorForward = ViewPose.GetUnitAxis(EAxis::X);
    const APaddleBall* Ball = (bBallCamera || IsOut()) ? PaddleLan::LocalBall(GetWorld()) : nullptr;
    const bool bCutChase = !bCameraInitialized || bSwitchPending;
    if (!bCameraInitialized)
    {
        CameraUp = ActorUp;
        CameraNose = ActorForward;
    }
    else if (Ball || bSurface || Chase.Bank == 0.)
    {
        // Filter contact jitter only for the surface view. Keep the last wall axes
        // during takeoff, so an air roll cannot steer the outgoing wall view.
        const double Follow = 1.0 - FMath::Exp(-11.0 * DeltaTime);
        CameraUp = FMath::Lerp(CameraUp, ActorUp, Follow).GetSafeNormal(UE_SMALL_NUMBER, ActorUp);
        CameraNose = FMath::Lerp(CameraNose, ActorForward, Follow).GetSafeNormal(UE_SMALL_NUMBER, ActorForward);
    }
    const FVector Nose = CameraNose;
    const FVector FlatForward = ActorForward.SizeSquared2D() > 0.04 ? ActorForward.GetSafeNormal2D() : FVector::ZeroVector;
    const FVector OrbitDirection = FlatForward.IsNearlyZero() ? Chase.Orbit.Vector() : FlatForward;
    // While the ground weight lasts in the air, it follows the heading at the last contact, so a dodge that tips the nose
    // during a dash cannot swing the view.
    const FVector ContactFlat = CameraContactNose.SizeSquared2D() > 0.04 ? CameraContactNose.GetSafeNormal2D() : FVector::ZeroVector;
    const FVector GroundDirection = bSurface || ContactFlat.IsNearlyZero() ? OrbitDirection : ContactFlat;
    const float SwitchSeconds = 0.042f * (20 - Settings.TransitionSpeed);
    const bool bSwitch = bSwitchPending;
    if (!bCameraInitialized || IsOut())
    {
        CameraSwitchRemaining = 0;
    }
    else if (bSwitchPending)
    {
        CameraSwitchRemaining = SwitchSeconds;
        SwitchOffset = CameraOffset;
        SwitchRotation = CameraView;
        SwitchOrbitYaw = 0.;
    }
    bSwitchPending = false;
    const float Remaining = FMath::Max(0.f, CameraSwitchRemaining - DeltaTime);
    const double Blend = SwitchSeconds > 0.f ? FMath::SmoothStep(0., 1., 1. - Remaining / SwitchSeconds) : 1.;
    const FVector TargetAnchor = Position + FVector(0, 0, 96.0 * CameraScale);
    // Match measured speed cues without changing the saved lens or adding a second boom at supersonic.
    // A reset moves the displayed transform before physics replaces the previous velocity.
    const FVector Velocity = IsOut() || bBot ? FVector::ZeroVector : Pending.bTeleport ? Pending.Velocity : GetVelocity();
    const double Speed = FMath::Min(1., Velocity.Size() / PaddlePhysics::MaxSpeed);
    const double Response = 1. - FMath::Exp(-12. * DeltaTime);
    SpeedRatio = FMath::Lerp(SpeedRatio, Speed, Response);
    SupersonicPull = FMath::FInterpConstantTo(SupersonicPull, !bBot && IsSupersonic() ? 1.0 : 0.0,
        static_cast<double>(DeltaTime), 1.0 / PullbackSeconds);
    // The sliders and framing calculations specify horizontal angles, including at 16:9.
    OutResult.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
    OutResult.FOV = Settings.FieldOfView + 5. * (SpeedRatio + FMath::SmoothStep(0., 1., SupersonicPull));
    const auto BoomDistance = [&](FChaseState& State, const FVector& Heading)
    {
        // Only motion along the boom changes distance. Total speed still drives the FOV.
        const double Travel = FMath::Clamp(FVector::DotProduct(Velocity, Heading) / PaddlePhysics::MaxSpeed, -1., 1.);
        const double Bank = FMath::Lerp(1., FMath::SmoothStep(0.35, 0.9, CameraUp.Z), Ground);
        const double Roof = FMath::SmoothStep(APaddleArena::RoofHeight - 360., APaddleArena::RoofHeight - 60., Position.Z);
        // Ease the whole target so leaving a wall cannot reapply the full stretch in one frame.
        State.TravelRatio = FMath::Lerp(State.TravelRatio, Travel * Bank * (1. - Roof), Response);
        const double Pull = FMath::Max(90. - Settings.Distance, 114.7 * State.TravelRatio * (1. - Stiffness));
        if (&State == &Chase) PullbackCm = Pull;
        return Settings.CameraDistanceCm() + Pull;
    };
    const double Pitch = Settings.CameraAngle + 2. * SpeedRatio * (1. - Stiffness);
    FVector Destination;
    FVector ChaseTarget;
    const auto ChaseView = [&](FChaseState& State, bool bBack, bool bCut)
    {
        const FVector Direction = bBack ? -OrbitDirection : OrbitDirection;
        // Orbit and aim share one heading. In the air the car can turn freely inside
        // the frame: only transverse travel pulls the camera around the car.
        if (bCut || (!bBack && bSurface && CameraSwitchRemaining > 0.f))
        {
            State.Orbit = Direction.Rotation();
        }
        else
        {
            // Blend the ground and air rules by the ground weight.
            // Retail car cam turns at 13.39/s at stiffness 0 and 3.427 times faster at 1: 38 ms at the default 0.40.
            const double Rate = CarCamTurnRate * FMath::Lerp(1., CarCamStiffTurnScale, Stiffness);
            const double Follow = 1. - FMath::Exp(-Rate * DeltaTime);
            const double Turn = FRotator::NormalizeAxis((bBack ? -GroundDirection : GroundDirection).Rotation().Yaw - State.Orbit.Yaw);
            State.Orbit.Yaw = FRotator::NormalizeAxis(State.Orbit.Yaw + Ground * Follow * Turn);
        }
        if (!bCut && !(!bBack && bSurface && CameraSwitchRemaining > 0.f) && Ground < 1.
            && !(ActorUp.Z < -.5 && Position.Z <= BodyExtent().Z + 10.))
        {
            // A car sliding on its roof has no wheel contacts. Keep its heading instead
            // of interpreting that slide as a sideways aerial manoeuvre.
            const FVector Right = State.Orbit.RotateVector(FVector::RightVector);
            // Track the nearest end of the travel axis. While reversing, steering toward
            // forward velocity would amplify even a tiny sideways drift into a half turn.
            const FVector Travel = bBack ? -Velocity : Velocity;
            const double Sign = FVector::DotProduct(State.Orbit.Vector(), Travel) < 0. ? -1. : 1.;
            const double SideTravel = Sign * FVector::DotProduct(Right, Travel) * DeltaTime;
            const double Turn = FMath::Atan2(SideTravel, Settings.CameraDistanceCm());
            State.Orbit.Yaw = FRotator::NormalizeAxis(State.Orbit.Yaw + (1. - Ground) * FMath::RadiansToDegrees(Turn));
        }
        const FVector Forward = State.Orbit.Vector();
        const double Distance = BoomDistance(State, Forward);
        Destination = Position - Forward * Distance + FVector::UpVector * Settings.CameraHeight;
        ChaseTarget = Destination + FRotator(Pitch, State.Orbit.Yaw, 0.).Vector() * (Distance + 300.);
        // The surface view follows the tilt of the surface under the wheels and keeps the last one in the air, independent
        // of air roll. The ground weight fades it out on takeoff. A landing after a full flight takes the new surface at
        // once, while the weight is still zero.
        const double Surface = FMath::SmoothStep(0.0, 1.0, (0.95 - ActorUp.Z) / 0.85);
        if (bCut || (bSurface && PreviousGround == 0.)) State.Surface = bSurface ? Surface : 0.;
        else if (bSurface) State.Surface = FMath::FInterpConstantTo(State.Surface, Surface, double(DeltaTime), 5.);
        State.Bank = State.Surface * Ground;
        if (State.Bank > 0.)
        {
            const FVector WallView = Position - Nose * ((bBack ? -1.0 : 1.0) * Distance * 0.885) + CameraUp * (Settings.CameraHeight + 110.);
            // Turn the boom between the two views instead of cutting the chord, so a partial blend keeps its length.
            const FVector From = Destination - Position, To = WallView - Position;
            const FVector Turned = FMath::Lerp(From.GetSafeNormal(), To.GetSafeNormal(), State.Bank).GetSafeNormal(UE_SMALL_NUMBER, To.GetSafeNormal());
            Destination = Position + Turned * FMath::Lerp(From.Size(), To.Size(), State.Bank);
            ChaseTarget = FMath::Lerp(ChaseTarget, Position + Nose * (bBack ? -330.0 : 330.0) * CameraScale, State.Bank);
        }
    };

    FVector BallPosition;
    FRotator BallView = FRotator::ZeroRotator;
    if (Ball)
    {
        BallPosition = Ball->GetSkinRoot()->GetComponentLocation();
        // The retail rule (Planung/RLFeelResearch.md#retail-ball-cam-reference-18-december-2026). The focus sits at the
        // camera height above the car, without lag, and rises a little with the ball's pitch. Yaw points straight at the
        // ball, with no horizontal dead zone. Pitch holds the Angle setting until the ball is BallCamPitchStart above or
        // below the lens, then follows a growing share of it. The whole rotation eases toward that target, and the camera
        // sits behind the focus along it. A sideways ball runs briefly off centre, and a small bounce leaves the view alone.
        // The ball's direction is measured from last frame's lens. Measured from the focus, the view rose far sooner than
        // the retail telemetry, which stays near Angle until about 30 degrees.
        const bool bCut = !bCameraInitialized || bSwitch || CameraSwitchRemaining > 0.f || FVector::Dist(BallPosition, LastBallPosition) > 1000.;
        LastBallPosition = BallPosition;
        const double Distance = BoomDistance(Chase, BallCameraHeading);
        const FVector Base = Position + FVector(0., 0., Settings.CameraHeight);
        const auto Rule = [&](const FRotator& From, double& Rise)
        {
            const FVector Eye = Base + FVector(0., 0., Rise) - From.Vector() * Distance;
            const FVector ToBall = BallPosition - Eye;
            const FRotator Bearing = ToBall.Rotation();
            Rise = FMath::Abs(Bearing.Pitch) * BallCamFocusRise;
            const double Share = BallCamPitchShare * FMath::Clamp(
                (FMath::Abs(Bearing.Pitch) - BallCamPitchStart) / (BallCamPitchFull - BallCamPitchStart), 0., 1.);
            // Directly above the lens the bearing has no yaw. Hold the current one there.
            const double Yaw = ToBall.Size2D() > 115. ? Bearing.Yaw : From.Yaw;
            return FRotator(FMath::Lerp(Pitch, Bearing.Pitch, Share), Yaw, 0.);
        };
        if (bCut)
        {
            // Start from the car's heading and settle the rule on its own result.
            BallCamRotation = FRotator(Pitch, (bCameraInitialized ? BallCameraHeading : OrbitDirection).Rotation().Yaw, 0.);
            BallCamRise = 0.;
            for (int32 Pass = 0; Pass < 8; ++Pass) BallCamRotation = Rule(BallCamRotation, BallCamRise);
        }
        else
        {
            const FRotator Target = Rule(BallCamRotation, BallCamRise);
            const double Ease = 1. - FMath::Exp(-BallCamEase * DeltaTime);
            BallCamRotation = (BallCamRotation + (Target - BallCamRotation).GetNormalized() * Ease).GetNormalized();
        }
        BallCameraHeading = FRotator(0., BallCamRotation.Yaw, 0.).Vector();
        Chase.Orbit = BallCameraHeading.Rotation();
        // Stop at floor clearance by placing the lens on a flatter pitch. The view keeps its rotation.
        const FVector Focus = Base + FVector(0., 0., BallCamRise);
        BallCamFocus = Focus;
        const double Lowest = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp((Focus.Z - 40.) / Distance, -1., 1.)));
        Destination = Focus - FRotator(FMath::Min(BallCamRotation.Pitch, Lowest), BallCamRotation.Yaw, 0.).Vector() * Distance;
        BallCamTilt = FMath::Asin(FMath::Clamp((Destination.Z - Position.Z) / FMath::Max(1., FVector::Dist(Destination, Position)), -1., 1.));
        BallView = BallCamRotation;
        if (!IsOut())
        {
            int32 Width = 0, Height = 0;
            if (Player) Player->GetViewportSize(Width, Height);
            const double Aspect = Width > 0 && Height > 0 ? double(Height) / Width : 9.0 / 16.0;
            const double HalfVertical = FMath::Atan(FMath::Tan(FMath::DegreesToRadians(OutResult.FOV * 0.5)) * Aspect);
            const FVector Placed = Destination;
            Destination = Focus + GlideBallCamera(Destination - Focus, Focus, BallPosition,
                FMath::Tan(FMath::DegreesToRadians(OutResult.FOV * 0.5)), FMath::Tan(HalfVertical), DeltaTime);
            // A glide moves the lens sideways. Turn the view by the change in bearing, so the ball keeps its place on screen.
            if (!Destination.Equals(Placed, 0.01))
                BallView = (BallView + ((BallPosition - Destination).Rotation() - (BallPosition - Placed).Rotation()).GetNormalized()).GetNormalized();
        }
    }
    else
    {
        ResetGlide();
        ChaseView(Chase, false, bCutChase);
    }

    if (Blend < 1.)
    {
        // Swing around the car instead of cutting through it on a 180 degree switch.
        const FVector End = Destination - Position;
        const FRotator Start = SwitchOffset.Rotation();
        const FRotator Target = End.Rotation();
        // Keep the destination on the same continuous arc across the +/-180 seam.
        SwitchOrbitYaw += FRotator::NormalizeAxis(Target.Yaw - Start.Yaw - SwitchOrbitYaw);
        const FRotator Arc(FMath::Lerp(Start.Pitch, Target.Pitch, Blend), Start.Yaw + SwitchOrbitYaw * Blend, 0.);
        Destination = Position + Arc.Vector() * FMath::Lerp(SwitchOffset.Size(), End.Size(), Blend);
    }
    const bool bCutCollision = bCutChase || CameraSwitchRemaining > 0.f;
    OutResult.Location = Ball ? Destination : ResolveChasePosition(Chase, Destination, bCutCollision ? 0.f : DeltaTime);
    CameraOffset = OutResult.Location - Position;
    BoomLength = Ball ? FVector::Dist(OutResult.Location, BallCamFocus) : CameraOffset.Size();
    OutResult.PostProcessBlendWeight = 1.0f;
    OutResult.PostProcessSettings.bOverride_AutoExposureBias = true;
    OutResult.PostProcessSettings.AutoExposureBias = -0.5f;
    const FRotator DesiredView = Ball ? BallView : (ChaseTarget - OutResult.Location).Rotation();
    if (Blend < 1.)
    {
        if (bSwitch) SwitchViewYaw = SwitchOrbitYaw;
        SwitchViewYaw += FRotator::NormalizeAxis(DesiredView.Yaw - SwitchRotation.Yaw - SwitchViewYaw);
        CameraView = FRotator(FMath::Lerp(SwitchRotation.Pitch, DesiredView.Pitch, Blend),
            FRotator::NormalizeAxis(SwitchRotation.Yaw + SwitchViewYaw * Blend), 0.);
    }
    else
        CameraView = DesiredView;
    bCameraInitialized = true;
    CameraSwitchRemaining = Remaining;
    OutResult.Rotation = CameraView;
    // Looking back is temporary. Continue tracking the normal camera underneath,
    // including airborne heading, collision smoothing and switches in progress.
    if (bRearView && !IsOut())
    {
        if (!bRearInitialized) Rear = {};
        ChaseView(Rear, true, !bRearInitialized);
        OutResult.Location = ResolveChasePosition(Rear, Destination, bRearInitialized ? DeltaTime : 0.f);
        OutResult.Rotation = (ChaseTarget - OutResult.Location).Rotation();
        bRearInitialized = true;
    }
    else bRearInitialized = false;
    ApplyCameraEffects(DeltaTime, Settings, OutResult);
    if (IsShiftActive() && !IsOut()) Shift->Camera(OutResult, DeltaTime, SwitchSeconds, Ball != nullptr);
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
    const bool bRecord = IsSupersonic() && bOnGround;
    const FTransform Pose = GetActorTransform();
    const FVector Up = Pose.GetUnitAxis(EAxis::Z);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        TArray<FTrailPoint>& Points = TrailPoints[Index];
        if (bRecord)
        {
            const FVector Wheel = Pose.TransformPositionNoScale(FVector(ShownAxleX(-1.),
                (Index == 0 ? -1.0 : 1.0) * VisualLayout.TrackHalf * VisualScale, 4.0 - BodyRideHeight()));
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

void APaddleCar::UpdateBoostVisuals(float DeltaSeconds, bool bShowBoost)
{
    UpdateSpeedTrails();
    BoostVisualStrength = FMath::FInterpTo(BoostVisualStrength, bShowBoost ? 1.0 : 0.0, DeltaSeconds, 18.0);
    if (BoostFX)
    {
        BoostFX->SetBoost(bShowBoost);
        BoostLight->SetIntensity(static_cast<float>(BoostVisualStrength * BoostIntensity));
        return;
    }
    UpdatePlumes();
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
    EmberDelay = bShowBoost ? FMath::Min(EmberDelay + DeltaSeconds, EmberLifetime) : 0.0;
    if (bShowBoost && !Embers.IsEmpty() && DeltaSeconds > 0.0f)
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
                Ember.Location = CarTransform.TransformPosition(FVector(VisualLayout.ExhaustX - 10.0,
                    Side * VisualLayout.ExhaustOffset, VisualLayout.ExhaustZ) * VisualScale)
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

bool APaddleCar::RefillBoost(double Amount, bool bLarge)
{
    const double AddedCharge = FMath::Clamp(Amount, 0.0, MaxBoost - BoostCharge);
    BoostCharge += AddedCharge;
    ++(bLarge ? PadPickups : SmallPadPickups);
    if (!bBot) (bLarge ? CourtAudio->Inputs->Pickup : CourtAudio->Inputs->SmallPickup).Store(true);
    return AddedCharge > 0.0;
}

void APaddleCar::ResetPractice()
{
    if (APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
    {
        if (!Game->IsLan()) Game->ResetPractice(*this);
    }
}

void APaddleCar::BuildEffects()
{
    Embers.SetNum(40);
    EmberTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), Embers.Num());
    BoostEmbers->AddInstances(EmberTransforms, false, true);
    SpeedTrailTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001)), 2 * (MaxTrailPoints + 1));
    SpeedTrailRibbons->AddInstances(SpeedTrailTransforms, false, true);
    if (GetNetMode() != NM_DedicatedServer)
        AirPressure->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/PaddleLeague/Styles/Match/M_AirPressure.M_AirPressure")));

    // Wheel hubs at the wheel centres: left rear, left front, right rear, right front. Tick spins and steers them.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        USceneComponent* Hub = NewObject<USceneComponent>(this);
        AddInstanceComponent(Hub);
        Hub->SetupAttachment(PresentationRoot);
        Hub->SetRelativeScale3D(FVector(VisualScale));
        Hub->ComponentTags.Add(TEXT("WheelHub"));
        Hub->RegisterComponent();
        WheelHubs.Add(Hub);
    }
}

void APaddleCar::ApplySkin(const FPaddleCarSkin& Skin)
{
    if (!Skin.bShift && Shift)
    {
        FormStep = 0;
        if (Shift->Active()) Shift->Reset();
        Shift.Reset();
    }
    // Remove the previous skin: everything under the skin root and on the hubs.
    // GetChildrenComponents empties its output, so collect per parent.
    TArray<USceneComponent*> Previous;
    TArray<USceneComponent*> Parents = {SkinRoot};
    Parents.Append(WheelHubs);
    for (const USceneComponent* Parent : Parents)
    {
        TArray<USceneComponent*> Attached;
        Parent->GetChildrenComponents(true, Attached);
        Previous.Append(Attached);
    }
    for (USceneComponent* Part : Previous) Part->DestroyComponent();
    BoostPlumes.Reset();

    FPaddleCarSkinTarget Target;
    Target.Car = this;
    Target.Root = SkinRoot;
    VisualLayout = Skin.Layout;
    const auto& BoostStyle = PaddleBoost::Equipped(GetWorld(), VisualLayout.bKestrel);
    if (BoostFX && BoostFX->Kind() != BoostStyle.Kind)
    {
        BoostFX->DestroyComponent();
        BoostFX = nullptr;
    }
    if (!BoostFX) BoostFX = UPaddleBoostComponent::Create(*this, BoostStyle);
    if (BoostFX)
    {
        BoostFX->Reset();
        BoostIntensity = BoostStyle.Intensity;
        BoostLight->SetIntensity(0);
        BoostEmbers->SetVisibility(false);
        EmberDelay = 0;
        for (FBoostEmber& Ember : Embers) Ember.Life = 0;
    }
    for (int32 Index = 0; Index < WheelHubs.Num(); ++Index)
    {
        const double Side = Index < 2 ? -1.0 : 1.0, Axle = Index % 2 == 0 ? -1.0 : 1.0;
        WheelHubs[Index]->SetRelativeLocation(FVector(VisualLayout.AxleX(Axle),
            Side * VisualLayout.TrackHalf, VisualLayout.TyreRadius - (bBike ? BikeRideHeight / VisualScale : DesignRideHeight)) * VisualScale);
        Target.Hubs.Add(WheelHubs[Index]);
    }
    if (Skin.bShift && !Shift) Shift = MakeShared<FPaddleShift>(*this);
    Target.ShiftRig = Shift.Get();
    if (Skin.Build) Skin.Build(Target);
    BoostPlumes.Append(Target.Plumes);

    // The pools keep their instances; only their colour follows the skin.
    PaddleVisuals::SetColor(*BoostEmbers, ColorMaterial, Skin.Embers);
    PaddleVisuals::SetColor(*SpeedTrailRibbons, ColorMaterial, Skin.Trails);
    // The emissive engine material isn't enabled for instanced meshes, so use the same shape material as the embers.
    // Reuse the stock light on the roll axis, between the first few curls.
    const bool bFire = BoostFX != nullptr;
    BoostLight->SetRelativeLocation(bFire ? FVector(PaddleBoost::Rear(VisualLayout) - 62., 0, RestMassHeight - BodyRideHeight())
        : bBike ? FVector(-73, 0, 5) : FVector(-175 * LengthScale * VisualScale, 0, 2));
    BoostLight->SetLightColor(bFire ? BoostStyle.Light : Skin.BoostLight);
    BoostLight->SetAttenuationRadius(bFire ? 148.f : 400.f);
    // Show the new plumes as the old ones were, so a paused swap keeps a boosting car's flame.
    UpdatePlumes();
    if (BoostFX)
    {
        BoostFX->SetBoost(bBoosting);
        BoostFX->Update(*this, 0, bBoosting);
    }
}

void APaddleCar::UpdatePlumes()
{
    for (int32 Index = 0; Index < BoostPlumes.Num(); ++Index)
    {
        UStaticMeshComponent* Plume = BoostPlumes[Index];
        PaddleBoost::SetStockPlume(*Plume, Index, VisualLayout, BoostFX ? 0.0 : BoostVisualStrength);
    }
}

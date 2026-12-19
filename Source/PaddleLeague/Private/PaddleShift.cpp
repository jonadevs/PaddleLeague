#include "PaddleShift.h"

#include "Camera/CameraTypes.h"
#include "Chaos/Capsule.h"
#include "Chaos/PBDRigidsEvolutionGBF.h"
#include "PBDRigidsSolver.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleAudio.h"
#include "PaddleCar.h"
#include "PaddleCourtQuery.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"

namespace
{
    constexpr double ShiftDuration = 1.2;
    constexpr double WalkSpeed = 400;
    constexpr double SprintSpeed = 1500;
    constexpr double SkateSpeed = 2000;
    constexpr double TakeoffSpeed = 720;
    constexpr double Gravity = 1300; // 2 m apex in 0.55 s, below the Standard goal crossbar.
    constexpr double BoomLength = 285;
    constexpr float WalkerRadius = FPaddleShift::Radius, HalfHeight = 91;
    constexpr double Ground = APaddleCar::RideHeight;
}

bool APaddleCar::HasShift() const
{
    return Shift && !bBike && !bBot;
}

bool APaddleCar::IsShiftActive() const
{
    // A form snapshot may arrive before the corresponding skin.
    return Shift && (FormStep || Shift->Active());
}

void APaddleCar::RequestShift()
{
    if (!HasShift() || IsOut() || GetWorld()->IsPaused()) return;
    if (!HasAuthority())
    {
        if (auto* Player = Cast<APaddlePlayerController>(GetController()); Player && Player->IsLocalController())
            Player->ServerTransform();
        return;
    }
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (!Game || !Game->CanDrive() || (FormStep && FormStep != WalkStep)) return;
    Shift->Request();
}

FString APaddleCar::ShiftHint() const
{
    if (!Shift) return {};
    if (Shift->HintTime > 0) return Shift->Hint;
    if (Shift->bBraking) return TEXT("Braking...");
    switch (Shift->Form)
    {
    case FPaddleShift::EForm::Walking:
        if (Shift->Height > 0) return TEXT("Land to drive");
        if (Shift->Motion.bSliding) return TEXT("Sliding");
        if (const auto* Player = Cast<APaddlePlayerController>(GetController()))
        {
            const bool Wall = GetActorUpVector().Z < .86;
            const FString Jump = Player->PlayBindingLabel(EPaddleControl::Jump);
            if (Wall) return FString::Printf(TEXT("Wall run    /    %s   Wall jump"), *Jump);
            if (Shift->Skate > .5) return FString::Printf(TEXT("Skating    /    %s   Jump"), *Jump);
            // Running follows the Accelerate trigger on a controller and the Powerslide key on a keyboard.
            const EPaddleControl RunControl = Player->UsesMenuGamepad() ? EPaddleControl::Accelerate : EPaddleControl::Powerslide;
            return FString::Printf(TEXT("Hold %s   Run    /    Hold %s   Skate    /    %s   Jump"),
                *Player->PlayBindingLabel(RunControl), *Player->PlayBindingLabel(EPaddleControl::Boost), *Jump);
        }
        return TEXT("Drive");
    case FPaddleShift::EForm::Unfolding: return TEXT("Unfolding...");
    case FPaddleShift::EForm::Folding: return TEXT("Folding...");
    default: return TEXT("Transform");
    }
}

void FPaddleShift::Block(const TCHAR* Reason)
{
    bBraking = false;
    Hint = Reason;
    HintTime = 1.6;
}

bool FPaddleShift::HasRoom() const
{
    // Reserve room for the entire sweep of the fenders and for the longer
    // chassis on the return trip. Ignore our own active collision shape.
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(ShiftClearance), false, &Car);
    return !Car.GetWorld()->OverlapBlockingTestByChannel(Car.GetActorLocation() + FVector(0,0,96-Ground),
        Car.GetActorQuat(), ECC_Pawn, FCollisionShape::MakeBox(FVector(68,66,93)), Query);
}

void FPaddleShift::Request()
{
    if (Form != EForm::Driving && Form != EForm::Walking) return;
    HintTime = 0;
    if (Form == EForm::Driving)
    {
        if (!Car.IsDriving() || Car.IsSettling() || Car.GetActorUpVector().Z < .997
            || FMath::Abs(Car.GetActorLocation().Z - Ground) > 4)
            return Block(TEXT("Land on the flat pitch"));
        if (Car.GetVelocity().Size() > 350) return Block(TEXT("Slow down to transform"));
        if (Car.GetVelocity().Size2D() > 12)
        {
            bBraking = true;
            return;
        }
    }
    if (Motion.bAirborne || Height > 0 || (Car.FormStep && Car.Walker.bAirborne)) return;
    if (Car.GetActorUpVector().Z < .997 || FMath::Abs(Car.GetActorLocation().Z-Ground) > 4)
        return Block(TEXT("Move into open space on flat ground"));
    if (!HasRoom()) return Block(TEXT("Move into open space"));
    bBraking = false;
    ResetMovement();
    if (const auto* Game = Car.GetWorld()->GetAuthGameMode<APaddleGameMode>(); Game && Game->IsDuel())
    {
        Car.Walker = {};
        Car.FormStep = Car.FormStep ? APaddleCar::WalkStep + 1 : 1;
    }
    else if (Form == EForm::Driving) TakeOver();
    else Form = EForm::Folding;
    Car.CourtAudio->Inputs->Clank.Store(.65f);
}

void FPaddleShift::TakeOver()
{
    Form = EForm::Unfolding;
    OrbitYaw = Car.GetActorRotation().Yaw;
    Pitch = -13;
    Car.CourtAudio->Inputs->OnFoot.Store(true);
    Car.bOnGround = false;
    Car.WheelContacts = 0;
    Car.Chassis->SetSimulatePhysics(false);
    Car.Chassis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FVector Location = Car.GetActorLocation();
    Location.Z = Ground;
    Car.SetActorLocationAndRotation(Location, FRotator(0, OrbitYaw, 0), false, nullptr, ETeleportType::TeleportPhysics);

    // Kinematic, so the ball can bounce off us without tipping the walker.
    Capsule = NewObject<UCapsuleComponent>(&Car);
    Car.AddInstanceComponent(Capsule);
    Capsule->SetupAttachment(Car.Chassis);
    Capsule->SetRelativeLocation(FVector(0,0,HalfHeight-Ground));
    Capsule->InitCapsuleSize(WalkerRadius, HalfHeight);
    Capsule->SetCollisionProfileName(TEXT("Pawn"));
    Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Capsule->SetGenerateOverlapEvents(false);
    Capsule->SetCanEverAffectNavigation(false);
    Capsule->RegisterComponent();
}

void FPaddleShift::Release()
{
    Capsule->DestroyComponent();
    Capsule = nullptr;
    Car.Chassis->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Car.Chassis->SetSimulatePhysics(true);
    Car.Chassis->SetCenterOfMass(APaddleCar::MassOffset());
    PaddlePhysics::SetSpeedLimit(Car.Chassis->BodyInstance, PaddlePhysics::MaxSpeed * 2);
    PaddlePhysics::NeverSleep(Car.Chassis->BodyInstance);
    Car.Pending.Teleport(Car.GetActorLocation(), Car.GetWorld()->GetTimeSeconds());
    Car.JumpPressesUsed = Car.Controls.JumpPresses;
    Car.CourtAudio->Inputs->OnFoot.Store(false);
    Form = EForm::Driving;
}

void FPaddleShift::Reset()
{
    if (Capsule) Release();
    Form = EForm::Driving;
    Car.FormStep = 0;
    Car.Walker = {};
    Car.CourtAudio->Inputs->OnFoot.Store(false);
    Progress = Stride = Gait = HintTime = Focus = 0;
    Run = Landing = 0;
    bBraking = false;
    ResetMovement();
    Car.CourtAudio->Inputs->Servo.Store(0);
    Pose();
}

void FPaddleShift::Tick(float Delta, APaddlePlayerController& Player)
{
    HintTime -= Delta;
    const bool Chord = Player.IsInputKeyDown(EKeys::Gamepad_LeftThumbstick)
        && Player.IsInputKeyDown(EKeys::Gamepad_RightThumbstick);
    if ((Chord && !bChord) || bBraking) Request();
    bChord = Chord;
    if (!Active()) return;
    IdleTime += Delta;
    if (Form == EForm::Walking) return Walk(Delta, Player);
    const double Old = Progress;
    const bool Up = Form == EForm::Unfolding;
    Progress = FMath::Clamp(Old + (Up ? Delta : -Delta) / ShiftDuration, 0., 1.);
    Gait = FMath::Max(0., Gait - Delta * 6.);
    Run = FMath::Max(0., Run - Delta * 6.);
    Landing = 0;
    auto& Audio = *Car.CourtAudio->Inputs;
    Audio.Servo.Store(.75 * FMath::Sin(UE_PI * Progress) * (.8 + .2 * FMath::Sin(Progress * 25)));
    for (double Catch : {.22, .52, .78})
        if ((Old < Catch) != (Progress < Catch)) Audio.Clank.Store(.5f);
    if (Progress == 1 || Progress == 0)
    {
        Audio.Servo.Store(0);
        Audio.Clank.Store(1);
        if (Up) Form = EForm::Walking;
        else Release();
    }
}

FVector FPaddleShift::MoveInput(float Delta, APaddlePlayerController& Player)
{
    // OrbitYaw also drives the walk axes sent to the server. In ball cam
    // forward follows the ball's bearing, independent of the shoulder offset.
    if (!Car.IsBallCameraActive())
    {
        float X, Y;
        Player.GetInputMouseDelta(X,Y);
        const FVector2D Stick = Player.GetCameraStick();
        const FVector2D Look = Stick.Size() > .2 ? Stick : FVector2D::ZeroVector;
        OrbitYaw = FRotator::NormalizeAxis(OrbitYaw + X * .22 + Look.X * Delta * 145);
        Pitch = FMath::Clamp(Pitch + Y * .18 + Look.Y * Delta * 95, -60., 14.);
    }
    FVector Axis(Player.GetInputAnalogKeyState(EKeys::Gamepad_LeftY),
                 Player.GetInputAnalogKeyState(EKeys::Gamepad_LeftX), 0);
    if (Axis.Size() < .18) Axis = FVector::ZeroVector;
    Axis.X += Car.GetInputAxisValue(TEXT("Throttle"));
    Axis.Y += Car.GetInputAxisValue(TEXT("Steer"));
    return FRotator(0,OrbitYaw,0).RotateVector(Axis.GetClampedToMaxSize(1));
}

uint32 FPaddleShiftMotion::Pack() const
{
    // One byte per timer in physics steps, plus two contact flags. Ordinary
    // cars always send zero. Rotation and velocity already travel in Body.
    auto Steps = [](double Time) { return uint32(FMath::RoundToInt(Time / PaddlePhysics::StepSeconds)); };
    return Steps(SprintTime) | (Steps(GripTime)<<8) | (Steps(DetachTime)<<16)
        | (uint32(bAirborne)<<24) | (uint32(bSliding)<<25);
}

void FPaddleShiftMotion::Restore(uint32 State)
{
    SprintTime = (State & 255) * PaddlePhysics::StepSeconds;
    GripTime = ((State>>8) & 255) * PaddlePhysics::StepSeconds;
    DetachTime = ((State>>16) & 255) * PaddlePhysics::StepSeconds;
    bAirborne = (State & (1u<<24)) != 0;
    bSliding = (State & (1u<<25)) != 0;
}

bool FPaddleShiftMotion::Jump(FVector& Velocity, const FVector& Up)
{
    if (bAirborne || bSliding) return false;
    Velocity += Up * FMath::Lerp(TakeoffSpeed, 1050., 1.-Up.Z);
    bAirborne = true;
    DetachTime = .25;
    GripTime = 0;
    return true;
}

void FPaddleShiftMotion::LeaveSurface(FVector& Velocity, const FVector& Up)
{
    bAirborne = true;
    bSliding = false;
    DetachTime = .25;
    if (Up.Z < .5)
    {
        Velocity += Up * 500.;
        Velocity.Z = FMath::Min(0., Velocity.Z);
    }
}

void FPaddleShiftMotion::Drive(double Dt, const FVector& Input, bool bRunning, bool bSkating, FVector& Velocity, FVector& Up, FVector& Forward)
{
    const FVector WorldUp = FVector::UpVector;
    DetachTime = FMath::Max(0., DetachTime-Dt);
    // Run and skate both give powered traction. Skating deploys the wheels on the press: SprintTime jumps to its
    // full half second, which the network state and animation read as rolling.
    const bool Sprint = bRunning || bSkating;
    const bool DrivingWheels = Sprint && !Input.IsNearlyZero();
    if (!bSkating || !DrivingWheels || bSliding) SprintTime = 0;
    else if (!bAirborne) SprintTime = .5;
    const double Speed = !Sprint ? WalkSpeed : SprintTime >= .5 ? SkateSpeed : SprintSpeed;
    // Rotate the input plane with the pitch. Holding the same direction into
    // the bank becomes vertical travel, while a sideways input stays lateral.
    const FQuat Tilt = FQuat::FindBetweenNormals(WorldUp, Up);
    if (!bAirborne)
    {
        if (DrivingWheels && Velocity.Size() >= 800.) GripTime = .14;
        else GripTime = FMath::Max(0., GripTime-Dt);
        // Coast through the shallow end of the bank on release. Otherwise
        // walk braking can strand the robot just short of foldable ground.
        const bool Coasting = bSliding && Input.IsNearlyZero() && Up.Z < .997;
        bSliding = (Up.Z < .86 || Coasting) && GripTime <= 0.;
        if (bSliding)
        {
            // Lose the upward drive, keep tangential momentum and slide down.
            Velocity += FVector::VectorPlaneProject(-WorldUp * Gravity, Up) * Dt;
            Velocity *= FMath::Exp(-.65*Dt);
            // Slipping costs uphill grip, never the ability to steer sideways.
            const FVector Side = FVector::CrossProduct(WorldUp,Up).GetSafeNormal();
            const double Along = Input.Dot(Side);
            if (FMath::Abs(Along) > .05)
                Velocity += Side * FMath::Clamp(Along*Speed - Velocity.Dot(Side), -2300.*Dt, 2300.*Dt);
        }
        else
        {
            FVector Desired = Tilt.RotateVector(Input) * Speed;
            const FVector Climb = FVector::VectorPlaneProject(WorldUp, Up).GetSafeNormal();
            // A shallow bank is walkable. Keep steering along or back down it
            // when walking into the steep section without powered traction.
            // Start braking a walking stride before the loss of grip.
            if (!Sprint && Up.Z < .94)
                Desired -= Climb * FMath::Max(0., Desired.Dot(Climb));
            if (Sprint && Up.Z < .9)
                Desired -= Climb * (FMath::Max(0.,Desired.Dot(Climb)) * .4 * (1.-Up.Z));
            const double Accel = SprintTime >= .5 && Velocity.Size() >= SprintSpeed ? 3200. : Sprint || Velocity.Size() > WalkSpeed ? 4900. : 2300.;
            Velocity = FMath::VInterpConstantTo(Velocity, Desired, Dt, Accel);
        }
    }
    else
    {
        // Release preserves takeoff momentum. Air steering never replaces the
        // vertical component or allows a second press to queue another jump.
        if (!Input.IsNearlyZero())
        {
            const FVector Horizontal = FMath::VInterpConstantTo(FVector(Velocity.X,Velocity.Y,0),
                Input*Speed, Dt, 950.);
            Velocity.X = Horizontal.X;
            Velocity.Y = Horizontal.Y;
        }
        Velocity.Z -= Gravity * Dt;
        const FVector NextUp = FMath::Lerp(Up,WorldUp,FMath::Min(1.,Dt*12.)).GetSafeNormal();
        Forward = FQuat::FindBetweenNormals(Up,NextUp).RotateVector(Forward);
        Up = NextUp;
    }
}

static FQuat WalkerFacing(const FVector& Up, FVector Forward, const FVector& Velocity, double Dt, double Skate)
{
    const FVector Heading = FVector::VectorPlaneProject(Velocity,Up);
    if (Heading.SizeSquared() > 25)
    {
        const double Angle = FMath::Atan2(FVector::CrossProduct(Forward,Heading).Dot(Up), Forward.Dot(Heading));
        const double MaxTurn = FMath::DegreesToRadians(580.-240.*Skate) * Dt;
        Forward = FQuat(Up,FMath::Clamp(Angle,-MaxTurn,MaxTurn)).RotateVector(Forward);
    }
    return FRotationMatrix::MakeFromXZ(Forward,Up).ToQuat();
}

void FPaddleShift::ResetMovement()
{
    Velocity = FVector::ZeroVector;
    Motion = {};
    Skate = WheelRoll = Height = 0;
    Car.CourtAudio->Inputs->Skate.Store(0);
}

void FPaddleShift::Walk(float Delta, APaddlePlayerController& Player)
{
    const FVector Input = MoveInput(Delta, Player);
    auto& Audio = *Car.CourtAudio->Inputs;
    Landing = FMath::Max(0., Landing - Delta * 5.);
    // Consume a press just once even when the frame needs multiple sweeps.
    if (Car.Controls.JumpPresses > Car.JumpPressesUsed && Motion.Jump(Velocity, Car.GetActorUpVector()))
    {
        Landing = HintTime = 0;
        Audio.Jump.Store(.85f);
    }

    // At full tilt the entire bank takes about .2 s. Bound the distance
    // between probes, independent of rendering rate.
    const int32 Steps = FMath::Max(1, FMath::CeilToInt(Delta * 120.));
    for (int32 I=0; I<Steps; ++I)
        MoveStep(Delta / Steps, Input, Car.Controls.bRun, Car.Controls.bBoost);

    AnimateMovement(Delta,Velocity.Size());
}

void FPaddleShift::AnimateMovement(float Delta, double Speed)
{
    auto& Audio = *Car.CourtAudio->Inputs;
    const double Travel = Motion.bAirborne ? 0. : Speed * Delta;
    const bool Rolling = Motion.SprintTime >= .5 && !Motion.bAirborne && !Motion.bSliding;
    const double OldSkate = Skate;
    Skate = FMath::FInterpConstantTo(Skate, Rolling ? 1. : 0., Delta, 5.);
    if (OldSkate == 0 && Skate > 0) Audio.Clank.Store(.26f);
    WheelRoll = FMath::UnwindDegrees(WheelRoll - FMath::RadiansToDegrees(Travel * Skate / 16.5));
    Audio.Skate.Store(Motion.bAirborne ? 0.f : float(Skate * FMath::Min(1., Speed / SkateSpeed)));
    // Height drives the tuck, not contact. A runner high up the wall still
    // has both feet planted. Do not feed world altitude into the camera.
    Height = Motion.bAirborne ? FMath::Min(180., Height + 700.*Delta) : 0.;
    Run = FMath::FInterpTo(Run, FMath::SmoothStep(WalkSpeed, SprintSpeed, Speed), Delta, 14.);
    const double StepWeight = Motion.bAirborne || Motion.bSliding ? 0. : (1.-Skate) * FMath::Min(1., Speed / WalkSpeed);
    Gait = FMath::FInterpTo(Gait, StepWeight, Delta, 16.);
    const double Previous = Stride;
    Stride = FMath::Fmod(Stride + Travel * StepWeight / FMath::Max(124., Speed / 3.5), 1.);
    if ((Previous < .5) != (Stride < .5)) Audio.Footstep.Store((.48 + .16 * Run) * StepWeight);
}

void FPaddleShift::MoveStep(double Dt, const FVector& Input, bool bRunning, bool bSkating)
{
    const bool Sprint = bRunning || bSkating;
    FVector Up = Car.GetActorUpVector();
    FVector Forward = Car.GetActorForwardVector();
    FVector Center = Capsule->GetComponentLocation();
    const FCollisionObjectQueryParams Court(ECC_WorldStatic);
    const auto* World = Car.GetWorld();
    Motion.Drive(Dt,Input,bRunning,bSkating,Velocity,Up,Forward);

    // Sweep the body for obstacles, independently of the short foot probe.
    // Leave room for the bank to rise under the toes between successive steps.
    const auto Shape = FCollisionShape::MakeCapsule(WalkerRadius, HalfHeight-3);
    const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Up);
    FVector Move = Velocity * Dt;
    for (int32 Pass=0; Pass<3 && !Move.IsNearlyZero(); ++Pass)
    {
        FHitResult Hit;
        if (!World->SweepSingleByObjectType(Hit,Center,Center+Move,Rotation,Court,Shape))
        {
            Center += Move;
            break;
        }
        const FVector Normal = Hit.Normal;
        if (Hit.bStartPenetrating)
        {
            Center += Normal * (Hit.PenetrationDepth + .1);
            continue;
        }
        Center = Hit.Location + Normal*.1;
        if (Motion.bAirborne && Velocity.Dot(Normal) < 0 && (Normal.Z > .65 ||
            (Normal.Z >= 0. && Motion.DetachTime <= 0. && Sprint && Velocity.Size() >= 800.)))
        {
            // Anchor the new capsule at the impact point, including landings
            // on a curved bank. A flat floor needs no special world height.
            Center = Hit.ImpactPoint + Normal * HalfHeight;
            Forward = FQuat::FindBetweenNormals(Up,Normal).RotateVector(Forward);
            Up = Normal;
            Velocity = FVector::VectorPlaneProject(Velocity, Up);
            Motion.bAirborne = false;
            Motion.GripTime = Sprint ? .14 : 0.;
            Landing = 1;
            Car.CourtAudio->Inputs->Clank.Store(.62f);
            break;
        }
        Velocity = FVector::VectorPlaneProject(Velocity, Normal);
        Move = FVector::VectorPlaneProject(Move * (1.-Hit.Time), Normal);
    }

    if (!Motion.bAirborne)
    {
        FHitResult Floor;
        const FVector Foot = Center - Up*HalfHeight;
        if (!World->LineTraceSingleByObjectType(Floor, Foot + Up*48., Foot - Up*24., Court)
            || Floor.ImpactNormal.Dot(Up) < .7 || Floor.ImpactNormal.Z < -.025)
        {
            // No ceiling grip. Peel away from the top curve rather than
            // travelling upside down or immediately catching the wall again.
            Motion.LeaveSurface(Velocity,Up);
        }
        else
        {
            const FVector NextUp = Floor.ImpactNormal;
            const FQuat Turn = FQuat::FindBetweenNormals(Up,NextUp);
            Velocity = Turn.RotateVector(Velocity);
            Forward = Turn.RotateVector(Forward);
            Up = NextUp;
            Center = Floor.ImpactPoint + Up*HalfHeight;
        }
    }

    Car.SetActorLocationAndRotation(Center - Up*(HalfHeight-Ground),
        WalkerFacing(Up,Forward,Velocity,Dt,Skate));
}

// In matches the walker keeps the car's dynamic physics particle. This is the
// handle used for touches, bumps, demos, respawns and network prediction.
// The tall shape is offset above the same chassis origin as the folded rig.
double FPaddleShift::DistanceToBody(const FTransform& Pose, const FVector& Point, FVector& OutNormal) const
{
    const FVector Local = Pose.InverseTransformPositionNoScale(Point);
    const double Z = FMath::Clamp(Local.Z, WalkerRadius-Ground, 2.*HalfHeight-WalkerRadius-Ground);
    const FVector Delta = Local-FVector(0,0,Z);
    OutNormal = Pose.TransformVectorNoScale(Delta.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));
    return FMath::Max(0., Delta.Size()-WalkerRadius);
}

void APaddleCar::UpdateMatchShape(PaddlePhysics::FBody& Body)
{
    if (bool(FormStep) == bool(DrivingShape)) return;
    auto* Handle = GetStepHandle();
    auto* Solver = Body.GetProxy()->GetSolver<Chaos::FPBDRigidsSolver>();
    if (!Handle || !Solver) return;
    Solver->GetEvolution()->InvalidateParticle(Handle);
    if (FormStep)
    {
        DrivingShape = Chaos::FImplicitObjectPtr(Handle->GetGeometry());
        Handle->SetGeometry(MakeImplicitObjectPtr<Chaos::FCapsule>(
            FVector(0,0,WalkerRadius-Ground), FVector(0,0,2.*HalfHeight-WalkerRadius-Ground), WalkerRadius));
    }
    else
    {
        Handle->SetGeometry(DrivingShape);
        DrivingShape = nullptr;
    }
}

void APaddleCar::StepWalker(PaddlePhysics::FBody& Body, double Delta, const FPaddleCourtQuery& Court)
{
    const bool Walking = FormStep == WalkStep;
    bBoostActive = bBoosting = bJumping = bFlipping = false;
    WheelContacts = 0;
    const bool Jump = StepControls.JumpPresses > JumpPressesUsed;
    JumpPressesUsed = StepControls.JumpPresses;
    const FVector Input = Walking ? FVector(StepControls.Throttle, StepControls.Steering, 0).GetClampedToMaxSize(1) : FVector::ZeroVector;
    const bool bRunning = Walking && StepControls.bRun, bSkating = Walking && StepControls.bBoost;
    const bool Sprint = bRunning || bSkating;
    FVector Speed(Body.V());
    FVector Up = FQuat(Body.R()).GetUpVector();
    FVector Forward = FQuat(Body.R()).GetForwardVector();
    const FVector Position(Body.X());
    if (!Walking) Walker = {};

    // Use fixed-step court geometry on both host and predicted clients. Only
    // the court can provide grip. Other bodies still bump the real capsule.
    FPaddleCourtQuery::FHit Hit;
    const bool Contact = bWorldContact;
    bWorldContact = false;
    const bool InFlight = Walker.bAirborne;
    const FVector Probe = InFlight && Contact ? WorldContactNormal : Up;
    const bool Surface = Court.Raycast(Position + Probe*30., Position - Probe*(Ground + (InFlight ? 4. : 18.)), Hit);
    if (Surface && Hit.Normal.Z >= -.025 && (InFlight
        ? (Speed.Dot(Hit.Normal) < 55. && (Hit.Normal.Z > .65 ||
           (Contact && Sprint && Walker.DetachTime <= 0. && Speed.Size() >= 800.)))
        : (Hit.Normal.Dot(Up) > .7 && Speed.Dot(Hit.Normal) < 175.)))
    {
        const FQuat Turn = FQuat::FindBetweenNormals(Up,Hit.Normal);
        // Keep speed through the bank, but dissipate the impact on landing.
        Speed = FVector::VectorPlaneProject(InFlight ? Speed : Turn.RotateVector(Speed),Hit.Normal);
        Forward = Turn.RotateVector(Forward);
        Up = Hit.Normal;
        Walker.bAirborne = false;
        if (InFlight) Walker.GripTime = Sprint ? .14 : 0.;
        // Correct only the normal gap. Chaos integrates lateral travel and
        // handles contacts, including opponents and shots, once per step.
        Body.SetX(Position + Up * (Ground - (Position-Hit.Point).Dot(Up)));
    }
    else if (!InFlight)
    {
        Walker.LeaveSurface(Speed,Up);
    }
    if (Walking && Jump && Walker.Jump(Speed,Up))
        CourtAudio->Inputs->Jump.Store(.85f);
    Walker.Drive(Delta,Input,bRunning,bSkating,Speed,Up,Forward);
    bOnGround = !Walker.bAirborne;
    Body.SetR(WalkerFacing(Up,Forward,Speed,Delta,Walker.SprintTime >= .5 ? 1. : 0.));
    Body.SetW(FVector::ZeroVector);
    // Drive already integrated gravity for flight or a slide. Cancel the
    // world gravity Chaos will add after this callback.
    Speed.Z -= PaddlePhysics::GravityZ * Delta;
    Body.SetV(Speed);
    if (!Walking && ++FormStep > WalkStep + FoldSteps) FormStep = 0;
}

void FPaddleShift::MatchTick(float Delta, APaddlePlayerController* Local)
{
    HintTime -= Delta;
    const bool Chord = Local && Local->IsInputKeyDown(EKeys::Gamepad_LeftThumbstick)
        && Local->IsInputKeyDown(EKeys::Gamepad_RightThumbstick);
    if ((Chord && !bChord) || bBraking) Car.RequestShift();
    bChord = Chord;
    const uint16 Step = Car.FormStep;
    if (!Step) return;
    auto& Audio = *Car.CourtAudio->Inputs;
    if (!Active())
    {
        OrbitYaw = Car.GetActorRotation().Yaw;
        Pitch = -13;
        Audio.OnFoot.Store(true);
        Audio.Clank.Store(.65f);
    }
    Form = Step == APaddleCar::WalkStep ? EForm::Walking :
        Step < APaddleCar::WalkStep ? EForm::Unfolding : EForm::Folding;
    Progress = Form == EForm::Walking ? 1. : Form == EForm::Unfolding
        ? double(Step) / APaddleCar::FoldSteps
        : 1. - double(Step-APaddleCar::WalkStep) / APaddleCar::FoldSteps;
    Audio.Servo.Store(.75 * FMath::Sin(UE_PI * Progress));
    IdleTime += Delta;
    const bool Landed = Motion.bAirborne && !Car.Walker.bAirborne;
    Motion = Car.Walker;
    Landing = Landed ? 1. : FMath::Max(0., Landing - Delta * 5.);
    if (Landed) Audio.Clank.Store(.62f);
    AnimateMovement(Delta, Form == EForm::Walking ? Car.GetVelocity().Size() : 0.);
    if (Local)
    {
        // Reuse the two signed drive axes as the camera-relative walking
        // direction in world space. The server still limits speed and jump.
        const FVector Direction = MoveInput(Delta, *Local);
        Car.Controls.Throttle = Direction.X;
        Car.Controls.Steering = Direction.Y;
    }
}

void FPaddleShift::Camera(FMinimalViewInfo& View, float Delta, float SwitchSeconds, bool bTracking)
{
    const double Blend = FMath::SmoothStep(.0,.92,Progress);
    const FTransform Pose = Car.GetViewPose();
    const FVector Up = Pose.GetUnitAxis(EAxis::Z);
    const FVector Target = Pose.GetLocation() + Up*(94-Ground) - FVector(0,0,.18*Height);
    // CalcCamera has already resolved the local ball, smoothed its tilt and
    // stabilized the heading when it passes directly overhead. Reuse those
    // results for both solo play and the guest's visually corrected ball.
    const double Step = Delta / FMath::Max(.08f, SwitchSeconds);
    Focus = FMath::Clamp(Focus + (bTracking ? Step : -Step), 0., 1.);
    if (bTracking)
    {
        const double Heading = Car.BallCameraHeading.Rotation().Yaw;
        OrbitYaw = FRotator::NormalizeAxis(FMath::FixedTurn(OrbitYaw,Heading,180.*Step));
    }
    const double Lock = FMath::SmoothStep(0.,1.,Focus);
    const FRotator FreeAim(Pitch,OrbitYaw,0);
    const double Length = BoomLength + 35.*Run + 35.*Skate;
    FVector Offset = -FreeAim.Vector()*Length;
    if (Lock > 0.)
    {
        // Look over the right shoulder. A low, centered car boom puts the
        // robot's chest directly between the lens and a rolling ball.
        const FVector Forward = FRotator(0,OrbitYaw,0).Vector();
        const FVector Right = FVector::CrossProduct(FVector::UpVector,Forward);
        // Keep the feet in frame when looking across the pitch. Up close
        // allow a steeper angle so the robot doesn't hide a low touch.
        const double Range = FVector::Dist2D(Target, Car.LastBallPosition);
        const double MaxTilt = FMath::Lerp(.90, .18, FMath::SmoothStep(350., 1100., Range));
        const double Tilt = FMath::Clamp(Car.BallCamTilt, -.45, MaxTilt);
        const double Reach = Length + 80.;
        FVector Tracking = Right*115. - Forward*(Reach*FMath::Cos(Tilt));
        Tracking.Z = FMath::Max(35.-Target.Z, Reach*FMath::Sin(Tilt));
        Offset = FMath::Lerp(Offset,Tracking,Lock);
    }
    // Keep a level horizon and put the free camera on the pitch side of
    // the runner. Looking out from the wall in ball cam needs extra room
    // along the wall to avoid pushing the lens inside the robot.
    const double Bank = FMath::SmoothStep(.05, .95, 1.-Up.Z);
    if (Bank > 0.)
    {
        const double IntoWall = FMath::Max(0., -Offset.Dot(Up));
        const FVector Side = FVector::CrossProduct(FVector::UpVector,Up).GetSafeNormal();
        // Slide along the wall when the ball is toward midfield. Leave the
        // lens just behind the runner with room for both to fit horizontally.
        const double Slide = FMath::Max(0., IntoWall - 64.);
        const double Along = Offset.Dot(Side);
        const double SideTravel = FMath::Max(0., Slide*.96 - FMath::Abs(Along));
        // If tracking sweeps across the wall normal, pass above the shoulder
        // rather than moving the eye through the chest or flipping sides.
        const double Arc = UE_PI * FMath::SmoothStep(0., 190., -Along);
        Offset += Bank * (Up*(Slide + 75.*(1.-Lock)) + Side*(SideTravel*FMath::Cos(Arc)));
        Offset.Z = Offset.Z*(1. - .6*Bank*Lock) + Bank*SideTravel*FMath::Sin(Arc);
    }
    View.FOV = FMath::Lerp(double(View.FOV),88.+6.*Run+10.*Bank*Lock,Blend);
    // Orbit rather than travelling straight through the torso when the new
    // driving direction is opposite the walking camera.
    const FVector Boom = Target - View.Location;
    const FRotator From = Boom.Rotation();
    const FRotator Direction = From + ((-Offset).Rotation()-From).GetNormalized()*Blend;
    const FVector Desired = Target - Direction.Vector()*FMath::Lerp(Boom.Size(),Offset.Size(),Blend);
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(ShiftCamera),false,&Car);
    View.Location = Car.GetWorld()->SweepSingleByChannel(Hit,Target,Desired,FQuat::Identity,ECC_Camera,
        FCollisionShape::MakeSphere(13),Query) ? Hit.Location : Desired;
    // Aim from the actual eye after collision. On release keep the last
    // bearing so free orbit and movement resume without a turn back.
    FRotator Aim = Bank > 0. ? (Target-View.Location).Rotation() : FreeAim;
    if (Lock > 0.)
    {
        const FRotator ToBall = ((Car.LastBallPosition-View.Location).Rotation()-Aim).GetNormalized();
        // Directly against a wall we can't back up through the stadium.
        // Share the horizontal frame between the runner and a distant ball.
        const double Share = Bank * FMath::SmoothStep(24., 72., FMath::Abs(ToBall.Yaw));
        Aim.Yaw += ToBall.Yaw * Lock * (1.-.53*Share);
        Aim.Pitch += ToBall.Pitch * Lock * (1.-.46*Share);
    }
    View.Rotation += (Aim-View.Rotation).GetNormalized()*Blend;
}

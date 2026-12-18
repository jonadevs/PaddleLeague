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
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"

namespace
{
    constexpr double ShiftDuration = 1.2;
    constexpr double WalkSpeed = 400;
    constexpr double SprintSpeed = 1500;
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
        if (const auto* Player = Cast<APaddlePlayerController>(GetController()))
            return FString::Printf(TEXT("Drive    /    %s   Sprint    /    %s   Jump"),
                *Player->PlayBindingLabel(EPaddleControl::Boost), *Player->PlayBindingLabel(EPaddleControl::Jump));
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
    if (Height > 0) return;
    if (!HasRoom()) return Block(TEXT("Move into open space"));
    bBraking = false;
    Velocity = FVector::ZeroVector;
    if (const auto* Game = Car.GetWorld()->GetAuthGameMode<APaddleGameMode>(); Game && Game->IsDuel())
    {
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
    Car.CourtAudio->Inputs->OnFoot.Store(false);
    Progress = Stride = Gait = HintTime = Focus = 0;
    Run = Height = VerticalSpeed = Landing = 0;
    bBraking = false;
    Velocity = FVector::ZeroVector;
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

void FPaddleShift::Walk(float Delta, APaddlePlayerController& Player)
{
    const FVector Direction = MoveInput(Delta, Player);
    auto& Audio = *Car.CourtAudio->Inputs;
    Landing = FMath::Max(0., Landing - Delta * 5.);
    // The pawn consumes the press counter after this tick, including taps
    // while airborne. Neither a hold nor a second tap queues another takeoff.
    if (Height == 0 && Car.Controls.JumpPresses > Car.JumpPressesUsed)
    {
        VerticalSpeed = TakeoffSpeed;
        Landing = 0;
        Audio.Jump.Store(.85f);
    }
    const bool Airborne = Height > 0 || VerticalSpeed > 0;
    const double Speed = Car.Controls.bBoost ? SprintSpeed : WalkSpeed;
    const FVector Want = Direction * Speed;
    // Keep launch momentum when the stick is released. Allow modest air steering.
    if (!Airborne || !Want.IsNearlyZero())
    {
        const bool Fast = Speed > WalkSpeed || Velocity.Size() > WalkSpeed;
        const double Acceleration = Airborne ? 950. : (Fast ? 4900. : 2300.);
        Velocity = FMath::VInterpConstantTo(Velocity, Want, Delta, Acceleration);
    }
    if (!Velocity.IsNearlyZero())
    {
        const double Yaw = FMath::FixedTurn(Car.GetActorRotation().Yaw, Velocity.Rotation().Yaw, Delta * 580.);
        Car.SetActorRotation(FRotator(0,Yaw,0));
    }
    // Slide along the banks instead
    // of climbing them. The real capsule pushes the free ball through Chaos.
    const FVector Start = Car.GetActorLocation();
    FVector Move = Velocity * Delta;
    const FCollisionObjectQueryParams Court(ECC_WorldStatic);
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(WalkerRadius,HalfHeight-2);
    for (int32 Pass = 0; Pass < 4 && !Move.IsNearlyZero(); ++Pass)
    {
        // Sweep at pitch height even during a jump. Otherwise we could cross
        // a curved bank in midair and end up embedded in it on landing.
        const FVector Center = Capsule->GetComponentLocation() - FVector::UpVector * Height;
        FHitResult Hit;
        if (!Car.GetWorld()->SweepSingleByObjectType(Hit,Center,Center+Move,FQuat::Identity,Court,Shape))
        {
            Car.AddActorWorldOffset(Move);
            break;
        }
        // Sweeps starting a fraction inside a ramp report a zero-time hit even
        // when walking away. Resolve it horizontally, keeping the jump arc intact.
        const FVector Normal = Hit.Normal.GetSafeNormal2D();
        if (Normal.IsNearlyZero()) break;
        constexpr double Gap = 1.; // cm, independent of speed and frame rate
        const double Into = -Move.Dot(Normal);
        if (Hit.bStartPenetrating || Into <= 0.)
        {
            // Bound corrections on nearly horizontal triangles. Retry the original
            // movement so a separating or tangential input is never projected away.
            const double Depth = Hit.PenetrationDepth / Hit.Normal.Size2D();
            Car.AddActorWorldOffset(Normal * (FMath::Min(Depth, 8.) + Gap));
            continue;
        }
        const double Travel = FMath::Max(0., Hit.Time - Gap / Into);
        Car.AddActorWorldOffset(Move * Travel);
        // Only discard the inward component. Keep the whole tangential step.
        Velocity = FVector::VectorPlaneProject(Velocity, Normal);
        Move = FVector::VectorPlaneProject(Move * (1.-Travel), Normal);
    }
    if (Airborne)
    {
        Height = FMath::Max(0., Height + (VerticalSpeed - .5 * Gravity * Delta) * Delta);
        VerticalSpeed -= Gravity * Delta;
        FVector Position = Car.GetActorLocation();
        Position.Z = Ground + Height;
        Car.SetActorLocation(Position);
        if (Height == 0)
        {
            VerticalSpeed = 0;
            Landing = 1;
            Audio.Clank.Store(.9f);
        }
        Gait = FMath::FInterpTo(Gait, 0., Delta, 10.);
        return;
    }

    const double Distance = FVector::Dist2D(Start,Car.GetActorLocation());
    const double ActualSpeed = Distance / FMath::Max(.0001f, Delta);
    Run = FMath::FInterpTo(Run, FMath::SmoothStep(WalkSpeed, SprintSpeed, ActualSpeed), Delta, 14.);
    Gait = FMath::FInterpTo(Gait, FMath::Clamp(ActualSpeed / WalkSpeed,0.,1.), Delta, 16.);
    const double Previous = Stride;
    // A longer stride caps cadence while the powered legs are sprinting.
    Stride = FMath::Fmod(Stride + Distance / FMath::Max(124., ActualSpeed / 3.5), 1.);
    if ((Previous < .5) != (Stride < .5)) Audio.Clank.Store(.48f + .16f * Run);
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

void APaddleCar::StepWalker(PaddlePhysics::FBody& Body, double Delta)
{
    const bool Walking = FormStep == WalkStep;
    bBoostActive = bBoosting = bJumping = bFlipping = false;
    WheelContacts = 0;
    const bool Jump = StepControls.JumpPresses > JumpPressesUsed;
    JumpPressesUsed = StepControls.JumpPresses;
    FVector Speed(Body.V());
    const bool Grounded = (FVector(Body.X()).Z < Ground + 4. || (bWorldContact && WorldContactNormal.Z > .7))
        && Speed.Z < 55;
    bWorldContact = false;
    bOnGround = Grounded;
    const FVector Wish = Walking ? FVector(StepControls.Throttle, StepControls.Steering, 0).GetClampedToMaxSize(1) : FVector::ZeroVector;
    const bool Sprint = Walking && StepControls.bBoost;
    if (Grounded || !Wish.IsNearlyZero())
    {
        const double Acceleration = !Grounded ? 950. : Sprint || Speed.Size2D() > WalkSpeed ? 4900. : 2300.;
        const FVector Desired = Wish * (Sprint ? SprintSpeed : WalkSpeed);
        const FVector Move = FMath::VInterpConstantTo(FVector(Speed.X,Speed.Y,0), Desired, Delta, Acceleration);
        Speed.X = Move.X;
        Speed.Y = Move.Y;
    }
    if (Walking && Grounded && Jump)
    {
        Speed.Z = TakeoffSpeed;
        CourtAudio->Inputs->Jump.Store(.85f);
    }
    if (!Grounded || Speed.Z > 0) Speed.Z -= (Gravity + PaddlePhysics::GravityZ) * Delta;
    double Yaw = FQuat(Body.R()).Rotator().Yaw;
    if (Speed.Size2D() > 5)
        Yaw = FMath::FixedTurn(Yaw, Speed.Rotation().Yaw, Delta * 580.);
    Body.SetR(FRotator(0,Yaw,0).Quaternion());
    Body.SetW(FVector::ZeroVector);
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
    const double OldHeight = Height;
    Height = FMath::Max(0., Car.GetActorLocation().Z - Ground - 1.);
    Landing = OldHeight > 0 && Height == 0 ? 1. : FMath::Max(0., Landing - Delta * 5.);
    const double Speed = Form == EForm::Walking && Height < 3. ? Car.GetVelocity().Size2D() : 0.;
    Run = FMath::FInterpTo(Run, FMath::SmoothStep(WalkSpeed, SprintSpeed, Speed), Delta, 14.);
    Gait = FMath::FInterpTo(Gait, FMath::Clamp(Speed / WalkSpeed,0.,1.), Delta, 16.);
    const double Old = Stride;
    Stride = FMath::Fmod(Stride + Speed * Delta / FMath::Max(124., Speed / 3.5), 1.);
    if ((Old < .5) != (Stride < .5)) Audio.Clank.Store(.48f + .16f * Run);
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
    const FVector Target = Car.GetViewPose().GetLocation() + FVector(0,0,94-Ground-.18*Height);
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
    const double Length = BoomLength + 35.*Run;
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
    View.FOV = FMath::Lerp(double(View.FOV),88.+6.*Run,Blend);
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
    FRotator Aim = FreeAim;
    if (Lock > 0.)
        Aim += ((Car.LastBallPosition-View.Location).Rotation()-Aim).GetNormalized()*Lock;
    View.Rotation += (Aim-View.Rotation).GetNormalized()*Blend;
}

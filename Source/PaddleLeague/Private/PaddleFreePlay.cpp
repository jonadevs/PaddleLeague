#include "PaddleFreePlay.h"

#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"

namespace PaddleFreePlay
{
    TConstArrayView<FShortcut> Shortcuts()
    {
        static const FShortcut Keys[] = {
            {EAction::Possession, EKeys::One, EKeys::Gamepad_DPad_Down, TEXT("D-pad down"), TEXT("Take possession")},
            {EAction::Dribble, EKeys::Two, EKeys::Gamepad_DPad_Up, TEXT("D-pad up"), TEXT("Start dribble")},
            {EAction::Pass, EKeys::Three, EKeys::Gamepad_DPad_Left, TEXT("D-pad left"), TEXT("Pass ball")},
            {EAction::Launch, EKeys::Four, EKeys::Gamepad_DPad_Right, TEXT("D-pad right"), TEXT("Launch ball")},
            {EAction::Defend, EKeys::Five, EKeys::Gamepad_FaceButton_Right, TEXT("B / Circle"), TEXT("Defend shot")}
        };
        return Keys;
    }

    // Only the two placements move the ball instantly. Check the path as well as the
    // destination so a bumper against a thin wall can't place the ball outside it.
    static bool CanPlace(const APaddleCar& Car, const FVector& Target)
    {
        const FCollisionObjectQueryParams Court(ECC_WorldStatic);
        const UWorld* World = Car.GetWorld();
        return !APaddleGameMode::IsBallScored(Target)
            && !World->LineTraceTestByObjectType(Car.GetActorLocation(), Target, Court)
            && !World->OverlapAnyTestByObjectType(Target, FQuat::Identity, Court,
                FCollisionShape::MakeSphere(APaddleBall::Radius));
    }

    static void Place(APaddleBall& Ball, const APaddleCar& Car, bool bDribble)
    {
        const FVector Origin = Car.GetActorLocation();
        const FVector Up = Car.GetActorUpVector();
        const FVector Forward = Car.GetActorForwardVector();
        const FVector Carry = Origin + Forward * 12.0 + Up * (Car.BodyExtent().Z + APaddleBall::Radius + 1.0);
        FVector Ahead = Origin + Forward * (Car.BodyExtent().X + APaddleBall::Radius + 40.0)
            + Up * (APaddleGameMode::BallStart.Z - Car.BodyRideHeight());
        Ahead.Z = FMath::Max(Ahead.Z, APaddleGameMode::BallStart.Z);

        // Fall back to the other setup if a wall, bank or ceiling blocks the first.
        for (const FVector& Target : {bDribble ? Carry : Ahead, bDribble ? Ahead : Carry})
        {
            if (!CanPlace(Car, Target)) continue;
            Ball.ResetTo(Target);
            Ball.Launch(Car.GetVelocity());
            return;
        }
    }

    // Aim for a reachable height at arrival. Compensate for gravity and the ball's
    // linear drag over the flight, then leave all bounces and touches to Chaos.
    static FVector Aim(const FVector& Delta, double Speed)
    {
        const double Time = FMath::Max(0.20, Delta.Size() / Speed);
        const double Damping = APaddleBall::LinearDamping;
        const double Travel = (1.0 - FMath::Exp(-Damping * Time)) / Damping;
        const double Drop = PaddlePhysics::GravityZ * (Time - Travel) / Damping;
        return (Delta - FVector(0, 0, Drop)) / Travel;
    }

    static void Apply(EAction Action, APaddleBall& Ball, const APaddleCar& Car, EPaddleMap Map)
    {
        const FVector From = Ball.GetActorLocation();
        const FVector ToCar = Car.GetActorLocation() - From;
        switch (Action)
        {
        case EAction::Possession:
        case EAction::Dribble:
            Place(Ball, Car, Action == EAction::Dribble);
            break;
        case EAction::Pass:
        {
            // Shorten the lead as the car closes in, so even at top speed the
            // pass travels toward the driver. Limit prediction through turns.
            constexpr double Speed = 2200.0;
            const FVector Velocity = Car.GetVelocity();
            const double ClosingSpeed = Speed - Velocity.Dot(ToCar.GetSafeNormal2D());
            const double Lead = FMath::Min(0.45, ToCar.Size2D() / FMath::Max(ClosingSpeed, 1.0));
            FVector Target = Car.GetActorLocation() + Velocity * Lead;
            Target.Z = FMath::Max(Target.Z, 0.0) + APaddleBall::Radius;
            Ball.Launch(Aim(Target - From, Speed));
            break;
        }
        case EAction::Launch:
        {
            FVector Away = -ToCar.GetSafeNormal2D();
            if (ToCar.Size2D() < APaddleBall::Radius) Away = Car.GetActorForwardVector().GetSafeNormal2D();
            const double Approach = FMath::Max(0.0, Car.GetVelocity().Dot(Away));
            Ball.Launch(Away * (Approach + 700.0) + FVector::UpVector * 1400.0);
            break;
        }
        case EAction::Defend:
        {
            // At midfield break the tie toward the goal on the player's side.
            const double Side = (From.X == 0.0 ? Car.GetActorLocation().X : From.X) < 0.0 ? -1.0 : 1.0;
            const auto Opening = APaddleArena::GoalAt(Map, From.Y == 0. ? Car.GetActorLocation().Y : From.Y);
            const FVector Goal(Side * APaddleArena::GoalLine, Opening.CenterY, Opening.Base + APaddleArena::GoalHeight * 0.45);
            Ball.Launch(Aim(Goal - From, 2800.0));
            break;
        }
        }
    }

    bool HandlePress(APaddlePlayerController& Player, const FKey& Key)
    {
        const FShortcut* Shortcut = Shortcuts().FindByPredicate([&](const FShortcut& Entry)
        {
            return Key == Entry.Keyboard || Key == Entry.Pad;
        });
        if (!Shortcut || Player.IsBoundToControl(Key)) return false;

        UWorld* World = Player.GetWorld();
        auto* Game = World->GetAuthGameMode<APaddleGameMode>();
        auto* Car = Cast<APaddleCar>(Player.GetPawn());
        // A LAN lobby also uses the training phase while waiting for an opponent.
        if (!Game || Game->IsLan() || Game->InGuidedPractice() || Game->IsDuel() || World->IsPaused() || !Car || Car->IsShiftActive() || !IsValid(Game->GetBall()))
            return false;
        // Start the requested play from the reset so the timer cannot interrupt it.
        if (Game->IsFreePlayGoalPending()) Game->ResetPractice(*Car);
        Apply(Shortcut->Action, *Game->GetBall(), *Car, Game->GetArena()->GetMap());
        return true;
    }
}

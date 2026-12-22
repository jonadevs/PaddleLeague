#include "PaddleWarmup.h"

#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddleMatchStep.h"
#include "PaddlePhysics.h"
#include "PaddlePlayerController.h"

bool FPaddleWarmup::Allowed(const FPaddleLobby& Lobby, EDuelPhase Phase, bool bMatchHeld)
{
    return Lobby.bWarmup && Phase == EDuelPhase::Training && !Lobby.bResuming && !Lobby.bAdvancing && !bMatchHeld;
}

bool FPaddleWarmup::Update(bool bAllowed, bool bAnyoneDriving)
{
    if (!bAllowed || !bAnyoneDriving)
    {
        *this = {};
        if (bAllowed) State = EPaddleWarmup::Open;
        return false;
    }
    if (IsRunning()) return false;
    State = EPaddleWarmup::Live;
    return true;
}

bool FPaddleWarmup::StepBall(bool bScored, bool bBlue, bool bOutside)
{
    if (State == EPaddleWarmup::Goal)
    {
        if (--GoalSteps > 0) return false;
        State = EPaddleWarmup::Live;
        return true;
    }
    if (State != EPaddleWarmup::Live) return false;
    if (!bScored) return bOutside;
    State = EPaddleWarmup::Goal;
    bBlueScored = bBlue;
    GoalSteps = PaddlePhysics::StepsFor(GoalSeconds);
    return false;
}

void APaddleGameMode::UpdateWarmup(APaddleLanState& State)
{
    // Team practice runs offline on the same lobby. Nobody is on the way there, so it has no warm-up.
    const bool bHeld = MatchTracker.Stats.MatchId.IsValid() || bResumeResults || BlueGoals || OrangeGoals ||
        State.Series.Blue || State.Series.Orange;
    const bool bAllowed = GetNetMode() == NM_ListenServer && FPaddleWarmup::Allowed(State.Lobby, Phase, bHeld);
    const EPaddleWarmup Before = State.Warmup.State;
    if (!bAllowed)
    {
        State.Lobby.ParkDrivers();
        // The next warm-up begins with a fresh court.
        PlaceWarmup();
    }
    if (Warmup.Update(bAllowed, State.Lobby.Driving() > 0))
    {
        // It may have rolled into a goal while everyone was in the lobby panel.
        bWarmupBall = true;
        UE_LOG(LogTemp, Display, TEXT("Lobby warm-up started"));
    }
    // Not tied to bLoaded: every join and setting asks for that again, and nobody should lose the wheel over it.
    WarmupDrivers = 0;
    for (int32 I = 0; I < State.Lobby.Players.Num() && I < UE_ARRAY_COUNT(Drivers); ++I)
        if (State.Lobby.Players[I].bDriving) WarmupDrivers |= 1 << I;
    State.Warmup = Warmup;
    State.ApplyBoostRule();
    if (State.Warmup.State != Before) State.ForceNetUpdate();
}

void APaddleGameMode::PlaceWarmup(int32 Seat)
{
    if (Seat != INDEX_NONE)
    {
        WarmupPlaces |= 1 << Seat;
        return;
    }
    WarmupPlaces = 0xF;
    bWarmupBall = true;
}

void APaddleGameMode::StepWarmup(const FPaddleBodies& Bodies)
{
    auto* Lan = GetGameState<APaddleLanState>();
    if (!Lan || !Arena) return;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Bodies.Cars); ++I)
    {
        APaddleCar* Car = Bodies.Cars[I];
        if (!Car) continue;
        if (!(WarmupPlaces & (1 << I)))
        {
            StepRespawn(*Car);
            continue;
        }
        // The spots by the team's own goal: out of the way of anyone who stays in the lobby panel, and of a bot.
        FTransform Spot;
        for (const int32 Index : {0, 2, 1, 3})
        {
            Spot = RespawnPlacement(Index, Car->IsOrange());
            bool bFree = true;
            for (int32 J = 0; J < UE_ARRAY_COUNT(Bodies.Cars); ++J)
            {
                const auto* Other = Bodies.Cars[J];
                // A car still waiting for its own place leaves the spot it is on.
                if (Other && Other != Car && !Other->IsOut() && !(WarmupPlaces & (1 << J)) &&
                    FVector::DistSquared2D(Spot.GetLocation(), Other->GetStepBody()->X()) < FMath::Square(200.)) bFree = false;
            }
            if (bFree) break;
        }
        Car->PlaceInStep(Spot);
        WarmupPlaces &= ~(1 << I);
        Lan->CarPlaced(I);
    }
    const PaddlePhysics::FBody* Body = Bodies.Ball ? Bodies.Ball->GetStepBody() : nullptr;
    if (!Body) return;
    const FVector Where = Body->X();
    const bool bScored = !bWarmupBall && IsBallScored(Where, Arena->GetMap());
    const bool bWasLive = Warmup.State == EPaddleWarmup::Live;
    if (Warmup.StepBall(bScored, Where.X > 0., IsOutsideArena(Where))) bWarmupBall = true;
    // The usual cheer. Score, clock, statistics, Career, replays and Reshuffle's obstacles stay as they are.
    if (bWasLive && Warmup.State == EPaddleWarmup::Goal && IsValid(Drivers[0])) Drivers[0]->PlayGoal();
    if (!bWarmupBall) return;
    bWarmupBall = false;
    FVector Start = BallStart;
    for (const auto* Car : Bodies.Cars)
        if (Car && !Car->IsOut() && FVector::DistSquared2D(Start, Car->GetStepBody()->X()) < FMath::Square(300.)) Start.Z = 700.;
    Bodies.Ball->ResetInStep(Start);
    Lan->BallPlaced();
}

bool APaddleLanState::OnPitch(int32 Seat) const
{
    return Score.Phase == EDuelPhase::Training && Warmup.IsOffered() && Lobby.Human(Seat) && Lobby.Players[Seat].bDriving;
}

void APaddleLanState::ApplyBoostRule()
{
    const bool bUnlimited = Lobby.bUnlimited || Warmup.IsRunning();
    for (const auto& Car : Cars)
        if (IsValid(Car)) Car->SetFreePlayBoost(bUnlimited);
}

FKey APaddlePlayerController::WarmupReadyKey(bool bPad) const
{
    // The practice reset does nothing online, so its key may ready up. Any other bound control keeps its key.
    const auto Free = [this](const FKey& Key)
    {
        if (!Key.IsGamepadKey()) return !IsBoundToControl(Key);
        for (int32 I = 0; I < Bindings.Num(); ++I)
            if (Bindings[I] == Key && I % ControlCount != int32(EPaddleControl::ResetPractice)) return false;
        return true;
    };
    const FKey Pads[] = {EKeys::Gamepad_Special_Left, EKeys::Gamepad_FaceButton_Right};
    const FKey Keys[] = {EKeys::Enter, EKeys::BackSpace};
    for (const FKey& Key : bPad ? Pads : Keys)
        if (Free(Key)) return Key;
    return EKeys::Invalid;
}

bool APaddlePlayerController::HandleWarmupInput(const FKey& Key)
{
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    const int32 Seat = State ? State->LocalSeat() : INDEX_NONE;
    if (!State || !State->OnPitch(Seat)) return false;
    if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right)
    {
        ServerLobbyAction(EPaddleLobbyAction::Park, State->Lobby.Revision, {});
        return true;
    }
    if (Key != WarmupReadyKey(Key.IsGamepadKey())) return false;
    PlayMenuConfirm();
    ServerLobbyAction(State->Lobby.Players[Seat].bReady ? EPaddleLobbyAction::Unready : EPaddleLobbyAction::Ready,
        State->Lobby.Revision, {});
    return true;
}

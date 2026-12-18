#include "PaddleCinema.h"
#include "Camera/CameraTypes.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"

void FPaddleCinema::Restore()
{
    for (auto& Driver : Staged)
    {
        if (auto* Car = Driver.Get())
            Car->GetPresentationRoot()->SetRelativeLocationAndRotation(FVector::ZeroVector,FQuat::Identity);
        Driver.Reset();
    }
    Shot = EShot::None;
    Team = Mvp = 0;
}

void FPaddleCinema::Reset()
{
    if (Active()) Restore();
    *this = {};
}

void FPaddleCinema::Skip(APaddlePlayerController& Player)
{
    if (Shot==EShot::Victory) bFinished = true;
    else if (Active())
    {
        bSkipIntro = true;
        if (auto* Game = Player.GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->SkipIntroduction();
    }
    Restore();
}

bool FPaddleCinema::Camera(FMinimalViewInfo& View) const
{
    if (!Active()) return false;
    View.Location = Eye;
    View.Rotation = (Focus-Eye).Rotation();
    View.FOV = Lens;
    return true;
}

void FPaddleCinema::Update(APaddlePlayerController& Player, double Delta)
{
    auto* World = Player.GetWorld();
    auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    auto* Lan = World->GetGameState<APaddleLanState>();
    auto* Style = PaddleLan::LocalStyle(World);
    if ((!Game && !Lan) || !Style || !Supports(Style->GetStyle()) || Player.InLobby())
        return Reset();

    FPaddleScore Score;
    if (Lan) Score = Lan->Score;
    else Score.Capture(*Game);
    if (Score.Phase==EDuelPhase::Training) return Reset();
    if (Match!=Score.Stats.MatchId || Venue!=Style->GetStyle())
    {
        Reset();
        Match = Score.Stats.MatchId;
        Venue = Style->GetStyle();
    }
    bOvertime = Score.bOvertime && (Score.Phase==EDuelPhase::Countdown ||
        Score.Phase==EDuelPhase::Kickoff || Score.Phase==EDuelPhase::Playing);
    const bool Opening = Score.Phase==EDuelPhase::Countdown && Score.PhaseTime>Countdown && !bSkipIntro;
    const bool Winner = Score.Phase==EDuelPhase::Finished && Score.Blue!=Score.Orange && !bFinished;
    if (!Opening && !Winner)
    {
        if (Active()) Restore();
        return;
    }

    EShot Next = EShot::Victory;
    if (Opening)
    {
        const double Host = FMath::Max(0.,Intro+Countdown-Score.PhaseTime);
        Elapsed = Lan && Active() ? FMath::Clamp(Elapsed+Delta,Host,Host+.033) : Host;
        Next = Elapsed<Sweep ? EShot::Venue : Elapsed<Sweep+Lineup ? EShot::Blue : EShot::Orange;
        Progress = Next==EShot::Venue ? Elapsed/Sweep :
            FMath::Clamp((Elapsed-Sweep-(Next==EShot::Orange ? Lineup : 0.))/Lineup,0.,1.);
    }
    else
    {
        if (Shot!=EShot::Victory) FinishTime = World->GetTimeSeconds();
        Progress = (World->GetTimeSeconds()-FinishTime)/Final;
        if (Progress>=1.) return Skip(Player);
    }
    if (Shot!=Next) Restore();
    Shot = Next;
    const double Ease = FMath::SmoothStep(0.,1.,Progress);
    if (Shot==EShot::Venue)
    {
        // Cross the centre line high enough to clear the Reshuffle pieces.
        // Leave sky above the dishes, or push in on the studio meter wall.
        const bool Night = Venue==EPaddleVisualStyle::Totality;
        const double Side = Night ? -1. : 1.;
        Eye = FVector(-3470.+2950.*Ease, Side*(2390.-2930.*Ease), 1710.-1100.*Ease);
        Focus = Night ? FVector(6400.,-610.+1450.*Ease,1580.+330.*Ease) : FVector(6700.,0.,770.+490.*Ease);
        Lens = float(88.-17.*Ease);
        return;
    }

    // Only the cosmetic root moves. The ball, chassis, spawn choices and
    // recorded replay transforms remain in the authoritative simulation.
    bOrange = Winner ? Score.Orange>Score.Blue : Shot==EShot::Orange;
    const int32 Count = Lan ? Lan->Lobby.Capacity() : 2;
    Team = 0;
    for (int32 I=0; I<Count; ++I)
    {
        if (Lan && !Lan->Lobby.Occupied(I)) continue;
        if ((Lan ? Lan->Lobby.Players[I].bOrange : I==1)==bOrange) Team |= 1<<I;
    }
    Mvp = Winner ? Score.Stats.MvpMask(Team) : 0;
    const bool Pair = (Team & (Team-1))!=0;
    const FVector Mark(1390.,-420.,APaddleCar::RestMassHeight);
    const double Side = bOrange ? -1. : 1.;
    int32 Slot = 0;
    for (int32 I=0; I<Count; ++I)
    {
        if (!(Team & (1<<I))) continue;
        const double Lane = Pair ? (Slot++ ? 1. : -1.) : 0.;
        auto* Car = Lan ? Lan->Cars[I].Get() : I ? Game->GetRivalCar() : Player.GetPawn<APaddleCar>();
        if (!IsValid(Car)) continue;
        Staged[I] = Car;
        const FVector Position = Mark+FVector(Pair && (Mvp & (1<<I)) ? -26. : 0.,Lane*102.,0.);
        const auto Pose = APaddleCar::PlacementFor(Position,180.+(Pair ? Lane*32. : Side*44.));
        Car->GetPresentationRoot()->SetWorldLocationAndRotation(Pose.GetLocation(),Pose.GetRotation());
    }
    const double Arc = Side*(Winner ? -.47+.94*Ease : -.25+.51*Ease);
    const double Range = (Pair ? 448. : 265.)*(1.-.14*Ease);
    Eye = Mark+FVector(-Range*FMath::Cos(Arc),Range*FMath::Sin(Arc), (Pair ? 97. : 58.)-39.*Ease);
    // Frame the wheels above the lower third, including the nearer car in doubles.
    Focus = Mark+FVector(0.,Pair ? 0. : -Side*9.,Pair ? -16. : -5.);
    Lens = Pair ? 56.f : 48.f;
}

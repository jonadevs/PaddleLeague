#include "PaddleControlsHUD.h"
#include "PaddleChampionship.h"
#include "PaddleRivals.h"

#include "Components/SceneComponent.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCareer.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddleTeam.h"
#include "PaddlePhysics.h"
#include "PaddlePlayerController.h"
#include "SPaddlePlayOverlay.h"

void FPaddleMatchHUD::UpdateNotice(const APaddleCar* Car, const APaddleCar* Rival, double Now)
{
    ENotice Next = ENotice::None;
    switch (Score.Phase)
    {
    case EDuelPhase::Countdown:
        Next = ENotice::Countdown;
        Message = FString::Printf(TEXT("%s   %d"), Score.bOvertime ? TEXT("OVERTIME") : TEXT("KICKOFF"),
            FMath::Max(1, FMath::CeilToInt(Score.PhaseTime)));
        break;
    case EDuelPhase::Kickoff:
        Next = ENotice::Go;
        Message = TEXT("GO!");
        break;
    case EDuelPhase::Goal:
        Next = ENotice::Goal;
        if (Score.Stats.Scorer == INDEX_NONE)
            Message = Score.bBlueScored ? TEXT("BLUE SCORED") : TEXT("ORANGE SCORED");
        else if (Score.Stats.Scorer == LocalSeat) Message = TEXT("YOU SCORED!");
        else Message = Names[Score.Stats.Scorer] + TEXT(" SCORED!");
        break;
    case EDuelPhase::Playing:
        if (Car && Car->IsOut())
        {
            Next = ENotice::Return;
            Message = FString::Printf(TEXT("RETURN IN %.1f"), Car->GetRespawnDelay());
        }
        else if (Rival && Rival->IsOut())
        {
            Next = ENotice::Out;
            Message = bOnline ? TEXT("OPPONENT OUT") : TEXT("BOT OUT");
        }
        else if (Score.bOvertime)
        {
            Next = ENotice::Overtime;
            Message = TEXT("NEXT GOAL WINS");
        }
        else if (Score.Clock <= 0)
        {
            Next = ENotice::LastBall;
            Message = TEXT("LAST BALL");
        }
        break;
    default: break;
    }

    // Animate changes of state, not the digits of a running timer.
    if (Next == ENotice::None)
    {
        if (!bFadingOut) ChangedAt = Now;
        bFadingOut = true;
        Opacity = FMath::Max(0.f, 1.f - float(Now - ChangedAt) / .12f);
        return;
    }
    if (bFadingOut || Notice != Next) ChangedAt = Now;
    Notice = Next;
    bFadingOut = false;
    const float T = FMath::Clamp(float(Now - ChangedAt) / .14f, 0.f, 1.f);
    Opacity = .55f + .45f * T;
    if (Notice == ENotice::Goal || Notice == ENotice::Countdown)
        Opacity *= FMath::Clamp(Score.PhaseTime / .12f, 0.f, 1.f);
}

void APaddleControlsHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* Player = Cast<APaddlePlayerController>(GetOwningPlayerController());
    if (!Canvas || !Player || Canvas->ClipX <= 0 || Canvas->ClipY <= 0) return;
    if (!Overlay)
    {
        UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
        if (!Viewport) return;
        OverlayViewport = Viewport;
        Overlay = SNew(SPaddlePlayOverlay).Player(Player).Visibility(EVisibility::HitTestInvisible);
        Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 1);
    }

    const auto* Car = Cast<APaddleCar>(Player->GetPawn());
    const bool bResults = Player->ShowingResults();
    Overlay->SetVisibility(bResults ? EVisibility::Visible : EVisibility::HitTestInvisible);
    Overlay->UpdateBallCam(Car && Car->IsBallCameraActive(), GetWorld()->GetTimeSeconds());
    auto& Match = Overlay->Match;
    // Let progress settle into place as the winner's shot ends. The action
    // list and its hit targets are live from the first frame.
    Match.RecapReveal = bResults ? FMath::Min(1.f, Match.RecapReveal + GetWorld()->GetDeltaSeconds() / .16f) : 0.f;
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (Player->IsHome() || Player->InLobby() || (!Lan && (!Game || !Game->IsDuel())))
    {
        if (Match.Score.Phase != EDuelPhase::Training) Match = {};
        return;
    }
    if (Lan) Match.Score = Lan->Score;
    else Match.Score.Capture(*Game);

    const int32 Local = Lan ? Lan->SeatOf(Car) : INDEX_NONE;
    const uint8 Seat = Local == INDEX_NONE ? 0 : 1 << Local;
    Match.bDoubles = Lan && Lan->Lobby.bDoubles;
    Match.Drivers = Lan ? Lan->Lobby.Capacity() : 2;
    Match.BestOf = Lan ? Lan->Lobby.BestOf : 1;
    if (Match.BestOf > 1)
    {
        Match.Series = Lan->Series;
        Match.bArenaVote = Lan->Lobby.Rotation == EPaddleRotation::Vote;
    }
    Match.Voters = Lan ? Lan->Lobby.Humans() : 1;
    Match.LocalSeat = Lan ? Local : 0;
    Match.OrangeSeats = 0;
    const auto* Opponent = Player->ChampionshipRival();
    Match.RivalName = Opponent ? Opponent->Name : TEXT("");
    Match.ChampionshipRound = Opponent ? Player->GetChampionship()->MatchRound() + 1 : 0;
    if (Opponent && Match.Score.Phase == EDuelPhase::Finished)
        Match.RoundSummary = Player->GetChampionship()->RoundSummary();
    for (int32 I = 0; I < Match.Drivers; ++I)
    {
        // A newly opened room can have a capacity of four and just the host.
        if (Lan && !Lan->Lobby.Occupied(I))
        {
            Match.Names[I] = TEXT("...");
            continue;
        }
        Match.Names[I] = Lan ? Lan->Lobby.Players[I].Name : I == 0 ? TEXT("YOU") :
            Opponent ? Opponent->Name : PaddleBotName(Player->GetBotLevel());
        if (Lan ? Lan->Lobby.Players[I].bOrange : I == 1) Match.OrangeSeats |= 1 << I;
    }
    if (!Lan && (Player->Cinema.Active() || Match.Score.Phase == EDuelPhase::Finished))
        Match.Names[0] = Player->GetCareer()->Current().Name;
    Match.bOnline = Lan != nullptr;
    Match.bOrange = Lan && Car && Car->IsOrange();
    Match.bVotedRematch = Lan && (Lan->RematchVotes & Seat);
    Match.bVotedLobby = Lan && (Lan->LobbyVotes & Seat);
    const APaddleCar* Rival = Lan ? nullptr : Game->GetBot();
    Match.Tags.Reset();
    Match.Teammate = {};
    const int32 Partner = Lan ? PaddleTeam::Partner(Lan->Lobby,Local) : INDEX_NONE;
    for (int32 I = 0; I < (Lan ? Lan->Lobby.Capacity() : 1); ++I)
    {
        const auto* Other = Lan ? Lan->Cars[I].Get() : Rival;
        if (!IsValid(Other) || Other == Car) continue;
        if (I == Partner && (Match.Score.Phase == EDuelPhase::Countdown ||
            Match.Score.Phase == EDuelPhase::Kickoff || Match.Score.Phase == EDuelPhase::Playing))
        {
            // Use the last authoritative frame even while a remote car is hidden for respawn.
            auto& Mate = Match.Teammate;
            const auto& Frame = Lan->LatestFrame().Cars[I];
            Mate.Seat = I;
            Mate.Boost = FMath::Clamp(FMath::RoundToInt(Frame.Boost * .01), 0, 100);
            Mate.bUnlimited = Lan->Lobby.bUnlimited;
            Mate.Respawn = FMath::CeilToInt(Frame.Respawn * PaddlePhysics::StepSeconds);
            if (!Mate.Respawn && Player->GetPreferences().bTeamDirection)
            {
                const FVector Location = Other->GetSkinRoot()->GetComponentLocation();
                const FVector Screen = Project(Location);
                FVector Camera;
                FRotator Rotation;
                Player->GetPlayerViewPoint(Camera, Rotation);
                if (Rotation.Vector().Dot(Location - Camera) <= 0 || Screen.X < 0 || Screen.X >= Canvas->ClipX ||
                    Screen.Y < 0 || Screen.Y >= Canvas->ClipY)
                    Mate.Bearing = PaddleTeam::Bearing(Location - Car->GetSkinRoot()->GetComponentLocation(), Rotation);
            }
        }
        if (Other->IsOrange() != Match.bOrange && Other->IsOut()) Rival = Other;
        if (Other->IsHidden() || Match.Score.Phase == EDuelPhase::Finished) continue;
        const FVector Centre = Other->GetSkinRoot()->GetComponentLocation();
        FVector Tag = Project(Centre + FVector(0, 0, 162));
        const auto InView = [this](const FVector& Point)
        {
            return Point.Z > 0 && Point.X >= 0 && Point.X < Canvas->ClipX && Point.Y >= 0 && Point.Y < Canvas->ClipY;
        };
        // At the top edge the anchor above a visible car can be outside the viewport.
        if (!InView(Tag)) Tag = Project(Centre);
        if (InView(Tag))
        {
            const FString Name = Lan && Lan->Lobby.Occupied(I) ? Lan->Lobby.Players[I].Name : Opponent ? Opponent->Name : TEXT("BOT");
            FVector Camera;
            FRotator Rotation;
            Player->GetPlayerViewPoint(Camera, Rotation);
            Match.Tags.Add({FVector2f(Tag.X / Canvas->ClipX, Tag.Y / Canvas->ClipY), Name, Other->IsOrange(),
                float(FVector::Dist(Camera, Centre))});
        }
    }
    Match.UpdateNotice(Car, Rival, GetWorld()->GetTimeSeconds());
    if (!Match.Tags.IsEmpty())
    {
        // A distant car can line up exactly with the ball in chase view.
        Match.BallRadius = 0;
        Match.BallDistance = MAX_flt;
        if (const APaddleBall* Ball = Lan ? Lan->Ball.Get() : Game->GetBall())
        {
            const FVector Center = Ball->GetSkinRoot()->GetComponentLocation();
            const FVector Screen = Project(Center);
            if (Screen.Z > 0)
            {
                FVector Camera;
                FRotator Rotation;
                Player->GetPlayerViewPoint(Camera, Rotation);
                const FVector Edge = Project(Center + Rotation.RotateVector(FVector::RightVector) * APaddleBall::Radius);
                Match.BallPosition = FVector2f(Screen.X / Canvas->ClipX, Screen.Y / Canvas->ClipY);
                Match.BallRadius = FVector::Dist2D(Screen,Edge) / Canvas->ClipX;
                Match.BallDistance = float(FVector::Dist(Camera, Center));
            }
        }
    }
}

void APaddleControlsHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Overlay && OverlayViewport.IsValid()) OverlayViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
    Overlay.Reset();
    Super::EndPlay(Reason);
}

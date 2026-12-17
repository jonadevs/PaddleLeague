#include "PaddleControlsHUD.h"

#include "Components/SceneComponent.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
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
        Message = Score.bBlueScored != bOrange ? TEXT("YOU SCORED!") :
            bOnline ? TEXT("OPPONENT SCORED") : TEXT("BOT SCORED");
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
    Overlay->UpdateBallCam(Car && Car->IsBallCameraActive(), GetWorld()->GetTimeSeconds());
    auto& Match = Overlay->Match;
    const auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (Player->IsHome() || Player->InLobby() || (!Lan && (!Game || !Game->IsDuel())))
    {
        if (Match.Score.Phase != EDuelPhase::Training) Match = {};
        return;
    }
    if (Lan) Match.Score = Lan->Score;
    else Match.Score.Capture(*Game);

    const bool Guest = Lan && Car && Car == Lan->GuestCar;
    const uint8 Seat = Guest ? 2 : 1;
    Match.bOnline = Lan != nullptr;
    Match.bOrange = Lan && Car && Car->IsOrange();
    Match.bVotedRematch = Lan && (Lan->RematchVotes & Seat);
    Match.bVotedLobby = Lan && (Lan->LobbyVotes & Seat);
    const APaddleCar* Rival = Lan ? (Guest ? Lan->HostCar.Get() : Lan->GuestCar.Get()) : Game->GetBot();
    Match.UpdateNotice(Car, Rival, GetWorld()->GetTimeSeconds());
    Match.TagName.Reset();
    if (Rival && !Rival->IsHidden() && Match.Score.Phase != EDuelPhase::Finished)
    {
        const FVector Tag = Project(Rival->GetSkinRoot()->GetComponentLocation() + FVector(0, 0, 162));
        if (Tag.Z > 0 && Tag.X >= 0 && Tag.X < Canvas->ClipX && Tag.Y >= 0 && Tag.Y < Canvas->ClipY)
        {
            Match.TagPosition = FVector2f(Tag.X / Canvas->ClipX, Tag.Y / Canvas->ClipY);
            Match.TagName = Lan && Lan->Lobby.Players.Num() == 2 ? Lan->Lobby.Players[Guest ? 0 : 1].Name :
                Lan ? TEXT("OPP") : TEXT("BOT");
            // A distant car can line up exactly with the ball in chase view.
            Match.BallRadius = 0;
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
                }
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

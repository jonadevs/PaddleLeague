#include "PaddleControlsHUD.h"

#include "Engine/Canvas.h"
#include "Engine/NetConnection.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "SPaddlePlayOverlay.h"
#include "Engine/GameViewportClient.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"

extern ENGINE_API float GAverageFPS;

void APaddleControlsHUD::DrawHUD()
{
    Super::DrawHUD();

    APaddlePlayerController* Player = Cast<APaddlePlayerController>(GetOwningPlayerController());
    if (!Canvas || !Player)
    {
        return;
    }

    const float Scale = FMath::Clamp(FMath::Min(Canvas->ClipX / 790.0f, Canvas->ClipY / 580.0f), 0.1f, 1.25f);
    const FLinearColor Panel(0.018f, 0.039f, 0.068f, 0.91f);
    const FLinearColor Text(0.94f, 0.97f, 0.98f);
    const FLinearColor Cyan(0.29f, 0.84f, 1.0f);
    UFont* Font = GEngine->GetMediumFont();
    const auto Label = [&](const FString& Value, float X, float Y, float Size, const FLinearColor& Color)
    {
        DrawText(Value, Color, X, Y, Font, Size * Scale);
    };

    if (Player->GetPreferences().bShowFPS && (!Player->IsControlsMenuOpen() || Player->IsConfirmingLeave()))
    {
        const float X = Canvas->ClipX - 106.f * Scale;
        DrawRect(Panel, X, 16.f * Scale, 84.f * Scale, 27.f * Scale);
        Label(FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(GAverageFPS)), X + 10.f * Scale, 21.f * Scale, 0.9f, Cyan);
    }
    if (Player->IsHome() || Player->InLobby() || Player->IsControlsMenuOpen()) return;

    const APaddleCar* Car = Cast<APaddleCar>(Player->GetPawn());
    if (Car && Player->GetPreferences().bCenterDot)
    {
        const float X = Canvas->ClipX * 0.5f, Y = Canvas->ClipY * 0.5f;
        DrawRect(Panel, X - 3 * Scale, Y - 3 * Scale, 6 * Scale, 6 * Scale);
        DrawRect(Text, X - 2 * Scale, Y - 2 * Scale, 4 * Scale, 4 * Scale);
    }
    if (!Overlay)
    {
        if (UGameViewportClient* Viewport = Player->GetWorld()->GetGameViewport())
        {
            OverlayViewport = Viewport;
            Overlay = SNew(SPaddlePlayOverlay).Player(Player).Visibility(EVisibility::HitTestInvisible);
            Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 1);
        }
    }
    const APaddleGameMode* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    const auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (Lan && Lan->bShowNetwork)
    {
        const bool bHost = Lan->HasAuthority();
        const auto* Remote = bHost && Lan->GuestCar ? Cast<APlayerController>(Lan->GuestCar->GetController()) : Player;
        const auto* Link = Remote ? Remote->GetNetConnection() : nullptr;
        const auto* State = Lan->GuestCar ? Lan->GuestCar->GetPlayerState() : nullptr;
        const float X = 22.f * Scale;
        const float Y = 68.f * Scale;
        DrawRect(Panel, X, Y, 211.f * Scale, (bHost ? 73.f : 113.f) * Scale);
        auto Row = [&](int32 I, const FString& Value, FLinearColor Color)
        {
            Label(Value, X + 11.f * Scale, Y + (8 + 20 * I) * Scale, .84f, Color);
        };
        Row(0, bHost ? TEXT("NETWORK    /    HOST") : TEXT("NETWORK    /    GUEST"), Cyan);
        if (Link)
        {
            const double Ping = State ? State->GetPingInMilliseconds() : 0.;
            Row(1, FString::Printf(TEXT("Ping  %.0f ms     Jitter  %.0f ms"), Ping, Link->GetAverageJitterInMS()), Text);
            Row(2, FString::Printf(TEXT("Incoming loss  %.1f%%"), 100. * Link->GetInLossPercentage().GetAvgLossPercentage()), Text);
        }
        else Row(1, TEXT("Waiting for connection"), Text);
        if (!bHost)
        {
            Row(3, FString::Printf(TEXT("Last update  %d ms ago"), Lan->UpdateGapMs), Lan->UpdateGapMs >= 250 ? FLinearColor::Yellow : Text);
            Row(4, FString::Printf(TEXT("Car  %.1f cm     Ball  %.1f cm"), Lan->CarCorrectionCm, Lan->BallCorrectionCm), Text);
        }
    }
    const bool bDuel = Lan || (Game && Game->IsDuel());
    if (bDuel)
    {
        const FLinearColor Mint(0.27f, 0.96f, 0.77f);
        const FLinearColor Copper(1.0f, 0.45f, 0.16f);
        const float Mid = Canvas->ClipX * 0.5f;
        const auto Center = [&](const FString& Value, float X, float Y, float Size, const FLinearColor& Color)
        {
            float W, H;
            GetTextSize(Value, W, H, Font, Size * Scale);
            Label(Value, Mid + X * Scale - W * 0.5f, Y * Scale - H * 0.5f, Size, Color);
        };
        const auto Box = [&](float X, float Y, float W, float H, const FLinearColor& Color)
        {
            DrawRect(Color, Mid + X * Scale, Y * Scale, W * Scale, H * Scale);
        };
        FPaddleScore Score;
        if (Lan) Score = Lan->Score;
        else Score.Capture(*Game);
        const bool bOrange = Lan && Car && Car->IsOrange();
        const bool bGuest = Lan && Car == Lan->GuestCar;
        const APaddleCar* Rival = Lan ? (bGuest ? Lan->HostCar.Get() : Lan->GuestCar.Get()) : Game->GetBot();
        const bool bScored = Score.bBlueScored != bOrange;
        const bool bExtra = Score.bOvertime;
        const int32 Seconds = bExtra ? FMath::FloorToInt(Score.Clock) : FMath::CeilToInt(Score.Clock);
        const FString Clock = FString::Printf(TEXT("%s%d:%02d"), bExtra ? TEXT("+") : TEXT(""), Seconds / 60, Seconds % 60);
        Box(-166, 16, 332, 42, Panel);
        Box(-166, 56, 114, 3, Mint);
        Box(52, 56, 114, 3, Copper);
        Center(bOrange ? TEXT("OPP") : TEXT("YOU"), -129, 37, 0.92f, Mint);
        Center(FString::FromInt(Score.Blue), -76, 36, 1.65f, Text);
        Center(Clock, 0, 36, 1.4f, !bExtra && Seconds <= 10 ? Copper : Text);
        Center(FString::FromInt(Score.Orange), 76, 36, 1.65f, Text);
        Center(!Lan ? TEXT("BOT") : bOrange ? TEXT("YOU") : TEXT("OPP"), 129, 37, 0.92f, Copper);

        FString Message;
        FLinearColor Accent = Text;
        switch (Score.Phase)
        {
        case EDuelPhase::Training:
            break;
        case EDuelPhase::Countdown:
            Message = FString::Printf(TEXT("%s   %d"), bExtra ? TEXT("OVERTIME") : TEXT("KICKOFF"),
                FMath::Max(1, FMath::CeilToInt32(Score.PhaseTime)));
            break;
        case EDuelPhase::Kickoff:
            Message = TEXT("GO!");
            Accent = Mint;
            break;
        case EDuelPhase::Goal:
            Message = bScored ? TEXT("YOU SCORED!") : Lan ? TEXT("OPPONENT SCORED") : TEXT("BOT SCORED");
            Accent = Score.bBlueScored ? Mint : Copper;
            break;
        case EDuelPhase::Playing:
            if (Car && Car->IsOut()) Message = FString::Printf(TEXT("RETURN IN %.1f"), Car->GetRespawnDelay());
            else if (Rival && Rival->IsOut()) Message = Lan ? TEXT("OPPONENT OUT") : TEXT("BOT OUT");
            else if (bExtra) Message = TEXT("NEXT GOAL WINS");
            else if (Seconds == 0) Message = TEXT("LAST BALL");
            break;
        case EDuelPhase::Finished:
        {
            const bool bWin = (Score.Blue > Score.Orange) != bOrange;
            Box(-176, 100, 352, 102, Panel);
            Center(bWin ? TEXT("YOU WIN") : Lan ? TEXT("YOU LOSE") : TEXT("BOT WINS"), 0, 128, 1.95f, bWin ? Mint : Copper);
            const uint8 Seat = bGuest ? 2 : 1;
            Center(Lan && (Lan->LobbyVotes & Seat) ? TEXT("Lobby selected, waiting for opponent") :
                Lan && (Lan->RematchVotes & Seat) ? TEXT("Rematch selected, waiting for opponent") :
                TEXT("Enter / A / Cross    Rematch"), 0, 162, 1.0f, Text);
            if (Player->UsesPlayStation())
                Center(Lan ? TEXT("Triangle   Lobby     Square   Leave     Options   Settings") : TEXT("Square    Main Menu      Options    Settings"), 0, 184, 0.85f, Text);
            else Center(Lan ? TEXT("L / Y   Lobby     M / X   Leave     Esc   Settings") : TEXT("M / X    Main Menu      Esc / Menu    Settings"), 0, 184, 0.85f, Text);
            break;
        }
        default: break;
        }
        if (!Message.IsEmpty())
        {
            const float Width = Lan ? 166 : 105;
            Box(-Width, 66, Width * 2, 32, Panel);
            Center(Message, 0, 82, 1.03f, Accent);
        }
        if (Rival && !Rival->IsHidden() && Score.Phase != EDuelPhase::Finished)
        {
            const FVector Tag = Project(Rival->GetSkinRoot()->GetComponentLocation() + FVector(0, 0, 162));
            if (Tag.Z > 0 && Tag.Y > 118 * Scale && Tag.Y < Canvas->ClipY - 30 * Scale)
            {
                DrawRect(Panel, Tag.X - 18 * Scale, Tag.Y - 16 * Scale, 36 * Scale, 16 * Scale);
                DrawRect(bOrange ? Mint : Copper, Tag.X - 18 * Scale, Tag.Y, 36 * Scale, 2 * Scale);
                const FString Name = Lan && Lan->Lobby.Players.Num() == 2 ? Lan->Lobby.Players[bGuest ? 0 : 1].Name : TEXT("BOT");
                float Width, Height;
                GetTextSize(Name, Width, Height, Font, 0.73f * Scale);
                Label(Name, Tag.X - Width * .5f, Tag.Y - 15 * Scale, 0.73f, bOrange ? Mint : Copper);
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

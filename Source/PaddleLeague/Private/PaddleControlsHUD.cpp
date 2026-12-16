#include "PaddleControlsHUD.h"

#include "Engine/Canvas.h"
#include "Engine/NetConnection.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleFreePlay.h"
#include "PaddleLan.h"
#include "PaddleOnline.h"
#include "PaddlePlayerController.h"

extern ENGINE_API float GAverageFPS;

void APaddleControlsHUD::DrawHUD()
{
    Super::DrawHUD();

    const APaddlePlayerController* Player = Cast<APaddlePlayerController>(GetOwningPlayerController());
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
    const bool bBallCamera = Car && Car->IsBallCameraActive();
    const FKey CameraBinding = Player->GetBinding(EPaddleControl::BallCam);
    FString Camera = FString::Printf(TEXT("%s   V"), bBallCamera ? TEXT("Ball cam") : TEXT("Chase cam"));
    if (CameraBinding.IsValid())
    {
        Camera += TEXT(" / ") + APaddlePlayerController::GetBindingLabel(CameraBinding);
    }
    if (Car && Car->IsLookingBack())
    {
        Camera = TEXT("Rear view");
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
    const bool bOnline = Lan && Player->IsPrivateMatch();
    const FString Hint(bOnline ? TEXT("Private    F1 / Menu   Settings    F3   Network") : Lan ? TEXT("LAN    F1 / Menu   Settings    F3   Network") : bDuel ? TEXT("F1 / Menu   Pause") : TEXT("Enter   Play 1v1     F1 / Menu   Settings"));
    float CameraWidth = 0.0f;
    float HintWidth = 0.0f;
    float TextHeight = 0.0f;
    GetTextSize(Camera, CameraWidth, TextHeight, Font, 0.81f * Scale);
    GetTextSize(Hint, HintWidth, TextHeight, Font, 0.81f * Scale);
    const float Left = 22.0f * Scale;
    const float Bottom = Canvas->ClipY - 19.0f * Scale;
    DrawRect(Panel, Left, Bottom - 55.0f * Scale, FMath::Max(CameraWidth, HintWidth) + 24.0f * Scale, 55.0f * Scale);
    Label(Camera, Left + 12.0f * Scale, Bottom - 47.0f * Scale, 0.81f, bBallCamera ? Cyan : Text);
    Label(Hint, Left + 12.0f * Scale, Bottom - 26.0f * Scale, 0.81f, Text);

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
            Center(Lan ? TEXT("L / Y   Lobby     M / X   Leave     F1   Settings") : TEXT("M / X    Main Menu      F1 / Menu    Settings"), 0, 184, 0.85f, Text);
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
    else if (Game)
    {
        const auto Shortcuts = PaddleFreePlay::Shortcuts();
        const float RowHeight = 19.f * Scale;
        const float Column = Player->UsesMenuGamepad() ? 105.f : 34.f;
        DrawRect(Panel, Left, 18.f * Scale, (Column + 117.f) * Scale, Shortcuts.Num() * RowHeight + 14.f * Scale);
        float Y = 25.f * Scale;
        for (const auto& Entry : Shortcuts)
        {
            const bool bPad = Player->UsesMenuGamepad() && !Player->IsBoundToControl(Entry.Pad);
            const bool bCenter = bPad && Entry.Action == PaddleFreePlay::EAction::Possession && Car && Car->HasFreeLookOffset();
            Label(bPad ? FString(Entry.PadLabel) : Entry.Keyboard.GetDisplayName().ToString(), Left + 10.f * Scale, Y, 0.78f, Cyan);
            Label(bCenter ? TEXT("Center view") : Entry.Label, Left + Column * Scale, Y, 0.78f, Text);
            Y += RowHeight;
        }

        const FString Score = FString::Printf(TEXT("Goals  %d"), Game->GetGoalsScored());
        float Width = 0.0f;
        GetTextSize(Score, Width, TextHeight, Font, Scale);
        const float ScoreX = (Canvas->ClipX - Width) * 0.5f;
        DrawRect(Panel, ScoreX - 18.0f * Scale, 18.0f * Scale, Width + 36.0f * Scale, TextHeight + 17.0f * Scale);
        Label(Score, ScoreX, 26.0f * Scale, 1.0f, Text);
        if (Game->IsGoalAnnouncementVisible())
        {
            GetTextSize(TEXT("Goal!"), Width, TextHeight, Font, 1.35f * Scale);
            Label(TEXT("Goal!"), (Canvas->ClipX - Width) * 0.5f, 62.0f * Scale, 1.35f, Cyan);
        }
    }

    if (Car)
    {
        constexpr float MeterWidth = 184.0f;
        constexpr float MeterHeight = 55.0f;
        const float MeterX = Canvas->ClipX - (MeterWidth + 22.0f) * Scale;
        const float MeterY = Bottom - MeterHeight * Scale;
        const float Fill = static_cast<float>(Car->GetBoostCharge() / APaddleCar::MaxBoost);
        const FString Charge = FString::FromInt(FMath::RoundToInt(Car->GetBoostCharge()));
        float ChargeWidth = 0.0f;
        GetTextSize(Charge, ChargeWidth, TextHeight, Font, Scale);
        DrawRect(Panel, MeterX, MeterY, MeterWidth * Scale, MeterHeight * Scale);
        Label(TEXT("Boost"), MeterX + 12.0f * Scale, MeterY + 9.0f * Scale, 0.84f, Text);
        Label(Charge, MeterX + (MeterWidth - 12.0f) * Scale - ChargeWidth, MeterY + 7.0f * Scale, 1.0f, Cyan);
        const float BarWidth = (MeterWidth - 24.0f) * Scale;
        DrawRect(FLinearColor(0.16f, 0.22f, 0.30f), MeterX + 12.0f * Scale, MeterY + 35.0f * Scale, BarWidth, 8.0f * Scale);
        DrawRect(Cyan, MeterX + 12.0f * Scale, MeterY + 35.0f * Scale, BarWidth * Fill, 8.0f * Scale);
        if (Car->IsSupersonic())
        {
            // Two chevrons beside the meter for as long as the supersonic state holds, boost or not.
            const FLinearColor Mint(0.27f, 0.96f, 0.77f);
            const float PanelX = MeterX - 42.0f * Scale;
            DrawRect(Panel, PanelX, MeterY, 34.0f * Scale, MeterHeight * Scale);
            const float Middle = PanelX + 17.0f * Scale;
            for (const float Row : {13.0f, 31.0f})
            {
                const float Y = MeterY + Row * Scale;
                DrawLine(Middle - 10.0f * Scale, Y + 8.0f * Scale, Middle, Y, Mint, 3.0f * Scale);
                DrawLine(Middle, Y, Middle + 10.0f * Scale, Y + 8.0f * Scale, Mint, 3.0f * Scale);
            }
        }
    }
}

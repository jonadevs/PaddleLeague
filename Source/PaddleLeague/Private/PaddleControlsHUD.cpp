#include "PaddleControlsHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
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
    if (Player->IsHome() || Player->IsControlsMenuOpen()) return;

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
    const bool bDuel = Game && Game->IsDuel();
    const FString Hint(bDuel ? TEXT("F1 / Menu   Pause") : TEXT("Enter   Play 1v1     F1 / Menu   Settings"));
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
        const bool bExtra = Game->IsOvertime();
        const int32 Seconds = bExtra ? FMath::FloorToInt(Game->GetClock()) : FMath::CeilToInt(Game->GetClock());
        const FString Clock = FString::Printf(TEXT("%s%d:%02d"), bExtra ? TEXT("+") : TEXT(""), Seconds / 60, Seconds % 60);
        Box(-166, 16, 332, 42, Panel);
        Box(-166, 56, 114, 3, Mint);
        Box(52, 56, 114, 3, Copper);
        Center(TEXT("YOU"), -129, 37, 0.92f, Mint);
        Center(FString::FromInt(Game->GetPlayerGoals()), -76, 36, 1.65f, Text);
        Center(Clock, 0, 36, 1.4f, !bExtra && Seconds <= 10 ? Copper : Text);
        Center(FString::FromInt(Game->GetBotGoals()), 76, 36, 1.65f, Text);
        Center(TEXT("BOT"), 129, 37, 0.92f, Copper);

        FString Message;
        FLinearColor Accent = Text;
        switch (Game->GetPhase())
        {
        case EDuelPhase::Countdown:
            Message = FString::Printf(TEXT("%s   %d"), bExtra ? TEXT("OVERTIME") : TEXT("KICKOFF"),
                FMath::Max(1, FMath::CeilToInt32(Game->GetPhaseTime())));
            break;
        case EDuelPhase::Kickoff:
            Message = TEXT("GO!");
            Accent = Mint;
            break;
        case EDuelPhase::Goal:
            Message = Game->PlayerScoredLast() ? TEXT("YOU SCORED!") : TEXT("BOT SCORED");
            Accent = Game->PlayerScoredLast() ? Mint : Copper;
            break;
        case EDuelPhase::Playing:
            if (Car && Car->IsOut()) Message = FString::Printf(TEXT("RETURN IN %.1f"), Car->GetRespawnDelay());
            else if (Game->GetBot()->IsOut()) Message = TEXT("BOT OUT");
            else if (bExtra) Message = TEXT("NEXT GOAL WINS");
            else if (Seconds == 0) Message = TEXT("LAST BALL");
            break;
        case EDuelPhase::Finished:
        {
            const bool bWin = Game->GetPlayerGoals() > Game->GetBotGoals();
            Box(-176, 100, 352, 102, Panel);
            Center(bWin ? TEXT("YOU WIN") : TEXT("BOT WINS"), 0, 128, 1.95f, bWin ? Mint : Copper);
            Center(TEXT("Enter / A / Cross    Rematch"), 0, 162, 1.0f, Text);
            Center(TEXT("M / X    Main Menu      F1 / Menu    Settings"), 0, 184, 0.85f, Text);
            break;
        }
        default: break;
        }
        if (!Message.IsEmpty())
        {
            Box(-105, 66, 210, 32, Panel);
            Center(Message, 0, 82, 1.03f, Accent);
        }
        if (const APaddleCar* Rival = Game->GetBot(); Rival && !Rival->IsHidden() && Game->GetPhase() != EDuelPhase::Finished)
        {
            const FVector Tag = Project(Rival->GetActorLocation() + FVector(0, 0, 162));
            if (Tag.Z > 0 && Tag.Y > 118 * Scale && Tag.Y < Canvas->ClipY - 30 * Scale)
            {
                DrawRect(Panel, Tag.X - 18 * Scale, Tag.Y - 16 * Scale, 36 * Scale, 16 * Scale);
                DrawRect(Copper, Tag.X - 18 * Scale, Tag.Y, 36 * Scale, 2 * Scale);
                Label(TEXT("BOT"), Tag.X - 11 * Scale, Tag.Y - 15 * Scale, 0.73f, Copper);
            }
        }
    }
    else if (Game)
    {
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

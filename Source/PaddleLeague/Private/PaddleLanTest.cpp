#if WITH_DEV_AUTOMATION_TESTS

#include "PaddleLan.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"

// Tools/TestLan.ps1 launches two independent processes. Use the actual keyboard bindings,
// possession, input RPCs and replicated views. Only the goal placement and clock are scripted.
void APaddleLanState::RunSmokeTest()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    // Choose the straight centre kickoff so both drivers can contest it by holding W.
    if (Game && SmokeStep == 0 && !Game->IsDuel()) Game->SetMatchSeed(13);
    if (SmokeStep == 5 && Game && !Orange && Score.Phase == EDuelPhase::Training)
    {
        UE_LOG(LogTemp, Display, TEXT("LAN TEST host passed"));
        FPlatformMisc::RequestExit(false);
        ++SmokeStep;
        return;
    }
    if (!Blue || !Orange || !Ball || (!Game && (!bReady || !ClientStyle))) return;
    auto* Car = Game ? Blue.Get() : Orange.Get();
    auto* Player = Cast<APaddlePlayerController>(Car->GetController());
    if (!Player || !Player->IsLocalController() || Player->GetPawn() != Car || Blue->IsBotDriver() || Orange->IsBotDriver()) return;
    auto Key = [Player](FKey Button, EInputEvent Event)
    {
        Player->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
            Button, Event, FPlatformTime::Cycles64()));
    };
    if (SmokeStep == 1 && Score.Phase == EDuelPhase::Countdown && Score.PhaseTime < 1.5 &&
        FParse::Param(FCommandLine::Get(), TEXT("LanScreens")))
    {
        static bool bCaptured = false;
        if (!bCaptured) FScreenshotRequest::RequestScreenshot(TEXT("LanKickoff.png"), true, false);
        bCaptured = true;
    }
    if (GFrameCounter % 400 == 0)
        UE_LOG(LogTemp, Display, TEXT("LAN TEST phase %d clock %.2f boost %.1f/%.1f x %.0f/%.0f"),
            int32(Score.Phase), Score.Clock, Blue->GetBoostCharge(), Orange->GetBoostCharge(),
            Blue->GetActorLocation().X, Orange->GetActorLocation().X);
    if (SmokeStep == 0 && Score.Phase == EDuelPhase::Countdown)
    {
        Key(EKeys::W, IE_Pressed);
        Key(EKeys::LeftShift, IE_Pressed);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST driving"));
        ++SmokeStep;
    }
    else if (SmokeStep == 1 && Score.Phase == EDuelPhase::Playing &&
        Blue->GetBoostCharge() < 30 && Orange->GetBoostCharge() < 30 && Score.Clock < 299.8)
    {
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST contact and boost on both cars"));
        ++SmokeStep;
    }
    else if (SmokeStep == 2 && Score.Clock < 299 && Score.Phase == EDuelPhase::Playing && Game)
    {
        Ball->ResetTo(FVector(-5400, 0, 140));
        ++SmokeStep;
    }
    else if ((SmokeStep == 2 || SmokeStep == 3) && Score.Phase == EDuelPhase::Goal &&
        Score.Blue == 0 && Score.Orange == 1 && !Score.bBlueScored)
    {
        if (Game) Game->Clock = 0;
        UE_LOG(LogTemp, Display, TEXT("LAN TEST orange scored"));
        SmokeStep = 4;
    }
    else if (SmokeStep == 4 && Score.Phase == EDuelPhase::Finished && Score.Orange == 1)
    {
        Key(EKeys::Enter, IE_Pressed);
        Key(EKeys::Enter, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST final and vote"));
        ++SmokeStep;
    }
    else if (SmokeStep == 5 && Score.Phase == EDuelPhase::Countdown && !Game &&
        Score.Blue == 0 && Score.Orange == 0 && Score.Clock == 300 && !RematchVotes)
    {
        Key(EKeys::F1, IE_Pressed);
        Key(EKeys::F1, IE_Released);
        Player->SelectMenuSection(2);
        if (!Player->IsControlsMenuOpen() || GetWorld()->IsPaused() ||
            (FParse::Param(FCommandLine::Get(), TEXT("LanScreens")) && !Player->RefreshMenuPreview()))
        {
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest settings or preview failed"));
        }
        ++SmokeStep;
    }
    else if (SmokeStep == 6 && !Game && Score.PhaseTime < 2.4)
    {
        Key(EKeys::F1, IE_Pressed);
        Key(EKeys::F1, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest passed"));
        FPlatformMisc::RequestExit(false);
        ++SmokeStep;
    }
}
#endif

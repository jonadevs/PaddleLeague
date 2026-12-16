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
// possession, input RPCs and replicated views. Script the goal, clock and setup for the demolition.
void APaddleLanState::RunSmokeTest()
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    // Choose the straight centre kickoff so both drivers can contest it by holding W.
    if (Game && SmokeStep == 0 && !Game->IsDuel()) Game->SetMatchSeed(13);
    if (SmokeStep == 8 && Game && !Orange && Score.Phase == EDuelPhase::Training)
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
        if (!Game && !Ball->HasKickoffTouch())
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest did not simulate the kickoff hit"));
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
        // Allow a physics step for the guest to reconcile the scripted teleport.
        if (!Game && Ball->GetActorLocation().X > -5000) return;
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
    else if (SmokeStep == 5 && Game && Score.Phase == EDuelPhase::Kickoff && Orange->GetVelocity().Z > 150)
    {
        JumpStarted = FPlatformTime::Seconds();
        ++SmokeStep;
    }
    else if (SmokeStep == 6 && Game && FPlatformTime::Seconds() - JumpStarted > 3)
    {
        // The reference test's side impact, away from the kickoff ball. Let the
        // regular host contact and respawn rules decide what happens.
        Blue->ResetTo(APaddleCar::PlacementFor(FVector(-500, 1400, APaddleCar::RestMassHeight), 0));
        Blue->Launch(FVector(2250, 0, 0));
        Orange->ResetTo(APaddleCar::PlacementFor(FVector(0, 1400, APaddleCar::RestMassHeight), 90));
        Key(EKeys::W, IE_Pressed);
        Key(EKeys::LeftShift, IE_Pressed);
        ++SmokeStep;
    }
    else if (SmokeStep == 7 && Game && Orange->IsOut())
    {
        Key(EKeys::W, IE_Released);
        Key(EKeys::LeftShift, IE_Released);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST host demolition"));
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
        ++SmokeStep;
    }
    else if (SmokeStep == 7 && !Game && Score.Phase == EDuelPhase::Kickoff)
    {
        JumpStarted = FPlatformTime::Seconds();
        Key(EKeys::E, IE_Pressed);
        ++SmokeStep;
    }
    else if ((SmokeStep == 8 || SmokeStep == 9) && !Game)
    {
        const double Elapsed = (FPlatformTime::Seconds() - JumpStarted) * 1000.;
        if (LocalJumpMs < 0 && Orange->GetVelocity().Z > 150) LocalJumpMs = Elapsed;
        if (ServerJumpMs < 0 && Frame.Guest.Body.Velocity.Z > 150) ServerJumpMs = Elapsed;
        if (SmokeStep == 8 && Elapsed >= 100)
        {
            Key(EKeys::E, IE_Released);
            ++SmokeStep;
        }
        if (Elapsed < 2000) return;
        const double Error = FVector::Dist(Orange->GetActorLocation(), Frame.Guest.Body.Position);
        UE_LOG(LogTemp, Display, TEXT("LAN TEST jump local %.1f ms host reply %.1f ms settled error %.1f cm"),
            LocalJumpMs, ServerJumpMs, Error);
        int32 Rtt = 0;
        FParse::Value(FCommandLine::Get(), TEXT("LanTestRtt="), Rtt);
        if (LocalJumpMs < 0 || ServerJumpMs < 0 || (Rtt >= 60 && LocalJumpMs >= ServerJumpMs) || !(Error < 15))
            UE_LOG(LogTemp, Error, TEXT("LAN TEST guest jump prediction or convergence failed"));
        ++SmokeStep;
    }
    else if (SmokeStep == 10 && !Game && Orange->IsOut() && Orange->IsHidden() && Frame.Guest.Respawn)
    {
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest demolition"));
        ++SmokeStep;
    }
    else if (SmokeStep == 11 && !Game && !Orange->IsOut() && !Orange->IsHidden() && !Frame.Guest.Respawn &&
        Orange->GetActorLocation().X > 4000 && FVector::Dist(Orange->GetActorLocation(), Frame.Guest.Body.Position) < 15)
    {
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest respawn"));
        UE_LOG(LogTemp, Display, TEXT("LAN TEST guest passed"));
        FPlatformMisc::RequestExit(false);
        ++SmokeStep;
    }
}
#endif

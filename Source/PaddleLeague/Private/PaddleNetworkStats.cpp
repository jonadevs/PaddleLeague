#include "PaddleNetworkStats.h"

#include "Engine/NetConnection.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PaddleCar.h"
#include "PaddleLan.h"

void FPaddleNetworkStats::Tick(const APaddleLanState& State, double Seconds, bool bEnding)
{
    const bool bActive = !bEnding && State.Score.Phase != EDuelPhase::Training && State.Score.Phase != EDuelPhase::Finished;
    if (File.IsEmpty())
    {
        // Physics can keep ticking on the results screen between rematches.
        Pending = {};
        if (!bActive) return;
        File = FPaths::ProjectSavedDir() / TEXT("Network") / FString::Printf(TEXT("Match-%s-%s-%s.csv"),
            *FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S")), State.HasAuthority() ? TEXT("host") : TEXT("guest"),
            *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8));
        Rows = TEXT("elapsed_s,window_s,phase,clock_s,blue,orange,players,role,guest_seat,ping_ms,jitter_ms,loss_pct,max_gap_ms,updates,local_count,remote_count,ball_count,local_peak_cm,remote_peak_cm,ball_peak_cm,local_turn_deg\n");
    }

    if (bActive)
    {
        Elapsed += Seconds;
        Window += Seconds;
        GapMs = FMath::Max(GapMs, State.UpdateGapMs);
        if (Window < 1.) return;
    }
    if (Window > 0. && State.GetWorld())
    {
        Last = Pending;
        const bool bHost = State.HasAuthority();
        const int32 Local = State.LocalSeat();
        for (int32 I = 1; I < State.Lobby.Capacity(); ++I)
        {
            if (!bHost && I != Local) continue;
            const auto* Car = State.Cars[I].Get();
            const auto* Player = IsValid(Car) ? Cast<APlayerController>(Car->GetController()) : nullptr;
            const auto* Link = IsValid(Player) ? Player->GetNetConnection() : nullptr;
            const auto* Peer = IsValid(Car) ? Car->GetPlayerState() : nullptr;
            if (!IsValid(Link) || !IsValid(Peer)) continue;
            Rows += FString::Printf(TEXT("%.3f,%.3f,%d,%.2f,%d,%d,%d,%s,%d,%.1f,%.1f,%.2f,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f\n"),
                Elapsed, Window, int32(State.Score.Phase), State.Score.Clock, State.Score.Blue, State.Score.Orange,
                State.Lobby.Capacity(), bHost ? TEXT("host") : TEXT("guest"), I, Peer->GetPingInMilliseconds(),
                Link->GetAverageJitterInMS(), 100. * Link->GetInLossPercentage().GetAvgLossPercentage(), GapMs,
                Last.Updates, Last.Local, Last.Remote, Last.Ball, Last.LocalPeak, Last.RemotePeak, Last.BallPeak, Last.TurnPeak);
        }
        Window = 0;
        GapMs = 0;
        Pending = {};
    }

    // Avoid disk I/O during ordinary rallies. Bound memory in long overtime.
    if (!bActive || Rows.Len() >= 256 * 1024)
    {
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
        if (!Rows.IsEmpty() && !FFileHelper::SaveStringToFile(Rows, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
            &IFileManager::Get(), FILEWRITE_Append))
            UE_LOG(LogTemp, Warning, TEXT("Unable to save match network diagnostics"));
        Rows.Reset();
        if (!bActive)
        {
            File.Reset();
            Elapsed = 0;
            Pending = Last = {};
        }
    }
}

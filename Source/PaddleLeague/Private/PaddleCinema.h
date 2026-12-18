#pragma once

#include "CoreMinimal.h"
#include "PaddleStyle.h"

class APaddleCar;
class APaddlePlayerController;
struct FMinimalViewInfo;

// Local broadcast shots. The host owns the opening clock. A winner shot is
// entirely local so a series transition can always pre-empt it.
struct FPaddleCinema
{
    enum class EShot : uint8 { None, Venue, Blue, Orange, Victory };
    static constexpr double Sweep = 2.6, Lineup = 1.9, Intro = Sweep + 2.*Lineup;
    static constexpr double Countdown = 3., Final = 4.;
    struct FVenue
    {
        const TCHAR* Subtitle;
        FColor Accent;
        FVector From, To, LookFrom, LookTo;
        float Wide, Tight;
        double Bearing;
        float PulseRate;
    };
    static const FVenue& Profile(EPaddleVisualStyle Style);
    static constexpr bool Supports(EPaddleVisualStyle Style)
    {
        return Style<EPaddleVisualStyle::Count;
    }

    void Update(APaddlePlayerController& Player, double Delta);
    void Reset();
    void Skip(APaddlePlayerController& Player);
    bool Camera(FMinimalViewInfo& View) const;
    bool Active() const { return Shot!=EShot::None; }
    EShot Shot = EShot::None;
    EPaddleVisualStyle Venue = EPaddleVisualStyle::Count;
    double Progress = 0.;
    uint8 Team = 0, Mvp = 0;
    bool bOrange = false, bOvertime = false;
    FVector Focus = FVector::ZeroVector;

private:
    FGuid Match;
    double Elapsed = 0., FinishTime = 0.;
    bool bSkipIntro = false, bFinished = false;
    FVector Eye = FVector::ZeroVector;
    float Lens = 70.f;
    TWeakObjectPtr<APaddleCar> Staged[4];
    void Restore();
};

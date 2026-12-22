#pragma once

#include "CoreMinimal.h"
#include "PaddleLan.h"
#include "Widgets/SLeafWidget.h"

class APaddlePlayerController;

enum class EPaddleOverlay { Play, Pause, Preview };

// Project the nameplate while the HUD canvas is valid. Slate may paint later,
// at a different DPI, so keep its position as a fraction of the viewport.
struct FPaddleMatchHUD
{
    FPaddleScore Score;
    FPaddleSeries Series;
    int32 BestOf = 1;
    bool bArenaVote = false;
    bool bOnline = false;
    bool bOrange = false;
    bool bVotedRematch = false;
    bool bVotedLobby = false;
    bool bDoubles = false;
    int32 Drivers = 2;
    int32 Voters = 1;
    struct FTeammate
    {
        int32 Seat = INDEX_NONE;
        int32 Boost = 0;
        int32 Respawn = 0;
        bool bUnlimited = false;
        FVector2f Bearing = FVector2f::ZeroVector;
    };
    FTeammate Teammate;
    int32 LocalSeat = 0;
    uint8 OrangeSeats = 0;
    FString Names[4];
    // Set during a championship match.
    FString RivalName;
    int32 ChampionshipRound = 0;
    FString RoundSummary;
    float RecapReveal = 0;
    struct FTag
    {
        FVector2f Position;
        FString Name;
        bool bOrange;
        float Distance = 0; // From the camera, to tell whether the ball is in front of the car.
    };
    TArray<FTag, TInlineAllocator<3>> Tags;
    FVector2f BallPosition = FVector2f::ZeroVector;
    float BallRadius = 0;
    float BallDistance = MAX_flt;

    enum class ENotice { None, Countdown, Go, Goal, Return, Out, Overtime, LastBall };
    ENotice Notice = ENotice::None;
    FString Message;
    double ChangedAt = 0;
    bool bFadingOut = false;
    float Opacity = 0;
    void UpdateNotice(const APaddleCar* Car, const APaddleCar* Rival, double Now);
};

// Shared drawing for the viewport and the Video tab's live HUD previews.
class SPaddlePlayOverlay : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaddlePlayOverlay) : _Mode(EPaddleOverlay::Play) {}
        SLATE_ARGUMENT(TWeakObjectPtr<APaddlePlayerController>, Player)
        SLATE_ARGUMENT(EPaddleOverlay, Mode)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    FPaddleMatchHUD Match;
    void UpdateBallCam(bool bActive, double Now);
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
        int32, const FWidgetStyle&, bool) const override;
    FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;
private:
    TWeakObjectPtr<APaddlePlayerController> Player;
    EPaddleOverlay Mode;
    bool bBallCam = false;
    double BallCamChangedAt = -1.;
    int32 Pressed = INDEX_NONE;
};

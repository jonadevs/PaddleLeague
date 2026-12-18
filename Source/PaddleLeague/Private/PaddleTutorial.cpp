#include "PaddleGameMode.h"

#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddlePlayerController.h"

// The menu and the two goal breaks are paused. Swap collision only at those boundaries.
bool APaddleGameMode::StartGuidedPractice(EPaddleDrill Drill)
{
    auto* Car = GetPlayerCar();
    if (bLan || IsDuel() || InGuidedPractice() || !GetWorld()->IsPaused() || !Car || !Ball) return false;
    PreviousMap = Arena->GetMap();
    PreviousSeed = Arena->GetLayoutSeed();
    if (PreviousMap != EPaddleMap::Standard &&
        !SetCourt(EPaddleMap::Standard, 0, Arena->GetParkSettings(), Style->GetStyle(), Style->GetDetail())) return false;
    Challenges.Active = Drill;
    if (!Challenges.InProgress()) Lesson = EPaddleLesson::Steer;
    ResetPractice(*Car);
    return true;
}

bool APaddleGameMode::AdvanceTutorial()
{
    if (!bLessonScored || Lesson != EPaddleLesson::Goal || !GetPlayerCar()) return false;
    if (!SetCourt(EPaddleMap::RaisedGoals, 0, Arena->GetParkSettings(), Style->GetStyle(), Style->GetDetail())) return false;
    Lesson = EPaddleLesson::Rebound;
    ResetPractice(*GetPlayerCar());
    return true;
}

void APaddleGameMode::EndGuidedPractice()
{
    if (!InGuidedPractice()) return;
    Challenges.Active = EPaddleDrill::None;
    Lesson = EPaddleLesson::Off;
    if (Arena->GetMap() != PreviousMap)
        SetCourt(PreviousMap, PreviousSeed, Arena->GetParkSettings(), Style->GetStyle(), Style->GetDetail());
}

void APaddleGameMode::TickTutorial(APaddleCar& Car, bool bScored)
{
    const FVector Position = Ball->GetActorLocation();
    if (bScored)
    {
        // Only a player touch into the far goal counts. The bonus shot must follow the feed.
        if (Position.X > 0 && Ball->HasKickoffTouch() &&
            (Lesson == EPaddleLesson::Goal || (Lesson == EPaddleLesson::Rebound && bRebounded)))
        {
            Car.PlayGoal();
            bLessonScored = true;
            if (auto* Player = Cast<APaddlePlayerController>(Car.GetController())) Player->ShowLessonResult();
        }
        else ResetPractice(Car);
        return;
    }

    switch (Lesson)
    {
    case EPaddleLesson::Steer:
        if (Car.IsDriving() && Car.GetVelocity().Size2D() > 200 && FMath::Abs(Car.GetSteerAngle()) > .02)
            Lesson = EPaddleLesson::Camera;
        break;
    case EPaddleLesson::Camera:
        if (Car.IsBallCameraActive()) Lesson = EPaddleLesson::Boost;
        break;
    case EPaddleLesson::Boost:
        if (Car.IsBoosting()) Lesson = EPaddleLesson::Jump;
        break;
    case EPaddleLesson::Jump:
        if (Car.HasJumped()) Lesson = EPaddleLesson::Flip;
        break;
    case EPaddleLesson::Flip:
        bSawFlip |= Car.HasFlipped();
        if (bSawFlip && Car.IsDriving())
        {
            Lesson = EPaddleLesson::Goal;
            ResetPractice(Car);
        }
        break;
    case EPaddleLesson::Rebound:
        // Wait for the player to set off so reading the prompt costs no time.
        if (!bFeedStarted && Car.GetVelocity().X > 100)
        {
            // Strike the wall below the opening, then drop to bumper height on the return.
            Ball->Launch(FVector(2100, 0, 525));
            bFeedStarted = true;
        }
        if (bFeedStarted && Position.X > 4500 && Ball->GetVelocity().X < -100 && !Ball->HasKickoffTouch())
            bRebounded = true;
        break;
    default:
        break;
    }
}

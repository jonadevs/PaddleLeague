#pragma once

#include "CoreMinimal.h"
#include "PaddleBot.h"
#include "PaddleSeason.generated.h"

// One championship season: who meets whom, where, and how it went. Plain data and rules, without a world, a save
// slot or a widget, so every rule can be tested on its own. Driver 0 is the player, 1 to 7 are PaddleRivals.
USTRUCT()
struct FPaddleFixture
{
    GENERATED_BODY()

    UPROPERTY()
    uint8 Round = 0;
    UPROPERTY()
    uint8 Home = 0;
    UPROPERTY()
    uint8 Away = 0;
    UPROPERTY()
    bool bPlayed = false;
    UPROPERTY()
    bool bOvertime = false;
    UPROPERTY()
    int32 HomeGoals = 0;
    UPROPERTY()
    int32 AwayGoals = 0;
    // The player's own match. Simulated fixtures leave it empty.
    UPROPERTY()
    FGuid Match;

    bool Has(int32 Driver) const { return Home == Driver || Away == Driver; }
    int32 Opponent(int32 Driver) const { return Home == Driver ? Away : Home; }
    int32 GoalsFor(int32 Driver) const { return Home == Driver ? HomeGoals : AwayGoals; }
    int32 Winner() const { return HomeGoals > AwayGoals ? Home : Away; }
};

// What placed a driver below the one above when both have the same points.
enum class EPaddleTieBreak : uint8 { None, HeadToHead, GoalDifference, GoalsScored, DrawOrder };

struct FPaddleStanding
{
    int32 Driver = 0;
    int32 Played = 0;
    int32 Wins = 0;
    int32 For = 0;
    int32 Against = 0;
    int32 Points = 0;
    EPaddleTieBreak Decider = EPaddleTieBreak::None;

    int32 Losses() const { return Played - Wins; }
    int32 Difference() const { return For - Against; }
};

USTRUCT()
struct FPaddleSeason
{
    GENERATED_BODY()

    static constexpr int32 Drivers = 8;
    static constexpr int32 Rounds = Drivers - 1;
    static constexpr int32 PerRound = Drivers / 2;
    static constexpr int32 PointsForWin = 3;
    static constexpr int32 PlayoffPlaces = 4;

    UPROPERTY()
    FGuid Id;
    UPROPERTY()
    int32 Seed = 0;
    UPROPERTY()
    EPaddleBotLevel Level = EPaddleBotLevel::Amateur;
    // Drawn at the start. The last tie-break: the driver listed first places higher.
    UPROPERTY()
    TArray<uint8> Order;
    // EPaddleVisualStyle values, one per round, each used once.
    UPROPERTY()
    TArray<uint8> Venues;
    UPROPERTY()
    TArray<FPaddleFixture> Fixtures;

    static FPaddleSeason Create(int32 Seed, EPaddleBotLevel Level);
    // False for anything a season can't look like, such as a damaged save.
    bool IsIntact() const;

    // Rounds completed so far, which is also the index of the round to play next.
    int32 Round() const;
    bool IsFinished() const { return Round() == Rounds; }
    const FPaddleFixture* PlayerFixture(int32 InRound) const;
    TArray<const FPaddleFixture*> RoundFixtures(int32 InRound) const;

    // Takes the player's result for InRound and settles the round's other three fixtures. False, with nothing
    // changed, unless InRound is the round to play next and this match has not counted before.
    bool Apply(int32 InRound, const FGuid& Match, int32 For, int32 Against, bool bOvertime);
    // The same seed and fixture always give the same score.
    static void Simulate(int32 Seed, FPaddleFixture& Fixture);

    // The table after the first Through rounds, best first.
    TArray<FPaddleStanding> Standings(int32 Through = Rounds) const;
};

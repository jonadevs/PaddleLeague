#include "PaddleSeason.h"

#include "PaddleRivals.h"
#include "PaddleStyle.h"

namespace
{
    TArray<uint8> SeasonShuffle(int32 Count, FRandomStream& Random)
    {
        TArray<uint8> Values;
        for (int32 I = 0; I < Count; ++I) Values.Add(uint8(I));
        for (int32 I = Count - 1; I > 0; --I) Values.Swap(I, Random.RandRange(0, I));
        return Values;
    }

    // Order one group of drivers with equal points. A mini-table of their own meetings splits them first. Whoever
    // is still together is compared again on just their meetings, until those no longer separate anyone.
    void BreakTie(TArrayView<FPaddleStanding> Group, const FPaddleSeason& Season, int32 Through)
    {
        if (Group.Num() < 2) return;
        int32 Wins[FPaddleSeason::Drivers] = {};
        const auto InGroup = [&](int32 Driver)
        {
            return Group.ContainsByPredicate([&](const FPaddleStanding& Row) { return Row.Driver == Driver; });
        };
        for (const auto& Fixture : Season.Fixtures)
            if (Fixture.bPlayed && Fixture.Round < Through && InGroup(Fixture.Home) && InGroup(Fixture.Away))
                ++Wins[Fixture.Winner()];
        Algo::Sort(Group, [&](const FPaddleStanding& A, const FPaddleStanding& B)
        {
            if (Wins[A.Driver] != Wins[B.Driver]) return Wins[A.Driver] > Wins[B.Driver];
            return A.Driver < B.Driver;
        });
        if (Wins[Group[0].Driver] != Wins[Group.Last().Driver])
        {
            for (int32 Start = 0; Start < Group.Num();)
            {
                int32 End = Start + 1;
                while (End < Group.Num() && Wins[Group[End].Driver] == Wins[Group[Start].Driver]) ++End;
                BreakTie(Group.Slice(Start, End - Start), Season, Through);
                if (Start > 0) Group[Start].Decider = EPaddleTieBreak::HeadToHead;
                Start = End;
            }
            return;
        }
        const auto Compare = [&](const FPaddleStanding& A, const FPaddleStanding& B)
        {
            return A.Difference() != B.Difference() ? EPaddleTieBreak::GoalDifference :
                A.For != B.For ? EPaddleTieBreak::GoalsScored : EPaddleTieBreak::DrawOrder;
        };
        Algo::Sort(Group, [&](const FPaddleStanding& A, const FPaddleStanding& B)
        {
            switch (Compare(A, B))
            {
            case EPaddleTieBreak::GoalDifference: return A.Difference() > B.Difference();
            case EPaddleTieBreak::GoalsScored: return A.For > B.For;
            default: return Season.Order.IndexOfByKey(uint8(A.Driver)) < Season.Order.IndexOfByKey(uint8(B.Driver));
            }
        });
        for (int32 I = 1; I < Group.Num(); ++I) Group[I].Decider = Compare(Group[I - 1], Group[I]);
    }
}

FPaddleSeason FPaddleSeason::Create(int32 Seed, EPaddleBotLevel Level)
{
    FPaddleSeason Season;
    Season.Id = FGuid::NewGuid();
    Season.Seed = Seed;
    Season.Level = Level;
    FRandomStream Random(Seed);
    Season.Order = SeasonShuffle(Drivers, Random);
    Season.Venues = SeasonShuffle(int32(EPaddleVisualStyle::Count), Random);
    Season.Venues.SetNum(Rounds);

    // Circle method: one seat stays put while the others move round it. Every pair meets exactly once.
    const TArray<uint8> Seats = SeasonShuffle(Drivers, Random);
    for (int32 Round = 0; Round < Rounds; ++Round)
    {
        const auto Seat = [&](int32 I) { return I == Drivers - 1 ? Seats[I] : Seats[(I + Round) % (Drivers - 1)]; };
        for (int32 Pair = 0; Pair < PerRound; ++Pair)
        {
            auto& Fixture = Season.Fixtures.AddDefaulted_GetRef();
            Fixture.Round = uint8(Round);
            Fixture.Home = Seat(Pair);
            Fixture.Away = Seat(Drivers - 1 - Pair);
            // The player drives for Blue and always comes first.
            if (Fixture.Away == 0) Swap(Fixture.Home, Fixture.Away);
        }
    }
    return Season;
}

bool FPaddleSeason::IsIntact() const
{
    if (!Id.IsValid() || Level >= EPaddleBotLevel::Count || Order.Num() != Drivers ||
        Venues.Num() != Rounds || Fixtures.Num() != Rounds * PerRound) return false;
    uint32 Drawn = 0;
    for (const uint8 Driver : Order)
    {
        if (Driver >= Drivers) return false;
        Drawn |= 1u << Driver;
    }
    if (Drawn != (1u << Drivers) - 1) return false;
    for (const uint8 Venue : Venues)
        if (Venue >= uint8(EPaddleVisualStyle::Count)) return false;

    uint32 Busy[Rounds] = {};
    int32 Played[Rounds] = {};
    TSet<int32> Pairs;
    TSet<FGuid> Matches;
    for (const auto& Fixture : Fixtures)
    {
        if (Fixture.Round >= Rounds || Fixture.Home >= Drivers || Fixture.Away >= Drivers || Fixture.Home == Fixture.Away) return false;
        const uint32 Both = (1u << Fixture.Home) | (1u << Fixture.Away);
        if (Busy[Fixture.Round] & Both) return false;
        Busy[Fixture.Round] |= Both;
        bool bRepeated = false;
        Pairs.Add(FMath::Min(Fixture.Home, Fixture.Away) * Drivers + FMath::Max(Fixture.Home, Fixture.Away), &bRepeated);
        if (bRepeated || Fixture.HomeGoals < 0 || Fixture.AwayGoals < 0) return false;
        if (!Fixture.bPlayed) continue;
        ++Played[Fixture.Round];
        if (Fixture.HomeGoals == Fixture.AwayGoals || Fixture.Has(0) != Fixture.Match.IsValid()) return false;
        if (Fixture.Has(0)) Matches.Add(Fixture.Match, &bRepeated);
        if (bRepeated) return false;
    }
    // Rounds are settled whole and in order.
    for (int32 I = 0; I < Rounds; ++I)
        if (Played[I] != (I < Round() ? PerRound : 0)) return false;
    return true;
}

const FPaddleFixture* FPaddleSeason::PlayerFixture(int32 InRound) const
{
    return Fixtures.FindByPredicate([&](const FPaddleFixture& Fixture) { return Fixture.Round == InRound && Fixture.Has(0); });
}

TArray<const FPaddleFixture*> FPaddleSeason::RoundFixtures(int32 InRound) const
{
    TArray<const FPaddleFixture*> Result;
    for (const auto& Fixture : Fixtures)
        if (Fixture.Round == InRound) Result.Add(&Fixture);
    // The player's own match leads.
    Result.StableSort([](const FPaddleFixture& A, const FPaddleFixture& B) { return A.Has(0) && !B.Has(0); });
    return Result;
}

int32 FPaddleSeason::Round() const
{
    int32 Result = 0;
    while (Result < Rounds)
    {
        const auto* Fixture = PlayerFixture(Result);
        if (!Fixture || !Fixture->bPlayed) break;
        ++Result;
    }
    return Result;
}

bool FPaddleSeason::Apply(int32 InRound, const FGuid& Match, int32 For, int32 Against, bool bOvertime)
{
    if (!Match.IsValid() || For == Against || For < 0 || Against < 0 || InRound != Round() || InRound >= Rounds) return false;
    for (const auto& Fixture : Fixtures)
        if (Fixture.Match == Match) return false;
    for (auto& Fixture : Fixtures)
    {
        if (Fixture.Round != InRound) continue;
        if (Fixture.Has(0))
        {
            Fixture.HomeGoals = Fixture.Home == 0 ? For : Against;
            Fixture.AwayGoals = Fixture.Home == 0 ? Against : For;
            Fixture.bOvertime = bOvertime;
            Fixture.Match = Match;
            Fixture.bPlayed = true;
        }
        else Simulate(Seed, Fixture);
    }
    return true;
}

void FPaddleSeason::Simulate(int32 Seed, FPaddleFixture& Fixture)
{
    // Every pair of drivers has its own stream, so neither the order of play nor a reload can change a score.
    uint32 Mixed = uint32(Seed) ^ (uint32(Fixture.Home) * Drivers + Fixture.Away + 1u) * 0x9E3779B9u;
    Mixed = (Mixed ^ (Mixed >> 16)) * 0x85EBCA6Bu;
    Mixed = (Mixed ^ (Mixed >> 13)) * 0xC2B2AE35u;
    FRandomStream Random(int32(Mixed ^ (Mixed >> 16)));
    const double Edge = PaddleRivals::Get(Fixture.Home).Strength - PaddleRivals::Get(Fixture.Away).Strength;
    const auto Goals = [&](double Advantage)
    {
        // Poisson draw. Five-minute duels between bots ended with three to five goals in total.
        const double Limit = FMath::Exp(-1.8 * FMath::Exp(.45 * Advantage));
        int32 Count = 0;
        for (double Product = Random.FRand(); Product > Limit && Count < 9; Product *= Random.FRand()) ++Count;
        return Count;
    };
    Fixture.HomeGoals = Goals(Edge);
    Fixture.AwayGoals = Goals(-Edge);
    Fixture.bOvertime = Fixture.HomeGoals == Fixture.AwayGoals;
    if (Fixture.bOvertime)
        ++(Random.FRand() < 1. / (1. + FMath::Exp(-Edge)) ? Fixture.HomeGoals : Fixture.AwayGoals);
    Fixture.bPlayed = true;
}

TArray<FPaddleStanding> FPaddleSeason::Standings(int32 Through) const
{
    TArray<FPaddleStanding> Table;
    Table.SetNum(Drivers);
    for (int32 I = 0; I < Drivers; ++I) Table[I].Driver = I;
    for (const auto& Fixture : Fixtures)
    {
        if (!Fixture.bPlayed || Fixture.Round >= Through) continue;
        for (const int32 Driver : {int32(Fixture.Home), int32(Fixture.Away)})
        {
            auto& Row = Table[Driver];
            const bool bWon = Fixture.Winner() == Driver;
            ++Row.Played;
            Row.Wins += bWon;
            Row.Points += bWon ? PointsForWin : 0;
            Row.For += Fixture.GoalsFor(Driver);
            Row.Against += Fixture.GoalsFor(Fixture.Opponent(Driver));
        }
    }
    Table.StableSort([](const FPaddleStanding& A, const FPaddleStanding& B) { return A.Points > B.Points; });
    for (int32 Start = 0; Start < Table.Num();)
    {
        int32 End = Start + 1;
        while (End < Table.Num() && Table[End].Points == Table[Start].Points) ++End;
        BreakTie(TArrayView<FPaddleStanding>(Table).Slice(Start, End - Start), *this, Through);
        Start = End;
    }
    return Table;
}

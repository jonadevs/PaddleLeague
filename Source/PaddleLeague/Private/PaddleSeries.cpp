#include "PaddleSeries.h"
#include "PaddleLan.h"

bool FPaddleSeries::Record(const FPaddleLobby& Lobby, const FPaddleScore& Score)
{
    if (Lobby.BestOf == 1 || Complete(Lobby.BestOf) || Score.Phase != EDuelPhase::Finished ||
        Score.Blue == Score.Orange || !Score.Stats.MatchId.IsValid() || Score.Stats.MatchId == Totals.MatchId) return false;

    ++(Score.Blue > Score.Orange ? Blue : Orange);
    Totals.MatchId = Score.Stats.MatchId;
    for (int32 I = 0; I < Lobby.Capacity(); ++I)
    {
        auto& Sum = Totals.Players[I];
        const auto& Game = Score.Stats.Players[I];
        Sum.Goals += Game.Goals;
        Sum.Assists += Game.Assists;
        Sum.Saves += Game.Saves;
        Sum.Shots += Game.Shots;
        Sum.FastestKmh = FMath::Max(Sum.FastestKmh, Game.FastestKmh);
    }
    for (auto& VoteIndex : Votes) VoteIndex = 0;
    Remaining = Complete(Lobby.BestOf) ? 0 : Lobby.BreakSeconds;
    Arenas[0] = Lobby.Arena;
    if (Remaining && Lobby.Rotation != EPaddleRotation::Fixed)
    {
        static_assert(int32(EPaddleVisualStyle::Count) >= 4);
        TArray<uint8> Pool;
        for (uint8 I = 0; I < uint8(EPaddleVisualStyle::Count); ++I)
            if (I != Lobby.Arena) Pool.Add(I);
        for (auto& Arena : Arenas)
        {
            const int32 Pick = FMath::RandHelper(Pool.Num());
            Arena = Pool[Pick];
            Pool.RemoveAtSwap(Pick);
        }
    }
    return true;
}

bool FPaddleSeries::Vote(const FPaddleLobby& Lobby, int32 Seat, int32 Direction)
{
    if (Lobby.Rotation != EPaddleRotation::Vote || !Remaining || !Lobby.Human(Seat) ||
        (Direction != 1 && Direction != -1)) return false;
    auto& Choice = Votes[Seat];
    Choice = !Choice ? (Direction > 0 ? 1 : 3) : (Choice + Direction + 2) % 3 + 1;
    return true;
}

int32 FPaddleSeries::Count(int32 Choice) const
{
    int32 N = 0;
    for (uint8 Pick : Votes) N += Pick == Choice + 1;
    return N;
}

uint8 FPaddleSeries::NextArena() const
{
    // Random candidate order also breaks ties, including an empty ballot.
    int32 Winner = 0;
    for (int32 I = 1; I < 3; ++I)
        if (Count(I) > Count(Winner)) Winner = I;
    return Arenas[Winner];
}

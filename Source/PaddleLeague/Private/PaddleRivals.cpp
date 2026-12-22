#include "PaddleRivals.h"

TConstArrayView<FPaddleRival> PaddleRivals::All()
{
    // The number after the colour is the strength for simulated fixtures. PaddleLeague.Championship.Strength measures
    // how they really do against a plain bot. A change that sounds like an advantage can turn out to be the opposite.
    // Each lean moves one or two habits and leaves the rest of the level alone. Where a level lacks the skill
    // altogether (Rookie and Amateur never jump at the ball, Rookie never boosts), the lean brings in a mild form of it.
    static const FPaddleRival Roster[] = {
        {TEXT("Apex"), TEXT("Kestrel"), TEXT("All-rounder"),
            TEXT("Tracks every shot to its own goal line and wastes neither time nor boost."),
            TEXT("Nothing easy to exploit. Take the safe shot and get back in goal early."),
            {255,217,133}, .8, [](FPaddleBotProfile& P)
            {
                P.bCoversGoal = true;
                // Rookie and Amateur don't manage their boost, so there Apex looks at the play more often instead.
                if (P.BoostReserve > 0.) P.BoostReserve += 15.;
                else P.FarReaction *= .8, P.NearReaction *= .8;
            }},
        {TEXT("Nova"), TEXT("Vesper"), TEXT("High flyer"),
            TEXT("Leaves the ground for high balls that others wait for, and never flips into a low one."),
            TEXT("Keep the ball on the floor. Lofted shots play to Nova's strength."),
            {196,168,255}, .5, [](FPaddleBotProfile& P)
            {
                P.bJumps = true;
                P.StrikeWindow = 0.;
                P.AerialCeiling = FMath::Max(P.AerialCeiling, 300.) + 90.;
                P.RaisedCeiling = FMath::Max(P.RaisedCeiling, 300.) + 90.;
                P.AerialWindow += .15;
                P.AerialClimb += 60.;
            }},
        {TEXT("Blitz"), TEXT("Argent"), TEXT("Early challenger"),
            TEXT("Goes straight at the ball from far out instead of lining up, and spends boost to get there."),
            TEXT("Wait for the lunge, touch the ball past Blitz, then drive into the space left behind."),
            {255,122,96}, 0., [](FPaddleBotProfile& P)
            {
                P.CommitDistance = 900.;
                P.MaxThrottle = FMath::Min(1., P.MaxThrottle + .08);
                P.bBoosts = true;
                P.CruiseSpeed = FMath::Min(P.CruiseSpeed + 200., P.SprintSpeed);
                P.BoostReserve = FMath::Min(P.BoostReserve, 0.);
            }},
        {TEXT("Vortex"), TEXT("Manta"), TEXT("Rebound reader"),
            TEXT("Drives to where the ball will be, off the walls included, further ahead than anyone."),
            TEXT("Stop the ball or turn it back. Vortex has already left for the next bounce."),
            {111,233,255}, .1, [](FPaddleBotProfile& P)
            {
                P.bReadsRebounds = true;
                P.MaxLead += .35;
            }},
        {TEXT("Echo"), TEXT("Rampart"), TEXT("Goalkeeper"),
            TEXT("Drops back early, covers the goal line and hoards boost for the save."),
            TEXT("Echo is slow going forward. Build the attack patiently and shoot from an angle."),
            {159,238,140}, .5, [](FPaddleBotProfile& P)
            {
                P.bBoosts = true;
                P.BoostReserve = FMath::Max(P.BoostReserve, 0.) + 30.;
                P.DefendFrom = -.1;
                P.bCoversGoal = true;
            }},
        {TEXT("Drift"), TEXT("ModernRally"), TEXT("Powerslider"),
            TEXT("Carries speed through every corner and slides into turns others brake for."),
            TEXT("Change the ball's direction late. Drift swings wide and needs a second approach."),
            {255,164,92}, -.25, [](FPaddleBotProfile& P)
            {
                P.bSlides = true;
                P.SlideTurn = .75;
                P.CornerPace = 1.35;
            }},
        // Takes the place of the proposal's Rookie, which is also the name of a difficulty.
        {TEXT("Juno"), TEXT("Kestrel"), TEXT("Newcomer"),
            TEXT("Careful and a beat late. Eases off the throttle and takes time to change plans."),
            TEXT("Press from kickoff. Quick touches leave Juno chasing the last one."),
            {194,204,194}, -.7, [](FPaddleBotProfile& P)
            {
                P.FarReaction *= 1.6;
                P.NearReaction *= 1.6;
                P.MaxThrottle *= .93;
            }}
    };
    static_assert(UE_ARRAY_COUNT(Roster) == Count);
    return MakeArrayView(Roster);
}

const FPaddleRival& PaddleRivals::Get(int32 Driver)
{
    check(Driver >= 1 && Driver <= Count);
    return All()[Driver - 1];
}

FPaddleBotProfile PaddleRivals::Profile(int32 Driver, EPaddleBotLevel Level)
{
    FPaddleBotProfile Result = FPaddleBotProfile::ForLevel(Level);
    Get(Driver).Lean(Result);
    return Result;
}

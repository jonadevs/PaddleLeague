# Solo roadmap and championship

**The seven-round championship season is playable.** [How it works for players](../README.md#championship). A player can learn a flip, earn a medal for it and use it to win a duel, and that win now moves them up a table. The next step gives the table its payoff: a semifinal, a final and a trophy.

The [live backlog](../TODO.md) tracks priorities and outstanding playtests. The [multiplayer roadmap](MultiplayerRoadmap.md) covers separate milestones.

## Where the game stands

- [Tutorial](../README.md#tutorial) teaches driving, ball tracking, flips and scoring on Standard and Raised Goals. The seven-step walkthrough landed in `0a9da07`.
- [Training challenges](../README.md#training-challenges) offer eight drills, animated previews, instant retries, medals and local personal bests. See `439c55c`.
- [Offline 1v1](../README.md#offline-1v1) offers Rookie, Amateur, Pro and All-Star. Amateur preserves the original opponent. Higher levels read rebounds, manage boost, flip into shots and challenge aerials. The same car physics apply to both drivers. See `f9a3edf`.
- [Career](../README.md#career) already stores local profiles, results, streaks and statistics. It gives each player a natural place to resume a season and look back at trophies.
- [Championship](../README.md#championship) holds one season per Career profile: seven named rivals, 28 fixtures, a table with tie-breaks and a different venue each round.

## First season

**Built.** The player and seven named rivals play a single round robin with the existing 1v1 rules and sudden-death overtime, so every match has a winner. The player chooses one level for the season. After each match the other three fixtures of the round are decided and the table is updated. A season can be spread over several sessions.

### Decisions

| Question | Decision |
| --- | --- |
| Tie-breaks | Head to head among the tied drivers, then goal difference, goals scored and an order drawn with the season. If head to head splits a group, it starts again for the drivers still level. |
| Rival fixtures | Drawn from each rival's strength with the season's saved seed. The same fixture always ends the same way, whatever the player's score and however often the game is reloaded. |
| Leaving a match | Never a forfeit. Leaving, closing the game or a crash leaves the round to be played again. |
| Career | Championship matches count under Vs bot like any offline duel. |
| Difficulty | Belongs to the season and leaves the quick-match setting alone. Each rival is that level with a few changed habits. |
| Names | The proposal's Rookie became Juno, because Rookie is a difficulty. |
| Venues and layout | Seven different venues in a drawn order, always on Standard. |
| Rewards | None. All cars and cosmetics stay unlocked. |

### Where the code lives

- [PaddleSeason.h](../Source/PaddleLeague/Private/PaddleSeason.h) — schedule, simulation, standings and checks on a loaded season. It needs no world or screen.
- [PaddleRivals.cpp](../Source/PaddleLeague/Private/PaddleRivals.cpp) — names, cars, hints, strengths and how each one changes a level. The levels themselves are `FPaddleBotProfile::ForLevel` in [PaddleBot.cpp](../Source/PaddleLeague/Private/PaddleBot.cpp).
- [PaddleChampionship.cpp](../Source/PaddleLeague/Private/PaddleChampionship.cpp) — the versioned save, the match under way and the controller functions. A result counts only for the match that was started from the championship, and only once.
- [SPaddleChampionship.cpp](../Source/PaddleLeague/Private/SPaddleChampionship.cpp) — the screen. **Play → Championship** and `-Championship` both open it with `APaddlePlayerController::ShowChampionship()`.
- [PaddleChampionshipTest.cpp](../Source/PaddleLeague/Private/PaddleChampionshipTest.cpp) — the tests. `Championship.Strength` measures the rivals against a plain bot, but only with `-RivalDuels=<seeds>`, because it plays full matches.

## Playoffs

**Next.** Send the top four on. A suggested bracket pairs first with fourth and second with third. The winners meet in a final with a trophy presentation. The final table already marks the top four. Give eliminated players a season summary too.

- Raise `UPaddleChampionshipSave::CurrentVersion` and let version 1 seasons that have finished their rounds enter the playoffs.
- Test elimination, winning the final, the other semifinal after a reload, and leaving a playoff match.
- Decide where trophies and finished seasons are kept. Career is the natural place to look back at them.

**Later expansions** could include divisions, promotion and relegation, themed cups across venues and layouts, and championship cosmetics. Achievements could reward a first aerial goal, a clean sheet, a three-goal comeback or a goal at zero seconds.

## Original priorities and what changed

The impact and effort estimates below capture the original review. The last column reflects the repository on 21 December 2026. Features already available still have hands-on checks in [Tests still needed](../TODO.md#tests-still-needed).

| Rank | Feature | Impact | Effort | Status or next step |
| ---: | --- | --- | --- | --- |
| 1 | Single-player championship | Very high | Large | [Seven-round season](../README.md#championship) available. [Playoffs](#playoffs) are next. |
| 2 | Instant goal replays | Very high | Medium–large | [Playback and skipping](../README.md#instant-goal-replays) are available. [Saving favourites](MultiplayerRoadmap.md#019-saved-goal-replays-and-highlights) is proposed. |
| 3 | Achievements | High | Medium | Proposed. Recognise milestones across matches and seasons. |
| 4 | Offline 2v2 and co-op against bots | High | Large | [Flexible teams](../README.md#flexible-teams) cover offline 2v2 and friends playing together against bots. |
| 5 | Arcade modes and custom rules | High | Medium–large | Group the alternate layouts in an Arcade menu and offer reusable rule presets. |
| 6 | Garage presets and cosmetic unlocks | Medium | Medium–large | Save favourite combinations and reward challenge medals and championships. |

## Playtest handoff

The original automated challenge walkthrough completed the first six drills. A straight drive correctly failed Double touch and Flip reset. Successful player attempts at both tricks and medal balance still need hands-on checks. The bot walkthrough exercised a flip shot and airborne contacts at both ends on Raised Goals at 60 and 120 FPS.

Before tuning a season, [play full duels at all four levels](../TODO.md#driving-and-ball-control). Compare shots and saves on Standard and Raised Goals, check the Split Goals divider and watch tight turns in Reshuffle. Confirm the selector and saved choice with a physical controller. For regression checks, start with `PaddleLeague.Duel.BotInputs`, `PaddleLeague.Duel.BotLevels`, `PaddleLeague.Duel.MatchFlow`, `PaddleLeague.Menu.Career` and `PaddleLeague.Online.Career`.

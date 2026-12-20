# Solo roadmap and championship proposal

**Recommended next feature — a single-player championship.** A player can already learn a flip, earn a medal for it and use it to win a duel. Give that win a consequence. It could move the player into fourth place, qualify them for a semifinal and set up a rematch with the rival who beat them earlier.

This is a design proposal. The [live backlog](../TODO.md) tracks priorities and outstanding playtests. The [multiplayer roadmap](MultiplayerRoadmap.md) covers separate milestones.

## Where the game stands

- [Tutorial](../README.md#tutorial) teaches driving, ball tracking, flips and scoring on Standard and Raised Goals. The seven-step walkthrough landed in `0a9da07`.
- [Training challenges](../README.md#training-challenges) offer eight drills, animated previews, instant retries, medals and local personal bests. See `439c55c`.
- [Offline 1v1](../README.md#offline-1v1) offers Rookie, Amateur, Pro and All-Star. Amateur preserves the original opponent. Higher levels read rebounds, manage boost, flip into shots and challenge aerials. The same car physics apply to both drivers. See `f9a3edf`.
- [Career](../README.md#career) already stores local profiles, results, streaks and statistics. It gives each player a natural place to resume a season and look back at trophies.

## First season

**Proposed format.** The player and seven named rivals play a single round robin. Each driver plays seven matches, one against each opponent. Rotate venues between rounds. Keep the existing 1v1 rules and sudden-death overtime so every match has a winner.

1. Choose one difficulty for the season. Give each rival a recognisable car, colours and playing style. At the same difficulty, one rival might challenge early, another conserve boost for saves and a third look for aerials.
2. Show the next opponent, venue and league table before kickoff. After each finished match, resolve the other three fixtures in the round and show how the standings changed.
3. Save the schedule, results and progress for the active Career profile. On return, show the next unplayed fixture. A player should be able to finish a season over several sessions.
4. Send the top four to the playoffs. A suggested bracket pairs first with fourth and second with third. The winners meet in a final with a trophy presentation. Give eliminated players a season summary too.

### Example after four rounds

Illustrative names and results, using three points for a win and zero for a loss. The cutoff is between fourth and fifth. The tie there is a good reason to show the deciding statistic in the standings.

| Place | Driver | Played | Wins | Losses | Points |
| ---: | --- | ---: | ---: | ---: | ---: |
| 1 | Apex | 4 | 4 | 0 | 12 |
| 2 | **You** | 4 | 3 | 1 | 9 |
| 3 | Nova | 4 | 3 | 1 | 9 |
| 4 | Blitz | 4 | 2 | 2 | 6 |
| 5 | Drift | 4 | 2 | 2 | 6 |
| 6 | Echo | 4 | 1 | 3 | 3 |
| 7 | Vortex | 4 | 1 | 3 | 3 |
| 8 | Rookie | 4 | 0 | 4 | 0 |

**Decisions still open** include how to break ties, how to simulate rival fixtures, whether leaving a match counts as a forfeit and whether championship results also enter Career’s Vs bot table. The example uses provisional scoring and names.

## Where to start development

Build one playable round first. Start a season, play a real duel, update the table, close the game and resume at round two. Then finish the schedule, playoff bracket and trophy screen.

- Reuse the duel flow in [PaddleGameMode.cpp](../Source/PaddleLeague/Private/PaddleGameMode.cpp) and input decisions in [PaddleBot.cpp](../Source/PaddleLeague/Private/PaddleBot.cpp). Keep the season difficulty independent of the player's quick-match setting.
- Check [PaddleCareer.h](../Source/PaddleLeague/Private/PaddleCareer.h) and [PaddleCareer.cpp](../Source/PaddleLeague/Private/PaddleCareer.cpp) for profile ownership and how completed matches are recorded. Keep the full fixture list with the season. Career only retains 12 recent results per view.
- Verify that seven rounds produce 28 unique pairings, each driver plays once per round and no result is applied twice after a replay, reload or return from the results screen. Test a tie for fourth, elimination, winning the final and switching between two local profiles.

**Later expansions** could include divisions, promotion and relegation, themed cups across venues and layouts, and championship cosmetics. Achievements could reward a first aerial goal, a clean sheet, a three-goal comeback or a goal at zero seconds.

## Original priorities and what changed

The impact and effort estimates below capture the original review. The last column reflects the repository on 20 December 2026. Features already available still have hands-on checks in [Tests still needed](../TODO.md#tests-still-needed).

| Rank | Feature | Impact | Effort | Status or next step |
| ---: | --- | --- | --- | --- |
| 1 | Single-player championship | Very high | Large | Proposed above. Start with one saved round. |
| 2 | Instant goal replays | Very high | Medium–large | [Playback and skipping](../README.md#instant-goal-replays) are available. [Saving favourites](MultiplayerRoadmap.md#019-saved-goal-replays-and-highlights) is proposed. |
| 3 | Achievements | High | Medium | Proposed. Recognise milestones across matches and seasons. |
| 4 | Offline 2v2 and co-op against bots | High | Large | [Flexible teams](../README.md#flexible-teams) cover offline 2v2 and friends playing together against bots. |
| 5 | Arcade modes and custom rules | High | Medium–large | Group the alternate layouts in an Arcade menu and offer reusable rule presets. |
| 6 | Garage presets and cosmetic unlocks | Medium | Medium–large | Save favourite combinations and reward challenge medals and championships. |

## Playtest handoff

The original automated challenge walkthrough completed the first six drills. A straight drive correctly failed Double touch and Flip reset. Successful player attempts at both tricks and medal balance still need hands-on checks. The bot walkthrough exercised a flip shot and airborne contacts at both ends on Raised Goals at 60 and 120 FPS.

Before tuning a season, [play full duels at all four levels](../TODO.md#driving-and-ball-control). Compare shots and saves on Standard and Raised Goals, check the Split Goals divider and watch tight turns in Reshuffle. Confirm the selector and saved choice with a physical controller. For regression checks, start with `PaddleLeague.Duel.BotInputs`, `PaddleLeague.Duel.BotLevels`, `PaddleLeague.Duel.MatchFlow`, `PaddleLeague.Menu.Career` and `PaddleLeague.Online.Career`.

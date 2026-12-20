# Multiplayer roadmap

## Handoff for 0.16.3

**Next up is [0.17 Lobby Warm-up](#017-lobby-warm-up).** The four milestones below are in priority order, with no release dates attached. The [backlog](../TODO.md#multiplayer) tracks hands-on checks for existing features.

### What works today

- **Hosting.** Any player with the same private Friends build can host 1v1, 1v2 or 2v2. The host PC runs the simulation. Epic Online Services handles device sign-in, private lobby codes and relayed traffic. Closing the host ends the room. LAN is also available. The roadmap assumes this model without a rented server.
- **Match features.** The game supports [reconnecting](../README.md#reconnecting), [Quick Chat](../README.md#quick-chat), local [Career profiles](../README.md#career), [instant goal replays](../README.md#instant-goal-replays), [flexible teams and bots](../README.md#flexible-teams), [private series](../README.md#private-match-series) and [Team Awareness](../README.md#team-awareness). Teammates can see boost, off-screen direction, respawn time and kickoff roles, and use team-only tactical calls.
- **Since 0.16.** All 13 arenas have match introductions. Changes also include [SHIFT-01](../README.md#shift-01) movement and controls, camera and nameplate updates, positional audio, synchronized demolition effects and improved bot play near walls. Check these transitions when adding new match phases.
- **Builds.** Follow the [private online setup](../README.md#private-online-1v1-1v2-and-2v2). Keep the restricted client configuration outside Git. The [itch.io release notes](ItchPage.md#upload-channel) record the Friends build as `0.16.3-friends.74a0fdf`. Publishing a new build is a separate release step.

### Playtest evidence and remaining checks

An early real 1v1 worked well for both players. The guest reported one brief car glitch during a rapid double jump or flip at about 50 ms ping. Hits felt fine. Repeat the [two-PC test](../README.md#two-pc-playtest) with host and guest swapped. If it recurs, save the guest's [network CSV](../README.md#playtest-diagnostics) and match time.

At the 0.16 merge, 47 focused automated checks passed. A local bot series and a four-player loopback match with simulated 30, 75 and 150 ms guest round trips, jitter and 1% packet loss passed too. They covered kickoff roles, team chat, respawns, rejoining and rematches. Live Epic authentication and relay behaviour still need a [four-PC playtest](../README.md#four-pc-playtest) on the current build. Collect a baseline now for comparison in 0.20. Keep the physical controller and packaged HUD checks open.

## 0.17 Lobby Warm-up

Let the host start an optional shared warm-up on the selected court. Friends can join one at a time and drive straight onto the pitch with the same ball. Keep the existing lobby available for players who want to skip practice.

- Give everyone unlimited boost during practice. Preserve each player's solo Free Play preferences and the host's match boost setting.
- Show who is ready and let drivers ready up or withdraw their vote from the pitch. Keep the existing [lobby rules](../README.md#match-lobby) for team and settings changes.
- Keep the match clock stopped. Practice goals and touches leave the score, Career and series standings unchanged.
- When the last required player is ready, reset cars, ball and pads, restore match boost and start the [cinematic introduction](../README.md#cinematic-match-presentation). A player who skips the intro should still share the same kickoff clock as everyone else.

**Where to start.** [PaddleCar.cpp](../Source/PaddleLeague/Private/PaddleCar.cpp) currently blocks driving input in the lobby. [PaddleGameMode.cpp](../Source/PaddleLeague/Private/PaddleGameMode.cpp) handles ready votes, new matches and reconnects. Keep warm-up distinct from resuming a match so a reconnect preserves the score, clock and series. Extend [lobby tests](../Source/PaddleLeague/Private/PaddleLobbyTest.cpp) and [LAN tests](../Source/PaddleLeague/Private/PaddleLanTest.cpp) using the [worktree and port rules](../AGENTS.md).

**Playtest.** Start alone in a standard-boost 2v2 room, score during practice and have three friends join one at a time. Switch teams, ready up again and have one guest skip the intro. Confirm a single synchronized kickoff at 0–0 with the full clock, standard boost and correct roles. Repeat with warm-up disabled.

## 0.18 Spectator Mode

Let friends join a private match in progress as viewers, even when all four driver seats are taken. Offer a ball camera and a way to cycle through drivers.

- [PaddleEpic.cpp](../Source/PaddleLeague/Private/PaddleEpic.cpp) currently caps the Epic lobby at four members. The game session also caps connections at the driver count and rejects spectator-only joins. Separate room capacity from the four driver seats in both places.
- Preserve seats reserved for reconnecting drivers. Keep viewers out of ready checks, replay skips, rematch votes, team chat and Career results.
- Let friends rotate between watching and driving in the lobby between games. Test room capacity and reconnect behaviour before deciding how many viewers to support.

**Playtest.** Join a full 2v2 as a fifth person. Watch a goal, let the four drivers skip the replay, reconnect a driver and rotate into a free seat in the lobby.

## 0.19 Saved Goal Replays and Highlights

Let players save a favourite goal before the next kickoff clears it. The [instant replay buffer](../Source/PaddleLeague/Private/PaddleReplay.h) stores visual poses in memory. Persist the clip and the information needed to reconstruct the scene offline. Start with a local highlights library where players can identify a goal by scorer, arena and date, watch it again or delete it.

**Playtest.** Save a goal as a guest, finish the match and restart the game with the host offline. Check that the clip plays back with the right cars and score, leaves Career totals unchanged and can be deleted.

## 0.20 Multiplayer Reliability and Performance

Use the existing [F3 display](../README.md#network-display), [network CSVs](../Source/PaddleLeague/Private/PaddleNetworkStats.cpp) and [stress tests](../Tools/TestNetworkStress.ps1) to compare latency, jitter, packet loss and movement corrections. Add frame-time and bandwidth measurements for hosts and guests. Compare against earlier playtests, especially rapid double jumps and flips, replay transitions and disconnect recovery.

**Playtest.** Repeat 1v1 and 2v2 with simulated latency, jitter and packet loss, then run an extended four-driver match over Epic with an additional viewer. Include a mid-series reconnect and multiple rematches. Compare the score, clock, seats and series results on every PC. Record remaining issues in the [multiplayer test backlog](../TODO.md#multiplayer).

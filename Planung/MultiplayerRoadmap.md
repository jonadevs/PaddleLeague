# Multiplayer roadmap

The next goal is to let friends play together as soon as the host opens a room. These are proposed milestones after 0.16.1. The version numbers give the intended order, with no release dates attached.

The plan keeps one player's PC as host and uses the existing [private online connection](../README.md#private-online-1v1-1v2-and-2v2) or LAN. No rented server is planned.

## 0.17 Lobby Warm-up

Let the host start an optional shared warm-up on the selected court. Friends who join the room can drive straight onto the pitch and practise with the same ball while they wait for the other players.

- Show who is ready and let drivers ready up or withdraw their vote from the pitch. Keep the existing [lobby rules](../README.md#match-lobby) for team and settings changes.
- When the last required player is ready, reset cars, ball, boost and pads before the official kickoff countdown.
- Keep the match clock stopped. Practice goals and touches leave the score, [Career](../README.md#career) and [series standings](../README.md#private-match-series) unchanged.

**Playtest** — Start alone in a 2v2 room, score during practice and have three friends join one at a time. Switch teams, ready up again and confirm everyone starts the match at 0–0 with the full clock and the correct kickoff roles.

## 0.18 Spectator Mode

Let friends join a private match in progress as viewers, even when all four driver seats are taken. Offer a ball camera and a way to cycle through drivers.

- Preserve driver seats, including seats reserved for [reconnecting players](../README.md#reconnecting). Keep viewers out of ready checks, replay skips, rematch votes, team chat and Career results.
- Let friends rotate between watching and driving in the lobby between games. Check room capacity and reconnect behaviour before deciding how many viewers to support.

**Playtest** — Join a full 2v2 as a fifth person. Watch a goal, let the four drivers skip the replay, reconnect a driver and rotate into a free seat in the lobby.

## 0.19 Saved Goal Replays and Highlights

Let players save a favourite [instant goal replay](../README.md#instant-goal-replays) before the next kickoff clears it. Start with a local highlights library where players can identify a goal by scorer, arena and date, watch it again or delete it.

**Playtest** — Save a goal as a guest, finish the match and restart the game with the host offline. Check that the clip plays back with the right cars and score, leaves Career totals unchanged and can be deleted.

## 0.20 Multiplayer Reliability and Performance

Measure how the host and guests experience the same match. Use [network diagnostics](../README.md#network-display) to compare frame times, network traffic and movement corrections before and after fixes. Pay particular attention to rapid double jumps and flips, transitions into replays and recovery after a disconnect.

**Playtest** — Repeat 1v1 and 2v2 with simulated latency, jitter and packet loss, then run a [four-PC playtest](../README.md#four-pc-playtest) over Epic. Include a viewer, a mid-series reconnect and multiple rematches. Compare the score, clock, seats and series results on every PC. Record remaining issues in the [multiplayer test backlog](../TODO.md#multiplayer).

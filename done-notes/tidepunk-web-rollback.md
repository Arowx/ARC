# Request from Tidepunk: real-time (rollback) matches in the web build, over WebSocket through the relay

**Why.** Tidepunk is a two-player RTS on `ARC_NET_ROLLBACK` (20 ticks a second, `max_rollback` 12). Its web build runs, but
it cannot play a match: a browser has no UDP, so `arc_net_host_online()` refuses a rollback room
(`src/arc_net.c`, "real-time (rollback) matches need UDP"), and a web build that joins one plays alone
(`src/arc_rollback.c`, `#if !NET_SOCKETS`). We want web players to play each other, and Windows players.

The simulation is ready for it: with ARC 0.10.41, the same seed and script gave the same state hash (every byte of the
game state) in the web build and in the MSVC headless build, after 1200 ticks of AI against AI and after a 700-tick
battle with 567 shots.

**Ask.**

1. **Rollback datagrams over the room's WebSocket.** A player without UDP sends its `FWD` datagrams to the relay as
   messages on the WebSocket it already has for the room, and gets the `FROM` ones back the same way. The payload can stay
   as it is. The connection is already tied to a slot, so it needs no `REG`, address or token check.
2. **The relay bridges the two.** For each target slot it uses UDP if that player has registered an address, else that
   player's WebSocket. So web to web, web to desktop and desktop to desktop all work in one room.
   - `r->ua[slot].known` is required on both ends today; it would become "has a UDP address or a live WebSocket".
   - A web player has no public address: leave it out of `PEERS`, and nobody tries to punch to it. Desktop pairs keep
     hole punching as now.
   - The web player may be the hub (it is when it hosts), so hub duties must work over WebSocket too.
3. **`arc_net_host_online()` and `arc_net_join_online()` work for rollback on the web**, with the same calls, events, lobby
   panel, ready flags and drop rules as on desktop. No new API for games.
4. **Do not let old datagrams pile up.** TCP delivers everything in order, so after a stall the queued ones are stale, and
   each one already repeats every input not yet acknowledged. Please keep only the newest datagram per target when a link
   is behind (`bufferedAmount` in the browser, the connection's send queue in the relay), and never drop or delay
   the room's own commands because of them.
5. **Limits.** These messages should count against the relay's datagram allowance, not `--rate-msgs` (200 a second), so a
   60 Hz match with three or four players is not cut off. A desktop match must keep working when the relay is behind a
   TLS proxy for web players and reached directly by desktop players.
6. **A test switch.** `--net-no-udp` on desktop builds: act like a browser and use WebSocket for datagrams, so all of this
   can be tested headless without one. `--net-sim` lag, jitter and loss should apply on this path too (loss as a stall,
   as on the other TCP and WebSocket links).
7. **In the dump:** `net.rollback.online.peers[].path` = `"websocket"` when this machine's own datagrams go that way.
8. `ARC_HAS_WEB_ROLLBACK`, and the "Browsers: no UDP" notes in `docs/RELAY.md`, `docs/MULTIPLAYER.md` and `arc.h` updated.

If the relay is older and cannot do this, a web host or joiner should be refused with a clear message (the welcome's
capability byte could say so) instead of playing alone.

**Must not change.** LAN matches, desktop online matches (UDP, hole punching, relay fallback), turn-based sessions, and the
results of a rollback match. `tests/rollback_test.py`, `tests/relay_test.py` and `tests/relay_rollback_test.py` pass as before.

**Not asked for.** WebRTC, TLS on desktop, or rejoining a rollback match. One thing to know: the web main loop follows
`requestAnimationFrame`, which browsers pause in a hidden tab, so a player who switches tabs would presumably be dropped
after 3 s. Tidepunk will handle that with a warning for now; a way to keep a match alive in a hidden tab can be a later
request.

**Game side.** Ready: rollback with `save_state` / `load_state`, all orders as inputs, a setup room, and
`tools/net_test.py`, which compares state hashes between two processes. To do once this is in: set
`arc_net_desc.relay`, show the room code, and test web against Windows with a relay on this PC, before renting a server.

## Acceptance

The real test needs a relay and several processes, so please add these to `tests/relay_rollback_test.py`, with its usual
80 ms / 5 % / 20 ms and 3000 ticks. Each one: the same final state hash and game dump on every machine, `desync_tick` < 0, and
no rollback deeper than the window.

- `ws_both`: two players, both `--net-no-udp`.
- `ws_joiner`: a UDP host, a `--net-no-udp` joiner.
- `ws_hub`: a `--net-no-udp` host, a UDP joiner.
- `ws_three`: three players, one of them `--net-no-udp`; the two UDP players still talk as they do today.
- `ws_drop`: the `--net-no-udp` player is killed; the other is told and plays on, as in `drop`.
- `ws_stall`: a `--net-no-udp` link that hangs for 1 s; the match goes on afterwards with no growing delay.
- With `--web`: the netarena web build in headless Chromium against a desktop build, same hash at the end.

This block only checks that rollback itself is unchanged; it should pass before and after:

```arc-check
game samples/netarena/netarena.c
args --net-synctest 8
do step 300
expect game.tick == 300
expect game.rules_hash == "c13fd04a"
```


---
_Generated by [Claude Code](https://claude.ai/code)_


## Done in ARC 0.10.43

Real-time (rollback) matches work in the web build, web to web and web to desktop in one room, with either hosting. Same
calls, events, lobby, ready flags and drop rules: nothing to change in the game.

**Do this first:** run the new `arc_relay` (`build/arc_relay`, `build\arc_relay.exe`). An older relay can't carry these matches, and
a web player is then refused: `arc_net_status()` is `ARC_NET_REFUSED`, `ARC_NET_EV_REFUSED` arrives, and `arc_net_message()` has the
reason. Desktop players should be on 0.10.43 too.

- **The path:** a player without UDP sends its datagrams as `M_DGRAM` messages on the room's own link. The relay passes each one on by
  UDP to a player that has registered an address, else over that player's link. Web players aren't in `PEERS`; desktop pairs still
  punch through and talk directly.
- **Only the newest datagram waits** when a link is behind, per sender, in the browser and in the relay. Room commands are never
  replaced or held back.
- **Limits:** they use the room's datagram allowance (600 a second per player), not `--rate-msgs`. Past it they are dropped and
  counted as ordinary messages, so a flood is still cut off.
- **`--net-no-udp`** makes a desktop build do as a browser does. `--net-sim` works on that path: lag and jitter without reordering,
  loss as a stall. New: `stall_at=TICK,stall_ms=MS` hangs the link alone.
- **Dump:** `net.rollback.online.peers[].path` is `"websocket"`, with `sent_websocket` and `replaced`. `ARC_HAS_WEB_ROLLBACK` (1043).

**What to expect in play.** A lost packet holds a WebSocket up for a moment, so a poor connection waits more than UDP does. At the
test's 80 ms / 5 % / 20 ms, 3000 ticks (50 s of play) took 50 s for two desktop players and about 60 to 70 s when one or both had no UDP;
three players took 64 s all on UDP and 82 s with one without.

**Checked (Linux).** `tests/relay_rollback_test.py --web`: 118 checks, all pass. It has `ws_both`, `ws_joiner`, `ws_hub`, `ws_three`, `ws_drop`,
`ws_stall`, and also `ws_old` (an older relay), `ws_queue` (a player that stops reading: 145 of 2300 datagrams reached it, ending
with the newest, and every room command), `web` and `web_host` (the netarena web build in headless Chromium joining and hosting a desktop
build, same hash at tick 3000). `rollback_test.py` (118), `relay_test.py --web` and `net_test.py` pass; the netarena synctest block gives
`c13fd04a` as before.

Not tried: a real relay over the internet behind a TLS proxy, Firefox or Safari, and phones.

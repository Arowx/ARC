# Request from Traitors: raise the multiplayer player cap from 8 to 16

**Why.** Traitors is a social deduction game (in the style of Werewolf) played online through `arc_relay` with
simultaneous turns. These games work best with 8 to 16 players, about one traitor per four. Today
`ARC_NET_MAX_PLAYERS` is 8 (`include/arc.h`), mirrored by `NCORE_MAXP 8` (`src/arc_net_core.h`). `arc_net.c` clamps
`desc.max_players` to 8, and so does the relay (`tools/arc_relay/arc_relay.c`, room create). A room of 12 can't be made.

**Ask.**
- Raise `ARC_NET_MAX_PLAYERS` and `NCORE_MAXP` to 16 for turn-based sessions (LAN and relay). `arc_net_desc.max_players`
  becomes 2..16, and 0 still means the maximum.
- Widen the per-player bitmasks that are `uint8_t` today: `net_view.done` (who has ended a simultaneous turn) and
  `net_hrow.have` (desync hash rows), plus their `(uint8_t)(1u << p)` casts. Use `uint16_t` or `uint32_t`.
- Player counts and slots already go on the wire as `u8`, so they're fine. Check every message that carries a mask
  or a fixed `NCORE_MAXP`-sized list (`M_PINGS`, hash rows, `TURN_DONE`), and bump `NET_PROTO` so old and new builds
  refuse each other cleanly instead of desyncing.
- Real-time rollback keeps its own lower cap (`ARC_NET_ROLLBACK_PLAYERS` / `RB_MAXP`) unchanged.
- The ready-made lobby and `arc_net_turn_waiting()` text must handle 16 names without overflowing (`arc_net_ev.text` is 160 chars).
- Must not change: 2-to-8-player games behave and save logs as before (apart from the protocol bump), and the relay's
  memory per room stays small.
- Add an `ARC_HAS_*` macro (or say which `ARC_VERSION_NUM`) so the game can `#if` on 16.

**Game side (ready / to do).** The game uses `ARC_NET_TURNS_SIMULTANEOUS` for votes and night actions, sizes its arrays with
`ARC_NET_MAX_PLAYERS`, and sets `d.max_players = 16` once this lands. Until then it caps rooms at 8.

## Acceptance

arc-check runs one process, so this is a headless script with 12 players on one relay (the relay test harness in
`tests/test_v085_relay.c` could do the same in-process):

```sh
./build.sh relay && ./build.sh headless   # netturns sample, with d.max_players = 16
build/arc_relay --port 47880 --max-conns-per-ip 64 &
build/netturns_headless --headless --net-name P0 --net-relay ws://127.0.0.1:47880 \
  --cmd "net host_online; net wait players 12 30; net start; net wait turn_number 3; net sync; net players; quit"
# 11 more: --net-name P1..P11 --cmd "net join_online CODE; net wait turn_number 3; net sync; dump; quit"
```

Expect: all 12 joined (`net players` prints 12 `ARC net player` lines, indexes 0..11), the relay log says
`up to 16 players`, simultaneous turns 1 and 2 end only after all 12 called `net end_turn`, no `ARC error desync`, and
a 17th join is refused with a "room is full" message.


## Done in ARC 0.10.31

- `ARC_NET_MAX_PLAYERS` and `NCORE_MAXP` are 16 for turn-based sessions, LAN and relay; `arc_net_desc.max_players` is 2..16 and 0 means 16. Rollback keeps `ARC_NET_ROLLBACK_PLAYERS` (4). `ARC_HAS_NET_16_PLAYERS` 1031 (`ARC_VERSION_NUM` 1031).
- Masks widened to 16 bits: `net_view.done`, `net_hrow.have`, the client's `desync_have` (and their casts). `M_PINGS`, `DESYNC` and the welcome already carried counts and indexes as `u8`, so they were fine; `TURN_DONE` carries no mask (the turn is a sequenced entry).
- `NET_PROTO` 2: old and new builds (and relays) refuse each other with the "another network protocol" message; the relay's refusal names its protocol and says ARC 0.10.31 or later.
- 2-to-8-player sessions: the session view's bytes (hashed with the game, kept in snapshots) include slots 8-15 only once one is used, so up to 8 players give the same bytes and hashes as before.
- Relay memory per room: the desync ring is about twice as large (at most ~140 KB a room, made only once a room plays); the rest is small arrays.
- Lobby: scrolls when more than 8 players are listed and shows "N / max players"; `arc_net_turn_waiting()` / the "waiting for" text fits 16 indexes in 160 chars.
- Acceptance (netturns gains `--max-players N`, default 4): 12 players on one relay, all 12 listed (0..11), relay log `up to 16 players`, simultaneous turns 1 and 2 ended only after all 12 `net end_turn`s, no `ARC error`, the 12 `game` sections equal. Then 16 players with a 17th refused (`the game is full`, client and relay log). Also 10 players over a LAN. Self-test `tests/test_v1031.c`.
- Traitors: set `d.max_players = 16` under `#if ARC_HAS_NET_16_PLAYERS`; the game, the relay you use and every player need 0.10.31 or later.

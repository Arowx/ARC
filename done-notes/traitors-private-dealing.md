# Request from Traitors: private per-player messages and secret dealing over the relay

**Why.** In Traitors (a Werewolf-style game) each player must see only their own role, and the traitors talk among
themselves at night. Today every ARC net command goes to every machine and runs through `command()` on all of them
(deterministic lockstep), so every client holds every role. A player could read them all with `dump`, a memory viewer
or the command log. There is no way for one machine to send something that only one or some players receive.

**Ask.** Two pieces. Both live outside the sequenced command stream, so lockstep and the desync hashes are untouched.

1. **Private messages (whispers).**
   - `bool arc_net_whisper(uint32_t to_mask, const char *text);` sends `text` (up to about 1 KB) only to the players in
     `to_mask`. The host or relay forwards it and never echoes it to anyone else.
   - The receiver gets `ARC_NET_EV_PRIVATE` with `player` = the sender, `text` = the message (or a larger buffer read with
     `arc_net_private_text()` if 160 chars is too small), and `sequenced = false`.
   - Each whisper carries the sequence number it was sent after (`ev.seq`), so the game can tell which phase it belongs to.
   - Whispers aren't written to the public command log. Each receiver keeps its own in a separate private log, so a
     rejoining player gets back the whispers addressed to them (the relay keeps them per slot, like the room log).
   - Uses: the traitors' night chat (mask = the traitors), and private night results (the "seer" learns one role).

2. **Secret deal (no trusted player).** A player-host can't deal roles, because the host is also a player and would see
   them all. So the relay (or the LAN host, which is a documented weaker case) deals:
   - `bool arc_net_deal(const char *const *cards, int n);` (host only, after the start) gives the relay `n` >= the number of
     players card strings (for example "traitor", "faithful", "faithful", ...). The relay shuffles them with its own
     randomness and gives each player in the match one card by whisper: `ARC_NET_EV_DEALT`, text = my card.
   - At the same time the relay puts one sequenced public entry into the stream: a commitment per player,
     `hash(card || per-player salt)`, which every machine sees through a new event or `arc_net_deal_commit(p)`. The card
     and salt are whispered to the owner.
   - Revealing: `arc_net_reveal()` sends a sequenced command with my card and salt. Every machine checks it against the
     commitment, and `ARC_NET_EV_REVEALED` gives `player`, `text` = card, and a `valid` flag. A player can't lie about
     their role when they're banished.
   - Determinism: game rules that depend on a hidden role only run once that role is revealed. Until then the game state
     holds just the commitments, which are the same on every machine.

- Agent commands for tests: `net whisper MASK TEXT`, `net deal CARD...`, `net reveal`, `net wait private`, and a
  `private` section in `dump` (this machine's received whispers and card).
- Must not change: existing commands, logs, resume, desync reports, and rollback mode. A relay without the feature refuses
  `whisper`/`deal` cleanly (`arc_net_whisper` returns false), and `NET_PROTO` or a capability flag tells them apart.
- Security note for the docs: this protects against curious players inspecting their own client. It doesn't protect
  against someone running the relay. On LAN the host machine sees everything.

**Game side (ready / to do).** The game will deal roles with `arc_net_deal` at match start, keep only its own card plus
the public commitments in its state, use whispers for traitor chat and seer results, and call `arc_net_reveal` when a
player is banished or murdered. Until this lands it accepts the risk (everyone's client knows every role).

## Acceptance

arc-check runs one process, so this is a headless script with 4 players on one relay:

```sh
build/arc_relay --port 47880 &
build/netturns_headless --headless --net-name A --net-relay ws://127.0.0.1:47880 \
  --cmd "net host_online; net wait players 4 30; net start; net deal traitor faithful faithful faithful; \
         net wait private; net whisper 0b0110 hello-b-and-c; net wait turn_number 2; net reveal; net sync; dump a.json; quit"
# B, C, D: net join_online CODE; net wait private; ...; net sync; dump b.json / c.json / d.json; quit
```

Expect:
- each dump's `private.card` is one of the cards, exactly one dump holds "traitor", and the others never appear in
  any other machine's dump, command log or `--net-verbose` output;
- `hello-b-and-c` appears in b.json's and c.json's `private.whispers` only, not in a.json's or d.json's;
- after A's `net reveal`, every dump shows A's revealed card with `valid == true`, and the four `game` sections are equal;
- a forged reveal (a card that doesn't match the commitment) gives `valid == false` everywhere;
- a player who leaves and rejoins gets their card and their whispers back;
- no `ARC error desync`.


## Done in ARC 0.10.32

- **Whispers:** `bool arc_net_whisper(uint32_t to_mask, const char *text)` (up to 1024 bytes) goes to the masked players only; they get `ARC_NET_EV_PRIVATE` (player = sender, `seq` = what the sender had applied, `sequenced = false`, text = its start; `arc_net_private_text()` = all of it). Not in the command log; the host / relay keeps each player's private log (up to 4096) and a rejoining player gets theirs again (ids, so nothing twice).
- **Deal:** `bool arc_net_deal(const char *const *cards, int n)` (the room's host, after the start, n >= players): the relay shuffles with its own randomness (SHA-1 over a `/dev/urandom` key, apart from the room-code generator) and gives each player one card privately: `ARC_NET_EV_DEALT`, `arc_net_my_card()`. One sequenced `deal` entry carries the commitments `SHA-1("SALT|CARD")` (128-bit salt, sent only to the owner): `ARC_NET_EV_DEAL` and `arc_net_deal_commit(p)` everywhere.
- **Reveal:** `arc_net_reveal()` sends a sequenced `reveal` entry (salt and card); every machine checks it: `ARC_NET_EV_REVEALED` with the new `arc_net_ev.valid`, and `arc_net_revealed(p, &valid)`. A forged card is `valid == false` everywhere; a second reveal is refused. Commitments and reveals are in the hashed session view (only after a deal, so other sessions hash as before).
- **Compatibility:** a capability byte on the welcome (`arc_net_private_supported()`); a 0.10.31 relay or host gets `false` from whisper / deal with a message, and otherwise 0.10.31 and 0.10.32 still play together (no protocol bump). `ARC_HAS_NET_PRIVATE` 1032.
- **Agent commands:** `net whisper MASK TEXT` (0b0110 / 0x6 / 6), `net deal CARD...`, `net reveal [CARD]` (a CARD other than yours tests the check), `net wait private [N]` (at least N private messages, the card counting). `dump`: `net.private` (card, whispers), `net.deal` (commits, revealed: player, card, valid), `net.private_supported`. (Under `net`, not at the top level.)
- **Acceptance (netturns_headless, relay, 4 players, run four times):** each `net.private.card` one of the cards, exactly one "traitor", and no card in another machine's dump, log or the relay log until its owner revealed it; `hello-b-and-c` in b's and c's whispers only; after A's `net reveal` every dump shows A's card with `valid: true`; D's `net reveal notmycard` gives `valid: false` everywhere; the four `game` sections equal at the same sequence number; B left and rejoined and got its card and the whisper back; no desync. Also 3 players on a LAN, and a 0.10.31 relay refusing whisper / deal cleanly. Self-test `tests/test_v1032.c`.
- **Notes:** the "waiting for the match" detail: a script that rejoins should `net wait started` before ending a turn. Security: this stops players reading roles from their own client; whoever runs the relay could see them (it deals), and on a LAN the host machine deals and forwards. A relay restart loses the private logs (the room log comes back as before).
- **Traitors:** deal with `arc_net_deal` after the start, keep your card plus the public commits / reveals in state, whisper seer results and other private news, `arc_net_reveal()` on banishment or murder; guard with `#if ARC_HAS_NET_PRIVATE`. Players, the relay and the host all need 0.10.32.
- **Not covered, needs a decision:** the traitors' night chat needs a whisper mask of "the traitors", but only the relay knows who holds which card, so no player can make that mask. A follow-up could have the relay tell the holders of the same card who the others are (for example a deal option for "cards whose holders know each other"), or route a whisper to "everyone holding card X" without telling the sender. Say which and it can go in the next release.

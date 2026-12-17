# Request from Traitors: send a sequenced command "as a card", without the sender's name

**Why.** 0.10.32's relay deal keeps every human's role secret, but the Traitors still have to *act* on the shared game
state: each night they choose a victim, and every machine must apply "murder Bob" at the same point. Today the only way
is `arc_net_command`, and every command in the stream carries its sender (`arc_net_command_from()`, the command log,
`--net-verbose`). Whoever sends the murder exposes themselves as a Traitor to anyone who reads their own client's
log. Whispers don't help: they're private, but the murder has to be public and sequenced.

**Ask.**
- `bool arc_net_command_as_card(const char *card, const char *text);` (`ARC_NET_FREE` flags variant too if needed).
  The host / relay checks that the sender holds `card` in the current deal. If they do, it sequences the command with
  **no sender**. Otherwise it's refused (`ARC_NET_EV_REFUSED` for the sender only, the usual way).
- Applying it: `arc_net_command_from()` returns `ARC_NET_FROM_CARD` (or -3, any value that can't be a player), and a new
  `arc_net_command_card()` returns the card name ("traitor"). It's the same in the command log, `--net-verbose`, desync
  reports and rejoin backlogs: no player index anywhere on the wire to other players or in their logs.
- Simultaneous turns: it doesn't count as the sender ending their turn, and it's allowed from a player who has already
  ended the turn (the night timer ends everyone's turn at the same time, so nobody learns who acted). Or it follows the
  normal turn rules, whichever is simpler. Say which.
- Rate and ordering: the same as ordinary commands. If several holders send, all are sequenced and the game decides.
- Before a deal, or with no such card: refused. Against an older relay: returns false (as whisper and deal do).
- Pairs well with the 0.10.33 "fellow holders learn each other" deal option: Traitors whisper among themselves to
  agree, then one sends `murder N` as the card.
- Must not change: existing commands, logs and hashes when it isn't used. The relay still never logs cards.

**Game side (ready / to do).** Traitors (0.10.32 build) deals roles with `arc_net_deal`. Its night pick is
`pick SEAT` sent with `arc_net_command`, which today marks the sender as a night actor in public state. With this,
the night pick becomes `arc_net_command_as_card("traitor", "pick SEAT")` and the rules accept a pick whose sender is
the card. Nothing else in the game changes.

## Acceptance

arc-check runs one process, so this is a headless script with 4 players on one relay (netturns or Traitors):

```sh
build/arc_relay --port 47880 &
# A hosts: net host_online; net wait players 4 30; net start; net deal traitor faithful faithful faithful; net wait private
# each player: net cmd_as_card traitor "order hello"; net sync; dump; net log log_X.txt
```

Expect:
- exactly the one "traitor" holder's `cmd_as_card` is applied (`order hello` once, on all 4 machines, same `rules_hash`);
  the three faithful players' attempts are refused to them alone;
- in every machine's `net log`, `--net-verbose` output and dump, the applied entry has no player index, and nothing
  else (timing aside) ties it to the sender;
- inside `command()`, `arc_net_command_from() == ARC_NET_FROM_CARD` and `arc_net_command_card()` is "traitor";
- a player who rejoins gets the entry in their backlog, still without a sender;
- no `ARC error desync`.


## Done in ARC 0.10.33

- `bool arc_net_command_as_card(const char *card, const char *text)`: the host / relay checks the sender holds `card` in the current deal (it now keeps the deal, never sent or logged) and sequences a `card` entry with **no sender**: from `ARC_NET_FROM_CARD` (-3). Inside `command()`: `arc_net_command_from() == ARC_NET_FROM_CARD`, `arc_net_command_card()` = "traitor". The same -3 in the command log, `--net-verbose`, desync reports, rejoin backlogs and the relay's `--verbose` log. No flags variant needed: it ignores turns.
- **Turns:** it ignores them: allowed from a player who has already ended the turn, and it doesn't end the turn (so the night timer ends everyone's turn together). Several holders sending: all sequenced, the game decides.
- **Refusals:** without the card (or before a deal) it's refused on the sender's own machine first, so nothing goes out (`ARC_NET_EV_REFUSED`, to them alone); the host / relay check again (their refusal is flagged so it doesn't touch the sender's in-flight count). The sender's own machine never counts it as its own, so nothing local ties it to them either. Against a 0.10.32 relay: returns false with a message.
- **Fellow holders (the #30 night-chat gap):** `arc_net_deal_ex(cards, n, known, nk)` tells the holders of each `known` card who else holds it (`ARC_NET_EV_FELLOWS`, `arc_net_fellows()` mask); nobody else learns anything. Agent: `net deal traitor traitor faithful faithful known=traitor`.
- `ARC_HAS_NET_CARDS` 1033 (`ARC_VERSION_NUM` 1033). Agent: `net cmd_as_card CARD TEXT`. netturns' `order` logs a card command as `CARD:order`.
- **Acceptance** (4 players on a relay, each `net cmd_as_card traitor order hello`): with one traitor, `order hello` applied once on all 4 (same `rules_hash`/game), the three faithful refused to them alone; with two traitors and `known=traitor`, the two learned each other and both orders applied. In every machine's `net log` and `--net-verbose` output the entry is `-3 card 7:traitor order hello`, including a player who left and rejoined (backlog). No `ARC error desync`. Also a LAN pair. Self-test `tests/test_v1033.c`.
- **Traitors:** night pick = `arc_net_command_as_card("traitor", "pick SEAT")`; in `command()` accept a pick when `arc_net_command_from() == ARC_NET_FROM_CARD && !strcmp(arc_net_command_card(), "traitor")`. Deal with `arc_net_deal_ex(..., (const char *[]){ "traitor" }, 1)` and whisper the traitors' chat to `arc_net_fellows() | (1u << me)`. Guard with `#if ARC_HAS_NET_CARDS`. The players and the relay need 0.10.33. On a LAN the host machine sees who sent it; a relay's operator could too.

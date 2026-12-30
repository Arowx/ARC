# Multiplayer (0.8): deterministic maths, turn-based LAN sessions

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Multiplayer (0.8): deterministic maths, turn-based LAN sessions** · [quick reference](../QUICK.md) · [full API](../API.md)


---- Deterministic maths ----
   The C library's sinf, expf, powf... differ in the last bit between compilers and platforms (MSVC, glibc, MinGW,
   Emscripten), so two machines running the same rules drift apart. These are computed by ARC itself and give the same
   bits everywhere (built with -ffp-contract=off, as build.sh does; never -ffast-math), within 1 ulp of the exact result.
   In a multiplayer game use them (and plain + - * / and arc_sqrtf, which IEEE makes exact) for everything that changes
   game state; drawing can keep using anything. ARC's own helpers (arc_m4_rotate_*, quaternions, arc_v3_len...) still use
   the C library so old games draw exactly as before: don't feed their results into game state of a multiplayer game.

```c
ARC_API float arc_sinf(float x);
ARC_API float arc_cosf(float x);
ARC_API float arc_tanf(float x);
ARC_API float arc_asinf(float x);
ARC_API float arc_acosf(float x);
ARC_API float arc_atanf(float x);
ARC_API float arc_atan2f(float y, float x);
ARC_API float arc_sqrtf(float x);
ARC_API float arc_hypotf(float x, float y);
ARC_API float arc_expf(float x);
ARC_API float arc_exp2f(float x);
ARC_API float arc_logf(float x);
ARC_API float arc_log2f(float x);
ARC_API float arc_log10f(float x);
ARC_API float arc_powf(float x, float y);
ARC_API float arc_floorf(float x);
ARC_API float arc_ceilf(float x);
ARC_API float arc_roundf(float x);    // halfway cases away from zero
ARC_API float arc_truncf(float x);
ARC_API float arc_fmodf(float x, float y);
ARC_API float arc_fabsf(float x);
```

---- Sessions: turn-based multiplayer over a LAN, hosted by a player's own game ----
   The game's rules already run on text commands (its command() callback, as agents type them). In multiplayer a command
   is the network message:
     - The game calls arc_net_command("move 3 5 7") instead of changing its state. The host gives every command the next
       sequence number and sends it to everyone, the sender included; every machine (the host too) applies them strictly
       in sequence order through the game's own command() callback.
     - Where: at the start of a tick, after input is read and before tick() (and before the tile editor): every command
       that has arrived is applied then, in order. A game without arc_app.net_event stops the batch after each sequenced
       event (start, join, leave, turn...), so tick() sees that event (arc_net_event) before any later command.
       A command takes effect one tick after arc_net_command at the soonest; different machines apply it on different
       ticks, so the rules must not depend on when: change game state ONLY in command() (and in the sequenced events),
       never in tick(). tick() may animate, but whatever it changes is not game state (keep it out of net_state).
     - Inside command(), arc_net_command_from() is the player who sent it (-1 for commands typed by an agent or the
       console, which are applied at once on this machine only) and arc_rand_*() draws from the match's own generator
       (seeded from the host's seed), so random rules (hit rolls) agree everywhere whatever tick() drew.
     - Offline (no session) arc_net_command applies locally the same way (next tick, through command()), so
       single-player code needs no branches. Offline the local player is 0, the only player, and it is always its turn.
   Turns alternate: player 0 (the host) first, then by player index, skipping players who are not connected. Commands from
   a player whose turn it isn't are refused by the host (an ARC_NET_EV_REFUSED event for the sender), except those sent
   with ARC_NET_FREE (chat, ready, lobby settings). Before the match starts only free commands are accepted. If the
   player whose turn it is drops out, the turn waits for them (they can rejoin and carry on); the host may end it for them
   with arc_net_turn_end(). Join, leave, rejoin, ready, name, start and turn changes are part of the same sequence, so
   every machine sees them at the same point.
   Joining needs the same game name, game version string and ARC version as the host (else both sides get a clear
   "version mismatch" message). A player who drops out and comes back (same name, or the same running game) gets the
   commands they missed and catches up at once (arc_net_catching_up() is true meanwhile: skip sounds and effects).
   Desyncs: after every applied command each machine hashes its state (arc_app.net_state, else save_state, else the dump's
   "game" object, plus ARC's own session state) and sends the hash to the host. On a mismatch every machine prints
   "ARC error desync seq=N tick=T", gets ARC_NET_EV_DESYNC, and writes a report folder (net_desync/seqN_pP/, or
   --net-report DIR): info.json (hashes), dump.json, log.txt (the command log), state.bin (the hashed bytes) - all taken
   at the same sequence number on every machine, so an agent can diff them.
   Transport: TCP (port ARC_NET_PORT, or desc.port), LAN discovery over UDP (port ARC_NET_PORT + 1), polled once a frame on
   the main thread. Windows loads ws2_32.dll at run time (no extra libraries to link). The web build has no LAN sessions
   (browsers cannot accept connections): without a relay arc_net_host / arc_net_join fail with status
   ARC_NET_UNAVAILABLE; offline arc_net_command still works. With a relay set they go online (0.8.5, "Online" below).
   Agent commands: net host [PORT] | net join ADDR | net find | net games | net leave | net status | net players | net name NAME |
   net ready [0|1] | net start | net cmd TEXT | net free TEXT | net end_turn | net log [FILE] | net resume FILE |
   net sync | net wait started|turn|turn_number N|connected|players N|seq N|desync|status NAME [SECONDS] (scripts pause until
   then; `players N` = exactly N connected; `turn` = my turn with nothing of mine in flight) | net wait time SECONDS (0.8.5:
   real seconds, the network running).
   `dump` gains a "net" object. --net-sim lag=MS,jitter=MS,loss=P,drop_at=TICK,rejoin_at=TICK,timeout=MS,seed=N
   simulates a bad network on this machine's sends (deterministic for a seed). See docs/MULTIPLAYER.md.

```c
#define ARC_NET_PORT 47800
```

0.10.31: 16 (was 8) for turn-based sessions, LAN and relay; since 0.10.50 for real-time rollback too.
   Builds before 0.10.31 and after cannot play together (network protocol 2: refused with "a different ARC").

```c
#define ARC_NET_MAX_PLAYERS 16
enum { ARC_NET_OFFLINE, ARC_NET_HOSTING, ARC_NET_JOINING, ARC_NET_CONNECTED, ARC_NET_LOST, ARC_NET_REFUSED, ARC_NET_UNAVAILABLE };
enum { ARC_NET_FREE = 1 };    // arc_net_command_ex flags: allowed whoever's turn it is, and before the match starts
typedef struct { int port; const char *name; const char *game; const char *version; int max_players; uint64_t seed; void *user; int mode; int input_delay; int max_rollback; const char *relay; int turns; } arc_net_desc;
ARC_API void arc_net_setup(const arc_net_desc *d); /* describe this game once (in init): game, version, port, players; used by
arc_net_host(NULL), arc_net_join, the lobby and the `net` agent commands */ ARC_API bool arc_net_host(const arc_net_desc *d);
ARC_API bool arc_net_join(const char *address); /* "192.168.1.20", "pc-name:47800", "localhost"; while ARC_NET_LOST
(or with the same address again) it rejoins and catches up */ ARC_API void arc_net_leave(void);
ARC_API int arc_net_status(void);    // ARC_NET_OFFLINE / HOSTING / JOINING / CONNECTED / LOST / REFUSED / UNAVAILABLE
ARC_API const char *arc_net_status_name(int status);    // "offline", "hosting"...
ARC_API const char *arc_net_message(void);    // why the last refusal or loss happened ("" if none)
ARC_API const arc_net_desc *arc_net_desc_get(void);    // the host's settings (client: the name, game and version it joined)
ARC_API bool arc_net_is_host(void);
typedef struct { int index; char name[32]; bool connected; bool ready; bool in_match; bool local; int ping_ms; } arc_net_player;
ARC_API int arc_net_players(arc_net_player *out, int max);    // players who ever joined, by index; returns the count
ARC_API int arc_net_local_player(void);    // this machine's player index (0 offline, -1 before a join is accepted)
ARC_API void arc_net_set_name(const char *name);    // before or during a session (sequenced: everyone sees it change)
ARC_API const char *arc_net_name(void);
ARC_API void arc_net_set_ready(bool ready);    // lobby ready flag (sequenced)
ARC_API bool arc_net_start(void);    // host: start the match (everyone starts at the same sequence point)
ARC_API bool arc_net_started(void);    // the start has been applied here
ARC_API uint64_t arc_net_seed(void);    // the match seed (0 before the start)
ARC_API bool arc_net_command(const char *text);    // send a game command (see above); false = refused here at once
ARC_API bool arc_net_command_ex(const char *text, int flags);
ARC_API int arc_net_command_from(void);    // inside command(): the sending player, -1 when not a net command
ARC_API bool arc_net_applying(void);    // inside command(): a net command is being applied
ARC_API bool arc_net_catching_up(void);    // applying a backlog (a rejoin) or re-simulating (seek): no effects
ARC_API int arc_net_turn_owner(void);    // whose turn it is (-1 before the start; 0 offline)
ARC_API int arc_net_turn(void);    // the turn number, 1 at the start (offline: 1 + turns ended)
ARC_API bool arc_net_my_turn(void);    // started (or offline) and it is the local player's turn
ARC_API bool arc_net_turn_end(void);    // end the local player's turn (sequenced like a command)
ARC_API uint32_t arc_net_seq(void);    // the sequence number of the last command applied here
```

Events (also given to arc_app.net_event): poll until false, e.g. in tick(). The queue holds the last 64.

```c
enum { ARC_NET_EV_NONE, ARC_NET_EV_START, ARC_NET_EV_JOINED, ARC_NET_EV_LEFT, ARC_NET_EV_REJOINED, ARC_NET_EV_TURN, ARC_NET_EV_READY, ARC_NET_EV_NAME, ARC_NET_EV_CONNECTED, ARC_NET_EV_DESYNC, ARC_NET_EV_HOST_LOST, ARC_NET_EV_REFUSED, ARC_NET_EV_VERSION, ARC_NET_EV_WAITING, ARC_NET_EV_RESUMED, ARC_NET_EV_DROPPED, ARC_NET_EV_ROOM, ARC_NET_EV_TURN_DONE, ARC_NET_EV_PRIVATE, ARC_NET_EV_DEALT, ARC_NET_EV_DEAL, ARC_NET_EV_REVEALED, ARC_NET_EV_ASKS, ARC_NET_EV_FELLOWS };
struct arc_net_ev { int type; int player; uint32_t seq; bool sequenced; char text[160]; bool valid; };
ARC_API bool arc_net_event(arc_net_ev *ev);
```

LAN games: arc_net_find() broadcasts a question and hosts answer over about a second (call it again to refresh).

```c
typedef struct { char name[48], game[48], version[32], arc_version[16]; char address[64]; int players, max_players; bool started; } arc_net_game;
ARC_API void arc_net_find(void);
ARC_API bool arc_net_finding(void);
ARC_API int arc_net_games(arc_net_game *out, int max);    // answers so far (all games: compare .game yourself)
```

The command log: every sequenced command of the session, in order (text lines; also `net log`). A host can resume a
   match from a saved log: arc_net_host, then arc_net_resume(path): it re-applies the log, and the players rejoin by name
   and receive it.

```c
ARC_API bool arc_net_log_save(const char *path);
ARC_API bool arc_net_resume(const char *path);
ARC_API int arc_net_log_count(void);
ARC_API const char *arc_net_log_line(int i);    // "seq from kind flags text", into the frame arena (NULL past the end)
```

A ready-made lobby drawn with the UI kit (call it from tick() while the game shows its lobby): name, host, LAN games,
   join by address, the player list with ready flags, start (host) and leave. Mouse, keyboard and gamepad (the UI kit's
   focus keys). desc = how to host (NULL = defaults). Returns ARC_NET_LOBBY_STARTED once the match has started here, or
   ARC_NET_LOBBY_BACK when the player backs out (Back / ESC while offline); otherwise ARC_NET_LOBBY_OPEN.

```c
enum { ARC_NET_LOBBY_OPEN, ARC_NET_LOBBY_STARTED, ARC_NET_LOBBY_BACK };
ARC_API int arc_net_lobby(const arc_net_desc *desc);
```

0.10.98 Coming back to an online match. ARC keeps a key with the saves of each machine, so a game that crashed or was closed takes its
   place again by itself: the same room code and name, on the same machine. Someone without the key (another machine, saves deleted) needs a
   yes from the host, or while the host is away from the first player there: ARC shows a small window with the question. To ask in your game's
   own way call arc_net_ask every tick (then ARC's window stays away): it returns the player whose place is wanted, or -1, and arc_net_answer
   says yes or no. Nobody answering for a minute is a no. The one who waits sees arc_net_message().
   Scripts: net wait asked | net answer yes|no.

```c
ARC_API int arc_net_ask(void);
ARC_API void arc_net_answer(int player, bool yes);
```

simulate a bad network (also --net-sim): "lag=80,jitter=40,loss=0.05,drop_at=600,rejoin_at=900,timeout=10000,seed=3";
   NULL or "" turns it off (it applies to LAN links and to WebSocket / TCP links to a relay alike)

```c
ARC_API void arc_net_sim(const char *spec);
```

---- Online: the relay (0.8.5) ----
   Between machines that are not on one LAN, and from the web build, a session goes through arc_relay (tools/arc_relay,
   docs/RELAY.md): a small server with no game code that does what a LAN host does (numbers commands and sends them to
   everyone, refuses commands out of turn, sequences joins / leaves / rejoins / turn ends, compares the state hashes, keeps
   each room's log for rejoins) for rooms named by a short code ("K7QF": 4-6 letters and digits from an alphabet with no
   0/O or 1/I/L). Everything above works the same (commands, turns, events, hashes, desync reports, rejoin, net_sim,
   the `net` agent commands); what differs:
     - arc_net_host_online() asks the relay for a new room: this machine becomes its player 0, the room's host (status
       ARC_NET_JOINING, then ARC_NET_HOSTING and arc_net_is_host(); it starts the match and may end an absent player's
       turn). ARC_NET_EV_ROOM gives the code (also arc_net_room()); show it so the others can type it.
     - arc_net_join_online("K7QF") joins it (JOINING, then CONNECTED and ARC_NET_EV_ROOM). "ws://host:port/K7QF" also
       names the relay. A wrong code is refused (ARC_NET_REFUSED, "no room ... on the relay"); so are another game, game
       version or ARC version (as on a LAN), a full room, and a started match (except its players rejoining by name).
     - The room lives on the relay, not on a player's machine: a player who drops (the host too) reconnects by itself for
       30 s, or rejoins with the code and the key ARC keeps (0.10.98: arc_net_ask); the match goes on meanwhile (an absent player's turn waits, as on a LAN).
       If the relay restarts, the first players back give it the room's log and play carries on (docs/RELAY.md).
     - Transports: the web build uses the browser's WebSocket (wss:// from an https page such as itch.io); desktop builds
       speak ws:// (plain: no TLS on desktop) or tcp:// (ARC's own protocol) to the relay's plain port. The relay
       speaks both on one port; a TLS proxy (Caddy, nginx) in front gives the web its wss://.
     - 0.10.4 rollback (real-time) matches play online too. Desktop builds use UDP: after the room's start, every
       player's datagrams go to the relay's UDP port (the same number as its TCP port) and on to the others, or straight
       to them once hole punching works (it is tried at once and keeps being checked; a path that goes quiet for 1.5 s
       falls back to the relay). The lowest player in the match is the hub, doing the LAN host's part (passing inputs on,
       deciding drops). The same arc_net calls as on a LAN; `dump` shows net.rollback.online (hub, each peer's path).
       --net-relay-only (or `net direct off`) keeps every datagram on the relay.
     - 0.10.43 the web build plays them too: a browser has no UDP, so its datagrams go over the WebSocket it has for the
       room and the relay bridges the two (web and desktop players mix in one room; either may host). The same calls and
       the same results; a lost packet costs a short wait there, so a poor connection feels worse than over UDP. A relay
       from before 0.10.43 cannot do it: arc_net_status() is then ARC_NET_REFUSED, with the reason in
       arc_net_message(). --net-no-udp makes a desktop build do as a browser does (tests); `dump` says "websocket".
     - On the web, arc_net_host / arc_net_join go online by themselves when a relay is set (arc_net_join takes the code),
       and only without a relay do they fail with ARC_NET_UNAVAILABLE (browsers cannot accept connections).
   Agent commands: net host_online | net join_online CODE | net room (prints "ARC net room CODE relay=URL player=N", also
   printed when the relay gives the room); --net-relay URL sets the relay (tests run a local arc_relay).

```c
ARC_API bool arc_net_host_online(void);    // ask the relay for a room (the setup's desc); false = no relay / refused
ARC_API bool arc_net_join_online(const char *code);    // "K7QF", "k7qf", "K7-QF" or "ws://relay:47880/K7QF"
ARC_API const char *arc_net_room(void);    // the room code ("" when not in a relay room)
ARC_API bool arc_net_relay_available(void);    // a relay this build can speak is set (the lobby shows the online buttons)
```

---- Simultaneous turns (0.8.5) ----
   arc_net_desc.turns = ARC_NET_TURNS_SIMULTANEOUS (the host's setting; LAN host and relay alike): from the start every
   player in the match may send commands during a turn (in any order: the host numbers them as they arrive, and every
   machine applies them in that one order), and the turn ends when every connected player of the match has called
   arc_net_turn_end() (once each: commands or another end of turn after it are refused until the next turn). Each end
   of turn is sequenced (ARC_NET_EV_TURN_DONE, with who is still to finish); after the last one comes ARC_NET_EV_TURN
   (player ARC_NET_EVERYONE), so "next minute" runs in the TURN event, at the same point on every machine. A player who is
   not connected does not hold the turn up: if a drop leaves only players who have ended it, the turn ends right after
   that player's LEFT event; one who rejoins before the turn ends must end it too. arc_net_turn_owner() is
   ARC_NET_EVERYONE, arc_net_my_turn() is "I have not ended this turn yet". The game still checks in command() that the
   sender may order that unit (arc_net_command_from()).

```c
enum { ARC_NET_TURNS_ALTERNATE = 0, ARC_NET_TURNS_SIMULTANEOUS = 1 };
#define ARC_NET_EVERYONE (-2)    // arc_net_turn_owner() and the TURN event's player, simultaneous turns
ARC_API unsigned arc_net_turn_waiting(void);    // bit i = player i still to end this turn (alternating: the owner's bit)
```

---- Private messages and secret dealing (0.10.32) ----
   For games where players must not see each other's hands or roles (Traitors: social deduction). Everything else in a
   session is a sequenced command that every machine applies, so every machine knows it; these go outside the sequence,
   only to the players they are for, and never touch the game state or the desync hashes.
     - arc_net_whisper(mask, text) sends text (up to 1024 bytes) only to the players in mask (bit p = player p; the sender
       only if its own bit is set). The host or relay forwards it to them alone. They get ARC_NET_EV_PRIVATE: player = the
       sender, seq = the sequence number it was sent after (which phase it belongs to), text = its first 159 bytes;
       arc_net_private_text() = all of it, for the private event arc_net_event returned last (or the net_event callback is
       handling). The host / relay keeps each player's private messages, so a player who leaves and rejoins gets theirs
       again (and a rejoining game that has seen them skips them). Not in the command log, logs or replays.
     - arc_net_deal(cards, n) (the host, after the start; n >= players in the match): the RELAY shuffles the cards with its
       own randomness and gives each player in the match one, privately (ARC_NET_EV_DEALT, text = my card;
       arc_net_my_card()). It also puts one sequenced entry in the stream with a commitment per player (SHA-1 of a secret
       salt and the card): ARC_NET_EV_DEAL, then arc_net_deal_commit(p) on every machine. A new deal replaces the last.
     - arc_net_reveal() shows my card to everyone, sequenced: every machine checks it against my commitment and gets
       ARC_NET_EV_REVEALED (player, text = card, valid); arc_net_revealed(p, &valid) after. Lying gives valid = false
       everywhere. Once a deal.
     - Determinism: keep only your own card and the public commitments / reveals in the game's state; rules that depend on
       a hidden role run once it is revealed. (The commitments and reveals are part of the hashed session view.)
     - What it protects against: players inspecting their own game (dump, memory, the command log). Not whoever runs the
       relay: it deals and forwards. On a LAN, the host machine deals and forwards, so it could see everything.
     - arc_net_private_supported(): the host / relay understands this (a relay or host older than 0.10.32 does not:
       whisper and deal return false). Agent commands: net whisper MASK TEXT | net deal CARD... | net reveal |
       net wait private [N] (at least N private messages, a card counting); `dump` "net" gains "deal" (public) and
       "private" (this machine's card and whispers).

```c
ARC_API bool arc_net_private_supported(void);
ARC_API bool arc_net_whisper(uint32_t to_mask, const char *text);
ARC_API const char *arc_net_private_text(void);
ARC_API bool arc_net_deal(const char *const *cards, int n);
ARC_API const char *arc_net_my_card(void);    // "" before a deal
ARC_API const char *arc_net_deal_commit(int p);    // 40 hex digits, NULL = not dealt
ARC_API bool arc_net_reveal(void);
ARC_API const char *arc_net_revealed(int p, bool *valid);    // NULL = not revealed
```

0.10.33 Fellow holders and commands sent as a card (Traitors: the traitors know each other and act together, unnamed).
     - arc_net_deal_ex(cards, n, known, nk) deals as arc_net_deal; the holders of each card named in `known` are also told,
       privately, which other players hold the same card (ARC_NET_EV_FELLOWS; arc_net_fellows(): bit p = player p).
       Nobody else learns it. Whisper among yourselves with arc_net_whisper(arc_net_fellows() | my bit, ...).
     - arc_net_command_as_card(card, text) sends a game command signed only by a card I hold in the current deal. The
       host / relay checks that I hold it and sequences it with no sender: inside command(), arc_net_command_from() is
       ARC_NET_FROM_CARD and arc_net_command_card() the card ("traitor"). The command log, --net-verbose, desync reports
       and rejoin backlogs carry no player for it ("card" entries, from -3). It ignores turns (allowed from a player who
       has ended this turn, and it does not end it), and several holders may each send: all are sequenced; the game
       decides. Refused (to me alone: ARC_NET_EV_REFUSED) before a deal or when I do not hold the card - checked on this
       machine first, so nothing is sent then. My own machine does not treat it as mine either (not in flight).
       Against a host / relay older than 0.10.33 both return false. Agent: net deal CARD... known=CARD,CARD |
       net cmd_as_card CARD TEXT. (On a LAN the host machine sees who sent it; a relay's operator could too.)

```c
#define ARC_NET_FROM_CARD (-3)
ARC_API bool arc_net_deal_ex(const char *const *cards, int n, const char *const *known, int nk);
ARC_API uint32_t arc_net_fellows(void);
ARC_API bool arc_net_command_as_card(const char *card, const char *text);
ARC_API const char *arc_net_command_card(void);    // inside command(): the card a card command was sent as, else NULL
```

---- Real-time rollback matches (0.8.1) ----
   For action games: every machine runs the whole simulation every tick from every player's INPUT (not commands), GGPO
   style. Set the match up with the session above (host, join, ready, start: the lobby, LAN discovery and version check
   are the same) and arc_net_desc.mode = ARC_NET_ROLLBACK (the host's mode decides). From the start the match runs over UDP (web: the room's WebSocket, 0.10.43):
     - Every tick each machine packs its local player's input (arc_app.net_input, or ARC's default: keys, pad buttons and
       sticks) and sends it to the others (each datagram repeats every input not yet acknowledged, so a lost one costs
       nothing). The input is used `input_delay` ticks later (2 by default), which hides that much lag completely.
     - tick() reads every player's input for this tick with arc_net_input(player, &size) (or arc_net_key_down(player, k),
       arc_net_axis... with the default input) and nothing else: no arc_key_*, no arc_mouse in the rules.
     - An input that has not arrived yet is PREDICTED (the player's last known input repeated) and the tick runs at once.
       When the real input arrives and differs, ARC loads the snapshot from before that tick (arc_app.save_state plus
       ARC's own state: arc_rand_*, particles, emitters, decals, UI focus, arc_vars) and runs the ticks again up to now,
       silently, before the next tick (arc_net_resimulating() is true meanwhile). So save_state / load_state are required,
       and must hold EVERYTHING tick() changes that a later tick reads.
     - A machine never runs more than max_rollback ticks (8) past the inputs it has: then it waits (and after half a
       second ARC_NET_EV_WAITING names the player it waits for; ARC_NET_EV_RESUMED when it runs again). Machines keep
       their clocks together: the one that is ahead skips a tick now and then (time sync), so rollbacks stay short.
     - Side effects: sounds started in tick() are played once: a sound a re-simulated tick plays again (the same sound,
       the n-th time in that tick) is not repeated, one that a corrected tick plays for the first time starts late, and
       one whose tick no longer plays it is stopped. Music calls are ignored while re-simulating. Particles, emitters and
       decals are rolled back with the snapshot. arc_event lines are held until their tick is confirmed (every input
       known), so the log holds exactly the confirmed match, identical on every machine. Anything else tick() does
       outside the game state (camera shake, UI toasts, rumble) must be skipped while arc_net_resimulating(), or be
       worked out in draw() from the state.
     - arc_rand_* is reseeded from the match seed at match tick 0; arc_net_match_tick() counts ticks from there (use it,
       not arc_tick_count(), in the rules: machines start at different ARC ticks). The START event arrives at match tick 0,
       before tick(): set the match up there (from arc_net_seed()). Deterministic maths and the other rules above apply.
     - Desyncs: every 10 confirmed ticks each machine hashes its state (arc_app.net_state, else save_state's bytes) and
       the hashes are compared: on a mismatch "ARC error desync tick=T ..." and a report folder (net_desync/tickT_pP/:
       info.json, state.bin at tick T on every machine, dump.json, inputs.txt).
     - A player whose packets stop for 3 s (or whose link closes) is dropped: ARC_NET_EV_DROPPED, and from the tick the
       host decides their input is all zeros everywhere (arc_net_input_dropped). Rejoining a rollback match is not supported.
     - Up to 16 players (0.10.50; 4 before), the host relaying inputs between clients. For more than 4 keep the input to a few
       bytes that change rarely (what doesn't change costs almost nothing to send) and use .input_delay 3 or more; every player waits for
       the slowest one.
       --record records every player's confirmed input, so
       --replay reproduces the match offline exactly (with seek and the timeline). Offline (no match) arc_net_input(0)
       is this machine's input with no delay, so single-player code needs no branches.
   Agent commands: net mode rollback|turns | net delay N | net rollback N | net input HEX|off | net input P HEX (synctest) |
   net stop_at T | net stats | net synctest N [PLAYERS] | net wait tick N|confirmed N|waiting|resumed|dropped.
   --net-sim also takes dup=P (duplicate datagrams) and freeze_at=TICK,freeze_ms=MS (this machine hangs), stall_at=TICK,stall_ms=MS (0.10.43: its
   link to the host or relay hangs, the machine doesn't); lag, jitter (which
   reorders datagrams) and loss apply to every datagram. --net-synctest N checks a game offline: every tick it rolls back N
   ticks and compares the state hashes (an "ARC error synctest" + report folder when save_state misses something).
   See docs/MULTIPLAYER.md ("Real-time games").

```c
enum { ARC_NET_TURNS = 0, ARC_NET_ROLLBACK = 1 };
#define ARC_NET_NO_DELAY (-1)
#define ARC_NET_INPUT_MAX 64    // bytes of one player's input for one tick
#define ARC_NET_MAX_ROLLBACK 15
#define ARC_NET_ROLLBACK_PLAYERS 16    // (4 before 0.10.50)
```

arc_app.net_input (optional): pack this machine's input for one tick into buf (at most cap = ARC_NET_INPUT_MAX bytes)
   and return its size. Called once per new tick, before tick(), never while re-simulating; read arc_key_*, arc_mouse,
   arc_pad_axis there. Keep it small and quantised (bits, bytes): it is sent every tick.

```c
ARC_API bool arc_net_rollback(void);    // a rollback match is running here (live, replayed or synctest)
ARC_API int64_t arc_net_match_tick(void);    // the match tick being simulated (0 at the start); -1 outside a match
```

inside tick(): a player's input for this tick (confirmed, or predicted until it arrives); size gets its byte count.
   Bytes past size read as zeros (up to ARC_NET_INPUT_MAX). NULL for a player not in the match. Offline: player 0 is this
   machine's input for this tick.

```c
ARC_API const void *arc_net_input(int player, int *size);
ARC_API bool arc_net_input_predicted(int player);    // that input is a guess so far (presentation only: never in rules)
ARC_API bool arc_net_input_dropped(int player);    // the player has left the match as of this tick (input all zeros)
```

ARC's default input (games without arc_app.net_input): every key and pad button, and the pad's axes

```c
ARC_API bool arc_net_key_down(int player, arc_key k);
ARC_API bool arc_net_key_pressed(int player, arc_key k);    // down this tick, not the tick before
ARC_API float arc_net_axis(int player, arc_axis a);    // -1..1 (0..1 triggers), in 1/127 steps
ARC_API bool arc_net_resimulating(void);    // re-running ticks after a correction: no side effects outside the state
```

Live voice between the players of an online room (0.10.87), in the lobby and in a match, up to 16 players on Windows, Linux and the web mixed. Beside
   the session, never in it: no command, input, state or hash has anything of it, and a room where nobody opens a microphone sends nothing. The relay
   (0.10.87 or later) copies a packet to the players in the mask and to nobody else; it is sealed by the talker for the others (X25519,
   ChaCha20-Poly1305), so the relay and the lines carry what they can't read. The match goes first: voice waits behind it and is dropped rather than late.
     open the microphone from a key or click once the player wants it; then each tick
         arc_net_voice_talk(arc_key_down(ARC_KEY_V) ? who_hears_me : 0);        (bits: 1 << player; from outside the rules, not while resimulating)
     hearing others needs no microphone and no call. It plays on ARC_BUS_VOICE (arc_set_bus_volume, arc_bus_duck).
   Uses arc_mic_* itself: don't read the microphone at the same time. On desktop there is no echo removal: headphones, or push to talk.
   Tests: --voice-mic tone:440, `net voice open`, `net voice MASK`, and net.voice in a dump.

```c
typedef enum { ARC_VOICE_OFF = 0, ARC_VOICE_ASKING, ARC_VOICE_READY, ARC_VOICE_DENIED, ARC_VOICE_NO_MIC, ARC_VOICE_UNSUPPORTED } arc_voice_state;    // UNSUPPORTED: also an older relay, or a session on the LAN
ARC_API bool arc_net_voice_open(void);    // this machine's microphone; false: see arc_net_voice_state
ARC_API void arc_net_voice_close(void);    // lets go of the device
ARC_API arc_voice_state arc_net_voice_state(void);
ARC_API float arc_net_voice_level(void);    // 0..1, for a meter in the options (arc_mic_set_gain for a quiet microphone)
ARC_API void arc_net_voice_talk(uint32_t to_mask);    // each tick: who hears me now; 0 = nobody. Not called for half a second: nobody
ARC_API bool arc_net_voice_talking(void);    // this machine's voice is going out now
ARC_API bool arc_net_voice_heard(int player);    // theirs is playing here now: for a "talking" mark
ARC_API void arc_net_voice_set(int player, float volume, float pan);    // defaults 1, 0 in every new room: volume 0..4, pan -1..1; any time, glides
ARC_API void arc_net_voice_mute(int player, bool mute);    // on this machine only, until the room is left
ARC_API bool arc_net_voice_muted(int player);
ARC_API void arc_net_set_input_delay(int ticks);    // 0..10, this machine, at any time (also `net delay N`)
ARC_API int arc_net_input_delay(void);
ARC_API int arc_net_waiting_for(void);    // the player the match waits for (-1 = running)
typedef struct { bool active; int64_t tick; int64_t confirmed; int input_delay, max_rollback, players, local; int rollbacks; int max_depth; float avg_depth; int64_t resim_ticks; int64_t predicted; int64_t mispredicted; int skipped; int64_t stalled_ms; int ping_ms; float frame_advantage; int sounds_played, sounds_deduped, sounds_late, sounds_cancelled; int64_t packets_sent, packets_received; int64_t last_hash_tick; uint64_t last_hash; int64_t desync_tick; } arc_net_rb_stats;
ARC_API arc_net_rb_stats arc_net_stats(void);
} #endif #endif
```

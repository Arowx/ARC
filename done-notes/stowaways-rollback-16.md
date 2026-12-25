# [Stowaways] real-time (rollback) matches for up to 16 players (#58)

## Done in ARC 0.10.50

`.mode = ARC_NET_ROLLBACK, .max_players = 16`, on LAN and through the relay, desktop and web. `ARC_HAS_ROLLBACK16` (1050).

- **Relay:** nothing to rebuild; relay.arowx.com works as it is (its rooms and allowances were already sized for 16). `NET_PROTO` is unchanged.
- **2 to 4 players:** the same datagrams as before, byte for byte (checked: a 0.10.49 build and a new one in one match agree).
- **More than 4:** a smaller datagram. An input that stays the same is sent once with a count, so slow walking is cheap.
- **Fixed on the way:** in a match of 3 or more, a drop-out froze everyone else about 126 ticks later.
- `max_players` 0 still means 4 in real time: set 16.
- Tested: 10 and 16 headless players (two without UDP, as a browser), 80 ms lag, 5% loss, the same final state; 16 with one killed mid-match; 16 in one process; a 16-player synctest.
- Traffic with 16 bots that change input all the time: at 20 ticks a second about 110 KB/s from the host and 3 KB/s from each other player; at 60, about 230 and 7. Stowaways should need less.
- For 20 ticks a second: `.input_delay = 4`, `.max_rollback = 15` as planned. Not tried: 16 real machines, relay.arowx.com itself, phones.
- To test: `net max_players 16`, `--net-synctest 6 --net-synctest-players 16`, `tests/relay_rollback_test.py --only sixteen` as a pattern.

# Real-time matches for 16 (0.10.50, request #58)

```arc-check
game samples/netarena/netarena.c
args --set netarena.players=16
do net mode rollback; net max_players 16; dump
expect net.max_players == 16
```

## 16 players offline: every tick rolls back 6 ticks and gives the same state

```arc-check
game samples/netarena/netarena.c
args --set netarena.players=16
do net synctest 6 16; net input 0 0c; net input 15 0d; step 300; dump
expect net.rollback.players == 16
expect net.rollback.desync_tick == -1
expect net.rollback.rollbacks > 250
```

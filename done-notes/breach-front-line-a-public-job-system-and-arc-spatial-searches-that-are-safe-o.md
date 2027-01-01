# Request from Breach Front Line: a public job system, and arc_spatial searches that are safe on several threads (large battles, gain 3 of 4)

**Why.** Front Line now spreads part of its rules over the cores. It had to bring its own threads (`src/jobs.c`), because ARC's are internal, and its own searches, because `arc_spatial_query_radius` and `arc_spatial_nearest` write into the grid (`scratch`, `tests`, and the lazy build). Together that took the rules at 40,000 units from 11.7 to 4.8 ms a step and the game from 35 to 82 frames a second, with battles the same to the last bit on 1, 3 and 8 threads. Front Line has this gain already: this request is for the other games, and so that Front Line can drop its copies.

**Ask.**

1. `int arc_jobs_count(void)` and `void arc_jobs_run(void (*fn)(int from, int to, void *user), int count, int piece, void *user)`: runs the pieces on all cores and returns when all are done; on the web and with `--cores 1` all at once on the caller's thread. A `--cores N` flag for tests. Calls to drawing, sound, dice or arenas from inside a job should be an error in debug builds.
2. `void arc_spatial_build(arc_spatial *s)`, after which searches only read: results go straight to `out`, without `scratch`, and the test counter is left alone or kept per thread.
3. In `arc_spatial_query_radius`, keep only the `max` lowest ids while searching instead of sorting everybody found. Sorting was 7% of all time here.
4. In `arc_spatial_nearest`, go from the nearest cells outwards and stop when no cell can be nearer, and keep a mask per cell so that cells without anybody wanted are skipped. Looking for an enemy behind one's own lines tested thousands of friends.

Answers must stay exactly the same, including the order of ids and ties.

**Game side (ready).** `near_ids`, `nearest_foe` and `src/jobs.c` in Front Line do all of this and can be copied. `tests/same_battle.py` proves that the results agree.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 30; press D; step 20; release D
expect game.score >= 10
```

A test should give random grids to the old and new searches and compare every answer, then run the new ones from `arc_jobs_run` and compare again.

## Done in ARC 0.12.0

`arc_jobs_count`, `arc_jobs_run`, `--cores N`, `arc_spatial_build` as asked; the searches only read after it, keep the lowest ids while searching, and `_nearest` goes outwards with a mask per cell.

Things to know when Front Line drops its copies:

- With one core and on the web the pieces still come one by one, in order, not all at once: so a piece is the same `from` and `to` on every machine and may have its own buffer (`from / piece`). `piece` 0 = about 64 pieces.
- Errors inside a job are printed in every build, once each, also with `--cores 1`.
- After `arc_spatial_build` the test counter stays as it was. `arc_spatial_pairs` still works inside the hash: one thread.
- The filter of `arc_spatial_nearest` may be asked about people in another order than before.
- The arena: 4 bytes a cell more for the masks, when there is room.

Tests: `tests/spatial_check.c` (300 random grids, 72,000 searches of each kind against looking at everybody, then from jobs on 1, 3 and 8 threads; also under the thread sanitizer), `tests/test_v1200_jobs.c`.

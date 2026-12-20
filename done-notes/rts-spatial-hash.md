# Request from RTS: a spatial hash for fast "who is near here?" queries on hundreds of units

**Why.** In an RTS, every unit asks every tick "which enemies are within my weapon range?", "who is nearest?",
"which units are inside this box?". Today a game must loop over every unit for each of those questions (O(n²)),
and `arc_nav_agents_separate` is O(n²) too ("fine for a few hundred"). An RTS wants 500–2,000 units at 60 Hz, which
puts this at the bottom of everything else: separation (request 2), target picking, box selection, splash damage, fog
of war. Request 2 (flow fields and crowds) builds on this one.

**Ask.** A uniform-grid spatial hash on the x/z plane. It should be plain data from an arena, with a fixed capacity
and deterministic results (same order on every machine), so it works in lockstep and rollback rules code.

```c
typedef struct arc_spatial arc_spatial;   /* plain data; arena-backed */
ARC_API bool arc_spatial_init(arc_spatial *s, arc_arena *a, int max_items, float cell,
                              float x0, float z0, float x1, float z1);   /* bounds; outside clamps to the edge cells */
ARC_API void arc_spatial_clear(arc_spatial *s);                          /* each tick, before inserting */
ARC_API void arc_spatial_insert(arc_spatial *s, int id, float x, float z, float radius, uint32_t mask);
/* everything whose circle touches (x, z, r) with (item.mask & mask) != 0, sorted by id; returns the total found
   (may be > max: out holds the first max) */
ARC_API int  arc_spatial_query_radius(const arc_spatial *s, float x, float z, float r, uint32_t mask, int *out, int max);
ARC_API int  arc_spatial_query_rect(const arc_spatial *s, float x0, float z0, float x1, float z1, uint32_t mask, int *out, int max);
/* the nearest within r (centre distance minus radius), ties broken by lower id; -1 if none.
   filter may be NULL (e.g. skip the dead or invisible) */
ARC_API int  arc_spatial_nearest(const arc_spatial *s, float x, float z, float r, uint32_t mask,
                                 bool (*filter)(int id, void *user), void *user);
/* every pair of overlapping circles once (a < b), for separation and collisions; returns the count */
ARC_API int  arc_spatial_pairs(const arc_spatial *s, uint32_t mask, int (*out)[2], int max);
```

- `mask` is a set of bits the game chooses (team 1, team 2, air, ground, building...).
- No allocation after init, no floats from the C library, results in id order.
- `arc_nav_agents_separate` should use it internally (or gain an `_ex` that takes one) so crowds stop being O(n²).
  Its results must not change for existing games.
- Target: insert 2,000 items and run 2,000 radius queries (r = 6, cell 4) in under 1 ms on a desktop CPU.
- A `spatial` line in `stats` (items, cells used, the largest cell) would help with tuning the cell size.

**Game side (ready / to do).** Nothing yet: this is groundwork for an RTS template. Until then the game brute-forces
it and keeps fewer than ~200 units. The sample below would also be the start of `samples/rts`.

## Acceptance

```arc-check
game samples/rts/rts.c
args --seed 7
do spawn 2000 random; step 1
do spatial_test 500
expect game.spatial_test.queries == 500
expect game.spatial_test.mismatches == 0
expect game.spatial_test.nearest_mismatches == 0
expect game.spatial_test.rect_mismatches == 0
```

(The sample's `spatial_test N` runs N random radius, rect and nearest queries through `arc_spatial` and by brute force,
and counts any difference in the id lists.)

```arc-check
game samples/rts/rts.c
args --seed 7
do spawn 600 cluster 50 50; step 120
expect game.units_overlapping == 0
expect game.separate_pairs_checked < 20000
```

## Done in ARC 0.10.34

Everything asked, with the `samples/rts` start, as `tests/rts_check.md` (run by `build.sh test` / `build.bat test`).

- **API as asked.** The struct is defined in `arc.h` (`typedef struct arc_spatial {...} arc_spatial`), so a game can
  declare one; the forward declaration in the request still works.
  - Extras: `arc_spatial_get_stats`, and `S.tests[0]`, the distance tests made since the last clear.
- **Deterministic.** Results are sorted by id (ties: insertion order) and use only + - * / and `arc_sqrtf`.
  - Nothing is allocated after `arc_spatial_init`; past `max_items`, inserts are dropped and counted.
  - Positions outside the bounds count in the edge cells.
- **Speed.** The first query after inserts counting-sorts the items by cell, so each row of cells is one run of
  memory. `bench` in the sample (2,000 inserts plus 2,000 radius-6 queries, cell 4): 0.69–0.72 ms here (the
  workspace's CPU, -O2).
- **Separation.** `arc_nav_agents_separate` is unchanged, so existing games get the same results.
  - The new `arc_nav_agents_separate_ex(agents, n, nm, &s)` pushes only the pairs the hash finds. It finds them from
    the positions at the start of the call and pushes them in order, so a push that makes a new overlap is seen the
    next tick.
  - It returns the pairs pushed. NULL `s` behaves like the old call.
- **stats:** `ARC spatial items=600 cells=4096 cells_used=88 largest_cell=17 dropped=0 tests=9834`, for the last
  hash filled that was queried.
- **samples/rts:**
  - 4096 units at most, on a 128 x 128 field. Each tick, up to 6 passes push overlapping pairs from
    `arc_spatial_pairs` apart.
  - Drawn with one `arc_draw_mesh_instances` per team.
  - Commands: `spawn N random|cluster X Z [TEAM]`, `clear`, `spatial_test N` and `bench`.
  - `spatial_test` also checks `arc_spatial_pairs` against every pair (`pairs_mismatches`).
  - Dump: `units`, `units_overlapping`, `separate_pairs_checked` (distance tests in the busiest pass),
    `separate_pairs_pushed`, `separate_tests_tick` (all passes) and `spatial_test`.
- **Results:**
  - Block 1: 500 queries of each kind, 0 mismatches.
  - Block 2: 0 overlapping after 120 ticks, 4,524 tests a pass (brute force: 179,700).
  - A third block checks the instanced draw counts.
- Self-test `tests/test_v1034.c`: everything against brute force on 250 circles inserted backwards with ids out of
  order, and `separate_ex` on a 200-agent crowd.

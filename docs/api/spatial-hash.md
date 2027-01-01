# Spatial hash (0.10.34): who is near here, for thousands of units

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Spatial hash (0.10.34): who is near here, for thousands of units** · [quick reference](../QUICK.md) · [full API](../API.md)


A uniform grid on the x/z plane, rebuilt each tick: arc_spatial_clear, then arc_spatial_insert every unit (an id of
   yours, a circle, and a mask of bits you choose: team 1, team 2, air, ground, building...), then ask. Queries see an
   item when its circle touches the query shape and (item mask & query mask) != 0. Plain data in an arena you give
   (fixed capacity, nothing allocated after init); results are sorted by id (ties: insertion order) and use only
   + - * / and arc_sqrtf, so every machine gets the same lists: safe in lockstep and rollback rules. Positions outside
   the bounds count in the edge cells (still found, just slower). Pick a cell about the size of the usual query radius;
   `stats` prints an `ARC spatial` line (items, cells used, the fullest cell) for the last hash filled.
   Memory: the arena needs about 60 bytes per item plus 4 per cell; 4 more per cell, when there is room, make _nearest
   faster (0.12.0: it skips cells with nobody wanted).

```c
typedef struct arc_spatial { int max, n, dropped, gw, gh; float cell, inv, x0, z0, x1, z1, max_r; int *id, *cellof, *scratch; uint32_t *mask; float *x, *z, *r; int *start, *sidx; float *sx, *sz, *sr; uint32_t *smask, *tests; uint32_t *cmask; } arc_spatial;
typedef struct { int items, cells, cells_used, largest_cell, dropped; uint32_t tests; } arc_spatial_stats;
ARC_API bool arc_spatial_init(arc_spatial *s, arc_arena *a, int max_items, float cell, float x0, float z0, float x1, float z1);
ARC_API void arc_spatial_clear(arc_spatial *s);    // each tick, before inserting
ARC_API void arc_spatial_insert(arc_spatial *s, int id, float x, float z, float radius, uint32_t mask);    // past max: dropped (counted)
```

items whose circle touches the circle (x, z, r), sorted by id; returns how many there are (may be > max: out holds
   the first max)

```c
ARC_API int arc_spatial_query_radius(const arc_spatial *s, float x, float z, float r, uint32_t mask, int *out, int max);
ARC_API int arc_spatial_query_rect(const arc_spatial *s, float x0, float z0, float x1, float z1, uint32_t mask, int *out, int max);
```

the nearest within r, measured as centre distance minus the item's radius; ties: the lower id; -1 = none. filter
   (may be NULL) skips items, e.g. the dead or the unseen

```c
ARC_API int arc_spatial_nearest(const arc_spatial *s, float x, float z, float r, uint32_t mask, bool (*filter)(int id, void *user), void *user);
```

every pair of overlapping circles (centres closer than the radii's sum) once, both in the mask, as (lower id,
   higher id), sorted; returns the count (out holds the first max)

```c
ARC_API int arc_spatial_pairs(const arc_spatial *s, uint32_t mask, int (*out)[2], int max);
```

0.12.0 sorts the items now (otherwise the first search does): from here until the next insert or clear the radius, rect and nearest searches only read, so any number of threads may search at
   once (arc_jobs_run). They then leave `tests` alone. arc_spatial_pairs still works inside the hash: one thread.

```c
ARC_API void arc_spatial_build(arc_spatial *s);
ARC_API arc_spatial_stats arc_spatial_get_stats(const arc_spatial *s);
```

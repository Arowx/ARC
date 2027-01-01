# Jobs (0.12.0): a loop of the game's own on every core

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Jobs (0.12.0): a loop of the game's own on every core** · [quick reference](../QUICK.md) · [full API](../API.md)


For rules with thousands of units: fn is called for 0 .. count-1 in pieces of `piece`, on all cores at once, and arc_jobs_run returns when every piece is done.
       static void think(int from, int to, void *user) { for (int i = from; i < to; i++) G.want[i] = best_target(i); }   // reads G.unit, writes only its own G.want[i]
       arc_spatial_build(&G.hash); arc_jobs_run(think, G.units, 256, NULL); for (int i = 0; i < G.units; i++) act(i, G.want[i]);
   Work out first (side by side, reading what nobody changes), then change things (one after the other): so the results are the same on 1 and on 16 cores, and replays, rollback and lockstep
   stay right. The pieces are always the same ones (from = 0, piece, 2 * piece ...; piece 0 = about 64 of them), so from / piece can pick a piece's own buffer or sum; add the sums up in that
   order afterwards. Worth it from about a tenth of a millisecond of work; pieces of 10 to 100 microseconds are best.
   Inside: only the game's own data, arc_math, an arc_rng of its own, arc_spatial searches (after arc_spatial_build), arc_flow_dir / _distance. Drawing, sound, arc_rand_*, arc_frame() and arc_perm()
   print an `ARC error` and are skipped or done one at a time. A run inside a run works, on that piece's thread. The web has one thread: the pieces run in order. --cores N tries other numbers:
   check that the game plays the same with --cores 1.

```c
ARC_API int arc_jobs_count(void);    // cores that work on a run (1 on the web)
ARC_API void arc_jobs_run(void (*fn)(int from, int to, void *user), int count, int piece, void *user);
```

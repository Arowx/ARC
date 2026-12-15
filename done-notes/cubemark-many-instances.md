# Request from CubeMark: millions of mesh instances a frame

**Why.** CubeMark tops out at 250,000 cubes because ARC draws at most 262,144 mesh instances a frame
(`ARC__MAX_INSTANCES`, fixed). A mid-range GPU already reaches that cap at 1080p, so the benchmark can't rank faster
cards: today's high-end and next-generation GPUs should manage several million simple instances a frame. Even below
the cap, each cube costs an `arc_draw_mesh` call, a raw instance record, a sort and a per-frame upload of its matrix,
so the CPU becomes the limit before the GPU does. Other games want the same for crowds, foliage, debris, particles
made of meshes and voxel-style scenes. (Static batches don't fit: merging millions of cubes into big meshes costs
gigabytes of vertices, and the objects can no longer move or be counted one by one.)

**Ask: a set of options, each for a different situation.** They build on each other; any one helps, and ARC can
ship them in order.

1. **A configurable instance limit** — for games that just need more room in today's path.
   `arc_app.max_instances` (0 = 262,144 as today; up to at least 16,777,216), buffers sized from it at start (or
   grown on demand, with one log line when they grow). Nothing else changes: `arc_draw_mesh` per instance, sorting,
   culling, see-through ordering, styles and the `frame` listing all work as now. `ARC error draw limit` still reports
   overflow. *Fits:* moderate counts (up to ~1M) of objects that move and change every frame (units, bullets,
   debris), and existing games, with no code change but the field. *Limit:* CPU cost per instance (call, record,
   sort, upload) grows with the count, so millions become CPU-bound.

2. **Bulk instance arrays** — for many copies of one mesh that the game updates on the CPU each frame.
   `ARC_API void arc_draw_mesh_instances(arc_mesh m, const arc_m4 *models, const uint32_t *tints, int n);`
   (tints NULL = white): the same picture as n `arc_draw_mesh` calls, but one record, one copy into the instance
   buffer, no per-instance sort for opaque meshes (see-through meshes may still sort, or be refused), and it counts as
   one entry in `frame` (with n). Several calls a frame are fine. *Fits:* particles made of meshes, crowds, swarms,
   anything whose transforms the game computes each tick in its own arrays. *Limit:* still uploads n matrices every
   frame (64 bytes each: ~256 MB/s at 4M x 60 fps).

3. **GPU-resident instance buffers** — for big sets that rarely or never change.
   `typedef struct { uint32_t id; } arc_instances;`
   `ARC_API arc_instances arc_instances_create(const arc_m4 *models, const uint32_t *tints, int n);`
   `ARC_API void arc_instances_update(arc_instances b, int first, const arc_m4 *models, const uint32_t *tints, int n);`
   `ARC_API void arc_draw_instances(arc_mesh m, arc_instances b, int first, int count, uint32_t tint);`
   `ARC_API void arc_instances_destroy(arc_instances b);`
   Uploaded once, drawn every frame with no CPU work per instance (D3D11/GL: an instance vertex or structured buffer;
   WebGL2: an instance buffer; software renderer: a loop). `first`/`count` draw part of it, so a benchmark can grow
   the count without re-uploading. Shadows, materials, fog and post effects as for normal meshes. *Fits:* static
   scenery (forests, rubble, asteroid fields, voxel-like worlds), benchmarks, anything updated in small parts
   (`arc_instances_update` on a range). *Limit:* no per-instance culling or sorting unless ARC adds it.
   Optional later: GPU frustum culling (a compute or transform-feedback pass that writes an indirect draw), and
   per-chunk bounds so whole chunks can be skipped on the CPU.

For all three: `arc_stats()` gains `instances` (drawn this frame, GPU-resident ones included), `frame` keeps
listing meshes by name (bulk and GPU draws as one entry each with their count), and `ARC_HAS_MANY_INSTANCES` marks it.

**Game side (ready).** CubeMark would use option 3: upload its cube layout once per texture kind with
`arc_instances_create`, draw the first N with `arc_draw_instances`, and raise its Max cubes choices to 1M, 2.5M, 5M
and 10M. With only option 1 it would raise the cap to what the CPU can feed; option 2 would let it compare "CPU-fed"
and "GPU-resident" as a benchmark setting.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 5
expect game != null
```
(Headless proves the calls exist and that the software renderer draws the same picture as n `arc_draw_mesh` calls.
The real test: a GPU-resident buffer of 4,000,000 cubes draws on D3D11, GL and WebGL2 with `stats.dropped == 0`, and
frame time grows with the GPU work, not with CPU time per instance.)


## Done in ARC 0.10.29 (options 1 and 2; option 3 is planned for 0.10.30)

- **Option 1:** `arc_app.max_instances` (0 = 262,144; up to 16,777,216). The CPU arrays start at 262,144 and double as frames need more, with one `ARC log mesh instances: room grown to N` line each time; the GPU buffers already grew on demand. The `ARC error draw limit` line now names `arc_app.max_instances`.
- **Option 2:** `arc_draw_mesh_instances(m, models, tints, n)` (tints NULL = white), solid meshes. Checks done once, copies written in one loop, the usual linear counting sort for solid instances; `frame` lists the mesh once with its count; past the limit the rest are dropped and counted. With LODs or draw cells in use it falls back to one-at-a-time so those still apply.
- Checked: 40,000 cubes (some mirrored) drawn one at a time, in one bulk call, and in three bulk calls give the identical picture (software renderer, max pixel difference 0). 1,000,000 cubes with `max_instances` 2,000,000: room grew to 1M, nothing dropped.
- Measured: bulk draws cost about 10-15% less CPU than single draws for a million cubes (about 33 ms vs 37 ms here). The rest of the cost is the 160-byte instance record per copy, which every CPU-fed path pays. GPU-resident buffers (option 3) are what removes it.
- `ARC_HAS_MANY_INSTANCES` 1029 (0.10.30 will add `ARC_HAS_GPU_INSTANCES` for option 3).
- CubeMark now: raise the cap with `.max_instances` and draw each texture kind with one `arc_draw_mesh_instances` call; keep the 1M+ choices for 0.10.30.

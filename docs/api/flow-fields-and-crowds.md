# Flow fields and crowds (0.10.35): one field per goal, hundreds of units

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Flow fields and crowds (0.10.35): one field per goal, hundreds of units** · [quick reference](../QUICK.md) · [full API](../API.md)


For RTS groups: a cost grid on the x/z plane (0 = blocked, 1 normal, up to 254 slow; buildings with block_box), and
   flow fields toward goals that any number of units sample. One right-click = one field, not 200 path searches.
     G.flow = arc_flow_create(128, 128, arc_v3_make(0, 0, 0), 1.0f, 0);          // in init (malloc'd once)
     int f = arc_flow_field(G.flow, goal, 6.0f);   arc_crowd_order(G.u, ids, n, f); // on an order
     arc_crowd_update(G.u, G.n, G.flow, &G.hash, NULL, arc_dt());                // every tick
   Fields are integer Dijkstra (straight steps 10 x the entered cell's cost, diagonals 14 x, no corner cutting past
   blocked cells), so they are the same on every machine. A goal in a blocked area moves to the nearest open cell.
   Fields for the same goal cell and radius are shared; with max_fields in use the least recently used is recycled
   (`arc_flow_get_stats().evictions`: keep max_fields above the goals in use). A cost change marks every field to be
   rebuilt the next time it is asked for. Save the grid with arc_flow_save / arc_flow_load in save_state / load_state
   (costs and the cache's bookkeeping, about 2 bytes a cell; the fields are recomputed when next used, not counted as
   builds). Units (arc_crowd_unit) are plain data in the game's state.

```c
typedef struct { uint32_t id; } arc_flow;
typedef struct { uint32_t builds, evictions; int fields, dirty, max_fields, blocked_cells; int waiting; } arc_flow_stats;
ARC_API arc_flow arc_flow_create(int w, int h, arc_v3 origin, float cell, int max_fields);    // max_fields 0 = 32, up to 4096 (0.12.0; 5 bytes a cell each); all cost 1
ARC_API void arc_flow_destroy(arc_flow f);
ARC_API void arc_flow_set_cost(arc_flow f, int x, int y, uint8_t cost);    // 0 = blocked, 1 normal, up to 254 slow
```

from a tile grid: cost(id) per cell (NULL: id 0 = open, anything else blocked)

```c
ARC_API void arc_flow_set_costs(arc_flow f, const arc_grid *g, uint8_t (*cost)(uint8_t id));
```

from a terrain: steeper than max_slope (radians) blocked, slopes cost 1..5; also gives units their height

```c
ARC_API void arc_flow_set_costs_terrain(arc_flow f, arc_terrain t, float max_slope);
```

buildings: blocks every cell the box overlaps (true), or takes one block away (false); blocks nest

```c
ARC_API void arc_flow_block_box(arc_flow f, float x0, float z0, float x1, float z1, bool blocked);
ARC_API uint8_t arc_flow_cost(arc_flow f, int x, int y);    // with blocks; 0 outside
ARC_API bool arc_flow_blocked_at(arc_flow f, arc_v3 pos);
```

a field toward goal; returns its index 0 .. max_fields - 1, or -1. The goal cells: open cells whose centre is within
   goal_radius of the goal cell's centre. 0.10.39: a goal inside a blocked area (a building's centre, a rock) means
   "next to it": the open cells within goal_radius of that area's cells, and always those touching it, so units arrive
   at whichever side they reach (aim at a building's centre with a small radius, 0.5). Areas over 4096 cells (a long
   wall joined to the map's edge) fall back to the open cell nearest the goal.

```c
ARC_API int arc_flow_field(arc_flow f, arc_v3 goal, float goal_radius);
```

0.12.0 at most this many fields worked out a tick, for when many new goals appear at once (0, the default: at once, when asked). A new field, or one asked for after a cost change, then waits
   its turn, first asked first built; the turn comes at the end of the tick, side by side on the cores. Until then arc_flow_is_ready is false, arc_flow_dir gives 0,0 and _distance -1:
   walk straight on (arc_crowd_update walks toward the goal). The order depends only on the calls, so replays stay the same; saves keep it. Call it once, after arc_flow_create.

```c
ARC_API void arc_flow_set_budget(arc_flow f, int fields_per_tick);
ARC_API bool arc_flow_is_ready(arc_flow f, int field);
ARC_API arc_v2 arc_flow_dir(arc_flow f, int field, arc_v3 pos);    // unit direction (x, z), blended between cells; 0,0 at the goal
ARC_API float arc_flow_distance(arc_flow f, int field, arc_v3 pos);    // cost-weighted distance to go (world units); < 0 = unreachable
ARC_API bool arc_flow_line_clear(arc_flow f, arc_v3 a, arc_v3 b);    // straight line over open cells (corners: both sides open)
ARC_API void arc_flow_draw(arc_flow f, int field, uint32_t rgb);    // an arrow per cell, from draw
ARC_API arc_flow_stats arc_flow_get_stats(arc_flow f);
ARC_API size_t arc_flow_save(arc_flow f, void *buf, size_t cap);    // returns the size needed (writes when cap is enough)
ARC_API bool arc_flow_load(arc_flow f, const void *buf, size_t size);
```

A unit of a crowd. Set pos, speed, accel, radius, mask (team bits) and priority; give orders with arc_crowd_order.
   The fields after `slot` are arc_crowd_update's working state: zero them with the rest, then leave them alone.

```c
typedef struct { arc_v3 pos, vel; float speed, accel, radius; int field; uint32_t mask; uint8_t priority; bool arrived, stuck; bool slotted; arc_v3 slot; arc_v3 hold; float best, still; uint32_t gen; bool displaced; } arc_crowd_unit;
typedef struct { float separation; float avoid_lookahead; float arrive_spread; int passes; float stuck_time; float slot_range; } arc_crowd_desc;
```

give units (ids[0..n-1], or the first n when ids is NULL) a field (-1 = hold where they are): clears arrived,
   stuck and slotted

```c
ARC_API void arc_crowd_order(arc_crowd_unit *u, const int *ids, int n, int field);
```

every tick: each unit follows its field, steers round slower units ahead, is pushed apart from the others (through
   s, which needs room for n and is refilled here), kept out of blocked cells, and arrives when in the goal or touching
   an arrived unit of the same field (group arrival). Idle units give way to moving ones and walk back after. Height:
   the terrain given to arc_flow_set_costs_terrain, else the grid's origin.y. Uses the frame arena.

```c
ARC_API void arc_crowd_update(arc_crowd_unit *u, int n, arc_flow f, arc_spatial *s, const arc_crowd_desc *d, float dt);
```

formation slots around goal, rows facing the way the group travels, front units to the front row: slots[k] is for
   ids[k] (or unit k). Set u.slot = slots[k] and u.slotted = true after arc_crowd_order to use them.

```c
ARC_API void arc_crowd_formation(const arc_crowd_unit *u, const int *ids, int n, arc_v3 goal, float spacing, arc_v3 *slots);
```

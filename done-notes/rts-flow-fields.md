# Request from RTS: flow fields and group movement for hundreds of units

**Why.** RTS players select 50–200 units and right-click once. Giving each one its own `arc_nav_agent` path means
200 A* searches for one click. The units then follow almost the same corners in single file, bunch up at chokepoints
and push each other off their paths. Commercial RTSs (Supreme Commander 2, Planetary Annihilation, Beyond All Reason)
use one flow field per destination that every unit samples, plus local steering. Buildings are placed and destroyed
during play, so the walkable area changes often. A navmesh rebuild per building is too slow for that; a cost grid is
the usual answer.

**Ask.** Builds on request 1 (`arc_spatial`). All of it deterministic, plain data, no allocation after create, and
safe to save in `save_state`.

**1. Cost grid and flow fields**

```c
typedef struct { uint32_t id; } arc_flow;
ARC_API arc_flow arc_flow_create(int w, int h, arc_v3 origin, float cell, int max_fields);   /* max_fields 0 = 32 */
ARC_API void     arc_flow_destroy(arc_flow f);
ARC_API void     arc_flow_set_cost(arc_flow f, int x, int y, uint8_t cost);   /* 0 = blocked, 1 normal, up to 254 slow */
ARC_API void     arc_flow_set_costs(arc_flow f, const arc_grid *g, uint8_t (*cost)(uint8_t id));
ARC_API void     arc_flow_set_costs_terrain(arc_flow f, arc_terrain t, float max_slope);       /* steep = blocked */
ARC_API void     arc_flow_block_box(arc_flow f, float x0, float z0, float x1, float z1, bool blocked);  /* buildings */
/* a field toward goal (all cells within goal_radius count as the goal). Fields for the same goal cell and radius are
   shared and cached (least recently used goes first); a field touched by a cost change is rebuilt the next time it is
   asked for. Returns a field index (0 .. max_fields - 1). */
ARC_API int      arc_flow_field(arc_flow f, arc_v3 goal, float goal_radius);
ARC_API arc_v2   arc_flow_dir(arc_flow f, int field, arc_v3 pos);       /* unit direction, smoothed between cells; 0,0 at the goal */
ARC_API float    arc_flow_distance(arc_flow f, int field, arc_v3 pos);  /* cost-weighted distance to go; < 0 = unreachable */
ARC_API bool     arc_flow_line_clear(arc_flow f, arc_v3 a, arc_v3 b);   /* straight line over unblocked cells */
ARC_API void     arc_flow_draw(arc_flow f, int field, uint32_t rgb);    /* arrows, from draw */
```

- Eikonal or Dijkstra integration with diagonals, and no corner cutting past blocked cells (as `arc_board_reach`).
- A goal inside a blocked area moves to the nearest reachable cell.
- Optional, later: a two-level (sector) version for maps over 256×256. Plain flat fields are fine to start with.

**2. Crowds that follow them**

```c
typedef struct {
    arc_v3 pos, vel;
    float speed, accel, radius;
    int   field;                 /* -1 = hold position */
    uint32_t mask;               /* for arc_spatial (team / layer) */
    uint8_t  priority;           /* higher pushes lower; moving pushes idle */
    bool  arrived, stuck;
} arc_crowd_unit;
typedef struct { float separation, avoid_lookahead, arrive_spread; } arc_crowd_desc;   /* 0 = defaults */
ARC_API void arc_crowd_update(arc_crowd_unit *u, int n, arc_flow f, arc_spatial *s,
                              const arc_crowd_desc *d, float dt);
/* give a group one goal: formation slots around goal facing the way they came, written to slots[n] */
ARC_API void arc_crowd_formation(const arc_crowd_unit *u, const int *ids, int n, arc_v3 goal, float spacing, arc_v3 *slots);
```

- Steering = flow direction + separation from neighbours (from `arc_spatial`) + avoidance of slower units ahead.
- **Group arrival:** a unit that touches an arrived unit of the same group also counts as arrived (no endless
  jostling for the exact goal point).
- Idle units step aside for moving ones of their team, then go back.
- `stuck` is set after about a second without progress, so the game can re-order or report it.
- Height from the terrain or the flow grid's origin (`arc_terrain_height` when a terrain is set).
- Target: 1,000 units on a 128×128 grid, all moving, under 1.5 ms of tick on a desktop CPU; a new field under 2 ms.

**Must not change:** `arc_nav_agent` and navmeshes stay as they are. This sits beside them for large groups.

**Game side (ready / to do).** Nothing yet. The workaround is a few dozen `arc_nav_agent`s with
`arc_nav_agents_separate`, which is fine for a Warcraft III–sized game and not for large battles.

## Acceptance

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 200 cluster 10 10; select all; order 110 110; step 1500
expect game.units_arrived >= 195
expect game.units_stuck == 0
expect game.units_overlapping == 0
expect game.flow_fields_built == 1
```

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 100 cluster 10 10; select all; order 110 110; step 200
do build wall 40 0 44 100; step 1400
expect game.units_arrived >= 95
expect game.units_inside_blocked == 0
expect game.flow_fields_built == 2
```

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 300 cluster 10 10; select all; order 110 110; step 300
state_check
expect game.units_moving > 0
```

## Done in ARC 0.10.35

Everything asked, deterministic and plain data. The issue's three blocks pass in `tests/rts_check.md`, which
`build.sh test` / `build.bat test` run.

**Flow fields**
- The API is as asked, plus:
  - `arc_flow_cost`, `arc_flow_blocked_at` and `arc_flow_get_stats` (builds, evictions, fields, blocked cells);
  - `arc_flow_save` / `arc_flow_load` for save_state (costs and cache bookkeeping, about 2 bytes a cell).
- `arc_flow_block_box` nests, so two buildings over the same cells come off one at a time.
- Fields are an integer Dijkstra with diagonals and no corner cutting, the same on every machine.
- A cost change marks every field, and each is rebuilt the next time it's asked for. With the issue's wall, that's
  exactly one rebuild (`flow_fields_built == 2`).
- A loaded cache recomputes its fields without counting them as builds, so `state_check` is exact.
- Not done: the optional two-level sector version for maps over 256 x 256.

**Crowds**
- `arc_crowd_unit` has the fields asked for, plus:
  - `slotted` and `slot`, for formations;
  - working state (`hold`, `best`, `still`, `gen`, `displaced`), zeroed with the rest.
- `arc_crowd_order(u, ids, n, field)` gives an order. `arc_crowd_desc` also has `passes`, `stuck_time` and
  `slot_range`.
- The steering, group arrival, idle units stepping aside and walking back, `stuck` after about a second, and terrain
  height all work as asked.
- `arc_crowd_formation` makes rows facing the way the group travels, front units to the front row.

**Sample**
- In `samples/rts`, units move at 8 units/s. At 6, the wall block's detour (about 145 units of path) didn't fit in
  1,400 ticks.
- Mouse: left-drag selects, right-click orders (SHIFT: formation), F shows the arrows.
- Commands: `select all|none|team T|box`, `order X Z [form]`, `stop`, `build wall`, `unbuild wall`.

**Measured** (`bench`, this workspace, -O2)
- 1,000 units, all moving, on 128 x 128: 0.70–0.80 ms a tick (target 1.5).
- A new 128 x 128 field: 0.85 ms (best of five; target 2).

**Results**
- 200 units: all 200 arrived, none stuck or overlapping, 1 field built.
- The wall built mid-route: all 100 arrived, none inside the wall, 2 builds.
- `state_check` passed mid-move.
- A formation block: 49/49 arrived.

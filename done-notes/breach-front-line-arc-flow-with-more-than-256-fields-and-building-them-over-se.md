# Request from Breach Front Line: arc_flow with more than 256 fields, and building them over several ticks (large battles, gain 4 of 4)

**Why.** Front Line needs up to 320 route maps at a time (bases, depots, defence places, patients). `arc_flow_create` cuts `max_fields` to 256, and `arc_flow_field` works a new map out at once (`flow_ready`), so a tick in which many new goals appear takes very long. In Front Line, with its own route finding, this kind of burst once took the rules at 8,000 units from 1.3 to 13.7 ms a step. It therefore keeps its own (`build_nav`, `nav_field`), at most a few new maps a tick at about 0.5 ms each on 280 x 280 cells.

**Ask.**

1. Allow `max_fields` up to 4,096 (memory is the game's choice), and find a field by its goal without walking the whole list.
2. `void arc_flow_set_budget(arc_flow f, int fields_per_tick)`, 0 (default) as today. With a budget, `arc_flow_field` returns a field that is still waiting, `bool arc_flow_is_ready(arc_flow f, int field)` says so, and until then `arc_flow_dir` gives 0,0 so that the game can walk straight on. The order must depend only on the order of the calls, so that replays stay the same.
3. With a job system (gain 3 of 4): build the waiting fields of a tick side by side.

**Expected gain.** None for Front Line's frame rate today, because it has its own. It would make `arc_flow` usable for large battles in other games, without hitches.

**Game side (to do).** Front Line could then drop its own route maps.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 30; press D; step 20; release D
expect game.score >= 10
```

`arc_flow_create(64, 64, origin, 1, 400)` followed by 400 goals should report `fields == 400` and `evictions == 0`; with a budget of 2, 10 new goals should report `builds` rising by at most 2 a tick.

## Done in ARC 0.12.0

`max_fields` up to 4,096, fields found by a hash of their goal, `arc_flow_set_budget`, `arc_flow_is_ready`, and the waiting fields of a tick built side by side.

- Waiting fields are built at the end of each tick, first asked first built: one asked for in a tick is ready in the next if the budget allows.
- After a cost change (a building) fields asked for wait their turn as well, and those nobody asks for cost nothing. `arc_flow_distance` gives -1 while one waits, `stats.waiting` counts them, a save keeps the order.
- From jobs: `arc_flow_dir` and `_distance`. Ask for the field (`arc_flow_field`) outside.
- A field takes a third of the time it did (280 x 280 cells: 6.3 -> 2.2 ms on the test machine).

Checked as asked: 400 goals with `max_fields` 400 give `fields == 400`, `evictions == 0`; with a budget of 2 `builds` rises by at most 2 a tick (`tests/test_v1200_jobs.c`, on 1, 3 and 8 cores).

# Request (test fixture): the spatial hash (0.10.34, RTS #35)

**Why.** This file checks `samples/rts` the way the RTS request #35 asked: `arc_spatial` queries match brute force on
2,000 units, and a packed crowd of 600 separates with far fewer pair tests than n² / 2.

**Ask.** Nothing; the sample already does this.

## Queries against brute force

```arc-check
game samples/rts/rts.c
args --seed 7
do spawn 2000 random; step 1
do spatial_test 500
expect game.spatial_test.queries == 500
expect game.spatial_test.mismatches == 0
expect game.spatial_test.nearest_mismatches == 0
expect game.spatial_test.rect_mismatches == 0
expect game.spatial_test.pairs_mismatches == 0
```

## A packed crowd separates

```arc-check
game samples/rts/rts.c
args --seed 7
do spawn 600 cluster 50 50; step 120
expect game.units == 600
expect game.units_overlapping == 0
expect game.separate_pairs_checked < 20000
```

## Drawn as instances

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 300 random; spawn 200 cluster 90 90; step 2
expect frame.meshes[name=unit_blue].count == 300
expect frame.meshes[name=unit_red].count == 200
```

## A group crosses the map on one flow field (0.10.35, #36)

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 200 cluster 10 10; select all; order 110 110; step 1500
expect game.units_arrived >= 195
expect game.units_stuck == 0
expect game.units_overlapping == 0
expect game.flow_fields_built == 1
```

## A wall built mid-route

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 100 cluster 10 10; select all; order 110 110; step 200
do build wall 40 0 44 100; step 1400
expect game.units_arrived >= 95
expect game.units_inside_blocked == 0
expect game.flow_fields_built == 2
```

## Saved and loaded mid-move

```arc-check
game samples/rts/rts.c
args --seed 3
do spawn 300 cluster 10 10; select all; order 110 110; step 300
state_check
expect game.units_moving > 0
```

## Formation

```arc-check
game samples/rts/rts.c
args --seed 5
do spawn 49 cluster 20 20; select all; order 90 70 form; step 900
expect game.units_arrived == 49
expect game.units_overlapping == 0
```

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

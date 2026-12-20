# Request (Tidepunk): a stylised water surface (0.10.37)

**Why.** `arc_draw_water` draws a water plane over what is already drawn: deep colour from the floor's depth under it,
foam where it meets things, moving waves, caustics, reflection. This file checks the demo's flooded arena and
`tests/water_island_check.md` does `samples/water` (an island in a tide).

**Ask.** The request's block ran the demo as it is; the demo only draws water with its `water_test` tunable, so its
other pictures stay as they were (no change to anything that doesn't call `arc_draw_water`).

## The flooded demo arena

```arc-check
game samples/demo/demo.c
args --size 640x360
do hud off; set water_test 1; step 10
expect frame.water.on_screen == true
expect frame.water.level exists
expect frame.water.level == 0.25
expect frame.water.drawn == true
shot water.png
```

## No water, no change

```arc-check
game samples/demo/demo.c
args --size 640x360
do hud off; step 10
expect frame.water missing
```

# ARC 0.10.37 (Tidepunk): samples/water, an archipelago in a rising and falling tide

## The island and its tide

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; step 5
expect frame.water.level == 0.3
expect frame.water.on_screen == true
expect game.level == 0.3
shot island.png
do view 0 -20 30; step 1
expect frame.water.on_screen == false
do water 0; step 1
expect frame.water missing
```

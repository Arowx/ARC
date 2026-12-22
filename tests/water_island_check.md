# ARC 0.10.37 (Tidepunk): samples/water, an archipelago in a rising and falling tide; 0.10.40: several surfaces, fog of war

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

## Several surfaces: a raised circle of sea and a pool (0.10.40)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; step 2
expect count(frame.waters[*]) == 1
do surge 1; lake 1; step 2
expect count(frame.waters[*]) == 3
expect frame.water.level == 0.3
expect frame.waters[1].level == 1.3
expect frame.waters[1].circle[2] == 12
expect frame.waters[1].on_screen == true
expect frame.waters[2].level == 3
expect frame.waters[2].area[0] == -34
shot waters.png
```

## Fog of war over the water (0.10.40)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; step 2
expect frame.water.world_mask == false
do fog 1; step 2
expect frame.water.world_mask == true
shot water_fog.png
```

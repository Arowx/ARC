# ARC 0.10.52: custom shaders on samples/looks

Eight looks from text files, drawn by the software renderer as on a graphics card.

## Every shader compiles, and params can be set while it runs

```arc-check
game samples/looks/looks.c
args --size 640x360
do melt 0.45; step 5
expect game.shaders_ok == 8
expect count(frame.shaders[*]) == 8
expect frame.shaders[0].name contains "lava"
expect frame.shaders[0].ok == true
expect frame.shaders[0].params.speed == 0.25
shot looks_a.png
do shader lava speed 2; shader toon bands 5; step 1
expect frame.shaders[0].params.speed == 2
expect frame.shaders[2].params.bands == 5
```

## The force field answers a hit

```arc-check
game samples/looks/looks.c
args --size 640x360
do hit; step 20
expect game.hit < 0.5
shot looks_hit.png
```

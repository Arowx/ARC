# ARC 0.10.54: haze on samples/haze

Sunbeams through windows, mist in a wood, lamps in a street. The brightness itself is checked in `tests/test_post.c` (L_HZEVEN .. L_HZLAMP).

## The sun's beams need its shadows; one haze a view

```arc-check
game samples/haze/haze.c
args --size 480x270
do scene hall; step 2
expect frame.haze.views == 1
expect frame.haze.sun_shadows == true
expect frame.haze.steps == 32
shot haze_hall.png
do haze 0; step 1
expect frame.haze missing
```

## Lamps with beams of their own

```arc-check
game samples/haze/haze.c
args --size 480x270
do scene street; density 0.1; steps 16; step 2
expect frame.haze.shadow_lamps == 3
expect frame.haze.density == 0.1
expect frame.haze.steps == 16
shot haze_street.png
```

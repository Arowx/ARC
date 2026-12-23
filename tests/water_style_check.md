# ARC 0.10.41 (Tidepunk): the stylised water look on samples/water

The acceptance blocks of issues #43 to #47, as asked.

## Several foam lines per shore that drift in (#43)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset foam_lines 3; step 5
expect frame.water.on_screen == true
expect frame.water.foam_lines == 3
shot shore_lines.png
do wset foam_lines 0; step 1
expect frame.water.foam_lines == 0
```

## A third water colour and cel bands (#44)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset mid_rgb 0x1F8A8A; wset bands 3; step 5
expect frame.water.on_screen == true
expect frame.water.bands == 3
shot bands.png
do wset bands 0; step 1
expect frame.water.bands == 0
```

## A foam texture (#45)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset foam_map 1; step 5
expect frame.water.on_screen == true
expect frame.water.foam_map == true
shot foam_map.png
do wset foam_map 0; step 1
expect frame.water.foam_map == false
```

## Broad, tinted toon highlights (#46)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset glint_size 0.6; wset glint_rgb 0xFF9A5A; wset glint_steps 2; step 5
expect frame.water.on_screen == true
expect frame.water.glint_size == 0.6
shot glint.png
```

## A wind direction (#47)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset wave_dir_x 1; wset wave_dir_z 0.5; step 5
expect frame.water.on_screen == true
expect frame.water.wave_dir exists
expect frame.water.wave_dir[1] == 0.5
shot wind.png
```

## Caustics that blur with depth (0.10.42)

```arc-check
game samples/water/water.c
args --size 640x360
do tide 1.5; step 2
expect frame.water.caustic_blur == 0
do wset caustic_blur 1; step 1
expect frame.water.caustic_blur == 1
shot caustic_blur.png
```

## All together, and the state still saves

```arc-check
game samples/water/water.c
args --size 640x360
do toon 1; step 120; state_check
expect frame.water.bands == 3
expect frame.water.foam_lines == 3
expect frame.water.foam_map == true
shot toon.png
```

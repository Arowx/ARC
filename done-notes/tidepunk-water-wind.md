# Request from Tidepunk: a wind direction for arc_water waves and foam

**Why.** The `arc_water` noise and normal-map layers scroll in fixed directions, so the sea has no prevailing wind.
The concept reads as wind-driven, with ripples and foam drifting one way, and a direction would also let the game
match drifting smoke and airship sway.

**Ask.** A new optional field on `arc_water`:

```c
float wave_dir_x, wave_dir_z;   /* wind direction in world space (0,0 = today's fixed scroll); waves, the normal
                                   map layers and the foam noise / foam_map drift mostly along it */
```

The two layers stay at slightly different angles (e.g. +-25 degrees) so it doesn't look like one sliding sheet.
All four renderers; `frame.water` gains `wave_dir` [x, z].

**Game side (ready).** The game has a wind vector for smoke; it will pass the same one.

## Acceptance

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset wave_dir_x 1; wset wave_dir_z 0.5; step 5
expect frame.water.on_screen == true
expect frame.water.wave_dir exists
shot wind.png
```

## Done in ARC 0.10.41

- `wave_dir_x, wave_dir_z`, any length: the wave layers, normal map layers and foam (noise or `foam_map`) drift within
  25 degrees of it at their usual speeds (`wave_speed` still scales the waves). `frame.water.wave_dir` = what you set.
- Caustics on the floor keep their own drift, and shore lines always travel to the shore.
- Guard with `#if ARC_HAS_WATER_STYLE`. The acceptance block passes in `tests/water_style_check.md`.

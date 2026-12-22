# Request from Tidepunk: a third water colour and cel bands (arc_water)

**Why.** The concept sea has three clear tones: bright turquoise shallows, a mid teal, and dark green-black deep
water, with fairly hard steps between them, like cel shading. `arc_water` has two colours (`shallow_rgb`,
`deep_rgb`) and a smooth linear fade over `deep`, so the game's sea reads as one flat teal (see
look3_concept_vs_game.png and sea_echoes.png in the project files).

**Ask.** New optional fields on `arc_water` (0 = today's picture):

```c
uint32_t mid_rgb;     /* colour at mid_depth (0 = no middle colour, two-colour fade as today) */
float    mid_depth;   /* where mid_rgb is reached, between 0 and `deep` (deep * 0.4) */
int      bands;       /* 0 = smooth; 2..8 = the depth colour steps into this many flat bands */
float    band_soft;   /* 0..1 softness of each step edge in world depth (0.1); keeps edges from aliasing */
```

Clarity and caustics keep following the real depth (not the banded one). All four renderers; `frame.water` gains
`bands`.

**Game side (ready).** The game will set shallow 0x5FE3D0, mid 0x1F8A8A, deep 0x0F3A3A, bands 3.

## Acceptance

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

(`wset FIELD VALUE` as in the shore-lines request: a samples/water agent command that sets an `arc_water` field.)

## Done in ARC 0.10.41

- `mid_rgb`, `mid_depth`, `bands`, `band_soft` as asked. With `mid_rgb` and `bands = 3` the three flat tones are exactly
  shallow, mid and deep. Clarity and caustics follow the real depth. `frame.water.bands`.
- The sky reflection still lies over the bands and softens them a little in the distance: lower `reflect` (say 0.25)
  for flatter tones.
- Guard with `#if ARC_HAS_WATER_STYLE`. The acceptance block passes in `tests/water_style_check.md`.

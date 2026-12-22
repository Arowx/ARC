# Request from Tidepunk: a foam texture for arc_water

**Why.** The concept's foam is painted: lacy white with holes and curls. `arc_water` breaks its foam with built-in
value noise, which gives soft blobs. Stylised water usually cuts foam from a tiling foam texture (often two copies
scrolled against each other) thresholded by the foam mask, so the shape gets thinner further from the contact.

**Ask.** New optional fields on `arc_water` (0 = today's noise):

```c
arc_texture foam_map;      /* tiling greyscale foam pattern; used instead of the noise for contact foam and for
                              the shore foam lines (see the shore-lines request) */
float foam_map_scale;      /* repeats per world unit (0.5) */
float foam_threshold;      /* 0..1: how the mask cuts the pattern; higher = thinner, lacier foam (0.5) */
```

Two samples scrolled in different directions at `wave_speed` (and along `wave_dir` from the wind request, when set).
All four renderers; `frame.water` gains `foam_map` (true when one is used).

**Game side (to do).** The game will make a 256 x 256 tiling foam texture (Ludo or hand painted) in assets/.

## Acceptance

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset foam_map 1; step 5
expect frame.water.on_screen == true
expect frame.water.foam_map == true
shot foam_map.png
```

(`wset foam_map 1` makes samples/water load or generate a tiling foam pattern and set it.)

## Done in ARC 0.10.41

- `foam_map`, `foam_map_scale`, `foam_threshold` as asked: two copies drifting apart (along the wind when set), for the
  contact foam and the shore lines. `frame.water.foam_map`.
- White is foam. Create it with `ARC_TEX_MESH` (smooth, repeating, mipmaps) so it doesn't shimmer from far away.
- `samples/water` has code for a lace pattern (`make_foam`) that you can copy until the painted one is ready. A wider
  `foam_width` (1 or so) shows more of the pattern.
- Guard with `#if ARC_HAS_WATER_STYLE`. The acceptance block passes in `tests/water_style_check.md`.

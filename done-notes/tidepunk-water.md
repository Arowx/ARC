# Request from Tidepunk: a stylised water surface (depth colour, shoreline foam, moving waves, caustics)

**Why.** Tidepunk is an RTS on a tidal archipelago; the sea covers most of the screen and the tide rises and falls
all game. The look target is a painted concept (project concept-art/tidepunk-2.png): clear green-teal shallows with
the sand visible through them, deeper teal further out, white foam ribbons that follow every shoreline and swirl a
little, soft wave ripples catching the pink sunset, and caustic light on the sand under shallow water.

Today the game builds this itself (src/look.c): a 161 x 161 vertex grid at the tide height, recoloured on the CPU
from the terrain height whenever the tide moves (depth -> colour and alpha, a foam band at depth 0..0.4), drawn with
`arc_draw_mesh_alpha`. It works, but:
- the foam and colour are per vertex (1.6 world units apart), so shorelines are blocky and foam is a smeared band,
  not crisp ribbons;
- nothing moves: no ripples, no foam drift, so the sea reads as a flat sheet;
- the colour depends on terrain height only, so units, rocks and props standing in the water get no foam ring and no
  depth tint;
- there are no caustics, and the sky / sunset reflection is weak.

**Ask.** A water surface in ARC that any game can use (lakes, seas, rivers), drawn per pixel from the scene's depth:

```c
typedef struct {
    float level;                       /* world y of the surface (the game moves it every tick) */
    float x0, z0, x1, z1;              /* area covered (0 = everything the camera sees) */
    uint32_t shallow_rgb, deep_rgb;    /* colour at depth 0 and at depth `deep` (water depth = surface to scene depth) */
    float deep;                        /* depth where deep_rgb is reached (2) */
    float clarity;                     /* 0..1: how much of the floor shows through at depth 0 (0.8), fading to 0 at deep */
    uint32_t foam_rgb; float foam_width, foam_amount;  /* foam where the surface meets anything (terrain, meshes): width in
                                                           world units (0.4), broken by noise into ribbons that drift */
    float wave_scale, wave_speed, wave_strength;       /* animated normals: two scrolling noise layers (built in, no
                                                           texture needed) or the game's normal map below */
    arc_texture normal_map;            /* optional */
    float reflect;                     /* 0..1 sky / environment reflection with Fresnel; uses arc_reflection_plane
                                          when one is set at `level` */
    float caustics;                    /* 0..1 animated caustic light added to the floor under shallow water */
} arc_water;
void arc_draw_water(const arc_water *w);    /* in draw, after the opaque scene */
```

- Works with the existing light, fog, post (bloom picks up bright foam and highlights) and arc_reflection_plane.
- Waves are visual only (normals), not geometry: the game's tide and walkability stay the game's.
- Must not change any picture that doesn't call it. All four renderers (the software one too, so headless shots and
  `frame` show it; `frame.water` {level, on_screen} would be enough to test).

**Game side (ready).** src/look.c already has the level (the tide), the colours and an area (-64..192 square); the
game will replace its CPU-coloured grid with one `arc_draw_water` call and keep the grid as the fallback below
`ARC_HAS_WATER`. Units in the water will get foam rings for free.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 10
expect frame.water.on_screen == true
expect frame.water.level exists
shot water.png
```

## Done in ARC 0.10.37

- `arc_water` / `arc_water_default()` / `arc_draw_water(&w)` as asked: depth colour (`shallow_rgb` → `deep_rgb` over
  `deep`, `clarity`), shoreline foam wherever the surface meets something (`foam_rgb`, `foam_width`, `foam_amount`),
  moving waves (noise, or your tiling `normal_map`), sun glint, fresnel reflection of the sky or of the mirror pass
  (`arc_reflection_plane` at the same height), caustics in the shallows, fog. `x0, z0, x1, z1` limit it to a rectangle.
- A full-screen pass that reads the depth drawn so far: no mesh, nothing uploaded per frame. The same picture on the
  software renderer, GL 3.3, WebGL2 and D3D11, in standard, reversed and infinite depth, and with post effects.
- No change to anything that doesn't call it (no pass, no frame JSON). `frame.water` = `level`, `on_screen`, `drawn`.
- Your acceptance block ran the demo as it is; the demo draws water only with its new `water_test` tunable (off by
  default, so its other pictures don't change). `tests/water_check.md` is your block with `set water_test 1`, plus a
  block that checks no water when it isn't called.
- `samples/water`: an island chain in a rising and falling tide, with rocks and boats foaming. `tide 0.3`, `reflect 1`,
  `fx 1`, `view 40 55 22`.
- Tide: change `w.level` each frame. One surface per pass (the last call wins).

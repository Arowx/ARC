# Request from Tidepunk: several foam lines per shore that drift in (arc_water shore distance field)

**Why.** The Tidepunk concept sea (project concept-art/tidepunk-2.png) has a crisp white line where water meets sand
and then two or three broken "echo" foam lines further out that travel towards the shore and fade. It is the
strongest read in the picture. `arc_draw_water` (0.10.37) draws foam from the depth difference under each pixel, so
it can only make one band at the contact. The game fakes the echo lines today with extra alpha geometry that has to
be rebuilt as the tide moves, and they don't animate.

The usual technique: a baked "distance to shore" field for the map. The shader draws crests of
`sin(dist * freq - time * speed)` between the shore and `shore_reach`, breaks them with noise (or the foam texture,
see the foam-texture request), and fades them with distance, so lines appear offshore and roll in.

**Ask.** New optional fields on `arc_water` (0 = today's picture):

```c
arc_texture shore_sdf;              /* R8 or R16: distance to the nearest shore at `level`, 0 at the shore */
float shore_x0, shore_z0, shore_x1, shore_z1;   /* world area the texture covers (0 = the water rectangle) */
float shore_reach;                  /* world units the field covers (6) */
int   foam_lines;                   /* echo lines beyond the contact foam (0 = off, e.g. 3) */
float foam_line_spacing;            /* world units between lines (1.2) */
float foam_line_speed;              /* how fast they travel towards the shore (0.4) */
float foam_line_width;              /* 0..1 of the spacing (0.25); lines thin and fade with distance */
```

and a helper to make the field, cheap enough to call a few times per tide cycle:

```c
/* distance to shore at `level` from a height grid (w x h samples over x0..x1, z0..z1), written into `reuse`
   when given (no new texture per call); returns the texture */
arc_texture arc_water_shore_bake(const float *heights, int w, int h, float x0, float z0, float x1, float z1,
                                 float level, float reach, arc_texture reuse);
```

(A terrain overload, `arc_water_shore_bake_terrain(arc_terrain t, float level, int res, float reach, arc_texture
reuse)`, would also do.) Must not change any picture that doesn't set the new fields; all four renderers.
`frame.water` gains `foam_lines` (the number drawn, 0 when off).

**Game side (ready).** src/look.c has the height grid (161 x 161 over -64..192) and the tide level. It will bake when
the tide moves past a step (every 0.1 units) and drop its fake echo-line geometry under `ARC_HAS_*` for this.

## Acceptance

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

(`wset FIELD VALUE` is a new agent command in samples/water that sets an `arc_water` field, and the sample bakes the
shore field from its island heights.)

## Done in ARC 0.10.41

- The fields as asked, with the defaults you gave (`foam_lines` 1..8; 0 = off), and both helpers:
  `arc_water_shore_bake` and `arc_water_shore_bake_terrain`. The field is 16-bit (red high, green low), and a plain
  grey picture works too. First texel at `x0, z0`, last at `x1, z1`, like the height grid.
- For src/look.c: bake with your 161 x 161 heights over -64..192, passing the last texture as `reuse` (0.75 ms here);
  set `shore_sdf`, `shore_reach` (the reach you baked) and `shore_x0 .. shore_z1` = -64, -64, 192, 192.
- Lines get thinner and fainter with the distance, and are cut by `foam_map` when one is set.
- `frame.water.foam_lines` is 0 when the shore field is missing, so a check catches a forgotten bake.
- Guard with `#if ARC_HAS_WATER_STYLE`. The acceptance block passes in `tests/water_style_check.md`.

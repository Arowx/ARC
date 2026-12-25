# Bounced light (light grids)

Third item of the lighting list (25 Dec 2026). Allan: "yes" to light probes, off by default.

## Done in ARC 0.10.46

`arc_light_grid_create / _bake / _ready / _save / _load / _destroy`, `arc_set_light_grid`, `arc_draw_light_grid`. `ARC_HAS_LIGHT_GRID` (1046),
`samples/bounce`.

- Per probe: irradiance (8x8 octahedral) and mean distance with spread (14x14), as in DDGI, but baked once on the CPU by rays against the level's
  triangles (average colour a triangle, SAH tree). Default 1024 rays, 3 bounces; 256 rays left blotches.
- Bake here on one core: 384 probes, 432 triangles 0.6 to 0.8 s; the FPS template's level (1875 probes, 63,000 triangles) 2.2 s.
- Leak test: two closed rooms glowing red and blue, 10 cm apart: each stays its own colour within 4/255, quads 0.4 from the wall.
- Known limit: a probe that lands close behind an object darkens the wall around it (seen at 1.0 spacing in the sample, soft at 0.7). Moving such
  probes away from surfaces, as DDGI does, would fix it at the cause; not done.
- Not baked: see-through, posed and GPU-resident meshes. Water ignores the grid. One grid at a time.
- Checked: self-test; looks L_LGSKY / L_LGROOM / L_LGBOUNCE (software, OpenGL both depth modes) against worked-out colours. Direct3D 11's shader
  only validated with glslang until post-d3d is run on Windows.

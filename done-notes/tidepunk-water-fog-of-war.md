# Request: arc_draw_water darkened by arc_set_world_mask (fog of war)

**What:** the water surface from `arc_draw_water` ignores `arc_set_world_mask`. Everything else in 3D (terrain, meshes,
markers, particles) is darkened by the mask, so in fog of war the land goes dark but the sea over it stays bright, and
where the water is shallow and clear the darkened seabed shows through as black seams along the shores.

**Why:** Tidepunk (RTS on a tidal archipelago) now has fog of war. Most of its map is sea, so the fog barely shows,
and the shallows look broken where seen and unseen tiles meet.

**API wished for:** none new: `arc_draw_water` follows the world mask like every other 3D draw (darkened toward
`dark_rgb` by the mask's red channel, with the same soft edges). Optionally `arc_water.no_world_mask` to opt out.

```arc-check
# a game with fog: water outside the mask's seen area is darker than inside
expect frame.water.world_mask == true
```

## Done in ARC 0.10.40

- `arc_draw_water` follows `arc_set_world_mask` with the same soft edges as meshes, on every renderer: colour, foam,
  glints, reflections and caustics. Nothing to change in the game.
- `arc_water.no_world_mask = true` opts a surface out. `frame.water.world_mask` says whether it is masked.
- `samples/water` shows it with `fog 1` (`tests/water_island_check.md`).

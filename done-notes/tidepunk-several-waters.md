# More than one water surface a frame (or a round one)

## What
`arc_draw_water` keeps only the last call of a frame: its parameters live in the pass (`p->wtr`), so a second call
replaces the first. Allow a few water surfaces a frame (say up to 4), each with its own level and area, and let an
area be a circle (`cx, cz, radius`) as well as a rectangle.

## Why
Tidepunk's Tide Caller raises the sea by 1 unit in a 12-unit circle for 20 seconds. Drawing that as a second
`arc_draw_water` over the main sea wiped out the main sea, so the game draws a see-through disc mesh instead, which
has no foam, caustics or depth colour. Lakes at different heights, a flooded crater or a moat above sea level need
the same.

## API wish
```c
typedef struct { ... float cx, cz, radius; /* > 0: a circle instead of x0..z1 */ } arc_water;
void arc_draw_water(const arc_water *w);   /* up to ARC_MAX_WATERS (4) a frame, each drawn with its own settings */
```
`frame.water` could become a list (`frame.waters[]`) with the first kept as `frame.water`.

## Check
```arc-check
exe build/arc_samples_water_headless
do step 2; frame
expect frame.waters.count == 2
```

## Done in ARC 0.10.40

- Up to 4 (`ARC_MAX_WATERS`) `arc_draw_water` calls a pass, each with its own settings; `cx, cz, radius` for a circle.
- **For the Tide Caller:** copy the main sea's `arc_water`, set `level + 1` and the circle, and draw it too, in any
  order. The raised circle replaces the sea under it, so the two never blend. There is no wall drawn at its rim.
- `frame.waters` is a list with `level`, `on_screen`, `drawn`, `world_mask` and `area` / `circle`; `frame.water` is the
  first. Count them with `expect count(frame.waters[*]) == 2` (arc-check has no `.count` on a list).
- `samples/water` still draws one surface by default; `surge 1` adds the circle and `lake 1` a pool
  (`tests/water_island_check.md`).
- Guard with `#if ARC_HAS_WATERS`.

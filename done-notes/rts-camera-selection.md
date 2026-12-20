# Request from RTS: an RTS camera, box selection, health bars and a minimap

**Why.** Every RTS needs the same controls, and players notice at once when any are missing or feel off. These are:
a camera that pans with WASD/arrows and the screen edge, zooms with the wheel and tilts as it does, rotates and stays
inside the map; drag-box and click selection; health bars over hundreds of units; and a minimap you can click.
ARC has the pieces (`ARC_RIG_TOPDOWN`, `arc_world_to_screen`, `arc_screen_ray`, markers, render targets,
`arc_terrain_splat_map`, the world mask), but every game would have to put them together the same way.

**Ask.**

**1. `ARC_RIG_RTS` camera rig** (a perspective rig that reads its own input when asked):

```c
/* new fields in arc_cam_rig, used by ARC_RIG_RTS */
float zoom, zoom_min, zoom_max;      /* distance from target; wheel steps between min and max (defaults 12, 6, 60) */
float pitch_near, pitch_far;         /* pitch at zoom_min / zoom_max (defaults 0.9, 1.25 rad) */
float pan_speed;                     /* world units per second at zoom 20 (scales with zoom; default 25) */
int   edge_pan;                      /* pixels from the edge that pan (0 = off; default 12; off while the mouse is captured or outside the window) */
ARC_API void arc_cam_rig_rts_input(arc_cam_rig *r, float dt);   /* in tick: WASD / arrows, edge, wheel, Q/E or middle-drag rotate */
```

- `bounds` keep the target inside the map; target height follows the terrain when one is set with
  `arc_cam_rig_set_world` (or a new `arc_cam_rig_set_terrain`).
- Smooth zoom with `follow_lag`.
- Respect `arc_app.physical_keys`.
- `cam` and `frame.camera.rig` show zoom.

**2. Selection helpers** (local UI, so they need not be deterministic: they turn into commands):

```c
/* indices of the points whose screen position (last drawn camera, viewport-aware) is inside the box; returns count */
ARC_API int  arc_select_box(arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max);
/* the point under px (nearest to the screen ray within its radius), -1 if none */
ARC_API int  arc_select_pick(arc_v2 px, const arc_v3 *pos, const float *radius, int n);
/* the drag rectangle, drawn in the UI layer (thin outline + faint fill); listed in frame.rects with kind "select" */
ARC_API void arc_draw_select_box(arc_v2 a, arc_v2 b, uint32_t rgb);
```

**3. Bars over units in one draw call:**

```c
typedef struct { arc_v3 pos; float fill; uint32_t rgb; } arc_bar;    /* fill 0..1 */
ARC_API void arc_draw_bars(const arc_bar *bars, int n, float width_px, float height_px, float lift);
```

- Screen-space size at any zoom, drawn after the 3D (on top), culled off screen, hidden by `hud off`.
- In `frame` as `frame.bars` (`count`, `on_screen`).

**4. Minimap:**

```c
typedef struct {
    arc_texture ground;                  /* e.g. arc_terrain_splat_map or a baked colour map */
    float x0, z0, x1, z1;                /* the world it covers */
    const arc_v3 *dots; const uint32_t *dot_rgb; int ndots; float dot_px;
    arc_texture fog;                     /* optional: the same mask as arc_set_world_mask */
    const arc_cam_rig *rig;              /* optional: draw the camera's view trapezoid */
} arc_minimap;
ARC_API void   arc_draw_minimap(const arc_minimap *m, float x, float y, float w, float h);      /* screen rect */
ARC_API bool   arc_minimap_to_world(const arc_minimap *m, float x, float y, float w, float h, arc_v2 px, arc_v3 *out);
```

- One or two draw calls for the dots.
- `frame.minimap` gives `rect`, `dots`, `view` (the trapezoid's corners in pixels).

**Must not change:** the existing rig kinds and their defaults.

**Game side (ready / to do).** Nothing yet; this is for the RTS template. Workaround: a `TOPDOWN` rig moved by game
code, and selection by looping `arc_world_to_screen` over the units.

## Acceptance

```arc-check
game samples/rts/rts.c
args --size 1280x720 --seed 1
do look_at 50 50; spawn 20 cluster 50 50; step 2
do mouse 400 160; press MOUSE_LEFT; step 1; mouse 880 560; step 1
expect frame.rects[kind=select] exists
do release MOUSE_LEFT; step 2
expect game.selected == 20
do mouse 5 5; click; step 2
expect game.selected == 0
```

```arc-check
game samples/rts/rts.c
args --size 1280x720 --seed 1
do look_at 50 50; step 2
do press D; step 60; release D; step 30
expect game.cam.x > 55
do mouse 1279 360; step 60; mouse 640 360; step 30
expect game.cam.x > 60
do wheel 5; step 30
expect game.cam.zoom < 12
do wheel -50; step 60
expect game.cam.zoom <= 60
expect game.cam.pitch > 1.0
```

```arc-check
game samples/rts/rts.c
args --size 1280x720 --seed 1
do look_at 50 50; spawn 300 random; step 2
expect frame.bars.on_screen > 0
expect frame.minimap.dots == 300
do minimap_click 0.9 0.1; step 30
expect game.cam.x > 80
expect game.cam.z < 20
expect frame.dropped == 0
```

## Done in ARC 0.10.36

Everything asked. The issue's three blocks pass in `tests/rts_check.md`, which `build.sh test` / `build.bat test`
run. Existing rig kinds and defaults are unchanged.

**Camera**
- `ARC_RIG_RTS` has the fields as asked, plus `rotate_speed`. Runtime: `zoom_now` and `pitch_now`.
- `edge_pan`: 0 means the default, 12 px, and a negative value turns it off. (The request said both "0 = off" and
  "default 12", so I picked one.)
- `arc_cam_rig_rts_input` reads WASD / arrows (physical keys respected), the screen edge, the wheel, Q / E and a
  middle-drag.
- Pitch is radians above the horizon, easing from `pitch_near` at `zoom_min` to `pitch_far` at `zoom_max`.
- `bounds` hold the target and `follow_lag` smooths pans and zoom. `arc_cam_rig_set_terrain(t)` is the new terrain
  hook.
- `cam` and `frame.camera.rig` show zoom, pitch and yaw.
- The screen's right is (-cos yaw, 0, sin yaw), so `yaw = pi` looks toward -z with +x to the right. That's how the
  sample sets it, and it fits the acceptance (D increases x, the minimap's top is z0).

**"Off outside the window"**
- The mouse now reads (-1, -1) after it leaves the window with no button held, on Windows (`WM_MOUSELEAVE`), X11
  (`LeaveNotify`) and the web (`mouseleave`). Before, it kept the last position inside.
- Edge panning also waits until the mouse has been placed, since headless runs start at 0,0.
- I could only test this headless. The Windows and browser leave events need a hand check.

**Selection**
- `arc_select_box` / `arc_select_pick` use the last drawn camera (viewport-aware), as asked.
- I added `arc_select_box_ex` / `arc_select_pick_ex`, which take a camera and view size. A headless tick never
  draws, so the sample uses these with `arc_cam_rig_camera(&rig)`, and replays pick the same units.
- `arc_draw_select_box` puts a rect with `"kind": "select"` in `frame.rects`.

**Bars and minimap**
- `arc_draw_bars` and `arc_draw_minimap` are 2D: batched white quads, hidden by `hud off`.
- `frame.bars` gives {count, on_screen}. `frame.minimap` gives {rect, dots, view}, with the view trapezoid's corners
  in pixels.
- The fog texture is drawn multiplied over the map, so white means seen. It needs the same value in r, g and b.

**Sample**
- `samples/rts` uses all of it: drag and click selection of any team, right-click orders (on the minimap too), and
  left-click on the minimap looks there.
- Commands: `look_at X Z`, `minimap_click U V`. The dump gains `cam` {x, z, zoom, pitch, yaw}.
- The bars' health values are made up from each unit's index, since there's no combat yet.

**Results:** selection 20 then 0; camera x > 55 then > 60, zoom < 12, then zoom <= 60 with pitch > 1.0; 252 of 500
bars on screen in a busy scene; minimap dots 300; the minimap click moved to x > 80, z < 20; nothing dropped.

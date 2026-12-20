# RTS screens (0.10.36): box selection, bars over units, the minimap

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **RTS screens (0.10.36): box selection, bars over units, the minimap** · [quick reference](../QUICK.md) · [full API](../API.md)


The camera is ARC_RIG_RTS (camera rigs). Selection is local UI that turns into the game's commands: arc_select_box
   and arc_select_pick use the camera last drawn with (inside draw: the current view; in tick: last frame's viewport
   under the point); the _ex forms take a camera and view size, so a tick picks the same units in a replay and in a
   headless run that never drew. A point counts when its circle (radius world units, NULL = 0) touches the box on
   screen; a pick is the nearest point whose sphere the ray through px passes (radius NULL = 0.5).
     // tick: on release of a drag from G.drag_from (in pixels)
     arc_camera c = arc_cam_rig_camera(&G.rig);
     int n = arc_select_box_ex(&c, (float)arc_width(), (float)arc_height(), G.drag_from, arc_mouse(), pos, rad, G.n, ids, MAX);
     // draw: arc_draw_select_box(G.drag_from, arc_mouse(), 0x60FF60); arc_draw_bars(bars, nb, 24, 4, 1.2f);
   Bars and the minimap are 2D: drawn over the 3D, hidden by `hud off`, batched (white quads share a draw call). In
   frame: rects of kind "select", `bars` {count, on_screen}, `minimap` {rect, dots, view: the camera's ground
   trapezoid in pixels}.

```c
ARC_API int arc_select_box(arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max);    // returns the count (out: the first max)
ARC_API int arc_select_box_ex(const arc_camera *c, float view_w, float view_h, arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max);
ARC_API int arc_select_pick(arc_v2 px, const arc_v3 *pos, const float *radius, int n);    // -1 = none
ARC_API int arc_select_pick_ex(const arc_camera *c, float view_w, float view_h, arc_v2 px, const arc_v3 *pos, const float *radius, int n);
ARC_API void arc_draw_select_box(arc_v2 a, arc_v2 b, uint32_t rgb);    // the drag rectangle: outline and a faint fill
typedef struct { arc_v3 pos; float fill; uint32_t rgb; } arc_bar;    // fill 0..1
```

bars of width x height pixels at any zoom, lift world units above pos; off-screen ones are skipped (0 = 24 x 4)

```c
ARC_API void arc_draw_bars(const arc_bar *bars, int n, float width_px, float height_px, float lift);
typedef struct { arc_texture ground; float x0, z0, x1, z1; const arc_v3 *dots; const uint32_t *dot_rgb; int ndots; float dot_px; arc_texture fog; const arc_cam_rig *rig; } arc_minimap;
ARC_API void arc_draw_minimap(const arc_minimap *m, float x, float y, float w, float h);    // screen rect, from draw
```

a pixel inside the drawn minimap -> the world point (y 0); false outside it

```c
ARC_API bool arc_minimap_to_world(const arc_minimap *m, float x, float y, float w, float h, arc_v2 px, arc_v3 *out);
```

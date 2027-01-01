# Render targets, screenshots and frame timing

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Graphics** · [quick reference](../QUICK.md) · [full API](../API.md)


---- Render targets: draw into a texture, then draw that texture (UI canvases, minimaps, pixel-art scaling) ----

```c
ARC_API arc_texture arc_target_create(int w, int h, bool smooth);
```

Until arc_target_end, every draw (2D and 3D) goes into `target`. Targets nest. clear: fill with argb first
   (alpha byte 0 = transparent here). Each pass uses the camera and lights set while it is current.

```c
ARC_API void arc_target_begin(arc_texture target, bool clear, uint32_t argb);
ARC_API void arc_target_end(void);
ARC_API int arc_target_width(void);    // size of what is being drawn into now (the screen outside any target)
ARC_API int arc_target_height(void);
```

0.10.88 what a target held when the last frame was finished: width x height x 4 bytes, RGBA, top row first. Drawn into in this frame: ask in the next
   one. It waits for the graphics card (a millisecond or so): for a photograph or a map to keep, not for every frame. false: not a target, nothing drawn
   (headless without --render-all).

```c
ARC_API bool arc_target_read(arc_texture target, uint8_t *rgba);
```

---- 0.10.2 split-screen: several views of one world in one window ----
   Between arc_viewport_begin and arc_viewport_end everything is drawn into that rectangle of the window (pixels,
   top-left origin; clipped to the window) as if it were the whole screen: set its camera with arc_set_camera, draw
   the world, then its HUD. Inside a viewport arc_width / arc_height / arc_aspect, arc_target_width, 2D, UI,
   arc_safe_area, arc_mouse, arc_world_to_screen and arc_screen_ray all work in the viewport's own pixels (0,0 = its
   top-left), so HUD code doesn't change. Each viewport gets its own sky, light tiles, light shadows, sun shadow
   cascades fitted to its camera, planar reflection, and the post effects of arc_set_post (SSAO, bloom, FXAA, ...).
   A frame with no viewports draws exactly as before. Viewports can't nest, and must start outside render targets
   (targets can be used inside one). Up to ARC_MAX_VIEWPORTS a frame. The `camera` / `cam rig` overrides change only
   the window's own camera. On D3D11 with MSAA the viewports are drawn without it.
   Between frames (in tick) arc_screen_ray(px) with a window pixel picks through the viewport under px (last frame's
   viewports and cameras); arc_viewport_at tells which one that is. Players and pads: see docs/split-screen.md.

```c
#define ARC_MAX_VIEWPORTS 4
ARC_API void arc_viewport_begin(int x, int y, int w, int h);
ARC_API void arc_viewport_end(void);
ARC_API int arc_viewport_current(void);    // index of the viewport being drawn (in begin order), -1 outside
ARC_API int arc_viewport_count(void);    // viewports this frame so far (in draw), else last frame's
ARC_API bool arc_viewport_rect(int index, int *x, int *y, int *w, int *h);    // its window rectangle (as above)
```

the viewport under window pixel px (-1: none); local (may be NULL) = px in that viewport's pixels

```c
ARC_API int arc_viewport_at(arc_v2 px, arc_v2 *local);
```

a world point to window pixels through viewport index's camera (false: behind it)

```c
ARC_API bool arc_viewport_world_to_screen(int index, arc_v3 p, arc_v2 *out);
```

Save the last rendered frame as PNG (works in every backend, including headless).

```c
ARC_API bool arc_screenshot(const char *path);    // .png, or .jpg/.jpeg (quality 90: a 1920x1080 shot is well under 1 MB)
```

Save a screenshot once the current frame has been drawn (from tick or draw; works headless and in
   immediate mode). Prints "ARC ok shot PATH" like the agent command.

```c
ARC_API void arc_screenshot_after_frame(const char *path);
```

0.10.1 contact sheets for art review: register meshes in draw() with arc_sheet_add (it only records while the
   `sheet` command collects, so it costs nothing otherwise); `sheet FILE.png [COLS] [cell WxH] [bg RRGGBB|transparent]
   [margin M]` draws each in its own cell, framed by arc_camera_fit from the front (a little above and to the right),
   under the same light, with its label underneath, and prints "ARC sheet {cells...}". Cells are at most the window's
   size. Posed meshes are framed by their bind-pose box. `shot FILE.png crop [MARGIN]` trims a screenshot to what
   differs from its corner colour.

```c
ARC_API void arc_sheet_add(arc_mesh mesh, arc_m4 model, const arc_mesh_style *style, const char *label);
ARC_API int arc_sheet_count(void);    // items registered while collecting
typedef struct { int draw_calls, instances, triangles, lines, quads, passes; float cpu_ms, frame_ms; float tick_ms; double avg_frame_ms; const char *backend; int dropped; int culled; int lod_instances[4]; int cells_visible; int static_draws; int textures, textures_compressed; long long texture_bytes; int vertices_2d, vertices_2d_max; int out_of_view, hidden; int materials_sent, materials_same; int short_batches; float gpu_ms; const char *gpu; int shadow_casters, shadow_skipped; } arc_gfx_stats;
ARC_API arc_gfx_stats arc_stats(void);
```

0.11.6 Direct3D 11 draws most batches with short versions of its mesh shader by itself; the picture stays the same. 0.11.7: there is one for
   each kind of batch and set of things that are on around it (lamps, environment map, light grid, wet ground, world mask, a mirror pass) or in
   its mesh (detail map, hex tiling, parallax, a melting level of detail). Plain ones are there from the start; the others are made in the
   background when a game first needs them, about a second each, and kept in its save folder; the whole shader draws meanwhile. Always the
   whole shader: paint maps, patterns, glow masks, texture layers by draw, cutaways, a mesh that shows the planar reflection, holograms,
   dissolving, outlines. `--full-shaders` or the command `full_shaders on|off` draws everything with the whole one, to compare.
0.10.69: measure how long the graphics card works on each frame (stats.gpu_ms; Direct3D 11 and desktop OpenGL). frame_ms is the longer of
   the CPU's and the card's work and waits for the screen too, so this is the number to watch when comparing effects. On by itself while the
   FPS overlay shows (it has a line for it).

```c
ARC_API void arc_set_gpu_timing(bool on);
```

0.11.3 drawing quality, for slow phones and small laptops. Level 0 draws all the game asked for. From level 1 the screen's 3D is drawn with fewer
   pixels and scaled up (0.85, 0.7, 0.6, 0.5 of the width and height); text, UI and 2D stay sharp. Level 1 works ssao out at half
   size (0.11.5), 2 leaves it out and soft shadow
   edges, 3 halves the sun's shadow map and haze's steps, 4 takes haze down to 8 steps. The game's own settings are not touched, and ticks, replays
   and online matches never see the level, so players may have different ones.
     arc_set_quality(level)            stays there
     arc_set_quality_auto(fps, lowest) finds the level that keeps `fps` frames a second (0 = 60), no further than `lowest` (0 = all the way): down
                                       within seconds when frames come late, up again now and then to see whether it holds; and back to where it was
                                       when fewer pixels do not help (the game's own work is slow, not the graphics card)
   Automatic on Android unless the game says otherwise; elsewhere 0. For an options menu: Auto, 0, 2, 4. A game without 3D is left alone, and one that
   has 2D behind its 3D and no post effects keeps all its pixels. The software renderer has no fewer pixels. --quality N|auto, command `quality`,
   frame.quality; the FPS overlay shows it.

```c
#define ARC_QUALITY_LEVELS 5
ARC_API void arc_set_quality(int level);
ARC_API void arc_set_quality_auto(float fps, int lowest);
ARC_API int arc_quality(void);    // the level now
ARC_API bool arc_quality_is_auto(void);
```

The engine's FPS overlay (top left): frame rate, frame-time percentiles and the worst frame of the last 10 s,
   frame/CPU/tick times, draw calls, triangles and a frame-time graph (green 60+, amber 30+, red below; it rescales
   so spikes fit, with a line at the 99th percentile). Also --fps, the `fps` command, or F3 with --dev /
   arc_app.dev_keys.

```c
ARC_API void arc_show_fps(bool on);
ARC_API bool arc_fps_shown(void);
```

Frame times (ms between rendered frames) over the last 10 seconds (600 frames). p99 is the time 1 frame in 100
   is slower than; low1_fps = 1000 / p99 ("1% low"). samples = 0 until a frame has been rendered.

```c
typedef struct { float avg, p50, p95, p99, max, max_1s, low1_fps; int samples; } arc_frame_times;
ARC_API arc_frame_times arc_get_frame_times(void);
```

Frame budget (0.7.1): where the time of a frame goes, against a target frame time. The FPS overlay shows it as bars
   (a part over the whole budget is red; when the frame is over, its biggest part is amber), `stats` prints it and
   `dump` has it as "budget". Parts: tick (game logic, all ticks of the frame), draw (draw(): building the draw queue,
   with the UI), sort (ARC batching the queue), submit (the renderer: on GPUs handing the frame over, in the soft
   renderer all the drawing), present (swap / vsync wait: where the GPU's time shows up), audio (ARC's audio work per
   tick and the mixer), other (the rest of the frame). zones: the game's own ARC_PROF zones (they are inside tick or
   draw), largest first. Values are smoothed over about half a second. Display only: nothing here changes the game.

```c
typedef struct { float budget_ms; float frame_ms; float tick_ms, draw_ms, sort_ms, submit_ms, present_ms, audio_ms, other_ms; int zone_count; const char *zone_name[8]; float zone_ms[8]; bool over; } arc_frame_budget;
ARC_API arc_frame_budget arc_get_frame_budget(void);
ARC_API void arc_set_frame_budget(float ms);    // e.g. 8.33 for 120 Hz; 0 = the default
```

# Scenes: things placed by hand, and the editor that places them (0.10.89)

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Scenes: things placed by hand, and the editor that places them (0.10.89)** · [quick reference](../QUICK.md) · [full API](../API.md)


A scene is a list of things: models, plants, lights, simple shapes, herds of animals, and your game's own kinds (a spawn, a door, a pick-up). It lives in a
   small text file. Load it, draw it, and press F2 in the running game (dev keys on, `--dev`, or .any_build) to put things where you want them:

       scene = arc_scene_load("assets/village.arcscene");  if (!scene) scene = arc_scene_new();                                  // init
       arc_scene_edit(&(arc_scene_edit_desc){ .scene = scene, .path = "assets/village.arcscene", .terrain = land,
                                              .kinds = kinds, .kind_count = 2, .changed = rebuild });
       arc_scene_solids(scene, world);                                     // its bodies in the physics, if you use it
       for (int i = -1; (i = arc_scene_next(scene, "spawn", i + 1)) >= 0; ) add_player(arc_scene_at(scene, i)->pos);
       arc_scene_draw(scene);                                              // draw(), among the rest

   The file (each kind has fields of its own; anything you add is kept):
       arcscene 1
       hour = 9.5                                                              a setting: arc_scene_get(scene, "hour", "12")
       model "gate" at=12,0,-3.5 turn=90 file=assets/meshes/gate.arcm          solid=auto|no|box|mesh
       plant at=3,0.2,8 size=1.2 type=birch seed=4                             grass flowers reeds fern bush broadleaf birch conifer palm deadwood
       light at=0,2.4,0 color=ffd090 range=9 power=2                           angle=60: a spot that shines down unless turned; shadow=1
       shape at=5,0,5 size=4,0.5,4 type=box tint=808890                        box ball cylinder cone, one metre each before size
       animals at=40,0,60 type=sheep count=12 range=30                         alive with arc_fauna_create(.scene = scene); else arc_scene_draw shows them standing
       spawn at=0,0,0 team=1                                                   your own: ARC does not draw it, only the editor marks it
   Lines that start with # are comments (Save in the editor writes the file afresh, without them).
   at: metres. turn: degrees round the vertical, or pitch,yaw,roll. size: a factor, or x,y,z.

   A scene is a loaded level, not the state of the game: what moves or is taken away in play belongs in your own structs, copied from it at the start.
   Indices run 0 .. count - 1 and move down when one is removed; an item's id stays.

```c
typedef struct arc_scene arc_scene;
typedef struct { int id; char kind[24], name[32]; arc_v3 pos, turn, size; uint32_t tint; } arc_scene_item;
ARC_API arc_scene *arc_scene_new(void);
ARC_API arc_scene *arc_scene_load(const char *path);    // NULL on failure: arc_scene_error() has file:line and why
ARC_API arc_scene *arc_scene_parse(const char *text, size_t len, const char *name);
ARC_API const char *arc_scene_error(void);
ARC_API bool arc_scene_save(arc_scene *s, const char *path);    // NULL = where it came from
ARC_API bool arc_scene_reload(arc_scene *s);    // its file again, in place; one with mistakes changes nothing
ARC_API bool arc_scene_reloaded(arc_scene *s);    // true once after a reload (--hot: whenever the file changes): build what you build from it again
ARC_API char *arc_scene_text(const arc_scene *s, size_t *len);    // the file's text (free() it)
ARC_API const char *arc_scene_path(const arc_scene *s);
ARC_API void arc_scene_free(arc_scene *s);    // with the models it loaded
ARC_API int arc_scene_count(const arc_scene *s);
ARC_API const arc_scene_item *arc_scene_at(const arc_scene *s, int i);    // NULL out of range
ARC_API int arc_scene_next(const arc_scene *s, const char *kind, int from);    // the first of that kind at `from` or after, -1
ARC_API int arc_scene_find(const arc_scene *s, const char *name);    // by name, -1
ARC_API int arc_scene_add(arc_scene *s, const char *kind, arc_v3 pos);    // its index; -1: not a word
ARC_API bool arc_scene_set_item(arc_scene *s, int i, const arc_scene_item *it);    // name, pos, turn, size, tint (rounded as the file holds them: millimetres)
ARC_API void arc_scene_remove(arc_scene *s, int i);
ARC_API const char *arc_scene_field(const arc_scene *s, int i, const char *key, const char *def);
ARC_API float arc_scene_field_num(const arc_scene *s, int i, const char *key, float def);
ARC_API void arc_scene_set_field(arc_scene *s, int i, const char *key, const char *value);    // NULL removes it
ARC_API int arc_scene_field_count(const arc_scene *s, int i);
ARC_API const char *arc_scene_field_key(const arc_scene *s, int i, int k);
ARC_API const char *arc_scene_get(const arc_scene *s, const char *key, const char *def);    // the scene's own settings
ARC_API float arc_scene_get_num(const arc_scene *s, const char *key, float def);
ARC_API void arc_scene_set(arc_scene *s, const char *key, const char *value);
ARC_API arc_m4 arc_scene_matrix(const arc_scene *s, int i);    // where its mesh stands
ARC_API arc_mesh arc_scene_mesh(const arc_scene *s, int i);    // {0}: it has none
ARC_API bool arc_scene_bounds(const arc_scene *s, int i, arc_v3 *lo, arc_v3 *hi);    // the box round it in the world
ARC_API int arc_scene_ray(const arc_scene *s, arc_v3 o, arc_v3 d, float max_t, arc_hit *h);    // the first thing with a mesh that a ray meets, -1. Straight down: a floor to stand on
ARC_API void arc_scene_draw(const arc_scene *s);    // models, plants, shapes, lights
ARC_API int arc_scene_solids(const arc_scene *s, arc_physics w);    // static bodies: boxes as boxes, models by their triangles, trees by their trunk; how many
ARC_API int arc_scene_herds(const arc_scene *s, arc_fauna_group *out, int max);    // the same as groups, to do it yourself
```

The editor. F2 stops the game and lets you fly through it (right mouse + WASD QE, wheel). Pick a thing on the left (or find it by name) and
   click where it goes, or drag its picture there; click one, in the view or in the list on the right, to move, turn or size it (W E R). Its values are on the
   right: drag a number sideways, or click and type (2*3+0.5 works). The bar along the bottom says what the keys do now. CTRL+Z, CTRL+S; F2 plays on.
   0.10.92: drag over the ground selects what is in the box; click again for what is behind; ALT+drag looks round it, ALT + an arrow pulls out a copy; L its own axes,
   G snapping, T lean with the slope; ESC or the right button stops a drag; plants have a brush ([ ] its size, SHIFT wipes). The game's draw() runs all the while with the editor's
   camera, so it must draw the scene with arc_scene_draw; its HUD is hidden. Agents: `scene add model 3 ground 5 file=... turn=90`, `scene save`, `scene` for the list.
   Left out of web-lean builds. Not for arc_app.immediate or online games. Edits are not in replays: record those with the finished scene.

```c
typedef struct { const char *kind; uint32_t rgb; const char *model; const arc_editor_field *fields; int field_count; } arc_scene_kind;
typedef struct { const char *name; float radius; arc_v3 (*where)(void *user); void (*put)(arc_v3 middle, void *user); } arc_scene_live;
typedef struct { arc_scene *scene; const char *path; const char *models; arc_terrain terrain; float (*ground)(float x, float z, void *user); const arc_scene_kind *kinds; int kind_count; const arc_editor_field *settings; int setting_count; void (*changed)(void *user); void *user; bool any_build; const arc_scene_live *live; int live_count; } arc_scene_edit_desc;
ARC_API void arc_scene_edit(const arc_scene_edit_desc *d);    // --editor opens it at the start. With an arc_editor in the same game: SHIFT+F2
ARC_API void arc_scene_edit_open(bool on);
ARC_API bool arc_scene_editing(void);    // open now
ARC_API bool arc_scene_edit_save(void);
ARC_API void arc_scene_edit_end(void);
```

---- Replay timeline (scrubber) ----
   A bar along the bottom of the screen over a running game or a replay (--replay FILE, e.g. a play session's input.rec):
   the current tick and the length, F8 bookmarks and arc_event markers (from events.jsonl beside the replay, and from
   this run), play / pause, one tick forward / back, speed 0.25x..8x, and click or drag to go to any tick.
   F9 shows it (with dev keys, or in any --replay run); --timeline opens it at the start. Keys while it is open: SPACE
   play / pause, LEFT / RIGHT (or , .) a tick back / forward, - = slower / faster, HOME / END the start / the end. In a live
   game those keys stay the game's while it plays: only when paused does the timeline take them; clicks on the bar never
   reach the game. A paused desktop game runs no ticks but keeps drawing. Headless runs ignore the pause (`step` steps).
   Going back needs the game's save_state / load_state: ARC keeps snapshots every 60 ticks (spaced out further on long
   runs) and re-simulates silently from the nearest one, so seeking is exact: the state at tick T is the same whether
   you seek there or play straight to it. Without the callbacks only forward seeking works (a game cannot be restarted
   inside one run: replay it again from the start). Going forward in a replay re-simulates silently, without drawing.
   In a live game the timeline's end is the newest tick played; going back and playing again replays the recorded input
   up to there and then hands control back to the player. While recording (--record, play sessions) going back is
   allowed this way and the recording stays exact (the past is only replayed, never re-recorded).
   Agent commands: timeline [on|off] | timeline seek T | timeline step [N] | timeline back [N] | timeline play | timeline pause |
   timeline speed X | timeline marks (prints `ARC mark tick=N kind=bookmark|event name=...`) | timeline info.
   Display only: nothing here changes what a tick computes.

```c
ARC_API void arc_timeline_show(bool on);
ARC_API bool arc_timeline_shown(void);
ARC_API bool arc_timeline_seek(uint64_t tick);    // false (and an "ARC error" line) if it can't get there
ARC_API void arc_timeline_set_paused(bool paused);
ARC_API bool arc_timeline_paused(void);
ARC_API void arc_timeline_set_speed(float x);    // clamped to 0.25..8
ARC_API uint64_t arc_timeline_length(void);    // the replay's length, or the newest tick of a live game
ARC_API int arc_timeline_mark_count(void);
ARC_API bool arc_timeline_mark(int i, uint64_t *tick, const char **name, bool *bookmark);
```

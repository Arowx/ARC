# Terrain (0.9.6): height grids, splatted ground, scattered props

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Terrain (0.9.6): height grids, splatted ground, scattered props** · [quick reference](../QUICK.md) · [full API](../API.md)


A terrain is a grid of heights drawn as chunks of triangles (lower detail further away, skirts hiding the seams),
   textured by up to 4 ground layers blended by a splat map (paint it, or fill it from height and slope rules).
   Heights, normals and ray hits follow the triangles as drawn. Scatter places copies of a mesh (grass, rocks, trees)
   over it by layer, height and slope, the same every run (a seed), and draws those near the camera.
     arc_texture lay[4] = { grass, dirt, rock, snow };   // same-size textures (loaded or made)
     G.ter = arc_terrain_create(&(arc_terrain_desc){ .heights = h, .samples_x = 257, .samples_z = 257,
                                .size_x = 200, .size_z = 200, .origin = { -100, 0, -100 },
                                .layers = { lay[0], lay[1], lay[2], lay[3] }, .layer_count = 4, .layer_scale = { 0.25f, 0.3f, 0.2f, 0.2f } });
     arc_terrain_splat_rules(G.ter, rules, 3);                    // rock on slopes, snow up high ...
     G.grass = arc_scatter_create(G.ter, &(arc_scatter_desc){ .mesh = tuft, .density = 2, .layer = 0, .seed = 1 });
     // draw():  arc_terrain_draw(G.ter, ARC_WHITE); arc_scatter_draw(G.grass);
   For physics and navmeshes hand over its triangles (arc_terrain_triangles). All handles are freed with _destroy.

```c
typedef struct { const float *heights; int samples_x, samples_z; float size_x, size_z; arc_v3 origin; int chunk; int splat_res; arc_texture layers[4]; int layer_count; float layer_scale[4]; float splat_sharpness; const arc_material *material; float lod_distance; arc_texture color_map; bool cliffs; } arc_terrain_desc;
ARC_API arc_terrain arc_terrain_create(const arc_terrain_desc *d);    // {0} on bad input (logged)
ARC_API void arc_terrain_destroy(arc_terrain t);
ARC_API void arc_cam_rig_set_terrain(arc_terrain t);    // 0.10.36: ARC_RIG_RTS targets stand on this terrain ({0} = none)
ARC_API void arc_terrain_draw(arc_terrain t, uint32_t tint);    // from draw(); chunks cast and take shadows
```

0.9.7: chunks out of view are skipped. With sun shadows on, chunks whose shadow can reach the view still draw; with a
   reflection plane on, all do (the mirror sees elsewhere). Chunks out of view cast no point/spot light shadows.

```c
ARC_API int arc_terrain_drawn(arc_terrain t);    // chunks the last arc_terrain_draw drew
ARC_API int arc_terrain_chunk_count(arc_terrain t);
ARC_API void arc_terrain_set_culling(arc_terrain t, bool on);    // on by default; off draws every chunk
```

Ground markers (0.9.9): tile highlights, rings under units, drop zones, intent arrows, in one call each. They lie on
   the ground (a flat y, an arc_terrain, or your height function; big shapes are split so they follow bumps), unlit and
   see-through, pulled a hair toward the camera so they never z-fight it, and batched (consecutive markers in a pass
   are one draw). edge_width is in screen pixels, so outlines stay crisp at any zoom; pulse breathes the fill; dash
   breaks the edge; on_top also shows a faint copy where units or walls cover the marker; label is text centred above
   (2D, so frame.texts has it). Every marker is listed in the frame command's frame.markers (shape as a name such as
   "ring", pos, size, rgb, label; target when drawn into a render target).
   Draw them in draw() (or tick() in immediate mode), like meshes. Zero is the default for every field:
     arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = u.x, .z = u.z, .size = 1.1f, .inner = 0.82f,
                                     .fill_rgb = 0x38D8F0, .fill_alpha = 0.7f, .edge_rgb = 0xFFFFFF, .edge_width = 1.5f,
                                     .terrain = G.ground, .on_top = true });

```c
enum { ARC_MARK_TILE = 0, ARC_MARK_RING = 1, ARC_MARK_DISC = 2, ARC_MARK_ARROW = 3, ARC_MARK_CHEVRON = 4, ARC_MARK_DIAMOND = 5 };
typedef struct { int shape; float x, z; float size; float yaw; float x2, z2; float inner; float head; uint32_t fill_rgb; float fill_alpha; uint32_t edge_rgb; float edge_width; float edge_alpha; float pulse, pulse_amount; float dash; bool on_top; float y; arc_terrain terrain; float (*height)(void *ud, float x, float z); void *height_ud; float lift; const char *label; uint32_t label_rgb; float label_height, label_scale; } arc_marker;
ARC_API void arc_draw_marker(const arc_marker *m);
ARC_API arc_texture arc_water_shore_bake_terrain(arc_terrain t, float level, int res, float reach, arc_texture reuse);    // 0.10.41 (see arc_water)
ARC_API float arc_terrain_height(arc_terrain t, float x, float z);    // on the drawn triangles; outside, the nearest edge
ARC_API arc_v3 arc_terrain_normal(arc_terrain t, float x, float z);    // smooth (as lit), unit length
ARC_API bool arc_terrain_inside(arc_terrain t, float x, float z);
```

the first hit along dir (any length) within max_dist: *dist and *point set (either may be NULL)

```c
ARC_API bool arc_terrain_raycast(arc_terrain t, arc_v3 origin, arc_v3 dir, float max_dist, float *dist, arc_v3 *point);
```

editing: raise (amount < 0: lower) with a smooth falloff to `radius`; flatten toward a height by strength 0..1;
   replace them all. The chunks follow at once; scatter keeps its places until arc_scatter_rebuild.

```c
ARC_API void arc_terrain_sculpt(arc_terrain t, float x, float z, float radius, float amount);
ARC_API void arc_terrain_flatten(arc_terrain t, float x, float z, float radius, float height, float strength);
ARC_API void arc_terrain_set_heights(arc_terrain t, const float *heights);    // samples_x * samples_z
```

0.10.79 a road or path along points (y not used): a smooth curve through them, levelled across, with gentle slopes along, and painted with a layer
   (-1 = none). Before scatters and floras are made, or rebuild them; keep plants off with the layer: they grow on theirs only.

```c
ARC_API void arc_terrain_road(arc_terrain t, const arc_v3 *points, int n, float width, int layer);
```

the splat map: paint a layer in (strength 0..1, smooth falloff; the other layers make room), fill from rules, or
   ask a layer's weight 0..1 at a point (footstep sounds, what grows where)

```c
ARC_API void arc_terrain_paint(arc_terrain t, float x, float z, float radius, int layer, float strength);
typedef struct { int layer; float height_min, height_max; float slope_min, slope_max; float blend; float amount; } arc_splat_rule;
ARC_API void arc_terrain_splat_rules(arc_terrain t, const arc_splat_rule *rules, int n);    // whole map from layer 0; later rules over earlier
ARC_API float arc_terrain_layer_weight(arc_terrain t, float x, float z, int layer);
```

full-detail triangles in world space, 3 points each: fills up to `max` points and returns how many there are (out
   NULL: just the count). For arc_physics_add_triangles and arc_navmesh_add_triangles.

```c
ARC_API int arc_terrain_triangles(arc_terrain t, arc_v3 *out, int max);
ARC_API arc_texture arc_terrain_splat_map(arc_terrain t);    // RGBA = layer weights (for a minimap)
```

0.10.13 (Grand Token Acquisition): ten kinds of ground from four layers. Bake the map's look into a colour map and let
   the layers add texture on top; write a whole splat map at once (both the texture and the copy arc_terrain_layer_weight,
   _paint and scatter read; arc_texture_update on arc_terrain_splat_map changes only the picture).

```c
ARC_API void arc_terrain_set_color_map(arc_terrain t, arc_texture tex);    // copied now: call again after changing tex; {0} = none
ARC_API void arc_terrain_set_splat(arc_terrain t, const uint8_t *rgba);    // splat_res * splat_res RGBA weights, rows along +x from origin
ARC_API int arc_terrain_splat_res(arc_terrain t);    // the splat map's side in pixels
typedef struct { uint32_t id; } arc_scatter;
typedef struct { arc_mesh mesh; float density; int layer; float min_weight; float height_min, height_max; float slope_max; float scale_min, scale_max; float align; float sink; bool fixed_yaw; uint32_t tint, tint2; float draw_distance; uint32_t seed; float clump; float clump_size; uint32_t clump_seed; arc_v3 keep_off[16]; int keep_off_count; } arc_scatter_desc;
ARC_API arc_scatter arc_scatter_create(arc_terrain t, const arc_scatter_desc *d);
ARC_API void arc_scatter_destroy(arc_scatter s);
ARC_API void arc_scatter_rebuild(arc_scatter s);    // after sculpting or painting: places from the same seed
ARC_API void arc_scatter_draw(arc_scatter s);    // from draw(): copies in view within draw_distance
ARC_API int arc_scatter_count(arc_scatter s);    // copies placed (drawn or not)
ARC_API arc_m4 arc_scatter_matrix(arc_scatter s, int i);    // copy i's model matrix (0 .. count - 1): obstacles, picking
ARC_API int arc_scatter_drawn(arc_scatter s);    // copies the last arc_scatter_draw drew
```

0.10.79 landscapes made by ARC: ground shaped by running water (rivers cut the valleys and leave the ridges), and coloured by height and slope with
   four textures made to match. The same seed gives the same land on every machine: safe for online games.
       ter = arc_land_create(&(arc_land_desc){ .kind = ARC_LAND_VALLEY, .seed = 7, .size = 400 });                                  // init
       wood = arc_flora_create(ter, &(arc_flora_desc){ .kind = ARC_FLORA_WOODLAND, .water = true });                              // it grows on layer 0
       arc_terrain_draw(ter, ARC_WHITE); arc_flora_draw(wood); then arc_draw_water with .level = 0                                // draw
   It lies round (0, 0), and y = 0 is the water: sea, lake or river beds are below it, all other ground above. Layers: 0 the open ground (grass, sand ..),
   1 earth and shores, 2 rock, 3 snow or what lies high. It is an arc_terrain like any other: sculpt it, add roads, free it with arc_terrain_destroy.

```c
typedef enum { ARC_LAND_HILLS, ARC_LAND_MOUNTAINS, ARC_LAND_VALLEY, ARC_LAND_BASIN, ARC_LAND_ISLAND, ARC_LAND_CANYON, ARC_LAND_DUNES, ARC_LAND_COUNT } arc_land_kind;
typedef enum { ARC_LOOK_AUTO, ARC_LOOK_GREEN, ARC_LOOK_ALPINE, ARC_LOOK_TROPICAL, ARC_LOOK_DESERT, ARC_LOOK_SNOW, ARC_LOOK_VOLCANIC, ARC_LOOK_COUNT } arc_land_look;
typedef struct { arc_land_kind kind; uint32_t seed; int samples; float size; float height; float worn; float rough; arc_land_look look; arc_v3 flat[16]; int flat_count; } arc_land_desc;
ARC_API arc_terrain arc_land_create(const arc_land_desc *d);
```

Only the heights (samples * samples, as arc_terrain_desc wants them); flow (may be NULL): the square metres of land whose rain runs through each
   place, large along streams. Returns the samples a side. With out = NULL only that.

```c
ARC_API int arc_land_heights(const arc_land_desc *d, float *out, float *flow);
```

The four textures of a look (free them with arc_texture_destroy after giving them to a terrain), and painting any terrain that has them by height and
   slope: your own heights, or after sculpting. water: y of the water (shores); snow: 0..1 how far up snow starts (0 = the look's own, -1 = none)

```c
ARC_API void arc_land_textures(arc_land_look look, uint32_t seed, arc_texture out[4]);
ARC_API void arc_land_paint(arc_terrain t, arc_land_look look, uint32_t seed, float water, float snow);
```

0.10.82 rivers and streams that follow the land: where its rain gathers, down to the water (water_y) or over the edge of a land without any. Each cuts its bed
   into the terrain, so make them before plants and shore fields; steep places run fast and white. Water that never stands still: the pattern moves with the flow.
       rivers = arc_river_create(ter, &(arc_river_desc){ .streams = 4 });      // init, after arc_land_create and roads, before arc_flora_create
       arc_river_draw(rivers);                                                 // draw, after the terrain
   Things float down them with arc_physics_float; arc_river_at tells a game where a swimmer is carried.

```c
typedef struct { int streams; float width; float depth; float water_y; float min_length; int layer; uint32_t shallow_rgb, deep_rgb; } arc_river_desc;
typedef struct { uint32_t id; } arc_river;
ARC_API arc_river arc_river_create(arc_terrain t, const arc_river_desc *d);
ARC_API void arc_river_destroy(arc_river r);    // the beds stay
ARC_API void arc_river_draw(arc_river r);
ARC_API bool arc_river_at(arc_river r, float x, float z, arc_water_spot *out);    // false: no river there
ARC_API int arc_river_streams(arc_river r);
ARC_API int arc_river_points(arc_river r, int stream, arc_v3 *out, float *width, int max);    // its middle from the spring down, about a grid cell apart: for bridges, mills, fish. Returns how many there are
```

Everything dynamic in w that is in the water floats, bobs, tips and drifts, by its mass and size (lighter than 1000 kg a cubic metre floats; default bodies weigh exactly
   that: give a wooden crate half). water or rivers may be left out (NULL, {0}). Every tick, just before arc_physics_step. Deterministic, like the rest of the physics.

```c
ARC_API void arc_physics_float(arc_physics w, const arc_water *water, arc_river rivers);
```

0.10.94 what a boat leaves on the water: foam along the two waves its bow throws out, churned water behind the stern that thins out into lace, riding the sea's own
   waves; and spray off the bow, more when it meets a wave. All made by ARC, for any arc_water (still or with swell).
       wake = arc_wake_create(&(arc_wake_desc){ .length = 5.6f, .width = 1.8f });               // init, one for each boat
       arc_wake_tick(wake, &sea, boat.pos, boat.yaw, boat.speed);                                // tick, always: a boat that lies still leaves none
       arc_draw_water(&sea); arc_wake_draw(wake, &sea, alpha); arc_draw_particles();             // draw
   Looks only: not in saved states. A boat that is somewhere else at once (a new game) starts a new wake; the old one fades where it is.

```c
typedef struct { float length, width; float seconds; float spray; } arc_wake_desc;
typedef struct { uint32_t id; } arc_wake;
ARC_API arc_wake arc_wake_create(const arc_wake_desc *d);    // at most 16
ARC_API void arc_wake_destroy(arc_wake w);
ARC_API void arc_wake_tick(arc_wake w, const arc_water *water, arc_v3 at, float yaw, float speed);    // at: its middle; yaw as arc_m4_trs_y; speed: metres a second along its nose, below 0 backwards
ARC_API void arc_wake_draw(arc_wake w, const arc_water *water, float alpha);
ARC_API void arc_wake_clear(arc_wake w);
ARC_API int arc_wake_points(arc_wake w);    // how much of a trail there is (0: none), for tests
```

drops and mist thrown up from `at`: 0.1 a foot in the shallows, 1 somebody jumps in, 3 a boulder. In tick; arc_draw_particles shows them

```c
ARC_API void arc_water_splash(arc_v3 at, float size);
```

0.10.78 plants made by ARC: no files needed. Each is one mesh with its picture, two simpler versions for further away (arc_mesh_set_lod)
   and its movement in the wind (arc_set_wind). Different seeds give different trees of a kind: three or four are enough for a wood.
       arc_mesh oak = arc_plant_make(&(arc_plant_desc){ .kind = ARC_PLANT_BROADLEAF, .seed = 3 });      // init
       arc_draw_mesh(oak, arc_m4_trs_y(pos, yaw, arc_v3_make(1, 1, 1)), 0xFFFFFF);                     // draw; it stands on pos
   Or use it as any mesh in arc_scatter, with instanced drawing or a level.

```c
typedef enum { ARC_PLANT_GRASS, ARC_PLANT_FLOWERS, ARC_PLANT_REEDS, ARC_PLANT_FERN, ARC_PLANT_BUSH, ARC_PLANT_BROADLEAF, ARC_PLANT_BIRCH, ARC_PLANT_CONIFER, ARC_PLANT_PALM, ARC_PLANT_DEADWOOD, ARC_PLANT_COUNT } arc_plant_kind;
typedef struct { arc_plant_kind kind; uint32_t seed; float height; float fullness; uint32_t leaf, leaf2, bark, flower; } arc_plant_desc;
ARC_API arc_mesh arc_plant_make(const arc_plant_desc *d);
ARC_API void arc_plant_destroy(arc_mesh m);    // with its simpler versions (arc_mesh_destroy leaves those)
```

0.10.78 a whole landscape's plants in one call: trees in groups with clearings, bushes and ferns between them, grass and flowers, reeds along water.
       arc_flora wood = arc_flora_create(ter, &(arc_flora_desc){ .kind = ARC_FLORA_WOODLAND, .seed = 1, .water = true, .water_y = 0.6f });   // init
       arc_flora_draw(wood);                                                                                  // draw(), with the terrain
   Trees and how thick their trunks are, to walk into or hide behind: for (i < arc_flora_tree_count(wood)) arc_flora_tree(wood, i).

```c
typedef enum { ARC_FLORA_MEADOW, ARC_FLORA_WOODLAND, ARC_FLORA_PINEWOOD, ARC_FLORA_TROPICAL, ARC_FLORA_DRY, ARC_FLORA_COUNT } arc_flora_kind;
typedef struct { arc_flora_kind kind; uint32_t seed; int layer; float trees, bushes, grass; float distance; bool water; float water_y; float height_max; arc_v3 keep_off[16]; int keep_off_count; } arc_flora_desc;
typedef struct { uint32_t id; } arc_flora;
typedef struct { arc_v3 pos; float radius, height; } arc_flora_trunk;
ARC_API arc_flora arc_flora_create(arc_terrain t, const arc_flora_desc *d);
ARC_API void arc_flora_destroy(arc_flora f);
ARC_API void arc_flora_rebuild(arc_flora f);    // after the terrain changed
ARC_API void arc_flora_draw(arc_flora f);
ARC_API int arc_flora_tree_count(arc_flora f);
ARC_API arc_flora_trunk arc_flora_tree(arc_flora f, int i);
ARC_API int arc_flora_count(arc_flora f);    // all its plants (drawn or not)
```

0.10.83 animals, made and moved by ARC: no files needed. Herds graze, wander and run from what scares them, flocks take off and land again, ducks swim, shoals dart.
   They keep to ground they can stand on (not in water, rivers or on cliffs), go round trees, and follow each other.
       animals = arc_fauna_create(&(arc_fauna_desc){ .terrain = ter, .flora = wood, .rivers = rivers, .suits = ARC_FLORA_WOODLAND, .water = true });    // init: what lives in such country
       arc_fauna_scare(animals, player, 0);  arc_fauna_tick(animals, &sea);                                                                            // tick
       arc_fauna_draw(animals, alpha);                                                                                                                  // draw, before arc_draw_water
   Or your own: .group = { { ARC_ANIMAL_SHEEP, 20, { 40, 0, 10 } }, { ARC_ANIMAL_GULL } }, .group_count = 2. Shoot one: arc_fauna_ray, then arc_fauna_remove. Same seed, same calls:
   the same animals in the same places on every machine.

```c
typedef enum { ARC_ANIMAL_DEER, ARC_ANIMAL_SHEEP, ARC_ANIMAL_COW, ARC_ANIMAL_HORSE, ARC_ANIMAL_WOLF, ARC_ANIMAL_RABBIT, ARC_ANIMAL_GULL, ARC_ANIMAL_CROW, ARC_ANIMAL_DUCK, ARC_ANIMAL_FISH, ARC_ANIMAL_COUNT } arc_animal_kind;
typedef struct { arc_animal_kind kind; int count; arc_v3 home; float range; } arc_fauna_group;
typedef struct { arc_terrain terrain; arc_flora flora; arc_river rivers; bool water; float water_y; uint32_t seed; arc_flora_kind suits; float amount; float distance; arc_fauna_group group[16]; int group_count; const struct arc_scene *scene; } arc_fauna_desc;
typedef struct { uint32_t id; } arc_fauna;
typedef struct { arc_animal_kind kind; int group; arc_v3 pos, vel; float yaw, radius, height; bool scared, flying; arc_mesh mesh; uint32_t look; int coat; } arc_animal;    // pos: its feet. Draw it yourself: arc_draw_animal(a.kind, a.coat, matrix, a.look)
ARC_API arc_fauna arc_fauna_create(const arc_fauna_desc *d);
ARC_API void arc_fauna_destroy(arc_fauna f);
ARC_API bool arc_fauna_stale(arc_fauna f);    // 0.10.91: its scene's animals are no longer those it was made with (someone edited them): make it again. For arc_scene_edit_desc.changed
ARC_API void arc_fauna_tick(arc_fauna f, const arc_water *water);    // water: ducks ride its waves; NULL = still water at water_y
ARC_API void arc_fauna_scare(arc_fauna f, arc_v3 at, float radius); /* those within radius run or fly from `at`, and take their neighbours along. 0 = as near as each kind lets
someone come (a deer 20 m, a sheep 9): call it every tick with the player's place; a shot: 60.
0.10.85 negative: so many times that: -0.4 creeping, -1.4 running */ ARC_API void arc_fauna_draw(arc_fauna f, float alpha);
ARC_API int arc_fauna_count(arc_fauna f);    // with the removed ones: numbers stay the same
ARC_API bool arc_fauna_animal(arc_fauna f, int i, arc_animal *out);    // false: removed, or no such number
ARC_API void arc_fauna_remove(arc_fauna f, int i);    // shot, caught, eaten
ARC_API int arc_fauna_ray(arc_fauna f, arc_v3 from, arc_v3 dir, float max_t, float *t);    // the first one a shot or a look meets; -1 none. Trees and hills do not stop it: compare t
ARC_API size_t arc_fauna_save(arc_fauna f, void *buf, size_t cap);    // returns the size needed; writes when cap is enough. For rewind, rollback and saved games
ARC_API bool arc_fauna_load(arc_fauna f, const void *buf, size_t size);    // into one made from the same description
```

One animal's mesh, for your own rules: standing on y = 0, facing +z. look: 0 to 2, different coats (a stag is deer 0). It moves by its tint: step 0..1 round a stride or a wing beat,
   move 0..1 (0 stands or glides, 0.5 walks, 1 runs or beats hard), pose 0..1 (head down to graze; a bird's wings folded). Keep it upright (birds may bank).
       arc_draw_mesh(cow, arc_m4_trs_y(pos, yaw, arc_v3_make(1, 1, 1)), arc_animal_pose(walked / 1.3f, 0.5f, 0));

```c
ARC_API arc_mesh arc_animal_make(arc_animal_kind kind, uint32_t look);
ARC_API uint32_t arc_animal_pose(float step, float move, float pose);
```

0.10.84 your own animal models instead of ARC's simple ones: any mesh with one texture, no skeleton needed. ARC works out from its shape which part is leg, neck, head, tail or wing, and
   walks, grazes, gallops, flies and swims it. tools/animal_import.py turns a .glb (from Ludo, say) into the two files a look needs: NAME.arcm and a light NAME_far.arcm.
       arc_animal_models("assets/animals");      // init, before arc_fauna_create: deer.arcm, sheep.arcm ... and other looks as deer_1.arcm, deer_2.arcm; what is missing stays ARC's own
   Returns how many it took. Looks without a file of their own are the first one in another coat. samples/animals/assets/animals has all ten, ready to copy.
   arc_animal_model does it for one mesh of yours: standing on y = 0, facing +z, as big as it is to be ({0} goes back to ARC's own; you still own the meshes). False: it could not tell its legs.

```c
ARC_API int arc_animal_models(const char *folder);
ARC_API bool arc_animal_model(arc_animal_kind kind, int look, arc_mesh m, arc_mesh far_);
ARC_API void arc_draw_animal(arc_animal_kind kind, int look, arc_m4 model, uint32_t pose);    // one of them (pose: arc_animal_pose), with its coat and far version
```

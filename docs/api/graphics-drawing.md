# Drawing meshes and mesh styles

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Graphics** · [quick reference](../QUICK.md) · [full API](../API.md)


Draw a mesh. tint multiplies vertex colours (0xFFFFFF = unchanged). emissive 0..1 adds glow.
0.9.0 names, shown by the `frame` agent command: a loaded mesh or texture is named after its file (no folder, no
   extension), primitives after their kind ("cube", "sphere", ...); set your own for things made in code.

```c
ARC_API void arc_mesh_set_name(arc_mesh m, const char *name);    // up to 31 characters
ARC_API const char *arc_mesh_name(arc_mesh m);    // "" if none
ARC_API void arc_texture_set_name(arc_texture t, const char *name);
ARC_API const char *arc_texture_name(arc_texture t);
ARC_API void arc_draw_mesh(arc_mesh m, arc_m4 model, uint32_t tint);
```

0.10.29 many copies of one mesh, solid: the same picture as n arc_draw_mesh(m, models[i], tints[i]) calls (tints
   NULL = white), with the checks done once and the instances written in one loop, so a frame can feed far more of
   them. Several calls a frame are fine; `frame` lists the mesh once with its count, as for single draws. Past
   arc_app.max_instances the rest are dropped (stats.dropped). Every matrix is still sent to the GPU each frame.

```c
ARC_API void arc_draw_mesh_instances(arc_mesh m, const arc_m4 *models, const uint32_t *tints, int n);
```

0.10.30 GPU-resident instances: matrices and tints uploaded once, drawn every frame with no work per copy on the
   CPU, for big sets that rarely change (scenery, asteroid fields, benchmarks). A buffer holds n copies (tints NULL
   = white) and is not tied to a mesh: draw any mesh with it. Solid, lit, shadowed, fogged and post-processed as
   arc_draw_mesh copies are; no culling or sorting per copy (the GPU still clips what is off screen), and LODs,
   draw cells and mesh styles do not apply. 160 bytes of GPU memory a copy (1M = 160 MB); the software renderer
   keeps them in CPU memory. Up to 1024 buffers. id 0 = failed (out of GPU memory, or n < 1).

```c
typedef struct { uint32_t id; } arc_instances;
ARC_API arc_instances arc_instances_create(const arc_m4 *models, const uint32_t *tints, int n);
```

replace copies first .. first + n - 1 (it never grows: past the end is cut off)

```c
ARC_API void arc_instances_update(arc_instances b, int first, const arc_m4 *models, const uint32_t *tints, int n);
ARC_API void arc_instances_destroy(arc_instances b);
ARC_API int arc_instances_count(arc_instances b);    // the copies it holds (0 for a bad id)
```

draw copies first .. first + count - 1 (clipped to the buffer) of mesh m; tint multiplies each copy's tint
   (0xFFFFFF or 0 = as stored). stats.instances counts them; `frame` lists the mesh with the count (and
   "resident": the part drawn this way), without per-copy boxes. Mirrored copies (negative scale) are fine.

```c
ARC_API void arc_draw_instances(arc_mesh m, arc_instances b, int first, int count, uint32_t tint);
ARC_API void arc_draw_mesh_ex(arc_mesh m, arc_m4 model, uint32_t tint, float emissive);
```

Recolour a mesh while keeping its light/dark detail (team colours, ownership, damage):
   colour = lerp(vertex colour, tint * (0.35 + luminance), mix); then lit; whiten 0..1 lifts the result
   toward white (hit flashes, glow). Unlike arc_draw_mesh, tint does not multiply here.
   Mirrored model matrices (negative determinant) are fine with every arc_draw_mesh* call.

```c
ARC_API void arc_draw_mesh_tinted(arc_mesh m, arc_m4 model, uint32_t tint, float mix, float emissive, float whiten);
```

See-through and glowing meshes: drawn after everything solid, sorted back to front, without writing depth.
   alpha 0..1 (1 = solid look, still sorted); additive adds light (sparks, magic, spore clouds). The vertex
   colours' alpha and the texture's alpha multiply in, so a mesh can fade out at its edges (soft shadows, pools).

```c
ARC_API void arc_draw_mesh_alpha(arc_mesh m, arc_m4 model, uint32_t tint, float alpha);
ARC_API void arc_draw_mesh_additive(arc_mesh m, arc_m4 model, uint32_t tint, float intensity);
```

Every option in one call (the functions above are shortcuts). Zero means "default" for every field.
0.10.1 paint patterns drawn by the shader (MechBattleArc's request), from the mesh's bind-pose (model space)
   position, so they stay put on skinned meshes as they move; every renderer, static and skinned meshes. The pattern's
   colour is applied as paint is: rgb x (0.35 + luminance), so shading and wear survive.
   - STRIPES: bands across the model's front (x, y) plane at `angle` (0 = vertical bands); `cross` adds a second set at
     90 degrees (crosshatch).
   - CHECKER, DOTS: on each face's own plane (the axis its normal points along most), so squares stay square and dots
     round; `angle` turns them on the face.
   - SPLIT: one side of a line through the model's front plane at `angle` (0: x > offset).
   - NOISE: value-noise blobs (camo), `seed` picks the pattern.
   scale: one repeat in model units (0 = 0.25); width: the share in the pattern's colour (0 = 0.5); offset: moves it
   (in repeats; SPLIT: in model units). part_mask (ARC_PART_* bits, 0 = all): only these parts of a skinned mesh, from
   each vertex's strongest joint (names: Head, Spine*, *Arm* / *Hand* / *Shoulder* / *Clavicle*, *Leg* / *Foot* /
UpLeg*, others torso; arc_paint_parts_rule adds the game's own); a static mesh counts as torso. With arc_mesh_style.armour_mask the pattern goes only where paint_mask's red is (trim and
   joints keep tint2 / tint3). Draws with the same pattern still batch together.

```c
enum { ARC_PAINT_NONE = 0, ARC_PAINT_STRIPES, ARC_PAINT_CHECKER, ARC_PAINT_DOTS, ARC_PAINT_SPLIT, ARC_PAINT_NOISE };
enum { ARC_PART_HEAD = 1, ARC_PART_TORSO = 2, ARC_PART_ARMS = 4, ARC_PART_LEGS = 8, ARC_PART_ALL = 15 };
typedef struct { int kind; uint32_t rgb; float scale, width, angle, offset; bool cross; uint32_t seed; uint8_t part_mask; } arc_paint_pattern;
```

0.10.6: joints whose name matches `pattern` (case ignored; '*' any run, '?' one character, e.g. "*Pauldron*") belong
   to `part` (an ARC_PART_* bit; 0 removes the rule). Tried before the built-in names, the latest rule first; up to 32.
   pattern NULL or "" removes them all.

```c
ARC_API void arc_paint_parts_rule(const char *pattern, int part);
typedef struct { uint32_t tint; float recolour; float emissive; float whiten; float transparency; bool additive; arc_anim anim; const arc_pose *pose; float dissolve; uint32_t dissolve_rgb; float dissolve_glow; float dissolve_width; float hologram; float scroll_u, scroll_v; float outline; uint32_t outline_rgb; int depth; float depth_pull; int layer; int order; float xray; uint32_t xray_rgb; float uv_rotate, uv_scale; arc_v2 uv_offset; bool uv_mirror; arc_texture paint_mask; uint32_t tint2; uint32_t tint3; int tex_layer; float darken; float charred; bool no_world_mask; arc_paint_pattern pattern; bool armour_mask; arc_texture emissive_mask; uint32_t glow_rgb[3]; float glow[3]; arc_shader shader; float shader_args[4]; } arc_mesh_style;
```

0.10.15 a mesh's own glow mask, used when a draw's arc_mesh_style.emissive_mask is {0} (a style's mask replaces it).
   arc_import.py --glow-mask IMG stores one in the .arcm, and arc_mesh_load sets it. {0} removes it. The mesh does not
   own the texture (free it yourself), except one loaded from the file. arc_mesh_glow_mask reads it back.

```c
ARC_API void arc_mesh_set_glow_mask(arc_mesh m, arc_texture mask);
ARC_API arc_texture arc_mesh_glow_mask(arc_mesh m);
```

---- 0.10.52 custom shaders: the game's own looks for its meshes ----
   One small language, compiled by ARC for every renderer (Direct3D 11, OpenGL, WebGL2 and the software one, so headless
   screenshots show them too). A shader changes what goes INTO ARC's lighting, so sun, lamps, shadows, fog, reflections and
   post effects keep working on it. It is a text file (NAME.arcshader), reloaded when saved with --hot:

       param float speed = 1;             // the game sets it: arc_shader_set(s, "speed", 2)
       param color hot = #FF7020;
       void surface() {                   // every pixel
           float n = fbm(world_pos * 2 + vec3(0, -time * speed, 0));
           base = mix(base, #201010, n);
           emissive = hot * smoothstep(0.55, 0.7, n) * 3;
           roughness = 0.4;
       }
       void vertex() {                    // every corner, in the world; shadows follow
           position.y += sin(position.x * 2 + time) * 0.1;
       }

       G.lava = arc_shader_load("assets/lava.arcshader");
       arc_mesh_set_shader(G.rock, G.lava);                      // or arc_mesh_style.shader for one draw

   At the top:  param float|vec2|vec3|vec4|color NAME = VALUE;  (up to 8)   const TYPE NAME = VALUE;
                texture NAME;  (up to 2, arc_shader_set_texture)   blend alpha;  or  blend add;  (see-through; `alpha` then counts)
                functions of your own, above where they are used:  float ring(vec2 p, float r) { return ...; }
   To read:     time (seconds)  uv  world_pos  local_pos (the model's own, posed)  origin (where the model stands: different
                for every copy)  view (unit, to the camera)  camera_pos  tint  vcolor (vertex colour)  args (arc_mesh_style.shader_args)
   surface() changes: base (colour x texture x tint already in it)  normal (world)  emissive (added, above 1 blooms)
                metallic  roughness (setting either makes the mesh use arc_material.pbr's lighting)  occlusion
                alpha (1; solid meshes are cut out below 0.5)  unlit (1 = no lighting);  discard; leaves the pixel out
   vertex() changes: position  normal
   Functions:   sin cos tan asin acos atan(x) atan(y, x) exp exp2 log log2 sqrt abs sign floor ceil round fract saturate
                min max mod pow step clamp mix smoothstep length distance dot cross normalize reflect
                noise(vec2|vec3) 0..1  fbm(vec2|vec3) four layers of it  hash(float|vec2|vec3) 0..1, one value a whole number
                rotate(vec2, angle)  hsv(vec3)  luma(vec3)  fresnel(power) 0 facing .. 1 at the edge  tex(NAME, uv)  PI
   Statements:  if / else, for (int i = 0; i < 4; i++) with constant bounds (64 rounds), return, = += -= *= /=, ? :, #RRGGBB
   Every number is a float (1 / 2 is 0.5). Colours are as on screen (sRGB), like tints.
   Good to know: a mistake is reported as "ARC error shader FILE:LINE: what" (also `shader check FILE`), and the old version stays;
   the first drawn frame after a load compiles it for the GPU (load at the start); a mesh with a shader has no
   arc_material detail map; shadows and light grids see vertex() and the mesh, not surface()'s holes and colours;
   sprites, particles, water, terrain and immediate shapes do not take shaders.

   Full-screen shaders (0.10.58): the same language and calls, with void screen() instead, in a file of its own. It runs once for
   every pixel of the finished picture:

       param float strength = 1;
       void screen() {
           vec2 q = uv + vec2(sin(uv.y * 30 + time * 2), 0) * 0.004 * strength;    // wobble
           pixel = mix(scene(q), #104860, saturate(depth(q) / 30));                // and murky water in the distance
       }

       G.water = arc_shader_load("assets/underwater.arcshader");
       arc_post p = { .tonemap = true, .shaders = { G.water } };  arc_set_post(&p);       // or arc_target_set_post: a screen in the game

   screen() changes: pixel (vec3: what this pixel will show; it starts as what is there)
   To read:     uv (0, 0 the top left, 1, 1 the bottom right)  screen_size (pixels)  time  camera_pos
                scene(uv) the picture there (smoothed, held at the edges; the shader before this one is in it)
                depth(uv) how far from the camera what is there stands (about 100000 for the sky)
                world_at(uv) its place in the world, a vec3: rings on the ground, mist by height
                params, textures and functions as above; not the mesh ones (base, normal, world_pos, args, fresnel ...)
   Colours are as shown, 0..1, after tonemapping. depth and world_at see solid things, not glass or particles, and with
   shaders_2d the 3D behind the HUD. Cheap ones cost about what a post effect does; each scene() is one more texture read.

```c
ARC_API arc_shader arc_shader_load(const char *path);    // {0}: no such file. One with a mistake still gets a handle (drawn plain)
ARC_API arc_shader arc_shader_create(const char *name, const char *source);    // from a string; {0} with a mistake
ARC_API void arc_shader_destroy(arc_shader s);
ARC_API const char *arc_shader_error(arc_shader s);    // NULL: fine; {0}: the last one that failed
```

a param's value from now on, for every draw of the shader this frame (the last value counts); false: no such param

```c
ARC_API bool arc_shader_set(arc_shader s, const char *param, float v);
ARC_API bool arc_shader_set_vec(arc_shader s, const char *param, float x, float y, float z, float w);
ARC_API bool arc_shader_set_color(arc_shader s, const char *param, uint32_t rgb);
ARC_API bool arc_shader_set_texture(arc_shader s, const char *name, arc_texture t);    // its own flags count (ARC_TEX_REPEAT, _SMOOTH); {0}: white
ARC_API void arc_mesh_set_shader(arc_mesh m, arc_shader s);    // every draw of the mesh; {0}: none
```

0.9.9: a mesh takes its colour from a texture array (arc_texture_array) instead of its texture, at the layer each draw
   picks (arc_mesh_style.tex_layer, arc_draw_mesh_layer); {0} back to its own texture. Draws of the mesh with different
   layers stay one batch (one draw call per mesh).

```c
ARC_API void arc_mesh_set_texture_array(arc_mesh m, arc_texture array);
ARC_API void arc_draw_mesh_layer(arc_mesh m, arc_m4 model, uint32_t tint, int layer);
```

0.9.9 a tile grid in one call (Moonbase Raid's request): every cell picks one of `meshes` (its index, flags
   ARC_TILE_EMPTY to skip), a layer of that mesh's texture array, a quarter turn about +y and a tint (0 = white). Cells
   are `cell` wide from `origin` (cell (0, 0) spans origin.x .. + cell, origin.z .. + cell), y = origin.y; each mesh
   is centred on its cell, as built-in shapes are, scaled by `cell` in x and z (scale y yourself in the mesh). One
   draw call per mesh kind, however many cells and layers.

```c
enum { ARC_TILE_EMPTY = 1, ARC_TILE_MIRROR = 2 };
typedef struct { uint8_t mesh, layer, turn, flags; uint32_t tint; } arc_tile_cell;
ARC_API void arc_draw_tiles(const arc_tile_cell *cells, int w, int h, float cell, arc_v3 origin, const arc_mesh *meshes, int mesh_count);
```

0.9.9 fog of war for every draw at once: `mask` is a small texture, one texel per tile (cell (0, 0) at origin x, z,
   `cell` wide); its red channel is how visible the tile is: 255 seen, about 80 remembered, 0 never seen. Everything lit
   or unlit that ARC draws in 3D (meshes, skinned meshes, decals, stamps, particles, markers) is darkened toward dark_rgb
   by it, with soft edges between tiles (softness 0 = hard tile steps, 1 = smooth across a whole tile), the same on
   every renderer. Update the texture (arc_texture_update) when vision changes; outside it the edge texels carry on.
   Leave a mesh out with arc_mesh_style.no_world_mask. {0} turns it off. Lasts until changed.

```c
ARC_API void arc_set_world_mask(arc_texture mask, arc_v3 origin, float cell, uint32_t dark_rgb, float softness);
```

0.9.9 cutaway: meshes marked with arc_mesh_set_cutaway (walls, door frames) lose what is above keep_height within
   `radius` of the line from eye to focus, seen from above, so the units behind them show. mode ARC_CUTAWAY_CLIP cuts
   cleanly; ARC_CUTAWAY_DITHER fades in over 0.6 units of height and the last quarter of the radius. Cut walls show
   a dark cap where they are open, and still cast their full shadows. Usually eye = the camera's eye, focus = what it
   looks at; set it each frame as the camera moves. mode ARC_CUTAWAY_OFF (or radius 0) turns it off.

```c
enum { ARC_CUTAWAY_OFF = 0, ARC_CUTAWAY_CLIP = 1, ARC_CUTAWAY_DITHER = 2 };
ARC_API void arc_set_cutaway(arc_v3 eye, arc_v3 focus, float radius, float keep_height, int mode);
ARC_API void arc_mesh_set_cutaway(arc_mesh m, bool on);
```

0.10.27 the cap's colour (0xRRGGBB; 0 = the default dark grey 0x292929), on every renderer; lasts until changed.
   The frame command shows it as frame.cutaway.cap ("#rrggbb"), with frame.cutaway.on / mode / radius.

```c
ARC_API void arc_set_cutaway_cap(uint32_t rgb);
```

depth: DEFAULT tests and (solid meshes) writes; TEST_ONLY tests but never hides what is drawn after it (glows,
   ground effects); ON_TOP ignores depth (markers that show through everything); HIDDEN draws only where something
   nearer already covers it (x-ray). ON_TOP and HIDDEN go in the overlay layer unless a layer is given.

```c
enum { ARC_DEPTH_DEFAULT = 0, ARC_DEPTH_TEST_ONLY = 1, ARC_DEPTH_ON_TOP = 2, ARC_DEPTH_HIDDEN = 3 };
```

layers, in drawing order inside a pass: BACKGROUND (sky domes, backdrops), OPAQUE (solid meshes), then immediate
   triangles and lines, TRANSPARENT (see-through and additive, far to near), OVERLAY (last: markers, x-ray, gizmos).
   AUTO picks OPAQUE or TRANSPARENT from the style (OVERLAY for ON_TOP / HIDDEN depth).

```c
enum { ARC_LAYER_AUTO = 0, ARC_LAYER_BACKGROUND = 1, ARC_LAYER_OPAQUE = 2, ARC_LAYER_TRANSPARENT = 3, ARC_LAYER_OVERLAY = 4 };
ARC_API void arc_draw_mesh_styled(arc_mesh m, arc_m4 model, const arc_mesh_style *style);
```

0.8.8: the posed draw with a whole arc_mesh_style (outline, x-ray, recolour, paint mask, dissolve, ...): the same as
   arc_draw_mesh_styled with st->anim and st->pose set to a and pose. NULL st = plain.

```c
ARC_API void arc_draw_mesh_posed_styled(arc_mesh m, arc_m4 model, arc_anim a, const arc_pose *pose, const arc_mesh_style *st);
```

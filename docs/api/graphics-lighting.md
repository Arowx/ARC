# Lighting, shadows, reflections and post-processing

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Graphics** · [quick reference](../QUICK.md) · [full API](../API.md)


Lighting (per pixel): one directional light + ambient, optional rim light, linear or exponential fog.

```c
ARC_API void arc_set_light(arc_v3 dir_to_light, uint32_t light_rgb, uint32_t ambient_rgb);
```

0.10.44 linear light: off by default (every picture as before). On, the light on meshes is added up the way real light
   adds up instead of in screen colours: shading falls off more gently round a curve, two lights together no longer
   burn out so soon, and shiny (pbr) highlights and reflections look more like metal. Colours are given as before
   (0xRRGGBB as you see it), and a white light straight on, or ambient alone, gives the same colour either way; what
   changes is everything in between. ssao, exposure, bloom and the tonemap then work in linear light too; the tonemap
   gives stronger colours and deeper darks. A scene tuned without it needs a second look: exposure 1.2 to 1.35 and
   contrast 0 bring dark ground back, a point light's edge reaches further (shorten its range), and dark glossy things
   show more sky (arc_set_environment with a lower intensity). Unlit meshes, sky, water, lines, particles, fog and 2D
   are lit as before. Kept until changed: call it from init(), before adding lights; like arc_set_light, the last
   setting in a pass counts for all of it. Try it on any build: --linear-light, or the command `linear on|off`.

```c
ARC_API void arc_set_linear_light(bool on);
ARC_API bool arc_linear_light(void);
ARC_API void arc_set_fog(uint32_t rgb, float start, float end);    // linear; end <= start disables
ARC_API void arc_set_fog_exp(uint32_t rgb, float density);    // exponential-squared: 1 - exp(-(density*d)^2); 0 disables
```

0.10.54 haze: air that catches the light. Sunbeams through windows, trees and doorways, cones under spot lamps, a glow round
   point lamps, mist that lies on the ground and drifts. (arc_set_fog above only tints things by distance; use both, haze near and
   fog far, if you like.) Every renderer, over everything solid, for the screen and split-screen views (not mirrors or your own
   render targets); see-through things and particles fade in it too.
       arc_haze h = { .density = 0.04f };                              // even, thin; 0.02 a hint .. 0.15 thick
       arc_haze mist = { .density = 0.2f, .height = 0.3f, .falloff = 0.6f, .noise = 0.7f, .wind = { 0.3f, 0, 0.1f } };   // on the ground
       arc_set_haze(&h);                                               // init() or any time; NULL = off. What it is at the frame's end counts
   Beams need shadows: arc_set_shadows for the sun (they show inside its area, so make the radius cover the room or the clearing) and
   ARC_LIGHT_SHADOW on the lamps whose beams should be cut by things. They stand out most with the sun behind what casts them, in dark
   air: a low `ambient` (indoors 0.2 or so). Best with arc_set_linear_light and arc_post .tonemap; not needed. The air's own dim light
   is arc_set_light's ambient, or the light grid's where the camera is (arc_set_light_grid).
   Cost: a pass at half resolution, `steps` looks along each ray, each asking the sun's shadow and the lamps near that part of the
   screen; fewer steps and no noise are cheaper (try 16 on phones). The software renderer takes a second or so a frame for it at
   1120 x 630, so give headless runs a small --size and draw only the frames you look at.

```c
typedef struct { float density; uint32_t rgb; float height, falloff; float sun, lamps, ambient; float forward; float distance; int steps; float noise; float noise_scale; arc_v3 wind; } arc_haze;
ARC_API void arc_set_haze(const arc_haze *h);
```

sky: the screen's background becomes a gradient by view direction, from horizon (level) to top (straight up)
   and to below (straight down). Linear in the view ray's height. Use the fog colour as the horizon so distant
   things fade into the sky. Replaces the clear colour for the screen (not render targets).

```c
ARC_API void arc_set_sky(uint32_t top_rgb, uint32_t horizon_rgb);    // below the horizon = horizon
ARC_API void arc_set_sky_ex(uint32_t top_rgb, uint32_t horizon_rgb, uint32_t below_rgb);
ARC_API void arc_sky_off(void);
```

0.10.76 a whole sky from the time of day: sun, moon, stars, drifting clouds, and the light that goes with them.
       static arc_day day = { .hour = 9, .clouds = 0.4f };
       day.hour += arc_dt() * 24 / 600;             // tick(): a day in ten minutes; or leave it out: always nine
       arc_set_day(&day);                           // draw() (or init(), if it never changes)
   It calls arc_set_sky and arc_set_light (sunlight by day, moonlight by night, the ambient light), and arc_set_fog_exp in the horizon's colour
   if .fog is set, so shadows, haze, reflections, water and light grids follow. Anything set after it wins; arc_set_sky or arc_sky_off ends it.
   The hour belongs to the game: save it, send it, set it. Nothing here keeps time of its own but the clouds' drift and the stars' twinkle
   (arc_time). Everything 0 is a clear day at midnight. The sun is 3 times as bright as white, for arc_post's bloom.
   Lamps: arc_day_now(&day).night goes from 0 to 1 at dusk. Every renderer, on screens, viewports and mirrors, as arc_set_sky.

```c
typedef struct { float hour; float noon_height; float turn; float clouds; float cloud_scale; arc_v2 wind; float moon; float stars; float fog; float sun, ambient, night; } arc_day;
typedef struct { arc_v3 sun_dir, moon_dir; arc_v3 light_dir; uint32_t light, ambient; uint32_t top, horizon, below, fog; float night; } arc_day_look;
ARC_API void arc_set_day(const arc_day *d);
ARC_API arc_day_look arc_day_now(const arc_day *d);    // the same numbers without setting anything
typedef struct { uint32_t id; } arc_terrain;
```

0.10.77 wet and white surfaces: 0..1 each. Wet ones darken and shine, and level ground gets puddles that mirror the sky; snow settles on what
   faces up, thinly at first, then on slopes too. On every lit solid mesh and terrain, by its place in the world, for the screen, viewports and
   mirrors; kept until changed. arc_weather_draw does this for you. Not on see-through and unlit meshes; animated ones get wet but not white.

```c
ARC_API void arc_set_wet_snow(float wet, float snow);
ARC_API void arc_mesh_set_weather(arc_mesh m, bool on);    // false: this mesh stays dry (indoor levels, things under a roof, a held gun)
```

0.10.78 wind: plants (arc_plant_make, arc_flora) and any mesh told to sway bend with it, in gusts that travel over the ground, shadows too.
   arc_weather_draw sets it from its own wind; without weather call arc_set_wind when it changes (until then a light breeze blows).

```c
ARC_API void arc_set_wind(float turn, float speed);    // where it blows to, degrees: 0 = +x, 90 = +z; metres a second: 0 still, 2 a breeze, 12 a storm
ARC_API arc_v3 arc_wind(void);    // metres a second: drift smoke, flags and leaves with it
```

A mesh of your own that sways: an upright one standing on its origin (y = 0). lean: how far a storm moves its top, as a share of its height
   (grass 0.5, bush 0.15, tree 0.06); flutter: small quick movement (leaves 0.01), not on vertices whose colour has an alpha of 0.75 or less (trunks);
   pushed: arc_push_plants bends it. All 0 = still. LOD meshes need it too. Not in static batches, arc_draw_instances and skinned meshes.

```c
ARC_API void arc_mesh_set_sway(arc_mesh m, float lean, float flutter, bool pushed);
ARC_API void arc_push_plants(arc_v3 at, float radius);    // from draw(), up to 8 a frame: grass and bushes bend away from here (a player's feet, a landing craft)
```

0.10.77 weather: clouds, rain with splashes, snow, wind, fog, lightning with thunder, the sounds, wet and white ground.
       static arc_weather w;                                        // all 0: a clear day
       arc_weather_change(&w, ARC_WEATHER_STORM, 20);               // turns into a storm over 20 seconds (0 = at once)
       arc_weather_tick(&w);                                        // tick()
       arc_weather_draw(&w, &day);                                  // draw(), after arc_set_camera, instead of arc_set_day (NULL: leaves sky and light alone)
   The ground gets wet as it rains and dries afterwards; snow builds up and melts. All of it is in the struct: save it with the game's state, and it
   is the same on every machine (lightning too). Give it a terrain and/or floor_y so drops stop where they land, and up to 8 dry boxes for houses,
   tunnels and porches: no rain falls in them, nothing in them gets wet, and it sounds muffled when the camera is inside.

```c
typedef enum { ARC_WEATHER_CLEAR, ARC_WEATHER_CLOUDY, ARC_WEATHER_OVERCAST, ARC_WEATHER_FOG, ARC_WEATHER_DRIZZLE, ARC_WEATHER_RAIN, ARC_WEATHER_STORM, ARC_WEATHER_SNOW, ARC_WEATHER_BLIZZARD, ARC_WEATHER_COUNT } arc_weather_kind;
typedef struct { float clouds, rain, snow; float wind; float fog; float lightning; } arc_weather_look;
typedef struct { arc_v3 lo, hi; } arc_weather_box;
typedef struct { arc_weather_look now, to; float left; float wind_turn; float wet, white; float speed; float volume; float flash; arc_terrain terrain; float floor_y; bool water; float water_y; arc_weather_box dry[8]; int dry_count; int max_drops; double time; float strike_age, next_strike, strike_dir, strike_far; uint32_t seed; int strikes, thunders; } arc_weather;
ARC_API arc_weather_look arc_weather_preset(arc_weather_kind k);
ARC_API void arc_weather_change(arc_weather *w, arc_weather_kind k, float seconds);
ARC_API void arc_weather_tick(arc_weather *w);
ARC_API void arc_weather_draw(const arc_weather *w, const arc_day *day);
ARC_API float arc_weather_flash(const arc_weather *w);    // 0..1: how bright a lightning flash is now (light a room through its windows)
```

billboards: camera-facing pictures and text placed in the 3D world. They are depth tested (walls in front
   hide them), unlit and see-through, sorted with particles. Sizes are world units, or screen pixels with
   ARC_BB_PIXELS (same size at any distance). pos is the centre, or the bottom middle with ARC_BB_BOTTOM.
   ARC_BB_UPRIGHT turns only around the vertical (trees, signs, people); ARC_BB_ADDITIVE adds light (glows).

```c
enum { ARC_BB_PIXELS = 1, ARC_BB_BOTTOM = 2, ARC_BB_UPRIGHT = 4, ARC_BB_ADDITIVE = 8 };
ARC_API void arc_draw_billboard(arc_texture tex, arc_v3 pos, float w, float h, uint32_t tint, int flags);    // tex {0} = a soft round dot
ARC_API void arc_draw_billboard_ex(arc_texture tex, arc_v3 pos, float w, float h, uint32_t tint, float alpha, float glow, int flags);
```

text: height = one line (world units, or pixels with ARC_BB_PIXELS). bg_argb: 0 = none, else a box behind it
   (0xE0FFFFFF = a white speech bubble). Lines split at '\n'. Each different text becomes a small cached texture.

```c
ARC_API void arc_draw_billboard_text(arc_v3 pos, float height, uint32_t rgb, uint32_t bg_argb, int flags, const char *text);
```

Rim light: brightens edges that face away from the camera, so models stand out from the ground.
   power shapes the rim (2 = wide, 4 = thin); rgb 0 turns it off.

```c
ARC_API void arc_set_rim(uint32_t rgb, float power);
```

What shiny (pbr) materials reflect: a gradient from straight up (top) through the horizon to straight down.
   Default: the sky when it is on, else a dim version of the ambient and light colours. intensity 0 turns
   reflections off; arc_set_environment(0, 0, 0, -1) goes back to the default.

```c
ARC_API void arc_set_environment(uint32_t top_rgb, uint32_t horizon_rgb, uint32_t below_rgb, float intensity);
```

0.10.45 environment maps: shiny (pbr) materials reflect a real picture instead of that gradient, sharp on smooth
   surfaces and blurred by roughness, and (ambient > 0) every lit mesh can take its ambient light from it: blue from the
   sky above, warm from the ground below. Best with arc_set_linear_light. The map is made once, from:
   - a panorama (2:1, all round and top to bottom; the middle looks to -z): .hdr keeps the brightness of lamps and sky
     (up to 16 x white), .png / .jpg / .qoi stop at white. Rendered or photographed, or from an image generator;
   - a captured room: arc_environment_capture from draw(), below.
   size: 64..512 a side for the mirror-smooth level (0 = 256; 512 only for big mirrors); making one takes a fraction of
   a second, so make them while loading. Free with arc_texture_destroy. Water keeps the gradient.

```c
typedef struct { arc_texture map; float intensity; float ambient; float turn; arc_v3 center, box_min, box_max; } arc_environment;
ARC_API arc_texture arc_environment_load(const char *path, int size);
ARC_API arc_texture arc_environment_from_image(const uint8_t *rgba, int w, int h, int size);
```

Captures what `scene` draws, seen all round from pos, into map ({0} = a new one; returned) when this frame has been
   drawn. Call it from draw(), after the lights: once when a level starts, or when a door opens or a lamp goes out, not
   every frame (it draws the scene 6 times). scene(user) should draw only what the room is made of, without setting a
   camera; the sky colours show where it draws nothing. At most 4 a frame.

```c
ARC_API arc_texture arc_environment_capture(arc_texture map, arc_v3 pos, int size, void (*scene)(void *user), void *user);
ARC_API bool arc_environment_capturing(void);    // true while scene() is being called for a capture
ARC_API void arc_set_environment_map(const arc_environment *e);    // NULL = off (the gradient again). Kept until changed
```

The panorama as the background, behind everything (call it after arc_set_camera). The texture is an ordinary one:
   arc_texture_load_ex(path, ARC_TEX_SMOOTH); .hdr pictures load too, clipped at white.

```c
ARC_API void arc_draw_sky_image(arc_texture panorama, float turn);
```

0.10.46 bounced light. A light grid fills a box with evenly spaced probes that know the light arriving there from every
   side: the sky through a window, sunlight and lamplight off walls and floors (coloured by them, several bounces), and
   glowing meshes. Inside the box it takes the place of arc_set_light's flat ambient colour on every lit mesh, moving ones
   too, so corners and rooms without a lamp get dark by themselves. Best with arc_set_linear_light.
     G.grid = arc_light_grid_create(&(arc_light_grid_desc){ .min = { -10, 0, -10 }, .max = { 10, 4, 10 }, .spacing = 1.5f });   (init)
     if (!G.baked) { arc_light_grid_bake(G.grid, draw_level, NULL); G.baked = true; }     (draw, after the lights)
     arc_set_light_grid(G.grid, 1);
   A bake works out where the light goes by tracing rays through the level's triangles on the CPU, so every renderer shows the
   same. It holds the lights as they were: bake again when a big lamp or a wall changes; small moving lights still
   light things directly as always. arc_light_grid_save / _load keep a finished one as a file in assets (on the web, prefer
   that to baking there). At most 4096 probes a grid (the spacing grows to fit) and 16 grids.

```c
typedef struct { uint32_t id; } arc_light_grid;
typedef struct { arc_v3 min, max; float spacing; int rays; int bounces; float bake_ms; } arc_light_grid_desc;
ARC_API arc_light_grid arc_light_grid_create(const arc_light_grid_desc *d);
```

Bakes what scene(user) draws (solid meshes that stay put; nothing of it is shown) with the sun, the lamps added so far this
   frame (and by scene itself) and the sky: the environment map, else the sky gradient, else the ambient colour. From draw().

```c
ARC_API bool arc_light_grid_bake(arc_light_grid g, void (*scene)(void *user), void *user);
ARC_API bool arc_light_grid_ready(arc_light_grid g);    // baked or loaded, and no bake still at work
ARC_API void arc_set_light_grid(arc_light_grid g, float intensity);    // {0} = none. intensity 0 = 1. Kept until changed
ARC_API bool arc_light_grid_save(arc_light_grid g, const char *path);
ARC_API arc_light_grid arc_light_grid_load(const char *path);
ARC_API void arc_light_grid_destroy(arc_light_grid g);
ARC_API void arc_draw_light_grid(arc_light_grid g, float size);    // debug: a ball a probe, in its light; red = inside a wall
```

Point and spot lights (0.6). Added each frame like drawing: call them from draw() (they light the pass being
   drawn and every pass after it this frame). 0.9.5: up to 256 a frame (tiled: each pixel only pays for the lights
   that reach it; up to 64 may overlap one 16th x 9th of the screen, the strongest near the camera winning there),
   and up to 4 of them may cast shadows (the _ex forms with ARC_LIGHT_SHADOW). intensity multiplies rgb (above 1 for bright lights with post bloom); the light fades
   smoothly to nothing at `range`. Spots point along `dir`, full strength inside `inner` and none outside `outer`
   (half-angles in radians, e.g. 0.3 and 0.5). Unlit meshes ignore them.

```c
#define ARC_MAX_LIGHTS 256    // per frame (0.9.5; was 16 per pass)
#define ARC_MAX_SHADOW_LIGHTS 4    // lights casting shadows per frame
ARC_API void arc_light_point(arc_v3 pos, uint32_t rgb, float intensity, float range);
ARC_API void arc_light_spot(arc_v3 pos, arc_v3 dir, uint32_t rgb, float intensity, float range, float inner, float outer);
ARC_API int arc_light_count(void);    // lights added so far this frame
```

0.9.5: the same with flags. ARC_LIGHT_SHADOW: solid meshes (those that cast sun shadows) cast shadows from this
   light, in every pass after it except mirror reflections. The first 4 a frame get them (the rest light without
   shadows; one log line). A point light renders the scene 6 times per pass, a spot once: keep shadowed lights few,
   and ranges short. Spot shadows reach at most 72 degrees from the spot's direction.

```c
#define ARC_LIGHT_SHADOW 1
```

0.10.47: how the lights added from here on fade (kept until changed; off by default). Off: gently, down to nothing at
   the range, whatever the size of it. On: as real lamps do, with the square of the distance: intensity is the brightness on
   a surface 1 unit away, a quarter of it at 2, a sixteenth at 4; the range only says where it is cut off (smoothly).
   So: bright next to the lamp, dim further out. Use higher intensities (about range^2 / 6 times the old one looks alike
   halfway out), with tonemap, bloom and arc_set_linear_light.

```c
ARC_API void arc_set_real_falloff(bool on);
ARC_API void arc_light_point_ex(arc_v3 pos, uint32_t rgb, float intensity, float range, int flags);
ARC_API void arc_light_spot_ex(arc_v3 pos, arc_v3 dir, uint32_t rgb, float intensity, float range, float inner, float outer, int flags);
ARC_API void arc_set_light_shadow_resolution(int res);    // each face's size: 128, 256, 512 (default) or 1024
ARC_API int arc_light_shadow_count(void);    // shadowed lights so far this frame
```

Shadows from the directional light: solid meshes cast them onto everything lit, inside a box of `radius`
   around `center` (usually what the camera looks at; the box follows it without shimmering). resolution: the
   shadow map's size (2048 default; 0 = default). radius 0 turns shadows off. strength: how much of the direct
   light a shadow takes away (1 = all; 0.6 keeps some). Meshes can opt out of casting (foliage, effects).

```c
ARC_API void arc_set_shadows(arc_v3 center, float radius, int resolution);
ARC_API void arc_set_shadow_strength(float strength);
```

0.6: cascades (2 or 3; 1 = the one box above): the shadow area follows the screen camera in slices, sharp near it
   and reaching `distance` away (0 = 4 x radius); arc_set_shadows' center is then not used and resolution is per
   slice (1024 is plenty; they share a 2x2 atlas). Perspective cameras only. softness 0..1 widens shadow edges
   (0 = the classic 3x3 filter).

```c
ARC_API void arc_set_shadow_cascades(int count, float distance);
ARC_API void arc_set_shadow_softness(float softness);
ARC_API void arc_mesh_set_cast_shadow(arc_mesh m, bool on);
```

Planar reflections (0.8.7): polished floors, water, ice. The scene is drawn a second time from the camera mirrored
   in the plane y = `y` (opaque and see-through meshes and models, skinned ones too, lit as usual, no shadows; nothing
   below y + 0.005), into a render target `scale` x the screen (0.1..1, 0 = 0.5) with mip levels. Meshes marked
   reflective sample it at their pixel on the screen, so the screen pass must be the one drawing them:
     colour = mix(colour, reflection, strength x amount x vertex alpha x F),  F = 0.6 + 0.4 (1 - N.V)^5 (more at
     grazing angles); the reflection blurred by the material's roughness (mip level 6 x roughness; plain materials
     are sharp) and nudged by its normal map. Vertex alpha is the per-cell mask (opaque meshes stay opaque).
   strength 0 turns it off: no extra pass, the frame exactly as without it. One plane, for the first screen pass
   that draws a reflective mesh. Reflective meshes and those set not reflected are left out of the mirror pass;
   immediate triangles, lines, 2D, decals' and stamps' quads near the floor are not mirrored (they are below
   y + 0.005 or not meshes). Static batches are culled to the main camera, so things just off screen may be
   missing from the reflection. Costs one more scene pass at `scale`; WebGL2 too.

```c
ARC_API void arc_reflection_plane(float y, float strength, float scale);
ARC_API void arc_mesh_set_reflective(arc_mesh m, float amount);    // 0..1 (0 = not reflective)
ARC_API void arc_mesh_set_reflected(arc_mesh m, bool on);    // false: left out of the mirror pass (default true)
```

0.10.37 water: a lake, sea or river surface at `level`, shaded per pixel from the depth already drawn, so its
   colour follows the real depth of whatever is under it (terrain, rocks, units standing in it), and foam rings
   everything that meets the surface. Waves are animated normals only (no geometry): the game's tide and walkability
   stay its own. Call arc_draw_water in draw() after the solid scene (anywhere in draw: it is drawn after the pass's
   solid meshes and lines, before its see-through meshes and particles).
     arc_water w = arc_water_default(); w.level = G.tide; w.x0 = -64; w.z0 = -64; w.x1 = 192; w.z1 = 192;
     arc_draw_water(&w);
   It works with the light, fog, post (bright foam and highlights bloom) and arc_reflection_plane: with a plane within
   0.05 of the level, the surface reflects the mirror pass instead of the sky gradient. Nothing is drawn while the
   camera is below the level. All four renderers; `frame.water` = { level, on_screen, drawn, world_mask, bands,
   glint_size, wave_dir, foam_map, foam_lines, caustic_blur }. Zero in a field means
   its default (as arc_water_default); a negative clarity, foam_amount, wave_strength, reflect or caustics turns it off.
   0.10.40: up to ARC_MAX_WATERS surfaces a pass, one per call, each with its own level, area and look: lakes at
   different heights, a moat, a raised circle of sea (`cx, cz, radius`). Where two lie behind each other a pixel shows
   the nearest only (the higher one; at the same level the later call), so a raised circle replaces the sea under it.
   Calls past the limit are ignored (one log line). `frame.waters` lists them all in call order (each also has `area`
   or `circle`); `frame.water` is the first. Water is darkened by arc_set_world_mask like every 3D draw (fog of war);
   `no_world_mask` opts a surface out.

```c
#define ARC_MAX_WATERS 4
typedef struct { float level; float x0, z0, x1, z1; uint32_t shallow_rgb, deep_rgb; float deep; float clarity; uint32_t foam_rgb; float foam_width, foam_amount; float wave_scale, wave_speed, wave_strength; arc_texture normal_map; float reflect; float caustics; float cx, cz, radius; bool no_world_mask; uint32_t mid_rgb; float mid_depth; int bands; float band_soft; float glint_size; uint32_t glint_rgb; float glint_amount; int glint_steps; float sparkle; float wave_dir_x, wave_dir_z; arc_texture foam_map; float foam_map_scale; float foam_threshold; arc_texture shore_sdf; float shore_x0, shore_z0, shore_x1, shore_z1; float shore_reach; int foam_lines; float foam_line_spacing; float foam_line_speed; float foam_line_width; float caustic_blur; float swell; float swell_length; float whitecaps; } arc_water;
ARC_API arc_water arc_water_default(void);
ARC_API void arc_draw_water(const arc_water *w);
```

0.10.82 the sea and what floats on it. A coast in five lines:
       shore = arc_water_shore_bake_terrain(ter, 0, 256, 40, (arc_texture){ 0 });         // init: waves get smaller towards the land, and break
       sea = arc_water_default(); sea.deep = 2.7f; sea.shore_sdf = shore; sea.shore_reach = 40; sea.shore_x0 = sea.shore_z0 = -200; sea.shore_x1 = sea.shore_z1 = 200;
       arc_water_wind(&sea, arc_v3_len(arc_wind()));                                      // tick: calm to storm
       arc_physics_float(phys, &sea, rivers); arc_physics_step(phys, arc_dt());           // tick: crates, barrels, boats
       arc_draw_water(&sea);                                                              // draw
   Without shore_sdf the waves are as high at the beach as out at sea. The camera has to stay above the waves: nothing is drawn from below. Water is laid
   over everything lower than it, so an open boat shows water inside where its floor is below the surface: give it a deck or a floor above.

```c
typedef struct { float y; arc_v3 normal, flow; } arc_water_spot;    // the surface there, and how it moves (metres a second; the sea: 0)
ARC_API void arc_water_wind(arc_water *w, float speed);    // swell, whitecaps and ripples for a wind (metres a second: 3 a breeze, 8 choppy, 15 a storm)
ARC_API bool arc_water_at(const arc_water *w, float x, float z, arc_water_spot *out);    // at the tick's time; false: outside its area (out: still water at its level)
ARC_API arc_m4 arc_water_float(const arc_water *w, arc_v3 at, float yaw, float length, float width);    // without physics: where a boat of that size rides, tilted by the waves. at.y: how far it sits above the water. yaw as arc_m4_trs_y
```

0.10.41: the field shore_sdf wants, from a height grid (w x h samples, row by row, the first at x0, z0 and the last
   at x1, z1): how far each point under `level` is from the nearest shore. Give the last result as `reuse` and a field
   of the same size is written into it (another size replaces it), so call it again whenever the tide has moved a step.
   About 1 ms for 161 x 161. The terrain form samples res x res heights over the whole terrain: set shore_x0 .. z1 to
   its area.

```c
ARC_API arc_texture arc_water_shore_bake(const float *heights, int w, int h, float x0, float z0, float x1, float z1, float level, float reach, arc_texture reuse);
#define ARC_POST_SHADERS 3
```

Post-processing of the 3D picture (2D drawing stays untouched on top). Zero means "off/default" everywhere:
   bloom makes bright parts glow (emissive, glowing particles, light above bloom_threshold); tonemap rolls bright
   colours off smoothly instead of clipping them. NULL turns it all off. Kept until changed.

```c
typedef struct { float bloom; float bloom_threshold; float bloom_radius; float exposure; bool tonemap; float desaturate; float contrast; float vignette; float tilt_shift; float tilt_focus; float tilt_width; float ssao; float ssao_radius; bool fxaa; arc_texture lut; float lut_strength; float scanlines; float crt_curve; float pixelate; float aberration; bool ssao_ambient; bool ssao_half; arc_shader shaders[ARC_POST_SHADERS]; bool taa; float taa_sharpen; bool shaders_2d; } arc_post;
```

A colour-grading table for arc_post.lut: fn maps each colour (0..1, in place) to its graded colour, sampled on a
   size^3 grid (16 or 32; 0 = 16). Or load one from a PNG made by tools/make_lut.py (it has presets).

```c
ARC_API arc_texture arc_lut_build(void (*fn)(float rgb[3], void *user), void *user, int size);
ARC_API void arc_set_post(const arc_post *p);
```

0.8.2: post effects for one render target, for 3D drawn into a target that is then placed on the screen (a view
   inside a frame of 2D). They run when the target's last pass of the frame has drawn its 3D; the 2D drawn into the
   target goes on top afterwards, untouched, as on the screen. NULL (or all zero) = none, as before. A target with
   post comes out opaque. Up to 8 targets at once (false and an ARC error line past that). Kept until changed or the
   target is destroyed. Vignette, scanlines, CRT and the rest follow the target's own size.

```c
ARC_API bool arc_target_set_post(arc_texture target, const arc_post *p);
```

0.8.2: shadow cascades (arc_set_shadow_cascades) for passes into this target, following the camera set while
   drawing into it (perspective only). Off by default: target passes use the single arc_set_shadows box.

```c
ARC_API void arc_target_set_shadow_cascades(arc_texture target, bool on);
```

world point -> screen pixels; returns false if behind the camera

```c
ARC_API bool arc_world_to_screen(arc_v3 p, arc_v2 *out);
```

screen pixel -> world ray

```c
ARC_API void arc_screen_ray(arc_v2 px, arc_v3 *origin, arc_v3 *dir);
```

The same two, for any camera and view size, with no drawing state: use these in tick() (headless runs never
   call draw(), so the two above would see an old camera there and replays would aim differently).

```c
ARC_API bool arc_camera_to_screen(const arc_camera *c, float view_w, float view_h, arc_v3 p, arc_v2 *out);
ARC_API void arc_camera_ray(const arc_camera *c, float view_w, float view_h, arc_v2 px, arc_v3 *origin, arc_v3 *dir);
ARC_API arc_m4 arc_camera_view_proj(const arc_camera *c, float view_w, float view_h);
```

0.10.1: the camera moved so the box fills the view: keeps base's view direction, up and field of view (or
   orthographic), centres the box and leaves `margin` (a share of the frame, e.g. 0.05) on each side of the tighter
   axis. aspect = view width / height. For art reviews, previews and line-ups.

```c
ARC_API arc_camera arc_camera_fit(arc_camera base, arc_v3 box_min, arc_v3 box_max, float aspect, float margin);
```

/* ARC — a small, fast game engine in plain C, with no external libraries.
 *
 *   Platforms : Windows (Win32 + Direct3D 11), Linux (X11 + OpenGL 3.3),
 *               Web (Emscripten + WebGL2), and Headless (software renderer, any OS).
 *   Language  : C11. This header also compiles as C++.
 *   Design    : one header, unity build, no hidden allocations after startup,
 *               deterministic fixed-step simulation, agent-drivable from the command line.
 *
 * Read docs/ARC.md first. In short, a game is four callbacks:
 *
 *     static void init(void)            { ... }           // once, after the window exists
 *     static void tick(void)            { ... }           // fixed step (arc_dt() seconds), all game logic
 *     static void draw(float alpha)     { ... }           // render; alpha = blend between last two ticks
 *     static void dump(arc_json *j)     { ... }           // optional: write game state for agents/tests
 *     arc_app arc_main(int argc, char **argv) {
 *         return (arc_app){ .title = "My Game", .width = 1280, .height = 720,
 *                           .init = init, .tick = tick, .draw = draw, .dump = dump };
 *     }
 *
 * Rules that keep games deterministic (so replays, tests and agents work):
 *   - Game logic lives in tick(). Read input with arc_key_*, time with arc_tick_count()/arc_dt(),
 *     randomness with arc_rand_*() (or your own arc_rng seeded from arc_seed()).
 *   - draw() must not change game state.
 *
 * Conventions: right-handed, +Y up, camera looks down -Z; angles in radians; colours are 0xRRGGBB
 * or 0xAARRGGBB (arc_rgba); matrices are column-major float[16].
 */
#ifndef ARC_H
#define ARC_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Hot-reload builds (./build.sh hot, build.bat hot): the engine lives in the host program and the game in a DLL
   that is reloaded when it is rebuilt. On Windows the host exports the engine (ARC_HOT_HOST) and the game DLL
   imports it (ARC_HOT_GAME); everywhere else these are empty. */
#if defined(_WIN32) && defined(ARC_HOT_HOST)
#define ARC_API __declspec(dllexport)
#define ARC_GAME_API
#elif defined(_WIN32) && defined(ARC_HOT_GAME)
#define ARC_API __declspec(dllimport)
#define ARC_GAME_API __declspec(dllexport)
#elif defined(ARC_HOT_GAME) && defined(__GNUC__)
#define ARC_API
#define ARC_GAME_API __attribute__((visibility("default")))
#else
#define ARC_API
#define ARC_GAME_API
#endif

#define ARC_VERSION "0.12.1"
#define ARC_VERSION_NUM 1201  /* major*10000 + minor*100 + patch; games can #if ARC_VERSION_NUM < ... #error */
/* 0.9.8 feature macros: one per feature group, so a game (or its CMake) can #if on what this arc.h has instead of
   searching it for function names. The value is the ARC_VERSION_NUM it arrived in. New groups are added here with
   each release; a macro is never removed while its feature stays. */
#define ARC_HAS_NET            800   /* sessions, lobbies, turn-based play (arc_net_*) */
#define ARC_HAS_ROLLBACK       801   /* real-time rollback matches (ARC_NET_ROLLBACK) */
#define ARC_HAS_TARGET_POST    802   /* post effects on a render target (arc_target_set_post) */
#define ARC_HAS_STAMPS         804   /* arc_draw_stamps, hex tiling (ARC_TILE_HEX), detail layers, arc_image_breakup */
#define ARC_HAS_RELAY          805   /* online sessions through a relay (arc_relay, room codes) */
#define ARC_HAS_PACK_FETCH     806   /* packs fetched on demand on the web (arc_pack_fetch) */
#define ARC_HAS_REFLECTIONS    807   /* planar reflections (arc_reflection_plane) */
#define ARC_HAS_PAINT_MASK     808   /* arc_mesh_style.paint_mask, tint2; arc_material.base_scale */
#define ARC_HAS_TINT3          809   /* arc_mesh_style.tint3 */
#define ARC_HAS_FRAME_COMMAND  900   /* the `frame` agent command, mesh and texture names */
#define ARC_HAS_NAVMESH        902   /* arc_navmesh, arc_nav_agent */
#define ARC_HAS_ANIM_GRAPH     903   /* arc_anim_graph, arc_animator, animation events, arc_pose_two_bone_ik */
#define ARC_HAS_PHYSICS        904   /* arc_physics: rigid bodies */
#define ARC_HAS_LIGHT_SHADOWS  905   /* many lights, point and spot light shadows (ARC_LIGHT_SHADOW) */
#define ARC_HAS_TERRAIN        906   /* arc_terrain, arc_scatter, splat materials (arc_texture_array) */
#define ARC_HAS_JOINTS         907   /* physics joints (arc_physics_add_joint), terrain culling, the determinism check */
#define ARC_HAS_RAGDOLL        908   /* ragdolls, ball joint cones and twist limits */
#define ARC_HAS_IMPORT_FIT     908   /* tools: arc_import --fit / --origin (a tools feature: listed for build scripts) */
#define ARC_HAS_HEADLESS_BATCH 908   /* --no-assets, the `reset` command, --draw-last / --shot-at, tools/arc_batch.py */
#define ARC_HAS_BOARD          909   /* arc_board: grid tactics (line of sight with cover, reach, paths, facing arcs) */
#define ARC_HAS_MARKERS        909   /* arc_draw_marker: ground markers (tiles, rings, discs, arrows, labels) */
#define ARC_HAS_TILES          909   /* arc_draw_tiles, 64-layer texture arrays, a layer per draw (arc_draw_mesh_layer) */
#define ARC_HAS_WORLD_MASK     909   /* arc_set_world_mask: fog of war over every 3D draw */
#define ARC_HAS_CUTAWAY        909   /* arc_set_cutaway, arc_mesh_set_cutaway */
#define ARC_HAS_DARKEN         909   /* arc_mesh_style.darken / charred; arc_image_multiply / overlay / noise / char */
#define ARC_HAS_BRAIN          1000  /* arc_brain: AI state machines (arc_brain_def, blackboard, `brain` command) */
#define ARC_HAS_SENSES         1000  /* arc_senses: sight cones with build-up, hearing, memory, alerts, search points */
#define ARC_HAS_SHOTS          1000  /* arc_shot_fire: hitscan and projectiles, tracers, impacts */
#define ARC_HAS_CAM_RIG        1000  /* arc_cam_rig: top-down, follow, orbit, first person; collision, blends, shake */
#define ARC_HAS_SDF_FONTS      1001  /* distance-field fonts (font_bake.py --sdf), arc_font_is_sdf, arc_text_snap */
#define ARC_HAS_UI_LAYOUT      1001  /* arc_ui_scale_auto, arc_ui_begin_anchored, arc_safe_area, arc_orientation, ui_fit */
#define ARC_HAS_SHEETS         1001  /* arc_camera_fit, arc_sheet_add and the `sheet` command, `shot FILE crop` */
#define ARC_HAS_PAINT_PATTERNS 1001  /* arc_mesh_style.pattern (stripes, checker, dots, split, noise), part masks */
#define ARC_HAS_VIEWPORTS      1002  /* split-screen: arc_viewport_begin / end, arc_viewport_at, arc_cam_rig.aspect */
#define ARC_HAS_EDITOR_3D      1003  /* tile editor: its own 3D view (arc_editor_desc.tile_mesh) and layers; the deck template */
#define ARC_HAS_ONLINE_ROLLBACK 1004 /* rollback matches through the relay (UDP, hole punching), --net-lag / --net-loss / --net-jitter */
#define ARC_HAS_PADS           1005  /* several gamepads: arc_pad_down(pad, button), arc_pad_axis_of, arc_pad_count, arc_pad_any_pressed */
#define ARC_HAS_PART_RULES     1006  /* arc_paint_parts_rule; *Shoulder* / *Clavicle* joints paint as arms */
#define ARC_HAS_FRAME_TARGETS  1007  /* `frame` lists what is drawn into render targets (target, pass, target_box, frame.targets) */
#define ARC_HAS_LEVELS         1008  /* arc_level files; the editor's objects, layer settings, copy / paste, onion skin, playtest, --editor FILE */
#define ARC_HAS_IMMEDIATE_FRAME 1009 /* `frame` lists what immediate-mode games draw in tick() (markers, texts, targets) */
#define ARC_HAS_FILE_LISTED    1009  /* arc_file_listed: a file is here or in a web pack that is coming; "double quoted" words in commands */
#define ARC_HAS_MCP            1010  /* tools/arc_mcp.py (docs/MCP.md); window builds with --stdin keep drawing; the `live` command */
#define ARC_HAS_LINE_WIDTH     1011  /* arc_set_line_width / arc_set_line_cap / arc_draw_lines; soft-edged arc_draw_line2d from 1.5 px */
#define ARC_HAS_LINE_GLOW      1011  /* arc_set_line_glow: lines above 1 bloom */
#define ARC_HAS_MULTITOUCH     1011  /* arc_touch_count / _get / _find, touch down|move|up, dump.input, replay format 4 */
#define ARC_HAS_POST_NAN_SAFE  1012  /* post effects turn NaN / Inf pixels black; `post nan on`, frame.post.nan_pixels */
#define ARC_HAS_TEXT_SNAP      1012  /* the built-in font on whole pixels and whole sizes; arc_text_snap_builtin, ARC_TEXT_EXACT */
#define ARC_HAS_PANEL_OFFSET   1012  /* arc_ui_panel_offset / arc_ui_set_panel_offset / arc_ui_panel_rect; panels kept on screen */
#define ARC_HAS_OFFSET2D       1013  /* arc_push_offset2d / arc_pop_offset2d / arc_offset2d: 2D drawn inside a moved, clipped area */
#define ARC_HAS_LINES2D        1013  /* arc_draw_lines2d (thick glowing 2D segments in bulk); arc_app.max_2d_vertices; frame.vertices_2d */
#define ARC_HAS_MUSIC_LOOP     1013  /* arc_music_set_loop / arc_music_set_loop_fade; --audio-sim runs the mixer headless */
#define ARC_HAS_TERRAIN_COLOR_MAP 1013  /* arc_terrain_desc.color_map, arc_terrain_set_color_map, arc_terrain_set_splat */
#define ARC_HAS_JUICE          1014  /* arc_play_var, arc_popup_text / _2d, arc_yaw_to */
#define ARC_HAS_EMISSIVE_MASK  1015  /* arc_mesh_style.emissive_mask, glow_rgb, glow; arc_mesh_set_glow_mask */
#define ARC_HAS_UI_SCROLL      1017  /* arc_ui_begin_scroll / arc_ui_content_height: panels with a height limit, scrolled by drag and wheel */
#define ARC_HAS_ASTC           1022  /* ARC_TEXFMT_ASTC4: ASTC 4x4 .arct (version 3); x.astc.arct / .astc.arcm picked where the GPU takes ASTC, not BC */
#define ARC_HAS_MESHOPT        1023  /* .arcm version 5: geometry through meshoptimizer's codecs (mesh2arcm.py / arc_import.py --meshopt) */
#define ARC_HAS_WATER          1037  /* arc_water, arc_draw_water */
#define ARC_HAS_CAUSTIC_BLUR   1042  /* arc_water.caustic_blur: caustics that go out of focus with depth */
#define ARC_HAS_WEB_ROLLBACK   1043  /* rollback matches online in the web build (over the room's WebSocket); --net-no-udp */
#define ARC_HAS_LINEAR_LIGHT   1044  /* arc_set_linear_light, --linear-light, the `linear on|off` command */
#define ARC_HAS_ENV_MAP        1045  /* arc_environment_load / _capture, arc_set_environment_map, arc_draw_sky_image, .hdr pictures */
#define ARC_HAS_ROLLBACK16      1050  /* ARC_NET_ROLLBACK_PLAYERS 16: real-time matches for up to 16 players */
#define ARC_HAS_SCREEN_SHADERS 1058  /* full-screen custom shaders: void screen() in a .arcshader, arc_post.shaders */
#define ARC_HAS_CONSOLE        1057  /* the in-game console: arc_app.console, command_list, --console, arc_console_open */
#define ARC_HAS_RUMBLE         1055  /* arc_pad_rumble, arc_set_rumble, arc_pad_in_use */
#define ARC_HAS_HAZE           1054  /* arc_set_haze: light shafts, lit fog, ground mist */
#define ARC_HAS_SHADERS        1052  /* custom shaders: arc_shader_load, arc_mesh_set_shader, arc_mesh_style.shader */
#define ARC_HAS_FULLSCREEN_KEYS 1049 /* Alt+Enter and F11 switch full screen, arc_app.no_fullscreen_keys, --fullscreen */
#define ARC_HAS_REAL_FALLOFF   1047  /* arc_set_real_falloff, arc_post.ssao_ambient */
#define ARC_HAS_LIGHT_GRID     1046  /* arc_light_grid_create / _bake / _save / _load, arc_set_light_grid: bounced light */
#define ARC_HAS_WATER_STYLE    1041  /* arc_water: mid colour and bands, glint shape, wind, foam map, shore foam lines (arc_water_shore_bake) */
#define ARC_HAS_WATERS         1040  /* several arc_draw_water surfaces a pass, circles, water under arc_set_world_mask */
#define ARC_HAS_FLOW_NEXT_TO   1039  /* arc_flow_field: a goal inside a blocked area means "next to it", on every side */
#define ARC_HAS_RTS_UI         1036  /* ARC_RIG_RTS, arc_select_*, arc_draw_bars, arc_draw_minimap */
#define ARC_HAS_FLOW           1035  /* arc_flow (cost grid, flow fields), arc_crowd_* */
#define ARC_HAS_SPATIAL        1034  /* arc_spatial (grid spatial hash), arc_nav_agents_separate_ex */
#define ARC_HAS_NET_CARDS      1033  /* arc_net_deal_ex (fellow holders), arc_net_command_as_card, ARC_NET_FROM_CARD */
#define ARC_HAS_NET_PRIVATE    1032  /* arc_net_whisper, arc_net_deal, arc_net_reveal (and their events) */
#define ARC_HAS_NET_16_PLAYERS 1031  /* ARC_NET_MAX_PLAYERS 16 (turn-based, LAN and relay; NET_PROTO 2) */
#define ARC_HAS_GPU_INSTANCES  1030  /* arc_instances_create / update / destroy, arc_draw_instances */
#define ARC_HAS_MANY_INSTANCES 1029  /* arc_app.max_instances, arc_draw_mesh_instances; 1030: arc_instances (ARC_HAS_GPU_INSTANCES) */
#define ARC_HAS_VSYNC_SWITCH   1029  /* arc_set_vsync, arc_vsync, arc_app.vsync_off */
#define ARC_HAS_DISPLAY_MODES  1028  /* arc_window_set_size, arc_display_modes / _current, arc_window_set_fullscreen_mode */
#define ARC_HAS_MOUSE_PENDING  1027  /* arc_mouse_pending, arc_cam_rig.look_pending, arc_mouse_raw */
#define ARC_HAS_CUTAWAY_CAP    1027  /* arc_set_cutaway_cap, frame.cutaway */
#define ARC_HAS_GAME_LAYOUT    1027  /* tools: arc_game.json (arc_brief, arc_report, arc_mcp); ARC_VARS_MAX 1024 */
#define ARC_HAS_PHYSICAL_KEYS  1026  /* arc_app.physical_keys / --physical-keys, arc_key_label, arc_input_physical_keys */
#define ARC_HAS_FAUNA_SCENE   1091  /* arc_fauna_desc.scene: the animals placed in a scene come alive; arc_fauna_stale */
#define ARC_HAS_SCENE_FEEL    1092  /* the scene editor: box select, orbit, two-way handles, own axes, snap steps, tilt, a brush for plants */
#define ARC_HAS_PHONE_KEYBOARD 1100 /* arc_show_keyboard; Android: gamepads, the notch, rumble, the microphone */
#define ARC_HAS_NET_ASK       1098  /* arc_net_ask, arc_net_answer: a player who has lost their key asks to come back */
#define ARC_HAS_ANDROID       1096  /* Android apps (tools/android_build.py, docs/ANDROID.md); arc_set_touch_pad: an on-screen gamepad */
#define ARC_HAS_WAKE          1094  /* arc_wake_*: what a boat leaves on the water, and its spray; arc_water_splash */
#define ARC_HAS_SCENE_LIVE    1093  /* arc_scene_edit_desc.live: move the running game's own things (a ball, the player) in the editor */
#define ARC_HAS_FIELD_COLOR   1090  /* ARC_FIELD_COLOR: a field with a colour picker in the scene editor */
#define ARC_HAS_SCENE_EDITOR  1089  /* arc_scene: things placed by hand, in a file; arc_scene_edit: placing them in the running game */
#define ARC_HAS_TARGET_READ    1088  /* arc_target_read, arc_image_encode_jpeg: keep a picture the game took */
#define ARC_HAS_NET_VOICE      1087  /* arc_net_voice_*: live voice between the players of an online room */
#define ARC_HAS_MIC            1086  /* arc_mic_*: the player's microphone; arc_speech_*: speech packed small and back */
#define ARC_HAS_FAUNA_CREEP    1085  /* arc_fauna_scare with a negative radius: times what each kind allows */
#define ARC_HAS_ANIMAL_MODELS  1084  /* arc_animal_models, arc_animal_model, arc_draw_animal: your own animal models, moved by ARC */
#define ARC_HAS_FAUNA          1083  /* arc_fauna_*, arc_animal_make: herds, flocks and shoals */
#define ARC_HAS_SEA            1082  /* arc_water.swell: waves with a shape; arc_water_at, arc_water_wind, arc_water_float, arc_physics_float */
#define ARC_HAS_RIVERS         1082  /* arc_river_*: streams that follow the land */
#define ARC_HAS_CUTOUTS        1081  /* arc_mesh_set_cutout */
#define ARC_HAS_LOD_FADE       1080  /* arc_mesh_set_lod_fade */
#define ARC_HAS_LAND           1079  /* arc_land_*, arc_terrain_road, cliffs */
#define ARC_HAS_PLANTS         1078  /* arc_set_wind, arc_mesh_set_sway, arc_push_plants, arc_plant_make, arc_flora_* */
#define ARC_HAS_WEATHER        1077  /* arc_weather_*, arc_set_wet_snow, arc_mesh_set_weather */
#define ARC_HAS_DAY            1076  /* arc_set_day: sky and time of day */
#define ARC_HAS_OPEN_URL       1073  /* arc_open_url */
#define ARC_HAS_FAST_LAMPS     1072  /* nothing to call: haze with lamps, and lamps behind the camera, cost far less */
#define ARC_HAS_PARALLAX       1071  /* arc_material.height_depth, height_shadow; arc_texture_with_height, arc_texture_height_from_color */
#define ARC_HAS_TAA            1069  /* arc_post.taa, taa_sharpen; arc_set_gpu_timing, stats.gpu_ms, stats.gpu; build.bat bench */
#define ARC_HAS_SHADOW_CULL    1068  /* meshes that cannot cast into the picture are left out of the shadow maps by themselves; stats.shadow_casters, shadow_skipped */
#define ARC_HAS_OCCLUSION      1067  /* arc_set_occlusion_culling, arc_mesh_set_occluder; meshes out of view are left out by themselves */
#define ARC_HAS_VEHICLE_DRIFT  1066  /* arc_vehicle_desc.drift, arc_vehicle_state.drift */
#define ARC_HAS_VEHICLE_STABILITY 1065  /* arc_vehicle_desc.stability */
#define ARC_HAS_ROOT_MOTION    1064  /* arc_anim_root_motion, arc_animator.travel, arc_anim_walk_speed, arc_anim_add_clips */
#define ARC_HAS_MORPHS         1064  /* arc_mesh_set_morph: faces; arc_mesh_copy */
#define ARC_HAS_VEHICLES       1063  /* arc_physics_add_vehicle, arc_physics_drive: cars, trucks, buggies on sprung wheels */
#define ARC_HAS_HULLS          1062  /* ARC_SHAPE_HULL, arc_hull_*: convex physics shapes; arc_physics_center */
#define ARC_HAS_JOBS            1200  /* arc_jobs_run, arc_jobs_count, arc_spatial_build, --cores N */
#define ARC_HAS_FLOW_BUDGET     1200  /* arc_flow_set_budget, arc_flow_is_ready, up to 4,096 fields */
#define ARC_HAS_MATERIAL_STATS 1109  /* stats.materials_sent, materials_same */
#define ARC_HAS_SHORT_SHADERS  1106  /* stats.short_batches, --full-shaders (Direct3D 11) */
#define ARC_HAS_SSAO_HALF      1105  /* arc_post.ssao_half */
#define ARC_HAS_QUALITY        1103  /* arc_set_quality, arc_set_quality_auto, arc_quality: fewer pixels and effects on slow machines */
#define ARC_HAS_MESH_PARTS     1061  /* arc_mesh_part*, arc_mesh_add_part, arc_mesh_set_opacity: several materials in one model */
#define ARC_HAS_OPUS           1024  /* .opus sounds and music (Ogg Opus, CELT: tools/audio_convert.py --opus, arc_import.py --opus) */
#define ARC_HAS_ZSTD           1020  /* Zstd-compressed .arct (version 2) textures and pack entries (method 2, pack version 2) load */

/* ======================================================================== */
/* Math (header-only, inlined)                                              */
/* ======================================================================== */

#define ARC_PI  3.14159265358979323846f
#define ARC_TAU 6.28318530717958647692f

typedef struct { float x, y; } arc_v2;
typedef struct { float x, y, z; } arc_v3;
typedef struct { float x, y, z, w; } arc_v4;
typedef struct { float m[16]; } arc_m4;     /* column-major: m[col*4+row] */
typedef struct { float x, y, z, w; } arc_quat;

static inline float  arc_minf(float a, float b) { return a < b ? a : b; }
static inline float  arc_maxf(float a, float b) { return a > b ? a : b; }
static inline float  arc_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float  arc_lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline int    arc_mini(int a, int b) { return a < b ? a : b; }
static inline int    arc_maxi(int a, int b) { return a > b ? a : b; }
static inline int    arc_clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
/* wrap an angle into [-PI, PI) */
static inline float  arc_wrap_angle(float a) { a = fmodf(a + ARC_PI, ARC_TAU); if (a < 0) a += ARC_TAU; return a - ARC_PI; }

static inline arc_v2 arc_v2_make(float x, float y) { arc_v2 r = { x, y }; return r; }
static inline arc_v2 arc_v2_add(arc_v2 a, arc_v2 b) { return arc_v2_make(a.x + b.x, a.y + b.y); }
static inline arc_v2 arc_v2_sub(arc_v2 a, arc_v2 b) { return arc_v2_make(a.x - b.x, a.y - b.y); }
static inline arc_v2 arc_v2_scale(arc_v2 a, float s) { return arc_v2_make(a.x * s, a.y * s); }
static inline float  arc_v2_dot(arc_v2 a, arc_v2 b) { return a.x * b.x + a.y * b.y; }
static inline float  arc_v2_len(arc_v2 a) { return sqrtf(a.x * a.x + a.y * a.y); }
static inline arc_v2 arc_v2_norm(arc_v2 a) { float l = arc_v2_len(a); return l > 1e-8f ? arc_v2_scale(a, 1.0f / l) : a; }

static inline arc_v3 arc_v3_make(float x, float y, float z) { arc_v3 r = { x, y, z }; return r; }
static inline arc_v3 arc_v3_add(arc_v3 a, arc_v3 b) { return arc_v3_make(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline arc_v3 arc_v3_sub(arc_v3 a, arc_v3 b) { return arc_v3_make(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline arc_v3 arc_v3_mul(arc_v3 a, arc_v3 b) { return arc_v3_make(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline arc_v3 arc_v3_scale(arc_v3 a, float s) { return arc_v3_make(a.x * s, a.y * s, a.z * s); }
static inline arc_v3 arc_v3_madd(arc_v3 a, arc_v3 b, float s) { return arc_v3_make(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline float  arc_v3_dot(arc_v3 a, arc_v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline arc_v3 arc_v3_cross(arc_v3 a, arc_v3 b) { return arc_v3_make(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float  arc_v3_len(arc_v3 a) { return sqrtf(arc_v3_dot(a, a)); }
static inline float  arc_v3_dist(arc_v3 a, arc_v3 b) { return arc_v3_len(arc_v3_sub(a, b)); }
static inline arc_v3 arc_v3_norm(arc_v3 a) { float l = arc_v3_len(a); return l > 1e-8f ? arc_v3_scale(a, 1.0f / l) : a; }
static inline arc_v3 arc_v3_lerp(arc_v3 a, arc_v3 b, float t) { return arc_v3_make(arc_lerpf(a.x, b.x, t), arc_lerpf(a.y, b.y, t), arc_lerpf(a.z, b.z, t)); }

static inline arc_m4 arc_m4_identity(void) { arc_m4 r; memset(&r, 0, sizeof r); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f; return r; }
static inline arc_m4 arc_m4_mul(arc_m4 a, arc_m4 b) {
    arc_m4 r;
    for (int c = 0; c < 4; c++)
        for (int k = 0; k < 4; k++)
            r.m[c * 4 + k] = a.m[0 * 4 + k] * b.m[c * 4 + 0] + a.m[1 * 4 + k] * b.m[c * 4 + 1] + a.m[2 * 4 + k] * b.m[c * 4 + 2] + a.m[3 * 4 + k] * b.m[c * 4 + 3];
    return r;
}
static inline arc_m4 arc_m4_translate(arc_v3 t) { arc_m4 r = arc_m4_identity(); r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
static inline arc_m4 arc_m4_scale(arc_v3 s) { arc_m4 r = arc_m4_identity(); r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
static inline arc_m4 arc_m4_rotate_y(float a) { arc_m4 r = arc_m4_identity(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
static inline arc_m4 arc_m4_rotate_x(float a) { arc_m4 r = arc_m4_identity(); float c = cosf(a), s = sinf(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
static inline arc_m4 arc_m4_rotate_z(float a) { arc_m4 r = arc_m4_identity(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
/* translate * rotY(yaw) * scale — the common case for game objects, without three matrix multiplies */
static inline arc_m4 arc_m4_trs_y(arc_v3 t, float yaw, arc_v3 s) {
    arc_m4 r = arc_m4_identity(); float c = cosf(yaw), sn = sinf(yaw);
    r.m[0] = c * s.x; r.m[2] = -sn * s.x; r.m[5] = s.y; r.m[8] = sn * s.z; r.m[10] = c * s.z;
    r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r;
}
/* 0.10.14: the yaw that turns a model (front +z, as ARC's models face) toward the direction (dx, dz): for
   arc_m4_trs_y and cam rigs. Looks only: rules code that must match on every machine uses arc_atan2f(dx, dz) */
static inline float arc_yaw_to(float dx, float dz) { return atan2f(dx, dz); }
static inline arc_m4 arc_m4_perspective(float fovy, float aspect, float zn, float zf) {
    arc_m4 r; memset(&r, 0, sizeof r); float f = 1.0f / tanf(fovy * 0.5f);
    r.m[0] = f / aspect; r.m[5] = f; r.m[10] = (zf + zn) / (zn - zf); r.m[11] = -1.0f; r.m[14] = 2.0f * zf * zn / (zn - zf); return r;
}
static inline arc_m4 arc_m4_ortho(float l, float r_, float b, float t, float zn, float zf) {
    arc_m4 r = arc_m4_identity();
    r.m[0] = 2.0f / (r_ - l); r.m[5] = 2.0f / (t - b); r.m[10] = -2.0f / (zf - zn);
    r.m[12] = -(r_ + l) / (r_ - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(zf + zn) / (zf - zn); return r;
}
static inline arc_m4 arc_m4_look_at(arc_v3 eye, arc_v3 at, arc_v3 up) {
    arc_v3 f = arc_v3_norm(arc_v3_sub(at, eye)), s = arc_v3_norm(arc_v3_cross(f, up)), u = arc_v3_cross(s, f);
    arc_m4 r = arc_m4_identity();
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z; r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -arc_v3_dot(s, eye); r.m[13] = -arc_v3_dot(u, eye); r.m[14] = arc_v3_dot(f, eye); return r;
}
static inline arc_v3 arc_m4_mul_point(arc_m4 a, arc_v3 p) {
    return arc_v3_make(a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12], a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13], a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]);
}
static inline arc_v4 arc_m4_mul_v4(arc_m4 a, arc_v4 p) {
    arc_v4 r = { a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12] * p.w, a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13] * p.w,
                 a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14] * p.w, a.m[3] * p.x + a.m[7] * p.y + a.m[11] * p.z + a.m[15] * p.w };
    return r;
}
ARC_API arc_m4 arc_m4_inverse(arc_m4 m);
/* model matrix from an origin and three (possibly scaled, possibly mirrored) axis vectors:
   world = origin + x*bx + y*by + z*bz */
static inline arc_m4 arc_m4_basis(arc_v3 origin, arc_v3 bx, arc_v3 by, arc_v3 bz) {
    arc_m4 r = arc_m4_identity();
    r.m[0] = bx.x; r.m[1] = bx.y; r.m[2] = bx.z; r.m[4] = by.x; r.m[5] = by.y; r.m[6] = by.z;
    r.m[8] = bz.x; r.m[9] = bz.y; r.m[10] = bz.z; r.m[12] = origin.x; r.m[13] = origin.y; r.m[14] = origin.z; return r;
}
/* shortest-path blend between two angles */
static inline float arc_angle_lerp(float a, float b, float t) { return a + arc_wrap_angle(b - a) * t; }

static inline arc_quat arc_quat_axis_angle(arc_v3 axis, float a) { arc_v3 n = arc_v3_norm(axis); float s = sinf(a * 0.5f); arc_quat q = { n.x * s, n.y * s, n.z * s, cosf(a * 0.5f) }; return q; }
ARC_API arc_m4 arc_m4_from_quat(arc_quat q);
ARC_API arc_quat arc_quat_mul(arc_quat a, arc_quat b);
ARC_API arc_quat arc_quat_slerp(arc_quat a, arc_quat b, float t);
/* rotate a vector by a quaternion; the shortest rotation taking direction `from` to `to` */
static inline arc_v3 arc_quat_rotate(arc_quat q, arc_v3 v) {
    arc_v3 u = arc_v3_make(q.x, q.y, q.z), t = arc_v3_scale(arc_v3_cross(u, v), 2.0f);
    return arc_v3_add(arc_v3_add(v, arc_v3_scale(t, q.w)), arc_v3_cross(u, t));
}
ARC_API arc_quat arc_quat_from_to(arc_v3 from, arc_v3 to);
/* any axis (need not be unit length), radians */
static inline arc_m4 arc_m4_rotate(arc_v3 axis, float a) { return arc_m4_from_quat(arc_quat_axis_angle(axis, a)); }
/* translate * rotate(q) * scale: a full transform, as glTF and most editors store them */
static inline arc_m4 arc_m4_trs(arc_v3 t, arc_quat q, arc_v3 s) {
    arc_m4 r = arc_m4_from_quat(q);
    for (int i = 0; i < 3; i++) { r.m[i] *= s.x; r.m[4 + i] *= s.y; r.m[8 + i] *= s.z; }
    r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r;
}
/* shear: x += xy*y + xz*z, y += yx*x + yz*z, z += zx*x + zy*y (a leaning tower: arc_m4_shear(0.2f, 0, 0, 0, 0, 0)) */
static inline arc_m4 arc_m4_shear(float xy, float xz, float yx, float yz, float zx, float zy) {
    arc_m4 r = arc_m4_identity(); r.m[4] = xy; r.m[8] = xz; r.m[1] = yx; r.m[9] = yz; r.m[2] = zx; r.m[6] = zy; return r;
}
/* a direction through a matrix (no translation) */
static inline arc_v3 arc_m4_mul_dir(arc_m4 a, arc_v3 d) {
    return arc_v3_make(a.m[0] * d.x + a.m[4] * d.y + a.m[8] * d.z, a.m[1] * d.x + a.m[5] * d.y + a.m[9] * d.z, a.m[2] * d.x + a.m[6] * d.y + a.m[10] * d.z);
}
/* chain several transforms: arc_m4_chain(3, parent, local, offset) = parent * local * offset */
ARC_API arc_m4 arc_m4_chain(int count, ...);

/* ======================================================================== */
/* Random numbers (deterministic, PCG32)                                    */
/* ======================================================================== */

typedef struct { uint64_t state, inc; } arc_rng;
ARC_API void     arc_rng_seed(arc_rng *r, uint64_t seed, uint64_t stream);
ARC_API uint32_t arc_rng_u32(arc_rng *r);
ARC_API int      arc_rng_range(arc_rng *r, int lo, int hi);        /* inclusive lo..hi */
ARC_API float    arc_rng_float(arc_rng *r);                        /* [0,1) */
ARC_API float    arc_rng_rangef(arc_rng *r, float lo, float hi);
/* the engine's own generator, seeded from --seed (default 1); use it in tick() only */
ARC_API uint32_t arc_rand_u32(void);
ARC_API int      arc_rand_range(int lo, int hi);
ARC_API float    arc_rand_float(void);
ARC_API float    arc_rand_rangef(float lo, float hi);
ARC_API uint64_t arc_seed(void);
/* Noise (0.8.4): smooth value noise for patches, masks and density maps. Same numbers on every machine (integer hash,
   no tables), so it can drive game state. value2: 0..1, one random value per integer lattice point, smoothstep
   between them (features about 1 unit across). fbm2: octaves of it (each twice the frequency, half the weight),
   still 0..1; octaves 0 = 5. A different seed is a different, unrelated pattern. */
ARC_API float    arc_noise_value2(float x, float z, uint32_t seed);
ARC_API float    arc_noise_fbm2(float x, float z, int octaves, uint32_t seed);

/* ======================================================================== */
/* Memory                                                                   */
/* ======================================================================== */

/* Linear (bump) allocator. Nothing is freed individually; reset or pop to a mark. */
typedef struct { uint8_t *base; size_t used, cap; size_t peak; } arc_arena;
ARC_API void   arc_arena_init(arc_arena *a, void *mem, size_t cap);
ARC_API void  *arc_arena_alloc(arc_arena *a, size_t size, size_t align);   /* zeroed; returns NULL when full */
#ifdef __cplusplus
#define arc_arena_new(a, T, n) ((T *)arc_arena_alloc((a), sizeof(T) * (size_t)(n), alignof(T)))
#else
#define arc_arena_new(a, T, n) ((T *)arc_arena_alloc((a), sizeof(T) * (size_t)(n), _Alignof(T)))
#endif
static inline size_t arc_arena_mark(arc_arena *a) { return a->used; }
static inline void   arc_arena_pop(arc_arena *a, size_t mark) { a->used = mark; }
static inline void   arc_arena_reset(arc_arena *a) { a->used = 0; }
/* Engine arenas. perm lives for the program; frame is reset at the start of every frame. */
ARC_API arc_arena *arc_perm(void);
ARC_API arc_arena *arc_frame(void);
ARC_API char *arc_fmt(const char *fmt, ...);    /* printf into the frame arena */
/* A named, zeroed block that lives until the program ends and survives code reloads (hot-reload builds):
   the same name gives the same memory. G = arc_persist("game", sizeof *G); in init() and reloaded(). */
ARC_API void *arc_persist(const char *name, size_t size);

/* Fixed-capacity pool of same-sized items with generation-checked handles.
 * Iterate live items with: for (int i = 0; i < p.cap; i++) if (arc_pool_alive(&p, i)) {...} */
typedef struct { uint32_t v; } arc_handle;   /* 0 = invalid. low 20 bits index+1, high 12 bits generation */
typedef struct {
    uint8_t *items; uint16_t *gen; uint8_t *alive; uint32_t *free_list;
    int item_size, cap, count, free_top;
} arc_pool;
ARC_API void        arc_pool_init(arc_pool *p, arc_arena *a, int item_size, int cap);
#define     arc_pool_make(p, a, T, cap) arc_pool_init((p), (a), (int)sizeof(T), (cap))
ARC_API arc_handle  arc_pool_add(arc_pool *p);                 /* zeroed item; invalid handle when full */
ARC_API void        arc_pool_remove(arc_pool *p, arc_handle h);
ARC_API void       *arc_pool_get(arc_pool *p, arc_handle h);   /* NULL if stale */
static inline bool  arc_pool_alive(const arc_pool *p, int i) { return p->alive[i] != 0; }
static inline void *arc_pool_at(const arc_pool *p, int i) { return p->items + (size_t)i * (size_t)p->item_size; }
ARC_API arc_handle  arc_pool_handle_at(const arc_pool *p, int i);

/* Snapshots for arc_app.save_state / load_state. The writer counts bytes even past cap (so return w.len and
 * ARC calls again with room enough); the reader fails safely on short data.
 *     size_t save(void *buf, size_t cap) { arc_writer w = { buf, cap }; arc_write(&w, &G.game, sizeof G.game); arc_write_pool(&w, &G.enemies); return w.len; }
 *     bool load(const void *buf, size_t n) { arc_reader r = { buf, n }; arc_read(&r, &G.game, sizeof G.game); arc_read_pool(&r, &G.enemies); return !r.fail; } */
typedef struct { uint8_t *buf; size_t cap, len; } arc_writer;
typedef struct { const uint8_t *data; size_t size, pos; bool fail; } arc_reader;
ARC_API void arc_write(arc_writer *w, const void *p, size_t n);
ARC_API bool arc_read(arc_reader *r, void *p, size_t n);
ARC_API void arc_write_pool(arc_writer *w, const arc_pool *p);    /* the items and the free list (the pool must be the same size when read) */
ARC_API bool arc_read_pool(arc_reader *r, arc_pool *p);

/* ======================================================================== */
/* App, time and the main loop                                              */
/* ======================================================================== */

typedef struct arc_json arc_json;
typedef struct arc_net_ev arc_net_ev;   /* 0.8 multiplayer events (see Multiplayer below) */

typedef struct {
    const char *title;
    int width, height;          /* window size (default 1280x720) */
    int tick_hz;                /* simulation rate (default 60) */
    uint32_t clear_color;       /* 0xRRGGBB (default near-black) */
    size_t perm_mb, frame_mb;   /* arena sizes in MiB (defaults 64 and 16) */
    void (*init)(void);         /* may draw into render targets (arc_target_begin) to bake art at load */
    void (*tick)(void);
    void (*draw)(float alpha);
    void (*dump)(arc_json *j);  /* optional: write game state as JSON members */
    void (*shutdown)(void);     /* optional */
    /* optional: handle a script/console command the engine doesn't know; return true if handled.
       "spawn 10 orc" arrives as name "spawn", argc 2, argv {"10", "orc"}. Up to 63 arguments (a longer command is
       refused with an "ARC error" line, never cut short). */
    bool (*command)(const char *name, int argc, const char **argv);
    bool resizable;             /* the player can resize the window (read arc_width/arc_height every frame) */
    int min_width, min_height;  /* smallest window when resizable; on the web a smaller page scales the backbuffer up uniformly (shape kept) */
    const char *save_folder;    /* folder name for arc_save under the user's data dir (default: title) */
    /* Immediate mode, for UI-heavy games whose screens handle input while they draw: tick() may draw, every
       tick builds a frame (render-target passes always run, so cached targets stay right) and the screen shows
       the latest one. draw() is not called. The display then updates at tick_hz. */
    bool immediate;
    /* Flags the game handles itself, which ARC then ignores: "frames seed" means the game's own --frames and
       --seed (ARC's --frames N would quit at tick N). Space-separated, without dashes. */
    const char *own_flags;
    /* Smoother edges: 4 = 4x multisampling on the screen (desktop and web; render targets are not
       multisampled). 0 = off. */
    int msaa;
    /* Web: render at the screen's full pixel density (devicePixelRatio) for sharp text on phones and
       high-DPI monitors. arc_width()/arc_height() are then real pixels; scale the UI by arc_dpi_scale(). */
    bool hidpi;
    /* Developer keys: ` toggles the tunables inspector (arc_ui_inspector), F3 the FPS overlay. Off unless this is set or the program
       runs with --dev, so players of a released game never see it. */
    bool dev_keys;
    /* Optional: copy the whole game state into buf (up to cap bytes) and return its size; return more than
       cap to be called again with a bigger buffer. load_state puts it back (return false if it can't).
       With these, agents can `seek` backwards, `rewind`, `state_save` / `state_load`, and `state_check`
       tests that they round-trip. ARC saves its own part (tick, arc_rand state, input edges, arc_vars, particles,
       UI focus; 0.8.1: the UI's open/close animation, and in a replay or recording where the next recorded arc_load
       result of each key is read from, so going back loads the same results again). A state file may be loaded by a later run: don't restore pointers from it (see samples/demo). */
    size_t (*save_state)(void *buf, size_t cap);
    bool   (*load_state)(const void *buf, size_t size);
    /* Desktop development: textures, meshes, animations and sounds loaded from files reload when the files
       change (handles stay the same). Also the --hot flag; the `reload` command reloads them all at once. */
    bool hot_reload;
    /* Hot-reload builds (./build.sh hot): called after new game code is loaded. The game's static variables
       start fresh in the new code, so keep game state in arc_persist() memory and re-register arc_vars here. */
    void (*reloaded)(void);
    /* Record every real play session (desktop): sessions/<date-time>/ next to where the game runs gets input.rec
       (replays the session exactly: --replay sessions/.../input.rec), events.jsonl (your arc_event calls), log.txt,
       summary.json, and mark_N.jpg screenshots when the player presses F8 to flag a problem. Off for headless and
       scripted runs unless --session; --no-session turns it off; --session-dir DIR moves it. */
    bool sessions;
    /* 0.7.1: drawn instead of draw() while a group of loads waits (see arc_load_begin), progress 0..1. NULL = ARC's own
       loading screen (arc_draw_loading_screen). Draw only; tick() does not run meanwhile. */
    void (*draw_loading)(float progress);
    /* 0.7.2: how the depth buffer works (ARC_DEPTH_STANDARD, ARC_DEPTH_REVERSED, ARC_DEPTH_REVERSED_INFINITE); read
       once at start (the depth buffers are made for it), overridden by --depth-mode standard|reversed|infinite or
       --reversed-z. 0 = standard, as before. See arc_depth_mode. */
    int depth_mode;
    /* 0.8 multiplayer (see "Multiplayer (0.8)" below), both optional:
       net_event: called for session events. Sequenced ones (ARC_NET_EV_START, JOINED, LEFT, REJOINED, TURN, READY, NAME)
       arrive at their exact place in the command sequence, on every machine at the same point, inside the tick (before
       tick()): set the match up in START here. The others (DESYNC, HOST_LOST, REFUSED, VERSION, CONNECTED) arrive when
       they happen. The same events also queue for arc_net_event().
       net_state: the game's rules state for desync checks (the bytes are hashed after every applied command). Leave it
       NULL to hash save_state's bytes (or, without save_state, the dump's "game" object). Give it when save_state also
       holds things that tick() changes on its own (animations, timers): those differ between machines, rules do not. */
    void (*net_event)(const arc_net_ev *ev);
    size_t (*net_state)(void *buf, size_t cap);
    /* 0.8.1 rollback matches: this machine's input for one tick (see arc_net_input). NULL = ARC's default input. */
    size_t (*net_input)(void *buf, size_t cap);
    /* optional (0.8.2): 2D drawn after the arc_ui panels, so it covers them: a full-screen notice ("turn sideways"),
       a fade, a cursor. Called every frame after draw(), and in immediate mode after the tick has drawn; 2D only.
       ARC's developer overlays (editor, timeline, FPS, toasts) still go on top. Panels under a cover still take
       clicks: skip arc_ui calls while it shows. */
    void (*draw_top)(float alpha);
    /* 0.8.6 (web): JPEG and PNG images queued with arc_load_begin (textures, and those inside .arcm meshes) are decoded
       by the browser, off the main thread with its own SIMD decoders (createImageBitmap, ImageDecoder or an <img>,
       picked per browser), and go to the GPU straight from the browser's image (mips made on the GPU). Loading is
       faster and frames stay smooth. Falls back to ARC's decoders for anything the browser can't do exactly (16-bit or
       colour-profiled PNGs, EXIF-turned JPEGs, a capped texture size) or fails at. PNGs come out identical; JPEGs may
       differ by a level or two per channel (decoders round differently). Desktop and headless runs are unchanged.
       Also --browser-decode / --no-browser-decode, and --image-decoder bitmap|imagedecoder|img (tests). false = off. */
    bool browser_decode;
    /* 0.10.13: 2D vertices a frame (text, rects, sprites, 2D lines: 6 a quad); 0 = 1,048,576. Over it, later 2D draws
       are dropped (the HUD, drawn last, first): stats.vertices_2d says how close a frame comes. 24 bytes each. */
    int max_2d_vertices;
    /* 0.10.26: letter, digit and punctuation keys by their place on the keyboard on Windows and Linux too, named as on
       a US QWERTY keyboard (as the web build always does, from KeyboardEvent.code): ARC_KEY_W is the key left of E
       whatever is printed on it, so WASD moves on AZERTY, QWERTZ and Dvorak keyboards. Typed text (arc_text_input)
       still follows the layout; show prompts with arc_key_label (the label printed on the key there: "Z" for
       ARC_KEY_W on AZERTY). Arrows, F-keys and the like are the same either way. Also --physical-keys, or
       arc_input_physical_keys at run time. false = keys follow the layout on Windows and Linux, as before. */
    bool physical_keys;
    /* 0.10.29: mesh instances a frame (each arc_draw_mesh, each copy in arc_draw_mesh_instances, each particle);
       0 = 262,144, up to 16,777,216. Room grows as frames need it (one "ARC log mesh instances" line each time),
       about 320 bytes an instance on the CPU and 160 on the GPU. Past it later draws are dropped (stats.dropped). */
    int max_instances;
    /* 0.10.29: start with vsync off (frame rate not tied to the screen's refresh): for benchmarks. --no-vsync does
       the same; arc_set_vsync switches it at run time. false = vsync on, as before. */
    bool vsync_off;
    /* 0.10.49: Alt+Enter and F11 switch between the window and full screen in every game (desktop and web; it always starts
       in the window, or full screen with --fullscreen). The game doesn't see that Enter. A game that reads
       ARC_KEY_F11 itself keeps F11, and Alt+Enter still works. true = neither key does anything. */
    bool no_fullscreen_keys;
    /* 0.10.57: the in-game console, for development: the key left of 1 (whatever is printed on it) opens it over the top half
       of the window. A typed line runs as an agent command, ARC's or the game's own (`command`): set haze 0, fps on, wave 3;
       `help` lists them. The game holds still meanwhile (an online or immediate-mode game goes on) and gets no keys. ARC's
       replies and arc_log show in it, a game's own printf doesn't. Also --console; "build.bat NAME" passes that. With --dev or
       dev_keys the key opens this instead of the inspector (`inspector on` still does). false = no console: players
       can't cheat with it in a release. */
    bool console;
    /* 0.10.57: the game's own commands, for the console's Tab and for `help`: "wave N|god|look YAW [PITCH]" */
    const char *command_list;
} arc_app;

ARC_GAME_API arc_app  arc_main(int argc, char **argv);   /* YOU implement this */
/* Play-session log (see arc_app.sessions). arc_event("duel_end", "\"won\":%d,\"enemy\":%d", won, n) appends
   {"tick":..,"t":seconds,"ev":"duel_end","won":1,"enemy":442} to events.jsonl (and prints "ARC event {...}" for
   agents). fields is printf-style JSON members without braces; quote strings yourself. */
ARC_API void        arc_event(const char *name, const char *fields, ...);
ARC_API void        arc_bookmark(const char *note);   /* what F8 does: a screenshot + a "bookmark" event (note may be NULL) */
ARC_API void        arc_console_open(bool open);      /* 0.10.57 the in-game console (arc_app.console), from a menu or a key of your own */
ARC_API bool        arc_console_is_open(void);
ARC_API const char *arc_session_dir(void);            /* the folder being written, or NULL */

ARC_API float    arc_dt(void);              /* fixed tick length in seconds */
ARC_API uint64_t arc_tick_count(void);      /* ticks simulated so far */
ARC_API double   arc_time(void);            /* simulated seconds = ticks * dt */
ARC_API double   arc_real_time(void);       /* wall-clock seconds since start (not deterministic; UI only) */
ARC_API int      arc_width(void);
ARC_API int      arc_height(void);
ARC_API float    arc_aspect(void);
ARC_API float    arc_dpi_scale(void);       /* pixels per CSS pixel on the web with hidpi (else 1) */
ARC_API bool     arc_headless(void);
ARC_API bool     arc_window_resized(void);                  /* the window size changed since the last tick */
ARC_API void     arc_window_set_icon(const uint8_t *rgba, int w, int h);   /* desktop; ignored on the web */
ARC_API void     arc_window_toggle_fullscreen(void);        /* borderless fullscreen on desktop, the Fullscreen API on the web. Alt+Enter and F11 call it (0.10.49) */
ARC_API bool     arc_window_fullscreen(void);
/* 0.10.29 vsync on or off while running (D3D11 present interval, GLX swap interval). The web always follows the
   browser's refresh (arc_set_vsync is ignored there, arc_vsync() says true); headless only records it. */
ARC_API void     arc_set_vsync(bool on);
ARC_API bool     arc_vsync(void);
/* 0.10.28 window size and screen modes (CubeMark), desktop only: on the web and headless the calls do nothing and
   return false / 0. */
typedef struct { int w, h, hz; } arc_display_mode;
/* The drawing area (client area) becomes w x h, centred on its monitor; leaves fullscreen first. false when it does
   not fit the monitor's work area. arc_width() / arc_height() follow once the window system has resized it (the
   next poll). A non-resizable window stays fixed at the new size. */
ARC_API bool     arc_window_set_size(int w, int h);
/* The modes of the window's monitor, sorted by width, height, then refresh rate; at most max into out; returns how
   many it wrote (out NULL: how many there are). Windows: 32-bit modes; Linux: XRandR screen sizes and rates (on a
   desktop spanning several monitors, often only the combined size). */
ARC_API int      arc_display_modes(arc_display_mode *out, int max);
ARC_API arc_display_mode arc_display_current(void);   /* the monitor's mode now; all 0 where unknown */
/* Switches the window's monitor to w x h at hz (0 = the highest rate it has at that size), with the window borderless
   over it; false (nothing changed) when the monitor has no such mode. (0, 0, 0) puts the desktop mode back (the
   window stays borderless over the monitor; arc_window_toggle_fullscreen leaves). ARC puts the desktop mode back
   when the window loses the focus (alt-tab; Windows also minimises it), sets the mode again when it comes back,
   and puts it back at exit; on Windows a crash restores it too (CDS_FULLSCREEN). Linux needs XRandR
   (libXrandr.so.2, loaded when first used); without it this returns false. */
ARC_API bool     arc_window_set_fullscreen_mode(int w, int h, int hz);
ARC_API const char *arc_app_dir(void);                      /* folder of the executable, ending in '/' ("/" on the web) */
/* Saves: small files by key. Desktop: %APPDATA%\<save_folder> or $XDG_DATA_HOME (~/.local/share)/<save_folder>,
   written atomically. Web: localStorage (text stored as is, binary as base64). Headless runs use ./arc_saves
   unless --save-dir DIR is given, so tests never touch a player's saves. */
ARC_API bool     arc_save(const char *key, const void *data, size_t size);
ARC_API uint8_t *arc_load(const char *key, arc_arena *a, size_t *size_out);   /* NULL if none; zero-terminated */
ARC_API bool     arc_save_remove(const char *key);
ARC_API void     arc_quit(void);
/* 0.10.73 open a web page in the player's browser ("Play on itch.io", credits, Discord): if (arc_ui_button("Rate it")) arc_open_url("https://...");
   https://, http:// and mailto: only; anything else, and spaces or quotes (write %20), returns false with an ARC warn line. True = handed over.
   It lets go of a captured mouse first. The same address again within a second of the last call is ignored, so a held key opens one page.
   Web: a new tab. Browsers allow that only just after a click, tap or key press; if this one says no, it opens at the player's next one (within 10
   seconds; a gamepad button does not count as one). Headless runs and replays open nothing: they print ARC url ADDRESS and dump url_opened, urls_opened. */
ARC_API bool     arc_open_url(const char *url);
ARC_API void     arc_log(const char *fmt, ...);         /* prints "ARC log <text>" to stdout */
ARC_API int      arc_argc(void);
ARC_API const char *arc_argv(int i);
ARC_API const char *arc_arg_value(const char *name);    /* "--name=value" or "--name value" -> value, else NULL */
ARC_API bool     arc_arg_flag(const char *name);

/* ======================================================================== */
/* Input (sampled once per tick; deterministic and recordable)              */
/* ======================================================================== */

typedef enum {
    ARC_KEY_NONE = 0,
    ARC_KEY_A = 'A', ARC_KEY_B, ARC_KEY_C, ARC_KEY_D, ARC_KEY_E, ARC_KEY_F, ARC_KEY_G, ARC_KEY_H, ARC_KEY_I, ARC_KEY_J,
    ARC_KEY_K, ARC_KEY_L, ARC_KEY_M, ARC_KEY_N, ARC_KEY_O, ARC_KEY_P, ARC_KEY_Q, ARC_KEY_R, ARC_KEY_S, ARC_KEY_T,
    ARC_KEY_U, ARC_KEY_V, ARC_KEY_W, ARC_KEY_X, ARC_KEY_Y, ARC_KEY_Z,
    ARC_KEY_0 = '0', ARC_KEY_1, ARC_KEY_2, ARC_KEY_3, ARC_KEY_4, ARC_KEY_5, ARC_KEY_6, ARC_KEY_7, ARC_KEY_8, ARC_KEY_9,
    ARC_KEY_SPACE = ' ',
    ARC_KEY_ESCAPE = 128, ARC_KEY_ENTER, ARC_KEY_TAB, ARC_KEY_BACKSPACE, ARC_KEY_LEFT, ARC_KEY_RIGHT, ARC_KEY_UP, ARC_KEY_DOWN,
    ARC_KEY_SHIFT, ARC_KEY_CTRL, ARC_KEY_ALT, ARC_KEY_F1, ARC_KEY_F2, ARC_KEY_F3, ARC_KEY_F4, ARC_KEY_F5, ARC_KEY_F6,
    ARC_KEY_F7, ARC_KEY_F8, ARC_KEY_F9, ARC_KEY_F10, ARC_KEY_F11, ARC_KEY_F12, ARC_KEY_GRAVE,
    ARC_KEY_MINUS, ARC_KEY_EQUAL, ARC_KEY_LBRACKET, ARC_KEY_RBRACKET, ARC_KEY_BACKSLASH, ARC_KEY_SEMICOLON,
    ARC_KEY_APOSTROPHE, ARC_KEY_COMMA, ARC_KEY_PERIOD, ARC_KEY_SLASH, ARC_KEY_INSERT, ARC_KEY_DELETE,
    ARC_KEY_HOME, ARC_KEY_END, ARC_KEY_PAGEUP, ARC_KEY_PAGEDOWN, ARC_KEY_KP_ENTER,
    ARC_MOUSE_LEFT = 200, ARC_MOUSE_RIGHT, ARC_MOUSE_MIDDLE,
    /* gamepad buttons (the first connected pad), named by Xbox layout: A = bottom face button */
    ARC_PAD_A = 210, ARC_PAD_B, ARC_PAD_X, ARC_PAD_Y, ARC_PAD_LB, ARC_PAD_RB, ARC_PAD_LT, ARC_PAD_RT,
    ARC_PAD_BACK, ARC_PAD_START, ARC_PAD_LSTICK, ARC_PAD_RSTICK, ARC_PAD_UP, ARC_PAD_DOWN, ARC_PAD_LEFT, ARC_PAD_RIGHT, ARC_PAD_GUIDE,
    ARC_KEY_COUNT = 256
} arc_key;

ARC_API bool   arc_key_down(arc_key k);       /* held this tick */
ARC_API bool   arc_key_pressed(arc_key k);    /* went down this tick */
ARC_API bool   arc_key_released(arc_key k);   /* went up this tick */
ARC_API arc_v2 arc_mouse(void);               /* pixels, origin top-left */
ARC_API arc_v2 arc_mouse_delta(void);         /* pixels moved this tick */
/* 0.6.7 mouse look: while captured the pointer is hidden and held inside the window, and arc_mouse_delta() keeps
   reporting movement at any edge (arc_mouse() is then an unbounded virtual position: use only its changes). It is
   let go while the window is out of focus and taken back on return; on the web the browser needs a click first, so
   arc_mouse_captured() says whether it is in effect. Call it every frame with what the game wants (cheap). */
ARC_API void     arc_mouse_capture(bool on);
ARC_API bool     arc_mouse_captured(void);
ARC_API float  arc_mouse_wheel(void);         /* wheel steps this tick */
/* 0.10.27 per-frame mouse look: pixels the captured mouse has moved since the current tick began, not yet seen by
   tick(). For draw() only: add pending * sensitivity to the camera's yaw / pitch (not to game state), so a 144 Hz
   screen turns every frame instead of every 60 Hz tick; the next tick still gets the whole movement in
   arc_mouse_delta(), so state, replays and rewinds are unchanged. (0, 0) headless, in replays and when not captured.
   ARC_RIG_FIRST rigs do it themselves with arc_cam_rig.look_pending. */
ARC_API arc_v2 arc_mouse_pending(void);
/* 0.10.27: captured mouse movement arrives raw, without the system's pointer acceleration: Windows raw input, and the
   web where the browser granted pointer lock with unadjustedMovement (Chrome, Edge; --mouse-accel asks for the
   accelerated kind). false on Linux (pointer warping) and headless. */
ARC_API bool   arc_mouse_raw(void);
ARC_API arc_key     arc_key_from_name(const char *name);   /* "A", "SPACE", "LEFT", "MOUSE_LEFT", "PAD_A"... */
ARC_API const char *arc_key_name(arc_key k);
/* 0.10.26: what is printed on that key on this keyboard (the layout's label: "Z" for ARC_KEY_W on a French AZERTY
   keyboard with physical keys, see arc_app.physical_keys), for prompts like "Z Q S D to move". The key's ARC name
   (arc_key_name) where the platform can't tell: headless runs, keys that don't depend on the layout, browsers
   without navigator.keyboard. The text stays valid until the next call. */
ARC_API const char *arc_key_label(arc_key k);
ARC_API void        arc_input_physical_keys(bool on);   /* 0.10.26: switch physical keys on or off (arc_app.physical_keys) */
ARC_API bool        arc_input_physical(void);           /* 0.10.26: letter keys go by position here (always on the web) */
ARC_API arc_key     arc_key_any_pressed(void);    /* a keyboard key that went down this tick (for rebinding), else NONE */
/* A press and release between two ticks still counts: the key is down for one tick. */
ARC_API const char *arc_text_input(void);         /* UTF-8 text typed this tick ("" if none); for name entry, chat */
/* Gamepad: buttons are arc_keys (ARC_PAD_*); sticks and triggers are axes. Sticks -1..1 (+Y down), triggers 0..1. */
typedef enum { ARC_AXIS_LX, ARC_AXIS_LY, ARC_AXIS_RX, ARC_AXIS_RY, ARC_AXIS_LT, ARC_AXIS_RT, ARC_AXIS_COUNT } arc_axis;
ARC_API float  arc_pad_axis(arc_axis a);
ARC_API bool   arc_pad_connected(void);
/* 0.10.5 several pads (couch multiplayer): pad N is a slot that keeps its number while the pad stays connected
   (Windows: the XInput player number, its light; Linux: the order pads were found; web: the browser's gamepad index).
   The ARC_PAD_* keys and arc_pad_axis above read the first connected pad, as before; these read one pad each.
   "Pad N drives player N": see docs/split-screen.md. Recorded in replays (format 3; format 2 replays still play).
   Agents: `pad N connect|disconnect`, `pad N press|release BUTTON`, `pad N axis LX 0.5`. */
#define ARC_MAX_PADS 4
ARC_API int   arc_pad_count(void);                      /* pads connected now */
ARC_API bool  arc_pad_is_connected(int pad);
ARC_API bool  arc_pad_down(int pad, arc_key button);    /* button: ARC_PAD_A .. ARC_PAD_GUIDE */
ARC_API bool  arc_pad_pressed(int pad, arc_key button);
ARC_API bool  arc_pad_released(int pad, arc_key button);
ARC_API float arc_pad_axis_of(int pad, arc_axis a);
ARC_API int   arc_pad_first(void);                      /* the pad the ARC_PAD_* keys and arc_pad_axis read (-1: none) */
/* 0.10.55 The pad the player is using: the last one with a button down or a stick pushed; -1 once the keyboard, mouse or a
   finger is used after it. For button prompts ("press A" or "press E") and for rumble. */
ARC_API int   arc_pad_in_use(void);
/* 0.10.55 Rumble. low: the heavy motor (engines, explosions), high: the light one (shots, clicks), 0..1 each. It fades out by
   itself over `seconds` (at most 10); several at once don't add up, the strongest counts. pad: 0..3, or -1 for the pad in use,
   which is no pad at all while the player is on keyboard and mouse. For a steady hum (an engine) call it every tick with
   0.1 or so. Nothing shakes while the game is paused by ARC, loading, replaying, or in the background.
   A hit: arc_pad_rumble(-1, 0.6f, 0.3f, 0.25f);  a shot: arc_pad_rumble(-1, 0, 0.3f, 0.08f);
   Agents: `pad N rumble LOW HIGH SECONDS`; pads[].rumble_low / rumble_high in the dump. */
ARC_API void  arc_pad_rumble(int pad, float low, float high, float seconds);
ARC_API void  arc_pad_rumble_stop(int pad);             /* -1: every pad */
ARC_API void  arc_set_rumble(float strength);           /* the player's setting: 1 as asked (default), 0 off. Save it with your options */
ARC_API float arc_rumble(void);                         /* the setting */
ARC_API int   arc_pad_any_pressed(arc_key *button);     /* a pad on which a button went down this tick ("press A to join"), -1: none */
/* Touch (web): the first finger drives the mouse and MOUSE_LEFT. True while the last pointer input was a finger
   (no hover between taps), false again once a real mouse moves. */
ARC_API bool   arc_touch_mode(void);
/* Multi-touch (0.10.11): every finger, read in tick() like the keys, recorded and replayed like other input (web and
   Windows touch screens; headless: `touch down ID X Y` / `touch move ID X Y` / `touch up ID`). id is small (0, 1, ...)
   and stays while the finger is down; a lifted finger's id is reused. x, y are window pixels (as the mouse, before
   viewports); start_x, start_y where it went down. A finger lifted this tick is still listed for this tick with
   released set (at its last place), so `pressed` / `released` work like arc_key_pressed / _released, and a tap shorter
   than a tick is still seen for one tick. The first finger still drives the mouse and MOUSE_LEFT. arc_ui buttons
   answer any finger, so a thumb steering elsewhere doesn't block a tap. dump.input lists them. */
#define ARC_TOUCH_MAX 10
typedef struct {
    int   id;
    float x, y;
    float start_x, start_y;
    bool  pressed;     /* went down this tick */
    bool  released;    /* lifted this tick (listed for this tick only) */
} arc_touch;
ARC_API int              arc_touch_count(void);    /* fingers listed this tick (down, or lifted this tick) */
ARC_API const arc_touch *arc_touch_get(int i);     /* NULL past the end; ordered by when they went down */
ARC_API const arc_touch *arc_touch_find(int id);   /* NULL: no such finger this tick */
/* 0.10.96 The on-screen gamepad: a stick that comes up under the left thumb, on the right a second one to look with, and round buttons. It shows the ones your tick() reads and
   nothing else, and they arrive as gamepad 0, so a game that can be played with a gamepad can be played on a phone as it is. A game that knows only the keyboard gets a stick that
   presses W A S D (or the arrows) and a button for SPACE. Taps beside it are still the mouse's. AUTO: on Android, unless a real gamepad is connected or the game looks at the
   fingers itself (arc_touch_get, arc_touch_find). ON works on the web too. Scripts: `touch_pad on|off|auto`, then `touch down ID X Y`. */
enum { ARC_TOUCH_PAD_AUTO, ARC_TOUCH_PAD_OFF, ARC_TOUCH_PAD_ON };
ARC_API void arc_set_touch_pad(int mode);
ARC_API bool arc_touch_pad_shown(void);
ARC_API void arc_touch_pad_label(arc_key pad_button, const char *text);   /* what it says instead of its letter: arc_touch_pad_label(ARC_PAD_RT, "FIRE"); NULL: this one is not shown */

/* ======================================================================== */
/* Tunable variables (agents can list/set them: `vars`, `set name value`)  */
/* ======================================================================== */

/* Register a float the game reads every tick. Returns the pointer you pass in, so:
 *     static float speed; arc_var("player.speed", &speed, 6.0f);   (call in init) */
#define ARC_VARS_MAX 1024   /* 0.10.27 (was 256): past it arc_var prints "ARC warn var table full" and the var is not registered */
ARC_API float *arc_var(const char *name, float *ptr, float initial);
ARC_API bool   arc_var_set(const char *name, float value);
ARC_API float  arc_var_get(const char *name);

/* ======================================================================== */
/* JSON writer (for dump() and tools)                                       */
/* ======================================================================== */

/* Inside dump(), you are already inside an object: write members with the *_k functions.
 *   arc_json_num_k(j, "score", score);
 *   arc_json_arr_k(j, "enemies"); for (...) { arc_json_obj(j); arc_json_num_k(j,"x",e->x); arc_json_end(j); } arc_json_end(j); */
ARC_API void arc_json_obj(arc_json *j);                       /* begin unnamed object (inside array) */
ARC_API void arc_json_arr(arc_json *j);
ARC_API void arc_json_obj_k(arc_json *j, const char *key);
ARC_API void arc_json_arr_k(arc_json *j, const char *key);
ARC_API void arc_json_end(arc_json *j);
ARC_API void arc_json_num(arc_json *j, double v);
ARC_API void arc_json_int(arc_json *j, long long v);
ARC_API void arc_json_str(arc_json *j, const char *s);
ARC_API void arc_json_bool(arc_json *j, bool b);
ARC_API void arc_json_num_k(arc_json *j, const char *key, double v);
ARC_API void arc_json_int_k(arc_json *j, const char *key, long long v);
ARC_API void arc_json_str_k(arc_json *j, const char *key, const char *s);
ARC_API void arc_json_bool_k(arc_json *j, const char *key, bool b);
ARC_API void arc_json_v3_k(arc_json *j, const char *key, arc_v3 v);   /* [x,y,z] */

/* ======================================================================== */
/* Graphics                                                                 */
/* ======================================================================== */

/* Colours: 0xRRGGBB is opaque. Use arc_rgba() for alpha. */
/* An alpha byte of 0 means opaque (so plain 0xRRGGBB works); arc_rgba never returns alpha 0. */
static inline uint32_t arc_rgba(uint32_t rgb, float a) { uint32_t al = (uint32_t)(arc_clampf(a, 0, 1) * 255.0f + 0.5f); return (rgb & 0xFFFFFFu) | ((al ? al : 1u) << 24); }
#define ARC_WHITE 0xFFFFFF
#define ARC_BLACK 0x000000

typedef struct { uint32_t id; } arc_mesh;      /* 0 = none */
typedef struct { uint32_t id; } arc_texture;   /* 0 = none (white) */
typedef struct { uint32_t id; } arc_shader;    /* 0 = none (0.10.52, see custom shaders) */

typedef struct {
    float px, py, pz;      /* position */
    float nx, ny, nz;      /* normal (all zero in every vertex: arc_mesh_create works out smooth normals) */
    uint32_t color;        /* 0xAABBGGRR in memory order R,G,B,A — use arc_vcol(); multiplies the texture */
    float u, v;            /* texture coordinates (0,0 = top left of the texture); ignored without a texture */
} arc_vertex;              /* 36 bytes */
static inline uint32_t arc_vcol(uint32_t rgb) { return 0xFF000000u | ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF); }

/* Upload a mesh to the GPU once; draw it thousands of times per frame (instanced). */
ARC_API arc_mesh arc_mesh_create(const arc_vertex *v, int vcount, const uint32_t *idx, int icount);
ARC_API void     arc_mesh_destroy(arc_mesh m);   /* also destroys a texture the mesh file brought with it */
ARC_API int      arc_mesh_triangles(arc_mesh m);      /* with its parts */
ARC_API int      arc_mesh_vertex_count(arc_mesh m);   /* of this mesh alone (what arc_mesh_update takes) */
/* Skinned mesh: each vertex follows up to 4 joints of an arc_anim skeleton (weights out of 255, summing to 255). */
typedef struct { uint8_t joint[4]; uint8_t weight[4]; } arc_skin_vertex;
ARC_API arc_mesh arc_mesh_create_skinned(const arc_vertex *v, int vcount, const uint32_t *idx, int icount, const arc_skin_vertex *skin);
ARC_API bool     arc_mesh_skinned(arc_mesh m);
/* Replace a mesh's vertices (same count; indices stay). For shapes rebuilt on the CPU: water, cloth,
   procedural terrain. Update before drawing the mesh in a frame: a frame draws every instance with the
   vertices the mesh has when the frame ends. */
ARC_API void     arc_mesh_update(arc_mesh m, const arc_vertex *v, int vcount);
/* 0.10.64 faces: morph targets ("blend shapes", "shape keys"). tools/mesh2arcm.py keeps a model's shapes with their names; each has a
   weight, 0 = off, 1 = all the way, and they add up:
     arc_mesh_set_morph(face, "smile", 0.7f); arc_mesh_set_morph(face, "blink", b);      // any time; the names go for all its parts
   They work with a skeleton too (the shape first, then the bones). Changed faces are mixed on the CPU when drawn (under 0.1 ms for a
   head of 5,000 vertices with ten shapes on), unchanged ones cost nothing. The weights belong to the mesh: characters that share a mesh share its
   expression, so give each speaking one a copy (its own vertices, the same textures): arc_mesh_copy, in init. Levels of detail are
   meshes of their own; far ones rarely need a face. */
ARC_API int         arc_mesh_morph_count(arc_mesh m);
ARC_API const char *arc_mesh_morph_name(arc_mesh m, int i);
ARC_API bool        arc_mesh_set_morph(arc_mesh m, const char *name, float weight);   /* false: no such shape */
ARC_API float       arc_mesh_morph(arc_mesh m, const char *name);                     /* its weight now */
ARC_API bool        arc_mesh_add_morph(arc_mesh m, const char *name, const arc_vertex *shape, int vcount);   /* a shape made in code: all the mesh's vertices as they are at weight 1 (normals all zero: worked out) */
ARC_API arc_mesh    arc_mesh_copy(arc_mesh m);   /* parts, settings and weights too; destroy it like any mesh */
/* A texture drawn on the mesh (with its vertex colours multiplied in). The texture is not owned by the
   mesh unless it came from the mesh file. Pixels with alpha below 0.5 are cut out (leaves, fences). */
ARC_API void        arc_mesh_set_texture(arc_mesh m, arc_texture t);
ARC_API arc_texture arc_mesh_texture(arc_mesh m);
/* Materials (0.6): extra maps and surface settings for a mesh. .arcm files made by mesh2arcm.py carry them from glTF
   (normal, metallic-roughness, occlusion and emissive maps). A mesh without one is shaded exactly as before.
   - normal: tangent-space normal map (OpenGL convention: green = up the texture), sharing the colour texture's u, v.
     No tangents are stored: they are worked out per pixel from positions and texture coordinates.
   - pbr: lit as metal or non-metal with sharp or broad highlights (GGX) and reflections of the environment
     (arc_set_environment, or the sky). metallic 0..1 and roughness 0..1 multiply the map's blue and green.
   - orm: glTF's packed map: R = ambient occlusion (strength `occlusion`), G = roughness, B = metallic.
   - emissive: glows with emissive_rgb (HDR: above 1 blooms) times the emissive map's colour (no map: everywhere).
   The mesh owns maps loaded with it; maps the game sets stay the game's. */
typedef struct {
    arc_texture normal, orm, emissive;   /* {0} = none */
    float normal_scale;                  /* strength of the normal map (1; 0 = 1) */
    bool  pbr;                           /* metal/roughness lighting with highlights and reflections */
    float metallic, roughness;           /* 0..1 factors (with pbr) */
    float occlusion;                     /* 0..1: how much of orm's red darkens ambient light */
    float emissive_rgb[3];               /* glow colour; 0 = none */
    /* 0.8.4 textures that don't visibly repeat (Moonbase Raid's request; all renderers):
       - detail: a second texture multiplied over the colour, colour *= mix(1, 2 * detail, detail_strength), so 50%
         grey changes nothing, darker is dirt, lighter scratches. With detail_scale > 0 it is mapped from world
         position at detail_scale repeats a world unit, on the plane each triangle faces most (floors: x, z; walls:
         x, y or z, y), so it ignores the mesh's UVs and the tile grid; 0 = the mesh's UVs.
       - *_tiling ARC_TILE_HEX: hex tiling (Mikkelsen, JCGT 2022): every hexagonal cell gets a random offset and,
         with *_rotate (0..1; 0 for bricks and other straight lines, 1 for dirt, sand, gravel), a random turn; three
         samples are blended so no seams show, and mip levels follow the untouched UVs. *_contrast 0.5..0.99 keeps
         the blend crisp (0 = 0.75). base_tiling hex-tiles the colour texture (regolith, sand); normal, orm and
         emissive maps keep the plain UVs. Turn (rotate > 0) only textures without baked light and shadow: turned
         cells point their highlights different ways, and craters or pebbles lit from one side look embossed.
       - base_scale (0.8.8) maps the colour texture from world position like the detail (repeats a world unit, on
         the plane each triangle faces most), plain or hex: one texture runs across a grid of tile meshes instead of
         restarting on every tile. Use it with base_tiling hex on floors made of tiles (UVs 0..1 a tile give each
         tile the same cells and a seam at every edge). Hex or world-mapped colour always repeats the texture,
         whatever its own addressing.
       - detail alpha says how much (opaque = all of it), and detail_mask (optional, grey) breaks it into patches: the
         amount is also times clamp((mask - mask_threshold) / mask_softness, 0, 1). The mask is sampled like the
         detail (same plane or UVs, same tiling and turn) at its own mask_scale (0 = detail_scale; with mesh UVs:
         repeats a UV unit, 0 = 1); pick a scale that isn't a simple multiple, so the two never line up. Dirt only in
         patches, and one draw per tile (Moonbase Raid's "dirt overlays" request, part D). */
    arc_texture detail;                  /* {0} = none */
    float detail_scale, detail_strength; /* repeats a world unit (0 = mesh UVs); 0..1 (0 = 1) */
    int   detail_tiling, base_tiling;    /* ARC_TILE_REPEAT (0) or ARC_TILE_HEX */
    float detail_rotate, base_rotate;    /* 0..1 */
    float detail_contrast, base_contrast;
    arc_texture detail_mask;             /* {0} = none */
    float mask_scale, mask_threshold, mask_softness;   /* 0 = detail_scale; 0..1; 0 = 0.12 */
    float base_scale;                    /* 0.8.8: colour texture repeats a world unit (0 = the mesh's UVs) */
    /* 0.9.6 splatting (terrain): with `layers` set (an arc_texture_array of 2-4 ground textures), the mesh's own texture
       is a splat map, its r, g, b, a the weights of layers 0..3 at the mesh's UVs (all zero: layer 0). Each layer is
       mapped from world x, z, repeating layer_scale[i] times a world unit (0 = 1). splat_sharpness 0 blends the
       weights straight; up to 1 uses each layer's alpha as a height, so stones poke through sand and borders get
       crisp (layers without alpha: none of that). The colour texture's tiling and base_scale are not used; the
       detail layer still goes on top. arc_terrain sets all of this up. */
    arc_texture layers;                  /* {0} = no splatting */
    float layer_scale[4];
    float splat_sharpness;
    /* 0.10.71 parallax mapping: the normal map's alpha is a height (opaque = the surface, clear = the deepest), and the texture gets real
       depth as you move past it: mortar sinks in, cobbles stand up and hide what lies behind them. No triangles are added, so outlines and
       corners stay straight. It follows the mesh's UVs (colour, normal, orm, emissive, mesh-UV detail; not base_scale, hex or splatting) and
       fades out by itself where the depth is under a pixel. arc_texture_with_height puts the alpha in. */
    float height_depth;                  /* how deep clear is, in repeats of the texture: 0.03 plaster .. 0.1 deep brick; 0 = flat (most: 0.5) */
    float height_shadow;                 /* 0..1: how dark the relief's own shadows from the sun are; 0 = none (cheaper) */
    bool  splat_cliffs;                  /* 0.10.79 splatting: steep ground takes its layers from the side, so cliffs show no stretched stripes (dearer on them) */
} arc_material;
enum { ARC_TILE_REPEAT = 0, ARC_TILE_HEX = 1 };
ARC_API void arc_mesh_set_material(arc_mesh m, const arc_material *mat);   /* NULL = none (plain shading) */
ARC_API bool arc_mesh_material(arc_mesh m, arc_material *out);             /* false if the mesh has none */
/* 0.10.71 textures for parallax mapping (new textures, yours to destroy; make them in init, from loaded pictures that aren't compressed):
       arc_texture col = arc_texture_load("assets/bricks.png"), hi = arc_texture_load("assets/bricks_height.png");
       arc_material q = { .normal = arc_texture_with_height((arc_texture){ 0 }, hi, 0.06f), .height_depth = 0.06f, .height_shadow = 0.7f };
       arc_mesh_set_texture(wall, col); arc_mesh_set_material(wall, &q);
   arc_texture_with_height: `normal` with `height` (its red: white = the surface, black = the deepest) in its alpha; normal {0} = the normals are worked
   out from the heights at that depth. arc_texture_height_from_color guesses a height map from a colour picture that has none: brighter is higher.
   Right for dark mortar, gaps and cracks, wrong for painted patterns; soften 0..1 smooths grain away (0 = 0.25). */
ARC_API arc_texture arc_texture_with_height(arc_texture normal, arc_texture height, float depth);
ARC_API arc_texture arc_texture_height_from_color(arc_texture color, float soften);
/* 0.10.61 several materials in one model: a mesh can carry further parts, each a whole mesh with its own texture,
   material, shader and opacity. Everything that takes the mesh takes its parts with it: every arc_draw_mesh_* call, poses,
   LODs, static batches, instances, rays, collision, navmeshes, physics, bounds and arc_mesh_destroy.
   arc_mesh_load makes them from an .arcm with parts (mesh2arcm.py writes one part per glTF material that looks different).
   - On/off settings of the mesh (double-sided, shadow, reflections, cutaway) and arc_mesh_set_shader go to every part;
     arc_mesh_set_texture, _material, _opacity, _glow_mask and _texture_array only to the one given. To change one part:
         int g = arc_mesh_find_part(car, "glass");                       // its glTF material's name
         if (g >= 0) arc_mesh_set_opacity(arc_mesh_part(car, g), 0.3f);
   - Every part is a draw call of its own per batch, so keep to a few (each a different surface, not a different colour). */
ARC_API int      arc_mesh_part_count(arc_mesh m);                  /* 1 for an ordinary mesh */
ARC_API arc_mesh arc_mesh_part(arc_mesh m, int i);                 /* 0 is the mesh itself; {0} past the end. Drawing a later part draws it alone */
ARC_API int      arc_mesh_find_part(arc_mesh m, const char *name); /* by name; -1 = none */
ARC_API bool     arc_mesh_add_part(arc_mesh m, arc_mesh part);     /* `part` belongs to m from now on (destroyed with it) */
/* 0..1, 1 = solid (the default). Below 1 every draw of that mesh or part is see-through: sorted, no shadow, no outline;
   it multiplies a draw's own alpha. (arc_draw_instances' resident copies stay solid.) */
ARC_API void     arc_mesh_set_opacity(arc_mesh m, float opacity);
ARC_API float    arc_mesh_opacity(arc_mesh m);

/* Procedural meshes — handy for prototyping with no art. Unit sized, centred on the origin. */
ARC_API arc_mesh arc_mesh_cube(uint32_t rgb);                      /* 1x1x1 */
ARC_API arc_mesh arc_mesh_sphere(uint32_t rgb, int segments);      /* diameter 1 */
ARC_API arc_mesh arc_mesh_cylinder(uint32_t rgb, int segments);    /* diameter 1, height 1 */
ARC_API arc_mesh arc_mesh_cone(uint32_t rgb, int segments);        /* base diameter 1, height 1, tip +Y */
ARC_API arc_mesh arc_mesh_plane(uint32_t rgb, int tiles, uint32_t rgb2); /* 1x1 in XZ, checkerboard of tiles x tiles */
/* Mesh builder: procedural shapes with the triangle winding and normals worked out for you.
 *     arc_mesh_builder *b = arc_mb_begin();
 *     arc_mb_color(b, 0xC8A060); arc_mb_box(b, lo, hi);
 *     arc_v2 vase[] = { {0.3f,0}, {0.5f,0.4f}, {0.2f,1} }; arc_mb_lathe(b, vase, 3, 24, true);
 *     arc_mesh m = arc_mb_finish(b, 0, 0);      // flat shading; 60 = smooth across edges gentler than 60 degrees
 * Triangles and quads are counter-clockwise seen from their front. arc_mb_transform places what follows (a mirroring
 * transform keeps faces pointing out). Lathe profiles are (radius, height) going upward, spun round +Y; extrude
 * outlines are (x, z) in either direction. Texture coordinates come along (lathe: u around, v down the profile). */
typedef struct arc_mesh_builder arc_mesh_builder;
enum { ARC_MB_OUTWARD = 1 };    /* finish: turn every triangle to face away from the shape's centre (closed solids) */
ARC_API arc_mesh_builder *arc_mb_begin(void);
ARC_API void arc_mb_color(arc_mesh_builder *b, uint32_t rgb);          /* for the triangles that follow */
ARC_API void arc_mb_transform(arc_mesh_builder *b, arc_m4 m);
ARC_API void arc_mb_reset_transform(arc_mesh_builder *b);
ARC_API void arc_mb_tri(arc_mesh_builder *b, arc_v3 a, arc_v3 c, arc_v3 d);
ARC_API void arc_mb_quad(arc_mesh_builder *b, arc_v3 a, arc_v3 c, arc_v3 d, arc_v3 e);
ARC_API void arc_mb_box(arc_mesh_builder *b, arc_v3 lo, arc_v3 hi);
ARC_API void arc_mb_lathe(arc_mesh_builder *b, const arc_v2 *profile, int count, int segments, bool caps);
ARC_API void arc_mb_extrude(arc_mesh_builder *b, const arc_v2 *outline, int count, float y0, float y1, bool caps);
ARC_API int  arc_mb_vertex_count(const arc_mesh_builder *b);
ARC_API arc_mesh arc_mb_finish(arc_mesh_builder *b, float smooth_degrees, int flags);   /* frees the builder */
/* Load an .arcm file (see tools/mesh2arcm.py, which converts GLB/glTF/OBJ). Returns {0} on failure.
   Version 2 files can carry a texture (loaded smooth, mipmapped and repeating) and a skin. */
ARC_API arc_mesh arc_mesh_load(const char *path);    /* also reads AXE .axm (AXM2) files */
ARC_API arc_mesh arc_mesh_from_memory(const uint8_t *data, size_t size);
/* Draw both sides of every triangle (for models with mixed winding, open shells, foliage).
   .axm files load double-sided, matching how AXE drew them. */
ARC_API void     arc_mesh_set_double_sided(arc_mesh m, bool on);
/* bounding box of a mesh in model space */
ARC_API void     arc_mesh_bounds(arc_mesh m, arc_v3 *lo, arc_v3 *hi);

/* Textures (RGBA8). Used by 2D sprites, text and meshes. */
ARC_API arc_texture arc_texture_create(int w, int h, const uint8_t *rgba, bool smooth);
ARC_API void        arc_texture_update(arc_texture t, const uint8_t *rgba);
ARC_API arc_texture arc_texture_load(const char *path);   /* .png (non-interlaced 8-bit), .qoi or baseline .jpg; sharp pixels */
/* Options for textures, mostly for meshes: SMOOTH = bilinear filtering; REPEAT = texture coordinates outside
   0..1 tile (ground, walls); MIPMAPS = smaller copies for distant or slanted surfaces (no shimmer). */
enum { ARC_TEX_SMOOTH = 1, ARC_TEX_REPEAT = 2, ARC_TEX_MIPMAPS = 4, ARC_TEX_MESH = 7 /* all three */ };
/* 0.8.2: the largest side of a mipmapped texture (every mesh texture and material map, and ARC_TEX_MIPMAPS loads)
   when loaded from now on; 0 = no cap (default). Trades 3D texture detail for start time, upload and GPU memory without
   re-converting assets. Compressed .arct files skip their bigger levels (free); PNG/JPEG are halved after decoding (the
   decode itself costs the same). 2D textures, fonts and render targets are never capped. Also --texture-max-size N. */
ARC_API void arc_set_texture_max_size(int px);
ARC_API int  arc_texture_max_size(void);
ARC_API arc_texture arc_texture_create_ex(int w, int h, const uint8_t *rgba, int flags);
/* 0.9.6 a texture array for splatting (arc_material.layers): textures of the same size (RGBA, not compressed or
   still loading), copied in (the originals can be destroyed). Mipmapped, smooth and repeating. Not drawable as a
   texture of its own. {0} on a bad set (logged). arc_texture_destroy frees it. 0.9.9: up to 64 layers (splatting
   uses the first 4), and a mesh can take its colour from one per draw (arc_mesh_set_texture_array): one mesh and one
   draw call for floor tiles in 30 different looks. Each layer uses a texture slot of its own (1024 in all). */
#define ARC_TEXTURE_ARRAY_MAX 64
ARC_API arc_texture arc_texture_array(const arc_texture *layers, int n);
ARC_API arc_texture arc_texture_load_ex(const char *path, int flags);
/* Images on the CPU (RGBA8, top row first). Results are malloc'd: free() them. */
ARC_API uint8_t    *arc_image_load(const char *path, int *w, int *h);
ARC_API uint8_t    *arc_image_decode(const uint8_t *data, size_t size, int *w, int *h);   /* PNG, QOI or baseline JPEG bytes (or .arct: its first level) */
ARC_API bool        arc_image_save_png(const char *path, const uint8_t *rgba, int w, int h);   /* RGBA if any pixel has alpha < 255, else RGB */
ARC_API bool        arc_image_save_jpeg(const char *path, const uint8_t *rgba, int w, int h, int quality);   /* baseline 4:2:0; quality 1..100 (0 = 90) */
ARC_API uint8_t    *arc_image_encode_jpeg(const uint8_t *rgba, int w, int h, int quality, size_t *size);   /* 0.10.88 the same in memory, for arc_save; arc_image_decode reads it. free() it */
ARC_API void        arc_texture_size(arc_texture t, int *w, int *h);
/* Grime overlays (0.8.4): turn a dirt photo into a see-through overlay whose alpha says where the dirt is, in ragged
   islands that fade out at the edges, for arc_draw_stamps (or arc_material.detail). Per pixel of the output:
     - a crop of the source (a seeded square, `crop` of its shorter side: the dirt's scale), resized to size x size;
     - dirt amount = how far the pixel's brightness is from the crop's mean, over 2 standard deviations (0..1);
       darker than the mean is grime (colour times `darken`), lighter is a scratch (kept pale);
     - breakup mask = ramp((fbm - threshold) / softness) of value noise `mask_cells` across, OR-ed (max) with
       `second` times a second, unrelated mask;
     - edge fade = 1 inside, smoothstep to 0 at the circle that touches the edges, over `edge` of the radius.
   alpha = amount x mask x fade. tools/grime.py makes the same files offline (same numbers, give or take a level). */
typedef struct {
    int      size;          /* output width and height (0 = 512) */
    float    crop;          /* 0..1 of the source's shorter side (0 = 1) */
    float    threshold;     /* mask threshold 0..1 (0 = 0.45) */
    float    softness;      /* its ramp width (0 = 0.12) */
    float    mask_cells;    /* noise features across the image (0 = 4) */
    int      octaves;       /* fbm octaves (0 = 5) */
    float    second;        /* 0..1: a second, fainter mask OR-ed in (0 = none) */
    float    edge;          /* edge fade, part of the radius (0 = 0.35; negative = no fade) */
    float    darken;        /* grime colour multiplier (0 = 0.6) */
    uint32_t seed;          /* crop position and masks */
} arc_breakup;
ARC_API uint8_t    *arc_image_breakup(const uint8_t *rgba, int w, int h, const arc_breakup *b);   /* size x size RGBA, free() it; NULL b = defaults */
ARC_API arc_texture arc_texture_breakup(const char *path, const arc_breakup *b);   /* loads the image, makes the overlay, uploads it (mipmapped, smooth, repeating) */
/* 0.9.9 image operations, in place on RGBA pixels (from arc_image_load or arc_image_decode), to make variants at load time
   instead of offline (then arc_texture_create). Alpha is kept. Deterministic: the same pixels on every platform.
   - multiply: colour = mix(colour, colour x rgb, amount) (amount 0..1; rgb 0x808080 at 1 halves it).
   - overlay: `src` (sw x sh, its alpha x opacity is how much shows) blended onto the image with `mode`, stretched
     over the whole image (bilinear), or with `tile` repeated at its own size from the top-left.
   - noise: brightness x (1 + amount x (2n - 1)), n = fbm value noise with `cells` features across (whole numbers
     wrap, so a texture that tiles still tiles), `octaves` (0 = 4).
   - char: burnt, as arc_mesh_style.charred but baked: darkened, soot mottling and a few bright scratches (amount
     0..1); what tools/char_glb.py-style scripts did offline. */
enum { ARC_IMAGE_NORMAL = 0, ARC_IMAGE_MULTIPLY, ARC_IMAGE_SCREEN, ARC_IMAGE_OVERLAY, ARC_IMAGE_ADD };
ARC_API void arc_image_multiply(uint8_t *rgba, int w, int h, uint32_t rgb, float amount);
ARC_API void arc_image_overlay(uint8_t *rgba, int w, int h, const uint8_t *src, int sw, int sh, int mode, float opacity, bool tile);
ARC_API void arc_image_noise(uint8_t *rgba, int w, int h, float cells, int octaves, float amount, uint32_t seed);
ARC_API void arc_image_char(uint8_t *rgba, int w, int h, float amount, uint32_t seed);
/* Compressed textures (0.7.1). .arct files made by tools/texcompress.py (and the textures inside .arcm meshes made with
   mesh2arcm.py --compress, or recompressed with texcompress.py --arcm) hold GPU block formats with their mip levels:
   BC1 (RGB, or RGB with cut-out alpha; 4 bits a texel), BC3 (RGBA; 8 bits), BC5 (two channels, for normal maps: Z is
   rebuilt; 8 bits), BC7 (RGBA, best quality; 8 bits). The usual loaders take them (arc_texture_load(_ex), arc_mesh_load,
   packs, hot reload) and send them to the GPU as they are: 4-8 times less GPU memory than RGBA8 and no image decoding at
   load. Where the GPU cannot take a format (and always in the software renderer, or with --no-compressed-textures)
   ARC decodes them to RGBA8 at load instead, so they draw the same everywhere. A texture's mip levels are used only
   with ARC_TEX_MIPMAPS (mesh textures have it). arc_texture_update on a compressed texture turns it into RGBA8. */
enum { ARC_TEXFMT_RGBA8 = 0, ARC_TEXFMT_BC1 = 1, ARC_TEXFMT_BC3 = 3, ARC_TEXFMT_BC4 = 4, ARC_TEXFMT_BC5 = 5, ARC_TEXFMT_BC7 = 7,
       ARC_TEXFMT_ASTC4 = 8 };   /* 0.10.22: ASTC 4x4 (phones; .arct version 3, written by texcompress.py --astc) */
ARC_API arc_texture arc_texture_from_memory(const uint8_t *data, size_t size, int flags);   /* PNG, QOI, JPEG or .arct bytes */
ARC_API int         arc_texture_format(arc_texture t);         /* as stored on the GPU: ARC_TEXFMT_BC* if uploaded compressed */
ARC_API bool        arc_texture_format_supported(int fmt);     /* this GPU takes fmt as it is (never in the software renderer) */

/* 3D camera for this frame. Call before arc_draw_mesh. */
typedef struct {
    arc_v3 eye, target, up;   /* up defaults to +Y if zero */
    float fov_y;              /* radians; 0 = orthographic */
    float ortho_height;       /* world units visible vertically when orthographic */
    float znear, zfar;        /* defaults 0.1, 500 */
} arc_camera;
/* 0.7.2 reversed-Z (arc_app.depth_mode, chosen at start). STANDARD: the classic depth buffer (near 0, far 1; 24-bit
   on the GPU), which runs out of precision far away: two surfaces a few centimetres apart flicker (z-fight) at a few
   hundred metres with a small znear. REVERSED: near 1, far 0 in a 32-bit float depth buffer: the float's precision
   near 0 cancels the projection's loss with distance, so surfaces 1 cm apart stay apart at 2 km with znear 0.05.
   REVERSED_INFINITE: the same with no far clip plane for perspective cameras (zfar still bounds arc_sphere_visible
   and arc_aabb_visible). The picture is otherwise the same: every depth feature (ARC_DEPTH_* styles, x-ray,
   depth_pull, line depth push, soft particles, ssao, decals, sky, render targets) follows; shadow maps keep their own
   standard depth. Where the GPU can't give a 0..1 clip range (WebGL2 without EXT_clip_control, GL without 4.5 /
   ARB_clip_control, D3D11 under Wine) ARC still draws reversed with float depth, but the gain is smaller (about 10x
   instead of 1000x; ARC logs it). arc_view_proj, arc_camera_view_proj and the screen helpers keep the standard
   matrix in every mode. The software renderer stores float depth in both modes. */
enum { ARC_DEPTH_STANDARD = 0, ARC_DEPTH_REVERSED = 1, ARC_DEPTH_REVERSED_INFINITE = 2 };
ARC_API int  arc_depth_mode(void);           /* the mode in effect (ARC_DEPTH_STANDARD / _REVERSED / _REVERSED_INFINITE) */
ARC_API bool arc_depth_precise(void);        /* reversed with a float buffer and a 0..1 clip range: the full precision gain */
/* Replace the game's screen camera while drawing (NULL = the game's own again); render targets are untouched.
   Used by the `camera` agent command so screenshot scripts can frame any game. */
ARC_API void arc_set_camera_override(const arc_camera *c);
/* Hide all 2D drawing on the screen (HUD, text, UI, FPS overlay) - for page art and trailers. The `hud off` / `hud on`
   agent commands and --no-hud do the same. 2D drawn into render targets is kept (it may be part of the 3D world). */
ARC_API void arc_set_hud_hidden(bool hidden);
ARC_API bool arc_hud_hidden(void);
ARC_API void   arc_set_camera(const arc_camera *c);
ARC_API arc_m4 arc_view_proj(void);
/* Lighting (per pixel): one directional light + ambient, optional rim light, linear or exponential fog. */
ARC_API void   arc_set_light(arc_v3 dir_to_light, uint32_t light_rgb, uint32_t ambient_rgb);
/* 0.10.44 linear light: off by default (every picture as before). On, the light on meshes is added up the way real light
   adds up instead of in screen colours: shading falls off more gently round a curve, two lights together no longer
   burn out so soon, and shiny (pbr) highlights and reflections look more like metal. Colours are given as before
   (0xRRGGBB as you see it), and a white light straight on, or ambient alone, gives the same colour either way; what
   changes is everything in between. ssao, exposure, bloom and the tonemap then work in linear light too; the tonemap
   gives stronger colours and deeper darks. A scene tuned without it needs a second look: exposure 1.2 to 1.35 and
   contrast 0 bring dark ground back, a point light's edge reaches further (shorten its range), and dark glossy things
   show more sky (arc_set_environment with a lower intensity). Unlit meshes, sky, water, lines, particles, fog and 2D
   are lit as before. Kept until changed: call it from init(), before adding lights; like arc_set_light, the last
   setting in a pass counts for all of it. Try it on any build: --linear-light, or the command `linear on|off`. */
ARC_API void   arc_set_linear_light(bool on);
ARC_API bool   arc_linear_light(void);
ARC_API void   arc_set_fog(uint32_t rgb, float start, float end);   /* linear; end <= start disables */
ARC_API void   arc_set_fog_exp(uint32_t rgb, float density);         /* exponential-squared: 1 - exp(-(density*d)^2); 0 disables */
/* 0.10.54 haze: air that catches the light. Sunbeams through windows, trees and doorways, cones under spot lamps, a glow round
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
   1120 x 630, so give headless runs a small --size and draw only the frames you look at. */
typedef struct {
    float density;            /* how much light a unit of air scatters (and hides); 0 = no haze */
    uint32_t rgb;             /* the air's own colour; 0 = white: the light's colours as they are */
    float height, falloff;    /* full density up to `height` (world y), thinning by e every `falloff` units above it; falloff 0 = even everywhere */
    float sun, lamps, ambient;   /* how strongly each lights the air: 0 = 1, negative = not at all */
    float forward;            /* 0..0.9: how much brighter it is looking toward a light; 0 = 0.5, negative = the same from every side */
    float distance;           /* how far from the camera the haze is worked out; 0 = 40 units. Farther haze does not count */
    int   steps;              /* 8..64; 0 = 32. Fewer: faster, thin beams get softer */
    float noise;              /* 0..1: patchy, like drifting smoke */
    float noise_scale;        /* patches a unit; 0 = 0.5 */
    arc_v3 wind;              /* how the patches drift, units a second */
} arc_haze;
ARC_API void   arc_set_haze(const arc_haze *h);
/* sky: the screen's background becomes a gradient by view direction, from horizon (level) to top (straight up)
   and to below (straight down). Linear in the view ray's height. Use the fog colour as the horizon so distant
   things fade into the sky. Replaces the clear colour for the screen (not render targets). */
ARC_API void   arc_set_sky(uint32_t top_rgb, uint32_t horizon_rgb);            /* below the horizon = horizon */
ARC_API void   arc_set_sky_ex(uint32_t top_rgb, uint32_t horizon_rgb, uint32_t below_rgb);
ARC_API void   arc_sky_off(void);
/* 0.10.76 a whole sky from the time of day: sun, moon, stars, drifting clouds, and the light that goes with them.
       static arc_day day = { .hour = 9, .clouds = 0.4f };
       day.hour += arc_dt() * 24 / 600;             // tick(): a day in ten minutes; or leave it out: always nine
       arc_set_day(&day);                           // draw() (or init(), if it never changes)
   It calls arc_set_sky and arc_set_light (sunlight by day, moonlight by night, the ambient light), and arc_set_fog_exp in the horizon's colour
   if .fog is set, so shadows, haze, reflections, water and light grids follow. Anything set after it wins; arc_set_sky or arc_sky_off ends it.
   The hour belongs to the game: save it, send it, set it. Nothing here keeps time of its own but the clouds' drift and the stars' twinkle
   (arc_time). Everything 0 is a clear day at midnight. The sun is 3 times as bright as white, for arc_post's bloom.
   Lamps: arc_day_now(&day).night goes from 0 to 1 at dusk. Every renderer, on screens, viewports and mirrors, as arc_set_sky. */
typedef struct {
    float hour;               /* 0..24 (past either end it goes round): sunrise 6, noon 12, sunset 18 */
    float noon_height;        /* how high the sun stands at noon, degrees: 0 = 55; 30 a winter in the north, 85 the tropics */
    float turn;               /* degrees round the vertical: 0 = the sun rises at +x, sets at -x and stands toward -z at noon */
    float clouds;             /* 0 clear .. 0.4 some .. 0.7 many .. 1 overcast: also dims the sun, greys the sky and softens the light */
    float cloud_scale;        /* 0 = 1; 2 = smaller, more of them */
    arc_v2 wind;              /* how the clouds drift (x, z); {0, 0} = a slow drift, (0.02, 0.01). (0.2, 0) is a gale */
    float moon;               /* its phase: 0 full, 0.5 half, 1 new. It stands opposite the sun, so it is up all night */
    float stars;              /* 0 = 1; 2 brighter; negative = none */
    float fog;                /* arc_set_fog_exp's density, 0.002 a distant haze; 0 = the fog is left alone */
    float sun, ambient, night;   /* brightness of the sunlight, the ambient light, and all light at night: 0 = 1 (night 2 = easier to play in) */
} arc_day;
typedef struct {
    arc_v3 sun_dir, moon_dir; /* toward them; y below 0 = set */
    arc_v3 light_dir;         /* where the light comes from now: the sun or the moon, never lower than 6 degrees */
    uint32_t light, ambient;  /* what arc_set_light gets */
    uint32_t top, horizon, below, fog;
    float night;              /* 0 by day .. 1 at night, changing while the sun sets and rises: street lamps, windows, crickets */
} arc_day_look;
ARC_API void         arc_set_day(const arc_day *d);
ARC_API arc_day_look arc_day_now(const arc_day *d);   /* the same numbers without setting anything */
typedef struct { uint32_t id; } arc_terrain;
/* 0.10.77 wet and white surfaces: 0..1 each. Wet ones darken and shine, and level ground gets puddles that mirror the sky; snow settles on what
   faces up, thinly at first, then on slopes too. On every lit solid mesh and terrain, by its place in the world, for the screen, viewports and
   mirrors; kept until changed. arc_weather_draw does this for you. Not on see-through and unlit meshes; animated ones get wet but not white. */
ARC_API void arc_set_wet_snow(float wet, float snow);
ARC_API void arc_mesh_set_weather(arc_mesh m, bool on);   /* false: this mesh stays dry (indoor levels, things under a roof, a held gun) */
/* 0.10.78 wind: plants (arc_plant_make, arc_flora) and any mesh told to sway bend with it, in gusts that travel over the ground, shadows too.
   arc_weather_draw sets it from its own wind; without weather call arc_set_wind when it changes (until then a light breeze blows). */
ARC_API void   arc_set_wind(float turn, float speed);     /* where it blows to, degrees: 0 = +x, 90 = +z; metres a second: 0 still, 2 a breeze, 12 a storm */
ARC_API arc_v3 arc_wind(void);                            /* metres a second: drift smoke, flags and leaves with it */
/* A mesh of your own that sways: an upright one standing on its origin (y = 0). lean: how far a storm moves its top, as a share of its height
   (grass 0.5, bush 0.15, tree 0.06); flutter: small quick movement (leaves 0.01), not on vertices whose colour has an alpha of 0.75 or less (trunks);
   pushed: arc_push_plants bends it. All 0 = still. LOD meshes need it too. Not in static batches, arc_draw_instances and skinned meshes. */
ARC_API void   arc_mesh_set_sway(arc_mesh m, float lean, float flutter, bool pushed);
ARC_API void   arc_push_plants(arc_v3 at, float radius);  /* from draw(), up to 8 a frame: grass and bushes bend away from here (a player's feet, a landing craft) */
/* 0.10.77 weather: clouds, rain with splashes, snow, wind, fog, lightning with thunder, the sounds, wet and white ground.
       static arc_weather w;                                        // all 0: a clear day
       arc_weather_change(&w, ARC_WEATHER_STORM, 20);               // turns into a storm over 20 seconds (0 = at once)
       arc_weather_tick(&w);                                        // tick()
       arc_weather_draw(&w, &day);                                  // draw(), after arc_set_camera, instead of arc_set_day (NULL: leaves sky and light alone)
   The ground gets wet as it rains and dries afterwards; snow builds up and melts. All of it is in the struct: save it with the game's state, and it
   is the same on every machine (lightning too). Give it a terrain and/or floor_y so drops stop where they land, and up to 8 dry boxes for houses,
   tunnels and porches: no rain falls in them, nothing in them gets wet, and it sounds muffled when the camera is inside. */
typedef enum { ARC_WEATHER_CLEAR, ARC_WEATHER_CLOUDY, ARC_WEATHER_OVERCAST, ARC_WEATHER_FOG, ARC_WEATHER_DRIZZLE, ARC_WEATHER_RAIN, ARC_WEATHER_STORM,
               ARC_WEATHER_SNOW, ARC_WEATHER_BLIZZARD, ARC_WEATHER_COUNT } arc_weather_kind;
typedef struct {
    float clouds, rain, snow; /* 0..1 */
    float wind;               /* metres a second: 2 a breeze, 12 a storm */
    float fog;                /* arc_set_fog_exp's density (arc_day's counts if it is thicker) */
    float lightning;          /* 0..1: 1 = a flash every ten seconds or so */
} arc_weather_look;
typedef struct { arc_v3 lo, hi; } arc_weather_box;
typedef struct {
    arc_weather_look now, to; /* set them yourself for a weather of your own; `now` moves to `to` while `left` runs out */
    float left;
    float wind_turn;          /* where the wind blows to, degrees: 0 = +x, 90 = +z */
    float wet, white;         /* the ground, 0..1: moved by arc_weather_tick */
    float speed;              /* how fast it gets wet, dries, whitens and melts: 0 = 1 (about 25 s to wet, 90 to dry, 60 to whiten, 100 to melt) */
    float volume;             /* of the sounds (ARC_BUS_SFX): 0 = 1, negative = silent */
    float flash;              /* brightness of the lightning: 0 = 1, negative = none (offer it: flashes can harm players with epilepsy) */
    arc_terrain terrain;      /* drops stop on it ({0} = none) */
    float floor_y;            /* without a terrain: drops stop at this height */
    bool water; float water_y; /* a lake or sea at this height: drops stop on it, and what is under it gets no puddles or snow */
    arc_weather_box dry[8]; int dry_count;
    int max_drops;            /* most drops or flakes at a time; 0 = 2500 (phones: 800) */
    double time; float strike_age, next_strike, strike_dir, strike_far; uint32_t seed; int strikes, thunders;   /* its own; leave them */
} arc_weather;
ARC_API arc_weather_look arc_weather_preset(arc_weather_kind k);
ARC_API void  arc_weather_change(arc_weather *w, arc_weather_kind k, float seconds);
ARC_API void  arc_weather_tick(arc_weather *w);
ARC_API void  arc_weather_draw(const arc_weather *w, const arc_day *day);
ARC_API float arc_weather_flash(const arc_weather *w);   /* 0..1: how bright a lightning flash is now (light a room through its windows) */
/* billboards: camera-facing pictures and text placed in the 3D world. They are depth tested (walls in front
   hide them), unlit and see-through, sorted with particles. Sizes are world units, or screen pixels with
   ARC_BB_PIXELS (same size at any distance). pos is the centre, or the bottom middle with ARC_BB_BOTTOM.
   ARC_BB_UPRIGHT turns only around the vertical (trees, signs, people); ARC_BB_ADDITIVE adds light (glows). */
enum { ARC_BB_PIXELS = 1, ARC_BB_BOTTOM = 2, ARC_BB_UPRIGHT = 4, ARC_BB_ADDITIVE = 8 };
ARC_API void   arc_draw_billboard(arc_texture tex, arc_v3 pos, float w, float h, uint32_t tint, int flags);   /* tex {0} = a soft round dot */
ARC_API void   arc_draw_billboard_ex(arc_texture tex, arc_v3 pos, float w, float h, uint32_t tint, float alpha, float glow, int flags);
/* text: height = one line (world units, or pixels with ARC_BB_PIXELS). bg_argb: 0 = none, else a box behind it
   (0xE0FFFFFF = a white speech bubble). Lines split at '\n'. Each different text becomes a small cached texture. */
ARC_API void   arc_draw_billboard_text(arc_v3 pos, float height, uint32_t rgb, uint32_t bg_argb, int flags, const char *text);
/* Rim light: brightens edges that face away from the camera, so models stand out from the ground.
   power shapes the rim (2 = wide, 4 = thin); rgb 0 turns it off. */
ARC_API void   arc_set_rim(uint32_t rgb, float power);
/* What shiny (pbr) materials reflect: a gradient from straight up (top) through the horizon to straight down.
   Default: the sky when it is on, else a dim version of the ambient and light colours. intensity 0 turns
   reflections off; arc_set_environment(0, 0, 0, -1) goes back to the default. */
ARC_API void   arc_set_environment(uint32_t top_rgb, uint32_t horizon_rgb, uint32_t below_rgb, float intensity);
/* 0.10.45 environment maps: shiny (pbr) materials reflect a real picture instead of that gradient, sharp on smooth
   surfaces and blurred by roughness, and (ambient > 0) every lit mesh can take its ambient light from it: blue from the
   sky above, warm from the ground below. Best with arc_set_linear_light. The map is made once, from:
   - a panorama (2:1, all round and top to bottom; the middle looks to -z): .hdr keeps the brightness of lamps and sky
     (up to 16 x white), .png / .jpg / .qoi stop at white. Rendered or photographed, or from an image generator;
   - a captured room: arc_environment_capture from draw(), below.
   size: 64..512 a side for the mirror-smooth level (0 = 256; 512 only for big mirrors); making one takes a fraction of
   a second, so make them while loading. Free with arc_texture_destroy. Water keeps the gradient. */
typedef struct {
    arc_texture map;                     /* from arc_environment_load, _from_image or _capture; {0} = none */
    float intensity;                     /* brightness (0 = 1) */
    float ambient;                       /* 0..1: how much of the ambient light comes from the map instead of arc_set_light's */
    float turn;                          /* radians round y (as arc_draw_sky_image's) */
    arc_v3 center, box_min, box_max;     /* a room: where it was captured and its walls, so reflections line up with them
                                            (a box of no size = far away, as a sky) */
} arc_environment;
ARC_API arc_texture arc_environment_load(const char *path, int size);
ARC_API arc_texture arc_environment_from_image(const uint8_t *rgba, int w, int h, int size);
/* Captures what `scene` draws, seen all round from pos, into map ({0} = a new one; returned) when this frame has been
   drawn. Call it from draw(), after the lights: once when a level starts, or when a door opens or a lamp goes out, not
   every frame (it draws the scene 6 times). scene(user) should draw only what the room is made of, without setting a
   camera; the sky colours show where it draws nothing. At most 4 a frame. */
ARC_API arc_texture arc_environment_capture(arc_texture map, arc_v3 pos, int size, void (*scene)(void *user), void *user);
ARC_API bool   arc_environment_capturing(void);   /* true while scene() is being called for a capture */
ARC_API void   arc_set_environment_map(const arc_environment *e);   /* NULL = off (the gradient again). Kept until changed */
/* The panorama as the background, behind everything (call it after arc_set_camera). The texture is an ordinary one:
   arc_texture_load_ex(path, ARC_TEX_SMOOTH); .hdr pictures load too, clipped at white. */
ARC_API void   arc_draw_sky_image(arc_texture panorama, float turn);
/* 0.10.46 bounced light. A light grid fills a box with evenly spaced probes that know the light arriving there from every
   side: the sky through a window, sunlight and lamplight off walls and floors (coloured by them, several bounces), and
   glowing meshes. Inside the box it takes the place of arc_set_light's flat ambient colour on every lit mesh, moving ones
   too, so corners and rooms without a lamp get dark by themselves. Best with arc_set_linear_light.
     G.grid = arc_light_grid_create(&(arc_light_grid_desc){ .min = { -10, 0, -10 }, .max = { 10, 4, 10 }, .spacing = 1.5f });   (init)
     if (!G.baked) { arc_light_grid_bake(G.grid, draw_level, NULL); G.baked = true; }     (draw, after the lights)
     arc_set_light_grid(G.grid, 1);
   A bake works out where the light goes by tracing rays through the level's triangles on the CPU, so every renderer shows the
   same. It holds the lights as they were: bake again when a big lamp or a wall changes; small moving lights still
   light things directly as always. arc_light_grid_save / _load keep a finished one as a file in assets (on the web, prefer
   that to baking there). At most 4096 probes a grid (the spacing grows to fit) and 16 grids. */
typedef struct { uint32_t id; } arc_light_grid;
typedef struct {
    arc_v3 min, max;     /* the box: the level's inside, floor to ceiling */
    float spacing;       /* between probes, world units (0 = 2): about half a room's height; smaller costs more to bake */
    int   rays;          /* a probe, 32..4096 (0 = 1024): more for small bright windows and lamps (blotches), fewer bake faster */
    int   bounces;       /* 1..8 (0 = 3) */
    float bake_ms;       /* 0: a bake finishes at once, on every core (a short stop: load screens); else it works this many
                            milliseconds a frame, the grid showing what it had until it is done (headless: always at once) */
} arc_light_grid_desc;
ARC_API arc_light_grid arc_light_grid_create(const arc_light_grid_desc *d);
/* Bakes what scene(user) draws (solid meshes that stay put; nothing of it is shown) with the sun, the lamps added so far this
   frame (and by scene itself) and the sky: the environment map, else the sky gradient, else the ambient colour. From draw(). */
ARC_API bool arc_light_grid_bake(arc_light_grid g, void (*scene)(void *user), void *user);
ARC_API bool arc_light_grid_ready(arc_light_grid g);                  /* baked or loaded, and no bake still at work */
ARC_API void arc_set_light_grid(arc_light_grid g, float intensity);   /* {0} = none. intensity 0 = 1. Kept until changed */
ARC_API bool arc_light_grid_save(arc_light_grid g, const char *path);
ARC_API arc_light_grid arc_light_grid_load(const char *path);
ARC_API void arc_light_grid_destroy(arc_light_grid g);
ARC_API void arc_draw_light_grid(arc_light_grid g, float size);       /* debug: a ball a probe, in its light; red = inside a wall */
/* Point and spot lights (0.6). Added each frame like drawing: call them from draw() (they light the pass being
   drawn and every pass after it this frame). 0.9.5: up to 256 a frame (tiled: each pixel only pays for the lights
   that reach it; up to 64 may overlap one 16th x 9th of the screen, the strongest near the camera winning there),
   and up to 4 of them may cast shadows (the _ex forms with ARC_LIGHT_SHADOW). intensity multiplies rgb (above 1 for bright lights with post bloom); the light fades
   smoothly to nothing at `range`. Spots point along `dir`, full strength inside `inner` and none outside `outer`
   (half-angles in radians, e.g. 0.3 and 0.5). Unlit meshes ignore them. */
#define ARC_MAX_LIGHTS 256            /* per frame (0.9.5; was 16 per pass) */
#define ARC_MAX_SHADOW_LIGHTS 4       /* lights casting shadows per frame */
ARC_API void   arc_light_point(arc_v3 pos, uint32_t rgb, float intensity, float range);
ARC_API void   arc_light_spot(arc_v3 pos, arc_v3 dir, uint32_t rgb, float intensity, float range, float inner, float outer);
ARC_API int    arc_light_count(void);   /* lights added so far this frame */
/* 0.9.5: the same with flags. ARC_LIGHT_SHADOW: solid meshes (those that cast sun shadows) cast shadows from this
   light, in every pass after it except mirror reflections. The first 4 a frame get them (the rest light without
   shadows; one log line). A point light renders the scene 6 times per pass, a spot once: keep shadowed lights few,
   and ranges short. Spot shadows reach at most 72 degrees from the spot's direction. */
#define ARC_LIGHT_SHADOW 1
/* 0.10.47: how the lights added from here on fade (kept until changed; off by default). Off: gently, down to nothing at
   the range, whatever the size of it. On: as real lamps do, with the square of the distance: intensity is the brightness on
   a surface 1 unit away, a quarter of it at 2, a sixteenth at 4; the range only says where it is cut off (smoothly).
   So: bright next to the lamp, dim further out. Use higher intensities (about range^2 / 6 times the old one looks alike
   halfway out), with tonemap, bloom and arc_set_linear_light. */
ARC_API void   arc_set_real_falloff(bool on);
ARC_API void   arc_light_point_ex(arc_v3 pos, uint32_t rgb, float intensity, float range, int flags);
ARC_API void   arc_light_spot_ex(arc_v3 pos, arc_v3 dir, uint32_t rgb, float intensity, float range, float inner, float outer, int flags);
ARC_API void   arc_set_light_shadow_resolution(int res);   /* each face's size: 128, 256, 512 (default) or 1024 */
ARC_API int    arc_light_shadow_count(void);               /* shadowed lights so far this frame */
/* Shadows from the directional light: solid meshes cast them onto everything lit, inside a box of `radius`
   around `center` (usually what the camera looks at; the box follows it without shimmering). resolution: the
   shadow map's size (2048 default; 0 = default). radius 0 turns shadows off. strength: how much of the direct
   light a shadow takes away (1 = all; 0.6 keeps some). Meshes can opt out of casting (foliage, effects). */
ARC_API void arc_set_shadows(arc_v3 center, float radius, int resolution);
ARC_API void arc_set_shadow_strength(float strength);
/* 0.6: cascades (2 or 3; 1 = the one box above): the shadow area follows the screen camera in slices, sharp near it
   and reaching `distance` away (0 = 4 x radius); arc_set_shadows' center is then not used and resolution is per
   slice (1024 is plenty; they share a 2x2 atlas). Perspective cameras only. softness 0..1 widens shadow edges
   (0 = the classic 3x3 filter). */
ARC_API void arc_set_shadow_cascades(int count, float distance);
ARC_API void arc_set_shadow_softness(float softness);
ARC_API void arc_mesh_set_cast_shadow(arc_mesh m, bool on);
/* Planar reflections (0.8.7): polished floors, water, ice. The scene is drawn a second time from the camera mirrored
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
   missing from the reflection. Costs one more scene pass at `scale`; WebGL2 too. */
ARC_API void arc_reflection_plane(float y, float strength, float scale);
ARC_API void arc_mesh_set_reflective(arc_mesh m, float amount);   /* 0..1 (0 = not reflective) */
ARC_API void arc_mesh_set_reflected(arc_mesh m, bool on);         /* false: left out of the mirror pass (default true) */
/* 0.10.37 water: a lake, sea or river surface at `level`, shaded per pixel from the depth already drawn, so its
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
   `no_world_mask` opts a surface out. */
#define ARC_MAX_WATERS 4
typedef struct {
    float level;                       /* world y of the surface (move it every tick for a tide) */
    float x0, z0, x1, z1;              /* the area covered (all 0 = everything the camera sees) */
    uint32_t shallow_rgb, deep_rgb;    /* colour at depth 0 and at depth `deep` (0x6CD9C4, 0x1F6E85) */
    float deep;                        /* the depth where deep_rgb is reached (2) */
    float clarity;                     /* 0..1: how much of the floor shows through at depth 0 (0.8), none at `deep` */
    uint32_t foam_rgb; float foam_width, foam_amount;  /* foam where the surface meets anything (0xF4FBFA, 0.4 world
                                                          units, 1), broken by noise into ribbons that drift */
    float wave_scale, wave_speed, wave_strength;       /* waves per world unit (0.35), speed (0.6), steepness (0.35) */
    arc_texture normal_map;            /* optional: a tangent-space normal map used instead of the built-in noise */
    float reflect;                     /* 0..1 sky / mirror reflection, by Fresnel (0.5) */
    float caustics;                    /* 0..1 moving caustic light on the floor under shallow water (0.6) */
    float cx, cz, radius;              /* 0.10.40: radius > 0 = a circle around (cx, cz) instead of x0 .. z1 */
    bool  no_world_mask;               /* 0.10.40: not darkened by arc_set_world_mask */
    /* 0.10.41: the stylised look. Every field is off at 0 (the plain water above); a value in brackets is what 0 means
       once the feature it belongs to is on. */
    uint32_t mid_rgb;                  /* a third colour between shallow and deep (0 = none) */
    float mid_depth;                   /* the depth where mid_rgb is reached (deep * 0.4) */
    int   bands;                       /* 2..8: the depth colour in this many flat steps, like cel shading (three with
                                          mid_rgb show exactly its three colours). Clarity and caustics stay smooth */
    float band_soft;                   /* how wide each step's edge is, in world units of depth (0.1) */
    float glint_size;                  /* 0..1 widens the sun's tight glint into broad streaks */
    uint32_t glint_rgb;                /* the glint's colour, as bright as the light (0 = the light's own colour) */
    float glint_amount;                /* its strength (0.9; negative = no glint) */
    int   glint_steps;                 /* 1..4: hard toon steps instead of a smooth edge */
    float sparkle;                     /* 0..1 small twinkling points on the wave tops round the glint */
    float wave_dir_x, wave_dir_z;      /* the wind, any length: waves, normal map and foam drift along it (the layers
                                          25 degrees either side), at wave_speed as before */
    arc_texture foam_map;              /* a tiling greyscale foam pattern (white = foam) that cuts the foam instead of
                                          the built-in noise; give it ARC_TEX_MIPMAPS for far views */
    float foam_map_scale;              /* its repeats per world unit (0.5) */
    float foam_threshold;              /* 0..1 how hard the pattern is cut: higher = thinner, lacier (0.5) */
    arc_texture shore_sdf;             /* distance to the shore (arc_water_shore_bake): 0 at the shore, white at
                                          shore_reach; first texel at x0, z0, last at x1, z1 */
    float shore_x0, shore_z0, shore_x1, shore_z1;   /* the world area it covers (all 0 = the surface's own area) */
    float shore_reach;                 /* the distance white stands for: the `reach` it was baked with (6) */
    int   foam_lines;                  /* 1..8 foam lines that roll in towards the shore; needs shore_sdf */
    float foam_line_spacing;           /* world units between them (1.2) */
    float foam_line_speed;             /* world units a second (0.4) */
    float foam_line_width;             /* 0..1 of the spacing (0.25); they thin out and fade with the distance */
    float caustic_blur;                /* 0.10.42, 0..1: the caustic lines go out of focus with depth: sharp at the surface, this much
                                          softer, wider and dimmer from half of `deep` down (0 = equally sharp everywhere) */
    /* 0.10.82 the sea: real waves, seen against the horizon, that boats and crates ride (arc_water_at, arc_physics_float) */
    float swell;                       /* how high the waves are, trough to crest, metres (0 = flat water: only its ripples move). May change every frame */
    float swell_length;                /* metres from crest to crest of the longest (24). They run with wave_dir_x, _z. Set both once: changing them makes the sea jump */
    float whitecaps;                   /* 0..1: foam on the crests */
} arc_water;
ARC_API arc_water arc_water_default(void);
ARC_API void      arc_draw_water(const arc_water *w);
/* 0.10.82 the sea and what floats on it. A coast in five lines:
       shore = arc_water_shore_bake_terrain(ter, 0, 256, 40, (arc_texture){ 0 });         // init: waves get smaller towards the land, and break
       sea = arc_water_default(); sea.deep = 2.7f; sea.shore_sdf = shore; sea.shore_reach = 40; sea.shore_x0 = sea.shore_z0 = -200; sea.shore_x1 = sea.shore_z1 = 200;
       arc_water_wind(&sea, arc_v3_len(arc_wind()));                                      // tick: calm to storm
       arc_physics_float(phys, &sea, rivers); arc_physics_step(phys, arc_dt());           // tick: crates, barrels, boats
       arc_draw_water(&sea);                                                              // draw
   Without shore_sdf the waves are as high at the beach as out at sea. The camera has to stay above the waves: nothing is drawn from below. Water is laid
   over everything lower than it, so an open boat shows water inside where its floor is below the surface: give it a deck or a floor above. */
typedef struct { float y; arc_v3 normal, flow; } arc_water_spot;                     /* the surface there, and how it moves (metres a second; the sea: 0) */
ARC_API void   arc_water_wind(arc_water *w, float speed);                            /* swell, whitecaps and ripples for a wind (metres a second: 3 a breeze, 8 choppy, 15 a storm) */
ARC_API bool   arc_water_at(const arc_water *w, float x, float z, arc_water_spot *out);   /* at the tick's time; false: outside its area (out: still water at its level) */
ARC_API arc_m4 arc_water_float(const arc_water *w, arc_v3 at, float yaw, float length, float width);   /* without physics: where a boat of that size rides, tilted by the waves. at.y: how far it sits above the water. yaw as arc_m4_trs_y */
/* 0.10.41: the field shore_sdf wants, from a height grid (w x h samples, row by row, the first at x0, z0 and the last
   at x1, z1): how far each point under `level` is from the nearest shore. Give the last result as `reuse` and a field
   of the same size is written into it (another size replaces it), so call it again whenever the tide has moved a step.
   About 1 ms for 161 x 161. The terrain form samples res x res heights over the whole terrain: set shore_x0 .. z1 to
   its area. */
ARC_API arc_texture arc_water_shore_bake(const float *heights, int w, int h, float x0, float z0, float x1, float z1,
                                         float level, float reach, arc_texture reuse);
#define ARC_POST_SHADERS 3
/* Post-processing of the 3D picture (2D drawing stays untouched on top). Zero means "off/default" everywhere:
   bloom makes bright parts glow (emissive, glowing particles, light above bloom_threshold); tonemap rolls bright
   colours off smoothly instead of clipping them. NULL turns it all off. Kept until changed. */
typedef struct {
    float bloom;              /* glow strength (0.5 is a good start) */
    float bloom_threshold;    /* brightness where glow starts (default 1: only what is brighter than white).
                                 Lit pale surfaces pass 1 easily: white suits or a pale floor under a point light
                                 (light + ambient + specular add up) glare at 1; try 1.4-1.8 with bloom 0.3-0.4 */
    float bloom_radius;       /* 1 default; 2 = wider */
    float exposure;           /* brightness multiplier (default 1) */
    bool  tonemap;            /* filmic curve (ACES) */
    float desaturate;         /* 0 = colours as they are, 1 = grey (negative = more colourful) */
    float contrast;           /* 0 = unchanged; 0.2 = punchier */
    float vignette;           /* 0..1 darker corners */
    float tilt_shift;         /* 0..1: blur above and below a sharp band ("miniature" look) */
    float tilt_focus;         /* where the sharp band is, from the top (0.01) to the bottom (1); 0 = the middle (0.5) */
    float tilt_width;         /* half the band's height as a fraction of the screen; 0 = 0.15. Blur fades in over 0.2 */
    /* 0.6 */
    float ssao;               /* 0..1 ambient occlusion: darkens creases, corners and where things meet (0.6 is a good start) */
    float ssao_radius;        /* how far around each point it looks, world units; 0 = 0.5 */
    bool  fxaa;               /* smooth jagged edges (cheap; for msaa 0, the web and the soft renderer) */
    arc_texture lut;          /* colour grading: an N*N x N strip (e.g. 256 x 16; see arc_lut_build); {0} = none */
    float lut_strength;       /* 0 = full */
    float scanlines;          /* 0..1: darken every other line, CRT style */
    float crt_curve;          /* 0..1: bend the picture like a curved tube; black outside */
    float pixelate;           /* screen pixels per chunky pixel (0 or 1 = off; 3 or 4 = retro) */
    float aberration;         /* 0..1: red and blue fringes toward the edges */
    bool  ssao_ambient;       /* 0.10.47: ssao darkens only the ambient light and reflections on meshes, not sunlight, lamplight or
                                 glows, as real corners do: no more dirty edges in full sun. Then ssao can go up to 1 */
    bool  ssao_half;          /* 0.11.5: work ssao out at half the width and height (a quarter of the pixels: about a third of the time), then
                                 spread it along surfaces, not across edges. Slightly softer. All renderers, except OpenGL ES / WebGL
                                 without half-float targets (rare), where it changes nothing */
    /* 0.10.58: the game's own full-screen looks (night vision, underwater, comic lines, a CRT), after all of the above, one after
       the other: .arcshader files with a void screen(), see "full-screen shaders" at the custom shaders. {0} = none. */
    arc_shader shaders[ARC_POST_SHADERS];
    bool  taa;                /* 0.10.69 temporal anti-aliasing: each frame is drawn a fraction of a pixel to the side and joined with the ones
                                 before it, so edges, thin things and small bright spots come out smooth and stop shimmering as the camera
                                 moves: much better than fxaa, for a small fixed cost that does not grow with the scene, on every renderer and
                                 the web. It also calms glints and textures, which msaa leaves alone; msaa 4 keeps thin wires crisper and costs
                                 memory. What moves fast by itself (not with the camera) is smoothed less. `build.bat bench` compares them.
                                 Headless pictures show it only with --render-all */
    float taa_sharpen;        /* joining frames softens a little; this puts it back: 0 = the usual 0.6, up to 1, negative = none */
    bool  shaders_2d;         /* they cover the 2D as well (HUD, sprites, text): a CRT over a whole game, 2D games included.
                                 With split-screen viewports they then run once, over the whole window */
} arc_post;
/* A colour-grading table for arc_post.lut: fn maps each colour (0..1, in place) to its graded colour, sampled on a
   size^3 grid (16 or 32; 0 = 16). Or load one from a PNG made by tools/make_lut.py (it has presets). */
ARC_API arc_texture arc_lut_build(void (*fn)(float rgb[3], void *user), void *user, int size);
ARC_API void arc_set_post(const arc_post *p);
/* 0.8.2: post effects for one render target, for 3D drawn into a target that is then placed on the screen (a view
   inside a frame of 2D). They run when the target's last pass of the frame has drawn its 3D; the 2D drawn into the
   target goes on top afterwards, untouched, as on the screen. NULL (or all zero) = none, as before. A target with
   post comes out opaque. Up to 8 targets at once (false and an ARC error line past that). Kept until changed or the
   target is destroyed. Vignette, scanlines, CRT and the rest follow the target's own size. */
ARC_API bool arc_target_set_post(arc_texture target, const arc_post *p);
/* 0.8.2: shadow cascades (arc_set_shadow_cascades) for passes into this target, following the camera set while
   drawing into it (perspective only). Off by default: target passes use the single arc_set_shadows box. */
ARC_API void arc_target_set_shadow_cascades(arc_texture target, bool on);
/* world point -> screen pixels; returns false if behind the camera */
ARC_API bool   arc_world_to_screen(arc_v3 p, arc_v2 *out);
/* screen pixel -> world ray */
ARC_API void   arc_screen_ray(arc_v2 px, arc_v3 *origin, arc_v3 *dir);
/* The same two, for any camera and view size, with no drawing state: use these in tick() (headless runs never
   call draw(), so the two above would see an old camera there and replays would aim differently). */
ARC_API bool   arc_camera_to_screen(const arc_camera *c, float view_w, float view_h, arc_v3 p, arc_v2 *out);
ARC_API void   arc_camera_ray(const arc_camera *c, float view_w, float view_h, arc_v2 px, arc_v3 *origin, arc_v3 *dir);
ARC_API arc_m4 arc_camera_view_proj(const arc_camera *c, float view_w, float view_h);
/* 0.10.1: the camera moved so the box fills the view: keeps base's view direction, up and field of view (or
   orthographic), centres the box and leaves `margin` (a share of the frame, e.g. 0.05) on each side of the tighter
   axis. aspect = view width / height. For art reviews, previews and line-ups. */
ARC_API arc_camera arc_camera_fit(arc_camera base, arc_v3 box_min, arc_v3 box_max, float aspect, float margin);

/* Draw a mesh. tint multiplies vertex colours (0xFFFFFF = unchanged). emissive 0..1 adds glow. */
/* 0.9.0 names, shown by the `frame` agent command: a loaded mesh or texture is named after its file (no folder, no
   extension), primitives after their kind ("cube", "sphere", ...); set your own for things made in code. */
ARC_API void        arc_mesh_set_name(arc_mesh m, const char *name);       /* up to 31 characters */
ARC_API const char *arc_mesh_name(arc_mesh m);                              /* "" if none */
ARC_API void        arc_texture_set_name(arc_texture t, const char *name);
ARC_API const char *arc_texture_name(arc_texture t);
ARC_API void arc_draw_mesh(arc_mesh m, arc_m4 model, uint32_t tint);
/* 0.10.29 many copies of one mesh, solid: the same picture as n arc_draw_mesh(m, models[i], tints[i]) calls (tints
   NULL = white), with the checks done once and the instances written in one loop, so a frame can feed far more of
   them. Several calls a frame are fine; `frame` lists the mesh once with its count, as for single draws. Past
   arc_app.max_instances the rest are dropped (stats.dropped). Every matrix is still sent to the GPU each frame. */
ARC_API void arc_draw_mesh_instances(arc_mesh m, const arc_m4 *models, const uint32_t *tints, int n);
/* 0.10.30 GPU-resident instances: matrices and tints uploaded once, drawn every frame with no work per copy on the
   CPU, for big sets that rarely change (scenery, asteroid fields, benchmarks). A buffer holds n copies (tints NULL
   = white) and is not tied to a mesh: draw any mesh with it. Solid, lit, shadowed, fogged and post-processed as
   arc_draw_mesh copies are; no culling or sorting per copy (the GPU still clips what is off screen), and LODs,
   draw cells and mesh styles do not apply. 160 bytes of GPU memory a copy (1M = 160 MB); the software renderer
   keeps them in CPU memory. Up to 1024 buffers. id 0 = failed (out of GPU memory, or n < 1). */
typedef struct { uint32_t id; } arc_instances;
ARC_API arc_instances arc_instances_create(const arc_m4 *models, const uint32_t *tints, int n);
/* replace copies first .. first + n - 1 (it never grows: past the end is cut off) */
ARC_API void arc_instances_update(arc_instances b, int first, const arc_m4 *models, const uint32_t *tints, int n);
ARC_API void arc_instances_destroy(arc_instances b);
ARC_API int  arc_instances_count(arc_instances b);   /* the copies it holds (0 for a bad id) */
/* draw copies first .. first + count - 1 (clipped to the buffer) of mesh m; tint multiplies each copy's tint
   (0xFFFFFF or 0 = as stored). stats.instances counts them; `frame` lists the mesh with the count (and
   "resident": the part drawn this way), without per-copy boxes. Mirrored copies (negative scale) are fine. */
ARC_API void arc_draw_instances(arc_mesh m, arc_instances b, int first, int count, uint32_t tint);
ARC_API void arc_draw_mesh_ex(arc_mesh m, arc_m4 model, uint32_t tint, float emissive);
/* Recolour a mesh while keeping its light/dark detail (team colours, ownership, damage):
   colour = lerp(vertex colour, tint * (0.35 + luminance), mix); then lit; whiten 0..1 lifts the result
   toward white (hit flashes, glow). Unlike arc_draw_mesh, tint does not multiply here.
   Mirrored model matrices (negative determinant) are fine with every arc_draw_mesh* call. */
ARC_API void arc_draw_mesh_tinted(arc_mesh m, arc_m4 model, uint32_t tint, float mix, float emissive, float whiten);
/* See-through and glowing meshes: drawn after everything solid, sorted back to front, without writing depth.
   alpha 0..1 (1 = solid look, still sorted); additive adds light (sparks, magic, spore clouds). The vertex
   colours' alpha and the texture's alpha multiply in, so a mesh can fade out at its edges (soft shadows, pools). */
ARC_API void arc_draw_mesh_alpha(arc_mesh m, arc_m4 model, uint32_t tint, float alpha);
ARC_API void arc_draw_mesh_additive(arc_mesh m, arc_m4 model, uint32_t tint, float intensity);

/* ---- skeletal animation --------------------------------------------------------------------------
   A skinned mesh (.arcm from a rigged GLB) bends with a skeleton. Its clips live in an .arca file made from
   the same rig (tools/mesh2arcm.py rig.glb --anim idle.glb jog.glb ...). Each draw picks a pose: blend any
   number of clips by weight (crossfades, run/walk mixes). Sampling is pure and deterministic: the game owns
   the clock, so a pose can be computed in tick() (to aim with a hand) or in draw(). */
#define ARC_MAX_JOINTS 128
typedef struct { uint32_t id; } arc_anim;          /* a skeleton and its clips */
typedef struct { int clip; float time; float weight; bool loop; } arc_anim_layer;   /* time in seconds */
typedef struct { int count; arc_m4 joint[ARC_MAX_JOINTS]; } arc_pose;               /* joints in model space */
ARC_API arc_anim    arc_anim_load(const char *path);       /* .arca */
ARC_API arc_anim    arc_anim_from_memory(const uint8_t *data, size_t size);
ARC_API void        arc_anim_destroy(arc_anim a);
ARC_API int         arc_anim_clip_count(arc_anim a);
ARC_API int         arc_anim_find(arc_anim a, const char *clip_name);   /* -1 if missing */
ARC_API const char *arc_anim_clip_name(arc_anim a, int clip);
ARC_API float       arc_anim_length(arc_anim a, int clip);              /* seconds */
ARC_API int         arc_anim_joint_count(arc_anim a);
ARC_API int         arc_anim_joint(arc_anim a, const char *joint_name); /* -1 if missing */
ARC_API const char *arc_anim_joint_name(arc_anim a, int joint);
/* Blend clips into a pose. Weights are normalised; no layers (or all weights 0) gives the rest pose. */
ARC_API void        arc_anim_pose(arc_anim a, const arc_anim_layer *layers, int count, arc_pose *out);
/* 0.10.64 root motion: the clip moves the character. A clip that walks away from where it began (or turns) has that taken out of
   its poses, and the animator reports it instead, so the feet stay where they are put however the clip starts, stops or blends:
     arc_anim_root_motion(rig, NULL, ARC_ROOT_TURN);                                      // once, after loading
     arc_animator_update(&G.anim, arc_dt()); arc_travel_apply(G.anim.travel, 1, &G.pos, &G.yaw);   // in tick (scale: the model's)
   Into walls: give the difference to arc_character_move or a physics body instead of adding it.
   - Clips that walk on the spot (most libraries' do): ARC_ROOT_FEET reads the speed off the planted foot. Name the clips ("walk, run");
     with NULL only clips that loop get it.
   - Or keep moving the character yourself and play the clip to match: speed = v / arc_anim_walk_speed(rig, clip).
   Travel is flat (x, z and the turn about y); jumps and crouches stay in the poses. Every user of that arc_anim is affected. */
enum { ARC_ROOT_TURN = 1, ARC_ROOT_FEET = 2 };
typedef struct { arc_v3 move; float turn; } arc_travel;    /* in the character's own frame (+z is ahead), and radians */
ARC_API int         arc_anim_root_motion(arc_anim a, const char *clips, int flags);   /* clips: "walk, run" or NULL = all; returns how many travel */
ARC_API arc_travel  arc_anim_travel(arc_anim a, int clip, float from, float to, bool loop);   /* between two times of a clip, over loops */
ARC_API void        arc_travel_apply(arc_travel t, float scale, arc_v3 *pos, float *yaw);    /* scale 0 = 1 */
ARC_API float       arc_anim_walk_speed(arc_anim a, int clip);   /* m/s at which its feet don't slide (0: it doesn't walk) */
/* 0.10.64 clips from another skeleton: one walk for every character. Joints are matched by name (mixamo, Unreal, Blender and like
   styles, and whatever is called the same); the turn of every bone is carried over, for arms-out and arms-down models alike, and the
   hips move in proportion to the legs. The clips are added after the skeleton's own (find them by name). Do it in init.
     arc_anim_add_clips(orc, human, "walk, attack", NULL);
     arc_anim_add_clips(robot, human, NULL, "Hips=base, LeftArm=arm_front");               // theirs=ours, where the names say nothing
   Both must face +z and be about the same shape: a person's walk makes no sense on a dog. */
ARC_API int         arc_anim_add_clips(arc_anim to, arc_anim from, const char *clips, const char *bones);   /* returns how many were added */
ARC_API int         arc_anim_match(arc_anim to, arc_anim from, const char *bones, int *out);   /* what would match: for each joint of `to` the one of `from`, or -1; returns how many */
/* where a joint is (attach a weapon to a hand: model * arc_pose_joint(&p, hand)) */
static inline arc_m4 arc_pose_joint(const arc_pose *p, int joint) { return (joint >= 0 && joint < p->count) ? p->joint[joint] : arc_m4_identity(); }
/* Draw a skinned mesh in a pose. A skinned mesh drawn with plain arc_draw_mesh shows its bind pose. */
ARC_API void arc_draw_mesh_posed(arc_mesh m, arc_m4 model, uint32_t tint, arc_anim a, const arc_pose *pose);

/* ---- animation state machines, events, IK (0.9.3) --------------------------------------------------------------
   A graph says which clips play when: states (one clip, or a 1D blend of clips by a parameter, like walk..run by
   speed), transitions between them with conditions on parameters, crossfade times and exit times, and events
   marked on clips (footsteps, the frame a sword hits). Build the graph once; each character keeps an arc_animator:
   plain data with no pointers, so it goes in your game state and save_state/load_state copy it.
     G.g = arc_anim_graph_create(rig);
     int speed = arc_anim_graph_param(G.g, "speed", 0), jump = arc_anim_graph_param(G.g, "jump", ARC_ANIM_TRIGGER);
     int idle = arc_anim_graph_state(G.g, "idle", arc_anim_find(rig, "idle"), 1, true);
     int move = arc_anim_graph_blend(G.g, "move", speed, clips, points, 2, true);     // walk at 1.5, run at 5
     int air  = arc_anim_graph_state(G.g, "jump", arc_anim_find(rig, "jump"), 1, false);
     arc_anim_graph_when(G.g, arc_anim_graph_transition(G.g, idle, move, 0.2f, -1), speed, ARC_ANIM_GT, 0.1f);
     arc_anim_graph_when(G.g, arc_anim_graph_transition(G.g, move, idle, 0.2f, -1), speed, ARC_ANIM_LE, 0.1f);
     arc_anim_graph_when(G.g, arc_anim_graph_transition(G.g, ARC_ANIM_ANY, air, 0.1f, -1), jump, ARC_ANIM_SET, 0);
     arc_anim_graph_transition(G.g, air, idle, 0.15f, 1.0f);                            // when the jump clip ends
     arc_anim_graph_event(G.g, arc_anim_find(rig, "run"), 0.3f, "step");
   tick:  arc_animator_set(&G.anim, speed, v); arc_animator_update(&G.anim, arc_dt());
          for (int i = 0; i < G.anim.nevents; i++) if (G.anim.events[i] == G.step_event) play the footstep;
   draw:  arc_pose p; arc_animator_pose(&G.anim, &p); arc_draw_mesh_posed(mesh, model, 0xFFFFFF, rig, &p); */
typedef struct { uint32_t id; } arc_anim_graph;
#define ARC_ANIM_MAX_PARAMS 16
#define ARC_ANIM_MAX_EVENTS 8   /* events one update can report */
#define ARC_ANIM_ANY (-1)       /* a transition from any state */
enum { ARC_ANIM_FLOAT = 0, ARC_ANIM_TRIGGER = 1 };   /* a trigger is set by arc_animator_trigger and cleared when a transition uses it */
typedef enum { ARC_ANIM_GT, ARC_ANIM_GE, ARC_ANIM_LT, ARC_ANIM_LE, ARC_ANIM_EQ, ARC_ANIM_NE, ARC_ANIM_SET } arc_anim_op;
ARC_API arc_anim_graph arc_anim_graph_create(arc_anim skeleton);
ARC_API void arc_anim_graph_destroy(arc_anim_graph g);
ARC_API int  arc_anim_graph_param(arc_anim_graph g, const char *name, int kind);    /* index, or the existing one's */
ARC_API int  arc_anim_graph_find_param(arc_anim_graph g, const char *name);         /* -1 if none */
/* a state playing one clip at `speed` (1 = as made); returns the state's index (-1 on error) */
ARC_API int  arc_anim_graph_state(arc_anim_graph g, const char *name, int clip, float speed, bool loop);
/* a 1D blend: clips[i] plays fully at parameter value points[i] (points rising); between two points the two clips
   mix, and their times are kept in step (as fractions of each clip), so a walk and a run of different lengths keep
   their feet together. Up to 8 clips. */
ARC_API int  arc_anim_graph_blend(arc_anim_graph g, const char *name, int param, const int *clips, const float *points, int count, bool loop);
ARC_API int  arc_anim_graph_find_state(arc_anim_graph g, const char *name);
ARC_API const char *arc_anim_graph_state_name(arc_anim_graph g, int state);
/* a transition from `from` (or ARC_ANIM_ANY) to `to`, crossfading over `fade` seconds. exit_time >= 0: only once
   the state has played that fraction of its clip (1 = the end; with no conditions, it goes then); < 0: any time.
   Transitions are tried in the order they were made; the first that passes is taken. Returns its index. */
ARC_API int  arc_anim_graph_transition(arc_anim_graph g, int from, int to, float fade, float exit_time);
/* a condition on a transition (all of a transition's conditions must hold; up to 4) */
ARC_API void arc_anim_graph_when(arc_anim_graph g, int transition, int param, arc_anim_op op, float value);
/* an event at `time` seconds into a clip; the same name gives the same id (returned) in every clip */
ARC_API int  arc_anim_graph_event(arc_anim_graph g, int clip, float time, const char *name);
ARC_API const char *arc_anim_graph_event_name(arc_anim_graph g, int event);

typedef struct {
    arc_anim_graph graph;
    int state;                /* the state playing (the one faded to) */
    float time;               /* seconds into it (scaled by its speed); for a blend: the phase 0..1 */
    float state_time;         /* seconds since it was entered (unscaled) */
    int prev; float prev_time;   /* the state faded from (-1 = none) and its time, frozen-advancing while fading */
    float fade, fade_len;     /* seconds into the crossfade, and its length (fade >= fade_len: done) */
    float param[ARC_ANIM_MAX_PARAMS];
    int nevents; int events[ARC_ANIM_MAX_EVENTS];   /* events passed in the last update (ids from arc_anim_graph_event) */
    int changes;              /* state changes so far */
    arc_travel travel;                              /* 0.10.64 how far the last update walked (arc_anim_root_motion) */
} arc_animator;
ARC_API void arc_animator_init(arc_animator *an, arc_anim_graph g, int start_state);
ARC_API void arc_animator_set(arc_animator *an, int param, float value);
ARC_API bool arc_animator_setf(arc_animator *an, const char *param, float value);   /* by name; false if none */
ARC_API void arc_animator_trigger(arc_animator *an, int param);
ARC_API void arc_animator_play(arc_animator *an, int state, float fade);   /* go now, whatever the transitions say */
ARC_API void arc_animator_update(arc_animator *an, float dt);            /* in tick */
ARC_API void arc_animator_pose(const arc_animator *an, arc_pose *out);   /* tick or draw */
ARC_API bool arc_animator_fired(const arc_animator *an, int event);      /* that event passed in the last update */
ARC_API const char *arc_animator_state_name(const arc_animator *an);
/* how far into the current state's clip, 0..1 (blend: the phase) */
ARC_API float arc_animator_progress(const arc_animator *an);

/* Two-bone IK: bend the chain ending at `tip` (its parent is the middle joint, the parent's parent the upper one:
   thigh-knee-ankle, shoulder-elbow-wrist) so the tip reaches `target`, with the middle joint pointing toward `pole`
   (in front of a knee, behind an elbow). Points are in the pose's space (model space: for world points, multiply by
   the inverse of the model matrix). weight 0..1 blends from the pose as it was. keep_tip_rotation keeps the tip's
   own orientation (feet stay flat on the ground). Joints below the tip follow. Returns false if the target is out of
   reach (the chain then points straight at it, fully stretched). Call after arc_anim_pose / arc_animator_pose. */
ARC_API bool arc_pose_two_bone_ik(arc_anim a, arc_pose *pose, int tip, arc_v3 target, arc_v3 pole, float weight, bool keep_tip_rotation);
/* a joint's position in the pose (model space) */
static inline arc_v3 arc_pose_joint_pos(const arc_pose *p, int joint) { arc_m4 m = arc_pose_joint(p, joint); return arc_v3_make(m.m[12], m.m[13], m.m[14]); }

/* ---- particles ------------------------------------------------------------------------------------
   Describe an effect once (a static arc_fx), then fire bursts or attach emitters. Particles move in tick()
   with ARC's own random generator (seeded from --seed), so replays and tests stay exact and arc_rand_* is not
   disturbed. Call arc_draw_particles() in draw() (after setting the camera) to show them: camera-facing
   quads, unlit, sorted with the other see-through meshes. Zero means "default" for every field. */
typedef struct arc_fx {
    float life, life_var;        /* seconds (default 1) and random +/- */
    float speed, speed_var;      /* units per second along the emit direction */
    float spread;                /* radians: cone half-angle around the direction (0 = a beam, PI = all round) */
    float radius;                /* start anywhere inside a sphere this big around the emit point */
    arc_v3 gravity;              /* acceleration, e.g. {0,-9.8f,0} */
    float drag;                  /* slows particles (per second; 2 = quite draggy) */
    arc_v3 inherit;              /* added to every particle's velocity (a moving emitter's speed) */
    float size, size_end, size_var;   /* world units across (default 0.2); size_end 0 = same as size; var: +/- fraction */
    uint32_t color, color_end;   /* 0xRRGGBB (default white); color_end 0 = same as color (use 0x010101 for black) */
    float alpha, alpha_end;      /* opacity at birth (default 1) and at death (0 = fades out) */
    float fade_in;               /* fraction of life spent fading in (0 = none) */
    float glow;                  /* brightness boost (1 = twice as bright; feeds bloom) */
    bool additive;               /* adds light (fire, sparks, magic) instead of covering (smoke, dust) */
    float stretch;               /* > 0: stretched along the velocity by speed * stretch (sparks, rain, streaks) */
    float spin, spin_var;        /* radians per second */
    float bounce;                /* > 0: bounce off the plane y = floor_y, keeping this much of the speed */
    float floor_y;
    float rate;                  /* emitters: particles per second */
    int burst;                   /* arc_fx_burst count when count is 0 (default 16) */
    arc_texture texture;         /* {0} = built-in soft round dot */
    /* 0.7 (all renderers; zero = as before) */
    int frames_x, frames_y;      /* flipbook: texture is a sheet of frames_x by frames_y frames, read left to right, top down */
    float fps;                   /* frames per second, looping; 0 = the sheet plays once over each particle's life */
    bool frame_random;           /* each particle starts on a random frame (puffs, debris) */
    float soft;                  /* > 0: fades out within this distance (world units) of what is drawn behind it, so
                                    smoke has no hard line where it cuts the floor or a wall (0.3 is a good start) */
    const struct arc_fx *on_death;   /* sub-emitter: burst this effect where each particle ends (its own `burst` count when */
    int on_death_count;              /* the count is 0), along its last velocity. Read when this effect is first used */
    const struct arc_fx *on_bounce;  /* ...and this where it bounces (floor or solid) faster than 1 unit/s, along the */
    int on_bounce_count;             /* surface normal (splashes, sparks off walls) */
    bool (*solid)(float x, float y, float z, void *user);   /* game's solid test (tiles, walls): particles bounce off it */
    void *solid_user;                /* with `bounce`, axis by axis; with bounce 0 they end there (and fire on_death) */
} arc_fx;
ARC_API void arc_fx_burst(const arc_fx *fx, arc_v3 pos, arc_v3 dir, int count);   /* count 0 = fx->burst */
/* 0.10.14 floating text: score popups, damage numbers, "+1 UP". It pops up at a world point, rises and shrinks away
   (0.85 s); several close together stack into a column. ARC ages and draws them after draw() (looks only, never game
   state), and they show in `frame.texts`. scale 0 = 2 (the built-in font's size) */
ARC_API void arc_popup_text(arc_v3 pos, uint32_t rgb, float scale, const char *text);
ARC_API void arc_popup_text_2d(float x, float y, uint32_t rgb, float scale, const char *text);   /* screen pixels, for 2D games */
ARC_API void arc_popups_clear(void);
ARC_API int  arc_popup_count(void);
typedef struct { uint32_t id; } arc_emitter;
ARC_API arc_emitter arc_emitter_create(const arc_fx *fx, arc_v3 pos, arc_v3 dir);  /* emits fx->rate per second until destroyed */
ARC_API void arc_emitter_move(arc_emitter e, arc_v3 pos, arc_v3 dir);   /* every tick for moving things: spawns spread along the path */
ARC_API void arc_emitter_set_rate(arc_emitter e, float scale);           /* multiplies fx->rate (0 = pause) */
ARC_API void arc_emitter_set_active(arc_emitter e, bool on);
ARC_API void arc_emitter_destroy(arc_emitter e);                         /* stops emitting; live particles finish */
ARC_API bool arc_emitter_alive(arc_emitter e);
ARC_API void arc_draw_particles(void);
ARC_API int  arc_particle_count(void);
ARC_API void arc_particles_clear(void);
/* Trails (0.7): a camera-facing ribbon through the last positions of a moving thing (blades, rockets, tyre marks
   in the air). The game owns the arc_trail (part of its state; no allocation): push the position every tick,
   draw in draw(). Points older than `life` drop off the tail; width, colour and alpha blend from head (newest)
   to tail by age. Up to 256 trails drawn per frame. */
#define ARC_TRAIL_MAX 64
typedef struct {
    float life;                  /* seconds a point lasts (0 = 0.5) */
    float min_dist;              /* a push nearer than this to the newest point moves it instead of adding one */
    arc_v3 p[ARC_TRAIL_MAX]; float age[ARC_TRAIL_MAX]; int first, count;   /* ARC's: a ring, oldest first */
} arc_trail;
typedef struct {
    float width, width_end;      /* world units at the head and the tail (default 0.2; width_end 0 = width) */
    uint32_t color, color_end;   /* 0xRRGGBB (default white; color_end 0 = color, 0x010101 for black) */
    float alpha, alpha_end;      /* default 1 at the head, 0 (faded out) at the tail */
    float glow;                  /* brightness boost (feeds bloom) */
    bool additive;               /* adds light (lasers, magic); else covers (smoke) */
    arc_texture texture;         /* u runs head (0) to tail (1), v across; {0} = soft at the edges */
} arc_trail_style;
ARC_API void arc_trail_push(arc_trail *t, arc_v3 pos);   /* in tick: ages points by arc_dt(), drops old ones, adds pos */
ARC_API void arc_trail_age(arc_trail *t);                /* in tick, nothing to add (the thing is gone): the tail catches up */
ARC_API void arc_trail_clear(arc_trail *t);              /* teleports: start again */
ARC_API void arc_trail_draw(const arc_trail *t, const arc_trail_style *s);   /* NULL style = defaults */
/* Decals (0.7): flat marks laid on floors and walls (scorch, blast, oil, footprints), lit like the surface and
   never z-fighting it (drawn depth-test-only, pulled toward the camera). A fixed pool of ARC_MAX_DECALS: the
   oldest is replaced when full. They live with the particles (state saves, rewinds); fade out over the last
   quarter of `life` (0 = until replaced). size in world units across, angle (radians) turns it about the normal.
   argb: alpha 0 = opaque. Keep a decal smaller than the surface: a flat quad hangs over edges. Draw them with
   arc_draw_decals() in draw(). */
#define ARC_MAX_DECALS 256
enum { ARC_DECAL_ADDITIVE = 1 };   /* adds light instead of covering (glowing marks, hot metal) */
ARC_API void arc_decal_add(arc_texture tex, arc_v3 pos, arc_v3 normal, float size, float angle, uint32_t argb, float life);   /* tex {0} = soft round dot */
ARC_API void arc_decal_add_ex(arc_texture tex, arc_v3 pos, arc_v3 normal, float w, float h, float angle, uint32_t argb, float life, int flags);
ARC_API void arc_decal_fade_distance(float start, float end);   /* fade out between these camera distances (0, 0 = never) */
ARC_API void arc_draw_decals(void);
ARC_API int  arc_decal_count(void);
ARC_API void arc_decals_clear(void);
/* Stamps (0.8.4): scattered see-through overlays over a surface (dirt, wear, dust), made and drawn by ARC. The
   surface is a grid of cells; each cell gets `per_cell` stamps (a fraction gives some cells one fewer), each with a
   hashed texture, turn, size and offset, so the result never repeats. Stamps should be bigger than a cell and fade at
   their edges (see arc_image_breakup) so the grid never shows; two or more a cell read as patches, one as a pattern.
   density(ud, cx, cz) 0..1 scales each cell's stamps (NULL = 1; 0 draws nothing there), so the game says where it
   is dirtier (by walls, doorways). Lit like the surface, tinted by tint, depth-test-only and pulled toward the
   camera (layers `layer_gap` apart), drawn in the see-through pass before other see-through things (and before
   decals), batched one draw per texture. Call in draw(); everything comes from (seed, cell), so it is the same every
   frame and on every machine. */
typedef struct {
    arc_texture tex[8]; int count;   /* the overlays (alpha = where the dirt is); count 0 = the soft round dot */
    float    size_min, size_max;     /* world units across (0, 0 = 1.2, 2.2 cells) */
    float    jitter;                 /* random offset of each stamp from its cell's centre, world units (either way) */
    float    per_cell;               /* stamps per cell (0 = 1) */
    float    rotate;                 /* 0..1 of a full random turn (0 = none: things with a direction) */
    float    strength;               /* overall opacity (0 = 1) */
    float    cell;                   /* cell size, world units (0 = 1) */
    float    layer_gap;              /* height between a cell's stamps (0 = 0.001) */
    uint32_t seed;
} arc_stamps;
/* Over the floor cells covering [x0, x1) x [z0, z1) (cell (cx, cz) spans cx * cell ..) at height y, facing up. */
ARC_API void arc_draw_stamps(const arc_stamps *s, float x0, float z0, float x1, float z1, float y,
                             float (*density)(void *ud, int cx, int cz), void *ud, uint32_t tint);
/* Any flat surface (walls, ramps): cells_u x cells_v cells from origin, one cell = u_step by v_step (world vectors);
   the stamps face cross(v_step, u_step) (a wall at z = 0 seen from +z: u_step = (1, 0, 0), v_step = (0, -1, 0)).
   density gets (cu, cv) from 0. Use a different seed per surface. */
ARC_API void arc_draw_stamps_on(const arc_stamps *s, arc_v3 origin, arc_v3 u_step, arc_v3 v_step, int cells_u, int cells_v,
                                float (*density)(void *ud, int cu, int cv), void *ud, uint32_t tint);

/* Every option in one call (the functions above are shortcuts). Zero means "default" for every field. */
/* 0.10.1 paint patterns drawn by the shader (MechBattleArc's request), from the mesh's bind-pose (model space)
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
   *UpLeg*, others torso; arc_paint_parts_rule adds the game's own); a static mesh counts as torso. With arc_mesh_style.armour_mask the pattern goes only where paint_mask's red is (trim and
   joints keep tint2 / tint3). Draws with the same pattern still batch together. */
enum { ARC_PAINT_NONE = 0, ARC_PAINT_STRIPES, ARC_PAINT_CHECKER, ARC_PAINT_DOTS, ARC_PAINT_SPLIT, ARC_PAINT_NOISE };
enum { ARC_PART_HEAD = 1, ARC_PART_TORSO = 2, ARC_PART_ARMS = 4, ARC_PART_LEGS = 8, ARC_PART_ALL = 15 };
typedef struct {
    int kind;                 /* ARC_PAINT_* (0 = no pattern) */
    uint32_t rgb;             /* the pattern's colour (0 = tint2) */
    float scale, width, angle, offset;
    bool cross;
    uint32_t seed;
    uint8_t part_mask;
} arc_paint_pattern;
/* 0.10.6: joints whose name matches `pattern` (case ignored; '*' any run, '?' one character, e.g. "*Pauldron*") belong
   to `part` (an ARC_PART_* bit; 0 removes the rule). Tried before the built-in names, the latest rule first; up to 32.
   pattern NULL or "" removes them all. */
ARC_API void arc_paint_parts_rule(const char *pattern, int part);
typedef struct {
    uint32_t tint;            /* 0 = white. Multiplies colours, or with recolour > 0 replaces their hue */
    float recolour;           /* 0..1: arc_draw_mesh_tinted's mix (team colours keeping light and dark) */
    float emissive;           /* 0..1 glow */
    float whiten;             /* 0..1 lift toward white (hit flash; works on black parts too) */
    float transparency;       /* 0 = solid; above 0 the mesh is see-through (alpha = 1 - transparency) */
    bool  additive;           /* adds light instead of covering (sorted with the see-through pass) */
    arc_anim anim; const arc_pose *pose;   /* skinned meshes */
    /* 0.6 effects (all renderers; shadows follow dissolve) */
    float dissolve;           /* 0..1: how much has burned away (a noise pattern fixed to the model) */
    uint32_t dissolve_rgb;    /* colour of the burning edge (0 = 0xFF8020) */
    float dissolve_glow;      /* edge brightness (0 = 4, which blooms) */
    float dissolve_width;     /* edge width (0 = 0.04) */
    float hologram;           /* 0..1: glowing, see-through, scan lines, in the tint colour (drawn additive, unlit) */
    float scroll_u, scroll_v; /* texture scroll in texture widths per second (conveyors, water, screens) */
    float outline;            /* outline thickness in world units (0 = none; 0.015 is thin); closed meshes only */
    uint32_t outline_rgb;     /* 0 = black */
    /* 0.6.3 depth and draw order (all renderers) */
    int   depth;              /* ARC_DEPTH_*: how this mesh uses the depth buffer (0 = the usual) */
    float depth_pull;         /* move it toward the camera by this fraction of its distance (0.002 is plenty for
                                 floor markings and decals); same pixels, so it never z-fights the surface beneath.
                                 Negative pushes it away. Like arc_set_line_depth_push, done when queued */
    int   layer;              /* ARC_LAYER_*: when in the pass it is drawn (0 = picked from the style) */
    int   order;              /* inside its layer: lower first (ties keep call order; see-through still sorts far
                                 to near within one order). Solid meshes with order 0 and the usual depth are batched
                                 by mesh as always */
    float xray;               /* 0..1: also draw it as a glowing see-through silhouette where other solid meshes
                                 hide it (your character behind walls); never where it hides itself. The mesh is
                                 drawn after the other solid meshes; immediate triangles do not hide it */
    uint32_t xray_rgb;        /* 0 = 0x40E0FF (teal) */
    /* 0.8.4: the mesh's UVs mirrored (u flipped), turned (radians) about the texture's centre, scaled (0 = 1;
       2 = the texture twice as small) and offset, at draw time; all its maps follow. One mesh per tile, each turned
       or mirrored, so a repeating texture no longer lines up (all renderers) */
    float uv_rotate, uv_scale;
    arc_v2 uv_offset;
    bool uv_mirror;
    /* 0.8.8 two-colour paint through a mask in the mesh's UVs (all renderers; skinned meshes too): red = how much
       of `tint`, green = how much of `tint2`, black keeps the texture's own colour (joints, glass). colour =
       mix(texture, tint x (0.35 + luminance), R), then mix(that, tint2 x (0.35 + luminance), G), so shading and
       wear survive (as recolour does for one colour). With a mask, tint no longer multiplies the whole mesh. Draws
       with the same mesh, mask and colours still batch together (one draw per mesh and paint scheme).
       0.8.9: blue = how much of `tint3`, applied last the same way (blue is ignored while tint3 is 0). */
    arc_texture paint_mask;   /* {0} = none */
    uint32_t tint2;           /* 0 = white */
    uint32_t tint3;           /* 0.8.9: the mask's blue channel (0 = blue ignored) */
    /* 0.9.9 (all renderers; instances that differ only in these still batch together) */
    int   tex_layer;          /* meshes with a texture array (arc_mesh_set_texture_array): which layer, 0..63 */
    float darken;             /* 0..1 toward black, the texture's detail kept (works on textured models, where a dark
                                 tint hardly shows on a white vertex colour) */
    float charred;            /* 0..1 burnt: darkened, with soot mottling and a few bright scratches fixed to the model
                                 (wrecks and bodies without a second, charred copy of the art) */
    bool  no_world_mask;      /* not darkened by arc_set_world_mask (cursors, selection rings drawn as meshes) */
    /* 0.10.1 */
    arc_paint_pattern pattern;   /* a procedural second colour (see arc_paint_pattern) */
    bool  armour_mask;        /* the pattern only where paint_mask's red is */
    /* 0.10.15 glowing parts through a mask in the mesh's UVs (all renderers; skinned meshes too): red, green and blue
       each mark a group of pixels (indicators left and right and brake lights, lit windows, screens), and group i
       glows glow_rgb[i] x glow[i], unlit and added after lighting (above about 1 it blooms with arc_post bloom).
       glow 0 = that group is off, so one mesh and one mask serve every instance, each with its own lamps on or off.
       No mask given: the mesh's own (arc_mesh_set_glow_mask) is used. While any group glows, the mask stands in for
       the mesh's emissive map and colour on that draw. Draws with the same mesh, mask, colours and strengths batch
       together (one draw call per lamp state). */
    arc_texture emissive_mask;   /* {0} = the mesh's own mask, or none */
    uint32_t glow_rgb[3];        /* each group's colour (0 = white) */
    float    glow[3];            /* each group's strength (0 = off) */
    /* 0.10.52 a custom shader for this draw ({0} = the mesh's own, arc_mesh_set_shader, or none) and four numbers of the
       game's for it, `args` in the shader: how hurt, how charged, a hit's moment. Draws with the same mesh, shader and
       args batch together; variety that needs no number of yours comes free from `origin` in the shader. */
    arc_shader shader;
    float shader_args[4];
} arc_mesh_style;
/* 0.10.15 a mesh's own glow mask, used when a draw's arc_mesh_style.emissive_mask is {0} (a style's mask replaces it).
   arc_import.py --glow-mask IMG stores one in the .arcm, and arc_mesh_load sets it. {0} removes it. The mesh does not
   own the texture (free it yourself), except one loaded from the file. arc_mesh_glow_mask reads it back. */
ARC_API void arc_mesh_set_glow_mask(arc_mesh m, arc_texture mask);
ARC_API arc_texture arc_mesh_glow_mask(arc_mesh m);

/* ---- 0.10.52 custom shaders: the game's own looks for its meshes ----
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
   shaders_2d the 3D behind the HUD. Cheap ones cost about what a post effect does; each scene() is one more texture read. */
ARC_API arc_shader arc_shader_load(const char *path);                              /* {0}: no such file. One with a mistake still gets a handle (drawn plain) */
ARC_API arc_shader arc_shader_create(const char *name, const char *source);        /* from a string; {0} with a mistake */
ARC_API void       arc_shader_destroy(arc_shader s);
ARC_API const char *arc_shader_error(arc_shader s);                                /* NULL: fine; {0}: the last one that failed */
/* a param's value from now on, for every draw of the shader this frame (the last value counts); false: no such param */
ARC_API bool arc_shader_set(arc_shader s, const char *param, float v);
ARC_API bool arc_shader_set_vec(arc_shader s, const char *param, float x, float y, float z, float w);
ARC_API bool arc_shader_set_color(arc_shader s, const char *param, uint32_t rgb);
ARC_API bool arc_shader_set_texture(arc_shader s, const char *name, arc_texture t);   /* its own flags count (ARC_TEX_REPEAT, _SMOOTH); {0}: white */
ARC_API void arc_mesh_set_shader(arc_mesh m, arc_shader s);                        /* every draw of the mesh; {0}: none */
/* 0.9.9: a mesh takes its colour from a texture array (arc_texture_array) instead of its texture, at the layer each draw
   picks (arc_mesh_style.tex_layer, arc_draw_mesh_layer); {0} back to its own texture. Draws of the mesh with different
   layers stay one batch (one draw call per mesh). */
ARC_API void arc_mesh_set_texture_array(arc_mesh m, arc_texture array);
ARC_API void arc_draw_mesh_layer(arc_mesh m, arc_m4 model, uint32_t tint, int layer);
/* 0.9.9 a tile grid in one call (Moonbase Raid's request): every cell picks one of `meshes` (its index, flags
   ARC_TILE_EMPTY to skip), a layer of that mesh's texture array, a quarter turn about +y and a tint (0 = white). Cells
   are `cell` wide from `origin` (cell (0, 0) spans origin.x .. + cell, origin.z .. + cell), y = origin.y; each mesh
   is centred on its cell, as built-in shapes are, scaled by `cell` in x and z (scale y yourself in the mesh). One
   draw call per mesh kind, however many cells and layers. */
enum { ARC_TILE_EMPTY = 1, ARC_TILE_MIRROR = 2 };
typedef struct { uint8_t mesh, layer, turn, flags; uint32_t tint; } arc_tile_cell;
ARC_API void arc_draw_tiles(const arc_tile_cell *cells, int w, int h, float cell, arc_v3 origin, const arc_mesh *meshes, int mesh_count);
/* 0.9.9 fog of war for every draw at once: `mask` is a small texture, one texel per tile (cell (0, 0) at origin x, z,
   `cell` wide); its red channel is how visible the tile is: 255 seen, about 80 remembered, 0 never seen. Everything lit
   or unlit that ARC draws in 3D (meshes, skinned meshes, decals, stamps, particles, markers) is darkened toward dark_rgb
   by it, with soft edges between tiles (softness 0 = hard tile steps, 1 = smooth across a whole tile), the same on
   every renderer. Update the texture (arc_texture_update) when vision changes; outside it the edge texels carry on.
   Leave a mesh out with arc_mesh_style.no_world_mask. {0} turns it off. Lasts until changed. */
ARC_API void arc_set_world_mask(arc_texture mask, arc_v3 origin, float cell, uint32_t dark_rgb, float softness);
/* 0.9.9 cutaway: meshes marked with arc_mesh_set_cutaway (walls, door frames) lose what is above keep_height within
   `radius` of the line from eye to focus, seen from above, so the units behind them show. mode ARC_CUTAWAY_CLIP cuts
   cleanly; ARC_CUTAWAY_DITHER fades in over 0.6 units of height and the last quarter of the radius. Cut walls show
   a dark cap where they are open, and still cast their full shadows. Usually eye = the camera's eye, focus = what it
   looks at; set it each frame as the camera moves. mode ARC_CUTAWAY_OFF (or radius 0) turns it off. */
enum { ARC_CUTAWAY_OFF = 0, ARC_CUTAWAY_CLIP = 1, ARC_CUTAWAY_DITHER = 2 };
ARC_API void arc_set_cutaway(arc_v3 eye, arc_v3 focus, float radius, float keep_height, int mode);
ARC_API void arc_mesh_set_cutaway(arc_mesh m, bool on);
/* 0.10.27 the cap's colour (0xRRGGBB; 0 = the default dark grey 0x292929), on every renderer; lasts until changed.
   The frame command shows it as frame.cutaway.cap ("#rrggbb"), with frame.cutaway.on / mode / radius. */
ARC_API void arc_set_cutaway_cap(uint32_t rgb);
/* depth: DEFAULT tests and (solid meshes) writes; TEST_ONLY tests but never hides what is drawn after it (glows,
   ground effects); ON_TOP ignores depth (markers that show through everything); HIDDEN draws only where something
   nearer already covers it (x-ray). ON_TOP and HIDDEN go in the overlay layer unless a layer is given. */
enum { ARC_DEPTH_DEFAULT = 0, ARC_DEPTH_TEST_ONLY = 1, ARC_DEPTH_ON_TOP = 2, ARC_DEPTH_HIDDEN = 3 };
/* layers, in drawing order inside a pass: BACKGROUND (sky domes, backdrops), OPAQUE (solid meshes), then immediate
   triangles and lines, TRANSPARENT (see-through and additive, far to near), OVERLAY (last: markers, x-ray, gizmos).
   AUTO picks OPAQUE or TRANSPARENT from the style (OVERLAY for ON_TOP / HIDDEN depth). */
enum { ARC_LAYER_AUTO = 0, ARC_LAYER_BACKGROUND = 1, ARC_LAYER_OPAQUE = 2, ARC_LAYER_TRANSPARENT = 3, ARC_LAYER_OVERLAY = 4 };
ARC_API void arc_draw_mesh_styled(arc_mesh m, arc_m4 model, const arc_mesh_style *style);
/* 0.8.8: the posed draw with a whole arc_mesh_style (outline, x-ray, recolour, paint mask, dissolve, ...): the same as
   arc_draw_mesh_styled with st->anim and st->pose set to a and pose. NULL st = plain. */
ARC_API void arc_draw_mesh_posed_styled(arc_mesh m, arc_m4 model, arc_anim a, const arc_pose *pose, const arc_mesh_style *st);
/* Immediate geometry: triangles rebuilt every frame (procedural walls, tubes, trails).
   Lit like meshes, drawn double-sided. Use meshes for anything static and repeated. */
ARC_API void arc_draw_triangles(const arc_vertex *v, int count);           /* count = vertices, multiple of 3 */
ARC_API void arc_draw_tri(arc_v3 a, arc_v3 b, arc_v3 c, uint32_t rgb);     /* flat normal from the winding */
ARC_API void arc_draw_quad3(arc_v3 a, arc_v3 b, arc_v3 c, arc_v3 d, arc_v3 normal, uint32_t rgb);  /* normal zero = from winding */
ARC_API void arc_draw_box(arc_v3 lo, arc_v3 hi, uint32_t rgb);              /* solid axis-aligned box (instanced) */
/* Quick shapes (use built-in meshes) */
ARC_API void arc_draw_cube(arc_v3 center, arc_v3 size, uint32_t rgb);
ARC_API void arc_draw_sphere(arc_v3 center, float radius, uint32_t rgb);
/* 3D lines (unlit, drawn after meshes, depth-tested) */
ARC_API void arc_draw_line(arc_v3 a, arc_v3 b, uint32_t rgb);
/* Depth offset for lines (0.6.2): lines drawn after this are pushed `fraction` further from the current camera
   along each point's own line of sight (0 = off; 0.3 = 30% further away). Each point lands on the same pixel, so a
   line still looks as if it runs through the models it was placed on, but it sits behind them and never cuts
   across them: guide rings, grids and outlines on busy scenes. Perspective cameras push away from the eye,
   orthographic ones straight back. Set the camera first; it lasts until changed and resets to 0 each frame. */
ARC_API void arc_set_line_depth_push(float fraction);
/* Thick and glowing lines (0.10.11). arc_set_line_width(px): 3D lines drawn after it are px pixels wide on the screen (or
   render target), whatever their distance, with a soft one-pixel edge; 1 (the default) is the plain one-pixel line.
   arc_set_line_glow(x): their colour is multiplied by x (1 = as given): above 1 they pass the bloom threshold of
   arc_post's bloom and glow, like emissive meshes (1..64; affects thin lines too). arc_set_line_cap: the ends of thick
   lines, 3D and 2D (square, the 3D default: half the width past each end; round; butt: stop at the end, the 2D
   default). All three stay until changed. Thick lines are depth tested but write no depth, so they never hide each
   other; frame.lines reports the frame's counts and widest width. arc_draw_lines: count points taken in pairs (a
   ship's edges), each moved by model. The limit is 131,072 thin lines and about 9,000 thick ones a frame. */
typedef enum { ARC_LINE_CAP_SQUARE = 0, ARC_LINE_CAP_ROUND = 1, ARC_LINE_CAP_BUTT = 2 } arc_line_cap;
ARC_API void  arc_set_line_width(float pixels);
ARC_API void  arc_set_line_glow(float intensity);
ARC_API void  arc_set_line_cap(arc_line_cap cap);
ARC_API float arc_line_width(void);
ARC_API void  arc_draw_lines(const arc_v3 *pts, int count, arc_m4 model, uint32_t rgb);
ARC_API void arc_draw_box_lines(arc_v3 lo, arc_v3 hi, uint32_t rgb);
ARC_API void arc_draw_grid(float half_size, float step, uint32_t rgb);

/* 2D overlay in screen pixels (origin top-left), drawn after 3D in call order. */
ARC_API void arc_draw_rect(float x, float y, float w, float h, uint32_t argb_or_rgb);
ARC_API void arc_draw_rect_lines(float x, float y, float w, float h, uint32_t rgb);
ARC_API void arc_draw_line2d(float x0, float y0, float x1, float y1, float thickness, uint32_t rgb);
/* 0.10.13 glowing 2D lines, one quad each: count points taken in pairs; width: the bright core in pixels (soft edges);
   glow: the halo on each side as a multiple of the width (0 = none); halo_alpha: the halo's strength next to the core
   (0..1), fading to nothing at its edge. 6 vertices a segment, against 12 for a halo and a core drawn separately.
   frame.lines.lines2d counts segments. (Core share and halo strength go in 16 steps each.) */
ARC_API void arc_draw_lines2d(const arc_v2 *pts, int count, float width, float glow, float halo_alpha, uint32_t rgb);   /* 1.5 px and wider: soft edges (0.10.11) */
/* Nine-slice: the texture's corners (src_border texels square) drawn dst_border pixels square and unstretched,
   its edges stretched one way, its middle both ways, to fill x, y, w, h. Frames, panels and buttons of any size.
   Corners shrink when the rect is smaller than two borders. (0.6.1) */
ARC_API void arc_draw_nine(arc_texture t, float x, float y, float w, float h, float src_border, float dst_border, uint32_t tint);
ARC_API void arc_draw_sprite(arc_texture t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tint);
/* Built-in 8x8 font. scale 1 = 8px tall. Supports \n. Returns width in pixels. */
ARC_API float arc_draw_text(float x, float y, float scale, uint32_t rgb, const char *text);
ARC_API float arc_text_width(float scale, const char *text);
ARC_API float arc_draw_textf(float x, float y, float scale, uint32_t rgb, const char *fmt, ...);
/* Aligned and decorated text (built-in font). (x, y) is the anchor the flags describe: ARC_TEXT_CENTER/RIGHT
   (horizontal; default left), ARC_TEXT_MIDDLE/BOTTOM (vertical; default top), ARC_TEXT_SHADOW (a dark copy one
   step down-right), ARC_TEXT_OUTLINE (dark all round). Returns the width.
   ARC_TEXT_RICH (0.7) reads markup (see arc_rich_draw); arc_font_draw_aligned takes the same flags. */
enum { ARC_TEXT_CENTER = 1, ARC_TEXT_RIGHT = 2, ARC_TEXT_MIDDLE = 4, ARC_TEXT_BOTTOM = 8, ARC_TEXT_SHADOW = 16, ARC_TEXT_OUTLINE = 32, ARC_TEXT_RICH = 64,
       ARC_TEXT_EXACT = 128 };   /* EXACT (0.10.12): the built-in font at the scale and place given, not snapped */
/* 0.10.12: the built-in 8x8 font drops rows below scale 1 and on half pixels ("DOCK" read "DUCK"). It is drawn on whole
   pixels (after alignment), and arc_text_fit_scale returns whole sizes from 1 up. arc_text_snap_builtin: ARC_TEXT_SNAP_PIXELS
   (the default), ARC_TEXT_SNAP_SIZES (sizes of 1 and more rounded to whole numbers as well; arc_text_width / _height
   agree), ARC_TEXT_SNAP_OFF (as given, the old behaviour). ARC_TEXT_EXACT for one draw. Baked fonts are unchanged. */
enum { ARC_TEXT_SNAP_OFF = 0, ARC_TEXT_SNAP_PIXELS = 1, ARC_TEXT_SNAP_SIZES = 2 };
ARC_API void arc_text_snap_builtin(int mode);
ARC_API float arc_draw_text_ex(float x, float y, float scale, uint32_t rgb, int flags, const char *text);
ARC_API float arc_text_height(float scale, const char *text);
/* the largest built-in-font scale (up to max_scale) at which text fits max_width (for fitting labels) */
ARC_API float arc_text_fit_scale(const char *text, float max_width, float max_scale);
/* 0.8.2: word-wrapped text in a column `width` pixels wide starting at (x, y). Lines break at spaces and '\n'; a word
   wider than the column is split. Flags: ARC_TEXT_CENTER/RIGHT align each line in the column, MIDDLE/BOTTOM place the
   block's middle/bottom at y, SHADOW, OUTLINE (not RICH). Returns the height used; arc_text_wrapped_height measures
   without drawing (for sizing boxes). Line spacing as arc_draw_text. */
ARC_API float arc_draw_text_wrapped(float x, float y, float width, float scale, uint32_t rgb, int flags, const char *text);
ARC_API float arc_text_wrapped_height(float width, float scale, const char *text);

/* ---- Bitmap fonts from TTF, baked offline by tools/font_bake.py into .arcf (one file per pixel size) ----
   Glyphs are placed exactly as raylib's LoadFontEx/DrawTextEx place them. (x, y) is the top of the line.
   Text is UTF-8; a codepoint the font lacks draws as '?'. */
typedef struct { uint32_t id; } arc_font;
ARC_API arc_font arc_font_load(const char *path);
ARC_API arc_font arc_font_from_memory(const uint8_t *data, size_t size);
ARC_API void     arc_font_destroy(arc_font f);
ARC_API int      arc_font_size(arc_font f);                                  /* the pixel size it was baked at (= line height) */
/* 0.10.1 distance-field fonts (tools/font_bake.py --sdf): one .arcf drawn sharp at any size: scale = wanted px /
   arc_font_size (e.g. a 48 px bake drawn at 17.5 px: scale 17.5f / 48). The edge is smoothed over one screen pixel
   on every renderer; outline and shadow flags work as for bitmap fonts. 3D billboard text keeps the field's soft
   edge. Lines of baked-font text start on whole pixels (arc_text_snap, on by default) so sharp bitmaps stay sharp. */
ARC_API bool     arc_font_is_sdf(arc_font f);
ARC_API void     arc_text_snap(bool on);
ARC_API bool     arc_font_has(arc_font f, uint32_t codepoint);
ARC_API float    arc_font_draw(arc_font f, float x, float y, uint32_t tint, const char *utf8);     /* returns width drawn */
ARC_API float    arc_font_draw_ex(arc_font f, float x, float y, float scale, float spacing, uint32_t tint, const char *utf8);
ARC_API float    arc_font_width(arc_font f, float scale, float spacing, const char *utf8);
ARC_API float    arc_font_draw_aligned(arc_font f, float x, float y, float scale, uint32_t tint, int flags, const char *utf8);   /* ARC_TEXT_* */
/* 0.8.2: word-wrapped text in a baked font, as arc_draw_text_wrapped (lines arc_font_size * scale apart) */
ARC_API float    arc_font_draw_wrapped(arc_font f, float x, float y, float width, float scale, uint32_t tint, int flags, const char *utf8);
ARC_API float    arc_font_wrapped_height(arc_font f, float width, float scale, const char *utf8);
ARC_API void     arc_draw_billboard_text_font(arc_font f, arc_v3 pos, float height, uint32_t rgb, uint32_t bg_argb, int flags, const char *utf8);   /* 3D text in a loaded font */
ARC_API void     arc_font_draw_glyph(arc_font f, uint32_t codepoint, float x, float y, float scale, uint32_t tint);
ARC_API float    arc_font_advance(arc_font f, uint32_t codepoint, float scale);
ARC_API uint32_t arc_utf8_next(const char **s);    /* decode one codepoint and advance *s (0 at the end) */
/* One glyph, for drawing text yourself (rotated, through your own transforms): its rect in the atlas texture,
   where its top-left goes relative to the pen (x, line top), and how far the pen moves. Missing -> '?'. */
typedef struct { arc_texture texture; int atlas_w, atlas_h; float sx, sy, sw, sh, ox, oy, advance; } arc_glyph;
ARC_API bool     arc_font_glyph(arc_font f, uint32_t codepoint, arc_glyph *out);

/* ---- Rich text (0.7): markup inside one string, only read by these functions, ARC_TEXT_RICH and arc_ui_set_rich ----
     [c=FF8000]orange[/c]   colour (RRGGBB, or AARRGGBB); nests; [/c] goes back to the colour before
     [icon=coin]            a registered icon, one line tall, as wide as its picture's aspect
     [key=F] [key=SPACE]    a keycap with the key's name; [key=PAD_A].. [key=PAD_Y] draw the pad's coloured buttons
     [[                     a literal '['. Anything else in brackets is drawn as it is.
   f {0} = the built-in font (scale 1 = 8 px), else that font (scale 1 = its size). Lines split at '\n'. Plain text
   draws and measures exactly like arc_draw_text / arc_font_draw_ex. Flags are ARC_TEXT_* (alignment, shadow,
   outline: icons and keycaps get no shadow). Returns the width; widths and heights include icons and keycaps. */
ARC_API float  arc_rich_draw(arc_font f, float x, float y, float scale, uint32_t rgb, int flags, const char *text);
ARC_API float  arc_rich_width(arc_font f, float scale, const char *text);
ARC_API float  arc_rich_height(arc_font f, float scale, const char *text);
ARC_API void   arc_rich_icon(const char *name, arc_texture t, float sx, float sy, float sw, float sh);   /* sw or sh 0 = the whole texture; up to 64 names */
ARC_API size_t arc_rich_strip(const char *text, char *out, size_t cap);   /* the plain text: tags dropped, [key=F] -> F; returns its length */

/* ---- 2D extras: blend modes, clipping, triangles, rotated sprites ---- */
typedef enum { ARC_BLEND_ALPHA = 0, ARC_BLEND_ADD, ARC_BLEND_MULTIPLY, ARC_BLEND_NONE } arc_blend;
ARC_API void      arc_set_blend(arc_blend b);       /* applies to following 2D draws; ALPHA by default each frame */
ARC_API arc_blend arc_get_blend(void);
/* 2D offsets (0.10.13): 2D drawn after arc_push_offset2d(x, y, w, h) is moved by (x, y) pixels and, when w and h are
   above 0, clipped to that area (inside any clip already set); pushes nest up to 8 deep and add up; arc_pop_offset2d
   undoes the last. With the safe area: arc_rectf sa = arc_safe_area(); arc_push_offset2d(sa.x, sa.y, sa.w, sa.h); draw
   a layout for a sa.w x sa.h window from (0, 0); arc_pop_offset2d(). frame boxes report where things land. The mouse
   is not moved: subtract arc_offset2d() (the total in force) for hit tests in draw, or the safe area's x, y in tick.
   Offsets left pushed are dropped at the end of the frame (with a hint). */
ARC_API void      arc_push_offset2d(float x, float y, float w, float h);
ARC_API void      arc_pop_offset2d(void);
ARC_API arc_v2    arc_offset2d(void);
ARC_API void      arc_set_clip(float x, float y, float w, float h);   /* cut off 2D draws outside this rect (pixels of the current target) */
ARC_API void      arc_clear_clip(void);
typedef struct { float x, y, u, v; uint32_t color; } arc_vertex2d;   /* color 0xAARRGGBB, alpha 0 = opaque (see arc_rgba) */
ARC_API void      arc_draw_triangles2d(arc_texture t, const arc_vertex2d *v, int count);   /* t {0} = untextured */
/* Draw part of a texture. src rect in texture pixels (negative sw/sh flip it). The point (ox, oy) of the
   destination rect (size dw x dh) is placed at (dx, dy), and the rect rotates around it by `radians`. */
ARC_API void      arc_draw_texture_ex(arc_texture t, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh,
                              float ox, float oy, float radians, uint32_t tint);
ARC_API void      arc_texture_set_smooth(arc_texture t, bool smooth);   /* bilinear (true) or sharp pixels (false) */
ARC_API void      arc_texture_destroy(arc_texture t);

/* ---- Render targets: draw into a texture, then draw that texture (UI canvases, minimaps, pixel-art scaling) ---- */
ARC_API arc_texture arc_target_create(int w, int h, bool smooth);
/* Until arc_target_end, every draw (2D and 3D) goes into `target`. Targets nest. clear: fill with argb first
   (alpha byte 0 = transparent here). Each pass uses the camera and lights set while it is current. */
ARC_API void        arc_target_begin(arc_texture target, bool clear, uint32_t argb);
ARC_API void        arc_target_end(void);
ARC_API int         arc_target_width(void);      /* size of what is being drawn into now (the screen outside any target) */
ARC_API int         arc_target_height(void);
/* 0.10.88 what a target held when the last frame was finished: width x height x 4 bytes, RGBA, top row first. Drawn into in this frame: ask in the next
   one. It waits for the graphics card (a millisecond or so): for a photograph or a map to keep, not for every frame. false: not a target, nothing drawn
   (headless without --render-all). */
ARC_API bool        arc_target_read(arc_texture target, uint8_t *rgba);

/* ---- 0.10.2 split-screen: several views of one world in one window ----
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
   viewports and cameras); arc_viewport_at tells which one that is. Players and pads: see docs/split-screen.md. */
#define ARC_MAX_VIEWPORTS 4
ARC_API void arc_viewport_begin(int x, int y, int w, int h);
ARC_API void arc_viewport_end(void);
ARC_API int  arc_viewport_current(void);   /* index of the viewport being drawn (in begin order), -1 outside */
ARC_API int  arc_viewport_count(void);     /* viewports this frame so far (in draw), else last frame's */
ARC_API bool arc_viewport_rect(int index, int *x, int *y, int *w, int *h);   /* its window rectangle (as above) */
/* the viewport under window pixel px (-1: none); local (may be NULL) = px in that viewport's pixels */
ARC_API int  arc_viewport_at(arc_v2 px, arc_v2 *local);
/* a world point to window pixels through viewport index's camera (false: behind it) */
ARC_API bool arc_viewport_world_to_screen(int index, arc_v3 p, arc_v2 *out);

/* Save the last rendered frame as PNG (works in every backend, including headless). */
ARC_API bool arc_screenshot(const char *path);   /* .png, or .jpg/.jpeg (quality 90: a 1920x1080 shot is well under 1 MB) */
/* Save a screenshot once the current frame has been drawn (from tick or draw; works headless and in
   immediate mode). Prints "ARC ok shot PATH" like the agent command. */
ARC_API void arc_screenshot_after_frame(const char *path);
/* 0.10.1 contact sheets for art review: register meshes in draw() with arc_sheet_add (it only records while the
   `sheet` command collects, so it costs nothing otherwise); `sheet FILE.png [COLS] [cell WxH] [bg RRGGBB|transparent]
   [margin M]` draws each in its own cell, framed by arc_camera_fit from the front (a little above and to the right),
   under the same light, with its label underneath, and prints "ARC sheet {cells...}". Cells are at most the window's
   size. Posed meshes are framed by their bind-pose box. `shot FILE.png crop [MARGIN]` trims a screenshot to what
   differs from its corner colour. */
ARC_API void arc_sheet_add(arc_mesh mesh, arc_m4 model, const arc_mesh_style *style, const char *label);
ARC_API int  arc_sheet_count(void);   /* items registered while collecting */

typedef struct {
    int draw_calls, instances, triangles, lines, quads, passes;
    float cpu_ms, frame_ms;          /* this frame */
    float tick_ms;                   /* last tick */
    double avg_frame_ms;             /* rolling */
    const char *backend;             /* "d3d11", "gl33", "webgl2", "soft" */
    int dropped;                     /* draws dropped this frame because a per-frame limit was full (0.6.4); the first
                                        time each limit fills, an "ARC error draw limit" line names it */
    /* 0.7.1 (zero when the features are not used) */
    int culled;                      /* mesh draws skipped this frame: their cell (arc_set_draw_cell) was not visible,
                                        or a static batch chunk was outside the view */
    int lod_instances[4];            /* instances of meshes that have LODs, by the level drawn (0 = the full mesh) */
    int cells_visible;               /* cells seen from the last camera the cells were worked out for */
    int static_draws;                /* merged meshes drawn by arc_static_draw this frame */
    int textures, textures_compressed;   /* 0.7.1: textures alive, of which stored block-compressed on the GPU */
    long long texture_bytes;         /* 0.7.1: their GPU memory (estimate: RGBA8 4 bytes a texel and +1/3 with mipmaps,
                                        compressed as stored; render targets included) */
    int vertices_2d, vertices_2d_max;   /* 0.10.13: 2D vertices this frame and the limit (arc_app.max_2d_vertices):
                                        lower the detail before vertices_2d reaches it */
    int out_of_view, hidden;         /* 0.10.67 mesh instances left out of the picture (they still cast shadows): outside the view; behind others (arc_set_occlusion_culling) */
    int materials_sent, materials_same;   /* 0.11.9 mesh batches of the last frame whose material went to the graphics card / that had the one of the batch before them, so nothing was sent (not in the software renderer) */
    int short_batches;               /* 0.11.6 mesh batches the last frame drew with a short version of the mesh shader (Direct3D 11; 0 elsewhere): see below */
    float gpu_ms;                    /* 0.10.69 the graphics card's own time for a frame, a few frames ago (0: not measured; see arc_set_gpu_timing) */
    const char *gpu;                 /* 0.10.69 the graphics card's name, "" with the software renderer */
    int shadow_casters, shadow_skipped;   /* 0.10.68 meshes drawn into shadow maps (once for each sun slice or lamp face they are in) / left out there: outside it, or their shadow falls out of view */
} arc_gfx_stats;
ARC_API arc_gfx_stats arc_stats(void);
/* 0.11.6 Direct3D 11 draws most batches with short versions of its mesh shader by itself; the picture stays the same. 0.11.7: there is one for
   each kind of batch and set of things that are on around it (lamps, environment map, light grid, wet ground, world mask, a mirror pass) or in
   its mesh (detail map, hex tiling, parallax, a melting level of detail). Plain ones are there from the start; the others are made in the
   background when a game first needs them, about a second each, and kept in its save folder; the whole shader draws meanwhile. Always the
   whole shader: paint maps, patterns, glow masks, texture layers by draw, cutaways, a mesh that shows the planar reflection, holograms,
   dissolving, outlines. `--full-shaders` or the command `full_shaders on|off` draws everything with the whole one, to compare. */
/* 0.10.69: measure how long the graphics card works on each frame (stats.gpu_ms; Direct3D 11 and desktop OpenGL). frame_ms is the longer of
   the CPU's and the card's work and waits for the screen too, so this is the number to watch when comparing effects. On by itself while the
   FPS overlay shows (it has a line for it). */
ARC_API void arc_set_gpu_timing(bool on);
/* 0.11.3 drawing quality, for slow phones and small laptops. Level 0 draws all the game asked for. From level 1 the screen's 3D is drawn with fewer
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
   frame.quality; the FPS overlay shows it. */
#define ARC_QUALITY_LEVELS 5
ARC_API void arc_set_quality(int level);
ARC_API void arc_set_quality_auto(float fps, int lowest);
ARC_API int  arc_quality(void);                  /* the level now */
ARC_API bool arc_quality_is_auto(void);
/* The engine's FPS overlay (top left): frame rate, frame-time percentiles and the worst frame of the last 10 s,
   frame/CPU/tick times, draw calls, triangles and a frame-time graph (green 60+, amber 30+, red below; it rescales
   so spikes fit, with a line at the 99th percentile). Also --fps, the `fps` command, or F3 with --dev /
   arc_app.dev_keys. */
ARC_API void arc_show_fps(bool on);
ARC_API bool arc_fps_shown(void);
/* Frame times (ms between rendered frames) over the last 10 seconds (600 frames). p99 is the time 1 frame in 100
   is slower than; low1_fps = 1000 / p99 ("1% low"). samples = 0 until a frame has been rendered. */
typedef struct { float avg, p50, p95, p99, max, max_1s, low1_fps; int samples; } arc_frame_times;
ARC_API arc_frame_times arc_get_frame_times(void);
/* Frame budget (0.7.1): where the time of a frame goes, against a target frame time. The FPS overlay shows it as bars
   (a part over the whole budget is red; when the frame is over, its biggest part is amber), `stats` prints it and
   `dump` has it as "budget". Parts: tick (game logic, all ticks of the frame), draw (draw(): building the draw queue,
   with the UI), sort (ARC batching the queue), submit (the renderer: on GPUs handing the frame over, in the soft
   renderer all the drawing), present (swap / vsync wait: where the GPU's time shows up), audio (ARC's audio work per
   tick and the mixer), other (the rest of the frame). zones: the game's own ARC_PROF zones (they are inside tick or
   draw), largest first. Values are smoothed over about half a second. Display only: nothing here changes the game. */
typedef struct {
    float budget_ms;                 /* the target: arc_set_frame_budget, else 16.67 (60 Hz) */
    float frame_ms;                  /* time between frames */
    float tick_ms, draw_ms, sort_ms, submit_ms, present_ms, audio_ms, other_ms;
    int zone_count; const char *zone_name[8]; float zone_ms[8];
    bool over;                       /* frame_ms > budget_ms */
} arc_frame_budget;
ARC_API arc_frame_budget arc_get_frame_budget(void);
ARC_API void arc_set_frame_budget(float ms);   /* e.g. 8.33 for 120 Hz; 0 = the default */

/* ---- Scene speed-ups (0.7.1): cells and portals, levels of detail, static batches, view tests ----------------------
   All optional: a game that calls none of these draws exactly as before. They work in every renderer (they decide
   what is queued; the renderers draw it as usual).

   View tests against the current camera (the one set last with arc_set_camera, for the pass being drawn): */
ARC_API bool arc_sphere_visible(arc_v3 center, float radius);   /* false only when it is surely outside the view */
ARC_API bool arc_aabb_visible(arc_v3 lo, arc_v3 hi);
/* Cells and portals: rooms (cells: one or more boxes under an id) joined by portals (doorways: a box, usually flat,
   between two cells) the game opens and closes. From the camera's cell, ARC walks through open portals, narrowing the
   view to each portal's rectangle on screen, to find which cells can be seen. A camera outside every cell (top-down
   views over a deck) sees each cell whose box is in view. Meshes drawn after arc_set_draw_cell(id) belong to that
   cell and are not queued while it cannot be seen (0 = no cell: always drawn; it resets to 0 every frame). Particles,
   decals, trails and billboards are never culled this way. The answer is worked out on demand for each camera and kept
   until the camera, the cells or a portal change. Note: a hidden cell's meshes cast no shadows either (keep shadow
   casters that reach through doorways untagged). Agents: `cells` prints what is seen, `cells off` / `cells on` turns
   the culling off and on, `cells draw` toggles a wireframe of cells (green seen, grey hidden) and portals (yellow
   open, red closed). */
#define ARC_MAX_CELLS 1024                                   /* ids 1 .. 1023 */
ARC_API void arc_cell_add(int id, arc_v3 lo, arc_v3 hi);     /* add a box to cell id (L-shaped rooms: several boxes) */
ARC_API int  arc_portal_add(int cell_a, int cell_b, arc_v3 lo, arc_v3 hi);   /* returns the portal (1..), 0 if full; open */
ARC_API void arc_portal_set_open(int portal, bool open);
ARC_API bool arc_portal_is_open(int portal);
ARC_API void arc_cells_clear(void);                          /* forget every cell and portal */
ARC_API int  arc_cell_at(arc_v3 p);                          /* the smallest cell box holding p (its id), 0 if none */
ARC_API bool arc_cell_visible(int id);                       /* from the current camera; id 0 = true */
ARC_API int  arc_cells_visible_count(void);
/* The same for any camera and view size, with no drawing state (tick-safe): fills bits (ARC_MAX_CELLS / 32 words,
   bit id set = seen) and returns how many cells are seen. */
ARC_API int  arc_cells_compute(const arc_camera *c, float view_w, float view_h, uint32_t *bits);
ARC_API void arc_set_draw_cell(int id);
ARC_API int  arc_get_draw_cell(void);
ARC_API void arc_cells_set_culling(bool on);                 /* default on; off = tagged meshes always drawn */
ARC_API void arc_cells_debug_draw(void);                     /* the wireframe above, as 3D lines now */
/* 0.10.67 culling without any setting up. Meshes outside the view are left out by themselves. arc_set_occlusion_culling(true) also leaves out
   those wholly behind others: rooms behind walls, a town behind its first row of houses. The biggest solid meshes near the camera are
   drawn into a small depth picture on the CPU each frame (about 0.5 to 1.5 ms), so turn it on where a lot is hidden, not for open
   fields. Hidden things keep their shadows, and nothing of the game may depend on it (it is only about drawing).
   - What hides: solid, unposed meshes without holes in their texture, up to 12,000 triangles each. arc_mesh_set_occluder(m, 1) says a mesh
     does (a texture ARC can't look into, a bigger mesh), -1 that it never does; 0 = ARC decides.
   - What is hidden goes by whole meshes: merge a level in pieces (arc_static_set_chunk), not as one.
   - Seen through a gap a pixel or so wide between two walls, what is close behind it may be missing (what lies beyond shows).
   - Not left out: arc_instances buffers, custom vertex shaders, clouds of over 20,000 small meshes.
   Shadow maps too draw only what matters (0.10.68): a mesh is left out of a sun slice or a lamp's face when it is outside it, or when its
   shadow falls nowhere in view, and a lamp whose reach is out of view draws no shadows at all.
   stats.out_of_view and stats.hidden (stats.shadow_casters and shadow_skipped) count them; the `cull` command prints them, `cull off` / `view` / `on` switch it to compare. */
ARC_API void arc_set_occlusion_culling(bool on);
ARC_API bool arc_occlusion_culling(void);
ARC_API void arc_mesh_set_occluder(arc_mesh m, int mode);
/* Levels of detail: lower-detail meshes drawn in place of `base` for instances that look small. Up to 3 levels
   (1..3) besides the base. With arc_mesh_set_lod, level k is used when the instance's bounding sphere covers less than
   screen_size of the view's height (0.1 = a tenth; the same across field of view and resolution); with
   arc_mesh_set_lod_distance, when the sphere's centre is further than `distance` from the camera. Each level's
   threshold must be smaller (or further) than the one before. lod {0} removes a level. Picked per instance as it is
   queued, so shadows use the same level. Each level is a mesh of its own (texture, material, shadow casting): a level
   with no texture or material borrows the base's when set. Destroying a mesh removes it from any LOD list. */
ARC_API void arc_mesh_set_lod(arc_mesh base, int level, arc_mesh lod, float screen_size);
ARC_API void arc_mesh_set_lod_fade(arc_mesh base, bool on);   /* 0.10.80: levels set with arc_mesh_set_lod melt into each other over the next 16% of size instead of swapping
                                       (both are drawn meanwhile). After arc_mesh_set_lod; on for arc_plant_make's. Plain arc_draw_mesh and scatters */
/* 0.10.81 far away, a mesh as a flat picture of itself: two triangles instead of thousands, and because the picture is taken of the mesh, it matches it.
   Taken once, here, from 16 sides at 3 heights; `pixels` is the size of each (0 = 128; -1 takes the cut-out away). The mesh melts into its picture where it is
   about that size on the screen, so more pixels keep the mesh longer; arc_set_lod_bias moves it for every mesh. The picture takes sun, lamps, shadows, wet
   and snow as the mesh does, sways with it, and the shadow goes on being the mesh's. For things that stand upright and do not change: trees (your own
   models too), bushes, rocks, houses. Plain arc_draw_mesh, arc_draw_mesh_instances and scatters. With levels of detail as well
   (arc_mesh_set_lod) those come first. Memory: 2 MB of pictures at 64 pixels, 8 MB at 128.
   false (and a line in the log) for skinned meshes, ones with a custom shader or a compressed texture. */
ARC_API bool arc_mesh_set_cutout(arc_mesh m, int pixels);
ARC_API void arc_mesh_set_lod_distance(arc_mesh base, int level, arc_mesh lod, float distance);
/* Quality setting: bias 2 keeps detail to twice the distance, 0.5 drops it at half (0 = 1). force: -1 automatic, else
   always draw that level (or the nearest the mesh has): for tests and comparisons. Agents: `lod`, `lod bias X`,
   `lod force N`. */
ARC_API void arc_set_lod_bias(float bias);
ARC_API void arc_set_lod_force(int level);
ARC_API int  arc_mesh_lod_level(arc_mesh base, arc_m4 model);   /* the level an instance would get from the current camera */
/* Static batches: many draws that never move (a level's walls and floor tiles) handed over once and merged into a few
   big meshes, one per texture and material (and per cell, and per chunk with arc_static_set_chunk), each drawn with one
   call. The draw's tint is baked into the vertex colours; mirrored matrices are fine; materials, textures (also those
   .arcm files bring) and shadow casting come from the source meshes, which must stay alive while the batch is used
   (skinned meshes are refused). Nothing is merged until arc_static_build; build again after adding or clearing.
   arc_static_draw skips chunks outside the view (not while shadows are on: they may cast into view). */
typedef struct { uint32_t id; } arc_static;
ARC_API arc_static arc_static_create(void);
ARC_API void arc_static_add(arc_static s, arc_mesh m, arc_m4 model, uint32_t tint);
ARC_API void arc_static_add_cell(arc_static s, arc_mesh m, arc_m4 model, uint32_t tint, int cell);   /* -1 = arc_cell_at(its centre) */
ARC_API void arc_static_set_chunk(arc_static s, float size);   /* also split on an x/z grid this size (finer culling); 0 = none */
ARC_API bool arc_static_build(arc_static s);
ARC_API void arc_static_draw(arc_static s);
ARC_API void arc_static_clear(arc_static s);      /* forget the items (what was built stays until the next build) */
ARC_API void arc_static_destroy(arc_static s);
ARC_API int  arc_static_mesh_count(arc_static s); /* merged meshes from the last build */
ARC_API int  arc_static_item_count(arc_static s);

/* ======================================================================== */
/* Audio: synth effects, sound files, streamed music, 32-voice mixer       */
/* ======================================================================== */

typedef enum { ARC_WAVE_SQUARE, ARC_WAVE_SAW, ARC_WAVE_SINE, ARC_WAVE_NOISE, ARC_WAVE_TRIANGLE } arc_wave;
typedef struct {
    arc_wave wave;
    float freq, freq_end;     /* Hz; slides linearly from freq to freq_end */
    float attack, sustain, decay;   /* seconds */
    float volume;             /* 0..1 */
    float duty;               /* square duty 0..1 (0 = 0.5) */
    float vibrato_hz;         /* pitch wobble rate (0 = none) */
    float vibrato_depth;      /* wobble size in semitones */
} arc_sfx;                    /* note: volume 0 means the default 0.5; use a tiny value for near-silence */
typedef struct { uint32_t id; } arc_sound;
ARC_API arc_sound arc_sound_make(const arc_sfx *s);                     /* render a synth effect into a sample */
ARC_API arc_sound arc_sound_from_pcm(const int16_t *mono, int frames, int rate);
ARC_API arc_sound arc_sound_load(const char *path);                     /* .mp3, .opus (0.10.24), .qoa or 16-bit .wav, mono or stereo, any rate */
ARC_API arc_sound arc_sound_from_memory(const uint8_t *data, size_t size);
ARC_API float     arc_sound_length(arc_sound s);                        /* seconds */
/* Playing a sound returns a voice: change or stop it while it plays. A voice handle goes stale (and the
   calls below do nothing) once the sound ends or its voice is reused. 32 voices; the oldest is reused. */
typedef struct { uint32_t id; } arc_voice;
ARC_API arc_voice arc_play(arc_sound s, float volume, float pan);       /* pan -1..1 */
/* pitch: playback speed (1 = normal, 2 = an octave up); loop: repeat until arc_voice_stop */
ARC_API arc_voice arc_play_ex(arc_sound s, float volume, float pan, float pitch, bool loop);
/* 0.10.14: pitch 1 +/- pitch_var at random (0.1 = 10%), so repeated shots, hits and footsteps don't sound the same.
   The randomness is ARC's own, for looks: the game's arc_rand_* sequence and its replays are untouched */
ARC_API arc_voice arc_play_var(arc_sound s, float volume, float pan, float pitch_var);
ARC_API void      arc_voice_stop(arc_voice v);
ARC_API void      arc_voice_set_volume(arc_voice v, float volume);
ARC_API void      arc_voice_set_pan(arc_voice v, float pan);
ARC_API void      arc_voice_set_pitch(arc_voice v, float pitch);
ARC_API bool      arc_voice_playing(arc_voice v);
ARC_API void      arc_set_master_volume(float v);
/* Positional sound: place voices in the world and the mixer pans and fades them from where the listener is
   (usually the camera: arc_set_listener(cam.eye, target - eye, up)). Volume falls off from min_dist (full) to
   max_dist (silent); defaults 1 and 40 units, changed for new voices by arc_set_audio_range. Moving voices:
   arc_voice_set_position every tick. Gains update after each tick. */
ARC_API void      arc_set_listener(arc_v3 pos, arc_v3 forward, arc_v3 up);
ARC_API arc_voice arc_play_3d(arc_sound s, arc_v3 pos, float volume);
ARC_API arc_voice arc_play_3d_ex(arc_sound s, arc_v3 pos, float volume, float pitch, bool loop);
ARC_API void      arc_voice_set_position(arc_voice v, arc_v3 pos);
ARC_API void      arc_voice_set_range(arc_voice v, float min_dist, float max_dist);
ARC_API void      arc_set_audio_range(float min_dist, float max_dist);
/* Filters and space: a low-pass per voice (muffled: behind a wall, under water; hz 0 = off), one for everything
   (arc_set_master_lowpass: pause menus, explosions' deafness), and a room reverb that voices feed (music and
   streams stay dry). arc_set_reverb(0, 0) turns it off; room_size 0..1 (small room .. cavern). */
ARC_API void      arc_voice_set_lowpass(arc_voice v, float hz);
ARC_API void      arc_voice_set_reverb(arc_voice v, float send);   /* 0..1 (default 1) */
ARC_API void      arc_set_reverb(float mix, float room_size);      /* mix 0..1 */
ARC_API void      arc_set_master_lowpass(float hz);
/* Streams: PCM the game makes as it goes (synthesised music, speech), played back to back with no gaps.
   Push a chunk whenever arc_stream_queued() drops below what you want buffered (say half a second). */
typedef struct { uint32_t id; } arc_stream;
ARC_API arc_stream arc_stream_create(int rate, int channels);          /* channels 1 or 2 */
ARC_API void      arc_stream_push(arc_stream s, const int16_t *pcm, int frames);   /* interleaved if stereo */
ARC_API float     arc_stream_queued(arc_stream s);                     /* seconds not played yet */
ARC_API void      arc_stream_set_volume(arc_stream s, float volume);
ARC_API void      arc_stream_clear(arc_stream s);                      /* drop what is queued (stop at once) */
ARC_API void      arc_stream_destroy(arc_stream s);
/* The player's microphone (0.10.86), on Windows, Linux and the web: mono, 48,000 samples a second. Open it from a key or a click (a browser asks the
   player then: ARC_MIC_ASKING until they answer), and only when they want it: systems show that a microphone is on. Never opened while a recording
   plays back; headless runs have none, unless `--voice-mic tone:440` or `--voice-mic FILE.wav` stands in for it. What it hears is not part of the
   simulation: keep it out of the game's state. On a web page the browser takes out echo and noise; elsewhere use headphones or push to talk. */
typedef enum { ARC_MIC_OFF = 0, ARC_MIC_ASKING, ARC_MIC_READY, ARC_MIC_DENIED, ARC_MIC_NONE, ARC_MIC_UNSUPPORTED } arc_mic_state;   /* DENIED: refused by the player, the system or the page around the game; NONE: no microphone */
ARC_API bool          arc_mic_open(void);                          /* false: not now, see arc_mic_status */
ARC_API void          arc_mic_close(void);                         /* lets go of the device */
ARC_API arc_mic_state arc_mic_status(void);
ARC_API float         arc_mic_level(void);                         /* 0..1, for a meter: speech is about 0.5 to 0.9 */
ARC_API void          arc_mic_set_gain(float gain);                /* 1 as it comes; up to 16 for a quiet one, from the options (0.10.87) */
ARC_API int           arc_mic_read(int16_t *pcm, int max);         /* what it heard since the last read (at most the last second); returns samples */
/* Speech packed small (0.10.86): 20 ms (960 samples, mono, 48 kHz) at a time into kbps * 2.5 bytes, always as many: 32 kbit/s is 80 bytes, clear speech;
   16 is still easy to follow. The frames are Opus (CELT, up to 12 kHz). One arc_speech for each talker and each direction; frames go in order, a lost
   one as NULL: the voice goes on for a moment, then fades. arc_speech_reset at the start of a new sentence, on both sides. */
typedef struct { uint32_t id; } arc_speech;
#define ARC_SPEECH_FRAME 960
ARC_API arc_speech arc_speech_create(int kbps);                    /* 12..128; 64 at once */
ARC_API int        arc_speech_encode(arc_speech s, const int16_t *pcm, uint8_t *out, int cap);    /* ARC_SPEECH_FRAME samples; returns bytes, 0: cap too small */
ARC_API bool       arc_speech_decode(arc_speech s, const uint8_t *data, int bytes, int16_t *pcm); /* writes ARC_SPEECH_FRAME samples; false: filled in */
ARC_API void       arc_speech_reset(arc_speech s);
ARC_API void       arc_speech_destroy(arc_speech s);
/* Volume groups ("buses") for a sound-settings menu: every sound plays on one. Sounds default to SFX (set once with
   arc_sound_set_bus, or per play with arc_play_bus); music is on MUSIC; streams default to MUSIC. Bus volumes
   multiply in the mixer at once, even for voices already playing. arc_ui_sound_settings() draws the sliders;
   arc_audio_save_settings / _load_settings keep them with arc_save. */
typedef enum { ARC_BUS_SFX = 0, ARC_BUS_MUSIC, ARC_BUS_UI, ARC_BUS_VOICE, ARC_BUS_COUNT } arc_bus;
ARC_API void      arc_set_bus_volume(arc_bus bus, float volume);    /* 0..1 (up to 2) */
ARC_API float     arc_bus_volume(arc_bus bus);
ARC_API void      arc_sound_set_bus(arc_sound s, arc_bus bus);
ARC_API arc_voice arc_play_bus(arc_sound s, arc_bus bus, float volume, float pan);
ARC_API void      arc_stream_set_bus(arc_stream s, arc_bus bus);
ARC_API bool      arc_audio_save_settings(void);
ARC_API bool      arc_audio_load_settings(void);   /* false if nothing was saved */
/* Music: an .mp3, .opus or .qoa file kept compressed in memory and decoded while it plays. MP3 loops gaplessly when
   the file has a LAME/Info tag (LAME and FFmpeg write one); Opus (0.10.24) always does. ARC plays Opus's music mode
   (CELT) at 48 kHz, mono or stereo: make files with tools/audio_convert.py --opus (64 kbit/s: about 40% smaller than
   a 112 kbit/s MP3, and quicker to decode). Opus files in the speech modes (SILK) are refused with a message. */
typedef struct { uint32_t id; } arc_music;
ARC_API arc_music arc_music_load(const char *path);
ARC_API arc_music arc_music_from_memory(const uint8_t *data, size_t size);
ARC_API void      arc_music_play(arc_music m, bool loop);   /* from the start */
ARC_API void      arc_music_stop(arc_music m);
ARC_API void      arc_music_pause(arc_music m, bool paused);
ARC_API void      arc_music_set_volume(arc_music m, float volume);
ARC_API bool      arc_music_playing(arc_music m);
ARC_API float     arc_music_length(arc_music m);            /* seconds */
/* 0.10.13 a loop section: when the track loops it goes back to start_s and plays to end_s (seconds; 0 = the file's end),
   seamlessly; the first play still starts at 0, so an intro plays once. arc_music_set_loop(m, 0, 0) loops the whole
   file again. MP3s are decoded to start_s once, when this is called. arc_music_set_loop_fade: a crossfade of that many
   seconds (0..2) into the loop point, for sections that don't quite line up (0.08 is a good start): the jump then
   happens fade seconds before end_s while the end fades out over it. arc_music_position reads the place in the file. */
ARC_API void      arc_music_set_loop(arc_music m, float start_s, float end_s);
ARC_API void      arc_music_set_loop_fade(arc_music m, float seconds);
/* Variety and limits. A sound can vary each time it plays: pitch by up to +-semitones and volume down by up to
   volume_range (0.2 = 80..100%), drawn from the audio system's own generator (arc_audio_seed), never arc_rand_*, so
   the game's random stream is untouched. Limits: at most max_voices of a sound (or on a bus) at once; a play over
   the limit takes one of them (oldest or quietest) or, with ARC_STEAL_NONE, is refused (returns a stale voice).
   Priority: a play only takes voices of its own or lower priority (lowest first), for limits and when all 32
   voices are busy; finding none, it is refused. Everything 0 = as before. Stolen voices stop at once. */
typedef enum { ARC_STEAL_OLDEST, ARC_STEAL_QUIETEST, ARC_STEAL_NONE } arc_steal;
ARC_API void      arc_sound_set_variation(arc_sound s, float semitones, float volume_range);
ARC_API void      arc_sound_set_limit(arc_sound s, int max_voices, arc_steal steal);   /* 0 = no limit */
ARC_API void      arc_sound_set_priority(arc_sound s, int priority);                   /* default 0; higher keeps its voice */
ARC_API void      arc_bus_set_limit(arc_bus bus, int max_voices, arc_steal steal);     /* voices on the bus; 0 = no limit */
ARC_API void      arc_audio_seed(uint64_t seed);                                       /* the variation generator (default seed 1) */
ARC_API float     arc_audio_random(float lo, float hi);    /* from that generator: per-play variety of your own */
/* Ducking: a bus drops by db while a voice, stream or music on any of trigger_buses (a mask: 1 << ARC_BUS_VOICE)
   plays, e.g. music under speech: arc_bus_duck(ARC_BUS_MUSIC, 1 << ARC_BUS_VOICE, 9, 0.05f, 0.5f). attack and
   release: seconds to go all the way down and back up (straight lines in dB). db 0 = off. */
ARC_API void      arc_bus_duck(arc_bus bus, unsigned trigger_buses, float db, float attack, float release);
ARC_API float     arc_bus_ducked(arc_bus bus);             /* dB it is lowered by now */
/* Occlusion: how much is between a positional voice and the listener, 0 (clear) .. 1 (behind a wall). The hook is
   asked when a positional voice starts and after every tick (keep it cheap: one ray, or a cached answer); or set
   an amount on any voice yourself (the hook overrides it on positional voices). It is heard as a gain and a
   low-pass that glide over 50 ms (no zipper noise); fully occluded = arc_set_occlusion_filter (0.4, 800 Hz). */
typedef float (*arc_occlusion_fn)(arc_v3 from, arc_v3 to, void *user);   /* from: the sound, to: the listener */
ARC_API void      arc_set_occlusion(arc_occlusion_fn fn, void *user);     /* NULL = off */
ARC_API void      arc_voice_set_occlusion(arc_voice v, float amount);
ARC_API void      arc_set_occlusion_filter(float gain, float lowpass_hz);
/* Adaptive music. Stems: tracks of one piece (same rate and length) linked to a lead play, pause, stop and loop
   with it, locked to the sample (link them before playing the lead; their own play/stop/pause is ignored). Every
   track has a fade level under its volume (arc_music_fade glides it, 1 at load). arc_music_set_intensity drives the
   stems: the lead always plays and stem k of n (in link order) fades in as intensity goes from (k-1)/n to k/n.
   Tempo (bpm, beats per bar, first beat in seconds) lets changes wait for the next beat or bar of a track (loops
   start the grid over). arc_music_switch starts `to` (and its stems) from the top on the next beat / bar of `from`,
   crossfading over fade seconds (0 = a cut); `from` stops when faded out. A stinger is a one-shot on the music bus
   that starts exactly on the next beat / bar. With no tempo, or the clock track not playing: at once. */
typedef enum { ARC_SYNC_NOW, ARC_SYNC_BEAT, ARC_SYNC_BAR } arc_sync;
ARC_API bool      arc_music_link(arc_music stem, arc_music lead);           /* lead {0}: unlink; false if rates differ */
ARC_API void      arc_music_fade(arc_music m, float level, float seconds);  /* level 0..1 (up to 4) */
ARC_API void      arc_music_set_intensity(arc_music lead, float intensity, float seconds, arc_sync when);
ARC_API void      arc_music_set_tempo(arc_music m, float bpm, int beats_per_bar, float first_beat);
ARC_API float     arc_music_position(arc_music m);     /* seconds into the track, updated by the mixer */
ARC_API float     arc_music_beat(arc_music m);         /* beats since the first beat (the fraction is the phase) */
ARC_API void      arc_music_switch(arc_music from, arc_music to, bool loop, arc_sync when, float fade);
ARC_API arc_voice arc_music_stinger(arc_music clock, arc_sound s, float volume, arc_sync when);

/* ======================================================================== */
/* Turns and grids (time-unit scheduler, tile grid, line of sight, paths)  */
/* ======================================================================== */

/* One rule set, three ways to play. Every action costs time units (TU); the scheduler decides who may act.
 *   REALTIME  : world clock follows game time (tu_per_second); actors act when ready_at <= now
 *   ROGUELIKE : world waits for the player; when nobody is ready the clock jumps to the next actor
 *   TACTICAL  : side phases with action points (AP = TU budget); enemies act in sweeps
 * Call arc_turns_frame(&s, arc_dt()) once per tick, then let the player act if ready and loop
 * arc_turns_next_ai() for the AI. Timers on the world clock (s.now) pause automatically in turn modes. */
typedef enum { ARC_TURNS_REALTIME = 0, ARC_TURNS_ROGUELIKE, ARC_TURNS_TACTICAL, ARC_TURNS_MODE_COUNT } arc_turns_mode;
ARC_API const char *arc_turns_mode_name(arc_turns_mode m);
typedef struct {
    double ready_at;    /* world time when the actor may act again */
    int ap, ap_max;     /* tactical: action points left / budget per round */
    int team;           /* tactical phases alternate between teams */
    bool alive, is_player;
} arc_actor;
typedef struct {
    arc_turns_mode mode;
    double now;             /* world clock (TU) */
    double tu_per_second;   /* real-time speed (default 40) */
    int round, sweep, active_team, player_team, round_tu;
    float ai_delay, ai_timer;   /* tactical: pause between enemy sweeps (seconds) */
} arc_turns;
ARC_API void arc_turns_init(arc_turns *s, arc_turns_mode mode, int player_team);
ARC_API void arc_turns_set_mode(arc_turns *s, arc_turns_mode mode, arc_actor **actors, int n);
ARC_API void arc_turns_frame(arc_turns *s, double dt);                     /* once per tick */
ARC_API bool arc_turns_player_ready(const arc_turns *s, const arc_actor *a);
ARC_API void arc_turns_spend(arc_turns *s, arc_actor *a, int cost_tu, float speed);  /* speed 1 = normal, 2 = twice as fast */
ARC_API int  arc_turns_next_ai(arc_turns *s, arc_actor **actors, int n);   /* index of the AI actor to act now, or -1 */
ARC_API void arc_turns_end_player_phase(arc_turns *s, arc_actor **actors, int n);   /* tactical */
ARC_API bool arc_turns_waiting_for_player(const arc_turns *s, arc_actor **actors, int n);

/* Tile grid of game-defined ids (uint8). */
typedef struct { int w, h; uint8_t *cells; } arc_grid;
ARC_API bool    arc_grid_init(arc_grid *g, arc_arena *a, int w, int h);    /* cells from the arena (or malloc if a is NULL) */
ARC_API uint8_t arc_grid_get(const arc_grid *g, int x, int y, uint8_t outside);
ARC_API void    arc_grid_set(arc_grid *g, int x, int y, uint8_t v);
/* Bresenham line of sight; blocks(tile) says whether a tile blocks sight (end points are not tested) */
ARC_API bool    arc_grid_los(const arc_grid *g, int x0, int y0, int x1, int y1, bool (*blocks)(uint8_t));
/* breadth-first search: first 4-way step from (sx,sy) toward (tx,ty); false if unreachable.
   The target tile itself need not be passable (so you can path to an enemy). */
ARC_API bool    arc_grid_path_step(const arc_grid *g, int sx, int sy, int tx, int ty, bool (*passable)(uint8_t), int *nx, int *ny);
/* full path length in steps (or -1), same rules as arc_grid_path_step */
ARC_API int     arc_grid_path_length(const arc_grid *g, int sx, int sy, int tx, int ty, bool (*passable)(uint8_t));

/* Boards for tactics games (0.9.9): each tile has a move cost (0 = blocked; else the points it takes to enter), cover
   (none, half, full: full blocks sight) and an occupant (a unit id, 0 = empty). Plain data (keep it in your game state);
   integer maths, deterministic, nothing allocated.
     arc_board_init(&G.board, 32, 24, ARC_BOARD_CHEBYSHEV);
     arc_board_set_tile(&G.board, x, y, 2, ARC_COVER_HALF);              // forest: costs 2, half cover
     int16_t cost[ARC_BOARD_MAX * ARC_BOARD_MAX];
     arc_board_reach(&G.board, ux, uy, 6, ARC_BOARD_DIAGONAL, cost);     // cost[y * w + x] >= 0: reachable for that many points
     int cover; if (arc_board_los(&G.board, ux, uy, tx, ty, &cover)) ...  // A sees B exactly when B sees A
   Line of sight runs between tile centres; tiles in between give their cover (full blocks), and where the line passes
   exactly through a corner, the two tiles touching it give half cover each (both full: blocked). The two end tiles
   don't count: add the target tile's own cover (arc_board_cover) if your rules want it. unit_cover makes occupied
   tiles in the way give that cover (ARC_COVER_FULL: units block sight). Moves: entering a tile costs its cost, also
   diagonally; a diagonal step can't cut past a blocked corner; occupied tiles are not entered unless
   ARC_BOARD_IGNORE_UNITS (or the path's target with ARC_BOARD_ONTO_TARGET). Ties between equal paths always break the
   same way. Facings 0..7 go round in 45-degree steps from +x toward +y (arc_board_dir gives the step). */
#define ARC_BOARD_MAX 128
enum { ARC_BOARD_CHEBYSHEV = 0, ARC_BOARD_MANHATTAN = 1 };            /* how arc_board_range counts */
enum { ARC_COVER_NONE = 0, ARC_COVER_HALF = 1, ARC_COVER_FULL = 2 };
enum { ARC_BOARD_DIAGONAL = 1, ARC_BOARD_IGNORE_UNITS = 2, ARC_BOARD_ONTO_TARGET = 4 };   /* reach / path flags */
enum { ARC_ARC_FRONT = 0, ARC_ARC_LEFT = 1, ARC_ARC_RIGHT = 2, ARC_ARC_REAR = 3 };
enum { ARC_EDGE_NORTH = 1, ARC_EDGE_EAST = 2, ARC_EDGE_SOUTH = 4, ARC_EDGE_WEST = 8 };   /* north: y = 0 */
typedef struct {
    int w, h, metric;
    int unit_cover;                 /* what an occupied tile in the way gives (0: units don't block sight) */
    uint8_t cost[ARC_BOARD_MAX * ARC_BOARD_MAX], cover[ARC_BOARD_MAX * ARC_BOARD_MAX];
    int16_t occ[ARC_BOARD_MAX * ARC_BOARD_MAX];
} arc_board;
ARC_API bool arc_board_init(arc_board *b, int w, int h, int metric);   /* every tile cost 1, no cover, empty */
ARC_API void arc_board_set_tile(arc_board *b, int x, int y, int cost, int cover);
ARC_API void arc_board_set_occupant(arc_board *b, int x, int y, int id);   /* 0 = empty */
ARC_API int  arc_board_cost(const arc_board *b, int x, int y);       /* 0 outside the board */
ARC_API int  arc_board_cover(const arc_board *b, int x, int y);      /* ARC_COVER_FULL outside */
ARC_API int  arc_board_occupant(const arc_board *b, int x, int y);
ARC_API bool arc_board_los(const arc_board *b, int x0, int y0, int x1, int y1, int *cover);   /* cover: the best on the way */
ARC_API int  arc_board_range(const arc_board *b, int x0, int y0, int x1, int y1);
/* tiles reachable within budget points: out_cost (w * h, may be NULL) gets the cheapest cost or -1; returns the count */
ARC_API int  arc_board_reach(const arc_board *b, int x, int y, int budget, int flags, int16_t *out_cost);
/* the cheapest route: steps written to out_xy as x, y pairs (up to max, not counting the start); returns the number
   of steps (0: already there) or -1 when there is none; total_cost (may be NULL) gets its cost */
ARC_API int  arc_board_path(const arc_board *b, int fx, int fy, int tx, int ty, int flags, int *out_xy, int max, int *total_cost);
ARC_API int  arc_board_arc(int facing, int x0, int y0, int x1, int y1);   /* where (x1, y1) is seen from (x0, y0): ARC_ARC_* */
ARC_API int  arc_board_dir(int facing, int *dx, int *dy);               /* a facing's step; returns facing 0..7 */
/* edge tiles (drop zones, exits): sides = ARC_EDGE_* bits; free_only skips blocked and occupied tiles */
ARC_API int  arc_board_edge_tiles(const arc_board *b, int sides, bool free_only, int *out_xy, int max);

/* ======================================================================== */
/* UI: immediate-mode widgets (menus, settings, debug panels)               */
/* ======================================================================== */

/* Call these from tick(): a click changes state on the tick it happens, so replays and agents see the same
   thing. ARC records the drawing and shows it on top of the next frame (normal and immediate mode).
   Mouse/touch, plus keyboard and gamepad: UP/DOWN (or the d-pad) move a focus box, ENTER/SPACE/PAD_A press,
   LEFT/RIGHT change sliders and selects. Labels are shown up to "##": "Play##main" shows "Play" (use ## to
   tell apart widgets with the same text). Text that doesn't fit a widget shrinks (to 60%), then ends in "...".
   Agents: `ui` lists last tick's widgets, `ui_click LABEL` clicks one.

       arc_ui_begin("Settings", 20, 20, 300);
       if (arc_ui_button("Start")) start_game();
       arc_ui_slider("Volume", &volume, 0, 1);
       arc_ui_end();                                                                                 */
ARC_API void arc_ui_begin(const char *title, float x, float y, float width);   /* a panel; "" = no title bar; drag the title to move it */
/* 0.10.12 panel positions (MechBattleArc): a panel's title bar can be dragged, and ARC keeps the move as an offset
   from where arc_ui_begin puts it, by title ("##" ids count). arc_ui_panel_offset reads it (false: never shown or set),
   arc_ui_set_panel_offset gives it back (before the panel is first shown is fine; 0, 0 resets it), so a game can save
   it with its settings. arc_ui_panel_rect: the panel's rectangle last tick in window pixels, after the drag (its real
   height, for placing it). Dragged panels always keep their title bar inside the window and the safe area, while
   dragging and when the window shrinks. frame.ui_panels lists title, rect and offset. */
ARC_API bool arc_ui_panel_offset(const char *title, float *dx, float *dy);
ARC_API void arc_ui_set_panel_offset(const char *title, float dx, float dy);
ARC_API bool arc_ui_panel_rect(const char *title, float *x, float *y, float *w, float *h);
ARC_API void arc_ui_end(void);
/* 0.10.17 scroll panels (MOLTEN BREACH): a panel no taller than max_h (the same units as w: scaled with the UI). Its
   content is laid out as usual, drawn clipped to the panel and moved up by *scroll (pixels; ARC keeps it in
   0..content height - visible height). A drag inside the panel (mouse or touch) or the wheel over it scrolls it; a
   drag that moves more than a few pixels up or down doesn't press the widget it started on. A thin bar on the right
   shows when the content is taller than the panel. Widgets scrolled out of view take no clicks and are left out of
   `ui` / frame.ui (a widget partly in view is listed with its visible part and "clipped": true); keyboard and gamepad
   focus moving to a hidden widget scrolls it into view. scroll NULL: ARC keeps the position itself. max_h <= 0: no
   limit, the same as arc_ui_begin. Close it with arc_ui_end. arc_ui_content_height: after arc_ui_end, the last
   panel's full height (every widget, as if it had no limit), in pixels.

       static float scroll;
       arc_ui_begin_scroll("Orders", 20, 20, 260, 200, &scroll);
       for (int i = 0; i < n; i++) if (arc_ui_button(order_name[i])) pick(i);
       arc_ui_end();                                                                                 */
ARC_API void  arc_ui_begin_scroll(const char *title, float x, float y, float w, float max_h, float *scroll);
ARC_API float arc_ui_content_height(void);
ARC_API void arc_ui_columns(int n);                    /* the next widgets sit n to a row (1 = back to one per row) */
ARC_API void arc_ui_label(const char *text);
ARC_API void arc_ui_labelf(const char *fmt, ...);
ARC_API void arc_ui_text_wrapped(const char *text);   /* 0.8.2: a paragraph wrapped to the panel (or column) width, in the UI font */
ARC_API void arc_ui_separator(void);
ARC_API bool arc_ui_button(const char *label);         /* true on the tick it is clicked */
ARC_API bool arc_ui_button_ex(const char *label, bool enabled);   /* disabled: drawn faded, can't be pressed ("can't afford") */
ARC_API void arc_ui_enabled(bool on);         /* false: the widgets that follow are disabled (until true, or the next tick) */
ARC_API bool arc_ui_sound_settings(void);     /* Master/Music/Effects/Interface/Voices sliders; true when one changed */
ARC_API bool arc_ui_toggle(const char *label, bool *v);                       /* these return true when the value changed */
ARC_API bool arc_ui_slider(const char *label, float *v, float lo, float hi);
ARC_API bool arc_ui_slider_int(const char *label, int *v, int lo, int hi);
ARC_API bool arc_ui_select(const char *label, int *index, const char *const *items, int count);   /* < item >: click a side or LEFT/RIGHT */
ARC_API bool arc_ui_list(const char *label, int *selected, const char *const *items, int count);  /* one row per item */
ARC_API bool arc_ui_text(const char *label, char *buf, int cap);   /* click to type; true when ENTER finishes */
ARC_API void arc_ui_progress(float fraction, const char *label);
ARC_API void arc_ui_inspector(float x, float y);       /* every arc_var as a slider (also ` with dev keys on, or the `inspector` command) */
ARC_API bool arc_ui_wants_mouse(void);                 /* the pointer is over a panel: don't also fire the gun */
ARC_API bool arc_ui_wants_keyboard(void);              /* typing in a text field, or moving the focus with keys */
typedef struct {
    float scale;                               /* built-in font scale (2 = 16 px text) */
    float padding, spacing;                    /* pixels */
    uint32_t panel, title, widget, hover, active, accent, text, text_dim, focus;   /* 0xAARRGGBB */
    float anim;                                /* 0.7: open/close and hover animation, seconds (0 = none) */
} arc_ui_theme;
ARC_API void arc_ui_set_theme(const arc_ui_theme *t);  /* NULL = the default dark theme */
ARC_API arc_ui_theme arc_ui_get_theme(void);
ARC_API void arc_ui_set_font(arc_font f, float scale); /* {0} = the built-in font */
/* Skins (0.6.1): a nine-slice texture (see arc_draw_nine) in place of a part's flat colour. dst_border is in
   pixels before the DPI scale. {0} turns a part back to its colour. Hover falls back to the widget skin and
   active to hover; a disabled widget draws its skin half see-through. */
enum { ARC_UI_SKIN_PANEL, ARC_UI_SKIN_TITLE, ARC_UI_SKIN_WIDGET, ARC_UI_SKIN_HOVER, ARC_UI_SKIN_ACTIVE, ARC_UI_SKIN_COUNT };
ARC_API void arc_ui_set_skin(int part, arc_texture t, float src_border, float dst_border);
/* 0.7, all off by default:
   Navigation: arc_ui_set_nav(true) shows the focus ring from the start and moves it by layout: arrows, the d-pad and
   the left stick go to the nearest widget that way (LEFT/RIGHT stay with a focused slider or select, which they
   change), held directions repeat, and UP/DOWN wrap at the ends. ENTER/SPACE/PAD_A press, as before. Moving the mouse
   hides the ring until the next direction. Without it, the 0.6 keys work as they always have.
   arc_ui_back_pressed: ESC or PAD_B went down this tick and no text field took it (always available).
   Scale: multiplies every widget's size, padding and text on top of arc_dpi_scale() (1 = normal; e.g. 1.5 for a
   "large interface" option). Panel positions stay where the game puts them.
   Rich: labels and widget text read markup (see arc_rich_draw); text that won't fit even shrunk loses its markup
   and is cut short with "...". `ui` lists labels without markup.
   Animation: arc_ui_theme.anim = seconds (0.15 is lively): panels scale and fade in when they appear and out when
   they stop being drawn, widgets fade between their colours on hover and sink a little while pressed. Cosmetic only:
   positions used for clicks never move. */
ARC_API void  arc_ui_set_nav(bool on);
ARC_API bool  arc_ui_back_pressed(void);
ARC_API const char *arc_ui_focused(void);   /* the label (up to "##") with the focus ring last tick, "" if none */
ARC_API void  arc_ui_set_scale(float s);
ARC_API float arc_ui_scale(void);
/* 0.10.1 layout that fits any window (MechBattleArc's request).
   - arc_ui_scale_auto(1280, 720, 0.75f, 4): the UI scale follows the window (the smaller of w / 1280 and h / 720,
     clamped), every tick from now on; with a bitmap UI font it lands on whole-pixel text sizes. 0, 0 stops it.
   - arc_safe_area(): the window minus notches and browser bars (web: CSS env(safe-area-inset-*)); the whole window
     on desktop. --safe-area L,T,R,B (pixels) pretends there are insets, for tests.
   - arc_ui_begin_anchored(title, ARC_ANCHOR_BOTTOM | ARC_ANCHOR_RIGHT, 10, 10, 220, 0): a panel placed from a
     corner, edge or the centre of the safe area, offsets and size in UI units (h 0 = its height last tick). It
     stays inside the safe area, shrinking (down to a quarter) when the window is too small. Not draggable.
   - arc_orientation(); arc_ui_require_landscape(text): in portrait, covers the screen with a "turn sideways" card
     and returns true (pause the game); call it after the rest of the UI. The text is in the UI's font and scale:
     the first line (up to '\n') a title at twice the size, the rest wrapped to the window (0.10.6).
   - The `ui_fit 1280x720 800x600 ...` command runs one tick at each size and reports widgets outside the window
     (or the safe area) or overlapping each other, as ARC error lines, so arc_check fails on them. */
typedef struct { float x, y, w, h; } arc_rectf;
enum { ARC_ANCHOR_CENTER = 0, ARC_ANCHOR_LEFT = 1, ARC_ANCHOR_RIGHT = 2, ARC_ANCHOR_TOP = 4, ARC_ANCHOR_BOTTOM = 8,
       ARC_ANCHOR_TOP_LEFT = 5, ARC_ANCHOR_TOP_RIGHT = 6, ARC_ANCHOR_BOTTOM_LEFT = 9, ARC_ANCHOR_BOTTOM_RIGHT = 10 };
enum { ARC_LANDSCAPE = 0, ARC_PORTRAIT = 1 };
ARC_API float     arc_ui_scale_auto(float ref_w, float ref_h, float min_scale, float max_scale);   /* returns the scale now */
ARC_API arc_rectf arc_safe_area(void);
/* 0.11.0 On Android the phone's keyboard comes up by itself while an arc_ui_text field is edited; the safe area then ends above it, and a panel whose
   field would be covered moves up. A game with text input of its own (arc_text_input) asks for the keyboard with this, and puts it away again. No
   effect elsewhere. --pretend-keyboard PIXELS tries it on a PC. */
ARC_API void arc_show_keyboard(bool on);
ARC_API void      arc_ui_begin_anchored(const char *title, int anchor, float offset_x, float offset_y, float w, float h);
ARC_API int       arc_orientation(void);
ARC_API bool      arc_ui_require_landscape(const char *text);
ARC_API void  arc_ui_set_rich(bool on);

/* ======================================================================== */
/* UX: easing, screen transitions, captions, colour blindness, localisation */
/* ======================================================================== */

/* Easing (0.7): t is clamped to 0..1; every curve gives 0 at 0 and 1 at 1 (back and elastic overshoot between).
   arc_ease(ARC_EASE_OUT_BACK, t) picks one by number (for settings and data files). */
typedef enum {
    ARC_EASE_LINEAR, ARC_EASE_IN_QUAD, ARC_EASE_OUT_QUAD, ARC_EASE_INOUT_QUAD, ARC_EASE_IN_CUBIC, ARC_EASE_OUT_CUBIC,
    ARC_EASE_INOUT_CUBIC, ARC_EASE_IN_BACK, ARC_EASE_OUT_BACK, ARC_EASE_INOUT_BACK, ARC_EASE_OUT_ELASTIC,
    ARC_EASE_OUT_BOUNCE, ARC_EASE_INOUT_SINE, ARC_EASE_COUNT
} arc_ease_kind;
ARC_API float arc_ease(arc_ease_kind kind, float t);
ARC_API float arc_ease_in_quad(float t);
ARC_API float arc_ease_out_quad(float t);
ARC_API float arc_ease_inout_quad(float t);
ARC_API float arc_ease_in_cubic(float t);
ARC_API float arc_ease_out_cubic(float t);
ARC_API float arc_ease_inout_cubic(float t);
ARC_API float arc_ease_in_back(float t);
ARC_API float arc_ease_out_back(float t);       /* overshoots ~10% then settles: pop-ups */
ARC_API float arc_ease_inout_back(float t);
ARC_API float arc_ease_out_elastic(float t);    /* springs past and wobbles */
ARC_API float arc_ease_out_bounce(float t);
ARC_API float arc_ease_inout_sine(float t);
ARC_API float arc_tween(float from, float to, float t, arc_ease_kind kind);   /* from + (to - from) * arc_ease(kind, t) */

/* Screen transitions (0.7): the screen is covered over `seconds` (in rgb), stays covered for one tick, then is
   uncovered over `seconds`. Swap levels or screens on the tick arc_transition_covered() is true. Drawn on top of
   everything (UI included; captions stay above). Ticks drive it, so replays match. seconds <= 0 stops one. */
enum { ARC_TRANSITION_FADE, ARC_TRANSITION_WIPE_LEFT, ARC_TRANSITION_WIPE_DOWN };
ARC_API void  arc_transition(int kind, float seconds, uint32_t rgb);
ARC_API bool  arc_transition_covered(void);    /* the one tick the screen is fully covered */
ARC_API bool  arc_transition_active(void);
ARC_API float arc_transition_amount(void);     /* how much is covered, 0..1 */

/* Captions / subtitles (0.7): queued lines shown one after another for their seconds, centred near the bottom of
   the screen on a dark backdrop, in the UI font and scale; markup works (see arc_rich_draw). rgb 0 = white.
   Time passes in ticks (pausing the game's ticks pauses them). */
ARC_API void arc_caption(const char *text, float seconds, uint32_t rgb);   /* up to 16 waiting; '\n' for two lines */
ARC_API void arc_caption_clear(void);
ARC_API const char *arc_caption_current(void);                            /* the line showing now ("" if none) */
ARC_API void arc_caption_style(float scale, uint32_t backdrop_argb);      /* scale x the UI text (0 = 1); backdrop 0 = 0xB0000000 */

/* Colour blindness (0.7). arc_palette_cb: the Okabe-Ito colours, told apart by people with any common colour
   blindness: 0 orange, 1 sky blue, 2 bluish green, 3 yellow, 4 blue, 5 vermilion, 6 reddish purple, 7 black (index
   wraps). Pick team and key colours from it. arc_cvd_simulate: how a colour looks with that colour blindness (Machado
   2009, full strength). arc_cvd_daltonize: moves the difference they can't see into colours they can. arc_set_cvd
   picks a mode for arc_cvd(), so a game wraps its key colours once (arc_cvd(0xFF0000)) and an options menu chooses
   the mode; NONE returns colours unchanged. arc_cvd_lut: a colour-grading LUT that daltonizes the whole picture
   (arc_post.lut), made once per mode. */
enum { ARC_CVD_NONE, ARC_CVD_PROTAN, ARC_CVD_DEUTAN, ARC_CVD_TRITAN };
ARC_API uint32_t    arc_palette_cb(int index);
ARC_API uint32_t    arc_cvd_simulate(uint32_t rgb, int mode);
ARC_API uint32_t    arc_cvd_daltonize(uint32_t rgb, int mode);
ARC_API void        arc_set_cvd(int mode);
ARC_API int         arc_get_cvd(void);
ARC_API uint32_t    arc_cvd(uint32_t rgb);   /* keeps the alpha byte */
ARC_API arc_texture arc_cvd_lut(int mode);

/* Localisation (0.7): string tables, one UTF-8 text file per language, `key = text` per line ('#' starts a comment
   line; \n in the text is a new line, \\ a backslash). Files load from mounted .arcpak packs first, like every
   loader; loading a language again adds to it (later keys win). arc_tr: the active language's text, else the
   fallback language's (the first one loaded unless set), else the key itself, so missing strings show up.
   The pointers stay valid until arc_tr_clear. */
ARC_API bool        arc_tr_load(const char *lang, const char *path);
ARC_API bool        arc_tr_load_memory(const char *lang, const char *text, size_t size);
ARC_API void        arc_tr_set_language(const char *lang);
ARC_API const char *arc_tr_language(void);
ARC_API void        arc_tr_set_fallback(const char *lang);
ARC_API const char *arc_tr(const char *key);
ARC_API char       *arc_trf(const char *key, ...);   /* the text as a printf format, into the frame arena */
ARC_API bool        arc_tr_has(const char *lang, const char *key);
ARC_API int         arc_tr_languages(const char **names, int max);   /* loaded language names, in load order */
ARC_API void        arc_tr_clear(void);

/* ======================================================================== */
/* Collision: ray tests, a static collision world, a character controller   */
/* ======================================================================== */

/* Rays: o + d * t for t in [0, max_t] (d need not be unit length; t is in units of d). Hits report the nearest
   point; the normal faces the ray. Pass NULL for h to just test. All of this is plain deterministic maths:
   use it in tick(). */
typedef struct { bool hit; float t; arc_v3 point, normal; int tri; uint32_t user; } arc_hit;
ARC_API bool arc_ray_sphere(arc_v3 o, arc_v3 d, arc_v3 center, float radius, float max_t, arc_hit *h);
ARC_API bool arc_ray_box(arc_v3 o, arc_v3 d, arc_v3 lo, arc_v3 hi, float max_t, arc_hit *h);
ARC_API bool arc_ray_triangle(arc_v3 o, arc_v3 d, arc_v3 a, arc_v3 b, arc_v3 c, float max_t, arc_hit *h);
ARC_API bool arc_ray_mesh(arc_mesh m, arc_m4 model, arc_v3 o, arc_v3 d, float max_t, arc_hit *h);   /* any mesh, every triangle (picking) */

/* A collision world: static level geometry (meshes, boxes, triangles) in a bounding volume tree, built when first
   queried after a change. `user` is your own tag, returned in hits (a surface type, an object id). */
typedef struct { uint32_t id; } arc_cworld;
ARC_API arc_cworld arc_cworld_create(void);
ARC_API void arc_cworld_destroy(arc_cworld w);
ARC_API void arc_cworld_clear(arc_cworld w);
ARC_API void arc_cworld_add_mesh(arc_cworld w, arc_mesh m, arc_m4 model, uint32_t user);
ARC_API void arc_cworld_add_box(arc_cworld w, arc_v3 lo, arc_v3 hi, uint32_t user);
ARC_API void arc_cworld_add_triangles(arc_cworld w, const arc_v3 *v, int count, uint32_t user);   /* count = vertices */
ARC_API int  arc_cworld_triangles(arc_cworld w);
ARC_API bool arc_cworld_raycast(arc_cworld w, arc_v3 o, arc_v3 d, float max_t, arc_hit *h);
ARC_API bool arc_cworld_overlap_sphere(arc_cworld w, arc_v3 center, float radius);
ARC_API int  arc_cworld_push_sphere(arc_cworld w, arc_v3 *center, float radius);   /* moves the sphere out; returns triangles touched */

/* Capsule character: set velocity (x/z from input; y to jump) and call arc_character_move once per tick.
   It falls with gravity, slides along walls, stands on floors up to max_slope without sliding, climbs steps
   up to step_height and sticks to the ground going down slopes. Zero fields take the defaults shown. */
typedef struct {
    arc_v3 pos;               /* the bottom of the capsule (the feet) */
    arc_v3 velocity;          /* units per second; the controller removes what walls and floors block */
    float radius;             /* 0.3 */
    float height;             /* total height, at least 2 * radius */
    float step_height;        /* 0 = no stair climbing; 0.3 is typical */
    float max_slope;          /* radians (0.8, about 46 degrees) */
    float gravity;            /* units per second squared, e.g. 20 (0 = no gravity) */
    float snap_distance;      /* how far down it sticks to the ground (0 = step_height + 0.05; negative = never) */
    bool on_ground, hit_wall, hit_ceiling;   /* results of the last move */
    arc_v3 ground_normal;
} arc_character;
ARC_API void arc_character_move(arc_cworld w, arc_character *c, float dt);

/* ======================================================================== */
/* Physics (0.9.4): deterministic rigid bodies                              */
/* ======================================================================== */
/* Spheres, boxes, capsules and (0.10.62) any convex shape that fall, stack, slide, bounce and roll, against each other and against static
   ground: planes and triangles (level meshes). Step it in tick() with arc_dt(). Deterministic: the same bodies and the
   same calls give the same bytes on every run and every machine (only + - * / and square roots, fixed iterations,
   everything in index order), so replays, rewind and rollback multiplayer keep working; arc_physics_save/_load copy
   the whole state for save_state/load_state.
     G.phys = arc_physics_create(NULL);                                  // gravity -9.81 in y
     arc_physics_add_plane(G.phys, arc_v3_make(0, 1, 0), 0);              // the ground at y = 0
     int crate = arc_physics_add(G.phys, &(arc_body_desc){ .shape = ARC_SHAPE_BOX, .size = { 0.5f, 0.5f, 0.5f },
                                                          .pos = { 0, 3, 0 }, .mass = 10 });
     arc_physics_step(G.phys, arc_dt());                                  // in tick
     arc_draw_mesh(cube, arc_m4_mul(arc_physics_matrix(G.phys, crate), arc_m4_scale(arc_v3_make(1, 1, 1))), 0xFFFFFF);
   Bodies are numbered from 1 (0 = none / the static world). Units are metres, kilograms and seconds. */
typedef struct { uint32_t id; } arc_physics;
enum { ARC_BODY_DYNAMIC = 0, ARC_BODY_STATIC = 1, ARC_BODY_KINEMATIC = 2 };
enum { ARC_SHAPE_SPHERE = 0, ARC_SHAPE_BOX = 1, ARC_SHAPE_CAPSULE = 2, ARC_SHAPE_HULL = 3 };
/* 0.10.62 a convex hull: the shape a sheet of rubber stretched round the points would take. For rocks, wedges, barrels,
   ramps, dice, gravestones, broken pieces: give a body .shape = ARC_SHAPE_HULL and .hull. One hull serves any number of
   bodies. Mass, balance and spin come from the real shape (a wedge is heavy at its thick end).
     arc_hull rock = arc_hull_from_mesh(m_rock, (arc_v3){ 0 });             // in init, at the mesh's own size
     int b = arc_physics_add(phys, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = rock, .pos = { 0, 5, 0 } });
     arc_draw_mesh(m_rock, arc_physics_matrix(phys, b), 0xFFFFFF);
   - A body's pos, rot and matrix are the model's own origin and axes, wherever its centre of mass is
     (arc_physics_center: push it there and it won't turn; .vel is that point's velocity).
   - Hollows are filled in: a table or an arch wants several hulls, as static bodies or joined ones.
   - At most ARC_HULL_MAX_POINTS corners: a detailed model is simplified to the 32 that matter most (arc_hull_mesh shows
     the result). Fewer corners are faster; keep ARC_SHAPE_BOX, _SPHERE and _CAPSULE where they fit.
   - Hulls are not in arc_physics_save (bodies hold their number): make them in init, in the same order for every player.
     Destroy one when the level ends; bodies that still use it keep working. */
#define ARC_HULL_MAX_POINTS 32
typedef struct { uint32_t id; } arc_hull;
ARC_API arc_hull arc_hull_create(const arc_v3 *points, int count);          /* {0} and a log line if they are flat */
ARC_API arc_hull arc_hull_from_mesh(arc_mesh m, arc_v3 scale);             /* all its vertices, with its parts; scale {0} = 1 */
ARC_API void     arc_hull_destroy(arc_hull h);
ARC_API int      arc_hull_points(arc_hull h, arc_v3 *out, int max);         /* its corners; returns how many */
ARC_API float    arc_hull_volume(arc_hull h);                              /* m3 */
ARC_API arc_v3   arc_hull_center(arc_hull h);                              /* the centre of mass, in the model */
ARC_API arc_mesh arc_hull_mesh(arc_hull h, uint32_t rgb);                  /* a flat-shaded mesh of it, to draw */
typedef struct {
    arc_v3 gravity;           /* (0, 0, 0) with no_gravity false = (0, -9.81, 0) */
    bool no_gravity;
    int iterations;           /* solver passes a step (0 = 10): more = stiffer stacks, slower */
    int max_bodies;           /* 0 = 1024 */
    bool no_sleep;            /* bodies never fall asleep (asleep: still bodies cost nothing until touched) */
} arc_physics_desc;
typedef struct {
    int type;                 /* ARC_BODY_DYNAMIC (moved by forces and contacts), _STATIC, _KINEMATIC (moved by you) */
    int shape;                /* ARC_SHAPE_SPHERE: size.x = radius; _BOX: size = half extents;
                                 _CAPSULE: size.x = radius, size.y = half the length of its middle (along its own y) */
    arc_v3 size;
    arc_v3 pos;               /* the centre (a hull: its model's origin) */
    arc_quat rot;             /* all zero = no rotation */
    arc_v3 vel, ang_vel;      /* starting velocity (m/s) and spin (radians/s about each axis) */
    float mass;               /* kg (0 = from the volume at 1000 kg/m3, like water); static/kinematic: ignored */
    float friction;           /* 0..1+ (0 = 0.5); a contact between two bodies uses sqrt(a * b) */
    float restitution;        /* bounciness 0..1 (a contact uses the larger of the two) */
    float linear_damping, angular_damping;   /* slowing each second (0 = 0.02 and 0.05) */
    float rolling_friction;   /* spheres and capsules: resistance to rolling on a surface (0 = 0.04; a negative value = none) */
    uint32_t layer, mask;     /* collides when (a.layer & b.mask) && (b.layer & a.mask); 0 = layer 1 / mask all */
    uint32_t user;            /* yours: an entity index, a tag */
    bool lock_rotation;       /* never turns (characters, pucks) */
    arc_hull hull;            /* 0.10.62 ARC_SHAPE_HULL: the shape */
} arc_body_desc;
typedef struct { int body; float t; arc_v3 point, normal; } arc_physics_hit;   /* body 0 = static ground */
typedef struct { int a, b; arc_v3 point, normal; float impulse; } arc_physics_event;   /* a < b; b may be 0 (the ground) */

ARC_API arc_physics arc_physics_create(const arc_physics_desc *desc);
ARC_API void arc_physics_destroy(arc_physics w);
ARC_API int  arc_physics_add(arc_physics w, const arc_body_desc *d);    /* the body's number, 0 if full */
ARC_API void arc_physics_remove(arc_physics w, int body);
/* static ground: an infinite plane (points p with dot(normal, p) = d are on it; above is outside), and triangles
   (counter-clockwise from the side bodies stay on, like ARC meshes) */
ARC_API void arc_physics_add_plane(arc_physics w, arc_v3 normal, float d);
ARC_API void arc_physics_add_triangles(arc_physics w, const arc_v3 *v, int count);   /* count = vertices */
ARC_API void arc_physics_add_mesh(arc_physics w, arc_mesh m, arc_m4 model);
ARC_API void arc_physics_step(arc_physics w, float dt);    /* in tick, with arc_dt() */

ARC_API arc_v3   arc_physics_pos(arc_physics w, int body);
ARC_API arc_quat arc_physics_rot(arc_physics w, int body);
ARC_API arc_m4   arc_physics_matrix(arc_physics w, int body);   /* position and rotation (scale your mesh to the size) */
ARC_API arc_v3   arc_physics_center(arc_physics w, int body);   /* 0.10.62 the centre of mass (= pos, except for hulls) */
ARC_API arc_v3   arc_physics_vel(arc_physics w, int body);      /* of the centre of mass */
ARC_API arc_v3   arc_physics_ang_vel(arc_physics w, int body);
ARC_API bool     arc_physics_sleeping(arc_physics w, int body);
ARC_API uint32_t arc_physics_user(arc_physics w, int body);
ARC_API int      arc_physics_body_count(arc_physics w);
/* moving bodies yourself (each wakes the body) */
ARC_API void arc_physics_set_pos(arc_physics w, int body, arc_v3 pos, arc_quat rot);   /* a teleport (velocity kept) */
ARC_API void arc_physics_set_vel(arc_physics w, int body, arc_v3 vel, arc_v3 ang_vel);
ARC_API void arc_physics_impulse(arc_physics w, int body, arc_v3 impulse, arc_v3 at);    /* kg m/s at a world point */
ARC_API void arc_physics_force(arc_physics w, int body, arc_v3 force, arc_v3 at);       /* newtons, for the next step */
/* kinematic bodies: reach this pose by the end of the next step (moving at the speed that takes, so they push) */
ARC_API void arc_physics_move_kinematic(arc_physics w, int body, arc_v3 pos, arc_quat rot);
ARC_API void arc_physics_wake(arc_physics w, int body);

/* 0.10.63 vehicles: a dynamic body (a hull or a box) on 1 to 8 sprung wheels. It faces +z like every ARC model; the wheels are
   not bodies: draw a wheel mesh (its axle along x) with arc_physics_wheel_matrix.
     int body = arc_physics_add(phys, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = h_car, .pos = { 0, 1, 0 }, .mass = 1200 });
     int car = arc_physics_add_vehicle(phys, &(arc_vehicle_desc){ .body = body, .wheels = 4, .wheel = {
         { .pos = {  0.8f, 0,  1.3f }, .radius = 0.35f, .steer = 1 }, { .pos = { -0.8f, 0,  1.3f }, .radius = 0.35f, .steer = 1 },
         { .pos = {  0.8f, 0, -1.2f }, .radius = 0.35f, .drive = true }, { .pos = { -0.8f, 0, -1.2f }, .radius = 0.35f, .drive = true } } });
     arc_physics_drive(phys, car, throttle, steer, handbrake);              // every tick, before arc_physics_step
   - The throttle backwards brakes, then reverses. Let go and nearly still, it holds itself on a slope.
   - Everything left at 0 gives an easy car: the engine and the brakes never ask more than the tyres hold (.no_assist lets them:
     wheelspin and locked wheels), and at speed the front wheels turn no further than is useful, and a slide
     is caught (.stability, 0.10.65). The handbrake breaks the back loose.
   - Drifting (0.10.66): the handbrake in a bend with the throttle down starts it, the throttle keeps it going (let go and it straightens).
     Steering into the bend takes the back further round, no steering brings it in, steering against swings it to the other side. .drift
     sets how far; .drift in arc_physics_vehicle says how far it is now.
   - It tips over in bends? Lower the body's shape (its centre of mass), widen the wheels, or lower .roll or .grip.
   - The wheels touch only the ground under them: let the body's shape reach round them, clear of the ground, or they poke into walls.
   - Mud, ice, a kerb of grass: arc_physics_wheel_grip each tick, from where arc_physics_wheel says the wheel stands. */
#define ARC_MAX_WHEELS 8
typedef struct {
    arc_v3 pos;               /* its centre in the body's model while the vehicle stands on level ground (+x is the left side) */
    float radius, width;      /* width is for your own use and for arc_physics_draw (0 = 0.6 radius) */
    float steer;              /* how much it turns: 0 not, 1 with the wheel, -0.5 half as far the other way (rear steering) */
    bool drive;               /* the engine turns it (none set: all of them) */
    bool handbrake;           /* the handbrake stops it (none set: the back ones) */
    float grip;               /* times the vehicle's (0 = 1): less at the back slides sooner */
} arc_wheel_desc;
typedef struct {
    int body; int wheels; arc_wheel_desc wheel[ARC_MAX_WHEELS];
    float top_speed;          /* m/s (0 = 45, 162 km/h); backwards 0.3 of it */
    float pull;               /* the engine's strongest push, in g (0 = 0.6) */
    float power;              /* watts per kg: how the push fades with speed (0 = 100, a sports car; 30 a lorry) */
    float brake;              /* in g (0 = 1) */
    float grip;               /* the tyres: how many g before they slide (0 = 1.1; 0.6 loose dirt, 2 a racing car) */
    float max_steer;          /* radians (0 = 0.6) */
    float spring;             /* bounces a second (0 = 2; 1.3 soft, 3.5 a racing car) */
    float damping;            /* 0 = 0.6; 1 = never bounces twice */
    float travel;             /* metres a wheel can go up from where it stands (0 = 0.15) */
    float roll;               /* how much it leans in bends: 1 = as in life, near 0 = flat (0 = 0.4) */
    bool no_assist;
    uint32_t mask;            /* layers the wheels stand on (0 = all) */
    float stability;          /* 0.10.65 catches a slide before it becomes a spin, except on the handbrake and in a drift: 0 = 1, less is looser, below 0 = not at all (nor with .no_assist) */
    float drift;              /* 0.10.66 how far round the back goes in a drift, radians (0 = 0.65, below 0 = no drifting) */
} arc_vehicle_desc;
typedef struct {
    int body, wheels, on_ground;   /* on_ground: how many wheels */
    float speed, slide;       /* m/s forward (negative: backwards), and to the right */
    float slip;               /* m/s, the most any tyre slides over the ground: over 2 or so it squeals */
    float revs; int gear;     /* 0..1 and 1..5 (-1 reverse), for the engine's sound and a dial */
    float upright;            /* 1 on its wheels, 0 on its side, -1 on its roof */
    float drift;              /* 0.10.66 how far sideways it is while drifting, radians, right bend positive (0 = not drifting): for scores, smoke */
} arc_vehicle_state;
typedef struct {
    bool on_ground; int body;  /* the body it stands on (0 = the ground) */
    arc_v3 point, normal; float slip, load, press;   /* slip m/s, load newtons, press 0..1 of the spring */
    float spin, steer;         /* rad/s, radians (right is positive) */
} arc_wheel_state;
ARC_API int    arc_physics_add_vehicle(arc_physics w, const arc_vehicle_desc *d);   /* its number, from 1; 0 = failed. Goes with its body */
ARC_API void   arc_physics_remove_vehicle(arc_physics w, int vehicle);              /* the body stays, as a plain body */
ARC_API void   arc_physics_drive(arc_physics w, int vehicle, float throttle, float steer, float handbrake);   /* -1..1, -1 left..1 right, 0..1; kept until changed */
ARC_API void   arc_physics_wheel_grip(arc_physics w, int vehicle, int wheel, float grip);   /* times its own; kept until changed */
ARC_API arc_vehicle_state arc_physics_vehicle(arc_physics w, int vehicle);
ARC_API bool   arc_physics_wheel(arc_physics w, int vehicle, int wheel, arc_wheel_state *out);
ARC_API arc_m4 arc_physics_wheel_matrix(arc_physics w, int vehicle, int wheel);

/* the first body or ground along o + d * t, t in 0..max_t (d need not be unit length: t is in units of d) */
ARC_API bool arc_physics_raycast(arc_physics w, arc_v3 o, arc_v3 d, float max_t, uint32_t mask, arc_physics_hit *hit);
/* bodies whose shapes overlap a sphere; returns how many (writes up to max) */
ARC_API int  arc_physics_overlap_sphere(arc_physics w, arc_v3 center, float radius, uint32_t mask, int *bodies, int max);
/* pairs that started touching in the last step (impacts: for sounds and damage), with the impulse that stopped them */
ARC_API int  arc_physics_events(arc_physics w, arc_physics_event *out, int max);
/* the whole simulation state (bodies, contacts carried between steps); static ground is not included: add the same
   ground before loading. Returns the bytes needed (writes them if cap is enough). */
ARC_API size_t arc_physics_save(arc_physics w, void *buf, size_t cap);
ARC_API bool   arc_physics_load(arc_physics w, const void *buf, size_t size);
ARC_API void   arc_physics_draw(arc_physics w, uint32_t rgb);   /* debug: shapes as lines, sleeping ones dimmer */
/* 0.9.7 joints: a hinge (a door, a wheel, a lever, a drawbridge) turns about one axis through a pivot; a ball joint
   keeps a pivot together and turns freely (ropes and chains: a row of small bodies joined end to end). Pivot and axis
   are given in the world, as the bodies stand when the joint is added; angle 0 is that pose. A hinge can have limits
   (radians, within -3.1 .. 3.1) and a motor (it drives a's turn relative to b toward motor_speed rad/s, right hand
   about the axis, with at most motor_torque
   N m: a winch, a powered wheel; speed 0 and some torque make a brake or a stiff hinge). Joined bodies pass through
   each other unless `collide`. b = 0 pins a body to the world. Joints are deterministic and part of
   arc_physics_save / _load; removing a body removes its joints. arc_physics_draw shows them. */
enum { ARC_JOINT_HINGE = 0, ARC_JOINT_BALL = 1 };
typedef struct {
    int type;                       /* ARC_JOINT_HINGE (the default) or ARC_JOINT_BALL */
    int a, b;                       /* the two bodies (b = 0: the world) */
    arc_v3 anchor;                  /* the pivot, a world point */
    arc_v3 axis;                    /* hinge: what it turns about, world (0 = up) */
    bool limit; float lower, upper; /* hinge: how far it may turn each way from angle 0 (radians) */
    bool motor; float motor_speed, motor_torque;
    bool collide;                   /* the two bodies still collide with each other */
    /* 0.9.8 ball joints (shoulders, hips, necks): `axis` is the child's own long axis (a's, through the pivot);
       limit / lower / upper then bound its twist about that axis, and cone > 0 keeps the axis within `cone`
       radians of cone_axis (a world direction fixed on b; 0 = axis as it stands) */
    float cone; arc_v3 cone_axis;
} arc_joint_desc;
ARC_API int    arc_physics_add_joint(arc_physics w, const arc_joint_desc *d);   /* joint number (1 ...); 0 on bad input (logged) */
ARC_API void   arc_physics_remove_joint(arc_physics w, int joint);
ARC_API float  arc_physics_joint_angle(arc_physics w, int joint);   /* a hinge's turn from angle 0: a's relative to b, about the axis (right hand) */
ARC_API void   arc_physics_joint_motor(arc_physics w, int joint, float speed, float max_torque);   /* max_torque 0 = off */
ARC_API void   arc_physics_joint_limits(arc_physics w, int joint, bool on, float lower, float upper);
ARC_API float  arc_physics_joint_impulse(arc_physics w, int joint);  /* the pivot's impulse last step (N s): break a joint above some value */
ARC_API int    arc_physics_joint_count(arc_physics w);
ARC_API float  arc_physics_joint_swing(arc_physics w, int joint);   /* 0.9.8 ball: angle between a's axis and the cone's centre */

/* Ragdolls (0.9.8): a body of 11 capsules (pelvis, chest, head, upper and lower arms, thighs, shins) joined with human
   limits: ball joints with cones and twist at the waist, neck, shoulders and hips; hinges at the elbows and knees that
   bend one way. Build one from a skinned character's pose when it dies (its joints found by name: mixamo's Hips,
   Spine, Neck, Head, LeftArm, LeftForeArm, LeftHand, LeftUpLeg, LeftLeg, LeftFoot and the Unreal and Blender styles
   work too), then draw the character from the ragdoll each frame:
     arc_ragdoll_from_pose(G.phys, rig, &pose, model, &(arc_ragdoll_desc){ .mass = 80, .prev = &last_pose, .prev_dt = arc_dt() }, &G.rag);
     arc_ragdoll_pose(G.phys, &G.rag, model, &pose); arc_draw_mesh_posed(mesh, model, 0xFFFFFF, rig, &pose);
   or without a skeleton (arc_ragdoll_humanoid) and draw the parts with arc_ragdoll_draw. Parts don't collide with each
   other (they share a layer, 0x40000000 by default, that their mask leaves out). The struct is plain data (save it with
   your state, next to arc_physics_save); deterministic like the rest of the physics. */
enum { ARC_RAG_PELVIS, ARC_RAG_CHEST, ARC_RAG_HEAD, ARC_RAG_UPPER_ARM_L, ARC_RAG_FOREARM_L, ARC_RAG_UPPER_ARM_R, ARC_RAG_FOREARM_R,
       ARC_RAG_THIGH_L, ARC_RAG_SHIN_L, ARC_RAG_THIGH_R, ARC_RAG_SHIN_R, ARC_RAG_PARTS };
typedef struct {
    float mass;                     /* the whole body, kg (0 = 70) */
    float radius_scale;             /* thicker or thinner limbs (0 = 1) */
    float friction;                 /* 0 = 0.7 */
    uint32_t layer, mask;           /* 0 = layer 0x40000000, mask everything else */
    uint32_t user;                  /* on every part's body */
    arc_v3 vel;                     /* every part starts moving at this (a blast's push) */
    const arc_pose *prev; float prev_dt;   /* from_pose: the pose prev_dt seconds earlier, so each part keeps its motion */
} arc_ragdoll_desc;
typedef struct {
    int body[ARC_RAG_PARTS];        /* physics body numbers */
    int joint[ARC_RAG_PARTS];       /* each part's joint to its parent part (pelvis: 0) */
    float radius[ARC_RAG_PARTS], half[ARC_RAG_PARTS];   /* capsule sizes */
    int joints;                     /* skeleton joints driven (0 for arc_ragdoll_humanoid) */
    int8_t owner[ARC_MAX_JOINTS];   /* the part each skeleton joint follows */
    arc_m4 off[ARC_MAX_JOINTS];
} arc_ragdoll;
ARC_API bool arc_ragdoll_from_pose(arc_physics w, arc_anim rig, const arc_pose *pose, arc_m4 model, const arc_ragdoll_desc *d, arc_ragdoll *out);
ARC_API bool arc_ragdoll_humanoid(arc_physics w, arc_v3 feet, float yaw, float height, const arc_ragdoll_desc *d, arc_ragdoll *out);
ARC_API void arc_ragdoll_pose(arc_physics w, const arc_ragdoll *r, arc_m4 model, arc_pose *out);   /* the skeleton as the ragdoll lies */
ARC_API void arc_ragdoll_draw(arc_physics w, const arc_ragdoll *r, arc_mesh unit, uint32_t tint);   /* each part as `unit` (diameter 1, height 1) scaled */
ARC_API void arc_ragdoll_remove(arc_physics w, arc_ragdoll *r);

/* ======================================================================== */
/* Jobs (0.12.0): a loop of the game's own on every core                    */
/* ======================================================================== */
/* For rules with thousands of units: fn is called for 0 .. count-1 in pieces of `piece`, on all cores at once, and arc_jobs_run returns when every piece is done.
       static void think(int from, int to, void *user) { for (int i = from; i < to; i++) G.want[i] = best_target(i); }   // reads G.unit, writes only its own G.want[i]
       arc_spatial_build(&G.hash); arc_jobs_run(think, G.units, 256, NULL); for (int i = 0; i < G.units; i++) act(i, G.want[i]);
   Work out first (side by side, reading what nobody changes), then change things (one after the other): so the results are the same on 1 and on 16 cores, and replays, rollback and lockstep
   stay right. The pieces are always the same ones (from = 0, piece, 2 * piece ...; piece 0 = about 64 of them), so from / piece can pick a piece's own buffer or sum; add the sums up in that
   order afterwards. Worth it from about a tenth of a millisecond of work; pieces of 10 to 100 microseconds are best.
   Inside: only the game's own data, arc_math, an arc_rng of its own, arc_spatial searches (after arc_spatial_build), arc_flow_dir / _distance. Drawing, sound, arc_rand_*, arc_frame() and arc_perm()
   print an `ARC error` and are skipped or done one at a time. A run inside a run works, on that piece's thread. The web has one thread: the pieces run in order. --cores N tries other numbers:
   check that the game plays the same with --cores 1. */
ARC_API int  arc_jobs_count(void);                /* cores that work on a run (1 on the web) */
ARC_API void arc_jobs_run(void (*fn)(int from, int to, void *user), int count, int piece, void *user);

/* ======================================================================== */
/* Spatial hash (0.10.34): who is near here, for thousands of units         */
/* ======================================================================== */
/* A uniform grid on the x/z plane, rebuilt each tick: arc_spatial_clear, then arc_spatial_insert every unit (an id of
   yours, a circle, and a mask of bits you choose: team 1, team 2, air, ground, building...), then ask. Queries see an
   item when its circle touches the query shape and (item mask & query mask) != 0. Plain data in an arena you give
   (fixed capacity, nothing allocated after init); results are sorted by id (ties: insertion order) and use only
   + - * / and arc_sqrtf, so every machine gets the same lists: safe in lockstep and rollback rules. Positions outside
   the bounds count in the edge cells (still found, just slower). Pick a cell about the size of the usual query radius;
   `stats` prints an `ARC spatial` line (items, cells used, the fullest cell) for the last hash filled.
   Memory: the arena needs about 60 bytes per item plus 4 per cell; 4 more per cell, when there is room, make _nearest
   faster (0.12.0: it skips cells with nobody wanted). */
typedef struct arc_spatial {
    int max, n, dropped, gw, gh;
    float cell, inv, x0, z0, x1, z1, max_r;
    int *id, *cellof, *scratch;   /* items as inserted (index = insertion order) */
    uint32_t *mask;
    float *x, *z, *r;
    int *start, *sidx;            /* built at the first query after inserts: items sorted by cell (counting sort) */
    float *sx, *sz, *sr;
    uint32_t *smask, *tests;      /* tests[0]: distance tests the queries made since the last clear (the cost to
                                     watch); tests[1]: 1 when the sorted copy is current, 2 after arc_spatial_build */
    uint32_t *cmask;              /* 0.12.0: all masks in a cell together (NULL: no room in the arena) */
} arc_spatial;
typedef struct { int items, cells, cells_used, largest_cell, dropped; uint32_t tests; } arc_spatial_stats;
ARC_API bool arc_spatial_init(arc_spatial *s, arc_arena *a, int max_items, float cell, float x0, float z0, float x1, float z1);
ARC_API void arc_spatial_clear(arc_spatial *s);                       /* each tick, before inserting */
ARC_API void arc_spatial_insert(arc_spatial *s, int id, float x, float z, float radius, uint32_t mask);   /* past max: dropped (counted) */
/* items whose circle touches the circle (x, z, r), sorted by id; returns how many there are (may be > max: out holds
   the first max) */
ARC_API int  arc_spatial_query_radius(const arc_spatial *s, float x, float z, float r, uint32_t mask, int *out, int max);
ARC_API int  arc_spatial_query_rect(const arc_spatial *s, float x0, float z0, float x1, float z1, uint32_t mask, int *out, int max);
/* the nearest within r, measured as centre distance minus the item's radius; ties: the lower id; -1 = none. filter
   (may be NULL) skips items, e.g. the dead or the unseen */
ARC_API int  arc_spatial_nearest(const arc_spatial *s, float x, float z, float r, uint32_t mask, bool (*filter)(int id, void *user), void *user);
/* every pair of overlapping circles (centres closer than the radii's sum) once, both in the mask, as (lower id,
   higher id), sorted; returns the count (out holds the first max) */
ARC_API int  arc_spatial_pairs(const arc_spatial *s, uint32_t mask, int (*out)[2], int max);
/* 0.12.0 sorts the items now (otherwise the first search does): from here until the next insert or clear the radius, rect and nearest searches only read, so any number of threads may search at
   once (arc_jobs_run). They then leave `tests` alone. arc_spatial_pairs still works inside the hash: one thread. */
ARC_API void arc_spatial_build(arc_spatial *s);
ARC_API arc_spatial_stats arc_spatial_get_stats(const arc_spatial *s);

/* ======================================================================== */
/* Navigation (0.9.2): navmeshes, paths, agents that follow them            */
/* ======================================================================== */
/* A navmesh is the walkable surface as triangles. Build it once (in init, or when the level loads) from any mix of
   triangles, loaded meshes and tile grids; then ask it for paths, the nearest walkable point, whether a straight walk
   is clear, and random walkable points. Paths go around walls and gaps and keep `radius` from corners.
     G.nav = arc_navmesh_create(NULL);
     arc_navmesh_add_mesh(G.nav, level_floor, arc_m4_identity());   // or arc_navmesh_add_grid(G.nav, &grid, ...)
     arc_navmesh_build(G.nav);
     arc_nav_agent_init(&G.guard, start, 3.5f, 0.4f);              // speed (units/s), radius
     arc_nav_agent_goto(&G.guard, G.nav, target);                  // in tick, when the target changes
     arc_nav_agent_update(&G.guard, G.nav, arc_dt());              // every tick
   Triangles join where they share an edge (vertices closer than `weld` count as one). An edge that meets the middle
   of a longer edge does not join (a "T-junction"): split the long edge, or use add_grid, which never makes them.
   Everything is deterministic (same inputs, same paths and moves on every machine), and queries never allocate.
   Agents are plain structs with no pointers: keep them in your game state and save_state/load_state copy them. */
typedef struct { uint32_t id; } arc_navmesh;
typedef struct {
    float max_slope;          /* radians: steeper triangles are not walkable (0 = 0.8, about 46 degrees) */
    float weld;               /* vertices closer than this are one vertex (0 = 0.01) */
} arc_navmesh_desc;
ARC_API arc_navmesh arc_navmesh_create(const arc_navmesh_desc *desc);   /* NULL = defaults */
ARC_API void arc_navmesh_destroy(arc_navmesh nm);
/* add walkable geometry (before arc_navmesh_build; adding after a build starts a new one at the next build).
   Triangles wind counter-clockwise seen from above (like ARC's meshes); those facing down or too steep are skipped. */
ARC_API void arc_navmesh_add_triangles(arc_navmesh nm, const arc_v3 *v, int count);   /* count = vertices, 3 a triangle */
ARC_API void arc_navmesh_add_mesh(arc_navmesh nm, arc_mesh m, arc_m4 model);        /* the mesh's upward triangles */
/* a tile grid: every cell where walkable(id) becomes a square cell x cell at height origin.y, cell (x, y) at
   origin + (x * cell, 0, y * cell) .. + cell (so grid y runs along +Z). walkable NULL = id 0 is walkable. */
ARC_API void arc_navmesh_add_grid(arc_navmesh nm, const arc_grid *g, arc_v3 origin, float cell, bool (*walkable)(uint8_t));
/* take out the walkable area inside a box (obstacles placed on a floor mesh): triangles whose centre is inside go */
ARC_API void arc_navmesh_remove_box(arc_navmesh nm, arc_v3 lo, arc_v3 hi);
ARC_API bool arc_navmesh_build(arc_navmesh nm);            /* false if nothing walkable */
ARC_API int  arc_navmesh_triangles(arc_navmesh nm);        /* walkable triangles after the build */
ARC_API int  arc_navmesh_islands(arc_navmesh nm);          /* separate walkable areas (not joined to each other) */

/* Path from `from` to `to` for an agent of `radius`: writes up to max corner points, the first = from (moved onto the
   mesh), the last = to (or the nearest walkable point to it). Returns the number of points; 0 when there is no path
   (different islands, or every way is narrower than 2 * radius). A longer path is cut at max (its total count is
   still returned, so compare with max). 0.10.19: "narrower" means a gap between two points on the edge of the walkable
   area; small inner triangles (a fine add_grid) no longer block wide agents. */
ARC_API int  arc_navmesh_path(arc_navmesh nm, arc_v3 from, arc_v3 to, float radius, arc_v3 *out, int max);
ARC_API float arc_navmesh_path_length(const arc_v3 *pts, int n);
/* nearest point on the walkable surface within max_dist (0 = any distance); false if none */
ARC_API bool arc_navmesh_nearest(arc_navmesh nm, arc_v3 p, float max_dist, arc_v3 *out);
/* walk a straight line over the surface from `from` toward `to` (in x/z, following its height): true if it reaches
   `to`; false if it meets an edge of the walkable area first, with *hit (may be NULL) where it stopped */
ARC_API bool arc_navmesh_walkable_line(arc_navmesh nm, arc_v3 from, arc_v3 to, arc_v3 *hit);
ARC_API bool arc_navmesh_connected(arc_navmesh nm, arc_v3 a, arc_v3 b);    /* on the same island */
ARC_API float arc_navmesh_height(arc_navmesh nm, arc_v3 p, bool *found);    /* the surface's height under/over p */
/* a random walkable point, spread evenly by area; rng NULL = arc_rand (seeded by --seed) */
ARC_API arc_v3 arc_navmesh_random_point(arc_navmesh nm, arc_rng *rng);
/* debug drawing (from draw): the triangle edges in rgb, the outline of the walkable area brighter */
ARC_API void arc_navmesh_draw(arc_navmesh nm, uint32_t rgb);

/* An agent that follows paths: steering, slowing down to arrive, sliding along the edge of the walkable area,
   finding the path again when it runs past the stored corners. Plain data: copy it freely. */
#define ARC_NAV_CORNERS 32
typedef struct {
    arc_v3 pos, vel;          /* on the surface; vel in units per second */
    float speed;              /* top speed (units per second) */
    float accel;              /* how fast it reaches it (0 = 8 x speed per second: top speed in 1/8 s) */
    float radius;             /* keeps this far from corners; agents push each other apart by it */
    float arrive;             /* starts slowing this far from the end (0 = the stopping distance) */
    arc_v3 target;            /* where it was sent */
    arc_v3 corners[ARC_NAV_CORNERS];
    int ncorners, corner;     /* the stored path and the corner it heads for */
    bool moving;              /* has somewhere to go */
    bool arrived;             /* reached the target (set on the tick it gets there; stays until the next goto) */
    bool failed;              /* the last goto found no path */
    bool partial;             /* the path had more corners than fit: it finds the rest when it gets there */
} arc_nav_agent;
ARC_API void arc_nav_agent_init(arc_nav_agent *a, arc_v3 pos, float speed, float radius);
ARC_API bool arc_nav_agent_goto(arc_nav_agent *a, arc_navmesh nm, arc_v3 target);   /* false = no path (a->failed) */
ARC_API void arc_nav_agent_stop(arc_nav_agent *a);
ARC_API void arc_nav_agent_update(arc_nav_agent *a, arc_navmesh nm, float dt);       /* in tick */
/* agents keep `radius` apart: pushes overlapping ones away from each other and back onto the surface (in tick,
   after the updates; n agents in one array, O(n^2): fine for a few hundred) */
ARC_API void arc_nav_agents_separate(arc_nav_agent *agents, int n, arc_navmesh nm);
/* 0.10.34 the same pushes for big crowds: only the pairs an arc_spatial finds overlapping (s: one sized for n, cell
   about 2-4 times the agents' radius; it is cleared and filled here). The pairs are found from the positions at the
   start and pushed in order, so a push that makes a new overlap is seen the next tick (arc_nav_agents_separate sees
   it at once: results can differ a little, not for the worse). s NULL = arc_nav_agents_separate. Returns the pairs
   pushed (the brute-force way checks n * (n - 1) / 2). Uses the frame arena for the pair list. */
ARC_API int arc_nav_agents_separate_ex(arc_nav_agent *agents, int n, arc_navmesh nm, arc_spatial *s);
ARC_API float arc_nav_agent_remaining(const arc_nav_agent *a);   /* distance left along the stored path */
ARC_API void arc_nav_agent_draw(const arc_nav_agent *a, uint32_t rgb);   /* its path, from draw */

/* ======================================================================== */
/* Action (0.10.0): AI brains, senses, shots, camera rigs                   */
/* ======================================================================== */
/* All four are plain data with fixed sizes (no allocation per tick), use ARC's deterministic maths, and give the
   same results on every machine and after save_state / load_state. Callbacks and pointers live outside the saved
   structs: definitions (arc_brain_def) and worlds are passed to the update calls or set once. */

/* ---- AI brains: state machines ----
   Describe the states and transitions once in an arc_brain_def (static game data), keep one arc_brain per agent in
   the game state, and call arc_brain_update(&agent.brain, &def, &agent, dt) in tick. Each update: a forced state
   (arc_brain_force, the `brain` command) or the first transition whose conditions all hold switches state (exit, then
   enter); then the state's tick runs; a state can also ask for a change with arc_brain_go. One switch per update,
   transitions tried in the order they were added.

     static arc_brain_def DROID;
     enum { PATROL, ALERT, ATTACK, SEARCH };     // arc_brain_def_state returns 0, 1, 2 ... in order
     arc_brain_def_state(&DROID, "PATROL", patrol_enter, patrol_tick, NULL);
     ...
     arc_brain_def_transition(&DROID, PATROL, ALERT, ARC_BRAIN_IF(ARC_BRAIN_F_GE, B_AWARE, 0.2f), ARC_BRAIN_NONE);
     arc_brain_def_transition(&DROID, ALERT, ATTACK, ARC_BRAIN_IF(ARC_BRAIN_TIME_GE, 0, 0.5f), ARC_BRAIN_IF(ARC_BRAIN_F_GE, B_AWARE, 1));
     arc_brain_def_transition(&DROID, ARC_BRAIN_ANY, FLEE, ARC_BRAIN_IF(ARC_BRAIN_F_LE, B_HEALTH, 0.25f), ARC_BRAIN_NONE);
     arc_brain_watch("droid", &G.droid[0].brain, G.ndroids, sizeof G.droid[0], &DROID);   // dump + `brain` command

   The blackboard (f, i, v) is the agent's memory for the rules: write it from the game or the state callbacks; name
   the slots with def->f_name[k] etc. for the dump. Triggers are one-tick events (arc_brain_trigger): a transition on
   a trigger takes it; the rest are cleared at the end of the update. Watched brains appear in `dump` as "brains":
   {"droid": [{"state": "SEARCH", "time": 1.25, ...}]}, and `brain droid 3 SEARCH` forces a state. */
#define ARC_BRAIN_STATES 32
#define ARC_BRAIN_TRANSITIONS 96
#define ARC_BRAIN_F 16
#define ARC_BRAIN_I 8
#define ARC_BRAIN_V 4
#define ARC_BRAIN_ANY (-1)
enum {   /* condition kinds: slot and value as noted */
    ARC_BRAIN_COND_NONE = 0,
    ARC_BRAIN_TRIGGER,                   /* trigger `slot` (0..31) was set this update */
    ARC_BRAIN_F_GE, ARC_BRAIN_F_LE,      /* f[slot] >= / <= value */
    ARC_BRAIN_I_EQ, ARC_BRAIN_I_NE, ARC_BRAIN_I_GE, ARC_BRAIN_I_LE,   /* i[slot] compared with (int)value */
    ARC_BRAIN_TIME_GE,                   /* seconds in this state >= value */
    ARC_BRAIN_FUNC                       /* the transition's `func` returns true */
};
typedef struct { int kind, slot; float value; } arc_brain_cond;
static inline arc_brain_cond arc_brain_if(int kind, int slot, float value) { arc_brain_cond c; c.kind = kind; c.slot = slot; c.value = value; return c; }
#define ARC_BRAIN_IF(kind, slot, value) arc_brain_if((kind), (slot), (float)(value))   /* (a function: C++ has no compound literals) */
#define ARC_BRAIN_NONE arc_brain_if(ARC_BRAIN_COND_NONE, 0, 0.0f)
typedef struct arc_brain {
    int state, prev;                     /* current and previous state (prev -1 at first) */
    int ticks;                           /* updates spent in this state */
    float time;                          /* seconds in this state */
    float f[ARC_BRAIN_F]; int i[ARC_BRAIN_I]; arc_v3 v[ARC_BRAIN_V];   /* the blackboard */
    uint32_t triggers;                   /* this update's triggers (bits) */
    int pending;                         /* arc_brain_go / force: state + 1 (0 = none) */
    bool forced, started;
    int changes;                         /* state changes so far */
    uint8_t hist[8][2]; int hist_n;      /* the last 8 changes (from, to), oldest first */
} arc_brain;
typedef struct arc_brain_def arc_brain_def;
typedef void (*arc_brain_fn)(arc_brain *b, void *user, float dt);   /* enter / exit get dt 0 */
typedef bool (*arc_brain_test)(const arc_brain *b, void *user);
struct arc_brain_def {
    const char *name;
    int state_count;
    struct { const char *name; arc_brain_fn enter, tick, exit; } states[ARC_BRAIN_STATES];
    int transition_count;
    struct { int from, to; arc_brain_cond c[2]; arc_brain_test func; } tr[ARC_BRAIN_TRANSITIONS];
    const char *f_name[ARC_BRAIN_F], *i_name[ARC_BRAIN_I], *v_name[ARC_BRAIN_V], *trigger_name[32];   /* for dump (optional) */
};
ARC_API int  arc_brain_def_state(arc_brain_def *d, const char *name, arc_brain_fn enter, arc_brain_fn tick, arc_brain_fn exit);   /* the state's number, -1 if full */
ARC_API int  arc_brain_def_transition(arc_brain_def *d, int from, int to, arc_brain_cond c0, arc_brain_cond c1);   /* -1 if full */
ARC_API int  arc_brain_def_transition_fn(arc_brain_def *d, int from, int to, arc_brain_test func);   /* on a test of the game's own */
ARC_API int  arc_brain_def_find(const arc_brain_def *d, const char *state_name);   /* -1 if none */
ARC_API void arc_brain_init(arc_brain *b, int state);           /* blackboard zeroed; `state` entered on the first update */
ARC_API void arc_brain_update(arc_brain *b, const arc_brain_def *d, void *user, float dt);   /* in tick */
ARC_API void arc_brain_trigger(arc_brain *b, int trigger);      /* 0..31, for this update */
ARC_API void arc_brain_go(arc_brain *b, int state);             /* from a callback: switch after this tick (or at the next update) */
ARC_API void arc_brain_force(arc_brain *b, int state);          /* switch at the next update, whatever the transitions say */
ARC_API const char *arc_brain_state_name(const arc_brain *b, const arc_brain_def *d);
/* dump and the `brain GROUP N STATE` command for an array of agents (brain inside each, `stride` bytes apart); up to
   8 groups; call again with count 0 to stop (do it before the array goes away) */
ARC_API void arc_brain_watch(const char *group, arc_brain *first, int count, size_t stride, const arc_brain_def *d);

/* ---- Senses: sight, hearing, memory, alerts ----
   An arc_senses in the game state holds up to 64 agents and what each knows about up to 4 targets. Each tick: set
   the agents' positions and facings (arc_senses_agent fields), report noises, then arc_senses_update with the
   targets and a line-of-sight test of the game's own (grid walk, arc_cworld ray, physics ray: arc_senses_los_cworld
   and arc_senses_los_physics are ready-made ones).
   - Sight: a target is checked when inside the cone (half_angle, radians) and range; each of its sample points is
     tested from the agent's eye. awareness rises by dt * visible_fraction / build_up and falls by dt / build_up
     when unseen; at 1 the target is seen (memory updated). Partly hidden targets take longer.
   - Hearing: arc_senses_noise(pos, radius, kind, loudness): agents within radius * loudness * hearing hear it; a
     blocked line multiplies the radius by `muffle` (0 = walls stop sound, 1 = no effect). A heard noise from a
     target updates that target's memory (as heard, without awareness); one from no target (-1) is kept as the
     agent's last noise.
   - Memory: last known position, when, how (seen, heard, told); forgotten after `forget` seconds.
   - Alerts: arc_senses_alert shares an agent's memories with every agent within a radius (as told).
   - arc_senses_search_points gives points on a navmesh around a last known position, the same every time. */
#define ARC_SENSES_AGENTS 64
#define ARC_SENSES_TARGETS 4
#define ARC_SENSES_NOISES 32
#define ARC_SENSES_POINTS 9
enum { ARC_KNOW_NONE = 0, ARC_KNOW_SEEN, ARC_KNOW_HEARD, ARC_KNOW_TOLD };
typedef struct {
    int target;                          /* the target's id (-1: empty) */
    float awareness;                     /* 0..1 sight build-up */
    bool seen_now;                       /* in sight this update (after the build-up) */
    int how;                             /* ARC_KNOW_* of the last update to `pos` */
    arc_v3 pos;                          /* last known position (how NONE: where it was glimpsed, while awareness builds) */
    float when;                          /* senses time of it */
} arc_senses_memory;
typedef struct {
    bool used;
    arc_v3 pos, facing;                  /* feet and the direction it looks (y kept: 0 = level) */
    float eye_height;                    /* eye = pos + (0, eye_height, 0) */
    float half_angle, range;             /* view cone (radians, units); defaults 0.8, 10 */
    float build_up;                      /* seconds to notice a fully visible target (default 0.5; 0 = at once) */
    float forget;                        /* seconds a memory lasts after the last news (default 10) */
    float hearing;                       /* multiplies noise radii (default 1) */
    float muffle;                        /* noise through a blocked line: radius x muffle (default 0.5) */
    int team;                            /* targets of the same team are ignored (0 = no team) */
    arc_senses_memory mem[ARC_SENSES_TARGETS];
    bool heard_noise; arc_v3 noise_pos; int noise_kind; float noise_when;   /* the last noise heard (any source) */
} arc_senses_agent;
typedef struct {
    int id, team;
    arc_v3 points[ARC_SENSES_POINTS];   /* sample points on its body (head, chest, hands, feet ...); points[0] is the
                                           position remembered */
    int npoints;
} arc_senses_target;
typedef struct {
    float time;
    int agent_count;                     /* highest used agent + 1 */
    arc_senses_agent agent[ARC_SENSES_AGENTS];
    int noise_count;
    struct { arc_v3 pos; float radius, loudness; int kind, source; } noise[ARC_SENSES_NOISES];
} arc_senses;
typedef bool (*arc_senses_los_fn)(arc_v3 from, arc_v3 to, void *user);   /* true = clear */
ARC_API void arc_senses_init(arc_senses *s);
ARC_API int  arc_senses_add(arc_senses *s, arc_v3 pos, arc_v3 facing);     /* the agent's number, -1 if full; defaults set */
ARC_API void arc_senses_remove(arc_senses *s, int agent);
ARC_API void arc_senses_set(arc_senses *s, int agent, arc_v3 pos, arc_v3 facing);   /* every tick it moves */
ARC_API void arc_senses_noise(arc_senses *s, arc_v3 pos, float radius, int kind, float loudness, int source_target);   /* heard at the next update */
ARC_API void arc_senses_update(arc_senses *s, float dt, const arc_senses_target *targets, int count, arc_senses_los_fn los, void *user);
ARC_API const arc_senses_memory *arc_senses_knows(const arc_senses *s, int agent, int target);   /* NULL if nothing */
ARC_API void arc_senses_forget(arc_senses *s, int agent, int target);
ARC_API int  arc_senses_alert(arc_senses *s, int agent, float radius);      /* agents told */
ARC_API int  arc_senses_search_points(arc_navmesh nm, arc_v3 center, float radius, int n, arc_v3 *out);   /* the first is the nearest to center */
ARC_API bool arc_senses_los_cworld(arc_v3 from, arc_v3 to, void *cworld);   /* user = &your arc_cworld */
ARC_API bool arc_senses_los_physics(arc_v3 from, arc_v3 to, void *physics); /* user = &your arc_physics; any body in the way blocks
                                                                              (the ray stops 0.05 short of the point) */
ARC_API void arc_senses_draw(const arc_senses *s);                         /* cones, memories, noises (from draw) */
ARC_API void arc_senses_watch(const arc_senses *s, const char *name);      /* in dump as "senses" (NULL s stops) */

/* ---- Shots: hitscan and projectiles ----
   arc_shot_fire walks a shot through the world: the grid (a blocks(x, z) callback of the game's own: doors half open
   and all), the collision world, physics bodies and the game's own moving targets (arc_shots_targets, set each tick
   before firing), nearest first. Hitscan shots (speed 0) resolve at once; projectiles move in arc_shots_update. The
   game applies damage from arc_shots_hits (this tick's hits). Looks are optional: a tracer, an impact decal, sparks
   (an effect registered with arc_shots_fx), a sound and a short light. State: arc_shots_save / _load (with the
   game's own save_state; fixed size, no pointers). Call arc_shots_draw() from draw for tracers, projectiles and
   flashes. `frame` lists "shots": tracers, projectiles. */
#define ARC_SHOTS_MAX 256         /* projectiles in flight */
#define ARC_SHOTS_TARGETS 128
#define ARC_SHOTS_HITS 64
enum { ARC_HIT_NONE = 0, ARC_HIT_TARGET, ARC_HIT_GRID, ARC_HIT_WORLD, ARC_HIT_BODY };
typedef struct arc_shot_desc {
    arc_v3 from, dir; float range;       /* dir need not be unit length; range 0 = 100 */
    float speed;                         /* 0 = hitscan (instant); else units per second (can be dodged) */
    float radius;                        /* 0 = a ray; > 0 = a sphere (fat bullets, plasma: grazes corners) */
    uint32_t mask;                       /* physics layers and target layers it hits (0 = all) */
    int owner;                           /* never hits the target or physics body with this id (0 = none) */
    uint32_t user;                       /* the game's own, handed back on the hit */
    uint32_t tracer_rgb; float tracer_width, tracer_life;   /* tracer_rgb 0 = none; width 0 = a thin line; life 0 = 0.08 s */
    float projectile_size;               /* drawn length of a projectile's streak (0 = 0.4) */
    arc_texture impact_decal; float decal_size;   /* decal_size 0 = no decal ({0} texture = soft dot) */
    uint32_t decal_argb;                 /* 0 = dark scorch */
    int impact_fx;                       /* from arc_shots_fx (0 = none) */
    arc_sound impact_sound; float sound_volume;   /* volume 0 = 1 */
    float flash_light;                   /* intensity of a short light at the muzzle and the impact, and on projectiles (0 = none) */
    uint32_t flash_rgb;                  /* 0 = warm white */
} arc_shot_desc;
typedef struct {
    int shot;                            /* arc_shot_fire's number */
    int kind;                            /* ARC_HIT_* */
    int id;                              /* target id, physics body, or grid cell x + z * 65536 */
    int cell_x, cell_z;                  /* ARC_HIT_GRID */
    arc_v3 point, normal; float dist;    /* distance along the shot from its start */
    int owner; uint32_t user;
} arc_shot_hit;
typedef struct { int id; uint32_t layer; arc_v3 a, b; float radius; } arc_shot_target;   /* a sphere (a == b) or a capsule; layer 0 = 1 */
ARC_API void arc_shots_set_world(arc_cworld cw, arc_physics phys, bool (*grid_blocks)(int x, int z, void *user), void *user);   /* any can be {0} / NULL */
ARC_API void arc_shots_set_grid(float cell, float origin_x, float origin_z);   /* cell (x, z) spans origin + x * cell ..; default 1, 0, 0 */
ARC_API void arc_shots_targets(const arc_shot_target *t, int count);   /* this tick's moving targets (copied) */
ARC_API int  arc_shots_fx(const arc_fx *fx);          /* register an impact effect: its number for impact_fx (keep fx alive) */
ARC_API int  arc_shot_fire(const arc_shot_desc *d);   /* the shot's number (> 0); a hitscan shot's hit is in arc_shots_hits now */
ARC_API bool arc_shot_cast(const arc_shot_desc *d, arc_shot_hit *out);   /* the same walk with no shot, looks or state (aim checks) */
ARC_API void arc_shots_update(float dt);              /* in tick: projectiles move, tracers age */
ARC_API int  arc_shots_hits(arc_shot_hit *out, int max);   /* hits made during this tick */
ARC_API int  arc_shots_in_flight(void);
ARC_API void arc_shots_clear(void);
ARC_API void arc_shots_draw(void);
ARC_API int  arc_shots_save(void *buf, int max);      /* bytes written (or needed when buf is NULL) */
ARC_API bool arc_shots_load(const void *buf, int size);

/* ---- Camera rigs: top-down, follow, orbit, first person ----
   Keep one arc_cam_rig per view in the game state; each tick set target (and yaw / pitch for the facing or mouse
   look) and call arc_cam_rig_update; in draw pass arc_cam_rig_camera to arc_set_camera. FOLLOW and ORBIT keep a
   sphere of collide_radius out of walls (arc_cam_rig_set_world: grid, collision world, physics statics): the eye
   pulls in at once when something is in the way and eases back out over follow_lag, so it never pops outward.
   arc_cam_rig_blend switches views smoothly (position, aim and field of view; orthographic <-> perspective through
   a matched view, so top-down <-> third person doesn't jump). Facing: yaw 0 looks along +z, as a model drawn with
   arc_m4_trs_y(pos, yaw, ...) whose front is +z; pitch > 0 looks up (FIRST) or raises the eye (ORBIT).
   Commands: `cam` (the rig's state), `cam rig topdown|follow|orbit|first|off`, `cam shake N`. `frame` shows the
   rig in "camera". */
/* 0.10.36 ARC_RIG_RTS: a perspective strategy camera over `target` (on the ground), `distance`-free: `zoom` is the
   eye's distance, the pitch eases from pitch_near (zoomed in) to pitch_far (zoomed out), yaw turns it. `bounds`
   keep the target inside the map, arc_cam_rig_set_terrain puts it on the ground, follow_lag smooths pans and zoom.
   arc_cam_rig_rts_input(r, dt) in tick reads WASD / arrows (by position with arc_app.physical_keys), the screen
   edge, the wheel, Q / E and a middle-button drag. Its screen right is (-cos yaw, 0, sin yaw): yaw = pi looks
   toward -z with +x to the right. */
typedef enum { ARC_RIG_TOPDOWN = 0, ARC_RIG_FOLLOW, ARC_RIG_ORBIT, ARC_RIG_FIRST, ARC_RIG_FIXED, ARC_RIG_RTS } arc_rig_kind;
typedef struct arc_cam_rig {
    arc_rig_kind kind;
    arc_v3 target;            /* what it follows / looks at (FIRST: the eye) */
    float yaw, pitch;
    float distance, height;   /* FOLLOW: behind and above (defaults 5, 2); ORBIT: distance; TOPDOWN: height (default 30) */
    float look_ahead;         /* FOLLOW: aim this far in front of the target */
    float aim_height;         /* FOLLOW / ORBIT: aim this far above the target */
    float ortho_half;         /* TOPDOWN: half the view height in world units (default 8) */
    float bounds[4]; bool has_bounds;   /* TOPDOWN: keep the view inside x0 z0 x1 z1 */
    float fov_y;              /* perspective rigs (default 1.0 rad) */
    float follow_lag;         /* seconds to close most (95%) of the gap (0 = locked on) */
    float collide_radius;     /* FOLLOW / ORBIT: keep a sphere this big out of walls (0 = off) */
    arc_v3 eye;               /* FIXED: where it stands */
    float znear, zfar;        /* 0 = 0.1, 500 */
    float aspect;             /* 0.10.2: the view's width / height (0 = the window's); set it for a split-screen viewport */
    float look_pending;       /* 0.10.27 FIRST: radians per pixel of arc_mouse_pending() added to yaw and pitch when the
                                 camera is made (in draw), so the view turns every frame; use the game's sensitivity,
                                 with yaw -= dx * s and pitch -= dy * s as the game turns in tick. 0 = off */
    /* 0.10.36 RTS (0 = the default in brackets) */
    float zoom, zoom_min, zoom_max;   /* eye distance from the target; the wheel steps between min and max (12, 6, 60) */
    float pitch_near, pitch_far;      /* radians above the horizon at zoom_min / zoom_max (0.9, 1.25) */
    float pan_speed;                  /* world units a second at zoom 20, scaled with zoom (25) */
    int   edge_pan;                   /* pixels from the window's edge that pan (12; < 0 = off); never while the mouse is
                                         captured or outside the window */
    float rotate_speed;               /* Q / E radians a second (1.5) */
    /* runtime (ARC fills these) */
    arc_v3 eye_now, target_now; float yaw_now, dist_now, shake, shake_time;
    float zoom_now, pitch_now; arc_v2 drag_last; bool dragging, mouse_seen;   /* 0.10.36 RTS */
    bool started;
    float blend_left, blend_len; arc_camera blend_from;
    bool look_invert;         /* 0.10.60 FIRST: look_pending with up and down swapped, for a game with an "invert look" option */
} arc_cam_rig;
ARC_API void arc_cam_rig_set_world(arc_cworld cw, arc_physics phys, uint32_t phys_mask, bool (*grid_blocks)(int x, int z, void *user), void *user, float cell);   /* for every rig */
ARC_API void arc_cam_rig_update(arc_cam_rig *r, float dt);            /* lag, collision, blend and shake */
ARC_API arc_camera arc_cam_rig_camera(const arc_cam_rig *r);           /* for arc_set_camera */
ARC_API void arc_cam_rig_blend(arc_cam_rig *from, const arc_cam_rig *to, float seconds);   /* from becomes to, smoothly */
ARC_API bool arc_cam_rig_blending(const arc_cam_rig *r);
ARC_API void arc_cam_rig_shake(arc_cam_rig *r, float amount);          /* trauma 0..1 added; decays by itself */
ARC_API void arc_cam_rig_snap(arc_cam_rig *r);                         /* no lag this update (after a teleport) */
/* 0.10.36 RTS: move target / yaw / zoom from the player's input (before arc_cam_rig_update); the mouse wheel
   belongs to the camera then. arc_cam_rig_set_terrain (under Terrain) puts its target on the ground. */
ARC_API void arc_cam_rig_rts_input(arc_cam_rig *r, float dt);

/* ======================================================================== */
/* Terrain (0.9.6): height grids, splatted ground, scattered props          */
/* ======================================================================== */
/* A terrain is a grid of heights drawn as chunks of triangles (lower detail further away, skirts hiding the seams),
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
   For physics and navmeshes hand over its triangles (arc_terrain_triangles). All handles are freed with _destroy. */
typedef struct {
    const float *heights;       /* samples_x * samples_z heights (world units), rows along +x, row after row along +z; NULL = flat (0) */
    int   samples_x, samples_z; /* 2 or more each, up to 4097 (e.g. 129, 257, 513) */
    float size_x, size_z;       /* the grid's world size: it spans origin .. origin + size on x and z */
    arc_v3 origin;              /* the corner at the first sample (its y is added to every height) */
    int   chunk;                /* cells per chunk side (0 = 32) */
    int   splat_res;            /* the splat map's side in pixels (0 = 256) */
    arc_texture layers[4]; int layer_count;   /* 1-4 ground textures of one size (copied in); 0 = plain white */
    float layer_scale[4];       /* each layer repeats this many times a world unit (0 = 0.25) */
    float splat_sharpness;      /* 0..1, see arc_material.splat_sharpness */
    const arc_material *material;   /* optional extras (detail layer, pbr, roughness); its splat fields are replaced */
    float lod_distance;         /* chunks further than this use half, beyond twice it a quarter of the triangles (0 = 4 chunk sizes; -1 = full detail always) */
    arc_texture color_map;      /* 0.10.13: a picture over the whole terrain (origin .. origin + size, like the splat map), multiplied into
                                   the splatted ground: white changes nothing. {0} = none. Copied when given (change it later with
                                   arc_terrain_set_color_map); it takes the place of a detail layer in `material` (7 bits a channel) */
    bool cliffs;                /* 0.10.79: see arc_material.splat_cliffs */
} arc_terrain_desc;
ARC_API arc_terrain arc_terrain_create(const arc_terrain_desc *d);   /* {0} on bad input (logged) */
ARC_API void   arc_terrain_destroy(arc_terrain t);
ARC_API void   arc_cam_rig_set_terrain(arc_terrain t);   /* 0.10.36: ARC_RIG_RTS targets stand on this terrain ({0} = none) */
ARC_API void   arc_terrain_draw(arc_terrain t, uint32_t tint);         /* from draw(); chunks cast and take shadows */
/* 0.9.7: chunks out of view are skipped. With sun shadows on, chunks whose shadow can reach the view still draw; with a
   reflection plane on, all do (the mirror sees elsewhere). Chunks out of view cast no point/spot light shadows. */
ARC_API int    arc_terrain_drawn(arc_terrain t);                       /* chunks the last arc_terrain_draw drew */
ARC_API int    arc_terrain_chunk_count(arc_terrain t);
ARC_API void   arc_terrain_set_culling(arc_terrain t, bool on);        /* on by default; off draws every chunk */

/* Ground markers (0.9.9): tile highlights, rings under units, drop zones, intent arrows, in one call each. They lie on
   the ground (a flat y, an arc_terrain, or your height function; big shapes are split so they follow bumps), unlit and
   see-through, pulled a hair toward the camera so they never z-fight it, and batched (consecutive markers in a pass
   are one draw). edge_width is in screen pixels, so outlines stay crisp at any zoom; pulse breathes the fill; dash
   breaks the edge; on_top also shows a faint copy where units or walls cover the marker; label is text centred above
   (2D, so frame.texts has it). Every marker is listed in the frame command's frame.markers (shape as a name such as
   "ring", pos, size, rgb, label; target when drawn into a render target).
   Draw them in draw() (or tick() in immediate mode), like meshes. Zero is the default for every field:
     arc_draw_marker(&(arc_marker){ .shape = ARC_MARK_RING, .x = u.x, .z = u.z, .size = 1.1f, .inner = 0.82f,
                                     .fill_rgb = 0x38D8F0, .fill_alpha = 0.7f, .edge_rgb = 0xFFFFFF, .edge_width = 1.5f,
                                     .terrain = G.ground, .on_top = true }); */
enum { ARC_MARK_TILE = 0, ARC_MARK_RING = 1, ARC_MARK_DISC = 2, ARC_MARK_ARROW = 3, ARC_MARK_CHEVRON = 4, ARC_MARK_DIAMOND = 5 };
typedef struct {
    int shape;                      /* ARC_MARK_* */
    float x, z;                     /* the centre (ARROW: its tail) */
    float size;                     /* TILE: side; RING / DISC: outer diameter; CHEVRON / DIAMOND: width; ARROW: shaft
                                       width (0 = 1, ARROW 0.25) */
    float yaw;                      /* radians about +y as arc_m4_rotate_y (TILE, CHEVRON: points along +x at 0, DIAMOND);
                                       to point along (dx, dz): arc_atan2f(-dz, dx) */
    float x2, z2;                   /* ARROW: the tip */
    float inner;                    /* RING: inner diameter as a share of size (0 = 0.8); TILE: corner radius as a share
                                       of the side (0 square .. 0.5 round) */
    float head;                     /* ARROW: head length (0 = 2.5 x the shaft width) */
    uint32_t fill_rgb; float fill_alpha;   /* fill_alpha 0 = no fill */
    uint32_t edge_rgb; float edge_width;   /* edge_width in screen pixels (0 = no edge) */
    float edge_alpha;               /* 0 = 1 */
    float pulse, pulse_amount;      /* breathing: Hz and 0..1 (the fill fades by up to that much) */
    float dash;                     /* dashed edge: world units on, the same off (0 = solid) */
    bool on_top;                    /* also a faint copy where something covers it */
    float y;                        /* the ground height when there is no terrain or height function */
    arc_terrain terrain;            /* lie on this terrain ({0} = none) */
    float (*height)(void *ud, float x, float z); void *height_ud;   /* or ask your own function */
    float lift;                     /* above the ground (0 = 0.02) */
    const char *label;              /* text above it (NULL = none) */
    uint32_t label_rgb;             /* 0 = edge_rgb, or white */
    float label_height, label_scale;   /* world units above the ground (0 = 0.8); text scale (0 = 2) */
} arc_marker;
ARC_API void arc_draw_marker(const arc_marker *m);
ARC_API arc_texture arc_water_shore_bake_terrain(arc_terrain t, float level, int res, float reach, arc_texture reuse);   /* 0.10.41 (see arc_water) */
ARC_API float  arc_terrain_height(arc_terrain t, float x, float z);    /* on the drawn triangles; outside, the nearest edge */
ARC_API arc_v3 arc_terrain_normal(arc_terrain t, float x, float z);    /* smooth (as lit), unit length */
ARC_API bool   arc_terrain_inside(arc_terrain t, float x, float z);
/* the first hit along dir (any length) within max_dist: *dist and *point set (either may be NULL) */
ARC_API bool   arc_terrain_raycast(arc_terrain t, arc_v3 origin, arc_v3 dir, float max_dist, float *dist, arc_v3 *point);
/* editing: raise (amount < 0: lower) with a smooth falloff to `radius`; flatten toward a height by strength 0..1;
   replace them all. The chunks follow at once; scatter keeps its places until arc_scatter_rebuild. */
ARC_API void   arc_terrain_sculpt(arc_terrain t, float x, float z, float radius, float amount);
ARC_API void   arc_terrain_flatten(arc_terrain t, float x, float z, float radius, float height, float strength);
ARC_API void   arc_terrain_set_heights(arc_terrain t, const float *heights);   /* samples_x * samples_z */
/* 0.10.79 a road or path along points (y not used): a smooth curve through them, levelled across, with gentle slopes along, and painted with a layer
   (-1 = none). Before scatters and floras are made, or rebuild them; keep plants off with the layer: they grow on theirs only. */
ARC_API void   arc_terrain_road(arc_terrain t, const arc_v3 *points, int n, float width, int layer);
/* the splat map: paint a layer in (strength 0..1, smooth falloff; the other layers make room), fill from rules, or
   ask a layer's weight 0..1 at a point (footstep sounds, what grows where) */
ARC_API void   arc_terrain_paint(arc_terrain t, float x, float z, float radius, int layer, float strength);
typedef struct {
    int   layer;                        /* the layer this rule lays down */
    float height_min, height_max;       /* world heights where it applies (both 0 = any height) */
    float slope_min, slope_max;         /* degrees from flat (both 0 = any slope) */
    float blend;                        /* softness of its edges: world units of height, degrees of slope (0 = 2) */
    float amount;                       /* 0..1 how fully it covers where it applies (0 = 1) */
} arc_splat_rule;
ARC_API void   arc_terrain_splat_rules(arc_terrain t, const arc_splat_rule *rules, int n);   /* whole map from layer 0; later rules over earlier */
ARC_API float  arc_terrain_layer_weight(arc_terrain t, float x, float z, int layer);
/* full-detail triangles in world space, 3 points each: fills up to `max` points and returns how many there are (out
   NULL: just the count). For arc_physics_add_triangles and arc_navmesh_add_triangles. */
ARC_API int    arc_terrain_triangles(arc_terrain t, arc_v3 *out, int max);
ARC_API arc_texture arc_terrain_splat_map(arc_terrain t);   /* RGBA = layer weights (for a minimap) */
/* 0.10.13 (Grand Token Acquisition): ten kinds of ground from four layers. Bake the map's look into a colour map and let
   the layers add texture on top; write a whole splat map at once (both the texture and the copy arc_terrain_layer_weight,
   _paint and scatter read; arc_texture_update on arc_terrain_splat_map changes only the picture). */
ARC_API void   arc_terrain_set_color_map(arc_terrain t, arc_texture tex);   /* copied now: call again after changing tex; {0} = none */
ARC_API void   arc_terrain_set_splat(arc_terrain t, const uint8_t *rgba);   /* splat_res * splat_res RGBA weights, rows along +x from origin */
ARC_API int    arc_terrain_splat_res(arc_terrain t);                        /* the splat map's side in pixels */

typedef struct { uint32_t id; } arc_scatter;
typedef struct {
    arc_mesh mesh;              /* drawn for each copy (its LODs, texture, material and shadow casting apply) */
    float density;              /* copies per square world unit where everything allows (spread evenly, jittered) */
    int   layer;                /* -1 = on any ground; else where that layer's weight is at least min_weight */
    float min_weight;           /* 0 = 0.5 */
    float height_min, height_max;   /* both 0 = any height */
    float slope_max;            /* degrees (0 = 35) */
    float scale_min, scale_max; /* random size (0 = 1) */
    float align;                /* 0 = upright, 1 = leaning with the ground */
    float sink;                 /* pushed this far into the ground, in the mesh's own units (scaled with each copy): the
                                   mesh's origin goes on the ground, so -0.5 stands a built-in shape (centred) on it */
    bool  fixed_yaw;            /* false = a random turn about the vertical */
    uint32_t tint, tint2;       /* each copy a random mix of the two (0 = white) */
    float draw_distance;        /* copies further from the camera are not drawn; they shrink away over the last 15% (0 = 60) */
    uint32_t seed;
    float clump;                /* 0.10.78: 0 = spread evenly .. 1 = in groups with bare ground between them (density is then that of a group's middle) */
    float clump_size;           /* metres from group to group, about (0 = 25) */
    uint32_t clump_seed;        /* scatters with the same one share their groups (ferns under the trees) */
    arc_v3 keep_off[16]; int keep_off_count;   /* 0.10.78: circles without copies: x, radius (in y!), z */
} arc_scatter_desc;
ARC_API arc_scatter arc_scatter_create(arc_terrain t, const arc_scatter_desc *d);
ARC_API void   arc_scatter_destroy(arc_scatter s);
ARC_API void   arc_scatter_rebuild(arc_scatter s);      /* after sculpting or painting: places from the same seed */
ARC_API void   arc_scatter_draw(arc_scatter s);         /* from draw(): copies in view within draw_distance */
ARC_API int    arc_scatter_count(arc_scatter s);        /* copies placed (drawn or not) */
ARC_API arc_m4 arc_scatter_matrix(arc_scatter s, int i);   /* copy i's model matrix (0 .. count - 1): obstacles, picking */
ARC_API int    arc_scatter_drawn(arc_scatter s);        /* copies the last arc_scatter_draw drew */

/* 0.10.79 landscapes made by ARC: ground shaped by running water (rivers cut the valleys and leave the ridges), and coloured by height and slope with
   four textures made to match. The same seed gives the same land on every machine: safe for online games.
       ter = arc_land_create(&(arc_land_desc){ .kind = ARC_LAND_VALLEY, .seed = 7, .size = 400 });                                  // init
       wood = arc_flora_create(ter, &(arc_flora_desc){ .kind = ARC_FLORA_WOODLAND, .water = true });                              // it grows on layer 0
       arc_terrain_draw(ter, ARC_WHITE); arc_flora_draw(wood); then arc_draw_water with .level = 0                                // draw
   It lies round (0, 0), and y = 0 is the water: sea, lake or river beds are below it, all other ground above. Layers: 0 the open ground (grass, sand ..),
   1 earth and shores, 2 rock, 3 snow or what lies high. It is an arc_terrain like any other: sculpt it, add roads, free it with arc_terrain_destroy. */
typedef enum { ARC_LAND_HILLS, ARC_LAND_MOUNTAINS, ARC_LAND_VALLEY /* a river between mountains */, ARC_LAND_BASIN /* a lake with mountains all round */,
               ARC_LAND_ISLAND, ARC_LAND_CANYON, ARC_LAND_DUNES, ARC_LAND_COUNT } arc_land_kind;
typedef enum { ARC_LOOK_AUTO, ARC_LOOK_GREEN, ARC_LOOK_ALPINE, ARC_LOOK_TROPICAL, ARC_LOOK_DESERT, ARC_LOOK_SNOW, ARC_LOOK_VOLCANIC, ARC_LOOK_COUNT } arc_land_look;
typedef struct {
    arc_land_kind kind;
    uint32_t seed;
    int   samples;                 /* heights a side, 33 .. 2049; 0 = 257. 513 has finer ridges and takes about four times as long */
    float size;                    /* metres a side; 0 = 400 */
    float height;                  /* metres from the water to the highest point; 0 = what suits the kind and size */
    float worn;                    /* how much water has shaped it: 0 = 1; 2 = old, wide valleys; -1 = not at all */
    float rough;                   /* small bumps: 0 = 1; -1 = none */
    arc_land_look look;            /* AUTO: what suits the kind */
    arc_v3 flat[16]; int flat_count;   /* level places for houses and the start: x, radius (in y!), z; at least a little above the water */
} arc_land_desc;
ARC_API arc_terrain arc_land_create(const arc_land_desc *d);
/* Only the heights (samples * samples, as arc_terrain_desc wants them); flow (may be NULL): the square metres of land whose rain runs through each
   place, large along streams. Returns the samples a side. With out = NULL only that. */
ARC_API int  arc_land_heights(const arc_land_desc *d, float *out, float *flow);
/* The four textures of a look (free them with arc_texture_destroy after giving them to a terrain), and painting any terrain that has them by height and
   slope: your own heights, or after sculpting. water: y of the water (shores); snow: 0..1 how far up snow starts (0 = the look's own, -1 = none) */
ARC_API void arc_land_textures(arc_land_look look, uint32_t seed, arc_texture out[4]);
ARC_API void arc_land_paint(arc_terrain t, arc_land_look look, uint32_t seed, float water, float snow);

/* 0.10.82 rivers and streams that follow the land: where its rain gathers, down to the water (water_y) or over the edge of a land without any. Each cuts its bed
   into the terrain, so make them before plants and shore fields; steep places run fast and white. Water that never stands still: the pattern moves with the flow.
       rivers = arc_river_create(ter, &(arc_river_desc){ .streams = 4 });      // init, after arc_land_create and roads, before arc_flora_create
       arc_river_draw(rivers);                                                 // draw, after the terrain
   Things float down them with arc_physics_float; arc_river_at tells a game where a swimmer is carried. */
typedef struct {
    int   streams;                         /* at most this many (0 = 4, up to 12): the longest first. Flat or small lands may have fewer */
    float width;                           /* metres, the widest (0 = what suits the size); springs start at half of it. The ground's grid sets a least width */
    float depth;                           /* metres (0 = by width) */
    float water_y;                         /* the sea or lake they run into */
    float min_length;                      /* metres; shorter ones are left out (0 = a seventh of the land) */
    int   layer;                           /* the terrain layer painted along them (0 = layer 1, earth and shores; -1 = none): plants on layer 0 keep off it */
    uint32_t shallow_rgb, deep_rgb;        /* 0 = 0x6CB8A8, 0x1C5560 */
} arc_river_desc;
typedef struct { uint32_t id; } arc_river;
ARC_API arc_river arc_river_create(arc_terrain t, const arc_river_desc *d);
ARC_API void   arc_river_destroy(arc_river r);           /* the beds stay */
ARC_API void   arc_river_draw(arc_river r);
ARC_API bool   arc_river_at(arc_river r, float x, float z, arc_water_spot *out);     /* false: no river there */
ARC_API int    arc_river_streams(arc_river r);
ARC_API int    arc_river_points(arc_river r, int stream, arc_v3 *out, float *width, int max);   /* its middle from the spring down, about a grid cell apart: for bridges, mills, fish. Returns how many there are */
/* Everything dynamic in w that is in the water floats, bobs, tips and drifts, by its mass and size (lighter than 1000 kg a cubic metre floats; default bodies weigh exactly
   that: give a wooden crate half). water or rivers may be left out (NULL, {0}). Every tick, just before arc_physics_step. Deterministic, like the rest of the physics. */
ARC_API void   arc_physics_float(arc_physics w, const arc_water *water, arc_river rivers);

/* 0.10.94 what a boat leaves on the water: foam along the two waves its bow throws out, churned water behind the stern that thins out into lace, riding the sea's own
   waves; and spray off the bow, more when it meets a wave. All made by ARC, for any arc_water (still or with swell).
       wake = arc_wake_create(&(arc_wake_desc){ .length = 5.6f, .width = 1.8f });               // init, one for each boat
       arc_wake_tick(wake, &sea, boat.pos, boat.yaw, boat.speed);                                // tick, always: a boat that lies still leaves none
       arc_draw_water(&sea); arc_wake_draw(wake, &sea, alpha); arc_draw_particles();             // draw
   Looks only: not in saved states. A boat that is somewhere else at once (a new game) starts a new wake; the old one fades where it is. */
typedef struct {
    float length, width;                   /* the hull at the water, metres (0 = 5, and a third of the length) */
    float seconds;                         /* how long foam stays (0 = 12) */
    float spray;                           /* how much of it (0 = 1; -1 = none) */
} arc_wake_desc;
typedef struct { uint32_t id; } arc_wake;
ARC_API arc_wake arc_wake_create(const arc_wake_desc *d);      /* at most 16 */
ARC_API void   arc_wake_destroy(arc_wake w);
ARC_API void   arc_wake_tick(arc_wake w, const arc_water *water, arc_v3 at, float yaw, float speed);   /* at: its middle; yaw as arc_m4_trs_y; speed: metres a second along its nose, below 0 backwards */
ARC_API void   arc_wake_draw(arc_wake w, const arc_water *water, float alpha);
ARC_API void   arc_wake_clear(arc_wake w);
ARC_API int    arc_wake_points(arc_wake w);                    /* how much of a trail there is (0: none), for tests */
/* drops and mist thrown up from `at`: 0.1 a foot in the shallows, 1 somebody jumps in, 3 a boulder. In tick; arc_draw_particles shows them */
ARC_API void   arc_water_splash(arc_v3 at, float size);

/* 0.10.78 plants made by ARC: no files needed. Each is one mesh with its picture, two simpler versions for further away (arc_mesh_set_lod)
   and its movement in the wind (arc_set_wind). Different seeds give different trees of a kind: three or four are enough for a wood.
       arc_mesh oak = arc_plant_make(&(arc_plant_desc){ .kind = ARC_PLANT_BROADLEAF, .seed = 3 });      // init
       arc_draw_mesh(oak, arc_m4_trs_y(pos, yaw, arc_v3_make(1, 1, 1)), 0xFFFFFF);                     // draw; it stands on pos
   Or use it as any mesh in arc_scatter, with instanced drawing or a level. */
typedef enum { ARC_PLANT_GRASS, ARC_PLANT_FLOWERS, ARC_PLANT_REEDS, ARC_PLANT_FERN, ARC_PLANT_BUSH, ARC_PLANT_BROADLEAF, ARC_PLANT_BIRCH,
               ARC_PLANT_CONIFER, ARC_PLANT_PALM, ARC_PLANT_DEADWOOD, ARC_PLANT_COUNT } arc_plant_kind;
typedef struct {
    arc_plant_kind kind;
    uint32_t seed;
    float height;                          /* metres; 0 = usual for its kind (grass 0.45, bush 1.3, broadleaf 8, conifer 11 ...) */
    float fullness;                        /* how much leaf: 0 = 1; 0.5 thin, 1.5 dense (more triangles) */
    uint32_t leaf, leaf2, bark, flower;    /* colours; 0 = usual. Leaves run from leaf (low, inside) to leaf2 (tips): 0x8A3A10, 0xE08A20 for autumn */
} arc_plant_desc;
ARC_API arc_mesh arc_plant_make(const arc_plant_desc *d);
ARC_API void     arc_plant_destroy(arc_mesh m);           /* with its simpler versions (arc_mesh_destroy leaves those) */
/* 0.10.78 a whole landscape's plants in one call: trees in groups with clearings, bushes and ferns between them, grass and flowers, reeds along water.
       arc_flora wood = arc_flora_create(ter, &(arc_flora_desc){ .kind = ARC_FLORA_WOODLAND, .seed = 1, .water = true, .water_y = 0.6f });   // init
       arc_flora_draw(wood);                                                                                  // draw(), with the terrain
   Trees and how thick their trunks are, to walk into or hide behind: for (i < arc_flora_tree_count(wood)) arc_flora_tree(wood, i). */
typedef enum { ARC_FLORA_MEADOW, ARC_FLORA_WOODLAND, ARC_FLORA_PINEWOOD, ARC_FLORA_TROPICAL, ARC_FLORA_DRY, ARC_FLORA_COUNT } arc_flora_kind;
typedef struct {
    arc_flora_kind kind;
    uint32_t seed;
    int   layer;                           /* grows on this terrain layer (0: the first); -1 = any */
    float trees, bushes, grass;            /* how many of each: 0 = 1; 2 = twice; -1 = none */
    float distance;                        /* how far grass is drawn, metres; 0 = 55 (bushes 2.5 times, trees 6 times that) */
    bool  water; float water_y;            /* nothing grows below this; reeds at its edge */
    float height_max;                      /* no trees above this; 0 = no limit */
    arc_v3 keep_off[16]; int keep_off_count;   /* circles without plants: x, radius (in y!), z: houses, roads, the start */
} arc_flora_desc;
typedef struct { uint32_t id; } arc_flora;
typedef struct { arc_v3 pos; float radius, height; } arc_flora_trunk;
ARC_API arc_flora arc_flora_create(arc_terrain t, const arc_flora_desc *d);
ARC_API void   arc_flora_destroy(arc_flora f);
ARC_API void   arc_flora_rebuild(arc_flora f);            /* after the terrain changed */
ARC_API void   arc_flora_draw(arc_flora f);
ARC_API int    arc_flora_tree_count(arc_flora f);
ARC_API arc_flora_trunk arc_flora_tree(arc_flora f, int i);
ARC_API int    arc_flora_count(arc_flora f);              /* all its plants (drawn or not) */
/* 0.10.83 animals, made and moved by ARC: no files needed. Herds graze, wander and run from what scares them, flocks take off and land again, ducks swim, shoals dart.
   They keep to ground they can stand on (not in water, rivers or on cliffs), go round trees, and follow each other.
       animals = arc_fauna_create(&(arc_fauna_desc){ .terrain = ter, .flora = wood, .rivers = rivers, .suits = ARC_FLORA_WOODLAND, .water = true });    // init: what lives in such country
       arc_fauna_scare(animals, player, 0);  arc_fauna_tick(animals, &sea);                                                                            // tick
       arc_fauna_draw(animals, alpha);                                                                                                                  // draw, before arc_draw_water
   Or your own: .group = { { ARC_ANIMAL_SHEEP, 20, { 40, 0, 10 } }, { ARC_ANIMAL_GULL } }, .group_count = 2. Shoot one: arc_fauna_ray, then arc_fauna_remove. Same seed, same calls:
   the same animals in the same places on every machine. */
typedef enum { ARC_ANIMAL_DEER, ARC_ANIMAL_SHEEP, ARC_ANIMAL_COW, ARC_ANIMAL_HORSE, ARC_ANIMAL_WOLF, ARC_ANIMAL_RABBIT, ARC_ANIMAL_GULL, ARC_ANIMAL_CROW, ARC_ANIMAL_DUCK,
               ARC_ANIMAL_FISH, ARC_ANIMAL_COUNT } arc_animal_kind;
typedef struct {
    arc_animal_kind kind;
    int    count;                          /* 0 = usual for its kind (a dozen sheep, four wolves); at most 256 */
    arc_v3 home;                           /* they stay round here (y is not used); all 0 = a place that suits them is found */
    float  range;                          /* how far they wander from it, metres; 0 = 45 (fish 18) */
} arc_fauna_group;
typedef struct {
    arc_terrain terrain;                   /* needed */
    arc_flora flora; arc_river rivers;     /* may be left out: trees to go round, rivers to keep out of */
    bool  water; float water_y;            /* the sea or lake: ducks, gulls and fish; nobody else walks in */
    uint32_t seed;
    arc_flora_kind suits;                  /* without groups: the animals of such country */
    float amount;                          /* without counts: 2 = twice as many; 0 = 1 */
    float distance;                        /* how far they are drawn: 0 = 1; 2 = twice as far (a deer 290 m, a rabbit 130 m, fish 60 m) */
    arc_fauna_group group[16]; int group_count;
    const struct arc_scene *scene;         /* 0.10.91: and those placed in this scene (its `animals`), where they were put. Without groups of your own, only those */
} arc_fauna_desc;
typedef struct { uint32_t id; } arc_fauna;
typedef struct { arc_animal_kind kind; int group; arc_v3 pos, vel; float yaw, radius, height; bool scared, flying; arc_mesh mesh; uint32_t look; int coat; } arc_animal;   /* pos: its feet. Draw it yourself: arc_draw_animal(a.kind, a.coat, matrix, a.look) */
ARC_API arc_fauna arc_fauna_create(const arc_fauna_desc *d);
ARC_API void   arc_fauna_destroy(arc_fauna f);
ARC_API bool   arc_fauna_stale(arc_fauna f);                                        /* 0.10.91: its scene's animals are no longer those it was made with (someone edited them): make it again. For arc_scene_edit_desc.changed */
ARC_API void   arc_fauna_tick(arc_fauna f, const arc_water *water);              /* water: ducks ride its waves; NULL = still water at water_y */
ARC_API void   arc_fauna_scare(arc_fauna f, arc_v3 at, float radius);            /* those within radius run or fly from `at`, and take their neighbours along. 0 = as near as each kind lets
                                                                                    someone come (a deer 20 m, a sheep 9): call it every tick with the player's place; a shot: 60.
                                                                                    0.10.85 negative: so many times that: -0.4 creeping, -1.4 running */
ARC_API void   arc_fauna_draw(arc_fauna f, float alpha);
ARC_API int    arc_fauna_count(arc_fauna f);                                      /* with the removed ones: numbers stay the same */
ARC_API bool   arc_fauna_animal(arc_fauna f, int i, arc_animal *out);             /* false: removed, or no such number */
ARC_API void   arc_fauna_remove(arc_fauna f, int i);                              /* shot, caught, eaten */
ARC_API int    arc_fauna_ray(arc_fauna f, arc_v3 from, arc_v3 dir, float max_t, float *t);   /* the first one a shot or a look meets; -1 none. Trees and hills do not stop it: compare t */
ARC_API size_t arc_fauna_save(arc_fauna f, void *buf, size_t cap);               /* returns the size needed; writes when cap is enough. For rewind, rollback and saved games */
ARC_API bool   arc_fauna_load(arc_fauna f, const void *buf, size_t size);        /* into one made from the same description */
/* One animal's mesh, for your own rules: standing on y = 0, facing +z. look: 0 to 2, different coats (a stag is deer 0). It moves by its tint: step 0..1 round a stride or a wing beat,
   move 0..1 (0 stands or glides, 0.5 walks, 1 runs or beats hard), pose 0..1 (head down to graze; a bird's wings folded). Keep it upright (birds may bank).
       arc_draw_mesh(cow, arc_m4_trs_y(pos, yaw, arc_v3_make(1, 1, 1)), arc_animal_pose(walked / 1.3f, 0.5f, 0)); */
ARC_API arc_mesh arc_animal_make(arc_animal_kind kind, uint32_t look);
ARC_API uint32_t arc_animal_pose(float step, float move, float pose);
/* 0.10.84 your own animal models instead of ARC's simple ones: any mesh with one texture, no skeleton needed. ARC works out from its shape which part is leg, neck, head, tail or wing, and
   walks, grazes, gallops, flies and swims it. tools/animal_import.py turns a .glb (from Ludo, say) into the two files a look needs: NAME.arcm and a light NAME_far.arcm.
       arc_animal_models("assets/animals");      // init, before arc_fauna_create: deer.arcm, sheep.arcm ... and other looks as deer_1.arcm, deer_2.arcm; what is missing stays ARC's own
   Returns how many it took. Looks without a file of their own are the first one in another coat. samples/animals/assets/animals has all ten, ready to copy.
   arc_animal_model does it for one mesh of yours: standing on y = 0, facing +z, as big as it is to be ({0} goes back to ARC's own; you still own the meshes). False: it could not tell its legs. */
ARC_API int    arc_animal_models(const char *folder);
ARC_API bool   arc_animal_model(arc_animal_kind kind, int look, arc_mesh m, arc_mesh far_);
ARC_API void   arc_draw_animal(arc_animal_kind kind, int look, arc_m4 model, uint32_t pose);   /* one of them (pose: arc_animal_pose), with its coat and far version */

/* ======================================================================== */
/* Flow fields and crowds (0.10.35): one field per goal, hundreds of units  */
/* ======================================================================== */
/* For RTS groups: a cost grid on the x/z plane (0 = blocked, 1 normal, up to 254 slow; buildings with block_box), and
   flow fields toward goals that any number of units sample. One right-click = one field, not 200 path searches.
     G.flow = arc_flow_create(128, 128, arc_v3_make(0, 0, 0), 1.0f, 0);          // in init (malloc'd once)
     int f = arc_flow_field(G.flow, goal, 6.0f);   arc_crowd_order(G.u, ids, n, f); // on an order
     arc_crowd_update(G.u, G.n, G.flow, &G.hash, NULL, arc_dt());                // every tick
   Fields are integer Dijkstra (straight steps 10 x the entered cell's cost, diagonals 14 x, no corner cutting past
   blocked cells), so they are the same on every machine. A goal in a blocked area moves to the nearest open cell.
   Fields for the same goal cell and radius are shared; with max_fields in use the least recently used is recycled
   (`arc_flow_get_stats().evictions`: keep max_fields above the goals in use). A cost change marks every field to be
   rebuilt the next time it is asked for. Save the grid with arc_flow_save / arc_flow_load in save_state / load_state
   (costs and the cache's bookkeeping, about 2 bytes a cell; the fields are recomputed when next used, not counted as
   builds). Units (arc_crowd_unit) are plain data in the game's state. */
typedef struct { uint32_t id; } arc_flow;
typedef struct { uint32_t builds, evictions; int fields, dirty, max_fields, blocked_cells; int waiting; /* 0.12.0: for their turn under a budget */ } arc_flow_stats;
ARC_API arc_flow arc_flow_create(int w, int h, arc_v3 origin, float cell, int max_fields);   /* max_fields 0 = 32, up to 4096 (0.12.0; 5 bytes a cell each); all cost 1 */
ARC_API void     arc_flow_destroy(arc_flow f);
ARC_API void     arc_flow_set_cost(arc_flow f, int x, int y, uint8_t cost);   /* 0 = blocked, 1 normal, up to 254 slow */
/* from a tile grid: cost(id) per cell (NULL: id 0 = open, anything else blocked) */
ARC_API void     arc_flow_set_costs(arc_flow f, const arc_grid *g, uint8_t (*cost)(uint8_t id));
/* from a terrain: steeper than max_slope (radians) blocked, slopes cost 1..5; also gives units their height */
ARC_API void     arc_flow_set_costs_terrain(arc_flow f, arc_terrain t, float max_slope);
/* buildings: blocks every cell the box overlaps (true), or takes one block away (false); blocks nest */
ARC_API void     arc_flow_block_box(arc_flow f, float x0, float z0, float x1, float z1, bool blocked);
ARC_API uint8_t  arc_flow_cost(arc_flow f, int x, int y);                     /* with blocks; 0 outside */
ARC_API bool     arc_flow_blocked_at(arc_flow f, arc_v3 pos);
/* a field toward goal; returns its index 0 .. max_fields - 1, or -1. The goal cells: open cells whose centre is within
   goal_radius of the goal cell's centre. 0.10.39: a goal inside a blocked area (a building's centre, a rock) means
   "next to it": the open cells within goal_radius of that area's cells, and always those touching it, so units arrive
   at whichever side they reach (aim at a building's centre with a small radius, 0.5). Areas over 4096 cells (a long
   wall joined to the map's edge) fall back to the open cell nearest the goal. */
ARC_API int      arc_flow_field(arc_flow f, arc_v3 goal, float goal_radius);
/* 0.12.0 at most this many fields worked out a tick, for when many new goals appear at once (0, the default: at once, when asked). A new field, or one asked for after a cost change, then waits
   its turn, first asked first built; the turn comes at the end of the tick, side by side on the cores. Until then arc_flow_is_ready is false, arc_flow_dir gives 0,0 and _distance -1:
   walk straight on (arc_crowd_update walks toward the goal). The order depends only on the calls, so replays stay the same; saves keep it. Call it once, after arc_flow_create. */
ARC_API void     arc_flow_set_budget(arc_flow f, int fields_per_tick);
ARC_API bool     arc_flow_is_ready(arc_flow f, int field);
ARC_API arc_v2   arc_flow_dir(arc_flow f, int field, arc_v3 pos);       /* unit direction (x, z), blended between cells; 0,0 at the goal */
ARC_API float    arc_flow_distance(arc_flow f, int field, arc_v3 pos);  /* cost-weighted distance to go (world units); < 0 = unreachable */
ARC_API bool     arc_flow_line_clear(arc_flow f, arc_v3 a, arc_v3 b);   /* straight line over open cells (corners: both sides open) */
ARC_API void     arc_flow_draw(arc_flow f, int field, uint32_t rgb);    /* an arrow per cell, from draw */
ARC_API arc_flow_stats arc_flow_get_stats(arc_flow f);
ARC_API size_t   arc_flow_save(arc_flow f, void *buf, size_t cap);      /* returns the size needed (writes when cap is enough) */
ARC_API bool     arc_flow_load(arc_flow f, const void *buf, size_t size);

/* A unit of a crowd. Set pos, speed, accel, radius, mask (team bits) and priority; give orders with arc_crowd_order.
   The fields after `slot` are arc_crowd_update's working state: zero them with the rest, then leave them alone. */
typedef struct {
    arc_v3 pos, vel;
    float speed, accel, radius;   /* accel 0 = 20 units/s^2 */
    int   field;                  /* -1 = hold position */
    uint32_t mask;                /* team / layer bits */
    uint8_t  priority;            /* higher pushes lower; moving pushes idle */
    bool  arrived, stuck;         /* stuck: no progress for stuck_time (the unit keeps trying) */
    bool  slotted;                /* the last stretch goes straight to `slot` (arc_crowd_formation), when in sight */
    arc_v3 slot;
    arc_v3 hold; float best, still; uint32_t gen; bool displaced;
} arc_crowd_unit;
typedef struct {
    float separation;             /* share of an overlap undone per pass (0 = 0.65) */
    float avoid_lookahead;        /* how far ahead slower units are steered round (0 = 2) */
    float arrive_spread;          /* a gap that still counts as touching an arrived unit of the group (0 = 0.15) */
    int   passes;                 /* push-apart passes a tick (0 = 4) */
    float stuck_time;             /* seconds without progress before `stuck` (0 = 1) */
    float slot_range;             /* go straight for the slot within this flow distance + 8 (0 = 0) */
} arc_crowd_desc;
/* give units (ids[0..n-1], or the first n when ids is NULL) a field (-1 = hold where they are): clears arrived,
   stuck and slotted */
ARC_API void arc_crowd_order(arc_crowd_unit *u, const int *ids, int n, int field);
/* every tick: each unit follows its field, steers round slower units ahead, is pushed apart from the others (through
   s, which needs room for n and is refilled here), kept out of blocked cells, and arrives when in the goal or touching
   an arrived unit of the same field (group arrival). Idle units give way to moving ones and walk back after. Height:
   the terrain given to arc_flow_set_costs_terrain, else the grid's origin.y. Uses the frame arena. */
ARC_API void arc_crowd_update(arc_crowd_unit *u, int n, arc_flow f, arc_spatial *s, const arc_crowd_desc *d, float dt);
/* formation slots around goal, rows facing the way the group travels, front units to the front row: slots[k] is for
   ids[k] (or unit k). Set u.slot = slots[k] and u.slotted = true after arc_crowd_order to use them. */
ARC_API void arc_crowd_formation(const arc_crowd_unit *u, const int *ids, int n, arc_v3 goal, float spacing, arc_v3 *slots);

/* ======================================================================== */
/* RTS screens (0.10.36): box selection, bars over units, the minimap       */
/* ======================================================================== */
/* The camera is ARC_RIG_RTS (camera rigs). Selection is local UI that turns into the game's commands: arc_select_box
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
   trapezoid in pixels}. */
ARC_API int  arc_select_box(arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max);   /* returns the count (out: the first max) */
ARC_API int  arc_select_box_ex(const arc_camera *c, float view_w, float view_h, arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max);
ARC_API int  arc_select_pick(arc_v2 px, const arc_v3 *pos, const float *radius, int n);    /* -1 = none */
ARC_API int  arc_select_pick_ex(const arc_camera *c, float view_w, float view_h, arc_v2 px, const arc_v3 *pos, const float *radius, int n);
ARC_API void arc_draw_select_box(arc_v2 a, arc_v2 b, uint32_t rgb);   /* the drag rectangle: outline and a faint fill */
typedef struct { arc_v3 pos; float fill; uint32_t rgb; } arc_bar;    /* fill 0..1 */
/* bars of width x height pixels at any zoom, lift world units above pos; off-screen ones are skipped (0 = 24 x 4) */
ARC_API void arc_draw_bars(const arc_bar *bars, int n, float width_px, float height_px, float lift);
typedef struct {
    arc_texture ground;                  /* e.g. arc_terrain_splat_map or a baked colour map ({0}: plain dark) */
    float x0, z0, x1, z1;                /* the world it covers: x0, z0 at the top left */
    const arc_v3 *dots; const uint32_t *dot_rgb; int ndots; float dot_px;   /* dot_rgb NULL = white; dot_px 0 = 3 */
    arc_texture fog;                     /* optional: multiplied over the map (white = seen; same value in r, g, b) */
    const arc_cam_rig *rig;              /* optional: the camera's view on the ground, as a trapezoid */
} arc_minimap;
ARC_API void arc_draw_minimap(const arc_minimap *m, float x, float y, float w, float h);   /* screen rect, from draw */
/* a pixel inside the drawn minimap -> the world point (y 0); false outside it */
ARC_API bool arc_minimap_to_world(const arc_minimap *m, float x, float y, float w, float h, arc_v2 px, arc_v3 *out);

/* ======================================================================== */
/* Profiling                                                                */
/* ======================================================================== */

/* Named CPU timers, summed per frame. Shown by `stats`, included in dumps.
 *   ARC_PROF("physics") { ...code... }   */
ARC_API int  arc_prof_begin(const char *name);
ARC_API void arc_prof_end(int id);
#define ARC_PROF(name) for (int _arc_p = arc_prof_begin(name), _arc_once = 1; _arc_once; _arc_once = 0, arc_prof_end(_arc_p))

/* ======================================================================== */
/* Files                                                                    */
/* ======================================================================== */

/* Read a whole file into the given arena (NUL-terminated). NULL on failure. */
ARC_API uint8_t *arc_file_read(const char *path, arc_arena *a, size_t *size_out);
ARC_API bool     arc_file_write(const char *path, const void *data, size_t size);
ARC_API bool     arc_file_exists(const char *path);
/* Asset packs: one .arcpak holds many files (zlib-compressed where that helps; tools/arcpak.py makes them).
   Every ARC loader (meshes, textures, sounds, fonts, arc_file_read) looks in mounted packs first, by the same
   relative path ("assets/ui/icons.png"); the newest pack wins. assets.arcpak next to the program is mounted
   at startup. */
ARC_API bool     arc_pack_mount(const char *path);
ARC_API bool     arc_pack_mount_memory(const uint8_t *data, size_t size, const char *name);

/* ======================================================================== */
/* Loading in the background (0.7.1)                                        */
/* ======================================================================== */

/* Loads between arc_load_begin and arc_load_end are queued instead of done at once: arc_texture_load(_ex),
   arc_mesh_load, arc_sound_load and arc_music_load return their handle straight away ({0} if the file is missing, as
   always) and it becomes ready once the file has been read, decoded and handed to the GPU.
     init():  arc_load_begin(0); G.ship = arc_mesh_load("assets/ship.arcm"); ...; arc_load_end();
   - Desktop: worker threads read and decode (PNG, JPEG, .arct, .arcm, sounds; --load-threads N, default the CPU count
     less one, 1 to 4); the main thread uploads, within a time budget each frame (arc_load_set_budget, 4 ms), so frames
     stay smooth. Web: the main thread does both, a slice within the budget each frame (0.8.6: with
     arc_app.browser_decode the browser decodes JPEG/PNG off the main thread; packs fetched on demand: arc_pack_fetch).
   - Until ready a handle is safe: a texture draws nothing and is 0 x 0, a mesh draws nothing (no triangles, zero
     bounds), a sound plays nothing (arc_play gives no voice), arc_music_play waits and starts the music when it is
     ready. Settings made meanwhile (arc_mesh_set_texture / _material / _double_sided / _cast_shadow, arc_sound_set_*,
     arc_texture_set_smooth, arc_music_set_volume) are kept. A load that fails logs as usual and stays empty.
   - While a group (flags 0) loads, ticks wait: tick() is not called, and draw() is replaced by arc_app.draw_loading
     (or ARC's loading screen). The game's first tick then sees everything loaded, so ticks, dumps and replays do not
     depend on how long loading took. arc_load_on_done runs a function (main thread) when a group is done: work that
     needs the data (bounds, copying a material) goes there or in tick().
   - ARC_LOAD_BACKGROUND groups load while the game runs (the next level's assets). On desktop when they finish depends
     on the machine, so tick logic must not depend on it (check arc_load_done only to start using them, and keep that
     out of anything a replay must reproduce).
   - Headless runs (agents, tests) are deterministic: arc_load_end finishes the group before it returns, in queue order
     on the main thread, so a headless run gives the same dumps whether the game queues or loads at once.
   Fonts, animations and arc_image_load always load at once; packs are looked in first, as with every loader; hot reload
   (--hot) watches queued files too. Handles get the same ids in every run (they are reserved in queue order). */
typedef struct { uint32_t id; } arc_load_group;         /* {0} = every load queued so far */
enum { ARC_LOAD_BACKGROUND = 1 };
typedef struct {
    int total, done, failed;              /* files queued; finished (ready or failed); failed */
    long long bytes_total, bytes_done;    /* their file sizes */
    float progress;                       /* 0..1, by bytes (1 when done; also 1 for an empty group) */
    double seconds;                       /* wall-clock seconds from arc_load_begin until done, or so far (display only) */
} arc_load_info;
ARC_API void           arc_load_begin(int flags);       /* flags: 0 or ARC_LOAD_BACKGROUND; groups do not nest */
ARC_API arc_load_group arc_load_end(void);
ARC_API bool           arc_load_done(arc_load_group g);
ARC_API float          arc_load_progress(arc_load_group g);
ARC_API arc_load_info  arc_load_status(arc_load_group g);
ARC_API void           arc_load_wait(arc_load_group g);  /* finish it now, on this thread (blocks) */
ARC_API void           arc_load_on_done(arc_load_group g, void (*fn)(void *user), void *user);   /* at once if done already */
ARC_API void           arc_load_set_budget(float ms);    /* main-thread upload time per frame (default 4) */
ARC_API bool           arc_texture_ready(arc_texture t); /* loaded and usable (true for any texture that was not queued) */
ARC_API bool           arc_mesh_ready(arc_mesh m);
ARC_API bool           arc_sound_ready(arc_sound s);
ARC_API bool           arc_music_ready(arc_music m);
ARC_API void           arc_draw_loading_screen(float progress, const char *text);   /* ARC's own: text over a bar, centred */

/* ---- Packs fetched on demand (0.8.6): a web build that starts small and downloads the rest while the game runs ----
   A web build made with WEB_PACKS (build.sh / build.bat, tools/web_packs.py; docs/WEB.md) preloads only part of assets/
   (the title screen's files) and puts each listed folder in a pack next to index.html: assets/levels/ -> levels.arcpak.
   The page starts as soon as the small first package is in, and:
     arc_load_begin(ARC_LOAD_BACKGROUND); G.lvl = arc_mesh_load("assets/levels/l1.arcm"); ...; G.grp = arc_load_end();
   fetches levels.arcpak by itself (a file listed in a pack that is not here yet: its pack is fetched first, then the
   file loads from it), with progress in arc_load_progress(G.grp). arc_pack_fetch("levels.arcpak") starts a download
   early (e.g. on the title screen) and returns its group (inside an open group the pack becomes part of that group).
   Fetched packs are kept in the browser's Cache API keyed by their content hash, so a second visit (or a reload) reads
   them from the cache; a new build's changed pack is downloaded again and the old copy deleted.
   - Desktop and headless (and single-package web builds): the files are already here, loose under assets/ (or in a
     pack file of that name, which is mounted at once): arc_pack_fetch's group is done at once and nothing changes.
   - Only queued loads (arc_load_begin / end) wait for a pack; loading a file of a pack that is not here yet at once
     (outside a group) fails as for any missing file. arc_load_wait cannot wait for a download on the web. */
enum { ARC_PACK_NONE = 0, ARC_PACK_FETCHING, ARC_PACK_READY, ARC_PACK_FAILED };
ARC_API arc_load_group arc_pack_fetch(const char *name);   /* "levels.arcpak" (a URL relative to the page, or a file) */
ARC_API int            arc_pack_state(const char *name);   /* ARC_PACK_*: NONE before arc_pack_fetch (or a load) asked for it */
ARC_API bool           arc_pack_ready(const char *name);   /* mounted (or nothing to fetch: desktop, a single-package build) */
/* 0.10.9 arc_file_exists, or a file that a pack still to come holds (listed in arc_packs.txt, its pack not failed): a
   queued load of it will work. On desktop the same as arc_file_exists. */
ARC_API bool           arc_file_listed(const char *path);

/* ======================================================================== */
/* Developer tools (0.7.2): tile level editor, replay timeline              */
/* ======================================================================== */

/* ---- 0.10.8 level files (arc_level): layers of character rows, settings and objects, in a text format ARC reads and
   writes, so games don't write their own (Droids' request). A file:
     arclvl 1
     title = "Droids"                       # the file's settings: name = value
     layer "Deck 1" 32 16                   # a layer: name, width, height
     light = 0.8                            # the layer's settings
     |################################|     # height rows, each '|' + exactly width cells + '|'
     |#....e.........................#|
     object 3 5 droid class=4 facing=2      # objects: cell, kind, fields name=value
     end
   Values are bare words (letters, digits, _ . + - / :) or "quoted" (\" \\ \n inside); lines starting with # are comments
   (outside rows). Saving writes the same text for the same level (settings and objects in the order they were set), so
   files diff well in git and a saved file loads and saves back byte for byte. A malformed file is refused:
   arc_level_load returns NULL and arc_level_error() says where ("decks.arclvl:12: a row must be ..."). With --hot (or
   arc_app.hot_reload) a loaded level reloads when its file changes (arc_level_reloaded says so once; the editor reloads
   with it); cells keep their memory when the layer sizes are unchanged. Layers need not share a size (the editor wants
   them to). Cells are printable ASCII. Every getter takes layer -1 for the file's own settings. */
typedef struct arc_level arc_level;
ARC_API arc_level  *arc_level_new(void);
ARC_API arc_level  *arc_level_load(const char *path);   /* NULL on failure: arc_level_error() */
ARC_API arc_level  *arc_level_parse(const char *text, size_t len, const char *name);   /* name: for error messages */
ARC_API const char *arc_level_error(void);              /* the last load / parse / save problem ("" = none) */
ARC_API bool        arc_level_save(arc_level *l, const char *path);   /* path NULL = where it was loaded or last saved */
ARC_API bool        arc_level_reload(arc_level *l, const char *path); /* read again in place (path NULL = its own) */
ARC_API char       *arc_level_text(const arc_level *l, size_t *len);  /* the file's text (free() it) */
ARC_API bool        arc_level_reloaded(arc_level *l);   /* true once after a hot reload (rebuild what you build from it) */
ARC_API const char *arc_level_path(const arc_level *l);
ARC_API void        arc_level_free(arc_level *l);
ARC_API int         arc_level_layer_count(const arc_level *l);
ARC_API int         arc_level_add_layer(arc_level *l, const char *name, int w, int h, char fill);   /* its index, -1 */
ARC_API void        arc_level_remove_layer(arc_level *l, int layer);
ARC_API const char *arc_level_layer_name(const arc_level *l, int layer);
ARC_API void        arc_level_set_layer_name(arc_level *l, int layer, const char *name);
ARC_API int         arc_level_width(const arc_level *l, int layer);
ARC_API int         arc_level_height(const arc_level *l, int layer);
/* the layer's cells: height rows of width chars, each row followed by a '\0' (stride width + 1; edit them in place) */
ARC_API char       *arc_level_cells(arc_level *l, int layer);
ARC_API char        arc_level_cell(const arc_level *l, int layer, int x, int y);   /* 0 outside */
ARC_API void        arc_level_set_cell(arc_level *l, int layer, int x, int y, char c);
ARC_API const char *arc_level_get(const arc_level *l, int layer, const char *key, const char *def);   /* layer -1: the file's */
ARC_API float       arc_level_get_num(const arc_level *l, int layer, const char *key, float def);
ARC_API void        arc_level_set(arc_level *l, int layer, const char *key, const char *value);   /* NULL removes it */
ARC_API void        arc_level_set_num(arc_level *l, int layer, const char *key, float value);
ARC_API int         arc_level_setting_count(const arc_level *l, int layer);
ARC_API const char *arc_level_setting_key(const arc_level *l, int layer, int i);
ARC_API int         arc_level_object_count(const arc_level *l, int layer);
ARC_API int         arc_level_object_add(arc_level *l, int layer, int x, int y, const char *kind);   /* its index, -1 */
ARC_API void        arc_level_object_remove(arc_level *l, int layer, int i);   /* later objects move down one */
ARC_API const char *arc_level_object_kind(const arc_level *l, int layer, int i);
ARC_API int         arc_level_object_x(const arc_level *l, int layer, int i);
ARC_API int         arc_level_object_y(const arc_level *l, int layer, int i);
ARC_API void        arc_level_object_move(arc_level *l, int layer, int i, int x, int y);
ARC_API const char *arc_level_object_get(const arc_level *l, int layer, int i, const char *key, const char *def);
ARC_API float       arc_level_object_get_num(const arc_level *l, int layer, int i, const char *key, float def);
ARC_API void        arc_level_object_set(arc_level *l, int layer, int i, const char *key, const char *value);   /* NULL removes */
ARC_API void        arc_level_object_set_num(arc_level *l, int layer, int i, const char *key, float value);
ARC_API int         arc_level_object_field_count(const arc_level *l, int layer, int i);
ARC_API const char *arc_level_object_field_key(const arc_level *l, int layer, int i, int k);
ARC_API int         arc_level_object_at(const arc_level *l, int layer, int x, int y, int from);   /* first index >= from there, -1 */

/* ---- Tile level editor: any game with a grid of tiles can edit it in-game, the game owning the data and its file ----
   The game describes its palette and hands ARC a pointer to its grid; ARC draws a 2D top-down view over the game (or, with
   `world_cell` and `camera`, a grid over the game's own 3D view) and edits the cells in place, calling `changed` for every
   cell so the game rebuilds what it builds from them (meshes, collision, spawns). Nothing happens until arc_editor_begin.
     static const arc_editor_tile pal[] = { { '#', "Wall", 0x707880, ARC_KEY_W }, { '.', "Floor", 0x283038, ARC_KEY_F }, ... };
     arc_editor_begin(&(arc_editor_desc){ .name = "Deck 1", .width = 32, .height = 16, .cells = deck, .stride = 33,
                      .tiles = pal, .tile_count = 10, .changed = on_cell, .save = save_deck, .user = NULL });
   Opening: F2 (only with dev keys: arc_app.dev_keys or --dev; or desc.any_build), arc_editor_open(), or `editor on`.
   Ticks: the editor runs inside the tick, from the tick's input, like the UI kit (arc_ui_*): every click and key it reacts
   to is in recordings, so replays and `seek` redo the same edits. While it is open the game's tick() is not called
   (the game is paused; ARC's tick count still advances) until P ("play from here") lets it run with the editor open.
   draw() keeps being called. save/load hooks are not called while a replay plays or `seek` re-simulates (a replay never
   writes files); a replay that pressed load reads whatever the file holds now.
   Mouse: left = the tool with the selected tile, right = the same tool with the erase tile, middle drag (or SPACE + left)
   pans, wheel zooms at the pointer. Keys: B brush, L line, R rectangle (filled; SHIFT = outline), F flood fill, I eyedropper
   (or ALT + click), [ ] previous / next tile, a tile's own `key` selects it (a tile key wins over a tool key of the same letter;
   SHIFT + the tool letter always picks the tool), CTRL+Z undo, CTRL+Y or CTRL+SHIFT+Z redo, CTRL+S save, CTRL+O load (revert),
   arrows pan, HOME fits the grid, G grid lines, V 2D / 3D view (with world_cell and camera), P play / pause the game, F2 or
   ESC closes. Undo is a bounded ring of cell edits (a fill is one step).
   0.10.8: M the select tool (drag a rectangle); CTRL+C / CTRL+X copy / cut it (cells, and with a level its objects),
   CTRL+V pastes at the pointer (R turns the clipboard 90 degrees, F mirrors it, SHIFT+F top-bottom; click places; right
   or ESC gives up), DEL clears the selection (or deletes the selected object); O shows the layer above, then below,
   then none, faintly in 2D; T test-plays from the cell under the pointer (desc.playtest); TAB switches the panel's
   tabs. With desc.level: the Objects tab (an object kind's key selects it; left places one or picks and drags the one
   there; right removes it; its fields are edited in the panel: - / + steps, a click on a number or text types it,
   Enter keeps it) and the Layer tab (the layer's name and layer_fields). Every edit is one undo step, cells and
   objects together. A letter the editor uses (G P V O T, tools) goes to a tile with that key first; SHIFT + it then.
   0.10.3 the editor's own 3D view (with `tile_mesh`): the grid as the game builds it (walls raised, doors, lifts and kit),
   seen from an orbit camera of the editor's own, over the whole editing area; paint in it as in 2D (the pointer picks
   the floor cell). V cycles 2D -> own 3D -> the game's view (when `camera` is given too). In the 3D view: middle drag
   (or SPACE + right drag) orbits, SHIFT + middle drag (or SPACE + left drag) pans, wheel zooms, arrows pan, HOME fits.
   It is drawn with the game's lights, sky and post (the lights the game added in draw() light it too).
   0.10.3 layers (`layers`, `layer_count`): several grids of the same size and type (a ship's decks, a building's
   floors), PAGE UP / PAGE DOWN switch; undo goes back across layers. `changed` and `save` see arc_editor_layer().
   Agent commands (headless level editing; these change the grid directly and, like `set`, are not part of recordings):
   editor [on|off] | editor paint X Y CH | editor fill X0 Y0 X1 Y1 CH | editor flood X Y CH | editor undo | editor redo |
   editor save | editor load | editor dump (the grid as `ARC editor row` text lines) | editor tile CH | editor tool NAME |
   editor play|pause | editor info | editor layer N | editor view 2d|3d|game | editor orbit YAW PITCH DIST (degrees,
   cells). CH is a character ('#'), or a number with '=' in front ("=12") for int grids.
   0.10.8: editor object add X Y KIND [name=value ...] | object set N NAME [VALUE] | object move N X Y | object del N |
   object select N | object list | setting KEY [VALUE] | rename NAME | select X0 Y0 X1 Y1 | select none | copy | cut |
   paste X Y | clear | rotate | flip h|v | onion above|below|off | playtest X Y | tab tiles|objects|layer | kind KIND.
   dump's editor object adds tab, onion (the layer shown, -1 none), pasting, selection, clipboard (its size), and with a
   level: file, layer_name, object_kind, object_selected, settings, objects ({i, kind, x, y, fields}).
   --editor [FILE] starts in the editor (and F2 works on any build); FILE is read into desc.level when the game gives
   one (arc_editor_launch_file() says which). */
enum { ARC_EDITOR_CHAR = 0, ARC_EDITOR_U8 = 0, ARC_EDITOR_I32 = 1 };   /* cell types: one byte (chars) or int32 */
typedef struct {
    int id;                 /* the value stored in the grid: '#' in a char grid */
    const char *name;       /* "Wall" */
    uint32_t rgb;           /* the cell's colour in the 2D view and the palette */
    arc_key key;            /* shortcut that selects it (0 = none) */
    arc_texture icon;       /* optional picture drawn in the cell ({0} = the colour, and the id's character when it fits) */
    float sx, sy, sw, sh;   /* the icon's part in texels (sw or sh 0 = the whole texture) */
    int layer;              /* optional, shown in the palette: 0 floor, 1 object (the game decides what it means) */
} arc_editor_tile;
/* 0.10.3 one mesh of a cell in the editor's own 3D view. model is in cell units around the cell's floor centre: a unit
   cube scaled (1, 2, 1) and moved up 1 is a wall two cells high filling the cell. */
typedef struct { arc_mesh mesh; arc_m4 model; uint32_t tint; } arc_editor_part;
#define ARC_EDITOR_PARTS 8
/* 0.10.8 a field of an object kind (or of a layer's settings), edited in the editor's panel and kept in the arc_level as
   text. FACING: 0 = up the grid (-y), turning clockwise: 0..3 (N E S W), or 0..7 (N NE E ... NW) with max 7. */
enum { ARC_FIELD_INT, ARC_FIELD_NUM, ARC_FIELD_TEXT, ARC_FIELD_FACING, ARC_FIELD_CHOICE, ARC_FIELD_BOOL, ARC_FIELD_COLOR /* 0.10.90: "ffd090" */ };
typedef struct {
    const char *name;        /* the field's name in the file ("class") */
    int type;                /* ARC_FIELD_* */
    float min, max, step;    /* INT / NUM: the range (min == max: none) and the - / + step (0 = 1); FACING: max 7 = eight directions */
    const char *def;         /* a new object's value ("4", "rifle"); NULL = min, the first choice, "0", or none for TEXT */
    const char *choices;     /* CHOICE: "rifle|laser|melee" */
    bool optional;           /* not written until set (shown as "-"; right-click the value clears it) */
} arc_editor_field;
/* 0.10.8 a kind of object the editor places (a droid spawn, a camera, a lift link) */
typedef struct {
    const char *kind;        /* stored in the file ("droid") */
    const char *name;        /* shown ("Droid"; NULL = kind) */
    uint32_t rgb;            /* its marker's colour */
    arc_key key;             /* selects it in the Objects tab (0 = none) */
    arc_texture icon; float sx, sy, sw, sh;   /* optional picture (as arc_editor_tile.icon) */
    const arc_editor_field *fields; int field_count;   /* (kept by pointer: keep them static) */
} arc_editor_object;
enum { ARC_EDITOR_VIEW_2D, ARC_EDITOR_VIEW_GAME, ARC_EDITOR_VIEW_3D };
typedef struct {
    const char *name;                  /* shown in the status line ("Deck 3") */
    int width, height;                 /* cells */
    void *cells;                       /* the game's grid; edited in place */
    int cell_type;                     /* ARC_EDITOR_CHAR (one byte a cell) or ARC_EDITOR_I32 */
    int stride;                        /* bytes from one row to the next (0 = width * cell size; 33 for char rows[16][33]) */
    const arc_editor_tile *tiles;      /* the palette (copied by begin: up to 256 entries) */
    int tile_count;
    int erase_tile;                    /* index in tiles painted by the right button (0 = tiles[0]) */
    float cell_px;                     /* cell size in pixels in the 2D view at the start (0 = fit the grid to the screen) */
    int undo_cells;                    /* cell edits the undo ring holds (0 = 4096 or twice the grid, the larger) */
    void *user;                        /* passed to the callbacks */
    void (*changed)(int x, int y, int old_id, int new_id, void *user);   /* after each cell edit (also undo, redo) */
    bool (*save)(void *user);          /* write the grid in the game's own format; true = saved */
    bool (*load)(void *user);          /* read it back into `cells` (revert); the editor then calls changed for each cell
                                          that differs and clears the undo history */
    bool (*validate)(char *msg, size_t n, void *user);   /* false + msg = a problem shown in the status line ("deck has no lift") */
    bool any_build;                    /* F2 works without dev keys (a game shipping its editor) */
    bool start_playing;                /* opening it does not pause the game */
    /* optional 3D overlay over the game's own view: cell (x, y) covers origin + [x, x+1] * world_cell along +X and
       [y, y+1] * world_cell along +Z, at origin.y. camera: the camera the game draws with, asked during the tick (so the
       cell under the pointer comes from the tick's own data and replays exactly). */
    arc_v3 origin; float world_cell;
    void (*camera)(arc_camera *out, void *user);
    /* 0.10.3 the editor's own 3D view: the meshes of cell (x, y) holding id (up to `max`, ARC_EDITOR_PARTS); returns how
       many. The game decides walls, doors (turned by their neighbours), lifts and kit. world_cell 0 = 1 here. */
    int (*tile_mesh)(int x, int y, int id, arc_editor_part *out, int max, void *user);
    /* 0.10.3 layers: grids of the same size and type (cells may be NULL; then layers[0] is edited first) */
    void *const *layers; const char *const *layer_names; int layer_count;
    /* 0.10.8 a level file (arc_level): the editor edits its layers (all the same size; width, height, cells, stride and
       layers above are then taken from it), their objects and settings. Save writes it to level_path (then calls save,
       if given); load reads it back. */
    arc_level *level; const char *level_path;
    const arc_editor_object *objects; int object_count;   /* the Objects tab (needs level) */
    const arc_editor_field *layer_fields; int layer_field_count;   /* the Layer tab: each layer's settings (needs level) */
    /* the editor's own 3D view: object `index` of `layer`'s meshes, in cell units around its cell's floor centre */
    int (*object_mesh)(int layer, int index, arc_editor_part *out, int max, void *user);
    void (*objects_changed)(int layer, void *user);   /* after objects were added, moved, edited or removed (also undo) */
    /* test-play (T, or `editor playtest X Y`): the editor closes and the game starts on that layer at that cell; F2
       comes back to the editor where it was, edits and all. With level, a copy is saved to level_path + ".playtest" first. */
    void (*playtest)(int layer, int x, int y, void *user);
} arc_editor_desc;
ARC_API void arc_editor_begin(const arc_editor_desc *d);   /* (again to switch grids: the undo history is cleared) */
ARC_API void arc_editor_end(void);                        /* closes and forgets the grid */
ARC_API void arc_editor_open(bool on);
ARC_API bool arc_editor_is_open(void);
ARC_API void arc_editor_set_playing(bool on);             /* the game's tick() runs while the editor is open */
ARC_API bool arc_editor_playing(void);
ARC_API int  arc_editor_get(int x, int y);                /* -1 outside the grid */
/* edits, each one undo step (false / 0 when nothing changed or out of the grid); also what the agent commands do */
ARC_API bool arc_editor_paint(int x, int y, int id);
ARC_API int  arc_editor_fill(int x0, int y0, int x1, int y1, int id);   /* a filled rectangle (corners in any order) */
ARC_API int  arc_editor_flood(int x, int y, int id);      /* the 4-connected area of the same id */
ARC_API int  arc_editor_line(int x0, int y0, int x1, int y1, int id);
ARC_API bool arc_editor_undo(void);
ARC_API bool arc_editor_redo(void);
ARC_API int  arc_editor_undo_steps(void);                 /* steps that can be undone now */
ARC_API bool arc_editor_save(void);                       /* calls desc.save; clears the "changed" mark */
ARC_API bool arc_editor_load(void);
ARC_API bool arc_editor_dirty(void);                      /* edited since the last save or load */
ARC_API const char *arc_editor_message(void);             /* the last validate message ("" = fine) */
ARC_API bool arc_editor_hover(int *x, int *y);            /* the cell under the pointer last tick */
ARC_API int  arc_editor_layer(void);                      /* 0.10.3 the layer being edited (0 without layers) */
ARC_API void arc_editor_set_layer(int layer);
ARC_API void arc_editor_set_view(int view);               /* 0.10.3 ARC_EDITOR_VIEW_*; one the desc can't show is ignored */
ARC_API int  arc_editor_view(void);
/* 0.10.8 objects, settings, copy and paste, onion skin, test-play: each edit one undo step, on the current layer */
ARC_API arc_level *arc_editor_level(void);
ARC_API int  arc_editor_object_add(int x, int y, const char *kind);   /* its index (fields get their defaults), -1 */
ARC_API bool arc_editor_object_set(int index, const char *key, const char *value);   /* value NULL removes the field */
ARC_API bool arc_editor_object_move(int index, int x, int y);
ARC_API bool arc_editor_object_delete(int index);
ARC_API int  arc_editor_object_selected(void);            /* -1 = none */
ARC_API bool arc_editor_set_setting(const char *key, const char *value);   /* the current layer's (NULL removes) */
ARC_API bool arc_editor_set_layer_name(const char *name);
ARC_API bool arc_editor_select(int x0, int y0, int x1, int y1);   /* a rectangle (corners in any order); x0 < 0 = none */
ARC_API bool arc_editor_copy(bool cut);                   /* the selection's cells and objects to the clipboard */
ARC_API bool arc_editor_paste(int x, int y);              /* the clipboard's top-left at x, y */
ARC_API bool arc_editor_clear_selection(void);            /* erase tile + no objects in the selection */
ARC_API void arc_editor_rotate_clipboard(void);           /* 90 degrees clockwise (FACING fields turn with it) */
ARC_API void arc_editor_flip_clipboard(bool vertical);    /* left-right (or top-bottom) */
ARC_API void arc_editor_onion(int which);                 /* the layer above (-1: layer - 1), below (+1) or none (0), faint in 2D */
ARC_API bool arc_editor_playtest(int x, int y);           /* calls desc.playtest (false without it) */
ARC_API const char *arc_editor_launch_file(void);         /* --editor FILE's file ("" without) */

/* ======================================================================== */
/* Scenes: things placed by hand, and the editor that places them (0.10.89)  */
/* ======================================================================== */

/* A scene is a list of things: models, plants, lights, simple shapes, herds of animals, and your game's own kinds (a spawn, a door, a pick-up). It lives in a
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
   Indices run 0 .. count - 1 and move down when one is removed; an item's id stays. */
typedef struct arc_scene arc_scene;
typedef struct {
    int id;                    /* unlike its index the same for as long as the scene is open (not in the file) */
    char kind[24], name[32];   /* name "" = none */
    arc_v3 pos, turn, size;    /* metres; degrees: x pitch, y yaw, z roll; a factor */
    uint32_t tint;             /* multiplies a model's colours; 0xFFFFFF = as they are */
} arc_scene_item;
ARC_API arc_scene  *arc_scene_new(void);
ARC_API arc_scene  *arc_scene_load(const char *path);     /* NULL on failure: arc_scene_error() has file:line and why */
ARC_API arc_scene  *arc_scene_parse(const char *text, size_t len, const char *name);
ARC_API const char *arc_scene_error(void);
ARC_API bool        arc_scene_save(arc_scene *s, const char *path);   /* NULL = where it came from */
ARC_API bool        arc_scene_reload(arc_scene *s);       /* its file again, in place; one with mistakes changes nothing */
ARC_API bool        arc_scene_reloaded(arc_scene *s);     /* true once after a reload (--hot: whenever the file changes): build what you build from it again */
ARC_API char       *arc_scene_text(const arc_scene *s, size_t *len);   /* the file's text (free() it) */
ARC_API const char *arc_scene_path(const arc_scene *s);
ARC_API void        arc_scene_free(arc_scene *s);         /* with the models it loaded */
ARC_API int         arc_scene_count(const arc_scene *s);
ARC_API const arc_scene_item *arc_scene_at(const arc_scene *s, int i);   /* NULL out of range */
ARC_API int         arc_scene_next(const arc_scene *s, const char *kind, int from);   /* the first of that kind at `from` or after, -1 */
ARC_API int         arc_scene_find(const arc_scene *s, const char *name);             /* by name, -1 */
ARC_API int         arc_scene_add(arc_scene *s, const char *kind, arc_v3 pos);        /* its index; -1: not a word */
ARC_API bool        arc_scene_set_item(arc_scene *s, int i, const arc_scene_item *it);   /* name, pos, turn, size, tint (rounded as the file holds them: millimetres) */
ARC_API void        arc_scene_remove(arc_scene *s, int i);
ARC_API const char *arc_scene_field(const arc_scene *s, int i, const char *key, const char *def);
ARC_API float       arc_scene_field_num(const arc_scene *s, int i, const char *key, float def);
ARC_API void        arc_scene_set_field(arc_scene *s, int i, const char *key, const char *value);   /* NULL removes it */
ARC_API int         arc_scene_field_count(const arc_scene *s, int i);
ARC_API const char *arc_scene_field_key(const arc_scene *s, int i, int k);
ARC_API const char *arc_scene_get(const arc_scene *s, const char *key, const char *def);     /* the scene's own settings */
ARC_API float       arc_scene_get_num(const arc_scene *s, const char *key, float def);
ARC_API void        arc_scene_set(arc_scene *s, const char *key, const char *value);
ARC_API arc_m4      arc_scene_matrix(const arc_scene *s, int i);     /* where its mesh stands */
ARC_API arc_mesh    arc_scene_mesh(const arc_scene *s, int i);       /* {0}: it has none */
ARC_API bool        arc_scene_bounds(const arc_scene *s, int i, arc_v3 *lo, arc_v3 *hi);   /* the box round it in the world */
ARC_API int         arc_scene_ray(const arc_scene *s, arc_v3 o, arc_v3 d, float max_t, arc_hit *h);   /* the first thing with a mesh that a ray meets, -1. Straight down: a floor to stand on */
ARC_API void        arc_scene_draw(const arc_scene *s);              /* models, plants, shapes, lights */
ARC_API int         arc_scene_solids(const arc_scene *s, arc_physics w);   /* static bodies: boxes as boxes, models by their triangles, trees by their trunk; how many */
ARC_API int         arc_scene_herds(const arc_scene *s, arc_fauna_group *out, int max);   /* the same as groups, to do it yourself */

/* The editor. F2 stops the game and lets you fly through it (right mouse + WASD QE, wheel). Pick a thing on the left (or find it by name) and
   click where it goes, or drag its picture there; click one, in the view or in the list on the right, to move, turn or size it (W E R). Its values are on the
   right: drag a number sideways, or click and type (2*3+0.5 works). The bar along the bottom says what the keys do now. CTRL+Z, CTRL+S; F2 plays on.
   0.10.92: drag over the ground selects what is in the box; click again for what is behind; ALT+drag looks round it, ALT + an arrow pulls out a copy; L its own axes,
   G snapping, T lean with the slope; ESC or the right button stops a drag; plants have a brush ([ ] its size, SHIFT wipes). The game's draw() runs all the while with the editor's
   camera, so it must draw the scene with arc_scene_draw; its HUD is hidden. Agents: `scene add model 3 ground 5 file=... turn=90`, `scene save`, `scene` for the list.
   Left out of web-lean builds. Not for arc_app.immediate or online games. Edits are not in replays: record those with the finished scene. */
typedef struct {
    const char *kind;                      /* "spawn" */
    uint32_t rgb;                          /* its mark in the editor */
    const char *model;                     /* or this model, drawn only while editing; NULL = a mark with its name */
    const arc_editor_field *fields; int field_count;
} arc_scene_kind;
typedef struct {                           /* 0.10.93: a thing of the running game, not of the scene: the player, a ball that got stuck. In the editor's list and in the view it can be found
                                              and moved like the others, at once and in the game itself; it is never saved, copied or deleted */
    const char *name;                      /* "ball" */
    float radius;                          /* half its size; it is put down with its middle this far above the ground */
    arc_v3 (*where)(void *user);           /* its middle now */
    void (*put)(arc_v3 middle, void *user);   /* put it there, at rest */
} arc_scene_live;
typedef struct {
    arc_scene *scene;
    const char *path;                      /* where Save writes; NULL = the scene's own file */
    const char *models;                    /* the folder whose .arcm files are offered, with those below it; NULL = "assets" */
    arc_terrain terrain;                   /* what things are put on, besides each other: this land, or ground(), or flat at 0 */
    float (*ground)(float x, float z, void *user);
    const arc_scene_kind *kinds; int kind_count;             /* the game's own kinds (at most 64; copied) */
    const arc_editor_field *settings; int setting_count;     /* the scene's settings, shown when nothing is selected (at most 32) */
    void (*changed)(void *user);           /* after each change, also undo and a reload: rebuild physics, move the sun */
    void *user;
    bool any_build;                        /* F2 works without dev keys (a game that ships its editor) */
    const arc_scene_live *live; int live_count;              /* 0.10.93: what the game moves itself (at most 16; copied) */
} arc_scene_edit_desc;
ARC_API void arc_scene_edit(const arc_scene_edit_desc *d);   /* --editor opens it at the start. With an arc_editor in the same game: SHIFT+F2 */
ARC_API void arc_scene_edit_open(bool on);
ARC_API bool arc_scene_editing(void);                        /* open now */
ARC_API bool arc_scene_edit_save(void);
ARC_API void arc_scene_edit_end(void);

/* ---- Replay timeline (scrubber) ----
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
   Display only: nothing here changes what a tick computes. */
ARC_API void   arc_timeline_show(bool on);
ARC_API bool   arc_timeline_shown(void);
ARC_API bool   arc_timeline_seek(uint64_t tick);          /* false (and an "ARC error" line) if it can't get there */
ARC_API void   arc_timeline_set_paused(bool paused);
ARC_API bool   arc_timeline_paused(void);
ARC_API void   arc_timeline_set_speed(float x);           /* clamped to 0.25..8 */
ARC_API uint64_t arc_timeline_length(void);               /* the replay's length, or the newest tick of a live game */
ARC_API int    arc_timeline_mark_count(void);
ARC_API bool   arc_timeline_mark(int i, uint64_t *tick, const char **name, bool *bookmark);

/* ======================================================================== */
/* Multiplayer (0.8): deterministic maths, turn-based LAN sessions          */
/* ======================================================================== */

/* ---- Deterministic maths ----
   The C library's sinf, expf, powf... differ in the last bit between compilers and platforms (MSVC, glibc, MinGW,
   Emscripten), so two machines running the same rules drift apart. These are computed by ARC itself and give the same
   bits everywhere (built with -ffp-contract=off, as build.sh does; never -ffast-math), within 1 ulp of the exact result.
   In a multiplayer game use them (and plain + - * / and arc_sqrtf, which IEEE makes exact) for everything that changes
   game state; drawing can keep using anything. ARC's own helpers (arc_m4_rotate_*, quaternions, arc_v3_len...) still use
   the C library so old games draw exactly as before: don't feed their results into game state of a multiplayer game. */
ARC_API float arc_sinf(float x);
ARC_API float arc_cosf(float x);
ARC_API float arc_tanf(float x);
ARC_API float arc_asinf(float x);
ARC_API float arc_acosf(float x);
ARC_API float arc_atanf(float x);
ARC_API float arc_atan2f(float y, float x);
ARC_API float arc_sqrtf(float x);
ARC_API float arc_hypotf(float x, float y);
ARC_API float arc_expf(float x);
ARC_API float arc_exp2f(float x);
ARC_API float arc_logf(float x);
ARC_API float arc_log2f(float x);
ARC_API float arc_log10f(float x);
ARC_API float arc_powf(float x, float y);
ARC_API float arc_floorf(float x);
ARC_API float arc_ceilf(float x);
ARC_API float arc_roundf(float x);      /* halfway cases away from zero */
ARC_API float arc_truncf(float x);
ARC_API float arc_fmodf(float x, float y);
ARC_API float arc_fabsf(float x);

/* ---- Sessions: turn-based multiplayer over a LAN, hosted by a player's own game ----
   The game's rules already run on text commands (its command() callback, as agents type them). In multiplayer a command
   is the network message:
     - The game calls arc_net_command("move 3 5 7") instead of changing its state. The host gives every command the next
       sequence number and sends it to everyone, the sender included; every machine (the host too) applies them strictly
       in sequence order through the game's own command() callback.
     - Where: at the start of a tick, after input is read and before tick() (and before the tile editor): every command
       that has arrived is applied then, in order. A game without arc_app.net_event stops the batch after each sequenced
       event (start, join, leave, turn...), so tick() sees that event (arc_net_event) before any later command.
       A command takes effect one tick after arc_net_command at the soonest; different machines apply it on different
       ticks, so the rules must not depend on when: change game state ONLY in command() (and in the sequenced events),
       never in tick(). tick() may animate, but whatever it changes is not game state (keep it out of net_state).
     - Inside command(), arc_net_command_from() is the player who sent it (-1 for commands typed by an agent or the
       console, which are applied at once on this machine only) and arc_rand_*() draws from the match's own generator
       (seeded from the host's seed), so random rules (hit rolls) agree everywhere whatever tick() drew.
     - Offline (no session) arc_net_command applies locally the same way (next tick, through command()), so
       single-player code needs no branches. Offline the local player is 0, the only player, and it is always its turn.
   Turns alternate: player 0 (the host) first, then by player index, skipping players who are not connected. Commands from
   a player whose turn it isn't are refused by the host (an ARC_NET_EV_REFUSED event for the sender), except those sent
   with ARC_NET_FREE (chat, ready, lobby settings). Before the match starts only free commands are accepted. If the
   player whose turn it is drops out, the turn waits for them (they can rejoin and carry on); the host may end it for them
   with arc_net_turn_end(). Join, leave, rejoin, ready, name, start and turn changes are part of the same sequence, so
   every machine sees them at the same point.
   Joining needs the same game name, game version string and ARC version as the host (else both sides get a clear
   "version mismatch" message). A player who drops out and comes back (same name, or the same running game) gets the
   commands they missed and catches up at once (arc_net_catching_up() is true meanwhile: skip sounds and effects).
   Desyncs: after every applied command each machine hashes its state (arc_app.net_state, else save_state, else the dump's
   "game" object, plus ARC's own session state) and sends the hash to the host. On a mismatch every machine prints
   "ARC error desync seq=N tick=T", gets ARC_NET_EV_DESYNC, and writes a report folder (net_desync/seqN_pP/, or
   --net-report DIR): info.json (hashes), dump.json, log.txt (the command log), state.bin (the hashed bytes) - all taken
   at the same sequence number on every machine, so an agent can diff them.
   Transport: TCP (port ARC_NET_PORT, or desc.port), LAN discovery over UDP (port ARC_NET_PORT + 1), polled once a frame on
   the main thread. Windows loads ws2_32.dll at run time (no extra libraries to link). The web build has no LAN sessions
   (browsers cannot accept connections): without a relay arc_net_host / arc_net_join fail with status
   ARC_NET_UNAVAILABLE; offline arc_net_command still works. With a relay set they go online (0.8.5, "Online" below).
   Agent commands: net host [PORT] | net join ADDR | net find | net games | net leave | net status | net players | net name NAME |
   net ready [0|1] | net start | net cmd TEXT | net free TEXT | net end_turn | net log [FILE] | net resume FILE |
   net sync | net wait started|turn|turn_number N|connected|players N|seq N|desync|status NAME [SECONDS] (scripts pause until
   then; `players N` = exactly N connected; `turn` = my turn with nothing of mine in flight) | net wait time SECONDS (0.8.5:
   real seconds, the network running).
   `dump` gains a "net" object. --net-sim lag=MS,jitter=MS,loss=P,drop_at=TICK,rejoin_at=TICK,timeout=MS,seed=N
   simulates a bad network on this machine's sends (deterministic for a seed). See docs/MULTIPLAYER.md. */
#define ARC_NET_PORT 47800
/* 0.10.31: 16 (was 8) for turn-based sessions, LAN and relay; since 0.10.50 for real-time rollback too.
   Builds before 0.10.31 and after cannot play together (network protocol 2: refused with "a different ARC"). */
#define ARC_NET_MAX_PLAYERS 16
enum { ARC_NET_OFFLINE, ARC_NET_HOSTING, ARC_NET_JOINING, ARC_NET_CONNECTED, ARC_NET_LOST, ARC_NET_REFUSED, ARC_NET_UNAVAILABLE };
enum { ARC_NET_FREE = 1 };   /* arc_net_command_ex flags: allowed whoever's turn it is, and before the match starts */
typedef struct {
    int port;                 /* TCP port (0 = ARC_NET_PORT) */
    const char *name;         /* the session's name in LAN lists (NULL = "<player name>'s game") */
    const char *game;         /* game id; joining another game is refused (NULL = arc_app.title) */
    const char *version;      /* the game's version; a client with another one is refused (NULL = "") */
    int max_players;          /* 2..16. 0 = 16 (0.10.31, was 8), or 4 with ARC_NET_ROLLBACK (which allows 16 since 0.10.50) */
    uint64_t seed;            /* the match seed (0 = picked when arc_net_start is called) */
    void *user;               /* yours (arc_net_desc_get()->user) */
    /* 0.8.1 real-time rollback (see "Real-time rollback matches" below); zero = turn-based as in 0.8.0 */
    int mode;                 /* ARC_NET_TURNS (0) or ARC_NET_ROLLBACK (the host's mode decides the match) */
    int input_delay;          /* rollback: ticks between a press and its effect on THIS machine (0 = 2; ARC_NET_NO_DELAY = 0) */
    int max_rollback;         /* rollback: how many ticks this machine may run ahead of the inputs it has (0 = 8; 1..15) */
    /* 0.8.5 online play and simultaneous turns (see "Online: the relay" below); zero = LAN only, alternating turns */
    const char *relay;        /* the relay: "wss://relay.example.com ws://relay.example.com:47880" (several, space-separated:
                                 each build takes the first it can speak: web wss:// (or ws:// on an http page), desktop
                                 ws:// or tcp://). NULL = LAN only, as before. --net-relay URL overrides it */
    int turns;                /* ARC_NET_TURNS_ALTERNATE (0) or ARC_NET_TURNS_SIMULTANEOUS (the host's setting decides) */
} arc_net_desc;
ARC_API void arc_net_setup(const arc_net_desc *d);  /* describe this game once (in init): game, version, port, players; used by
                                                       arc_net_host(NULL), arc_net_join, the lobby and the `net` agent commands */
ARC_API bool arc_net_host(const arc_net_desc *d);   /* start hosting (d NULL = the setup): this machine is player 0 and relays everything */
ARC_API bool arc_net_join(const char *address);     /* "192.168.1.20", "pc-name:47800", "localhost"; while ARC_NET_LOST
                                                       (or with the same address again) it rejoins and catches up */
ARC_API void arc_net_leave(void);                   /* leave (or stop hosting); back to offline */
ARC_API int  arc_net_status(void);                  /* ARC_NET_OFFLINE / HOSTING / JOINING / CONNECTED / LOST / REFUSED / UNAVAILABLE */
ARC_API const char *arc_net_status_name(int status);   /* "offline", "hosting"... */
ARC_API const char *arc_net_message(void);          /* why the last refusal or loss happened ("" if none) */
ARC_API const arc_net_desc *arc_net_desc_get(void); /* the host's settings (client: the name, game and version it joined) */
ARC_API bool arc_net_is_host(void);
typedef struct {
    int index;                /* player index 0..7 (0 = the host) */
    char name[32];
    bool connected;           /* as of the last applied command (the turn order's view) */
    bool ready;
    bool in_match;            /* was in the session when the match started */
    bool local;               /* this machine */
    int ping_ms;              /* round trip to the host (the host's own: 0); -1 = not known yet */
} arc_net_player;
ARC_API int  arc_net_players(arc_net_player *out, int max);   /* players who ever joined, by index; returns the count */
ARC_API int  arc_net_local_player(void);            /* this machine's player index (0 offline, -1 before a join is accepted) */
ARC_API void arc_net_set_name(const char *name);    /* before or during a session (sequenced: everyone sees it change) */
ARC_API const char *arc_net_name(void);
ARC_API void arc_net_set_ready(bool ready);         /* lobby ready flag (sequenced) */
ARC_API bool arc_net_start(void);                   /* host: start the match (everyone starts at the same sequence point) */
ARC_API bool arc_net_started(void);                 /* the start has been applied here */
ARC_API uint64_t arc_net_seed(void);                /* the match seed (0 before the start) */
ARC_API bool arc_net_command(const char *text);     /* send a game command (see above); false = refused here at once */
ARC_API bool arc_net_command_ex(const char *text, int flags);
ARC_API int  arc_net_command_from(void);            /* inside command(): the sending player, -1 when not a net command */
ARC_API bool arc_net_applying(void);                /* inside command(): a net command is being applied */
ARC_API bool arc_net_catching_up(void);             /* applying a backlog (a rejoin) or re-simulating (seek): no effects */
ARC_API int  arc_net_turn_owner(void);              /* whose turn it is (-1 before the start; 0 offline) */
ARC_API int  arc_net_turn(void);                    /* the turn number, 1 at the start (offline: 1 + turns ended) */
ARC_API bool arc_net_my_turn(void);                 /* started (or offline) and it is the local player's turn */
ARC_API bool arc_net_turn_end(void);                /* end the local player's turn (sequenced like a command) */
ARC_API uint32_t arc_net_seq(void);                 /* the sequence number of the last command applied here */
/* Events (also given to arc_app.net_event): poll until false, e.g. in tick(). The queue holds the last 64. */
enum { ARC_NET_EV_NONE, ARC_NET_EV_START, ARC_NET_EV_JOINED, ARC_NET_EV_LEFT, ARC_NET_EV_REJOINED, ARC_NET_EV_TURN,
       ARC_NET_EV_READY, ARC_NET_EV_NAME, ARC_NET_EV_CONNECTED, ARC_NET_EV_DESYNC, ARC_NET_EV_HOST_LOST, ARC_NET_EV_REFUSED,
       ARC_NET_EV_VERSION,
       /* 0.8.1 rollback matches (not sequenced; seq = the match tick): WAITING: the match is held up waiting for `player`'s
          input (after half a second); RESUMED: it runs again; DROPPED: `player` left the match: from match tick seq its input
          is all zeros (arc_net_input_dropped) on every machine still playing */
       ARC_NET_EV_WAITING, ARC_NET_EV_RESUMED, ARC_NET_EV_DROPPED,
       /* 0.8.5: ROOM (not sequenced): the relay has put this machine in a room; text = its code (arc_net_room()).
          TURN_DONE (sequenced, simultaneous turns): `player` has ended this turn; text = "waiting for 1 3" (who is still
          to end it: arc_net_turn_waiting()), or "everyone has ended the turn" just before the TURN event */
       ARC_NET_EV_ROOM, ARC_NET_EV_TURN_DONE,
       /* 0.10.32 (see "Private messages and secret dealing"): PRIVATE (not sequenced): a whisper to this machine from
          `player`; seq = the sequence number it was sent after; text = its start (all of it: arc_net_private_text()).
          DEALT (not sequenced): this machine's card from the last deal (text). DEAL (sequenced): a deal's commitments are
          in (arc_net_deal_commit). REVEALED (sequenced): `player` showed their card: text = the card, valid = it is the
          card they were dealt */
       ARC_NET_EV_PRIVATE, ARC_NET_EV_DEALT, ARC_NET_EV_DEAL, ARC_NET_EV_REVEALED,
       /* 0.10.98 (not sequenced): someone wants `player`'s place back and this machine decides (arc_net_ask); text = the name */
       ARC_NET_EV_ASKS,
       /* 0.10.33 FELLOWS (not sequenced): after a deal_ex, the other players dealt my card: text = "CARD P Q ..."
          (just "CARD" when I am its only holder); arc_net_fellows() */
       ARC_NET_EV_FELLOWS };
struct arc_net_ev {
    int type;                 /* ARC_NET_EV_* */
    int player;               /* who joined, left, has the turn now, was refused...; -1 if none */
    uint32_t seq;             /* sequenced events: their sequence number; DESYNC: the first mismatching one */
    bool sequenced;           /* part of the command sequence (the same on every machine) */
    char text[160];           /* the player's name, the refusal or loss message, the refused command... */
    bool valid;               /* 0.10.32 REVEALED: the card matches the commitment */
};
ARC_API bool arc_net_event(arc_net_ev *ev);
/* LAN games: arc_net_find() broadcasts a question and hosts answer over about a second (call it again to refresh). */
typedef struct {
    char name[48], game[48], version[32], arc_version[16];
    char address[64];         /* "192.168.1.20:47800": pass it to arc_net_join */
    int players, max_players; bool started;
} arc_net_game;
ARC_API void arc_net_find(void);
ARC_API bool arc_net_finding(void);
ARC_API int  arc_net_games(arc_net_game *out, int max);   /* answers so far (all games: compare .game yourself) */
/* The command log: every sequenced command of the session, in order (text lines; also `net log`). A host can resume a
   match from a saved log: arc_net_host, then arc_net_resume(path): it re-applies the log, and the players rejoin by name
   and receive it. */
ARC_API bool arc_net_log_save(const char *path);
ARC_API bool arc_net_resume(const char *path);
ARC_API int  arc_net_log_count(void);
ARC_API const char *arc_net_log_line(int i);       /* "seq from kind flags text", into the frame arena (NULL past the end) */
/* A ready-made lobby drawn with the UI kit (call it from tick() while the game shows its lobby): name, host, LAN games,
   join by address, the player list with ready flags, start (host) and leave. Mouse, keyboard and gamepad (the UI kit's
   focus keys). desc = how to host (NULL = defaults). Returns ARC_NET_LOBBY_STARTED once the match has started here, or
   ARC_NET_LOBBY_BACK when the player backs out (Back / ESC while offline); otherwise ARC_NET_LOBBY_OPEN. */
enum { ARC_NET_LOBBY_OPEN, ARC_NET_LOBBY_STARTED, ARC_NET_LOBBY_BACK };
ARC_API int  arc_net_lobby(const arc_net_desc *desc);
/* 0.10.98 Coming back to an online match. ARC keeps a key with the saves of each machine, so a game that crashed or was closed takes its
   place again by itself: the same room code and name, on the same machine. Someone without the key (another machine, saves deleted) needs a
   yes from the host, or while the host is away from the first player there: ARC shows a small window with the question. To ask in your game's
   own way call arc_net_ask every tick (then ARC's window stays away): it returns the player whose place is wanted, or -1, and arc_net_answer
   says yes or no. Nobody answering for a minute is a no. The one who waits sees arc_net_message().
   Scripts: net wait asked | net answer yes|no. */
ARC_API int  arc_net_ask(void);
ARC_API void arc_net_answer(int player, bool yes);
/* simulate a bad network (also --net-sim): "lag=80,jitter=40,loss=0.05,drop_at=600,rejoin_at=900,timeout=10000,seed=3";
   NULL or "" turns it off (it applies to LAN links and to WebSocket / TCP links to a relay alike) */
ARC_API void arc_net_sim(const char *spec);

/* ---- Online: the relay (0.8.5) ----
   Between machines that are not on one LAN, and from the web build, a session goes through arc_relay (tools/arc_relay,
   docs/RELAY.md): a small server with no game code that does what a LAN host does (numbers commands and sends them to
   everyone, refuses commands out of turn, sequences joins / leaves / rejoins / turn ends, compares the state hashes, keeps
   each room's log for rejoins) for rooms named by a short code ("K7QF": 4-6 letters and digits from an alphabet with no
   0/O or 1/I/L). Everything above works the same (commands, turns, events, hashes, desync reports, rejoin, net_sim,
   the `net` agent commands); what differs:
     - arc_net_host_online() asks the relay for a new room: this machine becomes its player 0, the room's host (status
       ARC_NET_JOINING, then ARC_NET_HOSTING and arc_net_is_host(); it starts the match and may end an absent player's
       turn). ARC_NET_EV_ROOM gives the code (also arc_net_room()); show it so the others can type it.
     - arc_net_join_online("K7QF") joins it (JOINING, then CONNECTED and ARC_NET_EV_ROOM). "ws://host:port/K7QF" also
       names the relay. A wrong code is refused (ARC_NET_REFUSED, "no room ... on the relay"); so are another game, game
       version or ARC version (as on a LAN), a full room, and a started match (except its players rejoining by name).
     - The room lives on the relay, not on a player's machine: a player who drops (the host too) reconnects by itself for
       30 s, or rejoins with the code and the key ARC keeps (0.10.98: arc_net_ask); the match goes on meanwhile (an absent player's turn waits, as on a LAN).
       If the relay restarts, the first players back give it the room's log and play carries on (docs/RELAY.md).
     - Transports: the web build uses the browser's WebSocket (wss:// from an https page such as itch.io); desktop builds
       speak ws:// (plain: no TLS on desktop) or tcp:// (ARC's own protocol) to the relay's plain port. The relay
       speaks both on one port; a TLS proxy (Caddy, nginx) in front gives the web its wss://.
     - 0.10.4 rollback (real-time) matches play online too. Desktop builds use UDP: after the room's start, every
       player's datagrams go to the relay's UDP port (the same number as its TCP port) and on to the others, or straight
       to them once hole punching works (it is tried at once and keeps being checked; a path that goes quiet for 1.5 s
       falls back to the relay). The lowest player in the match is the hub, doing the LAN host's part (passing inputs on,
       deciding drops). The same arc_net calls as on a LAN; `dump` shows net.rollback.online (hub, each peer's path).
       --net-relay-only (or `net direct off`) keeps every datagram on the relay.
     - 0.10.43 the web build plays them too: a browser has no UDP, so its datagrams go over the WebSocket it has for the
       room and the relay bridges the two (web and desktop players mix in one room; either may host). The same calls and
       the same results; a lost packet costs a short wait there, so a poor connection feels worse than over UDP. A relay
       from before 0.10.43 cannot do it: arc_net_status() is then ARC_NET_REFUSED, with the reason in
       arc_net_message(). --net-no-udp makes a desktop build do as a browser does (tests); `dump` says "websocket".
     - On the web, arc_net_host / arc_net_join go online by themselves when a relay is set (arc_net_join takes the code),
       and only without a relay do they fail with ARC_NET_UNAVAILABLE (browsers cannot accept connections).
   Agent commands: net host_online | net join_online CODE | net room (prints "ARC net room CODE relay=URL player=N", also
   printed when the relay gives the room); --net-relay URL sets the relay (tests run a local arc_relay). */
ARC_API bool arc_net_host_online(void);               /* ask the relay for a room (the setup's desc); false = no relay / refused */
ARC_API bool arc_net_join_online(const char *code);   /* "K7QF", "k7qf", "K7-QF" or "ws://relay:47880/K7QF" */
ARC_API const char *arc_net_room(void);               /* the room code ("" when not in a relay room) */
ARC_API bool arc_net_relay_available(void);           /* a relay this build can speak is set (the lobby shows the online buttons) */

/* ---- Simultaneous turns (0.8.5) ----
   arc_net_desc.turns = ARC_NET_TURNS_SIMULTANEOUS (the host's setting; LAN host and relay alike): from the start every
   player in the match may send commands during a turn (in any order: the host numbers them as they arrive, and every
   machine applies them in that one order), and the turn ends when every connected player of the match has called
   arc_net_turn_end() (once each: commands or another end of turn after it are refused until the next turn). Each end
   of turn is sequenced (ARC_NET_EV_TURN_DONE, with who is still to finish); after the last one comes ARC_NET_EV_TURN
   (player ARC_NET_EVERYONE), so "next minute" runs in the TURN event, at the same point on every machine. A player who is
   not connected does not hold the turn up: if a drop leaves only players who have ended it, the turn ends right after
   that player's LEFT event; one who rejoins before the turn ends must end it too. arc_net_turn_owner() is
   ARC_NET_EVERYONE, arc_net_my_turn() is "I have not ended this turn yet". The game still checks in command() that the
   sender may order that unit (arc_net_command_from()). */
enum { ARC_NET_TURNS_ALTERNATE = 0, ARC_NET_TURNS_SIMULTANEOUS = 1 };
#define ARC_NET_EVERYONE (-2)                         /* arc_net_turn_owner() and the TURN event's player, simultaneous turns */
ARC_API unsigned arc_net_turn_waiting(void);          /* bit i = player i still to end this turn (alternating: the owner's bit) */

/* ---- Private messages and secret dealing (0.10.32) ----
   For games where players must not see each other's hands or roles (Traitors: social deduction). Everything else in a
   session is a sequenced command that every machine applies, so every machine knows it; these go outside the sequence,
   only to the players they are for, and never touch the game state or the desync hashes.
     - arc_net_whisper(mask, text) sends text (up to 1024 bytes) only to the players in mask (bit p = player p; the sender
       only if its own bit is set). The host or relay forwards it to them alone. They get ARC_NET_EV_PRIVATE: player = the
       sender, seq = the sequence number it was sent after (which phase it belongs to), text = its first 159 bytes;
       arc_net_private_text() = all of it, for the private event arc_net_event returned last (or the net_event callback is
       handling). The host / relay keeps each player's private messages, so a player who leaves and rejoins gets theirs
       again (and a rejoining game that has seen them skips them). Not in the command log, logs or replays.
     - arc_net_deal(cards, n) (the host, after the start; n >= players in the match): the RELAY shuffles the cards with its
       own randomness and gives each player in the match one, privately (ARC_NET_EV_DEALT, text = my card;
       arc_net_my_card()). It also puts one sequenced entry in the stream with a commitment per player (SHA-1 of a secret
       salt and the card): ARC_NET_EV_DEAL, then arc_net_deal_commit(p) on every machine. A new deal replaces the last.
     - arc_net_reveal() shows my card to everyone, sequenced: every machine checks it against my commitment and gets
       ARC_NET_EV_REVEALED (player, text = card, valid); arc_net_revealed(p, &valid) after. Lying gives valid = false
       everywhere. Once a deal.
     - Determinism: keep only your own card and the public commitments / reveals in the game's state; rules that depend on
       a hidden role run once it is revealed. (The commitments and reveals are part of the hashed session view.)
     - What it protects against: players inspecting their own game (dump, memory, the command log). Not whoever runs the
       relay: it deals and forwards. On a LAN, the host machine deals and forwards, so it could see everything.
     - arc_net_private_supported(): the host / relay understands this (a relay or host older than 0.10.32 does not:
       whisper and deal return false). Agent commands: net whisper MASK TEXT | net deal CARD... | net reveal |
       net wait private [N] (at least N private messages, a card counting); `dump` "net" gains "deal" (public) and
       "private" (this machine's card and whispers). */
ARC_API bool arc_net_private_supported(void);
ARC_API bool arc_net_whisper(uint32_t to_mask, const char *text);
ARC_API const char *arc_net_private_text(void);
ARC_API bool arc_net_deal(const char *const *cards, int n);
ARC_API const char *arc_net_my_card(void);             /* "" before a deal */
ARC_API const char *arc_net_deal_commit(int p);        /* 40 hex digits, NULL = not dealt */
ARC_API bool arc_net_reveal(void);
ARC_API const char *arc_net_revealed(int p, bool *valid);   /* NULL = not revealed */
/* 0.10.33 Fellow holders and commands sent as a card (Traitors: the traitors know each other and act together, unnamed).
     - arc_net_deal_ex(cards, n, known, nk) deals as arc_net_deal; the holders of each card named in `known` are also told,
       privately, which other players hold the same card (ARC_NET_EV_FELLOWS; arc_net_fellows(): bit p = player p).
       Nobody else learns it. Whisper among yourselves with arc_net_whisper(arc_net_fellows() | my bit, ...).
     - arc_net_command_as_card(card, text) sends a game command signed only by a card I hold in the current deal. The
       host / relay checks that I hold it and sequences it with no sender: inside command(), arc_net_command_from() is
       ARC_NET_FROM_CARD and arc_net_command_card() the card ("traitor"). The command log, --net-verbose, desync reports
       and rejoin backlogs carry no player for it ("card" entries, from -3). It ignores turns (allowed from a player who
       has ended this turn, and it does not end it), and several holders may each send: all are sequenced; the game
       decides. Refused (to me alone: ARC_NET_EV_REFUSED) before a deal or when I do not hold the card - checked on this
       machine first, so nothing is sent then. My own machine does not treat it as mine either (not in flight).
       Against a host / relay older than 0.10.33 both return false. Agent: net deal CARD... known=CARD,CARD |
       net cmd_as_card CARD TEXT. (On a LAN the host machine sees who sent it; a relay's operator could too.) */
#define ARC_NET_FROM_CARD (-3)
ARC_API bool arc_net_deal_ex(const char *const *cards, int n, const char *const *known, int nk);
ARC_API uint32_t arc_net_fellows(void);
ARC_API bool arc_net_command_as_card(const char *card, const char *text);
ARC_API const char *arc_net_command_card(void);       /* inside command(): the card a card command was sent as, else NULL */

/* ---- Real-time rollback matches (0.8.1) ----
   For action games: every machine runs the whole simulation every tick from every player's INPUT (not commands), GGPO
   style. Set the match up with the session above (host, join, ready, start: the lobby, LAN discovery and version check
   are the same) and arc_net_desc.mode = ARC_NET_ROLLBACK (the host's mode decides). From the start the match runs over UDP (web: the room's WebSocket, 0.10.43):
     - Every tick each machine packs its local player's input (arc_app.net_input, or ARC's default: keys, pad buttons and
       sticks) and sends it to the others (each datagram repeats every input not yet acknowledged, so a lost one costs
       nothing). The input is used `input_delay` ticks later (2 by default), which hides that much lag completely.
     - tick() reads every player's input for this tick with arc_net_input(player, &size) (or arc_net_key_down(player, k),
       arc_net_axis... with the default input) and nothing else: no arc_key_*, no arc_mouse in the rules.
     - An input that has not arrived yet is PREDICTED (the player's last known input repeated) and the tick runs at once.
       When the real input arrives and differs, ARC loads the snapshot from before that tick (arc_app.save_state plus
       ARC's own state: arc_rand_*, particles, emitters, decals, UI focus, arc_vars) and runs the ticks again up to now,
       silently, before the next tick (arc_net_resimulating() is true meanwhile). So save_state / load_state are required,
       and must hold EVERYTHING tick() changes that a later tick reads.
     - A machine never runs more than max_rollback ticks (8) past the inputs it has: then it waits (and after half a
       second ARC_NET_EV_WAITING names the player it waits for; ARC_NET_EV_RESUMED when it runs again). Machines keep
       their clocks together: the one that is ahead skips a tick now and then (time sync), so rollbacks stay short.
     - Side effects: sounds started in tick() are played once: a sound a re-simulated tick plays again (the same sound,
       the n-th time in that tick) is not repeated, one that a corrected tick plays for the first time starts late, and
       one whose tick no longer plays it is stopped. Music calls are ignored while re-simulating. Particles, emitters and
       decals are rolled back with the snapshot. arc_event lines are held until their tick is confirmed (every input
       known), so the log holds exactly the confirmed match, identical on every machine. Anything else tick() does
       outside the game state (camera shake, UI toasts, rumble) must be skipped while arc_net_resimulating(), or be
       worked out in draw() from the state.
     - arc_rand_* is reseeded from the match seed at match tick 0; arc_net_match_tick() counts ticks from there (use it,
       not arc_tick_count(), in the rules: machines start at different ARC ticks). The START event arrives at match tick 0,
       before tick(): set the match up there (from arc_net_seed()). Deterministic maths and the other rules above apply.
     - Desyncs: every 10 confirmed ticks each machine hashes its state (arc_app.net_state, else save_state's bytes) and
       the hashes are compared: on a mismatch "ARC error desync tick=T ..." and a report folder (net_desync/tickT_pP/:
       info.json, state.bin at tick T on every machine, dump.json, inputs.txt).
     - A player whose packets stop for 3 s (or whose link closes) is dropped: ARC_NET_EV_DROPPED, and from the tick the
       host decides their input is all zeros everywhere (arc_net_input_dropped). Rejoining a rollback match is not supported.
     - Up to 16 players (0.10.50; 4 before), the host relaying inputs between clients. For more than 4 keep the input to a few
       bytes that change rarely (what doesn't change costs almost nothing to send) and use .input_delay 3 or more; every player waits for
       the slowest one.
       --record records every player's confirmed input, so
       --replay reproduces the match offline exactly (with seek and the timeline). Offline (no match) arc_net_input(0)
       is this machine's input with no delay, so single-player code needs no branches.
   Agent commands: net mode rollback|turns | net delay N | net rollback N | net input HEX|off | net input P HEX (synctest) |
   net stop_at T | net stats | net synctest N [PLAYERS] | net wait tick N|confirmed N|waiting|resumed|dropped.
   --net-sim also takes dup=P (duplicate datagrams) and freeze_at=TICK,freeze_ms=MS (this machine hangs), stall_at=TICK,stall_ms=MS (0.10.43: its
   link to the host or relay hangs, the machine doesn't); lag, jitter (which
   reorders datagrams) and loss apply to every datagram. --net-synctest N checks a game offline: every tick it rolls back N
   ticks and compares the state hashes (an "ARC error synctest" + report folder when save_state misses something).
   See docs/MULTIPLAYER.md ("Real-time games"). */
enum { ARC_NET_TURNS = 0, ARC_NET_ROLLBACK = 1 };
#define ARC_NET_NO_DELAY (-1)
#define ARC_NET_INPUT_MAX 64            /* bytes of one player's input for one tick */
#define ARC_NET_MAX_ROLLBACK 15
#define ARC_NET_ROLLBACK_PLAYERS 16     /* (4 before 0.10.50) */
/* arc_app.net_input (optional): pack this machine's input for one tick into buf (at most cap = ARC_NET_INPUT_MAX bytes)
   and return its size. Called once per new tick, before tick(), never while re-simulating; read arc_key_*, arc_mouse,
   arc_pad_axis there. Keep it small and quantised (bits, bytes): it is sent every tick. */
ARC_API bool arc_net_rollback(void);                /* a rollback match is running here (live, replayed or synctest) */
ARC_API int64_t arc_net_match_tick(void);           /* the match tick being simulated (0 at the start); -1 outside a match */
/* inside tick(): a player's input for this tick (confirmed, or predicted until it arrives); size gets its byte count.
   Bytes past size read as zeros (up to ARC_NET_INPUT_MAX). NULL for a player not in the match. Offline: player 0 is this
   machine's input for this tick. */
ARC_API const void *arc_net_input(int player, int *size);
ARC_API bool arc_net_input_predicted(int player);   /* that input is a guess so far (presentation only: never in rules) */
ARC_API bool arc_net_input_dropped(int player);     /* the player has left the match as of this tick (input all zeros) */
/* ARC's default input (games without arc_app.net_input): every key and pad button, and the pad's axes */
ARC_API bool  arc_net_key_down(int player, arc_key k);
ARC_API bool  arc_net_key_pressed(int player, arc_key k);   /* down this tick, not the tick before */
ARC_API float arc_net_axis(int player, arc_axis a);          /* -1..1 (0..1 triggers), in 1/127 steps */
ARC_API bool  arc_net_resimulating(void);           /* re-running ticks after a correction: no side effects outside the state */
/* Live voice between the players of an online room (0.10.87), in the lobby and in a match, up to 16 players on Windows, Linux and the web mixed. Beside
   the session, never in it: no command, input, state or hash has anything of it, and a room where nobody opens a microphone sends nothing. The relay
   (0.10.87 or later) copies a packet to the players in the mask and to nobody else; it is sealed by the talker for the others (X25519,
   ChaCha20-Poly1305), so the relay and the lines carry what they can't read. The match goes first: voice waits behind it and is dropped rather than late.
     open the microphone from a key or click once the player wants it; then each tick
         arc_net_voice_talk(arc_key_down(ARC_KEY_V) ? who_hears_me : 0);        (bits: 1 << player; from outside the rules, not while resimulating)
     hearing others needs no microphone and no call. It plays on ARC_BUS_VOICE (arc_set_bus_volume, arc_bus_duck).
   Uses arc_mic_* itself: don't read the microphone at the same time. On desktop there is no echo removal: headphones, or push to talk.
   Tests: --voice-mic tone:440, `net voice open`, `net voice MASK`, and net.voice in a dump. */
typedef enum { ARC_VOICE_OFF = 0, ARC_VOICE_ASKING, ARC_VOICE_READY, ARC_VOICE_DENIED, ARC_VOICE_NO_MIC, ARC_VOICE_UNSUPPORTED } arc_voice_state;   /* UNSUPPORTED: also an older relay, or a session on the LAN */
ARC_API bool  arc_net_voice_open(void);              /* this machine's microphone; false: see arc_net_voice_state */
ARC_API void  arc_net_voice_close(void);             /* lets go of the device */
ARC_API arc_voice_state arc_net_voice_state(void);
ARC_API float arc_net_voice_level(void);             /* 0..1, for a meter in the options (arc_mic_set_gain for a quiet microphone) */
ARC_API void  arc_net_voice_talk(uint32_t to_mask);  /* each tick: who hears me now; 0 = nobody. Not called for half a second: nobody */
ARC_API bool  arc_net_voice_talking(void);           /* this machine's voice is going out now */
ARC_API bool  arc_net_voice_heard(int player);       /* theirs is playing here now: for a "talking" mark */
ARC_API void  arc_net_voice_set(int player, float volume, float pan);   /* defaults 1, 0 in every new room: volume 0..4, pan -1..1; any time, glides */
ARC_API void  arc_net_voice_mute(int player, bool mute);                /* on this machine only, until the room is left */
ARC_API bool  arc_net_voice_muted(int player);
ARC_API void  arc_net_set_input_delay(int ticks);   /* 0..10, this machine, at any time (also `net delay N`) */
ARC_API int   arc_net_input_delay(void);
ARC_API int   arc_net_waiting_for(void);            /* the player the match waits for (-1 = running) */
typedef struct {
    bool active;              /* a live (or synctest) rollback match runs here */
    int64_t tick;             /* the next match tick to simulate */
    int64_t confirmed;        /* every input before this tick is known: the state up to here is final */
    int input_delay, max_rollback, players, local;
    int rollbacks;            /* corrections (loads of a snapshot) */
    int max_depth;            /* most ticks re-simulated by one correction */
    float avg_depth;
    int64_t resim_ticks;      /* ticks re-simulated in all */
    int64_t predicted;        /* remote inputs used before they arrived (player-ticks) */
    int64_t mispredicted;     /* ...that turned out different */
    int skipped;              /* ticks skipped by time sync */
    int64_t stalled_ms;       /* time spent waiting for inputs */
    int ping_ms;              /* round trip (to the host; the host: the slowest client); -1 unknown */
    float frame_advantage;    /* ticks ahead of the other side(s) (negative: behind) */
    int sounds_played, sounds_deduped, sounds_late, sounds_cancelled;   /* started / repeats skipped / started late / stopped */
    int64_t packets_sent, packets_received;
    int64_t last_hash_tick; uint64_t last_hash;   /* the latest confirmed state hash */
    int64_t desync_tick;      /* -1 = none */
} arc_net_rb_stats;
ARC_API arc_net_rb_stats arc_net_stats(void);

#ifdef __cplusplus
}
#endif
#endif /* ARC_H */

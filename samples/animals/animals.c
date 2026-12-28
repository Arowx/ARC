/* ARC sample (0.10.83): animals. 1 meadow, 2 woodland, 3 pinewood, 4 an island, 5 dry country, 6 every kind in a row; N the next seed. WASD, the mouse (click first, ESC lets go)
   and Shift; F walk or fly; they run from you when you walk. Left mouse button (once the mouse is held): a shot, which they hear. T the time of day.
   Commands: `land 1..6 SEED`, `at X Y Z`, `look YAW PITCH`, `hour H`, `see KIND DISTANCE HEIGHT` (stand near one), `scare RADIUS` (from where you are), `shoot KIND`, `pose MOVE POSE`, `plain 1` (ARC's own simple bodies instead of the models in
   assets/animals: made with Ludo, no skeletons, brought in by tools/animal_import.py). */
#include "../../include/arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIZE 400.0f
static arc_terrain ter; static arc_flora flora; static arc_river rivers; static arc_fauna animals; static arc_water sea; static arc_mesh row[ARC_ANIMAL_COUNT][3];
static int kind = 1, shots, hits; static uint32_t seed = 1; static bool walk = true, grab, water; static float yaw, pitch, move_ = 0.5f, pose, clock_; static arc_v3 pos, was;
static arc_day day = { .hour = 10, .clouds = 0.35f, .fog = 0.0009f, .ambient = 1.25f };
static const char *const NAME[] = { "deer", "sheep", "cow", "horse", "wolf", "rabbit", "gull", "crow", "duck", "fish" };
static float ground(float x, float z) { return kind == 6 ? 0 : arc_terrain_height(ter, x, z); }
static void make(void) {
    static const arc_land_kind LAND[5] = { ARC_LAND_HILLS, ARC_LAND_BASIN, ARC_LAND_VALLEY, ARC_LAND_ISLAND, ARC_LAND_HILLS };
    static const arc_flora_kind GROWS[5] = { ARC_FLORA_MEADOW, ARC_FLORA_WOODLAND, ARC_FLORA_PINEWOOD, ARC_FLORA_TROPICAL, ARC_FLORA_DRY };
    arc_fauna_destroy(animals); arc_flora_destroy(flora); arc_river_destroy(rivers); arc_terrain_destroy(ter); animals.id = flora.id = rivers.id = ter.id = 0; shots = hits = 0; water = false;
    if (kind == 6) { pos = was = arc_v3_make(1, 1.7f, -7.5f); yaw = 0; pitch = -0.13f; return; }
    ter = arc_land_create(&(arc_land_desc){ .kind = LAND[kind - 1], .seed = seed, .size = SIZE, .look = kind == 5 ? ARC_LOOK_DESERT : ARC_LOOK_AUTO }); water = kind > 1 && kind < 5;
    if (kind != 5) rivers = arc_river_create(ter, &(arc_river_desc){ .streams = 4 });
    flora = arc_flora_create(ter, &(arc_flora_desc){ .kind = GROWS[kind - 1], .seed = seed, .water = water });
    animals = arc_fauna_create(&(arc_fauna_desc){ .terrain = ter, .flora = flora, .rivers = rivers, .water = water, .seed = seed, .suits = GROWS[kind - 1] });
    sea = arc_water_default(); sea.x0 = sea.z0 = kind == 4 ? -3000.0f : -SIZE / 2; sea.x1 = sea.z1 = -sea.x0; sea.deep = 2.7f; sea.clarity = 0.9f; sea.wave_scale = 0.7f; sea.swell_length = 9; sea.swell = 0.06f;
    arc_animal a; pos = was = arc_v3_make(0, 0, 0); if (arc_fauna_animal(animals, 0, &a)) { pos = arc_v3_make(a.pos.x, 0, a.pos.z - 26); yaw = 0; } pos.y = ground(pos.x, pos.z) + 1.7f; was = pos; pitch = -0.05f;
}
static bool plain;
static void models(void) {   /* started in the sample's folder, in ARC's, or in ARC's build folder (its tests) */
    static const char *const AT[3] = { "assets/animals", "samples/animals/assets/animals", "../samples/animals/assets/animals" }; for (int i = 0; i < 3; i++) if (arc_animal_models(AT[i])) return;
}
static void init(void) { arc_set_linear_light(true); arc_set_shadow_softness(1.2f); models(); for (int k = 0; k < ARC_ANIMAL_COUNT; k++) for (int l = 0; l < 3; l++) row[k][l] = arc_animal_make((arc_animal_kind)k, (uint32_t)l); make(); }
static void shoot(arc_v3 from, arc_v3 d) { float t; int i = arc_fauna_ray(animals, from, d, 200, &t); shots++; if (i >= 0) { hits++; arc_fauna_remove(animals, i); } arc_fauna_scare(animals, from, 60); }
static void tick(void) {
    float dt = arc_dt(); was = pos; clock_ += dt; for (int i = 0; i < 6; i++) if (arc_key_pressed((arc_key)(ARC_KEY_1 + i))) { kind = i + 1; make(); }
    if (arc_key_pressed(ARC_KEY_N)) { seed++; make(); }
    if (arc_key_pressed(ARC_KEY_F)) walk = !walk;
    if (arc_key_down(ARC_KEY_T)) day.hour = fmodf(day.hour + 3 * dt, 24);
    if (arc_key_pressed(ARC_MOUSE_LEFT)) { if (grab) shoot(pos, arc_v3_make(sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch))); grab = true; }
    if (arc_key_pressed(ARC_KEY_ESCAPE)) grab = false;
    arc_mouse_capture(grab); if (arc_mouse_captured()) { arc_v2 m = arc_mouse_delta(); yaw -= m.x * 0.0025f; pitch = arc_clampf(pitch - m.y * 0.0025f, -1.5f, 1.5f); }
    float go = (arc_key_down(ARC_KEY_W) ? 1.0f : 0) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0), sd = (arc_key_down(ARC_KEY_D) ? 1.0f : 0) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0), v = (walk ? 4.0f : 14.0f) * (arc_key_down(ARC_KEY_SHIFT) ? 2.5f : 1.0f) * dt, c = walk ? 1.0f : cosf(pitch);
    pos.x += (sinf(yaw) * go * c - cosf(yaw) * sd) * v; pos.z += (cosf(yaw) * go * c + sinf(yaw) * sd) * v; if (!walk) pos.y += sinf(pitch) * go * v;
    float g = ground(pos.x, pos.z); if (water) g = arc_maxf(g, -0.7f);
    pos.y = walk ? g + 1.7f : arc_maxf(pos.y, g + 0.9f);
    if (go != 0 || sd != 0) arc_fauna_scare(animals, pos, 0);   /* standing still, you are not noticed */
    arc_fauna_tick(animals, water ? &sea : NULL);
}
static void draw(float alpha) {
    arc_v2 m = arc_mouse_pending(); float yw = yaw - m.x * 0.0025f, pt = arc_clampf(pitch - m.y * 0.0025f, -1.5f, 1.5f);
    arc_v3 eye = arc_v3_lerp(was, pos, alpha), f = arc_v3_make(sinf(yw) * cosf(pt), sinf(pt), cosf(yw) * cosf(pt)); arc_camera cam = { eye, arc_v3_add(eye, f), { 0, 1, 0 }, 1.0f, 0, 0.1f, 1500 }; arc_set_camera(&cam);
    arc_set_shadow_cascades(3, 110); arc_set_shadows(pos, 60, 2048); arc_set_day(&day);
    arc_set_post(&(arc_post){ .bloom = 0.3f, .bloom_threshold = 1.0f, .tonemap = true, .exposure = 1.3f, .fxaa = true, .ssao = 0.6f, .ssao_ambient = true });
    char t[160];
    if (kind == 6) {
        static arc_mesh floor_; if (!floor_.id) floor_ = arc_mesh_cube(0x6E8A48); arc_draw_mesh(floor_, arc_m4_trs_y(arc_v3_make(0, -0.5f, 0), 0, arc_v3_make(200, 1, 200)), 0xFFFFFF);
        static const float X[10] = { -5.2f, -2.9f, -0.2f, 2.9f, 5.4f, -3.6f, -1.6f, 0.2f, 1.8f, 3.4f }, Z[10] = { 1, 1, 1, 1, 1, -3, -3, -3, -3, -3 };
        for (int k = 0; k < 10; k++) for (int l = 0; l < 3; l++) { float up = k == 6 ? 1.2f : k == 9 ? 0.4f : 0; arc_m4 at = arc_m4_trs_y(arc_v3_make(X[k] + (k > 4 ? (float)l * 0.5f : 0), up, Z[k] + (float)l * (k > 4 ? 0.3f : 3.2f)), 2.1f, arc_v3_make(1, 1, 1)); uint32_t how = arc_animal_pose(clock_ * (k > 5 ? 2.5f : 1) + (float)l * 0.3f, move_, k > 5 && k < 9 ? (k == 6 ? 0 : 1 - pose) : pose); if (plain) arc_draw_mesh(row[k][l], at, how); else arc_draw_animal((arc_animal_kind)k, l, at, how); }
        snprintf(t, sizeof t, "every kind, three coats each");
    } else {
        arc_push_plants(arc_v3_make(pos.x, pos.y - 1.7f, pos.z), 1.1f); arc_terrain_draw(ter, 0xFFFFFF); arc_flora_draw(flora); arc_river_draw(rivers); arc_fauna_draw(animals, alpha); if (water) arc_draw_water(&sea);
        snprintf(t, sizeof t, "%d animals   %d shots, %d hit", arc_fauna_count(animals), shots, hits);
    }
    arc_draw_text(12, 10, 2, 0xFFFFFF, t);
}
static int nearest(int k) { int best = -1; float d = 1e30f; arc_animal a; for (int i = 0; i < arc_fauna_count(animals); i++) if (arc_fauna_animal(animals, i, &a) && (int)a.kind == k && arc_v3_dist(a.pos, pos) < d) { d = arc_v3_dist(a.pos, pos); best = i; } return best; }
static int named(const char *s) { for (int k = 0; k < 10; k++) if (!strcmp(s, NAME[k])) return k; return atoi(s); }
static bool command(const char *name, int argc, const char **argv) {
    float a = argc > 0 ? (float)atof(argv[0]) : 0, b = argc > 1 ? (float)atof(argv[1]) : 0, c = argc > 2 ? (float)atof(argv[2]) : 0; arc_animal q;
    if (!strcmp(name, "land")) { kind = arc_clampi((int)a, 1, 6); if (argc > 1) seed = (uint32_t)b; make(); return true; }
    if (!strcmp(name, "at")) { was = pos = arc_v3_make(a, b, c); walk = false; return true; }
    if (!strcmp(name, "look")) { yaw = a; pitch = b; return true; }
    if (!strcmp(name, "hour")) { day.hour = a; return true; }
    if (!strcmp(name, "pose")) { move_ = a; pose = b; return true; }
    if (!strcmp(name, "plain")) { plain = a > 0; if (plain) for (int k = 0; k < ARC_ANIMAL_COUNT; k++) for (int l = 0; l < 3; l++) arc_animal_model((arc_animal_kind)k, l, (arc_mesh){ 0 }, (arc_mesh){ 0 }); else models(); make(); return true; }
    if (!strcmp(name, "scare")) { arc_fauna_scare(animals, pos, a); return true; }
    if (!strcmp(name, "see") && argc) { int i = nearest(named(argv[0])); if (i >= 0 && arc_fauna_animal(animals, i, &q)) { float d = argc > 1 ? b : 6; walk = false; pos = arc_v3_make(q.pos.x + d * 0.5f, 0, q.pos.z - d * 0.87f); pos.y = arc_maxf(q.pos.y + (argc > 2 ? c : 1.2f), ground(pos.x, pos.z) + 0.5f); was = pos; arc_v3 e = arc_v3_sub(arc_v3_make(q.pos.x, q.pos.y + q.height * 0.6f, q.pos.z), pos); yaw = atan2f(e.x, e.z); pitch = atan2f(e.y, sqrtf(e.x * e.x + e.z * e.z)); } return true; }
    if (!strcmp(name, "shoot") && argc) { int i = nearest(named(argv[0])); if (i >= 0 && arc_fauna_animal(animals, i, &q)) { arc_v3 from = arc_v3_make(q.pos.x, q.pos.y + 6, q.pos.z - 4); shoot(from, arc_v3_sub(arc_v3_make(q.pos.x, q.pos.y + (q.kind < ARC_ANIMAL_GULL ? q.height * 0.65f : 0.08f), q.pos.z), from)); } return true; }
    return false;
}
static void dump(arc_json *j) {
    int n = arc_fauna_count(animals), alive = 0, scared = 0, flying = 0, wet = 0, buried = 0; float fast = 0; arc_animal a;
    for (int i = 0; i < n; i++) if (arc_fauna_animal(animals, i, &a)) { alive++; scared += a.scared; flying += a.flying; fast = arc_maxf(fast, arc_v3_len(a.vel)); float g = ground(a.pos.x, a.pos.z); buried += a.pos.y < g - 0.05f; wet += a.kind <= ARC_ANIMAL_RABBIT && water && g < 0; }
    int own = 0; for (int i = 0; i < n; i++) if (arc_fauna_animal(animals, i, &a)) own += arc_mesh_triangles(a.mesh) < 1700;
    arc_json_num_k(j, "simple", own); arc_json_num_k(j, "land", kind); arc_json_num_k(j, "animals", n); arc_json_num_k(j, "alive", alive); arc_json_num_k(j, "scared", scared); arc_json_num_k(j, "flying", flying); arc_json_num_k(j, "fastest", fast); arc_json_num_k(j, "wet", wet); arc_json_num_k(j, "buried", buried); arc_json_num_k(j, "hits", hits);
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC animals", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .command = command, .dump = dump, .command_list = "land 1..6 SEED|at X Y Z|look YAW PITCH|hour H|see KIND DISTANCE HEIGHT|scare RADIUS|shoot KIND|pose MOVE POSE|plain 0..1" };
}

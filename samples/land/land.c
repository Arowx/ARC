/* ARC sample (0.10.79): landscapes. 1 to 7: hills, mountains, valley, basin, island, canyon, dunes; N the next seed; L the next look; G plants on and off;
   F fly over it (as it starts) or walk; WASD, the mouse (click first, ESC lets go) and Shift; T the time of day, R rain or snow, C every plant as its flat cut-out. A road runs through
   the valley. Commands: `land 1..7 SEED LOOK SAMPLES`, `at X Y Z`, `look YAW PITCH`, `hour H`, `plants 0|1`, `weather 0..9`. */
#include "../../include/arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static arc_terrain ter; static arc_flora flora; static int kind = 3, look, samples = 257; static uint32_t seed = 1; static bool plants = true, walk, grab, lake; static float ms;
static arc_v3 pos, was; static float yaw, pitch; static arc_day day = { .hour = 9.5f, .clouds = 0.4f, .fog = 0.0012f, .ambient = 1.25f }; static arc_weather sky;
#define SIZE 400.0f
static void make(void) {
    static const arc_flora_kind GROWS[7] = { ARC_FLORA_MEADOW, ARC_FLORA_PINEWOOD, ARC_FLORA_PINEWOOD, ARC_FLORA_WOODLAND, ARC_FLORA_TROPICAL, ARC_FLORA_DRY, ARC_FLORA_DRY };
    arc_flora_destroy(flora); arc_terrain_destroy(ter); flora.id = 0;
    arc_land_desc d = { .kind = (arc_land_kind)(kind - 1), .seed = seed, .size = SIZE, .look = (arc_land_look)look, .samples = samples };
    double t0 = arc_real_time(); ter = arc_land_create(&d); ms = (float)((arc_real_time() - t0) * 1000); lake = kind >= 3 && kind <= 6;
    if (kind == 3) { arc_v3 way[5]; for (int i = 0; i < 5; i++) { float z = -190 + (float)i * 95, best = 0, h = 1e9f; for (float x = -190; x < 190; x += 4) if (arc_terrain_height(ter, x, z) < h) { h = arc_terrain_height(ter, x, z); best = x; } way[i] = arc_v3_make(best + 24, 0, z); } arc_terrain_road(ter, way, 5, 5, 1); }
    if (plants) { bool bare = kind == 7 || look == ARC_LOOK_VOLCANIC; flora = arc_flora_create(ter, &(arc_flora_desc){ .kind = GROWS[kind - 1], .seed = seed, .water = lake, .water_y = 0, .grass = bare ? 0.15f : 0, .trees = bare ? -1.0f : 0, .bushes = bare ? 0.3f : 0 }); }
    sky.terrain = ter; sky.water = lake; sky.water_y = 0; float top = arc_terrain_height(ter, 0, -170); pos = arc_v3_make(0, arc_maxf(top, 0) + (kind == 1 || kind == 7 ? 22.0f : 48.0f), -190); yaw = 0; pitch = -0.2f; was = pos;
}
static void init(void) { arc_set_linear_light(true); arc_set_shadow_softness(1.2f); sky.wind_turn = 20; make(); }
static void tick(void) {
    float dt = arc_dt(); was = pos; for (int i = 0; i < 7; i++) if (arc_key_pressed((arc_key)(ARC_KEY_1 + i))) { kind = i + 1; look = 0; make(); }
    if (arc_key_pressed(ARC_KEY_N)) { seed++; make(); }
    if (arc_key_pressed(ARC_KEY_L)) { look = (look + 1) % ARC_LOOK_COUNT; make(); }
    if (arc_key_pressed(ARC_KEY_G)) { plants = !plants; make(); }
    if (arc_key_pressed(ARC_KEY_F)) walk = !walk;
    if (arc_key_pressed(ARC_MOUSE_LEFT)) grab = true;
    if (arc_key_pressed(ARC_KEY_ESCAPE)) grab = false;
    arc_mouse_capture(grab); if (arc_mouse_captured()) { arc_v2 m = arc_mouse_delta(); yaw -= m.x * 0.0025f; pitch = arc_clampf(pitch - m.y * 0.0025f, -1.5f, 1.5f); }
    static bool flat; if (arc_key_pressed(ARC_KEY_C)) { flat = !flat; arc_set_lod_force(flat ? 3 : -1); }
    if (arc_key_down(ARC_KEY_T)) day.hour = fmodf(day.hour + 3 * dt, 24);
    if (arc_key_pressed(ARC_KEY_R)) arc_weather_change(&sky, sky.to.rain > 0 ? ARC_WEATHER_SNOW : sky.to.snow > 0 ? ARC_WEATHER_CLEAR : ARC_WEATHER_RAIN, 4);
    arc_weather_tick(&sky);
    float go = (arc_key_down(ARC_KEY_W) ? 1.0f : 0) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0), sd = (arc_key_down(ARC_KEY_D) ? 1.0f : 0) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0), v = (walk ? 5.0f : 25.0f) * (arc_key_down(ARC_KEY_SHIFT) ? 3.0f : 1.0f) * dt, c = walk ? 1.0f : cosf(pitch);
    pos.x += (sinf(yaw) * go * c - cosf(yaw) * sd) * v; pos.z += (cosf(yaw) * go * c + sinf(yaw) * sd) * v; if (!walk) pos.y += sinf(pitch) * go * v;
    float g = arc_terrain_height(ter, pos.x, pos.z); if (lake) g = arc_maxf(g, -0.6f);
    pos.y = walk ? g + 1.7f : arc_maxf(pos.y, g + 1.2f);
}
static void draw(float alpha) {
    arc_v2 m = arc_mouse_pending(); float yw = yaw - m.x * 0.0025f, pt = arc_clampf(pitch - m.y * 0.0025f, -1.5f, 1.5f);   /* smooth on any screen: between the last two ticks, the mouse as it is now */
    arc_v3 eye = arc_v3_lerp(was, pos, alpha), f = arc_v3_make(sinf(yw) * cosf(pt), sinf(pt), cosf(yw) * cosf(pt));
    arc_camera cam = { eye, arc_v3_add(eye, f), { 0, 1, 0 }, 1.0f, 0, 0.15f, 900 }; arc_set_camera(&cam);
    arc_set_shadow_cascades(3, walk ? 110.0f : 260.0f); arc_set_shadows(pos, 60, 2048);
    arc_set_post(&(arc_post){ .bloom = 0.3f, .bloom_threshold = 1.0f, .tonemap = true, .exposure = 1.3f, .fxaa = true, .ssao = 0.6f, .ssao_ambient = true });
    if (walk) arc_push_plants(arc_v3_make(pos.x, pos.y - 1.7f, pos.z), 1.1f);
    arc_terrain_draw(ter, 0xFFFFFF); arc_flora_draw(flora);
    if (lake) { arc_water w = arc_water_default(); w.level = 0; w.x0 = w.z0 = kind == 5 ? -900.0f : -SIZE / 2; w.x1 = w.z1 = kind == 5 ? 900.0f : SIZE / 2; arc_draw_water(&w); }
    arc_weather w = sky; w.now.clouds = arc_maxf(day.clouds, sky.now.clouds); w.now.wind = arc_maxf(3, sky.now.wind); arc_weather_draw(&w, &day);
    static const char *const NAME[] = { "", "hills", "mountains", "valley", "basin", "island", "canyon", "dunes" }, *const LOOK[] = { "its own look", "green", "alpine", "tropical", "desert", "snow", "volcanic" };
    char t[160]; snprintf(t, sizeof t, "%s   seed %u   %s   made in %.0f ms   %d plants", NAME[kind], (unsigned)seed, LOOK[look], (double)ms, arc_flora_count(flora)); arc_draw_text(12, 10, 2, 0xFFFFFF, t);
}
static bool command(const char *name, int argc, const char **argv) {
    float a = argc > 0 ? (float)atof(argv[0]) : 0, b = argc > 1 ? (float)atof(argv[1]) : 0, c = argc > 2 ? (float)atof(argv[2]) : 0;
    if (!strcmp(name, "land")) { kind = arc_clampi((int)a, 1, 7); if (argc > 1) seed = (uint32_t)b; look = arc_clampi((int)c, 0, ARC_LOOK_COUNT - 1); if (argc > 3) samples = atoi(argv[3]); make(); return true; }
    if (!strcmp(name, "at")) { was = pos = arc_v3_make(a, b, c); return true; }
    if (!strcmp(name, "look")) { yaw = a; pitch = b; return true; }
    if (!strcmp(name, "hour")) { day.hour = a; return true; }
    if (!strcmp(name, "plants")) { plants = a > 0; make(); return true; }
    if (!strcmp(name, "weather")) { arc_weather_change(&sky, (arc_weather_kind)(a > 0 ? (int)a - 1 : 0), 0); if (b > 0) { sky.wet = sky.now.rain > 0 ? 1.0f : 0.0f; sky.white = sky.now.snow > 0 ? 1.0f : 0.0f; } return true; }
    return false;
}
static void dump(arc_json *j) {
    float lo = 1e9f, hi = -1e9f; for (int z = -40; z <= 40; z++) for (int x = -40; x <= 40; x++) { float h = arc_terrain_height(ter, (float)x * 5, (float)z * 5); lo = arc_minf(lo, h); hi = arc_maxf(hi, h); }
    arc_json_num_k(j, "land", kind); arc_json_num_k(j, "seed", seed); arc_json_num_k(j, "lowest", lo); arc_json_num_k(j, "highest", hi); arc_json_num_k(j, "plants", arc_flora_count(flora)); arc_json_num_k(j, "y", pos.y);
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC land", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .command = command, .dump = dump, .command_list = "land 1..7 SEED LOOK SAMPLES|at X Y Z|look YAW PITCH|hour H|plants 0..1|weather 0..9 [FULL]" };
}

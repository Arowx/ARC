/* ARC sample (0.10.78): plants. A walk through a landscape that ARC grows by itself: 1 meadow, 2 woodland, 3 pinewood, 4 tropical, 5 dry; 6 shows every
   plant in a row. WASD walks (Shift runs), the mouse (click first, ESC lets go) looks, grass bends away from your feet, trees stop you.
   Q / E less / more wind, R rain or snow on and off, T the time of day, C shows every plant as its flat cut-out (as they are far away). Commands: `land 1..6`, `at X Z`, `look YAW PITCH`, `wind SPEED`, `hour H`, `weather 0..9`. */
#include "../../include/arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 193
#define SIZE 260.0f
#define LAKE 0.5f
static float heights[N * N];
static arc_terrain ter; static arc_flora flora; static arc_mesh row[ARC_PLANT_COUNT][3]; static arc_mesh post;
static int land; static float wind = 3; static arc_day day = { .hour = 9.5f, .clouds = 0.35f, .fog = 0.0028f, .ambient = 1.4f }; static arc_weather sky;
static bool grab; static arc_v3 pos = { 0, 0, -30 }, was = { 0, 0, -30 }; static float yaw = 0.3f, pitch = -0.02f; static bool fixed;

static arc_texture ground(int kind, uint32_t a, uint32_t b) {
    static uint8_t px[128 * 128 * 4]; for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float ax = (float)x / 128 * ARC_TAU, ay = (float)y / 128 * ARC_TAU, n = arc_noise_fbm2(cosf(ax) * 2 + sinf(ay) * 3 + 9, sinf(ax) * 2 + cosf(ay) * 3 + 9, 4, 30u + (uint32_t)kind), f = arc_noise_value2((float)x * 0.7f, (float)y * 0.7f, 8);
        uint8_t *p = px + (y * 128 + x) * 4; for (int c = 0; c < 3; c++) { float u = (float)(a >> (16 - 8 * c) & 255), v = (float)(b >> (16 - 8 * c) & 255); p[c] = (uint8_t)arc_clampf((u + (v - u) * arc_clampf(n * 2 - 0.5f, 0, 1)) * (0.82f + 0.3f * f), 0, 255); }
        p[3] = (uint8_t)(n * 255);
    }
    return arc_texture_create_ex(128, 128, px, ARC_TEX_MESH);
}
static void grow(int k) {
    static const uint32_t G[5][2] = { { 0x3C5A22, 0x6E8A3C }, { 0x34481E, 0x5E6E34 }, { 0x3A3C22, 0x5A5A34 }, { 0x3A5A22, 0x6E8638 }, { 0x9A8048, 0xC4AC70 } }; static arc_texture l[3];
    if (ter.id) { arc_flora_destroy(flora); arc_terrain_destroy(ter); for (int i = 0; i < 3; i++) arc_texture_destroy(l[i]); flora.id = 0; ter.id = 0; }
    land = k; if (k == 6) return;
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        float x = ((float)i / (N - 1) - 0.5f) * SIZE, z = ((float)j / (N - 1) - 0.5f) * SIZE, r = sqrtf(x * x + z * z) / (SIZE / 2), h = 2.2f + arc_noise_fbm2(x * 0.016f + 3, z * 0.016f, 4, 3u) * 9 - 4 + arc_clampf(r - 0.55f, 0, 1) * 36 * arc_noise_fbm2(x * 0.011f, z * 0.011f + 3, 3, 9u);
        float lake = arc_clampf(1.4f - sqrtf((x - 34) * (x - 34) * 0.7f + (z - 8) * (z - 8)) / 20, 0, 1); lake = lake * lake * (3 - 2 * lake); h = arc_maxf(h, LAKE + 0.5f); heights[j * N + i] = h + (-2.6f - h) * lake;
    }
    l[0] = ground(0, G[k - 1][0], G[k - 1][1]); l[1] = ground(1, 0x9A8660, 0xC0AC80); l[2] = ground(2, 0x5E5A54, 0x8A867E);
    ter = arc_terrain_create(&(arc_terrain_desc){ .heights = heights, .samples_x = N, .samples_z = N, .size_x = SIZE, .size_z = SIZE, .origin = { -SIZE / 2, 0, -SIZE / 2 }, .layers = { l[0], l[1], l[2] }, .layer_count = 3, .layer_scale = { 0.25f, 0.3f, 0.12f }, .splat_sharpness = 0.6f, .splat_res = 512 });
    arc_splat_rule rules[2] = { { .layer = 1, .height_min = -20, .height_max = LAKE + 0.25f, .blend = 0.4f }, { .layer = 2, .slope_min = 34, .slope_max = 90, .blend = 8 } }; arc_terrain_splat_rules(ter, rules, 2);
    flora = arc_flora_create(ter, &(arc_flora_desc){ .kind = (arc_flora_kind)(k - 1), .seed = 4, .water = true, .water_y = LAKE, .keep_off = { { 0, 3, -30 } }, .keep_off_count = 1 });
    sky.terrain = ter; sky.water = true; sky.water_y = LAKE;
}
static void init(void) {
    for (int k = 0; k < ARC_PLANT_COUNT; k++) for (int s = 0; s < 3; s++) row[k][s] = arc_plant_make(&(arc_plant_desc){ .kind = (arc_plant_kind)k, .seed = (uint32_t)s + 1 });
    post = arc_mesh_cube(0xFFFFFF); grow(2); arc_set_linear_light(true); arc_set_shadow_softness(1.2f); sky.wind_turn = 20;
}
static void tick(void) {
    float dt = arc_dt(); was = pos; for (int i = 0; i < 6; i++) if (arc_key_pressed((arc_key)(ARC_KEY_1 + i))) grow(i + 1);
    if (arc_key_pressed(ARC_MOUSE_LEFT)) grab = true;
    if (arc_key_pressed(ARC_KEY_ESCAPE)) grab = false;
    arc_mouse_capture(grab);
    if (arc_mouse_captured()) { arc_v2 m = arc_mouse_delta(); yaw -= m.x * 0.0025f; pitch = arc_clampf(pitch - m.y * 0.0025f, -1.4f, 1.4f); }
    if (arc_key_down(ARC_KEY_E)) wind = arc_minf(wind + 6 * dt, 20);
    if (arc_key_down(ARC_KEY_Q)) wind = arc_maxf(wind - 6 * dt, 0);
    static bool flat; if (arc_key_pressed(ARC_KEY_C)) { flat = !flat; arc_set_lod_force(flat ? 3 : -1); }
    if (arc_key_down(ARC_KEY_T)) day.hour = fmodf(day.hour + 3 * dt, 24);
    if (arc_key_pressed(ARC_KEY_R)) arc_weather_change(&sky, sky.to.rain > 0 ? ARC_WEATHER_SNOW : sky.to.snow > 0 ? ARC_WEATHER_CLEAR : ARC_WEATHER_RAIN, 4);
    arc_weather_tick(&sky);
    float go = (arc_key_down(ARC_KEY_W) ? 1.0f : 0) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0), sd = (arc_key_down(ARC_KEY_D) ? 1.0f : 0) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0), v = (arc_key_down(ARC_KEY_SHIFT) ? 9.0f : 4.0f) * dt;
    if (go != 0 || sd != 0) fixed = false;
    pos.x = arc_clampf(pos.x + (sinf(yaw) * go - cosf(yaw) * sd) * v, -SIZE * 0.46f, SIZE * 0.46f); pos.z = arc_clampf(pos.z + (cosf(yaw) * go + sinf(yaw) * sd) * v, -SIZE * 0.46f, SIZE * 0.46f);
    for (int i = 0, n = arc_flora_tree_count(flora); i < n; i++) { arc_flora_trunk t = arc_flora_tree(flora, i); float dx = pos.x - t.pos.x, dz = pos.z - t.pos.z, d = sqrtf(dx * dx + dz * dz), r = t.radius + 0.3f; if (d < r && d > 0) { pos.x += dx / d * (r - d); pos.z += dz / d * (r - d); } }
    pos.y = ter.id ? arc_maxf(arc_terrain_height(ter, pos.x, pos.z), LAKE - 0.6f) : 0;
}
static void draw(float alpha) {
    arc_v2 m = arc_mouse_pending(); float yw = yaw - m.x * 0.0025f, pt = arc_clampf(pitch - m.y * 0.0025f, -1.4f, 1.4f);   /* smooth on any screen: between the last two ticks, the mouse as it is now */
    arc_v3 at = arc_v3_lerp(was, pos, alpha), eye = arc_v3_make(at.x, at.y + 1.7f, at.z), f = arc_v3_make(sinf(yw) * cosf(pt), sinf(pt), cosf(yw) * cosf(pt));
    if (land == 6 && !fixed) { eye = arc_v3_make(0, 2.6f, -27.5f); f = arc_v3_make(0, 0.02f, 1); }
    arc_camera cam = { eye, arc_v3_add(eye, f), { 0, 1, 0 }, 1.0f, 0, 0.1f, 500 }; arc_set_camera(&cam);
    arc_set_shadow_cascades(3, 90); arc_set_shadows(eye, 60, 2048);
    arc_set_post(&(arc_post){ .bloom = 0.35f, .bloom_threshold = 1.0f, .tonemap = true, .exposure = 1.3f, .fxaa = true, .ssao = 0.6f, .ssao_ambient = true });
    if (land == 6) {
        arc_draw_mesh(post, arc_m4_trs_y(arc_v3_make(0, -0.5f, 0), 0, arc_v3_make(240, 1, 240)), 0x55703A);
        for (int k = 0; k < ARC_PLANT_COUNT; k++) for (int s = 0; s < 3; s++) { bool big = k >= ARC_PLANT_BROADLEAF; float x = big ? ((float)(k - ARC_PLANT_BROADLEAF) - 2) * 11 + (float)s * 3.4f - 3.4f : ((float)k - 2) * 2.5f + (float)s * 0.8f - 0.8f; arc_draw_mesh(row[k][s], arc_m4_trs_y(arc_v3_make(-x, 0, big ? 2 + (float)s * 3 : -20), (float)s, arc_v3_make(1, 1, 1)), 0xFFFFFF); }
    } else { arc_push_plants(at, 1.1f); arc_terrain_draw(ter, 0xFFFFFF); arc_flora_draw(flora); arc_water w = arc_water_default(); w.level = LAKE; w.x0 = -2; w.z0 = -30; w.x1 = 75; w.z1 = 48; arc_draw_water(&w); }
    arc_weather w = sky; w.now.clouds = arc_maxf(day.clouds, sky.now.clouds); w.now.wind = arc_maxf(wind, sky.now.wind); arc_weather_draw(&w, &day);
    static const char *const NAME[] = { "", "meadow", "woodland", "pinewood", "tropical", "dry", "every plant" }; char t[160]; snprintf(t, sizeof t, "%s   wind %.0f m/s   %d plants", NAME[land], (double)w.now.wind, arc_flora_count(flora)); arc_draw_text(12, 10, 2, 0xFFFFFF, t);
}
static bool command(const char *name, int argc, const char **argv) {
    float a = argc > 0 ? (float)atof(argv[0]) : 0, b = argc > 1 ? (float)atof(argv[1]) : 0;
    if (!strcmp(name, "land")) { grow(arc_clampi((int)a, 1, 6)); return true; }
    if (!strcmp(name, "at")) { pos.x = a; pos.z = b; fixed = true; return true; }
    if (!strcmp(name, "look")) { yaw = a; pitch = b; fixed = true; return true; }
    if (!strcmp(name, "wind")) { wind = a; return true; }
    if (!strcmp(name, "hour")) { day.hour = a; return true; }
    if (!strcmp(name, "weather")) { arc_weather_change(&sky, (arc_weather_kind)(a > 0 ? (int)a - 1 : 0), 0); if (b > 0) { sky.wet = sky.now.rain > 0 ? 1.0f : 0.0f; sky.white = sky.now.snow > 0 ? 1.0f : 0.0f; } return true; }
    return false;
}
static void dump(arc_json *j) { arc_json_num_k(j, "land", land); arc_json_num_k(j, "plants", arc_flora_count(flora)); arc_json_num_k(j, "trees", arc_flora_tree_count(flora)); arc_json_num_k(j, "x", pos.x); arc_json_num_k(j, "z", pos.z); }
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC plants", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .command = command, .dump = dump, .command_list = "land 1..6|at X Z|look YAW PITCH|wind SPEED|hour H|weather 0..9 [FULL]" };
}

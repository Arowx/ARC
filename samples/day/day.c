/* ARC sample (0.10.76, 0.10.77): the sky, the time of day and the weather (arc_set_day, arc_weather). Hills, a lake, a village. A whole day passes in two minutes: sunrise, noon, sunset,
   stars and a moon; the windows and street lamps come on at dusk. Left / Right change the hour, Up / Down the clouds, Space stops the clock, M the moon's
   phase, the mouse (held) turns the camera, WASD walks. 1 to 9: clear, cloudy, overcast, fog, drizzle, rain, storm, snow, blizzard; the change takes ten
   seconds; 0 switches the weather off again. Commands: `hour H`, `clouds C`, `moon P`, `run 0|1`, `look YAW PITCH`, `at X Y Z`, `weather 1..9 SECONDS`,
   `ground WET WHITE`, `strike FAR`. */
#include "../../include/arc.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define N 193
#define LAKE 0.6f
static float heights[N * N];
static arc_terrain ter; static arc_scatter grass, trees, rocks;
static arc_mesh m_box, m_roof, m_tuft, m_tree, m_rock, m_glow;
static arc_day day = { .hour = 7.2f, .clouds = 0.42f, .fog = 0.0035f };
static arc_weather sky; static int kind; static const char *const KIND[] = { "", "clear", "cloudy", "overcast", "fog", "drizzle", "rain", "storm", "snow", "blizzard" };
static bool run = true; static float yaw = 1.45f, pitch = 0.07f; static arc_v3 eye;
static struct { float x, z, w, d, h, turn; uint32_t rgb; } HOUSE[] = {
    { 22, 6, 6, 5, 3.4f, 0.2f, 0xE8DCC4 }, { 30, -3, 5, 7, 3.8f, -0.3f, 0xD8C4A8 }, { 33, 11, 6, 6, 3.2f, 0.5f, 0xE4D0D0 }, { 41, 3, 7, 5, 4.4f, 0.05f, 0xD4DCD8 } };
static const float LAMP[][2] = { { 16, 1 }, { 25, 1.5f }, { 34, 3.5f }, { 27, 13 }, { 39, 10 } };

static uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t o = 0; for (int k = 16; k >= 0; k -= 8) o |= (uint32_t)((float)(a >> k & 255) * (1 - t) + (float)(b >> k & 255) * t + 0.5f) << k;
    return o;
}
static arc_texture layer(int kind) {
    static uint8_t px[128 * 128 * 4]; static const float base[3][3] = { { 0.30f, 0.46f, 0.19f }, { 0.62f, 0.55f, 0.40f }, { 0.44f, 0.43f, 0.41f } };
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float n = arc_noise_fbm2((float)x * 0.09f, (float)y * 0.09f, 4, 20u + (uint32_t)kind), g = 0.7f + 0.55f * (n - 0.5f) + 0.2f * (arc_noise_value2((float)x * 0.6f, (float)y * 0.6f, 40u) - 0.5f);
        uint8_t *p = px + (y * 128 + x) * 4; for (int c = 0; c < 3; c++) p[c] = (uint8_t)arc_clampf(base[kind][c] * g * 1.35f * 255, 0, 255);
        p[3] = (uint8_t)arc_clampf(n * 255, 0, 255);
    }
    return arc_texture_create_ex(128, 128, px, ARC_TEX_MESH);
}
static void init(void) {
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        float x = ((float)i / (N - 1) - 0.5f) * 240, z = ((float)j / (N - 1) - 0.5f) * 240, r = sqrtf(x * x + z * z) / 120;
        float h = arc_noise_fbm2(x * 0.02f + 5, z * 0.02f, 5, 3u) * 16 - 6 + arc_clampf(r - 0.45f, 0, 1) * 46 * arc_noise_fbm2(x * 0.012f, z * 0.012f + 3, 4, 9u);
        float flat = arc_clampf(1.6f - sqrtf((x - 30) * (x - 30) + (z - 4) * (z - 4)) / 18, 0, 1), lake = arc_clampf(1.5f - sqrtf((x + 14) * (x + 14) * 0.6f + (z + 6) * (z + 6)) / 22, 0, 1);
        h += (2.2f - h) * flat; h += (-3.0f - h) * lake * (1 - flat); heights[j * N + i] = h;
    }
    arc_texture l[3] = { layer(0), layer(1), layer(2) };
    ter = arc_terrain_create(&(arc_terrain_desc){ .heights = heights, .samples_x = N, .samples_z = N, .size_x = 240, .size_z = 240, .origin = { -120, 0, -120 },
        .layers = { l[0], l[1], l[2] }, .layer_count = 3, .layer_scale = { 0.3f, 0.3f, 0.12f }, .splat_sharpness = 0.6f, .splat_res = 512 });
    arc_splat_rule rules[2] = { { .layer = 1, .height_min = -20, .height_max = LAKE + 0.5f, .blend = 0.6f }, { .layer = 2, .slope_min = 33, .slope_max = 90, .blend = 8 } }; arc_terrain_splat_rules(ter, rules, 2);
    m_box = arc_mesh_cube(0xFFFFFF); m_glow = arc_mesh_cube(0xFFFFFF); m_tuft = arc_mesh_cone(0x60A040, 4); m_tree = arc_mesh_cone(0x2A5A2C, 9); m_rock = arc_mesh_sphere(0x908C86, 8); m_roof = arc_mesh_cone(0x8A4A38, 4);
    arc_mesh_set_cast_shadow(m_tuft, false); arc_mesh_set_cast_shadow(m_glow, false);
    grass = arc_scatter_create(ter, &(arc_scatter_desc){ .mesh = m_tuft, .density = 1.4f, .layer = 0, .min_weight = 0.7f, .scale_min = 0.2f, .scale_max = 0.4f, .sink = -0.4f, .align = 0.6f, .tint = 0xC8E0A0, .tint2 = 0x90B070, .draw_distance = 60, .seed = 1 });
    trees = arc_scatter_create(ter, &(arc_scatter_desc){ .mesh = m_tree, .density = 0.02f, .layer = 0, .min_weight = 0.7f, .slope_max = 26, .scale_min = 2.5f, .scale_max = 6, .sink = -0.45f, .tint = 0xFFFFFF, .tint2 = 0x90B090, .draw_distance = 220, .seed = 5 });
    rocks = arc_scatter_create(ter, &(arc_scatter_desc){ .mesh = m_rock, .density = 0.03f, .layer = 2, .slope_max = 70, .scale_min = 0.5f, .scale_max = 1.8f, .align = 1, .sink = 0.15f, .draw_distance = 160, .seed = 3 });
    eye = arc_v3_make(-34, 5.5f, 9);
    arc_mesh_set_weather(m_glow, false);
    sky.terrain = ter; sky.water = true; sky.water_y = LAKE; sky.wind_turn = 25;   /* rain stops on the hills and the lake */
    for (int i = 0; i < 4; i++) { float w = HOUSE[i].w * 0.35f, d = HOUSE[i].d * 0.35f; sky.dry[i] = (arc_weather_box){ { HOUSE[i].x - w, -5, HOUSE[i].z - d }, { HOUSE[i].x + w, 2.1f + HOUSE[i].h, HOUSE[i].z + d } }; }
    sky.dry[4] = (arc_weather_box){ { 12, -5, 7 }, { 17, 4.75f, 12 } }; sky.dry_count = 5;   /* the shelter */
    arc_set_linear_light(true); arc_set_shadow_softness(1.5f);
}
static arc_v3 was; static float was_hour;
static void tick(void) {
    was = eye; was_hour = day.hour;
    float dt = arc_dt(); if (run) day.hour += dt * 24 / 120;
    if (arc_key_down(ARC_KEY_RIGHT)) day.hour += 3 * dt;
    if (arc_key_down(ARC_KEY_LEFT)) day.hour -= 3 * dt;
    if (arc_key_down(ARC_KEY_UP)) day.clouds = arc_clampf(day.clouds + 0.4f * dt, 0, 1);
    if (arc_key_down(ARC_KEY_DOWN)) day.clouds = arc_clampf(day.clouds - 0.4f * dt, 0, 1);
    if (arc_key_pressed(ARC_KEY_SPACE)) run = !run;
    if (arc_key_pressed(ARC_KEY_M)) day.moon = day.moon > 0.9f ? 0 : day.moon + 0.25f;
    if (arc_key_down(ARC_MOUSE_LEFT)) { arc_v2 m = arc_mouse_delta(); yaw -= m.x * 0.004f; pitch = arc_clampf(pitch - m.y * 0.004f, -1.2f, 1.4f); }
    float go = (arc_key_down(ARC_KEY_W) ? 1.0f : 0) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0), sd = (arc_key_down(ARC_KEY_D) ? 1.0f : 0) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0);
    if (go != 0 || sd != 0) { eye.x += (sinf(yaw) * go - cosf(yaw) * sd) * 6 * dt; eye.z += (cosf(yaw) * go + sinf(yaw) * sd) * 6 * dt; eye.y = arc_maxf(arc_terrain_height(ter, eye.x, eye.z), LAKE) + 1.7f; }
    for (int i = 0; i < 10; i++) if (arc_key_pressed((arc_key)(ARC_KEY_0 + i))) { if (i) { if (!kind) { sky.now = arc_weather_preset(ARC_WEATHER_CLEAR); sky.now.clouds = day.clouds; } arc_weather_change(&sky, (arc_weather_kind)(i - 1), 10); } else { sky.wet = sky.white = 0; arc_set_wet_snow(0, 0); } kind = i; }
    if (kind) arc_weather_tick(&sky);
    if (day.hour < 0) day.hour += 24;
    if (day.hour >= 24) day.hour -= 24;
}
static void draw(float alpha) {
    arc_v3 now_eye = eye, eye = arc_v3_dist(was, now_eye) < 2 ? arc_v3_lerp(was, now_eye, alpha) : now_eye; float now_hour = day.hour; if (fabsf(now_hour - was_hour) < 1) day.hour = was_hour + (now_hour - was_hour) * alpha;   /* smooth on any screen: between the last two ticks */
    arc_v3 f = arc_v3_make(sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch));
    arc_camera cam = { eye, arc_v3_add(eye, f), { 0, 1, 0 }, 1.0f, 0, 0.2f, 500 }; arc_set_camera(&cam);
    if (!kind) arc_set_day(&day);
    arc_day_look now = arc_day_now(&day);
    arc_set_shadow_cascades(3, 120); arc_set_shadows(arc_v3_make(0, 0, 0), 60, 2048);
    arc_set_post(&(arc_post){ .bloom = 0.5f, .bloom_threshold = 0.95f, .tonemap = true, .exposure = 1.25f, .fxaa = true });
    arc_terrain_draw(ter, 0xFFFFFF); arc_scatter_draw(grass); arc_scatter_draw(trees); arc_scatter_draw(rocks);
    for (int i = 0; i < (int)(sizeof HOUSE / sizeof *HOUSE); i++) {
        arc_m4 at = arc_m4_trs_y(arc_v3_make(HOUSE[i].x, 2.2f, HOUSE[i].z), HOUSE[i].turn, arc_v3_make(1, 1, 1)); float w = HOUSE[i].w, h = HOUSE[i].h, d = HOUSE[i].d;
        arc_draw_mesh(m_box, arc_m4_mul(at, arc_m4_trs_y(arc_v3_make(0, h / 2, 0), 0, arc_v3_make(w, h, d))), HOUSE[i].rgb);
        arc_draw_mesh(m_roof, arc_m4_mul(at, arc_m4_mul(arc_m4_trs_y(arc_v3_make(0, h + 1.1f, 0), 0, arc_v3_make(w * 1.6f, 2.2f, d * 1.6f)), arc_m4_rotate_y(ARC_PI / 4))), 0xFFFFFF);
        for (int k = 0; k < 4; k++) {   /* windows: dark glass by day, lit from dusk */
            arc_mesh_style st = { .tint = mix(0x303840, 0xFFC870, now.night), .emissive = now.night };
            arc_draw_mesh_styled(m_glow, arc_m4_mul(at, arc_m4_trs_y(arc_v3_make(k < 2 ? -w / 2 : (k == 2 ? -1.0f : 1.0f) * w * 0.25f, h * 0.55f, k < 2 ? (k ? 1.0f : -1.0f) * d * 0.25f : -d / 2), 0, arc_v3_make(k < 2 ? 0.1f : 0.9f, 1.0f, k < 2 ? 0.9f : 0.1f))), &st);
        }
    }
    for (int i = 0; i < (int)(sizeof LAMP / sizeof *LAMP); i++) {
        float x = LAMP[i][0], z = LAMP[i][1], y = arc_terrain_height(ter, x, z); arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make(x, y + 1.6f, z), 0, arc_v3_make(0.12f, 3.2f, 0.12f)), 0x303030);
        arc_mesh_style st = { .tint = mix(0xC8C8B8, 0xFFD890, now.night), .emissive = now.night }; arc_draw_mesh_styled(m_glow, arc_m4_trs_y(arc_v3_make(x, y + 3.3f, z), 0, arc_v3_make(0.35f, 0.3f, 0.35f)), &st);
        if (now.night > 0) arc_light_point(arc_v3_make(x, y + 3.0f, z), 0xFFC878, 1.6f * now.night, 13);
    }
    arc_water w = arc_water_default(); w.level = LAKE; w.x0 = -60; w.z0 = -50; w.x1 = 25; w.z1 = 40; w.deep_rgb = mix(0x0E3A4A, 0x02060A, now.night); w.shallow_rgb = mix(0x3A8A88, 0x081218, now.night); w.foam_rgb = mix(0xFFFFFF, 0x182028, now.night); arc_draw_water(&w);
    for (int i = 0; i < 4; i++) { float x = i & 1 ? 16.6f : 12.4f, z = i & 2 ? 11.6f : 7.4f; arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make(x, 3.2f, z), 0, arc_v3_make(0.2f, 3.2f, 0.2f)), 0x6A5038); }
    arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make(14.5f, 4.85f, 9.5f), 0, arc_v3_make(5.6f, 0.2f, 5.6f)), 0x7A5A40); arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make(14.5f, 2.6f, 10.8f), 0, arc_v3_make(3, 0.15f, 0.7f)), 0x8A6A48);
    if (kind) arc_weather_draw(&sky, &day);   /* last: rain and snow go over the water */
    char t[128]; int hh = (int)day.hour, mm = (int)((day.hour - (float)hh) * 60); snprintf(t, sizeof t, "%02d:%02d   clouds %.0f%%   %s", hh, mm, (double)(kind ? sky.now.clouds : day.clouds) * 100, KIND[kind]); arc_draw_text(12, 10, 2, 0xFFFFFF, t);
    day.hour = now_hour;
}
static bool command(const char *name, int argc, const char **argv) {
    float v = argc > 0 ? (float)atof(argv[0]) : 0;
    if (!strcmp(name, "hour")) { day.hour = v; run = false; return true; }
    if (!strcmp(name, "clouds")) { day.clouds = v; return true; }
    if (!strcmp(name, "moon")) { day.moon = v; return true; }
    if (!strcmp(name, "run")) { run = v > 0; return true; }
    if (!strcmp(name, "look") && argc > 1) { yaw = v; pitch = (float)atof(argv[1]); return true; }
    if (!strcmp(name, "at") && argc > 2) { eye = arc_v3_make(v, (float)atof(argv[1]), (float)atof(argv[2])); return true; }
    if (!strcmp(name, "weather")) { kind = arc_clampi((int)v, 0, 9); if (kind) arc_weather_change(&sky, (arc_weather_kind)(kind - 1), argc > 1 ? (float)atof(argv[1]) : 0); return true; }
    if (!strcmp(name, "ground") && argc > 1) { sky.wet = v; sky.white = (float)atof(argv[1]); return true; }
    if (!strcmp(name, "strike")) { sky.strikes++; sky.strike_age = 0; sky.strike_far = v > 0 ? v : 200; sky.strike_dir = ARC_PI / 2 - yaw; return true; }
    return false;
}
static void dump(arc_json *j) { arc_json_num_k(j, "hour", day.hour); arc_json_num_k(j, "night", arc_day_now(&day).night); }
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC day", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .command = command, .dump = dump, .command_list = "hour H|clouds C|moon P|run 0|1|look YAW PITCH|at X Y Z|weather 1..9 SECONDS|ground WET WHITE|strike FAR" };
}

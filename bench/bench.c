/* ARC 0.10.69: the benchmark. One small town, drawn the same way every time, with one feature at a time switched on.
     build.bat bench            (tools/bench.py builds this, runs it, saves the numbers in bench/results and compares them with the last run)
   On its own: --bench-out FILE (JSON), --bench-frames N (measured frames a case, 240), --bench-only WORDS (cases whose group or name has
   one of them, comma separated), --bench-list, --no-quality. Runs with the screen's refresh rate out of the way, then quits.
   "aa quality": each kind of anti-aliasing against the true picture (the same view drawn 4 x 4 times as large and averaged), twice: the camera
   drifting slowly past thin far things, and close up, running and turning past brick with a box held in front like a gun. error: how far off it
   is; shimmer: how much it changes from frame to frame beyond what the true picture does (lower is better); sharp: how much of the true
   picture's detail it keeps close up (1 = all). */
#include "arc.h"
#include "../src/arc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    int sun, slices; float soft; int lamps, shadow_lamps; bool linear, haze, water, occlude, cull_off, full, relief, sky, rain, plants, land, sea;
    float ssao; bool ssao_half, bloom, fxaa, taa;
    int props, copies, people, particles, bodies, sprites;
} look;
typedef struct { const char *group, *name; look k; } bench_case;
static const bench_case CASES[] = {
    { "base", "town", { 0 } },
    { "scene", "town, culling off", { .cull_off = true } },
    { "scene", "hide what is behind walls", { .occlude = true } },
    { "scene", "10,000 more meshes", { .props = 10000 } },
    { "scene", "200,000 copies on the card", { .copies = 200000 } },
    { "scene", "60 animated people", { .people = 60 } },
    { "scene", "8,000 particles", { .particles = 8000 } },
    { "scene", "water", { .water = true } },
    { "light", "sun shadow", { .sun = 1 } },
    { "light", "sun shadow, 3 slices", { .sun = 1, .slices = 3 } },
    { "light", "sun shadow, 3 slices, soft", { .sun = 1, .slices = 3, .soft = 1 } },
    { "light", "relief on every house", { .relief = true } },
    { "scene", "sky with clouds", { .sky = true } },
    { "scene", "rain: drops, wet ground, puddles", { .rain = true } },
    { "scene", "a meadow: grass, trees, wind", { .plants = true } },
    { "scene", "a canyon: terrain with cliffs", { .land = true } },
    { "scene", "the sea: waves to the horizon", { .sea = true } },
    { "light", "64 lamps", { .lamps = 64 } },
    { "light", "4 lamps with shadows", { .shadow_lamps = 4 } },
    { "light", "linear light", { .linear = true } },
    { "light", "haze (with sun shadow)", { .sun = 1, .haze = true } },
    { "post", "bloom and tonemap", { .bloom = true } },
    { "post", "ambient occlusion", { .ssao = 0.6f } },
    { "post", "ambient occlusion at half size", { .ssao = 0.6f, .ssao_half = true } },
    { "whole", "town, whole mesh shader", { .full = true } },   /* 0.11.7: the same as without, drawn with the whole shader (on Direct3D; elsewhere there are no short ones) */
    { "whole", "8,000 particles, whole mesh shader", { .particles = 8000, .full = true } },
    { "whole", "64 lamps, whole mesh shader", { .lamps = 64, .full = true } },
    { "whole", "a meadow, whole mesh shader", { .plants = true, .full = true } },
    { "whole", "relief, whole mesh shader", { .relief = true, .full = true } },
    { "whole", "everything, whole mesh shader", { .full = true, .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "aa", "no anti-aliasing", { 0 } },
    { "aa", "fxaa", { .fxaa = true } },
    { "aa", "taa", { .taa = true } },
    { "cpu", "physics, 600 boxes", { .bodies = 600 } },
    { "cpu", "5,000 sprites", { .sprites = 5000 } },
    { "all", "everything at once", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but haze", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but sun shadow", { .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but lamps", { .sun = 1, .slices = 3, .soft = 1, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but lamp shadows", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but people", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .particles = 3000, .occlude = true } },
    { "all", "all but water", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but ambient occlusion", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but bloom", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but taa", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but particles", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .occlude = true } },
    { "all", "all but linear light", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000, .occlude = true } },
    { "all", "all but hiding", { .sun = 1, .slices = 3, .soft = 1, .lamps = 32, .shadow_lamps = 2, .linear = true, .haze = true, .water = true, .ssao = 0.6f, .bloom = true, .taa = true, .people = 30, .particles = 3000 } },
};
#define NC ((int)(sizeof CASES / sizeof CASES[0]))
static int WARM = 24;
#define MAXF 4096
typedef struct { bool run, done; float ms, p95, p99, gpu, cpu, tick; int draws, tris, inst; } result;
static result res[NC];
static int cur = -1, frame, want = 240, nq; static float t_ms[MAXF], t_gpu[MAXF]; static double s_cpu, s_tick, last_t; static int n_tick;
static struct { char name[32]; float error, shimmer, close_error, close_sharp; } qual[4]; static bool do_quality = true;
static const char *only, *out_path;

typedef struct { arc_mesh m; arc_m4 at; uint32_t c; } thing;
static thing town[4096]; static int nt; static arc_mesh box, ball, pole, ground, person, brick; static arc_anim walk; static bool have_people;
static arc_instances copies; static arc_physics phys; static int body[600]; static arc_texture dot;
static struct { arc_v3 at; uint32_t c; } more[10000];
static void put(arc_mesh m, float x, float y, float z, float yaw, float sx, float sy, float sz, uint32_t c) { if (nt < 4096) town[nt++] = (thing){ m, arc_m4_trs_y(arc_v3_make(x, y, z), yaw, arc_v3_make(sx, sy, sz)), c }; }

static void init(void) {
    static uint8_t px[128 * 128 * 4]; arc_rng r; arc_rng_seed(&r, 69, 1);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {   /* windows in brick */
        bool win = (x % 32) > 8 && (x % 32) < 24 && (y % 32) > 6 && (y % 32) < 24, gap = y % 4 == 0 || (x + (y / 4 % 2) * 4) % 8 == 0; int v = win ? 60 : gap ? 170 : 225;
        uint8_t *p = px + (y * 128 + x) * 4; p[0] = (uint8_t)v; p[1] = (uint8_t)(win ? 80 : v - 8); p[2] = (uint8_t)(win ? 110 : v - 16); p[3] = 255;
    }
    box = arc_mesh_cube(0xFFFFFF); ball = arc_mesh_sphere(0xFFFFFF, 16); pole = arc_mesh_cylinder(0xFFFFFF, 10); ground = arc_mesh_plane(0x70806A, 60, 0x66765F);
    arc_mesh house = arc_mesh_cube(0xFFFFFF); arc_mesh_set_texture(house, arc_texture_create_ex(128, 128, px, ARC_TEX_MESH));
    brick = house; put(ground, 0, 0, 0, 0, 160, 1, 160, 0xFFFFFF);
    for (int i = -9; i <= 9; i++) for (int j = -9; j <= 9; j++) {
        float x = (float)i * 8, z = (float)j * 8; if (abs(i) <= 1 && abs(j) <= 1) continue;
        float h = arc_rng_rangef(&r, 2.5f, 9), w = arc_rng_rangef(&r, 3, 5), d = arc_rng_rangef(&r, 3, 5); uint32_t c = (uint32_t)arc_rng_range(&r, 140, 255) << 16 | (uint32_t)arc_rng_range(&r, 128, 230) << 8 | (uint32_t)arc_rng_range(&r, 115, 216);
        put(house, x, h / 2, z, 0, w, h, d, c); put(box, x, h + 0.15f, z, 0, w + 0.4f, 0.3f, d + 0.4f, 0x505866);
        put(pole, x + 1, h + 1.2f, z, 0, 0.05f, 2, 0.05f, 0x202428);                                                   /* an aerial: thin things are what aliasing shows on */
        for (int k = 0; k < 4; k++) put(box, x + 1, h + 1.4f + 0.22f * (float)k, z, 0, 0.9f - 0.15f * (float)k, 0.03f, 0.03f, 0x202428);
        for (int k = 0; k < 5; k++) put(box, x - 3.6f, 0.45f, z - 2 + (float)k, 0, 0.06f, 0.9f, 0.06f, 0xE8E4D8);     /* a fence */
        put(box, x - 3.6f, 0.7f, z, 0, 0.04f, 0.06f, 4.2f, 0xE8E4D8);
        if ((i + j) & 1) { put(pole, x + 3.6f, 0.8f, z + 2, 0, 0.2f, 1.6f, 0.2f, 0x6A4A30); put(ball, x + 3.6f, 2.4f, z + 2, 0, 1.9f, 2.2f, 1.9f, 0x3E7A3A); }
    }
    for (int i = 0; i < 10000; i++) { more[i].at = arc_v3_make(arc_rng_rangef(&r, -40, 40), arc_rng_rangef(&r, 0.2f, 12), arc_rng_rangef(&r, -40, 40)); more[i].c = arc_rng_u32(&r) & 0xFFFFFF; }
    person = arc_mesh_load("../templates/fps/assets/meshes/walker.arcm"); walk = arc_anim_load("../templates/fps/assets/meshes/walker.arca"); have_people = person.id && walk.id;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { float d = sqrtf((float)((x - 16) * (x - 16) + (y - 16) * (y - 16))) / 16; uint8_t *p = px + (y * 32 + x) * 4; p[0] = p[1] = p[2] = 255; p[3] = (uint8_t)(arc_clampf(1 - d, 0, 1) * 255); }
    dot = arc_texture_create(32, 32, px, true);
    only = arc_arg_value("bench-only"); out_path = arc_arg_value("bench-out"); const char *v = arc_arg_value("bench-frames"); if (v) { want = arc_clampi(atoi(v), 2, MAXF); WARM = arc_mini(24, want * 2); } do_quality = !arc_arg_flag("no-quality");
    if (arc_arg_flag("bench-list")) { for (int i = 0; i < NC; i++) printf("%-6s %s\n", CASES[i].group, CASES[i].name); arc_quit(); cur = NC; do_quality = false; return; }
    arc_set_gpu_timing(true); arc__wait_shaders = true;
}
static bool chosen(const char *group, const char *name) {
    if (arc_arg_flag("bench-short") && !strncmp(name, "all but ", 8) && strcmp(name, "all but haze")) return false;   /* (the test suite) */
    if (!only || !*only) return true;
    char b[256]; snprintf(b, sizeof b, "%s", only); for (char *w = strtok(b, ","); w; w = strtok(NULL, ",")) if (!strcmp(group, w) || strstr(name, w)) return true;
    return false;
}
static void set_look(const look *k) {
    arc__full_shaders = k->full || arc_arg_flag("full-shaders");
    arc_post p; memset(&p, 0, sizeof p); p.fxaa = k->fxaa; p.taa = k->taa; p.ssao = k->ssao; p.ssao_ambient = k->ssao > 0; p.ssao_half = k->ssao_half; if (k->bloom) { p.bloom = 0.4f; p.tonemap = true; }
    arc_set_post(&p); arc_set_linear_light(k->linear); arc_haze h = { .density = 0.03f }; arc_set_haze(k->haze ? &h : NULL);
    static arc_material rel; if (k->relief && !rel.normal.id) { rel.normal = arc_texture_with_height((arc_texture){ 0 }, arc_texture_height_from_color(arc_mesh_texture(brick), 0.1f), 0.03f); rel.height_depth = 0.03f; rel.height_shadow = 0.6f; }
    arc_mesh_set_material(brick, k->relief ? &rel : NULL);   /* 0.10.71 */
    arc_set_occlusion_culling(k->occlude); const char *a[2] = { "cull", k->cull_off ? "off" : "on" }; arc__cull_command(2, a);
    if (k->copies && !copies.id) {
        arc_m4 *m = (arc_m4 *)malloc(sizeof(arc_m4) * (size_t)k->copies); if (!m) return;
        int side = (int)sqrtf((float)k->copies) + 1; for (int i = 0; i < k->copies; i++) m[i] = arc_m4_trs_y(arc_v3_make(((float)(i % side) / (float)side - 0.5f) * 140, 0.05f, ((float)(i / side) / (float)side - 0.5f) * 140), (float)i, arc_v3_make(0.05f, 0.25f, 0.05f));
        copies = arc_instances_create(m, NULL, k->copies); free(m);
    }
    if (phys.id) { arc_physics_destroy(phys); phys.id = 0; }
    if (k->bodies) {
        phys = arc_physics_create(NULL); arc_physics_add_plane(phys, arc_v3_make(0, 1, 0), 0);
        for (int i = 0; i < k->bodies; i++) body[i] = arc_physics_add(phys, &(arc_body_desc){ .shape = ARC_SHAPE_BOX, .size = { 0.3f, 0.3f, 0.3f }, .pos = { (float)(i % 10) * 0.63f - 3, 0.5f + (float)(i / 100) * 0.7f, (float)(i / 10 % 10) * 0.63f + 2 }, .rot = arc_quat_axis_angle(arc_v3_make(0, 1, 0), (float)i * 0.3f), .friction = 0.6f });
    }
    arc_particles_clear();
    if (k->particles) { arc_fx fx = { .life = 1000, .speed = 0.01f, .spread = 3, .radius = 9, .size = 0.25f, .color = 0xFFC060, .alpha = 0.5f, .alpha_end = 0.5f }; arc_fx_burst(&fx, arc_v3_make(0, 4, 8), arc_v3_make(0, 1, 0), k->particles); }
}
static void draw_town(const look *k, float t, float spin) {
    arc_camera c = { { 14 * sinf(t * 1.2f), 3.2f + 1.5f * sinf(t * 2), -14 + 6 * t }, { 4 * sinf(t * 2.2f), 2.4f, 14 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 220 };
    arc_set_camera(&c);
    if (k->sky) arc_set_day(&(arc_day){ .hour = 15, .clouds = 0.6f }); else arc_sky_off();   /* 0.10.76 (the light stays the same) */
    arc_set_light(arc_v3_make(0.5f, 0.9f, -0.35f), 0xFFF4E0, 0x5A6478);
    arc_set_shadows(arc_v3_make(0, 0, 4), k->sun ? 40.0f : 0, 2048); arc_set_shadow_cascades(k->slices > 1 ? k->slices : 1, k->slices > 1 ? 90.0f : 0); arc_set_shadow_softness(k->soft);
    for (int i = 0; i < k->lamps + k->shadow_lamps; i++) { arc_v3 at = arc_v3_make((float)(i % 8) * 8 - 28, 2.6f, (float)(i / 8) * 8 - 8); if (i < k->shadow_lamps) at = arc_v3_make((float)i * 6 - 9, 3, 6); arc_light_point_ex(at, i & 1 ? 0xFFB060 : 0x70A0FF, 1.5f, i < k->shadow_lamps ? 14.0f : 7.0f, i < k->shadow_lamps ? ARC_LIGHT_SHADOW : 0); }
    for (int i = 0; i < nt; i++) arc_draw_mesh(town[i].m, town[i].at, town[i].c);
    for (int i = 0; i < 6; i++) arc_draw_mesh(box, arc_m4_trs_y(arc_v3_make((float)i * 2.4f - 6, 1.2f, 6), spin + (float)i, arc_v3_make(1.6f, 0.1f, 0.1f)), 0xE05030);   /* things that move by themselves */
    for (int i = 0; i < k->props; i++) arc_draw_mesh(i & 1 ? box : ball, arc_m4_trs_y(more[i].at, (float)i, arc_v3_make(0.25f, 0.25f, 0.25f)), more[i].c);
    if (k->copies && copies.id) arc_draw_instances(box, copies, 0, k->copies, 0x80B060);
    if (k->people && have_people) for (int i = 0; i < k->people; i++) { arc_pose p; arc_anim_layer L = { i % arc_anim_clip_count(walk), t * 4 + (float)i * 0.21f, 1, true }; arc_anim_pose(walk, &L, 1, &p); arc_draw_mesh_posed(person, arc_m4_trs_y(arc_v3_make((float)(i % 10) * 1.6f - 7, 0, (float)(i / 10) * 1.8f + 2), 3.1f + (float)i, arc_v3_make(1, 1, 1)), 0xFFFFFF, walk, &p); }
    if (k->bodies) for (int i = 0; i < k->bodies; i++) arc_draw_mesh(box, arc_m4_mul(arc_physics_matrix(phys, body[i]), arc_m4_scale(arc_v3_make(0.6f, 0.6f, 0.6f))), 0xC09060);
    if (k->water) { arc_water w = arc_water_default(); w.level = 0.12f; arc_draw_water(&w); }
    if (k->sea) { arc_water w = arc_water_default(); w.level = 0.5f; arc_water_wind(&w, 10); w.deep = 1; arc_draw_water(&w); }   /* 0.10.82 */
    if (k->particles) arc_draw_particles();
    if (k->land) { static arc_terrain can; if (!can.id) can = arc_land_create(&(arc_land_desc){ .kind = ARC_LAND_CANYON, .seed = 1, .size = 300 }); arc_terrain_draw(can, 0xFFFFFF); }   /* 0.10.79 */
    if (k->plants) {   /* 0.10.78 */
        static arc_flora meadow; if (!meadow.id) { static float flat[65 * 65]; arc_texture l = arc_texture_create(1, 1, (const uint8_t[4]){ 90, 120, 60, 255 }, false); meadow = arc_flora_create(arc_terrain_create(&(arc_terrain_desc){ .heights = flat, .samples_x = 65, .samples_z = 65, .size_x = 160, .size_z = 160, .origin = { -80, 0.05f, -80 }, .layers = { l }, .layer_count = 1 }), &(arc_flora_desc){ .kind = ARC_FLORA_MEADOW, .layer = -1, .seed = 1 }); }
        arc_flora_draw(meadow);
    }
    if (k->rain) { static arc_weather w; w.now = arc_weather_preset(ARC_WEATHER_STORM); w.now.lightning = 0; w.wet = 1; w.volume = -1; w.time += 1.0 / 60; arc_weather_draw(&w, NULL); }   /* 0.10.77 */
}
static int by_size(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
static float at_share(float *v, int n, float q) { return n ? v[arc_clampi((int)((float)n * q), 0, n - 1)] : 0; }

/* ---- the pictures ---- */
static void draw_close(float f) {   /* sideways past boxes of brick, turning, with one held in front */
    arc_v3 eye = arc_v3_make(-3.2f + f * 0.045f, 1.5f, -3); float yaw = 0.12f + 0.25f * sinf(f * 0.07f); arc_v3 d = arc_v3_make(sinf(yaw), -0.05f, cosf(yaw)), r = arc_v3_make(cosf(yaw), 0, -sinf(yaw));
    arc_camera c = { eye, arc_v3_add(eye, d), { 0, 1, 0 }, 1.0f, 0, 0.05f, 200 }; arc_set_camera(&c); arc_set_light(arc_v3_make(0.5f, 0.9f, -0.65f), 0xFFF4E0, 0x5A6478); arc_set_shadows(arc_v3_make(0, 0, 0), 0, 256);
    arc_draw_mesh(ground, arc_m4_scale(arc_v3_make(60, 1, 60)), 0xFFFFFF); for (int i = 0; i < 9; i++) arc_draw_mesh(brick, arc_m4_trs_y(arc_v3_make((float)i * 2.6f - 9, 1, (float)(i % 3) * 1.2f - 0.6f), 0.2f * (float)i, arc_v3_make(2, 2, 2)), 0xFFFFFF);
    arc_v3 g = arc_v3_add(arc_v3_madd(eye, d, 0.8f), arc_v3_add(arc_v3_scale(r, 0.28f), arc_v3_make(0, -0.22f, 0))); arc_draw_mesh(brick, arc_m4_trs_y(g, yaw + 0.15f, arc_v3_make(0.16f, 0.2f, 0.7f)), 0xD0E0FF);
}
#define Q_FRAMES 40
#define Q_FROM 16
static void draw_quality(int view, const look *k, int f) { if (view) draw_close((float)f); else draw_town(k, 0.35f + 0.0012f * (float)f, 0.05f * (float)f); }
static bool quality_view(int view) {
    int w = arc_width(), h = arc_height(), msaa = arc__msaa; const int F = Q_FRAMES, FROM = Q_FROM; look plain; memset(&plain, 0, sizeof plain); set_look(&plain);
    arc_texture big = arc_target_create(w * 4, h * 4, false); if (!big.id || !arc__gfx->tex_read) { printf("ARC bench no quality test: a picture of %d x %d cannot be made here\n", w * 4, h * 4); return false; }
    size_t np = (size_t)w * (size_t)h * 3; uint8_t *bpx = (uint8_t *)malloc((size_t)w * (size_t)h * 64), *truth = (uint8_t *)malloc(np * (size_t)(F - FROM)); if (!bpx || !truth) { free(bpx); free(truth); return false; }
    bool ok = true;
    for (int f = FROM; f < F && ok; f++) {
        arc__gfx_begin(); arc_target_begin(big, true, 0xFF8FB4D8); draw_quality(view, &plain, f); arc_target_end(); arc__gfx_end(true); ok = arc__gfx->tex_read(big.id, bpx, w * 4, h * 4); uint8_t *o = truth + np * (size_t)(f - FROM);
        for (int y = 0; y < h && ok; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) { int s = 8; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) s += bpx[(((size_t)y * 4 + (size_t)j) * (size_t)w * 4 + (size_t)x * 4 + (size_t)i) * 4 + (size_t)c]; o[((size_t)y * (size_t)w + (size_t)x) * 3 + (size_t)c] = (uint8_t)(s / 16); }
    }
    static const char *const kind[3] = { "none", "fxaa", "taa" }; int made = 0;
    for (int q = 0; q < 3 && ok; q++) {
        look k = plain; k.fxaa = q == 1; k.taa = q == 2; if (msaa >= 2 && q) break;
        set_look(&k); double err = 0, shim = 0, fine = 0, tfine = 0; uint8_t *was = NULL; int n = 0;
        for (int f = 0; f < F; f++) {
            arc__gfx_begin(); draw_quality(view, &k, f); arc__gfx_end(true); if (f < FROM) continue;
            int rw = 0, rh = 0; uint8_t *px = arc__gfx_read_frame(&rw, &rh); if (!px || rw != w || rh != h) { free(px); break; }
            const uint8_t *t = truth + np * (size_t)(f - FROM), *t0 = t - np; double e = 0, s = 0;
            for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
                for (size_t c = 0; c < 3; c++) { int d = px[i * 4 + c] - t[i * 3 + c]; e += (double)(d * d); if (was) { d -= was[i * 4 + c] - t0[i * 3 + c]; s += (double)(d * d); } }
                if (i % (size_t)w) { fine += abs(px[i * 4 + 1] - px[i * 4 - 3]); tfine += abs(t[i * 3 + 1] - t[i * 3 - 2]); }
            }
            err += sqrt(e / (double)np); if (was) shim += sqrt(s / (double)np);
            free(was); was = px; n++;
        }
        const char *dir = arc_arg_value("bench-pictures"); if (dir && was) { char fn[512]; snprintf(fn, sizeof fn, "%s/%s_%s.png", dir, view ? "close" : "aa", msaa >= 2 ? arc_fmt("msaa%d", msaa) : kind[q]); arc_image_save_png(fn, was, w, h); }
        free(was); if (n < 2) break;
        snprintf(qual[q].name, sizeof qual[q].name, "%s", msaa >= 2 ? arc_fmt("msaa %d", msaa) : kind[q]); made++;
        if (view) { qual[q].close_error = (float)(err / n); qual[q].close_sharp = tfine > 0 ? (float)(fine / tfine) : 1; printf("ARC bench quality aa=%s close error=%.3f sharp=%.3f\n", qual[q].name, qual[q].close_error, qual[q].close_sharp); }
        else { qual[q].error = (float)(err / n); qual[q].shimmer = (float)(shim / (n - 1)); printf("ARC bench quality aa=%s error=%.3f shimmer=%.3f\n", qual[q].name, qual[q].error, qual[q].shimmer); }
        fflush(stdout);
    }
    free(bpx); free(truth); arc_texture_destroy(big); if (made) nq = made;
    return made > 0;
}
static void quality(void) { if (quality_view(0)) quality_view(1); }
static void write_json(void) {
    if (!out_path) return;
    FILE *f = fopen(out_path, "wb"); if (!f) { printf("ARC error bench cannot write %s\n", out_path); return; }
    arc_gfx_stats s = arc_stats(); fprintf(f, "{\"version\": \"%s\", \"backend\": \"%s\", \"gpu\": \"", ARC_VERSION, s.backend ? s.backend : "?");
    for (const char *p = s.gpu; p && *p; p++) if (*p >= 32 && *p != '"' && *p != '\\') fputc(*p, f);
    fprintf(f, "\", \"width\": %d, \"height\": %d, \"msaa\": %d, \"frames\": %d, \"cases\": [", arc_width(), arc_height(), arc__msaa, want); bool first = true;
    for (int i = 0; i < NC; i++) if (res[i].done) {
        const result *r = &res[i]; fprintf(f, "%s\n  {\"group\": \"%s\", \"name\": \"%s\", \"frame_ms\": %.4f, \"p95_ms\": %.4f, \"p99_ms\": %.4f, \"gpu_ms\": %.4f, \"cpu_ms\": %.4f, \"tick_ms\": %.4f, \"draws\": %d, \"triangles\": %d, \"instances\": %d}", first ? "" : ",", CASES[i].group, CASES[i].name, r->ms, r->p95, r->p99, r->gpu, r->cpu, r->tick, r->draws, r->tris, r->inst); first = false;
    }
    fprintf(f, "\n], \"quality\": ["); for (int i = 0; i < nq; i++) fprintf(f, "%s{\"aa\": \"%s\", \"error\": %.4f, \"shimmer\": %.4f, \"close_error\": %.4f, \"close_sharp\": %.4f}", i ? ", " : "", qual[i].name, qual[i].error, qual[i].shimmer, qual[i].close_error, qual[i].close_sharp);
    fprintf(f, "]}\n"); fclose(f);
}
static bool next_case(void) {
    for (cur++; cur < NC; cur++) if (chosen(CASES[cur].group, CASES[cur].name) && (!CASES[cur].k.people || have_people || CASES[cur].group[0] == 'a')) break;
    if (cur >= NC) return false;
    set_look(&CASES[cur].k); frame = 0; s_cpu = s_tick = 0; n_tick = 0; last_t = arc__seconds(); return true;
}
static void tick(void) {
    if (cur >= NC) return;
    if (phys.id) { arc_physics_step(phys, arc_dt()); }
    if (cur < 0) { if (do_quality && chosen("aa", "quality")) quality(); if (!next_case()) { write_json(); arc_quit(); } return; }
    if (frame > WARM) { s_tick += (double)arc_stats().tick_ms; n_tick++; }
}
static void draw(float a) {
    (void)a; if (cur < 0 || cur >= NC) return;
    double now = arc__seconds(); int m = frame - WARM; arc_gfx_stats s = arc_stats();   /* (the frame before this one) */
    if (m > 0 && m <= want) { t_ms[m - 1] = (float)((now - last_t) * 1000); t_gpu[m - 1] = s.gpu_ms; s_cpu += (double)(arc__prof_ms("draw") + arc__prof_ms("gfx.sort") + arc__prof_ms("gfx.submit")); }
    last_t = now;
    if (m >= want) {
        result *r = &res[cur]; r->done = true; qsort(t_ms, (size_t)want, sizeof t_ms[0], by_size); qsort(t_gpu, (size_t)want, sizeof t_gpu[0], by_size);
        r->ms = at_share(t_ms, want, 0.5f); r->p95 = at_share(t_ms, want, 0.95f); r->p99 = at_share(t_ms, want, 0.99f); r->gpu = at_share(t_gpu, want, 0.5f); r->cpu = (float)(s_cpu / want); r->tick = n_tick ? (float)(s_tick / n_tick) : 0;
        r->draws = s.draw_calls; r->tris = s.triangles; r->inst = s.instances;
        printf("ARC bench %-6s %-28s frame %7.3f ms  gpu %7.3f  cpu %6.3f  p99 %7.3f  %8d triangles\n", CASES[cur].group, CASES[cur].name, r->ms, r->gpu, r->cpu, r->p99, r->tris); fflush(stdout);
        if (!next_case()) { write_json(); arc_quit(); return; }
    }
    const look *k = &CASES[cur].k; float t = (float)(frame % (want + WARM)) / (float)(want + WARM); draw_town(k, t, (float)frame * 0.05f);
    for (int i = 0; i < k->sprites; i++) arc_draw_sprite(dot, (float)(i * 37 % arc_width()), (float)(i * 53 % arc_height()), 14, 14, 0, 0, 1, 1, 0x80C0FF);
    frame++;
}
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "ARC benchmark", .width = 1920, .height = 1080, .clear_color = 0x8FB4D8, .vsync_off = true, .init = init, .tick = tick, .draw = draw }; }

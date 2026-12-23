/* ARC sample (0.10.37): water. A little archipelago (terrain from noise) in a sea whose tide rises and falls, drawn
   with arc_draw_water: clear shallows over sand, deep teal further out, foam along every shore and round the rocks
   and the boats crossing it, moving waves and caustics. T stops / starts the tide, R turns the mirror reflection
   on and off, the mouse wheel zooms. Agent commands: `tide LEVEL` (and stop it), `tide on`, `reflect 0|1`,
   `surge H` (a circle of sea raised H units), `lake 0|1` (a second pool up high), `fog 0|1` (fog of war),
   `water 0|1`, `fx 0|1` (post: bloom, ssao, vignette),
   `wset FIELD VALUE` (0.10.41: any number or colour of arc_water, 0 = its default; `wset foam_map 1` uses a pattern made
   here, `wset foam_lines 3` bakes the shore field), `toon 0|1` (all of the stylised look together), `view YAW PITCH DIST`. dump() reports the level and how many boats there are. */
#include "../../include/arc.h"
#include <string.h>
#include <stdlib.h>
#include <stddef.h>

#define N 129
#define NBOATS 6
static float heights[N * N];
static arc_terrain ter;
static arc_mesh m_rock, m_boat;
static arc_texture t_fog, t_foam, t_shore;
static float shore_level = 1e9f;   /* the tide the shore field was baked at (looks only: not game state) */
typedef struct {
    float level, tide_t; bool tide_on, reflect, water, post, lake, fog;
    arc_water w; bool foam_map;   /* 0.10.41: the look, set with wset */
    float surge;   /* 0.10.40: the raised circle of sea, units above the tide */
    float yaw, pitch, dist;
    arc_v3 boat[NBOATS]; float boat_a[NBOATS];
} Game;
static Game G;

static arc_texture make_layer(int kind) {   /* sand, grass, rock: 64 x 64 noise textures */
    static uint8_t px[64 * 64 * 4];
    static const uint32_t C[3][2] = { { 0xE8D2A0, 0xD4B880 }, { 0x6DA850, 0x4E8A3C }, { 0x8A8680, 0x6E6A66 } };
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float n = arc_noise_fbm2((float)x * 0.15f, (float)y * 0.15f, 3, 7u + (uint32_t)kind);
        uint32_t a = C[kind][0], b = C[kind][1]; uint8_t *o = px + (y * 64 + x) * 4;
        for (int c = 0; c < 3; c++) { float ca = (float)((a >> (16 - 8 * c)) & 255), cb = (float)((b >> (16 - 8 * c)) & 255); o[c] = (uint8_t)(ca + (cb - ca) * n); }
        o[3] = (uint8_t)(n * 255.0f);
    }
    return arc_texture_create_ex(64, 64, px, ARC_TEX_MESH);
}
/* a tiling foam pattern: white lace with round holes (the walls between scattered points' cells) */
static arc_texture make_foam(void) {
    enum { S = 256, P = 48 }; static uint8_t px[S * S * 4]; static float pt[P][2];
    arc_rng g; arc_rng_seed(&g, 5, 1);
    for (int i = 0; i < P; i++) { pt[i][0] = arc_rng_float(&g) * S; pt[i][1] = arc_rng_float(&g) * S; }
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        float d1 = 1e9f, d2 = 1e9f;
        for (int i = 0; i < P; i++) {
            float dx = fabsf((float)x - pt[i][0]), dy = fabsf((float)y - pt[i][1]); if (dx > S / 2) dx = S - dx; if (dy > S / 2) dy = S - dy;
            float d = sqrtf(dx * dx + dy * dy); if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
        }
        uint8_t v = (uint8_t)(255.0f * arc_clampf(1.0f - (d2 - d1) / 22.0f, 0, 1)), *o = px + (y * S + x) * 4; o[0] = o[1] = o[2] = v; o[3] = 255;
    }
    return arc_texture_create_ex(S, S, px, ARC_TEX_MESH);
}
static const struct { const char *name; size_t at; int kind; } FIELDS[] = {   /* kind: 0 float, 1 int, 2 colour */
#define F(n, k) { #n, offsetof(arc_water, n), k }
    F(shallow_rgb, 2), F(deep_rgb, 2), F(deep, 0), F(clarity, 0), F(foam_rgb, 2), F(foam_width, 0), F(foam_amount, 0), F(wave_scale, 0), F(wave_speed, 0),
    F(wave_strength, 0), F(reflect, 0), F(caustics, 0), F(mid_rgb, 2), F(mid_depth, 0), F(bands, 1), F(band_soft, 0), F(glint_size, 0), F(glint_rgb, 2),
    F(glint_amount, 0), F(glint_steps, 1), F(sparkle, 0), F(wave_dir_x, 0), F(wave_dir_z, 0), F(foam_map_scale, 0), F(foam_threshold, 0), F(shore_reach, 0),
    F(foam_lines, 1), F(foam_line_spacing, 0), F(foam_line_speed, 0), F(foam_line_width, 0), F(caustic_blur, 0),
#undef F
};
static bool wset(const char *name, const char *v) {
    if (!strcmp(name, "foam_map")) { G.foam_map = atoi(v) != 0; return true; }
    for (int i = 0; i < (int)(sizeof FIELDS / sizeof FIELDS[0]); i++) if (!strcmp(name, FIELDS[i].name)) {
        char *at = (char *)&G.w + FIELDS[i].at;
        if (FIELDS[i].kind == 2) { uint32_t c = (uint32_t)strtoul(v, NULL, 0); memcpy(at, &c, sizeof c); }
        else if (FIELDS[i].kind == 1) { int n = atoi(v); memcpy(at, &n, sizeof n); }
        else { float f = (float)atof(v); memcpy(at, &f, sizeof f); }
        return true;
    }
    arc_log("wset: arc_water has no number or colour called %s", name); return true;
}
static void toon(bool on) {   /* Tidepunk's sea: three flat tones, sunset streaks, lacy foam, lines rolling in, a wind */
    G.w = arc_water_default(); G.foam_map = on; if (!on) return;
    G.w.shallow_rgb = 0x5FE3D0; G.w.mid_rgb = 0x1F8A8A; G.w.deep_rgb = 0x0F3A3A; G.w.bands = 3; G.w.caustics = 0.3f;
    G.w.glint_size = 0.6f; G.w.glint_rgb = 0xFF9A5A; G.w.glint_steps = 2; G.w.sparkle = 0.5f;
    G.w.wave_dir_x = 1; G.w.wave_dir_z = 0.5f; G.w.foam_lines = 3; G.w.foam_line_spacing = 1.6f;
}
static void init(void) {
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        float x = (float)i / (float)(N - 1), z = (float)j / (float)(N - 1);
        float isl = arc_noise_fbm2(x * 3.0f, z * 3.0f, 4, 11u), dx = x - 0.5f, dz = z - 0.5f;
        float fall = 1.0f - arc_clampf(sqrtf(dx * dx + dz * dz) * 1.9f, 0, 1);
        heights[j * N + i] = (isl * 1.3f - 0.55f) * 9.0f * fall - 3.0f * (1.0f - fall) - 0.6f;
    }
    arc_texture lay[3] = { make_layer(0), make_layer(1), make_layer(2) };
    ter = arc_terrain_create(&(arc_terrain_desc){ .heights = heights, .samples_x = N, .samples_z = N, .size_x = 96, .size_z = 96,
        .origin = { -48, 0, -48 }, .layers = { lay[0], lay[1], lay[2] }, .layer_count = 3, .layer_scale = { 0.4f, 0.3f, 0.25f } });
    for (int i = 0; i < 3; i++) arc_texture_destroy(lay[i]);
    arc_terrain_splat_rules(ter, (arc_splat_rule[]){ { .layer = 1, .height_min = 0.8f, .height_max = 100, .blend = 0.6f },
                                                     { .layer = 2, .slope_min = 32, .slope_max = 90, .blend = 8 } }, 2);
    m_rock = arc_mesh_sphere(0x8C8478, 8); arc_mesh_set_name(m_rock, "rock");
    m_boat = arc_mesh_cube(0xC85A3A); arc_mesh_set_name(m_boat, "boat");
    static uint8_t fog[16 * 16 * 4];
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
        int dx = x * 2 - 15, dy = y * 2 - 15, d = dx * dx + dy * dy;
        fog[(y * 16 + x) * 4] = d < 90 ? 255 : d < 160 ? 90 : 0; fog[(y * 16 + x) * 4 + 3] = 255;
    }
    t_fog = arc_texture_create(16, 16, fog, false);
    t_foam = make_foam(); G.w = arc_water_default();
    G.level = 0; G.tide_on = true; G.water = true; G.yaw = 0.6f; G.pitch = 0.75f; G.dist = 46;
    for (int b = 0; b < NBOATS; b++) { G.boat_a[b] = (float)b * 1.047f; G.boat[b] = arc_v3_make(0, 0, 0); }
}
static void tick(void) {
    if (arc_key_pressed(ARC_KEY_T)) G.tide_on = !G.tide_on;
    if (arc_key_pressed(ARC_KEY_R)) G.reflect = !G.reflect;
    G.dist = arc_clampf(G.dist - arc_mouse_wheel() * 3.0f, 12, 90);
    if (G.tide_on) { G.tide_t += arc_dt(); G.level = 0.6f * arc_sinf(G.tide_t * 0.35f); }
    for (int b = 0; b < NBOATS; b++) {   /* round the islands, bobbing on the tide */
        G.boat_a[b] += arc_dt() * (0.08f + 0.02f * (float)b);
        float r = 30.0f + 4.0f * (float)(b % 3);
        G.boat[b] = arc_v3_make(arc_cosf(G.boat_a[b]) * r, G.level - 0.1f, arc_sinf(G.boat_a[b]) * r);
    }
}
static void draw(float alpha) {
    (void)alpha;
    float cp = arc_cosf(G.pitch);
    arc_camera cam = { { arc_sinf(G.yaw) * cp * G.dist, arc_sinf(G.pitch) * G.dist, arc_cosf(G.yaw) * cp * G.dist }, { 0, 0, 0 }, { 0, 1, 0 }, 0.9f, 0, 0.5f, 400 };
    arc_set_camera(&cam);
    arc_set_sky_ex(0x6A80C8, 0xF0B8B0, 0x203040);
    arc_set_light(arc_v3_make(-0.5f, 0.6f, -0.4f), 0xFFE8D8, 0x506078);
    arc_set_fog(0xE8B8B0, 70, 180);
    if (G.fog) arc_set_world_mask(t_fog, arc_v3_make(-48, 0, -48), 6, 0x0A0E18, 1);   /* fog of war: seen round the middle */
    else arc_set_world_mask((arc_texture){ 0 }, arc_v3_make(0, 0, 0), 0, 0, 0);
    arc_reflection_plane(G.level, G.reflect ? 0.8f : 0.0f, 0.5f);
    arc_set_post(G.post ? &(arc_post){ .bloom = 0.6f, .ssao = 0.5f, .vignette = 0.3f } : NULL);
    arc_terrain_draw(ter, 0xFFFFFF);
    static const float ROCKS[6][3] = { { 18, 6, 1.4f }, { 21, 9, 0.9f }, { -16, -20, 1.6f }, { -6, 24, 1.1f }, { 26, -12, 1.3f }, { -25, 8, 1.0f } };
    for (int r = 0; r < 6; r++) arc_draw_mesh(m_rock, arc_m4_trs_y(arc_v3_make(ROCKS[r][0], -0.4f, ROCKS[r][1]), 0, arc_v3_make(ROCKS[r][2] * 2, ROCKS[r][2] * 2.2f, ROCKS[r][2] * 2)), 0xFFFFFF);
    for (int b = 0; b < NBOATS; b++) arc_draw_mesh(m_boat, arc_m4_trs_y(G.boat[b], -G.boat_a[b], arc_v3_make(0.9f, 0.6f, 2.4f)), 0xFFFFFF);
    if (G.water) {
        arc_water w = G.w;
        if (G.foam_map) w.foam_map = t_foam;
        if (w.foam_lines > 0) {   /* the shore field, baked again whenever the tide has moved a step */
            w.shore_reach = 8;
            if (fabsf(G.level - shore_level) > 0.05f) { shore_level = G.level; t_shore = arc_water_shore_bake(heights, N, N, -48, -48, 48, 48, G.level, w.shore_reach, t_shore); }
            w.shore_sdf = t_shore; w.shore_x0 = w.shore_z0 = -48; w.shore_x1 = w.shore_z1 = 48;
        }
        w.level = G.level; w.x0 = -200; w.z0 = -200; w.x1 = 200; w.z1 = 200;
        arc_draw_water(&w);
        if (G.surge > 0) {   /* a circle of sea raised above the rest (the same look, its own level) */
            arc_water s = w; s.level = G.level + G.surge; s.foam_lines = 0; s.cx = 14; s.cz = 10; s.radius = 12;
            arc_draw_water(&s);
        }
        if (G.lake) {        /* a pool high up, in its own rectangle and colours */
            arc_water k = arc_water_default(); k.level = 3.0f; k.x0 = -34; k.z0 = -30; k.x1 = -22; k.z1 = -20;
            k.shallow_rgb = 0x9AD86C; k.deep_rgb = 0x2E6B3A; arc_draw_water(&k);
        }
    }
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "tide %+.2f  T: tide %s   R: reflection %s   wheel: zoom", G.level, G.tide_on ? "on" : "off", G.reflect ? "on" : "off");
}
static void dump(arc_json *j) {
    arc_json_num_k(j, "level", G.level); arc_json_bool_k(j, "tide_on", G.tide_on); arc_json_bool_k(j, "reflect", G.reflect);
    arc_json_bool_k(j, "water", G.water); arc_json_int_k(j, "boats", NBOATS);
    arc_json_num_k(j, "height_centre", arc_terrain_height(ter, 0, 0));
}
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "tide") && argc >= 1) { if (!strcmp(argv[0], "on")) G.tide_on = true; else { G.tide_on = false; G.level = (float)atof(argv[0]); } return true; }
    if (!strcmp(name, "reflect") && argc >= 1) { G.reflect = atoi(argv[0]) != 0; return true; }
    if (!strcmp(name, "fx") && argc >= 1) { G.post = atoi(argv[0]) != 0; return true; }
    if (!strcmp(name, "wset") && argc >= 2) return wset(argv[0], argv[1]);
    if (!strcmp(name, "toon") && argc >= 1) { toon(atoi(argv[0]) != 0); return true; }
    if (!strcmp(name, "surge") && argc >= 1) { G.surge = (float)atof(argv[0]); return true; }
    if (!strcmp(name, "lake") && argc >= 1) { G.lake = atoi(argv[0]) != 0; return true; }
    if (!strcmp(name, "fog") && argc >= 1) { G.fog = atoi(argv[0]) != 0; return true; }
    if (!strcmp(name, "water") && argc >= 1) { G.water = atoi(argv[0]) != 0; return true; }
    if (!strcmp(name, "view") && argc >= 3) { G.yaw = (float)atof(argv[0]) * 0.0174533f; G.pitch = (float)atof(argv[1]) * 0.0174533f; G.dist = (float)atof(argv[2]); return true; }
    return false;
}
static size_t save_state(void *buf, size_t cap) { if (cap >= sizeof G) memcpy(buf, &G, sizeof G); return sizeof G; }
static bool load_state(const void *buf, size_t size) { if (size != sizeof G) return false; memcpy(&G, buf, sizeof G); return true; }
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC water", .width = 1280, .height = 720, .clear_color = 0x203040, .init = init, .tick = tick, .draw = draw,
                      .dump = dump, .command = command, .save_state = save_state, .load_state = load_state };
}

/* ARC sample (0.10.54): haze. Three places where the air catches the light: a hall with the sun coming through tall windows, a wood at
   dawn with mist on the ground, a street at night under lamps with a car. TAB or `scene hall|wood|street` goes round, H or `haze 0|1` turns it
   off and on, `density D`, `steps N`, `forward G` try numbers. */
#include "../../include/arc.h"
#include <string.h>
#include <stdlib.h>

enum { HALL, WOOD, STREET, SCENES };
static const char *const NAME[SCENES] = { "hall", "wood", "street" };
typedef struct { int scene; bool on; float density, forward; int steps; bool still; } Game;
static Game G = { HALL, true, 0, 0, 0, false };
static arc_mesh m_box, m_floor, m_grass, m_col, m_trunk, m_leaf, m_cone, m_bulb;

static void init(void) {
    m_box = arc_mesh_cube(0xFFFFFF); m_floor = arc_mesh_plane(0x8A7C6C, 24, 0x74685A); m_grass = arc_mesh_plane(0x4C5A34, 1, 0x4C5A34); m_col = arc_mesh_cylinder(0xFFFFFF, 24);
    m_trunk = arc_mesh_cylinder(0x54402E, 10); m_leaf = arc_mesh_sphere(0x3E6030, 10); m_cone = arc_mesh_cone(0xFFFFFF, 16); m_bulb = arc_mesh_sphere(0xFFFFFF, 12); arc_mesh_set_cast_shadow(m_bulb, false);
    arc_set_linear_light(true);
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 1.15f; p.fxaa = true; p.bloom = 0.35f; p.bloom_threshold = 1.3f; arc_set_post(&p);
}
static void tick(void) { if (arc_key_pressed(ARC_KEY_TAB)) G.scene = (G.scene + 1) % SCENES; if (arc_key_pressed(ARC_KEY_H)) G.on = !G.on; }
static void box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb) {
    arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), 0, arc_v3_make(x1 - x0, y1 - y0, z1 - z0)), rgb);
}
static void air(arc_haze h) {
    if (G.density > 0) h.density = G.density;
    if (G.forward != 0) h.forward = G.forward;
    if (G.steps) h.steps = G.steps;
    arc_set_haze(G.on ? &h : NULL);
}
static void hall(float t) {
    const uint32_t w = 0xCDBFA8;
    arc_set_camera(&(arc_camera){ { -6.6f, 1.8f, 5.0f }, { 1.6f, 1.9f, -1.0f }, { 0, 1, 0 }, 1.05f, 0, 0.05f, 80 });
    arc_set_sky_ex(0x86AEE0, 0xE8E4D8, 0x808080); arc_set_light(arc_v3_make(0.5f, 0.5f, -0.8f), 0xFFE2B4, 0x50586C); arc_set_shadows(arc_v3_make(0, 2, 0), 12, 2048);
    air((arc_haze){ .density = 0.05f, .noise = 0.3f, .noise_scale = 0.7f, .wind = { 0.12f, 0.05f, 0 }, .distance = 26, .sun = 2.2f, .ambient = 0.3f, .forward = 0.4f });
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(24, 1, 14)), 0xFFFFFF);
    box(-10, 0, 6, 10, 7, 6.3f, w); box(-10.3f, 0, -6, -10, 7, 6, w); box(10, 0, -6, 10.3f, 7, 6, w); box(-10.3f, 7, -6.3f, 10.3f, 7.3f, 6.3f, 0x6A5A48);   /* near wall, ends, roof */
    box(-10, 0, -6.3f, 10, 1.5f, -6, w); box(-10, 5.6f, -6.3f, 10, 7, -6, w);                                            /* the window wall: below and above */
    for (int i = 0; i < 6; i++) { float x = -10 + (float)i * 3.6f; box(x, 1.5f, -6.3f, x + 2.0f, 5.6f, -6, w); if (i < 5) { box(x + 2.75f, 1.5f, -6.2f, x + 2.87f, 5.6f, -6.1f, 0x4A4038); box(x + 2, 3.5f, -6.2f, x + 3.6f, 3.62f, -6.1f, 0x4A4038); } }
    for (int i = 0; i < 5; i++) { float x = -7.4f + (float)i * 3.6f; arc_draw_mesh(m_col, arc_m4_trs_y(arc_v3_make(x, 3.5f, -2.6f), 0, arc_v3_make(0.6f, 7, 0.6f)), w); box(x - 0.45f, 0, -3.05f, x + 0.45f, 0.35f, -2.15f, 0xB8AA94); }
    box(1.5f, 0, 0.6f, 4.4f, 0.8f, 1.8f, 0x7A5030); box(2.0f, 0.8f, 0.9f, 2.6f, 1.3f, 1.5f, 0x9A3A2C); box(5.6f, 0, 2.8f, 6.8f, 1.1f, 4.0f, 0x806848); box(5.8f, 1.1f, 3.0f, 6.6f, 1.8f, 3.8f, 0x6C7C50);
    arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make(-1.4f, 0.55f + 0.05f * sinf(t), 1.2f), t * 0.3f, arc_v3_make(1, 1, 1)), 0x4C7090);
}
static void wood(float t) {
    (void)t; arc_rng r; arc_rng_seed(&r, 12, 1);
    arc_set_camera(&(arc_camera){ { 0, 1.7f, 13 }, { 0.4f, 2.8f, 0 }, { 0, 1, 0 }, 0.95f, 0, 0.05f, 120 });
    arc_set_sky_ex(0x5C7CA8, 0xC8A884, 0x708070); arc_set_light(arc_v3_make(-0.22f, 0.5f, -1), 0xF0C48C, 0x485468); arc_set_shadows(arc_v3_make(0, 3, 2), 17, 2048);
    air((arc_haze){ .density = 0.06f, .height = 0.4f, .falloff = 2.5f, .noise = 0.6f, .noise_scale = 0.35f, .wind = { 0.35f, 0, 0.1f }, .distance = 45, .sun = 0.7f, .forward = 0.55f, .ambient = 0.6f });
    arc_draw_mesh(m_grass, arc_m4_scale(arc_v3_make(80, 1, 80)), 0xFFFFFF);
    for (int i = 0; i < 46; i++) {
        float x = (arc_rng_float(&r) - 0.5f) * 34, z = 7 - arc_rng_float(&r) * 30, h = 6 + arc_rng_float(&r) * 3, w = 0.3f + arc_rng_float(&r) * 0.3f; if (fabsf(x) < 1.6f && z > -4) x += x < 0 ? -2.0f : 2.0f;
        arc_draw_mesh(m_trunk, arc_m4_trs_y(arc_v3_make(x, h / 2, z), 0, arc_v3_make(w, h, w)), 0xFFFFFF);
        for (int k = 0; k < 7; k++) { float a = arc_rng_float(&r) * 6.283f, d = arc_rng_float(&r) * 1.7f, s = 1.0f + arc_rng_float(&r) * 1.0f; arc_draw_mesh(m_leaf, arc_m4_trs_y(arc_v3_make(x + cosf(a) * d, h - 1.6f + arc_rng_float(&r) * 2.6f, z + sinf(a) * d), a, arc_v3_make(s, s * 0.7f, s)), 0xFFFFFF); }
    }
    box(-1.1f, 0, 3.2f, -0.9f, 1.2f, 3.4f, 0x7A6248); box(0.9f, 0, 3.2f, 1.1f, 1.2f, 3.4f, 0x7A6248); box(-1.3f, 0.85f, 3.24f, 1.3f, 1.0f, 3.36f, 0x8A7254);
}
static void street(float t) {
    arc_set_camera(&(arc_camera){ { -3.4f, 1.7f, 9.5f }, { 0.8f, 2.0f, 0 }, { 0, 1, 0 }, 0.95f, 0, 0.05f, 90 });
    arc_set_sky_ex(0x05070E, 0x10141E, 0x05070A); arc_set_light(arc_v3_make(0.3f, 1, 0.4f), 0x2A3450, 0x1C2434); arc_set_shadows(arc_v3_make(0, 0, 0), 0, 0); arc_set_real_falloff(true);
    air((arc_haze){ .density = 0.075f, .noise = 0.5f, .noise_scale = 0.6f, .wind = { 0.4f, 0.02f, 0 }, .distance = 30, .lamps = 1.5f, .forward = 0.45f });
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(60, 1, 60)), 0x505860); box(-14, 0, -7, 14, 7, -6.5f, 0x4A4044); box(-14, 0, -6.5f, 14, 0.15f, -4.2f, 0x707078);
    for (int i = 0; i < 7; i++) box(-11.5f + (float)i * 3.4f, 2, -6.55f, -10.1f + (float)i * 3.4f, 4.2f, -6.45f, 0x202838);
    for (int i = 0; i < 3; i++) {
        float x = -5.2f + (float)i * 5.0f; arc_v3 p = arc_v3_make(x, 4.3f, -3.4f);
        arc_draw_mesh(m_col, arc_m4_trs_y(arc_v3_make(x, 2.3f, -4.5f), 0, arc_v3_make(0.12f, 4.6f, 0.12f)), 0x303438); box(x - 0.05f, 4.5f, -4.5f, x + 0.05f, 4.6f, -3.3f, 0x303438);
        arc_draw_mesh(m_cone, arc_m4_trs_y(arc_v3_make(x, 4.5f, -3.4f), 0, arc_v3_make(0.55f, 0.25f, 0.55f)), 0x303438); arc_draw_mesh_tinted(m_bulb, arc_m4_trs_y(arc_v3_make(x, 4.36f, -3.4f), 0, arc_v3_make(0.16f, 0.16f, 0.16f)), 0xFFD090, 1, 3, 0);
        arc_light_spot_ex(p, arc_v3_make(0, -1, 0.12f), 0xFFC070, 9, 9, 0.5f, 0.75f, i == 1 ? ARC_LIGHT_SHADOW : 0);
    }
    float x = 1.6f + 0.3f * sinf(t * 0.4f);   /* a car, headlamps toward us and to the left, a bollard in the beam */
    box(x, 0.35f, 0.4f, x + 3.6f, 0.95f, 2.0f, 0x8A2A28); box(x + 0.9f, 0.95f, 0.5f, x + 2.8f, 1.5f, 1.9f, 0x20262C);
    for (int k = 0; k < 2; k++) { float z = 0.65f + (float)k * 1.1f; arc_draw_mesh_tinted(m_bulb, arc_m4_trs_y(arc_v3_make(x, 0.7f, z), 0, arc_v3_make(0.12f, 0.2f, 0.24f)), 0xFFF4E0, 1, 4, 0); arc_light_spot_ex(arc_v3_make(x - 0.1f, 0.7f, z), arc_v3_make(-1, -0.03f, 0.18f), 0xFFF0D8, 10, 12, 0.2f, 0.34f, ARC_LIGHT_SHADOW); }
    arc_draw_mesh(m_col, arc_m4_trs_y(arc_v3_make(-1.3f, 0.5f, 1.4f), 0, arc_v3_make(0.3f, 1, 0.3f)), 0xA0A0A0); arc_draw_mesh(m_col, arc_m4_trs_y(arc_v3_make(5.0f - 5.2f, 0.9f, -3.0f), 0, arc_v3_make(0.45f, 1.8f, 0.45f)), 0x506070);
    arc_set_real_falloff(false);
}
static void draw(float alpha) {
    (void)alpha; float t = G.still ? 0 : (float)arc_time();
    if (G.scene == HALL) hall(t); else if (G.scene == WOOD) wood(t); else street(t);
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "TAB: %s   H: haze %s", NAME[G.scene], G.on ? "on" : "off");
}
static void dump(arc_json *j) { arc_json_str_k(j, "scene", NAME[G.scene]); arc_json_bool_k(j, "haze", G.on); }
static bool command(const char *name, int argc, const char **argv) {
    if (argc < 1) return false;
    if (!strcmp(name, "scene")) { for (int i = 0; i < SCENES; i++) if (!strcmp(argv[0], NAME[i])) { G.scene = i; return true; } return false; }
    if (!strcmp(name, "haze")) { G.on = atoi(argv[0]) != 0; return true; }
    if (!strcmp(name, "density")) { G.density = (float)atof(argv[0]); return true; }
    if (!strcmp(name, "forward")) { G.forward = (float)atof(argv[0]); return true; }
    if (!strcmp(name, "steps")) { G.steps = atoi(argv[0]); return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC haze", .width = 1120, .height = 630, .clear_color = 0x000000, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command };
}

/* ARC sample (0.10.47): corner shading that leaves the sunlight alone, and lamps that fade as real ones do. A courtyard: the
   left half in the sun, the right half in the shade of a tall wall with two lamps on it.
   O or `ssao off|all|ambient`: no ssao; ssao over everything (dirty corners in full sun); only on the ambient light.
   F or `falloff on|off`: the lamps with arc_set_real_falloff (bright beside the lamp, dim further out), or ARC's gentle one. */
#include "../../include/arc.h"
#include <string.h>

typedef struct { int ssao; bool real; } Game;
static Game G = { 2, true };
static arc_mesh m_box, m_floor, m_col, m_bulb;
static const char *const MODE[3] = { "off", "all light", "ambient only" };

static void post(void) {
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 1.1f; p.fxaa = true; p.bloom = 0.25f; p.bloom_threshold = 1.5f;
    p.ssao = G.ssao ? 1.0f : 0; p.ssao_radius = 0.6f; p.ssao_ambient = G.ssao == 2; arc_set_post(&p);
}
static void init(void) {
    m_box = arc_mesh_cube(0xFFFFFF); m_floor = arc_mesh_plane(0xB8AC98, 16, 0xA89C88); m_col = arc_mesh_cylinder(0xFFFFFF, 24); m_bulb = arc_mesh_sphere(0xFFFFFF, 16);
    arc_mesh_set_cast_shadow(m_bulb, false);
    arc_set_linear_light(true); arc_set_shadows(arc_v3_make(0, 1, 0), 11, 2048); arc_set_shadow_softness(0.3f); post();
}
static void tick(void) {
    if (arc_key_pressed(ARC_KEY_O)) { G.ssao = (G.ssao + 1) % 3; post(); }
    if (arc_key_pressed(ARC_KEY_F)) G.real = !G.real;
}
static void box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb) {
    arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), 0, arc_v3_make(x1 - x0, y1 - y0, z1 - z0)), rgb);
}
static void draw(float alpha) {
    (void)alpha;
    const uint32_t w = 0xE4D8C4;
    arc_set_camera(&(arc_camera){ { 0.2f, 2.3f, 3.6f }, { 0.1f, 1.15f, -3 }, { 0, 1, 0 }, 1.12f, 0, 0.05f, 60 });
    arc_set_sky_ex(0x4C7CC0, 0xB0C4DC, 0x606060); arc_set_light(arc_v3_make(-0.35f, 1, 0.75f), 0xFFF0D8, 0x68748A);
    arc_set_real_falloff(G.real);
    for (int i = 0; i < 2; i++) {   /* two lamps on the back wall of the shaded side */
        arc_v3 p = arc_v3_make(2.4f + 2.4f * (float)i, 1.9f, -3.55f);
        arc_light_point_ex(p, 0xFFB060, G.real ? 1.6f : 1.0f, 6, ARC_LIGHT_SHADOW);
        arc_draw_mesh_tinted(m_bulb, arc_m4_trs_y(p, 0, arc_v3_make(0.2f, 0.2f, 0.2f)), 0xFFC070, 1, 2, 0);
    }
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(16, 1, 12)), 0xFFFFFF);
    box(-8, 0, -4.2f, 8, 3.4f, -4, w);                                                    /* back wall */
    box(1.2f, 3.4f, -4.2f, 6.4f, 3.6f, 3.0f, w); box(6.2f, 0, -4, 6.4f, 3.4f, 3, w);       /* the roof and side of the shaded part */
    for (int i = 0; i < 4; i++) box(-4.6f, 0, -4, -2.4f, 0.25f * (float)(4 - i), -3.6f + 0.4f * (float)i, w);   /* steps in the sun */
    arc_draw_mesh(m_col, arc_m4_trs_y(arc_v3_make(1.5f, 1.7f, -3.0f), 0, arc_v3_make(0.5f, 3.4f, 0.5f)), w);
    box(-1.9f, 0, -3.9f, -0.9f, 1.0f, -2.9f, 0xB87848); box(-0.8f, 0, -3.7f, 0.0f, 0.8f, -2.9f, 0x8C9C58); box(-1.7f, 1.0f, -3.8f, -1.0f, 1.7f, -3.1f, 0x5880B0);
    box(3.2f, 0, -2.6f, 4.0f, 0.8f, -1.8f, 0xB87848); box(4.9f, 0, -3.9f, 5.9f, 1.0f, -2.9f, 0x8C9C58);
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "O: ssao %s   F: %s falloff", MODE[G.ssao], G.real ? "real" : "gentle");
}
static void dump(arc_json *j) { arc_json_str_k(j, "ssao", MODE[G.ssao]); arc_json_bool_k(j, "real_falloff", G.real); }
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "ssao") && argc >= 1) { G.ssao = !strcmp(argv[0], "off") ? 0 : !strcmp(argv[0], "all") ? 1 : 2; post(); return true; }
    if (!strcmp(name, "falloff") && argc >= 1) { G.real = !strcmp(argv[0], "on"); return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC corner shading and lamps", .width = 960, .height = 540, .clear_color = 0x000000, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command };
}

/* ARC sample (0.10.44): linear light (arc_set_linear_light). Left row to right row: plain, rough metal, smooth metal and
   glazed balls under a low sun and two coloured lamps that overlap on the floor. L: linear light on / off, to compare:
   with it off the lamps burn out where they meet and the balls' dark sides start too early. Agent command: `lamps N`
   (0..2); ARC's own `linear on|off` switches the light. */
#include "../../include/arc.h"
#include <stdlib.h>
#include <string.h>

typedef struct { int lamps; } Game;
static Game G;
static arc_mesh m_floor, m_ball[5], m_bulb;
static arc_camera cam;

static void init(void) {
    static const uint32_t col[5] = { 0xD8D4CC, 0xC04838, 0xB8BCC4, 0xE0B050, 0x3878B8 };
    static const float metal[5] = { 0, 0, 1, 1, 0 }, rough[5] = { 1, 0.7f, 0.45f, 0.25f, 0.15f };
    m_floor = arc_mesh_plane(0x807A72, 16, 0x746E66); arc_mesh_set_name(m_floor, "floor");
    m_bulb = arc_mesh_sphere(0xFFFFFF, 12); arc_mesh_set_name(m_bulb, "bulb"); arc_mesh_set_cast_shadow(m_bulb, false);
    for (int i = 0; i < 5; i++) {
        m_ball[i] = arc_mesh_sphere(col[i], 48); arc_mesh_set_name(m_ball[i], "ball");
        arc_material m; memset(&m, 0, sizeof m); m.pbr = true; m.metallic = metal[i]; m.roughness = rough[i]; arc_mesh_set_material(m_ball[i], &m);
    }
    G.lamps = 2; arc_set_linear_light(true);
    cam = (arc_camera){ { 0, 3.4f, 7.6f }, { 0, 0.55f, 0 }, { 0, 1, 0 }, 0.75f, 0, 0.1f, 100 };
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 1.2f; p.bloom = 0.25f; p.fxaa = true; arc_set_post(&p);
    arc_set_shadows(arc_v3_make(0, 0, 0), 9, 2048); arc_set_shadow_softness(0.4f);
}
static void tick(void) { if (arc_key_pressed(ARC_KEY_L)) arc_set_linear_light(!arc_linear_light()); }
static void draw(float alpha) {
    (void)alpha;
    arc_set_camera(&cam); arc_set_sky_ex(0x5878A8, 0xB8C4D0, 0x4A4640);
    arc_set_light(arc_v3_make(-0.9f, 0.75f, 0.35f), 0xC8BCA8, 0x3C4450);
    static const uint32_t rgb[2] = { 0xFF7030, 0x3090FF };
    for (int i = 0; i < G.lamps; i++) {
        arc_v3 p = arc_v3_make(i ? 1.3f : -1.3f, 1.3f, 2.1f);
        arc_light_point(p, rgb[i], 1.6f, 4.5f);
        arc_draw_mesh_tinted(m_bulb, arc_m4_trs_y(p, 0, arc_v3_make(0.12f, 0.12f, 0.12f)), rgb[i], 1, 2, 0);
    }
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(24, 1, 24)), 0xFFFFFF);
    for (int i = 0; i < 5; i++) arc_draw_mesh(m_ball[i], arc_m4_trs_y(arc_v3_make(1.5f * (float)(i - 2), 0.65f, 0), 0, arc_v3_make(1.3f, 1.3f, 1.3f)), 0xFFFFFF);
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "L: linear light %s", arc_linear_light() ? "on" : "off");
}
static void dump(arc_json *j) { arc_json_int_k(j, "lamps", G.lamps); arc_json_bool_k(j, "linear", arc_linear_light()); }
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "lamps") && argc >= 1) { G.lamps = arc_clampi(atoi(argv[0]), 0, 2); return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC linear light", .width = 960, .height = 540, .clear_color = 0x000000, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command };
}

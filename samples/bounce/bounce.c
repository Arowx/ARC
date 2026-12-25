/* ARC sample (0.10.46): bounced light (arc_light_grid). A room lit only by the sun through a hole in the roof: the light on
   the floor and the red wall reaches the rest of the room, and the white ball that rolls about picks up the colours. Behind
   a wall 10 cm thick on the right is a closed room: it stays dark. SPACE or `grid on|off`: the grid, or the old flat ambient;
   P or `probes on|off`: show the probes. `lamp on|off`: a lamp in the closed room (bakes again); `ball X Z` puts the ball
   somewhere and stops it. */
#include "../../include/arc.h"
#include <stdlib.h>
#include <string.h>

typedef struct { bool grid, probes, lamp, want, stopped; float t; arc_v3 ball; int bakes; } Game;
static Game G;
static arc_mesh m_box, m_floor, m_ball;
static arc_light_grid grid;
static arc_camera cam;

static void init(void) {
    m_box = arc_mesh_cube(0xFFFFFF); m_floor = arc_mesh_plane(0xC8C0B4, 12, 0xA8A094); m_ball = arc_mesh_sphere(0xF0F0F0, 40);
    arc_mesh_set_name(m_box, "box"); arc_mesh_set_name(m_floor, "floor"); arc_mesh_set_name(m_ball, "ball");
    grid = arc_light_grid_create(&(arc_light_grid_desc){ .min = { -6, 0, -4 }, .max = { 6, 3.5f, 4 }, .spacing = 0.7f });
    G.grid = true; G.want = true; G.ball = arc_v3_make(-3, 0.45f, 1);
    arc_set_linear_light(true);
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 2.4f; p.fxaa = true; p.ssao = 0.4f; arc_set_post(&p);
    arc_set_shadows(arc_v3_make(0, 1, 0), 8, 2048); arc_set_shadow_softness(0.4f);
    cam = (arc_camera){ { 0.6f, 1.9f, 3.9f }, { 0.1f, 1.45f, -2 }, { 0, 1, 0 }, 1.35f, 0, 0.05f, 60 };
}
static void tick(void) {
    if (arc_key_pressed(ARC_KEY_SPACE)) G.grid = !G.grid;
    if (arc_key_pressed(ARC_KEY_P)) G.probes = !G.probes;
    if (!G.stopped) { G.t += arc_dt(); G.ball = arc_v3_make(-2.4f + 2.6f * sinf(G.t * 0.5f), 0.45f, 0.2f + 1.6f * cosf(G.t * 0.7f)); }
}
static void box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb) {
    arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), 0, arc_v3_make(x1 - x0, y1 - y0, z1 - z0)), rgb);
}
static void level(void *user) {   /* everything that stays put */
    (void)user;
    const uint32_t w = 0xE0DCD4;
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(12.6f, 1, 8.6f)), 0xFFFFFF);
    box(-6.3f, 0, -4.3f, -6, 3.5f, 4.3f, 0xC83828);                 /* left: red */
    box(6, 0, -4.3f, 6.3f, 3.5f, 4.3f, w); box(-6, 0, -4.3f, 6, 3.5f, -4, w); box(-6, 0, 4, 6, 3.5f, 4.3f, w);
    box(-6.3f, 3.5f, -4.3f, -4.6f, 3.8f, 4.3f, w); box(-1.6f, 3.5f, -4.3f, 6.3f, 3.8f, 4.3f, w);   /* the roof, round a hole */
    box(-4.6f, 3.5f, -4.3f, -1.6f, 3.8f, -1.5f, w); box(-4.6f, 3.5f, 1.5f, -1.6f, 3.8f, 4.3f, w);
    box(2, 0, -4, 2.1f, 3.5f, 4, w);                                /* the thin wall */
    box(-0.4f, 0, -2.6f, 0.4f, 1.1f, -1.8f, 0x3068B8); box(-5.2f, 0, -3.4f, -3.8f, 0.7f, -2.4f, 0x58A048);
    box(4, 0, -3, 4.8f, 1.2f, -2.2f, w);
    if (G.lamp) arc_draw_mesh_tinted(m_ball, arc_m4_trs_y(arc_v3_make(4, 2.7f, 0), 0, arc_v3_make(0.35f, 0.35f, 0.35f)), 0xFFC060, 1, 3, 0);
}
static void draw(float alpha) {
    (void)alpha;
    arc_set_camera(&cam); arc_set_sky_ex(0x5C88C8, 0xB8C8D8, 0x606060);
    arc_set_light(arc_v3_make(0.42f, 1, 0.12f), 0xFFF4E0, 0x50545C);
    if (G.lamp) arc_light_point_ex(arc_v3_make(4, 2.7f, 0), 0xFFC060, 1.2f, 6, ARC_LIGHT_SHADOW);
    if (G.want) { arc_light_grid_bake(grid, level, NULL); G.want = false; G.bakes++; }
    arc_set_light_grid(G.grid ? grid : (arc_light_grid){ 0 }, 1);
    level(NULL);
    arc_draw_mesh(m_ball, arc_m4_trs_y(G.ball, 0, arc_v3_make(0.9f, 0.9f, 0.9f)), 0xFFFFFF);
    if (G.probes) arc_draw_light_grid(grid, 0);
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "SPACE: %s   P: probes", G.grid ? "bounced light" : "flat ambient");
}
static void dump(arc_json *j) { arc_json_bool_k(j, "grid", G.grid); arc_json_bool_k(j, "ready", arc_light_grid_ready(grid)); arc_json_int_k(j, "bakes", G.bakes); arc_json_bool_k(j, "lamp", G.lamp); }
static bool command(const char *name, int argc, const char **argv) {
    bool on = argc >= 1 && !strcmp(argv[0], "on");
    if (!strcmp(name, "grid")) { G.grid = on; return true; }
    if (!strcmp(name, "probes")) { G.probes = on; return true; }
    if (!strcmp(name, "lamp")) { G.lamp = on; G.want = true; return true; }
    if (!strcmp(name, "ball") && argc >= 2) { G.ball = arc_v3_make((float)atof(argv[0]), 0.45f, (float)atof(argv[1])); G.stopped = true; return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC bounced light", .width = 960, .height = 540, .clear_color = 0x000000, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command };
}

/* ARC sample (0.10.45): what shiny things reflect (arc_set_environment_map). Balls from mirror-smooth to rough: metal in
   front, coloured plastic behind. SPACE or `mode N`: 0 the plain sky gradient, 1 a sky panorama (painted here in code; a
   game would load a .hdr or .jpg with arc_environment_load), 2 a room captured from the scene itself, its box set so the
   reflections line up with the walls. `ambient X`: how much of the ambient light comes from the map (0.8).
   `lamp on|off` changes the room's lamp and captures it again. */
#include "../../include/arc.h"
#include <stdlib.h>
#include <string.h>

typedef struct { int mode, captures; float ambient; bool lamp, want; } Game;
static Game G;
static arc_mesh m_floor, m_wall, m_metal[5], m_paint[5], m_lamp;
static arc_texture t_pano, t_sky, t_room;
static arc_camera cam;
enum { PW = 1024, PH = 512 };

static float hill(float a, float f, float p) { return 0.5f + 0.5f * sinf(a * f + p); }
static void paint_sky(uint8_t *px) {   /* a late afternoon: sun low on the left, hills all round */
    arc_v3 sun = arc_v3_norm(arc_v3_make(-0.75f, 0.35f, -0.55f));
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
        float a = ((float)x + 0.5f) / PW * 2 * ARC_PI - ARC_PI, b = ((float)y + 0.5f) / PH * ARC_PI;
        arc_v3 d = arc_v3_make(sinf(a) * sinf(b), cosf(b), -cosf(a) * sinf(b)); float c[3], s = arc_v3_dot(d, sun);
        float ridge = 0.04f + 0.05f * hill(a, 3, 0) + 0.04f * hill(a, 7, 1) + 0.02f * hill(a, 17, 2);
        float land = arc_clampf((ridge - d.y) * PH / ARC_PI + 0.5f, 0, 1);
        {
            float t = arc_clampf(d.y * 1.4f, 0, 1), g = powf(arc_clampf(s, 0, 1), 12) * 0.55f + (s > 0.996f ? 1.0f : 0);
            c[0] = 0.95f + (0.18f - 0.95f) * t + g; c[1] = 0.72f + (0.36f - 0.72f) * t + g * 0.8f; c[2] = 0.55f + (0.72f - 0.55f) * t + g * 0.5f;
        }
        if (land > 0) {   /* hills, then the plain in front of them */
            float t = arc_clampf(-d.y * 2, 0, 1), g[3] = { 0.42f - 0.10f * t, 0.36f - 0.10f * t, 0.26f - 0.08f * t };
            if (d.y > 0) { g[0] = 0.20f; g[1] = 0.24f; g[2] = 0.30f; }
            for (int k = 0; k < 3; k++) c[k] += (g[k] - c[k]) * land;
        }
        uint8_t *p = px + (y * PW + x) * 4; for (int k = 0; k < 3; k++) p[k] = (uint8_t)(arc_clampf(c[k], 0, 1) * 255.0f + 0.5f);
        p[3] = 255;
    }
}
static void init(void) {
    static uint8_t px[PW * PH * 4]; paint_sky(px);
    t_pano = arc_texture_create_ex(PW, PH, px, ARC_TEX_SMOOTH); t_sky = arc_environment_from_image(px, PW, PH, 256);
    m_floor = arc_mesh_plane(0x8A7F70, 8, 0x5E564C); m_wall = arc_mesh_cube(0xFFFFFF); m_lamp = arc_mesh_cube(0xFFFFFF);
    arc_mesh_set_name(m_floor, "floor"); arc_mesh_set_name(m_wall, "wall"); arc_mesh_set_name(m_lamp, "lamp");
    for (int i = 0; i < 5; i++) {
        static const uint32_t paint[5] = { 0xC03028, 0xD88020, 0x3A9040, 0x2868C0, 0x7838A0 };
        arc_material m; memset(&m, 0, sizeof m); m.pbr = true; m.roughness = (float)i * 0.2f;
        m_metal[i] = arc_mesh_sphere(0xE8E4DC, 48); m_paint[i] = arc_mesh_sphere(paint[i], 48);
        arc_mesh_set_material(m_paint[i], &m); m.metallic = 1; arc_mesh_set_material(m_metal[i], &m);
        arc_mesh_set_name(m_metal[i], "metal"); arc_mesh_set_name(m_paint[i], "paint");
    }
    G.mode = 2; G.ambient = 0.8f; G.lamp = true; G.want = true;
    arc_set_linear_light(true);
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 1.25f; p.bloom = 0.2f; p.fxaa = true; arc_set_post(&p);
    arc_set_shadows(arc_v3_make(0, 0, 0), 7, 2048); arc_set_shadow_softness(0.5f);
    cam = (arc_camera){ { 0, 1.75f, 4.8f }, { 0, 0.95f, -0.4f }, { 0, 1, 0 }, 0.85f, 0, 0.05f, 100 };
}
static void tick(void) { if (arc_key_pressed(ARC_KEY_SPACE)) G.mode = (G.mode + 1) % 3; }
static void room(void *user) {   /* everything but the balls: 10 x 4 x 10, open towards nothing */
    (void)user;
    static const uint32_t wc[4] = { 0xC86048, 0x4888B0, 0xD8D0C0, 0xB8B4A8 };
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(10, 1, 10)), 0xFFFFFF);
    arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make(-5.1f, 2, 0), 0, arc_v3_make(0.2f, 4, 10.4f)), wc[0]);
    arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make(5.1f, 2, 0), 0, arc_v3_make(0.2f, 4, 10.4f)), wc[1]);
    arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make(0, 2, -5.1f), 0, arc_v3_make(10.4f, 4, 0.2f)), wc[2]);
    arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make(0, 2, 5.1f), 0, arc_v3_make(10.4f, 4, 0.2f)), wc[3]);
    arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make(0, 4.1f, 0), 0, arc_v3_make(10.4f, 0.2f, 10.4f)), 0xE0DCD4);
    for (int i = -1; i <= 1; i++) {   /* windows of light in the ceiling, dark posts along the back wall */
        arc_draw_mesh_tinted(m_lamp, arc_m4_trs_y(arc_v3_make(2.6f * (float)i, 3.98f, 0.5f), 0, arc_v3_make(1.6f, 0.06f, 3)), G.lamp ? 0xFFF4DC : 0x303030, 1, G.lamp ? 1.0f : 0, 0);
        arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make(3.0f * (float)i, 1.4f, -4.7f), 0, arc_v3_make(0.35f, 2.8f, 0.35f)), 0x404048);
    }
}
static void draw(float alpha) {
    (void)alpha;
    arc_set_camera(&cam); arc_set_sky_ex(0x4C6C9C, 0xC8B8A8, 0x4A4238);
    bool in = G.mode == 2;
    if (in) arc_set_light(arc_v3_make(0.1f, 1, 0.15f), 0, G.lamp ? 0x8A8478 : 0x383838);
    else arc_set_light(arc_v3_make(-0.75f, 0.45f, -0.35f), 0xF0D8B8, 0x586070);
    if (in && G.lamp) for (int i = -1; i <= 1; i++) arc_light_spot_ex(arc_v3_make(2.6f * (float)i, 3.9f, 0.5f), arc_v3_make(0, -1, 0), 0xFFF0D8, 1.1f, 9, 0.5f, 1.25f, ARC_LIGHT_SHADOW);
    arc_environment e; memset(&e, 0, sizeof e); e.ambient = G.ambient;
    if (in) {
        e.center = arc_v3_make(0, 1.5f, 0); e.box_min = arc_v3_make(-5, 0, -5); e.box_max = arc_v3_make(5, 4, 5);
        if (G.want) { arc_set_environment_map(NULL); t_room = arc_environment_capture(t_room, e.center, 256, room, NULL); G.want = false; G.captures++; }
        e.map = t_room;
    } else e.map = t_sky;
    arc_set_environment_map(G.mode ? &e : NULL);
    if (in) room(NULL);
    else { if (G.mode == 1) arc_draw_sky_image(t_pano, 0); arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(10, 1, 10)), 0xFFFFFF); }
    for (int i = 0; i < 5; i++) {
        arc_draw_mesh(m_metal[i], arc_m4_trs_y(arc_v3_make(1.15f * (float)(i - 2), 0.5f, 0.6f), 0, arc_v3_make(1, 1, 1)), 0xFFFFFF);
        arc_draw_mesh(m_paint[i], arc_m4_trs_y(arc_v3_make(1.15f * (float)(i - 2), 0.5f, -1), 0, arc_v3_make(1, 1, 1)), 0xFFFFFF);
    }
    static const char *names[3] = { "gradient", "sky panorama", "captured room" };
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "SPACE: %s", names[G.mode]);
}
static void dump(arc_json *j) { arc_json_int_k(j, "mode", G.mode); arc_json_int_k(j, "captures", G.captures); arc_json_bool_k(j, "lamp", G.lamp); arc_json_num_k(j, "ambient", G.ambient); }
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "mode") && argc >= 1) { G.mode = arc_clampi(atoi(argv[0]), 0, 2); return true; }
    if (!strcmp(name, "ambient") && argc >= 1) { G.ambient = arc_clampf((float)atof(argv[0]), 0, 1); return true; }
    if (!strcmp(name, "lamp") && argc >= 1) { G.lamp = !strcmp(argv[0], "on"); G.want = true; return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC reflections", .width = 960, .height = 540, .clear_color = 0x000000, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command };
}

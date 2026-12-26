/* ARC sample (0.10.58): full-screen shaders. Six looks over one scene, each a small text file in assets/ with a void screen():
   a CRT over the HUD too, night vision, underwater, comic lines, a sonar ping, a broken signal. The monitor on the wall is a
   render target with a shader of its own. LEFT and RIGHT (or 1 to 6, 0 for none) choose; N lays the night vision under the CRT,
   to show two at once. Run it with --hot and save one of the files to see it change. Commands: `look NAME`, `both 0|1`,
   `still` (stops the camera), and ARC's own `shader sonar speed 10`. */
#include "../../include/arc.h"
#include <string.h>
#include <stdlib.h>

enum { NONE, CRT, NIGHT, UNDERWATER, COMIC, SONAR, GLITCH, COUNT };
static const char *const NAME[COUNT] = { "none", "crt", "night", "underwater", "comic", "sonar", "glitch" };
static arc_shader sh[COUNT], sh_camera, sh_glass;
static arc_mesh m_floor, m_box, m_ball, m_col, m_cone, m_screen;
static arc_texture monitor;
typedef struct { int look; bool both, still; float turn; } Game;
static Game G;

static const char *asset(const char *f) {   /* run from the repository, from build/ (ARC's tests), or from this sample's own folder */
    static const char *const base[] = { "samples/screens/assets/", "../samples/screens/assets/", "assets/" };
    for (int i = 0; i < 3; i++) if (arc_file_exists(arc_fmt("%s%s", base[i], f))) return arc_fmt("%s%s", base[i], f);
    return f;
}
static void set_look(int look) {
    G.look = look;
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 1.15f; p.fxaa = true; p.bloom = 0.4f; p.bloom_threshold = 1.2f;
    int n = 0; if (G.both && look == CRT) p.shaders[n++] = sh[NIGHT];
    if (look != NONE) p.shaders[n++] = sh[look];
    p.shaders_2d = look == CRT || look == GLITCH;   /* these two are the display's doing: the HUD goes through them too */
    arc_set_post(&p);
}
static void init(void) {
    for (int i = 1; i < COUNT; i++) sh[i] = arc_shader_load(asset(arc_fmt("%s.arcshader", NAME[i])));
    sh_camera = arc_shader_load(asset("camera.arcshader"));
    m_floor = arc_mesh_plane(0x6A6E78, 24, 0x5A5E68); m_box = arc_mesh_cube(0xFFFFFF); m_ball = arc_mesh_sphere(0xFFFFFF, 32); m_col = arc_mesh_cylinder(0xFFFFFF, 24); m_cone = arc_mesh_cone(0xFFFFFF, 24);
    m_screen = arc_mesh_plane(0xFFFFFF, 1, 0xFFFFFF);
    sh_glass = arc_shader_create("glass", "texture feed;\nvoid surface() { base = tex(feed, uv).rgb; unlit = 1; }");   /* the monitor glows by itself: a mesh's shader */
    monitor = arc_target_create(320, 200, true); arc_post q; memset(&q, 0, sizeof q); q.shaders[0] = sh_camera; arc_target_set_post(monitor, &q);
    arc_shader_set_texture(sh_glass, "feed", monitor); arc_mesh_set_shader(m_screen, sh_glass);
    arc_set_linear_light(true); arc_set_shadow_softness(0.3f);
    set_look(NONE);
}
static void tick(void) {
    if (!G.still) G.turn += arc_dt() * 0.12f;
    int l = G.look;
    if (arc_key_pressed(ARC_KEY_RIGHT)) l = (l + 1) % COUNT;
    if (arc_key_pressed(ARC_KEY_LEFT)) l = (l + COUNT - 1) % COUNT;
    for (int i = 0; i < COUNT; i++) if (arc_key_pressed((arc_key)('0' + i))) l = i;
    if (arc_key_pressed('N')) { G.both = !G.both; l = CRT; }
    if (l != G.look || arc_key_pressed('N')) set_look(l);
}
static void thing(arc_mesh m, float x, float y, float z, float turn, float sx, float sy, float sz, uint32_t rgb) { arc_draw_mesh(m, arc_m4_trs_y(arc_v3_make(x, y, z), turn, arc_v3_make(sx, sy, sz)), rgb); }
static void yard(void) {
    float t = (float)arc_time();
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(30, 1, 30)), 0xFFFFFF);
    thing(m_box, 0, 1.5f, -4.2f, 0, 9, 3, 0.4f, 0x9A6A50);                       /* the wall the monitor hangs on */
    static const float c[6][5] = { { -3.2f, -1.6f, 0.3f, 1.3f, 0 }, { -2.2f, -2.4f, 0.9f, 1.0f, 1 }, { 3.3f, -2.2f, -0.2f, 1.5f, 2 }, { 2.6f, 0.9f, 0.5f, 0.9f, 1 }, { -3.6f, 1.6f, 0.7f, 1.0f, 2 }, { 4.6f, 0.6f, 0.2f, 1.1f, 0 } };
    static const uint32_t rgb[3] = { 0xC87830, 0x4C7CA0, 0x70904C };
    for (int i = 0; i < 6; i++) thing(m_box, c[i][0], c[i][3] * 0.5f, c[i][1], c[i][2], c[i][3], c[i][3], c[i][3], rgb[(int)c[i][4]]);
    thing(m_ball, 0.9f, 0.55f, 0.2f, 0, 1.1f, 1.1f, 1.1f, 0xD04848);
    for (int i = 0; i < 3; i++) thing(m_cone, -1.6f + 0.9f * (float)i, 0.35f, 2.0f - 0.2f * (float)i, 0, 0.45f, 0.7f, 0.45f, 0xF08020);
    thing(m_col, -1.0f, 0.9f, -1.2f, 0, 0.3f, 1.8f, 0.3f, 0x808890);
    arc_draw_mesh(m_box, arc_m4_trs_y(arc_v3_make(-1.0f, 2.05f, -1.2f), t, arc_v3_make(0.5f, 0.5f, 0.5f)), 0xF0D060);
}
static void lights(void) {
    arc_set_sky_ex(0x141C30, 0x38425C, 0x20222A); arc_set_light(arc_v3_make(0.5f, 0.75f, 0.45f), 0x9098B0, 0x343C50);
    arc_set_shadows(arc_v3_make(0, 0.8f, -0.5f), 7, 2048);
}
static void draw(float alpha) {
    (void)alpha;
    arc_camera cam = { { 6.4f * sinf(0.45f * sinf(G.turn * 3) + 0.25f), 2.6f, 6.4f * cosf(0.45f * sinf(G.turn * 3) + 0.25f) }, { 0, 1.0f, -0.8f }, { 0, 1, 0 }, 0.85f, 0, 0.05f, 60 };
    lights();
    arc_light_point(arc_v3_make(-3.0f, 2.4f, -2.6f), 0xFFB060, 2.4f, 5.5f); arc_light_point(arc_v3_make(3.6f, 2.2f, -1.0f), 0x60A0FF, 1.8f, 5);
    arc_target_begin(monitor, true, 0xFF20283C);
    arc_set_camera(&(arc_camera){ { -4.4f, 3.4f, 4.2f }, { 0.6f, 0.3f, -1 }, { 0, 1, 0 }, 1.0f, 0, 0.05f, 60 }); yard();
    arc_draw_text(8, 8, 2, 0xFFFFFF, "CAM 2"); arc_draw_text(8, 180, 1, 0xFFFFFF, arc_fmt("REC %06.2f", arc_time()));
    arc_target_end();
    arc_set_camera(&cam); yard();
    thing(m_box, 0.9f, 1.75f, -3.96f, 0, 2.5f, 1.65f, 0.12f, 0x20242C);
    arc_draw_mesh(m_screen, arc_m4_chain(3, arc_m4_translate(arc_v3_make(0.9f, 1.75f, -3.88f)), arc_m4_rotate(arc_v3_make(1, 0, 0), 1.5707963f), arc_m4_scale(arc_v3_make(2.3f, 1, 1.44f))), 0xFFFFFF);
    arc_draw_text(16, 14, 3, 0xFFFFFF, arc_fmt("%d  %s%s", G.look, NAME[G.look], G.both && G.look == CRT ? " + night" : ""));
    arc_draw_text(16, (float)arc_height() - 30, 2, 0xD0D8E0, "LEFT / RIGHT or 0-6: look   N: two at once");
}
static void dump(arc_json *j) {
    int ok = 0; for (int i = 1; i < COUNT; i++) ok += sh[i].id && !arc_shader_error(sh[i]);
    arc_json_num_k(j, "shaders_ok", ok); arc_json_str_k(j, "look", NAME[G.look]); arc_json_bool_k(j, "both", G.both);
}
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "look") && argc >= 1) { for (int i = 0; i < COUNT; i++) if (!strcmp(argv[0], NAME[i]) || atoi(argv[0]) == i + (i == 0 ? 99 : 0)) { set_look(i); return true; } return false; }
    if (!strcmp(name, "both") && argc >= 1) { G.both = atoi(argv[0]) != 0; set_look(G.look); return true; }
    if (!strcmp(name, "still")) { G.still = true; return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC full-screen shaders", .width = 1120, .height = 630, .clear_color = 0x101418, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command,
                      .command_list = "look none|look crt|look night|look underwater|look comic|look sonar|look glitch|both 0 or 1|still" };
}

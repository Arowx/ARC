/* ARC sample (0.10.52): custom shaders. Eight looks, each a small text file in assets/: lava, a force field, cartoon light,
   a flag in the wind, something burning away, hammered gold, a gem, and grass. Run it with --hot and save one of the files
   to see it change. SPACE hits the force field. Commands: `hit`, `melt 0..1` (stops it moving), `plain 0|1`, and ARC's own
   `shader` (list), `shader lava speed 2`, `shader check FILE`. */
#include "../../include/arc.h"
#include <string.h>
#include <stdlib.h>

enum { LAVA, SHIELD, TOON, FLAG, MELT, GOLD, CRYSTAL, GRASS, COUNT };
static const char *const NAME[COUNT] = { "lava", "shield", "toon", "flag", "melt", "gold", "crystal", "grass" };
static arc_shader sh[COUNT];
static arc_mesh m_floor, m_col, m_ball, m_core, m_knot, m_flag, m_pole, m_gem, m_grass, m_urn, m_crate;
typedef struct { float hit; float melt; bool plain; } Game;
static Game G = { 9, -1, false };

static const char *asset(const char *f) {   /* run from the repository, from build/ (ARC's tests), or from this sample's own folder */
    static const char *const base[] = { "samples/looks/assets/", "../samples/looks/assets/", "assets/" };
    for (int i = 0; i < 3; i++) if (arc_file_exists(arc_fmt("%s%s", base[i], f))) return arc_fmt("%s%s", base[i], f);
    return f;
}
static arc_mesh make_flag(void) {
    enum { W = 32, H = 8 }; static arc_vertex v[(W + 1) * (H + 1)]; static uint32_t ix[W * H * 6]; int n = 0;
    for (int y = 0; y <= H; y++) for (int x = 0; x <= W; x++) { arc_vertex *q = &v[y * (W + 1) + x]; memset(q, 0, sizeof *q); q->u = (float)x / W; q->v = 1 - (float)y / H; q->px = q->u * 1.2f; q->py = (float)y / H * 0.75f; q->nz = 1; q->color = 0xFFFFFFFF; }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t a = (uint32_t)(y * (W + 1) + x), b = a + W + 1; ix[n++] = a; ix[n++] = a + 1; ix[n++] = b + 1; ix[n++] = a; ix[n++] = b + 1; ix[n++] = b; }
    arc_mesh m = arc_mesh_create(v, (W + 1) * (H + 1), ix, n); arc_mesh_set_double_sided(m, true); return m;
}
static arc_mesh make_grass(void) {   /* a tuft: nine blades */
    arc_mesh_builder *b = arc_mb_begin(); arc_rng r; arc_rng_seed(&r, 3, 1); arc_mb_color(b, 0xFFFFFF);
    for (int i = 0; i < 9; i++) {
        float a = arc_rng_float(&r) * 6.283f, d = arc_rng_float(&r) * 0.16f, h = 0.45f + arc_rng_float(&r) * 0.5f, w = 0.03f, lx = (arc_rng_float(&r) - 0.5f) * 0.35f, lz = (arc_rng_float(&r) - 0.5f) * 0.35f;
        arc_v3 o = arc_v3_make(cosf(a) * d, 0, sinf(a) * d), s = arc_v3_make(cosf(a * 3) * w, 0, sinf(a * 3) * w), mid = arc_v3_add(o, arc_v3_make(lx * 0.4f, h * 0.55f, lz * 0.4f)), tip = arc_v3_add(o, arc_v3_make(lx, h, lz));
        arc_mb_quad(b, arc_v3_sub(o, s), arc_v3_add(o, s), arc_v3_madd(mid, s, 0.8f), arc_v3_madd(mid, s, -0.8f)); arc_mb_tri(b, arc_v3_madd(mid, s, -0.8f), arc_v3_madd(mid, s, 0.8f), tip);
    }
    arc_mesh m = arc_mb_finish(b, 0, 0); arc_mesh_set_double_sided(m, true); return m;
}
static void init(void) {
    for (int i = 0; i < COUNT; i++) sh[i] = arc_shader_load(asset(arc_fmt("%s.arcshader", NAME[i])));
    m_floor = arc_mesh_plane(0x5C5A62, 24, 0x54525A); m_col = arc_mesh_cylinder(0xA8A098, 32); m_ball = arc_mesh_sphere(0xFFFFFF, 48); m_core = arc_mesh_sphere(0xD0D4DC, 32); m_crate = arc_mesh_cube(0xB88850); arc_mesh_set_double_sided(m_crate, true); m_pole = arc_mesh_cylinder(0xC8C8C8, 12);
    arc_mesh_builder *b = arc_mb_begin(); arc_mb_color(b, 0xE86048);
    arc_v2 pawn[] = { { 0.30f, 0 }, { 0.32f, 0.08f }, { 0.16f, 0.2f }, { 0.12f, 0.45f }, { 0.22f, 0.52f }, { 0.12f, 0.56f }, { 0.23f, 0.7f }, { 0.23f, 0.82f }, { 0.12f, 0.95f }, { 0, 0.98f } };
    arc_mb_lathe(b, pawn, 10, 32, true); m_knot = arc_mb_finish(b, 50, 0);
    b = arc_mb_begin(); arc_mb_color(b, 0xFFFFFF); arc_v2 urn[] = { { 0.22f, 0 }, { 0.16f, 0.08f }, { 0.36f, 0.4f }, { 0.34f, 0.62f }, { 0.18f, 0.8f }, { 0.26f, 0.92f }, { 0.22f, 0.92f } };
    arc_mb_lathe(b, urn, 7, 40, true); m_urn = arc_mb_finish(b, 60, 0);
    b = arc_mb_begin(); arc_mb_color(b, 0xFFFFFF); arc_v2 gem[] = { { 0, 0 }, { 0.36f, 0.45f }, { 0.3f, 0.68f }, { 0, 0.82f } }; arc_mb_lathe(b, gem, 4, 7, false); m_gem = arc_mb_finish(b, 0, 0);
    m_flag = make_flag(); m_grass = make_grass();
    arc_mesh_set_shader(m_flag, sh[FLAG]); arc_mesh_set_shader(m_grass, sh[GRASS]); arc_mesh_set_shader(m_urn, sh[GOLD]); arc_mesh_set_shader(m_gem, sh[CRYSTAL]);
    arc_set_linear_light(true); arc_set_shadows(arc_v3_make(0, 0.8f, 0), 5.5f, 2048); arc_set_shadow_softness(0.3f);
    arc_post p; memset(&p, 0, sizeof p); p.tonemap = true; p.exposure = 1.1f; p.fxaa = true; p.bloom = 0.6f; p.bloom_threshold = 1.1f; arc_set_post(&p);
}
static void tick(void) {
    G.hit += arc_dt(); if (arc_key_pressed(ARC_KEY_SPACE)) G.hit = 0;
}
static arc_v3 spot(int i) { return i < 4 ? arc_v3_make((float)i * 1.75f - 2.625f, 1.15f, -1.0f) : arc_v3_make((float)(i - 4) * 1.75f - 2.625f, 0.4f, 1.0f); }
static void one(arc_mesh m, arc_m4 at, int k, uint32_t tint, float a, float b) {   /* a shader for this draw alone, with its numbers */
    arc_mesh_style s; memset(&s, 0, sizeof s); s.tint = tint; if (!G.plain) s.shader = sh[k]; s.shader_args[0] = a; s.shader_args[1] = b; arc_draw_mesh_styled(m, at, &s);
}
static void draw(float alpha) {
    (void)alpha; float t = (float)arc_time();
    arc_set_camera(&(arc_camera){ { 0, 3.0f, 6.2f }, { 0, 1.02f, 0 }, { 0, 1, 0 }, 0.72f, 0, 0.05f, 60 });
    arc_set_sky_ex(0x28324C, 0x7C8CA8, 0x303038); arc_set_light(arc_v3_make(0.45f, 0.8f, 0.5f), 0xFFF0DC, 0x5C6A84);
    arc_draw_mesh(m_floor, arc_m4_scale(arc_v3_make(24, 1, 24)), 0xFFFFFF);
    for (int i = 0; i < COUNT; i++) if (i != GRASS) { arc_v3 p = spot(i); arc_draw_mesh(m_col, arc_m4_trs_y(arc_v3_make(p.x, p.y * 0.5f, p.z), 0, arc_v3_make(1.05f, p.y, 1.05f)), 0xFFFFFF); }
    arc_v3 p = spot(LAVA); one(m_ball, arc_m4_trs_y(arc_v3_make(p.x, p.y + 0.47f, p.z), t * 0.2f, arc_v3_make(0.95f, 0.95f, 0.95f)), LAVA, 0, 0, 0);
    p = spot(SHIELD); arc_draw_mesh(m_core, arc_m4_trs_y(arc_v3_make(p.x, p.y + 0.5f, p.z), t, arc_v3_make(0.5f, 0.5f, 0.5f)), 0xFFFFFF); one(m_ball, arc_m4_trs_y(arc_v3_make(p.x, p.y + 0.52f, p.z), 0, arc_v3_make(1.05f, 1.05f, 1.05f)), SHIELD, 0, G.hit, G.hit < 1 ? 1.0f : 0.0f);
    p = spot(TOON); one(m_knot, arc_m4_trs_y(p, 0, arc_v3_make(1.15f, 1.15f, 1.15f)), TOON, 0, 0, 0);
    p = spot(FLAG); arc_draw_mesh(m_pole, arc_m4_trs_y(arc_v3_make(p.x - 0.5f, p.y + 0.6f, p.z), 0, arc_v3_make(0.05f, 1.2f, 0.05f)), 0xFFFFFF); arc_draw_mesh(m_flag, arc_m4_translate(arc_v3_make(p.x - 0.48f, p.y + 0.42f, p.z)), 0xFFFFFF);
    p = spot(MELT); one(m_crate, arc_m4_trs_y(arc_v3_make(p.x, p.y + 0.45f, p.z), 0.5f, arc_v3_make(0.8f, 0.9f, 0.8f)), MELT, 0, G.melt >= 0 ? G.melt : 0.5f - 0.5f * cosf(t * 0.8f), 0);
    p = spot(GOLD); arc_draw_mesh(m_urn, arc_m4_trs_y(p, t * 0.3f, arc_v3_make(1.15f, 1.15f, 1.15f)), 0xFFFFFF);
    p = spot(CRYSTAL); arc_draw_mesh(m_gem, arc_m4_trs_y(p, t * 0.5f, arc_v3_make(1.2f, 1.2f, 1.2f)), 0xFFFFFF);
    p = spot(GRASS); arc_rng r; arc_rng_seed(&r, 9, 1);
    for (int i = 0; i < 160; i++) { float a = arc_rng_float(&r) * 6.283f, d = sqrtf(arc_rng_float(&r)) * 0.9f, s = 0.6f + 0.5f * arc_rng_float(&r); arc_draw_mesh(m_grass, arc_m4_trs_y(arc_v3_make(p.x + cosf(a) * d, 0, p.z + sinf(a) * d), a * 5, arc_v3_make(s, s, s)), 0xFFFFFF); }
    arc_draw_text(10, 10, 2, 0xFFFFFF, "SPACE: hit the force field");
}
static void dump(arc_json *j) { int ok = 0; for (int i = 0; i < COUNT; i++) ok += sh[i].id && !arc_shader_error(sh[i]); arc_json_num_k(j, "shaders_ok", ok); arc_json_num_k(j, "hit", G.hit); }
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "hit")) { G.hit = 0; return true; }
    if (!strcmp(name, "melt") && argc >= 1) { G.melt = (float)atof(argv[0]); return true; }
    if (!strcmp(name, "plain") && argc >= 1) { G.plain = atoi(argv[0]) != 0; return true; }
    return false;
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC custom shaders", .width = 1120, .height = 630, .clear_color = 0x202020, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command };
}

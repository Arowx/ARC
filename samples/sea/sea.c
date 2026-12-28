/* ARC sample (0.10.82): rivers and the sea. 1 island, 2 valley, 3 mountains, 4 basin; N the next seed. WASD, the mouse (click first, ESC lets go) and Shift: fly.
   E / Q more / less wind (the waves follow), B throws a crate, a barrel or a log into the water ahead, T the time of day, F follows something down a river.
   Commands: `land 1..4 SEED`, `at X Y Z`, `look YAW PITCH`, `hour H`, `wind MPS`, `drop N`, `river STREAM SHARE HEIGHT` (stand over it, looking down it), `plants 0|1`. */
#include "../../include/arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIZE 400.0f
#define REACH 45.0f
#define THINGS 48
static arc_terrain ter; static arc_flora flora; static arc_river rivers; static arc_texture shore; static arc_physics phys; static arc_water sea; static arc_mesh boat, crate, barrel, logm;
static struct { int body, kind; } thing[THINGS]; static int things, kind = 1, follow = -1; static uint32_t seed = 1; static bool plants = true, grab; static float wind = 6, yaw, pitch; static arc_v3 pos, was;
static arc_day day = { .hour = 10, .clouds = 0.35f, .fog = 0.0008f, .ambient = 1.25f };

/* a small decked boat, 4.4 m long: rings from stern to bow, keel, chine and gunwale, a deck between the gunwales and a cabin */
static arc_mesh make_boat(void) {
    static const float RING[7][4] = { { -2.2f, 0.70f, 0.55f, 0.10f }, { -1.4f, 0.86f, 0.52f, -0.02f }, { -0.5f, 0.92f, 0.52f, -0.08f }, { 0.5f, 0.86f, 0.56f, -0.08f }, { 1.3f, 0.62f, 0.64f, -0.02f }, { 1.9f, 0.30f, 0.74f, 0.10f }, { 2.3f, 0.02f, 0.84f, 0.34f } };   /* z, half width, gunwale, keel */
    arc_vertex v[400]; uint32_t ix[400]; int n = 0; memset(v, 0, sizeof v);
#define P(X, Y, Z, C) do { v[n].px = (X); v[n].py = (Y) - 0.35f; v[n].pz = (Z); v[n].color = arc_vcol(C); ix[n] = (uint32_t)n; n++; } while (0)
#define QUAD(a, b, c, d, C) do { P((a).x, (a).y, (a).z, C); P((b).x, (b).y, (b).z, C); P((c).x, (c).y, (c).z, C); P((a).x, (a).y, (a).z, C); P((c).x, (c).y, (c).z, C); P((d).x, (d).y, (d).z, C); } while (0)
    for (int i = 0; i < 6; i++) for (int s = -1; s <= 1; s += 2) {
        const float *a = RING[i], *b = RING[i + 1]; float k = (float)s; arc_v3 g0 = { a[1] * k, a[2], a[0] }, g1 = { b[1] * k, b[2], b[0] }, c0 = { a[1] * k * 0.72f, a[3] + 0.18f, a[0] }, c1 = { b[1] * k * 0.72f, b[3] + 0.18f, b[0] }, k0 = { 0, a[3], a[0] }, k1 = { 0, b[3], b[0] }, d0 = { 0, a[2] - 0.06f, a[0] }, d1 = { 0, b[2] - 0.06f, b[0] };
        if (s > 0) { QUAD(g0, g1, c1, c0, 0xE8E4DA); QUAD(c0, c1, k1, k0, 0xA83828); QUAD(d0, d1, g1, g0, 0x9C7448); } else { QUAD(g1, g0, c0, c1, 0xE8E4DA); QUAD(c1, c0, k0, k1, 0xA83828); QUAD(d1, d0, g0, g1, 0x9C7448); }
    }
    { const float *a = RING[0]; arc_v3 l = { -a[1], a[2], a[0] }, r = { a[1], a[2], a[0] }, c = { a[1] * 0.72f, a[3] + 0.18f, a[0] }, d = { -a[1] * 0.72f, a[3] + 0.18f, a[0] }; QUAD(l, r, c, d, 0xE8E4DA); }
    { float x = 0.48f, y0 = 0.4f, y1 = 1.25f, z0 = -1.2f, z1 = 0.1f; arc_v3 q[8]; for (int i = 0; i < 8; i++) q[i] = arc_v3_make(i & 1 ? x : -x, i & 4 ? y1 : y0, i & 2 ? z1 : z0); QUAD(q[4], q[5], q[1], q[0], 0xF2EEE4); QUAD(q[7], q[6], q[2], q[3], 0x35566E); QUAD(q[6], q[4], q[0], q[2], 0xF2EEE4); QUAD(q[5], q[7], q[3], q[1], 0xF2EEE4); QUAD(q[6], q[7], q[5], q[4], 0x2E6E8C); }
    for (int i = 0; i + 2 < n; i += 3) { arc_v3 a = { v[i].px, v[i].py, v[i].pz }, b = { v[i + 1].px, v[i + 1].py, v[i + 1].pz }, c = { v[i + 2].px, v[i + 2].py, v[i + 2].pz }, m = arc_v3_norm(arc_v3_cross(arc_v3_sub(b, a), arc_v3_sub(c, a))); for (int k = 0; k < 3; k++) { v[i + k].nx = m.x; v[i + k].ny = m.y; v[i + k].nz = m.z; } }
    arc_mesh m = arc_mesh_create(v, n, ix, n); arc_mesh_set_double_sided(m, true); return m;
}
static void drop(int what, arc_v3 at) {
    if (things == THINGS) { arc_physics_remove(phys, thing[0].body); memmove(thing, thing + 1, sizeof thing[0] * (THINGS - 1)); things--; if (follow >= 0) follow--; }
    arc_body_desc d = { .pos = at, .friction = 0.4f }; float s = 0.7071f;
    if (what == 0) { d.shape = ARC_SHAPE_BOX; d.size = arc_v3_make(0.85f, 0.42f, 2.2f); d.mass = 1900; } else if (what == 1) { d.shape = ARC_SHAPE_BOX; d.size = arc_v3_make(0.5f, 0.5f, 0.5f); d.mass = 420; } else if (what == 2) { d.shape = ARC_SHAPE_CAPSULE; d.size = arc_v3_make(0.35f, 0.25f, 0); d.mass = 130; } else { d.shape = ARC_SHAPE_CAPSULE; d.size = arc_v3_make(0.25f, 1.4f, 0); d.mass = 380; d.rot = (arc_quat){ 0, 0, s, s }; }
    int b = arc_physics_add(phys, &d); if (b) { thing[things].body = b; thing[things].kind = what; things++; }
}
static void stand(int stream, float share, float up) {   /* over a river, looking down it */
    static arc_v3 p[4096]; int n = arc_mini(arc_river_points(rivers, stream, p, NULL, 4096), 4096); if (n < 12) return;
    int i = arc_clampi((int)(share * (float)n), 0, n - 10); arc_v3 d = arc_v3_sub(p[i + 9], p[i]); pos = was = arc_v3_make(p[i].x, p[i].y + up, p[i].z); yaw = atan2f(d.x, d.z); pitch = atan2f(d.y - up * 0.6f, arc_v2_len(arc_v2_make(d.x, d.z)));
}
static void make(void) {
    static const arc_land_kind LAND[4] = { ARC_LAND_ISLAND, ARC_LAND_VALLEY, ARC_LAND_MOUNTAINS, ARC_LAND_BASIN }; static const arc_flora_kind GROWS[4] = { ARC_FLORA_TROPICAL, ARC_FLORA_PINEWOOD, ARC_FLORA_PINEWOOD, ARC_FLORA_WOODLAND };
    arc_flora_destroy(flora); arc_river_destroy(rivers); arc_terrain_destroy(ter); arc_physics_destroy(phys); flora.id = 0; things = 0; follow = -1;
    ter = arc_land_create(&(arc_land_desc){ .kind = LAND[kind - 1], .seed = seed, .size = SIZE });
    rivers = arc_river_create(ter, &(arc_river_desc){ .streams = 5 });
    if (plants) flora = arc_flora_create(ter, &(arc_flora_desc){ .kind = GROWS[kind - 1], .seed = seed, .water = kind != 3 });
    shore = arc_water_shore_bake_terrain(ter, 0, 256, kind == 1 ? REACH : 12, shore);
    sea = arc_water_default(); bool isle = kind == 1; sea.deep = 2.7f;   /* as deep as the made land's sea bed: no edge where the ground ends */
     sea.x0 = sea.z0 = isle ? -3000.0f : -SIZE / 2; sea.x1 = sea.z1 = -sea.x0; sea.shallow_rgb = isle ? 0x4CC8B8 : 0x5AAA98; sea.deep_rgb = isle ? 0x0E4664 : 0x1C5560; sea.clarity = 0.85f; sea.mid_rgb = isle ? 0x2A9CA8 : 0x3A8088; sea.mid_depth = 1.2f; sea.foam_width = 0.5f; sea.wave_scale = 0.7f; sea.wave_dir_x = 0.35f; sea.wave_dir_z = 1;
    sea.shore_sdf = shore; sea.shore_reach = isle ? REACH : 12; sea.shore_x0 = sea.shore_z0 = -SIZE / 2; sea.shore_x1 = sea.shore_z1 = SIZE / 2; sea.swell_length = isle ? 26.0f : 9.0f;
    phys = arc_physics_create(NULL);
    { int n = 129; float c = SIZE / (float)(n - 1); arc_v3 *t = (arc_v3 *)malloc(sizeof(arc_v3) * (size_t)((n - 1) * (n - 1) * 6)); int k = 0;   /* the ground, a little coarser */
      if (t) { for (int z = 0; z + 1 < n; z++) for (int x = 0; x + 1 < n; x++) { arc_v3 q[4]; for (int i = 0; i < 4; i++) { q[i].x = -SIZE / 2 + (float)(x + (i & 1)) * c; q[i].z = -SIZE / 2 + (float)(z + (i >> 1)) * c; q[i].y = arc_terrain_height(ter, q[i].x, q[i].z); } t[k++] = q[0]; t[k++] = q[2]; t[k++] = q[1]; t[k++] = q[1]; t[k++] = q[2]; t[k++] = q[3]; } arc_physics_add_triangles(phys, t, k); free(t); } }
    float z = -150; if (isle) while (z < 0 && arc_terrain_height(ter, 0, z) < -4) z += 2;
    pos = was = isle ? arc_v3_make(-6, 4, z - 34) : arc_v3_make(0, arc_terrain_height(ter, 0, -150) + 30, -170); yaw = isle ? 0.15f : 0; pitch = isle ? -0.05f : -0.25f;
    if (isle) for (int i = 0; i < 7; i++) drop(i % 4, arc_v3_make((float)(i % 4) * 7 - 11, 1, z - 14 - (float)(i / 4) * 9 - (float)(i % 3) * 2));
}
static void init(void) {
    arc_set_linear_light(true); arc_set_shadow_softness(1.2f); boat = make_boat(); crate = arc_mesh_cube(0xB08450); barrel = arc_mesh_cylinder(0x3C6E9C, 16); logm = arc_mesh_cylinder(0x6A4A30, 12); make();
}
static void set_wind(float v) { wind = arc_clampf(v, 0, 25); }
static void tick(void) {
    float dt = arc_dt(); was = pos; for (int i = 0; i < 4; i++) if (arc_key_pressed((arc_key)(ARC_KEY_1 + i))) { kind = i + 1; make(); }
    if (arc_key_pressed(ARC_KEY_N)) { seed++; make(); }
    if (arc_key_down(ARC_KEY_E)) set_wind(wind + 4 * dt);
    if (arc_key_down(ARC_KEY_Q)) set_wind(wind - 4 * dt);
    if (arc_key_down(ARC_KEY_T)) day.hour = fmodf(day.hour + 3 * dt, 24);
    if (arc_key_pressed(ARC_MOUSE_LEFT)) grab = true;
    if (arc_key_pressed(ARC_KEY_ESCAPE)) grab = false;
    arc_mouse_capture(grab); if (arc_mouse_captured()) { arc_v2 m = arc_mouse_delta(); yaw -= m.x * 0.0025f; pitch = arc_clampf(pitch - m.y * 0.0025f, -1.5f, 1.5f); }
    arc_set_wind(70, wind); arc_water_wind(&sea, kind == 1 ? wind : wind * 0.3f); if (kind != 1) sea.whitecaps = 0;   /* a lake: small waves */
    static int next; if (arc_key_pressed(ARC_KEY_B)) drop(1 + next++ % 3, arc_v3_add(pos, arc_v3_make(sinf(yaw) * 5, 0, cosf(yaw) * 5)));
    if (arc_key_pressed(ARC_KEY_F)) { if (follow >= 0) follow = -1; else if (arc_river_streams(rivers)) { arc_v3 p; if (arc_river_points(rivers, 0, &p, NULL, 1)) { drop(2, arc_v3_make(p.x, p.y + 0.5f, p.z)); follow = things - 1; } } }
    arc_physics_float(phys, &sea, rivers); arc_physics_step(phys, dt);
    float go = (arc_key_down(ARC_KEY_W) ? 1.0f : 0) - (arc_key_down(ARC_KEY_S) ? 1.0f : 0), sd = (arc_key_down(ARC_KEY_D) ? 1.0f : 0) - (arc_key_down(ARC_KEY_A) ? 1.0f : 0), v = (arc_key_down(ARC_KEY_SHIFT) ? 40.0f : 12.0f) * dt;
    pos.x += (sinf(yaw) * go * cosf(pitch) - cosf(yaw) * sd) * v; pos.z += (cosf(yaw) * go * cosf(pitch) + sinf(yaw) * sd) * v; pos.y += sinf(pitch) * go * v;
    if (follow >= 0) { arc_v3 b = arc_physics_pos(phys, thing[follow].body), f = arc_physics_vel(phys, thing[follow].body); float l = sqrtf(f.x * f.x + f.z * f.z); if (l > 0.5f) yaw += arc_wrap_angle(atan2f(f.x, f.z) - yaw) * 1.5f * dt; arc_v3 to = arc_v3_make(b.x - sinf(yaw) * 5, b.y + 2.4f, b.z - cosf(yaw) * 5); pos = arc_v3_lerp(pos, to, arc_minf(4 * dt, 1)); pitch = -0.35f; }
    arc_water_spot q; float g = arc_terrain_height(ter, pos.x, pos.z) + 0.8f; if (kind != 3 && arc_water_at(&sea, pos.x, pos.z, &q)) g = arc_maxf(g, q.y + 0.7f); pos.y = arc_maxf(pos.y, g);
}
static void draw(float alpha) {
    arc_v2 m = arc_mouse_pending(); float yw = yaw - m.x * 0.0025f, pt = arc_clampf(pitch - m.y * 0.0025f, -1.5f, 1.5f);
    arc_v3 eye = arc_v3_lerp(was, pos, alpha), f = arc_v3_make(sinf(yw) * cosf(pt), sinf(pt), cosf(yw) * cosf(pt));
    arc_camera cam = { eye, arc_v3_add(eye, f), { 0, 1, 0 }, 1.0f, 0, 0.15f, 1500 }; arc_set_camera(&cam);
    arc_set_shadow_cascades(3, 160); arc_set_shadows(pos, 60, 2048); day.clouds = arc_clampf(0.25f + wind * 0.035f, 0, 1); arc_set_day(&day);
    arc_set_post(&(arc_post){ .bloom = 0.3f, .bloom_threshold = 1.0f, .tonemap = true, .exposure = 1.3f, .fxaa = true, .ssao = 0.6f, .ssao_ambient = true });
    arc_terrain_draw(ter, 0xFFFFFF); arc_flora_draw(flora); arc_river_draw(rivers);
    for (int i = 0; i < things; i++) { static const arc_v3 AS[4] = { { 1, 1, 1 }, { 1, 1, 1 }, { 0.7f, 1.2f, 0.7f }, { 0.5f, 3.3f, 0.5f } }; int k = thing[i].kind; arc_draw_mesh(k == 0 ? boat : k == 1 ? crate : k == 2 ? barrel : logm, arc_m4_mul(arc_physics_matrix(phys, thing[i].body), arc_m4_scale(AS[k])), 0xFFFFFF); }
    if (kind != 3) arc_draw_water(&sea);
    char t[160]; snprintf(t, sizeof t, "wind %.0f m/s   waves %.1f m   %d streams   %d afloat", (double)wind, (double)(kind == 3 ? 0 : sea.swell), arc_river_streams(rivers), things); arc_draw_text(12, 10, 2, 0xFFFFFF, t);
}
static bool command(const char *name, int argc, const char **argv) {
    float a = argc > 0 ? (float)atof(argv[0]) : 0, b = argc > 1 ? (float)atof(argv[1]) : 0, c = argc > 2 ? (float)atof(argv[2]) : 0;
    if (!strcmp(name, "land")) { kind = arc_clampi((int)a, 1, 4); if (argc > 1) seed = (uint32_t)b; make(); return true; }
    if (!strcmp(name, "at")) { was = pos = arc_v3_make(a, b, c); return true; }
    if (!strcmp(name, "look")) { yaw = a; pitch = b; return true; }
    if (!strcmp(name, "hour")) { day.hour = a; return true; }
    if (!strcmp(name, "wind")) { set_wind(a); return true; }
    if (!strcmp(name, "drop")) { for (int i = 0; i < (int)a; i++) drop(i % 4, arc_v3_make(pos.x + sinf(yaw) * 14 + (float)(i % 4) * 4 - 6, pos.y + 1 + (float)(i / 4) * 2, pos.z + cosf(yaw) * 14)); return true; }
    if (!strcmp(name, "river")) { stand((int)a, b, argc > 2 ? c : 4); return true; }
    if (!strcmp(name, "float")) { static arc_v3 p[4096]; int n = arc_mini(arc_river_points(rivers, (int)a, p, NULL, 4096), 4096); if (n > 0) { int i = arc_clampi((int)(b * (float)n), 0, n - 1); drop(2, arc_v3_make(p[i].x, p[i].y + 0.3f, p[i].z)); follow = things - 1; } return true; }
    if (!strcmp(name, "plants")) { plants = a > 0; make(); return true; }
    return false;
}
static void dump(arc_json *j) {
    arc_v3 b = things ? arc_physics_pos(phys, thing[things - 1].body) : arc_v3_make(0, 0, 0); arc_water_spot q = { 0 }; if (!arc_river_at(rivers, b.x, b.z, &q)) arc_water_at(&sea, b.x, b.z, &q);
    float low = 1e9f, high = -1e9f; for (int i = 0; i < things; i++) { arc_v3 p = arc_physics_pos(phys, thing[i].body); low = arc_minf(low, p.y); high = arc_maxf(high, p.y); }
    arc_json_num_k(j, "land", kind); arc_json_num_k(j, "streams", arc_river_streams(rivers)); arc_json_num_k(j, "afloat", things); arc_json_num_k(j, "wind", wind); arc_json_num_k(j, "swell", sea.swell);
    arc_json_num_k(j, "last_x", b.x); arc_json_num_k(j, "last_y", b.y); arc_json_num_k(j, "last_z", b.z); arc_json_num_k(j, "last_water", q.y); arc_json_num_k(j, "lowest", low); arc_json_num_k(j, "highest", high);
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC rivers and sea", .width = 1280, .height = 720, .init = init, .tick = tick, .draw = draw, .command = command, .dump = dump, .command_list = "land 1..4 SEED|at X Y Z|look YAW PITCH|hour H|wind MPS|drop N|river STREAM SHARE HEIGHT|float STREAM SHARE|plants 0..1" };
}

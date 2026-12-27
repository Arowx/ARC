/* Driving (ARC 0.10.63): vehicles on sprung wheels, on hills, tarmac, grass and ice, with things to knock over.
 *
 * W/S or UP/DOWN: go, brake and reverse. A/D or LEFT/RIGHT: steer. SPACE: handbrake (slides the back round). Gamepad: triggers,
 * left stick, A. 1 / 2 / 3: the car, the six-wheeled truck, the buggy (TAB: the next one). R: put it back on its wheels.
 * C: camera nearer or farther. F1: the physics shapes.
 *
 * Where things are:
 *   KIND[]      the three vehicles: body shape (points for a convex hull), wheels and how they drive. Start from these.
 *   ground_y    the land's height; surface_at() says tarmac, grass or ice, for the picture and for the wheels' grip.
 *   build_land  the land as one mesh, drawn and given to the physics as it is (arc_physics_add_mesh).
 *   tick        input -> arc_physics_drive, the ground's grip for each wheel, one arc_physics_step, sounds, dust, tyre marks.
 *   chase()     the camera: behind the way the car MOVES, so a slide looks like one.
 * Agent commands: `drive THROTTLE STEER HANDBRAKE` (held; `drive` alone gives the keys back), `use N`, `put X Z HEADING`.
 */
#include "arc.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NKIND 3
#define LAND 105                   /* cells each way from the middle, CELL metres each */
#define CELL 2.0f
#define ROAD_R 62.0f               /* the road: a wavy ring */
#define ROAD_W 6.0f
#define MAXT 160
#define MARKS 700
enum { TARMAC, GRASS, ICE };
enum { T_CRATE, T_BARREL, T_ROCK, T_RAMP, T_CONE, T_KINDS };

typedef struct { const char *name; float mass, radius, width, half_track, wy; float axle[3]; int axles; uint32_t rgb; arc_vehicle_desc d; } Kind;
static const Kind KIND[NKIND] = {
    { "car", 1200, 0.35f, 0.26f, 0.82f, 0.0f, { 1.32f, -1.28f }, 2, 0xD83028, { .top_speed = 50, .pull = 0.75f, .power = 120, .grip = 1.5f, .spring = 2.2f } },
    { "truck", 7000, 0.55f, 0.42f, 1.10f, 0.0f, { 2.5f, -1.3f, -2.55f }, 3, 0x2E6FC8, { .top_speed = 28, .pull = 0.45f, .power = 28, .grip = 1.0f, .spring = 1.7f, .travel = 0.2f, .max_steer = 0.65f } },
    { "buggy", 650, 0.42f, 0.34f, 0.90f, 0.0f, { 1.15f, -1.05f }, 2, 0xF0B020, { .top_speed = 36, .pull = 0.9f, .power = 110, .grip = 1.25f, .spring = 1.6f, .travel = 0.32f, .damping = 0.45f } },
};
typedef struct { arc_v3 a, b, c, d; bool on; } Mark;
typedef struct {
    int body[NKIND], car[NKIND], now, thing[MAXT], nthing; uint8_t kind[MAXT]; uint32_t rgb[MAXT];
    bool debug, held; float hold[3]; arc_v3 eye, aim; float far_away, tilt;
    Mark mark[MARKS]; int nmark; arc_v3 last[ARC_MAX_WHEELS][2]; bool was[ARC_MAX_WHEELS]; float bump_t;
} Game;
static Game G;
static arc_physics phys;
static arc_mesh m_land, m_body[NKIND], m_wheel[NKIND], m_thing[T_KINDS]; static arc_hull h_body[NKIND], h_thing[T_KINDS];
static arc_sound s_engine, s_skid, s_bump; static arc_voice v_engine, v_skid;
static const arc_fx FX_DUST = { .life = 0.9f, .speed = 1.2f, .spread = 1.4f, .size = 0.5f, .size_end = 1.8f, .color = 0xB8A880, .alpha = 0.35f, .gravity = { 0, 0.5f, 0 }, .drag = 2, .soft = 0.4f, .burst = 1 };
static const arc_fx FX_SMOKE = { .life = 0.8f, .speed = 0.8f, .spread = 1.2f, .size = 0.4f, .size_end = 1.6f, .color = 0xE0E0E0, .alpha = 0.35f, .gravity = { 0, 0.8f, 0 }, .drag = 2, .soft = 0.4f, .burst = 1 };

/* ---- the land ---- */
static float road_d(float x, float z) {   /* metres from the middle of the road */
    float a = arc_atan2f(z, x), r = sqrtf(x * x + z * z); return fabsf(r - (ROAD_R + 9 * arc_sinf(a * 3) + 5 * arc_cosf(a * 5)));
}
static float smooth(float a, float b, float x) { float t = arc_clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static float ground_y(float x, float z) {
    float r = sqrtf(x * x + z * z), hills = 11 * (arc_noise_fbm2(x * 0.018f + 40, z * 0.018f + 9, 4, 5) - 0.35f) + 0.7f * (arc_noise_fbm2(x * 0.11f, z * 0.11f, 2, 8) - 0.5f);
    float road = 5 * (arc_noise_fbm2(x * 0.012f + 40, z * 0.012f + 9, 2, 5) - 0.35f);                       /* gentle along the road */
    float y = arc_lerpf(road, hills, smooth(ROAD_W * 0.8f, ROAD_W * 3.2f, road_d(x, z)));
    y = arc_lerpf(0, y, smooth(26, 44, r));                                                                 /* the yard in the middle is flat */
    return y + 14 * smooth((float)LAND * CELL * 0.86f, (float)LAND * CELL, fmaxf(fabsf(x), fabsf(z)));    /* a rim to keep everyone in */
}
static int surface_at(float x, float z) {
    if (arc_v2_len(arc_v2_make(x + 8, z - 14)) < 8.5f) return ICE;
    return road_d(x, z) < ROAD_W || x * x + z * z < 27.0f * 27.0f ? TARMAC : GRASS;
}
static uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0; for (int s = 0; s < 24; s += 8) r |= (uint32_t)arc_lerpf((float)(a >> s & 255), (float)(b >> s & 255), arc_clampf(t, 0, 1)) << s; return r;
}
static void build_land(void) {
    arc_mesh_builder *b = arc_mb_begin();
    for (int z = -LAND; z < LAND; z++) for (int x = -LAND; x < LAND; x++) {
        float X = (float)x * CELL, Z = (float)z * CELL; arc_v3 q[4];
        for (int i = 0; i < 4; i++) { float a = X + (i & 1 ? CELL : 0), c = Z + (i & 2 ? CELL : 0); q[i] = arc_v3_make(a, ground_y(a, c), c); }
        float cx = X + CELL * 0.5f, cz = Z + CELL * 0.5f, n = arc_noise_fbm2(cx * 0.07f, cz * 0.07f, 3, 3);
        int s = surface_at(cx, cz); uint32_t c = s == ICE ? 0xBFE4F2 : s == TARMAC ? 0x565A60 : mix(0x4F7A34, 0x86A050, n);
        if (s == TARMAC && road_d(cx, cz) > ROAD_W - 1.4f && cx * cx + cz * cz > 27.0f * 27.0f) c = (int)floorf(arc_atan2f(cz, cx) * 24) & 1 ? 0xE8E8E8 : 0xC83830;   /* kerbs */
        arc_mb_color(b, c); arc_mb_tri(b, q[0], q[2], q[1]); arc_mb_tri(b, q[1], q[2], q[3]);
    }
    m_land = arc_mb_finish(b, 40, 0); arc_mesh_set_name(m_land, "land"); arc_physics_add_mesh(phys, m_land, arc_m4_identity());
    for (int i = 0; i < 4; i++) arc_physics_add_plane(phys, arc_v3_make(i == 0 ? 1.0f : i == 1 ? -1.0f : 0, 0, i == 2 ? 1.0f : i == 3 ? -1.0f : 0), 3 - (float)LAND * CELL);   /* nobody drives off the edge */
}

/* ---- vehicles: a drawn body, and a simpler hull round it (clear of the ground, round the wheels) ---- */
static void lights(arc_mesh_builder *b, float x, float y, float z0, float z1) {
    for (int s = -1; s <= 1; s += 2) {
        arc_mb_color(b, 0xFFF6D0); arc_mb_box(b, arc_v3_make((float)s * x - 0.16f, y - 0.07f, z1 - 0.02f), arc_v3_make((float)s * x + 0.16f, y + 0.07f, z1 + 0.03f));
        arc_mb_color(b, 0xB01010); arc_mb_box(b, arc_v3_make((float)s * x - 0.16f, y - 0.06f, z0 - 0.03f), arc_v3_make((float)s * x + 0.16f, y + 0.06f, z0 + 0.02f));
    }
}
static void taper(arc_mesh_builder *b, arc_v3 lo, arc_v3 hi, float in_x, float front, float back) {   /* a box whose top is drawn in: cabins, noses */
    arc_v3 p[8]; for (int i = 0; i < 8; i++) p[i] = arc_v3_make(i & 1 ? hi.x - (i & 2 ? in_x : 0) : lo.x + (i & 2 ? in_x : 0), i & 2 ? hi.y : lo.y, i & 4 ? hi.z - (i & 2 ? front : 0) : lo.z + (i & 2 ? back : 0));
    arc_mb_quad(b, p[4], p[5], p[7], p[6]); arc_mb_quad(b, p[1], p[0], p[2], p[3]); arc_mb_quad(b, p[5], p[1], p[3], p[7]);
    arc_mb_quad(b, p[0], p[4], p[6], p[2]); arc_mb_quad(b, p[6], p[7], p[3], p[2]); arc_mb_quad(b, p[0], p[1], p[5], p[4]);
}
static void build_kind(int k) {
    const Kind *K = &KIND[k]; arc_mesh_builder *b = arc_mb_begin(); arc_v3 p[16]; int n = 0;
    #define V(x, y, z) arc_v3_make(x, y, z)
    #define HULL_BOX(X, Y0, Y1, Z0, Z1) for (int i = 0; i < 8; i++) p[n++] = V(i & 1 ? (X) : -(X), i & 2 ? (Y1) : (Y0), i & 4 ? (Z1) : (Z0))
    arc_mb_color(b, 0xFFFFFF);
    if (k == 0) {
        arc_mb_box(b, V(-0.66f, -0.12f, -1.98f), V(0.66f, 0.1f, 2.0f)); taper(b, V(-0.92f, 0.1f, -2.05f), V(0.92f, 0.52f, 2.1f), 0.08f, 0.16f, 0.06f);
        arc_mb_color(b, 0x1C2630); taper(b, V(-0.78f, 0.52f, -1.35f), V(0.78f, 0.98f, 0.75f), 0.16f, 0.62f, 0.34f);
        arc_mb_color(b, 0xFFFFFF); arc_mb_box(b, V(-0.6f, 0.97f, -0.98f), V(0.6f, 1.01f, 0.1f)); arc_mb_box(b, V(-0.8f, 0.78f, -2.1f), V(0.8f, 0.82f, -1.8f));
        arc_mb_color(b, 0x202020); arc_mb_box(b, V(-0.6f, 0.52f, -1.98f), V(-0.52f, 0.78f, -1.9f)); arc_mb_box(b, V(0.52f, 0.52f, -1.98f), V(0.6f, 0.78f, -1.9f));
        lights(b, 0.62f, 0.34f, -2.04f, 2.04f); HULL_BOX(0.95f, -0.1f, 0.5f, -2.05f, 2.08f); for (int i = 0; i < 4; i++) p[n++] = V(i & 1 ? 0.62f : -0.62f, 1.0f, i & 2 ? 0.1f : -1.0f);
    } else if (k == 1) {
        arc_mb_color(b, 0x303438); arc_mb_box(b, V(-0.62f, -0.05f, -3.4f), V(0.62f, 0.3f, 3.3f));
        arc_mb_color(b, 0xFFFFFF); taper(b, V(-1.25f, 0.45f, 1.45f), V(1.25f, 2.55f, 3.45f), 0.08f, 0.22f, 0);
        arc_mb_color(b, 0x1C2630); arc_mb_box(b, V(-1.1f, 1.45f, 3.2f), V(1.1f, 2.2f, 3.37f)); arc_mb_box(b, V(-1.26f, 1.5f, 1.9f), V(1.26f, 2.15f, 2.9f));
        arc_mb_color(b, 0xD8D0B8); arc_mb_box(b, V(-1.28f, 0.75f, -3.5f), V(1.28f, 0.9f, 1.3f)); arc_mb_color(b, 0xA89878);   /* an open bed */
        arc_mb_box(b, V(-1.28f, 0.9f, -3.5f), V(-1.18f, 1.6f, 1.3f)); arc_mb_box(b, V(1.18f, 0.9f, -3.5f), V(1.28f, 1.6f, 1.3f)); arc_mb_box(b, V(-1.28f, 0.9f, -3.5f), V(1.28f, 1.6f, -3.4f)); arc_mb_box(b, V(-1.28f, 0.9f, 1.2f), V(1.28f, 1.9f, 1.3f));
        lights(b, 0.95f, 0.65f, -3.5f, 3.45f); HULL_BOX(1.3f, 0.0f, 1.55f, -3.5f, 3.45f); for (int i = 0; i < 4; i++) p[n++] = V(i & 1 ? 1.2f : -1.2f, 2.5f, i & 2 ? 3.2f : 1.45f);
    } else {
        taper(b, V(-0.55f, 0.0f, -1.5f), V(0.55f, 0.42f, 1.75f), 0.1f, 0.75f, 0.1f); arc_mb_color(b, 0x2A2A2E); arc_mb_box(b, V(-0.42f, 0.42f, -0.75f), V(0.42f, 0.9f, -0.6f)); arc_mb_box(b, V(-0.38f, 0.42f, -1.5f), V(0.38f, 0.72f, -0.85f));
        arc_mb_color(b, 0x707880);   /* the cage and the arms to the wheels */
        for (int s = -1; s <= 1; s += 2) { float x = (float)s * 0.5f; arc_mb_box(b, V(x - 0.03f, 0.4f, -0.62f), V(x + 0.03f, 1.3f, -0.56f)); arc_mb_box(b, V(x - 0.03f, 0.4f, 0.5f), V(x + 0.03f, 1.3f, 0.56f)); arc_mb_box(b, V(x - 0.03f, 1.27f, -0.62f), V(x + 0.03f, 1.33f, 0.56f)); }
        arc_mb_box(b, V(-0.5f, 1.27f, -0.62f), V(0.5f, 1.33f, -0.56f)); arc_mb_box(b, V(-0.5f, 1.27f, 0.5f), V(0.5f, 1.33f, 0.56f));
        for (int i = 0; i < 2; i++) arc_mb_box(b, V(-0.8f, 0.04f, K->axle[i] - 0.05f), V(0.8f, 0.12f, K->axle[i] + 0.05f));
        lights(b, 0.3f, 0.2f, -1.5f, 1.62f); HULL_BOX(1.05f, 0.05f, 0.4f, -1.5f, 1.6f); for (int i = 0; i < 4; i++) p[n++] = V(i & 1 ? 0.5f : -0.5f, 1.33f, i & 2 ? 0.55f : -0.6f);
    }
    m_body[k] = arc_mb_finish(b, 25, 0); arc_mesh_set_name(m_body[k], K->name); arc_mesh_set_material(m_body[k], &(arc_material){ .metallic = 0.1f, .roughness = 0.35f }); h_body[k] = arc_hull_create(p, n);
    b = arc_mb_begin(); float r = K->radius, w = K->width * 0.5f;   /* a wheel, its axle along x */
    arc_mb_transform(b, arc_m4_rotate_z(ARC_PI * 0.5f)); arc_mb_color(b, 0x1E1E20);
    arc_v2 tyre[6] = { { 0.02f, -w * 0.8f }, { r * 0.86f, -w }, { r, -w * 0.7f }, { r, w * 0.7f }, { r * 0.86f, w }, { 0.02f, w * 0.8f } }; arc_mb_lathe(b, tyre, 6, 20, true);
    arc_mb_color(b, 0xC8CCD0); for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) { arc_mb_transform(b, arc_m4_mul(arc_m4_rotate_x((float)i * 1.2566f), arc_m4_translate(V((float)s * (w * 0.9f + 0.01f), 0, 0)))); arc_mb_box(b, V(-0.02f, 0, -r * 0.09f), V(0.02f, r * 0.66f, r * 0.09f)); }
    m_wheel[k] = arc_mb_finish(b, 40, 0); arc_mesh_set_name(m_wheel[k], "wheel");
}
static void spawn(int k, float x, float z, float heading) {
    const Kind *K = &KIND[k]; arc_vehicle_desc d = K->d; arc_v3 at = arc_v3_make(x, ground_y(x, z) + K->radius + 0.05f, z);
    G.body[k] = arc_physics_add(phys, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = h_body[k], .pos = at, .rot = arc_quat_axis_angle(arc_v3_make(0, 1, 0), heading), .mass = K->mass, .friction = 0.3f });
    d.body = G.body[k]; d.roll = 0.35f;
    for (int a = 0; a < K->axles; a++) for (int s = 0; s < 2; s++)
        d.wheel[d.wheels++] = (arc_wheel_desc){ .pos = { s ? -K->half_track : K->half_track, K->wy, K->axle[a] }, .radius = K->radius, .width = K->width, .steer = a == 0 ? 1.0f : 0, .drive = k == 2 || a > 0 };
    G.car[k] = arc_physics_add_vehicle(phys, &d);
}

/* ---- things ---- */
static void put(int kind, float x, float y, float z, float turn, float mass, uint32_t rgb) {
    if (G.nthing >= MAXT) return;
    int b = arc_physics_add(phys, &(arc_body_desc){ .type = kind == T_RAMP ? ARC_BODY_STATIC : ARC_BODY_DYNAMIC, .shape = ARC_SHAPE_HULL, .hull = h_thing[kind], .pos = { x, ground_y(x, z) + y, z }, .rot = arc_quat_axis_angle(arc_v3_make(0, 1, 0), turn), .mass = mass, .friction = 0.6f });
    if (b) { G.thing[G.nthing] = b; G.kind[G.nthing] = (uint8_t)kind; G.rgb[G.nthing++] = rgb; }
}
static void build_things(void) {
    arc_v3 p[40]; int n;
    for (n = 0; n < 8; n++) p[n] = arc_v3_make(n & 1 ? 0.5f : -0.5f, n & 2 ? 1.0f : 0, n & 4 ? 0.5f : -0.5f);
    h_thing[T_CRATE] = arc_hull_create(p, 8);
    for (n = 0; n < 24; n++) { float a = (float)(n % 12) * 0.5235988f; p[n] = arc_v3_make(0.32f * arc_cosf(a), n < 12 ? 0 : 0.95f, 0.32f * arc_sinf(a)); }
    h_thing[T_BARREL] = arc_hull_create(p, 24);
    arc_rng r; arc_rng_seed(&r, 3, 0);
    for (n = 0; n < 20; n++) p[n] = arc_v3_scale(arc_v3_norm(arc_v3_make(arc_rng_rangef(&r, -1, 1), arc_rng_rangef(&r, -0.7f, 0.7f), arc_rng_rangef(&r, -1, 1))), arc_rng_rangef(&r, 0.6f, 0.8f));
    h_thing[T_ROCK] = arc_hull_create(p, 20);
    arc_v3 ramp[6] = { { -2.4f, -0.02f, -3.5f }, { 2.4f, -0.02f, -3.5f }, { -2.4f, -0.02f, 3.5f }, { 2.4f, -0.02f, 3.5f }, { -2.4f, 1.7f, 3.5f }, { 2.4f, 1.7f, 3.5f } }; h_thing[T_RAMP] = arc_hull_create(ramp, 6);
    for (n = 0; n < 16; n++) { float a = (float)(n % 8) * 0.7853982f, q = n < 8 ? 0.24f : 0.05f; p[n] = arc_v3_make(q * arc_cosf(a), n < 8 ? 0 : 0.7f, q * arc_sinf(a)); }
    h_thing[T_CONE] = arc_hull_create(p, 16);
    for (int i = 0; i < T_KINDS; i++) m_thing[i] = arc_hull_mesh(h_thing[i], 0xFFFFFF);
    for (int row = 0; row < 4; row++) for (int c = 0; c < 5 - row; c++) put(T_CRATE, -14 + ((float)c - (float)(4 - row) * 0.5f) * 1.03f, (float)row, -10, 0, 25, (row + c) & 1 ? 0xC89058 : 0xB07840);
    for (int i = 0; i < 10; i++) put(T_BARREL, 14 + (float)(i % 4) * 0.72f - (float)(i / 4) * 0.36f, 0, -12 + (float)(i / 4) * 0.68f, 0, 30, i % 3 ? 0x3A78C0 : 0xD04028);
    for (int i = 0; i < 9; i++) put(T_CONE, 10 + (i & 1 ? 1.2f : -1.2f), 0, -2 + (float)i * 2.4f, 0, 3, 0xFF7A20);
    put(T_RAMP, 0, 0, 20, 0, 0, 0xE0B040); put(T_RAMP, -20, 0, 2, ARC_PI, 0, 0xE0B040);
    for (int i = 0; i < 26; i++) { float a = arc_rng_rangef(&r, 0, 6.283f), q = arc_rng_rangef(&r, 34, 130), x = q * arc_cosf(a), z = q * arc_sinf(a); if (road_d(x, z) > ROAD_W + 3) put(T_ROCK, x, 0.4f, z, a, 350, 0x98948C); }
}

/* ---- the camera ---- */
static void chase(float dt, bool jump) {
    const Kind *K = &KIND[G.now]; int b = G.body[G.now]; arc_m4 m = arc_physics_matrix(phys, b); arc_v3 at = arc_v3_make(m.m[12], m.m[13], m.m[14]), fwd = arc_v3_make(m.m[8], 0, m.m[10]), vel = arc_physics_vel(phys, b); vel.y = 0;
    float sp = arc_v3_len(vel), back = arc_physics_vehicle(phys, G.car[G.now]).speed < -1 ? 0 : arc_clampf(sp / 15, 0, 0.6f);
    arc_v3 dir = arc_v3_norm(arc_v3_add(arc_v3_scale(arc_v3_norm(fwd), 1 - back), sp > 0.5f ? arc_v3_scale(vel, back / sp) : arc_v3_make(0, 0, 0)));
    float d = (K->mass > 3000 ? 10.5f : 6.8f) * (1 + G.far_away) + sp * 0.05f; arc_v3 eye = arc_v3_add(at, arc_v3_add(arc_v3_scale(dir, -d), arc_v3_make(0, d * 0.36f, 0))), aim = arc_v3_add(at, arc_v3_add(arc_v3_scale(dir, 2.5f), arc_v3_make(0, 0.9f, 0)));
    eye.y = fmaxf(eye.y, ground_y(eye.x, eye.z) + 1.0f);
    float t = jump ? 1 : 1 - 1 / (1 + 7 * dt); G.eye = arc_v3_lerp(G.eye, eye, t); G.aim = arc_v3_lerp(G.aim, aim, jump ? 1 : fminf(t * 2.2f, 1));
}

static void init(void) {
    phys = arc_physics_create(&(arc_physics_desc){ .max_bodies = 256 });
    build_land(); for (int k = 0; k < NKIND; k++) build_kind(k);
    build_things(); spawn(0, 0, -6, 0); spawn(1, 6.5f, -15, 0); spawn(2, -5, -8, 0);
    s_engine = arc_sound_make(&(arc_sfx){ .wave = ARC_WAVE_SAW, .freq = 55, .freq_end = 55, .attack = 0.001f, .sustain = 0.998f, .decay = 0.001f, .volume = 0.3f });
    s_skid = arc_sound_make(&(arc_sfx){ .wave = ARC_WAVE_NOISE, .freq = 2600, .freq_end = 2600, .attack = 0.001f, .sustain = 0.998f, .decay = 0.001f, .volume = 0.25f });
    s_bump = arc_sound_make(&(arc_sfx){ .wave = ARC_WAVE_NOISE, .freq = 420, .freq_end = 70, .sustain = 0.03f, .decay = 0.18f });
    v_engine = arc_play_ex(s_engine, 0, 0, 1, true); v_skid = arc_play_ex(s_skid, 0, 0, 1, true); arc_voice_set_lowpass(v_engine, 700);
    for (int i = 0; i < 60; i++) arc_physics_step(phys, 1.0f / 60);
    chase(1, true);
}
static void use(int k) { if (k < 0 || k >= NKIND || k == G.now) return; arc_physics_drive(phys, G.car[G.now], 0, 0, 0); G.now = k; memset(G.was, 0, sizeof G.was); chase(1, true); }
static void righten(void) {
    int b = G.body[G.now]; arc_m4 m = arc_physics_matrix(phys, b); float h = arc_atan2f(m.m[8], m.m[10]); arc_v3 p = arc_physics_pos(phys, b);
    p.y = fmaxf(p.y, ground_y(p.x, p.z) + KIND[G.now].radius) + 0.6f; arc_physics_set_pos(phys, b, p, arc_quat_axis_angle(arc_v3_make(0, 1, 0), h)); arc_physics_set_vel(phys, b, arc_v3_make(0, 0, 0), arc_v3_make(0, 0, 0));
}
static void tick(void) {
    float dt = arc_dt(); int car;
    if (arc_key_pressed(ARC_KEY_1)) use(0);
    if (arc_key_pressed(ARC_KEY_2)) use(1);
    if (arc_key_pressed(ARC_KEY_3)) use(2);
    if (arc_key_pressed(ARC_KEY_TAB) || arc_key_pressed(ARC_PAD_Y)) use((G.now + 1) % NKIND);
    if (arc_key_pressed(ARC_KEY_R) || arc_key_pressed(ARC_PAD_X)) righten();
    if (arc_key_pressed(ARC_KEY_C)) G.far_away = G.far_away > 0.5f ? 0 : G.far_away + 0.4f;
    if (arc_key_pressed(ARC_KEY_F1)) G.debug = !G.debug;
    float go = (float)(arc_key_down(ARC_KEY_W) || arc_key_down(ARC_KEY_UP)) - (float)(arc_key_down(ARC_KEY_S) || arc_key_down(ARC_KEY_DOWN)) + arc_pad_axis(ARC_AXIS_RT) - arc_pad_axis(ARC_AXIS_LT);
    float turn = (float)(arc_key_down(ARC_KEY_D) || arc_key_down(ARC_KEY_RIGHT)) - (float)(arc_key_down(ARC_KEY_A) || arc_key_down(ARC_KEY_LEFT)) + arc_pad_axis(ARC_AXIS_LX), hand = arc_key_down(ARC_KEY_SPACE) || arc_key_down(ARC_PAD_A) ? 1.0f : 0;
    if (G.held) { go = G.hold[0]; turn = G.hold[1]; hand = G.hold[2]; }
    car = G.car[G.now]; arc_physics_drive(phys, car, go, turn, hand);
    for (int k = 0; k < NKIND; k++) for (int i = 0; i < KIND[k].axles * 2; i++) {   /* what each wheel stands on */
        arc_wheel_state w; arc_physics_wheel(phys, G.car[k], i, &w); int s = w.on_ground && !w.body ? surface_at(w.point.x, w.point.z) : TARMAC;
        arc_physics_wheel_grip(phys, G.car[k], i, s == ICE ? 0.12f : s == GRASS ? (k == 2 ? 0.9f : 0.75f) : 1);
    }
    arc_physics_step(phys, dt);
    /* sounds, dust, tyre marks */
    arc_vehicle_state st = arc_physics_vehicle(phys, car); const Kind *K = &KIND[G.now];
    arc_voice_set_pitch(v_engine, (K->mass > 3000 ? 0.55f : 0.9f) * (0.8f + 1.9f * st.revs)); arc_voice_set_volume(v_engine, 0.25f + 0.35f * fabsf(go)); float squeal = 0;
    for (int i = 0; i < st.wheels; i++) {
        arc_wheel_state w; arc_physics_wheel(phys, car, i, &w); int s = surface_at(w.point.x, w.point.z); bool slide = w.on_ground && w.slip > 2.5f && !w.body;
        if (slide && s == TARMAC) squeal = fmaxf(squeal, arc_clampf((w.slip - 2.5f) / 6, 0.2f, 1));
        if (w.on_ground && !w.body && arc_tick_count() % 3 == 0 && ((slide && s == TARMAC) || (s == GRASS && fabsf(st.speed) > 7))) arc_fx_burst(s == GRASS ? &FX_DUST : &FX_SMOKE, w.point, arc_v3_make(0, 1, 0), 0);
        if (slide && s != ICE) {
            arc_m4 m = arc_physics_wheel_matrix(phys, car, i); arc_v3 ax = arc_v3_scale(arc_v3_norm(arc_v3_make(m.m[0], m.m[1], m.m[2])), K->width * 0.42f), up = arc_v3_scale(w.normal, 0.03f), a = arc_v3_add(arc_v3_add(w.point, ax), up), b = arc_v3_add(arc_v3_sub(w.point, ax), up);
            if (!G.was[i]) { G.last[i][0] = a; G.last[i][1] = b; G.was[i] = true; }
            else if (arc_v3_dist(a, G.last[i][0]) > 0.3f) { G.mark[G.nmark++ % MARKS] = (Mark){ G.last[i][0], G.last[i][1], b, a, true }; G.last[i][0] = a; G.last[i][1] = b; }
        } else G.was[i] = false;
    }
    arc_voice_set_volume(v_skid, 0.5f * squeal); arc_physics_event ev[16]; int n = arc_physics_events(phys, ev, 16); G.bump_t -= dt;
    for (int i = 0; i < n && G.bump_t <= 0; i++) if (ev[i].impulse > 60) { arc_play_3d(s_bump, ev[i].point, arc_clampf(ev[i].impulse / 2500, 0.1f, 1)); arc_pad_rumble(-1, arc_clampf(ev[i].impulse / 6000, 0, 1), 0.2f, 0.12f); G.bump_t = 0.06f; }
    chase(dt, false);
}
static void draw(float alpha) {
    (void)alpha; arc_vehicle_state st = arc_physics_vehicle(phys, G.car[G.now]); arc_v3 at = arc_physics_pos(phys, G.body[G.now]);
    arc_set_camera(&(arc_camera){ G.eye, G.aim, { 0, 1, 0 }, 0.85f + arc_clampf(fabsf(st.speed) / 50, 0, 1) * 0.3f, 0, 0.2f, 600 });
    arc_set_light(arc_v3_make(0.5f, 1, -0.55f), 0xFFF0D8, 0x56607A); arc_set_shadows(at, 45, 2048); arc_set_sky(0x3F78C0, 0xC4D8EA); arc_set_fog(0xC4D8EA, 120, 420);
    arc_draw_mesh(m_land, arc_m4_identity(), 0xFFFFFF);
    for (int i = 0; i < arc_mini(G.nmark, MARKS); i++) { const Mark *q = &G.mark[i]; if (q->on) arc_draw_quad3(q->a, q->b, q->c, q->d, arc_v3_make(0, 1, 0), 0x2A2B2E); }
    for (int i = 0; i < G.nthing; i++) arc_draw_mesh(m_thing[G.kind[i]], arc_physics_matrix(phys, G.thing[i]), G.rgb[i]);
    for (int k = 0; k < NKIND; k++) {
        arc_draw_mesh(m_body[k], arc_physics_matrix(phys, G.body[k]), KIND[k].rgb);
        for (int i = 0; i < KIND[k].axles * 2; i++) arc_draw_mesh(m_wheel[k], arc_physics_wheel_matrix(phys, G.car[k], i), 0xFFFFFF);
    }
    arc_draw_particles(); if (G.debug) arc_physics_draw(phys, 0x40FF80);
    float y = (float)arc_height() - 74; arc_draw_textf(24, y, 6, 0xFFFFFF, "%.0f", fabsf(st.speed) * 3.6f); arc_draw_textf(190, y + 26, 2, 0xE0E8F0, "km/h  %s", st.gear < 0 ? "R" : arc_fmt("%d", st.gear));
    arc_draw_rect(190, y + 8, 160, 10, 0x60000000); arc_draw_rect(190, y + 8, 160 * st.revs, 10, st.revs > 0.9f ? 0xFFFF5030 : 0xFFFFC040);
    arc_draw_text(16, 14, 2, 0xFFFFFF, arc_fmt("%s     WASD drive   SPACE handbrake   DRIFT: tap it in a bend, stay on the throttle", KIND[G.now].name));
    if (st.drift != 0) arc_draw_textf(24, (float)arc_height() - 128, 4, 0xFFD040, "DRIFT %.0f", fabsf(st.drift) * 57.3f);
    arc_draw_text(16, 36, 2, 0xD8E4F0, "1 2 3 car, truck, buggy   R back on its wheels   C camera   F1 physics");
}
static void dump(arc_json *j) {
    arc_vehicle_state s = arc_physics_vehicle(phys, G.car[G.now]); arc_v3 p = arc_physics_pos(phys, G.body[G.now]); int moved = 0; for (int i = 0; i < G.nthing; i++) moved += !arc_physics_sleeping(phys, G.thing[i]) && G.kind[i] != T_RAMP;
    arc_json_str_k(j, "vehicle", KIND[G.now].name); arc_json_num_k(j, "speed", s.speed); arc_json_num_k(j, "slide", s.slide); arc_json_num_k(j, "slip", s.slip); arc_json_num_k(j, "on_ground", s.on_ground); arc_json_num_k(j, "upright", s.upright); arc_json_num_k(j, "gear", s.gear);
    arc_json_num_k(j, "x", p.x); arc_json_num_k(j, "y", p.y); arc_json_num_k(j, "z", p.z); arc_json_num_k(j, "height", p.y - ground_y(p.x, p.z)); arc_json_num_k(j, "marks", G.nmark); arc_json_num_k(j, "moving_things", moved);
}
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "drive")) { G.held = argc > 0; for (int i = 0; i < 3; i++) G.hold[i] = i < argc ? (float)atof(argv[i]) : 0; return true; }
    if (!strcmp(name, "use") && argc > 0) { use(atoi(argv[0]) - 1); return true; }
    if (!strcmp(name, "put") && argc >= 2) {
        float x = (float)atof(argv[0]), z = (float)atof(argv[1]); int b = G.body[G.now]; arc_physics_set_pos(phys, b, arc_v3_make(x, ground_y(x, z) + KIND[G.now].radius + 0.1f, z), arc_quat_axis_angle(arc_v3_make(0, 1, 0), argc > 2 ? (float)atof(argv[2]) : 0));
        arc_physics_set_vel(phys, b, arc_v3_make(0, 0, 0), arc_v3_make(0, 0, 0)); chase(1, true); return true;
    }
    return false;
}
/* save_state: the game struct and the physics (vehicles included) together */
static size_t save_state(void *buf, size_t cap) {
    size_t pn = arc_physics_save(phys, NULL, 0), need = sizeof G + pn;
    if (cap >= need) { memcpy(buf, &G, sizeof G); arc_physics_save(phys, (uint8_t *)buf + sizeof G, pn); }
    return need;
}
static bool load_state(const void *buf, size_t size) {
    if (size < sizeof G) return false;
    memcpy(&G, buf, sizeof G); return arc_physics_load(phys, (const uint8_t *)buf + sizeof G, size - sizeof G);
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC driving", .width = 1280, .height = 720, .msaa = 4, .init = init, .tick = tick, .draw = draw, .dump = dump, .command = command, .save_state = save_state, .load_state = load_state };
}

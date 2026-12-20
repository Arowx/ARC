/* ARC sample (0.10.34): the start of an RTS. Thousands of units on a flat 128 x 128 field, kept apart each tick by
   the pairs an arc_spatial finds (request #35), drawn with one arc_draw_mesh_instances call per team.
   Agent commands: `spawn N random|cluster X Z [TEAM]`, `clear`, `spatial_test N` (N random radius / rect / nearest
   queries checked against brute force; results in dump.spatial_test), `bench` (2000 inserts + 2000 queries, timed).
   Later releases add flow fields (#36) and the RTS camera, selection and minimap (#37). */
#include "../../include/arc.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define WORLD 128.0f
#define MAXU 4096
#define CELL 2.0f
#define SEP_PASSES 6

typedef struct { float x, z, r; int team; } Unit;
typedef struct {
    Unit u[MAXU]; int n;
    int pairs_last, tests_last, tests_tick;   /* pairs pushed this tick; distance tests in the busiest pass; in all passes */
    struct { int queries, mismatches, nearest_mismatches, rect_mismatches, pairs_mismatches; } st;
} Game;
static Game G;
static arc_spatial S;
static arc_mesh m_unit[2], m_ground;
static int (*g_pairs)[2];
static int g_pairs_cap;
static double g_bench_ms = -1;

static void init(void) {
    arc_spatial_init(&S, arc_perm(), MAXU, CELL, 0, 0, WORLD, WORLD);
    g_pairs_cap = MAXU * 8;
    g_pairs = (int (*)[2])arc_arena_alloc(arc_perm(), sizeof(int) * 2 * (size_t)g_pairs_cap, 8);
    m_unit[0] = arc_mesh_cylinder(0x40A0FF, 12); arc_mesh_set_name(m_unit[0], "unit_blue");
    m_unit[1] = arc_mesh_cylinder(0xFF6050, 12); arc_mesh_set_name(m_unit[1], "unit_red");
    m_ground = arc_mesh_plane(0x3A4A38, 32, 0x344232); arc_mesh_set_name(m_ground, "ground");
}

static float clampw(float v, float r) { return v < r ? r : v > WORLD - r ? WORLD - r : v; }

static void fill(void) {
    arc_spatial_clear(&S);
    for (int i = 0; i < G.n; i++) arc_spatial_insert(&S, i, G.u[i].x, G.u[i].z, G.u[i].r, 1u << G.u[i].team);
}

/* push every overlapping pair apart (a little more than half the overlap each: a packed crowd spreads faster), up to
   SEP_PASSES passes a tick, stopping when nothing overlaps. Brute force would test n * (n - 1) / 2 pairs a pass. */
static void separate(void) {
    G.pairs_last = 0; G.tests_last = 0; G.tests_tick = 0;
    for (int pass = 0; pass < SEP_PASSES; pass++) {
        fill();
        int np = arc_spatial_pairs(&S, ~0u, g_pairs, g_pairs_cap);
        G.tests_tick += (int)S.tests[0];
        if ((int)S.tests[0] > G.tests_last) G.tests_last = (int)S.tests[0];
        if (np > g_pairs_cap) np = g_pairs_cap;
        G.pairs_last += np;
        if (!np) break;
        for (int k = 0; k < np; k++) {
            Unit *a = &G.u[g_pairs[k][0]], *b = &G.u[g_pairs[k][1]];
            float dx = b->x - a->x, dz = b->z - a->z, d = sqrtf(dx * dx + dz * dz), want = a->r + b->r;
            if (d >= want) continue;
            if (d < 1e-6f) { dx = (g_pairs[k][0] & 1) ? 1.0f : -1.0f; dz = (g_pairs[k][1] & 1) ? 0.5f : -0.5f; d = sqrtf(dx * dx + dz * dz); }
            float push = (want - d) * 0.65f + 0.002f, ux = dx / d * push, uz = dz / d * push;
            a->x = clampw(a->x - ux, a->r); a->z = clampw(a->z - uz, a->r);
            b->x = clampw(b->x + ux, b->r); b->z = clampw(b->z + uz, b->r);
        }
    }
}

static void tick(void) { if (G.n) separate(); }

static int overlapping(void) {
    fill();
    int np = arc_spatial_pairs(&S, ~0u, g_pairs, g_pairs_cap), bad = 0;
    if (np > g_pairs_cap) np = g_pairs_cap;
    for (int k = 0; k < np; k++) {
        const Unit *a = &G.u[g_pairs[k][0]], *b = &G.u[g_pairs[k][1]];
        float dx = b->x - a->x, dz = b->z - a->z;
        if (sqrtf(dx * dx + dz * dz) < a->r + b->r - 0.01f) bad++;
    }
    return bad;
}

static void spawn(int n, bool cluster, float cx, float cz, int team) {
    for (int k = 0; k < n && G.n < MAXU; k++) {
        Unit *u = &G.u[G.n++];
        u->r = 0.5f; u->team = team;
        if (cluster) {
            float a = arc_rand_rangef(0, 6.2831853f), d = arc_rand_rangef(0, 4.0f);
            u->x = clampw(cx + d * arc_cosf(a), u->r); u->z = clampw(cz + d * arc_sinf(a), u->r);
        } else {
            u->x = arc_rand_rangef(1, WORLD - 1);
            u->z = arc_rand_rangef(1, WORLD - 1);
        }
    }
}

/* brute force, sorted by id (the units' index order) */
static int brute_radius(float x, float z, float r, uint32_t mask, int *out) {
    int n = 0;
    for (int i = 0; i < G.n; i++) {
        if (!((1u << G.u[i].team) & mask)) continue;
        float dx = G.u[i].x - x, dz = G.u[i].z - z, t = r + G.u[i].r;
        if (dx * dx + dz * dz <= t * t) out[n++] = i;
    }
    return n;
}
static int brute_rect(float x0, float z0, float x1, float z1, uint32_t mask, int *out) {
    int n = 0;
    for (int i = 0; i < G.n; i++) {
        if (!((1u << G.u[i].team) & mask)) continue;
        float px = G.u[i].x < x0 ? x0 : G.u[i].x > x1 ? x1 : G.u[i].x, pz = G.u[i].z < z0 ? z0 : G.u[i].z > z1 ? z1 : G.u[i].z;
        float dx = G.u[i].x - px, dz = G.u[i].z - pz;
        if (dx * dx + dz * dz <= G.u[i].r * G.u[i].r) out[n++] = i;
    }
    return n;
}
static bool odd_only(int id, void *user) { (void)user; return id & 1; }
static int brute_nearest(float x, float z, float r, uint32_t mask, bool odd) {
    int best = -1; float bd = 0;
    for (int i = 0; i < G.n; i++) {
        if (!((1u << G.u[i].team) & mask) || (odd && !(i & 1))) continue;
        float dx = G.u[i].x - x, dz = G.u[i].z - z, d = sqrtf(dx * dx + dz * dz) - G.u[i].r;
        if (d <= r && (best < 0 || d < bd)) { best = i; bd = d; }
    }
    return best;
}
static bool same(const int *a, int na, const int *b, int nb) { return na == nb && !memcmp(a, b, sizeof(int) * (size_t)na); }

static void spatial_test(int q) {
    memset(&G.st, 0, sizeof G.st);
    fill();
    int *a = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4), *b = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4);
    for (int k = 0; k < q; k++) {
        float x = arc_rand_rangef(-4, WORLD + 4), z = arc_rand_rangef(-4, WORLD + 4), r = arc_rand_rangef(0, 12);
        uint32_t mask = (uint32_t)arc_rand_range(1, 3);
        int na = arc_spatial_query_radius(&S, x, z, r, mask, a, MAXU), nb = brute_radius(x, z, r, mask, b);
        if (!same(a, na, b, nb)) G.st.mismatches++;
        float w = arc_rand_rangef(0, 20), h = arc_rand_rangef(0, 20);
        na = arc_spatial_query_rect(&S, x, z, x + w, z + h, mask, a, MAXU); nb = brute_rect(x, z, x + w, z + h, mask, b);
        if (!same(a, na, b, nb)) G.st.rect_mismatches++;
        bool odd = k & 1;
        if (arc_spatial_nearest(&S, x, z, r, mask, odd ? odd_only : NULL, NULL) != brute_nearest(x, z, r, mask, odd)) G.st.nearest_mismatches++;
        G.st.queries++;
    }
    /* the pairs, against every pair by brute force */
    int np = arc_spatial_pairs(&S, ~0u, g_pairs, g_pairs_cap), bp = 0;
    bool ok = np <= g_pairs_cap;
    for (int i = 0; i < G.n && ok; i++) for (int j = i + 1; j < G.n; j++) {
        float dx = G.u[j].x - G.u[i].x, dz = G.u[j].z - G.u[i].z, t = G.u[i].r + G.u[j].r;
        if (!(dx * dx + dz * dz < t * t)) continue;
        if (bp >= np || g_pairs[bp][0] != i || g_pairs[bp][1] != j) { ok = false; break; }
        bp++;
    }
    if (!ok || bp != np) G.st.pairs_mismatches++;
}

static void bench(void) {
    arc_arena *fa = arc_frame(); size_t mark = arc_arena_mark(fa);
    arc_spatial s;
    if (!arc_spatial_init(&s, fa, 2000, 4.0f, 0, 0, WORLD, WORLD)) return;
    arc_rng rng; arc_rng_seed(&rng, 1234, 1);
    float *px = (float *)arc_arena_alloc(fa, sizeof(float) * 4000, 4); int *out = (int *)arc_arena_alloc(fa, sizeof(int) * 2000, 4);
    for (int i = 0; i < 4000; i++) px[i] = arc_rng_float(&rng) * WORLD;
    double best = 1e9; volatile int sink = 0;
    for (int rep = 0; rep < 20; rep++) {
        double t0 = arc_real_time();
        arc_spatial_clear(&s);
        for (int i = 0; i < 2000; i++) arc_spatial_insert(&s, i, px[i], px[3999 - i], 0.5f, 1);
        for (int i = 0; i < 2000; i++) sink += arc_spatial_query_radius(&s, px[3999 - i], px[i], 6.0f, 1, out, 2000);
        double ms = (arc_real_time() - t0) * 1000.0;
        if (ms < best) best = ms;
    }
    (void)sink;
    g_bench_ms = best;
    printf("ARC log rts bench: 2000 inserts + 2000 radius-6 queries in %.3f ms (best of 20)\n", best);
    arc_arena_pop(fa, mark);
}

static void draw(float alpha) {
    (void)alpha;
    arc_camera cam = { { WORLD * 0.5f, 120, WORLD * 0.5f + 70 }, { WORLD * 0.5f, 0, WORLD * 0.5f }, { 0, 1, 0 }, 0.9f, 0, 1, 400 };
    arc_set_camera(&cam);
    arc_set_light(arc_v3_make(0.3f, 1, 0.4f), 0xFFF4E8, 0x40485A);
    arc_draw_mesh(m_ground, arc_m4_trs_y(arc_v3_make(WORLD * 0.5f, 0, WORLD * 0.5f), 0, arc_v3_make(WORLD, 1, WORLD)), 0xFFFFFF);
    arc_m4 *models = (arc_m4 *)arc_arena_alloc(arc_frame(), sizeof(arc_m4) * (size_t)(G.n ? G.n : 1), 16);
    if (!models) return;
    for (int t = 0; t < 2; t++) {
        int k = 0;
        for (int i = 0; i < G.n; i++) if (G.u[i].team == t)
            models[k++] = arc_m4_trs_y(arc_v3_make(G.u[i].x, 0.4f, G.u[i].z), 0, arc_v3_make(G.u[i].r * 2, 0.8f, G.u[i].r * 2));
        if (k) arc_draw_mesh_instances(m_unit[t], models, NULL, k);
    }
    arc_draw_textf(10, 10, 2, 0xFFFFFF, "%d units   %d pairs pushed   %d distance tests a tick", G.n, G.pairs_last, G.tests_tick);
}

static void dump(arc_json *j) {
    arc_json_int_k(j, "units", G.n);
    arc_json_int_k(j, "units_overlapping", overlapping());
    arc_json_int_k(j, "separate_pairs_checked", G.tests_last);
    arc_json_int_k(j, "separate_pairs_pushed", G.pairs_last);
    arc_json_int_k(j, "separate_tests_tick", G.tests_tick);
    arc_json_obj_k(j, "spatial_test");
    arc_json_int_k(j, "queries", G.st.queries); arc_json_int_k(j, "mismatches", G.st.mismatches);
    arc_json_int_k(j, "nearest_mismatches", G.st.nearest_mismatches); arc_json_int_k(j, "rect_mismatches", G.st.rect_mismatches);
    arc_json_int_k(j, "pairs_mismatches", G.st.pairs_mismatches);
    arc_json_end(j);
    if (g_bench_ms >= 0) arc_json_num_k(j, "bench_ms", g_bench_ms);
    arc_json_arr_k(j, "first_units");
    for (int i = 0; i < G.n && i < 4; i++) { arc_json_obj(j); arc_json_num_k(j, "x", G.u[i].x); arc_json_num_k(j, "z", G.u[i].z); arc_json_end(j); }
    arc_json_end(j);
}

static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "spawn") && argc >= 1) {
        int n = atoi(argv[0]);
        bool cl = argc >= 2 && !strcmp(argv[1], "cluster");
        float x = argc >= 4 ? (float)atof(argv[2]) : WORLD * 0.5f, z = argc >= 4 ? (float)atof(argv[3]) : WORLD * 0.5f;
        int team = argc >= 5 ? atoi(argv[4]) & 1 : (cl ? 1 : 0);
        if (!cl && argc >= 3) team = atoi(argv[2]) & 1;
        spawn(n, cl, x, z, team);
        return true;
    }
    if (!strcmp(name, "clear")) { G.n = 0; return true; }
    if (!strcmp(name, "spatial_test")) { spatial_test(argc >= 1 ? atoi(argv[0]) : 500); return true; }
    if (!strcmp(name, "bench")) { bench(); return true; }
    return false;
}
static size_t save_state(void *buf, size_t cap) { if (cap >= sizeof G) memcpy(buf, &G, sizeof G); return sizeof G; }
static bool load_state(const void *buf, size_t size) { if (size != sizeof G) return false; memcpy(&G, buf, sizeof G); return true; }

arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC RTS", .width = 1280, .height = 720, .clear_color = 0x182030, .init = init, .tick = tick,
                      .draw = draw, .dump = dump, .command = command, .save_state = save_state, .load_state = load_state };
}

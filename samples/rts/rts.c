/* ARC sample (0.10.34 - 0.10.36): the start of an RTS. Thousands of units on a flat 128 x 128 field.
   0.10.34 (#35): an arc_spatial keeps them apart. 0.10.35 (#36): arc_flow fields and arc_crowd_update move groups:
   one field per order, however many units follow it; walls block cells and the fields rebuild round them.
   0.10.36 (#37): the ARC_RIG_RTS camera (WASD / arrows / screen edge pan, wheel zoom, Q / E or middle-drag turn),
   box and click selection, bars over units and a minimap (click it to look there, right-click to order there).
   Mouse: left-drag selects, a click picks one, right-click orders the selection there (SHIFT: in formation).
   F shows the last field. Agent commands: `spawn N random|cluster X Z [TEAM]`, `clear`, `look_at X Z`,
   `select all|none|team T|box X0 Z0 X1 Z1`, `order X Z [form]`, `stop`, `build wall X0 Z0 X1 Z1`,
   `unbuild wall X0 Z0 X1 Z1`, `minimap_click U V` (0..1 across the minimap), `spatial_test N`, `bench`. */
#include "../../include/arc.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define WORLD 128
#define MAXU 4096
#define MAXWALL 64
#define CELL 2.0f

typedef struct { float x0, z0, x1, z1; } Wall;
typedef struct {
    arc_crowd_unit u[MAXU]; int n;
    uint8_t team[MAXU], sel[MAXU];
    Wall wall[MAXWALL]; int nwall;
    int last_field;
    int tests_last;
    bool show_flow;
    struct { int queries, mismatches, nearest_mismatches, rect_mismatches, pairs_mismatches; } st;
    arc_cam_rig rig;
    bool drag; arc_v2 drag_from;
} Game;
static Game G;
static arc_spatial S;
static arc_flow F;
static arc_mesh m_unit[2], m_ground, m_wall;
static int (*g_pairs)[2];
static int g_pairs_cap;
static double g_bench_ms = -1, g_crowd_ms = -1, g_field_ms = -1;
static const arc_crowd_desc CROWD = { .passes = 6 };

static void init(void) {
    arc_spatial_init(&S, arc_perm(), MAXU, CELL, 0, 0, (float)WORLD, (float)WORLD);
    F = arc_flow_create(WORLD, WORLD, arc_v3_make(0, 0, 0), 1.0f, 32);
    g_pairs_cap = MAXU * 8;
    g_pairs = (int (*)[2])arc_arena_alloc(arc_perm(), sizeof(int) * 2 * (size_t)g_pairs_cap, 8);
    m_unit[0] = arc_mesh_cylinder(0x40A0FF, 12); arc_mesh_set_name(m_unit[0], "unit_blue");
    m_unit[1] = arc_mesh_cylinder(0xFF6050, 12); arc_mesh_set_name(m_unit[1], "unit_red");
    m_ground = arc_mesh_plane(0x3A4A38, 32, 0x344232); arc_mesh_set_name(m_ground, "ground");
    m_wall = arc_mesh_cube(0x9C9488); arc_mesh_set_name(m_wall, "wall");
    G.last_field = -1;
    G.rig = (arc_cam_rig){ .kind = ARC_RIG_RTS, .target = { 64, 0, 64 }, .yaw = 3.14159265f, .follow_lag = 0.12f,
                           .bounds = { 0, 0, (float)WORLD, (float)WORLD }, .has_bounds = true, .zfar = 600 };
}

static float clampw(float v, float r) { return v < r ? r : v > (float)WORLD - r ? (float)WORLD - r : v; }
static void fill(void) {
    arc_spatial_clear(&S);
    for (int i = 0; i < G.n; i++) arc_spatial_insert(&S, i, G.u[i].pos.x, G.u[i].pos.z, G.u[i].radius, 1u << G.team[i]);
}

static arc_camera camera(void) { return arc_cam_rig_camera(&G.rig); }
/* the minimap: bottom left, 200 x 200 pixels over the whole field */
static void minimap_rect(float *x, float *y, float *w, float *h) { *w = 200; *h = 200; *x = 12; *y = (float)arc_height() - 212; }
static arc_minimap minimap(arc_v3 *dots, uint32_t *rgb, int n) {
    return (arc_minimap){ .x0 = 0, .z0 = 0, .x1 = (float)WORLD, .z1 = (float)WORLD, .dots = dots, .dot_rgb = rgb, .ndots = n, .dot_px = 2, .rig = &G.rig };
}
static bool minimap_at(arc_v2 px, arc_v3 *w) {
    float x, y, mw, mh; minimap_rect(&x, &y, &mw, &mh);
    arc_minimap m = minimap(NULL, NULL, 0);
    return arc_minimap_to_world(&m, x, y, mw, mh, px, w);
}
static void look_at(float x, float z) { G.rig.target.x = x; G.rig.target.z = z; }
static bool ground_at(arc_v2 px, arc_v3 *p) {
    arc_camera cam = camera(); arc_v3 o, d;
    arc_camera_ray(&cam, (float)arc_width(), (float)arc_height(), px, &o, &d);
    if (d.y > -1e-4f) return false;
    float t = -o.y / d.y; *p = arc_v3_add(o, arc_v3_scale(d, t)); return true;
}

static int selected_count(void) { int k = 0; for (int i = 0; i < G.n; i++) k += G.sel[i]; return k; }
static int selected_ids(int *ids) { int k = 0; for (int i = 0; i < G.n; i++) if (G.sel[i]) ids[k++] = i; return k; }
static void order(float x, float z, bool form) {
    int *ids = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4), n = ids ? selected_ids(ids) : 0;
    if (!n) return;
    arc_v3 goal = arc_v3_make(clampw(x, 0.5f), 0, clampw(z, 0.5f));
    /* a goal area that roughly fits the group, so most arrive by being in it and the rest by touching them */
    float radius = form ? 0.0f : 0.6f * arc_sqrtf((float)n);
    int f = arc_flow_field(F, goal, radius);
    arc_crowd_order(G.u, ids, n, f);
    if (form) {
        arc_v3 *slots = (arc_v3 *)arc_arena_alloc(arc_frame(), sizeof(arc_v3) * (size_t)n, 4);
        if (slots) {
            arc_crowd_formation(G.u, ids, n, goal, 1.2f, slots);
            for (int k = 0; k < n; k++) { G.u[ids[k]].slot = slots[k]; G.u[ids[k]].slotted = true; }
        }
    }
    G.last_field = f;
}

static void tick(void) {
    if (arc_key_pressed(ARC_KEY_F)) G.show_flow = !G.show_flow;
    arc_v3 mw;
    /* left on the minimap looks there; else left-drag selects (a click: the unit under it, or nobody) */
    if (arc_key_pressed(ARC_MOUSE_LEFT)) {
        if (minimap_at(arc_mouse(), &mw)) look_at(mw.x, mw.z);
        else { G.drag = true; G.drag_from = arc_mouse(); }
    }
    if (G.drag && arc_key_released(ARC_MOUSE_LEFT)) {
        G.drag = false;
        arc_v2 a = G.drag_from, b = arc_mouse();
        arc_camera cam = camera();
        arc_v3 *pos = (arc_v3 *)arc_arena_alloc(arc_frame(), sizeof(arc_v3) * MAXU, 4);
        float *rad = (float *)arc_arena_alloc(arc_frame(), sizeof(float) * MAXU, 4);
        int *ids = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4);
        if (pos && rad && ids) {
            for (int i = 0; i < G.n; i++) { pos[i] = G.u[i].pos; pos[i].y += 0.4f; rad[i] = G.u[i].radius; }
            memset(G.sel, 0, sizeof G.sel);
            float dx = b.x - a.x, dy = b.y - a.y;
            if (dx * dx + dy * dy < 16) {
                int k = arc_select_pick_ex(&cam, (float)arc_width(), (float)arc_height(), b, pos, rad, G.n);
                if (k >= 0) G.sel[k] = 1;
            } else {
                int k = arc_select_box_ex(&cam, (float)arc_width(), (float)arc_height(), a, b, pos, rad, G.n, ids, MAXU);
                for (int q = 0; q < k && q < MAXU; q++) G.sel[ids[q]] = 1;
            }
        }
    }
    if (arc_key_pressed(ARC_MOUSE_RIGHT)) {
        arc_v3 p;
        if (minimap_at(arc_mouse(), &p) || ground_at(arc_mouse(), &p)) order(p.x, p.z, arc_key_down(ARC_KEY_SHIFT));
    }
    arc_cam_rig_rts_input(&G.rig, arc_dt());
    arc_cam_rig_update(&G.rig, arc_dt());
    if (G.n) {
        arc_crowd_update(G.u, G.n, F, &S, &CROWD, arc_dt());
        G.tests_last = (int)S.tests[0];
    }
}

static int overlapping(void) {
    fill();
    int np = arc_spatial_pairs(&S, ~0u, g_pairs, g_pairs_cap), bad = 0;
    if (np > g_pairs_cap) np = g_pairs_cap;
    for (int k = 0; k < np; k++) {
        const arc_crowd_unit *a = &G.u[g_pairs[k][0]], *b = &G.u[g_pairs[k][1]];
        float dx = b->pos.x - a->pos.x, dz = b->pos.z - a->pos.z;
        if (arc_sqrtf(dx * dx + dz * dz) < a->radius + b->radius - 0.01f) bad++;
    }
    return bad;
}

static void spawn(int n, bool cluster, float cx, float cz, int team) {
    for (int k = 0; k < n && G.n < MAXU; k++) {
        int i = G.n++;
        arc_crowd_unit *u = &G.u[i];
        memset(u, 0, sizeof *u);
        u->radius = 0.5f; u->speed = 8.0f; u->accel = 30.0f; u->field = -1; u->mask = 1u << team;
        G.team[i] = (uint8_t)team; G.sel[i] = 0;
        if (cluster) {
            float a = arc_rand_rangef(0, 6.2831853f), d = arc_rand_rangef(0, 4.0f);
            u->pos.x = clampw(cx + d * arc_cosf(a), u->radius); u->pos.z = clampw(cz + d * arc_sinf(a), u->radius);
        } else {
            u->pos.x = arc_rand_rangef(1, (float)WORLD - 1);
            u->pos.z = arc_rand_rangef(1, (float)WORLD - 1);
        }
        u->hold = u->pos;
    }
}

/* brute force, sorted by id (the units' index order) */
static int brute_radius(float x, float z, float r, uint32_t mask, int *out) {
    int n = 0;
    for (int i = 0; i < G.n; i++) {
        if (!((1u << G.team[i]) & mask)) continue;
        float dx = G.u[i].pos.x - x, dz = G.u[i].pos.z - z, t = r + G.u[i].radius;
        if (dx * dx + dz * dz <= t * t) out[n++] = i;
    }
    return n;
}
static int brute_rect(float x0, float z0, float x1, float z1, uint32_t mask, int *out) {
    int n = 0;
    for (int i = 0; i < G.n; i++) {
        if (!((1u << G.team[i]) & mask)) continue;
        float ux = G.u[i].pos.x, uz = G.u[i].pos.z;
        float px = ux < x0 ? x0 : ux > x1 ? x1 : ux, pz = uz < z0 ? z0 : uz > z1 ? z1 : uz;
        float dx = ux - px, dz = uz - pz;
        if (dx * dx + dz * dz <= G.u[i].radius * G.u[i].radius) out[n++] = i;
    }
    return n;
}
static bool odd_only(int id, void *user) { (void)user; return id & 1; }
static int brute_nearest(float x, float z, float r, uint32_t mask, bool odd) {
    int best = -1; float bd = 0;
    for (int i = 0; i < G.n; i++) {
        if (!((1u << G.team[i]) & mask) || (odd && !(i & 1))) continue;
        float dx = G.u[i].pos.x - x, dz = G.u[i].pos.z - z, d = arc_sqrtf(dx * dx + dz * dz) - G.u[i].radius;
        if (d <= r && (best < 0 || d < bd)) { best = i; bd = d; }
    }
    return best;
}
static bool same(const int *a, int na, const int *b, int nb) { return na == nb && !memcmp(a, b, sizeof(int) * (size_t)na); }

static void spatial_test(int q) {
    memset(&G.st, 0, sizeof G.st);
    fill();
    int *a = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4), *b = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4);
    if (!a || !b) return;
    for (int k = 0; k < q; k++) {
        float x = arc_rand_rangef(-4, (float)WORLD + 4), z = arc_rand_rangef(-4, (float)WORLD + 4), r = arc_rand_rangef(0, 12);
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
    int np = arc_spatial_pairs(&S, ~0u, g_pairs, g_pairs_cap), bp = 0;
    bool ok = np <= g_pairs_cap;
    for (int i = 0; i < G.n && ok; i++) for (int j = i + 1; j < G.n; j++) {
        float dx = G.u[j].pos.x - G.u[i].pos.x, dz = G.u[j].pos.z - G.u[i].pos.z, t = G.u[i].radius + G.u[j].radius;
        if (!(dx * dx + dz * dz < t * t)) continue;
        if (bp >= np || g_pairs[bp][0] != i || g_pairs[bp][1] != j) { ok = false; break; }
        bp++;
    }
    if (!ok || bp != np) G.st.pairs_mismatches++;
}

/* timings (wall clock: looks only, never in the rules). The game's own state is put back after */
static void bench(void) {
    arc_arena *fa = arc_frame(); size_t mark = arc_arena_mark(fa);
    arc_spatial s;
    if (!arc_spatial_init(&s, fa, 2000, 4.0f, 0, 0, (float)WORLD, (float)WORLD)) return;
    arc_rng rng; arc_rng_seed(&rng, 1234, 1);
    float *px = (float *)arc_arena_alloc(fa, sizeof(float) * 4000, 4); int *out = (int *)arc_arena_alloc(fa, sizeof(int) * 2000, 4);
    if (!px || !out) return;
    for (int i = 0; i < 4000; i++) px[i] = arc_rng_float(&rng) * (float)WORLD;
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
    arc_arena_pop(fa, mark);
    /* crowds: 1,000 units spread over the west half, all ordered east, 120 ticks timed; and the new field */
    static Game saved; saved = G;
    static uint8_t fsave[1 << 16]; size_t fs = arc_flow_save(F, fsave, sizeof fsave);
    G.n = 0; arc_rng_seed(&rng, 99, 2);
    for (int i = 0; i < 1000; i++) {
        float x = 2 + arc_rng_float(&rng) * 60, z = 2 + arc_rng_float(&rng) * 124;
        spawn(1, false, 0, 0, 0); G.u[i].pos = arc_v3_make(x, 0, z); G.u[i].hold = G.u[i].pos; G.sel[i] = 1;
    }
    g_field_ms = 1e9;   /* a new field: the best of five goals (each one built from scratch) */
    for (int k = 0; k < 5; k++) {
        double tf0 = arc_real_time(); order(110 - (float)k * 3, 64, false);
        double ms = (arc_real_time() - tf0) * 1000.0; if (ms < g_field_ms) g_field_ms = ms;
    }
    double tsum = 0;
    for (int t = 0; t < 120; t++) {
        double t0 = arc_real_time();
        arc_crowd_update(G.u, G.n, F, &S, &CROWD, 1.0f / 60.0f);
        tsum += arc_real_time() - t0;
    }
    g_crowd_ms = tsum * 1000.0 / 120.0;
    G = saved; if (fs <= sizeof fsave) arc_flow_load(F, fsave, fs);
    printf("ARC log rts bench: spatial 2000 inserts + 2000 queries %.3f ms; crowd 1000 units moving %.3f ms a tick; new 128x128 field %.3f ms (best of 5)\n", best, g_crowd_ms, g_field_ms);
}

static void draw(float alpha) {
    (void)alpha;
    arc_camera cam = camera();
    arc_set_camera(&cam);
    arc_set_light(arc_v3_make(0.3f, 1, 0.4f), 0xFFF4E8, 0x40485A);
    arc_draw_mesh(m_ground, arc_m4_trs_y(arc_v3_make((float)WORLD * 0.5f, 0, (float)WORLD * 0.5f), 0, arc_v3_make((float)WORLD, 1, (float)WORLD)), 0xFFFFFF);
    for (int w = 0; w < G.nwall; w++) {
        const Wall *wl = &G.wall[w];
        arc_draw_mesh(m_wall, arc_m4_trs_y(arc_v3_make((wl->x0 + wl->x1) * 0.5f, 1.0f, (wl->z0 + wl->z1) * 0.5f), 0, arc_v3_make(wl->x1 - wl->x0, 2.0f, wl->z1 - wl->z0)), 0xFFFFFF);
    }
    if (G.show_flow && G.last_field >= 0) arc_flow_draw(F, G.last_field, 0xE0E060);
    arc_m4 *models = (arc_m4 *)arc_arena_alloc(arc_frame(), sizeof(arc_m4) * (size_t)(G.n ? G.n : 1), 16);
    uint32_t *tints = (uint32_t *)arc_arena_alloc(arc_frame(), sizeof(uint32_t) * (size_t)(G.n ? G.n : 1), 4);
    if (!models || !tints) return;
    for (int t = 0; t < 2; t++) {
        int k = 0;
        for (int i = 0; i < G.n; i++) if (G.team[i] == t) {
            const arc_crowd_unit *u = &G.u[i];
            tints[k] = G.sel[i] ? 0xFFFFA0 : u->stuck ? 0xFF80FF : 0xFFFFFF;
            models[k++] = arc_m4_trs_y(arc_v3_make(u->pos.x, u->pos.y + 0.4f, u->pos.z), 0, arc_v3_make(u->radius * 2, 0.8f, u->radius * 2));
        }
        if (k) arc_draw_mesh_instances(m_unit[t], models, tints, k);
    }
    /* bars over every unit (health: made up from the index, the sample has no combat yet), the drag box, the minimap */
    arc_bar *bars = (arc_bar *)arc_arena_alloc(arc_frame(), sizeof(arc_bar) * (size_t)(G.n ? G.n : 1), 4);
    arc_v3 *dots = (arc_v3 *)arc_arena_alloc(arc_frame(), sizeof(arc_v3) * (size_t)(G.n ? G.n : 1), 4);
    uint32_t *dotc = (uint32_t *)arc_arena_alloc(arc_frame(), sizeof(uint32_t) * (size_t)(G.n ? G.n : 1), 4);
    if (bars && dots && dotc) {
        for (int i = 0; i < G.n; i++) {
            float hp = 0.35f + 0.65f * (float)((i * 37) % 100) / 99.0f;
            bars[i] = (arc_bar){ G.u[i].pos, hp, hp > 0.6f ? 0x40E040u : hp > 0.3f ? 0xE0C040u : 0xE04040u };
            dots[i] = G.u[i].pos;
            dotc[i] = G.sel[i] ? 0xFFFFA0u : G.team[i] ? 0xFF6050u : 0x40A0FFu;
        }
        arc_draw_bars(bars, G.n, 18, 3, 1.3f);
        float mx, my, mw, mh; minimap_rect(&mx, &my, &mw, &mh);
        arc_minimap m = minimap(dots, dotc, G.n);
        arc_draw_minimap(&m, mx, my, mw, mh);
    }
    if (G.drag) arc_draw_select_box(G.drag_from, arc_mouse(), 0x60FF60);
    int moving = 0; for (int i = 0; i < G.n; i++) moving += G.u[i].field >= 0 && !G.u[i].arrived;
    arc_draw_textf(10, 10, 1.5f, 0xFFFFFF, "%d units, %d moving, %d selected", G.n, moving, selected_count());
    arc_draw_text(10, 26, 1.5f, 0xB0B8C8, "drag: select   right-click: order (SHIFT: formation)   WASD / edge: pan   wheel: zoom   Q E: turn   F: flow");
}

static void dump(arc_json *j) {
    int arrived = 0, stuck = 0, moving = 0, inside = 0, sel = 0;
    for (int i = 0; i < G.n; i++) {
        const arc_crowd_unit *u = &G.u[i];
        arrived += u->field >= 0 && u->arrived; stuck += u->stuck; moving += u->field >= 0 && !u->arrived;
        inside += arc_flow_blocked_at(F, u->pos); sel += G.sel[i];
    }
    arc_flow_stats fs = arc_flow_get_stats(F);
    arc_json_int_k(j, "units", G.n);
    arc_json_int_k(j, "selected", sel);
    arc_json_int_k(j, "units_arrived", arrived);
    arc_json_int_k(j, "units_moving", moving);
    arc_json_int_k(j, "units_stuck", stuck);
    arc_json_int_k(j, "units_inside_blocked", inside);
    arc_json_int_k(j, "units_overlapping", overlapping());
    arc_json_int_k(j, "separate_pairs_checked", G.tests_last);
    arc_json_int_k(j, "flow_fields_built", (long long)fs.builds);
    arc_json_int_k(j, "flow_fields", fs.fields);
    arc_json_int_k(j, "flow_blocked_cells", fs.blocked_cells);
    arc_json_int_k(j, "walls", G.nwall);
    arc_json_obj_k(j, "cam");
    arc_json_num_k(j, "x", G.rig.target_now.x); arc_json_num_k(j, "z", G.rig.target_now.z);
    arc_json_num_k(j, "zoom", G.rig.zoom_now); arc_json_num_k(j, "pitch", G.rig.pitch_now); arc_json_num_k(j, "yaw", G.rig.yaw_now);
    arc_json_end(j);
    arc_json_obj_k(j, "spatial_test");
    arc_json_int_k(j, "queries", G.st.queries); arc_json_int_k(j, "mismatches", G.st.mismatches);
    arc_json_int_k(j, "nearest_mismatches", G.st.nearest_mismatches); arc_json_int_k(j, "rect_mismatches", G.st.rect_mismatches);
    arc_json_int_k(j, "pairs_mismatches", G.st.pairs_mismatches);
    arc_json_end(j);
    if (g_bench_ms >= 0) { arc_json_num_k(j, "bench_ms", g_bench_ms); arc_json_num_k(j, "crowd_ms", g_crowd_ms); arc_json_num_k(j, "field_ms", g_field_ms); }
    arc_json_arr_k(j, "first_units");
    for (int i = 0; i < G.n && i < 4; i++) {
        arc_json_obj(j); arc_json_num_k(j, "x", G.u[i].pos.x); arc_json_num_k(j, "z", G.u[i].pos.z);
        arc_json_bool_k(j, "arrived", G.u[i].arrived); arc_json_end(j);
    }
    arc_json_end(j);
}

static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "spawn") && argc >= 1) {
        int n = atoi(argv[0]);
        bool cl = argc >= 2 && !strcmp(argv[1], "cluster");
        float x = argc >= 4 ? (float)atof(argv[2]) : (float)WORLD * 0.5f, z = argc >= 4 ? (float)atof(argv[3]) : (float)WORLD * 0.5f;
        int team = argc >= 5 ? atoi(argv[4]) & 1 : (cl ? 1 : 0);
        if (!cl && argc >= 3) team = atoi(argv[2]) & 1;
        spawn(n, cl, x, z, team);
        return true;
    }
    if (!strcmp(name, "clear")) { G.n = 0; return true; }
    if (!strcmp(name, "look_at") && argc >= 2) { look_at((float)atof(argv[0]), (float)atof(argv[1])); arc_cam_rig_snap(&G.rig); return true; }
    if (!strcmp(name, "minimap_click") && argc >= 2) {
        float x, y, w, h; minimap_rect(&x, &y, &w, &h); arc_v3 p;
        if (minimap_at(arc_v2_make(x + (float)atof(argv[0]) * w, y + (float)atof(argv[1]) * h), &p)) look_at(p.x, p.z);
        return true;
    }
    if (!strcmp(name, "select") && argc >= 1) {
        if (!strcmp(argv[0], "all")) { for (int i = 0; i < G.n; i++) G.sel[i] = 1; return true; }
        if (!strcmp(argv[0], "none")) { memset(G.sel, 0, sizeof G.sel); return true; }
        if (!strcmp(argv[0], "team") && argc >= 2) { int t = atoi(argv[1]); for (int i = 0; i < G.n; i++) G.sel[i] = G.team[i] == t; return true; }
        if (!strcmp(argv[0], "box") && argc >= 5) {
            fill();
            int *ids = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4);
            int k = ids ? arc_spatial_query_rect(&S, (float)atof(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]), (float)atof(argv[4]), ~0u, ids, MAXU) : 0;
            memset(G.sel, 0, sizeof G.sel);
            for (int q = 0; q < k && q < MAXU; q++) G.sel[ids[q]] = 1;
            return true;
        }
        return false;
    }
    if (!strcmp(name, "order") && argc >= 2) { order((float)atof(argv[0]), (float)atof(argv[1]), argc >= 3 && !strcmp(argv[2], "form")); return true; }
    if (!strcmp(name, "stop")) {
        int *ids = (int *)arc_arena_alloc(arc_frame(), sizeof(int) * MAXU, 4);
        if (ids) arc_crowd_order(G.u, ids, selected_ids(ids), -1);
        return true;
    }
    if ((!strcmp(name, "build") || !strcmp(name, "unbuild")) && argc >= 5 && !strcmp(argv[0], "wall")) {
        Wall w = { (float)atof(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]), (float)atof(argv[4]) };
        if (w.x1 < w.x0) { float t = w.x0; w.x0 = w.x1; w.x1 = t; }
        if (w.z1 < w.z0) { float t = w.z0; w.z0 = w.z1; w.z1 = t; }
        if (name[0] == 'b') {
            if (G.nwall >= MAXWALL) return true;
            G.wall[G.nwall++] = w; arc_flow_block_box(F, w.x0, w.z0, w.x1, w.z1, true);
        } else {
            for (int k = 0; k < G.nwall; k++) if (!memcmp(&G.wall[k], &w, sizeof w)) {
                arc_flow_block_box(F, w.x0, w.z0, w.x1, w.z1, false);
                G.wall[k] = G.wall[--G.nwall]; break;
            }
        }
        return true;
    }
    if (!strcmp(name, "spatial_test")) { spatial_test(argc >= 1 ? atoi(argv[0]) : 500); return true; }
    if (!strcmp(name, "bench")) { bench(); return true; }
    return false;
}
/* the game struct, then the flow grid's costs and cache bookkeeping */
static size_t save_state(void *buf, size_t cap) {
    size_t fs = arc_flow_save(F, NULL, 0), need = sizeof G + fs;
    if (cap >= need) { memcpy(buf, &G, sizeof G); arc_flow_save(F, (uint8_t *)buf + sizeof G, fs); }
    return need;
}
static bool load_state(const void *buf, size_t size) {
    if (size < sizeof G) return false;
    memcpy(&G, buf, sizeof G);
    return arc_flow_load(F, (const uint8_t *)buf + sizeof G, size - sizeof G);
}

arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC RTS", .width = 1280, .height = 720, .clear_color = 0x182030, .init = init, .tick = tick,
                      .draw = draw, .dump = dump, .command = command, .save_state = save_state, .load_state = load_state };
}

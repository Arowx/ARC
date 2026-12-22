/* ARC 0.10.35 self-test: flow fields and crowds (RTS request #36). The 100-300 unit scenarios and the timings are in
   samples/rts (tests/rts_check.md, `bench`). Included by test_core.c (after test_v1034.c). */
static void v1035_run(arc_crowd_unit *u, int n, arc_flow f, arc_spatial *s, int ticks) {
    for (int t = 0; t < ticks; t++) { arc_crowd_update(u, n, f, s, NULL, 1.0f / 60.0f); arc_arena_reset(arc_frame()); }
}
static void v1035_init(void) {
    CHECK(ARC_HAS_FLOW == 1035);
    arc_flow f = arc_flow_create(32, 24, arc_v3_make(0, 0, 0), 1.0f, 2);
    CHECK(f.id != 0 && arc_flow_cost(f, 3, 3) == 1 && arc_flow_cost(f, -1, 3) == 0 && arc_flow_cost(f, 32, 0) == 0);
    /* integer distances: straight 1 a cell, diagonal 1.4 */
    int k = arc_flow_field(f, arc_v3_make(10.5f, 0, 0.5f), 0);
    CHECK(k == 0 && arc_flow_get_stats(f).builds == 1);
    CHECK(arc_flow_distance(f, k, arc_v3_make(0.5f, 0, 0.5f)) == 10.0f);
    CHECK(arc_flow_distance(f, k, arc_v3_make(5.5f, 0, 5.5f)) == 7.0f);
    CHECK(arc_flow_distance(f, k, arc_v3_make(10.2f, 0, 0.9f)) == 0.0f);
    arc_v2 d = arc_flow_dir(f, k, arc_v3_make(0.5f, 0, 0.5f)); CHECK(d.x == 1.0f && d.y == 0.0f);
    d = arc_flow_dir(f, k, arc_v3_make(10.5f, 0, 0.5f)); CHECK(d.x == 0 && d.y == 0);
    /* shared: the same goal cell and radius is the same field, not built again */
    CHECK(arc_flow_field(f, arc_v3_make(10.1f, 0, 0.2f), 0) == k && arc_flow_get_stats(f).builds == 1);
    /* a cost change marks it; the next use rebuilds once */
    arc_flow_set_cost(f, 5, 0, 0); arc_flow_set_cost(f, 5, 1, 0);
    CHECK(arc_flow_get_stats(f).dirty == 1 && arc_flow_get_stats(f).builds == 1);
    float dd = arc_flow_distance(f, k, arc_v3_make(0.5f, 0, 0.5f));
    /* round (5,0) and (5,1): 2 diagonals + 3 straight up to (5,2), (6,2), then 2 diagonals + 2 straight: 116 = 11.6 */
    CHECK(arc_flow_get_stats(f).builds == 2 && dd > 11.59f && dd < 11.61f);
    /* no corner cutting: two blocked cells meeting at a corner close the diagonal */
    arc_flow g = arc_flow_create(8, 8, arc_v3_make(0, 0, 0), 1.0f, 4);
    arc_flow_set_cost(g, 4, 3, 0); arc_flow_set_cost(g, 3, 4, 0);
    int kg = arc_flow_field(g, arc_v3_make(4.5f, 0, 4.5f), 0);
    CHECK(arc_flow_distance(g, kg, arc_v3_make(3.5f, 0, 3.5f)) > 1.4f);
    CHECK(!arc_flow_line_clear(g, arc_v3_make(3.5f, 0, 3.5f), arc_v3_make(4.5f, 0, 4.5f)));
    CHECK(arc_flow_line_clear(g, arc_v3_make(0.5f, 0, 0.5f), arc_v3_make(7.5f, 0, 0.5f)));
    CHECK(!arc_flow_line_clear(g, arc_v3_make(0.5f, 0, 4.5f), arc_v3_make(7.5f, 0, 4.5f)));
    /* a goal in a blocked area: next to it (0.10.39: every side, test_v1039.c); an enclosed area is unreachable */
    arc_flow_block_box(g, 5, 5, 8, 8, true);
    CHECK(arc_flow_cost(g, 6, 6) == 0 && arc_flow_cost(g, 4, 6) == 1 && arc_flow_get_stats(g).blocked_cells == 11);
    int kb = arc_flow_field(g, arc_v3_make(7.5f, 0, 7.5f), 0);
    CHECK(arc_flow_distance(g, kb, arc_v3_make(4.5f, 0, 7.5f)) == 0.0f || arc_flow_distance(g, kb, arc_v3_make(7.5f, 0, 4.5f)) == 0.0f);
    arc_flow_block_box(g, 5, 5, 8, 8, false);
    CHECK(arc_flow_cost(g, 6, 6) == 1);
    /* the least recently used field is recycled when all are in use */
    int k2 = arc_flow_field(f, arc_v3_make(20.5f, 0, 20.5f), 1.5f);
    CHECK(k2 == 1);
    arc_flow_dir(f, k2, arc_v3_make(1, 0, 1));
    int k3 = arc_flow_field(f, arc_v3_make(2.5f, 0, 20.5f), 0);
    CHECK(k3 == 0 && arc_flow_get_stats(f).evictions == 1);
    /* save / load: costs and bookkeeping come back, the fields are recomputed without counting as builds */
    static uint8_t buf[8192];
    size_t sz = arc_flow_save(f, buf, sizeof buf);
    CHECK(sz > 0 && sz <= sizeof buf);
    uint32_t builds = arc_flow_get_stats(f).builds;
    float before = arc_flow_distance(f, k2, arc_v3_make(1.5f, 0, 1.5f));
    arc_flow_set_cost(f, 6, 6, 0);
    CHECK(arc_flow_load(f, buf, sz) && arc_flow_cost(f, 6, 6) == 1 && arc_flow_cost(f, 5, 0) == 0);
    CHECK(arc_flow_distance(f, k2, arc_v3_make(1.5f, 0, 1.5f)) == before && arc_flow_get_stats(f).builds == builds);
    CHECK(!arc_flow_load(g, buf, sz));   /* (another size of grid) */
    arc_flow_destroy(f); arc_flow_destroy(g);
    /* crowds: 60 units cross a 40 x 20 field with a wall in the middle, twice, with the same results */
    static uint8_t mem[1 << 16]; arc_arena a; arc_arena_init(&a, mem, sizeof mem);
    arc_spatial s; CHECK(arc_spatial_init(&s, &a, 64, 2.0f, 0, 0, 40, 20));
    static arc_crowd_unit runs[2][60];
    for (int r = 0; r < 2; r++) {
        arc_flow c = arc_flow_create(40, 20, arc_v3_make(0, 0.5f, 0), 1.0f, 0);
        arc_flow_block_box(c, 18, 0, 20, 14, true);
        arc_crowd_unit *u = runs[r];
        memset(u, 0, sizeof runs[r]);
        for (int i = 0; i < 60; i++) {
            u[i].pos = arc_v3_make(2.0f + (float)(i % 6) * 1.1f, 0, 2.0f + (float)(i / 6) * 1.1f);
            u[i].radius = 0.45f; u[i].speed = 6; u[i].accel = 30; u[i].mask = 1; u[i].field = -1; u[i].hold = u[i].pos;
        }
        int fld = arc_flow_field(c, arc_v3_make(35, 0, 5), 3.0f);
        arc_crowd_order(u, NULL, 60, fld);
        v1035_run(u, 60, c, &s, 900);
        int arrived = 0, overl = 0, inside = 0, stuck = 0;
        for (int i = 0; i < 60; i++) {
            arrived += u[i].arrived; stuck += u[i].stuck; inside += arc_flow_blocked_at(c, u[i].pos);
            for (int j = i + 1; j < 60; j++) {
                float dx = u[j].pos.x - u[i].pos.x, dz = u[j].pos.z - u[i].pos.z;
                if (arc_sqrtf(dx * dx + dz * dz) < 0.9f - 0.02f) overl++;
            }
        }
        CHECK(arrived == 60 && overl == 0 && inside == 0 && stuck == 0 && u[0].pos.y == 0.5f);
        arc_flow_destroy(c);
    }
    CHECK(!memcmp(runs[0], runs[1], sizeof runs[0]));
    /* formation: n distinct slots spaced as asked around the goal; the front row toward the goal */
    arc_v3 slots[60];
    arc_crowd_formation(runs[0], NULL, 60, arc_v3_make(10, 0, 10), 1.5f, slots);
    float cx = 0, cz = 0, mind = 1e9f;
    for (int i = 0; i < 60; i++) {
        cx += slots[i].x; cz += slots[i].z;
        for (int j = i + 1; j < 60; j++) { float dx = slots[j].x - slots[i].x, dz = slots[j].z - slots[i].z, dj = arc_sqrtf(dx * dx + dz * dz); if (dj < mind) mind = dj; }
    }
    CHECK(mind > 1.49f && cx / 60 > 9.0f && cx / 60 < 11.0f && cz / 60 > 9.0f && cz / 60 < 11.0f);
    /* hold position: idle units pushed by a mover walk back */
    arc_flow h = arc_flow_create(20, 20, arc_v3_make(0, 0, 0), 1.0f, 0);
    arc_crowd_unit two[2]; memset(two, 0, sizeof two);
    two[0].pos = arc_v3_make(5, 0, 10); two[1].pos = arc_v3_make(10, 0, 10.1f);
    for (int i = 0; i < 2; i++) { two[i].radius = 0.5f; two[i].speed = 5; two[i].mask = 1; two[i].field = -1; two[i].hold = two[i].pos; }
    arc_crowd_order(two, (int[]){ 0 }, 1, arc_flow_field(h, arc_v3_make(15.5f, 0, 10.5f), 0));
    v1035_run(two, 2, h, &s, 600);
    CHECK(two[0].arrived && !two[1].displaced);
    CHECK(two[1].pos.x > 9.8f && two[1].pos.x < 10.2f && two[1].pos.z > 9.9f && two[1].pos.z < 10.3f);
    arc_flow_destroy(h);
}

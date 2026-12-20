/* ARC 0.10.34 self-test: arc_spatial, the grid spatial hash (RTS request #35), against brute force; and
   arc_nav_agents_separate_ex. The 2000-unit checks and the timing are in samples/rts (`spatial_test`, `bench`).
   Included by test_core.c (after test_v1033.c). */
static int v1034_brute(const float *px, const float *pz, const float *pr, const uint32_t *pm, int n, float x, float z, float r, uint32_t mask, int *out) {
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (!(pm[i] & mask)) continue;
        float dx = px[i] - x, dz = pz[i] - z, t = r + pr[i];
        if (dx * dx + dz * dz <= t * t) out[k++] = i;
    }
    return k;
}
static bool v1034_even(int id, void *u) { (void)u; return !(id & 1); }
static void v1034_init(void) {
    CHECK(ARC_HAS_SPATIAL == 1034);
    static uint8_t mem[1 << 18]; arc_arena a; arc_arena_init(&a, mem, sizeof mem);
    arc_spatial s;
    CHECK(!arc_spatial_init(&s, &a, 0, 1, 0, 0, 10, 10) && !arc_spatial_init(&s, &a, 10, 0, 0, 0, 10, 10) && !arc_spatial_init(&s, &a, 10, 1, 5, 0, 5, 10));
    CHECK(arc_spatial_init(&s, &a, 300, 3.0f, -20, -20, 20, 20) && s.gw == 14 && s.gh == 14);
    /* empty */
    int out[300], ref[300];
    CHECK(arc_spatial_query_radius(&s, 0, 0, 5, ~0u, out, 300) == 0 && arc_spatial_nearest(&s, 0, 0, 5, ~0u, NULL, NULL) == -1);
    /* 250 circles, some outside the bounds, mixed radii and masks; ids = index * 3 so sorting by id is visible */
    static float px[250], pz[250], pr[250]; static uint32_t pm[250];
    arc_rng g; arc_rng_seed(&g, 99, 1);
    for (int i = 0; i < 250; i++) {
        px[i] = arc_rng_float(&g) * 56 - 28; pz[i] = arc_rng_float(&g) * 56 - 28;
        pr[i] = (i % 7 == 0) ? 2.5f : arc_rng_float(&g) * 0.8f; pm[i] = 1u << (i % 3);
    }
    for (int i = 249; i >= 0; i--) arc_spatial_insert(&s, i * 3, px[i], pz[i], pr[i], pm[i]);   /* inserted backwards */
    int bad = 0;
    for (int q = 0; q < 200; q++) {
        float x = arc_rng_float(&g) * 60 - 30, z = arc_rng_float(&g) * 60 - 30, r = arc_rng_float(&g) * 9;
        uint32_t m = (uint32_t)(q % 7) + 1;
        int n = arc_spatial_query_radius(&s, x, z, r, m, out, 300), nb = v1034_brute(px, pz, pr, pm, 250, x, z, r, m, ref);
        if (n != nb) bad++;
        else for (int k = 0; k < n; k++) if (out[k] != ref[k] * 3) { bad++; break; }
        /* nearest, with and without a filter */
        int best = -1; float bd = 0;
        for (int i = 0; i < 250; i++) {
            if (!(pm[i] & m) || ((i * 3) & 1)) continue;
            float dx = px[i] - x, dz = pz[i] - z, d = sqrtf(dx * dx + dz * dz) - pr[i];
            if (d <= r && (best < 0 || d < bd)) { best = i; bd = d; }
        }
        if (arc_spatial_nearest(&s, x, z, r, m, v1034_even, NULL) != (best < 0 ? -1 : best * 3)) bad++;
    }
    CHECK(bad == 0);
    /* a capped list still returns the full count, and keeps the lowest ids */
    int full = arc_spatial_query_radius(&s, 0, 0, 30, ~0u, out, 300);
    int few = arc_spatial_query_radius(&s, 0, 0, 30, ~0u, ref, 5);
    CHECK(full == few && full > 100 && !memcmp(out, ref, sizeof(int) * 5) && out[0] == 0);
    /* rect: circles touching it */
    int nr = arc_spatial_query_rect(&s, 5, 5, -5, -5, ~0u, out, 300), nb = 0;   /* (corners in any order) */
    for (int i = 0; i < 250; i++) {
        float cx = px[i] < -5 ? -5 : px[i] > 5 ? 5 : px[i], cz = pz[i] < -5 ? -5 : pz[i] > 5 ? 5 : pz[i];
        if ((px[i] - cx) * (px[i] - cx) + (pz[i] - cz) * (pz[i] - cz) <= pr[i] * pr[i]) ref[nb++] = i * 3;
    }
    int rs = 0; for (int i = 1; i < nb; i++) if (ref[i] < ref[i - 1]) rs++;
    CHECK(rs == 0 && nr == nb && !memcmp(out, ref, sizeof(int) * (size_t)nb));
    /* pairs: every overlap once, (lower, higher), sorted */
    static int pairs[4000][2];
    int np = arc_spatial_pairs(&s, ~0u, pairs, 4000), bp = 0; bool ok = np <= 4000;
    for (int i = 0; i < 250 && ok; i++) for (int j = i + 1; j < 250; j++) {
        float dx = px[j] - px[i], dz = pz[j] - pz[i], t = pr[i] + pr[j];
        if (!(dx * dx + dz * dz < t * t)) continue;
        if (bp >= np || pairs[bp][0] != i * 3 || pairs[bp][1] != j * 3) { ok = false; break; }
        bp++;
    }
    CHECK(ok && bp == np && np > 10);
    CHECK(arc_spatial_pairs(&s, 1, pairs, 4000) < np);   /* the mask narrows them */
    arc_spatial_stats st = arc_spatial_get_stats(&s);
    CHECK(st.items == 250 && st.cells == 196 && st.cells_used > 50 && st.largest_cell >= 2 && st.tests > 0 && st.dropped == 0);
    /* full: dropped, counted; clear empties */
    for (int i = 0; i < 60; i++) arc_spatial_insert(&s, 1000 + i, 0, 0, 0.1f, 1);
    CHECK(s.n == 300 && s.dropped == 10);
    arc_spatial_clear(&s);
    CHECK(s.n == 0 && arc_spatial_query_radius(&s, 0, 0, 50, ~0u, out, 300) == 0);
    /* same results on a second fill in the same order */
    arc_spatial_insert(&s, 5, 1, 1, 0.5f, 1); arc_spatial_insert(&s, 2, 1.2f, 1, 0.5f, 1); arc_spatial_insert(&s, 5, 1.1f, 1.1f, 0.5f, 1);
    CHECK(arc_spatial_query_radius(&s, 1, 1, 1, 1, out, 10) == 3 && out[0] == 2 && out[1] == 5 && out[2] == 5);
    CHECK(arc_spatial_nearest(&s, 1.2f, 1, 0, 1, NULL, NULL) == 2);
    /* separate_ex: on an open floor, a packed crowd spreads with far fewer pair tests than n^2 / 2 */
    arc_navmesh nm = arc_navmesh_create(NULL);
    arc_v3 quad[6] = { { 0, 0, 0 }, { 0, 0, 40 }, { 40, 0, 40 }, { 0, 0, 0 }, { 40, 0, 40 }, { 40, 0, 0 } };
    arc_navmesh_add_triangles(nm, quad, 6);
    CHECK(arc_navmesh_build(nm));
    static arc_nav_agent ag[200];
    for (int i = 0; i < 200; i++) arc_nav_agent_init(&ag[i], arc_v3_make(20 + arc_rng_float(&g) * 3, 0, 20 + arc_rng_float(&g) * 3), 3, 0.3f);
    arc_spatial s2; CHECK(arc_spatial_init(&s2, &a, 200, 1.0f, 0, 0, 40, 40));
    int first = 0, last = 0;
    for (int t = 0; t < 120; t++) { int p = arc_nav_agents_separate_ex(ag, 200, nm, &s2); if (!t) first = p; last = p; }
    int over = 0;
    for (int i = 0; i < 200; i++) for (int j = i + 1; j < 200; j++) {
        float dx = ag[j].pos.x - ag[i].pos.x, dz = ag[j].pos.z - ag[i].pos.z;
        if (sqrtf(dx * dx + dz * dz) < 0.6f - 0.05f) over++;
    }
    CHECK(first > 100 && last < first && over < 10 && s2.tests[0] < 199 * 200 / 2);
    CHECK(arc_nav_agents_separate_ex(ag, 200, nm, NULL) == 199 * 200 / 2);
    arc_navmesh_destroy(nm);
}

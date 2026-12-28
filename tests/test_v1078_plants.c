/* ARC 0.10.78 self-test: wind and plants. The sway (still without wind, never past what culling allows for, no jumps), every plant and its simpler
   versions, scatters in groups and with circles kept free, floras, and the same picture with and without culling in a storm. Included by test_core.c. */
static float t78_h(float x, float z) { return 2 + sinf(x * 0.08f) * 1.5f + cosf(z * 0.07f) * 1.5f - 6 * expf(-((x - 20) * (x - 20) + z * z) / 150); }
static uint8_t *t78_shot(arc_terrain t, arc_flora fl, bool cull, int *w, int *h) {
    const char *a[2] = { "cull", cull ? "on" : "off" }; arc__cull_command(2, a);
    arc__gfx_begin(); arc_camera c = { { 0, 5.5f, -28 }, { 4, 4, 0 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 300 }; arc_set_camera(&c); arc_set_light(arc_v3_make(0.5f, 0.6f, -0.4f), 0xFFFFFF, 0x505050); arc_set_shadows(arc_v3_make(0, 0, -10), 30, 1024);
    arc_push_plants(arc_v3_make(1, 3, -24), 1.5f); arc_terrain_draw(t, 0x80A060); arc_flora_draw(fl); arc__gfx_end(true); return arc__gfx_read_frame(w, h);
}
static void v1078_tick(int f) {
    if (f != 18) return;
    arc_v3 w = arc_wind(); CHECK(w.x > 0 && w.y == 0); arc_set_wind(90, 10); w = arc_wind(); CHECK(fabsf(w.x) < 1e-4f && fabsf(w.z - 10) < 1e-4f); arc_set_wind(0, NAN); w = arc_wind(); CHECK(w.x == 0 && w.z == 0); arc_set_wind(0, -3); CHECK(arc_wind().x == 0);
    /* the sway itself */
    arc_rng r; arc_rng_seed(&r, 78, 1); int far_out = 0, moved = 0, base = 0; float jump = 0;
    for (int i = 0; i < 4000; i++) {
        float wds[ARC__SWAY_N * 4]; memset(wds, 0, sizeof wds); float a = arc_rng_rangef(&r, 0, 6.28f); wds[0] = cosf(a); wds[1] = sinf(a); wds[2] = arc_rng_rangef(&r, 0, 1.6f); for (int k = 0; k < 4; k++) wds[4 + k] = arc_rng_rangef(&r, 0, 6.28f);
        float s = arc_rng_rangef(&r, 0.5f, 2), ly = arc_rng_rangef(&r, 0, 8), k = arc_rng_rangef(&r, 0.01f, 0.5f) / 8, fl = arc_rng_rangef(&r, 0.0001f, 0.03f); arc_m4 m = arc_m4_trs_y(arc_v3_make(arc_rng_rangef(&r, -50, 50), 1, arc_rng_rangef(&r, -50, 50)), a, arc_v3_make(s, s, s));
        arc_v3 p = arc_m4_mul_point(m, arc_v3_make(0.3f, ly, 0.1f)), q = arc__sway(wds, p, m.m, ly, k, fl, 1), d = arc_v3_sub(q, p); float A = wds[2], most = (2.3f * A * k * ly * ly + fl * ly * (0.15f + A)) * s + 1e-4f;
        if (fabsf(d.x) > most || fabsf(d.z) > most || d.y > most || d.y < -arc_maxf(most, 0.61f * ly * s)) far_out++;
        if (A > 0.3f && ly > 2 && d.x * wds[0] + d.z * wds[1] > 0) moved++;
        q = arc__sway(wds, arc_m4_mul_point(m, arc_v3_make(0.3f, 0, 0.1f)), m.m, 0, k, fl, 1); base += arc_v3_dist(q, arc_m4_mul_point(m, arc_v3_make(0.3f, 0, 0.1f))) < 1e-5f;
        float w2[ARC__SWAY_N * 4]; memcpy(w2, wds, sizeof w2); for (int z = 0; z < 4; z++) { static const float RATE[4] = { 0.9f, 0.23f, 1.9f, 5.3f }; w2[4 + z] += RATE[z] / 60; } w2[2] += 0.01f; jump = arc_maxf(jump, arc_v3_dist(arc__sway(w2, p, m.m, ly, k, fl, 1), arc__sway(wds, p, m.m, ly, k, fl, 1)) / (ly * s + 0.1f));
    }
    CHECK(far_out == 0 && base == 4000 && moved > 2200 && jump < 0.03f);
    { float wds[ARC__SWAY_N * 4] = { 1, 0, 0, 1 }; wds[8] = -0.5f; wds[9] = 0; wds[10] = 0; wds[11] = 1; arc_m4 m = arc_m4_identity(); arc_v3 p = arc_v3_make(0, 0.4f, 0), q = arc__sway(wds, p, m.m, 0.4f, -1, 0.0001f, 1); CHECK(q.x > 0.1f && q.y < 0.4f && q.y > 0.1f); q = arc__sway(wds, p, m.m, 0.4f, 1, 0.0001f, 1); CHECK(q.x < 0.001f); }
    /* every plant */
    for (int k = 0; k < ARC_PLANT_COUNT; k++) {
        arc_plant_desc d = { .kind = (arc_plant_kind)k, .seed = 5 }; arc_mesh a = arc_plant_make(&d), b = arc_plant_make(&d); d.seed = 6; arc_mesh c = arc_plant_make(&d); d.height = 3; arc_mesh e = arc_plant_make(&d);
        arc_v3 lo, hi, lo2, hi2, lo3, hi3; arc_mesh_bounds(a, &lo, &hi); arc_mesh_bounds(b, &lo2, &hi2); CHECK(a.id && b.id && c.id && e.id && !memcmp(&lo, &lo2, sizeof lo) && !memcmp(&hi, &hi2, sizeof hi) && arc_mesh_triangles(a) == arc_mesh_triangles(b)); arc_mesh_bounds(c, &lo3, &hi3); CHECK(memcmp(&hi, &hi3, sizeof hi) != 0);
        CHECK(lo.y > -0.25f * hi.y && hi.y > 0.2f && hi.y < 14 && hi.x - lo.x > 0.1f && hi.x - lo.x < 12); arc_mesh_bounds(e, &lo3, &hi3); CHECK(hi3.y > 1.5f && hi3.y < 4.5f);
        int t = arc_mesh_triangles(a); CHECK(t > 10 && t < 1500); arc_plant_destroy(a); arc_plant_destroy(b); arc_plant_destroy(c); arc_plant_destroy(e);
    }
    { arc_mesh z = arc_plant_make(NULL); CHECK(z.id != 0); arc_plant_destroy(z); arc_plant_destroy((arc_mesh){ 0 }); }
    /* scatters and floras */
    enum { N = 65 }; static float ht[N * N]; for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) ht[j * N + i] = t78_h((float)i * 2 - 64, (float)j * 2 - 64);
    arc_texture l = arc_texture_create(2, 2, (const uint8_t[16]){ 90, 120, 60, 128, 90, 120, 60, 128, 90, 120, 60, 128, 90, 120, 60, 128 }, true); arc_terrain t = arc_terrain_create(&(arc_terrain_desc){ .heights = ht, .samples_x = N, .samples_z = N, .size_x = 128, .size_z = 128, .origin = { -64, 0, -64 }, .layers = { l }, .layer_count = 1 });
    arc_mesh cube = arc_mesh_cube(0xFFFFFF); arc_scatter_desc sd = { .mesh = cube, .density = 1, .layer = -1, .slope_max = 80, .seed = 3 }; arc_scatter s0 = arc_scatter_create(t, &sd); sd.clump = 1; sd.clump_size = 20; arc_scatter s1 = arc_scatter_create(t, &sd); sd.clump = 0; sd.keep_off[0] = arc_v3_make(5, 12, -7); sd.keep_off_count = 1; arc_scatter s2 = arc_scatter_create(t, &sd);
    int n0 = arc_scatter_count(s0), n1 = arc_scatter_count(s1), n2 = arc_scatter_count(s2), in = 0; CHECK(n0 > 15000 && n1 > n0 / 5 && n1 < n0 * 4 / 5 && n2 < n0 && n2 > n0 - 600); for (int i = 0; i < n2; i++) { arc_m4 m = arc_scatter_matrix(s2, i); float dx = m.m[12] - 5, dz = m.m[14] + 7; in += dx * dx + dz * dz < 144; } CHECK(in == 0); arc_scatter_destroy(s0); arc_scatter_destroy(s1); arc_scatter_destroy(s2); arc_mesh_destroy(cube);
    arc_flora_desc fd = { .seed = 2, .layer = -1, .water = true, .water_y = 0, .keep_off = { { 0, 4, -28 } }, .keep_off_count = 1 }; uint32_t id0 = 0;
    for (int k = 0; k < ARC_FLORA_COUNT; k++) {
        fd.kind = (arc_flora_kind)k; arc_flora fl = arc_flora_create(t, &fd); int nt = arc_flora_tree_count(fl), bad = 0; CHECK(fl.id && nt > 5 && arc_flora_count(fl) > 3000);
        for (int i = 0; i < nt; i++) { arc_flora_trunk q = arc_flora_tree(fl, i); bad += q.pos.y < 0.4f || q.radius <= 0 || q.radius > 1 || q.height < 2 || fabsf(q.pos.y - arc_terrain_height(t, q.pos.x, q.pos.z)) > 0.1f || arc_v3_dist(arc_v3_make(q.pos.x, 0, q.pos.z), arc_v3_make(0, 0, -28)) < 4; } CHECK(bad == 0 && arc_flora_tree(fl, nt).radius == 0 && arc_flora_tree(fl, -1).radius == 0);
        if (k == ARC_FLORA_WOODLAND) {   /* the same picture whatever is left out, in a storm */
            arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_fog(0, 0, 0); arc_set_wind(200, 18); int W, H, diff = 0, n; uint8_t *a = t78_shot(t, fl, true, &W, &H), *b = t78_shot(t, fl, false, &W, &H); n = W * H; CHECK(a && b); if (a && b) for (int i = 0; i < n; i++) diff += memcmp(a + i * 4, b + i * 4, 3) != 0; CHECK(diff == 0);
            arc_set_wind(200, 0); uint8_t *c = t78_shot(t, fl, true, &W, &H); int still = 0; if (a && c) for (int i = 0; i < n; i++) still += memcmp(a + i * 4, c + i * 4, 3) == 0; CHECK(still < n * 95 / 100); free(a); free(b); free(c); arc_set_shadows(arc_v3_make(0, 0, 0), 0, 256); const char *on[2] = { "cull", "on" }; arc__cull_command(2, on);
        }
        int c0 = arc_flora_count(fl); arc_flora_rebuild(fl); CHECK(arc_flora_count(fl) == c0); arc_flora_destroy(fl); CHECK(arc_flora_count(fl) == 0);
        arc_mesh probe = arc_mesh_cube(0); if (!k) id0 = probe.id; else CHECK(probe.id <= id0 + 80); arc_mesh_destroy(probe);   /* (nothing is left behind) */
    }
    fd.trees = -1; fd.kind = ARC_FLORA_MEADOW; { arc_flora fl = arc_flora_create(t, &fd); CHECK(arc_flora_tree_count(fl) == 0 && arc_flora_count(fl) > 3000); arc_flora_destroy(fl); } CHECK(arc_flora_create((arc_terrain){ 0 }, &fd).id == 0);
    arc_terrain_destroy(t); arc_texture_destroy(l); arc_set_wind(0, 2.5f);
}

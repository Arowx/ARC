/* ARC 0.10.82 self-test: the sea's waves (bounds, slopes, where rays meet them, how the shore calms them), what floats and what sinks, rivers (downhill only,
   between their banks, on into the sea, carrying things along), nothing left behind. Included by test_core.c. */
static void v1082_tick(int f) {
    if (f != 18) return;
    arc_water w = arc_water_default(); arc_water_spot s, a, b; CHECK(arc_water_at(&w, 3, 4, &s) && s.y == 0 && s.normal.y == 1);
    arc_water_wind(&w, 0); float calm = w.swell; arc_water_wind(&w, 15); CHECK(calm < 0.05f && w.swell > 1 && w.swell < 2 && w.whitecaps > 0.5f);
    w.level = 2; w.swell = 2; float lo = 1e9f, hi = -1e9f; double sum = 0; int bad = 0, off = 0; arc__water_surf S; memset(&S, 0, sizeof S); arc__water_field(&w, &S); arc__sea_fill(&w, arc_time(), &S);
    for (int i = 0; i < 4000; i++) {
        float x = (float)(i % 63) * 3.1f - 90, z = (float)(i / 63) * 2.7f - 80, e = 0.02f; arc_water_at(&w, x, z, &s); lo = arc_minf(lo, s.y); hi = arc_maxf(hi, s.y); sum += (double)s.y;
        arc_water_at(&w, x + e, z, &a); arc_water_at(&w, x - e, z, &b); bad += fabsf((a.y - b.y) / (2 * e) + s.normal.x / s.normal.y) > 0.03f;
        float O[3] = { x, 6, z }, D[3] = { 0.8f, -0.6f * (float)(1 + i % 5) / 5, 0 }; D[0] = sqrtf(1 - D[1] * D[1]); float t = arc__sea_hit(&S, O, D); if (t < 0) off++; else { float y = O[1] + D[1] * t - 2; off += fabsf(y - arc__sea_height(&S, x + D[0] * t, z, t * D[0])) > 0.06f; }
    }
    CHECK(lo >= 1.2f && hi <= 3.26f && hi - lo > 1.2f && fabs(sum / 4000 - 2) < 0.12); CHECK(bad == 0); CHECK(off < 12);
    { float O[3] = { 0, 1.0f, 0 }, D[3] = { 1, 0, 0 }; CHECK(arc__sea_hit(&S, O, D) < 0); O[1] = 9; D[0] = 0.8f; D[1] = 0.6f; CHECK(arc__sea_hit(&S, O, D) < 0); }   /* from under water, and up into the sky: nothing */
    arc_m4 m = arc_water_float(&w, arc_v3_make(5, 0, 5), 0.7f, 5, 2); arc_v3 r = arc_v3_make(m.m[0], m.m[1], m.m[2]), u = arc_v3_make(m.m[4], m.m[5], m.m[6]), fw = arc_v3_make(m.m[8], m.m[9], m.m[10]);
    CHECK(fabsf(arc_v3_dot(r, u)) < 1e-4f && fabsf(arc_v3_dot(u, fw)) < 1e-4f && fabsf(arc_v3_len(u) - 1) < 1e-4f && u.y > 0.7f && fabsf(m.m[13] - 2) < 1.3f);
    { float hg[64]; for (int i = 0; i < 64; i++) hg[i] = (float)(3 - i % 8); arc_texture sh = arc_water_shore_bake(hg, 8, 8, 0, 0, 70, 70, 0, 40, (arc_texture){ 0 }); arc_water c = w; c.level = 0; c.shore_sdf = sh; c.shore_reach = 40; c.shore_x1 = c.shore_z1 = 70; float at = 0, far_ = 0;   /* a beach: land up to x = 30 */
      for (int i = 0; i < 40; i++) { arc_water_at(&c, 30.5f, 5 + (float)i, &s); at = arc_maxf(at, fabsf(s.y)); arc_water_at(&c, 200, 5 + (float)i, &s); far_ = arc_maxf(far_, fabsf(s.y)); } CHECK(at < 0.12f && far_ > 0.3f); arc_texture_destroy(sh); }
    /* floating: by weight, upright in still water, on the surface in waves (time stands still in here, so it slides down them); the heavy one sinks */
    arc_physics ph = arc_physics_create(NULL); arc_water pool = arc_water_default(); int c1 = arc_physics_add(ph, &(arc_body_desc){ .shape = ARC_SHAPE_BOX, .size = { 0.5f, 0.5f, 0.5f }, .mass = 400, .pos = { 0, 1, 0 } }), c2 = arc_physics_add(ph, &(arc_body_desc){ .shape = ARC_SHAPE_SPHERE, .size = { 0.4f, 0, 0 }, .mass = 60, .pos = { 5, 1, 0 } }), c3 = arc_physics_add(ph, &(arc_body_desc){ .shape = ARC_SHAPE_BOX, .size = { 0.5f, 0.5f, 0.5f }, .mass = 2500, .pos = { 10, 1, 0 } });
    for (int i = 0; i < 600; i++) { arc_physics_float(ph, &pool, (arc_river){ 0 }); arc_physics_step(ph, arc_dt()); }
    CHECK(fabsf(arc_physics_pos(ph, c1).y - 0.1f) < 0.03f && fabsf(arc_physics_vel(ph, c1).y) < 0.02f); CHECK(arc_physics_pos(ph, c2).y > 0.1f && arc_physics_pos(ph, c2).y < 0.4f); CHECK(arc_physics_pos(ph, c3).y < -8);
    CHECK(arc_physics_sleeping(ph, c1)); pool.swell = 1.5f; for (int i = 0; i < 300; i++) { arc_physics_float(ph, &pool, (arc_river){ 0 }); arc_physics_step(ph, arc_dt()); }
    { arc_v3 p = arc_physics_pos(ph, c1); arc_water_at(&pool, p.x, p.z, &s); CHECK(fabsf(p.y - s.y) < 0.6f && !arc_physics_sleeping(ph, c1)); }
    arc_physics_destroy(ph);
    /* rivers */
    arc_mesh probe = arc_mesh_cube(0); uint32_t top = probe.id; arc_mesh_destroy(probe);
    for (int k = 0; k < 3; k++) {
        static const arc_land_kind KIND[3] = { ARC_LAND_ISLAND, ARC_LAND_BASIN, ARC_LAND_MOUNTAINS }; arc_terrain t = arc_land_create(&(arc_land_desc){ .kind = KIND[k], .seed = 4, .size = 300, .samples = 193 }); arc_river rv = arc_river_create(t, &(arc_river_desc){ .streams = 4 }); int n = arc_river_streams(rv); CHECK(n >= 2 && n <= 4);
        static arc_v3 p[2048]; static float wd[2048]; int up = 0, dry = 0, lost = 0, spill = 0, all = 0, back = 0;
        for (int q = 0; q < n; q++) {
            int c = arc_river_points(rv, q, p, wd, 2048); CHECK(c > 20 && c < 2048); float fell = p[0].y - p[c - 1].y; CHECK(fell > 4); if (k < 2) CHECK(p[c - 1].y >= 0);
            for (int i = 1; i + 1 < c; i++) {
                all++; up += p[i].y > p[i - 1].y + 1e-4f; dry += arc_terrain_height(t, p[i].x, p[i].z) > p[i].y; arc_water_spot at; if (!arc_river_at(rv, p[i].x, p[i].z, &at)) { lost++; continue; }
                arc_v3 d = arc_v3_norm(arc_v3_sub(p[i + 1], p[i - 1])); back += arc_v3_dot(d, at.flow) <= 0 && q == 0; if (i * 10 < c * 6 && i > 5) for (int e = -1; e <= 1; e += 2) { float x = p[i].x + d.z * wd[i] * 1.1f * (float)e, z = p[i].z - d.x * wd[i] * 1.1f * (float)e; spill += arc_terrain_height(t, x, z) < p[i].y - 0.1f && !arc_river_at(rv, x, z, NULL); }
            }
        }
        CHECK(up == 0 && lost == 0 && back == 0); CHECK(dry * 50 < all); CHECK(spill * 25 < all);
        if (k == 0) {   /* a barrel in the first one goes down it */
            int c = arc_river_points(rv, 0, p, wd, 2048), i = c / 2; arc_physics w2 = arc_physics_create(NULL); int o = arc_physics_add(w2, &(arc_body_desc){ .shape = ARC_SHAPE_SPHERE, .size = { 0.3f, 0, 0 }, .mass = 40, .pos = { p[i].x, p[i].y, p[i].z } }); for (int e = 0; e < 240; e++) { arc_physics_float(w2, NULL, rv); arc_physics_step(w2, arc_dt()); }
            arc_v3 at = arc_physics_pos(w2, o); CHECK(at.y < p[i].y - 0.05f && arc_v3_dist(at, p[i]) > 3); arc_physics_destroy(w2);
        }
        arc_river_destroy(rv); arc_terrain_destroy(t); CHECK(!arc_river_at(rv, 0, 0, NULL) && arc_river_streams(rv) == 0);
    }
    probe = arc_mesh_cube(0); CHECK(probe.id == top); arc_mesh_destroy(probe); CHECK(arc_river_create((arc_terrain){ 0 }, NULL).id == 0);
}

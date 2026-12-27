/* ARC 0.10.68 self-test: shadow casters left out (src/arc_cull.c, shadow_lists): the picture is the same with it and without, over the
   scenes of 0.10.67 lit by a sun at any height (one map or slices, hard or soft) and shadowing lamps; and it does leave casters out.
   Included by test_core.c, after test_v1067_cull.c. */
static int p68_k, p68_mode;   /* mode 1: a floor and one post out of view */
static arc_v3 p68_post, p68_lamp; static bool p68_sun; static float p68_z = -2;
static void p68_draw(void) {
    int k = p68_k; arc_target_begin(p67_t, true, 0xFF203050); arc_set_camera(&p67_cam);
    if (p68_mode) {
        arc_set_light(arc_v3_make(0, 1, p68_z), 0xFFFFFF, 0x404040); arc_set_shadows(arc_v3_make(0, 0, 0), p68_sun ? 20.0f : 0, 256); arc_set_shadow_cascades(1, 0); if (!p68_sun) arc_light_point_ex(p68_lamp, 0xFFFFFF, 2, 12, ARC_LIGHT_SHADOW);
        arc_draw_box(arc_v3_make(-30, -0.2f, -30), arc_v3_make(30, 0, 30), 0x808080); arc_draw_mesh(p67_cube, arc_m4_trs_y(p68_post, 0, arc_v3_make(0.5f, 4, 0.5f)), 0xFF8000);
    } else {
        int way = k % 4; arc_set_light(arc_v3_make(sinf((float)k * 1.7f) * 1.5f, 0.25f + (float)(k % 3) * 0.5f, cosf((float)k * 2.3f) * 1.5f), 0xFFFFFF, 0x606060);
        arc_set_shadows(arc_v3_make(0, 0, 0), way == 3 ? 0 : way == 0 ? 24.0f : 10.0f, 256); arc_set_shadow_cascades(way == 1 ? 3 : 1, way == 1 ? 50.0f : 0); arc_set_shadow_softness(way == 2 ? 1.0f : 0);
        arc_rng r; arc_rng_seed(&r, (uint64_t)k, 68);
        for (int i = 0; i < 1 + k % 4; i++) {
            arc_v3 at = arc_v3_make(arc_rng_rangef(&r, -16, 16), arc_rng_rangef(&r, 0.5f, 5), arc_rng_rangef(&r, -16, 16)), d = arc_v3_make(arc_rng_rangef(&r, -1, 1), -1, arc_rng_rangef(&r, -1, 1)); float range = arc_rng_rangef(&r, 5, 18);
            if (i & 1) arc_light_spot_ex(at, d, 0xFFE0A0, 2, range, 0.3f, arc_rng_rangef(&r, 0.4f, 1.1f), ARC_LIGHT_SHADOW); else arc_light_point_ex(at, 0x80C0FF, 2, range, ARC_LIGHT_SHADOW);
        }
        arc_draw_box(arc_v3_make(-30, -0.2f, -30), arc_v3_make(30, 0, 30), 0x406040); for (int i = 0; i < p67_n; i++) arc_draw_mesh(p67_o[i].m, p67_o[i].at, p67_o[i].c);
        for (int i = 0; i < 8; i++) { arc_pose p; arc_anim_layer L = { 0, 0.13f * (float)i, 1, true }; arc_anim_pose(tanim, &L, 1, &p); arc_draw_mesh_posed(tskin, arc_m4_trs_y(arc_v3_make(-14 + 4 * (float)i, 0.2f, (float)((i * 5) % 7 - 3) * 3), (float)i, arc_v3_make(1, 1, 1)), 0xFFFFFF, tanim, &p); }
    }
    arc_set_shadow_softness(0); arc_set_shadow_cascades(1, 0); arc_target_end();
}
static uint8_t *p68_shot(const char *cull) { p67_cull(cull); arc__gfx_begin(); p68_draw(); arc__gfx_end(true); arc_set_shadows(arc_v3_make(0, 0, 0), 0, 0); size_t n = 160 * 96 * 4; uint8_t *p = (uint8_t *)malloc(n); memcpy(p, arc__textures[p67_t.id].rgba, n); return p; }
static int p68_differ(void) { uint8_t *a = p68_shot("off"); CHECK(arc_stats().shadow_skipped == 0); uint8_t *b = p68_shot("on"); int d = 0; for (int i = 0; i < 160 * 96; i++) d += memcmp(a + i * 4, b + i * 4, 3) != 0; free(a); free(b); return d; }
static void v1068_tick(int f) {
    if (f != 16) return;
    long cast = 0, left = 0; int differ = 0; p68_mode = 0;
    for (p68_k = 0; p68_k < 24; p68_k++) { p67_scene(p68_k); int d = p68_differ(); if (d) { differ++; printf("ARC note shadow casters: view %d differs in %d pixels\n", p68_k, d); } cast += arc_stats().shadow_casters; left += arc_stats().shadow_skipped; }
    CHECK(differ == 0); CHECK(cast > 500 && left > cast * 2);
    /* a post behind the camera: its shadow falls into view, or it doesn't */
    p68_mode = 1; p67_cam = (arc_camera){ { 0, 2, 0 }, { 0, 0, 6 }, { 0, 1, 0 }, 0.9f, 0, 0.1f, 60 }; p68_sun = true;
    p68_post = arc_v3_make(0, 2, -2); CHECK(p68_differ() == 0 && arc_stats().shadow_casters == 2);   /* (the sun stands behind the camera) */
    p68_z = 2; p68_post.z = -5; CHECK(p68_differ() == 0 && arc_stats().shadow_casters == 1 && arc_stats().shadow_skipped == 1);   /* (now before it: the shadow falls away) */
    p68_sun = false; p68_lamp = arc_v3_make(0, 3, -5); p68_post = arc_v3_make(0, 2, -2); CHECK(p68_differ() == 0 && arc_stats().shadow_casters >= 2);
    p68_lamp = arc_v3_make(0, 3, -20); CHECK(p68_differ() == 0 && arc_stats().shadow_casters == 0 && arc_stats().shadow_skipped > 0);   /* a lamp that lights nothing in view */
    p68_mode = 0; arc__gfx_begin(); arc__gfx_end(false);
}

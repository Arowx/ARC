/* ARC 0.10.80 self-test: nothing jumps. Two levels of detail share every pixel between them (a level that is a copy of the full mesh leaves the picture as
   it was, all through the change), the change goes step by step, plants keep their shape, and what the clock moves lies between two ticks. By test_core.c. */
static uint8_t *t80_shot(arc_mesh m, float dist, int *w, int *h) {
    arc__gfx_begin(); arc_camera c = { { 0, 1, -dist }, { 0, 1, 0 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 500 }; arc_set_camera(&c); arc_set_light(arc_v3_make(0.5f, 0.6f, -0.4f), 0xFFFFFF, 0x606060); arc_draw_mesh(m, arc_m4_trs_y(arc_v3_make(0, 0, 0), 0.4f, arc_v3_make(1, 1, 1)), 0xFFFFFF); arc__gfx_end(true); return arc__gfx_read_frame(w, h);
}
static int t80_diff(const uint8_t *a, const uint8_t *b, int n) { int d = 0; for (int i = 0; i < n; i++) d += memcmp(a + i * 4, b + i * 4, 3) != 0; return d; }
static void v1080_tick(int f) {
    if (f != 18) return;
    float keep = arc__frame_alpha; double t = arc_time(); arc__frame_alpha = 1; CHECK(fabs(arc__draw_time() - t) < 1e-9); arc__frame_alpha = 0.25f; CHECK(fabs(arc__draw_time() - (t - 0.75 * (double)arc_dt())) < 1e-6); arc__frame_alpha = keep;
    arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_fog(0, 0, 0); arc_set_wind(0, 0); arc_set_wet_snow(0, 0); int W, H;
    arc_mesh a = arc_mesh_cube(0xC08040), b = arc_mesh_cube(0xC08040), red = arc_mesh_cube(0x2020F0); arc_mesh_set_lod(a, 1, b, 0.2f); arc_mesh_set_lod_fade(a, true); int same = 0, both = 0;
    for (int i = 0; i < 12; i++) { float d = 7 + (float)i * 0.35f; uint8_t *p = t80_shot(a, d, &W, &H), *q = t80_shot(b, d, &W, &H); if (p && q) same += t80_diff(p, q, W * H) == 0; both += p && q; free(p); free(q); } CHECK(same == 12 && both == 12);
    arc_mesh_set_lod(a, 1, red, 0.2f); arc_mesh_set_lod_fade(a, true); int last = -1, steps = 0, back = 0, biggest = 0, all = 0; for (int i = 0; i < 120; i++) { float d = 7 + (float)i * 0.035f; uint8_t *p = t80_shot(a, d, &W, &H); int r = 0, any = 0; if (p) for (int k = 0; k < W * H; k++) { bool own = p[k * 4] > p[k * 4 + 2] + 15, far_ = p[k * 4 + 2] > p[k * 4] + 40; r += far_; any += own || far_; } free(p); int pc = any ? r * 100 / any : 0; if (last >= 0) { steps += pc > last + 2; back += pc < last - 2; biggest = arc_maxi(biggest, pc - last); } last = pc; all = pc; }
    CHECK(steps >= 8 && back == 0 && biggest <= 14 && all >= 98);
    arc_mesh_set_lod_fade(a, false); biggest = 0; last = -1; for (int i = 0; i < 120; i++) { uint8_t *p = t80_shot(a, 7 + (float)i * 0.035f, &W, &H); int r = 0, any = 0; if (p) for (int k = 0; k < W * H; k++) { bool own = p[k * 4] > p[k * 4 + 2] + 15, far_ = p[k * 4 + 2] > p[k * 4] + 40; r += far_; any += own || far_; } free(p); int pc = any ? r * 100 / any : 0; if (last >= 0) biggest = arc_maxi(biggest, pc - last); last = pc; } CHECK(biggest > 90);   /* (without it: all at once) */
    arc_mesh_destroy(a); arc_mesh_destroy(b); arc_mesh_destroy(red);
    /* a plant's versions: as tall and as wide as each other, within a tenth or so */
    for (int k = ARC_PLANT_BUSH; k < ARC_PLANT_COUNT; k++) for (uint32_t s = 1; s < 4; s++) { arc_mesh m = arc_plant_make(&(arc_plant_desc){ .kind = (arc_plant_kind)k, .seed = s }); arc_v3 lo, hi, l2, h2; arc_mesh_bounds(m, &lo, &hi); CHECK(m.id != 0);
        for (uint32_t l = 1; l < 3; l++) { arc_mesh q = { arc__lod_mesh(m.id, (int)l) }; CHECK(q.id != 0); arc_mesh_bounds(q, &l2, &h2); float wd = hi.x - lo.x; CHECK(fabsf(h2.y - hi.y) < hi.y * 0.17f && fabsf(h2.x - hi.x) < wd * 0.3f && fabsf(l2.x - lo.x) < wd * 0.3f); } arc_plant_destroy(m); }
    arc_set_wind(0, 2.5f);
}

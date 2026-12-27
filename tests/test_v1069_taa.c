/* ARC 0.10.69 self-test: temporal anti-aliasing (src/arc_taa.c, soft_taa). A still view turns into the averaged picture of a much larger
   one; the shift stays out of world_to_screen; what moves by itself leaves no trail; off in headless runs that skip frames.
   Included by test_core.c, after test_v1067_cull.c. */
static arc_post p69_post; static arc_texture p69_t, p69_big; static float p69_x; static arc_v2 p69_at;
static void p69_draw(arc_texture t) {
    arc_target_begin(t, true, 0xFF80A0C0); arc_camera c = { { 0, 1.6f, -5 }, { 0.3f, 1, 0 }, { 0, 1, 0 }, 0.9f, 0, 0.1f, 60 }; arc_set_camera(&c); arc_set_light(arc_v3_make(0.4f, 1, -0.6f), 0xFFFFFF, 0x606060);
    arc_draw_box(arc_v3_make(-20, -0.2f, -20), arc_v3_make(20, 0, 20), 0x406040);
    for (int i = 0; i < 9; i++) arc_draw_mesh(p67_cube, arc_m4_trs_y(arc_v3_make((float)i * 0.7f - 2.8f, 0.9f, (float)(i % 3)), 0.3f * (float)i, arc_v3_make(0.25f, 1.8f, 0.25f)), i & 1 ? 0xE0E0E0 : 0x202028);
    arc_draw_mesh(p67_cube, arc_m4_trs_y(arc_v3_make(p69_x, 1.4f, -1.5f), 0, arc_v3_make(0.5f, 0.5f, 0.5f)), 0xFF2010);
    arc_world_to_screen(arc_v3_make(0.5f, 1, 0), &p69_at); arc_target_end();
}
static const uint8_t *p69_shot(void) { arc__gfx_begin(); p69_draw(p69_t); arc__gfx_end(true); return arc__textures[p69_t.id].rgba; }
static float p69_error(const uint8_t *px, const uint8_t *truth) { double e = 0; for (int i = 0; i < 160 * 96; i++) for (int c = 0; c < 3; c++) { double d = (double)px[i * 4 + c] - truth[i * 4 + c]; e += d * d; } return (float)sqrt(e / (160 * 96 * 3)); }
static void v1069_tick(int f) {
    if (f != 17) return;
    size_t n = 160 * 96 * 4; uint8_t *truth = (uint8_t *)malloc(n), *plain = (uint8_t *)malloc(n), *was = (uint8_t *)malloc(n);
    p69_t = arc_target_create(160, 96, false); p69_big = arc_target_create(1280, 768, false); p69_x = 0.8f; bool live = arc__taa_live;
    arc__gfx_begin(); p69_draw(p69_big); arc__gfx_end(true); const uint8_t *b = arc__textures[p69_big.id].rgba;
    for (int y = 0; y < 96; y++) for (int x = 0; x < 160; x++) for (int c = 0; c < 4; c++) { int s = 32; for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) s += b[((y * 8 + j) * 1280 + x * 8 + i) * 4 + c]; truth[(y * 160 + x) * 4 + c] = (uint8_t)(s / 64); }
    memcpy(plain, p69_shot(), n); float e0 = p69_error(plain, truth); arc_v2 at0 = p69_at;
    p69_post.taa = true; CHECK(arc_target_set_post(p69_t, &p69_post));
    arc__taa_live = false; for (int i = 0; i < 3; i++) CHECK(!memcmp(p69_shot(), plain, n));   /* frames are skipped here: nothing to join */
    arc__taa_live = true; int still = 0; float e1 = 0; CHECK(!memcmp(p69_shot(), plain, n));     /* the first is as without it */
    for (int i = 0; i < 40; i++) {
        const uint8_t *p = p69_shot(); CHECK(p69_at.x == at0.x && p69_at.y == at0.y); e1 = p69_error(p, truth);
        if (i > 30) for (size_t k = 0; k < n; k++) still = arc_maxi(still, abs(p[k] - was[k]));
        memcpy(was, p, n);
    }
    if (e1 > e0 * 0.45f || still > 24) printf("ARC note taa: error %.2f -> %.2f, a still view changes by %d\n", e0, e1, still);
    CHECK(e1 < e0 * 0.45f); CHECK(still <= 24);
    /* the red box jumps away: where it was, the floor is back at once, but for a faint rest */
    p69_x = -2.2f; p69_shot(); const uint8_t *p = p69_shot(); arc_v2 old; arc_camera c = { { 0, 1.6f, -5 }, { 0.3f, 1, 0 }, { 0, 1, 0 }, 0.9f, 0, 0.1f, 60 }; CHECK(arc_camera_to_screen(&c, 160, 96, arc_v3_make(0.8f, 1.4f, -1.5f), &old));
    int red = 0; for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) { const uint8_t *q = p + (((int)old.y + y) * 160 + (int)old.x + x) * 4; red += q[0] > q[1] + 60 && q[0] > q[2] + 60; }
    CHECK(red == 0);
    /* the camera's exact matrix, the shifted one, and the way back to the last picture */
    double iv[16]; arc_m4 m = arc_camera_view_proj(&c, 160, 96); CHECK(arc__inverse_d(m.m, iv)); float off = 0;
    for (int r = 0; r < 4; r++) for (int q = 0; q < 4; q++) { double s = 0; for (int k = 0; k < 4; k++) s += (double)m.m[k * 4 + r] * iv[q * 4 + k]; off = fmaxf(off, fabsf((float)s - (r == q ? 1.0f : 0.0f))); }
    CHECK(off < 1e-5f);
    p69_post.taa_sharpen = -1; p69_post.bloom = 0.3f; p69_post.ssao = 0.5f; p69_post.ssao_ambient = true; p69_post.tonemap = true; CHECK(arc_target_set_post(p69_t, &p69_post)); for (int i = 0; i < 3; i++) p69_shot(); CHECK(arc__post_nan_count == 0);
    arc__taa_live = live; arc_target_set_post(p69_t, NULL); arc_texture_destroy(p69_t); arc_texture_destroy(p69_big); free(truth); free(plain); free(was);
    CHECK(arc_stats().gpu_ms == 0 && arc_stats().gpu && !arc_stats().gpu[0]); arc__gfx_begin(); arc__gfx_end(false);
}

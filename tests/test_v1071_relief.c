/* ARC 0.10.71 self-test: parallax mapping. A surface that is sunk everywhere shows its picture moved along the view by depth x slope; no depth, or
   heights that are all white, change nothing; the relief shades itself; the two height helpers; depth and shadow in an .arcm.
   Included by test_core.c, after test_v1069_taa.c. */
static arc_texture p71_t, p71_ramp; static arc_mesh p71_q;
static const uint8_t *p71_shot(arc_texture normal, float depth, float shadow, bool pbr) {
    arc_material q; memset(&q, 0, sizeof q); q.normal = normal; q.height_depth = depth; q.height_shadow = shadow; q.pbr = pbr; q.roughness = 1; arc_mesh_set_material(p71_q, &q);
    arc__gfx_begin(); arc_target_begin(p71_t, true, 0xFF000000); arc_camera c = { { -1, 1, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, 0.4f, 0, 0.1f, 60 }; arc_set_camera(&c);
    arc_set_light(arc_v3_make(1, 1, 0), 0xFFFFFF, 0x202020); arc_draw_mesh(p71_q, arc_m4_identity(), 0xFFFFFF); arc_target_end(); arc__gfx_end(true);
    return arc__textures[p71_t.id].rgba;
}
static arc_texture p71_heights(int kind) {   /* 0 white, 1 black, 2 bars across the view and the light */
    static uint8_t p[64 * 64 * 4]; for (int i = 0; i < 64 * 64; i++) { p[i * 4] = p[i * 4 + 1] = p[i * 4 + 2] = (uint8_t)(kind == 0 ? 255 : kind == 1 ? 0 : (i % 64) % 16 < 5 ? 255 : 0); p[i * 4 + 3] = 255; }
    return arc_texture_create_ex(64, 64, p, ARC_TEX_MESH);
}
static void v1071_tick(int f) {
    if (f != 18) return;
    enum { W = 96, H = 64, N = W * H * 4 }; uint8_t *flat = (uint8_t *)malloc(N), *lit = (uint8_t *)malloc(N); p71_t = arc_target_create(W, H, false);
    static uint8_t px[128 * 4 * 4]; for (int i = 0; i < 128 * 4; i++) { px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = (uint8_t)((i % 128) * 2); px[i * 4 + 3] = 255; }
    p71_ramp = arc_texture_create_ex(128, 4, px, ARC_TEX_MESH);
    arc_vertex v[4]; memset(v, 0, sizeof v); static const uint32_t ix[6] = { 0, 1, 2, 0, 2, 3 };   /* 2 x 2 on the floor, the ramp once along x */
    for (int i = 0; i < 4; i++) { v[i].px = i < 2 ? -1.0f : 1.0f; v[i].pz = (i == 1 || i == 2) ? 1.0f : -1.0f; v[i].ny = 1; v[i].color = arc_vcol(0xFFFFFF); v[i].u = (v[i].px + 1) / 2; v[i].v = (v[i].pz + 1) / 2; }
    p71_q = arc_mesh_create(v, 4, ix, 6); arc_mesh_set_texture(p71_q, p71_ramp);
    arc_texture white = p71_heights(0), black = p71_heights(1), bars = p71_heights(2), none = { 0 };
    arc_texture nw = arc_texture_with_height(none, white, 0.1f), nb = arc_texture_with_height(none, black, 0.1f), ns = arc_texture_with_height(none, bars, 0.1f);
    /* helpers: flat heights point straight up, alpha is the height, a rise towards +u leans to -u; a given normal map is kept */
    const uint8_t *a = arc__textures[nb.id].rgba; CHECK(abs(a[0] - 128) <= 1 && abs(a[1] - 128) <= 1 && a[2] >= 254 && a[3] == 0 && arc__textures[nw.id].rgba[3] == 255);
    a = arc__textures[ns.id].rgba + 32 * 64 * 4; CHECK(a[15 * 4] < 110 && a[5 * 4] > 146 && a[2 * 4 + 3] == 255 && a[10 * 4 + 3] == 0);
    arc_texture kept = arc_texture_with_height(ns, white, 0.1f); CHECK(kept.id && arc__textures[kept.id].rgba[32 * 64 * 4 + 15 * 4] == a[15 * 4] && arc__textures[kept.id].rgba[43] == 255);
    arc_texture guess = arc_texture_height_from_color(bars, 0.1f); const uint8_t *g = arc__textures[guess.id].rgba; CHECK(guess.id && g[2 * 4] > g[10 * 4] + 150);
    CHECK(!arc_texture_with_height(none, none, 0.1f).id && !arc_texture_height_from_color(none, 0).id);
    /* white heights are the flat picture; so is no depth, whatever the heights */
    memcpy(flat, p71_shot(nw, 0, 0, false), N); int off = 0; const uint8_t *p = p71_shot(nw, 0.1f, 0, false); for (int i = 0; i < N; i++) off = arc_maxi(off, abs(p[i] - flat[i])); CHECK(off <= 2);
    p = p71_shot(nb, 0, 0, false); CHECK(!memcmp(p, flat, N));
    /* all black: seen at 45 degrees the floor is 0.1 repeats down, so the picture moves by 0.1 repeats: 0.5 of the ramp becomes 0.6 */
    int mid = (H / 2 * W + W / 2) * 4; float was = (float)flat[mid]; p = p71_shot(nb, 0.1f, 0, false); float r = (float)p[mid] / was;
    if (fabsf(r - 1.2f) > 0.03f) printf("ARC note parallax: %.0f -> %d, %.3f times (1.2)\n", (double)was, p[mid], (double)r);
    CHECK(was > 60 && fabsf(r - 1.2f) <= 0.03f);
    /* bars throw shadows into the gaps, only darker, and only as much as asked */
    for (int k = 0; k < 2; k++) {
        memcpy(lit, p71_shot(ns, 0.1f, 0, k == 1), N); p = p71_shot(ns, 0.1f, 1, k == 1); int dark = 0, bright = 0, half = 0; for (int i = 0; i < N; i += 4) { dark += p[i] < lit[i] - 12; bright += p[i] > lit[i] + 1; }
        CHECK(dark > 150 && bright == 0); memcpy(flat, p, N); p = p71_shot(ns, 0.1f, 0.5f, k == 1); for (int i = 0; i < N; i += 4) half += p[i] + 1 < flat[i] || p[i] > lit[i] + 1; CHECK(half == 0);
    }
    arc_material q; CHECK(arc_mesh_material(p71_q, &q) && feq(q.height_depth, 0.1f) && feq(q.height_shadow, 0.5f)); q.height_depth = 9; q.height_shadow = 9; arc_mesh_set_material(p71_q, &q); CHECK(arc_mesh_material(p71_q, &q) && feq(q.height_depth, 0.5f) && feq(q.height_shadow, 1));
    /* in a file: depth and shadow in the material's flags; 0 in every older file */
    uint8_t *mf = (uint8_t *)malloc(1024), *nm = (uint8_t *)malloc(256); static uint8_t bc[16]; size_t nn = v071l_arct(nm, ARC_TEXFMT_BC7, 4, 4, 1, 1, bc, 16), n = v071l_mesh4(mf, v071l_file_b, v071l_nb, nm, nn), at = n - nn - 52 + 8;
    arc_mesh m = arc_mesh_from_memory(mf, n); CHECK(m.id && arc_mesh_material(m, &q) && q.height_depth == 0 && q.height_shadow == 0); arc_mesh_destroy(m);
    uint32_t fl = 1u | 153u << 8 | 8000u << 16; memcpy(mf + at, &fl, 4); m = arc_mesh_from_memory(mf, n); CHECK(m.id && arc_mesh_material(m, &q) && q.pbr && feq(q.height_depth, 0.08f) && feq(q.height_shadow, 0.6f)); arc_mesh_destroy(m);
    free(mf); free(nm); free(flat); free(lit); arc_mesh_destroy(p71_q); arc_texture del[] = { p71_t, p71_ramp, white, black, bars, nw, nb, ns, kept, guess }; for (int i = 0; i < 10; i++) arc_texture_destroy(del[i]);
}

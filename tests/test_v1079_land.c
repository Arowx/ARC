/* ARC 0.10.79 self-test: landscapes. Every kind: water below 0, land above, the height asked for, water that runs all the way down, the same twice, other
   seeds other land; level places, textures, the painted layers, roads, and cliffs textured from the side. Included by test_core.c. */
static float t79_vary(const uint8_t *p, int w, int h) {   /* how much neighbours differ up and down, in the middle of the picture */
    double s = 0; int n = 0; for (int y = h / 3; y < h * 2 / 3; y++) for (int x = w / 3; x < w * 2 / 3; x++) { s += fabs((double)p[(y * w + x) * 4 + 1] - (double)p[((y + 1) * w + x) * 4 + 1]); n++; } return (float)(s / n);
}
static void v1079_tick(int f) {
    if (f != 18) return;
    enum { N = 129 }; static float a[N * N], b[N * N], flow[N * N];
    CHECK(arc_land_heights(NULL, NULL, NULL) == 257 && arc_land_heights(&(arc_land_desc){ .samples = 5 }, NULL, NULL) == 33);
    for (int k = 0; k < ARC_LAND_COUNT; k++) {
        arc_land_desc d = { .kind = (arc_land_kind)k, .seed = 11, .samples = N, .size = 300, .height = 40, .flat = { { 60, 14, 40 } }, .flat_count = 1 };
        CHECK(arc_land_heights(&d, a, flow) == N); arc_land_heights(&d, b, NULL); CHECK(!memcmp(a, b, sizeof a)); d.seed = 12; arc_land_heights(&d, b, NULL); CHECK(memcmp(a, b, sizeof a) != 0);
        float lo = 1e9f, hi = -1e9f, steep = 0, big = 0; int wet = 0, bad = 0; for (int i = 0; i < N * N; i++) { lo = arc_minf(lo, a[i]); hi = arc_maxf(hi, a[i]); wet += a[i] < 0; bad += !(a[i] == a[i]); big = arc_maxf(big, flow[i]); if (i % N) steep = arc_maxf(steep, fabsf(a[i] - a[i - 1]) / (300.0f / (N - 1))); }
        bool lake = k >= ARC_LAND_VALLEY && k <= ARC_LAND_CANYON; CHECK(bad == 0 && hi > 30 && hi < 46 && (lake ? lo < -0.5f && wet > 200 && wet < N * N * 7 / 10 : lo >= 0 && wet == 0)); CHECK(steep < (k == ARC_LAND_CANYON ? 14.0f : k == ARC_LAND_DUNES ? 1.0f : 3.0f) && big > 300.0f * 300 / 400);
        float l2 = 1e9f, h2 = -1e9f; for (int z = -4; z <= 4; z++) for (int x = -4; x <= 4; x++) { float q = a[(int)((40.0f / 300 + 0.5f) * (N - 1) + 0.5f + (float)z) * N + (int)((60.0f / 300 + 0.5f) * (N - 1) + 0.5f + (float)x)]; l2 = arc_minf(l2, q); h2 = arc_maxf(h2, q); } CHECK(h2 - l2 < 0.01f && l2 >= 0.59f);
    }
    {   /* worn: rivers make valleys: less land up high than the same shape untouched */
        arc_land_desc d = { .kind = ARC_LAND_MOUNTAINS, .seed = 3, .samples = N, .size = 300, .height = 60 }; arc_land_heights(&d, a, NULL); d.worn = -1; arc_land_heights(&d, b, NULL); CHECK(memcmp(a, b, sizeof a) != 0); double s0 = 0, s1 = 0; for (int i = 0; i < N * N; i++) { s0 += (double)a[i]; s1 += (double)b[i]; } CHECK(s0 < s1);
    }
    for (int k = 1; k < ARC_LOOK_COUNT; k++) { arc_texture l[4]; arc_land_textures((arc_land_look)k, 1, l); CHECK(l[0].id && l[1].id && l[2].id && l[3].id); for (int i = 0; i < 4; i++) arc_texture_destroy(l[i]); if (k > 1) k += 2; }
    /* created: textures and layers where they belong */
    arc_terrain t = arc_land_create(&(arc_land_desc){ .kind = ARC_LAND_VALLEY, .seed = 1, .samples = N, .size = 300 }); CHECK(t.id != 0); float fl[4] = { 0, 0, 0, 0 }, st[4] = { 0, 0, 0, 0 }; int nf = 0, ns = 0;
    for (int z = -140; z <= 140; z += 4) for (int x = -140; x <= 140; x += 4) { float h = arc_terrain_height(t, (float)x, (float)z), ny = arc_terrain_normal(t, (float)x, (float)z).y; if (h < 1.5f) continue; if (ny > 0.97f) { nf++; for (int c = 0; c < 4; c++) fl[c] += arc_terrain_layer_weight(t, (float)x, (float)z, c); } if (ny < 0.72f) { ns++; for (int c = 0; c < 4; c++) st[c] += arc_terrain_layer_weight(t, (float)x, (float)z, c); } }
    CHECK(nf > 50 && ns > 50 && fl[0] > (float)nf * 0.5f && fl[2] < (float)nf * 0.2f && st[2] > (float)ns * 0.7f && st[0] < (float)ns * 0.15f);
    /* a road: level across, gentle along, painted; the rest untouched */
    arc_v3 way[3] = { { -110, 0, -100 }, { -60, 0, 0 }, { -110, 0, 100 } }; float far_h = arc_terrain_height(t, 100, 0), before = 0, after = 0; for (int i = -20; i < 20; i++) before = arc_maxf(before, fabsf(arc_terrain_height(t, -60 + 2.5f, (float)i) - arc_terrain_height(t, -60 - 2.5f, (float)i)));
    arc_terrain_road(t, way, 3, 8, 1); for (int i = -20; i < 20; i++) after = arc_maxf(after, fabsf(arc_terrain_height(t, -61 + 2, (float)i * 0.3f) - arc_terrain_height(t, -61 - 2, (float)i * 0.3f)));
    CHECK(after < 0.35f && after < before && arc_terrain_height(t, 100, 0) == far_h && arc_terrain_layer_weight(t, -60, 0, 1) > 0.7f); arc_terrain_road(t, way, 1, 8, 1); arc_terrain_road(t, NULL, 3, 8, 1); arc_terrain_road((arc_terrain){ 0 }, way, 3, 8, 1);
    arc_land_paint(t, ARC_LOOK_SNOW, 2, 0, 0.1f); arc_terrain_destroy(t);
    /* cliffs: a texture of thin layers stretched down a steep wall is plain from above, striped from the side */
    static uint8_t px[64 * 64 * 4]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { uint8_t v = (y / 8) & 1 ? 230 : 40; uint8_t *q = px + (y * 64 + x) * 4; q[0] = q[1] = q[2] = v; q[3] = 255; }
    arc_texture lay = arc_texture_create_ex(64, 64, px, ARC_TEX_MESH); static float wall[33 * 33]; for (int z = 0; z < 33; z++) for (int x = 0; x < 33; x++) wall[z * 33 + x] = (float)z * 4; float got[2];
    for (int c = 0; c < 2; c++) {
        arc_terrain w = arc_terrain_create(&(arc_terrain_desc){ .heights = wall, .samples_x = 33, .samples_z = 33, .size_x = 32, .size_z = 32, .origin = { -16, -64, 0 }, .layers = { lay }, .layer_count = 1, .layer_scale = { 0.1f }, .cliffs = c == 1 });
        arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_fog(0, 0, 0); arc__gfx_begin(); arc_camera cam = { { 0, 0, -8 }, { 0, 0, 16 }, { 0, 1, 0 }, 0.8f, 0, 0.1f, 200 }; arc_set_camera(&cam); arc_set_light(arc_v3_make(0, 0.5f, -1), 0xFFFFFF, 0x808080); arc_terrain_draw(w, 0xFFFFFF); arc__gfx_end(true);
        int W, H; uint8_t *p = arc__gfx_read_frame(&W, &H); got[c] = p ? t79_vary(p, W, H) : 0; free(p); arc_terrain_destroy(w);
    }
    CHECK(got[1] > got[0] * 2);   /* (from above each layer is smeared over four times its height) */
    arc_texture_destroy(lay);
}

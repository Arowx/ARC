/* ARC 0.10.45 self-test: environment maps (arc_env.c) and .hdr pictures. The pictures, on every renderer, are in test_post.c
   (L_ENVPIC..L_ENVAMB). Included by test_core.c (after test_v1044.c). */
static void v1045_texel(arc_texture t, int tile, float dx, float dy, float dz, float out[3]) {   /* the stored colour towards d, nearest texel */
    const arc__tex_rec *r = &arc__textures[t.id]; int T = r->w - 2; float s = fabsf(dx) + fabsf(dy) + fabsf(dz), x = dx / s, z = dz / s;
    if (dy < 0) { float ox = x; x = (1 - fabsf(z)) * (ox >= 0 ? 1.0f : -1.0f); z = (1 - fabsf(ox)) * (z >= 0 ? 1.0f : -1.0f); }
    int ix = arc_clampi((int)((x * 0.5f + 0.5f) * (float)T), 0, T - 1) + 1, iy = arc_clampi((int)((z * 0.5f + 0.5f) * (float)T), 0, T - 1) + 1 + tile * (T + 2);
    const uint8_t *p = r->rgba + ((size_t)iy * (size_t)r->w + (size_t)ix) * 4; for (int k = 0; k < 3; k++) out[k] = (float)p[k] / 255.0f * (float)p[3] / 255.0f * 16.0f;
}
static void v1045_init(void) {
    CHECK(ARC_HAS_ENV_MAP == 1045);
    uint8_t px[32 * 16 * 4]; float c[3];
    for (int i = 0; i < 32 * 16; i++) { px[i * 4] = 200; px[i * 4 + 1] = 100; px[i * 4 + 2] = 50; px[i * 4 + 3] = 255; }
    arc_texture t = arc_environment_from_image(px, 32, 16, 64); int w = 0, h = 0; arc_texture_size(t, &w, &h);
    CHECK(t.id && w == 66 && h == 66 * ARC__EM_TILES);
    bool same = true;   /* one colour all round: that colour at every blur and as ambient light */
    for (int l = 0; l < ARC__EM_TILES; l++) for (int k = 0; k < 8; k++) {
        v1045_texel(t, l, (k & 1) ? 0.7f : -0.6f, (k & 2) ? 0.5f : -0.8f, (k & 4) ? 0.3f : -0.9f, c);
        if (fabsf(c[0] * 255 - 200) > 1.5f || fabsf(c[1] * 255 - 100) > 1.5f || fabsf(c[2] * 255 - 50) > 1.5f) same = false;
    }
    CHECK(same); arc_texture_destroy(t);
    /* the middle of the picture is -z, right of it +x, the top +y */
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) { uint8_t *p = px + (y * 32 + x) * 4; p[0] = y < 3 ? 255 : 0; p[1] = y >= 3 && y < 13 && x >= 12 && x < 20 ? 255 : 0; p[2] = y >= 3 && y < 13 && x >= 20 && x < 28 ? 255 : 0; }
    t = arc_environment_from_image(px, 32, 16, 64);
    v1045_texel(t, 0, 0, 0, -1, c); CHECK(c[1] > 0.9f && c[0] < 0.1f && c[2] < 0.1f);
    v1045_texel(t, 0, 1, 0, 0, c); CHECK(c[2] > 0.9f && c[1] < 0.1f);
    v1045_texel(t, 0, 0, 1, 0, c); CHECK(c[0] > 0.9f && c[2] < 0.1f);
    arc_environment e; memset(&e, 0, sizeof e); e.map = t; arc_set_environment_map(&e); arc_set_environment_map(NULL);
    arc_texture_destroy(t);
    /* .hdr: a plain row and a run-length row of 8 texels: 4 x white and half white */
    static const char head[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 8\n"; uint8_t d[256]; size_t n = sizeof head - 1; memcpy(d, head, n);
    for (int i = 0; i < 8; i++) { d[n++] = 128; d[n++] = 128; d[n++] = 128; d[n++] = 131; }
    d[n++] = 2; d[n++] = 2; d[n++] = 0; d[n++] = 8;
    for (int k = 0; k < 3; k++) { d[n++] = 128 + 8; d[n++] = 128; }
    d[n++] = 4; for (int i = 0; i < 4; i++) d[n++] = 128;
    d[n++] = 128 + 4; d[n++] = 128;
    float *f = arc__hdr_read(d, n, &w, &h); CHECK(f && w == 8 && h == 2);
    if (f) CHECK(f[0] == 4.0f && f[7 * 3 + 2] == 4.0f && f[8 * 3] == 0.5f && f[15 * 3 + 1] == 0.5f);
    free(f);
    bool safe = true; for (size_t k = 0; k < n; k++) { float *q = arc__hdr_read(d, k, &w, &h); if (q) safe = false; free(q); }
    CHECK(safe);   /* cut short anywhere: refused */
    uint8_t *im = arc_image_decode(d, n, &w, &h); CHECK(im && im[0] == 255 && im[8 * 4] == 186 && im[3] == 255); free(im);
}

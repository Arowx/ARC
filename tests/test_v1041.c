/* ARC 0.10.41 self-test: the shore field against brute force, and what arc_water's new fields turn into (Tidepunk).
   The pictures and the frame JSON are checked in tests/water_style_check.md. Included by test_core.c (after
   test_v1040.c). */
static float v1041_read(arc_texture t, int w, int i, int j) { const uint8_t *p = arc__textures[t.id].rgba + ((size_t)j * (size_t)w + (size_t)i) * 4; return (float)(p[0] * 256 + p[1]) / 65535.0f; }
static void v1041_init(void) {
    CHECK(ARC_HAS_WATER_STYLE == 1041);
    /* a round island of radius 10 in the middle of 64 x 48 units, on a 65 x 33 grid (cells 1 x 1.5): the distance to a
       circle is known */
    enum { W = 65, H = 33 }; static float hg[W * H];
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) { float x = (float)i - 32.0f, z = (float)j * 1.5f - 24.0f; hg[j * W + i] = (10.0f - sqrtf(x * x + z * z)) * 0.3f + 0.5f; }
    arc_texture none = { 0 }, t = arc_water_shore_bake(hg, W, H, 0, 0, 64, 48, 0.5f, 12.0f, none);
    CHECK(t.id != 0);
    float worst = 0; int land = 1;
    if (t.id) for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) {
        float x = (float)i - 32.0f, z = (float)j * 1.5f - 24.0f, r = sqrtf(x * x + z * z), d = v1041_read(t, W, i, j) * 12.0f;
        if (r <= 10.0f) { if (d != 0) land = 0; } else worst = arc_maxf(worst, fabsf(d - arc_minf(r - 10.0f, 12.0f)));
    }
    CHECK(land && worst < 0.35f);
    /* the same texture again at another level; another size replaces it; no shore at all: white everywhere */
    arc_texture t2 = arc_water_shore_bake(hg, W, H, 0, 0, 64, 48, 2.0f, 12.0f, t);
    CHECK(t2.id == t.id && fabsf(v1041_read(t2, W, 32 + 10, 16) * 12.0f - 5.0f) < 0.2f);
    arc_texture t3 = arc_water_shore_bake(hg, W, H, 0, 0, 64, 48, 99.0f, 12.0f, t2);
    CHECK(t3.id == t.id && v1041_read(t3, W, 0, 0) == 1.0f && v1041_read(t3, W, 32, 16) == 1.0f);
    CHECK(arc_water_shore_bake(NULL, W, H, 0, 0, 64, 48, 0, 12.0f, none).id == 0);
    arc_texture_destroy(t3);
    /* fields at 0 = the plain water: the fixed scroll, a 240 glint in the light's colour, everything else off */
    arc_water w = arc_water_default(); arc__water_surf s; memset(&s, 0, sizeof s); s.w[1] = 2.0f;
    arc__water_style(&w, &s);
    CHECK(s.w[27] == 0 && s.w[31] == 0 && s.w[32] < 0 && s.w[35] == 0.9f && s.w[36] == 240.0f && s.w[37] == 0 && s.w[38] == 0 && s.w[52] == 0 && s.w[55] == 0);
    CHECK(s.w[40] == 0.7f && s.w[41] == 0.4f && s.w[42] == -0.5f && s.w[50] == -0.15f);
    CHECK(ARC_HAS_CAUSTIC_BLUR == 1042 && s.w[64] == 0);
    w.caustic_blur = 3; arc__water_style(&w, &s); CHECK(s.w[64] == 1); w.caustic_blur = 0;   /* 0.10.42: clamped */
    /* a wind: every layer's pattern moves within 25 degrees of it, whatever its length; the speeds as before */
    w.wave_dir_x = 0; w.wave_dir_z = 7; arc__water_style(&w, &s);
    bool along = true;
    for (int k = 0; k < 6; k++) { float x = -s.w[40 + k * 2], z = -s.w[41 + k * 2], l = sqrtf(x * x + z * z); if (z / l < 0.9f) along = false; }
    CHECK(along && feq(s.w[40] * s.w[40] + s.w[41] * s.w[41], 0.65f));
    w.bands = 20; w.mid_rgb = 0x808080; w.foam_lines = 3; arc__water_style(&w, &s);
    CHECK(s.w[27] == 8 && feq(s.w[31], 0.8f) && s.w[55] == 0);   /* lines need the shore field */
}

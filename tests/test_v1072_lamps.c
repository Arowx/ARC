/* ARC 0.10.72 self-test: lamps go only on the screen tiles they can reach (none for a lamp behind the camera), and haze visits only the steps inside
   a lamp's reach: neither may lose any light. Included by test_core.c, after test_v1071_relief.c. */
static uint8_t *p72_px; static int p72_w, p72_h;   /* (on the screen: render targets have no haze) */
static int p72_at(int px, int py) { return p72_px[((size_t)(p72_h * py / 100) * (size_t)p72_w + (size_t)(p72_w * px / 100)) * 4]; }   /* percent of the picture */
static void p72_shot(arc_v3 lamp, float range, bool haze, bool flat) {
    arc__gfx_begin(); arc_camera c = { { 0, 2, 0 }, { 0, 2, 5 }, { 0, 1, 0 }, flat ? 0 : 1.0f, 6, 0.05f, 60 }; arc_set_camera(&c); arc_set_light(arc_v3_make(0, 1, 0), 0, 0);
    arc_haze h = { .density = 0.08f, .sun = -1, .ambient = -1, .steps = 32 }; arc_set_haze(haze ? &h : NULL);
    arc_light_point_ex(lamp, 0xFFFFFF, 2, range, 0); arc_draw_box(arc_v3_make(-20, -8, 8), arc_v3_make(20, 12, 9), 0xFFFFFF); arc__gfx_end(true);
    free(p72_px); p72_px = arc__gfx_read_frame(&p72_w, &p72_h);
}
static int p72_dark(void) { int n = 0; for (int i = 0; i < p72_w * p72_h; i++) n += p72_px[i * 4] == 0; return n; }
static void v1072_tick(int f) {
    if (f != 18) return;
    enum { ALL = ARC__LT_TX * ARC__LT_TY }; arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_shadows(arc_v3_make(0, 0, 0), 0, 0); arc_set_linear_light(false);
    p72_shot(arc_v3_make(0, 2, -6), 5, true, false); CHECK(p72_px && arc__lamp_tiles == 0 && p72_dark() == p72_w * p72_h);   /* wholly behind the camera (was on every tile) */
    p72_shot(arc_v3_make(0, 2, 1), 14, false, false); CHECK(arc__lamp_tiles == ALL && p72_dark() == 0);                       /* the camera inside its reach: everywhere */
    p72_shot(arc_v3_make(-6, 2, 3), 5, true, false); int side = arc__lamp_tiles; CHECK(side > 0 && side < ALL * 2 / 3);     /* beside, reaching behind: only that side */
    CHECK((p72_at(1, 50) > 0) != (p72_at(99, 50) > 0));
    p72_shot(arc_v3_make(0, 2, 4), 2, false, true); CHECK(arc__lamp_tiles > 0 && arc__lamp_tiles < ALL);                     /* a flat camera */
    /* a small lamp in the haze: a round glow, no wider than its reach seen from the eye */
    p72_shot(arc_v3_make(0, 2, 5), 1.5f, true, false); int x0 = 1000, x1 = -1; for (int x = 0; x < 1000; x++) if (p72_px[((size_t)(p72_h / 2) * (size_t)p72_w + (size_t)(p72_w * x / 1000)) * 4]) { x0 = arc_mini(x0, x); x1 = arc_maxi(x1, x); }
    float half = 500 * (float)p72_h / (float)p72_w / tanf(0.5f) * tanf(asinf(1.5f / 5)), got = (float)(x1 - x0) / 2;
    if (!(got <= half + 12 && got > half * 0.5f)) printf("ARC note haze lamp: %.0f wide (%.0f), middle %d\n", (double)got, (double)half, p72_at(50, 50));
    CHECK(p72_at(50, 50) > 10 && got <= half + 12 && got > half * 0.5f);
    free(p72_px); p72_px = NULL; arc_set_haze(NULL); arc__gfx_begin(); arc__gfx_end(false);
}

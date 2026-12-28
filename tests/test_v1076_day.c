/* ARC 0.10.76 self-test: arc_set_day. Where the sun stands, light that never jumps, the sky drawn (sun, stars, clouds), and arc_set_sky ending it.
   Included by test_core.c, after test_v1073_url.c. */
static const uint8_t *p76_look(const arc_day *d, arc_v3 to, float fov, int *w, int *h) {
    static uint8_t *px; arc__gfx_begin(); arc_camera c = { { 0, 0, 0 }, to, { 0, 1, 0.01f }, fov, 0, 0.1f, 100 }; arc_set_camera(&c); if (d) arc_set_day(d);
    arc_draw_box(arc_v3_make(0, -900, 0), arc_v3_make(1, -899, 1), 0); arc__gfx_end(true); free(px); px = arc__gfx_read_frame(w, h); return px;
}
static int p76_mean(const uint8_t *p, int n) { long s = 0; for (int i = 0; i < n; i++) s += p[i * 4] + p[i * 4 + 1] + p[i * 4 + 2]; return (int)(s / (n * 3)); }
static void v1076_tick(int f) {
    if (f != 18) return;
    arc_day d = { .hour = 12 }; arc_day_look l = arc_day_now(&d);
    CHECK(fabsf(l.sun_dir.y - sinf(55 * ARC_PI / 180)) < 1e-4f && l.sun_dir.z < 0 && fabsf(l.sun_dir.x) < 1e-4f && l.night == 0 && l.light > 0xE0E0C0 && l.moon_dir.y < 0);
    d.hour = 6; l = arc_day_now(&d); CHECK(l.sun_dir.x > 0.999f && fabsf(l.sun_dir.y) < 1e-3f && l.light_dir.y > 0.1f);
    d.hour = 18; l = arc_day_now(&d); CHECK(l.sun_dir.x < -0.999f); d.turn = 90; l = arc_day_now(&d); CHECK(l.sun_dir.z > 0.999f || l.sun_dir.z < -0.999f); d.turn = 0;
    d.hour = 0; l = arc_day_now(&d); CHECK(l.night == 1 && l.sun_dir.y < 0 && l.light_dir.y > 0.5f && l.light > 0 && l.light < 0x606080); d.moon = 1; CHECK(arc_day_now(&d).light < l.light / 2); d.moon = 0;
    d.hour = 30; arc_day_look a = arc_day_now(&d); d.hour = 6; arc_day_look b = arc_day_now(&d); CHECK(!memcmp(&a, &b, sizeof a)); d.hour = -18; a = arc_day_now(&d); CHECK(a.ambient == b.ambient);
    d.hour = NAN; l = arc_day_now(&d); CHECK(l.sun_dir.y == l.sun_dir.y && l.night == 1); a = arc_day_now(NULL); CHECK(a.night == 1);
    /* a whole day in 2,880 steps: no colour moves by more than 6 of 255 a step, and the light only changes sides in the dark */
    for (int c = 0; c < 3; c++) {
        arc_day_look was = { 0 }; int worst = 0, dark = 0;
        for (int i = 0; i <= 2880; i++) {
            d = (arc_day){ .hour = (float)i / 120, .clouds = (float)c * 0.5f, .noon_height = c == 2 ? 85.0f : 0 }; l = arc_day_now(&d);
            if (i) for (int k = 0; k < 24; k += 8) { const uint32_t *x = &l.light, *y = &was.light; for (int j = 0; j < 6; j++) worst = arc_maxi(worst, abs((int)(x[j] >> k & 255) - (int)(y[j] >> k & 255))); }
            if (i && arc_v3_dot(l.light_dir, was.light_dir) < 0.9f) { dark++; CHECK((l.light & 0xFF) < 8 && (was.light & 0xFF) < 8 && (was.light >> 16) < 12); }
            was = l;
        }
        CHECK(worst <= 6 && dark == 2);
    }
    d = (arc_day){ .hour = 12, .clouds = 1 }; l = arc_day_now(&d); d.clouds = 0; a = arc_day_now(&d); CHECK((l.light >> 8 & 255) < (a.light >> 8 & 255) / 3); d.night = 3; CHECK(arc_day_now(&d).light == a.light); d.hour = 0; a = arc_day_now(&d); d.night = 0; CHECK((a.ambient & 255) > (arc_day_now(&d).ambient & 255) * 2);
    /* drawn: the sun is white where it stands, clouds change the picture, stars are points, no sky below the horizon */
    arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_fog(0, 0, 0); int w, h; d = (arc_day){ .hour = 10 }; l = arc_day_now(&d);
    const uint8_t *p = p76_look(&d, l.sun_dir, 0.6f, &w, &h); size_t mid = ((size_t)(h / 2) * (size_t)w + (size_t)(w / 2)) * 4; CHECK(p && p[mid] == 255 && p[mid + 1] == 255 && p[0] < 200 && p[2] > p[0] + 40);
    d.hour = 14; p = p76_look(&d, arc_v3_make(-0.3f, 0.6f, 1), 1, &w, &h); int clear = p76_mean(p, w * h); int blue = p[mid + 2] - p[mid]; d.clouds = 1; p = p76_look(&d, arc_v3_make(-0.3f, 0.6f, 1), 1, &w, &h); CHECK(blue > 60 && p[mid + 2] - p[mid] < 40 && p76_mean(p, w * h) != clear);
    d = (arc_day){ 0 }; p = p76_look(&d, arc_v3_make(0.2f, 0.8f, 1), 1, &w, &h); int bright = 0; for (int i = 0; i < w * h; i++) bright += p[i * 4 + 1] > 110; CHECK(p76_mean(p, w * h) < 25 && bright > 5 && bright < w * h / 50);
    d.stars = -1; p = p76_look(&d, arc_v3_make(0.2f, 0.8f, 1), 1, &w, &h); bright = 0; for (int i = 0; i < w * h; i++) bright += p[i * 4 + 1] > 60; CHECK(bright == 0);
    d = (arc_day){ .hour = 12, .clouds = 0.6f }; p = p76_look(&d, arc_v3_make(0, -1, 0.02f), 0.5f, &w, &h); int lo = 255, hi = 0; for (int i = 0; i < w * h; i++) { lo = arc_mini(lo, p[i * 4]); hi = arc_maxi(hi, p[i * 4]); } CHECK(hi - lo <= 2);
    /* the plain sky ends it */
    arc_set_sky(0x204060, 0x204060); p = p76_look(NULL, arc_v3_make(0, 0.5f, 1), 1, &w, &h); CHECK(p[mid] == 0x20 && p[mid + 1] == 0x40 && p[mid + 2] == 0x60 && p[0] == 0x20);
    arc_sky_off(); arc_set_light(arc_v3_make(0.4f, 0.8f, 0.3f), 0xFFFFFF, 0x404040); p76_look(NULL, arc_v3_make(0, 0, 1), 1, &w, &h);
}

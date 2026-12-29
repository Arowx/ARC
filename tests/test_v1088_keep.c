/* ARC 0.10.88 self-test: a picture packed as JPEG in memory is what the file holds and reads back as the picture; reading targets. Included by test_core.c */
static void v1088_tick(int f) {
    if (f != 18) return;
    enum { PW = 61, PH = 37 }; uint8_t *px = (uint8_t *)malloc(PW * PH * 4), *d, *e; size_t n = 7, m = 0; int w = 0, h = 0;
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) { uint8_t *p = px + (y * PW + x) * 4; p[0] = (uint8_t)(x * 4); p[1] = (uint8_t)(y * 6); p[2] = (uint8_t)(200 - x); p[3] = 255; }
    d = arc_image_encode_jpeg(px, PW, PH, 92, &n); CHECK(d && n > 600 && n < PW * PH * 4 && d[0] == 0xFF && d[1] == 0xD8 && d[n - 2] == 0xFF && d[n - 1] == 0xD9);
    e = d ? arc_image_decode(d, n, &w, &h) : NULL; CHECK(e && w == PW && h == PH);
    if (e) { long off = 0; for (int i = 0; i < PW * PH * 4; i++) off += abs(e[i] - px[i]); CHECK(off < PW * PH * 4 * 3L); }
    free(e);
    CHECK(arc_image_save_jpeg("t1088.jpg", px, PW, PH, 92)); e = arc_file_read("t1088.jpg", arc_frame(), &m); CHECK(e && m == n && !memcmp(e, d, n)); remove("t1088.jpg");
    free(d); CHECK(!arc_image_encode_jpeg(NULL, 4, 4, 90, &n) && n == 0); CHECK(!arc_image_encode_jpeg(px, 0, 4, 90, NULL));
    CHECK(!arc_target_read((arc_texture){ 0 }, px)); CHECK(!arc_target_read((arc_texture){ 9999 }, px));
    free(px);
}

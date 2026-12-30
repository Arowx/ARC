/* ARC 0.10.97 self-test: damaged files are refused, and nothing outside them is touched. The checks matter most in a build with 32-bit sizes and a
   sanitizer (tests/damaged_files.c is one: see its head). Included by test_core.c */
static void v1097_be(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint8_t *v1097_own(const void *d, size_t n) { uint8_t *p = (uint8_t *)malloc(n ? n : 1); memcpy(p, d, n); return p; }   /* a copy with nothing behind it */
static bool v1097_mesh(const uint8_t *d, size_t n) {
    arc__mesh_data *o = (arc__mesh_data *)calloc(1, sizeof *o); uint8_t *c = v1097_own(d, n); bool ok = arc__mesh_parse(c, n, "damaged", o);
    if (ok) arc__mesh_data_free(o);
    free(c); free(o); return ok;
}
static uint8_t *v1097_image(const uint8_t *d, size_t n, bool qoi) { int w = 0, h = 0; uint8_t *c = v1097_own(d, n), *r = qoi ? arc__qoi_read(c, n, &w, &h, NULL) : arc__png_read(c, n, &w, &h, NULL); free(c); return r; }
static size_t v1097_png(uint8_t *o, uint32_t w, uint32_t h, size_t raw) {   /* an RGBA picture with `raw` bytes of zeros, stored */
    static const uint8_t SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' }; memset(o, 0, 33); memcpy(o, SIG, 8);
    o[11] = 13; memcpy(o + 12, "IHDR", 4); v1097_be(o + 16, w); v1097_be(o + 20, h); o[24] = 8; o[25] = 6; size_t at = 33, len = at; at += 4; memcpy(o + at, "IDAT", 4); at += 4;
    o[at++] = 0x78; o[at++] = 1;
    while (raw) { size_t k = raw > 65535 ? 65535 : raw; raw -= k; o[at++] = raw ? 0 : 1; o[at++] = (uint8_t)k; o[at++] = (uint8_t)(k >> 8); o[at++] = (uint8_t)~k; o[at++] = (uint8_t)(~k >> 8); memset(o + at, 0, k); at += k; }
    v1097_be(o + len, (uint32_t)(at - len - 8)); memset(o + at, 0, 16); at += 4; memcpy(o + at + 4, "IEND", 4); return at + 12;
}
static void v1097_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void v1097_files(void) {
    size_t cap = 3u << 20; uint8_t *b = (uint8_t *)calloc(cap, 1), *r; size_t n;
    /* PNG */
    n = v1097_png(b, 3, 2, 26); r = v1097_image(b, n, false); CHECK(r != NULL); free(r);   /* (what the test writes is a PNG) */
    n = v1097_png(b, 65537, 16384, 2 * (65537 * 4 + 1)); r = v1097_image(b, n, false); CHECK(r == NULL); free(r);   /* width x height x 4 is 65536 in 32 bits */
    n = v1097_png(b, 3, 2, 26); memset(b + n, 0, 12); memcpy(b + n - 12 + 4, "IHDR", 4); r = v1097_image(b, n, false); CHECK(r == NULL); free(r);   /* ends in an empty IHDR */
    n = v1097_png(b, 3, 2, 26); v1097_be(b + 33, 0xFFFFFFF8u); r = v1097_image(b, n, false); CHECK(r == NULL); free(r);
    /* QOI */
    memset(b, 0, 64); memcpy(b, "qoif", 4); v1097_be(b + 4, 4); v1097_be(b + 8, 4); b[12] = 4; memset(b + 14, 0xC0, 8);
    for (int k = 0; k < 3; k++) { static const uint8_t OP[3] = { 0xFF, 0xFE, 0x80 }; b[21] = OP[k]; r = v1097_image(b, 22, true); CHECK(r == NULL); free(r); }
    b[14] = 0xC0 | 15; r = v1097_image(b, 23, true); CHECK(r != NULL && r[3] == 255); free(r);   /* a whole one: one run */
    v1097_be(b + 4, 16384); v1097_be(b + 8, 16384); r = v1097_image(b, 23, true); CHECK(r == NULL); free(r);   /* a gigabyte out of 23 bytes */
    /* meshes */
    memset(b, 0, 256); memcpy(b, "ARCM", 4); b[4] = 4; b[8] = 1; v1097_u32(b + 20, 0xFFFFFFF8u); CHECK(!v1097_mesh(b, 66));   /* a texture of almost 4 GB */
    v1097_u32(b + 20, 0); CHECK(v1097_mesh(b, 72));
    v1097_u32(b + 24, 0xFFFFFFF0u); memcpy(b + 72, "MATL", 4); (void)v1097_mesh(b, 76);
    v1097_u32(b + 24, 56); v1097_u32(b + 72 + 40, 0xFFFFFFFFu); v1097_u32(b + 72 + 44, 60); (void)v1097_mesh(b, 72 + 56);   /* maps that say more than there is */
    memset(b, 0, 256); memcpy(b, "ARCM", 4); b[4] = 5; b[8] = 1; v1097_u32(b + 56, 0xFFFFFFFEu); CHECK(!v1097_mesh(b, 80));
    v1097_u32(b + 56, 0); v1097_u32(b + 20, 0xFFFFFFF8u); CHECK(!v1097_mesh(b, 80));
    {   /* parts within parts, 20,000 deep */
        enum { DEEP = 20000, ONE = 68 + 44 }; size_t all = (size_t)DEEP * ONE + 68; memset(b, 0, all);
        for (size_t i = 0; i <= DEEP; i++) { uint8_t *q = b + i * ONE; memcpy(q, "ARCM", 4); q[4] = 2; q[8] = 1; if (i < DEEP) { memcpy(q + 68, "PART", 4); v1097_u32(q + 72, (uint32_t)(all - i * ONE - 76)); } }
        CHECK(v1097_mesh(b, all));
    }
    /* zlib: a dynamic block whose code lengths stop at a bad symbol */
    { static const uint8_t Z[] = { 0x78, 0x9C, 0x05, 0xE0, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }; size_t got = 0; uint8_t *c = v1097_own(Z, sizeof Z); r = arc__inflate(c, sizeof Z, 0, &got); CHECK(r == NULL || got < 4096); free(r); free(c); }
    /* sounds */
    int16_t *pcm = NULL; int fr, ch, rate;
    memset(b, 0, 60000); memcpy(b, "qoaf", 4); v1097_be(b + 4, 0x10000001u); n = 8;
    for (int k = 0; k < 3; k++) { b[n] = 8; b[n + 2] = 0xBB; b[n + 3] = 0x80; b[n + 4] = 5120 >> 8; size_t fs = 8 + 128 + 256 * 64; b[n + 6] = (uint8_t)(fs >> 8); b[n + 7] = (uint8_t)fs; n += fs; }
    { uint8_t *c = v1097_own(b, n); const char *e = arc__sound_decode(c, n, &pcm, &fr, &ch, &rate); CHECK(e != NULL); if (!e) free(pcm);   /* samples x channels x 2 is 16 in 32 bits */
      v1097_be(c + 4, 0x03000000u); e = arc__sound_decode(c, n, &pcm, &fr, &ch, &rate); CHECK(!e && fr == 15360 && ch == 8); if (!e) free(pcm);   /* cut short: what is there */
      free(c); }
    memset(b, 0, 64); memcpy(b, "RIFF", 4); memcpy(b + 8, "WAVEfmt ", 8); b[16] = 16; b[20] = 1; b[22] = 1; b[25] = 1; b[34] = 16; memcpy(b + 36, "data", 4); v1097_u32(b + 40, 0xFFFFFFF0u);
    { uint8_t *c = v1097_own(b, 48); const char *e = arc__sound_decode(c, 48, &pcm, &fr, &ch, &rate); CHECK(!e && fr == 2); if (!e) free(pcm); free(c); }
    /* animations and fonts */
    memset(b, 0, 400); memcpy(b, "ARCA", 4); b[4] = 1; b[8] = 128; b[12] = 1; n = 80 + 128 * 140; memset(b + 80, 0, n); v1097_u32(b + n + 36, 838861); { uint8_t *c = v1097_own(b, n + 44 + 5120); CHECK(!arc_anim_from_memory(c, n + 44 + 5120).id); free(c); }
    memset(b, 0, 64); memcpy(b, "ARCF", 4); b[4] = 1; memset(b + 16, 0xFF, 6); { uint8_t *c = v1097_own(b, 64); CHECK(!arc_font_from_memory(c, 64).id); free(c); }
    free(b);
}

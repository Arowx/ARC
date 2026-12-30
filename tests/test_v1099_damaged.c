/* ARC 0.10.99 self-test: what tools/fuzz.py found, kept as ordinary checks. Included by test_core.c and damaged_files.c, after test_v1097_damaged.c */
static size_t v1099_jpeg(uint8_t *o, int w, int h, const uint8_t bits[16]) {   /* grey; every table the same, codes as bits[] says */
    size_t n = 0; o[n++] = 0xFF; o[n++] = 0xD8; o[n++] = 0xFF; o[n++] = 0xDB; o[n++] = 0; o[n++] = 67; o[n++] = 0; memset(o + n, 1, 64); n += 64;
    int total = 0; for (int i = 0; i < 16; i++) total += bits[i];
    for (int t = 0; t < 2; t++) { o[n++] = 0xFF; o[n++] = 0xC4; o[n++] = (uint8_t)((19 + total) >> 8); o[n++] = (uint8_t)(19 + total); o[n++] = (uint8_t)(t << 4); memcpy(o + n, bits, 16); n += 16; memset(o + n, 0, (size_t)total); n += (size_t)total; }
    static const uint8_t SOS[10] = { 0xFF, 0xDA, 0, 8, 1, 1, 0, 0, 63, 0 };
    uint8_t sof[13] = { 0xFF, 0xC0, 0, 11, 8, (uint8_t)(h >> 8), (uint8_t)h, (uint8_t)(w >> 8), (uint8_t)w, 1, 1, 0x11, 0 }; memcpy(o + n, sof, 13); n += 13; memcpy(o + n, SOS, 10); n += 10;
    memset(o + n, 0, 40); n += 40; o[n++] = 0xFF; o[n++] = 0xD9; return n;
}
static uint8_t *v1099_read(const uint8_t *d, size_t n) { int w = 0, h = 0; uint8_t *c = v1097_own(d, n), *r = arc__jpeg_read(c, n, &w, &h); free(c); return r; }
static void v1099_files(void) {
    uint8_t b[2048], *r; size_t n;
    static const uint8_t GOOD[16] = { 0, 1 }, MANY[16] = { 255 }, THREE[16] = { 0, 5 };
    n = v1099_jpeg(b, 16, 16, GOOD); r = v1099_read(b, n); CHECK(r && r[0] == 128 && r[3] == 255); free(r);   /* (what the test writes is a JPEG) */
    n = v1099_jpeg(b, 16, 16, MANY); r = v1099_read(b, n); CHECK(r == NULL); free(r);    /* 255 codes of one bit: the table has room for two */
    n = v1099_jpeg(b, 16, 16, THREE); r = v1099_read(b, n); CHECK(r == NULL); free(r);   /* five of two bits */
    n = v1099_jpeg(b, 16000, 16000, GOOD); r = v1099_read(b, n); CHECK(r == NULL); free(r);   /* 256 million pixels out of 200 bytes */
    for (size_t k = 0; k < 24; k += 5) { memset(b, 0, k); size_t got = 0; uint8_t *c = v1097_own(b, k), *w = arc__replay_widen(c, k, &got); CHECK(w && got >= 20); free(w); free(c); }   /* a replay cut short in its head */
    memset(b, 0xFF, sizeof b); memcpy(b, "qoaf", 4); b[4] = b[5] = 0; b[6] = 20; b[7] = 0; n = 8 + 8 + 16 + 256 * 8; b[8] = 1; b[9] = 0; b[10] = 0xBB; b[11] = 0x80; b[12] = 20; b[13] = 0; b[14] = 8; b[15] = 0x18;
    for (size_t i = 16; i < 32; i += 2) { b[i] = 0x7F; b[i + 1] = 0xFF; }
    if (n <= sizeof b + 24) { static uint8_t q[2100]; memset(q, 0xFF, sizeof q); memcpy(q, b, 32); int16_t *pcm = NULL; int f = 0, ch = 0, rate = 0; const char *e = arc__sound_decode(q, n, &pcm, &f, &ch, &rate); CHECK(!e && f == 5120); if (!e) free(pcm); }   /* the filter runs away: it wraps, nothing more */
}

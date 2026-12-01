/* ARC 0.10.22 self-test: ASTC 4x4 textures (.arct version 3) and per-device variants. v1022_astc is an 8x8 texture
   from tools/texastc.py: two opaque blocks (mode 8) and two with alpha (mode 12); v1022_want is texture2ddecoder's
   decode of it (an independent ASTC decoder). Then x.astc.arct is picked over x.arct only when ASTC is preferred.
   Included by test_core.c; names start with v1022_. */
static const uint8_t v1022_astc[96] = {
    65, 82, 67, 84, 3, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0, 1, 0, 0, 0,
    0, 0, 0, 0, 64, 0, 0, 0, 66, 2, 193, 41, 21, 94, 132, 33, 223, 45, 80, 149, 40, 54, 197, 152,
    83, 128, 107, 58, 33, 26, 196, 69, 42, 17, 89, 177, 220, 1, 81, 15, 66, 2, 173, 69, 114, 235, 146, 39,
    220, 254, 149, 6, 238, 47, 45, 8, 83, 128, 79, 86, 62, 124, 130, 132, 161, 25, 2, 97, 167, 215, 246, 236,
};
static const uint8_t v1022_want[256] = {
    50, 46, 155, 255, 64, 24, 23, 255, 61, 29, 53, 255, 49, 48, 171, 255, 151, 32, 9, 41, 191, 49, 201, 64,
    170, 40, 104, 52, 184, 46, 170, 60, 45, 54, 205, 255, 56, 37, 103, 255, 59, 32, 72, 255, 64, 24, 23, 255,
    151, 32, 9, 41, 157, 35, 41, 45, 151, 32, 9, 41, 178, 44, 138, 57, 50, 46, 155, 255, 49, 48, 171, 255,
    49, 48, 171, 255, 66, 22, 8, 255, 170, 40, 104, 52, 197, 52, 233, 68, 178, 44, 138, 57, 191, 49, 201, 64,
    59, 32, 72, 255, 47, 51, 186, 255, 47, 51, 186, 255, 40, 61, 250, 255, 151, 32, 9, 41, 184, 46, 170, 60,
    191, 49, 201, 64, 178, 44, 138, 57, 44, 141, 38, 255, 46, 143, 50, 255, 50, 149, 88, 255, 62, 163, 176, 255,
    171, 121, 239, 155, 172, 131, 206, 168, 174, 152, 140, 195, 171, 121, 239, 155, 50, 149, 88, 255, 68, 171, 226, 255,
    55, 155, 123, 255, 55, 155, 123, 255, 172, 131, 206, 168, 172, 131, 206, 168, 177, 174, 70, 223, 171, 121, 239, 155,
    44, 141, 38, 255, 53, 153, 111, 255, 59, 159, 153, 255, 60, 161, 164, 255, 173, 142, 173, 182, 174, 152, 140, 195,
    176, 164, 103, 210, 176, 164, 103, 210, 68, 171, 226, 255, 55, 155, 123, 255, 62, 163, 176, 255, 49, 147, 73, 255,
    179, 195, 4, 250, 178, 185, 37, 237, 179, 195, 4, 250, 177, 174, 70, 223,
};
static const uint8_t v1022_green[96] = {
    65, 82, 67, 84, 3, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0, 1, 0, 0, 0,
    0, 0, 0, 0, 64, 0, 0, 0, 66, 2, 1, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    66, 2, 1, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 66, 2, 1, 0, 2, 1, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 66, 2, 1, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
static const uint8_t v1022_red[64] = {
    65, 82, 67, 84, 1, 0, 0, 0, 1, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0, 1, 0, 0, 0,
    0, 0, 0, 0, 32, 0, 0, 0, 0, 248, 0, 248, 0, 0, 0, 0, 0, 248, 0, 248, 0, 0, 0, 0,
    0, 248, 0, 248, 0, 0, 0, 0, 0, 248, 0, 248, 0, 0, 0, 0,
};
static void v1022_write(const char *path, const uint8_t *d, size_t n) { FILE *f = fopen(path, "wb"); if (f) { fwrite(d, 1, n, f); fclose(f); } }
static void v1022_init(void) {
    arc__ctex c; CHECK(arc__ctex_open(v1022_astc, sizeof v1022_astc, &c));
    CHECK(c.fmt == ARC_TEXFMT_ASTC4 && c.w == 8 && c.h == 8 && c.bytes == 64);
    uint8_t *px = arc__ctex_decode(&c, 0); CHECK(px && !memcmp(px, v1022_want, sizeof v1022_want)); free(px);
    arc__ctex_free(&c);
    uint8_t v2[sizeof v1022_astc]; memcpy(v2, v1022_astc, sizeof v2); v2[4] = 2; CHECK(!arc__ctex_open(v2, sizeof v2, &c));   /* ASTC needs version 3 */
    memcpy(v2, v1022_astc, sizeof v2); v2[32 + 1] = 0x07;                                 /* another block mode: refused, not misread */
    if (arc__ctex_open(v2, sizeof v2, &c)) { uint8_t *q = arc__ctex_decode(&c, 0); CHECK(!q); free(q); arc__ctex_free(&c); }
    /* variants: x.astc.arct only when ASTC is preferred (a phone GPU; here forced, decoded on the CPU) */
    v1022_write("v1022_tile.arct", v1022_red, sizeof v1022_red);
    v1022_write("v1022_tile.astc.arct", v1022_green, sizeof v1022_green);
    arc_texture a = arc_texture_load("v1022_tile.arct");
    CHECK(a.id && arc__textures[a.id].rgba && arc__textures[a.id].rgba[0] == 255 && arc__textures[a.id].rgba[1] == 0);   /* BC: red */
    arc__set_prefer_astc(1);
    arc_texture b = arc_texture_load("v1022_tile.arct");
    CHECK(b.id && arc__textures[b.id].rgba && arc__textures[b.id].rgba[0] == 0 && arc__textures[b.id].rgba[1] == 255);   /* ASTC: green */
    char vb[64]; CHECK(!strcmp(arc__asset_variant("v1022_none.arct", vb, sizeof vb), "v1022_none.arct"));          /* no variant: as asked */
    CHECK(!strcmp(arc__asset_variant("v1022_tile.png", vb, sizeof vb), "v1022_tile.png"));
    arc__set_prefer_astc(0);
    remove("v1022_tile.arct"); remove("v1022_tile.astc.arct");
}

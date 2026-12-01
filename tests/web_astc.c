/* ARC 0.10.22 web test: per-device textures (tests/web_astc_test.py runs it in headless Chromium).
 * assets/lvl/wall.arct (BC1) and wall.astc.arct (ASTC 4x4) are in a WEB_PACKS build, so the BC file is in lvl.bc.arcpak
 * and the ASTC one in lvl.astc.arcpak. The game loads "assets/lvl/wall.arct" in a queued group and checks:
 *   - the texture's format on the GPU: BC1 normally, ASTC 4x4 with --prefer-astc --expect-astc (a phone's choice);
 *   - that only the pack it needed was fetched;
 *   - that the GPU's decode, drawn 1:1, matches ARC's own CPU decode of the same file (within 2 levels).
 * Prints "ARC test web astc OK n/n" (or FAILED). */
#include "arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static arc_texture t, ref; static arc_load_group g; static int step, draws, shot_at, checks, fails; static bool want;   /* draws: frames drawn (a screenshot is saved after its frame) */
#define CK(c, ...) do { checks++; if (!(c)) { fails++; printf("ARC log web astc FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void init(void) {
    want = arc_arg_flag("expect-astc");
    arc_load_begin(0); t = arc_texture_load("assets/lvl/wall.arct"); g = arc_load_end();
}
static void tick(void) {
    if (step == 0 && arc_load_done(g)) {
        int f = arc_texture_format(t), sa = arc_pack_state("lvl.astc.arcpak"), sb = arc_pack_state("lvl.bc.arcpak");
        printf("ARC log web astc format=%d takes_astc=%d takes_bc1=%d pack_astc=%d pack_bc=%d\n", f,
               arc_texture_format_supported(ARC_TEXFMT_ASTC4), arc_texture_format_supported(ARC_TEXFMT_BC1), sa, sb);
        CK(f == (want ? ARC_TEXFMT_ASTC4 : ARC_TEXFMT_BC1), "texture format %d", f);
        CK((want ? sa : sb) == ARC_PACK_READY, "the pack it needs is not ready (%d)", want ? sa : sb);
        CK((want ? sb : sa) == ARC_PACK_NONE, "the other format's pack was fetched too (%d)", want ? sb : sa);
        size_t n = 0; uint8_t *d = arc_file_read(want ? "assets/lvl/wall.astc.arct" : "assets/lvl/wall.arct", arc_frame(), &n);
        int w = 0, h = 0; uint8_t *px = d ? arc_image_decode(d, n, &w, &h) : NULL;
        CK(px != NULL, "ARC's CPU decode of the file failed");
        if (px) ref = arc_texture_create(w, h, px, false);
        free(px);
        arc_screenshot_after_frame("astc.png"); step = 1; shot_at = draws + 3;
    } else if (step == 1 && draws >= shot_at) {
        int w = 0, h = 0; uint8_t *px = arc_image_load("astc.png", &w, &h);
        CK(px && w >= 520 && h >= 256, "no screenshot (%dx%d)", w, h);
        if (px && w >= 520 && h >= 256) {
            int mx = 0; double sum = 0;
            for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) for (int c = 0; c < 3; c++) {
                int a = px[((size_t)y * (size_t)w + (size_t)x) * 4 + c], b = px[((size_t)y * (size_t)w + (size_t)x + 264) * 4 + c];
                int df = abs(a - b); if (df > mx) mx = df; sum += df;
            }
            printf("ARC log web astc GPU vs CPU decode: max=%d mean=%.4f\n", mx, sum / (256.0 * 256.0 * 3.0));
            CK(mx <= 2, "the GPU draws the texture differently from ARC's decode (max %d)", mx);
        }
        free(px);
        printf("ARC test web astc %s %d/%d checks passed\n", fails ? "FAILED" : "OK", checks - fails, checks); fflush(stdout);
        step = 2; arc_quit();
    }
}
static void draw(float alpha) {
    (void)alpha; draws++;
    if (step >= 1 && ref.id) {   /* the GPU's texture and ARC's decode, 256 x 256 texels each, 1:1 */
        arc_draw_texture_ex(t, 0, 0, 256, 256, 0, 0, 256, 256, 0, 0, 0, ARC_WHITE);
        arc_draw_texture_ex(ref, 0, 0, 256, 256, 264, 0, 256, 256, 0, 0, 0, ARC_WHITE);
    }
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "web astc", .width = 640, .height = 360, .clear_color = 0x000000, .init = init, .tick = tick, .draw = draw };
}

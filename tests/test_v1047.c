/* ARC 0.10.47 self-test: how a real lamp fades (arc__lt_fade). The pictures, on every renderer, are in test_post.c
   (L_AOREF..L_FADE). Included by test_core.c (after test_v1046.c). */
static void v1047_init(void) {
    CHECK(ARC_HAS_REAL_FALLOFF == 1047);
    float r = 1.0f / 100;   /* range 10 */
    CHECK(fabsf(arc__lt_fade(25, r) - 0.5625f) < 1e-6f && arc__lt_fade(100, r) == 0 && arc__lt_fade(0, r) == 1);   /* as before */
    CHECK(fabsf(arc__lt_fade(1, -r) - 1) < 0.05f && fabsf(arc__lt_fade(1, -r) / arc__lt_fade(4, -r) - 4) < 0.2f);     /* a quarter at twice the distance */
    CHECK(arc__lt_fade(100, -r) == 0 && arc__lt_fade(400, -r) == 0 && arc__lt_fade(99, -r) < 1e-4f && arc__lt_fade(0, -r) <= 25.001f);
    bool falls = true; for (int i = 1; i < 120; i++) if (arc__lt_fade((float)i, -r) > arc__lt_fade((float)(i - 1), -r)) falls = false;
    CHECK(falls);
}

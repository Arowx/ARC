/* ARC 0.10.44 self-test: linear light (arc_set_linear_light). The pictures, on every renderer, are in test_post.c
   (L_LINOFF..L_LINPOST). Included by test_core.c (after test_v1041.c). */
static void v1044_init(void) {
    CHECK(ARC_HAS_LINEAR_LIGHT == 1044 && !arc_linear_light());   /* off unless asked for */
    CHECK(arc__to_linear(0) == 0 && arc__to_linear(-1) == 0 && arc__to_linear(1) == 1 && arc__to_linear(4) == 4);
    CHECK(fabsf(arc__from_linear(0.5f) - 0.7297f) < 0.001f && arc__from_linear(1) == 1 && arc__from_linear(4) == 4);
    bool back = true;
    for (int i = 0; i <= 255; i++) { float x = (float)i / 255.0f; if (fabsf(arc__from_linear(arc__to_linear(x)) - x) > 0.0005f) back = false; }
    CHECK(back);                                                  /* there and back: every 8-bit colour */
    arc_set_linear_light(true); CHECK(arc_linear_light());
    arc_set_linear_light(false); CHECK(!arc_linear_light());
}

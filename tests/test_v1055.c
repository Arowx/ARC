/* ARC 0.10.55 self-test: the pad in use, and rumble (mixing, fading, the setting, limits, the `pad N rumble` command).
   Included by test_core.c; v1055_init() runs in init. What reaches a real motor is the platforms' part. */
static bool v1055_at(int p, float low, float high) { float l, h; arc__rumble_get(p, &l, &h); return fabsf(l - low) < 1e-3f && fabsf(h - high) < 1e-3f; }
static void v1055_init(void) {
    CHECK(arc_pad_in_use() == -1 && arc_rumble() == 1.0f);
    arc_pad_rumble(-1, 1, 1, 1);                                     /* nobody holds a pad: nothing shakes */
    for (int p = 0; p < ARC_MAX_PADS; p++) CHECK(v1055_at(p, 0, 0));
    arc__input_pad_slot(1, true); arc__input_test_step(); CHECK(arc_pad_in_use() == -1);   /* plugged in is not in use */
    arc__input_pad_axis(1, ARC_AXIS_LX, 0.15f); arc__input_test_step(); CHECK(arc_pad_in_use() == -1);   /* a worn stick drifting */
    arc__input_pad_axis(1, ARC_AXIS_LX, 0.9f); arc__input_test_step(); CHECK(arc_pad_in_use() == 1);
    arc__input_pad_axis(1, ARC_AXIS_LX, 0); arc__input_test_step(); CHECK(arc_pad_in_use() == 1);        /* let go: still the one */
    arc_pad_rumble(-1, 0.8f, 0.4f, 0.5f); CHECK(v1055_at(1, 0.8f, 0.4f) && v1055_at(0, 0, 0));
    arc__rumble_tick(0.25f); CHECK(v1055_at(1, 0.4f, 0.2f));          /* halfway through, half as strong */
    arc_pad_rumble(1, 0.1f, 0.9f, 1); CHECK(v1055_at(1, 0.4f, 0.9f)); /* each motor: the strongest, not the sum */
    arc_set_rumble(0.5f); CHECK(v1055_at(1, 0.2f, 0.45f) && arc_rumble() == 0.5f);
    arc_set_rumble(-3); CHECK(v1055_at(1, 0, 0) && arc_rumble() == 0); arc_set_rumble(7); CHECK(arc_rumble() == 1.0f);
    arc__rumble_tick(0.25f); CHECK(v1055_at(1, 0.075f, 0.675f)); arc__rumble_tick(1); CHECK(v1055_at(1, 0, 0));   /* and over */
    arc_pad_rumble(1, 5, -2, 1); CHECK(v1055_at(1, 1, 0)); arc_pad_rumble_stop(0); CHECK(v1055_at(1, 1, 0)); arc_pad_rumble_stop(1); CHECK(v1055_at(1, 0, 0));
    arc_pad_rumble(1, 1, 1, 0); arc_pad_rumble(1, 1, 1, -1); arc_pad_rumble(ARC_MAX_PADS, 1, 1, 1); CHECK(v1055_at(1, 0, 0));
    arc_pad_rumble(1, 1, 0, 1e9f); for (int i = 0; i < 40; i++) arc__rumble_tick(0.25f); CHECK(v1055_at(1, 0, 0));   /* ten seconds at most */
    arc_pad_rumble(1, 1, 0, 2); for (int i = 0; i < 30; i++) arc_pad_rumble(1, 0.1f, 0.1f, 0.1f);
    CHECK(v1055_at(1, 1, 0.1f)); arc_pad_rumble_stop(-1); CHECK(v1055_at(1, 0, 0));   /* small ones never push out a big one */
    arc__test_command("pad 1 rumble 0.25 0.75 1"); CHECK(v1055_at(1, 0.25f, 0.75f)); arc_pad_rumble_stop(-1);
    /* back to the mouse or keyboard: the pad on the desk stays still */
    arc__input_key(ARC_KEY_W, true); arc__input_test_step(); CHECK(arc_pad_in_use() == -1);
    arc_pad_rumble(-1, 1, 1, 1); CHECK(v1055_at(1, 0, 0));
    arc__input_key(ARC_KEY_W, false); arc__input_pad_button(1, ARC_PAD_A, true); arc__input_test_step(); CHECK(arc_pad_in_use() == 1);
    arc__input_key(ARC_KEY_W, true); arc__input_test_step(); CHECK(arc_pad_in_use() == 1);   /* both at once: the pad */
    arc__input_key(ARC_KEY_W, false); arc__input_pad_slot(1, false); arc__input_test_step(); CHECK(arc_pad_in_use() == -1);   /* unplugged */
}

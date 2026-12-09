/* ARC 0.10.26 self-test: physical keys (Echo Meridian's request). The position table: on a French AZERTY keyboard
   the key left of E sends the scan code 0x11 with the layout's 'Z'; with physical keys ARC reports ARC_KEY_W, and the
   key printed A (scan 0x10, US Q) reports ARC_KEY_Q. Windows uses the scan code, Linux the evdev code (keycode - 8),
   the same numbers for this part of the keyboard. Headless there is no layout to ask, so labels are the key names.
   Included by test_core.c. */
static void v1026_init(void) {
    /* every letter and digit has a position, and the table goes both ways */
    int ok = 1;
    for (int k = 'A'; k <= 'Z'; k++) { int sc = arc__scancode_of((arc_key)k); ok &= sc > 0 && arc__key_from_scancode((unsigned)sc) == (arc_key)k; }
    for (int k = '0'; k <= '9'; k++) { int sc = arc__scancode_of((arc_key)k); ok &= sc > 0 && arc__key_from_scancode((unsigned)sc) == (arc_key)k; }
    CHECK(ok);
    /* US positions: W A S D, the AZERTY Z / Q / M places, punctuation */
    CHECK(arc__key_from_scancode(0x11) == ARC_KEY_W && arc__key_from_scancode(0x1E) == ARC_KEY_A);
    CHECK(arc__key_from_scancode(0x1F) == ARC_KEY_S && arc__key_from_scancode(0x20) == ARC_KEY_D);
    CHECK(arc__key_from_scancode(0x10) == ARC_KEY_Q && arc__key_from_scancode(0x2C) == ARC_KEY_Z);
    CHECK(arc__key_from_scancode(0x27) == ARC_KEY_SEMICOLON && arc__key_from_scancode(0x32) == ARC_KEY_M);
    CHECK(arc__key_from_scancode(0x02) == ARC_KEY_1 && arc__key_from_scancode(0x0B) == ARC_KEY_0);
    CHECK(arc__key_from_scancode(0x29) == ARC_KEY_GRAVE && arc__key_from_scancode(0x35) == ARC_KEY_SLASH);
    /* keys that don't depend on the layout keep their own mapping: Escape, Space, Enter, F1, arrows (evdev 103..108) */
    CHECK(arc__key_from_scancode(0x01) == ARC_KEY_NONE && arc__key_from_scancode(0x39) == ARC_KEY_NONE);
    CHECK(arc__key_from_scancode(0x1C) == ARC_KEY_NONE && arc__key_from_scancode(0x3B) == ARC_KEY_NONE);
    CHECK(arc__key_from_scancode(105) == ARC_KEY_NONE && arc__scancode_of(ARC_KEY_LEFT) == 0 && arc__scancode_of(ARC_KEY_SPACE) == 0);
    /* the switch (off by default in the self-test) and its dump field */
    bool was = arc_input_physical();
    arc_input_physical_keys(true); CHECK(arc_input_physical());
    arc_input_physical_keys(false); CHECK(!arc_input_physical());
    arc_input_physical_keys(was);
    /* labels: headless has no layout, so they are the ARC names */
    CHECK(!strcmp(arc_key_label(ARC_KEY_W), "W") && !strcmp(arc_key_label(ARC_KEY_SEMICOLON), arc_key_name(ARC_KEY_SEMICOLON)));
    CHECK(!strcmp(arc_key_label(ARC_KEY_LEFT), "LEFT") && !strcmp(arc_key_label(ARC_KEY_SPACE), "SPACE"));
}

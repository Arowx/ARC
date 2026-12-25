/* ARC 0.10.49 self-test: Alt+Enter and F11 ask for full screen (arc__fs_want; headless has no window to switch), and what
   the game sees of them. Included by test_core.c (after test_v1047.c). */
static bool v1049_took(void) { bool w = arc__fs_want; arc__fs_want = false; return w; }
static void v1049_init(void) {
    CHECK(ARC_HAS_FULLSCREEN_KEYS == 1049);
    arc__input_clear(); arc__fs_want = false;
    /* Enter alone is the game's */
    arc__input_key(ARC_KEY_ENTER, true); arc__input_test_step(); CHECK(!v1049_took() && arc_key_pressed(ARC_KEY_ENTER));
    arc__input_key(ARC_KEY_ENTER, false); arc__input_test_step(); CHECK(!arc_key_down(ARC_KEY_ENTER));
    /* Alt+Enter: once, however long it is held, and the game never sees the Enter, also when Alt goes up first */
    arc__input_key(ARC_KEY_ALT, true); arc__input_key(ARC_KEY_ENTER, true); CHECK(v1049_took());
    arc__input_key(ARC_KEY_ENTER, true); arc__input_key(ARC_KEY_ALT, false); arc__input_key(ARC_KEY_ENTER, true);
    arc__input_test_step(); CHECK(!v1049_took() && !arc_key_down(ARC_KEY_ENTER));
    arc__input_key(ARC_KEY_ENTER, false); arc__input_key(ARC_KEY_ENTER, true); arc__input_test_step(); CHECK(!v1049_took() && arc_key_pressed(ARC_KEY_ENTER));
    arc__input_key(ARC_KEY_ENTER, false);
    /* F11: once a press, until the game reads the key itself; Alt+Enter still works then */
    arc__input_key(ARC_KEY_F11, true); CHECK(v1049_took()); arc__input_key(ARC_KEY_F11, true); CHECK(!v1049_took());
    arc__input_key(ARC_KEY_F11, false); arc__input_key(ARC_KEY_F11, true); CHECK(v1049_took()); arc__input_key(ARC_KEY_F11, false);
    arc__input_test_step(); arc__input_test_step(); (void)arc_key_pressed(ARC_KEY_F11);
    arc__input_key(ARC_KEY_F11, true); arc__input_test_step(); CHECK(!v1049_took() && arc_key_pressed(ARC_KEY_F11)); arc__input_key(ARC_KEY_F11, false);
    arc__input_key(ARC_KEY_ALT, true); arc__input_key(ARC_KEY_ENTER, true); CHECK(v1049_took());
    arc__input_clear(); arc__input_test_step(); arc__input_test_step();
}

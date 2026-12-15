/* ARC 0.10.28 self-test: window size and screen modes (CubeMark). Headless there is no window or monitor: every call
   says no and changes nothing. The real tests are by hand on Windows (and Linux with XRandR). Included by test_core.c. */
static void v1028_init(void) {
    CHECK(!arc_window_set_size(1280, 720));
    CHECK(!arc_window_set_size(0, 0));
    arc_display_mode m[4] = { { 1, 2, 3 } };
    CHECK(arc_display_modes(m, 4) == 0 && arc_display_modes(NULL, 0) == 0);
    arc_display_mode c = arc_display_current(); CHECK(c.w == 0 && c.h == 0 && c.hz == 0);
    CHECK(!arc_window_set_fullscreen_mode(1920, 1080, 0));
    CHECK(!arc_window_set_fullscreen_mode(0, 0, 0));
    CHECK(!arc_window_set_fullscreen_mode(-1, 720, 0));
    CHECK(!arc_window_fullscreen());
    CHECK(ARC_HAS_DISPLAY_MODES == 1028);
}

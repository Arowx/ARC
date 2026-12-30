/* ARC 0.11.0 self-test: the phone's keyboard and the UI kit (on a phone the platform says how much it covers; here the test does). Included by test_core.c, after test_v1017.c */
static char v1100_name[16]; static int v1100_mode;
static void v1100_panel(void) { if (v1100_mode < 2) { arc_ui_begin("Phone1100", 10, 400, 200); arc_ui_button("Ok1100"); if (!v1100_mode) arc_ui_text("Name1100", v1100_name, sizeof v1100_name); arc_ui_end(); } }
static void v1100_init(void) {
    static uint8_t saved[1 << 16]; arc_writer w = { saved, sizeof saved, 0 }; arc__ui_state(&w);
    float x, y0, y1, H = (float)arc_height(); v7_build = v1100_panel; v1100_mode = 0; arc_rectf whole = arc_safe_area();
    v7_steps(2); CHECK(arc__ui_find("Name1100", &x, &y0) && !arc__ui_typing());
    arc__input_mouse(x, y0); arc__input_key(ARC_MOUSE_LEFT, true); v7_step(); arc__input_key(ARC_MOUSE_LEFT, false); v7_step(); CHECK(arc__ui_typing());   /* in the field: a phone shows its keyboard */
    arc__ui_keyboard_px = H * 0.55f; v7_steps(3); CHECK(arc__ui_find("Name1100", &x, &y1) && y1 < H * 0.45f && y1 < y0 && y1 > 0);   /* the panel has moved up */
    arc_rectf left = arc_safe_area(); CHECK(fabsf(left.h - (whole.h - H * 0.55f)) < 1 && left.y == whole.y);
    arc__ui_keyboard_px = 0; v7_steps(2); CHECK(arc__ui_find("Name1100", &x, &y1) && fabsf(y1 - y0) < 0.01f);   /* and is back where it was */
    v1100_mode = 2; v7_step(); CHECK(!arc__ui_typing() || arc_tick_count() < 3);   /* (the clock stands still in init) */
    arc_show_keyboard(true); CHECK(arc__ui_typing()); arc_show_keyboard(false);
    v7_build = NULL; v7_step(); arc__input_mouse(0, 0); arc__input_test_step(); arc__input_test_step(); arc_reader r = { saved, w.len, 0, false }; CHECK(arc__ui_state_read(&r, true) && !r.fail);
}

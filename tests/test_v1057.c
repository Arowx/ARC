/* ARC 0.10.57 self-test: the in-game console (opening, typing and editing, history, Tab, what the game doesn't see, replies).
   Included by test_core.c; v1057_init() runs in init. */
static float v1057_a, v1057_b;
static const char *v1057_in(int *cur) { const char *in, *last; int c; arc__con_test(&in, &c, &last); if (cur) *cur = c; return in; }
static const char *v1057_last(void) { const char *in, *last; int c; arc__con_test(&in, &c, &last); return last; }
static void v1057_key(arc_key k) { arc__input_key(k, true); arc__input_key(k, false); }
static void v1057_type(const char *s) { while (*s) { arc__input_key(ARC_KEY_SPACE, true); arc__input_char(arc_utf8_next(&s)); arc__input_key(ARC_KEY_SPACE, false); } }
static void v1057_init(void) {
    arc_var("v1057_apple", &v1057_a, 1); arc_var("v1057_apricot", &v1057_b, 2);
    /* off: the key is an ordinary key and nothing opens */
    v1057_key(ARC_KEY_GRAVE); arc__input_test_step(); CHECK(!arc_console_is_open() && arc_key_down(ARC_KEY_GRAVE)); arc__input_test_step();
    arc__con_start(true);
    arc__input_key(ARC_KEY_W, true); arc__input_test_step(); CHECK(arc_key_down(ARC_KEY_W));
    /* the key opens it, its own character isn't typed, held down it doesn't flicker, and the game's keys are let go */
    arc__input_key(ARC_KEY_GRAVE, true); arc__input_char('`'); arc__input_key(ARC_KEY_GRAVE, true); arc__input_key(ARC_KEY_GRAVE, false);
    CHECK(arc_console_is_open() && !v1057_in(NULL)[0]); arc__input_test_step(); CHECK(!arc_key_down(ARC_KEY_W) && !arc_key_down(ARC_KEY_GRAVE));
    arc_v2 m = arc_mouse(); v1057_type("set v1057_ap"); arc__input_mouse_rel(50, 50); arc__input_wheel(2); arc__input_key(ARC_MOUSE_LEFT, true); arc__input_key(ARC_MOUSE_LEFT, false); arc__input_test_step();
    CHECK(!strcmp(v1057_in(NULL), "set v1057_ap") && !arc_text_input()[0] && !arc_key_down(ARC_KEY_SPACE) && !arc_key_down(ARC_MOUSE_LEFT) && arc_mouse_wheel() == 0 && arc_mouse().x == m.x);
    v1057_key(ARC_KEY_TAB); CHECK(!strcmp(v1057_in(NULL), "set v1057_ap") && !strcmp(v1057_last(), "v1057_apple  v1057_apricot"));   /* two fit: shown */
    v1057_type("r"); v1057_key(ARC_KEY_TAB); int cur; CHECK(!strcmp(v1057_in(&cur), "set v1057_apricot ") && cur == 18);
    v1057_type("7x\xC3\xA9"); v1057_key(ARC_KEY_BACKSPACE); v1057_key(ARC_KEY_LEFT); v1057_key(ARC_KEY_DELETE); CHECK(!strcmp(v1057_in(&cur), "set v1057_apricot 7") && cur == 19);
    v1057_key(ARC_KEY_HOME); v1057_type("  "); v1057_key(ARC_KEY_END); v1057_key(ARC_KEY_ENTER);
    CHECK(!v1057_in(NULL)[0] && !strcmp(v1057_last(), "> set v1057_apricot 7"));
    v1057_type("rew"); v1057_key(ARC_KEY_TAB); CHECK(!strcmp(v1057_in(NULL), "rewind "));
    /* Up recalls, Down goes back to what was being typed */
    v1057_key(ARC_KEY_UP); CHECK(!strcmp(v1057_in(NULL), "  set v1057_apricot 7")); v1057_key(ARC_KEY_UP); CHECK(!strcmp(v1057_in(NULL), "  set v1057_apricot 7"));
    v1057_key(ARC_KEY_DOWN); CHECK(!strcmp(v1057_in(NULL), "rewind ")); v1057_key(ARC_KEY_DOWN); CHECK(!strcmp(v1057_in(NULL), "rewind "));
    arc__input_key(ARC_KEY_CTRL, true); v1057_key('U'); arc__input_key(ARC_KEY_CTRL, false); CHECK(!v1057_in(NULL)[0]);
    for (int i = 0; i < 700; i++) v1057_type("y");   /* longer than the line: cut off, not over the end */
    CHECK(strlen(v1057_in(NULL)) == 511); arc__input_key(ARC_KEY_CTRL, true); v1057_key('U'); arc__input_key(ARC_KEY_CTRL, false);
    arc_log("v1057 hello"); CHECK(!strcmp(v1057_last(), "log v1057 hello"));
    v1057_type("half a line");
    /* Esc closes it (the game doesn't see that Esc), and the keys are the game's again */
    v1057_key(ARC_KEY_ESCAPE); arc__input_test_step(); CHECK(!arc_console_is_open() && !arc_key_down(ARC_KEY_ESCAPE));
    v1057_key(ARC_KEY_W); v1057_type("a"); arc__input_test_step(); CHECK(arc_key_down(ARC_KEY_W) && !strcmp(arc_text_input(), "a")); arc__input_test_step();
    v1057_key(ARC_KEY_GRAVE); arc__input_char('`'); v1057_key(ARC_KEY_GRAVE); arc__input_char('`'); arc__input_test_step(); CHECK(!arc_console_is_open() && !arc_text_input()[0]);
    v1057_key(ARC_KEY_GRAVE); CHECK(arc_console_is_open() && !v1057_in(NULL)[0]); v1057_key(ARC_KEY_GRAVE); arc__input_test_step();   /* opens empty */
    arc__con_start(false);
}

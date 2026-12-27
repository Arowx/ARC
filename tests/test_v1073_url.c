/* ARC 0.10.73 self-test: arc_open_url lets only web and mail addresses through, lets go of the mouse, opens nothing headless.
   Included by test_core.c, after test_v1072_lamps.c. */
static void v1073_tick(int f) {
    if (f != 18) return;
    static const char *const bad[] = { "", "https://", "file:///etc/passwd", "javascript:alert(1)", "arowx.com", "C:\\Windows\\notepad.exe", "https://a.b/c d", "https://a.b/\"x", "https://a.b/\n", " https://a.b", "ms-settings:" };
    for (int i = 0; i < (int)(sizeof bad / sizeof *bad); i++) CHECK(!arc_open_url(bad[i]));
    static char l[3000]; memset(l, 'a', sizeof l - 1); memcpy(l, "https://", 8); CHECK(!arc_open_url(NULL) && !arc_open_url(l));
    arc_mouse_capture(true); CHECK(!arc_open_url("nope") && arc_mouse_captured()); CHECK(arc_open_url("HTTPS://arowx.itch.io/a?b=1&c=%20#d") && !arc_mouse_captured());
    CHECK(arc_open_url("http://arowx.com/") && arc_open_url("http://arowx.com/") && arc_open_url("mailto:someone@example.com"));
}

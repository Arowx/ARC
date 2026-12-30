/* ARC 0.10.96 the on-screen gamepad: arc_set_touch_pad. A stick that appears under the left thumb, and round buttons for the ones the game reads (the core notes them,
 * g_pr), on phones without any of the game's doing. What it does arrives as gamepad 0; in a game that knows only the keyboard as W A S D or the arrows, and SPACE. Its fingers are not
 * the mouse's: a tap anywhere else is still a click. Included after arc_ui.c. */
enum { TP_NONE, TP_STICK, TP_LOOK, TP_BUTTON };
#define TP_CROSS (15u << (ARC_PAD_UP - ARC_PAD_A))   /* the four of the cross: the stick stands in for them */
static struct { int mode; bool shown, keys, fed; float vis; struct { bool on; long long id; int what; arc_key key; float x0, y0, x, y; } f[ARC_TOUCH_MAX]; char label[ARC_PAD_GUIDE - ARC_PAD_A + 1][16]; uint32_t hidden; double real_at; } TP;
static bool tp_reads(arc_key k) { return g_pr.btn >> (k - ARC_PAD_A) & 1 && !(TP.hidden >> (k - ARC_PAD_A) & 1); }
static float tp_unit(void) { return (float)arc_mini(arc_width(), arc_height()); }   /* everything in shares of the screen's shorter side */
/* the buttons: a diamond at the lower right, the triggers beside it, the shoulders above, START and BACK in the top corner. `n`-th that is there; false: no more */
static bool tp_button(int n, arc_key *k, float *x, float *y, float *r) {
    static const struct { arc_key k; float x, y, r; } B[] = {   /* from the lower right corner; START, BACK from the upper right */
        { ARC_PAD_A, 0.30f, 0.17f, 0.085f }, { ARC_PAD_B, 0.145f, 0.325f, 0.085f }, { ARC_PAD_X, 0.455f, 0.325f, 0.085f }, { ARC_PAD_Y, 0.30f, 0.48f, 0.085f }, { ARC_PAD_RT, 0.60f, 0.155f, 0.10f }, { ARC_PAD_LT, 0.70f, 0.38f, 0.075f },
        { ARC_PAD_RB, 0.13f, 0.62f, 0.07f }, { ARC_PAD_LB, 0.31f, 0.67f, 0.07f }, { ARC_PAD_RSTICK, 0.50f, 0.62f, 0.06f }, { ARC_PAD_LSTICK, 0.82f, 0.15f, 0.065f }, { ARC_PAD_START, 0.09f, -0.17f, 0.055f }, { ARC_PAD_BACK, 0.22f, -0.17f, 0.055f } };
    float u = tp_unit(), rgt = (float)arc_width() - arc__safe_insets[2], bot = (float)arc_height() - arc__safe_insets[3];
    if (TP.keys) { if (n || !g_pr.space) return false; *k = ARC_KEY_SPACE; *x = rgt - 0.24f * u; *y = bot - 0.24f * u; *r = 0.11f * u; return true; }
    for (int i = 0; i < ARC__COUNTOF(B); i++) if (tp_reads(B[i].k) && !n--) { *k = B[i].k; *x = rgt - B[i].x * u; *y = B[i].y < 0 ? arc__safe_insets[1] - B[i].y * u : bot - B[i].y * u; *r = B[i].r * u; return true; }
    return false;
}
static bool tp_on_ui(float x, float y) {   /* a panel of the game's is there: its buttons get the finger */
    for (int i = 0; i < UI_MAX_PANELS; i++) if (U.panels[i].used && U.prect[i].tick && U.prect[i].tick + 1 >= arc_tick_count() && x >= U.prect[i].x && y >= U.prect[i].y && x < U.prect[i].x + U.prect[i].w && y < U.prect[i].y + U.prect[i].h) return true;
    return false;
}
static bool tp_wanted(void) {
    if (TP.mode == ARC_TOUCH_PAD_OFF || arc__sim_replaying()) return false;
    TP.keys = !g_pr.stick && !g_pr.btn && (g_pr.wasd || g_pr.arrows); if (!TP.keys && !g_pr.stick && !g_pr.btn) return false;
    if (TP.mode == ARC_TOUCH_PAD_ON) return true;
#if defined(__ANDROID__) && !defined(ARC_HEADLESS_ONLY)
    for (int p = 0; p < ARC_MAX_PADS; p++) if (g_pads[p].on && !(p == 0 && TP.fed)) return false;   /* a real one is there */
    return !g_pr.touch;   /* and a game that looks at the fingers itself needs none */
#else
    return false;
#endif
}
static void tp_let_go(void) { memset(TP.f, 0, sizeof TP.f); if (TP.fed) { TP.fed = false; arc__input_pad_slot(0, false); } }
static void tp_key(arc_key k, bool on) { static uint32_t held; int i = k == ARC_KEY_SPACE ? 4 : k == 'W' || k == ARC_KEY_UP ? 0 : k == 'S' || k == ARC_KEY_DOWN ? 1 : k == 'A' || k == ARC_KEY_LEFT ? 2 : 3; if ((held >> i & 1) != (uint32_t)on) { held ^= 1u << i; arc__input_key(k, on); } }
static void tp_feed(void) {   /* what the fingers on it add up to */
    float ax[4] = { 0, 0, 0, 0 }, reach = 0.13f * tp_unit(); uint32_t btn = 0; bool space = false;
    for (int i = 0; i < ARC_TOUCH_MAX; i++) if (TP.f[i].on) {
        if (TP.f[i].what == TP_BUTTON) { if (TP.keys) space = true; else btn |= 1u << (TP.f[i].key - ARC_PAD_A); continue; }
        float dx = (TP.f[i].x - TP.f[i].x0) / reach, dy = (TP.f[i].y - TP.f[i].y0) / reach, l = arc_sqrtf(dx * dx + dy * dy); if (l > 1) { dx /= l; dy /= l; l = 1; }
        float k = l < 0.12f ? 0 : (l - 0.12f) / 0.88f / l; int o = TP.f[i].what == TP_LOOK ? 2 : 0; ax[o] = dx * k; ax[o + 1] = dy * k;
    }
    if (TP.keys) { bool w = g_pr.wasd; tp_key(w ? (arc_key)'W' : ARC_KEY_UP, ax[1] < -0.35f); tp_key(w ? (arc_key)'S' : ARC_KEY_DOWN, ax[1] > 0.35f); tp_key(w ? (arc_key)'A' : ARC_KEY_LEFT, ax[0] < -0.35f); tp_key(w ? (arc_key)'D' : ARC_KEY_RIGHT, ax[0] > 0.35f); tp_key(ARC_KEY_SPACE, space); return; }
    if (g_pr.btn & TP_CROSS) btn |= (ax[1] < -0.5f ? 1u << (ARC_PAD_UP - ARC_PAD_A) : ax[1] > 0.5f ? 1u << (ARC_PAD_DOWN - ARC_PAD_A) : 0) | (ax[0] < -0.5f ? 1u << (ARC_PAD_LEFT - ARC_PAD_A) : ax[0] > 0.5f ? 1u << (ARC_PAD_RIGHT - ARC_PAD_A) : 0);
    if (!TP.fed) { TP.fed = true; arc__input_pad_slot(0, true); }
    for (int a = 0; a < 4; a++) arc__input_pad_axis(0, (arc_axis)a, ax[a]);
    for (int b = ARC_PAD_A; b <= ARC_PAD_GUIDE; b++) arc__input_pad_button(0, (arc_key)b, btn >> (b - ARC_PAD_A) & 1);
    arc__input_pad_axis(0, ARC_AXIS_LT, btn >> (ARC_PAD_LT - ARC_PAD_A) & 1 ? 1.0f : 0.0f); arc__input_pad_axis(0, ARC_AXIS_RT, btn >> (ARC_PAD_RT - ARC_PAD_A) & 1 ? 1.0f : 0.0f);
}
bool arc__touch_pad_finger(long long id, int phase, float x, float y) {   /* from the platform, before anything else sees the finger. true: it is the pad's */
    int at = -1, spare = -1; for (int i = 0; i < ARC_TOUCH_MAX; i++) { if (TP.f[i].on && TP.f[i].id == id) at = i; if (!TP.f[i].on) spare = i; }
    if (phase == 0 && at < 0 && TP.shown && spare >= 0 && !tp_on_ui(x, y)) {
        int what = TP_NONE; arc_key key = ARC_KEY_NONE, k; float bx, by, r, best = 1e9f, u = tp_unit(); bool stick = false, look = false;
        for (int n = 0; tp_button(n, &k, &bx, &by, &r); n++) { float dx = x - bx, dy = y - by, d = dx * dx + dy * dy; if (d < r * r * 1.45f && d < best) { best = d; what = TP_BUTTON; key = k; } }
        for (int i = 0; i < ARC_TOUCH_MAX; i++) if (TP.f[i].on) { stick |= TP.f[i].what == TP_STICK; look |= TP.f[i].what == TP_LOOK; }
        if (!what && y > 0.24f * (float)arc_height()) { if (x < 0.42f * (float)arc_width() && !stick && (TP.keys || g_pr.stick & 1 || g_pr.btn & TP_CROSS)) what = TP_STICK; else if (x > 0.42f * (float)arc_width() && !look && !TP.keys && g_pr.stick & 2) what = TP_LOOK; }
        if (!what) return false;
        at = spare; TP.f[at].on = true; TP.f[at].id = id; TP.f[at].what = what; TP.f[at].key = key; TP.f[at].x0 = x; TP.f[at].y0 = y;
        if (what == TP_STICK) { TP.f[at].x0 = arc_maxf(x, arc__safe_insets[0] + 0.14f * u); TP.f[at].y0 = arc_minf(y, (float)arc_height() - 0.14f * u); }   /* room to pull it every way */
        arc__input_touch_mode(true);
    }
    if (at < 0) return false;
    if (phase != 2) { TP.f[at].x = x; TP.f[at].y = y; }
    if (phase != 2 && TP.f[at].what != TP_BUTTON) { float lim = 0.17f * tp_unit(), dx = x - TP.f[at].x0, dy = y - TP.f[at].y0, l = arc_sqrtf(dx * dx + dy * dy); if (l > lim) { TP.f[at].x0 += dx * (1 - lim / l); TP.f[at].y0 += dy * (1 - lim / l); } }   /* pulled further, it comes along */
    if (phase == 2) TP.f[at].on = false;
    tp_feed(); return true;
}
void arc__touch_pad_yield(void) { if (TP.fed) { TP.shown = false; tp_let_go(); } }   /* 0.11.0 a real gamepad has come: slot 0 is its */
bool arc__touch_pad_feeding(void) { return TP.fed; }
void arc__touch_pad_frame(void) {   /* once a frame, before the ticks */
    bool on = tp_wanted(); if (on != TP.shown) { TP.shown = on; if (!on) tp_let_go(); }
    if (on && !TP.keys && !TP.fed) tp_feed();
}
void arc__touch_pad_clear(void) { bool fed = TP.fed; memset(TP.f, 0, sizeof TP.f); if (TP.shown && (fed || TP.keys)) tp_feed(); }   /* the fingers are gone (another app came to the front) */
static void tp_disc(float x, float y, float r, float in, uint32_t argb) {   /* a ring from `in` to 1 of its size; in 0: a disc */
    enum { N = 40 }; arc_vertex2d v[N * 6]; int n = 0; float c0 = 1, s0 = 0;
    for (int i = 1; i <= N; i++) { float a = (float)i * ARC_TAU / N, c1 = arc_cosf(a), s1 = arc_sinf(a), P[4][2] = { { x + c0 * r, y + s0 * r }, { x + c1 * r, y + s1 * r }, { x + c1 * r * in, y + s1 * r * in }, { x + c0 * r * in, y + s0 * r * in } }; static const int Q[6] = { 0, 1, 2, 0, 2, 3 };
        for (int q = 0; q < 6; q++) v[n++] = (arc_vertex2d){ P[Q[q]][0], P[Q[q]][1], 0, 0, argb };
        c0 = c1; s0 = s1; }
    arc_draw_triangles2d((arc_texture){ 0 }, v, n);
}
void arc__touch_pad_render(void) {
    if (!TP.shown || arc_hud_hidden()) return;
    float u = tp_unit(), x, y, r; arc_key k; arc_blend was = arc_get_blend(); arc_set_blend(ARC_BLEND_ALPHA); bool stick = false;
    for (int i = 0; i < ARC_TOUCH_MAX; i++) if (TP.f[i].on && TP.f[i].what == TP_STICK) {
        float dx = TP.f[i].x - TP.f[i].x0, dy = TP.f[i].y - TP.f[i].y0, l = arc_sqrtf(dx * dx + dy * dy), m = 0.13f * u; if (l > m) { dx *= m / l; dy *= m / l; }
        tp_disc(TP.f[i].x0, TP.f[i].y0, 0.14f * u, 0.93f, 0x90FFFFFF); tp_disc(TP.f[i].x0 + dx, TP.f[i].y0 + dy, 0.062f * u, 0, 0xB0FFFFFF); stick = true;
    }
    if (!stick && (TP.keys || g_pr.stick & 1 || g_pr.btn & TP_CROSS)) { x = arc__safe_insets[0] + 0.22f * u; y = (float)arc_height() - arc__safe_insets[3] - 0.22f * u; tp_disc(x, y, 0.14f * u, 0.94f, 0x48FFFFFF); tp_disc(x, y, 0.062f * u, 0, 0x40FFFFFF); }   /* where a thumb may start */
    static const char *const NAME[] = { "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "BACK", "MENU", "L", "R" };
    for (int n = 0; tp_button(n, &k, &x, &y, &r); n++) {
        bool down = false; for (int i = 0; i < ARC_TOUCH_MAX; i++) down |= TP.f[i].on && TP.f[i].what == TP_BUTTON && TP.f[i].key == k;
        const char *t = k == ARC_KEY_SPACE ? "" : TP.label[k - ARC_PAD_A][0] ? TP.label[k - ARC_PAD_A] : k <= ARC_PAD_RSTICK ? NAME[k - ARC_PAD_A] : "";
        tp_disc(x, y, r, 0, down ? 0x90FFFFFF : 0x38101418); tp_disc(x, y, r, 0.93f, down ? 0xF0FFFFFF : 0x90FFFFFF);
        float px = arc_minf(r * 0.7f, r * 1.5f / (float)arc_maxi((int)strlen(t), 1)), s = px / 8; if (*t) arc_draw_text_ex(x, y - px * 0.5f, s, 0xFFFFFF, ARC_TEXT_CENTER | ARC_TEXT_SHADOW, t);
    }
    arc_set_blend(was);
}
void arc_set_touch_pad(int mode) { TP.mode = arc_clampi(mode, 0, ARC_TOUCH_PAD_ON); if (TP.mode == ARC_TOUCH_PAD_OFF && TP.shown) { TP.shown = false; tp_let_go(); } }
bool arc_touch_pad_shown(void) { return TP.shown; }
void arc_touch_pad_label(arc_key b, const char *text) {
    if (b < ARC_PAD_A || b > ARC_PAD_GUIDE) return;
    uint32_t bit = 1u << (b - ARC_PAD_A); if (!text) TP.hidden |= bit; else { TP.hidden &= ~bit; snprintf(TP.label[b - ARC_PAD_A], sizeof TP.label[0], "%s", text); }
}

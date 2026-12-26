/* ARC 0.10.57 the in-game console: the key left of 1 opens it (--console, arc_app.console), a typed line runs as the same
 * commands scripts and agents use, and what ARC prints is shown above it. While it is open the game holds still (an online
 * match, a rollback match and an immediate-mode game go on) and sees no keys, mouse look or wheel. Included after
 * arc_core.c, whose input state, variables and command queue it uses. */
#include "arc_internal.h"

#define CON_LINES 400
#define CON_LEN   400
#define CON_HIST  32
static struct {
    bool on, open, drop_char, ctrl, grave;
    char (*line)[CON_LEN]; int n;                        /* a ring: n lines ever */
    char part[1024]; int plen;                           /* printed so far without a newline */
    char in[512]; int cur;                               /* what is being typed, and the cursor (bytes) */
    char hist[CON_HIST][512]; int nhist, at; char kept[512];
    int scroll; bool hinted;
} CON;
static ARC__TLS bool g_con_thread;                       /* only the main thread's lines are shown */

static void con_line(const char *s, size_t n) {
    if (n > CON_LEN - 1) n = CON_LEN - 1;
    char *d = CON.line[CON.n++ % CON_LINES];
    memcpy(d, s, n); d[n] = 0;
    if (CON.scroll > 0) CON.scroll++;                    /* looking back: stay there */
}
static void con_text(const char *s) {
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s != '\n') { if (CON.plen < (int)sizeof CON.part - 1) CON.part[CON.plen++] = *s; continue; }
        CON.part[CON.plen] = 0;
        const char *p = CON.part; if (!strncmp(p, "ARC ", 4)) p += 4;
        con_line(p, strlen(p)); CON.plen = 0;
    }
}
int arc__printf(const char *fmt, ...) {                  /* every printf in ARC comes here (arc_internal.h) */
    va_list ap; va_start(ap, fmt); int r = vprintf(fmt, ap); va_end(ap);
    if (CON.line && g_con_thread) {
        char b[2048]; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
        if (n >= (int)sizeof b) memcpy(b + sizeof b - 5, "...\n", 5);
        con_text(b);
    }
    return r;
}

bool arc_console_is_open(void) { return CON.open; }
bool arc__con_enabled(void) { return CON.on; }
void arc__con_start(bool on) {
    g_con_thread = true; CON.on = on;
    if (on && !CON.line) CON.line = arc__xalloc(sizeof *CON.line * CON_LINES);
}
void arc_console_open(bool open) {
    if (open == CON.open) return;
    if (open) {
        arc__con_start(true);
        if (!CON.hinted) { CON.hinted = true; const char *h = "Type a command and press Enter. help lists them (help WORD: only those), Tab completes, Up recalls, PageUp looks back, Esc closes."; con_line(h, strlen(h)); }
        CON.scroll = 0; CON.ctrl = false; CON.at = CON.nhist; CON.in[0] = 0; CON.cur = 0;
    }
    arc__input_clear(); g_text[0] = 0;                   /* nothing stays held down in the game */
    CON.open = open;
}

static void con_set(const char *s) { snprintf(CON.in, sizeof CON.in, "%s", s); CON.cur = (int)strlen(CON.in); }
static int con_prev(int i) { if (i > 0) i--; while (i > 0 && ((uint8_t)CON.in[i] & 0xC0) == 0x80) i--; return i; }
static int con_next(int i) { if (CON.in[i]) i++; while (((uint8_t)CON.in[i] & 0xC0) == 0x80) i++; return i; }
static void con_cut(int a, int b) { memmove(CON.in + a, CON.in + b, strlen(CON.in + b) + 1); CON.cur = a; }
static void con_insert(const char *s, size_t n) {
    size_t len = strlen(CON.in); if (len + n >= sizeof CON.in) return;
    memmove(CON.in + CON.cur + n, CON.in + CON.cur, len - (size_t)CON.cur + 1); memcpy(CON.in + CON.cur, s, n); CON.cur += (int)n;
}
static void con_enter(void) {
    const char *s = CON.in; while (*s == ' ') s++;
    if (!*s) return;
    char b[520]; snprintf(b, sizeof b, "> %s", s); CON.scroll = 0; con_line(b, strlen(b));
    if (!CON.nhist || strcmp(CON.hist[(CON.nhist - 1) % CON_HIST], CON.in)) memcpy(CON.hist[CON.nhist++ % CON_HIST], CON.in, sizeof CON.in);
    CON.at = CON.nhist;
    arc__agent_push(s);
    CON.in[0] = 0; CON.cur = 0;
}
static void con_recall(int d) {
    int to = CON.at + d, least = CON.nhist > CON_HIST ? CON.nhist - CON_HIST : 0;
    if (to < least || to > CON.nhist) return;
    if (CON.at == CON.nhist) memcpy(CON.kept, CON.in, sizeof CON.kept);
    CON.at = to; con_set(to == CON.nhist ? CON.kept : CON.hist[to % CON_HIST]);
}
/* Tab: a command's name first (ARC's, then the game's arc_app.command_list), a variable's after set / get */
static const char *con_word(int i, bool vars, char *buf, size_t cap) {
    static const char *const ks[] = { "cells", "compare", "console", "dump", "echo", "editor", "fps", "frame", "fullscreen", "get", "gif", "help", "hud", "inspector", "lod", "mouse",
        "net", "pad", "quit", "reload", "reset", "rewind", "seek", "set", "shader", "sheet", "shot", "shots", "state_check", "state_load", "state_save", "stats", "step", "tap", "timeline", "ui", "vars", "wait" };
    if (vars) return i < g_var_count ? g_vars[i].name : NULL;
    if (i < ARC__COUNTOF(ks)) return ks[i];
    const char *p = G.app.command_list; if (!p) return NULL;
    for (i -= ARC__COUNTOF(ks); i > 0; i--) { p = strchr(p, '|'); if (!p) return NULL; p++; }
    while (*p == ' ') p++;
    size_t n = strcspn(p, " |"); if (n >= cap) n = cap - 1;
    memcpy(buf, p, n); buf[n] = 0; return buf;
}
static void con_complete(void) {
    int a = CON.cur; while (a > 0 && CON.in[a - 1] != ' ' && CON.in[a - 1] != ';') a--;
    int c = a; while (c > 0 && CON.in[c - 1] != ';') c--;         /* this command's start */
    while (CON.in[c] == ' ' && c < a) c++;
    bool vars = a - c == 4 && (!strncmp(CON.in + c, "set ", 4) || !strncmp(CON.in + c, "get ", 4));
    if (a != c && !vars) return;
    size_t n = (size_t)(CON.cur - a); char buf[64], best[64] = "", all[CON_LEN] = ""; int found = 0; const char *w;
    for (int i = 0; (w = con_word(i, vars, buf, sizeof buf)); i++) {
        if (strncmp(w, CON.in + a, n) || !*w) continue;
        if (!found++) snprintf(best, sizeof best, "%s", w);
        else { size_t k = 0; while (best[k] && best[k] == w[k]) k++; best[k] = 0; }
        size_t al = strlen(all); snprintf(all + al, sizeof all - al, "%s%s", al ? "  " : "", w);
    }
    if (!found) return;
    size_t bl = strlen(best);
    if (bl > n) con_insert(best + n, bl - n);
    if (found == 1) con_insert(" ", 1); else if (bl <= n) con_line(all, strlen(all));
}

/* from arc__input_key: true = the console's, not the game's. Alt and the F keys go on working (full screen, F3, F9) */
bool arc__con_key(arc_key k, bool down) {
    if (!CON.on) return false;
    if (k == ARC_KEY_GRAVE) {
        if (down && !CON.grave) { arc_console_open(!CON.open); CON.drop_char = true; }
        CON.grave = down; return true;
    }
    if (down) CON.drop_char = false;
    if (!CON.open || k == ARC_KEY_ALT || (k >= ARC_KEY_F1 && k <= ARC_KEY_F12)) return false;
    if (k == ARC_KEY_CTRL) CON.ctrl = down;
    if (!down) return true;
    switch (k) {
    case ARC_KEY_ESCAPE: arc_console_open(false); break;
    case ARC_KEY_ENTER: case ARC_KEY_KP_ENTER: con_enter(); break;
    case ARC_KEY_BACKSPACE: con_cut(con_prev(CON.cur), CON.cur); break;
    case ARC_KEY_DELETE: { int at = CON.cur; con_cut(at, con_next(at)); break; }
    case ARC_KEY_LEFT: CON.cur = con_prev(CON.cur); break;
    case ARC_KEY_RIGHT: CON.cur = con_next(CON.cur); break;
    case ARC_KEY_HOME: CON.cur = 0; break;
    case ARC_KEY_END: CON.cur = (int)strlen(CON.in); break;
    case ARC_KEY_UP: con_recall(-1); break;
    case ARC_KEY_DOWN: con_recall(1); break;
    case ARC_KEY_TAB: con_complete(); break;
    case ARC_KEY_PAGEUP: CON.scroll += 10; break;
    case ARC_KEY_PAGEDOWN: CON.scroll = arc_maxi(0, CON.scroll - 10); break;
    case 'U': if (CON.ctrl) { CON.in[0] = 0; CON.cur = 0; } break;
    default: break;
    }
    return true;
}
bool arc__con_char(uint32_t cp) {
    if (!CON.on) return false;
    if (CON.drop_char) { CON.drop_char = false; return true; }     /* the key that opened or closed it types a character too */
    if (!CON.open) return false;
    if (cp < 32 || cp == 127 || cp >= 0x110000) return true;
    char u[8] = ""; text_append(u, sizeof u, cp); con_insert(u, strlen(u));
    return true;
}
bool arc__con_wheel(float steps) { if (CON.open) CON.scroll = arc_maxi(0, CON.scroll + (int)(steps * 3)); return CON.open; }
/* the game holds still: not online, not headless, and not when its ticks are what draws the picture */
bool arc__con_hold(void) { return CON.open && !G.app.immediate && !G.headless && !g_stdin_mode && arc__rb_mode() == 0 && !arc__net_in_session(); }

void arc__con_render(void) {
    if (!CON.open) return;
    float W = (float)arc_width(), H = (float)arc_height(), k = arc_maxf(arc_dpi_scale(), H / 900.0f), ts = 1.5f * k, lh = 12 * ts, pad = 10 * k;
    float cw = arc_text_width(ts, "MMMMMMMMMM") / 10; int cols = arc_clampi((int)((W - 2 * pad) / cw), 8, CON_LEN), rows = arc_maxi(2, (int)((H * 0.5f - 2 * pad) / lh) - 1);
    float h = lh * (float)(rows + 1) + 2 * pad;
    arc_blend was = arc_get_blend(); arc_set_blend(ARC_BLEND_ALPHA);
    arc_draw_rect(0, 0, W, h, arc_rgba(0x080C14, 0.93f)); arc_draw_rect(0, h, W, 2 * k, 0x60B0FF);
    int total = CON.n < CON_LINES ? CON.n : CON_LINES, have = 0;
#define CON_ROWS(s) arc_maxi(1, ((int)strlen(s) + cols - 1) / cols)
    for (int i = 0; i < total && have < rows + CON.scroll; i++) have += CON_ROWS(CON.line[(CON.n - 1 - i) % CON_LINES]);
    CON.scroll = arc_clampi(CON.scroll, 0, arc_maxi(0, have - rows));
    int y = rows + CON.scroll;                           /* the row under the newest line */
    for (int i = 0; i < total && y > 0; i++) {
        const char *s = CON.line[(CON.n - 1 - i) % CON_LINES]; int nr = CON_ROWS(s), len = (int)strlen(s);
        uint32_t c = s[0] == '>' ? 0xFFFFFF : !strncmp(s, "error", 5) ? 0xFF7060 : !strncmp(s, "ok", 2) ? 0x90E0A0 : !strncmp(s, "event", 5) || !strncmp(s, "log", 3) ? 0x8090A0 : 0xC8D4E0;
        y -= nr;
        for (int r = 0; r < nr; r++) if (y + r >= 0 && y + r < rows) {
            int a = r * cols, b = arc_mini(len, a + cols);
            while (a < len && a > 0 && ((uint8_t)s[a] & 0xC0) == 0x80) a++;       /* a character on the edge goes with the row it starts in */
            while (b < len && ((uint8_t)s[b] & 0xC0) == 0x80) b++;
            if (b > a) arc_draw_text(pad, pad + (float)(y + r) * lh, ts, c, arc_fmt("%.*s", b - a, s + a));
        }
    }
    float ly = pad + (float)rows * lh, room = W - 2 * pad - 3 * cw;
    int from = 0; while (from < CON.cur && arc_text_width(ts, arc_fmt("%.*s", CON.cur - from, CON.in + from)) > room) from = con_next(from);
    arc_draw_text(pad, ly, ts, 0x60B0FF, ">"); arc_draw_text(pad + 2 * cw, ly, ts, 0xFFFFFF, CON.in + from);
    if (((int)(arc__plat_time() * 2.5) & 1) == 0 || G.headless) arc_draw_rect(pad + 2 * cw + arc_text_width(ts, arc_fmt("%.*s", CON.cur - from, CON.in + from)), ly - k, 2 * k, lh, 0x60B0FF);
    const char *st = CON.scroll > 0 ? arc_fmt("%d rows back", CON.scroll) : arc__con_hold() ? "game on hold" : "";
    if (*st) arc_draw_text(W - pad - arc_text_width(ts, st), h + 6 * k, ts, 0x60B0FF, st);
    arc_set_blend(was);
#undef CON_ROWS
}
void arc__con_test(const char **in, int *cur, const char **last) {   /* self-tests */
    *in = CON.in; *cur = CON.cur; *last = CON.n ? CON.line[(CON.n - 1) % CON_LINES] : "";
}

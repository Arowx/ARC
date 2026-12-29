/* ARC 0.10.90 the scene editor's window dressing: a bar of tools along the top, what can be added on the left (pictures of it, with a search), everything in the
 * scene and the selected thing's values on the right, and along the bottom the keys that do something now. Included by arc_sceneedit.c, between the changes and
 * the handles. It uses the UI kit's recorder and pointer rules (so agents see and click it like any panel) but its own look, font and widgets, whatever the game's are. */
#include "arc_edfont.h"

#define SE_BG     0xFF1E2126u
#define SE_HEAD   0xFF262A31u
#define SE_WELL   0xFF14161Au
#define SE_BTN    0xFF30353Eu
#define SE_HOVER  0xFF3D444Fu
#define SE_ACCENT 0xFF3D7EFFu
#define SE_TEXT   0xFFE4E7ECu
#define SE_DIM    0xFF98A1AEu
#define SE_LINE   0xFF0E1013u
#define SE_THUMB  128
static const uint32_t SE_AXES[3] = { 0xFFE0524Fu, 0xFF6DB33Fu, 0xFF3F86E8u };
/* icons: strokes on a 16 x 16 grid, a = 0 .. q = 16, two letters a point */
enum { SI_MOVE, SI_TURN, SI_SIZE, SI_SNAP, SI_UNDO, SI_REDO, SI_SAVE, SI_PLAY, SI_FIND, SI_EYE, SI_EYEOFF, SI_MODEL, SI_TREE, SI_SHAPE, SI_LIGHT, SI_ANIMAL, SI_FLAG, SI_CLOCK, SI_LINK, SI_BIN, SI_COPY, SI_DROP, SI_RIGHT, SI_DOWN, SI_PANELS, SI_X, SI_SPOT, SI_TILT, SI_BRUSH };
static const char *const se_icons[] = {
    "ibip bipi gdibkd gnipkn dgbidk ngpink", "ogokmnioenckcgedic gaicge", "ciiiiococi hjoc jcocoh", "cccienipmnoiockckiilgigccc cfgf kfof", "gdchgl chkhnjnmlo", "kdohkl ohghdjdmfo",
    "cccooooflccc fofjljlo fcffkfkc", "ecenoiec", "hdkelhkkhlekdheehd kkoo", "biefiemfpimlimelbi igkiikgiig", "biefiemfpimlimelbi cooc", "iboeolipclceib ceihoe ihip",
    "ipik ibmeniildieeib", "chjhjococh mbpemhjemb", "ibmdngkkkmgmgkdgedib gpkp", "iimmkogoemii dgei gdhf kdjf ngmi", "epecnfej", "icmeoimmioemcieeic ifiilk", "gfdfbidlgl kfnfpinlkl fili",
    "dene gegckcke eefolome", "cckckkckcc mgogoogogm", "ibik egikmg cooo", "gekigm", "egikmg", "cccooooccc fcfo", "eemm meem", "gbkbkegegb gecoooke", "bopg ikfd dhfdif", "ncjhkingnc gjjmgocogj" };
static struct {
    arc_font font; float k;                  /* k: pixels a unit */
    struct { char key[216]; arc_texture t; bool done; } th[384]; int nth, want;   /* pictures of what can be added */
    int recent[9], nrecent; char find[48], look[48]; float list_scroll; int follow, seen_main, click_id, live_lit; float click_t;
    uint32_t typing, next; char next_val[256]; uint32_t num; float num_from, num_x; bool num_moved; bool fresh, seen_typing, shut[6], sizes_apart; int tab_from, tab_at, tab_go;   /* tab: number fields in the order they are drawn */
    char choice[96], color[96]; int lit; float h, s, v, drawn_h; arc_texture sv, hue; char hint[256]; float rx, lx, top, bottom;   /* the view between the panels */
    int hidden[SE_SEL], nhidden, steps; bool dirty; bool tile_drag; ui_skin skin[ARC_UI_SKIN_COUNT]; arc_ui_theme th0; bool set, rich; arc_font gfont; float gscale, uscale;
} SI;

/* ---- drawing ---- */
static float se_ds(void) { return SI.k > 0 ? SI.k : arc_dpi_scale(); }
static float se_fw(const char *s, float px) { return arc_font_width(SI.font, px * SI.k / ARC__EDFONT_SIZE, 0, s); }
static void se_txt(float x, float y, float h, float px, uint32_t c, const char *s, float maxw, int align) {   /* in a row h high; cut short with ... ; align 0 left, 1 middle, 2 right */
    char b[200]; float w = se_fw(s, px); snprintf(b, sizeof b, "%s", s);
    if (w > maxw) { size_t n = strlen(b); float dots = se_fw("...", px); while (n > 0 && w + dots > maxw) { do n--; while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80); b[n] = 0; w = se_fw(b, px); } while (n > 0 && b[n - 1] == ' ') b[--n] = 0; if (n + 4 < sizeof b) memcpy(b + n, "...", 4); w += dots; if (w > maxw + 1) return; }
    if (align) x += (maxw - w) * (align == 1 ? 0.5f : 1.0f);
    rec(UC_TEXT, floorf(x), floorf(y + (h - px * SI.k) * 0.5f), px * SI.k / ARC__EDFONT_SIZE, 0, c, b);
}
static void se_seg(float x0, float y0, float x1, float y1, float w, uint32_t c) { rec(UC_LINE, x0, y0, x1, y1, c, NULL); if (U.ncmd > 0 && U.cmds[U.ncmd - 1].kind == UC_LINE) U.cmds[U.ncmd - 1].text = (int)(w * 16); }
static void se_icon(int icon, float cx, float cy, float size, uint32_t c) {
    float u = size * SI.k / 16, x0 = cx - 8 * u, y0 = cy - 8 * u;
    if (US.on && (cy + size * SI.k < US.vis_top || cy - size * SI.k > US.vis_bot)) return;
    for (const char *p = se_icons[icon]; *p; p++) { if (*p == ' ') continue; for (; p[2] && p[2] != ' '; p += 2) se_seg(x0 + (float)(p[0] - 'a') * u, y0 + (float)(p[1] - 'a') * u, x0 + (float)(p[2] - 'a') * u, y0 + (float)(p[3] - 'a') * u, arc_maxf(1.4f, 1.35f * SI.k), c); p++; }
}
static void se_icon_now(int icon, float cx, float cy, float size, float w, uint32_t c) {   /* while drawing, over the view */
    float u = size * SI.k / 16, x0 = cx - 8 * u, y0 = cy - 8 * u;
    for (const char *p = se_icons[icon]; *p; p++) { if (*p == ' ') continue; for (; p[2] && p[2] != ' '; p += 2) arc_draw_line2d(x0 + (float)(p[0] - 'a') * u, y0 + (float)(p[1] - 'a') * u, x0 + (float)(p[2] - 'a') * u, y0 + (float)(p[3] - 'a') * u, w * SI.k, c); p++; }
}
static float se_text_now(float x, float y, float px, uint32_t c, const char *s) { float z = px * SI.k / ARC__EDFONT_SIZE; arc_font_draw_ex(SI.font, x, y, z, 0, c, s); return arc_font_width(SI.font, z, 0, s); }
static void se_image(arc_texture t, float x, float y, float w, float h) { rec(UC_IMAGE, x, y, w, h, 0xFFFFFFFFu, NULL); if (U.ncmd > 0 && U.cmds[U.ncmd - 1].kind == UC_IMAGE) U.cmds[U.ncmd - 1].text = (int)t.id; }
static void se_edge(float x, float y, float w, float h, uint32_t c) { rec(UC_LINES, x, y, w, h, c, NULL); }

/* ---- panels: fixed to the window's edges; `scroll` ones are clipped and move ---- */
static void se_panel(const char *id, float x, float y, float w, uint32_t bg) {
    arc_ui_begin("", x, y, w / SI.k); U.panel_id = hash_str(2166136261u, id); ui_panel_rec *pr = panel_rec(U.panel_id); U.pslot = pr ? (int)(pr - U.panels) : -1; if (pr) pr->dx = pr->dy = 0;
    if (U.pslot >= 0) snprintf(U.prect[U.pslot].title, sizeof U.prect[U.pslot].title, "%s", id);
    U.px = x; U.py = y; U.pw = w; U.cy = U.col_y0 = y + pad(); if (U.bg_cmd >= 0) { U.cmds[U.bg_cmd].x = x; U.cmds[U.bg_cmd].y = y; U.cmds[U.bg_cmd].color = bg; }
}
static void se_area(float x, float y, float w, float h, uint32_t bg) { rect(x, y, w, h, bg); if (mouse_in(x, y, w, h)) U.mouse_over_ui = true; }
static void se_scrolled(const char *id, float x, float y, float w, float h, float *scroll) { se_panel(id, x, y, w, SE_BG); ui_scroll_from(h / SI.k, scroll); }
static void se_row(float h, float *x, float *y, float *w) { next_rect(h * SI.k, x, y, w); }
static void se_tell(const wstate *s, const char *hint) { if (s->hover && hint) snprintf(SI.hint, sizeof SI.hint, "%s", hint); }
static wstate se_hit(const char *label, const char *kind, float x, float y, float w, float h, float value, const char *txt) { wstate s = interact(label, x, y, w, h, false); record_info(label, U.disabled ? "button(disabled)" : kind, x, y, w, h, value, false, txt); return s; }
static uint32_t se_fill(const wstate *s, bool on) { return on ? SE_ACCENT : U.active == s->id ? SE_LINE : s->hover ? SE_HOVER : SE_BTN; }
static bool se_iconb(const char *label, int icon, float x, float y, float w, float h, bool on, bool can, const char *text, const char *hint) {   /* a button with an icon, and a word if there is room for one */
    U.disabled = !can; wstate s = se_hit(label, "button", x, y, w, h, on ? 1.0f : 0.0f, NULL); uint32_t c = !can ? 0xFF565D68u : on ? 0xFFFFFFFFu : SE_TEXT;
    if (can && (on || s.hover)) rect(x, y, w, h, se_fill(&s, on));
    float k = SI.k, tw = text ? se_fw(text, 13) : 0, cx = x + (text ? (w - tw - 22 * k) * 0.5f + 8 * k : w * 0.5f); se_icon(icon, cx, y + h * 0.5f, 15, c); if (text) se_txt(cx + 14 * k, y, h, 13, c, text, w, 0);
    if (mouse_in(x, y, w, h)) snprintf(SI.hint, sizeof SI.hint, "%s", hint);
    U.disabled = U.dim = false; return can && s.released_on;
}
static bool se_head(int n, const char *name, const char *note) {   /* a section's heading; a click folds it. false: folded */
    float x, y, w, k = SI.k; char lab[64]; se_row(24, &x, &y, &w); snprintf(lab, sizeof lab, "%s##head", name); wstate s = se_hit(lab, "section", x, y, w, 24 * k, SI.shut[n] ? 0.0f : 1.0f, NULL); if (s.released_on) SI.shut[n] = !SI.shut[n];
    rect(x, y, w, 24 * k, s.hover ? SE_HOVER : SE_HEAD); se_icon(SI.shut[n] ? SI_RIGHT : SI_DOWN, x + 10 * k, y + 12 * k, 11, SE_DIM); se_txt(x + 20 * k, y, 24 * k, 13, SE_TEXT, name, w * 0.6f, 0); if (note) se_txt(x + w * 0.4f, y, 24 * k, 12, SE_DIM, note, w * 0.6f - 8 * k, 2);
    return !SI.shut[n];
}

/* ---- typing ---- */
typedef struct { const char *p; int deep; bool bad; } se_sum;   /* "2*3 + 1.5" */
static float se_sum_add(se_sum *e);
static float se_sum_one(se_sum *e) {
    while (*e->p == ' ') e->p++;
    if (*e->p == '-') { e->p++; return ++e->deep > 40 ? (e->bad = true, 0.0f) : -se_sum_one(e); }
    if (*e->p == '(') { e->p++; if (++e->deep > 40) { e->bad = true; return 0; } float v = se_sum_add(e); if (*e->p == ')') e->p++; else e->bad = true; return v; }
    char *q = NULL; float v = (*e->p >= '0' && *e->p <= '9') || *e->p == '.' || *e->p == '+' ? strtof(e->p, &q) : 0; if (!q || q == e->p) { e->bad = true; return 0; } e->p = q; return v;
}
static float se_sum_mul(se_sum *e) { float v = se_sum_one(e); for (;;) { while (*e->p == ' ') e->p++; if (*e->p == '*') { e->p++; v *= se_sum_one(e); } else if (*e->p == '/') { e->p++; float d = se_sum_one(e); if (d == 0) e->bad = true; else v /= d; } else return v; } }
static float se_sum_add(se_sum *e) { float v = se_sum_mul(e); for (;;) { while (*e->p == ' ') e->p++; if (*e->p == '+') { e->p++; v += se_sum_mul(e); } else if (*e->p == '-') { e->p++; v -= se_sum_mul(e); } else return v; } }
static bool se_eval(const char *s, float *out) { se_sum e = { s, 0, false }; float v = se_sum_add(&e); if (e.bad || *e.p || !(v > -1e7f && v < 1e7f)) return false; *out = v; return true; }
/* the box being typed in: draws it and takes the keys. 0 still typing, 1 done (SE.edit), -1 dropped */
static int se_typing(uint32_t id, float x, float y, float w, float h, float px, bool live) {
    if (!(SE.edit_on && SI.typing == id)) return -1;
    SI.seen_typing = true; size_t n = strlen(SE.edit); const char *in = arc_text_input(); bool ctrl = arc_key_down(ARC_KEY_CTRL);
    if (*in && !ctrl) { if (SI.fresh) { SE.edit[0] = 0; n = 0; } SI.fresh = false; for (; *in; in++) if ((unsigned char)*in >= 32 && (unsigned char)*in < 127 && n + 1 < sizeof SE.edit) { SE.edit[n++] = *in; SE.edit[n] = 0; } }
    if (arc_key_pressed(ARC_KEY_BACKSPACE)) { if (SI.fresh || ctrl) SE.edit[0] = 0; else if (n) SE.edit[n - 1] = 0; SI.fresh = false; }
    if (ctrl && arc_key_pressed(ARC_KEY_A)) SI.fresh = true;
    if (arc_key_pressed(ARC_KEY_LEFT) || arc_key_pressed(ARC_KEY_RIGHT) || arc_key_pressed(ARC_KEY_END)) SI.fresh = false;
    rect(x, y, w, h, SE_WELL); se_edge(x, y, w, h, SE_ACCENT); float tw = se_fw(SE.edit, px), room = w - 12 * SI.k, tx = x + 6 * SI.k; const char *show = SE.edit; while (*show && se_fw(show, px) > room) show++;
    tw = se_fw(show, px); if (SI.fresh && *show) rect(tx - 1, y + 3 * SI.k, tw + 2, h - 6 * SI.k, 0xFF2A56A8u);
    se_txt(tx, y, h, px, 0xFFFFFFFFu, show, room + 4 * SI.k, 0); if (!SI.fresh && (arc_tick_count() / 30) % 2 == 0) rect(tx + tw + 1, y + 4 * SI.k, arc_maxf(1, SI.k), h - 8 * SI.k, 0xFFFFFFFFu);
    if (arc_key_pressed(ARC_KEY_ESCAPE)) { SI.typing = 0; SE.edit_on = false; return -1; }
    bool tab = arc_key_pressed(ARC_KEY_TAB); if (tab) SI.tab_go = arc_key_down(ARC_KEY_SHIFT) ? SI.tab_from - 1 : SI.tab_from + 1;
    if (tab || arc_key_pressed(ARC_KEY_ENTER) || arc_key_pressed(ARC_KEY_KP_ENTER) || (arc_key_pressed(ARC_MOUSE_LEFT) && !mouse_in(x, y, w, h))) { SI.typing = 0; SE.edit_on = false; return 1; }
    return live ? 1 : 0;
}
static void se_type(uint32_t id, const char *val) { SI.next = id; snprintf(SI.next_val, sizeof SI.next_val, "%s", val); }   /* (when the panels are done: what was typed before is kept first) */
static bool se_textbox(const char *label, float x, float y, float w, float h, char *val, size_t cap, const char *empty) {   /* true: a new text in val */
    wstate s = se_hit(label, "text", x, y, w, h, 0, val); int r = se_typing(s.id, x, y, w, h, 13, false);
    if (r == 1 && strcmp(SE.edit, val)) { snprintf(val, cap, "%.*s", (int)cap - 1, SE.edit); return true; }
    if (r < 0) { if (s.pressed) se_type(s.id, val); rect(x, y, w, h, s.hover ? SE_HOVER : SE_WELL); se_txt(x + 6 * SI.k, y, h, 13, *val ? SE_TEXT : SE_DIM, *val ? val : empty, w - 12 * SI.k, 0); }
    return false;
}
static void se_search(const char *label, float x, float y, float w, char *find, size_t cap, const char *empty) {   /* filters while you type */
    float k = SI.k, h = 24 * k; wstate s = se_hit(label, "text", x, y, w, h, 0, find); bool on = SE.edit_on && SI.typing == s.id;
    if (on) { int r = se_typing(s.id, x, y, w, h, 13, true); if (r == 1) snprintf(find, cap, "%.*s", (int)cap - 1, SE.edit); else find[0] = 0; return; }
    rect(x, y, w, h, s.hover ? SE_HOVER : SE_WELL); se_icon(SI_FIND, x + 13 * k, y + h * 0.5f, 13, SE_DIM); se_txt(x + 25 * k, y, h, 13, *find ? SE_TEXT : SE_DIM, *find ? find : empty, w - 50 * k, 0);
    if (*find) se_icon(SI_X, x + w - 12 * k, y + h * 0.5f, 13, SE_DIM);
    if (s.pressed) { if (*find && arc_mouse().x > x + w - 24 * k) find[0] = 0; else se_type(s.id, find); }
}
static bool se_has(const char *s, const char *part) { size_t n = strlen(part); for (; *s; s++) { size_t i = 0; while (i < n && s[i] && (s[i] | 32) == (part[i] | 32)) i++; if (i == n) return true; } return n == 0; }
static void se_num_text(char *b, size_t n, float v) { snprintf(b, n, "%.3f", (double)v); char *e = b + strlen(b); while (e > b + 1 && e[-1] == '0') *--e = 0; if (e[-1] == '.') e[-1] = 0; if (!strcmp(b, "-0")) snprintf(b, n, "0"); }
/* a number: drag it sideways (SHIFT fine, CTRL in steps), or click and type, sums too. 1: set to *out; 2: dragged there. strip: a colour at its left, 0 = none; hi > lo: a bar shows where it is */
static int se_number(const char *label, float x, float y, float w, float v, float speed, float step, float lo, float hi, uint32_t strip, bool mixed, float *out) {
    float k = SI.k, h = 24 * k; char b[48]; se_num_text(b, sizeof b, v); wstate s = se_hit(label, "number", x, y, w, h, v, b); int at = SI.tab_at++, got = 0; bool span = hi > lo;
    if (SE.edit_on && SI.typing == s.id) { SI.tab_from = at; int r = se_typing(s.id, x, y, w, h, 13, false); float n; if (r == 1 && strcmp(SE.edit, b) && se_eval(SE.edit, &n)) { *out = span ? arc_clampf(n, lo, hi) : n; got = 1; } if (r >= 0) return got; }
    if (SI.tab_go == at && !SE.edit_on) { SI.tab_go = -1; se_type(s.id, b); return 0; }
    if (s.pressed) { SI.num = s.id; SI.num_from = v; SI.num_x = arc_mouse().x; SI.num_moved = false; }
    if (SI.num == s.id) {
        float dx = arc_mouse().x - SI.num_x;
        if (arc_key_down(ARC_MOUSE_LEFT)) {
            if (fabsf(dx) > 3) SI.num_moved = true;
            if (SI.num_moved && dx != 0) { float n = SI.num_from + dx / k * (span ? (hi - lo) / (w / k) : speed) * (arc_key_down(ARC_KEY_SHIFT) ? 0.1f : 1); if (arc_key_down(ARC_KEY_CTRL) || span) n = floorf(n / step + 0.5f) * step; if (span) n = arc_clampf(n, lo, hi); n = sc_round(n, 1000); SI.num_from += dx / k * (span ? (hi - lo) / (w / k) : speed) * (arc_key_down(ARC_KEY_SHIFT) ? 0.1f : 1); SI.num_x = arc_mouse().x; if (n != v) { *out = n; got = 2; } }
        } else { SI.num = 0; if (!SI.num_moved && s.hover) se_type(s.id, b); }
    }
    bool hot = s.hover || SI.num == s.id; rect(x, y, w, h, hot ? SE_HOVER : SE_WELL); if (span) rect(x, y, w * arc_clampf((v - lo) / (hi - lo), 0, 1), h, hot ? 0xFF3A62A8u : 0xFF2C4A80u);
    if (strip) rect(x, y, 3 * k, h, strip);
    se_txt(x + 7 * k, y, h, 13, mixed ? SE_DIM : SE_TEXT, mixed ? "mixed" : b, w - 13 * k, span ? 0 : 1); se_tell(&s, "Drag sideways to change it (SHIFT: fine, CTRL: in steps). Click to type: sums like 2*3+0.5 work, TAB goes to the next"); return got;
}

/* ---- colours ---- */
static bool se_is_color(const arc_editor_field *f) { size_t n = strlen(f->name); return f->type == ARC_FIELD_COLOR || (f->type == ARC_FIELD_TEXT && (!strcmp(f->name, "color") || !strcmp(f->name, "colour") || (n > 6 && !strcmp(f->name + n - 6, "_color")))); }
static uint32_t se_hsv(float h, float s, float v) { float c[3]; for (int i = 0; i < 3; i++) { float t = fabsf(fmodf(h * 6 + (i == 0 ? 0.0f : i == 1 ? 4.0f : 2.0f), 6) - 3) - 1; c[i] = v * (1 - s * (1 - arc_clampf(t, 0, 1))); } return (uint32_t)(c[0] * 255 + 0.5f) << 16 | (uint32_t)(c[1] * 255 + 0.5f) << 8 | (uint32_t)(c[2] * 255 + 0.5f); }
static void se_to_hsv(uint32_t rgb) {
    float r = (float)(rgb >> 16 & 255) / 255, g = (float)(rgb >> 8 & 255) / 255, b = (float)(rgb & 255) / 255, mx = arc_maxf(r, arc_maxf(g, b)), mn = arc_minf(r, arc_minf(g, b)), d = mx - mn;
    if (se_hsv(SI.h, SI.s, SI.v) == rgb) return;   /* (what was picked: a grey keeps its hue) */
    SI.v = mx; SI.s = mx > 0 ? d / mx : 0; if (d > 0) { float h = mx == r ? (g - b) / d : mx == g ? 2 + (b - r) / d : 4 + (r - g) / d; SI.h = h < 0 ? h / 6 + 1 : h / 6; }
}
static bool se_color(const char *name, const char *id, char *val, size_t cap, float x, float y, float w, uint32_t def) {   /* a swatch with its number; a click opens the picker below it */
    float k = SI.k, h = 24 * k; char lab[96]; uint32_t c = sc_rgb(val, def); bool open = !strcmp(SI.color, id), got = false; snprintf(lab, sizeof lab, "%s##%s", name, id);
    wstate s = se_hit(lab, "color", x, y, 40 * k, h, 0, val); rect(x, y, 40 * k, h, c | 0xFF000000u); if (s.hover || open) se_edge(x, y, 40 * k, h, open ? SE_ACCENT : 0xFFFFFFFFu); se_tell(&s, "Click to choose a colour");
    if (s.released_on) { snprintf(SI.color, sizeof SI.color, "%s", open ? "" : id); open = !open; }
    snprintf(lab, sizeof lab, "%s hex##%s", name, id); char b[16]; snprintf(b, sizeof b, "%06x", (unsigned)c); if (se_textbox(lab, x + 44 * k, y, w - 44 * k, h, b, sizeof b, "") && sc_rgb(b, 0xFFFFFFFFu) != 0xFFFFFFFFu) { snprintf(val, cap, "%06x", (unsigned)sc_rgb(b, c)); got = true; c = sc_rgb(b, c); }
    if (!open) return got;
    se_to_hsv(c); float rx, ry, rw; se_row(112, &rx, &ry, &rw); float sq = 112 * k, bw = rw - 24 * k; bool live = false;
    if (!SI.hue.id) { uint8_t px[4 * 64 * 4]; for (int i = 0; i < 64; i++) for (int q = 0; q < 4; q++) { uint32_t u = se_hsv((float)i / 63, 1, 1); uint8_t *p = px + (i * 4 + q) * 4; p[0] = (uint8_t)(u >> 16); p[1] = (uint8_t)(u >> 8); p[2] = (uint8_t)u; p[3] = 255; } SI.hue = arc_texture_create(4, 64, px, true); SI.drawn_h = -1; }
    if (SI.drawn_h != SI.h) { static uint8_t px[32 * 32 * 4]; for (int q = 0; q < 32; q++) for (int i = 0; i < 32; i++) { uint32_t u = se_hsv(SI.h, (float)i / 31, 1 - (float)q / 31); uint8_t *p = px + (q * 32 + i) * 4; p[0] = (uint8_t)(u >> 16); p[1] = (uint8_t)(u >> 8); p[2] = (uint8_t)u; p[3] = 255; } if (SI.sv.id) arc_texture_update(SI.sv, px); else SI.sv = arc_texture_create(32, 32, px, true); SI.drawn_h = SI.h; }
    se_image(SI.sv, rx, ry, bw, sq); se_image(SI.hue, rx + rw - 18 * k, ry, 18 * k, sq); arc_v2 m = arc_mouse(); bool down = arc_key_down(ARC_MOUSE_LEFT);
    snprintf(lab, sizeof lab, "%s shade##%s", name, id); s = se_hit(lab, "picker", rx, ry, bw, sq, 0, NULL); if (U.active == s.id && down) { SI.s = arc_clampf((m.x - rx) / bw, 0, 1); SI.v = 1 - arc_clampf((m.y - ry) / sq, 0, 1); live = true; }
    snprintf(lab, sizeof lab, "%s hue##%s", name, id); s = se_hit(lab, "picker", rx + rw - 18 * k, ry, 18 * k, sq, 0, NULL); if (U.active == s.id && down) { SI.h = arc_clampf((m.y - ry) / sq, 0, 0.999f); live = true; }
    float cx = rx + SI.s * bw, cy = ry + (1 - SI.v) * sq; se_edge(cx - 5 * k, cy - 5 * k, 10 * k, 10 * k, 0xFF000000u); se_edge(cx - 4 * k, cy - 4 * k, 8 * k, 8 * k, 0xFFFFFFFFu); rect(rx + rw - 20 * k, ry + SI.h * sq - k, 22 * k, 2 * k, 0xFFFFFFFFu);
    static const uint32_t PRE[10] = { 0xFFFFFF, 0xB8BCC4, 0x5A5F68, 0x8A6A48, 0xC8A878, 0xE0524F, 0xF09A3C, 0xF2D45C, 0x5FAE4B, 0x4C86E0 }; se_row(18, &rx, &ry, &rw);
    for (int i = 0; i < 10; i++) { float pw = rw / 10; snprintf(lab, sizeof lab, "%06x##%s", (unsigned)PRE[i], id); s = se_hit(lab, "swatch", rx + (float)i * pw, ry, pw - 3 * k, 18 * k, 0, NULL); rect(rx + (float)i * pw, ry, pw - 3 * k, 18 * k, PRE[i] | 0xFF000000u); if (s.hover) se_edge(rx + (float)i * pw, ry, pw - 3 * k, 18 * k, 0xFFFFFFFFu); if (s.released_on) { se_to_hsv(PRE[i]); live = true; } }
    if (live) { uint32_t n = se_hsv(SI.h, SI.s, SI.v); if (n != c) { snprintf(val, cap, "%06x", (unsigned)n); got = true; } }
    return got;
}

/* ---- one described field ---- */
static bool se_field(const arc_editor_field *f, const char *id, char *val, size_t cap) {   /* true when changed (the new text in val) */
    float x, y, w, k = SI.k, h = 24 * k; se_row(24, &x, &y, &w); char lab[96]; snprintf(lab, sizeof lab, "%s##%s", f->name, id); float lw = 84 * k; se_txt(x, y, h, 13, SE_DIM, f->name, lw - 6 * k, 0); x += lw; w -= lw;
    if (se_is_color(f)) return se_color(f->name, id, val, cap, x, y, w, sc_rgb(f->def, 0xFFFFFF));
    if (f->type == ARC_FIELD_BOOL) {
        bool v = !strcmp(val, "1") || !strcmp(val, "true"); wstate s = se_hit(lab, "toggle", x, y, 40 * k, h, v ? 1.0f : 0.0f, NULL); rect(x, y + 4 * k, 34 * k, 16 * k, v ? SE_ACCENT : s.hover ? SE_HOVER : SE_WELL); rect(x + (v ? 20 : 2) * k, y + 6 * k, 12 * k, 12 * k, v ? 0xFFFFFFFFu : SE_DIM);
        if (!s.released_on) return false;
        snprintf(val, cap, "%s", v ? "0" : "1"); return true;
    }
    if (f->type == ARC_FIELD_CHOICE) {
        bool open = !strcmp(SI.choice, id), got = false; wstate s = se_hit(lab, "choice", x, y, w, h, open ? 1.0f : 0.0f, val); rect(x, y, w, h, open ? SE_BTN : s.hover ? SE_HOVER : SE_WELL); se_txt(x + 7 * k, y, h, 13, SE_TEXT, val, w - 26 * k, 0); se_icon(SI_DOWN, x + w - 11 * k, y + h * 0.5f, 11, SE_DIM);
        if (s.released_on) { snprintf(SI.choice, sizeof SI.choice, "%s", open ? "" : id); return false; }
        if (!open) return false;
        int n = ed_choice_count(f->choices), cols = 2;
        for (int i = 0; i < n; i += cols) { float rx, ry, rw; se_row(22, &rx, &ry, &rw); for (int c = 0; c < cols && i + c < n; c++) { char o[48], ol[96]; ed_choice(f->choices, i + c, o, sizeof o); float ow = rw / (float)cols - 2 * k, ox = rx + (float)c * (ow + 4 * k); snprintf(ol, sizeof ol, "%s##o_%s", o, id); s = se_hit(ol, "option", ox, ry, ow, 22 * k, 0, NULL); bool on = !strcmp(o, val); rect(ox, ry, ow, 22 * k, on ? SE_ACCENT : s.hover ? SE_HOVER : SE_BTN); se_txt(ox + 7 * k, ry, 22 * k, 13, SE_TEXT, o, ow - 12 * k, 0); if (s.released_on) { snprintf(val, cap, "%s", o); SI.choice[0] = 0; got = true; } } }
        return got;
    }
    if (f->type == ARC_FIELD_NUM || f->type == ARC_FIELD_INT || f->type == ARC_FIELD_FACING) {
        float st = f->step > 0 ? f->step : f->type == ARC_FIELD_NUM ? 0.01f : 1, n = 0; if (!se_number(lab, x, y, w, sc_num(val, f->min), arc_maxf(st, 0.01f), st, f->min, f->max, 0, false, &n)) return false;
        if (f->type != ARC_FIELD_NUM) n = floorf(n + 0.5f);
        char b[32]; se_num_text(b, sizeof b, n); if (!strcmp(b, val)) return false; snprintf(val, cap, "%s", b); return true;
    }
    return se_textbox(lab, x, y, w, h, val, cap, "none");
}
static const arc_editor_field se_f_model[] = { { .name = "solid", .type = ARC_FIELD_CHOICE, .choices = "auto|no|box|mesh" }, { .name = "file", .type = ARC_FIELD_TEXT } };
static const arc_editor_field se_f_plant[] = { { .name = "type", .type = ARC_FIELD_CHOICE, .choices = "grass|flowers|reeds|fern|bush|broadleaf|birch|conifer|palm|deadwood" }, { .name = "seed", .type = ARC_FIELD_INT, .min = 1, .max = 12 } };
static const arc_editor_field se_f_light[] = { { .name = "color", .type = ARC_FIELD_COLOR, .def = "ffe0b0" }, { .name = "power", .type = ARC_FIELD_NUM, .min = 0, .max = 10, .step = 0.1f, .def = "1.5" }, { .name = "range", .type = ARC_FIELD_NUM, .min = 1, .max = 60, .step = 0.5f, .def = "8" },
    { .name = "angle", .type = ARC_FIELD_NUM, .min = 0, .max = 170, .step = 5, .def = "0" }, { .name = "shadow", .type = ARC_FIELD_BOOL } };
static const arc_editor_field se_f_shape[] = { { .name = "type", .type = ARC_FIELD_CHOICE, .choices = "box|ball|cylinder|cone" }, { .name = "solid", .type = ARC_FIELD_CHOICE, .choices = "auto|no|box|mesh" } };
static const arc_editor_field se_f_animals[] = { { .name = "type", .type = ARC_FIELD_CHOICE, .choices = "deer|sheep|cow|horse|wolf|rabbit|gull|crow|duck|fish" }, { .name = "count", .type = ARC_FIELD_INT, .min = 1, .max = 60, .def = "1" }, { .name = "range", .type = ARC_FIELD_NUM, .min = 1, .max = 200, .step = 1, .def = "15" } };
static const arc_editor_field *se_fields(const char *kind, int *n) {
    static const struct { const arc_editor_field *f; int n; } B[SC_OWN] = { { se_f_model, 2 }, { se_f_plant, 2 }, { se_f_light, 5 }, { se_f_shape, 2 }, { se_f_animals, 3 } };
    int t = sc_name_in(kind, sc_kind_names, SC_OWN, SC_OWN); if (t < SC_OWN) { *n = B[t].n; return B[t].f; }
    const arc_scene_kind *k = se_kind(kind); *n = k ? k->field_count : 0; return k ? k->fields : NULL;
}
static void se_apply(const char *key, const char *val, bool all) {   /* to everything selected of the same kind (all: every one) */
    int m = se_main(); if (m < 0) return;
    char kind[24]; snprintf(kind, sizeof kind, "%s", SCN()->a[m].it.kind); se_mark(se_hash(key) | 1);
    for (int k = 0; k < SE.nsel; k++) { int i = sc_of_id(SCN(), SE.sel[k]); if (i == m || ((all || !strcmp(SCN()->a[i].it.kind, kind)) && strcmp(key, "name"))) se_set_key(i, key, val); }
    se_changed();
}
static void se_shift(const char *key, float by, float times) {   /* a dragged number: every selected thing by as much */
    if (!SE.nsel) return;
    se_mark(se_hash(key) | 1);
    for (int k = 0; k < SE.nsel; k++) {
        int i = sc_of_id(SCN(), SE.sel[k]); arc_scene_item it = SCN()->a[i].it; arc_v3 *p = !strncmp(key, "size", 4) ? &it.size : !strcmp(key, "pitch") || !strcmp(key, "yaw") || !strcmp(key, "roll") ? &it.turn : &it.pos;
        int c = !strcmp(key, "x") || !strcmp(key, "pitch") || !strcmp(key, "size_x") ? 0 : !strcmp(key, "y") || !strcmp(key, "yaw") || !strcmp(key, "size_y") ? 1 : 2; float *v = c == 0 ? &p->x : c == 1 ? &p->y : &p->z;
        if (!strcmp(key, "size")) it.size = arc_v3_scale(it.size, times); else if (p == &it.size) *v *= times; else *v += by;
        arc_scene_set_item(SCN(), i, &it);
    }
    se_changed();
}

/* ---- what things are called and look like in lists ---- */
static int se_icon_of(int type, bool spot) { return type == SC_MODEL ? SI_MODEL : type == SC_PLANT ? SI_TREE : type == SC_LIGHT ? (spot ? SI_SPOT : SI_LIGHT) : type == SC_SHAPE ? SI_SHAPE : type == SC_ANIMALS ? SI_ANIMAL : SI_FLAG; }
static void se_name_of(int i, char *b, size_t n, bool detail) {   /* its name, or what it is */
    sc_item *t = sc_ready(SCN(), i); char w[64] = "";
    if (t->type == SC_MODEL) { const char *f = sc_field(t, "file", "model"), *s = strrchr(f, '/'); snprintf(w, sizeof w, "%.60s", s ? s + 1 : f); char *dot = strrchr(w, '.'); if (dot) *dot = 0; }
    else snprintf(w, sizeof w, "%.60s", t->type == SC_PLANT ? sc_plant_names[t->sub] : t->type == SC_SHAPE ? sc_shape_names[t->sub] : t->type == SC_ANIMALS ? sc_animal_names[t->sub] : t->type == SC_LIGHT ? (t->angle > 0 ? "spot" : "lamp") : t->it.kind);
    snprintf(b, n, "%s", detail ? (*t->it.name ? w : "") : *t->it.name ? t->it.name : w);
}
static bool se_hidden(int id) { for (int i = 0; i < SI.nhidden; i++) if (SI.hidden[i] == id) return true; return false; }
bool arc__scene_edit_hides(const arc_scene *s, int id) { return SI.nhidden && arc_scene_editing() && s == SCN() && se_hidden(id); }
static void se_hide(int id) { for (int i = 0; i < SI.nhidden; i++) if (SI.hidden[i] == id) { SI.hidden[i] = SI.hidden[--SI.nhidden]; return; } if (SI.nhidden < SE_SEL) SI.hidden[SI.nhidden++] = id; }

/* ---- pictures of what can be added: made one a frame, when first seen ---- */
static int se_thumb(const se_entry *e) {
    char key[216]; snprintf(key, sizeof key, "%d:%s", e->group, *e->file ? e->file : e->label); for (int i = 0; i < SI.nth; i++) if (!strcmp(SI.th[i].key, key)) return i;
    if (SI.nth >= 384) return -1;
    memset(&SI.th[SI.nth], 0, sizeof SI.th[0]); snprintf(SI.th[SI.nth].key, sizeof SI.th[0].key, "%s", key); return SI.nth++;
}
static arc_mesh se_entry_mesh(const se_entry *e, arc_m4 *at) {   /* what it looks like, and where it stands when put at *at */
    sc_item g; memset(&g, 0, sizeof g); char key[300]; arc_mesh ms = { 0 };
    if (e->group == SE_G_MODELS) { ms = sc_mesh_of(SCN(), e->file, SC_MODEL, 0, &g); arc_v3 lo, hi; if (ms.id) { arc_mesh_bounds(ms, &lo, &hi); if (lo.y < -0.25f * (hi.y - lo.y)) at->m[13] -= lo.y; } }
    else if (e->group == SE_G_PLANTS) { snprintf(key, sizeof key, "plant:%d:1", e->sub); ms = sc_mesh_of(SCN(), key, SC_PLANT, e->sub, &g); }
    else if (e->group == SE_G_SHAPES) { snprintf(key, sizeof key, "shape:%d", e->sub); ms = sc_mesh_of(SCN(), key, SC_SHAPE, e->sub, &g); *at = arc_m4_mul(*at, arc_m4_translate(arc_v3_make(0, 0.5f, 0))); }
    else if (e->group == SE_G_OWN && SE.kinds[e->sub].model) ms = sc_mesh_of(SCN(), SE.kinds[e->sub].model, SC_MODEL, 0, &g);
    return ms;
}
static bool se_pictured(const se_entry *e) { return e->group == SE_G_MODELS || e->group == SE_G_PLANTS || e->group == SE_G_SHAPES || e->group == SE_G_ANIMALS || (e->group == SE_G_OWN && SE.kinds[e->sub].model); }
static void se_make_thumb(void) {   /* at the start of a frame, before the game draws */
    int w = SI.want; SI.want = 0; if (w <= 0 || w > SE.npal) return;
    const se_entry *e = &SE.pal[w - 1]; int n = se_thumb(e); if (n < 0 || SI.th[n].done) return;
    SI.th[n].done = true; arc_m4 at = arc_m4_identity(); arc_v3 lo = { -0.5f, 0, -0.5f }, hi = { 0.5f, 1, 0.5f }; arc_mesh ms = { 0 };
    if (e->group == SE_G_ANIMALS) { static const float LEN[ARC_ANIMAL_COUNT] = { 1.9f, 1.3f, 2.4f, 2.4f, 1.5f, 0.45f, 0.5f, 0.45f, 0.5f, 0.4f }; float l = LEN[e->sub], wide = e->sub >= ARC_ANIMAL_GULL && e->sub <= ARC_ANIMAL_DUCK ? 0.95f : 0.25f; lo = arc_v3_make(-wide * l, 0, -0.55f * l); hi = arc_v3_make(wide * l, 0.8f * l, 0.55f * l); }
    else { ms = se_entry_mesh(e, &at); if (!ms.id) return; arc_mesh_bounds(ms, &lo, &hi); lo = arc_m4_mul_point(at, lo); hi = arc_m4_mul_point(at, hi); }
    arc_texture t = arc_target_create(SE_THUMB, SE_THUMB, true); if (!t.id) return;
    float ld[4], lc[4], am[4]; memcpy(ld, R.light_dir, 16); memcpy(lc, R.light_col, 16); memcpy(am, R.ambient, 16); arc__review_state(true);
    arc_target_begin(t, true, 0xFF2B3038u); arc_set_light(arc_v3_make(0.5f, 0.9f, 0.6f), 0xFFF6E8, 0x70788A);
    arc_camera c = { { 0.75f, 0.5f, 1.0f }, { 0, 0, 0 }, { 0, 1, 0 }, 0.6f, 0, 0.05f, 500 }; c = arc_camera_fit(c, lo, hi, 1, 0.06f); arc_set_camera(&c);
    if (e->group == SE_G_ANIMALS) arc_draw_animal((arc_animal_kind)e->sub, 1, at, arc_animal_pose(0, 0, 0)); else arc_draw_mesh(ms, at, e->group == SE_G_SHAPES ? 0xB4BAC6 : 0xFFFFFF);
    arc_target_end(); arc__review_state(false); memcpy(R.light_dir, ld, 16); memcpy(R.light_col, lc, 16); memcpy(R.ambient, am, 16); SI.th[n].t = t;
}

/* ---- left: what can be added ---- */
static void se_choose(int i, bool drag) {
    SE.placing = !drag && SE.placing == i + 1 ? 0 : i + 1; SE.nsel = 0; if (!SE.placing) return;
    int n = 0, keep[9]; keep[n++] = i; for (int q = 0; q < SI.nrecent && n < 9; q++) if (SI.recent[q] != i) keep[n++] = SI.recent[q];
    memcpy(SI.recent, keep, sizeof(int) * (size_t)n); SI.nrecent = n;
}
static void se_tile(int i, float x, float y, float w) {
    const se_entry *e = &SE.pal[i]; float k = SI.k, h = w + 16 * k; char lab[80]; snprintf(lab, sizeof lab, "%s##p%d", e->label, i); bool on = SE.placing == i + 1; wstate s = se_hit(lab, "button", x, y, w, h, on ? 1.0f : 0.0f, *e->file ? e->file : NULL);
    bool seen = !US.on || (y + w > US.vis_top && y < US.vis_bot); rect(x, y, w, h, on ? SE_ACCENT : s.hover ? SE_HOVER : SE_HEAD); int n = se_pictured(e) ? se_thumb(e) : -1;
    if (n >= 0 && SI.th[n].t.id) se_image(SI.th[n].t, x + 2 * k, y + 2 * k, w - 4 * k, w - 4 * k);
    else { static const int IC[SE_GROUPS] = { SC_MODEL, SC_PLANT, SC_SHAPE, SC_LIGHT, SC_ANIMALS, SC_OWN }; se_icon(se_icon_of(IC[e->group], e->sub == 1), x + w * 0.5f, y + w * 0.5f, 30, e->group == SE_G_OWN && SE.kinds[e->sub].rgb ? SE.kinds[e->sub].rgb | 0xFF000000u : SE_DIM); }
    if (n >= 0 && !SI.th[n].done && seen && !SI.want) SI.want = i + 1;
    se_txt(x + 3 * k, y + w - 2 * k, 16 * k, 11, on ? 0xFFFFFFFFu : SE_TEXT, e->label, w - 6 * k, 1); if (s.hover) { snprintf(SI.hint, sizeof SI.hint, "%s: click, then click the ground; or drag it there", *e->file ? e->file : e->label); }
    if (s.pressed && !SI.tile_drag) SI.tile_drag = true;
    if (s.released_on) se_choose(i, false);
    else if (SI.tile_drag && U.active == s.id && !mouse_in(0, SI.top, SI.lx, SI.bottom - SI.top)) { se_choose(i, true); SE.drag = SE_TILE; SI.tile_drag = false; U.active = 0; }   /* pulled out of the panel: it hangs on the pointer */
}
static void se_left(float H) {
    float k = SI.k, x = 8 * k, y = SI.top, w = SI.lx - 16 * k; se_area(0, y, SI.lx, H, SE_BG); rect(SI.lx - k, y, k, H, SE_LINE);
    U.panel_id = hash_str(2166136261u, "add"); se_search("Find", x, y + 8 * k, w, SI.find, sizeof SI.find, "Find something to add"); y += 38 * k; bool any[SE_GROUPS] = { false }; int tabs = 0, found = 0;
    for (int i = 0; i < SE.npal; i++) any[SE.pal[i].group] = true;
    for (int g = 0; g < SE_GROUPS; g++) tabs += any[g];
    static const int IC[SE_GROUPS] = { SI_MODEL, SI_TREE, SI_SHAPE, SI_LIGHT, SI_ANIMAL, SI_FLAG }; float tw = w / (float)(tabs + 1), tx = x;
    if (se_iconb("Recent", SI_CLOCK, tx, y, tw, 28 * k, SE.group == SE_GROUPS && !*SI.find, true, NULL, "Used last")) { SE.group = SE_GROUPS; SI.find[0] = 0; SE.scroll = 0; } tx += tw;
    for (int g = 0; g < SE_GROUPS; g++) if (any[g]) { if (se_iconb(se_groups[g], IC[g], tx, y, tw, 28 * k, SE.group == g && !*SI.find, true, NULL, se_groups[g])) { SE.group = g; SI.find[0] = 0; SE.scroll = 0; } tx += tw; }
    y += 34 * k; se_txt(x, y, 20 * k, 13, SE_DIM, *SI.find ? "Found" : SE.group == SE_GROUPS ? "Used last" : se_groups[SE.group], w, 0);
    if (SE.group == SE_G_PLANTS && !*SI.find) { float bw = 112 * k, bx = x + w - bw; wstate s = se_hit("each different", "toggle", bx, y, bw, 20 * k, SE.vary ? 1.0f : 0.0f, NULL); if (s.released_on) SE.vary = !SE.vary; rect(bx + bw - 26 * k, y + 3 * k, 26 * k, 14 * k, SE.vary ? SE_ACCENT : SE_WELL); rect(bx + bw - (SE.vary ? 12 : 24) * k, y + 5 * k, 10 * k, 10 * k, SE.vary ? 0xFFFFFFFFu : SE_DIM); se_txt(bx, y, 20 * k, 12, SE_DIM, "vary them", bw - 32 * k, 2); se_tell(&s, "Each plant put down gets its own size, turn and shape"); }
    y += 22 * k;
    if (SE.placing || SE.group == SE_G_PLANTS) {   /* the brush */
        float n = 0; se_txt(x, y, 24 * k, 13, SE_DIM, "brush", 44 * k, 0); if (se_number("Brush size", x + 44 * k, y, 62 * k, SE.brush, 0.1f, 0.5f, 0, 20, 0, false, &n)) SE.brush = n < 0.25f ? 0 : n;
        se_txt(x + 112 * k, y, 24 * k, 13, SE_DIM, "many", 40 * k, 0); if (se_number("Brush many", x + 150 * k, y, w - 150 * k, SE.many, 1, 1, 1, 100, 0, false, &n)) SE.many = arc_maxf(1, n);
        if (mouse_in(x, y, 106 * k, 24 * k)) snprintf(SI.hint, sizeof SI.hint, "A brush paints many at once: how far it reaches, in metres. 0: one at a time"); else if (mouse_in(x + 112 * k, y, w - 112 * k, 24 * k)) snprintf(SI.hint, sizeof SI.hint, "How many the brush puts on 10 x 10 metres");
        y += 30 * k;
    }
    float ph = SI.bottom - y; se_scrolled("add things", 0, y, SI.lx - k, ph, &SE.scroll); float cell = (w - 12 * k) / 3, rx, ry, rw; int col = 0, list[SE_PALETTE], nl = 0;
    if (*SI.find) { for (int i = 0; i < SE.npal; i++) if (se_has(SE.pal[i].label, SI.find) || se_has(SE.pal[i].file, SI.find)) list[nl++] = i; } else if (SE.group == SE_GROUPS) { for (int i = 0; i < SI.nrecent; i++) list[nl++] = SI.recent[i]; } else for (int i = 0; i < SE.npal; i++) if (SE.pal[i].group == SE.group) list[nl++] = i;
    for (int i = 0; i < nl; i += 3) { se_row((cell + 18 * k) / k, &rx, &ry, &rw); if (ry > US.vis_bot || ry + cell + 18 * k < US.vis_top) continue; for (col = 0; col < 3 && i + col < nl; col++) { se_tile(list[i + col], x + (float)col * (cell + 6 * k), ry, cell); found++; } }
    if (!nl) { se_row(40, &rx, &ry, &rw); se_txt(x, ry, 20 * k, 12, SE_DIM, *SI.find ? "Nothing by that name" : SE.group == SE_GROUPS ? "Nothing used yet" : "No models in the assets folder", w, 0); }
    arc_ui_end(); if (!arc_key_down(ARC_MOUSE_LEFT)) SI.tile_drag = false;
    (void)found;
}

/* ---- right: everything in the scene ---- */
static void se_list(float x, float y, float w, float h) {
    float k = SI.k, rh = 22 * k; char b[96], d[64]; int n = arc_scene_count(SCN()), shown[4096], ns = 0; snprintf(b, sizeof b, "%d", n); rect(x, y, w, 26 * k, SE_HEAD); se_txt(x + 10 * k, y, 26 * k, 13, SE_TEXT, "In the scene", w * 0.5f, 0); se_txt(x + w * 0.5f, y, 26 * k, 12, SE_DIM, b, w * 0.5f - 10 * k, 2);
    U.panel_id = hash_str(2166136261u, "list"); se_search("Find in scene", x + 8 * k, y + 32 * k, w - 16 * k, SI.look, sizeof SI.look, "Find in the scene"); y += 62 * k; h -= 62 * k;
    for (int i = 0; i < n && ns < 4096; i++) { se_name_of(i, b, sizeof b, false); se_name_of(i, d, sizeof d, true); if (!*SI.look || se_has(b, SI.look) || se_has(d, SI.look) || se_has(SCN()->a[i].it.kind, SI.look)) shown[ns++] = i; }
    int nl = 0, lv[16]; for (int i = 0; i < SE.nlive; i++) if (!*SI.look || se_has(SE.lives[i].name, SI.look)) lv[nl++] = i;   /* the game's own first */
    int m = se_main(), mid = m >= 0 ? SCN()->a[m].it.id : 0; if (mid != SI.seen_main) { SI.seen_main = mid; SI.choice[0] = SI.color[0] = 0; if (SI.follow != mid) for (int q = 0; q < ns; q++) if (shown[q] == m) { float ry = (float)(q + nl) * rh; if (ry < SI.list_scroll || ry + rh > SI.list_scroll + h - 10 * k) SI.list_scroll = arc_maxf(0, ry - h * 0.4f); } SI.follow = 0; }   /* picked in the view: the list goes to it */
    if (SI.click_t > 0) SI.click_t -= arc_dt();
    se_scrolled("scene list", x, y, w, h, &SI.list_scroll); float sp = th()->spacing * SI.k, rx, ry, rw; next_rect(arc_maxf(1, (float)(ns + nl) * rh - sp), &rx, &ry, &rw);
    for (int q = 0; q < nl; q++, ry += rh) {
        int i = lv[q]; bool on = i == se_live(); char lab[96]; snprintf(lab, sizeof lab, "%.60s##l%d", SE.lives[i].name, i); wstate s = interact(lab, x, ry, w, rh, false); record_info(lab, "row", x, ry, w, rh, on ? 1.0f : 0.0f, false, "in the game");
        if (on) rect(x, ry, w, rh, 0xFF2F5FBFu); else if (s.hover || i == SI.live_lit - 1) rect(x, ry, w, rh, SE_BTN);
        se_icon(SI_PLAY, x + 16 * k, ry + rh * 0.5f, 12, on ? 0xFFFFFFFFu : 0xFF7FE08Au); se_txt(x + 28 * k, ry, rh, 13, SE_TEXT, SE.lives[i].name, w * 0.6f, 0); se_txt(x + 36 * k + se_fw(SE.lives[i].name, 13), ry, rh, 12, SE_DIM, "in the game", w * 0.5f, 0);
        if (s.hover) { SE.live_hover = i + 1; snprintf(SI.hint, sizeof SI.hint, "It belongs to the running game: move it, it is not saved with the scene. Twice goes there"); }
        if (s.released_on) { bool twice = SI.click_id == -1 - i && SI.click_t > 0; SI.click_id = -1 - i; SI.click_t = 0.4f; SE.placing = SE.nsel = 0; SE.live = i + 1; if (twice) se_focus(); }
    }
    int from = arc_maxi(0, (int)((US.vis_top - ry) / rh)), to = arc_mini(ns, (int)((US.vis_bot - ry) / rh) + 1);
    for (int q = from; q < to; q++) {
        int i = shown[q]; if (i >= arc_scene_count(SCN())) break; const sc_item *t = sc_ready(SCN(), i); int id = t->it.id; float yy = ry + (float)q * rh; bool on = se_is_sel(id), off = se_hidden(id); se_name_of(i, b, sizeof b, false); se_name_of(i, d, sizeof d, true);
        char lab[128]; snprintf(lab, sizeof lab, "%s##e%d", off ? "show" : "hide", id); wstate e = interact(lab, x + w - 28 * k, yy, 24 * k, rh, false); snprintf(lab, sizeof lab, "%s##r%d", b, id); wstate s = interact(lab, x, yy, w - 28 * k, rh, false); record_info(lab, "row", x, yy, w - 28 * k, rh, on ? 1.0f : 0.0f, false, d);
        if (on) rect(x, yy, w, rh, i == m ? 0xFF2F5FBFu : 0xFF29487Fu); else if (s.hover || e.hover || id == SI.lit) rect(x, yy, w, rh, SE_BTN);
        if (s.hover) SE.hover = id;
        uint32_t c = off ? 0xFF656C77u : SE_TEXT; se_icon(se_icon_of(t->type, t->type == SC_LIGHT && t->angle > 0), x + 16 * k, yy + rh * 0.5f, 13, off ? c : on ? 0xFFFFFFFFu : SE_DIM); float nw = arc_minf(se_fw(b, 13), w - 70 * k); se_txt(x + 28 * k, yy, rh, 13, c, b, w - 62 * k, 0); if (*d && w - 80 * k - nw > 20 * k) se_txt(x + 36 * k + nw, yy, rh, 12, SE_DIM, d, w - 74 * k - nw, 0);
        if (off || s.hover || e.hover) se_icon(off ? SI_EYEOFF : SI_EYE, x + w - 16 * k, yy + rh * 0.5f, 13, e.hover ? 0xFFFFFFFFu : SE_DIM);
        if (e.hover) snprintf(SI.hint, sizeof SI.hint, "%s", off ? "Show it again" : "Hide it while you edit (the game still has it)"); else if (s.hover) snprintf(SI.hint, sizeof SI.hint, "Click selects, SHIFT a row of them, CTRL one more; twice goes there");
        if (e.released_on) se_hide(id);
        else if (s.released_on) {
            SE.placing = 0; bool twice = SI.click_id == id && SI.click_t > 0; SI.click_id = id; SI.click_t = 0.4f;
            if (arc_key_down(ARC_KEY_SHIFT) && m >= 0) { int a = -1, z = q; for (int j = 0; j < ns; j++) if (shown[j] == m) a = j; if (a >= 0) { int st = a < z ? 1 : -1; for (int j = a; j != z + st; j += st) { int o = SCN()->a[shown[j]].it.id; if (!se_is_sel(o)) se_select(o, true); } } }
            else se_select(id, arc_key_down(ARC_KEY_CTRL));
            SI.follow = id; if (twice) { if (!se_is_sel(id)) se_select(id, false); se_focus(); }
        }
    }
    arc_ui_end();
}

/* ---- right, below: the selected thing ---- */
static bool se_differs(int k) {   /* the selected things do not agree on this value */
    float first = 0; for (int q = 0; q < SE.nsel; q++) { const arc_scene_item *t = &SCN()->a[sc_of_id(SCN(), SE.sel[q])].it; const arc_v3 *p = k < 3 ? &t->pos : k < 6 ? &t->turn : &t->size; float v = k % 3 == 0 ? p->x : k % 3 == 1 ? p->y : p->z; if (!q) first = v; else if (v != first) return true; } return false;
}
static void se_three(const char *title, int from, float speed, float step, const float v[9]) {
    static const char *const K[9] = { "x", "y", "z", "pitch", "yaw", "roll", "size_x", "size_y", "size_z" }; float x, y, w, k = SI.k, lw = 62 * k; se_row(24, &x, &y, &w); se_txt(x, y, 24 * k, 13, SE_DIM, title, lw, 0); bool link = from == 6; float cw = (w - lw - (link ? 26 : 0) * k - 6 * k) / 3;
    for (int c = 0; c < 3; c++) {
        int i = from + c; float n = 0; char b[32]; int got = se_number(K[i], x + lw + (float)c * (cw + 3 * k), y, cw, v[i], from == 6 ? arc_maxf(0.005f, fabsf(v[i]) * 0.008f) : speed, step, 0, 0, SE_AXES[c], SE.nsel > 1 && se_differs(i), &n); if (!got) continue;
        if (link) { n = arc_maxf(0.001f, n); if (!SI.sizes_apart) { se_shift("size", 0, n / v[i]); continue; } if (got == 2) { se_shift(K[i], 0, n / v[i]); continue; } } else if (got == 2) { se_shift(K[i], n - v[i], 1); continue; }
        se_num_text(b, sizeof b, n); se_apply(K[i], b, true);
    }
    if (link && se_iconb("Link sizes", SI_LINK, x + w - 22 * k, y, 22 * k, 24 * k, !SI.sizes_apart, true, NULL, SI.sizes_apart ? "Each side by itself. Click: all together" : "All sides together. Click: each by itself")) SI.sizes_apart = !SI.sizes_apart;
}
static void se_live_details(float x, float y, float w, float h, int l) {
    float k = SI.k, rx, ry, rw, n, bw = w * 0.5f; rect(x, y, w, 26 * k, SE_HEAD); se_txt(x + 10 * k, y, 26 * k, 13, SE_TEXT, SE.lives[l].name, w * 0.6f, 0); se_txt(x + w * 0.5f, y, 26 * k, 12, SE_DIM, "in the game", w * 0.5f - 10 * k, 2); y += 26 * k; h -= 26 * k;
    U.panel_id = hash_str(2166136261u, "do"); if (se_iconb("Drop", SI_DROP, x, y, bw, 28 * k, false, true, "Drop", "Onto the ground or what is below it  (B)")) se_drop_down();
    if (se_iconb("Bring here", SI_MOVE, x + bw, y, bw, 28 * k, false, true, "Bring here", "Put it in the middle of what you are looking at")) { arc_v3 o, d, at; se_ray(arc_v2_make((SI.lx + SI.rx) * 0.5f, (SI.top + SI.bottom) * 0.5f), &o, &d); if (se_surface(o, d, false, &at)) se_live_drop(l, at); }
    se_scrolled("details", x, y + 30 * k, w, h - 30 * k, &SE.iscroll); arc_v3 p = se_live_at(l), was = p; float *v[3] = { &p.x, &p.y, &p.z }; static const char *const K[3] = { "x", "y", "z" };
    se_row(24, &rx, &ry, &rw); se_txt(rx, ry, 24 * k, 13, SE_DIM, "Position", 62 * k, 0); float lw = 62 * k, cw = (rw - lw - 6 * k) / 3; bool set = false; for (int c = 0; c < 3; c++) if (se_number(K[c], rx + lw + (float)c * (cw + 3 * k), ry, cw, *v[c], 0.02f, 0.5f, 0, 0, SE_AXES[c], false, &n)) { *v[c] = n; set = true; }
    if (set) { se_live_keep(l, was); se_live_put(l, p); }
    se_row(22, &rx, &ry, &rw); se_txt(rx, ry, 22 * k, 12, SE_DIM, "Moves in the running game. Not saved", rw, 0); arc_ui_end();
}
static void se_details(float x, float y, float w, float h) {
    if (se_live() >= 0) { SI.tab_at = 0; se_live_details(x, y, w, h, se_live()); return; }
    int i = se_main(); float k = SI.k, rx, ry, rw; char b[256], id[96]; SI.tab_at = 0;
    rect(x, y, w, 26 * k, SE_HEAD); if (i < 0) snprintf(b, sizeof b, "The scene"); else if (SE.nsel > 1) snprintf(b, sizeof b, "%d things", SE.nsel); else se_name_of(i, b, sizeof b, false);
    se_txt(x + 10 * k, y, 26 * k, 13, SE_TEXT, b, w * 0.7f, 0); if (i >= 0) se_txt(x + w * 0.5f, y, 26 * k, 12, SE_DIM, SCN()->a[i].it.kind, w * 0.5f - 10 * k, 2);
    y += 26 * k; h -= 26 * k;
    if (i >= 0) {
        U.panel_id = hash_str(2166136261u, "do"); float bw = w / 3; if (se_iconb("Drop", SI_DROP, x, y, bw, 28 * k, false, true, "Drop", "Onto the ground or what is below it  (B)")) se_drop_down();
        if (se_iconb("Copy", SI_COPY, x + bw, y, bw, 28 * k, false, true, "Copy", "A copy beside it  (CTRL+D, or ALT and pull an arrow)")) { se_mark(0); se_duplicate(arc_v3_make(1, 0, 0)); se_changed(); }
        if (se_iconb("Delete", SI_BIN, x + 2 * bw, y, bw, 28 * k, false, true, "Delete", "Remove it  (DELETE)")) { se_delete(); return; }
        y += 30 * k; h -= 30 * k; i = se_main(); if (i < 0) return;
    }
    se_scrolled("details", x, y, w, h, &SE.iscroll);
    if (i < 0) {
        for (int q = 0; q < SE.d.setting_count; q++) {
            const arc_editor_field *f = &SE.settings[q]; char d[64]; const char *def = ed_field_default(f, d, sizeof d); snprintf(id, sizeof id, "s_%s", f->name); snprintf(b, sizeof b, "%s", arc_scene_get(SCN(), f->name, def ? def : ""));
            if (se_field(f, id, b, sizeof b)) { se_mark(se_hash(f->name) | 1); arc_scene_set(SCN(), f->name, b); se_changed(); }
        }
        se_row(22, &rx, &ry, &rw); se_txt(rx, ry, 22 * k, 12, SE_DIM, "Nothing selected", rw, 0); arc_ui_end(); return;
    }
    sc_item *t = sc_ready(SCN(), i); arc_scene_item it = t->it; bool mesh = t->mesh.id != 0; char kind[24]; snprintf(kind, sizeof kind, "%s", it.kind);
    if (SE.nsel == 1) { se_row(24, &rx, &ry, &rw); se_txt(rx, ry, 24 * k, 13, SE_DIM, "name", 60 * k, 0); snprintf(b, sizeof b, "%s", it.name); if (se_textbox("name", rx + 62 * k, ry, rw - 62 * k, 24 * k, b, sizeof it.name, "give it a name")) se_apply("name", b, false); }
    if (se_head(0, "Place", NULL)) { float v[9] = { it.pos.x, it.pos.y, it.pos.z, it.turn.x, it.turn.y, it.turn.z, it.size.x, it.size.y, it.size.z }; se_three("Position", 0, 0.02f, 0.5f, v); se_three("Rotation", 3, 0.5f, 15, v); se_three("Size", 6, 0.01f, 0.1f, v); }
    if (mesh && se_head(1, "Look", NULL)) { se_row(24, &rx, &ry, &rw); se_txt(rx, ry, 24 * k, 13, SE_DIM, "tint", 60 * k, 0); snprintf(b, sizeof b, "%06x", (unsigned)it.tint); if (se_color("tint", "tint", b, sizeof b, rx + 62 * k, ry, rw - 62 * k, 0xFFFFFF)) se_apply("tint", b, true); }
    int n; const arc_editor_field *f = se_fields(kind, &n); i = se_main(); int extra = arc_scene_field_count(SCN(), i); if ((n || extra) && se_head(2, kind, NULL)) {
        for (int q = 0; q < n; q++) { char d[64]; const char *def = ed_field_default(&f[q], d, sizeof d); snprintf(id, sizeof id, "f_%s", f[q].name); snprintf(b, sizeof b, "%s", arc_scene_field(SCN(), i, f[q].name, def ? def : "")); if (se_field(&f[q], id, b, sizeof b)) se_apply(f[q].name, b, false); }
        for (int q = 0; q < arc_scene_field_count(SCN(), i); q++) {   /* fields nobody described */
            char key[64]; snprintf(key, sizeof key, "%s", arc_scene_field_key(SCN(), i, q)); bool known = false; for (int z = 0; z < n; z++) known |= !strcmp(f[z].name, key); if (known) continue;
            arc_editor_field own = { .name = key, .type = ARC_FIELD_TEXT }; snprintf(id, sizeof id, "f_%s", key); snprintf(b, sizeof b, "%s", arc_scene_field(SCN(), i, key, "")); if (se_field(&own, id, b, sizeof b)) se_apply(key, b, false);
        }
    }
    arc_ui_end();
}

/* ---- top and bottom ---- */
static bool se_wordb(const char *label, const char *text, float *x, float y, float w, float h, bool on, const char *hint) {
    wstate s = se_hit(label, "button", *x, y, w, h, on ? 1.0f : 0.0f, text); if (on || s.hover) rect(*x, y, w, h, se_fill(&s, on)); se_txt(*x, y, h, 13, on ? 0xFFFFFFFFu : SE_TEXT, text, w, 1); se_tell(&s, hint); *x += w + 2 * SI.k; return s.released_on;
}
static bool se_bar(float W) {   /* false: the game goes on */
    float k = SI.k, x = 6 * k, y = 4 * k, h = 28 * k; se_area(0, 0, W, SI.top, SE_BG); rect(0, SI.top - k, W, k, SE_LINE); U.panel_id = hash_str(2166136261u, "bar"); bool play = false;
    static const char *const T[SE_TOOLS] = { "Move", "Turn", "Size" }, *const TH[SE_TOOLS] = { "Move with arrows  (W)", "Turn with rings  (E)", "Make bigger or smaller  (R)" }; static const int TI[SE_TOOLS] = { SI_MOVE, SI_TURN, SI_SIZE };
    for (int t = 0; t < SE_TOOLS; t++) { if (se_iconb(T[t], TI[t], x, y, 34 * k, h, SE.tool == t, true, NULL, TH[t])) SE.tool = t; x += 36 * k; }
    if (se_wordb("Axes", SE.local ? "Local" : "World", &x, y, 48 * k, h, false, "The handles follow the world, or the thing's own turn  (L)")) SE.local = !SE.local;
    x += 6 * k; rect(x - 4 * k, y + 4 * k, k, h - 8 * k, SE_BTN); if (se_iconb("Snap", SI_SNAP, x, y, 34 * k, h, SE.snap, true, NULL, "Snap to steps  (G; CTRL turns it over while held)")) SE.snap = !SE.snap;
    x += 36 * k; char b[160]; int back = arc_key_down(ARC_KEY_SHIFT) ? -1 : 1; snprintf(b, sizeof b, "%g m", (double)SE_METRES[SE.metres]); if (se_wordb("Step", b, &x, y, 48 * k, h, false, "How far a step is. Click: the next (SHIFT: the one before)")) SE.metres = (SE.metres + 6 + back) % 6;
    snprintf(b, sizeof b, "%g\xC2\xB0", (double)SE_DEGREES[SE.degrees]); if (se_wordb("Step turn", b, &x, y, 38 * k, h, false, "How far a turn is. Click: the next (SHIFT: the one before)")) SE.degrees = (SE.degrees + 5 + back) % 5;
    if (se_iconb("Tilt", SI_TILT, x, y, 34 * k, h, SE.tilt, true, NULL, "Lean things with the slope they are put on  (T)")) SE.tilt = !SE.tilt;
    x += 42 * k; rect(x - 4 * k, y + 4 * k, k, h - 8 * k, SE_BTN); if (se_iconb("Undo", SI_UNDO, x, y, 34 * k, h, false, SE.nundo > 0, NULL, "Undo  (CTRL+Z)")) se_step(SE.undo, &SE.nundo, SE.redo, &SE.nredo);
    x += 36 * k; if (se_iconb("Redo", SI_REDO, x, y, 34 * k, h, false, SE.nredo > 0, NULL, "Redo  (CTRL+Y)")) se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo);
    x += 36 * k; if (arc_tick_count() % 12 == 0 || SE.nundo + SE.nredo != SI.steps) { SI.dirty = se_dirty(); SI.steps = SE.nundo + SE.nredo; } bool dirty = SI.dirty; if (se_iconb("Save", SI_SAVE, x, y, 34 * k, h, false, true, NULL, "Save  (CTRL+S)")) arc_scene_edit_save();
    x += 44 * k; const char *f = strrchr(SE.path, '/'); snprintf(b, sizeof b, "%.100s%s", f ? f + 1 : *SE.path ? SE.path : "no file", dirty ? "  -  not saved" : ""); float px = W - 100 * k; se_txt(x, y, h, 13, dirty ? 0xFFF2C46Cu : SE_DIM, b, px - x - 50 * k, 0);
    if (se_iconb("Panels", SI_PANELS, px - 40 * k, y, 34 * k, h, !SE.panels_off, true, NULL, "Show or hide the panels  (H)")) SE.panels_off = !SE.panels_off;
    wstate s = se_hit("Play", "button", px, y, 94 * k, h, 0, NULL); rect(px, y, 94 * k, h, s.hover ? 0xFF46A35Cu : 0xFF35854Au); se_icon(SI_PLAY, px + 20 * k, y + h * 0.5f, 13, 0xFFFFFFFFu); se_txt(px + 32 * k, y, h, 13, 0xFFFFFFFFu, "Play  F2", 60 * k, 0); se_tell(&s, "Play on with the scene as it is"); if (s.released_on) play = true;
    return !play;
}
static void se_foot(float W, float H) {   /* what the keys and the mouse do now, or what the pointer is on */
    static const char *const LOOK[] = { "WASD", "fly", "Q E", "down, up", "SHIFT", "fast", "Wheel", "speed", NULL }, *const PLACE[] = { "Click", "put it there", "Drag", "a row of them", "[ ] or wheel", "turn it", "CTRL", "snap", "T", "lean with the slope", "ESC", "done", NULL }, *const BRUSH[] = { "Drag", "paint", "SHIFT+drag", "wipe", "[ ] or wheel", "size", "ESC", "done", NULL }, *const DRAG[] = { "CTRL", "snap", "ESC", "put it back", NULL }, *const ROUND[] = { "Drag", "look round it", NULL }, *const TYPE[] = { "ENTER", "keep", "TAB", "next", "ESC", "leave it", NULL },
        *const SEL[] = { "Drag", "move it", "ALT+arrow", "a copy", "ALT+drag", "look round it", "Click again", "what is behind", "W E R", "move, turn, size", "F", "go to it", "B", "drop", "DEL", "remove", "Right mouse", "fly", NULL }, *const LIVE[] = { "Drag", "put it on what is under the pointer", "Arrows", "move it", "B", "drop", "F", "go to it", "CTRL+Z", "put it back", NULL }, *const NONE[] = { "Click", "select", "Drag", "a box round them", "SHIFT", "more", "ALT+drag", "look round", "Right mouse + WASD", "fly", "Wheel", "closer", "CTRL+A", "all", "H", "hide panels", NULL };
    float k = SI.k, y = SI.bottom, h = H - SI.bottom, x = 10 * k; se_area(0, y, W, h, SE_BG); rect(0, y, W, k, SE_LINE); if (*SI.hint) { se_txt(x, y, h, 12, SE_TEXT, SI.hint, W - 20 * k, 0); return; }
    const char *const *p = SE.edit_on ? TYPE : SE.drag == SE_LOOK ? LOOK : SE.drag == SE_ORBIT ? ROUND : SE.placing ? (SE.brush > 0 ? BRUSH : PLACE) : SE.drag >= SE_AXIS && SE.drag <= SE_FREE ? DRAG : SE.nsel ? SEL : se_live() >= 0 ? LIVE : NONE;
    for (; *p; p += 2) { float a = se_fw(p[0], 12) + 10 * k, c = se_fw(p[1], 12); if (x + a + c > W - 10 * k) break; rect(x, y + 5 * k, a, h - 9 * k, SE_BTN); se_txt(x + 5 * k, y, h, 12, SE_TEXT, p[0], a, 0); se_txt(x + a + 6 * k, y, h, 12, SE_DIM, p[1], c + 4 * k, 0); x += a + c + 22 * k; }
}

/* ---- all of it, in the tick ---- */
static bool se_panels(void) {
    float W = (float)arc_width(), H = (float)arc_height(); SI.k = arc_dpi_scale() * arc_clampf(H / arc_dpi_scale() < 700 ? H / arc_dpi_scale() / 700 : H / arc_dpi_scale() > 1250 ? 1.2f : 1, 0.6f, 1.2f); float k = SI.k; bool on;
    if (!SI.font.id) { size_t n = 0; uint8_t *d = arc__inflate(arc__edfont, sizeof arc__edfont, ARC__EDFONT_SIZE_BYTES, &n); if (d) { SI.font = arc_font_from_memory(d, n); free(d); } SI.tab_go = -1; }
    arc_ui_theme th0 = U.th; bool set = U.th_set, rich = U.rich; arc_font font = U.font; float fs = U.font_scale, us = U.scale; memcpy(SI.skin, U.skin, sizeof SI.skin);
    memset(U.skin, 0, sizeof U.skin); U.rich = false; U.scale = SI.k / arc_dpi_scale(); U.font = SI.font; U.font_scale = 13 * arc_dpi_scale() / ARC__EDFONT_SIZE; U.th = UI_DEFAULT; U.th.padding = 8; U.th.spacing = 4; U.th.anim = 0; U.th.accent = SE_HOVER; U.th_set = true; U.rfont = SI.font;
    SI.seen_typing = false; SI.hint[0] = 0; SI.lit = SE.hover; SI.live_lit = SE.live_hover; SE.hover = SE.live_hover = 0; SI.top = 36 * k; SI.bottom = H - 26 * k; SI.lx = SE.panels_off ? 0 : 232 * k; SI.rx = SE.panels_off ? W : W - 300 * k;
    on = se_bar(W); if (!SE.panels_off) { float h = SI.bottom - SI.top, top = floorf(h * 0.42f); se_left(h); se_area(SI.rx, SI.top, W - SI.rx, h, SE_BG); rect(SI.rx, SI.top, k, h, SE_LINE); se_list(SI.rx + k, SI.top, W - SI.rx - k, top); se_details(SI.rx + k, SI.top + top, W - SI.rx - k, h - top); }
    se_foot(W, H);
    if (SI.next) { SI.typing = SI.next; SI.next = 0; SE.edit_on = SI.fresh = true; snprintf(SE.edit, sizeof SE.edit, "%s", SI.next_val); SI.seen_typing = true; }
    else if (SE.edit_on && !SI.seen_typing) SE.edit_on = false;   /* its box is gone */
    U.kb_focus = SE.edit_on ? SI.typing : 0; if (!SE.edit_on) SI.typing = 0;
    U.th = th0; U.th_set = set; U.font = font; U.font_scale = fs; U.rich = rich; U.scale = us; memcpy(U.skin, SI.skin, sizeof U.skin); return on;
}
static void se_ui_free(void) { for (int i = 0; i < SI.nth; i++) if (SI.th[i].t.id) arc_texture_destroy(SI.th[i].t); if (SI.sv.id) arc_texture_destroy(SI.sv); if (SI.hue.id) arc_texture_destroy(SI.hue); if (SI.font.id) arc_font_destroy(SI.font); memset(&SI, 0, sizeof SI); }

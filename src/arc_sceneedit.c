/* ARC 0.10.89 the scene editor: F2 in a running game stops it where it is and lets you fly round, put models, plants, lights, shapes, herds and the game's
 * own kinds on the ground, and move, turn and size them; saved to the arc_scene's file. It is drawn over the game's own picture (its draw() runs on, seen
 * from the editor's camera), so land, sky, weather and light are the real ones. Runs in the tick, from the tick's input. Its edits are the author's, not the
 * game's: they are not in saved states, and replays and rewinds hold the game while it was open but do not edit again. See arc_scene_edit in arc.h. */
#include "arc_internal.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(void, web_scene_download, (const char *path, const char *text), {   /* a page has no folder to write to: the file is downloaded */
    var a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([UTF8ToString(text)], { type: 'text/plain' })); a.download = UTF8ToString(path).split('/').pop(); document.body.appendChild(a); a.click(); a.remove();
});
#endif

#define SE_UNDO 128
#define SE_SEL 1024
#define SE_PALETTE 512
enum { SE_MOVE, SE_TURN, SE_SIZE, SE_TOOLS };
enum { SE_NONE, SE_AXIS, SE_RING, SE_GROW, SE_FREE, SE_PAINT, SE_LOOK, SE_PAN, SE_TILE };
enum { SE_G_MODELS, SE_G_PLANTS, SE_G_SHAPES, SE_G_LIGHTS, SE_G_ANIMALS, SE_G_OWN, SE_GROUPS };
static const char *const se_groups[SE_GROUPS] = { "Models", "Plants", "Shapes", "Lights", "Animals", "Game" };
static const char *const se_tools[SE_TOOLS] = { "move", "turn", "size" };
typedef struct { int group; char label[48], kind[24], file[200]; int sub; } se_entry;
static struct {
    bool begun, open, snap, vary, panels_off;
    arc_scene_edit_desc d; arc_scene_kind kinds[64]; arc_editor_field settings[32]; char path[260];
    se_entry pal[SE_PALETTE]; int npal, group, placing;                    /* placing: palette entry + 1 */
    int sel[SE_SEL], nsel, tool;
    char *undo[SE_UNDO], *redo[SE_UNDO]; int nundo, nredo; uint32_t saved, tag;
    arc_v3 eye, eye_was; float yaw, pitch, speed, yaw_was, pitch_was, part;   /* part: of the way from the last tick to this one, while drawing */
     arc_camera base; bool cam_set, was_captured, camo_was, hud_was;
    int drag, axis; bool moved; arc_v2 from; arc_v3 grab, centre, last; float a0; arc_scene_item *start; int nstart; float ghost_yaw; arc_v3 ghost; bool ghost_on;
    char edit[256]; bool edit_on; float scroll, iscroll;
    char say[160]; float say_t; uint32_t rng;
} SE;

static arc_scene *SCN(void) { return SE.d.scene; }
static void se_say(const char *s) { snprintf(SE.say, sizeof SE.say, "%.150s", s); SE.say_t = 4; }
static uint32_t se_hash(const char *t) { uint32_t h = 2166136261u; for (; t && *t; t++) { h ^= (uint8_t)*t; h *= 16777619u; } return h; }
static uint32_t se_now(void) { char *t = sc_text(SCN(), false, NULL); uint32_t h = se_hash(t); free(t); return h; }
static bool se_dirty(void) { return SE.begun && se_now() != SE.saved; }
static float se_rnd(void) { SE.rng = SE.rng * 1664525u + 1013904223u; return (float)(SE.rng >> 8) / 16777216.0f; }

/* ---- undo: whole texts (a scene of 1,000 things is 80 KB) ---- */
static void se_drop(char **a, int *n) { while (*n > 0) free(a[--*n]); }
static void se_push(char **a, int *n, char *t) { if (*n == SE_UNDO) { free(a[0]); memmove(a, a + 1, sizeof(char *) * (SE_UNDO - 1)); --*n; } a[(*n)++] = t; }
static void se_mark(uint32_t tag) {   /* call before a change. The same tag while the mouse stays down: one step */
    if (tag && tag == SE.tag) return;
    SE.tag = tag; se_push(SE.undo, &SE.nundo, sc_text(SCN(), true, NULL)); se_drop(SE.redo, &SE.nredo);
}
static void se_changed(void) { if (SE.d.changed) SE.d.changed(SE.d.user); }
static void se_prune(void) { int n = 0; for (int i = 0; i < SE.nsel; i++) if (sc_of_id(SCN(), SE.sel[i]) >= 0) SE.sel[n++] = SE.sel[i]; SE.nsel = n; }
static bool se_step(char **from, int *nf, char **to, int *nt) {
    if (!SE.begun || *nf <= 0) return false;
    char *t = from[--*nf]; se_push(to, nt, sc_text(SCN(), true, NULL)); sc_replace(SCN(), t, strlen(t), "undo"); free(t); se_prune(); SE.tag = 0; SE.drag = SE_NONE; se_changed(); return true;
}

/* ---- what is selected ---- */
static bool se_is_sel(int id) { for (int i = 0; i < SE.nsel; i++) if (SE.sel[i] == id) return true; return false; }
static void se_select(int id, bool add) {
    if (!add) SE.nsel = 0;
    for (int i = 0; i < SE.nsel; i++) if (SE.sel[i] == id) { memmove(&SE.sel[i], &SE.sel[i + 1], sizeof(int) * (size_t)(SE.nsel - i - 1)); SE.nsel--; return; }
    if (id && SE.nsel < SE_SEL) SE.sel[SE.nsel++] = id;
}
static int se_main(void) { return SE.nsel ? sc_of_id(SCN(), SE.sel[SE.nsel - 1]) : -1; }

/* ---- the palette ---- */
static se_entry *se_add_entry(int group, const char *label, const char *kind, const char *file, int sub) {
    if (SE.npal >= SE_PALETTE) return NULL;
    se_entry *e = &SE.pal[SE.npal++]; e->group = group; e->sub = sub; snprintf(e->label, sizeof e->label, "%s", label); snprintf(e->kind, sizeof e->kind, "%s", kind); snprintf(e->file, sizeof e->file, "%s", file ? file : ""); return e;
}
static void se_add_model(const char *path) {
    const char *own = arc_scene_path(SCN()), *a = strstr(own, "assets/"); size_t root = a ? (size_t)(a - own) : 0; if (root && !strncmp(path, own, root)) path += root;   /* as the game will find it from its own folder */
    size_t n = strlen(path); if (n < 6 || n >= 200 || (strcmp(path + n - 5, ".arcm") && strcmp(path + n - 4, ".axm")) || strstr(path, ".astc.") || strstr(path, ".lod") || strstr(path, "_far.")) return;
    for (int i = 0; i < SE.npal; i++) if (!strcmp(SE.pal[i].file, path)) return;
    const char *b = strrchr(path, '/'); char name[48]; snprintf(name, sizeof name, "%.47s", b ? b + 1 : path); char *dot = strrchr(name, '.'); if (dot) *dot = 0;
    se_add_entry(SE_G_MODELS, name, "model", path, 0);
}
static void se_scan(const char *dir, int depth) {   /* the models in a folder and those below it */
#ifdef _WIN32
    char pat[300]; snprintf(pat, sizeof pat, "%s/*", dir); WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { const char *nm = fd.cFileName; bool isdir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    DIR *h = opendir(dir); if (!h) return;
    struct dirent *de; while ((de = readdir(h)) != NULL) { const char *nm = de->d_name; bool isdir = !strchr(nm, '.');
#endif
        char p[300]; if (nm[0] == '.' || snprintf(p, sizeof p, "%s/%s", dir, nm) >= (int)sizeof p) continue;
        if (isdir) { if (depth < 4) se_scan(p, depth + 1); } else se_add_model(p);
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(h);
#endif
}
static int se_by_label(const void *a, const void *b) { const se_entry *x = (const se_entry *)a, *y = (const se_entry *)b; return x->group != y->group ? x->group - y->group : x->group == SE_G_MODELS ? strcmp(x->label, y->label) ? strcmp(x->label, y->label) : strcmp(x->file, y->file) : x->sub - y->sub; }
static void se_palette(void) {
    SE.npal = 0; se_scan(SE.d.models ? SE.d.models : "assets", 0);
    for (int i = 0; i < arc_scene_count(SCN()); i++) if (!strcmp(arc_scene_at(SCN(), i)->kind, "model")) se_add_model(arc_scene_field(SCN(), i, "file", ""));
    for (int i = 0; i < ARC_PLANT_COUNT; i++) se_add_entry(SE_G_PLANTS, sc_plant_names[i], "plant", NULL, i);
    for (int i = 0; i < SC_SHAPES; i++) se_add_entry(SE_G_SHAPES, sc_shape_names[i], "shape", NULL, i);
    se_add_entry(SE_G_LIGHTS, "lamp", "light", NULL, 0); se_add_entry(SE_G_LIGHTS, "spot", "light", NULL, 1);
    for (int i = 0; i < ARC_ANIMAL_COUNT; i++) se_add_entry(SE_G_ANIMALS, sc_animal_names[i], "animals", NULL, i);
    for (int i = 0; i < SE.d.kind_count; i++) se_add_entry(SE_G_OWN, SE.kinds[i].kind, SE.kinds[i].kind, NULL, i);
    qsort(SE.pal, (size_t)SE.npal, sizeof SE.pal[0], se_by_label);
    if (SE.group == SE_G_MODELS && (!SE.npal || SE.pal[0].group != SE_G_MODELS)) SE.group = SE_G_PLANTS;
}
static const arc_scene_kind *se_kind(const char *kind) { for (int i = 0; i < SE.d.kind_count; i++) if (!strcmp(SE.kinds[i].kind, kind)) return &SE.kinds[i]; return NULL; }

/* ---- starting and stopping ---- */
static void se_ui_free(void);
void arc_scene_edit_end(void) {
    if (!SE.begun) return;
    if (SE.open) arc_scene_edit_open(false);
    se_drop(SE.undo, &SE.nundo); se_drop(SE.redo, &SE.nredo); free(SE.start); se_ui_free(); memset(&SE, 0, sizeof SE);
}
void arc_scene_edit(const arc_scene_edit_desc *d) {
    arc_scene_edit_end(); if (!d || !d->scene) { printf("ARC error arc_scene_edit: no scene\n"); return; }
    SE.begun = true; SE.d = *d; SE.d.kind_count = d->kinds ? arc_clampi(d->kind_count, 0, 64) : 0; SE.d.setting_count = d->settings ? arc_clampi(d->setting_count, 0, 32) : 0;
    for (int i = 0; i < SE.d.kind_count; i++) SE.kinds[i] = d->kinds[i];
    for (int i = 0; i < SE.d.setting_count; i++) SE.settings[i] = d->settings[i];
    snprintf(SE.path, sizeof SE.path, "%s", d->path ? d->path : arc_scene_path(d->scene)); SE.speed = 10; SE.rng = 7; SE.vary = true; SE.saved = se_now();
    if (arc_arg_flag("editor") && !E.begun) { SE.d.any_build = true; arc_scene_edit_open(true); }
}
void arc__scene_edit_gone(const arc_scene *s) { if (SE.begun && SE.d.scene == s) arc_scene_edit_end(); }
void arc__scene_edit_reloaded(arc_scene *s) { if (SE.begun && SE.d.scene == s) { SE.saved = se_now(); se_drop(SE.undo, &SE.nundo); se_drop(SE.redo, &SE.nredo); SE.nsel = 0; SE.drag = SE_NONE; se_changed(); } }
static void se_look_from(arc_v3 eye, arc_v3 at) { arc_v3 f = arc_v3_norm(arc_v3_sub(at, eye)); SE.eye = eye; SE.pitch = asinf(arc_clampf(f.y, -1, 1)); SE.yaw = atan2f(f.x, f.z); }
void arc_scene_edit_open(bool on) {
    if (!SE.begun || SE.open == on) return;
    if (on && (arc__net_in_session() || G.app.immediate)) { printf("ARC error the scene editor needs a game with tick() and draw(), not online\n"); return; }
    SE.open = on; SE.drag = SE_NONE; SE.placing = 0; SE.edit_on = false; SE.ghost_on = false;
    if (on) {
        SE.was_captured = arc_mouse_captured(); arc_mouse_capture(false); if (!arc__sim_replaying()) se_palette();
        SE.base = CAMO.have_game && CAMO.game.fov_y > 0 ? CAMO.game : (arc_camera){ { 0, 6, 14 }, { 0, 0, 0 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 500 };
        if (!SE.cam_set || CAMO.have_game) { se_look_from(SE.base.eye, SE.base.target); SE.cam_set = true; }
        SE.eye_was = SE.eye; SE.yaw_was = SE.yaw; SE.pitch_was = SE.pitch;
    } else { arc_mouse_capture(SE.was_captured); if (se_dirty()) se_say("Not saved yet"); }
}
bool arc_scene_editing(void) { return SE.begun && SE.open; }
bool arc_scene_edit_save(void) {
    if (!SE.begun || arc__sim_replaying()) return false;
    if (!*SE.path) { printf("ARC error scene: no file to save to (arc_scene_edit_desc.path)\n"); se_say("No file to save to"); return false; }
    if (!arc_scene_save(SCN(), SE.path)) { printf("ARC error scene: %s\n", arc_scene_error()); se_say(arc_scene_error()); return false; }
#ifdef __EMSCRIPTEN__
    { char *t = sc_text(SCN(), false, NULL); web_scene_download(SE.path, t); free(t); }
#endif
    SE.saved = se_now(); char b[300]; snprintf(b, sizeof b, "Saved %.200s", SE.path); se_say(b); printf("ARC ok scene save %s %d\n", SE.path, arc_scene_count(SCN())); fflush(stdout); return true;
}

/* ---- the camera and the ground ---- */
static arc_v3 se_fwd(void) { float y = SE.yaw - (SE.yaw - SE.yaw_was) * SE.part, p = SE.pitch - (SE.pitch - SE.pitch_was) * SE.part; return arc_v3_make(sinf(y) * cosf(p), sinf(p), cosf(y) * cosf(p)); }
static arc_camera se_cam(void) { arc_camera c = SE.base; c.eye = arc_v3_lerp(SE.eye, SE.eye_was, SE.part); c.target = arc_v3_add(c.eye, se_fwd()); c.up = arc_v3_make(0, 1, 0); c.ortho_height = 0; return c; }
static void se_ray(arc_v2 m, arc_v3 *o, arc_v3 *d) { arc_camera c = se_cam(); arc_camera_ray(&c, (float)arc_width(), (float)arc_height(), m, o, d); *d = arc_v3_norm(*d); }
static bool se_to_screen(arc_v3 p, arc_v2 *out) { arc_camera c = se_cam(); return arc_camera_to_screen(&c, (float)arc_width(), (float)arc_height(), p, out); }
static float se_ground(float x, float z) { return SE.d.ground ? SE.d.ground(x, z, SE.d.user) : SE.d.terrain.id ? arc_terrain_height(SE.d.terrain, x, z) : 0; }
static bool se_surface(arc_v3 o, arc_v3 d, bool skip_sel, arc_v3 *at) {   /* where a ray meets the ground or a thing */
    int n = arc_scene_count(SCN()); uint8_t *skip = NULL; if (skip_sel && n) { skip = (uint8_t *)arc_arena_alloc(arc_frame(), (size_t)n, 8); for (int i = 0; i < n; i++) skip[i] = se_is_sel(SCN()->a[i].it.id); }
    const float reach = 2000; arc_hit h; bool ok = sc_ray(SCN(), o, d, reach, false, skip, &h) >= 0; float best = ok ? h.t : reach, t = 0, step = 0.25f, above = o.y - se_ground(o.x, o.z);
    if (!SE.d.ground && !SE.d.terrain.id) { if (d.y * o.y < 0 && -o.y / d.y < best) { best = -o.y / d.y; ok = true; } }
    else while (t < best && above > 0) {
        float u = arc_minf(t + step, best); arc_v3 p = arc_v3_add(o, arc_v3_scale(d, u)); float a = p.y - se_ground(p.x, p.z);
        if (a <= 0) { float lo = t, hi = u; for (int k = 0; k < 24; k++) { float mid = (lo + hi) * 0.5f; p = arc_v3_add(o, arc_v3_scale(d, mid)); if (p.y > se_ground(p.x, p.z)) lo = mid; else hi = mid; } best = hi; ok = true; break; }
        if (u >= best) break;
        t = u; above = a; step = arc_clampf(a * 0.5f, 0.1f, 8.0f);
    }
    if (ok) *at = arc_v3_add(o, arc_v3_scale(d, best));
    return ok;
}
static float se_floor(arc_v3 p, float from) { arc_v3 at; return se_surface(arc_v3_make(p.x, p.y + from, p.z), arc_v3_make(0, -1, 0), true, &at) ? at.y : se_ground(p.x, p.z); }
static float se_lift(int i) {   /* models drawn round their middle stand on the ground, not in it */
    sc_item *t = sc_ready(SCN(), i); float h = t->hi.y - t->lo.y; return t->type == SC_LIGHT ? (t->angle > 0 ? 3.5f : 2.4f) : t->type == SC_MODEL && t->lo.y < -0.25f * h ? -t->lo.y * t->it.size.y : 0;
}

/* ---- changes ---- */
static void se_set_pos(int i, arc_v3 p) { arc_scene_item it = *arc_scene_at(SCN(), i); it.pos = p; arc_scene_set_item(SCN(), i, &it); }
static bool se_set_key(int i, const char *k, const char *v) {   /* a thing's own values or a field, from text */
    arc_scene_item it = *arc_scene_at(SCN(), i); float a[3]; int n = sc_read_nums(v, a); arc_v3 *p = NULL; int c = -1;
    if (!strcmp(k, "name")) { snprintf(it.name, sizeof it.name, "%s", v); return arc_scene_set_item(SCN(), i, &it); }
    if (!strcmp(k, "tint")) { it.tint = sc_rgb(v, it.tint); return arc_scene_set_item(SCN(), i, &it); }
    if (!strcmp(k, "at")) p = &it.pos; else if (!strcmp(k, "turn")) p = &it.turn; else if (!strcmp(k, "size")) p = &it.size;
    else if (!strcmp(k, "x") || !strcmp(k, "y") || !strcmp(k, "z")) { p = &it.pos; c = k[0] - 'x'; }
    else if (!strcmp(k, "pitch") || !strcmp(k, "yaw") || !strcmp(k, "roll")) { p = &it.turn; c = k[0] == 'p' ? 0 : k[0] == 'y' ? 1 : 2; }
    else if (!strncmp(k, "size_", 5) && k[5] >= 'x' && k[5] <= 'z' && !k[6]) { p = &it.size; c = k[5] - 'x'; }
    if (!p) { if (!lv_key_ok(k) || sc_reserved(k)) return false; arc_scene_set_field(SCN(), i, k, *v ? v : NULL); return true; }
    if (c >= 0) { if (n != 1) return false; if (c == 0) p->x = a[0]; else if (c == 1) p->y = a[0]; else p->z = a[0]; }
    else if (n == 3) *p = arc_v3_make(a[0], a[1], a[2]); else if (n == 1 && p == &it.turn) *p = arc_v3_make(0, a[0], 0); else if (n == 1 && p == &it.size) *p = arc_v3_make(a[0], a[0], a[0]); else return false;
    return arc_scene_set_item(SCN(), i, &it);
}
static void se_defaults(int i, const arc_editor_field *f, int n) { char b[64]; for (int k = 0; k < n; k++) if (!f[k].optional) { const char *v = ed_field_default(&f[k], b, sizeof b); if (v && *v) arc_scene_set_field(SCN(), i, f[k].name, v); } }
static int se_put(const se_entry *e, arc_v3 at, float yaw) {   /* a thing of the palette on the ground at `at` */
    int i = arc_scene_add(SCN(), e->kind, at); if (i < 0) return -1;
    if (e->group == SE_G_MODELS) arc_scene_set_field(SCN(), i, "file", e->file);
    else if (e->group == SE_G_LIGHTS) { if (e->sub) { arc_scene_set_field(SCN(), i, "angle", "60"); arc_scene_set_field(SCN(), i, "range", "12"); } }
    else if (e->group == SE_G_OWN) se_defaults(i, SE.kinds[e->sub].fields, SE.kinds[e->sub].field_count);
    else arc_scene_set_field(SCN(), i, "type", e->label);
    arc_scene_item it = *arc_scene_at(SCN(), i); it.turn.y = yaw;
    if (e->group == SE_G_PLANTS && SE.vary) { char b[16]; float z = 0.82f + 0.36f * se_rnd(); it.size = arc_v3_make(z, z, z); it.turn.y = floorf(se_rnd() * 360); snprintf(b, sizeof b, "%d", 1 + (int)(se_rnd() * 3)); arc_scene_set_field(SCN(), i, "seed", b); }
    arc_scene_set_item(SCN(), i, &it); it.pos.y += se_lift(i); arc_scene_set_item(SCN(), i, &it); return i;
}
static void se_delete(void) { if (!SE.nsel) return; se_mark(0); for (int i = arc_scene_count(SCN()) - 1; i >= 0; i--) if (se_is_sel(SCN()->a[i].it.id)) arc_scene_remove(SCN(), i); SE.nsel = 0; se_changed(); }
static int se_copy_of(int i, arc_v3 by) {
    arc_scene_item it = *arc_scene_at(SCN(), i); it.pos = arc_v3_add(it.pos, by); int k = arc_scene_add(SCN(), it.kind, it.pos); if (k < 0) return -1;
    if (*it.name) { int n = (int)strlen(it.name), num = 1; while (n > 0 && it.name[n - 1] >= '0' && it.name[n - 1] <= '9') n--; char b[32]; do snprintf(b, sizeof b, "%.*s%d", arc_mini(n, 24), it.name, ++num); while (arc_scene_find(SCN(), b) >= 0); memcpy(it.name, b, sizeof it.name); }
    arc_scene_set_item(SCN(), k, &it); lv_kv_copy(&SCN()->a[k].f, &SCN()->a[i].f); SCN()->a[k].ready = false; return k;
}
static void se_duplicate(arc_v3 by) {
    if (!SE.nsel) return;
    int old[SE_SEL], n = SE.nsel; memcpy(old, SE.sel, sizeof(int) * (size_t)n); SE.nsel = 0;
    for (int k = 0; k < n; k++) { int c = se_copy_of(sc_of_id(SCN(), old[k]), by); if (c >= 0) SE.sel[SE.nsel++] = SCN()->a[c].it.id; }
}
static void se_drop_down(void) { if (!SE.nsel) return; se_mark(0); for (int k = 0; k < SE.nsel; k++) { int i = sc_of_id(SCN(), SE.sel[k]); arc_v3 p = SCN()->a[i].it.pos; p.y = se_floor(p, 1.0f) + se_lift(i); se_set_pos(i, p); } se_changed(); }
static void se_focus(void) {
    int i = se_main(); arc_v3 lo, hi; if (i < 0 || !arc_scene_bounds(SCN(), i, &lo, &hi)) return;
    arc_v3 mid = arc_v3_scale(arc_v3_add(lo, hi), 0.5f); float r = arc_maxf(1, arc_v3_dist(lo, hi) * 0.5f); if (SE.pitch > -0.2f) SE.pitch = -0.35f; SE.eye = arc_v3_sub(mid, arc_v3_scale(se_fwd(), r * 2.6f));
}

#include "arc_sceneui.c"

/* ---- the handles: arrows, rings or boxes at the last thing selected ---- */
static arc_v3 se_unit(int k) { return arc_v3_make(k == 0 ? 1.0f : 0.0f, k == 1 ? 1.0f : 0.0f, k == 2 ? 1.0f : 0.0f); }
static arc_v3 se_axis_dir(int k) { arc_v3 a = se_unit(k); if (SE.tool == SE_SIZE) { sc_item *t = sc_ready(SCN(), se_main()); a = arc_v3_norm(arc_m4_mul_dir(t->m, a)); } return a; }
static float se_reach(arc_v3 c) { return arc_maxf(0.05f, arc_v3_dot(arc_v3_sub(c, SE.eye), se_fwd())) * tanf(SE.base.fov_y * 0.5f) * 0.26f; }
static arc_v3 se_ring(arc_v3 c, int k, float r, int s) { float a = (float)s * ARC_PI / 24.0f, u = cosf(a) * r, v = sinf(a) * r; return arc_v3_add(c, k == 0 ? arc_v3_make(0, u, v) : k == 1 ? arc_v3_make(u, 0, v) : arc_v3_make(u, v, 0)); }
static float se_seg_dist(arc_v2 p, arc_v2 a, arc_v2 b) { float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy, t = l > 0 ? arc_clampf(((p.x - a.x) * dx + (p.y - a.y) * dy) / l, 0, 1) : 0, ex = p.x - a.x - dx * t, ey = p.y - a.y - dy * t; return sqrtf(ex * ex + ey * ey); }
static int se_handle(arc_v2 m) {   /* -1 none, 0..2 an axis, 3 the middle (size) */
    int i = se_main(); if (i < 0) return -1;
    arc_v3 c = SCN()->a[i].it.pos; float r = se_reach(c), best = 9 * se_ds(), k = se_ds(); int hit = -1; arc_v2 a, b; if (!se_to_screen(c, &a)) return -1;
    if (SE.tool == SE_SIZE && fabsf(m.x - a.x) < 9 * k && fabsf(m.y - a.y) < 9 * k) return 3;
    for (int x = 0; x < 3; x++) {
        if (SE.tool == SE_TURN) { for (int s = 0; s < 48; s++) if (se_to_screen(se_ring(c, x, r, s), &a) && se_to_screen(se_ring(c, x, r, s + 1), &b)) { float d = se_seg_dist(m, a, b); if (d < best) { best = d; hit = x; } } }
        else if (se_to_screen(arc_v3_add(c, arc_v3_scale(se_axis_dir(x), r * 0.15f)), &a) && se_to_screen(arc_v3_add(c, arc_v3_scale(se_axis_dir(x), r)), &b)) { float d = se_seg_dist(m, a, b); if (d < best) { best = d; hit = x; } }
    }
    return hit;
}
static float se_along(arc_v3 c, arc_v3 a, arc_v3 o, arc_v3 d) { arc_v3 w = arc_v3_sub(o, c); float b = arc_v3_dot(a, d), e = 1 - b * b; return e < 1e-4f ? 0 : (arc_v3_dot(a, w) - b * arc_v3_dot(d, w)) / e; }   /* how far along the axis the pointer is */
static float se_angle(arc_v3 c, int k, arc_v3 o, arc_v3 d) { arc_v3 n = se_unit(k); float q = arc_v3_dot(d, n); if (fabsf(q) < 0.02f) return SE.a0; arc_v3 p = arc_v3_sub(arc_v3_add(o, arc_v3_scale(d, arc_v3_dot(arc_v3_sub(c, o), n) / q)), c); return k == 0 ? atan2f(p.z, p.y) : k == 1 ? atan2f(p.x, p.z) : atan2f(p.y, p.x); }
static void se_drag_begin(int kind, int axis, arc_v2 m, arc_v3 o, arc_v3 d) {
    int i = se_main(); if (i < 0) return;
    SE.drag = kind; SE.axis = axis; SE.moved = false; SE.from = m; SE.centre = SCN()->a[i].it.pos; free(SE.start); SE.nstart = SE.nsel; SE.start = (arc_scene_item *)arc__xalloc(sizeof(arc_scene_item) * (size_t)SE.nsel);
    for (int k = 0; k < SE.nsel; k++) SE.start[k] = SCN()->a[sc_of_id(SCN(), SE.sel[k])].it;
    SE.a0 = 0; if (kind == SE_AXIS || (kind == SE_GROW && axis < 3)) SE.a0 = se_along(SE.centre, se_axis_dir(axis), o, d); else if (kind == SE_RING) SE.a0 = se_angle(SE.centre, axis, o, d);
    SE.grab = SE.centre; if (kind == SE_FREE && fabsf(d.y) > 1e-3f && (SE.centre.y - o.y) / d.y > 0) SE.grab = arc_v3_add(o, arc_v3_scale(d, (SE.centre.y - o.y) / d.y));
}
static float se_snapped(float v, float to) { return to > 0 ? floorf(v / to + 0.5f) * to : v; }
static void se_drag_on(arc_v2 m, arc_v3 o, arc_v3 d) {
    float dx = m.x - SE.from.x, dy = m.y - SE.from.y; if (!SE.moved) { if (dx * dx + dy * dy < 16) return; if (SE.drag == SE_FREE && (arc_key_down(ARC_KEY_ALT))) { se_mark(0); se_duplicate(arc_v3_make(0, 0, 0)); } else se_mark(0); SE.moved = true; }
    bool snap = SE.snap != arc_key_down(ARC_KEY_CTRL); arc_v3 by = { 0, 0, 0 }; float turn = 0, grow = 1;
    if (SE.drag == SE_AXIS) { arc_v3 a = se_axis_dir(SE.axis); float t = se_along(SE.centre, a, o, d) - SE.a0; if (snap) { float at = SE.axis == 0 ? SE.centre.x : SE.axis == 1 ? SE.centre.y : SE.centre.z; t = se_snapped(at + t, 0.5f) - at; } by = arc_v3_scale(a, arc_clampf(t, -500, 500)); }
    else if (SE.drag == SE_FREE) {
        if (d.y > -0.02f && SE.eye.y > SE.centre.y) return;   /* over the horizon */
        float q = fabsf(d.y) > 1e-3f ? (SE.centre.y - o.y) / d.y : -1; if (q <= 0) return;
        by = arc_v3_sub(arc_v3_add(o, arc_v3_scale(d, arc_minf(q, 600))), SE.grab); by.y = 0; if (snap) { by.x = se_snapped(SE.centre.x + by.x, 0.5f) - SE.centre.x; by.z = se_snapped(SE.centre.z + by.z, 0.5f) - SE.centre.z; }
    } else if (SE.drag == SE_RING) { turn = (se_angle(SE.centre, SE.axis, o, d) - SE.a0) * 180.0f / ARC_PI; if (snap) turn = se_snapped(turn, 15); }
    else if (SE.drag == SE_GROW) { float r = se_reach(SE.centre); grow = SE.axis == 3 ? powf(2, (dx - dy) / (110 * se_ds())) : arc_maxf(0.02f, 1 + (se_along(SE.centre, se_axis_dir(SE.axis), o, d) - SE.a0) / r); if (snap) grow = arc_maxf(0.1f, se_snapped(grow, 0.1f)); }
    for (int k = 0; k < SE.nstart && k < SE.nsel; k++) {
        int i = sc_of_id(SCN(), SE.sel[k]); arc_scene_item s = SE.start[k], it = *arc_scene_at(SCN(), i); it.pos = s.pos; it.turn = s.turn; it.size = s.size; arc_v3 off = arc_v3_sub(s.pos, SE.centre);
        if (SE.drag == SE_FREE) { float h = s.pos.y - se_floor(s.pos, 1.0f); it.pos = arc_v3_add(s.pos, by); it.pos.y = se_floor(arc_v3_make(it.pos.x, arc_maxf(s.pos.y, se_ground(it.pos.x, it.pos.z)), it.pos.z), 1.0f) + h; }
        else if (SE.drag == SE_AXIS) it.pos = arc_v3_add(s.pos, by);
        else if (SE.drag == SE_RING) {
            float a = turn * ARC_PI / 180.0f; if (SE.axis == 1) { it.turn.y += turn; it.pos = arc_v3_add(SE.centre, arc_m4_mul_dir(arc_m4_rotate_y(a), off)); } else if (SE.axis == 0) it.turn.x += turn; else it.turn.z += turn;
        } else if (SE.drag == SE_GROW) { if (SE.axis == 3) { it.size = arc_v3_scale(s.size, grow); if (k < SE.nstart - 1) it.pos = arc_v3_add(SE.centre, arc_v3_scale(off, grow)); } else if (SE.axis == 0) it.size.x *= grow; else if (SE.axis == 1) it.size.y *= grow; else it.size.z *= grow; }
        arc_scene_set_item(SCN(), i, &it);
    }
}
static void se_place(arc_v3 at) { int i = se_put(&SE.pal[SE.placing - 1], at, SE.ghost_yaw); if (i >= 0) { SE.nsel = 0; se_select(SCN()->a[i].it.id, false); SE.last = at; } }
static float se_spacing(void) { int i = se_main(); arc_v3 lo, hi; if (i < 0 || !arc_scene_bounds(SCN(), i, &lo, &hi)) return 1; return arc_maxf(0.4f, arc_maxf(hi.x - lo.x, hi.z - lo.z) * 0.9f); }

bool arc__scene_edit_tick(void) {
    if (!SE.begun) return false;
    if (arc_key_pressed(ARC_KEY_F2) && (SE.d.any_build || arc__dev_keys()) && (!E.begun || arc_key_down(ARC_KEY_SHIFT))) { arc_scene_edit_open(!SE.open); return true; }
    if (!SE.open) return false;
    if (arc__sim_replaying()) return true;   /* the game was held here too */
    float dt = arc_dt(), k = se_ds(); arc_v2 m = arc_mouse(), md = arc_mouse_delta(); bool shift = arc_key_down(ARC_KEY_SHIFT), ctrl = arc_key_down(ARC_KEY_CTRL);
    if (SE.say_t > 0) SE.say_t -= dt;
    SE.eye_was = SE.eye; SE.yaw_was = SE.yaw; SE.pitch_was = SE.pitch;
    if (!arc_key_down(ARC_MOUSE_LEFT)) SE.tag = 0;
    bool typed = SE.edit_on;   /* (the key that ends typing means nothing else) */
    if (!se_panels()) { arc_scene_edit_open(false); return true; }
    bool over = SE.drag == SE_TILE ? U.mouse_over_ui : arc_ui_wants_mouse(), typing = typed || SE.edit_on || U.kb_focus != 0; if (typing) SE.ghost_on = false;
    /* flying */
    if (arc_key_pressed(ARC_MOUSE_RIGHT) && !over && SE.drag == SE_NONE) SE.drag = SE_LOOK;
    if (arc_key_pressed(ARC_MOUSE_MIDDLE) && !over && SE.drag == SE_NONE) SE.drag = SE_PAN;
    if (SE.drag == SE_LOOK) {
        if (!arc_key_down(ARC_MOUSE_RIGHT)) SE.drag = SE_NONE; else { SE.yaw -= md.x * 0.0035f; SE.pitch = arc_clampf(SE.pitch - md.y * 0.0035f, -1.54f, 1.54f); }
        float wh = arc_mouse_wheel(); if (wh != 0) SE.speed = arc_clampf(SE.speed * (wh > 0 ? 1.25f : 0.8f), 0.5f, 200);
    } else if (SE.drag == SE_PAN) {
        if (!arc_key_down(ARC_MOUSE_MIDDLE)) SE.drag = SE_NONE; else { float r = arc_clampf(SE.eye.y - se_ground(SE.eye.x, SE.eye.z), 3, 80) * 0.0016f; arc_v3 rt = arc_v3_make(-cosf(SE.yaw), 0, sinf(SE.yaw)), up = arc_v3_norm(arc_v3_cross(rt, se_fwd())); SE.eye = arc_v3_add(SE.eye, arc_v3_add(arc_v3_scale(rt, -md.x * r), arc_v3_scale(up, md.y * r))); }
    } else if (!over && !SE.placing) { float wh = arc_mouse_wheel(); if (wh != 0) { arc_v3 o, d, at; se_ray(m, &o, &d); float far_ = se_surface(o, d, false, &at) ? arc_v3_dist(o, at) : 20; SE.eye = arc_v3_add(SE.eye, arc_v3_scale(d, arc_clampf(far_ * 0.18f, 0.2f, 40) * wh)); } }
#ifndef __EMSCRIPTEN__
    arc_mouse_capture(SE.drag == SE_LOOK);   /* the pointer stays where it is while you look round */
#endif
    if (!typing && (SE.drag == SE_LOOK || !ctrl)) {
        bool lk = SE.drag == SE_LOOK; float f = (float)((lk && arc_key_down(ARC_KEY_W)) || arc_key_down(ARC_KEY_UP)) - (float)((lk && arc_key_down(ARC_KEY_S)) || arc_key_down(ARC_KEY_DOWN));
        float r = (float)((lk && arc_key_down(ARC_KEY_D)) || arc_key_down(ARC_KEY_RIGHT)) - (float)((lk && arc_key_down(ARC_KEY_A)) || arc_key_down(ARC_KEY_LEFT)), u = lk ? (float)arc_key_down(ARC_KEY_E) - (float)arc_key_down(ARC_KEY_Q) : 0, v = SE.speed * (shift ? 3.5f : 1) * dt;
        SE.eye = arc_v3_add(SE.eye, arc_v3_add(arc_v3_scale(se_fwd(), f * v), arc_v3_make(-cosf(SE.yaw) * r * v, u * v, sinf(SE.yaw) * r * v)));
    }
    /* keys */
    if (typing) { }
    else if (ctrl && SE.drag == SE_NONE) {
        if (arc_key_pressed(ARC_KEY_Z)) { if (shift) se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo); else se_step(SE.undo, &SE.nundo, SE.redo, &SE.nredo); }
        if (arc_key_pressed(ARC_KEY_Y)) se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo);
        if (arc_key_pressed(ARC_KEY_S)) arc_scene_edit_save();
        if (arc_key_pressed(ARC_KEY_D) && SE.nsel) { se_mark(0); se_duplicate(arc_v3_make(1, 0, 0)); se_changed(); }
        if (arc_key_pressed(ARC_KEY_A)) { SE.nsel = 0; for (int i = 0; i < arc_scene_count(SCN()) && SE.nsel < SE_SEL; i++) SE.sel[SE.nsel++] = SCN()->a[i].it.id; }
    } else if (SE.drag == SE_NONE) {
        if (arc_key_pressed(ARC_KEY_W)) SE.tool = SE_MOVE;
        if (arc_key_pressed(ARC_KEY_E)) SE.tool = SE_TURN;
        if (arc_key_pressed(ARC_KEY_R)) SE.tool = SE_SIZE;
        if (arc_key_pressed(ARC_KEY_G)) SE.snap = !SE.snap;
        if (arc_key_pressed(ARC_KEY_F)) se_focus();
        if (arc_key_pressed(ARC_KEY_B)) se_drop_down();
        if (arc_key_pressed(ARC_KEY_H)) SE.panels_off = !SE.panels_off;
        if (arc_key_pressed(ARC_KEY_DELETE) || arc_key_pressed(ARC_KEY_BACKSPACE)) se_delete();
        float turn = (float)arc_key_pressed(ARC_KEY_RBRACKET) - (float)arc_key_pressed(ARC_KEY_LBRACKET);
        if (turn != 0) { if (SE.placing) SE.ghost_yaw += turn * 15; else if (SE.nsel) { se_mark(0); for (int q = 0; q < SE.nsel; q++) { int i = sc_of_id(SCN(), SE.sel[q]); arc_scene_item it = SCN()->a[i].it; it.turn.y += turn * 15; arc_scene_set_item(SCN(), i, &it); } se_changed(); } }
        if (arc_key_pressed(ARC_KEY_ESCAPE)) { if (SE.placing) SE.placing = 0; else SE.nsel = 0; }
    }
    /* the pointer */
    arc_v3 o, d; se_ray(m, &o, &d); arc_v3 at; SE.ghost_on = false;
    if (SE.placing && SE.drag != SE_LOOK && SE.drag != SE_PAN && !over && se_surface(o, d, SE.drag == SE_PAINT, &at)) {
        if (SE.snap != ctrl) { at.x = se_snapped(at.x, 0.5f); at.z = se_snapped(at.z, 0.5f); }
        SE.ghost = at; SE.ghost_on = true; float wh = arc_mouse_wheel(); if (wh != 0) SE.ghost_yaw += wh * 15;
        if (arc_key_pressed(ARC_MOUSE_LEFT) && SE.drag != SE_TILE) { se_mark(0); se_place(at); SE.drag = SE_PAINT; }
        else if (SE.drag == SE_PAINT && arc_key_down(ARC_MOUSE_LEFT)) { float gx = at.x - SE.last.x, gz = at.z - SE.last.z, sp = se_spacing(); if (gx * gx + gz * gz > sp * sp) se_place(at); }
    }
    if (SE.drag == SE_TILE && !arc_key_down(ARC_MOUSE_LEFT)) {   /* pulled from the panel and let go */
        SE.drag = SE_NONE; if (SE.ghost_on) { se_mark(0); se_place(SE.ghost); se_changed(); } SE.placing = 0; SE.ghost_on = false;
    }
    if (SE.drag == SE_PAINT && !arc_key_down(ARC_MOUSE_LEFT)) { SE.drag = SE_NONE; se_changed(); }
    if (!SE.placing && SE.drag == SE_NONE && arc_key_pressed(ARC_MOUSE_LEFT) && !over && !typing) {
        int h = se_handle(m); if (h >= 0) se_drag_begin(SE.tool == SE_MOVE ? SE_AXIS : SE.tool == SE_TURN ? SE_RING : SE_GROW, h, m, o, d);
        else {
            int i = sc_ray(SCN(), o, d, 2000, true, NULL, NULL); arc_v3 g; if (i >= 0 && se_surface(o, d, false, &g)) { arc_v3 lo, hi; arc_hit hh; arc_scene_bounds(SCN(), i, &lo, &hi); if (arc_ray_box(o, d, lo, hi, 2000, &hh) && arc_v3_dist(o, g) + 0.05f < hh.t) i = -1; }   /* behind a hill */
            if (i < 0) { if (!shift) SE.nsel = 0; } else { int id = SCN()->a[i].it.id; if (shift) se_select(id, true); else if (!se_is_sel(id)) se_select(id, false); else { se_select(id, true); se_select(id, true); } if (se_is_sel(id)) se_drag_begin(SE_FREE, 0, m, o, d); }
        }
    } else if (SE.drag >= SE_AXIS && SE.drag <= SE_FREE) { if (arc_key_down(ARC_MOUSE_LEFT)) se_drag_on(m, o, d); else { if (SE.moved) se_changed(); SE.drag = SE_NONE; } }
    (void)k; return true;
}

/* ---- drawing ---- */
void arc__scene_edit_draw_begin(void) { if (!arc_scene_editing()) return; se_make_thumb(); SE.part = 1 - arc__frame_alpha; SE.camo_was = CAMO.on; SE.hud_was = arc_hud_hidden(); if (!CAMO.on) { arc_camera c = se_cam(); arc_set_camera_override(&c); } arc_set_hud_hidden(true); }
void arc__scene_edit_draw_end(void) { if (!arc_scene_editing()) return; SE.part = 0; if (!SE.camo_was) arc_set_camera_override(NULL); arc_set_hud_hidden(SE.hud_was); }
static void se_circle(arc_v3 c, float r, uint32_t rgb) { for (int s = 0; s < 48; s++) arc_draw_line(se_ring(c, 1, r, s), se_ring(c, 1, r, s + 1), rgb); }
void arc__scene_edit_draw(const arc_scene *s) {   /* in the game's draw(), after the scene's own things: what only the editor shows */
    if (!arc_scene_editing() || s != SCN()) return;
    for (int i = 0; i < arc_scene_count(s); i++) {
        sc_item *t = sc_ready(s, i); bool sel = se_is_sel(t->it.id);
        if (t->type == SC_ANIMALS) { if (s->herds_used && sel && SE.drag != SE_NONE && SE.moved) arc_draw_animal((arc_animal_kind)t->sub, 1, t->m, arc_animal_pose(0, 0, 0)); if (sel) { float r = sc_num(sc_field(t, "range", NULL), 0); se_circle(arc_v3_add(t->it.pos, arc_v3_make(0, 0.3f, 0)), r > 0 ? r : 15, 0xFFE060); } }
        else if (t->type == SC_LIGHT && sel) { se_circle(t->it.pos, t->range, t->rgb); if (t->angle > 0) { arc_v3 dir = arc_v3_norm(arc_m4_mul_dir(t->m, arc_v3_make(0, -1, 0))); arc_draw_line(t->it.pos, arc_v3_add(t->it.pos, arc_v3_scale(dir, t->range)), t->rgb); } }
        else if (t->type == SC_OWN) { const arc_scene_kind *k = se_kind(t->it.kind); if (k && k->model) { arc_mesh ms = sc_mesh_of(SCN(), k->model, SC_MODEL, 0, t); if (ms.id) arc_draw_mesh(ms, t->m, 0xFFFFFF); } }
    }
    if (SE.ghost_on && SE.placing && SE.drag != SE_PAINT) {
        const se_entry *e = &SE.pal[SE.placing - 1]; arc_m4 at = arc_m4_mul(arc_m4_translate(SE.ghost), arc_m4_rotate_y(SE.ghost_yaw * ARC_PI / 180.0f)); arc_mesh ms = se_entry_mesh(e, &at);
        if (e->group == SE_G_ANIMALS) arc_draw_animal((arc_animal_kind)e->sub, 1, at, arc_animal_pose(0, 0, 0));
        if (ms.id) arc_draw_mesh(ms, at, 0xFFFFFF);
    }
}
static void se_line(arc_v3 a, arc_v3 b, float w, uint32_t rgb) { arc_v2 p, q; if (se_to_screen(a, &p) && se_to_screen(b, &q)) arc_draw_line2d(p.x, p.y, q.x, q.y, w * se_ds(), rgb); }
static void se_box(const sc_item *t, uint32_t rgb, float w) { arc_v3 c[8]; sc_corners(t, c); for (int a = 0; a < 8; a++) for (int b = 1; b < 8; b <<= 1) if (!(a & b)) se_line(c[a], c[a | b], w, rgb); }
void arc__scene_edit_render(void) {
    if (!arc_scene_editing()) return;
    SE.part = 1 - arc__frame_alpha;
    arc_blend bl = arc_get_blend(); arc_set_blend(ARC_BLEND_ALPHA); float k = se_ds(); arc_v2 p; static const uint32_t C[4] = { 0xFF5050, 0x60E060, 0x5090FF, 0xFFE060 };
    for (int i = 0; i < arc_scene_count(SCN()); i++) {   /* things without a body get a mark and their name */
        sc_item *t = sc_ready(SCN(), i); if (t->mesh.id || !se_to_screen(t->it.pos, &p)) continue;
        const arc_scene_kind *own = se_kind(t->it.kind); if (own && own->model) continue;
        uint32_t c = t->type == SC_ANIMALS ? 0xF0D8A0 : t->type == SC_LIGHT ? t->rgb : own && own->rgb ? own->rgb : 0xFF60FF; float r = 11 * k; bool sel = se_is_sel(t->it.id); if (arc__scene_edit_hides(SCN(), t->it.id)) continue;
        char nm[64]; se_name_of(i, nm, sizeof nm, false); bool word = t->type != SC_LIGHT || *t->it.name; float w = word ? arc_font_width(SI.font, 12 * k / ARC__EDFONT_SIZE, 0, nm) + 6 * k : 0;
        arc_draw_rect(p.x - r, p.y - r, 2 * r + w, 2 * r, sel ? 0xE02F5FBFu : 0xC01E2126u); se_icon_now(se_icon_of(t->type, t->angle > 0 && t->type == SC_LIGHT), p.x, p.y, 14, 1.5f, 0xFF000000u | c); if (word) se_text_now(p.x + r, p.y - 6 * k, 12, 0xFFE4E7ECu, nm);
    }
    for (int q = 0; q < SE.nsel; q++) { sc_item *t = sc_ready(SCN(), sc_of_id(SCN(), SE.sel[q])); if (t && !arc__scene_edit_hides(SCN(), t->it.id)) se_box(t, q == SE.nsel - 1 ? 0xFFE060 : 0xC09030, q == SE.nsel - 1 ? 2.0f : 1.0f); }
    int i = se_main(); if (i >= 0 && !SE.placing && SE.drag != SE_FREE) {
        arc_v3 c = SCN()->a[i].it.pos; float r = se_reach(c); int hot = SE.drag >= SE_AXIS && SE.drag <= SE_GROW ? SE.axis : SE.drag == SE_NONE ? se_handle(arc_mouse()) : -1;
        for (int x = 0; x < 3; x++) {
            uint32_t rgb = hot == x ? 0xFFFFFF : C[x]; float w = hot == x ? 5.0f : 3.5f;
            if (SE.tool == SE_TURN) { for (int s = 0; s < 48; s++) se_line(se_ring(c, x, r, s), se_ring(c, x, r, s + 1), w, rgb); continue; }
            arc_v3 a = se_axis_dir(x), e = arc_v3_add(c, arc_v3_scale(a, r)); se_line(c, e, w, rgb);
            if (SE.tool == SE_SIZE) { if (se_to_screen(e, &p)) arc_draw_rect(p.x - 6 * k, p.y - 6 * k, 12 * k, 12 * k, 0xFF000000u | rgb); }
            else { arc_v3 s1 = arc_v3_norm(arc_v3_cross(a, se_fwd())); for (int s = -1; s <= 1; s += 2) se_line(e, arc_v3_add(arc_v3_add(c, arc_v3_scale(a, r * 0.84f)), arc_v3_scale(s1, (float)s * r * 0.07f)), w, rgb); }
        }
        if (SE.tool == SE_SIZE && se_to_screen(c, &p)) arc_draw_rect(p.x - 8 * k, p.y - 8 * k, 16 * k, 16 * k, 0xFF000000u | (hot == 3 ? 0xFFFFFF : C[3]));
    }
    if (SE.say_t > 0 && SI.font.id) { float w = arc_font_width(SI.font, 13 * k / ARC__EDFONT_SIZE, 0, SE.say), x = ((SI.lx + SI.rx) - w) * 0.5f, y = SI.bottom - 44 * k; arc_draw_rect(x - 14 * k, y, w + 28 * k, 30 * k, 0xF01E2126u); arc_draw_rect(x - 14 * k, y, 3 * k, 30 * k, SE_ACCENT); se_text_now(x, y + 8 * k, 13, 0xFFE4E7ECu, SE.say); }
    arc_set_blend(bl); SE.part = 0;
}

/* ---- saved states hold only whether it was open (0.8.1 rewinds run ticks again: the game must stand still in the same ones) ---- */
size_t arc__scene_edit_state(arc_writer *w) { uint32_t m = ARC__SCENE_EDIT_MAGIC; if (arc_scene_editing()) arc_write(w, &m, 4); return w->len; }
bool arc__scene_edit_state_read(arc_reader *r, bool commit) {
    uint32_t m = 0; bool on = false; if (r->size - r->pos >= 4 && r->pos < r->size) { memcpy(&m, r->data + r->pos, 4); if (m == ARC__SCENE_EDIT_MAGIC) { on = true; r->pos += 4; } }
    if (commit && SE.begun && SE.open != on) { SE.open = on; SE.drag = SE_NONE; SE.placing = 0; SE.edit_on = false; if (on && !SE.npal) se_palette(); }
    return true;
}

/* ---- agents ---- */
bool arc__scene_edit_begun(void) { return SE.begun; }
void arc__scene_edit_dump_json(arc_json *j) {
    if (!SE.begun) return;
    arc_json_obj_k(j, "scene"); arc_json_bool_k(j, "open", SE.open); arc_json_str_k(j, "file", SE.path); arc_json_int_k(j, "items", arc_scene_count(SCN())); arc_json_bool_k(j, "dirty", se_dirty());
    arc_json_int_k(j, "undo", SE.nundo); arc_json_int_k(j, "redo", SE.nredo); arc_json_str_k(j, "tool", se_tools[SE.tool]); arc_json_bool_k(j, "snap", SE.snap); arc_json_str_k(j, "placing", SE.placing ? SE.pal[SE.placing - 1].label : ""); arc_json_int_k(j, "models", 0 + (SE.npal ? arc__scene_edit_models() : 0));
    arc_json_num_k(j, "eye_x", SE.eye.x); arc_json_num_k(j, "eye_y", SE.eye.y); arc_json_num_k(j, "eye_z", SE.eye.z); arc_json_int_k(j, "selected", SE.nsel);
    int i = se_main(); if (i >= 0) {
        const arc_scene_item *t = arc_scene_at(SCN(), i); arc_json_obj_k(j, "item"); arc_json_int_k(j, "i", i); arc_json_str_k(j, "kind", t->kind); arc_json_str_k(j, "name", t->name);
        arc_json_num_k(j, "x", t->pos.x); arc_json_num_k(j, "y", t->pos.y); arc_json_num_k(j, "z", t->pos.z); arc_json_num_k(j, "pitch", t->turn.x); arc_json_num_k(j, "yaw", t->turn.y); arc_json_num_k(j, "roll", t->turn.z);
        arc_json_num_k(j, "size_x", t->size.x); arc_json_num_k(j, "size_y", t->size.y); arc_json_num_k(j, "size_z", t->size.z); arc_json_obj_k(j, "fields");
        for (int k = 0; k < arc_scene_field_count(SCN(), i); k++) { const char *key = arc_scene_field_key(SCN(), i, k); arc_json_str_k(j, key, arc_scene_field(SCN(), i, key, "")); }
        arc_json_end(j); arc_json_end(j);
    }
    arc_json_end(j);
}
int arc__scene_edit_models(void) { int n = 0; for (int i = 0; i < SE.npal; i++) n += SE.pal[i].group == SE_G_MODELS; return n; }
static int se_which(const char *v) { char *e = NULL; long n = strtol(v, &e, 10); if (e != v && !*e) return n >= 0 && n < arc_scene_count(SCN()) ? (int)n : -1; return arc_scene_find(SCN(), v); }
void arc__scene_edit_command(int argc, const char **argv) {
    const char *sub = argc > 1 ? argv[1] : "";
#define SE_OUT(...) do { printf(__VA_ARGS__); fflush(stdout); return; } while (0)
    if (!strcmp(sub, "open") || !strcmp(sub, "close")) { arc_scene_edit_open(sub[0] == 'o'); SE_OUT("ARC ok scene %s\n", SE.open ? "open" : "close"); }
    if (!*sub || !strcmp(sub, "list")) { size_t n; char *t = sc_text(SCN(), false, &n); int i = -1; for (char *l = t ? strtok(t, "\n") : NULL; l; l = strtok(NULL, "\n")) { char *eq = strstr(l, " at="); if (eq) printf("ARC scene %d %s\n", ++i, l); else if (strncmp(l, "arcscene", 8)) printf("ARC scene - %s\n", l); } free(t); SE_OUT("ARC ok scene list %d\n", arc_scene_count(SCN())); }
    if (!strcmp(sub, "add") && argc >= 6) {
        se_mark(0); int i = arc_scene_add(SCN(), argv[2], arc_v3_make((float)atof(argv[3]), 0, (float)atof(argv[5]))); if (i < 0) SE_OUT("ARC error scene add: a kind is a word\n");
        int n; const arc_editor_field *f = se_fields(argv[2], &n); if (sc_name_in(argv[2], sc_kind_names, SC_OWN, SC_OWN) == SC_OWN) se_defaults(i, f, n);
        for (int k = 6; k < argc; k++) { char b[300]; snprintf(b, sizeof b, "%s", argv[k]); char *eq = strchr(b, '='); if (!eq) { printf("ARC error scene add: %s is not name=value\n", argv[k]); continue; } *eq = 0; if (!se_set_key(i, b, eq + 1)) printf("ARC error scene add: %s\n", argv[k]); }
        arc_v3 p = SCN()->a[i].it.pos; if (!strcmp(argv[4], "ground")) { p.y = 1000; SE.nsel = 0; p.y = se_floor(p, 0) + se_lift(i); } else p.y = (float)atof(argv[4]); se_set_pos(i, p);
        SE.nsel = 0; se_select(SCN()->a[i].it.id, false); se_changed(); SE_OUT("ARC ok scene add %d\n", i);
    }
    if (!strcmp(sub, "set") && argc >= 5) {
        int i = se_which(argv[2]); if (i < 0 && strcmp(argv[2], "scene")) SE_OUT("ARC error scene set: no thing %s\n", argv[2]);
        se_mark(0); bool ok = true; if (i < 0) arc_scene_set(SCN(), argv[3], *argv[4] ? argv[4] : NULL); else ok = se_set_key(i, argv[3], argv[4]);
        se_changed(); SE_OUT(ok ? "ARC ok scene set\n" : "ARC error scene set: %s cannot be %s\n", argv[3], argv[4]);
    }
    if (!strcmp(sub, "select")) { SE.nsel = 0; for (int k = 2; k < argc; k++) { int i = se_which(argv[k]); if (i >= 0) se_select(SCN()->a[i].it.id, true); } SE_OUT("ARC ok scene select %d\n", SE.nsel); }
    if (!strcmp(sub, "remove") || !strcmp(sub, "copy") || !strcmp(sub, "drop") || !strcmp(sub, "focus")) {
        if (argc > 2) { SE.nsel = 0; int i = se_which(argv[2]); if (i >= 0) se_select(SCN()->a[i].it.id, false); }
        if (!SE.nsel) SE_OUT("ARC error scene %s: nothing selected\n", sub);
        if (sub[0] == 'r') se_delete(); else if (sub[0] == 'c') { se_mark(0); se_duplicate(arc_v3_make(1, 0, 0)); se_changed(); } else if (sub[0] == 'd') se_drop_down(); else se_focus();
        SE_OUT("ARC ok scene %s %d\n", sub, arc_scene_count(SCN()));
    }
    if (!strcmp(sub, "undo")) { bool r = se_step(SE.undo, &SE.nundo, SE.redo, &SE.nredo); SE_OUT(r ? "ARC ok scene undo\n" : "ARC error scene: nothing to undo\n"); }
    if (!strcmp(sub, "redo")) { bool r = se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo); SE_OUT(r ? "ARC ok scene redo\n" : "ARC error scene: nothing to redo\n"); }
    if (!strcmp(sub, "save")) { if (argc > 2) snprintf(SE.path, sizeof SE.path, "%s", argv[2]); arc_scene_edit_save(); return; }
    if (!strcmp(sub, "load")) { bool r = arc_scene_reload(SCN()); SE_OUT(r ? "ARC ok scene load\n" : "ARC error scene load %s\n", arc_scene_error()); }
    if (!strcmp(sub, "tool") && argc > 2) { int t = sc_name_in(argv[2], se_tools, SE_TOOLS, -1); if (t >= 0) SE.tool = t; SE_OUT(t >= 0 ? "ARC ok scene tool\n" : "ARC error scene tool: move, turn or size\n"); }
    if (!strcmp(sub, "place") && argc > 2) { SE.placing = 0; for (int i = 0; i < SE.npal && !SE.placing; i++) if (!strcmp(SE.pal[i].label, argv[2])) { SE.placing = i + 1; SE.group = SE.pal[i].group; SE.nsel = 0; } SE_OUT(SE.placing || !strcmp(argv[2], "off") ? "ARC ok scene place %s\n" : "ARC error scene place: nothing called %s (is the editor open?)\n", argv[2]); }
    if (!strcmp(sub, "camera") && argc >= 7) { SE.eye = arc_v3_make((float)atof(argv[2]), (float)atof(argv[3]), (float)atof(argv[4])); SE.yaw = (float)atof(argv[5]) * ARC_PI / 180.0f; SE.pitch = arc_clampf((float)atof(argv[6]) * ARC_PI / 180.0f, -1.54f, 1.54f); SE.cam_set = true; SE_OUT("ARC ok scene camera\n"); }
    SE_OUT("ARC error scene: open | close | list | add KIND X Y|ground Z [name=value ...] | set N NAME VALUE | set scene NAME VALUE | select N ... | remove [N] | copy [N] | drop [N] | focus [N] | undo | redo | save [FILE] | load | tool move|turn|size | place LABEL|off | camera X Y Z YAW PITCH (N: a number or a name)\n");
#undef SE_OUT
}

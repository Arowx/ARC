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
enum { SE_NONE, SE_AXIS, SE_PLANE, SE_RING, SE_GROW, SE_FREE, SE_PAINT, SE_LOOK, SE_PAN, SE_TILE, SE_ORBIT, SE_BAND };   /* AXIS .. FREE move what is selected */
static const float SE_METRES[6] = { 0.1f, 0.25f, 0.5f, 1, 2, 5 }, SE_DEGREES[5] = { 5, 15, 30, 45, 90 };
enum { SE_G_MODELS, SE_G_PLANTS, SE_G_SHAPES, SE_G_LIGHTS, SE_G_ANIMALS, SE_G_OWN, SE_GROUPS };
static const char *const se_groups[SE_GROUPS] = { "Models", "Plants", "Shapes", "Lights", "Animals", "Game" };
static const char *const se_tools[SE_TOOLS] = { "move", "turn", "size" };
typedef struct { int group; char label[48], kind[24], file[200]; int sub; } se_entry;
static struct {
    bool begun, open, snap, vary, panels_off, local, tilt, copying, again, erased;   /* local: handles turn with the thing; tilt: things lean with the slope; copying: the drag takes a copy along; again: the click was on what was selected already */
    int metres, degrees, hover; float brush, many;      /* steps for snapping; the id under the pointer; the brush: metres across the middle (0 = off), things on 10 x 10 m */
    arc_v3 basis[3], normal, pivot, arm, ghost_turn; arc_v2 clicked; char tell[48];
    arc_scene_edit_desc d; arc_scene_kind kinds[64]; arc_editor_field settings[32]; char path[260];
    se_entry pal[SE_PALETTE]; int npal, group, placing;                    /* placing: palette entry + 1 */
    int sel[SE_SEL], nsel, tool;
    char *undo[SE_UNDO], *redo[SE_UNDO]; int nundo, nredo; uint32_t saved, tag;
    arc_v3 eye, eye_was; float yaw, pitch, speed, yaw_was, pitch_was, part;   /* part: of the way from the last tick to this one, while drawing */
     arc_camera base; bool cam_set, was_captured, camo_was, hud_was;
    int drag, axis; bool moved; arc_v2 from; arc_v3 grab, centre, last; float a0; arc_scene_item *start; int nstart; float ghost_yaw; arc_v3 ghost; bool ghost_on;
    char edit[256]; bool edit_on; float scroll, iscroll;
    char say[160]; float say_t; uint32_t rng;
    arc_scene_live lives[16]; int nlive, live, live_hover, live_back; arc_v3 live_from, live_was;   /* the game's own things: selected and hovered + 1; live_back: the one CTRL+Z puts back to live_was, + 1 */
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
static int se_live(void) { return SE.nsel ? -1 : SE.live - 1; }   /* one of the game's own things is selected: which, -1 */
static arc_v3 se_live_at(int i) { return SE.lives[i].where(SE.d.user); }
static void se_live_put(int i, arc_v3 p) { SE.lives[i].put(p, SE.d.user); }
static void se_live_keep(int i, arc_v3 was) { SE.live_back = i + 1; SE.live_was = was; }
static bool se_is_sel(int id) { for (int i = 0; i < SE.nsel; i++) if (SE.sel[i] == id) return true; return false; }
static void se_select(int id, bool add) {
    SE.live = 0; if (!add) SE.nsel = 0;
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
    for (int i = 0; d->live && i < d->live_count && SE.nlive < 16; i++) if (d->live[i].name && d->live[i].where && d->live[i].put) SE.lives[SE.nlive++] = d->live[i];
    snprintf(SE.path, sizeof SE.path, "%s", d->path ? d->path : arc_scene_path(d->scene)); SE.speed = 10; SE.rng = 7; SE.vary = true; SE.metres = 2; SE.degrees = 1; SE.many = 12; SE.saved = se_now();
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
static arc_v3 se_ground_up(float x, float z) { const float e = 0.4f; return arc_v3_norm(arc_v3_make(se_ground(x - e, z) - se_ground(x + e, z), 2 * e, se_ground(x, z - e) - se_ground(x, z + e))); }
/* pitch, yaw, roll of a turn: R = Ry Rx Rz, as sc_ready builds it */
static arc_v3 se_angles(arc_m4 r) {
    float s = arc_clampf(-r.m[9], -1, 1); const float d = 180.0f / ARC_PI; if (fabsf(s) > 0.9999f) return arc_v3_make(s > 0 ? 90.0f : -90.0f, atan2f(-r.m[2], r.m[0]) * d, 0);
    return arc_v3_make(asinf(s) * d, atan2f(r.m[8], r.m[10]) * d, atan2f(r.m[1], r.m[5]) * d);
}
static arc_m4 se_turning(arc_v3 t) { const float d = ARC_PI / 180.0f; return arc_m4_chain(3, arc_m4_rotate_y(t.y * d), arc_m4_rotate_x(t.x * d), arc_m4_rotate_z(t.z * d)); }
static arc_v3 se_leaning(arc_v3 up, float yaw) { return up.y > 0.9999f ? arc_v3_make(0, yaw, 0) : se_angles(arc_m4_mul(arc_m4_from_quat(arc_quat_from_to(arc_v3_make(0, 1, 0), up)), arc_m4_rotate_y(yaw * ARC_PI / 180.0f))); }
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
    if (ok) { *at = arc_v3_add(o, arc_v3_scale(d, best)); SE.normal = h.hit && best >= h.t ? arc_v3_norm(h.normal) : SE.d.ground || SE.d.terrain.id ? se_ground_up(at->x, at->z) : arc_v3_make(0, 1, 0); }   /* (and which way is up there) */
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
static int se_put(const se_entry *e, arc_v3 at, arc_v3 turn) {   /* a thing of the palette on the ground at `at` */
    int i = arc_scene_add(SCN(), e->kind, at); if (i < 0) return -1;
    if (e->group == SE_G_MODELS) arc_scene_set_field(SCN(), i, "file", e->file);
    else if (e->group == SE_G_LIGHTS) { if (e->sub) { arc_scene_set_field(SCN(), i, "angle", "60"); arc_scene_set_field(SCN(), i, "range", "12"); } }
    else if (e->group == SE_G_OWN) se_defaults(i, SE.kinds[e->sub].fields, SE.kinds[e->sub].field_count);
    else arc_scene_set_field(SCN(), i, "type", e->label);
    arc_scene_item it = *arc_scene_at(SCN(), i); it.turn = turn;
    if (e->group == SE_G_PLANTS && SE.vary) { char b[16]; float z = 0.82f + 0.36f * se_rnd(); it.size = arc_v3_make(z, z, z); it.turn.y = floorf(se_rnd() * 360); if (SE.tilt) it.turn = se_leaning(SE.normal, it.turn.y); snprintf(b, sizeof b, "%d", 1 + (int)(se_rnd() * 3)); arc_scene_set_field(SCN(), i, "seed", b); }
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
static void se_live_drop(int i, arc_v3 at) { se_live_keep(i, se_live_at(i)); at.y += SE.lives[i].radius; se_live_put(i, at); }   /* its foot there */
static void se_drop_down(void) {
    int l = se_live(); if (l >= 0) { arc_v3 p = se_live_at(l); p.y = se_floor(p, SE.lives[l].radius * 0.5f); se_live_drop(l, p); }
    if (!SE.nsel) return;
    se_mark(0); for (int k = 0; k < SE.nsel; k++) { int i = sc_of_id(SCN(), SE.sel[k]); arc_v3 p = SCN()->a[i].it.pos; p.y = se_floor(p, 1.0f) + se_lift(i); se_set_pos(i, p); if (SE.tilt) { arc_scene_item it = SCN()->a[i].it; it.turn = se_leaning(SE.normal, it.turn.y); arc_scene_set_item(SCN(), i, &it); } } se_changed(); }
static bool se_sel_box(arc_v3 *lo, arc_v3 *hi) {
    int l = se_live(); if (l >= 0) { arc_v3 p = se_live_at(l), r = arc_v3_make(SE.lives[l].radius, SE.lives[l].radius, SE.lives[l].radius); *lo = arc_v3_sub(p, r); *hi = arc_v3_add(p, r); return true; }
    int i = se_main(); return i >= 0 && arc_scene_bounds(SCN(), i, lo, hi);
}
static void se_focus(void) {
    arc_v3 lo, hi; if (!se_sel_box(&lo, &hi)) return;
    arc_v3 mid = arc_v3_scale(arc_v3_add(lo, hi), 0.5f); float r = arc_maxf(1, arc_v3_dist(lo, hi) * 0.5f); if (SE.pitch > -0.2f) SE.pitch = -0.35f; SE.eye = arc_v3_sub(mid, arc_v3_scale(se_fwd(), r * 2.6f));
}

#include "arc_sceneui.c"

/* ---- the handles: arrows and squares, rings or boxes at the last thing selected. 0..2 an axis, 3 the middle, 4..6 the square across axis 0..2 ---- */
static arc_v3 se_unit(int k) { return arc_v3_make(k == 0 ? 1.0f : 0.0f, k == 1 ? 1.0f : 0.0f, k == 2 ? 1.0f : 0.0f); }
static int se_tool(void) { return se_live() >= 0 ? SE_MOVE : SE.tool; }
static bool se_anchor(arc_v3 *c) { int l = se_live(), i = se_main(); if (l >= 0) *c = se_live_at(l); else if (i >= 0) *c = SCN()->a[i].it.pos; return l >= 0 || i >= 0; }   /* where the handles are */
static bool se_dragging(void) { return SE.drag >= SE_AXIS && SE.drag <= SE_FREE; }
static arc_v3 se_axis_dir(int k) {   /* the world's, or the thing's own; held still while dragging */
    if (se_dragging()) return SE.basis[k];
    int i = se_main(); return i < 0 || !(SE.local || SE.tool == SE_SIZE) ? se_unit(k) : arc_v3_norm(arc_m4_mul_dir(se_turning(SCN()->a[i].it.turn), se_unit(k)));
}
static float se_reach(arc_v3 c) { arc_camera m = se_cam(); return arc_maxf(0.05f, arc_v3_dot(arc_v3_sub(c, m.eye), se_fwd())) * tanf(SE.base.fov_y * 0.5f) * 0.26f; }
static arc_v3 se_ring(arc_v3 c, int k, float r, int s) { float a = (float)s * ARC_PI / 24.0f; return arc_v3_add(c, arc_v3_add(arc_v3_scale(se_axis_dir((k + 1) % 3), cosf(a) * r), arc_v3_scale(se_axis_dir((k + 2) % 3), sinf(a) * r))); }
static bool se_behind(arc_v3 c, arc_v3 p, float r) { return arc_v3_dot(arc_v3_sub(p, c), arc_v3_norm(arc_v3_sub(c, SE.eye))) > 0.12f * r; }   /* the far side of a ring */
static float se_edge_on(arc_v3 c, int k) { return fabsf(arc_v3_dot(se_axis_dir(k), arc_v3_norm(arc_v3_sub(c, SE.eye)))); }   /* 1: the axis points at the eye */
static arc_v3 se_square(arc_v3 c, int k, float r, int corner) { float u = corner == 0 || corner == 3 ? 0.2f : 0.42f, v = corner < 2 ? 0.2f : 0.42f; return arc_v3_add(c, arc_v3_add(arc_v3_scale(se_axis_dir((k + 1) % 3), u * r), arc_v3_scale(se_axis_dir((k + 2) % 3), v * r))); }
static float se_seg_dist(arc_v2 p, arc_v2 a, arc_v2 b) { float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy, t = l > 0 ? arc_clampf(((p.x - a.x) * dx + (p.y - a.y) * dy) / l, 0, 1) : 0, ex = p.x - a.x - dx * t, ey = p.y - a.y - dy * t; return sqrtf(ex * ex + ey * ey); }
static int se_handle(arc_v2 m) {   /* the one under the pointer, -1 */
    arc_v3 c; if (!se_anchor(&c)) return -1;
    int tool = se_tool(); float r = se_reach(c), best = 9 * se_ds(), k = se_ds(); int hit = -1; arc_v2 a, b; if (!se_to_screen(c, &a)) return -1;
    if (tool == SE_SIZE && fabsf(m.x - a.x) < 9 * k && fabsf(m.y - a.y) < 9 * k) return 3;
    for (int x = 0; x < 3; x++) {
        if (tool == SE_TURN) { for (int s = 0; s < 48; s++) { arc_v3 p = se_ring(c, x, r, s); if (!se_behind(c, p, r) && se_to_screen(p, &a) && se_to_screen(se_ring(c, x, r, s + 1), &b)) { float d = se_seg_dist(m, a, b); if (d < best) { best = d; hit = x; } } } continue; }
        if (se_edge_on(c, x) < 0.985f && se_to_screen(arc_v3_add(c, arc_v3_scale(se_axis_dir(x), r * 0.15f)), &a) && se_to_screen(arc_v3_add(c, arc_v3_scale(se_axis_dir(x), r)), &b)) { float d = se_seg_dist(m, a, b); if (d < best) { best = d; hit = x; } }
        if (tool != SE_MOVE || se_edge_on(c, x) < 0.15f) continue;
        arc_v2 q[4]; bool in = true, side = false; for (int n = 0; n < 4; n++) in = in && se_to_screen(se_square(c, x, r, n), &q[n]);
        for (int n = 0; n < 4 && in; n++) { arc_v2 p = q[n], z = q[(n + 1) & 3]; bool sd = (z.x - p.x) * (m.y - p.y) - (z.y - p.y) * (m.x - p.x) > 0; if (!n) side = sd; else if (sd != side) in = false; }
        if (in) { best = 0; hit = 4 + x; }
    }
    return hit;
}
static float se_along(arc_v3 c, arc_v3 a, arc_v3 o, arc_v3 d) { arc_v3 w = arc_v3_sub(o, c); float b = arc_v3_dot(a, d), e = 1 - b * b; return e < 1e-4f ? 0 : (arc_v3_dot(a, w) - b * arc_v3_dot(d, w)) / e; }   /* how far along the axis the pointer is */
static bool se_across(arc_v3 c, arc_v3 n, arc_v3 o, arc_v3 d, arc_v3 *p) { float q = arc_v3_dot(d, n), t = fabsf(q) < 0.02f ? -1 : arc_v3_dot(arc_v3_sub(c, o), n) / q; if (t <= 0 || t > 2000) return false; *p = arc_v3_add(o, arc_v3_scale(d, t)); return true; }
static float se_angle(arc_v3 c, int k, arc_v3 o, arc_v3 d, float otherwise) { arc_v3 p; if (!se_across(c, se_axis_dir(k), o, d, &p)) return otherwise; p = arc_v3_sub(p, c); return atan2f(arc_v3_dot(p, se_axis_dir((k + 2) % 3)), arc_v3_dot(p, se_axis_dir((k + 1) % 3))); }
static void se_drag_begin(int handle, bool body, arc_v2 m, arc_v3 o, arc_v3 d) {
    int l = se_live(); arc_v3 c; if (!se_anchor(&c)) return;
    for (int k = 0; k < 3; k++) SE.basis[k] = se_axis_dir(k);
    SE.drag = body ? SE_FREE : handle >= 4 ? SE_PLANE : se_tool() == SE_MOVE ? SE_AXIS : SE.tool == SE_TURN ? SE_RING : SE_GROW; SE.axis = handle >= 4 ? handle - 4 : handle; SE.moved = false; SE.from = m; SE.tell[0] = 0; SE.copying = !body && l < 0 && arc_key_down(ARC_KEY_ALT);
    SE.centre = SE.live_from = c; free(SE.start); SE.nstart = SE.nsel; SE.start = (arc_scene_item *)arc__xalloc(sizeof(arc_scene_item) * (size_t)(SE.nsel + 1));
    for (int k = 0; k < SE.nsel; k++) SE.start[k] = SCN()->a[sc_of_id(SCN(), SE.sel[k])].it;
    SE.a0 = 0; SE.grab = SE.centre; arc_v3 p;
    if (SE.drag == SE_AXIS || (SE.drag == SE_GROW && SE.axis < 3)) SE.a0 = se_along(SE.centre, SE.basis[SE.axis], o, d); else if (SE.drag == SE_RING) SE.a0 = se_angle(SE.centre, SE.axis, o, d, 0);
    else if ((SE.drag == SE_FREE || SE.drag == SE_PLANE) && se_across(SE.centre, SE.drag == SE_FREE ? se_unit(1) : SE.basis[SE.axis], o, d, &p)) SE.grab = p;
}
static void se_drag_drop(void) {   /* ESC or the other button: as it was */
    int l = se_live(); if (l >= 0) { if (SE.moved) se_live_put(l, SE.live_from); }
    else if (SE.moved && SE.nundo > 0) { char *t = SE.undo[--SE.nundo]; sc_replace(SCN(), t, strlen(t), "undo"); free(t); SE.nsel = 0; for (int k = 0; k < SE.nstart; k++) SE.sel[SE.nsel++] = SE.start[k].id; se_prune(); se_changed(); }
    SE.drag = SE_NONE; SE.tell[0] = 0;
}
static float se_snapped(float v, float to) { return to > 0 ? floorf(v / to + 0.5f) * to : v; }
static void se_drag_on(arc_v2 m, arc_v3 o, arc_v3 d) {
    float dx = m.x - SE.from.x, dy = m.y - SE.from.y; if (!SE.moved) { if (dx * dx + dy * dy < 16) return; if (se_live() >= 0) se_live_keep(se_live(), SE.live_from); else se_mark(0); if (SE.copying) se_duplicate(arc_v3_make(0, 0, 0)); SE.moved = true; }
    bool snap = SE.snap != arc_key_down(ARC_KEY_CTRL); arc_v3 by = { 0, 0, 0 }, p; float turn = 0, grow = 1, step = snap ? SE_METRES[SE.metres] : 0; const char *W = "xyz";
    if (SE.drag == SE_AXIS) {
        arc_v3 a = SE.basis[SE.axis]; float t = se_along(SE.centre, a, o, d) - SE.a0; if (snap) { float at = SE.local ? 0 : SE.axis == 0 ? SE.centre.x : SE.axis == 1 ? SE.centre.y : SE.centre.z; t = se_snapped(at + t, step) - at; }
        t = arc_clampf(t, -500, 500); by = arc_v3_scale(a, t); snprintf(SE.tell, sizeof SE.tell, "%c %+.2f m", W[SE.axis], (double)t);
    } else if (SE.drag == SE_PLANE || SE.drag == SE_FREE) {
        bool body = SE.drag == SE_FREE; if (body && se_live() >= 0) p = SE.grab; else if (!se_across(SE.centre, body ? se_unit(1) : SE.basis[SE.axis], o, d, &p) || arc_v3_dist(o, p) > 900) return;   /* over the horizon */
        by = arc_v3_sub(p, SE.grab); if (body) by.y = 0;
        if (snap && (body || !SE.local)) { arc_v3 to = arc_v3_add(SE.centre, by); if (body || SE.axis != 0) by.x = se_snapped(to.x, step) - SE.centre.x; if (!body && SE.axis != 1) by.y = se_snapped(to.y, step) - SE.centre.y; if (body || SE.axis != 2) by.z = se_snapped(to.z, step) - SE.centre.z; }
        else if (snap) { arc_v3 u = SE.basis[(SE.axis + 1) % 3], v = SE.basis[(SE.axis + 2) % 3]; by = arc_v3_add(arc_v3_scale(u, se_snapped(arc_v3_dot(by, u), step)), arc_v3_scale(v, se_snapped(arc_v3_dot(by, v), step))); }
        snprintf(SE.tell, sizeof SE.tell, "%.2f m", (double)arc_v3_len(by));
    } else if (SE.drag == SE_RING) { turn = arc_wrap_angle(se_angle(SE.centre, SE.axis, o, d, SE.a0) - SE.a0) * 180.0f / ARC_PI; if (snap) turn = se_snapped(turn, SE_DEGREES[SE.degrees]); snprintf(SE.tell, sizeof SE.tell, "%+.1f\xC2\xB0", (double)turn); }
    else { grow = SE.axis == 3 ? powf(2, (dx - dy) / (110 * se_ds())) : arc_maxf(0.02f, 1 + (se_along(SE.centre, SE.basis[SE.axis], o, d) - SE.a0) / se_reach(SE.centre)); if (snap) grow = arc_maxf(0.1f, se_snapped(grow, 0.1f)); snprintf(SE.tell, sizeof SE.tell, "x %.2f", (double)grow); }
    int l = se_live(); if (l >= 0) {
        arc_v3 to = arc_v3_add(SE.centre, by); if (SE.drag == SE_FREE) { if (!se_surface(o, d, false, &to)) return; if (snap) { to.x = se_snapped(to.x, step); to.z = se_snapped(to.z, step); } to.y += SE.lives[l].radius; snprintf(SE.tell, sizeof SE.tell, "%.2f m", (double)arc_v3_dist(to, SE.centre)); }   /* onto whatever the pointer is on */
        se_live_put(l, to); return;
    }
    arc_m4 q = arc_m4_rotate(SE.basis[SE.axis % 3], turn * ARC_PI / 180.0f);
    for (int k = 0; k < SE.nstart && k < SE.nsel; k++) {
        int i = sc_of_id(SCN(), SE.sel[k]); arc_scene_item s = SE.start[k], it = *arc_scene_at(SCN(), i); it.pos = s.pos; it.turn = s.turn; it.size = s.size; arc_v3 off = arc_v3_sub(s.pos, SE.centre);
        if (SE.drag == SE_FREE) {   /* over the ground, as high above it as it was */
            float h = s.pos.y - se_floor(s.pos, 1.0f); it.pos = arc_v3_add(s.pos, by); it.pos.y = se_floor(arc_v3_make(it.pos.x, arc_maxf(s.pos.y, se_ground(it.pos.x, it.pos.z)), it.pos.z), 1.0f) + h; if (SE.tilt) it.turn = se_leaning(SE.normal, s.turn.y);
        } else if (SE.drag == SE_AXIS || SE.drag == SE_PLANE) it.pos = arc_v3_add(s.pos, by);
        else if (SE.drag == SE_RING) { if (SE.axis == 1 && !SE.local) it.turn.y += turn; else it.turn = se_angles(arc_m4_mul(q, se_turning(s.turn))); it.pos = arc_v3_add(SE.centre, arc_m4_mul_dir(q, off)); }
        else if (SE.axis == 3) { it.size = arc_v3_scale(s.size, grow); if (k < SE.nstart - 1) it.pos = arc_v3_add(SE.centre, arc_v3_scale(off, grow)); } else if (SE.axis == 0) it.size.x *= grow; else if (SE.axis == 1) it.size.y *= grow; else it.size.z *= grow;
        arc_scene_set_item(SCN(), i, &it);
    }
}

/* ---- what the pointer is on ---- */
static int se_pick(arc_v3 o, arc_v3 d) {   /* things without a body too, but not through a hill or a wall */
    int i = sc_ray(SCN(), o, d, 2000, true, NULL, NULL); arc_v3 g; if (i < 0) return -1;
    if (se_surface(o, d, false, &g)) { arc_v3 lo, hi; arc_hit h; arc_scene_bounds(SCN(), i, &lo, &hi); if (arc_ray_box(o, d, lo, hi, 2000, &h) && arc_v3_dist(o, g) + 0.05f < h.t) return -1; }
    return i;
}
static float se_mark_w(const char *nm) { return arc_font_width(SI.font, 12 * se_ds() / ARC__EDFONT_SIZE, 0, nm) + 6 * se_ds(); }
static int se_live_pick(arc_v2 m, arc_v3 o, arc_v3 d) {   /* by its mark, which shows through walls, or by itself */
    float r = 11 * se_ds(), best = 1e9f; int hit = -1; arc_v3 g; bool wall = SE.nlive && se_surface(o, d, false, &g); float far_ = wall ? arc_v3_dist(o, g) : 2000;
    for (int i = 0; i < SE.nlive; i++) {
        arc_v3 c = se_live_at(i), w = arc_v3_sub(c, o); arc_v2 p; float along = arc_v3_dot(w, d), off = arc_v3_dot(w, w) - along * along, q = SE.lives[i].radius; bool mark = se_to_screen(c, &p) && SI.font.id && m.x >= p.x - r && m.x <= p.x + r + se_mark_w(SE.lives[i].name) && fabsf(m.y - p.y) <= r;
        if (along > 0 && along < best && (mark || (off < q * q && along - sqrtf(q * q - off) < far_))) { best = along; hit = i; }
    }
    return hit;
}
static void se_next_behind(arc_v3 o, arc_v3 d) {   /* clicked again: what is behind it, then round to the front */
    int n = arc_scene_count(SCN()), first = -1, now = se_main(); bool passed = false; uint8_t *skip = (uint8_t *)arc_arena_alloc(arc_frame(), (size_t)n + 1, 8); if (!skip) return;
    for (int k = 0; k < 32; k++) { int i = sc_ray(SCN(), o, d, 2000, true, skip, NULL); if (i < 0) break; if (first < 0) first = i; if (passed) { se_select(SCN()->a[i].it.id, false); return; } passed = i == now; skip[i] = 1; }
    if (first >= 0 && first != now) se_select(SCN()->a[first].it.id, false);
}
static void se_band(arc_v2 a, arc_v2 b, bool add) {   /* everything whose middle is in the box drawn */
    if (!add) SE.nsel = 0;
    float x0 = arc_minf(a.x, b.x), x1 = arc_maxf(a.x, b.x), y0 = arc_minf(a.y, b.y), y1 = arc_maxf(a.y, b.y); arc_v3 lo, hi; arc_v2 p;
    for (int i = 0; i < arc_scene_count(SCN()); i++) { int id = SCN()->a[i].it.id; if (se_is_sel(id) || arc__scene_edit_hides(SCN(), id) || !arc_scene_bounds(SCN(), i, &lo, &hi)) continue; if (se_to_screen(arc_v3_scale(arc_v3_add(lo, hi), 0.5f), &p) && p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1) se_select(id, true); }
}

/* ---- putting things down: one, a row of them, or with a brush ---- */
static void se_place(arc_v3 at) { int i = se_put(&SE.pal[SE.placing - 1], at, SE.ghost_turn); if (i >= 0) { SE.nsel = 0; se_select(SCN()->a[i].it.id, false); SE.last = at; } }
static float se_spacing(void) { int i = se_main(); arc_v3 lo, hi; if (i < 0 || !arc_scene_bounds(SCN(), i, &lo, &hi)) return 1; return arc_maxf(0.4f, arc_maxf(hi.x - lo.x, hi.z - lo.z) * 0.9f); }
static bool se_same(int i, const se_entry *e) { const sc_item *t = sc_ready(SCN(), i); return !strcmp(t->it.kind, e->kind) && (e->group == SE_G_MODELS ? !strcmp(sc_field(t, "file", ""), e->file) : e->group == SE_G_OWN || e->group == SE_G_LIGHTS || t->sub == e->sub); }
static void se_brush(arc_v3 mid, bool wipe) {
    const se_entry *e = &SE.pal[SE.placing - 1]; float r = SE.brush;
    if (wipe) { for (int i = arc_scene_count(SCN()) - 1; i >= 0; i--) { arc_v3 p = SCN()->a[i].it.pos; float x = p.x - mid.x, z = p.z - mid.z; if (x * x + z * z < r * r && se_same(i, e)) arc_scene_remove(SCN(), i); } SE.nsel = 0; return; }
    float gap = 8.0f / sqrtf(SE.many); int tries = arc_clampi((int)(ARC_PI * r * r * SE.many * 0.002f) + 1, 1, 16);
    for (int t = 0; t < tries; t++) {
        float a = se_rnd() * ARC_TAU, q = r * sqrtf(se_rnd()); arc_v3 p = { mid.x + cosf(a) * q, 0, mid.z + sinf(a) * q }; bool room = true;
        for (int i = 0; i < arc_scene_count(SCN()) && room; i++) { arc_v3 b = SCN()->a[i].it.pos; float x = b.x - p.x, z = b.z - p.z; room = x * x + z * z >= gap * gap || !se_same(i, e); }
        if (!room) continue;
        p.y = se_ground(p.x, p.z); SE.normal = SE.d.ground || SE.d.terrain.id ? se_ground_up(p.x, p.z) : arc_v3_make(0, 1, 0); if (SE.normal.y < 0.7f && !SE.tilt) continue;   /* no trees on cliffs */
        float yaw = floorf(se_rnd() * 360); se_put(e, p, SE.tilt ? se_leaning(SE.normal, yaw) : arc_v3_make(0, yaw, 0));
    }
    SE.nsel = 0;
}

bool arc__scene_edit_tick(void) {
    if (!SE.begun) return false;
    if (arc_key_pressed(ARC_KEY_F2) && (SE.d.any_build || arc__dev_keys()) && (!E.begun || arc_key_down(ARC_KEY_SHIFT))) { arc_scene_edit_open(!SE.open); return true; }
    if (!SE.open) return false;
    if (SE.nsel || SE.placing) SE.live = 0;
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
    } else if (SE.drag == SE_ORBIT) {
        if (!arc_key_down(ARC_MOUSE_LEFT)) SE.drag = SE_NONE;
        else {
            SE.yaw -= md.x * 0.006f; SE.pitch = arc_clampf(SE.pitch - md.y * 0.006f, -1.5f, 1.5f); arc_v3 f = arc_v3_make(sinf(SE.yaw) * cosf(SE.pitch), sinf(SE.pitch), cosf(SE.yaw) * cosf(SE.pitch)), rt = arc_v3_make(-cosf(SE.yaw), 0, sinf(SE.yaw)), up = arc_v3_cross(rt, f);
            SE.eye = arc_v3_sub(SE.pivot, arc_v3_add(arc_v3_scale(rt, SE.arm.x), arc_v3_add(arc_v3_scale(up, SE.arm.y), arc_v3_scale(f, SE.arm.z))));   /* the pivot stays where it is in the picture */
        }
    } else if (SE.drag == SE_PAN) {
        if (!arc_key_down(ARC_MOUSE_MIDDLE)) SE.drag = SE_NONE; else { float r = arc_clampf(SE.eye.y - se_ground(SE.eye.x, SE.eye.z), 3, 80) * 0.0016f; arc_v3 rt = arc_v3_make(-cosf(SE.yaw), 0, sinf(SE.yaw)), up = arc_v3_norm(arc_v3_cross(rt, se_fwd())); SE.eye = arc_v3_add(SE.eye, arc_v3_add(arc_v3_scale(rt, -md.x * r), arc_v3_scale(up, md.y * r))); }
    } else if (!over && !SE.placing) { float wh = arc_mouse_wheel(); if (wh != 0) { arc_v3 o, d, at; se_ray(m, &o, &d); float far_ = se_surface(o, d, false, &at) ? arc_v3_dist(o, at) : 20; SE.eye = arc_v3_add(SE.eye, arc_v3_scale(d, arc_clampf(far_ * 0.18f, 0.2f, 40) * wh)); } }
#ifndef __EMSCRIPTEN__
    arc_mouse_capture(SE.drag == SE_LOOK || SE.drag == SE_ORBIT || SE.drag == SE_PAN);   /* the pointer stays where it is while you look round */
#endif
    if (!typing && (SE.drag == SE_LOOK || !ctrl)) {
        bool lk = SE.drag == SE_LOOK; float f = (float)((lk && arc_key_down(ARC_KEY_W)) || arc_key_down(ARC_KEY_UP)) - (float)((lk && arc_key_down(ARC_KEY_S)) || arc_key_down(ARC_KEY_DOWN));
        float r = (float)((lk && arc_key_down(ARC_KEY_D)) || arc_key_down(ARC_KEY_RIGHT)) - (float)((lk && arc_key_down(ARC_KEY_A)) || arc_key_down(ARC_KEY_LEFT)), u = lk ? (float)arc_key_down(ARC_KEY_E) - (float)arc_key_down(ARC_KEY_Q) : 0, v = SE.speed * (shift ? 3.5f : 1) * dt;
        SE.eye = arc_v3_add(SE.eye, arc_v3_add(arc_v3_scale(se_fwd(), f * v), arc_v3_make(-cosf(SE.yaw) * r * v, u * v, sinf(SE.yaw) * r * v)));
    }
    /* keys */
    if (typing) { }
    else if (se_dragging()) { if (arc_key_pressed(ARC_KEY_ESCAPE) || arc_key_pressed(ARC_MOUSE_RIGHT)) se_drag_drop(); }
    else if (ctrl && SE.drag == SE_NONE) {
        if (arc_key_pressed(ARC_KEY_Z) && !shift && SE.live_back && se_live() == SE.live_back - 1) { se_live_put(SE.live_back - 1, SE.live_was); SE.live_back = 0; }
        else if (arc_key_pressed(ARC_KEY_Z)) { if (shift) se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo); else se_step(SE.undo, &SE.nundo, SE.redo, &SE.nredo); }
        if (arc_key_pressed(ARC_KEY_Y)) se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo);
        if (arc_key_pressed(ARC_KEY_S)) arc_scene_edit_save();
        if (arc_key_pressed(ARC_KEY_D) && SE.nsel) { se_mark(0); se_duplicate(arc_v3_make(1, 0, 0)); se_changed(); }
        if (arc_key_pressed(ARC_KEY_A)) { SE.nsel = 0; for (int i = 0; i < arc_scene_count(SCN()) && SE.nsel < SE_SEL; i++) SE.sel[SE.nsel++] = SCN()->a[i].it.id; }
    } else if (SE.drag == SE_NONE) {
        if (arc_key_pressed(ARC_KEY_W)) SE.tool = SE_MOVE;
        if (arc_key_pressed(ARC_KEY_E)) SE.tool = SE_TURN;
        if (arc_key_pressed(ARC_KEY_R)) SE.tool = SE_SIZE;
        if (arc_key_pressed(ARC_KEY_G)) SE.snap = !SE.snap;
        if (arc_key_pressed(ARC_KEY_L)) SE.local = !SE.local;
        if (arc_key_pressed(ARC_KEY_T)) SE.tilt = !SE.tilt;
        if (arc_key_pressed(ARC_KEY_F)) se_focus();
        if (arc_key_pressed(ARC_KEY_B)) se_drop_down();
        if (arc_key_pressed(ARC_KEY_H)) SE.panels_off = !SE.panels_off;
        if (arc_key_pressed(ARC_KEY_DELETE) || arc_key_pressed(ARC_KEY_BACKSPACE)) { if (se_live() >= 0) se_say("It belongs to the running game: it can be moved, not deleted"); se_delete(); }
        float turn = (float)arc_key_pressed(ARC_KEY_RBRACKET) - (float)arc_key_pressed(ARC_KEY_LBRACKET);
        float by = turn * SE_DEGREES[SE.degrees];
        if (turn != 0) { if (SE.placing && SE.brush > 0) SE.brush = arc_clampf(SE.brush * (turn > 0 ? 1.25f : 0.8f), 0.5f, 30); else if (SE.placing) SE.ghost_yaw += by; else if (SE.nsel) { se_mark(0); for (int q = 0; q < SE.nsel; q++) { int i = sc_of_id(SCN(), SE.sel[q]); arc_scene_item it = SCN()->a[i].it; it.turn.y += by; arc_scene_set_item(SCN(), i, &it); } se_changed(); } }
        if (arc_key_pressed(ARC_KEY_ESCAPE)) { if (SE.placing) SE.placing = 0; else SE.nsel = SE.live = 0; }
    }
    /* the pointer */
    arc_v3 o, d; se_ray(m, &o, &d); arc_v3 at; SE.ghost_on = false; bool alt = arc_key_down(ARC_KEY_ALT), flying = SE.drag == SE_LOOK || SE.drag == SE_PAN || SE.drag == SE_ORBIT;
    if (alt && arc_key_pressed(ARC_MOUSE_LEFT) && !over && !typing && SE.drag == SE_NONE && (SE.placing || se_handle(m) < 0)) {   /* round what is selected, or what the pointer is on */
        arc_v3 lo, hi, f = se_fwd(), rt = arc_v3_make(-cosf(SE.yaw), 0, sinf(SE.yaw)), up = arc_v3_cross(rt, f); if (se_sel_box(&lo, &hi)) SE.pivot = arc_v3_scale(arc_v3_add(lo, hi), 0.5f); else if (!se_surface(o, d, false, &SE.pivot)) SE.pivot = arc_v3_add(SE.eye, arc_v3_scale(f, 15));
        arc_v3 w = arc_v3_sub(SE.pivot, SE.eye); SE.arm = arc_v3_make(arc_v3_dot(w, rt), arc_v3_dot(w, up), arc_v3_dot(w, f)); SE.drag = SE_ORBIT; flying = true;
    }
    if (SE.placing && !flying && !over && se_surface(o, d, SE.drag == SE_PAINT && SE.brush <= 0, &at)) {
        bool brush = SE.brush > 0 && SE.drag != SE_TILE; if (SE.snap != ctrl && !brush) { at.x = se_snapped(at.x, SE_METRES[SE.metres]); at.z = se_snapped(at.z, SE_METRES[SE.metres]); }
        SE.ghost = at; SE.ghost_on = true; float wh = arc_mouse_wheel(); if (wh != 0) { if (brush) SE.brush = arc_clampf(SE.brush * (wh > 0 ? 1.15f : 0.87f), 0.5f, 30); else SE.ghost_yaw += wh * SE_DEGREES[SE.degrees]; }
        SE.ghost_turn = SE.tilt ? se_leaning(SE.normal, SE.ghost_yaw) : arc_v3_make(0, SE.ghost_yaw, 0);
        if (arc_key_pressed(ARC_MOUSE_LEFT) && SE.drag != SE_TILE) { se_mark(0); if (!brush) se_place(at); SE.drag = SE_PAINT; }
        else if (SE.drag == SE_PAINT && !brush && arc_key_down(ARC_MOUSE_LEFT)) { float gx = at.x - SE.last.x, gz = at.z - SE.last.z, sp = se_spacing(); if (gx * gx + gz * gz > sp * sp) se_place(at); }
        if (brush && SE.drag == SE_PAINT && arc_key_down(ARC_MOUSE_LEFT)) se_brush(at, shift);
    }
    if (SE.drag == SE_TILE && !arc_key_down(ARC_MOUSE_LEFT)) {   /* pulled from the panel and let go */
        SE.drag = SE_NONE; if (SE.ghost_on) { se_mark(0); se_place(SE.ghost); se_changed(); } SE.placing = 0; SE.ghost_on = false;
    }
    if (SE.drag == SE_PAINT && !arc_key_down(ARC_MOUSE_LEFT)) { SE.drag = SE_NONE; se_changed(); }
    if (!over || SE.drag != SE_NONE) SE.hover = SE.live_hover = 0;   /* (over the panels: what the list says) */
    if (!SE.placing && SE.drag == SE_NONE && !over && !typing) {
        int h = se_handle(m), l = h < 0 ? se_live_pick(m, o, d) : -1, i = h < 0 && l < 0 ? se_pick(o, d) : -1; SE.live_hover = l + 1; SE.hover = i >= 0 ? SCN()->a[i].it.id : 0;
        if (arc_key_pressed(ARC_MOUSE_LEFT)) {
            float cx = m.x - SE.clicked.x, cy = m.y - SE.clicked.y; bool there = cx * cx + cy * cy < 25; SE.clicked = m; SE.again = false;
            if (h >= 0) se_drag_begin(h, false, m, o, d);
            else if (l >= 0) { SE.nsel = 0; SE.live = l + 1; se_drag_begin(0, true, m, o, d); }
            else if (i < 0) { SE.drag = SE_BAND; SE.from = m; SE.moved = false; }
            else { int id = SCN()->a[i].it.id; if (shift) se_select(id, true); else if (se_is_sel(id)) { SE.again = there && SE.nsel == 1; se_select(id, true); se_select(id, true); } else if (there && SE.nsel == 1) { SE.again = true; } else se_select(id, false); if (se_is_sel(id) || SE.again) se_drag_begin(0, true, m, o, d); }
        }
    } else if (se_dragging()) {
        if (arc_key_down(ARC_MOUSE_LEFT)) se_drag_on(m, o, d); else { bool moved = SE.moved; SE.drag = SE_NONE; SE.tell[0] = 0; if (se_live() >= 0) { } else if (moved) se_changed(); else if (SE.again) se_next_behind(o, d); }
    } else if (SE.drag == SE_BAND) {
        float bx = m.x - SE.from.x, by = m.y - SE.from.y; if (bx * bx + by * by > 25) SE.moved = true;
        if (arc_key_pressed(ARC_KEY_ESCAPE)) SE.drag = SE_NONE; else if (!arc_key_down(ARC_MOUSE_LEFT)) { SE.drag = SE_NONE; if (!shift) SE.live = 0; if (SE.moved) se_band(SE.from, m, shift); else if (!shift) SE.nsel = 0; }
    }
    (void)k; return true;
}

/* ---- drawing ---- */
void arc__scene_edit_draw_begin(void) { if (!arc_scene_editing()) return; se_make_thumb(); SE.part = 1 - arc__frame_alpha; SE.camo_was = CAMO.on; SE.hud_was = arc_hud_hidden(); if (!CAMO.on) { arc_camera c = se_cam(); arc_set_camera_override(&c); } arc_set_hud_hidden(true); }
void arc__scene_edit_draw_end(void) { if (!arc_scene_editing()) return; SE.part = 0; if (!SE.camo_was) arc_set_camera_override(NULL); arc_set_hud_hidden(SE.hud_was); }
static void se_circle(arc_v3 c, float r, uint32_t rgb, bool on_ground) {
    arc_v3 was = { 0, 0, 0 }; for (int s = 0; s <= 64; s++) { float a = (float)s * ARC_PI / 32; arc_v3 p = { c.x + cosf(a) * r, c.y, c.z + sinf(a) * r }; if (on_ground) p.y = se_ground(p.x, p.z) + 0.08f; if (s) arc_draw_line(was, p, rgb); was = p; }
}
static void se_grid(arc_v3 at) {   /* where things snap to, on the ground round here */
    float st = SE_METRES[SE.metres]; while (st < 0.45f) st *= 2;
    float x0 = se_snapped(at.x, st) - 6 * st, z0 = se_snapped(at.z, st) - 6 * st;
    for (int a = 0; a <= 12; a++) for (int b = 0; b < 12; b++) {
        float u = (float)a * st, v = (float)b * st; arc_v3 p = { x0 + u, 0, z0 + v }, q = { x0 + u, 0, z0 + v + st }, e = { x0 + v, 0, z0 + u }, f = { x0 + v + st, 0, z0 + u };
        p.y = se_ground(p.x, p.z) + 0.05f; q.y = se_ground(q.x, q.z) + 0.05f; e.y = se_ground(e.x, e.z) + 0.05f; f.y = se_ground(f.x, f.z) + 0.05f; arc_draw_line(p, q, 0x9FC0FF); arc_draw_line(e, f, 0x9FC0FF);
    }
}
void arc__scene_edit_draw(const arc_scene *s) {   /* in the game's draw(), after the scene's own things: what only the editor shows */
    if (!arc_scene_editing() || s != SCN()) return;
    for (int i = 0; i < arc_scene_count(s); i++) {
        sc_item *t = sc_ready(s, i); bool sel = se_is_sel(t->it.id);
        if (t->type == SC_ANIMALS) { if (s->herds_used && sel && SE.drag != SE_NONE && SE.moved) arc_draw_animal((arc_animal_kind)t->sub, 1, t->m, arc_animal_pose(0, 0, 0)); if (sel) { float r = sc_num(sc_field(t, "range", NULL), 0); se_circle(arc_v3_add(t->it.pos, arc_v3_make(0, 0.3f, 0)), r > 0 ? r : 15, 0xFFE060, true); } }
        else if (t->type == SC_LIGHT && sel) { se_circle(t->it.pos, t->range, t->rgb, false); if (t->angle > 0) { arc_v3 dir = arc_v3_norm(arc_m4_mul_dir(t->m, arc_v3_make(0, -1, 0))); arc_draw_line(t->it.pos, arc_v3_add(t->it.pos, arc_v3_scale(dir, t->range)), t->rgb); } }
        else if (t->type == SC_OWN) { const arc_scene_kind *k = se_kind(t->it.kind); if (k && k->model) { arc_mesh ms = sc_mesh_of(SCN(), k->model, SC_MODEL, 0, t); if (ms.id) arc_draw_mesh(ms, t->m, 0xFFFFFF); } }
    }
    bool snap = SE.snap != arc_key_down(ARC_KEY_CTRL), brush = SE.brush > 0 && SE.drag != SE_TILE; int now = se_main();
    if (SE.ghost_on && SE.placing && brush) { se_circle(SE.ghost, SE.brush, arc_key_down(ARC_KEY_SHIFT) ? 0xFF6050 : 0xFFFFFF, true); return; }
    if (snap && SE.ghost_on && SE.placing) se_grid(SE.ghost); else if (snap && now >= 0 && SE.moved && (SE.drag == SE_FREE || SE.drag == SE_AXIS || SE.drag == SE_PLANE)) se_grid(SCN()->a[now].it.pos);
    if (SE.ghost_on && SE.placing && SE.drag != SE_PAINT) {
        const se_entry *e = &SE.pal[SE.placing - 1]; arc_m4 at = arc_m4_mul(arc_m4_translate(SE.ghost), se_turning(SE.ghost_turn)); arc_mesh ms = se_entry_mesh(e, &at);
        if (e->group == SE_G_ANIMALS) arc_draw_animal((arc_animal_kind)e->sub, 1, at, arc_animal_pose(0, 0, 0));
        if (ms.id) arc_draw_mesh(ms, at, 0xFFFFFF);
    }
}
static void se_line(arc_v3 a, arc_v3 b, float w, uint32_t rgb) { arc_v2 p, q; if (se_to_screen(a, &p) && se_to_screen(b, &q)) arc_draw_line2d(p.x, p.y, q.x, q.y, w * se_ds(), rgb); }
static void se_box(const sc_item *t, uint32_t rgb, float w) { arc_v3 c[8]; sc_corners(t, c); for (int a = 0; a < 8; a++) for (int b = 1; b < 8; b <<= 1) if (!(a & b)) se_line(c[a], c[a | b], w, rgb); }
static void se_fill2(const arc_v3 *c, int n, uint32_t argb) {   /* a flat shape of 3 or 4 corners, over everything */
    arc_vertex2d v[6]; arc_v2 p[4]; for (int i = 0; i < n; i++) if (!se_to_screen(c[i], &p[i])) return;
    static const int IX[6] = { 0, 1, 2, 0, 2, 3 }; for (int i = 0; i < (n - 2) * 3; i++) v[i] = (arc_vertex2d){ p[IX[i]].x, p[IX[i]].y, 0, 0, argb };
    arc_draw_triangles2d((arc_texture){ 0 }, v, (n - 2) * 3);
}
static void se_pill(float x, float y, const char *s) { float k = se_ds(), w = arc_font_width(SI.font, 13 * k / ARC__EDFONT_SIZE, 0, s); arc_draw_rect(x, y, w + 14 * k, 22 * k, 0xE81E2126u); se_text_now(x + 7 * k, y + 4 * k, 13, 0xFFFFFFFFu, s); }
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
    for (int l = 0; l < SE.nlive; l++) {   /* the game's own things */
        arc_v3 c = se_live_at(l); float r = 11 * k, q = SE.lives[l].radius; bool sel = l == se_live(); if (!se_to_screen(c, &p)) continue;
        if (sel || l == SE.live_hover - 1) for (int a = 0; a < 8; a++) for (int b = 1; b < 8; b <<= 1) if (!(a & b)) { arc_v3 e[2]; for (int z = 0; z < 2; z++) { int n = z ? a | b : a; e[z] = arc_v3_add(c, arc_v3_make(n & 1 ? q : -q, n & 2 ? q : -q, n & 4 ? q : -q)); } se_line(e[0], e[1], sel ? 2.0f : 1.5f, sel ? 0xFFE060 : 0xC0FFFFFFu); }
        arc_draw_rect(p.x - r, p.y - r, 2 * r + se_mark_w(SE.lives[l].name), 2 * r, sel ? 0xE02F5FBFu : 0xC01E2126u); se_icon_now(SI_PLAY, p.x, p.y, 12, 1.5f, 0xFF7FE08Au); se_text_now(p.x + r, p.y - 6 * k, 12, 0xFFE4E7ECu, SE.lives[l].name);
    }
    if (SE.hover && !se_is_sel(SE.hover)) { sc_item *t = sc_ready(SCN(), sc_of_id(SCN(), SE.hover)); if (t && !arc__scene_edit_hides(SCN(), t->it.id)) se_box(t, 0xC0FFFFFFu, 1.5f); }
    for (int q = 0; q < SE.nsel; q++) { sc_item *t = sc_ready(SCN(), sc_of_id(SCN(), SE.sel[q])); if (t && !arc__scene_edit_hides(SCN(), t->it.id)) se_box(t, q == SE.nsel - 1 ? 0xFFE060 : 0xC09030, q == SE.nsel - 1 ? 2.0f : 1.0f); }
    int i = se_main(), tool = se_tool(); arc_v3 c; if (se_anchor(&c) && !SE.placing && SE.drag != SE_FREE && !(i >= 0 && arc__scene_edit_hides(SCN(), SCN()->a[i].it.id))) {
        float r = se_reach(c); bool held = se_dragging(); int hot = held ? SE.drag == SE_PLANE ? 4 + SE.axis : SE.axis : SE.drag == SE_NONE ? se_handle(arc_mouse()) : -1;
        if (held && SE.drag == SE_RING) { arc_v3 q[2]; for (int z = 0; z < 2; z++) { arc_v3 o, d; se_ray(z ? arc_mouse() : SE.from, &o, &d); float a = z ? se_angle(SE.centre, SE.axis, o, d, SE.a0) : SE.a0; q[z] = arc_v3_add(c, arc_v3_add(arc_v3_scale(se_axis_dir((SE.axis + 1) % 3), cosf(a) * r), arc_v3_scale(se_axis_dir((SE.axis + 2) % 3), sinf(a) * r))); se_line(c, q[z], 2, z ? 0xFFFFFF : 0x909090); } }
        for (int x = 0; x < 3; x++) {
            if (held && hot != x && hot != 3 && !(hot >= 4 && x != hot - 4)) continue;   /* only what is being pulled */
            uint32_t rgb = hot == x ? 0xFFFFFF : C[x]; float w = hot == x ? 4.5f : 3.0f;
            if (tool == SE_TURN) { for (int s = 0; s < 48; s++) { arc_v3 q = se_ring(c, x, r, s); bool far_ = se_behind(c, q, r); se_line(q, se_ring(c, x, r, s + 1), far_ ? 1.5f : w, far_ ? 0x60000000u | C[x] : rgb); } continue; }
            if (se_edge_on(c, x) > 0.985f && !held) continue;   /* it points at the eye: a dot nobody can pull */
            arc_v3 a = se_axis_dir(x), e = arc_v3_add(c, arc_v3_scale(a, r * 0.86f)); se_line(arc_v3_add(c, arc_v3_scale(a, r * 0.1f)), e, w, rgb);
            if (tool == SE_SIZE) { if (se_to_screen(arc_v3_add(c, arc_v3_scale(a, r)), &p)) arc_draw_rect(p.x - 6 * k, p.y - 6 * k, 12 * k, 12 * k, 0xFF000000u | rgb); }
            else { arc_v3 s1 = arc_v3_scale(arc_v3_norm(arc_v3_cross(a, arc_v3_sub(c, SE.eye))), r * 0.062f), tip[3] = { arc_v3_add(c, arc_v3_scale(a, r * 1.04f)), arc_v3_add(e, s1), arc_v3_sub(e, s1) }; se_fill2(tip, 3, 0xFF000000u | rgb); }
        }
        if (tool == SE_MOVE) for (int x = 0; x < 3; x++) if (held ? hot == 4 + x : se_edge_on(c, x) >= 0.15f) { arc_v3 q[4]; for (int n = 0; n < 4; n++) q[n] = se_square(c, x, r, n); se_fill2(q, 4, hot == 4 + x ? 0xE0FFFFFFu : 0x90000000u | C[x]); for (int n = 0; n < 4; n++) se_line(q[n], q[(n + 1) & 3], 1.5f, hot == 4 + x ? 0xFFFFFF : C[x]); }
        if (tool == SE_SIZE && (!held || hot == 3) && se_to_screen(c, &p)) arc_draw_rect(p.x - 8 * k, p.y - 8 * k, 16 * k, 16 * k, 0xFF000000u | (hot == 3 ? 0xFFFFFF : C[3]));
    }
    arc_v2 m = arc_mouse(); if (SI.font.id && se_dragging() && *SE.tell) se_pill(m.x + 18 * k, m.y + 14 * k, SE.tell);
    if (SE.drag == SE_BAND && SE.moved) { float x = arc_minf(SE.from.x, m.x), y = arc_minf(SE.from.y, m.y), w = fabsf(SE.from.x - m.x), h = fabsf(SE.from.y - m.y); arc_draw_rect(x, y, w, h, 0x303D7EFFu); arc_draw_rect_lines(x, y, w, h, 0xFF7FAAFFu); }
    if (SI.font.id && SE.placing && SE.ghost_on && SE.brush > 0 && SE.drag != SE_TILE) { char b[64]; snprintf(b, sizeof b, "%s %.1f m", arc_key_down(ARC_KEY_SHIFT) ? "wipe" : "brush", (double)SE.brush); se_pill(m.x + 18 * k, m.y + 14 * k, b); }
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
    arc_json_int_k(j, "undo", SE.nundo); arc_json_int_k(j, "redo", SE.nredo); arc_json_str_k(j, "tool", se_tools[SE.tool]); arc_json_bool_k(j, "snap", SE.snap); arc_json_num_k(j, "metres", SE_METRES[SE.metres]); arc_json_num_k(j, "degrees", SE_DEGREES[SE.degrees]); arc_json_bool_k(j, "local", SE.local); arc_json_bool_k(j, "tilt", SE.tilt); arc_json_num_k(j, "brush", SE.brush); arc_json_int_k(j, "hover", SE.hover ? sc_of_id(SCN(), SE.hover) : -1); arc_json_str_k(j, "tell", SE.tell); arc_json_str_k(j, "placing", SE.placing ? SE.pal[SE.placing - 1].label : ""); arc_json_int_k(j, "models", 0 + (SE.npal ? arc__scene_edit_models() : 0));
    arc_json_num_k(j, "eye_x", SE.eye.x); arc_json_num_k(j, "eye_y", SE.eye.y); arc_json_num_k(j, "eye_z", SE.eye.z); arc_json_int_k(j, "selected", SE.nsel);
    int l = se_live(); if (l >= 0) { arc_v3 p = se_live_at(l); arc_json_obj_k(j, "live"); arc_json_str_k(j, "name", SE.lives[l].name); arc_json_num_k(j, "x", p.x); arc_json_num_k(j, "y", p.y); arc_json_num_k(j, "z", p.z); arc_json_end(j); }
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
static int se_live_named(const char *v) { for (int i = 0; i < SE.nlive; i++) if (!strcmp(SE.lives[i].name, v)) return i; return -1; }
void arc__scene_edit_command(int argc, const char **argv) {
    const char *sub = argc > 1 ? argv[1] : "";
#define SE_OUT(...) do { printf(__VA_ARGS__); fflush(stdout); return; } while (0)
    if (!strcmp(sub, "open") || !strcmp(sub, "close")) { arc_scene_edit_open(sub[0] == 'o'); SE_OUT("ARC ok scene %s\n", SE.open ? "open" : "close"); }
    if (!*sub || !strcmp(sub, "list")) { size_t n; char *t = sc_text(SCN(), false, &n); int i = -1; for (char *l = t ? strtok(t, "\n") : NULL; l; l = strtok(NULL, "\n")) { char *eq = strstr(l, " at="); if (eq) printf("ARC scene %d %s\n", ++i, l); else if (strncmp(l, "arcscene", 8)) printf("ARC scene - %s\n", l); } free(t); for (int l = 0; l < SE.nlive; l++) { arc_v3 p = se_live_at(l); printf("ARC scene live %s at=%g,%g,%g\n", SE.lives[l].name, (double)p.x, (double)p.y, (double)p.z); } SE_OUT("ARC ok scene list %d\n", arc_scene_count(SCN())); }
    if (!strcmp(sub, "add") && argc >= 6) {
        se_mark(0); int i = arc_scene_add(SCN(), argv[2], arc_v3_make((float)atof(argv[3]), 0, (float)atof(argv[5]))); if (i < 0) SE_OUT("ARC error scene add: a kind is a word\n");
        int n; const arc_editor_field *f = se_fields(argv[2], &n); if (sc_name_in(argv[2], sc_kind_names, SC_OWN, SC_OWN) == SC_OWN) se_defaults(i, f, n);
        for (int k = 6; k < argc; k++) { char b[300]; snprintf(b, sizeof b, "%s", argv[k]); char *eq = strchr(b, '='); if (!eq) { printf("ARC error scene add: %s is not name=value\n", argv[k]); continue; } *eq = 0; if (!se_set_key(i, b, eq + 1)) printf("ARC error scene add: %s\n", argv[k]); }
        arc_v3 p = SCN()->a[i].it.pos; if (!strcmp(argv[4], "ground")) { p.y = 1000; SE.nsel = 0; p.y = se_floor(p, 0) + se_lift(i); } else p.y = (float)atof(argv[4]); se_set_pos(i, p);
        SE.nsel = 0; se_select(SCN()->a[i].it.id, false); se_changed(); SE_OUT("ARC ok scene add %d\n", i);
    }
    if (!strcmp(sub, "set") && argc >= 5) {
        int i = se_which(argv[2]), l = i < 0 ? se_live_named(argv[2]) : -1;
        if (l >= 0) {   /* scene set ball at 1,2,3 | x 4 */
            float a[3]; int n = sc_read_nums(argv[4], a); arc_v3 p = se_live_at(l), was = p; const char *k = argv[3]; if (!strcmp(k, "at") && n == 3) p = arc_v3_make(a[0], a[1], a[2]); else if (n == 1 && !strcmp(k, "x")) p.x = a[0]; else if (n == 1 && !strcmp(k, "y")) p.y = a[0]; else if (n == 1 && !strcmp(k, "z")) p.z = a[0]; else SE_OUT("ARC error scene set: %s has only at, x, y and z\n", argv[2]);
            se_live_keep(l, was); se_live_put(l, p); SE_OUT("ARC ok scene set\n");
        }
        if (i < 0 && strcmp(argv[2], "scene")) SE_OUT("ARC error scene set: no thing %s\n", argv[2]);
        se_mark(0); bool ok = true; if (i < 0) arc_scene_set(SCN(), argv[3], *argv[4] ? argv[4] : NULL); else ok = se_set_key(i, argv[3], argv[4]);
        se_changed(); SE_OUT(ok ? "ARC ok scene set\n" : "ARC error scene set: %s cannot be %s\n", argv[3], argv[4]);
    }
    if (!strcmp(sub, "select")) { SE.nsel = SE.live = 0; for (int k = 2; k < argc; k++) { int i = se_which(argv[k]); if (i >= 0) se_select(SCN()->a[i].it.id, true); else if (!SE.nsel) SE.live = se_live_named(argv[k]) + 1; } SE_OUT("ARC ok scene select %d\n", SE.nsel + (se_live() >= 0)); }
    if (!strcmp(sub, "remove") || !strcmp(sub, "copy") || !strcmp(sub, "drop") || !strcmp(sub, "focus")) {
        if (argc > 2) { SE.nsel = SE.live = 0; int i = se_which(argv[2]); if (i >= 0) se_select(SCN()->a[i].it.id, false); else SE.live = se_live_named(argv[2]) + 1; }
        if (se_live() >= 0 && (sub[0] == 'r' || sub[0] == 'c')) SE_OUT("ARC error scene %s: %s belongs to the running game: it can only be moved\n", sub, SE.lives[se_live()].name);
        if (!SE.nsel && se_live() < 0) SE_OUT("ARC error scene %s: nothing selected\n", sub);
        if (sub[0] == 'r') se_delete(); else if (sub[0] == 'c') { se_mark(0); se_duplicate(arc_v3_make(1, 0, 0)); se_changed(); } else if (sub[0] == 'd') se_drop_down(); else se_focus();
        SE_OUT("ARC ok scene %s %d\n", sub, arc_scene_count(SCN()));
    }
    if (!strcmp(sub, "undo")) { bool r = se_step(SE.undo, &SE.nundo, SE.redo, &SE.nredo); SE_OUT(r ? "ARC ok scene undo\n" : "ARC error scene: nothing to undo\n"); }
    if (!strcmp(sub, "redo")) { bool r = se_step(SE.redo, &SE.nredo, SE.undo, &SE.nundo); SE_OUT(r ? "ARC ok scene redo\n" : "ARC error scene: nothing to redo\n"); }
    if (!strcmp(sub, "save")) { if (argc > 2) snprintf(SE.path, sizeof SE.path, "%s", argv[2]); arc_scene_edit_save(); return; }
    if (!strcmp(sub, "load")) { bool r = arc_scene_reload(SCN()); SE_OUT(r ? "ARC ok scene load\n" : "ARC error scene load %s\n", arc_scene_error()); }
    if (!strcmp(sub, "tool") && argc > 2) { int t = sc_name_in(argv[2], se_tools, SE_TOOLS, -1); if (t >= 0) SE.tool = t; SE_OUT(t >= 0 ? "ARC ok scene tool\n" : "ARC error scene tool: move, turn or size\n"); }
    if ((!strcmp(sub, "snap") || !strcmp(sub, "local") || !strcmp(sub, "tilt")) && argc > 2) {
        bool on = !strcmp(argv[2], "on") || !strcmp(argv[2], "1"); *(sub[0] == 's' ? &SE.snap : sub[0] == 'l' ? &SE.local : &SE.tilt) = on;
        if (sub[0] == 's') { for (int k = 0; argc > 3 && k < 6; k++) if (fabsf(SE_METRES[k] - (float)atof(argv[3])) < 0.001f) SE.metres = k; for (int k = 0; argc > 4 && k < 5; k++) if (SE_DEGREES[k] == (float)atof(argv[4])) SE.degrees = k; }
        SE_OUT("ARC ok scene %s\n", sub);
    }
    if (!strcmp(sub, "brush") && argc > 2) { SE.brush = arc_clampf((float)atof(argv[2]), 0, 30); if (argc > 3) SE.many = arc_clampf((float)atof(argv[3]), 1, 200); SE_OUT("ARC ok scene brush\n"); }
    if (!strcmp(sub, "place") && argc > 2) { SE.placing = 0; for (int i = 0; i < SE.npal && !SE.placing; i++) if (!strcmp(SE.pal[i].label, argv[2])) { SE.placing = i + 1; SE.group = SE.pal[i].group; SE.nsel = 0; } SE_OUT(SE.placing || !strcmp(argv[2], "off") ? "ARC ok scene place %s\n" : "ARC error scene place: nothing called %s (is the editor open?)\n", argv[2]); }
    if (!strcmp(sub, "camera") && argc >= 7) { SE.eye = arc_v3_make((float)atof(argv[2]), (float)atof(argv[3]), (float)atof(argv[4])); SE.yaw = (float)atof(argv[5]) * ARC_PI / 180.0f; SE.pitch = arc_clampf((float)atof(argv[6]) * ARC_PI / 180.0f, -1.54f, 1.54f); SE.cam_set = true; SE_OUT("ARC ok scene camera\n"); }
    SE_OUT("ARC error scene: open | close | list | add KIND X Y|ground Z [name=value ...] | set N NAME VALUE | set scene NAME VALUE | select N ... | remove [N] | copy [N] | drop [N] | focus [N] | undo | redo | save [FILE] | load | tool move|turn|size | snap on|off [METRES] [DEGREES] | local on|off | tilt on|off | brush METRES [MANY] | place LABEL|off | camera X Y Z YAW PITCH (N: a number or a name)\n");
#undef SE_OUT
}

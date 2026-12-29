/* ARC 0.10.89 scenes: things placed by hand (models, plants, lights, shapes, herds, and whatever kinds the game has), kept in a small text file that
 * diffs well and is easy to write by hand or by an agent:
 *
 *   arcscene 1
 *   hour = 9.5
 *   model "gate" at=12,0,-3.5 turn=90 file=assets/meshes/gate.arcm
 *   plant at=3,0.2,8 size=1.2 type=birch seed=4
 *   light at=0,2.4,0 color=ffd090 range=9 power=2
 *   spawn at=0,0,0 team=1
 *
 * A line is a kind, a name if it has one, then at (metres), turn (degrees: one number = round the vertical; three = pitch,yaw,roll), size (a factor: one
 * number or x,y,z), tint, and fields. Settings are `key = value`. Editing them in the running game is src/arc_sceneedit.c. See arc.h. */
#include "arc_internal.h"
#include <ctype.h>

enum { SC_MODEL, SC_PLANT, SC_LIGHT, SC_SHAPE, SC_ANIMALS, SC_OWN };
static const char *const sc_kind_names[SC_OWN] = { "model", "plant", "light", "shape", "animals" };
static const char *const sc_plant_names[ARC_PLANT_COUNT] = { "grass", "flowers", "reeds", "fern", "bush", "broadleaf", "birch", "conifer", "palm", "deadwood" };
static const char *const sc_animal_names[ARC_ANIMAL_COUNT] = { "deer", "sheep", "cow", "horse", "wolf", "rabbit", "gull", "crow", "duck", "fish" };
static const char *const sc_shape_names[] = { "box", "ball", "cylinder", "cone" };
#define SC_SHAPES 4
typedef struct {
    arc_scene_item it; lv_kvs f;
    int type, sub; bool ready;              /* worked out from the fields (sc_ready) */
    arc_mesh mesh; arc_m4 m; arc_v3 lo, hi; /* lo, hi: the mesh's own box */
    uint32_t rgb; float power, range, angle; bool shadow;
} sc_item;
typedef struct { char *key; arc_mesh mesh; bool plant; } sc_mesh;
struct arc_scene { lv_kvs set; int n, cap, next_id; sc_item *a; int nm, cm; sc_mesh *ms; char path[260]; bool reloaded, herds_used; int hot; };   /* herds_used: an arc_fauna or the game looks after its animals */

static char g_sc_err[320];
const char *arc_scene_error(void) { return g_sc_err; }

/* ---- memory ---- */
arc_scene *arc_scene_new(void) { arc_scene *s = (arc_scene *)arc__xalloc(sizeof *s); memset(s, 0, sizeof *s); s->hot = -1; s->next_id = 1; return s; }
static void sc_clear(arc_scene *s) { for (int i = 0; i < s->n; i++) lv_kv_free(&s->a[i].f); s->n = 0; lv_kv_free(&s->set); }
static arc_scene *g_sc_hot[16];
void arc_scene_free(arc_scene *s) {
    if (!s) return;
    arc__scene_edit_gone(s);
    if (s->hot >= 0) g_sc_hot[s->hot] = NULL;
    for (int i = 0; i < s->nm; i++) { if (s->ms[i].mesh.id) { if (s->ms[i].plant) arc_plant_destroy(s->ms[i].mesh); else arc_mesh_destroy(s->ms[i].mesh); } free(s->ms[i].key); }
    sc_clear(s); free(s->ms); free(s->a); free(s);
}
static sc_item *sc_at(const arc_scene *s, int i) { return s && i >= 0 && i < s->n ? &s->a[i] : NULL; }
static int sc_name_in(const char *v, const char *const *names, int n, int def) { for (int i = 0; v && i < n; i++) if (!strcmp(v, names[i])) return i; return def; }

/* ---- what a thing is, worked out from its fields when they change ---- */
static const char *sc_field(const sc_item *t, const char *key, const char *def) { int i = lv_find(&t->f, key); return i >= 0 ? t->f.a[i].val : def; }
static float sc_num(const char *v, float def) { char *e = NULL; float f = v ? strtof(v, &e) : def; return !v || e == v || !(f > -1e9f && f < 1e9f) ? def : f; }
static uint32_t sc_rgb(const char *v, uint32_t def) { char *e = NULL; if (!v) return def; if (*v == '#') v++; unsigned long c = strtoul(v, &e, 16); return e == v || *e ? def : (uint32_t)c & 0xFFFFFFu; }
/* "assets/meshes/crate.arcm" is meant from the game's folder; started elsewhere (a test, a tool), it is looked for from the folders above the scene's file */
static const char *sc_find_file(const arc_scene *s, const char *file, char out[520]) {
    if (arc_file_listed(file)) return file;
    for (int n = (int)strlen(s->path); n > 0; n--) if (s->path[n - 1] == '/') { snprintf(out, 520, "%.*s%s", n, s->path, file); if (arc_file_listed(out)) return out; }
    return NULL;
}
static arc_mesh sc_mesh_of(arc_scene *s, const char *key, int type, int sub, const sc_item *t) {
    for (int i = 0; i < s->nm; i++) if (!strcmp(s->ms[i].key, key)) return s->ms[i].mesh;
    arc_mesh m = { 0 };
    if (type == SC_MODEL) { char found[520]; const char *f = sc_find_file(s, key, found); if (f) m = arc_mesh_load(f); else printf("ARC error scene %s: there is no model %s\n", s->path, key); }
    else if (type == SC_PLANT) m = arc_plant_make(&(arc_plant_desc){ .kind = (arc_plant_kind)sub, .seed = (uint32_t)sc_num(sc_field(t, "seed", NULL), 1) });
    else m = sub == 0 ? arc_mesh_cube(0xFFFFFF) : sub == 1 ? arc_mesh_sphere(0xFFFFFF, 24) : sub == 2 ? arc_mesh_cylinder(0xFFFFFF, 24) : arc_mesh_cone(0xFFFFFF, 24);
    if (s->nm == s->cm) { int c = s->cm ? s->cm * 2 : 16; sc_mesh *n = (sc_mesh *)arc__xalloc(sizeof(sc_mesh) * (size_t)c); if (s->nm) memcpy(n, s->ms, sizeof(sc_mesh) * (size_t)s->nm); free(s->ms); s->ms = n; s->cm = c; }
    s->ms[s->nm].key = lv_dup(key); s->ms[s->nm].mesh = m; s->ms[s->nm].plant = type == SC_PLANT; s->nm++;
    return m;
}
static sc_item *sc_ready(const arc_scene *cs, int i) {
    arc_scene *s = (arc_scene *)(uintptr_t)cs; sc_item *t = sc_at(s, i); if (!t) return NULL;
    if (t->ready) return t;
    t->ready = true; t->type = sc_name_in(t->it.kind, sc_kind_names, SC_OWN, SC_OWN); t->sub = 0; t->mesh = (arc_mesh){ 0 }; t->lo = arc_v3_make(-0.25f, 0, -0.25f); t->hi = arc_v3_make(0.25f, 0.5f, 0.25f);
    const char *type = sc_field(t, "type", NULL); char key[300]; arc_m4 up = arc_m4_identity();
    if (t->type == SC_MODEL) { const char *f = sc_field(t, "file", ""); if (*f) t->mesh = sc_mesh_of(s, f, SC_MODEL, 0, t); }
    else if (t->type == SC_PLANT) { t->sub = sc_name_in(type, sc_plant_names, ARC_PLANT_COUNT, ARC_PLANT_BROADLEAF); snprintf(key, sizeof key, "plant:%d:%d", t->sub, (int)sc_num(sc_field(t, "seed", NULL), 1)); t->mesh = sc_mesh_of(s, key, SC_PLANT, t->sub, t); }
    else if (t->type == SC_SHAPE) { t->sub = sc_name_in(type, sc_shape_names, SC_SHAPES, 0); snprintf(key, sizeof key, "shape:%d", t->sub); t->mesh = sc_mesh_of(s, key, SC_SHAPE, t->sub, t); up = arc_m4_translate(arc_v3_make(0, 0.5f, 0)); }
    else if (t->type == SC_ANIMALS) {
        static const float LEN[ARC_ANIMAL_COUNT] = { 1.9f, 1.3f, 2.4f, 2.4f, 1.5f, 0.6f, 0.7f, 0.6f, 0.6f, 0.6f }; t->sub = sc_name_in(type, sc_animal_names, ARC_ANIMAL_COUNT, 0);
        float l = LEN[t->sub]; t->lo = arc_v3_make(-0.25f * l, 0, -0.55f * l); t->hi = arc_v3_make(0.25f * l, 0.8f * l, 0.55f * l);
    }
    else if (t->type == SC_LIGHT) {
        t->rgb = sc_rgb(sc_field(t, "color", NULL), 0xFFE0B0); t->power = sc_num(sc_field(t, "power", NULL), 1.5f); t->range = arc_maxf(0.1f, sc_num(sc_field(t, "range", NULL), 8));
        t->angle = arc_clampf(sc_num(sc_field(t, "angle", NULL), 0), 0, 170); t->shadow = sc_num(sc_field(t, "shadow", NULL), 0) != 0; t->lo = arc_v3_make(-0.2f, -0.2f, -0.2f); t->hi = arc_v3_make(0.2f, 0.2f, 0.2f);
    }
    if (t->mesh.id) { arc_mesh_bounds(t->mesh, &t->lo, &t->hi); if (t->type == SC_SHAPE) { t->lo.y += 0.5f; t->hi.y += 0.5f; } }
    const float d = ARC_PI / 180.0f; arc_v3 r = t->it.turn;
    t->m = arc_m4_chain(5, arc_m4_translate(t->it.pos), arc_m4_rotate_y(r.y * d), arc_m4_rotate_x(r.x * d), arc_m4_rotate_z(r.z * d), arc_m4_mul(arc_m4_scale(t->it.size), up));
    return t;
}

/* ---- things ---- */
static float sc_round(float v, float per) { float r = floorf(arc_clampf(v, -1e7f, 1e7f) * per + 0.5f) / per; return r == 0 ? 0 : r; }   /* as the file will hold it: loading gives the same scene */
static void sc_tidy(arc_scene_item *t) {
    t->pos = arc_v3_make(sc_round(t->pos.x, 1000), sc_round(t->pos.y, 1000), sc_round(t->pos.z, 1000));
    float a[3] = { t->turn.x, t->turn.y, t->turn.z }; for (int k = 0; k < 3; k++) { a[k] = fmodf(a[k], 360); if (a[k] > 180) a[k] -= 360; if (a[k] < -180) a[k] += 360; a[k] = sc_round(a[k], 100); if (a[k] <= -180) a[k] = 180; }
    t->turn = arc_v3_make(a[0], a[1], a[2]);
    float z[3] = { t->size.x, t->size.y, t->size.z }; for (int k = 0; k < 3; k++) { z[k] = sc_round(z[k], 1000); if (z[k] < 0.001f) z[k] = 0.001f; }
    t->size = arc_v3_make(z[0], z[1], z[2]); t->tint &= 0xFFFFFFu;
    for (char *c = t->name; *c; c++) if ((unsigned char)*c < 32) *c = ' ';
}
int arc_scene_count(const arc_scene *s) { return s ? s->n : 0; }
const arc_scene_item *arc_scene_at(const arc_scene *s, int i) { sc_item *t = sc_at(s, i); return t ? &t->it : NULL; }
int arc_scene_add(arc_scene *s, const char *kind, arc_v3 pos) {
    if (!s || !lv_key_ok(kind) || strlen(kind) >= sizeof s->a[0].it.kind) return -1;
    if (s->n == s->cap) { int c = s->cap ? s->cap * 2 : 32; sc_item *a = (sc_item *)arc__xalloc(sizeof(sc_item) * (size_t)c); if (s->n) memcpy(a, s->a, sizeof(sc_item) * (size_t)s->n); free(s->a); s->a = a; s->cap = c; }
    sc_item *t = &s->a[s->n]; memset(t, 0, sizeof *t); snprintf(t->it.kind, sizeof t->it.kind, "%s", kind);
    t->it.id = s->next_id++; t->it.pos = pos; t->it.size = arc_v3_make(1, 1, 1); t->it.tint = 0xFFFFFF; sc_tidy(&t->it); return s->n++;
}
bool arc_scene_set_item(arc_scene *s, int i, const arc_scene_item *it) {
    sc_item *t = sc_at(s, i); if (!t || !it) return false;
    int id = t->it.id; char kind[sizeof it->kind]; memcpy(kind, t->it.kind, sizeof kind); t->it = *it; t->it.id = id; memcpy(t->it.kind, kind, sizeof kind); t->it.name[sizeof t->it.name - 1] = 0; sc_tidy(&t->it); t->ready = false; return true;
}
void arc_scene_remove(arc_scene *s, int i) { sc_item *t = sc_at(s, i); if (!t) return; lv_kv_free(&t->f); memmove(t, t + 1, sizeof(sc_item) * (size_t)(s->n - i - 1)); s->n--; }
int arc_scene_find(const arc_scene *s, const char *name) { for (int i = 0; s && name && *name && i < s->n; i++) if (!strcmp(s->a[i].it.name, name)) return i; return -1; }
int arc_scene_next(const arc_scene *s, const char *kind, int from) { for (int i = arc_maxi(from, 0); s && kind && i < s->n; i++) if (!strcmp(s->a[i].it.kind, kind)) return i; return -1; }
static int sc_of_id(const arc_scene *s, int id) { for (int i = 0; s && i < s->n; i++) if (s->a[i].it.id == id) return i; return -1; }
const char *arc_scene_field(const arc_scene *s, int i, const char *key, const char *def) { sc_item *t = sc_at(s, i); return t && key ? sc_field(t, key, def) : def; }
float arc_scene_field_num(const arc_scene *s, int i, const char *key, float def) { return sc_num(arc_scene_field(s, i, key, NULL), def); }
static bool sc_reserved(const char *k) { return !strcmp(k, "at") || !strcmp(k, "turn") || !strcmp(k, "size") || !strcmp(k, "tint") || !strcmp(k, "id"); }
void arc_scene_set_field(arc_scene *s, int i, const char *key, const char *value) { sc_item *t = sc_at(s, i); if (t && key && !sc_reserved(key)) { lv_kv_set(&t->f, key, value); t->ready = false; } }
int arc_scene_field_count(const arc_scene *s, int i) { sc_item *t = sc_at(s, i); return t ? t->f.n : 0; }
const char *arc_scene_field_key(const arc_scene *s, int i, int k) { sc_item *t = sc_at(s, i); return t && k >= 0 && k < t->f.n ? t->f.a[k].key : NULL; }
const char *arc_scene_get(const arc_scene *s, const char *key, const char *def) { int i = s && key ? lv_find(&s->set, key) : -1; return i >= 0 ? s->set.a[i].val : def; }
float arc_scene_get_num(const arc_scene *s, const char *key, float def) { return sc_num(arc_scene_get(s, key, NULL), def); }
void arc_scene_set(arc_scene *s, const char *key, const char *value) { if (s && key) lv_kv_set(&s->set, key, value); }
arc_m4 arc_scene_matrix(const arc_scene *s, int i) { sc_item *t = sc_ready(s, i); return t ? t->m : arc_m4_identity(); }
arc_mesh arc_scene_mesh(const arc_scene *s, int i) { sc_item *t = sc_ready(s, i); return t ? t->mesh : (arc_mesh){ 0 }; }
static arc_m4 sc_box_matrix(const sc_item *t) { return t->type == SC_SHAPE ? arc_m4_mul(t->m, arc_m4_translate(arc_v3_make(0, -0.5f, 0))) : t->m; }   /* lo, hi of a shape stand on its spot */
static void sc_corners(const sc_item *t, arc_v3 c[8]) { arc_m4 m = sc_box_matrix(t); for (int k = 0; k < 8; k++) c[k] = arc_m4_mul_point(m, arc_v3_make(k & 1 ? t->hi.x : t->lo.x, k & 2 ? t->hi.y : t->lo.y, k & 4 ? t->hi.z : t->lo.z)); }
bool arc_scene_bounds(const arc_scene *s, int i, arc_v3 *lo, arc_v3 *hi) {
    sc_item *t = sc_ready(s, i); if (!t) return false;
    arc_v3 c[8], a, b; sc_corners(t, c); a = b = c[0];
    for (int k = 1; k < 8; k++) { a = arc_v3_make(arc_minf(a.x, c[k].x), arc_minf(a.y, c[k].y), arc_minf(a.z, c[k].z)); b = arc_v3_make(arc_maxf(b.x, c[k].x), arc_maxf(b.y, c[k].y), arc_maxf(b.z, c[k].z)); }
    if (lo) *lo = a;
    if (hi) *hi = b;
    return true;
}
/* own: also things without a mesh (lights, markers, herds), by the box the editor shows them with */
static int sc_ray(const arc_scene *s, arc_v3 o, arc_v3 d, float max_t, bool own, const uint8_t *skip, arc_hit *h) {
    int best = -1; arc_hit bh; memset(&bh, 0, sizeof bh); bh.t = max_t;
    for (int i = 0; s && i < s->n; i++) {
        arc_v3 lo, hi; arc_hit k; sc_item *t = sc_ready(s, i); if ((skip && skip[i]) || arc__scene_edit_hides(s, t->it.id) || (!t->mesh.id && !own)) continue;
        arc_scene_bounds(s, i, &lo, &hi); if (!arc_ray_box(o, d, lo, hi, bh.t, &k)) continue;
        if (t->mesh.id && !arc_ray_mesh(t->mesh, t->m, o, d, bh.t, &k)) continue;
        if (k.t < bh.t) { bh = k; best = i; }
    }
    if (h) { *h = bh; h->hit = best >= 0; h->user = best >= 0 ? (uint32_t)s->a[best].it.id : 0; }
    return best;
}
int arc_scene_ray(const arc_scene *s, arc_v3 o, arc_v3 d, float max_t, arc_hit *h) { return sc_ray(s, o, d, max_t, false, NULL, h); }

/* ---- using it ---- */
void arc_scene_draw(const arc_scene *s) {
    for (int i = 0; s && i < s->n; i++) {
        sc_item *t = sc_ready(s, i); if (arc__scene_edit_hides(s, t->it.id)) continue;
        if (t->mesh.id) arc_draw_mesh(t->mesh, t->m, t->it.tint);
        else if (t->type == SC_ANIMALS && !s->herds_used) {   /* nobody brings them to life: they stand there */
            int n = arc_clampi((int)sc_num(sc_field(t, "count", NULL), 1), 1, 64);
            for (int k = 0; k < n; k++) { float a = (float)k * 2.4f, d = 1.7f * arc_sqrtf((float)k); arc_draw_animal((arc_animal_kind)t->sub, k, arc_m4_mul(arc_m4_mul(arc_m4_translate(arc_v3_make(arc_sinf(a) * d, 0, arc_cosf(a) * d)), t->m), arc_m4_rotate_y((float)k * 0.9f)), arc_animal_pose(0, 0, 0)); }
        }
        else if (t->type == SC_LIGHT && t->power > 0) {
            int fl = t->shadow ? ARC_LIGHT_SHADOW : 0;
            if (t->angle <= 0) arc_light_point_ex(t->it.pos, t->rgb, t->power, t->range, fl);
            else arc_light_spot_ex(t->it.pos, arc_v3_norm(arc_m4_mul_dir(t->m, arc_v3_make(0, -1, 0))), t->rgb, t->power, t->range, t->angle * 0.35f * ARC_PI / 180.0f, t->angle * 0.5f * ARC_PI / 180.0f, fl);
        }
    }
    arc__scene_edit_draw(s);
}
int arc_scene_solids(const arc_scene *s, arc_physics w) {
    int n = 0;
    for (int i = 0; s && i < s->n; i++) {
        sc_item *t = sc_ready(s, i); const char *so = sc_field(t, "solid", "auto"); if (!t->mesh.id || !strcmp(so, "no") || !strcmp(so, "0")) continue;
        bool tree = t->type == SC_PLANT && t->sub >= ARC_PLANT_BROADLEAF && t->sub <= ARC_PLANT_PALM; if (t->type == SC_PLANT && !tree) continue;
        bool box = !strcmp(so, "box") || (t->type == SC_SHAPE && t->sub == 0 && strcmp(so, "mesh"));
        if (!box && !tree) { arc_physics_add_mesh(w, t->mesh, t->m); n++; continue; }
        const float d = ARC_PI / 180.0f; arc_v3 r = t->it.turn, z = t->it.size; arc_body_desc b; memset(&b, 0, sizeof b); b.type = ARC_BODY_STATIC; b.user = (uint32_t)t->it.id;
        b.rot = arc_quat_mul(arc_quat_mul(arc_quat_axis_angle(arc_v3_make(0, 1, 0), r.y * d), arc_quat_axis_angle(arc_v3_make(1, 0, 0), r.x * d)), arc_quat_axis_angle(arc_v3_make(0, 0, 1), r.z * d));
        if (tree) { float wide = 0.035f * (t->hi.y - t->lo.y) * z.x; b.shape = ARC_SHAPE_CAPSULE; b.size = arc_v3_make(arc_clampf(wide, 0.08f, 0.6f), 1.5f, 0); b.pos = arc_v3_add(t->it.pos, arc_v3_make(0, 1.5f, 0)); }
        else { b.shape = ARC_SHAPE_BOX; b.size = arc_v3_make((t->hi.x - t->lo.x) * 0.5f * z.x, (t->hi.y - t->lo.y) * 0.5f * z.y, (t->hi.z - t->lo.z) * 0.5f * z.z); b.pos = arc_m4_mul_point(sc_box_matrix(t), arc_v3_scale(arc_v3_add(t->lo, t->hi), 0.5f)); }
        if (arc_physics_add(w, &b)) n++;
    }
    return n;
}
int arc__scene_herds(const arc_scene *cs, arc_fauna_group *out, float *yaw, int max) {
    arc_scene *s = (arc_scene *)(uintptr_t)cs; int n = 0; if (s) s->herds_used = true;
    for (int i = 0; s && out && i < s->n && n < max; i++) {
        sc_item *t = sc_ready(s, i); if (t->type != SC_ANIMALS) continue;
        if (yaw) yaw[n] = t->it.turn.y;
        out[n++] = (arc_fauna_group){ (arc_animal_kind)t->sub, (int)sc_num(sc_field(t, "count", NULL), 1), t->it.pos, sc_num(sc_field(t, "range", NULL), 15) };
    }
    return n;
}
uint32_t arc__scene_herds_hash(const arc_scene *s) {
    uint32_t h = 2166136261u;
    for (int i = 0; s && i < s->n; i++) {
        const sc_item *t = sc_ready(s, i); if (t->type != SC_ANIMALS) continue;
        float v[6] = { (float)t->sub, t->it.pos.x, t->it.pos.z, t->it.turn.y, sc_num(sc_field(t, "count", NULL), 1), sc_num(sc_field(t, "range", NULL), 15) };
        const uint8_t *b = (const uint8_t *)v; for (size_t k = 0; k < sizeof v; k++) { h ^= b[k]; h *= 16777619u; }
    }
    return h;
}
int arc_scene_herds(const arc_scene *s, arc_fauna_group *out, int max) { return arc__scene_herds(s, out, NULL, max); }

/* ---- text ---- */
static void sc_nums(lv_buf *w, const char *key, arc_v3 v, int dec, bool one) {
    char b[120]; float a[3] = { v.x, v.y, v.z }; int n = snprintf(b, sizeof b, " %s=", key);
    for (int k = 0; k < (one ? 1 : 3); k++) { char f[32]; int m = snprintf(f, sizeof f, "%.*f", dec, (double)a[k]); while (m > 1 && f[m - 1] == '0') f[--m] = 0; if (f[m - 1] == '.') f[--m] = 0; if (!strcmp(f, "-0")) strcpy(f, "0"); n += snprintf(b + n, sizeof b - (size_t)n, "%s%s", k ? "," : "", f); }
    lv_puts(w, b);
}
static void sc_put_item(lv_buf *w, const sc_item *t, bool ids) {
    char b[48]; const arc_scene_item *it = &t->it; lv_puts(w, it->kind);
    if (*it->name) { lv_puts(w, " "); lv_put(w, "\"", 1); for (const char *c = it->name; *c; c++) { if (*c == '"' || *c == '\\') lv_put(w, "\\", 1); lv_put(w, c, 1); } lv_put(w, "\"", 1); }
    sc_nums(w, "at", it->pos, 3, false);
    if (it->turn.x != 0 || it->turn.z != 0) sc_nums(w, "turn", it->turn, 2, false); else if (it->turn.y != 0) sc_nums(w, "turn", arc_v3_make(it->turn.y, 0, 0), 2, true);
    if (it->size.x != 1 || it->size.y != 1 || it->size.z != 1) sc_nums(w, "size", it->size, 3, it->size.x == it->size.y && it->size.y == it->size.z);
    if (it->tint != 0xFFFFFF) { snprintf(b, sizeof b, " tint=%06x", (unsigned)it->tint); lv_puts(w, b); }
    for (int k = 0; k < t->f.n; k++) { lv_puts(w, " "); lv_puts(w, t->f.a[k].key); lv_puts(w, "="); lv_put_value(w, t->f.a[k].val); }
    if (ids) { snprintf(b, sizeof b, " id=%d", it->id); lv_puts(w, b); }
    lv_puts(w, "\n");
}
static char *sc_text(const arc_scene *s, bool ids, size_t *len) {
    lv_buf w = { 0, 0, 0 }; lv_puts(&w, "arcscene 1\n");
    if (s) { lv_put_kvline(&w, &s->set); for (int i = 0; i < s->n; i++) sc_put_item(&w, &s->a[i], ids); }
    if (len) *len = w.n;
    return w.b;
}
char *arc_scene_text(const arc_scene *s, size_t *len) { return sc_text(s, false, len); }
static int sc_read_nums(const char *v, float a[3]) {   /* "1", "1,2,3": how many, 0 = not numbers */
    int n = 0; for (;;) { char *e = NULL; if (n == 3) return 0; float f = strtof(v, &e); if (e == v || !(f > -1e7f && f < 1e7f)) return 0; a[n++] = f; if (!*e) return n; if (*e != ',') return 0; v = e + 1; }
}
static const char *sc_line(arc_scene *s, lv_cur *c) {   /* NULL = fine, else why not */
    char kind[64], key[64], val[1024]; if (!lv_key(c, kind, sizeof kind)) return "expected a setting (name = value) or a thing (kind at=x,y,z ...)";
    lv_ws(c);
    if (c->p < c->e && *c->p == '=') { c->p++; if (!lv_value(c, val, sizeof val) || !lv_at_end(c)) return "a setting's value is missing, has an unclosed quote, or has more after it"; lv_kv_set(&s->set, kind, val); return NULL; }
    int i = arc_scene_add(s, kind, arc_v3_make(0, 0, 0)); if (i < 0) return "a kind is a word of up to 23 letters, digits or _";
    sc_item *t = &s->a[i]; float a[3]; int n;
    if (c->p < c->e && *c->p == '"') { if (!lv_value(c, val, sizeof val)) return "the name has an unclosed quote"; snprintf(t->it.name, sizeof t->it.name, "%.31s", val); }
    while (!lv_at_end(c)) {
        if (!lv_key(c, key, sizeof key) || c->p >= c->e || *c->p != '=') return "fields are name=value";
        c->p++; if (!lv_value(c, val, sizeof val)) return "a field's value is missing or has an unclosed quote";
        if (!strcmp(key, "at")) { if (sc_read_nums(val, a) != 3) return "at= needs x,y,z"; t->it.pos = arc_v3_make(a[0], a[1], a[2]); }
        else if (!strcmp(key, "turn")) { n = sc_read_nums(val, a); if (n != 1 && n != 3) return "turn= needs one angle or three (pitch,yaw,roll)"; t->it.turn = n == 1 ? arc_v3_make(0, a[0], 0) : arc_v3_make(a[0], a[1], a[2]); }
        else if (!strcmp(key, "size")) { n = sc_read_nums(val, a); if (n != 1 && n != 3) return "size= needs one number or three"; t->it.size = n == 1 ? arc_v3_make(a[0], a[0], a[0]) : arc_v3_make(a[0], a[1], a[2]); }
        else if (!strcmp(key, "tint")) t->it.tint = sc_rgb(val, 0xFFFFFF);
        else if (!strcmp(key, "id")) { t->it.id = atoi(val); if (t->it.id >= s->next_id) s->next_id = t->it.id + 1; }
        else lv_kv_set(&t->f, key, val);
    }
    sc_tidy(&t->it); return NULL;
}
static bool sc_parse_into(arc_scene *s, const char *text, size_t len, const char *name) {   /* s: empty */
    const char *p = text, *e = text + len, *why = NULL; int line = 0; bool header = false;
    while (p < e && !why) {
        const char *ls = p; while (p < e && *p != '\n') p++;
        const char *le = p; if (p < e) p++;
        if (le > ls && le[-1] == '\r') le--;
        line++; lv_cur c = { ls, le }; lv_ws(&c); if (c.p >= c.e || *c.p == '#') continue;
        if (!header) { int v = 0; if (le - c.p < 10 || strncmp(c.p, "arcscene ", 9)) why = "the first line must be \"arcscene 1\""; else { c.p += 9; if (!lv_int(&c, &v) || v != 1) why = "this file is a newer arcscene version"; header = true; } continue; }
        why = sc_line(s, &c);
    }
    if (!header && !why) why = "empty: the first line must be \"arcscene 1\"";
    if (why) { snprintf(g_sc_err, sizeof g_sc_err, "%s:%d: %s", name && *name ? name : "scene", line, why); sc_clear(s); return false; }
    g_sc_err[0] = 0; return true;
}
arc_scene *arc_scene_parse(const char *text, size_t len, const char *name) { arc_scene *s = arc_scene_new(); if (!sc_parse_into(s, text ? text : "", text ? len : 0, name)) { arc_scene_free(s); return NULL; } return s; }
static bool sc_replace(arc_scene *s, const char *text, size_t len, const char *name) {   /* in place; the meshes stay loaded. A text with mistakes changes nothing */
    arc_scene *n = arc_scene_parse(text, len, name); if (!n) return false;
    sc_clear(s); free(s->a); s->set = n->set; s->a = n->a; s->n = n->n; s->cap = n->cap; s->next_id = arc_maxi(s->next_id, n->next_id);
    memset(&n->set, 0, sizeof n->set); n->a = NULL; n->n = n->cap = 0; arc_scene_free(n); return true;
}

/* ---- files ---- */
static void sc_watch(arc_scene *s) {
    for (int i = 0; s->hot < 0 && i < 16; i++) if (!g_sc_hot[i]) { g_sc_hot[i] = s; s->hot = i; }
    if (s->hot >= 0) arc__hot_watch(ARC__HOT_SCENE, (uint32_t)s->hot, s->path);
}
arc_scene *arc_scene_load(const char *path) {
    size_t n = 0; char *t = path && arc_file_listed(path) ? lv_read_file(path, &n) : NULL; if (!t) { snprintf(g_sc_err, sizeof g_sc_err, "%s: cannot read the file", path ? path : "(null)"); return NULL; }
    arc_scene *s = arc_scene_parse(t, n, path); free(t); if (s) { snprintf(s->path, sizeof s->path, "%s", path); sc_watch(s); } return s;
}
bool arc_scene_reload(arc_scene *s) {
    if (!s) return false;
    size_t n = 0; char *t = *s->path ? lv_read_file(s->path, &n) : NULL; if (!t) { snprintf(g_sc_err, sizeof g_sc_err, "%s: cannot read the file", s->path); return false; }
    bool ok = sc_replace(s, t, n, s->path); free(t); if (ok) { s->reloaded = true; arc__scene_edit_reloaded(s); sc_watch(s); } return ok;
}
bool arc_scene_reloaded(arc_scene *s) { bool r = s && s->reloaded; if (s) s->reloaded = false; return r; }
bool arc_scene_save(arc_scene *s, const char *path) {
    if (!s) return false;
    const char *pp = path && *path ? path : s->path; if (!*pp) { snprintf(g_sc_err, sizeof g_sc_err, "arc_scene_save: no path"); return false; }
    size_t n = 0; char *t = sc_text(s, false, &n); bool ok = arc_file_write(pp, t, n); free(t); if (!ok) { snprintf(g_sc_err, sizeof g_sc_err, "%s: cannot write the file", pp); return false; }
    if (pp != s->path) snprintf(s->path, sizeof s->path, "%s", pp);
    sc_watch(s); return true;
}
const char *arc_scene_path(const arc_scene *s) { return s ? s->path : ""; }
bool arc__scene_hot_reload(uint32_t id, const char *path) { (void)path; return id < 16 && g_sc_hot[id] && arc_scene_reload(g_sc_hot[id]); }

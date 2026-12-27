/* ARC 0.10.64 morph targets, "blend shapes" (included by arc_gfx.c): named changes of a mesh's shape - smile, blink, jaw open -
   mixed by weight. The shapes are kept as the vertices they move (shared by every copy of the mesh); each mesh has its weights
   and, once one is not zero, its own rest vertices. A changed face is mixed on the CPU when it is next drawn, and only then. */
#define MORPH_MAX 256      /* shapes of one mesh */

static arc__morph *morph_ref(arc__morph *M) { if (M) M->refs++; return M; }
void arc__morph_release(arc__morph *M) {
    if (!M || --M->refs > 0) return;
    for (int i = 0; i < M->n; i++) { free(M->s[i].idx); free(M->s[i].d); }
    free(M->s); free(M);
}
static void morph_drop(arc__mesh_rec *m) { arc__morph_release(m->morph); free(m->mw); free(m->mbase); m->morph = NULL; m->mw = NULL; m->mbase = NULL; m->mdirty = false; }
/* "MRPH" block (after its 8-byte head): u32 count, then per shape char name[32], f32 scale, u32 vertices, and 16 bytes for each:
   u32 vertex, s16 move[3] (/ 32767 * scale), s8 normal change[3] (/ 64), a zero */
arc__morph *arc__morph_parse(const uint8_t *d, size_t n, int vc) {
    uint32_t k; if (n < 4) return NULL;
    memcpy(&k, d, 4); if (!k || k > MORPH_MAX) return NULL;
    arc__morph *M = (arc__morph *)arc__xalloc(sizeof *M); M->refs = 1; M->n = 0; M->s = (arc__morph_shape *)arc__xalloc(sizeof(arc__morph_shape) * k);
    size_t at = 4;
    for (uint32_t i = 0; i < k; i++) {
        uint32_t c; float scale; if (at + 40 > n) break;
        arc__morph_shape *s = &M->s[i]; memcpy(s->name, d + at, 31); s->name[31] = 0; memcpy(&scale, d + at + 32, 4); memcpy(&c, d + at + 36, 4); at += 40;
        if ((size_t)c > (n - at) / 16 || !(scale >= 0 && scale < 1e9f)) break;
        s->count = 0; s->idx = (uint32_t *)arc__xalloc(sizeof(uint32_t) * (c + 1u)); s->d = (float *)arc__xalloc(sizeof(float) * 6 * (c + 1u)); M->n++;
        for (uint32_t e = 0; e < c; e++, at += 16) {
            uint32_t v; int16_t p[3]; memcpy(&v, d + at, 4); memcpy(p, d + at + 4, 6); if (v >= (uint32_t)vc) continue;
            float *o = s->d + (size_t)s->count * 6; s->idx[s->count++] = v;
            for (int a = 0; a < 3; a++) { o[a] = (float)p[a] / 32767.0f * scale; o[3 + a] = (float)(int8_t)d[at + 10 + (size_t)a] / 64.0f; }
        }
    }
    if (M->n != (int)k) { arc__morph_release(M); return NULL; }
    return M;
}
static void morph_give(arc__mesh_rec *m, arc__morph *M) {   /* the mesh takes this reference */
    morph_drop(m); if (!M) return;
    m->morph = M; m->mw = (float *)arc__xalloc(sizeof(float) * (size_t)(M->n + 1)); memset(m->mw, 0, sizeof(float) * (size_t)(M->n + 1));
}
void arc__morph_apply(uint32_t id) {
    arc__mesh_rec *m = &arc__meshes[id]; m->mdirty = false; if (!m->morph) return;
    size_t bytes = sizeof(arc_vertex) * (size_t)m->vcount;
    if (!m->mbase) { m->mbase = (arc_vertex *)arc__xalloc(bytes); memcpy(m->mbase, m->v, bytes); } else memcpy(m->v, m->mbase, bytes);
    for (int i = 0; i < m->morph->n; i++) {
        const arc__morph_shape *s = &m->morph->s[i]; float w = m->mw[i]; if (w == 0) continue;
        for (int e = 0; e < s->count; e++) { arc_vertex *v = &m->v[s->idx[e]]; const float *d = s->d + (size_t)e * 6; v->px += d[0] * w; v->py += d[1] * w; v->pz += d[2] * w; v->nx += d[3] * w; v->ny += d[4] * w; v->nz += d[5] * w; }
    }
    for (int i = 0; i < m->morph->n; i++) {
        const arc__morph_shape *s = &m->morph->s[i]; if (m->mw[i] == 0) continue;
        for (int e = 0; e < s->count; e++) { arc_vertex *v = &m->v[s->idx[e]]; arc_v3 k = arc_v3_make(v->nx, v->ny, v->nz); float l = arc_v3_len(k); if (l > 1e-6f) { v->nx = k.x / l; v->ny = k.y / l; v->nz = k.z / l; } }
    }
    mesh_bounds(m);
    if (arc__gfx->mesh_update) arc__gfx->mesh_update(id, m->v, m->vcount);
}
static int morph_find(const arc__mesh_rec *m, const char *name) { for (int i = 0; m->morph && i < m->morph->n; i++) if (!strcmp(m->morph->s[i].name, name)) return i; return -1; }
/* the i-th different name over the mesh and its parts, or NULL; *total: how many there are */
static const char *morph_nth(uint32_t base, int want, int *total) {
    int k = 0;
    for (uint32_t p = base; p; p = p == base ? arc__mesh_first_part(base) : arc__meshes[p].part_next) {
        const arc__mesh_rec *m = &arc__meshes[p]; if (!m->morph) continue;
        for (int i = 0; i < m->morph->n; i++) {
            const char *nm = m->morph->s[i].name; bool before = morph_find(m, nm) != i;
            for (uint32_t q = base; q != p && !before; q = q == base ? arc__mesh_first_part(base) : arc__meshes[q].part_next) before = morph_find(&arc__meshes[q], nm) >= 0;
            if (before) continue;
            if (k++ == want) return nm;
        }
    }
    if (total) *total = k;
    return NULL;
}
int arc_mesh_morph_count(arc_mesh m) { int n = 0; if (mesh_ok(m)) morph_nth(m.id, -1, &n); return n; }
const char *arc_mesh_morph_name(arc_mesh m, int i) { const char *s = mesh_ok(m) && i >= 0 ? morph_nth(m.id, i, NULL) : NULL; return s ? s : ""; }
bool arc_mesh_set_morph(arc_mesh m, const char *name, float weight) {
    if (!mesh_ok(m) || !name || !(weight > -100 && weight < 100)) return false;
    bool got = false;
    for (uint32_t p = m.id; p; p = p == m.id ? arc__mesh_first_part(m.id) : arc__meshes[p].part_next) {
        arc__mesh_rec *r = &arc__meshes[p]; int i = morph_find(r, name); if (i < 0) continue;
        got = true; if (r->mw[i] != weight) { r->mw[i] = weight; r->mdirty = true; }
    }
    if (!got && !arc__meshes[m.id].pending) arc__hint("morph-name", "arc_mesh_set_morph: mesh \"%s\" has no shape called \"%s\" (arc_mesh_morph_name lists them)", g_mname[m.id], name);
    return got;
}
float arc_mesh_morph(arc_mesh m, const char *name) {
    if (mesh_ok(m) && name) for (uint32_t p = m.id; p; p = p == m.id ? arc__mesh_first_part(m.id) : arc__meshes[p].part_next) { int i = morph_find(&arc__meshes[p], name); if (i >= 0) return arc__meshes[p].mw[i]; }
    return 0;
}
bool arc_mesh_add_morph(arc_mesh mh, const char *name, const arc_vertex *shape, int vcount) {
    if (!mesh_ok(mh) || !shape || !name || !name[0]) return false;
    arc__mesh_rec *m = &arc__meshes[mh.id]; if (vcount != m->vcount) { arc_log("arc_mesh_add_morph: %d vertices given, the mesh has %d", vcount, m->vcount); return false; }
    arc__morph *old = m->morph; int n = old ? old->n : 0; if (n >= MORPH_MAX || morph_find(m, name) >= 0) { arc_log("arc_mesh_add_morph: \"%s\": there already, or more than %d", name, MORPH_MAX); return false; }
    if (m->mdirty) arc__morph_apply(mh.id);
    const arc_vertex *b = m->mbase ? m->mbase : m->v;
    arc_vertex *t = (arc_vertex *)arc__xalloc(sizeof(arc_vertex) * (size_t)vcount); memcpy(t, shape, sizeof(arc_vertex) * (size_t)vcount); mesh_auto_normals(t, vcount, m->idx, m->icount);
    /* copies share the shapes: a set of our own, longer by one */
    arc__morph *M = (arc__morph *)arc__xalloc(sizeof *M); M->refs = 1; M->n = n + 1; M->s = (arc__morph_shape *)arc__xalloc(sizeof(arc__morph_shape) * (size_t)(n + 1));
    for (int i = 0; i < n; i++) {
        M->s[i] = old->s[i]; size_t c = (size_t)old->s[i].count + 1;
        M->s[i].idx = (uint32_t *)arc__xalloc(sizeof(uint32_t) * c); memcpy(M->s[i].idx, old->s[i].idx, sizeof(uint32_t) * (c - 1)); M->s[i].d = (float *)arc__xalloc(sizeof(float) * 6 * c); memcpy(M->s[i].d, old->s[i].d, sizeof(float) * 6 * (c - 1));
    }
    arc__morph_shape *s = &M->s[n]; memset(s, 0, sizeof *s); snprintf(s->name, sizeof s->name, "%s", name);
    s->idx = (uint32_t *)arc__xalloc(sizeof(uint32_t) * (size_t)(vcount + 1)); s->d = (float *)arc__xalloc(sizeof(float) * 6 * (size_t)(vcount + 1));
    for (int i = 0; i < vcount; i++) {
        float d[6] = { t[i].px - b[i].px, t[i].py - b[i].py, t[i].pz - b[i].pz, t[i].nx - b[i].nx, t[i].ny - b[i].ny, t[i].nz - b[i].nz }; bool any = false; for (int k = 0; k < 6; k++) any = any || fabsf(d[k]) > 1e-7f;
        if (any) { s->idx[s->count] = (uint32_t)i; memcpy(s->d + (size_t)s->count++ * 6, d, sizeof d); }
    }
    free(t); float *w = (float *)arc__xalloc(sizeof(float) * (size_t)(n + 2)); memset(w, 0, sizeof(float) * (size_t)(n + 2)); if (n) memcpy(w, m->mw, sizeof(float) * (size_t)n);
    free(m->mw); m->mw = w; m->morph = M; arc__morph_release(old); return true;
}

/* ---- copies: the same mesh with a face of its own; the pictures are shared ---- */
static int g_copies;   /* meshes made by arc_mesh_copy that are still tied to another */
static uint32_t *copy_slot(arc__mesh_rec *m, int i) { return i == 0 ? &m->texture : i == 4 ? &m->glow_tex : &m->mat_tex[i - 1]; }
static bool copy_owns(const arc__mesh_rec *m, int i) { return i == 0 ? m->owns_texture : i == 4 ? m->glow_owned : (m->mat_owns >> (i - 1) & 1) != 0; }
static void copy_own(arc__mesh_rec *m, int i, bool on) { if (i == 0) m->owns_texture = on; else if (i == 4) m->glow_owned = on; else if (on) m->mat_owns |= (uint8_t)(1 << (i - 1)); else m->mat_owns &= (uint8_t)~(1 << (i - 1)); }
static uint32_t copy_one(uint32_t src) {
    const arc__mesh_rec *s = &arc__meshes[src]; arc_mesh c = mesh_create(s->mbase ? s->mbase : s->v, s->vcount, s->idx, s->icount, (const arc_skin_vertex *)s->skin); if (!c.id) return 0;
    arc__mesh_rec *m = &arc__meshes[c.id], fresh = *m; *m = *s;
    m->v = fresh.v; m->idx = fresh.idx; m->skin = fresh.skin; m->lo = fresh.lo; m->hi = fresh.hi; m->jbox = NULL; m->part_next = m->part_of = 0; m->pending = 0; m->pend_set = 0;
    for (int i = 0; i < 5; i++) copy_own(m, i, false);
    m->copy_of = s->copy_of ? s->copy_of : src; g_copies++;
    m->morph = NULL; m->mw = NULL; m->mbase = NULL; m->mdirty = false;
    if (s->morph) { morph_give(m, morph_ref(s->morph)); memcpy(m->mw, s->mw, sizeof(float) * (size_t)s->morph->n); for (int i = 0; i < s->morph->n; i++) if (m->mw[i] != 0) m->mdirty = true; }
    memcpy(g_mname[c.id], g_mname[src], sizeof g_mname[0]); return c.id;
}
arc_mesh arc_mesh_copy(arc_mesh src) {
    arc_mesh none = { 0 }; if (!mesh_ok(src)) return none;
    if (!arc__meshes[src.id].vcount) { arc_log("arc_mesh_copy: \"%s\" is still loading (arc_mesh_ready)", g_mname[src.id]); return none; }
    arc_mesh c = { copy_one(src.id) }; if (!c.id) return none;
    EACH_PART(p, src.id) { uint32_t q = copy_one(p); if (q) part_append(c.id, q); }
    return c;
}
/* a mesh is going: the pictures it owned pass to a copy that shows them, and the other copies follow that one */
static void copy_source_gone(uint32_t id) {
    arc__mesh_rec *m = &arc__meshes[id]; if (m->copy_of) { m->copy_of = 0; g_copies--; return; }
    uint32_t heir = 0; if (!g_copies) return;
    for (uint32_t q = 1; q < ARC__MAX_MESHES; q++) {
        arc__mesh_rec *c = &arc__meshes[q]; if (!c->used || c->copy_of != id) continue;
        if (!heir) { heir = q; c->copy_of = 0; g_copies--; } else c->copy_of = heir;
    }
    for (int i = 0; heir && i < 5; i++) {
        uint32_t t = *copy_slot(m, i); if (!t || !copy_owns(m, i)) continue;
        for (uint32_t q = heir; q < ARC__MAX_MESHES; q++) { arc__mesh_rec *c = &arc__meshes[q]; if (c->used && (q == heir || c->copy_of == heir) && *copy_slot(c, i) == t) { copy_own(c, i, true); copy_own(m, i, false); break; } }
    }
}
/* hot reload: `id` has new data; its copies follow (was: the pictures it had before) */
static void morph_carry(arc__mesh_rec *m, const arc__morph *old, const float *w) {   /* the weights, by name */
    for (int i = 0; old && w && i < old->n; i++) { int k = w[i] != 0 ? morph_find(m, old->s[i].name) : -1; if (k >= 0) { m->mw[k] = w[i]; m->mdirty = true; } }
}
static void copy_source_changed(uint32_t id, const uint32_t was[5]) {
    if (!g_copies) return;
    const arc__mesh_rec *s = &arc__meshes[id];
    for (uint32_t q = 1; q < ARC__MAX_MESHES; q++) {
        arc__mesh_rec *c = &arc__meshes[q]; if (!c->used || c->copy_of != id) continue;
        const arc_vertex *b = s->mbase ? s->mbase : s->v; size_t nv = sizeof(arc_vertex) * (size_t)s->vcount, ni = sizeof(uint32_t) * (size_t)s->icount;
        arc__gfx->mesh_destroy(q); if (!arc__gfx->mesh_create(q, b, s->vcount, s->idx, s->icount, s->skin)) { arc__gfx->mesh_create(q, c->v, c->vcount, c->idx, c->icount, c->skin); continue; }
        free(c->v); free(c->idx); free(c->skin); free(c->jbox); c->jbox = NULL; c->occ = 0; c->v = (arc_vertex *)arc__xalloc(nv); memcpy(c->v, b, nv); c->idx = (uint32_t *)arc__xalloc(ni); memcpy(c->idx, s->idx, ni); c->skin = NULL;
        if (s->skin) { c->skin = (uint8_t *)arc__xalloc((size_t)s->vcount * 8); memcpy(c->skin, s->skin, (size_t)s->vcount * 8); }
        c->vcount = s->vcount; c->icount = s->icount; c->joints = s->joints; c->lo = s->lo; c->hi = s->hi;
        if (!c->has_mat && s->has_mat) { c->has_mat = true; memcpy(c->mat, s->mat, sizeof c->mat); }
        for (int i = 0; i < 5; i++) if (!copy_owns(c, i) && *copy_slot(c, i) == was[i]) *copy_slot(c, i) = *copy_slot(&arc__meshes[id], i);
        arc__morph *old = c->morph; float *w = c->mw; c->morph = NULL; c->mw = NULL; free(c->mbase); c->mbase = NULL; c->mdirty = false;
        morph_give(c, morph_ref(s->morph)); if (c->morph) morph_carry(c, old, w);
        arc__morph_release(old); free(w);
    }
}

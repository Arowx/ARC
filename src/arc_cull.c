/* ARC 0.10.67 culling (included by arc_gfx.c, before gfx_end_mode): which mesh instances of a pass can be seen at all.
   1. Out of view: a sphere round each instance against the view's six planes. Always on.
   2. Hidden behind others (arc_set_occlusion_culling): the biggest solid meshes near the camera are drawn, on the CPU, into a small
      depth picture; whatever lies wholly behind it is left out. No GPU answer is waited for, so it is the same on every
      renderer and never a frame late.
   The colour passes draw a batch's first `vis` instances; its shadows are cast by all of them. Every step errs towards
   drawing: the picture's outlines are taken in by a pixel, an instance's box is as big as it can be. */
#define OC_W 256
#define OC_H 160
#define OC_T 8                      /* a tile of the coarse picture */
#define OC_MAX 64                   /* occluders of a pass, and their triangles together */
#define OC_TRIS 12000
static struct {
    float (*tri)[9]; int ntri, ctri;
    bool on, off, view_off;   /* off, view_off: the `cull` command and --no-cull */
    uint8_t *hide; int cap;
    float key[OC_W * OC_H], far_[OC_W * OC_H], tile[(OC_W / OC_T) * (OC_H / OC_T)];   /* how near: 1 / w, or -z without perspective; 0 = nothing there */
    uint8_t l[OC_W * OC_H], r[OC_W * OC_H], u[OC_W * OC_H], d[OC_W * OC_H];   /* how far the surfaces reach past a pixel's centre: rows, then columns */
    int out_n, hid_n, occ_n, occ_tris;
} OC;
typedef struct { float s; int i, tris; } oc_cand;

void arc_set_occlusion_culling(bool on) { OC.on = on; }
bool arc_occlusion_culling(void) { return OC.on && !OC.off; }
void arc__cull_command(int argc, const char **argv) {
    if (argc > 1 && !strcmp(argv[1], "off")) OC.off = OC.view_off = true;
    else if (argc > 1 && !strcmp(argv[1], "on")) OC.off = OC.view_off = false;
    else if (argc > 1 && !strcmp(argv[1], "view")) { OC.off = true; OC.view_off = false; }
    printf("ARC cull view=%s occlusion=%s out_of_view=%d hidden=%d occluders=%d occluder_triangles=%d shadow_casters=%d shadow_left_out=%d\n", OC.view_off ? "off" : "on", OC.on && !OC.off ? "on" : "off", OC.out_n, OC.hid_n, OC.occ_n, OC.occ_tris, R.stats.shadow_casters, R.stats.shadow_skipped);
}
void arc_mesh_set_occluder(arc_mesh m, int mode) { if (mesh_ok(m)) { arc__meshes[m.id].occ_user = (int8_t)(mode > 0 ? 1 : mode < 0 ? -1 : 0); EACH_PART(p, m.id) arc__meshes[p].occ_user = arc__meshes[m.id].occ_user; } }

static bool oc_tex_solid(uint32_t id) {   /* no holes in it */
    if (!id) return true;
    arc__tex_rec *t = &arc__textures[id]; if (!t->used || t->target || t->pending) return false;
    if (!t->solid) {
        bool ok = false;
        if (t->rgba) { ok = true; for (size_t i = 0, n = (size_t)t->w * (size_t)t->h; i < n && ok; i++) ok = t->rgba[i * 4 + 3] >= 128; }
        else if (t->fmt != ARC_TEXFMT_RGBA8) ok = t->avg[3] == 255;
        t->solid = ok ? 1 : 2;
    }
    return t->solid == 1;
}
/* 0.11.5 a batch with no holes: no cut-out texture, nothing dissolving, no outline hull. A shadow map then needs no pixel shader */
bool arc__tex_solid(uint32_t id) { return oc_tex_solid(id); }
bool arc__shadow_solid(const arc__mesh_batch *mb) { const arc__mesh_rec *m = &arc__meshes[mb->mesh]; return !(mb->has & ARC__HAS_HOLES) && (m->layers_tex || oc_tex_solid(m->texture)); }
static bool oc_mesh_solid(uint32_t id) {
    arc__mesh_rec *m = &arc__meshes[id]; if (m->occ_user) return m->occ_user > 0 && !m->skin && !m->shader;
    if (m->skin || m->shader || m->see > 0 || m->layers_mode || m->icount > 3 * 12000) return false;
    if (!m->occ) { m->occ = 1; for (int i = 0; i < m->vcount; i++) if ((m->v[i].color >> 24) < 255) { m->occ = 2; break; } }
    return m->occ == 1 && (m->layers_tex || oc_tex_solid(m->texture));
}
/* the box of a posed mesh: each joint's own vertices' box, moved by its matrix (a vertex lies between its joints' boxes) */
static void oc_joint_boxes(arc__mesh_rec *m) {
    if (m->jbox) return;
    int n = m->joints; if (n < 1) return;
    m->jbox = (float *)arc__xalloc(sizeof(float) * 6 * (size_t)n); for (int j = 0; j < n; j++) for (int k = 0; k < 3; k++) { m->jbox[j * 6 + k] = 1e30f; m->jbox[j * 6 + 3 + k] = -1e30f; }
    for (int i = 0; i < m->vcount; i++) for (int b = 0; b < 4; b++) {
        const uint8_t *s = m->skin + (size_t)i * 8; if (!s[4 + b] || s[b] >= n) continue;
        float *q = m->jbox + s[b] * 6; const float *p = &m->v[i].px; for (int k = 0; k < 3; k++) { q[k] = arc_minf(q[k], p[k]); q[3 + k] = arc_maxf(q[3 + k], p[k]); }
    }
}
static bool oc_box(const arc__instance *in, uint32_t mesh, bool shaded, arc_v3 *lo, arc_v3 *hi) {   /* in the model's space; false: not known, always drawn */
    arc__mesh_rec *m = &arc__meshes[mesh]; if (shaded || m->shader || in->fx[3] > 0) return false;   /* (a vertex shader moves it, an outline hull is pushed out) */
    if (in->extra[1] <= 0 || !m->skin) {
        *lo = m->lo; *hi = m->hi; if (in->extra[1] <= 0 || in->extra[1] >= 0.5f) return true;
        float h = arc_maxf(hi->y, 0), e = 2.3f * R.wds[2] * fabsf(in->extra[0]) * h * h + in->extra[1] * h * (0.15f + R.wds[2]) + (in->extra[0] < 0 && R.wds[3] > 0 ? 1.1f * h : 0);   /* 0.10.78: as far as ARC__SWAY_SRC can move it */
        const float *q = in->model; float up = sqrtf(q[4] * q[4] + q[5] * q[5] + q[6] * q[6]), side = arc_minf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2], q[8] * q[8] + q[9] * q[9] + q[10] * q[10]); e *= arc_maxf(up / arc_maxf(sqrtf(side), 1e-6f), 1);
        lo->x -= e; lo->z -= e; hi->x += e; hi->z += e; lo->y -= e; hi->y += e * 0.6f; return true;
    }
    oc_joint_boxes(m); if (!m->jbox) return false;
    int base = (int)in->extra[0]; float a[3] = { 1e30f, 1e30f, 1e30f }, b[3] = { -1e30f, -1e30f, -1e30f }; if (base < 0 || base + m->joints > R.bone_count) return false;
    for (int j = 0; j < m->joints; j++) {
        const float *q = m->jbox + j * 6, *M = R.bones + (size_t)(base + j) * 12; if (q[0] > q[3]) continue;
        for (int k = 0; k < 3; k++) { float c = M[k * 4 + 3], e = 0; for (int x = 0; x < 3; x++) { c += M[k * 4 + x] * (q[x] + q[3 + x]) * 0.5f; e += fabsf(M[k * 4 + x]) * (q[3 + x] - q[x]) * 0.5f; } a[k] = arc_minf(a[k], c - e); b[k] = arc_maxf(b[k], c + e); }
    }
    *lo = arc_v3_make(a[0], a[1], a[2]); *hi = arc_v3_make(b[0], b[1], b[2]); return a[0] <= b[0];
}
/* one triangle, already in pixels: k = how near, linear over the screen. A pixel counts when its centre is inside. Along every row
   (and, turned over, every column) it is also kept how far past a pixel's centre the surfaces reach, L and R in 1/250 pixel, so that
   oc_finish can tell surfaces that touch between two centres from a gap there, however thin. */
static void oc_spans(const float *a, const float *b, const float *c, int X, int Y, int W, int H, float *K, uint8_t *L, uint8_t *R_, int stride) {
    float area = (b[X] - a[X]) * (c[Y] - a[Y]) - (c[X] - a[X]) * (b[Y] - a[Y]); if (fabsf(area) < 1e-6f) return;
    float y0 = arc_minf(a[Y], arc_minf(b[Y], c[Y])), y1 = arc_maxf(a[Y], arc_maxf(b[Y], c[Y])); if (y1 < 0 || y0 > (float)H) return;
    int ya = (int)ceilf(arc_maxf(y0, 0) - 0.5f), yb = (int)floorf(arc_minf(y1, (float)H) - 0.5f); if (ya < 0) ya = 0;
    if (yb > H - 1) yb = H - 1;
    float dkx = ((b[2] - a[2]) * (c[Y] - a[Y]) - (c[2] - a[2]) * (b[Y] - a[Y])) / area, dky = ((c[2] - a[2]) * (b[X] - a[X]) - (b[2] - a[2]) * (c[X] - a[X])) / area;
    const float *v[3] = { a, b, c };
    for (int y = ya; y <= yb; y++) {
        float cy = (float)y + 0.5f, xl = 1e30f, xr = -1e30f;
        for (int e = 0; e < 3; e++) {
            const float *p = v[e], *q = v[(e + 1) % 3]; if ((p[Y] > cy) == (q[Y] > cy)) continue;
            if (p[Y] > q[Y]) { const float *o = p; p = q; q = o; }   /* (the same sum for both triangles of an edge) */
            float x = p[X] + (q[X] - p[X]) * (cy - p[Y]) / (q[Y] - p[Y]); xl = arc_minf(xl, x); xr = arc_maxf(xr, x);
        }
        if (xl > xr) continue;
        int xa = (int)ceilf(arc_clampf(xl, 0, (float)W) - 0.5f), xb = (int)ceilf(arc_clampf(xr, -1, (float)W) - 0.5f) - 1; if (xa < 0) xa = 0;
        if (xb > W - 1) xb = W - 1;
        if (xa > xb) continue;
        float *row = K + (size_t)y * (size_t)stride, k0 = a[2] + dky * (cy - a[Y]) + dkx * (0.5f - a[X]);
        if (!L) { for (int x = xa; x <= xb; x++) { float k = k0 + dkx * (float)x; row[x] = row[x] > k ? row[x] : k; } continue; }
        k0 *= 1.03f; float dk = dkx * 1.03f;   /* only where this surface is the nearest (or as good as) */
        uint8_t *l = L + (size_t)y * (size_t)stride, *r = R_ + (size_t)y * (size_t)stride; int el = (int)(arc_clampf((float)xa + 0.5f - xl, 0, 1) * 250), er = (int)(arc_clampf(xr - (float)xb - 0.5f, 0, 1) * 250);
        if (el > l[xa] && k0 + dk * (float)xa >= row[xa]) l[xa] = (uint8_t)el;
        if (er > r[xb] && k0 + dk * (float)xb >= row[xb]) r[xb] = (uint8_t)er;
        if (xb <= xa) continue;
        if (k0 + dk * (float)xa >= row[xa]) r[xa] = 250;
        if (k0 + dk * (float)xb >= row[xb]) l[xb] = 250;
        for (int x = xa + 1; x < xb; x++) if (k0 + dk * (float)x >= row[x]) l[x] = r[x] = 250;
    }
}
static void oc_tri(const float a[3], const float b[3], const float c[3], int W, int H) {
    oc_spans(a, b, c, 0, 1, W, H, OC.key, NULL, NULL, OC_W);
    if (OC.ntri == OC.ctri) { int n = OC.ctri ? OC.ctri * 2 : 4096; float (*t)[9] = (float (*)[9])realloc(OC.tri, sizeof(float) * 9 * (size_t)n); if (!t) return; OC.tri = t; OC.ctri = n; }
    float *t = OC.tri[OC.ntri++]; memcpy(t, a, 12); memcpy(t + 3, b, 12); memcpy(t + 6, c, 12);   /* for oc_finish */
}
typedef struct { arc_m4 vp; bool persp; int W, H; float cx, cy; } oc_view;
static void oc_draw(const oc_view *V, const raw_instance *r) {
    const arc__mesh_rec *m = &arc__meshes[r->key >> 1]; arc_m4 M; memcpy(M.m, r->inst.model, sizeof M.m); M = arc_m4_mul(V->vp, M);
    static float (*c)[4]; static int cap; if (m->vcount > cap) { free(c); cap = m->vcount; c = (float (*)[4])arc__xalloc(sizeof(float) * 4 * (size_t)cap); }
    for (int i = 0; i < m->vcount; i++) { const arc_vertex *v = &m->v[i]; for (int k = 0; k < 4; k++) c[i][k] = M.m[k] * v->px + M.m[4 + k] * v->py + M.m[8 + k] * v->pz + M.m[12 + k]; }
    bool both = m->double_sided; float face = r->key & 1 ? -1.0f : 1.0f;
    for (int t = 0; t + 2 < m->icount; t += 3) {
        const float *q[3] = { c[m->idx[t]], c[m->idx[t + 1]], c[m->idx[t + 2]] }; float s[4][3]; int n = 0;
        if (q[0][0] > q[0][3] && q[1][0] > q[1][3] && q[2][0] > q[2][3]) continue;
        if (q[0][0] < -q[0][3] && q[1][0] < -q[1][3] && q[2][0] < -q[2][3]) continue;
        for (int e = 0; e < 3; e++) {   /* cut off what is nearer than the near plane */
            const float *p = q[e], *w = q[(e + 1) % 3]; float dp = p[2] + p[3], dw = w[2] + w[3], g[4];
            for (int pass = 0; pass < 2; pass++) {
                if (pass == 0) { if (dp < 0) continue; memcpy(g, p, sizeof g); }
                else { if ((dp < 0) == (dw < 0)) continue; float u = dp / (dp - dw); for (int k = 0; k < 4; k++) g[k] = p[k] + (w[k] - p[k]) * u; }
                float iw = V->persp ? 1.0f / arc_maxf(g[3], 1e-6f) : 1; s[n][0] = (g[0] * iw + 1) * V->cx; s[n][1] = (1 - g[1] * iw) * V->cy; s[n][2] = V->persp ? iw : 2 - g[2]; n++;
            }
        }
        if (n < 3) continue;
        if (!both) {   /* the side that is drawn (counter-clockwise, y up) */
            float ar = 0; for (int e = 0; e < n; e++) { const float *p = s[e], *w = s[(e + 1) % n]; ar += p[0] * w[1] - w[0] * p[1]; }
            if (ar * face >= 0) continue;
        }
        oc_tri(s[0], s[1], s[2], V->W, V->H); if (n == 4) oc_tri(s[0], s[2], s[3], V->W, V->H);
    }
}
static int oc_by_size(const void *a, const void *b) { float x = ((const oc_cand *)a)->s, y = ((const oc_cand *)b)->s; int i = ((const oc_cand *)a)->i, j = ((const oc_cand *)b)->i; return x > y ? -1 : x < y ? 1 : (i > j) - (i < j); }
/* the picture's outlines taken in by a pixel (the farthest of each pixel and its eight neighbours), and the tiles' farthest */
static void oc_finish(int W, int H) {
    static float t[OC_W * OC_H]; static uint8_t gap[OC_W * OC_H]; memset(gap, 0, (size_t)H * OC_W); enum { SHUT = 246 };
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) t[(size_t)x * OC_H + (size_t)y] = OC.key[(size_t)y * OC_W + (size_t)x];   /* turned over */
    for (int i = 0; i < OC.ntri; i++) { const float *q = OC.tri[i]; oc_spans(q, q + 3, q + 6, 0, 1, W, H, OC.key, OC.l, OC.r, OC_W); oc_spans(q, q + 3, q + 6, 1, 0, H, W, t, OC.u, OC.d, OC_H); }
    for (int y = 0; y < H; y++) { const uint8_t *l = OC.l + (size_t)y * OC_W, *r = OC.r + (size_t)y * OC_W; uint8_t *g = gap + (size_t)y * OC_W; for (int x = 0; x + 1 < W; x++) if (r[x] + l[x + 1] < SHUT) g[x] = 1; }
    for (int x = 0; x < W; x++) { const uint8_t *u = OC.u + (size_t)x * OC_H, *d = OC.d + (size_t)x * OC_H; for (int y = 0; y + 1 < H; y++) if (d[y] + u[y + 1] < SHUT) gap[(size_t)y * OC_W + (size_t)x] = 1; }
    for (int i = 0; i < H * OC_W; i++) if (gap[i]) OC.key[i] = 0;   /* (its neighbours follow below) */
    for (int y = 0; y < H; y++) { const float *a = OC.key + (size_t)y * OC_W; float *o = t + (size_t)y * OC_W; for (int x = 0; x < W; x++) o[x] = a[x]; for (int x = 1; x < W; x++) o[x] = o[x] < a[x - 1] ? o[x] : a[x - 1]; for (int x = 0; x < W - 1; x++) o[x] = o[x] < a[x + 1] ? o[x] : a[x + 1]; }
    for (int y = 0; y < H; y++) {
        const float *u = t + (size_t)(y ? y - 1 : 0) * OC_W, *m = t + (size_t)y * OC_W, *d = t + (size_t)(y < H - 1 ? y + 1 : y) * OC_W; float *o = OC.far_ + (size_t)y * OC_W;
        for (int x = 0; x < W; x++) { float k = u[x] < m[x] ? u[x] : m[x]; o[x] = k < d[x] ? k : d[x]; }
    }
    for (int ty = 0; ty * OC_T < H; ty++) for (int tx = 0; tx * OC_T < W; tx++) {
        float k = 1e30f; for (int y = ty * OC_T; y < arc_mini((ty + 1) * OC_T, H); y++) for (int x = tx * OC_T; x < arc_mini((tx + 1) * OC_T, W); x++) k = arc_minf(k, OC.far_[y * OC_W + x]);
        OC.tile[ty * (OC_W / OC_T) + tx] = k;
    }
}
static bool oc_hidden(const oc_view *V, const raw_instance *r, arc_v3 lo, arc_v3 hi) {
    arc_m4 M; memcpy(M.m, r->inst.model, sizeof M.m); M = arc_m4_mul(V->vp, M); float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, near_k = 0;
    for (int i = 0; i < 8; i++) {
        float p[3] = { i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z }, g[4]; for (int k = 0; k < 4; k++) g[k] = M.m[k] * p[0] + M.m[4 + k] * p[1] + M.m[8 + k] * p[2] + M.m[12 + k];
        if (g[2] + g[3] <= 0 || g[3] <= 1e-6f) return false;   /* reaches the camera */
        float iw = V->persp ? 1.0f / g[3] : 1, x = (g[0] * iw + 1) * V->cx, y = (1 - g[1] * iw) * V->cy, k = V->persp ? iw : 2 - g[2]; x0 = arc_minf(x0, x); x1 = arc_maxf(x1, x); y0 = arc_minf(y0, y); y1 = arc_maxf(y1, y); near_k = arc_maxf(near_k, k);
    }
    near_k *= 1.0005f;   /* (rounding) */
    int ax = (int)arc_clampf(floorf(x0), 0, (float)(V->W - 1)), bx = (int)arc_clampf(floorf(x1), 0, (float)(V->W - 1)), ay = (int)arc_clampf(floorf(y0), 0, (float)(V->H - 1)), by = (int)arc_clampf(floorf(y1), 0, (float)(V->H - 1));
    for (int ty = ay / OC_T; ty <= by / OC_T; ty++) for (int tx = ax / OC_T; tx <= bx / OC_T; tx++) {
        if (OC.tile[ty * (OC_W / OC_T) + tx] > near_k) continue;
        int xa = arc_maxi(ax, tx * OC_T), xb = arc_mini(bx, tx * OC_T + OC_T - 1), ya = arc_maxi(ay, ty * OC_T), yb = arc_mini(by, ty * OC_T + OC_T - 1);
        for (int y = ya; y <= yb; y++) for (int x = xa; x <= xb; x++) if (!(OC.far_[y * OC_W + x] > near_k)) return false;
    }
    return true;
}
/* fills OC.hide for the pass's raw instances lo..hi (index i - lo); NULL when nothing is hidden */
static const uint8_t *cull_pass(const arc__pass *p, int lo, int hi) {
    int n = hi - lo; if (n <= 0 || OC.view_off) return NULL;
    if (n > OC.cap) { free(OC.hide); OC.cap = n + n / 2; OC.hide = (uint8_t *)arc__xalloc((size_t)OC.cap); }
    memset(OC.hide, 0, (size_t)n); bool any = false; const float *m = p->view_proj_std.m;
    float pl[6][4]; for (int k = 0; k < 4; k++) { float w = m[k * 4 + 3], x = m[k * 4], y = m[k * 4 + 1], z = m[k * 4 + 2]; pl[0][k] = w + x; pl[1][k] = w - x; pl[2][k] = w + y; pl[3][k] = w - y; pl[4][k] = w + z; pl[5][k] = w - z; }
    for (int i = 0; i < 6; i++) { float l = sqrtf(pl[i][0] * pl[i][0] + pl[i][1] * pl[i][1] + pl[i][2] * pl[i][2]); if (l > 1e-9f) for (int k = 0; k < 4; k++) pl[i][k] /= l; else { pl[i][0] = pl[i][1] = pl[i][2] = 0; pl[i][3] = 1; } }
    bool many = n > 20000;   /* a cloud of small meshes: the GPU throws away their corners sooner than this loop would */
    bool occlude = OC.on && !OC.off && !p->mirror && n > 8; static oc_cand *cand; static int ccap; int nc = 0; if (occlude && n > ccap) { free(cand); ccap = n + n / 2; cand = (oc_cand *)arc__xalloc(sizeof(oc_cand) * (size_t)ccap); }
    for (int i = lo; i < hi; i++) {
        const raw_instance *r = &R.raw[i]; const arc__mesh_rec *M = &arc__meshes[r->key >> 1]; if ((int)(r->inst.extra[3] + 0.5f) >> 7 == 511) { OC.hide[i - lo] = 1; any = true; continue; }   /* 0.10.81: only its shadow is wanted */
        if (many && M->icount < 600) continue;
        arc_v3 a, b; if (!oc_box(&r->inst, r->key >> 1, r->shd != 0, &a, &b)) continue;
        const float *q = r->inst.model; float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f, cz = (a.z + b.z) * 0.5f, ex = b.x - cx, ey = b.y - cy, ez = b.z - cz;
        float x = q[0] * cx + q[4] * cy + q[8] * cz + q[12], y = q[1] * cx + q[5] * cy + q[9] * cz + q[13], z = q[2] * cx + q[6] * cy + q[10] * cz + q[14];
        float s0 = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]) * ex, s1 = sqrtf(q[4] * q[4] + q[5] * q[5] + q[6] * q[6]) * ey, s2 = sqrtf(q[8] * q[8] + q[9] * q[9] + q[10] * q[10]) * ez, rad = (s0 + s1 + s2) * 1.001f + 1e-4f, near_d = 0;   /* (the sum holds for sheared matrices too) */
        for (int k = 0; k < 6; k++) { float d = pl[k][0] * x + pl[k][1] * y + pl[k][2] * z + pl[k][3]; if (d < -rad) { OC.hide[i - lo] = 1; break; } if (k == 4) near_d = d; }
        if (OC.hide[i - lo]) { any = true; OC.out_n++; continue; }
        if (occlude && !r->blend && !r->z && r->inst.fx[0] == 0 && r->inst.extra[1] <= 0 && r->inst.extra[3] < 128 && !(M->cutaway && p->cut[8] > 0.5f)) {
            float lim = sqrtf(s0 * s0 + s1 * s1 + s2 * s2), size = lim / arc_maxf(near_d, lim * 0.5f + 0.01f); if (size > 0.04f || M->occ_user > 0) cand[nc++] = (oc_cand){ size * size / (float)(M->icount / 3 + 100), i, M->icount / 3 };   /* the most hidden for the least work */
        }
    }
    if (!nc) return any ? OC.hide : NULL;
    qsort(cand, (size_t)nc, sizeof *cand, oc_by_size);
    oc_view V; V.vp = p->view_proj_std; V.persp = fabsf(m[3]) + fabsf(m[7]) + fabsf(m[11]) > 1e-6f; float asp = p->height > 0 ? (float)p->width / (float)p->height : 1.6f;
    V.W = OC_W; V.H = (int)arc_clampf((float)OC_W / asp, 32, OC_H); if (asp < (float)OC_W / (float)OC_H) V.W = arc_maxi(32, (int)((float)OC_H * asp)); V.cx = (float)V.W * 0.5f; V.cy = (float)V.H * 0.5f;
    memset(OC.key, 0, sizeof(float) * OC_W * (size_t)V.H); memset(OC.l, 0, sizeof OC.l); memset(OC.r, 0, sizeof OC.r); memset(OC.u, 0, sizeof OC.u); memset(OC.d, 0, sizeof OC.d); OC.ntri = 0; int tris = 0, used = 0;
    for (int c = 0; c < nc && used < OC_MAX; c++) { uint32_t id = R.raw[cand[c].i].key >> 1; if (tris + cand[c].tris > OC_TRIS || !oc_mesh_solid(id)) continue; oc_draw(&V, &R.raw[cand[c].i]); tris += cand[c].tris; used++; }
    OC.occ_n += used; OC.occ_tris += tris; if (!used) return any ? OC.hide : NULL;
    oc_finish(V.W, V.H);
    for (int i = lo; i < hi; i++) {
        const raw_instance *r = &R.raw[i]; if (OC.hide[i - lo] || (r->z & ARC__Z_FUNC) != ARC__Z_LESS || (many && arc__meshes[r->key >> 1].icount < 600)) continue;
        arc_v3 a, b; if (!oc_box(&r->inst, r->key >> 1, r->shd != 0, &a, &b) || !oc_hidden(&V, r, a, b)) continue;
        OC.hide[i - lo] = 1; any = true; OC.hid_n++;
    }
    return any ? OC.hide : NULL;
}

/* ---- 0.10.68 shadow maps: who casts into each view of them ----
   A caster is left out of one sun slice or lamp face when it lies outside that view (nothing of it would be drawn), or when no point
   its shadow can fall on is in the camera's view: its box swept away from the light, to the light's reach, stays outside one of
   the camera's planes. Both are exact enough that the picture does not change. Each view gets a list of draws (arc__sdraw); a
   batch that keeps only some of its instances has them copied behind the frame's own instances. */
typedef struct { float c[3], ax[9], rad, e[6]; int src; bool known, seen; } oc_caster;   /* centre, half axes; e: its farthest point inside each camera plane; seen: it touches the view; src: its place in R.sorted */
static struct { oc_caster *c; int cap; arc__sdraw *d; int nd, cd; int extra, cast, skip; } SHC;

static void oc_planes(const float *m, float pl[6][4]) {
    for (int k = 0; k < 4; k++) { float w = m[k * 4 + 3], x = m[k * 4], y = m[k * 4 + 1], z = m[k * 4 + 2]; pl[0][k] = w + x; pl[1][k] = w - x; pl[2][k] = w + y; pl[3][k] = w - y; pl[4][k] = w + z; pl[5][k] = w - z; }
    for (int i = 0; i < 6; i++) { float l = sqrtf(pl[i][0] * pl[i][0] + pl[i][1] * pl[i][1] + pl[i][2] * pl[i][2]); if (l > 1e-9f) for (int k = 0; k < 4; k++) pl[i][k] /= l; else { pl[i][0] = pl[i][1] = pl[i][2] = 0; pl[i][3] = 1; } }
}
static float oc_dist(const float p[4], const float c[3]) { return p[0] * c[0] + p[1] * c[1] + p[2] * c[2] + p[3]; }
static float oc_reach(const float p[4], const float ax[9]) { float e = 0; for (int k = 0; k < 3; k++) e += fabsf(p[0] * ax[k * 3] + p[1] * ax[k * 3 + 1] + p[2] * ax[k * 3 + 2]); return e * 1.001f + 1e-4f; }
static void sc_add(int batch, int first, int count) {
    if (SHC.nd == SHC.cd) { int n = SHC.cd ? SHC.cd * 2 : 1024; arc__sdraw *d = (arc__sdraw *)arc__xalloc(sizeof(arc__sdraw) * (size_t)n); if (SHC.nd) memcpy(d, SHC.d, sizeof(arc__sdraw) * (size_t)SHC.nd); free(SHC.d); SHC.d = d; SHC.cd = n; }
    SHC.d[SHC.nd++] = (arc__sdraw){ batch, first, count };
}
static void sc_room(int n) {   /* R.sorted holds the frame's instances and these copies */
    if (n <= R.sorted_cap) return;
    int cap = n + n / 2; arc__instance *s = (arc__instance *)arc__xalloc(sizeof(arc__instance) * (size_t)cap); memcpy(s, R.sorted, sizeof(arc__instance) * (size_t)(R.raw_count + SHC.extra)); free(R.sorted); R.sorted = s; R.sorted_cap = cap;
}
typedef struct { bool sun; float pl[6][4]; float dir[3], reach, margin; float at[3], range, spread, on[6]; } sc_view;   /* one sun slice or lamp face; dir: away from the sun; on: that along each camera plane, or how far inside it the lamp is */
static bool sc_wanted(const sc_view *V, const oc_caster *c) {
    if (!c->known) return true;
    float D = 0;
    if (!V->sun) { float x = c->c[0] - V->at[0], y = c->c[1] - V->at[1], z = c->c[2] - V->at[2]; D = sqrtf(x * x + y * y + z * z) - c->rad; if (D > V->range) return false; }   /* out of the lamp's reach */
    for (int k = 0; k < (V->sun ? 4 : 6); k++) { float d = oc_dist(V->pl[k], c->c); if (d < 0 && (d < -c->rad || d < -oc_reach(V->pl[k], c->ax))) return false; }   /* (the sun's box is open at both ends: some renderers don't cut there) */
    if (c->seen) return true;
    if (V->sun) { for (int k = 0; k < 6; k++) { float d = c->e[k] + V->margin; if (d < 0 && d + V->on[k] * V->reach < 0) return false; } return true; }
    if (D <= V->range * 0.01f) return true;   /* round the lamp itself */
    float S = V->range / D, m = V->spread * (D + c->rad);
    for (int k = 0; k < 6; k++) { float e = c->e[k] + m; if (e < 0 && V->on[k] + S * (e - V->on[k]) < 0) return false; }
    return true;
}
static bool sc_batch_casts(const arc__mesh_batch *mb) { const arc__mesh_rec *M = &arc__meshes[mb->mesh]; return M->used && !M->no_shadow && !mb->blend && !mb->depth; }
static void shadow_lists(void) {
    SHC.nd = SHC.extra = SHC.cast = SHC.skip = 0;
    for (int pi = 0; pi < R.pass_count; pi++) {
        arc__pass *p = &R.passes[pi]; p->sh_cull = 0; bool sun = p->shadow[0] > 0 && p->shadow_res > 0; if (OC.view_off || p->mirror || !p->mb_count || (!sun && !p->lsh_n)) continue;
        int n = 0, b1 = p->mb_first + p->mb_count; for (int b = p->mb_first; b < b1; b++) { const arc__mesh_batch *mb = &R.mesh_batches[b]; if (sc_batch_casts(mb) && !mb->ibuf && mb->count <= 4096) n += mb->count; }
        if (n > SHC.cap) { free(SHC.c); SHC.cap = n + n / 2; SHC.c = (oc_caster *)arc__xalloc(sizeof(oc_caster) * (size_t)SHC.cap); }
        n = 0; float cam[6][4]; oc_planes(p->view_proj_std.m, cam);
        for (int b = p->mb_first; b < b1; b++) {
            const arc__mesh_batch *mb = &R.mesh_batches[b]; if (!sc_batch_casts(mb) || mb->ibuf || mb->count > 4096) continue;
            for (int i = 0; i < mb->count; i++) {
                const arc__instance *in = &R.sorted[mb->first + i]; oc_caster *c = &SHC.c[n++]; c->src = mb->first + i; arc_v3 lo, hi; c->known = oc_box(in, mb->mesh, mb->shd != 0, &lo, &hi); if (!c->known) continue;
                const float *q = in->model, h[3] = { (hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f }, m[3] = { (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f }; c->rad = 1e-4f;
                for (int k = 0; k < 3; k++) { c->c[k] = q[k] * m[0] + q[4 + k] * m[1] + q[8 + k] * m[2] + q[12 + k]; for (int a = 0; a < 3; a++) c->ax[a * 3 + k] = q[a * 4 + k] * h[a]; }
                for (int a = 0; a < 3; a++) c->rad += sqrtf(c->ax[a * 3] * c->ax[a * 3] + c->ax[a * 3 + 1] * c->ax[a * 3 + 1] + c->ax[a * 3 + 2] * c->ax[a * 3 + 2]) * 1.001f;
                c->seen = true; for (int k = 0; k < 6; k++) { c->e[k] = oc_dist(cam[k], c->c) + oc_reach(cam[k], c->ax); if (c->e[k] < 0) c->seen = false; }
            }
        }
        int view = 0;
        for (int v = 0; v < 3 + ARC__MAX_SHADOW_LIGHTS * 6; v++) {
            p->sd[v] = SHC.nd; int sl = (v - 3) / 6, fi = (v - 3) % 6; bool lamp = v >= 3; if (lamp ? sl >= p->lsh_n || fi >= R.lsh_faces[sl] : !sun || v >= arc_maxi(p->shadow_n, 1)) continue;
            sc_view V; memset(&V, 0, sizeof V); V.sun = !lamp; const float *m = lamp ? R.lsh_vp + (sl * 6 + fi) * 16 : p->shadow_n > 1 ? p->shadow_cvp + v * 16 : p->shadow_vp; oc_planes(m, V.pl); view++;
            if (!lamp) {
                float r = 1.0f / arc_maxf(sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]), 1e-9f), l = sqrtf(p->light_dir[0] * p->light_dir[0] + p->light_dir[1] * p->light_dir[1] + p->light_dir[2] * p->light_dir[2]); for (int k = 0; k < 3; k++) V.dir[k] = -p->light_dir[k] / arc_maxf(l, 1e-6f);
                for (int k = 0; k < 6; k++) V.on[k] = cam[k][0] * V.dir[0] + cam[k][1] * V.dir[1] + cam[k][2] * V.dir[2];
                V.reach = 16 * r; V.margin = 2 * r / (float)p->shadow_res * (8 + 16 * p->shadow_soft);   /* (what the soft edge and the offsets look past) */
            } else {
                const float *L = R.lt[R.lsh_light[sl]]; for (int k = 0; k < 3; k++) V.at[k] = L[k]; V.range = 1.0f / sqrtf(arc_maxf(fabsf(L[3]), 1e-12f)); V.spread = 16 * L[14] * L[15];
                bool out = false; for (int k = 0; k < 6; k++) { V.on[k] = oc_dist(cam[k], V.at); out = out || V.on[k] < -V.range; } if (out) { SHC.skip += n; continue; }   /* it lights nothing in view */
            }
            int at = 0;
            for (int b = p->mb_first; b < b1; b++) {
                const arc__mesh_batch *mb = &R.mesh_batches[b]; if (!sc_batch_casts(mb)) continue;
                if (mb->ibuf || mb->count > 4096) { sc_add(b, mb->first, mb->count); continue; }
                static uint8_t keep[4096]; int kept = 0, i0 = -1, i1 = -1; for (int i = 0; i < mb->count; i++) { keep[i] = sc_wanted(&V, &SHC.c[at + i]); if (keep[i]) { if (i0 < 0) i0 = i; i1 = i; kept++; } }
                SHC.cast += kept; SHC.skip += mb->count - kept;
                if (kept && i1 - i0 + 1 == kept) sc_add(b, mb->first + i0, kept);   /* all together: where they are */
                else if (kept) {
                    int to = R.raw_count + SHC.extra; sc_room(to + kept); sc_add(b, to, kept); for (int i = i0; i <= i1; i++) if (keep[i]) R.sorted[to++] = R.sorted[SHC.c[at + i].src];
                    SHC.extra += kept;
                }
                at += mb->count;
            }
        }
        p->sd[3 + ARC__MAX_SHADOW_LIGHTS * 6] = SHC.nd; p->sh_cull = view > 0;
    }
}

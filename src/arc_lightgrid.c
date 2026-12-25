/* ARC light grids (0.10.46): bounced light. A box of evenly spaced probes; each keeps the light arriving from every
 * direction (sky, lamps' and the sun's light off the walls, glowing things, several bounces) and how far the walls are, so
 * light doesn't leak through them. Baked on the CPU by tracing rays through the triangles of what the game draws; every
 * renderer reads the same result, as the ambient light of lit meshes, moving ones too.
 *
 * The result is one RGBA8 texture: a cell of 16 x 26 texels a probe, `cols` probes a row. Rows 0..15 of a cell: how far
 * the surfaces are (octahedral, 14 x 14 and a border): red = the mean distance, green = its spread, both / reach. Rows
 * 16..25: the light falling on a surface facing that way over pi (8 x 8 and a border), stored as arc_env.c stores colours
 * (colour = rgb x alpha x 16, as you see it). Probe (x, y, z) is number x + nx (z + nz y). lg_sample below is the
 * reference for the shaders. */
#define LG_CW 16
#define LG_CH 26
#define LG_VIS 14
#define LG_IRR 8
#define LG_MAX_PROBES 4096
#define LG_MAX_RAYS 4096
typedef struct { arc_v3 a, e1, e2, n; float alb[3], glow[3]; bool two; } lg_tri;   /* n: unit; alb, glow: linear light */
typedef struct { arc_v3 lo; int first; arc_v3 hi; int count; } lg_node;            /* count 0: children first, first + 1 */
typedef struct { float t; int tri; float rad[3]; } lg_hit;                         /* tri -1 nothing, -2 a back face */
typedef struct {
    bool used, ready; arc_v3 min, max; int nx, ny, nz, n, cols, W, H, rays, bounces; float bake_ms, reach, g[16];
    uint32_t tex; uint8_t *px;            /* what is shown (px: the finished picture, as uploaded) */
    /* a bake at work */
    int stage, next; lg_tri *tri; int ntri, captri; lg_node *node; int nnode; int *ord; lg_hit *hit; uint8_t *work; float *irr; uint8_t *dead; arc_v3 *dir;
    float *iw; int *vfirst, *vray; float *vw;   /* the rays' weights in each texel, the same for every probe: light (all rays), distances (the few rays near it) */
    float (*lt)[ARC__LT_FLOATS]; int nlt; float sun_dir[3], sun[3]; float sky[12]; int sky_kind; const uint8_t *emap; int em_w, em_h; float em[8]; double took;
} lg_grid;
static lg_grid g_lg[ARC__MAX_LGRIDS];
static lg_grid *lg_of(arc_light_grid g) { return g.id > 0 && g.id < ARC__MAX_LGRIDS && g_lg[g.id].used ? &g_lg[g.id] : NULL; }

/* bilinear in one octahedral tile of T x T texels (its border at x0, y0) */
static void oct_px(const uint8_t *px, int W, int x0, int y0, int T, arc_v3 d, float out[4]) {
    float s = fabsf(d.x) + fabsf(d.y) + fabsf(d.z), x = d.x / s, z = d.z / s;
    if (d.y < 0) { float ox = x; x = (1 - fabsf(z)) * (ox >= 0 ? 1.0f : -1.0f); z = (1 - fabsf(ox)) * (z >= 0 ? 1.0f : -1.0f); }
    float fx = (x * 0.5f + 0.5f) * (float)T + 0.5f, fy = (z * 0.5f + 0.5f) * (float)T + 0.5f; int ix = arc_clampi((int)fx, 0, T), iy = arc_clampi((int)fy, 0, T); float ax = fx - (float)ix, ay = fy - (float)iy;
    const uint8_t *a = px + ((size_t)(y0 + iy) * (size_t)W + (size_t)(x0 + ix)) * 4, *b = a + (size_t)W * 4;
    float w0 = (1 - ax) * (1 - ay) / 255.0f, w1 = ax * (1 - ay) / 255.0f, w2 = (1 - ax) * ay / 255.0f, w3 = ax * ay / 255.0f;
    for (int i = 0; i < 4; i++) out[i] = (float)a[i] * w0 + (float)a[i + 4] * w1 + (float)b[i] * w2 + (float)b[i + 4] * w3;
}
/* the light at p on a surface facing n, as you see it; returns how much of it applies (0 outside the grid). g: see
   arc__pass.lg. The eight probes around the point count by distance, by whether the surface faces them and by whether
   the walls they see leave the point in view (a Chebyshev bound on the distances kept) */
float arc__lg_sample(const float *g, const uint8_t *px, arc_v3 p, arc_v3 n, float out[3]) {
    out[0] = out[1] = out[2] = 0;
    float o[3] = { (p.x - g[0]) * g[4], (p.y - g[1]) * g[5], (p.z - g[2]) * g[6] }, over = 0;
    for (int k = 0; k < 3; k++) over = arc_maxf(over, arc_maxf(-o[k], o[k] - (g[8 + k] - 1)));
    float amt = arc_clampf(1.5f - over, 0, 1); if (amt <= 0) return 0;
    float bias = 0.25f * g[15]; arc_v3 q = arc_v3_madd(p, n, bias);
    float u[3] = { (q.x - g[0]) * g[4], (q.y - g[1]) * g[5], (q.z - g[2]) * g[6] }, f[3]; int b[3], dim[3], W = (int)g[12], cols = (int)g[11];
    for (int k = 0; k < 3; k++) { dim[k] = (int)g[8 + k]; b[k] = arc_clampi((int)floorf(u[k]), 0, arc_maxi(dim[k] - 2, 0)); f[k] = arc_clampf(u[k] - (float)b[k], 0, 1); if (dim[k] < 2) f[k] = 0; }
    float ws = 0;
    for (int i = 0; i < 8; i++) {
        int ox = i & 1, oy = (i >> 1) & 1, oz = i >> 2; float tw = (ox ? f[0] : 1 - f[0]) * (oy ? f[1] : 1 - f[1]) * (oz ? f[2] : 1 - f[2]); if (tw <= 0) continue;
        int x = b[0] + ox, y = b[1] + oy, z = b[2] + oz, id = x + dim[0] * (z + dim[2] * y), cx = (id % cols) * LG_CW, cy = (id / cols) * LG_CH;
        arc_v3 d = arc_v3_make(q.x - (g[0] + (float)x / g[4]), q.y - (g[1] + (float)y / g[5]), q.z - (g[2] + (float)z / g[6]));
        float dist = arc_maxf(arc_v3_len(d), 1e-5f), c[4]; d = arc_v3_scale(d, 1 / dist);
        float w = 0.5f - 0.5f * arc_v3_dot(d, n); w = w * w + 0.2f;
        oct_px(px, W, cx, cy, LG_VIS, d, c); float mean = c[0] * g[14], sd = arc_maxf(c[1] * g[14], 0.01f * g[14]);
        if (dist > mean) { float e = dist - mean, v = sd * sd / (sd * sd + e * e); w *= v * v * v; }
        w = arc_maxf(w, 1e-6f); if (w < 0.2f) w *= w * w * 25.0f;
        w *= tw; oct_px(px, W, cx, cy + 16, LG_IRR, n, c);
        for (int k = 0; k < 3; k++) out[k] += c[k] * c[3] * 16.0f * w;
        ws += w;
    }
    for (int k = 0; k < 3; k++) out[k] /= arc_maxf(ws, 1e-30f);
    return amt;
}

/* ---- the scene: triangles with one averaged colour each, in a box tree ---- */
static void lg_push(lg_grid *G, arc_v3 a, arc_v3 b, arc_v3 c, const float alb[3], const float glow[3], bool two) {
    arc_v3 e1 = arc_v3_sub(b, a), e2 = arc_v3_sub(c, a), n = arc_v3_cross(e1, e2); float l = arc_v3_len(n); if (!(l > 1e-12f)) return;
    if (G->ntri == G->captri) {
        int cap = G->captri ? G->captri * 2 : 4096; lg_tri *t = (lg_tri *)realloc(G->tri, sizeof(lg_tri) * (size_t)cap); if (!t) return;
        G->tri = t; G->captri = cap;
    }
    lg_tri *t = &G->tri[G->ntri++]; t->a = a; t->e1 = e1; t->e2 = e2; t->n = arc_v3_scale(n, 1 / l); t->two = two;
    for (int k = 0; k < 3; k++) { t->alb[k] = arc_clampf(alb[k], 0, 0.95f); t->glow[k] = glow[k]; }
}
static bool lg_texel(uint32_t id, float u, float v, float out[4]) {   /* from a small mip level; compressed on the GPU: the average */
    const arc__tex_rec *t = &arc__textures[id]; out[0] = out[1] = out[2] = out[3] = 1;
    if (!id || id >= ARC__MAX_TEXTURES || !t->used) return false;
    if (!t->rgba) { if (!t->avg[3]) { out[0] = out[1] = out[2] = 0.5f; return false; }   /* (decoded by the browser: not known) */ for (int k = 0; k < 4; k++) out[k] = (float)t->avg[k] / 255.0f; return true; }
    int l = 0; while (l < t->levels - 1 && t->mw[l] > 64 && t->mip[l + 1]) l++;
    int w = t->mw[l], h = t->mh[l], x = (int)floorf((u - floorf(u)) * (float)w), y = (int)floorf((v - floorf(v)) * (float)h);
    const uint8_t *p = t->mip[l] + ((size_t)arc_clampi(y, 0, h - 1) * (size_t)w + (size_t)arc_clampi(x, 0, w - 1)) * 4;
    for (int k = 0; k < 4; k++) out[k] = (float)p[k] / 255.0f;
    return true;
}
static void lg_layer_avg(uint32_t arr, int layer, float out[3]) {   /* a splat layer's colour, from its smallest level */
    const arc__tex_rec *a = &arc__textures[arr]; out[0] = out[1] = out[2] = 0.5f; if (!arr || !a->used || layer >= a->layers) return;
    const arc__tex_rec *t = &arc__textures[a->layer_id[layer]]; const uint8_t *p = t->levels > 0 ? t->mip[t->levels - 1] : NULL;
    if (p) for (int k = 0; k < 3; k++) out[k] = (float)p[k] / 255.0f;
}
static void lg_add_instance(lg_grid *G, const raw_instance *r) {
    uint32_t mesh = r->key >> 1; const arc__mesh_rec *M = &arc__meshes[mesh]; const arc__instance *I = &r->inst;
    if (r->blend != ARC__MB_OPAQUE || I->extra[1] > 0.5f || I->fx[3] > 0 || !M->used || !M->v || !M->idx) return;   /* see-through, posed, outlines: no */
    bool unlit = arc__ext_unlit(I->extra); const float *m = I->model; float layers[4][3]; int nl = 0;
    if (M->layers_tex && !M->layers_mode) { nl = arc_mini((int)M->mat3[ARC__MAT3_N], 4); for (int i = 0; i < nl; i++) lg_layer_avg(M->layers_tex, i, layers[i]); }
    else if (M->layers_tex) { nl = -1; lg_layer_avg(M->layers_tex, (int)(I->extra[3] * 0.5f), layers[0]); }
    const arc__glow *gw = r->glw ? &R.glows[r->glw - 1] : NULL;
    for (int t = 0; t + 2 < M->icount; t += 3) {
        const arc_vertex *v[3]; arc_v3 p[3]; float alb[3] = { 0, 0, 0 }, glow[3] = { 0, 0, 0 };
        for (int k = 0; k < 3; k++) {
            v[k] = &M->v[M->idx[t + k]];
            p[k] = arc_v3_make(m[0] * v[k]->px + m[4] * v[k]->py + m[8] * v[k]->pz + m[12], m[1] * v[k]->px + m[5] * v[k]->py + m[9] * v[k]->pz + m[13], m[2] * v[k]->px + m[6] * v[k]->py + m[10] * v[k]->pz + m[14]);
        }
        enum { NS = 10 };   /* points spread over the triangle */
        for (int s = 0, i = 0; i < 4; i++) for (int j = 0; j < 4 - i; j++, s++) {
            float b1 = ((float)i + 0.333f) / 4, b2 = ((float)j + 0.333f) / 4, w[3] = { 1 - b1 - b2, b1, b2 }, u = 0, vv = 0, c[3] = { 0, 0, 0 }, tx[4];
            for (int k = 0; k < 3; k++) {
                u += v[k]->u * w[k]; vv += v[k]->v * w[k];
                for (int q = 0; q < 3; q++) c[q] += (float)((v[k]->color >> (8 * q)) & 255) / 255.0f * w[k];
            }
            float tu = (1 + I->uvx[0]) * u + I->uvx[1] * vv + I->fx[4], tv = I->uvx[2] * u + (1 + I->uvx[3]) * vv + I->fx[5];
            lg_texel(M->texture, tu, tv, tx);
            if (nl > 0) { float sum = 0, x[3] = { 0, 0, 0 }; for (int i2 = 0; i2 < nl; i2++) { sum += tx[i2]; for (int q = 0; q < 3; q++) x[q] += layers[i2][q] * tx[i2]; } for (int q = 0; q < 3; q++) tx[q] = sum > 1e-4f ? x[q] / sum : layers[0][q]; }
            else if (nl < 0) memcpy(tx, layers[0], sizeof(float) * 3);
            for (int q = 0; q < 3; q++) c[q] *= tx[q];
            float lum = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f;
            for (int q = 0; q < 3; q++) {   /* tint and recolour, as the shaders */
                float b = c[q] * (1 + (I->tint[q] - 1) * I->params[2]); b += (I->tint[q] * (0.35f + lum) - b) * I->params[0];
                if (unlit) glow[q] += arc__to_linear(b * (1 + I->tint[3])); else { alb[q] += arc__to_linear(b); glow[q] += arc__to_linear(b * I->tint[3]); }
            }
            if (gw || M->has_mat) {
                float g[4]; lg_texel(gw ? gw->tex : M->mat_tex[2], tu, tv, g);
                for (int q = 0; q < 3; q++) glow[q] += arc__to_linear(gw ? gw->c[0][q] * g[0] + gw->c[1][q] * g[1] + gw->c[2][q] * g[2] : M->mat[ARC__MAT_ER + q] * g[q]);
            }
        }
        for (int q = 0; q < 3; q++) { alb[q] /= NS; glow[q] /= NS; }
        if (r->key & 1) lg_push(G, p[0], p[2], p[1], alb, glow, M->double_sided); else lg_push(G, p[0], p[1], p[2], alb, glow, M->double_sided);
    }
}
static arc_v3 lg_mid(const lg_tri *t) { return arc_v3_madd(t->a, arc_v3_add(t->e1, t->e2), 1.0f / 3.0f); }
static float lg_axis(arc_v3 v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }
static void lg_box(const lg_grid *G, lg_node *N) {
    arc_v3 lo = { 1e30f, 1e30f, 1e30f }, hi = { -1e30f, -1e30f, -1e30f };
    for (int i = N->first; i < N->first + N->count; i++) {
        const lg_tri *t = &G->tri[G->ord[i]]; arc_v3 p[3] = { t->a, arc_v3_add(t->a, t->e1), arc_v3_add(t->a, t->e2) };
        for (int k = 0; k < 3; k++) { lo.x = arc_minf(lo.x, p[k].x); lo.y = arc_minf(lo.y, p[k].y); lo.z = arc_minf(lo.z, p[k].z); hi.x = arc_maxf(hi.x, p[k].x); hi.y = arc_maxf(hi.y, p[k].y); hi.z = arc_maxf(hi.z, p[k].z); }
    }
    N->lo = lo; N->hi = hi;
}
static float lg_area(arc_v3 lo, arc_v3 hi) { arc_v3 d = arc_v3_sub(hi, lo); return d.x < 0 ? 0 : d.x * d.y + d.y * d.z + d.z * d.x; }
static void lg_tree(lg_grid *G) {   /* 12 bins on each axis, surface area heuristic */
    G->ord = (int *)arc__xalloc(sizeof(int) * (size_t)arc_maxi(G->ntri, 1)); G->node = (lg_node *)arc__xalloc(sizeof(lg_node) * (size_t)(2 * G->ntri + 2));
    for (int i = 0; i < G->ntri; i++) G->ord[i] = i;
    G->nnode = 1; G->node[0].first = 0; G->node[0].count = G->ntri; lg_box(G, &G->node[0]);
    int stack[128], sp = 0; stack[sp++] = 0;
    while (sp) {
        int ni = stack[--sp]; lg_node *N = &G->node[ni]; if (N->count <= 4 || sp > 120) continue;
        arc_v3 clo = { 1e30f, 1e30f, 1e30f }, chi = { -1e30f, -1e30f, -1e30f };
        for (int i = N->first; i < N->first + N->count; i++) { arc_v3 c = lg_mid(&G->tri[G->ord[i]]); clo.x = arc_minf(clo.x, c.x); clo.y = arc_minf(clo.y, c.y); clo.z = arc_minf(clo.z, c.z); chi.x = arc_maxf(chi.x, c.x); chi.y = arc_maxf(chi.y, c.y); chi.z = arc_maxf(chi.z, c.z); }
        enum { NB = 12 }; float best = 1e30f, at = 0; int ax = -1;
        for (int k = 0; k < 3; k++) {
            float l = lg_axis(clo, k), w = lg_axis(chi, k) - l; if (!(w > 1e-6f)) continue;
            arc_v3 blo[NB], bhi[NB]; int bn[NB]; for (int i = 0; i < NB; i++) { bn[i] = 0; blo[i] = arc_v3_make(1e30f, 1e30f, 1e30f); bhi[i] = arc_v3_make(-1e30f, -1e30f, -1e30f); }
            for (int i = N->first; i < N->first + N->count; i++) {
                const lg_tri *t = &G->tri[G->ord[i]]; int q = arc_clampi((int)((lg_axis(lg_mid(t), k) - l) / w * NB), 0, NB - 1); bn[q]++;
                arc_v3 p[3] = { t->a, arc_v3_add(t->a, t->e1), arc_v3_add(t->a, t->e2) };
                for (int j = 0; j < 3; j++) { blo[q].x = arc_minf(blo[q].x, p[j].x); blo[q].y = arc_minf(blo[q].y, p[j].y); blo[q].z = arc_minf(blo[q].z, p[j].z); bhi[q].x = arc_maxf(bhi[q].x, p[j].x); bhi[q].y = arc_maxf(bhi[q].y, p[j].y); bhi[q].z = arc_maxf(bhi[q].z, p[j].z); }
            }
            float ra[NB]; int rn[NB]; arc_v3 lo = { 1e30f, 1e30f, 1e30f }, hi = { -1e30f, -1e30f, -1e30f }; int c = 0;
            for (int i = NB - 1; i > 0; i--) { c += bn[i]; lo.x = arc_minf(lo.x, blo[i].x); lo.y = arc_minf(lo.y, blo[i].y); lo.z = arc_minf(lo.z, blo[i].z); hi.x = arc_maxf(hi.x, bhi[i].x); hi.y = arc_maxf(hi.y, bhi[i].y); hi.z = arc_maxf(hi.z, bhi[i].z); rn[i] = c; ra[i] = lg_area(lo, hi); }
            lo = arc_v3_make(1e30f, 1e30f, 1e30f); hi = arc_v3_make(-1e30f, -1e30f, -1e30f); c = 0;
            for (int i = 0; i < NB - 1; i++) {
                c += bn[i]; lo.x = arc_minf(lo.x, blo[i].x); lo.y = arc_minf(lo.y, blo[i].y); lo.z = arc_minf(lo.z, blo[i].z); hi.x = arc_maxf(hi.x, bhi[i].x); hi.y = arc_maxf(hi.y, bhi[i].y); hi.z = arc_maxf(hi.z, bhi[i].z);
                if (!c || !rn[i + 1]) continue;
                float s = lg_area(lo, hi) * (float)c + ra[i + 1] * (float)rn[i + 1]; if (s < best) { best = s; ax = k; at = l + w * (float)(i + 1) / NB; }
            }
        }
        if (ax < 0) continue;
        int i = N->first, j = N->first + N->count - 1;
        while (i <= j) { if (lg_axis(lg_mid(&G->tri[G->ord[i]]), ax) < at) i++; else { int q = G->ord[i]; G->ord[i] = G->ord[j]; G->ord[j--] = q; } }
        int left = i - N->first; if (!left || left == N->count) continue;
        int c = G->nnode; G->nnode += 2;
        G->node[c].first = N->first; G->node[c].count = left; G->node[c + 1].first = i; G->node[c + 1].count = N->count - left;
        lg_box(G, &G->node[c]); lg_box(G, &G->node[c + 1]); N->first = c; N->count = 0; stack[sp++] = c; stack[sp++] = c + 1;
    }
}
static float lg_slab(const lg_node *N, arc_v3 o, arc_v3 inv, float tmax) {
    float x0 = (N->lo.x - o.x) * inv.x, x1 = (N->hi.x - o.x) * inv.x, y0 = (N->lo.y - o.y) * inv.y, y1 = (N->hi.y - o.y) * inv.y, z0 = (N->lo.z - o.z) * inv.z, z1 = (N->hi.z - o.z) * inv.z;
    float a = arc_maxf(arc_maxf(arc_minf(x0, x1), arc_minf(y0, y1)), arc_maxf(arc_minf(z0, z1), 0)), b = arc_minf(arc_minf(arc_maxf(x0, x1), arc_maxf(y0, y1)), arc_minf(arc_maxf(z0, z1), tmax));
    return a <= b ? a : 1e30f;
}
/* the nearest triangle before *t (any: the first found will do); -1 none */
static int lg_trace(const lg_grid *G, arc_v3 o, arc_v3 d, float *t, bool any) {
    arc_v3 inv = arc_v3_make(1 / (fabsf(d.x) < 1e-9f ? 1e-9f : d.x), 1 / (fabsf(d.y) < 1e-9f ? 1e-9f : d.y), 1 / (fabsf(d.z) < 1e-9f ? 1e-9f : d.z));
    int stack[128], sp = 0, hit = -1; if (!G->ntri) return -1;
    if (lg_slab(&G->node[0], o, inv, *t) < 1e30f) stack[sp++] = 0;
    while (sp) {
        const lg_node *N = &G->node[stack[--sp]];
        if (N->count) {
            for (int i = N->first; i < N->first + N->count; i++) {
                const lg_tri *q = &G->tri[G->ord[i]]; arc_v3 p = arc_v3_cross(d, q->e2); float det = arc_v3_dot(q->e1, p); if (fabsf(det) < 1e-12f) continue;
                float iv = 1 / det; arc_v3 s = arc_v3_sub(o, q->a); float u = arc_v3_dot(s, p) * iv; if (u < 0 || u > 1) continue;
                arc_v3 r = arc_v3_cross(s, q->e1); float v = arc_v3_dot(d, r) * iv; if (v < 0 || u + v > 1) continue;
                float k = arc_v3_dot(q->e2, r) * iv; if (k > 1e-5f && k < *t) { *t = k; hit = G->ord[i]; if (any) return hit; }
            }
        } else {
            float a = lg_slab(&G->node[N->first], o, inv, *t), b = lg_slab(&G->node[N->first + 1], o, inv, *t); int na = N->first, nb = na + 1;
            if (a > b) { float x = a; a = b; b = x; int y = na; na = nb; nb = y; }
            if (b < 1e30f && sp < 127) stack[sp++] = nb;
            if (a < 1e30f && sp < 127) stack[sp++] = na;
        }
    }
    return hit;
}

/* ---- the bake: stage 1 traces every probe's rays, then one stage a bounce ---- */
static arc_v3 lg_ray(int i, int n) {   /* evenly over the sphere, the same for every probe (so neighbours agree) */
    float y = 1 - 2 * ((float)i + 0.5f) / (float)n, r = sqrtf(arc_maxf(1 - y * y, 0)), a = (float)i * 2.39996323f; return arc_v3_make(r * cosf(a), y, r * sinf(a));
}
static arc_v3 lg_pos(const lg_grid *G, int i) { return arc_v3_make(G->g[0] + (float)(i % G->nx) / G->g[4], G->g[1] + (float)(i / (G->nx * G->nz)) / G->g[5], G->g[2] + (float)(i / G->nx % G->nz) / G->g[6]); }
static void lg_weights(lg_grid *G) {
    int n = G->rays, nv = 0, nt = LG_IRR * LG_IRR; G->dir = (arc_v3 *)arc__xalloc(sizeof(arc_v3) * (size_t)n); for (int r = 0; r < n; r++) G->dir[r] = lg_ray(r, n);
    G->iw = (float *)arc__xalloc(sizeof(float) * (size_t)(nt * n));
    for (int i = 0; i < nt; i++) {
        arc_v3 d = arc_v3_norm(em_dir(((float)(i % LG_IRR) + 0.5f) / LG_IRR, ((float)(i / LG_IRR) + 0.5f) / LG_IRR)); float ws = 0, *w = G->iw + (size_t)i * (size_t)n;
        for (int r = 0; r < n; r++) { w[r] = arc_maxf(arc_v3_dot(d, G->dir[r]), 0); ws += w[r]; }
        for (int r = 0; r < n; r++) w[r] /= ws;
    }
    G->vfirst = (int *)arc__xalloc(sizeof(int) * (LG_VIS * LG_VIS + 1)); G->vray = (int *)arc__xalloc(sizeof(int) * (size_t)(LG_VIS * LG_VIS * n)); G->vw = (float *)arc__xalloc(sizeof(float) * (size_t)(LG_VIS * LG_VIS * n));
    for (int i = 0; i < LG_VIS * LG_VIS; i++) {
        arc_v3 d = arc_v3_norm(em_dir(((float)(i % LG_VIS) + 0.5f) / LG_VIS, ((float)(i / LG_VIS) + 0.5f) / LG_VIS)); float ws = 0; G->vfirst[i] = nv;
        for (int r = 0; r < n; r++) { float w = arc_v3_dot(d, G->dir[r]); if (w < 0.8f) continue; w *= w; w *= w; w *= w; w *= w; w *= w; G->vray[nv] = r; G->vw[nv++] = w; ws += w; }
        for (int k = G->vfirst[i]; k < nv; k++) G->vw[k] /= ws;
    }
    G->vfirst[LG_VIS * LG_VIS] = nv;
}
static void lg_sky(const lg_grid *G, arc_v3 d, float out[3]) {
    if (G->sky_kind == 2) {
        arc_v3 q = arc_v3_make(G->em[4] * d.x - G->em[5] * d.z, d.y, G->em[5] * d.x + G->em[4] * d.z); float c[4]; int T = G->em_w - 2;
        oct_px(G->emap, G->em_w, 0, 2 * (T + 2), T, q, c); for (int k = 0; k < 3; k++) out[k] = arc__to_linear(c[k] * c[3] * 16.0f) * G->em[1];
    } else {
        const float *to = d.y >= 0 ? G->sky : G->sky + 8; float t = G->sky_kind ? fabsf(d.y) : 0;
        for (int k = 0; k < 3; k++) out[k] = arc__to_linear(G->sky[4 + k] + (to[k] - G->sky[4 + k]) * t);
    }
}
static void lg_direct(const lg_grid *G, arc_v3 p, arc_v3 n, float out[3]) {   /* the sun's and lamps' light at a surface, shadows traced */
    out[0] = out[1] = out[2] = 0; arc_v3 o = arc_v3_madd(p, n, 1e-3f * arc_maxf(G->g[15], 1));
    arc_v3 sd = arc_v3_make(G->sun_dir[0], G->sun_dir[1], G->sun_dir[2]); float nl = arc_v3_dot(n, sd);
    if (nl > 0 && G->sun[0] + G->sun[1] + G->sun[2] > 0) { float t = 1e30f; if (lg_trace(G, o, sd, &t, true) < 0) for (int k = 0; k < 3; k++) out[k] += G->sun[k] * nl; }
    for (int i = 0; i < G->nlt; i++) {   /* as local_lights */
        const float *L = G->lt[i]; arc_v3 v = arc_v3_sub(arc_v3_make(L[0], L[1], L[2]), p); float d2 = arc_v3_dot(v, v), q = arc__lt_fade(d2, L[3]); if (q <= 0) continue;
        float d = sqrtf(arc_maxf(d2, 1e-12f)); v = arc_v3_scale(v, 1 / d); nl = arc_v3_dot(n, v); if (nl <= 0) continue;
        float s = arc_clampf((-(v.x * L[8] + v.y * L[9] + v.z * L[10]) - L[11]) / (L[7] - L[11]), 0, 1), w = q * s * s * (3 - 2 * s) * nl; if (w <= 1e-5f) continue;
        float t = d * 0.98f; if (lg_trace(G, o, v, &t, true) >= 0) continue;   /* (short of the lamp: its own bulb doesn't shade it) */
        for (int k = 0; k < 3; k++) out[k] += L[4 + k] * w;
    }
}
static void lg_border(uint8_t *px, int W, int x0, int y0, int T) {
    for (int y = 0; y < T + 2; y++) for (int x = 0; x < T + 2; x++) {
        int tx = x - 1, ty = y - 1; if (tx >= 0 && ty >= 0 && tx < T && ty < T) continue;
        if (tx < 0) { tx = 0; ty = T - 1 - ty; } else if (tx >= T) { tx = T - 1; ty = T - 1 - ty; }
        if (ty < 0) { ty = 0; tx = T - 1 - tx; } else if (ty >= T) { ty = T - 1; tx = T - 1 - tx; }
        memcpy(px + ((size_t)(y0 + y) * (size_t)W + (size_t)(x0 + x)) * 4, px + ((size_t)(y0 + ty + 1) * (size_t)W + (size_t)(x0 + tx + 1)) * 4, 4);
    }
}
static void lg_probe_trace(lg_grid *G, int i) {
    arc_v3 o = lg_pos(G, i); lg_hit *H = G->hit + (size_t)i * (size_t)G->rays; int back = 0; float dist[LG_MAX_RAYS];
    for (int r = 0; r < G->rays; r++) {
        arc_v3 d = G->dir[r]; float t = 1e30f; int k = lg_trace(G, o, d, &t, false); lg_hit *h = &H[r]; h->t = t; h->tri = k; h->rad[0] = h->rad[1] = h->rad[2] = 0;
        dist[r] = arc_minf(t, G->reach);
        if (k < 0) { lg_sky(G, d, h->rad); continue; }
        const lg_tri *q = &G->tri[k]; float nd = arc_v3_dot(q->n, d);
        if (nd > 0 && !q->two) { h->tri = -2; back++; dist[r] = arc_minf(t * 0.2f, G->reach); continue; }
        float c[3]; lg_direct(G, arc_v3_madd(o, d, t), nd > 0 ? arc_v3_scale(q->n, -1) : q->n, c);
        for (int j = 0; j < 3; j++) h->rad[j] = q->glow[j] + q->alb[j] * c[j];
    }
    bool dead = back * 4 > G->rays; G->dead[i] = dead;
    int x0 = i % G->cols * LG_CW, y0 = i / G->cols * LG_CH;
    for (int y = 0; y < LG_VIS; y++) for (int x = 0; x < LG_VIS; x++) {
        float s = 0, s2 = 0; int v = y * LG_VIS + x;
        for (int k = G->vfirst[v]; k < G->vfirst[v + 1] && !dead; k++) { float t = dist[G->vray[k]], w = G->vw[k]; s += w * t; s2 += w * t * t; }
        uint8_t *p = G->work + ((size_t)(y0 + y + 1) * (size_t)G->W + (size_t)(x0 + x + 1)) * 4; float mean = s, var = arc_maxf(s2 - mean * mean, 0);
        p[0] = (uint8_t)(arc_clampf(mean / G->reach, 0, 1) * 255 + 0.5f); p[1] = (uint8_t)(arc_clampf(sqrtf(var) / G->reach, 0, 1) * 255 + 0.5f); p[2] = dead ? 255 : 0; p[3] = 255;
    }
    lg_border(G->work, G->W, x0, y0, LG_VIS);
}
static void lg_probe_bounce(lg_grid *G, int i) {   /* stage 2: the light found by the rays; later ones add what those surfaces get from the grid so far */
    arc_v3 o = lg_pos(G, i); const lg_hit *H = G->hit + (size_t)i * (size_t)G->rays; float L[LG_MAX_RAYS][3]; float *out = G->irr + (size_t)i * LG_IRR * LG_IRR * 3;
    if (G->dead[i]) { memset(out, 0, sizeof(float) * LG_IRR * LG_IRR * 3); return; }
    for (int r = 0; r < G->rays; r++) {
        memcpy(L[r], H[r].rad, sizeof L[r]); if (G->stage < 3 || H[r].tri < 0) continue;
        const lg_tri *q = &G->tri[H[r].tri]; arc_v3 d = G->dir[r], n = arc_v3_dot(q->n, d) > 0 ? arc_v3_scale(q->n, -1) : q->n; float c[3];
        float a = arc__lg_sample(G->g, G->work, arc_v3_madd(o, d, H[r].t), n, c); for (int k = 0; k < 3; k++) L[r][k] += q->alb[k] * arc__to_linear(c[k]) * a;
    }
    for (int y = 0; y < LG_IRR; y++) for (int x = 0; x < LG_IRR; x++, out += 3) {
        float s0 = 0, s1 = 0, s2 = 0; const float *w = G->iw + (size_t)(y * LG_IRR + x) * (size_t)G->rays;
        for (int r = 0; r < G->rays; r++) { s0 += L[r][0] * w[r]; s1 += L[r][1] * w[r]; s2 += L[r][2] * w[r]; }
        out[0] = arc__from_linear(s0); out[1] = arc__from_linear(s1); out[2] = arc__from_linear(s2);
    }
}
static void lg_encode(lg_grid *G) {   /* the irradiance into the picture; probes inside walls take their neighbours' */
    enum { N3 = LG_IRR * LG_IRR * 3 };
    for (int i = 0; i < G->n; i++) if (G->dead[i]) {
        int x = i % G->nx, z = i / G->nx % G->nz, y = i / (G->nx * G->nz), c = 0; float *o = G->irr + (size_t)i * N3;
        for (int k = 0; k < 6; k++) {
            int a = x + (k == 0) - (k == 1), b = y + (k == 2) - (k == 3), d = z + (k == 4) - (k == 5); if (a < 0 || b < 0 || d < 0 || a >= G->nx || b >= G->ny || d >= G->nz) continue;
            int j = a + G->nx * (d + G->nz * b); if (G->dead[j]) continue;
            c++; for (int q = 0; q < N3; q++) o[q] += G->irr[(size_t)j * N3 + (size_t)q];
        }
        if (c) for (int q = 0; q < N3; q++) o[q] /= (float)c;
    }
    for (int i = 0; i < G->n; i++) {
        int x0 = i % G->cols * LG_CW, y0 = i / G->cols * LG_CH + 16; const float *s = G->irr + (size_t)i * N3;
        for (int y = 0; y < LG_IRR; y++) for (int x = 0; x < LG_IRR; x++, s += 3) {
            float mx = arc_maxf(1, arc_maxf(s[0], arc_maxf(s[1], s[2]))), a = ceilf(arc_minf(mx, 16) * 255.0f / 16.0f); uint8_t *p = G->work + ((size_t)(y0 + y + 1) * (size_t)G->W + (size_t)(x0 + x + 1)) * 4;
            for (int k = 0; k < 3; k++) p[k] = (uint8_t)(arc_clampf(s[k] / (a * 16.0f / 255.0f), 0, 1) * 255 + 0.5f);
            p[3] = (uint8_t)a;
        }
        lg_border(G->work, G->W, x0, y0, LG_IRR);
    }
}
static void lg_step(lg_grid *G, int i) { if (G->stage == 1) lg_probe_trace(G, i); else lg_probe_bounce(G, i); }
typedef struct { lg_grid *G; int first, step; } lg_job;
static void lg_worker(void *p) { lg_job *j = (lg_job *)p; for (int i = j->first; i < j->G->n; i += j->step) lg_step(j->G, i); }
static void lg_drop(lg_grid *G) {
    free(G->tri); free(G->node); free(G->ord); free(G->hit); free(G->work); free(G->irr); free(G->dead); free(G->lt); free(G->dir); free(G->iw); free(G->vfirst); free(G->vray); free(G->vw);
    G->tri = NULL; G->node = NULL; G->ord = NULL; G->hit = NULL; G->work = NULL; G->irr = NULL; G->dead = NULL; G->lt = NULL; G->dir = NULL; G->iw = G->vw = NULL; G->vfirst = G->vray = NULL; G->ntri = G->captri = G->nnode = G->nlt = 0; G->stage = 0; G->next = 0;
}
static void lg_show(lg_grid *G, const uint8_t *px) {
    if (px != G->px) memcpy(G->px, px, (size_t)G->W * (size_t)G->H * 4);
    arc_texture t = { G->tex }; if (tex_ok(t)) arc_texture_update(t, G->px); else { t = arc_texture_create_ex(G->W, G->H, G->px, ARC_TEX_SMOOTH); arc_texture_set_name(t, "light grid"); G->tex = t.id; }
    G->ready = G->tex != 0;
}
static bool lg_advance(lg_grid *G) {   /* a stage is through: on to the next one, or finished */
    G->next = 0;
    if (G->stage >= 2) lg_encode(G);
    if (G->stage++ < 1 + G->bounces) return false;
    int dead = 0; for (int i = 0; i < G->n; i++) dead += G->dead[i];
    lg_show(G, G->work);
    printf("ARC log light grid %dx%dx%d baked: %d triangles, %d rays a probe, %d bounces, %d probes inside walls, %.0f ms\n", G->nx, G->ny, G->nz, G->ntri, G->rays, G->bounces, dead, G->took); fflush(stdout);
    lg_drop(G); return true;
}
static bool lg_headless(void) { return G.headless; }   /* (its pictures must not depend on the machine's speed) */
static double lg_now(void) { return arc_real_time() * 1000.0; }
static void lg_run_all(lg_grid *G) {   /* every core */
    const arc__threads *th = arc__load_threads(); int nt = th ? arc_clampi(th->cpus(), 1, 16) : 1; double t0 = lg_now();
    do {
        lg_job j[16]; void *h[16]; int k = 0;
        for (int i = 0; i < nt; i++) { j[i].G = G; j[i].first = i; j[i].step = nt; h[i] = NULL; }
        for (k = 1; k < nt; k++) h[k] = th->start(lg_worker, &j[k]);
        lg_worker(&j[0]); for (k = 1; k < nt; k++) { if (h[k]) th->join(h[k]); else lg_worker(&j[k]); }
        G->took += lg_now() - t0; t0 = lg_now();
    } while (!lg_advance(G));
}
void arc__lg_frame(void) {   /* once a frame: grids baking a little at a time */
    for (int i = 1; i < ARC__MAX_LGRIDS; i++) {
        lg_grid *g = &g_lg[i]; if (!g->used || !g->stage) continue;
        double t0 = lg_now(), t;
        do { lg_step(g, g->next++); t = lg_now() - t0; if (g->next >= g->n) { g->took += t; t0 = lg_now(); if (lg_advance(g)) break; t = 0; if (g->bake_ms > 0 && g->took > 0) break; } } while (t < (double)g->bake_ms);
        if (g->stage) g->took += lg_now() - t0;
    }
}

/* ---- the game's side ---- */
static bool lg_setup(lg_grid *G) {   /* sizes and constants from min, max, nx, ny, nz */
    G->n = G->nx * G->ny * G->nz; G->cols = arc_mini(64, G->n); int rows = (G->n + G->cols - 1) / G->cols; G->W = G->cols * LG_CW; G->H = rows * LG_CH;
    arc_v3 s = arc_v3_sub(G->max, G->min), d = arc_v3_make(s.x / (float)G->nx, s.y / (float)G->ny, s.z / (float)G->nz); float *g = G->g;
    g[0] = G->min.x + d.x * 0.5f; g[1] = G->min.y + d.y * 0.5f; g[2] = G->min.z + d.z * 0.5f; g[3] = 1; g[4] = 1 / d.x; g[5] = 1 / d.y; g[6] = 1 / d.z; g[7] = 1;
    g[8] = (float)G->nx; g[9] = (float)G->ny; g[10] = (float)G->nz; g[11] = (float)G->cols; g[12] = (float)G->W; g[13] = (float)G->H; G->reach = 1.5f * arc_v3_len(d); g[14] = G->reach; g[15] = arc_minf(d.x, arc_minf(d.y, d.z));
    free(G->px); G->px = (uint8_t *)arc__xalloc((size_t)G->W * (size_t)G->H * 4); return true;
}
static arc_light_grid lg_alloc(void) { arc_light_grid r = { 0 }; for (int i = 1; i < ARC__MAX_LGRIDS; i++) if (!g_lg[i].used) { memset(&g_lg[i], 0, sizeof g_lg[i]); g_lg[i].used = true; r.id = (uint32_t)i; return r; } arc_log("light grids: at most %d", ARC__MAX_LGRIDS - 1); return r; }
arc_light_grid arc_light_grid_create(const arc_light_grid_desc *d) {
    arc_light_grid r = { 0 }; if (!d || !R.ready) return r;
    arc_v3 s = arc_v3_sub(d->max, d->min); if (!(s.x > 0 && s.y > 0 && s.z > 0)) { arc_log("arc_light_grid_create: max must be above min on every axis"); return r; }
    r = lg_alloc(); lg_grid *G = lg_of(r); if (!G) return r;
    float sp = d->spacing > 0 ? d->spacing : 2.0f; int nx, ny, nz; bool grown = false;
    for (;;) { nx = arc_maxi((int)ceilf(s.x / sp - 0.01f), 1); ny = arc_maxi((int)ceilf(s.y / sp - 0.01f), 1); nz = arc_maxi((int)ceilf(s.z / sp - 0.01f), 1); if ((double)nx * ny * nz <= LG_MAX_PROBES) break; sp *= 1.05f; grown = true; }
    if (grown) arc_log("light grid: spacing %.2f gives more than %d probes; using %.2f", (double)d->spacing, LG_MAX_PROBES, (double)sp);
    G->min = d->min; G->max = d->max; G->nx = nx; G->ny = ny; G->nz = nz; G->rays = d->rays > 0 ? arc_clampi(d->rays, 32, LG_MAX_RAYS) : 1024; G->bounces = d->bounces > 0 ? arc_clampi(d->bounces, 1, 8) : 3; G->bake_ms = d->bake_ms;
    lg_setup(G); return r;
}
bool arc_light_grid_bake(arc_light_grid g, void (*scene)(void *user), void *user) {
    lg_grid *G = lg_of(g); if (!G || !scene) return false;
    if (!R.in_frame) { arc__hint("light-grid-bake", "arc_light_grid_bake works from draw(): it bakes what scene() draws, with the lights added so far"); return false; }
    lg_drop(G); G->took = 0; double t0 = lg_now();
    int raw = R.raw_count, imm = R.imm_count, line = R.line_count, ltri = R.ltri_count, lsh = R.lsh_count, cell = arc__draw_cell; int lt = R.lt_count; arc__draw_cell = 0;
    scene(user);
    arc__draw_cell = cell;
    for (int i = raw; i < R.raw_count; i++) lg_add_instance(G, &R.raw[i]);
    for (int i = imm; i + 2 < R.imm_count; i += 3) {
        const arc_vertex *v = &R.imm[i]; float a[3], no[3] = { 0, 0, 0 }; for (int k = 0; k < 3; k++) a[k] = arc__to_linear((float)((v->color >> (8 * k)) & 255) / 255.0f);
        lg_push(G, arc_v3_make(v[0].px, v[0].py, v[0].pz), arc_v3_make(v[1].px, v[1].py, v[1].pz), arc_v3_make(v[2].px, v[2].py, v[2].pz), a, no, true);
    }
    G->nlt = R.lt_count; G->lt = (float (*)[ARC__LT_FLOATS])arc__xalloc(sizeof G->lt[0] * (size_t)arc_maxi(G->nlt, 1)); memcpy(G->lt, R.lt, sizeof G->lt[0] * (size_t)G->nlt);
    if (!R.linear) for (int i = 0; i < G->nlt; i++) for (int k = 0; k < 3; k++) G->lt[i][4 + k] = arc__to_linear(G->lt[i][4 + k]);
    R.raw_count = raw; R.imm_count = imm; R.line_count = line; R.ltri_count = ltri; R.lt_count = lt; R.lsh_count = lsh;   /* nothing of it is drawn */
    for (int k = 0; k < 3; k++) { G->sun_dir[k] = R.light_dir[k]; G->sun[k] = arc__to_linear(R.light_col[k]); G->sky[4 + k] = R.ambient[k]; }
    G->sky_kind = 0;
    if (R.sky[3] > 0) { G->sky_kind = 1; memcpy(G->sky, R.sky, sizeof G->sky); }
    if (R.emap && tex_ok((arc_texture){ R.emap }) && arc__textures[R.emap].rgba) { G->sky_kind = 2; memcpy(G->em, R.em, sizeof G->em); G->em_w = arc__textures[R.emap].w; G->emap = arc__textures[R.emap].rgba; }
    if (!G->ntri) arc_log("arc_light_grid_bake: scene() drew no solid meshes");
    lg_tree(G);
    lg_weights(G);
    G->hit = (lg_hit *)arc__xalloc(sizeof(lg_hit) * (size_t)G->n * (size_t)G->rays); G->irr = (float *)arc__xalloc(sizeof(float) * (size_t)G->n * LG_IRR * LG_IRR * 3);
    G->work = (uint8_t *)arc__xalloc((size_t)G->W * (size_t)G->H * 4); G->dead = (uint8_t *)arc__xalloc((size_t)G->n); G->stage = 1; G->next = 0; G->took = lg_now() - t0;
    if (G->sky_kind == 2 && G->bake_ms > 0) {   /* the sky could change while a slow bake is at work: keep a plain copy of its colours */
        float c[3]; arc_v3 dir[3] = { { 0, 1, 0 }, { 0, 0, -1 }, { 0, -1, 0 } }; float keep[12] = { 0 }; for (int q = 0; q < 3; q++) { lg_sky(G, dir[q], c); if (q == 1) { float e[3]; c[0] = c[1] = c[2] = 0; for (int a = 0; a < 8; a++) { lg_sky(G, arc_v3_make(cosf((float)a * 0.785f), 0.05f, sinf((float)a * 0.785f)), e); for (int k = 0; k < 3; k++) c[k] += e[k] / 8; } } for (int k = 0; k < 3; k++) keep[q * 4 + k] = arc__from_linear(c[k]); }
        memcpy(G->sky, keep, sizeof keep); G->sky_kind = 1;
    }
    if (G->bake_ms <= 0 || lg_headless()) lg_run_all(G);
    if (R.lgrid == g.id) arc_set_light_grid(g, R.lg_int);
    return true;
}
bool arc_light_grid_ready(arc_light_grid g) { lg_grid *G = lg_of(g); return G && G->ready && !G->stage; }
void arc_light_grid_destroy(arc_light_grid g) {
    lg_grid *G = lg_of(g); if (!G) return;
    lg_drop(G); free(G->px); if (G->tex) arc_texture_destroy((arc_texture){ G->tex }); memset(G, 0, sizeof *G); if (R.lgrid == g.id) R.lgrid = 0;
}
void arc_set_light_grid(arc_light_grid g, float intensity) {
    R.lgrid = lg_of(g) ? g.id : 0; R.lg_int = intensity > 0 ? intensity : 1.0f;
    if (R.in_frame && R.pass_count) pass_copy_view(cur_pass());
}
/* a pass's constants (pass_copy_view) */
static void lg_pass(arc__pass *p) {
    const lg_grid *G = R.lgrid ? &g_lg[R.lgrid] : NULL; bool on = G && G->used && G->ready && tex_ok((arc_texture){ G->tex });
    p->lgrid = on ? G->tex : 0; if (on) { memcpy(p->lg, G->g, sizeof p->lg); p->lg[7] = R.lg_int; } else memset(p->lg, 0, sizeof p->lg);
}
/* 0.10.54 haze: the grid's light in the air at a point: the mean of what faces every way get there (as the meshes' ambient) */
bool arc__lg_air(arc_v3 p, bool linear, float out[3]) {
    const lg_grid *G = R.lgrid ? &g_lg[R.lgrid] : NULL; if (!G || !G->used || !G->ready || !G->px) return false;
    static const float N[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } }; float s[3] = { 0, 0, 0 }, wt = 0;
    for (int i = 0; i < 6; i++) { float c[3], a = arc__lg_sample(G->g, G->px, p, arc_v3_make(N[i][0], N[i][1], N[i][2]), c); for (int k = 0; k < 3; k++) s[k] += (linear ? arc__to_linear(c[k]) : c[k]) * a; wt += a; }
    if (wt < 0.5f) return false;
    for (int k = 0; k < 3; k++) out[k] = s[k] / wt * R.lg_int;
    return true;
}
/* the file: "ARCG", version, nx ny nz, min, max, then the picture (packs compress it) */
bool arc_light_grid_save(arc_light_grid g, const char *path) {
    lg_grid *G = lg_of(g); if (!G || !G->ready || !path) return false;
    size_t n = (size_t)G->W * (size_t)G->H * 4; uint8_t *b = (uint8_t *)arc__xalloc(44 + n); uint32_t h[5] = { 0x47435241u, 1, (uint32_t)G->nx, (uint32_t)G->ny, (uint32_t)G->nz };
    memcpy(b, h, 20); memcpy(b + 20, &G->min, 12); memcpy(b + 32, &G->max, 12); memcpy(b + 44, G->px, n);
    bool ok = arc_file_write(path, b, 44 + n); free(b); if (!ok) arc_log("cannot write light grid %s", path);
    return ok;
}
arc_light_grid arc__lg_from_memory(const uint8_t *b, size_t n) {
    arc_light_grid r = { 0 }; uint32_t h[5]; float f[6]; if (!b || n < 44) return r;
    memcpy(h, b, 20); memcpy(f, b + 20, 24); if (h[0] != 0x47435241u || h[1] != 1 || !h[2] || !h[3] || !h[4] || h[2] > LG_MAX_PROBES || h[3] > LG_MAX_PROBES || h[4] > LG_MAX_PROBES || (uint64_t)h[2] * h[3] * h[4] > LG_MAX_PROBES) return r;
    for (int k = 0; k < 3; k++) if (!(f[3 + k] > f[k]) || !(f[3 + k] - f[k] < 1e9f)) return r;
    int c = (int)(h[2] * h[3] * h[4]), cols = arc_mini(64, c), rows = (c + cols - 1) / cols; if (n != 44 + (size_t)cols * LG_CW * (size_t)rows * LG_CH * 4) return r;
    r = lg_alloc(); lg_grid *G = lg_of(r); if (!G) return r;
    G->nx = (int)h[2]; G->ny = (int)h[3]; G->nz = (int)h[4]; G->min = arc_v3_make(f[0], f[1], f[2]); G->max = arc_v3_make(f[3], f[4], f[5]); G->rays = 1024; G->bounces = 3;
    lg_setup(G); memcpy(G->px, b + 44, n - 44); lg_show(G, G->px); return r;
}
arc_light_grid arc_light_grid_load(const char *path) {
    arc_light_grid r = { 0 }; size_t cap = (size_t)16 << 20, n = 0; void *mem = R.ready && path ? malloc(cap) : NULL; if (!mem) return r;
    arc_arena a; arc_arena_init(&a, mem, cap); uint8_t *d = arc_file_read(path, &a, &n); if (d) r = arc__lg_from_memory(d, n); free(mem);
    if (!r.id) arc_log("cannot load light grid %s", path);
    return r;
}
void arc_draw_light_grid(arc_light_grid g, float size) {   /* debug: a ball a probe in the light it holds; red: inside a wall, not used */
    lg_grid *G = lg_of(g); if (!G || !G->ready || !R.in_frame) return;
    static arc_mesh ball; if (!ball.id) { ball = arc_mesh_sphere(0xFFFFFF, 12); arc_mesh_set_cast_shadow(ball, false); arc_mesh_set_name(ball, "light probe"); }
    if (size <= 0) size = G->g[15] * 0.15f;
    for (int i = 0; i < G->n; i++) {
        int x0 = i % G->cols * LG_CW, y0 = i / G->cols * LG_CH; float c[3] = { 0, 0, 0 }, q[4]; bool dead = G->px[((size_t)(y0 + 1) * (size_t)G->W + (size_t)x0 + 1) * 4 + 2] > 127;
        for (int k = 0; k < 6; k++) { oct_px(G->px, G->W, x0, y0 + 16, LG_IRR, arc_v3_make(k == 0 ? 1.0f : k == 1 ? -1.0f : 0, k == 2 ? 1.0f : k == 3 ? -1.0f : 0, k == 4 ? 1.0f : k == 5 ? -1.0f : 0), q); for (int j = 0; j < 3; j++) c[j] += q[j] * q[3] * 16.0f / 6; }
        uint32_t rgb = dead ? 0xFF2020 : ((uint32_t)(arc_clampf(c[0], 0, 1) * 255) << 16) | ((uint32_t)(arc_clampf(c[1], 0, 1) * 255) << 8) | (uint32_t)(arc_clampf(c[2], 0, 1) * 255);
        float s = dead ? size * 0.5f : size; int before = R.raw_count;
        draw_mesh_full(ball, arc_m4_trs_y(lg_pos(G, i), 0, arc_v3_make(s, s, s)), rgb, 1, 0, 0, 0, ARC__MB_OPAQUE, 1, -1); if (R.raw_count > before) R.raw[before].inst.extra[2] = 1;
    }
}
static void lg_json(arc_json *j) {   /* frame.lights[0].light_grid */
    if (!R.lgrid || !g_lg[R.lgrid].used) return;
    const lg_grid *G = &g_lg[R.lgrid]; arc_json_obj_k(j, "light_grid"); arc_json_arr_k(j, "probes"); arc_json_int(j, G->nx); arc_json_int(j, G->ny); arc_json_int(j, G->nz); arc_json_end(j);
    arc_json_num_k(j, "intensity", R.lg_int); arc_json_bool_k(j, "ready", G->ready && !G->stage); arc_json_end(j);
}

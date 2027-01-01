/* ARC 0.10.69 temporal anti-aliasing (arc_post.taa). Included by arc_gfx.c.
   Each frame the 3D is drawn a fraction of a pixel to the side (arc__pass.view_proj only: culling, picking, world_to_screen and the
   mirrors' planes use the exact matrices), and joined with the picture so far: for every pixel, where its point of the world was on the
   last picture (from the depth and the last camera), that colour, held within the colours around the pixel now, and a tenth of the new
   one (up to four tenths as it moves, or old pictures laid over each other go soft). The joining: ARC__TAA_SRC (arc_internal.h; GLSL and HLSL) and soft_taa (arc_soft.c, the reference). It runs first of the post
   effects, on the scene buffer; everything after it reads its result.
   The first picture of a surface is drawn without a shift and shown as it is. Headless runs draw only the frames asked for, so there
   it is off unless --render-all draws every one. */
typedef struct { uint32_t key; bool shd; float extra[4], fx3, model[16]; } taa_item;   /* a mesh of the last picture */
typedef struct { uint64_t *h; int *at; taa_item *it; int cap, itcap, n; } taa_set;   /* them, found by a hash of mesh and matrix */
typedef struct { uint32_t target; int w, h, n; uint64_t used; float vp[16]; taa_set was; uint16_t mark[144]; arc_v3 eye, ahead; float step; } taa_view;   /* one surface: 0 the screen, or a target / viewport */
static taa_view g_taa[1 + ARC__PSET_MAX];
/* What moves by itself: a mesh instance that was not in the last picture with the very same matrix (and every posed or shader-moved one),
   or was there and is not now. The areas it touches, now and in the last picture, are joined strictly. The screen is 64 x 36 areas, 16 to a number. */
#define TAA_MOST 65536
static uint64_t taa_hash(const raw_instance *r) {
    uint64_t h = 0x9E3779B97F4A7C15ull ^ ((uint64_t)r->key * 0xD6E8FEB86659FD93ull); uint64_t w[8]; memcpy(w, r->inst.model, sizeof w);
    for (int i = 0; i < 8; i++) { h = (h ^ w[i]) * 0xFF51AFD7ED558CCDull; h ^= h >> 32; }
    return h ? h : 1;
}
static void taa_mark(const arc__pass *p, const raw_instance *r, uint16_t *mark) {
    const arc__mesh_rec *M = &arc__meshes[r->key >> 1]; arc_v3 lo = M->lo, hi = M->hi; oc_box(&r->inst, r->key >> 1, r->shd != 0, &lo, &hi);
    arc_m4 at; memcpy(at.m, r->inst.model, sizeof at.m); arc_m4 vp = arc_m4_mul(p->view_proj_std, at); float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    arc_v4 c[8]; for (int k = 0; k < 8; k++) c[k] = arc_m4_mul_v4(vp, (arc_v4){ k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z, 1 });
    const float W = 0.05f;   /* its corners, or where its edges pass a plane a little in front of the camera */
    #define TAA_AT(X_, Y_) { float x = (X_), y = (Y_); x0 = arc_minf(x0, x); x1 = arc_maxf(x1, x); y0 = arc_minf(y0, y); y1 = arc_maxf(y1, y); }
    for (int k = 0; k < 8; k++) {   /* (0.11.8: a corner in front once, not once an edge) */
        const arc_v4 *a = &c[k]; if (a->w >= W) { TAA_AT(a->x / a->w, a->y / a->w) continue; }
        for (int b = 0; b < 3; b++) { const arc_v4 *e = &c[k ^ (1 << b)]; if (e->w < W) continue; float q = (W - a->w) / (e->w - a->w), w = a->w + (e->w - a->w) * q; TAA_AT((a->x + (e->x - a->x) * q) / w, (a->y + (e->y - a->y) * q) / w) }
    }
    #undef TAA_AT
    if (x0 > x1) return;
    float px = 6.0f / (float)(p->target ? p->width : Q.w), py = 6.0f / (float)(p->target ? p->height : Q.h); x0 -= px; x1 += px; y0 -= py; y1 += py; if (x1 < -1 || x0 > 1 || y1 < -1 || y0 > 1) return;   /* (three pixels round it) */
    int a = arc_clampi((int)((arc_maxf(x0, -1) + 1) * 32), 0, 63), b = arc_clampi((int)((arc_minf(x1, 1) + 1) * 32), 0, 63), t = arc_clampi((int)((1 - arc_minf(y1, 1)) * 18), 0, 35), u = arc_clampi((int)((1 - arc_maxf(y0, -1)) * 18), 0, 35);
    for (int y = t; y <= u; y++) for (int x = a; x <= b; x++) mark[y * 4 + (x >> 4)] = (uint16_t)(mark[y * 4 + (x >> 4)] | 1u << (x & 15));
}
static int taa_find(const taa_set *t, uint64_t h) { for (size_t at = (size_t)h & (size_t)(t->cap - 1); t->h[at]; at = (at + 1) & (size_t)(t->cap - 1)) if (t->h[at] == h) return t->at[at]; return -1; }
static void taa_moving(taa_view *V, int first, uint32_t target, float *out) {
    int n = 0; for (int k = first; k < R.pass_count; k++) if (R.passes[k].target == target) n += R.passes[k].inst_count;
    static taa_set now; uint16_t mark[144]; memset(mark, 0, sizeof mark); taa_set *was = &V->was; const arc__pass *view = &R.passes[first];
    if (n > TAA_MOST) n = 0;   /* a cloud of meshes: taken as standing still */
    else {
        int cap = 64; while (cap < n * 2) cap *= 2;
        if (cap > now.cap) { free(now.h); free(now.at); now.h = (uint64_t *)arc__xalloc(sizeof(uint64_t) * (size_t)cap); now.at = (int *)arc__xalloc(sizeof(int) * (size_t)cap); now.cap = cap; }
        if (n > now.itcap) { free(now.it); now.itcap = n + n / 2; now.it = (taa_item *)arc__xalloc(sizeof(taa_item) * (size_t)now.itcap); }
        memset(now.h, 0, sizeof(uint64_t) * (size_t)now.cap); now.n = 0; bool known = was->cap > 0;
        for (int k = first; k < R.pass_count; k++) if (R.passes[k].target == target) for (int i = R.passes[k].inst_first; i < R.passes[k].inst_first + R.passes[k].inst_count; i++) {
            const raw_instance *r = &R.raw[i]; uint64_t h = taa_hash(r); size_t at = (size_t)h & (size_t)(now.cap - 1); while (now.h[at] && now.h[at] != h) at = (at + 1) & (size_t)(now.cap - 1);
            if (r->inst.extra[1] > 0 || r->shd || (known && taa_find(was, h) < 0)) { taa_mark(&R.passes[k], r, mark); view = &R.passes[k]; }
            if (now.h[at]) continue;
            now.h[at] = h; now.at[at] = now.n; taa_item *t = &now.it[now.n++]; t->key = r->key; t->shd = r->shd != 0; memcpy(t->extra, r->inst.extra, sizeof t->extra); t->fx3 = r->inst.fx[3]; memcpy(t->model, r->inst.model, sizeof t->model);
        }
        if (known) for (int at = 0; at < was->cap; at++) if (was->h[at] && taa_find(&now, was->h[at]) < 0) {   /* what has left */
            const taa_item *t = &was->it[was->at[at]]; if (!arc__meshes[t->key >> 1].used || t->extra[1] > 0) continue;   /* (posed ones were marked when they were drawn) */
            raw_instance r; memset(&r, 0, sizeof r); r.key = t->key; r.shd = t->shd; r.inst.fx[3] = t->fx3; memcpy(r.inst.model, t->model, sizeof t->model); taa_mark(view, &r, mark);
        }
        taa_set t = *was; *was = now; now = t;
    }
    for (int i = 0; i < 144; i++) { out[i] = (float)(mark[i] | V->mark[i]); V->mark[i] = mark[i]; }
}
static float taa_halton(int i, int b) { float f = 1, r = 0; while (i > 0) { f /= (float)b; r += f * (float)(i % b); i /= b; } return r; }
bool arc__inverse_d(const float *a, double *o) {   /* in doubles: a camera that stands still must land on the same pixel */
    double m[4][8]; for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { m[r][c] = (double)a[c * 4 + r]; m[r][4 + c] = r == c ? 1.0 : 0.0; }
    for (int c = 0; c < 4; c++) {
        int p = c; for (int r = c + 1; r < 4; r++) if (fabs(m[r][c]) > fabs(m[p][c])) p = r;
        if (fabs(m[p][c]) < 1e-300) return false;
        if (p != c) for (int k = 0; k < 8; k++) { double t = m[c][k]; m[c][k] = m[p][k]; m[p][k] = t; }
        double d = 1.0 / m[c][c]; for (int k = 0; k < 8; k++) m[c][k] *= d;
        for (int r = 0; r < 4; r++) if (r != c) { double q = m[r][c]; for (int k = 0; k < 8; k++) m[r][k] -= q * m[c][k]; }
    }
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) o[c * 4 + r] = m[r][4 + c];
    return true;
}
/* before the passes' ivp are worked out; mode as gfx_end_mode's */
#define TAA_W(p) ((p)->target ? (p)->width : Q.w)   /* 0.11.3: the pixels it is drawn with, not the window's */
#define TAA_H(p) ((p)->target ? (p)->height : Q.h)
static void taa_passes(int mode) {
    for (int pi = 0; pi < R.pass_count; pi++) {
        arc__pass *p = &R.passes[pi]; p->taa[3] = p->taa_bias = 0; if (p->post[ARC__POST_ON] <= 0 || p->post[ARC__POST_TAA] <= 0) continue;
        bool first = true; for (int k = 0; k < pi && first; k++) if (R.passes[k].target == p->target && R.passes[k].post[ARC__POST_TAA] > 0) first = false;
        if (!first) continue;
        if (!arc__taa_live || mode == 0 || (mode == 1 && !p->target)) { for (int k = pi; k < R.pass_count; k++) if (R.passes[k].target == p->target) R.passes[k].post[ARC__POST_TAA] = 0; continue; }
        arc__pass *src = NULL; for (int k = pi; k < R.pass_count; k++) { arc__pass *q = &R.passes[k]; if (q->target == p->target && (!src || q->mb_count || q->imm_count)) src = q; }   /* the camera of the last pass with 3D, as ssao */
        taa_view *V = NULL, *old = &g_taa[0];
        for (int i = 0; i < (int)(sizeof g_taa / sizeof g_taa[0]); i++) { if (g_taa[i].used && g_taa[i].target == p->target) V = &g_taa[i]; if (g_taa[i].used < old->used) old = &g_taa[i]; }
        if (!V) { V = old; free(V->was.h); free(V->was.at); free(V->was.it); memset(V, 0, sizeof *V); V->target = p->target; }
        if (V->w != TAA_W(p) || V->h != TAA_H(p) || V->used + 8 < arc__gfx_frame) V->n = 0;
        {   /* 0.10.85 a cut (a teleport, another camera): turned by more than 40 degrees in one frame, or moved far more than the frame before: starts afresh, or the old view lingers in the new one */
            const float *m = src->view_proj_std.m; arc_v3 ahead = arc_v3_norm(arc_v3_make(m[3], m[7], m[11])); float step = arc_v3_dist(src->eye, V->eye);
            if (V->n && (arc_v3_dot(ahead, V->ahead) < 0.766f || step > 4 + V->step * 6)) V->n = 0;
            V->eye = src->eye; V->ahead = ahead; V->step = step;
        }
        int n = V->n; float jx = n ? taa_halton((n - 1) % 8 + 1, 2) - 0.5f : 0, jy = n ? taa_halton((n - 1) % 8 + 1, 3) - 0.5f : 0;   /* pixels, y up */
        for (int k = pi; k < R.pass_count; k++) {
            arc__pass *q = &R.passes[k]; if (q->target != p->target) continue;
            float *m = q->view_proj.m, sx = 2 * jx / (float)TAA_W(p), sy = 2 * jy / (float)TAA_H(p); for (int c = 0; c < 4; c++) { m[c * 4] += sx * m[c * 4 + 3]; m[c * 4 + 1] += sy * m[c * 4 + 3]; }
            q->taa[0] = jx; q->taa[1] = jy; q->taa[2] = n ? arc_maxf(0.1f, 1.0f / (float)(n + 1)) : 1.0f; q->taa[3] = (float)(n + 1); q->taa_bias = n ? ARC__TAA_BIAS : 0;
        }
        taa_moving(V, pi, p->target, src->taa_k);
        double iv[16]; if (arc__inverse_d(src->view_proj.m, iv)) {
            if (src->zrev) for (int r = 0; r < 4; r++) { iv[12 + r] += 0.5 * iv[8 + r]; iv[8 + r] *= 0.5; }   /* (as ivp: takes depth * 2 - 1) */
            for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { double s = 0; for (int k = 0; k < 4; k++) s += (double)V->vp[k * 4 + r] * iv[c * 4 + k]; src->taa_m[c * 4 + r] = (float)s; }
        } else for (int k = pi; k < R.pass_count; k++) if (R.passes[k].target == p->target) R.passes[k].taa[2] = 1;
        memcpy(V->vp, src->view_proj_std.m, sizeof V->vp); V->w = TAA_W(p); V->h = TAA_H(p); V->used = arc__gfx_frame; if (V->n < 1 << 20) V->n++;
    }
}

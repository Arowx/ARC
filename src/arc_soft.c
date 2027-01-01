/* ARC software renderer: used by --headless for screenshots, and as a reference for the GPU backends.
 * Same shading model as the GPU shaders: per-pixel Lambert + ambient + emissive + rim, linear or exponential fog,
 * textures with mipmaps (one level per triangle here), skinning, cut-out alpha, see-through and additive passes.
 * Render targets draw straight into their texture's RGBA buffer, so later passes can sample them. */
#include "arc_internal.h"

static struct {
    int w, h; uint8_t *screen; float *screen_depth;     /* the screen */
    float *tdepth[ARC__MAX_TEXTURES]; int tdw[ARC__MAX_TEXTURES], tdh[ARC__MAX_TEXTURES];   /* depth for targets */
    /* the buffers being drawn into now */
    int cw, ch; uint8_t *color; float *depth;
    bool share;                                         /* 0.10.47: the HDR buffer's alpha takes the ambient share */
    float *fcolor;                                      /* drawing 3D into the HDR screen (post-processing on) */
    int blend; bool clip; int x0, y0, x1, y1;   /* clip box, exclusive max */
    float sdf2d;                                /* 0.10.1: the 2D batch is distance-field text */
    int na;                                     /* 0.10.1: attributes in use (A_BASE, or A_COUNT with a paint pattern) */
    float *smap; int sres, sstride;                     /* shadow map: depth 0..1, rows bottom-up like a GL texture */
    float *lmap; int lres;                              /* 0.9.5 light shadow atlas: 6 x 4 faces of lres (see arc__pass.lsh_n) */
    float sdis;                                         /* the shadow instance's dissolve */
    int sx0, sy0, scn;                                  /* the cascade being drawn: its square in the atlas */
    float *hdr; int hw, hh;                             /* HDR screen for post-processing */
    float *past; uint8_t *past_go; int pw, ph;          /* 0.10.69 the picture so far, and how fast each pixel moved (soft_taa) */
    float *ao; int aw, ah;                              /* ssao: r = ao * geometry, g = geometry (hw x hh) */
    float *bloom[ARC__BLOOM_LEVELS], *bup[ARC__BLOOM_LEVELS]; int bw[ARC__BLOOM_LEVELS], bh[ARC__BLOOM_LEVELS];
    float *tdown[ARC__TILT_LEVELS], *tup[ARC__TILT_LEVELS]; int tw[ARC__TILT_LEVELS], th[ARC__TILT_LEVELS];   /* tilt-shift blur */
    /* 0.8.2: post buffers of targets with their own post effects (swapped into the fields above while used) */
    struct soft_pset { float *hdr; int hw, hh; float *past; uint8_t *past_go; int pw, ph; float *ao; int aw, ah; float *bloom[ARC__BLOOM_LEVELS], *bup[ARC__BLOOM_LEVELS]; int bw[ARC__BLOOM_LEVELS], bh[ARC__BLOOM_LEVELS];
                       float *tdown[ARC__TILT_LEVELS], *tup[ARC__TILT_LEVELS]; int tw[ARC__TILT_LEVELS], th[ARC__TILT_LEVELS]; } tps[ARC__PSET_MAX];
    uint32_t tps_id[ARC__PSET_MAX];
} S;
typedef struct soft_pset soft_pset;
static void pset_swap(soft_pset *p) {   /* exchange the screen's post buffers with a target's */
    soft_pset t = *p;
    p->past = S.past; p->past_go = S.past_go; p->pw = S.pw; p->ph = S.ph; S.past = t.past; S.past_go = t.past_go; S.pw = t.pw; S.ph = t.ph;
    p->hdr = S.hdr; p->hw = S.hw; p->hh = S.hh; p->ao = S.ao; p->aw = S.aw; p->ah = S.ah;
    memcpy(p->bloom, S.bloom, sizeof S.bloom); memcpy(p->bup, S.bup, sizeof S.bup); memcpy(p->bw, S.bw, sizeof S.bw); memcpy(p->bh, S.bh, sizeof S.bh);
    memcpy(p->tdown, S.tdown, sizeof S.tdown); memcpy(p->tup, S.tup, sizeof S.tup); memcpy(p->tw, S.tw, sizeof S.tw); memcpy(p->th, S.th, sizeof S.th);
    S.hdr = t.hdr; S.hw = t.hw; S.hh = t.hh; S.ao = t.ao; S.aw = t.aw; S.ah = t.ah;
    memcpy(S.bloom, t.bloom, sizeof S.bloom); memcpy(S.bup, t.bup, sizeof S.bup); memcpy(S.bw, t.bw, sizeof S.bw); memcpy(S.bh, t.bh, sizeof S.bh);
    memcpy(S.tdown, t.tdown, sizeof S.tdown); memcpy(S.tup, t.tup, sizeof S.tup); memcpy(S.tw, t.tw, sizeof S.tw); memcpy(S.th, t.th, sizeof S.th);
}
static void pset_free(soft_pset *p) {
    free(p->hdr); free(p->ao); free(p->past); free(p->past_go);
    for (int i = 0; i < ARC__BLOOM_LEVELS; i++) { free(p->bloom[i]); free(p->bup[i]); }
    for (int i = 0; i < ARC__TILT_LEVELS; i++) { free(p->tdown[i]); free(p->tup[i]); }
    memset(p, 0, sizeof *p);
}
static soft_pset *pset_for(uint32_t id, bool make) {   /* the post buffers of target id (a free slot if make) */
    for (int i = 0; i < ARC__PSET_MAX; i++) if (S.tps_id[i] == id) return &S.tps[i];
    if (make) for (int i = 0; i < ARC__PSET_MAX; i++) if (!S.tps_id[i]) { S.tps_id[i] = id; return &S.tps[i]; }
    return NULL;
}

static bool soft_init(void) { return true; }
static void soft_shutdown(void) {
    free(S.screen); free(S.screen_depth); free(S.smap); free(S.hdr); free(S.ao); free(S.past); free(S.past_go);
    for (int i = 0; i < ARC__BLOOM_LEVELS; i++) { free(S.bloom[i]); free(S.bup[i]); }
    for (int i = 0; i < ARC__TILT_LEVELS; i++) { free(S.tdown[i]); free(S.tup[i]); }
    for (int i = 0; i < ARC__MAX_TEXTURES; i++) free(S.tdepth[i]);
    for (int i = 0; i < ARC__PSET_MAX; i++) pset_free(&S.tps[i]);
    memset(&S, 0, sizeof S);
}
static bool soft_mesh_create(uint32_t id, const arc_vertex *v, int vc, const uint32_t *idx, int ic, const uint8_t *skin) { (void)id; (void)v; (void)vc; (void)idx; (void)ic; (void)skin; return true; }
static void soft_mesh_update(uint32_t id, const arc_vertex *v, int vc) { (void)id; (void)v; (void)vc; }
static void soft_mesh_destroy(uint32_t id) { (void)id; }
static bool soft_tex_create(uint32_t id, int w, int h, const uint8_t *p, int flags) { (void)id; (void)w; (void)h; (void)p; (void)flags; return true; }
static void soft_tex_update(uint32_t id, int w, int h, const uint8_t *p) { (void)id; (void)w; (void)h; (void)p; }
static bool soft_target_create(uint32_t id, int w, int h, bool s) { (void)id; (void)w; (void)h; (void)s; return true; }
static void soft_tex_destroy(uint32_t id) {
    free(S.tdepth[id]); S.tdepth[id] = NULL;
    soft_pset *ps = pset_for(id, false); if (ps) { pset_free(ps); for (int i = 0; i < ARC__PSET_MAX; i++) if (S.tps_id[i] == id) S.tps_id[i] = 0; }
}
static void soft_tex_set_smooth(uint32_t id, bool s) { (void)id; (void)s; }

typedef struct { float x, y, z, w; float r, g, b, a; float u, v; } sv;   /* 2D: screen vertex + colour + uv */

static inline uint8_t to8(float f) { return (uint8_t)(arc_clampf(f, 0, 1) * 255.0f + 0.5f); }

/* texel fetch with the texture's wrap mode */
static bool g_wrap;   /* 0.8.8: hex / world-mapped colour sampling repeats whatever the texture's addressing */
static inline const uint8_t *texel(const arc__tex_rec *t, int level, int x, int y) {
    int w = t->mw[level], h = t->mh[level];
    if ((t->flags & ARC_TEX_REPEAT) || g_wrap) { x %= w; if (x < 0) x += w; y %= h; if (y < 0) y += h; }
    else { x = arc_clampi(x, 0, w - 1); y = arc_clampi(y, 0, h - 1); }
    return t->mip[level] + ((size_t)y * w + x) * 4;
}
static void sample_lod(const arc__tex_rec *t, int level, float u, float v, float out[4]) {
    if (!t || !t->rgba) { out[0] = out[1] = out[2] = out[3] = 1; return; }
    if (level >= t->levels) level = t->levels - 1;
    if (level < 0 || !t->mip[level]) level = 0;
    if (!t->mip[0]) { out[0] = out[1] = out[2] = out[3] = 1; return; }
    int w = t->mw[level], h = t->mh[level];
    if (!t->smooth) {
        const uint8_t *p = texel(t, level, (int)floorf(u * (float)w), (int)floorf(v * (float)h));
        out[0] = p[0] / 255.0f; out[1] = p[1] / 255.0f; out[2] = p[2] / 255.0f; out[3] = p[3] / 255.0f;
        return;
    }
    float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy;
    float acc[4] = { 0, 0, 0, 0 };
    for (int k = 0; k < 4; k++) {
        const uint8_t *p = texel(t, level, ix + (k & 1), iy + (k >> 1));
        float wgt = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay);
        for (int c = 0; c < 4; c++) acc[c] += p[c] / 255.0f * wgt;
    }
    memcpy(out, acc, sizeof acc);
}
static void sample(const arc__tex_rec *t, float u, float v, float out[4]) { sample_lod(t, 0, u, v, out); }

/* rasterise a 2D screen-space triangle (blended, textured, clipped) */
static void raster2d(const sv *a, const sv *b, const sv *c, const arc__tex_rec *tex) {
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-12f) return;
    if (area > 0) { const sv *t = b; b = c; c = t; area = -area; }
    int minx = (int)floorf(arc_minf(a->x, arc_minf(b->x, c->x))), maxx = (int)ceilf(arc_maxf(a->x, arc_maxf(b->x, c->x)));
    int miny = (int)floorf(arc_minf(a->y, arc_minf(b->y, c->y))), maxy = (int)ceilf(arc_maxf(a->y, arc_maxf(b->y, c->y)));
    int lx = 0, ly = 0, hx = S.cw, hy = S.ch;
    if (S.clip) { lx = arc_maxi(lx, S.x0); ly = arc_maxi(ly, S.y0); hx = arc_mini(hx, S.x1); hy = arc_mini(hy, S.y1); }
    minx = arc_maxi(minx, lx); miny = arc_maxi(miny, ly); maxx = arc_mini(maxx, hx - 1); maxy = arc_mini(maxy, hy - 1);
    float inv = 1.0f / area;
    /* fill rule: a pixel centre exactly on an edge belongs to only one of the two triangles sharing it
       (they walk the edge in opposite directions), so blended quads have no double-drawn seam */
    #define OWN(dx, dy) ((dy) > 0 || ((dy) == 0 && (dx) > 0))
    bool own0 = OWN(c->x - b->x, c->y - b->y), own1 = OWN(a->x - c->x, a->y - c->y), own2 = OWN(b->x - a->x, b->y - a->y);
    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        for (int x = minx; x <= maxx; x++) {
            float px = (float)x + 0.5f;
            float e0 = (c->x - b->x) * (py - b->y) - (c->y - b->y) * (px - b->x);
            float e1 = (a->x - c->x) * (py - c->y) - (a->y - c->y) * (px - c->x);
            float e2 = (b->x - a->x) * (py - a->y) - (b->y - a->y) * (px - a->x);
            if (e0 > 0 || e1 > 0 || e2 > 0) continue;   /* area < 0, so inside means e <= 0 */
            if ((e0 == 0 && !own0) || (e1 == 0 && !own1) || (e2 == 0 && !own2)) continue;
            float w0 = e0 * inv, w1 = e1 * inv, w2 = 1.0f - w0 - w1;
            uint8_t *o = S.color + ((size_t)y * S.cw + x) * 4;
            float col[4] = { w0 * a->r + w1 * b->r + w2 * c->r, w0 * a->g + w1 * b->g + w2 * c->g,
                             w0 * a->b + w1 * b->b + w2 * c->b, w0 * a->a + w1 * b->a + w2 * c->a }, t[4];
            float su = w0 * a->u + w1 * b->u + w2 * c->u;
            if (su < -2048.0f) t[0] = t[1] = t[2] = t[3] = 1.0f;   /* plain triangles (ARC__UV_PLAIN): white */
            else sample(tex, su, w0 * a->v + w1 * b->v + w2 * c->v, t);
            if (S.sdf2d > 0 && su >= -2048.0f) { float dd = (t[3] - 0.5f) * S.sdf2d, e = arc_clampf(dd + 0.5f, 0, 1); t[0] = t[1] = t[2] = 1.0f; t[3] = e * e * (3.0f - 2.0f * e); }   /* 0.10.1 distance-field text */
            for (int k = 0; k < 4; k++) col[k] *= t[k];
            float d[4] = { o[0] / 255.0f, o[1] / 255.0f, o[2] / 255.0f, o[3] / 255.0f }, al = col[3];
            switch (S.blend) {
            case ARC__BLEND_ADD: if (al <= 0) continue; for (int k = 0; k < 3; k++) d[k] += col[k] * al; d[3] += al; break;
            case ARC__BLEND_MULTIPLY: for (int k = 0; k < 4; k++) d[k] *= col[k]; break;
            case ARC__BLEND_NONE: memcpy(d, col, sizeof d); break;
            default: if (al <= 0) continue; for (int k = 0; k < 3; k++) d[k] = col[k] * al + d[k] * (1 - al); d[3] = al + d[3] * (1 - al); break;
            }
            o[0] = to8(d[0]); o[1] = to8(d[1]); o[2] = to8(d[2]); o[3] = to8(d[3]);
        }
    }
}

/* ---- 3D: per-pixel shading, the same formula as the GPU shaders ---- */
enum { A_WX, A_WY, A_WZ, A_NX, A_NY, A_NZ, A_R, A_G, A_B, A_A, A_U, A_V, A_OX, A_OY, A_OZ, A_BX, A_BY, A_BZ, A_PM, A_COUNT };   /* O: the model's own position (dissolve); 0.10.1 B: bind pose, PM: in the pattern's part mask (only with a pattern) */
#define A_BASE A_BX   /* attributes interpolated without a paint pattern */
typedef struct { float x, y, z, w; float at[A_COUNT]; } v3;   /* clip-space position + attributes */
typedef struct {                       /* what stays the same over one instance */
    const arc__pass *P; const arc__instance *in; const arc__tex_rec *tex;
    int mode;                          /* 0 cull back faces, 2 cull front faces, 3 double-sided */
    int blend;                         /* ARC__MB_* */
    const float *mat;                  /* material (arc__mesh_rec.mat) or NULL */
    const arc__tex_rec *mt[3];         /* its normal, orm and emissive maps (NULL = none) */
    float T[3], B[3]; bool tb;         /* this triangle's dP/du and -dP/dv (normal maps) */
    int zf, zw;                        /* depth compare (ARC__Z_*) and whether it writes depth (0.6.3) */
    float soft;                        /* 0.7 soft particle fade distance (0 = off) */
    int zrev;                          /* 0.7.2 reversed-Z pass: depth 1 near .. 0 far, compares swapped (see arc__pass.zrev) */
    const float *m2;                   /* 0.8.4 arc__mesh_rec.mat2 or NULL (no detail map, no hex tiling) */
    const arc__tex_rec *dt, *mk;       /* its detail map and the map's breakup mask (NULL = none) */
    int dplane;                        /* this triangle's detail plane: 0 (x, z), 1 (z, y), 2 (x, y); -1 = mesh uv */
    int bplane;                        /* 0.8.8 the same for a world-mapped colour texture (-1 = mesh uv) */
    const arc__tex_rec *rt; float ramt;   /* 0.8.7 the pass's reflection and this mesh's amount (NULL / 0 = none) */
    int px, py;                        /* the pixel being shaded (reflections) */
    float share;                       /* 0.10.47: its ambient share (ARC__POST_SSAO_AMB), for opaque ones */
    bool cut, back, flipw;             /* 0.9.9 cutaway on this mesh; the triangle being drawn faces away; winding flipped */
    const arc__tex_rec *pt; float pt2[4], pt3[4]; bool pt3on;   /* 0.8.8 the batch's paint mask and second colour (NULL = none) */
    const arc__tex_rec *gt; float gc[3][4];   /* 0.10.15 the batch's glow mask (NULL = none) and its groups' colour x strength */
    arc__shader_rec *sh;                 /* 0.10.52 the batch's custom shader with a surface() (NULL = none) */
    const arc__pattern *pat; int paxis;   /* 0.10.1 the batch's paint pattern (NULL = none); this triangle's face axis (bind pose) */
    const arc__tex_rec *sl[ARC__MAX_LAYERS]; const float *m3; int nsl;   /* 0.9.6 splat layers (CPU copies), ARC__MAT3_*, count (0 = off) */
} shade_ctx;
/* soft particles (all renderers, see arc__pass.soft): fade with the distance along the pixel's ray from this
   point to what the depth buffer holds there */
static float soft_fade(const arc__pass *P, int x, int y, float depth, const float *at, float soft) {
    const float *m = P->ivp;   /* column-major */
    float nx = ((float)x + 0.5f) / (float)S.cw * 2.0f - 1.0f, ny = 1.0f - ((float)y + 0.5f) / (float)S.ch * 2.0f, nz = P->zrev ? depth * 2.0f - 1.0f : depth;
    float w = m[3] * nx + m[7] * ny + m[11] * nz + m[15];
    if (fabsf(w) < 1e-12f) return 1.0f;
    float sx = (m[0] * nx + m[4] * ny + m[8] * nz + m[12]) / w, sy = (m[1] * nx + m[5] * ny + m[9] * nz + m[13]) / w, sz = (m[2] * nx + m[6] * ny + m[10] * nz + m[14]) / w;
    float dx = sx - at[0], dy = sy - at[1], dz = sz - at[2];
    return arc_clampf(sqrtf(dx * dx + dy * dy + dz * dz) / soft, 0, 1);
}
static float g_mip_bias;   /* 0.10.69 arc__pass.taa_bias */
static int lod_for(const arc__tex_rec *t, float uv_ratio) {   /* mip level: texels covered per pixel */
    if (!t || t->levels <= 1 || uv_ratio <= 0) return 0;
    float r = uv_ratio * (float)t->w * (float)t->h; int lod = r > 1 ? (int)fmaxf(0.5f * log2f(r) + 0.5f + g_mip_bias, 0) : 0;
    return lod >= t->levels ? t->levels - 1 : lod;
}
/* 0.10.71 parallax mapping: the reference for ARC__PX_SRC (arc_internal.h); returns how much sun reaches the point */
static float px_run(const shade_ctx *C, arc_v3 wp, arc_v3 n, float uv_ratio, float uv[2]) {
    const arc__tex_rec *t0 = C->mt[0]; const arc__pass *P = C->P; const float dp = C->mat[ARC__MAT_HDEPTH], sh = C->mat[ARC__MAT_HSHADOW]; if (!t0 || !C->tb || uv_ratio <= 0) return 1;
    arc_v3 Pu = arc_v3_make(C->T[0], C->T[1], C->T[2]), Pv = arc_v3_make(-C->B[0], -C->B[1], -C->B[2]), d = arc_v3_norm(arc_v3_sub(wp, P->eye)); float a = arc_v3_dot(Pu, Pu), b = arc_v3_dot(Pu, Pv), c = arc_v3_dot(Pv, Pv), D = a * c - b * b, dn = -arc_v3_dot(d, n);
    float fade = arc_clampf(dp / sqrtf(uv_ratio) - 0.5f, 0, 1); if (D <= 0 || dn <= 0 || fade <= 0) return 1;
    float W = dp * fade * sqrtf(sqrtf(D)), tw = (float)t0->w, th = (float)t0->h; arc_v3 o = arc_v3_madd(d, n, dn); float x = arc_v3_dot(o, Pu), y = arc_v3_dot(o, Pv), k = W / D / arc_maxf(dn, 0.15f), gu = (c * x - b * y) * k, gv = (a * y - b * x) * k, q4[4];
    int lod = lod_for(t0, uv_ratio); float tx = exp2f(-(float)lod), N = arc_clampf(ceilf(sqrtf(gu * tw * gu * tw + gv * th * gv * th) * tx), 4, 40), t = 0; sample_lod(t0, lod, uv[0], uv[1], q4); float was = 1 - q4[3];
    if (was > 0) {
        t = 1;
        for (int i = 1; i <= (int)N; i++) { float q = (float)i / N; sample_lod(t0, lod, uv[0] + gu * q, uv[1] + gv * q, q4); float g = 1 - q4[3] - q; if (g <= 0) { t = q - (1 / N) * (-g) / arc_maxf(was - g, 1e-6f); break; } was = g; }
    }
    uv[0] += gu * t; uv[1] += gv * t;
    arc_v3 L = arc_v3_make(P->light_dir[0], P->light_dir[1], P->light_dir[2]); float ln = arc_v3_dot(L, n); if (sh <= 0 || ln <= 0 || t <= 0) return 1;
    arc_v3 s = arc_v3_madd(L, n, -ln); x = arc_v3_dot(s, Pu); y = arc_v3_dot(s, Pv); k = W / D / arc_maxf(ln, 0.15f) * t; gu = (c * x - b * y) * k; gv = (a * y - b * x) * k;
    float M = arc_clampf(ceilf(sqrtf(gu * tw * gu * tw + gv * th * gv * th) * tx), 4, 16), over = 0;
    for (int j = 1; j < (int)M; j++) { float q = (float)j / M; sample_lod(t0, lod, uv[0] + gu * q, uv[1] + gv * q, q4); over = arc_maxf(over, q4[3] - (1 - t * (1 - q))); }
    return 1 - sh * fade * arc_clampf(over * 8, 0, 1);
}
/* the environment gradient (pbr reflections), as the sky: t = ray.y */
static void env_col(const arc__pass *P, float t, float out[3]) {
    const float *to = t >= 0 ? P->menv : P->menv + 8; float k = fminf(fabsf(t), 1.0f);
    for (int i = 0; i < 3; i++) out[i] = P->menv[4 + i] + (to[i] - P->menv[4 + i]) * k;
}
/* 0.10.45 environment map lookups (layout: arc_env.c; this is the reference for the GPU shaders) */
static void em_tile(const arc__pass *P, arc_v3 d, int tile, float out[3]) {
    const arc__tex_rec *t = &arc__textures[P->emap]; float s = fabsf(d.x) + fabsf(d.y) + fabsf(d.z), x = d.x / s, z = d.z / s, T = P->em[3];
    if (d.y < 0) { float ox = x; x = (1 - fabsf(z)) * (ox >= 0 ? 1.0f : -1.0f); z = (1 - fabsf(ox)) * (z >= 0 ? 1.0f : -1.0f); }
    float fx = (x * 0.5f + 0.5f) * T + 0.5f, fy = (float)tile * (T + 2) + (z * 0.5f + 0.5f) * T + 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy;
    float c[4] = { 0, 0, 0, 0 };
    for (int k = 0; k < 4; k++) {
        const uint8_t *q = t->rgba + ((size_t)arc_clampi(iy + (k >> 1), 0, t->h - 1) * (size_t)t->w + (size_t)arc_clampi(ix + (k & 1), 0, t->w - 1)) * 4; float w = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay) / 255.0f;
        for (int i = 0; i < 4; i++) c[i] += (float)q[i] * w;
    }
    for (int i = 0; i < 3; i++) out[i] = c[i] * c[3] * 16.0f;
}
static arc_v3 em_turned(const arc__pass *P, arc_v3 d) { float c = P->em[4], s = P->em[5]; return arc_v3_make(c * d.x - s * d.z, d.y, s * d.x + c * d.z); }
static void em_reflect(const arc__pass *P, arc_v3 wp, arc_v3 r, float rough, float out[3]) {
    const float *m = P->em;
    if (m[6] > 0.5f && wp.x > m[8] && wp.y > m[9] && wp.z > m[10] && wp.x < m[12] && wp.y < m[13] && wp.z < m[14]) {
        float rx = fabsf(r.x) < 1e-6f ? 1e-6f : r.x, ry = fabsf(r.y) < 1e-6f ? 1e-6f : r.y, rz = fabsf(r.z) < 1e-6f ? 1e-6f : r.z;
        float t = arc_minf(((rx > 0 ? m[12] : m[8]) - wp.x) / rx, arc_minf(((ry > 0 ? m[13] : m[9]) - wp.y) / ry, ((rz > 0 ? m[14] : m[10]) - wp.z) / rz));
        r = arc_v3_sub(arc_v3_madd(wp, r, t), arc_v3_make(m[16], m[17], m[18]));
    }
    r = em_turned(P, r);
    float l = 5.0f * powf(rough, 2.0f / 3.0f), lo = floorf(arc_minf(l, 4.0f)), f = l - lo, b[3];
    em_tile(P, r, (int)lo, out); em_tile(P, r, (int)lo + 1, b); for (int i = 0; i < 3; i++) out[i] += (b[i] - out[i]) * f;
}
static void em_fit(float rough, float nv, float *A, float *B) {   /* the GGX integral's usual fit (Karis, mobile) */
    float x = 1 - rough, y = 0.0425f - 0.0275f * rough, z = 1.04f - 0.572f * rough, w = 0.022f * rough - 0.04f;
    float a = arc_minf(x * x, powf(2.0f, -9.28f * nv)) * x + y; *A = -1.04f * a + z; *B = 1.04f * a + w;
}
static inline float pow5(float x) { float x2 = x * x; return x2 * x2 * x; }

/* shadow lookup, exactly as a GL sampler2DShadow with linear filtering: compare 4 texels, blend the results;
   3x3 of those (soft edges) */
static float shadow_cmp(float u, float v, float ref) {
    int n = S.sres; float fx = u * (float)n - 0.5f, fy = v * (float)n - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy, r = 0;
    for (int k = 0; k < 4; k++) {
        int x = arc_clampi(ix + (k & 1), 0, n - 1), y = arc_clampi(iy + (k >> 1), 0, n - 1);
        float lit = ref <= S.smap[(size_t)y * n + x] ? 1.0f : 0.0f;
        r += lit * ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay);
    }
    return r;
}
/* 0.6 cascades / softness (all renderers): try each cascade in turn; inside its square less a margin (the filter's
   reach): pcf there (3x3 bilinear compares 1 texel apart, or with softness a 5x5 tent of them 1 + 2 softness texels
   apart; softness also scales the depth bias by 1 + 4 s and the normal offset by 1 + 2 s), blended toward the next
   cascade over the last 0.1 of the square */
static float pcf_casc(const arc__pass *P, int i, float u, float v, float d) {
    float sc = P->shadow_n > 1 ? 0.5f : 1.0f, t = P->shadow[3], ref = d - P->shadow_cp[i * 4] * (1.0f + 4.0f * P->shadow_soft);
    float au = P->shadow_cp[i * 4 + 2] + u * sc, av = P->shadow_cp[i * 4 + 3] + v * sc, acc = 0;
    if (P->shadow_soft <= 0) { for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) acc += shadow_cmp(au + (float)k * t, av + (float)j * t, ref); return acc / 9.0f; }
    float sp = (1.0f + 2.0f * P->shadow_soft) * t;
    for (int j = -2; j <= 2; j++) for (int k = -2; k <= 2; k++) acc += (float)((3 - abs(k)) * (3 - abs(j))) * shadow_cmp(au + (float)k * sp, av + (float)j * sp, ref);
    return acc / 81.0f;
}
static bool casc_uv(const arc__pass *P, int i, arc_v3 wp, arc_v3 n, float *u, float *v, float *d, float *edge) {
    arc_v3 q = arc_v3_madd(wp, n, P->shadow_cp[i * 4 + 1] * (1.0f + 2.0f * P->shadow_soft)); const float *m = P->shadow_cvp + i * 16;
    float x = m[0] * q.x + m[4] * q.y + m[8] * q.z + m[12], y = m[1] * q.x + m[5] * q.y + m[9] * q.z + m[13], z = m[2] * q.x + m[6] * q.y + m[10] * q.z + m[14];
    float sc = P->shadow_n > 1 ? 0.5f : 1.0f, mg = ((P->shadow_soft > 0 ? 2.0f * (1.0f + 2.0f * P->shadow_soft) : 1.0f) + 1.5f) * P->shadow[3] / sc;
    *u = x * 0.5f + 0.5f; *v = y * 0.5f + 0.5f; *d = z * 0.5f + 0.5f;
    *edge = arc_minf(arc_minf(*u - mg, 1 - mg - *u), arc_minf(*v - mg, 1 - mg - *v));
    return *edge > 0 && *d < 1;
}
static float shadow_vis(const arc__pass *P, arc_v3 wp, arc_v3 n) {
    if (P->shadow[0] <= 0 || !S.smap) return 1.0f;
    if (P->shadow_n > 1 || P->shadow_soft > 0) {
        for (int i = 0; i < P->shadow_n; i++) {
            float u, v, d, e;
            if (!casc_uv(P, i, wp, n, &u, &v, &d, &e)) continue;
            float vis = pcf_casc(P, i, u, v, d);
            if (i + 1 < P->shadow_n && e < 0.1f) {
                float u2, v2, d2, e2, vis2 = 1.0f;
                if (casc_uv(P, i + 1, wp, n, &u2, &v2, &d2, &e2)) vis2 = pcf_casc(P, i + 1, u2, v2, d2);
                vis = vis2 + (vis - vis2) * (e / 0.1f);
            }
            return 1.0f - P->shadow[0] * (1.0f - vis);
        }
        return 1.0f;
    }
    arc_v3 q = arc_v3_madd(wp, n, P->shadow[2]);
    const float *m = P->shadow_vp;
    float x = m[0] * q.x + m[4] * q.y + m[8] * q.z + m[12], y = m[1] * q.x + m[5] * q.y + m[9] * q.z + m[13], z = m[2] * q.x + m[6] * q.y + m[10] * q.z + m[14];
    float u = x * 0.5f + 0.5f, v = y * 0.5f + 0.5f, d = z * 0.5f + 0.5f;
    if (u <= 0 || u >= 1 || v <= 0 || v >= 1 || d >= 1) return 1.0f;
    float t = P->shadow[3], acc = 0, ref = d - P->shadow[1];
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) acc += shadow_cmp(u + (float)i * t, v + (float)j * t, ref);
    return 1.0f - P->shadow[0] * (1.0f - acc / 9.0f);
}
/* dissolve noise: see arc_internal.h */
static float dn_corner(int x, int y, int z) {
    uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)z * 83492791u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (float)(h & 0xFFFFFFu) / 16777215.0f;
}
static float dn_value(float px, float py, float pz) {
    float fx = floorf(px), fy = floorf(py), fz = floorf(pz); int ix = (int)fx, iy = (int)fy, iz = (int)fz;
    float u = px - fx, v = py - fy, w = pz - fz; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
    float a = dn_corner(ix, iy, iz) + (dn_corner(ix + 1, iy, iz) - dn_corner(ix, iy, iz)) * u;
    float b = dn_corner(ix, iy + 1, iz) + (dn_corner(ix + 1, iy + 1, iz) - dn_corner(ix, iy + 1, iz)) * u;
    float c = dn_corner(ix, iy, iz + 1) + (dn_corner(ix + 1, iy, iz + 1) - dn_corner(ix, iy, iz + 1)) * u;
    float d = dn_corner(ix, iy + 1, iz + 1) + (dn_corner(ix + 1, iy + 1, iz + 1) - dn_corner(ix, iy + 1, iz + 1)) * u;
    float ab = a + (b - a) * v, cd = c + (d - c) * v;
    return ab + (cd - ab) * w;
}
static float dn_value(float x, float y, float z);
/* 0.10.1 a paint pattern at a bind-pose point (as the GPU shaders): 1 = the pattern's colour */
static float pattern_at(const arc__pattern *P, float px, float py, float pz, int axis) {
    int k = (int)(P->p[0][0] + 0.5f); float is = P->p[0][1], w = P->p[0][2], o = P->p[0][3], ca = P->p[1][0], sa = P->p[1][1];
    if (k == ARC_PAINT_STRIPES) {
        float t = (px * ca + py * sa) * is + o, m = (t - floorf(t)) < w ? 1.0f : 0.0f;
        if (P->p[1][2] > 0.5f) { float t2 = (py * ca - px * sa) * is + o; if ((t2 - floorf(t2)) < w) m = 1.0f; }
        return m;
    }
    if (k == ARC_PAINT_CHECKER || k == ARC_PAINT_DOTS) {
        float u = axis == 0 ? pz : px, v = axis == 1 ? pz : py;
        float ru = (u * ca - v * sa) * is + o, rv = (u * sa + v * ca) * is + o;
        if (k == ARC_PAINT_CHECKER) { float c = floorf(ru) + floorf(rv); return c - 2.0f * floorf(c * 0.5f); }
        float fu = ru - floorf(ru) - 0.5f, fv = rv - floorf(rv) - 0.5f, r = sqrtf(w / 3.14159265f);
        return fu * fu + fv * fv < r * r ? 1.0f : 0.0f;
    }
    if (k == ARC_PAINT_SPLIT) return px * ca + py * sa > o ? 1.0f : 0.0f;
    if (k == ARC_PAINT_NOISE) return dn_value(px * is + P->p[3][0] + o, py * is + P->p[3][1], pz * is + P->p[3][2]) < w ? 1.0f : 0.0f;
    return 0;
}
static float dissolve_noise(float x, float y, float z) { return dn_value(x * 5, y * 5, z * 5) * 0.65f + dn_value(x * 11 + 17, y * 11 + 17, z * 11 + 17) * 0.35f; }
/* 0.8.4 hex tiling (see arc_internal.h, ARC__MAT2_*): the same cells, turns and weights as the GPU shaders */
static uint32_t hx_hash(int x, int y) {
    uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h;
}
static float hx_gain(float x, float k) { x = arc_clampf(x, 0.0f, 1.0f); float s = 0.5f * powf(arc_maxf(2.0f * (x < 0.5f ? x : 1.0f - x), 0.0f), k); return x < 0.5f ? s : 1.0f - s; }   /* 0.10.12 clamped (GPUs gave NaN) */
static void hex_sample(const arc__tex_rec *t, int lod, float u, float v, float rotate, float contrast, float out[4]) {
    const float S3 = 3.4641016f;   /* 2 sqrt 3 */
    float sx = u * S3, sy = v * S3, px = sx - sy * 0.57735027f, py = sy * 1.15470054f;
    float bx = floorf(px), by = floorf(py), fx = px - bx, fy = py - by, z = 1.0f - fx - fy;
    float s = z < 0 ? 1.0f : 0.0f, s2 = 2.0f * s - 1.0f;
    float w[3] = { -z * s2, s - fy * s2, s - fx * s2 };
    int ib = (int)bx, jb = (int)by, is = (int)s;
    int cx[3] = { ib + is, ib + is, ib + 1 - is }, cy[3] = { jb + is, jb + 1 - is, jb + is };
    float col[3][4], W[3], sum = 0;
    for (int i = 0; i < 3; i++) {
        uint32_t h = hx_hash(cx[i], cy[i]), h2 = hx_hash(cx[i] + 31, cy[i] + 17);
        float ccx = ((float)cx[i] + (float)cy[i] * 0.5f) / S3, ccy = (float)cy[i] * 0.8660254f / S3;
        float a = ((float)(h2 & 0xFFFFu) / 65536.0f * 2.0f - 1.0f) * ARC_PI * rotate, ca = cosf(a), sa = sinf(a);
        float du = u - ccx, dv = v - ccy;
        float uu = ca * du - sa * dv + ccx + (float)(h & 0xFFFFu) / 65536.0f, vv = sa * du + ca * dv + ccy + (float)(h >> 16) / 65536.0f;
        sample_lod(t, lod, uu, vv, col[i]);
        float lum = col[i][0] * 0.3f + col[i][1] * 0.59f + col[i][2] * 0.11f, wi = arc_maxf(w[i], 0), w7 = wi * wi * wi; w7 = w7 * w7 * wi;
        W[i] = (1.0f + (lum - 1.0f) * 0.6f) * w7; sum += W[i];
    }
    if (sum > 0) for (int i = 0; i < 3; i++) W[i] /= sum; else W[0] = W[1] = W[2] = 1.0f / 3.0f;
    if (contrast != 0.5f) {
        float k = logf(1.0f - contrast) / logf(0.5f); sum = 0;
        for (int i = 0; i < 3; i++) { W[i] = hx_gain(W[i], k); sum += W[i]; }
        for (int i = 0; i < 3; i++) W[i] /= sum;
    }
    for (int ch = 0; ch < 4; ch++) out[ch] = W[0] * col[0][ch] + W[1] * col[1][ch] + W[2] * col[2][ch];
}
/* GGX highlight (times N.L) for one light: the same as the GPU shaders' ggx() */
static float ggx(arc_v3 n, arc_v3 V, arc_v3 L, float NdotL, float NdotV, float rough, float *fw_out) {
    arc_v3 H = arc_v3_norm(arc_v3_add(L, V));
    float NdotH = arc_maxf(arc_v3_dot(n, H), 0), VdotH = arc_maxf(arc_v3_dot(V, H), 0);
    float a = rough * rough, a2 = a * a, dd = NdotH * NdotH * (a2 - 1.0f) + 1.0f, D = a2 / (ARC_PI * dd * dd);
    float k = (rough + 1.0f) * (rough + 1.0f) * 0.125f, G = NdotV / (NdotV * (1 - k) + k) * NdotL / (NdotL * (1 - k) + k);
    *fw_out = pow5(1.0f - VdotH);
    return D * G / (4.0f * NdotV * NdotL + 1e-4f) * ARC_PI * NdotL;
}
/* point and spot lights: diffuse (onto kd) plus, for pbr, the GGX highlight */
static const arc__frame_data *g_sf;   /* the frame being drawn (its lights) */
/* 0.9.5 a shadowed light's view of a point (see arc__pass.lsh_n): its face, the point pushed out along the normal by
   1.5 texels and pulled toward the light by 1, then 3x3 bilinear compares 1 texel apart, kept inside the face */
static float lsh_cmp(float u, float v, float ref) {
    int w = S.lres * 6, h = S.lres * 4; float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy, r = 0;
    for (int k = 0; k < 4; k++) {
        int x = arc_clampi(ix + (k & 1), 0, w - 1), y = arc_clampi(iy + (k >> 1), 0, h - 1);
        r += (ref <= S.lmap[(size_t)y * w + x] ? 1.0f : 0.0f) * ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay);
    }
    return r;
}
static arc_v3 g_sn;   /* 0.10.71 the surface's own normal at the pixel: shadow lookups step off along it (a normal map's bent one steps off too little: stripes) */
static float lsh_vis(const float *L8, arc_v3 wp, arc_v3 n) {
    arc_v3 d = arc_v3_make(wp.x - L8[0], wp.y - L8[1], wp.z - L8[2]), F, up; int face = 0;
    bool spot = L8[7] > -0.25f;
    if (spot) { F = arc_v3_make(L8[8], L8[9], L8[10]); up = fabsf(F.y) < 0.99f ? arc_v3_make(0, 1, 0) : arc_v3_make(1, 0, 0); }
    else {
        float ax = fabsf(d.x), ay = fabsf(d.y), az = fabsf(d.z);
        if (ax >= ay && ax >= az) { face = d.x >= 0 ? 0 : 1; F = arc_v3_make(d.x >= 0 ? 1.0f : -1.0f, 0, 0); up = arc_v3_make(0, 1, 0); }
        else if (ay >= az) { face = d.y >= 0 ? 2 : 3; F = arc_v3_make(0, d.y >= 0 ? 1.0f : -1.0f, 0); up = arc_v3_make(0, 0, 1); }
        else { face = d.z >= 0 ? 4 : 5; F = arc_v3_make(0, 0, d.z >= 0 ? 1.0f : -1.0f); up = arc_v3_make(0, 1, 0); }
    }
    arc_v3 Rt = arc_v3_norm(arc_v3_cross(F, up)), U = arc_v3_cross(Rt, F);
    float zn = L8[13], t = L8[14], tx = L8[15], z0 = arc_v3_dot(d, F);
    if (z0 <= zn) return 1.0f;
    float ws = 2.0f * t * z0 * tx;
    arc_v3 q = arc_v3_madd(d, n, 1.5f * ws);
    float z = arc_v3_dot(q, F); if (z <= zn) return 1.0f;
    float u = arc_v3_dot(q, Rt) / (z * t) * 0.5f + 0.5f, v = arc_v3_dot(q, U) / (z * t) * 0.5f + 0.5f;
    if (spot && (u < 0 || u > 1 || v < 0 || v > 1)) return 1.0f;
    float zf = 1.0f / sqrtf(fabsf(L8[3])), zr = arc_maxf(z - ws, zn), ref = zf / (zf - zn) * (1.0f - zn / zr);
    u = arc_clampf(u, 1.5f * tx, 1 - 1.5f * tx); v = arc_clampf(v, 1.5f * tx, 1 - 1.5f * tx);
    float au = ((float)face + u) / 6.0f, av = (L8[12] + v) / 4.0f, du = tx / 6.0f, dv = tx / 4.0f, acc = 0;
    for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) acc += lsh_cmp(au + (float)k * du, av + (float)j * dv, ref);
    return acc / 9.0f;
}
static void local_lights(const arc__pass *P, arc_v3 wp, arc_v3 n, const float kd[3], bool pbr, arc_v3 V, float NdotV, float rough, const float F0[3], float out[3]) {
    if (P->lt_tiles < 0 || !g_sf || !g_sf->lights) return;
    /* the point's tile (see arc__pass): the lights that can reach it, in rising order */
    const float *m = P->view_proj.m;
    float cx = m[0] * wp.x + m[4] * wp.y + m[8] * wp.z + m[12], cy = m[1] * wp.x + m[5] * wp.y + m[9] * wp.z + m[13], cw = m[3] * wp.x + m[7] * wp.y + m[11] * wp.z + m[15];
    int tx = 0, ty = 0;
    if (cw > 0) {
        tx = arc_clampi((int)floorf((cx / cw * 0.5f + 0.5f) * ARC__LT_TX), 0, ARC__LT_TX - 1);
        ty = arc_clampi((int)floorf((cy / cw * 0.5f + 0.5f) * ARC__LT_TY), 0, ARC__LT_TY - 1);
    }
    uint32_t e = g_sf->light_tiles[P->lt_tiles + ty * ARC__LT_TX + tx];
    const uint8_t *idx = g_sf->light_index + P->lt_idx + (e >> 8);
    for (int k = 0; k < (int)(e & 255u); k++) {
        const float *L8 = g_sf->lights + (size_t)idx[k] * ARC__LT_FLOATS;
        arc_v3 Lv = arc_v3_make(L8[0] - wp.x, L8[1] - wp.y, L8[2] - wp.z);
        float d2 = arc_v3_dot(Lv, Lv), q = arc__lt_fade(d2, L8[3]);
        if (q <= 0) continue;
        arc_v3 L = arc_v3_scale(Lv, 1.0f / sqrtf(arc_maxf(d2, 1e-12f)));
        float NdotL = arc_maxf(arc_v3_dot(n, L), 0);
        if (NdotL <= 0) continue;
        float sd = -(L.x * L8[8] + L.y * L8[9] + L.z * L8[10]);
        float t = arc_clampf((sd - L8[11]) / (L8[7] - L8[11]), 0, 1), cone = t * t * (3 - 2 * t);
        float w = q * cone, fw = 0;
        if (L8[12] >= 0 && (int)L8[12] < P->lsh_n && P->mb_count && S.lmap) { w *= lsh_vis(L8, wp, g_sn); if (w <= 0) continue; }
        float sp = pbr ? ggx(n, V, L, NdotL, NdotV, rough, &fw) : 0;
        for (int ch = 0; ch < 3; ch++) {
            float lc = L8[4 + ch] * w;
            out[ch] += kd[ch] * lc * NdotL;
            if (pbr) out[ch] += sp * (F0[ch] + (1.0f - F0[ch]) * fw) * lc;
        }
    }
}
/* 0.9.6 splat (see ARC__MAT3_*): w = the splat map's sample; each layer at world (x, z) x its scale, at the triangle's
   level for that scale (g_llod) */
static int g_llod[ARC__MAX_LAYERS], g_llod2[2][ARC__MAX_LAYERS];   /* 0.10.79: and from the side, (z, y) and (x, y) */
static void splat(const shade_ctx *C, const float *at, const float w[4], float out[4]) {
    const float *m3 = C->m3; int n = C->nsl; float c[ARC__MAX_LAYERS][4], b[ARC__MAX_LAYERS], sum = 0, sh = m3[ARC__MAT3_SHARP];
    for (int i = 0; i < n; i++) sum += w[i];
    g_wrap = true;
    for (int i = 0; i < n; i++) {
        float wi = sum < 1e-4f ? (i == 0 ? 1.0f : 0.0f) : w[i];
        b[i] = wi;
        if (wi > 0) sample_lod(C->sl[i], g_llod[i], at[A_WX] * m3[ARC__MAT3_S0 + i], at[A_WZ] * m3[ARC__MAT3_S0 + i], c[i]);
        else c[i][0] = c[i][1] = c[i][2] = c[i][3] = 0;
    }
    if (m3[ARC__MAT3_CLIFFS] > 0) {
        arc_v3 a = arc_v3_norm(arc_v3_make(at[A_NX], at[A_NY], at[A_NZ])); float top = arc_clampf((fabsf(a.y) - 0.62f) / 0.18f, 0, 1), qx = a.x * a.x * a.x * a.x, qz = a.z * a.z * a.z * a.z; top = top * top * (3 - 2 * top); qx = qx / arc_maxf(qx + qz, 1e-6f);
        if (top < 1) for (int i = 0; i < n; i++) if (b[i] > 0) {
            float s = m3[ARC__MAT3_S0 + i], e0[4], e1[4]; sample_lod(C->sl[i], g_llod2[0][i], at[A_WZ] * s, at[A_WY] * s, e0); sample_lod(C->sl[i], g_llod2[1][i], at[A_WX] * s, at[A_WY] * s, e1);
            for (int ch = 0; ch < 4; ch++) { float e = e0[ch] * qx + e1[ch] * (1 - qx); c[i][ch] = e + (c[i][ch] - e) * top; }
        }
    }
    g_wrap = false;
    if (sh > 0) {   /* height blend: layer alpha is the height */
        float v[ARC__MAX_LAYERS], mx = -1e30f, d = 1.0f - 0.95f * sh;
        for (int i = 0; i < n; i++) { v[i] = b[i] > 0 ? b[i] + c[i][3] * sh : -1e30f; if (v[i] > mx) mx = v[i]; }
        for (int i = 0; i < n; i++) b[i] = b[i] > 0 ? arc_maxf(v[i] - (mx - d), 0) : 0;
    }
    float t = 0, r[3] = { 0, 0, 0 };
    for (int i = 0; i < n; i++) { t += b[i]; for (int ch = 0; ch < 3; ch++) r[ch] += b[i] * c[i][ch]; }
    t = t > 0 ? 1.0f / t : 0;
    for (int ch = 0; ch < 3; ch++) out[ch] = r[ch] * t;
    out[3] = 1;
}
/* 0.9.9 world mask (see arc__pass.wm): how visible the point is, 1 = fully */
static float wmask_m(const arc__pass *P, float wx, float wz) {
    const arc__tex_rec *t = &arc__textures[P->wmask]; const uint8_t *px = t->rgba;
    if (!px || t->w <= 0 || t->h <= 0) return 1;
    float gx = (wx - P->wm[0]) * P->wm[2] - 0.5f, gz = (wz - P->wm[1]) * P->wm[2] - 0.5f, bx = floorf(gx), bz = floorf(gz), fx = gx - bx, fz = gz - bz, s = P->wm[3];
    if (s < 0.01f) { fx = fx >= 0.5f ? 1.0f : 0.0f; fz = fz >= 0.5f ? 1.0f : 0.0f; }
    else { float e0 = 0.5f - 0.5f * s, e1 = 0.5f + 0.5f * s;
           float tx = arc_clampf((fx - e0) / (e1 - e0), 0, 1), tz = arc_clampf((fz - e0) / (e1 - e0), 0, 1); fx = tx * tx * (3 - 2 * tx); fz = tz * tz * (3 - 2 * tz); }
    int x0 = arc_clampi((int)bx, 0, t->w - 1), x1 = arc_clampi((int)bx + 1, 0, t->w - 1), z0 = arc_clampi((int)bz, 0, t->h - 1), z1 = arc_clampi((int)bz + 1, 0, t->h - 1);
    float m00 = px[((size_t)z0 * t->w + x0) * 4] / 255.0f, m10 = px[((size_t)z0 * t->w + x1) * 4] / 255.0f;
    float m01 = px[((size_t)z1 * t->w + x0) * 4] / 255.0f, m11 = px[((size_t)z1 * t->w + x1) * 4] / 255.0f;
    float a = m00 + (m10 - m00) * fx, b = m01 + (m11 - m01) * fx; return a + (b - a) * fz;
}
/* 0.10.54 how much of a see-through point shows through the haze in front of it (ARC__HAZE_VEIL) */
static float hz_fy(float y, const float *z) { float d = y - z[1]; return d <= 0 ? d : (1 - expf(-d * z[2])) / z[2]; }
static float hz_veil(arc_v3 eye, arc_v3 p, const float *z) {
    float t = arc_v3_dist(p, eye), m = arc_minf(t, z[3]); if (z[0] <= 0 || t <= 0) return 1;
    float y1 = eye.y + (p.y - eye.y) * (m / t), dy = y1 - eye.y, s = z[2] <= 0 ? 1.0f : fabsf(dy) < 1e-3f ? expf(-arc_maxf(eye.y - z[1], 0) * z[2]) : (hz_fy(y1, z) - hz_fy(eye.y, z)) / dy;
    return expf(-z[0] * m * s);
}
static void soft_sh_tex(const arc__tex_rec *t, float uvr, float u, float v, float out[4]) { sample_lod(t, lod_for(t, uvr), u, v, out); }   /* 0.10.52 */
static const float g_bayer4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
/* 0.10.77 rain and snow on a surface: ARC__WX_SRC in C, the reference (dy_h's hash is wx_h) */
static uint32_t dy_u(int x, int y); static float dy_vn(float x, float y); static float dy_h(int x, int y); static float dy_ss(float a, float b, float x);
static void wx_rip(float x, float y, float t, float r[2]) {
    float cx = floorf(x), cy = floorf(y), h = dy_h((int)cx, (int)cy), ph = t * 1.4f + h * 7, k = floorf(ph); ph -= k; float g = dy_h((int)cx + (int)k * 37, (int)cy + 91);
    float dx = x - cx - (0.3f + 0.4f * g), dy = y - cy - (0.3f + 0.4f * h), l = arc_maxf(sqrtf(dx * dx + dy * dy), 1e-4f), w = (l - ph * 0.42f) * 16, a = sinf(w * 1.5f) * expf(-w * w) * (1 - ph) / l; r[0] += dx * a; r[1] += dy * a;
}
static float wx_surf(const float *wx, arc_v3 wp, arc_v3 g, float skinned, float base[3], arc_v3 *n, float *met, float *rgh, float *ao) {
    float o = 1;   /* 0 in a dry box, from 0.4 m inside its faces */
    for (int i = 0; i < (int)wx[3]; i++) { const float *lo = wx + 8 + i * 8, *hi = lo + 4; float e = arc_minf(arc_minf(arc_minf(wp.x - lo[0], hi[0] - wp.x), arc_minf(wp.z - lo[2], hi[2] - wp.z)), arc_minf(wp.y - lo[1], hi[1] - wp.y)); o = arc_minf(o, 1 - arc_clampf(e * 2.5f, 0, 1)); }
    o *= arc_clampf((wp.y - wx[6]) * 8 + 1, 0, 1); if (o <= 0) return 0;
    float a = dy_vn(wp.x * 0.45f, wp.z * 0.45f), b = dy_vn(wp.x * 2.3f + 7, wp.z * 2.3f + 7), mx = a * 0.65f + b * 0.35f, gy = skinned > 0 && skinned < 0.5f ? g.y * 0.45f + (b - 0.5f) * 0.35f : g.y, up = dy_ss(0, 0.7f, gy), th = 1.26f - wx[1] * o;
    bool plant = skinned > 0 && skinned < 0.5f;   /* (their normals all point up and out: less snow, no puddles, less shine) */
    float s = wx[1] > 0 && skinned < 0.5f ? dy_ss(th, th + 0.2f, gy + (mx - 0.5f) * 0.5f) * (plant ? 0.85f : 1) : 0, k = wx[0] * o * (0.3f + 0.7f * up) * (1 - s), pt = 0.88f - 0.42f * wx[5];
    float pud = wx[5] > 0 && skinned <= 0 ? dy_ss(0.94f, 0.99f, g.y) * dy_ss(pt, pt + 0.07f, mx) * (1 - s) * o : 0, f = (1 - 0.34f * k) * (1 - 0.35f * pud);
    for (int i = 0; i < 3; i++) base[i] *= f;
    *rgh += (arc_minf(*rgh, 0.3f) - *rgh) * k * 0.85f; *rgh += (0.07f - *rgh) * pud;
    if (pud > 0) {
        arc_v3 m = g; if (wx[4] > 0) { float r[2] = { 0, 0 }; wx_rip(wp.x * 2.7f, wp.z * 2.7f, wx[2], r); wx_rip(wp.x * 3.9f + 5.5f, wp.z * 3.9f + 5.5f, wx[2] * 1.13f + 0.4f, r); m.x += r[0] * 0.16f * wx[4]; m.z += r[1] * 0.16f * wx[4]; }
        *n = arc_v3_norm(arc_v3_lerp(*n, m, pud * 0.95f));
    }
    if (s > 0) {
        static const float W[3] = { 0.92f, 0.94f, 0.97f }; for (int i = 0; i < 3; i++) base[i] += (W[i] * (0.92f + 0.08f * b) - base[i]) * s;
        *met *= 1 - s; *rgh += (0.8f - *rgh) * s; *ao += (1 - *ao) * s; *n = arc_v3_norm(arc_v3_lerp(*n, g, s * 0.8f));
    }
    return arc_maxf(k * (plant ? 0.25f : 0.55f), pud);
}
static void shade(const shade_ctx *C, const float *at, int lod, float uv_ratio, int dlod, int mlod, int blod, float out[4], bool *discard) {
    const arc__pass *P = C->P; const arc__instance *in = C->in; const float *mat = C->mat;
    const float *fx = in->fx; float glow = 0;
    if (P->mirror && P->clip[0] * at[A_WX] + P->clip[1] * at[A_WY] + P->clip[2] * at[A_WZ] + P->clip[3] < 0) { *discard = true; return; }   /* 0.8.7 */
    int fade = arc__ext_fade(in->extra);   /* 0.10.80 */
    if (fade) { int ax = C->px & 1, ay = C->py & 1, bx = C->px >> 1 & 1, by = C->py >> 1 & 1, ft = (ax ^ ay) * 8 + ay * 4 + (bx ^ by) * 2 + by; int fl = (fade - 1) / 17; if (ft < fl || ft >= fade - 17 * fl) { *discard = true; return; } }
    float wmv = (P->wm[7] > 0.5f && !arc__ext_nomask(in->extra)) ? wmask_m(P, at[A_WX], at[A_WZ]) : 1.0f;   /* 0.9.9 */
    if (C->cut) {   /* 0.9.9 cutaway (see arc__pass.cut) */
        const float *k = P->cut; float abx = k[4] - k[0], abz = k[6] - k[2], ab2 = abx * abx + abz * abz;
        float t = ab2 > 1e-8f ? arc_clampf(((at[A_WX] - k[0]) * abx + (at[A_WZ] - k[2]) * abz) / ab2, 0, 1) : 0;
        float dx = at[A_WX] - (k[0] + abx * t), dz = at[A_WZ] - (k[2] + abz * t), d = sqrtf(dx * dx + dz * dz);
        if (d < k[3] && at[A_WY] > k[7]) {
            if (k[8] < 1.5f) { *discard = true; return; }
            float f = arc_clampf((at[A_WY] - k[7]) / k[9], 0, 1) * arc_clampf((k[3] - d) / (0.25f * k[3]), 0, 1);
            if ((g_bayer4[(C->py & 3) * 4 + (C->px & 3)] + 0.5f) / 16.0f < f) { *discard = true; return; }
        }
        if (C->back) {   /* the cap: what shows through the cut, a flat grey, then the mask and the fog */
            float dist = arc_v3_dist(arc_v3_make(at[A_WX], at[A_WY], at[A_WZ]), P->eye), fog = 0;
            if (P->fog[2] > 0) { if (P->fog[3] > 0) { float kk = P->fog[3] * dist; fog = 1.0f - expf(-kk * kk); } else fog = arc_clampf((dist - P->fog[0]) * P->fog[1], 0, 1); }
            for (int ch = 0; ch < 3; ch++) { float g = k[12 + ch]; g = P->wm[4 + ch] + (g - P->wm[4 + ch]) * wmv; out[ch] = g + (P->fog_col[ch] - g) * fog; }
            out[3] = 1; *discard = false; return;
        }
    }
    if (fx[0] > 0) {
        float nz = dissolve_noise(at[A_OX], at[A_OY], at[A_OZ]);
        if (nz < fx[0]) { *discard = true; return; }
        if (fx[1] > 0 && nz < fx[0] + fx[1]) glow = fx[7] * (1.0f - (nz - fx[0]) / fx[1]);
    }
    float pxl = 1, moved[A_COUNT];
    if (mat && mat[ARC__MAT_HDEPTH] > 0 && fx[3] <= 0) {   /* 0.10.71 parallax mapping: everything on the mesh's UVs is looked up where the eye's ray meets the relief */
        memcpy(moved, at, sizeof(float) * A_BASE); if (C->pat) memcpy(moved, at, sizeof moved);
        pxl = px_run(C, arc_v3_make(at[A_WX], at[A_WY], at[A_WZ]), arc_v3_norm(arc_v3_make(at[A_NX], at[A_NY], at[A_NZ])), uv_ratio, moved + A_U); at = moved;
    }
    const float *m2 = C->m2; float tx[4];
    if (m2 && m2[ARC__MAT2_BMODE] > 0.5f && C->tex) {   /* hex and / or world-mapped colour (0.8.8: always repeating) */
        float bu = at[A_U], bv = at[A_V], bs = m2[ARC__MAT2_BSCALE];
        if (C->bplane == 0) { bu = at[A_WX] * bs; bv = at[A_WZ] * bs; }
        else if (C->bplane == 1) { bu = at[A_WZ] * bs; bv = at[A_WY] * bs; }
        else if (C->bplane == 2) { bu = at[A_WX] * bs; bv = at[A_WY] * bs; }
        g_wrap = true;
        if (m2[ARC__MAT2_BMODE] > 1.5f) hex_sample(C->tex, blod, bu, bv, m2[ARC__MAT2_BROT], m2[ARC__MAT2_BCON], tx);
        else sample_lod(C->tex, blod, bu, bv, tx);
        g_wrap = false;
    } else sample_lod(C->tex, lod, at[A_U], at[A_V], tx);
    if (C->nsl) { float w[4] = { tx[0], tx[1], tx[2], tx[3] }; splat(C, at, w, tx); }
    *discard = C->blend == ARC__MB_OPAQUE && tx[3] < 0.5f;
    if (fx[3] > 0) {   /* outline hull: flat colour, fogged */
        *discard = false;
        float dist = arc_v3_dist(arc_v3_make(at[A_WX], at[A_WY], at[A_WZ]), P->eye), fog = 0;
        if (P->fog[2] > 0) { if (P->fog[3] > 0) { float k = P->fog[3] * dist; fog = 1.0f - expf(-k * k); } else fog = arc_clampf((dist - P->fog[0]) * P->fog[1], 0, 1); }
        for (int ch = 0; ch < 3; ch++) out[ch] = in->tint[ch] + (P->fog_col[ch] - in->tint[ch]) * fog;
        out[3] = 1; return;
    }
    float c[3] = { at[A_R] * tx[0], at[A_G] * tx[1], at[A_B] * tx[2] };
    if (C->dt) {   /* 0.8.4 detail map: colour *= mix(1, 2 d, strength) */
        float du = at[A_U], dv = at[A_V], sc = m2[ARC__MAT2_DSCALE], d[4], k = m2[ARC__MAT2_DSTR];
        if (C->dplane == 0) { du = at[A_WX] * sc; dv = at[A_WZ] * sc; }
        else if (C->dplane == 1) { du = at[A_WZ] * sc; dv = at[A_WY] * sc; }
        else if (C->dplane == 2) { du = at[A_WX] * sc; dv = at[A_WY] * sc; }
        bool hex = m2[ARC__MAT2_DMODE] > 1.5f;
        if (hex) hex_sample(C->dt, dlod, du, dv, m2[ARC__MAT2_DROT], m2[ARC__MAT2_DCON], d);
        else sample_lod(C->dt, dlod, du, dv, d);
        k *= d[3];
        if (C->mk) {   /* breakup mask: same mapping at its own scale */
            float ms = m2[ARC__MAT2_MSCALE], f = C->dplane >= 0 ? (ms > 0 ? ms / sc : 1.0f) : (ms > 0 ? ms : 1.0f), mm[4];
            if (hex) hex_sample(C->mk, mlod, du * f, dv * f, m2[ARC__MAT2_DROT], m2[ARC__MAT2_DCON], mm);
            else sample_lod(C->mk, mlod, du * f, dv * f, mm);
            k *= arc_clampf((mm[0] - m2[ARC__MAT2_MTHR]) / m2[ARC__MAT2_MSOFT], 0, 1);
        }
        for (int ch = 0; ch < 3; ch++) c[ch] *= 1.0f + (2.0f * d[ch] - 1.0f) * k;
    }
    float lum = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f;
    float bc[3];   /* the base colour: tint (multiply, recolour), then (0.8.8) the paint mask's two colours */
    for (int ch = 0; ch < 3; ch++) { float b = c[ch] * (1.0f + (in->tint[ch] - 1.0f) * in->params[2]); bc[ch] = b + (in->tint[ch] * (0.35f + lum) - b) * in->params[0]; }
    if (C->pt) {
        float pm[4]; sample_lod(C->pt, lod_for(C->pt, uv_ratio), at[A_U], at[A_V], pm);
        for (int ch = 0; ch < 3; ch++) {
            bc[ch] += (in->tint[ch] * (0.35f + lum) - bc[ch]) * pm[0];
            bc[ch] += (C->pt2[ch] * (0.35f + lum) - bc[ch]) * pm[1];
            if (C->pt3on) bc[ch] += (C->pt3[ch] * (0.35f + lum) - bc[ch]) * pm[2];   /* 0.8.9 blue: tint3 */
        }
    }
    if (C->pat && at[A_PM] > 0.5f) {   /* 0.10.1 paint pattern */
        float m = pattern_at(C->pat, at[A_BX], at[A_BY], at[A_BZ], C->paxis);
        if (m > 0 && C->pat->p[1][3] > 0.5f) { float pm[4] = { 0, 0, 0, 0 }; if (C->pt) sample_lod(C->pt, lod_for(C->pt, uv_ratio), at[A_U], at[A_V], pm); m *= pm[0]; }   /* armour: where the mask is red */
        if (m > 0) for (int ch = 0; ch < 3; ch++) bc[ch] += (C->pat->p[2][ch] * (0.35f + lum) - bc[ch]) * m;
    }
    {   /* 0.9.9 darken and char (as the GPU shaders) */
        float dk = arc__ext_darken(in->extra), ch8 = arc__ext_char(in->extra);
        if (dk > 0) for (int ch = 0; ch < 3; ch++) bc[ch] *= 1.0f - 0.85f * dk;
        if (ch8 > 0) {
            float n1 = dissolve_noise(at[A_OX] * 1.7f, at[A_OY] * 1.7f, at[A_OZ] * 1.7f), soot = arc_clampf((n1 - 0.35f) / 0.35f, 0, 1); soot = soot * soot * (3 - 2 * soot);
            float n2 = dissolve_noise(at[A_OX] * 7.0f + 31.0f, at[A_OY] * 7.0f + 31.0f, at[A_OZ] * 7.0f + 31.0f), sc = 1.0f - arc_clampf(fabsf(n2 - 0.5f) / 0.035f, 0, 1);
            sc = sc * sc * (3 - 2 * sc);
            for (int ch = 0; ch < 3; ch++) bc[ch] = bc[ch] * (1.0f - 0.8f * ch8) * (1.0f - 0.6f * ch8 * soot) + 0.55f * sc * ch8 * (1.0f - soot);
        }
    }
    arc_v3 n = arc_v3_norm(arc_v3_make(at[A_NX], at[A_NY], at[A_NZ])), deep_by = arc_v3_make(0, 0, 0); g_sn = n;
    if (mat && C->mt[0] && C->tb) {          /* normal map: bend the normal in the triangle's (T, B, N) frame */
        float nm[4]; sample_lod(C->mt[0], lod_for(C->mt[0], uv_ratio), at[A_U], at[A_V], nm);
        float tx3 = (nm[0] * 2 - 1) * mat[ARC__MAT_NSCALE], ty3 = (nm[1] * 2 - 1) * mat[ARC__MAT_NSCALE], tz3 = nm[2] * 2 - 1;
        arc_v3 T = arc_v3_make(C->T[0], C->T[1], C->T[2]), B = arc_v3_make(C->B[0], C->B[1], C->B[2]);
        T = arc_v3_sub(T, arc_v3_scale(n, arc_v3_dot(n, T)));
        float tl = arc_v3_len(T);
        if (tl > 1e-12f) {
            T = arc_v3_scale(T, 1.0f / tl);
            arc_v3 Bo = arc_v3_cross(n, T); if (arc_v3_dot(Bo, B) < 0) Bo = arc_v3_scale(Bo, -1.0f);
            n = arc_v3_norm(arc_v3_add(arc_v3_add(arc_v3_scale(T, tx3), arc_v3_scale(Bo, ty3)), arc_v3_scale(n, tz3)));
            float deep = arc__ext_deep(in->extra); if (deep > 0) { deep_by = arc_v3_scale(g_sn, (nm[3] - 0.5f) * deep); g_sn = n; }
        }
    }
    arc_v3 wp = arc_v3_make(at[A_WX], at[A_WY], at[A_WZ]), s_wp = arc_v3_add(wp, deep_by);   /* 0.10.81 s_wp: where the point a cut-out shows really is */
    float orm[4] = { 1, 1, 1, 1 }; if (mat && C->mt[1]) sample_lod(C->mt[1], lod_for(C->mt[1], uv_ratio), at[A_U], at[A_V], orm);
    float ao = mat ? 1.0f - mat[ARC__MAT_OCC] * (1.0f - orm[0]) : 1.0f, s_met = mat ? mat[ARC__MAT_METAL] * orm[2] : 0.0f, s_rgh = mat ? mat[ARC__MAT_ROUGH] * orm[1] : 1.0f, s_al = 1.0f, s_em[3] = { 0, 0, 0 };
    bool pbr = mat && mat[ARC__MAT_PBR] > 0.5f, unl = arc__ext_unlit(in->extra);
    if (C->sh) {   /* 0.10.52 the game's surface() */
        arc__sh_point q; q.uv[0] = at[A_U]; q.uv[1] = at[A_V]; memcpy(q.world, at + A_WX, 12); memcpy(q.local, at + A_OX, 12); memcpy(q.origin, in->model + 12, 12);
        memcpy(q.vcolor, at + A_R, 16); memcpy(q.tint, in->tint, 12); q.normal[0] = n.x; q.normal[1] = n.y; q.normal[2] = n.z; memcpy(q.base, bc, 12);
        q.metallic = s_met; q.roughness = s_rgh; q.occlusion = ao; q.unlit = unl ? 1.0f : 0.0f;
        if (!arc__sh_surface(C->sh, &q, uv_ratio) || (C->blend == ARC__MB_OPAQUE && q.alpha < 0.5f)) { *discard = true; return; }
        memcpy(bc, q.base, 12); for (int ch = 0; ch < 3; ch++) bc[ch] = arc_maxf(bc[ch], 0); n = arc_v3_norm(arc_v3_make(q.normal[0], q.normal[1], q.normal[2])); memcpy(s_em, q.emissive, 12);
        s_met = q.metallic; s_rgh = q.roughness; ao = q.occlusion; s_al = q.alpha; unl = q.unlit > 0.5f; if (C->sh->pbr) pbr = true;
    }
    if (unl) pbr = false;
    float wg = 1;   /* 0.10.77: how much shine a plain material gets from the wet */
    if (P->wx[0] + P->wx[1] > 0 && !unl && !arc__ext_dry(in->extra) && C->blend == ARC__MB_OPAQUE) {
        if (!pbr) { s_met = 0; s_rgh = 1; }
        float q = wx_surf(P->wx, s_wp, g_sn, in->extra[1], bc, &n, &s_met, &s_rgh, &ao); if (!pbr) { wg = q; pbr = q > 0; }
    }
    float diff = arc_maxf(n.x * P->light_dir[0] + n.y * P->light_dir[1] + n.z * P->light_dir[2], 0.0f);
    float dist = arc_v3_dist(wp, P->eye), rim = 0;
    float vis = (!unl && diff > 0) ? shadow_vis(P, s_wp, g_sn) * pxl : 1.0f;
    if (P->rim[0] > 0 || P->rim[1] > 0 || P->rim[2] > 0) {
        arc_v3 V = arc_v3_norm(arc_v3_sub(P->eye, wp));
        rim = powf(1.0f - arc_maxf(arc_v3_dot(n, V), 0.0f), P->rim[3]);
    }
    float fog = 0;
    if (P->fog[2] > 0) {
        if (P->fog[3] > 0) { float k = P->fog[3] * dist; fog = 1.0f - expf(-k * k); }
        else fog = arc_clampf((dist - P->fog[0]) * P->fog[1], 0, 1);
    }
    float em[4] = { 1, 1, 1, 1 };
    if (mat && C->mt[2]) sample_lod(C->mt[2], lod_for(C->mt[2], uv_ratio), at[A_U], at[A_V], em);
    float gm[4] = { 0, 0, 0, 0 };
    if (C->gt) sample_lod(C->gt, lod_for(C->gt, uv_ratio), at[A_U], at[A_V], gm);   /* 0.10.15 */
    bool ln = P->mamb[3] > 0.5f && !unl; float eb[3] = { 0, 0, 0 }, tw = ln ? 0.0f : in->tint[3];   /* 0.10.44 linear light (see arc__pass.mamb) */
    if (ln) for (int ch = 0; ch < 3; ch++) { eb[ch] = in->tint[3] > 0 ? arc__to_linear(bc[ch] * in->tint[3]) : 0.0f; bc[ch] = arc__to_linear(bc[ch]); }
    float spec[3] = { 0, 0, 0 }, envs[3] = { 0, 0, 0 }, metal = 0;
    if (pbr) {                               /* GGX highlight from the sun, Fresnel-weighted environment */
        metal = arc_clampf(s_met, 0, 1);
        float rough = arc_clampf(s_rgh, 0.045f, 1.0f);
        arc_v3 V = arc_v3_norm(arc_v3_sub(P->eye, wp));
        float NdotV = arc_maxf(arc_v3_dot(n, V), 1e-4f);
        float base0[3];
        for (int ch = 0; ch < 3; ch++) base0[ch] = bc[ch];
        float F0[3]; for (int ch = 0; ch < 3; ch++) F0[ch] = 0.04f + (base0[ch] - 0.04f) * metal;
        if (diff > 0) {
            float fw, sp = ggx(n, V, arc_v3_make(P->light_dir[0], P->light_dir[1], P->light_dir[2]), diff, NdotV, rough, &fw);
            for (int ch = 0; ch < 3; ch++) spec[ch] = sp * (F0[ch] + (1.0f - F0[ch]) * fw) * P->mlight[ch] * vis * wg;
        }
        if (P->nlights) { float kd[3]; for (int ch = 0; ch < 3; ch++) kd[ch] = base0[ch] * (1.0f - metal); local_lights(P, wp, n, kd, true, V, NdotV, rough, F0, spec); }
        float Ry = 2.0f * NdotV * n.y - V.y, e[3], avg[3];   /* reflected ray's height */
        env_col(P, Ry, e);
        for (int ch = 0; ch < 3; ch++) avg[ch] = (P->menv[ch] + 2 * P->menv[4 + ch] + P->menv[8 + ch]) * 0.25f;
        float fr = pow5(1.0f - NdotV);
        for (int ch = 0; ch < 3; ch++) {
            float ec = e[ch] + (avg[ch] - e[ch]) * rough, mx = arc_maxf(1.0f - rough, F0[ch]);
            envs[ch] = ec * (F0[ch] + (mx - F0[ch]) * fr) * ao * P->menv[3] * wg;
        }
        if (P->em[0] > 0.5f) {   /* 0.10.45 */
            float mr = arc_clampf(s_rgh, 0, 1), A, B, q[3]; em_fit(mr, NdotV, &A, &B);
            em_reflect(P, wp, arc_v3_sub(arc_v3_scale(n, 2 * NdotV), V), mr, q);
            for (int ch = 0; ch < 3; ch++) envs[ch] = (ln ? arc__to_linear(q[ch]) : q[ch]) * (F0[ch] * A + B) * ao * P->em[1] * wg;
        }
    }
    float pl[3] = { 0, 0, 0 };   /* plain materials: point and spot lights, diffuse only */
    if (!pbr && P->nlights && !unl) {
        float kd[3];
        for (int ch = 0; ch < 3; ch++) kd[ch] = bc[ch];
        local_lights(P, wp, n, kd, false, n, 1, 1, kd, pl);
    }
    float amb[3] = { P->mamb[0], P->mamb[1], P->mamb[2] };
    if (P->em[0] > 0.5f && P->em[2] > 0 && !unl) {   /* 0.10.45 ambient from the map */
        float q[3]; em_tile(P, em_turned(P, n), 6, q);
        for (int ch = 0; ch < 3; ch++) amb[ch] += ((ln ? arc__to_linear(q[ch]) : q[ch]) * P->em[1] - amb[ch]) * P->em[2];
    }
    if (P->lgrid && !unl) {   /* 0.10.46 bounced light */
        float q[3], a = arc__lg_sample(P->lg, arc__textures[P->lgrid].rgba, wp, n, q);
        if (a > 0) for (int ch = 0; ch < 3; ch++) amb[ch] += ((ln ? arc__to_linear(q[ch]) : q[ch]) * P->lg[7] - amb[ch]) * a;
    }
    float rw = 0, rc[4] = { 0, 0, 0, 0 };
    if (C->rt) {   /* 0.8.7 planar reflection: the mirror pass's picture at this pixel, blurred by roughness */
        arc_v3 V = arc_v3_norm(arc_v3_sub(P->eye, wp));
        float nv = 1.0f - arc_maxf(arc_v3_dot(n, V), 0.0f), F = 0.6f + 0.4f * pow5(nv);
        rw = P->refl[0] * C->ramt * at[A_A] * F;
        float rough = pbr ? arc_clampf(s_rgh, 0, 1) : 0.0f, lod = arc_minf(6.0f * rough, P->refl[1]);
        float u = ((float)C->px + 0.5f) * P->refl[2] + 0.03f * n.x, v = ((float)C->py + 0.5f) * P->refl[3] + 0.03f * n.z;
        int l0 = (int)lod; float lf = lod - (float)l0, a0[4], a1[4];
        sample_lod(C->rt, l0, u, v, a0);
        if (lf > 0) { sample_lod(C->rt, l0 + 1, u, v, a1); for (int q = 0; q < 3; q++) a0[q] += (a1[q] - a0[q]) * lf; }
        memcpy(rc, a0, sizeof rc);
    }
    static const float LW[3] = { 0.2126f, 0.7152f, 0.0722f }; float la = 0, ls = 0, le = 0, lo = 0;   /* 0.10.47 ambient share (ARC__POST_SSAO_AMB) */
    for (int ch = 0; ch < 3; ch++) {
        float base = bc[ch];
        float lit;
        if (unl) lit = base * (1.0f + in->tint[3]);
        else if (pbr) lit = base * (1.0f - metal) * (amb[ch] * ao + P->mlight[ch] * diff * vis) + spec[ch] + envs[ch] + base * tw + (ln ? 0.0f : P->rim[ch] * rim);
        else lit = base * (amb[ch] * ao + P->mlight[ch] * diff * vis + tw) + pl[ch] + (ln ? 0.0f : P->rim[ch] * rim);
        if (ln) lit += eb[ch] + arc__to_linear(P->rim[ch] * rim);
        if (C->gt) { float g = C->gc[0][ch] * gm[0] + C->gc[1][ch] * gm[1] + C->gc[2][ch] * gm[2]; lit += ln ? arc__to_linear(g) : g; }   /* 0.10.15: in place of the emissive map */
        else if (mat) { float g = mat[ARC__MAT_ER + ch] * em[ch]; lit += ln ? arc__to_linear(g) : g; }
        if (C->sh && s_em[ch] > 0) lit += ln ? arc__to_linear(s_em[ch]) : s_em[ch];   /* 0.10.52 */
        if (glow > 0) { int e = (int)fx[6]; float g = (float)((e >> (8 * ch)) & 0xFF) / 255.0f * glow; lit += ln ? arc__to_linear(g) : g; }
        if (rw > 0) lit += ((ln ? arc__to_linear(rc[ch]) : rc[ch]) - lit) * rw;
        if (!unl) la += LW[ch] * (base * (1.0f - metal) * amb[ch] * ao + envs[ch]) * (1.0f - rw);
        ls += LW[ch] * lit;
        if (ln) lit = arc__from_linear(lit);
        le += LW[ch] * lit;
        lit += (1.0f - lit) * in->params[1];
        if (wmv < 1.0f) lit = P->wm[4 + ch] + (lit - P->wm[4 + ch]) * wmv;   /* 0.9.9 world mask */
        out[ch] = arc__ext_addfog(in->extra) ? lit * (1.0f - fog) : lit + (P->fog_col[ch] - lit) * fog;
        lo += LW[ch] * out[ch];
    }
    if (C->blend == ARC__MB_OPAQUE) {
        ((shade_ctx *)C)->share = arc_clampf(la / arc_maxf(ls, 1e-6f), 0, 1) * arc_clampf(le * (1.0f - in->params[1]) * wmv * (1.0f - fog) / arc_maxf(lo, 1e-6f), 0, 1);
    }
    out[3] = tx[3] * s_al * in->params[3] * (C->blend == ARC__MB_OPAQUE ? 1.0f : at[A_A]);   /* see-through: vertex alpha too */
    if (fx[2] > 0) {   /* hologram (additive) */
        arc_v3 V = arc_v3_norm(arc_v3_sub(P->eye, wp)); float fr = 1.0f - fabsf(arc_v3_dot(n, V)); fr *= fr;
        float line = 0.5f + 0.5f * sinf(60.0f * wp.y - 6.0f * P->time), k = (0.6f + 0.8f * fr) * (0.7f + 0.3f * line);
        for (int ch = 0; ch < 3; ch++) { float c0 = in->tint[ch] * k; out[ch] = c0 * (1.0f - fog); }
        out[3] = fx[2] * arc_clampf(0.25f + 0.75f * fr + 0.3f * line, 0, 1);
    }
    if (C->blend != ARC__MB_OPAQUE && P->hz[0] > 0) out[3] *= hz_veil(P->eye, wp, P->hz);   /* 0.10.54 */
}

static void raster3d(const v3 *a, const v3 *b, const v3 *c, const shade_ctx *C) {
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    ((shade_ctx *)C)->back = C->flipw ? area < 0 : area > 0;   /* 0.9.9 (for the cutaway's cap) */
    if (C->mode == 0 && area >= 0) return;
    if (C->mode == 2 && area <= 0) return;
    if (fabsf(area) < 1e-12f) return;
    if (area > 0) { const v3 *t = b; b = c; c = t; area = -area; }
    int minx = (int)floorf(arc_minf(a->x, arc_minf(b->x, c->x))), maxx = (int)ceilf(arc_maxf(a->x, arc_maxf(b->x, c->x)));
    int miny = (int)floorf(arc_minf(a->y, arc_minf(b->y, c->y))), maxy = (int)ceilf(arc_maxf(a->y, arc_maxf(b->y, c->y)));
    minx = arc_maxi(minx, 0); miny = arc_maxi(miny, 0); maxx = arc_mini(maxx, S.cw - 1); maxy = arc_mini(maxy, S.ch - 1);
    if (minx > maxx || miny > maxy) return;
    /* mip level for the whole triangle: texels covered per pixel (uv_ratio: texture-space area per pixel) */
    float uv_ratio = 0;
    if (C->nsl) {   /* 0.9.6 each splat layer's level from world (x, z) x its scale */
        float xa = a->at[A_WX] / a->w, za = a->at[A_WZ] / a->w, xb = b->at[A_WX] / b->w, zb = b->at[A_WZ] / b->w, xc = c->at[A_WX] / c->w, zc = c->at[A_WZ] / c->w;
        float wr = fabsf((xb - xa) * (zc - za) - (zb - za) * (xc - xa)) / fabsf(area);
        for (int i = 0; i < C->nsl; i++) g_llod[i] = lod_for(C->sl[i], wr * C->m3[ARC__MAT3_S0 + i] * C->m3[ARC__MAT3_S0 + i]);
        if (C->m3[ARC__MAT3_CLIFFS] > 0) {
            float ya = a->at[A_WY] / a->w, yb = b->at[A_WY] / b->w, yc = c->at[A_WY] / c->w, wz = fabsf((zb - za) * (yc - ya) - (yb - ya) * (zc - za)) / fabsf(area), wx = fabsf((xb - xa) * (yc - ya) - (yb - ya) * (xc - xa)) / fabsf(area);
            for (int i = 0; i < C->nsl; i++) { float q = C->m3[ARC__MAT3_S0 + i] * C->m3[ARC__MAT3_S0 + i]; g_llod2[0][i] = lod_for(C->sl[i], wz * q); g_llod2[1][i] = lod_for(C->sl[i], wx * q); }
        }
    }
    if ((C->tex && C->tex->levels > 1) || C->mat || C->dt || C->bplane >= 0 || C->pt || C->gt) {
        float ua = a->at[A_U] / a->w, va = a->at[A_V] / a->w, ub = b->at[A_U] / b->w, vb = b->at[A_V] / b->w, uc = c->at[A_U] / c->w, vc = c->at[A_V] / c->w;
        uv_ratio = fabsf((ub - ua) * (vc - va) - (vb - va) * (uc - ua)) / fabsf(area);
    }
    int lod = lod_for(C->tex, uv_ratio), dlod = 0, mlod = 0, blod = lod;
    if (C->bplane >= 0 && C->tex) {   /* 0.8.8 world-mapped colour: its level from its own uv */
        int iu = C->bplane == 1 ? A_WZ : A_WX, iv = C->bplane == 0 ? A_WZ : A_WY; float sc = C->m2[ARC__MAT2_BSCALE];
        float ua = a->at[iu] / a->w * sc, va = a->at[iv] / a->w * sc, ub = b->at[iu] / b->w * sc, vb = b->at[iv] / b->w * sc, uc = c->at[iu] / c->w * sc, vc = c->at[iv] / c->w * sc;
        blod = lod_for(C->tex, fabsf((ub - ua) * (vc - va) - (vb - va) * (uc - ua)) / fabsf(area));
    }
    if (C->dt) {   /* 0.8.4 detail map's own mip level, from its own uv (world plane or mesh uv) */
        float dr = uv_ratio;
        if (C->dplane >= 0) {
            int iu = C->dplane == 1 ? A_WZ : A_WX, iv = C->dplane == 0 ? A_WZ : A_WY; float sc = C->m2[ARC__MAT2_DSCALE];
            float ua = a->at[iu] / a->w * sc, va = a->at[iv] / a->w * sc, ub = b->at[iu] / b->w * sc, vb = b->at[iv] / b->w * sc, uc = c->at[iu] / c->w * sc, vc = c->at[iv] / c->w * sc;
            dr = fabsf((ub - ua) * (vc - va) - (vb - va) * (uc - ua)) / fabsf(area);
        }
        dlod = lod_for(C->dt, dr);
        if (C->mk) {   /* the mask's level: the same area ratio scaled by (its scale / the detail's) squared */
            float ms = C->m2[ARC__MAT2_MSCALE], f = C->dplane >= 0 ? (ms > 0 ? ms / C->m2[ARC__MAT2_DSCALE] : 1.0f) : (ms > 0 ? ms : 1.0f);
            mlod = lod_for(C->mk, dr * f * f);
        }
    }
    float inv = 1.0f / area;
    #define OWN3(dx, dy) ((dy) > 0 || ((dy) == 0 && (dx) > 0))
    bool own0 = OWN3(c->x - b->x, c->y - b->y), own1 = OWN3(a->x - c->x, a->y - c->y), own2 = OWN3(b->x - a->x, b->y - a->y);
    #undef OWN3
    /* attributes were divided by w in to_screen (w holds 1/w): interpolate, then divide by the interpolated 1/w */
    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        for (int x = minx; x <= maxx; x++) {
            float px = (float)x + 0.5f;
            float e0 = (c->x - b->x) * (py - b->y) - (c->y - b->y) * (px - b->x);
            float e1 = (a->x - c->x) * (py - c->y) - (a->y - c->y) * (px - c->x);
            float e2 = (b->x - a->x) * (py - a->y) - (b->y - a->y) * (px - a->x);
            if (e0 > 0 || e1 > 0 || e2 > 0) continue;
            if ((e0 == 0 && !own0) || (e1 == 0 && !own1) || (e2 == 0 && !own2)) continue;
            float w0 = e0 * inv, w1 = e1 * inv, w2 = 1.0f - w0 - w1;
            size_t i = (size_t)y * S.cw + x;
            float z = w0 * a->z + w1 * b->z + w2 * c->z;
            if (C->zrev ? (z > 1.0f || (C->zf == ARC__Z_LESS ? z <= S.depth[i] : C->zf == ARC__Z_GREATER ? z >= S.depth[i] : false))   /* reversed: GREATER is the usual */
                        : (z < -1.0f || (C->zf == ARC__Z_LESS ? z >= S.depth[i] : C->zf == ARC__Z_GREATER ? z <= S.depth[i] : false))) continue;
            float iw = w0 * a->w + w1 * b->w + w2 * c->w, k = iw != 0 ? 1.0f / iw : 0, at[A_COUNT];
            for (int q = 0; q < S.na; q++) at[q] = (w0 * a->at[q] + w1 * b->at[q] + w2 * c->at[q]) * k;
            float col[4]; bool discard;
            ((shade_ctx *)C)->px = x; ((shade_ctx *)C)->py = y;
            ((shade_ctx *)C)->share = 1; shade(C, at, lod, uv_ratio, dlod, mlod, blod, col, &discard);
            if (discard) continue;
            if (C->soft > 0) col[3] *= soft_fade(C->P, x, y, S.depth[i], at, C->soft);
            if (S.fcolor) {                                  /* HDR screen: no clamping (bloom wants > 1) */
                float *o = S.fcolor + i * 4;
                if (C->zw) S.depth[i] = z;
                if (C->blend == ARC__MB_OPAQUE) { o[0] = col[0]; o[1] = col[1]; o[2] = col[2]; o[3] = S.share ? C->share : 1; }
                else if (C->blend == ARC__MB_ADD) { float al = col[3]; if (al > 0) for (int ch = 0; ch < 3; ch++) o[ch] += col[ch] * al; }
                else { float al = col[3]; if (al > 0) { for (int ch = 0; ch < 3; ch++) o[ch] = col[ch] * al + o[ch] * (1 - al); o[3] = al + o[3] * (1 - al); } }
                continue;
            }
            uint8_t *o = S.color + i * 4;
            if (C->zw) S.depth[i] = z;
            if (C->blend == ARC__MB_OPAQUE) {
                o[0] = to8(col[0]); o[1] = to8(col[1]); o[2] = to8(col[2]); o[3] = 255;
            } else if (C->blend == ARC__MB_ADD) {
                float al = col[3]; if (al <= 0) continue;
                for (int ch = 0; ch < 3; ch++) o[ch] = to8(o[ch] / 255.0f + col[ch] * al);
            } else {
                float al = col[3]; if (al <= 0) continue;
                for (int ch = 0; ch < 3; ch++) o[ch] = to8(col[ch] * al + o[ch] / 255.0f * (1 - al));
                o[3] = to8(al + o[3] / 255.0f * (1 - al));
            }
        }
    }
}

static void to_screen3(v3 *v) {
    float iw = 1.0f / v->w;
    v->x = (v->x * iw * 0.5f + 0.5f) * (float)S.cw; v->y = (0.5f - v->y * iw * 0.5f) * (float)S.ch; v->z = v->z * iw;
    for (int q = 0; q < S.na; q++) v->at[q] *= iw;
    v->w = iw;
}
static v3 lerp_v3(const v3 *a, const v3 *b, float t) {
    v3 r; const float *pa = &a->x, *pb = &b->x; float *pr = &r.x;
    for (int i = 0; i < 4 + S.na; i++) pr[i] = pa[i] + (pb[i] - pa[i]) * t;
    return r;
}
/* clip a clip-space triangle against the near plane (z > -w), then raster */
static void clip_raster3(v3 v0, v3 v1, v3 v2, const shade_ctx *C) {
    v3 in[3] = { v0, v1, v2 }, out[4]; int n = 0;
    for (int i = 0; i < 3; i++) {
        const v3 *a = &in[i], *b = &in[(i + 1) % 3];
        float da = C->zrev ? a->w - a->z : a->z + a->w, db = C->zrev ? b->w - b->z : b->z + b->w;   /* reversed: near is z = w */
        if (da >= 0) out[n++] = *a;
        if ((da >= 0) != (db >= 0)) out[n++] = lerp_v3(a, b, da / (da - db));
    }
    if (n < 3) return;
    for (int i = 0; i < n; i++) to_screen3(&out[i]);
    raster3d(&out[0], &out[1], &out[2], C);
    if (n == 4) raster3d(&out[0], &out[2], &out[3], C);
}

/* sky gradient (all renderers): ray = normalize(far - near) through the pixel (from the inverse view-projection);
   t = ray.y; colour = horizon + (top - horizon) * t above, horizon + (below - horizon) * -t below */
/* 0.10.76 arc_set_day's sky: ARC__DAY_SRC in C, the reference */
static uint32_t dy_u(int x, int y) { uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h; }
static float dy_h(int x, int y) { return (float)(dy_u(x, y) & 0xFFFFFFu) / 16777215.0f; }
static float dy_mix(float a, float b, float t) { return a + (b - a) * t; }
static float dy_vn(float x, float y) {
    float fx = floorf(x), fy = floorf(y), u = x - fx, v = y - fy; int i = (int)fx, j = (int)fy; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
    return dy_mix(dy_mix(dy_h(i, j), dy_h(i + 1, j), u), dy_mix(dy_h(i, j + 1), dy_h(i + 1, j + 1), u), v);
}
static float dy_fbm(float x, float y, int n) {
    float s = 0, a = 0.5f, w = 0;
    for (int i = 0; i < n; i++) { s += dy_vn(x, y) * a; w += a; a *= 0.5f; float t = x * 1.6f - y * 1.2f + 17.3f; y = x * 1.2f + y * 1.6f + 5.9f; x = t; }
    return s / w;
}
static float dy_ss(float a, float b, float x) { float t = arc_clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static void dy_stars(const float *dy, arc_v3 d, float o[3]) {
    arc_v3 k = arc_v3_make(dy[32], dy[33], dy[34]); float cs = cosf(dy[30]), sn = sinf(dy[30]);
    arc_v3 q = arc_v3_add(arc_v3_add(arc_v3_scale(d, cs), arc_v3_scale(arc_v3_cross(k, d), sn)), arc_v3_scale(k, arc_v3_dot(k, d) * (1 - cs)));
    float ax = fabsf(q.x), ay = fabsf(q.y), az = fabsf(q.z), m, u, v; int face;
    if (ax >= ay && ax >= az) { m = ax; u = q.y; v = q.z; face = q.x > 0 ? 0 : 1; } else if (ay >= az) { m = ay; u = q.z; v = q.x; face = q.y > 0 ? 2 : 3; } else { m = az; u = q.x; v = q.y; face = q.z > 0 ? 4 : 5; }
    float gx = u / m * 36, gy = v / m * 36, cx = floorf(gx), cy = floorf(gy); uint32_t h = dy_u((int)cx + face * 101, (int)cy + face * 57); float mag = (float)(h & 255u) / 255.0f; o[0] = o[1] = o[2] = 0;
    if (((h >> 8) & 255u) < 105u) {
        float x = 0.15f + 0.7f * (float)((h >> 16) & 63u) / 63.0f, y = 0.15f + 0.7f * (float)((h >> 22) & 63u) / 63.0f, r = arc_maxf(0.0011f, dy[27] * 0.9f), ex = gx - cx - x, ey = gy - cy - y, e = sqrtf(ex * ex + ey * ey) * m / 36;
        float b = arc_clampf(1.3f - e / r, 0, 1) * (0.12f + 0.88f * mag * mag * mag * mag) * (0.85f + 0.15f * sinf(dy[31] * 2.5f + mag * 90)), t = (float)((h >> 28) & 15u) / 15.0f;
        o[0] = (1 - 0.3f * t) * b; o[1] = 0.93f * b; o[2] = (0.75f + 0.35f * t) * b;
    }
    float w = q.x * 0.48f + q.y * 0.64f + q.z * 0.6f, band = expf(-w * w * 14) * dy_ss(0.35f, 0.8f, dy_fbm((q.x * 0.8f - q.y * 0.6f + w * 0.6f) * 5, (q.z * 0.8f - q.x * 0.36f - q.y * 0.48f + w * 0.4f) * 5, 4));
    o[0] += 0.055f * band; o[1] += 0.06f * band; o[2] += 0.085f * band;
}
static void day_sky(const float *dy, const float *sk, arc_v3 d, int px, int py, float col[3]) {
    float up = arc_maxf(d.y, 0), q = 1 - arc_minf(up, 1), sky = dy_ss(-0.004f, 0.006f, d.y); arc_v3 S = arc_v3_make(dy[0], dy[1], dy[2]), M = arc_v3_make(dy[8], dy[9], dy[10]); q = q * q * q;
    float az = arc_v3_dot(d, S) * 0.5f + 0.5f; az *= az; az = az * az * expf(-fabsf(d.y) * 5);
    for (int i = 0; i < 3; i++) col[i] = (d.y >= 0 ? dy_mix(sk[i], sk[4 + i], q) : dy_mix(sk[4 + i], sk[8 + i], arc_minf(-d.y * 3, 1))) + dy[16 + i] * az;
    if (dy[3] > 0 && sky > 0) { float st[3]; dy_stars(dy, d, st); for (int i = 0; i < 3; i++) col[i] += st[i] * (dy[3] * sky * arc_minf(up * 6, 1)); }
    float pa = dy[27]; arc_v3 mv = arc_v3_sub(d, M); float e = arc_v3_len(mv), cp = cosf(dy[15]), sp = sinf(dy[15]);
    if (e < dy[11] * 1.2f && sky > 0) {
        arc_v3 Rt = arc_v3_norm(arc_v3_cross(arc_v3_make(0, 1, 0.001f), M)), U = arc_v3_cross(M, Rt); float vx = arc_v3_dot(mv, Rt) / dy[11], vy = arc_v3_dot(mv, U) / dy[11], z = sqrtf(arc_maxf(1 - vx * vx - vy * vy, 0));
        float lit = dy_ss(-0.08f, 0.25f, vx * sp + z * cp), spots = 0.72f + 0.28f * dy_ss(0.3f, 0.6f, dy_fbm(vx * 2.2f + 3.7f, vy * 2.2f + 3.7f, 3)), in = arc_clampf((dy[11] - e) / pa + 0.5f, 0, 1) * sky;
        for (int i = 0; i < 3; i++) col[i] = dy_mix(col[i], arc_maxf(col[i] * 0.9f, dy[12 + i] * (lit * spots)), in);
    }
    float g = 0.10f * expf(-e * 9) * sky * arc_maxf(cp * 0.5f + 0.5f, 0) * (e < dy[11] ? 0.0f : 1.0f);
    e = arc_v3_len(arc_v3_sub(d, S)); float disc = arc_clampf((dy[7] - e) / pa + 0.5f, 0, 1), k = (disc * 3 + 0.55f * expf(-e * 14) + 0.16f * expf(-e * 3.5f)) * sky;
    for (int i = 0; i < 3; i++) col[i] += dy[12 + i] * g + dy[4 + i] * k;
    if (dy[19] > 0 && d.y > 0) {
        float x = d.x / (d.y + 0.14f) * dy[23] + dy[28], y = d.z / (d.y + 0.14f) * dy[23] + dy[29], n = dy_fbm(x, y, 5) * 0.8f + dy_fbm(x * 0.31f + 40, y * 0.31f + 40, 2) * 0.2f, th = 0.84f - 0.74f * dy[19], dens = dy_ss(th, th + 0.2f, n) * dy_ss(0, 0.16f, d.y);
        if (dens > 0) {
            arc_v3 L = S.y > -0.08f ? S : M; float w = 0.16f / arc_maxf(L.y + 0.4f, 0.4f), n2 = dy_fbm(x + L.x * w, y + L.z * w, 3), n3 = dy_fbm(x, y, 3), lit = arc_clampf(0.62f + (n3 - n2) * 3.2f - (n - th) * 0.55f * dy[19], 0, 1);
            float ds = arc_maxf(arc_v3_dot(d, L), 0), hz = dy_ss(0, 0.3f, d.y); ds *= ds; ds *= ds; ds *= ds;
            for (int i = 0; i < 3; i++) { float cc = dy_mix(dy[24 + i], dy[20 + i], lit) + dy[20 + i] * (ds * (1 - dens) * 0.6f); col[i] = dy_mix(col[i], dy_mix(sk[4 + i], cc, hz), dens * 0.94f); }
        }
    }
    float n = (dy_h(px, py) - 0.5f) / 255; for (int i = 0; i < 3; i++) col[i] += n;
}
static void sky_fill(const arc__pass *p, float *hdr, uint8_t *c8, float *depth, int w, int h) {
    const float *m = p->sky_ivp;   /* column-major */
    for (int y = 0; y < h; y++) {
        float ny = 1.0f - ((float)y + 0.5f) / (float)h * 2.0f;
        for (int x = 0; x < w; x++) {
            float nx = ((float)x + 0.5f) / (float)w * 2.0f - 1.0f, a[4], b[4];
            for (int r = 0; r < 4; r++) {
                float base = m[r] * nx + m[4 + r] * ny + m[12 + r];
                a[r] = base - m[8 + r]; b[r] = base + m[8 + r];
            }
            float dx = b[0] / b[3] - a[0] / a[3], dy = b[1] / b[3] - a[1] / a[3], dz = b[2] / b[3] - a[2] / a[3];
            float t = dy / sqrtf(dx * dx + dy * dy + dz * dz);
            const float *to = t >= 0 ? p->sky : p->sky + 8;
            float k = fminf(fabsf(t), 1.0f), col[3];
            for (int i = 0; i < 3; i++) col[i] = p->sky[4 + i] + (to[i] - p->sky[4 + i]) * k;
            if (p->day[ARC__DAY_N * 4] > 0) day_sky(p->day, p->sky, arc_v3_norm(arc_v3_make(dx, dy, dz)), x, y, col);   /* 0.10.76 */
            size_t o = (size_t)y * w + x;
            if (hdr) { hdr[o * 4] = col[0]; hdr[o * 4 + 1] = col[1]; hdr[o * 4 + 2] = col[2]; hdr[o * 4 + 3] = 1; }
            else { c8[o * 4] = to8(col[0]); c8[o * 4 + 1] = to8(col[1]); c8[o * 4 + 2] = to8(col[2]); c8[o * 4 + 3] = 255; }
            depth[o] = p->zrev ? 0.0f : 1.0f;
        }
    }
}
static void bind_pass(const arc__frame_data *f, const arc__pass *p) {
    g_mip_bias = p->taa_bias; g_sf = f; S.share = p->post[ARC__POST_ON] > 0 && p->post[ARC__POST_SSAO] > 0 && p->post[ARC__POST_SSAO_AMB] > 0;
    if (p->target) {
        arc__tex_rec *t = &arc__textures[p->target];
        if (!S.tdepth[p->target] || S.tdw[p->target] != t->w || S.tdh[p->target] != t->h) {
            free(S.tdepth[p->target]); S.tdepth[p->target] = (float *)arc__xalloc(sizeof(float) * (size_t)t->w * t->h);
            S.tdw[p->target] = t->w; S.tdh[p->target] = t->h;
            for (size_t i = 0, n = (size_t)t->w * t->h; i < n; i++) S.tdepth[p->target][i] = p->zrev ? 0.0f : 1.0f;
        }
        S.cw = t->w; S.ch = t->h; S.color = t->rgba; S.depth = S.tdepth[p->target];
        soft_pset *ps = p->post[ARC__POST_ON] > 0 ? pset_for(p->target, true) : NULL;
        S.fcolor = NULL;
        if (ps) {   /* 0.8.2: the target's own post effects: its 3D goes into its HDR buffer, as the screen's does */
            if (!ps->hdr || ps->hw != t->w || ps->hh != t->h) { free(ps->hdr); ps->hw = t->w; ps->hh = t->h; ps->hdr = (float *)arc__xalloc(sizeof(float) * 4 * (size_t)t->w * t->h); }
            S.fcolor = ps->hdr;
            if (p->clear && p->vport && p->sky[3] > 0) { sky_fill(p, ps->hdr, NULL, S.depth, S.cw, S.ch); return; }   /* 0.10.2: a viewport's sky */
            if (p->clear) for (size_t i = 0, n = (size_t)S.cw * S.ch; i < n; i++) { memcpy(ps->hdr + i * 4, p->clear_col, sizeof(float) * 4); S.depth[i] = p->zrev ? 0.0f : 1.0f; }
            return;
        }
    } else {
        if (S.w != f->width || S.h != f->height || !S.screen) {
            free(S.screen); free(S.screen_depth); S.w = f->width; S.h = f->height;
            S.screen = (uint8_t *)arc__xalloc((size_t)S.w * S.h * 4); S.screen_depth = (float *)arc__xalloc(sizeof(float) * (size_t)S.w * S.h);
        }
        S.cw = S.w; S.ch = S.h; S.color = S.screen; S.depth = S.screen_depth;
    }
    S.fcolor = NULL;
    if (!p->target && p->post[ARC__POST_ON] > 0) {
        if (!S.hdr || S.hw != S.w || S.hh != S.h) { free(S.hdr); S.hw = S.w; S.hh = S.h; S.hdr = (float *)arc__xalloc(sizeof(float) * 4 * (size_t)S.w * S.h); }
        S.fcolor = S.hdr;
        if (p->clear) {
            if (p->sky[3] > 0) { sky_fill(p, S.hdr, NULL, S.depth, S.cw, S.ch); return; }
            for (size_t i = 0, n = (size_t)S.cw * S.ch; i < n; i++) { float *o = S.hdr + i * 4; memcpy(o, p->clear_col, sizeof(float) * 4); S.depth[i] = p->zrev ? 0.0f : 1.0f; }
            return;
        }
    }
    if (p->clear && (!p->target || p->mirror || p->vport) && p->sky[3] > 0) { sky_fill(p, NULL, S.color, S.depth, S.cw, S.ch); return; }   /* (0.10.2 viewports too) */
    if (p->clear) {
        uint8_t cr = to8(p->clear_col[0]), cg = to8(p->clear_col[1]), cb = to8(p->clear_col[2]), ca = to8(p->clear_col[3]);
        for (size_t i = 0, n = (size_t)S.cw * S.ch; i < n; i++) { uint8_t *o = S.color + i * 4; o[0] = cr; o[1] = cg; o[2] = cb; o[3] = ca; S.depth[i] = p->zrev ? 0.0f : 1.0f; }
    }
}

/* one batch of mesh instances (or the immediate triangles) */
/* 0.10.30 a batch's copies: the frame's, or a resident buffer's (NULL: gone, or the range runs past it) */
static struct sib_fwd { arc__instance *d; int cap; } *soft_sib(uint32_t id);
static const arc__instance *soft_batch_base(const arc__frame_data *f, const arc__mesh_batch *mb) {
    if (!mb->ibuf) return &f->instances[mb->first];
    struct sib_fwd *b = soft_sib(mb->ibuf);
    return b && b->d && mb->first + mb->count <= b->cap ? b->d + mb->first : NULL;
}
/* 0.10.52 a vertex through the game's vertex(): wp and n (world) in and out */
static void soft_sh_vertex(arc__shader_rec *sh, const arc_vertex *v, const arc__instance *in, arc_v3 p, arc_v3 *wp, arc_v3 *n) {
    arc__sh_point q; q.world[0] = wp->x; q.world[1] = wp->y; q.world[2] = wp->z; q.normal[0] = n->x; q.normal[1] = n->y; q.normal[2] = n->z; q.local[0] = p.x; q.local[1] = p.y; q.local[2] = p.z;
    q.uv[0] = (1.0f + in->uvx[0]) * v->u + in->uvx[1] * v->v + in->fx[4]; q.uv[1] = in->uvx[2] * v->u + (1.0f + in->uvx[3]) * v->v + in->fx[5];
    for (int i = 0; i < 4; i++) q.vcolor[i] = (float)((v->color >> (8 * i)) & 0xFF) / 255.0f;
    memcpy(q.origin, in->model + 12, 12); memcpy(q.tint, in->tint, 12); arc__sh_vertex(sh, &q);
    *wp = arc_v3_make(q.world[0], q.world[1], q.world[2]); *n = arc_v3_make(q.normal[0], q.normal[1], q.normal[2]);
}
static arc__shader_rec *soft_sh_moves(const arc__frame_data *f, const arc__pass *P, const arc__mesh_batch *mb) {   /* a shadow pass's: bound, or NULL when the shape is the mesh's own */
    const arc__shad *sd = mb->shd > 0 && mb->shd <= f->shad_count ? &f->shads[mb->shd - 1] : NULL; arc__shader_rec *sh = sd ? arc__sh_get(sd->shader) : NULL;
    if (!sh || !sh->has_vertex) return NULL;
    arc__sh_bind(sh, sd->args, P, NULL); return sh;
}
static arc_v3 soft_sh_shadow(const arc__pass *P, arc__shader_rec *sh, const arc_vertex *v, const arc__instance *in, const arc_m4 *M, arc_v3 p, arc_v3 nn) {   /* the moved vertex, world */
    arc_v3 wp = arc_m4_mul_point(*M, p); const float *m = M->m; if (in->extra[1] > 0 && in->extra[1] < 0.5f) wp = arc__sway(P->wds, wp, m, p.y, in->extra[0], in->extra[1], (float)(v->color >> 24) / 255.0f);
    if (!sh) return wp;
    arc_v3 n = arc_v3_norm(arc_v3_make(m[0] * nn.x + m[4] * nn.y + m[8] * nn.z, m[1] * nn.x + m[5] * nn.y + m[9] * nn.z, m[2] * nn.x + m[6] * nn.y + m[10] * nn.z));
    soft_sh_vertex(sh, v, in, p, &wp, &n); return wp;
}
static void draw_batch(const arc__frame_data *f, const arc__pass *P, const arc__mesh_batch *mb, int blend) {
    const arc__instance *base = mb ? soft_batch_base(f, mb) : NULL;
    if (mb && !base) return;
    float bt[4] = { 1, 1, 1, 0 }; bool btm = mb && mb->ibuf && (mb->btint & 0xFFFFFFu) != 0xFFFFFFu;   /* 0.10.30 the draw's tint */
    if (btm) arc__unpack_rgb(mb->btint, bt);
    static const arc__instance ident = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }, { 1, 1, 1, 0 }, { 0, 0, 1, 1 }, { 0, 0, 0, 0 }, { 0 }, { 0 } };
    static v3 *tmp = NULL; static int tmp_cap = 0;
    const arc__mesh_rec *M = mb ? &arc__meshes[mb->mesh] : NULL;
    const arc_vertex *verts = M ? M->v : f->imm + P->imm_first;
    const uint32_t *idx = M ? M->idx : NULL;
    int vcount = M ? M->vcount : P->imm_count, icount = M ? M->icount : P->imm_count, count = mb ? mb->vis : 1;   /* 0.10.67 */
    if (!verts || vcount <= 0) return;
    shade_ctx C; C.P = P; C.blend = blend;
    C.zf = mb ? (mb->depth & ARC__Z_FUNC) : ARC__Z_LESS; C.zw = mb ? !(mb->depth & ARC__Z_NOWRITE) : 1; C.zrev = P->zrev;
    C.mode = (!M || M->double_sided) ? 3 : ((mb->flip ^ P->mirror) ? 2 : 0);   /* (0.8.7 mirror passes wind the other way) */
    C.flipw = mb && (mb->flip ^ P->mirror); C.cut = M && M->cutaway && P->cut[8] > 0.5f; C.back = false;   /* 0.9.9 cutaway: both faces (the back is the cap) */
    if (C.cut) C.mode = 3;
    C.tex = (M && M->texture && arc__textures[M->texture].used) ? &arc__textures[M->texture] : NULL;
    C.mat = (M && M->has_mat) ? M->mat : NULL; C.tb = false;
    for (int i = 0; i < 3; i++) C.mt[i] = (C.mat && M->mat_tex[i] && arc__textures[M->mat_tex[i]].used) ? &arc__textures[M->mat_tex[i]] : NULL;
    C.m2 = (M && (M->mat2[ARC__MAT2_DMODE] > 0 || M->mat2[ARC__MAT2_BMODE] > 0)) ? M->mat2 : NULL;
    C.dt = (C.m2 && C.m2[ARC__MAT2_DMODE] > 0 && M->detail_tex && arc__textures[M->detail_tex].used) ? &arc__textures[M->detail_tex] : NULL;
    C.mk = (C.dt && M->mask_tex && C.m2[ARC__MAT2_MON] > 0 && arc__textures[M->mask_tex].used) ? &arc__textures[M->mask_tex] : NULL;
    C.dplane = -1; C.bplane = -1;
    C.nsl = 0; C.m3 = NULL;
    const arc__tex_rec *alb = (M && M->layers_mode == 1 && M->layers_tex && arc__textures[M->layers_tex].used && arc__textures[M->layers_tex].layers > 0) ? &arc__textures[M->layers_tex] : NULL;   /* 0.9.9 */
    if (!alb && M && M->layers_tex && arc__textures[M->layers_tex].used && arc__textures[M->layers_tex].layers > 0 && C.tex) {   /* 0.9.6 splat */
        const arc__tex_rec *A = &arc__textures[M->layers_tex]; C.m3 = M->mat3; C.nsl = arc_mini(A->layers, 4);
        for (int i = 0; i < C.nsl; i++) { C.sl[i] = &arc__textures[A->layer_id[i]]; if (!C.sl[i]->used || !C.sl[i]->rgba) C.nsl = 0; }
    }
    C.rt = (M && M->reflect > 0 && P->refl_tex && P->refl[0] > 0 && arc__textures[P->refl_tex].used) ? &arc__textures[P->refl_tex] : NULL; C.ramt = M ? M->reflect : 0;
    C.px = C.py = 0;
    C.pt = (mb && mb->paint_tex && mb->paint_tex < ARC__MAX_TEXTURES && arc__textures[mb->paint_tex].used) ? &arc__textures[mb->paint_tex] : NULL;
    arc__unpack_rgb(mb ? mb->tint2 : 0, C.pt2);
    arc__unpack_rgb(mb ? mb->tint3 & 0xFFFFFF : 0, C.pt3); C.pt3on = mb && (mb->tint3 >> 24);
    {   /* 0.10.15 the batch's glow scheme */
        const arc__glow *gw = (mb && mb->glow > 0 && mb->glow <= f->glow_count) ? &f->glows[mb->glow - 1] : NULL;
        C.gt = (gw && gw->tex < ARC__MAX_TEXTURES && arc__textures[gw->tex].used) ? &arc__textures[gw->tex] : NULL;
        if (C.gt) memcpy(C.gc, gw->c, sizeof C.gc);
    }
    C.pat = (mb && mb->pat > 0 && mb->pat <= f->pat_count) ? &f->pats[mb->pat - 1] : NULL; C.paxis = 2;   /* 0.10.1 */
    S.na = C.pat ? A_COUNT : A_BASE;
    const arc__shad *sd = mb && mb->shd > 0 && mb->shd <= f->shad_count ? &f->shads[mb->shd - 1] : NULL; arc__shader_rec *sh = sd ? arc__sh_get(sd->shader) : NULL;   /* 0.10.52 */
    if (sh) { arc__sh_bind(sh, sd->args, P, soft_sh_tex); C.dt = C.mk = NULL; }
    C.sh = sh && sh->has_surface ? sh : NULL;
    if (vcount > tmp_cap) { tmp_cap = vcount; tmp = (v3 *)realloc(tmp, sizeof(v3) * (size_t)tmp_cap); }
    for (int k = 0; k < count; k++) {
        const arc__instance *in = mb ? &base[k] : &ident;
        arc__instance tinted;
        if (btm) { tinted = *in; tinted.tint[0] *= bt[0]; tinted.tint[1] *= bt[1]; tinted.tint[2] *= bt[2]; in = &tinted; }
        if (mb && mb->flip == 2) {   /* 0.10.30 a resident range mixing mirrored copies: this copy's own winding */
            const float *a = in->model;
            float det = a[0] * (a[5] * a[10] - a[6] * a[9]) - a[4] * (a[1] * a[10] - a[2] * a[9]) + a[8] * (a[1] * a[6] - a[2] * a[5]);
            C.flipw = (det < 0) ^ (P->mirror != 0);
            if (!C.cut && !(M && M->double_sided)) C.mode = C.flipw ? 2 : 0;
        }
        if (alb) {   /* 0.9.9 the colour from this instance's layer of the mesh's texture array */
            int L = arc_clampi(arc__ext_layer(in->extra), 0, alb->layers - 1); const arc__tex_rec *lt = &arc__textures[alb->layer_id[L]];
            C.tex = lt->used && lt->rgba ? lt : NULL;
        }
        C.in = in; C.soft = (P->soft && in->fx[1] < 0 && in->fx[0] <= 0) ? -in->fx[1] : 0;
        arc_m4 model; memcpy(model.m, in->model, sizeof model.m);
        arc_m4 mvp = arc_m4_mul(P->view_proj, model);
        int bone0 = (M && M->skin && in->extra[1] > 0.5f) ? (int)in->extra[0] : -1;
        for (int i = 0; i < vcount; i++) {
            const arc_vertex *v = &verts[i];
            arc_v3 p = arc_v3_make(v->px, v->py, v->pz), nn = arc_v3_make(v->nx, v->ny, v->nz);
            if (bone0 >= 0) {                  /* linear blend skinning, as in the GPU shaders */
                const uint8_t *sk = M->skin + (size_t)i * 8; float m[12] = { 0 };
                for (int j = 0; j < 4; j++) {
                    if (!sk[4 + j]) continue;
                    int bi = bone0 + sk[j]; if (bi >= f->bone_count) continue;
                    const float *B = f->bones + (size_t)bi * 12; float w = sk[4 + j] / 255.0f;
                    for (int q = 0; q < 12; q++) m[q] += B[q] * w;
                }
                arc_v3 sp = arc_v3_make(m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]);
                arc_v3 sn = arc_v3_make(m[0] * nn.x + m[1] * nn.y + m[2] * nn.z, m[4] * nn.x + m[5] * nn.y + m[6] * nn.z, m[8] * nn.x + m[9] * nn.y + m[10] * nn.z);
                p = sp; nn = sn;
            }
            arc_v4 c = arc_m4_mul_v4(mvp, (arc_v4){ p.x, p.y, p.z, 1 });
            arc_v3 wp = arc_m4_mul_point(model, p);
            arc_v3 n = arc_v3_norm(arc_v3_make(model.m[0] * nn.x + model.m[4] * nn.y + model.m[8] * nn.z,
                                               model.m[1] * nn.x + model.m[5] * nn.y + model.m[9] * nn.z,
                                               model.m[2] * nn.x + model.m[6] * nn.y + model.m[10] * nn.z));
            if (in->extra[1] > 0 && in->extra[1] < 0.5f) { wp = arc__sway(P->wds, wp, in->model, p.y, in->extra[0], in->extra[1], (float)(v->color >> 24) / 255.0f); c = arc_m4_mul_v4(P->view_proj, (arc_v4){ wp.x, wp.y, wp.z, 1 }); }   /* 0.10.78 */
            if (sh && sh->has_vertex) {   /* 0.10.52 */
                soft_sh_vertex(sh, v, in, p, &wp, &n); c = arc_m4_mul_v4(P->view_proj, (arc_v4){ wp.x, wp.y, wp.z, 1 }); n = arc_v3_norm(n);
            }
            if (in->fx[3] > 0) {   /* outline hull: out along the normal bent away from the model's origin (hard-edged meshes open up too) */
                arc_v3 cd = arc_v3_sub(wp, arc_v3_make(model.m[12], model.m[13], model.m[14])); float cl = arc_v3_len(cd);
                arc_v3 dir = cl > 1e-6f ? arc_v3_add(n, arc_v3_scale(cd, 1.0f / cl)) : n; float dl = arc_v3_len(dir);
                dir = dl > 1e-4f ? arc_v3_scale(dir, 1.0f / dl) : n;
                wp = arc_v3_madd(wp, dir, in->fx[3]); c = arc_m4_mul_v4(P->view_proj, (arc_v4){ wp.x, wp.y, wp.z, 1 });
            }
            v3 *o = &tmp[i]; o->x = c.x; o->y = c.y; o->z = c.z; o->w = c.w;
            o->at[A_WX] = wp.x; o->at[A_WY] = wp.y; o->at[A_WZ] = wp.z; o->at[A_NX] = n.x; o->at[A_NY] = n.y; o->at[A_NZ] = n.z;
            o->at[A_R] = (v->color & 0xFF) / 255.0f; o->at[A_G] = ((v->color >> 8) & 0xFF) / 255.0f; o->at[A_B] = ((v->color >> 16) & 0xFF) / 255.0f; o->at[A_A] = (v->color >> 24) / 255.0f;
            if (in->uvx[0] != 0 || in->uvx[1] != 0 || in->uvx[2] != 0 || in->uvx[3] != 0) {   /* 0.8.4 per-draw uv transform */
                o->at[A_U] = (1.0f + in->uvx[0]) * v->u + in->uvx[1] * v->v + in->fx[4]; o->at[A_V] = in->uvx[2] * v->u + (1.0f + in->uvx[3]) * v->v + in->fx[5];
            } else { o->at[A_U] = v->u + in->fx[4]; o->at[A_V] = v->v + in->fx[5]; }
            o->at[A_OX] = p.x; o->at[A_OY] = p.y; o->at[A_OZ] = p.z;
            if (C.pat) {   /* 0.10.1 the bind pose, and whether the vertex's strongest joint is in the part mask */
                o->at[A_BX] = v->px; o->at[A_BY] = v->py; o->at[A_BZ] = v->pz;
                float pm = C.pat->p[3][3];
                if (bone0 >= 0) { const uint8_t *sk = M->skin + (size_t)i * 8; int j = 0; for (int q = 1; q < 4; q++) if (sk[4 + q] > sk[4 + j]) j = q; pm = C.pat->jm[sk[j] & 127]; }
                o->at[A_PM] = pm;
            }
        }
        for (int t = 0; t + 2 < icount; t += 3) {
            const v3 *a = &tmp[idx ? idx[t] : (uint32_t)t], *bb = &tmp[idx ? idx[t + 1] : (uint32_t)t + 1], *c = &tmp[idx ? idx[t + 2] : (uint32_t)t + 2];
            if (C.pat) {   /* 0.10.1 the face's axis in the bind pose (CHECKER, DOTS), as the GPU's derivative cross product */
                float e1[3], e2[3];
                for (int q = 0; q < 3; q++) { e1[q] = bb->at[A_BX + q] - a->at[A_BX + q]; e2[q] = c->at[A_BX + q] - a->at[A_BX + q]; }
                float nx = fabsf(e1[1] * e2[2] - e1[2] * e2[1]), ny = fabsf(e1[2] * e2[0] - e1[0] * e2[2]), nz = fabsf(e1[0] * e2[1] - e1[1] * e2[0]);
                C.paxis = (nx >= ny && nx >= nz) ? 0 : (ny >= nz ? 1 : 2);
            }
            bool dw = C.dt && C.m2[ARC__MAT2_DSCALE] > 0, bw = C.m2 && C.m2[ARC__MAT2_BSCALE] > 0;
            if (dw || bw) {   /* 0.8.4 detail / 0.8.8 colour plane: the one the face normal points along most */
                float e1[3], e2[3];
                for (int q = 0; q < 3; q++) { e1[q] = bb->at[A_WX + q] - a->at[A_WX + q]; e2[q] = c->at[A_WX + q] - a->at[A_WX + q]; }
                float nx = fabsf(e1[1] * e2[2] - e1[2] * e2[1]), ny = fabsf(e1[2] * e2[0] - e1[0] * e2[2]), nz = fabsf(e1[0] * e2[1] - e1[1] * e2[0]);
                int pl = (ny >= nx && ny >= nz) ? 0 : (nx >= nz ? 1 : 2);
                if (dw) C.dplane = pl;
                if (bw) C.bplane = pl;
            }
            if (C.mt[0]) {                     /* normal map frame for this triangle: T = dP/du, B = -dP/dv (world) */
                float e1[3], e2[3], du1 = bb->at[A_U] - a->at[A_U], dv1 = bb->at[A_V] - a->at[A_V], du2 = c->at[A_U] - a->at[A_U], dv2 = c->at[A_V] - a->at[A_V];
                for (int q = 0; q < 3; q++) { e1[q] = bb->at[A_WX + q] - a->at[A_WX + q]; e2[q] = c->at[A_WX + q] - a->at[A_WX + q]; }
                float det = du1 * dv2 - du2 * dv1;
                C.tb = fabsf(det) > 1e-20f;
                if (C.tb) { float r = 1.0f / det; for (int q = 0; q < 3; q++) { C.T[q] = (dv2 * e1[q] - dv1 * e2[q]) * r; C.B[q] = -(du1 * e2[q] - du2 * e1[q]) * r; } }
            }
            if (a->w > 0 && bb->w > 0 && c->w > 0 && (C.zrev ? a->z <= a->w && bb->z <= bb->w && c->z <= c->w : a->z >= -a->w && bb->z >= -bb->w && c->z >= -c->w)) {
                v3 x = *a, y = *bb, z = *c; to_screen3(&x); to_screen3(&y); to_screen3(&z); raster3d(&x, &y, &z, &C);
            } else clip_raster3(*a, *bb, *c, &C);
        }
    }
}
static void draw_lines(const arc__frame_data *f, const arc__pass *P) {
    for (int i = P->line_first; i + 1 < P->line_first + P->line_count; i += 2) {
        const arc__line_vertex *a = &f->lines[i], *b = &f->lines[i + 1];
        arc_v4 ca = arc_m4_mul_v4(P->view_proj, (arc_v4){ a->x, a->y, a->z, 1 }), cb2 = arc_m4_mul_v4(P->view_proj, (arc_v4){ b->x, b->y, b->z, 1 });
        float da = P->zrev ? ca.w - ca.z : ca.z + ca.w, db = P->zrev ? cb2.w - cb2.z : cb2.z + cb2.w;   /* the near plane (reversed: z = w) */
        if (da < 0 && db < 0) continue;
        if (da < 0) { float t = da / (da - db); ca.x += (cb2.x - ca.x) * t; ca.y += (cb2.y - ca.y) * t; ca.z += (cb2.z - ca.z) * t; ca.w += (cb2.w - ca.w) * t; }
        if (db < 0) { float t = db / (db - da); cb2.x += (ca.x - cb2.x) * t; cb2.y += (ca.y - cb2.y) * t; cb2.z += (ca.z - cb2.z) * t; cb2.w += (ca.w - cb2.w) * t; }
        float x0 = (ca.x / ca.w * 0.5f + 0.5f) * (float)S.cw, y0 = (0.5f - ca.y / ca.w * 0.5f) * (float)S.ch, z0 = ca.z / ca.w;
        float x1 = (cb2.x / cb2.w * 0.5f + 0.5f) * (float)S.cw, y1 = (0.5f - cb2.y / cb2.w * 0.5f) * (float)S.ch, z1 = cb2.z / cb2.w;
        int steps = (int)arc_maxf(fabsf(x1 - x0), fabsf(y1 - y0)) + 1; if (steps > 8192) steps = 8192;
        for (int s2 = 0; s2 <= steps; s2++) {
            float t = (float)s2 / (float)steps; int x = (int)(x0 + (x1 - x0) * t), y = (int)(y0 + (y1 - y0) * t); float z = z0 + (z1 - z0) * t;
            if (x < 0 || y < 0 || x >= S.cw || y >= S.ch) continue;
            size_t k = (size_t)y * S.cw + x; if (P->zrev ? z < S.depth[k] - 0.5e-4f : z > S.depth[k] + 1e-4f) continue;   /* (the same slack: reversed depth = (1 - ndc) / 2) */
            float g = a->gain > 0 ? a->gain : 1.0f;   /* 0.10.11 glow */
            if (S.fcolor) { float *o = S.fcolor + k * 4; o[0] = (uint8_t)(a->color) / 255.0f * g; o[1] = (uint8_t)(a->color >> 8) / 255.0f * g; o[2] = (uint8_t)(a->color >> 16) / 255.0f * g; o[3] = 1; continue; }
            uint8_t *o = S.color + k * 4;
            if (g == 1.0f) { o[0] = (uint8_t)(a->color); o[1] = (uint8_t)(a->color >> 8); o[2] = (uint8_t)(a->color >> 16); }
            else for (int q = 0; q < 3; q++) { float vq = (float)(uint8_t)(a->color >> (8 * q)) * g; o[q] = (uint8_t)(vq > 255.0f ? 255.0f : vq); }
            o[3] = 255;
        }
    }
}
/* 0.10.11 thick lines: triangles with per-corner colour (alpha = coverage), depth tested (no write), blended over,
   colour times gain. Clipped against the near plane in clip space, then filled with edge functions. */
typedef struct { float x, y, z, w, c[4], g; } ltv;
static void ltri_fill(const arc__pass *P, ltv v[3]) {
    float X[3], Y[3], Z[3];
    for (int i = 0; i < 3; i++) { X[i] = (v[i].x / v[i].w * 0.5f + 0.5f) * (float)S.cw; Y[i] = (0.5f - v[i].y / v[i].w * 0.5f) * (float)S.ch; Z[i] = v[i].z / v[i].w; }
    float area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
    if (fabsf(area) < 1e-12f) return;
    int x0 = (int)floorf(arc_minf(X[0], arc_minf(X[1], X[2]))), x1 = (int)ceilf(arc_maxf(X[0], arc_maxf(X[1], X[2])));
    int y0 = (int)floorf(arc_minf(Y[0], arc_minf(Y[1], Y[2]))), y1 = (int)ceilf(arc_maxf(Y[0], arc_maxf(Y[1], Y[2])));
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > S.cw - 1) x1 = S.cw - 1;
    if (y1 > S.ch - 1) y1 = S.ch - 1;
    float inv = 1.0f / area;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        float px = (float)x + 0.5f, py = (float)y + 0.5f;
        float b0 = ((X[1] - px) * (Y[2] - py) - (X[2] - px) * (Y[1] - py)) * inv;
        float b1 = ((X[2] - px) * (Y[0] - py) - (X[0] - px) * (Y[2] - py)) * inv;
        float b2 = 1.0f - b0 - b1;
        if (b0 < 0 || b1 < 0 || b2 < 0) continue;
        float z = b0 * Z[0] + b1 * Z[1] + b2 * Z[2];
        size_t k = (size_t)y * S.cw + x; if (P->zrev ? z < S.depth[k] - 0.5e-4f : z > S.depth[k] + 1e-4f) continue;
        float a = b0 * v[0].c[3] + b1 * v[1].c[3] + b2 * v[2].c[3], g = b0 * v[0].g + b1 * v[1].g + b2 * v[2].g;
        if (a <= 0.0f) continue;
        float rgb[3]; for (int q = 0; q < 3; q++) rgb[q] = (b0 * v[0].c[q] + b1 * v[1].c[q] + b2 * v[2].c[q]) * g;
        if (S.fcolor) { float *o = S.fcolor + k * 4; for (int q = 0; q < 3; q++) o[q] = o[q] * (1.0f - a) + rgb[q] * a; o[3] = o[3] * (1.0f - a) + a; continue; }
        uint8_t *o = S.color + k * 4;
        for (int q = 0; q < 3; q++) {   /* (an 8-bit target clamps the colour before blending, as GPUs do) */
            float vq = (float)o[q] * (1.0f - a) + arc_minf(rgb[q], 1.0f) * 255.0f * a; o[q] = (uint8_t)(vq > 255.0f ? 255.0f : vq + 0.5f);
        }
        o[3] = 255;
    }
}
static void draw_ltris(const arc__frame_data *f, const arc__pass *P) {
    for (int i = P->ltri_first; i + 2 < P->ltri_first + P->ltri_count; i += 3) {
        ltv in[3], poly[4]; int n = 0;
        for (int k = 0; k < 3; k++) {
            const arc__line_vertex *s0 = &f->ltris[i + k];
            arc_v4 c = arc_m4_mul_v4(P->view_proj, (arc_v4){ s0->x, s0->y, s0->z, 1 });
            in[k].x = c.x; in[k].y = c.y; in[k].z = c.z; in[k].w = c.w; in[k].g = s0->gain > 0 ? s0->gain : 1.0f;
            for (int q = 0; q < 4; q++) in[k].c[q] = (float)(uint8_t)(s0->color >> (8 * q)) / 255.0f;
        }
        for (int k = 0; k < 3; k++) {   /* keep the part in front of the near plane (reversed: z = w) */
            const ltv *A = &in[k], *B = &in[(k + 1) % 3];
            float da = P->zrev ? A->w - A->z : A->z + A->w, db = P->zrev ? B->w - B->z : B->z + B->w;
            if (da >= 0) poly[n++] = *A;
            if ((da >= 0) != (db >= 0) && n < 4) {
                float t = da / (da - db); ltv m;
                m.x = A->x + (B->x - A->x) * t; m.y = A->y + (B->y - A->y) * t; m.z = A->z + (B->z - A->z) * t; m.w = A->w + (B->w - A->w) * t;
                m.g = A->g + (B->g - A->g) * t; for (int q = 0; q < 4; q++) m.c[q] = A->c[q] + (B->c[q] - A->c[q]) * t;
                poly[n++] = m;
            }
        }
        for (int k = 1; k + 1 < n; k++) { ltv t3[3] = { poly[0], poly[k], poly[k + 1] }; if (t3[0].w > 0 && t3[1].w > 0 && t3[2].w > 0) ltri_fill(P, t3); }
    }
}
/* 0.10.37 water (see arc__pass.water): the reference for the GPU shaders, which follow it line for line */
static float wn_hash(int x, int y) {   /* integer hash -> 0..1 (the same bits in GLSL and HLSL) */
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return (float)(h & 0xFFFFu) / 65535.0f;
}
static float wn_noise(float x, float y) {   /* smooth value noise, 0..1 */
    float fx = floorf(x), fy = floorf(y), ax = x - fx, ay = y - fy; int ix = (int)fx, iy = (int)fy;
    ax = ax * ax * (3.0f - 2.0f * ax); ay = ay * ay * (3.0f - 2.0f * ay);
    float a = wn_hash(ix, iy), b = wn_hash(ix + 1, iy), c = wn_hash(ix, iy + 1), d = wn_hash(ix + 1, iy + 1);
    return (a + (b - a) * ax) + ((c + (d - c) * ax) - (a + (b - a) * ax)) * ay;
}
static float wn_height(float x, float z, float t, float sp, const float *k) {   /* two scrolling layers; k: w + 40 */
    return wn_noise(x + t * sp * k[0], z + t * sp * k[1]) * 0.6f + wn_noise(x * 2.3f + t * sp * k[2], z * 2.3f + t * sp * k[3]) * 0.4f;
}
/* 0.10.41 red of a tiling texture's mip level, bilinear by hand (the same texels on every renderer) */
static float wn_tile(const arc__tex_rec *t, int lv, float u, float v) {
    lv = arc_clampi(lv, 0, arc_maxi(t->levels, 1) - 1); const uint8_t *px = t->mip[lv] ? t->mip[lv] : t->rgba; int w = t->mip[lv] ? t->mw[lv] : t->w, h = t->mip[lv] ? t->mh[lv] : t->h;
    if (!px) return 0.5f;
    float gx = (u - floorf(u)) * (float)w - 0.5f, gy = (v - floorf(v)) * (float)h - 0.5f, bx = floorf(gx), by = floorf(gy), fx = gx - bx, fy = gy - by;
    int x0 = ((int)bx + w) % w, y0 = ((int)by + h) % h, x1 = (x0 + 1) % w, y1 = (y0 + 1) % h;
#define WT(x, y) ((float)px[((size_t)(y) * (size_t)w + (size_t)(x)) * 4] / 255.0f)
    float a = WT(x0, y0) + (WT(x1, y0) - WT(x0, y0)) * fx, b = WT(x0, y1) + (WT(x1, y1) - WT(x0, y1)) * fx; return a + (b - a) * fy;
#undef WT
}
static float wn_shore(const arc__tex_rec *t, float u, float v) {   /* the shore field at u, v 0..1 (texel centres at the ends) */
    const uint8_t *px = t->rgba; if (!px) return 1;
    float gx = u * (float)(t->w - 1), gy = v * (float)(t->h - 1), bx = floorf(gx), by = floorf(gy), fx = gx - bx, fy = gy - by;
    int x0 = arc_clampi((int)bx, 0, t->w - 1), y0 = arc_clampi((int)by, 0, t->h - 1), x1 = arc_mini(x0 + 1, t->w - 1), y1 = arc_mini(y0 + 1, t->h - 1);
#define WT(x, y) (((float)px[((size_t)(y) * (size_t)t->w + (size_t)(x)) * 4] * 256.0f + (float)px[((size_t)(y) * (size_t)t->w + (size_t)(x)) * 4 + 1]) / 65535.0f)
    float a = WT(x0, y0) + (WT(x1, y0) - WT(x0, y0)) * fx, b = WT(x0, y1) + (WT(x1, y1) - WT(x0, y1)) * fx; return a + (b - a) * fy;
#undef WT
}
static void wn_unproject(const arc__pass *P, float nx, float ny, float nz, float out[3]) {
    const float *m = P->ivp; float w = m[3] * nx + m[7] * ny + m[11] * nz + m[15]; if (fabsf(w) < 1e-12f) w = 1e-12f;
    out[0] = (m[0] * nx + m[4] * ny + m[8] * nz + m[12]) / w; out[1] = (m[1] * nx + m[5] * ny + m[9] * nz + m[13]) / w; out[2] = (m[2] * nx + m[6] * ny + m[10] * nz + m[14]) / w;
}
static float wsmooth(float a, float b, float x) { float t = arc_clampf((x - a) / (b - a), 0, 1); return t * t * (3.0f - 2.0f * t); }
/* one pixel: false where there is no water; else premultiplied rgb and alpha */
static bool water_in(const float *w, float x, float z) {   /* inside the surface's area */
    if (w[3] > 1.5f) { float dx = x - w[4], dz = z - w[5]; return dx * dx + dz * dz <= w[6] * w[6]; }   /* 0.10.40 circle */
    return w[3] < 0.5f || (x >= w[4] && x <= w[6] && z >= w[5] && z <= w[7]);
}
static bool water_px(const arc__pass *P, int si, int x, int y, float depth, float out[4]) {
    const float *w = P->wsurf[si].w; const uint32_t nmap = P->wsurf[si].nmap;
    float L = w[0], nx = ((float)x + 0.5f) / (float)S.cw * 2.0f - 1.0f, ny = 1.0f - ((float)y + 0.5f) / (float)S.ch * 2.0f;
    float O[3], M[3], Sp[3];
    wn_unproject(P, nx, ny, P->zrev ? 1.0f : -1.0f, O);   /* the near plane (ivp takes depth * 2 - 1 in both depth modes; reversed: depth 1) */
    wn_unproject(P, nx, ny, 0.0f, M);
    float D[3] = { M[0] - O[0], M[1] - O[1], M[2] - O[2] }, dl = sqrtf(D[0] * D[0] + D[1] * D[1] + D[2] * D[2]);
    if (dl < 1e-12f) return false;
    D[0] /= dl; D[1] /= dl; D[2] /= dl;
    float tp; bool sea = w[84] > 0; if (sea) { tp = arc__sea_hit(&P->wsurf[si], O, D); if (tp < 0) return false; } else { if (O[1] <= L || D[1] > -1e-5f) return false; tp = (L - O[1]) / D[1]; }
    float H[3] = { O[0] + D[0] * tp, sea ? O[1] + D[1] * tp : L, O[2] + D[2] * tp }, sl[4] = { 0, 0, 0, 0 };
    if (!water_in(w, H[0], H[2])) return false;
    for (int k = 0; k < P->water; k++) {   /* 0.10.40: another surface in front covers this one */
        const float *q = P->wsurf[k].w; if (k == si || D[1] > -1e-5f || O[1] <= q[0] || !(q[0] > L || (q[0] == L && k > si))) continue;
        float tq = (q[0] - O[1]) / D[1]; if (water_in(q, O[0] + D[0] * tq, O[2] + D[2] * tq)) return false;
    }
    bool scene = P->zrev ? depth > 0.0f : depth < 1.0f;
    float ts = 1e30f, dv = 1e30f;
    if (scene) {
        wn_unproject(P, nx, ny, P->zrev ? depth * 2.0f - 1.0f : depth, Sp);
        ts = (Sp[0] - O[0]) * D[0] + (Sp[1] - O[1]) * D[1] + (Sp[2] - O[2]) * D[2];
        if (ts <= tp) return false;
        dv = H[1] - Sp[1];
    }
    float dr = ts - tp, t = P->time;
    /* waves: normals from the noise's slope (or the game's normal map) */
    float s = w[20], sp = w[21], k = w[22], n[3];
    if (w[24] > 0 && nmap) {
        const arc__tex_rec *nt = &arc__textures[nmap]; float a[4], b[4];
        float u1 = H[0] * s * 0.5f + t * sp * w[44], v1 = H[2] * s * 0.5f + t * sp * w[45], u2 = H[0] * s * 0.37f + t * sp * w[46], v2 = H[2] * s * 0.37f + t * sp * w[47];
        sample_lod(nt, 0, u1 - floorf(u1), v1 - floorf(v1), a); sample_lod(nt, 0, u2 - floorf(u2), v2 - floorf(v2), b);
        n[0] = (a[0] + b[0] - 1.0f) * k * 2.0f; n[1] = 1.0f; n[2] = (a[1] + b[1] - 1.0f) * k * 2.0f;
    } else {
        float qx = H[0] * s, qz = H[2] * s, e = 0.15f;
        float hx = (wn_height(qx + e, qz, t, sp, w + 40) - wn_height(qx - e, qz, t, sp, w + 40)) / (2.0f * e);
        float hz = (wn_height(qx, qz + e, t, sp, w + 40) - wn_height(qx, qz - e, t, sp, w + 40)) / (2.0f * e);
        n[0] = -hx * k; n[1] = 1.0f; n[2] = -hz * k;
    }
    if (sea) { arc__sea_slope(&P->wsurf[si], H[0], H[2], tp * sqrtf(D[0] * D[0] + D[2] * D[2]), sl); n[0] -= sl[0]; n[2] -= sl[1]; }   /* 0.10.82 */
    float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); n[0] /= nl; n[1] /= nl; n[2] /= nl;
    float V[3] = { -D[0], -D[1], -D[2] };
    /* depth colour, lit */
    float kd = arc_clampf(dv / w[1], 0, 1), ndl = arc_maxf(n[0] * P->light_dir[0] + n[1] * P->light_dir[1] + n[2] * P->light_dir[2], 0.0f), col[3], fc[3];
    float ku = kd, dkd = 1.0f / w[1];   /* 0.10.41: ku = the place on the colour ramp (a mid colour at 0.5), dkd its slope per unit of depth */
    if (w[31] > 0) { float mk = w[31] / w[1]; if (kd < mk) { ku = kd / mk * 0.5f; dkd = 0.5f / w[31]; } else { ku = 0.5f + (kd - mk) / (1.0f - mk) * 0.5f; dkd = 0.5f / (w[1] - w[31]); } }
    if (w[27] > 0) { float q = ku * w[27], qi = floorf(q), sq = arc_clampf(w[39] * dkd * w[27], 0.001f, 1.0f); ku = arc_clampf((qi + wsmooth(1.0f - sq, 1.0f, q - qi)) / (w[27] - 1.0f), 0, 1); }
    for (int c = 0; c < 3; c++) {
        float b = w[31] > 0 ? (ku < 0.5f ? w[8 + c] + (w[28 + c] - w[8 + c]) * (ku * 2.0f) : w[28 + c] + (w[12 + c] - w[28 + c]) * (ku * 2.0f - 1.0f)) : w[8 + c] + (w[12 + c] - w[8 + c]) * ku;
        b += (w[8 + c] - b) * sl[2] * sl[2] * 0.45f;   /* light through the crests */
        col[c] = b * (P->ambient[c] + P->light_col[c] * ndl);
    }
    /* reflection: the mirror pass at this pixel, or the environment gradient along the reflected ray */
    float ndv = arc_maxf(n[0] * V[0] + n[1] * V[1] + n[2] * V[2], 0.0f), fr = 0.02f + 0.98f * pow5(1.0f - ndv), rc[4];
    float ry = D[1] - 2.0f * (D[0] * n[0] + D[1] * n[1] + D[2] * n[2]) * n[1];
    if (w[25] > 0 && P->refl_tex && arc__textures[P->refl_tex].used) {
        sample_lod(&arc__textures[P->refl_tex], 0, ((float)x + 0.5f) * P->refl[2] + 0.03f * n[0], ((float)y + 0.5f) * P->refl[3] + 0.03f * n[2], rc);
    } else {
        float tt = arc_clampf(ry, 0, 1);
        for (int c = 0; c < 3; c++) rc[c] = (P->env[4 + c] + (P->env[c] - P->env[4 + c]) * tt) * P->env[3];
    }
    float rw = arc_clampf(w[19] * (0.25f + 0.75f * fr), 0, 1);
    for (int c = 0; c < 3; c++) col[c] += (rc[c] - col[c]) * rw;
    /* sun glint */
    float hv[3] = { P->light_dir[0] + V[0], P->light_dir[1] + V[1], P->light_dir[2] + V[2] }, hl = sqrtf(hv[0] * hv[0] + hv[1] * hv[1] + hv[2] * hv[2]);
    float ndh = hl > 1e-6f ? arc_maxf((n[0] * hv[0] + n[1] * hv[1] + n[2] * hv[2]) / hl, 0.0f) : 0.0f, spec = powf(ndh, w[36]);
    if (w[37] > 0) { float q = spec * w[37], qi = floorf(q); spec = (qi + wsmooth(0.45f, 0.55f, q - qi)) / w[37]; }   /* 0.10.41 toon steps */
    spec *= w[35];
    if (w[38] > 0) {   /* 0.10.41 sparkles: points of two fine noises, on the wave tops, in a wide ring round the glint */
        float tw = wn_noise(H[0] * 7.0f + t * 0.9f, H[2] * 7.0f - t * 0.6f) * wn_noise(H[0] * 11.0f - t * 0.7f, H[2] * 11.0f + t * 1.1f);
        spec += wsmooth(0.62f, 0.72f, tw) * wsmooth(0.45f, 0.6f, wn_height(H[0] * s, H[2] * s, t, sp, w + 40)) * powf(ndh, 6.0f) * w[38] * 1.5f;
    }
    float lmax = arc_maxf(P->light_col[0], arc_maxf(P->light_col[1], P->light_col[2]));
    for (int c = 0; c < 3; c++) col[c] += (w[32] < 0 ? P->light_col[c] : w[32 + c] * lmax) * spec;
    /* how much of the floor shows through, and the caustics on it */
    float a = scene ? 1.0f - w[2] * (1.0f - kd) : 1.0f, caust = 0;
    if (scene && w[23] > 0) {
        float cx = Sp[0] * 1.3f + n[0] * 0.6f, cz = Sp[2] * 1.3f + n[2] * 0.6f;
        float cd = wn_noise(cx + t * 0.25f, cz - t * 0.2f) + wn_noise(cx * 1.4f - t * 0.2f, cz * 1.4f + t * 0.17f) - 1.0f, cv;
        if (w[64] > 0) {   /* out of focus with depth: the crease rounds off, the line widens, the peak drops */
            float bl = w[64] * arc_minf(kd * 2.0f, 1.0f), rd = 0.3f * bl;
            cv = powf(arc_maxf(1.0f - sqrtf(cd * cd + rd * rd), 1e-4f), 8.0f - 5.0f * bl);
        } else { cv = 1.0f - fabsf(cd); cv *= cv; cv *= cv; cv *= cv; }   /* ^8: thin bright lines */
        caust = w[23] * cv * (1.0f - kd) * (1.0f - a) * 0.9f;
    }
    /* foam where the surface meets things: ribbons broken by drifting noise, a crisp line at the contact */
    float dfo = arc_minf(dv, dr * 0.7f), edge = 1.0f - arc_clampf(dfo / w[11], 0, 1);
    float fn = wn_noise(H[0] * 1.7f + t * w[48] + n[0] * 0.8f, H[2] * 1.7f + t * w[49] + n[2] * 0.8f) * 0.65f + wn_noise(H[0] * 4.3f + t * w[50], H[2] * 4.3f + t * w[51]) * 0.35f;
    bool fmap = w[52] > 0 && P->wsurf[si].fmap; float pat = 0, cut = 1.0f - w[53];
    if (fmap) {   /* 0.10.41 the game's pattern: two copies drifting apart, at the mip level of the pixel's size on the water */
        const arc__tex_rec *ft = &arc__textures[P->wsurf[si].fmap]; float O2[3], M2[3], e2 = 0;
        wn_unproject(P, nx, ny + 2.0f / (float)S.ch, P->zrev ? 1.0f : -1.0f, O2); wn_unproject(P, nx, ny + 2.0f / (float)S.ch, 0.0f, M2);
        float l2 = 0; for (int c = 0; c < 3; c++) { M2[c] -= O2[c]; l2 += M2[c] * M2[c]; }
        l2 = sqrtf(l2); for (int c = 0; c < 3; c++) { float v = O2[c] - O[c] + (M2[c] / l2 - D[c]) * tp; e2 += v * v; }
        float tx = sqrtf(e2 / arc_maxf(-D[1], 1e-3f)) * w[52] * (float)ft->w; int lv = arc_clampi((int)floorf(log2f(arc_maxf(tx, 1.0f)) + 0.5f), 0, (int)w[54] - 1);
        pat = wn_tile(ft, lv, (H[0] + t * sp * w[48] * 2.0f) * w[52], (H[2] + t * sp * w[49] * 2.0f) * w[52]) * 0.6f
            + wn_tile(ft, lv, (H[0] * 0.73f + t * sp * w[50] * 2.0f) * w[52] + 0.37f, (H[2] * 0.73f + t * sp * w[51] * 2.0f) * w[52] + 0.61f) * 0.4f;
    }
    float foam = fmap ? arc_clampf((pat - 1.0f + edge * cut) * 6.0f, 0, 1) : arc_clampf((edge * edge * 1.3f + (fn - 0.5f) * 1.0f - 0.45f) * 5.0f, 0, 1);
    foam = arc_maxf(foam, wsmooth(0.85f, 1.0f, edge));
    if (sea) foam = arc_maxf(foam, arc_maxf(w[88] * wsmooth(0.5f, 0.85f, sl[2] + (fn - 0.5f) * 1.3f), wsmooth(0.62f, 0.95f, sl[3] + (fn - 0.5f) * 0.9f)));   /* whitecaps, breakers */
    if (w[55] > 0 && P->wsurf[si].shore) {   /* 0.10.41 lines rolling in: crests of the distance to the shore, thinner and fainter further out */
        float su = (H[0] - w[60]) * w[62], sv2 = (H[2] - w[61]) * w[63];
        if (su >= 0 && su <= 1 && sv2 >= 0 && sv2 <= 1) {
            float d = wn_shore(&arc__textures[P->wsurf[si].shore], su, sv2) * w[59], ff = 1.0f - arc_clampf(d / arc_minf(w[55] * w[56], w[59]), 0, 1);
            if (d > 0 && ff > 0) {
                float ph = (d + (fn - 0.5f) * w[56] * 0.5f + t * w[57]) / w[56], c = fabsf(ph - floorf(ph) - 0.5f) * 2.0f;
                float m = arc_clampf((1.0f - c / (w[58] * (0.4f + 0.6f * ff))) * 2.5f, 0, 1) * wsmooth(0.0f, 0.25f, ff);
                foam = arc_maxf(foam, fmap ? arc_clampf((pat - 1.0f + m * arc_minf(cut * 1.5f, 1.0f)) * 6.0f, 0, 1) : arc_clampf((m * 1.4f + (fn - 0.5f) * 1.2f - 0.6f) * 5.0f, 0, 1));
            }
        }
    }
    foam *= w[15];
    for (int c = 0; c < 3; c++) fc[c] = w[16 + c] * (P->ambient[c] + P->light_col[c] * 0.8f);
    for (int c = 0; c < 3; c++) col[c] += (fc[c] - col[c]) * foam;
    a = arc_maxf(a, foam);
    /* 0.10.40 fog of war, as on meshes */
    if (w[26] > 0 && P->wm[7] > 0.5f) {
        float m = wmask_m(P, H[0], H[2]);
        for (int c = 0; c < 3; c++) col[c] = P->wm[4 + c] + (col[c] - P->wm[4 + c]) * m;
        caust *= m;
    }
    /* fog by the distance from the eye */
    float fog = 0;
    if (P->fog[2] > 0) {
        float ex = H[0] - P->eye.x, ey = H[1] - P->eye.y, ez = H[2] - P->eye.z, dist = sqrtf(ex * ex + ey * ey + ez * ez);
        if (P->fog[3] > 0) { float kk = P->fog[3] * dist; fog = 1.0f - expf(-kk * kk); } else fog = arc_clampf((dist - P->fog[0]) * P->fog[1], 0, 1);
    }
    for (int c = 0; c < 3; c++) { col[c] += (P->fog_col[c] - col[c]) * fog; out[c] = col[c] * a + caust * P->light_col[c] * (1.0f - fog); }
    out[3] = a;
    return true;
}
static void water_pass(const arc__pass *P) {
    for (int si = 0; si < P->water; si++) for (int y = 0; y < S.ch; y++) for (int x = 0; x < S.cw; x++) {
        size_t i = (size_t)y * S.cw + x; float c[4];
        if (!water_px(P, si, x, y, S.depth[i], c)) continue;
        if (S.fcolor) { float *o = S.fcolor + i * 4; for (int ch = 0; ch < 3; ch++) o[ch] = c[ch] + o[ch] * (1.0f - c[3]); o[3] = c[3] + o[3] * (1.0f - c[3]); }
        else { uint8_t *o = S.color + i * 4; for (int ch = 0; ch < 3; ch++) o[ch] = to8(c[ch] + o[ch] / 255.0f * (1.0f - c[3])); o[3] = to8(c[3] + o[3] / 255.0f * (1.0f - c[3])); }
    }
}
/* ---- 0.10.54 haze: the reference for ARC__HAZE_SRC (arc_internal.h), which says what it does ---- */
static float hz_den(const float *hz, arc_v3 p) {
    float d = hz[0] * expf(-arc_maxf(p.y - hz[1], 0) * hz[2]);
    if (hz[14] > 0) { float x = p.x * hz[15] - hz[16], y = p.y * hz[15] - hz[17], z = p.z * hz[15] - hz[18];
        d *= arc_maxf(1 + (dn_value(x, y, z) * 1.3f + dn_value(x * 2.7f + 11, y * 2.7f + 11, z * 2.7f + 11) * 0.7f - 1) * 1.8f * hz[14], 0); }
    return d;
}
static float hz_ph(float g, float c) { float k = 1 + g * g - 2 * g * c; return (1 - g * g) / (k * sqrtf(k)); }
static float hz_sun(const arc__pass *P, arc_v3 p) {
    if (P->shadow[0] <= 0 || !S.smap) return 1;
    float sc = P->shadow_n > 1 ? 0.5f : 1.0f, mg = 1.5f * P->shadow[3] / sc;
    for (int i = 0; i < (P->shadow_n > 0 ? P->shadow_n : 1); i++) {
        const float *m = P->shadow_cvp + i * 16; float x = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], y = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13], z = m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14];
        float u = x * 0.5f + 0.5f, v = y * 0.5f + 0.5f, d = z * 0.5f + 0.5f;
        if (arc_minf(arc_minf(u, 1 - u), arc_minf(v, 1 - v)) <= mg || d >= 1) continue;
        return 1 - P->shadow[0] * (1 - shadow_cmp(P->shadow_cp[i * 4 + 2] + u * sc, P->shadow_cp[i * 4 + 3] + v * sc, d - P->shadow_cp[i * 4]));
    }
    return 1;
}
static float hz_lsh(const float *L8, arc_v3 p) {   /* lsh_vis with one look */
    arc_v3 d = arc_v3_make(p.x - L8[0], p.y - L8[1], p.z - L8[2]), F, up; int face = 0; bool spot = L8[7] > -0.25f;
    if (spot) { F = arc_v3_make(L8[8], L8[9], L8[10]); up = fabsf(F.y) < 0.99f ? arc_v3_make(0, 1, 0) : arc_v3_make(1, 0, 0); }
    else { float ax = fabsf(d.x), ay = fabsf(d.y), az = fabsf(d.z);
        if (ax >= ay && ax >= az) { face = d.x >= 0 ? 0 : 1; F = arc_v3_make(d.x >= 0 ? 1.0f : -1.0f, 0, 0); up = arc_v3_make(0, 1, 0); }
        else if (ay >= az) { face = d.y >= 0 ? 2 : 3; F = arc_v3_make(0, d.y >= 0 ? 1.0f : -1.0f, 0); up = arc_v3_make(0, 0, 1); }
        else { face = d.z >= 0 ? 4 : 5; F = arc_v3_make(0, 0, d.z >= 0 ? 1.0f : -1.0f); up = arc_v3_make(0, 1, 0); } }
    arc_v3 Rt = arc_v3_norm(arc_v3_cross(F, up)), U = arc_v3_cross(Rt, F); float zn = L8[13], t = L8[14], tx = L8[15], z = arc_v3_dot(d, F);
    if (z <= zn) return 1;
    float u = arc_v3_dot(d, Rt) / (z * t) * 0.5f + 0.5f, v = arc_v3_dot(d, U) / (z * t) * 0.5f + 0.5f;
    if (spot && (u < 0 || u > 1 || v < 0 || v > 1)) return 1;
    float zf = 1.0f / sqrtf(fabsf(L8[3])), zr = arc_maxf(z - 2 * t * z * tx, zn), ref = zf / (zf - zn) * (1 - zn / zr);
    u = arc_clampf(u, 1.5f * tx, 1 - 1.5f * tx); v = arc_clampf(v, 1.5f * tx, 1 - 1.5f * tx);
    return lsh_cmp(((float)face + u) / 6.0f, (L8[12] + v) / 4.0f, ref);
}
static void hz_lamp(const arc__pass *P, const float *L8, arc_v3 p, arc_v3 D, float out[3]) {
    arc_v3 Lv = arc_v3_make(L8[0] - p.x, L8[1] - p.y, L8[2] - p.z); float d2 = arc_v3_dot(Lv, Lv), x = d2 * fabsf(L8[3]), q = arc_clampf(1 - (L8[3] < 0 ? x * x : x), 0, 1);
    if (q <= 0) return;
    arc_v3 L = arc_v3_scale(Lv, 1.0f / sqrtf(arc_maxf(d2, 1e-12f))); float t = arc_clampf((-(L.x * L8[8] + L.y * L8[9] + L.z * L8[10]) - L8[11]) / (L8[7] - L8[11]), 0, 1);
    float w = q * q * t * t * (3 - 2 * t); if (L8[3] < 0) w /= d2 + 0.25f;
    if (w > 0 && L8[12] >= 0 && (int)L8[12] < P->lsh_n && P->mb_count && S.lmap) w *= hz_lsh(L8, p);
    w *= hz_ph(P->hz[12], arc_v3_dot(D, L)) * P->hz[11]; for (int k = 0; k < 3; k++) out[k] += L8[4 + k] * w;
}
static arc_v3 hz_unp(const float *m, float x, float y, float z) {
    float w = m[3] * x + m[7] * y + m[11] * z + m[15]; if (fabsf(w) < 1e-12f) w = 1e-12f;
    return arc_v3_make((m[0] * x + m[4] * y + m[8] * z + m[12]) / w, (m[1] * x + m[5] * y + m[9] * z + m[13]) / w, (m[2] * x + m[6] * y + m[10] * z + m[14]) / w);
}
static float hz_ndc(const arc__pass *P, float dep) { return P->zrev ? dep * 2 - 1 : dep; }   /* this renderer's depth is clip z / w */
static float hz_lin(const arc__pass *P, float dep) { const float *hz = P->hz; float z = hz_ndc(P, dep); return hz[22] > 0.5f ? arc_minf(1.0f / arc_maxf(hz[20] * z + hz[21], 1e-9f), hz[3]) : z * hz[23]; }
static void hz_march(const arc__frame_data *f, const arc__pass *P, int hx, int hy, float o[4]) {
    const float *hz = P->hz; int fx = arc_mini(hx * 2, S.cw - 1), fy = arc_mini(hy * 2, S.ch - 1); float nx = ((float)fx + 0.5f) / (float)S.cw * 2 - 1, ny = 1 - ((float)fy + 0.5f) / (float)S.ch * 2;
    float dep = S.depth[(size_t)fy * S.cw + fx]; bool scene = P->zrev ? dep > 0 : dep < 1;
    arc_v3 O = hz_unp(P->ivp, nx, ny, P->zrev ? 1.0f : -1.0f), D = arc_v3_norm(arc_v3_sub(hz_unp(P->ivp, nx, ny, 0), O)); float len = hz[3];
    if (scene) len = arc_minf(len, arc_maxf(arc_v3_dot(arc_v3_sub(hz_unp(P->ivp, nx, ny, hz_ndc(P, dep)), O), D), 0));
    int xy = hx ^ hy, N = (int)hz[13]; float off = ((float)((xy & 1) * 8 + (hy & 1) * 4 + (xy & 2) + ((hy & 2) >> 1)) + 0.5f) / 16.0f, ds = len / (float)N, T = 1, sm[3] = { 0, 0, 0 }, W[64];
    float sp = hz[7] * hz_ph(hz[12], D.x * P->light_dir[0] + D.y * P->light_dir[1] + D.z * P->light_dir[2]); const uint8_t *idx = NULL; int cnt = 0;
    if (P->nlights > 0 && P->lt_tiles >= 0 && f->lights && f->light_tiles && hz[11] > 0) {
        int tx = arc_clampi((int)floorf((nx * 0.5f + 0.5f) * ARC__LT_TX), 0, ARC__LT_TX - 1), ty = arc_clampi((int)floorf((ny * 0.5f + 0.5f) * ARC__LT_TY), 0, ARC__LT_TY - 1);
        uint32_t e = f->light_tiles[P->lt_tiles + ty * ARC__LT_TX + tx]; idx = f->light_index + P->lt_idx + (e >> 8); cnt = (int)(e & 255u);
    }
    for (int k = 0; k < N; k++) {
        arc_v3 p = arc_v3_madd(O, D, ((float)k + off) * ds); float tr = expf(-hz_den(hz, p) * ds), L[3] = { hz[8], hz[9], hz[10] };
        if (hz[7] > 0) { float v = sp * hz_sun(P, p); for (int i = 0; i < 3; i++) L[i] += P->mlight[i] * v; }
        W[k] = T * (1 - tr); for (int i = 0; i < 3; i++) sm[i] += W[k] * L[i];
        T *= tr;
    }
    for (int j = 0; j < cnt; j++) {   /* 0.10.72: a lamp at a time, only the steps inside its reach */
        const float *q = f->lights + (size_t)idx[j] * ARC__LT_FLOATS; arc_v3 to = arc_v3_make(q[0] - O.x, q[1] - O.y, q[2] - O.z); float mid = arc_v3_dot(to, D), h = 1.0f / fabsf(q[3]) - (arc_v3_dot(to, to) - mid * mid);
        if (h <= 0) continue;
        h = sqrtf(h); float di = arc_maxf(ds, 1e-9f); int k1 = (int)arc_minf(floorf((mid + h) / di - off), (float)(N - 1)), k0 = (int)arc_clampf(ceilf((mid - h) / di - off), 0, 64);
        for (int k = k0; k <= k1; k++) { float L[3] = { 0, 0, 0 }; hz_lamp(P, q, arc_v3_madd(O, D, ((float)k + off) * ds), D, L); for (int i = 0; i < 3; i++) sm[i] += W[k] * L[i]; }
    }
    for (int i = 0; i < 3; i++) o[i] = sm[i] * hz[4 + i];
    o[3] = T;
}
static void haze_pass_soft(const arc__frame_data *f, const arc__pass *P) {
    static float *half; static int cap; int hw = (S.cw + 1) / 2, hh = (S.ch + 1) / 2; const float *hz = P->hz;
    if (hw * hh > cap) { free(half); cap = hw * hh; half = (float *)arc__xalloc(sizeof(float) * 4 * (size_t)cap); }
    for (int y = 0; y < hh; y++) for (int x = 0; x < hw; x++) hz_march(f, P, x, y, half + ((size_t)y * hw + x) * 4);
    for (int y = 0; y < S.ch; y++) for (int x = 0; x < S.cw; x++) {
        size_t at = (size_t)y * S.cw + x; float l0 = hz_lin(P, S.depth[at]), tol = hz[22] > 0.5f ? 0.1f * l0 + 0.1f : 1.0f, sum[4] = { 0, 0, 0, 0 }, ws = 0; int bx = x / 2, by = y / 2; float ox = (float)(x & 1), oy = (float)(y & 1);
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) {
            int qx = arc_clampi(bx + i, 0, hw - 1), qy = arc_clampi(by + j, 0, hh - 1), ex = arc_mini(qx * 2, S.cw - 1), ey = arc_mini(qy * 2, S.ch - 1);
            float w = arc_maxf(1 - fabsf(hz_lin(P, S.depth[(size_t)ey * S.cw + ex]) - l0) / tol, 0) + 1e-4f; const float *q = half + ((size_t)qy * hw + qx) * 4;
            w *= (i == -2 ? 0.75f - 0.5f * ox : i == 2 ? 0.25f + 0.5f * ox : 1.0f) * (j == -2 ? 0.75f - 0.5f * oy : j == 2 ? 0.25f + 0.5f * oy : 1.0f);
            for (int c = 0; c < 4; c++) sum[c] += q[c] * w;
            ws += w;
        }
        float al = arc_clampf(1 - sum[3] / ws, 0, 1), c[3];
        for (int i = 0; i < 3; i++) { c[i] = arc_maxf(sum[i] / ws, 0); if (hz[19] > 0.5f && al > 1e-5f) c[i] = arc__from_linear(c[i] / al) * al; }
        if (S.fcolor) { float *o = S.fcolor + at * 4; for (int i = 0; i < 3; i++) o[i] = c[i] + o[i] * (1 - al); o[3] = (S.share ? 0 : al) + o[3] * (1 - al); }
        else { uint8_t *o = S.color + at * 4; for (int i = 0; i < 3; i++) o[i] = to8(c[i] + o[i] / 255.0f * (1 - al)); o[3] = to8(al + o[3] / 255.0f * (1 - al)); }
    }
}
/* order inside a pass: background and solid meshes, immediate triangles, lines, then see-through/additive meshes
   (back to front) and the overlay layer; each batch brings its own blend and depth state */
static void draw_3d(const arc__frame_data *f, const arc__pass *P) {
    for (int b = P->mb_first; b < P->mb_first + P->mb_count; b++) draw_batch(f, P, &f->mesh_batches[b], f->mesh_batches[b].blend);
    if (P->imm_count) draw_batch(f, P, NULL, ARC__MB_OPAQUE);
    draw_lines(f, P);
    if (P->ltri_count) draw_ltris(f, P);   /* 0.10.11 */
    if (P->water) water_pass(P);           /* 0.10.37 */
    if (P->haze) haze_pass_soft(f, P);     /* 0.10.54 */
    for (int b = P->mb_first + P->mb_count; b < P->mb_first + P->mb_count + P->tb_count; b++) draw_batch(f, P, &f->mesh_batches[b], f->mesh_batches[b].blend);
}

static void draw_2d(const arc__frame_data *f, const arc__pass *P) {
    for (int bi = P->b2_first; bi < P->b2_first + P->b2_count; bi++) {
        const arc__batch2d *bt = &f->batches2d[bi]; const arc__tex_rec *tex = &arc__textures[bt->texture];
        S.sdf2d = bt->sdf;
        S.blend = bt->blend; S.clip = bt->clip != 0; S.x0 = bt->cx; S.y0 = bt->cy; S.x1 = bt->cx + bt->cw; S.y1 = bt->cy + bt->ch;
        for (int i = bt->first; i + 2 < bt->first + bt->count; i += 3) {
            sv v[3];
            for (int k = 0; k < 3; k++) {
                const arc__vert2d *q = &f->verts2d[i + k];
                v[k].x = q->x; v[k].y = q->y; v[k].z = 0; v[k].w = 1; v[k].u = q->u; v[k].v = q->v;
                v[k].r = (q->color & 0xFF) / 255.0f; v[k].g = ((q->color >> 8) & 0xFF) / 255.0f; v[k].b = ((q->color >> 16) & 0xFF) / 255.0f; v[k].a = (q->color >> 24) / 255.0f;
            }
            raster2d(&v[0], &v[1], &v[2], tex);
        }
    }
}

/* ---- shadow map: the pass's solid meshes seen from the light, depth only ---- */
static const arc__tex_rec *g_lsh_tex;
static void shadow_tri(const float *a, const float *b, const float *c, const arc__tex_rec *tex) {   /* x, y in pixels, depth, u, v */
    float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    if (fabsf(area) < 1e-12f) return;
    if (area > 0) { const float *t = b; b = c; c = t; area = -area; }
    int minx = arc_maxi((int)floorf(arc_minf(a[0], arc_minf(b[0], c[0]))), S.sx0), maxx = arc_mini((int)ceilf(arc_maxf(a[0], arc_maxf(b[0], c[0]))), S.sx0 + S.scn - 1);
    int miny = arc_maxi((int)floorf(arc_minf(a[1], arc_minf(b[1], c[1]))), S.sy0), maxy = arc_mini((int)ceilf(arc_maxf(a[1], arc_maxf(b[1], c[1]))), S.sy0 + S.scn - 1);
    float inv = 1.0f / area;
    bool cut = tex && tex->rgba;
    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        for (int x = minx; x <= maxx; x++) {
            float px = (float)x + 0.5f;
            float e0 = (c[0] - b[0]) * (py - b[1]) - (c[1] - b[1]) * (px - b[0]);
            float e1 = (a[0] - c[0]) * (py - c[1]) - (a[1] - c[1]) * (px - c[0]);
            float e2 = (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
            if (e0 > 0 || e1 > 0 || e2 > 0) continue;
            float w0 = e0 * inv, w1 = e1 * inv, w2 = 1.0f - w0 - w1;
            float z = w0 * a[2] + w1 * b[2] + w2 * c[2];
            float *d = &S.smap[(size_t)y * S.sstride + x];
            if (z >= *d || z < 0) continue;
            if (cut) { float t[4]; sample_lod(tex, 0, w0 * a[3] + w1 * b[3] + w2 * c[3], w0 * a[4] + w1 * b[4] + w2 * c[4], t); if (t[3] < 0.5f) continue; }
            if (S.sdis > 0 && dissolve_noise(w0 * a[5] + w1 * b[5] + w2 * c[5], w0 * a[6] + w1 * b[6] + w2 * c[6], w0 * a[7] + w1 * b[7] + w2 * c[7]) < S.sdis) continue;
            *d = z;
        }
    }
}
static void shadow_cascade(const arc__frame_data *f, const arc__pass *P, int ci, int n);
static void shadow_pass(const arc__frame_data *f, const arc__pass *P) {
    int res = P->shadow_res, n = P->shadow_n > 1 ? res * 2 : res;
    if (S.sres != n) { free(S.smap); S.smap = (float *)arc__xalloc(sizeof(float) * (size_t)n * n); S.sres = n; }
    for (size_t i = 0, k = (size_t)n * n; i < k; i++) S.smap[i] = 1.0f;
    S.sstride = n;
    for (int ci = 0; ci < P->shadow_n; ci++) shadow_cascade(f, P, ci, res);
}
static void shadow_cascade(const arc__frame_data *f, const arc__pass *P, int ci, int n) {   /* n: the cascade's size */
    static float *tv = NULL; static int tv_cap = 0;
    arc_m4 svp; memcpy(svp.m, P->shadow_n > 1 ? P->shadow_cvp + ci * 16 : P->shadow_vp, sizeof svp.m);
    S.sx0 = (int)(P->shadow_cp[ci * 4 + 2] * (float)S.sres + 0.5f); S.sy0 = (int)(P->shadow_cp[ci * 4 + 3] * (float)S.sres + 0.5f); S.scn = n;
    if (P->shadow_n <= 1) S.sx0 = S.sy0 = 0;
    for (int bi = arc__shadow_first(P, ci); bi < arc__shadow_end(P, ci); bi++) {
        const arc__mesh_batch sb = arc__shadow_batch(f, P, bi), *mb = &sb; const arc__mesh_rec *M = &arc__meshes[mb->mesh];
        if (!M->used || M->no_shadow || !M->v || mb->blend || mb->depth) continue;
        const arc__tex_rec *tex = (M->texture && arc__textures[M->texture].used && !M->layers_tex) ? &arc__textures[M->texture] : NULL;   /* (0.9.6 a splat map is no cut-out) */
        if (M->vcount > tv_cap) { tv_cap = M->vcount; tv = (float *)realloc(tv, sizeof(float) * 8 * (size_t)tv_cap); }
        const arc__instance *base = soft_batch_base(f, mb); if (!base) continue;
        arc__shader_rec *sh = soft_sh_moves(f, P, mb);   /* 0.10.52 */
        for (int k = 0; k < mb->count; k++) {
            const arc__instance *in = &base[k];
            if (arc__ext_unlit(in->extra) || in->fx[3] > 0) continue;
            arc_m4 model; memcpy(model.m, in->model, sizeof model.m);
            arc_m4 mvp = arc_m4_mul(svp, model);
            S.sdis = in->fx[0];
            int bone0 = (M->skin && in->extra[1] > 0.5f) ? (int)in->extra[0] : -1;
            for (int i = 0; i < M->vcount; i++) {
                const arc_vertex *v = &M->v[i]; arc_v3 p = arc_v3_make(v->px, v->py, v->pz), nn = arc_v3_make(v->nx, v->ny, v->nz);
                if (bone0 >= 0) {
                    const uint8_t *sk = M->skin + (size_t)i * 8; float m[12] = { 0 };
                    for (int j = 0; j < 4; j++) {
                        if (!sk[4 + j]) continue;
                        int b = bone0 + sk[j]; if (b >= f->bone_count) continue;
                        const float *B = f->bones + (size_t)b * 12; float w = sk[4 + j] / 255.0f;
                        for (int q = 0; q < 12; q++) m[q] += B[q] * w;
                    }
                    p = arc_v3_make(m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]);
                    nn = arc_v3_make(m[0] * nn.x + m[1] * nn.y + m[2] * nn.z, m[4] * nn.x + m[5] * nn.y + m[6] * nn.z, m[8] * nn.x + m[9] * nn.y + m[10] * nn.z);
                }
                arc_v3 c = sh || (in->extra[1] > 0 && in->extra[1] < 0.5f) ? arc_m4_mul_point(svp, soft_sh_shadow(P, sh, v, in, &model, p, nn)) : arc_m4_mul_point(mvp, p);
                float *o = tv + (size_t)i * 8;
                o[0] = (c.x * 0.5f + 0.5f) * (float)n + (float)S.sx0; o[1] = (c.y * 0.5f + 0.5f) * (float)n + (float)S.sy0; o[2] = c.z * 0.5f + 0.5f; o[3] = v->u; o[4] = v->v;
                o[5] = p.x; o[6] = p.y; o[7] = p.z;
            }
            for (int t = 0; t + 2 < M->icount; t += 3) shadow_tri(tv + (size_t)M->idx[t] * 8, tv + (size_t)M->idx[t + 1] * 8, tv + (size_t)M->idx[t + 2] * 8, tex);
        }
    }
}

/* ---- 0.9.5 light shadows: the pass's solid meshes from each shadowed light's faces (see arc__pass.lsh_n);
   perspective, so triangles are cut at the near plane first ---- */
static void lsh_tri(float (*cv)[9], int r) {   /* cv: 3 clip-space vertices (x y z w, u v, ox oy oz); cut at z = -w */
    float poly[6][9]; int np = 0;
    for (int i = 0; i < 3; i++) {
        const float *a = cv[i], *b = cv[(i + 1) % 3]; float da = a[2] + a[3], db = b[2] + b[3];
        if (da >= 0) memcpy(poly[np++], a, sizeof poly[0]);
        if ((da >= 0) != (db >= 0)) { float t = da / (da - db); for (int k = 0; k < 9; k++) poly[np][k] = a[k] + (b[k] - a[k]) * t; np++; }
    }
    if (np < 3) return;
    float sv[6][8];
    for (int i = 0; i < np; i++) {
        float iw = 1.0f / arc_maxf(poly[i][3], 1e-9f);
        sv[i][0] = (poly[i][0] * iw * 0.5f + 0.5f) * (float)r + (float)S.sx0; sv[i][1] = (poly[i][1] * iw * 0.5f + 0.5f) * (float)r + (float)S.sy0;
        sv[i][2] = poly[i][2] * iw * 0.5f + 0.5f; for (int k = 3; k < 8; k++) sv[i][k] = poly[i][k + 1];
    }
    for (int i = 1; i + 1 < np; i++) shadow_tri(sv[0], sv[i], sv[i + 1], g_lsh_tex);
}
static void lshadow_pass(const arc__frame_data *f, const arc__pass *P) {
    static float *cv = NULL; static int cv_cap = 0;
    int r = f->lsh_res, w = r * 6, h = r * 4;
    if (S.lres != r) { free(S.lmap); S.lmap = (float *)arc__xalloc(sizeof(float) * (size_t)w * h); S.lres = r; }
    for (size_t i = 0, k = (size_t)w * h; i < k; i++) S.lmap[i] = 1.0f;
    float *sm = S.smap; int ss = S.sstride; S.smap = S.lmap; S.sstride = w; S.scn = r;
    for (int sl = 0; sl < P->lsh_n; sl++) for (int fi = 0; fi < f->lsh_faces[sl]; fi++) {
        arc_m4 svp; memcpy(svp.m, f->lsh_vp + (sl * 6 + fi) * 16, sizeof svp.m);
        S.sx0 = fi * r; S.sy0 = sl * r;
        for (int bi = arc__shadow_first(P, 3 + sl * 6 + fi); bi < arc__shadow_end(P, 3 + sl * 6 + fi); bi++) {
            const arc__mesh_batch sb = arc__shadow_batch(f, P, bi), *mb = &sb; const arc__mesh_rec *M = &arc__meshes[mb->mesh];
            if (!M->used || M->no_shadow || !M->v || mb->blend || mb->depth) continue;
            g_lsh_tex = (M->texture && arc__textures[M->texture].used && !M->layers_tex) ? &arc__textures[M->texture] : NULL;
            if (M->vcount > cv_cap) { cv_cap = M->vcount; cv = (float *)realloc(cv, sizeof(float) * 9 * (size_t)cv_cap); }
            const arc__instance *base = soft_batch_base(f, mb); if (!base) continue;
            arc__shader_rec *sh = soft_sh_moves(f, P, mb);   /* 0.10.52 */
            for (int k = 0; k < mb->count; k++) {
                const arc__instance *in = &base[k];
                if (arc__ext_unlit(in->extra) || in->fx[3] > 0) continue;
                arc_m4 model; memcpy(model.m, in->model, sizeof model.m);
                arc_m4 mvp = arc_m4_mul(svp, model); const float *m = mvp.m;
                S.sdis = in->fx[0];
                int bone0 = (M->skin && in->extra[1] > 0.5f) ? (int)in->extra[0] : -1;
                for (int i = 0; i < M->vcount; i++) {
                    const arc_vertex *v = &M->v[i]; arc_v3 p = arc_v3_make(v->px, v->py, v->pz), nn = arc_v3_make(v->nx, v->ny, v->nz);
                    if (bone0 >= 0) {
                        const uint8_t *sk = M->skin + (size_t)i * 8; float b12[12] = { 0 };
                        for (int j = 0; j < 4; j++) {
                            if (!sk[4 + j]) continue;
                            int b = bone0 + sk[j]; if (b >= f->bone_count) continue;
                            const float *B = f->bones + (size_t)b * 12; float wt = sk[4 + j] / 255.0f;
                            for (int q = 0; q < 12; q++) b12[q] += B[q] * wt;
                        }
                        p = arc_v3_make(b12[0] * p.x + b12[1] * p.y + b12[2] * p.z + b12[3], b12[4] * p.x + b12[5] * p.y + b12[6] * p.z + b12[7], b12[8] * p.x + b12[9] * p.y + b12[10] * p.z + b12[11]);
                        nn = arc_v3_make(b12[0] * nn.x + b12[1] * nn.y + b12[2] * nn.z, b12[4] * nn.x + b12[5] * nn.y + b12[6] * nn.z, b12[8] * nn.x + b12[9] * nn.y + b12[10] * nn.z);
                    }
                    float *o = cv + (size_t)i * 9; arc_v3 wp = p; const float *mm = m;
                    if (sh || (in->extra[1] > 0 && in->extra[1] < 0.5f)) { wp = soft_sh_shadow(P, sh, v, in, &model, p, nn); mm = svp.m; }
                    for (int c = 0; c < 4; c++) o[c] = mm[c] * wp.x + mm[4 + c] * wp.y + mm[8 + c] * wp.z + mm[12 + c];
                    o[4] = v->u; o[5] = v->v; o[6] = p.x; o[7] = p.y; o[8] = p.z;
                }
                for (int t = 0; t + 2 < M->icount; t += 3) {
                    float tri[3][9];
                    memcpy(tri[0], cv + (size_t)M->idx[t] * 9, sizeof tri[0]); memcpy(tri[1], cv + (size_t)M->idx[t + 1] * 9, sizeof tri[0]); memcpy(tri[2], cv + (size_t)M->idx[t + 2] * 9, sizeof tri[0]);
                    lsh_tri(tri, r);
                }
            }
        }
    }
    S.smap = sm; S.sstride = ss;
}

/* ---- post-processing: bloom (bright pass, 5 levels down, tent filter back up) and the composite ---- */
static void bilin(const float *buf, int w, int h, float u, float v, float out[4]) {   /* clamp to edge */
    float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy;
    out[0] = out[1] = out[2] = out[3] = 0;
    for (int k = 0; k < 4; k++) {
        int x = arc_clampi(ix + (k & 1), 0, w - 1), y = arc_clampi(iy + (k >> 1), 0, h - 1);
        float wgt = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay); const float *p = buf + ((size_t)y * w + x) * 4;
        for (int c = 0; c < 4; c++) out[c] += p[c] * wgt;
    }
}
static void bilin2(const float *buf, int w, int h, float u, float v, float out[2]) {   /* 2 channels, clamp to edge */
    float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy;
    out[0] = out[1] = 0;
    for (int k = 0; k < 4; k++) {
        int x = arc_clampi(ix + (k & 1), 0, w - 1), y = arc_clampi(iy + (k >> 1), 0, h - 1);
        float wgt = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay); const float *p = buf + ((size_t)y * w + x) * 2;
        out[0] += p[0] * wgt; out[1] += p[1] * wgt;
    }
}
static float post_lum(const float *c) { return c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f; }
/* a blur chain: levels halvings with 4-tap boxes (the first with a bright pass when threshold >= 0), then back up
   with a 3x3 tent of radius r added to each level */
static void soft_chain(float **down, float **up, int *bw, int *bh, int levels, float threshold, float r) {
    int w = S.hw, h = S.hh;
    for (int l = 0; l < levels; l++) {
        int lw = arc_maxi(1, w >> (l + 1)), lh = arc_maxi(1, h >> (l + 1));
        if (bw[l] != lw || bh[l] != lh || !down[l]) {
            free(down[l]); free(up[l]); bw[l] = lw; bh[l] = lh;
            down[l] = (float *)arc__xalloc(sizeof(float) * 4 * (size_t)lw * lh); up[l] = (float *)arc__xalloc(sizeof(float) * 4 * (size_t)lw * lh);
        }
        const float *src = l ? down[l - 1] : S.hdr; int sw = l ? bw[l - 1] : w, sh = l ? bh[l - 1] : h;
        for (int y = 0; y < lh; y++) for (int x = 0; x < lw; x++) {
            float u = ((float)x + 0.5f) / (float)lw, v = ((float)y + 0.5f) / (float)lh, acc[4] = { 0, 0, 0, 0 }, t[4];
            for (int k = 0; k < 4; k++) {   /* 4 bilinear taps one source texel off the centre: a 4x4 box */
                bilin(src, sw, sh, u + ((k & 1) ? 1.0f : -1.0f) / (float)sw, v + ((k >> 1) ? 1.0f : -1.0f) / (float)sh, t);
                for (int c = 0; c < 3; c++) acc[c] += t[c] * 0.25f;
            }
            if (l == 0 && threshold >= 0) {   /* bright pass */
                float lu = post_lum(acc), k = lu > 1e-4f ? arc_maxf(lu - threshold, 0) / lu : 0;
                for (int c = 0; c < 3; c++) acc[c] = arc_minf(acc[c] * k, 64.0f);
            }
            float *o = down[l] + ((size_t)y * lw + x) * 4; o[0] = acc[0]; o[1] = acc[1]; o[2] = acc[2]; o[3] = 1;
        }
    }
    for (int l = levels - 1; l >= 0; l--) {
        int lw = bw[l], lh = bh[l];
        for (int y = 0; y < lh; y++) for (int x = 0; x < lw; x++) {
            float *o = up[l] + ((size_t)y * lw + x) * 4; const float *d = down[l] + ((size_t)y * lw + x) * 4;
            o[0] = d[0]; o[1] = d[1]; o[2] = d[2]; o[3] = 1;
            if (l == levels - 1) continue;
            const float *src = up[l + 1]; int sw = bw[l + 1], sh = bh[l + 1];
            float u = ((float)x + 0.5f) / (float)lw, v = ((float)y + 0.5f) / (float)lh, t[4];
            for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {   /* 3x3 tent */
                float wgt = (float)((i ? 1 : 2) * (j ? 1 : 2)) / 16.0f;
                bilin(src, sw, sh, u + (float)i * r / (float)sw, v + (float)j * r / (float)sh, t);
                for (int c = 0; c < 3; c++) o[c] += t[c] * wgt;
            }
        }
    }
}
/* ---- ssao (all renderers): from the depth buffer only ----
   P = the pixel's world point (inverse view-projection); N from the neighbour with the smaller depth step in x and y;
   16 kernel points in the hemisphere around N (radius R), turned per pixel by a 4x4 Bayer angle; a point counts as
   hidden when the surface seen there is nearer the camera (linear depth: clip w, or z when orthographic) by more
   than 0.025 R, weighted by clamp(2 - |Q - P| / R, 0, 1). ao = 1 - hidden / 16. */
const float arc__ssao_kernel[48] = { 0.0257f, 0.0000f, 0.1511f, -0.0350f, 0.0321f, 0.1562f, 0.0059f, -0.0673f, 0.1667f, 0.0550f, 0.0717f, 0.1819f,
    -0.1159f, -0.0205f, 0.2011f, 0.1272f, -0.0809f, 0.2235f, -0.0494f, 0.1838f, 0.2481f, -0.1094f, -0.2106f, 0.2740f, 0.2746f, 0.1003f, 0.3000f,
    -0.3293f, 0.1359f, 0.3247f, 0.1821f, -0.3890f, 0.3463f, 0.1535f, 0.4894f, 0.3626f, -0.5252f, -0.3044f, 0.3705f, 0.6962f, -0.1530f, 0.3650f,
    -0.4782f, 0.6801f, 0.3369f, -0.1241f, -0.9578f, 0.2591f };
const float arc__bayer4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
static int g_ssao_rev;   /* 0.7.2: the pass is reversed-Z: window depth = what the buffer holds, 0 = nothing drawn */
static float sdepth(int x, int y) {   /* window depth 0..1 (1 = nothing drawn; reversed: 0) */
    x = arc_clampi(x, 0, S.hw - 1); y = arc_clampi(y, 0, S.hh - 1);
    return g_ssao_rev ? S.screen_depth[(size_t)y * S.hw + x] : S.screen_depth[(size_t)y * S.hw + x] * 0.5f + 0.5f;
}
static bool sempty(float d) { return g_ssao_rev ? d <= 0.0f : d >= 1.0f; }
static arc_v3 sworld(const float *ivp, int x, int y, float d) {
    float nx = ((float)x + 0.5f) / (float)S.hw * 2 - 1, ny = 1 - ((float)y + 0.5f) / (float)S.hh * 2, nz = d * 2 - 1, o[4];
    for (int r = 0; r < 4; r++) o[r] = ivp[r] * nx + ivp[4 + r] * ny + ivp[8 + r] * nz + ivp[12 + r];
    return arc_v3_make(o[0] / o[3], o[1] / o[3], o[2] / o[3]);
}
/* 0.11.5 straight across a flat surface: 1 / distance, or the distance (orthographic) */
static float ao_v(const float *ivp, bool persp, int x, int y, float d) {
    float nz = d * 2 - 1;
    return persp ? ivp[3] * (((float)x + 0.5f) / (float)S.hw * 2 - 1) + ivp[7] * (1 - ((float)y + 0.5f) / (float)S.hh * 2) + ivp[11] * nz + ivp[15] : nz * sqrtf(ivp[8] * ivp[8] + ivp[9] * ivp[9] + ivp[10] * ivp[10]);
}
/* half: every other pixel of every other row (arc_post.ssao_half), with ao_v in a third float */
static void soft_ssao(const float *ivp, const float *vp, float R, bool half_) {
    int w = S.hw, h = S.hh, st = half_ ? 2 : 1, n = half_ ? 3 : 2, aw = (w + st - 1) / st, ah = (h + st - 1) / st;
    if (!S.ao) S.ao = (float *)arc__xalloc(sizeof(float) * (size_t)n * (size_t)aw * (size_t)ah);
    bool persp = fabsf(vp[3]) + fabsf(vp[7]) + fabsf(vp[11]) > 1e-6f;
    for (int py = 0; py < ah; py++) for (int px = 0; px < aw; px++) {
        int x = px * st, y = py * st; float *o = S.ao + ((size_t)py * (size_t)aw + (size_t)px) * (size_t)n, d = sdepth(x, y);
        if (half_) o[2] = sempty(d) ? 0 : ao_v(ivp, persp, x, y, d);
        if (sempty(d)) { o[0] = o[1] = 0; continue; }
        arc_v3 P = sworld(ivp, x, y, d);
        float dl = sdepth(x - 1, y), dr = sdepth(x + 1, y), du = sdepth(x, y - 1), dd = sdepth(x, y + 1);
        arc_v3 ex = fabsf(dr - d) < fabsf(d - dl) ? arc_v3_sub(sworld(ivp, x + 1, y, dr), P) : arc_v3_sub(P, sworld(ivp, x - 1, y, dl));
        arc_v3 ey = fabsf(dd - d) < fabsf(d - du) ? arc_v3_sub(sworld(ivp, x, y + 1, dd), P) : arc_v3_sub(P, sworld(ivp, x, y - 1, du));
        arc_v3 N = arc_v3_norm(arc_v3_cross(ey, ex));
        float ang = arc__bayer4[(py & 3) * 4 + (px & 3)] * (2.0f * ARC_PI / 16.0f), ca = cosf(ang), sa = sinf(ang);
        arc_v3 hlp = fabsf(N.y) < 0.99f ? arc_v3_make(0, 1, 0) : arc_v3_make(1, 0, 0);
        arc_v3 T0 = arc_v3_norm(arc_v3_cross(hlp, N)), B0 = arc_v3_cross(N, T0);
        arc_v3 T = arc_v3_add(arc_v3_scale(T0, ca), arc_v3_scale(B0, sa)), B = arc_v3_cross(N, T);
        float occ = 0;
        for (int k = 0; k < 16; k++) {
            const float *kk = arc__ssao_kernel + k * 3;
            arc_v3 sp = arc_v3_add(P, arc_v3_scale(arc_v3_add(arc_v3_add(arc_v3_scale(T, kk[0]), arc_v3_scale(B, kk[1])), arc_v3_scale(N, kk[2])), R));
            float cx = vp[0] * sp.x + vp[4] * sp.y + vp[8] * sp.z + vp[12], cy = vp[1] * sp.x + vp[5] * sp.y + vp[9] * sp.z + vp[13];
            float cz = vp[2] * sp.x + vp[6] * sp.y + vp[10] * sp.z + vp[14], cw = vp[3] * sp.x + vp[7] * sp.y + vp[11] * sp.z + vp[15];
            if (cw <= 1e-6f) continue;
            float sx = (cx / cw * 0.5f + 0.5f) * (float)w, sy = (0.5f - cy / cw * 0.5f) * (float)h;
            if (sx < 0 || sy < 0 || sx >= (float)w || sy >= (float)h) continue;
            int ix = (int)sx, iy = (int)sy; float qd = sdepth(ix, iy);
            if (sempty(qd)) continue;
            arc_v3 Q = sworld(ivp, ix, iy, qd);
            float lq = persp ? vp[3] * Q.x + vp[7] * Q.y + vp[11] * Q.z + vp[15] : vp[2] * Q.x + vp[6] * Q.y + vp[10] * Q.z + vp[14];
            float ls = persp ? cw : cz;
            if (!persp && g_ssao_rev) { lq = -lq; ls = -ls; }   /* reversed orthographic: clip z falls with distance */
            if (persp ? lq < ls - 0.025f * R : lq < ls - 0.025f * R * fabsf(vp[10])) occ += arc_clampf(2.0f - arc_v3_dist(Q, P) / R, 0, 1);
        }
        o[0] = 1.0f - occ / 16.0f; o[1] = 1;
    }
}
/* 0.11.5 (all renderers) ssao_half at a pixel: the 4 x 4 half-size pixels around, each as far as it lies on this pixel's surface:
   ao_v is straight across a flat one, so with the slope from those pixels themselves (the smaller step to either side, as the
   normal above) a floor seen from low down counts as one surface, and a wall behind a near thing does not darken it */
static float ao_step(float a, float b, float c) { float d = b - a, e = c - b; return fabsf(d) < fabsf(e) ? d : e; }
static float soft_ao_half(const float *ivp, const float *vp, float R, float u, float v_) {
    int w = S.hw, h = S.hh, aw = (w + 1) / 2, ah = (h + 1) / 2, x = arc_clampi((int)(u * (float)w), 0, w - 1), y = arc_clampi((int)(v_ * (float)h), 0, h - 1);
    float d = sdepth(x, y); if (sempty(d)) return 1.0f;
    bool persp = fabsf(vp[3]) + fabsf(vp[7]) + fabsf(vp[11]) > 1e-6f;
    float v = ao_v(ivp, persp, x, y, d), tol = 0.5f * R; if (persp) { tol += 0.004f / v; tol *= v * v; }
    float hx = (u * (float)w - 0.5f) * 0.5f, hy = (v_ * (float)h - 0.5f) * 0.5f, bx = floorf(hx), by = floorf(hy), fx = hx - bx, fy = hy - by;
    const float *t[16]; for (int k = 0; k < 16; k++) t[k] = S.ao + ((size_t)arc_clampi((int)by + k / 4 - 1, 0, ah - 1) * (size_t)aw + (size_t)arc_clampi((int)bx + k % 4 - 1, 0, aw - 1)) * 3;
    int c = (fy > 0.5f ? 8 : 4) + (fx > 0.5f ? 2 : 1);
    float gx = ao_step(t[c - 1][2], t[c][2], t[c + 1][2]), gy = ao_step(t[c - 4][2], t[c][2], t[c + 4][2]), sr = 0, sw = 0;
    float wx[4] = { 1 - fx, 1, 1, fx }, wy[4] = { 1 - fy, 1, 1, fy };
    for (int k = 0; k < 16; k++) {
        float ox = bx + (float)(k % 4 - 1) - (float)x * 0.5f, oy = by + (float)(k / 4 - 1) - (float)y * 0.5f;
        float e = (t[k][2] - v - gx * ox - gy * oy) / tol, q = t[k][1] * wx[k % 4] * wy[k / 4] / (1 + e * e * e * e);
        sr += t[k][0] * q; sw += q;
    }
    return (sr + 0.02f) / (sw + 0.02f);   /* nothing of this surface around (a thin thing): light */
}
static float soft_ao_at(float u, float v) {   /* 3x3 bilinear taps; sky keeps 1 */
    int w = S.hw, h = S.hh; float c[4];
    bilin2(S.ao, w, h, u, v, c);
    if (c[1] < 0.5f) return 1.0f;
    float sr = 0, sg = 0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        bilin2(S.ao, w, h, u + (float)i * 1.5f / (float)w, v + (float)j * 1.5f / (float)h, c); sr += c[0]; sg += c[1];
    }
    return sg > 1e-6f ? sr / sg : 1.0f;
}
static float fx_luma(const float *c) { return sqrtf(arc_clampf(c[0], 0, 1) * 0.299f + arc_clampf(c[1], 0, 1) * 0.587f + arc_clampf(c[2], 0, 1) * 0.114f); }
/* fxaa (all renderers), after FXAA 3.11: luma = sqrt(dot(clamp(c), 0.299/0.587/0.114)); low contrast -> as it is;
   edge direction from the 3x3 lumas; search along the edge (8 steps: 1 1 1 1 1.5 2 2 4 texels) for its ends; move
   across the edge by 0.5 - (distance to the nearer end) / (span) when that end is the right kind, at least the
   sub-pixel amount ((2 (N+S+E+W) + corners) / 12 vs the centre, smoothstep squared * 0.75) */
static float fx_l(float u, float v) { float c[4]; bilin(S.hdr, S.hw, S.hh, u, v, c); return fx_luma(c); }
static void soft_fxaa(float u, float v, float out[4]) {
    static const float Q[8] = { 1, 1, 1, 1, 1.5f, 2, 2, 4 };
    float tx = 1.0f / (float)S.hw, ty = 1.0f / (float)S.hh, c[4];
    bilin(S.hdr, S.hw, S.hh, u, v, c);
    float M = fx_luma(c), N = fx_l(u, v - ty), So = fx_l(u, v + ty), E = fx_l(u + tx, v), W = fx_l(u - tx, v);
    float mn = fminf(M, fminf(fminf(N, So), fminf(E, W))), mx = fmaxf(M, fmaxf(fmaxf(N, So), fmaxf(E, W))), range = mx - mn;
    if (range < fmaxf(0.0312f, 0.125f * mx)) { memcpy(out, c, sizeof c); return; }
    float NW = fx_l(u - tx, v - ty), NE = fx_l(u + tx, v - ty), SW = fx_l(u - tx, v + ty), SE = fx_l(u + tx, v + ty);
    float sub = arc_clampf(fabsf((2 * (N + So + E + W) + NW + NE + SW + SE) / 12.0f - M) / range, 0, 1); sub = sub * sub * (3 - 2 * sub); sub = sub * sub * 0.75f;
    float eh = fabsf(NW + SW - 2 * W) + 2 * fabsf(N + So - 2 * M) + fabsf(NE + SE - 2 * E);
    float ev = fabsf(NW + NE - 2 * N) + 2 * fabsf(W + E - 2 * M) + fabsf(SW + SE - 2 * So);
    bool horz = eh >= ev;
    float nx = horz ? 0 : -tx, ny = horz ? -ty : 0, ax = horz ? tx : 0, ay = horz ? 0 : ty;   /* toward N (or W); along the edge */
    float L1 = horz ? N : W, L2 = horz ? So : E, g1 = fabsf(L1 - M), g2 = fabsf(L2 - M);
    bool p1 = g1 >= g2; float sx = p1 ? nx : -nx, sy = p1 ? ny : -ny, local = ((p1 ? L1 : L2) + M) * 0.5f, gs = fmaxf(g1, g2) * 0.25f;
    float bu = u + sx * 0.5f, bv = v + sy * 0.5f, nu = bu - ax, nv = bv - ay, pu = bu + ax, pv = bv + ay;
    float en = fx_l(nu, nv) - local, ep = fx_l(pu, pv) - local; bool dn = fabsf(en) >= gs, dp = fabsf(ep) >= gs;
    for (int i = 0; i < 8 && !(dn && dp); i++) {
        if (!dn) { nu -= ax * Q[i]; nv -= ay * Q[i]; en = fx_l(nu, nv) - local; dn = fabsf(en) >= gs; }
        if (!dp) { pu += ax * Q[i]; pv += ay * Q[i]; ep = fx_l(pu, pv) - local; dp = fabsf(ep) >= gs; }
    }
    float dstn = horz ? (u - nu) / tx : (v - nv) / ty, dstp = horz ? (pu - u) / tx : (pv - v) / ty;
    bool mlt = M - local < 0, good = dstn < dstp ? ((en < 0) != mlt) : ((ep < 0) != mlt);
    float off = good ? 0.5f - fminf(dstn, dstp) / (dstn + dstp) : 0.0f; off = fmaxf(off, sub);
    bilin(S.hdr, S.hw, S.hh, u + sx * off, v + sy * off, out);
}
static void soft_lut(const float *post, float c[3]) {
    const arc__tex_rec *t = &arc__textures[(int)post[ARC__POST_LUT]]; float n = post[ARC__POST_LUT_N], a[4], b[4];
    float r = arc_clampf(c[0], 0, 1), g = arc_clampf(c[1], 0, 1), bl = arc_clampf(c[2], 0, 1) * (n - 1);
    float b0 = floorf(bl), b1 = fminf(b0 + 1, n - 1), f = bl - b0, x = r * (n - 1) + 0.5f, y = (g * (n - 1) + 0.5f) / n;
    sample(t, (b0 * n + x) / (n * n), y, a); sample(t, (b1 * n + x) / (n * n), y, b);
    float k = post[ARC__POST_LUT_STRENGTH];
    for (int i = 0; i < 3; i++) c[i] += (a[i] + (b[i] - a[i]) * f - c[i]) * k;
}
/* ---- 0.10.69 temporal anti-aliasing: the reference for ARC__TAA_SRC (arc_internal.h), rows top-down ---- */
static void ta_to(const float *c, float y[3]) {
    float m = fmaxf(c[0], fmaxf(c[1], c[2])), k = m > 1 ? (2.0f - 1.0f / m) / m : 1.0f, r = c[0] * k, g = c[1] * k, b = c[2] * k; y[0] = 0.25f * r + 0.5f * g + 0.25f * b; y[1] = 0.5f * (r - b); y[2] = -0.25f * r + 0.5f * g - 0.25f * b;
}
static void ta_back(const float *y, float c[4]) {
    float t = y[0] - y[2]; c[0] = fmaxf(t + y[1], 0); c[1] = fmaxf(y[0] + y[2], 0); c[2] = fmaxf(t - y[1], 0);
    float m = fmaxf(c[0], fmaxf(c[1], c[2])), k = m > 1 ? 1.0f / (fmaxf(2.0f - m, 1.0f / 256.0f) * m) : 1.0f; for (int i = 0; i < 3; i++) c[i] *= k;
}
static bool ta_mv(const arc__pass *P, int x, int y, int w, int h) { int tx = (int)((float)x / (float)w * 64.0f), ty = (int)((float)y / (float)h * 36.0f); return ((int)(P->taa_k[ty * 4 + (tx >> 4)] + 0.5f) >> (tx & 15) & 1) != 0; }
static void soft_taa_px(const arc__pass *P, const float *src, const float *old, const uint8_t *wgo, uint8_t *ngo, int w, int h, int x, int y, float out[4]) {
    const float jx = P->taa[0], jy = -P->taa[1], s = P->taa[2], iw = 1.0f / (float)w, ih = 1.0f / (float)h; float best = sdepth(x, y); int bx = 0, by = 0;
    float m1[3] = { 0, 0, 0 }, m2[3] = { 0, 0, 0 }, now[3] = { 0, 0, 0 }, ws = 0, alo = 1, ahi = 0, an = 0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        int qx = arc_clampi(x + i, 0, w - 1), qy = arc_clampi(y + j, 0, h - 1); const float *c = src + ((size_t)qy * (size_t)w + (size_t)qx) * 4; float d = sdepth(qx, qy), q[3];
        if (g_ssao_rev ? d > best : d < best) { best = d; bx = qx - x; by = qy - y; }
        ta_to(c, q); float gx = (float)i - jx, gy = (float)j - jy, wt = expf(-3.5f * (gx * gx + gy * gy)), a = isfinite(c[3]) ? c[3] : 1.0f;
        for (int k = 0; k < 3; k++) { m1[k] += q[k]; m2[k] += q[k] * q[k]; now[k] += q[k] * wt; }
        an += a * wt; ws += wt; alo = fminf(alo, a); ahi = fmaxf(ahi, a);
    }
    for (int k = 0; k < 3; k++) now[k] /= ws;
    an /= ws; ta_back(now, out); out[3] = an;
    float u = ((float)x + 0.5f) * iw, v = ((float)y + 0.5f) * ih, au = u + (float)bx * iw, av = v + (float)by * ih, n[4] = { au * 2 - 1, 1 - av * 2, best * 2 - 1, 1 }, b[4];
    for (int r = 0; r < 4; r++) b[r] = P->taa_m[r] * n[0] + P->taa_m[4 + r] * n[1] + P->taa_m[8 + r] * n[2] + P->taa_m[12 + r];
    if (b[3] <= 1e-6f) return;
    float mx = au - jx * iw - (b[0] / b[3] * 0.5f + 0.5f), my = av - jy * ih - (0.5f - b[1] / b[3] * 0.5f), hu = u - mx, hv = v - my;
    if (!(hu >= 0 && hv >= 0 && hu <= 1 && hv <= 1)) return;
    float sx = hu * (float)w, sy = hv * (float)h, tx = floorf(sx - 0.5f) + 0.5f, ty = floorf(sy - 0.5f) + 0.5f, f[2] = { sx - tx, sy - ty }, w0[2], w12[2], w2[2], w3[2];
    for (int k = 0; k < 2; k++) { float g = f[k]; w0[k] = g * (-0.5f + g * (1.0f - 0.5f * g)); w2[k] = g * (0.5f + g * (2.0f - 1.5f * g)); w12[k] = 1.0f + g * g * (-2.5f + 1.5f * g) + w2[k]; w3[k] = g * g * (-0.5f + 0.5f * g); }
    float px[3] = { (tx - 1) * iw, (tx + w2[0] / w12[0]) * iw, (tx + 2) * iw }, py[3] = { (ty - 1) * ih, (ty + w2[1] / w12[1]) * ih, (ty + 2) * ih };
    const float tu[5] = { px[1], px[0], px[1], px[2], px[1] }, tv[5] = { py[0], py[1], py[1], py[1], py[2] }, tk[5] = { w12[0] * w0[1], w0[0] * w12[1], w12[0] * w12[1], w3[0] * w12[1], w12[0] * w3[1] };
    float H[4] = { 0, 0, 0, 0 }, ks = 0, t4[4], o[3]; for (int i = 0; i < 5; i++) { bilin(old, w, h, tu[i], tv[i], t4); for (int k = 0; k < 4; k++) H[k] += t4[k] * tk[i]; ks += tk[i]; }
    for (int k = 0; k < 4; k++) H[k] = k < 3 ? fmaxf(H[k] / ks, 0) : H[k] / ks;
    ta_to(H, o); bool marked = ta_mv(P, x, y, w, h);
    if (marked) {   /* what is carried along (a gun in the hand) stays where it was on the screen: the nearer of the two pasts */
        float o2[3], d1 = 0, d2 = 0; bilin(old, w, h, u, v, t4); for (int k = 0; k < 3; k++) t4[k] = fmaxf(t4[k], 0);
        ta_to(t4, o2); for (int k = 0; k < 3; k++) { d1 += fabsf(o[k] - now[k]); d2 += fabsf(o2[k] - now[k]); }
        if (d2 < d1) { memcpy(o, o2, sizeof o); H[3] = t4[3]; mx = my = 0; }
    }
    float mine = arc_clampf(sqrtf(mx * mx * (float)w * (float)w + my * my * (float)h * (float)h), 0, 1), was = (float)wgo[(size_t)arc_clampi((int)sy, 0, h - 1) * (size_t)w + (size_t)arc_clampi((int)sx, 0, w - 1)] / 255.0f, go = fmaxf(mine, was);   /* was: what a moving thing has just uncovered is taken strictly too */
    ngo[(size_t)y * (size_t)w + (size_t)x] = (uint8_t)(mine * 255.0f + 0.5f);
    float g = marked ? 1.0f : 3.0f - 2.0f * go, sh = fmaxf(s, marked ? 0.3f : 0.1f + 0.3f * mine), hold = marked ? 1.0f : 0.35f + 0.65f * go, most = 0, vv[3], cc[3];
    for (int k = 0; k < 3; k++) {
        float mean = m1[k] / 9, e = sqrtf(fmaxf(m2[k] / 9 - mean * mean, 0)) * g + (marked ? 0.01f : 0.04f - 0.03f * go);
        cc[k] = mean; vv[k] = o[k] - mean; most = fmaxf(most, fabsf(vv[k]) / e);
    }
    sh += (1 - sh) * arc_clampf((most - 1) * 0.5f, 0, 1) * (marked ? 1.0f : go);
    for (int k = 0; k < 3; k++) { if (most > 1) o[k] += (cc[k] + vv[k] / most - o[k]) * hold; o[k] += (now[k] - o[k]) * sh; }
    ta_back(o, out); float ha = arc_clampf(H[3], alo, ahi); out[3] = arc_clampf(ha + (an - ha) * sh, 0, 1);
}
static void soft_taa(const arc__pass *P) {   /* S.hdr with the picture so far joined in; kept in S.past for the next frame */
    size_t n = (size_t)S.hw * (size_t)S.hh * 4; bool fresh = P->taa[2] >= 1 || !S.past || S.pw != S.hw || S.ph != S.hh; g_ssao_rev = P->zrev;
    if (!S.past || S.pw != S.hw || S.ph != S.hh) { free(S.past); free(S.past_go); S.past = (float *)arc__xalloc(sizeof(float) * n); S.past_go = (uint8_t *)arc__xalloc(n / 4); S.pw = S.hw; S.ph = S.hh; }
    if (!fresh) {
        float *out = (float *)arc__xalloc(sizeof(float) * n); uint8_t *go = (uint8_t *)calloc(n / 4, 1); if (!go) { free(out); return; }
        for (int y = 0; y < S.hh; y++) for (int x = 0; x < S.hw; x++) soft_taa_px(P, S.hdr, S.past, S.past_go, go, S.hw, S.hh, x, y, out + ((size_t)y * (size_t)S.hw + (size_t)x) * 4);
        free(S.hdr); S.hdr = out; free(S.past_go); S.past_go = go;
    } else memset(S.past_go, 0, n / 4);
    memcpy(S.past, S.hdr, sizeof(float) * n);
}
/* what joining frames took from the edges, put back (never past the four neighbours) */
static void soft_sharp(float u, float v, float k, float out[4]) {
    float tx = 1.0f / (float)S.hw, ty = 1.0f / (float)S.hh, a[4][4], c[4]; bilin(S.hdr, S.hw, S.hh, u, v, c);
    bilin(S.hdr, S.hw, S.hh, u - tx, v, a[0]); bilin(S.hdr, S.hw, S.hh, u + tx, v, a[1]); bilin(S.hdr, S.hw, S.hh, u, v - ty, a[2]); bilin(S.hdr, S.hw, S.hh, u, v + ty, a[3]);
    for (int i = 0; i < 3; i++) {
        float mn = fminf(fminf(a[0][i], a[1][i]), fminf(a[2][i], a[3][i])), mx = fmaxf(fmaxf(a[0][i], a[1][i]), fmaxf(a[2][i], a[3][i]));
        out[i] = arc_clampf(c[i] + k * (c[i] - 0.25f * (a[0][i] + a[1][i] + a[2][i] + a[3][i])), fminf(mn, c[i]), fmaxf(mx, c[i]));
    }
    out[3] = c[3];
}
static void soft_post(const float *post, const arc__pass *P) {
    if (S.hdr) {   /* 0.10.12: NaN / Inf scene pixels become black (magenta with `post nan on`) and are counted */
        float *c = S.hdr; size_t n = (size_t)S.hw * (size_t)S.hh;
        for (size_t k = 0; k < n; k++, c += 4) {
            bool bad = !isfinite(c[0]) || !isfinite(c[1]) || !isfinite(c[2]);
            if (bad) { arc__post_nan_count++; if (arc__post_nan) { c[0] = 1.0f; c[1] = 0.0f; c[2] = 1.0f; continue; } }
            for (int q = 0; q < 3; q++) if (!isfinite(c[q]) || c[q] < 0.0f) c[q] = 0.0f;
        }
    }
    bool taa = post[ARC__POST_TAA] > 0 && P && P->taa[3] > 0; if (taa) soft_taa(P);   /* 0.10.69 */
    float sharp = taa && P->taa[2] < 1 ? post[ARC__POST_TAA_SHARP] : 0;
    bool bloom = post[ARC__POST_BLOOM] > 0, tilt = post[ARC__POST_TILT] > 0, ssao = post[ARC__POST_SSAO] > 0, fxaa = post[ARC__POST_FXAA] > 0;
    bool lut = post[ARC__POST_LUT] > 0 && arc__textures[(int)post[ARC__POST_LUT]].used;
    float crt = post[ARC__POST_CRT], pix = post[ARC__POST_PIXELATE], ab = post[ARC__POST_ABERRATION], scan = post[ARC__POST_SCANLINES];
    if (bloom) soft_chain(S.bloom, S.bup, S.bw, S.bh, ARC__BLOOM_LEVELS, post[ARC__POST_THRESHOLD], post[ARC__POST_RADIUS]);
    if (tilt) soft_chain(S.tdown, S.tup, S.tw, S.th, ARC__TILT_LEVELS, -1.0f, 1.0f);
    int w = S.hw, h = S.hh; float aspect = (float)w / (float)h;
    bool aohalf = post[ARC__POST_SSAO_HALF] > 0;   /* 0.11.5 (its buffer's size is kept as -w, -h) */
    if (ssao) { int kw = aohalf ? -w : w, kh = aohalf ? -h : h; if (S.aw != kw || S.ah != kh) { free(S.ao); S.ao = NULL; S.aw = kw; S.ah = kh; } g_ssao_rev = P->zrev; soft_ssao(P->ivp, P->view_proj.m, post[ARC__POST_SSAO_RADIUS], aohalf); }
    float period = fmaxf(2.0f, roundf((float)h / 270.0f));
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float c[3], b[4] = { 0, 0, 0, 0 };
        float u0 = ((float)x + 0.5f) / (float)w, v0 = ((float)y + 0.5f) / (float)h, u = u0, v = v0;
        uint8_t *o = S.screen + ((size_t)y * w + x) * 4;
        if (crt > 0) {
            float dx = u - 0.5f, dy = v - 0.5f, k = 1.0f + 0.25f * crt * (4 * dx * dx + 4 * dy * dy);
            u = 0.5f + dx * k; v = 0.5f + dy * k;
            if (u < 0 || u > 1 || v < 0 || v > 1) { o[0] = o[1] = o[2] = 0; o[3] = 255; continue; }
        }
        float vs = v;   /* scanlines follow the curved picture, not the chunky pixels */
        if (pix > 1) { u = (floorf(u * (float)w / pix) + 0.5f) * pix / (float)w; v = (floorf(v * (float)h / pix) + 0.5f) * pix / (float)h; }
        float s3[4];
        if (fxaa) soft_fxaa(u, v, s3);
        else if (sharp > 0) soft_sharp(u, v, sharp, s3);
        else if (crt > 0 || pix > 1) bilin(S.hdr, w, h, u, v, s3);
        else memcpy(s3, S.hdr + ((size_t)y * w + x) * 4, sizeof s3);   /* exactly the pixel */
        if (ab > 0) {
            float ox = 0.02f * ab * (u - 0.5f), oy = 0.02f * ab * (v - 0.5f), t4[4];
            bilin(S.hdr, w, h, u + ox, v + oy, t4); s3[0] = t4[0];
            bilin(S.hdr, w, h, u - ox, v - oy, t4); s3[2] = t4[2];
        }
        if (bloom) bilin(S.bup[0], S.bw[0], S.bh[0], u, v, b);
        if (tilt) {
            float tk = arc_clampf((fabsf(v - post[ARC__POST_TILT_FOCUS]) - post[ARC__POST_TILT_WIDTH]) / 0.2f, 0, 1), tb[4];
            tk = tk * tk * (3 - 2 * tk) * post[ARC__POST_TILT];
            bilin(S.tup[0], S.tw[0], S.th[0], u, v, tb);
            for (int k = 0; k < 3; k++) s3[k] += (tb[k] / ARC__TILT_LEVELS - s3[k]) * tk;   /* the chain sums its levels */
        }
        bool ln = post[ARC__POST_LINEAR] > 0.5f;   /* 0.10.44: ssao, exposure, bloom and the tonemap in linear light */
        if (ln) for (int k = 0; k < 3; k++) { s3[k] = arc__to_linear(s3[k]); b[k] = arc__to_linear(b[k] * post[ARC__POST_BLOOM] / ARC__BLOOM_LEVELS); }
        if (ssao) {
            float a = ((aohalf ? soft_ao_half(P->ivp, P->view_proj.m, post[ARC__POST_SSAO_RADIUS], u, v) : soft_ao_at(u, v)) - 1.0f) * post[ARC__POST_SSAO];
            if (post[ARC__POST_SSAO_AMB] > 0) { float s4[4]; bilin(S.hdr, w, h, u, v, s4); a *= isfinite(s4[3]) ? s4[3] : 1.0f; }   /* 0.10.47 */
            a += 1.0f; for (int k = 0; k < 3; k++) s3[k] *= a;
        }
        for (int k = 0; k < 3; k++) c[k] = s3[k] * post[ARC__POST_EXPOSURE] + (ln ? b[k] : b[k] * post[ARC__POST_BLOOM] / ARC__BLOOM_LEVELS);
        if (post[ARC__POST_TONEMAP] > 0) for (int k = 0; k < 3; k++) { float q = arc_maxf(c[k], 0); c[k] = (q * (2.51f * q + 0.03f)) / (q * (2.43f * q + 0.59f) + 0.14f); }
        if (ln) for (int k = 0; k < 3; k++) c[k] = arc__from_linear(c[k]);
        float lu = c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f;
        for (int k = 0; k < 3; k++) { c[k] += (lu - c[k]) * post[ARC__POST_DESAT]; c[k] = (c[k] - 0.5f) * (1.0f + post[ARC__POST_CONTRAST]) + 0.5f; }
        if (lut) soft_lut(post, c);
        if (post[ARC__POST_VIGNETTE] > 0) {
            float dx = (u0 - 0.5f) * aspect, dy = v0 - 0.5f, d = sqrtf(dx * dx + dy * dy) / sqrtf(0.25f * aspect * aspect + 0.25f);
            float t = arc_clampf((d - 0.45f) / 0.55f, 0, 1); t = t * t * (3 - 2 * t);
            for (int k = 0; k < 3; k++) c[k] *= 1.0f - post[ARC__POST_VIGNETTE] * t;
        }
        if (scan > 0) { float m = 1.0f - scan * (0.5f - 0.5f * cosf(2.0f * ARC_PI * (vs * (float)h - 0.5f) / period)); for (int k = 0; k < 3; k++) c[k] *= m; }
        o[0] = to8(c[0]); o[1] = to8(c[1]); o[2] = to8(c[2]); o[3] = 255;
    }
}

static void draw_2d(const arc__frame_data *f, const arc__pass *p);
/* the 2D of a surface's passes, up to pass `last`, over what its post effects made (target 0: the screen) */
static void soft_post_2d(const arc__frame_data *f, uint32_t target, int last) {
    for (int k = 0; k <= last; k++) {
        const arc__pass *q = &f->passes[k];
        if (q->target != target || (target && q->post[ARC__POST_ON] <= 0)) continue;
        S.cw = S.w; S.ch = S.h; S.color = S.screen; S.depth = S.screen_depth;
        draw_2d(f, q);
    }
}
/* 0.10.58 the game's full-screen shaders, then the 2D (or the 2D first, if they cover it) */
static void soft_post_end(const arc__frame_data *f, const float *post, const arc__pass *P, uint32_t target, int last) {
    uint32_t ids[ARC_POST_SHADERS]; bool dep; int n = arc__sh_screens(post, ids, &dep), w = S.w, h = S.h; bool over = n > 0 && post[ARC__POST_SH2D] > 0;
    if (over) soft_post_2d(f, target, last);
    if (n > 0) {
        size_t bytes = (size_t)w * (size_t)h * 4; uint8_t *was = (uint8_t *)arc__xalloc(bytes); g_ssao_rev = P->zrev;
        for (int i = 0; i < n; i++) { memcpy(was, S.screen, bytes); arc__sh_screen_run(arc__sh_get(ids[i]), P, was, S.screen, w, h, sdepth, soft_sh_tex); }
        free(was);
    }
    if (!over) soft_post_2d(f, target, last);
}

/* 0.8.2: a target with its own post effects. After the target's last pass of the frame: post from its HDR buffer
   into its texture (ssao with the last of its passes that drew 3D), then the 2D of all its passes on top */
static void soft_target_post(const arc__frame_data *f, int pi) {
    const arc__pass *p = &f->passes[pi]; uint32_t id = p->target;
    for (int k = pi + 1; k < f->pass_count; k++) {
        const arc__pass *q = &f->passes[k];
        if (q->target == id && q->post[ARC__POST_ON] > 0) return;   /* not its last pass yet */
    }
    const arc__pass *src = p;
    for (int k = pi; k >= 0; k--) { const arc__pass *q = &f->passes[k]; if (q->target == id && q->post[ARC__POST_ON] > 0 && (q->mb_count || q->imm_count)) { src = q; break; } }
    arc__tex_rec *t = &arc__textures[id]; soft_pset *ps = pset_for(id, false);
    uint8_t *scr = S.screen; float *sdep = S.screen_depth; int sw = S.w, sh = S.h;
    pset_swap(ps);
    S.screen = t->rgba; S.screen_depth = S.tdepth[id]; S.w = t->w; S.h = t->h;
    soft_post(p->post, src);
    soft_post_end(f, p->post, src, id, pi);
    S.screen = scr; S.screen_depth = sdep; S.w = sw; S.h = sh;
    pset_swap(ps);
}
static void soft_render(const arc__frame_data *f) {
    S.na = A_BASE;   /* 0.10.1 (draw_batch sets it per batch) */
    const float *post = NULL; const arc__pass *post_pass = NULL;
    for (int pi = 0; pi < f->pass_count; pi++) {
        const arc__pass *p = &f->passes[pi];
        if ((f->targets_only && !p->target) || (f->screen_only && p->target)) continue;
        if (p->shadow[0] > 0 && p->shadow_res > 0 && p->mb_count) shadow_pass(f, p);
        if (p->lsh_n > 0 && p->mb_count) lshadow_pass(f, p);
        bind_pass(f, p);
        draw_3d(f, p);
        S.fcolor = NULL;
        if (p->mirror) { arc__tex_build_mips(&arc__textures[p->target]); continue; }   /* 0.8.7: its mip levels (blur by roughness) */
        if (p->target && p->post[ARC__POST_ON] > 0 && pset_for(p->target, false)) {   /* 0.8.2: a target's own post */
            soft_target_post(f, pi);
            continue;
        }
        if (!p->target && p->post[ARC__POST_ON] > 0) {   /* the screen's 2D comes after post; ssao uses the last camera that drew 3D */
            post = p->post; if (!post_pass || p->mb_count || p->imm_count) post_pass = p;
            continue;
        }
        draw_2d(f, p);
    }
    if (post) {
        soft_post(post, post_pass);
        if (!f->targets_only) soft_post_end(f, post, post_pass, 0, f->pass_count - 1);
    }
}
static bool soft_read(uint8_t *rgba, int w, int h) {
    if (!S.screen || w != S.w || h != S.h) return false;
    memcpy(rgba, S.screen, (size_t)w * h * 4); return true;
}
/* 0.10.30 GPU-resident instance buffers: here, plain CPU arrays */
static struct sib_fwd g_sib[ARC__MAX_IBUFS];
static struct sib_fwd *soft_sib(uint32_t id) { return id < ARC__MAX_IBUFS ? &g_sib[id] : NULL; }
static bool soft_tex_read(uint32_t id, uint8_t *rgba, int w, int h) {   /* 0.10.45 */
    const arc__tex_rec *t = &arc__textures[id]; if (!t->rgba || t->w != w || t->h != h) return false;
    memcpy(rgba, t->rgba, (size_t)w * (size_t)h * 4); return true;
}
static bool soft_ibuf_create(uint32_t id, int cap) {
    if (id >= ARC__MAX_IBUFS || cap < 1) return false;
    free(g_sib[id].d); g_sib[id].d = (arc__instance *)calloc((size_t)cap, sizeof(arc__instance)); g_sib[id].cap = g_sib[id].d ? cap : 0;
    return g_sib[id].d != NULL;
}
static void soft_ibuf_update(uint32_t id, int first, const arc__instance *inst, int n) {
    if (id >= ARC__MAX_IBUFS || !g_sib[id].d || first < 0 || first + n > g_sib[id].cap) return;
    memcpy(g_sib[id].d + first, inst, sizeof(arc__instance) * (size_t)n);
}
static void soft_ibuf_destroy(uint32_t id) { if (id < ARC__MAX_IBUFS) { free(g_sib[id].d); g_sib[id].d = NULL; g_sib[id].cap = 0; } }
const arc__backend arc__backend_soft = { "soft", soft_init, soft_shutdown, soft_mesh_create, soft_mesh_update, soft_mesh_destroy, soft_tex_create,
    soft_target_create, soft_tex_destroy, soft_tex_set_smooth, soft_tex_update, soft_render, soft_read, NULL, NULL, NULL, NULL,
    soft_ibuf_create, soft_ibuf_update, soft_ibuf_destroy, soft_tex_read };   /* compressed: decoded on the CPU; arrays: the layers sampled */

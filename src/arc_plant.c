/* ARC 0.10.78 plants made in code: arc_plant_make (one mesh, a shared 512 x 512 picture of leaves and bark, two simpler versions) and arc_flora
 * (a terrain's worth of them as scatters). Everything comes from the seed, the same on every machine. Leaves are cards cut out by the picture's
 * alpha, lit as if they were the round crown they stand for (their normals point out of it), and darker low and inside. Vertex alpha 0.75 or
 * less = wood: it bends with the tree but does not flutter (ARC__SWAY_SRC). Included after arc_terrain.c. */

typedef struct { arc_vertex *v; uint32_t *i; int nv, ni, cv, ci; uint32_t rng; } pl_mesh;
static float pl_r(pl_mesh *b) { uint32_t x = b->rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; b->rng = x; return (float)(x & 0xFFFFFFu) / 16777216.0f; }
static uint32_t pl_fork(pl_mesh *b, uint32_t k) {   /* 0.10.80 a stream of its own for a part, whatever the parts before it used: every version of a plant has the same branches. Gives the old one back to b->rng after */
    uint32_t was = b->rng; b->rng = (was ^ (k + 1) * 0x9E3779B1u) * 2654435761u; b->rng ^= b->rng >> 15; if (!b->rng) b->rng = 1;
    pl_r(b); pl_r(b); return was;
}
static float pl_rr(pl_mesh *b, float lo, float hi) { return lo + (hi - lo) * pl_r(b); }
static uint32_t pl_mix(uint32_t a, uint32_t b, float t, float k) {   /* a towards b by t, times k */
    uint32_t o = 0; t = arc_clampf(t, 0, 1); for (int s = 16; s >= 0; s -= 8) o |= (uint32_t)arc_clampf(((float)(a >> s & 255) * (1 - t) + (float)(b >> s & 255) * t) * k + 0.5f, 0, 255) << s;
    return o;
}
static int pl_v(pl_mesh *b, arc_v3 p, arc_v3 n, uint32_t rgb, bool wood, float u, float v) {
    if (b->nv == b->cv) { b->cv = b->cv ? b->cv * 2 : 512; b->v = (arc_vertex *)realloc(b->v, sizeof(arc_vertex) * (size_t)b->cv); }
    uint32_t c = arc_vcol(rgb); if (wood) c = (c & 0xFFFFFFu) | 0xBF000000u;
    b->v[b->nv] = (arc_vertex){ p.x, p.y, p.z, n.x, n.y, n.z, c, u, v }; return b->nv++;
}
static void pl_tri(pl_mesh *b, int x, int y, int z) {
    if (b->ni + 3 > b->ci) { b->ci = b->ci ? b->ci * 2 : 1024; b->i = (uint32_t *)realloc(b->i, sizeof(uint32_t) * (size_t)b->ci); }
    b->i[b->ni++] = (uint32_t)x; b->i[b->ni++] = (uint32_t)y; b->i[b->ni++] = (uint32_t)z;
}

/* ---- the picture: four quarters of 256: 0 a spray of round leaves, 1 needles, 2 a frond, 3 bark (its last 32 rows plain white) ---- */
static float PL_IMG(int q, float u, float v, float *uv) { uv[0] = ((float)(q & 1) + 0.02f + 0.96f * u) * 0.5f; uv[1] = ((float)(q >> 1) + 0.02f + 0.96f * v) * 0.5f; return 0; }
#define PL_WHITE_U 0.75f
#define PL_WHITE_V 0.97f
static void pl_dab(float *A, float *L, float cx, float cy, float dx, float dy, float len, float wid, float shade, bool vein) {   /* one leaf in a 256 x 256 quarter, from (cx, cy) along (dx, dy) */
    float r = len + 2; int x0 = arc_maxi((int)(cx - r), 2), x1 = arc_mini((int)(cx + r) + 1, 253), y0 = arc_maxi((int)(cy - r), 2), y1 = arc_mini((int)(cy + r) + 1, 253);
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        float ex = (float)x + 0.5f - cx, ey = (float)y + 0.5f - cy, t = (ex * dx + ey * dy) / len, s = (ex * -dy + ey * dx); if (t <= 0 || t >= 1) continue;
        float w = wid * 2.6f * sqrtf(t) * (1 - t) * (1.0f + 0.35f * t), in = arc_clampf(w - fabsf(s) + 0.5f, 0, 1); if (in <= 0) continue;
        float k = shade * (0.86f + 0.14f * t) * (vein && fabsf(s) < 0.8f ? 1.14f : 1) * (s > 0 ? 1.0f : 0.9f); size_t o = (size_t)y * 256 + (size_t)x; L[o] += (k - L[o]) * in; A[o] = arc_maxf(A[o], in);
    }
}
static arc_texture pl_picture(void) {
    static arc_texture t; if (t.id && arc__textures[t.id].used) return t;
    pl_mesh b; memset(&b, 0, sizeof b); b.rng = 0x51ED270Bu; uint8_t *px = (uint8_t *)arc__xalloc(512 * 512 * 4); float *A = (float *)arc__xalloc(sizeof(float) * 65536), *L = (float *)arc__xalloc(sizeof(float) * 65536);
    for (int q = 0; q < 4; q++) {
        for (int i = 0; i < 65536; i++) { A[i] = 0; L[i] = 0.8f; }
        if (q == 0) for (int i = 0; i < 95; i++) {   /* leaves pointing outwards, the outer ones first */
            float a = pl_r(&b) * ARC_TAU, d = (1 - (float)i / 95) * 88 + pl_r(&b) * 10, w = pl_rr(&b, -0.7f, 0.7f); pl_dab(A, L, 128 + cosf(a) * d, 128 + sinf(a) * d, cosf(a + w), sinf(a + w), pl_rr(&b, 24, 34), pl_rr(&b, 10, 14), pl_rr(&b, 0.62f, 1), true);
        } else if (q == 1) {   /* a branch from the left middle to the right, needles both ways, twigs with needles of their own */
            for (int tw = 0; tw < 13; tw++) {
                float t0 = tw ? (float)((tw + 1) / 2) / 7.5f : 0, sd = tw & 1 ? 1.0f : -1.0f, ln = tw ? 118 * (1 - t0) * (0.5f + 0.5f * arc_minf(t0 * 5, 1)) + 12 : 246, ang = tw ? sd * 0.75f : 0, dx = cosf(ang), dy = sinf(ang), ox = 5 + t0 * 236, oy = 128;
                for (float s = 0; s < ln; s += 4.2f) for (int z = -1; z <= 1; z += 2) { float a = ang + (float)z * pl_rr(&b, 0.6f, 1.0f); pl_dab(A, L, ox + dx * s, oy + dy * s, cosf(a), sinf(a), pl_rr(&b, 13, 20), 1.15f, pl_rr(&b, 0.6f, 1), false); }
                pl_dab(A, L, ox, oy, dx, dy, ln, 2.4f, 0.55f, false);
            }
        } else if (q == 2) {   /* leaflets along a rib, up the picture (v = 1 the stem) */
            for (int k = 0; k < 27; k++) for (int z = -1; z <= 1; z += 2) { float t0 = (float)k / 27, y = 250 - t0 * 236, ln = 112 * sinf((0.12f + 0.88f * (1 - t0)) * 2.2f) * (0.94f + 0.12f * pl_r(&b)), a = -ARC_PI / 2 + (float)z * (1.15f - 0.5f * t0); pl_dab(A, L, 128, y, cosf(a), sinf(a), arc_maxf(ln, 10), 3.6f, pl_rr(&b, 0.72f, 1), true); }
            pl_dab(A, L, 128, 253, 0, -1, 250, 2.2f, 0.7f, false);
        } else for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {   /* bark: long cracks */
            float n = arc_noise_fbm2((float)x * 0.11f, (float)y * 0.022f, 3, 5), m = arc_noise_value2((float)x * 0.35f, (float)y * 0.12f, 9); A[y * 256 + x] = 1; L[y * 256 + x] = y >= 224 ? 1 : arc_clampf(0.45f + 1.1f * fabsf(n - 0.5f) * 2 + 0.18f * m, 0.3f, 1);
        }
        for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) { uint8_t *o = px + (((q >> 1) * 256 + y) * 512 + (q & 1) * 256 + x) * 4; int i = y * 256 + x; o[0] = o[1] = o[2] = (uint8_t)(L[i] * 255); o[3] = (uint8_t)(A[i] * 255); }
    }
    free(A); free(L); t = arc_texture_create_ex(512, 512, px, ARC_TEX_MESH); free(px); return t;
}

/* ---- parts ---- */
static void pl_tube(pl_mesh *b, arc_v3 p, arc_v3 q, float r0, float r1, int sides, uint32_t c0, uint32_t c1) {   /* a piece of trunk or branch */
    arc_v3 d = arc_v3_norm(arc_v3_sub(q, p)), x = arc_v3_norm(arc_v3_cross(fabsf(d.y) > 0.9f ? arc_v3_make(1, 0, 0) : arc_v3_make(0, 1, 0), d)), y = arc_v3_cross(d, x); int at = b->nv; float uv[2];
    for (int i = 0; i <= sides; i++) {
        float a = (float)i / (float)sides * ARC_TAU; arc_v3 n = arc_v3_add(arc_v3_scale(x, cosf(a)), arc_v3_scale(y, sinf(a)));
        PL_IMG(3, (float)i / (float)sides, 0.80f, uv); pl_v(b, arc_v3_madd(p, n, r0), n, c0, true, uv[0], uv[1]); PL_IMG(3, (float)i / (float)sides, 0.02f, uv); pl_v(b, arc_v3_madd(q, n, r1), n, c1, true, uv[0], uv[1]);
    }
    for (int i = 0; i < sides; i++) { int k = at + i * 2; pl_tri(b, k, k + 2, k + 1); pl_tri(b, k + 1, k + 2, k + 3); }
}
static void pl_card(pl_mesh *b, int q, arc_v3 c, arc_v3 ax, arc_v3 ay, arc_v3 n, float spread, uint32_t lo, uint32_t hi) {   /* a picture on a quad round c; spread: how round it is lit */
    int at = b->nv; float uv[2];
    for (int i = 0; i < 4; i++) { float u = (float)(i & 1), v = (float)(i >> 1); arc_v3 e = arc_v3_add(arc_v3_scale(ax, u - 0.5f), arc_v3_scale(ay, 0.5f - v)); PL_IMG(q, u, v, uv); pl_v(b, arc_v3_add(c, e), arc_v3_norm(arc_v3_madd(n, e, spread)), v < 0.5f ? hi : lo, false, uv[0], uv[1]); }
    pl_tri(b, at, at + 2, at + 1); pl_tri(b, at + 1, at + 2, at + 3);
}
static arc_v3 pl_dir(pl_mesh *b) { float z = pl_rr(b, -1, 1), a = pl_r(b) * ARC_TAU, r = sqrtf(arc_maxf(1 - z * z, 0)); return arc_v3_make(r * cosf(a), z, r * sinf(a)); }
/* a ball of leaves: n cards near its surface. mid and ref: the whole crown, for light and shade */
static void pl_ball(pl_mesh *b, arc_v3 c, float r, int n, float size, arc_v3 mid, float ref, uint32_t leaf, uint32_t leaf2) {
    uint32_t was = pl_fork(b, 1);
    for (int i = 0; i < n; i++) {
        arc_v3 d = pl_dir(b); if (d.y < -0.35f) d.y *= -0.6f;
        d = arc_v3_norm(d); arc_v3 p = arc_v3_madd(c, d, r * (0.45f + 0.5f * sqrtf(pl_r(b)))), out = arc_v3_sub(p, mid); out.y *= 1.1f;
        float far_out = arc_clampf(arc_v3_len(out) / ref, 0, 1), up = arc_clampf((p.y - mid.y) / ref * 0.5f + 0.5f, 0, 1), k = (0.52f + 0.27f * far_out + 0.30f * up) * pl_rr(b, 0.88f, 1.1f), a = pl_r(b) * ARC_TAU;
        arc_v3 n0 = arc_v3_norm(arc_v3_add(arc_v3_norm(out), arc_v3_scale(d, 0.6f))), f = arc_v3_norm(arc_v3_add(n0, arc_v3_scale(pl_dir(b), 0.7f))), x = arc_v3_norm(arc_v3_cross(fabsf(f.y) > 0.9f ? arc_v3_make(1, 0, 0) : arc_v3_make(0, 1, 0), f)), y = arc_v3_cross(f, x);
        float s = size * pl_rr(b, 0.8f, 1.2f); arc_v3 ax = arc_v3_scale(arc_v3_add(arc_v3_scale(x, cosf(a)), arc_v3_scale(y, sinf(a))), s), ay = arc_v3_scale(arc_v3_sub(arc_v3_scale(y, cosf(a)), arc_v3_scale(x, sinf(a))), s);
        pl_card(b, 0, p, ax, ay, n0, 0.8f / arc_maxf(ref, 0.01f), pl_mix(leaf, leaf2, up * 0.7f, k), pl_mix(leaf, leaf2, up * 0.7f + 0.3f * pl_r(b), k * 1.06f));
    }
    b->rng = was; pl_r(b);
}
static void pl_frond(pl_mesh *b, arc_v3 p, float yaw, float len, float wid, float rise, float drop, int segs, uint32_t lo, uint32_t hi) {   /* an arching strip of leaflets */
    arc_v3 f = arc_v3_make(cosf(yaw), 0, sinf(yaw)), sd = arc_v3_make(-f.z, 0, f.x); int at = b->nv; float uv[2];
    for (int i = 0; i <= segs; i++) {
        float t = (float)i / (float)segs; arc_v3 q = arc_v3_madd(p, f, len * t * (1 - 0.18f * t * t)); q.y += len * (rise * t - drop * t * t); arc_v3 n = arc_v3_norm(arc_v3_make(f.x * 0.35f * t, 1, f.z * 0.35f * t));
        for (int s = 0; s < 3; s++) { float e = (float)s - 1; arc_v3 v = arc_v3_madd(q, sd, e * wid * 0.5f); v.y -= fabsf(e) * wid * 0.16f; PL_IMG(2, (float)s * 0.5f, 1 - t, uv); pl_v(b, v, arc_v3_norm(arc_v3_madd(n, sd, e * 0.45f)), pl_mix(lo, hi, t, s == 1 ? 0.85f : 1), false, uv[0], uv[1]); }
    }
    for (int i = 0; i < segs; i++) for (int s = 0; s < 2; s++) { int k = at + i * 3 + s; pl_tri(b, k, k + 1, k + 3); pl_tri(b, k + 1, k + 4, k + 3); }
}
static void pl_blade(pl_mesh *b, arc_v3 p, float yaw, float h, float wid, float bend, int segs, uint32_t lo, uint32_t hi) {   /* a leaf of grass; lit as the ground is */
    arc_v3 f = arc_v3_make(cosf(yaw), 0, sinf(yaw)), sd = arc_v3_make(-f.z, 0, f.x), n = arc_v3_norm(arc_v3_make(f.x * 0.25f, 1, f.z * 0.25f)); int at = b->nv;
    for (int i = 0; i <= segs; i++) {
        float t = (float)i / (float)segs, w = wid * 0.5f * (1 - t * t * 0.85f); arc_v3 q = arc_v3_madd(p, f, bend * h * t * t); q.y += h * t * (1 - 0.35f * bend * t); uint32_t c = pl_mix(lo, hi, t, 0.55f + 0.45f * t);
        if (i == segs) pl_v(b, q, n, c, false, PL_WHITE_U, PL_WHITE_V); else { pl_v(b, arc_v3_madd(q, sd, -w), n, c, false, PL_WHITE_U, PL_WHITE_V); pl_v(b, arc_v3_madd(q, sd, w), n, c, false, PL_WHITE_U, PL_WHITE_V); }
    }
    for (int i = 0; i < segs; i++) { int k = at + i * 2; if (i == segs - 1) pl_tri(b, k, k + 1, k + 2); else { pl_tri(b, k, k + 1, k + 2); pl_tri(b, k + 1, k + 3, k + 2); } }
}
static void pl_limb(pl_mesh *b, arc_v3 p, arc_v3 d, float len, float r, int depth, int sides, uint32_t bark) {   /* bare branches */
    arc_v3 q = arc_v3_madd(p, d, len); pl_tube(b, p, q, r, r * 0.6f, sides, bark, bark); if (depth <= 0) return;
    int n = 2 + (pl_r(b) < 0.5f); for (int i = 0; i < n; i++) { uint32_t was = pl_fork(b, (uint32_t)i); arc_v3 e = arc_v3_norm(arc_v3_add(arc_v3_add(d, arc_v3_scale(pl_dir(b), 0.75f)), arc_v3_make(0, 0.15f, 0))); pl_limb(b, arc_v3_lerp(p, q, i ? pl_rr(b, 0.55f, 0.95f) : 1), e, len * pl_rr(b, 0.55f, 0.75f), r * 0.55f, depth - 1, arc_maxi(sides - 1, 3), bark); b->rng = was; }
}

/* ---- the kinds ---- */
static const struct { float h, lean, flutter; bool pushed; uint32_t leaf, leaf2, bark, flower; float lod1, lod2; } PL_KIND[ARC_PLANT_COUNT] = {
    /* grass */     { 0.45f, 0.55f, 0.03f,  true,  0x3E6B24, 0x8FB04A, 0,        0,        0.045f, 0.02f },
    /* flowers */   { 0.40f, 0.45f, 0.03f,  true,  0x3E6B24, 0x86A848, 0,        0,        0.045f, 0.02f },
    /* reeds */     { 1.60f, 0.30f, 0.01f,  true,  0x4A6428, 0xA8AC5C, 0x6A4426, 0,        0.10f,  0.05f },
    /* fern */      { 0.60f, 0.25f, 0.03f,  true,  0x2F5A20, 0x6FA03A, 0,        0,        0.07f,  0.03f },
    /* bush */      { 1.30f, 0.14f, 0.012f, true,  0x35602A, 0x7DA244, 0x5A4630, 0,        0.12f,  0.05f },
    /* broadleaf */ { 8.00f, 0.07f, 0.005f, false, 0x3A6628, 0x86A83E, 0x6B5540, 0,        0.30f,  0.12f },
    /* birch */     { 9.00f, 0.09f, 0.005f, false, 0x4E7A30, 0xA4BC50, 0xD8D4C8, 0,        0.30f,  0.12f },
    /* conifer */   { 11.0f, 0.05f, 0.003f, false, 0x2C5430, 0x6A9448, 0x5A4232, 0,        0.30f,  0.12f },
    /* palm */      { 7.00f, 0.10f, 0.008f, false, 0x3C6A24, 0x90B044, 0x8A7050, 0,        0.25f,  0.10f },
    /* deadwood */  { 5.00f, 0.03f, 0.0f,   false, 0,        0,        0x8A7C6C, 0,        0.25f,  0.10f } };
static arc_mesh pl_build(const arc_plant_desc *d, int lvl) {
    pl_mesh b; memset(&b, 0, sizeof b); b.rng = (d->seed + 1) * 2654435761u ^ (uint32_t)(d->kind + 3) * 0x9E3779B1u; if (!b.rng) b.rng = 1;
    for (int i = 0; i < 4; i++) pl_r(&b);
    float H = d->height > 0 ? d->height : PL_KIND[d->kind].h, full = d->fullness > 0 ? arc_clampf(d->fullness, 0.2f, 3) : 1; uint32_t leaf = d->leaf ? d->leaf : PL_KIND[d->kind].leaf, leaf2 = d->leaf2 ? d->leaf2 : d->leaf ? pl_mix(d->leaf, 0xFFFFFF, 0.15f, 1.15f) : PL_KIND[d->kind].leaf2, bark = d->bark ? d->bark : PL_KIND[d->kind].bark;
    static const float LESS[3] = { 1, 0.5f, 0.2f }, WIDE[3] = { 1, 1.4f, 2.2f }; float less = LESS[lvl], wide = WIDE[lvl]; int sides = lvl == 0 ? 7 : lvl == 1 ? 5 : 3; arc_v3 O = arc_v3_make(0, 0, 0);
    switch (d->kind) {
    case ARC_PLANT_GRASS: case ARC_PLANT_FLOWERS: default: {
        bool fl = d->kind == ARC_PLANT_FLOWERS; int n = arc_maxi((int)((fl ? 9.0f : 16.0f) * full * less), 3); float R = H * 0.55f;
        for (int i = 0; i < n; i++) { float a = pl_r(&b) * ARC_TAU, r = R * sqrtf(pl_r(&b)), h = H * pl_rr(&b, 0.55f, 1) * (fl ? 0.8f : 1); pl_blade(&b, arc_v3_make(cosf(a) * r, -0.03f * H, sinf(a) * r), a + pl_rr(&b, -1, 1), h, H * 0.075f * arc_minf(1 / less, 3.5f), pl_rr(&b, 0.15f, 0.7f), lvl ? 1 : 2, leaf, pl_mix(leaf2, leaf, 0.35f * pl_r(&b), 1)); }
        if (!fl) break;
        static const uint32_t FL[5] = { 0xF4F0E8, 0xF2C430, 0xC84A6A, 0x7A6AD0, 0xE8743A }; uint32_t col = d->flower ? d->flower : FL[d->seed % 5]; int heads = arc_maxi((int)(6 * full * less), 2); b.rng = (d->seed + 7) * 2654435761u | 1u; pl_r(&b);
        for (int i = 0; i < heads; i++) {
            float a = pl_r(&b) * ARC_TAU, r = R * sqrtf(pl_r(&b)), h = H * pl_rr(&b, 0.7f, 1), rd = H * 0.13f * wide * pl_rr(&b, 0.8f, 1.2f); arc_v3 p = arc_v3_make(cosf(a) * r, 0, sinf(a) * r), t = arc_v3_make(p.x, h, p.z), n = arc_v3_norm(arc_v3_make(pl_rr(&b, -0.5f, 0.5f), 1, pl_rr(&b, -0.5f, 0.5f))), x = arc_v3_norm(arc_v3_cross(n, arc_v3_make(0, 0, 1))), z = arc_v3_cross(x, n);
            if (!lvl) pl_blade(&b, p, a, h, H * 0.03f, 0, 1, leaf, leaf2);
            int petals = lvl ? 4 : 10, c = pl_v(&b, t, n, pl_mix(0xE8B020, col, d->seed % 5 == 1 ? 0.6f : 0, 1), false, PL_WHITE_U, PL_WHITE_V); for (int k = 0; k <= petals; k++) { float e = (float)k / (float)petals * ARC_TAU, q = lvl || !(k & 1) ? rd : rd * 0.55f; arc_v3 v = arc_v3_add(t, arc_v3_add(arc_v3_scale(x, cosf(e) * q), arc_v3_scale(z, sinf(e) * q))); v = arc_v3_madd(v, n, rd * 0.25f); pl_v(&b, v, n, pl_mix(col, 0xFFFFFF, 0.15f, 1), false, PL_WHITE_U, PL_WHITE_V); }
            for (int k = 0; k < petals; k++) pl_tri(&b, c, c + 1 + k, c + 2 + k);
        }
    } break;
    case ARC_PLANT_REEDS: {
        int n = arc_maxi((int)(14 * full * less), 3); for (int i = 0; i < n; i++) {
            float a = pl_r(&b) * ARC_TAU, r = H * 0.22f * sqrtf(pl_r(&b)), h = H * pl_rr(&b, 0.6f, 1); arc_v3 p = arc_v3_make(cosf(a) * r, -0.05f * H, sinf(a) * r); bool stalk = i % 4 == 0;
            pl_blade(&b, p, a, h, H * (stalk ? 0.01f : 0.022f) * arc_minf(1 / less, 3.5f), stalk ? 0.05f : pl_rr(&b, 0.1f, 0.4f), lvl ? 1 : 3, leaf, leaf2);
            if (stalk && lvl < 2) { arc_v3 t = arc_v3_make(p.x + cosf(a) * 0.045f * h, p.y + h * 0.9f, p.z + sinf(a) * 0.045f * h); pl_tube(&b, t, arc_v3_make(t.x, t.y + H * 0.11f, t.z), H * 0.013f, H * 0.011f, 4, bark, bark); }
        }
    } break;
    case ARC_PLANT_FERN: { int n = arc_maxi((int)(9 * full), 4), step = lvl == 2 ? 2 : 1; for (int i = 0; i < n; i += step) { uint32_t was = pl_fork(&b, (uint32_t)i); pl_frond(&b, O, ((float)i + 0.6f * pl_r(&b)) / (float)n * ARC_TAU, H * pl_rr(&b, 1.0f, 1.35f), H * 0.55f * (lvl == 2 ? 1.4f : 1), 1.5f, 1.25f * pl_rr(&b, 0.85f, 1.1f), lvl == 0 ? 4 : lvl == 1 ? 3 : 2, leaf, leaf2); b.rng = was; } } break;
    case ARC_PLANT_BUSH: {
        if (lvl == 2) { less = 0.35f; wide = 1.55f; }
        arc_v3 mid = arc_v3_make(0, H * 0.35f, 0); int n = 4; for (int i = 0; i < n; i++) { float a = ((float)i + pl_r(&b)) / (float)n * ARC_TAU, r = H * (i ? 0.38f : 0.1f), s = H * pl_rr(&b, 0.36f, 0.46f); pl_ball(&b, arc_v3_make(cosf(a) * r, s * (i ? 0.75f : 1.15f), sinf(a) * r), s, arc_maxi((int)(17 * full * less), 4), H * 0.42f * wide, mid, H * 0.8f, leaf, leaf2); }
    } break;
    case ARC_PLANT_BROADLEAF: case ARC_PLANT_BIRCH: {
        bool bi = d->kind == ARC_PLANT_BIRCH; float R0 = H * (bi ? 0.017f : 0.034f), th = H * (bi ? 0.80f : 0.52f), cr = H * (bi ? 0.17f : 0.27f); arc_v3 p = arc_v3_make(0, -0.03f * H, 0); arc_v3 kn[5]; float kr[5];
        int segs = lvl == 2 ? 1 : 4; float a0 = pl_r(&b) * ARC_TAU, bow = H * pl_rr(&b, 0.01f, 0.04f); uint32_t bk2 = pl_mix(bark, 0, 0, 0.92f);
        for (int i = 0; i <= 4; i++) { float t = (float)i / 4; kn[i] = i ? arc_v3_make(cosf(a0 + t * 2) * bow * sinf(t * 3), th * t, sinf(a0 + t * 2) * bow * sinf(t * 3)) : p; kr[i] = R0 * (i ? 1 - 0.62f * t : 1.45f); }
        if (segs == 1) pl_tube(&b, kn[0], kn[4], kr[0], kr[4], sides, bark, bk2); else for (int i = 0; i < 4; i++) pl_tube(&b, kn[i], kn[i + 1], kr[i], kr[i + 1], sides, bark, bk2);
        int nb = bi ? 8 : 7; arc_v3 mid = arc_v3_make(0, H * (bi ? 0.62f : 0.63f), 0); float ref = H * (bi ? 0.38f : 0.36f);
        for (int i = 0; i < nb; i++) {   /* the balls of leaf, each at the end of a branch; the last on top */
            float t = (float)i / (float)(nb - 1), a = a0 + (float)i * 2.4f + pl_rr(&b, -0.3f, 0.3f), y = bi ? H * (0.38f + 0.52f * t) : H * (i < 4 ? 0.52f : 0.70f) + H * pl_rr(&b, -0.03f, 0.04f), r = bi ? cr * (0.9f - 0.55f * t) : (i < 4 ? cr * 0.95f : cr * 0.55f), s = bi ? cr * (0.95f - 0.35f * t) : cr * pl_rr(&b, 0.72f, 0.9f);
            if (i == nb - 1) { r = 0; y = H - s * 0.8f; }
            arc_v3 c = arc_v3_make(cosf(a) * r, y, sinf(a) * r); float from = arc_clampf((c.y - r * 0.9f) / th, 0.35f, 0.98f); int ki = arc_clampi((int)(from * 4), 0, 3); arc_v3 q = arc_v3_lerp(kn[ki], kn[ki + 1], from * 4 - (float)ki); float kq = kr[ki] * 0.55f;
            if (lvl < 2) { arc_v3 m = arc_v3_lerp(q, c, 0.55f); m.y -= r * 0.12f; pl_tube(&b, q, m, kq, kq * 0.6f, arc_maxi(sides - 2, 3), bark, bk2); if (!lvl) pl_tube(&b, m, c, kq * 0.6f, kq * 0.25f, 3, bark, bk2); }
            pl_ball(&b, c, s, arc_maxi((int)((bi ? 17.0f : 26.0f) * full * less), 3), cr * (bi ? 0.72f : 0.66f) * wide, mid, ref, leaf, leaf2);
        }
    } break;
    case ARC_PLANT_CONIFER: {
        float R0 = H * 0.02f, low = H * pl_rr(&b, 0.10f, 0.17f), wd = H * 0.235f; pl_tube(&b, arc_v3_make(0, -0.03f * H, 0), arc_v3_make(0, H * 0.97f, 0), R0, R0 * 0.12f, sides, bark, bark);
        int nw = 17; for (int w = 0; w < nw; w += lvl == 2 && w ? 2 : 1) { uint32_t was = pl_fork(&b, (uint32_t)w);
            float t = (float)w / (float)nw; t = t * (1.45f - 0.45f * t); float y = low + (H * 0.95f - low) * t, len = wd * powf(1 - t, 0.85f) + H * 0.035f; int n = lvl == 0 ? arc_maxi((int)((8 - 3 * t) * full), 4) : lvl == 1 ? 4 : 3; float a0 = pl_r(&b) * ARC_TAU;
            for (int i = 0; i < n; i++) {   /* (a card takes the same numbers in every version) */
                float a = a0 + ((float)i + pl_rr(&b, -0.2f, 0.2f)) / (float)n * ARC_TAU, ln = len * pl_rr(&b, 0.85f, 1.12f), dr = 0.50f - 0.55f * t + pl_rr(&b, -0.06f, 0.06f), rl = (i & 1 ? 1.0f : -1.0f) * pl_rr(&b, 0.3f, 0.85f); arc_v3 f = arc_v3_norm(arc_v3_make(cosf(a), -dr, sinf(a))), s = arc_v3_norm(arc_v3_cross(f, arc_v3_make(sinf(a) * rl, 1, -cosf(a) * rl))), n0 = arc_v3_norm(arc_v3_make(cosf(a), 0.75f, sinf(a)));
                float wi = ln * 0.9f * (lvl == 2 ? 2.1f : lvl == 1 ? 1.45f : 1); arc_v3 from = arc_v3_make(0, y, 0); int at = b.nv; float uv[2]; float k = pl_rr(&b, 0.85f, 1.08f);
                for (int q = 0; q < 6; q++) { float u = (float)(q >> 1) * 0.5f, v = (float)(q & 1); arc_v3 p = arc_v3_madd(arc_v3_madd(from, f, ln * u), s, (v - 0.5f) * wi); p.y += ln * (0.16f * u * (1 - u) * 4 * 0.5f); PL_IMG(1, u, v, uv); pl_v(&b, p, arc_v3_norm(arc_v3_madd(n0, s, (v - 0.5f) * 0.8f)), pl_mix(leaf, leaf2, u * 0.75f + 0.2f * t, k * (0.5f + 0.5f * u)), false, uv[0], uv[1]); }
                for (int q = 0; q < 2; q++) { int z = at + q * 2; pl_tri(&b, z, z + 1, z + 2); pl_tri(&b, z + 1, z + 3, z + 2); }
            }
            b.rng = was;
        }
        for (int i = 0; i < 2; i++) pl_card(&b, 1, arc_v3_make(0, H * 0.95f, 0), arc_v3_make(0, H * 0.11f, 0), i ? arc_v3_make(H * 0.045f, 0, 0) : arc_v3_make(0, 0, H * 0.045f), arc_v3_make(0, 1, 0), 0, leaf2, leaf2);
    } break;
    case ARC_PLANT_PALM: {
        float a = pl_r(&b) * ARC_TAU, bow = H * pl_rr(&b, 0.06f, 0.2f), R0 = H * 0.022f; int segs = lvl == 0 ? 6 : lvl == 1 ? 3 : 2; arc_v3 p = arc_v3_make(0, -0.03f * H, 0); float top = H * 0.86f;
        for (int i = 1; i <= segs; i++) { float t = (float)i / (float)segs; arc_v3 q = arc_v3_make(cosf(a) * bow * t * t, top * t, sinf(a) * bow * t * t); pl_tube(&b, p, q, R0 * (1.25f - 0.5f * (t - 1.0f / (float)segs)), R0 * (1.25f - 0.5f * t), sides, bark, pl_mix(bark, 0, 0, 0.85f)); p = q; }
        int n = arc_maxi((int)((lvl == 2 ? 8 : 15) * full), 5); for (int i = 0; i < n; i++) { uint32_t was = pl_fork(&b, (uint32_t)i); float up = i % 3 == 0 ? 0.75f : i % 3 == 1 ? 0.4f : 0.1f; pl_frond(&b, p, ((float)i * 2.4f) + pl_rr(&b, -0.2f, 0.2f), H * 0.40f * pl_rr(&b, 0.85f, 1.1f), H * 0.13f * (lvl == 2 ? 1.5f : 1), up, 0.95f, lvl == 0 ? 5 : 3, pl_mix(leaf, 0, 0, 0.8f), leaf2); b.rng = was; }
        if (!lvl) for (int i = 0; i < 4; i++) { float e = a + (float)i * 1.6f; arc_v3 c = arc_v3_make(p.x + cosf(e) * R0 * 1.9f, p.y - R0 * 1.4f, p.z + sinf(e) * R0 * 1.9f); pl_tube(&b, c, arc_v3_make(c.x, c.y + R0 * 1.1f, c.z), R0 * 0.75f, R0 * 0.75f, 5, 0x6A4A2C, 0x7A5A38); pl_tube(&b, arc_v3_make(c.x, c.y - R0 * 0.5f, c.z), c, R0 * 0.2f, R0 * 0.75f, 5, 0x5A3E24, 0x6A4A2C); }
    } break;
    case ARC_PLANT_DEADWOOD: pl_limb(&b, arc_v3_make(0, -0.03f * H, 0), arc_v3_norm(arc_v3_make(pl_rr(&b, -0.12f, 0.12f), 1, pl_rr(&b, -0.12f, 0.12f))), H * 0.42f, H * 0.032f, lvl == 2 ? 2 : 3, sides, bark); break;
    }
    arc_mesh m = arc_mesh_create(b.v, b.nv, b.i, b.ni); free(b.v); free(b.i); if (!m.id) return m;
    arc_mesh_set_texture(m, pl_picture()); arc_mesh_set_double_sided(m, true); arc_mesh_set_sway(m, PL_KIND[d->kind].lean, PL_KIND[d->kind].flutter, PL_KIND[d->kind].pushed);
    if (d->kind <= ARC_PLANT_FERN) arc_mesh_set_cast_shadow(m, false);
    return m;
}
arc_mesh arc_plant_make(const arc_plant_desc *d) {
    arc_plant_desc q; memset(&q, 0, sizeof q); if (d) q = *d;
    if ((int)q.kind < 0 || q.kind >= ARC_PLANT_COUNT) q.kind = ARC_PLANT_GRASS;
    arc_mesh m = pl_build(&q, 0); if (!m.id) return m;
    arc_mesh_set_lod(m, 1, pl_build(&q, 1), PL_KIND[q.kind].lod1); arc_mesh_set_lod(m, 2, pl_build(&q, 2), PL_KIND[q.kind].lod2); arc_mesh_set_lod_fade(m, true);
    if (q.kind >= ARC_PLANT_REEDS) { arc_mesh_set_cutout(m, q.kind >= ARC_PLANT_BROADLEAF ? 128 : 64); if (q.kind == ARC_PLANT_REEDS || q.kind == ARC_PLANT_BUSH || (q.kind >= ARC_PLANT_BROADLEAF && q.kind <= ARC_PLANT_CONIFER)) cut_skip(m); }   /* 0.10.81: the simpler version of a palm, a fern or a dead tree is close to the full one; of the others the picture is closer */
    return m;
}
void arc_plant_destroy(arc_mesh m) {
    if (!mesh_ok(m)) return;
    uint32_t l[3] = { scene_lod_mesh(m.id, 1), scene_lod_mesh(m.id, 2), scene_lod_mesh(m.id, 3) };
    arc_mesh_destroy(m); for (int i = 0; i < 3; i++) if (l[i]) arc_mesh_destroy((arc_mesh){ l[i] });
}

/* ---- a landscape's worth ---- */
enum { FL_TREE, FL_BUSH, FL_GRASS, FL_REED };
typedef struct { arc_plant_kind kind; int what, variants; float per_100, clump, smin, smax, slope; uint32_t leaf, leaf2, tint, tint2; } fl_row;   /* per_100: in 100 square metres, in a group's middle */
static const fl_row FL_ROW[ARC_FLORA_COUNT][8] = {
    /* meadow */   { { ARC_PLANT_BROADLEAF, FL_TREE, 2, 0.35f, 0.97f, 0.8f, 1.25f, 24, 0, 0, 0xFFFFFF, 0xE4F0C8 }, { ARC_PLANT_BUSH, FL_BUSH, 2, 0.8f, 0.9f, 0.7f, 1.2f, 30, 0, 0, 0xFFFFFF, 0xE0ECC0 },
                     { ARC_PLANT_GRASS, FL_GRASS, 3, 260, 0.35f, 0.7f, 1.3f, 38, 0, 0, 0xFFFFFF, 0xF0E8B0 }, { ARC_PLANT_FLOWERS, FL_GRASS, 4, 26, 0.9f, 0.8f, 1.2f, 32, 0, 0, 0xFFFFFF, 0xF0F0E0 }, { ARC_PLANT_REEDS, FL_REED, 2, 90, 0.6f, 0.7f, 1.2f, 40, 0, 0, 0xFFFFFF, 0xF0E0B0 } },
    /* woodland */ { { ARC_PLANT_BROADLEAF, FL_TREE, 3, 2.6f, 0.92f, 0.75f, 1.3f, 30, 0, 0, 0xFFFFFF, 0xDCE8C0 }, { ARC_PLANT_BIRCH, FL_TREE, 2, 1.1f, 0.85f, 0.75f, 1.2f, 30, 0, 0, 0xFFFFFF, 0xF0F0D0 }, { ARC_PLANT_BUSH, FL_BUSH, 2, 2.2f, 0.8f, 0.6f, 1.3f, 34, 0, 0, 0xFFFFFF, 0xD8E4B8 },
                     { ARC_PLANT_FERN, FL_BUSH, 2, 12, 0.92f, 0.7f, 1.4f, 36, 0, 0, 0xFFFFFF, 0xE0ECC0 }, { ARC_PLANT_GRASS, FL_GRASS, 3, 210, 0.45f, 0.7f, 1.3f, 38, 0, 0, 0xFFFFFF, 0xE8E4A8 }, { ARC_PLANT_FLOWERS, FL_GRASS, 3, 10, 0.95f, 0.8f, 1.1f, 30, 0, 0, 0xFFFFFF, 0xF0F0E0 }, { ARC_PLANT_REEDS, FL_REED, 2, 90, 0.6f, 0.7f, 1.2f, 40, 0, 0, 0xFFFFFF, 0xF0E0B0 } },
    /* pinewood */ { { ARC_PLANT_CONIFER, FL_TREE, 4, 3.6f, 0.9f, 0.6f, 1.35f, 36, 0, 0, 0xFFFFFF, 0xDCE8D8 }, { ARC_PLANT_BIRCH, FL_TREE, 1, 0.4f, 0.95f, 0.6f, 0.9f, 30, 0, 0, 0xFFFFFF, 0xF0F0D0 }, { ARC_PLANT_DEADWOOD, FL_TREE, 1, 0.12f, 0.5f, 0.6f, 1.1f, 30, 0, 0, 0xFFFFFF, 0xC8C0B8 }, { ARC_PLANT_FERN, FL_BUSH, 2, 16, 0.9f, 0.7f, 1.3f, 36, 0, 0, 0xFFFFFF, 0xD8E8C0 },
                     { ARC_PLANT_GRASS, FL_GRASS, 3, 150, 0.6f, 0.6f, 1.1f, 38, 0x3A5C28, 0x8A9C50, 0xFFFFFF, 0xE8E0B0 }, { ARC_PLANT_REEDS, FL_REED, 2, 70, 0.6f, 0.7f, 1.1f, 40, 0, 0, 0xFFFFFF, 0xF0E0B0 } },
    /* tropical */ { { ARC_PLANT_PALM, FL_TREE, 4, 1.8f, 0.9f, 0.7f, 1.35f, 28, 0, 0, 0xFFFFFF, 0xF0F0C8 }, { ARC_PLANT_BROADLEAF, FL_TREE, 2, 0.6f, 0.95f, 0.6f, 1, 28, 0x2C6428, 0x70A838, 0xFFFFFF, 0xD8ECC0 }, { ARC_PLANT_BUSH, FL_BUSH, 2, 3, 0.85f, 0.7f, 1.5f, 34, 0x2A6A2C, 0x78B040, 0xFFFFFF, 0xE0F0C0 },
                     { ARC_PLANT_FERN, FL_BUSH, 3, 20, 0.85f, 1.1f, 2.4f, 36, 0x2A6A28, 0x7CB444, 0xFFFFFF, 0xE0F0C0 }, { ARC_PLANT_GRASS, FL_GRASS, 3, 190, 0.6f, 0.8f, 1.6f, 38, 0x36742A, 0x90BC48, 0xFFFFFF, 0xE8F0B0 }, { ARC_PLANT_FLOWERS, FL_GRASS, 3, 12, 0.9f, 0.9f, 1.4f, 32, 0, 0, 0xFFFFFF, 0xF0F0E0 } },
    /* dry */      { { ARC_PLANT_DEADWOOD, FL_TREE, 3, 0.25f, 0.7f, 0.6f, 1.2f, 30, 0, 0, 0xFFFFFF, 0xD8C8B0 }, { ARC_PLANT_BROADLEAF, FL_TREE, 2, 0.16f, 0.9f, 0.45f, 0.75f, 24, 0x5A6430, 0xA8A050, 0xFFFFFF, 0xF0E0B0 }, { ARC_PLANT_BUSH, FL_BUSH, 2, 2, 0.7f, 0.4f, 0.9f, 34, 0x6A6A38, 0xB0A860, 0xFFFFFF, 0xF0E0B0 },
                     { ARC_PLANT_GRASS, FL_GRASS, 3, 110, 0.7f, 0.6f, 1.3f, 38, 0x8A7838, 0xD8C078, 0xFFFFFF, 0xF0E0B0 }, { ARC_PLANT_REEDS, FL_REED, 2, 60, 0.6f, 0.7f, 1.1f, 40, 0, 0, 0xFFFFFF, 0xF0E0B0 } } };
#define FL_MAX 8
#define FL_PARTS 24
typedef struct { bool used; int n; struct { arc_mesh mesh; arc_scatter s; int what; arc_plant_kind kind; } part[FL_PARTS]; } fl_rec;
static fl_rec fl_pool[FL_MAX];
static fl_rec *fl_get(arc_flora f) { return f.id && f.id <= FL_MAX && fl_pool[f.id - 1].used ? &fl_pool[f.id - 1] : NULL; }
arc_flora arc_flora_create(arc_terrain t, const arc_flora_desc *d) {
    arc_flora none = { 0 }; ter_rec *T = ter_get(t); if (!T || !d) { arc_log("arc_flora_create: a terrain and a description"); return none; }
    int at = -1; for (int i = 0; i < FL_MAX && at < 0; i++) if (!fl_pool[i].used) at = i;
    if (at < 0) { arc_log("arc_flora_create: more than %d", FL_MAX); return none; }
    fl_rec *F = &fl_pool[at]; memset(F, 0, sizeof *F); F->used = true; int kind = (int)d->kind >= 0 && d->kind < ARC_FLORA_COUNT ? (int)d->kind : 0; float gd = d->distance > 0 ? d->distance : 55, size = T->size_x * T->size_z;
    for (int r = 0; r < 8 && FL_ROW[kind][r].variants; r++) {
        const fl_row *q = &FL_ROW[kind][r]; float want = q->what == FL_TREE ? d->trees : q->what == FL_BUSH ? d->bushes : d->grass; if (want < 0 || (q->what == FL_REED && !d->water)) continue;
        for (int v = 0; v < q->variants && F->n < FL_PARTS; v++) {
            uint32_t seed = d->seed * 131u + (uint32_t)(r * 17 + v); arc_scatter_desc s; memset(&s, 0, sizeof s);
            s.mesh = arc_plant_make(&(arc_plant_desc){ .kind = q->kind, .seed = seed, .leaf = q->leaf, .leaf2 = q->leaf2 }); if (!s.mesh.id) continue;
            s.density = q->per_100 / 100 / (float)q->variants * (want > 0 ? want : 1); s.density = arc_minf(s.density, 14000000.0f / size); s.layer = q->what == FL_REED ? -1 : d->layer; s.scale_min = q->smin; s.scale_max = q->smax; s.slope_max = q->slope; s.tint = q->tint; s.tint2 = q->tint2; s.seed = seed + 1;
            s.align = q->what == FL_GRASS ? 0.7f : 0; s.clump = q->clump; s.clump_size = q->what == FL_TREE || q->kind == ARC_PLANT_FERN ? 42.0f : q->kind == ARC_PLANT_FLOWERS ? 14.0f : 22.0f; s.clump_seed = q->what == FL_TREE || q->kind == ARC_PLANT_FERN ? d->seed + 5 + (q->kind == ARC_PLANT_BIRCH ? 3u : 0u) : d->seed + 9 + (uint32_t)(r * 3 + (q->kind == ARC_PLANT_FLOWERS ? v : 0));
            s.min_weight = q->what == FL_TREE ? 0.6f : 0.5f; s.draw_distance = q->what == FL_TREE ? gd * 6 : q->what == FL_GRASS ? gd : gd * 2.5f;
            if (q->what == FL_REED) { s.height_min = d->water_y - 0.45f; s.height_max = d->water_y + 0.12f; } else { s.height_min = d->water ? d->water_y + (q->what == FL_TREE ? 0.7f : 0.25f) : -1e9f; s.height_max = q->what == FL_TREE && d->height_max != 0 ? d->height_max : 1e9f; }
            s.keep_off_count = arc_clampi(d->keep_off_count, 0, 16); memcpy(s.keep_off, d->keep_off, sizeof s.keep_off); if (q->what == FL_TREE) for (int i = 0; i < s.keep_off_count; i++) s.keep_off[i].y += 1.5f;   /* (crowns) */
            int k = F->n++; F->part[k].mesh = s.mesh; F->part[k].what = q->what; F->part[k].kind = q->kind; F->part[k].s = arc_scatter_create(t, &s);
        }
    }
    return (arc_flora){ (uint32_t)at + 1 };
}
void arc_flora_destroy(arc_flora f) { fl_rec *F = fl_get(f); if (!F) return; for (int i = 0; i < F->n; i++) { arc_scatter_destroy(F->part[i].s); arc_plant_destroy(F->part[i].mesh); } memset(F, 0, sizeof *F); }
void arc_flora_rebuild(arc_flora f) { fl_rec *F = fl_get(f); if (F) for (int i = 0; i < F->n; i++) arc_scatter_rebuild(F->part[i].s); }
void arc_flora_draw(arc_flora f) { fl_rec *F = fl_get(f); if (F) for (int i = 0; i < F->n; i++) arc_scatter_draw(F->part[i].s); }
int arc_flora_count(arc_flora f) { fl_rec *F = fl_get(f); int n = 0; if (F) for (int i = 0; i < F->n; i++) n += arc_scatter_count(F->part[i].s); return n; }
int arc_flora_tree_count(arc_flora f) { fl_rec *F = fl_get(f); int n = 0; if (F) for (int i = 0; i < F->n; i++) if (F->part[i].what == FL_TREE) n += arc_scatter_count(F->part[i].s); return n; }
arc_flora_trunk arc_flora_tree(arc_flora f, int i) {
    arc_flora_trunk t; memset(&t, 0, sizeof t); fl_rec *F = fl_get(f); if (!F || i < 0) return t;
    for (int p = 0; p < F->n; p++) {
        if (F->part[p].what != FL_TREE) continue;
        int n = arc_scatter_count(F->part[p].s); if (i >= n) { i -= n; continue; }
        arc_m4 m = arc_scatter_matrix(F->part[p].s, i); float s = sqrtf(m.m[4] * m.m[4] + m.m[5] * m.m[5] + m.m[6] * m.m[6]), h = PL_KIND[F->part[p].kind].h * s; static const float R[ARC_PLANT_COUNT] = { 0, 0, 0, 0, 0, 0.034f, 0.017f, 0.02f, 0.027f, 0.032f };
        t.pos = arc_v3_make(m.m[12], m.m[13], m.m[14]); t.height = h; t.radius = R[F->part[p].kind] * h; return t;
    }
    return t;
}

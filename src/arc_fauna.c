/* ARC 0.10.83 animals: arc_animal_make (one mesh a kind, made here) and arc_fauna_* (herds, flocks and shoals that live on a terrain). Bodies are tubes of rings;
 * uv.x says which part a vertex belongs to (0 body, 1 leg or wing, 2 neck and head, 3 tail), uv.y how it moves (a leg's place in the step, how far along the neck).
 * A vertex() moves them: the draw's tint carries the step's phase, how far they swing, and a pose (head down, wings folded), so any number of one kind is a
 * single batch. The rules use only + - * / and arc_ maths, with a random stream of their own: the same on every machine. Included after arc_river.c. */
enum { FA_LAND, FA_BIRD, FA_FISH };
#define FA_MAX 4
#define FA_GROUPS 256   /* 16 in the description, the rest from its scene */
#define FA_LOOKS 3
/* size: metres (back or wing height; a fish's length); leg: hip; stride: metres a full step at a walk; far_: how far away it is still drawn, x size */
static const struct { const char *name; int how; float size, leg, stride, walk, run, gap, shy, radius; int usual; } FA_KIND[ARC_ANIMAL_COUNT] = {
    /* deer   */ { "deer",   FA_LAND, 1.05f, 0.66f, 1.10f, 1.1f, 11.0f, 2.6f, 20, 0.45f, 8 },
    /* sheep  */ { "sheep",  FA_LAND, 0.85f, 0.38f, 0.75f, 0.8f, 5.5f,  1.6f, 9,  0.42f, 12 },
    /* cow    */ { "cow",    FA_LAND, 1.40f, 0.68f, 1.30f, 0.9f, 5.5f,  3.4f, 7,  0.75f, 7 },
    /* horse  */ { "horse",  FA_LAND, 1.55f, 0.92f, 1.70f, 1.5f, 13.0f, 3.6f, 13, 0.70f, 6 },
    /* wolf   */ { "wolf",   FA_LAND, 0.72f, 0.42f, 0.90f, 1.5f, 10.0f, 2.2f, 8,  0.35f, 4 },
    /* rabbit */ { "rabbit", FA_LAND, 0.22f, 0.08f, 0.45f, 0.9f, 7.5f,  1.4f, 11, 0.14f, 6 },
    /* gull   */ { "gull",   FA_BIRD, 0.62f, 0.10f, 0.30f, 0.5f, 10.0f, 5.0f, 12, 0.20f, 9 },
    /* crow   */ { "crow",   FA_BIRD, 0.46f, 0.08f, 0.25f, 0.5f, 9.0f,  1.2f, 13, 0.16f, 10 },
    /* duck   */ { "duck",   FA_BIRD, 0.42f, 0.04f, 0.50f, 0.6f, 12.0f, 1.3f, 9,  0.18f, 7 },
    /* fish   */ { "fish",   FA_FISH, 0.34f, 0.00f, 0.60f, 0.9f, 4.5f,  0.5f, 5,  0.08f, 26 } };

/* ---- the bodies ---- */
typedef struct { arc_vertex v[4000]; uint32_t ix[16000]; int nv, ni; uint32_t seed; } fa_mesh;
typedef struct { float y, z, rx, ry; uint32_t top, low; } fa_ring;   /* a ring's middle (x: the tube's own), half width and height; colours above and below */
static uint32_t fa_mix(uint32_t a, uint32_t b, float t) { return pl_mix(a, b, t, 1); }
static float fa_noise(const fa_mesh *b, arc_v3 p, float f) { return arc_noise_value2(p.x * f + p.y * f * 0.7f + 31, p.z * f + p.y * f * 0.9f + 17, b->seed); }
/* a closed tube through rings in the y z plane at x (which may drift by lean a ring); part, how: uv; how2: at its end */
static void fa_tube(fa_mesh *b, const fa_ring *r, int n, int seg, float x, float lean, float part, float how, float how2) {
    int first = b->nv; if (b->nv + n * seg + 2 > 4000 || b->ni + n * seg * 6 > 16000) return;
    for (int i = 0; i < n; i++) {
        const fa_ring *p = &r[i ? i - 1 : 0], *q = &r[i < n - 1 ? i + 1 : n - 1]; float dy = q->y - p->y, dz = q->z - p->z, l = arc_maxf(arc_sqrtf(dy * dy + dz * dz), 1e-6f); dy /= l; dz /= l;   /* along; across is (-dz.. up) */
        for (int k = 0; k < seg; k++) {
            float a = (float)k / (float)seg * ARC_TAU, c = arc_cosf(a), s = arc_sinf(a); arc_vertex *v = &b->v[b->nv++]; memset(v, 0, sizeof *v);
            v->px = x + lean * (float)i + c * r[i].rx; v->py = r[i].y + s * r[i].ry * dz; v->pz = r[i].z - s * r[i].ry * dy; v->color = arc_vcol(fa_mix(r[i].low, r[i].top, s * 1.6f + 0.6f)); v->u = part; v->v = how + (how2 - how) * (float)i / (float)(n - 1);
        }
    }
    for (int i = 0; i + 1 < n; i++) for (int k = 0; k < seg; k++) { uint32_t a = (uint32_t)(first + i * seg + k), c = (uint32_t)(first + i * seg + (k + 1) % seg), u = (uint32_t)seg; uint32_t t[6] = { a, c, a + u, c, c + u, a + u }; memcpy(b->ix + b->ni, t, sizeof t); b->ni += 6; }
    for (int e = 0; e < 2; e++) { const fa_ring *q = &r[e ? n - 1 : 0]; arc_vertex *v = &b->v[b->nv++]; memset(v, 0, sizeof *v); v->px = x + (e ? lean * (float)(n - 1) : 0); v->py = q->y; v->pz = q->z; v->color = arc_vcol(q->top); v->u = part; v->v = e ? how2 : how; uint32_t m = (uint32_t)(b->nv - 1), o = (uint32_t)(first + (e ? (n - 1) * seg : 0)); for (int k = 0; k < seg; k++) { uint32_t p = o + (uint32_t)k, z = o + (uint32_t)((k + 1) % seg); b->ix[b->ni++] = m; b->ix[b->ni++] = e ? p : z; b->ix[b->ni++] = e ? z : p; } }
}
static void fa_quad(fa_mesh *b, arc_v3 p0, arc_v3 p1, arc_v3 p2, arc_v3 p3, uint32_t c0, uint32_t c1, float part, float how) {   /* a flat piece, drawn from both sides (p0 p1 near the body) */
    if (b->nv + 4 > 4000 || b->ni + 6 > 16000) return;
    arc_v3 p[4] = { p0, p1, p2, p3 }; uint32_t f = (uint32_t)b->nv; for (int i = 0; i < 4; i++) { arc_vertex *v = &b->v[b->nv++]; memset(v, 0, sizeof *v); v->px = p[i].x; v->py = p[i].y; v->pz = p[i].z; v->color = arc_vcol(i < 2 ? c0 : c1); v->u = part; v->v = how; }
    uint32_t t[6] = { f, f + 1, f + 2, f, f + 2, f + 3 }; memcpy(b->ix + b->ni, t, sizeof t); b->ni += 6;
}
typedef struct { float back, hip, len, rx, ry, leg, neck, up, headl, headr, ear, tail; uint32_t coat, belly, sock, face, hair; } fa_four;   /* up: the neck's angle above level */
static void fa_quadruped(fa_mesh *b, arc_animal_kind kind, int look, float *pivot) {
    static const fa_four F[6] = {
        /* deer   */ { 1.05f, 0.66f, 1.16f, 0.155f, 0.200f, 0.034f, 0.54f, 0.95f, 0.30f, 0.072f, 0.17f, 0.13f, 0x9A6A3C, 0xD8C0A0, 0x6E4A2C, 0x8A5C34, 0xF0E8DC },
        /* sheep  */ { 0.85f, 0.38f, 0.96f, 0.285f, 0.280f, 0.036f, 0.29f, 0.60f, 0.26f, 0.078f, 0.13f, 0.16f, 0xD2C8B4, 0xB4A890, 0x3A322C, 0x3A322C, 0xEDE6D6 },
        /* cow    */ { 1.40f, 0.68f, 1.75f, 0.310f, 0.360f, 0.070f, 0.55f, 0.32f, 0.46f, 0.125f, 0.17f, 0.80f, 0xD0C8BC, 0xC4B8AC, 0xB8AEA2, 0xD0C8BC, 0x4A3A30 },
        /* horse  */ { 1.55f, 0.92f, 1.55f, 0.235f, 0.285f, 0.052f, 0.74f, 0.90f, 0.52f, 0.098f, 0.15f, 0.75f, 0x7A4A28, 0x8E5E3A, 0x2A2220, 0x6E4224, 0x2A1E18 },
        /* wolf   */ { 0.72f, 0.40f, 0.90f, 0.120f, 0.165f, 0.031f, 0.22f, 0.62f, 0.27f, 0.082f, 0.13f, 0.42f, 0x77726C, 0xC8C0B4, 0x9A9288, 0x8A847C, 0x4E4A48 },
        /* rabbit */ { 0.21f, 0.08f, 0.27f, 0.064f, 0.072f, 0.014f, 0.06f, 0.75f, 0.085f, 0.031f, 0.10f, 0.03f, 0x9A8468, 0xDCD0BC, 0x8A765C, 0x927C60, 0xF4F0E8 } };
    static const uint32_t COAT[6][FA_LOOKS] = { { 0x9A6A3C, 0x8A5A34, 0xA87848 }, { 0xD2C8B4, 0xC2B69E, 0x4A423C }, { 0xD0C8BC, 0x7A4228, 0x2E2A28 }, { 0x7A4A28, 0x3A2A22, 0xC8B8A0 }, { 0x77726C, 0x5C5854, 0x9A948A }, { 0x9A8468, 0x7C6A54, 0xB8A488 } };
    fa_four f = F[kind]; uint32_t coat = COAT[kind][look];
    if (look) { f.belly = fa_mix(coat, f.belly, kind == ARC_ANIMAL_COW || kind == ARC_ANIMAL_SHEEP ? 0.15f : 0.6f); f.face = kind == ARC_ANIMAL_SHEEP ? f.face : fa_mix(coat, 0x201810, 0.12f); }
    if (kind == ARC_ANIMAL_HORSE && look == 2) f.hair = 0xF0E8D8;
    f.coat = coat; float mid = f.back - f.ry, h = f.len * 0.5f; bool rabbit = kind == ARC_ANIMAL_RABBIT, sheep = kind == ARC_ANIMAL_SHEEP;
    fa_ring r[12]; static const float AT[9] = { -1, -0.93f, -0.72f, -0.38f, 0, 0.36f, 0.68f, 0.90f, 1 }, WIDE[9] = { 0.28f, 0.66f, 0.97f, 0.95f, 0.98f, 0.98f, 0.92f, 0.66f, 0.30f }, TALL[9] = { 0.30f, 0.66f, 0.94f, 0.92f, 0.97f, 1.0f, 1.0f, 0.78f, 0.36f }, LIFT[9] = { 0.10f, 0.08f, 0.05f, 0, -0.03f, 0, 0.04f, 0.10f, 0.16f };
    for (int i = 0; i < 9; i++) { r[i].z = AT[i] * h; r[i].y = mid + LIFT[i] * f.ry * 2 + (rabbit ? (i < 4 ? 0.25f : 0) * f.ry : 0); r[i].rx = f.rx * WIDE[i] * (rabbit && i < 4 ? 1.2f : 1); r[i].ry = f.ry * TALL[i] * (rabbit && i < 4 ? 1.2f : 1); r[i].top = f.coat; r[i].low = f.belly; }
    fa_ring fine[17]; for (int i = 0; i < 17; i++) { const fa_ring *q = &r[i / 2], *e = &r[arc_mini(i / 2 + 1, 8)], *a = &r[arc_maxi(i / 2 - 1, 0)], *c2 = &r[arc_mini(i / 2 + 2, 8)]; fine[i] = *q; if (i & 1) { fine[i].y = (9 * (q->y + e->y) - a->y - c2->y) / 16; fine[i].z = (q->z + e->z) * 0.5f; fine[i].rx = (9 * (q->rx + e->rx) - a->rx - c2->rx) / 16; fine[i].ry = (9 * (q->ry + e->ry) - a->ry - c2->ry) / 16; } }
    int body0 = b->nv; fa_tube(b, fine, 17, 16, 0, 0, 0, 0, 0);
    for (int i = body0; i < b->nv; i++) {   /* wool, patches */
        arc_vertex *v = &b->v[i]; arc_v3 p = { v->px, v->py, v->pz }; if (sheep) { float n = 0.90f + 0.24f * fa_noise(b, p, 9); v->px *= n; v->py = mid + (v->py - mid) * n; v->color = arc_vcol(fa_mix(f.coat, 0x8A8272, (1.05f - n) * 2.2f)); }
        if (kind == ARC_ANIMAL_COW && look == 0 && fa_noise(b, arc_v3_make(p.x * 1.4f, p.y, p.z), 2.6f) > 0.46f + 0.2f * arc_clampf((mid - p.y) / f.ry, 0, 1)) v->color = arc_vcol(0x241F1D);
    }
    /* neck and head: one tube that bends into the head, so it can be lowered as a whole */
    float c = arc_cosf(f.up), s = arc_sinf(f.up), nz = h * 0.80f, ny = mid + f.ry * 0.38f, hz = nz + c * f.neck, hy = ny + s * f.neck, dn = rabbit ? 0.15f : 0.55f, hc = arc_cosf(dn), hs = arc_sinf(dn); pivot[0] = ny; pivot[1] = nz; pivot[2] = hy; pivot[3] = hz;
    { float need = ny - 0.95f * f.headl - 0.03f * f.back, N = arc_maxf(f.neck, need / 0.97f); pivot[4] = f.up + arc_acosf(arc_clampf(need / N, -1, 1)) * -1 + ARC_PI / 2; pivot[5] = N / f.neck - 1; }   /* head down: the neck's turn (and a little stretch) that brings the muzzle to the grass, the head hanging */
    float thick = f.headr * (kind == ARC_ANIMAL_HORSE ? 1.5f : kind == ARC_ANIMAL_COW ? 1.7f : sheep ? 1.7f : kind == ARC_ANIMAL_WOLF ? 1.45f : 1.35f);
    r[0] = (fa_ring){ ny - s * f.ry * 0.3f, nz - c * f.ry * 0.5f, thick * 1.15f, thick * 1.6f, f.coat, f.belly }; r[1] = (fa_ring){ ny + s * f.neck * 0.45f, nz + c * f.neck * 0.45f, thick * 0.8f, thick * 1.12f, f.coat, f.coat }; r[2] = (fa_ring){ hy - s * f.headr * 0.5f, hz - c * f.headr * 0.4f, thick * 0.66f, thick * 0.80f, f.coat, f.coat };
    fa_tube(b, r, 3, 8, 0, 0, 2, 0, 0.9f);
    static const float HL[6] = { -0.22f, -0.05f, 0.22f, 0.55f, 0.88f, 1.0f }, HR[6] = { 0.45f, 0.95f, 1.0f, 0.66f, 0.52f, 0.24f }; uint32_t nose = kind == ARC_ANIMAL_COW ? 0xC09A8C : 0x2A2422;
    for (int i = 0; i < 6; i++) { r[i].z = hz + hc * HL[i] * f.headl; r[i].y = hy - hs * HL[i] * f.headl; r[i].rx = f.headr * HR[i] * 0.86f; r[i].ry = f.headr * HR[i] * 1.08f; r[i].top = i < 5 ? f.face : nose; r[i].low = i < 4 ? fa_mix(f.face, f.belly, sheep ? 0 : 0.5f) : i == 4 ? fa_mix(f.face, nose, 0.5f) : nose; }
    fa_tube(b, r, 6, 8, 0, 0, 2, 0.9f, 1);
    for (int e = -1; e <= 1; e += 2) {   /* eyes, ears, horns and antlers */
        float sd = (float)e, ez = hz + hc * f.headl * 0.2f, ey = hy - hs * f.headl * 0.2f + f.headr * 0.32f, er = f.headr * 0.17f; fa_ring q[4] = { { ey, ez - er, er * 0.4f, er * 0.5f, 0x0C0A0A, 0x0C0A0A }, { ey, ez, er, er, 0x0C0A0A, 0x0C0A0A }, { ey, ez + er, er * 0.4f, er * 0.5f, 0x0C0A0A, 0x0C0A0A } }; fa_tube(b, q, 3, 5, sd * f.headr * 0.74f, 0, 2, 1, 1);
        float top = hy + f.headr * 0.75f, bk = hz - hc * f.headl * 0.06f, out = sd * f.headr * 0.5f; bool upright = rabbit || kind == ARC_ANIMAL_HORSE || kind == ARC_ANIMAL_WOLF; arc_v3 tip = upright ? arc_v3_make(out * 1.5f, top + f.ear, bk - f.ear * (rabbit ? 0.35f : 0.1f)) : arc_v3_make(out + sd * f.ear, top + f.ear * (kind == ARC_ANIMAL_DEER ? 0.45f : -0.12f), bk - f.ear * 0.2f); float w = f.ear * (rabbit ? 0.17f : kind == ARC_ANIMAL_WOLF ? 0.34f : 0.26f);
        { fa_ring o[4]; static const float ET[4] = { 0, 0.35f, 0.72f, 1 }, EW[4] = { 0.7f, 1, 0.68f, 0.08f }; float x0 = out, y0 = top - f.headr * 0.22f; uint32_t dark = fa_mix(f.face, 0x201814, 0.45f);
          for (int i = 0; i < 4; i++) { o[i].y = y0 + (tip.y - y0) * ET[i]; o[i].z = bk + (tip.z - bk) * ET[i]; o[i].rx = w * EW[i] * (upright ? 0.75f : 0.5f); o[i].ry = w * EW[i] * (upright ? 0.95f : 0.8f); o[i].top = o[i].low = i > 2 ? dark : f.face; } fa_tube(b, o, 4, 6, x0, (tip.x - x0) / 3, 2, 1, 1); }
        if (kind == ARC_ANIMAL_COW) { fa_ring o[4] = { { top - 0.02f, bk, 0.026f, 0.026f, 0xE8DCC0, 0xE8DCC0 }, { top + 0.03f, bk + 0.02f, 0.022f, 0.022f, 0xE8DCC0, 0xE8DCC0 }, { top + 0.10f, bk + 0.05f, 0.014f, 0.014f, 0xC8B898, 0xC8B898 }, { top + 0.17f, bk + 0.05f, 0.004f, 0.004f, 0x5A4A3A, 0x5A4A3A } }; fa_tube(b, o, 4, 5, out, sd * 0.045f, 2, 1, 1); }
        if (kind == ARC_ANIMAL_DEER && look == 0) {   /* a stag */
            uint32_t k = 0x8A6E4C; fa_ring o[5] = { { top - 0.02f, bk, 0.016f, 0.016f, k, k }, { top + 0.14f, bk - 0.09f, 0.014f, 0.014f, k, k }, { top + 0.30f, bk - 0.12f, 0.012f, 0.012f, k, k }, { top + 0.44f, bk - 0.04f, 0.009f, 0.009f, k, k }, { top + 0.54f, bk + 0.06f, 0.003f, 0.003f, 0xE0D0B0, 0xE0D0B0 } }; fa_tube(b, o, 5, 5, out, sd * 0.055f, 2, 1, 1);
            for (int t = 1; t < 4; t++) { fa_ring g[3] = { { o[t].y, o[t].z, 0.009f, 0.009f, k, k }, { o[t].y + 0.07f, o[t].z + 0.08f, 0.007f, 0.007f, k, k }, { o[t].y + 0.15f, o[t].z + 0.11f, 0.002f, 0.002f, 0xE0D0B0, 0xE0D0B0 } }; fa_tube(b, g, 3, 4, out + sd * 0.055f * (float)t, sd * 0.012f, 2, 1, 1); }
        }
    }
    if (kind == ARC_ANIMAL_HORSE) for (int i = 0; i < 6; i++) { int at = b->nv; float t0 = (float)i / 6, t1 = (float)(i + 1) / 6, a = thick * (1.55f - 0.8f * t0), a1 = thick * (1.55f - 0.8f * t1); arc_v3 p0 = { 0.012f, ny + s * f.neck * t0 + c * a * 0.72f, nz + c * f.neck * t0 - s * a * 0.72f }, p1 = { 0.012f, ny + s * f.neck * t1 + c * a1 * 0.72f, nz + c * f.neck * t1 - s * a1 * 0.72f }; arc_v3 d = { thick * 0.75f, -0.12f, -0.06f }; fa_quad(b, p0, p1, arc_v3_add(p1, d), arc_v3_add(p0, d), f.hair, f.hair, 2, t0); d = arc_v3_make(-0.024f, 0.05f, -0.05f); fa_quad(b, p0, p1, arc_v3_add(p1, d), arc_v3_add(p0, d), f.hair, f.hair, 2, t0);  for (int k = at; k < b->nv; k++) b->v[k].v = ((k - at) & 3) == 1 || ((k - at) & 3) == 2 ? t1 : t0; }
    /* legs: hip to foot; the hind ones with a hock */
    for (int k = 0; k < 4; k++) {
        bool hind = k > 1; float sd = k & 1 ? 1.0f : -1.0f, z = hind ? -h * 0.76f : h * 0.66f, x = sd * f.rx * 0.60f, t = f.leg, base = f.hip + f.ry * 0.6f, step = hind ? (k & 1 ? 0.06f : 0.56f) : (k & 1 ? 0.5f : 0.0f), hock = hind ? -f.hip * 0.13f : 0; if (rabbit) step = hind ? 0.5f : (k & 1 ? 0.06f : 0); uint32_t foot = kind == ARC_ANIMAL_WOLF || rabbit ? f.sock : 0x221C1A, thigh = f.coat;
        uint32_t knee = sheep ? f.sock : fa_mix(thigh, f.sock, 0.4f); float th = f.ry * (hind ? 0.62f : 0.44f), tw = f.rx * 0.36f;   /* the top of a leg: as deep as the flank, flat across, inside the body's side */
        fa_ring q[8] = { { base + f.ry * 0.25f, z, tw * 0.5f, th * 0.6f, thigh, thigh }, { f.hip + f.ry * 0.45f, z, tw * 1.05f, th, thigh, thigh }, { f.hip * 0.98f, z + (hind ? f.hip * 0.03f : 0), arc_maxf(tw * 0.85f, t * 1.3f), arc_maxf(th * 0.72f, t * 1.6f), thigh, thigh }, { f.hip * 0.66f, z + hock * 0.4f, t * 1.15f, t * 1.5f, knee, knee }, { f.hip * 0.44f, z + hock, t * 1.02f, t * 1.2f, f.sock, f.sock }, { f.hip * 0.14f, z + hock * 0.35f, t * 0.80f, t * 0.9f, f.sock, f.sock }, { f.hip * 0.07f, z + hock * 0.3f + t * 0.3f, t * 1.1f, t * 1.4f, foot, foot }, { 0, z + hock * 0.3f + t * 0.5f, t * 1.2f, t * 1.6f, foot, foot } };
        { int at = b->nv; fa_tube(b, q, 8, 8, x, 0, 1, step, step); for (; at < b->nv; at++) b->v[at].py = arc_maxf(b->v[at].py, 0); }   /* flat soles */
    }
    /* the tail */
    { float ty = mid + f.ry * 0.62f, tz = -h * 0.96f, l = f.tail, bushy = kind == ARC_ANIMAL_WOLF ? 0.060f : kind == ARC_ANIMAL_HORSE ? 0.062f : kind == ARC_ANIMAL_COW ? 0.02f : l * 0.28f; bool hang = kind == ARC_ANIMAL_COW || kind == ARC_ANIMAL_HORSE; uint32_t a = hang ? f.hair : rabbit ? 0xF4F0E8 : f.coat, e = kind == ARC_ANIMAL_DEER || rabbit ? 0xF4F0E8 : hang ? f.hair : fa_mix(f.coat, 0x201C1A, 0.4f);
      if (kind == ARC_ANIMAL_COW) a = f.coat;
      float dz = hang ? -0.16f : -l * 0.75f, dy = hang ? -l : -l * 0.6f; fa_ring q[5] = { { ty, tz + 0.04f, bushy * 0.7f, bushy * 0.7f, a, a }, { ty + dy * 0.12f, tz + dz * 0.45f, bushy, bushy, a, a }, { ty + dy * 0.42f, tz + dz * 0.85f, bushy * 1.1f, bushy * 1.1f, a, e }, { ty + dy * 0.78f, tz + dz, bushy * (kind == ARC_ANIMAL_COW ? 1.0f : 0.9f), bushy * (kind == ARC_ANIMAL_COW ? 1.0f : 0.9f), e, e }, { ty + dy, tz + dz * 1.02f, bushy * (kind == ARC_ANIMAL_COW ? 2.2f : 0.15f), bushy * (kind == ARC_ANIMAL_COW ? 2.2f : 0.15f), e, e } }; fa_tube(b, q, 5, 6, 0, 0, 3, 0, 1); }
}
static void fa_bird(fa_mesh *b, arc_animal_kind kind, int look) {   /* facing +z, wings out along x; size = half the span */
    int g = kind == ARC_ANIMAL_GULL, d = kind == ARC_ANIMAL_DUCK; float span = FA_KIND[kind].size, L = g ? 0.42f : d ? 0.46f : 0.40f, w = g ? 0.062f : d ? 0.085f : 0.066f; uint32_t back = g ? 0x9AA4AE : d ? (look ? 0x7A6448 : 0x8A8478) : 0x17181C, belly = g ? 0xF6F6F4 : d ? (look ? 0x9A8260 : 0xD0CCC2) : 0x1E1F24, head = g ? 0xF8F8F6 : d ? (look ? 0x6A543A : 0x1E5A34) : 0x121316, beak = g ? 0xE0A828 : d ? 0xD8A030 : 0x26262A, tip = g ? 0x24262A : d ? 0x4A4038 : 0x0E0F12;
    float cy = 0.10f; fa_ring r[8] = { { cy + 0.02f, -L * 0.52f, w * 0.25f, w * 0.18f, back, belly }, { cy + 0.005f, -L * 0.32f, w * 0.72f, w * 0.7f, back, belly }, { cy, -L * 0.06f, w, w * 1.05f, back, belly }, { cy + 0.005f, L * 0.16f, w * 0.92f, w * 0.98f, back, belly }, { cy + 0.04f, L * 0.32f, w * 0.52f, w * 0.56f, d ? 0xE8E4DA : head, d ? 0x6A4430 : belly }, { cy + (d ? 0.10f : 0.055f), L * 0.42f, w * 0.52f, w * 0.56f, head, head }, { cy + (d ? 0.10f : 0.05f), L * 0.52f, w * 0.36f, w * 0.4f, head, head }, { cy + (d ? 0.09f : 0.04f), L * 0.57f, w * 0.14f, w * 0.14f, beak, beak } }; fa_tube(b, r, 8, 9, 0, 0, 0, 0, 0);
    { float y = r[7].y; fa_ring q[3] = { { y, L * 0.55f, w * (d ? 0.26f : 0.15f), w * 0.15f, beak, beak }, { y - 0.004f, L * 0.62f, w * (d ? 0.26f : 0.11f), w * 0.10f, beak, beak }, { y - 0.012f, L * 0.70f, w * (d ? 0.2f : 0.02f), w * 0.03f, beak, beak } }; fa_tube(b, q, 3, 5, 0, 0, 0, 0, 0); }
    for (int e = -1; e <= 1; e += 2) { float sd = (float)e, er = w * 0.10f, ey = r[5].y + w * 0.16f; fa_ring q[3] = { { ey, L * 0.46f, er * 0.4f, er * 0.4f, 0x080808, 0x080808 }, { ey, L * 0.46f + er, er, er, 0x080808, 0x080808 }, { ey, L * 0.46f + 2 * er, er * 0.4f, er * 0.4f, 0x080808, 0x080808 } }; fa_tube(b, q, 3, 4, sd * w * 0.44f, 0, 0, 0, 0); }
    fa_quad(b, arc_v3_make(-w * 0.4f, cy + 0.02f, -L * 0.42f), arc_v3_make(w * 0.4f, cy + 0.02f, -L * 0.42f), arc_v3_make(w * (g ? 1.1f : 0.95f), cy + 0.022f, -L * 0.80f), arc_v3_make(-w * (g ? 1.1f : 0.95f), cy + 0.022f, -L * 0.80f), back, g ? 0xF8F8F6 : tip, 0, 0);
    for (int e = -1; e <= 1; e += 2) {   /* wings: four strips out to a point, swept back */
        float sd = (float)e; static const float X[6] = { 0, 0.22f, 0.45f, 0.68f, 0.88f, 1 }, FR[6] = { 0.20f, 0.30f, 0.34f, 0.22f, 0.02f, -0.16f }, BK[6] = { -0.22f, -0.20f, -0.17f, -0.20f, -0.24f, -0.20f };
        for (int i = 0; i < 5; i++) { float x0 = w * 0.5f + (span - w * 0.5f) * X[i], x1 = w * 0.5f + (span - w * 0.5f) * X[i + 1], cw = L * (g ? 0.62f : d ? 0.66f : 0.84f), y = cy + w * 0.45f; uint32_t c0 = i < 4 ? back : tip, c1 = i < 3 ? back : tip; int at = b->nv;
            fa_quad(b, arc_v3_make(sd * x0, y, FR[i] * cw), arc_v3_make(sd * x0, y - 0.004f, BK[i] * cw), arc_v3_make(sd * x1, y - 0.004f, BK[i + 1] * cw), arc_v3_make(sd * x1, y, FR[i + 1] * cw), c0, c1, 1, 0); for (int k = at; k < b->nv; k++) b->v[k].v = arc_clampf((fabsf(b->v[k].px) - w * 0.5f) / (span - w * 0.5f), 0, 1); }
        if (!d) { uint32_t lc = g ? 0xD8908C : 0x202024; fa_ring q[3] = { { cy - w * 0.7f, -L * 0.05f, 0.006f, 0.006f, lc, lc }, { 0.012f, -L * 0.03f, 0.005f, 0.005f, lc, lc }, { 0.002f, L * 0.05f, 0.014f, 0.004f, lc, lc } }; fa_tube(b, q, 3, 4, sd * w * 0.42f, 0, 3, 0, 1); }
    }
}
static void fa_fish(fa_mesh *b, int look) {   /* facing +z, its middle at y = 0 */
    static const uint32_t C[FA_LOOKS][2] = { { 0x3E6A84, 0xD8E4E8 }, { 0xD87828, 0xF4DCA8 }, { 0x4A6A3A, 0xD8D098 } }; float L = 0.17f; uint32_t t = C[look][0], l = C[look][1], f = fa_mix(t, 0x101418, 0.25f);
    fa_ring r[7] = { { 0, L, 0.006f, 0.006f, t, l }, { 0, L * 0.82f, 0.017f, 0.024f, t, l }, { 0, L * 0.45f, 0.026f, 0.044f, t, l }, { 0, 0, 0.025f, 0.048f, t, l }, { 0, -L * 0.42f, 0.016f, 0.032f, t, l }, { 0, -L * 0.72f, 0.007f, 0.014f, t, l }, { 0, -L * 0.8f, 0.004f, 0.013f, f, f } }; fa_tube(b, r, 7, 8, 0, 0, 0, 0, 0);
    fa_quad(b, arc_v3_make(0, 0.012f, -L * 0.76f), arc_v3_make(0, -0.012f, -L * 0.76f), arc_v3_make(0, -0.055f, -L * 1.1f), arc_v3_make(0, 0.055f, -L * 1.1f), f, t, 0, 0); fa_quad(b, arc_v3_make(0, 0.040f, L * 0.35f), arc_v3_make(0, 0.036f, -L * 0.35f), arc_v3_make(0, 0.062f, -L * 0.42f), arc_v3_make(0, 0.075f, L * 0.05f), f, t, 0, 0);
    for (int e = -1; e <= 1; e += 2) { float s = (float)e; fa_quad(b, arc_v3_make(s * 0.022f, -0.008f, L * 0.45f), arc_v3_make(s * 0.022f, -0.02f, L * 0.36f), arc_v3_make(s * 0.055f, -0.034f, L * 0.12f), arc_v3_make(s * 0.050f, -0.018f, L * 0.2f), f, t, 0, 0); fa_ring q[3] = { { 0.008f, L * 0.74f, 0.002f, 0.002f, 0x060606, 0x060606 }, { 0.008f, L * 0.78f, 0.006f, 0.006f, 0x060606, 0x060606 }, { 0.008f, L * 0.82f, 0.002f, 0.002f, 0x060606, 0x060606 } }; fa_tube(b, q, 3, 5, s * 0.015f, 0, 0, 0, 0); }
}
/* ---- how they move: tint = the step (0..1), how far (0..1), the pose (0..1). forward and side from the vertex's place about the model's middle (the model stands upright) */
#define FA_AXES "  vec2 l = local_pos.xz;\n  vec2 p = position.xz - origin.xz;\n  float q = max(dot(l, l), 0.000001);\n  vec2 cs = vec2(l.x * p.x + l.y * p.y, l.y * p.x - l.x * p.y) / q;\n  vec2 fwd = vec2(cs.y, cs.x);\n  vec2 side = vec2(cs.x, 0 - cs.y);\n  float size = length(cs);\n"
/* m: the part and how it moves; w: how much of it. Bodies made here (and far versions without a texture) keep them in the uv; a model with a texture in its vertex colours:
   red above the middle = leg or wing, below = tail, green = m.y, blue = along the neck */
#define FA_COAT "  vec3 coat = args.xyz;\n  if (coat.x + coat.y + coat.z < 0.01) { coat = vec3(1, 1, 1); }\n"
static const char *const FA_SURF[2] = { "void surface() {\n" FA_COAT "  base = min(vcolor.rgb * coat, 1);\n}\n", "texture skin;\nvoid surface() {\n" FA_COAT "  base = min(tex(skin, uv).rgb * coat, 1);\n}\n" };
static const char *const FA_CODE[2] = { "  vec2 m = uv;\n  float w = 1;\n  if (m.x > 0.55 && m.x < 1.5) {\n    w = saturate((m.x - 0.6) / 0.4);\n    m.x = 1;\n  }\n",
    "  vec2 m = vec2(0, 0);\n  float w = 1;\n  if (vcolor.r > 0.53) {\n    m = vec2(1, vcolor.g);\n    w = vcolor.r * 2 - 1;\n  } else if (vcolor.r < 0.47) {\n    m = vec2(3, 1 - vcolor.r * 2);\n  } else if (vcolor.b > 0.01) {\n    m = vec2(2, vcolor.b);\n  }\n" };
static const char *const FA_SHADER[3] = {
    "param float hip = 0.6;\nparam vec4 neck = vec4(1, 0.4, 1.4, 0.4);\nparam vec2 bend = vec2(1.4, 0);\nparam float hop = 0;\n@"
    "  float ph = tint.r * 2 * PI;\n  float go = tint.g;\n  vec3 d = vec3(0, 0, 0);\n"
    "  if (m.x > 0.5 && m.x < 1.5) {\n"
    "    float k = saturate(1 - local_pos.y / (hip * 1.25));\n    float a = ph + m.y * 2 * PI;\n    float lift = max(cos(a), 0);\n"
    "    d.z = sin(a) * go * hip * 0.62 * k - lift * go * hip * 0.35 * k * (1 - k) * 2;\n    d.y = lift * go * hip * 0.30 * k * k + abs(sin(a)) * go * hip * 0.10 * k * k;\n"
    "  } else if (m.x > 1.5 && m.x < 2.5) {\n"
    "    float a = tint.b * bend.x * smoothstep(0, 0.9, m.y) - go * 0.10 * sin(ph * 2);\n    vec2 at = local_pos.yz;\n    vec2 off = vec2(0, 0);\n"
    "    if (m.y > 0.905) {\n      float h = tint.b * 0.7;\n      vec2 e = at - neck.zw;\n      at = neck.zw;\n      h = tint.b * 0.7 + go * 0.10 * sin(ph * 2);\n      off = vec2(e.x * cos(h) - e.y * sin(h), e.x * sin(h) + e.y * cos(h));\n    }\n"
    "    vec2 r = (at - neck.xy) * (1 + bend.y * tint.b * smoothstep(0, 0.9, m.y));\n"
    "    d.y = neck.x + r.x * cos(a) - r.y * sin(a) + off.x - local_pos.y;\n    d.z = neck.y + r.x * sin(a) + r.y * cos(a) + off.y - local_pos.z;\n"
    "  } else if (m.x > 2.5) {\n    d.x = sin(time * 2.3 + origin.x * 3 + origin.z) * 0.12 * m.y * hip;\n    d.z = 0 - go * go * m.y * hip * 0.4;\n    d.y = go * go * m.y * hip * 0.35;\n  }\n"
    "  if (m.x > 0.5 && m.x < 1.5) { d *= w; }\n  d.y += go * hip * (0.05 + hop) * (0.5 + 0.5 * sin(ph * mix(2, 1, step(0.01, hop))));\n"
    "  position.y += d.y * size;\n  position.xz += fwd * d.z + side * d.x;\n}\n",
    "param float span = 0.6;\nparam float body = 0.06;\n@"
    "  float ph = tint.r * 2 * PI;\n  float amp = tint.g;\n  float fold = tint.b;\n"
    "  if (m.x > 0.5 && m.x < 1.5) {\n"
    "    float k = m.y;\n    float up = (sin(ph) * amp * 0.9 + 0.12) * k + sin(ph - 1.1) * amp * 0.55 * k * k;\n    float s = sign(local_pos.x);\n    float in = abs(local_pos.x) - body * 0.5;\n"
    "    vec3 d = vec3(0 - s * in * (0.18 * amp * abs(sin(ph)) * k), up * span * 0.62, 0);\n"
    "    vec3 f = vec3(0 - s * (in * 0.93 - body * 0.45), 0 - k * 0.03, 0 - local_pos.z * 0.55 - in * 0.42);\n    d = mix(d, f, fold);\n"
    "    position.y += d.y * size;\n    position.xz += fwd * d.z + side * d.x;\n"
    "  } else if (m.x > 2.5) {\n    position.y += (1 - fold) * m.y * 0.07 * size;\n    position.xz += fwd * (0 - (1 - fold) * m.y * 0.10);\n  }\n}\n",
    "param float len = 0.34;\n@"
    "  float k = saturate(0.55 - local_pos.z / len);\n  position.xz += side * (sin(tint.r * 2 * PI + local_pos.z * 9 / len * 0.34) * k * k * (0.05 + 0.13 * tint.g) * len);\n}\n" };
typedef struct { float v[6]; float hip, w; } fa_rig;   /* v: the neck's foot (y, z), the head's joint (y, z), the turn and stretch that lower it */
static arc_shader fa_shader(arc_animal_kind kind, const fa_rig *g, bool textured) {
    int how = FA_KIND[kind].how; const char *t = FA_SHADER[how], *at = strchr(t, '@'); char src[6000]; snprintf(src, sizeof src, "%.*s%svoid vertex() {\n%s%s%s", (int)(at - t), t, FA_SURF[textured], FA_AXES, FA_CODE[textured], at + 1);
    arc_shader S = arc_shader_create(FA_KIND[kind].name, src);
    if (how == FA_LAND) { arc_shader_set(S, "hip", g->hip); arc_shader_set_vec(S, "neck", g->v[0], g->v[1], g->v[2], g->v[3]); arc_shader_set_vec(S, "bend", g->v[4], g->v[5], 0, 0); arc_shader_set(S, "hop", kind == ARC_ANIMAL_RABBIT ? 1.3f : kind == ARC_ANIMAL_DEER ? 0.12f : 0.03f); }
    else if (how == FA_BIRD) { arc_shader_set(S, "span", FA_KIND[kind].size); arc_shader_set(S, "body", g->w); }
    return S;
}
static arc_shader g_fa_sh[ARC_ANIMAL_COUNT];
static struct { arc_mesh m, far_; arc_shader s, fs; bool own; } g_fa_model[ARC_ANIMAL_COUNT][FA_LOOKS];   /* the game's models (arc_animal_model) */
arc_mesh arc_animal_make(arc_animal_kind kind, uint32_t look) {
    arc_mesh none = { 0 }; if ((int)kind < 0 || kind >= ARC_ANIMAL_COUNT) return none;
    fa_mesh *b = (fa_mesh *)arc__xalloc(sizeof *b); b->nv = b->ni = 0; b->seed = look + 11; fa_rig g = { { 1, 0, 1, 0, 1, 0 }, FA_KIND[kind].leg, kind == ARC_ANIMAL_DUCK ? 0.085f : 0.064f }; int l = (int)(look % FA_LOOKS), how = FA_KIND[kind].how;
    if (how == FA_LAND) fa_quadruped(b, kind, l, g.v); else if (how == FA_BIRD) fa_bird(b, kind, l); else fa_fish(b, l);
    arc_mesh m = arc_mesh_create(b->v, b->nv, b->ix, b->ni); free(b); arc_mesh_set_double_sided(m, true);
    arc_shader *S = &g_fa_sh[kind]; if (!S->id || !arc__shaders[S->id].used) *S = fa_shader(kind, &g, false);
    arc_mesh_set_shader(m, *S); return m;
}
/* ---- 0.10.84 anybody's model: which vertex is leg, neck, tail or wing, from the shape alone. It stands on y = 0, faces +z and is as big as it should be ---- */
typedef struct { float lo[3], hi[3], front, hind, belly, back, foot, thick; fa_rig g; float dy, dz, neck, head, nod; } fa_shape;   /* head, nod: from its joint to the muzzle, forward and up */
static bool fa_look_at(arc_animal_kind kind, const arc__mesh_rec *M, fa_shape *S) {
    static const float HEAD[6] = { 0.18f, 0.17f, 0.18f, 0.21f, 0.18f, 0.24f }; memset(S, 0, sizeof *S); if (M->vcount < 20) return false;
    for (int k = 0; k < 3; k++) { S->lo[k] = 1e9f; S->hi[k] = -1e9f; } for (int i = 0; i < M->vcount; i++) { const float *p = &M->v[i].px; for (int k = 0; k < 3; k++) { S->lo[k] = arc_minf(S->lo[k], p[k]); S->hi[k] = arc_maxf(S->hi[k], p[k]); } }
    float H = S->hi[1] - S->lo[1], L = S->hi[2] - S->lo[2], half = arc_maxf(S->hi[0], -S->lo[0]); if (H <= 0 || L <= 0) return false;
    if (FA_KIND[kind].how != FA_LAND) { S->g.w = half * (kind == ARC_ANIMAL_GULL ? 0.12f : kind == ARC_ANIMAL_CROW ? 0.17f : 0.20f); return true; }
    float zs[2] = { 0, 0 }, xs = 0, mid = (S->lo[2] + S->hi[2]) * 0.5f; int n[2] = { 0, 0 };   /* the feet */
    for (int i = 0; i < M->vcount; i++) { const arc_vertex *v = &M->v[i]; if (v->py < S->lo[1] + 0.05f * H) { int f = v->pz > mid; zs[f] += v->pz; n[f]++; xs += fabsf(v->px); } }
    if (!n[0] || !n[1]) return false;
    S->hind = zs[0] / (float)n[0]; S->front = zs[1] / (float)n[1]; S->foot = xs / (float)(n[0] + n[1]); S->belly = 1e9f; S->back = -1e9f; float span = S->front - S->hind;
    for (int i = 0; i < M->vcount; i++) { const arc_vertex *v = &M->v[i]; float t = (v->pz - S->hind) / span; if (t > 0.42f && t < 0.68f) { S->belly = arc_minf(S->belly, v->py); S->back = arc_maxf(S->back, v->py); } }
    S->thick = S->back - S->belly; if (S->thick <= 0 || S->belly < 0.05f * H) return false;
    float my = 0, headl = HEAD[kind] * L; int mn = 0; for (int i = 0; i < M->vcount; i++) if (M->v[i].pz > S->hi[2] - 0.03f * L) { my += M->v[i].py; mn++; }
    my /= (float)arc_maxi(mn, 1); float *g = S->g.v; g[0] = S->back - 0.32f * S->thick; g[1] = S->front + 0.02f * L; g[2] = my + 0.30f * headl; g[3] = S->hi[2] - 0.92f * headl; S->g.hip = S->belly * 1.05f;
    S->dy = g[2] - g[0]; S->dz = g[3] - g[1]; S->neck = arc_sqrtf(S->dy * S->dy + S->dz * S->dz); if (S->neck < 0.02f * L) return false;
    S->head = 0.92f * headl; S->nod = -0.30f * headl; float need = g[0] - 0.95f * headl - 0.02f * S->back, N = arc_maxf(S->neck, need / 0.86f); g[4] = arc_atan2f(S->dy, S->dz) + ARC_PI / 2 - arc_acosf(arc_clampf(need / N, -1, 1)); g[5] = arc_minf(N / S->neck - 1, 0.8f); return true;
}
static void fa_mark(arc_animal_kind kind, const fa_shape *S, arc_vertex *v, bool textured) {
    float leg = 0, step = 0, neck = 0, tail = 0; const float *g = S->g.v;
    if (FA_KIND[kind].how == FA_BIRD) { float half = arc_maxf(S->hi[0], -S->lo[0]), in = (fabsf(v->px) - S->g.w) / (half - S->g.w); if (in > 0) { leg = 1; step = arc_minf(in, 1); } }
    else if (FA_KIND[kind].how == FA_LAND) {
        bool fore = v->pz > (S->front + S->hind) * 0.5f; float x = fabsf(v->px), rump = S->hind - 0.42f * S->thick, high = 1 - se_ss(S->belly * 0.95f, S->belly + 0.5f * S->thick, v->py), zone = S->thick * (fore ? 0.75f : 0.95f), off = fabsf(v->pz - (fore ? S->front : S->hind));
        leg = high * (v->py > S->belly * 0.9f ? 1 - se_ss(0.55f, 1, off / zone) : 1) * se_ss(0.1f, 0.5f, x / S->foot); step = fore ? (v->px > 0 ? 0.5f : 0) : (v->px > 0 ? 0.06f : 0.56f); if (kind == ARC_ANIMAL_RABBIT) step = fore ? (v->px > 0 ? 0.06f : 0) : 0.5f;
        if (v->pz < rump && (x < S->foot * 0.55f || v->pz < rump - 0.25f * S->thick) && v->py > S->belly * 0.25f) { tail = se_ss(0, 1, (rump - v->pz) / arc_maxf(rump - S->lo[2], 1e-3f)); leg = 0; }
        float py = v->py - g[0], pz = v->pz - g[1], t = (py * S->dy + pz * S->dz) / (S->neck * S->neck); neck = arc_clampf(t, 0, 1) * se_ss(g[0] - 0.5f * S->thick, g[0] + 0.05f * S->thick, v->py) * se_ss(S->front - 0.7f * S->thick, S->front, v->pz);
        float hy = v->py - g[2], hz = v->pz - g[3], l2 = S->head * S->head + S->nod * S->nod, e = (hz * S->head + hy * S->nod) / l2, jaw = v->py > S->belly && v->pz > S->front ? se_ss(-0.30f, 0.02f, e) * (1 - se_ss(0.5f, 0.75f, fabsf(hy * S->head - hz * S->nod) / l2)) : 0;   /* e: 0 at the head's joint, 1 at the muzzle */
        neck = arc_maxf(neck, jaw); if ((t >= 0.97f && v->pz > g[1] && v->py > g[0] - 0.1f * S->thick) || jaw >= 0.99f) neck = 1; else neck *= 0.9f;
        if (neck > 0.02f && leg < 0.35f) leg = 0; else if (leg > 0.05f) neck = 0;
    }
    if (textured) { int r = leg > 0.07f ? (int)(127.5f + leg * 127.5f) : tail > 0.07f ? (int)(127.5f - tail * 127.5f) : 128; v->color = 0xFF000000u | (uint32_t)(arc_clampf(neck, 0, 1) * 255 + 0.5f) << 16 | (uint32_t)(step * 255 + 0.5f) << 8 | (uint32_t)r; }
    else if (leg > 0.02f) { v->u = 0.6f + 0.4f * leg; v->v = step; } else if (tail > 0.02f) { v->u = 3; v->v = tail; } else if (neck > 0.01f) { v->u = 2; v->v = neck; } else v->u = v->v = 0;
}
static bool fa_fit(arc_animal_kind kind, arc_mesh m, const fa_shape *S, arc_shader *sh) {
    arc__mesh_rec *M = &arc__meshes[m.id]; bool tex = M->texture != 0; arc_vertex *v = (arc_vertex *)arc__xalloc(sizeof(arc_vertex) * (size_t)M->vcount); memcpy(v, M->v, sizeof(arc_vertex) * (size_t)M->vcount); for (int i = 0; i < M->vcount; i++) fa_mark(kind, S, &v[i], tex);
    arc_mesh_update(m, v, M->vcount); free(v); *sh = fa_shader(kind, &S->g, tex); if (tex) arc_shader_set_texture(*sh, "skin", (arc_texture){ M->texture }); arc_mesh_set_shader(m, *sh); return sh->id != 0;
}
static float fa_area(const arc__mesh_rec *M) { float s = 0; for (int i = 0; i + 2 < M->icount; i += 3) { const arc_vertex *a = &M->v[M->idx[i]], *b = &M->v[M->idx[i + 1]], *c = &M->v[M->idx[i + 2]]; s += arc_v3_len(arc_v3_cross(arc_v3_make(b->px - a->px, b->py - a->py, b->pz - a->pz), arc_v3_make(c->px - a->px, c->py - a->py, c->pz - a->pz))); } return s; }
bool arc_animal_model(arc_animal_kind kind, int look, arc_mesh m, arc_mesh far_) {
    if ((int)kind < 0 || kind >= ARC_ANIMAL_COUNT || look < 0 || look >= FA_LOOKS) return false;
    if (g_fa_model[kind][look].m.id) { arc_shader_destroy(g_fa_model[kind][look].s); arc_shader_destroy(g_fa_model[kind][look].fs); if (g_fa_model[kind][look].own) { arc_mesh_destroy(g_fa_model[kind][look].m); arc_mesh_destroy(g_fa_model[kind][look].far_); } memset(&g_fa_model[kind][look], 0, sizeof g_fa_model[kind][look]); }
    if (!m.id) return true;   /* back to ARC's own */
    fa_shape S; if (m.id >= ARC__MAX_MESHES || !arc__meshes[m.id].used || arc__meshes[m.id].part_next || !fa_look_at(kind, &arc__meshes[m.id], &S)) { arc_log("arc_animal_model: %s: needs one mesh with one texture, standing on y = 0 on straight legs, facing +z (tools/animal_import.py)", FA_KIND[kind].name); return false; }
    if (!fa_fit(kind, m, &S, &g_fa_model[kind][look].s)) return false;
    g_fa_model[kind][look].m = m; float left = far_.id && far_.id < ARC__MAX_MESHES && arc__meshes[far_.id].used ? fa_area(&arc__meshes[far_.id]) / arc_maxf(fa_area(&arc__meshes[m.id]), 1e-9f) : 0;
    if (far_.id && left < 0.75f) arc_log("arc_animal_model: %s: the far version has lost %d%% of its body: not used (tools/animal_import.py makes them)", FA_KIND[kind].name, (int)((1 - left) * 100));   /* legs and body gone in the making */
    else if (far_.id && fa_fit(kind, far_, &S, &g_fa_model[kind][look].fs)) g_fa_model[kind][look].far_ = far_;
    return true;
}
int arc_animal_models(const char *folder) {
    int n = 0; char p[300]; for (int k = 0; k < ARC_ANIMAL_COUNT; k++) for (int l = 0; l < FA_LOOKS; l++) {
        char tail[8] = ""; if (l) snprintf(tail, sizeof tail, "_%d", l);
        snprintf(p, sizeof p, "%s/%s%s.arcm", folder ? folder : "assets/animals", FA_KIND[k].name, tail); if (!arc_file_exists(p)) continue;
        arc_mesh m = arc_mesh_load(p), f = { 0 }; snprintf(p, sizeof p, "%s/%s%s_far.arcm", folder ? folder : "assets/animals", FA_KIND[k].name, tail); if (arc_file_exists(p)) f = arc_mesh_load(p);
        if (arc_animal_model((arc_animal_kind)k, l, m, f)) { g_fa_model[k][l].own = true; n++; } else { arc_mesh_destroy(m); arc_mesh_destroy(f); }
    }
    return n;
}
/* how a look is drawn: its own model, or the kind's first one with another coat, or none (ARC's own body) */
static int fa_which(arc_animal_kind k, int look) { return g_fa_model[k][look].m.id ? look : g_fa_model[k][0].m.id ? 0 : -1; }
void arc_draw_animal(arc_animal_kind kind, int look, arc_m4 model, uint32_t pose) {
    static const float COAT[ARC_ANIMAL_COUNT][FA_LOOKS][3] = { { { 1, 1, 1 }, { 1, 1, 1 }, { 1.18f, 1.12f, 1.02f } }, { { 1, 1, 1 }, { 0.88f, 0.86f, 0.82f }, { 0.36f, 0.33f, 0.31f } }, { { 1, 1, 1 }, { 1, 0.66f, 0.46f }, { 0.78f, 0.74f, 0.72f } }, { { 1, 1, 1 }, { 0.40f, 0.36f, 0.36f }, { 1.45f, 1.55f, 1.6f } }, { { 1, 1, 1 }, { 0.68f, 0.66f, 0.66f }, { 1.25f, 1.2f, 1.12f } },
        { { 1, 1, 1 }, { 0.75f, 0.72f, 0.70f }, { 1.2f, 1.16f, 1.1f } }, { { 1, 1, 1 }, { 0.94f, 0.94f, 0.95f }, { 1, 1, 1 } }, { { 1, 1, 1 }, { 0.8f, 0.8f, 0.85f }, { 1.1f, 1.1f, 1.1f } }, { { 1, 1, 1 }, { 0.92f, 0.84f, 0.74f }, { 1, 0.96f, 0.9f } }, { { 1, 1, 1 }, { 1.2f, 1.02f, 0.8f }, { 0.82f, 0.95f, 1.1f } } };
    if ((int)kind < 0 || kind >= ARC_ANIMAL_COUNT) return;
    look = ((look % FA_LOOKS) + FA_LOOKS) % FA_LOOKS; int w = fa_which(kind, look); static arc_mesh own[ARC_ANIMAL_COUNT][FA_LOOKS];
    if (w < 0) { arc_mesh *m = &own[kind][look]; if (!m->id || !arc__meshes[m->id].used) *m = arc_animal_make(kind, (uint32_t)look); arc_draw_mesh(*m, model, pose); return; }
    arc_v3 at = { model.m[12], model.m[13], model.m[14] }; /* (as seen: a long lens brings it near) */ bool away = g_fa_model[kind][w].far_.id && arc_v3_dist(at, R.eye) / (g_lod_bias * arc_maxf(1, R.proj.m[5] / 1.57f)) > 6 + 17 * FA_KIND[kind].size; arc_mesh_style st; memset(&st, 0, sizeof st); st.tint = pose ? pose : 0x010000; memcpy(st.shader_args, COAT[kind][look], sizeof(float) * 3);
    arc_draw_mesh_styled(away ? g_fa_model[kind][w].far_ : g_fa_model[kind][w].m, model, &st);
}
uint32_t arc_animal_pose(float step, float move, float pose) { step -= floorf(step); return (uint32_t)(arc_mini((int)(step * 256), 255)) << 16 | (uint32_t)(arc_clampf(move, 0, 1) * 255 + 0.5f) << 8 | (uint32_t)(arc_clampf(pose, 0, 1) * 255 + 0.5f); }

/* ---- herds, flocks, shoals ---- */
enum { FS_GRAZE, FS_WALK, FS_RUN, FS_FLY, FS_LAND_, FS_SIT };
typedef struct { arc_v3 p, was, v, goal, from; float yaw, was_yaw, bank, step, move, pose, timer, fear; int state, look; bool gone; } fa_one;
typedef struct { arc_fauna_group g; int first, n; arc_v3 mid, to; float timer; arc_mesh mesh[FA_LOOKS]; bool ok; } fa_herd;
typedef struct { bool used; uint32_t scene_hash; arc_fauna_desc d; fa_herd h[FA_GROUPS]; int nh, n; fa_one *a; uint32_t rng; float lo[2], hi[2]; int gw; int *gstart, *gitem; arc_flora_trunk *trunk; int trunks; } fa_rec;
static fa_rec g_fa[FA_MAX];
static fa_rec *fa_get(arc_fauna f) { return f.id && f.id <= FA_MAX && g_fa[f.id - 1].used ? &g_fa[f.id - 1] : NULL; }
static float fa_r(fa_rec *F) { uint32_t x = F->rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; F->rng = x; return (float)(x >> 8) / 16777216.0f; }
static float fa_rr(fa_rec *F, float a, float b) { return a + (b - a) * fa_r(F); }
static float fa_ground(const fa_rec *F, float x, float z) { return arc_terrain_height(F->d.terrain, x, z); }
static bool fa_on(const fa_rec *F, float x, float z, float in) { return x > F->lo[0] + in && z > F->lo[1] + in && x < F->hi[0] - in && z < F->hi[1] - in; }
static bool fa_land_ok(const fa_rec *F, float x, float z, float steep) {   /* somewhere to stand */
    if (!fa_on(F, x, z, 2)) return false;
    float h = fa_ground(F, x, z); if (F->d.water && h < F->d.water_y + 0.15f) return false;
    float ex = fa_ground(F, x + 0.8f, z) - fa_ground(F, x - 0.8f, z), ez = fa_ground(F, x, z + 0.8f) - fa_ground(F, x, z - 0.8f); if (ex * ex + ez * ez > steep * steep * 2.56f) return false;
    return !F->d.rivers.id || !arc_river_at(F->d.rivers, x, z, NULL);
}
static bool fa_water_ok(const fa_rec *F, float x, float z, float deep) { return F->d.water && fa_on(F, x, z, 1) && fa_ground(F, x, z) < F->d.water_y - deep; }
static bool fa_ok(const fa_rec *F, arc_animal_kind k, float x, float z) { int how = FA_KIND[k].how; return how == FA_FISH ? fa_water_ok(F, x, z, 0.7f) : k == ARC_ANIMAL_DUCK ? fa_water_ok(F, x, z, 0.25f) : how == FA_BIRD ? k == ARC_ANIMAL_GULL || fa_land_ok(F, x, z, 0.5f) : fa_land_ok(F, x, z, 0.7f); }
static void fa_trees(fa_rec *F) {   /* trunks by cells of 8 m */
    int n = arc_flora_tree_count(F->d.flora); if (n <= 0) return;
    F->gw = arc_clampi((int)((F->hi[0] - F->lo[0]) / 8) + 1, 1, 512); int c = F->gw * F->gw; F->trunk = (arc_flora_trunk *)arc__xalloc(sizeof(arc_flora_trunk) * (size_t)n); F->trunks = n; F->gstart = (int *)arc__xalloc(sizeof(int) * (size_t)(c + 1)); F->gitem = (int *)arc__xalloc(sizeof(int) * (size_t)n); int *at = (int *)arc__xalloc(sizeof(int) * (size_t)n); memset(F->gstart, 0, sizeof(int) * (size_t)(c + 1));
    for (int i = 0; i < n; i++) { F->trunk[i] = arc_flora_tree(F->d.flora, i); at[i] = arc_clampi((int)((F->trunk[i].pos.z - F->lo[1]) / 8), 0, F->gw - 1) * F->gw + arc_clampi((int)((F->trunk[i].pos.x - F->lo[0]) / 8), 0, F->gw - 1); F->gstart[at[i] + 1]++; }
    for (int i = 0; i < c; i++) F->gstart[i + 1] += F->gstart[i];
    for (int i = n - 1; i >= 0; i--) F->gitem[--F->gstart[at[i] + 1]] = i;
    /* (each start was moved one cell down on the way: put back) */
    for (int i = 0; i < c; i++) F->gstart[i] = F->gstart[i + 1];
    F->gstart[c] = n; free(at);
}
static arc_v3 fa_round_trees(const fa_rec *F, arc_v3 p, float r) {   /* pushed out of trunks */
    if (!F->trunks) return p;
    int cx = (int)((p.x - F->lo[0]) / 8), cz = (int)((p.z - F->lo[1]) / 8); for (int z = cz - 1; z <= cz + 1; z++) for (int x = cx - 1; x <= cx + 1; x++) { if (x < 0 || z < 0 || x >= F->gw || z >= F->gw) continue; int c = z * F->gw + x; for (int k = F->gstart[c]; k < F->gstart[c + 1]; k++) { const arc_flora_trunk *t = &F->trunk[F->gitem[k]]; float ex = p.x - t->pos.x, ez = p.z - t->pos.z, d2 = ex * ex + ez * ez, m = t->radius + r; if (d2 < m * m && d2 > 1e-6f) { float d = arc_sqrtf(d2); p.x += ex / d * (m - d); p.z += ez / d * (m - d); } } }
    return p;
}
static bool fa_find(fa_rec *F, arc_animal_kind k, arc_v3 mid, float range, arc_v3 *out) { bool green = FA_KIND[k].how == FA_LAND || k == ARC_ANIMAL_CROW;   /* somewhere open and gentle, with grass, if there is any */
    for (int t = 0; t < 60; t++) { float a = fa_r(F) * ARC_TAU, d = range * arc_sqrtf(fa_r(F)); arc_v3 p = { mid.x + arc_cosf(a) * d, 0, mid.z + arc_sinf(a) * d }; if (fa_ok(F, k, p.x, p.z) && (!green || t > 44 || (fa_land_ok(F, p.x, p.z, 0.38f) && arc_terrain_layer_weight(F->d.terrain, p.x, p.z, 0) > 0.5f))) { *out = p; return true; } } return false; }
static void fa_place(fa_rec *F, fa_herd *H, fa_one *A, arc_v3 p) {
    arc_animal_kind k = H->g.kind; memset(A, 0, sizeof *A); A->look = (int)(fa_r(F) * FA_LOOKS) % FA_LOOKS; if (k == ARC_ANIMAL_DEER && A->look == 0 && fa_r(F) < 0.4f) A->look = 1; A->yaw = A->was_yaw = fa_rr(F, -ARC_PI, ARC_PI); A->step = fa_r(F); A->timer = fa_rr(F, 1, 9);
    float g = fa_ground(F, p.x, p.z); if (FA_KIND[k].how == FA_FISH) p.y = g + (F->d.water_y - g) * fa_rr(F, 0.3f, 0.7f); else if (k == ARC_ANIMAL_GULL) { p.y = arc_maxf(g, F->d.water_y) + fa_rr(F, 14, 24); A->state = FS_FLY; A->timer = 1e9f; } else { p.y = k == ARC_ANIMAL_DUCK ? F->d.water_y : g; A->state = FA_KIND[k].how == FA_BIRD ? FS_SIT : FS_GRAZE; A->pose = FA_KIND[k].how == FA_BIRD ? 1.0f : 0.0f; }
    A->p = A->was = A->goal = p;
}
arc_fauna arc_fauna_create(const arc_fauna_desc *desc) {
    arc_fauna none = { 0 }; const ter_rec *T = desc ? ter_get(desc->terrain) : NULL; if (!T) { arc_log("arc_fauna_create: a description with a terrain"); return none; }
    int slot = 0; while (slot < FA_MAX && g_fa[slot].used) slot++;
    if (slot == FA_MAX) { arc_log("arc_fauna_create: at most %d", FA_MAX); return none; }
    fa_rec *F = &g_fa[slot]; memset(F, 0, sizeof *F); F->used = true; F->d = *desc; F->rng = (desc->seed + 1) * 2654435761u | 1; F->lo[0] = T->org.x; F->lo[1] = T->org.z; F->hi[0] = T->org.x + T->size_x; F->hi[1] = T->org.z + T->size_z; fa_trees(F);
    arc_fauna_group g[FA_GROUPS]; float yaw[FA_GROUPS]; int n = arc_clampi(desc->group_count, 0, 16), own; memcpy(g, desc->group, sizeof(arc_fauna_group) * (size_t)n);
    own = n; if (desc->scene) { n += arc__scene_herds(desc->scene, g + n, yaw + n, FA_GROUPS - n); F->scene_hash = arc__scene_herds_hash(desc->scene); }
    if (!n && !desc->scene) {   /* what suits the country */
        static const signed char ON[ARC_FLORA_COUNT][5] = { { ARC_ANIMAL_SHEEP, ARC_ANIMAL_COW, ARC_ANIMAL_HORSE, ARC_ANIMAL_RABBIT, ARC_ANIMAL_CROW }, { ARC_ANIMAL_DEER, ARC_ANIMAL_DEER, ARC_ANIMAL_RABBIT, ARC_ANIMAL_CROW, -1 }, { ARC_ANIMAL_DEER, ARC_ANIMAL_WOLF, ARC_ANIMAL_RABBIT, ARC_ANIMAL_CROW, -1 }, { ARC_ANIMAL_GULL, ARC_ANIMAL_DEER, ARC_ANIMAL_CROW, -1, -1 }, { ARC_ANIMAL_HORSE, ARC_ANIMAL_COW, ARC_ANIMAL_RABBIT, ARC_ANIMAL_CROW, -1 } };
        int s = arc_clampi((int)desc->suits, 0, ARC_FLORA_COUNT - 1); own = FA_GROUPS; memset(g, 0, sizeof g); for (int i = 0; i < 5; i++) if (ON[s][i] >= 0) g[n++].kind = (arc_animal_kind)ON[s][i];
        if (desc->water) { g[n++].kind = ARC_ANIMAL_DUCK; g[n++].kind = ARC_ANIMAL_FISH; g[n++].kind = ARC_ANIMAL_FISH; if (s != ARC_FLORA_TROPICAL) g[n++].kind = ARC_ANIMAL_GULL; }
    }
    float amount = desc->amount > 0 ? desc->amount : 1; int total = 0; for (int i = 0; i < n; i++) { if ((int)g[i].kind < 0 || g[i].kind >= ARC_ANIMAL_COUNT) g[i].kind = ARC_ANIMAL_DEER; if (g[i].count <= 0) g[i].count = arc_maxi((int)((float)FA_KIND[g[i].kind].usual * amount + 0.5f), 1); g[i].count = arc_mini(g[i].count, 256); total += g[i].count; }
    F->a = (fa_one *)arc__xalloc(sizeof(fa_one) * (size_t)arc_maxi(total, 1)); arc_v3 centre = { (F->lo[0] + F->hi[0]) * 0.5f, 0, (F->lo[1] + F->hi[1]) * 0.5f }; float reach = (F->hi[0] - F->lo[0]) * 0.42f;
    for (int i = 0; i < n; i++) {
        fa_herd *H = &F->h[F->nh]; memset(H, 0, sizeof *H); H->g = g[i]; if (!(H->g.range > 0)) H->g.range = arc_minf(reach, FA_KIND[g[i].kind].how == FA_FISH ? 18.0f : 45.0f); arc_v3 home; bool put = i >= own, any = !put && g[i].home.x == 0 && g[i].home.z == 0;
        if (put && fa_ok(F, g[i].kind, g[i].home.x, g[i].home.z)) home = arc_v3_make(g[i].home.x, 0, g[i].home.z);   /* placed by hand: there, not near there */
        else if (put && !fa_find(F, g[i].kind, g[i].home, 15, &home)) { arc_log("scene: a %s cannot live at %.0f, %.0f", FA_KIND[g[i].kind].name, (double)g[i].home.x, (double)g[i].home.z); continue; }
        else if (put) { }
        else
        if (!fa_find(F, g[i].kind, any ? centre : g[i].home, any ? reach : arc_minf(H->g.range, 15), &home) && !fa_find(F, g[i].kind, any ? centre : g[i].home, reach, &home)) continue;   /* nowhere for it here */
        H->g.home = any ? home : g[i].home; H->mid = H->to = home; H->timer = fa_rr(F, 10, 40); H->first = F->n; float spread = FA_KIND[g[i].kind].gap * arc_sqrtf((float)g[i].count) * 0.9f;
        for (int k = 0; k < g[i].count; k++) { arc_v3 p; if ((put && !k) || !fa_find(F, g[i].kind, home, spread + 1, &p)) p = home; fa_place(F, H, &F->a[F->n], p); if (put && !k) F->a[F->n].yaw = F->a[F->n].was_yaw = yaw[i] * ARC_PI / 180.0f; F->n++; }
        H->n = g[i].count; for (int l = 0; l < FA_LOOKS; l++) { for (int e = 0; e < F->nh; e++) if (F->h[e].g.kind == g[i].kind) H->mesh[l] = F->h[e].mesh[l]; if (!H->mesh[l].id && fa_which(g[i].kind, l) < 0) H->mesh[l] = arc_animal_make(g[i].kind, (uint32_t)l); } H->ok = true; F->nh++;
    }
    return (arc_fauna){ (uint32_t)slot + 1 };
}
void arc_fauna_destroy(arc_fauna f) {
    fa_rec *F = fa_get(f); if (!F) return;
    for (int i = 0; i < F->nh; i++) { bool shared = false; for (int e = 0; e < i; e++) shared = shared || F->h[e].g.kind == F->h[i].g.kind; if (!shared) for (int l = 0; l < FA_LOOKS; l++) arc_mesh_destroy(F->h[i].mesh[l]); }
    free(F->a); free(F->trunk); free(F->gstart); free(F->gitem); memset(F, 0, sizeof *F);
}
bool arc_fauna_stale(arc_fauna f) { fa_rec *F = fa_get(f); return F && F->d.scene && arc__scene_herds_hash(F->d.scene) != F->scene_hash; }
static float fa_turn(float yaw, float to, float most) { return arc_wrap_angle(yaw + arc_clampf(arc_wrap_angle(to - yaw), -most, most)); }
static void fa_frighten(fa_rec *F, fa_herd *H, fa_one *A, arc_v3 at) { if (A->gone) return; if (A->fear <= 0) A->timer = fa_rr(F, 0.0f, 0.35f); A->fear = fa_rr(F, 3, 5.5f); A->from = at; (void)H; }
void arc_fauna_scare(arc_fauna f, arc_v3 at, float radius) {
    fa_rec *F = fa_get(f); if (!F) return;
    for (int i = 0; i < F->nh; i++) { fa_herd *H = &F->h[i]; for (int k = H->first; k < H->first + H->n; k++) { fa_one *A = &F->a[k]; float r = radius > 0 ? radius : FA_KIND[H->g.kind].shy * (radius < 0 ? -radius : 1), ex = A->p.x - at.x, ey = A->p.y - at.y, ez = A->p.z - at.z; if (!A->gone && ex * ex + ey * ey + ez * ez < r * r) fa_frighten(F, H, A, at); } }
}
static void fa_tick_land(fa_rec *F, fa_herd *H, fa_one *A, int self, float dt) {
    arc_animal_kind k = H->g.kind; float walk = FA_KIND[k].walk, run = FA_KIND[k].run, gap = FA_KIND[k].gap, want = 0, wx = 0, wz = 0; arc_v3 push = { 0, 0, 0 }, with = { 0, 0, 0 }; int near_n = 0;
    for (int e = H->first; e < H->first + H->n; e++) {
        const fa_one *B = &F->a[e]; if (e == self || B->gone) continue;
        float ex = A->p.x - B->p.x, ez = A->p.z - B->p.z, d2 = ex * ex + ez * ez; if (d2 < gap * gap && d2 > 1e-6f) { float d = arc_sqrtf(d2), w = (gap - d) / gap; push.x += ex / d * w; push.z += ez / d * w; }
        if (B->fear > 1.2f && d2 < 144) { with.x += arc_sinf(B->yaw); with.z += arc_cosf(B->yaw); near_n++; if (A->fear <= 0 && fa_r(F) < 4 * dt) { A->fear = B->fear * 0.9f; A->from = B->from; } }   /* the others run: so does this one, a moment later */
    }
    if (A->fear > 0) {
        A->fear -= dt; A->state = FS_RUN; float ex = A->p.x - A->from.x, ez = A->p.z - A->from.z, l = arc_maxf(arc_sqrtf(ex * ex + ez * ez), 0.01f), hx = H->g.home.x - A->p.x, hz = H->g.home.z - A->p.z, hl = arc_sqrtf(hx * hx + hz * hz), back = arc_clampf((hl - H->g.range) / 15, 0, 1.2f) / arc_maxf(hl, 1);
        wx = ex / l + (near_n ? with.x / (float)near_n * 0.8f : 0) + hx * back + push.x * 0.8f; wz = ez / l + (near_n ? with.z / (float)near_n * 0.8f : 0) + hz * back + push.z * 0.8f; want = run * arc_clampf(0.35f + A->fear * 0.4f, 0.35f, 1); if (A->fear <= 0) { A->state = FS_GRAZE; A->timer = fa_rr(F, 2, 6); H->mid = H->to = A->p; }
    } else {
        A->timer -= dt; float ex = A->goal.x - A->p.x, ez = A->goal.z - A->p.z, d2 = ex * ex + ez * ez;
        if (A->state != FS_WALK && A->timer <= 0) { arc_v3 g; float s = gap * arc_sqrtf((float)H->n) * 0.9f + 1; if (fa_find(F, k, H->mid, s, &g)) { A->goal = g; A->state = FS_WALK; A->timer = 14; } else A->timer = 3; }
        else if (A->state == FS_WALK && (d2 < 0.5f || A->timer <= 0)) { A->state = FS_GRAZE; A->timer = fa_rr(F, 4, 14); }
        if (A->state == FS_WALK) { float l = arc_maxf(arc_sqrtf(d2), 0.01f); wx = ex / l + push.x * 0.7f; wz = ez / l + push.z * 0.7f; want = walk * (d2 > 200 ? 2.0f : 1.0f); } else if (A->state == FS_RUN) A->state = FS_GRAZE;
    }
    float to = A->yaw, speed = arc_sqrtf(A->v.x * A->v.x + A->v.z * A->v.z); if (want > 0) {
        to = arc_atan2f(wx, wz); float ahead = 1.2f + speed * 0.45f; static const float TRY[7] = { 0, 0.6f, -0.6f, 1.25f, -1.25f, 2.1f, -2.1f }; int t = 0; float side = (self & 1) ? 1.0f : -1.0f;
        for (; t < 7; t++) { float y = to + TRY[t] * side; if (fa_land_ok(F, A->p.x + arc_sinf(y) * ahead, A->p.z + arc_cosf(y) * ahead, 0.85f)) { to = y; break; } }
        if (t == 7) { want *= 0.3f; to += ARC_PI; }
    }
    float yaw = fa_turn(A->yaw, to, (want > walk * 2.5f ? 4.5f : 2.2f) * dt), off = fabsf(arc_wrap_angle(to - yaw)); want *= arc_clampf(1.25f - off * 0.7f, 0.2f, 1);
    speed += arc_clampf(want - speed, -9 * dt, 8 * dt); arc_v3 n = { A->p.x + arc_sinf(yaw) * speed * dt, 0, A->p.z + arc_cosf(yaw) * speed * dt }; n = fa_round_trees(F, n, FA_KIND[k].radius * 0.8f);
    if (speed > 0 && !fa_land_ok(F, n.x, n.z, 1.3f) && fa_land_ok(F, A->p.x, A->p.z, 1.3f)) { n = A->p; speed = 0; }
    A->yaw = yaw; A->v = arc_v3_make(arc_sinf(yaw) * speed, 0, arc_cosf(yaw) * speed); A->p = arc_v3_make(n.x, fa_ground(F, n.x, n.z), n.z);
    float hard = arc_clampf(speed / walk * 0.5f, 0, 0.55f) + 0.45f * arc_clampf((speed - walk) / (run - walk), 0, 1); if (speed < 0.02f) hard = 0;
    A->move += arc_clampf(hard - A->move, -5 * dt, 5 * dt); A->step += speed * dt / (FA_KIND[k].stride * (1 + 2.4f * arc_clampf((speed - walk) / (run - walk), 0, 1))); A->step -= floorf(A->step);
    float down = A->state == FS_GRAZE && A->timer > 1 && ((int)(A->timer * 0.22f) & 1 || k == ARC_ANIMAL_SHEEP) ? 1.0f : 0.0f; if (k == ARC_ANIMAL_WOLF) down *= 0.4f;
    A->pose += arc_clampf(down - A->pose, -2.2f * dt, 0.9f * dt);
}
static void fa_tick_bird(fa_rec *F, fa_herd *H, fa_one *A, int self, const arc_water *w, float dt) {
    arc_animal_kind k = H->g.kind; bool duck = k == ARC_ANIMAL_DUCK, gull = k == ARC_ANIMAL_GULL; float run = FA_KIND[k].run; A->fear = arc_maxf(A->fear - dt, 0);
    if (A->state == FS_SIT) {
        A->timer -= dt; bool up = A->fear > 0; if (!up) for (int e = H->first; e < H->first + H->n && !up; e++) { const fa_one *B = &F->a[e]; if (!B->gone && B->state == FS_FLY && B->fear > 2 && fa_r(F) < 0.5f * dt) up = true; }
        if (up || (self == H->first && !duck && fa_r(F) < 0.012f * dt)) { A->state = FS_FLY; A->timer = fa_rr(F, 9, 20); A->v = arc_v3_make(arc_sinf(A->yaw) * 3, 4.5f, arc_cosf(A->yaw) * 3); if (A->fear <= 0) A->fear = 3; return; }
        if (A->timer <= 0) { arc_v3 g; if (fa_find(F, k, H->mid, FA_KIND[k].gap * arc_sqrtf((float)H->n) + 1, &g)) A->goal = g; A->timer = fa_rr(F, 3, 11); }
        float ex = A->goal.x - A->p.x, ez = A->goal.z - A->p.z, d = arc_sqrtf(ex * ex + ez * ez), sp = d > 0.4f ? FA_KIND[k].walk : 0; if (sp > 0) A->yaw = fa_turn(A->yaw, arc_atan2f(ex, ez), 2.5f * dt);
        arc_v3 n = { A->p.x + arc_sinf(A->yaw) * sp * dt, 0, A->p.z + arc_cosf(A->yaw) * sp * dt }; if (sp > 0 && !fa_ok(F, k, n.x, n.z)) { n = A->p; A->goal = A->p; }
        float y = fa_ground(F, n.x, n.z); if (duck) { y = F->d.water_y; if (w) { arc_water_spot s; arc_water_at(w, n.x, n.z, &s); y = s.y; } y -= 0.045f; } else if (sp > 0) y += 0.03f * fabsf(arc_sinf(A->step * ARC_TAU));
        A->v = arc_v3_make(0, 0, 0); A->p = arc_v3_make(n.x, y, n.z); A->step += dt * sp * 3; A->step -= floorf(A->step); A->move += arc_clampf(-A->move, -4 * dt, 0); A->pose += arc_clampf(1 - A->pose, 0, 3 * dt); A->bank *= 1 - 4 * dt; return;
    }
    /* flying: round the flock's middle, level with it; near each other, not too near */
    float floor_ = arc_maxf(fa_ground(F, A->p.x, A->p.z), F->d.water ? F->d.water_y : -1e9f), high = floor_ + (gull ? 13.0f + (float)(self % 7) * 1.7f : 9.0f + (float)(self % 5)), R = gull ? 16.0f + (float)(self % 4) * 5 : 13.0f + (float)(self % 3) * 3; arc_v3 c = H->mid, acc = { 0, 0, 0 };
    A->timer -= dt; if (!gull && A->state == FS_FLY && A->timer <= 0 && A->fear <= 0) { arc_v3 g; if (fa_find(F, k, H->mid, FA_KIND[k].gap * arc_sqrtf((float)H->n) + 2, &g)) { A->goal = g; A->goal.y = duck ? F->d.water_y - 0.04f : fa_ground(F, g.x, g.z); A->state = FS_LAND_; } else A->timer = 3; }
    if (A->state == FS_LAND_) {
        if (A->fear > 0) { A->state = FS_FLY; A->timer = fa_rr(F, 8, 16); } else {
            arc_v3 d = arc_v3_sub(A->goal, A->p); float l = arc_sqrtf(d.x * d.x + d.z * d.z), whole = arc_v3_len(d); if (whole < 0.35f) { A->state = FS_SIT; A->timer = fa_rr(F, 2, 9); A->p = A->goal; return; }
            float sp = arc_clampf(whole * 1.1f, 1.4f, run); arc_v3 aim = arc_v3_make(d.x / arc_maxf(l, 0.1f) * sp, 0, d.z / arc_maxf(l, 0.1f) * sp); aim.y = l > 8 ? (floor_ + 4 - A->p.y) * 0.8f : d.y * 1.2f; if (l < 0.3f) { aim.x = d.x * 2; aim.z = d.z * 2; } acc = arc_v3_scale(arc_v3_sub(aim, A->v), 2.6f);
        }
    }
    if (A->state == FS_FLY) {
        float ex = A->p.x - c.x, ez = A->p.z - c.z, d = arc_maxf(arc_sqrtf(ex * ex + ez * ez), 0.1f), spin = ((H - F->h) & 1) ? 1.0f : -1.0f, in = arc_clampf((d - R) / R, -1, 1.5f); arc_v3 aim = { (-ez * spin / d - ex / d * in) * run, 0, (ex * spin / d - ez / d * in) * run };
        if (A->fear > 0) { float fx = A->p.x - A->from.x, fz = A->p.z - A->from.z, l = arc_maxf(arc_sqrtf(fx * fx + fz * fz), 0.1f), s = arc_minf(A->fear * 0.5f, 1); aim.x += (fx / l * run - aim.x) * s * 0.7f; aim.z += (fz / l * run - aim.z) * s * 0.7f; }
        for (int e = H->first; e < H->first + H->n; e++) { const fa_one *B = &F->a[e]; if (e == self || B->gone || B->state == FS_SIT) continue; arc_v3 o = arc_v3_sub(A->p, B->p); float q = arc_v3_dot(o, o), g2 = FA_KIND[k].gap * FA_KIND[k].gap * 1.5f; if (q < g2 && q > 1e-4f) aim = arc_v3_madd(aim, o, 2.5f / arc_sqrtf(q) * (1 - q / g2)); }
        aim.y = arc_clampf((high - A->p.y) * 0.6f, -3, 4); acc = arc_v3_scale(arc_v3_sub(aim, A->v), 1.5f);
    }
    A->v = arc_v3_madd(A->v, acc, dt); A->p = arc_v3_madd(A->p, A->v, dt); if (A->p.y < floor_ + 0.02f) A->p.y = floor_ + 0.02f;
    float sp = arc_sqrtf(A->v.x * A->v.x + A->v.z * A->v.z), yaw = sp > 0.3f ? fa_turn(A->yaw, arc_atan2f(A->v.x, A->v.z), 4 * dt) : A->yaw, rate = arc_wrap_angle(yaw - A->yaw) / dt; A->yaw = yaw; A->bank += (arc_clampf(-rate * 0.55f, -0.8f, 0.8f) - A->bank) * arc_minf(3 * dt, 1);
    float beat = A->v.y > 0.8f || sp < run * 0.55f ? 1.0f : gull ? (arc_sinf(arc_wrap_angle(A->p.x * 0.05f + (float)self * 1.7f + A->step * 0.0f + A->p.z * 0.04f)) > 0.55f ? 0.55f : 0.05f) : duck ? 0.85f : 0.7f;
    A->move += arc_clampf(beat - A->move, -2.5f * dt, 3 * dt); A->pose += arc_clampf(-A->pose, -5 * dt, 0); A->step += dt * (gull ? 2.6f : duck ? 6.5f : 4.2f) * (0.6f + 0.4f * A->move); A->step -= floorf(A->step);
}
static void fa_tick_fish(fa_rec *F, fa_herd *H, fa_one *A, int self, float dt) {
    float walk = FA_KIND[ARC_ANIMAL_FISH].walk, run = FA_KIND[ARC_ANIMAL_FISH].run, gap = FA_KIND[ARC_ANIMAL_FISH].gap; arc_v3 mean = { 0, 0, 0 }, mv = mean, push = mean; int n = 0;
    for (int e = H->first; e < H->first + H->n; e++) { const fa_one *B = &F->a[e]; if (e == self || B->gone) continue; arc_v3 o = arc_v3_sub(A->p, B->p); float q = arc_v3_dot(o, o); if (q > 25) continue; n++; mean = arc_v3_add(mean, B->p); mv = arc_v3_add(mv, B->v); if (q < gap * gap && q > 1e-6f) push = arc_v3_madd(push, o, (gap - arc_sqrtf(q)) / gap / arc_sqrtf(q)); if (B->fear > 1 && A->fear <= 0) { A->fear = B->fear * 0.8f; A->from = B->from; } }
    A->fear = arc_maxf(A->fear - dt, 0); arc_v3 aim = arc_v3_sub(H->mid, A->p); aim.y = 0; float l = arc_v3_len(aim); aim = arc_v3_scale(aim, l > 3 ? 0.9f / l : 0.12f); if (n) { aim = arc_v3_madd(aim, arc_v3_sub(arc_v3_scale(mean, 1.0f / (float)n), A->p), 0.35f); aim = arc_v3_madd(aim, mv, 0.7f / (float)n); } aim = arc_v3_madd(aim, push, 2.2f);
    if (A->fear > 0) { arc_v3 o = arc_v3_sub(A->p, A->from); o.y = 0; aim = arc_v3_madd(aim, arc_v3_norm(o), 4 * arc_minf(A->fear, 1)); }
    float sp = arc_v3_len(A->v), want = A->fear > 0 ? run * arc_minf(0.4f + A->fear * 0.4f, 1) : walk, to = arc_atan2f(aim.x, aim.z); static const float TRY[7] = { 0, 0.7f, -0.7f, 1.4f, -1.4f, 2.3f, -2.3f };
    for (int t = 0; t < 7; t++) { float y = to + TRY[t] * ((self & 1) ? 1.0f : -1.0f); if (fa_water_ok(F, A->p.x + arc_sinf(y) * (0.8f + sp * 0.4f), A->p.z + arc_cosf(y) * (0.8f + sp * 0.4f), 0.55f)) { to = y; break; } }
    A->yaw = fa_turn(A->yaw, to, (A->fear > 0 ? 7 : 2.6f) * dt); sp += arc_clampf(want - sp, -3 * dt, 12 * dt); arc_v3 p = { A->p.x + arc_sinf(A->yaw) * sp * dt, A->p.y, A->p.z + arc_cosf(A->yaw) * sp * dt }; if (!fa_water_ok(F, p.x, p.z, 0.4f)) { p = A->p; sp *= 0.5f; A->yaw = fa_turn(A->yaw, A->yaw + 2, 6 * dt); }
    float bed = fa_ground(F, p.x, p.z), y = bed + (F->d.water_y - bed) * (0.35f + 0.3f * (float)(self % 9) / 8) + 0.0f; y = arc_clampf(y, bed + 0.12f, arc_maxf(F->d.water_y - 0.22f, bed + 0.12f)); p.y += arc_clampf(y - p.y, -0.6f * dt, 0.6f * dt);
    A->v = arc_v3_make(arc_sinf(A->yaw) * sp, 0, arc_cosf(A->yaw) * sp); A->p = p; A->move = arc_clampf(0.35f + sp / run, 0, 1); A->step += dt * (1.2f + sp * 1.3f); A->step -= floorf(A->step);
}
void arc_fauna_tick(arc_fauna f, const arc_water *water) {
    fa_rec *F = fa_get(f); float dt = arc_dt(); if (!F || dt <= 0) return;
    for (int i = 0; i < F->nh; i++) {
        fa_herd *H = &F->h[i]; arc_animal_kind k = H->g.kind; H->timer -= dt; if (H->timer <= 0) { arc_v3 g; if (fa_find(F, k, H->g.home, H->g.range, &g)) H->to = g; H->timer = fa_rr(F, 25, 70); }
        { float ex = H->to.x - H->mid.x, ez = H->to.z - H->mid.z, l = arc_sqrtf(ex * ex + ez * ez), s = arc_minf(l, FA_KIND[k].walk * 0.6f * dt); if (l > 0.01f) { H->mid.x += ex / l * s; H->mid.z += ez / l * s; } }
        if (k == ARC_ANIMAL_WOLF) for (int e = 0; e < F->nh; e++) { arc_animal_kind q = F->h[e].g.kind; if (q != ARC_ANIMAL_DEER && q != ARC_ANIMAL_SHEEP && q != ARC_ANIMAL_RABBIT) continue; for (int a = H->first; a < H->first + H->n; a++) if (!F->a[a].gone) for (int b = F->h[e].first; b < F->h[e].first + F->h[e].n; b++) { fa_one *B = &F->a[b]; float ex = B->p.x - F->a[a].p.x, ez = B->p.z - F->a[a].p.z; if (B->fear <= 0.5f && ex * ex + ez * ez < 110) fa_frighten(F, &F->h[e], B, F->a[a].p); } }
        for (int a = H->first; a < H->first + H->n; a++) { fa_one *A = &F->a[a]; if (A->gone) continue; A->was = A->p; A->was_yaw = A->yaw; int how = FA_KIND[k].how; if (how == FA_LAND) fa_tick_land(F, H, A, a, dt); else if (how == FA_BIRD) fa_tick_bird(F, H, A, a, water, dt); else fa_tick_fish(F, H, A, a, dt); }
    }
}
void arc_fauna_draw(arc_fauna f, float alpha) {
    fa_rec *F = fa_get(f); if (!F || !R.in_frame) return;
    arc_v3 eye = R.eye; float reach = F->d.distance > 0 ? F->d.distance : 1;
    for (int i = 0; i < F->nh; i++) {
        const fa_herd *H = &F->h[i]; float far_ = (FA_KIND[H->g.kind].how == FA_FISH ? 60.0f : 90.0f + 190 * FA_KIND[H->g.kind].size) * reach;
        for (int a = H->first; a < H->first + H->n; a++) {
            const fa_one *A = &F->a[a]; if (A->gone) continue;
            arc_v3 p = arc_v3_lerp(A->was, A->p, alpha); float away = arc_v3_dist(p, eye); if (away > far_) continue;
            if (away > 25) { arc_v4 c = arc_m4_mul_v4(R.view_proj, (arc_v4){ p.x, p.y + 0.7f, p.z, 1 }); float mx = 5 * fabsf(R.proj.m[0]), my = 5 * fabsf(R.proj.m[5]); if (c.w < -5 || fabsf(c.x) > c.w + mx || fabsf(c.y) > c.w + my) continue; }   /* far and out of view (ARC cannot tell by itself: a vertex() moves them); near ones may still throw a shadow into it */
            float y = A->was_yaw + arc_wrap_angle(A->yaw - A->was_yaw) * alpha; arc_m4 m = arc_m4_trs_y(p, y, arc_v3_make(1, 1, 1)); if (FA_KIND[H->g.kind].how == FA_BIRD && A->state != FS_SIT) { float up = arc_clampf(A->v.y / 9, -0.5f, 0.6f), c = cosf(A->bank), s = sinf(A->bank), cp = cosf(up), sp = sinf(up); arc_v3 x = { cosf(y), 0, -sinf(y) }, z = { sinf(y) * cp, sp, cosf(y) * cp }, u = arc_v3_cross(z, x), rx = arc_v3_add(arc_v3_scale(x, c), arc_v3_scale(u, s)), ru = arc_v3_sub(arc_v3_scale(u, c), arc_v3_scale(x, s)); m.m[0] = rx.x; m.m[1] = rx.y; m.m[2] = rx.z; m.m[4] = ru.x; m.m[5] = ru.y; m.m[6] = ru.z; m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z; }
            uint32_t pose = arc_animal_pose(A->step, A->move, A->pose); if (H->mesh[A->look].id && fa_which(H->g.kind, A->look) < 0) arc_draw_mesh(H->mesh[A->look], m, pose); else arc_draw_animal(H->g.kind, A->look, m, pose);
        }
    }
}
int arc_fauna_count(arc_fauna f) { fa_rec *F = fa_get(f); return F ? F->n : 0; }
bool arc_fauna_animal(arc_fauna f, int i, arc_animal *out) {
    fa_rec *F = fa_get(f); if (!F || i < 0 || i >= F->n) return false;
    int h = 0; while (h + 1 < F->nh && i >= F->h[h + 1].first) h++;
    const fa_one *A = &F->a[i]; arc_animal_kind k = F->h[h].g.kind; if (out) { memset(out, 0, sizeof *out); out->kind = k; out->group = h; out->pos = A->p; out->vel = A->v; out->yaw = A->yaw; out->scared = A->fear > 0; out->flying = A->state == FS_FLY || A->state == FS_LAND_; out->radius = FA_KIND[k].radius; out->height = FA_KIND[k].how == FA_LAND ? FA_KIND[k].size : 0.2f; out->look = arc_animal_pose(A->step, A->move, A->pose); out->coat = A->look; int m = fa_which(k, A->look); out->mesh = m < 0 ? F->h[h].mesh[A->look] : g_fa_model[k][m].m; }
    return !A->gone;
}
void arc_fauna_remove(arc_fauna f, int i) { fa_rec *F = fa_get(f); if (F && i >= 0 && i < F->n) F->a[i].gone = true; }
int arc_fauna_ray(arc_fauna f, arc_v3 o, arc_v3 d, float max_t, float *t) {
    int hit = -1; int n = arc_fauna_count(f); d = arc_v3_norm(d);
    for (int i = 0; i < n; i++) { arc_animal a; if (!arc_fauna_animal(f, i, &a)) continue; float mid = FA_KIND[a.kind].how == FA_LAND ? a.height * 0.65f : 0.08f; arc_v3 q = arc_v3_sub(arc_v3_make(a.pos.x, a.pos.y + mid, a.pos.z), o); float b = arc_v3_dot(q, d), c = arc_v3_dot(q, q) - a.radius * a.radius, e = b * b - c; if (e < 0) continue; float s = b - arc_sqrtf(e); if (s < 0) s = 0; if (b < 0 || s > max_t) continue; max_t = s; hit = i; }
    if (hit >= 0 && t) *t = max_t;
    return hit;
}
size_t arc_fauna_save(arc_fauna f, void *buf, size_t cap) {
    fa_rec *F = fa_get(f); if (!F) return 0;
    size_t need = 12 + (size_t)F->nh * 28 + (size_t)F->n * sizeof(fa_one); if (!buf || cap < need) return need;
    uint8_t *p = (uint8_t *)buf; uint32_t head[3] = { 0x31414146u, F->rng, (uint32_t)F->n }; memcpy(p, head, 12); p += 12; for (int i = 0; i < F->nh; i++) { memcpy(p, &F->h[i].mid, 12); memcpy(p + 12, &F->h[i].to, 12); memcpy(p + 24, &F->h[i].timer, 4); p += 28; } memcpy(p, F->a, (size_t)F->n * sizeof(fa_one)); return need;
}
bool arc_fauna_load(arc_fauna f, const void *buf, size_t size) {
    fa_rec *F = fa_get(f); if (!F || !buf || size != arc_fauna_save(f, NULL, 0)) return false;
    const uint8_t *p = (const uint8_t *)buf; uint32_t head[3]; memcpy(head, p, 12); if (head[0] != 0x31414146u || head[2] != (uint32_t)F->n) return false;
    F->rng = head[1]; p += 12; for (int i = 0; i < F->nh; i++) { memcpy(&F->h[i].mid, p, 12); memcpy(&F->h[i].to, p + 12, 12); memcpy(&F->h[i].timer, p + 24, 4); p += 28; } memcpy(F->a, p, (size_t)F->n * sizeof(fa_one)); return true;
}

/* ARC 0.10.79 landscapes: arc_land_* . Heights from a shape (where land rises, where water lies) worn by rivers, coarse grids first, then finer ones:
 * each round floods the map from its water (a heap, lowest first), which gives every cell the neighbour its rain runs to, adds up the rain on the way
 * down, and lowers each cell by "stream power" (sqrt of the rain x slope, solved implicitly so any step is stable). Only + - * / and arc_sqrtf go into
 * the heights: the same on every machine. Colours: a splat map from height, slope, streams and noise, four made textures, and a colour map.
 * Included after arc_terrain.c (uses its records). */

static float ld_n(float x, float y, float f, int oct, uint32_t seed) { return arc_noise_fbm2((x + 9) * f, (y + 9) * f, oct, seed); }   /* 0..1, mostly 0.25 .. 0.75 */
static float ld_ss(float a, float b, float x) { float t = arc_clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static const struct { float height, worn, talus, soft, detail; bool water; arc_land_look look; } LD_KIND[ARC_LAND_COUNT] = {   /* height: a share of the size; worn: 0..1; talus: steepest slope (rise / run) */
    /* hills */     { 0.075f, 0.55f, 0.55f, 0.20f, 0.5f, false, ARC_LOOK_GREEN },
    /* mountains */ { 0.23f,  0.92f, 0.95f, 0.05f, 1.0f, false, ARC_LOOK_ALPINE },
    /* valley */    { 0.19f,  0.95f, 0.88f, 0.06f, 0.8f, true,  ARC_LOOK_ALPINE },
    /* basin */     { 0.18f,  0.95f, 0.85f, 0.06f, 0.8f, true,  ARC_LOOK_GREEN },
    /* island */    { 0.14f,  0.88f, 0.80f, 0.07f, 0.8f, true,  ARC_LOOK_TROPICAL },
    /* canyon */    { 0.13f,  1.00f, 4.00f, 0.00f, 0.6f, true,  ARC_LOOK_DESERT },
    /* dunes */     { 0.040f, 0.00f, 0.62f, 0.00f, 0.0f, false, ARC_LOOK_DESERT } };
/* the shape at (u, v), -1 .. 1: raw 0..1 height without rivers, up: how fast land rises, water: > 0 in it (in halves of the map) */
static void ld_shape(const arc_land_desc *d, float u, float v, float *raw, float *up, float *water) {
    uint32_t s = d->seed * 7919u + 17; float n = (ld_n(u, v, 1.5f, 4, s) - 0.5f) * 2, r = arc_sqrtf(u * u + v * v); *water = -1;
    switch (d->kind) {
    case ARC_LAND_MOUNTAINS: { float a = arc_clampf(0.5f + n * 1.1f, 0, 1), f = 1 - ld_ss(0.55f, 1.15f, r + n * 0.2f); *up = 0.04f + a * (0.25f + 0.75f * f); *raw = *up * 0.6f + 0.2f * ld_n(u, v, 4, 4, s + 1); } break;
    case ARC_LAND_VALLEY: { float c = (ld_n(v, 0.3f, 1.3f, 3, s + 2) - 0.5f) * 1.5f, e = fabsf(u - c), k = 0.17f + 0.12f * ld_n(v, u * 0.3f, 2.1f, 2, s + 3); *water = 0.036f - e; *up = 0.03f + ld_ss(k, k + 0.42f, e + n * 0.05f) * (0.55f + 0.45f * arc_clampf(0.5f + n, 0, 1)); *raw = *up * 0.8f; } break;
    case ARC_LAND_BASIN: { float q = r + n * 0.16f; *water = 0.24f - q; *up = 0.035f + ld_ss(0.47f, 0.92f, q) * (0.6f + 0.4f * arc_clampf(0.5f + n, 0, 1)); *raw = *up * 0.8f; } break;
    case ARC_LAND_ISLAND: { float q = 0.72f - r + n * 0.33f; *water = -q; *up = 0.02f + ld_ss(0, 0.5f, q) * (0.5f + 0.5f * arc_clampf(0.5f + n * 1.3f, 0, 1)); *raw = *up * 0.8f; } break;
    case ARC_LAND_CANYON: { float c = (ld_n(v, 0.3f, 1.6f, 3, s + 2) - 0.5f) * 1.7f; *water = 0.034f - fabsf(u - c); *up = 0; *raw = 0.86f + 0.14f * arc_clampf(0.5f + n, 0, 1); } break;
    case ARC_LAND_DUNES: {   /* long backs across the wind, a gentle side and a steep one */
        float h = 0; for (int k = 0; k < 2; k++) { float f = k ? 8.5f : 3.6f, w = u * f + (ld_n(u, v, 1.3f + (float)k, 3, s + 4 + (uint32_t)k) - 0.5f) * (k ? 5.0f : 4.4f) + v * 0.6f, q = w - floorf(w), p = q < 0.72f ? ld_ss(0, 0.72f, q) : 1 - ld_ss(0.72f, 1, q); h += p * (0.25f + 0.75f * ld_n(u, v, 2.4f, 2, s + 9 + (uint32_t)k)) * (k ? 0.22f : 0.78f); } *raw = 0.04f + 0.9f * h; *up = 0; } break;
    default: *up = 0.25f + 0.75f * arc_clampf(0.5f + n * 1.2f, 0, 1); *raw = arc_clampf(0.12f + 0.76f * ld_n(u, v, 1.9f, 5, s + 1) + 0.3f * n, 0, 1); break;
    }
}
/* the heap: lowest first, ties by place, so every machine walks the map in the same order */
typedef struct { float h; int i; } ld_node;
static bool ld_less(ld_node a, ld_node b) { return a.h < b.h || (a.h == b.h && a.i < b.i); }
static void ld_push(ld_node *q, int *n, ld_node x) { int k = (*n)++; while (k > 0) { int p = (k - 1) >> 1; if (!ld_less(x, q[p])) break; q[k] = q[p]; k = p; } q[k] = x; }
static ld_node ld_pop(ld_node *q, int *n) { ld_node top = q[0], x = q[--*n]; int k = 0; for (;;) { int c = k * 2 + 1; if (c >= *n) break; if (c + 1 < *n && ld_less(q[c + 1], q[c])) c++; if (!ld_less(q[c], x)) break; q[k] = q[c]; k = c; } q[k] = x; return top; }
typedef struct { int *to, *order; ld_node *heap; uint8_t *seen; float *area, *tmp; } ld_work;
static const int LD_X[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, LD_Z[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
/* where the rain of each cell goes, and how much comes through; hollows are filled to their rim. sea[i]: water; no water at all: over the edges */
static void ld_drain(ld_work *W, float *h, const uint8_t *sea, bool any_sea, int n, float cell) {
    int hn = 0, on = 0; memset(W->seen, 0, (size_t)n * (size_t)n);
    for (int i = 0; i < n * n; i++) { int x = i % n, z = i / n; if (any_sea ? sea[i] != 0 : x == 0 || z == 0 || x == n - 1 || z == n - 1) { W->seen[i] = 1; W->to[i] = i; ld_push(W->heap, &hn, (ld_node){ h[i], i }); } }
    while (hn > 0) {
        ld_node q = ld_pop(W->heap, &hn); int x = q.i % n, z = q.i / n; W->order[on++] = q.i;
        for (int k = 0; k < 8; k++) { int a = x + LD_X[k], b = z + LD_Z[k]; if (a < 0 || b < 0 || a >= n || b >= n) continue; int j = b * n + a; if (W->seen[j]) continue; W->seen[j] = 1; W->to[j] = q.i; if (h[j] < q.h + cell * 1e-4f) h[j] = q.h + cell * 1e-4f; ld_push(W->heap, &hn, (ld_node){ h[j], j }); }
    }
    for (int i = 0; i < n * n; i++) {   /* the steepest way down rather than the first found */
        W->area[i] = cell * cell; if (W->to[i] == i) continue;
        int x = i % n, z = i / n; float best = 0; for (int k = 0; k < 8; k++) { int a = x + LD_X[k], b = z + LD_Z[k]; if (a < 0 || b < 0 || a >= n || b >= n) continue; int j = b * n + a; float s = (h[i] - h[j]) * (k < 4 ? 1.0f : 0.70710678f); if (s > best) { best = s; W->to[i] = j; } }
    }
    for (int k = on - 1; k >= 0; k--) { int i = W->order[k], j = W->to[i]; if (j != i) W->area[j] += W->area[i]; }
}
static void ld_smooth(ld_work *W, float *h, const uint8_t *sea, int n, float k) {
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) { int i = z * n + x, l = x ? i - 1 : i, r = x < n - 1 ? i + 1 : i, u = z ? i - n : i, d = z < n - 1 ? i + n : i; W->tmp[i] = sea[i] ? h[i] : h[i] + ((h[l] + h[r] + h[u] + h[d]) * 0.25f - h[i]) * k; }
    memcpy(h, W->tmp, sizeof(float) * (size_t)n * (size_t)n);
}
static arc_land_desc ld_desc(const arc_land_desc *d) {
    arc_land_desc q; memset(&q, 0, sizeof q); if (d) q = *d;
    if ((int)q.kind < 0 || q.kind >= ARC_LAND_COUNT) q.kind = ARC_LAND_HILLS;
    if ((int)q.look <= 0 || q.look >= ARC_LOOK_COUNT) q.look = LD_KIND[q.kind].look;
    q.samples = q.samples > 0 ? arc_clampi(q.samples, 33, 2049) : 257; if (!(q.size > 0)) q.size = 400;
    if (!(q.height > 0)) q.height = LD_KIND[q.kind].height * q.size;
    q.worn = q.worn < 0 ? 0 : q.worn > 0 ? arc_clampf(q.worn, 0, 4) : 1; q.rough = q.rough < 0 ? 0 : q.rough > 0 ? arc_clampf(q.rough, 0, 4) : 1; q.flat_count = arc_clampi(q.flat_count, 0, 16); return q;
}
int arc_land_heights(const arc_land_desc *desc, float *out, float *flow) {
    arc_land_desc d = ld_desc(desc); int N = d.samples; if (!out) return N;
    size_t cells = (size_t)N * (size_t)N; float *h = (float *)arc__xalloc(sizeof(float) * cells), *raw = (float *)arc__xalloc(sizeof(float) * cells), *up = (float *)arc__xalloc(sizeof(float) * cells), *wat = (float *)arc__xalloc(sizeof(float) * cells); uint8_t *sea = (uint8_t *)arc__xalloc(cells);
    ld_work W; W.to = (int *)arc__xalloc(sizeof(int) * cells); W.order = (int *)arc__xalloc(sizeof(int) * cells); W.heap = (ld_node *)arc__xalloc(sizeof(ld_node) * cells); W.seen = (uint8_t *)arc__xalloc(cells); W.area = (float *)arc__xalloc(sizeof(float) * cells); W.tmp = (float *)arc__xalloc(sizeof(float) * cells);
    float H = d.height, worn = arc_minf(LD_KIND[d.kind].worn * arc_minf(d.worn, 1), 1), power = arc_maxf(d.worn, 1), talus = LD_KIND[d.kind].talus, uplift = H / 5; bool canyon = d.kind == ARC_LAND_CANYON, any = false;
    int levels = 1; while (((N - 1) >> levels) >= 64) levels++;
    int before = 0;
    for (int L = levels - 1; L >= 0; L--) {
        int n = L ? ((N - 1) >> L) + 1 : N; float cell = d.size / (float)(n - 1); any = false;
        if (before) {   /* the coarser land, taken over */
            memcpy(W.tmp, h, sizeof(float) * (size_t)before * (size_t)before);
            for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) { float fx = (float)x * (float)(before - 1) / (float)(n - 1), fz = (float)z * (float)(before - 1) / (float)(n - 1); int a = arc_mini((int)fx, before - 2), b = arc_mini((int)fz, before - 2); fx -= (float)a; fz -= (float)b; const float *q = W.tmp + b * before + a; h[z * n + x] = (q[0] * (1 - fx) + q[1] * fx) * (1 - fz) + (q[before] * (1 - fx) + q[before + 1] * fx) * fz; }
        }
        for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
            int i = z * n + x; float u = (float)x / (float)(n - 1) * 2 - 1, v = (float)z / (float)(n - 1) * 2 - 1; ld_shape(&d, u, v, &raw[i], &up[i], &wat[i]); sea[i] = wat[i] > 0; any = any || sea[i];
            if (!before) h[i] = raw[i] * H * (canyon ? 1.0f : 0.3f);
            h[i] += (ld_n(u, v, 11.0f * (float)(1 << (levels - 1 - L)), 2, d.seed * 31u + (uint32_t)L) - 0.5f) * H * 0.03f / (float)(1 << (levels - 1 - L)); if (sea[i]) h[i] = 0; else if (h[i] < 0) h[i] = 0;
        }
        int rounds = worn <= 0 ? 0 : canyon ? (L == levels - 1 ? 22 : 6) : L == levels - 1 ? 60 : L == 0 && levels > 1 ? 5 : 12; float dt = canyon ? 0.028f : 0.16f, soft = LD_KIND[d.kind].soft;
        for (int r = 0; r < rounds; r++) {
            if (!canyon) for (int i = 0; i < n * n; i++) if (!sea[i]) h[i] += up[i] * uplift * dt * power;
            ld_drain(&W, h, sea, any, n, cell);
            for (int k = 0; k < n * n; k++) {   /* from the water upwards: every cell after the one it runs to */
                int i = W.order[k], j = W.to[i]; if (j == i) { h[i] = 0; continue; }
                float dist = cell * ((i % n != j % n && i / n != j / n) ? 1.41421356f : 1.0f), hard = 0.55f + 0.9f * ld_n((float)(i % n) * cell / d.size, (float)(i / n) * cell / d.size, 24, 2, d.seed + 5), F = dt * power * hard * arc_sqrtf(W.area[i]) / dist;
                h[i] = (h[i] + F * h[j]) / (1 + F); float most = h[j] + dist * talus; if (h[i] > most) h[i] += (most - h[i]) * (canyon ? 1.0f : 0.7f);
            }
            if (soft > 0) ld_smooth(&W, h, sea, n, soft);
            if (L == levels - 1 && r == rounds / 2 && !canyon) { float top = 1e-6f; for (int i = 0; i < n * n; i++) top = arc_maxf(top, h[i]); uplift *= arc_clampf(H / top, 0.2f, 5); }   /* on the way to the height asked for */
        }
        before = n;
    }
    float cell = d.size / (float)(N - 1), top = 1e-6f;
    if (canyon) for (size_t i = 0; i < cells; i++) {   /* hard layers of rock stand as cliffs, soft ones lie flat between them */
        if (sea[i]) continue;
        float u = (float)(i % (size_t)N) / (float)(N - 1), v = (float)(i / (size_t)N) / (float)(N - 1), t = h[i] / H * 4.0f + (ld_n(u, v, 5, 3, d.seed + 8) - 0.5f) * 0.35f, b = floorf(t), f = t - b; h[i] = arc_maxf((b + 0.22f * f + 0.78f * ld_ss(0.42f, 0.74f, f)) / 4 * H, h[i] * 0.12f);
    }
    for (size_t i = 0; i < cells; i++) { float q = h[i]; if (worn < 1 && !sea[i]) q = raw[i] * H * (1 - worn) + q * worn; h[i] = q; top = arc_maxf(top, q); }
    if (d.kind == ARC_LAND_DUNES) for (int r = 0; r < 60; r++) for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {   /* sand slides down what is too steep for it */
        int i = z * N + x; for (int k = 0; k < 4; k++) { int a = x + LD_X[k], b = z + LD_Z[k]; if (a < 0 || b < 0 || a >= N || b >= N) continue; int j = b * N + a; float over = h[i] - h[j] - cell * talus * (top / H); if (over > 0) { h[i] -= over * 0.24f; h[j] += over * 0.24f; } }
    }
    for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {   /* to the height asked for; small bumps, more on slopes; beds under the water */
        int i = z * N + x; float u = (float)x / (float)(N - 1) * 2 - 1, v = (float)z / (float)(N - 1) * 2 - 1;
        int l = x ? i - 1 : i, r = x < N - 1 ? i + 1 : i, a = z ? i - N : i, b = z < N - 1 ? i + N : i; float sx = (h[r] - h[l]) / ((float)(r - l) * cell), sz = (h[b] - h[a]) / ((float)((b - a) / N) * cell), s = arc_minf(arc_sqrtf(sx * sx + sz * sz), 1.2f);
        float bump = (ld_n(u, v, d.size * 0.055f, 4, d.seed + 21) - 0.5f) * d.rough * LD_KIND[d.kind].detail * (0.35f + 3.2f * s) * arc_minf(1, H * 0.03f), y = h[i] * (H / top);
        if (wat[i] > 0) { float in = wat[i] * d.size * 0.5f; y = -arc_minf(in * 0.28f, arc_maxf(H * 0.05f, 1.6f) * (0.4f + 0.6f * ld_ss(0, 0.2f, wat[i]))) - 0.01f; } else if (LD_KIND[d.kind].water) { float away = -wat[i] * d.size * 0.5f, low = 0.01f + arc_minf(away * 0.10f, 0.9f), most = 0.02f + away * (canyon ? 0.9f : 0.22f) + away * away * 0.03f; y = arc_clampf(y + bump * ld_ss(0, 0.05f, -wat[i]), low, arc_maxf(most, low)); } else y = arc_maxf(y + bump, 0) + 0.05f;
        out[i] = y;
    }
    for (int k = 0; k < d.flat_count; k++) {   /* level places */
        float px = (d.flat[k].x / d.size + 0.5f) * (float)(N - 1), pz = (d.flat[k].z / d.size + 0.5f) * (float)(N - 1), rad = arc_maxf(d.flat[k].y, cell) / cell, far_out = rad * 1.6f + 3; double sum = 0; int cnt = 0;
        int x0 = arc_maxi((int)(px - far_out), 0), x1 = arc_mini((int)(px + far_out) + 1, N - 1), z0 = arc_maxi((int)(pz - far_out), 0), z1 = arc_mini((int)(pz + far_out) + 1, N - 1);
        for (int pass = 0; pass < 2; pass++) { float level = cnt ? arc_maxf((float)(sum / (double)cnt), 0.6f) : 0.6f; for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) { float ex = (float)x - px, ez = (float)z - pz, q = arc_sqrtf(ex * ex + ez * ez); if (!pass) { if (q <= rad) { sum += (double)out[z * N + x]; cnt++; } } else out[z * N + x] += (level - out[z * N + x]) * (1 - ld_ss(rad, far_out, q)); } }
    }
    if (flow) { memcpy(h, out, sizeof(float) * cells); ld_drain(&W, h, sea, any, N, cell); memcpy(flow, W.area, sizeof(float) * cells); }
    free(h); free(raw); free(up); free(wat); free(sea); free(W.to); free(W.order); free(W.heap); free(W.seen); free(W.area); free(W.tmp); return N;
}

/* ---- the look ---- */
enum { LP_GRASS, LP_EARTH, LP_ROCK, LP_SNOW, LP_SAND };
static const struct { struct { uint32_t a, b; int how; } l[4]; float snow, rock, metres[4]; uint32_t vary, stripes; } LD_LOOK[ARC_LOOK_COUNT] = {   /* snow: how far up (0..1; 2 = never); rock: from this slope (degrees); vary: the large patches' tint; stripes: rock layers' tint, 0 = none */
    /* auto */     { { { 0, 0, 0 } }, 0, 0, { 0 }, 0, 0 },
    /* green */    { { { 0x35531F, 0x6F8C3E, LP_GRASS }, { 0x7C6848, 0xAE9870, LP_EARTH }, { 0x55524C, 0x99948A, LP_ROCK }, { 0xDDE5EE, 0xFFFFFF, LP_SNOW } }, 0.86f, 36, { 6, 5, 10, 8 }, 0xE8D08C, 0 },
    /* alpine */   { { { 0x3E5628, 0x7A8648, LP_GRASS }, { 0x665C50, 0x9C9282, LP_EARTH }, { 0x4A4B50, 0x94969C, LP_ROCK }, { 0xDDE5EE, 0xFFFFFF, LP_SNOW } }, 0.52f, 37, { 6, 5, 10, 8 }, 0xD8C890, 0 },
    /* tropical */ { { { 0x2F5A20, 0x6E9438, LP_GRASS }, { 0xD0B884, 0xF4E4BC, LP_SAND },  { 0x3E3A36, 0x7E766A, LP_ROCK }, { 0x2A3E1C, 0x54682E, LP_GRASS } }, 2, 38, { 6, 7, 9, 7 }, 0xF0DC90, 0 },
    /* desert */   { { { 0xC09A5C, 0xE2C084, LP_SAND },  { 0x9A6A40, 0xC89868, LP_EARTH }, { 0x864A2C, 0xCB8656, LP_ROCK }, { 0x6A3E28, 0xA46A44, LP_EARTH } }, 2, 36, { 7, 5, 10, 6 }, 0xE8A878, 0xB06040 },
    /* snow */     { { { 0xDCE4EE, 0xFDFEFF, LP_SNOW },  { 0x7E7E80, 0xC8CED6, LP_EARTH }, { 0x3E424A, 0x8A919C, LP_ROCK }, { 0xDCE4EE, 0xFFFFFF, LP_SNOW } }, 0.45f, 47, { 8, 5, 10, 8 }, 0xC8D8F0, 0 },
    /* volcanic */ { { { 0x2A2626, 0x524A48, LP_EARTH }, { 0x3A302C, 0x6E5A4E, LP_EARTH }, { 0x1A181A, 0x4A4648, LP_ROCK }, { 0x6A2E1C, 0xA85A34, LP_EARTH } }, 0.70f, 36, { 6, 5, 9, 6 }, 0xB88878, 0 } };
static float ld_hash(int x, int y, int per, uint32_t s) { x = ((x % per) + per) % per; y = ((y % per) + per) % per; uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ (s * 83492791u); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (float)(h & 0xFFFFFFu) / 16777216.0f; }
static float ld_per(float u, float v, int per, int oct, uint32_t s) {   /* noise that repeats at 1 */
    float sum = 0, amp = 0.5f, all = 0; for (int o = 0; o < oct; o++) { float x = u * (float)per, y = v * (float)per; int ix = (int)floorf(x), iy = (int)floorf(y); float fx = x - (float)ix, fy = y - (float)iy; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); float a = ld_hash(ix, iy, per, s) * (1 - fx) + ld_hash(ix + 1, iy, per, s) * fx, b = ld_hash(ix, iy + 1, per, s) * (1 - fx) + ld_hash(ix + 1, iy + 1, per, s) * fx; sum += amp * (a * (1 - fy) + b * fy); all += amp; amp *= 0.5f; per *= 2; s += 101; } return sum / all;
}
static float ld_cells(float u, float v, int per, uint32_t s, float *id) {   /* stones: distance to the edge between the two nearest points, 0 at the crack */
    float x = u * (float)per, y = v * (float)per, d1 = 9, d2 = 9; int ix = (int)floorf(x), iy = (int)floorf(y); *id = 0;
    for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { float px = (float)(ix + a) + ld_hash(ix + a, iy + b, per, s) - x, py = (float)(iy + b) + ld_hash(ix + a, iy + b, per, s + 7) - y, d = sqrtf(px * px + py * py); if (d < d1) { d2 = d1; d1 = d; *id = ld_hash(ix + a, iy + b, per, s + 13); } else if (d < d2) d2 = d; }
    return d2 - d1;
}
void arc_land_textures(arc_land_look look, uint32_t seed, arc_texture out[4]) {
    if (!out) return;
    if ((int)look <= 0 || look >= ARC_LOOK_COUNT) look = ARC_LOOK_GREEN;
    enum { T = 512 }; float *hh = (float *)arc__xalloc(sizeof(float) * T * T), *cc = (float *)arc__xalloc(sizeof(float) * T * T); uint8_t *px = (uint8_t *)arc__xalloc(T * T * 4);
    for (int k = 0; k < 4; k++) {
        uint32_t s = seed * 13u + (uint32_t)k * 577u + 3; int how = LD_LOOK[look].l[k].how;
        for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {   /* a height and a colour value for each pixel */
            float u = ((float)x + 0.5f) / T, v = ((float)y + 0.5f) / T, id, h, c;
            if (how == LP_GRASS) { float w = ld_per(u, v, 5, 3, s), t = ld_per(u + (w - 0.5f) * 0.05f, v, 48, 2, s + 5), q = ld_per(u, v + (w - 0.5f) * 0.05f, 64, 2, s + 9); h = 0.55f * t + 0.45f * q; c = 0.30f * w + 0.85f * h - 0.08f; }
            else if (how == LP_EARTH) { float g = ld_cells(u, v, 15, s, &id), g2, i2; g2 = ld_cells(u, v, 34, s + 40, &i2); float big = id > 0.62f ? ld_ss(0.05f, 0.4f, g) : 0, sm = i2 > 0.4f ? ld_ss(0.05f, 0.45f, g2) : 0, w = ld_per(u, v, 6, 5, s + 3); h = arc_maxf(0.35f * w + 0.15f, arc_maxf(big * (0.6f + 0.4f * id), sm * 0.55f)); c = big > 0.1f ? 0.35f + 0.6f * id : 0.15f + 0.7f * w; }
            else if (how == LP_ROCK) {   /* broken faces: a few sizes of ridged noise pulled about by a slower one, cracks where the ridges meet */
                float w = ld_per(u, v, 3, 5, s), uu = u + (w - 0.5f) * 0.35f, vv = v + (ld_per(u, v, 3, 5, s + 2) - 0.5f) * 0.35f, sum = 0, amp = 0.5f, crack = 1; int per = 5;
                for (int o = 0; o < 5; o++) { float r = fabsf(ld_per(uu, vv, per, 3, s + 20 + (uint32_t)o) * 2 - 1); if (o < 3) crack = arc_minf(crack, 0.72f + 0.28f * ld_ss(0, 0.05f, r)); sum += amp * (1 - r); amp *= 0.52f; per *= 2; }
                h = (1 - sum) * 0.9f * crack + 0.12f; c = 0.12f + 0.75f * h + 0.35f * (w - 0.35f) - 0.2f * (1 - crack); (void)id; }
            else if (how == LP_SAND) { float w = ld_per(u, v, 3, 3, s), r = 0.5f + 0.5f * sinf((v * 14 + (w - 0.5f) * 3.2f) * ARC_TAU); h = 0.35f * r + 0.3f * w + 0.18f * ld_per(u, v, 90, 1, s + 2); c = 0.55f * w + 0.22f * r + 0.25f * ld_per(u, v, 100, 1, s + 4); }
            else { float w = ld_per(u, v, 4, 5, s); h = w; c = 0.45f + 0.6f * w + 0.12f * ld_per(u, v, 110, 1, s + 2); }
            hh[y * T + x] = h; cc[y * T + x] = c;
        }
        static const float RELIEF[5] = { 1.5f, 3.2f, 3.6f, 1.4f, 2.0f };
        for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {   /* lit a little from one side, so the ground has relief in it */
            float e = (hh[y * T + ((x + 1) & (T - 1))] - hh[y * T + ((x + T - 1) & (T - 1))]) + (hh[((y + 1) & (T - 1)) * T + x] - hh[((y + T - 1) & (T - 1)) * T + x]), k2 = arc_clampf(1 - e * RELIEF[how] * 0.5f, 0.6f, 1.3f); uint32_t c = pl_mix(LD_LOOK[look].l[k].a, LD_LOOK[look].l[k].b, cc[y * T + x], k2);
            uint8_t *o = px + (y * T + x) * 4; o[0] = (uint8_t)(c >> 16); o[1] = (uint8_t)(c >> 8); o[2] = (uint8_t)c; o[3] = (uint8_t)(arc_clampf(hh[y * T + x], 0, 1) * 255);
        }
        out[k] = arc_texture_create_ex(T, T, px, ARC_TEX_MESH);
    }
    free(hh); free(cc); free(px);
}
static void ld_paint(ter_rec *T, arc_terrain t, arc_land_look look, uint32_t seed, float water, float snow, const float *flow, bool dry, bool dunes) {
    if ((int)look <= 0 || look >= ARC_LOOK_COUNT) look = ARC_LOOK_GREEN;
    int R = T->sres; float lo = 1e30f, top = -1e30f; for (int i = 0; i < T->sx * T->sz; i++) { lo = arc_minf(lo, T->h[i]); top = arc_maxf(top, T->h[i]); }
    lo = arc_maxf(lo + T->org.y, water); top += T->org.y; float range = arc_maxf(top - lo, 1), line = snow > 0 ? snow : snow < 0 ? 2 : LD_LOOK[look].snow, m = arc_minf(T->size_x, T->size_z) / 400;
    uint8_t *cm = (uint8_t *)arc__xalloc((size_t)R * (size_t)R * 4); float *soft = (float *)arc__xalloc(sizeof(float) * (size_t)T->sx * (size_t)T->sz), *tmp = (float *)arc__xalloc(sizeof(float) * (size_t)T->sx * (size_t)T->sz);
    /* the ground smoothed: what lies under it is a hollow (darker), above it a ridge */
    int br = arc_maxi((int)(5 / arc_maxf(T->dx, 0.01f)), 2); for (int z = 0; z < T->sz; z++) { double s = 0; for (int x = -br; x < T->sx; x++) { s += (double)ter_hs(T, x + br, z); if (x - br - 1 >= -br) s -= (double)ter_hs(T, x - br - 1, z); if (x >= 0) tmp[z * T->sx + x] = (float)(s / (double)(arc_mini(x + br, x + br) - arc_maxi(x - br, -br) + 1)); } }
    for (int x = 0; x < T->sx; x++) { double s = 0; for (int z = -br; z < T->sz; z++) { s += (double)tmp[arc_clampi(z + br, 0, T->sz - 1) * T->sx + x]; if (z - br - 1 >= -br) s -= (double)tmp[arc_clampi(z - br - 1, 0, T->sz - 1) * T->sx + x]; if (z >= 0) soft[z * T->sx + x] = (float)(s / (double)(z + br - arc_maxi(z - br, -br) + 1)); } }
    for (int py = 0; py < R; py++) for (int px = 0; px < R; px++) {
        float x, z; ter_splat_world(T, px, py, &x, &z); float h = ter_height(T, x, z), deg = arc_acosf(arc_clampf(ter_normal(T, x, z).y, -1, 1)) * (180 / ARC_PI), n = arc_noise_fbm2(x * 0.09f, z * 0.09f, 4, seed + 3) - 0.5f, big = arc_noise_fbm2(x * 0.012f / m, z * 0.012f / m, 4, seed + 4), up = (h - lo) / range;
        int ix = arc_clampi((int)((x - T->org.x) / T->dx + 0.5f), 0, T->sx - 1), iz = arc_clampi((int)((z - T->org.z) / T->dz + 0.5f), 0, T->sz - 1); float hollow = (soft[iz * T->sx + ix] - T->h[iz * T->sx + ix]) / arc_maxf(T->dx * (float)br * 0.35f, 0.01f), rain = flow && !dunes ? flow[iz * T->sx + ix] : 0;
        float w[4] = { 1, 0, 0, 0 }, rk = dunes ? 80 : LD_LOOK[look].rock + 5 - 8 * arc_clampf(up, 0, 1), k;   /* (bare rock comes sooner higher up) */
        k = ld_ss(rk - 9, rk - 1, deg + n * 24) * (LD_LOOK[look].l[1].how == LP_SAND ? 0.15f : 0.75f); k = arc_maxf(k, ld_ss(0.64f, 0.76f, big + n * 0.35f) * 0.5f);   /* earth: below the rock, and in patches */
        if (rain > 0) k = arc_maxf(k, ld_ss(1200, 6000, rain) * ld_ss(4, 9, deg) * (LD_LOOK[look].l[1].how == LP_SAND ? 0.3f : 0.8f));                                 /* and along streams */
        if (!dry) k = arc_maxf(k, 1 - ld_ss(0.30f, 0.75f, h - water + n * 0.6f));                                              /* shores and beds */
        for (int c = 0; c < 4; c++) w[c] *= 1 - k;
        w[1] += k;
        k = ld_ss(rk - 3, rk + 5, deg + n * 14 - hollow * 3); for (int c = 0; c < 4; c++) w[c] *= 1 - k;
        w[2] += k;
        k = line < 2 ? ld_ss(line - 0.05f, line + 0.06f, up + n * 0.16f + hollow * 0.03f) * (1 - ld_ss(rk + 7, rk + 19, deg + n * 12)) : 0; for (int c = 0; c < 4; c++) w[c] *= 1 - k;
        w[3] += k;
        if (LD_LOOK[look].snow >= 2 && line >= 2 && !dunes) { k = ld_ss(0.55f, 0.68f, arc_noise_fbm2(x * 0.02f / m + 40, z * 0.02f / m, 4, seed + 9) + n * 0.3f) * 0.8f * w[0]; w[0] -= k; w[3] += k; }   /* no snow here: patches of the fourth ground */
        ter_splat_put(T, px, py, w);
        /* the colour map: large patches, hollows darker, layers in the rock */
        float shade = arc_clampf(0.93f - 0.20f * arc_clampf(hollow, 0, 1) + 0.07f * arc_clampf(-hollow, 0, 1) + 0.10f * n, 0.6f, 1), vary = arc_clampf((big - 0.35f) * 2.2f, 0, 1) * 0.5f * (1 - 0.7f * w[2]) * (1 - w[3] * (line < 2 ? 1.0f : 0.0f)); uint32_t c = pl_mix(0xFFFFFF, LD_LOOK[look].vary, vary, shade);
        if (LD_LOOK[look].stripes) { float s = arc_noise_fbm2((h + n * 1.5f) * 0.55f, 0.5f, 3, seed + 6), q = ld_ss(0.42f, 0.62f, s) * w[2]; c = pl_mix(c, LD_LOOK[look].stripes, q * 0.6f, 1); }
        uint8_t *o = cm + ((size_t)py * (size_t)R + (size_t)px) * 4; o[0] = (uint8_t)(c >> 16); o[1] = (uint8_t)(c >> 8); o[2] = (uint8_t)c; o[3] = 255;
    }
    ter_splat_upload(T); arc_texture ct = arc_texture_create_ex(R, R, cm, ARC_TEX_SMOOTH); arc_terrain_set_color_map(t, ct); arc_texture_destroy(ct); free(cm); free(soft); free(tmp);
}
void arc_land_paint(arc_terrain t, arc_land_look look, uint32_t seed, float water, float snow) { ter_rec *T = ter_get(t); if (T) ld_paint(T, t, look, seed, water, snow, NULL, false, false); }
arc_terrain arc_land_create(const arc_land_desc *desc) {
    arc_land_desc d = ld_desc(desc); size_t n = (size_t)d.samples * (size_t)d.samples; float *h = (float *)arc__xalloc(sizeof(float) * n), *flow = (float *)arc__xalloc(sizeof(float) * n); arc_land_heights(&d, h, flow);
    arc_texture l[4]; arc_land_textures(d.look, d.seed, l); arc_terrain_desc td; memset(&td, 0, sizeof td); td.heights = h; td.samples_x = td.samples_z = d.samples; td.size_x = td.size_z = d.size; td.origin = arc_v3_make(-d.size / 2, 0, -d.size / 2); td.layer_count = 4; td.splat_sharpness = 0.55f; td.cliffs = true; td.splat_res = d.size > 600 || d.samples > 300 ? 1024 : 512;
    for (int i = 0; i < 4; i++) { td.layers[i] = l[i]; td.layer_scale[i] = 1 / LD_LOOK[d.look].metres[i]; }
    arc_terrain t = arc_terrain_create(&td); for (int i = 0; i < 4; i++) arc_texture_destroy(l[i]);
    ter_rec *T = ter_get(t); if (T) ld_paint(T, t, d.look, d.seed, 0, 0, flow, !LD_KIND[d.kind].water, d.kind == ARC_LAND_DUNES);
    free(h); free(flow); return t;
}

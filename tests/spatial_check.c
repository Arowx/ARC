/* arc_spatial's searches (0.12.0) against a plain look at everybody, on random grids, then again from arc_jobs_run on 1, 3 and 8 threads.  By hand:
     cc -std=c11 -O2 -Iinclude -DARC_HEADLESS_ONLY -D_GNU_SOURCE tests/spatial_check.c src/arc.c -o build/spatial_check -lm -lpthread && build/spatial_check --headless */
#include "arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void arc__jobs_cores(int n);
enum { N = 3000, Q = 240, OUT = 400 };
typedef struct { float x, z, r, x1, z1; uint32_t mask; int max, filter; int got[3], list[2][OUT]; } ask;
static arc_spatial S; static ask A[Q], B[Q]; static uint8_t *mem;
static bool odd(int id, void *user) { return id % *(int *)user != 0; }
static void search(ask *a) {
    a->got[0] = arc_spatial_query_radius(&S, a->x, a->z, a->r, a->mask, a->list[0], a->max);
    a->got[1] = arc_spatial_query_rect(&S, a->x, a->z, a->x1, a->z1, a->mask, a->list[1], a->max);
    a->got[2] = arc_spatial_nearest(&S, a->x, a->z, a->r, a->mask, a->filter ? odd : NULL, &a->filter);
}
static bool idx_less(int a, int b) { return S.id[a] < S.id[b] || (S.id[a] == S.id[b] && a < b); }
static void cut(int *v, int found, int *out, int max) {
    for (int i = 1; i < found; i++) { int t = v[i], k = i - 1; while (k >= 0 && idx_less(t, v[k])) { v[k + 1] = v[k]; k--; } v[k + 1] = t; }
    for (int i = 0; i < found && i < max; i++) out[i] = S.id[v[i]];
}
static void plain(ask *a) {   /* (the same sums, over everybody) */
    static int v[N]; int best = -1; float bd = 0; a->got[0] = a->got[1] = 0;
    for (int i = 0; i < S.n; i++) if (S.mask[i] & a->mask) { float dx = S.x[i] - a->x, dz = S.z[i] - a->z, t = a->r + S.r[i]; if (dx * dx + dz * dz <= t * t) v[a->got[0]++] = i; }
    cut(v, a->got[0], a->list[0], a->max);
    float x0 = arc_minf(a->x, a->x1), x1 = arc_maxf(a->x, a->x1), z0 = arc_minf(a->z, a->z1), z1 = arc_maxf(a->z, a->z1);
    for (int i = 0; i < S.n; i++) if (S.mask[i] & a->mask) { float px = arc_clampf(S.x[i], x0, x1), pz = arc_clampf(S.z[i], z0, z1), dx = S.x[i] - px, dz = S.z[i] - pz; if (dx * dx + dz * dz <= S.r[i] * S.r[i]) v[a->got[1]++] = i; }
    cut(v, a->got[1], a->list[1], a->max);
    for (int i = 0; i < S.n; i++) if (S.mask[i] & a->mask) {
        float dx = S.x[i] - a->x, dz = S.z[i] - a->z, d = arc_sqrtf(dx * dx + dz * dz) - S.r[i];
        if (d > a->r || (a->filter && !odd(S.id[i], &a->filter)) || (best >= 0 && (d > bd || (d == bd && !idx_less(i, best))))) continue;
        best = i; bd = d;
    }
    a->got[2] = best >= 0 ? S.id[best] : -1;
}
static void job(int from, int to, void *u) { (void)u; for (int i = from; i < to; i++) search(&B[i]); }
static void check_init(void) {
    arc_rng r; arc_rng_seed(&r, 12, 1); int bad = 0, asked = 0, few = 0; mem = (uint8_t *)malloc(64 << 20);
    for (int g = 0; g < 300; g++) {
        arc_arena a; arc_arena_init(&a, mem, 64 << 20);
        float w = arc_rng_rangef(&r, 4, 400), h = arc_rng_rangef(&r, 4, 400), ox = arc_rng_rangef(&r, -300, 300), cell = g % 7 == 0 ? 0.25f : arc_rng_rangef(&r, 0.5f, 30); bool whole = g % 3 == 0;
        arc_spatial_init(&S, &a, N, cell, ox, -h * 0.5f, ox + w, h * 0.5f); if (g % 5 == 0) S.cmask = NULL;   /* (an arena with no room for it) */
        int n = g % 11 == 0 ? arc_rng_range(&r, 0, 12) : arc_rng_range(&r, 1, N); float big = arc_rng_range(&r, 0, 3) ? 1.0f : 12.0f;
        for (int i = 0; i < n; i++) {   /* some beyond the edges, some at the same place, some ids twice, one team far away */
            float x = ox + arc_rng_rangef(&r, -0.1f, 1.1f) * w, z = arc_rng_rangef(&r, -0.6f, 0.6f) * h; if (whole) { x = (float)(int)x; z = (float)(int)z; }
            uint32_t m = 1u << arc_rng_range(&r, 0, 3); if (g % 4 == 1) m = x > ox + w * 0.8f ? 2u : 1u;
            arc_spatial_insert(&S, arc_rng_range(&r, 0, 9) ? i * 7 % 2999 : arc_rng_range(&r, -5, 40), x, z, whole ? 0.5f : arc_rng_rangef(&r, 0, big), m);
        }
        for (int i = 0; i < Q; i++) {
            ask *k = &A[i]; memset(k, 0, sizeof *k); k->x = ox + arc_rng_rangef(&r, -0.3f, 1.3f) * w; k->z = arc_rng_rangef(&r, -0.8f, 0.8f) * h; if (whole) { k->x = (float)(int)k->x; k->z = (float)(int)k->z; }
            k->r = arc_rng_range(&r, 0, 3) ? arc_rng_rangef(&r, 0, 30) : arc_rng_rangef(&r, 0, 900); k->x1 = k->x + arc_rng_rangef(&r, -40, 40); k->z1 = k->z + arc_rng_rangef(&r, -40, 40);
            k->mask = (uint32_t)arc_rng_range(&r, 0, 15); k->max = arc_rng_range(&r, 0, 2) ? arc_rng_range(&r, 0, 40) : OUT; k->filter = arc_rng_range(&r, 0, 2) ? 0 : arc_rng_range(&r, 2, 5);
            B[i] = *k; plain(k); search(&B[i]); if (memcmp(k, &B[i], sizeof *k)) { if (!bad++) printf("grid %d ask %d: %d %d, %d %d, nearest %d %d\n", g, i, k->got[0], B[i].got[0], k->got[1], B[i].got[1], k->got[2], B[i].got[2]); } asked++; few += k->got[2] >= 0;
        }
        arc_spatial_build(&S); uint32_t t0 = S.tests[0];
        for (int c = 0; c < 3; c++) {
            arc__jobs_cores(c == 0 ? 1 : c == 1 ? 3 : 8); for (int i = 0; i < Q; i++) { memset(B[i].got, 0, sizeof B[i].got); memset(B[i].list, 0, sizeof B[i].list); }
            for (int again = 0; again < 3; again++) arc_jobs_run(job, Q, 7, NULL);
            if (memcmp(A, B, sizeof A)) { bad++; printf("grid %d: another answer in jobs (%d)\n", g, c); }
        }
        if (S.tests[0] != t0) bad++;
    }
    printf("ARC spatial check %s: %d searches of each kind, %d with somebody near, %d wrong\n", bad ? "FAILED" : "OK", asked, few, bad); exit(bad != 0);
}
static void check_none(void) {}
static void check_draw(float a) { (void)a; }
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "spatial check", .width = 64, .height = 64, .init = check_init, .tick = check_none, .draw = check_draw }; }

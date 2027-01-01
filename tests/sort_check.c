/* The draw list's sort against the plain comparison sort it replaced (0.11.8), on random lists. By hand, with the whole engine in this file:
     cc -std=c11 -O2 -Iinclude -DARC_HEADLESS_ONLY -D_GNU_SOURCE tests/sort_check.c -o build/sort_check -lm && build/sort_check --headless */
#include "../src/arc.c"
static void sort_init(void) {
    enum { N = 60000 }; static int a[N], b[N], t[N]; static uint8_t hide[N]; arc_rng r; arc_rng_seed(&r, 8, 1); int bad = 0, runs = 0; double ms[2] = { 0, 0 };
    R.raw = (raw_instance *)realloc(R.raw, sizeof(raw_instance) * N); R.raw_cap = N;
    for (int k = 0; k < 400; k++) {
        int n = k < 390 ? arc_rng_range(&r, 0, 700) : N, few = arc_rng_range(&r, 1, 40), wide = k % 3 == 0, slots = arc_rng_range(&r, 0, 2); bool h = k & 1;
        for (int i = 0; i < n; i++) {
            raw_instance *q = &R.raw[i]; memset(q, 0, sizeof *q); static const int S[8] = { SL_BG, SL_PRE, SL_PAINT, SL_POST, SL_XRAY, SL_XOBJ, SL_TRANS, SL_OVER };
            q->slot = slots == 0 ? SL_PAINT : slots == 1 ? SL_TRANS : S[arc_rng_range(&r, 0, 7)]; q->order = q->slot == SL_PAINT || arc_rng_range(&r, 0, 2) ? 0 : arc_rng_range(&r, -3, 3) * (k % 50 == 7 ? 100000000 : 1);
            q->depth = arc_rng_range(&r, 0, 3) ? arc_rng_rangef(&r, 0, 300) : (float)arc_rng_range(&r, 0, 4); q->key = (uint32_t)arc_rng_range(&r, 0, few); q->paint = (uint32_t)arc_rng_range(&r, 0, 3);
            q->paint2 = wide ? arc_rng_u32(&r) : (uint32_t)arc_rng_range(&r, 0, 5) * 0x112233u; q->paint3 = wide ? arc_rng_u32(&r) : 0; q->shd = arc_rng_range(&r, 0, 2); q->pat = arc_rng_range(&r, 0, 2); q->glw = arc_rng_range(&r, 0, 2);
            hide[i] = (uint8_t)arc_rng_range(&r, 0, 1); a[i] = b[i] = i;
        }
        double t0 = arc_real_time(); sort_specials(a, t, n, h ? hide : NULL, 0); double t1 = arc_real_time(); specials_merge(b, t, n, h ? hide : NULL, 0); double t2 = arc_real_time(); if (n == N) { ms[0] += (t1 - t0) * 100; ms[1] += (t2 - t1) * 100; }
        if (memcmp(a, b, sizeof(int) * (size_t)n)) bad++;
        runs++;
    }
    printf("ARC sort check %s: %d lists, %d in another order; %d things: %.2f ms, comparing %.2f ms\n", bad ? "FAILED" : "OK", runs, bad, N, ms[0], ms[1]); exit(bad != 0);
}
static void sort_none(void) {}
static void sort_draw(float a) { (void)a; }
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "sort check", .width = 64, .height = 64, .init = sort_init, .tick = sort_none, .draw = sort_draw }; }

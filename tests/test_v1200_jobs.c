/* ARC 0.12.0 self-test: jobs, arc_spatial searches from several threads, arc_flow with many fields and a budget. Included by test_core.c. The long comparison of the searches: spatial_check.c */
void arc__jobs_cores(int n); int arc__job_errors(void); void arc__flow_tick(void);
static struct { int seen[1000], from[40], to[40]; uint32_t sum[40]; } V12; static arc_spatial v12_s;
static void v12_fill(int from, int to, void *user) { int q = from / *(int *)user; V12.from[q] = from; V12.to[q] = to; for (int i = from; i < to; i++) { V12.seen[i]++; V12.sum[q] += (uint32_t)i * 2654435761u; } }
static void v12_deep(int from, int to, void *user) { (void)user; int p = 5; for (int i = from; i < to; i++) { int o = i * 100; (void)o; if (i == 3) arc_jobs_run(v12_fill, 200, p, &p); } }
static void v12_wrong(int from, int to, void *user) {
    arc_voice *v = (arc_voice *)user; (void)to;
    if (from == 0) { arc_rand_u32(); arc_draw_line(arc_v3_make(0, 0, 0), arc_v3_make(1, 0, 0), 0xFFFFFF); *v = arc_play((arc_sound){ 1 }, 1, 0); char *p = (char *)arc_arena_alloc(arc_frame(), 64, 16); if (p) memset(p, 1, 64); }
}
typedef struct { int got, near_, ids[24]; } v12_ask; static v12_ask v12_a[2][300];
static void v12_search(int from, int to, void *user) {
    v12_ask *a = (v12_ask *)user;
    for (int i = from; i < to; i++) { float x = (float)(i * 37 % 120) - 10, z = (float)(i * 53 % 90) - 5; a[i].got = arc_spatial_query_radius(&v12_s, x, z, (float)(i % 17), 1u << (i % 3), a[i].ids, 24); a[i].near_ = arc_spatial_nearest(&v12_s, x, z, 60, 1u << (i % 3), NULL, NULL); }
}
static arc_flow v12_f; static int v12_fld[12]; static arc_v2 v12_d[3][900];
static void v12_sample(int from, int to, void *user) { arc_v2 *d = (arc_v2 *)user; for (int i = from; i < to; i++) d[i] = arc_flow_dir(v12_f, v12_fld[i % 12], arc_v3_make((float)(i % 63) + 0.3f, 0, (float)(i * 7 % 63) + 0.6f)); }
static arc_v3 v12_goal(int i) { return arc_v3_make((float)(i % 64) + 0.5f, 0, (float)(i / 64 * 9 % 64) + 0.5f); }
static void v12_old_save(const uint8_t *now, uint8_t *old, int w, int h, int nf) {   /* the same save as an ARC before 0.12.0 wrote it: fields of 24 bytes, without `turn` */
    size_t head = 16 + (size_t)(w * h) * 2; memcpy(old, now, head); old[3] = 0x57; const uint8_t *p = now + head; uint8_t *q = old + head;
    for (int k = 0; k < nf; k++) { memcpy(q, p, 20); memcpy(q + 20, p + 24, 4); p += 28; q += 24; }
    memcpy(q, p, 12);
}
static void v1200_init(void) {
    CHECK(ARC_HAS_JOBS == 1200 && ARC_HAS_FLOW_BUDGET == 1200);
    static const int cores[4] = { 1, 3, 8, 0 };
    /* every piece once, the same pieces whatever the cores; a run inside a run */
    for (int c = 0; c < 4; c++) {
        arc__jobs_cores(cores[c]); CHECK(arc_jobs_count() >= 1);
#if !defined(__EMSCRIPTEN__)
        CHECK(!cores[c] || arc_jobs_count() == cores[c]);   /* (0.12.1: the headless build on Windows had one) */
#endif
        for (int again = 0; again < 50; again++) {
            int piece = 30, ok = 0; memset(&V12, 0, sizeof V12); arc_jobs_run(v12_fill, 1000, piece, &piece);
            uint32_t sum = 0, all = 0; for (int i = 0; i < 1000; i++) { ok += V12.seen[i] == 1; all += (uint32_t)i * 2654435761u; }
            for (int q = 0; q < 34; q++) { sum += V12.sum[q]; ok += V12.from[q] == q * 30 && V12.to[q] == (q == 33 ? 1000 : q * 30 + 30); }
            if (ok != 1034 || sum != all) { CHECK(!"jobs: a piece missing, twice or of another size"); break; }
        }
        memset(&V12, 0, sizeof V12); arc_jobs_run(v12_deep, 8, 1, NULL); int ok = 0; for (int i = 0; i < 200; i++) ok += V12.seen[i] == 1; CHECK(ok == 200);
        arc_jobs_run(v12_fill, 0, 1, NULL); arc_jobs_run(NULL, 5, 1, NULL);
    }
    /* what a job must not do is said, with one core too, and never outside one */
    for (int c = 0; c < 2; c++) {
        arc__jobs_cores(cores[c]); int e = arc__job_errors(); arc_voice v = { 7 }; arc_jobs_run(v12_wrong, 2, 1, &v); CHECK(arc__job_errors() == e + 4 && v.id == 0);
        arc_rand_u32(); CHECK(arc__job_errors() == e + 4);
    }
    /* searches from several threads, after arc_spatial_build: the same answers, and the hash is left as it was */
    static uint8_t mem[1 << 17]; arc_arena a; arc_arena_init(&a, mem, sizeof mem); CHECK(arc_spatial_init(&v12_s, &a, 800, 4, 0, 0, 100, 80));
    for (int i = 0; i < 800; i++) arc_spatial_insert(&v12_s, (i * 31) % 790, (float)(i * 71 % 113) - 5, (float)(i * 43 % 97) - 6, (float)(i % 4) * 0.3f, i % 9 ? 1u << (i % 2) : 4u);
    v12_search(0, 300, v12_a[0]); uint32_t tests = arc_spatial_get_stats(&v12_s).tests; CHECK(tests > 0); arc_spatial_build(&v12_s);
    for (int c = 0; c < 3; c++) { arc__jobs_cores(cores[c]); memset(v12_a[1], 0, sizeof v12_a[1]); arc_jobs_run(v12_search, 300, 7, v12_a[1]); CHECK(!memcmp(v12_a[0], v12_a[1], sizeof v12_a[0])); }
    CHECK(arc_spatial_get_stats(&v12_s).tests == tests);
    /* an arena measured for an older ARC (60 bytes an item, 4 a cell, a little for alignment) still does */
    arc_arena_init(&a, mem, 800 * 60 + 4 * 501 + 160); CHECK(arc_spatial_init(&v12_s, &a, 800, 4, 0, 0, 100, 80) && !v12_s.cmask); arc_spatial_insert(&v12_s, 5, 90, 70, 0, 2); arc_spatial_insert(&v12_s, 6, 50, 40, 0, 1); CHECK(arc_spatial_nearest(&v12_s, 1, 1, 200, 2, NULL, NULL) == 5 && arc_spatial_nearest(&v12_s, 1, 1, 200, 3, NULL, NULL) == 6);
    /* 400 fields at once: none recycled, each found again by its goal */
    arc_flow f = arc_flow_create(64, 64, arc_v3_make(0, 0, 0), 1, 400); int same = 0;
    for (int i = 0; i < 400; i++) { int k = arc_flow_field(f, v12_goal(i), 0); same += k == i; }
    for (int i = 399; i >= 0; i--) same += arc_flow_field(f, v12_goal(i), 0) == i;
    arc_flow_stats st = arc_flow_get_stats(f); CHECK(same == 800 && st.fields == 400 && st.evictions == 0 && st.builds == 400 && st.max_fields == 400);
    /* full: the least recently used goes, and its goal is no longer found */
    CHECK(arc_flow_field(f, arc_v3_make(60.5f, 0, 60.5f), 2) == 399 && arc_flow_get_stats(f).evictions == 1 && arc_flow_field(f, v12_goal(399), 0) == 398);
    arc_flow_destroy(f);
    /* a budget of 2: at most 2 a tick, first asked first built, and what they come out as is what building at once gives; on 1, 3 and 8 cores */
    static uint8_t sv[3][40000], old[40000]; size_t n = 0;
    for (int c = 0; c < 3; c++) {
        arc__jobs_cores(cores[c]); v12_f = arc_flow_create(64, 64, arc_v3_make(0, 0, 0), 1, 20); arc_flow_block_box(v12_f, 20, 5, 24, 50, true);
        arc_flow_set_budget(v12_f, c == 2 ? 5 : 2); int per = c == 2 ? 5 : 2; uint32_t was = 0; bool order = true;
        for (int i = 0; i < 12; i++) v12_fld[i] = arc_flow_field(v12_f, v12_goal(i * 97), (float)(i % 3));
        CHECK(!arc_flow_is_ready(v12_f, v12_fld[0]) && arc_flow_dir(v12_f, v12_fld[0], arc_v3_make(40, 0, 40)).x == 0 && arc_flow_distance(v12_f, v12_fld[0], arc_v3_make(40, 0, 40)) < 0 && arc_flow_get_stats(v12_f).waiting == 12 && arc_flow_get_stats(v12_f).builds == 0);
        for (int t = 1; t <= 7; t++) {
            if (t == 3) { n = arc_flow_save(v12_f, sv[c], sizeof sv[c]); CHECK(n > 0 && n <= sizeof sv[c]); for (int i = 0; i < 9; i++) arc__flow_tick(); CHECK(arc_flow_load(v12_f, sv[c], n)); was = arc_flow_get_stats(v12_f).builds; }   /* (wound back: those waiting wait again) */
            arc__flow_tick(); uint32_t now = arc_flow_get_stats(v12_f).builds; if (now - was > (uint32_t)per) order = false;
            was = now; for (int i = 0; i < 12; i++) if (arc_flow_is_ready(v12_f, v12_fld[i]) != (i < t * per)) order = false;
        }
        CHECK(order && was == 12 && arc_flow_get_stats(v12_f).waiting == 0); arc_jobs_run(v12_sample, 900, 50, v12_d[c]);
        if (c == 2) {   /* a cost change: those asked for wait their turn again, those nobody asks for cost nothing */
            arc_flow_set_cost(v12_f, 50, 50, 0); CHECK(!arc_flow_is_ready(v12_f, v12_fld[4]) && arc_flow_get_stats(v12_f).waiting == 0); arc_flow_dir(v12_f, v12_fld[4], arc_v3_make(1, 0, 1)); arc__flow_tick();
            CHECK(arc_flow_is_ready(v12_f, v12_fld[4]) && !arc_flow_is_ready(v12_f, v12_fld[5]) && arc_flow_get_stats(v12_f).builds == 13);
        }
        arc_flow_destroy(v12_f);
    }
    CHECK(!memcmp(v12_d[0], v12_d[1], sizeof v12_d[0]) && !memcmp(v12_d[0], v12_d[2], sizeof v12_d[0]) && !memcmp(sv[0], sv[1], n));
    v12_f = arc_flow_create(64, 64, arc_v3_make(0, 0, 0), 1, 20); arc_flow_block_box(v12_f, 20, 5, 24, 50, true); for (int i = 0; i < 12; i++) v12_fld[i] = arc_flow_field(v12_f, v12_goal(i * 97), (float)(i % 3));
    v12_sample(0, 900, v12_d[1]); CHECK(!memcmp(v12_d[0], v12_d[1], sizeof v12_d[0]));
    /* after a load the fields are worked out again by the first job to ask; a save of an older ARC loads as well */
    for (int o = 0; o < 2; o++) {
        arc__jobs_cores(8); n = arc_flow_save(v12_f, sv[0], sizeof sv[0]); arc_flow_set_cost(v12_f, 30, 30, 9);
        if (o) { v12_old_save(sv[0], old, 64, 64, 20); CHECK(arc_flow_load(v12_f, old, n - 80)); } else CHECK(arc_flow_load(v12_f, sv[0], n));
        memset(v12_d[2], 0, sizeof v12_d[2]); arc_jobs_run(v12_sample, 900, 9, v12_d[2]); CHECK(!memcmp(v12_d[1], v12_d[2], sizeof v12_d[1]) && arc_flow_get_stats(v12_f).builds == 12 && arc_flow_get_stats(v12_f).fields == 12);
        CHECK(arc_flow_field(v12_f, v12_goal(5 * 97), 2) == v12_fld[5]);
    }
    arc_flow_destroy(v12_f);
    /* a crowd whose map waits walks straight toward the goal, is not stuck, and arrives */
    arc_arena_init(&a, mem, sizeof mem); arc_spatial_init(&v12_s, &a, 16, 2, 0, 0, 40, 40); v12_f = arc_flow_create(40, 40, arc_v3_make(0, 0, 0), 1, 8); arc_flow_set_budget(v12_f, 1);
    arc_crowd_unit u[10]; memset(u, 0, sizeof u); for (int i = 0; i < 10; i++) { u[i].pos = arc_v3_make(3 + (float)(i % 5) * 1.1f, 0, 4 + (float)(i / 5) * 1.1f); u[i].radius = 0.4f; u[i].speed = 5; u[i].mask = 1; }
    for (int i = 0; i < 5; i++) arc_flow_field(v12_f, arc_v3_make((float)i + 0.5f, 0, 30.5f), 0);
    arc_crowd_order(u, NULL, 10, arc_flow_field(v12_f, arc_v3_make(35.5f, 0, 4.5f), 2)); float x0 = u[0].pos.x; int there = 0;
    for (int t = 0; t < 900; t++) { arc_crowd_update(u, 10, v12_f, &v12_s, NULL, 1.0f / 60); arc_arena_reset(arc_frame()); if (t == 3) CHECK(u[0].pos.x > x0 + 0.02f && !u[0].stuck && !arc_flow_is_ready(v12_f, u[0].field)); arc__flow_tick(); }
    for (int i = 0; i < 10; i++) there += u[i].arrived; CHECK(there == 10); arc_flow_destroy(v12_f);
    arc__jobs_cores(0);
}

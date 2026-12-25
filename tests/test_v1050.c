/* ARC 0.10.50 self-test: real-time matches for up to 16 players (proto 2 datagrams), and matches of 3 and more going on after
   a drop. In-process machines from test_v081_rollback.c. Included by test_core.c (after it and test_v1049.c). */
static void v1050_keep_going(int n, int gone, const char *sim) {   /* player `gone` vanishes at tick 200: the others play on together to 700 */
    const char *sims[16]; for (int i = 0; i < n; i++) sims[i] = sim;
    v081r_max = n < 4 ? 4 : n; bool ok = v081r_match(n, sims, 200, 3000); CHECK(ok);
    for (int i = 0; i < n; i++) { v081r_on(i); arc__rb_test_stop_at(700); }
    v081r_paused[gone] = true;
    int a = -1; bool done = false;
    for (int k = 0; k < 1500 && !done; k++) { v081r_frames(1); done = true; for (int i = 0; i < n; i++) if (i != gone) { v081r_on(i); if (arc__rb_test_final() < 700) done = false; } }
    CHECK(done);
    v081r_frames(5);
    for (int i = 0; i < n; i++) if (i != gone) {
        arc_net_rb_stats s = v081r_stats(i); if (a < 0) a = i;
        CHECK(s.tick == 700 && s.desync_tick < 0 && v081r_g[i].dropped_ev == 1 && v081r_g[i].s.zeros > 300 && v081r_same(a, i));
    }
    for (int i = 0; i < n; i++) v081r_kill(i);
}
static void v1050_init(void) {
    CHECK(ARC_HAS_ROLLBACK16 == 1050 && ARC_NET_ROLLBACK_PLAYERS == 16);
    arc__net_test_time(v081r_t);
    static const char *const bad[4] = { "lag=40,jitter=20,loss=0.05,dup=0.05,seed=3", "lag=60,jitter=30,loss=0.05,seed=8", "lag=20,jitter=10,loss=0.1,seed=21", "lag=70,jitter=10,seed=5" };
    static const int size[3] = { 5, 10, 16 };
    for (int t = 0; t < 3; t++) {
        const char *sims[16]; for (int i = 0; i < size[t]; i++) sims[i] = bad[i & 3];
        v081r_max = size[t]; CHECK(v081r_match(size[t], sims, 400, 4000));
        arc_net_rb_stats h = v081r_stats(0); CHECK(h.players == size[t] && h.last_hash_tick == 400 && h.desync_tick < 0);
        const v081r_state *z = &v081r_g[0].s; int last = size[t] - 1; CHECK(z->hits > 10 && (z->x[last] || z->y[last] || z->score[last]));   /* (the last player's inputs count) */
        bool same = true, clean = true, window = true;
        for (int i = 0; i < size[t]; i++) { arc_net_rb_stats s = v081r_stats(i); same = same && v081r_same(0, i) && s.last_hash == h.last_hash; clean = clean && s.desync_tick < 0 && !v081r_g[i].dropped_ev; window = window && s.max_depth <= s.max_rollback; }
        CHECK(same); CHECK(clean); CHECK(window);
        for (int i = 0; i < size[t]; i++) v081r_kill(i);
    }
    v1050_keep_going(3, 1, NULL);        /* proto 1: the match used to freeze 126 ticks after the drop */
    v1050_keep_going(4, 3, bad[0]);
    v1050_keep_going(12, 5, bad[1]);
    v081r_max = 4;
    arc__net_test_use(NULL);
}

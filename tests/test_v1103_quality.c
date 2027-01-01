/* ARC 0.11.3 self-test: the rule that picks the drawing quality, on made-up phones: `gpu` ms at full quality, less with fewer pixels, and `cpu` ms whatever the
   level; the screen shows every 60th of a second, so frames take whole steps of it now and then. Included by test_core.c, after test_v1100_phone.c */
#include "../src/arc_quality_rule.h"
static const float v1103_part[ARC_QUALITY_LEVELS] = { 1, 0.75f, 0.52f, 0.4f, 0.3f };
typedef struct { qa_state q; double now; int changes, low; double at_low; } v1103_phone;
static void v1103_run(v1103_phone *p, float gpu, float cpu, double seconds) {
    double end = p->now + seconds; int i = 0;
    while (p->now < end) {
        float work = arc_maxf(gpu * v1103_part[p->q.level], cpu), ms = arc_maxf(work, 1000.0f / 60) * (1 + 0.03f * (float)(i % 5 - 2)); i++;   /* (three pictures waiting: the average is the work's) */
        p->now += (double)ms / 1000; if (p->q.level == p->q.lowest) p->at_low += (double)ms / 1000;
        if (qa_step(&p->q, ms, p->now)) p->changes++;
        p->low = arc_maxi(p->low, p->q.level);
    }
}
static v1103_phone v1103_new(int lowest, float fps) { v1103_phone p; memset(&p, 0, sizeof p); p.now = 100; qa_reset(&p.q, 0, lowest, fps); return p; }
static void v1103_init(void) {
    v1103_phone p = v1103_new(4, 0); v1103_run(&p, 12, 6, 120); CHECK(p.changes == 0 && p.q.level == 0);                     /* fast enough: left alone */
    p = v1103_new(4, 0); v1103_run(&p, 24, 6, 8); CHECK(p.q.level == 1 || p.q.level == 2); int c = p.changes;                      /* a little slow: found within seconds */
    v1103_run(&p, 24, 6, 600); CHECK((p.q.level == 1 || p.q.level == 2) && p.changes - c <= 16);                                   /* and kept, with few looks upwards */
    v1103_run(&p, 10, 6, 700); CHECK(p.q.level == 0);                                                                             /* cooler, or a lighter level: back to everything */
    p = v1103_new(4, 0); v1103_run(&p, 60, 6, 6); CHECK(p.q.level == 4);                                                          /* very slow: straight down */
    p = v1103_new(2, 0); v1103_run(&p, 60, 6, 60); CHECK(p.low == 2);                                                             /* no further than the game lets it */
    p = v1103_new(4, 0); v1103_run(&p, 8, 30, 300); CHECK(p.low == 4 && p.q.level == 0 && p.at_low < 40);                         /* the game's own work is slow: tried, no help, back, seldom again */
    p = v1103_new(4, 0); v1103_run(&p, 50, 22, 600); CHECK(p.q.level >= 2);                                                       /* both: fewer pixels do help */
    p = v1103_new(4, 30); v1103_run(&p, 30, 6, 60); CHECK(p.changes == 0);                                                        /* 30 a second is enough for this game */
    p = v1103_new(4, 0); for (int i = 0; i < 40; i++) { v1103_run(&p, 12, 6, 2); p.now += 0.6; qa_step(&p.q, 600, p.now); } CHECK(p.changes == 0);   /* a hitch now and then is not slowness */
    p = v1103_new(4, 0); v1103_run(&p, 900, 6, 40); CHECK(p.low == 4);                                                            /* a crawl is */
    arc_set_quality(3); CHECK(arc_quality() == 3 && !arc_quality_is_auto()); arc_set_quality(99); CHECK(arc_quality() == ARC_QUALITY_LEVELS - 1);
    arc_set_quality_auto(0, 0); CHECK(arc_quality_is_auto()); arc_set_quality(0); CHECK(arc_quality() == 0 && !arc_quality_is_auto());
}

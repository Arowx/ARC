/* ARC 0.11.3: which drawing quality fits, from the time between frames (arc_quality.c) */
typedef struct {
    int level, lowest;                       /* now; the furthest it may go */
    float goal;                              /* ms a frame may take */
    int n; float ms[240]; double first;      /* this look: about a second of frames */
    double settle, hold, next_up;            /* ignore frames until; change nothing until; try a level up at */
    double up_wait, back; bool down, trial; int from; float before;   /* on the way down from `from`, where a frame took `before`; just gone up, to see */
    float took;                              /* the last look: ms a frame */
    int crawl;                               /* frames of 250 ms and more in a row */
} qa_state;

static void qa_reset(qa_state *q, int level, int lowest, float fps) {
    memset(q, 0, sizeof *q); q->lowest = arc_clampi(lowest, 0, ARC_QUALITY_LEVELS - 1); q->level = arc_clampi(level, 0, q->lowest);
    q->goal = 1000.0f / (fps > 0 ? arc_clampf(fps, 10, 240) : 60); q->up_wait = 15; q->back = 60; q->settle = -1;
}
static int qa_cmp(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
static void qa_go(qa_state *q, int level, double now) { q->level = level; q->settle = now + 0.4; q->n = 0; }
/* one drawn frame took ms, and it is now `now` (seconds). true: the level has changed */
static bool qa_step(qa_state *q, float ms, double now) {
    if (q->settle < 0) q->settle = now + 1;                                   /* a game's first second is loading and compiling */
    q->crawl = ms >= 250 ? q->crawl + 1 : 0;
    if (ms >= 250 && q->crawl < 4) { q->settle = fmax(q->settle, now + 0.5); q->n = 0; return false; }   /* a hitch, or back from another app; several in a row are a crawl */
    if (now < q->settle) { q->n = 0; return false; }
    if (!q->n) q->first = now;
    q->ms[q->n++] = ms;
    if (q->n < (int)(sizeof q->ms / sizeof q->ms[0]) && (now - q->first < 0.9 || q->n < 6)) return false;
    qsort(q->ms, (size_t)q->n, sizeof q->ms[0], qa_cmp);
    int m = q->n - q->n / 10; float avg = 0; for (int i = 0; i < m; i++) avg += q->ms[i];   /* without the slowest tenth: a hitch is not a slow phone */
    avg /= (float)m; q->n = 0; q->took = avg;
    float most = q->goal * 1.12f;
    if (q->trial) {                                                           /* a level up: kept unless it made things worse */
        q->trial = false; q->next_up = now + q->up_wait;
        if (avg <= arc_maxf(most, q->before * 1.04f)) return false;
        q->up_wait = fmin(q->up_wait * 2, 600); q->next_up = now + q->up_wait; qa_go(q, q->level + 1, now); return true;
    }
    if (now < q->hold) return false;
    if (avg > most) {
        if (!q->down) { q->down = true; q->from = q->level; q->before = avg; }
        if (q->level < q->lowest) { q->next_up = now + q->up_wait; qa_go(q, arc_mini(q->level + (avg > q->goal * 1.6f ? 2 : 1), q->lowest), now); return true; }
        bool same = q->level > q->from && avg > q->before * 0.93f; q->down = false;
        if (same) { q->hold = now + q->back; q->back = fmin(q->back * 2, 900); qa_go(q, q->from, now); return true; }   /* fewer pixels did not help: something else is slow (the game's own work, a phone that saves its battery) */
    } else q->down = false;
    if (q->level > 0 && now >= q->next_up) { q->before = avg; q->trial = true; qa_go(q, q->level - 1, now); return true; }
    return false;
}

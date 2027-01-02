/* ARC 0.12.0 the job system: a game's own loops on every core (Breach: Front Line, gain 3).

   One pool of threads, started by the first arc_jobs_run and asleep between runs. A run hands out numbered pieces through one atomic counter; the calling thread works too and
   returns when nobody is inside any more. The pieces are the same on every machine, whatever the number of cores (with one core, and on the web, they run in order on the caller's
   thread): what a piece works out may depend on `from` and `to`, never on which thread had it or when. */

#define JOBS_MAX 32
static struct {
    const arc__threads *th; void *lock, *wake, *done, *thread[JOBS_MAX];
    int n, want;                 /* threads beside the caller's; --cores (0 = all) */
    bool tried, busy, quit;
    unsigned run;                /* which run this is: a sleeper enters each at most once */
    void (*fn)(int, int, void *); void *user; int count, piece, pieces;
    volatile long next, inside;
} J;
volatile long arc__jobs_live;     /* > 0 while a run is going on: what the guards look at first */
static ARC__TLS bool g_in_job;
static int g_job_errors;
int  arc__job_errors(void) { return g_job_errors; }
bool arc__in_job(void) { return g_in_job; }
void arc__jobs_lock(void)   { if (J.lock) J.th->lock(J.lock); }
void arc__jobs_unlock(void) { if (J.lock) J.th->unlock(J.lock); }

/* something a job must not do: said once for each thing. True inside a job */
bool arc__job_bad(const char *what) {
    static const char *said[16]; static int n;
    if (!g_in_job) return false;   /* (another thread, the loader's say) */
    arc__jobs_lock();
    g_job_errors++;
    bool seen = false; for (int i = 0; i < n; i++) if (!strcmp(said[i], what)) seen = true;
    if (!seen && n < 16) { said[n++] = what; printf("ARC error inside arc_jobs_run: %s. Several threads run there at once: only work on the game's own data, and let each piece write its own part. Do this before or after the run.\n", what); fflush(stdout); }
    arc__jobs_unlock();
    return true;
}

static void jobs_work(void (*fn)(int, int, void *), void *user, int count, int piece, int pieces) {
    for (;;) {
        long i = arc__atomic_add(&J.next, 1); if (i >= pieces) return;
        int from = (int)i * piece, to = count - from > piece ? from + piece : count;
        fn(from, to, user);
    }
}
static void jobs_thread(void *arg) {
    (void)arg; g_in_job = true;
    unsigned seen = 0;
    J.th->lock(J.lock);
    for (;;) {
        while (!J.quit && (!J.fn || J.run == seen)) J.th->wait(J.wake, J.lock);
        if (J.quit) break;
        seen = J.run; J.inside++;
        void (*fn)(int, int, void *) = J.fn; void *user = J.user; int count = J.count, piece = J.piece, pieces = J.pieces;
        J.th->unlock(J.lock);
        jobs_work(fn, user, count, piece, pieces);
        J.th->lock(J.lock);
        if (--J.inside == 0) J.th->wake_all(J.done);
    }
    J.th->unlock(J.lock);
}
static void jobs_start(void) {
    if (J.tried) return;
    const arc__threads *th = arc__job_threads(); if (!th) return;   /* (the web) */
    int cores = arc_jobs_count();
    J.tried = true; if (cores < 2) return;
    J.th = th; J.lock = th->lock_create(); J.wake = th->cond_create(); J.done = th->cond_create();
    if (!J.lock || !J.wake || !J.done) { if (J.lock) th->lock_destroy(J.lock); J.lock = NULL; return; }
    while (J.n < cores - 1 && (J.thread[J.n] = th->start(jobs_thread, NULL)) != NULL) J.n++;
}
void arc__jobs_shutdown(void) {
    if (J.lock) {
        J.th->lock(J.lock); J.quit = true; J.th->wake_all(J.wake); J.th->unlock(J.lock);
        for (int i = 0; i < J.n; i++) J.th->join(J.thread[i]);
        J.th->cond_destroy(J.wake); J.th->cond_destroy(J.done); J.th->lock_destroy(J.lock);
    }
    int want = J.want; memset(&J, 0, sizeof J); J.want = want;
}
void arc__jobs_cores(int n) { arc__jobs_shutdown(); J.want = arc_clampi(n, 0, JOBS_MAX); }   /* --cores N; the self-test */

int arc_jobs_count(void) {
    const arc__threads *th = arc__job_threads();
    if (!th) return 1;
    return arc_clampi(J.want ? J.want : th->cpus(), 1, JOBS_MAX);
}
void arc_jobs_run(void (*fn)(int from, int to, void *user), int count, int piece, void *user) {
    if (!fn || count <= 0) return;
    if (piece <= 0) piece = (count + 63) / 64;   /* (not from the number of cores: the pieces are the same everywhere) */
    int pieces = count / piece + (count % piece != 0);
    bool inner = g_in_job, pool = false;
    if (!inner && pieces > 1) {
        jobs_start();
        if (J.n) { J.th->lock(J.lock); pool = !J.busy; if (pool) J.busy = true; J.th->unlock(J.lock); }   /* (taken by another thread of the game's: this one works alone) */
    }
    if (!pool) {
        if (!inner) { g_in_job = true; arc__atomic_add(&arc__jobs_live, 1); }
        for (int from = 0; from < count; ) { int to = count - from > piece ? from + piece : count; fn(from, to, user); from = to; }
        if (!inner) { g_in_job = false; arc__atomic_add(&arc__jobs_live, -1); }
        return;
    }
    arc__atomic_add(&arc__jobs_live, 1);
    J.th->lock(J.lock);
    J.fn = fn; J.user = user; J.count = count; J.piece = piece; J.pieces = pieces; J.next = 0; J.run++;
    J.th->wake_all(J.wake); J.th->unlock(J.lock);
    g_in_job = true; jobs_work(fn, user, count, piece, pieces); g_in_job = false;
    J.th->lock(J.lock);
    J.fn = NULL;   /* (who wakes up only now stays out) */
    while (J.inside) J.th->wait(J.done, J.lock);
    J.busy = false;
    J.th->unlock(J.lock);
    arc__atomic_add(&arc__jobs_live, -1);
}

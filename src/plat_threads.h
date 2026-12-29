/* threads for the background loader, with pthreads: Linux (plat_x11.c) and Android (plat_android.c) */
typedef struct { void (*fn)(void *); void *arg; pthread_t t; } x_thread;
static void *x_thread_main(void *p) { x_thread *t = (x_thread *)p; t->fn(t->arg); return NULL; }
static void *x_thread_start(void (*fn)(void *), void *arg) {
    x_thread *t = (x_thread *)calloc(1, sizeof *t); if (!t) return NULL;
    t->fn = fn; t->arg = arg;
    if (pthread_create(&t->t, NULL, x_thread_main, t)) { free(t); return NULL; }
    return t;
}
static void x_thread_join(void *p) { x_thread *t = (x_thread *)p; pthread_join(t->t, NULL); free(t); }
static void *x_lock_create(void) { pthread_mutex_t *m = (pthread_mutex_t *)calloc(1, sizeof *m); if (m && pthread_mutex_init(m, NULL)) { free(m); m = NULL; } return m; }
static void x_lock(void *m) { pthread_mutex_lock((pthread_mutex_t *)m); }
static void x_unlock(void *m) { pthread_mutex_unlock((pthread_mutex_t *)m); }
static void x_lock_destroy(void *m) { pthread_mutex_destroy((pthread_mutex_t *)m); free(m); }
static void *x_cond_create(void) { pthread_cond_t *c = (pthread_cond_t *)calloc(1, sizeof *c); if (c && pthread_cond_init(c, NULL)) { free(c); c = NULL; } return c; }
static void x_wait(void *c, void *m) { pthread_cond_wait((pthread_cond_t *)c, (pthread_mutex_t *)m); }
static void x_wake_all(void *c) { pthread_cond_broadcast((pthread_cond_t *)c); }
static void x_cond_destroy(void *c) { pthread_cond_destroy((pthread_cond_t *)c); free(c); }
static int x_cpus(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (int)n : 1; }
static const arc__threads x_threads = { x_thread_start, x_thread_join, x_lock_create, x_lock, x_unlock, x_lock_destroy,
    x_cond_create, x_wait, x_wake_all, x_cond_destroy, x_cpus };

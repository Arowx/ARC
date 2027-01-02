/* threads on Windows (CreateThread, SRW locks, condition variables): the loader (plat_win32.c), and jobs in the headless build (arc.c) */
typedef struct { void (*fn)(void *); void *arg; HANDLE h; } w_thread;
static DWORD WINAPI w_thread_main(LPVOID p) { w_thread *t = (w_thread *)p; t->fn(t->arg); return 0; }
static void *w_thread_start(void (*fn)(void *), void *arg) {
    w_thread *t = (w_thread *)calloc(1, sizeof *t); if (!t) return NULL;
    t->fn = fn; t->arg = arg; t->h = CreateThread(NULL, 0, w_thread_main, t, 0, NULL);
    if (!t->h) { free(t); return NULL; }
    return t;
}
static void w_thread_join(void *p) { w_thread *t = (w_thread *)p; WaitForSingleObject(t->h, INFINITE); CloseHandle(t->h); free(t); }
static void *w_lock_create(void) { SRWLOCK *l = (SRWLOCK *)calloc(1, sizeof *l); if (l) InitializeSRWLock(l); return l; }
static void w_lock(void *l) { AcquireSRWLockExclusive((SRWLOCK *)l); }
static void w_unlock(void *l) { ReleaseSRWLockExclusive((SRWLOCK *)l); }
static void w_lock_destroy(void *l) { free(l); }
static void *w_cond_create(void) { CONDITION_VARIABLE *c = (CONDITION_VARIABLE *)calloc(1, sizeof *c); if (c) InitializeConditionVariable(c); return c; }
static void w_wait(void *c, void *l) { SleepConditionVariableSRW((CONDITION_VARIABLE *)c, (SRWLOCK *)l, INFINITE, 0); }
static void w_wake_all(void *c) { WakeAllConditionVariable((CONDITION_VARIABLE *)c); }
static void w_cond_destroy(void *c) { free(c); }
static int w_cpus(void) { SYSTEM_INFO si; GetSystemInfo(&si); return si.dwNumberOfProcessors > 0 ? (int)si.dwNumberOfProcessors : 1; }
static const arc__threads w_threads = { w_thread_start, w_thread_join, w_lock_create, w_lock, w_unlock, w_lock_destroy,
    w_cond_create, w_wait, w_wake_all, w_cond_destroy, w_cpus };

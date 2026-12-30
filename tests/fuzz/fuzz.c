/* ARC 0.10.99: every decoder and every network message of the engine, fed with damaged input. Built and run by tools/fuzz.py (`./build.sh fuzz`): clang's
   libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer. The engine runs headless; the fuzzer is started from init(), so everything a game has is
   there. FUZZ_TARGET names one of T[] below. An input that fails is an ordinary file: FUZZ_TARGET=jpeg build/fuzz/fuzz FILE runs it again. */
#define main arc__engine_main
#include "../../src/arc.c"
#undef main
int LLVMFuzzerRunDriver(int *argc, char ***argv, int (*cb)(const uint8_t *data, size_t size));

/* ---- files ---- */
static void t_image(const uint8_t *d, size_t n) { int w, h; uint8_t *p = arc_image_decode(d, n, &w, &h); if (p) { volatile uint8_t last = p[(size_t)w * (size_t)h * 4 - 1]; (void)last; } free(p); }
static void t_jpeg_small(const uint8_t *d, size_t n) { if (!n) return; int w, h; free(arc__jpeg_read_max(d + 1, n - 1, &w, &h, 1 + d[0])); }
static void t_texture(const uint8_t *d, size_t n) {
    arc__ctex c; if (!arc__ctex_open(d, n, &c)) return;
    for (int l = 0; l < c.levels; l++) if ((size_t)c.lw[l] * (size_t)c.lh[l] < 1u << 20) free(arc__ctex_decode(&c, l));
    arc__ctex_free(&c);
}
static void t_mesh(const uint8_t *d, size_t n) { arc_mesh m = arc_mesh_from_memory(d, n); if (m.id) arc_mesh_destroy(m); }
static void t_anim(const uint8_t *d, size_t n) {
    arc_anim a = arc_anim_from_memory(d, n); if (!a.id) return;
    static arc_pose p; for (int c = 0; c < arc_anim_clip_count(a) && c < 4; c++) { arc_anim_layer l = { .clip = c, .time = 0.3f, .loop = true, .weight = 1 }; arc_anim_pose(a, &l, 1, &p); l.time = 1e9f; arc_anim_pose(a, &l, 1, &p); }
    arc_anim_destroy(a);
}
static void t_font(const uint8_t *d, size_t n) { arc_font f = arc_font_from_memory(d, n); if (!f.id) return; for (uint32_t cp = 0; cp < 300; cp++) { arc_glyph g; (void)arc_font_glyph(f, cp, &g); } arc_font_destroy(f); }
static void t_sound(const uint8_t *d, size_t n) { int16_t *p; int f, c, r; if (!arc__sound_decode(d, n, &p, &f, &c, &r)) { volatile int16_t last = p[(size_t)f * (size_t)c - 1]; (void)last; free(p); } }
static void t_speech(const uint8_t *d, size_t n) {
    static arc_speech s; if (!s.id) s = arc_speech_create(24);
    int16_t pcm[960]; for (size_t at = 0; at + 1 < n; ) { size_t k = d[at++]; if (k > n - at) k = n - at; arc_speech_decode(s, k ? d + at : NULL, (int)k, pcm); at += k; }
}
static void t_pack(const uint8_t *d, size_t n) {
    int before = g_pack_count; if (!arc_pack_mount_memory(d, n, "fuzz")) return;
    const pack_rec *p = &g_packs[g_pack_count - 1]; const uint8_t *e = p->dir; char nm[300];
    for (uint32_t i = 0; i < p->count && i < 16; i++, e += 14 + e[13]) {
        uint32_t sz; memcpy(&sz, e + 8, 4); if (sz > 1u << 22) continue;
        memcpy(nm, e + 14, e[13]); nm[e[13]] = 0; size_t got, mark = arc_arena_mark(arc_frame()); (void)arc_file_read(nm, arc_frame(), &got); arc_arena_pop(arc_frame(), mark);
    }
    free(g_packs[g_pack_count - 1].data); memset(&g_packs[g_pack_count - 1], 0, sizeof g_packs[0]); g_pack_count = before;
}
static void t_zlib(const uint8_t *d, size_t n) { size_t got; free(arc__inflate(d, n, 0, &got)); }
static void t_zstd(const uint8_t *d, size_t n) { size_t got; free(arc__unzstd(d, n, 1u << 20, &got)); }
static void t_replay(const uint8_t *d, size_t n) { size_t got; free(arc__replay_widen(d, n, &got)); }
/* ---- texts ---- */
static char *text_of(const uint8_t *d, size_t n) { char *t = (char *)malloc(n + 1); memcpy(t, d, n); t[n] = 0; return t; }
static void t_shader(const uint8_t *d, size_t n) { char *t = text_of(d, n); arc_shader s = arc_shader_create("fuzz", t); if (s.id) arc_shader_destroy(s); free(t); }
static void t_level(const uint8_t *d, size_t n) { char *t = text_of(d, n); arc_level *l = arc_level_parse(t, n, "fuzz"); if (l) arc_level_free(l); free(t); }
static void t_scene(const uint8_t *d, size_t n) { char *t = text_of(d, n); arc_scene *s = arc_scene_parse(t, n, "fuzz"); if (s) arc_scene_free(s); free(t); }

/* ---- messages ----
   The input is a row of steps: u8 kind, u16 length (little endian), that many bytes. Kinds below 100 are message types; 200 = time passes. */
static double f_time = 1000;
static size_t f_save(void *b, size_t cap) { if (cap >= 8) memset(b, 7, 8); return 8; }
static bool f_load(const void *b, size_t n) { (void)b; return n == 8; }
static void f_tick(void) { for (int p = 0; p < 16; p++) { int k; const uint8_t *b = (const uint8_t *)arc_net_input(p, &k); if (b && k > 0) { volatile uint8_t last = b[k - 1]; (void)last; } } }
static size_t f_input(void *b, size_t cap) { if (cap >= 4) memset(b, 1, 4); return 4; }
static void f_start(uint64_t s) { (void)s; }
static const rb_hooks F_HOOKS = { f_save, f_load, f_tick, f_save, f_input, f_start };
static net_machine *f_m[2];
static void f_frames(int k) {
    while (k-- > 0) { f_time += 1.0 / 60; arc__net_test_time(f_time); for (int i = 0; i < 2; i++) { arc__net_test_use(f_m[i]); if (NET->rb_hooks) arc__rb_test_step(); else { arc__net_frame(); arc__net_tick_begin(); } arc_net_ev ev; while (arc_net_event(&ev)) { } } }
}
static void f_end(void) { for (int i = 0; i < 2; i++) { arc__net_test_free(f_m[i]); f_m[i] = NULL; } arc__net_test_use(NULL); }
static bool f_begin(bool rollback, bool start) {
    arc__net_test_time(f_time);
    for (int i = 0; i < 2; i++) {
        f_m[i] = (net_machine *)arc__net_test_machine(); arc__net_test_use(f_m[i]);
        arc_net_desc d; memset(&d, 0, sizeof d); d.game = "fuzz"; d.version = "1"; d.max_players = 6; d.port = 7001; if (rollback) d.mode = ARC_NET_ROLLBACK;
        arc_net_setup(&d); arc_net_set_name(i ? "Bob" : "Ann"); if (rollback) arc__rb_test_hooks(&F_HOOKS);
    }
    arc__net_test_use(f_m[0]); if (!arc_net_host(NULL)) return false;
    arc__net_test_use(f_m[1]); if (!arc_net_join("mem:7001")) return false;
    f_frames(6); if (start) { arc__net_test_use(f_m[0]); arc_net_start(); f_frames(6); }
    return f_m[1]->conns[0].state == C_LIVE;
}
static void f_steps(const uint8_t *d, size_t n, int who) {   /* who: 1 the client hears it from its host, 0 the host from its client */
    for (int k = 0; n >= 3 && k < 64; k++) {
        int kind = d[0]; size_t len = (size_t)d[1] | (size_t)d[2] << 8; d += 3; n -= 3; if (len > n) len = n;
        net_machine *m = f_m[who]; net_conn *c = who ? &m->conns[0] : &m->conns[1];
        if (kind >= 200) f_frames(1 + kind % 20);
        else if (c->state == C_LIVE) { uint8_t h[5]; uint32_t l = (uint32_t)len + 1; memcpy(h, &l, 4); h[4] = (uint8_t)kind; nb_put(&c->in, h, 5); nb_put(&c->in, d, len); f_frames(1); }
        d += len; n -= len;
    }
    f_frames(3);
}
static void t_client(const uint8_t *d, size_t n) {
    if (n < 1) return;
    if (f_begin(false, d[0] & 1)) {
        if (d[0] & 2) { f_m[1]->online = true; f_m[1]->caps = 0xFF; f_m[1]->local = d[0] & 4 ? 0 : 1; if (f_m[1]->local == 0) f_m[1]->status = ARC_NET_HOSTING; snprintf(f_m[1]->room, sizeof f_m[1]->room, "K7QF"); }   /* in a relay's room */
        f_steps(d + 1, n - 1, 1);
    }
    f_end();
}
static void t_host(const uint8_t *d, size_t n) { if (n < 1) return; if (f_begin(false, d[0] & 1)) f_steps(d + 1, n - 1, 0); f_end(); }
static void t_rollback(const uint8_t *d, size_t n) {   /* a match's datagrams, straight into it */
    if (n < 1) return;
    if (f_begin(true, true)) {
        int who = d[0] & 1; d++; n--;
        for (int k = 0; n >= 3 && k < 64; k++) {
            int kind = d[0]; size_t len = (size_t)d[1] | (size_t)d[2] << 8; d += 3; n -= 3; if (len > n) len = n;
            arc__net_test_use(f_m[who]); net_rb *rb = NET->rb;
            if (kind >= 200) f_frames(1 + kind % 20);
            else if (rb && rb->armed) {
                uint8_t b[1500]; size_t l = len > sizeof b ? sizeof b : len; memcpy(b, d, l); int from = who ? 0 : 1;
                if (l >= 9 && !(kind & 1)) { memcpy(b, "ARB", 3); b[3] = rb->wide ? RB_PROTO_WIDE : RB_PROTO; uint32_t id = (uint32_t)NET->session; memcpy(b + 4, &id, 4); b[8] = (uint8_t)from; }   /* (mostly a real head) */
                rb_receive(rb, b, (int)l, rb->peer[from].ip, rb->peer[from].port); f_frames(1);
            }
            d += len; n -= len;
        }
        f_frames(3);
    }
    f_end();
}
/* voice: packets inside the seal, as a player of the room could send them, and keys */
static void t_voice(const uint8_t *d, size_t n) {
    if (!f_begin(false, false)) { f_end(); return; }
    net_machine *m = f_m[1]; m->online = true; m->caps = 0xFF; arc__net_test_use(m); vc_session(); vc_peer *p = &VC.p[0]; memset(p->rx, 9, sizeof p->rx); p->has_rx = true; uint32_t nonce = 0;
    for (int k = 0; n >= 3 && k < 64; k++) {
        int kind = d[0]; size_t len = (size_t)d[1] | (size_t)d[2] << 8; d += 3; n -= 3; if (len > n) len = n;
        arc__net_test_use(m);
        if (kind >= 200) { f_time += 0.02 * (kind - 199); arc__net_test_time(f_time); vc_frame(); }
        else if (kind & 1) vc_key_in(0, d, len);
        else if (len <= NCORE_VOICE_MAX - 20) {
            uint8_t b[NCORE_VOICE_MAX], nn[12] = { 0 }, ad = 0; nonce++; memcpy(b, &nonce, 4); memcpy(nn, b, 4); memcpy(b + 4, d, len); sl_seal(p->rx, nn, &ad, 1, b + 4, len); vc_receive(0, b, (int)len + 20);
        }
        d += len; n -= len;
    }
    f_end(); vc_session();
}

static const struct { const char *name; void (*f)(const uint8_t *d, size_t n); } T[] = {
    { "image", t_image }, { "jpeg", t_jpeg_small }, { "texture", t_texture }, { "mesh", t_mesh }, { "anim", t_anim }, { "font", t_font }, { "sound", t_sound }, { "speech", t_speech },
    { "pack", t_pack }, { "zlib", t_zlib }, { "zstd", t_zstd }, { "replay", t_replay }, { "shader", t_shader }, { "level", t_level }, { "scene", t_scene },
    { "client", t_client }, { "host", t_host }, { "rollback", t_rollback }, { "voice", t_voice } };
static void (*g_f)(const uint8_t *d, size_t n);
static int one(const uint8_t *d, size_t n) {
    uint8_t *c = (uint8_t *)malloc(n ? n : 1); memcpy(c, d, n);   /* (a copy with nothing behind it) */
    size_t mark = arc_arena_mark(arc_frame()); g_f(c, n); arc_arena_pop(arc_frame(), mark); free(c); return 0;
}
static int g_ac; static char **g_av;
static void init(void) {
    const char *t = getenv("FUZZ_TARGET"); for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (t && !strcmp(t, T[i].name)) g_f = T[i].f;
    if (!g_f) { fprintf(stderr, "FUZZ_TARGET is one of:"); for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) fprintf(stderr, " %s", T[i].name); fprintf(stderr, "\n"); exit(2); }
    arc__net_test_report_dir("desync");
    exit(LLVMFuzzerRunDriver(&g_ac, &g_av, one));
}
static bool command(const char *name, int argc, const char **argv) { (void)name; (void)argc; (void)argv; return true; }
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "fuzz", .width = 64, .height = 64, .init = init, .command = command }; }
int main(int argc, char **argv) { g_ac = argc; g_av = argv; char *a[] = { argv[0], (char *)"--headless", NULL }; return arc__engine_main(2, a); }

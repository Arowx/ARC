/* ARC self-test: run headless. Exits 0 when every check passes.  ./build.sh test */
#include "../include/arc.h"
#include <stdio.h>
#include <stdlib.h>

static int fails, checks;
#include "../src/arc_internal.h"   /* the test reads render-target pixels directly */
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("ARC test FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool feq(float a, float b) { return fabsf(a - b) < 1e-4f; }

static void test_math(void) {
    arc_m4 m = arc_m4_mul(arc_m4_translate(arc_v3_make(1, 2, 3)), arc_m4_rotate_y(0.7f));
    arc_m4 i = arc_m4_inverse(m), id = arc_m4_mul(m, i);
    for (int k = 0; k < 16; k++) CHECK(feq(id.m[k], (k % 5 == 0) ? 1.0f : 0.0f));
    arc_m4 a = arc_m4_trs_y(arc_v3_make(1, 2, 3), 0.5f, arc_v3_make(2, 3, 4));
    arc_m4 b = arc_m4_mul(arc_m4_mul(arc_m4_translate(arc_v3_make(1, 2, 3)), arc_m4_rotate_y(0.5f)), arc_m4_scale(arc_v3_make(2, 3, 4)));
    for (int k = 0; k < 16; k++) CHECK(feq(a.m[k], b.m[k]));
    CHECK(feq(arc_wrap_angle(ARC_TAU + 0.5f), 0.5f));
    arc_quat q = arc_quat_axis_angle(arc_v3_make(0, 1, 0), 0.5f); arc_m4 qm = arc_m4_from_quat(q), ry = arc_m4_rotate_y(0.5f);
    for (int k = 0; k < 16; k++) CHECK(feq(qm.m[k], ry.m[k]));
}
static void test_rng(void) {
    arc_rng r1, r2; arc_rng_seed(&r1, 42, 1); arc_rng_seed(&r2, 42, 1);
    for (int k = 0; k < 1000; k++) CHECK(arc_rng_u32(&r1) == arc_rng_u32(&r2));
    arc_rng_seed(&r1, 7, 0); arc_rng r3; arc_rng_seed(&r3, 7, 0);
    CHECK(arc_rng_u32(&r1) == arc_rng_u32(&r3));   /* PCG32 reference-stable sequence */
    int lo = 99, hi = -99; for (int k = 0; k < 10000; k++) { int v = arc_rng_range(&r1, -3, 3); lo = arc_mini(lo, v); hi = arc_maxi(hi, v); }
    CHECK(lo == -3 && hi == 3);
}
static void test_pool(void) {
    arc_pool p; arc_pool_make(&p, arc_perm(), int, 4);
    arc_handle h[4]; for (int k = 0; k < 4; k++) { h[k] = arc_pool_add(&p); CHECK(h[k].v != 0); *(int *)arc_pool_get(&p, h[k]) = k; }
    CHECK(arc_pool_add(&p).v == 0);                /* full */
    arc_pool_remove(&p, h[1]);
    CHECK(arc_pool_get(&p, h[1]) == NULL);         /* stale handle rejected */
    arc_handle n = arc_pool_add(&p); CHECK(n.v != 0 && n.v != h[1].v);
    CHECK(p.count == 4);
}
static void test_arena(void) {
    static uint8_t mem[256]; arc_arena a; arc_arena_init(&a, mem, sizeof mem);
    void *x = arc_arena_alloc(&a, 100, 16); CHECK(x && ((uintptr_t)x % 16) == 0);
    size_t mk = arc_arena_mark(&a); arc_arena_alloc(&a, 100, 16); arc_arena_pop(&a, mk);
    CHECK(a.used == mk); CHECK(arc_arena_alloc(&a, 1000, 16) == NULL);
}
static void test_png(void) {
    /* render a frame with known content and read the PNG back through the engine's own decoder */
    uint8_t px[16 * 8 * 4]; for (int k = 0; k < 16 * 8; k++) { px[k * 4] = (uint8_t)(k * 2); px[k * 4 + 1] = (uint8_t)(255 - k); px[k * 4 + 2] = (uint8_t)(k * 7); px[k * 4 + 3] = 255; }
    arc_texture t = arc_texture_create(16, 8, px, false); CHECK(t.id != 0);
    int w, h; arc_texture_size(t, &w, &h); CHECK(w == 16 && h == 8);
}
static bool blocks(uint8_t t) { return t == 1; }
static bool passable(uint8_t t) { return t != 1; }
static void test_turns(void) {
    /* grid: a wall with one gap */
    arc_grid g; CHECK(arc_grid_init(&g, arc_perm(), 8, 5));
    for (int y = 0; y < 5; y++) if (y != 4) arc_grid_set(&g, 4, y, 1);
    CHECK(arc_grid_get(&g, 4, 0, 9) == 1 && arc_grid_get(&g, -1, 0, 9) == 9);
    CHECK(!arc_grid_los(&g, 0, 0, 7, 0, blocks));
    CHECK(arc_grid_los(&g, 0, 4, 7, 4, blocks));
    int nx = -1, ny = -1;
    CHECK(arc_grid_path_step(&g, 0, 0, 7, 0, passable, &nx, &ny) && ((nx == 1 && ny == 0) || (nx == 0 && ny == 1)));
    CHECK(arc_grid_path_length(&g, 0, 0, 7, 0, passable) == 15);   /* down to the gap and back up */
    arc_grid_set(&g, 4, 4, 1);
    CHECK(arc_grid_path_length(&g, 0, 0, 7, 0, passable) == -1);
    /* scheduler: roguelike clock jumps to the next actor; tactical phases alternate */
    arc_actor pl = { 0, 40, 40, 0, true, true }, en = { 5, 40, 40, 1, true, false };
    arc_actor *acts[2] = { &pl, &en };
    arc_turns s; arc_turns_init(&s, ARC_TURNS_ROGUELIKE, 0);
    CHECK(arc_turns_player_ready(&s, &pl));
    arc_turns_spend(&s, &pl, 10, 1.0f);                       /* player busy until 10 */
    CHECK(!arc_turns_player_ready(&s, &pl));
    CHECK(arc_turns_next_ai(&s, acts, 2) == 1 && s.now == 5); /* clock jumped to the enemy */
    arc_turns_spend(&s, &en, 20, 2.0f);                       /* fast enemy: 10 TU */
    CHECK(en.ready_at == 15);
    CHECK(arc_turns_next_ai(&s, acts, 2) == -1 && s.now == 10 && arc_turns_player_ready(&s, &pl));
    arc_turns_set_mode(&s, ARC_TURNS_TACTICAL, acts, 2);
    CHECK(arc_turns_player_ready(&s, &pl) && pl.ap == 40);
    arc_turns_end_player_phase(&s, acts, 2);
    CHECK(s.active_team == 1 && !arc_turns_player_ready(&s, &pl));
    s.ai_timer = 0; CHECK(arc_turns_next_ai(&s, acts, 2) == 1);
    arc_turns_spend(&s, &en, 40, 1.0f); s.ai_timer = 0;
    CHECK(arc_turns_next_ai(&s, acts, 2) == -1);              /* sweep done -> pause */
    s.ai_timer = 0; arc_turns_next_ai(&s, acts, 2);
    CHECK(s.active_team == 0 && s.round == 2 && pl.ap == 40);
    CHECK(!strcmp(arc_turns_mode_name(ARC_TURNS_TACTICAL), "TACTICAL"));
}
static void test_draw_api(void) {
    /* mirrored + tinted instances and immediate geometry go through the frame without errors */
    arc_m4 mir = arc_m4_basis(arc_v3_make(0, 0, 0), arc_v3_make(-1, 0, 0), arc_v3_make(0, 1, 0), arc_v3_make(0, 0, 1));
    CHECK(mir.m[0] == -1 && mir.m[15] == 1);
    CHECK(feq(arc_angle_lerp(3.0f, -3.0f, 0.5f), 3.1415927f));     /* shortest way round, through PI */
}
static void test_json(arc_json *j) { arc_json_str_k(j, "quote", "a\"b\\c\n"); arc_json_arr_k(j, "list"); arc_json_int(j, 1); arc_json_num(j, 2.5); arc_json_end(j); }

static int frame;
static arc_mesh pyr;
static arc_font tfont; static float tfont_w;
static void make_test_font(void) {
    static uint8_t d[24 + 2 * 18 + 16]; memset(d, 0, sizeof d); memcpy(d, "ARCF", 4); d[4] = 1;
    d[8] = 8; d[10] = 8; d[12] = 7; d[16] = 2; d[18] = 4; d[20] = 4;            /* size 8, ascent 7, 2 glyphs, atlas 4x4 */
    uint8_t *g = d + 24;
    g[0] = '?'; g[4] = 3; g[6] = 3; g[8] = 1; g[10] = 1; g[16] = 5;          /* '?': atlas (3,3) 1x1, adv 5 */
    g += 18; g[0] = 'A'; g[4] = 0; g[6] = 0; g[8] = 2; g[10] = 3; g[12] = 1; g[14] = 2; g[16] = 4;  /* 'A': (0,0) 2x3 at (+1,+2), adv 4 */
    uint8_t *a = d + 24 + 36; for (int y = 0; y < 3; y++) for (int x = 0; x < 2; x++) a[y * 4 + x] = 255; a[3 * 4 + 3] = 255;
    tfont = arc_font_from_memory(d, sizeof d);
    CHECK(tfont.id != 0 && arc_font_size(tfont) == 8 && arc_font_has(tfont, 'A') && !arc_font_has(tfont, 'B'));
    CHECK(feq(arc_font_width(tfont, 1, 0, "AA"), 8) && feq(arc_font_width(tfont, 1, 1, "AB"), 4 + 1 + 5 + 1));  /* B falls back to '?' */
    const char *u = "\xE2\x80\x94x"; CHECK(arc_utf8_next(&u) == 0x2014 && arc_utf8_next(&u) == 'x' && arc_utf8_next(&u) == 0);
}
static const uint8_t test_qoa[] = {   /* 300 samples of a 440 Hz sine, mono 44.1 kHz, made by tools/qoa_encode */
    0x71,0x6f,0x61,0x66,0x00,0x00,0x01,0x2c,0x01,0x00,0xac,0x44,0x01,0x2c,0x00,0x90,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0xe0,0x00,0x40,0x00,0x41,0x93,0x04,0x92,0xc1,0x24,0x86,0x98,0x28,0xc1,0x00,0x34,0x40,0x24,0x02,0x08,
    0x01,0xd4,0x91,0x49,0x16,0x8a,0x49,0x24,0x05,0x94,0x51,0x28,0x12,0x41,0x00,0x76,0x0d,0x94,0x58,0x24,0x8e,0x88,0x24,0xd0,
    0x10,0xd3,0x24,0x92,0x43,0x8d,0x00,0x02,0x00,0xa4,0x92,0x6d,0x36,0xdb,0x6d,0xb6,0x14,0xe1,0x00,0x22,0x00,0x4d,0x02,0x9a,
    0x0c,0x92,0x82,0x24,0x84,0x01,0x00,0x01,0x0d,0x96,0x52,0x08,0x10,0x45,0x43,0x00,0x00,0xcb,0xb6,0xf6,0xc0,0x39,0x6d,0xb6,
    0x19,0x63,0x40,0x04,0xd2,0x71,0xa4,0x40,0x0d,0xb6,0xdb,0x29,0x24,0x4a,0x04,0x02,0x07,0x90,0x81,0x40,0x80,0x80,0x00,0x00,
    0x03,0xb2,0xd1,0x45,0x02,0x47,0x28,0x11,
};
void arc__audio_init(int rate); void arc__audio_mix(float *out, int frames);
static void test_audio(void) {
    arc__audio_init(44100);
    int ch = 0, rate = 0, frames = 0; int16_t *pcm = arc__qoa_decode_all(test_qoa, sizeof test_qoa, &ch, &rate, &frames);
    CHECK(pcm && ch == 1 && rate == 44100 && frames == 300);
    double err = 0; for (int i = 0; i < frames; i++) { double want = 12000 * sin(i * 2 * 3.14159265358979 * 440 / 44100); err += (pcm[i] - want) * (pcm[i] - want); }
    CHECK(sqrt(err / frames) < 20);                                    /* the encoder reported rms 10.9 */
    arc_sound s = arc_sound_from_memory(test_qoa, sizeof test_qoa); CHECK(s.id != 0 && feq(arc_sound_length(s), 300.0f / 44100));
    uint8_t wav[44 + 8]; memset(wav, 0, sizeof wav);                  /* 2 stereo frames, 16-bit, 22.05 kHz */
    memcpy(wav, "RIFF", 4); wav[4] = 44; memcpy(wav + 8, "WAVEfmt ", 8); wav[16] = 16; wav[20] = 1; wav[22] = 2;
    wav[24] = 0x22; wav[25] = 0x56; wav[34] = 16; memcpy(wav + 36, "data", 4); wav[40] = 8;
    arc_sound w = arc_sound_from_memory(wav, sizeof wav); CHECK(w.id != 0 && feq(arc_sound_length(w), 2.0f / 22050));
    arc_music m = arc_music_from_memory(test_qoa, sizeof test_qoa); CHECK(m.id != 0 && !arc_music_playing(m));
    arc_set_master_volume(1.0f); arc_music_play(m, false); CHECK(arc_music_playing(m));
    float out[2 * 400]; arc__audio_mix(out, 400);                    /* the mixer streams it: same samples, both ears */
    int same = 0; for (int i = 0; i < 300; i++) same += fabsf(out[i * 2] - pcm[i] / 32768.0f) < 1e-4f && out[i * 2] == out[i * 2 + 1];
    CHECK(same == 300); CHECK(out[2 * 350] == 0 && !arc_music_playing(m));   /* not looping: silence, then ended */
    arc_music_play(m, true); arc__audio_mix(out, 400); CHECK(fabsf(out[2 * 310] - pcm[10] / 32768.0f) < 1e-4f && arc_music_playing(m));
    arc_music_stop(m); arc_set_master_volume(0.8f); free(pcm);
}
static void test_saves(void) {
    const char *txt = "{\"campaign\":3}";
    CHECK(arc_save("test_save.json", txt, strlen(txt)));
    size_t n = 0; uint8_t *d = arc_load("test_save.json", arc_frame(), &n);
    CHECK(d && n == strlen(txt) && !memcmp(d, txt, n) && d[n] == 0);
    CHECK(!arc_save("../escape", "x", 1) && !arc_save("a/b", "x", 1) && !arc_load("..", arc_frame(), &n));
    CHECK(arc_save_remove("test_save.json") && !arc_load("test_save.json", arc_frame(), &n));
    const char *dir = arc_app_dir(); size_t dl = strlen(dir); CHECK(dl > 0 && dir[dl - 1] == '/');
    CHECK(arc_key_from_name("PAD_A") == ARC_PAD_A && arc_key_from_name("period") == ARC_KEY_PERIOD && !strcmp(arc_key_name(ARC_KEY_KP_ENTER), "KP_ENTER"));
}
void arc__input_key(arc_key k, bool down); void arc__input_char(uint32_t cp); void arc__input_axis(arc_axis a, float v); void arc__input_pad(bool on);
static const uint8_t test_mp3[] = {   /* 2000 samples of a 440 Hz sine, mono 22.05 kHz, 48 kbit/s MPEG-2 with a LAME tag */
    0xff,0xf3,0x70,0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x49,0x6e,0x66,0x6f,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,
    0x06,0x00,0x00,0x04,0x62,0x00,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x4d,0x70,0x70,
    0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x94,0x94,0x94,0x94,0x94,0x94,0x94,0x94,0x94,
    0x94,0x94,0x94,0x94,0x94,0x94,0x94,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,0xb8,
    0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xdc,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
    0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,0x00,0x00,0x4c,0x61,0x76,0x63,0x36,0x30,0x2e,0x33,0x31,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x24,0x03,0x70,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x62,0x3e,0x57,0xd4,
    0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0xf3,0x60,0xc4,0x00,0x18,0xe8,0x8e,0x7c,0x15,
    0x59,0x30,0x00,0x25,0x56,0xb2,0xd3,0x96,0x9c,0xb2,0x60,0x10,0x4b,0x26,0x5c,0x76,0x6e,0xb4,0x0b,0x90,0x63,0x96,0x68,0xb2,
    0x70,0xce,0x76,0xde,0x77,0xd6,0x71,0xb6,0x68,0x92,0x5a,0xf5,0xd6,0xcb,0x1c,0x87,0x21,0x9c,0x35,0xc7,0x21,0xfc,0x8c,0x4b,
    0x09,0x93,0x07,0x01,0x85,0x93,0x26,0x98,0x38,0x08,0x02,0x00,0x83,0xa0,0xf8,0x3f,0xca,0x3a,0x73,0xa7,0xce,0x72,0xef,0xe1,
    0x8e,0x5d,0xfc,0xe7,0x2f,0xee,0xe9,0xff,0xe5,0xc3,0xe0,0x80,0x21,0x50,0x0c,0x1f,0x7e,0x08,0x74,0xfb,0xbf,0xf9,0x40,0x18,
    0x3e,0x0f,0x87,0xe3,0x01,0x00,0xc2,0x18,0x00,0x24,0x90,0x41,0x03,0x02,0x01,0x00,0x4d,0x22,0xe3,0x68,0xa8,0x07,0x69,0x23,
    0x4c,0x84,0x80,0xc0,0xb0,0x5d,0x83,0x38,0x1e,0x28,0x04,0x31,0xaf,0x03,0x77,0x02,0x30,0x30,0x41,0x71,0x26,0x28,0x66,0x60,
    0xcf,0xe8,0xff,0xf3,0x62,0xc4,0x2b,0x21,0x63,0x6e,0x9d,0x77,0x9b,0x68,0x02,0x0c,0xd0,0x11,0x20,0x39,0x7f,0x12,0x60,0xb5,
    0x05,0xab,0xf1,0xda,0x30,0xa3,0x0a,0x49,0x7f,0x88,0xd0,0x8d,0x0e,0xd1,0x85,0x18,0x5f,0xfc,0x92,0x1e,0xc3,0xd8,0xc4,0x7a,
    0x8f,0x53,0x2f,0xff,0xcb,0xc5,0xe3,0x12,0xe9,0x75,0x22,0xf1,0x79,0x1f,0xff,0xfc,0xba,0x5d,0x32,0x2f,0x17,0x91,0x2e,0x97,
    0x52,0x49,0x25,0xa3,0xff,0xff,0xff,0x97,0x52,0x2f,0x1b,0x2c,0xba,0x8a,0x92,0x49,0x68,0xb5,0x2f,0xff,0xff,0xff,0xfe,0xad,
    0x7a,0x5a,0x2a,0x49,0x24,0x51,0x31,0x49,0x23,0x2a,0x8c,0xab,0x29,0x80,0x18,0x00,0x48,0x10,0x00,0x70,0xb0,0x0b,0x06,0x06,
    0xf8,0x1f,0x86,0x07,0xe8,0xa2,0xc6,0x0f,0x58,0x7c,0x86,0x20,0x58,0x33,0x86,0x18,0x58,0xee,0x46,0x55,0xc9,0x23,0xc7,0xe1,
    0x1a,0xcb,0x26,0x59,0x21,0x0f,0xe0,0xa1,0xdb,0x0c,0x09,0xf0,0x20,0x8c,0x11,0xff,0xf3,0x62,0xc4,0x35,0x1a,0xf0,0x8e,0x1c,
    0x01,0xdf,0x10,0x00,0x50,0x50,0x0c,0x0a,0x50,0x0b,0xcc,0x06,0xe0,0x16,0xcc,0x03,0x50,0x0e,0x8c,0x00,0x50,0x06,0x40,0x40,
    0x1e,0xce,0xff,0xff,0xff,0xf1,0x1d,0x3f,0xc3,0xce,0xff,0xaf,0xf9,0x6b,0xdc,0xcb,0xbc,0xc7,0x5b,0x7f,0xd1,0x77,0x5f,0xa6,
    0x9b,0xfd,0x3e,0xfa,0x7f,0xd1,0xdc,0xd3,0x7f,0xff,0xbe,0x42,0x5a,0xf6,0x30,0x01,0x00,0x0a,0x30,0x01,0x00,0x12,0x30,0x0b,
    0x80,0x04,0x30,0x1b,0xc0,0xbb,0x30,0x22,0x04,0xb9,0x30,0x2f,0xc3,0x5d,0x31,0x25,0xc3,0x97,0x31,0x63,0x88,0x10,0x32,0x44,
    0x04,0x2a,0x3e,0x5f,0x8b,0xd6,0x32,0x53,0xc5,0x29,0x30,0x2a,0x82,0x8a,0x30,0x74,0x81,0x3e,0x30,0x55,0x01,0x02,0x18,0x01,
    0xdc,0x0c,0x01,0xf0,0x58,0x00,0x92,0x80,0x11,0x8c,0x01,0x40,0x01,0x1a,0x67,0xfe,0xb5,0xfc,0xfc,0xf2,0x7d,0xbf,0xff,0x09,
    0xff,0xd9,0xfd,0xb9,0xff,0xf3,0x62,0xc4,0x59,0x1b,0x60,0xea,0x1c,0x01,0x5f,0x10,0x00,0x5a,0x7e,0xfd,0x43,0xbf,0xa6,0xb2,
    0xcc,0xff,0x3b,0x1b,0xba,0x7f,0xe8,0xd1,0xff,0xbe,0xaf,0xd6,0xfe,0xaa,0x92,0x10,0x10,0x1a,0xdf,0xb5,0xdb,0x7d,0x7f,0xdf,
    0xef,0xae,0x12,0x8a,0x76,0x10,0x8e,0x20,0x21,0x56,0xaf,0x44,0x32,0xcd,0xc0,0x3f,0xe3,0x54,0xa7,0x71,0x6a,0x7f,0xa3,0x9b,
    0xa1,0x02,0x26,0xe0,0xd1,0xd2,0x02,0x55,0x9c,0xd3,0x9a,0xfd,0x30,0x43,0x41,0x41,0x22,0x24,0x0c,0xab,0x3c,0x22,0x95,0xfb,
    0xa4,0x65,0x47,0xc4,0x37,0x47,0xea,0xba,0x99,0xab,0x56,0x5f,0x03,0xd2,0x79,0x88,0x62,0x31,0x08,0x48,0x5d,0xf2,0xd0,0x61,
    0xbc,0xbe,0xb6,0x7a,0xb1,0x63,0x3f,0xc1,0x1c,0x4b,0x8c,0x95,0x25,0xe5,0x4a,0x84,0x03,0xaf,0x6a,0x6c,0xee,0x63,0xaa,0xb5,
    0x6e,0xdb,0x9f,0xc3,0x3b,0x7a,0xb1,0x61,0x0d,0x56,0x19,0x0c,0x96,0x0d,0x21,0x1b,0xd5,0xff,0xf3,0x60,0xc4,0x7b,0x3a,0xcb,
    0xc2,0xe2,0x5f,0x98,0xc0,0x02,0x2e,0x62,0x28,0xf3,0x85,0xdf,0xfa,0xd5,0xb3,0xb9,0xf9,0xe1,0x63,0x76,0xef,0xf3,0x3b,0x7a,
    0xc2,0xf7,0x57,0xc2,0x99,0xbd,0xeb,0xd5,0x97,0x27,0x33,0x1b,0x56,0xc8,0x11,0x7f,0x36,0xaa,0x62,0xd1,0xbf,0x78,0xfe,0xff,
    0xf5,0xaf,0xd7,0xff,0x30,0xdf,0x7b,0xfd,0xcf,0x5c,0xe7,0xf3,0x9b,0xf7,0xde,0x9e,0x13,0x22,0x76,0xa0,0x98,0x02,0x92,0x4f,
    0x26,0x7f,0x62,0x50,0x1c,0xdc,0x82,0x4f,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xfd,0xff,0xff,0xfe,0x7f,0xff,0xff,
    0x7f,0xff,0xfe,0x9a,0x66,0x62,0xe5,0xbb,0x14,0xb5,0xae,0xdd,0xb1,0x6e,0x9a,0x96,0xe5,0xcb,0x76,0x29,0x69,0xae,0xd5,0x3a,
    0x10,0x84,0x67,0xc9,0x20,0xd4,0x9b,0x12,0x60,0x94,0x00,0x40,0x69,0xe0,0x24,0x00,0x41,0x52,0x18,0x22,0x0d,0x89,0xc7,0xd7,
    0x39,0x31,0x75,0xa3,0x28,0xff,0xf3,0x62,0xc4,0x1e,0x1d,0xa9,0x19,0xb8,0x01,0xcc,0x30,0x00,0x06,0x0a,0xb0,0x50,0x09,0x16,
    0x06,0x22,0x45,0x1c,0x38,0x95,0x1a,0x47,0x48,0x91,0xc3,0x89,0x24,0xe6,0xd5,0x57,0x99,0xc6,0xa6,0x39,0x2d,0x92,0x32,0x22,
    0x05,0x5c,0x22,0x1e,0x13,0x05,0x40,0x40,0xd0,0x94,0x1a,0x78,0x95,0x41,0x40,0x68,0xa8,0x2a,0x58,0x35,0xac,0xe8,0x2a,0x58,
    0x3a,0x54,0xf7,0x83,0x45,0x43,0x45,0xbd,0x60,0xa9,0x60,0xe9,0x5f,0x83,0x4b,0x0d,0x16,0xf8,0x69,0x41,0xd2,0xbe,0xa0,0x69,
    0x61,0xa2,0xdf,0x0d,0x28,0xf1,0x5f,0x87,0x56,0x74,0xb2,0x4c,0x41,0x4d,0x45,0x33,0x2e,0x31,0x30,0x30,0xaa,0xaa,0xaa,0xaa,
    0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,
    0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,
};
static void test_mp3_audio(void) {
    arc_sound s = arc_sound_from_memory(test_mp3, sizeof test_mp3);
    CHECK(s.id != 0 && feq(arc_sound_length(s), 2000.0f / 22050));          /* gapless: exactly the encoded length */
    arc_music m = arc_music_from_memory(test_mp3, sizeof test_mp3);
    CHECK(m.id != 0 && feq(arc_music_length(m), 2000.0f / 22050));
    arc__audio_init(22050); arc_set_master_volume(1.0f); arc_music_play(m, true);
    static float out[2 * 4100]; arc__audio_mix(out, 4100);                  /* two passes and a bit, looping */
    double sig = 0, err = 0; int seam = 0;
    for (int i = 0; i < 4100; i++) {
        double want = 12000 * sin((i % 2000) * 2 * 3.14159265358979 * 440 / 22050) / 32768.0;
        if (i >= 200 && i < 1800) { sig += want * want; err += (out[i * 2] - want) * (out[i * 2] - want); }   /* away from the ends */
        if (i == 2000 || i == 4000) seam += fabsf(out[i * 2] - out[0]) < 1e-6f;                           /* the loop starts over exactly */
    }
    CHECK(10 * log10(sig / (err > 0 ? err : 1e-12)) > 25);                    /* a faithful decode at 48 kbit/s */
    CHECK(seam == 2 && arc_music_playing(m));
    arc_music_stop(m); arc_set_master_volume(0.8f); arc__audio_init(44100);
}
static const uint8_t test_jpg[] = {   /* 16x16 baseline JPEG, 4:2:0, quality 95 (Pillow) */
    0xff,0xd8,0xff,0xe0,0x00,0x10,0x4a,0x46,0x49,0x46,0x00,0x01,0x01,0x00,0x00,0x01,0x00,0x01,0x00,0x00,0xff,0xdb,0x00,0x43,
    0x00,0x02,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x01,0x02,0x02,0x02,0x02,0x02,0x04,0x03,0x02,0x02,0x02,0x02,0x05,0x04,
    0x04,0x03,0x04,0x06,0x05,0x06,0x06,0x06,0x05,0x06,0x06,0x06,0x07,0x09,0x08,0x06,0x07,0x09,0x07,0x06,0x06,0x08,0x0b,0x08,
    0x09,0x0a,0x0a,0x0a,0x0a,0x0a,0x06,0x08,0x0b,0x0c,0x0b,0x0a,0x0c,0x09,0x0a,0x0a,0x0a,0xff,0xdb,0x00,0x43,0x01,0x02,0x02,
    0x02,0x02,0x02,0x02,0x05,0x03,0x03,0x05,0x0a,0x07,0x06,0x07,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,
    0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,
    0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0xff,0xc0,0x00,0x11,0x08,0x00,0x10,0x00,0x10,0x03,
    0x01,0x22,0x00,0x02,0x11,0x01,0x03,0x11,0x01,0xff,0xc4,0x00,0x1f,0x00,0x00,0x01,0x05,0x01,0x01,0x01,0x01,0x01,0x01,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0xff,0xc4,0x00,0xb5,0x10,0x00,
    0x02,0x01,0x03,0x03,0x02,0x04,0x03,0x05,0x05,0x04,0x04,0x00,0x00,0x01,0x7d,0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,
    0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,0x24,
    0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,
    0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,
    0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,
    0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,
    0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,
    0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa,0xff,0xc4,0x00,0x1f,0x01,0x00,0x03,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
    0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0xff,0xc4,0x00,0xb5,0x11,0x00,
    0x02,0x01,0x02,0x04,0x04,0x03,0x04,0x07,0x05,0x04,0x04,0x00,0x01,0x02,0x77,0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,
    0x06,0x12,0x41,0x51,0x07,0x61,0x71,0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,0x15,
    0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,
    0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,
    0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,
    0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,
    0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa,0xff,0xda,0x00,0x0c,0x03,0x01,0x00,0x02,0x11,0x03,0x11,0x00,0x3f,0x00,0xfc,
    0xea,0xf8,0x51,0xfb,0x2a,0x7f,0xc2,0x37,0xe5,0xff,0x00,0xc4,0xb7,0xce,0xf3,0xf1,0xfc,0x1b,0x71,0x8f,0xcf,0x3d,0x6b,0xe9,
    0x9f,0x85,0x1f,0xb2,0xa7,0xfc,0x23,0x7e,0x5f,0xfc,0x4b,0x7c,0xef,0x3b,0x1f,0xc1,0xb7,0x6e,0x3f,0x3c,0xf5,0xaf,0xa4,0xfe,
    0x14,0x7e,0xca,0x9f,0xf0,0x8d,0xf9,0x5f,0xf1,0x2d,0xf3,0xbc,0xec,0x7f,0x06,0xdc,0x63,0xf3,0xcf,0x5f,0xd2,0xbe,0x9a,0xf8,
    0x51,0xfb,0x29,0xff,0x00,0xc2,0x37,0xe5,0x7f,0xc4,0xb7,0xce,0xf3,0xb1,0xfc,0x1b,0x76,0xe3,0xf3,0xf5,0xaf,0xcb,0xf8,0xc7,
    0xc6,0x1f,0xa8,0xf3,0x7e,0xf3,0xea,0xff,0x00,0x57,0xf3,0xf6,0x9f,0x54,0xf6,0x9f,0x7f,0xd6,0x3e,0xb1,0x7f,0x3f,0x65,0x7e,
    0x96,0x3b,0x7e,0x8d,0xbe,0x3d,0x73,0x7b,0x1f,0xde,0xde,0xf6,0xeb,0x6e,0x6b,0x7e,0x56,0xfc,0x4f,0xff,0xd9,
};

/* ---- ARC 0.4: images, meshes, skeletons, voices, streams, cameras ---- */
static bool near8(const uint8_t *p, int r, int g, int b, int tol) { return abs(p[0] - r) <= tol && abs(p[1] - g) <= tol && abs(p[2] - b) <= tol; }
static uint8_t *put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); return p + 4; }
static uint8_t *putf(uint8_t *p, float v) { memcpy(p, &v, 4); return p + 4; }
static uint8_t arca[4096]; static size_t arca_n;
static void make_arca(void) {   /* 2 joints: a root and a child; clip "slide" moves the child from x=0 to x=2 in 1 s */
    uint8_t *p = arca; memcpy(p, "ARCA", 4); p += 4; p = put32(p, 1); p = put32(p, 2); p = put32(p, 1);
    arc_m4 id = arc_m4_identity(); for (int i = 0; i < 16; i++) p = putf(p, id.m[i]);          /* root */
    const char *names[2] = { "root", "hand" };
    for (int j = 0; j < 2; j++) {
        memset(p, 0, 32); strcpy((char *)p, names[j]); p += 32; p = put32(p, (uint32_t)(j - 1));   /* parents -1, 0 */
        for (int i = 0; i < 16; i++) p = putf(p, id.m[i]);                                         /* inverse bind */
        float trs[10] = { 0, 0, 0, 0, 0, 0, 1, 1, 1, 1 }; for (int i = 0; i < 10; i++) p = putf(p, trs[i]);
    }
    memset(p, 0, 32); strcpy((char *)p, "slide"); p += 32; p = putf(p, 1.0f); p = put32(p, 2); p = put32(p, 0);
    for (int f = 0; f < 2; f++) for (int j = 0; j < 2; j++) {
        float trs[10] = { j == 1 ? 2.0f * (float)f : 0, 0, 0, 0, 0, 0, 1, 1, 1, 1 }; for (int i = 0; i < 10; i++) p = putf(p, trs[i]);
    }
    arca_n = (size_t)(p - arca);
}
static arc_anim tanim; static arc_mesh tquad, tskin, tglass, tclear; static arc_texture ttex, tgt3;
static bool cmd_release_seen; static int cmd_args_argc; static char cmd_args_last[16];   /* 0.6.6: long commands arrive whole */
static void test_v04(void) {
    /* JPEG: our decoder against Pillow (libjpeg) */
    int w = 0, h = 0; uint8_t *px = arc_image_decode(test_jpg, sizeof test_jpg, &w, &h);
    CHECK(px && w == 16 && h == 16);
    if (px) { CHECK(near8(px, 1, 2, 30, 3)); CHECK(near8(px + (9 * 16 + 5) * 4, 78, 142, 125, 3)); CHECK(near8(px + (15 * 16 + 15) * 4, 237, 239, 42, 3)); CHECK(near8(px + (3 * 16 + 8) * 4, 125, 43, 65, 3)); }
    free(px);
    uint8_t junk[64]; memcpy(junk, test_jpg, 64); CHECK(arc_image_decode(junk, sizeof junk, &w, &h) == NULL);   /* truncated: refused */
    /* auto normals, update, bounds */
    arc_vertex v[4] = { { 0, 0, 0, 0, 0, 0, 0xFFFFFFFF, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0xFFFFFFFF, 1, 0 }, { 1, 1, 0, 0, 0, 0, 0xFFFFFFFF, 1, 1 }, { 0, 1, 0, 0, 0, 0, 0xFFFFFFFF, 0, 1 } };
    uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    arc_mesh m = arc_mesh_create(v, 4, idx, 6);
    CHECK(m.id && feq(arc__meshes[m.id].v[0].nz, 1) && arc_mesh_vertex_count(m) == 4 && !arc_mesh_skinned(m));
    v[2].py = 3; arc_mesh_update(m, v, 4); arc_v3 lo, hi; arc_mesh_bounds(m, &lo, &hi); CHECK(feq(hi.y, 3));
    arc_mesh_update(m, v, 3); CHECK(feq(arc__meshes[m.id].v[2].py, 3));           /* wrong count: refused, unchanged */
    arc_mesh_destroy(m);
    /* textures with options: CPU mip chain for the software renderer */
    uint8_t t4[16] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 };   /* red green / blue white */
    ttex = arc_texture_create_ex(2, 2, t4, ARC_TEX_REPEAT | ARC_TEX_MIPMAPS);
    CHECK(ttex.id && arc__textures[ttex.id].levels == 2 && arc__textures[ttex.id].mip[1][0] == 128);   /* 1x1 average */
    /* a textured quad facing +Z, 2 x 2 units, for render checks */
    arc_vertex q[4] = { { -1, -1, 0, 0, 0, 1, 0xFFFFFFFF, 0, 1 }, { 1, -1, 0, 0, 0, 1, 0xFFFFFFFF, 1, 1 }, { 1, 1, 0, 0, 0, 1, 0xFFFFFFFF, 1, 0 }, { -1, 1, 0, 0, 0, 1, 0xFFFFFFFF, 0, 0 } };
    tquad = arc_mesh_create(q, 4, idx, 6); arc_mesh_set_texture(tquad, ttex); CHECK(arc_mesh_texture(tquad).id == ttex.id);
    tglass = arc_mesh_create(q, 4, idx, 6);
    for (int i = 0; i < 4; i++) q[i].color = 0x00FFFFFF;   /* vertex alpha 0 */
    tclear = arc_mesh_create(q, 4, idx, 6);
    /* .arcm v2 from memory: 4 vertices, 16-bit indices, skinned (all on joint 1), no texture */
    static uint8_t mf[32 + 4 * 36 + 4 * 8 + 12]; uint8_t *p = mf; memcpy(p, "ARCM", 4); p += 4;
    p = put32(p, 2); p = put32(p, 4); p = put32(p, 6); p = put32(p, 1 | 4); p = put32(p, 0); p = put32(p, 0); p = put32(p, 0);
    for (int i = 0; i < 4; i++) { arc_vertex sv = q[i]; sv.px *= 0.5f; sv.py *= 0.5f; sv.color = 0xFF00FF00; memcpy(p, &sv, 36); p += 36; }
    for (int i = 0; i < 4; i++) { p[0] = 1; p[1] = p[2] = p[3] = 0; p[4] = 255; p[5] = p[6] = p[7] = 0; p += 8; }
    for (int i = 0; i < 6; i++) { p[0] = (uint8_t)idx[i]; p[1] = 0; p += 2; }
    tskin = arc_mesh_from_memory(mf, sizeof mf);
    CHECK(tskin.id && arc_mesh_skinned(tskin) && arc_mesh_triangles(tskin) == 2 && arc__meshes[tskin.id].joints == 2);
    /* skeleton + clip: pose sampling and blending */
    make_arca(); tanim = arc_anim_from_memory(arca, arca_n);
    CHECK(tanim.id && arc_anim_joint_count(tanim) == 2 && arc_anim_clip_count(tanim) == 1 && arc_anim_find(tanim, "slide") == 0 && arc_anim_joint(tanim, "hand") == 1);
    CHECK(feq(arc_anim_length(tanim, 0), 1.0f) && !strcmp(arc_anim_clip_name(tanim, 0), "slide") && arc_anim_find(tanim, "nope") == -1);
    arc_pose pose; arc_anim_layer L = { 0, 0.25f, 1, false }; arc_anim_pose(tanim, &L, 1, &pose);
    CHECK(pose.count == 2 && feq(arc_pose_joint(&pose, 1).m[12], 0.5f));
    L.time = 7.0f; arc_anim_pose(tanim, &L, 1, &pose); CHECK(feq(arc_pose_joint(&pose, 1).m[12], 2.0f));          /* clamped */
    L.loop = true; L.time = 1.25f; arc_anim_pose(tanim, &L, 1, &pose); CHECK(feq(arc_pose_joint(&pose, 1).m[12], 0.5f));   /* wraps */
    arc_anim_layer two[2] = { { 0, 0, 1, false }, { 0, 1, 3, false } };                                              /* 1:3 blend of x=0 and x=2 */
    arc_anim_pose(tanim, two, 2, &pose); CHECK(feq(arc_pose_joint(&pose, 1).m[12], 1.5f));
    arc_anim_pose(tanim, NULL, 0, &pose); CHECK(feq(arc_pose_joint(&pose, 1).m[12], 0));                          /* rest pose */
    CHECK(arc_anim_from_memory(arca, 40).id == 0);                                                                   /* truncated: refused */
    /* cameras without drawing state (for tick) agree with the drawing ones */
    arc_camera cam = { { 3, 4, 5 }, { 0, 1, 0 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 100 };
    arc_set_camera(&cam);
    arc_v2 a, b; arc_world_to_screen(arc_v3_make(0.5f, 1, -1), &a); arc_camera_to_screen(&cam, 320, 180, arc_v3_make(0.5f, 1, -1), &b);
    CHECK(feq(a.x, b.x) && feq(a.y, b.y));
    arc_v3 o1, d1, o2, d2; arc_screen_ray(arc_v2_make(100, 50), &o1, &d1); arc_camera_ray(&cam, 320, 180, arc_v2_make(100, 50), &o2, &d2);
    CHECK(feq(o1.x, o2.x) && feq(o1.z, o2.z) && feq(d1.y, d2.y));
    /* voices and streams through the mixer */
    extern bool arc__audio_test_mode; arc__audio_test_mode = true;
    arc__audio_init(1000); arc_set_master_volume(1.0f);
    int16_t ramp[100]; for (int i = 0; i < 100; i++) ramp[i] = (int16_t)(i * 300);
    arc_sound rs = arc_sound_from_pcm(ramp, 100, 1000);
    float out[2 * 300];
    arc_voice vo = arc_play_ex(rs, 1, 0, 2.0f, false);                 /* pitch 2: every other sample, done in 50 */
    CHECK(arc_voice_playing(vo)); arc__audio_mix(out, 60);
    CHECK(fabsf(out[2 * 10] - 20 * 300 / 32768.0f) < 1e-3f && out[2 * 55] == 0 && !arc_voice_playing(vo));
    arc_voice lp = arc_play_ex(rs, 1, 0, 1, true); arc__audio_mix(out, 250);   /* looping: still going after 2.5 passes */
    CHECK(arc_voice_playing(lp) && fabsf(out[2 * 230] - 30 * 300 / 32768.0f) < 1e-3f);
    arc_voice_set_volume(lp, 0.5f); arc__audio_mix(out, 10); CHECK(fabsf(out[0] - 0.5f * 50 * 300 / 32768.0f) < 1e-3f);
    arc_voice_stop(lp); CHECK(!arc_voice_playing(lp)); arc__audio_mix(out, 10); CHECK(out[2 * 5] == 0);
    arc_voice_set_pitch(lp, 3); arc_voice_stop(lp);                    /* stale handles do nothing */
    arc_stream st = arc_stream_create(1000, 1); CHECK(st.id != 0);
    arc_stream_push(st, ramp, 100); arc_stream_push(st, ramp, 100);
    CHECK(feq(arc_stream_queued(st), 0.2f));
    arc__audio_mix(out, 150);                                           /* back to back: sample 120 is the second chunk's 20 */
    CHECK(fabsf(out[2 * 120] - 20 * 300 / 32768.0f) < 1e-3f && fabsf(out[2 * 99] - 99 * 300 / 32768.0f) < 1e-3f);
    arc_stream_clear(st); arc__audio_mix(out, 10); CHECK(out[0] == 0 && arc_stream_queued(st) == 0);
    arc_stream_destroy(st);
    arc_sfx vib = { ARC_WAVE_SINE, 440, 440, 0, 0.1f, 0, 0.5f, 0, 6, 1 }; CHECK(arc_sound_make(&vib).id != 0);
    arc_set_master_volume(0.8f); arc__audio_init(44100); arc__audio_test_mode = false;
}
static bool test_command(const char *name, int argc, const char **argv) {
        if (!strcmp(name, "release")) { cmd_release_seen = true; return true; }   /* a game command sharing a key command's name */
    if (!strcmp(name, "args")) { cmd_args_argc = argc; snprintf(cmd_args_last, sizeof cmd_args_last, "%s", argc ? argv[argc - 1] : ""); return true; }
    return false;
}
/* 16x16 target, orthographic, looking down -Z at the 2x2 quad: lit with ambient 1 so texels come out as they are */
static void draw_3d_target(void) {
    if (!tgt3.id) tgt3 = arc_target_create(16, 16, false);
    if (!tquad.id) return;
    arc_target_begin(tgt3, true, 0xFF000000);
    arc_camera cam = { { 0, 0, 5 }, { 0, 0, 0 }, { 0, 1, 0 }, 0, 2.0f, 0.1f, 10 };
    arc_set_camera(&cam); arc_set_light(arc_v3_make(0, 0, 1), 0x000000, 0xFFFFFF); arc_set_fog(0, 0, 0); arc_set_rim(0, 3);
    arc_draw_mesh(tquad, arc_m4_identity(), 0xFFFFFF);
    arc_draw_mesh_alpha(tglass, arc_m4_trs_y(arc_v3_make(-0.5f, 0.5f, 1), 0, arc_v3_make(0.5f, 0.5f, 1)), 0x000000, 0.5f);   /* darkens the top-left quarter */
    arc_draw_mesh_alpha(tclear, arc_m4_trs_y(arc_v3_make(0.5f, -0.5f, 1), 0, arc_v3_make(0.5f, 0.5f, 1)), 0x000000, 1.0f);   /* vertex alpha 0: invisible */
    arc_anim_layer L = { 0, 0.5f, 1, false }; arc_pose pose; arc_anim_pose(tanim, &L, 1, &pose);                            /* joint 1 at x = 1 */
    arc_draw_mesh_posed(tskin, arc_m4_translate(arc_v3_make(-0.5f, -0.5f, 0.5f)), 0xFFFFFF, tanim, &pose);                   /* green square moved right */
    arc_target_end();
    arc_set_light(arc_v3_make(0.4f, 1.0f, 0.3f), 0xFFFFFF, 0x404850);
}
static const uint8_t *t3px(int x, int y) { return arc__textures[tgt3.id].rgba + ((size_t)y * 16 + x) * 4; }
static void check_3d_target(void) {
    CHECK(near8(t3px(12, 2), 0, 255, 0, 2));        /* top right texel: green */
    CHECK(near8(t3px(3, 12), 0, 0, 255, 2));        /* bottom left: blue */
    CHECK(near8(t3px(2, 2), 128, 0, 0, 3));         /* top left: red seen through half-transparent black */
    CHECK(near8(t3px(12, 10), 0, 255, 0, 2) && near8(t3px(12, 13), 0, 255, 0, 2));   /* posed square: x 0..1 (pixels 8..11), y -1..0 */
    CHECK(near8(t3px(4, 13), 0, 0, 255, 2));        /* where the square would be unposed: still the texture */
    CHECK(near8(t3px(12, 12), 0, 255, 0, 2));       /* under the vertex-alpha-0 quad: still green */
}
#include "test_v05.c"
#include "test_v051.c"
#include "test_v06.c"
#include "test_v07_audio.c"
#include "test_v07_ui.c"
#include "test_v07_fx.c"
#include "test_v071_scene.c"
#include "test_v071_load.c"
#include "test_v072_tools.c"
#include "test_v072_depth.c"
#include "test_v080_net.c"
#include "test_v081_rollback.c"
#include "test_v082.c"
#include "test_v085_relay.c"
#include "test_v086_webload.c"
#include "test_v092_nav.c"
#include "test_v093_anim.c"
#include "test_v094_phys.c"
#include "test_v095_lights.c"
#include "test_v096_terrain.c"
#include "test_v097_joints.c"
#include "test_v097_det.c"
#include "test_v098_ragdoll.c"
#include "test_v099_board.c"
#include "test_v100_action.c"
#include "test_v101.c"
#include "test_v102.c"
#include "test_v103.c"
#include "test_v105.c"
#include "test_v106.c"
#include "test_v108.c"
#include "test_v109.c"
#include "test_v1011.c"
#include "test_v1012.c"
#include "test_v1013.c"
#include "test_v1014.c"
#include "test_v1015.c"
#include "test_v1017.c"
#include "test_v1019.c"
#include "test_v1020.c"
#include "test_v1022.c"
#include "test_v1023.c"
#include "test_v1024.c"
#include "test_v1026.c"
#include "test_v1027.c"
#include "test_v1028.c"
#include "test_v1029.c"
#include "test_v1030.c"
#include "test_v1031.c"
#include "test_v1032.c"
#include "test_v1033.c"
#include "test_v1034.c"
#include "test_v1035.c"
#include "test_v1036.c"
#include "test_v1037.c"
#include "test_v1039.c"
#include "test_v1040.c"
#include "test_v1041.c"
#include "test_v1044.c"
#include "test_v1045.c"
#include "test_v1046.c"
#include "test_v1047.c"
#include "test_v1049.c"
#include "test_v1050.c"
#include "test_v1052.c"
#include "test_v1055.c"
#include "test_v1057.c"
#include "test_v1058.c"
#include "test_v1061_parts.c"
#include "test_v1062_hulls.c"
#include "test_v1063_vehicles.c"
#include "test_v1064_animx.c"
#include "test_v1067_cull.c"
#include "test_v1068_shadows.c"
#include "test_v1069_taa.c"
#include "test_v1071_relief.c"
#include "test_v1072_lamps.c"
#include "test_v1073_url.c"
#include "test_v1076_day.c"
#include "test_v1077_weather.c"
#include "test_v1078_plants.c"
#include "test_v1079_land.c"
#include "test_v1080_fade.c"
#include "test_v1081_cutout.c"
#include "test_v1082_sea.c"
#include "test_v1083_fauna.c"
#include "test_v1084_models.c"
#include "test_v1085_cut.c"
#include "test_v1086_mic.c"
#include "test_v1087_voice.c"
#include "test_v1088_keep.c"
#include "test_v1089_scene.c"
#include "test_v1094_wake.c"
#include "test_v1097_damaged.c"
#include "test_v1099_damaged.c"
#include "test_v1100_phone.c"
#include "test_v1103_quality.c"
#include "test_v1200_jobs.c"
static void init(void) { v071s_init(); v07_ui(); v07_audio(); v06_materials(); v051_math_text(); v051_buses(); v051_frame_times(); v051_jpeg(); v05_collision(); v05_audio(); v05_state_io(); v05_pack(); v05_review(); test_v04(); test_math(); test_rng(); test_pool(); test_arena(); test_png(); test_turns(); test_draw_api(); make_test_font(); test_audio(); test_mp3_audio(); test_saves(); v071l_init(); v072t_init(); v080n_init(); v081r_init(); v082_init(); v085r_init(); v092_init(); v093_init(); v094_init(); v095_init(); v096_init(); v097j_init(); v097d_init(); v098r_init(); v099b_init(); v100_init(); v101_init(); v102_init(); v103_init(); v105_init(); v106_init(); v108_init(); v1011_init(); v1012_init(); v1013_init(); v1014_init(); v1015_init(); v1017_init(); v1019_init(); v1020_init(); v1022_init(); v1023_init(); v1024_init(); v1026_init(); v1027_init(); v1028_init(); v1029_init(); v1030_init(); v1031_init(); v1032_init(); v1033_init(); v1034_init(); v1035_init(); v1036_init(); v1037_init(); v1039_init(); v1040_init(); v1041_init(); v1044_init(); v1045_init(); v1046_init(); v1047_init(); v1049_init(); v1050_init(); v1052_init(); v1055_init(); v1057_init(); v1058_init(); v1061_init(); v1062_init(); v1063_init(); v1064_init(); v1097_files(); v1099_files(); v1100_init(); v1103_init(); v1200_init(); }
static arc_texture tgt; static int tw_in = -1, tw_out = -1;
static const uint8_t *tpx(int x, int y) { return arc__textures[tgt.id].rgba + ((size_t)y * 16 + x) * 4; }
static void draw_target(void) {   /* 16x16 target: red clear, clipped blue, additive green, untextured triangle */
    if (!tgt.id) tgt = arc_target_create(16, 16, false);
    arc_target_begin(tgt, true, 0xFFFF0000);
    tw_in = arc_target_width();
    arc_set_clip(0, 0, 8, 16); arc_draw_rect(0, 0, 16, 8, 0x0000FF); arc_clear_clip();
    arc_set_blend(ARC_BLEND_ADD); arc_draw_rect(0, 12, 16, 4, arc_rgba(0x00FF00, 0.5f)); arc_set_blend(ARC_BLEND_ALPHA);
    if (tfont.id) tfont_w = arc_font_draw(tfont, 4, 1, 0x00FF00, "A");   /* glyph lands at (5..7, 3..6) */
    arc_vertex2d tri[3] = { { 8, 8, 0, 0, 0xFFFFFFFF }, { 16, 8, 0, 0, 0xFFFFFFFF }, { 16, 12, 0, 0, 0xFFFFFFFF } };
    arc_draw_triangles2d((arc_texture){ 0 }, tri, 3);
    arc_target_end();
    tw_out = arc_target_width();
    arc_draw_texture_ex(tgt, 0, 0, 16, 16, 300, 160, 16, 16, 0, 0, 0, ARC_WHITE);
}
static void tick(void) {
    CHECK(arc_tick_count() == (uint64_t)frame); frame++; v064_tick();
    v05_tick(frame); v05_ui(frame); v051_ui(frame); v102_tick(frame); v1061_tick(frame); v1064_tick(frame); v1067_tick(frame); v1068_tick(frame); v1069_tick(frame); v1071_tick(frame); v1072_tick(frame); v1073_tick(frame); v1076_tick(frame); v1077_tick(frame); v1078_tick(frame); v1079_tick(frame); v1080_tick(frame); v1081_tick(frame); v1082_tick(frame); v1083_tick(frame); v1084_tick(frame); v1085_tick(frame); v1086_tick(frame); v1087_tick(frame); v1088_tick(frame); v1089_tick(frame); v1094_tick(frame);
    if (frame == 3) CHECK(arc_key_down(ARC_KEY_A));       /* scripted input arrives on the right tick */
    if (frame == 3) CHECK(arc_key_pressed(ARC_KEY_A));
    if (frame == 3) CHECK(!strcmp(arc_text_input(), "hi") && feq(arc_pad_axis(ARC_AXIS_RX), 0.25f) && arc_pad_connected());   /* agent: type, axis */
    if (frame == 5) { arc__input_key(ARC_KEY_Q, true); arc__input_key(ARC_KEY_Q, false);           /* a tap between ticks */
                      arc__input_char(0x2014); arc__input_char('o'); arc__input_pad(true); arc__input_axis(ARC_AXIS_LX, -0.5f); }
    if (frame == 6) { CHECK(arc_key_pressed(ARC_KEY_Q) && arc_key_any_pressed() == ARC_KEY_Q);    /* ...is not lost */
                      CHECK(!strcmp(arc_text_input(), "\xE2\x80\x94o") && arc_pad_connected() && feq(arc_pad_axis(ARC_AXIS_LX), -0.5f)); }
    if (frame == 7) { CHECK(!arc_key_down(ARC_KEY_Q) && arc_key_released(ARC_KEY_Q) && arc_text_input()[0] == 0); arc__input_pad(false); }
    if (frame == 4) CHECK(!arc_key_down(ARC_KEY_A));
    if (frame == 7) {                                      /* built-in shapes were drawn after tick 5 (the shot) */
        arc_gfx_stats st = arc_stats(); CHECK(st.instances >= 2); CHECK(st.triangles >= 24 + 2 + 1);
    }
    if (frame == 8) {                                      /* PNG round trip: engine encoder -> engine decoder */
        arc_texture t = arc_texture_load("arc_test_shot.png"); int w = 0, h = 0; arc_texture_size(t, &w, &h);
        CHECK(t.id != 0 && w == 320 && h == 180);
        arc_mesh m = arc_mesh_load("pyramid.arcm");            /* made by tools/mesh2arcm.py */
        CHECK(m.id != 0 && arc_mesh_triangles(m) == 6);
        arc_v3 lo, hi; arc_mesh_bounds(m, &lo, &hi); CHECK(feq(lo.y, 0) && feq(hi.y, 1));
        arc_mesh ax = arc_mesh_load("pyramid.axm");             /* AXE AXM2 format */
        CHECK(ax.id != 0 && arc_mesh_triangles(ax) == 6);
        pyr = ax;
    }
    if (frame == 9) {                                      /* render target, clip, additive blend, 2D triangle */
        CHECK(tw_in == 16 && tw_out == 320);
        const uint8_t *p = tpx(2, 2); CHECK(p[0] == 0 && p[1] == 0 && p[2] == 255);         /* inside clip: blue */
        p = tpx(12, 2); CHECK(p[0] == 255 && p[1] == 0 && p[2] == 0);                      /* clipped away: still red */
        p = tpx(4, 14); CHECK(p[0] == 255 && p[1] >= 126 && p[1] <= 129 && p[3] == 255);   /* red + half green */
        p = tpx(15, 9); CHECK(p[0] == 255 && p[1] == 255 && p[2] == 255);                  /* triangle */
        p = tpx(9, 11); CHECK(p[1] == 0);                                                  /* outside the triangle */
        arc_gfx_stats st = arc_stats(); CHECK(st.passes >= 2);
        CHECK(feq(tfont_w, 4));
        p = tpx(5, 3); CHECK(p[1] == 255 && p[0] == 0); p = tpx(6, 5); CHECK(p[1] == 255 && p[0] == 0);   /* glyph pixels */
        p = tpx(4, 3); CHECK(p[0] == 0 && p[2] == 255); p = tpx(7, 3); CHECK(p[0] == 0 && p[2] == 255);  /* around it: blue */
        p = tpx(5, 2); CHECK(p[2] == 255 && p[1] == 0);
        check_3d_target(); v064_check(); v067_check(); v06_check(); v06_check_lights(); v06_check_fx(); v05_check(); v05_check_shadows(); v05_check_post(); v07_check(); v07fx_check(); v071s_check(); v071l_check(); v072d_check(); v080n_check(); v081r_check(); v085r_check(); v086w_check(); v109_check(); v095_check(); v096_check();
        CHECK(cmd_release_seen);
        CHECK(cmd_args_argc == 20 && !strcmp(cmd_args_last, "a20"));   /* past the old 16-word cut */
    }
    if (frame == 18) { printf("ARC test %s %d/%d checks passed\n", fails ? "FAILED" : "OK", checks - fails, checks); exit(fails ? 1 : 0); }
}
static void draw(float alpha) {
    v071s_draw(); v072d_draw(); draw_target(); draw_3d_target(); v05_draw_target(); v05_draw_shadow_target(); v05_draw_post(); v051_draw(); v06_draw(); v06_draw_lights(); v06_draw_fx(); v064_draw(); v07_draw(); v07fx_draw(); v095_draw(); v096_draw(); v1064_draw(); v1061_draw();
    (void)alpha; arc_draw_cube(arc_v3_make(0, 0, 0), arc_v3_make(1, 1, 1), 0xFF0000); arc_draw_text(4, 4, 1, ARC_WHITE, "TEST");
    arc_draw_box(arc_v3_make(1, 0, 0), arc_v3_make(2, 1, 1), 0x00FF00);
    arc_draw_quad3(arc_v3_make(-2, 0, 0), arc_v3_make(-1, 0, 0), arc_v3_make(-1, 1, 0), arc_v3_make(-2, 1, 0), arc_v3_make(0, 0, 0), 0x0000FF);
    arc_draw_tri(arc_v3_make(0, 1, 0), arc_v3_make(1, 1, 0), arc_v3_make(0, 2, 0), 0xFFFF00);
    if (pyr.id) arc_draw_mesh_tinted(pyr, arc_m4_basis(arc_v3_make(0, 0, 1), arc_v3_make(-1, 0, 0), arc_v3_make(0, 1, 0), arc_v3_make(0, 0, 1)), 0x00FFFF, 1.0f, 0, 0.2f);
}
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "arc-test", .width = 320, .height = 180, .init = init, .tick = tick, .draw = draw, .dump = test_json, .command = test_command };
}

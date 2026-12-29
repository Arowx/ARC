/* ARC microphone (0.10.86): arc_mic_*, and arc_speech_* on top of arc_speech.c. The platform opens the device and hands over what it hears (arc__mic_push, from its own thread or the page's
 * audio callback) at whatever rate it has; here it becomes mono 48 kHz without rumble, in a ring the game reads. `--voice-mic tone:440` or
 * `--voice-mic FILE` stands in for the device, a tick's worth a tick, headless too; without it a headless run has no microphone. While a recording
 * plays back or ticks run again the device is never opened. */
#define MIC_CAP 48000                    /* a second waits for the game; older sound is dropped */
static struct {
    int state; bool open, fake; int16_t ring[MIC_CAP]; volatile unsigned w; unsigned r; volatile float level, gain;
    double t; float last, lo, hp; double phase, due; float hz; int16_t *pcm; int frames, rate; double at;   /* the platform's side; the pretend one */
} MIC;

void arc__mic_push(const float *x, int n, int rate) {
    if (rate < 4000 || n <= 0) return;
    double step = (double)rate / 48000; unsigned w = MIC.w; float sum = 0; int made = 0;
    for (int i = 0; i < n; i++) {
        float v = x[i]; if (!(v > -4 && v < 4)) v = 0;
        MIC.lo += (v - MIC.lo) * 440.0f / (float)rate; v = (v - MIC.lo) * (1 + MIC.gain);   /* (below about 70 Hz: hum, bumps, a crooked zero) */
        for (; MIC.t < 1; MIC.t += step) {
            float s = arc_clampf(MIC.last + (v - MIC.last) * (float)MIC.t, -1, 1); sum += s * s; made++;
            MIC.ring[w++ % MIC_CAP] = (int16_t)(s * 32767);
        }
        MIC.t -= 1; MIC.last = v;
    }
    ARC__BARRIER(); MIC.w = w;
    if (made) { float db = 10 * log10f(sum / (float)made + 1e-9f), l = arc_clampf((db + 55) / 45, 0, 1), was = MIC.level; MIC.level = l > was ? l : arc_maxf(l, was - (float)made / 48000 * 2.5f); }
}
static bool mic_pretend(const char *what) {
    if (!strncmp(what, "tone", 4)) { MIC.hz = what[4] == ':' ? arc_clampf((float)atof(what + 5), 20, 12000) : 440; return true; }
    if (MIC.pcm) return true;
    size_t n = 0; uint8_t *d = arc_file_read(what, arc_frame(), &n); int ch = 1; int16_t *pcm = NULL; const char *err = d ? arc__sound_decode(d, n, &pcm, &MIC.frames, &ch, &MIC.rate) : "no such file";
    if (err) { printf("ARC error --voice-mic %s: %s\n", what, err); return false; }
    for (int i = 0; i < MIC.frames; i++) pcm[i] = pcm[i * ch];
    MIC.pcm = pcm; MIC.at = 0; return true;
}
void arc__mic_test_open(void) { MIC.r = MIC.w; MIC.t = 0; MIC.last = MIC.lo = 0; MIC.hz = 0; MIC.open = MIC.fake = true; MIC.state = ARC_MIC_READY; }   /* the self-test pushes sound itself */
bool arc_mic_open(void) {
    if (MIC.open && MIC.state <= ARC_MIC_READY) return true;
    if (arc__sim_replaying()) return false;
    const char *fake = arc_arg_value("voice-mic");
    MIC.r = MIC.w; MIC.level = 0; MIC.t = 0; MIC.last = MIC.lo = 0; MIC.due = 0;
    if (fake) { MIC.fake = mic_pretend(fake); MIC.state = MIC.fake ? ARC_MIC_READY : ARC_MIC_NONE; }
    else MIC.state = arc_headless() ? ARC_MIC_NONE : arc__plat_mic(1);
    MIC.open = MIC.state == ARC_MIC_ASKING || MIC.state == ARC_MIC_READY;
    return MIC.open;
}
void arc_mic_close(void) {
    if (MIC.open && !MIC.fake) arc__plat_mic(0);
    MIC.open = MIC.fake = false; MIC.state = ARC_MIC_OFF; MIC.level = 0; MIC.r = MIC.w;
}
arc_mic_state arc_mic_status(void) {
    if (MIC.open && !MIC.fake) { MIC.state = arc__plat_mic(-1); if (MIC.state > ARC_MIC_READY) { arc__plat_mic(0); MIC.open = false; MIC.level = 0; } }
    return (arc_mic_state)MIC.state;
}
void  arc_mic_set_gain(float gain) { MIC.gain = arc_clampf(gain, 0, 16) - 1; }   /* (kept less 1: a cleared struct is 1) */
float arc_mic_level(void) { return MIC.open ? MIC.level : 0; }
int arc_mic_read(int16_t *pcm, int max) {
    unsigned w = MIC.w; ARC__BARRIER();
    if (!MIC.open || !pcm) return 0;
    if (w - MIC.r > MIC_CAP - 4800) MIC.r = w - (MIC_CAP - 4800);                 /* nobody read for long: the oldest goes (a tenth is kept free of the writer) */
    int n = 0; while (n < max && MIC.r != w) pcm[n++] = MIC.ring[MIC.r++ % MIC_CAP];
    return n;
}
void arc__mic_tick(float dt) {   /* the pretend microphone hears one tick */
    if (!MIC.open || !MIC.fake || (!MIC.pcm && MIC.hz <= 0)) return;
    float x[960]; MIC.due += (double)dt * 48000; int n = (int)MIC.due; MIC.due -= n;
    while (n > 0) {
        int k = n < 960 ? n : 960; n -= k;
        for (int i = 0; i < k; i++) {
            if (!MIC.pcm) { x[i] = 0.3f * arc_sinf((float)MIC.phase); MIC.phase += (double)(MIC.hz * ARC_TAU / 48000); if (MIC.phase > (double)ARC_TAU) MIC.phase -= (double)ARC_TAU; }
            else { int a = (int)MIC.at, b = a + 1 < MIC.frames ? a + 1 : 0; float t = (float)(MIC.at - a); x[i] = ((float)MIC.pcm[a] * (1 - t) + (float)MIC.pcm[b] * t) / 32768; MIC.at += (double)MIC.rate / 48000; if (MIC.at >= MIC.frames) MIC.at -= MIC.frames; }
        }
        arc__mic_push(x, k, 48000);
    }
}
void arc__mic_dump(arc_json *j) {
    static const char *const S[] = { "off", "asking", "ready", "denied", "none", "unsupported" };
    if (MIC.state == ARC_MIC_OFF) return;
    arc_json_obj_k(j, "mic"); arc_json_str_k(j, "state", S[arc_mic_status()]); arc_json_num_k(j, "level", arc_mic_level()); arc_json_end(j);
}
void arc__mic_shutdown(void) { arc_mic_close(); free(MIC.pcm); MIC.pcm = NULL; }

#if !defined(ARC_NO_OPUS)
/* ---- the speech codec for games ---- */
typedef struct { sp_enc enc; op_celt dec; float in[SP_N]; int bytes, lost; bool used, heard; } speech_rec;
static speech_rec *g_speech[64];
static speech_rec *speech_get(arc_speech s) { return s.id && s.id <= 64 ? g_speech[s.id - 1] : NULL; }
arc_speech arc_speech_create(int kbps) {
    arc_speech s = { 0 };
    for (int i = 0; i < 64; i++) if (!g_speech[i]) { g_speech[i] = (speech_rec *)arc__xalloc(sizeof(speech_rec)); s.id = (uint32_t)i + 1; g_speech[i]->bytes = arc_clampi(kbps, 12, 128) * 5 / 2; arc_speech_reset(s); return s; }
    arc_log("arc_speech_create: 64 at most"); return s;
}
void arc_speech_destroy(arc_speech s) { if (speech_get(s)) { free(g_speech[s.id - 1]); g_speech[s.id - 1] = NULL; } }
void arc_speech_reset(arc_speech s) { speech_rec *r = speech_get(s); if (r) { sp_enc_reset(&r->enc); op_celt_reset(&r->dec, 1); r->lost = 0; r->heard = false; } }
int arc_speech_encode(arc_speech s, const int16_t *pcm, uint8_t *out, int cap) {
    speech_rec *r = speech_get(s); if (!r || !pcm || !out || cap < r->bytes) return 0;
    for (int i = 0; i < SP_N; i++) r->in[i] = (float)pcm[i] / 32768;
    return sp_enc_frame(&r->enc, r->in, out, r->bytes) ? r->bytes : 0;
}
bool arc_speech_decode(arc_speech s, const uint8_t *data, int n, int16_t *pcm) {
    speech_rec *r = speech_get(s); if (!r || !pcm) return false;
    bool ok = data && n >= 20 && n <= 400 && op_celt_frame(&r->dec, data, n, r->in, SP_LM, 1, SP_END);
    if (ok) { r->lost = 0; r->heard = true; } else if (r->heard) sp_lost(&r->dec, r->in, r->lost++); else memset(r->in, 0, sizeof r->in);
    for (int i = 0; i < SP_N; i++) { float v = r->in[i] * 32768; pcm[i] = (int16_t)(v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v == v ? v : 0.0f); }
    return ok;
}
#endif

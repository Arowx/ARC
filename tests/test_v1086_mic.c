/* ARC 0.10.86 self-test: the speech encoder against the Opus decoder, lost frames, rates, the microphone's ring and rates. Included by test_core.c */
static float p86_x[960 * 60];
static void p86_voice(void) {   /* something like speech: a gliding buzz through two resonances, syllables, a hiss now and then */
    float ph = 0, a1 = 0, a2 = 0, b1 = 0, b2 = 0; uint32_t s = 7;
    for (int i = 0; i < 960 * 60; i++) {
        float t = (float)i / 48000, f0 = 120 + 40 * arc_sinf(t * 7), syl = arc_maxf(0, arc_sinf(t * 16)), n; ph += f0 / 48000; if (ph >= 1) ph -= 1;
        s = s * 1664525u + 1013904223u; n = (float)(int32_t)s / 2147483648.0f; float e = (ph < 0.06f ? 1.0f - ph / 0.06f : 0) + (arc_sinf(t * 3) > 0.8f ? n * 0.2f : n * 0.004f);
        float y1 = e + 1.955f * a1 - 0.9604f * a2; a2 = a1; a1 = y1; float y2 = e + 1.90f * b1 - 0.94f * b2; b2 = b1; b1 = y2; p86_x[i] = arc_clampf(syl * (y1 * 0.012f + y2 * 0.02f), -0.9f, 0.9f);
    }
}
static float p86_run(int kbps, int lose, float *peak) {   /* dB of signal over error; lose: every so many frames (0 none) */
    arc_speech e = arc_speech_create(kbps), d = arc_speech_create(kbps); int16_t in[960], out[960]; uint8_t b[320]; double sig = 0, err = 0; int n = 0; bool ok = true; *peak = 0; static float y[960 * 60];
    for (int f = 0; f < 60; f++) {
        for (int i = 0; i < 960; i++) in[i] = (int16_t)(p86_x[f * 960 + i] * 32767);
        n = arc_speech_encode(e, in, b, sizeof b); ok = ok && n == kbps * 5 / 2; bool gone = lose && f % lose == lose - 1; ok = ok && arc_speech_decode(d, gone ? NULL : b, n, out) == !gone;
        for (int i = 0; i < 960; i++) { y[f * 960 + i] = (float)out[i] / 32767; *peak = arc_maxf(*peak, fabsf(y[f * 960 + i])); }
    }
    for (int i = 0; i < 960 * 60 - 120; i++) { double q = (double)p86_x[i] - (double)y[i + 120]; sig += (double)p86_x[i] * (double)p86_x[i]; err += q * q; }   /* 2.5 ms late */
    arc_speech_destroy(e); arc_speech_destroy(d); CHECK(ok); return (float)(10 * log10(sig / (err + 1e-12)));
}
static void v1086_tick(int f) {
    if (f != 18) return;
    p86_voice(); float peak, a = p86_run(16, 0, &peak), b = p86_run(32, 0, &peak), c = p86_run(64, 0, &peak), l = p86_run(32, 10, &peak);
    CHECK(a > 5 && b > a + 2 && c > b + 3); CHECK(b > 11); CHECK(l > 2 && l < b && peak < 1.0f);
    {   /* silence, clipping, noise, NaN-free; damage is filled in, never a crash */
        arc_speech s = arc_speech_create(32); int16_t in[960], out[960]; uint8_t p[80]; uint32_t r = 3; int top = 0;
        for (int k = 0; k < 40; k++) { for (int i = 0; i < 960; i++) { r = r * 1664525u + 1013904223u; in[i] = (int16_t)(k < 10 ? 0 : k < 20 ? (i / 50 & 1 ? 32767 : -32768) : (int32_t)r >> 16); } CHECK(arc_speech_encode(s, in, p, 80) == 80 && arc_speech_decode(s, p, 80, out)); if (k < 10) for (int i = 0; i < 960; i++) top = arc_maxi(top, abs(out[i])); }
        CHECK(top <= 2); CHECK(arc_speech_encode(s, in, p, 79) == 0);
        for (int k = 0; k < 300; k++) { for (int i = 0; i < 80; i++) { r = r * 1664525u + 1013904223u; p[i] = (uint8_t)(r >> 24); } arc_speech_decode(s, p, k % 7 ? 80 : 20 + k % 50, out); }
        for (int k = 0; k < 12; k++) arc_speech_decode(s, NULL, 0, out);
        top = 0; for (int i = 0; i < 960; i++) top = arc_maxi(top, abs(out[i])); CHECK(top < 40);   /* long gone: quiet */
        arc_speech_destroy(s); CHECK(!arc_speech_decode(s, p, 80, out) && !arc_speech_encode(s, in, p, 80));
    }
    /* the microphone's side: any rate becomes 48 kHz; unread sound waits a second at most */
    CHECK(!arc_mic_open() && arc_mic_status() == ARC_MIC_NONE); int16_t v[4800]; CHECK(arc_mic_read(v, 4800) == 0);
    static const int RATE[3] = { 44100, 48000, 16000 };
    for (int k = 0; k < 3; k++) {
        arc__mic_test_open(); float x[441]; int got = 0, zero = 0, was = 0; double ph = 0;
        for (int b2 = 0; b2 < RATE[k] / 441 + 1; b2++) { for (int i = 0; i < 441; i++) { x[i] = 0.5f * arc_sinf((float)ph); ph += 600.0 * ARC_TAU / RATE[k]; if (ph > ARC_TAU) ph -= ARC_TAU; } arc__mic_push(x, 441, RATE[k]); int n = arc_mic_read(v, 4800); for (int i = 0; i < n; i++) { zero += was < 0 && v[i] >= 0; was = v[i]; } got += n; }
        CHECK(abs(got - (int)((double)(RATE[k] / 441 + 1) * 441 * 48000 / RATE[k])) < 1700 && abs(zero - got / 80) <= 2); CHECK(arc_mic_level() > 0.7f);
    }
    float x[480] = { 0 }; for (int i = 0; i < 300; i++) arc__mic_push(x, 480, 48000); int n = 0, k; while ((k = arc_mic_read(v, 4800)) > 0) n += k; CHECK(n == 43200);
    arc_mic_close(); CHECK(arc_mic_status() == ARC_MIC_OFF && arc_mic_level() == 0);
}

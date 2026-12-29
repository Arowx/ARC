/* ARC speech codec (0.10.86): mono speech at 48 kHz in frames of 20 ms, 16 to 64 kbit/s, for voice chat and voice notes. The frames are CELT
 * (the low-delay part of Opus, RFC 6716), so the decoder is arc_opus.c's; this file is the encoder, and what the decoder plays for a frame that
 * got lost. The parts that follow libopus (range coder, pulse index, forward MDCT, energy and theta coding) are under the licence at the top of
 * arc_opus.c. The bits spent are fixed (every frame of a talker is the same size): nobody can guess words from packet sizes.
 *
 *   sp_enc_frame(e, pcm[960], out, bytes)     one frame: exactly `bytes` bytes
 *   op_celt_frame(d, data, bytes, ...)        and back
 *   sp_lost(d, pcm[960])                      a frame that never came: the last pitch period goes on, fading
 *
 * Kept simple against libopus: no search over time / frequency splits (long blocks, or eight short ones at an onset), no boosts, one spread. */

#define SP_N 960
#define SP_LM 3
#define SP_HIST 1024                  /* how far back the pitch filter reaches */
#define SP_END 19                     /* bands: up to 12 kHz */

/* ---- range encoder (celt/entenc.c) ---- */
static void sp_byte(op_ec *e, unsigned v) { if (e->offs + e->end_offs >= e->storage) e->error = 1; else e->out[e->offs++] = (uint8_t)v; }
static void sp_byte_end(op_ec *e, unsigned v) { if (e->offs + e->end_offs >= e->storage) e->error = 1; else e->out[e->storage - ++e->end_offs] = (uint8_t)v; }
static void sp_carry(op_ec *e, int c) {
    if (c == 255) { e->ext++; return; }
    int carry = c >> 8;
    if (e->rem >= 0) sp_byte(e, (unsigned)(e->rem + carry));
    for (; e->ext > 0; e->ext--) sp_byte(e, (unsigned)(255 + carry) & 255u);
    e->rem = c & 255;
}
static void sp_norm(op_ec *e) {
    while (e->rng <= (1u << 23)) { sp_carry(e, (int)(e->val >> 23)); e->val = (e->val << 8) & 0x7FFFFFFFu; e->rng <<= 8; e->nbits_total += 8; }
}
static void sp_ec_init(op_ec *e, uint8_t *out, uint32_t n) { memset(e, 0, sizeof *e); e->out = out; e->storage = n; e->nbits_total = 33; e->rng = 0x80000000u; e->rem = -1; }
static void sp_put(op_ec *e, unsigned fl, unsigned fh, unsigned ft) {
    uint32_t r = e->rng / ft;
    if (fl > 0) { e->val += e->rng - r * (ft - fl); e->rng = r * (fh - fl); } else e->rng -= r * (ft - fh);
    sp_norm(e);
}
static void sp_put_bit(op_ec *e, int val, unsigned logp) {
    uint32_t s = e->rng >> logp, r = e->rng - s;
    if (val) { e->val += r; e->rng = s; } else e->rng = r;
    sp_norm(e);
}
static void sp_put_icdf(op_ec *e, int s, const uint8_t *icdf, unsigned ftb) {
    uint32_t r = e->rng >> ftb;
    if (s > 0) { e->val += e->rng - r * icdf[s - 1]; e->rng = r * (uint32_t)(icdf[s - 1] - icdf[s]); } else e->rng -= r * icdf[s];
    sp_norm(e);
}
static void sp_put_bits(op_ec *e, uint32_t v, unsigned bits) {
    uint32_t w = e->end_window; int used = e->nend_bits;
    if ((unsigned)used + bits > 32) do { sp_byte_end(e, w & 255); w >>= 8; used -= 8; } while (used >= 8);
    w |= v << used; e->end_window = w; e->nend_bits = used + (int)bits; e->nbits_total += (int)bits;
}
static void sp_put_uint(op_ec *e, uint32_t v, uint32_t ft) {
    ft--; int ftb = op_ilog(ft);
    if (ftb > 8) { ftb -= 8; sp_put(e, v >> ftb, (v >> ftb) + 1, (ft >> ftb) + 1); sp_put_bits(e, v & ((1u << ftb) - 1), (unsigned)ftb); }
    else sp_put(e, v, v + 1, ft + 1);
}
static void sp_ec_done(op_ec *e) {
    int l = 32 - op_ilog(e->rng); uint32_t msk = 0x7FFFFFFFu >> l, end = (e->val + msk) & ~msk;
    if ((end | msk) >= e->val + e->rng) { l++; msk >>= 1; end = (e->val + msk) & ~msk; }
    while (l > 0) { sp_carry(e, (int)(end >> 23)); end = (end << 8) & 0x7FFFFFFFu; l -= 8; }
    if (e->rem >= 0 || e->ext > 0) sp_carry(e, 0);
    uint32_t w = e->end_window; int used = e->nend_bits;
    while (used >= 8) { sp_byte_end(e, w & 255); w >>= 8; used -= 8; }
    if (e->error) return;
    memset(e->out + e->offs, 0, e->storage - e->offs - e->end_offs);
    if (used > 0) {
        if (e->end_offs >= e->storage) { e->error = 1; return; }
        l = -l; if (e->offs + e->end_offs >= e->storage && l < used) { w &= (1u << l) - 1; e->error = 1; }
        e->out[e->storage - e->end_offs - 1] |= (uint8_t)w;
    }
}
static void sp_laplace(op_ec *e, int *value, unsigned fs, int decay) {
    unsigned fl = 0; int val = *value;
    if (val) {
        int s = -(val < 0), i; val = (val + s) ^ s; fl = fs;
        fs = (32768u - 32u - fs) * (uint32_t)(16384 - decay) >> 15;
        for (i = 1; fs > 0 && i < val; i++) { fs *= 2; fl += fs + 2; fs = (fs * (uint32_t)decay) >> 15; }
        if (!fs) { int most = ((int)(32768 - fl) - s) >> 1, di = op_imin(val - i, most - 1); fl += (unsigned)(2 * di + 1 + s); fs = 32768 - fl < 1 ? 32768 - fl : 1; *value = (i + di + s) ^ s; }
        else { fs++; fl += fs & ~(unsigned)s; }
    }
    sp_put(e, fl, fl + fs, 32768);
}

/* ---- pulses (celt/cwrs.c, vq.c) ---- */
static void sp_put_pulses(op_ec *e, const int *y, int n, int K) {
    uint32_t u[132], i; int k = abs(y[n - 1]), j = n - 2; u[0] = 0;
    for (int q = 1; q <= K + 1; q++) u[q] = ((uint32_t)q << 1) - 1;
    i = y[n - 1] < 0; i += u[k]; k += abs(y[j]); if (y[j] < 0) i += u[k + 1];
    while (j-- > 0) { op_unext(u, (unsigned)K + 2, 0); i += u[k]; k += abs(y[j]); if (y[j] < 0) i += u[k + 1]; }
    sp_put_uint(e, i, u[k] + u[k + 1]);
}
static void sp_quant(float *X, int N, int K, int spread, int B, op_ec *e) {   /* the K pulses that point most nearly along X */
    int iy[176]; float x[176], sum = 0, xy = 0, yy = 0; int left = K;
    op_exp_rotation(X, N, 1, B, K, spread);
    for (int j = 0; j < N; j++) { x[j] = fabsf(X[j]); iy[j] = 0; sum += x[j]; }
    if (!(sum > 1e-15f)) { memset(x, 0, sizeof x); x[0] = 1; sum = 1; }
    if (K > N >> 1) { float r = ((float)K - 0.5f) / sum; for (int j = 0; j < N; j++) { iy[j] = (int)(r * x[j]); left -= iy[j]; xy += x[j] * (float)iy[j]; yy += (float)(iy[j] * iy[j]); } }
    while (left > 0) {
        int best = 0; float bn = -1, bd = 1; yy += 1;
        for (int j = 0; j < N; j++) { float a = xy + x[j], d = yy + 2 * (float)iy[j]; a *= a; if (a * bd > bn * d) { bn = a; bd = d; best = j; } }
        xy += x[best]; yy += 2 * (float)iy[best]; iy[best]++; left--;
    }
    for (int j = 0; j < N; j++) if (X[j] < 0) iy[j] = -iy[j];
    sp_put_pulses(e, iy, N, K);
}

/* ---- the bands: op_compute_theta, op_partition, op_quant_band and op_quant_all_bands seen from the other side (mono) ---- */
static float sp_len2(const float *x, int n) { float s = 0; for (int i = 0; i < n; i++) s += x[i] * x[i]; return s; }
static void sp_partition(op_band *ctx, float *X, int N, int b, int B, int LM) {
    int i = ctx->i, B0 = B; op_ec *ec = ctx->ec; const uint8_t *cache = op_cache(LM, i);
    if (LM != -1 && b > cache[cache[0]] + 12 && N > 2) {
        N >>= 1; float *Y = X + N; LM -= 1; B = (B + 1) >> 1;
        int pulse_cap = arc__op_logN[i] + LM * (1 << OP_BITRES), qn = op_compute_qn(N, b, (pulse_cap >> 1) - OP_QTHETA_OFFSET, pulse_cap, 0), theta = 0, delta;
        int32_t tell = (int32_t)op_tell_frac(ec);
        if (qn != 1) {
            theta = (int)floorf(0.5f + 16384 * 0.63662f * atan2f(sqrtf(sp_len2(Y, N)), sqrtf(sp_len2(X, N) + 1e-20f)));
            theta = (theta * qn + 8192) >> 14;
            if (B0 > 1) sp_put_uint(ec, (uint32_t)theta, (uint32_t)qn + 1);
            else {
                int half = qn >> 1, ft = (half + 1) * (half + 1), fs = theta <= half ? theta + 1 : qn + 1 - theta, fl = theta <= half ? theta * (theta + 1) >> 1 : ft - ((qn + 1 - theta) * (qn + 2 - theta) >> 1);
                sp_put(ec, (unsigned)fl, (unsigned)(fl + fs), (unsigned)ft);
            }
            theta = theta * 16384 / qn;
        }
        int qalloc = (int)((int32_t)op_tell_frac(ec) - tell); b -= qalloc;
        if (theta == 0) delta = -16384; else if (theta == 16384) delta = 16384;
        else delta = op_frac_mul16((N - 1) << 7, op_bitexact_log2tan(op_bitexact_cos(16384 - theta), op_bitexact_cos(theta)));
        if (B0 > 1 && (theta & 0x3fff)) { if (theta > 8192) delta -= delta >> (4 - LM); else delta = op_imin(0, delta + (N << OP_BITRES >> (5 - LM))); }
        int mbits = op_imax(0, op_imin(b, (b - delta) / 2)), sbits = b - mbits; ctx->remaining_bits -= qalloc;
        int32_t before = ctx->remaining_bits;
        if (mbits >= sbits) {
            sp_partition(ctx, X, N, mbits, B, LM); int spare = mbits - (int)(before - ctx->remaining_bits);
            if (spare > 3 << OP_BITRES && theta != 0) sbits += spare - (3 << OP_BITRES);
            sp_partition(ctx, Y, N, sbits, B, LM);
        } else {
            sp_partition(ctx, Y, N, sbits, B, LM); int spare = sbits - (int)(before - ctx->remaining_bits);
            if (spare > 3 << OP_BITRES && theta != 16384) mbits += spare - (3 << OP_BITRES);
            sp_partition(ctx, X, N, mbits, B, LM);
        }
        return;
    }
    int q = op_bits2pulses(i, LM, b), cost = op_pulses2bits(i, LM, q); ctx->remaining_bits -= cost;
    while (ctx->remaining_bits < 0 && q > 0) { ctx->remaining_bits += cost; q--; cost = op_pulses2bits(i, LM, q); ctx->remaining_bits -= cost; }
    if (q) sp_quant(X, N, op_get_pulses(q), ctx->spread, B, ec);
}
static void sp_all_bands(float *X_, const int *pulses, int B, int spread, int32_t total_bits, int32_t balance, op_ec *ec, int coded) {
    op_band ctx; memset(&ctx, 0, sizeof ctx); ctx.ec = ec; ctx.spread = spread;
    for (int i = 0; i < SP_END; i++) {
        float *X = X_ + 8 * op_E(i); int N = 8 * (op_E(i + 1) - op_E(i)), b = 0; int32_t tell = (int32_t)op_tell_frac(ec), left;
        ctx.i = i; if (i) balance -= tell;
        ctx.remaining_bits = left = total_bits - tell - 1;
        if (i <= coded - 1) { int32_t want = pulses[i] + balance / op_imin(3, coded - i); b = op_imax(0, op_imin(16383, (int)(left + 1 < want ? left + 1 : want))); }
        if (B > 1) op_deinterleave(X, N / B, B, 0);
        sp_partition(&ctx, X, N, b, B, SP_LM);
        balance += pulses[i] + tell;
    }
}

/* ---- the forward MDCT (celt/mdct.c): N2 + 120 samples in, N2 coefficients out, stride apart ---- */
static void sp_mdct(const float *in, float *out, int shift, int stride) {
    int N = 1920; const float *trig = arc__op_mdct_tw; for (int i = 0; i < shift; i++) { N >>= 1; trig += N; }
    int N2 = N >> 1, N4 = N >> 2, q = (OP_OVERLAP + 3) >> 2, i = 0; const op_fft *st = &op_ffts[shift]; float f[960]; op_cpx c[480]; float *yp = f;
    const float *xp1 = in + (OP_OVERLAP >> 1), *xp2 = in + N2 - 1 + (OP_OVERLAP >> 1), *wp1 = arc__op_window + (OP_OVERLAP >> 1), *wp2 = wp1 - 1;
    for (; i < q; i++) { *yp++ = *wp2 * xp1[N2] + *wp1 * *xp2; *yp++ = *wp1 * *xp1 - *wp2 * xp2[-N2]; xp1 += 2; xp2 -= 2; wp1 += 2; wp2 -= 2; }
    wp1 = arc__op_window; wp2 = arc__op_window + OP_OVERLAP - 1;
    for (; i < N4 - q; i++) { *yp++ = *xp2; *yp++ = *xp1; xp1 += 2; xp2 -= 2; }
    for (; i < N4; i++) { *yp++ = -*wp1 * xp1[-N2] + *wp2 * *xp2; *yp++ = *wp2 * *xp1 + *wp1 * xp2[N2]; xp1 += 2; xp2 -= 2; wp1 += 2; wp2 -= 2; }
    float scale = 1.0f / (float)N4;
    for (i = 0; i < N4; i++) { float t0 = trig[2 * i + 1], t1 = trig[2 * i], re = f[2 * i], im = f[2 * i + 1]; op_cpx v = { (re * t0 - im * t1) * scale, (im * t0 + re * t1) * scale }; c[st->bitrev[i]] = v; }
    op_fft_impl(st, c);
    for (i = 0; i < N4; i++) { float t0 = trig[2 * i + 1], t1 = trig[2 * i]; out[stride * 2 * i] = c[i].i * t1 - c[i].r * t0; out[stride * (N2 - 1 - 2 * i)] = c[i].r * t1 + c[i].i * t0; }
}

/* ---- the encoder ---- */
typedef struct {
    float pre_mem, in_mem[OP_OVERLAP], hist[SP_HIST], oldE[OP_NB]; float gain; int period, coded; bool started, was_short;
    float in[OP_OVERLAP + SP_N], pre[SP_HIST + SP_N], X[SP_N];   /* scratch */
} sp_enc;
static void sp_enc_reset(sp_enc *e) { memset(e, 0, sizeof *e); e->period = 15; }

/* the period of a voice (in samples, 15 to 1022) and how well the signal repeats with it (0..1) */
static float sp_corr(const float *x, int n, int T, float xx) { float xy = 0, yy = 1; for (int i = 0; i < n; i++) { xy += x[i] * x[i - T]; yy += x[i - T] * x[i - T]; } return xy > 0 ? xy / sqrtf(yy * xx) : 0; }
static int sp_pitch(const float *x, int n, float *gain) {   /* x[-1024 ..] is there */
    float d[(SP_HIST + SP_N) / 4]; int H = SP_HIST / 4, m = n / 4, best = 0; float top = 0, xx = 1;
    for (int i = 0; i < H + m; i++) { const float *s = x - SP_HIST + 4 * i; d[i] = s[0] + s[1] + s[2] + s[3]; }
    for (int i = 0; i < m; i++) xx += d[H + i] * d[H + i];
    float c[256]; for (int T = 20; T < 255; T++) { c[T] = sp_corr(d + H, m, T, xx); if (c[T] > top) { top = c[T]; best = T; } }
    *gain = 0; if (!best || top < 0.25f) return 0;
    for (int k = 4; k >= 2; k--) { int T = (best + k / 2) / k, at = 0; float v = 0; for (int j = T - 1; j <= T + 1; j++) if (j >= 20 && c[j] > v) { v = c[j]; at = j; } if (v > 0.85f * top) { best = at; break; } }   /* not two periods for one */
    xx = 1; for (int i = 0; i < n; i++) xx += x[i] * x[i];
    int T0 = best * 4; top = -1; for (int T = T0 - 5; T <= T0 + 5; T++) { if (T < 15 || T > 1022) continue; float v = sp_corr(x, n, T, xx); if (v > top) { top = v; best = T; } }
    *gain = arc_clampf(top, 0, 1); return best;
}
static bool sp_onset(const float *x) {   /* does it get loud suddenly within the frame? (x: the 120 samples before it, too) */
    float was = 1e9f; for (int b = 0; b < 9; b++) { float s = sp_len2(x + 120 * b, 120) + 120 * 400.0f; if (b && s > 14 * was) return true; was = b ? was * 0.6f + s * 0.4f : s; }
    return false;
}
/* one frame of 960 samples (-1..1) into exactly n bytes (20 .. 400); false: did not fit (never expected) */
static bool sp_enc_frame(sp_enc *e, const float *pcm, uint8_t *out, int n) {
    static const uint8_t tapset_icdf[3] = { 2, 1, 0 }, spread_icdf[4] = { 25, 23, 2, 0 }, trim_icdf[11] = { 126, 124, 119, 109, 87, 41, 19, 9, 4, 2, 0 };
    int cap[OP_NB], offsets[OP_NB] = { 0 }, fine[OP_NB], pulses[OP_NB], prio[OP_NB]; float err[OP_NB], logE[OP_NB], loud = 0; op_ec enc, *ec = &enc; int32_t total = n * 8;
    memcpy(e->pre, e->hist, sizeof e->hist); float *x = e->pre + SP_HIST;
    for (int i = 0; i < SP_N; i++) { float v = arc_clampf(pcm[i], -1, 1) * 32768.0f; if (!(v == v)) v = 0; x[i] = v - e->pre_mem; e->pre_mem = 0.85000610f * v; loud = arc_maxf(loud, fabsf(v)); }
    /* the pitch filter takes out what repeats; the decoder's post-filter puts it back */
    float g = 0, corr = 0; int T = 15, qg = 0, P = loud > 60 ? sp_pitch(x, SP_N, &corr) : 0;
    if (P && corr > (e->gain > 0 ? 0.3f : 0.45f)) { qg = arc_clampi((int)floorf(0.5f + 0.7f * corr * 32 / 3) - 1, 0, 7); g = 0.09375f * (float)(qg + 1); T = P; }
    memcpy(e->in, e->in_mem, sizeof e->in_mem);
    op_comb_filter(e->in + OP_OVERLAP, x, e->period, T, SP_N, -e->gain, -g, 0, 0, OP_OVERLAP);
    bool brief = sp_onset(x - 120); int B = brief ? 8 : 1;
    for (int b = 0; b < B; b++) sp_mdct(e->in + b * 120, e->X + b, brief ? 3 : 0, B);
    memcpy(e->in_mem, e->in + SP_N, sizeof e->in_mem); memcpy(e->hist, e->pre + SP_N, sizeof e->hist); e->period = T; e->gain = g;
    for (int i = 0; i < OP_NB; i++) {   /* each band: its loudness, and its shape at length 1 */
        float *X = e->X + 8 * op_E(i); int N = 8 * (op_E(i + 1) - op_E(i)); float amp = sqrtf(1e-27f + sp_len2(X, N)); for (int j = 0; j < N; j++) X[j] /= amp;
        logE[i] = log2f(amp) - arc__op_eMeans[i];
    }
    sp_ec_init(ec, out, (uint32_t)n); ec->keep_prev = e->coded; ec->keep_max = SP_END;
    sp_put_bit(ec, 0, 15);                                       /* not silence */
    sp_put_bit(ec, g > 0, 1);
    if (g > 0) { int p = T + 1, oct = op_ilog((uint32_t)p) - 5; sp_put_uint(ec, (uint32_t)oct, 6); sp_put_bits(ec, (uint32_t)(p - (16 << oct)), 4 + (unsigned)oct); sp_put_bits(ec, (uint32_t)qg, 3); sp_put_icdf(ec, 0, tapset_icdf, 2); }
    sp_put_bit(ec, brief, 3);
    int intra = !e->started; sp_put_bit(ec, intra, 3); e->started = true;
    {   /* loudness of the bands, in steps of 6 dB */
        const uint8_t *prob = arc__op_e_prob + (SP_LM * 2 + intra) * 42; float prev = 0, coef = intra ? 0 : 0.5f, beta = intra ? 4915 / 32768.f : 6554 / 32768.f; static const uint8_t small_icdf[3] = { 2, 1, 0 };
        for (int i = 0; i < SP_END; i++) {
            float old = arc_maxf(e->oldE[i], -9), f = logE[i] - coef * old - prev, floor_ = arc_maxf(e->oldE[i], -28) - 16; int qi = (int)floorf(0.5f + f), tell = op_tell(ec), left = total - tell - 3 * (SP_END - i), pi = 2 * i;
            if (qi < 0 && logE[i] < floor_) { qi += (int)(floor_ - logE[i]); if (qi > 0) qi = 0; }
            if (i && left < 30) { if (left < 24) qi = op_imin(1, qi); if (left < 16) qi = op_imax(-1, qi); }
            if (total - tell >= 15) sp_laplace(ec, &qi, (unsigned)prob[pi] << 7, prob[pi + 1] << 6);
            else if (total - tell >= 2) { qi = arc_clampi(qi, -1, 1); sp_put_icdf(ec, 2 * qi ^ -(qi < 0), small_icdf, 2); }
            else if (total - tell >= 1) { qi = op_imin(0, qi); sp_put_bit(ec, -qi, 1); } else qi = -1;
            err[i] = f - (float)qi; e->oldE[i] = coef * old + prev + (float)qi; prev += (float)qi - beta * (float)qi;
        }
    }
    {   /* time or frequency resolution: long blocks as they are; short ones kept short */
        int logp = brief ? 2 : 4, curr = 0; int32_t budget = total, tell = op_tell(ec); int rsv = tell + logp + 1 <= budget; budget -= rsv;
        for (int i = 0; i < SP_END; i++) { if (tell + logp <= budget) { sp_put_bit(ec, curr ^ (int)brief, (unsigned)logp); curr = brief; tell = op_tell(ec); } logp = brief ? 4 : 5; }
        if (rsv && brief) sp_put_bit(ec, 0, 1);                  /* (the table differs between the two only for short blocks) */
    }
    int spread = 2; if (op_tell(ec) + 4 <= total) sp_put_icdf(ec, spread, spread_icdf, 5);
    for (int i = 0; i < OP_NB; i++) { int N = (op_E(i + 1) - op_E(i)) << SP_LM; cap[i] = (arc__op_cache_caps[OP_NB * 2 * SP_LM + i] + 64) * N >> 2; }
    int32_t t8 = total << OP_BITRES, tell = (int32_t)op_tell_frac(ec);
    for (int i = 0; i < SP_END; i++) if (tell + (6 << OP_BITRES) < t8) { sp_put_bit(ec, 0, 6); tell = (int32_t)op_tell_frac(ec); }   /* no boosts */
    int trim = 5; if (tell + (6 << OP_BITRES) <= t8) sp_put_icdf(ec, trim, trim_icdf, 7);
    int32_t bits = t8 - (int32_t)op_tell_frac(ec) - 1, balance; int rsv = brief && bits >= 5 << OP_BITRES ? 1 << OP_BITRES : 0, inten = 0, dual = 0; bits -= rsv;
    e->coded = op_compute_allocation(0, SP_END, offsets, cap, trim, &inten, &dual, bits, &balance, pulses, fine, prio, 1, SP_LM, ec);
    for (int i = 0; i < SP_END; i++) {                           /* loudness, finer */
        if (fine[i] <= 0 || op_tell(ec) + fine[i] > total) continue;
        int frac = 1 << fine[i], q = arc_clampi((int)floorf((err[i] + 0.5f) * (float)frac), 0, frac - 1); sp_put_bits(ec, (uint32_t)q, (unsigned)fine[i]);
        float off = ((float)q + 0.5f) / (float)frac - 0.5f; e->oldE[i] += off; err[i] -= off;
    }
    sp_all_bands(e->X, pulses, B, spread, (total << OP_BITRES) - rsv, balance, ec, e->coded);
    if (rsv) sp_put_bits(ec, !e->was_short, 1);
    int left = total - op_tell(ec);
    for (int pr = 0; pr < 2; pr++) for (int i = 0; i < SP_END && left >= 1; i++) {
        if (fine[i] >= OP_FINE_MAX || prio[i] != pr) continue;
        int q = err[i] >= 0; sp_put_bits(ec, (uint32_t)q, 1); float off = ((float)q - 0.5f) / (float)(1 << (fine[i] + 1)); e->oldE[i] += off; err[i] -= off; left--;
    }
    e->was_short = brief; sp_ec_done(ec);
    return !ec->error;
}

/* ---- a frame that never came ---- */
static void sp_lost(op_celt *st, float *pcm, int run) {   /* run: how many before it were lost too */
    float *m = st->mem[0], g = 0, *at = m + OP_BUF - SP_N; int T = run < 5 ? sp_pitch(m + OP_BUF - 480, 480, &g) : 0;
    memmove(m, m + SP_N, sizeof(float) * (OP_BUF - SP_N));  /* `at`: where the lost frame goes; before it, what was played */
    if (!T) { T = 480; g = 0; }
    float keep = run == 0 ? 1.0f : 0.75f, vol = keep, tail[OP_OVERLAP], fall = run >= 4 ? 0 : g > 0.5f ? 0.85f : 0.45f;
    for (int i = 0; i < SP_N; i++) { vol = keep * (1 + (fall - 1) * (float)i / SP_N); at[i] = at[i - T] * vol; }
    for (int i = 0; i < OP_OVERLAP; i++) tail[i] = at[SP_N + i - T] * vol;
    for (int i = 0; i < OP_OVERLAP / 2; i++) {             /* folded as the MDCT would have left it, so the next frame joins on */
        at[SP_N + i] = arc__op_window[i] * tail[OP_OVERLAP - 1 - i] + arc__op_window[OP_OVERLAP - 1 - i] * tail[i];
    }
    st->pf_gain = st->pf_gain_old = 0;
    float s = st->preemph_mem[0]; for (int j = 0; j < SP_N; j++) { float t = at[j] + 1e-30f + s; s = 0.85000610f * t; pcm[j] = t * (1.0f / 32768.f); } st->preemph_mem[0] = s;
}

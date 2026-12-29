/* ARC Opus decoder (0.10.24): Ogg Opus files whose packets are CELT (the music part of Opus, RFC 6716), the format
 * tools/audio_convert.py --opus writes (libopus with application "restricted low delay": CELT only). SILK and hybrid
 * packets (speech modes) are refused, as are multistream files. A plain-C port of the float CELT decoder of libopus:
 *
 *   Copyright 2001-2023 Xiph.Org, Skype Limited, Octasic, Jean-Marc Valin, Timothy B. Terriberry, CSIRO,
 *   Gregory Maxwell, Mark Borgerding, Erik de Castro Lopo. Redistribution and use in source and binary forms, with or
 *   without modification, are permitted provided that the following conditions are met: redistributions of source
 *   code must retain this notice, this list of conditions and the following disclaimer; redistributions in binary form
 *   must reproduce it in the documentation; neither the name of Internet Society, IETF or IETF Trust, nor the names of
 *   specific contributors, may be used to endorse or promote products derived from this software without specific
 *   prior written permission. THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
 *   EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED (the full BSD licence text: https://opus-codec.org/license/).
 *
 *   arc__opus_open(data, n, &info)      -> decoder (channels, pre-skip, length from the last page's granule position)
 *   arc__opus_read(dec, pcm, frames)    -> interleaved float frames (48 kHz), 0 at the end, -1 on damage
 *   arc__opus_seek_start / arc__opus_free, and arc__opus_decode_all for whole sounds.
 * Output matches libopus (as ffmpeg decodes) to about 1e-6; tests/opus_test.py checks it. */

#include "arc_opus_tables.h"

#define OP_NB 21          /* bands */
#define OP_OVERLAP 120
#define OP_SHORT 120      /* short MDCT size */
#define OP_MAXLM 3
#define OP_BITRES 3
#define OP_BUF 2048       /* decoder history (the post-filter reaches 1024 + 2 back) */
#define OP_FINE_MAX 8
#define OP_QTHETA_OFFSET 4
#define OP_QTHETA_OFFSET_TWOPHASE 16
#define OP_FINE_OFFSET 21
#define OP_PI 3.1415926535897931

static int op_imin(int a, int b) { return a < b ? a : b; }
static int op_imax(int a, int b) { return a > b ? a : b; }
static int op_ilog(uint32_t v) { int r = 0; while (v) { r++; v >>= 1; } return r; }

/* ---- range decoder (celt/entdec.c, entcode.c) ---- */
typedef struct { const uint8_t *buf; uint32_t storage, end_offs, end_window, offs, rng, val, ext; int nend_bits, nbits_total, rem, error; uint8_t *out; int keep_prev, keep_max; } op_ec;   /* out: not NULL while encoding (arc_speech.c) */
static int op_byte(op_ec *d) { return d->offs < d->storage ? d->buf[d->offs++] : 0; }
static int op_byte_end(op_ec *d) { return d->end_offs < d->storage ? d->buf[d->storage - ++d->end_offs] : 0; }
static void op_norm(op_ec *d) {
    while (d->rng <= (1u << 23)) {   /* EC_CODE_BOT */
        d->nbits_total += 8; d->rng <<= 8;
        int sym = d->rem; d->rem = op_byte(d);
        sym = (sym << 8 | d->rem) >> 1;   /* EC_SYM_BITS - EC_CODE_EXTRA = 8 - 7 */
        d->val = ((d->val << 8) + (255u & ~(uint32_t)sym)) & (0x80000000u - 1);
    }
}
static void op_ec_init(op_ec *d, const uint8_t *buf, uint32_t n) {
    d->out = NULL; d->buf = buf; d->storage = n; d->end_offs = 0; d->end_window = 0; d->nend_bits = 0;
    d->nbits_total = 32 + 1 - ((32 - 7) / 8) * 8; d->offs = 0; d->rng = 1u << 7;
    d->rem = op_byte(d); d->val = d->rng - 1 - (uint32_t)(d->rem >> 1); d->error = 0;
    op_norm(d);
}
static unsigned op_decode(op_ec *d, unsigned ft) { d->ext = d->rng / ft; unsigned s = d->val / d->ext; return ft - (s + 1 < ft ? s + 1 : ft); }
static unsigned op_decode_bin(op_ec *d, unsigned bits) { d->ext = d->rng >> bits; unsigned s = d->val / d->ext; return (1u << bits) - (s + 1 < (1u << bits) ? s + 1 : (1u << bits)); }
static void op_update(op_ec *d, unsigned fl, unsigned fh, unsigned ft) {
    uint32_t s = d->ext * (ft - fh); d->val -= s; d->rng = fl > 0 ? d->ext * (fh - fl) : d->rng - s; op_norm(d);
}
static int op_bit_logp(op_ec *d, unsigned logp) {
    uint32_t r = d->rng, v = d->val, s = r >> logp; int ret = v < s;
    if (!ret) d->val = v - s;
    d->rng = ret ? s : r - s; op_norm(d); return ret;
}
static int op_icdf(op_ec *d, const uint8_t *icdf, unsigned ftb) {
    uint32_t s = d->rng, v = d->val, r = s >> ftb, t; int ret = -1;
    do { t = s; s = r * icdf[++ret]; } while (v < s);
    d->val = v - s; d->rng = t - s; op_norm(d); return ret;
}
static uint32_t op_bits(op_ec *d, unsigned bits) {
    uint32_t w = d->end_window; int av = d->nend_bits;
    if ((unsigned)av < bits) { do { w |= (uint32_t)op_byte_end(d) << av; av += 8; } while (av <= 32 - 8); }
    uint32_t ret = w & (((uint32_t)1 << bits) - 1u);
    w >>= bits; av -= (int)bits; d->end_window = w; d->nend_bits = av; d->nbits_total += (int)bits;
    return ret;
}
static uint32_t op_uint(op_ec *d, uint32_t ft) {
    ft--; int ftb = op_ilog(ft);
    if (ftb > 8) {
        ftb -= 8; unsigned f = (unsigned)(ft >> ftb) + 1, s = op_decode(d, f);
        op_update(d, s, s + 1, f);
        uint32_t t = (uint32_t)s << ftb | op_bits(d, (unsigned)ftb);
        if (t <= ft) return t;
        d->error = 1; return ft;
    }
    ft++; unsigned s = op_decode(d, (unsigned)ft); op_update(d, s, s + 1, (unsigned)ft); return s;
}
static int op_tell(const op_ec *d) { return d->nbits_total - op_ilog(d->rng); }
static uint32_t op_tell_frac(const op_ec *d) {
    uint32_t nbits = (uint32_t)d->nbits_total << OP_BITRES; int l = op_ilog(d->rng); uint32_t r = d->rng >> (l - 16);
    for (int i = OP_BITRES; i-- > 0; ) { r = r * r >> 15; int b = (int)(r >> 16); l = l << 1 | b; r >>= b; }
    return nbits - (uint32_t)l;
}
static int op_laplace(op_ec *d, unsigned fs, int decay) {
    int val = 0; unsigned fl = 0, fm = op_decode_bin(d, 15);
    if (fm >= fs) {
        val++; fl = fs;
        fs = ((32768u - 2u * 16u - fs) * (uint32_t)(16384 - decay) >> 15) + 1;
        while (fs > 1 && fm >= fl + 2 * fs) { fs *= 2; fl += fs; fs = ((fs - 2) * (uint32_t)decay) >> 15; fs += 1; val++; }
        if (fs <= 1) { int di = (int)((fm - fl) >> 1); val += di; fl += 2 * (unsigned)di; }
        if (fm < fl + fs) val = -val; else fl += fs;
    }
    op_update(d, fl, fl + fs < 32768 ? fl + fs : 32768, 32768);
    return val;
}

/* ---- small exact helpers (celt/bands.c, mathops.c) ---- */
static int op_frac_mul16(int a, int b) { return (16384 + (int32_t)(int16_t)a * (int16_t)b) >> 15; }
static int op_bitexact_cos(int x) {
    int32_t tmp = (4096 + (int32_t)x * x) >> 13; int x2 = (int)tmp;
    x2 = (32767 - x2) + op_frac_mul16(x2, (-7651 + op_frac_mul16(x2, (8277 + op_frac_mul16(-626, x2)))));
    return 1 + x2;
}
static int op_bitexact_log2tan(int isin, int icos) {
    int lc = op_ilog((uint32_t)icos), ls = op_ilog((uint32_t)isin);
    icos <<= 15 - lc; isin <<= 15 - ls;
    return (ls - lc) * (1 << 11) + op_frac_mul16(isin, op_frac_mul16(isin, -2597) + 7932) - op_frac_mul16(icos, op_frac_mul16(icos, -2597) + 7932);
}
static unsigned op_isqrt32(uint32_t v) {
    unsigned g = 0; int bshift = (op_ilog(v) - 1) >> 1; unsigned b = 1u << bshift;
    do { uint32_t t = (((uint32_t)g << 1) + b) << bshift; if (t <= v) { g += b; v -= t; } b >>= 1; bshift--; } while (bshift >= 0);
    return g;
}
static uint32_t op_lcg(uint32_t s) { return 1664525u * s + 1013904223u; }
static int op_get_pulses(int i) { return i < 8 ? i : (8 + (i & 7)) << ((i >> 3) - 1); }

/* ---- pulse vectors (celt/cwrs.c, the small-footprint form) ---- */
static void op_uprev(uint32_t *u, unsigned n, uint32_t u0) {
    unsigned j = 1; uint32_t u1;
    do { u1 = u[j] - u[j - 1] - u0; u[j - 1] = u0; u0 = u1; } while (++j < n);
    u[j - 1] = u0;
}
static void op_unext(uint32_t *u, unsigned len, uint32_t u0) {
    unsigned j = 1; uint32_t u1;
    do { u1 = u[j] + u[j - 1] + u0; u[j - 1] = u0; u0 = u1; } while (++j < len);
    u[j - 1] = u0;
}
static float op_decode_pulses(int *y, int n, int k, op_ec *d) {
    uint32_t u[132]; unsigned len = (unsigned)k + 2;
    u[0] = 0; u[1] = 1;
    for (unsigned q = 2; q < len; q++) u[q] = (q << 1) - 1;
    for (int q = 2; q < n; q++) op_unext(u + 1, (unsigned)k + 1, 1);
    uint32_t i = op_uint(d, u[k] + u[k + 1]);
    float yy = 0; int j = 0;
    do {
        uint32_t p = u[k + 1]; int s = -(i >= p), yj; i -= p & (uint32_t)s;
        yj = k; p = u[k];
        while (p > i) p = u[--k];
        i -= p; yj -= k;
        int val = (yj + s) ^ s; y[j] = val; yy += (float)(val * val);
        op_uprev(u, (unsigned)k + 2, 0);
    } while (++j < n);
    return yy;
}

/* ---- vector quantisation (celt/vq.c) ---- */
static void op_rot1(float *X, int len, int stride, float c, float s) {
    float *x = X, ms = -s;
    for (int i = 0; i < len - stride; i++) { float x1 = x[0], x2 = x[stride]; x[stride] = c * x2 + s * x1; *x++ = c * x1 + ms * x2; }
    x = &X[len - 2 * stride - 1];
    for (int i = len - 2 * stride - 1; i >= 0; i--) { float x1 = x[0], x2 = x[stride]; x[stride] = c * x2 + s * x1; *x-- = c * x1 + ms * x2; }
}
static void op_exp_rotation(float *X, int len, int dir, int stride, int K, int spread) {
    static const int factors[3] = { 15, 10, 5 };
    if (2 * K >= len || spread == 0) return;
    int factor = factors[spread - 1], stride2 = 0;
    float gain = (float)len / (float)(len + factor * K), theta = .5f * (gain * gain);
    float c = (float)cos((.5f * OP_PI) * theta), s = (float)cos((.5f * OP_PI) * (1.0f - theta));
    if (len >= 8 * stride) { stride2 = 1; while ((stride2 * stride2 + stride2) * stride + (stride >> 2) < len) stride2++; }
    len /= stride;
    for (int i = 0; i < stride; i++) {
        if (dir < 0) { if (stride2) op_rot1(X + i * len, len, stride2, s, c); op_rot1(X + i * len, len, 1, c, s); }
        else { op_rot1(X + i * len, len, 1, c, -s); if (stride2) op_rot1(X + i * len, len, stride2, s, -c); }
    }
}
static void op_renormalise(float *X, int N, float gain) {
    float E = 1e-15f; for (int i = 0; i < N; i++) E += X[i] * X[i];
    float g = (1.f / (float)sqrt(E)) * gain;
    for (int i = 0; i < N; i++) X[i] *= g;
}
static unsigned op_alg_unquant(float *X, int N, int K, int spread, int B, op_ec *d, float gain) {
    int iy[176];
    float Ryy = op_decode_pulses(iy, N, K, d), g = (1.f / (float)sqrt(Ryy)) * gain;
    for (int i = 0; i < N; i++) X[i] = (float)iy[i] * g;
    op_exp_rotation(X, N, -1, B, K, spread);
    if (B <= 1) return 1;
    int N0 = N / B; unsigned cm = 0;
    for (int i = 0; i < B; i++) { unsigned t = 0; for (int j = 0; j < N0; j++) t |= (unsigned)iy[i * N0 + j]; cm |= (unsigned)(t != 0) << i; }
    return cm;
}

/* ---- the fixed mode (48 kHz, 20 ms) ---- */
static int op_E(int i) { return arc__op_eBands[i]; }
static const uint8_t *op_cache(int LM, int band) { return arc__op_cache_bits + arc__op_cache_index[(LM + 1) * OP_NB + band]; }
static int op_bits2pulses(int band, int LM, int bits) {
    const uint8_t *cache = op_cache(LM, band); int lo = 0, hi = cache[0]; bits--;
    for (int i = 0; i < 6; i++) { int mid = (lo + hi + 1) >> 1; if ((int)cache[mid] >= bits) hi = mid; else lo = mid; }
    return bits - (lo == 0 ? -1 : (int)cache[lo]) <= (int)cache[hi] - bits ? lo : hi;
}
static int op_pulses2bits(int band, int LM, int pulses) { const uint8_t *cache = op_cache(LM, band); return pulses == 0 ? 0 : cache[pulses] + 1; }

/* ---- bands (celt/bands.c) ---- */
typedef struct { op_ec *ec; int i, intensity, spread, tf_change, avoid_split_noise; int32_t remaining_bits; uint32_t seed; } op_band;

static const int op_ordery[] = { 1, 0, 3, 0, 2, 1, 7, 0, 4, 3, 6, 1, 5, 2, 15, 0, 8, 7, 12, 3, 11, 4, 14, 1, 9, 6, 13, 2, 10, 5 };
static void op_deinterleave(float *X, int N0, int stride, int hadamard) {
    float tmp[176]; int N = N0 * stride;
    if (hadamard) { const int *o = op_ordery + stride - 2; for (int i = 0; i < stride; i++) for (int j = 0; j < N0; j++) tmp[o[i] * N0 + j] = X[j * stride + i]; }
    else for (int i = 0; i < stride; i++) for (int j = 0; j < N0; j++) tmp[i * N0 + j] = X[j * stride + i];
    memcpy(X, tmp, sizeof(float) * (size_t)N);
}
static void op_interleave(float *X, int N0, int stride, int hadamard) {
    float tmp[176]; int N = N0 * stride;
    if (hadamard) { const int *o = op_ordery + stride - 2; for (int i = 0; i < stride; i++) for (int j = 0; j < N0; j++) tmp[j * stride + i] = X[o[i] * N0 + j]; }
    else for (int i = 0; i < stride; i++) for (int j = 0; j < N0; j++) tmp[j * stride + i] = X[i * N0 + j];
    memcpy(X, tmp, sizeof(float) * (size_t)N);
}
static void op_haar1(float *X, int N0, int stride) {
    N0 >>= 1;
    for (int i = 0; i < stride; i++) for (int j = 0; j < N0; j++) {
        float t1 = .70710678f * X[stride * 2 * j + i], t2 = .70710678f * X[stride * (2 * j + 1) + i];
        X[stride * 2 * j + i] = t1 + t2; X[stride * (2 * j + 1) + i] = t1 - t2;
    }
}
static int op_compute_qn(int N, int b, int offset, int pulse_cap, int stereo) {
    static const int16_t exp2_table8[8] = { 16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048 };
    int N2 = 2 * N - 1, qn, qb;
    if (stereo && N == 2) N2--;
    qb = (b + N2 * offset) / N2;
    qb = op_imin(b - pulse_cap - (4 << OP_BITRES), qb);
    qb = op_imin(8 << OP_BITRES, qb);
    if (qb < (1 << OP_BITRES >> 1)) qn = 1;
    else { qn = exp2_table8[qb & 0x7] >> (14 - (qb >> OP_BITRES)); qn = (qn + 1) >> 1 << 1; }
    return qn;
}
typedef struct { int inv, imid, iside, delta, itheta, qalloc; } op_split;
static void op_compute_theta(op_band *ctx, op_split *sc, int N, int *b, int B, int B0, int LM, int stereo, int *fill) {
    op_ec *ec = ctx->ec; int i = ctx->i, itheta = 0, inv = 0, imid, iside, delta;
    int pulse_cap = arc__op_logN[i] + LM * (1 << OP_BITRES);
    int offset = (pulse_cap >> 1) - (stereo && N == 2 ? OP_QTHETA_OFFSET_TWOPHASE : OP_QTHETA_OFFSET);
    int qn = op_compute_qn(N, *b, offset, pulse_cap, stereo);
    if (stereo && i >= ctx->intensity) qn = 1;
    int32_t tell = (int32_t)op_tell_frac(ec);
    if (qn != 1) {
        if (stereo && N > 2) {
            int p0 = 3, x0 = qn / 2, ft = p0 * (x0 + 1) + x0, x;
            int fs = (int)op_decode(ec, (unsigned)ft);
            x = fs < (x0 + 1) * p0 ? fs / p0 : x0 + 1 + (fs - (x0 + 1) * p0);
            op_update(ec, (unsigned)(x <= x0 ? p0 * x : (x - 1 - x0) + (x0 + 1) * p0), (unsigned)(x <= x0 ? p0 * (x + 1) : (x - x0) + (x0 + 1) * p0), (unsigned)ft);
            itheta = x;
        } else if (B0 > 1 || stereo) {
            itheta = (int)op_uint(ec, (uint32_t)qn + 1);
        } else {
            int fs = 1, fl = 0, ft = ((qn >> 1) + 1) * ((qn >> 1) + 1), fm = (int)op_decode(ec, (unsigned)ft);
            if (fm < ((qn >> 1) * ((qn >> 1) + 1) >> 1)) { itheta = ((int)op_isqrt32(8 * (uint32_t)fm + 1) - 1) >> 1; fs = itheta + 1; fl = itheta * (itheta + 1) >> 1; }
            else { itheta = (2 * (qn + 1) - (int)op_isqrt32(8 * (uint32_t)(ft - fm - 1) + 1)) >> 1; fs = qn + 1 - itheta; fl = ft - ((qn + 1 - itheta) * (qn + 2 - itheta) >> 1); }
            op_update(ec, (unsigned)fl, (unsigned)(fl + fs), (unsigned)ft);
        }
        itheta = (int)(((int32_t)itheta * 16384) / qn);
    } else if (stereo) {
        if (*b > 2 << OP_BITRES && ctx->remaining_bits > 2 << OP_BITRES) inv = op_bit_logp(ec, 2);
        itheta = 0;
    }
    int qalloc = (int)((int32_t)op_tell_frac(ec) - tell);
    *b -= qalloc;
    if (itheta == 0) { imid = 32767; iside = 0; *fill &= (1 << B) - 1; delta = -16384; }
    else if (itheta == 16384) { imid = 0; iside = 32767; *fill &= ((1 << B) - 1) << B; delta = 16384; }
    else { imid = op_bitexact_cos(itheta); iside = op_bitexact_cos(16384 - itheta); delta = op_frac_mul16((N - 1) << 7, op_bitexact_log2tan(iside, imid)); }
    sc->inv = inv; sc->imid = imid; sc->iside = iside; sc->delta = delta; sc->itheta = itheta; sc->qalloc = qalloc;
}
static unsigned op_band_n1(op_band *ctx, float *X, float *Y, float *lowband_out) {
    float *x = X; int stereo = Y != NULL, c = 0;
    do {
        int sign = 0;
        if (ctx->remaining_bits >= 1 << OP_BITRES) { sign = (int)op_bits(ctx->ec, 1); ctx->remaining_bits -= 1 << OP_BITRES; }
        x[0] = sign ? -1.f : 1.f;
        x = Y;
    } while (++c < 1 + stereo);
    if (lowband_out) lowband_out[0] = X[0];
    return 1;
}
static unsigned op_partition(op_band *ctx, float *X, int N, int b, int B, float *lowband, int LM, float gain, int fill) {
    int i = ctx->i, B0 = B; unsigned cm = 0;
    const uint8_t *cache = op_cache(LM, i);
    if (LM != -1 && b > cache[cache[0]] + 12 && N > 2) {
        op_split sc; float *Y, *next_lowband2 = NULL, mid, side; int mbits, sbits, delta, itheta, qalloc; int32_t rebalance;
        N >>= 1; Y = X + N; LM -= 1;
        if (B == 1) fill = (fill & 1) | (fill << 1);
        B = (B + 1) >> 1;
        op_compute_theta(ctx, &sc, N, &b, B, B0, LM, 0, &fill);
        delta = sc.delta; itheta = sc.itheta; qalloc = sc.qalloc;
        mid = (1.f / 32768) * (float)sc.imid; side = (1.f / 32768) * (float)sc.iside;
        if (B0 > 1 && (itheta & 0x3fff)) {
            if (itheta > 8192) delta -= delta >> (4 - LM);
            else delta = op_imin(0, delta + (N << OP_BITRES >> (5 - LM)));
        }
        mbits = op_imax(0, op_imin(b, (b - delta) / 2)); sbits = b - mbits;
        ctx->remaining_bits -= qalloc;
        if (lowband) next_lowband2 = lowband + N;
        rebalance = ctx->remaining_bits;
        if (mbits >= sbits) {
            cm = op_partition(ctx, X, N, mbits, B, lowband, LM, gain * mid, fill);
            rebalance = mbits - (rebalance - ctx->remaining_bits);
            if (rebalance > 3 << OP_BITRES && itheta != 0) sbits += rebalance - (3 << OP_BITRES);
            cm |= op_partition(ctx, Y, N, sbits, B, next_lowband2, LM, gain * side, fill >> B) << (B0 >> 1);
        } else {
            cm = op_partition(ctx, Y, N, sbits, B, next_lowband2, LM, gain * side, fill >> B) << (B0 >> 1);
            rebalance = sbits - (rebalance - ctx->remaining_bits);
            if (rebalance > 3 << OP_BITRES && itheta != 16384) mbits += rebalance - (3 << OP_BITRES);
            cm |= op_partition(ctx, X, N, mbits, B, lowband, LM, gain * mid, fill);
        }
    } else {
        int q = op_bits2pulses(i, LM, b), curr_bits = op_pulses2bits(i, LM, q);
        ctx->remaining_bits -= curr_bits;
        while (ctx->remaining_bits < 0 && q > 0) { ctx->remaining_bits += curr_bits; q--; curr_bits = op_pulses2bits(i, LM, q); ctx->remaining_bits -= curr_bits; }
        if (q != 0) cm = op_alg_unquant(X, N, op_get_pulses(q), ctx->spread, B, ctx->ec, gain);
        else {
            unsigned cm_mask = (unsigned)(1UL << B) - 1; fill &= (int)cm_mask;
            if (!fill) memset(X, 0, sizeof(float) * (size_t)N);
            else {
                if (lowband == NULL) {
                    for (int j = 0; j < N; j++) { ctx->seed = op_lcg(ctx->seed); X[j] = (float)((int32_t)ctx->seed >> 20); }
                    cm = cm_mask;
                } else {
                    for (int j = 0; j < N; j++) { ctx->seed = op_lcg(ctx->seed); float t = 1.0f / 256; X[j] = lowband[j] + ((ctx->seed & 0x8000) ? t : -t); }
                    cm = (unsigned)fill;
                }
                op_renormalise(X, N, gain);
            }
        }
    }
    return cm;
}
static unsigned op_quant_band(op_band *ctx, float *X, int N, int b, int B, float *lowband, int LM, float *lowband_out, float gain, float *lowband_scratch, int fill) {
    int N0 = N, N_B = N, N_B0, B0 = B, time_divide = 0, recombine = 0, longBlocks = B0 == 1, tf_change = ctx->tf_change; unsigned cm;
    N_B /= B;
    if (N == 1) return op_band_n1(ctx, X, NULL, lowband_out);
    if (tf_change > 0) recombine = tf_change;
    if (lowband_scratch && lowband && (recombine || ((N_B & 1) == 0 && tf_change < 0) || B0 > 1)) { memcpy(lowband_scratch, lowband, sizeof(float) * (size_t)N); lowband = lowband_scratch; }
    for (int k = 0; k < recombine; k++) {
        static const uint8_t bit_interleave_table[16] = { 0, 1, 1, 1, 2, 3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3 };
        if (lowband) op_haar1(lowband, N >> k, 1 << k);
        fill = bit_interleave_table[fill & 0xF] | bit_interleave_table[fill >> 4] << 2;
    }
    B >>= recombine; N_B <<= recombine;
    while ((N_B & 1) == 0 && tf_change < 0) {
        if (lowband) op_haar1(lowband, N_B, B);
        fill |= fill << B; B <<= 1; N_B >>= 1; time_divide++; tf_change++;
    }
    B0 = B; N_B0 = N_B;
    if (B0 > 1 && lowband) op_deinterleave(lowband, N_B >> recombine, B0 << recombine, longBlocks);
    cm = op_partition(ctx, X, N, b, B, lowband, LM, gain, fill);
    if (B0 > 1) op_interleave(X, N_B >> recombine, B0 << recombine, longBlocks);
    N_B = N_B0; B = B0;
    for (int k = 0; k < time_divide; k++) { B >>= 1; N_B <<= 1; cm |= cm >> B; op_haar1(X, N_B, B); }
    for (int k = 0; k < recombine; k++) {
        static const uint8_t bit_deinterleave_table[16] = { 0x00, 0x03, 0x0C, 0x0F, 0x30, 0x33, 0x3C, 0x3F, 0xC0, 0xC3, 0xCC, 0xCF, 0xF0, 0xF3, 0xFC, 0xFF };
        cm = bit_deinterleave_table[cm]; op_haar1(X, N0 >> k, 1 << k);
    }
    B <<= recombine;
    if (lowband_out) { float n = (float)sqrt((double)N0); for (int j = 0; j < N0; j++) lowband_out[j] = n * X[j]; }
    cm &= (1u << B) - 1;
    return cm;
}
static void op_stereo_merge(float *X, float *Y, float mid, int N) {
    float xp = 0, side = 0;
    for (int j = 0; j < N; j++) { xp += Y[j] * X[j]; side += Y[j] * Y[j]; }
    xp = mid * xp;
    float El = mid * mid + side - 2 * xp, Er = mid * mid + side + 2 * xp;
    if (Er < 6e-4f || El < 6e-4f) { memcpy(Y, X, sizeof(float) * (size_t)N); return; }
    float lgain = 1.f / (float)sqrt(El), rgain = 1.f / (float)sqrt(Er);
    for (int j = 0; j < N; j++) { float l = mid * X[j], r = Y[j]; X[j] = lgain * (l - r); Y[j] = rgain * (l + r); }
}
static unsigned op_band_stereo(op_band *ctx, float *X, float *Y, int N, int b, int B, float *lowband, int LM, float *lowband_out, float *lowband_scratch, int fill) {
    op_split sc; unsigned cm = 0; int mbits, sbits, orig_fill = fill;
    if (N == 1) return op_band_n1(ctx, X, Y, lowband_out);
    op_compute_theta(ctx, &sc, N, &b, B, B, LM, 1, &fill);
    float mid = (1.f / 32768) * (float)sc.imid, side = (1.f / 32768) * (float)sc.iside;
    int itheta = sc.itheta, delta = sc.delta, qalloc = sc.qalloc;
    if (N == 2) {
        int sign = 0, c; float *x2, *y2;
        mbits = b; sbits = 0;
        if (itheta != 0 && itheta != 16384) sbits = 1 << OP_BITRES;
        mbits -= sbits; c = itheta > 8192;
        ctx->remaining_bits -= qalloc + sbits;
        x2 = c ? Y : X; y2 = c ? X : Y;
        if (sbits) sign = (int)op_bits(ctx->ec, 1);
        sign = 1 - 2 * sign;
        cm = op_quant_band(ctx, x2, N, mbits, B, lowband, LM, lowband_out, 1.0f, lowband_scratch, orig_fill);
        y2[0] = (float)-sign * x2[1]; y2[1] = (float)sign * x2[0];
        X[0] = mid * X[0]; X[1] = mid * X[1]; Y[0] = side * Y[0]; Y[1] = side * Y[1];
        float t = X[0]; X[0] = t - Y[0]; Y[0] = t + Y[0];
        t = X[1]; X[1] = t - Y[1]; Y[1] = t + Y[1];
    } else {
        int32_t rebalance;
        mbits = op_imax(0, op_imin(b, (b - delta) / 2)); sbits = b - mbits;
        ctx->remaining_bits -= qalloc;
        rebalance = ctx->remaining_bits;
        if (mbits >= sbits) {
            cm = op_quant_band(ctx, X, N, mbits, B, lowband, LM, lowband_out, 1.0f, lowband_scratch, fill);
            rebalance = mbits - (rebalance - ctx->remaining_bits);
            if (rebalance > 3 << OP_BITRES && itheta != 0) sbits += rebalance - (3 << OP_BITRES);
            cm |= op_quant_band(ctx, Y, N, sbits, B, NULL, LM, NULL, side, NULL, fill >> B);
        } else {
            cm = op_quant_band(ctx, Y, N, sbits, B, NULL, LM, NULL, side, NULL, fill >> B);
            rebalance = sbits - (rebalance - ctx->remaining_bits);
            if (rebalance > 3 << OP_BITRES && itheta != 16384) mbits += rebalance - (3 << OP_BITRES);
            cm |= op_quant_band(ctx, X, N, mbits, B, lowband, LM, lowband_out, 1.0f, lowband_scratch, fill);
        }
    }
    if (N != 2) op_stereo_merge(X, Y, mid, N);
    if (sc.inv) for (int j = 0; j < N; j++) Y[j] = -Y[j];
    return cm;
}
static void op_quant_all_bands(float *norm_buf, int start, int end, float *X_, float *Y_, uint8_t *collapse_masks, const int *pulses, int shortBlocks, int spread,
                               int dual_stereo, int intensity, const int *tf_res, int32_t total_bits, int32_t balance, op_ec *ec, int LM, int codedBands, uint32_t *seed) {
    int M = 1 << LM, B = shortBlocks ? M : 1, C = Y_ != NULL ? 2 : 1, norm_offset = M * op_E(start), lowband_offset = 0, update_lowband = 1;
    float *norm = norm_buf, *norm2 = norm + M * op_E(OP_NB - 1) - norm_offset;
    float *lowband_scratch = X_ + M * op_E(OP_NB - 1);   /* the last band's room: free until it is decoded */
    op_band ctx; memset(&ctx, 0, sizeof ctx);
    ctx.ec = ec; ctx.intensity = intensity; ctx.seed = *seed; ctx.spread = spread;
    ctx.avoid_split_noise = B > 1;
    for (int i = start; i < end; i++) {
        int32_t tell, curr_balance; int b, N, effective_lowband = -1, last = i == end - 1; unsigned x_cm, y_cm;
        float *X = X_ + M * op_E(i), *Y = Y_ ? Y_ + M * op_E(i) : NULL;
        ctx.i = i;
        N = M * op_E(i + 1) - M * op_E(i);
        tell = (int32_t)op_tell_frac(ec);
        if (i != start) balance -= tell;
        int32_t remaining_bits = total_bits - tell - 1;
        ctx.remaining_bits = remaining_bits;
        if (i <= codedBands - 1) { curr_balance = balance / op_imin(3, codedBands - i); b = op_imax(0, op_imin(16383, (int)(remaining_bits + 1 < pulses[i] + curr_balance ? remaining_bits + 1 : pulses[i] + curr_balance))); }
        else b = 0;
        if ((M * op_E(i) - N >= M * op_E(start) || i == start + 1) && (update_lowband || lowband_offset == 0)) lowband_offset = i;
        if (i == start + 1) {   /* special_hybrid_folding: copies nothing for CELT-only streams (start 0) */
            int n1 = M * (op_E(start + 1) - op_E(start)), n2 = M * (op_E(start + 2) - op_E(start + 1));
            if (n2 > n1) { memmove(&norm[n1], &norm[2 * n1 - n2], sizeof(float) * (size_t)(n2 - n1)); if (dual_stereo) memmove(&norm2[n1], &norm2[2 * n1 - n2], sizeof(float) * (size_t)(n2 - n1)); }
        }
        ctx.tf_change = tf_res[i];
        if (last) lowband_scratch = NULL;
        if (lowband_offset != 0 && (spread != 3 || B > 1 || tf_res[i] < 0)) {
            effective_lowband = op_imax(0, M * op_E(lowband_offset) - norm_offset - N);
            int fold_start = lowband_offset, fold_end = lowband_offset - 1;
            while (M * op_E(--fold_start) > effective_lowband + norm_offset);
            while (++fold_end < i && M * op_E(fold_end) < effective_lowband + norm_offset + N);
            x_cm = y_cm = 0; int fi = fold_start;
            do { x_cm |= collapse_masks[fi * C + 0]; y_cm |= collapse_masks[fi * C + C - 1]; } while (++fi < fold_end);
        } else x_cm = y_cm = (1u << B) - 1;
        if (dual_stereo && i == intensity) {
            dual_stereo = 0;
            for (int j = 0; j < M * op_E(i) - norm_offset; j++) norm[j] = .5f * (norm[j] + norm2[j]);
        }
        float *lb = effective_lowband != -1 ? norm + effective_lowband : NULL, *lout = last ? NULL : norm + M * op_E(i) - norm_offset;
        if (dual_stereo) {
            x_cm = op_quant_band(&ctx, X, N, b / 2, B, lb, LM, lout, 1.0f, lowband_scratch, (int)x_cm);
            y_cm = op_quant_band(&ctx, Y, N, b / 2, B, effective_lowband != -1 ? norm2 + effective_lowband : NULL, LM, last ? NULL : norm2 + M * op_E(i) - norm_offset, 1.0f, lowband_scratch, (int)y_cm);
        } else {
            if (Y) x_cm = op_band_stereo(&ctx, X, Y, N, b, B, lb, LM, lout, lowband_scratch, (int)(x_cm | y_cm));
            else x_cm = op_quant_band(&ctx, X, N, b, B, lb, LM, lout, 1.0f, lowband_scratch, (int)(x_cm | y_cm));
            y_cm = x_cm;
        }
        collapse_masks[i * C + 0] = (uint8_t)x_cm; collapse_masks[i * C + C - 1] = (uint8_t)y_cm;
        balance += pulses[i] + tell;
        update_lowband = b > (N << OP_BITRES);
        ctx.avoid_split_noise = 0;
    }
    *seed = ctx.seed;
}
static void op_anti_collapse(float *X_, const uint8_t *collapse_masks, int LM, int C, int size, int start, int end,
                             const float *logE, const float *prev1logE, const float *prev2logE, const int *pulses, uint32_t seed) {
    for (int i = start; i < end; i++) {
        int N0 = op_E(i + 1) - op_E(i), depth = ((1 + pulses[i]) / N0) >> LM;
        float thresh = .5f * (float)exp(0.6931471805599453094 * (-.125f * (float)depth)), sqrt_1 = 1.f / (float)sqrt((double)(N0 << LM));
        for (int c = 0; c < C; c++) {
            float prev1 = prev1logE[c * OP_NB + i], prev2 = prev2logE[c * OP_NB + i];
            if (C == 1) { prev1 = prev1 > prev1logE[OP_NB + i] ? prev1 : prev1logE[OP_NB + i]; prev2 = prev2 > prev2logE[OP_NB + i] ? prev2 : prev2logE[OP_NB + i]; }
            float Ediff = logE[c * OP_NB + i] - (prev1 < prev2 ? prev1 : prev2); if (Ediff < 0) Ediff = 0;
            float r = 2.f * (float)exp(0.6931471805599453094 * (-Ediff));
            if (LM == 3) r *= 1.41421356f;
            if (thresh < r) r = thresh;
            r = r * sqrt_1;
            float *X = X_ + c * size + (op_E(i) << LM); int renorm = 0;
            for (int k = 0; k < 1 << LM; k++) if (!(collapse_masks[i * C + c] & 1 << k)) {
                for (int j = 0; j < N0; j++) { seed = op_lcg(seed); X[(j << LM) + k] = (seed & 0x8000) ? r : -r; }
                renorm = 1;
            }
            if (renorm) op_renormalise(X, N0 << LM, 1.0f);
        }
    }
}
static void op_denormalise(const float *X, float *freq, const float *bandLogE, int start, int end, int M, int silence) {
    int N = M * OP_SHORT, bound = M * op_E(end); float *f = freq; const float *x = X + M * op_E(start);
    if (silence) { bound = 0; start = end = 0; }
    if (start != 0) for (int i = 0; i < M * op_E(start); i++) *f++ = 0; else f += M * op_E(start);
    for (int i = start; i < end; i++) {
        int j = M * op_E(i), band_end = M * op_E(i + 1);
        float lg = bandLogE[i] + arc__op_eMeans[i], g = (float)exp(0.6931471805599453094 * (lg < 32.f ? lg : 32.f));
        do { *f++ = *x * g; x++; } while (++j < band_end);
    }
    memset(&freq[bound], 0, sizeof(float) * (size_t)(N - bound));
}

/* ---- energy (celt/quant_bands.c) ---- */
static void op_coarse_energy(int start, int end, float *oldE, int intra, op_ec *d, int C, int LM) {
    static const float pred_coef[4] = { 29440 / 32768., 26112 / 32768., 21248 / 32768., 16384 / 32768. };
    static const float beta_coef[4] = { 30147 / 32768., 22282 / 32768., 12124 / 32768., 6554 / 32768. };
    static const uint8_t small_energy_icdf[3] = { 2, 1, 0 };
    const uint8_t *prob = arc__op_e_prob + (LM * 2 + intra) * 42;
    float prev[2] = { 0, 0 }, coef = intra ? 0 : pred_coef[LM], beta = intra ? 4915 / 32768.f : beta_coef[LM];
    int32_t budget = (int32_t)d->storage * 8;
    for (int i = start; i < end; i++) for (int c = 0; c < C; c++) {
        int qi; int32_t tell = op_tell(d);
        if (budget - tell >= 15) { int pi = 2 * op_imin(i, 20); qi = op_laplace(d, (unsigned)prob[pi] << 7, prob[pi + 1] << 6); }
        else if (budget - tell >= 2) { qi = op_icdf(d, small_energy_icdf, 2); qi = (qi >> 1) ^ -(qi & 1); }
        else if (budget - tell >= 1) qi = -op_bit_logp(d, 1);
        else qi = -1;
        float q = (float)qi, *e = &oldE[i + c * OP_NB];
        if (*e < -9.f) *e = -9.f;
        *e = coef * *e + prev[c] + q;
        prev[c] = prev[c] + q - beta * q;
    }
}
static void op_fine_energy(int start, int end, float *oldE, const int *fine_quant, op_ec *d, int C) {
    for (int i = start; i < end; i++) {
        int extra = fine_quant[i];
        if (extra <= 0) continue;
        if (op_tell(d) + C * extra > (int32_t)d->storage * 8) continue;
        for (int c = 0; c < C; c++) {
            int q2 = (int)op_bits(d, (unsigned)extra);
            float offset = ((float)q2 + .5f) * (float)(1 << (14 - extra)) * (1.f / 16384) - .5f;
            offset *= (float)(1 << 14) * (1.f / 16384);
            oldE[i + c * OP_NB] += offset;
        }
    }
}
static void op_energy_finalise(int start, int end, float *oldE, const int *fine_quant, const int *fine_priority, int bits_left, op_ec *d, int C) {
    for (int prio = 0; prio < 2; prio++) for (int i = start; i < end && bits_left >= C; i++) {
        if (fine_quant[i] >= OP_FINE_MAX || fine_priority[i] != prio) continue;
        for (int c = 0; c < C; c++) {
            int q2 = (int)op_bits(d, 1);
            float offset = ((float)q2 - .5f) * (float)(1 << (14 - fine_quant[i] - 1)) * (1.f / 16384);
            oldE[i + c * OP_NB] += offset; bits_left--;
        }
    }
}

/* ---- bit allocation (celt/rate.c) ---- */
static void sp_put_bit(op_ec *e, int val, unsigned logp);   /* arc_speech.c */
static const uint8_t op_log2_frac[24] = { 0, 8, 13, 16, 19, 21, 23, 24, 26, 27, 28, 29, 30, 31, 32, 32, 33, 34, 34, 35, 36, 36, 37, 37 };
static int op_interp_bits2pulses(int start, int end, int skip_start, const int *bits1, const int *bits2, const int *thresh, const int *cap, int32_t total, int32_t *_balance,
                                 int skip_rsv, int *intensity, int intensity_rsv, int *dual_stereo, int dual_stereo_rsv, int *bits, int *ebits, int *fine_priority, int C, int LM, op_ec *ec) {
    int32_t psum, left, percoeff, balance; int lo = 0, hi = 1 << 6, codedBands, done, j, alloc_floor = C << OP_BITRES, stereo = C > 1, logM = LM << OP_BITRES;
    for (int i = 0; i < 6; i++) {
        int mid = (lo + hi) >> 1; psum = 0; done = 0;
        for (j = end; j-- > start; ) {
            int tmp = bits1[j] + (int)(mid * (int32_t)bits2[j] >> 6);
            if (tmp >= thresh[j] || done) { done = 1; psum += op_imin(tmp, cap[j]); }
            else if (tmp >= alloc_floor) psum += alloc_floor;
        }
        if (psum > total) hi = mid; else lo = mid;
    }
    psum = 0; done = 0;
    for (j = end; j-- > start; ) {
        int tmp = bits1[j] + (int)((int32_t)lo * bits2[j] >> 6);
        if (tmp < thresh[j] && !done) tmp = tmp >= alloc_floor ? alloc_floor : 0; else done = 1;
        tmp = op_imin(tmp, cap[j]); bits[j] = tmp; psum += tmp;
    }
    for (codedBands = end; ; codedBands--) {
        int band_width, band_bits, rem;
        j = codedBands - 1;
        if (j <= skip_start) { total += skip_rsv; break; }
        left = total - psum;
        percoeff = left / (op_E(codedBands) - op_E(start));
        left -= (op_E(codedBands) - op_E(start)) * percoeff;
        rem = op_imax((int)left - (op_E(j) - op_E(start)), 0);
        band_width = op_E(codedBands) - op_E(j);
        band_bits = (int)(bits[j] + percoeff * band_width + rem);
        if (band_bits >= op_imax(thresh[j], alloc_floor + (1 << OP_BITRES))) {
            if (ec->out) {   /* the encoder's choice: is this band worth its bits? */
                int keep = codedBands <= start + 2 || (band_bits > ((j < ec->keep_prev ? 7 : 9) * band_width << LM << OP_BITRES) >> 4 && j <= ec->keep_max);
                sp_put_bit(ec, keep, 1); if (keep) break;
            } else if (op_bit_logp(ec, 1)) break;
            psum += 1 << OP_BITRES; band_bits -= 1 << OP_BITRES;
        }
        psum -= bits[j] + intensity_rsv;
        if (intensity_rsv > 0) intensity_rsv = op_log2_frac[j - start];
        psum += intensity_rsv;
        if (band_bits >= alloc_floor) { psum += alloc_floor; bits[j] = alloc_floor; } else bits[j] = 0;
    }
    if (intensity_rsv > 0) *intensity = start + (int)op_uint(ec, (uint32_t)(codedBands + 1 - start)); else *intensity = 0;
    if (*intensity <= start) { total += dual_stereo_rsv; dual_stereo_rsv = 0; }
    *dual_stereo = dual_stereo_rsv > 0 ? op_bit_logp(ec, 1) : 0;
    left = total - psum;
    percoeff = left / (op_E(codedBands) - op_E(start));
    left -= (op_E(codedBands) - op_E(start)) * percoeff;
    for (j = start; j < codedBands; j++) bits[j] += (int)percoeff * (op_E(j + 1) - op_E(j));
    for (j = start; j < codedBands; j++) { int tmp = (int)(left < op_E(j + 1) - op_E(j) ? left : op_E(j + 1) - op_E(j)); bits[j] += tmp; left -= tmp; }
    balance = 0;
    for (j = start; j < codedBands; j++) {
        int N0 = op_E(j + 1) - op_E(j), N = N0 << LM, den, offset, NClogN; int32_t excess, bit = (int32_t)bits[j] + balance;
        if (N > 1) {
            excess = bit - cap[j] > 0 ? bit - cap[j] : 0; bits[j] = (int)(bit - excess);
            den = C * N + ((C == 2 && N > 2 && !*dual_stereo && j < *intensity) ? 1 : 0);
            NClogN = den * (arc__op_logN[j] + logM);
            offset = (NClogN >> 1) - den * OP_FINE_OFFSET;
            if (N == 2) offset += den << OP_BITRES >> 2;
            if (bits[j] + offset < den * 2 << OP_BITRES) offset += NClogN >> 2;
            else if (bits[j] + offset < den * 3 << OP_BITRES) offset += NClogN >> 3;
            ebits[j] = op_imax(0, bits[j] + offset + (den << (OP_BITRES - 1)));
            ebits[j] = (ebits[j] / den) >> OP_BITRES;
            if (C * ebits[j] > (bits[j] >> OP_BITRES)) ebits[j] = bits[j] >> stereo >> OP_BITRES;
            ebits[j] = op_imin(ebits[j], OP_FINE_MAX);
            fine_priority[j] = ebits[j] * (den << OP_BITRES) >= bits[j] + offset;
            bits[j] -= C * ebits[j] << OP_BITRES;
        } else {
            excess = bit - (C << OP_BITRES) > 0 ? bit - (C << OP_BITRES) : 0; bits[j] = (int)(bit - excess);
            ebits[j] = 0; fine_priority[j] = 1;
        }
        if (excess > 0) {
            int extra_fine = op_imin((int)(excess >> (stereo + OP_BITRES)), OP_FINE_MAX - ebits[j]);
            ebits[j] += extra_fine;
            int extra_bits = extra_fine * C << OP_BITRES;
            fine_priority[j] = extra_bits >= excess - balance;
            excess -= extra_bits;
        }
        balance = excess;
    }
    *_balance = balance;
    for (; j < end; j++) { ebits[j] = bits[j] >> stereo >> OP_BITRES; bits[j] = 0; fine_priority[j] = ebits[j] < 1; }
    return codedBands;
}
static int op_compute_allocation(int start, int end, const int *offsets, const int *cap, int alloc_trim, int *intensity, int *dual_stereo,
                                 int32_t total, int32_t *balance, int *pulses, int *ebits, int *fine_priority, int C, int LM, op_ec *ec) {
    int bits1[OP_NB], bits2[OP_NB], thresh[OP_NB], trim_offset[OP_NB], lo, hi, skip_start = start, skip_rsv, intensity_rsv = 0, dual_stereo_rsv = 0;
    total = total > 0 ? total : 0;
    skip_rsv = total >= 1 << OP_BITRES ? 1 << OP_BITRES : 0; total -= skip_rsv;
    if (C == 2) {
        intensity_rsv = op_log2_frac[end - start];
        if (intensity_rsv > total) intensity_rsv = 0;
        else { total -= intensity_rsv; dual_stereo_rsv = total >= 1 << OP_BITRES ? 1 << OP_BITRES : 0; total -= dual_stereo_rsv; }
    }
    for (int j = start; j < end; j++) {
        thresh[j] = op_imax(C << OP_BITRES, (3 * (op_E(j + 1) - op_E(j)) << LM << OP_BITRES) >> 4);
        trim_offset[j] = C * (op_E(j + 1) - op_E(j)) * (alloc_trim - 5 - LM) * (end - j - 1) * (1 << (LM + OP_BITRES)) >> 6;
        if ((op_E(j + 1) - op_E(j)) << LM == 1) trim_offset[j] -= C << OP_BITRES;
    }
    lo = 1; hi = 11 - 1;
    do {
        int done = 0, psum = 0, mid = (lo + hi) >> 1;
        for (int j = end; j-- > start; ) {
            int N = op_E(j + 1) - op_E(j), bitsj = C * N * arc__op_alloc[mid * OP_NB + j] << LM >> 2;
            if (bitsj > 0) bitsj = op_imax(0, bitsj + trim_offset[j]);
            bitsj += offsets[j];
            if (bitsj >= thresh[j] || done) { done = 1; psum += op_imin(bitsj, cap[j]); }
            else if (bitsj >= C << OP_BITRES) psum += C << OP_BITRES;
        }
        if (psum > total) hi = mid - 1; else lo = mid + 1;
    } while (lo <= hi);
    hi = lo--;
    for (int j = start; j < end; j++) {
        int N = op_E(j + 1) - op_E(j), b1 = C * N * arc__op_alloc[lo * OP_NB + j] << LM >> 2, b2 = hi >= 11 ? cap[j] : C * N * arc__op_alloc[hi * OP_NB + j] << LM >> 2;
        if (b1 > 0) b1 = op_imax(0, b1 + trim_offset[j]);
        if (b2 > 0) b2 = op_imax(0, b2 + trim_offset[j]);
        if (lo > 0) b1 += offsets[j];
        b2 += offsets[j];
        if (offsets[j] > 0) skip_start = j;
        b2 = op_imax(0, b2 - b1); bits1[j] = b1; bits2[j] = b2;
    }
    return op_interp_bits2pulses(start, end, skip_start, bits1, bits2, thresh, cap, total, balance, skip_rsv, intensity, intensity_rsv, dual_stereo, dual_stereo_rsv,
                                 pulses, ebits, fine_priority, C, LM, ec);
}

/* ---- FFT (celt/kiss_fft.c, float) and the inverse MDCT (celt/mdct.c) ---- */
typedef struct { float r, i; } op_cpx;
typedef struct { int nfft, shift; int16_t factors[16]; const int16_t *bitrev; } op_fft;
static const op_fft op_ffts[4] = {
    { 480, -1, { 5, 96, 3, 32, 4, 8, 2, 4, 4, 1 }, arc__op_bitrev480 },
    { 240, 1, { 5, 48, 3, 16, 4, 4, 4, 1 }, arc__op_bitrev240 },
    { 120, 2, { 5, 24, 3, 8, 2, 4, 4, 1 }, arc__op_bitrev120 },
    { 60, 3, { 5, 12, 3, 4, 4, 1 }, arc__op_bitrev60 },
};
static op_cpx op_tw(size_t k) { op_cpx t = { arc__op_fft_tw[2 * k], arc__op_fft_tw[2 * k + 1] }; return t; }
static op_cpx op_cmul(op_cpx a, op_cpx b) { op_cpx m = { a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r }; return m; }
static op_cpx op_cadd(op_cpx a, op_cpx b) { op_cpx m = { a.r + b.r, a.i + b.i }; return m; }
static op_cpx op_csub(op_cpx a, op_cpx b) { op_cpx m = { a.r - b.r, a.i - b.i }; return m; }
static void op_bfly2(op_cpx *F, int N) {
    const float tw = 0.7071067812f;
    for (int i = 0; i < N; i++) {
        op_cpx *F2 = F + 4, t;
        t = F2[0]; F2[0] = op_csub(F[0], t); F[0] = op_cadd(F[0], t);
        t.r = (F2[1].r + F2[1].i) * tw; t.i = (F2[1].i - F2[1].r) * tw; F2[1] = op_csub(F[1], t); F[1] = op_cadd(F[1], t);
        t.r = F2[2].i; t.i = -F2[2].r; F2[2] = op_csub(F[2], t); F[2] = op_cadd(F[2], t);
        t.r = (F2[3].i - F2[3].r) * tw; t.i = -(F2[3].i + F2[3].r) * tw; F2[3] = op_csub(F[3], t); F[3] = op_cadd(F[3], t);
        F += 8;
    }
}
static void op_bfly4(op_cpx *Fout, size_t fstride, int m, int N, int mm) {
    if (m == 1) {
        for (int i = 0; i < N; i++) {
            op_cpx s0 = op_csub(Fout[0], Fout[2]), s1;
            Fout[0] = op_cadd(Fout[0], Fout[2]);
            s1 = op_cadd(Fout[1], Fout[3]);
            Fout[2] = op_csub(Fout[0], s1); Fout[0] = op_cadd(Fout[0], s1);
            s1 = op_csub(Fout[1], Fout[3]);
            Fout[1].r = s0.r + s1.i; Fout[1].i = s0.i - s1.r; Fout[3].r = s0.r - s1.i; Fout[3].i = s0.i + s1.r;
            Fout += 4;
        }
        return;
    }
    op_cpx *beg = Fout; int m2 = 2 * m, m3 = 3 * m;
    for (int i = 0; i < N; i++) {
        Fout = beg + i * mm; size_t t1 = 0, t2 = 0, t3 = 0;
        for (int j = 0; j < m; j++) {
            op_cpx s0 = op_cmul(Fout[m], op_tw(t1)), s1 = op_cmul(Fout[m2], op_tw(t2)), s2 = op_cmul(Fout[m3], op_tw(t3)), s3, s4, s5;
            s5 = op_csub(Fout[0], s1); Fout[0] = op_cadd(Fout[0], s1);
            s3 = op_cadd(s0, s2); s4 = op_csub(s0, s2);
            Fout[m2] = op_csub(Fout[0], s3);
            t1 += fstride; t2 += fstride * 2; t3 += fstride * 3;
            Fout[0] = op_cadd(Fout[0], s3);
            Fout[m].r = s5.r + s4.i; Fout[m].i = s5.i - s4.r; Fout[m3].r = s5.r - s4.i; Fout[m3].i = s5.i + s4.r;
            ++Fout;
        }
    }
}
static void op_bfly3(op_cpx *Fout, size_t fstride, int m, int N, int mm) {
    size_t m2 = 2 * (size_t)m; op_cpx *beg = Fout; float epi3 = op_tw(fstride * (size_t)m).i;
    for (int i = 0; i < N; i++) {
        Fout = beg + i * mm; size_t t1 = 0, t2 = 0; int k = m;
        do {
            op_cpx s1 = op_cmul(Fout[m], op_tw(t1)), s2 = op_cmul(Fout[m2], op_tw(t2)), s3 = op_cadd(s1, s2), s0 = op_csub(s1, s2);
            t1 += fstride; t2 += fstride * 2;
            Fout[m].r = Fout->r - s3.r * .5f; Fout[m].i = Fout->i - s3.i * .5f;
            s0.r *= epi3; s0.i *= epi3;
            *Fout = op_cadd(*Fout, s3);
            Fout[m2].r = Fout[m].r + s0.i; Fout[m2].i = Fout[m].i - s0.r;
            Fout[m].r -= s0.i; Fout[m].i += s0.r;
            ++Fout;
        } while (--k);
    }
}
static void op_bfly5(op_cpx *Fout, size_t fstride, int m, int N, int mm) {
    op_cpx *beg = Fout, ya = op_tw(fstride * (size_t)m), yb = op_tw(fstride * 2 * (size_t)m);
    for (int i = 0; i < N; i++) {
        op_cpx *F0 = beg + i * mm, *F1 = F0 + m, *F2 = F0 + 2 * m, *F3 = F0 + 3 * m, *F4 = F0 + 4 * m;
        for (int u = 0; u < m; ++u) {
            op_cpx s[13];
            s[0] = *F0;
            s[1] = op_cmul(*F1, op_tw((size_t)u * fstride)); s[2] = op_cmul(*F2, op_tw(2 * (size_t)u * fstride));
            s[3] = op_cmul(*F3, op_tw(3 * (size_t)u * fstride)); s[4] = op_cmul(*F4, op_tw(4 * (size_t)u * fstride));
            s[7] = op_cadd(s[1], s[4]); s[10] = op_csub(s[1], s[4]); s[8] = op_cadd(s[2], s[3]); s[9] = op_csub(s[2], s[3]);
            F0->r = F0->r + (s[7].r + s[8].r); F0->i = F0->i + (s[7].i + s[8].i);
            s[5].r = s[0].r + (s[7].r * ya.r + s[8].r * yb.r); s[5].i = s[0].i + (s[7].i * ya.r + s[8].i * yb.r);
            s[6].r = s[10].i * ya.i + s[9].i * yb.i; s[6].i = -(s[10].r * ya.i + s[9].r * yb.i);
            *F1 = op_csub(s[5], s[6]); *F4 = op_cadd(s[5], s[6]);
            s[11].r = s[0].r + (s[7].r * yb.r + s[8].r * ya.r); s[11].i = s[0].i + (s[7].i * yb.r + s[8].i * ya.r);
            s[12].r = s[9].i * ya.i - s[10].i * yb.i; s[12].i = s[10].r * yb.i - s[9].r * ya.i;
            *F2 = op_cadd(s[11], s[12]); *F3 = op_csub(s[11], s[12]);
            ++F0; ++F1; ++F2; ++F3; ++F4;
        }
    }
}
static void op_fft_impl(const op_fft *st, op_cpx *fout) {
    int fstride[8], L = 0, m, m2, shift = st->shift > 0 ? st->shift : 0;
    fstride[0] = 1;
    do { int p = st->factors[2 * L]; m = st->factors[2 * L + 1]; fstride[L + 1] = fstride[L] * p; L++; } while (m != 1);
    m = st->factors[2 * L - 1];
    for (int i = L - 1; i >= 0; i--) {
        m2 = i != 0 ? st->factors[2 * i - 1] : 1;
        switch (st->factors[2 * i]) {
        case 2: op_bfly2(fout, fstride[i]); break;
        case 4: op_bfly4(fout, (size_t)fstride[i] << shift, m, fstride[i], m2); break;
        case 3: op_bfly3(fout, (size_t)fstride[i] << shift, m, fstride[i], m2); break;
        case 5: op_bfly5(fout, (size_t)fstride[i] << shift, m, fstride[i], m2); break;
        }
        m = m2;
    }
}
static void op_mdct_backward(float *in, float *out, int shift, int stride) {
    int N = 1920; const float *trig = arc__op_mdct_tw;
    for (int i = 0; i < shift; i++) { N >>= 1; trig += N; }
    int N2 = N >> 1, N4 = N >> 2; const op_fft *st = &op_ffts[shift];
    {
        const float *xp1 = in, *xp2 = in + stride * (N2 - 1); float *yp = out + (OP_OVERLAP >> 1); const int16_t *bitrev = st->bitrev;
        for (int i = 0; i < N4; i++) {
            int rev = *bitrev++; float x1 = *xp1, x2 = *xp2;
            float yr = x2 * trig[2 * i + 1] + x1 * trig[2 * i], yi = x1 * trig[2 * i + 1] - x2 * trig[2 * i];
            yp[2 * rev + 1] = yr; yp[2 * rev] = yi;
            xp1 += 2 * stride; xp2 -= 2 * stride;
        }
    }
    op_fft_impl(st, (op_cpx *)(void *)(out + (OP_OVERLAP >> 1)));
    {
        float *yp0 = out + (OP_OVERLAP >> 1), *yp1 = out + (OP_OVERLAP >> 1) + N2 - 2;
        for (int i = 0; i < (N4 + 1) >> 1; i++) {
            float re = yp0[1], im = yp0[0], t0 = trig[2 * i], t1 = trig[2 * i + 1];
            float yr = re * t1 + im * t0, yi = re * t0 - im * t1;
            re = yp1[1]; im = yp1[0]; yp0[0] = yr; yp1[1] = yi;
            t0 = trig[2 * (N4 - i - 1)]; t1 = trig[2 * (N4 - i - 1) + 1];
            yr = re * t1 + im * t0; yi = re * t0 - im * t1;
            yp1[0] = yr; yp0[1] = yi;
            yp0 += 2; yp1 -= 2;
        }
    }
    {
        float *xp1 = out + OP_OVERLAP - 1, *yp1 = out; const float *wp1 = arc__op_window, *wp2 = arc__op_window + OP_OVERLAP - 1;
        for (int i = 0; i < OP_OVERLAP / 2; i++) { float x1 = *xp1, x2 = *yp1; *yp1++ = x2 * *wp2 - x1 * *wp1; *xp1-- = x2 * *wp1 + x1 * *wp2; wp1++; wp2--; }
    }
}

/* ---- the CELT frame (celt/celt_decoder.c, celt.c) ---- */
typedef struct {
    int CC;                                    /* output channels */
    uint32_t rng;
    int pf_period, pf_period_old, pf_tapset, pf_tapset_old; float pf_gain, pf_gain_old;
    float preemph_mem[2];
    float mem[2][OP_BUF + OP_OVERLAP];
    float oldBandE[2 * OP_NB], oldLogE[2 * OP_NB], oldLogE2[2 * OP_NB], backgroundLogE[2 * OP_NB];
    float X[2 * 960], freq[960], freq2[960], norm[2 * 8 * 78];   /* scratch, here rather than on the stack (web: 64 KB) */
} op_celt;
static void op_celt_reset(op_celt *st, int CC) {
    memset(st, 0, sizeof *st); st->CC = CC;
    for (int i = 0; i < 2 * OP_NB; i++) st->oldLogE[i] = st->oldLogE2[i] = -28.f;
}
static void op_comb_filter(float *y, float *x, int T0, int T1, int N, float g0, float g1, int tapset0, int tapset1, int overlap) {
    static const float gains[3][3] = { { 0.3066406250f, 0.2170410156f, 0.1296386719f }, { 0.4638671875f, 0.2680664062f, 0.f }, { 0.7998046875f, 0.1000976562f, 0.f } };
    if (g0 == 0 && g1 == 0) { if (x != y) memmove(y, x, sizeof(float) * (size_t)N); return; }
    T0 = op_imax(T0, 15); T1 = op_imax(T1, 15);
    float g00 = g0 * gains[tapset0][0], g01 = g0 * gains[tapset0][1], g02 = g0 * gains[tapset0][2];
    float g10 = g1 * gains[tapset1][0], g11 = g1 * gains[tapset1][1], g12 = g1 * gains[tapset1][2];
    float x1 = x[-T1 + 1], x2 = x[-T1], x3 = x[-T1 - 1], x4 = x[-T1 - 2], x0;
    if (g0 == g1 && T0 == T1 && tapset0 == tapset1) overlap = 0;
    int i;
    for (i = 0; i < overlap; i++) {
        x0 = x[i - T1 + 2];
        float f = arc__op_window[i] * arc__op_window[i];
        y[i] = x[i] + ((1.0f - f) * g00) * x[i - T0] + ((1.0f - f) * g01) * (x[i - T0 + 1] + x[i - T0 - 1]) + ((1.0f - f) * g02) * (x[i - T0 + 2] + x[i - T0 - 2])
             + (f * g10) * x2 + (f * g11) * (x1 + x3) + (f * g12) * (x0 + x4);
        x4 = x3; x3 = x2; x2 = x1; x1 = x0;
    }
    if (g1 == 0) { if (x != y) memmove(y + overlap, x + overlap, sizeof(float) * (size_t)(N - overlap)); return; }
    y += i; x += i; N -= i;   /* the constant part */
    x4 = x[-T1 - 2]; x3 = x[-T1 - 1]; x2 = x[-T1]; x1 = x[-T1 + 1];
    for (int k = 0; k < N; k++) { x0 = x[k - T1 + 2]; y[k] = x[k] + g10 * x2 + g11 * (x1 + x3) + g12 * (x0 + x4); x4 = x3; x3 = x2; x2 = x1; x1 = x0; }
}
static void op_tf_decode(int start, int end, int isTransient, int *tf_res, int LM, op_ec *d) {
    static const signed char tf_select_table[4][8] = { { 0, -1, 0, -1, 0, -1, 0, -1 }, { 0, -1, 0, -2, 1, 0, 1, -1 }, { 0, -2, 0, -3, 2, 0, 1, -1 }, { 0, -2, 0, -3, 3, 0, 1, -1 } };
    uint32_t budget = d->storage * 8, tell = (uint32_t)op_tell(d); int logp = isTransient ? 2 : 4, tf_changed = 0, curr = 0, tf_select = 0;
    int tf_select_rsv = LM > 0 && tell + (uint32_t)logp + 1 <= budget;
    budget -= (uint32_t)tf_select_rsv;
    for (int i = start; i < end; i++) {
        if (tell + (uint32_t)logp <= budget) { curr ^= op_bit_logp(d, (unsigned)logp); tell = (uint32_t)op_tell(d); tf_changed |= curr; }
        tf_res[i] = curr; logp = isTransient ? 4 : 5;
    }
    if (tf_select_rsv && tf_select_table[LM][4 * isTransient + 0 + tf_changed] != tf_select_table[LM][4 * isTransient + 2 + tf_changed]) tf_select = op_bit_logp(d, 1);
    for (int i = start; i < end; i++) tf_res[i] = tf_select_table[LM][4 * isTransient + 2 * tf_select + tf_res[i]];
}
/* one CELT frame: data/len after the TOC byte; C stream channels; end the last band + 1; pcm gets N x CC floats */
static bool op_celt_frame(op_celt *st, const uint8_t *data, int len, float *pcm, int LM, int C, int end) {
    static const uint8_t tapset_icdf[3] = { 2, 1, 0 }, spread_icdf[4] = { 25, 23, 2, 0 }, trim_icdf[11] = { 126, 124, 119, 109, 87, 41, 19, 9, 4, 2, 0 };
    const int start = 0, CC = st->CC, M = 1 << LM, N = M * OP_SHORT;
    int tf_res[OP_NB], cap[OP_NB], offsets[OP_NB], fine_quant[OP_NB], pulses[OP_NB], fine_priority[OP_NB];
    float *X = st->X, *out_syn[2]; uint8_t collapse_masks[2 * OP_NB];
    op_ec dec;
    if (len < 0 || len > 1275) return false;
    for (int c = 0; c < CC; c++) out_syn[c] = st->mem[c] + OP_BUF - N;
    if (len <= 1) {   /* nothing to decode (a lost or empty frame): silence, keeping the filters' state */
        memset(pcm, 0, sizeof(float) * (size_t)(N * CC));
        return true;
    }
    op_ec_init(&dec, data, (uint32_t)len);
    if (C == 1) for (int i = 0; i < OP_NB; i++) st->oldBandE[i] = st->oldBandE[i] > st->oldBandE[OP_NB + i] ? st->oldBandE[i] : st->oldBandE[OP_NB + i];
    int32_t total_bits = len * 8, tell = op_tell(&dec);
    int silence;
    if (tell >= total_bits) silence = 1; else if (tell == 1) silence = op_bit_logp(&dec, 15); else silence = 0;
    if (silence) { tell = len * 8; dec.nbits_total += tell - op_tell(&dec); }
    float postfilter_gain = 0; int postfilter_pitch = 0, postfilter_tapset = 0;
    if (start == 0 && tell + 16 <= total_bits) {
        if (op_bit_logp(&dec, 1)) {
            int octave = (int)op_uint(&dec, 6);
            postfilter_pitch = (16 << octave) + (int)op_bits(&dec, 4 + (unsigned)octave) - 1;
            int qg = (int)op_bits(&dec, 3);
            if (op_tell(&dec) + 2 <= total_bits) postfilter_tapset = op_icdf(&dec, tapset_icdf, 2);
            postfilter_gain = .09375f * (float)(qg + 1);
        }
        tell = op_tell(&dec);
    }
    int isTransient = 0;
    if (LM > 0 && tell + 3 <= total_bits) { isTransient = op_bit_logp(&dec, 3); tell = op_tell(&dec); }
    int shortBlocks = isTransient ? M : 0;
    int intra_ener = tell + 3 <= total_bits ? op_bit_logp(&dec, 3) : 0;
    op_coarse_energy(start, end, st->oldBandE, intra_ener, &dec, C, LM);
    op_tf_decode(start, end, isTransient, tf_res, LM, &dec);
    tell = op_tell(&dec);
    int spread_decision = 2;
    if (tell + 4 <= total_bits) spread_decision = op_icdf(&dec, spread_icdf, 5);
    for (int i = 0; i < OP_NB; i++) { int Nb = (op_E(i + 1) - op_E(i)) << LM; cap[i] = (arc__op_cache_caps[OP_NB * (2 * LM + C - 1) + i] + 64) * C * Nb >> 2; }
    int dynalloc_logp = 6;
    total_bits <<= OP_BITRES;
    tell = (int32_t)op_tell_frac(&dec);
    for (int i = start; i < end; i++) {
        int width = C * (op_E(i + 1) - op_E(i)) << LM, quanta = op_imin(width << OP_BITRES, op_imax(6 << OP_BITRES, width)), loop_logp = dynalloc_logp, boost = 0;
        while (tell + (loop_logp << OP_BITRES) < total_bits && boost < cap[i]) {
            int flag = op_bit_logp(&dec, (unsigned)loop_logp); tell = (int32_t)op_tell_frac(&dec);
            if (!flag) break;
            boost += quanta; total_bits -= quanta; loop_logp = 1;
        }
        offsets[i] = boost;
        if (boost > 0) dynalloc_logp = op_imax(2, dynalloc_logp - 1);
    }
    int alloc_trim = tell + (6 << OP_BITRES) <= total_bits ? op_icdf(&dec, trim_icdf, 7) : 5;
    int32_t bits = (((int32_t)len * 8) << OP_BITRES) - (int32_t)op_tell_frac(&dec) - 1;
    int anti_collapse_rsv = isTransient && LM >= 2 && bits >= ((LM + 2) << OP_BITRES) ? (1 << OP_BITRES) : 0;
    bits -= anti_collapse_rsv;
    int intensity = 0, dual_stereo = 0; int32_t balance;
    int codedBands = op_compute_allocation(start, end, offsets, cap, alloc_trim, &intensity, &dual_stereo, bits, &balance, pulses, fine_quant, fine_priority, C, LM, &dec);
    op_fine_energy(start, end, st->oldBandE, fine_quant, &dec, C);
    for (int c = 0; c < CC; c++) memmove(st->mem[c], st->mem[c] + N, sizeof(float) * (size_t)(OP_BUF - N + OP_OVERLAP));
    memset(X, 0, sizeof st->X);
    op_quant_all_bands(st->norm, start, end, X, C == 2 ? X + N : NULL, collapse_masks, pulses, shortBlocks, spread_decision, dual_stereo, intensity, tf_res,
                       len * (8 << OP_BITRES) - anti_collapse_rsv, balance, &dec, LM, codedBands, &st->rng);
    int anti_collapse_on = anti_collapse_rsv > 0 ? (int)op_bits(&dec, 1) : 0;
    op_energy_finalise(start, end, st->oldBandE, fine_quant, fine_priority, len * 8 - op_tell(&dec), &dec, C);
    if (anti_collapse_on) op_anti_collapse(X, collapse_masks, LM, C, N, start, end, st->oldBandE, st->oldLogE, st->oldLogE2, pulses, st->rng);
    if (silence) for (int i = 0; i < C * OP_NB; i++) st->oldBandE[i] = -28.f;
    /* synthesis */
    {
        float *freq = st->freq, *freq2 = st->freq2; int B = isTransient ? M : 1, NB = isTransient ? OP_SHORT : OP_SHORT << LM, shift = isTransient ? OP_MAXLM : OP_MAXLM - LM;
        int effEnd = end;
        if (CC == 2 && C == 1) {
            op_denormalise(X, freq, st->oldBandE, start, effEnd, M, silence);
            memcpy(freq2, freq, sizeof(float) * (size_t)N);
            for (int b = 0; b < B; b++) op_mdct_backward(&freq2[b], out_syn[0] + NB * b, shift, B);
            for (int b = 0; b < B; b++) op_mdct_backward(&freq[b], out_syn[1] + NB * b, shift, B);
        } else if (CC == 1 && C == 2) {
            op_denormalise(X, freq, st->oldBandE, start, effEnd, M, silence);
            op_denormalise(X + N, freq2, st->oldBandE + OP_NB, start, effEnd, M, silence);
            for (int i = 0; i < N; i++) freq[i] = .5f * freq[i] + .5f * freq2[i];
            for (int b = 0; b < B; b++) op_mdct_backward(&freq[b], out_syn[0] + NB * b, shift, B);
        } else for (int c = 0; c < CC; c++) {
            op_denormalise(X + c * N, freq, st->oldBandE + c * OP_NB, start, effEnd, M, silence);
            for (int b = 0; b < B; b++) op_mdct_backward(&freq[b], out_syn[c] + NB * b, shift, B);
        }
    }
    for (int c = 0; c < CC; c++) {
        st->pf_period = op_imax(st->pf_period, 15); st->pf_period_old = op_imax(st->pf_period_old, 15);
        op_comb_filter(out_syn[c], out_syn[c], st->pf_period_old, st->pf_period, OP_SHORT, st->pf_gain_old, st->pf_gain, st->pf_tapset_old, st->pf_tapset, OP_OVERLAP);
        if (LM != 0) op_comb_filter(out_syn[c] + OP_SHORT, out_syn[c] + OP_SHORT, st->pf_period, postfilter_pitch, N - OP_SHORT, st->pf_gain, postfilter_gain, st->pf_tapset, postfilter_tapset, OP_OVERLAP);
    }
    st->pf_period_old = st->pf_period; st->pf_gain_old = st->pf_gain; st->pf_tapset_old = st->pf_tapset;
    st->pf_period = postfilter_pitch; st->pf_gain = postfilter_gain; st->pf_tapset = postfilter_tapset;
    if (LM != 0) { st->pf_period_old = st->pf_period; st->pf_gain_old = st->pf_gain; st->pf_tapset_old = st->pf_tapset; }
    if (C == 1) memcpy(&st->oldBandE[OP_NB], st->oldBandE, sizeof(float) * OP_NB);
    if (!isTransient) { memcpy(st->oldLogE2, st->oldLogE, sizeof st->oldLogE); memcpy(st->oldLogE, st->oldBandE, sizeof st->oldLogE); }
    else for (int i = 0; i < 2 * OP_NB; i++) st->oldLogE[i] = st->oldLogE[i] < st->oldBandE[i] ? st->oldLogE[i] : st->oldBandE[i];
    float max_bg = (float)op_imin(160, M) * 0.001f;
    for (int i = 0; i < 2 * OP_NB; i++) { float v = st->backgroundLogE[i] + max_bg; st->backgroundLogE[i] = v < st->oldBandE[i] ? v : st->oldBandE[i]; }
    for (int c = 0; c < 2; c++) for (int i = end; i < OP_NB; i++) { st->oldBandE[c * OP_NB + i] = 0; st->oldLogE[c * OP_NB + i] = st->oldLogE2[c * OP_NB + i] = -28.f; }
    st->rng = dec.rng;
    for (int c = 0; c < CC; c++) {   /* de-emphasis, to [-1, 1] */
        float m = st->preemph_mem[c], *x = out_syn[c];
        for (int j = 0; j < N; j++) { float t = x[j] + 1e-30f + m; m = 0.85000610f * t; pcm[j * CC + c] = t * (1.0f / 32768.f); }
        st->preemph_mem[c] = m;
    }
    return op_tell(&dec) <= 8 * len;
}

/* ---- Opus packets (RFC 6716 section 3) and Ogg pages (RFC 7845) ---- */
static int op_frame_len(const uint8_t **p, int *n) {   /* 1 or 2 bytes */
    if (*n < 1) return -1;
    int s = (*p)[0];
    if (s < 252) { (*p)++; (*n)--; return s; }
    if (*n < 2) return -1;
    s += 4 * (*p)[1]; *p += 2; *n -= 2; return s;
}
/* split a packet into its frames: up to 48; returns the count, -1 on damage */
static int op_packet_frames(const uint8_t *d, int n, const uint8_t **fr, int *fl) {
    if (n < 1) return -1;
    int code = d[0] & 3; const uint8_t *p = d + 1; n--;
    if (code == 0) { fr[0] = p; fl[0] = n; return 1; }
    if (code == 1) { if (n & 1) return -1; fr[0] = p; fl[0] = n / 2; fr[1] = p + n / 2; fl[1] = n / 2; return 2; }
    if (code == 2) { int a = op_frame_len(&p, &n); if (a < 0 || a > n) return -1; fr[0] = p; fl[0] = a; fr[1] = p + a; fl[1] = n - a; return 2; }
    if (n < 1) return -1;
    int ch = *p++; n--; int count = ch & 63, vbr = ch & 128, pad = 0;
    if (count == 0 || count > 48) return -1;
    if (ch & 64) { int b; do { if (n < 1) return -1; b = *p++; n--; pad += b == 255 ? 254 : b; } while (b == 255); }
    n -= pad; if (n < 0) return -1;
    if (vbr) {
        int sum = 0;
        for (int i = 0; i < count - 1; i++) { fl[i] = op_frame_len(&p, &n); if (fl[i] < 0) return -1; sum += fl[i]; }
        if (sum > n) return -1;
        fl[count - 1] = n - sum;
    } else { if (n % count) return -1; for (int i = 0; i < count; i++) fl[i] = n / count; }
    for (int i = 0; i < count; i++) { fr[i] = p; p += fl[i]; }
    return count;
}

/* The decoder is one block of plain state (no pointers but the file's data): the music player copies it with memcpy to
   jump back to a loop's start, like the MP3 decoder. Packets are read from the Ogg pages in place; one that continues
   onto the next page is put together in pkt. */
#define OP_PKT_MAX 8192   /* 120 ms at 510 kbit/s is 7650 bytes */
struct arc__opus {
    const uint8_t *data; size_t n;
    int channels, pre_skip; float gain; int64_t total;          /* total: frames after the pre-skip */
    uint32_t serial; size_t page, body_at; int seg;             /* the page walker: this page, its next segment's bytes */
    int64_t played, skip;                                       /* frames given out; frames still to drop (pre-skip) */
    int buf_n, buf_at; bool bad;
    float buf[5760 * 2];                                        /* one packet's output (at most 120 ms) */
    uint8_t pkt[OP_PKT_MAX];
    op_celt celt;
};
typedef struct arc__opus arc__opus;
size_t arc__opus_state_size(void) { return sizeof(arc__opus); }
/* the next packet of the stream: its bytes (in the file or in pkt) and length; -1 at the end, -2 when damaged */
static int op_next_packet(arc__opus *o, const uint8_t **out) {
    size_t len = 0; const uint8_t *first = NULL; bool spliced = false;
    for (;;) {
        const uint8_t *pg = o->data + o->page;
        int nseg = pg[26];
        if (o->seg >= nseg) {                                   /* on to the next page of this stream */
            size_t next = o->body_at;
            for (;;) {
                if (next + 27 > o->n || memcmp(o->data + next, "OggS", 4)) return len ? -2 : -1;
                const uint8_t *h = o->data + next; size_t body = next + 27 + h[26], end = body;
                if (body > o->n) return -2;
                for (int k = 0; k < h[26]; k++) end += h[27 + k];
                if (end > o->n) return -2;
                uint32_t ser = (uint32_t)h[14] | (uint32_t)h[15] << 8 | (uint32_t)h[16] << 16 | (uint32_t)h[17] << 24;
                if (ser == o->serial) { o->page = next; o->body_at = body; o->seg = 0; break; }
                next = end;
            }
            continue;
        }
        size_t L = pg[27 + o->seg++];
        const uint8_t *src = o->data + o->body_at; o->body_at += L;
        if (!first && !spliced) first = src;
        else if (first && first + len != src) {                 /* continued on a new page: put it together in pkt */
            if (len > OP_PKT_MAX) return -2;
            memmove(o->pkt, first, len); first = NULL; spliced = true;
        }
        if (spliced) { if (len + L > OP_PKT_MAX) return -2; memcpy(o->pkt + len, src, L); }
        len += L;
        if (L < 255) { *out = spliced ? o->pkt : first; return (int)len; }
    }
}
void arc__opus_rewind(arc__opus *o) {
    const uint8_t *p;
    o->page = 0; o->body_at = 27 + (size_t)o->data[26]; o->seg = 0;
    op_next_packet(o, &p); op_next_packet(o, &p);           /* OpusHead and OpusTags */
    o->played = 0; o->skip = o->pre_skip; o->buf_n = o->buf_at = 0; o->bad = false;
    op_celt_reset(&o->celt, o->channels);
}
/* an Ogg Opus file in memory, which must outlive the decoder (o: arc__opus_state_size() bytes); false when it isn't one
   ARC plays (not Ogg Opus, multistream, more than 2 channels) */
bool arc__opus_open(arc__opus *o, const uint8_t *d, size_t n) {
    if (!d || n < 47 || memcmp(d, "OggS", 4) || n > 0x7fffffffu) return false;
    memset(o, 0, offsetof(arc__opus, buf));
    o->data = d; o->n = n;
    o->serial = (uint32_t)d[14] | (uint32_t)d[15] << 8 | (uint32_t)d[16] << 16 | (uint32_t)d[17] << 24;
    o->page = 0; o->body_at = 27 + (size_t)d[26]; o->seg = 0;
    const uint8_t *h; int hl = op_next_packet(o, &h);
    if (hl < 19 || memcmp(h, "OpusHead", 8) || (h[8] >> 4) != 0 || h[9] < 1 || h[9] > 2 || h[18] != 0) return false;
    o->channels = h[9]; o->pre_skip = h[10] | h[11] << 8;
    o->gain = (float)pow(10.0, (double)(int16_t)(h[16] | h[17] << 8) / (20.0 * 256.0));
    int64_t last_gp = -1;                                       /* the length: the last granule position of the stream */
    for (size_t pos = 0; pos + 27 <= n && !memcmp(d + pos, "OggS", 4); ) {
        size_t end = pos + 27 + (size_t)d[pos + 26];
        if (end > n) break;
        for (size_t k = 0; k < (size_t)d[pos + 26]; k++) end += d[pos + 27 + k];
        uint32_t ser = (uint32_t)d[pos + 14] | (uint32_t)d[pos + 15] << 8 | (uint32_t)d[pos + 16] << 16 | (uint32_t)d[pos + 17] << 24;
        uint64_t ugp = 0; for (int k = 7; k >= 0; k--) ugp = ugp << 8 | d[pos + 6 + k];
        if (ser == o->serial && ugp <= (uint64_t)INT64_MAX) last_gp = (int64_t)ugp;   /* (all ones: no packet ends here) */
        pos = end;
    }
    if (last_gp < 0) return false;
    o->total = last_gp - o->pre_skip; if (o->total < 0) o->total = 0;
    arc__opus_rewind(o);
    {   /* the first audio packet must be CELT: speech-mode (SILK) files are refused here, not as damage later */
        size_t page = o->page, body_at = o->body_at; int seg = o->seg; const uint8_t *pk;
        int len = op_next_packet(o, &pk);
        if (len > 0 && (pk[0] >> 3) < 16) return false;
        o->page = page; o->body_at = body_at; o->seg = seg;
    }
    return true;
}
int arc__opus_channels(const arc__opus *o) { return o->channels; }
int64_t arc__opus_length(const arc__opus *o) { return o->total; }
static int op_decode_packet(arc__opus *o) {   /* the next packet into o->buf; 0 at the end, -1 on damage */
    const uint8_t *pk; int len = op_next_packet(o, &pk);
    if (len == -1) return 0;
    if (len < 1) return -1;
    const uint8_t *fr[48]; int fl[48], nf = op_packet_frames(pk, len, fr, fl);
    if (nf < 0) return -1;
    int toc = pk[0], config = toc >> 3;
    if (config < 16) return -1;                               /* SILK or hybrid: not ARC's */
    int LM = config & 3, C = (toc >> 2) & 1 ? 2 : 1, bw = (config - 16) >> 2, end = bw == 0 ? 13 : bw == 1 ? 17 : bw == 2 ? 19 : 21;
    int N = OP_SHORT << LM, CC = o->channels;
    if (nf * N > 5760) return -1;
    for (int f = 0; f < nf; f++) if (!op_celt_frame(&o->celt, fr[f], fl[f], o->buf + (size_t)(f * N * CC), LM, C, end)) return -1;
    o->buf_n = nf * N; o->buf_at = 0;
    for (int i = 0; i < o->buf_n * CC; i++) {   /* the header's gain; damaged packets can decode to any level: clamp */
        float v = o->buf[i] * o->gain;
        o->buf[i] = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v == v ? v : 0.0f;
    }
    return 1;
}
/* up to `frames` interleaved frames into pcm (float, 48 kHz); fewer at the end, 0 after it; -1 on damage. The 16-bit
   form rounds as libopus's opus_decode does. */
int arc__opus_read(arc__opus *o, float *pcm, int frames) {
    int done = 0, CC = o->channels;
    if (o->bad) return -1;
    while (done < frames && o->played < o->total) {
        if (o->buf_at >= o->buf_n) {
            int r = op_decode_packet(o);
            if (r < 0) { o->bad = true; return done ? done : -1; }
            if (r == 0) break;
            continue;
        }
        int take = o->buf_n - o->buf_at;
        if (o->skip > 0) { int s = (int)(o->skip < take ? o->skip : take); o->buf_at += s; o->skip -= s; continue; }
        if (take > frames - done) take = frames - done;
        if ((int64_t)take > o->total - o->played) take = (int)(o->total - o->played);
        memcpy(pcm + (size_t)done * (size_t)CC, o->buf + (size_t)o->buf_at * (size_t)CC, sizeof(float) * (size_t)(take * CC));
        o->buf_at += take; done += take; o->played += take;
    }
    return done;
}
int arc__opus_read_s16(arc__opus *o, int16_t *pcm, int frames) {
    float tmp[240 * 2]; int done = 0, CC = o->channels;
    while (done < frames) {
        int want = frames - done < 240 ? frames - done : 240, r = arc__opus_read(o, tmp, want);
        if (r < 0) return done ? done : -1;
        for (int i = 0; i < r * CC; i++) pcm[(size_t)done * (size_t)CC + (size_t)i] = (int16_t)lrintf(tmp[i] * 32768.f > 32767.f ? 32767.f : tmp[i] * 32768.f);
        done += r;
        if (r < want) break;
    }
    return done;
}

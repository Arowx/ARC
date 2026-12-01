/* ARC Zstandard decoder (0.10.20): RFC 8878 frames, no dictionaries. Used by .arct version 2 textures (flag 4) and
 * pack entries with method 2. Writing is left to the tools (Python's compression.zstd or the zstandard module).
 *
 *   uint8_t *arc__unzstd(src, n, expect, &got): every frame in src (skippable frames skipped) -> malloc'd bytes.
 *   expect > 0 is a hard limit: a stream that would make more is refused. NULL on any damage.
 *
 * Layout follows the RFC: frame header, blocks (raw, RLE, compressed); a compressed block is a literals section
 * (raw, RLE, Huffman with 1 or 4 streams, or the previous Huffman table) then a sequences section (literal length,
 * offset and match length codes, each from a predefined, RLE, FSE-described or repeated table, read from one
 * backward bitstream). Huffman and FSE tables and the three repeat offsets carry from block to block in a frame.
 * The content checksum, when present, is skipped, not checked. */

#define ARC__ZS_MAX_AL 9
#define ARC__ZS_HUF_BITS 11
#define ARC__ZS_BLOCK (128 * 1024)

typedef struct { uint8_t sym[1 << ARC__ZS_MAX_AL]; uint8_t nb[1 << ARC__ZS_MAX_AL]; uint16_t base[1 << ARC__ZS_MAX_AL]; int al; } arc__zs_fse;
typedef struct { uint8_t sym[1 << ARC__ZS_HUF_BITS]; uint8_t nb[1 << ARC__ZS_HUF_BITS]; int maxb; } arc__zs_huf;
typedef struct {
    uint8_t *out; size_t len, cap, limit;
    arc__zs_huf huf; bool have_huf;
    arc__zs_fse ll, of, ml, wt; bool have_ll, have_of, have_ml;   /* wt: a Huffman description's weights */
    uint32_t rep[3];
    uint8_t lit[ARC__ZS_BLOCK];
} arc__zs;

static int arc__zs_hibit(uint32_t v) { int b = -1; while (v) { v >>= 1; b++; } return b; }

/* bits [bit, bit + n) of s as a little-endian number; bits before 0 read as zeros (a backward stream's end). n <= 56 */
static uint64_t arc__zs_bits(const uint8_t *s, size_t len, int64_t bit, int n) {
    if (n <= 0) return 0;
    if (bit < 0) { int z = (int)-bit; return z >= n ? 0 : arc__zs_bits(s, len, 0, n - z) << z; }
    size_t b = (size_t)(bit >> 3); uint64_t v = 0;
    for (int i = 0; i < 8 && b + (size_t)i < len; i++) v |= (uint64_t)s[b + (size_t)i] << (8 * i);
    v >>= (bit & 7);
    return n >= 64 ? v : v & (((uint64_t)1 << n) - 1);
}
/* a backward stream: start at the last byte's top set bit (the end marker) */
static bool arc__zs_back_init(const uint8_t *s, size_t len, int64_t *off) {
    if (!len || !s[len - 1]) return false;
    *off = (int64_t)len * 8 - (8 - arc__zs_hibit(s[len - 1]));
    return true;
}
static uint32_t arc__zs_back(const uint8_t *s, size_t len, int64_t *off, int n) { *off -= n; return (uint32_t)arc__zs_bits(s, len, *off, n); }

/* ---- FSE ---- */
static bool arc__zs_fse_build(arc__zs_fse *t, const int16_t *norm, int nsym, int al) {
    int size = 1 << al, high = size; uint16_t next[256];
    if (al > ARC__ZS_MAX_AL || nsym > 256) return false;
    for (int s = 0; s < nsym; s++) if (norm[s] == -1) { t->sym[--high] = (uint8_t)s; next[s] = 1; }
    int step = (size >> 1) + (size >> 3) + 3, mask = size - 1, pos = 0;
    for (int s = 0; s < nsym; s++) {
        if (norm[s] <= 0) continue;
        next[s] = (uint16_t)norm[s];
        for (int i = 0; i < norm[s]; i++) { t->sym[pos] = (uint8_t)s; do pos = (pos + step) & mask; while (pos >= high); }
    }
    if (pos != 0) return false;
    for (int i = 0; i < size; i++) {
        uint16_t d = next[t->sym[i]]++;
        t->nb[i] = (uint8_t)(al - arc__zs_hibit(d));
        t->base[i] = (uint16_t)((d << t->nb[i]) - size);
    }
    t->al = al;
    return true;
}
static void arc__zs_fse_rle(arc__zs_fse *t, uint8_t sym) { t->sym[0] = sym; t->nb[0] = 0; t->base[0] = 0; t->al = 0; }
/* an FSE table description (forward bits); returns the bytes it took, 0 on damage */
static size_t arc__zs_fse_read(arc__zs_fse *t, const uint8_t *s, size_t len, int max_al, int max_sym) {
    int64_t bit = 0, end = (int64_t)len * 8; int16_t norm[256]; int nsym = 0;
    if (!len) return 0;
    int al = 5 + (int)arc__zs_bits(s, len, 0, 4); bit = 4;
    if (al > max_al) return 0;
    int32_t remaining = 1 << al;
    while (remaining > 0 && nsym <= max_sym) {
        int nb = arc__zs_hibit((uint32_t)remaining + 1) + 1;
        uint32_t v = (uint32_t)arc__zs_bits(s, len, bit, nb);
        uint32_t lower = (1u << (nb - 1)) - 1, thr = (1u << nb) - 1 - ((uint32_t)remaining + 1);
        if ((v & lower) < thr) { v &= lower; bit += nb - 1; }
        else { if (v > lower) v -= thr; bit += nb; }
        int16_t p = (int16_t)((int)v - 1);
        remaining -= p < 0 ? -p : p;
        norm[nsym++] = p;
        if (p == 0) {
            for (;;) {
                int rep = (int)arc__zs_bits(s, len, bit, 2); bit += 2;
                for (int i = 0; i < rep && nsym <= max_sym; i++) norm[nsym++] = 0;
                if (rep != 3) break;
            }
        }
        if (bit > end) return 0;
    }
    if (remaining != 0 || nsym > max_sym + 1) return 0;
    if (!arc__zs_fse_build(t, norm, nsym, al)) return 0;
    return (size_t)((bit + 7) / 8);
}

/* ---- Huffman (literals) ---- */
static bool arc__zs_huf_read(arc__zs_huf *t, arc__zs_fse *wt, const uint8_t *s, size_t len, size_t *used) {
    uint8_t w[256]; int nw = 0;
    if (!len) return false;
    int h = s[0];
    if (h >= 128) {
        nw = h - 127; size_t bytes = (size_t)(nw + 1) / 2;
        if (1 + bytes > len) return false;
        for (int i = 0; i < nw; i++) w[i] = (uint8_t)((i & 1) ? (s[1 + i / 2] & 15) : (s[1 + i / 2] >> 4));
        *used = 1 + bytes;
    } else {
        if (!h || (size_t)h + 1 > len) return false;
        arc__zs_fse *ft = wt;   /* weights: accuracy at most 6 */
        size_t hb = arc__zs_fse_read(ft, s + 1, (size_t)h, 6, 255);
        if (!hb || hb >= (size_t)h) return false;
        const uint8_t *b = s + 1 + hb; size_t bl = (size_t)h - hb; int64_t off;
        if (!arc__zs_back_init(b, bl, &off)) return false;
        uint32_t s1 = arc__zs_back(b, bl, &off, ft->al), s2 = arc__zs_back(b, bl, &off, ft->al);
        for (;;) {
            if (nw >= 255) return false;
            w[nw++] = ft->sym[s1]; s1 = ft->base[s1] + arc__zs_back(b, bl, &off, ft->nb[s1]);
            if (off < 0) { if (nw >= 255) return false; w[nw++] = ft->sym[s2]; break; }
            if (nw >= 255) return false;
            w[nw++] = ft->sym[s2]; s2 = ft->base[s2] + arc__zs_back(b, bl, &off, ft->nb[s2]);
            if (off < 0) { if (nw >= 255) return false; w[nw++] = ft->sym[s1]; break; }
        }
        *used = 1 + (size_t)h;
    }
    uint32_t sum = 0;
    for (int i = 0; i < nw; i++) { if (w[i] > ARC__ZS_HUF_BITS) return false; if (w[i]) sum += 1u << (w[i] - 1); }
    if (!sum) return false;
    int maxb = arc__zs_hibit(sum) + 1;
    if (maxb > ARC__ZS_HUF_BITS) return false;
    uint32_t left = (1u << maxb) - sum;
    if (!left || (left & (left - 1))) return false;
    uint8_t bits[256]; int nsym = nw + 1;
    for (int i = 0; i < nw; i++) bits[i] = (uint8_t)(w[i] ? maxb + 1 - w[i] : 0);
    bits[nw] = (uint8_t)(maxb + 1 - (arc__zs_hibit(left) + 1));
    uint32_t count[ARC__ZS_HUF_BITS + 2] = { 0 }, idx[ARC__ZS_HUF_BITS + 2];
    for (int i = 0; i < nsym; i++) count[bits[i]]++;
    idx[maxb] = 0;
    for (int i = maxb; i >= 1; i--) {
        idx[i - 1] = idx[i] + count[i] * (1u << (maxb - i));
        if (idx[i - 1] > (1u << maxb)) return false;
        memset(t->nb + idx[i], i, idx[i - 1] - idx[i]);
    }
    if (idx[0] != (1u << maxb)) return false;
    for (int i = 0; i < nsym; i++) if (bits[i]) {
        uint32_t n = 1u << (maxb - bits[i]);
        memset(t->sym + idx[bits[i]], i, n); idx[bits[i]] += n;
    }
    t->maxb = maxb;
    return true;
}
static bool arc__zs_huf_stream(const arc__zs_huf *t, const uint8_t *s, size_t len, uint8_t *out, size_t want) {
    int64_t off; size_t k = 0; uint32_t mask = (1u << t->maxb) - 1;
    if (!arc__zs_back_init(s, len, &off)) return false;
    uint32_t st = arc__zs_back(s, len, &off, t->maxb);
    while (off > -t->maxb) {
        if (k >= want) return false;
        out[k++] = t->sym[st]; int nb = t->nb[st];
        st = ((st << nb) + arc__zs_back(s, len, &off, nb)) & mask;
    }
    return off == -t->maxb && k == want;
}

/* ---- sequences ---- */
static const uint32_t arc__zs_ll_base[36] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,18,20,22,24,28,32,40,48,64,128,256,512,1024,2048,4096,8192,16384,32768,65536 };
static const uint8_t arc__zs_ll_bits[36] = { 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,6,7,8,9,10,11,12,13,14,15,16 };
static const uint32_t arc__zs_ml_base[53] = { 3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,
    35,37,39,41,43,47,51,59,67,83,99,131,259,515,1027,2051,4099,8195,16387,32771,65539 };
static const uint8_t arc__zs_ml_bits[53] = { 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,4,5,7,8,9,10,11,12,13,14,15,16 };
static const int16_t arc__zs_ll_def[36] = { 4,3,2,2,2,2,2,2,2,2,2,2,2,1,1,1,2,2,2,2,2,2,2,2,2,3,2,1,1,1,1,1,-1,-1,-1,-1 };
static const int16_t arc__zs_ml_def[53] = { 1,4,3,2,2,2,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1,-1,-1 };
static const int16_t arc__zs_of_def[29] = { 1,1,1,1,1,1,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1 };

/* one table by its mode (0 predefined, 1 RLE, 2 FSE description, 3 repeat); returns bytes used or -1 */
static long arc__zs_table(arc__zs_fse *t, bool *have, int mode, const uint8_t *s, size_t len, const int16_t *def, int ndef, int defal, int max_al, int max_sym) {
    switch (mode) {
    case 0: if (!arc__zs_fse_build(t, def, ndef, defal)) return -1; *have = true; return 0;
    case 1: if (!len || s[0] > max_sym) return -1; arc__zs_fse_rle(t, s[0]); *have = true; return 1;
    case 2: { size_t u = arc__zs_fse_read(t, s, len, max_al, max_sym); if (!u) return -1; *have = true; return (long)u; }
    default: return *have ? 0 : -1;
    }
}

static bool arc__zs_put(arc__zs *z, size_t n) {
    if (z->len + n < z->len || (z->limit && z->len + n > z->limit)) return false;
    if (z->len + n <= z->cap) return true;
    size_t c = z->cap ? z->cap : 4096;
    while (c < z->len + n) c *= 2;
    if (z->limit && c > z->limit) c = z->limit;
    uint8_t *o = (uint8_t *)realloc(z->out, c);
    if (!o) return false;
    z->out = o; z->cap = c;
    return true;
}

static bool arc__zs_block(arc__zs *z, const uint8_t *s, size_t len) {
    /* literals */
    if (!len) return false;
    int ltype = s[0] & 3, sf = (s[0] >> 2) & 3; size_t regen, csize = 0, hl; int streams = 1;
    if (ltype < 2) {
        if (sf == 0 || sf == 2) { regen = s[0] >> 3; hl = 1; }
        else if (sf == 1) { if (len < 2) return false; regen = (s[0] >> 4) + ((size_t)s[1] << 4); hl = 2; }
        else { if (len < 3) return false; regen = (s[0] >> 4) + ((size_t)s[1] << 4) + ((size_t)s[2] << 12); hl = 3; }
    } else {
        int nb = sf < 2 ? 10 : sf == 2 ? 14 : 18; hl = sf < 2 ? 3 : (size_t)sf + 2; streams = sf == 0 ? 1 : 4;
        if (len < hl) return false;
        uint64_t v = 0; for (size_t i = 0; i < hl; i++) v |= (uint64_t)s[i] << (8 * i);
        v >>= 4; regen = (size_t)(v & ((1u << nb) - 1)); csize = (size_t)((v >> nb) & ((1u << nb) - 1));
    }
    if (regen > ARC__ZS_BLOCK) return false;
    size_t p = hl;
    if (ltype == 0) { if (p + regen > len) return false; memcpy(z->lit, s + p, regen); p += regen; }
    else if (ltype == 1) { if (p + 1 > len) return false; memset(z->lit, s[p], regen); p += 1; }
    else {
        if (p + csize > len) return false;
        const uint8_t *c = s + p; size_t cl = csize;
        if (ltype == 2) { size_t u; if (!arc__zs_huf_read(&z->huf, &z->wt, c, cl, &u)) return false; z->have_huf = true; c += u; cl -= u; }
        else if (!z->have_huf) return false;
        if (streams == 1) { if (!arc__zs_huf_stream(&z->huf, c, cl, z->lit, regen)) return false; }
        else {
            if (cl < 6) return false;
            size_t l1 = c[0] | (c[1] << 8), l2 = c[2] | (c[3] << 8), l3 = c[4] | (c[5] << 8);
            if (6 + l1 + l2 + l3 > cl) return false;
            size_t l4 = cl - 6 - l1 - l2 - l3, q = (regen + 3) / 4;
            if (q * 3 > regen) return false;
            const uint8_t *d = c + 6;
            if (!arc__zs_huf_stream(&z->huf, d, l1, z->lit, q) || !arc__zs_huf_stream(&z->huf, d + l1, l2, z->lit + q, q) ||
                !arc__zs_huf_stream(&z->huf, d + l1 + l2, l3, z->lit + 2 * q, q) ||
                !arc__zs_huf_stream(&z->huf, d + l1 + l2 + l3, l4, z->lit + 3 * q, regen - 3 * q)) return false;
        }
        p += csize;
    }
    /* sequences */
    if (p >= len) return false;
    size_t nseq = s[p++];
    if (nseq >= 128) {
        if (nseq < 255) { if (p >= len) return false; nseq = ((nseq - 128) << 8) + s[p++]; }
        else { if (p + 2 > len) return false; nseq = s[p] + ((size_t)s[p + 1] << 8) + 0x7F00; p += 2; }
    }
    size_t li = 0;
    if (nseq) {
        if (p >= len) return false;
        int modes = s[p++];
        if (modes & 3) return false;
        long u;
        if ((u = arc__zs_table(&z->ll, &z->have_ll, modes >> 6, s + p, len - p, arc__zs_ll_def, 36, 6, 9, 35)) < 0) return false;
        p += (size_t)u;
        if ((u = arc__zs_table(&z->of, &z->have_of, (modes >> 4) & 3, s + p, len - p, arc__zs_of_def, 29, 5, 8, 31)) < 0) return false;
        p += (size_t)u;
        if ((u = arc__zs_table(&z->ml, &z->have_ml, (modes >> 2) & 3, s + p, len - p, arc__zs_ml_def, 53, 6, 9, 52)) < 0) return false;
        p += (size_t)u;
        const uint8_t *b = s + p; size_t bl = len - p; int64_t off;
        if (!arc__zs_back_init(b, bl, &off)) return false;
        uint32_t sl = arc__zs_back(b, bl, &off, z->ll.al), so = arc__zs_back(b, bl, &off, z->of.al), sm = arc__zs_back(b, bl, &off, z->ml.al);
        for (size_t i = 0; i < nseq; i++) {
            int lc = z->ll.sym[sl], oc = z->of.sym[so], mc = z->ml.sym[sm];
            if (lc > 35 || mc > 52 || oc > 31) return false;
            uint32_t ov = (1u << oc) + arc__zs_back(b, bl, &off, oc);
            size_t ml = arc__zs_ml_base[mc] + arc__zs_back(b, bl, &off, arc__zs_ml_bits[mc]);
            size_t ll = arc__zs_ll_base[lc] + arc__zs_back(b, bl, &off, arc__zs_ll_bits[lc]);
            if (i + 1 < nseq) {
                sl = z->ll.base[sl] + arc__zs_back(b, bl, &off, z->ll.nb[sl]);
                sm = z->ml.base[sm] + arc__zs_back(b, bl, &off, z->ml.nb[sm]);
                so = z->of.base[so] + arc__zs_back(b, bl, &off, z->of.nb[so]);
            }
            uint32_t o;
            if (ov > 3) { o = ov - 3; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = o; }
            else {
                uint32_t k = ov + (ll == 0);
                if (k == 1) o = z->rep[0];
                else if (k == 2) { o = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = o; }
                else { o = k == 3 ? z->rep[2] : z->rep[0] - 1; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = o; }
            }
            if (li + ll > regen || !arc__zs_put(z, ll + ml)) return false;
            memcpy(z->out + z->len, z->lit + li, ll); z->len += ll; li += ll;
            if (!o || o > z->len) return false;
            uint8_t *dst = z->out + z->len; const uint8_t *src = dst - o;
            if (o >= ml) memcpy(dst, src, ml); else for (size_t j = 0; j < ml; j++) dst[j] = src[j];
            z->len += ml;
        }
        if (off != 0) return false;
    } else if (p != len) return false;
    if (!arc__zs_put(z, regen - li)) return false;
    memcpy(z->out + z->len, z->lit + li, regen - li); z->len += regen - li;
    return true;
}

static uint32_t arc__zs_u32(const uint8_t *s) { return (uint32_t)s[0] | ((uint32_t)s[1] << 8) | ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 24); }

uint8_t *arc__unzstd(const uint8_t *src, size_t n, size_t expect, size_t *out_n) {
    if (out_n) *out_n = 0;
    if (!src || n < 4) return NULL;
    arc__zs *z = (arc__zs *)calloc(1, sizeof *z);
    if (!z) return NULL;
    z->limit = expect;
    if (expect && !arc__zs_put(z, expect)) goto fail;
    size_t p = 0;
    while (p < n) {
        if (n - p < 4) goto fail;
        uint32_t magic = arc__zs_u32(src + p);
        if ((magic & 0xFFFFFFF0u) == 0x184D2A50u) {            /* skippable frame */
            if (n - p < 8) goto fail;
            uint32_t sz = arc__zs_u32(src + p + 4);
            if (sz > n - p - 8) goto fail;
            p += 8 + sz; continue;
        }
        if (magic != 0xFD2FB528u) goto fail;
        p += 4;
        if (p >= n) goto fail;
        int d = src[p++], fcs_flag = d >> 6, single = (d >> 5) & 1, check = (d >> 2) & 1, did = d & 3;
        if (d & 8) goto fail;
        size_t hdr = (size_t)(single ? 0 : 1) + (size_t)(did == 3 ? 4 : did) + (size_t)(fcs_flag == 0 ? single : fcs_flag == 1 ? 2 : fcs_flag == 2 ? 4 : 8);
        if (hdr > n - p) goto fail;
        size_t q = p + (single ? 0 : 1);
        for (int i = 0; i < (did == 3 ? 4 : did); i++) if (src[q + (size_t)i]) goto fail;   /* dictionaries aren't supported */
        p += hdr;
        z->rep[0] = 1; z->rep[1] = 4; z->rep[2] = 8;
        z->have_huf = z->have_ll = z->have_of = z->have_ml = false;
        for (;;) {
            if (n - p < 3) goto fail;
            uint32_t bh = (uint32_t)src[p] | ((uint32_t)src[p + 1] << 8) | ((uint32_t)src[p + 2] << 16); p += 3;
            int last = bh & 1, type = (bh >> 1) & 3; size_t bs = bh >> 3;
            if (type == 3 || bs > ARC__ZS_BLOCK) goto fail;
            if (type == 1) {
                if (p >= n || !arc__zs_put(z, bs)) goto fail;
                memset(z->out + z->len, src[p], bs); z->len += bs; p += 1;
            } else {
                if (bs > n - p) goto fail;
                if (type == 0) { if (!arc__zs_put(z, bs)) goto fail; memcpy(z->out + z->len, src + p, bs); z->len += bs; }
                else if (!arc__zs_block(z, src + p, bs)) goto fail;
                p += bs;
            }
            if (last) break;
        }
        if (check) { if (n - p < 4) goto fail; p += 4; }
    }
    {
        uint8_t *o = z->out; size_t len = z->len; free(z);
        if (!o) o = (uint8_t *)malloc(1);
        if (out_n) *out_n = len;
        return o;
    }
fail:
    free(z->out); free(z);
    return NULL;
}

/* ARC meshopt decoders (0.10.23): the vertex codec (versions 0 and 1) and the index codec (triangles, version 1) of
 * meshoptimizer, the formats of glTF's EXT_meshopt_compression / KHR_meshopt_compression. .arcm version 5 stores its
 * vertices, skin weights and indices this way (tools/mesh2arcm.py --meshopt). A plain-C port of the scalar decoders in
 * meshoptimizer's src/vertexcodec.cpp and src/indexcodec.cpp:
 *   MIT License, Copyright (c) 2016-2026 Arseny Kapoulkine (https://github.com/zeux/meshoptimizer).
 *
 *   bool arc__mo_vertices(dst, count, stride, src, n)   stride a multiple of 4, up to 256; false on damage
 *   bool arc__mo_indices(dst, count, src, n)            count a multiple of 3; u32 output; false on damage
 */

#define ARC__MO_BLOCK_BYTES 8192
#define ARC__MO_BLOCK_MAX 256
#define ARC__MO_GROUP 16
#define ARC__MO_GROUP_LIMIT 24

static const int arc__mo_bits0[4] = { 0, 2, 4, 8 }, arc__mo_bits1[5] = { 0, 1, 2, 4, 8 };

static size_t arc__mo_block_size(size_t stride) {
    size_t r = (ARC__MO_BLOCK_BYTES / stride) & ~(size_t)(ARC__MO_GROUP - 1);
    return r < ARC__MO_BLOCK_MAX ? r : ARC__MO_BLOCK_MAX;
}
/* one group of 16 deltas at `bits` each; all-ones values are escapes to a full byte after the packed ones */
static const uint8_t *arc__mo_group(const uint8_t *data, uint8_t *out, int bits) {
    if (bits == 0) { memset(out, 0, ARC__MO_GROUP); return data; }
    if (bits == 8) { memcpy(out, data, ARC__MO_GROUP); return data + ARC__MO_GROUP; }
    const uint8_t *extra = data + ARC__MO_GROUP * bits / 8; int k = 0;
    for (int by = 0; by < ARC__MO_GROUP * bits / 8; by++) {
        uint8_t b = data[by];
        if (bits == 1) {   /* 1-bit groups store their values least significant bit first */
            for (int i = 0; i < 8; i++) { uint8_t e = (b >> i) & 1; out[k++] = e == 1 ? *extra++ : e; }
        } else {
            for (int i = 0; i < 8 / bits; i++) {
                uint8_t e = (uint8_t)((b >> (8 - bits * (i + 1))) & ((1 << bits) - 1));
                out[k++] = e == (1 << bits) - 1 ? *extra++ : e;
            }
        }
    }
    return extra;
}
static const uint8_t *arc__mo_bytes(const uint8_t *data, const uint8_t *end, uint8_t *out, size_t size, const int *bits) {
    size_t hs = (size / ARC__MO_GROUP + 3) / 4;
    if ((size_t)(end - data) < hs) return NULL;
    const uint8_t *hdr = data; data += hs;
    for (size_t i = 0; i < size; i += ARC__MO_GROUP) {
        if ((size_t)(end - data) < ARC__MO_GROUP_LIMIT) return NULL;
        size_t g = i / ARC__MO_GROUP;
        data = arc__mo_group(data, out + i, bits[(hdr[g / 4] >> ((g % 4) * 2)) & 3]);
    }
    return data;
}
static const uint8_t *arc__mo_block(const uint8_t *data, const uint8_t *end, uint8_t *vout, size_t count, size_t stride,
                                    uint8_t last[256], const uint8_t *channels, int version) {
    uint8_t buf[ARC__MO_BLOCK_MAX * 4];
    size_t aligned = (count + ARC__MO_GROUP - 1) & ~(size_t)(ARC__MO_GROUP - 1);
    size_t cs = version == 0 ? 0 : stride / 4;
    if ((size_t)(end - data) < cs) return NULL;
    const uint8_t *control = data; data += cs;
    for (size_t k = 0; k < stride; k += 4) {
        uint8_t cb = version == 0 ? 0 : control[k / 4];
        for (size_t j = 0; j < 4; j++) {
            int ctrl = (cb >> (j * 2)) & 3;
            if (ctrl == 3) { if ((size_t)(end - data) < count) return NULL; memcpy(buf + j * count, data, count); data += count; }
            else if (ctrl == 2) memset(buf + j * count, 0, count);
            else {
                uint8_t tmp[ARC__MO_BLOCK_MAX];   /* decoded at the group-aligned length, kept at count */
                data = arc__mo_bytes(data, end, tmp, aligned, version == 0 ? arc__mo_bits0 : arc__mo_bits1 + ctrl);
                if (!data) return NULL;
                memcpy(buf + j * count, tmp, count);
            }
        }
        int ch = version == 0 ? 0 : channels[k / 4];
        int kind = ch & 3, size = kind == 0 ? 1 : kind == 1 ? 2 : 4, rot = (32 - (ch >> 4)) & 31;
        if (kind == 3) return NULL;
        const uint8_t *b = buf; const uint8_t *lv = last + k;
        for (int sub = 0; sub < 4; sub += size) {
            uint32_t p = 0;
            for (int j = 0; j < size; j++) p |= (uint32_t)lv[j] << (8 * j);
            for (size_t i = 0; i < count; i++) {
                uint32_t v = 0;
                for (int j = 0; j < size; j++) v |= (uint32_t)b[i + count * (size_t)j] << (8 * j);
                if (kind == 2) v = (rot ? ((v << rot) | (v >> (32 - rot))) : v) ^ p;
                else {
                    uint32_t mask = size == 1 ? 0xFFu : 0xFFFFu;
                    v = ((((0u - (v & 1)) ^ (v >> 1)) & mask) + p) & mask;   /* un-zigzag, add the previous */
                }
                for (int j = 0; j < size; j++) vout[i * stride + k + (size_t)sub + (size_t)j] = (uint8_t)(v >> (8 * j));
                p = v;
            }
            b += count * (size_t)size; lv += size;
        }
    }
    memcpy(last, vout + stride * (count - 1), stride);
    return data;
}
bool arc__mo_vertices(uint8_t *dst, size_t count, size_t stride, const uint8_t *src, size_t n) {
    if (!dst || !src || !count || !stride || stride > 256 || stride % 4 || n < 1 || (src[0] & 0xF0) != 0xA0) return false;
    int version = src[0] & 15;
    if (version > 1) return false;
    const uint8_t *data = src + 1, *end = src + n;
    size_t tail = stride + (version == 0 ? 0 : stride / 4), tmin = version == 0 ? 32 : 24, tpad = tail < tmin ? tmin : tail;
    if ((size_t)(end - data) < tpad) return false;
    uint8_t last[256]; memcpy(last, end - tail, stride);
    const uint8_t *channels = version == 0 ? NULL : end - tail + stride;
    size_t bs = arc__mo_block_size(stride);
    for (size_t at = 0; at < count; ) {
        size_t c = at + bs < count ? bs : count - at;
        data = arc__mo_block(data, end, dst + at * stride, c, stride, last, channels, version);
        if (!data) return false;
        at += c;
    }
    return (size_t)(end - data) == tpad;
}

/* ---- triangles ---- */
static uint32_t arc__mo_vbyte(const uint8_t **d, const uint8_t *end) {
    const uint8_t *p = *d; if (p >= end) return 0;
    uint8_t lead = *p++; uint32_t r = lead & 127, sh = 7;
    if (lead >= 128) for (int i = 0; i < 4 && p < end; i++) { uint8_t g = *p++; r |= (uint32_t)(g & 127) << sh; sh += 7; if (g < 128) break; }
    *d = p; return r;
}
static uint32_t arc__mo_index(const uint8_t **d, const uint8_t *end, uint32_t last) {
    uint32_t v = arc__mo_vbyte(d, end);
    return last + ((v >> 1) ^ (0u - (v & 1)));
}
bool arc__mo_indices(uint32_t *dst, size_t count, const uint8_t *src, size_t n) {
    if (!dst || !src || count % 3 || n < 1 + count / 3 + 16 || (src[0] & 0xF0) != 0xE0) return false;
    int version = src[0] & 15;
    if (version > 1) return false;
    uint32_t ef[16][2], vf[16]; memset(ef, 0xFF, sizeof ef); memset(vf, 0xFF, sizeof vf);
    size_t eo = 0, vo = 0; uint32_t next = 0, last = 0; int fecmax = version >= 1 ? 13 : 15;
    const uint8_t *code = src + 1, *code_end = code + count / 3, *data = code_end, *safe = src + n - 16, *aux = safe;
    #define ARC__MO_PV(v, cond) do { vf[vo] = (v); vo = (vo + (size_t)(cond)) & 15; } while (0)
    #define ARC__MO_PE(x, y) do { ef[eo][0] = (x); ef[eo][1] = (y); eo = (eo + 1) & 15; } while (0)
    while (code < code_end) {
        uint8_t ct = *code++; uint32_t a, b, c;
        if (ct < 0xF0) {
            int fe = ct >> 4, fec = ct & 15;
            a = ef[(eo - 1 - (size_t)fe) & 15][0]; b = ef[(eo - 1 - (size_t)fe) & 15][1];
            if (fec < fecmax) {
                uint32_t cf = vf[(vo - 1 - (size_t)fec) & 15];
                c = fec == 0 ? next : cf; next += fec == 0;
                ARC__MO_PV(c, fec == 0);
            } else {
                if (data > safe) return false;
                last = c = fec != 15 ? last + (uint32_t)(fec * 2 - 27) : arc__mo_index(&data, safe, last);
                ARC__MO_PV(c, 1);
            }
            ARC__MO_PE(c, b); ARC__MO_PE(a, c);
        } else if (ct < 0xFE) {
            uint8_t ca = aux[ct & 15]; int feb = ca >> 4, fec = ca & 15;
            a = next++;
            uint32_t bf = vf[(vo - (size_t)feb) & 15]; b = feb == 0 ? next : bf; next += feb == 0;
            uint32_t cf = vf[(vo - (size_t)fec) & 15]; c = fec == 0 ? next : cf; next += fec == 0;
            ARC__MO_PV(a, 1); ARC__MO_PV(b, feb == 0); ARC__MO_PV(c, fec == 0);
            ARC__MO_PE(b, a); ARC__MO_PE(c, b); ARC__MO_PE(a, c);
        } else {
            if (data > safe) return false;
            uint8_t ca = *data++; int fea = ct == 0xFE ? 0 : 15, feb = ca >> 4, fec = ca & 15;
            if (ca == 0) next = 0;
            a = fea == 0 ? next++ : 0;
            b = feb == 0 ? next++ : vf[(vo - (size_t)feb) & 15];
            c = fec == 0 ? next++ : vf[(vo - (size_t)fec) & 15];
            if (fea == 15) last = a = arc__mo_index(&data, safe, last);
            if (feb == 15) last = b = arc__mo_index(&data, safe, last);
            if (fec == 15) last = c = arc__mo_index(&data, safe, last);
            ARC__MO_PV(a, 1); ARC__MO_PV(b, feb == 0 || feb == 15); ARC__MO_PV(c, fec == 0 || fec == 15);
            ARC__MO_PE(b, a); ARC__MO_PE(c, b); ARC__MO_PE(a, c);
        }
        *dst++ = a; *dst++ = b; *dst++ = c;
    }
    #undef ARC__MO_PV
    #undef ARC__MO_PE
    return data == safe;
}

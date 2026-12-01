"""ASTC 4x4 encoding for ARC (0.10.22): the phone format of a texture, written next to its BC one.

    import texastc; data = texastc.encode_level(img_rgba_uint8)        # (N blocks x 16 bytes)

ARC's ASTC blocks are one kind each (so src/arc_texc.c can decode them on the CPU too):
  opaque texels  single partition, colour endpoint mode 8 (RGB direct), 4x4 weights of 16 levels, endpoints of 192
                 levels (trit + 6 bits, the largest range the 47 remaining bits hold);
  any alpha      mode 12 (RGBA direct), 4x4 weights of 8 levels, endpoints again of 192 levels (61 of 63 bits).
Endpoints come from the colours' principal axis, then least-squares refits for the chosen weights. The quality is
about BC7 mode 6's for opaque blocks and well above BC3's for blocks with alpha. Bit layout and value tables follow the
Khronos ASTC specification; tests/astc_test.py checks the blocks against an independent decoder (texture2ddecoder).
"""
import numpy as np

import texcompress as tc

# ---- integer sequence encoding (ISE) with trits: 5 values share 8 trit bits ----

def _trits_of(T):
    """the five trits that 8 bits T stand for (the specification's decoding)"""
    b = lambda v, i: (v >> i) & 1
    if (T >> 2) & 7 == 7:
        C = (((T >> 5) & 7) << 2) | (T & 3); t4 = t3 = 2
    else:
        C = T & 31
        if (T >> 5) & 3 == 3: t4 = 2; t3 = b(T, 7)
        else: t4 = b(T, 7); t3 = (T >> 5) & 3
    if C & 3 == 3:
        t2 = 2; t1 = b(C, 4); t0 = (b(C, 3) << 1) | (b(C, 2) & (1 - b(C, 3)))
    elif (C >> 2) & 3 == 3:
        t2 = 2; t1 = 2; t0 = C & 3
    else:
        t2 = b(C, 4); t1 = (C >> 2) & 3; t0 = (b(C, 1) << 1) | (b(C, 0) & (1 - b(C, 1)))
    return (t0, t1, t2, t3, t4)


TRIT_DECODE = [_trits_of(T) for T in range(256)]
TRIT_ENCODE = {}
for _T in range(256):
    TRIT_ENCODE.setdefault(TRIT_DECODE[_T], _T)
assert len(TRIT_ENCODE) == 243


def ise_trits(values, nbits):
    """values (each t * 2^nbits + m, t < 3) -> list of bits, LSB first, as ASTC lays them out"""
    out = []
    put = lambda v, n: out.extend((v >> i) & 1 for i in range(n))
    for g in range(0, len(values), 5):
        grp = list(values[g:g + 5]); cnt = len(grp)
        tr = [v >> nbits for v in grp] + [0] * (5 - cnt)
        T = TRIT_ENCODE[tuple(tr)]
        ms = [v & ((1 << nbits) - 1) for v in grp]
        layout = [(0, 2), (2, 2), (4, 1), (5, 2), (7, 1)]      # T bits after each value: T[1:0], T[3:2], T[4], T[6:5], T[7]
        for k in range(cnt):
            put(ms[k], nbits); lo, n = layout[k]; put(T >> lo, n)
    return out


def ise_trit_bits(n, nbits): return n * nbits + (n * 8 + 4) // 5


# ---- value tables (unquantisation, as the specification defines it for trit + 6 bits and for pure bits) ----

# 192-level endpoint values (trit + 6 bits) -> 8-bit, in level order (level = trit * 64 + bits). Measured once by
# decoding blocks of each level with texture2ddecoder (tests/astc_test.py re-checks it); the same table is in src/arc_texc.c.
UNQ192 = np.array([
    0, 255, 4, 251, 8, 247, 12, 243, 16, 239, 20, 235, 24, 231, 28, 227, 32, 223, 36, 219, 40, 215, 44, 211,
    48, 207, 52, 203, 56, 199, 60, 195, 64, 191, 68, 187, 72, 183, 76, 179, 80, 175, 84, 171, 88, 167, 92, 163,
    96, 159, 100, 155, 104, 151, 108, 147, 112, 143, 116, 139, 120, 135, 124, 131, 1, 254, 5, 250, 9, 246, 13, 242,
    17, 238, 21, 234, 25, 230, 29, 226, 33, 222, 37, 218, 41, 214, 45, 210, 49, 206, 53, 202, 57, 198, 61, 194,
    65, 190, 69, 186, 73, 182, 77, 178, 81, 174, 85, 170, 89, 166, 93, 162, 97, 158, 101, 154, 105, 150, 109, 146,
    113, 142, 117, 138, 121, 134, 125, 130, 2, 253, 6, 249, 10, 245, 14, 241, 18, 237, 22, 233, 26, 229, 30, 225,
    34, 221, 38, 217, 42, 213, 46, 209, 50, 205, 54, 201, 58, 197, 62, 193, 66, 189, 70, 185, 74, 181, 78, 177,
    82, 173, 86, 169, 90, 165, 94, 161, 98, 157, 102, 153, 106, 149, 110, 145, 114, 141, 118, 137, 122, 133, 126, 129])


def unquant_weight_bits(nbits):
    out = []
    for x in range(1 << nbits):
        if nbits == 4: v = (x << 2) | (x >> 2)
        elif nbits == 3: v = (x << 3) | x
        elif nbits == 2: v = (x << 4) | (x << 2) | x
        else: raise ValueError(nbits)
        out.append(v + 1 if v > 32 else v)
    return out


def block(cem, vals, weights, wbits):
    """one 128-bit block (16 bytes): single partition, 4x4 weights of wbits bits, endpoints vals as 192-level ISE"""
    mode = {4: 578, 3: 83}[wbits]
    bits = [(mode >> i) & 1 for i in range(11)] + [0, 0] + [(cem >> i) & 1 for i in range(4)]
    bits += ise_trits(list(vals), 6)
    wstream = []
    for w in weights: wstream += [(w >> i) & 1 for i in range(wbits)]
    out = [0] * 128
    out[:len(bits)] = bits
    for k, b in enumerate(wstream): out[127 - k] = b
    assert len(bits) + len(wstream) <= 128
    return bytes(sum(out[8 * B + i] << i for i in range(8)) for B in range(16))


# ---- the encoder ----

W16 = np.array(unquant_weight_bits(4)); W8 = np.array(unquant_weight_bits(3))
ORDER = np.argsort(UNQ192, kind='stable')               # levels sorted by value
NEAREST = np.array([int(np.argmin(np.abs(UNQ192 - v))) for v in range(256)])   # 8-bit value -> nearest level


def interp(e0, e1, w):
    """unquantised 8-bit endpoints (N,C), weights 0..64 (N,16) -> decoded 8-bit texels (N,16,C): ASTC LDR's 16-bit
    result, then to 8 bits with rounding (what texture2ddecoder gives; a GPU returns the 16-bit value as a float)"""
    a = e0[:, None, :].astype(np.int64) * 257; b = e1[:, None, :].astype(np.int64) * 257
    c = (a * (64 - w[..., None]) + b * w[..., None] + 32) >> 6          # the 16-bit value the GPU returns / 65535
    return (c * 255 + 32768) >> 16


def _assign(X, l0, l1, W):
    """levels (N,C) -> weight indices (N,16), squared error (N,)"""
    e0, e1 = UNQ192[l0], UNQ192[l1]
    pal = interp(e0, e1, np.broadcast_to(W, (len(X), len(W))))          # N,K,C
    d = ((X[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1)          # N,16,K
    idx = d.argmin(-1)
    return idx, np.take_along_axis(d, idx[..., None], -1)[..., 0].sum(1)


def _q(e): return NEAREST[np.clip(np.round(e), 0, 255).astype(np.int64)]


def _step(l, d):
    """the level whose value is the next one up (d = +1) or down (d = -1) from level l"""
    rank = np.argsort(ORDER)[l]
    return ORDER[np.clip(rank + d, 0, 191)]


def encode_blocks(blocks, alpha):
    """blocks (N,16,C) uint8 (C = 3, or 4 with alpha) -> (levels e0 (N,C), e1 (N,C), weight indices (N,16))"""
    X = blocks.astype(np.float64); C = X.shape[2]; W = W8 if alpha else W16
    w1 = np.ones(X.shape[:2])
    m, v = tc.principal_axis(X, w1)
    t = ((X - m[:, None]) * v[:, None]).sum(-1)
    l0, l1 = _q(m + t.min(1)[:, None] * v), _q(m + t.max(1)[:, None] * v)
    idx, err = _assign(X, l0, l1, W)
    a_of = 1.0 - W / 64.0
    for _ in range(3):                                   # least-squares refits for the chosen weights
        f0, f1, ok = tc.lsq_endpoints(X, w1, a_of[idx])
        n0 = np.where(ok[:, None], _q(f0), l0); n1 = np.where(ok[:, None], _q(f1), l1)
        i2, e2 = _assign(X, n0, n1, W); b = e2 < err
        l0, l1, idx, err = np.where(b[:, None], n0, l0), np.where(b[:, None], n1, l1), np.where(b[:, None], i2, idx), np.where(b, e2, err)
    for _ in range(2):                                   # one value up or down on each endpoint channel
        for which in (0, 1):
            for ch in range(C):
                for d in (-1, 1):
                    n0, n1 = l0.copy(), l1.copy()
                    tgt = n0 if which == 0 else n1
                    tgt[:, ch] = _step(tgt[:, ch], d)
                    i2, e2 = _assign(X, n0, n1, W); b = e2 < err
                    if b.any():
                        l0, l1, idx, err = np.where(b[:, None], n0, l0), np.where(b[:, None], n1, l1), np.where(b[:, None], i2, idx), np.where(b, e2, err)
    # modes 8 and 12 swap the endpoints (blue contraction) when e1's RGB sum is below e0's: order them so it never is
    s0, s1 = UNQ192[l0[:, :3]].sum(1), UNQ192[l1[:, :3]].sum(1)
    sw = s1 < s0
    l0, l1 = np.where(sw[:, None], l1, l0), np.where(sw[:, None], l0, l1)
    idx = np.where(sw[:, None], len(W) - 1 - idx, idx)
    return l0, l1, idx


def encode_level(img):
    """HxWx4 uint8 image -> ASTC 4x4 blocks (bytes): mode 8 for opaque blocks, mode 12 for blocks with alpha"""
    blocks = tc.to_blocks(img)
    N = len(blocks); out = bytearray(16 * N)
    has_a = (blocks[..., 3] < 255).any(1)
    for alpha in (False, True):
        sel = np.where(has_a == alpha)[0]
        if not len(sel): continue
        b = blocks[sel] if alpha else blocks[sel][..., :3]
        l0, l1, idx = encode_blocks(b, alpha)
        cem, wbits = (12, 3) if alpha else (8, 4)
        for k, i in enumerate(sel):
            vals = [int(x) for pair in zip(l0[k], l1[k]) for x in pair]   # r0 r1 g0 g1 b0 b1 [a0 a1]
            out[16 * i:16 * i + 16] = block(cem, vals, [int(x) for x in idx[k]], wbits)
    return bytes(out)


# ---- the decoder (ARC's own blocks only, as src/arc_texc.c), for quality numbers and checks ----

def decode_blocks_astc(data):
    """ASTC 4x4 blocks written by encode_level -> (N,16,4) uint8"""
    b = np.frombuffer(data, np.uint8).reshape(-1, 16)
    N = len(b); out = np.zeros((N, 16, 4), np.int64)
    bits = np.unpackbits(b, axis=1, bitorder='little').astype(np.int64)     # N,128
    cem = bits[:, 13:17] @ (1 << np.arange(4))
    for alpha, c, wb, nv in ((False, 8, 4, 6), (True, 12, 3, 8)):
        sel = np.where(cem == c)[0]
        if not len(sel): continue
        bb = bits[sel]
        vals = np.zeros((len(sel), nv), np.int64); pos = 17
        layout = [(0, 2), (2, 2), (4, 1), (5, 2), (7, 1)]
        for g in range(0, nv, 5):
            cnt = min(5, nv - g); T = np.zeros(len(sel), np.int64); ms = []
            for k in range(cnt):
                ms.append(bb[:, pos:pos + 6] @ (1 << np.arange(6))); pos += 6
                lo, n = layout[k]; T |= (bb[:, pos:pos + n] @ (1 << np.arange(n))) << lo; pos += n
            tr = np.array(TRIT_DECODE)[T]
            for k in range(cnt): vals[:, g + k] = tr[:, k] * 64 + ms[k]
        u = UNQ192[vals]
        e0, e1 = u[:, 0::2], u[:, 1::2]
        W = W8 if alpha else W16
        ws = bb[:, ::-1]                                                    # weight stream from the top bit down
        widx = np.stack([ws[:, wb * t: wb * t + wb] @ (1 << np.arange(wb)) for t in range(16)], 1)
        px = interp(e0, e1, W[widx])
        out[sel, :, :px.shape[2]] = px
        if not alpha: out[sel, :, 3] = 255
    return out.astype(np.uint8)


def decode_level(data, w, h):
    return tc.from_blocks(decode_blocks_astc(data), w, h)

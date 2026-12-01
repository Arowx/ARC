"""Rate-distortion optimisation (RDO) for ARC's block-compressed textures (0.10.21).

texcompress.py --rdo [LAMBDA] runs this after encoding. Each block may give up a little accuracy to repeat bytes the
compressor has just seen, so Zstd (or zlib) finds long matches and the file shrinks. The .arct format and what the
GPU reads are unchanged: an RDO texture is an ordinary BC texture whose blocks happen to repeat.

For every block, three choices are costed as  error + lambda * bits:
  own       the block as encoded (8 bits a byte, a literal);
  whole     a copy of a recent block's bytes (one match: about 20 bits, 12 when it repeats the last distance);
  selectors a recent block's index bits with endpoints refitted for this block (the endpoint bytes are literal, the
            index bytes one match). BC1, BC4 (and so BC3, BC5) and BC7 mode 6 all have their index bits in one run.
A block whose own bytes already appeared earlier (anywhere) is costed as the match it already is, so RDO never
breaks repeats the compressor would have found anyway. "Recent" means the WINDOW blocks before it in the row and five blocks around the one above. Error is the summed
squared error over the block's texels and channels; smooth blocks count their error 4x (banding shows there first).
LAMBDA 0 does nothing; 0.5 gentle, 1 the default, 2-4 strong (bigger savings, softer detail). It is scaled per format
(x16 for BC1 blocks, x6 for BC4 blocks (BC3's alpha, BC5's channels), x4 for BC7). Measured on five 512x512 template textures (wall, road, felt, floor, grass),
size after Zstd 19 and PSNR:
  BC1 (43.0 dB):  0.5 -> 22% smaller, 42.4 dB;  1 -> 34%, 41.6 dB;  2 -> 46%, 40.5 dB;  4 -> 56%, 39.2 dB
  BC7 (51.0 dB):  0.5 -> 12% smaller, 49.2 dB;  1 -> 23%, 47.6 dB;  2 -> 34%, 45.7 dB;  4 -> 45%, 43.5 dB
Encoding takes about 3 s per 512x512 level in Python.
"""
import numpy as np

import texcompress as tc

WINDOW = 24
BITS_MATCH, BITS_REPEAT = 20.0, 12.0
A4 = np.array([1.0, 0.0, 2 / 3, 1 / 3])                     # BC1 4-colour weights of e0 per index
A8 = np.array([1.0, 0.0] + [(8 - k) / 7 for k in range(2, 8)])  # BC4 8-value weights of a0 per index
A16 = 1.0 - tc.W4 / 64.0                                     # BC7 weights of e0 per index


# ---- one kind of 8- or 16-byte unit: decode, read its indices, refit endpoints for given indices ----

class Unit:
    def __init__(self, kind, src, four=False, alpha=False):
        """kind 'bc1' | 'bc4' | 'bc7'; src (N,16,C) uint8 target texels. bc1: four = always 4-colour (BC3's colour),
        alpha = compare alpha too (BC1 with cut-outs: texels under 128 must decode transparent)."""
        self.kind, self.four, self.alpha = kind, four, alpha
        self.src = src.astype(np.float64)
        self.bytes = 16 if kind == 'bc7' else 8
        self.ep_bytes = {'bc1': 4, 'bc4': 2, 'bc7': 9}[kind]   # bytes before the index run (bc7: byte 8 is mixed)

    def decode(self, b):
        if self.kind == 'bc1':
            p = tc.decode_bc1_blocks(b, self.four)
            if self.alpha: return p.astype(np.float64)
            return p[..., :3].astype(np.float64)
        if self.kind == 'bc4': return tc.decode_bc4_blocks(b)[..., None].astype(np.float64)
        return tc.decode_bc7_mode6(b).astype(np.float64)

    def err(self, dec, src=None):
        s = self.src if src is None else src
        d = s - dec
        if self.kind == 'bc1' and self.alpha:   # cut-outs: a transparent texel's colour doesn't matter, its alpha does
            t = s[..., 3] < 128
            d[..., :3] = np.where(t[..., None], 0.0, d[..., :3])
            d[..., 3] = np.where(t, dec[..., 3], 255.0 - dec[..., 3])
        return (d * d).sum((1, 2))

    def indices(self, b):
        if self.kind == 'bc1':
            bits = sum(b[:, 4 + k].astype(np.int64) << (8 * k) for k in range(4))
            return (bits[:, None] >> (2 * np.arange(16))) & 3
        if self.kind == 'bc4':
            bits = sum(b[:, 2 + k].astype(np.int64) << (8 * k) for k in range(6))
            return (bits[:, None] >> (3 * np.arange(16))) & 7
        hi = sum(b[:, 8 + k].astype(np.uint64) << np.uint64(8 * k) for k in range(8))
        idx = np.zeros((len(b), 16), np.int64)
        idx[:, 0] = ((hi >> np.uint64(1)) & np.uint64(7)).astype(np.int64)
        for i in range(1, 16): idx[:, i] = ((hi >> np.uint64(4 + 4 * (i - 1))) & np.uint64(15)).astype(np.int64)
        return idx

    def refit(self, cand):
        """cand (N, bytes): another block's bytes for each target block -> (new bytes, error); error inf where the
        candidate's indices can't be kept (its mode differs, or the refitted endpoints would flip the order)"""
        N = len(cand); out = cand.copy(); idx = self.indices(cand)
        X = self.src
        if self.kind == 'bc1':
            c0 = cand[:, 0].astype(np.int64) | (cand[:, 1].astype(np.int64) << 8)
            c1 = cand[:, 2].astype(np.int64) | (cand[:, 3].astype(np.int64) << 8)
            okm = np.ones(N, bool) if self.four else (c0 > c1)
            if self.alpha: okm &= (X[..., 3] >= 128).all(1)     # only opaque targets take 4-colour indices
            f0, f1, ok = tc.lsq_endpoints(X[..., :3], np.ones(X.shape[:2]), A4[idx])
            q0, q1 = tc.quant565(f0), tc.quant565(f1)
            n0, n1 = tc.pack565(q0), tc.pack565(q1)
            eq = n0 == n1
            n0 = np.where(eq & (n0 < 65535), n0 + 1, n0)        # equal endpoints would mean 3-colour mode
            good = okm & ok & ((n0 > n1) | (self.four & (n0 >= n1)))
            out[:, 0], out[:, 1], out[:, 2], out[:, 3] = n0 & 255, n0 >> 8, n1 & 255, n1 >> 8
        elif self.kind == 'bc4':
            okm = cand[:, 0] > cand[:, 1]
            f0, f1, ok = tc.lsq_endpoints(X, np.ones(X.shape[:2]), A8[idx])
            a0, a1 = np.round(f0[:, 0]).astype(np.int64), np.round(f1[:, 0]).astype(np.int64)
            a0 = np.where((a0 == a1) & (a0 < 255), a0 + 1, a0)
            good = okm & ok & (a0 > a1)
            out[:, 0], out[:, 1] = np.clip(a0, 0, 255), np.clip(a1, 0, 255)
        else:
            f0, f1, ok = tc.lsq_endpoints(X, np.ones(X.shape[:2]), A16[idx])
            c0, p0, _ = tc.bc7_quant(f0); c1, p1, _ = tc.bc7_quant(f1)
            out = tc.pack_bc7(c0, c1, p0, p1, idx)
            good = ok
        e = self.err(self.decode(out))
        return out, np.where(good, e, np.inf)


def smooth_weight(src):
    """4 for flat blocks (largest channel spread under 12), 1 for busy ones, a ramp between"""
    spread = (src.max(1) - src.min(1)).max(1).astype(np.float64)
    return 1.0 + 3.0 * np.clip((24.0 - spread) / 12.0, 0.0, 1.0)


def optimise(unit, enc, bw, lam, window=WINDOW):
    """enc (N, bytes) encoded blocks in raster order, bw blocks per row -> new (N, bytes)"""
    N = len(enc)
    if lam <= 0 or N < 2: return enc
    lam = lam * SCALE[unit.kind]
    offs = sorted(set(range(1, window + 1)) | {bw + d for d in (-2, -1, 0, 1, 2) if bw + d > window})
    K = len(offs); kpos = {o: i for i, o in enumerate(offs)}
    dec0 = unit.decode(enc); e0 = unit.err(dec0)
    wgt = smooth_weight(unit.src)
    # tables over offsets: Ew[i, k] = error of block i given block (i - offs[k])'s bytes; Es / Ns: its indices refitted
    Ew = np.full((N, K), np.inf); Es = np.full((N, K), np.inf); Ns = np.zeros((N, K, unit.bytes), np.uint8)
    for k, o in enumerate(offs):
        if o >= N: continue
        tgt = np.arange(o, N)
        Ew[tgt, k] = unit.err(dec0[tgt - o], unit.src[tgt])
        sub = Unit(unit.kind, unit.src[tgt].astype(np.uint8), unit.four, unit.alpha)
        nb, ne = sub.refit(enc[tgt - o])
        Es[tgt, k] = ne; Ns[tgt, k] = nb
    lit = 8.0 * unit.bytes; lit_ep = 8.0 * unit.ep_bytes
    out = enc.copy()
    whole_from = np.arange(N); sel_from = np.arange(N)           # -1: none
    last_dist = 0
    seen = {}                                                    # output bytes -> last block index with them
    for i in range(N):
        own = out[i].tobytes()
        own_rate = (BITS_REPEAT if i - seen[own] == last_dist else BITS_MATCH) if own in seen else lit   # already a repeat
        best_j = e0[i] * wgt[i] + lam * own_rate; choice = None
        lo = max(0, i - window)
        cand_js = list(range(i - 1, lo - 1, -1)) + [i - o for o in offs if o > window and i - o >= 0]
        seen_w, seen_s = set(), set()
        for j in cand_js:
            d = i - j
            rate = BITS_REPEAT if d == last_dist else BITS_MATCH
            m = whole_from[j]
            if m >= 0 and m not in seen_w and (i - m) in kpos:
                seen_w.add(m)
                c = Ew[i, kpos[i - m]] * wgt[i] + lam * rate
                if c < best_j: best_j, choice = c, ('w', j, m, d)
            m = sel_from[j]
            if m >= 0 and m not in seen_s and (i - m) in kpos:
                seen_s.add(m)
                c = Es[i, kpos[i - m]] * wgt[i] + lam * (lit_ep + rate)
                if c < best_j: best_j, choice = c, ('s', j, m, d)
        if choice is None:
            if own in seen: last_dist = i - seen[own]
            seen[own] = i; continue
        kind, j, m, d = choice
        if kind == 'w':
            out[i] = out[j]; whole_from[i] = whole_from[j]; sel_from[i] = sel_from[j]
        else:
            out[i] = Ns[i, kpos[i - m]]; whole_from[i] = -1; sel_from[i] = m
        last_dist = d
        seen[out[i].tobytes()] = i
    return out


SCALE = {'bc1': 16.0, 'bc4': 6.0, 'bc7': 4.0}   # per unit kind: about the same error budget per channel


def rdo_level(img, fmt, data, lam, window=WINDOW):
    """one encoded mip level (bytes) of image img (HxWx4) -> RDO'd bytes; lam as given to --rdo"""
    if lam <= 0: return data
    h, w = img.shape[:2]; bw = (w + 3) // 4
    blocks = tc.to_blocks(img)
    bb = tc.BLOCK_BYTES[fmt]
    enc = np.frombuffer(data, np.uint8).reshape(-1, bb).copy()
    if fmt == 1:
        alpha = bool((blocks[..., 3] < 128).any())
        return optimise(Unit('bc1', blocks if alpha else blocks[..., :3], alpha=alpha), enc, bw, lam, window).tobytes()
    if fmt == 3:
        a = optimise(Unit('bc4', blocks[..., 3:4]), enc[:, :8].copy(), bw, lam, window)
        c = optimise(Unit('bc1', blocks[..., :3], four=True), enc[:, 8:].copy(), bw, lam, window)
        return np.concatenate([a, c], 1).tobytes()
    if fmt == 4:
        return optimise(Unit('bc4', blocks[..., 0:1]), enc, bw, lam, window).tobytes()
    if fmt == 5:
        x = optimise(Unit('bc4', blocks[..., 0:1]), enc[:, :8].copy(), bw, lam, window)
        y = optimise(Unit('bc4', blocks[..., 1:2]), enc[:, 8:].copy(), bw, lam, window)
        return np.concatenate([x, y], 1).tobytes()
    return optimise(Unit('bc7', blocks), enc, bw, lam, window).tobytes()

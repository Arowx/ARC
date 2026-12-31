#!/usr/bin/env python3
"""Small pictures in plain Python (0.11.1): read and write PNG, resize, and the icons tools/android_build.py makes. No Pillow, no numpy: Allan's PC has neither by default.
A picture is (width, height, bytearray of RGBA)."""
import math, struct, zlib


def read(path):
    d = open(path, 'rb').read()
    if d[:8] != b'\x89PNG\r\n\x1a\n': raise ValueError('%s is not a PNG' % path)
    at = 8; idat = b''; pal = b''; trns = b''
    while at + 8 <= len(d):
        n, kind = struct.unpack('>I4s', d[at:at + 8]); body = d[at + 8:at + 8 + n]; at += 12 + n
        if kind == b'IHDR': w, h, depth, ct, _, _, lace = struct.unpack('>IIBBBBB', body)
        elif kind == b'PLTE': pal = body
        elif kind == b'tRNS': trns = body
        elif kind == b'IDAT': idat += body
        elif kind == b'IEND': break
    if depth != 8 or lace: raise ValueError('%s: only 8 bits a channel, not interlaced (save it again as an ordinary PNG)' % path)
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]; raw = zlib.decompress(idat); st = w * ch; out = bytearray(w * h * 4); prev = bytearray(st)
    for y in range(h):
        f = raw[y * (st + 1)]; row = bytearray(raw[y * (st + 1) + 1:(y + 1) * (st + 1)])
        if f == 1:
            for x in range(ch, st): row[x] = (row[x] + row[x - ch]) & 255
        elif f == 2: row = bytearray((a + b) & 255 for a, b in zip(row, prev))
        elif f == 3:
            for x in range(st): row[x] = (row[x] + (((row[x - ch] if x >= ch else 0) + prev[x]) >> 1)) & 255
        elif f == 4:
            for x in range(st):
                a = row[x - ch] if x >= ch else 0; b = prev[x]; c = prev[x - ch] if x >= ch else 0; p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = row; o = y * w * 4
        if ct == 6: out[o:o + w * 4] = row
        else:
            e = bytearray(b'\xff' * (w * 4))
            if ct == 2: e[0::4], e[1::4], e[2::4] = row[0::3], row[1::3], row[2::3]
            elif ct == 0: e[0::4] = e[1::4] = e[2::4] = row
            elif ct == 4: e[0::4] = e[1::4] = e[2::4] = row[0::2]; e[3::4] = row[1::2]
            else:
                for x, i in enumerate(row): e[x * 4:x * 4 + 3] = pal[i * 3:i * 3 + 3]; e[x * 4 + 3] = trns[i] if i < len(trns) else 255
            out[o:o + w * 4] = e
    return w, h, out


def write(path, im):
    w, h, p = im; chunk = lambda k, b: struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b)); solid = all(a == 255 for a in p[3::4])
    if solid:
        q = bytearray(w * h * 3); q[0::3], q[1::3], q[2::3] = p[0::4], p[1::4], p[2::4]
    else: q = p
    n = 3 if solid else 4; raw = b''.join(b'\0' + bytes(q[y * w * n:(y + 1) * w * n]) for y in range(h))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2 if solid else 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def spans(a, b):   # for each new pixel, the old ones under it with their shares; when growing, the two nearest
    r = []
    for i in range(b):
        if b < a:
            lo, hi = i * a / b, (i + 1) * a / b; t = [(k, min(hi, k + 1) - max(lo, k)) for k in range(int(lo), min(a, math.ceil(hi - 1e-9)))]
        else:
            c = (i + 0.5) * a / b - 0.5; k = math.floor(c); f = c - k; t = [(max(k, 0), 1 - f), (min(k + 1, a - 1), f)]
        s = sum(x for _, x in t); r.append([(k, x / s) for k, x in t if x > 1e-9])
    return r


def resize(im, W, H):
    w, h, p = im
    if (w, h) == (W, H): return im
    pre = [[p[i + c] * p[i + 3] / 255 if c < 3 else p[i + 3] for i in range(0, w * h * 4, 4)] for c in range(4)]; sx, sy = spans(w, W), spans(h, H); out = bytearray(W * H * 4); pl = []
    for c in range(4):
        rows = [[sum(src[k] * x for k, x in t) for t in sx] for src in (pre[c][y * w:(y + 1) * w] for y in range(h))]
        pl.append([[sum(rows[k][x] * s for k, s in t) for x in range(W)] for t in sy])
    for y in range(H):
        for x in range(W):
            a = pl[3][y][x]; o = (y * W + x) * 4
            if a > 0.4: out[o:o + 4] = bytes(max(0, min(255, round(v))) for v in (pl[0][y][x] * 255 / a, pl[1][y][x] * 255 / a, pl[2][y][x] * 255 / a, a))
    return W, H, out


def plain(W, H, rgb): return W, H, bytearray(bytes(rgb) + b'\xff') * (W * H)


def lay(on, im, x0, y0):
    """im over `on`, its corner at x0, y0"""
    W, H, q = on; w, h, p = im
    for y in range(max(0, -y0), min(h, H - y0)):
        for x in range(max(0, -x0), min(w, W - x0)):
            i = (y * w + x) * 4; a = p[i + 3]; o = ((y + y0) * W + x + x0) * 4
            if a == 255: q[o:o + 4] = p[i:i + 4]
            elif a:
                b = q[o + 3] * (255 - a) // 255; t = a + b
                for c in range(3): q[o + c] = (p[i + c] * a + q[o + c] * b) // t
                q[o + 3] = t
    return on


def rim(im):
    """the average colour along the edge, and whether the picture fills its square to the edge"""
    w, h, p = im; ed = [(x, y) for x in range(w) for y in (0, h - 1)] + [(x, y) for y in range(h) for x in (0, w - 1)]; full = all(p[(y * w + x) * 4 + 3] == 255 for x, y in ed); s = [0, 0, 0, 0]
    for x, y in ed if full else ((x, y) for y in range(0, h, 4) for x in range(0, w, 4)):
        i = (y * w + x) * 4; a = p[i + 3]; s = [s[0] + p[i] * a, s[1] + p[i + 1] * a, s[2] + p[i + 2] * a, s[3] + a]
    return tuple(round(v / max(s[3], 1) * (1 if full else 0.35)) for v in s[:3]), full


def front(im, size=432):
    """the front layer of Android's icon: 108 units wide of which the middle 72 are sure to be seen, cut to a circle or another shape by the phone"""
    _, full = rim(im); inner = size * (72 if full else 62) // 108; m = (size - inner) // 2; s = resize(im, inner, inner); out = (size, size, bytearray(size * size * 4))
    if not full: return lay(out, s, m, m)
    p, q = s[2], out[2]   # it goes to the edge: the edge goes on outwards
    for y in range(size):
        v = min(max(y - m, 0), inner - 1) * inner * 4; row = p[v:v + inner * 4]; q[y * size * 4:(y + 1) * size * 4] = row[:4] * m + row + row[-4:] * (size - inner - m)
    return out


def default(name, size=192):
    """an icon for a game that has none: an arc over a ball, in a colour of the game's own"""
    hue = zlib.crc32(name.encode()) % 360 / 60; k = 1 - abs(hue % 2 - 1); r, g, b = [(1, k, 0), (k, 1, 0), (0, 1, k), (0, k, 1), (k, 0, 1), (1, 0, k)][int(hue)]; out = bytearray()
    ball = lambda d, R: max(0.0, min(1.0, R - d + 0.5))
    for y in range(size):
        for x in range(size):
            u, v = (x + 0.5) / size - 0.5, (y + 0.5) / size - 0.5; shade = 0.55 - 0.45 * (v + 0.5); base = [shade * (0.25 + 0.6 * c) for c in (r, g, b)]
            d = math.hypot(u, v - 0.14) * size; a = ball(d, 0.40 * size) * (1 - ball(d, 0.29 * size)) * (1 if v < 0.14 else 0); a = max(a, ball(math.hypot(u, v - 0.13) * size, 0.12 * size))
            out += bytes(round(255 * (c * (1 - a) + a * 0.97)) for c in base) + b'\xff'
    return size, size, out

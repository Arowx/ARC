#!/usr/bin/env python3
"""ARC 0.11.1: the parts of tools/android_build.py that need no Android SDK: icons in plain Python, package names, version numbers, the lists in a .aab"""
import json, os, struct, sys, tempfile, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools')); import arcpng as P, android_build as A
bad = []
def check(c, what):
    if not c: bad.append(what); print('ARC error android pack: ' + what)
with tempfile.TemporaryDirectory() as d:
    p = os.path.join(d, 'a.png'); im = P.default('game', 48); P.write(p, im); r = P.read(p); check(r[:2] == (48, 48) and r[2] == im[2], 'a picture written and read again is the same')
    chunk = lambda k, b: struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b))
    rows = [[(x * 7 + y * 31) & 255 for x in range(12)] for y in range(5)]; raw = b''   # every filter, by hand
    for y, row in enumerate(rows):
        up = rows[y - 1] if y else [0] * 12; left = lambda x: row[x - 4] if x > 3 else 0; ul = lambda x: up[x - 4] if x > 3 else 0
        def paeth(a, b, c): q = a + b - c; return min((abs(q - a), 0, a), (abs(q - b), 1, b), (abs(q - c), 2, c))[2]
        raw += bytes([y]) + bytes((v - (0, left(x), up[x], (left(x) + up[x]) >> 1, paeth(left(x), up[x], ul(x)))[y]) & 255 for x, v in enumerate(row))
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 3, 5, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')); r = P.read(p)
    check(r[:2] == (3, 5) and list(r[2]) == sum(rows, []), 'the five filters of PNG')
    one = P.plain(64, 64, (10, 200, 30)); f = P.front(one, 108); check(f[:2] == (108, 108) and P.rim(one) == ((10, 200, 30), True) and set(zip(f[2][0::4], f[2][1::4], f[2][2::4], f[2][3::4])) == {(10, 200, 30, 255)}, 'a full picture fills the icon to its edge')
    hole = P.lay((64, 64, bytearray(64 * 64 * 4)), P.plain(20, 20, (255, 0, 0)), 22, 22); f = P.front(hole, 108); mid = (54 * 108 + 54) * 4; check(not P.rim(hole)[1] and f[2][3] == 0 and tuple(f[2][mid:mid + 4]) == (255, 0, 0, 255), 'a cut-out picture stays one')
    s = P.resize(P.resize(im, 24, 24), 48, 48); check(max(abs(a - b) for a, b in zip(s[2][24 * 48 * 4 + 96:24 * 48 * 4 + 100], im[2][24 * 48 * 4 + 96:24 * 48 * 4 + 100])) < 60, 'smaller and larger again looks alike')
    g = os.path.join(d, 'My Game!'); os.makedirs(g); src = os.path.join(g, 'main.c'); open(src, 'w').write('arc_app arc_main(int c, char **v) { return (arc_app){ .title = "My Game", .width = 720, .height = 1280 }; }')
    f = A.facts(src, 'My Game!'); check((f['package'], f['title'], f['orientation'], f['code'], f['mic']) == ('com.Arowx.my_game', 'My Game', 'portrait', 1, ''), 'what a game says of itself (%s)' % f['package'])
    open(os.path.join(g, 'arc_game.json'), 'w').write(json.dumps({'android': {'package': 'org.x.y', 'version': '2.1', 'code': 5, 'microphone': True}})); f = A.facts(src, 'My Game!'); check((f['package'], f['version'], f['code']) == ('org.x.y', '2.1', 5) and 'RECORD_AUDIO' in f['mic'], 'arc_game.json decides')
    A.KEYS = os.path.join(d, 'keys'); check(A.next_code(f)[0] == 5, 'the first version number'); os.makedirs(A.KEYS); open(os.path.join(A.KEYS, 'released.json'), 'w').write('{"org.x.y": {"code": 7}}'); check(A.next_code(f)[0] == 8, 'a version number is never used twice')
import phone_textures as X
if X.ready():   # 0.11.3 (needs numpy and Pillow: not on every PC)
    import numpy as np, texcompress as T
    with tempfile.TemporaryDirectory() as d:
        im = np.zeros((16, 16, 4), np.uint8); im[..., 3] = 255; im[:, :8, 0] = 200; im[8:, :, 1] = 120; top = os.path.join(d, 'a'); os.makedirs(top); W = lambda n, b: open(os.path.join(top, n), 'wb').write(b); G = lambda n: open(os.path.join(top, n), 'rb').read()
        W('one.arct', T.compress(im, 'bc1')[0]); W('own.arct', T.compress(im, 'bc1')[0]); own = T.compress(im, 'astc')[0]; W('own.astc.arct', own); W('note.txt', b'x'); r = X.folder(top, os.path.join(d, 'keep')); q = T.read_arct(G('one.arct'))
        check(r[0] == 1 and r[1] // 4 == r[2] and q['fmt'] == 8 and len(q['levels']) == 5 and T.psnr(q['levels'][0], im) > 35, 'a texture for the phone (%s)' % (r,)); check(G('own.arct') == own and sorted(os.listdir(top)) == ['note.txt', 'one.arct', 'own.arct'], "a game's own phone copy is taken")
        W('one.arct', T.compress(im, 'bc1')[0]); check(X.folder(top, os.path.join(d, 'keep'))[0] == 1 and T.read_arct(G('one.arct'))['fmt'] == 8 and len(os.listdir(os.path.join(d, 'keep'))) == 3, 'the second time from what was kept')
check(A.pb(1, A.pb(1, 'lib/arm64-v8a') + A.pb(2, A.pb(1, A.pb(1, 3)))) == b'\n\x17\n\rlib/arm64-v8a\x12\x06\n\x04\x08\x03'.replace(b'\n\x04\x08\x03', b'\n\x02\x08\x03').replace(b'\x12\x06', b'\x12\x04').replace(b'\n\x17', b'\n\x15') and A.pb(3, 300) == b'\x18\xac\x02', 'the lists of a .aab')
print('ARC %s android pack: %d failed' % ('error' if bad else 'ok', len(bad))); sys.exit(1 if bad else 0)

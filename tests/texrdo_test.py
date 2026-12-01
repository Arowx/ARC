#!/usr/bin/env python3
"""ARC 0.10.21: check texcompress.py --rdo (tools/texrdo.py).

    python3 tests/texrdo_test.py

For BC1 (opaque and with cut-outs), BC3, BC4, BC5 and BC7, on template textures (the deck wall, the card back, normals
made from the wall): RDO at 1 must make the payload at least 15% smaller after compression (Zstd when installed, else
zlib), lose at most 4 dB, keep every cut-out texel's transparency, and decode in ARC (its C decoder, src/arc_texc.c) to exactly the
pixels the Python decoder gives. Needs numpy, Pillow and a C compiler; not part of build.sh test, like
texcompress.py itself. Exits 1 on any failure.
"""
import os, struct, subprocess, sys, tempfile, zlib

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import numpy as np  # noqa: E402
import texcompress as tc, texrdo, arczstd  # noqa: E402

HARNESS = r'''
#include "arc.h"
#include <stdio.h>
#include <stdlib.h>
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; arc_app a = { 0 }; return a; }   /* unused */
int main(int argc, char **argv) {          /* in.arct out.rgba: ARC's decode of level 0 */
    (void)argc;
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)n); if (fread(b, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    int w = 0, h = 0; unsigned char *px = arc_image_decode(b, (size_t)n, &w, &h); if (!px) return 1;
    f = fopen(argv[2], "wb"); fwrite(px, 4, (size_t)w * (size_t)h, f); fclose(f); return 0;
}
'''


def textures():
    """real template textures: an opaque one (and normals / a grey channel made from it) and one with cut-outs"""
    from PIL import Image
    wall = tc.rgba_array(Image.open(os.path.join(ROOT, 'templates', 'deck', 'assets', 'textures', 'wall.jpg')))
    card = tc.rgba_array(Image.open(os.path.join(ROOT, 'templates', 'cards', 'assets', 'textures', 'card_back.png')))
    card = card[:card.shape[0] // 4 * 4, :card.shape[1] // 4 * 4]
    g = wall[..., 1].astype(np.float64)
    n = np.stack([-np.gradient(g, axis=1) / 40, -np.gradient(g, axis=0) / 40, np.ones_like(g)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    normals = np.concatenate([((n + 1) * 127.5).clip(0, 255).astype(np.uint8), np.full(g.shape + (1,), 255, np.uint8)], -1)
    return wall, card, normals


def quality(src, dec, fmt):
    """PSNR (dB) of what the format keeps: colour of opaque texels; BC4 red; BC5 red and green"""
    if fmt == 4: return tc.psnr(src[..., :1], dec[..., :1], 1)
    if fmt == 5: return tc.psnr(src[..., :2], dec[..., :2], 2)
    m = src[..., 3] >= 128
    d = (src[..., :3].astype(np.float64) - dec[..., :3])[m]
    return 10 * np.log10(255.0 ** 2 / max((d * d).mean(), 1e-9))


def packed(b):
    z = arczstd.compress(b, 19)
    return len(z) if z is not None else len(zlib.compress(b, 9))


def main():
    tmp = tempfile.mkdtemp(prefix='arc_rdo_'); exe = os.path.join(tmp, 'dec')
    open(os.path.join(tmp, 'h.c'), 'w').write(HARNESS)
    cc = os.environ.get('CC', 'cc').split()
    flags = ['-O1', '-std=c11', '-D_GNU_SOURCE', '-DARC_HEADLESS_ONLY', '-I', os.path.join(ROOT, 'include')]
    subprocess.check_call(cc + flags + ['-w', '-Dmain=arc__unity_main', '-c', os.path.join(ROOT, 'src', 'arc.c'), '-o', os.path.join(tmp, 'arc.o')])
    subprocess.check_call(cc + flags + [os.path.join(tmp, 'h.c'), os.path.join(tmp, 'arc.o'), '-o', exe, '-lm'])
    wall, card, normals = textures()
    fails = 0
    for name, src, fmt in (('bc1', wall, 1), ('bc1 cut-out', card, 1), ('bc3', card, 3), ('bc4', wall, 4), ('bc5', normals, 5), ('bc7', wall, 7)):
        h, w = src.shape[:2]
        plain = tc.encode_level(src, fmt); rdo = texrdo.rdo_level(src, fmt, plain, 1.0)
        a, b = tc.decode_blocks(fmt, plain, w, h), tc.decode_blocks(fmt, rdo, w, h)
        qa, qb = quality(src, a, fmt), quality(src, b, fmt)
        sa, sb = packed(plain), packed(rdo)
        ok = sb < sa * 0.85 and qb > qa - 4.0
        if fmt == 1 and src[..., 3].min() < 255: ok &= bool(((b[..., 3] == 0) == (src[..., 3] < 128)).all())
        arct = b'ARCT' + struct.pack('<7I', 1, fmt, w, h, 1, 1 if fmt == 5 else 0, len(rdo)) + rdo
        open(os.path.join(tmp, 'in.arct'), 'wb').write(arct)
        r = subprocess.run([exe, os.path.join(tmp, 'in.arct'), os.path.join(tmp, 'out.rgba')], capture_output=True)
        same = r.returncode == 0 and np.array_equal(np.frombuffer(open(os.path.join(tmp, 'out.rgba'), 'rb').read(), np.uint8).reshape(h, w, 4), b)
        ok &= same
        print('%-12s %6d -> %6d bytes (%2.0f%% smaller)  %.2f -> %.2f dB  ARC decode %s  %s' % (name, sa, sb, 100 * (1 - sb / sa), qa, qb, 'same' if same else 'DIFFERENT', 'ok' if ok else 'FAIL'))
        fails += not ok
    print('texrdo: %s' % ('ALL PASSED' if not fails else '%d FAILED' % fails))
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()

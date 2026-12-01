#!/usr/bin/env python3
"""ARC 0.10.22: check tools/texastc.py (the ASTC 4x4 encoder) against an independent ASTC decoder.

    python3 tests/astc_test.py

Needs numpy, Pillow and texture2ddecoder (pip install texture2ddecoder: a port of ARM's decoder). For template textures
(opaque, and with alpha) and random blocks: every block texture2ddecoder decodes must give exactly what texastc's own
decoder (the same as src/arc_texc.c) gives; the 192-level endpoint table must still match; quality must be at least BC1's
and within 1 dB of BC7 mode 6. Not part of build.sh test. Exits 1 on any failure.
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import numpy as np  # noqa: E402
import texastc as ta, texcompress as tc  # noqa: E402


def main():
    try:
        import texture2ddecoder as t2d
    except ImportError:
        print('SKIP: pip install texture2ddecoder'); return
    from PIL import Image
    ref = lambda d, w, h: np.frombuffer(t2d.decode_astc(d, w, h, 4, 4), np.uint8).reshape(h, w, 4)[..., [2, 1, 0, 3]]
    fails = 0
    # the endpoint table: a block of all one level decodes to that level's value
    u = [int(ref(ta.block(8, [L] * 6, [0] * 16, 4), 4, 4)[0, 0, 0]) for L in range(192)]
    ok = u == [int(x) for x in ta.UNQ192]; fails += not ok
    print('%s endpoint table' % ('ok   ' if ok else 'FAIL '))
    rng = np.random.default_rng(9)
    noise = rng.integers(0, 256, (64, 64, 4)).astype(np.uint8); noise[:32, :, 3] = 255
    cases = [('wall', os.path.join(ROOT, 'templates', 'deck', 'assets', 'textures', 'wall.jpg')),
             ('card back', os.path.join(ROOT, 'templates', 'cards', 'assets', 'textures', 'card_back.png')), ('noise', noise)]
    for name, src in cases:
        img = src if isinstance(src, np.ndarray) else tc.rgba_array(Image.open(src))
        img = img[:img.shape[0] // 4 * 4, :img.shape[1] // 4 * 4]; h, w = img.shape[:2]
        data = ta.encode_level(img)
        same = np.array_equal(ta.decode_level(data, w, h), ref(data, w, h))
        ch = 4 if img[..., 3].min() < 255 else 3
        qa = tc.psnr(img, ref(data, w, h), ch)
        q1 = tc.psnr(img, tc.decode_blocks(1, tc.encode_level(img, 1), w, h), ch)
        q7 = tc.psnr(img, tc.decode_blocks(7, tc.encode_level(img, 7), w, h), ch)
        ok = same and qa >= q1 and qa >= q7 - 1.0
        fails += not ok
        print('%s %-10s decoders agree %s; ASTC %.2f dB, BC1 %.2f, BC7 %.2f' % ('ok   ' if ok else 'FAIL ', name, same, qa, q1, q7))
    print('astc: %s' % ('ALL PASSED' if not fails else '%d FAILED' % fails))
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()

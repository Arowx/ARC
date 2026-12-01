#!/usr/bin/env python3
"""ARC 0.10.20: check src/arc_zstd.c against the reference zstd library.

    python3 tests/zstd_roundtrip.py [--fuzz N]

Compresses many inputs (empty, zeros, random, source text, BC blocks, mixed data with repeats) at levels -5 to 22,
with and without checksums and content sizes, plus a two-frame stream, and checks ARC decodes each exactly. --fuzz N
then damages N frames at random and checks ARC refuses or survives them (build with -fsanitize=address,undefined to
catch bad reads: CC="cc -fsanitize=address,undefined"). Needs the zstandard module (pip install zstandard) or
Python 3.14+; prints SKIP without one. Not part of build.sh test (it needs that module); run it after touching
the decoder.
"""
import argparse, glob, os, random, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import arczstd  # noqa: E402

HARNESS = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "arc_zstd.c"
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = (uint8_t *)malloc((size_t)n + 1); if (fread(b, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    size_t expect = argc > 3 ? (size_t)strtoul(argv[3], 0, 10) : 0, got = 0;
    uint8_t *o = arc__unzstd(b, (size_t)n, expect, &got);
    if (!o) { printf("refused\n"); return 1; }
    f = fopen(argv[2], "wb"); fwrite(o, 1, got, f); fclose(f); free(o); free(b); return 0;
}
'''


def cases(rng):
    yield 'empty', b''
    yield 'one', b'a'
    yield 'zeros', bytes(300000)
    yield 'random', bytes(rng.randrange(256) for _ in range(100000))
    yield 'source', open(os.path.join(ROOT, 'src', 'arc_gfx.c'), 'rb').read()
    yield 'abc', b'abcabcabd' * 5000
    for f in sorted(glob.glob(os.path.join(ROOT, 'samples', 'demo', 'assets', '**', '*'), recursive=True))[:20]:
        if os.path.isfile(f): yield os.path.basename(f), open(f, 'rb').read()
    for i in range(30):
        n = rng.randint(1, 70000); alpha = rng.randint(2, 256)
        b = bytearray(rng.randrange(alpha) for _ in range(n))
        for _ in range(rng.randint(0, 40)):
            if len(b) > 10:
                a = rng.randrange(len(b) - 4); ln = rng.randint(3, min(500, len(b) - a)); d = rng.randrange(len(b))
                b[d:d + ln] = b[a:a + ln]
        yield 'mixed%d' % i, bytes(b)


def zstd_frame(data, level, checksum, size):
    kind, z = arczstd._load()
    if kind == 'std':
        opts = {z.CompressionParameter.checksum_flag: int(checksum), z.CompressionParameter.content_size_flag: int(size)}
        return z.compress(data, options={**opts, z.CompressionParameter.compression_level: level})
    return z.ZstdCompressor(level=level, write_checksum=checksum, write_content_size=size).compress(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--fuzz', type=int, default=0)
    a = ap.parse_args()
    if not arczstd.available(): print('SKIP: no Zstandard module (pip install zstandard)'); return
    tmp = tempfile.mkdtemp(prefix='arc_zstd_')
    try:
        src = os.path.join(tmp, 'h.c'); exe = os.path.join(tmp, 'h')
        open(src, 'w').write(HARNESS)
        cc = os.environ.get('CC', 'cc').split()
        subprocess.check_call(cc + ['-O2', '-std=c11', '-I', os.path.join(ROOT, 'src'), src, '-o', exe])
        env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')
        inp, out = os.path.join(tmp, 'in.zst'), os.path.join(tmp, 'out.bin')

        def run(frame, expect=None):
            open(inp, 'wb').write(frame)
            r = subprocess.run([exe, inp, out] + ([str(expect)] if expect is not None else []), capture_output=True, text=True, env=env)
            return r, (open(out, 'rb').read() if r.returncode == 0 else None)

        rng = random.Random(1); total = fails = 0
        for name, data in cases(rng):
            for level in (1, 3, 9, 19, 22, -5):
                for checksum, size in ((True, True), (False, False)):
                    r, got = run(zstd_frame(data, level, checksum, size)); total += 1
                    if got != data:
                        fails += 1; print('FAIL %s (%d bytes) level %d: %s' % (name, len(data), level, (r.stdout + r.stderr)[-300:]))
        two = os.urandom(1000) * 700
        r, got = run(zstd_frame(two, 3, False, True) + zstd_frame(b'hello' * 1000, 19, True, True)); total += 1
        if got != two + b'hello' * 1000: fails += 1; print('FAIL two frames')
        crashes = 0
        base = [open(os.path.join(ROOT, 'src', 'arc_gfx.c'), 'rb').read()[:60000], os.urandom(3000) * 20, bytes(range(256)) * 300]
        for i in range(a.fuzz):
            d = rng.choice(base); c = bytearray(zstd_frame(d, rng.choice([1, 3, 19]), True, True))
            for _ in range(rng.randint(1, 6)):
                k = rng.randrange(len(c)); c[k] = rng.randrange(256)
            if rng.random() < 0.2: c = c[:rng.randrange(len(c))]
            r, _ = run(bytes(c), len(d))
            if r.returncode not in (0, 1) or 'ERROR' in r.stderr or 'runtime error' in r.stderr:
                crashes += 1; print('CRASH fuzz %d: %s' % (i, r.stderr[:300]))
        print('zstd round trip: %d cases, %d failed%s' % (total, fails, ', fuzz %d, %d crashed' % (a.fuzz, crashes) if a.fuzz else ''))
        sys.exit(1 if fails or crashes else 0)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""ARC 0.10.23: check src/arc_meshopt.c and .arcm version 5 against meshoptimizer.

    python3 tests/meshopt_test.py [--fuzz N]

1. The decoders: vertex streams (codec versions 0 and 1; strides 4 to 64; 1 to 5000 vertices; random, smooth and zero
   data; every template mesh's vertices and skin weights) and triangle streams (template meshes, cache-optimised or
   not; random soups) encoded by meshoptimizer must decode exactly as meshoptimizer decodes them.
2. Every template mesh written as version 5 (tools/arcmopt.py), and decoded back to version 4, must load in ARC as the
   same triangles: each corner's position, normal, colour, uv and skin, and the same textures and materials.
3. --fuzz N damages N streams; the decoders must refuse or survive them (build with CC="cc -fsanitize=address,undefined").
Needs numpy, meshoptimizer (pip install meshoptimizer) and a C compiler. Not part of build.sh test. Exits 1 on failure.
"""
import glob, os, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools'))

CODEC = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "arc_meshopt.c"
static uint8_t *rd(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, 2); *n = (size_t)ftell(f); fseek(f, 0, 0);
    uint8_t *b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) return NULL; fclose(f); return b; }
int main(int argc, char **v) {   /* v|i IN OUT COUNT [STRIDE] */
    (void)argc; size_t n; uint8_t *s = rd(v[2], &n); size_t count = strtoul(v[4], 0, 10); if (!s) return 2;
    FILE *o = fopen(v[3], "wb");
    if (v[1][0] == 'v') { size_t st = strtoul(v[5], 0, 10); uint8_t *d = calloc(count * st + 1, 1); if (!arc__mo_vertices(d, count, st, s, n)) return 1; fwrite(d, st, count, o); }
    else { uint32_t *d = calloc(count + 1, 4); if (!arc__mo_indices(d, count, s, n)) return 1; fwrite(d, 4, count, o); }
    fclose(o); return 0;
}
'''
MESH = r'''
#include "arc.h"
#include "arc_internal.h"
#include <stdio.h>
#include <stdlib.h>
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; arc_app a = { 0 }; return a; }
int main(int argc, char **argv) {   /* IN.arcm OUT.txt: header line, then each triangle's three corners */
    (void)argc; FILE *f = fopen(argv[1], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n); if (fread(d, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    arc__mesh_data m; if (!arc__mesh_parse(d, (size_t)n, "m", &m)) { printf("%s\n", m.err); return 1; }
    FILE *o = fopen(argv[2], "w");
    fprintf(o, "tex %d %dx%d mat %d glow %d skin %d\n", m.has_tex, m.tex.w, m.tex.h, m.has_mat, m.has_glow, m.skin != NULL);
    for (int t = 0; t < m.ic / 3; t++) for (int k = 0; k < 3; k++) {
        const arc_vertex *v = &m.v[m.idx[t * 3 + k]];
        fprintf(o, "%.5f %.5f %.5f %.4f %.4f %.4f %08x %.5f %.5f", v->px, v->py, v->pz, v->nx, v->ny, v->nz, v->color, v->u, v->v);
        if (m.skin) { const uint8_t *s = m.skin + (size_t)m.idx[t * 3 + k] * 8; for (int j = 0; j < 8; j++) fprintf(o, " %d", s[j]); }
        fprintf(o, k < 2 ? " | " : "\n");
    }
    fclose(o); return 0;
}
'''


def main():
    try:
        import numpy as np, meshoptimizer as mo
    except ImportError:
        print('SKIP: pip install numpy meshoptimizer'); return
    import arcmopt
    fuzz = int(sys.argv[sys.argv.index('--fuzz') + 1]) if '--fuzz' in sys.argv else 0
    tmp = tempfile.mkdtemp(prefix='arc_meshopt_'); cc = os.environ.get('CC', 'cc').split()
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')
    try:
        open(os.path.join(tmp, 'codec.c'), 'w').write(CODEC); open(os.path.join(tmp, 'mesh.c'), 'w').write(MESH)
        codec = os.path.join(tmp, 'codec'); mesh = os.path.join(tmp, 'mesh')
        subprocess.check_call(cc + ['-O1', '-std=c11', '-I', os.path.join(ROOT, 'src'), os.path.join(tmp, 'codec.c'), '-o', codec])
        fl = ['-O1', '-std=c11', '-D_GNU_SOURCE', '-DARC_HEADLESS_ONLY', '-w', '-I', os.path.join(ROOT, 'include'), '-I', os.path.join(ROOT, 'src')]
        subprocess.check_call(cc + fl + ['-Dmain=arc__unity_main', '-c', os.path.join(ROOT, 'src', 'arc.c'), '-o', os.path.join(tmp, 'arc.o')])
        subprocess.check_call(cc + fl + [os.path.join(tmp, 'mesh.c'), os.path.join(tmp, 'arc.o'), '-o', mesh, '-lm'])
        inp, out = os.path.join(tmp, 'in.bin'), os.path.join(tmp, 'out.bin')

        def run(kind, enc, count, stride=0):
            open(inp, 'wb').write(enc)
            r = subprocess.run([codec, kind, inp, out, str(count)] + ([str(stride)] if stride else []), capture_output=True, text=True, env=env)
            return open(out, 'rb').read() if r.returncode == 0 else None, r

        rng = np.random.default_rng(3); total = fails = 0
        meshes = sorted(glob.glob(os.path.join(ROOT, 'templates', '*', 'assets', 'meshes', '*.arcm')))

        def vcase(name, data, stride):
            nonlocal total, fails
            count = len(data) // stride
            for ver in (0, 1):
                mo.encode_vertex_version(ver)
                enc = mo.encode_vertex_buffer(np.frombuffer(data, np.uint8).reshape(count, stride), count, stride)
                got, _ = run('v', enc, count, stride); total += 1
                if got != data: fails += 1; print('FAIL vertices %s v%d stride %d count %d' % (name, ver, stride, count))
        for stride in (4, 8, 12, 16, 20, 32, 64):
            for count in (1, 15, 16, 17, 255, 256, 257, 1000, 5000):
                vcase('random', rng.integers(0, 256, count * stride).astype(np.uint8).tobytes(), stride)
                vcase('smooth', np.cumsum(rng.integers(-3, 4, (count, stride // 2)), axis=0).astype(np.int16).tobytes(), stride)
                vcase('zeros', bytes(count * stride), stride)

        def icase(name, ii, vc):
            nonlocal total, fails
            enc = mo.encode_index_buffer(ii.astype(np.uint32), len(ii), vc)
            want = np.asarray(mo.decode_index_buffer(len(ii), 4, enc), np.uint32).tobytes()
            got, _ = run('i', enc, len(ii)); total += 1
            if got != want: fails += 1; print('FAIL triangles %s' % name)
        for f in meshes:
            m = arcmopt.split(open(f, 'rb').read())
            vcase(os.path.basename(f), m['verts'], 16)
            if m['skin']: vcase(os.path.basename(f) + ' skin', m['skin'], 8)
            if m['ic'] % 3 == 0 and m['ic']:
                icase(os.path.basename(f), m['idx'], m['vc'])
                o = m['idx'].copy(); mo.optimize_vertex_cache(o, m['idx'], m['ic'], m['vc']); icase(os.path.basename(f) + ' optimised', o, m['vc'])
        for n in (3, 30, 3000): icase('random %d' % n, rng.integers(0, 500, n).astype(np.uint32), 500)
        print('decoders: %d cases, %d failed' % (total, fails))

        def tris(path):
            r = subprocess.run([mesh, path, out], capture_output=True, text=True, env=env)
            if r.returncode: return None
            L = open(out).read().splitlines(); canon = []
            for l in L[1:]:
                v = l.split(' | '); i = v.index(min(v)); canon.append(tuple(v[i:] + v[:i]))
            return L[0], sorted(canon)
        same = diff = 0
        for f in meshes:
            d = open(f, 'rb').read()
            if struct.unpack('<I', d[4:8])[0] not in (3, 4): continue
            v5 = arcmopt.encode(d); open(os.path.join(tmp, 'v5.arcm'), 'wb').write(v5)
            open(os.path.join(tmp, 'v4.arcm'), 'wb').write(arcmopt.decode(v5))
            a, b, c = tris(f), tris(os.path.join(tmp, 'v5.arcm')), tris(os.path.join(tmp, 'v4.arcm'))
            if a and a == b == c: same += 1
            else: diff += 1; print('FAIL %s loads differently as version 5' % os.path.basename(f))
        fails += diff
        print('meshes: %d load the same as version 5 and back, %d differ' % (same, diff))

        # 0.10.64: the shapes of a face still move the same places once the vertices are in another order
        def moved(d):
            own, parts = arcmopt.split_parts(d); out = []
            for q in [own] + [b for _, b in parts if b]:
                m = arcmopt.split(q); at = m['tb'] + m['mb']; r = m['rest'][at:]
                if r[:4] != b'MRPH': out.append(None); continue
                V = np.frombuffer(m['verts'], np.uint8).reshape(-1, 16); p = 12; got = []
                for _ in range(struct.unpack('<I', r[8:12])[0]):
                    n = struct.unpack('<I', r[p + 36:p + 40])[0]; e = np.frombuffer(r[p + 40:p + 40 + 16 * n], np.uint8).reshape(n, 16); ix = e[:, :4].copy().view('<u4').reshape(-1)
                    got.append((r[p:p + 32], sorted(bytes(V[i]) + bytes(x[4:]) for i, x in zip(ix, e)))); p += 40 + 16 * n
                out.append(got)
            return out
        d = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'toyface.arcm'), 'rb').read(); a = moved(d); ok = a[0] and len(a) == 2 and a == moved(arcmopt.encode(d)) == moved(arcmopt.decode(arcmopt.encode(d)))
        print('shapes: %s' % ('the same after encoding' if ok else 'FAIL: they differ')); fails += not ok

        crashes = 0
        for i in range(fuzz):
            kind = 'v' if i % 2 else 'i'
            if kind == 'v':
                mo.encode_vertex_version(i % 4 // 2)
                base = np.cumsum(rng.integers(-3, 4, (3000, 8)), axis=0).astype(np.int16)
                e = bytearray(mo.encode_vertex_buffer(base.view(np.uint8).reshape(3000, 16), 3000, 16)); args = (3000, 16)
            else:
                e = bytearray(mo.encode_index_buffer(rng.integers(0, 3000, 6000).astype(np.uint32), 6000, 3000)); args = (6000,)
            for _ in range(int(rng.integers(1, 6))): e[int(rng.integers(0, len(e)))] = int(rng.integers(0, 256))
            if rng.random() < 0.2: e = e[:int(rng.integers(1, len(e)))]
            _, r = run(kind, bytes(e), *args)
            if r.returncode not in (0, 1) or 'ERROR' in r.stderr or 'runtime error' in r.stderr: crashes += 1; print('CRASH fuzz %d: %s' % (i, r.stderr[:300]))
        if fuzz: print('fuzz: %d damaged streams, %d crashed' % (fuzz, crashes))
        fails += crashes
        print('meshopt: %s' % ('ALL PASSED' if not fails else '%d FAILED' % fails))
        sys.exit(1 if fails else 0)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main()

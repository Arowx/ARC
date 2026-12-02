#!/usr/bin/env python3
"""ARC 0.10.24: check src/arc_opus.c against libopus (as ffmpeg decodes it).

    python3 tests/opus_test.py [--fuzz N] [--source FILE] [--keep DIR]

1. Opus files made by ffmpeg's libopus in CELT mode (tools/audio_convert.py --opus does the same) from a piece of
   music and from made-up signals (noise, a tone, clicks, silence): stereo and mono; 6 to 510 kbit/s; frames of 2.5,
   5, 10 and 20 ms; packets of 40 and 60 ms (several frames each); CBR and VBR; a band limit. ARC's decode, rounded to
   16 bits as libopus's opus_decode() rounds, must match libopus's to within 1 (at least 99% of samples equal: float
   sums in another order round the odd sample the other way), and have the same length.
2. Each file again with every lacing segment on its own Ogg page (packets continued across pages): the same samples.
3. Speech-mode files (SILK, hybrid) must be refused when opened, and --fuzz N damages N files: ARC must refuse them or
   decode them to samples in [-1, 1] without crashing (build with CC="cc -fsanitize=address,undefined").
Needs ffmpeg with libopus, numpy and a C compiler. Not part of build.sh test. Exits 1 on failure.
"""
import argparse, os, random, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import audio_convert  # noqa: E402

DECODER = r'''
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "arc_opus.c"
static uint8_t *rd(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, 2); *n = (size_t)ftell(f); fseek(f, 0, 0);
    uint8_t *b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) return NULL; fclose(f); return b; }
int main(int argc, char **v) {   /* IN OUT.s16: exit 3 when refused, 4 when damaged part way, 5 a sample out of range */
    (void)argc; size_t n; uint8_t *d = rd(v[1], &n); if (!d) return 2;
    arc__opus *o = malloc(arc__opus_state_size());
    if (!arc__opus_open(o, d, n)) { free(o); free(d); return 3; }
    FILE *out = fopen(v[2], "wb"); float f[960 * 2]; int16_t s[960 * 2]; int r, ch = arc__opus_channels(o), rc = 0;
    while ((r = arc__opus_read(o, f, 960)) > 0) {
        for (int i = 0; i < r * ch; i++) {
            if (!(f[i] >= -1.0f && f[i] <= 1.0f)) rc = 5;
            float x = f[i] * 32768.f; s[i] = (int16_t)lrintf(x > 32767.f ? 32767.f : x < -32768.f ? -32768.f : x);
        }
        fwrite(s, sizeof(int16_t), (size_t)(r * ch), out);
    }
    fclose(out); free(o); free(d);
    return rc ? rc : r < 0 ? 4 : 0;
}
'''


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, capture_output=True, **kw)


def repage(data):
    """Every lacing segment on its own page; granule positions only on the last page (as ARC reads them)."""
    out = bytearray(); pos = 0; last_gp = b'\0' * 8
    while pos + 27 <= len(data) and data[pos:pos + 4] == b'OggS':
        nseg = data[pos + 26]; p = pos + 27 + nseg; hdr = bytearray(data[pos:pos + 27]); last_gp = data[pos + 6:pos + 14]
        for L in data[pos + 27:pos + 27 + nseg]:
            h = bytearray(hdr); h[6:14] = b'\xff' * 8; h[26] = 1
            out += h + bytes([L]) + data[p:p + L]; p += L
        pos = p
    q = 0; lastp = 0
    while q + 27 <= len(out): lastp = q; q += 28 + out[q + 27]
    out[lastp + 6:lastp + 14] = last_gp
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--fuzz', type=int, default=0)
    ap.add_argument('--source', default=os.path.join(ROOT, 'samples', 'demo', 'assets', 'music', 'toybox.mp3'))
    ap.add_argument('--keep', help='keep the work files in this folder')
    a = ap.parse_args()
    import numpy as np
    if not shutil.which('ffmpeg') or not audio_convert.has_libopus():
        sys.exit('needs ffmpeg with libopus')
    tmp = a.keep or tempfile.mkdtemp()
    os.makedirs(tmp, exist_ok=True)
    cc = os.environ.get('CC', 'cc').split()
    exe = os.path.join(tmp, 'opus_dec')
    open(os.path.join(tmp, 'opus_dec.c'), 'w').write(DECODER)
    run(cc + ['-std=c11', '-O1', '-g', '-ffp-contract=off', '-I' + os.path.join(ROOT, 'src'), os.path.join(tmp, 'opus_dec.c'), '-o', exe, '-lm'])

    def ff(*args): run(['ffmpeg', '-v', 'error', '-y'] + list(args))
    music = os.path.join(tmp, 'music.wav')
    if os.path.exists(a.source): ff('-ss', '5', '-t', '12', '-i', a.source, '-ac', '2', '-ar', '48000', music)
    else: ff('-f', 'lavfi', '-i', 'anoisesrc=d=12:c=pink:a=0.2', '-ac', '2', '-ar', '48000', music)
    made = {
        'noise': ('-f', 'lavfi', '-i', 'anoisesrc=d=3:c=white:a=0.5'),
        'tone': ('-f', 'lavfi', '-i', 'sine=f=997:d=3'),
        'clicks': ('-f', 'lavfi', '-i', "aevalsrc='if(lt(mod(t\\,0.37)\\,0.004)\\,0.9*sin(2*PI*3000*t)\\,0)':d=3"),
        'silence': ('-f', 'lavfi', '-i', 'anullsrc=d=2'),
    }
    for k, args in made.items(): ff(*args, '-ac', '2', '-ar', '48000', os.path.join(tmp, k + '.wav'))
    cases = [('music', '-b:a 96k -frame_duration 20'), ('music', '-b:a 64k -frame_duration 20'), ('music', '-b:a 32k'),
             ('music', '-b:a 6k'), ('music', '-b:a 510k'), ('music', '-b:a 64k -vbr off'), ('music', '-b:a 64k -frame_duration 10'),
             ('music', '-b:a 64k -frame_duration 5'), ('music', '-b:a 64k -frame_duration 2.5'), ('music', '-b:a 64k -frame_duration 40'),
             ('music', '-b:a 64k -frame_duration 60'), ('music', '-b:a 24k -cutoff 8000'), ('music', '-b:a 48k -ac 1'),
             ('music', '-b:a 12k -ac 1 -frame_duration 60'), ('noise', '-b:a 128k'), ('tone', '-b:a 32k -ac 1'),
             ('clicks', '-b:a 64k'), ('silence', '-b:a 64k'), ('noise', '-b:a 16k -frame_duration 2.5 -ac 1')]
    fails = 0; files = []
    for i, (src, opts) in enumerate(cases):
        f = os.path.join(tmp, 'c%02d.opus' % i)
        ff('-i', os.path.join(tmp, src + '.wav'), '-c:a', 'libopus', '-application', 'lowdelay', *opts.split(), f)
        files.append(f)
        bad = audio_convert.opus_check(f)
        ref = os.path.join(tmp, 'ref.s16'); ff('-c:a', 'libopus', '-i', f, '-f', 's16le', ref)
        r = np.fromfile(ref, np.int16).astype(np.int32)
        for kind, path in (('', f), ('repaged', f + '.paged')):
            if kind: open(path, 'wb').write(repage(open(f, 'rb').read()))
            mine = os.path.join(tmp, 'mine.s16')
            rc = subprocess.run([exe, path, mine]).returncode
            m = np.fromfile(mine, np.int16).astype(np.int32) if rc == 0 else np.zeros(0, np.int32)
            n = min(len(m), len(r)); d = np.abs(m[:n] - r[:n]) if n else np.zeros(1, np.int32)
            eq = float((d == 0).mean()) if n else 0.0
            ok = rc == 0 and bad is None and len(m) == len(r) and d.max() <= 1 and eq >= 0.99
            print('%-4s %-46s %-8s %s  samples %d/%d  max diff %d  equal %.4f%s' % ('ok' if ok else 'FAIL', src + ' ' + opts, kind,
                  'mono  ' if '-ac 1' in opts else 'stereo', len(m), len(r), int(d.max()), eq, '' if rc == 0 else '  (exit %d)' % rc))
            fails += not ok
    for i, (src, opts) in enumerate([('music', '-application voip -b:a 16k'), ('tone', '-application audio -b:a 24k -ac 1')]):
        f = os.path.join(tmp, 's%02d.opus' % i)
        ff('-i', os.path.join(tmp, src + '.wav'), '-c:a', 'libopus', *opts.split(), f)
        rc = subprocess.run([exe, f, os.path.join(tmp, 'mine.s16')]).returncode
        speech = audio_convert.opus_check(f) is not None
        ok = (rc == 3) == speech and rc in (0, 3)
        print('%-4s speech mode %-34s %s' % ('ok' if ok else 'FAIL', opts, 'refused' if rc == 3 else 'played (CELT)'))
        fails += not ok
    if a.fuzz:
        rng = random.Random(1); seen = {0: 0, 3: 0, 4: 0}
        for it in range(a.fuzz):
            data = bytearray(open(files[it % len(files)], 'rb').read())
            for _ in range(1 + it % 30): data[rng.randrange(60, len(data))] ^= rng.randrange(1, 256)
            if it % 6 == 0: data = data[:rng.randrange(60, len(data))]
            path = os.path.join(tmp, 'fuzz.opus'); open(path, 'wb').write(data)
            rc = subprocess.run([exe, path, os.path.join(tmp, 'mine.s16')], capture_output=True).returncode
            if rc not in seen: print('FAIL fuzz %d: exit %d' % (it, rc)); fails += 1; open(os.path.join(tmp, 'fuzz_fail_%d.opus' % it), 'wb').write(data)
            else: seen[rc] += 1
        print('fuzz %d: %d decoded, %d refused, %d stopped part way' % (a.fuzz, seen[0], seen[3], seen[4]))
    if not a.keep: shutil.rmtree(tmp, ignore_errors=True)
    print('ARC opus_test: %s' % ('ALL PASSED' if not fails else '%d FAILED' % fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())

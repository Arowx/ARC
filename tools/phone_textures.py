#!/usr/bin/env python3
"""0.11.3: a game's models and .arct textures with their pictures in ASTC, the format phones' graphics chips read as it is: a quarter of the memory, and
quicker to draw from. tools/android_build.py packs these under the files' own names; the game and its assets folder do not change.

    python3 tools/phone_textures.py IN OUT     one .arcm or .arct (prints the memory its pictures take on the chip, before and after)

Needs numpy and Pillow (python -m pip install numpy pillow). A picture takes a few seconds; android_build.py keeps the results in build/android/textures."""
import argparse, concurrent.futures, hashlib, importlib.util, os, re, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
VERSION = '1'   # another one makes every texture again


def one(src, dst):
    """-> (bytes on the chip before, after); (0, 0): nothing to change, no file written"""
    import texcompress as t
    a = argparse.Namespace(max_size=0, color_format='auto', normal_format='bc5', map_format='bc1', no_mips=False, no_zlib=False, naive=False, zlib=False, rdo=0.0)
    if src.lower().endswith('.arcm'):
        st = t.recompress_arcm(src, dst + '.tmp', a, astc=True); ims = st.get('images', [])
        if not ims: os.remove(dst + '.tmp'); return 0, 0
        before, after = sum(i['gpu_before'] for i in ims), sum(i['gpu_after'] for i in ims)
    else:
        d = open(src, 'rb').read(); r = t.read_arct(d); im = r['levels'][0]; h, w = im.shape[:2]
        if r['fmt'] == t.FMT['astc'] or w % 4 or h % 4: return 0, 0
        out, _ = t.compress(im, 'astc', mips=len(r['levels']) > 1); open(dst + '.tmp', 'wb').write(out); before, after = (w * h * 4 * 4 // 3, w * h * 4 // 3) if len(r['levels']) > 1 else (w * h * 4, w * h)
    os.replace(dst + '.tmp', dst); return before, after


def ready(): return all(importlib.util.find_spec(m) for m in ('numpy', 'PIL'))


def folder(top, keep):
    """top: a copy of the game's assets, changed in place; keep: where finished ones stay. -> (files, bytes on the chip before, after)"""
    jobs = []
    for root, _, files in os.walk(top):
        for f in sorted(files):
            p = os.path.join(root, f); stem, ext = os.path.splitext(p)
            if ext.lower() not in ('.arcm', '.arct') or stem.lower().endswith('.astc'): continue
            own = stem + '.astc' + ext      # a phone copy the game brings already (arc_import.py --astc)
            if os.path.exists(own): os.replace(own, p); continue
            data = open(p, 'rb').read(); jobs.append((p, os.path.join(keep, hashlib.sha1(VERSION.encode() + data).hexdigest()[:20] + ext.lower())))
    os.makedirs(keep, exist_ok=True)
    def make(j):
        p, k = j; note = k + '.txt'
        if not os.path.exists(note):
            r = subprocess.run([sys.executable, os.path.abspath(__file__), p, k], capture_output=True, text=True, encoding='utf-8', errors='replace'); m = re.search(r'^(\d+) (\d+)$', r.stdout, re.M)
            if r.returncode or not m: return p, (r.stderr.strip().splitlines() or ['?'])[-1], 0, 0
            open(note, 'w').write(m[0])
        b, a = map(int, open(note).read().split())
        if b and os.path.exists(k): shutil.copyfile(k, p)
        return p, None, b, a
    todo = sum(not os.path.exists(k + '.txt') for _, k in jobs)
    if todo: print('making %d model%s ready for the phone\'s graphics chip (once; a few seconds each) ...' % (todo, '' if todo == 1 else 's'), flush=True)
    n = before = after = 0
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 1)) as ex:
        for p, bad, b, a in ex.map(make, jobs):
            if bad: print('ARC warn android: %s keeps its textures as they are: %s' % (os.path.relpath(p, top), bad))
            n += b > 0; before += b; after += a
    return n, before, after


if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit(__doc__)
    print('%d %d' % one(sys.argv[1], sys.argv[2]))

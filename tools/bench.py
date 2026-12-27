#!/usr/bin/env python3
"""ARC's benchmark (0.10.69): build.bat bench / ./build.sh bench build bench/bench.c and hand it to this.

    build.bat bench                       every feature, one at a time, at 1920x1080: about two minutes
    build.bat bench --quick               a quarter of the frames
    build.bat bench --only aa,light       only those groups or names (build.bat bench --list shows them)
    build.bat bench --size 2560x1440      another picture size
    build.bat bench --note "new driver"   a remark kept with the numbers
    build.bat bench --compare FILE        against this result instead of the last one (none: against nothing)

Each run is kept in bench/results: a .json with the numbers and latest.md to read. A run is compared with the newest one of the same card,
renderer and size. For steady numbers close other programs, leave the window alone while it runs and plug a laptop in.
"""
import argparse, datetime, glob, json, os, re, subprocess, sys, tempfile

ARC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WIN = os.name == 'nt'


def play(exe, args, label):
    """one run of the program: its JSON"""
    fd, out = tempfile.mkstemp(suffix='.json'); os.close(fd); os.unlink(out)
    if label: print(label, flush=True)
    p = subprocess.Popen([exe] + args + ['--bench-out', out], cwd=os.path.join(ARC, 'bench'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    tail = []
    for raw in p.stdout:
        l = raw.decode('utf-8', 'replace').rstrip()
        tail = (tail + [l])[-12:]
        if l.startswith('ARC bench ') or 'ARC error' in l: print('  ' + l.replace('ARC bench ', '', 1), flush=True)
    p.wait()
    try:
        with open(out, encoding='utf-8') as f: r = json.load(f)
        os.unlink(out); return r
    except (OSError, ValueError):
        print('ARC error bench: the benchmark stopped without a result (exit code %s). Its last lines:' % p.returncode)
        for l in tail: print('  ' + l)
        return None


def key(c): return c['group'] + ' / ' + c['name']


def before(folder, r, given):
    """the result to compare with: (data, name) or (None, '')"""
    if given == 'none': return None, ''
    files = [given] if given else sorted(glob.glob(os.path.join(folder, '*.json')), reverse=True)
    for f in files:
        try:
            with open(f, encoding='utf-8') as h: o = json.load(h)
        except (OSError, ValueError) as e:
            if given: print('ARC error bench: cannot read %s: %s' % (given, e))
            continue
        if given or all(o.get(k) == r.get(k) for k in ('gpu', 'backend', 'width', 'height')): return o, os.path.basename(f)
    return None, ''


def BUT(c): return c['name'].startswith('all but ')


def report(r, old, oldname):
    """the lines of latest.md"""
    gpu = any(c['gpu_ms'] > 0 for c in r['cases']); m = 'gpu_ms' if gpu else 'frame_ms'
    base = next((c for c in r['cases'] if c['group'] == 'base'), None)
    was = {key(c): c for c in old['cases']} if old else {}
    out = ['# ARC benchmark: %s' % r['date'], '', 'ARC %s, %s, %s, %d x %d, %d frames a case.%s' % (r['version'], r['gpu'] or 'no graphics card', r['backend'], r['width'], r['height'], r['frames'], (' ' + r['note']) if r.get('note') else ''), '']
    if old: out += ['Change: against %s (ARC %s%s).' % (oldname, old.get('version', '?'), (', ' + old['note']) if old.get('note') else ''), '']
    head = ['feature', 'frame ms', 'fps', 'graphics card ms', 'adds ms', 'CPU ms', 'slowest 1% ms', 'triangles'] + (['change'] if old else [])
    out += ['| ' + ' | '.join(head) + ' |', '|' + '---|' * len(head)]
    changed = []
    for c in (c for c in r['cases'] if not BUT(c)):
        row = [key(c), '%.2f' % c['frame_ms'], '%.0f' % (1000 / c['frame_ms']) if c['frame_ms'] > 0 else '-', '%.2f' % c['gpu_ms'] if gpu else '-',
               '%+.2f' % (c[m] - base[m]) if base and c is not base else '-', '%.2f' % c['cpu_ms'], '%.2f' % c['p99_ms'], '{:,}'.format(c['triangles'])]
        if c['group'] == 'cpu' and c['tick_ms'] > 0.05: row[5] += ' + %.2f tick' % c['tick_ms']
        if old:
            o = was.get(key(c)); t = 'new'
            if o:
                a, b = o[m], c[m]; pc = (b - a) / a * 100 if a > 0 else 0; big = abs(pc) >= 10 and abs(b - a) >= 0.05
                t = '%+.0f%%' % pc + (' **%s**' % ('slower' if pc > 0 else 'faster') if big else '')
                if big: changed.append('%s: %.2f -> %.2f ms' % (key(c), a, b))
            row.append(t)
        out.append('| ' + ' | '.join(row) + ' |')
    out += ['', '"adds" is the time over the plain town (%s). Changes under 10%% or 0.05 ms are noise.' % ('on the graphics card' if gpu else 'the whole frame: no graphics card timer here')]
    full = next((c for c in r['cases'] if c['name'] == 'everything at once'), None); less = [c for c in r['cases'] if BUT(c)]
    if full and less:   # 0.10.72: what a feature costs among the others can be far from what it costs alone
        out += ['', '## With everything on: what each feature costs there', '', 'Everything at once, with one thing left out: the time that saves. Much more than the feature adds alone = it is slow together with another.', '',
                '| left out | %s ms | saves ms | CPU ms |' % ('graphics card' if gpu else 'frame') + (' before |' if old else ''), '|---|---|---|---|' + ('---|' if old else '')]
        for c in sorted(less, key=lambda c: c[m]):
            o = was.get(key(c)); out.append('| %s | %.2f | %+.2f | %.2f |' % (c['name'][8:], c[m], full[m] - c[m], c['cpu_ms']) + (' %s |' % ('%.2f' % o[m] if o else '-') if old else ''))
    if r['quality']:
        qwas = {q['aa']: q for q in old.get('quality', [])} if old else {}
        out += ['', '## Anti-aliasing: how close to the true picture', '', 'Far: the camera drifts slowly past thin aerials, fences and brick. Close: running and turning past brick with something held in front. error: how',
                'far off each picture is (0 = perfect); shimmer: how much it flickers from one frame to the next beyond what the true picture does; sharp: how',
                'much of the fine detail is kept (1 = all; more is roughness).', '', '| kind | far: error | far: shimmer | close: error | close: sharp |' + (' before |' if qwas else ''), '|---|---|---|---|---|' + ('---|' if qwas else '')]
        for q in r['quality']:
            four = lambda x: '%.2f | %.2f | %.2f | %.2f' % (x['error'], x['shimmer'], x['close_error'], x['close_sharp'])
            l = '| %s | %s |' % (q['aa'], four(q))
            if qwas: o = qwas.get(q['aa']); l += ' %s |' % four(o).replace(' | ', ', ') if o and 'close_error' in o else ' - |'
            out.append(l)
    return out, changed


def main():
    a = argparse.ArgumentParser(prog='build.bat bench' if WIN else './build.sh bench', description=__doc__.split('\n\n')[0])
    a.add_argument('--exe', required=True, help=argparse.SUPPRESS); a.add_argument('--quick', action='store_true'); a.add_argument('--only', nargs='+', default=[]); a.add_argument('--size', default='1920x1080')
    a.add_argument('--frames', type=int, default=0, help='measured frames a case (240)'); a.add_argument('--note', default=''); a.add_argument('--compare', default=''); a.add_argument('--list', action='store_true')
    a.add_argument('--no-msaa', action='store_true', help='skip the runs with 2x, 4x and 8x multisampling'); a.add_argument('--out', default=os.path.join(ARC, 'bench', 'results'), help='folder for the results')
    a.add_argument('--test', action='store_true', help="ARC's own test: tiny, no window, and checks what comes out")
    o = a.parse_args(); o.only = ','.join(o.only)   # (PowerShell makes two words of town,all)
    exe = os.path.abspath(o.exe)
    if o.list: return subprocess.call([exe, '--headless', '--bench-list'], cwd=os.path.join(ARC, 'bench'))
    if not re.fullmatch(r'\d+x\d+', o.size): print('ARC error bench: --size wants something like 1920x1080'); return 1
    base = ['--headless', '--render-all', '--size', '160x90', '--bench-frames', '2', '--bench-short'] if o.test else ['--size', o.size, '--bench-frames', str(o.frames or (60 if o.quick else 240))]
    r = play(exe, base + (['--bench-only', o.only] if o.only else []), 'ARC benchmark: a window opens and closes by itself; leave it alone meanwhile')
    if not r: return 1
    names = [c['name'] for c in r['cases']]; aa = 'fxaa' in names or 'taa' in names or bool(r['quality'])
    if aa and not o.no_msaa and not o.test:
        for n in (2, 4, 8):   # (multisampling is chosen when a window opens, so each needs its own run)
            q = play(exe, base + ['--msaa', str(n), '--bench-only', 'no anti-aliasing,quality'], '%dx multisampling' % n)
            if not q: continue
            bare = next((k for k in r['quality'] if k['aa'] == 'none'), None)
            if bare and q['quality'] and all(abs(q['quality'][0][k] - bare[k]) < 0.02 for k in ('error', 'shimmer')): print('  not available on this card: left out'); continue   # (ARC then draws without it)
            for c in q['cases']: c['name'] = 'msaa %d' % n; r['cases'].insert(max(i for i, k in enumerate(r['cases']) if k['group'] == 'aa') + 1 if any(k['group'] == 'aa' for k in r['cases']) else len(r['cases']), c)
            r['quality'] += q['quality']
    now = datetime.datetime.now(); r['date'] = now.strftime('%d %b %Y %H:%M'); r['note'] = o.note
    folder = os.path.abspath(o.out); os.makedirs(folder, exist_ok=True); old, oldname = before(folder, r, o.compare)
    card = re.sub(r'[^a-z0-9]+', '-', (r['gpu'] or r['backend']).lower()).strip('-')[:40]
    name = '%s_%s_%s_%dx%d.json' % (now.strftime('%Y-%m-%d_%H%M%S'), r['version'], card, r['width'], r['height'])
    with open(os.path.join(folder, name), 'w', encoding='utf-8') as f: json.dump(r, f, indent=1)
    lines, changed = report(r, old, oldname)
    with open(os.path.join(folder, 'latest.md'), 'w', encoding='utf-8') as f: f.write('\n'.join(lines) + '\n')
    gpu = any(c['gpu_ms'] > 0 for c in r['cases']); b = next((c for c in r['cases'] if c['group'] == 'base'), None)
    print('\n==== ARC benchmark: %s, %s, %d x %d ====' % (r['version'], r['gpu'] or r['backend'], r['width'], r['height']))
    print('  %-40s %9s %9s %9s %9s' % ('', 'fps', 'frame ms', 'card ms', 'adds ms')); m = 'gpu_ms' if gpu else 'frame_ms'
    for c in (c for c in r['cases'] if not BUT(c)): print('  %-40s %9.0f %9.2f %9s %9s' % (key(c), 1000 / max(c['frame_ms'], 1e-3), c['frame_ms'], '%.2f' % c['gpu_ms'] if gpu else '-', '%+.2f' % (c[m] - b[m]) if b and c is not b else ''))
    full = next((c for c in r['cases'] if c['name'] == 'everything at once'), None); less = sorted((c for c in r['cases'] if BUT(c)), key=lambda c: c[m])
    if full and less: print('  with everything on, leaving one out saves (ms): ' + ', '.join('%s %.2f' % (c['name'][8:], full[m] - c[m]) for c in less))
    for q in r['quality']: print('  picture, %-10s far: error %5.2f  shimmer %5.2f   close: error %5.2f  sharp %4.2f' % (q['aa'], q['error'], q['shimmer'], q['close_error'], q['close_sharp']))
    if old: print('  against %s: %s' % (oldname, 'nothing changed by 10% or more' if not changed else '')); [print('    ' + c) for c in changed]
    print('saved: %s and latest.md in %s' % (name, os.path.relpath(folder, ARC) if folder.startswith(ARC) else folder))
    if o.test:
        q = {x['aa']: x for x in r['quality']}; bad = []
        if len(r['cases']) < 20: bad.append('only %d cases ran' % len(r['cases']))
        if set(q) != {'none', 'fxaa', 'taa'}: bad.append('no quality numbers')
        elif not (q['taa']['error'] < q['fxaa']['error'] < q['none']['error'] and q['taa']['shimmer'] < 0.6 * q['none']['shimmer']): bad.append('taa is not better than fxaa and nothing: %s' % r['quality'])
        if 'taa' in q and not (q['taa']['close_error'] < q['none']['close_error'] and q['taa']['close_sharp'] > 0.9): bad.append('taa is soft close up: %s' % q['taa'])
        for b in bad: print('ARC test FAIL bench: ' + b)
        print('ARC test %s bench' % ('FAILED' if bad else 'OK')); return 1 if bad else 0
    return 0


if __name__ == '__main__': sys.exit(main())

#!/usr/bin/env python3
"""ARC's own tests, on every core (build.bat test and build.sh test run this).

    build.bat test                    everything; full log in build/test.log, one line per stage at the end
    build.bat test -j 4               at most 4 jobs at once (default: one per processor)
    build.bat test --only water       only the jobs with "water" in their name (and what they need); several: water,haze
    build.bat test --list             the jobs

The engine is compiled once and linked into every test program; checks that don't need each other run side by side. A
failure does not stop the rest: all of them are listed at the end. Each job's whole output goes to the log, a failed
one's end also to the screen. On Windows run it through build.bat, which sets up the compiler.
"""
import glob, argparse, os, re, shutil, subprocess, sys, threading, time

ARC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WIN = os.name == 'nt'
PY = sys.executable
X = '.exe' if WIN else ''
B = 'build'
OBJ = os.path.join(B, 'test')
O = '.obj' if WIN else '.o'
ENGINE = os.path.join(OBJ, 'arc_headless' + O)
DEBUG = bool(os.environ.get('DEBUG')) and not WIN
if WIN: CC = ['cl', '/nologo', '/std:c11', '/O2', '/W3', '/MT', '/D_CRT_SECURE_NO_WARNINGS', '/Iinclude', '/DARC_HEADLESS_ONLY']
else:
    CC = os.environ.get('CC', 'cc').split() + (['-O0', '-g', '-fsanitize=address,undefined'] if DEBUG else ['-O2']) + \
         ['-std=c11', '-Wall', '-Wextra', '-ffp-contract=off', '-Iinclude', '-D_GNU_SOURCE', '-DARC_HEADLESS_ONLY']


class Failed(Exception): pass


class Job:
    def __init__(self, name, fn, needs=(), cost=1, stage=None):
        self.name, self.fn, self.needs, self.cost, self.stage = name, fn, list(needs), cost, stage
        self.out, self.ok, self.secs = [], None, 0.0

    def say(self, text): self.out.append(text.rstrip('\n'))

    def run(self, cmd, cwd=ARC, env=None, ok=(0,), quiet=False):
        """run a command, keep its output; Failed when it exits with another code than ok"""
        for attempt in range(5):   # Windows can refuse a new unsigned exe for a moment (tools/run_retry.py)
            try:
                p = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=dict(os.environ, **(env or {})))
                break
            except OSError as e:
                if getattr(e, 'winerror', None) not in (4551, 1260) and 'Application Control' not in str(e): raise
                if attempt == 4: raise Failed('Windows blocked %s (Smart App Control: a new unsigned exe). Run the test again.' % cmd[0])
                time.sleep(2 + 2 * attempt)
        text = p.stdout.decode('utf-8', errors='replace').replace('\r\n', '\n')
        bad = p.returncode not in ok
        if text.strip() and (bad or not quiet): self.say(text)
        if bad: raise Failed('exit code %d: %s' % (p.returncode, ' '.join(cmd)[:200]))
        return text


JOBS = {}


def job(name, fn, needs=(), cost=1, stage=None):
    JOBS[name] = Job(name, fn, needs, cost, stage); return name


# ---------------------------------------------------------------- programs
def compile_c(src, obj, *more):
    def fn(j):
        os.makedirs(os.path.join(ARC, os.path.dirname(obj)), exist_ok=True)
        j.run(CC + list(more) + (['/c', src, '/Fo' + obj] if WIN else ['-c', src, '-o', obj]))
    return fn


def program(name, src, cost=2, needs=()):
    """compile src, link it with the engine -> the name of the link job; the exe is build/NAME"""
    obj = os.path.join(OBJ, name + O); exe = os.path.join(B, name + X)
    job('compile ' + name, compile_c(src, obj), needs, cost)
    def link(j): j.run(['cl', '/nologo', '/MT', obj, ENGINE, '/Fe' + exe] if WIN else CC + [obj, ENGINE, '-o', exe, '-lm'], quiet=True)
    return job('link ' + name, link, ['compile ' + name, 'engine'], cost=50)


def check(name, md, exe, needs, cost=1, *more):
    def fn(j): j.run([PY, 'tools/arc_check.py', md, '--exe', os.path.join(B, exe + X)] + list(more))
    job('check ' + name, fn, needs, cost, 'acceptance checks')


def script(name, args, needs=(), cost=1, env=None):
    job(name, lambda j: j.run([PY] + args, env=env() if env else None), needs, cost)


def prebuilt():
    """the templates' own build scripts take the engine from here (0.10.65); not under DEBUG, whose objects need other flags"""
    return {} if DEBUG else {'ARC_HEADLESS_OBJ': os.path.join(ARC, ENGINE)}


# ---------------------------------------------------------------- the list
def fixtures(j):
    m = lambda *a: j.run([PY, 'tools/mesh2arcm.py'] + list(a), quiet=True)
    have = lambda mods: subprocess.run([PY, '-c', 'import ' + mods], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0
    p = lambda *a: os.path.join(ARC, B, *a)
    m('tests/pyramid.obj', 'build/pyramid.arcm'); m('tests/pyramid.obj', 'build/pyramid.axm', '--axm'); m('tests/pyramid.obj', 'build/pyramid_v2.arcm', '--v2')
    m('tests/pyramid.obj', 'build/pyramid_mat.arcm', '--metallic', '1', '--roughness', '0.25')
    for n, mods, extra in (('toycar', 'numpy, PIL', ['--png']), ('toyface', 'numpy', [])):   # made afresh where the modules are, so the converter is tested too
        shutil.copyfile(os.path.join(ARC, 'tests', n + '.arcm'), p(n + '.arcm'))
        if have(mods): m('tests/%s.glb' % n, 'build/%s.arcm' % n, *extra)
    def text(path, s): open(path, 'w', newline='').write(s)
    os.makedirs(p('packsrc', 'inpack'), exist_ok=True); shutil.copyfile(p('pyramid.arcm'), p('packsrc', 'inpack', 'pyr.arcm')); text(p('packsrc', 'inpack', 'hello.txt'), 'hello pack ' * 50)
    j.run([PY, os.path.join(ARC, 'tools', 'arcpak.py'), '../test.arcpak', 'inpack'], cwd=p('packsrc'), quiet=True)
    shutil.rmtree(p('wpsrc'), ignore_errors=True); os.makedirs(p('wpsrc', 'assets', 'first')); os.makedirs(p('wpsrc', 'assets', 'lvl'))
    shutil.copyfile(p('pyramid.arcm'), p('wpsrc', 'assets', 'lvl', 'pyr.arcm')); text(p('wpsrc', 'assets', 'first', 'a.txt'), 'first file'); text(p('wpsrc', 'assets', 'lvl', 'hello.txt'), 'level text ' * 40)
    j.run([PY, os.path.join(ARC, 'tools', 'web_packs.py'), 'assets', '../wpout', '../wpstage', '--packs', 'lvl'], cwd=p('wpsrc'), quiet=True)


def self_test(j):
    j.run([os.path.join(ARC, B, 'arc_test' + X), '--headless', '--cmd', 'step 2; tap A; type hi; axis RX 0.25; release; args ' + ' '.join('a%d' % i for i in range(1, 21)) +
           '; step 3; shot arc_test_shot.png; step 20'], cwd=os.path.join(ARC, B))


def want(j, text, yes=(), no=()):
    for w in yes:
        if w not in text: raise Failed('not in the output: ' + w)
    for w in no:
        if w in text: raise Failed('should not be in the output: ' + w)


def doctor(j):
    t = j.run([PY, 'tools/arc_doctor.py', 'tests/doctor_fixture'], ok=(0, 1))
    want(j, t, ['asset "missing.png" not found', 'rand() in game code', 'inside tick()', 'uses ARC 0.10.6'], ['comment_only', 'arc_packs.txt', 'lvl.arcpak', 'view.png', 'notes_out', 'made_at_run_time'])
    j.say('ARC ok doctor')


def two_blocks(j):   # 0.10.12: every block runs; one fails on purpose. (Its `game samples/x.c` line builds through build.sh / build.bat)
    want(j, j.run([PY, 'tools/arc_check.py', 'tools/tests/two_blocks.md'], ok=(1,), env=prebuilt()), ['2/3 blocks passed'])


def do_flag(j):   # 0.10.56
    want(j, j.run([os.path.join(ARC, B, 'haze_headless' + X), '--do', 'fps', 'on', '--frames', '2'], cwd=ARC), ['ARC ok fps on'])


def quick_source(j):
    s = open(os.path.join(ARC, 'docs', 'QUICK.md'), encoding='utf-8').read()
    open(os.path.join(ARC, B, 'quick_example.c'), 'w', encoding='utf-8').write(re.search(r'```c\n(.*?)```', s, re.S).group(1))


def quick_example(j):
    want(j, j.run([os.path.join(ARC, B, 'quick_example' + X), '--headless', '--cmd', 'press D; step 90; dump; quit'], cwd=os.path.join(ARC, B)), ['"tick":90']); j.say('ARC ok quick example')


def importing(j):
    shutil.rmtree(os.path.join(ARC, B, 'import_test'), ignore_errors=True)
    want(j, j.run([PY, 'tools/arc_import.py', 'tests/pyramid.obj', '--game', 'build/import_test', '--height', '2'], env=prebuilt()), ['triangles 6', 'arc_mesh_load("assets/meshes/pyramid.arcm")'])
    if not os.path.exists(os.path.join(ARC, B, 'import_test', 'build', 'import', 'pyramid.png')): raise Failed('no preview picture')
    j.say('ARC ok import')


def release(j):
    want(j, j.run([PY, 'tools/arc_release.py', '--game', 'tests/doctor_fixture', '--dry-run'], ok=(0, 1)), ['doctor  FAIL'] + ([] if WIN else ['build.sh not found'])); j.say('ARC ok release dry run')


OWN_BUILD = 'cards'   # this template compiles the engine with its own build script, so that road is tested too


def template(t):
    def fn(j):
        d = 'build/tpl_' + t; shutil.rmtree(os.path.join(ARC, d), ignore_errors=True)
        j.run([PY, 'tools/new_game.py', d, '--template', t, '--title', 'Template ' + t], quiet=True)
        j.run([PY, 'tools/arc_check.py', d + '/tests/acceptance.md', '-j', '4'], env={} if t == OWN_BUILD else prebuilt())
    return fn


def post(j): j.run([os.path.join(ARC, B, 'arc_test_post' + X), '--headless', '--render-all', '--msaa', '0', '--frames', '300'], cwd=os.path.join(ARC, B))


def plan(workers):
    job('engine', compile_c('src/arc.c', ENGINE), cost=1000)
    job('fixtures', fixtures, cost=5)
    job('self-test', self_test, [program('arc_test', 'tests/test_core.c', cost=9), 'fixtures'], cost=5)
    for name, src in (('check_game', 'tests/check_game.c'), ('board', 'samples/board/board.c'), ('terrain', 'samples/terrain/terrain.c'), ('lights', 'samples/lights/lights.c'),
                      ('action', 'samples/action/action.c'), ('rts', 'samples/rts/rts.c'), ('netarena', 'samples/netarena/netarena.c'), ('water', 'samples/water/water.c'),
                      ('looks', 'samples/looks/looks.c'), ('screens', 'samples/screens/screens.c'), ('haze', 'samples/haze/haze.c'), ('review', 'tests/review_game.c'),
                      ('target', 'tests/target_game.c'), ('level', 'tests/level_game.c'), ('split', 'tests/split_game.c'), ('demo', 'samples/demo/demo.c'), ('day', 'samples/day/day.c'), ('scene', 'samples/scene/scene.c'), ('plants', 'samples/plants/plants.c'), ('land', 'samples/land/land.c'), ('sea', 'samples/sea/sea.c'), ('animals', 'samples/animals/animals.c'), ('mic', 'samples/mic/mic.c')):
        program(name + '_headless', src)
    L = lambda n: ['link %s_headless' % n]
    for name, exe, cost in (('request', 'check_game', 1), ('board', 'board', 1), ('terrain_colour', 'terrain', 1), ('glow_mask', 'lights', 2), ('action', 'action', 1), ('rts', 'rts', 2),
                            ('net16', 'netarena', 1), ('water_island', 'water', 1), ('water_style', 'water', 3), ('looks', 'looks', 1), ('screens', 'screens', 1), ('haze', 'haze', 1),
                            ('review', 'review', 1), ('card', 'review', 1), ('target', 'target', 1), ('target_immediate', 'target', 1), ('level', 'level', 1), ('level_launch', 'level', 1),
                            ('split', 'split', 3), ('line', 'demo', 1), ('touch', 'demo', 1), ('nan', 'demo', 1), ('text', 'demo', 1), ('save_path', 'demo', 1), ('command_clash', 'demo', 1),
                            ('offset2d', 'demo', 1), ('lines2d', 'demo', 4), ('open_url', 'demo', 1), ('day', 'day', 2), ('scene', 'scene', 2), ('weather', 'day', 2), ('plants', 'plants', 2), ('land', 'land', 2), ('sea', 'sea', 2), ('animals', 'animals', 2), ('mic', 'mic', 1), ('voice', 'netarena', 1), ('music_loop', 'demo', 1), ('scroll_panel', 'demo', 7), ('demo', 'demo', 7), ('water', 'demo', 1)):
        check(name if name != 'request' else 'request file', 'tests/check_request.md' if name == 'request' else 'tests/%s_check.md' % name, exe + '_headless', L(exe) + (['fixtures'] if name == 'request' else []), cost)
    job('--do flag', do_flag, L('haze'))
    job('every block runs', two_blocks, ['engine'], cost=40)
    script('request tool', ['tools/arc_request.py', 'tests/offset2d_check.md', '--game', 'test', '--dry-run'])
    script('android pack', ['tests/android_pack_test.py'])   # 0.11.1
    script('launch prompt', ['tests/launch_prompt_test.py'])
    script('line width', ['tests/line_width_test.py', os.path.join(B, 'demo_headless' + X)], L('demo'))
    script('touch replay', ['tests/touch_replay_test.py', os.path.join(B, 'demo_headless' + X)], L('demo'))
    job('doctor', doctor); script('api docs', ['tools/gen_api_docs.py', '--check'])
    job('quick source', quick_source); job('quick example', quick_example, [program('quick_example', 'build/quick_example.c', needs=['quick source'])])
    job('import', importing, ['engine'], cost=20); job('release dry run', release)
    names = [l.split()[0] for l in subprocess.run([PY, 'tools/new_game.py', '--list-templates'], cwd=ARC, capture_output=True, text=True).stdout.splitlines() if l.strip()]
    for t in names: job('template ' + t, template(t), [] if t == OWN_BUILD else ['engine'], {'fps': 90, OWN_BUILD: 45}.get(t, 20), 'templates')
    script('warnings', ['tools/warn_check.py', '-j', str(max(1, workers // 2))] + (['--msvc'] if WIN else []), cost=60)   # 0.9.8: any warning fails
    program('headless_game', 'tests/headless_game.c')
    script('headless tools', ['tests/headless_tools_test.py', os.path.join(B, 'headless_game' + X)], ['link headless_game'], 15)
    script('MCP server', ['tests/mcp_test.py', os.path.join(B, 'target_headless' + X)], L('target'))
    script('agent tools', ['tests/agent_tools_test.py', '--exe', os.path.join(B, 'board_headless' + X)], L('board'), 60, prebuilt)
    lean = os.path.join(OBJ, 'lean_engine' + O)   # 0.10.75: ARC with all but the renderer left out still builds (warnings show) and runs
    mingw = None if WIN else shutil.which('x86_64-w64-mingw32-gcc')
    if mingw:   # the tests' own code as Windows sees it (its headers are not where Linux has them)
        def windows(j):
            for s in ('test_core', 'test_post'): j.run([mingw, '-std=c11', '-O0', '-Wall', '-Wextra', '-Wno-misleading-indentation', '-Werror', '-Iinclude', '-DARC_HEADLESS_ONLY', '-c', f'tests/{s}.c', '-o', f'{B}/{s}_win.o'])
            j.run([mingw, '-std=c11', '-O0', '-w', '-Iinclude', '-c', 'src/arc.c', '-o', f'{B}/arc_win.o'])   # and the engine with its window and Direct3D (0.10.89)
        job('compile for Windows', windows, cost=60)
    ndk = sorted(glob.glob(os.path.join(os.environ.get('ANDROID_HOME') or os.path.join(os.environ.get('LOCALAPPDATA', ''), 'Android', 'Sdk'), 'ndk', '*', 'toolchains', 'llvm', 'prebuilt', '*', 'bin', 'clang' + X)))
    if ndk:   # 0.10.96: where Android's compiler is, the engine still has to suit it
        def android(j): j.run([ndk[-1], '--target=aarch64-linux-android26', '-std=c11', '-O0', '-w', '-fPIC', '-D_GNU_SOURCE', '-Iinclude', '-I' + os.path.join(ndk[-1].split('toolchains')[0], 'sources', 'android', 'native_app_glue'), '-c', 'src/arc.c', '-o', f'{B}/arc_android.o'])
        job('compile for Android', android, cost=40)
    job('lean engine', compile_c('src/arc.c', lean, *['-DARC_NO_' + p for p in ('AGENT', 'NET', 'EDITOR', 'OPUS', 'MP3')]), cost=600)
    job('compile lean_hello', compile_c('samples/hello/hello.c', os.path.join(OBJ, 'lean_hello' + O)))
    def lean_link(j):
        o = os.path.join(OBJ, 'lean_hello' + O); exe = os.path.join(B, 'lean_hello' + X)
        j.run(['cl', '/nologo', '/MT', o, lean, '/Fe' + exe] if WIN else CC + [o, lean, '-o', exe, '-lm'], quiet=True)
    job('link lean_hello', lean_link, ['lean engine', 'compile lean_hello'])
    script('web lean', ['tests/web_lean_test.py', os.path.join(B, 'lean_hello' + X)], ['link lean_hello'])
    program('bench_headless', 'bench/bench.c')   # 0.10.69
    script('benchmark', ['tools/bench.py', '--test', '--exe', os.path.join(B, 'bench_headless' + X), '--out', os.path.join(OBJ, 'bench'), '--compare', 'none'], ['link bench_headless'], 12)
    job('post and shadow', post, [program('arc_test_post', 'tests/test_post.c', cost=3)], 10)



# ---------------------------------------------------------------- running them
def choose(only):
    if not only: return dict(JOBS)
    words = [w.strip().lower() for w in only.split(',') if w.strip()]; todo = [n for n in JOBS if any(w in n.lower() for w in words)]; got = {}
    if not todo: sys.exit('no job called "%s" (--list shows them)' % only)
    while todo:
        n = todo.pop()
        if n not in got: got[n] = JOBS[n]; todo += JOBS[n].needs
    return {n: JOBS[n] for n in JOBS if n in got}


def run_all(jobs, workers, log):
    lock = threading.Condition(); waiting = dict(jobs); running = set(); t0 = time.time(); done = [0]
    def next_job():
        ready = [j for j in waiting.values() if all(jobs[n].ok is not None for n in j.needs)]
        return max(ready, key=lambda j: j.cost) if ready else None   # the longest first
    def worker():
        while True:
            with lock:
                while True:
                    if not waiting: return
                    j = next_job()
                    if j: break
                    lock.wait()
                del waiting[j.name]; running.add(j.name)
            t = time.time(); broken = [n for n in j.needs if not jobs[n].ok]
            try:
                if broken: raise Failed('not run: "%s" failed' % broken[0])
                j.fn(j); ok = True
            except Failed as e: j.say('ARC error job %s: %s' % (j.name, e)); ok = False
            except Exception as e: j.say('ARC error job %s: %s: %s' % (j.name, type(e).__name__, e)); ok = False
            j.secs = time.time() - t
            with lock:
                j.ok = ok; running.discard(j.name); done[0] += 1; text = '\n'.join(j.out)
                log.write('\n######## %s (%s, %.1f s)\n%s\n' % (j.name, 'ok' if ok else 'FAILED', j.secs, text)); log.flush()
                if not ok or not j.name.startswith(('compile', 'link')): print('[%3d/%d %4.0f s] %-7s %-22s %6.1f s' % (done[0], len(jobs), time.time() - t0, 'ok' if ok else 'FAILED', j.name, j.secs), flush=True)
                if not ok and not broken: print('\n'.join('      ' + l for l in text.splitlines()[-25:]), flush=True)
                lock.notify_all()
    ts = [threading.Thread(target=worker, daemon=True) for _ in range(workers)]
    for t in ts: t.start()
    for t in ts:
        while t.is_alive(): t.join(0.5)   # (so Ctrl+C works on Windows)
    return time.time() - t0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('-j', type=int, default=os.cpu_count() or 2, metavar='N'); ap.add_argument('--only', nargs='+', metavar='WORDS'); ap.add_argument('--list', action='store_true')
    a = ap.parse_args(); a.only = ','.join(a.only) if a.only else None   # (PowerShell makes two words of water,haze)
    workers = max(1, a.j); os.chdir(ARC); os.makedirs(OBJ, exist_ok=True)
    if WIN and not a.list and not shutil.which('cl'): sys.exit('run it as: build.bat test   (it sets up the compiler)')
    plan(workers); jobs = choose(a.only)
    if a.list: print('\n'.join(n for n in jobs if not n.startswith(('compile', 'link')))); return 0
    path = os.path.join(B, 'test.log'); print('ARC tests: %d jobs, %d at once' % (len(jobs), workers), flush=True)
    with open(path, 'w', encoding='utf-8') as log:
        secs = run_all(jobs, workers, log)
        for stage in ('acceptance checks', 'templates'):
            js = [j for j in jobs.values() if j.stage == stage]; bad = [j.name for j in js if not j.ok]
            if js: log.write('ARC error %s: %s\n' % (stage, ', '.join(bad)) if bad else 'ARC ok %s %d\n' % (stage, len(js)))
    slow = sorted(jobs.values(), key=lambda j: -j.secs)[:4]; bad = [n for n, j in jobs.items() if not j.ok]
    print('\n%.0f s; longest: %s' % (secs, ', '.join('%s %.0f s' % (j.name, j.secs) for j in slow)))
    if a.only: print('==== %s ==== (log: %s)' % ('FAILED: ' + ', '.join(bad) if bad else 'PASSED', path)); return 1 if bad else 0
    r = subprocess.run([PY, 'tools/test_summary.py', path]).returncode; return r or (1 if bad else 0)


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
"""ARC 0.10.22 web test of per-device textures (headless Chromium through tests/web_run.js; emsdk; numpy + Pillow).

    python3 tests/web_astc_test.py [--no-build]

Makes assets/lvl/wall.arct with its phone copy wall.astc.arct (texcompress.py --astc), splits them into packs
(web_packs.py: lvl.arcpak, lvl.bc.arcpak, lvl.astc.arcpak), builds tests/web_astc.c and runs it twice: as a desktop
browser (BC1 chosen, only the BC pack fetched) and with --prefer-astc as a phone would choose (ASTC uploaded as ASTC
blocks, only the ASTC pack fetched). Chromium's SwiftShader takes ASTC, so the GPU's own ASTC decode is compared with
ARC's. Exit code 0 when both runs pass.
"""
import os, shutil, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
OUT = os.path.join(ROOT, 'build', 'webtest_astc')
EMCC = ('command -v emcc >/dev/null || source "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1; emcc -std=c11 -Iinclude -Wall -Wextra ' + os.environ.get('ARC_WEB_FLAGS', '-O2') + ' -ffp-contract=off tests/web_astc.c src/arc.c '
        '-o {out}/astc.html --shell-file web/shell.html -sUSE_WEBGL2=1 -sMIN_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 '
        '-sEXPORTED_FUNCTIONS=_main,_malloc,_free,_arc_web_audio_fill,_arc_web_command -sEXPORTED_RUNTIME_METHODS=lengthBytesUTF8,stringToUTF8,HEAPF32 {pre}')
WALL = os.path.join(ROOT, 'templates', 'deck', 'assets', 'textures', 'wall.jpg')


def main():
    page = os.path.join(OUT, 'page'); stage = os.path.join(OUT, 'stage')
    if '--no-build' not in sys.argv:
        shutil.rmtree(OUT, ignore_errors=True)
        src = os.path.join(OUT, 'src', 'assets'); lvl = os.path.join(src, 'lvl'); os.makedirs(lvl); os.makedirs(os.path.join(src, 'first'))
        open(os.path.join(src, 'first', 'readme.txt'), 'w').write('first package\n')
        subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'texcompress.py'), WALL, os.path.join(lvl, 'wall.arct'), '--format', 'bc1', '--astc'], stdout=subprocess.DEVNULL)
        os.makedirs(page)
        subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'web_packs.py'), src, page, stage, '--packs', 'lvl'], stdout=subprocess.DEVNULL)
        subprocess.check_call(['bash', '-c', EMCC.format(out=page, pre='--preload-file %s@/' % stage)], cwd=ROOT)
    env = dict(os.environ, NODE_PATH=subprocess.run(['npm', 'root', '-g'], capture_output=True, text=True).stdout.strip())
    fails = 0
    for name, args in (('desktop', '--mute'), ('phone', '--mute --prefer-astc --expect-astc')):
        r = subprocess.run(['node', os.path.join(ROOT, 'tests', 'web_run.js'), page, 'astc.html', '--args', args, '--until', 'ARC test web astc',
                            '--port', '8796', '--timeout', '120'], capture_output=True, text=True, env=env, timeout=600)
        ok = r.returncode == 0 and 'ARC test web astc OK' in r.stdout
        fails += not ok
        print(('ok    ' if ok else 'FAIL  ') + name)
        for l in r.stdout.splitlines():
            if 'web astc' in l or 'FAILED' in l: print('      ' + l)
    print('ARC web astc test %s: %d failed' % ('FAILED' if fails else 'OK', fails))
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()

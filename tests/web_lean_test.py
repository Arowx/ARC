#!/usr/bin/env python3
"""ARC 0.10.75: tools/web_lean.py picks the parts a game can do without; given an exe built with everything else left out
(ARC_NO_AGENT, _NET, _EDITOR, _OPUS, _MP3), it runs and still knows `set` and the game's own commands."""
import os, subprocess, sys, tempfile
ARC = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, os.path.join(ARC, 'tools'))
import web_lean
fails = 0
def check(ok, what):
    global fails; fails += not ok
    if not ok: print('FAIL ' + what)
with tempfile.TemporaryDirectory() as t:
    def game(code, files=()):
        d = tempfile.mkdtemp(dir=t); os.makedirs(os.path.join(d, 'src')); os.makedirs(os.path.join(d, 'assets', 'sfx')); os.makedirs(os.path.join(d, 'build'))
        with open(os.path.join(d, 'src', 'main.c'), 'w') as f: f.write(code)
        with open(os.path.join(d, 'build', 'old.c'), 'w') as f: f.write('arc_editor_open(true);')
        for n, b in files:
            with open(os.path.join(d, 'assets', n), 'wb') as f: f.write(b)
        return d
    kept = lambda *a: ' '.join(sorted(web_lean.needs([game(*a)])))
    check(kept('int x; /* arc_net_host(NULL) */ // arc_editor_open("a.mp3")\nconst char *u = "http://x"; ') == '', 'comments and build/ do not count')
    check(kept('arc_net_command("x");') == 'net', 'arc_net_'); check(kept('arc_editor_open(1);') == 'editor', 'arc_editor_'); check(kept('arc_timeline_show(true);') == 'agent', 'arc_timeline_')
    check(kept('', [('sfx/a.MP3', b'')]) == 'mp3', 'an .mp3 file'); check(kept('', [('m.arcpak', b'ARCPAK..music/tune.opus..')]) == 'opus', 'a name in a pack')
    check(kept('snprintf(p, n, "sfx/%d.mp3", i); // x') == 'mp3', 'a name in the code'); check(kept('arc_sound_from_memory(d, n);') == 'mp3 opus', 'sounds from memory')
    check(kept('arc_mic_open(); arc_speech_create(32);') == 'mic opus', 'the speech codec is Opus')
    check(kept('const char *u = "https://a.b/c.opus";') == 'opus', 'a string with // in it')
r = subprocess.run([sys.executable, os.path.join(ARC, 'tools', 'web_lean.py'), os.path.join(ARC, 'samples', 'hello', 'hello.c'), '--keep', 'net,opus'], capture_output=True, text=True)
check(r.stdout.split() == ['-DARC_NO_AGENT', '-DARC_NO_SOFT', '-DARC_NO_EDITOR', '-DARC_NO_MP3', '-DARC_NO_MIC'] and 'kept net (asked for)' in r.stderr, '--keep: ' + r.stdout + r.stderr)
check(subprocess.run([sys.executable, os.path.join(ARC, 'tools', 'web_lean.py'), '.', '--keep', 'sound'], capture_output=True).returncode != 0, 'an unknown part is refused')
if len(sys.argv) > 1:
    r = subprocess.run([sys.argv[1], '--headless', '--frames', '5', '--cmd', 'set nope 1; get nope; dump; vars; editor on; quit'], capture_output=True, text=True, timeout=60); o = r.stdout
    check(r.returncode == 0 and 'ARC exit tick=' in o, 'the lean game runs: ' + o[-400:] + r.stderr[-400:])
    check(o.count('or left out of this build (ARC_NO_AGENT)') == 3 and 'ARC var nope' in o, 'its commands: ' + o[-600:])
print('web_lean_test: %s' % ('FAILED %d' % fails if fails else 'OK')); sys.exit(1 if fails else 0)

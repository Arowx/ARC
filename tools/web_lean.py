#!/usr/bin/env python3
"""ARC 0.10.75: which parts of ARC a web build can leave out (web-lean; docs/WEB.md, section 6).

  python tools/web_lean.py GAME [GAME ...] [--keep "net opus"] [--quiet]

GAME: the game's folder (its .c, .cpp and .h files and assets/), or one source file (then the folder's assets/ counts).
Prints the switches for the compiler on one line (-DARC_NO_NET ...), and what it kept and why on stderr.
Left out unless the game needs it: the agent and developer tools (commands but set / get / the game's own, dumps, console,
timeline, captures, sessions), the software renderer (the web never draws with it), networking (arc_net_*), the level editor
(arc_editor_*), Opus and MP3 (kept if a file or a name in the code ends in .opus / .ogg / .mp3, or sounds come from memory),
the microphone and the speech codec (arc_mic_*, arc_speech_*).
A wrong guess about code can't pass unseen: the link then stops and names the function. A sound of a format that was left
out prints "ARC error this build plays no ...": keep it with --keep (WEB_KEEP in the build scripts).
"""
import argparse, os, re, sys

PARTS = ('agent', 'soft', 'net', 'editor', 'opus', 'mp3', 'mic')
SKIP = {'build', 'dist', 'arc', '.git', 'tests', 'node_modules', 'sessions', 'arc_saves'}
MEMORY = r'\barc_(?:sound|music)_from_memory\b'
CODE = {'agent': r'\barc_timeline_\w+', 'net': r'\barc_net_\w+', 'editor': r'\barc_editor_\w+',
        'opus': r'[\w./%-]*\.(?:opus|ogg)\b|\barc_speech_\w+|\barc_net_voice_\w+|' + MEMORY, 'mp3': r'[\w./%-]*\.mp3\b|' + MEMORY,
        'mic': r'\barc_(?:mic|speech|net_voice)_\w+'}
FILES = {'.opus': 'opus', '.ogg': 'opus', '.mp3': 'mp3'}


def strip_comments(s):
    return re.sub(r'("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')|/\*.*?\*/|//[^\n]*', lambda m: m.group(1) or ' ', s, flags=re.S)


def walk(top):
    for d, dirs, files in os.walk(top):
        dirs[:] = sorted(x for x in dirs if x not in SKIP and not x.startswith('.'))
        for f in sorted(files): yield os.path.join(d, f)


def needs(paths):
    """{part: why} for the parts the game uses"""
    why = {}; src = []; assets = []
    for p in paths:
        if os.path.isdir(p):
            for f in walk(p): (src if f.lower().endswith(('.c', '.cpp', '.cc', '.cxx', '.h', '.hpp', '.inl')) else assets).append(f)
        else:
            if not os.path.isfile(p): sys.exit('web_lean.py: no such file or folder: ' + p)
            src.append(p); a = os.path.join(os.path.dirname(p) or '.', 'assets')
            if os.path.isdir(a): assets += list(walk(a))
    for f in src:
        with open(f, encoding='utf-8', errors='replace') as h: s = strip_comments(h.read())
        for part, rx in CODE.items():
            m = re.search(rx, s)
            if m and part not in why: why[part] = '%s in %s' % (m.group(0), os.path.basename(f))
    for f in assets:
        ext = os.path.splitext(f)[1].lower(); part = FILES.get(ext)
        if part: why.setdefault(part, os.path.basename(f))
        elif ext == '.arcpak':   # its list of names is plain text
            with open(f, 'rb') as h: names = h.read().lower()
            for e, q in FILES.items():
                if e.encode() in names: why.setdefault(q, '%s in %s' % (e, os.path.basename(f)))
    return why


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('game', nargs='+'); a.add_argument('--keep', default=''); a.add_argument('--quiet', action='store_true')
    o = a.parse_args(); why = needs(o.game)
    for k in re.split(r'[\s,]+', o.keep.strip().lower()):
        if k and k not in PARTS: sys.exit('web_lean.py: --keep %s? The parts are %s' % (k, ' '.join(PARTS)))
        if k: why[k] = 'asked for'
    out = [p for p in PARTS if p not in why]
    if not o.quiet: sys.stderr.write('ARC lean: left out %s%s\n' % (', '.join(out) or 'nothing', ''.join('; kept %s (%s)' % (p, why[p]) for p in PARTS if p in why)))
    print(' '.join('-DARC_NO_' + p.upper() for p in out))


if __name__ == '__main__': main()

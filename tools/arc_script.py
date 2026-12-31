#!/usr/bin/env python3
"""The MCP tool `arc_script` (0.11.2): a Python script that plays a game, in a process of its own.

`run()` is called by tools/arc_mcp.py. It starts this file as a second Python, which starts a fresh headless game, runs the
script with `arc` in it, and stops the game. What the script prints comes back; the error, if any, travels in a file, so
nothing printed can be mistaken for it. After `timeout` seconds the script and its game are ended from outside.

The script is ordinary Python with the user's own rights, not a sandbox: the server offers the tool only with --scripts.
"""
import codecs, json, os, re, shutil, signal, struct, subprocess, sys, tempfile, threading, time, traceback

NAME = '<script>'


class ScriptError(Exception): pass


class Arc:
    """`arc` in a script."""
    def __init__(self, game, count):
        self._g, self._count, self._lock, self._last = game, count, threading.RLock(), []

    def _send(self, line):
        with self._lock:
            if not self._g.running(): raise ScriptError('the game is no longer running')
            t0 = time.perf_counter()
            try: out = self._g.send(line, timeout=1e9, record=False)      # (the script's own timeout ends both)
            except OSError: out = ['(the game exited)']
            self._count(time.perf_counter() - t0)
            return [l for l in out if not l.startswith('ARC ready')]

    def cmd(self, commands):
        """Agent commands, separated by ; or on lines of their own -> the lines they print. An `ARC error` line raises."""
        line = '; '.join(l.strip().rstrip(';') for l in str(commands).splitlines() if l.strip())
        if not line: return []
        out = self._last = self._send(line)
        errs = [l for l in out if l.startswith('ARC error')]
        if errs: raise ScriptError('\n'.join(errs[:10]))
        if not self._g.running() and not re.search(r'(^|;)\s*quit\s*(;|$)', line):
            raise ScriptError('the game stopped during "%s"\n%s' % (line[:200], '\n'.join(out[-10:])))
        return out

    def _json(self, kind):
        out = self._send(kind)
        j = self._g.json_line(out, kind)
        if j is None: raise ScriptError('the game gave no %s\n%s' % (kind, '\n'.join(l[:300] for l in out[-5:])))
        return j

    def _look(self, kind, path):
        import arc_mcp
        j = self._json(kind)
        if not path: return j
        got = arc_mcp.pick_path(j, path)
        if '[*]' in path: return arc_mcp.arc_check.resolve('dump.' + path, {'dump': j})    # always a list, one long too
        if got == [] and '[' not in path and arc_mcp.arc_check.resolve('dump.' + path, {'dump': j}) == []:
            raise ScriptError('no "%s" in the %s (it has: %s)' % (path, kind, ', '.join(list(j)[:40])))
        return got

    def dump(self, path=None):
        """The game's state, or the part `path` names ("game.y", "game.units[0]")."""
        return self._look('dump', path)

    def frame(self, path=None):
        """What is on the screen, or a part of it ("meshes[name=coin]")."""
        return self._look('frame', path)

    def _tests(self, exprs):
        import arc_check
        lines = [l.strip() for e in exprs for l in str(e).splitlines() if l.strip()]
        snaps = {'sheet': self._g.json_line(self._last, 'sheet')}
        for e in lines:
            kind, path, op, want = arc_check.parse_expect(e)
            root = (arc_check.split_path(path) or ['dump'])[0]
            root = root if root in ('frame', 'ui', 'sheet') else 'dump'
            if root not in snaps: snaps[root] = self._json(root)
            yield (e,) + arc_check.test(kind, path, op, want, snaps)

    def expect(self, *exprs):
        """Acceptance-check lines; raises on the first that fails."""
        for e, good, got in self._tests(exprs):
            if not good: raise ScriptError('expect failed: %s   (got %s)' % (e, json.dumps(got)[:300]))

    def test(self, *exprs):
        """The same as True / False."""
        return all(good for _, good, _ in self._tests(exprs))


def explain(e, code):
    """'line 2: what went wrong', the way there and the line itself."""
    src = code.splitlines()
    if isinstance(e, SyntaxError) and e.filename == NAME: at, msg = [(e.lineno or 0, '')], '%s: %s' % (type(e).__name__, e.msg)
    else:
        at = [(f.lineno, f.name) for f in traceback.extract_tb(e.__traceback__) if f.filename == NAME]
        msg = str(e) if isinstance(e, ScriptError) else ''.join(traceback.format_exception_only(type(e), e)).strip()
    if not at: return msg
    n, fn = at[-1]
    calls = ', called from line '.join(str(l) for l, _ in reversed(at[-5:-1]))
    where = 'line %d%s%s' % (n, ' in %s()' % fn if fn and not fn.startswith('<') else '', ' (called from line %s)' % calls if calls else '')
    return '%s: %s%s' % (where, msg[:2000], '\n    ' + src[n - 1].strip()[:200] if 0 < n <= len(src) else '')


def child(work):
    """The second Python: the job comes in on stdin."""
    job = json.loads(sys.stdin.buffer.read().decode('utf-8'))
    sys.stdout.reconfigure(encoding='utf-8', errors='replace', newline='\n', write_through=True); sys.stderr = sys.stdout
    import arc_mcp
    stats, total = open(os.path.join(work, 'stats'), 'r+b', buffering=0), [0, 0.0]
    def count(dt):
        total[0] += 1; total[1] += dt
        stats.seek(0); stats.write(struct.pack('<Qd', *total))
    g, bad = arc_mcp.Game(job['game_dir']), None
    try:
        args = job['args']     # like an acceptance check: no saves from before, and none left behind for the open game to find
        if not any(x.split('=')[0] == '--save-dir' for x in args): args = args + ['--save-dir', os.path.join(work, 'saves')]
        out = g.start(job['exe'], args, False, 1e9)
        if not g.running(): raise ScriptError('the game did not start\n' + '\n'.join(out[-15:]))
        exec(compile(job['code'], NAME, 'exec'), {'__name__': '__main__', 'arc': Arc(g, count)})
    except SystemExit as e:
        if e.code not in (None, 0): bad = 'the script ended with exit(%r)' % (e.code,)
    except BaseException as e: bad = explain(e, job['code'])
    if bad is not None: open(os.path.join(work, 'error'), 'w', encoding='utf-8', newline='\n').write(bad)
    g.stop()
    sys.stdout.flush()
    os._exit(1 if bad is not None else 0)      # (a thread the script left running would keep it open)


def end_tree(p):
    """The script's Python and everything it started."""
    if os.name == 'nt': subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=0x08000000)
    else:
        try: os.killpg(p.pid, signal.SIGKILL)
        except OSError: pass
    try: p.kill()
    except OSError: pass


def run(code, exe, args, game_dir, timeout=60, max_chars=4000):
    """-> (what it printed, the error or None, game calls, seconds in the game)"""
    work = tempfile.mkdtemp(prefix='arc_script_')
    open(os.path.join(work, 'stats'), 'wb').write(struct.pack('<Qd', 0, 0.0))
    kept, dropped = [], [0]
    try:
        p = subprocess.Popen([sys.executable, '-u', os.path.abspath(__file__), '--child', work], cwd=game_dir, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, env=dict(os.environ, PYTHONUTF8='1'),
                             **({'creationflags': 0x08000000} if os.name == 'nt' else {'start_new_session': True}))
        def read():
            dec, room = codecs.getincrementaldecoder('utf-8')('replace'), max(0, max_chars)
            while True:
                b = p.stdout.read1(65536)
                t = dec.decode(b, not b)
                kept.append(t[:room]); dropped[0] += len(t) - len(t[:room]); room -= len(t[:room])
                if not b: return
        r = threading.Thread(target=read, daemon=True); r.start()
        t0, late = time.time(), False
        try:
            p.stdin.write(json.dumps({'code': code, 'exe': exe, 'args': args, 'game_dir': game_dir}).encode('utf-8')); p.stdin.close()
        except OSError: pass
        try: p.wait(timeout)
        except subprocess.TimeoutExpired: late = True
        if late or os.name != 'nt': end_tree(p)        # (anything the script started and left, too)
        p.wait(10); r.join(5)
        text, err = ''.join(kept).replace('\r\n', '\n'), None
        try: err = open(os.path.join(work, 'error'), encoding='utf-8').read()
        except OSError: pass
        if late: err = 'stopped after %g s (timeout)' % timeout
        elif err is None and p.returncode: err = "the script's Python ended with code %d" % p.returncode
        if dropped[0]: text += '\n(%d more characters cut; max_chars is %d)' % (dropped[0], max_chars)
        n, sec = struct.unpack('<Qd', open(os.path.join(work, 'stats'), 'rb').read(16))
        return text, err, n, sec
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == '__main__':
    if len(sys.argv) != 3 or sys.argv[1] != '--child': sys.exit(__doc__)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    child(sys.argv[2])

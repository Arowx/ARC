#!/usr/bin/env python3
"""ARC 0.10.4 real-time (rollback) matches online: a local arc_relay on 127.0.0.1 and headless netarena players in a
room, joined by code, playing over UDP through the relay (or straight to each other once hole punching works).

    python3 tests/relay_rollback_test.py [--exe build/netarena_headless] [--client-exe X] [--relay build/arc_relay]
                                         [--port 47970] [--ticks 3000] [--only NAME] [--keep DIR] [--web]

Builds the relay and samples/netarena headless first unless given. --client-exe runs the joining players with another
binary (e.g. "wine /abs/path/netarena_headless.exe": Windows players against a Linux hub). Every player runs with
--net-lag 80 --net-loss 5 --net-jitter 20. Each match is held at a match tick (`net stop_at`) once every input before it
is known (`net wait confirmed`), so the final states can be compared exactly; along the way the players compare state
hashes every 10 ticks (a mismatch is a desync, reported on every machine).
Scenarios:
  direct    two players: hole punching works on one machine, so they talk directly after the first moments
  relayed   two players with --net-relay-only: every datagram goes through the relay
  three     three players, relayed: the hub (the lowest player) passes each one's input to the others
  drop      the joining player is killed mid-match: the hub drops it, reports it and plays on alone; it ends cleanly
  hubdrop   the hub is killed mid-match: the other player is told (the relay says it left) and is alone
0.10.43, players without UDP (--net-no-udp: as a browser, their datagrams go over the room's WebSocket):
  ws_both   two of them                              ws_joiner a UDP host and one of them
  ws_hub    one of them hosts, a UDP player joins    ws_three  three players, one of them; the UDP pair still talks directly
  ws_drop   one is killed mid-match (as in drop)     ws_stall  its link hangs for 1 s: only the newest datagram waits
  ws_old    a relay from before 0.10.43 (--no-ws-datagrams): it is refused, hosting or joining, with the reason
  ws_queue  the relay alone: a player that stops reading gets the newest datagram, not a queue of old ones, and every room
            command; hundreds of datagrams a second do not count as messages
0.10.50, more than four (two in a browser's place, without UDP):
  ten, sixteen, and sixteen_drop (player 7 is killed; the others play on to the end)
  web, web_host  (--web; needs emcc and Playwright) the netarena web build in headless Chromium joins / hosts a desktop build
Checks: the same final state hash (and game dump) on every machine, no desync, no rollback deeper than the window,
the path each player used (direct / relay). Exit code 0 when everything passes."""
import argparse, json, os, re, shlex, shutil, socket, struct, subprocess, sys, tempfile, time, urllib.parse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
FAILS = []
SIM = ['--net-lag', '80', '--net-loss', '5', '--net-jitter', '20']

def check(cond, what):
    print(('ok    ' if cond else 'FAIL  ') + what, flush=True)
    if not cond: FAILS.append(what)

class Proc:
    def __init__(self, exe, name, cmd, cwd, extra=()):
        self.name, self.cwd = name, cwd
        self.log = open(os.path.join(cwd, name + '.log'), 'w')
        self.p = subprocess.Popen(shlex.split(exe) + ['--headless', '--net-name', name, '--cmd', cmd] + list(extra), cwd=cwd, stdout=self.log, stderr=subprocess.STDOUT)
    def wait(self, t=240):
        try: self.p.wait(timeout=t)
        except subprocess.TimeoutExpired: self.p.kill(); self.p.wait(); print(f'      ({self.name} timed out)')
        self.log.close(); return self.out()
    def kill(self): self.p.kill(); self.p.wait(); self.log.close()
    def out(self): return open(os.path.join(self.cwd, self.name + '.log'), errors='replace').read()

class Web(Proc):   # the web build of netarena in headless Chromium (its dump is printed)
    def __init__(self, name, cmd, cwd, port, extra=()):
        self.name, self.cwd = name, cwd
        self.log = open(os.path.join(cwd, name + '.log'), 'w')
        q = ' '.join(urllib.parse.quote(x, safe='') for x in ['--net-name', name, '--mute', '--cmd', cmd] + list(extra))
        env = dict(os.environ, NODE_PATH=subprocess.run(['npm', 'root', '-g'], capture_output=True, text=True).stdout.strip())
        self.p = subprocess.Popen(['node', os.path.join(ROOT, 'tests', 'web_run.js'), WEB, 'netarena.html', '--args', q, '--until', 'ARC exit', '--timeout', '300', '--port', str(port)],
                                  stdout=self.log, stderr=subprocess.STDOUT, env=env)

WEB = os.path.join(ROOT, 'build', 'webtest_rb')
NAMES = ['direct', 'relayed', 'three', 'drop', 'hubdrop', 'ws_both', 'ws_joiner', 'ws_hub', 'ws_three', 'ws_drop', 'ws_stall', 'ws_old', 'ws_queue', 'ten', 'sixteen', 'sixteen_drop', 'web', 'web_host']
# which players have no UDP (0 = the hub), and the path each machine reports to each peer it talks to
SIZE = {'three': 3, 'ws_three': 3, 'ten': 10, 'sixteen': 16, 'sixteen_drop': 16}
NO_UDP = {'ten': (3,), 'sixteen': (4, 11), 'sixteen_drop': (4,), 'ws_both': (0, 1), 'ws_joiner': (1,), 'ws_hub': (0,), 'ws_three': (2,), 'ws_drop': (1,), 'ws_stall': (1,), 'web': (1,), 'web_host': (0,)}
PATHS = {'direct': ['direct', 'direct'], 'relayed': ['relay', 'relay'], 'three': ['relay'] * 4,
         'ws_both': ['websocket', 'websocket'], 'ws_joiner': ['relay', 'websocket'], 'ws_hub': ['websocket', 'relay'], 'ws_three': ['direct', 'relay', 'direct', 'websocket'],
         'ws_stall': ['relay', 'websocket'], 'web': ['relay', 'websocket'], 'web_host': ['websocket', 'relay']}

def dump(cwd, f):
    try:
        if f.startswith('web:'): return json.loads(re.search(r'ARC dump (\{.*\})', open(os.path.join(cwd, f[4:] + '.log'), errors='replace').read()).group(1))
        return json.load(open(os.path.join(cwd, f)))
    except Exception: return None

def room_code(proc, t=20):
    end = time.time() + t
    while time.time() < end:
        m = re.search(r'room ([0-9A-Z]{4,6})', proc.out())
        if m: return m.group(1)
        time.sleep(0.1)
    return None

def scenario(name, a, base):
    cwd = os.path.join(base, name); os.makedirs(cwd, exist_ok=True)
    port = a.port + NAMES.index(name)
    relay = subprocess.Popen([a.relay, '--port', str(port), '--seed', '7'] + (['--no-ws-datagrams'] if name == 'ws_old' else []), cwd=cwd, stdout=open(os.path.join(cwd, 'relay.log'), 'w'), stderr=subprocess.STDOUT)
    time.sleep(0.4)
    url = f'ws://127.0.0.1:{port}'; T = a.ticks
    n = SIZE.get(name, 2)
    extra = ['--net-relay', url] + SIM + (['--net-relay-only'] if name in ('relayed', 'three') or n > 3 else []) + (['--set', 'netarena.players=16'] if n > 3 else [])
    if name == 'ws_queue': relay_queue(cwd, port); relay.terminate(); relay.wait(); return
    if name == 'ws_old': old_relay(a, cwd, extra); relay.terminate(); relay.wait(); return
    ws = NO_UDP.get(name, ())
    def ex(k): return extra + (['--net-no-udp'] if k in ws and not name.startswith('web') else []) + (['--net-sim', 'stall_at=900,stall_ms=1000'] if name == 'ws_stall' and k == 1 else [])
    t0 = time.time()
    play = f'net stop_at {T}; net wait confirmed {T} 180'
    if name in ('drop', 'ws_drop'): hub_cmd = 'net wait tick 900 60; net wait dropped 30; net wait tick 1500 60; dump h.json; quit'
    elif name == 'hubdrop': hub_cmd = 'net wait tick 900 60; net wait tick 999999 600'
    else:                   hub_cmd = f'{play}; dump{"" if name == "web_host" else " h.json"}; net wait alone 30; quit'
    hub_cmd = f'net host_online; net wait players {n} 60; net start; net wait started; bot 1; ' + hub_cmd
    hub = Web('hub', hub_cmd, cwd, port + 100, ex(0)) if name == 'web_host' else Proc(a.exe, 'hub', hub_cmd, cwd, ex(0))
    code = room_code(hub, 60 if name == 'web_host' else 20)
    check(code is not None, f'{name}: the hub made a room ({code})')
    joins = []
    for k in range(1, n):
        if name in ('drop', 'ws_drop'): jc = 'net wait tick 900 60; net wait tick 999999 600'
        elif name == 'hubdrop': jc = 'net wait tick 900 60; net wait alone 30; net wait tick 1300 60; dump j1.json; quit'
        else:                   jc = f'{play}; dump{"" if name == "web" else f" j{k}.json"}; net leave; quit'
        if name == 'sixteen_drop' and k == 7: jc = 'net wait tick 600 90; echo at600; net wait tick 999999 600'
        jc = f'net join_online {code}; net wait started 60; bot {k + 1}; ' + jc
        joins.append(Web(f'j{k}', jc, cwd, port + 100, ex(k)) if name == 'web' else Proc(a.client_exe, f'j{k}', jc, cwd, ex(k)))
    if name == 'sixteen_drop':     # one of sixteen is killed: the others play on to the end, and agree
        wait_line(cwd, 'j7', 'ARC echo at600'); joins[6].kill(); joins.pop(6)
        outs = [j.wait() for j in joins] + [hub.wait()]
    elif name in ('drop', 'ws_drop'):
        wait_line(cwd, 'j1', 'ARC ok net wait tick'); joins[0].kill()
        outs = [hub.wait()]
    elif name == 'hubdrop':
        wait_line(cwd, 'hub', 'ARC ok net wait tick'); hub.kill()
        outs = [joins[0].wait()]
    else:
        outs = [j.wait() for j in joins] + [hub.wait()]
    relay.terminate(); relay.wait()
    secs = time.time() - t0
    rl = open(os.path.join(cwd, 'relay.log')).read()
    if name not in ('drop', 'hubdrop', 'ws_drop'):
        ds = [dump(cwd, 'web:hub' if name == 'web_host' else 'h.json')] + [dump(cwd, 'web:j1' if name == 'web' else f'j{k}.json') for k in range(1, n) if not (name == 'sixteen_drop' and k == 7)]
        check(all(d for d in ds), f'{name}: every machine wrote its dump')
        if all(d for d in ds):
            rbs = [d['net']['rollback'] for d in ds]
            check(all(r['confirmed'] >= T for r in rbs), f'{name}: every machine confirmed {T} ticks ({[r["confirmed"] for r in rbs]})')
            check(len({r['last_hash'] for r in rbs}) == 1 and all(r['last_hash_tick'] == T for r in rbs), f'{name}: the same state hash at tick {T} on every machine ({rbs[0]["last_hash"]})')
            check(len({json.dumps(d.get('game'), sort_keys=True) for d in ds}) == 1, f'{name}: the same game dump on every machine')
            check(all(r['desync_tick'] < 0 for r in rbs), f'{name}: no desync (hashes compared every 10 ticks)')
            check(all(r['max_depth'] <= r['max_rollback'] for r in rbs), f'{name}: no rollback deeper than the window ({[r["max_depth"] for r in rbs]} <= {rbs[0]["max_rollback"]}; rollbacks {[r["rollbacks"] for r in rbs]})')
            paths = [p['path'] for r in rbs for p in r.get('online', {}).get('peers', [])]
            if n > 3:
                sec = T / 60
                check(all(r['players'] == n for r in rbs), f'{name}: a match of {n}')
                if name == 'sixteen_drop': check(all(r['dropped'] >= 1 for r in rbs), f'{name}: every machine saw the drop')
                print(f'      sent: the hub {rbs[0]["bytes_sent"] / sec / 1024:.0f} KB/s, the others {max(r["bytes_sent"] for r in rbs[1:]) / sec / 1024:.1f} KB/s at most in a second of play (60 ticks)')
            else: check(paths == PATHS[name], f'{name}: every player reached the others as expected ({", ".join(paths)})')
            if name == 'ws_stall':
                p = rbs[1]['online']['peers'][0]
                check('link stalled for 1000 ms' in outs[0], 'ws_stall: the link hung for 1 s')
                check(all(0 <= r['ping_ms'] < 450 for r in rbs), f'ws_stall: no delay left behind at the end (round trips {[r["ping_ms"] for r in rbs]} ms)')
                check(p['replaced'] >= 30, f'ws_stall: older datagrams were replaced, not queued ({p["replaced"]} replaced, {p["sent_websocket"]} sent)')
        udp = len(re.findall(r'UDP from', rl)); link = re.findall(r'player (\d+) \(.*?\) datagrams over WebSocket', rl); saw = re.search(r'(\d+) datagrams forwarded', rl)
        check(saw is not None and udp >= n - len(ws) and len({m for m in re.findall(r'player (\d+) \(.*?\) UDP from', rl)}) == n - len(ws), f'{name}: the relay saw UDP from {n - len(ws)} players')
        check(len(set(link)) >= len(ws) if n > 3 else set(link) >= {str(k) for k in ws}, f'{name}: the relay sent datagrams over WebSocket to players {sorted(ws)}') if ws else None
    elif name in ('drop', 'ws_drop'):
        out = outs[0]; d = dump(cwd, 'h.json')
        check(re.search(r'ARC net dropped 1 j1 at tick \d+', out) is not None, f'{name}: the hub reported the dropped player')
        check(d is not None and d['net']['rollback']['dropped'] == 1 and d['net']['rollback']['tick'] >= 1500, f'{name}: the hub played on alone to tick 1500 and quit cleanly')
        check('ARC exit' in out, f'{name}: the hub exited normally')
    else:
        out = outs[0]; d = dump(cwd, 'j1.json')
        check(re.search(r'ARC net dropped 0 hub at tick \d+ \((left the room|no packets)', out) is not None, 'hubdrop: the player was told the hub has gone')
        check(d is not None and d['net']['rollback']['tick'] >= 1300, 'hubdrop: it played on alone and quit cleanly')
    print(f'      ({secs:.1f} s)', flush=True)

M_HELLO, M_WELCOME, M_CMD, M_SEQ, M_PING, M_DGRAM = 1, 2, 4, 5, 9, 22
class Raw:   # a player on the relay's raw TCP protocol: length, type, fields (src/arc_net_core.h)
    def __init__(self, port, name, op, room, small=False):
        self.s = socket.socket(); self.b = b''; self.room = None
        if small: self.s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        self.s.connect(('127.0.0.1', port)); self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        st = lambda t: struct.pack('<H', len(t)) + t.encode()
        self.send(M_HELLO, struct.pack('<IH', 0x4E435241, 2) + st('0.10.43') + st('q') + st('1') + st(name) + struct.pack('<QQI', 1234 + op, 0, 0) + bytes([op]) + st(room) + bytes([2]) + st('room') + b'\0')
        for t, p in self.read(3, until=M_WELCOME):
            if t == M_WELCOME: k = 12 + struct.unpack_from('<H', p, 12)[0] + 2; n = struct.unpack_from('<H', p, k)[0]; self.room = p[k + 2:k + 2 + n].decode(); self.caps = p[k + 2 + n]
    def send(self, t, p): self.s.sendall(struct.pack('<IB', len(p) + 1, t) + p)
    def read(self, secs, until=None):
        out, end = [], time.time() + secs
        while time.time() < end:
            while len(self.b) >= 4 and len(self.b) >= 4 + struct.unpack_from('<I', self.b)[0]:
                n = struct.unpack_from('<I', self.b)[0]; out.append((self.b[4], self.b[5:4 + n])); self.b = self.b[4 + n:]
                if out[-1][0] == until: return out
            self.s.settimeout(max(0.01, end - time.time()))
            try: d = self.s.recv(65536)
            except socket.timeout: break
            except OSError: d = b''
            if not d: out.append(('closed', b'')); break
            self.b += d
        return out

def relay_queue(cwd, port):
    a = Raw(port, 'a', 1, ''); b = Raw(port, 'b', 2, a.room or '', small=True)
    check(bool(b.room) and b.caps & 4, f'ws_queue: two players in a room ({b.room}), and the relay says it carries datagrams')
    a.read(0.3); N = 2300                                       # more than the 2000 messages a link may burst, inside the datagram allowance
    for i in range(N):
        a.send(M_DGRAM, bytes([1]) + struct.pack('<I', i) + bytes(400))
        if i % 100 == 50: a.send(M_CMD, bytes([1, 0]) + struct.pack('<H', 8) + b'cmd %04d' % i)   # (flags FREE, a game command)
        time.sleep(0.0005)
    time.sleep(0.3)
    got = b.read(1.5); dg = [struct.unpack_from('<I', p, 1)[0] for t, p in got if t == M_DGRAM]
    back = a.read(0.5); mine = [p for t, p in back if t == M_SEQ and b'cmd ' in p]; theirs = [p for t, p in got if t == M_SEQ and b'cmd ' in p]
    check(not any(t == 'closed' for t, _ in got + back), f'ws_queue: {N} datagrams in about {N * 0.0007:.0f} s did not close the link')
    check(len(dg) < N // 2 and dg == sorted(dg) and dg[-1] == N - 1, f'ws_queue: a player that did not read got {len(dg)} of {N}, in order, ending with the newest')
    check(len(theirs) == N // 100 and mine == theirs, f'ws_queue: every room command still arrived, in order ({len(theirs)})')
    cut = False
    try:
        for i in range(12000): a.send(M_DGRAM, bytes([1]) + bytes(20))
    except OSError: cut = True
    check(cut or any(t == 'closed' for t, _ in a.read(3)), 'ws_queue: a flood far past the allowance is cut off')

def old_relay(a, cwd, extra):
    why = 'the relay is too old for real-time matches'
    h = Proc(a.exe, 'host_ws', 'net host_online; net wait time 2; dump hw.json; quit', cwd, extra + ['--net-no-udp']); out = h.wait(30); d = dump(cwd, 'hw.json')
    check(why in out and d is not None and d['net']['status'] == 'refused', f'ws_old: a host without UDP is refused with the reason ({d and d["net"]["status"]})')
    hub = Proc(a.exe, 'hub', 'net host_online; net wait players 2 5; net wait time 4; quit', cwd, extra); code = room_code(hub)
    j = Proc(a.client_exe, 'j_ws', f'net join_online {code}; net wait time 2; dump jw.json; quit', cwd, extra + ['--net-no-udp']); out = j.wait(30); d = dump(cwd, 'jw.json')
    check(why in out and d is not None and d['net']['status'] == 'refused' and 'rollback' not in d['net'], 'ws_old: a joiner without UDP is refused with the reason, and is in no match')
    hub.wait(30)

def wait_line(cwd, name, text, t=120):
    end = time.time() + t
    while time.time() < end:
        if text in open(os.path.join(cwd, name + '.log'), errors='replace').read(): return
        time.sleep(0.2)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--exe'); ap.add_argument('--client-exe'); ap.add_argument('--relay')
    ap.add_argument('--port', type=int, default=47970); ap.add_argument('--ticks', type=int, default=3000)
    ap.add_argument('--only', action='append'); ap.add_argument('--keep'); ap.add_argument('--web', action='store_true')
    a = ap.parse_args()
    if not a.exe:
        subprocess.run(['sh', 'build.sh', 'headless', 'samples/netarena/netarena.c'], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        a.exe = os.path.join(ROOT, 'build', 'netarena_headless')
    if not a.relay:
        subprocess.run(['sh', 'build.sh', 'relay'], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        a.relay = os.path.join(ROOT, 'build', 'arc_relay')
    a.client_exe = a.client_exe or a.exe
    if a.web:
        os.makedirs(WEB, exist_ok=True)
        subprocess.check_call(['bash', '-c', 'for d in /home/claude/emsdk /root/emsdk "$EMSDK"; do [ -f "$d/emsdk_env.sh" ] && . "$d/emsdk_env.sh" >/dev/null 2>&1 && break; done; '
                               'emcc -std=c11 -Iinclude -Wall -Wextra ' + os.environ.get('ARC_WEB_FLAGS', '-O2') + ' -ffp-contract=off samples/netarena/netarena.c src/arc.c -o build/webtest_rb/netarena.html --shell-file web/shell.html '
                               '-sUSE_WEBGL2=1 -sMIN_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456 '
                               '-sEXPORTED_FUNCTIONS=_main,_malloc,_free,_arc_web_audio_fill,_arc_web_command -sEXPORTED_RUNTIME_METHODS=lengthBytesUTF8,stringToUTF8,HEAPF32'], cwd=ROOT)
    base = a.keep or tempfile.mkdtemp(prefix='arc_rrt_')
    if a.keep: shutil.rmtree(base, ignore_errors=True); os.makedirs(base)
    for name in NAMES:
        if (a.only and name not in a.only) or (name.startswith('web') and not a.web): continue
        print(f'== {name}', flush=True)
        scenario(name, a, base)
    if not a.keep: shutil.rmtree(base, ignore_errors=True)
    print(f'ARC relay rollback test {"OK" if not FAILS else "FAILED"}: {len(FAILS)} failed')
    sys.exit(1 if FAILS else 0)

if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""ARC 0.10.87 live voice (arc_net_voice_*) through a local arc_relay: headless netarena players with a pretend microphone.

    python3 tests/voice_test.py [--exe build/netarena_headless] [--client-exe X] [--relay build/arc_relay] [--port 47700] [--only NAME] [--keep DIR] [--web] [--seed N]

  mask       A talks to B, then, in mid-sentence, to C: each hears A's tone while it is meant for them, and gets not one packet otherwise
  lobby      before a match starts (no UDP yet): on the room's link; and a player who leaves and comes back hears again
  no_udp     one player as a browser plays (--net-no-udp), talking and listening, with one that has UDP
  stall      a player without UDP whose link hangs for a second: what waited is dropped, nothing plays late
  sixteen    16 players, three talking at once, lag 60 jitter 20 loss 3%: the same state everywhere, and the match waits no more than without voice
  old        a relay from before 0.10.87 (--no-voice): unsupported, and the match plays
  silent     nobody opens a microphone: not one voice packet, no net.voice in the dump
  web        (--web; needs emcc and Playwright's full Chromium) the web build with the browser's fake microphone, allowed and refused
Exit code 0 when everything passes."""
import argparse, cmath, json, math, os, re, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import relay_rollback_test as R
import subprocess, shutil, tempfile
NAMES = ['mask', 'lobby', 'no_udp', 'stall', 'sixteen', 'old', 'silent', 'web']
check, FAILS = R.check, R.FAILS

def tone(path, a, b, hz):
    """how loud hz is between seconds a and b of a .wav (stereo, 44100), and how loud everything is"""
    with open(path, 'rb') as f: f.seek(44 + int(a * 44100) * 4); d = f.read(int((b - a) * 44100) * 4)
    x = [v / 32768 for v in struct.unpack('<%dh' % (len(d) // 2), d[:len(d) // 2 * 2])[::2]]
    if not x: return 0, 0
    w = cmath.exp(-2j * math.pi * hz / 44100); best = []                       # in pieces of 50 ms: lost packets shift the phase
    for i in range(0, len(x) - 2205, 2205):
        z, p = 0, 1
        for v in x[i:i + 2205]: z += v * p; p *= w
        best.append(2 * abs(z) / 2205)
    return sum(best) / max(1, len(best)), math.sqrt(sum(v * v for v in x) / len(x))

class Game:
    def __init__(self, a, name, relay_args=()):
        self.a, self.name, self.cwd = a, name, os.path.join(a.keep, name); os.makedirs(self.cwd, exist_ok=True); self.port = a.port + NAMES.index(name); self.t0 = time.time()
        self.relay = subprocess.Popen([a.relay, '--port', str(self.port), '--seed', '7', *relay_args], cwd=self.cwd, stdout=open(os.path.join(self.cwd, 'relay.log'), 'w'), stderr=subprocess.STDOUT); time.sleep(0.3)
    def player(self, name, cmd, *extra):
        return R.Proc(self.a.exe if name == 'a' else self.a.client_exe, name, cmd, self.cwd, ['--audio-sim', '--real-time', '--net-relay', f'ws://127.0.0.1:{self.port}', '--set', 'netarena.players=16', *extra])
    def seated(self, k):   # wait until player k is in (they join in any order otherwise)
        end = time.time() + 30
        while time.time() < end and f'player {k} joined' not in open(os.path.join(self.cwd, 'relay.log')).read(): time.sleep(0.1)
    def dump(self, f): return R.dump(self.cwd, f)
    def end(self): self.relay.terminate(); self.relay.wait(); self.log = open(os.path.join(self.cwd, 'relay.log')).read(); print(f'      ({time.time() - self.t0:.1f} s)', flush=True)

def voice(d, who=None):
    v = (d or {}).get('net', {}).get('voice') or {}
    return v if who is None else next((p for p in v.get('players', []) if p['player'] == who), {})
MIC = ['--voice-mic', 'tone:440']

def mask(a):
    g = Game(a, 'mask')
    h = g.player('a', 'net host_online; net wait players 3 20; net start; net wait started; bot 1; net voice open; net stop_at 99999; net wait tick 60 30; net voice 0b010; net wait tick 240 30; dump a1.json; net voice 0b100; net wait tick 420 30; dump a2.json; net voice 0; net wait tick 540 30; dump a3.json; net wait time 1; quit', *MIC, '--net-relay-only')
    code = R.room_code(h); ps = [h]
    for n in 'bc': ps.append(g.player(n, f'net join_online {code}; net wait started 20; bot 2; net wait tick 60 30; dump {n}0.json; net wait tick 235 30; dump {n}1.json; net wait tick 415 30; dump {n}2.json; net wait tick 540 30; dump {n}3.json; quit', '--audio-out', f'{n}.wav')); g.seated('bc'.index(n) + 1)
    [p.wait(60) for p in ps[1:]]; h.wait(60); g.end()
    A = [voice(g.dump(f'a{i}.json')) for i in (1, 2, 3)]; B = [voice(g.dump(f'b{i}.json'), 0) for i in (0, 1, 2, 3)]; C = [voice(g.dump(f'c{i}.json'), 0) for i in (0, 1, 2, 3)]
    check(A[0].get('state') == 'ready' and A[0]['sending'] and A[1]['sending'] and not A[2]['sending'], 'mask: A sends while it has a mask')
    check(B[1].get('packets', 0) >= 60 and B[1]['heard'] and B[1]['level'] > 0.6, f'mask: B hears A ({B[1]})')
    check(not C[1].get('packets') and not C[1].get('unread'), 'mask: C got nothing of it')
    check(C[2].get('packets', 0) >= 60 and C[2]['heard'], f'mask: then C hears A ({C[2]})'); check(B[2].get('packets', 0) - B[1].get('packets', 0) <= 4 and not B[2]['heard'], f'mask: and B no longer ({B[1].get("packets")} then {B[2].get("packets")} packets)')
    check(not B[3]['heard'] and not C[3]['heard'] and C[3]['packets'] - C[2]['packets'] <= 6, 'mask: the key up: silence')
    check(max(B[1]['delay_ms'], C[2]['delay_ms']) < 160, f'mask: played {B[1]["delay_ms"]} and {C[2]["delay_ms"]} ms after it arrived')
    def out(n, hears, at):   # the player's match tick 60 is 8 s before its recording ends (and the way out)
        f = os.path.join(g.cwd, n + '.wav'); t0 = os.path.getsize(f) / 4 / 44100 - 8.1; return tone(f, t0 + at, t0 + at + 1.4, 440)[0]
    lb, lc, lc2 = out('b', 0, 1), out('c', 0, 1), out('c', 0, 4)
    check(lb > 0.05 and lc < 0.01 and lc2 > 0.05, f'mask: what came out of the speakers is A\'s tone, at B {lb:.3f}, at C {lc:.3f}, later at C {lc2:.3f}')
    check(re.search(r'(\d+) voice packets', g.log) is not None and 'tone' not in g.log, 'mask: the relay says only how many packets')

def lobby(a):
    g = Game(a, 'lobby')
    h = g.player('a', 'net host_online; net voice open; net wait players 2 20; net wait time 0.7; net voice 0xFFFF; net wait time 9; dump a.json; quit', *MIC)
    code = R.room_code(h); b = g.player('b', f'net join_online {code}; net wait connected 10; net wait time 3; dump b1.json; net leave; net wait time 0.5; net join_online {code}; net wait connected 10; net wait time 2; dump b2.json; quit')
    b.wait(40); h.wait(40); g.end(); v1, v2 = voice(g.dump('b1.json'), 0), voice(g.dump('b2.json'), 0)
    check(v1.get('packets', 0) > 25 and v1['heard'], f'lobby: heard before any match ({v1})'); check(v2.get('packets', 0) > 15 and v2['heard'] and v2['key'], f'lobby: heard again after leaving and coming back ({v2})')

def pair(a, name, extra, cmd_b='', T=600):
    g = Game(a, name)
    h = g.player('a', f'net host_online; net wait players 2 20; net start; net wait started; bot 1; net voice open; net voice 2; net stop_at {T}; net wait tick {T - 200} 60; dump a1.json; net wait confirmed {T} 60; dump a.json; net wait alone 20; quit', *MIC)
    code = R.room_code(h); b = g.player('b', f'net join_online {code}; net wait started 20; bot 2; net voice open; net voice 1; net stop_at {T}; net wait tick {T - 200} 60; dump b1.json; net wait confirmed {T} 60; dump b.json; net leave; quit', '--voice-mic', 'tone:700', '--audio-out', 'b.wav', *extra)
    b.wait(90); h.wait(90); g.end(); return g, g.dump('a1.json'), g.dump('b1.json'), g.dump('a.json'), g.dump('b.json')
def same(name, *ds):
    ok = all(ds); check(ok and len({d['net']['rollback']['last_hash'] for d in ds}) == 1 and all(d['net']['rollback']['desync_tick'] < 0 for d in ds), f'{name}: the same state on every machine, no desync')
def no_udp(a):
    g, a1, b1, d, e = pair(a, 'no_udp', ['--net-no-udp']); same('no_udp', d, e)
    check(voice(a1, 1).get('heard') and voice(b1, 0).get('heard'), f'no_udp: each hears the other ({voice(a1, 1)}, {voice(b1, 0)})'); check(voice(a1, 1).get('lost', 99) < 15 and voice(b1, 0).get('lost', 99) < 15, 'no_udp: with hardly anything lost')
def stall(a):
    g, a1, b1, d, e = pair(a, 'stall', ['--net-no-udp', '--net-sim', 'stall_at=200,stall_ms=1000'], T=800); same('stall', d, e); v, w = voice(b1, 0), voice(a1, 1)
    check(v.get('heard') and w.get('heard'), 'stall: both are heard again after it'); check(v['delay_ms'] < 330 and w['delay_ms'] < 330, f'stall: and nothing plays late (buffered {v["delay_ms"]} and {w["delay_ms"]} ms)'); check(voice(b1)['dropped'] >= 3, f'stall: what the player said meanwhile was dropped ({voice(b1)["dropped"]} packets)')

def sixteen(a):
    res = []
    for talk in (0, 1):
        g = Game(a, 'sixteen'); T = 1200; sim = lambda k: ['--net-sim', f'lag=60,jitter=20,loss=0.03,seed={k + 1 + a.seed * 16}', '--net-relay-only']   # (one seed for all would lose the same packets everywhere at once)
        say = lambda k: 'net voice open; net voice 0xFFFF; ' if talk and k in (0, 5, 9) else ''
        h = g.player('a', f'net host_online; net wait players 16 60; net start; net wait started; bot 1; {say(0)}net stop_at {T}; net wait tick {T - 100} 120; dump v0.json; net wait confirmed {T} 120; dump p0.json; net wait alone 30; quit', *MIC, *sim(0))
        code = R.room_code(h); ps = [g.player(f'p{k}', f'net join_online {code}; net wait started 60; bot {k + 1}; {say(k)}net stop_at {T}; net wait tick {T - 100} 120; dump v{k}.json; net wait confirmed {T} 120; dump p{k}.json; net leave; quit', *MIC, *sim(k), *(['--net-no-udp'] if k in (5, 11) else [])) for k in range(1, 16)]
        [p.wait(200) for p in ps]; h.wait(60); g.end(); d = [g.dump(f'p{k}.json') for k in range(16)]; v = [g.dump(f'v{k}.json') for k in range(16)]; same(f'sixteen{" talking" if talk else ""}', *d)
        res.append(sum(x['net']['rollback']['stalled_ms'] for x in d if x))
        if talk:
            seat = [x['net']['local'] for x in v]; S = [seat[k] for k in (0, 5, 9)]   # (they join in any order)
            ears = [voice(v[k], s) for k in range(16) for s in S if s != seat[k]]; ok = sum(bool(e.get('heard')) for e in ears); lost = sum(e.get('lost', 0) for e in ears) / max(1, sum(e.get('packets', 0) * 2 for e in ears))
            check(ok >= len(ears) - 2, f'sixteen: {ok} of {len(ears)} pairs of ears hear at one moment; {lost * 100:.1f}% of frames filled in; buffers {min(e.get("delay_ms", 0) for e in ears)} to {max(e.get("delay_ms", 0) for e in ears)} ms')
            check(all(voice(v[k], s).get('packets', 0) == 0 for k in range(16) for s in range(16) if s not in S and s != seat[k]), 'sixteen: and nobody hears the silent ones')
    check(res[1] < res[0] * 1.35 + 1500, f'sixteen: all machines together waited {res[0]} ms without voice, {res[1]} ms with it')

def old(a):
    g = Game(a, 'old', ['--no-voice'])
    h = g.player('a', 'net host_online; net wait players 2 20; net start; net wait started; bot 1; net voice open; net voice 2; net stop_at 300; net wait confirmed 300 40; dump a.json; net wait alone 20; quit', *MIC); code = R.room_code(h)
    b = g.player('b', f'net join_online {code}; net wait started 20; bot 2; net stop_at 300; net wait confirmed 300 40; dump b.json; net leave; quit', *MIC); b.wait(60); h.wait(60); g.end()
    same('old', g.dump('a.json'), g.dump('b.json')); v = voice(g.dump('a.json')); check(v.get('state') == 'unsupported' and not v['sending'] and 'mic' not in g.dump('a.json'), 'old: voice is unsupported there, and the microphone stays off')
def silent(a):
    g = Game(a, 'silent')
    h = g.player('a', 'net host_online; net wait players 2 20; net start; net wait started; bot 1; net stop_at 300; net wait confirmed 300 40; dump a.json; net wait alone 20; quit', *MIC); code = R.room_code(h)
    b = g.player('b', f'net join_online {code}; net wait started 20; bot 2; net stop_at 300; net wait confirmed 300 40; dump b.json; net leave; quit', *MIC); b.wait(60); h.wait(60); g.end()
    same('silent', g.dump('a.json'), g.dump('b.json')); check(' 0 voice packets' in g.log and 'voice' not in g.dump('a.json')['net'] and 'voice' not in g.dump('b.json')['net'], 'silent: no voice packet, nothing in the dump')

def web(a):
    d = os.path.join(R.ROOT, 'build', 'webtest_voice'); os.makedirs(d, exist_ok=True); env = dict(os.environ, ARC_NO_LAUNCH='1')
    if subprocess.run(['sh', 'build.sh', 'web', 'samples/netarena/netarena.c', 'netarena'], cwd=R.ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode: check(False, 'web: build'); return
    for f in ('html', 'js', 'wasm'): shutil.copy(os.path.join(R.ROOT, 'build', 'web', 'netarena.' + f), d)
    g = Game(a, 'web'); env['NODE_PATH'] = subprocess.run(['npm', 'root', '-g'], capture_output=True, text=True).stdout.strip()
    h = g.player('a', 'net host_online; net wait players 2 60; net start; net wait started; bot 1; net voice open; net voice 2; net wait tick 540 90; dump a.json; net wait alone 60; quit', *MIC); code = R.room_code(h)
    r = subprocess.run(['node', os.path.join(R.ROOT, 'tests', 'web_voice.js'), d, f'ws://127.0.0.1:{g.port}', code or '-', str(g.port + 50)], env=env, capture_output=True, text=True, timeout=200); print('      ' + r.stdout.strip().replace('\n', '\n      ') + r.stderr[-600:])
    h.wait(60); g.end(); m = dict(re.findall(r'^(\w+) (.*)$', r.stdout, re.M)); v = json.loads(m.get('granted', '{}')); w = voice(g.dump('a.json'), 1)
    check(v.get('state') == 'ready' and any(p['heard'] for p in v.get('players', [])), 'web: the browser\'s player talks, and hears the desktop one'); check(w.get('packets', 0) > 50 and w['heard'], f'web: the desktop player hears the browser\'s ({w})')
    check(json.loads(m.get('refused', '{}')).get('state') == 'denied', 'web: permission refused is said')

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--exe'); p.add_argument('--client-exe'); p.add_argument('--relay'); p.add_argument('--port', type=int, default=47700); p.add_argument('--only', default=''); p.add_argument('--keep', default=''); p.add_argument('--web', action='store_true'); p.add_argument('--seed', type=int, default=0)
    a = p.parse_args(); os.chdir(R.ROOT)
    if not a.relay: subprocess.run(['sh', 'build.sh', 'relay'], check=True, stdout=subprocess.DEVNULL); a.relay = 'build/arc_relay'
    if not a.exe: subprocess.run(['sh', 'build.sh', 'headless', 'samples/netarena/netarena.c'], check=True, stdout=subprocess.DEVNULL); a.exe = 'build/netarena_headless'
    a.relay = os.path.abspath(a.relay); a.exe = os.path.abspath(a.exe); a.client_exe = a.client_exe or a.exe; tmp = None
    if not a.keep: tmp = a.keep = tempfile.mkdtemp()
    a.keep = os.path.abspath(a.keep)
    for n in NAMES:
        if a.only and n not in a.only.split(',') or n == 'web' and not (a.web or a.only): continue
        try: globals()[n](a)
        except Exception as e: check(False, f'{n}: {type(e).__name__}: {e}')
    if tmp: shutil.rmtree(tmp, ignore_errors=True)
    print('ALL PASSED' if not FAILS else f'{len(FAILS)} FAILED'); sys.exit(1 if FAILS else 0)
if __name__ == '__main__': main()

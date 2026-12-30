#!/usr/bin/env python3
"""Look for crashes: feed ARC's file readers, network messages and the relay with damaged input (0.10.99).

    ./build.sh fuzz [SECONDS]                      every target, SECONDS each (60)
    ./build.sh fuzz 600 --only client,relay        some of them, longer
    python3 tools/fuzz.py --run jpeg FILE          one saved input again
    python3 tools/fuzz.py --list

Linux with clang (its compiler-rt: libclang-rt-18-dev on Ubuntu): libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer. The programs are
tests/fuzz/fuzz.c (the engine, headless) and tests/fuzz/relayfuzz.c. It starts from ARC's own small files and a few messages written here, keeps what
it learns in build/fuzz/corpus, and leaves an input that fails in build/fuzz/found. Exit code 0: nothing found. Not part of `build test`: the inputs
that once failed are ordinary checks there (tests/test_v1097_damaged.c, tests/test_v1099_damaged.c)."""
import argparse, glob, os, re, shutil, struct, subprocess, sys, time
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = os.path.join(ROOT, 'build', 'fuzz')
FILES = {'image': ['png', 'qoi', 'jpg', 'hdr'], 'jpeg': ['jpg'], 'texture': ['arct'], 'mesh': ['arcm'], 'anim': ['arca'], 'font': ['arcf'], 'sound': ['mp3', 'opus', 'qoa', 'wav'], 'pack': ['arcpak'],
         'replay': ['rec'], 'shader': ['arcshader'], 'level': ['arclvl'], 'scene': ['arcscene']}
TARGETS = ['image', 'jpeg', 'texture', 'mesh', 'anim', 'font', 'sound', 'speech', 'pack', 'zlib', 'zstd', 'replay', 'shader', 'level', 'scene', 'client', 'host', 'rollback', 'voice', 'relay']
MAX = {'mesh': 16000, 'sound': 16000, 'image': 8192, 'jpeg': 8192, 'client': 4096, 'host': 4096, 'rollback': 4096, 'voice': 4096, 'relay': 4096, 'shader': 4096, 'level': 4096, 'scene': 4096, 'speech': 2048}

def st(t): t = t.encode(); return struct.pack('<H', len(t)) + t
def step(kind, body=b''): return struct.pack('<BH', kind, len(body)) + body
def rstep(what, who, body=b''): return struct.pack('<BBH', what, who, len(body)) + body
def net_seeds():
    """one of every message, by hand (src/arc_net_core.h has the list)"""
    seq = lambda n, frm, kind, text: struct.pack('<IbBB', n, frm, 0, kind) + st(text)
    c = [step(5, seq(n, 0, k, t)) for n, k, t in ((3, 0, 'go 1'), (4, 6, '42'), (5, 7, ''), (6, 5, 'Al'), (7, 4, '1'), (8, 8, ''))]
    many = [step(5, seq(n, 0, 1, f'p{n}')) for n in range(3, 20)]
    client = {'cmds': b''.join(c), 'joins': b''.join(many), 'desync': step(8, struct.pack('<IIB', 2, 2, 1) + bytes(9)), 'refused': step(6, st('why') + st('text')), 'pings': step(11, bytes([16]) + bytes(32)),
              'priv': step(19, struct.pack('<IBBI', 1, 0, 0, 1) + st('psst')) + step(19, struct.pack('<IBBI', 2, 1, 0, 1) + st('0123456789abcdef0123456789abcdef Fox')) + step(19, struct.pack('<IBBI', 3, 2, 0, 1) + st('Fox 1 2')),
              'ping': step(9, bytes(8)) + step(10, bytes(8)), 'restore': step(16, struct.pack('<I', 0)), 'synced': step(14, struct.pack('<II', 1, 2)), 'bye': step(12, st('gone') + b'\0'), 'refuse': step(3, b'\2' + st('no')),
              'welcome': step(2, struct.pack('<HBBQ', 2, 1, 4, 77) + st('host') + st('K7QF') + b'\xff'), 'ask': step(25, struct.pack('<IB', 9, 2) + st('Sam')) + step(27, st('Ann')), 'dgram': step(22, bytes([0]) + b'ARB\1' + bytes(40)),
              'key': step(24, bytes([0, 1, 1]) + bytes(range(32))) + step(23, bytes([0]) + bytes(60))}
    host = {'cmd': step(4, bytes([1, 0]) + st('hello')) + step(4, bytes([0, 7]) + st('')), 'names': step(4, bytes([1, 5]) + st('Zed')) + step(4, bytes([1, 4]) + st('1')), 'hash': step(7, struct.pack('<IQ', 2, 5)),
            'whisper': step(18, struct.pack('<HI', 3, 1) + st('psst')), 'deal': step(20, bytes([3]) + st('A') + st('B') + st('C') + bytes([1]) + st('A')), 'card': step(21, b'\0' + st('Fox') + st('kill 1')), 'sync': step(13, struct.pack('<I', 1)), 'bye': step(12, st('x'))}
    pre = {'client': [b'\0', b'\1', b'\3', b'\7'], 'host': [b'\0', b'\1']}
    s = {'client': {f'{k}{i}': p + v + step(210) for k, v in client.items() for i, p in enumerate(pre['client'])}, 'host': {f'{k}{i}': p + v + step(210) for k, v in host.items() for i, p in enumerate(pre['host'])}}
    s['rollback'] = {f'r{w}{t}': bytes([w]) + b''.join(step(0, bytes(9) + bytes([t]) + struct.pack('<IIIHhBIB', f, 5, 5, 0, 0, 0, 0, 2) + bytes(8) + bytes([1, 0, 1, 4]) + bytes(24)) for f in range(4)) + step(205) for w in (0, 1) for t in range(8)}
    s['voice'] = {'v': b''.join(step(0, struct.pack('<BBBI', 0, 1, 40, f) + bytes([f * 7 % 256]) * 40) for f in range(12)) + step(210), 'k': step(1, bytes([1, 1]) + bytes(range(32))) + step(1, bytes([2]) + bytes(56))}
    hello = lambda who, o: rstep(103, who, bytes([o]))
    room = hello(0, 1) + hello(1, 1) + hello(10, 1)
    cmd = lambda who, kind, text, fl=1: rstep(4, who, bytes([fl, kind]) + st(text))
    s['relay'] = {'play': room + cmd(0, 6, '42') + cmd(0, 0, 'go') + cmd(1, 7, '', 0) + rstep(200, 0), 'back': room + cmd(0, 6, '42') + rstep(102, 1) + rstep(104, 1, bytes([1])) + rstep(26, 0, struct.pack('<IB', 1, 1)),
                  'no': room + cmd(0, 6, '42') + rstep(102, 1) + rstep(104, 1, bytes([1])) + rstep(26, 0, struct.pack('<IB', 1, 0)), 'key': room + cmd(0, 6, '42') + rstep(102, 1) + rstep(104, 1, bytes([17])),
                  'restore': hello(2, 7) + rstep(210, 0) + rstep(5, 2, struct.pack('<IbBB', 1, 0, 0, 1) + st('Al')) + rstep(17, 2, struct.pack('<I', 1)), 'priv': room + cmd(0, 6, '1') + rstep(18, 1, struct.pack('<HI', 7, 1) + st('psst')) + rstep(20, 0, bytes([3]) + st('A') + st('B') + st('C')) + rstep(21, 1, b'\0' + st('A') + st('x')),
                  'voice': room + rstep(23, 0, struct.pack('<H', 6) + bytes(40)) + rstep(24, 0, struct.pack('<H', 6) + bytes(33)) + rstep(22, 0, bytes([1]) + bytes(30)), 'hash': room + cmd(0, 0, 'a') + rstep(7, 0, struct.pack('<IQ', 4, 1)) + rstep(7, 1, struct.pack('<IQ', 4, 2)),
                  'udp': room + rstep(101, 0, b'ARU\1\1' + bytes(20)), 'raw': rstep(102, 8) + rstep(100, 0, b'\x89\x80\0\0\0\0'), 'http': rstep(102, 0) + rstep(100, 0, b'GET / HTTP/1.1\r\n\r\n')}
    return s

def seeds(t, d):
    n = 0
    for ext in FILES.get(t, []):
        for base in ('samples', 'templates', 'tests'):
            for f in glob.glob(os.path.join(ROOT, base, '**', '*.' + ext), recursive=True):
                if os.sep + 'build' + os.sep in f or os.path.getsize(f) > (MAX.get(t, 65536) if t != "anim" else 65536) or n > 400: continue
                data = open(f, 'rb').read(); n += 1
                if t == 'jpeg': data = b'\x40' + data
                open(os.path.join(d, f'seed_{n}_{ext}'), 'wb').write(data)
    for k, v in net_seeds().get(t, {}).items(): open(os.path.join(d, 'seed_' + k), 'wb').write(v)
    small(t, d)

def small(t, d):
    """tiny files: the fuzzer gets through thousands of these while it looks at one real picture"""
    import zlib
    put = lambda name, b: open(os.path.join(d, 'seed_' + name), 'wb').write(b)
    chunk = lambda k, b: struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b))
    if t == 'image':
        for ct, ch in ((0, 1), (2, 3), (3, 1), (4, 2), (6, 4)):
            raw = b''.join(bytes([y % 5]) + bytes(range(4 * ch)) for y in range(5))
            put(f'png{ct}', b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 4, 5, 8, ct, 0, 0, 0)) + (chunk(b'PLTE', bytes(48)) + chunk(b'tRNS', bytes(9)) if ct == 3 else b'') + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
        put('qoi', b'qoif' + struct.pack('>IIBB', 4, 4, 4, 0) + bytes([0xFF, 1, 2, 3, 4, 0xFE, 5, 6, 7, 0x88, 0x55, 0x66, 3, 0xC8]) + bytes(8))
        put('hdr', b'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 8\n' + (bytes([2, 2, 0, 8]) + bytes([136, 9]) * 4) * 2)
    if t in ('image', 'jpeg'):
        q = b'\xff\xdb\0\x43\0' + b'\1' * 64; pre = b'\x40' if t == 'jpeg' else b''
        for n, comps in ((1, b'\1\x11\0'), (3, b'\1\x22\0\2\x11\0\3\x11\0')):
            dht = b''.join(b'\xff\xc4' + struct.pack('>H', 19 + 4) + bytes([tc]) + bytes([0, 0, 4]) + bytes(13) + v for tc, v in ((0, bytes([0, 3, 5, 1])), (0x10, bytes([0, 1, 0x12, 0xF0]))))
            sof = b'\xff\xc0' + struct.pack('>HBHHB', 8 + 3 * n, 8, 16, 16, n) + comps
            sos = b'\xff\xda' + struct.pack('>HB', 6 + 2 * n, n) + b''.join(bytes([i + 1, 0]) for i in range(n)) + b'\0\x3f\0'
            put(f'jpg{n}', pre + b'\xff\xd8' + q + dht + sof + sos + bytes(range(1, 120)) + b'\xff\xd9')
    if t == 'zlib':
        for i, b in enumerate((b'', b'hello hello hello', bytes(range(256)) * 4)):
            for lv in (0, 1, 9): put(f'z{i}{lv}', zlib.compress(b, lv))
    if t == 'zstd':
        for i, h in enumerate(('28b52ffd2005290000 68656c6c6f'.replace(' ', ''), '28b52ffd0458450000100000010001d8230801')): put(f'z{i}', bytes.fromhex(h))
        try:
            import zstandard
            for i, b in enumerate((b'hello hello hello', bytes(range(256)) * 4, b'the quick brown fox jumps over the lazy dog ' * 40, bytes(5000))): put(f's{i}', zstandard.ZstdCompressor(level=19).compress(b))
        except ImportError: pass
    if t == 'pack':
        files = [(b'a.txt', b'hello', 0), (b'b.txt', b'x' * 200, 1)]; dirb = b''; blob = b''; dl = sum(14 + len(n) for n, _, _ in files)
        for n, b, m in files:
            s = zlib.compress(b) if m else b; dirb += struct.pack('<IIIBB', 16 + dl + len(blob), len(s), len(b), m, len(n)) + n; blob += s
        put('pack', b'ARCP' + struct.pack('<III', 1, len(files), dl) + dirb + blob)
    if t == 'mesh':
        v = struct.pack('<8f', 0, 0, 0, 0, 1, 0, 0, 0) + b'\xff' * 4
        put('v2', b'ARCM' + struct.pack('<IIIIII', 2, 3, 3, 0, 0, 0) + bytes(4) + v * 3 + struct.pack('<III', 0, 1, 2) + b'PART' + struct.pack('<If', 36, 0.5) + bytes(32))
        put('mrph', b'ARCM' + struct.pack('<IIIIII', 2, 3, 0, 0, 0, 0) + bytes(4) + v * 3 + b'MRPH' + struct.pack('<II', 60, 1) + b'smile' + bytes(27) + struct.pack('<fI', 1, 1) + bytes(16))
        put('matl', b'ARCM' + struct.pack('<IIIIII', 2, 3, 0, 0, 0, 56) + bytes(4) + v * 3 + b'MATL' + struct.pack('<II', 1, 1) + bytes(28) + struct.pack('<III', 4, 0, 0) + b'qoif')
    if t == 'anim': put('a', b'ARCA' + struct.pack('<III', 1, 1, 1) + bytes(64) + b'root' + bytes(28) + struct.pack('<i', -1) + bytes(104) + b'walk' + bytes(28) + struct.pack('<fIIf', 30, 2, 1, 0)[:12] + bytes(80))
    if t == 'font': put('f', b'ARCF\1\0\0\0' + struct.pack('<8H', 8, 10, 8, 2, 1, 4, 4, 1) + struct.pack('<I7H', 65, 0, 0, 4, 4, 0, 0, 5) + bytes(16))
    if t == 'sound':
        put('wav', b'RIFF' + struct.pack('<I', 44) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 8000, 16000, 2, 16) + b'data' + struct.pack('<I', 8) + bytes(8))
        put('qoa', b'qoaf' + struct.pack('>I', 40) + bytes([1, 0, 0xBB, 0x80, 0, 40, 0, 40]) + bytes(16) + bytes(range(16)))
    if t == 'speech':
        for k in (20, 60, 160): put(f's{k}', b''.join(bytes([k]) + bytes((i * j + 7) % 256 for j in range(k)) for i in range(1, 5)))
    if t == 'texture':
        for fmt, bb in ((1, 8), (3, 16), (4, 8), (5, 16), (7, 16), (8, 16)): put(f't{fmt}', b'ARCT' + struct.pack('<7I', 3 if fmt == 8 else 1, fmt, 8, 4, 1, 0, bb * 2) + bytes(range(bb * 2)))
    if t == 'level': put('bad', b'arclvl 1\nlevel a\n')

def build():
    if sys.platform != 'linux': sys.exit('ARC error fuzz: Linux only (clang, libFuzzer)')
    cc = next((c for c in ('clang', 'clang-20', 'clang-19', 'clang-18', 'clang-17', 'clang-16', 'clang-15', 'clang-14') if shutil.which(c)), None)
    if not cc: sys.exit('ARC error fuzz: needs clang (Ubuntu: apt install clang libclang-rt-18-dev)')
    lib = subprocess.run([cc, '-print-file-name=libclang_rt.fuzzer_no_main-x86_64.a'], capture_output=True, text=True).stdout.strip()
    if not os.path.isfile(lib):
        rt = subprocess.run([cc, '-print-runtime-dir'], capture_output=True, text=True).stdout.strip(); res = subprocess.run([cc, '-print-resource-dir'], capture_output=True, text=True).stdout.strip()
        lib = next((f for d in (rt, os.path.join(res, 'lib', 'linux')) for f in glob.glob(os.path.join(d, 'libclang_rt.fuzzer_no_main*')) if 'x86_64' in f or d == rt), None)
        if not lib: sys.exit(f'ARC error fuzz: {cc} has no libFuzzer (Ubuntu: apt install libclang-rt-18-dev, with your clang\'s number)')
    os.makedirs(OUT, exist_ok=True)
    newest = max(os.path.getmtime(f) for p in ('src/*.[ch]', 'include/arc.h', 'tests/fuzz/*.c', 'tools/arc_relay/arc_relay.c') for f in glob.glob(os.path.join(ROOT, p)))
    base = [cc, '-g', '-O1', '-fsanitize=fuzzer-no-link,address,undefined', '-std=gnu11', '-D_GNU_SOURCE', '-w', '-Iinclude']
    todo = [(os.path.join(OUT, 'fuzz'), base + ['-DARC_HEADLESS_ONLY', 'tests/fuzz/fuzz.c', lib, '-lstdc++', '-lm']), (os.path.join(OUT, 'relayfuzz'), [a.replace('-no-link', '') for a in base] + ['tests/fuzz/relayfuzz.c'])]
    for exe, cmd in todo:
        if os.path.exists(exe) and os.path.getmtime(exe) > newest: continue
        print(f'building {os.path.basename(exe)} ...', flush=True); subprocess.check_call(cmd + ['-o', exe], cwd=ROOT)

def command(t): return [os.path.join(OUT, 'relayfuzz' if t == 'relay' else 'fuzz')]
def env(t):
    return dict(os.environ, FUZZ_TARGET=t, ASAN_OPTIONS='allocator_may_return_null=1:detect_leaks=0:handle_abort=1:symbolize=1:detect_stack_use_after_return=0', UBSAN_OPTIONS='print_stacktrace=1:halt_on_error=1:abort_on_error=0')

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('seconds', nargs='?', type=int, default=60); ap.add_argument('--only'); ap.add_argument('--run', nargs=2, metavar=('TARGET', 'FILE')); ap.add_argument('--list', action='store_true'); ap.add_argument('-j', type=int, default=os.cpu_count() or 1)
    a = ap.parse_args()
    if a.list: print(' '.join(TARGETS)); return 0
    build()
    work = os.path.join(OUT, 'work'); os.makedirs(work, exist_ok=True)
    if a.run: return subprocess.run(command(a.run[0]) + [os.path.abspath(a.run[1])], cwd=work, env=env(a.run[0])).returncode
    names = a.only.replace(' ', ',').split(',') if a.only else TARGETS
    if set(names) - set(TARGETS): sys.exit(f'ARC error fuzz: no target {", ".join(set(names) - set(TARGETS))} (--list)')
    found = os.path.join(OUT, 'found'); os.makedirs(found, exist_ok=True); queue = list(names); running = []; bad = 0
    print(f'{len(names)} targets, {a.seconds} s each, {a.j} at once', flush=True)
    while queue or running:
        while queue and len(running) < a.j:
            t = queue.pop(0); d = os.path.join(OUT, 'corpus', t); os.makedirs(d, exist_ok=True); seeds(t, d); log = os.path.join(OUT, t + '.log'); before = set(os.listdir(found))
            p = subprocess.Popen(command(t) + [d, f'-max_total_time={a.seconds}', f'-max_len={MAX.get(t, 65536)}', '-timeout=20', '-rss_limit_mb=3000', '-malloc_limit_mb=2600', '-close_fd_mask=1', '-print_final_stats=1', f'-artifact_prefix={found}/{t}-'],
                                 cwd=work, env=env(t), stdout=subprocess.DEVNULL, stderr=open(log, 'w')); running.append((t, p, log, before))
        for r in list(running):
            t, p, log, before = r
            if p.poll() is None: continue
            running.remove(r); s = open(log, errors='replace').read(); n = re.search(r'number_of_executed_units:\s*(\d+)', s); cov = re.findall(r'cov: (\d+)', s)
            new = sorted(f for f in set(os.listdir(found)) - before if f.startswith(t + '-'))
            ok = p.returncode == 0 and not new; bad += not ok
            print(f'{"ok   " if ok else "FOUND"} {t:9} {int(n.group(1)) if n else 0:>9} runs  {cov[-1] if cov else "?":>6} places reached' + ('' if ok else f'   {" ".join(new) or "exit " + str(p.returncode)}'), flush=True)
            if not ok:
                why = re.search(r'(SUMMARY: .*|ERROR: libFuzzer: .*|.*runtime error: .*)', s); print('      ' + (why.group(1) if why else s[-300:]))
                for f in re.findall(r'#\d+ 0x\w+ in (\w+) (?:\S*/)?((?:src|tools)/\S+)', s)[:5]: print(f'        {f[0]}  {f[1]}')
        time.sleep(0.2)
    print('==== NOTHING FOUND ====' if not bad else f'==== {bad} TARGETS FAILED ==== the inputs are in build/fuzz/found; again: python3 tools/fuzz.py --run TARGET FILE')
    return 1 if bad else 0

if __name__ == '__main__': sys.exit(main())

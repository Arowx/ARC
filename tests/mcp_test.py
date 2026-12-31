#!/usr/bin/env python3
"""ARC 0.10.10: talk to tools/arc_mcp.py as an MCP client would (JSON-RPC lines on stdin/stdout) and drive a game.

    python3 tests/mcp_test.py EXE [--window]

EXE is a build of tests/target_game.c. --window starts it with its window (needs a display) instead of headless.
Prints `ARC ok mcp protocol` or `ARC error mcp protocol ...` and exits 0 / 1.
"""
import json, os, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def scripts(call, exe, bad):   # 0.11.2: arc_script and arc_search
    call('arc_run', exe=exe, script='step 60', restart=True)       # a live game at a known tick
    def script(code, **a):
        r = call('arc_script', exe=exe, code=code, **a)
        return r['isError'], r['content'][0]['text']
    e, t = script('arc.cmd("step 5")\narc.expect("tick == 5")\nprint("tick", arc.dump("tick"))')
    if e or not t.startswith('tick 5\n') or not t.splitlines()[-1].startswith('(3 game calls, '): bad.append('arc_script')
    e, t = script('print("before")\narc.expect("tick == 99")')
    if not e or 'before' not in t or 'tick == 99' not in t or 'line 2' not in t: bad.append('arc_script fail')
    e, t = script('arc.cmd("nonsense 3")')
    if not e or 'ARC error' not in t: bad.append('arc_script bad command')
    e, t = script('def f():\n    return 1 / 0\nf()')
    if not e or 'line 2 in f() (called from line 3): ZeroDivisionError' not in t: bad.append('arc_script exception')
    e, t = script('print("a"\nx = 1')
    if not e or 'line 1' not in t or 'SyntaxError' not in t: bad.append('arc_script syntax')
    e, t = script('arc.dump("no_such")')
    if not e or 'no "no_such" in the dump' not in t: bad.append('arc_script path')
    e, t = script('a = arc.cmd("press D\\nstep 2\\n")\nm = arc.frame("meshes[*]")\nprint(type(m).__name__, arc.frame("meshes[name=none]"), arc.test("tick == 2"), arc.test("tick == 2", "tick == 3"))')
    if e or not t.startswith('list [] True False\n'): bad.append('arc_script look')
    t0 = time.time()
    e, t = script('print("before", flush=True)\nwhile True: arc.cmd("step 1")', timeout=2)
    if not e or 'before' not in t or 'timeout' not in t or t.splitlines()[-1].startswith('(0 game'): bad.append('arc_script timeout')
    e, t = script('print("before")\narc.cmd("step 2000000000")', timeout=2)      # the game itself is busy
    if not e or 'before' not in t or time.time() - t0 > 15: bad.append('arc_script busy game')
    e, t = script('print("x" * 100000)', max_chars=500)
    if e or len(t) > 700 or '99501 more characters' not in t: bad.append('arc_script long output')
    e, t = script('print("caf\u00e9")\narc.cmd("quit")\narc.cmd("step 1")')
    if not e or 'caf\u00e9' not in t or 'line 3' not in t: bad.append('arc_script quit')
    if call('arc_expect', expect='tick == 60')['isError']: bad.append('arc_script touched the live game')
    call('arc_save_check', path=os.path.join(ROOT, 'build', 'mcp_test_check2.md'))
    t = call('arc_search', query='decal add')['content'][0]['text']
    if 'arc_decal_add(' not in t or 'arc_decal_add_ex(' not in t or 'docs/api/' not in t: bad.append('arc_search api')
    if not call('arc_search', query='STATE_SAVE')['content'][0]['text'].startswith('state_save'): bad.append('arc_search command')
    if not call('arc_search', query='arc_set_shadows')['content'][0]['text'].startswith('void arc_set_shadows('): bad.append('arc_search exact')
    if 'float caustic_blur' not in call('arc_search', query='caustic_blur', limit=1)['content'][0]['text']: bad.append('arc_search field')
    t = call('arc_search', query='arc', limit=3)['content'][0]['text']
    if len(t.splitlines()) != 4 or '(3 of ' not in t: bad.append('arc_search limit')
    r = call('arc_search', query='zzzznothing')
    if r['isError'] or 'nothing' not in r['content'][0]['text']: bad.append('arc_search none')


def off(bad, exe):   # without --scripts there is no arc_script
    msgs = [{'jsonrpc': '2.0', 'id': 1, 'method': 'tools/list'}, {'jsonrpc': '2.0', 'id': 2, 'method': 'tools/call', 'params': {'name': 'arc_script', 'arguments': {'exe': exe, 'code': 'print(1)'}}}]
    r = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'arc_mcp.py'), '--game', ROOT], input='\n'.join(map(json.dumps, msgs)) + '\n', capture_output=True, text=True, encoding='utf-8')
    a, b = [json.loads(l) for l in r.stdout.splitlines()]
    names = [t['name'] for t in a['result']['tools']]
    if 'arc_script' in names or 'arc_search' not in names or len(names) != 19: bad.append('tools without --scripts')
    if '--scripts' not in b.get('error', {}).get('message', ''): bad.append('arc_script without --scripts')


def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    exe, window = os.path.abspath(sys.argv[1]), '--window' in sys.argv
    srv = subprocess.Popen([sys.executable, os.path.join(ROOT, 'tools', 'arc_mcp.py'), '--game', ROOT, '--scripts'],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding='utf-8', bufsize=1)
    n = [0]
    def rpc(method, params=None, notify=False):
        msg = {'jsonrpc': '2.0', 'method': method}
        if params is not None: msg['params'] = params
        if not notify: n[0] += 1; msg['id'] = n[0]
        srv.stdin.write(json.dumps(msg) + '\n'); srv.stdin.flush()
        if notify: return None
        r = json.loads(srv.stdout.readline())
        assert r.get('id') == n[0], r
        return r
    def call(name, **args):
        r = rpc('tools/call', {'name': name, 'arguments': args})['result']
        t = ' / '.join(c['text'][:120].replace('\n', ' | ') if c['type'] == 'text' else '<%s %d bytes>' % (c['mimeType'], len(c['data'])) for c in r['content'])
        print('  %-12s %s %s' % (name, 'ERROR' if r['isError'] else 'ok', t))
        return r
    bad = []
    t0 = time.time()
    init = rpc('initialize', {'protocolVersion': '2025-06-18', 'capabilities': {}, 'clientInfo': {'name': 'mcp_test', 'version': '1'}})
    rpc('notifications/initialized', notify=True)
    if init['result']['serverInfo']['name'] != 'arc': bad.append('initialize')
    tools = [t['name'] for t in rpc('tools/list')['result']['tools']]
    for want in ('arc_start', 'arc_step', 'arc_frame', 'arc_shot', 'arc_expect', 'arc_save_check', 'arc_run', 'arc_brief', 'arc_report'):
        if want not in tools: bad.append('no ' + want)
    if call('arc_start', exe=exe, window=window, args='--size 640x360')['isError']: bad.append('start')
    if call('arc_step', ticks=4)['isError']: bad.append('step')
    r = call('arc_expect', expect='tick == 4\nframe.markers[shape=ring].label == "!"\nframe.meshes[name=sentry].on_screen == 1')
    if r['isError']: bad.append('expect')
    r = call('arc_shot', max_width=320)
    if r['isError'] or r['content'][0]['type'] != 'image': bad.append('shot')
    if window:
        if 'run=1' not in call('arc_live', run=True)['content'][0]['text']: bad.append('live run')
        time.sleep(0.5)
        if 'run=0' not in call('arc_live', run=False)['content'][0]['text']: bad.append('live hold')
    r = call('arc_save_check', path=os.path.join(ROOT, 'build', 'mcp_test_check.md'))
    if r['isError']: bad.append('save_check')
    if not window:   # 0.10.16 (request #12): the build -> script -> check loop in one call
        r = call('arc_run', exe=exe, script='step 60; dump', expect=['tick >= 60'], restart=True)
        t = r['content'][0]['text']
        if r['isError'] or t.count('PASS') != 1 or 'FAIL' in t: bad.append('arc_run')
        r = call('arc_run', expect=['tick == 99999'])   # a failing line: isError, and the value it found
        if not r['isError'] or 'FAIL tick == 99999   (tick = 60)' not in r['content'][0]['text']: bad.append('arc_run fail')
        scripts(call, exe, bad)
    call('arc_stop')
    if not window:   # what arc_save_check wrote after the scripts has none of their commands
        r = open(os.path.join(ROOT, 'build', 'mcp_test_check2.md'), encoding='utf-8').read()
        if [l for l in r.splitlines() if l.startswith('do ')] != ['do step 60']: bad.append('a script was recorded')
        off(bad, exe)
    if rpc('ping')['result'] != {}: bad.append('ping')
    srv.stdin.close(); srv.wait(10)
    if not window:   # the saved session replays as a headless acceptance check
        rc = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'arc_check.py'), os.path.join(ROOT, 'build', 'mcp_test_check.md')], capture_output=True, text=True)
        print('  ' + (rc.stdout.strip().splitlines() or ['?'])[-1])
        if rc.returncode: bad.append('saved check')
    print(('ARC ok mcp protocol (%.1f s)' % (time.time() - t0)) if not bad else 'ARC error mcp protocol: ' + ', '.join(bad))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()

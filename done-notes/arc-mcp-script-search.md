# Request from ARC tooling: `arc_script` and `arc_search` MCP tools (code mode)

**Why.** `arc_run` does build, script and checks in one call, but its script is a flat list of commands. It can't loop,
branch or use a result, so tuning, bug hunts and balance work need one model turn per guess. The server isn't the slow
part: on ARC 0.11.0 (headless, Linux) an `arc_step` or `arc_dump` call takes about 0.1 ms. The wait for the model is.

Measured on the platformer template, finding the `jump_speed` that gives a 2-tile jump at five gravities (45 trial jumps):

| | Model round trips | Time in the game |
|---|---|---|
| Today's tools | 9 at best, about 45 testing one jump at a time | |
| Prototype `arc_script` | 1 | 0.3 s for 2,076 game calls |

Finding an API name has a similar cost: `docs/QUICK.md` is 84 KB, `AGENTS.md` 105 KB and `include/arc.h` 425 KB.

**Ask.** Two new tools in `tools/arc_mcp.py`. No engine change.

### 1. `arc_script(code, args, exe, source, timeout, max_chars)`

Runs a Python script against the game and returns only what it prints.

| Argument | Default | Meaning |
|---|---|---|
| `code` | required | the Python script; `arc` is already there |
| `args` | none | command-line flags for the game, e.g. `"--seed 7"` |
| `exe`, `source` | as `arc_run` | which game; built first if its sources changed, as `arc_run` does |
| `timeout` | 60 | seconds, then the script and its game are stopped |
| `max_chars` | 4000 | longest output returned; the rest is cut, with a note saying how much |

| In the script | Does |
|---|---|
| `arc.cmd("step 30; press D")` | runs agent commands and returns their output lines; raises on an `ARC error` line |
| `arc.dump("game.y")`, `arc.frame("meshes[name=coin]")` | the JSON, or the part a `select` path names; the whole of it with no path |
| `arc.expect("game.score == 10", ...)` | acceptance-check lines; raises on the first that fails, with the value found |
| `arc.test("game.score == 10")` | the same check, returned as `True` / `False` |

Saving and loading state needs nothing new: `arc.cmd("state_save a")` and `arc.cmd("state_load a")`.

Behaviour:
- **Its own game.** The script gets a fresh headless process, stopped at the end. A game already open through
  `arc_start` or `arc_run`, window included, is not touched, and nothing is added to what `arc_save_check` writes.
  The agent applies the answer afterwards with `arc_set` or `arc_run`, and that is what gets recorded.
- **Building** must not stop the open game without saying so. On Windows a running exe can't be replaced: if the open
  game is the exe to rebuild, return an error asking for `arc_stop` first.
- **Its own Python process**, so an endless loop can be killed and a `print` can't corrupt the MCP messages on stdout.
- **Errors** set `isError` and give the message and the script's line number, after anything printed so far. On a
  timeout too, keep what was printed.
- **The last line** of the result says how many game calls ran and how long they took.

**Opt-in.** The script is ordinary Python with the user's own rights, not a sandbox. List the tool only when the server
is started with `--scripts`. `new_game.py` and `--add-mcp` leave the flag out; `docs/MCP.md` says how to add it and what
it allows.

### 2. `arc_search(query, limit)`

Finds names by word (any case, all words must match) and returns up to `limit` lines (default 20), best match first:
- API names from `include/arc.h`: the full signature, its comment and its `docs/api/` page;
- agent commands from the tables in `AGENTS.md`;
- the running game's tunables, when a game is running.

Exact names come first, then names that contain the words, then comments that do. When more matched, say how many. When
none did, say so (not an error). It only reads, so it needs no flag.

**Must not change.** The 18 existing tools, their arguments and results; what `arc_save_check` writes; standard library
only; Windows, Linux and macOS.

**Game side (ready / to do).** Nothing to do in any game: every game using shared ARC gets the tools with the next pull.

## Acceptance

An arc-check block can't call MCP tools, so the main test belongs in `tests/mcp_test.py` (headless part). Start its
server with `--scripts` added, then:

```python
# before any arc_script call: a live game at a known tick
call('arc_run', exe=exe, script='step 60', restart=True)

r = call('arc_script', exe=exe, code='arc.cmd("step 5")\narc.expect("tick == 5")\nprint("tick", arc.dump("tick"))')
t = r['content'][0]['text']
if r['isError'] or not t.startswith('tick 5\n'): bad.append('arc_script')

r = call('arc_script', exe=exe, code='print("before")\narc.expect("tick == 99")')
t = r['content'][0]['text']
if not r['isError'] or 'before' not in t or 'tick == 99' not in t or 'line 2' not in t: bad.append('arc_script fail')

r = call('arc_script', exe=exe, code='arc.cmd("nonsense 3")')
if not r['isError'] or 'ARC error' not in r['content'][0]['text']: bad.append('arc_script bad command')

r = call('arc_script', exe=exe, timeout=2, code='print("before", flush=True)\nwhile True: arc.cmd("step 1")')
if not r['isError'] or 'before' not in r['content'][0]['text']: bad.append('arc_script timeout')

r = call('arc_script', exe=exe, max_chars=500, code='print("x" * 100000)')
if r['isError'] or len(r['content'][0]['text']) > 700: bad.append('arc_script long output')

# the live game never moved
if call('arc_expect', expect='tick == 60')['isError']: bad.append('arc_script touched the live game')

t = call('arc_search', query='decal add')['content'][0]['text']
if 'arc_decal_add(' not in t or 'arc_decal_add_ex(' not in t: bad.append('arc_search api')
if 'state_save' not in call('arc_search', query='state_save')['content'][0]['text']: bad.append('arc_search command')
if call('arc_search', query='zzzznothing')['isError']: bad.append('arc_search none')
```

Also check that:
- without `--scripts`, `tools/list` has `arc_search` but not `arc_script`, and calling `arc_script` is refused;
- the file `arc_save_check` writes after these calls has none of the scripts' commands;
- the sweep below, run through `arc_script` on a game made with `new_game.py --template platformer`, prints
  `24 10.0`, `29 11.02`, `34 11.95`, `39 12.89`, `44 13.67`.

```python
def height(gravity, jump):
    arc.cmd(f"arc_reset; set gravity {gravity}; set jump_speed {jump}; tp 3 2; step 5; press SPACE")
    start = top = arc.dump("game.y")
    for _ in range(300):
        arc.cmd("step 1")
        y = arc.dump("game.y")
        if y < top: break
        top = y
    return top - start

for gravity in (24, 29, 34, 39, 44):
    lo, hi = 5, 25
    for _ in range(8):
        mid = (lo + hi) / 2
        if height(gravity, mid) < 2: lo = mid
        else: hi = mid
    print(gravity, round(hi, 2), round(height(gravity, hi), 3))
```

This block replays one of the sweep's answers. It passes on 0.11.0 already, and shows that a script's result holds up as
an ordinary check. Run it from a game made with the platformer template:

```arc-check
game .
do set gravity 24; set jump_speed 10; tp 3 2; step 5; press SPACE; step 24
expect game.y >= 3.99
expect game.y <= 4.01
```

## Done in ARC 0.11.2

`tools/arc_script.py`, `tools/arc_search.py`, wired into `tools/arc_mcp.py`; docs/MCP.md. All of the acceptance is in `tests/mcp_test.py` but the sweep, which printed the five lines
asked for on a platformer (once for each run, 0.4 s). Choices of our own:
- a script's game has a save folder of its own, as acceptance checks do;
- if the open game is the program to build again, `arc_script` asks for `arc_stop` on every system, not only Windows;
- a plain path that is not in the dump raises (a typo would otherwise be an empty list); a path with `[*]` is always a list;
- `arc_search` also finds flags and the fields and constants inside types.

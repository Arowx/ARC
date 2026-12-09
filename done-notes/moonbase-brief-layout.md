# Request: let arc_brief / arc_report / arc_run find a CMake game's parts (a layout file)

From: Moonbase Raid, 25 Nov 2026, ARC 0.10.18

## Problem
The new agent tools (0.10.16) assume the template layout: `arc.txt`, `src/`, `tests/*.md` and `build/<name>` side by
side. Moonbase Raid (and Operation Nimrod / Chariot, which share its engine) is a CMake project in C++:

- `arc.txt` at the repo root (`../../ARC`)
- sources in `game/src/*.cpp` (plus `core/` for the rules, `platform/`)
- acceptance checks in `tests/acceptance/*.md` (run by `tests/acceptance/run_all.py`)
- the headless exe at `build/moonbase_raid_headless` (from `build.sh headless`, as arc_mcp expects), and more builds
  in `build/2d/`, `build/3d/`

`arc_brief.py .` finds no sources; `arc_brief.py game` finds the sources and callbacks but reports "ARC: not found",
no headless dump (it can't find the exe), and "no check files in tests/". `arc_report` would hit the same.

## Ask
An optional `arc_game.json` (or a `[layout]` section somewhere you prefer) in the game's root, read by arc_brief,
arc_report and arc_mcp's `arc_run`, for example:

```json
{
  "name": "moonbase_raid",
  "sources": ["game/src", "core/src", "core/include"],
  "tests": ["tests/acceptance"],
  "exe_headless": "build/moonbase_raid_headless",
  "extra_exes": {"2d": "build/2d/moonbase_raid_2d_headless", "3d": "build/3d/moonbase_raid_3d_headless"}
}
```

Absent, everything works as now. With it:
- `arc_brief .` lists those sources, reads `arc.txt` from the root, runs the headless exe for the dump, and lists
  (with `--check`, runs) the check files from `tests`.
- `arc_report .` runs the same checks; its warning check could skip C++ as it does now.
- `arc_run` could take `exe: "3d"` to run a script against one of the extra builds (the 3D-only version has its
  own checks to come).

## Check
In the Moonbase Raid repo, after adding the file: `python3 <ARC>/tools/arc_brief.py . --check` shows
"ARC: arc.txt -> ../../ARC, version 0.10.18", a dump from a headless run, and 8 check files, all passing.


## Done in ARC 0.10.27

- `arc_game.json` in the game root: `name`, `sources` (folders or files), `tests` (folders or files), `exe_headless`, `extra_exes`; paths from the root, Windows adds .exe.
- `arc_brief` lists those sources, runs `exe_headless` for the dump, lists (`--check`: runs) the check files (.md with arc-check blocks; .txt with expect lines), and shows a Layout line. `arc.txt` is read from the root as before.
- `arc_report` uses the same parts; the warning check still skips C++.
- MCP: the project name and headless exe come from the file; `arc_run` and `arc_start` take `exe: "3d"` (an extra_exes name; never built).
- Tried on a copy of the fps game rearranged as game/src, tests/acceptance, build/x_headless and build/3d/: brief and report found everything and all checks passed.

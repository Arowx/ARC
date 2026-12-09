# Request from Echo Meridian: arc_check `game .` fails on Windows when the current folder isn't searched for commands

**Why.** On Allan's PC `python ..\ARC\tools\arc_check.py tests/acceptance.md` (with `game .`) stops at once with
`'build.bat' is not recognized as an internal or external command` / `arc_check: build failed`. `tools/arc_check.py`
line 205 runs `['cmd', '/c', 'build.bat', 'headless']` with `cwd=d`; when `NoDefaultCurrentDirectoryInExePath` is set
in the environment (it is in this Claude Code shell; some hardened Windows setups set it too), cmd doesn't look in the
current folder for a bare `build.bat`. The same happens typing `build.bat` in PowerShell, where `.\build.bat` works.

**Ask.** Call it by full path: `['cmd', '/c', os.path.join(d, 'build.bat'), 'headless']` (line 205; line 234 already
uses a full path). Same for any other tool that runs a bare `build.bat` (arc_mcp `arc_build`, arc_release?).

**Game side.** Echo Meridian works around it with `tests/run.ps1` (builds with `.\build.bat headless`, then runs
arc_check with `--exe build/echo_meridian_headless.exe`).

## Acceptance

Run in a shell with `NoDefaultCurrentDirectoryInExePath=1` on Windows:

```arc-check
game .
do step 2
expect game.phase == "play"
```

## Done in ARC 0.10.26

Every tool that ran a bare `build.bat` now passes its full path:
- `arc_check.py` (`game .`): `cmd /c <game>\build.bat headless`;
- `arc_report.py`: its own headless build;
- `arc_release.py`: `build.bat release`;
- `arc_mcp.py`: `arc_build` / `arc_run`, both the game's script and ARC's own with a source file.

The `build.bat` files themselves only mention `build.bat` in comments and messages, so nothing inside them looks one
up. Echo Meridian can drop `tests/run.ps1`'s build step and run `arc_check.py tests/acceptance.md` directly. This
can't be run on Windows here, so it is checked by reading the code; the first run with
`NoDefaultCurrentDirectoryInExePath=1` on Allan's PC is the real test.

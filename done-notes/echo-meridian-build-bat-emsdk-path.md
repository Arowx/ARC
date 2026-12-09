# Request from Echo Meridian: arc_check and arc_release should run build.bat as .\build.bat

**Why.** Packaging Echo Meridian 1.0.0 and 1.1.0, `arc_release.py` failed at the build step with
"'build.bat' is not recognized as an internal or external command". It (and `arc_check.py` when it builds a
`game .`) runs `cmd /c build.bat release`. When `NoDefaultCurrentDirectoryInExePath` is set (Git Bash and the
Claude Code shell set it), cmd does not look in the current folder for bare command names, so the game's own
build.bat is not found. I worked round it by putting the game folder on PATH. Separately, `build.bat web` calls
`emsdk_env.bat`, which detects an MSYS shell from the inherited environment and prints bash `export` lines instead
of setting cmd's PATH, so emcc is "still not found"; adding emsdk's folders to PATH by hand got past it.

**Ask.**
- Run the game's script by full path: `cmd /c "<game>\build.bat" release` (or `.\build.bat`) in `arc_check.py`,
  `arc_release.py` and anything else that shells out to it.
- In the generated build.bat's web branch, if emcc is still missing after `emsdk_env.bat`, add
  `%EMSDK%\upstream\emscripten` (and `%EMSDK%`) to PATH directly before giving up.

Must not change: the build output and flags.

**Game side (ready / to do).** Nothing: Echo Meridian uses ARC's build.bat as generated.

## Acceptance

```arc-check
game templates/fps
expect game.phase == "play"
```

(The real check is running `arc_release.py --dry-run` and `arc_check.py` on a game from a shell with
`NoDefaultCurrentDirectoryInExePath=1` set: the build step must pass.)


## Done in ARC 0.10.27

- Full path: done in 0.10.26.
- `build.bat web` (ARC's own, and the one tools/new_game.py writes): if emcc is still missing after `emsdk_env.bat`, it adds `%EMSDK%\upstream\emscripten` and `%EMSDK%` to PATH and looks again before giving up. Existing games: copy the two lines from a newly made game's build.bat.

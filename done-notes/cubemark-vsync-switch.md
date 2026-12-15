# Request from CubeMark: turn vsync on and off while the game runs

**Why.** CubeMark is a frame-rate benchmark. With vsync on, every target above the monitor's refresh rate is missed,
so it only works when started with `--no-vsync` (a .bat launcher today). Players who double-click the exe get wrong
results, and the game can't offer a "VSync" option in a settings menu. Other games will want that setting too.

**Ask.** `ARC_API void arc_set_vsync(bool on);` and `ARC_API bool arc_vsync(void);` (D3D11 Present interval, GLX/WGL
swap interval, ignored on the web and headless), plus `arc_app.vsync_off` (or `vsync` with 0 = default on) read at
start. `--no-vsync` keeps working and wins over the app field. Nothing changes for games that don't call it.

**Game side (ready).** CubeMark's menu has a "VSync off" toggle that today restarts the exe with or without
`--no-vsync` (src/restart.c). With these calls it would switch at once and drop the restart.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 5
expect game != null
```
(The headless check only proves the calls link and don't break headless runs; the real test is a Windows window with
`fps on` showing frame rates above the monitor refresh after `arc_set_vsync(false)`.)


## Done in ARC 0.10.29

- `arc_set_vsync(bool on)` and `arc_vsync()`: D3D11's present interval (from the next frame) and the GLX swap interval on Linux. On the web the browser's refresh decides: `arc_set_vsync` is ignored and `arc_vsync()` says true. Headless only records it.
- `arc_app.vsync_off = true` starts with vsync off; `--no-vsync` does the same, as before (either one turns it off). `ARC_HAS_VSYNC_SWITCH` 1029.
- Tried in an X11 window: started off with `--no-vsync`, switched off and on, `arc_vsync()` followed.
- Owed: the Windows check from the request (`fps on` above the monitor's refresh after `arc_set_vsync(false)`).
- CubeMark: the "VSync off" toggle can call `arc_set_vsync(!on)` and drop `src/restart.c`; set `.vsync_off = true` if the benchmark should start uncapped.

# Request from CubeMark: set the window size, and fullscreen at a chosen screen mode

**Why.** CubeMark benchmarks each resolution (720p, 1080p, 1440p, 4K...). Drawing into a render target and scaling
it into the window works everywhere, but players want the window, or the whole screen, to really be that size, as
other benchmarks do. ARC can only toggle borderless fullscreen at the desktop size; there is no call to set the
window's size or the screen mode. CubeMark does it now with Win32 in `src/display.c` (EnumThreadWindows to find ARC's
window, SetWindowPos, ChangeDisplaySettingsEx with CDS_FULLSCREEN), which reaches past ARC and only works on Windows.
Other games want the same for a resolution setting in their options menu.

**Ask.**
- `ARC_API bool arc_window_set_size(int w, int h);` sets the drawing area (client area) to w x h, centred on its
  monitor; false if it doesn't fit the monitor. Leaves fullscreen first. Desktop only (web/headless: false).
- `ARC_API int arc_display_modes(arc_display_mode *out, int max);` with `typedef struct { int w, h, hz; } arc_display_mode;`
  the monitor's modes; `ARC_API arc_display_mode arc_display_current(void);`.
- `ARC_API bool arc_window_set_fullscreen_mode(int w, int h, int hz);` switches the window's monitor to that mode
  (hz 0 = its highest) with the window borderless over it; `arc_window_set_fullscreen_mode(0, 0, 0)` puts the
  desktop mode back. Windows: ChangeDisplaySettingsEx(CDS_FULLSCREEN) so a crash restores the desktop; Linux: XRandR
  if present, else false. ARC restores the desktop mode at shutdown and when the window loses focus (alt-tab).
- `arc_window_toggle_fullscreen` keeps working as today.

**Game side (ready).** CubeMark would replace `src/display.c` with these calls and offer the option on Linux too.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 5
expect game != null
```
(Headless can only prove the calls link and return false there. The real test on Windows: `arc_window_set_size(1280, 720)`
then `arc_width() == 1280`; `arc_window_set_fullscreen_mode(1920, 1080, 0)` on a 1440p monitor shows 1920x1080 at the
monitor's top refresh rate, and the desktop comes back after `(0, 0, 0)` and after the game exits.)


## Done in ARC 0.10.28

- `arc_window_set_size(w, h)`, `arc_display_modes(out, max)` / `arc_display_current()` with `arc_display_mode {w, h, hz}`, and `arc_window_set_fullscreen_mode(w, h, hz)` as asked; `ARC_HAS_DISPLAY_MODES` 1028.
- Modes come sorted (width, height, rate) without repeats; Windows lists 32-bit, non-interlaced modes. `arc_display_modes(NULL, 0)` gives the count.
- `(0, 0, 0)` puts the desktop mode back and leaves the window borderless over the monitor; `arc_window_toggle_fullscreen()` then returns to the window (leaving fullscreen also puts the desktop back).
- ARC puts the desktop mode back on focus loss (Windows minimises the window; the mode comes back with it), when leaving fullscreen and at exit; Windows uses CDS_FULLSCREEN, so a crash restores it too.
- Linux: XRandR through `libXrandr.so.2` loaded on first use (no new link flag). It uses RandR's screen sizes, so on a desktop spanning several monitors it may only offer the combined size; without XRandR the switch returns false.
- `arc_width()` / `arc_height()` show the new size from the next tick (after the window system resizes the window).
- Tried under Xvfb (X11): 1280x720 set and read back, 5000x5000 refused, an unlisted mode refused, switch and back. Headless self-test `tests/test_v1028.c`.
- Owed: the real test on Windows from the request (1280x720 windowed; 1920x1080 on a 1440p monitor at its top rate; desktop back after `(0, 0, 0)`, alt-tab and exit).
- CubeMark: replace `src/display.c` with these calls, guarded by `#if defined(ARC_HAS_DISPLAY_MODES)`.

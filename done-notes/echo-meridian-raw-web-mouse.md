# Request from Echo Meridian: raw (unaccelerated) mouse look on the web build

**Why.** In the web build of Echo Meridian, mouse look feels different from Windows: fast turns overshoot and slow
aims crawl. `plat_web.c` calls `emscripten_request_pointerlock("#canvas", ...)`, which locks the pointer with the
browser defaults, so the movement deltas include the operating system's pointer acceleration. The Windows build
reads WM_INPUT raw deltas, so the two builds aim differently for the same hand movement. Players on itch.io mostly
play the web build.

**Ask.** Request pointer lock with `{ unadjustedMovement: true }` where the browser supports it (Chrome/Edge 88+,
Firefox behind a pref), and fall back cleanly to the plain request when it is rejected (`NotSupportedError`) or the
API returns no promise:

```js
const p = canvas.requestPointerLock({ unadjustedMovement: true });
if (p && p.catch) p.catch(() => canvas.requestPointerLock());
```

- Expose whether it took: `ARC_API bool arc_mouse_raw(void);` (true on Windows raw input and on the web when
  unadjusted movement is in effect), and put it in the dump (`input.mouse_raw`).
- Optional: `--mouse-accel` / a flag to ask for the old behaviour.

Must not change: the click-to-capture flow (the browser still needs a user gesture), `arc_mouse_captured()`, and
the desktop builds.

**Game side (ready / to do).** Nothing needed: Echo Meridian reads `arc_mouse_delta()` while captured. It could show
"raw mouse: on" in its settings from `arc_mouse_raw()`.

## Acceptance

```arc-check
game templates/fps
do step 10
expect input.mouse_raw exists
```

(Web: `tests/web_run.js` on the fps template with a pointer-lock stub that records the options passed; expect
`unadjustedMovement: true` on the first request, and a second plain request when the stub rejects it.)


## Done in ARC 0.10.27

- Web pointer lock asks for `{ unadjustedMovement: true }` and falls back to the plain request when the browser refuses it (NotSupportedError) or returns no promise. Click-to-capture is unchanged; desktop builds unchanged.
- `arc_mouse_raw()`: true on Windows raw input (when WM_INPUT has given deltas) and on the web when raw was granted; false on Linux and headless. `dump.input.mouse_raw`.
- `--mouse-accel` asks for the accelerated pointer on the web.
- To check in Chrome: `do dump` (or the dump overlay) after clicking in should show `input.mouse_raw: true`.

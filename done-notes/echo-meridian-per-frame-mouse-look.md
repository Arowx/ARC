# Request from Echo Meridian: per-frame mouse look, so the view does not step at 60 Hz on fast screens

**Why.** A tester of Echo Meridian 1.0 reported "some lag when I moved too quickly" with the mouse. The game applies
`arc_mouse_delta()` to yaw/pitch in `tick()`, which runs at a fixed 60 Hz. On a 120-144 Hz monitor the camera only
turns on every second or third rendered frame, so fast flicks judder and feel late (up to one tick, ~16 ms, behind the
hand). Windows already reads raw input (WM_INPUT) and the game does no smoothing, so the remaining lag is the tick
rate. Every first-person ARC game (the fps template included) has the same limit.

**Ask.** A way for `draw()` to see mouse movement that has arrived since the last tick, without breaking
determinism:

- `ARC_API arc_v2 arc_mouse_pending(void);` - pixels moved since the start of the current tick (raw, unaccelerated,
  while captured). For view-only use in `draw()`: the game adds `pending * sensitivity` to the camera's yaw/pitch for
  that frame. The next `tick()` still sees the whole movement in `arc_mouse_delta()`, so game state, replays,
  rewinds and `--record`/`--replay` are unchanged (the deltas recorded per tick stay the source of truth).
- Headless / replay: `arc_mouse_pending()` returns (0, 0), so scripted runs and checks are exactly as today.
- Optional, nicer: an `arc_cam_rig` flag (`look_pending` / sensitivity in radians per pixel) so `ARC_RIG_FIRST`
  applies it itself, and the fps template uses it.

Must not change: tick determinism, replays, save files, `arc_mouse_delta()` semantics.

**Game side (ready / to do).** Echo Meridian keeps yaw/pitch in `G.p.yaw`/`G.p.pitch` and builds the camera in
`draw_game()`. Once this exists it adds `arc_mouse_pending()` x sensitivity to the camera only (not to `G`) when
the mouse is captured. Raycasts for shots still come from the tick's yaw, which is what the server-side rules want.

## Acceptance

```arc-check
game templates/fps
do step 10
expect input.mouse_pending exists
# headless: no movement is pending between ticks, and ticks still see the whole delta
do mouse 700 360; step 1
expect input.mouse_pending.x == 0
expect input.mouse_pending.y == 0
```

(`input.mouse_pending` would be a new field in ARC's dump next to the other input fields. A window-mode test could
feed movement between two frames with a `mouse_frame DX DY` agent command and check the camera yaw in `frame.camera`
moves before the next tick while `game.yaw` does not.)


## Done in ARC 0.10.27

- `arc_mouse_pending()`: pixels the captured mouse has moved since the current tick began; (0, 0) headless, in replays and when not captured. `arc_mouse_delta()`, replays and determinism are unchanged: the next tick still gets all of it.
- `arc_cam_rig.look_pending` (radians per pixel, 0 = off): an `ARC_RIG_FIRST` rig adds pending x it to yaw / pitch when the camera is made (yaw -= dx * s, pitch -= dy * s, pitch clamped to +-1.55).
- The fps template sets `rig.look_pending = 0.0028f * sensitivity` while captured, and `draw_gun` turns by the same amount, so the gun stays with the view.
- `dump.input.mouse_pending {x, y}`; the request's acceptance block is in templates/fps/acceptance.md. `ARC_HAS_MOUSE_PENDING` 1027.
- Not done: the optional `mouse_frame DX DY` agent command (headless has no frames between ticks to show it in).
- To check on your 144 Hz screen: the view should turn smoothly with a slow mouse sweep.

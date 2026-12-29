# Input (sampled once per tick; deterministic and recordable)

_Generated from `include/arc.h` by `tools/gen_api_docs.py` - do not edit by hand._

Part of **Input (sampled once per tick; deterministic and recordable)** · [quick reference](../QUICK.md) · [full API](../API.md)

```c
typedef enum { ARC_KEY_NONE = 0, ARC_KEY_A = 'A', ARC_KEY_B, ARC_KEY_C, ARC_KEY_D, ARC_KEY_E, ARC_KEY_F, ARC_KEY_G, ARC_KEY_H, ARC_KEY_I, ARC_KEY_J, ARC_KEY_K, ARC_KEY_L, ARC_KEY_M, ARC_KEY_N, ARC_KEY_O, ARC_KEY_P, ARC_KEY_Q, ARC_KEY_R, ARC_KEY_S, ARC_KEY_T, ARC_KEY_U, ARC_KEY_V, ARC_KEY_W, ARC_KEY_X, ARC_KEY_Y, ARC_KEY_Z, ARC_KEY_0 = '0', ARC_KEY_1, ARC_KEY_2, ARC_KEY_3, ARC_KEY_4, ARC_KEY_5, ARC_KEY_6, ARC_KEY_7, ARC_KEY_8, ARC_KEY_9, ARC_KEY_SPACE = ' ', ARC_KEY_ESCAPE = 128, ARC_KEY_ENTER, ARC_KEY_TAB, ARC_KEY_BACKSPACE, ARC_KEY_LEFT, ARC_KEY_RIGHT, ARC_KEY_UP, ARC_KEY_DOWN, ARC_KEY_SHIFT, ARC_KEY_CTRL, ARC_KEY_ALT, ARC_KEY_F1, ARC_KEY_F2, ARC_KEY_F3, ARC_KEY_F4, ARC_KEY_F5, ARC_KEY_F6, ARC_KEY_F7, ARC_KEY_F8, ARC_KEY_F9, ARC_KEY_F10, ARC_KEY_F11, ARC_KEY_F12, ARC_KEY_GRAVE, ARC_KEY_MINUS, ARC_KEY_EQUAL, ARC_KEY_LBRACKET, ARC_KEY_RBRACKET, ARC_KEY_BACKSLASH, ARC_KEY_SEMICOLON, ARC_KEY_APOSTROPHE, ARC_KEY_COMMA, ARC_KEY_PERIOD, ARC_KEY_SLASH, ARC_KEY_INSERT, ARC_KEY_DELETE, ARC_KEY_HOME, ARC_KEY_END, ARC_KEY_PAGEUP, ARC_KEY_PAGEDOWN, ARC_KEY_KP_ENTER, ARC_MOUSE_LEFT = 200, ARC_MOUSE_RIGHT, ARC_MOUSE_MIDDLE, ARC_PAD_A = 210, ARC_PAD_B, ARC_PAD_X, ARC_PAD_Y, ARC_PAD_LB, ARC_PAD_RB, ARC_PAD_LT, ARC_PAD_RT, ARC_PAD_BACK, ARC_PAD_START, ARC_PAD_LSTICK, ARC_PAD_RSTICK, ARC_PAD_UP, ARC_PAD_DOWN, ARC_PAD_LEFT, ARC_PAD_RIGHT, ARC_PAD_GUIDE, ARC_KEY_COUNT = 256 } arc_key;
ARC_API bool arc_key_down(arc_key k);    // held this tick
ARC_API bool arc_key_pressed(arc_key k);    // went down this tick
ARC_API bool arc_key_released(arc_key k);    // went up this tick
ARC_API arc_v2 arc_mouse(void);    // pixels, origin top-left
ARC_API arc_v2 arc_mouse_delta(void);    // pixels moved this tick
```

0.6.7 mouse look: while captured the pointer is hidden and held inside the window, and arc_mouse_delta() keeps
   reporting movement at any edge (arc_mouse() is then an unbounded virtual position: use only its changes). It is
   let go while the window is out of focus and taken back on return; on the web the browser needs a click first, so
   arc_mouse_captured() says whether it is in effect. Call it every frame with what the game wants (cheap).

```c
ARC_API void arc_mouse_capture(bool on);
ARC_API bool arc_mouse_captured(void);
ARC_API float arc_mouse_wheel(void);    // wheel steps this tick
```

0.10.27 per-frame mouse look: pixels the captured mouse has moved since the current tick began, not yet seen by
   tick(). For draw() only: add pending * sensitivity to the camera's yaw / pitch (not to game state), so a 144 Hz
   screen turns every frame instead of every 60 Hz tick; the next tick still gets the whole movement in
   arc_mouse_delta(), so state, replays and rewinds are unchanged. (0, 0) headless, in replays and when not captured.
   ARC_RIG_FIRST rigs do it themselves with arc_cam_rig.look_pending.

```c
ARC_API arc_v2 arc_mouse_pending(void);
```

0.10.27: captured mouse movement arrives raw, without the system's pointer acceleration: Windows raw input, and the
   web where the browser granted pointer lock with unadjustedMovement (Chrome, Edge; --mouse-accel asks for the
   accelerated kind). false on Linux (pointer warping) and headless.

```c
ARC_API bool arc_mouse_raw(void);
ARC_API arc_key arc_key_from_name(const char *name);    // "A", "SPACE", "LEFT", "MOUSE_LEFT", "PAD_A"...
ARC_API const char *arc_key_name(arc_key k);
```

0.10.26: what is printed on that key on this keyboard (the layout's label: "Z" for ARC_KEY_W on a French AZERTY
   keyboard with physical keys, see arc_app.physical_keys), for prompts like "Z Q S D to move". The key's ARC name
   (arc_key_name) where the platform can't tell: headless runs, keys that don't depend on the layout, browsers
   without navigator.keyboard. The text stays valid until the next call.

```c
ARC_API const char *arc_key_label(arc_key k);
ARC_API void arc_input_physical_keys(bool on);    // 0.10.26: switch physical keys on or off (arc_app.physical_keys)
ARC_API bool arc_input_physical(void);    // 0.10.26: letter keys go by position here (always on the web)
ARC_API arc_key arc_key_any_pressed(void);    // a keyboard key that went down this tick (for rebinding), else NONE
```

A press and release between two ticks still counts: the key is down for one tick.

```c
ARC_API const char *arc_text_input(void);    // UTF-8 text typed this tick ("" if none); for name entry, chat
```

Gamepad: buttons are arc_keys (ARC_PAD_*); sticks and triggers are axes. Sticks -1..1 (+Y down), triggers 0..1.

```c
typedef enum { ARC_AXIS_LX, ARC_AXIS_LY, ARC_AXIS_RX, ARC_AXIS_RY, ARC_AXIS_LT, ARC_AXIS_RT, ARC_AXIS_COUNT } arc_axis;
ARC_API float arc_pad_axis(arc_axis a);
ARC_API bool arc_pad_connected(void);
```

0.10.5 several pads (couch multiplayer): pad N is a slot that keeps its number while the pad stays connected
   (Windows: the XInput player number, its light; Linux: the order pads were found; web: the browser's gamepad index).
   The ARC_PAD_* keys and arc_pad_axis above read the first connected pad, as before; these read one pad each.
   "Pad N drives player N": see docs/split-screen.md. Recorded in replays (format 3; format 2 replays still play).
   Agents: `pad N connect|disconnect`, `pad N press|release BUTTON`, `pad N axis LX 0.5`.

```c
#define ARC_MAX_PADS 4
ARC_API int arc_pad_count(void);    // pads connected now
ARC_API bool arc_pad_is_connected(int pad);
ARC_API bool arc_pad_down(int pad, arc_key button);    // button: ARC_PAD_A .. ARC_PAD_GUIDE
ARC_API bool arc_pad_pressed(int pad, arc_key button);
ARC_API bool arc_pad_released(int pad, arc_key button);
ARC_API float arc_pad_axis_of(int pad, arc_axis a);
ARC_API int arc_pad_first(void);    // the pad the ARC_PAD_* keys and arc_pad_axis read (-1: none)
```

0.10.55 The pad the player is using: the last one with a button down or a stick pushed; -1 once the keyboard, mouse or a
   finger is used after it. For button prompts ("press A" or "press E") and for rumble.

```c
ARC_API int arc_pad_in_use(void);
```

0.10.55 Rumble. low: the heavy motor (engines, explosions), high: the light one (shots, clicks), 0..1 each. It fades out by
   itself over `seconds` (at most 10); several at once don't add up, the strongest counts. pad: 0..3, or -1 for the pad in use,
   which is no pad at all while the player is on keyboard and mouse. For a steady hum (an engine) call it every tick with
   0.1 or so. Nothing shakes while the game is paused by ARC, loading, replaying, or in the background.
   A hit: arc_pad_rumble(-1, 0.6f, 0.3f, 0.25f);  a shot: arc_pad_rumble(-1, 0, 0.3f, 0.08f);
   Agents: `pad N rumble LOW HIGH SECONDS`; pads[].rumble_low / rumble_high in the dump.

```c
ARC_API void arc_pad_rumble(int pad, float low, float high, float seconds);
ARC_API void arc_pad_rumble_stop(int pad);    // -1: every pad
ARC_API void arc_set_rumble(float strength);    // the player's setting: 1 as asked (default), 0 off. Save it with your options
ARC_API float arc_rumble(void);    // the setting
ARC_API int arc_pad_any_pressed(arc_key *button);    // a pad on which a button went down this tick ("press A to join"), -1: none
```

Touch (web): the first finger drives the mouse and MOUSE_LEFT. True while the last pointer input was a finger
   (no hover between taps), false again once a real mouse moves.

```c
ARC_API bool arc_touch_mode(void);
```

Multi-touch (0.10.11): every finger, read in tick() like the keys, recorded and replayed like other input (web and
   Windows touch screens; headless: `touch down ID X Y` / `touch move ID X Y` / `touch up ID`). id is small (0, 1, ...)
   and stays while the finger is down; a lifted finger's id is reused. x, y are window pixels (as the mouse, before
   viewports); start_x, start_y where it went down. A finger lifted this tick is still listed for this tick with
   released set (at its last place), so `pressed` / `released` work like arc_key_pressed / _released, and a tap shorter
   than a tick is still seen for one tick. The first finger still drives the mouse and MOUSE_LEFT. arc_ui buttons
   answer any finger, so a thumb steering elsewhere doesn't block a tap. dump.input lists them.

```c
#define ARC_TOUCH_MAX 10
typedef struct { int id; float x, y; float start_x, start_y; bool pressed; bool released; } arc_touch;
ARC_API int arc_touch_count(void);    // fingers listed this tick (down, or lifted this tick)
ARC_API const arc_touch *arc_touch_get(int i);    // NULL past the end; ordered by when they went down
ARC_API const arc_touch *arc_touch_find(int id);    // NULL: no such finger this tick
```

0.10.96 The on-screen gamepad: a stick that comes up under the left thumb, on the right a second one to look with, and round buttons. It shows the ones your tick() reads and
   nothing else, and they arrive as gamepad 0, so a game that can be played with a gamepad can be played on a phone as it is. A game that knows only the keyboard gets a stick that
   presses W A S D (or the arrows) and a button for SPACE. Taps beside it are still the mouse's. AUTO: on Android, unless a real gamepad is connected or the game looks at the
   fingers itself (arc_touch_get, arc_touch_find). ON works on the web too. Scripts: `touch_pad on|off|auto`, then `touch down ID X Y`.

```c
enum { ARC_TOUCH_PAD_AUTO, ARC_TOUCH_PAD_OFF, ARC_TOUCH_PAD_ON };
ARC_API void arc_set_touch_pad(int mode);
ARC_API bool arc_touch_pad_shown(void);
ARC_API void arc_touch_pad_label(arc_key pad_button, const char *text);    // what it says instead of its letter: arc_touch_pad_label(ARC_PAD_RT, "FIRE"); NULL: this one is not shown
```

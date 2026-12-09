# Request from Echo Meridian: letter keys by physical position on Windows and Linux (AZERTY WASD)

**Why.** Echo Meridian is an FPS; WASD must work by physical key so AZERTY (and QWERTZ, Dvorak) players can move.
The web build already does this (`plat_web.c` maps `KeyboardEvent.code`), but `plat_win32.c` maps the virtual-key code
(`map_vk(wParam)`) and `plat_x11.c` maps `XLookupKeysym`, both of which follow the keyboard layout. On a French AZERTY
keyboard the key in the W position arrives as `ARC_KEY_Z` and the A position as `ARC_KEY_Q`, so `arc_key_down(ARC_KEY_W)`
never fires there. The three platforms disagree today, which also breaks recordings made on the web and replayed on
desktop by players with other layouts.

**Ask.** An opt-in (or default, if you prefer the web's behaviour everywhere) that makes `ARC_KEY_A..Z`, `0..9` and
the punctuation keys mean *physical positions* (US QWERTY names, like `KeyboardEvent.code`):
- `arc_app.physical_keys = true` (or `arc_input_physical_keys(bool)`);
- Win32: use the scan code (`(lParam >> 16) & 0xFF`, extended bit 24) through a fixed scan-code table, or
  `MapVirtualKeyEx(scancode, MAPVK_VSC_TO_VK_EX, <US layout HKL>)`; also handle raw input if it is used for keys;
- X11: `e.xkey.keycode` (evdev keycode, minus 8) through a fixed table instead of `XLookupKeysym`;
- `arc_key_name()` for a key could keep returning the US name; a later `arc_key_label(k)` giving the layout's printed
  label ("Z" for the physical W on AZERTY) would let games show the right prompt ("Z/Q/S/D to move").
Must not change: typed text (`arc_text_input`) keeps following the layout; the agent's `press W` keeps meaning the
W position; existing games keep today's behaviour unless they opt in (if it is opt-in).

**Game side (ready).** Echo Meridian reads `ARC_KEY_W/A/S/D` plus arrows. Until this lands it also accepts `Z`
(forward) and `Q` (left) on desktop builds only (`#ifndef __EMSCRIPTEN__`), which costs QWERTY players two stray keys.
With the change it will set the flag and drop the ZQ aliases.

## Acceptance

Agent key presses are already layout-free, so the check is that the opt-in exists and the game still moves with W;
the real test is a manual one on a Windows PC switched to the French (AZERTY) layout: the key printed Z moves forward.

```arc-check
game .
do step 2; kill_drones; look 0 0; press W; step 30; release W
expect game.z > 8
```

## Done in ARC 0.10.26

- **Opt in:** `arc_app.physical_keys = true` (also `--physical-keys`, or `arc_input_physical_keys(true)` at run time).
  `ARC_KEY_A..Z`, `0..9` and the punctuation keys then mean positions with US QWERTY names, on Windows (scan code,
  non-extended keys) and Linux (evdev keycode = X11 keycode - 8) alike. One fixed table serves both, since they use
  the same numbers there. The web already worked this way.
- **Unchanged:**
  - arrows, F-keys, Enter, Space, Escape and the modifiers;
  - typed text (`arc_text_input`) still follows the layout;
  - the agent's `press W` is still the W position;
  - games that don't opt in behave as before.
- **Labels:** `arc_key_label(ARC_KEY_W)` gives the label printed on the key in the current layout, upper case UTF-8
  ("Z" on AZERTY). It reads `MapVirtualKey` on Windows, XKB on Linux and `navigator.keyboard.getLayoutMap()` in
  Chromium browsers. Elsewhere, and headless, it falls back to `arc_key_name`.
- **Status:** `arc_input_physical()`, and `dump.input.physical_keys` for checks.
- **Detection:** `ARC_HAS_PHYSICAL_KEYS` 1026, for `#if`.
- **For Echo Meridian:**
  - set `.physical_keys = true` in `arc_main`;
  - drop the desktop-only `Z` / `Q` aliases;
  - build the movement prompt from `arc_key_label` (for example `arc_fmt("%s %s %s %s to move", arc_key_label(ARC_KEY_W), ...)`).
  - Your acceptance block passes unchanged, because agent presses already go by position.
  - Add `expect input.physical_keys == true` if you like.
- **Still owed:** the manual check on a Windows PC switched to French (AZERTY). The key printed Z should move
  forward, and the prompt should read "Z Q S D".

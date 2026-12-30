# ARC on Android (0.10.96)

## Once, on the PC

1. Install [Android Studio](https://developer.android.com/studio) with its standard choices and start it once.
2. Its welcome screen: More Actions > SDK Manager > SDK Tools > tick **NDK (Side by side)** > OK.
3. `build.bat android --check` lists what it found and what is missing.

## Once, on the phone

Settings > About phone: tap Build number seven times. Settings > System > Developer options: USB debugging on. Plug it in and allow this PC when the phone asks.

## Every time

```
build.bat android fps                          a template or sample by name, or a game's .c file or folder
build.bat android fps --args "--fps"           with the game's flags (here: the frame rate)
build.bat android fps --build                  only build\android\fps.apk
```

It installs the app, starts it and shows its output (Ctrl+C stops the showing, not the game). The first build compiles the engine (a minute); after that only your game. The app stays on the phone
until you remove it. It is signed with this PC's test key, good for your own phone and for sending to a friend, not for Google Play (that comes with part 3).

## What a game needs

- **Controls.** Nothing, if it can be played with a gamepad: the on-screen pad shows a stick and the buttons your `tick()` reads. `arc_touch_pad_label(ARC_PAD_RT, "FIRE")` names one,
  `NULL` hides one. A keyboard game gets a stick for W A S D or the arrows and a button for SPACE; its other keys need a gamepad button. A game that reads fingers itself (`arc_touch_get`)
  gets no pad. The first finger is still the mouse, so menus and mouse games work.
- **Assets** in `assets/`, read with ARC's loaders (`arc_mesh_load`, `arc_file_read`). They are packed into the app; a plain `fopen("assets/...")` finds nothing there.
- **Saves** with `arc_save`. They stay through updates and go when the app is removed.
- **Size.** The game fills the screen. It is drawn with as many lines as its own window has (`.height`, 720), as wide as the phone's shape makes that (about 1600 x 720), and scaled up; so lay out your HUD
  by `arc_width()`, not 1280. With `.hidpi` it gets every pixel and `arc_dpi_scale()`. `--args "--lines 540"` tries fewer lines, when a phone is slow.
- Landscape, or portrait when `.height` is more than `.width`.

More about the app, in `arc_game.json`:

```json
{ "android": { "package": "com.arowx.mygame", "title": "My Game", "version": "1.2", "code": 12, "orientation": "portrait" } }
```

Its picture on the phone is `icon.png` (square, 192 pixels or more) beside the game or in `assets/`. Without `package` it is `arc.game.NAME`; two games with one package name replace each other.

## Seeing what is wrong

`ARC` lines are the game's own output; `ARC error` is in red in Android Studio's Logcat. A crash shows as `DEBUG`. A script, and its picture back:

```
build.bat android fps --args "--cmd 'step 120; shot a.png'"
adb exec-out run-as arc.game.fps cat files/a.png > a.png
```

`adb` is in Android Studio's SDK folder, `platform-tools`.

## What the phone brings (0.11.0)

- **Gamepads**, by Bluetooth or USB, are `arc_pad_*` as on a PC, up to four; the on-screen pad goes away while one is connected. A pad has slot 0 as soon as one of its buttons is used.
- **Rumble**: `arc_pad_rumble(0, ...)` shakes the pad that is played with, and with the on-screen one the phone.
- **The keyboard** comes up while an `arc_ui_text` field is edited, and the panel moves above it. Text of your own: `arc_show_keyboard(true)`, then `arc_text_input()` as on a PC. Letters, digits
  and punctuation arrive; what is on no key (emoji, swiped words on some keyboards) does not.
- **The camera's notch**: the picture covers the whole screen. `arc_safe_area()` is what is left of it, and above the keyboard while that is up; `arc_ui_begin_anchored` and the on-screen pad keep to it.
- **Turning round**: a landscape game follows the phone both ways up. `"orientation": "any"` in arc_game.json: every way, and `arc_width()` / `arc_height()` change as when a window is resized.
- **Online play** as on a PC. While another app is in front the game stands still, so after 15 seconds the others see the player leave; coming back, ARC takes the place in the room again by itself.
- **The microphone** (`arc_mic_open`, `arc_net_voice_open`): the phone asks the player the first time (`ARC_MIC_ASKING`, then `ARC_MIC_READY` or `ARC_MIC_DENIED`). The app asks for that right only
  when its source uses one of the two calls (`"microphone": true` or `false` in arc_game.json decides otherwise).

The sample `phone` has all of it on one screen: `build.bat android phone`. Try the first look on a PC: `--size 1600x720 --safe-area 80,0,0,0 --pretend-keyboard 380` and the command `touch_pad on`.

## Not there yet

Phone-sized textures by default (`--astc` copies are used where a game has them, others are unpacked, which takes more memory); settings for slower phones; icons in every size, release signing, Google Play's format.

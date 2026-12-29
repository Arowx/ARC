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

## Not there yet

Real gamepads, the phone's keyboard for text fields, keeping clear of the camera notch, rumble, the microphone; phone-sized textures by default (`--astc` copies are used where a game has them, others are
unpacked, which takes more memory); icons in every size, release signing, Google Play's format.

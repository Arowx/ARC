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
  by `arc_width()`, not 1280. With `.hidpi` it gets every pixel and `arc_dpi_scale()`. `--args "--lines 540"` tries fewer lines.
- **Slow phones** (0.11.3). A 3D game finds its own drawing quality: when frames come late (under 60 a second) it draws the 3D with fewer pixels, then without ssao, soft shadow edges and so on, and goes back up
  when that holds. Text and 2D stay sharp. `arc_set_quality_auto(30, 2)` is content with 30 a second and goes no further than level 2; `arc_set_quality(0)` turns it off, or gives the player the choice. To see it:
  `--args "--fps"` has a line for it, the log says `ARC quality 2 ...` at each change, and `--args "--quality 3"` stays at one.
- Landscape, or portrait when `.height` is more than `.width`.

More about the app, in `arc_game.json`:

```json
{ "android": { "package": "com.Arowx.mygame", "title": "My Game", "version": "1.2", "code": 12, "orientation": "portrait" } }
```

Its picture on the phone is `icon.png` (square, best 512 pixels or more) beside the game or in `assets/`; ARC makes from it what Android cuts to a circle or a rounded square, so keep what matters away
from the corners. A game without one gets an arc in a colour of its own. Without `package` it is `com.Arowx.NAME` (before 0.11.1 `arc.game.NAME`: those are other apps to the phone, remove them); two games
with one package name replace each other.

## Seeing what is wrong

`ARC` lines are the game's own output; `ARC error` is in red in Android Studio's Logcat. A crash shows as `DEBUG`. A script, and its picture back:

```
build.bat android fps --args "--cmd 'step 120; shot a.png'"
adb exec-out run-as com.Arowx.fps cat files/a.png > a.png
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

## The phone's memory (0.11.3)

Phones' graphics chips read one compressed format, ASTC, as it is; any other picture is unpacked in memory first. So the build packs the models' textures (and .arct files) in ASTC, under their own names: Scrap Yard's take
7 MB instead of 29, and the chip draws quicker from them. The app gets bigger by it (Scrap Yard 5 MB -> 8.4). It needs numpy and Pillow once (`python -m pip install numpy pillow`; the build says so when they are
missing and goes on without), and some seconds for each model the first time. `--no-astc`, or `"astc": false` in arc_game.json, leaves the textures as they are. Pictures loaded on their own (.png, .jpg) stay as they are: compress
a big one with `tools/arc_import.py --compress`, and it is taken care of too.

## For Google Play, or to hand out (0.11.1)

```
build.bat android fps --release                build\android\release\fps.aab (for Google Play), fps.apk (the same game to try or to put on itch.io), and two pictures for the store page
build.bat android fps --release --install      and onto the phone
```

- **The key.** The first `--release` makes your release key in the folder `.arc\android` of your user folder (`C:\Users\YOU\.arc\android`): `upload.p12` and, beside it, its password. Everything you release is signed with
  it, and a phone takes an update only from the same key. **Copy that folder to a safe place now**; never put it in a repository or send it to anyone. Google Play keeps a key of its own for the players' phones, and can
  let you change yours if it is lost; for an .apk you hand out yourself nobody can.
- **The name** (`package`) is for good once a game is on Google Play. Decide before the first upload, with its capitals.
- **Version numbers.** Google Play takes each number once, so every `--release` counts up by itself (`released.json` in the same folder remembers). What players read is `"version"` in arc_game.json.
- **A test build and a release are signed differently**, so one does not install over the other: remove the app first (its saves go with it).
- What a release leaves out: `adb ... run-as` (so no pictures of a script back). Crash reports in the Play Console show ARC's and your functions by name: the .aab brings the list.
- Google Play wants apps made for Android 16 (since 31 August 2026): SDK Manager > SDK Platforms must have it, `--release` says so if not.

### The first game in the store

1. A developer account: https://play.google.com/console (a fee once, and proof of who you are).
2. Create app > Game. Test and release > Testing > Internal testing > upload the .aab: you and those you name can install it from the store within minutes.
3. The pages it asks for: a description, `NAME-icon-512.png`, `NAME-feature-1024x500.png`, at least two pictures of the game (`build.bat fps --size 1920x1080 --do "step 300; shot a.png"`), the content
   questionnaire, and whether the game collects anything (ARC itself does not; a game with online play sends the player's name and moves to the relay, and voice to the other players), with a privacy page's address.
4. A personal account made after 13 November 2023 first runs a closed test: at least 12 people for 14 days in a row
   (https://support.google.com/googleplay/android-developer/answer/14151465). Then you can ask for production.

## A game made for fingers (0.11.4)

`new_game.py MyGame --template touch` starts from Pocket Putt (`build.bat android touch` to try it): upright, one thumb, big buttons, two fingers to turn the view. Its main.c says at the top what to keep.

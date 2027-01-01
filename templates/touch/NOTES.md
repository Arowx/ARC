## This game started from the touch template (Pocket Putt)

- **Try it:** `build.bat` and a mouse, or `build.bat android` and a phone (ARC's docs/ANDROID.md). A phone's shape on the PC:
  `--size 540x1170 --safe-area 0,60,0,40`.
- **One thumb:** `fingers()` reads every finger (`arc_touch_get`); a mouse counts as one. Buttons come first; a finger that began elsewhere
  pulls a shot from where it began, so the thumb never covers the ball. A second finger drops the shot and turns the view, and nothing else
  happens until both are off. A button works when the finger comes up on it, as people expect.
- **Sizes:** `U` is a ninth of the screen's width, about 7 mm on a phone. Buttons are 1.1 U and more high; text 0.45 U and more. All places come
  from `arc_safe_area()`. `buttons()` is the one list that taps and drawing share.
- **Holes:** the strings in `COURSE`, far end first (the header of main.c has the letters). Each needs one `T` and one `H`; up to 11 x 17 cells,
  8 bumpers, 4 gates. The camera frames a hole by itself.
- **The ball:** `step_ball` changes only the `Ball` it is given. The dots call it on a copy, so they can't disagree with the shot.
- **State:** `Game G` is pointer-free; `save_state` / `load_state` copy it. `Saved S` (best scores, sound) goes to `arc_save` the moment it changes.
- **Looks:** every mesh is made in `make_meshes` and `build_hole`; there are no model files. Sounds are `arc_sound_make` but for win.mp3; the music
  was made with Ludo (from ARC's cards template).
- **Agent commands:** `hole N`, `putt DEGREES POWER` (0 = away from you, clockwise; 0..1), `tp X Z`, `view DEGREES ZOOM`. **Tunables:** `power`, `friction`.
- **The app's icon** is `icon.png` in the game's folder.

## This game started from the fps template (Scrap Yard)

- **The level:** `MAP` (20 x 20 characters, each a 2 x 2 cell) is the only description of the yard: `#` wall, `L` wall with a lamp, `C`
  crates (a stack of two: full cover), `B` barrel, `S` spawn pad, `P` start, `H` health, `A` ammo. The navmesh
  (`arc_navmesh_add_grid`), the shots' walls (`blocks()` for `arc_shots_set_world`), the player's collisions
  (`wall_at`) and the drawing all read it, so editing the strings changes everything at once. More levels: more
  `MAP` arrays and a `level` field, rebuilding the navmesh when it changes.
- **State:** `Game G` holds fixed pools (`MAX_ENEMIES`, `MAX_BARRELS`, `MAX_PICKUPS`), with each enemy's
  `arc_nav_agent` inside (plain data). `save_state`/`load_state` copy `G` and then ARC's shots in flight
  (`arc_shots_save` / `_load`), so rewind, seek and the timeline see plasma bolts mid-air. Keep `G` pointer-free.
- **Looking and moving:** the camera is an `arc_cam_rig` of kind `ARC_RIG_FIRST` at `eye_pos()` with `G.yaw` /
  `G.pitch`; yaw 0 looks along +z (`fwd_flat`), right is `(-cos yaw, 0, sin yaw)` (`right_of`). A click captures the
  mouse (`arc_mouse_capture`; that click doesn't fire), ESC opens the menu and lets go. `arc_app.physical_keys` (0.10.26) makes WASD
  mean the keys' positions, so AZERTY and QWERTZ keyboards move the same way; show key prompts with `arc_key_label`.
  0.10.27: `rig.look_pending` makes the camera (and `draw_gun`) add `arc_mouse_pending()` each frame, so the view
  turns every frame on 120-144 Hz screens while `G.yaw` still changes only in `tick()` (shots use the tick's aim). Walls stop the player with three probes per axis
  (`move_axis`), so it slides along them. Gamepad: left stick, right stick, RT, X, A.
- **Shooting:** `fire()` casts from the eye along the view (`arc_shot_cast`) to find what the crosshair is on, then
  fires a hitscan `arc_shot_fire` from the gun's muzzle to that point (tracer, sparks, decal and flash come from the
  shot desc). Targets are set each tick in `set_targets()`: walker bodies (capsules up to 1.43 m) and heads (a 0.22
  sphere at 1.66 m) as ids `T_BODY + i` / `T_HEAD + i`, drones, barrels, the player. `tick_hits()` turns
  `arc_shots_hits` into damage: blaster 20 (`damage` tunable), heads x2.5, plasma 12 to the player.
- **Enemies** (`KINDS[]`: hit points, speed, score, radius):
  - walkers re-path to the player every half second, stop when they see you (`los()` against the walls) between
    3 and 16 m, wind up for 32 ticks (the arm cannon glows) and fire a slow plasma projectile (`fire_plasma`,
    speed 11: you can sidestep it); under 1.9 m they punch (15). A head shot during the windup delays it.
  - drones hover 3.2 m out at 1.9 m up; when their cooldown ends they dart in (faster, lower) and zap (10), then
    back off. One shot kills one.
  - `arc_nav_agents_separate` keeps them apart, and a final push keeps them out of the player's space.
- **Barrels** blow up 1 tick after a hit (`light_barrel` / `explode_barrel`): damage to everything in 4.5 m with a
  clear line (enemies 20-140, the player 5-65), and other barrels in range go off 9-12 ticks later (chains).
- **Waves:** `start_wave(n)` queues 3 + 2n robots (24 at most), spawned one every 45 ticks at the spawn pad furthest
  from the player (at most 10 alive). A cleared wave pays 12 reserve ammo, shows "WAVE n CLEAR" for 3 s, then the
  next starts. Score: walker 100 x wave (+50 x wave for a head-shot kill), drone 50 x wave.
- **Juice:** the gun is drawn in the camera's frame (`draw_gun`: bob, sway from looking, kick, a reload dip, pulled
  back when a wall is within a metre so it never pokes through); `G.kick` lifts the view and opens the crosshair;
  hit ticks (white) and kill ticks (red) on the crosshair; `add_pop` for damage numbers, scores and HEADSHOT; a red arrow
  points at whoever hit you (`G.hurt_dir`); the edges of the screen smear and go red (`assets/shaders/hurt.arcshader`); shake through the rig; death sinks the camera.
  Walkers flash white when hit, glow while aiming, char as they die, and blow up.
  0.10.51: `add_flash` (a light that dies away, with a ring on the floor), `G.punch` (field of view kick), `G.roll` (lean into a
  sidestep), `G.dip` (landing), `G.hit_stop` (robots hold still for 4 ticks after a head shot, a combo kill or a barrel; you never
  do), `G.hurt_fx` (colour fringes), flying cases, dust, a heartbeat at 25 health. All of it lives in `G`, so rewinding shows the same.
- **Rumble** (0.10.55): `rumble(heavy, light, seconds)` shakes the pad in use: shots, hits taken, barrels by distance, landing,
  power-ups and the heartbeat. The `rumble` tunable is its strength (0 = off); the options menu sets it.
- **Power-ups** (`POWERS[]`: name, title, colour, ticks): triple shot, blast rounds, rapid fire and rail gun run for 12 to 15 s of a wave and
  stack; DAMAGE +25% (up to 6) and MAGAZINE +6 (up to 4) last the run. Every 4th kill drops a timed one (`DROP_EVERY`); after a
  wave an upgrade falls from the sky, the two in turn. A new one: a row in `POWERS`, and its effect in `fire()`,
  `shot_damage()` or `tick_hits()`; the drop, the beam, the HUD timer and the gun's glow come from the row.
- **Lights out** (0.10.59): every `DARK_EVERY`-th wave (4, 8, ...) `G.dark` runs to 1: the lamps flicker and fail (`flicker`), sun, sky, fog
  and the light grid's strength go down with it in `draw()`, and what is left is the robots' eyes (`draw_eyes`), shots and drops. Night vision
  (`PW_NIGHT`) comes down near the player (`open_spot`) and is the first thing kills drop until you have some; it ends with the wave.
  The grid is always baked with everything lit (`light_baked`).
- **The menu** (0.10.60): `G.menu`; `tick()` stops at it, so everything stands still. ESC or START opens it (`menu_open` lets go of the
  mouse), `tick_menu` draws it with ARC's UI kit. An option is a field in `Options`, a line each in `options_now` and `options_apply`, and a
  widget; change `version` when the struct changes, and older saved ones are left alone. Saved as `options` with `arc_save`.
- **Full-screen shaders** (0.10.58): three small text files in `assets/shaders`, put in `arc_post.shaders` only while they do something, in the
  order goggles, hurt, then `pause.arcshader` (the blur behind the menu). `night.arcshader` (param `on`: the iris): `draw()` raises the exposure while it is on, since a shader can't bring
  back what is already black, lowers it for a shot's flash, and makes robots glow (`heat`). `hurt.arcshader` (params `hit`, `low`) leaves
  the middle clear to aim through. Try numbers live: `shader hurt low 1`; or run with `--hot` and save the file.
- **Combo:** kills within 3 s of each other score x2, x3 ... x5 (`COMBO_TICKS`).
- **HUD:** `draw_hud`; `hud(x, y, px, ...)` takes sizes for a 720-line window and scales them, so it looks the same in full screen. The font
  is Chakra Petch Bold (OFL, `assets/fonts/OFL.txt`; keep that file with it), baked with `tools/font_bake.py TTF assets/fonts --sizes 48
  --sdf --name chakra`. Another font: bake it and change the one `arc_font_load`.
- **Light** (0.10.48; all four are engine features you can use in any game):
  - `arc_set_linear_light` adds light up as real light adds up; `.exposure` in `arc_set_post` is the brightness knob.
  - `arc_set_real_falloff`: lamps fade with the square of the distance, so intensities are higher than before (a wall lamp 11, the
    muzzle flash 6). `L` in `MAP` hangs a lamp on every side of that wall that faces open ground (`add_lamps`): a spot that shines
    down and out, so nothing comes through the wall. Up to 256 lights a frame, pickups, drones and muzzle included.
  - `light_grid`: the sun, sky and lamps bounced off what `draw_level` draws, baked once at the start (`LIGHT_BAKE_MS`: a little
    each frame on the web, where the shade is flat for the first 3 to 4 seconds). Change the sun, `MAP` or the lamps and it
    follows at the next start; for a change while playing set `light_baked = false`. Barrels, robots and the gun are lit by it but
    aren't in it: keep things that move or blow up out of `draw_level`.
  - `.ssao` with `.ssao_ambient`: corners darken in the shade and stay clean in the sun.
  - `arc_set_haze` (0.10.54): dusty air near the ground that the sun and lamps shine through, cut by the walls' shadows. It hides robots
    a little: keep `density` and `lamps` low enough to see one standing under a lamp. The `haze` tunable scales it; 0 leaves it out,
    which is also the first thing to try on a slow machine.
  - A night yard: a dark sky, a dim blue sun, and the lamps do the rest.
- **Assets:** made with Ludo (ludo.ai) and imported with `tools/arc_import.py`:

  | Asset | Import options |
  |---|---|
  | walker | `--height 1.9`, plus `--anim idle.glb walk.glb shoot.glb punch.glb hit.glb death.glb` (rigged mixamo; Ludo presets) |
  | drone | `--height 0.7 --origin centre` |
  | gun | `--yaw 180 --fit-uniform 0.3 0.3 0.3 --origin centre` (the model faced backwards) |
  | crate | `--height 1.3` |
  | barrel | `--height 1.15` |
  | health, ammo | `--footprint 0.6` |

  All use `--texture-size 512`. Walls are cubes with `textures/wall.jpg` (a seamless Ludo tile); the floor is
  `textures/floor.jpg` repeated with `uv_scale`. `wall_height.jpg` and `floor_height.jpg` (0.10.71, made from the colours: brightest of red, green and
  blue, smoothed) give them real depth (`set_relief`; `set relief 0` = flat). The music is Opus (`arc_import.py --music --opus`).
  `assets/manifest.json` records every file; `arc_import.py --manifest --game .` re-imports the models from `art/`.
- **Agent commands** (type them yourself in the console: the key left of 1, with `--console`; new ones go in `command_list` too): `look YAW [PITCH]` (degrees), `fire`, `reload_gun` (`reload` is ARC's own asset reload), `tp X Z`, `spawn_at X Z [walker|drone]`
  (awake at once), `barrel X Z`, `wave N`, `clear`, `health N`, `ammo MAG [RESERVE]`, `freeze` (enemies hold still),
  `power KIND` (take it), `drop KIND X Z [HEIGHT]`, `god`, `restart`. KIND: triple, blast, rapid, rail, night, damage, mag. Mouse look only works while the mouse is captured, so `look` holds in scripted runs.
- **Tunables:** `speed`, `sensitivity`, `fov` (degrees), `damage`, `fire_rate`, `enemy_speed`, `haze`, `rumble`.
- **High score:** kept with `arc_save("best")`.
- **Tests:** `tests/acceptance.md` has a block for each feature: power-ups, drops, light, lights out, being hurt, the menu, options, rumble, mouse look, moving, shooting, ammo, robots fighting back and death, barrels
  and pickups, waves and `state_check`.

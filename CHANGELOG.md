# ARC changelog

Version numbers follow `ARC_VERSION` in `include/arc.h`. Games can check it at compile time.

## 0.12.1 — 2 Jan 2027: jobs on every core in the Windows headless build too (Breach: Front Line)

- `arc_jobs_run` worked on one core in games built with `build.bat headless`, whatever `--cores` said. They now have the same threads as the window build (Linux had them already). Results were right, so nothing else changes.
- `--cores N` prints an `ARC hint` where it cannot be followed (the web has one thread; 32 is the most).

## 0.12.0 — 1 Jan 2027: the game's own rules on every core (Breach: Front Line, gains 3 and 4 of 4)

- **Jobs**: `arc_jobs_run(fn, count, piece, user)` runs a loop of the game's own in pieces on all cores and returns when they are done; `arc_jobs_count()`; `--cores N` to test with other numbers. The pieces are the same on every
  machine, also with one core and on the web, where they run in order. Drawing, sound, `arc_rand_*`, the engine's arenas and `arc_flow_field` inside a job print an `ARC error`, with one core too, so a test finds it.
- **`arc_spatial` searches from several threads**: after `arc_spatial_build` the radius, rect and nearest searches only read. They also keep the lowest ids while searching instead of sorting everybody found, and `_nearest` goes
  outwards and passes cells with nobody wanted. 40,000 units in two armies, each looking for a foe: 60 -> 33 ms on one core, 17 on two. The same answers: 72,000 random searches of each kind against looking at everybody
  (`tests/spatial_check.c`), then again on 1, 3 and 8 threads. Inside the hash there is one more array (4 bytes a cell); in an arena with no room for it everything still works.
- **`arc_flow`: up to 4,096 fields** a grid (256 before), found by their goal without walking a list. **`arc_flow_set_budget(flow, n)`**: at most n fields a tick, first asked first built, side by side on the cores;
  `arc_flow_is_ready`, and `waiting` in the stats. Units of a crowd walk straight toward the goal meanwhile. Without a budget all is as before.
- Building a field takes a third of the time: 280 x 280 cells 6.3 -> 2.2 ms. The fields, and a crowd of 400 over 1,200 ticks, are the same to the last bit.
- Saves of `arc_flow_save` are 4 bytes a field larger; older ones still load.

## 0.11.9 — 1 Jan 2027: materials are sent once (Breach: Front Line, gain 2 of 4)

- **A batch with the same material as the one before it sends nothing** (Direct3D 11, OpenGL, WebGL): no constants filled or mapped, no maps or samplers set. Same means the same settings, so the levels of detail of one model and a
  terrain's pieces count. Direct3D also leaves out textures, buffers and states that are set already. Batches that repeat: terrain sample 60 of 62, plants 41 of 59, animals 56 of 90, Snapshot Isle 29 of 65, FPS template 1 of 10.
- `stats.materials_sent`, `stats.materials_same`; the command `full_shaders` prints them too.
- Pictures are the same: 167 of 167 to the pixel on OpenGL, 166 on Direct3D 11 (the other by 1 step of 255 at most). Four of the picture test's looks followed the real clock and differed a little from run to run; they stand still now.
- Haze: 0.11.8's packed table of steps is taken back. On an RX 6800 XT it made haze with lamps 0.16 ms slower (1.41 -> 1.57 ms at 1080p); the other two changes stay.

## 0.11.8 — 1 Jan 2027: less work for the processor, lighter haze

Nothing to switch on, and the pictures are the same.

- **The draw list is sorted by small keys** (Breach: Front Line, gain 1 of 4): painted, see-through and ordered things no longer fetch whole records to compare them. 60,000 things: 28 -> 6.5 ms on the test machine. The same order
  to the last one, ties included: `tests/sort_check.c` compares 400 random lists with the old sort.
- **Grass out of view is not queued** one by one (`arc_scatter`, `arc_flora`; only what casts no shadow, and not with a reflection plane). The benchmark's meadow: 28,000 -> 9,800 things, 2.9 -> 1.1 ms. `arc_scatter_drawn`
  counts only those queued.
- A level of detail is worked out once a draw, not twice; temporal anti-aliasing marks what moved with a third of the sums; hiding calls no small math functions. Everything at once: 7.6 -> 4.9 ms of processor time there.
- **Haze**: its table of steps takes 64 numbers a pixel instead of 256, the sun's shadow places are worked out once a ray, and (Direct3D) the smoothing reads distances from a small picture of its own. Not timed on a card yet.
- Benchmark: the meadow with the whole mesh shader, to compare.

## 0.11.7 — 1 Jan 2027: short mesh shaders in lit scenes too

- Scenes with **lamps, an environment map, a light grid, wet ground, a world mask or a mirror** now use short mesh shaders as well (Direct3D 11), and so do meshes with a **detail map, hex tiling, parallax** or a level of
  detail that is melting into the next: 1,100 to 2,600 instructions instead of 3,900 (570 to 1,400 without any of these). In the FPS template 10 batches instead of 1, in Snapshot Isle 49 instead of 0.
- There is one version for each set of things that is really on. A game's first start makes the ones it needs on a background thread and keeps them in its save folder; until one is ready the whole shader draws, so nothing
  waits and the picture never changes.
- The picture test has a 12th scene with five things on at once, and again each reason to keep a feature was taken away to see the test fail.
- Benchmark: group `whole`, the same scenes with the whole shader, so both are timed in one run.

## 0.11.6 — 1 Jan 2027: short mesh shaders on Direct3D (Breach: Front Line, 2 of 2)

- **Plain batches are drawn with short versions of the mesh shader** (Direct3D 11), by themselves: five versions (solid, solid with a cut-out texture, terrain layers, see-through, unlit and see-through) of 570 to 1,400
  instructions instead of 3,900. Anything a version leaves out (see `arc_gfx_stats`) is drawn with the whole shader as before. The game's trial: 203 -> 297 frames a second on an RX 6800 XT at 2560x1440 with 1,500 units.
- Which one is decided from the very numbers the shader is given, so a feature cannot be lost by being switched on another way. The picture test draws 30 things with one feature each in 11 scenes, with and without the short
  versions: the same to the pixel; each of the 22 reasons to use the whole shader, taken away, makes it fail.
- `stats.short_batches`; `--full-shaders` and the command `full_shaders on|off` to compare. The first start after an update compiles five more shaders, on threads (a second at most); later starts take them from the cache.

## 0.11.5 — 1 Jan 2027: faster on Direct3D (Breach: Front Line, 1 of 2)

- **Lighter shadow maps** (Direct3D 11): a batch with no holes (no cut-out texture, nothing dissolving) is drawn into the sun's and the lamps' shadow maps without a pixel shader. Shadows are the same; nothing to switch on.
  Measured by the game's trial on an RX 6800 XT at 2560x1440 with 1,500 units: 203 -> 234 frames a second. What has holes is noted when batches are made, so it costs no search.
- **`arc_post.ssao_half`**: ssao worked out at half the width and height, then spread along surfaces and not across edges, so near things leave no halo on far ones. Off by default. All renderers (OpenGL ES without half-float
  targets ignores it). The trial, with a plain upscale: 203 -> 229 frames a second. Drawing quality 1 (0.11.3) uses it.
- A benchmark case, `ambient occlusion at half size`; picture tests for both.

## 0.11.4 — 1 Jan 2027: a game made for fingers

- **Template `touch`, Pocket Putt**: nine holes of mini golf for one thumb, upright on a phone (`build.bat android touch`), the same with a mouse (`build.bat touch`). Pull back anywhere and let go; two fingers turn and
  zoom. It shows what a touch game needs: fingers and mouse through one function, big buttons placed by `arc_safe_area()`, a second finger that cancels, the phone's shake, the back button, scores kept at once. No model files.
  `new_game.py MyGame --template touch`.
- The engine is unchanged. This ends the Android plan (0.10.96 to 0.11.4).

## 0.11.3 — 1 Jan 2027: slower phones

- **Drawing quality**: `arc_set_quality(level)` and `arc_set_quality_auto(fps, lowest)`. Levels 1 to 4 draw the 3D with fewer pixels (85% to 50% of each side) and scale it up, then leave out ssao, soft shadow edges, half
  the shadow map, most of haze's steps; text, UI and 2D stay sharp. Automatic finds the level that holds 60 frames a second, looks up again now and then, and goes back when fewer pixels do not help.
  **On by itself on Android**, 0 elsewhere. The game never sees it: replays and matches stay the same. OpenGL, WebGL and Direct3D 11.
- `--quality N|auto`, the command `quality`, `frame.quality`, a line in the FPS overlay.
- **Android builds pack the models' textures in the phone's own format** (ASTC): a quarter of the memory (Scrap Yard 29 -> 7 MB), a bigger app (5 -> 8.4 MB). Needs numpy and Pillow; `--no-astc`. `tools/phone_textures.py`.

## 0.11.2 — 31 Dec 2026: scripts with loops, and a search, for AI agents

Tools only; the engine is unchanged. Request: `arc-mcp-script-search`.

- **MCP `arc_search`**: finds functions, types, fields, macros, agent commands, flags and the running game's tunables by word. Also in a terminal: `python tools/arc_search.py decal add`.
- **MCP `arc_script`**, only when the server is started with `--scripts`: a Python script with loops plays a fresh headless copy of the game, and what it prints comes back. The jump speed for a 2-tile jump at five
  gravities takes one call and 0.4 s instead of about 45 calls. It is ordinary Python with your rights, not a sandbox, so it is off unless you add the flag. docs/MCP.md.
- The other 18 tools are as before.

## 0.11.1 — 30 Dec 2026: Android games for the store

- **`build.bat android NAME --release`**: a signed `.aab` for Google Play and an `.apk` to try or hand out, a version number that counts up by itself, the names for crash reports, and two pictures for the
  store page. No Gradle and nothing more to install. It makes your release key once, in `.arc\android` of your user folder: **keep a copy**.
- **Icons**: `icon.png` becomes Android's two-layer icon and its start screen; a game without one gets an arc in its own colour. The FPS and Snapshot Isle have one.
- Without a `package` of its own a game is now `com.Arowx.NAME` (was `arc.game.NAME`): remove the older test apps from the phone.
- docs/ANDROID.md: the way into the store, step by step. `tools/arcpng.py`: small pictures in plain Python.
- Checked with Google's bundletool 1.18.3. Nothing has been uploaded to Google Play yet.

## After 0.11.0 (no new version)

- `build test` failed once you had changed the hill of the `scene` sample in the editor: the test now plays a scene of its own (`--scene-name check`).

## 0.11.0 — 30 Dec 2026: ARC games on Android, part 2: at home on a phone

- **Gamepads** by Bluetooth or USB, **rumble** (the pad's, or the phone's own with the on-screen pad), the **microphone** and voice (the phone asks the player), online play that takes its place again
  after another app was in front.
- **The phone's keyboard** comes up for `arc_ui_text` fields, and the panel moves above it. New: `arc_show_keyboard` for text input of your own, `--pretend-keyboard N` to try it on a PC.
- **The camera's notch**: the picture goes to every edge and `arc_safe_area()` knows where the notch is; it follows when the phone is turned round.
- Sample `phone`: all of it on one screen (`build.bat android phone`).
- Fixed: touching one of ARC's UI panels made the on-screen gamepad go away for good. And what the UI kit reads no longer adds buttons to it.
- Tried on Android 11 in an emulator, with a made-up gamepad, and an online match with Linux. 0.10.96 has been played on a Pixel; this release not yet.
- To come (part 3): icons, signing for Google Play, settings for slower phones, a touch template.

## 0.10.99 — 30 Dec 2026: ./build.sh fuzz

- **`./build.sh fuzz [SECONDS]`** (Linux, clang) feeds every file reader, every network message and the relay with damaged input, under sanitizers, and keeps an input that fails. 20 targets,
  a minute each unless told; `--only client,relay`, `--run TARGET FILE`. Not part of `build test`.
- What it found is fixed, with checks in the self-test: damaged JPEG and QOA files, cut-short old replays, online entries from players there cannot be, a match partner with an impossible clock.
- Good JPEG files give the same pixels as before. One that claims more than 4096 pixels a byte is refused.

Update your games when convenient; the relay gets one more check, no hurry with it.

## 0.10.98 — 30 Dec 2026: a firmer relay, and coming back to a match

**Update the relay** (docs/RELAY.md, "Updating it"). Games already out keep working with it as before.

- **Coming back to a started online match** now needs the key ARC keeps in the player's save folder: a crashed game takes its place again by itself. Anyone else who gives the name is let in only if the
  host says yes. ARC shows the question (click or tap: keys don't answer it); `arc_net_ask` and `arc_net_answer` let a game ask in its own way. Both sides need 0.10.98, the relay too.
- The relay limits what one address can make it do and keep: `--max-out-mb` and `--ask-wait` are new. Room codes can't be worked out from earlier ones.
- LAN games: the host's shuffles and session numbers use the system's random numbers.

## 0.10.97 — 30 Dec 2026: sturdier with damaged files

- Pictures (PNG, QOI), meshes, sounds (QOA, WAV), fonts, animations and panoramas: a damaged or cut-short file is refused, in web builds too. Good files load as before.
- Online: reports and pings with impossible numbers are ignored. Shaders: `*=` on a bool is an ordinary mistake with a message.
- tests/damaged_files.c runs the new checks with a sanitizer, by hand.

Update your games when convenient; nothing in them needs to change.

## 0.10.96 — 29 Dec 2026: ARC games on Android, part 1: they run

- **`build.bat android NAME`** builds a game as an app, puts it on the phone that is plugged in, starts it and shows what it prints. No Gradle and no Java: Google's NDK and four of the
  SDK's tools, run by `tools/android_build.py`. Needs Android Studio with the NDK, once; `--check` says what is missing. **docs/ANDROID.md** has the rest.
- `src/plat_android.c`: OpenGL ES 3 (the web's renderer), touch, keys, sound (AAudio), assets straight from the package, saves in the app's folder, full screen. Leaving and coming back
  keeps the game where it was; the back button is ESC. Android 8 and later, 64-bit.
- **An on-screen gamepad**, `arc_set_touch_pad`: on phones by itself. It shows a stick and only the buttons your game reads, so a game with gamepad support plays on a phone unchanged; one that
  knows only the keyboard gets a stick for W A S D or the arrows, and SPACE. `arc_touch_pad_label(ARC_PAD_RT, "FIRE")` names a button. On the web with `ARC_TOUCH_PAD_ON`.
- The FPS and Snapshot Isle have named buttons.
- Tried: Android 11 in an emulator (drawing, touch, saves, leaving and returning, the back button). Not yet: a real phone, its speed and its sound.
- To come: gamepads, the phone's keyboard, rotation and the notch, rumble, the microphone (part 2); icons, signing for Google Play, settings for slower phones (part 3).

## 0.10.95 — 29 Dec 2026: distant wolves have a body and four legs again

- **Fix** (Allan: "the wolves turn to stick legged blocks at distance?"): the wolf's far version had lost half its surface, all but one leg among it. Its mesh is tangled, and the
  simplifier spent its 700 triangles on the tangles. `tools/animal_import.py` now measures what is left and gives such a mesh more (the wolf: 1007); the other ten were sound.
- `arc_animal_model` does not use a far version that has lost more than a quarter of its near one's surface, and says so.
- A long lens counts: through the zoomed camera animals stay in their near version for as long as they look near.

## 0.10.94 — 29 Dec 2026: a wake, spray, and somebody at the wheel

- **`arc_wake_*`**: what a boat leaves on the water. Foam along the two waves its bow throws out, churned water behind the stern that thins into lace, on any `arc_water`
  and riding its waves; spray off the bow, more when it meets a wave. Three calls: create, tick, draw. **`arc_water_splash`** throws up drops and mist anywhere.
- **Snapshot Isle** (Allan: "could the boat generate a wake and foam and particle splashes and the third person view show a character. The tent interior has a very odd
  texture?"):
  - the photographer stands at the wheel and leans into the turns; the wheelhouse is tall enough for him now ("the boat cabin is too short");
  - **V** shows him from behind on foot too: walking, running, creeping, swimming. Raising the camera goes back to your own eyes;
  - feet in the shallows, strokes and jumping over the side splash;
  - the tent's inside is plain canvas with a laced back door, on level ground, with a groundsheet, a bed, a chest and a lamp, and you can walk in.
- Acceptance: `third 0..1`; `game.wake`, `game.spray`, `game.third`.

## 0.10.93 — 29 Dec 2026: the scene editor can move the game's own things

- **Fix** (Allan: "the ball is not in the scene list so when I got it stuck under the ramp I could not remove it or reposition it"): the ball belongs to the running game,
  so the editor did not know it. `arc_scene_edit_desc.live` hands the editor such things: they stand at the top of the list as "in the game", their mark shows through
  walls, and they can be dragged onto whatever is under the pointer, moved with the arrows, dropped, or fetched with **Bring here**. CTRL+Z puts one back. They are never
  saved with the scene, and cannot be deleted.
- The `scene` sample has its ball there, and **R** puts it back at the start. Snapshot Isle has you and the boat there.
- Agents: `scene select|set|drop|focus ball`; `dump` has `scene.live`.

## 0.10.92 — 29 Dec 2026: how the scene editor feels in the hand

- **What a click would take lights up**, in the view and in the list. Click again in the same place for what is behind it. Drag over the ground for a box round several
  (SHIFT adds).
- **Look round a thing**: ALT + drag. ALT + pulling an arrow leaves the thing and pulls out a copy.
- **Handles**: small squares move along two axes at once; the one under the pointer lights up; World or Local axes (L); a drag says how far or how many degrees.
  ESC or the right button puts it back.
- **Snapping you can set**: 0.1 to 5 m, 5 to 90 degrees (the two values in the bar), with the grid drawn while you drag. **Tilt** (T) leans things with the slope they stand on.
- **A brush for plants**: a size and how many; hold and paint, never on top of each other. SHIFT wipes what the brush covers of that plant. One undo a stroke.
- **The relay says which ARC it is**, and whether it carries voice: `ARC relay (protocol 2): 0 rooms, 1 connections, ARC 0.10.92, voice on`. docs/RELAY.md has how to
  update one: it is two files.
- Agents: `scene snap|local|tilt|brush`; `dump` has `scene.hover`, `scene.tell`.

## 0.10.91 — 29 Dec 2026: animals placed in the scene editor live in the game

- **Fix** (Allan: "sheep and animals are not saved when you place them save and play"): they were in the file, but only the editor showed them. The `scene` sample and
  Snapshot Isle now bring them to life, where they were put and facing the way they were turned; on the island they can go in the album.
- `arc_fauna_desc.scene`: one line gives a game its placed animals (up to 256 groups in all); `arc_fauna_stale` says when to make them again after an edit.
  A game without an `arc_fauna` shows them standing.
- An animal put down is now one animal; set `count` for a herd, `range` for how far it wanders.

## 0.10.90 — 29 Dec 2026: the scene editor gets a proper face

- **New panels** (Allan: "needs better ui/ux"; after what Unity, Unreal and Blender do): its own readable font, icons and colours, whatever the game's UI looks like;
  tools along the top, what can be added on the left, the scene and the selected thing's values on the right.
- **Pictures of what you can add**, made from your own models, with a search over everything and a tab of what you used last. Click one and then the ground, or drag it in.
- **A list of everything in the scene**: find, select (SHIFT, CTRL), double-click to go there, an eye to hide something while you edit. It follows what you click in the view.
- **Numbers you can drag** (SHIFT fine, CTRL in steps) or type, sums too; TAB to the next. X, Y and Z in the colours of the arrows. Sizes change together unless
  unlinked. With several things selected a drag moves each by as much, and values they do not share say "mixed".
- A colour picker for tints, lights and your own `ARC_FIELD_COLOR` fields; choices as a list instead of `< >`; sections that fold.
- **The bottom bar says what the keys do now**, and what the pointer is on.
- Next (0.10.91): the feel of it: highlight under the pointer, box select, orbit, better handles, snapping steps, a brush for plants.

## 0.10.89 — 29 Dec 2026: a scene editor

- **Put things where you want them, in the running game**: F2 stops it, you fly round (right mouse + WASD), pick a model, plant, lamp, shape, herd or one of the game's
  own kinds on the left and click where it goes. Click a thing to drag it over the ground, or use the arrows, rings and boxes (W E R); exact numbers, tints and
  fields on the right. Several at once, copies, snapping, undo, painting a row of trees by dragging. CTRL+S saves, F2 plays on in it at once.
- **`arc_scene`**: the file behind it, a line of text a thing, easy to read, compare and write by hand. `arc_scene_draw`, `arc_scene_solids` (its bodies in the physics),
  `arc_scene_ray`, `arc_scene_next(scene, "spawn", 0)`, fields and settings of your own; followed while the game runs with `--hot`.
- `arc_scene_edit`: one call in init(). It works over the game's own picture, so land, light and weather are the real ones. Left out of `web-lean` builds.
- Agents: `scene add model 3 ground 5 file=assets/meshes/crate.arcm turn=90`, `scene set`, `scene save`, `scene` in dumps.
- Sample `scene`: a ball, coins and a ramp to rebuild as you play (`build.bat scene`). Snapshot Isle has a jetty placed with it, and F2 with `--dev`.

## 0.10.88 — 29 Dec 2026: Snapshot Isle: swimming, and an album that is kept

- Template `outdoors`: walk into deep water and you swim, carried by the waves, slower and without the camera. E boards the boat from the water, and out at sea
  it puts you over the side. The album, its pictures too, is still there the next time you play; Restart empties it. Animals get out of a slow boat's way.
- `arc_target_read`: what a render target holds, as pixels. `arc_image_encode_jpeg`: a picture as JPEG in memory. Together with `arc_save` a game keeps
  photographs, thumbnails for saved games or maps, on the web too.
- Fix: on the web, templates started without a name of their own no longer share their saves: they use the page's name.
- Fix: a replay no longer removes the player's own saves (`arc_save_remove`).

## 0.10.87 — 29 Dec 2026: live voice between players (voice chat, part 2 of 2)

- **`arc_net_voice_*`** (#87): the players of an online room talk, up to 16, Windows, Linux and web mixed, in the lobby and in a match. The game says each tick who
  hears this player; nobody else gets a packet. Volume, left / right and mute for each player, a "talking" mark, `ARC_BUS_VOICE`. **Needs a 0.10.87 relay**;
  an older one says unsupported and the match plays on. Games already sent out work with the new relay.
- Voice is encrypted between the players: the relay copies packets it can't read. `docs/RELAY.md`, "Voice".
- The match goes first: voice waits behind it, and is dropped rather than late. Lost packets are filled in, the buffer fits itself to the network.
- Outside the game: not in the commands, inputs, recordings, state or hashes. A room where nobody opens a microphone has the traffic it had.
- `arc_mic_set_gain` for quiet microphones. `--real-time` (headless by the clock), `--audio-out FILE.wav` (what `--audio-sim` mixes), relay option `--no-voice`.
- Sample `netarena`: hold V to talk. Tests: `tests/voice_test.py`, `--web` with the browser's fake microphone.

## 0.10.86 — 29 Dec 2026: the microphone and speech (voice chat, part 1 of 2)

- **`arc_mic_*`**: the player's microphone on Windows (waveIn), Linux (ALSA) and the web (getUserMedia, with the browser's echo and noise removal), as mono
  48 kHz sound with a level for a meter. Off until the game opens it; says when it was refused, is missing or can't be had. No new libraries.
- **`arc_speech_*`**: speech packed into 32 kbit/s or whatever you choose from 12 to 128, 20 ms at a time, with ARC's own encoder. The frames are standard Opus
  (CELT); packets are always the same size. A lost packet is filled in from the voice before it.
- `--voice-mic tone:440` or `--voice-mic FILE.wav`: a pretend microphone for tests, headless too. `mic` in dumps.
- Sample `mic`: hold SPACE, talk, let go and hear yourself as others would, with the size and the losses you choose.
- Next (#87): sending it between players of an online match.

## 0.10.85 — 28 Dec 2026: the outdoors template, Snapshot Isle

- **`--template outdoors`** (`build.bat outdoors` to try it): an island to explore on foot and by boat, photographing all ten kinds of animal. Animals notice
  you by how you move, so creep; pictures get one to three stars for size, place and calm, and go into an album with hints. Day and night, weather that turns,
  waves that follow the wind, calls that lead you to the animals, menu, options and gamepad. It uses everything from 0.10.76 to 0.10.84 in 365 lines.
- **No smear after a camera cut**: with `taa` on, a teleport, a respawn or a switch to another camera starts the picture afresh instead of mixing in the old view
  for some frames. ARC notices by itself.
- `arc_fauna_scare` with a negative radius: so many times what each kind allows (-0.3 creeping, -1.3 running).
- Fixed: `arc_land_paint` with snow -1 ("none") put patches of snow on the green, alpine, snow and volcanic looks.
- Fixed: `build.bat web` / `build.sh web` with a template or a sample put its own assets in the wrong place, or (Windows) nowhere.

## 0.10.84 — 28 Dec 2026: your own animals

- **`arc_animal_models(folder)`**: animal models instead of ARC's simple bodies. No skeleton or animation needed: ARC finds legs, neck, head, tail and wings from the
  shape, and walks, gallops, grazes, flies and swims them. `arc_animal_model` for a single mesh, `arc_draw_animal` to draw one yourself. Missing kinds stay ARC's own.
- **All ten kinds made with Ludo**, a stag too, in `samples/animals/assets/animals` (1.8 MB): copy the folder into a game. A light version is drawn far away.
- **`tools/animal_import.py`**: turns a .glb the right way round, straightens its back, sizes it, lightens the texture and makes the far version.
- `build.bat animals` uses them; `plain 1` in its console shows ARC's own bodies.

## 0.10.83 — 28 Dec 2026: animals

- **`arc_fauna_create`**: deer, sheep, cows, horses, wolves, rabbits, gulls, crows, ducks and fish that live on a terrain, made and moved by ARC without files. One
  call puts in what suits the country, or say which, how many and where. Herds graze and wander, crows feed and take off, gulls circle, ducks ride the waves, fish
  keep in shoals; they stay out of water, rivers and tree trunks and off cliffs. Deer, sheep and rabbits run from wolves.
- **`arc_fauna_scare`**: those near run or fly, and their neighbours after them. `arc_fauna_ray` and `arc_fauna_remove` for hunting and fishing, `arc_fauna_animal` for
  everything else, `arc_fauna_save` / `_load` for rewind and saved games. The same on every machine; 100 animals cost about 0.02 ms a tick.
- `arc_animal_make`, `arc_animal_pose`: one animal to move yourself (a horse to ride, a farm's cow).
- `build.bat animals`: five countries, and every kind in a row (6).

## 0.10.82 — 28 Dec 2026: rivers and the sea

- **`arc_river_create`**: streams found from where a landscape's rain gathers, the longest first, tributaries joining. Each cuts a bed that only runs downhill
  and widens into an inlet where it meets the sea or a lake, which comes in and takes over. Steep places run fast and white; the pattern moves with the water.
- **`arc_water.swell`**: waves with a real shape, seen against the horizon, smaller in the shallows, with breakers that follow the shore in and foam on the
  crests. `arc_water_wind` sets it all from the wind, calm to storm. 0 (the default) is flat water, as before.
- **`arc_physics_float`**: everything dynamic floats by its mass and size, bobs, tips, and drifts down rivers. `arc_water_at` and `arc_river_at` tell a game
  the height, slope and flow anywhere; `arc_water_float` places a boat without physics. The same on every machine, so online games can use it.
- `build.bat sea`: an island, valley, mountains and a lake; E and Q change the wind, B throws things in, F rides down a river. Benchmark case "the sea".

## 0.10.81 — 28 Dec 2026: far trees are pictures of themselves

- **`arc_mesh_set_cutout`**: a mesh far away as a flat cut-out, photographed once from 16 sides at 3 heights. Because the picture is taken of the mesh, it
  matches it; the mesh melts into it, and one side into the next, so nothing swaps in a single frame. Sun, lamps, shadow, wet, snow and wind treat it as the
  mesh, and the mesh's own shadow stays. For your own trees, rocks and houses too.
- ARC's trees, bushes, ferns and reeds use it instead of the coarse versions that did not match. A wood in view: 209,000 triangles instead of 335,000.
- Making a tree takes longer (0.1 to 0.2 s each here on two cores), as its pictures are taken then.
- `build.bat plants` and `land`: C shows every plant as its cut-out.

## 0.10.80 — 28 Dec 2026: trees no longer jump

- Wind, water, clouds, rain, haze and scrolling textures moved once per game tick (60 a second): on a 144 Hz screen that was a stutter. They now
  move with every picture drawn, as `draw(alpha)` does.
- A plant's simpler versions had their leaves and branches in other places than the full one. All versions now share one shape, and one melts into
  the next over a stretch of the way instead of swapping: `arc_mesh_set_lod_fade` (on for ARC's plants, for any mesh with levels of detail).
- The samples `day`, `plants` and `land` drew their camera once per tick too; they now draw it between ticks, with the mouse as it is at that moment.
- Plants and floras look a little different from the same seed in 0.10.79 (branches and leaves; where they stand has not changed).

## 0.10.79 — 28 Dec 2026: landscapes

- **`arc_land_create`**: a finished terrain in one call: hills, mountains, a river valley, a lake among mountains, an island, a canyon or dunes. Running
  water shapes it: rivers cut the valleys and leave the ridges. The same seed gives the same land on every machine, so online games can send the seed.
- **Coloured by height and slope**: grass or sand, earth and shores, rock on steep ground, snow up high, darker hollows, layers in the rock. Six looks
  (green, alpine, tropical, desert, snow, volcanic) with textures made to match. `arc_land_paint` does it for a game's own heights.
- `arc_land_heights` gives only the heights, and how much rain runs through each place. Level places for houses (`flat`), wear, height and size to choose.
- **`arc_terrain_road`**: a road or path along points: level across, gentle along, painted.
- **Cliffs without stretched textures** (`arc_terrain_desc.cliffs`, `arc_material.splat_cliffs`; on for made landscapes).
- `build.bat land`: keys 1 to 7, N for the next seed, L for the next look; "a canyon" in the benchmark.

## 0.10.78 — 28 Dec 2026: plants

- **`arc_flora`**: a terrain's plants in one call: meadow, woodland, pinewood, tropical or dry. Trees in groups with clearings, bushes and ferns between
  them, grass and flowers, reeds along the water; circles can be kept free for houses and roads. `arc_flora_tree` gives each trunk's place and thickness.
- **`arc_plant_make`**: ten kinds of plant made from a seed, no files needed: grass, flowers, reeds, fern, bush, broadleaf, birch, conifer, palm, dead
  tree. Colours, height and fullness can be set. Each has two simpler versions that take over further away.
- **Wind** (`arc_set_wind`, or by itself with `arc_weather`): plants bend in gusts that travel over the ground, their shadows too, and grass bends away
  from the player's feet (`arc_push_plants`). `arc_mesh_set_sway` does it for a mesh of the game's own.
- `arc_scatter_desc` can place copies in groups (`clump`) and leave circles free (`keep_off`); 96 scatters instead of 32.
- Weather on plants: snow lies on leaves without burying them. Wet ground shines a little less than in 0.10.77.
- `build.bat plants` is a walk through all of it; "a meadow" in the benchmark.

## 0.10.77 — 27 Dec 2026: weather

- **`arc_weather`**: clear, cloudy, overcast, fog, drizzle, rain, storm, snow, blizzard. `arc_weather_change(&w, ARC_WEATHER_STORM, 20)` moves to one over
  20 seconds, `arc_weather_tick` in tick, `arc_weather_draw(&w, &day)` in draw instead of `arc_set_day`. Streaks of rain with splashes where they land,
  drifting snow, wind, thicker clouds and fog, forked lightning that lights the scene, thunder that comes later the further away it struck, and sounds of
  rain and wind; no files needed.
- **Wet and white ground** (`arc_set_wet_snow`, or by itself with `arc_weather`): surfaces darken and shine, puddles form on level ground with rings from
  the drops, and dry afterwards; snow settles on what faces up and melts. On every lit solid mesh and terrain, with no work on the game's models.
- **Shelter**: up to 8 dry boxes (houses, porches, tunnels) where no rain falls, nothing gets wet and it sounds muffled; `arc_mesh_set_weather(m, false)`
  keeps a mesh dry. Lightning flashes can be dimmed or turned off (`.flash`).
- It is all in the game's struct: it saves, and the same steps give the same storm on every machine. `build.bat day`, keys 1 to 9; `frame.weather` in the dump; "rain" in the benchmark.

## 0.10.76 — 27 Dec 2026: sky and time of day

- **`arc_set_day(&day)`**: a whole sky from the hour. Sun, moon with phases, stars that turn, a faint Milky Way, drifting clouds from a few to overcast, and
  the light that goes with them: sunlight, moonlight, ambient light, fog in the horizon's colour. Shadows, haze, reflections, water and light grids follow.
- The game keeps the hour, so it saves, replays and goes online like any other number. `arc_day_now(&day).night` goes from 0 to 1 at dusk, for street
  lamps and windows. Height of the sun, wind, moon, brightness by night and more can be set; everything left 0 is sensible.
- Every renderer and the web, the same picture. `build.bat day` shows it: a village by a lake, a day in two minutes. `frame.day` in the dump; "sky with
  clouds" in the benchmark.

## 0.10.75 — 27 Dec 2026: web builds without what the game does not use

- **`build.bat web-lean`** (`./build.sh web-lean`, and in every game's own script): `web-small`, minus the parts of ARC the game does not use (#83). It
  reads the game's code and assets and leaves out developer tools, networking, the level editor and sound formats nothing needs. Code to download:
  FPS template 467 KB (`web`), 368 (`web-small`), **260**; the demo 447, 346, 225; a game that only draws 312 (`web-small`), 153.
- It says what it left out and why it kept the rest. `WEB_KEEP="net opus"` keeps more; `WEB_LEAN=1` does it for `web` and `release`. A game that calls a
  part that isn't there doesn't build, and the message names the function.
- The switches work in any build: `ARC_NO_AGENT`, `ARC_NO_SOFT`, `ARC_NO_NET`, `ARC_NO_EDITOR`, `ARC_NO_OPUS`, `ARC_NO_MP3`, or `ARC_LEAN` for all. Without
  them nothing changes. Sizes for each are in docs/WEB.md.

## 0.10.74 — 27 Dec 2026: smaller web builds

- **`build.bat web-small [game.c]`** (`./build.sh web-small`, and in every game's own script): the web build with about a fifth less code to download. The
  FPS template goes from 467 to 368 KB (Brotli), the demo from 447 to 346 KB. Drawing speed is the same here; physics about 10 to 20% slower. In a game,
  `WEB_SMALL=1` does it for `web` and `release` too; existing games get it with `new_game.py GAME --update-scripts`.
- ARC's JavaScript now survives the Closure compiler (#83). It stopped at `localStorage`, and with that worked round the build ran **without sound or
  page commands**: Closure had renamed the calls. `web/externs.js` lists the names it must leave alone; a game with its own JavaScript can add one.
- Checked in Chromium: sound, saves, key labels, packs, image loading, online matches (turn-based and real-time) against desktop builds.
- Fixed in the tests: the determinism check's terrain scenario read a variable nothing had set after a ray that missed.

## 0.10.73 — 27 Dec 2026: open a web page from a game

- **`arc_open_url("https://...")`** opens the player's browser: "Play on itch.io", "Rate it", credits, a Discord invite (#82). Web: a new tab, also in a
  game embedded in an itch.io page; if the browser refuses, it opens at the player's next click, tap or key. Windows and Linux: the default browser.
- Only `https://`, `http://` and `mailto:` addresses; it lets go of a captured mouse first; a held key opens one page.
- Headless runs and replays open nothing. They print `ARC url ADDRESS`, and `url_opened` and `urls_opened` are in the dump, so a check can test a button's
  link. Agent command: `open_url ADDRESS`.

## 0.10.72 — 27 Dec 2026: many lamps, and haze with lamps, cost less

- **Haze with many lamps is several times faster.** It worked out every lamp at every step along every ray; now each lamp only at the steps inside its reach.
  Here (OpenGL on a processor, no graphics card) haze in the benchmark's "everything at once" went from 676 to about 150-220 ms. The picture is the same.
- **Lamps behind the camera cost nothing now.** A lamp whose reach came anywhere behind the camera was put on every tile of the screen, even one wholly
  behind you; now only where it can light something. Haze also shows all of a tile's lamps, not just the first 24.
- `--only town,all` works from PowerShell too, in `bench` and `test` (it splits words at commas; the second was refused).
- `build.bat bench` ends with a new table: with everything on, what leaving each feature out saves. That is how this was found.

## 0.10.71 — 27 Dec 2026: parallax mapping, textures with real depth

- **Parallax mapping:** give a texture a height map and its relief has depth as you move past it: mortar sinks in, cobbles stand up and hide what lies
  behind them, potholes have sides. `arc_material.height_depth` is how deep (in repeats of the texture), `height_shadow` lets the relief shade itself
  from the sun. On all renderers and the web. No triangles are added, so outlines and corners stay straight; it fades out by itself far away.
- `arc_texture_with_height` puts a height map into a normal map, or makes the normal map from it. `arc_texture_height_from_color` guesses heights from a
  colour picture that has none.
- Importing models: `arc_import.py car.glb --relief heights.png --relief-depth 0.05 --relief-shadow 0.6` (also `mesh2arcm.py`). Texture compression keeps
  the heights (BC7).
- **Fixed: fine stripes in the shadows on every mesh with a normal map.** Sun and lamp shadows were looked up along the bumpy normal instead of the
  surface's own.
- The FPS template's walls and floor have real depth; `set relief 0` in the console is flat, to compare. New sample: `build.bat relief`. The benchmark
  has a case for it, "relief on every house".

## 0.10.70 — 27 Dec 2026: temporal anti-aliasing stays sharp up close

- **Near things no longer go soft with `arc_post.taa`** while you run, turn or carry something (a gun). What moves with the camera is joined with where it
  was on the screen; things that move take more of the new picture; and what a near wall has just uncovered shows no trail of it.
- The benchmark has a second anti-aliasing test for exactly that, close up and moving: error 6.42 before, 2.93 now (fxaa 3.29); detail kept 0.91 before,
  0.99 now (fxaa 0.98). Results tables have both tests.

## 0.10.69 — 27 Dec 2026: a benchmark, and temporal anti-aliasing

- **`build.bat bench`** (`./build.sh bench`): one small town, ARC's features switched on one at a time: shadows, lamps, haze, ambient occlusion,
  water, crowds of meshes, particles, physics, each kind of anti-aliasing. It gives frame rate, the graphics card's own time and what each feature adds,
  keeps every run in `bench/results` and says what got slower or faster than last time. `--quick`, `--only aa,light`, `--size`, `--note`, `--list`.
- It also **measures how good each anti-aliasing looks**: against the true picture (drawn 4 x 4 times as large), how far off and how much shimmer.
- **Temporal anti-aliasing:** `arc_post.taa = true`, `taa_sharpen`. Each frame is drawn a fraction of a pixel to the side and joined with the ones before it.
  On all renderers and the web. In the benchmark's scene it takes 45% off the error and 59% off the shimmer; fxaa takes 17% and 34%.
  Mesh textures get sharper with it. ARC finds the meshes that move by themselves and joins strictly there, so they leave no trails.
- `arc_set_gpu_timing`, `stats.gpu_ms` and `stats.gpu` (the card's name); the FPS overlay shows the card's time.
- The FPS template uses it: `set taa 0` in the console goes back to fxaa, to compare.

## 0.10.68 — 27 Dec 2026: shadow culling

- **Shadow maps draw only what can cast into the picture**, by itself, for the sun (each slice) and for lamps (each face): a mesh outside
  that part of the map is skipped, and so is one whose shadow falls nowhere in view. A lamp whose reach is out of view draws no shadow map.
  The picture is the same; in test scenes with a sun and lamps nine in ten shadow draws go.
- `stats.shadow_casters`, `stats.shadow_skipped`, also printed by `cull`; `cull off` draws everything, to compare.

## 0.10.67 — 27 Dec 2026: culling

- **What is outside the view is no longer sent to the graphics card**, by itself, for every mesh, posed ones too. Things left out still
  cast their shadows.
- **What walls hide can be left out too:** `arc_set_occlusion_culling(true)`. No rooms, portals or baking: the biggest solid meshes near the
  camera are drawn into a small depth picture on the CPU each frame, and whatever lies wholly behind them is skipped, the same on every
  renderer and never a frame late. The FPS template uses it: a typical view there draws a third of the triangles.
  `arc_mesh_set_occluder` for a mesh ARC judges wrongly.
- `stats.out_of_view`, `stats.hidden`; `stats.triangles` counts what is in the picture. The `cull` command prints them, `cull off` / `view` / `on`
  to compare.
- The self-test stopped at frame 10, so a dozen older checks planned for later frames never ran. They do now.

## 0.10.66 — 27 Dec 2026: drifting

- **Vehicles drift.** The handbrake in a bend with the throttle down starts it, the throttle keeps it going, and letting go straightens the
  car. Steering into the bend takes the back further round, steering against swings it to the other side, so drifts can be linked.
  `arc_vehicle_desc.drift` sets the angle (below 0: none), `arc_vehicle_state.drift` gives it for scores. Driving without the handbrake
  is as in 0.10.65. Replays with the handbrake play differently.
- `samples/drive` shows the drift angle.

## 0.10.65 — 27 Dec 2026: faster tests, vehicles that hold the road

- **`build.bat test` and `build.sh test` use every core** and compile the engine once instead of about 28 times: about 20 minutes became
  under 3 on a two-core machine. A failure no longer hides the checks after it; each job is one line on the screen, and
  everything goes to `build/test.log`. `--only WORDS`, `-j N`, `--list`. One script for Windows and Linux: `tools/run_tests.py`.
- **Vehicles no longer spin when you lift off or brake in a bend** (found by driving them). Stability control catches a slide, as in real
  cars (`arc_vehicle_desc.stability`: 1 by default, less for drifting, below 0 for none; `.no_assist` turns it off too); the
  handbrake still breaks the back loose. The engine and brakes leave the tyres enough grip for the bend, full steering asks for what the
  ground under the wheels gives, and it comes on over a fifth of a second. Replays with vehicles from 0.10.63 and 0.10.64 play differently.
- `samples/drive`: more grip for the car and the buggy.
- `arc_check.py -j N` plays a file's blocks side by side; `warn_check.py -j N`.

## 0.10.64 — 26 Dec 2026: animation extras

- **Characters moved by their own walk**, so their feet stay where they are put down. `arc_anim_root_motion` takes the travel (and turn) out
  of clips that walk away, or with `ARC_ROOT_FEET` reads it off the planted foot of clips that walk on the spot. `arc_animator.travel`
  holds each tick's step through blends, fades and loops; `arc_travel_apply` adds it. Same on every machine. `arc_anim_walk_speed` gives
  the speed that fits a clip, for games that move characters themselves.
- **One set of moves for every character.** `arc_anim_add_clips(orc, human, "walk, attack", NULL)` puts clips on another skeleton: joints are
  matched by name (mixamo, Unreal, Blender and like styles, or a list you give), arms-out and arms-down models both work, and the
  hips move in proportion to the legs.
- **Faces.** Morph targets (blend shapes, shape keys) come in with `mesh2arcm.py`, by name, sparse ones too: `arc_mesh_set_morph(m, "smile", 0.7f)`.
  They work with skeletons and several materials, and `arc_mesh_add_morph` makes them in code. `arc_mesh_copy` gives a character a face
  of its own with the same textures. Weights are set by the game; facial animation clips in a file are not read.
- `mesh2arcm.py` reads sparse accessors, marks a clip that walks away as looping when its pose comes round, and has `--no-morphs`.
- `samples/cast`: an orc, a goblin and a knight with no animations of their own share one skeleton's moves, round three toy heads.

## 0.10.63 — 26 Dec 2026: vehicles

- **Cars, trucks and buggies on sprung wheels.** `arc_physics_add_vehicle` puts 1 to 8 wheels on a body, `arc_physics_drive(w, car, throttle,
  steer, handbrake)` drives it. Springs, engine, brakes and tyres with a limit: it leans, slides, spins on the handbrake, jumps,
  rolls over kerbs, stands on a slope by itself, and pushes what it hits. Six numbers left at 0 give an easy car.
- `arc_physics_wheel_matrix` to draw the wheels, `arc_physics_vehicle` (speed, slide, gear and revs for the sound), `arc_physics_wheel`
  (what each wheel stands on, load, slip), `arc_physics_wheel_grip` (mud, ice).
- `samples/drive`: a car, a six-wheeled truck and a buggy on hills, a road, grass and ice, with ramps, crates, barrels and rocks.
- The same bits on every platform; saved by `arc_physics_save`. Worlds without vehicles run and save exactly as in 0.10.62.

## 0.10.62 — 26 Dec 2026: any convex shape in the physics

- **`ARC_SHAPE_HULL`**: rocks, wedges, ramps, barrels, dice and broken pieces fall, roll, stack and slide by their real shape, against every
  other shape, planes and level triangles. `arc_hull_from_mesh(m_rock, scale)` or `arc_hull_create(points, n)`, then `.shape` and `.hull`
  in the body. Mass, balance and spin come from the shape. `arc_hull_mesh` gives a mesh of it to draw.
- A detailed model is simplified to at most 32 corners. Hollows are filled in: use several hulls for a table or an arch.
- They slide over the seams of a triangle floor without catching, also where tiles only nearly meet (half a millimetre).
- `arc_physics_center`: a body's centre of mass. A hull's position and matrix are its model's own origin and axes.
- As deterministic as the rest: the same bits with gcc, clang, MinGW and WebAssembly. Worlds without hulls run exactly as before; a
  `arc_physics_save` made by an older ARC no longer loads (bodies grew by a field).
- `samples/physics`: rocks and wedges on the ramp, H drops more.
- Fixed: a world where many touching bodies slept at once could read a contact from memory just given back (a rare crash).

## 0.10.61 — 26 Dec 2026: several materials in one model

- **A model keeps its materials.** `mesh2arcm.py` and `arc_import.py` now give a glTF model one *part* for each material that looks
  different: its own texture (at its own size, repeating as it should), metal, roughness, maps and glow. Before, everything was packed
  into one. Materials that differ only in plain colour still share a part. `--one-material` packs as before (one draw call).
- **Glass.** A glTF material set to blend with an alpha below 1, or with transmission, is see-through in the game. Before, it was cut
  away. In code: `arc_mesh_set_opacity`.
- **Every part goes along** with everything done to the mesh: all draw calls, animation, LODs, static batches, instances, shadows, rays,
  collision, navmeshes, physics, bounds, background loading and hot reload. No game code changes.
- `arc_mesh_part_count`, `arc_mesh_part`, `arc_mesh_find_part(m, "glass")`, `arc_mesh_add_part`, `arc_mesh_opacity`.
- Models already imported stay as they are; import them again to get their parts. Models with one material convert to the same bytes.
- An older ARC reading a file with parts draws its first part only.
- Fixed after the release: `build.bat test` failed on a PC without Pillow. `mesh2arcm.py` now says so when a textured model needs it.

## 0.10.60 — 26 Dec 2026: a pause and options menu in the FPS template

- **ESC or START opens a menu** in Scrap Yard, with the game standing still and out of focus behind it: resume, options, restart, quit
  (the last two ask first). By mouse, keys or gamepad.
- **Options, kept for the next run:** look speed, invert, field of view, effects and music volume, screen shake, rumble, dusty air, full
  screen, vsync. What the command line sets (`--set sensitivity=2`, `--fullscreen`) goes before what was saved.
- **Web:** a browser keeps ESC to itself while the mouse is captured; the game now gets it all the same, once the capture is gone.
- Fixed: `--save-dir a/b` (and a `save_folder` with a folder in it) saved nothing when `a` was not there yet: it is made now.
- `arc_cam_rig.look_invert`: `look_pending` for a game with an inverted look.

## 0.10.59 — 26 Dec 2026: lights out in the FPS template

- **Every fourth wave the power fails** in Scrap Yard: the lamps flicker and die, and robots are a pair of red eyes. Night-vision goggles
  fall near you: the picture goes green and grainy through a full-screen shader, and robots glow in it. They last 25 s or until the wave ends.
- **Being hit** smears and reddens the edges of the screen, and near death the colours drain with the heartbeat, in place of the flat red
  flash. The middle stays clear to aim through.
- Both are short text files in `templates/fps/assets/shaders`, to copy or change. `wave 4`, `power night`, `health 20` show them.

## 0.10.58 — 26 Dec 2026: full-screen custom shaders

- **`void screen() { ... }` in a `.arcshader`** changes the whole finished picture: night vision, underwater, comic lines, a CRT. It reads
  `scene(uv)`, `depth(uv)` (how far away), `world_at(uv)` (where in the world), `screen_size`, params and textures, and sets `pixel`.
- **`arc_post.shaders`**: up to three, one after the other, after ARC's own post effects. `arc_target_set_post` gives a render target its
  own (a security monitor), and split-screen views each get them. **`shaders_2d`** lays them over the HUD, sprites and text too, and
  works for a game with no 3D at all.
- The same picture on Direct3D 11, OpenGL, WebGL2 and headless; mistakes reported with file and line; `--hot` and `shader NAME PARAM V`
  work as for meshes. `frame.post.shaders`, `frame.shaders[].kind`, `ARC_HAS_SCREEN_SHADERS`.
- New sample `samples/screens`: six looks to copy and a monitor on the wall (`build.bat screens`).

## 0.10.57 — 26 Dec 2026: the in-game console

- **The key left of 1 opens a console** over the top half of the window: type `set haze 0`, `fps on`, `wave 3` while playing. It runs the
  same commands scripts and agents use, ARC's and the game's own, and shows what they answer and what `arc_log` says. Tab completes
  commands and variables, Up and Down recall lines, PageUp and the wheel look back, Ctrl+U clears, Esc or the key closes it.
- The game holds still while it is open and gets no keys, clicks or mouse look. An online match or an immediate-mode game goes on.
- `build.bat NAME` turns it on. Any other game: `--console`, or `arc_app.console` for development. Off otherwise, so players can't cheat.
- `arc_app.command_list` names the game's own commands for Tab and `help` (in the FPS template). `help WORD` lists only matching lines.
- `arc_console_open`, `arc_console_is_open`, the command `console on|off`, `ARC_HAS_CONSOLE`.

## 0.10.56 — 26 Dec 2026: build.bat fps

- **`build.bat NAME [args]`** (and `./build.sh NAME [args]`) builds a template or sample and starts it from its own folder, so its assets
  are found: `build.bat fps`, `build.bat haze`, `build.bat rts fps on`. Words are a command for the game, `--` flags are its flags:
  `build.bat fps set haze 0 --size 1920x1080 --fps`; several commands in quotes: `build.bat fps "fps on; wave 3"`. A name that is both
  (deck, rts) means the template; `samples\deck` is the sample. An unknown name lists them all. `ARC_NO_LAUNCH=1` only builds.
- `--do WORDS...` on every game: a command without quotes, up to the next flag.
- A template started as it is has a proper window title.

## 0.10.55 — 26 Dec 2026: controller rumble, and haze in the FPS template

- **`arc_pad_rumble(pad, low, high, seconds)`**: the heavy and the light motor, fading out by itself. Several at once: the strongest
  counts. Pad -1 is the pad the player is using, so a pad on the desk stays still for someone on keyboard and mouse. Nothing shakes
  while ARC has the game paused, during loading or a replay, in the background, or after the game closes. `arc_pad_rumble_stop`.
- **`arc_set_rumble(strength)`**: the player's setting, 0 to 1. **`arc_pad_in_use()`**: the pad used last, or -1 (also for choosing
  button prompts). `ARC_HAS_RUMBLE`. Windows: XInput pads; Linux: evdev pads it may write to; web: browsers with dual-rumble.
- Agents: `pad N rumble LOW HIGH SECONDS`; `pads[].rumble_low`, `rumble_high`, `input.pad_in_use` in the dump.
- **FPS template (Scrap Yard):** dusty evening air that the sun and lamps shine through, and rumble for shots, hits, explosions, landing,
  power-ups and the low-health heartbeat. Tunables `haze` and `rumble` (0 = off).

## 0.10.54 — 25 Dec 2026: haze: light shafts, lit fog, ground mist

- **`arc_set_haze`: air that catches the light.** Sunbeams through windows and trees, cones under spot lamps, a glow round point lamps, all
  cut by whatever stands in the way (they use the shadows the scene already has), and mist that lies on the ground and drifts.
  `density`, `rgb`, `height`, `falloff`, `sun`, `lamps`, `ambient`, `forward`, `distance`, `steps`, `noise`, `wind`. `ARC_HAS_HAZE`.
- Every renderer, split-screen too; with linear light, light grids (the air takes the room's bounced light) and ssao. See-through things
  and particles fade in it with distance. Not in mirrors or a game's own render targets.
- `frame.haze` in the dump. **`samples/haze`:** a hall, a wood at dawn, a street at night.

## 0.10.53 — 25 Dec 2026: Windows compiler warnings fixed

- Eight C4244 warnings in `src/arc_shader.c`, which failed the warnings stage of `build.bat test`. Nothing behaves differently.
- `tools/warn_check.py` on Linux now finds this kind (a comparison stored in a float), so it is caught before a release.

## 0.10.52 — 25 Dec 2026: custom shaders

- **A game can write its own shaders for its meshes:** a small text file, `NAME.arcshader`, with `surface()` (colour, glow, metal,
  roughness, normal, see-through, holes) and `vertex()` (move the shape; sun and lamp shadows follow). ARC's lighting, shadows, fog,
  reflections and post effects keep working on it. `arc_shader_load`, `arc_mesh_set_shader`, `arc_mesh_style.shader` and `.shader_args`,
  `arc_shader_set`, `_set_vec`, `_set_color`, `_set_texture`. `ARC_HAS_SHADERS`.
- **One file for every renderer:** ARC compiles it itself, for Direct3D 11, OpenGL, WebGL2 and the software renderer, so headless
  screenshots show it. Mistakes are reported by ARC with the file and line, the same everywhere.
- **Reloads when saved** with `--hot`; a mistake keeps the version before. Commands `shader`, `shader check FILE`, `shader NAME PARAM VALUE`;
  `frame.shaders` in the dump.
- Up to 8 params and 2 textures a shader, 63 shaders a game. On Windows each takes about a second to compile the first time a game
  starts (all at once, on threads) and nothing after that: the result is kept in the save folder.
- **`samples/looks`:** lava, a force field, cartoon light, a flag, burning away, hammered gold, a gem, grass.
- docs/ARC.md's list of limits was from 0.6 and is now right.

## 0.10.51 — 25 Dec 2026: the FPS template juiced up

- **Scrap Yard (`--template fps`) has power-ups:** triple shot, blast rounds, rapid fire and a rail gun that goes through a whole line, for a
  while and stacking; DAMAGE +25% and MAGAZINE +6 for the run. Every 4th kill drops one, and an upgrade falls from the sky after each wave.
- **Juice:** damage numbers, combo scores up to x5, shock rings and lights on every blast, flying cases, robots that blow up, a held breath on big
  hits, view kick, lean and landing dip, colour fringes and a heartbeat when hurt, dust in the evening light.
- **A new font and HUD:** Chakra Petch (OFL), health blocks, a pip a shot, power-up timers, robots left in the wave. It scales with the window, so
  it is no longer tiny in full screen.
- No engine changes. Games already made from the template don't change.

## 0.10.50 — 25 Dec 2026: real-time matches for up to 16 players (#58)

- **`ARC_NET_ROLLBACK_PLAYERS` is 16** (was 4): `.mode = ARC_NET_ROLLBACK, .max_players = 16`, on LAN and through the relay, desktop
  and web. `ARC_HAS_ROLLBACK16`. A game that leaves `max_players` at 0 still gets 4.
- Matches of more than 4 use a smaller datagram that sends inputs that don't change only once. Matches of 2 to 4 keep their
  protocol byte for byte; `NET_PROTO` is the same and **the relay needs no rebuilding**.
- **Fixed: a match of 3 or 4 froze for good about 2 seconds after a player dropped out** (at 60 ticks a second). In every release since 0.8.1.
- `net max_players N`, `net.max_players` and `net.rollback.bytes_sent` in the dump. samples/netarena: `--set netarena.players=16`.

## 0.10.49 — 25 Dec 2026: full screen in every game

- **Alt+Enter and F11 switch full screen** in every game, on the desktop and the web, with no code: rebuild the game to get it. Games
  still start in their window; `--fullscreen` starts full screen. It is a borderless window, so the desktop's resolution
  and refresh rate stay as they are.
- The game doesn't see that Enter. A game that reads `ARC_KEY_F11` itself keeps F11. `arc_app.no_fullscreen_keys` turns both off.
- Agent command `fullscreen [on|off]`. `ARC_HAS_FULLSCREEN_KEYS`.
- Windows: DXGI's own Alt+Enter (exclusive full screen) is off, so the two can't clash.

## 0.10.48 — 25 Dec 2026: the FPS template relit

- **Scrap Yard (`--template fps`)** uses the new lighting: a low evening sun, linear light, light that bounces off the walls and
  floor (baked from `MAP` at the start), corners that darken only in the shade, and wall lamps with real falloff. `L` in
  `MAP` is a wall with a lamp. The game itself plays as before. Games already made from the template don't change.
- `tests/test_post.c`: no more C4244 warning on Windows.

## 0.10.47 — 25 Dec 2026: corner shading on ambient light only, and real lamps

- **`arc_post.ssao_ambient`:** ssao darkens only the ambient light and reflections on meshes. Sunlit, lamplit and glowing
  surfaces keep their full brightness, so corners in full sun no longer look dirty, and `ssao` can go up to 1.
- **`arc_set_real_falloff(true)`:** the lamps added after it fade with the square of the distance, as real ones do: bright
  beside the lamp, dim further out. The range only says where they are cut off. Lamps need a higher intensity then; see
  `arc.h`. Light grids bake with it, and `frame.lights[]` shows `"falloff":"real"`.
- `samples/shading` switches both. `ARC_HAS_REAL_FALLOFF`.
- Off by default: other games draw exactly as before. No extra textures or passes.

## 0.10.46 — 25 Dec 2026: bounced light

- **Light grids:** `arc_light_grid_create` fills a level with evenly spaced probes, `arc_light_grid_bake` traces the sun, the
  lamps, the sky and glowing meshes through it, and `arc_set_light_grid` lights every lit mesh with the result, moving ones too. A
  red wall tints the floor beside it, daylight reaches the far side of a room, and a closed room is dark. It takes the place of the flat
  ambient colour inside its box.
- **Thin walls hold:** each probe also knows how far it can see, so light doesn't leak through a 10 cm wall. Probes that end up
  inside walls are left out. Tested with two glowing rooms side by side.
- The bake runs on the CPU, once, on every core; `.bake_ms` spreads it over frames instead. `arc_light_grid_save` / `_load` keep it as
  a file. It holds the lights as they were: bake again after a big change.
- `arc_draw_light_grid` shows the probes; `frame.lights[0].light_grid` says what is in use. `samples/bounce`. `ARC_HAS_LIGHT_GRID`.
- Off by default: games that don't set a grid draw exactly as before. Water and see-through or posed meshes aren't baked.
- OpenGL / web: all the lamp data is one texture now, so the mesh shader still needs only WebGL2's guaranteed 16.

## 0.10.45 — 25 Dec 2026: real reflections

- **Environment maps:** shiny materials reflect a picture of the world instead of a three-colour gradient, sharp when smooth
  and blurred by roughness. Make one from a panorama (`arc_environment_load`: `.hdr`, `.png`, `.jpg`, `.qoi`) or from the
  game itself (`arc_environment_capture`: draws your room six ways, once), then `arc_set_environment_map`. For a room, give its
  walls as a box and the reflections line up with them.
- **Ambient light from the map** (`ambient` 0..1), for every lit mesh: blue from the sky, warm from the ground, red beside a
  red wall.
- `arc_draw_sky_image`: the panorama as the background. `.hdr` pictures load as textures too (clipped at white).
- `frame.lights[0].environment` shows the map in use. `samples/reflections`. `ARC_HAS_ENV_MAP`.
- Off by default: games that don't set a map draw exactly as before. Water keeps the gradient.
- OpenGL / web: the two light-list textures became one, so the mesh shader stays within WebGL2's guaranteed 16.

## 0.10.44 — 25 Dec 2026: linear light

- **`arc_set_linear_light(true)`**: light on meshes adds up as real light does, not in screen colours. Shading falls off more
  gently, two lamps together no longer burn out so soon, and metal looks more like metal. ssao, exposure, bloom and the
  tonemap work in linear light too. Off by default: every picture stays as it was. `ARC_HAS_LINEAR_LIGHT`.
- Colours are given as before. A white light straight on, ambient alone, or a glow gives the same colour either way.
  Water, sky, lines, particles, fog and 2D are lit as before.
- Try it on any game without changing it: `--linear-light`, or the agent command `linear on|off`.
- `samples/linear`: balls from plain to smooth metal under two overlapping lamps; L switches it.

## 0.10.43 — 23 Dec 2026: real-time matches in the web build (Tidepunk #50)

- **Rollback matches in a browser:** `arc_net_host_online()` and `arc_net_join_online()` now work for
  `ARC_NET_ROLLBACK` in the web build, with the same calls, events and results. A browser has no UDP, so its datagrams go
  over the room's WebSocket and `arc_relay` bridges them to the players on UDP. Web and desktop mix in one room and
  either may host. **Needs the new relay:** an older one refuses web players with the reason.
- Only the newest datagram from each sender waits for a link that is behind, so a hang isn't followed by a growing delay.
  Room commands are never replaced. These messages use the relay's datagram allowance, not `--rate-msgs`.
- `--net-no-udp`: a desktop build that does as a browser does, for tests. `--net-sim stall_at=TICK,stall_ms=MS`: the link
  hangs, the machine doesn't. `dump`: `net.rollback.online.peers[].path` is `"websocket"`, with `sent_websocket` and
  `replaced`.
- Desktop online matches, LAN matches and turn-based sessions are as before. `ARC_HAS_WEB_ROLLBACK`.
- `tests/relay_rollback_test.py`: eight new scenarios headless, and two with `--web` for the web build in headless Chromium.

## 0.10.42 — 23 Dec 2026: caustics that blur with depth (Tidepunk)

- **`arc_water.caustic_blur`** (0..1): the caustic lines stay crisp in the shallows and get softer, wider and dimmer
  down to half of `deep`. 0, the default, is the same picture as before. Written by Tidepunk as a patch; same look on
  the software renderer, GL 3.3, WebGL2 and D3D11.
- `frame.water(s).caustic_blur`; `wset caustic_blur 1` in `samples/water`; `ARC_HAS_CAUSTIC_BLUR`.

## 0.10.41 — 22 Dec 2026: stylised water (Tidepunk #43 to #47)

New optional fields on `arc_water`. With all of them 0 the picture is the same as before, byte for byte on the
software renderer. Same look on the software renderer, GL 3.3, WebGL2 and D3D11.

- **Shore foam lines (#43):** `foam_lines` (1..8) broken lines that appear offshore, roll in and grow stronger towards
  the beach; `foam_line_spacing`, `foam_line_speed`, `foam_line_width`. They need a distance-to-shore field:
  - `arc_water_shore_bake(heights, w, h, x0, z0, x1, z1, level, reach, reuse)` makes it from a height grid, or
    `arc_water_shore_bake_terrain(t, level, res, reach, reuse)` from a terrain. 0.75 ms for 161 x 161, so it can be
    made again each time the tide moves a step. Set `shore_sdf`, `shore_reach` and `shore_x0 .. z1`.
- **Third colour and cel bands (#44):** `mid_rgb`, `mid_depth`, `bands` (2..8), `band_soft`. Three bands with a middle
  colour show exactly the three colours. Clarity and caustics still follow the real depth.
- **Foam map (#45):** `foam_map`, a tiling greyscale pattern (white = foam), cuts the contact foam and the shore lines;
  `foam_map_scale`, `foam_threshold`. Make it with `ARC_TEX_MIPMAPS` so it doesn't shimmer far away.
- **Toon highlights (#46):** `glint_size` widens the sun's glint into streaks, `glint_rgb` tints it, `glint_steps`
  gives it hard edges, `glint_amount`, and `sparkle` for small twinkling points.
- **Wind (#47):** `wave_dir_x, wave_dir_z`: waves, normal map and foam drift along it.
- `frame.water(s)` gains `bands`, `glint_size`, `foam_map`, `foam_lines` (0 when there is no shore field) and `wave_dir`.
- `samples/water`: `wset FIELD VALUE`, and `toon 1` for all of it together.
- `ARC_HAS_WATER_STYLE`; checks in `tests/water_style_check.md`; self-test `tests/test_v1041.c`.

## 0.10.40 — 22 Dec 2026: several water surfaces, fog of war on water (Tidepunk)

A game with one water surface and no `arc_set_world_mask` gets the same picture as before, byte for byte.

- **Several surfaces:** up to `ARC_MAX_WATERS` (4) `arc_draw_water` calls a pass, each with its own level, area and
  look. Before, a second call replaced the first. Further calls are ignored, with one log line.
  - **Circles:** `w.cx, w.cz, w.radius` (radius > 0) instead of the rectangle.
  - Where surfaces lie behind each other a pixel shows only the nearest, so a circle of sea raised over the main sea
    replaces it there (no doubled water), whatever the call order.
  - Each surface is one more full-screen pass.
- **Fog of war:** water is darkened by `arc_set_world_mask` like every other 3D draw, foam, glints and caustics too, so
  the sea goes dark with the land and the shallows have no dark seams. **This changes the picture of games that use
  both**; `w.no_world_mask = true` keeps a surface as it was.
- **`frame.waters`** lists every surface in call order (`level`, `on_screen`, `drawn`, `world_mask`, and `area` or
  `circle`); `frame.water` is the first one and gains `world_mask`. `on_screen` now also finds pools too small for its
  grid of rays.
- `samples/water`: `surge H` (a raised circle), `lake 0|1`, `fog 0|1`.
- `ARC_HAS_WATERS`; checks in `tests/water_island_check.md`; self-test `tests/test_v1040.c`.

## 0.10.39 — 21 Dec 2026: flow goals next to buildings; `ui` / `frame` up to date

Two engine quirks found while making the RTS template, fixed (Allan: "can you fix the two issues").

- **Flow fields: a goal inside a blocked area means "next to it".** `arc_flow_field` aimed at a building's centre
  (or anything blocked) used to swap the goal for the one open cell nearest it and draw `goal_radius` round that,
  which could be on the far side, so units stopped a few metres short of the wall they walked up to. Now the goal
  cells are the open cells within `goal_radius` of the blocked area itself, and always those touching it: units
  arrive at whichever side they reach. Aim at a building's centre with a small radius (0.5). Goals on open ground
  are unchanged. `ARC_HAS_FLOW_NEXT_TO`. (Areas over 4096 cells fall back to the old nearest open cell.)
- **`ui`, `ui_click` and `frame.ui` between ticks show the tick just played.** They read the tick before it, so a
  panel opened by the last tick (`tap H; step 2`) was missing from `frame.ui` and couldn't be clicked by label until
  a tick later. Clicks inside a tick still aim at the previous tick's layout, as before.
- **RTS template:**
  - Workers and attackers walk to buildings by their centre now, and the template's own workaround (`go_to_box`) is
    gone.
  - Two of its own bugs are fixed:
    - Tank shells now name the tank, so units hit by them fight back.
    - A unit being hit now really calls idle armed units within 12 units to help (it only sounded the alarm before).
      Before this, three tanks could shell 24 waiting riflemen to death from outside their sight.
  - Acceptance: 10 blocks, 69 checks (the UI labels and a "units help each other" block).
- Self-test `tests/test_v1039.c`.

## 0.10.38 — 20 Dec 2026: an RTS template (Toy Box Battalion)

Allan asked for a template RTS with Ludo art (toy soldiers, a skirmish against the AI). No engine changes; it uses
the three RTS releases (spatial hash, flow fields and crowds, the RTS camera / selection / bars / minimap).

- **`new_game.py MyGame --template rts`** makes Toy Box Battalion: green plastic army men against tan ones on a play
  rug among giant crayons, alphabet blocks and toy trees.
  - **Economy:** workers dig 10 toy bricks at a time from heaps and carry them to the HQ; bricks buy workers, a
    Barracks (riflemen) and a Factory (tanks). Buildings rise while workers build them.
  - **Fighting:** riflemen fire tracers; tanks lob shells that splash; attack-move (CTRL + right-click) fights on the
    way; units defend themselves and come to help when workers are hit.
  - **The AI:** gathers, builds, keeps an army, defends its base and attacks in growing waves from 3:30. Blow up its
    HQ to win.
  - **Controls:** an RTS camera (WASD, the edge, wheel, Q / E), drag and click selection, right-click orders, a
    command panel with hotkeys, rally points, a minimap, health bars, selection rings, a building ghost.
- **Art** (Ludo, about 70 credits): rigged worker and rifleman with idle, walk, dig, build, shoot and death clips; a
  rifle held in the hand; tank, HQ, Barracks, Factory, brick heaps, blocks, trees, crayons; the rug tile; 10 sound
  effects, 6 voice lines and a toy-march music loop. One green model draws both armies (`recolour`).
- `tests/acceptance.md`: 9 blocks, 63 checks (gathering, building, combat, the AI's waves, winning and losing, the
  mouse, save / load / rewind). A scripted good opening beats the AI in about six minutes; doing nothing loses in
  about six.
- `build.bat test` makes and checks 8 templates (`build.sh` finds them by itself).

## 0.10.37 — 20 Dec 2026: stylised water (Tidepunk)

Nothing changes for games that don't call `arc_draw_water`: no new pass, no new frame JSON.

- **`arc_draw_water(&w)`** in draw, with `arc_water w = arc_water_default()` and at least `w.level` set.
  - A flat plane at `level`, drawn over the pass's solid meshes, immediate triangles and lines, and under its
    see-through meshes, as a full-screen pass that reads the depth drawn so far. Nothing new is uploaded per frame.
  - **Depth colour:** `shallow_rgb` to `deep_rgb` by the depth of the floor under each point (`deep` = full colour);
    `clarity` is how much of the floor shows through the shallows.
  - **Foam** (`foam_rgb`, `foam_width`, `foam_amount`) wherever the surface meets something: shorelines, rocks,
    hulls, pillars. Broken ribbons with a crisp line at the contact; no foam mesh to place.
  - **Waves** (`wave_scale`, `wave_speed`, `wave_strength`): moving normals from noise, or from the game's tiling
    `normal_map`.
  - **Light:** lit by the pass's sun and ambient, with a sun glint, fresnel reflection (`reflect`) of the sky
    gradient or, with `arc_reflection_plane` at the same height, of the mirror pass; `caustics` on the floor in the
    shallows; fog by distance.
  - `x0, z0, x1, z1` limit it to a rectangle (all 0 = endless). A field left 0 takes its default; a negative
    `clarity`, `foam_amount`, `wave_strength`, `reflect` or `caustics` turns that part off.
  - One surface per pass (the last call wins); the same picture on the software renderer, GL 3.3, WebGL2 and D3D11,
    in all three depth modes and with post effects.
- **`frame.water`**: `level`, `on_screen` (the plane is in view, inside its rectangle), `drawn`. Missing when no water
  was drawn.
- **`samples/water`:** an archipelago from noise in a rising and falling tide, rocks and boats with foam round them.
  `tide LEVEL` / `tide on`, `reflect 0|1`, `fx 0|1` (post), `water 0|1`, `view YAW PITCH DIST`.
- **Demo:** a `water_test` tunable floods the arena (off by default, so its other pictures are unchanged).
- Checks: `tests/water_check.md` (the request's block on the demo, and no water when it isn't called),
  `tests/water_island_check.md`; self-test `tests/test_v1037.c`.

## 0.10.36 — 20 Dec 2026: RTS camera, selection, bars and minimap (RTS #37)

The last of the three RTS requests. Existing rig kinds and their defaults are unchanged.

- **`ARC_RIG_RTS`:** a perspective strategy camera over `target`.
  - New fields: `zoom`, `zoom_min`, `zoom_max` (12, 6, 60), `pitch_near`, `pitch_far` (0.9, 1.25 rad: the pitch eases
    up as it zooms out), `pan_speed` (25 at zoom 20, scaled with zoom), `edge_pan` (12 px; < 0 off), `rotate_speed`
    (1.5 rad/s). Runtime: `zoom_now`, `pitch_now`.
  - `arc_cam_rig_rts_input(r, dt)` in tick reads WASD / arrows (by position with physical keys), the screen edge, the
    wheel, Q / E and a middle-button drag. Edge panning is off while the mouse is captured, outside the window, or
    not yet placed (headless runs start at 0,0).
  - `bounds` hold the target; `follow_lag` smooths pans and zoom. `arc_cam_rig_set_terrain(t)` keeps the target on
    the ground.
  - `cam` prints zoom, pitch and yaw; `frame.camera.rig` has them; `cam rig rts` works.
- **Mouse leaving the window:** on Windows (`WM_MOUSELEAVE`), X11 (`LeaveNotify`) and the web (`mouseleave` on the
  canvas), the mouse now reads (-1, -1) once it leaves with no button held, until it comes back. Before, it stayed
  at the last position inside.
- **Selection:**
  - `arc_select_box` / `arc_select_pick` use the camera last drawn with (viewport-aware).
  - `arc_select_box_ex` / `arc_select_pick_ex` take a camera and view size, for tick code, headless runs and replays.
  - A point counts when its circle touches the box on screen; a pick is the nearest sphere along the ray.
  - `arc_draw_select_box` draws the drag rectangle (outline and faint fill), listed in `frame.rects` with `"kind":
    "select"`.
- **Bars:** `arc_bar`, `arc_draw_bars(bars, n, width_px, height_px, lift)`.
  - A fixed pixel size at any zoom, drawn over the 3D, culled off screen, hidden by `hud off`, batched into the 2D
    draw call.
  - `frame.bars` {count, on_screen}.
- **Minimap:** `arc_minimap`, `arc_draw_minimap`, `arc_minimap_to_world`.
  - Draws the ground texture (or plain dark), the fog multiplied over it, dots, the rig's view trapezoid on the
    ground and a border.
  - `frame.minimap` {rect, dots, view}.
- `ARC_HAS_RTS_UI` 1036.
- **`samples/rts`:**
  - The RTS rig, drag and click selection (all teams), right-click orders (on the minimap too), left-click on the
    minimap looks there, and bars and the minimap.
  - Commands: `look_at X Z`, `minimap_click U V`.
  - The dump gains `cam` {x, z, zoom, pitch, yaw}.
- `tests/rts_check.md` gains the issue's three blocks (10 blocks, 33 checks). Self-test `tests/test_v1036.c`: rig
  defaults, zoom limits, bounds, pitch easing, other rigs unchanged, box / pick through a camera, minimap mapping.

## 0.10.35 — 20 Dec 2026: flow fields and crowds (RTS #36)

The second RTS request: one flow field per order, and crowds that follow them. Navmeshes and `arc_nav_agent` are
unchanged.

- **`arc_flow`:** a cost grid on the x/z plane (0 blocked, 1 normal, up to 254 slow) and a cache of flow fields.
  - Costs: `arc_flow_set_cost`, `arc_flow_set_costs` (from an `arc_grid` and a cost function),
    `arc_flow_set_costs_terrain` (steep = blocked; units also take their height from that terrain) and
    `arc_flow_block_box` for buildings (blocks nest, so overlapping buildings come off one at a time).
  - `arc_flow_field(f, goal, radius)` returns a field index. The cells within the radius are the goal; a goal in a
    blocked area moves to the nearest open cell.
    - Fields for the same goal cell and radius are shared.
    - When all `max_fields` are in use, the least recently used is recycled.
    - A cost change marks every field, and each is rebuilt the next time it's asked for.
  - Fields are an integer Dijkstra: straight steps cost 10 x the cell's cost and diagonals 14 x, with no corner
    cutting past blocked cells. Each cell then points at its cheapest neighbour.
  - Queries: `arc_flow_dir` (blended between cell centres; 0,0 at the goal), `arc_flow_distance` (world units, -1
    unreachable), `arc_flow_line_clear`, `arc_flow_cost`, `arc_flow_blocked_at`, `arc_flow_draw` (an arrow per
    cell) and `arc_flow_get_stats` (builds, evictions, fields, blocked cells).
  - `arc_flow_save` / `arc_flow_load` keep the costs and the cache's bookkeeping, about 2 bytes a cell. Fields are
    recomputed from those when next used, and that doesn't count as a build, so `state_check` and rewind stay exact.
  - `ARC_HAS_FLOW` 1035.
- **Crowds:** `arc_crowd_unit` (plain data), `arc_crowd_order`, `arc_crowd_update`, `arc_crowd_formation`.
  - Each tick, each unit follows its field and steers round slower units ahead. Units are then pushed apart through
    an `arc_spatial`: higher priority, or moving over idle, gives way less. They are kept out of blocked cells; a
    unit inside a newly built wall moves to the nearest open cell.
  - Group arrival: a unit arrives in the goal area or by touching an arrived unit of the same field.
  - Idle units pushed aside by moving ones walk back once those have passed.
  - `stuck` is set after `stuck_time` (1 s) without progress; progress is measured again after a field is rebuilt.
  - Formations: `arc_crowd_formation` gives slots in rows facing the way the group travels, front units to the
    front row. With `slotted` set, a unit's last stretch goes straight to its slot.
  - Everything uses + - * / and `arc_sqrtf` in a fixed order.
- **`samples/rts`:** units are `arc_crowd_unit`s.
  - Mouse: left-drag selects, right-click orders (SHIFT: formation), F shows the field.
  - Commands: `select all|none|team T|box ...`, `order X Z [form]`, `stop`, `build wall` / `unbuild wall`.
  - `bench` here: crowd 1,000 units moving 0.70–0.80 ms a tick (target 1.5); a new 128 x 128 field 0.85 ms best of
    five (target 2).
  - The dump gains `units_arrived`, `_moving`, `_stuck`, `_inside_blocked`, `selected`, `flow_fields_built`,
    `flow_fields`, `flow_blocked_cells` and `walls`.
- `tests/rts_check.md` gains the issue's three blocks and a formation block (7 blocks, 20 checks). Self-test `tests/test_v1035.c`:
  exact distances, sharing, rebuilds, no corner cutting, blocked goals, LRU recycling, save / load, and a 60-unit
  crowd round a wall run twice with identical results.

## 0.10.34 — 20 Dec 2026: the spatial hash (RTS #35)

The first of the three RTS requests: a spatial hash, and the start of `samples/rts`.

- **`arc_spatial`:** a uniform grid on the x/z plane, plain data in an arena you give (`arc_spatial_init`). Fill it each
  tick with `arc_spatial_clear` and `arc_spatial_insert(s, id, x, z, radius, mask)`.
  - Queries: `arc_spatial_query_radius`, `arc_spatial_query_rect`, `arc_spatial_nearest` (with an optional filter) and
    `arc_spatial_pairs` (every overlapping pair once, as (lower, higher)). An item counts when its circle touches the
    query shape and its mask shares a bit with the query's.
  - Results are sorted by id (ties: insertion order) and use only exact float operations, so every machine gets the
    same lists: safe in lockstep and rollback rules. A query returns the full count and writes the first `max`.
  - Positions outside the bounds count in the edge cells. Past `max_items`, inserts are dropped and counted.
  - The first query after inserts counting-sorts the items by cell, so a row of cells is one run of memory.
    2,000 inserts and 2,000 radius-6 queries take about 0.7 ms here (`samples/rts`, `bench`).
  - `arc_spatial_get_stats` and a `stats` line, `ARC spatial items= cells= cells_used= largest_cell= dropped= tests=`,
    for the last hash filled. `ARC_HAS_SPATIAL` 1034.
- **`arc_nav_agents_separate_ex(agents, n, nm, s)`:** the same pushes as `arc_nav_agents_separate` for the pairs the
  hash finds. The pairs come from the positions at the start and are pushed in order, so the results can differ a
  little from the brute-force version (which sees new overlaps at once). It returns the pairs pushed; NULL `s` is the
  old behaviour. `arc_nav_agents_separate` itself is unchanged.
- **`samples/rts`:** up to 4096 units on a 128 x 128 field, kept apart with `arc_spatial_pairs` (up to 6 passes a
  tick) and drawn with one `arc_draw_mesh_instances` per team. Commands: `spawn N random|cluster X Z [TEAM]`, `clear`,
  `spatial_test N` (radius, rect, nearest and pairs against brute force) and `bench`. Its checks are
  `tests/rts_check.md`, run by `build.sh test` / `build.bat test`:
  - 2,000 units, 500 queries of each kind: no mismatches;
  - 600 units dropped in a radius-4 cluster: none overlapping after 120 ticks, about 4,500 distance tests a pass
    (brute force: 179,700).
- Self-test `tests/test_v1034.c`: queries, rects, nearest with a filter, pairs and the mask against brute force on 250
  circles inserted backwards with ids out of order; capped lists, dropping, clearing; `separate_ex` on a 200-agent crowd.

## 0.10.33 — 17 Dec 2026: fellow holders and commands sent as a card

Traitors' #33, with the night-chat gap left by #30 closed the way #33 assumes.

- **Fellow holders:** `arc_net_deal_ex(cards, n, known, nk)` deals like `arc_net_deal`, and also tells the holders of
  each `known` card, privately, who else holds it.
  - The event is `ARC_NET_EV_FELLOWS` (text "CARD P Q ..."), and `arc_net_fellows()` gives the mask. Whisper among
    yourselves with that mask.
  - Nobody else learns anything, and the fellows message comes back on a rejoin like other private messages.
- **Card commands:** `arc_net_command_as_card(card, text)`. The host or relay checks the sender holds `card` in the
  current deal, using a record of the deal it now keeps and never sends or logs.
  - It then sequences a new `card` entry from `ARC_NET_FROM_CARD` (-3), never a player. The entry's text is
    `LEN:CARD COMMAND`, because messages turn control characters into spaces.
  - In `command()`, `arc_net_command_from()` is `ARC_NET_FROM_CARD` and `arc_net_command_card()` is the card.
  - The command log, `--net-verbose`, desync reports, rejoin backlogs and the relay's `--verbose` log all show -3.
  - Turns are not involved: a player may send after ending the turn, and it doesn't end the turn. If several holders
    send, each is sequenced and the game decides.
  - The sender's own game treats it like anyone's: it isn't counted in flight, and a refusal comes back with a flag
    saying so.
  - Without the card, it's refused on the player's own machine first, so nothing is sent (`ARC_NET_EV_REFUSED`, to
    them alone). The host and relay check again.
- **Compatibility:** a second capability bit, `NCORE_CAP_CARDS`. Against a 0.10.32 relay, both calls return false with
  a message. Everything else is unchanged when they aren't used.
- **Agent commands and dump:** `net deal CARD... known=CARD,CARD` and `net cmd_as_card CARD TEXT`. `dump` "net"
  "private" gains "fellows". netturns' `order` logs a card command as `CARD:order`. `ARC_HAS_NET_CARDS` 1033.
- **Checked by hand** with netturns_headless on a relay, 4 players, each sending `order hello` as "traitor":
  - With one traitor, only its command was applied, on all four machines; the three others were refused privately.
  - With two traitors and `known=traitor`, the two learned each other, nobody else learned anything, and both
    commands were applied.
  - Every machine's net log, including a player who left and rejoined, shows `-3 card 7:traitor order hello`. The
    game sections are identical, with no desync.
  - A LAN pair worked the same way. This run found a client-side bug: the tab separator was turned into a space in
    transit. Fixed with the length prefix.
- Self-test `tests/test_v1033.c`: the text round trip, fellows, the card check, and that a card entry leaves the view
  alone.
- **Note:** on a LAN the host machine sees who sent a card command, and a relay's operator could too. Players can't.

## 0.10.32 — 17 Dec 2026: private messages and secret dealing

A request from Traitors (GitHub #30). Everything here stays outside the sequenced command stream, so lockstep, the game
state and the desync hashes are not affected.

- **Whispers:** `arc_net_whisper(mask, text)` sends up to 1024 bytes to the players in `mask` only. The host or relay
  forwards it and keeps it in each receiver's private log.
  - Receivers get `ARC_NET_EV_PRIVATE`: player = the sender, `seq` = what the sender had applied when it sent it,
    `text` = its start. `arc_net_private_text()` gives the whole text.
  - A player who leaves and rejoins gets theirs again. Each message has an id per player, and a game that saw it
    already skips it.
- **Dealing:** `arc_net_deal(cards, n)` can only be called by the room's host, after the start.
  - The relay (on a LAN, the host machine) shuffles with its own randomness and gives each player in the match one card
    privately: `ARC_NET_EV_DEALT`, `arc_net_my_card()`.
  - In the stream it puts one new entry kind, `deal`, with each player's commitment: SHA-1 of "SALT|CARD", with a
    128-bit salt sent only to that player. This raises `ARC_NET_EV_DEAL`; read them with `arc_net_deal_commit(p)`.
- **Revealing:** `arc_net_reveal()` sends a sequenced `reveal` entry (salt and card). Every machine checks it against
  the commitment and raises `ARC_NET_EV_REVEALED` with the new `arc_net_ev.valid`; read it after with
  `arc_net_revealed(p, &valid)`.
  - A forged card is `valid == false` everywhere, and a second reveal is refused.
  - The commitments and reveals are part of the session view (hashed). Their bytes are only written after a deal, so
    sessions without one hash as before.
- **Compatibility:** there's no protocol bump. A capability byte on the end of the welcome tells a client whether its
  host or relay knows all this (`arc_net_private_supported()`).
  - Against a 0.10.31 relay, `arc_net_whisper` and `arc_net_deal` return false with a message. 0.10.31 and 0.10.32
    games and relays still play together otherwise.
- **The relay:** deals from a separate generator (SHA-1 over a key from `/dev/urandom`). It keeps up to 4096 private
  messages a player, and never logs cards or whisper texts.
- **Agent commands:** `net whisper MASK TEXT` (MASK as 0b0110, 0x6 or 6), `net deal CARD...`, `net reveal [CARD]`
  (another CARD tests the check) and `net wait private [N]`. `dump` "net" gains "deal" (commits, revealed),
  "private" (card, whispers) and "private_supported". `ARC_HAS_NET_PRIVATE` 1032.
- **Checked by hand** with netturns_headless:
  - 4 players on a relay, run four times: each player got a different card and the deal varied. No card was in any
    other machine's dump or log until its owner revealed it.
  - The whisper to players 1 and 2 reached only them.
  - A's reveal was valid and D's forged one invalid on all four machines, and the four game sections were identical
    at the same sequence number.
  - B left and rejoined, and got its card and whisper back.
  - A LAN game of 3 played the same way, and a 0.10.31 relay refused whisper and deal cleanly.
- Self-test `tests/test_v1032.c`: dealing, commitments, true, forged and repeated reveals, redealing, and the private
  log's limits.
- **Security:** this stops players reading other roles in their own game (dump, memory, the command log). It does not
  protect against whoever runs the relay; on a LAN, the host machine deals and sees everything.

## 0.10.31 — 17 Dec 2026: up to 16 players

A request from Traitors (GitHub #29).

- **Player limit:** `ARC_NET_MAX_PLAYERS` and the session core's `NCORE_MAXP` go from 8 to 16 for turn-based
  sessions, LAN and relay.
  - `arc_net_desc.max_players` is 2..16, and 0 now means 16. Real-time rollback keeps `ARC_NET_ROLLBACK_PLAYERS` (4).
  - `ARC_HAS_NET_16_PLAYERS` 1031.
- **Per-player masks** widened to 16 bits: the simultaneous-turn `done` mask, the desync hash rows' `have`, and the
  client's `desync_have`.
  - Player counts, slots and the `M_PINGS` and `DESYNC` lists already sent counts and indexes as bytes, so they carry
    16 players without changes.
- **Network protocol 2 (`NET_PROTO`):**
  - Builds before 0.10.31 and after it refuse each other with the existing "another network protocol" message.
  - The relay's own refusal now names its protocol and the ARC version it needs. Its status line says
    `protocol 2`, and RELAY.md is updated to match.
- **Same bytes for up to 8 players:** the session view's bytes (hashed with the game state, kept in snapshots)
  include slots 8-15, and the second byte of the `done` mask, only once one of those slots is used. A flag bit in the
  header byte marks this. Sessions of up to 8 players give the same bytes and hashes as before.
- **Relay memory per room:** about twice as large, at most 140 KB for the desync ring, which is only made once a
  room plays.
- **Lobby:** the ready-made lobby scrolls when more than 8 players are listed, and shows "N / max players". The
  "waiting for" text fits 16 indexes.
- **Tests:**
  - netturns gains `--max-players N` (default 4).
  - By hand: 12 players on one relay with simultaneous turns; both turns ended only after all 12 had ended them; no
    errors; the 12 game sections are identical. Then 16 players with a 17th refused ("the game is full", relay and
    client). Then 10 players on a LAN.
  - Self-test `tests/test_v1031.c`: 14 players' turn masks, a player past 8 leaving, and a desync from player 15.
- `build.bat` prints `templates 7`; it had a hard-coded 6, though the fps template was already checked.

## 0.10.30 — 15 Dec 2026: GPU-resident instance buffers

The third option of CubeMark's #26.

- `arc_instances_create(models, tints, n)`, `arc_instances_update(b, first, models, tints, n)`,
  `arc_instances_destroy(b)` and `arc_instances_count(b)`.
  - Copies are uploaded once and stay on the GPU: 160 bytes each, the same record ARC uses for every copy, so
    shaders are unchanged. Up to 1023 buffers at a time.
  - D3D11 uses a default-usage vertex buffer and GL / WebGL2 a static buffer. The software renderer keeps its own
    CPU copy.
- `arc_draw_instances(m, b, first, count, tint)` draws a range of copies, clipped to the buffer, with any mesh.
  - Each range becomes one batch in the pass's solid list. It casts shadows (sun and light) and appears in mirror
    passes, with fog, the world mask, cutaway and post as for other solid copies.
  - `tint` multiplies every copy's tint on the GPU: a new "tint - 1" uniform, 0 everywhere else.
  - Mirrored copies: ARC counts them per chunk of 4,096 when the buffer is written, so a draw picks the culling
    without visiting copies. If a range mixes mirrored and normal copies, it is drawn with no culling.
  - No per-copy culling, sorting, LODs or mesh styles apply.
- `stats.instances` counts resident copies, and `frame` lists them per mesh as `resident`, with no boxes.
  `ARC_HAS_GPU_INSTANCES` 1030.
- Checked in the software renderer, against `arc_draw_mesh_instances` with 40,000 cubes: whole buffer, two ranges,
  part ranges, mixed and all-mirrored copies after an update, and with sun shadows. Every case was pixel-identical.
  The draw tint was within 2/255 of tinting on the CPU.
- GL under Mesa matched too, apart from 7 to 26 pixels where copies at equal depth draw in a different order.
- The HLSL and the GLSL ES vertex shader validate with glslang.
- A million resident cubes cost 0.00 ms of draw calls a frame, against about 30 ms for bulk draws, and nothing is
  uploaded per frame.
- Self-test `tests/test_v1030.c`.

## 0.10.29 — 15 Dec 2026: vsync at run time, more instances, bulk instance draws

Two CubeMark requests: #27, and the first two of the three options in #26. The third, GPU-resident instance
buffers, is planned for 0.10.30.

- **Vsync (#27):**
  - `arc_set_vsync(bool)` and `arc_vsync()` switch it while running: the D3D11 present interval, and the GLX swap
    interval on Linux. The web follows the browser's refresh, and `arc_vsync()` says true there.
  - `arc_app.vsync_off` starts with vsync off. `--no-vsync` does the same, as before.
  - `ARC_HAS_VSYNC_SWITCH` 1029.
- **Instance limit (#26 option 1):**
  - `arc_app.max_instances`: 0 means 262,144 as before; it goes up to 16,777,216.
  - The CPU arrays start at 262,144 and double as frames need more, up to that limit, with an
    `ARC log mesh instances: room grown to N` line each time. The renderers already grew their GPU buffers.
  - The draw-limit error now names `arc_app.max_instances`.
- **Bulk draws (#26 option 2):** `arc_draw_mesh_instances(m, models, tints, n)`, with tints NULL meaning white.
  - Gives the same picture as n `arc_draw_mesh` calls: pixel-identical in the software renderer, mirrored copies
    included.
  - The checks are done once and the copies written in one loop; solid copies keep using the linear counting sort.
  - `frame` lists the mesh once with its count. Past the limit the rest are dropped and counted, as single draws are.
  - With LODs or draw cells in use, it draws them one at a time so those still apply.
  - Measured with a million cubes in the software renderer: about 10-15% less CPU than single draws. Most of the
    cost is writing each copy's 160-byte record, which only GPU-resident buffers avoid.
- `ARC_HAS_MANY_INSTANCES` 1029. Self-test `tests/test_v1029.c`.

## 0.10.28 — 15 Dec 2026: window size and fullscreen screen modes

A request from CubeMark (GitHub #24).

- `arc_window_set_size(w, h)`: the drawing area becomes w x h, centred on its monitor. It leaves fullscreen first,
  and returns false when the size doesn't fit the monitor's work area. A fixed-size window stays fixed at the new size.
- `arc_display_modes(out, max)` and `arc_display_current()`, with `arc_display_mode {w, h, hz}`: the monitor's modes,
  sorted and without repeats.
- `arc_window_set_fullscreen_mode(w, h, hz)`: switches the monitor to that mode (hz 0 = its highest rate there),
  with the window borderless over it. `(0, 0, 0)` puts the desktop mode back.
  - ARC also puts the desktop mode back when the window loses the focus (on Windows it minimises too), sets the mode
    again when the window comes back, and puts it back when the window leaves fullscreen and at exit.
  - Windows: `EnumDisplaySettings` and `ChangeDisplaySettingsEx(CDS_FULLSCREEN)`, so a crash restores the desktop.
  - Linux: XRandR screen sizes and rates, with `libXrandr.so.2` loaded on first use, so games still build and run
    without it. Without it, modes lists the current size and the switch returns false.
  - Web and headless: every call returns false / 0.
- `arc_window_toggle_fullscreen` works as before. `ARC_HAS_DISPLAY_MODES` 1028.
- Self-test `tests/test_v1028.c`. Tried in an X11 window under Xvfb: set size, refusals, mode switch and back.

## 0.10.27 — 9 Dec 2026: mouse look every frame, raw web mouse, 1024 vars, arc_game.json, cutaway cap colour

Three requests from Echo Meridian, one from MOLTEN BREACH, two from Moonbase Raid.

- **Per-frame mouse look** (`incoming/echo-meridian-per-frame-mouse-look-so-the-view-does-not-step-at-60-hz-on-f.md`):
  - `arc_mouse_pending()`: the pixels the captured mouse has moved since the current tick began. `draw()` adds it
    to the camera so the view turns every frame on 120-144 Hz screens. The next tick still gets all of it in
    `arc_mouse_delta()`, so game state, replays, rewinds and determinism are unchanged.
  - It is (0, 0) headless, in replays and when the mouse isn't captured.
  - `arc_cam_rig.look_pending` (radians per pixel, 0 = off) makes an `ARC_RIG_FIRST` rig add it itself.
  - The fps template sets it from its sensitivity, and its gun follows the same view.
  - `dump.input.mouse_pending {x, y}`. `ARC_HAS_MOUSE_PENDING` 1027.
- **Raw mouse on the web** (`incoming/echo-meridian-raw-unaccelerated-mouse-look-on-the-web-build.md`):
  - Pointer lock now asks for `unadjustedMovement` (Chrome, Edge). Where the browser refuses it, or gives no
    promise, ARC falls back to the plain request. Click-to-capture works as before; desktop builds are unchanged.
  - `arc_mouse_raw()`: true on Windows raw input, and on the web when the browser granted raw movement.
    `dump.input.mouse_raw` shows it. `--mouse-accel` asks for the accelerated kind on the web.
- **build.bat web finds emcc** (`incoming/echo-meridian-arc-check-and-arc-release-should-run-build-bat-as-build-bat.md`,
  the rest of it): when `emsdk_env.bat` leaves emcc off the PATH, ARC's `build.bat web` and new games' `build.bat`
  add `%EMSDK%\upstream\emscripten` and `%EMSDK%` before giving up. (The full-path part was done in 0.10.26.)
- **More vars** (`incoming/moltenbreach-more-vars.md`):
  - The `arc_var` table holds `ARC_VARS_MAX` = 1024 (was 256).
  - Past that ARC prints `ARC warn var table full (1024): NAME not registered`, for the first 16 it drops. Before,
    it said nothing.
  - The dump carries `vars_count`, `vars_max` and, after drops, `vars_dropped`.
  - `arc_report` runs the game for 60 ticks and fails on any `ARC warn` line. The doctor warns past 1024 distinct
    `arc_var` names.
- **arc_game.json** (`incoming/moonbase-brief-layout.md`):
  - An optional file in the game's root gives `name`, `sources`, `tests`, `exe_headless` and `extra_exes`, for
    projects not in the template layout (CMake, C++, nested folders).
  - `arc_brief`, `arc_report` and the MCP server read it, and `arc_run` / `arc_start` take `exe: "3d"`.
  - Without the file everything works as before.
- **Cutaway cap colour** (`incoming/moonbase-cutaway-cap.md`):
  - `arc_set_cutaway_cap(0xRRGGBB)` lasts until changed, on GL, D3D11 and the software renderer. 0 means the
    default, which stays the same dark grey (`#292929`), so existing scenes don't change.
  - `frame.cutaway {on, mode, radius, cap}`. `ARC_HAS_CUTAWAY_CAP` 1027.
- Self-test `tests/test_v1027.c`; the fps template's acceptance file gains a block for the new dump fields.

## 0.10.26 — 9 Dec 2026: keys by position (AZERTY WASD); build.bat by full path

Two requests from Echo Meridian.

- **Physical keys** (`incoming/echo-meridian-letter-keys-by-physical-position-on-windows-and-linux-azerty.md`):
  - `arc_app.physical_keys = true` (or `--physical-keys`, or `arc_input_physical_keys(bool)` at run time) makes
    `ARC_KEY_A..Z`, `0..9` and the punctuation keys mean positions, named as on a US QWERTY keyboard. On Windows ARC
    reads the scan code; on Linux it reads the evdev keycode. One fixed table serves both, because the two use the
    same numbers for that part of the keyboard. So WASD moves on AZERTY, QWERTZ and Dvorak keyboards, as it already
    did on the web.
  - Arrows, F-keys, Enter and the rest keep their mapping. Typed text still follows the layout.
  - Existing games behave as before: the option is off by default. The fps template turns it on.
  - `arc_key_label(k)` gives the label printed on the key in the current layout, upper case: "Z" for `ARC_KEY_W` on
    AZERTY. It reads `MapVirtualKey` on Windows, XKB on Linux and `navigator.keyboard.getLayoutMap()` in Chromium
    browsers. Elsewhere, and headless, it falls back to `arc_key_name`.
  - `arc_input_physical()` says which way keys work. `dump.input.physical_keys` shows it.
  - `ARC_HAS_PHYSICAL_KEYS` 1026.
  - Self-test `tests/test_v1026.c` checks the position table both ways (the AZERTY Z, Q and M places, punctuation,
    keys left alone), the switch, and the labels.
  - Still owed: a real check on a Windows PC switched to French (AZERTY). The key printed Z should then move forward.
- **build.bat by full path**
  (`incoming/echo-meridian-arc-check-game-fails-on-windows-when-the-current-folder-isn-.md`):
  - With `NoDefaultCurrentDirectoryInExePath` set, `cmd /c build.bat` doesn't look in the current folder, so
    `arc_check`'s `game .` stopped with "'build.bat' is not recognized".
  - `arc_check`, `arc_report`, `arc_release` and the MCP server's builds now run `cmd /c <game>\build.bat ...`.

## 0.10.25 — 3 Dec 2026: an FPS template (Scrap Yard)

Allan asked whether there was an FPS template; there wasn't, so this adds one. No engine changes.

- **`new_game.py MyGame --template fps`** makes Scrap Yard, a first-person arena shooter in a walled scrapyard.
  - **Controls:** a click captures the mouse (ESC lets go); WASD, mouse look, left button fires, R reloads, SHIFT
    sprints, SPACE jumps. Gamepad: sticks, RT, X, A.
  - **The blaster:** hitscan, 12-shot magazine, auto-reload when empty. Head shots do 2.5x.
  - **Walkers:** rigged robots with idle, walk, shoot, punch, hit and death clips. They path round the cover on a
    navmesh, stop and wind up when they see you, then fire slow plasma you can sidestep; up close they punch.
  - **Drones:** they hover out of reach, then dart in and zap.
  - **Barrels:** red barrels explode, hurt everything near them and set each other off.
  - **Pickups and waves:** health and ammo packs come back after 15 s. Waves grow by two robots each.
  - **The level:** one `MAP` of strings is read by the navmesh, the shots' walls, collisions and drawing alike.
  - **Built from ARC's own parts:** the first-person camera rig, `arc_shot_fire` / `arc_shot_cast` with body and
    head targets, `arc_nav_agent`s, `arc_popup_text`, decals and particles.
  - **Saves:** `save_state` keeps the shots in flight too, so rewind and the timeline work mid-fight.
- **Juice:** the gun bobs, sways and kicks, and pulls back near walls so it never pokes through them. The crosshair
  opens up as you fire and shows hit and kill ticks. A red arrow points at whoever hit you, and walkers glow while
  aiming and char as they die.
- **Art, all made with Ludo (about 60 credits):**
  - seven models: the walker with its clips, a drone, the gun, a crate, a barrel, a health pack and an ammo box;
  - two seamless tiles, for the floor and the walls;
  - nine sound effects, and the music as Opus.
  - Total: 3.7 MB.
- **Tests:** six acceptance blocks with 68 checks:
  - moving, and walls stopping you;
  - head shots, body shots and drones;
  - ammo and reloading;
  - robots fighting back, death and restart;
  - the barrel chain and pickups;
  - waves, plus a `state_check`.
- **Also:** `build.bat`'s template loop lists `fps`. `NOTES.md` explains the code, and `assets/manifest.json`
  records how every file was made.
- **Command name:** the game's own reload command is `reload_gun`, because `reload` is ARC's asset reload.

## 0.10.24 — 2 Dec 2026: Opus music (.opus)

Step 6 of the compression plan, as Allan chose: ARC's own decoder for Opus's music mode (CELT), checked against libopus.

- **`.opus` loads like `.mp3`** in `arc_music_load` / `arc_music_from_memory` (kept compressed, decoded while it plays,
  loop sections and loop crossfades included) and in `arc_sound_load` (decoded whole). Ogg Opus, mono or stereo,
  48 kHz. Opus is always gapless.
- **Making files:** `tools/audio_convert.py IN --out DIR --opus [KBPS]` and `arc_import.py --opus [KBPS]` (recorded in
  the manifest).
  - They use ffmpeg's libopus in "restricted low delay" mode, so every packet is CELT, with 20 ms frames and VBR at
    64 kbit/s (40 for mono) unless told otherwise. Then they check the result.
  - An `.opus` that ARC already plays is copied as it is. One from elsewhere in the speech modes (SILK, hybrid) is
    re-encoded by the tools. Loading such a file gives a clear message.
- **ARC's own music is now Opus:** the demo's and the six templates' tracks, at 64 kbit/s.

  | Format | Size of the 7 tracks |
  | --- | --- |
  | MP3 (96-112 kbit/s, before) | 5.77 MB |
  | Opus (64 kbit/s) | 3.54 MB (39% smaller) |

  - These were made from the MP3s, so they are compressed twice. Games made with Ludo can convert the generator's
    original instead.
  - Decoding is cheaper too: the demo's 59 s track decodes in 0.16 s, against 0.32 s for the MP3.
- **Engine:**
  - `src/arc_opus.c` (with `src/arc_opus_tables.h`) is a plain-C port of libopus's float CELT decoder (BSD, credited in
    the file). It covers the range decoder, energy, bit allocation, PVQ bands with folding and anti-collapse, the
    inverse MDCT (kiss FFT), the post-filter and de-emphasis.
  - It also has an Ogg page walker that reads packets in place, joining packets continued across pages.
  - The decoder is one block of plain state, so the music player copies it for loop jumps as it does the MP3 decoder's.
    Its scratch buffers live in that state rather than on the stack, which stays small for the web build.
  - Output is clamped to [-1, 1], so a damaged file can't blast the mixer. `ARC_HAS_OPUS` 1024.
- **Checked against libopus** (ffmpeg's decode, 16-bit):
  - 19 files: stereo and mono; 6 to 510 kbit/s; frames of 2.5, 5, 10 and 20 ms; 40 and 60 ms packets; CBR and VBR;
    a band limit; noise, a tone, clicks and silence. Each is also re-paged so every segment is its own Ogg page.
  - Every sample is within 1 of libopus's, and about 99.98% are equal. The odd sample differs because float sums run
    in another order.
  - Speech-mode files are refused when opened.
  - 300 damaged files under AddressSanitizer and UBSan were refused, decoded, or stopped part way. None crashed.
- **Tests:**
  - Self-test `tests/test_v1024.c` checks:
    - three small files against libopus's samples (stereo 20 ms, mono 60 ms packets, SILK refused);
    - the re-paged file;
    - a copied state going on from the same point;
    - damage;
    - loading as a sound and as music with a loop section.
  - `tests/opus_test.py [--fuzz N]`. It needs ffmpeg with libopus, so it isn't in `build.sh test`.

## 0.10.23 — 1 Dec 2026: meshopt-compressed meshes (.arcm version 5)

Step 4 of the compression plan. It's opt-in, and the gain is modest, because ARC's vertices were already quantised to
16 bytes.

- **`mesh2arcm.py --meshopt`**, `arc_import.py --meshopt` and `tools/arcmopt.py IN OUT` write `.arcm` version 5.
  `arcmopt.py --decode` and `--batch DIR` are there too.
  - The triangles are reordered for the vertex cache and the vertices for fetch order, with unused ones dropped.
  - Then come meshoptimizer's codecs: vertex codec version 1 for the 16-byte vertices and 8-byte skin weights, and the
    triangle codec for the indices.
  - Textures and everything else stay as in version 4. `texcompress.py --arcm` works on version 5 files and keeps them
    version 5. With `--compress --astc` the phone copy is encoded too.
  - Encoding needs `pip install meshoptimizer`. Version 2 files (the float layout of OBJ imports) are left as they are.
- **What it gives**, on the 28 template meshes' geometry after Zstd 19 (the pack format):

  | Layout | Size |
  | --- | --- |
  | Raw (today) | 1148 KB |
  | Reordered only | 1012 KB (12% smaller) |
  | meshopt | 861 KB (25% smaller) |

  - The textures are most of a mesh file, so whole files shrink only 2-3%.
  - The reordering also helps the GPU's vertex cache.
- **Engine:**
  - `src/arc_meshopt.c` is a plain-C port of meshoptimizer's scalar decoders (MIT, credited in the file): the vertex
    codec versions 0 and 1 and the triangle codec.
  - The loader reads version 5 and checks every decoded index against the vertex count. `ARC_HAS_MESHOPT` 1023.
- **Checked against meshoptimizer itself:**
  - 505 vertex and triangle streams decode exactly as meshoptimizer decodes them.
  - Every template mesh loads as the same triangles as version 5, and after decoding back to version 4: positions,
    normals, colours, UVs, skin weights, textures and materials.
  - 300 damaged streams under AddressSanitizer and UBSan were all refused or survived.
- **Tests:**
  - Self-test `tests/test_v1023.c`: a skinned grid as version 3 and as version 5 loads the same, and damaged files are
    refused.
  - `tests/meshopt_test.py [--fuzz N]`. It needs the meshoptimizer module, so it isn't in `build.sh test`.

## 0.10.22 — 1 Dec 2026: phone copies of textures (ASTC 4x4)

Step 3 of the compression plan, as Allan chose: per-device files rather than a Basis/KTX2 transcoder. Phones stop
decoding BC textures to RGBA8 (4-8x the GPU memory) and download only their own format.

- **Tools write ASTC 4x4:**
  - `texcompress.py --astc` writes `x.astc.arct` next to `x.arct` (`--format astc` writes it alone).
  - `--arcm IN OUT --astc` does the same for a mesh's textures (`x.astc.arcm`); so do `arc_import.py --compress --astc`
    and `--arcm-batch`.
  - The encoder is the new `tools/texastc.py`: one partition, 4x4 weights and 192-level endpoints. Opaque blocks use
    colour mode 8 with 16-level weights; blocks with alpha use mode 12 with 8-level weights.
  - Quality is about BC7 mode 6's: on the deck wall 45.9 dB against BC7's 45.5 and BC1's 38.1.
  - Normal maps keep X, Y and Z.
- **Format:** `.arct` version 3 may hold format 8, `ARC_TEXFMT_ASTC4`. `ARC_HAS_ASTC` 1022.
- **Engine:**
  - WebGL uploads ASTC blocks when `WEBGL_compressed_texture_astc` is there, and desktop GL with
    `GL_KHR_texture_compression_astc_ldr`.
  - Elsewhere `src/arc_texc.c` decodes ARC's own ASTC blocks on the CPU. Other encoders' ASTC is refused, not misread.
  - Where the GPU takes ASTC and not BC, `arc_texture_load` / `arc_mesh_load` of `x.arct` / `x.arcm` read the phone
    copy when it is here, or (queued loads only) in a pack still to come. Names stay as asked.
  - `--prefer-astc` makes that choice anywhere, for tests.
- **Web packs:** `web_packs.py` puts a folder's phone copies in `<folder>.astc.arcpak` and the BC files they stand for
  in `<folder>.bc.arcpak`, next to `<folder>.arcpak`. Each browser fetches one of the two.
- **Checked against independent decoders:**
  - The encoder's blocks decode bit-exactly the same in texture2ddecoder (a port of ARM's decoder) as in ARC's own
    decoder. The 192-level endpoint table was measured with it.
  - In headless Chromium (SwiftShader), the GPU's own ASTC decode is within 1 level of ARC's.
- **Tests:**
  - Self-test `tests/test_v1022.c`: oracle-checked blocks, version rules, variant choice. `test_v071_load` now uses
    version 4 as its "unknown version".
  - `tests/web_astc_test.py`: a desktop browser and a phone choice, which pack each fetches, GPU against CPU decode.
  - `tests/astc_test.py`: the encoder against texture2ddecoder.
  - The last two need emsdk/Playwright and texture2ddecoder respectively, so they aren't in `build.sh test`.

## 0.10.21 — 1 Dec 2026: smaller compressed textures (RDO)

Step 2 of the compression plan. It is a tools-only change: the `.arct` format, the engine and the GPU data are
unchanged, so there is no new format version.

- **`texcompress.py --rdo [L]`** (and `arc_import.py --compress --rdo [L]`, `texcompress.py --arcm ... --rdo`) runs
  rate-distortion optimisation after encoding. It's in the new `tools/texrdo.py`.
  - Each block may give up a little accuracy to repeat recent bytes: a whole earlier block, or an earlier block's
    index bits with endpoints refitted. Zstd or zlib then finds long matches.
  - The choice is costed as error + lambda x bits. Flat blocks count their error 4x, because banding shows there first.
  - A block that already repeats earlier bytes is left alone.
  - Cut-out transparency is kept exactly.
  - Works for BC1, BC3, BC4, BC5 and BC7.
- **What it gives:** on five 512x512 template textures, size after Zstd 19:

  | Format | L 0.5 | L 1 (default) | L 2 | L 4 |
  | --- | --- | --- | --- | --- |
  | BC1 (43.0 dB) | 22% smaller, 42.4 dB | 34%, 41.6 dB | 46%, 40.5 dB | 56%, 39.2 dB |
  | BC7 (51.0 dB) | 12% smaller, 49.2 dB | 23%, 47.6 dB | 34%, 45.7 dB | 45%, 43.5 dB |

  - A racer mesh's textures (`texcompress.py --arcm --rdo`) came out 24% smaller.
  - Encoding takes about 3 s per 512x512 level.
  - It is opt-in, so nobody's textures change look unless they ask.
- **Test:** `tests/texrdo_test.py` (needs numpy, Pillow and a C compiler; not in `build.sh test`). It checks every
  format for at least 15% savings, a loss of at most 4 dB, exact cut-outs, and that ARC's own C decoder gives the
  same pixels.

## 0.10.20 — 1 Dec 2026: Zstd for textures and packs

Step 1 of the compression plan in the research doc "Game asset compression for web and PC". Allan's decision: each
step that changes `.arct` gets its own format version.

- **ARC reads Zstandard:**
  - `src/arc_zstd.c` is a decoder for RFC 8878 frames, about 400 lines with no library.
  - It handles raw, RLE and compressed blocks; Huffman literals (1 or 4 streams); FSE, RLE, predefined and repeated
    sequence tables; several frames; skippable frames. Dictionaries aren't supported, and the checksum is skipped.
  - It was checked against the reference zstd library on 625 inputs at levels -5 to 22, all exact, and on 1,800
    damaged frames under AddressSanitizer and UBSan: each was refused or survived, with no bad reads.
- **`.arct` version 2:** flag 4 means the payload is a Zstd frame. Version 1 files (zlib or raw) load as before. Flag 4
  in a version 1 file, or flags 2 and 4 together, is refused.
- **Packs:** method 2 = Zstd, and a pack that uses it is version 2. A pack with no Zstd files stays version 1.
- **Tools write Zstd when they can:** `texcompress.py` (and so `arc_import.py --compress` and `mesh2arcm.py
  --compress`) and `arcpak.py` / `web_packs.py` use Zstd level 19 when Python 3.14+ or the `zstandard` module is
  installed (`pip install zstandard`). Otherwise they write zlib as before and print one note.
  - `--zlib` on either tool writes the old formats, for games still on ARC before 0.10.20.
  - New helper module: `tools/arczstd.py`.
- **Why:** on BC1 and BC7 data from the samples, Zstd 19 came to 45% of raw against zlib 9's 49%, and unpacked about
  twice as fast.
- **Tests:**
  - Self-test `tests/test_v1020.c`: frames from the reference library, limits and damage, a version 2 `.arct`, and a
    Zstd pack.
  - `build.sh test`'s pack is Zstd wherever a Zstd module is installed.
  - `tests/zstd_roundtrip.py [--fuzz N]` checks the decoder against the library. It needs the module and isn't part
    of `build.sh test`.

## 0.10.19 — 25 Nov 2026: bugs path round the cover (navmesh fix)

Allan saw TOY BOX BLITZ's bugs get stuck behind cover.

- **Navmesh paths for wide agents:**
  - **The bug:** `arc_navmesh_path` refused every triangle edge shorter than 2 x radius. On a fine grid (half-unit
    cells from `arc_navmesh_add_grid`), every inner edge is 0.5 or 0.7 long, so an agent of radius 0.3 or more found
    no path at all.
  - **The fix:** only a gap between two points on the edge of the walkable area blocks now. Open floor made of small
    cells is open, and a real gap narrower than the agent still stops it.
  - The radius shift at outline corners no longer passes the edge's other end.
  - Self-test `tests/test_v1019.c`.
- **The demo's bugs use the navmesh:**
  - The arena floor is an 80 x 80 grid of half-unit cells, with the cells under the cover taken out.
  - Each bug heads for the robot when the straight way is clear for its whole width. Otherwise it heads for the
    furthest corner of its `arc_navmesh_path` it can reach in a straight line.
  - Each bug asks again every 0.4 s (spread over the bugs) or when it reaches the corner. Fleas hop along the same
    route.
  - New tunable `enemy.nav` (1; 0 = straight at the robot, as before).
  - New dump fields `nav_triangles` and `bugs[]` (kind, x, z, dist, goal), and a command `navdraw` that shows the
    navmesh and each bug's next corner.
  - Three new blocks in `tests/demo_check.md`.
- **Web builds offer to open in the browser (Allan's ask):**
  - `build.bat web` (ARC's and every game's) asks "Serve ... and open it in the browser now? [Y/N]" after the build.
    It defaults to No after 15 s and never asks with `ARC_NO_LAUNCH`.
  - Yes runs `tools/web_serve.py`, a small server: standard library only, the first free port from 8000, `.wasm` as
    `application/wasm`, no-cache headers so a rebuild shows on reload. It opens the page; Ctrl+C stops it.
  - `build.bat serve` serves the last web build again.
  - `./build.sh web` asks the same in a terminal, and `./build.sh serve` serves.
  - Existing games get the new scripts with `new_game.py <game> --update-scripts`.
  - Checked by `tests/launch_prompt_test.py`.

## 0.10.18 — 25 Nov 2026: the demo becomes TOY BOX BLITZ

From Allan's request (#13): `samples/demo` (SWARM) is remade to show off what ARC does now. You play a wind-up tin
robot defending a child's bedroom floor from clockwork bugs. No engine changes. New check: `tests/demo_check.md` (11 blocks, in
`build test`).

- **Art (Ludo, imported with `arc_import.py`, 3.5 MB in `samples/demo/assets/`, `manifest.json` says how):**
  - the tin robot, rigged, with idle, run, hit and death clips;
  - three bugs: the ant (swarms), the beetle (still 4 hits), and a new flea that hops;
  - alphabet blocks (the wall ring and cover), crayons and a toy drum;
  - a play-mat floor texture.
- **Look:** black cartoon outlines (`arc_mesh_style.outline`). Ludo's models are marked double-sided, so the demo sets
  them one-sided for the outline hull. A warm desk lamp with shadows, light bloom, a touch of tilt-shift.
- **Mouse look:**
  - A click captures the pointer, and the mouse turns a third-person camera (yaw, and pitch within limits). The
    gamepad's right stick turns it too.
  - WASD and the left stick move relative to the camera. Holding the mouse button fires at the crosshair. ESC lets go.
  - Tunables `mouse.sensitivity` and `mouse.invert`.
  - The jump of the pointer on the click that captures it is not a turn.
  - Keyboard-only play, `C` (the top view) and `--bench` behave as before.
- **Juice:** hit-stop, camera shake, white hit flashes, squash-and-stretch pop-ins, recoil, sparks and confetti,
  floating scores (`arc_popup_text`), a combo meter with a multiplier (x2 at 5 kills in a row, up to x5), a wave banner
  and a title.
- **Sound and font:** six Ludo sound effects played with `arc_play_var`, and a toy-box music loop. The HUD, banners
  and title use Fredoka (OFL, from google/fonts), baked with `font_bake.py --sdf`.
- **Kept:**
  - every test tunable and command, and every dump field;
  - `line_test` and `nan_test` draw SWARM's plain arena and camera, so their pixel tests read the same;
  - without the art (`--no-assets`, or no `assets/` folder) the demo runs on the code-made shapes.
- **New dump fields:** `theme`, `art`, `cam_yaw`, `cam_pitch`, `captured`, `cam_mode`, `combo`, `best_combo`,
  `multiplier`, `kills`, `hitstop`, `shake`, `kinds.{ant,beetle,flea}`, `music`.
- **New commands:** `spawn N [ant|beetle|flea]`, `spawn_at X Z [kind]`, `look YAW_DEG [PITCH_DEG]`, `capture [0|1]`.
- **Web build:** `./build.sh web samples/demo/demo.c` (and `build.bat web`) preloads the demo's assets.

## 0.10.17 — 25 Nov 2026: scroll panels (MOLTEN BREACH)

From MOLTEN BREACH's request (`incoming/moltenbreach-scroll-panels.md`): arc_ui panels taller than a phone screen can
now be limited in height and scrolled, so the game's whole-row pager (`HudPager`) can go. Existing panels draw and
behave exactly as before (the self-test compares their drawing). New check: `tests/scroll_panel_check.md` (demo
`scroll_panel_test`); self-test `tests/test_v1017.c`.

- **`arc_ui_begin_scroll(title, x, y, w, max_h, &scroll)`**: a panel no taller than `max_h` (UI units, like `w`).
  - Its content is laid out as usual, drawn clipped to the panel and moved up by `scroll` (pixels, kept in range).
  - A drag inside the panel (mouse or touch) or the wheel over it (40 pixels a step, scaled) scrolls it.
  - A drag that moves more than 6 pixels up or down presses nothing; one that goes sideways first is left to a slider.
  - A thin bar on the right shows the position when the content is taller than the panel.
  - Keyboard and gamepad focus moving to a hidden widget scrolls it into view.
  - `scroll` may be NULL (ARC keeps the position). `max_h <= 0` is a plain panel.
- **`arc_ui_content_height()`**: after `arc_ui_end`, the last panel's full height in pixels (any panel).
- **Hidden widgets**: widgets scrolled out of view take no clicks or touches and are left out of `ui` / `frame.ui`. A
  widget partly in view is listed with its visible part and `"clipped": true`, so `ui_click` presses it where it
  shows. `ui_fit` sees the visible box, so a scroll panel fits whatever its content.
- **State**: a drag under way, panel heights and ARC-kept positions are saved with the UI state (rewind, rollback);
  older states still load.
- **Agents**: new command `wheel N` (mouse wheel steps next tick, + up). `ARC_HAS_UI_SCROLL` (1017).
- The UI's drawing culls commands wholly scrolled out of view, so long lists don't fill the command buffer.

## 0.10.16 — 24 Nov 2026: agent speed tools (arc_brief, arc_report, arc_run)

From the tooling request (#12): rather than an ARC code editor, three tools that cut the time an agent spends getting
up to speed, gathering results and making MCP round trips. No engine changes. New test: `tests/agent_tools_test.py`
(on a tactics game and `samples/board`, in `build test`); `tests/mcp_test.py` checks `arc_run`.

- **`tools/arc_brief.py [GAME_DIR | FILE.c] [--out BRIEF.md] [--json] [--check]`**: a one-page brief for an agent to
  read first, instead of reading `main.c` over again each session. It gives:
  - the title, the ARC it builds against and that ARC's version;
  - the ARC the game needs: its newest engine calls, dated from `arc.h`'s version notes and `ARC_HAS_*` comments, plus
    any `ARC_HAS_*` macros it checks;
  - source files with line counts, and `file:line` of `init` / `tick` / `draw` / `dump` / `command` / `save_state` /
    `load_state`;
  - the `dump()` schema from a real headless run (`step 60`), or from the source when there is no build;
  - debug commands and how many words they take, and tunables with their defaults;
  - named meshes, assets by kind, and the engine features used;
  - with `--check`, each acceptance block's result;
  - open request issues for the game on GitHub.
  The tactics template's brief is 45 lines.
- **`tools/arc_report.py [GAME_DIR] [--seeds 1-20 --frames N --field ...] [--sessions] [--json]`**: one health report
  that exits 1 on any failure. It runs:
  - the doctor;
  - the compiler-warning check on the game's sources (MSVC when `cl` is there);
  - every acceptance file, blocks and checks passed (failed blocks named);
  - `state_check`;
  - optionally a seed sweep (min / median / max per field);
  - optionally the newest play session, with its events and each F8 bookmark's replay command.
- **MCP `arc_run`**: build if the game's or ARC's sources changed, start if not running, run a script and test
  `expect` lines in one call; it returns `PASS` / `FAIL` per line with the value each path holds. Also **`arc_brief`**
  and **`arc_report`** as MCP tools. The server's instructions now point agents at `arc_brief` and `arc_run` first.
- `new_game.py`: new games' `AGENTS.md` starts with the brief, the report and `arc_run`. `--update-scripts` adds the
  same "Start here" note to an older game's `AGENTS.md` (once).

## 0.10.15 — 21 Nov 2026: glow masks (lamps per draw), build.bat offers to launch, a Windows build fix

Self-test 2709 (9 new, `tests/test_v1015.c`). Post test: a new look, `L_GLOW`. New checks: `tests/glow_mask_check.md`
(on `samples/lights`) and `tests/launch_prompt_test.py`. Both from Grand Token Acquisition.

- **Fix: ARC 0.10.14 did not compile on Windows.** The popup code had a variable called `near`, which the Windows
  headers define as an empty macro. It is renamed. ARC and all six templates now compile with MinGW here.
- **Glow masks (GTA's car lamps):** `arc_mesh_style.emissive_mask` is a texture in the mesh's UVs. Its red, green
  and blue channels each mark a group of pixels, and group i glows `glow_rgb[i] x glow[i]` (0 = off; above about 1
  it blooms), unlit and added after lighting.
  - One mesh and one mask serve every instance, each with its own lamps on or off: indicators that blink, brake
    lights, lit windows, screens.
  - It works in all renderers and on skinned meshes. Draws with the same mesh, mask, colours and strengths batch
    together (one draw call per lamp state).
  - While any group glows, the mask takes the place of the mesh's own emissive map and colour on that draw. (The
    GL shader is at WebGL2's 16 samplers, so the mask shares the emissive map's slot.)
- **A mesh's own glow mask:** `arc_import.py --glow-mask IMG` (also `mesh2arcm.py`) stores it in the `.arcm` as a
  trailing `GLOW` block. It is lossless PNG and `--compress` leaves it alone; ARC before 0.10.15 ignores the block.
  - `arc_mesh_load` sets it; `arc_mesh_glow_mask(m)` reads it; `arc_mesh_set_glow_mask(m, tex)` sets one at run time.
  - A style's `emissive_mask` replaces it for that draw.
  - `ARC_HAS_EMISSIVE_MASK`.
- `samples/lights`: `glow_mask on|off` (G) shows two boxes sharing one mesh and mask with different lamps lit.
- **New games' `build.bat` offers to launch the game** after a plain build: `Launch <Title> now? [Y/N]`, No after
  15 s.
  - `build.bat run` builds and launches without asking, and `./build.sh run` does the same on Linux.
  - `ARC_NO_LAUNCH=1` never asks, and `headless`, `web` and `release` builds never ask. `tools/arc_mcp.py` sets it
    for its window builds.
  - Existing games get it with `new_game.py GAME --update-scripts`.

## 0.10.14 — 21 Nov 2026: template games with art and juice, a juice kit, asset manifests

Self-test 2700 (11 new, `tests/test_v1014.c`). All six templates are finished mini-games with Ludo-made models,
animation, sound, music and particles. Their acceptance checks grow to 13 blocks (169 checks).

- **Six finished template games.** `tools/new_game.py --template X` now starts from a small game, not a sketch. Each
  one keeps its rules, `dump()`, agent commands and save state, and its `NOTES.md` explains how it is built.
  - **shooter, Neon Arena:** a rigged robot (idle, run, hit, death); drones, charging beetles and a boss every 5th
    wave; combos, power-ups and crates; hit-stop and bloom.
  - **tactics, Toy Skirmish:** knights and an archer against orcs and a goblin archer, all rigged and animated (idle,
    walk, attack, hit, death). The rules resolve at once and the animation follows: units walk their path tile by tile,
    arrows fly, and hits land a moment later with a damage number. Ruins and trees.
  - **platformer, Hop Hero:** an animated hero (idle, run, jump, win), slimes you stomp, and spinning coins whose chime
    climbs as you chain them. Squash and stretch, dust, a leading camera and confetti.
  - **racer:** four karts (three AIs), boost pads, a textured road built from the track's own points, cones, tyre
    stacks and a start arch. Engine pitch follows speed (a QOA loop), skids squeal and smoke, and the field of view
    widens with speed.
  - **cards, Twenty-One:** felt, a card back, suit art and chips. Cards fly from the shoe and flip, the hole card
    turns, and chips slide to the winner; "+20" / "-10" popups.
  - **deck:** textured walls and floors; door, lift, terminal and energiser models; a droid player; security robots.
    Sparks, blasts, smoke and parts, a "!" when a robot spots you, bloom. The droid fades when a wall pulls the follow
    camera close, and is hidden in first person.
- **The juice kit (`ARC_HAS_JUICE`):** three calls every template had written by hand.
  - `arc_popup_text(pos, rgb, scale, text)` / `arc_popup_text_2d(x, y, ...)`: floating text for scores, damage and
    "+1 UP". ARC ages it, pops it in and draws it after the game's `draw()`, so it is looks only. Popups close
    together stack into a column. It shows in `frame.texts`. Also `arc_popups_clear`, `arc_popup_count`; `reset`
    clears them.
  - `arc_play_var(s, volume, pan, pitch_var)`: the same sound at a slightly different pitch each time. The pitch
    comes from ARC's own generator, so the game's `arc_rand_*` sequence and its replays are untouched.
  - `arc_yaw_to(dx, dz)`: the yaw that turns a model (front +z) toward a direction, for `arc_m4_trs_y`.
- **Asset manifests:** `tools/arc_import.py` records every import in the game's `assets/manifest.json`: the source,
  the options, the clips and `--prompt "..."` (how the asset was made). `arc_import.py --manifest --game .`
  re-imports every model from `art/` (or `--sources DIR`) the same way, byte for byte. Entries made outside
  `arc_import` (sounds, painted textures) carry a `made` note and are skipped. The templates' manifests list every
  file.
- **Model previews show the front:** `build/import/NAME.png` has a green arrow labelled FRONT +Z, so a model that
  faces the wrong way is plain to see before it is used.
- `tools/arc_import.py --texture-size N` shrinks a model's textures (512 suits props: a third of the size).
- `tools/arc_check.py` gives each check run its own `--save-dir` (a temporary folder, removed afterwards) unless the
  block sets one, so saves left by an earlier run (a high score) no longer change a check's result.
- `tools/new_game.py --template` copies the template's `assets/` folder into the new game.

## 0.10.13 — 21 Nov 2026: glowing 2D lines in bulk, a safe-area offset, music loop sections, a terrain colour map

Self-test 2689 (11 new, `tests/test_v1013.c`). New acceptance checks: `tests/offset2d_check.md`, `lines2d_check.md`,
`music_loop_check.md` (on the demo) and `terrain_colour_check.md` (on `samples/terrain`). Pictures unchanged. From
Vector Trader and Grand Token Acquisition.

- **2D drawn inside an offset (Vector Trader):** `arc_push_offset2d(x, y, w, h)` moves everything 2D after it by
  (x, y) and clips it to w x h there (0 x 0 = no clip; nested ones add up and clip inside each other);
  `arc_pop_offset2d()` ends it; `arc_offset2d()` reads the total. Wrap a HUD in the safe area with
  `arc_rectf r = arc_safe_area(); arc_push_offset2d(r.x, r.y, r.w, r.h); ... arc_pop_offset2d();`. Quads, sprites,
  text, lines, `arc_draw_lines2d` and the `frame` boxes all follow it. The offset is reset each frame, and an
  `ARC hint` names a push left open.
- **Glowing 2D lines in bulk (Vector Trader):** `arc_draw_lines2d(pts, count, width, glow, halo_alpha, rgb)` draws
  `count / 2` segments (point pairs) as one batch: a soft-edged core `width` pixels wide and a halo `glow` widths out
  on each side, one quad (6 vertices) a segment. 20,000 segments use 120,000 vertices.
  - The 2D vertex budget is `arc_app.max_2d_vertices` (0 = the old 1,048,576). Going over drops the rest of the frame
    and prints the budget and that tip once.
  - `arc_stats()` and the dump's `stats` have `vertices_2d` and `vertices_2d_max`; `frame` has `vertices_2d` and
    `lines.lines2d`.
  - `hud off` hides these lines like all other 2D.
- **Music loop sections (Vector Trader):** `arc_music_set_loop(m, start_s, end_s)` loops a looping track between two
  times after its first pass (an intro once, then the body). `arc_music_set_loop_fade(m, seconds)` (up to 2 s)
  crossfades the end into the start with equal-power gains instead of a hard jump. MP3 and QOA, sample-exact.
  `arc_music_position` stays inside the section. (0, 0) loops the whole file again.
- **`--audio-sim`:** headless runs normally have no mixer. With this flag the mixer runs at the tick rate, so
  music positions, loops and fades can be checked with no sound card (`args --audio-sim` in an arc-check block).
- **Terrain colour map (GTA):**
  - `arc_terrain_desc.color_map` and `arc_terrain_set_color_map(t, tex)` take a picture that spans the whole
    terrain. It is multiplied into the splatted ground (white changes nothing), and the four layers add texture
    detail on top. It is copied when given, so call it again after changing the picture.
  - It uses the material's detail layer, in every renderer, at 7 bits a channel. A detail layer in
    `arc_terrain_desc.material` gives way to it, with an `ARC hint`; clearing the map gives the detail back.
  - `arc_terrain_set_splat(t, rgba)` writes the whole splat map, the texture and the CPU copy, so
    `arc_terrain_layer_weight`, `arc_terrain_paint` and scatter agree with it. `arc_terrain_splat_res(t)` gives its
    side in pixels.
  - `samples/terrain` has a `terrain_colour red|map|off` command.
- **Requests as GitHub issues:** `tools/arc_request.py request.md --game NAME` files a request as an issue on the ARC
  repository, labelled `request`, so requests can be picked up while the PC that wrote them is off. `--list` shows
  the open ones. It uses `gh api` (REST); if GitHub can't be reached it saves the request in `incoming/`, as before.
  `docs/REQUESTS.md` and AGENTS.md describe it. `build test` runs a `--dry-run`.
- Feature macros: `ARC_HAS_OFFSET2D`, `ARC_HAS_LINES2D`, `ARC_HAS_MUSIC_LOOP`, `ARC_HAS_TERRAIN_COLOR_MAP` (1013).

## 0.10.12 — 21 Nov 2026: NaN-safe post effects, crisp built-in text, every arc-check block, panel positions

Self-test 2678 (15 new). New acceptance checks on the demo: `tests/nan_check.md`, `text_check.md`,
`save_path_check.md`, `command_clash_check.md`; `tools/tests/two_blocks.md` (one block fails on purpose). Pictures:
looks 28, 33, 41, 42 and 59 move built-in text by a fraction of a pixel (new baselines). From Moonbase Raid, Grand
Token Acquisition, MechBattleArc and Vector Trader.

- **Glowing black spots on GPUs (Moonbase):**
  - The hex-tiling contrast gain took `pow` of a tiny negative number when a cell weight rounded to 1.0000001. GPUs
    gave NaN, and bloom spread each one. It is clamped now, in the GL and D3D11 shaders and in the software renderer.
  - The post chain turns NaN and Inf pixels black, and negatives to 0, wherever it reads the scene: bloom's first pass
    and the composite (and so FXAA and the rest). The test is on the exponent bits, so no shader compiler can fold it
    away. One bad pixel then stays one dark pixel.
  - New command `post nan on|off`: non-finite scene pixels show magenta before the post chain.
  - `frame.post` has `nan_mode` and `nan_pixels`. The software renderer always counts them; on a GPU they are counted
    from the magenta pixels while `post nan on` is set.
  - The demo has a `nan_test` tunable: a cube whose glow is NaN, under bloom.
- **Crisp built-in text (Vector Trader):**
  - The 8x8 font is drawn on whole pixels after alignment, so half-pixel centring no longer drops rows.
  - `arc_text_fit_scale` returns whole sizes from 1 up.
  - Sizes of 1 and more are otherwise kept: nearest sampling keeps every row there, and layouts made with them still
    fit. `arc_text_snap_builtin(ARC_TEXT_SNAP_SIZES)` also rounds them, and `ARC_TEXT_SNAP_OFF` gives the old
    behaviour. `ARC_TEXT_EXACT` turns snapping off for one `arc_draw_text_ex`.
  - `frame.texts[*].scale` for the built-in font.
- **`arc_check` runs every block (GTA):**
  - Each block runs in a fresh process, named by its `##` heading, with a pass/fail line per block and `B/C blocks
    passed` on the last line; any failure exits 1.
  - Later blocks reuse the last `game` / `exe` / `args`. `continue` keeps the previous block's game running.
  - New options `--block N`, `--name TEXT`, `--fail-fast`.
  - A file with one block prints exactly what it did before.
- **Check paths (Vector Trader):** relative paths given in `args` to `--save-dir`, `--record`, `--replay`, `--script`,
  `--editor`, `--dump-at-exit` are read from the check file's folder, not from `build/`. A failed save now prints
  `ARC error save ... failed: cannot write ...` (once until a save works).
- **Command clash (Vector Trader):** when ARC's `set` finds no tunable of that name, the game's own `command()` gets the
  line. If the game handles it, an `ARC hint` says the name clashes, instead of an error.
- **Panel positions (MechBattleArc):**
  - `arc_ui_panel_offset(title, &dx, &dy)` reads where the player dragged a panel, and `arc_ui_set_panel_offset` gives
    it back, so a game can save it with its settings. It works before the panel is first shown; 0, 0 resets it.
  - `arc_ui_panel_rect(title, ...)` is last tick's rectangle after the drag.
  - Dragged panels always keep their title bar inside the window and the safe area, while dragging and after a resize.
  - `frame.ui_panels` lists title, rect and offset.

## 0.10.11 — 20 Nov 2026: thick, glowing lines and multi-touch

Self-test 2663 (16 new). New acceptance checks `tests/line_check.md` and `tests/touch_check.md` (on the demo), plus
`tests/line_width_test.py` (pixels) and `tests/touch_replay_test.py`. `tests/web_touch_test.js` sends real browser touch
events to a web build (by hand: emsdk and Playwright). From Vector Trader's requests.

- **Thick lines:** `arc_set_line_width(px)` makes the 3D lines drawn after it that many pixels wide at any distance,
  with a soft one-pixel edge. Each segment becomes a strip of triangles facing the camera, built when it is drawn,
  and every renderer draws them blended, depth tested and without depth writes, right after the thin lines.
  `arc_set_line_cap`: square (the 3D default), round or butt. Width 1, the default, is today's one-pixel line, so
  existing games draw exactly as before. About 9,000 thick segments a frame (the thick-line buffer is allocated at
  the first one); thin lines still allow 131,072.
- **Glowing lines:** `arc_set_line_glow(x)` multiplies the colour of the lines after it (thin ones too), so above 1
  they pass `arc_post`'s bloom threshold like emissive meshes. Line vertices carry this gain (20 bytes, was 16). The
  software renderer clamps a colour to 1 before blending into an 8-bit target, as GPUs do.
- **`arc_draw_lines(pts, count, model, rgb)`:** a whole wireframe (point pairs) in one call.
- **`arc_draw_line2d`** 1.5 pixels and wider now has soft edges, and butt ends unless the game calls
  `arc_set_line_cap`. Thinner 2D lines are unchanged.
- **`frame.lines`** (`count`, `thick`, `width_max`, `glow_max`, `triangles`) and `frame.dropped`. `stats.lines`
  counts thick segments too.
- **Multi-touch:** up to 10 fingers (`ARC_TOUCH_MAX`), read in `tick()` with `arc_touch_count` / `arc_touch_get` /
  `arc_touch_find`.
  - Each finger has a small id that stays while it is down, its pixels, its start point, and pressed / released. A
    lifted finger is listed for one more tick.
  - A tap shorter than a tick is still seen, and a lifted finger's id is never reused in the same tick.
  - The first finger still drives the mouse and `MOUSE_LEFT`, so existing games don't change.
  - Platforms: the web (every finger; the page still never scrolls or zooms) and Windows touch screens
    (`WM_POINTER`, found at run time, so Windows 7 still runs). A real mouse move turns touch mode off on Windows,
    as it already did on the web.
  - Fingers are part of each tick's input, so recordings, replays, rewind and the timeline include them (replay
    format 4; versions 2 and 3 are still read).
  - `arc_ui` widgets answer any finger that goes down and comes up on them, so a steering thumb doesn't block a tap.
  - Headless: `touch down ID X Y`, `touch move ID X Y`, `touch up ID` (the first scripted finger is the mouse too).
    `dump.input` has `touches`, `touch_mode` and `touch[*]`.
- **The demo** has a `line_test` tunable (a glowing wireframe, a thick line, a soft 2D line).
- `incoming/README.md` keeps the request folder in git.

## 0.10.10 — 18 Nov 2026: an MCP server for live work

Self-test 2647 (unchanged). Pictures unchanged. New build-test stage "MCP server" (`tests/mcp_test.py`). From Allan:
agents working on a running game, which the person can watch.

- **`tools/arc_mcp.py`**: an MCP server (Claude Code, Claude Desktop, any MCP client), with no packages needed. Its
  tools build the game, start it (headless or in its window), step, run any agent command, and read `frame` / `dump`
  (with `select` to return one part). They also take screenshots returned as images (shrunk, optional orbit camera),
  pick what is at a pixel, set tunables, run editor commands, test acceptance-check lines live, and reload assets.
  `arc_save_check` writes the session (every command that changed the game, and each check) as an arc-check file, so
  what was found live replays headless. `docs/MCP.md`.
- **Window builds driven through a pipe** (`--stdin` from a program, not a console): the window keeps drawing and
  answering the OS while ARC waits for a command, and ticks run only when asked. A new agent command, `live run` /
  `live hold` / `live speed X`, lets the game run on its own clock so the person can play while an agent watches.
  Headless runs and console `--stdin` are unchanged.
- **`.mcp.json`**: `tools/new_game.py` writes one for new games, and `--add-mcp` adds one to an existing game. ARC's
  repo has its own.
- `arc_check.py`: an `exe` path not found from the current folder is read from the check file's folder.

## 0.10.9 — 17 Nov 2026: `frame` in immediate mode, web loading fixes

Self-test 2647 (6 new). Pictures unchanged. New acceptance check `tests/target_immediate_check.md` (12 checks, the
target checks on `tests/target_game.c --immediate`); `tests/level_check.md` has 43 (renames with spaces). From
Moonbase's and Droids' requests.

- **`frame` in immediate mode**: games with `arc_app.immediate` draw from `tick()`, and `frame` listed only what was
  drawn while it ran, so markers, labels, texts and the meshes drawn into render targets were missing or empty. ARC
  now records every immediate tick (and the ticks re-run by `seek` / `rewind`) and `frame` lists that tick's drawing,
  render targets included (`target`, `target_box`, `frame.targets`), the same as for games with `draw()`.
- **Packs fetched together load together**: files from two packs queued in one group, interleaved, with the second
  pack's download finishing first, failed with "cannot load" for some of the first pack's files. Look-ahead now
  stops at a pack that is not mounted yet.
- **No "loaded during tick()" hint for queued loads**: a load inside `arc_load_begin` / `arc_load_end` from `tick()`
  is the intended way to stream, so it no longer asks for the hint.
- **`arc_pack_fetch` in a web build without packs** (no `arc_packs.txt`) is done at once and fetches nothing, as on
  desktop, instead of requesting a pack file that does not exist.
- **`arc_file_listed(path)`**: true when a file is in the assets or in a web pack that can still be fetched (listed in
  `arc_packs.txt` and not failed). Use it for "is this level there?" before queuing it; `arc_file_exists` is only true
  once the pack is in.
- **Doctor false alarms**: names the game writes (`arc_screenshot`, `arc_image_save_png`, `arc_file_write`,
  `arc_level_save`, `arc_save_write`, `fopen(.., "w")`), names in comments, `arc_packs.txt` and the `.arcpak` files of
  `WEB_PACKS` are no longer reported as missing assets; a line with `doctor: not an asset` is skipped. The version
  note prints `0.10.6`, not `1006`.
- **Quoted words in commands**: `editor rename "Cargo Hold"` (or `editor rename Cargo Hold`, every word after it) and
  `editor setting title "Deck One"`; any agent command can keep spaces inside "double quotes". `type` is unchanged.

## 0.10.8 — 16 Nov 2026: level files and a full deck editor

Self-test 2641 (27 new). Picture look 28 (the editor in a small window) changed: the panel has a Select tool and a Test button. New acceptance checks `tests/level_check.md` (40 checks) and `tests/level_launch_check.md`
(7), on `tests/level_game.c`. The `deck` template uses all of it. From Droids' deck-editor request.

- **Level files (`arc_level`)**: a text format ARC reads and writes: layers of `|row|` lines (any printable ASCII),
  `key = value` settings for the file and for each layer, and `object X Y kind name=value ...` lines per layer.
  Values are bare words or "quoted". Saving writes the same text for the same level, so files diff well and a saved
  file loads and saves back byte for byte. A malformed file is refused with `file:line: why` (`arc_level_error`).
  `arc_level_load` / `parse` / `save` / `reload` / `text`, layers (`add_layer`, `cells`, names), settings
  (`get` / `set`, numbers too), objects (`object_add` / `remove` / `move` / `get` / `set` / `at`). With `--hot` a loaded
  level reloads when its file changes (`arc_level_reloaded`); cells keep their memory when sizes are unchanged.
- **The editor edits a level** (`arc_editor_desc.level`, `level_path`): its layers are the grids, save writes the file
  (then calls `save` if given), load reads it back.
  - **Objects tab** (`objects`: kinds with fields INT, NUM, TEXT, FACING, CHOICE, BOOL, optional or with defaults):
    place, pick, drag, delete; the selected object's fields in the panel (- / + steps, typing numbers and text,
    facing and choices cycle). `object_mesh` draws them in the editor's 3D view; `objects_changed` is called after
    each change.
  - **Layer tab**: the layer's name and `layer_fields` (its settings).
  - **Copy, cut, paste**: the select tool (M), CTRL+C / X / V with the objects inside; R turns the clipboard 90
    degrees and F mirrors it (FACING fields turn with it); DEL clears. Each is one undo step.
  - **Undo** covers cells, objects, settings and names together (one step per edit).
  - **Onion skin** (O): the layer above, then below, faintly in the 2D view, objects too.
  - **Test-play** (T, `playtest(layer, x, y)`): a copy of the level goes to `level_path.playtest`, the editor closes
    and the game starts there; F2 comes back where it was with the edits.
  - **`--editor [FILE]`** starts in the editor (F2 then works on any build); FILE is read into the level.
  - Agent commands: `editor object add|set|move|del|select|list`, `setting`, `rename`, `select`, `copy`, `cut`,
    `paste`, `clear`, `rotate`, `flip`, `onion`, `playtest`, `tab`, `kind`. `dump`'s `editor` lists the objects
    (with their fields), the settings, the selection, the clipboard and the onion layer.
  - Games without `level` behave as before (copy and paste of cells, the onion skin and test-play work for them too).
- **`deck` template**: its decks are an `arc_level` (`decks.arclvl` replaces `decks.txt`); enemy objects with `hp` and
  `facing`; each deck's `light`; a validate hook (a start or lift on every deck, no enemy in a wall); test-play
  restarts on the chosen deck and cell; `dump.player` gives the player's cell.
- `arc_check`: `editor.objects[0].fields.class` and the rest read as any dump path.
- Macro `ARC_HAS_LEVELS`.

## 0.10.7 — 16 Nov 2026: `frame` sees inside render targets

Self-test 2614 (unchanged). New acceptance check `tests/target_check.md` (`tests/target_game.c`: a 3D view drawn into
a half-size target, scaled onto the screen, HUD on top). From Moonbase Raid, whose 3D view is drawn that way.

- **`frame` lists what is drawn into render targets** (passes into targets other than mirrors and viewports): meshes,
  markers, texts, sprites and rects drawn there carry `"target"` (the name from `arc_texture_set_name`, else `"#id"`);
  meshes also `"pass"`. `box` is on the screen, placed through the last `arc_draw_texture_ex` / `arc_draw_sprite` of
  that target (and of a target it was drawn into, up to 4 deep); `target_box` is in the target's pixels. A target never
  drawn on the screen keeps target pixels in `box` and says `"on_screen_box": false`. A target drawn rotated isn't
  placed.
- `frame.targets[*]`: each pass into a target: `pass`, `target`, `size`, camera `eye`, `meshes`, and `on_screen_at`
  (where the whole target landed).
- `arc_draw_texture_ex` is listed in `frame.sprites` (it wasn't).
- Markers drawn into a target say so (`frame.markers[*].target`). Marker shapes are names (`"ring"`), as before.
- Macro `ARC_HAS_FRAME_TARGETS`.

## 0.10.6 — 16 Nov 2026: MechBattleArc fixes (landscape card, shoulder stripes, blank sheets)

Self-test 2614 (11 new). New acceptance check `tests/card_check.md`; `tests/review_check.md` has 4 more checks; picture
look 92 (`L_PATARM`, stripes on the arms only) in `test_post`. Three requests from MechBattleArc.

- **`arc_ui_require_landscape` with any UI font:** the card's text is in the UI's font and scale (`arc_ui_set_font`,
  `arc_ui_scale_auto`), the first line (up to `\n`) as a title at twice the size, the rest below, wrapped to 88 % of the
  window; a title word wider than that shrinks the title. Before, it took the built-in font's size and handed it to the
  UI font as its scale, so a 48 px SDF font came out several times too big. The card's lines are now the UI's widgets
  (`ui`, `ui_fit` see them; what the card covers is left out).
- **Paint-pattern parts:** joints named `*Shoulder*` or `*Clavicle*` count as `ARC_PART_ARMS` (mixamo shoulder pads
  keep the arms' stripes). New `arc_paint_parts_rule(pattern, part)`: the game's own joint names (`*` and `?`, case
  ignored), tried before the built-in ones, the latest first; part 0 removes a rule, NULL removes them all.
- **`sheet` was blank with the HUD hidden:** `hud off` dropped every 2D draw on the screen, which is how a sheet copies
  each cell and writes its label. Sheet frames now draw with ARC's own state whatever the game set: HUD shown, no post,
  fog, rim, environment, shadows, reflection, camera override, world mask or cutaway (the game's settings come back
  after). Empty cells are the background colour, not transparent.
- `sheet` reports each cell's `filled` and `label_ink` (shares of the picture and of the label row unlike the
  background); `arc_check` reads them as `sheet.cells[*].filled`. `arc_check` also has `min(path)` / `max(path)`.
- Macro `ARC_HAS_PART_RULES`.

## 0.10.5 — 16 Nov 2026: several gamepads

Self-test 2603 (13 new). Raised by the split-screen work (0.10.2): ARC read only the first pad.

- **Up to `ARC_MAX_PADS` (4) gamepads:** `arc_pad_count`, `arc_pad_is_connected(pad)`, `arc_pad_down` / `pressed` /
  `released(pad, button)`, `arc_pad_axis_of(pad, axis)`, `arc_pad_first`, `arc_pad_any_pressed(&button)` ("press A to
  join"). Pad N keeps its number while connected: Windows the XInput player number (all four slots are read; empty
  ones are asked every 2 s, staggered), Linux the order evdev pads were found (a new pad takes the lowest free
  number), web the browser's gamepad index.
- The `ARC_PAD_*` keys and `arc_pad_axis` / `arc_pad_connected` still read the first connected pad: one-player games
  are unchanged, and the scripts' `tap PAD_A` / `axis LX` still drive it.
- Replays record every pad: format 3. Format 2 replays still play (their pad becomes pad 0).
- Agents: `pad N connect|disconnect|press B|release B|axis A V`; `dump` lists the connected `pads`.
- `docs/split-screen.md`: "pad N drives player N" and "press A to join".
- Macro `ARC_HAS_PADS`.

## 0.10.4 — 16 Nov 2026: real-time (rollback) matches online

Self-test 2590. `tests/relay_rollback_test.py` (new): 3000-tick netarena matches at 80 ms lag, 5 % loss and 20 ms
jitter through a local relay, direct and relayed, three players, a dropped player and a dropped hub; also with a
Windows player (MinGW, Wine) against a Linux hub. LAN rollback (`rollback_test.py`), turn-based relay
(`relay_test.py`) and LAN turns (`net_test.py`) unchanged. From Droids' real-time online request.

- **Rollback matches through the relay** (desktop builds): the same calls as on a LAN (`d.mode = ARC_NET_ROLLBACK`,
  `arc_net_host_online` / `arc_net_join_online`, `arc_net_start`). After the start each player registers a UDP socket
  with the relay's UDP port (the same number as its TCP port); datagrams go through the relay, or straight to the other
  player once hole punching works (tried at once, re-checked; a quiet direct path falls back to the relay after
  1.5 s). The lowest player in the match is the hub (the LAN host's part: passes inputs on, decides drops). A player
  who leaves or goes quiet is dropped and reported; if the hub goes, the others are alone.
- **arc_relay**: a UDP socket on its port: `REG` (slot + HELLO token), `FWD` between a room's registered players,
  `PEERS` (public addresses for hole punching); rate-limited per room. Open UDP 47880 next to TCP.
- `--net-lag MS`, `--net-loss PCT`, `--net-jitter MS` (the `--net-sim` settings one at a time); `--net-relay-only` /
  `net direct off` (no hole punching). `dump`: `net.rollback.online` (hub; each peer's `path`, datagrams direct and
  relayed). The rollback count and deepest rollback were already there (`rollbacks`, `max_depth`).
- **Browsers:** not included. A browser's only UDP-like path is WebRTC, and talking to it would need DTLS + SCTP + ICE in
  the relay and every desktop build: too big without libraries. A web build that hosts a rollback room is refused with
  that reason; one that joins plays alone.
- Fixed three clang conversion warnings in `samples/shaders/shaders.c`.
- Macro `ARC_HAS_ONLINE_ROLLBACK`.

## 0.10.3 — 16 Nov 2026: deck crawler template, 3D tile editor view, editor layers

Self-test 2590 (15 new). Templates 6 (the new `deck` template: 31 acceptance checks). Post test unchanged (397 on the
software renderer); the 0.10.2 pictures are unchanged on all three renderers. From Droids' deck-template request.

- **Template `deck`** (`tools/new_game.py DIR --template deck`): a ship of three indoor decks from text maps (`#` wall,
  `D` door, `K` locked door, `T` terminal, `L` lift, `E` energiser, `S` start, `e` enemy).
  - Rooms found from the map become cells, doors portals, so rooms behind shut doors aren't drawn in first person.
  - Doors slide open when someone comes near; locked doors open after their deck's terminal is used.
  - Lifts change deck (lifts that line up join); an energiser repairs you.
  - Fog of war (`arc_set_world_mask`), a minimap and line of sight.
  - Enemies: `arc_brain` + `arc_senses` + nav agents on each deck's navmesh; shots both ways; camera rigs (top-down,
    follow, first person).
  - Each room has a light; a cleared deck's lights go dim (reported in `dump`).
  - Saves (`save` / `load`, `save_state`), `dump`, agent commands (`deck N`, `tp X Y`, `open_doors`, `clear`, `use`,
    `lift up|down`, ...), and the deck editor with every deck as a layer, saving `decks.txt` in the format the game loads.
- **Tile editor, its own 3D view:** `arc_editor_desc.tile_mesh` gives the meshes the game builds for a cell (walls raised,
  doors, lifts, kit). V (or `editor view 3d`) shows the grid that way from the editor's own orbit camera; orbit, pan and
  zoom with the mouse, paint as in 2D. It's drawn in a viewport with the game's lights, sky and post, without fog of war
  or cutaway. V now cycles 2D → own 3D → the game's view.
- **Tile editor layers:** `arc_editor_desc.layers` / `layer_count` / `layer_names`: several grids of one size (decks,
  floors); PAGE UP / DOWN, `arc_editor_set_layer`, `editor layer N`. Undo goes back across layers.
- `arc_editor_view` / `arc_editor_set_view`, `arc_editor_layer`, `editor orbit`; the dump's `editor` object adds `view`,
  `layer`, `layers`, `hover`. The 2D editor is unchanged.
- `build.sh` / `build.bat` compile with `-Iinclude` / `/Iinclude`, so a game file that includes `"arc.h"` builds from the
  ARC folder (`arc_check.py` with `game templates/deck/main.c`).
- Macro `ARC_HAS_EDITOR_3D`.

## 0.10.2 — 16 Nov 2026: split-screen viewports

Self-test 2575 (10 new). A new arc_check stage (`tests/split_game.c`, 13 checks). Post test 397 on the software
renderer (3 new looks). The 0.10.1 pictures are unchanged on the software renderer, GL and D3D11. From Droids'
split-screen request.

- **Viewports:** `arc_viewport_begin(x, y, w, h)` / `arc_viewport_end()` in draw. Everything between them is drawn
  into that rectangle of the window as if it were the whole screen.
  - Inside one, `arc_width` / `arc_height` / `arc_aspect`, `arc_target_width`, 2D, text, `arc_safe_area`,
    `arc_mouse`, `arc_world_to_screen` and `arc_screen_ray` all work in the viewport's own pixels, so HUD code
    doesn't change.
  - Each viewport gets its own sky, light tiles, sun shadow cascades fitted to its camera, light shadows, planar
    reflection and the `arc_set_post` effects (SSAO, bloom, FXAA, ...). Render targets work inside one.
  - Lights added inside a viewport light only that viewport; lights added outside light every viewport.
  - A window-sized viewport gives the same picture as the screen on all three renderers (exact on the software
    renderer and D3D11, within 1 on GL). Two 320 x 180 viewports side by side each match a full-window 320 x 180
    render of their camera exactly (software renderer, `tests/split_check.md`).
  - Up to `ARC_MAX_VIEWPORTS` (4) a frame; a viewport left open is closed after draw. A frame with no viewports
    draws exactly as before.
  - On D3D11 with MSAA, viewports are drawn without it.
- **UI made in tick:** `arc_viewport_begin` / `end` outside a frame set an area: sizes, the mouse, the safe area and
  the anchored panels work in it, and the widgets are drawn in it.
- **Picking:** in tick, `arc_screen_ray(px)` goes through last frame's viewport under `px`. `arc_viewport_at`,
  `arc_viewport_rect`, `arc_viewport_count`, `arc_viewport_current`, `arc_viewport_world_to_screen`.
- **Camera rigs:** `arc_cam_rig.aspect` (0 = the window's), for TOPDOWN bounds in a viewport.
- **Agents:** `frame` lists `viewports` (rect, camera eye and direction, meshes with counts); text drawn in a viewport
  is listed at its window position. The `camera` / `cam rig` overrides change only the window's camera.
- `docs/split-screen.md`, including gamepads: ARC reads one pad today, so two players means keyboard + pad.
- Macro `ARC_HAS_VIEWPORTS`.

## 0.10.1 — 16 Nov 2026: crisp fonts, UI that fits any window, review sheets, paint patterns

Self-test 2565 (14 new). A new arc_check stage (`tests/review_game.c`, 8 checks, including `ui_fit` at 7 sizes and
a 3-cell sheet). Post test 382 on the software renderer (4 new looks). The 0.10.0 pictures are unchanged on the
software renderer, GL and D3D11; the GL shaders were also checked as GLSL ES 3.00. From MechBattleArc's crisp-fonts,
UI-layout, review-sheet and paint-pattern requests.

- **Distance-field fonts:**
  - `tools/font_bake.py --sdf [--spread 6]` bakes one `.arcf` (48 px is plenty) that draws sharp at any size:
    `arc_font_draw_ex(f, x, y, px / 48.0f, ...)`. Measured against bitmaps baked at 11, 14, 17.5, 23 and 64 px, the
    stem widths stay within a pixel.
  - The edge is smoothed over one screen pixel the same way on every renderer.
  - The file format grows a flag (bit 2) and a spread byte; old `.arcf` files load as before.
  - `arc_font_is_sdf`. `arc_text_snap` (on by default) starts lines of baked-font text on whole pixels.
- **UI layout:**
  - `arc_ui_scale_auto(1280, 720, min, max)` follows the window, on whole-pixel text sizes with a bitmap UI font.
  - `arc_safe_area()`: on the web this comes from `env(safe-area-inset-*)` through the shell's CSS variables. On
    desktop `--safe-area L,T,R,B` pretends there are insets, for tests.
  - `arc_ui_begin_anchored(title, ARC_ANCHOR_*, ox, oy, w, h)`: corners, edges or the centre of the safe area, in UI
    units. The panel shrinks to fit when the window is too small.
  - `arc_orientation()`, and `arc_ui_require_landscape(text)` (a "turn sideways" card).
  - The `ui_fit 1280x720 800x600 ...` command runs one tick at each size and reports widgets outside the window or
    safe area, or overlapping each other, as ARC errors.
- **Review sheets:**
  - `arc_camera_fit(base, box_min, box_max, aspect, margin)` keeps the view direction and field of view
    (perspective or orthographic) and centres the box. It was checked on a 1 x 2 x 1 box at aspects 0.5, 1 and 2.35.
  - `arc_sheet_add(mesh, model, style, label)` in draw, then the `sheet FILE.png [COLS] [cell WxH]
    [bg RRGGBB|transparent] [margin M]` command: one auto-framed cell per mesh, the same light, its label
    underneath. "transparent" gives real alpha.
  - `shot FILE.png crop [MARGIN]` trims to what differs from the corner colour.
- **Paint patterns:** `arc_mesh_style.pattern`, computed by the shader from the bind-pose position, so it stays put
  on skinned meshes. Every renderer, static and skinned meshes; draws with the same pattern still batch.
  - Kinds: `ARC_PAINT_STRIPES` (`cross` for crosshatch), `_CHECKER` and `_DOTS` (on each face's own plane: square
    cells, round dots), `_SPLIT`, `_NOISE` (camo, `seed`). Plus `scale`, `width`, `angle`, `offset` and its own
    `rgb`.
  - `part_mask` (`ARC_PART_HEAD / TORSO / ARMS / LEGS`) comes from each vertex's strongest joint, with mixamo-style
    names.
  - `armour_mask` limits the pattern to `paint_mask`'s red, so trim and joints keep `tint2` / `tint3`.
  - Without a pattern nothing changes.
- `tests/fonts`: DejaVu Sans baked for the text test (README with the licence).
- Feature macros `ARC_HAS_SDF_FONTS`, `_UI_LAYOUT`, `_SHEETS`, `_PAINT_PATTERNS`.
- Inside:
  - 2D batches carry a distance-field factor (GL `u_sdf`, D3D cbuffer b3).
  - Mesh batches carry a paint-pattern index into a per-frame table. D3D cbuffer M grows to 768 bytes and is also
    bound to the vertex shader.
  - The software renderer interpolates 4 more attributes, only for patterned batches.

## 0.10.0 — 15 Nov 2026: AI brains, senses, shots, camera rigs

Self-test 2551 (73 new). A new arc_check stage (`samples/action`, 13 checks). Post test 367 on the software
renderer (one new look: tracers, a plasma bolt lighting a wall, a scorch). The 0.9.9 pictures are unchanged on the
software renderer, GL and D3D11. From Droids' AI-behaviour, weapons and camera-rig requests. All four modules are
plain data with fixed sizes, use ARC's deterministic maths, and give the same results after save / load.

- **AI brains** (`arc_brain`): state machines as data.
  - `arc_brain_def` holds states (enter / tick / exit callbacks) and transitions, tried in order: blackboard floats
    and ints, time in state, one-tick triggers, the game's own tests, `ARC_BRAIN_ANY`. One switch per update.
  - `arc_brain` per agent: state, time, blackboard, the last 8 changes.
  - `arc_brain_go` (from a callback) and `arc_brain_force`.
  - `arc_brain_watch` puts a group in `dump` (`"brains": {"droid": [{"state": "SEARCH", ...}]}`) and adds the
    `brain GROUP N STATE` command.
- **Senses** (`arc_senses`): up to 64 agents, 4 targets each.
  - Sight: a view cone and range, the game's line-of-sight test (ready-made ones for collision worlds and physics),
    up to 9 sample points per target, and a build-up, so a glimpse takes a moment and partial cover takes longer.
  - Hearing: `arc_senses_noise`, muffled through walls.
  - Memory: last known position, time and how (seen / heard / told), forgotten after `forget` seconds.
  - `arc_senses_alert` shares memories within a radius; `arc_senses_search_points` gives navmesh points around a
    last known position.
  - `arc_senses_draw`; `arc_senses_watch` puts them in `dump`.
- **Shots**: `arc_shot_fire` (hitscan, or projectiles moved by `arc_shots_update`), rays or spheres.
  - They hit the grid (the game's `blocks(x, z)`), collision worlds, physics bodies and the game's own moving
    targets (`arc_shots_targets`: spheres and capsules). The nearest hit wins. A shot never hits its owner, and layer
    masks apply.
  - `arc_shots_hits` returns this tick's hits; `arc_shot_cast` does the same walk for aim checks.
  - Looks: tracers (thin, or wide additive streaks), projectile streaks, impact decals, sparks (`arc_shots_fx`),
    3D sounds, and short lights at the muzzle, the impact and on projectiles.
  - The state goes into ARC's snapshots (rewinds, `state_save`) by itself; `arc_shots_save` / `_load` for a game's
    own saves. `frame` lists tracers and projectiles.
- **Camera rigs** (`arc_cam_rig`): TOPDOWN (orthographic, kept inside bounds), FOLLOW, ORBIT, FIRST, FIXED.
  - Follow lag on the target and the facing.
  - FOLLOW and ORBIT keep a sphere out of walls (grid, collision world, physics: `arc_cam_rig_set_world`). The eye
    pulls in at once and eases back out over the lag, so it never pops outward.
  - `arc_cam_rig_blend` switches views smoothly; orthographic <-> perspective goes through a matched view (the aim
    point stays put while the field of view opens).
  - `arc_cam_rig_shake` (trauma that decays by itself).
  - Commands: `cam`, `cam rig KIND|off` (also over a game that has no rig), `cam shake N`. `frame.camera.rig`.
- `samples/action`: four security droids that patrol, notice, attack, call each other, search and flee, against a
  player with hitscan bolts, plasma that lights the walls, and four blended views. `tests/action_check.md` checks it.
- Feature macros `ARC_HAS_BRAIN`, `_SENSES`, `_SHOTS`, `_CAM_RIG`. The header still compiles as C++.

## 0.9.9 — 15 Nov 2026: grid tactics, ground markers, tile maps, fog of war, cutaway, burnt models

Self-test 2478 (28 new), a new arc_check stage (samples/board), post test 364 on the software renderer (18 new checks;
the 0.9.8 pictures are unchanged on the software renderer, GL and D3D11 with standard and reversed depth). From
MechBattleArc's grid-tactics and ground-marker requests and Moonbase Raid's items 1-4.

- **arc_board** (grid tactics, plain data, integer maths, deterministic):
  - per tile a move cost (0 = blocked), cover (none / half / full, full blocks sight) and an occupant;
  - `arc_board_los`: symmetric (A sees B exactly when B sees A; checked on 10 000 random pairs), with the best cover
    on the way; corners count as half cover; occupants block unless `ARC_BOARD_IGNORE_UNITS`;
  - `arc_board_reach` (Dijkstra within a budget, 4- or 8-connected, no corner cutting; checked against brute force on
    200 boards) and `arc_board_path` (A*, ties in a fixed order);
  - `arc_board_arc` (front / rear 120 degrees, sides 60, for 8 facings), `arc_board_dir`, `arc_board_range`
    (Chebyshev or Manhattan), `arc_board_edge_tiles` (drop zones, exits).
- **Ground markers**: `arc_draw_marker` draws tiles (rounded corners), rings, discs, arrows, chevrons and diamonds.
  - Fill, edge (screen pixels), dashes and pulse; `on_top` shows a faint copy through units.
  - They follow uneven ground (a height callback, a terrain, or a flat y) and never z-fight, even at grazing angles.
  - Labels ("DROP ZONE") are drawn as text above them.
  - Batched into pooled meshes; listed in `frame.markers` (labels in `frame.texts`).
  - `samples/board`: a board with reach, path and line-of-sight markers; `tests/board_check.md` checks it.
- **Tile maps** (Moonbase Raid 1): texture arrays of up to 64 layers; a mesh can take its colour from an array at a
  layer chosen per draw (`arc_mesh_set_texture_array`, `arc_draw_mesh_layer`, `arc_mesh_style.tex_layer`), still one
  batch. `arc_draw_tiles` draws a grid with a mesh, layer, quarter turn and tint per cell: one draw call per mesh kind.
- **Fog of war** (Moonbase Raid 2): `arc_set_world_mask` darkens every 3D draw (meshes, skinned, decals, stamps,
  particles, markers) by a texel-per-tile mask, with soft edges, the same on every renderer.
  `arc_mesh_style.no_world_mask` leaves a mesh out.
- **Cutaway** (Moonbase Raid 3): meshes marked with `arc_mesh_set_cutaway` lose what is above a keep height near the
  eye-to-focus line (`arc_set_cutaway`: clip or dither fade), with a dark cap on the cut. Shadows come from whole walls.
- **Darken and char** (Moonbase Raid 4): `arc_mesh_style.darken` (towards black, texture detail kept) and `charred`
  (darkened, soot mottling, bright scratches) work on textured models.
  - Load-time image operations: `arc_image_multiply`, `arc_image_overlay` (normal, multiply, screen, overlay, add;
    stretched or tiled), `arc_image_noise` (wraps, so tiling textures still tile) and `arc_image_char`.
- Feature macros `ARC_HAS_BOARD`, `_MARKERS`, `_TILES`, `_WORLD_MASK`, `_CUTAWAY`, `_DARKEN`.
- Inside: per-instance flags are packed into existing instance floats, since WebGL2 allows only 16 vertex
  attributes. The world mask uses texture unit 16, which keeps fragment samplers at WebGL2's minimum of 16.

## 0.9.8 — 15 Nov 2026: ragdolls, a rollback match in the determinism check, faster headless runs

Self-test 2450 (34 new), a new build-test stage (headless tools), post test 346 (pictures unchanged). The determinism
check has 7 scenarios; the first five hashes are unchanged, so 0.9.7 physics, navigation and terrain give the same
results. Ragdoll and rollback hashes match on gcc and clang (-O0 to -O3, with and without FMA, ISO and GNU modes) and on
MinGW (Windows C runtime); MSVC and Emscripten are checked by `build.bat test` and `tests/det_check.c`.

- **Ball joint limits**: `arc_joint_desc.cone` / `cone_axis` keep a ball joint's child axis (`axis`) inside a cone fixed
  on the base, and `limit` / `lower` / `upper` now bound a ball joint's twist about its axis.
  - Both are speculative rows, like the hinge's limits.
  - `arc_physics_joint_angle` reads a ball joint's twist; `arc_physics_joint_swing` reads its angle from the cone's centre.
  - `arc_physics_draw` shows the cone.
  - The physics state format is now "PHS3" (0.9.7 states don't load).
- **Ragdolls**: 11 capsules on joints with human limits:
  - ball joints with cones and twist at the waist, neck, shoulders and hips;
  - one-way hinges at the elbows and knees.
  `arc_ragdoll_from_pose` builds one from a skinned character's pose:
  - its joints are found by name (mixamo, Unreal and Blender styles), in any scale (a centimetre mixamo rig works);
  - an optional earlier pose gives each part its motion.
  `arc_ragdoll_pose` gives the skeleton back as the ragdoll lies, to draw the mesh with. Also `arc_ragdoll_humanoid`
  (no skeleton), `arc_ragdoll_draw` and `arc_ragdoll_remove`. Parts don't collide with each other (a shared layer).
  `samples/physics`: F drops ragdolls onto the pyramid.
- **Determinism check**: two new scenarios.
  - "ragdoll": two ragdolls and a crate on a slope.
  - "rollback": two machines in one process play a real-time rollback match over a simulated bad network, using ARC's
    own rollback code. Lag, jitter, 8% loss and duplicates make predictions go wrong, and physics with a ragdoll is
    run again from snapshots. Both machines must agree, and match the golden hash.
  `det_check` shows 7 rows.
- **Headless runs** (Moonbase Raid, MechBattleArc):
  - `--draw-last N`: immediate-mode games used to draw their render targets on every headless tick. Now only the last N
    ticks before the end, or before a shot, are drawn. A 120-tick screenshot of a game with post effects in a target
    took 44 s and now takes 0.85 s, with the same picture.
  - `--shot-at 40,80,120` (or `40=name.png`): screenshots after those ticks, drawn only then; the run ends after the
    last one when there is no `--frames`.
  - `--no-assets`: loaded images keep their size (`arc_texture_size`) and an average colour, sounds their length
    (`arc_sound_length`) but no samples. A test game with six 2048 x 2048 textures and a 30 s sound used 156 MB and now
    uses 56 MB, with the same dump.
  - The `reset` command (and `arc_reset`, always ARC's) returns to the state right after init: tick 0, the seed, vars
    and `--set` values. Games without save_state run init again.
  - `tools/arc_batch.py` runs many agent scripts through a few persistent `--stdin` processes (`-j`), with `arc_reset`
    between them, and writes one JSON line per case. Results match a fresh process per case.
  - `tests/headless_tools_test.py` checks all of these in `build test`.
- **`arc_import` / `mesh2arcm`**:
  - `--fit X Y Z` scales each axis to an exact size; `--fit-uniform X Y Z` fits inside a box;
    `--origin bottom|centre|back` places (0, 0, 0).
  - The final bounds are printed, and are in `--json` as "bounds".
- **Feature macros**: `ARC_HAS_NET` ... `ARC_HAS_RAGDOLL` in `arc.h`, one per feature group, valued with the version
  each arrived in.
- **Small text**: a one-time `ARC hint` when the built-in 8 px font is drawn below 8 px, or a baked font far below its
  size (strokes drop out and can look blank on the software renderer).
- Later (15 Nov), after MSVC's C4244 warnings kept turning up on Allan's PC:
  - A **warnings** stage in `build test` (`tools/warn_check.py`) compiles everything ARC ships: the engine (windowed
    and headless), every sample, every template, the test programs and `arc_view`.
    - On Windows it uses real MSVC with `/W3 /WX`: any warning fails the stage, with its file and line.
    - Elsewhere, clang's conversion warnings stand in: int, 64-bit or double values turned into float, and `size_t`
      into `int`.
    - The rest of the test still runs when it fails.
  - `warn_check.py FILES` checks a game's own sources the same way.
  - The 52 such spots in ARC were fixed, mostly `(float)` casts on ints in samples, templates and tests. One was a
    double tested as a bool in `arc_net.c`. No values changed: the determinism hashes are the same.
  - AGENTS.md has the rule for game code: `f` on float literals, `(float)` on ints given to floats.
  - Also `samples/demo`: an enemy's hit points were set from int constants (C4244).

## 0.9.7 — 14 Nov 2026: physics joints, terrain chunk culling, a cross-machine determinism check

Self-test 2416 (34 new); post test 346 software (pictures unchanged). The determinism hashes match on gcc and clang (-O0
to -O3, with and without FMA, ISO and GNU modes) and MinGW on the Windows C runtime; MSVC and Emscripten are checked by
`build.bat test` and `tests/det_check.c`.

- **Joints** (`arc_physics_add_joint`): hinges and ball joints between two bodies, or a body and the world (b = 0).
  - Pivot and axis are given in the world as the bodies stand.
  - Hinges take limits (`lower` / `upper`, radians) and a motor (`motor_speed`, `motor_torque`), changeable later
    (`arc_physics_joint_limits`, `_joint_motor`). `arc_physics_joint_angle` reads a's turn relative to b,
    `_joint_impulse` the pivot's load (for breakable joints).
  - Joined bodies pass through each other unless `collide`.
  - Solved with the contacts: sequential impulses, warm-started:
    - the pivot is a 3 x 3 block;
    - the hinge axis takes 2 angular rows;
    - limits are speculative rows (a gap may close in a step, no further);
    - the motor's impulse is capped by torque x dt.
  - Joined pairs wake and sleep together. Removing a body removes its joints. Joints are in `arc_physics_save` /
    `_load` (state format "PHS2") and drawn by `arc_physics_draw`.
  - Only + - * / and sqrt, as the rest of the physics: the hinge angle uses ARC's own atan2.
- **Terrain chunk culling**: `arc_terrain_draw` skips chunks out of view.
  - With sun shadows on, each chunk's box is first stretched away from the sun by the longest shadow the terrain
    can throw, so hills just off screen still shade the view.
  - With a reflection plane on, every chunk draws.
  - `arc_terrain_drawn` / `_chunk_count` / `_set_culling`. The terrain post look and the terrain sample (sun shadows)
    are pixel-identical with culling on.
- **Cross-machine determinism**: `tests/det_scenarios.h` runs five fixed scenarios and hashes every float of their
  state:
  - physics with a ramp, a hinge with limits and a motor, a rope, and a kinematic pusher;
  - navigation paths and agents;
  - terrain heights, normals, rays and scatter;
  - splat rules;
  - `arc_dmath`, `arc_rng` and noise.
  The self-test checks them against golden hashes. `tests/det_check.c` shows them in a window or web page (`build.bat
  tests\det_check.c`, `build.bat web tests\det_check.c`); `--trace FILE` writes a hash every few steps, and
  `tools/det_compare.py A B` names the first step two machines part. Fixes it found:
  - `src/arc.c` now turns off fused multiply-add for all of ARC on clang/Emscripten (`STDC FP_CONTRACT`), MSVC
    (`fp_contract`) and gcc (`GCC optimize`: gcc's GNU mode fused on any FMA CPU and gave other physics, navigation,
    terrain and dmath results).
  - The physics contact list sorted equal keys in whatever order the C library's `qsort` chose; ties now keep a fixed
    order.
  - Navigation's slope test and terrain's slope rules and scatter turns use `arc_dmath` instead of the C library's
    trig.
- `samples/physics`: a rope of capsules on ball joints and a motor-driven gate on a hinge with limits.
- AGENTS.md: joints, and the determinism rules for games, among them never two `arc_rng` draws in one call's
  arguments (C leaves their order open: gcc and clang differ, which the check caught in its own first draft).
- Later fixes (15 Nov): terrain culling read the view matrix through a pointer into a temporary (clang
  `-Wdangling` on the web build; it worked, but the compiler could reuse that memory); MSVC C4244 warnings in the joint
  solver and `det_check`; an unused-function warning for sessions on the web.

## 0.9.6 — 14 Nov 2026: terrain with splatting and instanced scatter

Self-test 2382 (39 new); post test 346 software (1 new look). Every earlier picture is identical on all three
renderers in all three depth modes. This completes the "AI items 1-7, then engine features 1-5" plan (0.9.0-0.9.6).

- **Splatting in the renderers** (all three): `arc_material.layers` (an `arc_texture_array` of 1-4 ground textures),
  `layer_scale[4]` and `splat_sharpness`. The mesh's own texture becomes the splat map (r, g, b, a = layer weights at
  the mesh's UVs); each layer is mapped from world x, z at its own scale, trilinear and repeating. Sharpness above 0
  blends by height (each layer's alpha), so stones poke through sand and borders get crisp. Detail layers, normal
  maps and pbr still apply on top. Shadow passes skip the alpha cut-out for splatted meshes.
- **`arc_texture_array`**: 1-4 same-size RGBA textures copied into one array (GL `TEXTURE_2D_ARRAY` on unit 15,
  D3D11 `Texture2DArray` on t18, the software renderer samples hidden CPU copies). ARC builds the mips itself, so
  every renderer samples the same levels.
- **`arc_terrain`** (`src/arc_terrain.c`): a height grid (up to 4097 a side) drawn as chunks (32 cells by default)
  with two lower levels of detail further away (`lod_distance`) and skirts hiding the seams between them.
  `arc_terrain_height` / `_normal` / `_raycast` / `_inside` follow the full-detail triangles exactly.
  `_sculpt`, `_flatten` and `_set_heights` edit it, rebuilding only the chunks touched. `_paint` and
  `_splat_rules` (by height and slope, soft edges, later rules over earlier) fill the splat map, and
  `_layer_weight` reads it. `_triangles` hands the surface to `arc_physics_add_triangles` and
  `arc_navmesh_add_triangles`; `_splat_map` gives the map for a minimap.
- **`arc_scatter`**: copies of a mesh placed by layer weight, height range and slope limit. Each copy gets a random
  size, turn, tint mix, lean with the ground (`align`) and sink. It is one candidate per jittered cell, and every
  number comes from a hash of the seed and the cell, so a layout is the same every run. `arc_scatter_rebuild`
  after editing keeps every copy away from the changes exactly where it was. Copies are grouped by terrain chunk;
  `arc_scatter_draw` skips chunks out of view or beyond `draw_distance`, and copies shrink away over the last 15%
  instead of popping. The mesh's own LODs and shadow casting apply.
- **Fixed (D3D11, since 0.7.2): orthographic ssao black with reversed depth.** The shader cache named entries by entry
  point and target only, so a run in one depth mode handed its `ps_ssao` (built with or without `ARC_ZREV`) to a run
  in the other. Perspective ssao hid it; orthographic ssao tests clip z and came out black. Cache names now carry the
  defines, and old caches are discarded. Real Windows (RX 6900) and Wine both now pass reversed and infinite.
- `build.bat post-d3d`: the post test in a window on Direct3D 11 (build.bat test runs it headless on the software
  renderer), standard then reversed depth, with the lines that matter printed and logs in `build\postd3d`.
- The compressed-texture check allows the GPU's own decoding 2 levels on in-between values (endpoints stay exact; ARC's
  decoder stays within 1): an RX 6900 rounds BC1/BC3 colour and BC5 interpolants exactly 2 away from the reference
  formulas, which D3D allows. It prints any texel further off.
- `build.bat web [game.c]`: the engine's own Windows build script makes WebGL2 builds too (emsdk from PATH, `EMSDK`,
  `C:\emsdk` or `%USERPROFILE%\emsdk`), and an argument that is neither a target nor a file stops with the list of
  targets instead of reaching the linker.
- `samples/terrain/terrain.c`: 200 x 200 m of hills from noise, grass, dirt, rock and snow from rules plus a painted
  track, grass tufts, trees and rocks scattered by layer. Hold the mouse to paint, raise, lower or flatten the
  ground; the scatter regrows when you let go.
- Tests:
  - Post look: hills with all four layers from rules, with trees and rocks scattered.
  - Self-test heights and normals: exact heights and normal on a sloping plane, and heights matching the
    triangles at 200 random points on bumpy ground.
  - Self-test raycasts: down, slanted, missing, and too short.
  - Self-test editing and splat: sculpt and flatten (nothing past the radius changes); texture arrays and
    materials; painting.
  - Self-test scatter: density (800 copies for 2 a square unit over 400), the same layout every build, a different
    one for another seed, only where the layer is, sizes in range, rebuilds keeping untouched copies, the slope
    limit, and leaning with the ground.
  - Self-test physics and rendering: a ball coming to rest on the terrain's triangles, and a software-rendered
    splat (red ground, blue paint).

## 0.9.5 — 14 Nov 2026: many lights (tiled) and shadows from point and spot lights

Self-test 2343 (8 new); post test 342 software, 382 GL, 358 D3D11 (4 new looks). Every earlier picture is identical
on all three renderers in all three depth modes: tiled lighting sums the same lights in the same order.

- **Up to 256 lights a frame** (`ARC_MAX_LIGHTS` is now 256 per frame; it was 16 per pass). Lights are culled to a
  16 x 9 grid of screen tiles per pass: each light's range box is projected, and each tile lists the lights that
  can reach it (up to 64; when more overlap one tile, the strongest near the camera win, logged once). A pixel only
  loops over its tile's lights. The light data, tile table and lists go to the GPU as textures (GL units 11-13,
  D3D11 t14-t16); mirror passes get tiles of their own.
- **Shadows from point and spot lights**: `arc_light_point_ex` / `arc_light_spot_ex` with `ARC_LIGHT_SHADOW`, up to
  4 a frame (`ARC_MAX_SHADOW_LIGHTS`; more light without shadows, logged once). A point light renders the pass's
  shadow-casting meshes into 6 faces (90 degrees each plus a filter margin), a spot into one (up to 72 degrees off
  its direction). All faces share one depth atlas of 6 x 4 faces; `arc_set_light_shadow_resolution` sets the face
  size (128 / 256 / 512 default / 1024). Lookups pick the face analytically, push the point out along its normal
  by 1.5 texels and toward the light by 1, and filter 3 x 3 bilinear compares inside the face. The same meshes cast
  as for the sun (`arc_mesh_set_cast_shadow`, cut-out alpha and dissolve respected); mirror passes skip them.
  `arc_light_shadow_count()` counts this frame's shadowed lights.
- `samples/lights/lights.c`: a hall of pillars with a flickering shadowed torch, a sweeping shadowed searchlight and
  up to 200 wisps that are each a light; S, W and SPACE toggle shadows, wisp count and the torch.
- Tests: post looks with 8 coloured point and spot lights (plain and pbr), the same plus a 10 x 10 grid of 100
  lights (brighter across more than 50 of the 144 screen tiles, nothing darker), and a shadow scene against the
  same without shadows (shadows only take light away, a fair area shaded, unblocked lit pixels unchanged: no acne).
  Self-test: the limits (256 lights, 4 shadowed, the 5th unshadowed) and a box shading a wall from a shadowed point
  light (the shaded pixel 0, its mirror image across the light 108).
- The post test runs up to 300 frames (`build.sh` / `build.bat`), room for more looks.

## 0.9.4 — 14 Nov 2026: deterministic rigid-body physics

Self-test 2335 (47 new); no renderer changes (post test 331, pictures as before). 500 bodies: 0.13 ms a step on
average, 1.2 ms at worst while they fall and settle.

- **`arc_physics`** (`src/arc_phys.c`): worlds of spheres, boxes and capsules; dynamic, static and kinematic bodies;
  mass (or from the volume), friction, restitution, damping, rolling resistance for round shapes, locked rotation,
  collision layers and masks, a user value. Static ground: infinite planes and one-sided triangles
  (`arc_physics_add_mesh`, `_add_triangles`), found through an x/z grid.
- Contacts: closed forms for sphere and capsule pairs (two contacts for parallel capsules), SAT with face clipping
  for box-box (up to 4 points, steady stacks) and edge-edge contacts, closest points for capsule-box, corners and
  triangle corners for box-triangle. **Speculative contacts**: pairs closer than their speed covers in a step also
  make contacts, so a step can only close a gap, not pass it (no deep overlaps on impact, no tunnelling at game
  speeds); a bounce is applied when the shapes touch, from the speed they arrived with.
- Solver: sequential impulses (friction then normal), accumulated and clamped, **warm-started** from the last step's
  contacts (matched by position), Baumgarte correction with a 5 mm slop, a fixed number of iterations (10).
- **Sleeping**: still bodies sleep after 0.5 s, whole touching groups together; moving bodies (and moved kinematic
  ones) wake what they touch.
- **Deterministic**: only + - * / and sqrt in the simulation, fixed iteration counts, a stable index order everywhere
  (sorted broadphase pairs, triangle candidates, contact caches). `arc_physics_save` / `_load` copy the whole state
  (bodies and the warm-start contacts): load and step gives the same bytes as never having saved.
- Queries and control: `arc_physics_raycast` (bodies and ground, with a mask), `_overlap_sphere`, `_events` (pairs
  that started touching this step with the impact impulse, for sounds and damage), `_impulse`, `_force`, `_set_pos`,
  `_set_vel`, `_move_kinematic` (pushes what it meets), `_wake`, `_matrix`, `_draw` (debug lines).
- `samples/physics/physics.c`: a crate pyramid, balls and capsules rolling down a triangle ramp, a spinning kinematic
  paddle, click to shoot, impact sounds, reset by loading the saved start state, save_state/load_state with physics.
- Tests: resting heights for every shape, a tumbling box ending on a face, a six-crate stack standing and sleeping
  then knocked off, bounce height with restitution 0.8 (1.276 m, predicted 1.28), sliding distance, friction on a
  20 degree slope (holds at 0.8, slides at 0.1), equal spheres swapping velocities, one impact event with the right
  impulse (55 N s for 10 kg at 5.4 m/s), round shapes never passing through each other, rolling down a triangle ramp
  at 5/7 g sin, a kinematic pusher, masks, raycasts, overlap, removal, and a pile of 40 mixed shapes: byte-identical
  across runs and across a save/load, all at rest above the ground.

## 0.9.3 — 14 Nov 2026: animation state machines, events, two-bone IK

Self-test 2288 (43 new); no renderer changes (post test 331, pictures as before).

- **Animation graphs** (`arc_anim_graph`): parameters (floats and triggers), states (a clip at a speed, looping or
  once), **1D blend states** (up to 8 clips placed along a parameter, like idle/walk/run by speed, their times kept in
  step as fractions so feet stay together), **transitions** from a state or from any state, with up to 4 conditions
  (> >= < <= == != and "trigger set"), a crossfade time and an exit time (a fraction of the clip: 1 = when it ends),
  tried in the order they were made; a trigger is cleared when a transition uses it.
- **Events on clips** (`arc_anim_graph_event`): names at times; an update reports the ones it passed (through loops,
  several per update if needed) in `arc_animator.events`, `arc_animator_fired`. A blend reports its heavier clip's.
- **`arc_animator`**: plain data (fits save_state): `_init`, `_set`, `_setf`, `_trigger`, `_play` (forced, with a
  fade), `_update`, `_pose` (the current state and, while fading, the previous one), `_state_name`, `_progress`.
- **Two-bone IK** (`arc_pose_two_bone_ik`): bends parent-of-parent / parent / tip so the tip reaches a target, the
  middle joint toward a pole; weight 0..1; optionally keeps the tip's own orientation (flat feet); joints below the
  tip follow; out-of-reach targets get the chain pointing straight at them (returns false). `arc_pose_joint_pos`.
- `samples/anim/anim.c`: a stick figure built in code (no art), idle/walk/run blended by speed, a jump on a trigger
  that returns when its clip ends, footstep events, and foot IK on bumpy ground (planted feet at exactly the ankle
  height above it, the hips lowered to the lower foot).
- Tests: transitions by condition, trigger and exit time; fades; blend poses and blend loop lengths; footstep counts
  through loops; forced play; byte-identical repeat runs; IK reach, bone lengths, pole side (both ways), kept tip
  rotation, out of reach, weights, a joint without a grandparent, IK on an animated pose, and 500 random targets and
  poles from random bent poses.

## 0.9.2 — 14 Nov 2026: navigation (navmesh and path following)

Self-test 2245 (65 new); post test 331 and every earlier picture unchanged (no renderer changes).

- **Navmesh** (`src/arc_nav.c`, `arc_navmesh`): built from any mix of `arc_navmesh_add_triangles`, `_add_mesh`
  (a loaded or made mesh's upward triangles, through a model matrix) and `_add_grid` (walkable tiles of an
  `arc_grid`); `_remove_box` takes out the area under obstacles. Triangles steeper than `max_slope` (0.8 rad) or
  facing down are left out; vertices within `weld` (0.01) join, so separate floor pieces connect. `_islands` counts
  separate areas, `_triangles` the walkable triangles.
- **Paths**: `arc_navmesh_path(nm, from, to, radius, out, max)`: A* over triangles (entering each where the line to
  the goal crosses, so straight routes win), the funnel algorithm for the fewest corners, corners kept `radius` from
  the outline, doorways narrower than 2 x radius closed, then corners dropped where a band as wide as the agent is
  clear. An unreachable target gives the path to its nearest walkable point; separate islands give 0.
- **Queries**: `_nearest` (closest walkable point), `_walkable_line` (a straight walk over the surface, with where it
  stops), `_connected`, `_height`, `_random_point` (even by area; an `arc_rng` or arc_rand), `_path_length`, and
  `arc_navmesh_draw` for debugging. Queries never allocate; everything is deterministic.
- **Agents** (`arc_nav_agent`, plain data: fits `save_state`): `_init`, `_goto`, `_update` (steering, acceleration,
  slowing to arrive, turning before corners, sliding along the outline, finding the rest of a path longer than 32
  corners), `_stop`, `_remaining`, `_draw`, and `arc_nav_agents_separate` for crowds. `moving`, `arrived`, `failed`,
  `partial` say where it is.
- `samples/nav/nav.c`: a walled level, 12 agents walking to random points, click to send them, the navmesh drawn.
- Tests: paths around a wall (with and without radius), doorway widths, islands, welding, slopes, meshes and boxes
  taken out, nearest/walkable/height/random points, agents arriving, determinism (byte-identical runs), sliding,
  separation, a 40-corner zigzag, and 300 random paths across a walled level (all walkable, none shorter than
  straight).

## 0.9.1 — 14 Nov 2026: genre templates, a test summary

No engine changes (pictures as 0.9.0). `build.sh test`: self-test 2180, post test 331, every stage below passes.

- **Genre templates**: `tools/new_game.py DIR --template NAME` (`--list-templates`) makes a playable game with no art.
  Each has all its rules in `tick()`, a full `dump()`, agent commands, `arc_var` tunables, `save_state`/`load_state`
  (rewind, seek and the timeline work), named meshes for `frame`, synth sounds, and `tests/acceptance.md`:
  - `tactics`: 8x8 board with walls, three units a side, move (paths around walls and units) and attack, the red
    side walks toward you and attacks; win/lose. Commands `select`, `move X Y`, `attack`, `end`, `win`. 15 checks.
  - `shooter`: top-down arena, WASD + mouse aim + fire, enemies in growing waves, lives, score. Commands `aim`,
    `fire`, `wave`, `spawn`, `spawn_at X Z`, `clear`, `lives`, `god`. 18 checks.
  - `platformer`: tile map from strings, box-vs-tile physics, coyote time, jump buffering, variable jump height,
    coins, spikes, checkpoint, flag. Commands `tp X Y`, `kill`, `win`. 19 checks.
  - `racer`: a closed track from centre-line points, arcade car physics, off-road drag, checkpoints in order, three
    laps, a computer car, countdown, best lap, race position. Commands `go`, `tp_cp N`, `lap N`, `ai off`. 13 checks.
  - `cards`: Twenty-One against the dealer: a seeded deck, hands, hidden dealer card, betting, 3:2 payout, the dealer
    drawing to 17, UI buttons, slide-in dealing. Commands `deal`, `hit`, `stand`, `bet`, `chips`, `stack AS,KH,...`
    (a deck with chosen cards on top, for exact tests). 20 checks.
  The game's `AGENTS.md` gets the template's notes; every new game also gets a `release.json`, and its `AGENTS.md`
  points at QUICK.md, arc_check, the doctor, arc_import and arc_release.
- **`arc_check.py`: `game .`** builds the game project the check file is in (the folder with `arc.txt`) with its own
  `build.sh headless` / `build.bat headless`.
- **Test summary**: `build.sh test` and `build.bat test` keep the whole run in `build/test.log` and end with one line
  per stage and ALL PASSED / FAILED (`tools/test_summary.py`); a stage that never reported shows as MISSING with the
  last lines of the log. `build.bat test` gained the release dry run and the templates stage.

## 0.9.0 — 14 Nov 2026: tools for working with AI (part 1 of the 0.9 series)

Engine pictures unchanged: every post-test picture pixel-identical to 0.8.9 in the software renderer (209), GL (209)
and D3D11 under Wine (209). Self-test 2180; post test 331 (software), 342 (D3D11 under Wine). New test steps in
`build.sh test` / `build.bat test`: acceptance checks, doctor, API docs up to date, the QUICK.md example builds and
runs, asset import, release dry run.

- **`frame [FILE.json]` agent command**: draws the current state and describes the screen as JSON: the camera, each
  mesh by name with its on-screen instances (screen box, position, tint; nearest 24), lights, texts (including rich
  text, wrapped and aligned text), sprites, rects and UI widgets. X-ray copies and outline hulls are left out.
  Tests can ask "is the coin visible?" without opening a picture.
- **Mesh and texture names**: `arc_mesh_set_name`, `arc_mesh_name`, `arc_texture_set_name`, `arc_texture_name`. Loaded
  files are named after the file (no folder, no extension), primitives after their kind ("cube", "sphere"...).
- **Hints**: `ARC hint ...` lines, once per kind, for things that work but break tests or speed: drawing outside
  `draw()`, `arc_rand_*` in `draw()`, the same file loaded again and again, loads inside `tick`/`draw`, `dump` with no
  dump callback.
- **`tools/arc_check.py`**: runnable acceptance tests in a request (an ```arc-check block): builds the game headless,
  plays the `do` lines and checks each `expect` against the dump, the frame and the UI (`==`, `<`, `contains`,
  `exists`, `count()`, selectors `[name=coin]`, `[*]`, `[N]`). Exit 1 on any FAIL or `ARC error`.
  `docs/REQUESTS.md`: the request template with the block.
- **`tools/arc_doctor.py`**: reads a game's code and assets and lists problems, each with a fix: `rand()`/time in game
  code, no `.dump`, loads in `tick`/`draw`, drawing in `tick`, assets named in code but missing, big textures/WAVs,
  missing build scripts or AGENTS.md. `--json`; ERROR exits 1.
- **API docs for agents**: `tools/gen_api_docs.py` now also writes `docs/QUICK.md` (every public name, one line each, by
  topic, with a complete small game) and `docs/api/<topic>.md` (29 topic pages; Graphics split into 11). `--check`
  fails the build test when they don't match `include/arc.h`; the QUICK.md example is compiled and run in the test.
- **`tools/arc_import.py`**: one step from an art file to a game asset: models -> `assets/meshes/*.arcm` (mesh2arcm;
  `--height`/`--footprint`/`--yaw`/`--anim`), pictures -> `assets/textures/` (shrunk past `--max-size`; `--compress` ->
  `.arct`), sounds -> `assets/sfx/` or `assets/music/` (by length; OGG/FLAC converted), fonts -> `assets/fonts/*.arcf`.
  Renders a preview of each mesh, texture and font with the new `tools/arc_view.c` into `build/import/`, warns about
  off-centre, mis-scaled, huge or non-power-of-two assets, and prints the line of C that loads each one. `--dry-run`,
  `--json`.
- **`tools/arc_release.py`**: doctor, acceptance files, `build release`, signtool (when `release.json` has a `sign`
  section; password from `ARC_SIGN_PASSWORD`) and `butler push` per channel with `--userversion`. `--dry-run` runs the
  doctor and shows every command; missing butler or signtool are reported up front. Log in `dist/release_log.json`.
- AGENTS.md: sections for frame, hints, arc_check, doctor, import and release; the loop now starts from docs/QUICK.md.
- Known (not new): under Wine, D3D11 SSAO with an orthographic camera and reversed depth comes out black (look
  L_OSSAO; the same picture as 0.8.9). GL and the software renderer are right; to be checked on real Windows.

## 0.8.9 — 14 Nov 2026: a third paint colour (MechBattleArc's request)

- **`arc_mesh_style.tint3`**: with a `paint_mask`, the mask's blue channel takes `tint3`, applied after red and green
  the same way: colour = mix(that, tint3 x (0.35 + luminance), B). `tint3` 0 = blue ignored, so masks with blue in them
  look as before until a game sets it. Static and skinned meshes, every renderer; batches split per (mask, tint2,
  tint3) as before.
- Test (post test, `L_PAINT3`): two schemes interleaved, one with tint3 orange (bottom-right orange, bottom-left the
  grey texture), one with tint3 0 (both grey). Software, GL and D3D11 identical; earlier pictures unchanged. Self-test
  2180; post test 331 (software), 357 (GL), 342 (D3D11 under Wine).

## 0.8.8 — 12 Nov 2026: world-mapped hex base (Moonbase Raid's report), two-colour paint (MechBattleArc's request)

Opt-in; every earlier post-test picture pixel-identical in the software renderer, GL and D3D11 (Wine). Self-test 2180
(2168 on Windows); post test 318 (software), 341 (GL; 333 with msaa 4), 322-331 (D3D11 under Wine: the count varies
from run to run there, as before); reversed and infinite reversed depth pass. GL, D3D11 and the software renderer agree
to 2 levels on the new looks (GL and D3D11 to 0).

## Fixed: hex tiling on a base texture (Moonbase Raid, 11 Nov)

- `base_tiling = ARC_TILE_HEX` laid its cells in the mesh's UVs, so on a floor of tile meshes (UVs 0..1 a tile) every
  tile showed the same few cells and the tile edges didn't meet (the "embossed, seamy" look); a texture with clamped
  addressing also smeared where turned cells ran past 0..1. Now:
  - **`arc_material.base_scale`**: the colour texture is mapped from world position (repeats a world unit, on the
    plane each triangle faces most), plain or hex: one texture runs across all the tiles. Normal, ORM and emissive maps
    keep the mesh's UVs.
  - Hex and world-mapped colour sampling always repeats the texture, whatever its own addressing (GL sets
    `GL_REPEAT` for the batch, D3D11 picks the repeating sampler, the software renderer wraps).
  - The docs say not to turn (`base_rotate`) textures with baked light and shadow (craters, pebbles): turned cells
    point their highlights different ways and look embossed. Moonbase's regolith: `base_tiling = ARC_TILE_HEX`,
    `base_scale` about 0.25-0.5, `base_rotate = 0` (or 0.1).
- `arc_post.bloom_threshold` docs: lit pale surfaces pass 1 easily under point lights; try 1.4-1.8 with bloom 0.3-0.4.

## New: two-colour paint and posed styled draws (MechBattleArc, 12 Nov)

- **`arc_mesh_style.paint_mask`, `tint2`**: a mask in the mesh's UVs: red = how much of `tint`, green = how much of
  `tint2`, black keeps the texture's colour. colour = mix(texture, tint x (0.35 + luminance), R), then mix(that, tint2 x
  (0.35 + luminance), G), so shading and wear survive. With a mask, tint no longer multiplies the whole mesh. Static and
  skinned meshes, every renderer; the mask uses its own filtering.
- Batching: painted solid draws go to their own slot, sorted by (mask, tint2, mesh), so each paint scheme of a mesh is
  one batch however the game interleaves its draws; see-through and ordered painted draws keep their order and carry
  the paint in their batch (`arc__mesh_batch.paint_tex`, `tint2`).
- **`arc_draw_mesh_posed_styled(mesh, model, anim, pose, style)`**: the posed draw with the whole style. (The style
  already took `anim` and `pose`, so recolour, outline, x-ray, dissolve and the rest worked on skinned meshes through
  `arc_draw_mesh_styled`; this is the call MechBattleArc asked for.) Outline and x-ray copies are never painted.

## Tests

- Post test, 4 looks (`v088_`): a floor of 48 tile meshes (UVs 0..1, a clamped texture, hex, rotate 0): mesh UVs give
  autocorrelation 1.000 at one tile's lag and tile-edge steps 1.7x the rest; `base_scale` 0.37 gives -0.034 and 1.15x.
  Four quads with two paint schemes interleaved: tint top-left, tint2 top-right, the grey texture below, on each. A
  skinned cube moved by its pose, drawn with `arc_draw_mesh_posed_styled`: painted red over blue, yellow outline.

## 0.8.7 — 10 Nov 2026: planar reflections (HOSTLESS's request)

Opt-in: with `arc_reflection_plane` never called (or strength 0) every frame is exactly as on 0.8.6: all earlier post-test
pictures pixel-identical in the software renderer, GL and D3D11 (Wine). Self-test 2180; post test 296 (software),
315 / 311 (GL msaa 0 / 4), 304 (D3D11 under Wine); reversed and infinite reversed depth pass. WebGL2 not run here
(no emsdk in this session): the shader is GLSL ES 3.0 throughout (`textureLod`, `gl_FragCoord`), unchanged in kind.

## New

- **`arc_reflection_plane(y, strength, scale)`**, **`arc_mesh_set_reflective(mesh, amount)`**,
  **`arc_mesh_set_reflected(mesh, on)`**: polished floors, water, ice. At the end of the frame ARC adds a mirror pass
  before the first screen pass that draws a reflective mesh: that pass's camera reflected in y, its lights, sky and
  fog, no shadows, post or 2D, opaque and see-through meshes and models (skinned too), pixels below y + 0.005
  discarded, culling swapped for the mirrored winding, into a target `scale` x the screen (0 = 0.5) with mip levels.
  Reflective meshes sample it at their own pixel: `colour = mix(colour, reflection, strength x amount x vertex alpha x
  F)`, F = 0.6 + 0.4 (1 - N.V)^5, blurred by the material's roughness (mip level 6 x roughness, trilinear; plain
  materials sharp) and nudged by the normal map, before the flash and the fog. Vertex alpha is the per-cell polish
  mask (opaque meshes stay opaque), so HOSTLESS can use one floor mesh and fade cells in as the robot buffs them.
- Reflective meshes and meshes set not reflected are left out of the mirror pass; immediate triangles, lines, 2D and
  decal/stamp quads at floor level are not mirrored. The settings survive background loading, mesh reloads, LOD
  meshes and static batches (which merge only meshes with the same settings). Turning strength to 0 frees the target.

## Internal

- `arc__pass` gains `mirror`, `clip[4]`, `refl_tex`, `refl[4]` (see its comment for the shading every backend does);
  `arc__mesh_rec` gains `reflect`, `unreflected`. The front end builds the mirror pass (`refl_pass` in arc_gfx.c) by
  copying the screen pass, reflecting its matrices and filtering its batches; the reflection target is a render
  target with `ARC_TEX_MIPMAPS` (GL `glGenerateMipmap`, D3D11 `GenerateMips` after the pass, software: box mips).
- GL: `u_clip`, `u_rpar`, `u_ramt`, `u_rtex` on unit 9. D3D11: `clipp`, `rpar` in cbuffer F, `m6` in cbuffer M,
  `rtex` t12 with a clamped mip sampler s3.

## Tests

- Post test, 5 looks (`v087r_`): a polished floor (pbr, metallic 0.45, roughness 0.05 / 0.6), a grey pillar with a red
  cap, an emissive ball, a green box under the floor. Strength 0 = the frame with nothing reflective, pixel for pixel;
  the cap's reflection lies below the floor line, beyond the reflected pillar (upright mirror image); the ball's glow
  shows in the floor; no green anywhere (nothing from below the plane); roughness 0.6 halves the edge contrast or
  more (3.48 -> 1.00); vertex alpha 0 on half the floor removes the ball's reflection and keeps the pillar's.
  The software renderer, GL and D3D11 agree to 1 level on all five.

## Limits

- One plane, horizontal. Static batches are culled to the main camera, so things just off screen can be missing
  from the reflection. The target is 8-bit, so HDR glow is clipped in the reflection (bloom still sees the floor).
- Particles drawn as meshes face the main camera in the reflection too.

## 0.8.6 — 9 Nov 2026: faster web loading

Opt-in: games that change nothing build and behave exactly as on 0.8.5 (Droids and Moonbase Raid pixel-identical,
Evolution within its own run-to-run noise; desktop and headless never use the new paths). Self-test 2180 checks (53 new); post test 284 (software, WebGL2), 296 / 302 (GL msaa 0 / 4),
290 / 291 (D3D11 under Wine, msaa 0 / 4); `tests/web_load_test.py` (9 browser runs), net_test.py, relay_test.py and
web_mouse_test.py pass. How to use it all and the measurements: `docs/WEB.md`.

## New

- **Browser image decoding** (`arc_app.browser_decode`, appended at the end of `arc_app`; also `--browser-decode`,
  `--no-browser-decode`, `--browser-decode=bytes`, `--image-decoder bitmap|imagedecoder|img`): on the web, JPEG and PNG
  images in queued loads (textures and the maps inside `.arcm` meshes) are decoded by the browser off the main thread
  (Chromium: `createImageBitmap` with `premultiplyAlpha: 'none'`, `colorSpaceConversion: 'none'`; Firefox: `ImageDecoder`
  for JPEG / opaque PNG; Safari: `<img>` + `decode()`, see-through PNGs left to ARC), up to 16 at once, started ahead of
  the loader's finish point within its budget, and uploaded GPU-direct (`texImage2D` from the image, no flip / premultiply
  / colour conversion, mips by `glGenerateMipmap`), or read back exactly through a scratch framebuffer when the CPU needs
  the bytes. ARC keeps images it would decode differently (16-bit PNG; gAMA / cHRM / iCCP / eXIf chunks; EXIF-turned,
  CMYK, lossless or arithmetic JPEGs; textures over `arc_set_texture_max_size`), and decodes with its own decoder when the
  browser fails or `arc_load_wait` must finish now. PNG results identical to ARC's; on Droids' 98 JPEG textures the
  largest difference was 1 level, mean 0.06 (createImageBitmap) / 0.0003 (ImageDecoder).
- **Packs fetched on demand**: `arc_pack_fetch(name)` (returns a load group), `arc_pack_state`, `arc_pack_ready`,
  `ARC_PACK_NONE/FETCHING/READY/FAILED`. A queued load of a file listed in the build's `arc_packs.txt` whose pack is not
  here yet fetches that pack first (a pack item in the group, mounted in queue order; its download counts in the group's
  bytes and progress). Downloads use `fetch()` (streamed), and the browser's Cache API keeps each pack under
  `<name>?arc=<content hash>` (written from the response stream by the browser; older builds' copies deleted), so a
  second visit reads it from the cache. Desktop, headless and single-package web builds: done at once (a pack file of
  that name is mounted; otherwise the files are loose / preloaded). Failed packs fail their files; asking again retries.
- **Build support**: `tools/web_packs.py` (splits `assets/`: listed folders -> `<folder>.arcpak` next to the page, the
  rest + `arc_packs.txt` into the preloaded package); `WEB_PACKS="levels music"` / `"*"` in ARC's `build.sh web`
  (+ `WEB_CACHE=1` for `--use-preload-cache` alone) and in the `tools/new_game.py` build.sh / build.bat templates
  (`--web-packs` option; `--update-scripts` keeps a game's list; build.bat keeps CRLF). With packs the first package is
  cached in IndexedDB (`--use-preload-cache`). The default is unchanged: one preloaded package.
- `.arct` / `.arcm` v4 blocks: confirmed uploaded as blocks in WebGL2 (S3TC, RGTC, BPTC present in Chromium/SwiftShader),
  and decoded to RGBA8 with `--no-compressed-textures` (now covered by the browser test). `WebAssembly.instantiateStreaming`
  is Emscripten's default with the stock shell (the server must send `application/wasm`); documented with cache-header
  advice and what itch.io does and does not let you control.

## Internal

- `src/arc_webload.c` (new, in the unity build after `arc_load.c`): the pack table and manifest, the JavaScript hooks
  (EM_JS only; C polls them, no callbacks into wasm). `arc__imgdec` / `arc__fetcher` interfaces with test hooks
  (`arc__imgdec_hook`, `arc__fetcher_hook`); `arc__img` gained `src`, `src_n`, `web`, `web_done`; `arc__backend` gained
  `tex_create_web` (WebGL2 only; NULL in soft, D3D11, desktop GL); `arc__mesh_parse_ex` (defer images);
  `arc__pack_mount_owned`; `ARC__MAX_PACKS` 8 -> 32; loader items can wait asynchronously (state 3) without worker
  threads; `arc__load_busy_ms` (main-thread time in the loader, for measurements).
- `tests/test_v086_webload.c` (`v086w_`, run from the tick-9 checks): headers, cache keys, the tool's split, the loader
  fetching packs through a fake downloader (order, progress, failure, retry, unlisted packs, no manifest), the async
  image path through a fake decoder (read-back bytes, fallback, `arc_load_wait`, destroyed handles), desktop behaviour.
  `build.sh test` and `build.bat test` now also run `tools/web_packs.py` into `build/wpstage`, `build/wpout`.
- `tests/web_load.c` + `tests/web_load_test.py`: browser checks, `--webload-bench` (measurements) and
  `--webload-compare` (decode differences on real textures). `tests/web_run.js`: `--visits`, `--throttle`, `--metrics`.

## Limits

- Only Chromium (headless, SwiftShader) was tested; the Firefox and Safari paths are written to the APIs' documented
  behaviour but are untested here. `<img>` uploads may re-decode on the main thread in some browsers.
- Plain loads at once (`arc_texture_load` outside a group) keep ARC's decoders (they must return finished textures).
- A group with flags 0 that waits for a pack holds the ticks until the download is done (correct, not faster).
- `build.bat test`'s new web_packs step was written but not run here (no Windows/MSVC in this session).

## 0.8.5 — 9 Nov 2026: online and browser multiplayer (Operation Chariot's request)

Opt-in: games that do not use the new calls behave exactly as on 0.8.4 (Droids and Moonbase Raid pixel-identical, Evolution within its own noise). Self-test 2127 checks; post test 284 (software); tests/relay_test.py (also with Windows clients under Wine), net_test.py, rollback_test.py and web_mouse_test.py pass.

Operation Chariot's request (`done-notes/chariot-web-multiplayer.md`): ARC 0.8's turn-based sessions over the internet and
from the web build, through a relay with room codes; simultaneous turns. `ARC_VERSION` is unchanged (0.8.4) in this
phase; old games build and behave as before (all new fields zero = old behaviour).

## New

- **`arc_relay`** (`tools/arc_relay/arc_relay.c`, `./build.sh relay`, `build.bat relay`; Linux and Windows): a small server
  with no game code that does a LAN host's part for rooms named by short codes (4-6 characters from
  `23456789ABCDEFGHJKMNPQRSTUVWXYZ`): numbers and broadcasts commands, refuses commands out of turn, sequences joins,
  leaves, rejoins, ready flags, names, the start and turn ends, compares state hashes (DESYNC to everyone), keeps each
  room's log for rejoins. WebSocket (RFC 6455 handshake and framing, SHA-1 and base64 written in C) and ARC's raw TCP
  protocol on one port; a plain GET answers a status line. Limits: rooms, connections (in all, per address), room
  creations and wrong codes per address per minute, messages and bytes per second per link, a room's log (entries and
  MB); empty rooms expire, quiet rooms close. SIGTERM / Ctrl+C: a clean shutdown that tells the players to come back.
  After a restart the players reconnect and the room is restored from the longest log among those who come back.
  A live player is not replaced by a newcomer using its name (only by its own running game, or after 5 s of silence).
  Logs to stdout. Deployment (VPS, Caddy / nginx for wss://, systemd, a Cloudflare Worker + Durable Object sketch):
  `docs/RELAY.md`.
- **Shared session core** `src/arc_net_core.h` (header only, used by `arc_net.c` and `arc_relay.c`): the wire format,
  the session view and `view_apply`, the host's decisions (`ncore_cmd_check`, `ncore_hello_stale` / `ncore_hello_slot`,
  `ncore_unique_name`, `ncore_version_check`, `ncore_hash_put`), room codes, SHA-1, base64, the WebSocket accept key,
  frame header encode / parse, HTTP header parsing, relay URLs. The LAN host was refactored onto it (same messages and
  behaviour; `tests/net_test.py` passes unchanged).
- **WebSocket client transport**: desktop builds speak `ws://` (and `tcp://`, the raw protocol) to the relay over the
  existing non-blocking sockets (Winsock still loaded at run time); the web build uses the browser's WebSocket through
  EM_JS (no pthreads). `wss://` on desktop is not supported (no TLS without a library; documented). `--net-sim` applies
  to these links as to LAN links.
- **API** (`include/arc.h`, "Online: the relay" and "Simultaneous turns"):
  `arc_net_desc.relay` and `arc_net_desc.turns` (appended at the end), `arc_net_host_online()`,
  `arc_net_join_online(code)`, `arc_net_room()`, `arc_net_relay_available()`, `arc_net_turn_waiting()`,
  `ARC_NET_TURNS_ALTERNATE` / `ARC_NET_TURNS_SIMULTANEOUS`, `ARC_NET_EVERYONE`, events `ARC_NET_EV_ROOM` and
  `ARC_NET_EV_TURN_DONE` (appended to the enum). Status: the room's creator goes JOINING -> HOSTING (and
  `arc_net_is_host()`), joiners JOINING -> CONNECTED; wrong code / version / full / started -> REFUSED with the reason.
  On the web `arc_net_host` / `arc_net_join` go online when a relay is set (UNAVAILABLE only without one).
  `arc_net_join("ws://host:port/CODE")` also joins online. Rollback matches stay LAN only (refused online).
- **Simultaneous turns** (LAN host and relay alike): anyone in the match sends during a turn; the turn ends when every
  connected player has called `arc_net_turn_end()` once; a dropped player does not hold the turn (if a drop leaves only
  finished players, the turn ends right after its LEFT); TURN_DONE events and `arc_net_turn_waiting()` tell who is
  still to finish. The mode travels in the sequenced START entry ("seed simultaneous"), so every machine agrees.
- **Lobby**: "Host online", a "Room code" field and "Join by code" when a relay is set; with a gamepad or a touch screen
  a grid of letter buttons for the code (focus keys + A); the room code shown in the room; the web build shows only the
  online part.
- **Agent commands / flags**: `net host_online`, `net join_online CODE`, `net room`, `net wait time SECONDS`,
  `--net-relay URL`; `net status` shows `room=`, `dump` has `net.room`, `net.relay`, `net.turns`, `net.waiting`.
  The relay's room code is printed as `ARC net room CODE relay=URL player=N`.
- **netturns** (sample): `--simultaneous`, an `order TEXT` command (recorded in sequence order in the rules state), and
  the tunable `netturns.hp` (default 10, as before) for longer test matches.

## Fixed / changed

- Refusals of an end of turn now show `end_turn` as the refused command (the text was empty).
- `arc__input_test_step` (the self-test's pretend ticks) carries text typed with `arc__input_char`, as a real frame
  does.

## Tests

- Self-test: `tests/test_v085_relay.c` (144 checks): SHA-1 (FIPS vectors, a million 'a's in uneven pieces), base64
  (RFC 4648), the RFC 6455 accept key, frame headers and parsing (the RFC's examples, 16/64-bit lengths, invalid frames),
  HTTP headers, room codes (alphabet, spread, normalising), relay URLs, the host's decisions (alternating and
  simultaneous), HELLO round trip, hash comparison; a simultaneous session of three in-process machines (scrambled
  orders, one sequence everywhere, the turn advancing once after the third end, a host-side refusal of a second end, a
  drop that ends the turn, a rejoin, the snapshot); the online API refusals; the lobby (typing a code, the gamepad letter
  grid with nav keys and A); a WebSocket client handshake and framing against a socket the test listens on (masking,
  ping/pong, a message split across a fragment and a continuation, BYE with retry). Each group was checked to fail on a
  deliberate breakage. Total 2127 checks.
- Post test: a new look (the lobby with a relay set), 284 checks (software), all four renderers at msaa 0 and 4.
- `tests/relay_test.py`: 12 scenarios (basic with lag/jitter/loss, raw TCP + WebSocket, three players with a pulled
  cable, crash and rejoin, turn refusals, desync and reports, version, codes / full / started / impostor, relay restart
  by SIGTERM and SIGKILL with restore, simultaneous turns on the relay and on a LAN host, limits / status / shutdown,
  and `--web`: the web build in headless Chromium + a Linux client (+ `--wine` a Windows client) in one room, same hash
  after 50+ game commands). Passes with Linux clients, Windows clients under Wine, and the Windows relay under Wine.
- `tests/web_mouse_test.py` + `tests/web_mouse.c` + `tests/web_run.js`: an `arc_ui_button` clicked with real mouse
  events in headless Chromium with the canvas letterboxed, pillarboxed and scaled: fires every time (and fails on the
  0.8.3 code, checked).

## 0.8.4 — 9 Nov 2026

Verified on all four renderers including WebGL2 (headless Chromium), with and without MSAA: the hex tiling, detail layer, detail mask and stamps shaders, and the web build with the mouse fix. Self-test 1983; post test 277 (software), 289-290 (GL), 281-288 (D3D11 under Wine), 277-278 (WebGL2). Droids and Moonbase Raid pictures unchanged from 0.8.3; against 0.8.1 Droids differs by under 100 pixels a shot (the 0.8.3 JPEG decoder).

### New: dirt and wear overlays (Moonbase Raid's second request, 8 Nov 2026; all renderers)
What Moonbase Raid built by hand (masked grime textures from a Python script, two hashed see-through quads a floor
tile, a noise density map) as four pieces of ARC:
- **Stamps** (`arc_stamps`, `arc_draw_stamps`, `arc_draw_stamps_on`): scattered overlays over a grid of cells,
  `per_cell` a cell (fractions allowed), each with a hashed texture (up to 8), turn (`rotate`), size (default 1.2-2.2
  cells) and offset (`jitter`), stacked `layer_gap` apart. A `density(ud, cx, cz)` callback scales each cell (0 draws
  nothing). Lit like the surface, depth-test-only with `depth_pull` 0.002, drawn first in the see-through pass (before
  decals), one draw per texture (each texture gets its own `order`, so the sort keeps them together).
  `arc_draw_stamps_on` lays them on any flat surface (walls, ramps) from an origin and two cell vectors.
- **Grime overlays** (`arc_breakup`, `arc_image_breakup`, `arc_texture_breakup`, and `tools/grime.py` offline): a
  seeded crop of a dirt image; alpha = distance from the mean brightness x an fbm breakup mask (threshold, softness,
  an optional second mask OR-ed in) x a round edge fade; grime darkened, scratches kept pale. The tool writes N
  variants with crop sizes and thresholds spread over ranges (`--sizes 260,1000 --threshold .4,.55`, as asked); its
  pixels match the C function's (colour exact, alpha within 1 level).
- **Noise** (`arc_noise_value2`, `arc_noise_fbm2`): smoothstep value noise and its fbm, 0..1, from an integer hash
  (the same one the tool uses).
- **A breakup mask on the detail layer** (`arc_material.detail_mask`, `mask_scale`, `mask_threshold`,
  `mask_softness`): the detail's amount is also times `clamp((mask - threshold) / softness)`, the mask mapped like the
  detail at its own scale. Dirt in patches with one draw a tile and no overlay quads. The detail's alpha now says how
  much of it applies (it was ignored; textures without alpha are unchanged).
- Also: `arc_mesh_style.uv_mirror` (u flipped before the turn; missed from the first request), and
  `arc_image_save_png` keeps alpha when an image has any (it always wrote RGB; screenshots still do).
- Test (post test, 6 looks, 20 checks): a 32 x 32 floor with stamps at 2 a cell, rotate 1, sizes 1.2-2.2: the
  picture's autocorrelation at one cell's lag is 0.001, at two cells 0.001, at other lags -0.010 (no grid shows);
  with `density` 0 the picture is the bare floor, pixel for pixel. Stamps on a wall; the masked detail leaves about
  half the floor clean; `uv_mirror`; noise ranges and seeds; a PNG with alpha round-trips. GL and D3D11 (Wine) agree
  to 1 level; the software renderer differs by up to 17 on the stamps (it picks one mip level a triangle). Earlier
  pictures unchanged on all three.

### New: textures that don't visibly repeat (Moonbase Raid's request, 8 Nov 2026; all renderers)
- `arc_mesh_style` gains `uv_rotate` (radians, about the texture's centre), `uv_scale` (0 = 1), `uv_offset` and `uv_mirror`,
  applied at draw time to the mesh's UVs (all its maps follow; scrolling still adds on top). One floor mesh drawn per
  tile with a random quarter turn or offset no longer lines up. Per instance: the instance record grows from 144 to
  160 bytes.
- `arc_material` gains a detail layer: `detail` (a texture), `detail_scale` (repeats a world unit; 0 = the mesh's own
  UVs), `detail_strength` (0 = 1). It multiplies the colour by `mix(1, 2 * detail, strength)`, so 50% grey changes
  nothing. With a scale it is mapped from world position on the plane each triangle faces most (floors x, z; walls
  x, y or z, y), so it ignores the tile grid and the mesh's UVs.
- Hex tiling (Mikkelsen, JCGT 2022): `detail_tiling` / `base_tiling = ARC_TILE_HEX`, with `*_rotate` (0..1: 0 for
  bricks, 1 for dirt and sand) and `*_contrast` (0.5..0.99, 0 = 0.75). Each hexagonal cell gets a random offset and
  turn; three samples are blended by weight and brightness so no seams show; mip levels come from the untouched UVs
  (`textureGrad` / `SampleGrad`, one level a triangle in the software renderer), so it doesn't sparkle. `base_tiling`
  affects the colour texture only; normal, ORM and emissive maps keep plain UVs. Cells, turns and weights use ARC's
  integer hash, so every renderer picks the same ones.
- Cost: hex is three texture reads instead of one (six with a hex detail map). Meshes without these settings draw
  exactly as before: every earlier post-test picture is pixel-identical in the software renderer, GL and D3D11.
- `arc_mesh_material` reads the new fields back (defaults filled in); static batches and LOD meshes keep them.
- Test (post test, 13 checks): the request's 16 x 16 floor with dirt tiled 16 times, seen from above. Autocorrelation
  at one tile's lag: 1.000 plain repeat, 0.001 hex with rotate 1, -0.010 hex with rotate 0. At a grazing angle hex
  stays within the sparkle limit (mean neighbour difference 3.3 vs 2.6 for repeat in software, 0.68 vs 0.44 on GL).
  A 50% grey detail changes nothing; a world-mapped checker lands on 1-unit-aligned squares on both floor and wall
  whatever the UVs; `uv_rotate` turns the 3 x 3 colour texture a quarter turn. GL and D3D11 (Wine) agree with each
  other to 1 level and with the software renderer to 2 (hex looks from above).
- Not done from the request: Quilez's per-cell method and texture bombing (hex covers both uses).

### Fixed: web mouse clicks on a canvas that isn't at the page's top-left (HOSTLESS's request, 8 Nov 2026)
- `mouseup` is registered on the window (so a release outside the canvas still counts), and Emscripten gives a
  window target's `targetX/Y` in page coordinates. On the default shell's centred, letterboxed canvas the release
  landed off by the canvas's offset, so `arc_ui_button` never fired on a real click (keys and `ui_click` worked).
- `plat_web.c` now maps every mouse event from `clientX/Y` minus the canvas's `getBoundingClientRect()`. Touch is
  registered on the canvas and was already right. Pointer lock (mouse look) is unchanged.
- Not built or run here (no emsdk in this session): check with HOSTLESS's letterboxed-page click test, then remove its
  `shell.html` workaround.

## 0.8.3 — 8 Nov 2026: faster loading

From the loading research (`claude/arc-loading-research.md` in the project). Measured on a 2-core cloud machine:
16 Ludo models (three 1024 JPEG maps each) load in 0.84 s instead of 2.2 s, 0.66 s instead of 2.0 s with a 512 cap.

### JPEG decoder: 3-5x faster, and closer to libjpeg
- The integer IDCT of the IJG libjpeg ("islow", 13-bit constants) replaces the float matrix IDCT, with shortcuts for
  columns, rows and whole blocks that hold only their DC term.
- 4:4:4 converts straight from the planes by table (as libjpeg does). 4:2:0, 4:2:2 and 4:4:0 upsample chroma in
  integers with the same bilinear weights as before (1/4, 3/4); other ratios keep the float path.
- A 64-bit bit buffer, refilled once a coefficient; coefficients cleared only where a block set them.
- 1024 textures: 7-16 ms instead of 35-48 ms (Ludo textures 2.9-5.1x faster, a 2048 JPEG 182 ms -> 47 ms).
- Output: on real Ludo textures identical to libjpeg-turbo (the old float decoder was up to 3 levels off it); against
  0.8.2's output, up to 3 levels on some pixels. Tested on 51 files: 4:4:4, 4:2:2, 4:2:0, greyscale, 1x1, odd sizes,
  quality 30-100, restart markers.

### Inflate (PNG and compressed .arct): about 2x faster
- 10-bit lookup tables decode most Huffman symbols in one step (longer codes walk the canonical code), a 64-bit
  bit buffer, memcpy/memset for matches. Was one bit at a time.
- Same output as zlib on 141 streams (stored, fixed and dynamic blocks; every zlib strategy and level; mixed flushes);
  damaged streams fail cleanly. A 1024 PNG decodes in 28 ms instead of 59 ms; a 2048 BC1 .arct in 26 ms instead of 58.

### JPEG decoded small under the texture cap
- With `arc_set_texture_max_size`, a JPEG is decoded at 1/2, 1/4 or 1/8 size (each block's pixels averaged; at 1/8
  only the DC term is used) before colour conversion, then halved as needed: the same size as decoding in full and
  halving. On real textures the pixels differ by a mean of 0.1-0.3 levels (a few pixels by up to 13 at strong edges).
- Faster by 1.7-3.6x for 2048 sources and ~2x at 1/8; little at 1/2 on 4:4:4 textures, where reading the coded data
  dominates.

### Also
- `mesh2arcm.py`'s decode-time estimates use the new rates.
- `ARC_VERSION` 0.8.3 (`ARC_VERSION_NUM` 803); 0.8.2's changes below were never given their own number.
- Not done: D3D11 textures created with all mip levels at once. It needs mips built on the CPU, which may cost more
  than the GPU's `GenerateMips` saves; to measure on a real GPU first.
- Tests: self-test 1983 (9 new: a JPEG and a PNG round trip, capped JPEG sizes); post test 231. Software, GL and D3D11
  (Wine).

## 0.8.2 — 8 Nov 2026: requests from Moonbase Raid and MechBattleArc

### Fixed: web saves shared between games on one site (MechBattleArc's request, 8 Nov 2026)
- `plat_web.c`: localStorage keys are now `"<save_folder>/<key>"` (`save_folder` defaults to the title, as on desktop).
  itch.io serves every HTML5 game from one origin, so ARC games overwrote each other's saves and `arc_audio` volumes,
  and could read another game's `"settings"`.
- A save from an older build (the bare key) is read once and copied to the new key, so players keep their saves. The
  bare key is left alone (it may be another game's). Removing a save that also exists bare leaves a small marker so
  the old copy can't come back. On its first load a game could still pick up another game's bare key of the same
  name, as before; its version check applies.
- Desktop is unchanged. Checked: the key logic against a fake localStorage (12 cases). Not checked: a browser.

### Added: word-wrapped text (MechBattleArc's request, 8 Nov 2026)
- `arc_draw_text_wrapped(x, y, width, scale, rgb, flags, text)` draws a paragraph in a column and returns its height;
  `arc_text_wrapped_height(width, scale, text)` measures without drawing (colour 0 is black in ARC, so it can't mean
  "measure"). `arc_font_draw_wrapped` / `arc_font_wrapped_height` do the same in a baked font.
- Lines break at spaces and `\n`; a word wider than the column is split at a whole UTF-8 character; trailing spaces
  are dropped. Flags: CENTER/RIGHT align each line in the column, MIDDLE/BOTTOM place the block, SHADOW, OUTLINE.
- `arc_ui_text_wrapped(text)`: a paragraph wrapped to the panel's (or column's) content width in the UI font and
  scale, as tall as it needs.
- Fixed with it: the built-in font sampled the edge of the next glyph in its atlas when text sat exactly on a half
  pixel (a bar under some letters). Glyphs are now sampled a hundredth of a texel inside their cell. This can move a
  few pixels of text drawn at a non-integer scale (in the post test: 40-200 pixels of shrunk UI text in two looks);
  games comparing screenshots may see that.

### Added: texture size cap and load-cost report (MechBattleArc's request, 8 Nov 2026)
- `arc_set_texture_max_size(px)` / `arc_texture_max_size()` (and `--texture-max-size N`): mipmapped textures (every
  mesh texture and material map, and `ARC_TEX_MIPMAPS` loads) loaded from then on have their largest side capped;
  0 = no cap (default). 2D textures, fonts and render targets are never capped. Works on the loader threads too.
- Compressed `.arct` with mips skip their bigger levels (free). PNG/JPEG are halved (2 x 2 box) after decoding: this
  saves upload, mip building and GPU memory, but the decode costs the same.
- `tools/mesh2arcm.py` prints each texture's size, format, bytes and estimated decode time in ARC, a total, and a note
  when textures are dense for the model's size (more than ~512 px a unit) with the `--texture-size` to try.
- Background loading already exists (0.7.1): `arc_load_begin(ARC_LOAD_BACKGROUND)`, the normal `arc_mesh_load` /
  `arc_texture_load` calls, `arc_load_end()`, then `arc_mesh_ready` / `arc_texture_ready` or `arc_load_progress`.
  Decoding runs on worker threads on desktop and in time slices on the web.
- Measured (one core, cloud x86): ARC decodes a 1024 JPEG in ~45 ms, PNG ~58 ms, BC1 .arct ~14 ms; libjpeg-turbo
  takes ~5 ms for the same JPEG. See `claude/arc-loading-research.md` in the project.

### Added: `arc_app.draw_top`, 2D over the UI (MechBattleArc's request, 8 Nov 2026)
- An optional callback run after the arc_ui panels are drawn (every frame after `draw()`, and in immediate mode after
  the tick), so a full-screen notice, fade or cursor covers the panels. 2D only; ARC's developer overlays still go on
  top. Panels under a cover still take clicks, so skip arc_ui calls while it shows. Added at the end of `arc_app`.
- Tests: self-test 1974 (21 new: wrapping, the cap); post test 231 (3 new looks: wrapped UI text stays in its panel,
  `draw()`'s 2D goes under a panel and `draw_top`'s covers it). Software, GL and D3D11 (Wine).

### Added: Windows window and taskbar icon from the exe (MechBattleArc's request, 8 Nov 2026)
- `plat_win32.c`: the window class takes icon resource 1 from the exe (`1 ICON "game.ico"` in an `.rc`), at the
  system's large and small icon sizes, so the title bar, taskbar and Alt-Tab show the game's icon, not only
  Explorer. An exe without one keeps the generic icon.
- Game templates (`tools/new_game.py`; existing games get it with `--update-scripts`): `build.bat` compiles every
  `res\*.rc` with `rc` and links it; `build.sh win` and `release` do the same with `windres`. No `res` folder, no
  change.
- Checked with MinGW under Wine: with a resource the class gets a 32 px and a 16 px icon, without it none (generic);
  template games with and without `res/` build and run. Not checked: MSVC `rc` in `build.bat`, a real taskbar.

### Added: post effects and shadow cascades for render targets (Moonbase Raid's request, 8 Nov 2026)
- `arc_target_set_post(target, &post)` gives one render target its own post effects (bloom, tonemap, SSAO, FXAA,
  LUT, vignette and the rest). For 3D drawn into a target that the game then places inside a 2D frame (Moonbase
  Raid's mission view). NULL or all zero = none, as before. Returns false for a texture that is not a render target
  and past 8 targets at once (with one `ARC error` line). Kept until changed or the target is destroyed.
- It works as the screen's post does: every pass into that target draws its 3D into the target's own HDR buffer;
  after the target's last pass of the frame, post runs into the target, then the 2D drawn into the target goes on
  top, sharp. SSAO uses the camera of the last of those passes that drew 3D. Vignette, scanlines and CRT follow the
  target's size. A target with post comes out opaque. Targets are never multisampled, so neither is their post
  (use `fxaa`).
- `arc_target_set_shadow_cascades(target, on)`: `arc_set_shadow_cascades` slices for passes into that target,
  following the camera set while drawing into it (perspective only). Off by default: target passes keep the single
  `arc_set_shadows` box, as before.
- All four renderers. GL, WebGL2 and D3D11 keep the post buffers in sets (the screen's plus one per target), so a
  target and the screen don't resize each other's buffers every frame.
- Usage (Moonbase's `drawMapPass`): once, `arc_target_set_post(map_rt, &p)` with `p.bloom = 0.6f; p.tonemap = true;
  p.ssao = 0.6f; p.fxaa = true;`, and `arc_target_set_shadow_cascades(map_rt, true)` with
  `arc_set_shadow_cascades(2, 30)`; the target is drawn and placed exactly as now.
- Tests: post test 224 checks (7 new looks: the request's emissive cube with bloom, its 2D and the screen around it
  unchanged and the vignette at the target's corners; SSAO in a target; cascades reaching a far box only when turned
  on for the target; the API's limits). Passes in software, GL (X11, MSAA 0 and 4, reversed-Z) and D3D11 (Wine,
  MSAA 0 and 4). Self-test 1953 unchanged.
- Old pictures unchanged: all 34 earlier post-test looks are pixel-identical before and after in software, GL and
  D3D11 (one D3D11 look moves with real time in a window and varies by the same 144 pixels between runs of 0.8.1);
  samples demo, deck and passes identical.
- Not checked here: WebGL2 (no emsdk in this session; the GL code is shared and has no WebGL-only branch for this),
  real GPUs and MSVC. Wine's D3D11 already failed orthographic SSAO under reversed-Z before this change (look 32,
  identical numbers on 0.8.1).

### Fixed: web canvas smaller than the minimum size (MechBattleArc's request, 8 Nov 2026)
- A resizable web app whose page (an itch.io embed, a small browser window) is smaller than `min_width` x `min_height`
  used to clamp each side of the backbuffer separately, so the browser stretched the frame one way: text squashed and,
  with only one side clamped, the mouse off. The backbuffer now keeps the page's shape and scales up uniformly until
  both sides meet the minimum (`k = max(min_w / w, min_h / h)`), capped at 8192 a side.
- One helper (`web_fit_size` in `plat_web.c`) now sizes the canvas at start-up and on every poll; the 64-pixel floor
  when no minimum is set scales uniformly too. Pointer mapping already divided by the CSS size, so it stays exact.
- Desktop and fixed-size web apps are unchanged.
- Checked: the sizing maths natively (big page, hiDPI, small embed, short and tall pages, phone portrait, no minimum).
  Not yet built with emcc or tried in a browser.

## 0.8.1 — 6 Nov 2026: real-time rollback multiplayer

Opt-in: games that do not use the new calls behave exactly as on 0.8.0 (Droids and Moonbase Raid pixel-identical, Evolution within its own noise). Self-test 1953 checks; post test 191 in all four renderers; tests/rollback_test.py over real UDP (Linux, and Windows clients under Wine against a Linux host) and tests/net_test.py.

(`ARC_VERSION` is unchanged; this file is to be merged into CHANGELOG.md.)

## Added: rollback matches for action games (GGPO style)
- `arc_net_desc.mode = ARC_NET_ROLLBACK` (new fields at the end: `mode`, `input_delay`, `max_rollback`; zero = the 0.8.0
  turn-based behaviour). The 0.8 session (host, join, LAN discovery, version check, ready, start, seed) sets the match up;
  from the START entry it runs over UDP (Winsock loaded at run time on Windows, BSD sockets elsewhere; the web build still
  reports `ARC_NET_UNAVAILABLE`). Up to 4 players; clients send to the host, which relays.
- Per-tick input exchange: `arc_app.net_input` (new, at the end) packs this machine's input (up to `ARC_NET_INPUT_MAX` = 64
  bytes) once per new tick, never while re-simulating; without it ARC sends a default input (all keys and pad buttons,
  the pad's axes) read with `arc_net_key_down/pressed(player, k)`, `arc_net_axis(player, a)`. `tick()` reads every
  player's input with `arc_net_input(player, &size)`; `arc_net_input_predicted`, `arc_net_input_dropped`.
  Offline `arc_net_input(0)` is the local input this tick (one code path).
- Input delay (default 2 ticks, 0..10, per machine, changeable at any time: `arc_net_set_input_delay`, `net delay`,
  `--net-delay`); prediction (the last known input repeated); rollback: a snapshot of ARC's whole state per tick (game
  `save_state` + arc_rand, particles, emitters, decals, UI, arc_vars, net view) in a ring of `max_rollback` + 2 (default 8,
  up to 15: `--net-rollback`, `net rollback`), and re-simulation of the ticks since a misprediction before the next tick.
  A game without save_state/load_state plays in lockstep.
- Datagrams repeat every unacknowledged input (redundancy), carry acknowledgements, round-trip timing, frame advantage,
  drops and the latest confirmed state hashes. Stalls: a machine never runs more than max_rollback ticks past its inputs;
  `ARC_NET_EV_WAITING` / `ARC_NET_EV_RESUMED` (after 0.5 s), `arc_net_waiting_for()`, "Waiting for player" in netarena.
- Time sync: frame-advantage estimate per peer (smoothed), the machine that is ahead skips ticks (rounded half-tick
  threshold, at most 8 per second).
- Desync detection: state hashes every 10 confirmed ticks compared between machines; `ARC error desync tick=T ...` and a
  report folder `net_desync/tickT_pP/` (info.json, state.bin at tick T, dump.json, inputs.txt, log.txt).
- Drops: no datagrams for 3 s, a closed link, or a BYE: the host decides the tick, the player's input is zeros from there
  on every remaining machine (`ARC_NET_EV_DROPPED`). Rejoining a running rollback match is not supported.
- Side effects: `arc_play*` deduplicated per (tick, sound, n-th play in the tick): repeats skipped, newly heard sounds
  started late, sounds of ticks that no longer play them stopped; music calls ignored while re-simulating; `arc_event`
  lines held until their tick is confirmed (so the log is the confirmed match). `arc_net_resimulating()`.
- `arc_net_match_tick()`; `arc_rand_*` reseeded from the match seed at match tick 0, where the START event is delivered
  (again after a correction to tick 0).
- Recording: `--record` writes every player's confirmed input ("I tick player hex" / "D player tick" lines in FILE.net);
  `--replay` reproduces the match offline exactly, with seek and the timeline.
- Rollback matches run in real time even headless (the clock paces ticks; the process sleeps between them).
- Stats: `arc_net_stats()` (`arc_net_rb_stats`), `net stats`, `dump` → `net.rollback`, and a line in the FPS overlay.
- Agent tooling: `net mode`, `net delay`, `net rollback`, `net input [P] HEX|off`, `net stop_at T`, `net stats`,
  `net synctest N [PLAYERS]` / `--net-synctest N` (roll back N ticks every tick and compare state hashes: finds what
  save_state misses), `net wait tick|confirmed|waiting|resumed|dropped|alone`; `--net-sim` now also `dup`, `freeze_at`,
  `freeze_ms`, and lag/jitter/loss apply to datagrams (real loss, duplication, reordering).
- `samples/netarena/`: a 2-4 player arena shooter (ships, bullets, pickups, random spawns from the match generator,
  deterministic maths, sounds, particles, events, a bot, offline mode).

## Fixed: ARC's snapshots (seek, rewind, timeline, rollback)
- Replayed `arc_load` results: the read position of each key in the recorded stream is now in ARC's snapshot (a new
  optional "SAV1" block after the net block; older snapshots without it still load and keep the positions), so going
  back and playing on reads the same recorded results again (it used to read further entries or the real disk). The
  bounded list of 256 used entries is replaced by per-key positions (no limit on loads per replay). While recording, a
  live game going back over ticks it recorded now reads those ticks' results from the recording (never the disk again,
  and they are not recorded twice).
- UI panel animation (0.7 `anim`): the animation clock, panel and widget animation, fading ghosts of closed panels and the
  last tick's drawing are in ARC's snapshot (an optional block at the end of the UI part, written while animation is
  on); a state without it starts the animation afresh. A seek no longer shows a ghost of a menu from the future, the
  picture after a seek equals a straight run, and loading a snapshot (rollback) does not restart panel animations.

## Tests
- `tests/test_v081_rollback.c` (in test_core.c): machines in one process over in-process datagrams with simulated lag,
  jitter, loss, duplicates (2 and 3 players, desync, stall + recovery, drop by timeout, time sync), sounds/events once;
  the engine through a synctest (same state as a plain run, particles, sounds, events, default input, input delay,
  reseed; a game with state outside save_state is caught); the two snapshot fixes. Every check was confirmed to fail
  with its feature broken.
- `tests/rollback_test.py`: real UDP between headless processes: lag 0/50/150 with jitter, loss, duplicates; scripted
  inputs; 3 players; desync; a 2 s stall; a killed client; a rollback-heavy sound check; every final state and confirmed
  hash compared and every recording replayed offline. `--client-exe "wine .../netarena_headless.exe"` for Windows clients.

## 0.8.0 — 6 Nov 2026: turn-based LAN multiplayer

Opt-in: games that do not use the new calls behave exactly as on 0.7.2 (Droids and Moonbase Raid pixel-identical, Evolution within its own noise). Self-test 1886 checks; post test 191 in software, OpenGL, Direct3D 11 and WebGL2, with and without MSAA; tests/net_test.py over real sockets on Linux and with Windows (Wine) clients against a Linux host.

Games whose rules run on text commands (their `command()` callback, as agents play them) can now be played by several
people on a LAN, one of them hosting from their own game. Old games are unchanged: nothing runs until a game calls the
new API, and every new `arc_app` field is at the end (zero = as before).

### Multiplayer sessions (`include/arc.h`, "Multiplayer (0.8)"; `src/arc_net.c`; guide: `docs/MULTIPLAYER.md`)
- **Commands are the network message.** `arc_net_command("move 3 5 7")` sends a command; the host numbers it and sends it
  to everyone (itself included); every machine applies every command in sequence order through the game's own
  `command()` at the start of a tick (after input is read, before `tick()` and the tile editor). Inside `command()`,
  `arc_net_command_from()` is the sending player (-1 for commands an agent typed on this machine) and `arc_rand_*()` draws
  from the match's own generator, seeded from the host's seed, whatever `tick()` drew. Offline the same call applies
  locally on the next tick, so single-player code needs no branches. `arc_net_command_ex(text, ARC_NET_FREE)` for chat,
  ready and lobby settings.
- **Alternating turns:** `arc_net_turn_end()` (sequenced), `arc_net_turn_owner()`, `arc_net_turn()`, `arc_net_my_turn()`.
  Player 0 (the host) first, then by index, skipping players who are not connected. The host refuses commands from a
  player whose turn it isn't (the sender gets `ARC_NET_EV_REFUSED` and an `ARC error net refused` line); before the start
  only free commands go through. If the player whose turn it is drops out, the turn waits; the host may end it for them.
- **Sessions:** `arc_net_setup(desc)` (game name, version, port, max players; once in init), `arc_net_host`, `arc_net_join`
  ("host:port"; again while lost = rejoin), `arc_net_leave`, `arc_net_status` / `arc_net_status_name` / `arc_net_message`,
  `arc_net_players` (index, name, connected, ready, in match, local, ping), `arc_net_local_player`, `arc_net_set_name`,
  `arc_net_set_ready`, `arc_net_start` (host; everyone starts at the same sequence point with the host's seed),
  `arc_net_started`, `arc_net_seed`, `arc_net_seq`, `arc_net_is_host`, `arc_net_desc_get`.
- **Events:** `arc_app.net_event` (new, last field but one) and the polled `arc_net_event(&ev)`: START, JOINED, LEFT,
  REJOINED, TURN, READY, NAME are sequenced (same point on every machine; a polling game gets each before any later
  command); CONNECTED, DESYNC, HOST_LOST, REFUSED, VERSION when they happen.
- **Version check:** a different game name, game version string, ARC version or protocol is refused, with the reason on
  both sides ("version mismatch: the host runs X 1.0 on ARC 0.8.0; you have X 0.9 on ARC 0.8.0").
- **Rejoin:** a client that drops reconnects by itself (30 s) or with `arc_net_join`, receives what it missed and
  applies it at once; a restarted game rejoins by name and receives the whole match. If the host still holds the old
  link (it has not noticed the crash yet), the new connection replaces it (the same running game by its token; after the
  start, the same name). `arc_net_catching_up()` is true while a backlog (or a seek) is being applied.
- **Command log:** `arc_net_log_save(path)` / `net log FILE` (text, one command a line), `arc_net_log_count`,
  `arc_net_log_line`; `arc_net_resume(path)`: a host re-applies a saved match and the players rejoin by name.
- **Desync detection:** after every applied command each machine hashes its state (new `arc_app.net_state`, else
  `save_state`'s bytes, else the dump's `game` object; plus ARC's own session view) and sends the hash to the host. On a
  mismatch every machine prints `ARC error desync seq=N tick=T player=P report=DIR` and writes `net_desync/seqN_pP/`
  (`--net-report DIR`): dump.json, log.txt, info.json (every player's hash at seq N), state.bin - all taken at the same
  sequence number on every machine.
- **LAN discovery:** `arc_net_find`, `arc_net_finding`, `arc_net_games` (UDP broadcast on port 47801, plus this machine).
- **Lobby:** `arc_net_lobby(desc)`: a ready-made UI-kit panel (name, host, LAN games, join by address, players with
  ready flags and ping, start, leave; mouse, keyboard, gamepad), returning `ARC_NET_LOBBY_STARTED` / `_BACK`.
- **Transport:** TCP, length-prefixed binary messages with a protocol version, non-blocking sockets polled once a frame on
  the main thread, keepalive pings every second, 10 s timeouts. Windows loads `ws2_32.dll` at run time, so no build
  script, project template or game build line changes (MSVC, MinGW and hot-reload builds link as before). The web build
  compiles and works offline; hosting or joining reports `ARC_NET_UNAVAILABLE` ("browsers cannot accept connections").
- **Simulated network:** `--net-sim lag=MS,jitter=MS,loss=P,drop_at=TICK,rejoin_at=TICK,timeout=MS,seed=N` or
  `arc_net_sim(spec)`: delays and uneven delays on this machine's sends, losses as TCP-like stalls (200 ms doubling;
  six in a row break the link), a pulled and replugged cable; deterministic for a seed. Also `--net-name`,
  `--net-version` (pretend to be another version), `--net-verbose`.
- **Agent commands:** `net host [PORT] | join ADDR | find | games | leave | status | players | name NAME | ready [0|1] |
  start | cmd TEXT | free TEXT | end_turn | log [FILE] | resume FILE | sim SPEC | sync | wait started|turn|turn_number N|
  connected|players N|seq N|desync|status NAME [SECONDS]`. `dump` gains a `net` object (status, local player, seq, turn,
  owner, last hash, players with ping) once the net layer has been used.
- **Snapshots, seek, replays:** ARC's state snapshots include the session view and how far the log was applied, so
  `seek`, `rewind`, `state_save`/`state_load` and the timeline work in a session (commands are re-applied at the ticks
  they were applied on). `--record FILE` also writes `FILE.net`; `--replay FILE` then reproduces a networked match
  offline. Offline commands queued by `tick()` are simply made again while re-simulating.

### Deterministic maths (`src/arc_dmath.c`)
- `arc_sinf`, `arc_cosf`, `arc_tanf`, `arc_asinf`, `arc_acosf`, `arc_atanf`, `arc_atan2f`, `arc_sqrtf`, `arc_hypotf`,
  `arc_expf`, `arc_exp2f`, `arc_logf`, `arc_log2f`, `arc_log10f`, `arc_powf`, `arc_floorf`, `arc_ceilf`, `arc_roundf`,
  `arc_truncf`, `arc_fmodf`, `arc_fabsf`: computed by ARC (no C library maths; IEEE double operations and integer bit work
  only), bit-identical across gcc, MinGW, MSVC x64 and Emscripten. Exact range reduction for any argument (Payne-Hanek).
  On 2 million random arguments each they equal the C library's double-precision result rounded to float (where glibc's
  own float functions are up to 2 ulp off). ARC's existing helpers (`arc_m4_rotate_*`, quaternions, renderers) are not
  switched, so old games draw byte-identically; multiplayer games use these for game state.

### Other
- Hot-reload builds now also take the new code's `net_event`, `net_state` and `draw_loading` after a reload (before,
  `draw_loading` kept pointing into the unloaded library).
- The tile editor's snapshot block reader accepts the net block after it.
- `samples/netturns`: a 2-4 player alternating-turn tactics game on a grid using all of the above (lobby, ARC maths,
  match random numbers, `save_state`, an `ai` command and `autoplay N` for agents, a `cheat` command to make a desync).

### Tests
- `tests/test_v080_net.c` (in the self-test): golden hashes of the maths over fixed sweeps (the same on Linux, Windows
  under Wine and wasm under Node), accuracy against the C library, special values; several machines in one process over
  in-process links with a simulated bad network: joins, unique names, version refusal on both sides, lobby commands,
  start, turns, refusals (locally and by the host), hashes, a drop-out during its turn passed on by the host and skipped,
  its rejoin, a restarted player catching up from nothing (replacing its old link the host had not seen die), resume from a saved log, an injected desync with its reports,
  leaving; offline commands with ARC's snapshots and `rewind`; the lobby clicked through. 1886 checks (149 new).
- `tests/net_test.py`: real sockets, separate headless processes on localhost: basic (lag, jitter, loss), three players
  with a pulled cable, a client killed and restarted, version refusal, refused commands, an injected desync, resume,
  LAN discovery, replay and rewind of a recorded client. Also run with Windows clients (Wine) against a Linux host.
- Post test: a lobby look (`L_LOBBY`) in all four renderers.

## 0.7.2 — 6 Nov 2026

Tools and depth. Everything is opt-in: games that do not use the new calls draw and behave exactly as on 0.7.1 (Droids and Moonbase Raid pixel-identical, Evolution within its own noise). Self-test 1737 checks; post test 185 checks (219 with reversed-Z, comparing each look with the standard picture) in software, OpenGL, Direct3D 11 and WebGL2, with and without MSAA.

Known: in OpenGL at MSAA 0 with reversed-Z (and, as before, with MSAA on), the screen is drawn into ARC's own framebuffer, where 2D text at non-integer scales can sample slightly different glyph-atlas rows than when drawn straight to the window (a few hundred pixels of HUD text).

### Tile level editor and replay timeline

### Developer tools: a tile level editor and a replay timeline

Both opt-in: a game that calls neither behaves and draws exactly as before (Droids and Moonbase Raid pixel-identical to
0.7.1, Evolution within its own run-to-run noise). They are 2D drawing on top of the frame, so all four renderers get
them; the post test has a look for the editor's grid view (software, GL 3.3, D3D11, WebGL2).

### Added
- **Tile level editor** (`arc_editor_*`, new `src/arc_editor.c`): any game with a grid of tiles describes its palette
  (`arc_editor_tile`: id, name, colour, shortcut key, optional icon texture and sub-rect, layer) and hands ARC its own grid
  (`arc_editor_desc`: size, cell pointer, `ARC_EDITOR_CHAR` or `ARC_EDITOR_I32` cells, row stride) with callbacks:
  `changed(x, y, old, new)` for every cell edit (also undo, redo, load), `save` / `load` (the game writes and reads its own
  format), `validate` (a problem shown in the status line, e.g. "deck has no lift"). `arc_editor_begin / end / open /
  is_open / set_playing / playing / get / paint / fill / flood / line / undo / redo / undo_steps / save / load / dirty /
  message / hover`.
  - A 2D top-down view over the game (pan: middle drag or SPACE + drag, arrows; zoom: wheel at the pointer; HOME fits),
    or with `world_cell` + `camera` a grid over the game's own 3D view (V), the cell under the pointer picked by a ray
    from the game's camera against the ground plane. Palette panel with tools and actions, status line (tool, tile, the
    cell under the pointer, undo / redo counts, zoom, the validate message).
  - Tools: brush (B, strokes are one undo step), line (L), rectangle (R, SHIFT = outline), flood fill (F), eyedropper (I or
    ALT + click); left button = the selected tile, right = the erase tile. Tiles by their own key or [ ]. CTRL+Z / CTRL+Y
    (CTRL+SHIFT+Z) undo / redo from a bounded ring of cell edits (`undo_cells`, default 4096 or twice the grid; a step that
    doesn't fit is kept out whole, never half-undone), CTRL+S save, CTRL+O load (revert), G grid lines.
  - F2 opens it (with dev keys, or `any_build`). It runs inside the tick from the tick's input, like the UI kit, so every
    edit is in recordings and replays and `seek` redoes it; its state (open, tool, view, undo ring) is part of state
    snapshots. While open the game's tick() is paused until P ("play from here"); draw() goes on. save is never called by a
    replay or a silent re-simulation.
  - Agent commands: `editor on|off`, `editor paint X Y CH`, `editor fill X0 Y0 X1 Y1 CH`, `editor line ...`,
    `editor flood X Y CH`, `editor undo|redo|save|load`, `editor dump` (`ARC editor row NN ...` lines), `editor tile CH`,
    `editor tool NAME`, `editor play|pause`, `editor info`; CH is a character, `=N` or a tile name. `dump` has an `editor`
    object once an editor has begun.
- **Replay timeline** (`arc_timeline_*`): a bar over a live game or a replay (`--replay`, e.g. a play session's
  `input.rec`, whose `events.jsonl` markers and F8 bookmarks it shows; this run's `arc_event`s are added too) with the tick
  and length, play / pause, a tick back / forward, speed 0.25x..8x, start / end buttons, and click or drag to seek. F9 (dev
  keys, or any replay), `--timeline`, `arc_timeline_show`. Keys while open: SPACE, LEFT / RIGHT (, .), - =, HOME, END (a
  live game keeps them while it plays). Clicks on the bar never reach the game. `arc_timeline_seek / show / shown /
  set_paused / paused / set_speed / length / mark_count / mark`. Commands: `timeline on|off|seek T|step [N]|back [N]|play|
  pause|speed X|marks|info` (also `scrub`). Display only: the bar reads the platform's raw input once a frame; seeking goes
  through the snapshots and silent re-simulation, so a state reached by seeking is the same as one played straight to
  (self-tested tick by tick). Going forward re-simulates without drawing.
- `samples/tiles`: a small tile game (a scratch copy of Droids' Cargo Hold deck) with the editor in 2D and 3D, saving to a
  text file, and save_state / load_state so the timeline can go back.

### Changed
- Going back (`seek`, `rewind`, the timeline) is allowed while recording (`--record`, play sessions): the inputs already
  recorded are replayed up to the newest tick and only then does live input continue, so the recording stays exact; the
  session's events.jsonl and bookmarks are not written twice. A live game gone back with the timeline does the same.
- A replay sought backwards and then played kept only one tick of its input history (the next ticks read the replay
  file from the wrong place); the history is now kept whole.
- A replay whose timeline has been used stays open (paused) at its end instead of quitting.
- State snapshots carry the editor's block after the decals' (older snapshots still load).

### Reversed-Z depth and the WebGPU spike

Opt-in: games that leave `arc_app.depth_mode` at 0 draw exactly as on 0.7.1 (Droids and Moonbase Raid pixel-identical,
Evolution within its own run-to-run noise). Self-test 1663 checks (43 new); post test 165 checks in software, OpenGL,
Direct3D 11 and WebGL2 with and without MSAA, and 199 checks with `--reversed-z` (and `--depth-mode infinite`), which
also compares every look with the standard run's picture.

### Added
- **Reversed-Z depth** (`arc_app.depth_mode`): `ARC_DEPTH_STANDARD` (0, as before), `ARC_DEPTH_REVERSED` (near 1, far 0
  in a 32-bit float depth buffer), `ARC_DEPTH_REVERSED_INFINITE` (the same with no far clip plane for perspective
  cameras; `zfar` still bounds `arc_sphere_visible` / `arc_aabb_visible`). Chosen once at start (the depth buffers are
  made for it); `--depth-mode standard|reversed|infinite` or `--reversed-z` override it. `arc_depth_mode()` says which
  is in effect, `arc_depth_precise()` whether this GPU gives the full gain (float depth and a 0..1 clip range).
  Standard depth can't keep two surfaces 1 cm apart at 2 km with `znear` 0.05 (they z-fight); reversed can (post test
  look `L_ZFAR`: green share of the nearer of two tilted quads 0.01 / 0.1 / 1 / 10 apart at 2000 units: standard
  1-46% / 0-65% / 7-80% / 100% across the renderers, reversed 100% everywhere with a 0..1 clip range).
  - Software renderer: depth holds clip z / w in both modes (1..0 reversed), compares and clears swapped, near-plane
    clipping at z = w, the line depth slack scaled to match.
  - OpenGL 3.3: `GL_DEPTH_COMPONENT32F` for every depth buffer ARC makes (render targets, MSAA, post scene, soft-
    particle copy); the screen is always drawn into ARC's own framebuffer (the window's depth is 24-bit) and blitted;
    `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)` when GL 4.5 or `GL_ARB_clip_control` is there.
  - WebGL2: `DEPTH_COMPONENT32F` likewise and `EXT_clip_control` when the browser has it (Chrome, Safari; partly
    Firefox); with reversed-Z the canvas is not antialiased by the browser: ARC multisamples its own screen.
  - Direct3D 11: `DXGI_FORMAT_D32_FLOAT` (`R32_TYPELESS` + `R32_FLOAT` views where the depth is read), clear 0,
    swapped compare states; D3D's 0..1 clip range needs no fix-up.
  - Without a 0..1 clip range (GL < 4.5 without the extension, WebGL2 without `EXT_clip_control`, D3D11 under Wine)
    ARC still draws reversed with float depth (the vertex shader writes z * 2 - w); the gain is about 10x instead of
    1000x (resolves 1 unit at 2000 instead of 10) and ARC logs it. `--no-clip-control` forces this path on GL/WebGL2.
  - Everything that touches depth follows: per-batch compares (`ARC__Z_LESS` / `GREATER` swapped: `ARC_DEPTH_HIDDEN`,
    x-ray, `ON_TOP`, `TEST_ONLY`), soft particles (the inverse view-projection includes the 0..1 step, so every
    renderer's reconstruction is unchanged), SSAO (empty depth = 0, orthographic depth test flipped), the sky (built
    from the standard matrix), render targets (cleared to 0). `depth_pull` and the line depth push move points in the
    world, so they need no change. Shadow maps stay standard (their own matrices, LESS, cleared to 1).
  - `arc_view_proj`, `arc_camera_view_proj`, `arc_world_to_screen`, `arc_screen_ray`, billboards, cells and LOD keep
    the standard matrix in every mode.

### Tests
- `tests/test_v072_depth.c` (self-test, software renderer, switching modes between render-target passes with the
  internal `arc__depth_mode_set`): precision far away, every depth feature drawing the same picture in all three modes
  and still working, geometry beyond `zfar` only with no far plane, the public matrices staying standard.
- `tests/test_post.c`: looks `L_ZFAR` (precision), `L_OSKY` (sky under an orthographic camera), `L_OPLAIN` / `L_OSSAO`
  (SSAO under an orthographic camera); with `--reversed-z` / `--depth-mode infinite` the pictures are saved as
  `arc_post_rz_N.png` / `arc_post_inf_N.png` and compared with `arc_post_N.png` from a standard run in the same folder
  (at most 0.2% of pixels more than 24 apart; the x-ray look 2%, its scan lines move with time in a window).

### Experiments
- `experiments/webgpu/`: a WebGPU spike, not part of the engine (see its `REPORT.md`): ARC's meshes and 144-byte
  instances drawn with raw `navigator.gpu` through EM_JS and a WGSL port of the basic mesh shader, reversed-Z
  `depth32float`; matches ARC's software renderer (mean 0.33/255). Estimate for a full backend: about 1,900 lines.
  Recommendation: later.

## 0.7.1 — 6 Nov 2026

Speed. Everything is opt-in: games that do not use the new calls draw and behave exactly as on 0.7.0 (Droids and Moonbase Raid pixel-identical, Evolution within its own noise). Self-test 1620 checks; post test 153 checks in software, OpenGL, Direct3D 11 and WebGL2, with and without MSAA, and with compressed textures on the GPU and decoded on the CPU.

### Scene speed: cells, LOD, static batches, frame budget

All opt-in: a game that calls none of the new functions draws exactly as before (Droids, Moonbase Raid: pixel-identical
to ARC 0.7.0; Evolution: within its own run-to-run noise). Everything decides what is *queued*, so all four renderers
(software, GL 3.3, D3D11, WebGL2) get it with no shader changes.

### Added
- **View tests**: `arc_sphere_visible(center, radius)`, `arc_aabb_visible(lo, hi)` against the current camera.
- **Cells and portals** (room visibility): `arc_cell_add(id, lo, hi)` (several boxes per cell), `arc_portal_add(a, b, lo, hi)`,
  `arc_portal_set_open` / `arc_portal_is_open`, `arc_cells_clear`, `arc_cell_at(p)`, `arc_cell_visible(id)`,
  `arc_cells_visible_count`, `arc_cells_compute(camera, w, h, bits)` (tick-safe), `arc_set_draw_cell(id)` /
  `arc_get_draw_cell`, `arc_cells_set_culling(on)`, `arc_cells_debug_draw()`. From the camera's cell ARC walks through
  open portals, narrowing the view to each portal's screen rectangle (near-plane clipped); a camera outside every cell
  (top-down) sees each cell whose box is in view. Meshes drawn after `arc_set_draw_cell(id)` are not queued while that
  cell is hidden (resets to 0 each frame; particles, decals, trails and billboards are never culled). Cached per camera.
  Commands: `cells`, `cells on|off`, `cells draw` (wireframe overlay).
- **Levels of detail**: `arc_mesh_set_lod(base, level, lod, screen_size)` (fraction of the view's height covered by the
  instance's bounding sphere) and `arc_mesh_set_lod_distance(base, level, lod, distance)`, levels 1..3;
  `arc_set_lod_bias(bias)` (quality setting), `arc_set_lod_force(level)`, `arc_mesh_lod_level(base, model)`. Picked per
  instance when queued, so shadows use the same level. Commands: `lod`, `lod bias X`, `lod force N`.
- **Static batches**: `arc_static_create / add / add_cell (-1 = from its centre) / set_chunk / build / draw / clear /
  destroy / mesh_count / item_count`. Merges static draws into one mesh per texture + material (+ cell, + chunk), the
  tint baked into vertex colours, mirrored matrices handled, materials/textures shared (not owned), shadow casting kept.
  `arc_static_draw` skips chunks outside the view (not while shadows are on).
- **Frame budget**: `arc_get_frame_budget()`, `arc_set_frame_budget(ms)` (default 16.67). Parts: tick, draw (queue
  build), sort, submit, present (GPU/vsync wait), audio (audio tick + mixer), other, plus the game's ARC_PROF zones;
  smoothed. Shown as bars under the FPS overlay graph (red: a part alone over budget; amber: the biggest part of an
  over-budget frame), printed by `stats` (`ARC scene`, `ARC budget`, `ARC budget_zone` lines), and in `dump` as `budget`.
- `arc_gfx_stats` gains `culled`, `lod_instances[4]`, `cells_visible`, `static_draws` (at the end; dumped when non-zero).
- `samples/deck/deck.c`: a 40-room Droids-like deck (4,000 static tiles and wall blocks, 200 droids with 3 LODs), every
  feature switchable with `--set deck.cells|static|lod|view|doors|shadows|chunk`; doubles as the benchmark.

### Measured (deck sample, 960x540, p50 ms per frame; GL = llvmpipe under Xvfb, only indicative)
| view | none | cells | static | lod | static+cells | all |
|---|---|---|---|---|---|---|
| first person, soft | 131.0 | 79.7 | 117.9 | 108.1 | 69.6 | 65.6 |
| top-down, soft | 139.4 | 115.9 | 131.7 | 122.5 | 110.2 | 99.3 |
| overview, soft | 94.4 | 90.8 | 88.1 | 58.1 | 87.8 | 54.2 |
| first person, GL | 76.6 | 32.9 | 79.0 | 44.8 | 32.0 | 22.1 |
| top-down, GL | 58.8 | 38.4 | 58.5 | 35.9 | 36.9 | 27.1 |
| overview, GL | 77.8 | 78.1 | 120.3 | 52.4 | 121.8 | 49.9 |

Instances queued per frame: 4,200 without static batching, 202 with it (77 with cells in first person). Draw calls were
already 5 without batching, because ARC instances every mesh; with static+cells they become ~24 (one per visible room
and group). Static batching's gain in ARC is the per-instance work (queue, sort, 144-byte instance uploads), not draw calls.

### Loading and compressed textures

Both are opt-in: a game that does not call `arc_load_begin` and has no `.arct` / version 4 `.arcm` files loads, draws and
behaves exactly as before.

## Background asset loading
- `arc_load_begin(flags)` / `arc_load_end()`: between them `arc_texture_load(_ex)`, `arc_mesh_load`, `arc_sound_load`
  and `arc_music_load` queue the file and return the handle at once ({0} if the file is missing, as before). Handles are
  reserved in queue order, so they are the same in every run.
- Desktop: worker threads (pthreads on Linux, Win32 threads with SRW locks and condition variables on Windows, behind a
  small `arc__threads` table in the platform layer; `--load-threads N`, default CPUs - 1, 1..4) read and decode
  (PNG, JPEG, QOI, `.arct`, `.arcm`, MP3/QOA/WAV sounds); the main thread uploads in queue order within a time budget
  per frame (`arc_load_set_budget`, 4 ms default, at least one file a frame). Web: no threads (no pthread flags): the
  main thread decodes and uploads a slice per frame within the same budget. Packs are looked in first, as before.
- While a group with flags 0 loads, ticks wait: `tick()` is not called and `arc_app.draw_loading(progress)` (new field,
  at the end of `arc_app`) or ARC's own `arc_draw_loading_screen` is drawn instead of `draw()`. The first tick therefore
  sees everything loaded, so ticks, dumps and replays do not depend on load time. Loading-screen frames are capped at
  60 a second on desktop (without vsync an uncapped screen took the CPU from the loader threads). `ARC_LOAD_BACKGROUND` groups load
  while the game runs (tick logic must not depend on when they finish).
- Headless (agents, tests) is deterministic: `arc_load_end` finishes the group before returning, in queue order on the
  main thread. `--load-items N` instead finishes N files a frame (headless too, still deterministic).
- `arc_load_done`, `arc_load_progress` (by bytes), `arc_load_status` (counts, bytes, failures, seconds),
  `arc_load_wait`, `arc_load_on_done`, `arc_texture_ready`, `arc_mesh_ready`, `arc_sound_ready`, `arc_music_ready`.
- Handles used before they are ready are safe: a texture is a 1x1 transparent stand-in reporting 0 x 0, a mesh has no
  vertices (draws nothing, zero bounds and triangles), a sound gives no voice (the audio variation random stream still
  advances, so it stays the same), `arc_music_play` / `_stop` / `_set_volume` are remembered and applied when the music
  is ready. `arc_mesh_set_texture` / `_material` / `_double_sided` / `_cast_shadow` and `arc_texture_set_smooth` made
  meanwhile are kept, as if made after loading. Destroying a handle before it is ready drops the load (also when the
  slot has been reused). A load that fails logs as before and leaves an empty handle.
- Hot reload (`--hot`) watches queued files too; `.arct` files hot-reload (also switching between PNG and `.arct`).

## GPU-compressed textures
- New `.arct` container (see `src/arc_texc.c`): BC1, BC3, BC4, BC5, BC7 with mip levels, payload optionally zlib.
  `.arcm` version 4 = version 3 whose texture and material maps may be `.arct` (older ARC refuses it with "unknown
  version"); version 2 files may also carry `.arct` images (kept at version 2 by the tools). Old files load unchanged.
- Loading: `arc_texture_load(_ex)`, `arc_mesh_load`, the new `arc_texture_from_memory`, packs and hot reload take them.
  The blocks go to the GPU as they are where the GPU supports the format (D3D11: BC1/3/4/5/7 checked with
  CheckFormatSupport; desktop GL: `GL_EXT_texture_compression_s3tc`, RGTC (core in GL 3), `GL_ARB_texture_compression_bptc`
  or GL 4.2; WebGL2: `WEBGL_compressed_texture_s3tc`, `EXT_texture_compression_rgtc`, `EXT_texture_compression_bptc`,
  enabled by name) and the first level's sides are multiples of 4; otherwise, always in the software renderer and with
  `--no-compressed-textures` (or env `ARC_NO_COMPRESSED_TEXTURES`), ARC decodes them to RGBA8 at load with its own C
  decoders (all eight BC7 modes). The software renderer samples the file's own mip levels.
- BC5 normal maps: ARC rebuilds Z (blue) on the CPU path; on the GPU path the mesh shaders of all GPU renderers rebuild
  it when the material's normal map is BC5 (a flag in the material constants). Uncompressed textures are unchanged.
- `arc_texture_format`, `arc_texture_format_supported`, `ARC_TEXFMT_*`; `arc_gfx_stats` gains `textures`,
  `textures_compressed`, `texture_bytes` (appended). `arc_texture_update` on a compressed texture turns it into RGBA8.
- Tools: `tools/texcompress.py` (numpy): PCA endpoints + least-squares refits + a +-1 endpoint search for BC1/BC3,
  both BC4 modes for alpha and BC5, BC7 mode 6; mips box-filtered before compressing (normals renormalised); `--arcm`
  / `--arcm-batch` recompress existing meshes, `--report` compares with a naive encoder. `tools/mesh2arcm.py --compress`
  compresses straight from the source images.
- New flags: `--no-compressed-textures`, `--load-threads N`, `--load-items N` (in `--help` and AGENTS.md).

## Tests
- `tests/test_v071_load.c` (in the self-test): hand-made BC1/BC3/BC4/BC5/BC7 blocks decoded bit-exactly, `.arct`
  parsing (zlib, mips, bad files), a version 4 mesh with a BC1 texture and BC5 normal map, version 1/2/3 and `.axm`
  files, the queue (progress by bytes, holding ticks, handles before ready, settings kept, failures, destroy before
  ready, packs, music started when ready, same data as loading at once), hot reload, the loading screen.
- `tests/test_post.c` look `L_CTEX`: compressed and RGBA8 versions of the same textures drawn side by side plus a lit
  BC5 normal map; run in all four renderers, with and without `--no-compressed-textures`.

## 0.7.0 — 5 Nov 2026

Effects, audio and UI. Everything is opt-in: games that do not use the new calls and fields draw, sound and behave exactly as on 0.6.7 (Droids and Moonbase Raid pixel-identical, Evolution within its own noise). Self-test 1497 checks; post test 85 checks in software, OpenGL, Direct3D 11 and WebGL2, each with and without MSAA.

### Particles, trails and decals

**Flipbook particles.** `arc_fx` gains `frames_x`, `frames_y` (the texture is a sheet of frames, read left to right,
top down), `fps` (frames per second, looping; 0 = the sheet plays once over each particle's life) and `frame_random`
(each particle starts on a random frame, from the particles' own random stream). Each flipbook effect gets a quad of
its own covering one frame; the frame is chosen per particle by the instance's texture offset (the 0.6 scroll
fields), so the four renderers needed no change.

```c
static arc_fx SMOKE = { .life = 1.5f, .size = 0.6f, .frames_x = 4, .frames_y = 4, .soft = 0.3f };   /* .texture = the sheet, set in init */
```

**Soft particles.** `arc_fx.soft` (world units): the particle fades out where it comes within that distance of what
is drawn behind it, so smoke and dust have no hard line where they cut the floor or a wall. Before the see-through
batches of a pass that holds a soft particle, the depth drawn so far is made readable: the software renderer reads
its depth buffer; GL and WebGL2 blit it into a depth texture (the framebuffers ARC makes are DEPTH_COMPONENT24; for
the window's own depth the formats are tried once and the one that works is kept: DEPTH_COMPONENT24 under GLX,
DEPTH24_STENCIL8 in Chromium's WebGL2); Direct3D 11 copies it (sample 0 when multisampled) into an R32F texture, so
the window, multisampled, post-processing and render-target depth buffers are now all created readable (same depth
format, typeless storage). Each soft pixel's alpha is multiplied by `clamp(|S - P| / soft, 0, 1)`, P = the pixel's
world point, S = the depth buffer's point at that pixel through the inverse view-projection (perspective and
orthographic alike). No soft particle in a pass: no copy, nothing changes. If a GL driver can't copy the window's
depth, one `ARC log` line says so and particles are drawn hard.

**Sub-emitters.** `on_death` / `on_death_count`: burst another effect where each particle ends (along its last
velocity); `on_bounce` / `on_bounce_count`: where it bounces off the floor plane or a solid faster than 1 unit/s
(along the surface normal). Count 0 = the sub-effect's own `burst`. Resolved when the effect is first used (an effect
may name itself); bursts fire after the tick's move, at most 4096 a tick.

**Solid collisions.** `arc_fx.solid(x, y, z, user)` with `solid_user`: the game's own test (tiles, walls, a height
map). A particle that moves into a solid has the move undone on each axis that went in, and bounces on it keeping
`bounce` of its speed (the other axes slow as on the floor); with `bounce` 0 it ends there and fires `on_death`. One
call per particle per tick, three more on a hit.

**Trails.** A camera-facing ribbon through the last positions of a moving thing. The game owns an `arc_trail` (part
of its state; no allocation): `arc_trail_push(&t, pos)` every tick (ages the points by `arc_dt()`, drops those older
than `t.life`, adds the new one; `t.min_dist` moves the head instead of adding a point when it has hardly moved),
`arc_trail_age(&t)` when there is nothing to add, `arc_trail_clear(&t)` on teleports, and
`arc_trail_draw(&t, &style)` in draw(). `arc_trail_style`: `width`/`width_end`, `color`/`color_end`,
`alpha`/`alpha_end` (head to tail by age; default 1 to 0), `glow`, `additive`, `texture` (u along, v across; {0} = soft
edges). Up to 64 points (`ARC_TRAIL_MAX`), 256 trails drawn a frame; drawn as unlit see-through meshes from a pool
made once.

```c
arc_trail_push(&G.rocket_trail, G.rocket.pos);                                  /* tick */
arc_trail_draw(&G.rocket_trail, &(arc_trail_style){ .width = 0.3f, .color = 0xFFA040, .additive = true });   /* draw */
```

**Decals.** Flat marks laid on floors and walls (scorch, blast, oil, footprints):
`arc_decal_add(tex, pos, normal, size, angle, argb, life)` and `arc_decal_add_ex(..., w, h, ..., flags)`
(`ARC_DECAL_ADDITIVE` for glowing marks). A fixed pool of `ARC_MAX_DECALS` (256): an expired slot is reused first,
else the oldest is replaced. They fade out over the last quarter of `life` (0 = until replaced), optionally with
camera distance (`arc_decal_fade_distance(start, end)`), and are lit like the surface. `arc_draw_decals()` in draw()
draws them as quads on the surface with the 0.6.3 depth path (`ARC_DEPTH_TEST_ONLY` + `depth_pull` 0.002, first in the
see-through layer), so they never z-fight. `arc_decal_count()`, `arc_decals_clear()`. Decals are engine state like
particles: state saves, `seek` and `rewind` carry them (written only once a game has used decals, so older states and
games without decals are unchanged).

- Opt-in throughout: an `arc_fx` with the new fields zero, and games that never call the new functions, run and draw
  exactly as before. Moonbase Raid identical to the 0.6.2 backup; Droids (game, gallery, duel, map, pause, title)
  pixel-identical with 0.6.7; Evolution within its own run-to-run noise.
- Tests: `tests/test_v07_fx.c` (self-test, 1333 checks): exact flipbook frames by age (fps and play-once, a 4 x 1 and
  a 2 x 2 sheet), the soft fade (0.1 / 0.4 of white over black), a decal on a wall with no z-fighting, the oldest
  decal replaced and expired slots reused first, decal lifetimes and state round trip, trail ageing, capacity,
  min_dist and its fade along the ribbon, sub-emitters on death and bounce (and an effect naming itself), solid
  bounces and stops. Post test (85 checks) adds five looks: flipbook (random start frames, each quad one whole
  frame), soft particles against the window's depth, the post-processing buffer's and a render target's (a soft one
  fades near a wall, a hard one does not, a soft one with only sky behind is untouched), decals on a floor and a wall,
  a trail fading from head to tail. Each new check was seen to fail with its feature broken.
- Renderers checked: software, GL 3.3 (Xvfb), Direct3D 11 (Wine) and WebGL2 (headless Chromium), each with
  `--msaa 0` and `--msaa 4`.

### Sound and music

**Game audio that does not sound mechanical, and music that follows the game.** All of it is opt-in: with nothing
set, the mixer's output is bit-for-bit what 0.6.7 produced (checked by mixing a fixed scene of plays, 3D voices,
filters, reverb, buses, streams, QOA and MP3 music and 40 voices over the 32-voice pool with both builds).

- Variation: `arc_sound_set_variation(s, semitones, volume_range)` gives every play of a sound a random pitch
  (+-semitones) and volume (down by up to volume_range). Drawn from the audio system's own generator
  (`arc_audio_seed`, default seed 1), never `arc_rand_*`, so the game's random stream and replays are untouched.
  `arc_audio_random(lo, hi)` gives the same generator to games for per-play variety of their own.
- Voice limits and priorities: `arc_sound_set_limit(s, max, steal)` and `arc_bus_set_limit(bus, max, steal)` cap how
  many voices play at once; a play over the cap takes the oldest (`ARC_STEAL_OLDEST`) or quietest
  (`ARC_STEAL_QUIETEST`) of them, or is refused (`ARC_STEAL_NONE`; the voice handle is stale).
  `arc_sound_set_priority(s, p)`: a play only takes voices of its own or lower priority, lowest first, for caps and
  when all 32 voices are busy (which otherwise works as before: the oldest one-shot, then the oldest loop).
- Ducking: `arc_bus_duck(bus, trigger_mask, db, attack, release)` lowers a bus by db while a voice, stream or music
  on any trigger bus plays (music under speech or explosions); straight lines in dB over attack / release seconds.
  `arc_bus_ducked(bus)` reports the current dB.
- Occlusion: `arc_set_occlusion(fn, user)` asks the game how blocked a positional voice is (0..1, from the sound to
  the listener) when it starts and after every tick; `arc_voice_set_occlusion(v, amount)` sets it by hand. Heard as
  a gain and a two-pole low-pass (fully occluded: 0.4 and 800 Hz, `arc_set_occlusion_filter`) that glide over 50 ms;
  at 0 the voice is untouched.
- Layered music: `arc_music_link(stem, lead)` makes tracks of one piece play, pause, stop and loop with their lead,
  started by one mixer command so they stay locked to the sample. `arc_music_fade(m, level, seconds)` glides a
  track's fade level; `arc_music_set_intensity(lead, 0..1, seconds, when)` fades stems in one after another.
- Beat sync: `arc_music_set_tempo(m, bpm, beats_per_bar, first_beat)`; `arc_music_switch(from, to, loop, when, fade)`
  starts `to` (and its stems) on the next beat or bar of `from` (`ARC_SYNC_NOW / BEAT / BAR`) with a crossfade and
  stops `from` when faded out; `arc_music_stinger(clock, sound, volume, when)` plays a one-shot on the music bus that
  starts exactly on the next beat or bar; intensity changes can wait for one too. `arc_music_position(m)` and
  `arc_music_beat(m)` tell the game where the music is.
- Self-test: `tests/test_v07_audio.c` (43 checks on rendered samples: variation spread and reproducibility, refusal
  and stealing over limits, priority, 6 dB after a 10 ms attack and back after release, occluded noise quieter and
  with far less high-frequency energy, a glide with no step over 0.001, stems sample-aligned over loops, odd chunk
  sizes and pause, a switch landing on frame 200 of a 100-frame beat, a stinger starting on its beat and bar).
  Each check was seen to fail with its feature broken. Self-test 1339 checks.

### UI and UX

**Keyboard and gamepad navigation, easing and UI animation, accessibility, rich text and string tables.** All
opt-in: without the new calls, games look and behave exactly as before (Droids, Moonbase Raid unchanged; Evolution
within its own noise).

- **Navigation.** `arc_ui_set_nav(true)` shows the focus ring from the start and moves it by layout: arrows, the
  d-pad and the left stick go to the nearest widget in that direction (so 2-column grids work), held directions
  repeat (after 0.4 s, then 10 a second), UP/DOWN wrap at the ends, TAB / SHIFT+TAB step in layout order. A focused
  slider or select keeps LEFT/RIGHT (and the stick, with repeat). ENTER/SPACE/PAD_A press, as in 0.6; moving the
  mouse hides the ring until the next direction. Off, the 0.6 keys work as they always have.
  `arc_ui_back_pressed()`: ESC or PAD_B went down this tick and no text field took it. `arc_ui_focused()`: the label
  with the ring last tick. All of it reads ARC's recorded input, so replays and `rewind` match; the navigation state
  is in state snapshots (a 0.7 block after the 0.6 one; older state files still load).
- **Easing.** `arc_ease_in/out/inout_quad`, `_cubic`, `_back`, `arc_ease_out_elastic`, `arc_ease_out_bounce`,
  `arc_ease_inout_sine`, `arc_ease(kind, t)` by number and `arc_tween(from, to, t, kind)`. t is clamped; every curve
  gives 0 at 0 and 1 at 1.
- **UI animation.** `arc_ui_theme.anim` (new last field; 0 = none): panels scale and fade in when they appear and out
  when they stop being drawn (from a copy of their last drawing), widgets fade between their colours on hover and
  sink a little while pressed. Cosmetic: click rects never move.
- **Screen transitions.** `arc_transition(ARC_TRANSITION_FADE / WIPE_LEFT / WIPE_DOWN, seconds, rgb)` covers the
  screen, holds for one tick (`arc_transition_covered()`: swap the level now), then uncovers. Drawn on top of the UI,
  driven by ticks. `arc_transition_active()`, `arc_transition_amount()`.
- **UI scale.** `arc_ui_set_scale(s)` multiplies every widget's size, padding and text (built-in or loaded font) on
  top of `arc_dpi_scale()`; `arc_ui_scale()`.
- **Colour blindness.** `arc_palette_cb(i)`: the Okabe-Ito colours. `arc_cvd_simulate(rgb, mode)` (Machado 2009) and
  `arc_cvd_daltonize(rgb, mode)` for ARC_CVD_PROTAN / DEUTAN / TRITAN; `arc_set_cvd(mode)` + `arc_cvd(rgb)` to wrap a
  game's key colours once and let an options menu pick; `arc_cvd_lut(mode)` builds a colour-grading LUT that
  daltonizes the whole picture through `arc_post.lut` (no renderer changes).
- **Captions.** `arc_caption(text, seconds, rgb)` queues subtitle lines, shown one after another centred near the
  bottom on a backdrop, in the UI font and scale, with markup; `arc_caption_current()`, `arc_caption_clear()`,
  `arc_caption_style(scale, backdrop)`.
- **Rich text.** `[c=FF8000]..[/c]` colours (nesting), `[icon=name]` (registered with `arc_rich_icon`, a texture or
  part of one, one line tall), `[key=F]` keycaps and `[key=PAD_A]`.. coloured pad buttons, `[[` for a bracket.
  `arc_rich_draw / arc_rich_width / arc_rich_height` (built-in font or a loaded one), the `ARC_TEXT_RICH` flag for
  `arc_draw_text_ex` and `arc_font_draw_aligned`, `arc_rich_strip`. In the UI, `arc_ui_set_rich(true)`: widget text
  is measured and fitted with its markup (too long even shrunk: cut as plain text), and `ui` lists labels without
  it. Plain text, and markup when not asked for, draw exactly as before.
- **Localisation.** `arc_tr_load(lang, path)` (from packs first, like every loader) / `arc_tr_load_memory`: UTF-8
  `key = text` lines, `#` comments, `\n` escapes; loading a language again adds to it. `arc_tr(key)`: the active
  language, then the fallback (the first loaded unless `arc_tr_set_fallback`), then the key. `arc_trf(key, ...)`
  formats the text into the frame arena. `arc_tr_set_language`, `arc_tr_language`, `arc_tr_has`,
  `arc_tr_languages`, `arc_tr_clear`.
- Tests: `tests/test_v07_ui.c` (self-test 1417 checks): navigation in a 2-column grid by keys, stick edges, held
  d-pad repeat, ENTER and PAD_A, back, the 0.6 behaviour with it off; scale doubling positions and text; panel open
  and close animation; easing endpoints and shapes; caption timing and colour; transition covered on exactly one
  tick; colour-blind remaps separating confused pairs; string-table fallback chain; rich text widths and pixels
  (colour runs, keycap, icon, right-aligned) read back from a software render target, and plain text left alone.
  Each check fails with its feature disabled. Post test unchanged (51 checks) in software, GL and D3D11.

## 0.6.7 — 5 Nov 2026

**Mouse look.** `arc_mouse_capture(bool)` hides the pointer and holds it in the window, and `arc_mouse_delta()` keeps
reporting movement at any edge (`arc_mouse()` becomes an unbounded virtual position, so replays and the agent
`mouse X Y` command work as before). `arc_mouse_captured()` says whether it is in effect.

- Windows: Raw Input, the cursor hidden and clipped to the window; measured from the window centre when no raw input
  arrives (some remote desktops and drivers). Let go when the window loses the focus, taken back when it returns.
- Linux: the pointer grabbed into the window with a blank cursor and warped back to the centre after each move;
  checked under Xvfb (moves of 14 window widths reported in full).
- Web: the browser's pointer lock (asked for at once and again on each click while wanted; Esc lets go).
- Headless: captured as asked. Self-test 1296 checks.

Droids uses it for first-person mouse look.

## 0.6.6 — 5 Nov 2026

**Long agent commands are no longer cut short** (MechBattleArc's request: its 18-word `loadout` command lost its last
values without a word).

- A command may have up to 64 words (was 16) and 4,095 characters (was 1,023, cut silently when the script was
  split). A longer one is not run, and says so: `ARC error command has more than 64 words, not run: ...` or
  `... longer than 4095 characters ...`.
- `--stdin` reads lines of up to 16 KB.
- Self-test: a 21-word game command arrives whole (1294 checks; `build.sh` and `build.bat test` send it).

## 0.6.5 — 4 Nov 2026

**Plain fills no longer break 2D batches.** Untextured 2D drawing (rectangles, lines, circles, untextured
`arc_draw_triangles2d`) now joins whatever batch is open, and a batch holding only plain shapes so far takes the
next texture. Only a change of texture between textured draws, or of blend or clip, starts a new batch. Plain
vertices carry a marker texture coordinate (`u = -4096`) that the 2D shaders read as white, in all four renderers;
nothing changes in the API.

- Moonbase Raid's case (a texture and fills alternating, 5000 quads) is now one batch instead of 5000; the self-test
  frame drawing it dropped from over 5000 draw calls to 157. HUDs that mix boxes and text batch the same way.
- Pictures are unchanged: Droids (game, HUD, deck map, pause menu, title, transfer screen) pixel-identical with
  0.6.4; Moonbase Raid identical; Evolution within its own noise.
- Tests: self-test 1293 checks (draw calls for the 5000-quad frame); post test 51 checks (a fill between two textured
  quads shows pure green on the GPU; it fails if a renderer ignores the marker), passing in software, GL, D3D11 and
  WebGL2.

## 0.6.4 — 4 Nov 2026

**Draw limits are no longer silent** (Moonbase Raid / Operation Nimrod's request: past 4096 2D batches in a frame,
half its baked floor came out black with no message).

- The 2D batch limit is now 65,536 a frame (was 4,096; a new batch starts at every texture, blend or clip change).
- When any per-frame limit fills (2D vertices, 2D batches, mesh instances, immediate 3D vertices, line points,
  skinning matrices, render passes), the draws that do not fit are counted, and the first time each limit fills one
  line names it: `ARC error draw limit: more than N ... in one frame; later ones are dropped`. The count is
  `arc_stats().dropped` (this frame), and the dump's `stats` has `dropped` and `dropped_total`; the `stats` command
  prints both.
- Self-test: the request's case (5000 quads alternating a texture and fills into a 6528 x 3024 target, the last one
  with a texture of its own) draws its last quad and drops nothing; it fails at the old limit. 1292 checks.

## 0.6.3 — 4 Nov 2026

**Depth and draw order for meshes.** New `arc_mesh_style` fields, all renderers; games that do not set them draw
exactly as before (Droids and Moonbase Raid pixel-identical with 0.6.2; Evolution within its own run-to-run noise):

- `depth`: `ARC_DEPTH_TEST_ONLY` (tested, but never hides what comes after: glows, ground effects),
  `ARC_DEPTH_ON_TOP` (ignores depth: markers that show through everything), `ARC_DEPTH_HIDDEN` (only where
  something nearer covers it).
- `depth_pull`: moves a mesh toward the camera by a fraction of its distance, on the same pixels, so floor markings
  and decals never z-fight the surface they lie on (negative pushes it away). Like 0.6.2's line push it is done when
  queued, so identical in every renderer.
- `layer` and `order`: background, opaque, transparent and overlay layers drawn in that order in each pass (immediate
  triangles and lines between opaque and transparent), and an order number inside a layer.
- `xray` / `xray_rgb`: also draw the mesh as a glowing see-through silhouette wherever other solid meshes hide it (a
  player behind walls). The silhouette is drawn after the other solid meshes and before the mesh itself, so a mesh
  never x-rays its own hidden parts (the post test checks this too).

Each mesh batch now carries its own blend and depth state, which the GL, WebGL2, D3D11 and software renderers apply
per batch; shadow maps take only the solid batches with the usual depth. Solid meshes with the usual depth and
order 0 are still batched by mesh. The post test has a new look with every mode beside a control case (49 checks),
passing in software, GL, D3D11 (Wine) and WebGL2 (Chromium).

**D3D11 shader cache.** Compiled shaders are kept in the save folder (`arc_shaders.d3d11`), keyed by a hash of the
HLSL and ARC's version, so later starts skip `d3dcompiler` (in Wine: 200 ms to 3 ms). A damaged or stale file is
compiled again and rewritten; `--no-shader-cache` turns it off. The start-up log line says how many came from the
cache.

## 0.6.2 — 3 Nov 2026

**Line depth push.** `arc_set_line_depth_push(fraction)`: lines drawn after it are moved `fraction` further from the
camera along each point's own line of sight (perspective: away from the eye; orthographic: straight back). Each
point lands on the same pixel, so a guide line still reads as running through the models it was placed on, but it
sits behind them and never cuts across them, from any camera position. Done when the line is queued, so it is the
same in every renderer. It lasts until changed and resets each frame. The post test checks it (a line in front of
a box, pushed behind: hidden over the box, on the same row beside it) in software, GL and D3D11; with the push off
the check fails, as it should.

## 0.6.1 — 3 Nov 2026

**Skins.** `arc_draw_nine` draws a nine-slice texture: the corners unstretched, the edges stretched one way and the
middle both, so one frame image makes panels and buttons of any size. `arc_ui_set_skin` gives arc_ui a nine-slice
texture for its panel, title bar, and widget / hover / active states in place of the theme's flat colours (hover
falls back to the widget skin, active to hover; disabled widgets draw half see-through). Sliders and progress bars
draw a see-through accent bar inside a skinned frame. Games without skins draw exactly as before. The post test
checks the nine-slice regions pixel by pixel; Droids' Ludo-made sci-fi skin was checked in GL, D3D11 and WebGL2.

**The post test runs on real renderers.** `tests/test_post.c` now waits for each look's picture to reach the disk before
drawing the next, and runs at 192 x 128 (Windows will not open a narrower window), so it passes in a GL window and in
D3D11 as well as headless: `build/test_post_gl --frames 1300`, or the Windows build of it. `build.sh` / `build.bat`
give the headless run 200 frames.

## 0.6.0 — 3 Nov 2026

The shader update: nine features, in all four renderers (software, GL 3.3, WebGL2, D3D11), each checked against the
software renderer (the reference) and by the self-test. Games that don't opt in draw exactly as before (Droids,
Moonbase Raid and Evolution compared pixel for pixel). Multiplayer moves to 0.7.

**Materials** (`arc_material`, `arc_mesh_set_material`): a normal map (OpenGL convention, green = up the texture;
no tangents stored: the frame comes from the triangle), an ORM map (occlusion, roughness, metallic, as glTF) with
metallic / roughness factors for **PBR-lite** shading (GGX highlight, Fresnel, reflections of a sky-like environment
that blur with roughness; `arc_set_environment` to choose it), and an **emissive map** times an emissive colour
(above 1 blooms). `.arcm` files carry a material block after the texture (older ARC ignores it), and
`tools/mesh2arcm.py` fills it from glTF materials (`normalTexture`, `metallicRoughnessTexture`, `occlusionTexture`,
`emissiveTexture`, the factors, `KHR_materials_emissive_strength`), or from options: `--normal-map`,
`--normal-from-height` (bump from a height/colour image), `--orm-map`, `--emissive-map`, `--metallic`, `--roughness`,
`--no-material`. Ludo models come in with their normal and metal/rough maps as they are.

**Point and spot lights**: `arc_light_point(pos, rgb, intensity, range)`, `arc_light_spot(pos, dir, rgb, intensity,
range, inner, outer)`, added each frame from `draw()` like drawing. Up to 16 per pass (`ARC_MAX_LIGHTS`); with more,
the strongest near the camera win. Smooth falloff to zero at `range`; diffuse on every lit mesh, GGX highlights on
PBR ones. No shadows from them.

**Post-processing** (new `arc_post` fields): `ssao` / `ssao_radius` (ambient occlusion from the depth buffer, works
with MSAA), `fxaa` (edge-searching, after FXAA 3.11: steps smoothed, straight edges left sharp), `lut` /
`lut_strength` (colour grading; `arc_lut_build(fn, user, size)` makes a table in code, `tools/make_lut.py` makes a PNG
from 10 presets or for grading in an image editor), and the retro set: `scanlines`, `crt_curve`, `pixelate`,
`aberration`.

**Material effects** (new `arc_mesh_style` fields, for `arc_draw_mesh_styled`): `dissolve` (burns away through a
noise pattern fixed to the model, with a glowing edge: `dissolve_rgb`, `dissolve_glow`, `dissolve_width`; shadows burn
too), `hologram` (see-through, glowing, scan lines, in the tint colour), `scroll_u` / `scroll_v` (moving textures) and
`outline` / `outline_rgb` (inverted-hull outline in world units). The instance grew from 112 to 144 bytes.

**Shadows**: `arc_set_shadow_cascades(count, distance)`: 2 or 3 cascades following the screen camera (a 2x2 atlas),
sharp near it and reaching `distance`, blended where they meet. `arc_set_shadow_softness(s)`: a 5x5 tent of
comparisons for wider, softer edges. Defaults keep the single box and the 3x3 filter.

Also: `build.sh web` takes games outside the ARC folder; WebGL2 shaders use high-precision ints; a second self-test
(`tests/test_post.c`, run by `build.sh test`) checks the post looks, cascades and softness.

## 0.5.4 — 2 Nov 2026

**Play sessions** (`arc_app.sessions = true`): every real play (desktop, not headless or scripted runs) is recorded
in `sessions/<date-time>/` where the game runs:
- `input.rec` replays the session exactly (`GAME --replay sessions/<id>/input.rec`), even after a crash (it is
  flushed as it goes);
- `input.rec.saves` holds what `arc_load` returned while recording, so a replay starts from the same saved state
  (settings, profiles, progress) even after the real saves have changed. Replays never write saves. `--record`
  recordings get this too;
- `events.jsonl`: the game's own log, one JSON line per `arc_event("name", "\"field\":%d", ...)` with the tick and
  time (also printed as `ARC event {...}` for agents);
- `log.txt` (the `arc_log` lines) and `summary.json` (time played, frame-time percentiles, the game's final dump);
- F8 (or `arc_bookmark(note)`) flags a moment: a screenshot `mark_N.jpg` and a `bookmark` event, with a short
  on-screen confirmation.
`--session` forces recording, `--no-session` stops it, `--session-dir DIR` moves it. `tools/sessions.py sessions/`
lists sessions, bookmarks (`--marks`, with the command that replays to each), a field's mean across sessions
(`--event duel_end --field won`) or its values in order (`--timeline`).

## 0.5.3 — 1 Nov 2026

Shipping and art tools, from the Babel project's feedback: what Babel did by hand, the next game gets for free.

**Web and release builds** (`tools/new_game.py`): a new game's `build.bat` now has `web` and `release`, like its
`build.sh`. Web builds write `build/web/index.html` (itch.io needs that name). `release` builds Windows and web and
writes `dist/<Title>-windows.zip` (exe + assets) and `dist/<Title>-web.zip` (files at the top level). Older games:
`python tools/new_game.py <game folder> --update-scripts` rewrites both scripts and keeps the old ones as `*.old`.

**Default web page** (`web/shell.html`): the tab shows the game's title (set by the engine from `arc_app.title`);
loading shows a progress bar and no words; Space, Tab, arrows, Page Up/Down, Home, End and Backspace no longer
scroll the page (or the itch.io page around the game), even while loading; clicking the game gives it the keys.

**JPEG screenshots**: `shot FILE.jpg` (and `arc_screenshot`, `shots`) save JPEG at quality 90. A 1920x1080 shot is
about 0.3 MB instead of 2.6 MB. `arc_image_save_jpeg(path, rgba, w, h, quality)` for your own images.

**`camera` command**: `camera EX EY EZ TX TY TZ [FOV]`, `camera orbit YAW PITCH DIST [FOV]` (around the game's own
camera target), `camera off`, and `camera` to print the cameras. It replaces the game's screen camera while drawing
(render targets keep theirs), so screenshot scripts work in any game. Also `arc_set_camera_override`.

**`hud off`** (and `hud on`, `--no-hud`, `arc_set_hud_hidden`): hides all 2D on the screen (HUD, text, UI, FPS
overlay) so screenshots for page art are clean. 2D drawn into render targets is kept.

**emsdk found by itself**: a game's `build.bat web`/`release` uses `emcc` from PATH, else the emsdk in `EMSDK`,
`C:\emsdk` or `%USERPROFILE%\emsdk` (it runs `emsdk_env.bat` for you).

**Ludo models come out at full brightness by default**: `mesh2arcm.py` now ignores a flat grey `baseColorFactor`
(r = g = b < 1) on a textured material and says so. Ludo's older models all have 0.4 and its newer ones 1.0, and its
files can't be told apart from other trimesh exports, so the rule looks at the factor. `--keep-color-factor` applies
it as the glTF standard says; `--ignore-color-factor` ignores any colour factor.

**New tools** (from Babel's scripts, with their paths made into options):
- `tools/recolor_texture.py`: one texture per team/tongue/faction colour from a model's red parts (`--select red`,
  `--strict` to leave orange-brown wood), pale cloth (`pale`) or any hue range (`hue:200-260`). GLB or image in.
- `tools/audio_prep.py sfx|voice|loop IN OUT`: trims silence, evens out loudness (measured after trimming), limits
  peaks, adds tiny fades; loops are only levelled. Needs ffmpeg.
- `tools/itch_art.py`: itch.io cover (630x500 and 2x) and banner (1920x800, 960x400) cropped from your pictures, with
  the title on a plaque (your nine-sliced panel image and font, or a drawn parchment box).

**No Visual Studio warnings from ARC's own files**: 120 implicit int-to-float conversions are now explicit casts
(the results are identical: same pictures, same replays), and the random generator's rotate no longer applies minus
to an unsigned number (MSVC warning C4146 at `arc_core.c` line 84).

## 0.5.2 — 1 Nov 2026

Fix: tilt-shift made the blurred parts of the picture about 4 times too bright, in every renderer (reported by
Babel). The blur chain adds its 4 levels together, and the composite now divides by 4, as bloom already did. The
self-test now runs tilt-shift and checks that a fully blurred area keeps its brightness.

`tools/mesh2arcm.py --ignore-color-factor`: for textured materials, ignore the glTF `baseColorFactor` colour (its
alpha still applies). The converter follows the glTF standard and multiplies the texture by that factor, but some
model generators (Ludo, for one) export a dark factor alongside the texture, so their models came out too dark.
Suggested by Babel.

FPS overlay: it now shows the 1% low frame rate, the worst frame and the frame-time percentiles (50th, 95th, 99th)
of the last 10 seconds, so short stutters show up. The graph grows to fit spikes (lines at 60, 30, 20 fps... and a
white line at the 99th percentile). The first 5 frames after start-up are left out. The same figures are available
from `arc_get_frame_times()`, the `stats` command (an `ARC frames` line) and the `stats` section of dumps
(`frame_p50_ms`, `frame_p95_ms`, `frame_p99_ms`, `frame_max_ms`, `low1_fps`).

## 0.5.1 — 1 Nov 2026

Nine requests from the Babel project. Everything that draws works in all four renderers, checked with one feature
scene (under 0.6% of pixels differ between software, OpenGL, WebGL and Direct3D). Games written for 0.5.0 build and
behave the same.

**Billboards** (`src/arc_bill.c`): `arc_draw_billboard(_ex)` draws a camera-facing picture in the 3D world, and
`arc_draw_billboard_text(_font)` draws text, optionally on a speech-bubble box. Both are depth tested, so a tower in
front hides a speech bubble behind it. Flags: `ARC_BB_PIXELS` (same size on screen at any distance), `ARC_BB_BOTTOM`
(anchored at the bottom middle), `ARC_BB_UPRIGHT` (turns only around the vertical), `ARC_BB_ADDITIVE`. Each different
text becomes a small cached texture (128 at a time).

**Tilt-shift**: `arc_post.tilt_shift`, `tilt_focus`, `tilt_width`. The picture stays sharp in a horizontal band and
blurs above and below it, for a miniature look. It uses its own blur chain, so it works with or without bloom.

**Mesh builder** (`src/arc_meshb.c`): `arc_mb_begin`, then `arc_mb_tri/quad/box/lathe/extrude` with colours and a
transform stack, then `arc_mb_finish(b, smooth_degrees, flags)`. Winding is fixed automatically (and `ARC_MB_OUTWARD`
turns every face away from the centre); normals are flat, or smoothed across edges below the given angle.

**Sky gradient**: `arc_set_sky(top, horizon)` / `arc_set_sky_ex(top, horizon, below)` / `arc_sky_off()`. The screen's
background follows the view direction. Use the fog colour as the horizon and distant things fade into the sky.

**UI**: `arc_ui_button_ex(label, enabled)` and `arc_ui_enabled(false)` draw widgets faded and ignore clicks ("can't
afford"). Text that doesn't fit a widget is shrunk to 60%, then cut short with "...".

**Sound buses**: every sound plays on a bus (`ARC_BUS_SFX`, `MUSIC`, `UI`, `VOICE`), each with its own volume:
`arc_set_bus_volume`, `arc_sound_set_bus`, `arc_play_bus`, `arc_stream_set_bus`. `arc_audio_save_settings` /
`arc_audio_load_settings` keep them, and `arc_ui_sound_settings()` is a ready-made settings panel.

**Text helpers**: `arc_draw_text_ex(x, y, scale, rgb, flags, text)` with `ARC_TEXT_CENTER/RIGHT/MIDDLE/BOTTOM` and
`ARC_TEXT_SHADOW/OUTLINE`; `arc_font_draw_aligned`; `arc_text_height`; `arc_text_fit_scale`.

**Balance sweeps**: `tools/sweep.py GAME --seeds 1-50 --frames 6000 --field game.wins` runs the game headless over
many seeds in parallel and prints one row per seed, then median, min, max and mean. `--set` passes tunables,
`--csv` saves the table.

**Matrix helpers**: `arc_m4_rotate(axis, angle)`, `arc_m4_trs(t, q, s)`, `arc_m4_shear`, `arc_m4_mul_dir`,
`arc_m4_chain(n, ...)`, `arc_quat_rotate`, `arc_quat_from_to`.

Also: a mesh that uses a render target as its texture is no longer upside down in OpenGL and WebGL (it now matches
Direct3D and the software renderer; a game that flipped its UVs to make up for it should stop doing so).

## 0.5.0 — 1 Nov 2026

Nine additions, each in all four renderers where it draws (software, OpenGL 3.3, WebGL2, Direct3D 11) and compared
across them with one feature scene (under 1.3% of pixels differ between any two). Games written for 0.4 build and
behave the same: Droids, Moonbase Raid and Evolution give the same dumps and screenshots.

**Particles** (`src/arc_fx.c`): describe an effect once (`arc_fx`: life, speed, spread, gravity, drag, size and colour
over life, fade, glow, additive, velocity stretch for sparks, spin, floor bounce, texture) and fire `arc_fx_burst` or
attach `arc_emitter`s that follow moving things smoothly. Simulated in tick with their own random stream (replays stay
exact, `arc_rand` untouched); `arc_draw_particles()` draws them as unlit instanced quads in the see-through pass.

**Shadows**: `arc_set_shadows(center, radius, resolution)`, `arc_set_shadow_strength`, `arc_mesh_set_cast_shadow`.
One directional shadow map around a point (snapped to texels, so no shimmer as it follows the camera), soft 3x3
filtered edges, normal-offset bias, cut-out textures cast cut-out shadows, skinned meshes cast too.

**Post-processing**: `arc_set_post` with bloom (bright pass, 5-level down/up chain), exposure, ACES tone curve,
desaturate, contrast and vignette. The screen's 3D renders in HDR (16-bit float; multisampled with MSAA); the
screen's 2D is drawn afterwards, untouched. Glowing particles and emissive meshes above 1.0 bloom.

**Collision** (`src/arc_collide.c`): `arc_ray_sphere/box/triangle/mesh`; `arc_cworld` collision worlds (meshes, boxes,
triangles in a deterministic BVH) with raycasts, sphere overlap and push-out; `arc_character_move`, a capsule
controller with gravity, slopes without sliding, step climbing, wall sliding and ground snapping.

**Positional audio**: `arc_set_listener`, `arc_play_3d(_ex)`, `arc_voice_set_position/range` (distance falloff,
equal-power panning, a little quieter behind), `arc_voice_set_lowpass`, `arc_set_master_lowpass`,
`arc_set_reverb` (Freeverb-style) with per-voice sends. Music and streams stay dry.

**UI** (`src/arc_ui.c`): immediate-mode widgets called from tick: panels (draggable), columns, label, button, toggle,
slider, int slider, select, list, text field, progress, separator; keyboard and gamepad focus navigation; themes and
TTF fonts. `arc_ui_inspector` shows every `arc_var` as a slider (` with `--dev` or `arc_app.dev_keys`). Agents: `ui` and `ui_click LABEL`.

**Agent tooling**: `gif` (ARC's own GIF encoder, median-cut palettes), `shots` (PNG sequences), `compare` (screenshot
regression with a diff image). `arc_app.save_state/load_state` (with `arc_writer`/`arc_reader` and pool helpers)
enable `seek`/`rewind` backwards (snapshots every 60 ticks, which also hold particles, emitters and UI focus;
re-simulated silently from the input history),
`state_save`/`state_load` and `state_check`. SWARM implements them.

**Smaller downloads**: `.arcm` version 3 (16-byte quantised vertices, about 40% smaller; written by default by
`mesh2arcm.py`, `--v2` for the old layout). `.arcpak` packs (`tools/arcpak.py`, zlib) that every loader reads first;
`assets.arcpak` mounts itself. Evolution's assets: 8.0 MB -> 4.2 MB.

**Hot reload**: `--hot` (or `arc_app.hot_reload`) reloads textures, meshes, animations and sounds when their files
change, keeping their handles; `reload` does it on demand. Code: `./build.sh hot game.c` / `build.bat hot game.c`
build the engine as a host (`arc_host`) and the game as a DLL / shared object that reloads when rebuilt;
`arc_persist(name, size)` memory survives, and `arc_app.reloaded` runs after each reload. `samples/hot`.

**FPS overlay**: `arc_show_fps(true)`, `--fps`, the `fps` command or F3 with `--dev`: frame rate, frame/CPU/tick
times, draw calls, triangles and a 120-frame graph (green 60+, amber 30+, red below).

**Also**: `arc_file_exists`; `ARC_API` on every engine function (exported by hot-reload hosts); `build.bat test`
matches `build.sh test` again. Builds use `-ffp-contract=off` (no fused multiply-adds, so the same maths on
x86, ARM and WebAssembly). Packs, `.arcm` v3 and state files are validated against damaged or hostile data
(fuzzed under ASan). Self-test: 1238 checks (also clean under ASan/UBSan).

## 0.4.0 — 31 Oct 2026

Driven by Evolution's art feedback (textured Ludo models, a rigged player, water, fog). Every feature works in all
four renderers (software, OpenGL 3.3, WebGL2, Direct3D 11) and they render the same test scene alike.

**Textured meshes**

- `arc_vertex` gains `u, v` (36 bytes). Meshes take one texture: `arc_mesh_set_texture`; `.arcm` files carry their
  own. Lighting is per pixel now. All-zero normals are computed for you (smooth).
- `arc_texture_create_ex` / `arc_texture_load_ex` with `ARC_TEX_SMOOTH`, `ARC_TEX_REPEAT`, `ARC_TEX_MIPMAPS`.
- Baseline JPEG decoding (`src/arc_jpeg.c`, ARC's own) for textures and `arc_image_load`.
- `.arcm` version 2: UVs, embedded texture, skin weights, 16-bit indices. Version 1 and `.axm` still load.
- `tools/mesh2arcm.py` rewritten: built-in glTF/GLB reader (textures, atlases for several materials, vertex
  colours, skins, animations), `--footprint/--height/--size`, `--texture-size`, `--batch`.
- `arc_mesh_update` changes a mesh's vertices in place (same count).

**Skeletal animation**

- `.arca` files (skeleton plus clips), written by `mesh2arcm.py --anim`. `arc_anim_load`, `arc_anim_find`,
  `arc_anim_pose` blends any number of weighted layers; `arc_pose_joint` gives a joint's matrix (to hang a weapon on a
  hand). `arc_draw_mesh_posed` draws a skinned mesh in that pose: skinned on the GPU, still batched.

**See-through meshes**: `arc_draw_mesh_alpha`, `arc_draw_mesh_additive`, and `arc_draw_mesh_styled` (tint,
recolour, emissive, whiten, transparency, pose in one struct). Sorted back to front after the solid geometry;
texture and vertex alpha count.

**Look**: `arc_set_fog_exp` (exponential fog), `arc_set_rim` (rim light), `arc_app.msaa` / `--msaa N`
(multisampling), `arc_app.hidpi` with `arc_dpi_scale()` for sharp web canvases on high-DPI screens.

**Audio**: `arc_play` returns an `arc_voice`; `arc_play_ex` adds pitch and looping; voices can be stopped, moved and
repitched. `arc_stream_*` queues PCM the game generates. `arc_sfx` gains vibrato.

**Fixes and tools**

- `shot` draws and saves immediately, so it captures the state the script just stepped to.
- A built-in command name with an argument that isn't a key (`release` in a game) reaches the game's `command()`.
- `arc_camera_ray` / `arc_camera_to_screen` / `arc_camera_view_proj` take a camera, so picking works in `tick`
  and headless.
- `tools/new_game.py` writes the MSVC `build.bat` tested with Evolution.

**Upgrading**: code that fills `arc_vertex` with positional initialisers still compiles (u, v default to 0);
`arc_sfx` positional initialisers need the two vibrato fields or designated initialisers. Self-test: 1182 checks.

## 0.3.1 — 31 Oct 2026

**MP3**: ARC decodes MP3 itself now (`src/arc_mp3.c`, written from ISO/IEC 11172-3 and 13818-3; no third-party code).
`arc_sound_load` and `arc_music_load` take `.mp3` files: sounds decode whole, music streams a frame at a time.

- MPEG-1, 2 and 2.5 Layer III; mono and stereo, mid/side and intensity stereo; long, short and mixed blocks; CBR,
  VBR and free format; streams that switch between mono and stereo; ID3v2 tags skipped.
- Gapless: the Xing/Info + LAME tag's encoder delay and padding are trimmed exactly as FFmpeg trims them, so the
  length is exact and looping music has no gap.
- Checked against all 13 ISO/IEC 11172-4 Layer III conformance streams (full accuracy: no sample off by more
  than 1) and against FFmpeg on 44 files (same length, 92-115 dB). Robust against damaged files (fuzzed under
  AddressSanitizer). About 200x real time.
- The standard's tables are generated by `tools/mp3_tables_gen.py` into `src/arc_mp3_tables.h`.
- Self-test: 1142 checks, including an embedded MP3 decoded, streamed and looped.

**Fix**: `arc_app_dir()` ends in `/` on Windows too, as documented.

## 0.3.0 — 31 Oct 2026

Added to move Moonbase Raid off raylib, and useful to any UI-heavy game. Checked by putting Moonbase Raid's whole
front end on ARC: 42 screens compared with the raylib build pixel by pixel.

**Render targets, clipping, blending** (all four renderers: software, OpenGL 3.3, WebGL2, Direct3D 11)

- `arc_target_create`, `arc_target_begin(target, clear, argb)` / `arc_target_end`: draw 2D and 3D into a texture,
  then draw that texture. Targets nest; each pass keeps the camera and lights set while it was current.
  `arc_target_width/height` give the size being drawn into.
- `arc_set_clip` / `arc_clear_clip`: scissor rectangle for 2D drawing.
- `arc_set_blend`: `ARC_BLEND_ALPHA` (source-over, alpha kept), `ADD`, `MULTIPLY`, `NONE`.
- `arc_draw_triangles2d`: textured, vertex-coloured 2D triangles. `arc_draw_texture_ex`: source rect, flip,
  rotation about an origin (raylib's DrawTexturePro). `arc_texture_set_smooth`, `arc_texture_destroy`.
- Textures destroyed in the middle of a frame are freed once that frame has rendered.
- The software renderer has a proper fill rule now: blended quads no longer double-draw their diagonal.

**Immediate mode** (`arc_app.immediate`): for games whose screens take input while they draw. `tick()` may draw;
every tick's render-target passes run (so cached targets stay right) and the screen shows the latest frame.
`init()` may draw into render targets in every mode (baking art at load).

**Fonts from TTF**: `tools/font_bake.py` bakes `.arcf` bitmap fonts with fontTools; glyph boxes, offsets and
coverage match stb_truetype/raylib exactly (alpha within 1/255). `arc_font_load`, `arc_font_draw(_ex)`,
`arc_font_width`, `arc_font_glyph` (for your own layout), UTF-8 with `arc_utf8_next`.

**Audio files and music**: `arc_sound_load` reads QOA and 16-bit WAV, mono or stereo, at any rate (the mixer
resamples while it plays). `arc_music_*` streams QOA from memory, looping or not. `tools/audio_convert.py` turns
MP3/OGG/WAV into QOA through ffmpeg and `tools/qoa_encode.c`, keeping hissy short effects as WAV.

**Input**: a press and release between two ticks now counts (the key is down for one tick). Gamepads (XInput on
Windows, evdev on Linux, the Gamepad API on the web) as `ARC_PAD_*` keys and `arc_pad_axis`. Touch on the web
(first finger = mouse, `arc_touch_mode`). Typed text (`arc_text_input`), `arc_key_any_pressed` (key rebinding),
17 more keys (punctuation, Insert/Delete/Home/End/Page keys, keypad Enter). All of it is in the recorded input,
so replays and agent runs stay exact. Agent commands: `axis LX 0.5`, `type TEXT`, `touch on|off`, `tap PAD_A`.

**Window and files**: `arc_app.resizable` (+ `min_width/height`; windows are fixed-size by default now),
`arc_window_resized`, `arc_window_set_icon`, `arc_window_toggle_fullscreen`, `arc_app_dir`.
`arc_save` / `arc_load` / `arc_save_remove`: atomic files under the user's data folder (`arc_app.save_folder`), or
localStorage on the web; headless runs use `./arc_saves` or `--save-dir`. `arc_image_load/decode/save_png` for
images on the CPU. `arc_screenshot_after_frame` for a game's own capture options. `arc_app.own_flags` hands flags
such as `--frames` to the game.

**Fixes**: values like the `help` in `--panel help` were taken for flags; negative numbers can be flag values;
large images (a 2048x2048 atlas) no longer overflow the frame arena while loading.

**Recordings**: the input record format is version 2 (gamepad, touch, text); version 1 files are refused with a message.

## 0.2.0 — 31 Oct 2026

Added for the Droids port, and useful to any game.

**Turns and grids** (`arc_turns_*`, `arc_grid_*`)

- Time-unit scheduler with real-time, roguelike and tactical modes.
- Tile grid with line of sight and breadth-first pathfinding (`path_step`, `path_length`).
- Ported from the AXE prototype.

**Meshes**

- `arc_mesh_load` reads AXE `.axm` (AXM2) files directly; `tools/mesh2arcm.py --axm` writes them.
- `arc_mesh_bounds` returns a mesh's bounding box.
- `arc_mesh_set_double_sided`; `.axm` files load double-sided.

**Drawing**

- `arc_draw_mesh_tinted`: recolour toward a tint while keeping light and dark detail, plus a whiten amount for hit flashes and glow.
- Mirrored model matrices now render correctly with every mesh draw.
- Immediate geometry for shapes rebuilt every frame: `arc_draw_triangles`, `arc_draw_tri`, `arc_draw_quad3`. It is lit like meshes and drawn double-sided.
- `arc_draw_box`: a solid axis-aligned box.

**Math:** `arc_m4_basis`, `arc_angle_lerp`.

**Fix:** `arc_draw_cube` and `arc_draw_sphere` drew nothing in 0.1.0, because the built-in meshes were created before the renderer was ready.

**Tools:** C++ games built for the web now link with `em++` (`new_game.py` template).

## 0.1.0 — 31 Oct 2026

First release.

**Platforms**

- Windows: Win32 + Direct3D 11.
- Linux: X11 + OpenGL 3.3.
- Web: Emscripten + WebGL2.
- Headless: software renderer.

**Engine**

- Fixed-step deterministic loop.
- Input recording and replay.
- Agent commands (`--cmd`, `--script`, `--stdin`).
- JSON dumps and PNG screenshots.

**Graphics**

- Instanced meshes, lines, and a 2D overlay (rectangles, sprites, built-in font).
- Procedural meshes, `.arcm` loader, PNG and QOI textures.

**Other**

- Synthesised sound effects and a mixer.
- Tunable variables and profiler zones.
- Memory arenas and handle pools.

**Tools**

- `mesh2arcm.py` — converts models to `.arcm`.
- `new_game.py` — scaffolds a new game project.
- `gen_api_docs.py` — regenerates `docs/API.md`.
- `font_gen.py` — regenerates the built-in font.

## This game started from the outdoors template (Snapshot Isle)

- **The island** is one terrain (520 m, 321 samples) made in `make_world()`: `arc_land_heights` gives the land, a few lines add the sheep's
  islet, `arc_land_paint` colours it; then rivers, woods, the shore field, animals, in that order (each looks at the ones before it).
  Another `SEED` is another island; the camp finds itself a place above a southern beach. A river mouth or cliff in a bad place: try the next seed.
- **State:** `Game G` has no pointers; the animals keep theirs in `arc_fauna`. `save_state` / `load_state` copy both. What is made once and never
  changes (land, woods, `trunk[]`) is not saved. The prints in the album are textures: a loaded game shows OK instead of the picture.
- **Walking** (`tick_player`): x and z are tried one after the other, so you slide along what stops you: slopes over about 53 degrees, the
  edge of the map. Deeper than `SWIM` you float (`arc_water_at`), slower and without the camera. Trunks (`arc_flora_tree`) push you out in circles, the tent too. No physics world is needed.
- **How shy they are:** `arc_fauna_scare` with a negative radius: so many times what each kind allows. Creeping 0.3, walking 0.75, running 1.3,
  standing still 0.15. This is the whole stealth game: change it there.
- **The boat** is moved by hand (`tick_boat`: thrust, turn, stops where its bow finds less than 0.55 m of water) and drawn with
  `arc_water_float`, which tilts it by the waves. For a boat that is pushed about, use `arc_physics_float` (samples/sea).
- **Its wake** is `arc_wake` (foam and spray, looks only); `arc_water_splash` for feet, strokes and jumping in.
- **The person** (`draw_you`, person.arcm / .arca): at the wheel, or on foot in the view from behind (V); not in the album's pictures. The clips follow the
  metres walked (`stride`), so the feet keep up; another person: any Mixamo-rigged model with clips of the same eight names.
- **The tent** is open: `tent_stops` leaves its middle free, you stoop inside. Bed, chest and lamp are in isle.arcscene.
- **The camera** (`judge`): the animal nearest the middle counts. Its length against the picture's width gives the stars (over 5% one, 22% two,
  38%, near the middle and calm three); hills and trunks hide it, bushes and grass do not. `take_picture` keeps the best of each kind and asks
  the next `draw()` to render it (`render_pictures`: the scene once more into `darkroom`, printed into `photo[kind]`; one a frame).
- **The album is kept** (`album_save`, `album_load`): stars, times and a JPEG of each picture, by `arc_save`, on the web too. It belongs to its `SEED`:
  another island starts an empty one. "Restart" empties it. Headless keeps none unless `--album` is given; the command `again` is a new start.
- **Time and weather** (`tick_sky`): a day is `day_minutes` (18), nights go four times as fast. The weather turns every 70 to 150 seconds
  (`NEXT[]`), the waves follow its wind. Calls come from real animals near you (`arc_play_3d_ex`): following a howl finds the wolves.
- **View:** on foot first person, V for from behind (never inside the tent; raising the camera goes back to your eyes); at the helm the camera is behind the boat, and goes to the bow as you raise it.
- **The menu** is the fps template's: an option is a field in `Options`, a line in `options_now` and `options_apply`, and a widget; change
  `version` when the struct changes. "Detail distance" scales grass, trees and animals together: turn it down on slow machines.
- **Art:** boat, tent, animals, sounds and music were made with Ludo (assets/manifest.json has what was asked for). Animals of your own:
  `tools/animal_import.py`; put them in `assets/animals` under the same names.
- **Placed by hand** (`placed`, assets/isle.arcscene): the jetty and its lantern. Start with `--dev`, press F2, fly round and put models, plants, lights and shapes
  where you like, CTRL+S. You can walk on what is no more than a step high (`floor_at`) and not through the rest.
- **Not in it:** diving, falling damage, collisions between the boat and animals (they get out of its way).

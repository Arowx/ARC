## This game started from the rts template (Toy Box Battalion)

- **The map:** a 96 x 96 play rug, one flow-grid cell per world unit. `PILES` (ten heaps of toy bricks, 600 each),
  `PROPS` (alphabet blocks, trees, crayons: each blocks a box of `PROP_HALF`) and `START` (where each side's HQ,
  Barracks and Factory go) are the whole description. `new_game()` blocks the flow grid from them; buildings block
  and unblock their footprint as they are placed and destroyed (`block_building`), and every field round them is
  rebuilt by ARC on its own.
- **State:** `Game G` holds fixed pools: units (`Unit G.u[]`, with their `arc_crowd_unit` in `G.cu[]` at the same
  index), buildings, heaps, shells in flight, tracers, the AI and the camera rig. `save_state` copies `G` and then the
  flow grid (`arc_flow_save`), so rewind, seek and the timeline work. Keep `G` pointer-free.
- **Orders:** everything goes through `order_move` / `order_attack` / `order_gather` / `order_build` (the mouse in
  `command_at`, the agent commands and the AI). A group's move shares one flow field (`arc_flow_field(goal, 0.6 *
  sqrt(n))`). Walking to a building aims at its centre: a flow goal inside a blocked footprint means "next to it" (ARC
  0.10.39), so units stop at whichever wall they reach first. Workers take spots round a heap by id (`go_to_pile`) so a queue of them doesn't share one goal and
  all stop when the first arrives (the crowd's group arrival); one that stops short tries another spot.
- **Units** (`UK[]`: cost, hit points, speed, radius, range, sight, damage, cooldown, train time, splash):
  - workers dig 110 ticks for 10 bricks and carry them to the HQ, then go back; empty heaps send them to the nearest
    one with bricks left. They build sites they are sent to (up to three at once speed it up).
  - riflemen shoot hitscan tracers (7 a shot; half against tanks), tanks lob shells that splash (30, falling off to a
    quarter at 1.6 units; kills by splash count for the team).
  - idle armed units pick fights in sight (`acquire`, via `arc_spatial_nearest`); attack-moves (CTRL + right-click,
    `amove`) fight on the way and carry on after. When a unit is hit, idle armed units of its side within 12 units
    turn on the attacker (`call_help`, both sides; shells remember the tank that fired them), and for green `alert`
    sounds the alarm and pings the minimap.
- **Buildings** (`BK[]`): HQ (trains workers; losing it loses the game), Barracks (riflemen), Factory (tanks; needs
  a finished Barracks). Each trains a queue of 5; right-click with a building selected sets its rally point (a heap
  for workers). Buildings rise from the rug while built and char when badly hurt.
- **The AI** (`ai_tick`, every 30 ticks): keeps 7 workers gathering, builds a Barracks and later a Factory at its
  `START` places, trains until it has the next wave plus 4 at home, sends any idle army after intruders near its HQ,
  and from 3:30 attacks your HQ in waves (6 units, then 3 more each time, at least a minute apart). Tune it with
  `ai_income` (its bricks per load, x) and the numbers in `ai_tick`.
- **Controls:** the camera is an `ARC_RIG_RTS` rig (`arc_cam_rig_rts_input`: WASD / arrows by key position, the
  screen edge, the wheel, Q / E). Left drag or click selects (`arc_select_box_ex` / `_pick_ex`), right-click orders,
  the bottom-right panel (`panel_tick`) trains and builds with 1-3 as hotkeys, H selects the HQ, ESC clears. The
  minimap (`arc_draw_minimap`) shows units, buildings, heaps and the view; a click there looks, a right-click orders.
- **Look:** soldiers are skinned, animated meshes (idle / walk blended by speed, dig, build, shoot, death) drawn with
  `recolour = 1` and the team colour, so one green plastic model makes both armies; the rifle is drawn in the
  rifleman's right hand (`mixamorig:RightHand`). Outlines, selection rings, health bars (`arc_draw_bars`), tracers,
  shells on an arc, smoke, dust and brick bursts (`arc_fx`), popups for deposits, a placement ghost.
- **Assets:** made with Ludo (ludo.ai) and imported with `tools/arc_import.py`:

  | Asset | Import options |
  |---|---|
  | worker | `--height 1.5 --anim idle.glb walk.glb dig.glb build.glb death.glb` (rigged mixamo; presets idle_loop_quaternius, walk_loop_quaternius in place, dig_shovel, hammer_craft, death01_quaternius) |
  | rifleman | `--height 1.55 --anim idle.glb walk.glb shoot.glb death.glb` (presets idle_rifle, walk_loop_quaternius, rifle_burst, death01_quaternius) |
  | rifle | `--origin centre --fit-uniform 0.9 0.9 0.9` |
  | tank | `--footprint 2.3` |
  | hq, factory | `--footprint 5.6` |
  | barracks | `--footprint 4.6` |
  | bricks, blocks | `--footprint 2.0` |
  | tree | `--footprint 1.6` |
  | crayon | `--footprint 7.2` |

  All use `--texture-size 512`. The rug is a Ludo tile (`textures/rug.jpg`, its slow brightness changes taken out so
  it doesn't band when repeated, recoloured slate blue so both armies stand out). Sound effects and voice lines are
  Ludo too; the music is Opus. `assets/manifest.json` records every file.
- **Agent commands:** `select all|army|kind K|id N|building K`, `move X Z`, `amove X Z`, `attack_unit N`,
  `attack_building N`, `gather [HEAP]`, `stop`, `train KIND [COUNT] [TEAM]`, `build KIND X Z [TEAM]` (with the
  selected workers), `bricks N [TEAM]`, `spawn KIND COUNT X Z [TEAM]`, `ai on|off`, `ai_wave` (send one now),
  `kill_hq TEAM`, `look_at X Z`, `minimap_click U V`, `restart`. Kinds: worker, rifle, tank, hq, barracks, factory;
  teams: green, tan.
- **Tunables:** `ai_on`, `ai_income`, `game_speed` (unit speed x), `damage` (x).
- **Grow it:** a row in `UK[]` for a new unit (and its model), a row in `BK[]` for a building, fog of war from what
  each side sees (`arc_set_world_mask`), a second resource, upgrades, online play (every order is already one
  function call: send them with `arc_net_command`).
- **Tests:** `tests/acceptance.md` has ten blocks: the start, gathering, training and building, placement rules,
  combat and splash, units helping each other, the AI's waves, winning / losing / playing again, the mouse, panel and minimap, and save, load
  and rewind.

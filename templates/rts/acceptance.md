# Acceptance: rts starter (Toy Box Battalion)

The rules this template promises. Run from the game folder: `python <ARC>/tools/arc_check.py tests/acceptance.md`.
Keep these passing while you change the game, and add a block like this for every feature you add.
Positions are world units on a 96 x 96 rug (one flow-grid cell each). Green's HQ covers x 10..16, z 78..84; tan's
x 80..86, z 12..18. `bricks N [team]`, `spawn KIND COUNT X Z [team]`, `train KIND [COUNT] [team]`, `ai off` and
`kill_hq TEAM` set up scenes; the rules then play out as they would for a player.

## Start

```arc-check
game .
expect game.phase == "play"
expect game.bricks[0] == 150
expect game.green.hq == 1
expect game.green.worker == 4
expect game.tan.hq == 1
expect game.tan.worker == 4
expect game.ai.on == true
expect game.piles[0] == 600
expect frame.meshes[name=hq].on_screen >= 1
expect frame.meshes[name=worker].on_screen >= 4
expect frame.meshes[name=rug].on_screen == 1
expect frame.minimap.dots >= 8
expect frame.texts[*].text contains "BRICKS 150"
```

## Workers carry bricks home

Both sides' workers walk to a heap, dig, and carry 10 bricks at a time to their HQ, then go back for more; when a
heap is empty they move on to the nearest one.

```arc-check
game .
do ai off; step 1800
expect game.deposited[0] >= 150
expect game.deposited[1] >= 150
expect game.bricks[0] >= 300
expect game.green.gathering == 4
expect game.units_inside_blocked == 0
do step 7200
expect game.piles[0] == 0
expect game.deposited[0] >= 1000
expect game.green.gathering == 4
```

## Training and building

The HQ trains workers; workers put up a Barracks (riflemen) and, once that stands, a Factory (tanks). Buildings
rise while built; up to three workers speed it up.

```arc-check
game .
do ai off; bricks 1000; train worker 2; step 400
expect game.green.worker == 5
do step 400
expect game.green.worker == 6
do bricks 1000; select kind worker; build barracks 20 76; step 2
expect game.buildings[2].kind == "barracks"
expect game.buildings[2].done == false
expect game.green.building >= 1
expect game.bricks[0] <= 860
do step 500
expect game.green.barracks == 1
expect game.buildings[2].done == true
do select kind worker; build factory 11 69; train rifle 2; step 900
expect game.green.rifle == 2
expect game.buildings[3].kind == "factory"
do step 400
expect game.green.factory == 1
expect game.buildings[3].done == true
do train tank 1; step 730
expect game.green.tank == 1
```

## Buildings need bricks, a place, and a Barracks first

```arc-check
game .
do ai off; bricks 100; select kind worker; build barracks 20 76; step 2
expect game.buildings[2] missing
expect game.bricks[0] == 100
do bricks 1000; build factory 11 69; step 2
expect game.buildings[2] missing
do build barracks 12 80; step 2
expect game.buildings[2] missing
do build barracks 20 76; step 2
expect game.buildings[2].kind == "barracks"
```

## Riflemen fight, tanks splash

Armed units shoot what comes in range, chase it a little, and come back to an attack-move. Tanks' shells hurt
everything near where they land; rifles do half damage to tanks.

```arc-check
game .
do ai off; spawn rifle 10 40 60; spawn rifle 3 52 50 tan; step 2; select army; amove 52 50; step 900
expect game.tan.rifle == 0
expect game.green.rifle >= 7
expect game.kills[0] >= 3
do spawn rifle 6 46 58 tan; spawn tank 1 40 64; step 2; select kind tank; amove 46 58; step 900
expect game.tan.rifle == 0
expect game.kills[0] >= 9
```

## Units help each other

A tank shelling a group from outside its sight: the riflemen hit turn on it, and the idle ones near them come too.

```arc-check
game .
do ai off; spawn rifle 12 30 60; spawn tank 1 42 60 tan; step 2; select kind tank; attack_unit 4; step 30
expect game.tan.tank == 1
expect count(game.units[order=attack]) >= 6
do step 900
expect game.tan.tank == 0
expect game.green.rifle >= 6
```

## The tan army attacks in waves

The AI gathers, builds a Barracks and later a Factory, trains an army, and from 3:30 sends waves at your HQ (6
units, then 3 more each time; the rest stay home). `ai_wave` sends one now.

```arc-check
game .
do step 7200
expect game.tan.barracks == 1
expect game.tan.rifle >= 6
expect game.ai.wave == 0
do ai_wave; step 60
expect game.ai.wave == 1
expect game.tan.moving >= 1
```

## Winning, losing, playing again

```arc-check
game .
do kill_hq tan; step 2
expect game.phase == "won"
expect frame.texts[*].text contains "VICTORY"
do restart; step 2
expect game.phase == "play"
expect game.tan.hq == 1
do kill_hq green; step 2
expect game.phase == "lost"
expect frame.texts[*].text contains "DEFEAT"
do ui_click Play again; step 2
expect game.phase == "play"
```

## The mouse: select, order, the panel, the minimap

A left drag selects your units in the box; a right-click orders them (here, to walk); the bottom-right panel trains
and builds (H selects the HQ; 1 is its first button). Clicking the minimap moves the camera there.

```arc-check
game .
do ai off; mouse 300 300; press MOUSE_LEFT; step 1; mouse 1000 660; step 1; release MOUSE_LEFT; step 2
expect game.selected >= 4
expect frame.ui[*].label contains "1  Barracks (150)"
do mouse 640 160; tap MOUSE_RIGHT; step 30
expect game.green.moving >= 1
do tap H; step 2
expect game.selected_building == 0
expect frame.ui[*].label contains "1  Worker (50)"
do tap 1; step 2
expect game.buildings[0].queue == 1
do minimap_click 0.9 0.1; step 40
expect game.cam.x > 70
expect game.cam.z < 30
```

## Save, load and rewind

```arc-check
game .
do spawn rifle 10 40 60; spawn rifle 10 52 50 tan; step 2; select army; amove 52 50; step 200; state_check
do step 300; rewind 200; state_check
expect game.phase == "play"
```

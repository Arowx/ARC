# Acceptance: fps starter (Scrap Yard)

The rules this template promises. Run from the game folder: `python <ARC>/tools/arc_check.py tests/acceptance.md`.
Keep these passing while you change the game, and add a block like this for every feature you add.
Positions are world units: MAP cell (x, z) spans x*2 .. x*2+2; the player starts at (19, 19). `look YAW PITCH` is in
degrees (yaw 0 looks along +z, 90 along +x; pitch > 0 looks up), so scripted runs aim exactly.

## Start, look, move

```arc-check
game .
expect game.phase == "play"
expect game.wave == 1
expect game.health == 100
expect game.mag == 12
expect game.reserve == 48
expect game.barrels == 6
expect game.pickups == 4
expect frame.meshes[name=gun].on_screen == 1
expect frame.texts[*].text contains "SCORE 0"
expect frame.texts[*].text contains "12 / 48"
# robots come out of the spawn pads over the first seconds
do step 60
expect game.enemies >= 1
# W walks where you look (5 units a second); look 90 faces +x
do clear; look 0 0; press W; step 30; release W
expect game.z > 21
expect game.z < 22
expect game.x == 19
do look 90 0; press W; step 30; release W
expect game.yaw_deg == 90
expect game.x > 21
# a wall stops you (the yard's edge at x = 38)
do tp 35 19; look 90 0; press W; step 120; release W
expect game.x < 37.7
expect game.x > 37
```

## Head shots, body shots, drones

```arc-check
game .
# a walker 6 m ahead, frozen: a head shot does 50 of its 60, the second kills it (100 + 50 head shot bonus)
do clear; freeze; look 0 0; spawn_at 19 25 walker; fire; step 3
expect game.headshots == 1
expect game.hits == 1
expect game.list[0].hp == 10
do fire; step 3
expect game.kills == 1
expect game.score == 150
expect game.walkers == 0
expect frame.texts[*].text contains "HEADSHOT"
# a body shot does 20
do spawn_at 19 25 walker; look 0 -6; fire; step 3
expect game.list[0].hp == 40
expect game.headshots == 2
# a drone dies to one shot
do clear; spawn_at 19 23 drone; look 0 1.4; fire; step 3
expect game.drones == 0
expect game.kills == 2
expect game.shots == 4
expect game.hits == 4
```

## Ammo and reloading

```arc-check
game .
# (clear ends the wave, which pays 12 reserve ammo: 48 + 12)
do clear; freeze; look 0 0
do fire; step 20; fire; step 20
expect game.mag == 10
expect frame.texts[*].text contains "10 / 60"
# the last shot starts a reload by itself; it takes 80 ticks and fills the magazine from the reserve
do ammo 1 48; fire; step 2
expect game.mag == 0
expect game.reloading == true
expect frame.texts[*].text contains "RELOADING"
do step 85
expect game.mag == 12
expect game.reserve == 36
expect game.reloading == false
# R reloads a part-empty magazine
do ammo 5 10; press R; step 1; release R; step 85
expect game.mag == 12
expect game.reserve == 3
# nothing left: fire clicks
do ammo 0 0; fire; step 2
expect game.shots == 3
expect frame.texts[*].text contains "NO AMMO"
```

## Robots fight back; death and restart

```arc-check
game .
# a walker in sight winds up and fires plasma (12 a hit)
do clear; look 0 0; spawn_at 19 27 walker; step 300
expect game.health < 100
expect game.walkers == 1
# a drone darts in and zaps (10)
do clear; health 100; spawn_at 19 24 drone; step 240
expect game.health <= 90
# the last of your health: down, then game over; R starts again
do health 5; step 300
expect game.phase == "over"
expect game.health == 0
expect frame.texts[*].text contains "SCRAPPED"
do press R; step 2; release R; step 2
expect game.phase == "play"
expect game.health == 100
expect game.wave == 1
expect game.score == 0
```

## Barrels blow up and set each other off; pickups

```arc-check
game .
# the barrel at (13, 17): a walker beside it dies in the blast, a second barrel 2 m away goes too; you are 6 m away
do clear; freeze; spawn_at 14 18.5 walker; barrel 11 17; look -108.4 -9; fire; step 3
expect game.barrels == 6
expect game.kills == 1
do step 20
expect game.barrels == 5
expect game.health == 100
# the health pack at (9, 5): +40 (up to 100); it comes back 15 seconds later
do health 50; tp 9 5; step 2
expect game.health == 90
expect game.pickups == 3
do tp 19 19; step 900
expect game.pickups == 4
# the ammo box at (31, 5): +24 reserve
do ammo 12 10; tp 31 5; step 2
expect game.reserve == 34
```

## Waves; the state saves and loads

```arc-check
game .
do step 120; state_check
expect game.enemies >= 1
# a cleared wave pays 12 reserve ammo, then the next, bigger one comes (3 + 2 x wave robots)
do clear; step 2
expect game.phase == "between"
expect game.reserve == 60
expect frame.texts[*].text contains "WAVE 1 CLEAR"
do step 185
expect game.phase == "play"
expect game.wave == 2
expect game.to_spawn == 7
```

## Mouse look between ticks (0.10.27)

`input.mouse_pending` is what `draw()` adds to the view before the next tick sees it: always 0 headless, so tests and
replays never depend on it. `input.mouse_raw` says the mouse arrives without the system's acceleration (Windows raw
input, the web with unadjustedMovement); headless it is false.

```arc-check
game .
do step 10
expect input.mouse_pending exists
expect input.mouse_raw == false
do mouse 700 360; step 1
expect input.mouse_pending.x == 0
expect input.mouse_pending.y == 0
expect vars_max == 1024
expect frame.cutaway.on == false
expect frame.cutaway.cap == "#292929"
```

## Power-ups change the blaster

```arc-check
game .
do clear; freeze; god; look 0 0; power triple; fire; step 2
# a triple shot fires three, for one round of ammo
expect game.shots == 3
expect game.mag == 11
expect game.power.triple > 890
# blast rounds explode: the walker you didn't aim at is hurt too
do restart; clear; freeze; god; power blast; spawn_at 19 25 walker; spawn_at 20.3 25 walker; look 0 -6; fire; step 3
expect game.list[0].hp < 40
expect game.list[1].hp < 60
# the rail gun goes through a whole line, at three times the damage
do restart; clear; freeze; god; power rail; spawn_at 19 23 walker; spawn_at 19 24.6 walker; spawn_at 19 26.2 walker; look 0 -4; fire; step 3
expect game.kills == 3
expect game.mag == 11
expect game.combo == 3
# 100, then x2, then x3
expect game.score == 600
expect frame.texts[*].text contains "x3"
# rapid fire: more than twice the shots in a second
do restart; clear; freeze; god; look 0 0; power rapid; ammo 12 60; power mag; step 2
expect game.mag_size == 18
expect game.mag == 18
# upgrades add up and last; the timed ones run out (the clock runs only during a wave)
do power damage; power damage; step 1
expect game.shot_damage == 30
do spawn_at 35 35 walker; step 730
expect game.power.rapid == 0
expect game.shot_damage == 30
expect game.mag_size == 18
```

## Drops: every fourth kill, and one from the sky after a wave

```arc-check
game .
do clear; freeze; god; look 0 0
do spawn_at 19 22 walker; spawn_at 19 23.6 walker; spawn_at 19 25.2 walker; spawn_at 19 26.8 walker; power rail; look 0 -4; fire; step 3
expect game.kills == 4
# the wave is over: its upgrade is on the way down, next to what the fourth robot dropped
expect game.drops[*].kind contains "mag"
do step 25
expect frame.texts[*].text contains "SUPPLY DROP"
do step 75; tp 19 23; step 5
expect game.mag_size == 18
expect frame.texts[*].text contains "MAGAZINE +6"
# one you drop yourself: walk into it
do drop blast 25 19; step 60; tp 25 19; step 2
expect game.power.blast > 700
do state_check
expect game.phase exists
```

## Light

```arc-check
game .
# the bounced light is baked from MAP before the first frame, and the lamps fade as real ones do
expect frame.lights[0].light_grid.ready == true
expect frame.lights[0].linear == true
expect frame.lights[kind=spot].falloff == "real"
expect frame.meshes[name=lamp].count >= 8
# the air catches the light; `haze` 0 leaves it out
expect frame.haze.views == 1
do set haze 0; step 2
expect frame.haze missing
```

## Lights out: every fourth wave, and the goggles that go with it

```arc-check
game .
do god; freeze; step 2; wave 3; step 90
expect game.dark == 0
expect frame.post.shaders missing
do wave 4; step 100
expect game.dark == 1
expect frame.lights[kind=spot] missing
expect frame.texts[*].text contains "WAVE 4"
# night vision comes down close by, in sight; walk into it and the picture goes through the shader
expect count(game.drops[*]) == 1
expect game.drops[0].kind == "night"
do tp 19 14; step 60; state_check
expect game.power.night > 0
expect game.goggles == 1
expect frame.post.shaders[0] contains "night"
expect frame.post.shaders_2d == false
# the wave over, the lights come back and the goggles go off
do clear; step 100
expect game.dark == 0
expect game.goggles == 0
expect game.power.night == 0
expect frame.lights[kind=spot].kind == "spot"
```

## Being hurt shows at the edges

```arc-check
game .
do clear; look 0 0; step 2
expect frame.post.shaders missing
do health 20; step 2
expect frame.post.shaders[0] contains "hurt"
do health 100; step 2
expect frame.post.shaders missing
```

## The menu: the game stands still behind it

```arc-check
game .
args --save-dir arc_saves/menu_check
do god; step 60; spawn_at 19 27 walker; step 10; tap ESC; step 5
expect game.menu == "pause"
expect game.captured == false
expect ui[label=Resume].kind == "button"
expect frame.texts[*].text contains "PAUSED"
expect frame.post.shaders[0] contains "pause"
do ui_fit 1280x720 800x450 640x480 2560x1440; step 200
expect game.list[0].state != "aim"
expect game.enemies >= 1
# restarting asks first
do ui_click Restart; step 5
expect game.menu == "pause"
expect ui[*].label contains "Restart: lose this run?"
do ui_click Restart: lose this run?; step 5
expect game.menu == "none"
expect game.enemies == 0
# ESC opens it, ESC closes it; closing it takes the mouse back, and the click on Resume isn't a shot
do tap ESC; step 3; tap ESC; step 3
expect game.menu == "none"
expect game.captured == true
do tap ESC; step 3; ui_click Resume; step 6
expect game.shots == 0
expect game.captured == true
```

## Options are kept for the next run

```arc-check
game .
args --save-dir arc_saves/menu_check
do tap ESC; step 3; ui_click Options; step 5
expect game.menu == "options"
expect count(ui[*]) == 12
do ui_click Defaults; step 5
expect game.options.sens == 100
expect game.options.invert == false
do ui_click Invert up and down; step 5; ui_click Look speed; step 5; ui_click Music volume; step 5; ui_click Dusty air (off is faster); step 5
expect game.options.sens == 160
expect game.options.music == 50
expect vars.sensitivity == 1.6
expect frame.haze missing
```

```arc-check
game .
args --save-dir arc_saves/menu_check
expect game.options.sens == 160
expect game.options.music == 50
expect game.options.invert == true
expect game.options.haze == false
expect vars.sensitivity == 1.6
# inverted: the mouse up looks down
do tap ESC; step 2; tap ESC; step 2; mouse 640 360; step 1; look 0 0; mouse 640 300; step 1
expect game.pitch_deg < 0
do tap ESC; step 3; ui_click Options; step 5; ui_click Defaults; step 5
expect game.options.sens == 100
expect game.options.haze == true
```

## The menu with a gamepad alone

```arc-check
game .
args --save-dir arc_saves/menu_check
do god; pad 0 connect; pad 0 press START; step 2; pad 0 release START; step 4
expect game.menu == "pause"
do pad 0 press DOWN; step 2; pad 0 release DOWN; step 2; pad 0 press A; step 2; pad 0 release A; step 4
expect game.menu == "options"
do pad 0 press B; step 2; pad 0 release B; step 4
expect game.menu == "pause"
do pad 0 press B; step 2; pad 0 release B; step 4
expect game.menu == "none"
expect game.captured == false
```

## Rumble: only for the pad you play with

```arc-check
game .
do clear; freeze; god; pad 0 connect; look 0 0; fire; step 1
expect pads[0].rumble_high == 0
do pad 0 press LB; step 1; pad 0 release LB; step 20; fire; step 1
expect input.pad_in_use == 0
expect pads[0].rumble_high > 0.2
expect pads[0].rumble_low == 0
do step 30
expect pads[0].rumble_high == 0
# a barrel going off nearby shakes the heavy motor
do barrel 19 25; look 0 -10; fire; step 4
expect pads[0].rumble_low > 0.3
do set rumble 0; step 1
expect pads[0].rumble_low == 0
```

## On a phone: the on-screen gamepad

```arc-check
game .
args --size 1600x720
do step 3
expect input.touch_pad == false
do touch_pad on; clear; freeze; god; step 3
expect input.touch_pad == true
# the left thumb walks, the right one looks, FIRE shoots, all at once
do look 0 0; touch down 1 200 520; touch move 1 200 420; touch down 2 1000 300; touch move 2 1090 300; touch down 3 1168 608; step 20
expect pads[0].ly < -0.9
expect game.yaw_deg < -30
expect pads[0].down contains "RT"
expect game.mag < 12
expect input.touches == 0
do touch up 1; touch up 2; touch up 3; step 2
expect pads[0].ly == 0
expect pads[0].down == ""
# a tap on nothing of the pad's is a click as before
do touch down 4 800 40; step 1
expect input.touches == 1
do touch up 4; touch_pad off; step 2
expect input.touch_pad == false
```

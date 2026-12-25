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

## Light

```arc-check
game .
# the bounced light is baked from MAP before the first frame, and the lamps fade as real ones do
expect frame.lights[0].light_grid.ready == true
expect frame.lights[0].linear == true
expect frame.lights[kind=spot].falloff == "real"
expect frame.meshes[name=lamp].count >= 8
```

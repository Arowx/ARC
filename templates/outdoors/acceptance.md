# Snapshot Isle: acceptance checks

Run them with `python3 <ARC>/tools/arc_check.py acceptance.md`.

## The island is there, with all ten kinds on it

```arc-check
game .
expect game.kinds == 10
expect game.animals > 90
expect game.found == 0
expect game.menu == "none"
expect game.boat_depth > 0.8
expect frame.texts[*].text contains "ALBUM 0 / 10"
```

## Walking, creeping, and swimming

```arc-check
game .
do look 60 0; press W; step 60; release W
expect game.x > -11.5
do restart; look 60 0; press CTRL; press W; step 60; release W; release CTRL
expect game.x < -13
expect game.x > -14
# due south is the beach, then the sea: where it gets deep you swim, and no picture is taken there
do look 180 0; press W; step 1800
expect game.swim == true
expect game.ground < -1.3
expect game.y > -1.9
do release W; press C; step 30; tap ENTER; step 2; release C
expect game.pictures == 0
do look 0 0; press W; step 2100; release W
expect game.swim == false
expect game.ground > 0
```

## The boat: in, out to sea, and over the side

```arc-check
game .
do boat_at -27 -178 180; tp -27 -174; step 2; tap E; step 5
expect game.aboard == true
do press W; step 240; release W
expect game.boat_speed > 6
expect game.boat_z < -190
expect game.wake > 15
expect game.spray > 40
do step 5; tap E; step 5
expect game.aboard == false
expect game.swim == true
do tap E; step 5
expect game.aboard == true
# it does not run up the beach
do boat_at -27 -190 0; press W; step 900; release W; step 60
expect game.boat_depth > 0.3
do tap E; step 5
expect game.aboard == false
expect game.ground > -0.9
```

## A picture: who is in it, how good it is

```arc-check
game .
do look 0 85; lens 1 2; step 6; snap; step 2
expect game.pictures == 1
expect game.found == 0
expect game.in_view == ""
do near deer 6; step 6; snap; step 2
expect game.in_view == "DEER"
expect game.found == 1
expect game.album_stars.DEER >= 2
# further away is not better: the good one stays
do near deer 25; lens 1 1; step 2; snap; step 2
expect game.found == 1
expect game.album_stars.DEER >= 2
# a hill in the way
do tp 0 0; step 2
expect game.pictures == 3
```

## All ten: the album is full

```arc-check
game .
do lens 1 3; near deer 7; snap; near sheep 6; snap; near cow 8; snap; near horse 8; snap; near wolf 7; snap
expect game.found == 5
expect game.done == false
do near rabbit 4; snap; near gull 9; snap; near crow 5; snap; near duck 5; snap; near fish 4; snap; step 2
expect game.found == 10
expect game.done == true
expect frame.texts[*].text contains "ALBUM FULL"
do album 1; step 2
expect frame.texts[*].text contains "SHEEP"
```

## Sun, storm and sea

```arc-check
game .
expect game.swell < 0.4
do weather 6 0; step 120
expect game.swell > 0.4
do hour 23.95; step 180
expect game.hour < 1
```

## The menu stops the game

```arc-check
game .
do step 10; tap ESC; step 2
expect game.menu == "pause"
do step 200
expect game.hour < 8.02
do tap ESC; step 3
expect game.menu == "none"
```

## Save, load and rewind

```arc-check
game .
do near deer 9; press W; step 100; release W; near duck 6; step 60; state_check
do rewind 90; state_check
expect game.kinds == 10
```

## Placed by hand: the jetty carries you, its posts stop you

```arc-check
game .
do tp -23.5 -160; look 180 0; press W; step 230; release W; step 5
expect game.z < -172
expect game.y > 0.6
expect game.swim == false
expect game.ground < -0.5
do tp -24.35 -160; press W; step 700; release W
expect game.z > -173.4
do tp -23.5 -176; step 5
expect game.y > 0.6
do tap E; step 5
expect game.aboard == true
```

## The album is still there next time

```arc-check
game .
args --album
do restart; near deer 6; lens 1 2; step 6; snap; step 2
expect game.found == 1
do again; step 2
expect game.found == 1
expect game.pictures == 1
expect game.album_stars.DEER >= 2
expect frame.texts[*].text contains "Welcome back: 1 of 10"
do restart; again; step 2
expect game.found == 0
expect game.pictures == 0
```

## The person, seen from behind; into the tent, but not through its side

```arc-check
game .
do tap V; step 30
expect game.third == true
do tap V; tp -21.3 -160.3; look 17.2 0; press W; step 200; release W
expect game.z > -157
expect game.z < -154
do tp -23.5 -155.5; look 90 0; press W; step 120; release W
expect game.x < -21
```

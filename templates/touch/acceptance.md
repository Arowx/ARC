# Acceptance: touch starter (Pocket Putt)

The rules this template promises. Run from the game folder: `python <ARC>/tools/arc_check.py tests/acceptance.md`.
Keep these passing while you change the game, and add a block like this for every feature you add. The fingers are
`touch down ID X Y`, `touch move ID X Y`, `touch up ID`; `game.buttons` says where the buttons are.

## Buttons and the back key

```arc-check
game .
expect game.phase == "title"
expect frame.texts[*].text contains "PLAY"
# a tap on PLAY begins hole 1
do touch down 1 270 660; step 1; touch up 1; step 1
expect game.phase == "aim"
expect game.hole == 1
# a finger that slides off a button does not press it
do touch down 1 80 50; step 1; touch move 1 300 500; step 1; touch up 1; step 1
expect game.phase == "aim"
expect game.strokes == 0
do touch down 1 80 50; step 1; touch up 1; step 1
expect game.phase == "title"
# the holes: only the first is open at the start
do touch down 1 270 830; step 1; touch up 1; step 1
expect game.phase == "pick"
expect game.open == 1
do touch down 1 430 300; step 1; touch up 1; step 1
expect game.phase == "pick"
# the phone's back button
do press ESC; step 1; release ESC
expect game.phase == "title"
```

## Pull back and let go

```arc-check
game .
do hole 1; step 5; touch down 1 200 500; step 1; touch move 1 200 640; step 1
expect game.aiming == true
expect frame.meshes[name=dot].count > 3
# back to where it began: no shot
do touch move 1 202 503; step 1; touch up 1; step 2
expect game.strokes == 0
expect game.phase == "aim"
# pulled towards you, the ball goes away from you
do touch down 1 200 500; step 1; touch move 1 200 600; step 1; touch up 1; step 5
expect game.phase == "roll"
expect game.strokes == 1
do step 200
expect game.phase == "aim"
expect game.z < 11
expect game.x == 5.5
# the same with a mouse
do mouse 200 500; press MOUSE_LEFT; step 1; mouse 200 620; step 1; release MOUSE_LEFT; step 3
expect game.strokes == 2
```

## Two fingers turn and zoom, and never shoot

```arc-check
game .
do hole 1; step 5; touch down 1 200 500; step 1; touch move 1 200 640; step 1; touch down 2 400 500; step 1
expect game.aiming == false
do touch move 2 480 420; step 1; touch move 2 560 300; step 1
expect game.zoom < 0.9
expect game.view < -5
do touch up 2; step 2; touch move 1 200 800; step 1; touch up 1; step 2
expect game.strokes == 0
expect game.phase == "aim"
```

## The ball: cup, sea, walls, scores that are kept

```arc-check
game .
do hole 1; step 1; putt 0 0.6; step 150
expect game.phase == "sunk"
expect game.strokes == 1
expect game.best == 1
expect game.open == 2
expect frame.texts[*].text contains "HOLE IN ONE!"
# into the sea: one more stroke, and back to where it was
do hole 4; step 1; tp 5.5 8; step 1; putt 90 0.8; step 20
expect game.phase == "splash"
do step 80
expect game.phase == "aim"
expect game.strokes == 2
expect game.x == 5.5
expect game.z == 8
# the jump pad carries it over the gap
do hole 8; step 1; putt 0 0.65; step 40
expect game.y > 0.1
do step 200
expect game.phase == "sunk"
# the last hole, then the card
do hole 9; step 1; putt 318 1; step 500
expect game.phase == "aim"
expect game.strokes == 1
```

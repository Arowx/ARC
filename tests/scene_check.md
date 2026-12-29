# The scene editor (0.10.89)

Things placed by hand in the running game: samples/scene, driven with the mouse and the keys as a person would.

## The scene is loaded and played

```arc-check
game samples/scene/scene.c
do step 20
expect game.coins == 4
expect scene.items == 23
expect scene.open == false
expect scene.dirty == false
do roll 0 1 12; step 200
expect game.got == 1
expect game.above > 2
```

## F2 stops the game; a click selects; dragging carries a thing over the ground

```arc-check
game samples/scene/scene.c
do step 5; tap F2; step 2; scene camera 5 24 6 0 -89.9; mouse 640 360; step 1
expect scene.open == true
expect scene.selected == 0
expect scene.models == 3
do click; step 2
expect scene.selected == 1
expect scene.item.fields.file == "assets/meshes/crate.arcm"
expect scene.item.x == 5
# nothing moved by a click alone
expect scene.undo == 0
do press MOUSE_LEFT; step 1; mouse 640 340; step 1; mouse 640 260; step 1; release MOUSE_LEFT; step 2
expect scene.item.x > 4.8
expect scene.item.x < 5.2
expect scene.item.z > 8.5
expect scene.item.z < 11.5
# it stands on the ground there, higher up the hill
expect scene.item.y > 4.2
expect scene.undo == 1
expect scene.dirty == true
do press CTRL; tap Z; step 2; release CTRL; step 1
expect scene.item.z == 6
expect scene.dirty == false
expect scene.redo == 1
do press CTRL; tap Y; step 2; release CTRL; step 1
expect scene.item.z > 8.5
```

## The handles: along one axis, round, bigger; and exact numbers

```arc-check
game samples/scene/scene.c
# looking north from the south: x runs to the left
do step 5; tap F2; step 2; scene camera 5 4.251 -4 0 0; scene select 5; mouse 560 360; step 1; press MOUSE_LEFT; step 1; mouse 500 330; step 1; mouse 440 330; step 1; release MOUSE_LEFT; step 2
expect scene.item.x > 5.5
expect scene.item.y == 4.251
expect scene.item.z == 6
do press CTRL; tap Z; step 2; release CTRL; tap R; step 1
expect scene.tool == "size"
do mouse 640 360; step 1; press MOUSE_LEFT; step 1; mouse 700 300; step 1; release MOUSE_LEFT; step 2
expect scene.item.size_x > 1.5
do press CTRL; tap Z; step 2; release CTRL; tap RBRACKET; step 2
expect scene.item.yaw == 35
do scene set 5 size 1,2,1; scene set 5 name chest; scene set chest at 1,2,3; scene set chest solid no; step 1
expect scene.item.size_y == 2
expect scene.item.name == "chest"
expect scene.item.z == 3
expect scene.item.fields.solid == "no"
```

## Adding, copying, deleting; the game hears of it

```arc-check
game samples/scene/scene.c
do step 5; tap F2; step 2; scene camera 5 24 -10 0 -89.9; scene place coin; mouse 640 360; step 2; click; step 2
expect scene.items == 24
expect scene.item.kind == "coin"
expect scene.item.fields.worth == "1"
expect game.coins == 5
# held and dragged: a row of them
do press MOUSE_LEFT; step 1; mouse 640 200; step 1; mouse 640 100; step 1; release MOUSE_LEFT; step 2
expect scene.items >= 26
do tap ESCAPE; step 1
expect scene.placing == ""
do scene select 5 6; step 1; press CTRL; tap D; step 2; release CTRL; step 1
expect scene.selected == 2
do tap DELETE; step 2
expect scene.selected == 0
do scene load; step 1
expect scene.items == 23
expect game.coins == 4
```

## Typed values, settings and the game's own font

```arc-check
game samples/scene/scene.c
do step 5; tap F2; step 2; ui_click hour; step 3
expect scene.open == true
do scene set scene hour 21; step 1
expect game.hour == 21
expect scene.dirty == true
do scene select tower; step 2; ui_click x; step 3; type 7.5; step 2; tap ENTER; step 3
expect scene.item.x == 7.5
do tap F2; step 5
expect scene.open == false
expect scene.item.x == 7.5
```

## Flying

```arc-check
game samples/scene/scene.c
do step 5; tap F2; step 2; scene camera 0 20 0 0 0; press MOUSE_RIGHT; step 1; press W; step 60; release W; release MOUSE_RIGHT; step 2
expect scene.eye_z > 9
expect scene.eye_z < 11
do wheel 1; step 2; tap H; step 2; scene select 5; tap B; step 2; tap F2; step 10
expect scene.open == false
expect scene.items == 23
```

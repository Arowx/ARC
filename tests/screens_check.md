# ARC 0.10.58: full-screen shaders on samples/screens

Six looks from text files with a `void screen()`, and a monitor in the scene with one of its own.

## Every look compiles and says it is a screen shader

```arc-check
game samples/screens/screens.c
args --size 320x180
do still; step 2
expect game.shaders_ok == 6
expect frame.post.shaders missing
expect count(frame.shaders[*]) == 8
expect frame.shaders[0].kind == "screen"
expect frame.shaders[7].kind == "mesh"
```

## A look is on, over the HUD or under it; two at once, in order

```arc-check
do look night; step 2
expect count(frame.post.shaders[*]) == 1
expect frame.post.shaders[0] contains "night"
expect frame.post.shaders_2d == false
shot screens_night.png
do both 1; look crt; step 2
expect count(frame.post.shaders[*]) == 2
expect frame.post.shaders[0] contains "night"
expect frame.post.shaders[1] contains "crt"
expect frame.post.shaders_2d == true
```

## Its params can be set while it runs

```arc-check
do look sonar; shader sonar speed 10; step 2
expect frame.shaders[4].params.speed == 10
```

# The microphone and the speech codec (0.10.86)

A pretend microphone hears a tone; it is packed, unpacked and played.

```arc-check
game samples/mic/mic.c
args --audio-sim --voice-mic tone:440
expect mic missing
do step 5; tap M; step 30
expect mic.state == "ready"
expect mic.level > 0.7
expect game.frames == 0
do press SPACE; step 60; release SPACE; step 3
expect game.frames >= 49
expect game.bytes == 80
do step 30
expect game.played > 20
expect game.heard > 0.25
expect game.heard < 0.35
do step 120; tap M; step 2
expect mic missing
```

Without one there is none, and the game goes on.

```arc-check
game samples/mic/mic.c
args --audio-sim
do tap M; step 5
expect mic.state == "none"
```

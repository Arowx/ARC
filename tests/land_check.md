# Landscapes (0.10.79)

```arc-check
game samples/land/land.c
do step 2
expect game.lowest < -0.5
expect game.highest > 40
expect game.plants > 5000
do land 2 5
do step 1
expect game.lowest >= 0
expect game.highest > 60
do land 7 1
do step 1
expect game.highest < 30
do land 5 3
do step 1
expect game.lowest < -2
```

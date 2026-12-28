# Rivers and sea (0.10.82)

```arc-check
game samples/sea/sea.c
do wind 6
do step 200
expect game.streams >= 3
expect game.afloat == 7
expect game.lowest > -0.7
expect game.highest < 1.5
do wind 14
do step 300
expect game.swell > 1
expect game.lowest > -2
do land 2 1
do float 0 0.3
do step 300
expect game.last_y < 25
```

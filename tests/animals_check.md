# Animals (0.10.83)

```arc-check
game samples/animals/animals.c
do step 200
expect game.animals > 30
expect game.simple == 0
expect game.wet == 0
expect game.buried == 0
expect game.scared == 0
do see horse 4 1.5
do scare 60
do step 60
expect game.scared > 4
expect game.fastest > 5
do land 2 1
do step 100
expect game.animals > 80
expect game.wet == 0
do shoot deer
expect game.hits == 1
do step 30
expect game.scared > 3
do land 4 2
do step 200
expect game.flying > 5
expect game.buried == 0
```

# Plants (0.10.78)

```arc-check
game samples/plants/plants.c
do step 2
expect game.plants > 50000
expect game.trees > 300
do land 6
do step 2
expect game.trees == 0
do land 3
do at 0 -30
do step 1
expect game.trees > 300
do look 0 0
do press W
do step 300
do release W
expect game.z > -29
```

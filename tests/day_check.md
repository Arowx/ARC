# Sky and time of day (0.10.76)

```arc-check
game samples/day/day.c
do hour 12
do step 2
expect frame.day.hour == 12
expect frame.day.night == 0
expect frame.day.sun_y > 0.8
do hour 18
do step 2
expect frame.day.night > 0.1
expect frame.day.night < 0.9
do hour 0
do step 2
expect frame.day.night == 1
expect game.night == 1
do hour 23.99
do run 1
do step 60
expect game.hour < 1
expect game.hour > 0.1
```

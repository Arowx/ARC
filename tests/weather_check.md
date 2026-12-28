# Weather (0.10.77)

```arc-check
game samples/day/day.c
do hour 12
do step 2
expect frame.weather missing
do weather 6
do step 120
expect frame.weather.rain > 0.6
expect frame.weather.wet > 0.05
expect frame.weather.drops > 200
expect frame.day.clouds == 1
do weather 7
do strike 100
do step 1
expect frame.weather.flash > 0.5
do weather 8
do ground 0 0.9
do step 60
expect frame.weather.white > 0.9
expect frame.weather.drops > 200
do weather 0
do step 3
expect frame.weather missing
```

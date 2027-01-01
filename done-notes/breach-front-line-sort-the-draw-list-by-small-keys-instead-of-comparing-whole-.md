# Request from Breach Front Line: sort the draw list by small keys instead of comparing whole instance records (large battles, gain 1 of 4)

**Why.** At 40,000 units (2560x1440, Ryzen 7 9800X3D, RX 6800 XT, ARC 0.11.7) a frame takes 12 ms and the processor sets the pace. `gfx.sort` is 4 ms of it, the largest single piece left. A sampling profile puts 22% of the main thread's time in `gfx_end_mode` itself, and 15% in two lines of its merge sort (`arc_gfx.c` 3644 and 3647 in 0.11.7), which fetch two whole `raw_instance` records for every comparison. Nearly all of that is waiting for memory.

**Ask.** Before sorting, pack slot, order, mesh, depth state (and depth or paint for the slots that compare them) into a small key per instance, and sort the keys with the index, for example with a radix sort. Use the full comparison only between equal keys. If a job system comes (gain 3 of 4), passes could also be sorted side by side. Nothing changes for games: same drawing order, ties keep submission order, same batches, pictures identical.

**Expected gain.** An estimate from the profile, not a measurement: up to 2 ms of the 12 ms at 40,000 units. Any game with tens of thousands of instances gains in proportion.

**Game side (ready).** Nothing to change. `bench/run.ps1` in the game measures it (`sort_ms`).

## Acceptance

```arc-check
game samples/demo/demo.c
do step 30; press D; step 20; release D
expect game.score >= 10
```

Pictures of every sample must stay the same pixel for pixel, and `gfx.sort` should fall clearly with 40,000 instances of mixed slots.


## Done in ARC 0.11.8

`sort_specials` (src/arc_gfx.c): slot, order and distance in a 64-bit key, sorted by bytes; painted things by paint, colours, shader, pattern, glow, mesh and "hidden", each in as many bits as it needs in that list (two words when one is too small). The full comparison is left for orders beyond 2^27. Same order as before on 400 random lists and the same frames bit for bit in the benchmark scenes. 60,000 mixed things: 28.5 -> 6.5 ms on the test machine. `gfx.sort` also copies the instances into order; that part is unchanged. Nothing to do in the game.

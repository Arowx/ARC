# Request from Breach Front Line: do not send material constants again when they did not change (large battles, gain 2 of 4)

**Why.** At 40,000 units `d3d_material` takes about 9% of the main thread's time, roughly 1 ms of a 12 ms frame: it fills and maps 832 bytes of constants, and sets textures and samplers, for every batch. Many batches that follow each other use the same material (the same model at another level of detail, or the same mesh in several runs).

**Ask.** Keep the last 832 bytes sent and skip the map when the new ones are equal (better: compare a material's version number, so the block need not be filled either), and skip `PSSetShaderResources` and `PSSetSamplers` calls that would set what is already set. The same for the OpenGL and web versions if it is as simple there. No change in the API or the pictures.

**Expected gain.** An estimate: up to 1 ms at 40,000 units, less in smaller battles. I have not counted how many batches repeat the material before them, so count that first.

**Game side (ready).** Nothing to change.

## Acceptance

```arc-check
game samples/demo/demo.c
do step 30; press D; step 20; release D
expect game.score >= 10
```

Pictures of every sample must stay the same pixel for pixel. A counter in `stats` (material blocks sent and skipped) would make it testable.


## Done in ARC 0.11.9

`arc__same_look` (src/arc_internal.h) compares the settings of a batch and the one before it; when they agree, `d3d_material` / `gl_material` (and the paint, pattern and glow uniforms) are not run at all, so nothing is filled either. A custom shader in between sends again, as its textures use the same places. Counted first, as asked: terrain 60 of 62 batches repeat, plants 41 of 59, animals 56 of 90, Snapshot Isle 29 of 65, FPS 1 of 10. `stats.materials_sent` and `stats.materials_same` show it for Front Line. Nothing to do in the game.

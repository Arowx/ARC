# Request from Tidepunk: water caustics that blur with depth

**Why.** Tidepunk's sea floor now has banks and hollows down to -4.3, and the caustic nets reach all of it (`deep` 7).
Allan asked for the nets to go out of focus with depth: crisp on the sand in the shallows, a soft wide glow on the deep
floor. Today the lines are one fixed sharpness (`cv` to the 8th) at every depth, so the deep floor looks as if the net
were painted on the surface. The game cannot do it itself: the pattern is made in ARC's water shaders.

**Ask.** One field at the end of `arc_water`, and `ARC_HAS_CAUSTIC_BLUR`:

```c
float caustic_blur;   /* 0..1: sharp at the surface, this much softer, wider and dimmer from half of `deep` down (0 = as today) */
```

Also `caustic_blur` in `frame.water`. At 0 every old picture must stay the same.

**Tried.** A patch against 0.10.41, made and tried in a scratch copy (the ARC repository was not touched). It covers the
software, D3D11 and GL renderers; only the software one has been run and looked at, so the two GPU shaders still need
compiling and comparing. It grows `ARC__WATER_N` to 68 (all 64 floats were taken) and does not add the `frame.water` field.

(the patch, applied as it was)

**Game side (ready).** `src/look.c` sets `caustic_blur = look_blur` (var, default 1) and caustics 0.8 inside
`#if ARC_HAS_CAUSTIC_BLUR`, so the look changes as soon as the game is rebuilt against the new ARC.

## Acceptance

```arc-check
exe build/rtsarc_headless
args --set ai=0 --set fog=0 --set look_blur=1
do new_game; step 40; cam 40 84 40; step 3
expect frame.water.caustic_blur == 1
```

## Done in ARC 0.10.42

- Your patch, applied as written, plus `frame.water.caustic_blur`. At 0 the software picture is byte-identical to
  0.10.41; GL matches the software renderer at 0, 0.5 and 1. The D3D11 shader is validated but was not run here.
- `src/look.c` needs no change: `#if ARC_HAS_CAUSTIC_BLUR` turns it on at the next build.
- Your acceptance block needs Tidepunk's own build, so it was not run here; `tests/water_style_check.md` checks the
  field on `samples/water`.

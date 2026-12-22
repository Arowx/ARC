# Request from Tidepunk: broad, tinted toon highlights on arc_water (sunset streaks)

**Why.** The concept sea catches the sunset: wide orange and pink streaks across the wave tops facing the sun. The
`arc_water` sun glint is a physical highlight (`pow(n.h, 240)`), so it shows as pin-points, and it is the light's
colour only.

**Ask.** New optional fields on `arc_water` (0 = today's highlight):

```c
float    glint_size;    /* 0 = today's tight glint; 0..1 widens it into broad streaks (exponent from 240 down to ~8) */
uint32_t glint_rgb;     /* tint of the highlight (0 = the light's colour), e.g. 0xFF9A5A for sunset */
float    glint_amount;  /* strength (0.9 as today) */
int      glint_steps;   /* 0 = smooth; 1..4 = hard toon steps on the highlight edge */
float    sparkle;       /* 0..1 small bright sparkles on wave tops near the glint (0 = off) */
```

Works with bloom (bright streaks bloom as today). All four renderers; `frame.water` gains `glint_size`.

**Game side (ready).** The game's sun sits low in the west; it will set glint_rgb 0xFF9A5A, glint_size 0.6,
glint_steps 2.

## Acceptance

```arc-check
game samples/water/water.c
args --size 640x360
do tide 0.3; wset glint_size 0.6; wset glint_rgb 0xFF9A5A; wset glint_steps 2; step 5
expect frame.water.on_screen == true
expect frame.water.glint_size == 0.6
shot glint.png
```

## Done in ARC 0.10.41

- `glint_size` (exponent 240 down to 8), `glint_rgb`, `glint_amount`, `glint_steps`, `sparkle` as asked.
  `frame.water.glint_size`.
- `glint_rgb` is as bright as the light and is added to the water, so it looks paler than the colour itself: lower
  `glint_amount` (0.5 to 0.6) for a deeper orange.
- Guard with `#if ARC_HAS_WATER_STYLE`. The acceptance block passes in `tests/water_style_check.md`.

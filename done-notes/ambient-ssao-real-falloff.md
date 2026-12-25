# ssao on ambient light only, and real lamp falloff

Fourth and last item of the lighting list (25 Dec 2026). Allan: "yes".

## Done in ARC 0.10.47

`arc_post.ssao_ambient`, `arc_set_real_falloff`. `ARC_HAS_REAL_FALLOFF` (1047), `samples/shading`.

- Opaque pixels store the ambient share of their luminance in the scene buffer's alpha (unused until now, since post always writes 1), so no
  extra texture or pass. One share for the three colour channels: a coloured ambient under a differently coloured lamp darkens evenly.
- Water, lines, particles and see-through things take ssao as before.
- Falloff: (1 - (d/r)^4)^2 / (d^2 + 0.04), flagged by the sign of the light's 1/range^2, so the light data didn't grow.
- Checked: looks L_AOREF..L_FADE against worked-out values (software, OpenGL both depth modes: off by at most 1). Direct3D 11's shader only
  validated with glslang until post-d3d is run on Windows.

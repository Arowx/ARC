# Linear light

Allan, 25 Dec 2026: "How does arc's lighting model stack up with modern game engines and the state of the art?", then yes to starting
with linear lighting.

## Done in ARC 0.10.44

`arc_set_linear_light(true)` in `init()`: light on meshes adds up as real light does. Off by default; off is pixel-identical to 0.10.43
(8 samples and templates compared). `--linear-light` or `linear on|off` tries it on any game. `ARC_HAS_LINEAR_LIGHT` (1044), `samples/linear`.

- Base colours, tints and paint are worked out as before, then converted; the light is summed; the result is converted back before the
  flash, world mask and fog. Rim light, glows and mirror pictures convert as finished colours. ssao, exposure, bloom and the tonemap run
  in linear light. Water, sky, lines, particles and 2D are unchanged.
- Retuning a finished game: exposure 1.2 to 1.35 and contrast 0 (dark ground), shorter point-light ranges, a lower environment intensity
  when dark glossy things look pale.
- Checked: self-test 2996, post and shadow 417 (software) and 436 (OpenGL), full Linux suite. Direct3D 11's shaders only validated with
  glslang: `post-d3d` is their first real run.

Next steps discussed: real reflections (sky image or captured room), baked bounce light, ssao on ambient only and a realistic falloff.

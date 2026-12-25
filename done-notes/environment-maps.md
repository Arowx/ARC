# Real reflections (environment maps)

Second item of the lighting list (25 Dec 2026). Allan: "ok next".

## Done in ARC 0.10.45

`arc_environment_load` (panorama: .hdr, .png, .jpg, .qoi), `arc_environment_from_image`, `arc_environment_capture` (a room drawn by the game),
`arc_set_environment_map` (intensity, ambient, turn, room box), `arc_draw_sky_image`. `ARC_HAS_ENV_MAP` (1045), `samples/reflections`.

- One texture: 6 GGX-blurred octahedral tiles + 1 irradiance tile, 8 bits with a shared scale in alpha (up to 16 x white). Made on the CPU: about
  50 / 130 / 475 ms for size 128 / 256 / 512 here.
- A capture draws six targets, reads them back after the frame (new backend call `tex_read`) and shows from the next frame. Colours above white are
  clipped in a capture (targets are 8-bit); .hdr panoramas keep them.
- Not done: water still reflects the gradient; one map at a time (no blending between rooms); planar mirrors stay separate.
- Checked: self-test, post and shadow looks L_ENVPIC / L_ENVCAP / L_ENVAMB check the colour of every direction (software, OpenGL both depth modes);
  WebGL2 in headless Chromium by eye. Direct3D 11's shaders only validated with glslang, its `tex_read` only compiled.

# CubeMark: GPU-resident instance buffers (#26 option 3)

(Options 1 and 2 were done in 0.10.29: see done-notes/cubemark-many-instances.md.)

## Done in ARC 0.10.30

- As asked: `arc_instances` with `arc_instances_create(models, tints, n)`, `arc_instances_update(b, first, models, tints, n)`, `arc_draw_instances(m, b, first, count, tint)` and `arc_instances_destroy(b)`; plus `arc_instances_count(b)`. `ARC_HAS_GPU_INSTANCES` 1030.
- Storage: each copy is ARC's normal 160-byte instance record, kept on the GPU (D3D11 default vertex buffer, GL / WebGL2 static buffer; the software renderer keeps a CPU copy). 1M copies = 160 MB of GPU memory; up to 1023 buffers. `id 0` from create means no room (an `ARC error` line says how many MB it wanted).
- Drawing: each `arc_draw_instances` call is one batch in the pass's solid list, drawn from that buffer at `first`. No CPU work per copy and no upload per frame. Shadows (sun and lights), mirror passes, fog, world mask, cutaway and post apply as for other solid copies. LODs, draw cells, mesh styles and per-copy culling do not (the GPU still clips what is off screen).
- `tint` multiplies every copy's stored tint on the GPU (0 or 0xFFFFFF = as stored).
- Mirrored copies (negative scale) are fine: ARC counts them per 4,096-copy chunk when they are written, so a draw picks culling without visiting copies; a range that mixes both draws both faces.
- `stats.instances` includes resident copies; `frame` lists the mesh once with `count` and `resident` (no per-copy boxes, so they are not in `on_screen`).
- Checked: against `arc_draw_mesh_instances` with 40,000 cubes in the software renderer, pixel-identical for the whole buffer, two ranges, a part range, mixed and all-mirrored copies after an update, and with sun shadows; the draw tint within 2/255 of tinting on the CPU. GL (Mesa) matches but for 7-26 pixels of equal-depth ties. HLSL and the GLSL ES shader validate with glslang.
- Measured: 1M cubes, game-side draw calls 0.00 ms a frame (bulk: ~30 ms), nothing uploaded per frame.
- Owed: the D3D11 run on Windows (CubeMark at 1M / 2.5M / 5M / 10M), and a WebGL2 run in a browser.
- CubeMark: `arc_instances_create` per texture kind at start (or when the layout changes), `arc_draw_instances(cube, kind, 0, n, 0)` each frame; keep `arc_draw_mesh_instances` as the "CPU-fed" setting. 10M cubes = 1.6 GB of GPU memory in total.

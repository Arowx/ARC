# Request from Breach Front Line: an option to work out ambient shading at half size

**Why.** `ps_ssao` takes 16 samples for every pixel at full size. At 2560x1440 it is the second largest GPU cost after the solid pass.

**Measured** in Breach: Front Line at 2560x1440 on an RX 6800 XT, 1,500 units, GPU timestamp queries, ARC 0.11.2 copied to a scratch folder (nothing in ARC was edited). Base: about 203 fps, 4.8 ms of GPU time. At half width and height the pass went from 0.87 to 0.29 ms: 4.8 to 4.2 ms in all, 203 to about 229 fps. About 0.6% of pixels changed faintly at 1,500 units (more than 2 of 255), and practically none clearly.

**Ask.** A field in `arc_post`, such as `bool ssao_half` (default false, so old pictures stay the same), which renders the ambient shading target at half width and height and scales it up when it is applied. An upscale that follows depth edges would be welcome if it stays cheap. Please say what the other renderers do with the field (the same, or ignore it).

**Risk.** Low: slightly softer shading at edges, only for games that switch it on.

**Game side (ready / to do).** Front Line already uses `ssao`, and will set `.ssao_half = true`.

## Acceptance

In words (GPU only, `tests/test_post.c`, `build.bat post-d3d`): with the field off the picture is the same as before; with it on, corners still darken, odd window sizes work, and there are no light or dark halos around a near object in front of a far one.

**Trial code.** Diff against an instrumented copy of 0.11.2 (line numbers are a little off; `gz_mark` and `--x-...` flags are only for measuring). It proves the gain and is not meant to be merged as it is.

```diff
@@ -567,2 +575,3 @@
     "  int x = (int)i.pos.x, y = (int)i.pos.y;\n"
+    "#ifdef AO_HALF\n  x = x * 2; y = y * 2;\n#endif\n"
     "  float d = dep(x, y);\n"
@@ -574,3 +583,3 @@
     "  float3 N = normalize(cross(ey, ex));\n"
-    "  float ang = BY[(y & 3) * 4 + (x & 3)] * (6.28318531 / 16.0);\n"
+    "  float ang = BY[((int)i.pos.y & 3) * 4 + ((int)i.pos.x & 3)] * (6.28318531 / 16.0);\n"
     "  float3 hlp = abs(N.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);\n"
@@ -865,2 +874,13 @@
 
+static int x_half(void) { static int v = -1; if (v < 0) v = arc_arg_flag("x-halfao"); return v; }
+static int x_lean(void) { static int v = -1; if (v < 0) v = arc_arg_flag("x-lean"); return v; }
+static int x_depth(void) { static int v = -1; if (v < 0) v = arc_arg_flag("x-depth"); return v; }
+static ID3D11PixelShader *ps_lean[4];
+static int lean_kind(const arc__frame_data *f, const arc__pass *P, const arc__mesh_batch *mb, const arc__mesh_rec *M) {
+    if (!x_lean() || mb->shd || mb->paint_tex || mb->pat || mb->glow || mb->ibuf || M->mat2[ARC__MAT2_DMODE] > 0 || M->mat2[ARC__MAT2_BMODE] > 0 || M->mat2[ARC__MAT2_BSCALE] > 0 || M->reflect > 0 || M->cutaway || M->layers_mode == 1) return 0;
+    if (M->has_mat && M->mat[ARC__MAT_HDEPTH] > 0) return 0;
+    if (P->nlights || P->wm[7] > 0.5f || P->mirror) return 0;
+    bool unlit = mb->blend != ARC__MB_OPAQUE; for (int i = 0; i < mb->vis; i++) { const arc__instance *q = &f->instances[mb->first + i]; if (q->fx[0] > 0 || q->fx[2] > 0 || q->fx[3] > 0 || q->extra[3] >= 128) return 0; if (((int)(q->extra[2] + 0.5f) & 1) == 0) unlit = false; }
+    return M->layers_tex ? 2 : unlit ? 3 : 1;
+}
 static bool d3d_init(void) {
@@ -925,3 +945,5 @@
         static const D3D_SHADER_MACRO rz_defs[] = { { "ARC_ZREV", "1" }, { NULL, NULL } };
-        ID3DBlob *b_ao = compile_def(fn, "ps_ssao", "ps_4_0", D.zrev ? rz_defs : NULL), *b_dc = compile(fn, "ps_depthcopy", "ps_4_0"), *b_dm = compile_def(fn, "ps_depthcopy_ms", "ps_4_1", ms_defs);
+        static const D3D_SHADER_MACRO hf_defs[] = { { "ARC_ZREV", "1" }, { "AO_HALF", "1" }, { NULL, NULL } };
+        if (x_lean()) for (int k = 1; k < 4; k++) { static const char *V[4] = { "", "1", "2", "3" }; D3D_SHADER_MACRO df[2] = { { "ARC_LEAN", V[k] }, { NULL, NULL } }; ID3DBlob *b = compile_def(fn, "ps_mesh", "ps_4_0", df); if (b) { ID3D11Device_CreatePixelShader(D.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &ps_lean[k]); REL(b); } else fprintf(stderr, "ARC error lean %d\n", k); }
+        ID3DBlob *b_ao = compile_def(fn, "ps_ssao", "ps_4_0", x_half() ? hf_defs : D.zrev ? rz_defs : NULL), *b_dc = compile(fn, "ps_depthcopy", "ps_4_0"), *b_dm = compile_def(fn, "ps_depthcopy_ms", "ps_4_1", ms_defs);
         if (b_ao && b_dc) {
@@ -1557,3 +1581,3 @@
     }
-    if (D.ps_ssao && (!d3d_rt_make(&PS->depthc, w, h, DXGI_FORMAT_R32_FLOAT) || !d3d_rt_make(&PS->aort, w, h, fmt))) { d3d_rt_free(&PS->depthc); d3d_rt_free(&PS->aort); }
+    if (D.ps_ssao && (!d3d_rt_make(&PS->depthc, w, h, DXGI_FORMAT_R32_FLOAT) || !d3d_rt_make(&PS->aort, x_half() ? (w + 1) / 2 : w, x_half() ? (h + 1) / 2 : h, fmt))) { d3d_rt_free(&PS->depthc); d3d_rt_free(&PS->aort); }
     for (int l = 0; l < ARC__BLOOM_LEVELS; l++) {
@@ -1682,3 +1706,3 @@
     }
-    gz_mark("depthcopy"); if (ssao) { float z[4] = { 0 }; d3d_post_cb(z, z); d3d_fullscreen(PS->aort.rtv, w, h, D.ps_ssao, PS->depthc.srv, NULL); }
+    gz_mark("depthcopy"); if (ssao) { float z[4] = { 0 }; d3d_post_cb(z, z); d3d_fullscreen(PS->aort.rtv, PS->aort.w, PS->aort.h, D.ps_ssao, PS->depthc.srv, NULL); }
     g_post_x[1] = post[ARC__POST_FXAA] > 0 ? 1.0f : taa && P->taa[2] < 1 ? -post[ARC__POST_TAA_SHARP] : 0;
```


## Done in ARC 0.11.5

`arc_post.ssao_half` (`ARC_HAS_SSAO_HALF`), off by default. The same on Direct3D, OpenGL, WebGL and the software renderer; OpenGL ES / WebGL without half-float targets ignores it. The upscale weighs 16 half-size pixels by how far each lies off this pixel's surface (not just by depth, so a floor seen from low down stays smooth). Tests: a near box in front of a far wall (no darker or lighter halo), corners still dark, an odd size (95 x 63), standard and reversed depth. In the game: `.ssao_half = true`.

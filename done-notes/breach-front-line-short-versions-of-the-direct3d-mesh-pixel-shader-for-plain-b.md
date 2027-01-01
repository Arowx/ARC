# Request from Breach Front Line: short versions of the Direct3D mesh pixel shader for plain batches

**Why.** `ps_mesh` draws everything: terrain, units, smoke. Plain batches pay for glow masks, paint patterns, local lights, parallax, wetness, haze and so on even when all are off.

**Measured** in Breach: Front Line at 2560x1440 on an RX 6800 XT, 1,500 units, GPU timestamp queries, ARC 0.11.2 copied to a scratch folder (nothing in ARC was edited). Base: about 203 fps, 4.8 ms of GPU time. With short versions the solid pass went from 2.05 to 0.79 ms and the blended pass from 0.66 to 0.28 ms: 4.8 to 3.3 ms in all, 203 to about 297 fps. This is the largest of the three gains.

**Ask.** Compile a few variants of `ps_mesh` from the same source and pick one per batch in `d3d_draw_batches`: (1) plain opaque, (2) layered terrain, (3) unlit blended particles. Any batch, pass or scene feature that a variant leaves out must fall back to the full shader. No API change. The picture must stay the same, and choosing a variant must not cost noticeable CPU time (the trial scans a batch's instances; flags gathered when batches are built would be cheaper).

**Risk.** A wrong choice silently drops a feature. The trial's conditions are in `lean_kind`, and were checked only with this game. Other ARC games use features this one does not, so each condition needs a test, and those games a picture check. Scene-wide features (wet snow, clip, haze, ramps, environment) need the same care: the trial compiles them out without checking each one.

**Game side (ready / to do).** Nothing to do: it gains by itself.

## Acceptance

In words, as this is GPU only (`tests/test_post.c`, `build.bat post-d3d`): for each feature of `ps_mesh`, draw a scene with the feature on, with variants allowed and with the full shader forced, and compare the two pictures: no visible difference. A plain scene must use the short version (a counter in `stats` would show it).

**Trial code.** Diff against an instrumented copy of 0.11.2 (line numbers are a little off; `gz_mark` and `--x-...` flags are only for measuring). It proves the gain and is not meant to be merged as it is.

```diff
@@ -217,2 +217,7 @@
     "}\n"
+    "#ifdef ARC_LEAN\n"
+    "static const float4 ZZ = float4(0, 0, 0, 0); static const float4 ZA[18] = { ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ, ZZ };\n"
+    "#define m3 ZZ\n#define m4 ZZ\n#define m5 ZZ\n#define m6 ZZ\n#define m7 ZZ\n#define m8 ZZ\n#define m11 ZZ\n#define pat ZA\n#define glw ZA\n#define em ZA\n#define lg ZA\n#define hz ZA\n#define wxs ZA\n#define nlt ZZ\n#define wm1 ZZ\n#define clipp ZZ\n#define rpar ZZ\n"
+    "#if ARC_LEAN != 2\n#define m10 ZZ\n#endif\n"
+    "#define BR [branch]\n#else\n#define BR\n#endif\n"
     "float fog_f(float d) { float f = 0.0; if (fog.z > 0.0) { if (fog.w > 0.0) { float k = fog.w * d; f = 1.0 - exp(-k * k); } else f = saturate((d - fog.x) * fog.y); } return f; }\n"
@@ -244,2 +249,3 @@
     "float4 ps_mesh(VM i, bool ffc : SV_IsFrontFace) : SV_Target {\n"
+    "#if defined(ARC_LEAN) && ARC_LEAN == 3\n  i.ext.z = 1.0;\n#endif\n"
     "  float ez = floor(i.ext.z + 0.5), ew = floor(i.ext.w + 0.5);\n"   /* 0.9.9 packed flags (see arc__instance.extra) */
@@ -266,3 +272,4 @@
     "  float glow = 0.0;\n"
-    "  if (i.fx0.x > 0.0) { float nz = dissolve_noise(i.op); if (nz < i.fx0.x) discard; if (i.fx0.y > 0.0 && nz < i.fx0.x + i.fx0.y) glow = i.fx1.w * (1.0 - (nz - i.fx0.x) / i.fx0.y); }\n"
+    "#ifdef ARC_LEAN\n  i.fx0.x = 0.0; i.fx0.w = 0.0; i.fx0.z = 0.0; gone = false;\n#endif\n"
+    "  BR if (i.fx0.x > 0.0) { float nz = dissolve_noise(i.op); if (nz < i.fx0.x) discard; if (i.fx0.y > 0.0 && nz < i.fx0.x + i.fx0.y) glow = i.fx1.w * (1.0 - (nz - i.fx0.x) / i.fx0.y); }\n"
     "  if (i.fx0.w > 0.0) return float4(lerp(i.t.rgb, fc.rgb, fog_f(length(i.wp - eye.xyz))), 1.0);\n"   /* outline hull */
@@ -291,3 +298,3 @@
     "  if (m10.w > 0.5) tx = layers_tex.SampleBias(smp2, float3(buv, e_layer), misc.z);\n"   /* 0.9.9 the colour from this draw's layer of the mesh's array */
-    "  if (misc.x > 0.5 && tx.a < 0.5) discard;\n"
+    "#ifndef ARC_LEAN\n  if (misc.x > 0.5 && tx.a < 0.5) discard;\n#endif\n"
     "  float3 c = i.c.rgb * tx.rgb;\n"
@@ -317,3 +324,3 @@
     "  if (e_dark > 0.0) base *= 1.0 - 0.85 * e_dark;\n"   /* 0.9.9 darken and char (as the software renderer) */
-    "  if (e_char > 0.0) { float n1 = dissolve_noise(i.op * 1.7), soot = smoothstep(0.35, 0.7, n1); float n2 = dissolve_noise(i.op * 7.0 + 31.0), sc = 1.0 - smoothstep(0.0, 0.035, abs(n2 - 0.5));\n"
+    "  BR if (e_char > 0.0) { float n1 = dissolve_noise(i.op * 1.7), soot = smoothstep(0.35, 0.7, n1); float n2 = dissolve_noise(i.op * 7.0 + 31.0), sc = 1.0 - smoothstep(0.0, 0.035, abs(n2 - 0.5));\n"
     "    base = base * (1.0 - 0.8 * e_char) * (1.0 - 0.6 * e_char * soot) + float3(0.55, 0.55, 0.55) * sc * e_char * (1.0 - soot); }\n"
@@ -399,2 +406,3 @@
     "}\n"
+    "#ifdef ARC_LEAN\n#undef m3\n#undef m4\n#undef m5\n#undef m6\n#undef m7\n#undef m8\n#undef m10\n#undef m11\n#undef pat\n#undef glw\n#undef em\n#undef lg\n#undef hz\n#undef wxs\n#undef nlt\n#undef wm1\n#undef clipp\n#undef rpar\n#endif\n"
     "struct LI { float3 p : POSITION; float4 c : COLOR; float g : TEXCOORD0; };\n"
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
@@ -1352,3 +1374,3 @@
 static void d3d_draw_batches(const arc__frame_data *f, int first, int count, const arc__pass *P, int pw, int ph) {
-    ID3D11DeviceContext *c = D.ctx; float bf[4] = { 0 }; int state = -1, opaque = -1;
+    ID3D11DeviceContext *c = D.ctx; float bf[4] = { 0 }; int state = -1, opaque = -1, lean = 0;
     for (int b = first; b < first + count; b++) {
@@ -1367,2 +1389,3 @@
         d3d_material(M); d3d_user_use(f, P, mb, false);
+        if (x_lean() && !mb->shd) { int k = lean_kind(f, P, mb, M); if (!ps_lean[k]) k = 0; if (k != lean || D.ush_now) { } ID3D11DeviceContext_PSSetShader(c, k ? ps_lean[k] : D.ps_mesh, NULL, 0); lean = k; }
         if (state != (mb->blend << 4 | mb->depth)) {
@@ -1381,3 +1404,3 @@
     }
-    d3d_user_use(f, P, NULL, false);
+    d3d_user_use(f, P, NULL, false); if (lean) ID3D11DeviceContext_PSSetShader(c, D.ps_mesh, NULL, 0);
     ID3D11DeviceContext_RSSetState(c, D.rs_cull); g_paint.paint_tex = g_paint.tint2 = g_paint.tint3 = 0; g_paint.pat = NULL; g_paint.glow = NULL; g_paint.btint = 0;
```


## Done in ARC 0.11.6

Five versions (`ARC_SHORT` 1 to 5 in the HLSL): solid, terrain layers, unlit see-through, solid with a cut-out texture, lit see-through. `d3d_short` picks one per batch from the constants the shader is given and from flags gathered when batches are made (`arc__mesh_batch.has`), so nothing is scanned. Differences from the trial: cut-out textures keep their test (the trial dropped it), haze on see-through things is kept, and lamps, environment map, light grid and wet ground send lit things to the whole shader. `stats.short_batches` counts them; `--full-shaders` or `full_shaders on` compares. Nothing to do in the game.

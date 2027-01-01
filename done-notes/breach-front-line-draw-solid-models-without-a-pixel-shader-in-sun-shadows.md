# Request from Breach Front Line: draw solid models without a pixel shader in sun shadows

**Why.** The sun's shadow passes always bind `ps_shadow`, which only does the alpha clip and the dissolve. For solid models it does nothing useful and prevents fast depth-only drawing.

**Measured** in Breach: Front Line at 2560x1440 on an RX 6800 XT, 1,500 units, GPU timestamp queries, ARC 0.11.2 copied to a scratch folder (nothing in ARC was edited). Base: about 203 fps, 4.8 ms of GPU time. With no pixel shader for solid models the three cascades went from 0.81 to 0.12 ms: 4.8 to 4.2 ms in all, 203 to about 234 fps.

**Ask.** In the sun's shadow pass, bind no pixel shader when the batch's texture is fully solid (`oc_tex_solid`, or a layered mesh) and none of its instances is dissolving or otherwise discarded by `ps_shadow` (`fx0.x`, `fx0.w`). The same may suit the local lights' shadow pass (not measured). No API change, and the shadows must stay the same.

**Risk.** Low. The trial did NOT check for dissolving instances, so the real version must add that. Cut-out textures must keep `ps_shadow`.

**Game side (ready / to do).** Nothing to do: it gains by itself.

## Acceptance

In words (GPU only, `tests/test_post.c`, `build.bat post-d3d`): shadows of a solid model, a cut-out (alpha) model, a half-dissolved model, and a batch mixing solid and dissolving instances are the same as before the change.

**Trial code.** Diff against an instrumented copy of 0.11.2 (line numbers are a little off; `gz_mark` and `--x-...` flags are only for measuring). It proves the gain and is not meant to be merged as it is.

```diff
@@ -1454,2 +1477,3 @@
         if (mb->shd || D.ush_now) d3d_user_use(f, P, mb, true);   /* 0.10.52 */
+        else if (x_depth()) { bool solid = M->layers_tex || oc_tex_solid(M->texture); ID3D11DeviceContext_PSSetShader(c, solid ? NULL : D.ps_shadow, NULL, 0); }
         ID3D11DeviceContext_DrawIndexedInstanced(c, (UINT)dm->icount, (UINT)mb->count, 0, 0, (UINT)mb->first);
```


## Done in ARC 0.11.5

Sun and lamp shadow maps on Direct3D 11. A batch keeps `ps_shadow` when its texture has holes or any of its instances dissolves or is an outline hull (`arc__mesh_batch.cut`, set when batches are made; `arc__shadow_solid`). Layered meshes count as solid. Picture test: the four cases of the acceptance, under the sun and a lamp, against the same scene with `ps_shadow` forced on every batch: the same pixel for pixel. Nothing to do in the game.

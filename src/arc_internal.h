/* ARC internal interfaces: shared between core, graphics front end, backends and platforms. */
#ifndef ARC_INTERNAL_H
#define ARC_INTERNAL_H
#include "../include/arc.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

/* 0.10.57 what ARC prints also shows in the in-game console (arc_console.c) */
#if defined(__MINGW32__)
__attribute__((format(__gnu_printf__, 1, 2)))
#elif defined(__GNUC__)
__attribute__((format(__printf__, 1, 2)))
#endif
int arc__printf(const char *fmt, ...);
#define printf arc__printf
#if defined(_MSC_VER)
#include <intrin.h>
#define ARC__TLS __declspec(thread)
#define arc__atomic_add(p, v) _InterlockedExchangeAdd((p), (v))   /* the value before */
#define arc__atomic_get(p)    _InterlockedExchangeAdd((p), 0)
#else
#define ARC__TLS _Thread_local
#define arc__atomic_add(p, v) __atomic_fetch_add((p), (v), __ATOMIC_SEQ_CST)
#define arc__atomic_get(p)    __atomic_load_n((p), __ATOMIC_ACQUIRE)
#endif
bool arc__con_key(arc_key k, bool down);         /* true: the console took it */
bool arc__con_char(uint32_t cp);
bool arc__con_wheel(float steps);
bool arc__con_enabled(void);
bool arc__con_hold(void);                        /* open, and the game holds still */
void arc__con_start(bool on);
void arc__con_render(void);
void arc__con_test(const char **in, int *cur, const char **last);
bool arc__net_in_session(void);
void arc__net_ask_ui(void);
extern bool arc__ui_pointer_only;

#define ARC__MAX_MESHES    4096
#define ARC__MAX_TEXTURES  1024
#define ARC__TPOST_MAX     8      /* 0.8.2: render targets that can have their own post effects at once */
#define ARC__PSET_MAX      (ARC__TPOST_MAX + ARC_MAX_VIEWPORTS)   /* 0.10.2 backends' post buffer sets: those targets + viewports */
#define ARC__MAX_INSTANCES (1 << 18)   /* 262,144 mesh draws per frame: the default and the starting room */
#define ARC__MAX_INSTANCES_TOP (1 << 24)   /* 0.10.29 the most arc_app.max_instances can ask for */
#define ARC__MAX_LINES     (1 << 17)
#define ARC__MAX_LTRIS     (1 << 19)   /* 0.10.11 thick-line triangle vertices per frame (allocated at the first thick line) */
#define ARC__MAX_VERTS2D   (1 << 20)   /* 2D triangle vertices per frame */
#define ARC__MAX_PASSES    256
#define ARC__LT_TX 16              /* 0.9.5 tiled lights: tiles across */
#define ARC__LT_TY 9               /* and down */
#define ARC__LT_TILES (ARC__LT_TX * ARC__LT_TY)
#define ARC__LT_CAP 64             /* lights a tile can list */
#define ARC__WX_N 18   /* 0.10.77: vec4s in ARC__WX_SRC */
#define ARC__SWAY_N 10   /* 0.10.78: vec4s in ARC__SWAY_SRC */
#define ARC__DAY_N 9   /* 0.10.76: vec4s in ARC__DAY_SRC */
#define ARC__LT_FLOATS 16          /* floats a light takes */
#define ARC__MAX_FRAME_LIGHTS 256
#define ARC__MAX_SHADOW_LIGHTS 4   /* 0.9.5 lights casting shadows per frame: an atlas of 6 x 4 faces (a point light uses a row, a spot one face) */
#define ARC__MAX_BATCHES   65536         /* 2D batches per frame (a new one at each texture / blend / clip change) */
#define ARC__MAX_IMM       (1 << 19)   /* immediate-geometry vertices per frame */
#define ARC__MAX_BONES     (1 << 16)   /* skinning matrices per frame (3 x vec4 each) */
#define ARC__BONES_PER_ROW 512         /* GPU bone texture: 1536 x 128 RGBA32F texels */

/* ---- frame description handed to a render backend ---------------------- */

typedef struct {            /* 160 bytes, matches the GPU instance layout */
    float model[16];
    float tint[4];          /* r,g,b, emissive */
    float params[4];        /* recolour mix, whiten, multiply (1 = tint multiplies), alpha (1 = opaque) */
    float extra[4];         /* first bone in the frame's bone list, skinned (1/0; 0.10.78: between them a plant's sway, see ARC__SWAY_SRC), unlit, additive fog. 0.9.9 packs more into the
                               last two (whole numbers, exact in floats): extra[2] = unlit (0/1) + 2 darken (0..255) + 512 char
                               (0..255) + 131072 no world mask (0/1) + 262144 stays dry (0/1, 0.10.77); extra[3] = additive fog (0/1) + 2 texture layer (0..63)
                               + 128 share (0.10.80: 0 all pixels, else from * 17 + to: only where the 4 x 4 pattern, 0..15, is from .. to - 1;
                               511 = none: only its shadow) + 65536 depth of a cut-out (0.10.81: quarters of a metre, see arc_cutout.c) */
    float fx[8];            /* 0.6 effects: dissolve, edge width, hologram, outline push (> 0: this is an outline hull);
                               uv scroll offset u, v, edge rgb (r + g*256 + b*65536), edge glow */
    float uvx[4];           /* 0.8.4 UV transform's 2x2 part minus the identity, all zero = none:
                               uv' = ((1 + uvx[0]) u + uvx[1] v, uvx[2] u + (1 + uvx[3]) v) + (fx[4], fx[5]);
                               its offset is folded into fx[4..5] with the scroll */
} arc__instance;
/* dissolve noise (all renderers): h(x,y,z) = x*73856093 ^ y*19349663 ^ z*83492791 (uint32), h ^= h >> 13,
   h *= 0x5bd1e995, h ^= h >> 15; value = (h & 0xFFFFFF) / 16777215 at integer corners, smoothstep-trilinear;
   n(p) = 0.65 v(5 p) + 0.35 v(11 p + 17), p = the model's own (skinned) position. Gone where n < dissolve; edge
   glow (rgb * glow * (1 - (n - dissolve) / width)) where n < dissolve + width.
   hologram: fr = (1 - |N.V|)^2, line = 0.5 + 0.5 sin(60 y - 6 t); rgb = tint (0.6 + 0.8 fr)(0.7 + 0.3 line),
   alpha = hologram * clamp(0.25 + 0.75 fr + 0.3 line), additive. outline: the hull pushed out along normalize(N + normalize(P - model origin)) (world),
   front faces culled, flat colour. */

/* HOLES: pixels of its own missing in shadow maps too (dissolving, an outline hull). ODD (0.11.6): anything else the short mesh shaders
   leave out (a hologram). LIT: not unlit. FADE (0.11.7): a level of detail being exchanged, a cut-out's depth */
enum { ARC__HAS_HOLES = 1, ARC__HAS_ODD = 2, ARC__HAS_LIT = 4, ARC__HAS_FADE = 8 };
enum { ARC__MB_OPAQUE = 0, ARC__MB_ALPHA = 1, ARC__MB_ADD = 2 };
/* 0.6.3: each batch carries its depth state: the compare (ARC__Z_LESS / ALWAYS / GREATER) plus ARC__Z_NOWRITE.
   Backends set blend (blend), depth and the opaque flag (alpha test, alpha out 1: blend == ARC__MB_OPAQUE) per batch.
   Shadow maps take only batches with blend 0 and depth 0. */
enum { ARC__Z_LESS = 0, ARC__Z_ALWAYS = 1, ARC__Z_GREATER = 2, ARC__Z_FUNC = 3, ARC__Z_NOWRITE = 4 };
typedef struct { uint32_t mesh; int first, count; int flip; int blend; int depth;
                 uint32_t paint_tex, tint2, tint3; int pat; int glow; int shd;
                 uint32_t ibuf, btint;
                 int vis;                    /* 0.10.67 the first vis of count can be seen: colour passes draw those, shadows all of them */
                 int has;                    /* 0.11.5 what some of its instances have: ARC__HAS_* */
 } arc__mesh_batch;
/* 0.10.30 ibuf: 0 = the copies are the frame's instances[first .. first + count - 1]; else a GPU-resident buffer
   (arc_instances id) and first / count index into it (the backend's own copy, see arc__backend.ibuf_*); such
   batches are solid (blend 0, depth 0) and sit in the pass's mb range. btint (resident only): each copy's tint is
   multiplied by it: shaders add (rgb - 1) to a "tint - 1" uniform that is 0 everywhere else. flip 2 (resident
   only): the range mixes mirrored and unmirrored copies: both faces drawn (no culling). */   /* 0.10.1 pat: index + 1 in arc__frame_data.pats (0 = none); 0.10.15 glow: index + 1 in .glows */
/* 0.10.15 a glow scheme (arc_mesh_style.emissive_mask): the mask texture and each channel's colour x strength (c[i][3] unused) */
#define ARC__MAX_GLOWS 256
typedef struct { uint32_t tex; float c[3][4]; } arc__glow;
/* 0.10.52 custom shaders (arc_shader.c). A batch's shader is index + 1 in arc__frame_data.shads: which shader and its args */
#define ARC__MAX_SHADERS 64
#define ARC__MAX_SHADS   1024
#define ARC__SH_PARAMS   8
#define ARC__SH_TEXTURES 2     /* they sit where the detail map and its mask do (a mesh with a shader has no detail map): the GL shader has no sampler to spare */
typedef struct { uint32_t shader; float args[4]; } arc__shad;
typedef struct { char name[40]; int type; bool color, set; float def[4], v[4]; } arc__sh_param;   /* type: how many numbers */
typedef struct {
    bool used, ok, has_surface, has_vertex, has_screen, uses_depth, pbr, uses_alpha, tex_in_helper; int blend;   /* pbr: it sets metallic or roughness */
    char name[200], err[480];
    int ver, nparam, ntex; arc__sh_param param[ARC__SH_PARAMS]; char tname[ARC__SH_TEXTURES][40]; uint32_t tex[ARC__SH_TEXTURES];
    void *code; int ncode, pc_surface, pc_vertex; float *regs;                           /* the CPU's program */
    char *t_common, *t_surface, *t_vertex;                                               /* the GPU's text */
} arc__shader_rec;
typedef struct { float uv[2], world[3], local[3], origin[3], vcolor[4], tint[3], normal[3], base[3], emissive[3], metallic, roughness, occlusion, alpha, unlit; } arc__sh_point;
/* 0.10.1 a paint pattern as the shaders take it (see arc_paint_pattern): p[0] kind, 1/scale, width, offset; p[1] cos, sin
   of the angle, cross, armour; p[2] colour, w unused; p[3] noise offset xyz, w: a static mesh is in the part mask.
   jm[j]: joint j's part is in the mask (1) or not (0). */
#define ARC__MAX_PATTERNS 64
typedef struct { float p[4][4]; float jm[128]; } arc__pattern;   /* flip: mirrored instances (wind CW); 0.8.8 paint: arc_mesh_style.paint_mask, tint2, (0.8.9) tint3 (0 = none / blue off) */
typedef struct { float x, y, z; uint32_t color; float gain; } arc__line_vertex;   /* 20 bytes; gain (0.10.11): colour scale, above 1 blooms */
typedef struct { float x, y, u, v; uint32_t color; } arc__vert2d;              /* 20 bytes, color as R,G,B,A bytes */
enum { ARC__BLEND_ALPHA = 0, ARC__BLEND_ADD, ARC__BLEND_MULTIPLY, ARC__BLEND_NONE };
typedef struct {
    uint32_t texture; int first, count;      /* vertices, 3 per triangle */
    int blend; int clip; int cx, cy, cw, ch; /* clip rect in target pixels, top-left origin */
    int plain;                               /* only plain (untextured) triangles so far: it can take any texture */
    float sdf;                               /* 0.10.1: > 0: the texture's alpha is a distance field; screen-pixel distance = (a - 0.5) * sdf */
} arc__batch2d;
/* 0.6.5: untextured 2D triangles (fills, lines, untextured arc_draw_triangles2d) join whatever batch is open; their
   vertices carry u = ARC__UV_PLAIN and the 2D shaders use white instead of the texture there (u < -2048) */
#define ARC__UV_PLAIN (-4096.0f)
/* 0.10.44 linear light (see arc__pass.mamb) */
static inline float arc__to_linear(float x) { return x <= 0 ? 0.0f : x < 1 ? powf(x, 2.2f) : x; }
/* 0.10.47 how a point light fades: d2 = squared distance, ir2 = lights[3]. ir2 > 0: (1 - d2/r2)^2. ir2 < 0 (arc_set_real_falloff):
   (1 - (d2/r2)^2)^2 / (d2 + 0.04), the inverse square of a lamp about 20 cm across, brought to 0 at the range */
static inline float arc__lt_fade(float d2, float ir2) {
    float x = d2 * (ir2 < 0 ? -ir2 : ir2), q; if (x >= 1) return 0;
    q = ir2 < 0 ? 1 - x * x : 1 - x; return ir2 < 0 ? q * q / (d2 + 0.04f) : q * q;
}
static inline float arc__from_linear(float x) { return x <= 0 ? 0.0f : x < 1 ? powf(x, 1.0f / 2.2f) : x; }
/* One render pass: everything drawn into one target between arc_target_begin/end (target 0 = the screen).
   Order inside a pass: meshes, immediate triangles, lines, then 2D. */
enum { ARC__POST_ON, ARC__POST_BLOOM, ARC__POST_THRESHOLD, ARC__POST_RADIUS, ARC__POST_EXPOSURE, ARC__POST_TONEMAP,
       ARC__POST_DESAT, ARC__POST_CONTRAST, ARC__POST_VIGNETTE, ARC__POST_TILT, ARC__POST_TILT_FOCUS, ARC__POST_TILT_WIDTH,
       ARC__POST_SSAO, ARC__POST_SSAO_RADIUS, ARC__POST_FXAA, ARC__POST_LUT, ARC__POST_LUT_N, ARC__POST_LUT_STRENGTH,
       ARC__POST_SCANLINES, ARC__POST_CRT, ARC__POST_PIXELATE, ARC__POST_ABERRATION, ARC__POST_LINEAR /* 0.10.44: the pass's linear light */, ARC__POST_SSAO_AMB /* 0.10.47 */,
       ARC__POST_SH0 /* 0.10.58 full-screen shaders: ids, in order, 0 = none */, ARC__POST_SH2D = ARC__POST_SH0 + ARC_POST_SHADERS /* they cover the 2D too */, ARC__POST_TAA /* 0.10.69 */, ARC__POST_TAA_SHARP, ARC__POST_SSAO_HALF /* 0.11.5 */, ARC__POST_COUNT };
#define ARC__WATER_N 92   /* floats in arc__water_surf.w */
typedef struct { float w[ARC__WATER_N]; uint32_t nmap, fmap, shore; } arc__water_surf;   /* 0.10.40 one water surface (see arc__pass.water) */
typedef struct {
    uint32_t target; int width, height;
    bool clear; float clear_col[4];
    arc_m4 view_proj; arc_v3 eye;
    float light_dir[4], light_col[4], ambient[4], fog_col[4], fog[4], rim[4];   /* fog: start, 1/len, on, exp density; rim: rgb, power */
    /* 0.10.44 linear light (arc_set_linear_light): what the mesh shading uses for the light, ambient (w: 1 = linear light on)
       and environment: the values above, through L when it is on. L(x) = x^2.2 up to 1 and x above, E its inverse
       (x^(1/2.2)). On: for lit surfaces base, the rim and glows (each finished colour) and the mirror picture go through L, the light is
       summed, and E gives the colour back before the flash, mask and fog. So everything drawn into the pass, blending
       and bloom's input stay as they were; post (ARC__POST_LINEAR) does ssao, exposure, bloom's sum and the tonemap
       between L and E. Water, sky, lines, particles and unlit meshes: unchanged. */
    float mlight[4], mamb[4], menv[12];
    /* 0.10.45 environment map (arc_set_environment_map; layout and lookup: arc_env.c): emap = its texture (0 = none), em =
       { on, intensity, ambient 0..1, tile size T }, { cos, sin of its turn, box on, 0 }, { box min, 0 }, { box max, 0 }, { centre, 0 }.
       Shading: a direction d is first turned back: (c x - s z, y, s x + c z). Reflection of a pbr surface (in place of the
       menv gradient): R (with the box on and the point inside it: where the ray leaves the box, from the centre), at
       l = 5 rough^(2/3) between tiles floor(l) and the next, times F0 A + B (the usual fit of the GGX integral), ao and
       the intensity. ambient > 0, every lit mesh: ambient = mix(mamb, tile 6 towards n x intensity, ambient). With linear
       light the looked-up colours go through L. Water and the sky gradient don't use it. */
    uint32_t emap; float em[20];
    /* 0.10.46 light grid (arc_set_light_grid; layout and lookup: arc_lightgrid.c, arc__lg_sample is the reference): lgrid =
       its texture (0 = none), lg = { first probe x, y, z, on }, { 1 / spacing x, y, z, intensity }, { probes x, y, z, probes a
       row }, { texture width, height, reach, smallest spacing }. Every lit mesh: ambient = mix(ambient, light there x
       intensity, amount) (after the environment map's). With linear light the looked-up colour goes through L. */
    uint32_t lgrid; float lg[16];
    /* shadows (directional light): light view-projection, { strength (0 = off), depth bias, normal offset (world), 1 / map size } */
    float shadow_vp[16]; float shadow[4]; int shadow_res;
    /* 0.6: cascades (shadow_n 1 = the classic box above, exactly as before) and softness; a 2x2 atlas of
       shadow_res squares when shadow_n > 1. Per cascade: view-projection, { depth bias, normal offset, atlas x, atlas y } */
    int shadow_n; float shadow_soft; float shadow_cvp[3 * 16]; float shadow_cp[3 * 4];
    /* post-processing: ARC__POST_* (screen passes; 0.8.2: also target passes of a target given arc_target_set_post) */
    float post[ARC__POST_COUNT];
    float ivp[16];   /* screen passes: the inverse view-projection (ssao) */
    /* sky gradient (screen passes that clear): top rgb + on, horizon rgb, below rgb; the inverse view-projection it uses */
    float sky[12]; float sky_ivp[16];
    float wx[ARC__WX_N * 4];         /* 0.10.77 arc_set_wet_snow (ARC__WX_SRC) */
    float wds[ARC__SWAY_N * 4];      /* 0.10.78 the wind on plants (ARC__SWAY_SRC), the same for every pass of a frame */
    float day[ARC__DAY_N * 4 + 1];   /* 0.10.76 arc_set_day: the sky in detail (ARC__DAY_SRC); the last one: 1 = on */
    /* environment for pbr reflections: top rgb + intensity, horizon rgb, below rgb */
    float env[12];
    /* 0.9.5 point and spot lights, tiled: the frame's lights (arc__frame_data.lights, ARC__LT_FLOATS each: position +
       1/range^2, rgb*intensity + cos(inner), spot dir + cos(outer), then { shadow slot or -1, 0, 0, 0 }; points: dir 0,
       cos -0.5 / -1, so the cone term is 1; 0.10.47: 1/range^2 is negative for a light with real falloff, see
       arc__lt_fade) of which this pass sees the first nlights. The screen is split into
       ARC__LT_TX x ARC__LT_TY tiles; a world point p is in tile (tx, ty): c = view_proj * p,
       tx = clamp(floor((c.x / c.w * 0.5 + 0.5) * ARC__LT_TX), 0, ARC__LT_TX - 1), ty the same with c.y (up).
       arc__frame_data.light_tiles[lt_tiles + ty * ARC__LT_TX + tx] = (first << 8) | count: that tile's lights are
       light_index[lt_idx + first .. + count - 1], in rising order (at most ARC__LT_CAP). Every light whose range can
       reach a point in the tile is listed, so summing them in that order gives exactly what summing all the pass's
       lights would (the others add nothing). lt_tiles -1: no lights. */
    int nlights; int lt_tiles, lt_idx, lt_idx_count;
    /* 0.9.5 light shadows: how many of the frame's shadow slots this pass renders and uses (the first lsh_n; 0 =
       none, e.g. mirror passes). A shadowed light's last 4 floats: slot, near, tan of the face's half-angle (a point
       light's 6 faces are 90 degrees plus a margin), 1 / face size. Its face f of slot s sits at (f, s) in the atlas
       (GL texture coordinates: rows from the bottom), seen through frame lsh_vp[(s * 6 + f) * 16]. Points use faces
       +x -x +y -y +z -z, forward F with up (0,1,0) for x and z, (0,0,1) for y; spots one face along dir with up
       (0,1,0), or (1,0,0) when dir is nearly vertical; right R = normalize(cross(F, up)), up' = cross(R, F). */
    int lsh_n;
    /* 0.10.69 temporal anti-aliasing (arc_taa.c): the pass's shift in pixels x, y (up; already in view_proj and ivp), the new picture's share
       (1 = no picture before this one), and 0 = off; taa_m takes this picture's (ndc x, y, depth * 2 - 1, 1) to the last one's clip space */
    float taa[4], taa_m[16], taa_bias;
    float taa_k[144];   /* where something moves by itself: 64 x 36 areas of the picture, from the top left, 16 to a number (bit 0 the leftmost) */
    int sh_cull, sd[3 + ARC__MAX_SHADOW_LIGHTS * 6 + 1];   /* 0.10.68 sh_cull: a shadow view's draws are arc__frame_data.sdraws[sd[v] .. sd[v + 1]); v = the sun's slice, or 3 + slot * 6 + face. 0: all of mb_count */
    float time;   /* seconds (wrapped at 1000): hologram lines */
    /* mesh batches: mb_count drawn before immediate triangles and lines (background layer, solid meshes), then
       tb_count after them (see-through/additive sorted back to front, then the overlay layer) */
    int mb_first, mb_count, tb_count, inst_first, inst_count, imm_first, imm_count, line_first, line_count, b2_first, b2_count;
    /* 0.10.11 thick lines: ltri_count triangle vertices (arc__line_vertex, colour alpha = edge coverage) drawn right after
       the pass's lines: alpha blended, depth tested, no depth write, both faces, colour * gain */
    int ltri_first, ltri_count;
    /* 0.7 soft particles: an instance in the see-through batches has fx[1] < 0 with fx[0] <= 0 (fade distance -fx[1]).
       Then, before those batches, the backend makes the depth drawn so far readable and fades each such pixel's alpha
       by clamp(|S - P| / soft, 0, 1): P = the pixel's world point, S = the depth buffer's point at that pixel through
       ivp (ndc x, y from the pixel centre, z = depth * 2 - 1). See soft_fade in arc_soft.c. */
    int soft;
    /* 0.7.2 reversed-Z (arc_app.depth_mode): zrev 1 = view_proj maps depth to a 0..1 clip range, near 1, far 0 (0 at
       infinity with ARC_DEPTH_REVERSED_INFINITE): clip z / w is the depth buffer value itself (no (z + 1) / 2), so
       GPU backends use a 0..1 clip range (D3D as it is, GL glClipControl ZERO_TO_ONE; without clip control the vertex
       shader writes z * 2 - w), clear depth to 0 and swap LESS and GREATER in every batch's compare (ARC__Z_*).
       ivp then includes the 0..1 step: ivp * (x, y, depth * 2 - 1, 1) still gives the world point, as above. The
       software renderer's depth buffer holds clip z / w (ndc) in both modes: -1..1 standard, 1..0 reversed.
       Shadow maps stay standard (their own matrices, LESS, cleared to 1). view_proj_std: the standard matrix
       (the sky's rays). zrev 0: everything exactly as before. */
    int zrev; arc_m4 view_proj_std;
    /* 0.8.7 planar reflections. mirror 1: a mirror pass (its view_proj includes the reflection, so front faces wind
       the other way: backends swap their front-face winding for the whole pass) and pixels whose world point p has
       dot(clip.xyz, p) + clip.w < 0 are discarded. refl_tex: the mirror pass's target this pass's reflective meshes
       sample at their own pixel (uv = pixel centre / pass size, the target's rows stored like the screen's);
       refl = { strength, deepest mip level, 1 / width, 1 / height }. Per mesh: arc__mesh_rec.reflect. Shading (all
       backends, see shade in arc_soft.c): w = strength * reflect * vertex alpha * (0.6 + 0.4 (1 - N.V)^5);
       lod = min(6 * roughness, deepest) (roughness: pbr materials' metallic-roughness value, else 0; trilinear);
       uv += 0.03 (n.x, n.z) (n.x, -n.z on GL, whose rows run bottom-up); colour = mix(colour, refl, w) before the
       flash and the fog. */
    int mirror; float clip[4]; uint32_t refl_tex; float refl[4];
    /* 0.9.9 world mask (fog of war, arc_set_world_mask): wmask = the texture (0 = off), wm = { origin x, origin z,
       1 / cell, softness, dark r, g, b, on }. Shading (all backends, after lighting, before the fog; not for instances
       with the no-mask flag): g = (p.xz - origin) / cell - 0.5, four texels' red around floor(g) (clamped to the
       texture), weights f = fract(g) shaped by softness s: s < 0.01: step(0.5, f); else smoothstep(0.5 - s/2,
       0.5 + s/2, f); m = bilinear; colour = mix(dark, colour, m).
       Cutaway (arc_set_cutaway): cut = { eye x, y, z, radius, focus x, y, z, keep height, mode, band, cap grey, 0 }.
       For meshes with arc__mesh_rec.cutaway while mode > 0: t = the plan-view (x, z) projection of p onto the
       segment eye -> focus (clamped 0..1), d = plan distance to that point; where d < radius and p.y > keep: mode 1
       discards; mode 2 discards where bayer4(pixel) < clamp((p.y - keep) / band, 0, 1) * clamp((radius - d) /
       (0.25 radius), 0, 1). Those meshes draw both faces; back faces are the cap: grey (unlit), then mask and fog. */
    uint32_t wmask; float wm[8]; float cut[16];   /* (0.10.27: cut[12..14] the cap colour) */
    /* 0.10.2 split-screen: vport = viewport index + 1 when this pass draws into a viewport's own target
       (arc_viewport_begin), else 0. Such a pass is treated exactly like a screen pass of that target's size: a pass
       that clears draws the sky (screen rules), the game's post effects run on it (the target post path), and
       cascades follow its camera. The viewport is copied onto the screen afterwards by a 2D quad (no blend). */
    int vport;
    /* 0.10.37 water (arc_draw_water): water > 0 = draw that many water surfaces after the pass's solid meshes, immediate triangles,
       lines and thick lines, before its see-through meshes: a full-screen pass that reads the depth drawn so far
       (as soft particles do) and blends premultiplied (ONE, ONE_MINUS_SRC_ALPHA) without testing or writing depth.
       Each surface's w, 17 x vec4: { level, deep, clarity, area: 0 none, 1 rectangle, 2 circle }, { x0, z0, x1, z1 }
       or { centre x, z, radius, 0 }, { shallow rgb, foam width },
       { deep rgb, foam amount }, { foam rgb, reflect }, { wave scale, wave speed, wave strength, caustics },
       { normal map on, reflection on, world mask followed, colour bands }, and from 0.10.41 { mid rgb, mid depth (0 none) },
       { glint rgb (r < 0: the light's), strength }, { glint exponent, steps, sparkle, band edge (depth) },
       { wave layer 1 scroll x, z, layer 2 }, { normal map scroll 1, 2 }, { foam noise scroll 1, 2 } (world directions
       per second, before wave_speed), { foam map scale (0 off), threshold, mip levels, foam lines },
       { line spacing, speed, width, shore reach }, { shore x0, z0, 1 / (x1 - x0), 1 / (z1 - z0) },
       { caustic blur (0.10.42), 0, 0, 0 }, 0.10.82 the sea's waves: see arc_sea.c.
       fmap, shore: the foam map and shore field (their red; shore red + green / 256 = distance / reach). nmap: the normal map texture (0 = none). Nothing is
       drawn where another surface of the pass covers this one: the ray crosses that one inside its area and it is
       higher (or as high and later in the list). The world mask: colour = mix(dark, colour, m at H) and the caustics
       x m, before the fog. Shading (all backends,
       see water_px in arc_soft.c, which is the reference): E = eye, D = the pixel's ray; nothing when E.y <= level or
       D.y >= -1e-5; tp = (level - E.y) / D.y, H = E + D tp; nothing outside the area; the scene point S from the depth
       (none where the depth is the clear value); nothing when S is nearer than tp. Then waves, depth colour,
       lighting, reflection (the pass's env gradient, or its refl_tex at the pixel when reflection is on), specular,
       clarity, caustics, foam and fog as written there. */
    /* 0.10.54 haze (arc_set_haze; the maths: ARC__HAZE_SRC below and hz_* in arc_soft.c): haze true: after the pass's solid meshes, triangles,
       lines and water, before its see-through meshes, lay the haze over what is drawn (it reads the depth drawn so far). hz = { density, height,
       1 / falloff (0 = even), distance }, { air's colour, sun }, { ambient light in the air, lamps }, { forward g, steps, noise, noise
       scale }, { how far the noise has drifted x y z (in noise cells), linear light on }, { view depth from the depth buffer: 1 / (a z + b) with
       z = depth x 2 - 1, perspective, scale when it is not }. hz[0] > 0 without `haze`: another pass of the same view does it; see-through
       pixels' alpha is multiplied by hz_veil in every pass of the view. The light's and ambient colours are the shading's (mlight, mamb). */
    bool haze; float hz[24];
    int water; arc__water_surf wsurf[4];   /* water: how many surfaces (0.10.40; ARC_MAX_WATERS) */
} arc__pass;
/* 0.10.54 haze (arc_set_haze), the same text in both GPU languages (HLSL sees vec3 and so on as its own names; HZ_* and the names sh, shc,
   cvp, cp, ivp, ld, mlc come from arc_gl.c / arc_d3d11.c). arc_soft.c's hz_* is the reference. Pass 1, half resolution: hz_march, from the camera
   to what the depth holds (at most `distance`), each pixel starting at one of 16 offsets (a 4 x 4 pattern) inside its first step; gives
   the light scattered toward the camera and what is left of the light behind. Pass 2, hz_join: a square of 4 x 4 of them centred on each full pixel
   averaged (which takes the pattern out again: the parts of pixels at its ends add up to one), those at another depth left out, and laid over the picture premultiplied. */
/* 0.10.69 temporal anti-aliasing, one text for GLSL and HLSL; soft_taa (arc_soft.c) is the reference. Works in texture pixels; TA_S = 1 where
   texture rows go up (GL), -1 where they go down. ta_p: shift x, y in texture pixels, the new picture's share, 0; ta_r: w, h, 1/w, 1/h;
   ta_k: arc__pass.taa_k.
   Colours are joined as they are up to 1; brighter ones count as 2 - 1 / brightest channel, so one bright pixel does not
   sparkle. Compared in YCoCg. */
#define ARC__TAA_BIAS (-0.75f)   /* mesh textures: that much sharper a mip level, as many shifted looks can hold it (arc__pass.taa_bias) */
#define ARC__TAA_SRC \
    "vec3 ta_to(vec3 c) { float m = max(c.r, max(c.g, c.b)); if (m > 1.0) c = c * ((2.0 - 1.0 / m) / m); return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }\n" \
    "vec3 ta_back(vec3 y) { float t = y.x - y.z; vec3 c = max(vec3(t + y.y, y.x + y.z, t - y.y), vec3(0.0, 0.0, 0.0)); float m = max(c.r, max(c.g, c.b)); return m > 1.0 ? c / (max(2.0 - m, 1.0 / 256.0) * m) : c; }\n" \
    "bool ta_mv(ivec2 p) { int x = int(float(p.x) * ta_r.z * 64.0); int y = int(float(TA_S > 0.0 ? int(ta_r.y) - 1 - p.y : p.y) * ta_r.w * 36.0); int i = y * 4 + (x >> 4); return ((int(ta_k[i >> 2][i & 3] + 0.5) >> (x & 15)) & 1) != 0; }\n" \
    "TA_VAR float ta_go;\n"   /* how fast the pixel moves, 0..1 pixel a frame: kept for the next picture (TA_W) */ \
    "vec4 ta_run(ivec2 p) {\n" \
    "  ta_go = 0.0; vec4 mid = TA_C(p); if (ta_p.z >= 1.0) return mid;\n" \
    "  ivec2 last = ivec2(int(ta_r.x) - 1, int(ta_r.y) - 1); float best = TA_D(p); ivec2 bo = ivec2(0, 0);\n" \
    "  vec3 m1 = vec3(0.0, 0.0, 0.0); vec3 m2 = m1; vec3 now = m1; float ws = 0.0; float alo = 1.0; float ahi = 0.0; float an = 0.0;\n" \
    "  TA_LOOP for (int j = -1; j <= 1; j++) TA_LOOP for (int i = -1; i <= 1; i++) {\n" \
    "    ivec2 q = clamp(p + ivec2(i, j), ivec2(0, 0), last); vec4 c = TA_C(q); float d = TA_D(q);\n" \
    "    if (TA_NEARER(d, best)) { best = d; bo = q - p; }\n" \
    "    vec3 y = ta_to(c.rgb); vec2 g = vec2(float(i), float(j)) - ta_p.xy; float w = exp(-3.5 * dot(g, g));\n" \
    "    m1 += y; m2 += y * y; now += y * w; an += c.a * w; ws += w; alo = min(alo, c.a); ahi = max(ahi, c.a);\n" \
    "  }\n" \
    "  now /= ws; an /= ws; m1 /= 9.0; vec3 dv = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0.0, 0.0, 0.0)));\n" \
    "  vec2 uv = (vec2(float(p.x), float(p.y)) + 0.5) * ta_r.zw; vec2 at = uv + vec2(float(bo.x), float(bo.y)) * ta_r.zw;\n" \
    "  vec4 b = TA_MUL(ta_m, vec4(at.x * 2.0 - 1.0, (at.y * 2.0 - 1.0) * TA_S, best * 2.0 - 1.0, 1.0)); if (b.w <= 1e-6) return vec4(ta_back(now), an);\n" \
    "  vec2 was = vec2(b.x / b.w * 0.5 + 0.5, b.y / b.w * 0.5 * TA_S + 0.5); vec2 mv = at - ta_p.xy * ta_r.zw - was; vec2 hu = uv - mv;\n" \
    "  if (hu.x < 0.0 || hu.y < 0.0 || hu.x > 1.0 || hu.y > 1.0) return vec4(ta_back(now), an);\n" \
    "  vec2 sp = hu * ta_r.xy; vec2 t1 = floor(sp - 0.5) + 0.5; vec2 f = sp - t1;\n"   /* Catmull-Rom in five bilinear taps: the picture so far stays sharp as it moves */ \
    "  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)); vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f); vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)); vec2 w3 = f * f * (-0.5 + 0.5 * f);\n" \
    "  vec2 w12 = w1 + w2; vec2 p0 = (t1 - 1.0) * ta_r.zw; vec2 p3 = (t1 + 2.0) * ta_r.zw; vec2 p12 = (t1 + w2 / w12) * ta_r.zw;\n" \
    "  float k0 = w12.x * w0.y; float k1 = w0.x * w12.y; float k2 = w12.x * w12.y; float k3 = w3.x * w12.y; float k4 = w12.x * w3.y;\n" \
    "  vec4 h = (TA_H(vec2(p12.x, p0.y)) * k0 + TA_H(vec2(p0.x, p12.y)) * k1 + TA_H(p12) * k2 + TA_H(vec2(p3.x, p12.y)) * k3 + TA_H(vec2(p12.x, p3.y)) * k4) / (k0 + k1 + k2 + k3 + k4);\n" \
    "  vec3 o = ta_to(max(h.rgb, vec3(0.0, 0.0, 0.0))); bool mo = ta_mv(p); float was_go = TA_W(clamp(ivec2(int(hu.x * ta_r.x), int(hu.y * ta_r.y)), ivec2(0, 0), last));\n" \
    "  if (mo) { vec4 h2 = TA_H(uv); vec3 o2 = ta_to(max(h2.rgb, vec3(0.0, 0.0, 0.0)));\n"   /* what is carried along (a gun in the hand) stays where it was on the screen: the nearer of the two pasts */ \
    "    if (dot(abs(o2 - now), vec3(1.0, 1.0, 1.0)) < dot(abs(o - now), vec3(1.0, 1.0, 1.0))) { o = o2; h.a = h2.a; mv = vec2(0.0, 0.0); } }\n" \
    "  ta_go = clamp(length(mv * ta_r.xy), 0.0, 1.0); float go = max(ta_go, was_go); vec3 e = mo ? dv + 0.01 : dv * mix(3.0, 1.0, go) + mix(0.04, 0.01, go);\n"   /* was_go: what a moving thing has just uncovered is taken strictly too */ \
    "  vec3 v = o - m1; vec3 av = abs(v) / e;\n"   /* held within so many deviations of the colours around it: 3 standing still, 1 moving a pixel or more,
        and a little, so that things thinner than a pixel, which many frames miss, stay; a thing further out
        fades in a few frames instead of going at once, or thin masts would blink. Where something moves by itself (ta_k): strictly, or it would leave trails */ \
    "  float k = max(av.x, max(av.y, av.z)); if (k > 1.0) o = mix(o, m1 + v / k, mo ? 1.0 : mix(0.35, 1.0, go));\n" \
    "  float s = max(ta_p.z, mo ? 0.3 : mix(0.1, 0.4, ta_go)); s = mix(s, 1.0, clamp((k - 1.0) * 0.5, 0.0, 1.0) * (mo ? 1.0 : go)); vec3 r = mix(o, now, s); return vec4(ta_back(r), clamp(mix(clamp(h.a, alo, ahi), an, s), 0.0, 1.0));\n}\n"
/* 0.10.71 parallax mapping (arc_material.height_depth), one text for GLSL and HLSL; px_run (arc_soft.c) is the reference. PX_H(uv, l): the height in the
   normal map's alpha at mip level l. Returns the texture coordinates where the ray from the eye meets the relief, and how much sun gets there. e1, e2, t1, t2:
   the point's and the texture coordinates' changes over a pixel; size: the normal map's; dp: depth in repeats, sh: shadow strength, bias: mip bias */
#define ARC__PX_NEAR 0.15   /* the flattest angle followed: flatter ones would need too many steps */
#define ARC__PX_SRC \
    "vec3 px_run(vec3 n, vec3 wp, vec3 eye, vec3 sun, vec2 uv, vec3 e1, vec3 e2, vec2 t1, vec2 t2, vec2 size, float dp, float sh, float bias) {\n" \
    "  float det = t1.x * t2.y - t2.x * t1.y; vec3 none = vec3(uv.x, uv.y, 1.0); if (abs(det) < 1e-30) return none;\n" \
    "  vec3 Pu = (t2.y * e1 - t1.y * e2) / det; vec3 Pv = (t1.x * e2 - t2.x * e1) / det; float a = dot(Pu, Pu); float b = dot(Pu, Pv); float c = dot(Pv, Pv); float D = a * c - b * b;\n" \
    "  vec3 d = normalize(wp - eye); float dn = -dot(d, n); float fade = clamp(dp / sqrt(abs(det)) - 0.5, 0.0, 1.0); if (D <= 0.0 || dn <= 0.0 || fade <= 0.0) return none;\n" \
    "  float W = dp * fade * sqrt(sqrt(D)); vec3 o = d + n * dn; float x = dot(o, Pu); float y = dot(o, Pv); vec2 go = vec2(c * x - b * y, a * y - b * x) / D * W / max(dn, 0.15);\n" \
    "  float lod = floor(max(0.5 * log2(max(abs(det) * size.x * size.y, 1e-12)) + 0.5 + bias, 0.0)); float N = clamp(ceil(length(go * size) / exp2(lod)), 4.0, 40.0);\n" \
    "  float t = 0.0; float was = 1.0 - PX_H(uv, lod);\n"   /* was: how far the relief lies below the ray's last stop */ \
    "  if (was > 0.0) { float hit = 1.0; PX_LOOP for (int i = 1; i <= 40; i++) { if (float(i) > N) break; float q = float(i) / N; float g = 1.0 - PX_H(uv + go * q, lod) - q;\n" \
    "    if (g <= 0.0) { hit = q - (1.0 / N) * (-g) / max(was - g, 1e-6); break; } was = g; } t = hit; }\n" \
    "  vec2 at = uv + go * t; float lit = 1.0; float ln = dot(sun, n);\n" \
    "  if (sh > 0.0 && ln > 0.0 && t > 0.0) {\n"   /* back up toward the sun: what stands higher than the ray keeps it out */ \
    "    vec3 s = sun - n * ln; x = dot(s, Pu); y = dot(s, Pv); vec2 up = vec2(c * x - b * y, a * y - b * x) / D * W / max(ln, 0.15) * t; float M = clamp(ceil(length(up * size) / exp2(lod)), 4.0, 16.0); float over = 0.0;\n" \
    "    PX_LOOP for (int j = 1; j < 16; j++) { if (float(j) >= M) break; float q = float(j) / M; over = max(over, PX_H(at + up * q, lod) - (1.0 - t * (1.0 - q))); }\n" \
    "    lit = 1.0 - sh * fade * clamp(over * 8.0, 0.0, 1.0); }\n" \
    "  return vec3(at.x, at.y, lit);\n}\n"
/* 0.10.76 the sky of arc_set_day, one text for GLSL and HLSL (HLSL gets ARC__HAZE_NAMES); soft: day_sky in arc_soft.c, line for line. dy[ARC__DAY_N]:
   0 sun direction, stars; 1 sun rgb, radius; 2 moon direction, radius; 3 moon rgb, phase angle; 4 glow rgb round the low sun, cloud cover;
   5 cloud rgb lit, scale; 6 cloud rgb in shade, a pixel's angle; 7 cloud drift x z, the stars' turn, seconds; 8 the pole the stars turn about */
#define ARC__DAY_SRC \
    "uint dy_u(ivec2 c) { uint h = (uint(c.x) * 73856093u) ^ (uint(c.y) * 19349663u); h = h ^ (h >> 13u); h = h * 0x5bd1e995u; h = h ^ (h >> 15u); return h; }\n" \
    "float dy_h(ivec2 c) { return float(dy_u(c) & 0xFFFFFFu) / 16777215.0; }\n" \
    "float dy_vn(vec2 p) { vec2 fl = floor(p); vec2 f = p - fl; ivec2 i = ivec2(int(fl.x), int(fl.y)); f = f * f * (3.0 - 2.0 * f);\n" \
    "  return mix(mix(dy_h(i), dy_h(i + ivec2(1, 0)), f.x), mix(dy_h(i + ivec2(0, 1)), dy_h(i + ivec2(1, 1)), f.x), f.y); }\n" \
    "float dy_fbm(vec2 p, int n) { float s = 0.0; float a = 0.5; float w = 0.0; DY_LOOP for (int i = 0; i < 5; i++) { if (i >= n) break; s += dy_vn(p) * a; w += a; a *= 0.5; p = vec2(p.x * 1.6 - p.y * 1.2 + 17.3, p.x * 1.2 + p.y * 1.6 + 5.9); } return s / w; }\n" \
    "float dy_ss(float a, float b, float x) { float t = clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }\n" \
    "vec3 dy_stars(vec3 d) {\n" \
    "  vec3 k = dy[8].xyz; float cs = cos(dy[7].z); float sn = sin(dy[7].z); vec3 q = d * cs + cross(k, d) * sn + k * (dot(k, d) * (1.0 - cs)); vec3 a = abs(q); vec2 uv; int face; float m;\n" \
    "  if (a.x >= a.y && a.x >= a.z) { m = a.x; uv = q.yz; face = q.x > 0.0 ? 0 : 1; } else if (a.y >= a.z) { m = a.y; uv = q.zx; face = q.y > 0.0 ? 2 : 3; } else { m = a.z; uv = q.xy; face = q.z > 0.0 ? 4 : 5; }\n" \
    "  vec2 g = uv / m * 36.0; vec2 c = floor(g); ivec2 id = ivec2(int(c.x) + face * 101, int(c.y) + face * 57); uint h = dy_u(id); float mag = float(h & 255u) / 255.0; vec3 col = vec3(0.0, 0.0, 0.0);\n" \
    "  if (((h >> 8u) & 255u) < 105u) { vec2 at = vec2(0.15 + 0.7 * float((h >> 16u) & 63u) / 63.0, 0.15 + 0.7 * float((h >> 22u) & 63u) / 63.0); float r = max(0.0011, dy[6].w * 0.9); float e = length(g - c - at) * m / 36.0;\n" \
    "    float b = clamp(1.3 - e / r, 0.0, 1.0) * (0.12 + 0.88 * mag * mag * mag * mag) * (0.85 + 0.15 * sin(dy[7].w * 2.5 + mag * 90.0)); float t = float((h >> 28u) & 15u) / 15.0; col = vec3(1.0 - 0.3 * t, 0.93, 0.75 + 0.35 * t) * b; }\n" \
    "  float w = dot(q, vec3(0.48, 0.64, 0.6)); float band = exp(-w * w * 14.0) * dy_ss(0.35, 0.8, dy_fbm(vec2(q.x * 0.8 - q.y * 0.6 + w * 0.6, q.z * 0.8 - q.x * 0.36 - q.y * 0.48 + w * 0.4) * 5.0, 4)); return col + vec3(0.055, 0.06, 0.085) * band;\n}\n" \
    "vec3 day_sky(vec3 d, vec3 top, vec3 hor, vec3 bot, ivec2 px) {\n" \
    "  float up = max(d.y, 0.0); float q = 1.0 - min(up, 1.0); vec3 S = dy[0].xyz; vec3 M = dy[2].xyz; float sky = dy_ss(-0.004, 0.006, d.y);\n" \
    "  vec3 col = d.y >= 0.0 ? mix(top, hor, q * q * q) : mix(hor, bot, min(-d.y * 3.0, 1.0));\n" \
    "  float az = dot(d, S) * 0.5 + 0.5; az = az * az; col += dy[4].rgb * (az * az * exp(-abs(d.y) * 5.0));\n" \
    "  if (dy[0].w > 0.0 && sky > 0.0) col += dy_stars(d) * (dy[0].w * sky * min(up * 6.0, 1.0));\n" \
    "  float pa = dy[6].w; vec3 mv = d - M; float e = length(mv);\n" \
    "  if (e < dy[2].w * 1.2 && sky > 0.0) { vec3 R = normalize(cross(vec3(0.0, 1.0, 0.001), M)); vec3 U = cross(M, R); vec2 v = vec2(dot(mv, R), dot(mv, U)) / dy[2].w; float z = sqrt(max(1.0 - dot(v, v), 0.0));\n" \
    "    float lit = dy_ss(-0.08, 0.25, v.x * sin(dy[3].w) + z * cos(dy[3].w)); float spots = 0.72 + 0.28 * dy_ss(0.3, 0.6, dy_fbm(v * 2.2 + 3.7, 3)); float in_ = clamp((dy[2].w - e) / pa + 0.5, 0.0, 1.0) * sky;\n" \
    "    col = mix(col, max(col * 0.9, dy[3].rgb * (lit * spots)), in_); }\n" \
    "  col += dy[3].rgb * (0.10 * exp(-e * 9.0) * sky * max(cos(dy[3].w) * 0.5 + 0.5, 0.0) * (e < dy[2].w ? 0.0 : 1.0));\n" \
    "  e = length(d - S); float disc = clamp((dy[1].w - e) / pa + 0.5, 0.0, 1.0); col += dy[1].rgb * ((disc * 3.0 + 0.55 * exp(-e * 14.0) + 0.16 * exp(-e * 3.5)) * sky);\n" \
    "  if (dy[4].w > 0.0 && d.y > 0.0) { vec2 p = d.xz / (d.y + 0.14) * dy[5].w + dy[7].xy; float n = dy_fbm(p, 5) * 0.8 + dy_fbm(p * 0.31 + 40.0, 2) * 0.2; float th = 0.84 - 0.74 * dy[4].w; float dens = dy_ss(th, th + 0.2, n) * dy_ss(0.0, 0.16, d.y);\n" \
    "    if (dens > 0.0) { vec3 L = S.y > -0.08 ? S : M; float n2 = dy_fbm(p + L.xz * (0.16 / max(L.y + 0.4, 0.4)), 3); float n3 = dy_fbm(p, 3); float lit = clamp(0.62 + (n3 - n2) * 3.2 - (n - th) * 0.55 * dy[4].w, 0.0, 1.0);\n" \
    "      float ds = max(dot(d, L), 0.0); ds = ds * ds; ds = ds * ds; ds = ds * ds; vec3 cc = mix(dy[6].rgb, dy[5].rgb, lit) + dy[5].rgb * (ds * (1.0 - dens) * 0.6); cc = mix(hor, cc, dy_ss(0.0, 0.3, d.y)); col = mix(col, cc, dens * 0.94); } }\n" \
    "  return col + (dy_h(px) - 0.5) / 255.0;\n}\n"
/* 0.10.82 the sea's waves, one text for GLSL and HLSL (HLSL gets ARC__HAZE_NAMES); arc_sea.c is the reference, line for line. The shader
   before it defines SE_W(i), the surface's vec4s, and SE_SH(uv), the shore field */
#define ARC__SEA_SRC \
    "float se_ss(float a, float b, float x) { float t = clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }\n" \
    "float se_env(float d) { return se_ss(0.0, 0.3, d) * (1.0 - se_ss(0.55, 1.0, d)); }\n" \
    "float se_shd(vec2 p) { float r = 1.0; if (SE_W(22).y > 0.0) { vec2 u = (p - SE_W(15).xy) * SE_W(15).zw; if (u.x >= 0.0 && u.y >= 0.0 && u.x <= 1.0 && u.y <= 1.0) r = SE_SH(u); } return r; }\n" \
    "float se_far(float dist) { return 1.0 - se_ss(0.0, 1.0, (dist - SE_W(21).z) * SE_W(21).w); }\n" \
    "float se_h(vec2 p, float dist) { float h = 0.0, d = se_shd(p);\n" \
    "  for (int i = 0; i < 4; i++) { vec4 q = SE_W(17 + i); float s = 0.5 + 0.5 * sin(dot(q.xy, p) + q.z); h += q.w * (2.0 * s * s - 0.75) * se_far(dist * (1.0 + 0.9 * float(i))); }\n" \
    "  h *= 0.05 + 0.95 * se_ss(0.0, 1.0, d);\n" \
    "  if (d < 1.0) { float s = 0.5 + 0.5 * sin(d * SE_W(22).z + SE_W(22).w); h += SE_W(21).x * 0.55 * se_env(d) * (2.0 * s * s - 0.75) * se_far(dist); }\n" \
    "  return h; }\n" \
    "vec4 se_slope(vec2 p, float dist) { float h = 0.0, d = se_shd(p), a = 0.05 + 0.95 * se_ss(0.0, 1.0, d), sf = 0.0; vec2 o = vec2(0.0, 0.0);\n" \
    "  for (int i = 0; i < 4; i++) { vec4 q = SE_W(17 + i); float ph = dot(q.xy, p) + q.z, s = 0.5 + 0.5 * sin(ph), f = q.w * a * se_far(dist * (1.0 + 0.9 * float(i))); h += f * (2.0 * s * s - 0.75); o += q.xy * (f * 2.0 * s * cos(ph)); }\n" \
    "  if (d < 1.0 && d > 0.0) { float ph = d * SE_W(22).z + SE_W(22).w, s = 0.5 + 0.5 * sin(ph), en = se_env(d), f = SE_W(21).x * 0.55 * en * se_far(dist), e = 0.04 * SE_W(14).w, g = f * 2.0 * s * cos(ph) * SE_W(22).z / (2.0 * e);\n" \
    "    h += f * (2.0 * s * s - 0.75); o += g * vec2(se_shd(p + vec2(e, 0.0)) - se_shd(p - vec2(e, 0.0)), se_shd(p + vec2(0.0, e)) - se_shd(p - vec2(0.0, e))); sf = en * s * s * min(1.0, 0.35 + SE_W(21).x); }\n" \
    "  return vec4(o, clamp(h / (1.25 * SE_W(21).x), 0.0, 1.0), sf); }\n" \
    "float se_hit(vec3 O, vec3 D) { float A = SE_W(21).x, L = SE_W(0).x, hi = L + 1.25 * A, lo = L - 0.75 * A, t = 0.0, dx = length(D.xz), fin = (SE_W(21).z + 1.0 / SE_W(21).w) / max(dx, 1e-4), t1, r = -2.0; bool down = D.y < -1e-5;\n" \
    "  if (O.y > hi) { if (!down) return -1.0; t = (hi - O.y) / D.y; } else if (O.y <= L + se_h(O.xz, 0.0)) return -1.0;\n" \
    "  float fl = down ? (L - O.y) / (down ? D.y : -1.0) : -1.0; if (t > fin) return fl;\n" \
    "  t1 = down ? (lo - O.y) / (down ? D.y : -1.0) : (hi - O.y) / max(D.y, 1e-5);\n" \
    "  for (int i = 0; i < 48; i++) {\n" \
    "    float g = O.y + D.y * t - L - se_h(O.xz + D.xz * t, t * dx); if (g < 0.002 + 0.0006 * t) { r = t; break; }\n" \
    "    t += g / max(SE_W(21).y * dx - D.y, 0.02) * (1.0 + 0.003 * t); if (t > fin) { r = fl > 0.0 ? max(fl, fin) : -1.0; break; } if (t > t1) { r = down ? t1 : -1.0; break; } }\n" \
    "  if (r < -1.5) r = down ? t : -1.0; return r; }\n"
/* 0.10.78 plants in the wind (arc_mesh_set_sway), one text for GLSL and HLSL (HLSL gets ARC__HAZE_NAMES); soft: arc__sway below, line for line. Runs in the
   mesh vertex stage, shadow maps too, before a custom vertex(). wds[ARC__SWAY_N]: 0 where the wind blows to (x, z), its strength (1 = 12 m/s), pushers;
   1 four phases, wrapped at 2 pi; 2.. the pushers, { x y z radius }. wp: the vertex, o: the model's origin, ly: the vertex's height in the model, s: the
   model's scale, k: extra[0] (lean / height; negative: pushers bend it), fl: extra[1] (flutter), a: the vertex's alpha (0.75 and less: no flutter) */
#define ARC__SWAY_SRC \
    "vec3 sway(vec3 wp, vec3 o, float ly, float s, float k, float fl, float a) {\n" \
    "  vec2 d = wds[0].xy; float A = wds[0].z; float h = max(ly, 0.0) * s; float own = o.x * 1.3 + o.z * 2.1;\n" \
    "  float g = 0.5 + 0.5 * sin(dot(o.xz, d) * 0.21 - wds[1].x + 1.7 * sin((o.z * d.x - o.x * d.y) * 0.06 + wds[1].y));\n" \
    "  float L = A * (0.35 + 0.75 * g + (0.15 + 0.2 * g) * sin(wds[1].z + own)); float S = A * 0.2 * sin(wds[1].z + own * 1.7 + 1.0); float b = abs(k) * max(ly, 0.0) * h;\n" \
    "  vec3 r = vec3((d.x * L - d.y * S) * b, 0.0, (d.y * L + d.x * S) * b);\n" \
    "  if (k < 0.0) { for (int i = 0; i < 8; i++) { if (float(i) >= wds[0].w) break; vec4 q = wds[2 + i]; vec2 e = o.xz - q.xz; float l = sqrt(dot(e, e)); float f = clamp(1.0 - l / q.w, 0.0, 1.0) * clamp(2.0 - abs(o.y - q.y) / q.w, 0.0, 1.0);\n" \
    "      f = f * (2.0 - f); r.x += e.x / max(l, 0.001) * f * h * 0.8; r.z += e.y / max(l, 0.001) * f * h * 0.8; } }\n" \
    "  float m2 = r.x * r.x + r.z * r.z; r.y = -min(m2 / max(2.0 * h, 0.0001), h * 0.6);\n" \
    "  float j = fl * h * clamp(a * 4.0 - 3.0, 0.0, 1.0) * (0.15 + A); float w = dot(wp, vec3(2.3, 3.1, 2.9));\n" \
    "  return r + vec3(sin(wds[1].w + w), 0.6 * sin(2.0 * wds[1].w + w * 1.7), cos(wds[1].w + w * 1.3)) * j; }\n"
/* 0.10.77 rain and snow on surfaces (arc_set_wet_snow), one text for GLSL and HLSL (HLSL gets ARC__HAZE_NAMES); soft: wx_surf in arc_soft.c. Runs after
   the material, before the light. wxs[ARC__WX_N]: 0 wet, snow, seconds, boxes; 1 rain falling, puddles, the height below which it is water; 2.. the dry boxes, { least x y z }, { most } */
#define ARC__WX_SRC \
    "float wx_h(ivec2 c) { uint h = (uint(c.x) * 73856093u) ^ (uint(c.y) * 19349663u); h = h ^ (h >> 13u); h = h * 0x5bd1e995u; h = h ^ (h >> 15u); return float(h & 0xFFFFFFu) / 16777215.0; }\n" \
    "float wx_n(vec2 p) { vec2 fl = floor(p); vec2 f = p - fl; ivec2 i = ivec2(int(fl.x), int(fl.y)); f = f * f * (3.0 - 2.0 * f);\n" \
    "  return mix(mix(wx_h(i), wx_h(i + ivec2(1, 0)), f.x), mix(wx_h(i + ivec2(0, 1)), wx_h(i + ivec2(1, 1)), f.x), f.y); }\n" \
    "float wx_ss(float a, float b, float x) { float t = clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }\n" \
    "vec2 wx_rip(vec2 p, float t) { vec2 c = floor(p); float h = wx_h(ivec2(int(c.x), int(c.y))); float ph = t * 1.4 + h * 7.0; float k = floor(ph); ph = ph - k; float g = wx_h(ivec2(int(c.x) + int(k) * 37, int(c.y) + 91));\n" \
    "  vec2 d = p - c - vec2(0.3 + 0.4 * g, 0.3 + 0.4 * h); float l = max(sqrt(dot(d, d)), 1e-4); float w = (l - ph * 0.42) * 16.0; return d / l * (sin(w * 1.5) * exp(-w * w) * (1.0 - ph)); }\n" \
    "float wx_surf(vec3 wp, vec3 g, float skinned, inout vec3 base, inout vec3 n, inout float met, inout float rgh, inout float ao) {\n"   /* returns the shine a plain material gets */ \
    "  float o = 1.0; WX_LOOP for (int i = 0; i < 8; i++) { if (float(i) >= wxs[0].w) break; vec3 lo = wxs[2 + i * 2].xyz; vec3 hi = wxs[3 + i * 2].xyz; float e = min(min(min(wp.x - lo.x, hi.x - wp.x), min(wp.z - lo.z, hi.z - wp.z)), min(wp.y - lo.y, hi.y - wp.y)); o = min(o, 1.0 - clamp(e * 2.5, 0.0, 1.0)); }\n" \
    "  o = o * clamp((wp.y - wxs[1].z) * 8.0 + 1.0, 0.0, 1.0); if (o <= 0.0) return 0.0;\n" \
    "  float a = wx_n(wp.xz * 0.45); float b = wx_n(wp.xz * 2.3 + 7.0); float mixd = a * 0.65 + b * 0.35; bool plant = skinned > 0.0 && skinned < 0.5; float gy = plant ? g.y * 0.45 + (b - 0.5) * 0.35 : g.y; float up = wx_ss(0.0, 0.7, gy); float th = 1.26 - 1.0 * wxs[0].y * o;\n" \
    "  float s = wxs[0].y > 0.0 && skinned < 0.5 ? wx_ss(th, th + 0.2, gy + (mixd - 0.5) * 0.5) * (plant ? 0.85 : 1.0) : 0.0; float k = wxs[0].x * o * (0.3 + 0.7 * up) * (1.0 - s); float pt = 0.88 - 0.42 * wxs[1].y;\n" \
    "  float pud = wxs[1].y > 0.0 && skinned <= 0.0 ? wx_ss(0.94, 0.99, g.y) * wx_ss(pt, pt + 0.07, mixd) * (1.0 - s) * o : 0.0;\n" \
    "  base = base * ((1.0 - 0.34 * k) * (1.0 - 0.35 * pud)); rgh = mix(rgh, min(rgh, 0.3), k * 0.85); rgh = mix(rgh, 0.07, pud);\n" \
    "  if (pud > 0.0) { vec3 m = g; if (wxs[1].x > 0.0) { vec2 r = (wx_rip(wp.xz * 2.7, wxs[0].z) + wx_rip(wp.xz * 3.9 + 5.5, wxs[0].z * 1.13 + 0.4)) * (0.16 * wxs[1].x); m.x += r.x; m.z += r.y; } n = normalize(mix(n, m, pud * 0.95)); }\n" \
    "  if (s > 0.0) { base = mix(base, vec3(0.92, 0.94, 0.97) * (0.92 + 0.08 * b), s); met = met * (1.0 - s); rgh = mix(rgh, 0.8, s); ao = mix(ao, 1.0, s); n = normalize(mix(n, g, s * 0.8)); }\n" \
    "  return max(k * (plant ? 0.25 : 0.55), pud);\n}\n"
#define ARC__HAZE_SRC \
    "float hz_hc(ivec3 c) { uint h = (uint(c.x) * 73856093u) ^ (uint(c.y) * 19349663u) ^ (uint(c.z) * 83492791u); h = h ^ (h >> 13u); h = h * 0x5bd1e995u; h = h ^ (h >> 15u); return float(h & 0xFFFFFFu) / 16777215.0; }\n" \
    "float hz_vn(vec3 p) {\n" \
    "  vec3 fl = floor(p); vec3 f = p - fl; ivec3 i = ivec3(int(fl.x), int(fl.y), int(fl.z)); f = f * f * (3.0 - 2.0 * f);\n" \
    "  float a = mix(hz_hc(i), hz_hc(i + ivec3(1, 0, 0)), f.x); float b = mix(hz_hc(i + ivec3(0, 1, 0)), hz_hc(i + ivec3(1, 1, 0)), f.x);\n" \
    "  float c = mix(hz_hc(i + ivec3(0, 0, 1)), hz_hc(i + ivec3(1, 0, 1)), f.x); float d = mix(hz_hc(i + ivec3(0, 1, 1)), hz_hc(i + ivec3(1, 1, 1)), f.x);\n" \
    "  return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);\n}\n" \
    "float hz_den(vec3 p) {\n" \
    "  float d = hz[0].x * exp(-max(p.y - hz[0].y, 0.0) * hz[0].z);\n" \
    "  if (hz[3].z > 0.0) { vec3 q = p * hz[3].w - hz[4].xyz; d *= max(1.0 + (hz_vn(q) * 1.3 + hz_vn(q * 2.7 + 11.0) * 0.7 - 1.0) * 1.8 * hz[3].z, 0.0); }\n" \
    "  return d;\n}\n" \
    "float hz_ph(float c) { float g = hz[3].x; float k = 1.0 + g * g - 2.0 * g * c; return (1.0 - g * g) / (k * sqrt(k)); }\n" \
    /* 0.11.8 the sun at a place on the ray: a, b = the ray in each slice's 0..1 space (start, and a unit further), worked out once a ray */ \
    "float hz_sun(float t, vec3 a0, vec3 b0, vec3 a1, vec3 b1, vec3 a2, vec3 b2) {\n" \
    "  if (sh.x <= 0.0) return 1.0;\n" \
    "  float mg = 1.5 * sh.w / shc.z; vec3 c = a0 + b0 * t; vec4 q = cp[0]; bool got = min(min(c.x, 1.0 - c.x), min(c.y, 1.0 - c.y)) > mg && c.z < 1.0;\n" \
    "  if (!got && shc.x > 1.5) { c = a1 + b1 * t; q = cp[1]; got = min(min(c.x, 1.0 - c.x), min(c.y, 1.0 - c.y)) > mg && c.z < 1.0; }\n" \
    "  if (!got && shc.x > 2.5) { c = a2 + b2 * t; q = cp[2]; got = min(min(c.x, 1.0 - c.x), min(c.y, 1.0 - c.y)) > mg && c.z < 1.0; }\n" \
    "  if (!got) return 1.0;\n" \
    "  return 1.0 - sh.x * (1.0 - HZ_CMP(q.zw + c.xy * shc.z, c.z - q.x));\n}\n" \
    "float hz_lsh(vec3 p, vec4 a, vec4 b, vec4 c, vec4 s) {\n" \
    "  vec3 d = p - a.xyz; vec3 F; vec3 up; float face = 0.0; bool spot = b.w > -0.25;\n" \
    "  if (spot) { F = c.xyz; up = abs(F.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0); }\n" \
    "  else { vec3 ad = abs(d);\n" \
    "    if (ad.x >= ad.y && ad.x >= ad.z) { face = d.x >= 0.0 ? 0.0 : 1.0; F = vec3(d.x >= 0.0 ? 1.0 : -1.0, 0.0, 0.0); up = vec3(0.0, 1.0, 0.0); }\n" \
    "    else if (ad.y >= ad.z) { face = d.y >= 0.0 ? 2.0 : 3.0; F = vec3(0.0, d.y >= 0.0 ? 1.0 : -1.0, 0.0); up = vec3(0.0, 0.0, 1.0); }\n" \
    "    else { face = d.z >= 0.0 ? 4.0 : 5.0; F = vec3(0.0, 0.0, d.z >= 0.0 ? 1.0 : -1.0); up = vec3(0.0, 1.0, 0.0); } }\n" \
    "  vec3 R = normalize(cross(F, up)); vec3 U = cross(R, F); float zn = s.y; float t = s.z; float tx = s.w; float z = dot(d, F);\n" \
    "  if (z <= zn) return 1.0;\n" \
    "  float u = dot(d, R) / (z * t) * 0.5 + 0.5; float v = dot(d, U) / (z * t) * 0.5 + 0.5;\n" \
    "  if (spot && (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0)) return 1.0;\n" \
    "  float zf = 1.0 / sqrt(abs(a.w)); float zr = max(z - 2.0 * t * z * tx, zn); float rf = zf / (zf - zn) * (1.0 - zn / zr);\n" \
    "  u = clamp(u, 1.5 * tx, 1.0 - 1.5 * tx); v = clamp(v, 1.5 * tx, 1.0 - 1.5 * tx);\n" \
    "  return HZ_LCMP(vec2((face + u) / 6.0, (s.x + v) / 4.0), rf);\n}\n" \
    "vec3 hz_lamp(vec3 p, vec3 D, vec4 a, vec4 b, vec4 c, vec4 s) {\n" \
    "  vec3 Lv = a.xyz - p; float d2 = dot(Lv, Lv); float x = d2 * abs(a.w); float q = clamp(1.0 - (a.w < 0.0 ? x * x : x), 0.0, 1.0);\n" \
    "  vec3 L = Lv / sqrt(max(d2, 1e-12)); float t = clamp((-dot(L, c.xyz) - c.w) / (b.w - c.w), 0.0, 1.0);\n" \
    "  float w = q * q * t * t * (3.0 - 2.0 * t); if (a.w < 0.0) w /= d2 + 0.25;\n" \
    "  if (w > 0.0 && s.x >= 0.0 && s.x < hz[7].z) w *= hz_lsh(p, a, b, c, s);\n" \
    "  return b.rgb * (w * hz_ph(dot(D, L)));\n}\n" \
    "vec3 hz_unp(vec2 n, float z) { vec4 v = HZ_MUL(ivp, vec4(n, z, 1.0)); return v.xyz / (abs(v.w) < 1e-12 ? 1e-12 : v.w); }\n" \
    "vec4 hz_march(ivec2 hp) {\n" \
    "  ivec2 fp = min(hp * 2, ivec2(int(hz[6].x) - 1, int(hz[6].y) - 1)); vec2 nd = (vec2(float(fp.x), float(fp.y)) + 0.5) / hz[6].xy * 2.0 - 1.0; nd.y *= hz[7].x;\n" \
    "  float dep = HZ_DEP(fp); bool scene = hz[7].y > 0.5 ? dep > 0.0 : dep < 1.0;\n" \
    "  vec3 O = hz_unp(nd, hz[7].y > 0.5 ? 1.0 : -1.0); vec3 D = normalize(hz_unp(nd, 0.0) - O); float len = hz[0].w;\n" \
    "  if (scene) len = min(len, max(dot(hz_unp(nd, dep * 2.0 - 1.0) - O, D), 0.0));\n" \
    "  int xy = hp.x ^ hp.y; float off = (float((xy & 1) * 8 + (hp.y & 1) * 4 + (xy & 2) + ((hp.y & 2) >> 1)) + 0.5) / 16.0;\n" \
    "  float ds = len / hz[3].y; vec3 S = vec3(0.0, 0.0, 0.0); float T = 1.0; vec3 sun = mlc.rgb * (hz[1].w * hz_ph(dot(D, ld.xyz)));\n" \
    "  int first = 0; int cnt = 0;\n" \
    "  float W[64];\n" /* (packed four to a vector in 0.11.8: 0.16 ms slower with lamps on an RX 6800 XT) */ \
    "  vec3 a0 = HZ_MUL(cvp[0], vec4(O, 1.0)).xyz * 0.5 + 0.5; vec3 b0 = HZ_MUL(cvp[0], vec4(D, 0.0)).xyz * 0.5; vec3 a1 = HZ_MUL(cvp[1], vec4(O, 1.0)).xyz * 0.5 + 0.5; vec3 b1 = HZ_MUL(cvp[1], vec4(D, 0.0)).xyz * 0.5;\n" \
    "  vec3 a2 = HZ_MUL(cvp[2], vec4(O, 1.0)).xyz * 0.5 + 0.5; vec3 b2 = HZ_MUL(cvp[2], vec4(D, 0.0)).xyz * 0.5;\n" \
    "  if (hz[7].w > 0.5 && hz[2].w > 0.0) { uint e = HZ_TILE(clamp(int(floor((nd.x * 0.5 + 0.5) * 16.0)), 0, 15), clamp(int(floor((nd.y * 0.5 + 0.5) * 9.0)), 0, 8)); first = int(e >> 8u); cnt = int(e & 255u); }\n" \
    "  HZ_LOOP for (int k = 0; k < 64; k++) { if (float(k) >= hz[3].y) break;\n" \
    "    float t = (float(k) + off) * ds; vec3 p = O + D * t; float tr = exp(-hz_den(p) * ds); vec3 L = hz[2].rgb;\n" \
    "    if (hz[1].w > 0.0) L += sun * hz_sun(t, a0, b0, a1, b1, a2, b2);\n" \
    "    float w = T * (1.0 - tr); S += w * L; T *= tr; W[k] = w; }\n" \
    /* 0.10.72 a lamp at a time, and only the steps inside its reach: most lamps of a tile are off most of the ray */ \
    "  HZ_LOOP for (int j = 0; j < 64; j++) { if (j >= cnt) break;\n" \
    "    int li = HZ_IDX(first + j); vec4 a = HZ_LT(li, 0); vec3 to = a.xyz - O; float mid = dot(to, D); float hh = 1.0 / abs(a.w) - (dot(to, to) - mid * mid);\n" \
    "    if (hh > 0.0) { float hw = sqrt(hh); float di = max(ds, 1e-9); int k1 = int(min(floor((mid + hw) / di - off), hz[3].y - 1.0)); int k0 = int(clamp(ceil((mid - hw) / di - off), 0.0, 64.0));\n" \
    "      if (k0 <= k1) { vec4 b = HZ_LT(li, 1); vec4 c = HZ_LT(li, 2); vec4 s = HZ_LT(li, 3); vec3 G = vec3(0.0, 0.0, 0.0);\n" \
    "        HZ_LOOP for (int k = k0; k <= k1; k++) G += hz_lamp(O + D * ((float(k) + off) * ds), D, a, b, c, s) * W[k];\n" \
    "        S += G * hz[2].w; } } }\n" \
    "  return vec4(S * hz[1].rgb, T);\n}\n" \
    "float hz_lin(float dep) { float z = dep * 2.0 - 1.0; return hz[5].z > 0.5 ? min(1.0 / max(hz[5].x * z + hz[5].y, 1e-9), hz[0].w) : z * hz[5].w; }\n" \
    "vec4 hz_join(ivec2 q) {\n" \
    "  ivec2 hs = ivec2(int(hz[6].z), int(hz[6].w)); ivec2 fs = ivec2(int(hz[6].x), int(hz[6].y)); float l0 = hz_lin(HZ_DEP(q)); float tol = hz[5].z > 0.5 ? 0.1 * l0 + 0.1 : 1.0;\n" \
    "  int bx = q.x / 2; int by = q.y / 2; vec2 od = vec2(float(q.x - bx * 2), float(q.y - by * 2)); vec4 sum = vec4(0.0, 0.0, 0.0, 0.0); float ws = 0.0;\n" \
    "  HZ_UNROLL for (int j = -2; j <= 2; j++) { HZ_UNROLL for (int i = -2; i <= 2; i++) {\n" \
    "    ivec2 h = clamp(ivec2(bx + i, by + j), ivec2(0, 0), hs - 1); float w = max(1.0 - abs(HZ_HLIN(h) - l0) / tol, 0.0) + 1e-4;\n" \
    "    w *= (i == -2 ? 0.75 - 0.5 * od.x : i == 2 ? 0.25 + 0.5 * od.x : 1.0) * (j == -2 ? 0.75 - 0.5 * od.y : j == 2 ? 0.25 + 0.5 * od.y : 1.0);\n" \
    "    sum += HZ_HALF(h) * w; ws += w; } }\n" \
    "  sum /= ws; float al = clamp(1.0 - sum.a, 0.0, 1.0); vec3 c = max(sum.rgb, vec3(0.0, 0.0, 0.0));\n" \
    "  if (hz[4].w > 0.5 && al > 1e-5) c = toE(c / al) * al;\n" \
    "  return vec4(c, al);\n}\n"
/* how much of a see-through thing shows through the haze between the camera and it (no noise): both languages, z = hz[0] */
#define ARC__HAZE_VEIL \
    "float hz_fy(float y, vec4 z) { float d = y - z.y; return d <= 0.0 ? d : (1.0 - exp(-d * z.z)) / z.z; }\n" \
    "float hz_veil(vec3 eye, vec3 p, vec4 z) {\n" \
    "  float t = length(p - eye); float m = min(t, z.w); if (z.x <= 0.0 || t <= 0.0) return 1.0; float y1 = eye.y + (p.y - eye.y) * (m / t); float dy = y1 - eye.y;\n" \
    "  float s = z.z <= 0.0 ? 1.0 : abs(dy) < 1e-3 ? exp(-max(eye.y - z.y, 0.0) * z.z) : (hz_fy(y1, z) - hz_fy(eye.y, z)) / dy;\n" \
    "  return exp(-z.x * m * s);\n}\n"
void arc__water_field(const arc_water *w, arc__water_surf *ws);   /* 0.10.82: the shore field's part of w (from the api, no frame needed) */
void arc__sea_fill(const arc_water *w, double time, arc__water_surf *S);   /* 0.10.82 arc_sea.c */
float arc__sea_height(const arc__water_surf *S, float x, float z, float dist); void arc__sea_slope(const arc__water_surf *S, float x, float z, float dist, float out[4]);
float arc__sea_hit(const arc__water_surf *S, const float O[3], const float D[3]);
void arc__water_style(const arc_water *w, arc__water_surf *ws);   /* 0.10.41, arc_gfx.c: the stylised look's part of w */
/* 0.10.40: the surfaces that can cover surface si (higher, or as high and later), for the GPU water shaders: 2 vec4
   each, its area and { level, area kind, 0, 0 }; returns how many (0..3) */
static inline int arc__water_covers(const arc__pass *P, int si, float out[24]) {
    int n = 0; memset(out, 0, sizeof(float) * 24);
    for (int k = 0; k < P->water && n < 3; k++) {
        const float *q = P->wsurf[k].w; if (k == si || !(q[0] > P->wsurf[si].w[0] || (q[0] == P->wsurf[si].w[0] && k > si))) continue;
        memcpy(out + n * 8, q + 4, 4 * sizeof(float)); out[n * 8 + 4] = q[0]; out[n * 8 + 5] = q[3]; n++;
    }
    return n;
}

/* post[]: on, bloom strength, bloom threshold, bloom radius, exposure, tonemap, desaturate, contrast, vignette
   Composite (all renderers): c = scene * exposure + bloom * strength; tonemap (ACES fit); desaturate; contrast;
   vignette; clamp. With post on, the screen's 3D renders into an HDR buffer, then post, then the screen's 2D. */
/* Tilt-shift: a second blur chain like bloom's (4 levels, no bright pass, radius 1); in the composite, before
   exposure: scene = mix(scene, blur / ARC__TILT_LEVELS (the chain sums its levels), strength * smoothstep(clamp((|y - focus| - width) / 0.2, 0, 1))), y from the top. */
/* 0.6 post, in the composite (all renderers; see soft_post for the reference):
   q = screen uv (top-down); crt: q = 0.5 + d (1 + 0.25 crt |2d|^2), d = q - 0.5, black outside 0..1; pixelate: q snaps
   to the centre of its block; scene = fxaa(q) (see soft_fxaa) or scene(q); aberration: red from q + o, blue from q - o, o = 0.02 a (q - 0.5);
   tilt; ssao: scene *= mix(1, ao, ssao), ao = 3x3 bilinear taps (offsets -1.5, 0, 1.5 texels) of the AO buffer
   (r = ao * geometry, g = geometry; sky keeps 1); bloom, exposure, tonemap, desaturate, contrast; lut; vignette;
   scanlines: c *= 1 - s (0.5 - 0.5 cos(2 pi (q.y h - 0.5) / period)), q before pixelate, period = max(2, round(h / 270)).
   The AO buffer: see soft_ssao.
   0.10.47 ARC__POST_SSAO_AMB: ssao darkens only the ambient part. Passes that draw into a post scene buffer then store in
   its alpha, for opaque mesh pixels and immediate triangles, the share of the pixel's luminance (0.2126 0.7152 0.0722) that
   is ambient light and reflections of the environment (0 for unlit ones), worked out where the light is summed, then
   scaled by what the mirror picture, flash, mask and fog leave of it; blended things move it toward 1 by their alpha.
   In the composite: scene *= 1 + (ao - 1) * ssao * alpha. Otherwise the alpha is 1 and not read. */
#define ARC__BLOOM_LEVELS 5
typedef struct { int batch, first, count; } arc__sdraw;   /* 0.10.68 one draw into a shadow map */
#define ARC__TILT_LEVELS 4
typedef struct {
    int width, height;                       /* the screen */
    const arc__pass *passes; int pass_count;
    const arc__instance *instances; int instance_count;
    const arc__mesh_batch *mesh_batches; int mesh_batch_count;
    const arc_vertex *imm; int imm_count;                   /* immediate triangles, double-sided */
    const arc__line_vertex *lines; int line_vertex_count;
    const arc__line_vertex *ltris; int ltri_vertex_count;   /* 0.10.11 (see arc__pass.ltri_first) */
    const arc__vert2d *verts2d; int vert2d_count;
    const arc__batch2d *batches2d; int batch2d_count;
    const float *bones; int bone_count;      /* skinning matrices: 3 rows of 4 floats each (row-major 3x4) */
    const float *lights; int light_count;    /* 0.9.5 the frame's point/spot lights, ARC__LT_FLOATS each (see arc__pass) */
    const uint32_t *light_tiles; const uint8_t *light_index;   /* per-pass tile tables and light lists (see arc__pass) */
    const float *lsh_vp; const int *lsh_faces; int lsh_count, lsh_res;   /* 0.9.5 light shadow faces (see arc__pass.lsh_n) */
    const arc__pattern *pats; int pat_count; /* 0.10.1 paint patterns (arc__mesh_batch.pat) */
    const arc__shad *shads; int shad_count;  /* 0.10.52 custom shaders (arc__mesh_batch.shd) */
    const arc__glow *glows; int glow_count;  /* 0.10.15 glow schemes (arc__mesh_batch.glow) */
    const arc__sdraw *sdraws;                /* 0.10.68 (see arc__pass.sh_cull) */
    bool targets_only;                       /* run passes into render targets, leave the screen alone */
    int scene_w, scene_h; bool scene_scaled, scene_plain;   /* 0.11.3 (arc_quality.c): the size the screen's 3D is drawn at; fewer pixels than width x height (one sample each); the game asked for no post effects, so 8 bits a channel do */
    bool screen_only;                        /* the reverse: targets already hold this frame's drawing */
} arc__frame_data;

/* 0.10.68 the draws of shadow view v: for (int i = i0; i < i1; i++) with arc__shadow_batch(f, P, i): a batch with the casters that matter there */
static inline int arc__shadow_first(const arc__pass *P, int v) { return P->sh_cull ? P->sd[v] : P->mb_first; }
static inline int arc__shadow_end(const arc__pass *P, int v) { return P->sh_cull ? P->sd[v + 1] : P->mb_first + P->mb_count; }
static inline arc__mesh_batch arc__shadow_batch(const arc__frame_data *f, const arc__pass *P, int i) {
    if (!P->sh_cull) return f->mesh_batches[i];
    arc__mesh_batch b = f->mesh_batches[f->sdraws[i].batch]; b.first = f->sdraws[i].first; b.count = b.vis = f->sdraws[i].count; return b;
}
bool arc__tex_solid(uint32_t id);                    /* 0.11.6 no holes in this texture (0: none, so solid) */
bool arc__shadow_solid(const arc__mesh_batch *mb);   /* 0.11.5 arc_cull.c: a shadow map needs nothing but this batch's triangles */
void arc__cull_command(int argc, const char **argv);   /* 0.10.67 arc_cull.c: cull [on|view|off] */
arc_v3 arc__view_eye(void);   /* 0.9.6 the camera's eye as last set (scatter culling) */
/* 0.9.7 for culling: the direction toward the sun, whether sun shadows are on, whether a reflection plane is (its
   mirrored view sees what the camera doesn't) */
void arc__cull_info(arc_v3 *to_sun, bool *sun_shadows, bool *mirror);
int arc__anim_parent(arc_anim a, int joint);   /* 0.9.8: -1 for a root (or a bad joint) */
void arc__markers_flush(void);                 /* 0.9.9 ground markers: queue the pass's batch */
void arc__markers_json(arc_json *j);
int arc__gfx_dropped_total(void);   /* draws dropped at per-frame limits since the start */
/* 0.10.2 viewports: the one being drawn (false outside): its window rect */
bool arc__viewport_cur(int *x, int *y, int *w, int *h);
void arc__window_size(int *w, int *h);
void arc__viewport_close(void);
void arc__review_state(bool on);   /* 0.10.6 sheets: ARC's own clean state while on, then the game's back */
void arc__view_effects_off(bool off);   /* 0.10.3 (nesting) the world mask and cutaway off, then back */   /* a viewport left open after draw (or tick) */   /* the whole window, even inside a viewport */
const char *arc__save_dir(void);   /* where arc_save writes (created on first use) */
typedef struct {
    const char *name;
    bool (*init)(void);
    void (*shutdown)(void);
    /* skin: NULL, or 8 bytes per vertex (4 joint indices, 4 weights out of 255) */
    bool (*mesh_create)(uint32_t id, const arc_vertex *v, int vcount, const uint32_t *idx, int icount, const uint8_t *skin);
    void (*mesh_update)(uint32_t id, const arc_vertex *v, int vcount);
    void (*mesh_destroy)(uint32_t id);
    bool (*tex_create)(uint32_t id, int w, int h, const uint8_t *rgba, int flags);   /* ARC_TEX_* */
    bool (*target_create)(uint32_t id, int w, int h, bool smooth);   /* a texture that can be drawn into */
    void (*tex_destroy)(uint32_t id);
    void (*tex_set_smooth)(uint32_t id, bool smooth);
    void (*tex_update)(uint32_t id, int w, int h, const uint8_t *rgba);
    void (*render)(const arc__frame_data *f);
    /* copy the last rendered frame, top row first, RGBA8 */
    bool (*read_pixels)(uint8_t *rgba, int w, int h);
    /* 0.7.1 block-compressed textures (optional; NULL = ARC decodes them to RGBA8 on the CPU): the ARC_TEXFMT_* the GPU
       takes (bit 1 << fmt), and an upload of `levels` mip levels as they are (level i: data[i], bytes[i]; the first
       level's sides are multiples of 4) */
    int  (*compressed_formats)(void);
    bool (*tex_create_compressed)(uint32_t id, int fmt, int w, int h, int levels, const uint8_t *const *data, const size_t *bytes, int flags);
    /* 0.8.6 (optional, WebGL2): a texture straight from a browser-decoded image (arc__imgdec job), mips made on the GPU */
    bool (*tex_create_web)(uint32_t id, int job, int w, int h, int flags);
    /* 0.9.6 (optional; NULL = the software renderer, which samples the layers' CPU copies) a texture array: n layers
       of w x h RGBA8, `levels` mip levels each; level k of layer i is mips[i * levels + k] (sizes mw[k] x mh[k]) */
    bool (*tex_create_array)(uint32_t id, int w, int h, int n, int levels, const uint8_t *const *mips, const int *mw, const int *mh);
    /* 0.10.30 GPU-resident instance buffers (arc__mesh_batch.ibuf): room for cap instances; copies [first, first + n)
       replaced; freed */
    bool (*ibuf_create)(uint32_t id, int cap);
    void (*ibuf_update)(uint32_t id, int first, const arc__instance *inst, int n);
    void (*ibuf_destroy)(uint32_t id);
    /* 0.10.45 a render target's picture, top row first, RGBA8 (the target must be w x h) */
    bool (*tex_read)(uint32_t id, uint8_t *rgba, int w, int h);
} arc__backend;
#define ARC__LT_ALLROWS (ARC__LT_ROWS + 1 + ARC__MAX_FRAME_LIGHTS / 16)   /* GL's light texture: lists, tiles, lights */
#define ARC__LT_ROWS (ARC__LT_TILES * ARC__LT_CAP / 256)   /* the light lists, 256 a row */
#define ARC__MAX_LGRIDS 17   /* light grids (ids 1 .. 16) */
float arc__lg_sample(const float *g, const uint8_t *px, arc_v3 p, arc_v3 n, float out[3]);
void arc__lg_frame(void); arc_light_grid arc__lg_from_memory(const uint8_t *b, size_t n);
#define ARC__EM_TILES 7   /* tiles of an environment map (arc_env.c) */
float *arc__hdr_read(const uint8_t *d, size_t n, int *w, int *h);
#define ARC__MAX_IBUFS 1024   /* 0.10.30 resident instance buffers (ids 1 .. 1023) */

/* 0.10.64 morph targets (arc_morph.c): the vertices each shape moves, shared by a mesh's copies */
typedef struct { char name[32]; int count; uint32_t *idx; float *d; } arc__morph_shape;   /* d: 6 floats each, position and normal change */
typedef struct arc__morph { int refs, n; arc__morph_shape *s; } arc__morph;
arc__morph *arc__morph_parse(const uint8_t *d, size_t n, int vc);
void arc__morph_release(arc__morph *M);
void arc__morph_apply(uint32_t mesh);   /* mix its shape now (drawing does it when a weight has changed) */
int arc__bone_kind(const char *name, int *side);   /* 0.10.64 arc_animx.c: what bone a joint is, by its name (1 hips, 2 spine .. see there) */

/* ---- CPU-side resource records (kept for the software renderer, bounds, stats) ---- */
typedef struct {
    bool used, double_sided, owns_texture, no_shadow, dry; float sway, flutter;   /* 0.10.78: extra[0], extra[1] of draws without a skeleton */
    arc_vertex *v; uint32_t *idx; int vcount, icount;
    uint8_t *skin;                         /* NULL or 8 bytes per vertex */
    int joints;                            /* skinned: highest joint index used + 1 */
    uint32_t texture;                      /* 0 = none (white) */
    arc_v3 lo, hi;
    /* material (0.6): extra maps (normal, orm, emissive; 0 = none) and ARC__MAT_* factors; has_mat false = plain */
    bool has_mat; uint8_t mat_owns;        /* bit i: the mesh owns mat_tex[i] */
    uint32_t mat_tex[3];
    float mat[16];
    uint32_t detail_tex, mask_tex; float mat2[16];   /* 0.8.4: detail map and its breakup mask (never owned), ARC__MAT2_* (all zero = none) */
    uint32_t layers_tex; float mat3[8];   /* 0.9.6 splat: a texture array (never owned) and ARC__MAT3_* (layers_tex 0 = off) */
    uint8_t layers_mode;                  /* 0.9.9: 0 splat; 1 the colour from layers_tex at each instance's layer (arc_mesh_set_texture_array) */
    /* 0.7.1 background loading: pending = the loader's serial while the mesh is queued (vcount 0: draws nothing);
       pend_set: settings the game made meanwhile (1 texture, 2 material, 4 double-sided, 8 shadow, 32 glow mask, 64 shader), kept at the end */
    uint32_t pending; uint8_t pend_set;   /* (0.8.7: 16 reflection settings) */
    float reflect; bool unreflected;       /* 0.8.7 planar reflections: amount 0..1; left out of the mirror pass */
    bool cutaway;                          /* 0.9.9 cut by arc_set_cutaway */
    uint32_t shader;                       /* 0.10.52 arc_mesh_set_shader (0 = none) */
    uint32_t part_next, part_of;           /* 0.10.61 parts: a chain of whole meshes drawn with this one (part_of: whose part it is, 0 = nobody's) */
    float see;                             /* 0.10.61 1 - opacity (0 = solid): arc_mesh_set_opacity */
    uint32_t glow_tex; bool glow_owned;    /* 0.10.15 the mesh's own glow mask (arc_mesh_set_glow_mask; owned when loaded from the .arcm) */
    arc__morph *morph; float *mw; arc_vertex *mbase; bool mdirty;   /* 0.10.64 shapes, their weights, v without them (NULL = v is it), v to be mixed again */
    float *jbox;                           /* 0.10.67 culling: each joint's vertices' box (NULL: not made yet) */
    uint8_t occ; int8_t occ_user;          /* its vertices are opaque (0 not looked yet, 1 yes, 2 no); arc_mesh_set_occluder */
    uint32_t copy_of;                      /* 0.10.64 arc_mesh_copy: whose pictures these are (0 = its own) */
} arc__mesh_rec;
/* 0.11.9 do two batches of one frame have the same material: everything the backends' material constants, maps and paint come from? (Not the
   mesh's colour texture.) Other meshes with the same settings count: the levels of detail of a model, for one */
static inline bool arc__same_look(const arc__mesh_rec *a, const arc__mesh_batch *x, const arc__mesh_rec *b, const arc__mesh_batch *y) {
    if (x->paint_tex != y->paint_tex || x->tint2 != y->tint2 || x->tint3 != y->tint3 || x->pat != y->pat || x->glow != y->glow || (x->ibuf ? x->btint & 0xFFFFFFu : 0xFFFFFFu) != (y->ibuf ? y->btint & 0xFFFFFFu : 0xFFFFFFu)) return false;
    if (a == b) return true;
    if (a->has_mat != b->has_mat || a->detail_tex != b->detail_tex || a->mask_tex != b->mask_tex || a->layers_tex != b->layers_tex || a->layers_mode != b->layers_mode || a->reflect != b->reflect || a->cutaway != b->cutaway) return false;
    if (a->has_mat && (memcmp(a->mat_tex, b->mat_tex, sizeof a->mat_tex) || memcmp(a->mat, b->mat, sizeof a->mat))) return false;
    return !memcmp(a->mat2, b->mat2, sizeof a->mat2) && (!a->layers_tex || !memcmp(a->mat3, b->mat3, sizeof a->mat3));
}
/* mat[]: has normal map, normal scale, pbr, occlusion | metallic, roughness, has orm, has emissive map | emissive rgb, 0.
   Shading (all renderers, see arc_soft.c shade()): with a normal map the normal is bent by it in a frame (T, B, N) with
   T = dP/du, B = -dP/dv (green points up the texture) worked out from the triangle, made orthonormal to N.
   pbr: F0 = mix(0.04, base, metallic); diffuse base * (1 - metallic) * (ambient * ao + light * NdotL * shadow);
   GGX D, Smith-Schlick G (k = (r+1)^2/8), Schlick F, times pi (ARC's lights carry no 1/pi); environment = sky
   gradient at the reflected ray, blurred toward its average by roughness, times Schlick-roughness Fresnel * ao. */
enum { ARC__MAT_HAS_N, ARC__MAT_NSCALE, ARC__MAT_PBR, ARC__MAT_OCC, ARC__MAT_METAL, ARC__MAT_ROUGH, ARC__MAT_HAS_O, ARC__MAT_HAS_E,
       ARC__MAT_ER, ARC__MAT_EG, ARC__MAT_EB, ARC__MAT_HDEPTH, ARC__MAT_HSHADOW /* 0.10.71 */ };
/* 0.8.4 mat2[]: detail mode (0 none, 1 repeat, 2 hex), detail scale (0 = mesh UVs), strength, rotate | contrast,
   base mode (0 plain, 2 hex), base rotate, base contrast. Shading (all renderers, see arc_soft.c):
   - detail uv: scale > 0: world position on the plane the triangle faces most (|N.y| largest: (x, z); |N.x|: (z, y);
     else (x, y)) times scale, the triangle's face normal deciding; else the (transformed) mesh uv.
     colour *= mix(1, 2 d.rgb, strength k), on the base colour before tint and light, with k = d.a, times
     clamp((mask.r - threshold) / softness, 0, 1) when there is a mask (MON). The mask is sampled like the detail
     (same plane or mesh uv, same tiling mode and rotate) at its own scale MSCALE.
   - hex (Mikkelsen 2022 hex2colTex): st' = st * 2 sqrt 3, skewed by (1, -1/sqrt3; 0, 2/sqrt3), base = floor, f = fract,
     z = 1 - f.x - f.y, s = z < 0; weights w = (-z s2, s - f.y s2, s - f.x s2) with s2 = 2s - 1, cells v1 = base + (s, s),
     v2 = base + (s, 1 - s), v3 = base + (1 - s, s); cell centre = (v.x + v.y / 2, v.y sqrt3 / 2) / (2 sqrt 3).
     Each cell: h = arc hash (as dissolve, z = 0) of (v.x, v.y): offset = ((h & 0xFFFF), (h >> 16)) / 65536;
     h2 = hash(v.x + 31, v.y + 17): angle = ((h2 & 0xFFFF) / 65536 * 2 - 1) pi rotate; uv_i = R (st - c) + c + offset,
     sampled with the untouched st's mip level (gradients turned with R on the GPU).
     Weights: W_i = mix(1, lum(c_i), 0.6) w_i^7, normalised, then the gain of contrast r (k = log(1 - r) / log 0.5)
     unless r == 0.5, normalised again; result = sum W_i c_i. */
/* 0.9.6 splat (all renderers, see arc_soft.c splat()): the mesh's texture, sampled at the mesh uv, gives the weights
   w (rgba, the first N used); sum < 1e-4: layer 0 alone. Layer i is sampled from the array at world (x, z) x SCALE_i,
   repeating, trilinear. SHARP 0: b_i = w_i; else (height blend, layer alpha = height h_i) v_i = w_i + h_i SHARP for
   w_i > 0, d = 1 - 0.95 SHARP, b_i = max(v_i - (max v - d), 0) where w_i > 0. Colour = sum b_i layer_i.rgb / sum b_i,
   alpha 1; then vertex colour, detail, tint and light as usual. */
enum { ARC__MAT3_S0, ARC__MAT3_S1, ARC__MAT3_S2, ARC__MAT3_S3, ARC__MAT3_SHARP, ARC__MAT3_N, ARC__MAT3_CLIFFS };   /* 0.10.79 CLIFFS 1: steep ground is mapped from the side */
enum { ARC__MAT2_DMODE, ARC__MAT2_DSCALE, ARC__MAT2_DSTR, ARC__MAT2_DROT, ARC__MAT2_DCON, ARC__MAT2_BMODE, ARC__MAT2_BROT, ARC__MAT2_BCON,
       ARC__MAT2_MSCALE, ARC__MAT2_MTHR, ARC__MAT2_MSOFT, ARC__MAT2_MON, ARC__MAT2_BSCALE };
/* 0.8.8 BMODE 1: the colour texture plain but world-mapped; BSCALE > 0: the colour texture's uv = the face's world
   plane (as the detail's) x BSCALE. Hex or world-mapped colour sampling always repeats the texture (the cells and
   planes run past 0..1 whatever the texture's own addressing: GL sets GL_REPEAT for the batch, D3D11 picks the
   repeating sampler, the software renderer wraps). */
#define ARC__MAX_MIPS 16
#define ARC__MAX_LAYERS 64   /* 0.9.9: texture arrays up to 64 layers (splat uses the first 4) */
typedef struct {
    bool used, smooth, target, emap; int w, h; uint8_t *rgba;   /* target: render target (soft renderer draws into rgba) */
    int flags;                                            /* ARC_TEX_* */
    int levels; uint8_t *mip[ARC__MAX_MIPS]; int mw[ARC__MAX_MIPS], mh[ARC__MAX_MIPS];   /* mipmaps (level 0 = rgba) */
    /* 0.7.1: fmt = ARC_TEXFMT_* as stored on the GPU (BC*: uploaded compressed, rgba is NULL); gpu_bytes = its size;
       pending = the loader's serial while queued (a 1x1 transparent stand-in; arc_texture_size says 0 x 0) */
    int fmt; size_t gpu_bytes; uint32_t pending;
    /* 0.9.6 texture arrays (arc_texture_array): layers > 0, rgba NULL; layer_id: hidden CPU-only copies of the layers
       (rgba and mips, no GPU texture of their own; the software renderer samples them), freed with the array */
    int layers; uint32_t layer_id[ARC__MAX_LAYERS]; bool cpu_only;
    uint8_t avg[4];   /* 0.10.46: compressed on the GPU: its average colour (alpha 0 = not known) */
    uint8_t solid;    /* 0.10.67 (arc_cull.c) no holes in it: 0 not looked yet, 1 yes, 2 no */
    int vw, vh;   /* 0.9.8 --no-assets: the file's size (the pixels are a 1 x 1 stand-in); 0 = w, h */
} arc__tex_rec;
extern bool arc__no_assets;
/* 0.9.9 the packed instance flags (see arc__instance.extra) */
static inline int arc__ext_unlit(const float *e) { return (int)(e[2] + 0.5f) & 1; }
static inline float arc__ext_darken(const float *e) { return (float)(((int)(e[2] + 0.5f) >> 1) & 255) / 255.0f; }
static inline float arc__ext_char(const float *e) { return (float)(((int)(e[2] + 0.5f) >> 9) & 255) / 255.0f; }
static inline arc_v3 arc__sway(const float *wds, arc_v3 wp, const float *model, float ly, float k, float fl, float a) {   /* what ARC__SWAY_SRC adds to a vertex */
    float dx = wds[0], dz = wds[1], A = wds[2], ox = model[12], oy = model[13], oz = model[14], s = sqrtf(model[4] * model[4] + model[5] * model[5] + model[6] * model[6]);
    float hl = ly > 0 ? ly : 0, h = hl * s, own = ox * 1.3f + oz * 2.1f, g = 0.5f + 0.5f * sinf((ox * dx + oz * dz) * 0.21f - wds[4] + 1.7f * sinf((oz * dx - ox * dz) * 0.06f + wds[5]));
    float L = A * (0.35f + 0.75f * g + (0.15f + 0.2f * g) * sinf(wds[6] + own)), S = A * 0.2f * sinf(wds[6] + own * 1.7f + 1.0f), b = fabsf(k) * hl * h;
    arc_v3 r = arc_v3_make((dx * L - dz * S) * b, 0, (dz * L + dx * S) * b);
    if (k < 0) for (int i = 0; i < (int)wds[3]; i++) {
        const float *q = wds + 8 + i * 4; float ex = ox - q[0], ez = oz - q[2], l = sqrtf(ex * ex + ez * ez), f = arc_clampf(1 - l / q[3], 0, 1) * arc_clampf(2 - fabsf(oy - q[1]) / q[3], 0, 1);
        f = f * (2 - f); r.x += ex / arc_maxf(l, 0.001f) * f * h * 0.8f; r.z += ez / arc_maxf(l, 0.001f) * f * h * 0.8f;
    }
    r.y = -arc_minf((r.x * r.x + r.z * r.z) / arc_maxf(2 * h, 0.0001f), h * 0.6f);
    float j = fl * h * arc_clampf(a * 4 - 3, 0, 1) * (0.15f + A), w = wp.x * 2.3f + wp.y * 3.1f + wp.z * 2.9f;
    return arc_v3_make(wp.x + r.x + sinf(wds[7] + w) * j, wp.y + r.y + 0.6f * sinf(2 * wds[7] + w * 1.7f) * j, wp.z + r.z + cosf(wds[7] + w * 1.3f) * j);
}
static inline int arc__ext_dry(const float *e) { return ((int)(e[2] + 0.5f) >> 18) & 1; }   /* 0.10.77 */
static inline int arc__ext_nomask(const float *e) { return ((int)(e[2] + 0.5f) >> 17) & 1; }
static inline int arc__ext_addfog(const float *e) { return (int)(e[3] + 0.5f) & 1; }
static inline int arc__ext_fade(const float *e) { return ((int)(e[3] + 0.5f) >> 7) & 511; }   /* 0.10.80 */
static inline float arc__ext_deep(const float *e) { return (float)((int)(e[3] + 0.5f) >> 16) * 0.25f; }   /* 0.10.81 */
static inline int arc__ext_layer(const float *e) { return ((int)(e[3] + 0.5f) >> 1) & 63; }   /* 0.9.8 --no-assets (headless): loaded images keep their size, not their pixels */
void arc__tex_build_mips(arc__tex_rec *t);   /* CPU mip chain (box filter): the soft renderer samples it */

/* 0.7.1 block-compressed textures (arc_texc.c): .arct parsing and CPU decoders */
typedef struct {
    int fmt, w, h, levels, flags;            /* flags: 1 normal map, 2 zlib payload */
    const uint8_t *data; uint8_t *owned;     /* the blocks (owned: inflated here, else inside the file's bytes) */
    size_t bytes, off[ARC__MAX_MIPS]; int lw[ARC__MAX_MIPS], lh[ARC__MAX_MIPS];
} arc__ctex;
bool     arc__ctex_open(const uint8_t *d, size_t n, arc__ctex *t);
void     arc__ctex_free(arc__ctex *t);
size_t   arc__ctex_level_bytes(const arc__ctex *t, int level);
uint8_t *arc__ctex_decode(const arc__ctex *t, int level);           /* malloc'd RGBA of one level */
int      arc__bc_block_bytes(int fmt);
size_t   arc__bc_level_bytes(int fmt, int w, int h);
void arc__set_prefer_astc(int on);
const char *arc__asset_variant(const char *path, char *buf, size_t cap);   /* 0.10.22: x.astc.arct / .arcm where ASTC is the GPU's format */
bool     arc__bc_decode(int fmt, const uint8_t *data, size_t size, int w, int h, uint8_t *rgba);
void     arc__bc1_block(const uint8_t *b, uint8_t *out, bool four);
void     arc__bc4_block(const uint8_t *b, uint8_t *out, int stride);
void     arc__bc5_block(const uint8_t *b, uint8_t *out);
void     arc__bc7_block(const uint8_t *b, uint8_t *out);
/* a decoded image on its way to the GPU (made on any thread, uploaded on the main one) */
typedef struct {
    uint8_t *rgba; int w, h;                 /* RGBA8 (level 0) */
    bool comp; arc__ctex c;                  /* or blocks going to the GPU as they are */
    int nmips; uint8_t *mips[ARC__MAX_MIPS]; /* the software renderer: decoded levels 1.. of a compressed texture */
    /* 0.8.6 browser decoding (web, arc_app.browser_decode): src/src_n are the encoded JPEG/PNG bytes (not owned: the
       loader keeps the file until the image is finished; ARC's own decoder falls back to them), web the platform's
       decode job while it runs (web_done: decoded, the GPU takes it straight from the browser's image) */
    const uint8_t *src; size_t src_n; int web; bool web_done;
} arc__img;
bool arc__img_decode(const uint8_t *d, size_t n, int flags, arc__img *o);   /* thread-safe; d must outlive o if o->comp */
/* 0.8.6: as arc__img_decode, but a JPEG/PNG the browser can decode is only sniffed (o->src set, w/h from its header) */
bool arc__img_decode_or_defer(const uint8_t *d, size_t n, int flags, arc__img *o, bool defer);
/* 0.8.6: 1 JPEG / 2 PNG that the browser may decode exactly enough (no EXIF turn, 8-bit PNG, no colour profile...),
   else 0; *alpha: may be see-through (PNG with alpha or tRNS); w/h from the header. Any thread. */
int  arc__img_browser_type(const uint8_t *d, size_t n, bool *alpha, int *w, int *h);
/* 0.8.6 the platform's asynchronous image decoder (the browser on the web; NULL elsewhere). Main thread only. */
typedef struct {
    int  (*start)(const uint8_t *d, size_t n, int type, bool alpha);   /* type 1 JPEG / 2 PNG: a job > 0, or 0 (not taken) */
    int  (*poll)(int job, int *w, int *h);                             /* 0 decoding, 1 decoded, -1 failed */
    bool (*pixels)(int job, uint8_t *rgba, int w, int h);              /* the decoded RGBA8, top row first */
    void (*release)(int job);
    const char *name;                                                  /* "createImageBitmap", ... (logs) */
} arc__imgdec;
extern const arc__imgdec *arc__imgdec_hook;    /* tests: a stand-in decoder (NULL: the platform's) */
const arc__imgdec *arc__imgdec_get(void);      /* the decoder in use for queued loads, or NULL (ARC decodes) */
extern int arc__webimg_stats[4];               /* decoded by the browser, uploaded straight to the GPU, fell back to ARC, read back as bytes */
void arc__img_free(arc__img *o);
extern bool arc__no_ctex;                     /* --no-compressed-textures: always decode on the CPU */
/* a parsed .arcm / .axm (thread-safe), built into a mesh on the main thread */
typedef struct arc__mesh_data {
    bool axm; uint32_t flags; int vc, ic;
    arc_vertex *v; uint32_t *idx; uint8_t *skin;
    bool has_tex, tex_bad; arc__img tex;
    bool has_mat; arc_material mat; bool map_bad[3]; arc__img maps[3];
    bool has_glow, glow_bad; arc__img glow;   /* 0.10.15 the mesh's glow mask (a trailing GLOW block) */
    char part_name[32]; float see;            /* 0.10.61 from its PART block */
    struct arc__morph *morph;                 /* 0.10.64 from an MRPH block */
    struct arc__mesh_data *next;              /* 0.10.61 the file's next part (malloc'd) */
    char err[360];
} arc__mesh_data;
#define ARC__MAX_FILE_PARTS 64
uint32_t arc__mesh_first_part(uint32_t id);   /* 0.10.61 the first further part of a mesh, 0 = none (or it is a part itself); then arc__meshes[p].part_next */
void     arc__mesh_extent(uint32_t id, arc_v3 *lo, arc_v3 *hi);   /* the bounds with its parts */
bool     arc__mesh_parse(const uint8_t *d, size_t n, const char *name, arc__mesh_data *o);
bool     arc__mesh_parse_ex(const uint8_t *d, size_t n, const char *name, arc__mesh_data *o, bool defer);   /* 0.8.6: defer = leave JPEG/PNG maps to the browser (o->tex.src ...) */
void     arc__mesh_data_free(arc__mesh_data *o);
/* the loader's side of the graphics and audio records (main thread) */
uint32_t arc__tex_reserve(int flags, uint32_t serial);
bool     arc__tex_finish(uint32_t id, uint32_t serial, arc__img *img);   /* false: dropped (destroyed meanwhile) or failed */
void     arc__tex_fail(uint32_t id, uint32_t serial);
uint32_t arc__mesh_reserve(uint32_t serial);
bool     arc__mesh_finish(uint32_t id, uint32_t serial, arc__mesh_data *md, const char *name);
void     arc__mesh_fail(uint32_t id, uint32_t serial);
uint32_t arc__sound_reserve(void);
const char *arc__sound_decode(const uint8_t *d, size_t n, int16_t **pcm, int *frames, int *channels, int *rate);   /* NULL = ok, else why not */
void     arc__sound_finish(uint32_t id, int16_t *pcm, int frames, int channels, int rate);
uint32_t arc__music_reserve(void);
bool     arc__music_finish(uint32_t id, const uint8_t *data, size_t n);
void     arc__music_fail(uint32_t id);
void     arc__decoders_warm(void);           /* fill the decoders' lazy tables before worker threads start */
/* the load queue (arc_load.c) */
enum { ARC__LOAD_TEXTURE = 1, ARC__LOAD_MESH, ARC__LOAD_SOUND, ARC__LOAD_MUSIC, ARC__LOAD_PACK /* 0.8.6 */ };
bool     arc__load_queueing(void);                                    /* inside arc_load_begin / end */
uint32_t arc__load_queue(int kind, const char *path, int flags);       /* the reserved id, 0 if the file is missing */
bool     arc__load_frame(void);                                       /* each frame: upload; true while ticks wait */
void     arc__load_shutdown(void);
uint32_t arc__load_queue_pack(int pack);                              /* 0.8.6: a fetched pack as an item of the open group */
uint32_t arc__load_group_open(void);                                  /* 0.8.6: the group being queued, or 0 */
extern bool arc__webimg_bytes;                /* 0.8.6 --browser-decode=bytes */
/* 0.8.6 packs fetched on demand (arc_webload.c). A fetcher downloads a pack (the browser's fetch + Cache API on the
   web; tests use a stand-in; NULL elsewhere: packs are read from disk at once) */
typedef struct {
    int  (*start)(const char *url, const char *cache_key);            /* a job > 0, or 0; cache_key NULL: no cache */
    int  (*poll)(int job, long long *got, long long *total);          /* 0 downloading, 1 done, -1 failed */
    uint8_t *(*take)(int job, size_t *size);                          /* done: the bytes (malloc'd, the caller frees) */
    void (*release)(int job);
    int  (*from_cache)(int job);                                      /* 1: the bytes came from the cache */
} arc__fetcher;
extern const arc__fetcher *arc__fetcher_hook;  /* tests: a stand-in (NULL: the platform's) */
int  arc__pack_find(const char *name);                                /* the pack table's index, or -1 */
int  arc__pack_for_file(const char *path, long long *size);           /* manifest: the pack (index) holding a file not mounted yet, or -1 */
int  arc__pack_poll(int pack, long long *got);                        /* ARC_PACK_*; *got: bytes so far */
bool arc__pack_finish(int pack);                                      /* mount a downloaded pack (main thread) */
long long arc__pack_bytes(int pack);                                  /* its size from the manifest (0: unknown) */
const char *arc__pack_name(int pack);
bool arc__pack_cache_key(const char *name, const char *hash, char *out, size_t cap);   /* "<name>?arc=<hash>"; false: no hash, no caching */
bool arc__pack_manifest_text(const char *text);                       /* tests: use this text as arc_packs.txt */
bool arc__pack_mount_owned(uint8_t *data, size_t size, const char *name);   /* takes the malloc'd bytes */
void arc__webload_reset(void);                                        /* tests: forget packs fetched and the manifest */
const struct arc__threads *arc__load_threads(void);                   /* the platform's, or NULL */
void     arc__draw_loading(float progress);
int  arc__gfx_push_bones(const float *rows, int count);   /* this frame's skinning matrices; first index or -1 */

extern arc__mesh_rec arc__meshes[ARC__MAX_MESHES];
extern arc__tex_rec  arc__textures[ARC__MAX_TEXTURES];

/* ---- raw input written by platforms ---- */
typedef struct {
    uint8_t keys[ARC_KEY_COUNT / 8];   /* bitset */
    float mx, my, wheel;
    float axes[ARC_AXIS_COUNT];
    uint8_t flags;                     /* ARC__IN_* */
    char text[31];                     /* UTF-8 typed this tick, zero-terminated */
    /* 0.10.5 every pad: connected slots, buttons (bit k - ARC_PAD_A), axes. keys/axes/flags above mirror the first one */
    uint32_t padmask;
    uint32_t pbtn[ARC_MAX_PADS];
    float pax[ARC_MAX_PADS][ARC_AXIS_COUNT];
    /* 0.10.11 (replay format 4) the fingers down this tick, in the order they went down: small id, window pixels now
       and where it started (whole pixels). Pressed / released come from comparing two ticks' lists. */
    uint8_t tcount, tpad[3];
    struct { uint8_t id, pad; int16_t x, y, sx, sy; } touch[ARC_TOUCH_MAX];
} arc__input_snap;
enum { ARC__IN_TOUCH = 1, ARC__IN_PAD = 2 };
void arc__input_key(arc_key k, bool down);       /* platform -> raw state */
void arc__input_char(uint32_t codepoint);
void arc__input_axis(arc_axis a, float v);
void arc__input_pad(bool connected);
/* 0.10.5 platforms: pad slots (0..ARC_MAX_PADS-1) */
void arc__input_pad_slot(int slot, bool connected);
void arc__input_pad_button(int slot, arc_key button, bool down);
void arc__input_pad_axis(int slot, arc_axis a, float v);
int arc__joint_part(const char *name);
/* 0.10.8 levels (arc_level.c) and the editor's use of them */
bool arc__level_hot_reload(uint32_t id, const char *path);
size_t arc__level_object_line(const arc_level *l, int layer, int i, char *out, size_t cap);
int arc__level_object_insert_line(arc_level *l, int layer, int at, const char *line);
void arc__editor_level_reloaded(arc_level *l);
int arc__hint_count(const char *key);
extern bool arc__post_nan;           /* 0.10.12 `post nan on`: non-finite scene pixels show magenta before the post chain */
extern int  arc__post_nan_count;     /* non-finite scene pixels the software renderer found this frame */   /* 0.10.9: times a hint was asked for (printed once) */
void arc__frame_keep(void);   /* 0.10.9: the recording kept (immediate mode), not added to */
uint32_t arc__frame_target(void);   /* 0.10.7: the render target 2D and markers go into now, for `frame` (0 = screen or viewport) */
void arc__frame_target_name(uint32_t id, char *out, size_t n);   /* its name, or "#id" */   /* 0.10.6: the ARC_PART_* a joint name paints as */
uint8_t *arc__replay_widen(const uint8_t *d, size_t size, size_t *out);   /* 0.10.5 replay format 2 (0.10.11: or 3) -> current (tests) */
void arc__input_touch_mode(bool on);
bool arc__touch_pad_finger(long long finger, int phase, float x, float y);   /* 0.10.96: the on-screen gamepad had it: nothing else is to see it */
void arc__touch_pad_frame(void); void arc__touch_pad_clear(void); void arc__touch_pad_render(void);
void arc__input_touch(long long finger, int phase, float x, float y);   /* 0.10.11 platforms: phase 0 down, 1 move, 2 up / cancel; finger = the platform's id */

void arc__input_mouse(float x, float y);
void arc__input_mouse_rel(float dx, float dy);   /* captured mouse: movement added to the (unbounded) position */
void arc__input_wheel(float steps);
void arc__input_clear(void);                     /* focus lost */
void arc__input_focus(bool on);                  /* 0.10.55: the window has the focus (rumble only then) */
void arc__rumble_get(int pad, float *low, float *high);   /* self-tests: what the motors are asked for now, the setting included */
void arc__rumble_tick(float dt);

/* ---- core <-> platform ---- */
typedef struct {
    const char *name;
    bool (*init)(const arc_app *app, int w, int h);       /* create window + backend */
    void (*poll)(void);                                   /* pump events into arc__input_* */
    void (*present)(void);
    void (*shutdown)(void);
    double (*time)(void);                                 /* seconds, monotonic */
    void (*sleep)(double seconds);
    /* optional (NULL = not supported / use the core's default) */
    void (*set_icon)(const uint8_t *rgba, int w, int h);
    void (*toggle_fullscreen)(void);
    bool (*fullscreen)(void);
    bool (*save)(const char *key, const void *data, size_t size);          /* default: files in the data folder */
    uint8_t *(*load)(const char *key, arc_arena *a, size_t *size_out);
    bool (*save_remove)(const char *key);
    /* 0.6.7 mouse look: capture (hide and hold the pointer; report movement with arc__input_mouse_rel) or let go.
       The platform drops it while the window is out of focus and takes it back on return. captured: in effect now */
    void (*mouse_capture)(bool on);
    bool (*mouse_captured)(void);
    /* 0.7.1 threads for background loading (optional: NULL = load on the main thread, a slice each frame) */
    const struct arc__threads *threads;
    /* 0.10.26: the label printed on a key on this keyboard layout (UTF-8, NULL = not known): arc_key_label */
    const char *(*key_label)(arc_key k);
    /* 0.10.27: captured mouse movement is raw (no pointer acceleration): arc_mouse_raw */
    bool (*mouse_raw)(void);
    /* 0.10.28: window size and screen modes; NULL = not on this platform. display_modes writes up to max raw modes
       (core sorts and removes repeats) */
    bool (*window_set_size)(int w, int h);
    int (*display_modes)(arc_display_mode *out, int max);
    arc_display_mode (*display_current)(void);
    bool (*fullscreen_mode)(int w, int h, int hz);
    void (*set_vsync)(bool on);   /* 0.10.29 */
    void (*pad_rumble)(int pad, float low, float high);   /* 0.10.55: both motors from now on, 0..1; asked again within half a second while it goes on */
    bool (*open_url)(const char *url);   /* 0.10.73: a checked http(s) or mailto address, to the player's browser */
    int (*mic)(int want);   /* 0.10.86: 1 open the microphone, 0 let go of it, -1 how is it: an arc_mic_state. What it hears goes to arc__mic_push */
} arc__platform;
void arc__mic_push(const float *mono, int frames, int rate);   /* from any one thread */
void arc__mic_tick(float dt); void arc__mic_dump(arc_json *j); void arc__mic_shutdown(void); void arc__mic_test_open(void);
int  arc__plat_mic(int want);
void arc__talk_push(int lane, const float *x, int n); float arc__talk_queued(int lane); void arc__talk_clear(int lane); void arc__talk_gain(int lane, float volume, float pan);   /* 0.10.87 arc_audio.c */
/* 0.10.26 physical keys: on Windows and Linux, letters, digits and punctuation from the key's position (a PC set-1
   scan code, the same numbers as Linux evdev key codes for this block of the keyboard) instead of the layout */
extern bool arc__fs_want;                       /* 0.10.49: Alt+Enter or F11 went down: arc__frame switches full screen */
extern bool arc__physical_keys;
arc_key arc__key_from_scancode(unsigned sc);   /* ARC_KEY_NONE for keys that don't depend on the layout */
int     arc__scancode_of(arc_key k);           /* the reverse; 0 = none */
typedef struct arc__threads {
    void *(*start)(void (*fn)(void *), void *arg);   /* NULL on failure */
    void  (*join)(void *thread);
    void *(*lock_create)(void);
    void  (*lock)(void *l);
    void  (*unlock)(void *l);
    void  (*lock_destroy)(void *l);
    void *(*cond_create)(void);
    void  (*wait)(void *cond, void *l);              /* l locked by the caller */
    void  (*wake_all)(void *cond);
    void  (*cond_destroy)(void *cond);
    int   (*cpus)(void);
} arc__threads;

/* 0.12.0 jobs (arc_jobs.c). ARC__JOB_BAD("drawing"): true inside a job, and says so once; costs one look at a number otherwise */
extern volatile long arc__jobs_live;
const arc__threads *arc__job_threads(void);   /* arc.c; NULL on the web */
bool arc__in_job(void);
bool arc__job_bad(const char *what);
int  arc__job_errors(void);
void arc__jobs_lock(void);
void arc__jobs_unlock(void);
void arc__jobs_cores(int n);
void arc__jobs_shutdown(void);
void arc__flow_tick(void);               /* arc_flow.c: maps waiting under a budget */
#define ARC__JOB_BAD(what) (arc__jobs_live && arc__job_bad(what))

extern const arc__backend *arc__gfx;     /* active render backend */
void arc__spatial_stats_line(void);       /* 0.10.34 `stats` */
extern int arc__max_inst;                /* 0.10.29 mesh instances a frame (arc_app.max_instances) */
extern bool arc__taa_live;               /* 0.10.69 every frame is drawn, so pictures can be joined (a window, or --render-all) */
extern int arc__lamp_tiles;
void arc__day_json(arc_json *j);
void arc__weather_json(arc_json *j);
void arc__weather_frame(void);
extern int arc__wx_drops, arc__wx_rings;
uint32_t arc__lod_mesh(uint32_t base, int level);   /* 0.10.80 (tests) */
bool arc__inverse_d(const float *m, double *out);   /* 0.10.69 a 4 x 4 matrix's inverse, in doubles; false: it has none */
double arc__seconds(void); float arc__prof_ms(const char *zone);   /* 0.10.69 for bench/bench.c: the clock; a profiler zone's time in the last frame */
extern int arc__mat_sent, arc__mat_same;   /* 0.11.9 batches whose material was sent to the GPU in this frame, and those that had the one before them (OpenGL, Direct3D 11) */
extern bool arc__wait_shaders;   /* 0.11.7 wait for a short shader to be made instead of drawing with the whole one meanwhile (tests, the benchmark) */
extern bool arc__full_shaders; extern int arc__short_n;   /* 0.11.6 never use the short mesh shaders; batches drawn with one in this frame (Direct3D 11) */
extern bool arc__gpu_timing; extern float arc__gpu_ms; extern char arc__gpu_name[128];   /* 0.10.69 set by the GPU backends */
extern bool arc__vsync_on;               /* 0.10.29 vsync wanted (the platform reads it at start; arc_set_vsync) */
extern int arc__max_v2;                  /* 0.10.13 2D vertices a frame (arc_app.max_2d_vertices) */
extern int arc__msaa;                    /* screen samples asked for (arc_app.msaa or --msaa N), read by GPU backends */
extern int arc__depth_mode;              /* 0.7.2: ARC_DEPTH_* (arc_app.depth_mode or --depth-mode), set before the backend starts */
extern bool arc__depth_precise;          /* set by the backend: reversed with float depth and a 0..1 clip range */
void arc__depth_mode_set(int mode);      /* tests: switch the mode from the next pass on (the software renderer only:
                                            GPU backends make their depth buffers for the mode at start) */
extern float arc__dpi;                   /* web hidpi: pixels per CSS pixel */
extern bool arc__quit_requested;

/* core */
int   arc__startup(int argc, char **argv, const arc__platform *plat);  /* parse args, call init */
bool  arc__frame(void);              /* run one frame (ticks + draw); false when it is time to exit */
void  arc__shutdown(void);
void  arc__agent_push(const char *text);   /* queue agent commands ('a; b; c') */
void  arc__set_size(int w, int h);
int   arc__run(int argc, char **argv, const arc__platform *plat);      /* full loop for native platforms */
double arc__plat_time(void);

/* particles (arc_fx.c) */
void arc__fx_tick(float dt);
void arc__popups_tick(float dt);   /* 0.10.14 */
void arc__popups_render(void);
size_t arc__fx_state(arc_writer *w); bool arc__fx_state_read(arc_reader *r, bool commit);
size_t arc__decal_state(arc_writer *w); bool arc__decal_state_read(arc_reader *r, bool commit);   /* 0.7, after the UI's */
void arc__fx_reset(void);
void arc__scene_after_draw(void);                       /* arc_scene.c: the `cells draw` overlay */
bool arc__scene_command(int argc, const char **argv);   /* `cells`, `lod` */
extern volatile float arc__audio_mix_ms;                /* arc_core.c: frame budget, the mixer's share */
extern int arc__draw_cell;           /* 0.7.1: the cell meshes are tagged with (arc_set_draw_cell); 0 = none */
void arc__fx_shutdown(void);
void arc__bill_shutdown(void);
extern float arc__frame_alpha;
/* 0.10.80 the clock of what only moves on the screen (wind, water, clouds, haze): between the last two ticks, as draw(alpha) is, so it is smooth on screens
   faster than the ticks. Headless and when a tick was just run: arc_time() */
extern double arc__hold_time;            /* 0.11.6 tests: above 0, what is drawn stands still at this time */
static inline double arc__draw_time(void) { if (arc__hold_time > 0) return arc__hold_time; double t = arc_time() + ((double)arc__frame_alpha - 1) * (double)arc_dt(); return t > 0 ? t : 0; }

/* UI (arc_ui.c) */
void arc__ui_tick_begin(void);
void arc__ui_tick_end(void);
void arc__ui_render(void);
void arc__ui_print(void);
void arc__ui_panels_json(arc_json *j);   /* 0.10.12 frame.ui_panels */
/* 0.9.0 hints: print `ARC hint <text>` once per key (a likely mistake and its fix) */
enum { ARC__PHASE_INIT = 1, ARC__PHASE_TICK = 2, ARC__PHASE_DRAW = 3 };
extern int arc__phase;
void arc__hint(const char *key, const char *fmt, ...);
void arc__ui_json(arc_json *j, const char *key);
/* 0.9.0 the frame description (`frame` command): record 2D text, sprites and rects while on; then describe the last
   rendered frame as JSON (meshes on screen with names and boxes, texts, sprites, rects, lights, camera, UI) */
void arc__frame_record(bool on);
void arc__frame_json(arc_json *j);
bool arc__ui_find(const char *label, float *cx, float *cy);
/* 0.7.2 developer tools: the tile editor (arc_editor.c) and what it needs from the core */
bool arc__editor_tick(void);                    /* in the tick, before the game's: true = skip the game's tick */
void arc__editor_render(void);
size_t arc__editor_state(arc_writer *w);
bool arc__editor_state_read(arc_reader *r, bool commit);
void arc__editor_command(int argc, const char **argv);
void arc__editor_dump_json(arc_json *j);
/* 0.10.89 scenes (arc_scenefile.c) and their editor (arc_sceneedit.c) */
#define ARC__SCENE_EDIT_MAGIC 0x31454353u       /* "SCE1": in a saved state while it was open */
int arc__scene_herds(const arc_scene *s, arc_fauna_group *out, float *yaw, int max);   /* marks them as looked after: arc_scene_draw leaves them out */
uint32_t arc__scene_herds_hash(const arc_scene *s);
bool arc__scene_hot_reload(uint32_t id, const char *path);
bool arc__scene_edit_tick(void);                /* true = the game's tick is held */
void arc__scene_edit_draw_begin(void); void arc__scene_edit_draw_end(void);
void arc__scene_edit_draw(const arc_scene *s);
void arc__scene_edit_render(void);
bool arc__scene_edit_hides(const arc_scene *s, int id);
size_t arc__scene_edit_state(arc_writer *w); bool arc__scene_edit_state_read(arc_reader *r, bool commit);
bool arc__scene_edit_begun(void);
int  arc__scene_edit_models(void);
void arc__scene_edit_command(int argc, const char **argv);
void arc__scene_edit_dump_json(arc_json *j);
void arc__scene_edit_gone(const arc_scene *s);
void arc__scene_edit_reloaded(arc_scene *s);
bool arc__dev_keys(void);                       /* dev keys on (arc_app.dev_keys or --dev) */
bool arc__sim_replaying(void);                  /* a replay or a silent re-simulation is running: no files written */

typedef struct { FILE *f; int w, h; double delay_acc; double delay_cs; } arc__gif;   /* arc_gif.c: animated GIFs for agents */
bool arc__gif_begin(arc__gif *g, const char *path, int w, int h, double delay_cs);
void arc__gif_frame(arc__gif *g, const uint8_t *rgba);
bool arc__gif_end(arc__gif *g);

/* hot reload of assets (arc_core.c watches, the loaders reload in place) */
bool arc__lg_air(arc_v3 p, bool linear, float out[3]);   /* 0.10.54, arc_lightgrid.c: the light grid's light in the air at a point, all round */
extern arc__shader_rec arc__shaders[ARC__MAX_SHADERS];   /* 0.10.52 */
arc__shader_rec *arc__sh_get(uint32_t id);               /* NULL: gone or never compiled */
void arc__sh_uniforms(const arc__shader_rec *S, const float args[4], const arc__pass *P, bool gl, float out[44]);
char *arc__sh_text(const arc__shader_rec *S, int stage, bool hlsl);
void arc__sh_screen_uniforms(const arc__shader_rec *S, const arc__pass *P, bool gl, int w, int h, float out[64]);   /* 0.10.58 full-screen shaders */
char *arc__sh_screen_text(const arc__shader_rec *S, bool hlsl);
void arc__sh_screen_run(arc__shader_rec *S, const arc__pass *P, const uint8_t *src, uint8_t *dst, int w, int h, float (*depth)(int, int), void (*tex)(const arc__tex_rec *, float, float, float, float *));
int  arc__sh_screens(const float *post, uint32_t ids[ARC_POST_SHADERS], bool *depth);   /* those of a pass that can run */
void arc__sh_bind(arc__shader_rec *S, const float args[4], const arc__pass *P, void (*tex)(const arc__tex_rec *, float, float, float, float *));
void arc__sh_vertex(arc__shader_rec *S, arc__sh_point *q);
bool arc__sh_surface(arc__shader_rec *S, arc__sh_point *q, float uv_ratio);
bool arc__sh_compile(arc__shader_rec *S, const char *src, char *err, size_t errn);
bool arc__shader_reload(uint32_t id, const char *path);
void arc__sh_frame_json(arc_json *j);
void arc__haze_json(arc_json *j); void arc__quality_json(arc_json *j); void arc__quality_force(const char *v); void arc__quality_frame(double seconds, double now);   /* 0.11.3 */
void arc__sh_command(int argc, const char **argv);
enum { ARC__HOT_TEXTURE = 1, ARC__HOT_MESH, ARC__HOT_ANIM, ARC__HOT_SOUND, ARC__HOT_LEVEL, ARC__HOT_SHADER, ARC__HOT_SCENE };
void arc__hot_watch(int kind, uint32_t id, const char *path);
void arc__hot_watch_ex(int kind, uint32_t id, const char *path, bool from_pack);   /* 0.7.1: a file the loader read */
/* 0.7.1: thread-safe reads for the loader (packs first, like arc_file_read): malloc'd, NUL-terminated */
uint8_t  *arc__file_read_alloc(const char *path, size_t *size_out, bool *from_pack);
long long arc__file_size(const char *path, bool *from_pack);          /* -1 if missing */
bool arc__mesh_reload(arc_mesh old, const char *path);
bool arc__texture_reload(arc_texture t, const char *path);
bool arc__anim_replace(arc_anim old, arc_anim fresh);
bool arc__sound_reload(arc_sound old, const char *path);

/* graphics front end */
bool  arc__gfx_init(const arc__backend *backend, int w, int h);
void  arc__gfx_begin(void);
void  arc__gfx_end(bool render);     /* builds frame data and calls backend->render */
void  arc__gfx_end_offscreen(void);
bool  arc__gfx_render_last(void);    /* draw the last built frame again (to the screen too) */  /* immediate mode, a frame nobody sees: only render-target passes run */
void  arc__gfx_shutdown(void);
bool  arc__gfx_has_frame(void);
uint8_t *arc__gfx_read_frame(int *w, int *h);   /* last rendered frame, malloc'd RGBA */
void  arc__gfx_count_tick_ms(float ms);
void  arc__gfx_set_clear(uint32_t rgb);
void  arc__stats_frame_ms(float ms, float cpu_ms);
bool  arc__png_write(const char *path, const uint8_t *rgba, int w, int h);
bool  arc__image_write(const char *path, const uint8_t *rgba, int w, int h);   /* .jpg/.jpeg -> JPEG, else PNG */
uint8_t *arc__png_read(const uint8_t *data, size_t size, int *w, int *h, arc_arena *a);
uint8_t *arc__qoi_read(const uint8_t *data, size_t size, int *w, int *h, arc_arena *a);
uint8_t *arc__inflate(const uint8_t *src, size_t n, size_t expect, size_t *out_n);   /* zlib stream -> malloc'd bytes */
bool arc__mo_vertices(uint8_t *dst, size_t count, size_t stride, const uint8_t *src, size_t n);   /* 0.10.23: meshopt vertex codec v0/v1 */
bool arc__mo_indices(uint32_t *dst, size_t count, const uint8_t *src, size_t n);                   /* 0.10.23: meshopt triangle codec */
uint8_t *arc__unzstd(const uint8_t *src, size_t n, size_t expect, size_t *out_n);    /* 0.10.20: Zstd frames -> malloc'd bytes (expect > 0: the most it may make) */
uint8_t *arc__jpeg_read(const uint8_t *data, size_t size, int *w, int *h);   /* malloc'd RGBA, NULL if not a baseline JPEG */
uint8_t *arc__jpeg_read_max(const uint8_t *data, size_t size, int *w, int *h, int max_side);   /* 0.8.3: reduced while still >= max_side */
extern const uint8_t arc__font8x8[96][8];

/* audio */
void  arc__audio_init(int rate);
void  arc__audio_mix(float *stereo_out, int frames);    /* called by platform audio thread/callback */
int   arc__audio_rate(void);
void  arc__audio_tick(void);
extern bool arc__audio_silent;                         /* re-simulating after a seek: no new sounds */                            /* after every tick: positional voices follow the listener */

/* backends */
/* Opus decoder (arc_opus.c, 0.10.24): Ogg Opus with CELT packets (the music mode), mono or stereo, 48 kHz */
typedef struct arc__opus arc__opus;
size_t  arc__opus_state_size(void);
bool    arc__opus_open(arc__opus *o, const uint8_t *data, size_t size);   /* data must outlive the decoder */
void    arc__opus_rewind(arc__opus *o);
int     arc__opus_read(arc__opus *o, float *pcm, int frames);           /* interleaved; 0 at the end, -1 damaged */
int     arc__opus_read_s16(arc__opus *o, int16_t *pcm, int frames);
int     arc__opus_channels(const arc__opus *o);
int64_t arc__opus_length(const arc__opus *o);                           /* frames after the pre-skip */
/* MP3 decoder (arc_mp3.c) */
typedef struct arc__mp3 arc__mp3;
size_t  arc__mp3_state_size(void);
bool    arc__mp3_open(arc__mp3 *m, const uint8_t *data, size_t size);   /* data must outlive the decoder */
void    arc__mp3_rewind(arc__mp3 *m);
int     arc__mp3_read(arc__mp3 *m, int16_t *out);   /* next frame, gapless-trimmed: samples per channel, -1 at end */
int     arc__mp3_channels(const arc__mp3 *m);
int     arc__mp3_rate(const arc__mp3 *m);
int64_t arc__mp3_length(const arc__mp3 *m);           /* samples per channel, -1 if unknown */
void    arc__mp3_set_native_channels(arc__mp3 *m, bool on);   /* tests: frames keep their own channel count */
int     arc__mp3_frame_channels(const arc__mp3 *m);
int16_t *arc__qoa_decode_all(const uint8_t *d, size_t n, int *channels, int *rate, int *frames);   /* free() the result */
extern const arc__backend arc__backend_soft;
#if defined(ARC_GL)
extern const arc__backend arc__backend_gl;
#endif
#if defined(ARC_D3D11)
extern const arc__backend arc__backend_d3d11;
#endif
extern const arc__platform arc__platform_headless;

/* misc */
#if defined(_MSC_VER)
#include <intrin.h>
#define ARC__BARRIER() _ReadWriteBarrier()
#else
#define ARC__BARRIER() __sync_synchronize()
#endif
void *arc__xalloc(size_t size);       /* malloc that aborts with a message */
#define ARC__COUNTOF(a) ((int)(sizeof(a) / sizeof((a)[0])))

static inline void arc__unpack_rgb(uint32_t c, float out[4]) {
    out[0] = ((c >> 16) & 0xFF) / 255.0f; out[1] = ((c >> 8) & 0xFF) / 255.0f; out[2] = (c & 0xFF) / 255.0f;
    uint32_t a = c >> 24; out[3] = a ? (float)a / 255.0f : 1.0f;
}
/* 0xAARRGGBB (alpha 0 = opaque) -> bytes R,G,B,A in memory */
static inline uint32_t arc__to_abgr(uint32_t c) {
    uint32_t a = c >> 24; if (!a) a = 255;
    return (a << 24) | ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}
/* 0.10.0 action modules (arc_brain.c, arc_senses.c, arc_shots.c, arc_rig.c) */
void arc__brain_dump_json(arc_json *j); void arc__brain_command(int argc, const char **argv);
void arc__senses_dump_json(arc_json *j);
void arc__shots_json(arc_json *j);
void arc__rig_json(arc_json *j); void arc__rig_command(int argc, const char **argv, const arc_camera *game_cam);
const arc_camera *arc__rig_override(const arc_camera *game); void arc__rig_tick(void);
bool arc__ui_fit_start(int argc, const char **argv); int arc__ui_fit_ticks(void); void arc__ui_fit_before_tick(void); void arc__ui_fit_after_tick(void);   /* 0.10.1 */
const arc_touch *arc__touch_get(int i); bool arc__key_down(arc_key k); bool arc__key_pressed(arc_key k);
extern float arc__safe_insets[4];
extern float arc__ui_keyboard_px;   /* 0.11.0 how much of the picture's bottom the phone's keyboard covers */
bool arc__ui_typing(void);          /* a text field is being edited, or the game wants the keyboard (arc_show_keyboard) */
void arc__touch_pad_yield(void); bool arc__touch_pad_feeding(void);
size_t arc__shots_state(arc_writer *w); bool arc__shots_state_read(arc_reader *r, bool commit);
#endif

/* ARC custom shaders (0.10.52): a small shader language of ARC's own, compiled here, once, into
 *   - text for the GPU: the same functions for GLSL and HLSL (the preamble below hides the differences), put into ARC's
 *     mesh shaders at their hooks (ARC_USER in arc_gl.c and arc_d3d11.c), and
 *   - a small program for the CPU, run per vertex and per pixel by the software renderer (arc_soft.c),
 * so one source looks the same on Windows, Linux, the web and headless, and its mistakes are found and reported the same
 * way everywhere. The language is described in arc.h (custom shaders).
 *
 * One pass, no tree: each expression carries its text and the register its value lands in. Registers are floats, given out
 * for good (functions cannot recurse, so each has its own), literals sit in registers nobody writes. Nothing here can run
 * for long: loops have constant bounds and calls only go to functions defined above.
 *
 * 0.10.58: a shader with a screen() is a full-screen one (arc_post.shaders): a pixel shader of its own (arc__sh_text stage 3
 * and 4) over the finished picture, run by the backends after their post effects. */
#include "arc_internal.h"

#define SH_MAX_CODE 8192
#define SH_MAX_REGS 4096
#define SH_MAX_SYMS 256
#define SH_MAX_SRC  65536
enum { SH_VOID = 0, SH_F1, SH_F2, SH_F3, SH_F4, SH_BOOL };
/* registers with a fixed place: what the renderer gives and takes */
enum { SR_TIME = 0, SR_ARGS = 1, SR_CAM = 5, SR_UV = 8, SR_ORIGIN = 10, SR_LOCAL = 13, SR_VCOLOR = 16, SR_TINT = 20, SR_WORLD = 23, SR_VIEW = 26,
       SR_BASE = 29, SR_NORMAL = 32, SR_EMISSIVE = 35, SR_METALLIC = 38, SR_ROUGHNESS = 39, SR_OCCLUSION = 40, SR_ALPHA = 41, SR_UNLIT = 42, SR_POSITION = 43,
       SR_PARAMS = 46, SR_FREE = SR_PARAMS + ARC__SH_PARAMS * 4 };
typedef struct { uint8_t op, n, sa, sb, sc; uint16_t d, a, b, c; } sh_ins;   /* sa..sc: 0 = a scalar spread over n, 1 = a vector */
enum { OP_END, OP_MOV, OP_SWZ, OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_NEG, OP_NOT, OP_LT, OP_LE, OP_GT, OP_GE, OP_EQ, OP_NE, OP_AND, OP_OR, OP_SEL,
       OP_JZ, OP_JMP, OP_LOOP, OP_CALL, OP_RET, OP_DISCARD,
       OP_SIN, OP_COS, OP_TAN, OP_ASIN, OP_ACOS, OP_ATAN, OP_EXP, OP_EXP2, OP_LOG, OP_LOG2, OP_SQRT, OP_ABS, OP_SIGN, OP_FLOOR, OP_CEIL, OP_ROUND, OP_FRACT, OP_SAT,
       OP_MIN, OP_MAX, OP_POW, OP_STEP, OP_ATAN2, OP_CLAMP, OP_MIX, OP_SMOOTH,
       OP_LENGTH, OP_DIST, OP_DOT, OP_NORM, OP_REFLECT, OP_CROSS, OP_NOISE, OP_FBM, OP_HASH, OP_ROT, OP_HSV, OP_LUMA, OP_FRESNEL, OP_TEX, OP_SCENE, OP_DEPTH, OP_WORLD };

arc__shader_rec arc__shaders[ARC__MAX_SHADERS];
static int g_sh_serial;

/* what both languages are given before the shader's own functions. HLSL gets it with vec3 and so on defined as its own names */
const char arc__sh_pre_glsl[] =
    "uniform highp vec4 u_us[11];\n#define US_G\n";
const char arc__sh_pre_hlsl[] =
    "cbuffer US : register(b4) { float4 u_us[11]; };\n#define US_G static\n"
    "#define vec2 float2\n#define vec3 float3\n#define vec4 float4\n#define ivec3 int3\n#define mix lerp\n#define fract frac\n";
const char arc__sh_post_hlsl[] =
    "#undef US_G\n#undef vec2\n#undef vec3\n#undef vec4\n#undef ivec3\n#undef mix\n#undef fract\n";
const char arc__sh_lib[] =
    "US_G float ui_time; US_G vec4 ui_args; US_G vec3 ui_camera_pos; US_G vec2 ui_uv; US_G vec3 ui_origin; US_G vec3 ui_local_pos; US_G vec4 ui_vcolor; US_G vec3 ui_tint;\n"
    "US_G vec3 ui_world_pos; US_G vec3 ui_view; US_G vec3 ui_base; US_G vec3 ui_normal; US_G vec3 ui_emissive; US_G float ui_metallic; US_G float ui_roughness;\n"
    "US_G float ui_occlusion; US_G float ui_alpha; US_G float ui_unlit; US_G vec3 ui_position;\n"
    "vec2 ul_s2(float x) { return vec2(x, x); }\nvec3 ul_s3(float x) { return vec3(x, x, x); }\nvec4 ul_s4(float x) { return vec4(x, x, x, x); }\n"
#define UL1(T) \
    T " ul_mod(" T " a, " T " b) { return a - b * floor(a / b); }\n" \
    T " ul_round(" T " a) { return floor(a + 0.5); }\n" \
    T " ul_sign(" T " a) { return step(a * 0.0, a) - step(a, a * 0.0); }\n" \
    T " ul_sat(" T " a) { return clamp(a, 0.0, 1.0); }\n" \
    T " ul_sqrt(" T " a) { return sqrt(max(a, 0.0)); }\n" \
    T " ul_log(" T " a) { return log(max(a, 1e-30)); }\n" \
    T " ul_log2(" T " a) { return log2(max(a, 1e-30)); }\n" \
    T " ul_asin(" T " a) { return asin(clamp(a, -1.0, 1.0)); }\n" \
    T " ul_acos(" T " a) { return acos(clamp(a, -1.0, 1.0)); }\n" \
    T " ul_pow(" T " a, " T " b) { return pow(max(a, 1e-20), b); }\n" \
    T " ul_norm(" T " a) { return a / max(length(a), 1e-20); }\n"
    UL1("float") UL1("vec2") UL1("vec3") UL1("vec4")
#undef UL1
    "float ul_smooth(float a, float b, float x) { float d = b - a; float t = abs(d) < 1e-20 ? (x < a ? 0.0 : 1.0) : clamp((x - a) / d, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }\n"
    "vec2 ul_smooth(vec2 a, vec2 b, vec2 x) { return vec2(ul_smooth(a.x, b.x, x.x), ul_smooth(a.y, b.y, x.y)); }\n"
    "vec3 ul_smooth(vec3 a, vec3 b, vec3 x) { return vec3(ul_smooth(a.x, b.x, x.x), ul_smooth(a.y, b.y, x.y), ul_smooth(a.z, b.z, x.z)); }\n"
    "vec4 ul_smooth(vec4 a, vec4 b, vec4 x) { return vec4(ul_smooth(a.x, b.x, x.x), ul_smooth(a.y, b.y, x.y), ul_smooth(a.z, b.z, x.z), ul_smooth(a.w, b.w, x.w)); }\n"
    "float ul_atan2(float y, float x) { return abs(x) < 1e-20 ? (y > 0.0 ? 1.57079633 : y < 0.0 ? -1.57079633 : 0.0) : atan(y / x) + (x < 0.0 ? (y >= 0.0 ? 3.14159265 : -3.14159265) : 0.0); }\n"
    "uint ul_hu(ivec3 c) { uint h = (uint(c.x) * 73856093u) ^ (uint(c.y) * 19349663u) ^ (uint(c.z) * 83492791u); h = h ^ (h >> 13u); h = h * 0x5bd1e995u; h = h ^ (h >> 15u); return h; }\n"
    "float ul_h3(ivec3 c) { return float(ul_hu(c) & 0xFFFFFFu) / 16777215.0; }\n"
    "ivec3 ul_i3(vec3 p) { return ivec3(int(p.x), int(p.y), int(p.z)); }\n"
    "float ul_hash(vec3 p) { return ul_h3(ul_i3(floor(p))); }\n"
    "float ul_hash(vec2 p) { return ul_hash(vec3(p.x, p.y, 0.0)); }\n"
    "float ul_hash(float p) { return ul_hash(vec3(p, 0.0, 0.0)); }\n"
    "float ul_noise(vec3 p) {\n"
    "  vec3 fl = floor(p); vec3 f = p - fl; ivec3 i = ul_i3(fl); f = f * f * (3.0 - 2.0 * f);\n"
    "  float a = mix(ul_h3(i), ul_h3(i + ivec3(1, 0, 0)), f.x); float b = mix(ul_h3(i + ivec3(0, 1, 0)), ul_h3(i + ivec3(1, 1, 0)), f.x);\n"
    "  float c = mix(ul_h3(i + ivec3(0, 0, 1)), ul_h3(i + ivec3(1, 0, 1)), f.x); float d = mix(ul_h3(i + ivec3(0, 1, 1)), ul_h3(i + ivec3(1, 1, 1)), f.x);\n"
    "  return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);\n"
    "}\n"
    "float ul_noise(vec2 p) { return ul_noise(vec3(p.x, p.y, 0.0)); }\n"
    "float ul_fbm(vec3 p) { return ul_noise(p) * 0.5333333 + ul_noise(p * 2.0 + 17.0) * 0.2666667 + ul_noise(p * 4.0 + 43.0) * 0.1333333 + ul_noise(p * 8.0 + 91.0) * 0.0666667; }\n"
    "float ul_fbm(vec2 p) { return ul_fbm(vec3(p.x, p.y, 0.0)); }\n"
    "vec2 ul_rot(vec2 p, float a) { float c = cos(a); float s = sin(a); return vec2(c * p.x - s * p.y, s * p.x + c * p.y); }\n"
    "vec3 ul_hsv(vec3 c) { vec3 k = clamp(abs(fract(vec3(c.x + 1.0, c.x + 0.6666667, c.x + 0.3333333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0); return c.z * (1.0 + (k - 1.0) * c.y); }\n"
    "float ul_luma(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }\n"
    "float ul_fresnel(float p) { return ul_pow(1.0 - clamp(dot(ul_norm(ui_normal), ui_view), 0.0, 1.0), p); }\n";

/* ---- the CPU's side ---- */
static float sh_h3(int x, int y, int z) {
    uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)z * 83492791u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (float)(h & 0xFFFFFFu) / 16777215.0f;
}
static int sh_int(float f) { return f > -2.0e9f && f < 2.0e9f ? (int)f : 0; }   /* (NaN: 0) */
static float sh_noise(float x, float y, float z) {
    float fx = floorf(x), fy = floorf(y), fz = floorf(z); int i = sh_int(fx), j = sh_int(fy), k = sh_int(fz);
    x -= fx; y -= fy; z -= fz; x = x * x * (3 - 2 * x); y = y * y * (3 - 2 * y); z = z * z * (3 - 2 * z);
    #define SHN(a, b, c) sh_h3((int)((uint32_t)i + a), (int)((uint32_t)j + b), (int)((uint32_t)k + c))
    float a0 = SHN(0u, 0u, 0u), a1 = SHN(1u, 0u, 0u), b0 = SHN(0u, 1u, 0u), b1 = SHN(1u, 1u, 0u), c0 = SHN(0u, 0u, 1u), c1 = SHN(1u, 0u, 1u), d0 = SHN(0u, 1u, 1u), d1 = SHN(1u, 1u, 1u);
    #undef SHN
    float a = a0 + (a1 - a0) * x, b = b0 + (b1 - b0) * x, c = c0 + (c1 - c0) * x, d = d0 + (d1 - d0) * x;
    a += (b - a) * y; c += (d - c) * y; return a + (c - a) * z;
}
static float sh_fbm(float x, float y, float z) {
    return sh_noise(x, y, z) * 0.5333333f + sh_noise(x * 2 + 17, y * 2 + 17, z * 2 + 17) * 0.2666667f + sh_noise(x * 4 + 43, y * 4 + 43, z * 4 + 43) * 0.1333333f + sh_noise(x * 8 + 91, y * 8 + 91, z * 8 + 91) * 0.0666667f;
}
static float sh_pow(float a, float b) { return powf(a > 1e-20f ? a : 1e-20f, b); }
static float sh_smooth(float a, float b, float x) { float d = b - a, t = fabsf(d) < 1e-20f ? (x < a ? 0.0f : 1.0f) : arc_clampf((x - a) / d, 0, 1); return t * t * (3 - 2 * t); }
static void (*g_sh_tex)(const arc__tex_rec *t, float uv_ratio, float u, float v, float out[4]);   /* arc_soft.c's sampler */
static const arc__tex_rec *g_sh_t[ARC__SH_TEXTURES]; static float g_sh_uvr;
/* 0.10.58 the picture a screen() reads: 8-bit RGBA, what the depth buffer holds as window depth, and the way back to the world */
static struct { const uint8_t *px; int w, h; float (*depth)(int x, int y); float ivp[16], empty, nearest, eye[3]; } g_scr;
static int scr_at(float q, int n) { q *= (float)n; return q > 0 ? (q < (float)n ? (int)q : n - 1) : 0; }   /* (NaN: 0) */
static void scr_scene(float u, float v, float out[3]) {   /* smoothed, held at the edges */
    float x = arc_clampf(u * (float)g_scr.w - 0.5f, 0, (float)(g_scr.w - 1)), y = arc_clampf(v * (float)g_scr.h - 0.5f, 0, (float)(g_scr.h - 1));
    if (!(x >= 0)) x = 0;
    if (!(y >= 0)) y = 0;
    int x0 = (int)x, y0 = (int)y, x1 = arc_mini(x0 + 1, g_scr.w - 1), y1 = arc_mini(y0 + 1, g_scr.h - 1); float fx = x - (float)x0, fy = y - (float)y0;
    const uint8_t *a = g_scr.px + ((size_t)y0 * (size_t)g_scr.w + (size_t)x0) * 4, *b = g_scr.px + ((size_t)y0 * (size_t)g_scr.w + (size_t)x1) * 4;
    const uint8_t *c = g_scr.px + ((size_t)y1 * (size_t)g_scr.w + (size_t)x0) * 4, *d = g_scr.px + ((size_t)y1 * (size_t)g_scr.w + (size_t)x1) * 4;
    for (int i = 0; i < 3; i++) { float t = (float)a[i] + ((float)b[i] - (float)a[i]) * fx, m = (float)c[i] + ((float)d[i] - (float)c[i]) * fx; out[i] = (t + (m - t) * fy) / 255.0f; }
}
static void scr_un(float x, float y, float d, float o[3]) {
    const float *m = g_scr.ivp; float v[4]; d = d * 2 - 1; for (int i = 0; i < 4; i++) v[i] = m[i] * x + m[4 + i] * y + m[8 + i] * d + m[12 + i];
    float w = fabsf(v[3]) < 1e-20f ? 1e-20f : v[3]; for (int i = 0; i < 3; i++) o[i] = v[i] / w;
}
static void scr_world(float u, float v, float out[3]) {   /* as ul_world in the GPU's text */
    int x = scr_at(u, g_scr.w), y = scr_at(v, g_scr.h); float d = g_scr.depth ? g_scr.depth(x, y) : g_scr.empty;
    float nx = ((float)x + 0.5f) / (float)g_scr.w * 2 - 1, ny = 1 - ((float)y + 0.5f) / (float)g_scr.h * 2;
    if (fabsf(d - g_scr.empty) > 0) { scr_un(nx, ny, d, out); return; }
    float a[3], b[3], l = 0; scr_un(nx, ny, g_scr.nearest, a); scr_un(nx, ny, 0.5f, b); for (int i = 0; i < 3; i++) { b[i] -= a[i]; l += b[i] * b[i]; }
    l = sqrtf(l); if (l < 1e-20f) l = 1e-20f;
    for (int i = 0; i < 3; i++) out[i] = a[i] + b[i] / l * 100000.0f;
}
/* run from an entry to its end; false: the pixel was discarded */
static bool sh_run(const sh_ins *code, int pc, float *R) {
    int stack[32], sp = 0;
    for (;;) {
        const sh_ins *I = &code[pc++]; float *d = R + I->d; const float *a = R + I->a, *b = R + I->b, *c = R + I->c; int n = I->n;
        #define A a[i * I->sa]
        #define B b[i * I->sb]
        #define C c[i * I->sc]
        #define EACH(e) for (int i = 0; i < n; i++) d[i] = (e); break
        switch (I->op) {
        case OP_END: return true;
        case OP_DISCARD: return false;
        case OP_MOV: EACH(A);
        case OP_SWZ: { float t[4]; for (int i = 0; i < n; i++) t[i] = a[(I->b >> (i * 2)) & 3]; for (int i = 0; i < n; i++) d[i] = t[i]; break; }
        case OP_ADD: EACH(A + B);
        case OP_SUB: EACH(A - B);
        case OP_MUL: EACH(A * B);
        case OP_DIV: EACH(A / B);
        case OP_MOD: EACH(A - B * floorf(A / B));
        case OP_NEG: EACH(-A);
        case OP_NOT: d[0] = a[0] != 0 ? 0.0f : 1.0f; break;
        case OP_LT: d[0] = (a[0] < b[0]) ? 1.0f : 0.0f; break;
        case OP_LE: d[0] = (a[0] <= b[0]) ? 1.0f : 0.0f; break;
        case OP_GT: d[0] = (a[0] > b[0]) ? 1.0f : 0.0f; break;
        case OP_GE: d[0] = (a[0] >= b[0]) ? 1.0f : 0.0f; break;
        case OP_EQ: d[0] = (a[0] == b[0]) ? 1.0f : 0.0f; break;
        case OP_NE: d[0] = (a[0] != b[0]) ? 1.0f : 0.0f; break;
        case OP_AND: d[0] = (a[0] != 0 && b[0] != 0) ? 1.0f : 0.0f; break;
        case OP_OR: d[0] = (a[0] != 0 || b[0] != 0) ? 1.0f : 0.0f; break;
        case OP_SEL: { const float *s = a[0] != 0 ? b : c; int st = a[0] != 0 ? I->sb : I->sc; for (int i = 0; i < n; i++) d[i] = s[i * st]; break; }
        case OP_JZ: if (a[0] == 0) pc = I->d; break;
        case OP_JMP: pc = I->d; break;
        case OP_LOOP: { float *k = R + I->a; k[0] += 1; if (k[0] < b[0]) { k[1] += c[0]; pc = I->d; } break; }   /* k: count, value; b: how many; c: step */
        case OP_CALL: if (sp < 32) { stack[sp++] = pc; pc = I->d; } break;
        case OP_RET: if (!sp) return true; pc = stack[--sp]; break;
        case OP_SIN: EACH(sinf(A));
        case OP_COS: EACH(cosf(A));
        case OP_TAN: EACH(tanf(A));
        case OP_ASIN: EACH(asinf(arc_clampf(A, -1, 1)));
        case OP_ACOS: EACH(acosf(arc_clampf(A, -1, 1)));
        case OP_ATAN: EACH(atanf(A));
        case OP_EXP: EACH(expf(A));
        case OP_EXP2: EACH(exp2f(A));
        case OP_LOG: EACH(logf(arc_maxf(A, 1e-30f)));
        case OP_LOG2: EACH(log2f(arc_maxf(A, 1e-30f)));
        case OP_SQRT: EACH(sqrtf(arc_maxf(A, 0)));
        case OP_ABS: EACH(fabsf(A));
        case OP_SIGN: EACH(A > 0 ? 1.0f : A < 0 ? -1.0f : 0.0f);
        case OP_FLOOR: EACH(floorf(A));
        case OP_CEIL: EACH(ceilf(A));
        case OP_ROUND: EACH(floorf(A + 0.5f));
        case OP_FRACT: EACH(A - floorf(A));
        case OP_SAT: EACH(arc_clampf(A, 0, 1));
        case OP_MIN: EACH(A < B ? A : B);
        case OP_MAX: EACH(A > B ? A : B);
        case OP_POW: EACH(sh_pow(A, B));
        case OP_STEP: EACH(B < A ? 0.0f : 1.0f);
        case OP_ATAN2: d[0] = fabsf(b[0]) < 1e-20f ? (a[0] > 0 ? 1.57079633f : a[0] < 0 ? -1.57079633f : 0.0f) : atan2f(a[0], b[0]); break;
        case OP_CLAMP: EACH(A < B ? B : A > C ? C : A);
        case OP_MIX: EACH(A + (B - A) * C);
        case OP_SMOOTH: EACH(sh_smooth(A, B, C));
        case OP_LENGTH: { float s = 0; for (int i = 0; i < n; i++) s += a[i] * a[i]; d[0] = sqrtf(s); break; }
        case OP_DIST: { float s = 0; for (int i = 0; i < n; i++) { float q = A - B; s += q * q; } d[0] = sqrtf(s); break; }
        case OP_DOT: { float s = 0; for (int i = 0; i < n; i++) s += A * B; d[0] = s; break; }
        case OP_NORM: { float s = 0; for (int i = 0; i < n; i++) s += a[i] * a[i]; s = sqrtf(s); if (s < 1e-20f) s = 1e-20f; for (int i = 0; i < n; i++) d[i] = a[i] / s; break; }
        case OP_REFLECT: { float s = 0; for (int i = 0; i < n; i++) s += A * B; for (int i = 0; i < n; i++) d[i] = A - 2 * s * B; break; }
        case OP_CROSS: { float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; d[0] = x; d[1] = y; d[2] = z; break; }
        case OP_NOISE: d[0] = sh_noise(a[0], n > 1 ? a[1] : 0, n > 2 ? a[2] : 0); break;
        case OP_FBM: d[0] = sh_fbm(a[0], n > 1 ? a[1] : 0, n > 2 ? a[2] : 0); break;
        case OP_HASH: d[0] = sh_h3(sh_int(floorf(a[0])), n > 1 ? sh_int(floorf(a[1])) : 0, n > 2 ? sh_int(floorf(a[2])) : 0); break;
        case OP_ROT: { float co = cosf(b[0]), s = sinf(b[0]), x = a[0], y = a[1]; d[0] = co * x - s * y; d[1] = s * x + co * y; break; }
        case OP_HSV: { static const float o[3] = { 1.0f, 0.6666667f, 0.3333333f }; float h = a[0], s = a[1], v = a[2];
            for (int i = 0; i < 3; i++) { float f = h + o[i]; f = arc_clampf(fabsf((f - floorf(f)) * 6 - 3) - 1, 0, 1); d[i] = v * (1 + (f - 1) * s); } break; }
        case OP_LUMA: d[0] = a[0] * 0.3f + a[1] * 0.59f + a[2] * 0.11f; break;
        case OP_FRESNEL: { const float *N = R + SR_NORMAL, *V = R + SR_VIEW; float l = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]); if (l < 1e-20f) l = 1e-20f;
            d[0] = sh_pow(1 - arc_clampf((N[0] * V[0] + N[1] * V[1] + N[2] * V[2]) / l, 0, 1), a[0]); break; }
        case OP_TEX: { float o[4] = { 1, 1, 1, 1 }; if (g_sh_tex && g_sh_t[I->b]) g_sh_tex(g_sh_t[I->b], g_sh_uvr, a[0], a[1], o); memcpy(d, o, sizeof o); break; }
        case OP_SCENE: { float u = a[0], v = a[1]; scr_scene(u, v, d); break; }
        case OP_WORLD: { float u = a[0], v = a[1]; scr_world(u, v, d); break; }
        case OP_DEPTH: { float o[3], l = 0; scr_world(a[0], a[1], o); for (int i = 0; i < 3; i++) { float q = o[i] - g_scr.eye[i]; l += q * q; } d[0] = sqrtf(l); break; }
        }
        #undef A
        #undef B
        #undef C
        #undef EACH
    }
}

static bool sh_finite(const float *v, int n) { for (int i = 0; i < n; i++) if (!(v[i] >= -1e30f && v[i] <= 1e30f)) return false; return true; }

/* ---- the compiler ---- */
typedef struct { char *s; size_t n, cap; } sh_buf;
static void sb_add(sh_buf *b, const char *s) {
    size_t l = strlen(s);
    if (b->n + l + 1 > b->cap) { b->cap = (b->n + l + 1) * 2 + 256; char *q = (char *)arc__xalloc(b->cap); if (b->n) memcpy(q, b->s, b->n); free(b->s); b->s = q; }
    memcpy(b->s + b->n, s, l + 1); b->n += l;
}
typedef struct { int type; const char *t; int reg; bool cst; } sh_val;   /* a value: its text, its register, known now */
enum { SY_INPUT, SY_OUTPUT, SY_PARAM, SY_CONST, SY_VAR, SY_LOOP, SY_FUNC, SY_TEX };
typedef struct { char name[40]; int kind, type, reg, depth, dom, np, pt[8], pr[8], entry; const char *t; } sh_sym;
enum { TK_END, TK_ID, TK_NUM, TK_COLOR, TK_OP };
typedef struct {
    const char *p; int line, tok, tline; char id[40]; float num, col[3]; int op;
    char *err; size_t errn; bool bad;
    sh_ins *code; int nc; float *regs; int nr, hi, lo; int depth;   /* nr: next free register, hi: the most so far, lo: literals sit from here to the top */
    sh_sym sym[SH_MAX_SYMS]; int ns, scope;
    struct { void **p; int n, cap; } mem;
    arc__shader_rec *S; sh_buf common, surf, vert, scrn, *out; struct { int line; char name[40]; } use[3];   /* use: 0.10.58 the first thing used that only meshes (1) or the screen (2) have */
    int stage, ftype, fret, loops, uid; bool pre, returned;   /* stage: 0 a helper, 1 surface, 2 vertex, 3 screen */
} sh_c;
#define OPC(a, b) ((a) | (b) << 8)
static void sh_err(sh_c *c, const char *fmt, ...) {
    if (c->bad) return;
    c->bad = true; char m[200]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap);
    snprintf(c->err, c->errn, "%d: %s", c->tline, m); c->tok = TK_END;
}
static const char *sh_t(sh_c *c, const char *fmt, ...) {   /* text kept until the compile ends */
    va_list ap; va_start(ap, fmt); int n = vsnprintf(NULL, 0, fmt, ap); va_end(ap);
    char *s = (char *)arc__xalloc((size_t)n + 1); va_start(ap, fmt); vsnprintf(s, (size_t)n + 1, fmt, ap); va_end(ap);
    if (c->mem.n == c->mem.cap) { c->mem.cap = c->mem.cap ? c->mem.cap * 2 : 256; void **q = (void **)realloc(c->mem.p, sizeof(void *) * (size_t)c->mem.cap); if (!q) { free(s); c->mem.cap = c->mem.n; sh_err(c, "out of memory"); return ""; } c->mem.p = q; }
    c->mem.p[c->mem.n++] = s; return s;
}
static void sh_next(sh_c *c) {
    if (c->bad) { c->tok = TK_END; return; }
    const char *p = c->p;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') { if (*p == '\n') c->line++; p++; }
        if (p[0] == '/' && p[1] == '/') { while (*p && *p != '\n') p++; continue; }
        if (p[0] == '/' && p[1] == '*') { p += 2; while (*p && !(p[0] == '*' && p[1] == '/')) { if (*p == '\n') c->line++; p++; } if (*p) p += 2; continue; }
        break;
    }
    c->tline = c->line;
    if (!*p) { c->tok = TK_END; c->p = p; return; }
    if (isalpha((unsigned char)*p) || *p == '_') {
        int n = 0; while (isalnum((unsigned char)*p) || *p == '_') { if (n < 38) c->id[n++] = *p; else { c->id[n] = 0; sh_err(c, "a name is longer than 38 letters: %s...", c->id); return; } p++; }
        c->id[n] = 0; c->tok = TK_ID; c->p = p; return;
    }
    if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) {
        double v = 0, f = 0.1; while (isdigit((unsigned char)*p)) v = v * 10 + (*p++ - '0');
        if (*p == '.') { p++; while (isdigit((unsigned char)*p)) { v += (*p++ - '0') * f; f *= 0.1; } }
        if ((*p == 'e' || *p == 'E') && (isdigit((unsigned char)p[1]) || ((p[1] == '-' || p[1] == '+') && isdigit((unsigned char)p[2])))) {
            p++; int s = 1, e = 0; if (*p == '-') { s = -1; p++; } else if (*p == '+') p++;
            while (isdigit((unsigned char)*p)) { if (e < 100) e = e * 10 + (*p - '0'); p++; }
            v *= pow(10, s * e);
        }
        if (*p == 'f' || *p == 'F') p++;
        if (isalnum((unsigned char)*p) || *p == '_') { sh_err(c, "a number runs into '%c'", *p); return; }
        if (v > 1e30) v = 1e30;
        c->num = (float)v; c->tok = TK_NUM; c->p = p; return;
    }
    if (*p == '#') {
        uint32_t v = 0; int n = 0; p++; while (isxdigit((unsigned char)*p)) { int ch = tolower((unsigned char)*p++); v = v * 16 + (uint32_t)(ch <= '9' ? ch - '0' : ch - 'a' + 10); n++; }
        if (n != 6) { sh_err(c, "a colour is # and six hex digits, like #FF8020 (there is no preprocessor)"); return; }
        c->col[0] = (float)((v >> 16) & 255) / 255.0f; c->col[1] = (float)((v >> 8) & 255) / 255.0f; c->col[2] = (float)(v & 255) / 255.0f; c->tok = TK_COLOR; c->p = p; return;
    }
    static const char two[] = "== != <= >= && || += -= *= /= ++ -- ";
    c->op = (unsigned char)*p; c->tok = TK_OP;
    for (const char *t = two; *t; t += 3) if (p[0] == t[0] && p[1] == t[1]) { c->op = OPC((int)t[0], (int)t[1] ); c->p = p + 2; return; }
    if (!strchr("+-*/%<>=!?:;,.(){}[]", *p)) { sh_err(c, "'%c' does not belong here", *p); return; }
    c->p = p + 1;
}
static bool sh_is(const sh_c *c, int op) { return c->tok == TK_OP && c->op == op; }
static bool sh_isid(const sh_c *c, const char *s) { return c->tok == TK_ID && !strcmp(c->id, s); }
static bool sh_acc(sh_c *c, int op) { if (!sh_is(c, op)) return false; sh_next(c); return true; }
static const char *sh_tokname(sh_c *c) { return c->tok == TK_END ? "the end of the file" : c->tok == TK_ID ? sh_t(c, "'%s'", c->id) : c->tok == TK_NUM ? sh_t(c, "%g", c->num) : c->tok == TK_COLOR ? "a colour" : (c->op >> 8) ? sh_t(c, "'%c%c'", c->op & 255, c->op >> 8) : sh_t(c, "'%c'", c->op); }
static void sh_want(sh_c *c, int op, const char *where) { if (!c->bad && !sh_acc(c, op)) sh_err(c, "expected '%c' %s, found %s", op, where, sh_tokname(c)); }
static const char *const SH_TN[6] = { "void", "float", "vec2", "vec3", "vec4", "bool" };
static int sh_type_id(const char *s) { for (int i = 0; i < 6; i++) if (!strcmp(s, SH_TN[i])) return i; return !strcmp(s, "color") ? SH_F3 : -1; }
static int sh_width(int t) { return t == SH_BOOL ? 1 : t; }
static int sh_reg(sh_c *c, int n) { int r = c->nr; if (r + n > c->lo) { sh_err(c, "too many values"); return 0; } c->nr += n; if (c->nr > c->hi) c->hi = c->nr; return r; }
static sh_ins *sh_op(sh_c *c, int op, int n, int d) {
    static sh_ins none; if (c->nc >= SH_MAX_CODE) { sh_err(c, "the shader is too long"); return &none; }
    sh_ins *I = &c->code[c->nc++]; memset(I, 0, sizeof *I); I->op = (uint8_t)op; I->n = (uint8_t)n; I->d = (uint16_t)d; return I;
}
static uint8_t sh_st(int t) { return t >= SH_F2 && t <= SH_F4 ? 1 : 0; }
static sh_val sh_emit(sh_c *c, int op, int type, const sh_val *a, const sh_val *b, const sh_val *d3, int n, const char *text) {
    int d = sh_reg(c, sh_width(type)); sh_ins *I = sh_op(c, op, n, d);
    I->a = (uint16_t)a->reg; I->sa = sh_st(a->type); if (b) { I->b = (uint16_t)b->reg; I->sb = sh_st(b->type); } if (d3) { I->c = (uint16_t)d3->reg; I->sc = sh_st(d3->type); }
    sh_val v = { type, text, d, a->cst && (!b || b->cst) && (!d3 || d3->cst) }; return v;
}
static sh_val sh_lit(sh_c *c, int n, const float *v) {
    int r = -1;
    for (int i = c->lo; i + n <= SH_MAX_REGS && r < 0; i++) if (!memcmp(c->regs + i, v, sizeof(float) * (size_t)n)) r = i;
    if (r < 0) { if (c->lo - n < c->hi) { sh_err(c, "too many values"); r = 0; } else { r = c->lo -= n; memcpy(c->regs + r, v, sizeof(float) * (size_t)n); } }
    char num[4][32]; for (int k = 0; k < n; k++) { snprintf(num[k], sizeof num[k], "%.9g", v[k]); if (!strpbrk(num[k], ".en")) strcat(num[k], ".0"); }
    sh_val o = { n, n == 1 ? sh_t(c, v[0] < 0 ? "(%s)" : "%s", num[0]) : n == 2 ? sh_t(c, "vec2(%s, %s)", num[0], num[1]) : n == 3 ? sh_t(c, "vec3(%s, %s, %s)", num[0], num[1], num[2]) : sh_t(c, "vec4(%s, %s, %s, %s)", num[0], num[1], num[2], num[3]), r, true };
    return o;
}
/* a constant's numbers, worked out by running its code; the code is dropped again */
static bool sh_const(sh_c *c, int code0, const sh_val *v, float out[4]) {
    if (c->bad) return false;
    if (!v->cst) { sh_err(c, "this has to be a constant (numbers, colours, consts)"); return false; }
    sh_op(c, OP_END, 0, 0); if (c->bad) return false;
    sh_run(c->code, code0, c->regs); for (int i = 0; i < 4; i++) out[i] = i < sh_width(v->type) ? c->regs[v->reg + i] : 0;
    c->nc = code0; if (!sh_finite(out, 4)) { sh_err(c, "this constant has no finite value"); return false; }
    return true;
}
static const char *sh_wide(sh_c *c, const sh_val *v, int n) { return v->type == n || n < 2 || v->type != SH_F1 ? v->t : sh_t(c, "ul_s%d(%s)", n, v->t); }
static const sh_val sh_none = { SH_F1, "0.0", 0, true };
static sh_val sh_expr(sh_c *c);
static bool sh_num(sh_c *c, const sh_val *v, const char *what) { if (v->type >= SH_F1 && v->type <= SH_F4) return true; sh_err(c, "%s wants numbers, not a %s", what, SH_TN[v->type]); return false; }
static sh_val sh_arith(sh_c *c, int op, const char *s, sh_val a, sh_val b) {
    if (c->bad || !sh_num(c, &a, s) || !sh_num(c, &b, s)) return sh_none;
    if (a.type != b.type && a.type != SH_F1 && b.type != SH_F1) { sh_err(c, "%s %s %s: the sizes differ", SH_TN[a.type], s, SH_TN[b.type]); return sh_none; }
    int n = arc_maxi(a.type, b.type);
    return sh_emit(c, op, n, &a, &b, NULL, n, op == OP_MOD ? sh_t(c, "ul_mod(%s, %s)", sh_wide(c, &a, n), sh_wide(c, &b, n)) : sh_t(c, "(%s %s %s)", a.t, s, b.t));
}
static void sh_used(sh_c *c, int dom, const char *name) { if (dom && !c->use[dom].line) { c->use[dom].line = c->tline; snprintf(c->use[dom].name, sizeof c->use[dom].name, "%s", name); } }
static sh_sym *sh_find(sh_c *c, const char *n) { for (int i = c->ns - 1; i >= 0; i--) if (!strcmp(c->sym[i].name, n)) return &c->sym[i]; return NULL; }
typedef struct { const char *name; uint8_t op, nargs, kind; const char *t; } sh_fn;   /* kind: 0 each component (scalars spread), 1 vectors of one size -> float, 2 -> the same size, 3 special */
static const sh_fn SH_FN[] = {
    { "sin", OP_SIN, 1, 0, "sin" }, { "cos", OP_COS, 1, 0, "cos" }, { "tan", OP_TAN, 1, 0, "tan" }, { "asin", OP_ASIN, 1, 0, "ul_asin" }, { "acos", OP_ACOS, 1, 0, "ul_acos" },
    { "exp", OP_EXP, 1, 0, "exp" }, { "exp2", OP_EXP2, 1, 0, "exp2" }, { "log", OP_LOG, 1, 0, "ul_log" }, { "log2", OP_LOG2, 1, 0, "ul_log2" }, { "sqrt", OP_SQRT, 1, 0, "ul_sqrt" },
    { "abs", OP_ABS, 1, 0, "abs" }, { "sign", OP_SIGN, 1, 0, "ul_sign" }, { "floor", OP_FLOOR, 1, 0, "floor" }, { "ceil", OP_CEIL, 1, 0, "ceil" }, { "round", OP_ROUND, 1, 0, "ul_round" },
    { "fract", OP_FRACT, 1, 0, "fract" }, { "saturate", OP_SAT, 1, 0, "ul_sat" }, { "min", OP_MIN, 2, 0, "min" }, { "max", OP_MAX, 2, 0, "max" }, { "mod", OP_MOD, 2, 0, "ul_mod" },
    { "pow", OP_POW, 2, 0, "ul_pow" }, { "step", OP_STEP, 2, 0, "step" }, { "clamp", OP_CLAMP, 3, 0, "clamp" }, { "mix", OP_MIX, 3, 0, "mix" }, { "smoothstep", OP_SMOOTH, 3, 0, "ul_smooth" },
    { "length", OP_LENGTH, 1, 1, "length" }, { "distance", OP_DIST, 2, 1, "distance" }, { "dot", OP_DOT, 2, 1, "dot" }, { "normalize", OP_NORM, 1, 2, "ul_norm" }, { "reflect", OP_REFLECT, 2, 2, "reflect" },
    { "cross", OP_CROSS, 2, 3, "cross" }, { "atan", OP_ATAN, 1, 3, "atan" }, { "noise", OP_NOISE, 1, 3, "ul_noise" }, { "fbm", OP_FBM, 1, 3, "ul_fbm" }, { "hash", OP_HASH, 1, 3, "ul_hash" }, { "rotate", OP_ROT, 2, 3, "ul_rot" },
    { "hsv", OP_HSV, 1, 3, "ul_hsv" }, { "luma", OP_LUMA, 1, 3, "ul_luma" }, { "fresnel", OP_FRESNEL, 1, 3, "ul_fresnel" }, { "tex", OP_TEX, 2, 3, "" },
};
static const sh_fn *sh_builtin(const char *n) { for (size_t i = 0; i < sizeof SH_FN / sizeof *SH_FN; i++) if (!strcmp(SH_FN[i].name, n)) return &SH_FN[i]; return NULL; }
static int sh_args(sh_c *c, sh_val *a, int max, const char *fn) {   /* after '(' */
    int n = 0; if (sh_acc(c, ')')) return 0;
    for (;;) { sh_val v = sh_expr(c); if (n >= max) { sh_err(c, "too many values for %s", fn); return 0; } a[n++] = v; if (c->bad) return 0; if (sh_acc(c, ',')) continue; sh_want(c, ')', "after the values"); return n; }
}
static sh_val sh_call(sh_c *c, const char *name) {
    sh_val a[8]; int ty = sh_type_id(name);
    if (ty > 0) {   /* vec3(...), float(...) */
        int n = sh_args(c, a, 4, name), w = 0; if (c->bad) return sh_none;
        if (ty == SH_BOOL) { sh_err(c, "bool(...) is not needed: compare instead"); return sh_none; }
        if (n == 1 && a[0].type == SH_BOOL && ty == SH_F1) { a[0].type = SH_F1; a[0].t = sh_t(c, "(%s ? 1.0 : 0.0)", a[0].t); return a[0]; }
        for (int i = 0; i < n; i++) { if (!sh_num(c, &a[i], name)) return sh_none; w += a[i].type; }
        if (n == 1 && a[0].type == ty) return a[0];
        if (n == 1 && a[0].type == SH_F1) return sh_emit(c, OP_MOV, ty, &a[0], NULL, NULL, ty, sh_t(c, "ul_s%d(%s)", ty, a[0].t));
        if (w != ty) { sh_err(c, "%s(...) was given %d numbers", name, w); return sh_none; }
        int d = sh_reg(c, ty), at = 0; sh_buf t = { 0 }; bool cst = true; sb_add(&t, SH_TN[ty]); sb_add(&t, "(");
        for (int i = 0; i < n; i++) { sh_ins *I = sh_op(c, OP_MOV, a[i].type, d + at); I->a = (uint16_t)a[i].reg; I->sa = 1; at += a[i].type; if (i) sb_add(&t, ", "); sb_add(&t, a[i].t); cst = cst && a[i].cst; }
        sb_add(&t, ")"); sh_val v = { ty, sh_t(c, "%s", t.s), d, cst }; free(t.s); return v;
    }
    const sh_fn *f = sh_builtin(name);
    if (f && f->op == OP_TEX) {
        sh_sym *s = c->tok == TK_ID ? sh_find(c, c->id) : NULL;
        if (!s || s->kind != SY_TEX) { sh_err(c, "tex(NAME, uv) wants a texture declared at the top: texture NAME;"); return sh_none; }
        if (c->stage == 2) { sh_err(c, "textures can be read in surface() only"); return sh_none; }
        int t = s->reg; sh_next(c); sh_want(c, ',', "after the texture's name"); sh_val u = sh_expr(c); sh_want(c, ')', "after the texture's uv"); if (c->bad) return sh_none;
        if (u.type != SH_F2) { sh_err(c, "a texture's uv is a vec2, not a %s", SH_TN[u.type]); return sh_none; }
        if (!c->stage) c->S->tex_in_helper = true;
        sh_val v = sh_emit(c, OP_TEX, SH_F4, &u, NULL, NULL, 4, sh_t(c, "ul_tex%d(%s)", t, u.t)); if (!c->bad) c->code[c->nc - 1].b = (uint16_t)t; v.cst = false; return v;
    }
    sh_sym *s = sh_find(c, name);
    if (s && s->kind == SY_FUNC) {
        int n = sh_args(c, a, 8, name); if (c->bad) return sh_none;
        if (n != s->np) { sh_err(c, "%s takes %d values, not %d", name, s->np, n); return sh_none; }
        sh_buf t = { 0 }; sb_add(&t, "us_"); sb_add(&t, name); sb_add(&t, "(");
        for (int i = 0; i < n; i++) {
            if (a[i].type != s->pt[i] && !(a[i].type == SH_F1 && s->pt[i] >= SH_F2 && s->pt[i] <= SH_F4)) { sh_err(c, "%s: value %d is a %s, not a %s", name, i + 1, SH_TN[s->pt[i]], SH_TN[a[i].type]); free(t.s); return sh_none; }
            sh_ins *I = sh_op(c, OP_MOV, sh_width(s->pt[i]), s->pr[i]); I->a = (uint16_t)a[i].reg; I->sa = sh_st(a[i].type);
            if (i) sb_add(&t, ", ");
            sb_add(&t, sh_wide(c, &a[i], s->pt[i]));
        }
        sb_add(&t, ")"); sh_op(c, OP_CALL, 0, s->entry);
        sh_val v = { s->type, sh_t(c, "%s", t.s), s->reg, false }; free(t.s);
        if (s->type != SH_VOID) { sh_val r = v; v = sh_emit(c, OP_MOV, s->type, &r, NULL, NULL, sh_width(s->type), r.t); v.cst = false; }   /* out of the function's own register: it may be called again */
        return v;
    }
    if (!f && (!strcmp(name, "scene") || !strcmp(name, "depth") || !strcmp(name, "world_at"))) {   /* 0.10.58 (a function of your own by that name goes first) */
        int op = name[0] == 's' ? OP_SCENE : name[0] == 'd' ? OP_DEPTH : OP_WORLD, n = sh_args(c, a, 1, name); if (c->bad) return sh_none;
        if (n != 1 || a[0].type != SH_F2) { sh_err(c, "%s(uv) wants a vec2: 0, 0 is the top left, 1, 1 the bottom right", name); return sh_none; }
        sh_used(c, 2, name); if (op != OP_SCENE) c->S->uses_depth = true;
        sh_val v = sh_emit(c, op, op == OP_DEPTH ? SH_F1 : SH_F3, &a[0], NULL, NULL, 2, sh_t(c, "ul_%s(%s)", name, a[0].t)); v.cst = false; return v;
    }
    if (!f) { sh_err(c, "there is no function '%s' above this line", name); return sh_none; }
    int n = sh_args(c, a, 3, name); if (c->bad) return sh_none;
    if (f->op == OP_ATAN && n == 2) {
        if (a[0].type != SH_F1 || a[1].type != SH_F1) { sh_err(c, "atan(y, x) wants two floats"); return sh_none; }
        return sh_emit(c, OP_ATAN2, SH_F1, &a[0], &a[1], NULL, 1, sh_t(c, "ul_atan2(%s, %s)", a[0].t, a[1].t));
    }
    if (n != f->nargs) { sh_err(c, "%s takes %d value%s, not %d", name, f->nargs, f->nargs > 1 ? "s" : "", n); return sh_none; }
    int w = SH_F1; for (int i = 0; i < n; i++) { if (!sh_num(c, &a[i], name)) return sh_none; w = arc_maxi(w, a[i].type); }
    int rt = w;
    if (f->kind < 3) {
        for (int i = 0; i < n; i++) if (a[i].type != w && (a[i].type != SH_F1 || f->kind)) { sh_err(c, "%s: a %s and a %s", name, SH_TN[a[i].type], SH_TN[w]); return sh_none; }
        if (f->kind == 1) rt = SH_F1;
    } else switch (f->op) {
        case OP_CROSS: if (a[0].type != SH_F3 || a[1].type != SH_F3) { sh_err(c, "cross wants two vec3s"); return sh_none; } break;
        case OP_NOISE: case OP_FBM: if (w != SH_F2 && w != SH_F3) { sh_err(c, "%s wants a vec2 or a vec3", name); return sh_none; } rt = SH_F1; break;
        case OP_HASH: if (w > SH_F3) { sh_err(c, "hash wants a float, a vec2 or a vec3"); return sh_none; } rt = SH_F1; break;
        case OP_ROT: if (a[0].type != SH_F2 || a[1].type != SH_F1) { sh_err(c, "rotate wants a vec2 and an angle"); return sh_none; } break;
        case OP_HSV: case OP_LUMA: if (w != SH_F3) { sh_err(c, "%s wants a vec3", name); return sh_none; } if (f->op == OP_LUMA) rt = SH_F1; break;
        case OP_FRESNEL: if (w != SH_F1) { sh_err(c, "fresnel wants a float (the power: 1 wide, 5 thin)"); return sh_none; } break;
        default: break;
    }
    const char *t = n == 1 ? sh_t(c, "%s(%s)", f->t, a[0].t)
                  : n == 2 ? sh_t(c, "%s(%s, %s)", f->t, f->kind < 3 ? sh_wide(c, &a[0], w) : a[0].t, f->kind < 3 ? sh_wide(c, &a[1], w) : a[1].t)
                           : sh_t(c, "%s(%s, %s, %s)", f->t, sh_wide(c, &a[0], w), sh_wide(c, &a[1], w), sh_wide(c, &a[2], w));
    sh_val v = sh_emit(c, f->op, rt, &a[0], n > 1 ? &a[1] : NULL, n > 2 ? &a[2] : NULL, w, t); if (f->op == OP_FRESNEL) { v.cst = false; sh_used(c, 1, name); } return v;
}
/* .xyz / .rgba after a value: the components, or false with an error */
static bool sh_swz(sh_c *c, int type, int *n, int comp[4]) {
    static const char *const set[2] = { "xyzw", "rgba" }; *n = 0;
    if (c->tok != TK_ID) { sh_err(c, "expected x, y, z, w or r, g, b, a after '.'"); return false; }
    if (type < SH_F2 || type > SH_F4) { sh_err(c, "'.%s' on a %s", c->id, SH_TN[type]); return false; }
    int l = (int)strlen(c->id); const char *s = strchr(set[0], c->id[0]) ? set[0] : set[1];
    if (l > 4) { sh_err(c, "'.%s' has more than four parts", c->id); return false; }
    for (int i = 0; i < l; i++) { const char *q = strchr(s, c->id[i]); if (!q || q - s >= type) { sh_err(c, "a %s has no '.%s'", SH_TN[type], c->id); return false; } comp[i] = (int)(q - s); }
    *n = l; return true;
}
static bool sh_run_of(const int *comp, int n) { for (int i = 1; i < n; i++) if (comp[i] != comp[0] + i) return false; return true; }
static sh_val sh_primary(sh_c *c) {
    sh_val v = sh_none;
    if (++c->depth > 120) { sh_err(c, "too deeply nested"); return v; }
    if (c->tok == TK_NUM) { float f = c->num; sh_next(c); v = sh_lit(c, 1, &f); }
    else if (c->tok == TK_COLOR) { float f[3] = { c->col[0], c->col[1], c->col[2] }; sh_next(c); v = sh_lit(c, 3, f); }
    else if (sh_acc(c, '(')) { v = sh_expr(c); sh_want(c, ')', "to close '('"); }
    else if (sh_acc(c, '-')) { v = sh_primary(c); if (!c->bad && sh_num(c, &v, "-")) v = sh_emit(c, OP_NEG, v.type, &v, NULL, NULL, v.type, sh_t(c, "(-%s)", v.t)); }
    else if (sh_acc(c, '+')) v = sh_primary(c);
    else if (sh_acc(c, '!')) { v = sh_primary(c); if (!c->bad) { if (v.type != SH_BOOL) sh_err(c, "! wants a bool, like (a < b)"); else v = sh_emit(c, OP_NOT, SH_BOOL, &v, NULL, NULL, 1, sh_t(c, "(!%s)", v.t)); } }
    else if (sh_isid(c, "true") || sh_isid(c, "false")) { float f = sh_isid(c, "true") ? 1.0f : 0.0f; sh_next(c); v = sh_lit(c, 1, &f); v.type = SH_BOOL; v.t = f > 0 ? "true" : "false"; }
    else if (c->tok == TK_ID) {
        char name[40]; memcpy(name, c->id, sizeof name); sh_next(c);
        if (sh_acc(c, '(')) v = sh_call(c, name);
        else {
            sh_sym *s = sh_find(c, name);
            if (!s) sh_err(c, "'%s' is not declared", name);
            else if (s->kind == SY_TEX) sh_err(c, "read the texture with tex(%s, uv)", name);
            else if (s->kind == SY_FUNC) sh_err(c, "%s is a function: %s(...)", name, name);
            else { sh_used(c, s->dom, name); v.type = s->type; v.t = s->t; v.reg = s->reg; v.cst = s->kind == SY_CONST; }
        }
    } else sh_err(c, "expected a value, found %s", sh_tokname(c));
    while (!c->bad && sh_is(c, '.')) {
        int n, comp[4]; sh_next(c); if (!sh_swz(c, v.type, &n, comp)) break;
        const char *t = sh_t(c, "%s.%s", v.t, c->id); sh_next(c);
        if (sh_run_of(comp, n)) { v.reg += comp[0]; v.type = n; v.t = t; }
        else { int m = 0; for (int i = 0; i < n; i++) m |= comp[i] << (i * 2); v = sh_emit(c, OP_SWZ, n, &v, NULL, NULL, n, t); if (!c->bad) c->code[c->nc - 1].b = (uint16_t)m; }
    }
    if (!c->bad && sh_is(c, '[')) sh_err(c, "there is no [ ]: use .x .y .z .w");
    if (!c->bad && v.type == SH_VOID) { if (!sh_is(c, ';')) sh_err(c, "that function gives no value"); }
    c->depth--; return v;
}
static sh_val sh_mul(sh_c *c) {
    sh_val a = sh_primary(c);
    while (!c->bad && (sh_is(c, '*') || sh_is(c, '/') || sh_is(c, '%'))) { int o = c->op; sh_next(c); a = sh_arith(c, o == '*' ? OP_MUL : o == '/' ? OP_DIV : OP_MOD, o == '*' ? "*" : o == '/' ? "/" : "%", a, sh_primary(c)); }
    return a;
}
static sh_val sh_sum(sh_c *c) {
    sh_val a = sh_mul(c);
    while (!c->bad && (sh_is(c, '+') || sh_is(c, '-'))) { int o = c->op; sh_next(c); a = sh_arith(c, o == '+' ? OP_ADD : OP_SUB, o == '+' ? "+" : "-", a, sh_mul(c)); }
    return a;
}
static sh_val sh_cmp(sh_c *c) {
    sh_val a = sh_sum(c); int op = 0; const char *s = "";
    if (sh_is(c, '<')) { op = OP_LT; s = "<"; } else if (sh_is(c, '>')) { op = OP_GT; s = ">"; } else if (sh_is(c, OPC('<', '='))) { op = OP_LE; s = "<="; }
    else if (sh_is(c, OPC('>', '='))) { op = OP_GE; s = ">="; } else if (sh_is(c, OPC('=', '='))) { op = OP_EQ; s = "=="; } else if (sh_is(c, OPC('!', '='))) { op = OP_NE; s = "!="; }
    if (!op || c->bad) return a;
    sh_next(c); sh_val b = sh_sum(c); if (c->bad) return sh_none;
    if (a.type != SH_F1 || b.type != SH_F1) { sh_err(c, "%s compares two floats, not a %s and a %s", s, SH_TN[a.type], SH_TN[b.type]); return sh_none; }
    return sh_emit(c, op, SH_BOOL, &a, &b, NULL, 1, sh_t(c, "(%s %s %s)", a.t, s, b.t));
}
static sh_val sh_logic(sh_c *c, bool or_) {
    sh_val a = or_ ? sh_logic(c, false) : sh_cmp(c); int o = or_ ? OPC('|', '|') : OPC('&', '&');
    while (!c->bad && sh_is(c, o)) {
        sh_next(c); sh_val b = or_ ? sh_logic(c, false) : sh_cmp(c); if (c->bad) return sh_none;
        if (a.type != SH_BOOL || b.type != SH_BOOL) { sh_err(c, "%s joins two comparisons", or_ ? "||" : "&&"); return sh_none; }
        a = sh_emit(c, or_ ? OP_OR : OP_AND, SH_BOOL, &a, &b, NULL, 1, sh_t(c, "(%s %s %s)", a.t, or_ ? "||" : "&&", b.t));
    }
    return a;
}
static sh_val sh_expr(sh_c *c) {
    if (++c->depth > 120) { sh_err(c, "too deeply nested"); return sh_none; }
    sh_val q = sh_logic(c, true);
    if (!c->bad && sh_acc(c, '?')) {
        sh_val a = sh_expr(c); sh_want(c, ':', "in a ? b : c"); sh_val b = sh_expr(c); if (c->bad) return sh_none;
        if (q.type != SH_BOOL) { sh_err(c, "? wants a comparison before it"); return sh_none; }
        if (a.type != b.type && !(a.type != SH_BOOL && b.type != SH_BOOL && (a.type == SH_F1 || b.type == SH_F1))) { sh_err(c, "the two sides of ':' are a %s and a %s", SH_TN[a.type], SH_TN[b.type]); return sh_none; }
        int n = a.type == SH_BOOL ? SH_BOOL : arc_maxi(a.type, b.type), w = sh_width(n);
        const char *t = sh_t(c, "(%s ? %s : %s)", q.t, sh_wide(c, &a, w), sh_wide(c, &b, w)); q = sh_emit(c, OP_SEL, n, &q, &a, &b, w, t);
    }
    c->depth--; return q;
}
static sh_sym *sh_add(sh_c *c, const char *name, int kind, int type) {
    sh_sym *o = sh_find(c, name);
    if (kind == SY_FUNC || c->scope == 0) { if (sh_builtin(name) || sh_type_id(name) >= 0) { sh_err(c, "'%s' is one of ARC's own names", name); return &c->sym[0]; } }
    if (o && o->dom != 2 && (o->depth == c->scope || o->kind == SY_INPUT || o->kind == SY_OUTPUT)) {   /* (0.10.58's names can be your own too) */ sh_err(c, o->kind <= SY_OUTPUT ? "'%s' is one of ARC's own names" : "'%s' is declared twice", name); return &c->sym[0]; }
    if (c->ns >= SH_MAX_SYMS) { sh_err(c, "too many names"); return &c->sym[0]; }
    sh_sym *s = &c->sym[c->ns++]; memset(s, 0, sizeof *s); snprintf(s->name, sizeof s->name, "%s", name); s->kind = kind; s->type = type; s->depth = c->scope; s->t = sh_t(c, "us_%s", name); return s;
}
static void sh_block(sh_c *c);
static bool sh_name(sh_c *c, char out[40], const char *what) {
    static const char *const kw[] = { "if", "else", "for", "while", "return", "discard", "const", "param", "texture", "blend", "true", "false", "int" };
    if (c->tok != TK_ID) { sh_err(c, "expected %s, found %s", what, sh_tokname(c)); return false; }
    for (size_t i = 0; i < sizeof kw / sizeof *kw; i++) if (!strcmp(c->id, kw[i])) { sh_err(c, "'%s' cannot be a name", c->id); return false; }
    size_t l = strlen(c->id); if (c->id[0] == '_' || c->id[l - 1] == '_' || strstr(c->id, "__")) { sh_err(c, "'%s': names do not start or end with _ or hold __ (the graphics drivers keep those)", c->id); return false; }
    memcpy(out, c->id, 40); sh_next(c); return true;
}
static void sh_fit(sh_c *c, sh_val *v, int type, const char *name) {   /* a value on its way into a variable of a type: a float spreads */
    if (c->bad || v->type == type) return;
    if (v->type == SH_F1 && type >= SH_F2 && type <= SH_F4) { *v = sh_emit(c, OP_MOV, type, v, NULL, NULL, type, sh_wide(c, v, type)); return; }
    sh_err(c, "'%s' is a %s and this is a %s", name, SH_TN[type], SH_TN[v->type]);
}
static void sh_stmt(sh_c *c) {
    if (c->bad) return;
    if (++c->depth > 120) { sh_err(c, "too deeply nested"); return; }
    if (sh_acc(c, ';')) { c->depth--; return; }
    if (sh_is(c, '{')) { sb_add(c->out, "{\n"); sh_block(c); sb_add(c->out, "}\n"); c->depth--; return; }
    int temps = c->nr; bool keep = false; c->returned = false;
    if (sh_isid(c, "if")) {
        sh_next(c); sh_want(c, '(', "after if"); sh_val q = sh_expr(c); sh_want(c, ')', "after the condition"); if (c->bad) return;
        if (q.type != SH_BOOL) { sh_err(c, "if wants a comparison, not a %s", SH_TN[q.type]); return; }
        sb_add(c->out, "if ("); sb_add(c->out, q.t); sb_add(c->out, ") {\n");
        int jz = c->nc; sh_op(c, OP_JZ, 1, 0)->a = (uint16_t)q.reg;
        c->scope++; int ns = c->ns; sh_stmt(c); c->ns = ns; c->scope--; if (c->bad) return;
        sb_add(c->out, "}\n");
        if (sh_isid(c, "else")) {
            sh_next(c); int j = c->nc; sh_op(c, OP_JMP, 0, 0); c->code[jz].d = (uint16_t)c->nc; sb_add(c->out, "else {\n");
            c->scope++; sh_stmt(c); c->ns = ns; c->scope--; if (c->bad) return;
            sb_add(c->out, "}\n"); c->code[j].d = (uint16_t)c->nc;
        } else c->code[jz].d = (uint16_t)c->nc;
        c->returned = false;
    } else if (sh_isid(c, "for")) {
        char nm[40], n2[40]; sh_next(c); sh_want(c, '(', "after for");
        if (!sh_isid(c, "float") && !sh_isid(c, "int")) { sh_err(c, "for (int i = 0; i < 4; i++): the loop declares its own counter"); return; }
        sh_next(c); if (!sh_name(c, nm, "the counter's name")) return;
        float a[4], b[4], st[4] = { 1 }; int c0 = c->nc; sh_val v;
        sh_want(c, '=', "after the counter"); v = sh_expr(c); if (!sh_const(c, c0, &v, a)) return;
        sh_want(c, ';', "in for"); if (!sh_name(c, n2, "the counter") ) return;
        int cmp = c->tok == TK_OP ? c->op : 0; if (strcmp(nm, n2) || (cmp != '<' && cmp != '>' && cmp != OPC('<', '=') && cmp != OPC('>', '='))) { sh_err(c, "the loop's end looks like %s < 4", nm); return; }
        sh_next(c); v = sh_expr(c); if (!sh_const(c, c0, &v, b)) return;
        sh_want(c, ';', "in for"); if (!sh_name(c, n2, "the counter")) return;
        int o = c->tok == TK_OP ? c->op : 0; sh_next(c);
        if (o == OPC('-', '-')) st[0] = -1; else if (o == OPC('+', '=') || o == OPC('-', '=')) { v = sh_expr(c); if (!sh_const(c, c0, &v, st)) return; if (o == OPC('-', '=')) st[0] = -st[0]; }
        else if (o != OPC('+', '+')) { sh_err(c, "the loop's step looks like %s++ or %s += 2", nm, nm); return; }
        if (strcmp(nm, n2)) { sh_err(c, "the loop steps '%s', not '%s'", n2, nm); return; }
        sh_want(c, ')', "after for");
        int cnt = 0; for (float x = a[0]; cnt <= 64 && (cmp == '<' ? x < b[0] : cmp == '>' ? x > b[0] : cmp == OPC('<', '=') ? x <= b[0] : x >= b[0]); cnt++) x = a[0] + st[0] * (float)(cnt + 1);
        if (cnt > 64 || cnt * c->loops > 256) { sh_err(c, "too many rounds (64 a loop, 256 for loops in loops)"); return; }
        if (c->bad) return;
        int r = sh_reg(c, 2); float zero = 0, cf = (float)cnt; sh_val z = sh_lit(c, 1, &zero), s = sh_lit(c, 1, &a[0]), e = sh_lit(c, 1, &cf), d = sh_lit(c, 1, &st[0]);
        temps = c->nr;
        int u = c->uid++; sb_add(c->out, sh_t(c, "US_UNROLL for (int uk%d = 0; uk%d < %d; uk%d++) {\nfloat us_%s = %s + %s * float(uk%d);\n", u, u, cnt, u, nm, s.t, d.t, u));
        sh_op(c, OP_MOV, 1, r)->a = (uint16_t)z.reg; sh_op(c, OP_MOV, 1, r + 1)->a = (uint16_t)s.reg;
        int skip = -1; if (!cnt) { skip = c->nc; sh_op(c, OP_JMP, 0, 0); }
        int top = c->nc, ns = c->ns, lp = c->loops; c->scope++; c->loops = lp * arc_maxi(cnt, 1);
        sh_sym *y = sh_add(c, nm, SY_LOOP, SH_F1); if (c->bad) return;
        y->reg = r + 1; c->scope++; sh_stmt(c); c->scope -= 2; c->ns = ns; c->loops = lp; if (c->bad) return;
        sh_ins *I = sh_op(c, OP_LOOP, 1, top); I->a = (uint16_t)r; I->b = (uint16_t)e.reg; I->c = (uint16_t)d.reg;
        if (skip >= 0) c->code[skip].d = (uint16_t)c->nc;
        sb_add(c->out, "}\n"); c->returned = false;
    } else if (sh_isid(c, "while")) sh_err(c, "there is no while: use for with constant bounds");
    else if (sh_isid(c, "break") || sh_isid(c, "continue")) sh_err(c, "there is no %s: use if", c->id);
    else if (sh_isid(c, "return")) {
        sh_next(c);
        if (c->ftype == SH_VOID) { sh_want(c, ';', "(this function gives no value)"); sb_add(c->out, "return;\n"); }
        else { sh_val v = sh_expr(c); sh_fit(c, &v, c->ftype, "the result"); if (c->bad) return; sh_ins *I = sh_op(c, OP_MOV, sh_width(c->ftype), c->fret); I->a = (uint16_t)v.reg; I->sa = 1; sb_add(c->out, "return "); sb_add(c->out, v.t); sb_add(c->out, ";\n"); sh_want(c, ';', "after return"); }
        sh_op(c, OP_RET, 0, 0); c->returned = true;
    } else if (sh_isid(c, "discard")) {
        if (c->stage != 1) { sh_err(c, "discard belongs in surface()"); return; }
        sh_next(c); sh_want(c, ';', "after discard"); sh_op(c, OP_DISCARD, 0, 0); sb_add(c->out, "discard;\n");
    } else if (sh_isid(c, "int")) sh_err(c, "every number is a float here (int only counts for loops)");
    else if (c->tok == TK_ID && (sh_type_id(c->id) > 0 || sh_isid(c, "const"))) {   /* declarations */
        if (sh_isid(c, "const")) sh_next(c);
        int ty = c->tok == TK_ID ? sh_type_id(c->id) : -1; if (ty <= 0) { sh_err(c, "expected a type, found %s", sh_tokname(c)); return; }
        sh_next(c); keep = true;
        do {
            char nm[40]; if (!sh_name(c, nm, "a name")) return;
            sh_val v; bool init = sh_acc(c, '=');
            if (init) { v = sh_expr(c); sh_fit(c, &v, ty, nm); } else { float z4[4] = { 0 }; v = sh_lit(c, sh_width(ty), z4); if (ty == SH_BOOL) { v.type = ty; v.t = "false"; } }
            if (c->bad) return;
            int r = sh_reg(c, sh_width(ty)); sh_ins *I = sh_op(c, OP_MOV, sh_width(ty), r); I->a = (uint16_t)v.reg; I->sa = 1;
            sh_sym *s = sh_add(c, nm, SY_VAR, ty); if (c->bad) return;
            s->reg = r; int u = c->uid++; s->t = sh_t(c, "us_%s_%d", nm, u);   /* (numbered: a name may be used again further in) */
            sb_add(c->out, sh_t(c, "%s %s = %s;\n", SH_TN[ty], s->t, v.t));
        } while (sh_acc(c, ','));
        sh_want(c, ';', "after the declaration");
    } else if (c->tok == TK_ID) {
        char nm[40]; memcpy(nm, c->id, sizeof nm); sh_next(c);
        if (sh_acc(c, '(')) { sh_val v = sh_call(c, nm); sh_want(c, ';', "after the call"); if (c->bad) return; if (v.type == SH_VOID) { sb_add(c->out, v.t); sb_add(c->out, ";\n"); } c->nr = temps; c->depth--; return; }
        sh_sym *s = sh_find(c, nm);
        if (!s) { sh_err(c, "'%s' is not declared", nm); return; }
        if (s->kind != SY_VAR && s->kind != SY_OUTPUT) { sh_err(c, s->kind == SY_PARAM ? "'%s' is a param: the game sets it" : "'%s' cannot be changed", nm); return; }
        if (s->kind == SY_OUTPUT) {
            if (!c->stage) { sh_err(c, s->dom == 2 ? "'%s' can only be changed in screen() itself" : "'%s' can only be changed in surface() or vertex() itself", nm); return; }
            if ((c->stage == 3) != (s->dom == 2)) { sh_err(c, c->stage == 3 ? "'%s' is a mesh's: screen() changes pixel" : "'%s' is changed in screen()", nm); return; }
            if ((s->reg == SR_POSITION && c->stage != 2) || (c->stage == 2 && s->reg != SR_POSITION && s->reg != SR_NORMAL)) { sh_err(c, "'%s' is changed in %s", nm, c->stage == 2 ? "surface()" : "vertex()"); return; }
            if (s->reg == SR_METALLIC || s->reg == SR_ROUGHNESS) c->S->pbr = true;
            if (s->reg == SR_ALPHA) c->S->uses_alpha = true;
        }
        int n = sh_width(s->type), comp[4] = { 0, 1, 2, 3 }; const char *lt = s->t; int ty = s->type;
        if (sh_acc(c, '.')) {
            if (!sh_swz(c, s->type, &n, comp)) return;
            for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (comp[i] == comp[j]) { sh_err(c, "'.%s' names a part twice", c->id); return; }
            lt = sh_t(c, "%s.%s", s->t, c->id); ty = n; sh_next(c);
        }
        int o = c->tok == TK_OP ? c->op : 0; const char *txt; sh_val v;
        if (o == OPC('+', '+') || o == OPC('-', '-')) { sh_err(c, "write %s += 1", nm); return; }
        if (o != '=' && o != OPC('+', '=') && o != OPC('-', '=') && o != OPC('*', '=') && o != OPC('/', '=')) { sh_err(c, "expected = after '%s', found %s", nm, sh_tokname(c)); return; }
        sh_next(c); v = sh_expr(c); if (c->bad) return;
        if (o != '=') {
            sh_val cur = { ty, lt, s->reg + comp[0], false };
            if (!sh_run_of(comp, n)) { int m = 0; for (int i = 0; i < n; i++) m |= comp[i] << (i * 2); cur.reg = s->reg; cur.type = s->type; cur = sh_emit(c, OP_SWZ, n, &cur, NULL, NULL, n, lt); if (!c->bad) c->code[c->nc - 1].b = (uint16_t)m; }
            int k = o & 255; v = sh_arith(c, k == '+' ? OP_ADD : k == '-' ? OP_SUB : k == '*' ? OP_MUL : OP_DIV, k == '+' ? "+" : k == '-' ? "-" : k == '*' ? "*" : "/", cur, v);
        }
        sh_fit(c, &v, ty, nm); if (c->bad) return;
        txt = v.t; int w = sh_width(ty);
        if (sh_run_of(comp, n) || ty == SH_BOOL) { sh_ins *I = sh_op(c, OP_MOV, w, s->reg + (ty == SH_BOOL ? 0 : comp[0])); I->a = (uint16_t)v.reg; I->sa = 1; }
        else {
            sh_val tmp = sh_emit(c, OP_MOV, n, &v, NULL, NULL, n, v.t);   /* (v may be the same variable in another order) */
            for (int i = 0; i < n; i++) sh_op(c, OP_MOV, 1, s->reg + comp[i])->a = (uint16_t)(tmp.reg + i);
        }
        sb_add(c->out, sh_t(c, "%s = %s;\n", lt, txt)); sh_want(c, ';', "after the assignment");
    } else sh_err(c, "expected a statement, found %s", sh_tokname(c));
    if (!keep) c->nr = temps;   /* its temporaries are free again (literals sit above c->hi and are never given out) */
    c->depth--;
}
static void sh_block(sh_c *c) {   /* { ... } */
    sh_want(c, '{', "to open the block"); int ns = c->ns; c->scope++;
    while (!c->bad && !sh_is(c, '}')) { if (c->tok == TK_END) { sh_err(c, "a '}' is missing"); break; } sh_stmt(c); }
    sh_next(c); c->ns = ns; c->scope--;
}
static void sh_function(sh_c *c, int type, const char *name) {   /* after its '(' */
    int line = c->tline;
    bool surf = !strcmp(name, "surface"), vert = !strcmp(name, "vertex"), scrn = !strcmp(name, "screen") && type == SH_VOID && sh_is(c, ')');
    sh_sym f; memset(&f, 0, sizeof f); c->nr = c->hi;
    char nm[8][40]; sh_buf head = { 0 }; int ty[8];
    c->returned = false; c->stage = surf ? 1 : vert ? 2 : scrn ? 3 : 0; c->ftype = type; c->loops = 1;
    if (!sh_is(c, ')')) do {
        if (f.np >= 8) { sh_err(c, "a function takes up to 8 values"); break; }
        int t = c->tok == TK_ID ? sh_type_id(c->id) : -1; if (t <= 0) { sh_err(c, "expected a type, found %s", sh_tokname(c)); break; }
        sh_next(c); if (!sh_name(c, nm[f.np], "a name")) break;
        ty[f.np] = t; f.pt[f.np] = t; f.pr[f.np] = sh_reg(c, sh_width(t)); f.np++;
    } while (sh_acc(c, ','));
    sh_want(c, ')', "after the function's values");
    if (!c->bad && (surf || vert) && (f.np || type != SH_VOID)) sh_err(c, "it is: void %s() { ... }", name);
    if (c->bad) return;
    f.entry = c->nc; f.reg = type != SH_VOID ? sh_reg(c, sh_width(type)) : 0; c->fret = f.reg;
    if (surf) { if (c->S->has_surface) sh_err(c, "surface() is there twice"); c->S->has_surface = true; c->S->pc_surface = c->nc; c->out = &c->surf; }
    else if (vert) { if (c->S->has_vertex) sh_err(c, "vertex() is there twice"); c->S->has_vertex = true; c->S->pc_vertex = c->nc; c->out = &c->vert; }
    else if (scrn) { if (c->S->has_screen) sh_err(c, "screen() is there twice"); c->S->has_screen = true; c->S->pc_surface = c->nc; c->out = &c->scrn; }
    else c->out = &c->common;
    int ns = c->ns; c->scope = 1;
    sb_add(&head, sh_t(c, "%s us_%s(", SH_TN[type], name));
    for (int i = 0; i < f.np; i++) { sh_sym *s = sh_add(c, nm[i], SY_VAR, ty[i]); s->reg = f.pr[i]; sb_add(&head, sh_t(c, "%s%s us_%s", i ? ", " : "", SH_TN[ty[i]], nm[i])); }
    sb_add(c->out, head.s); sb_add(c->out, ") {\n"); free(head.s);
    sh_block(c); sb_add(c->out, "}\n"); c->ns = ns; c->scope = 0;
    if (type != SH_VOID && !c->returned && !c->bad) { c->tline = line; sh_err(c, "%s has to end with a return", name); }
    sh_op(c, OP_RET, 0, 0);
    if (!surf && !vert && !scrn) { sh_sym *s = sh_add(c, name, SY_FUNC, type); if (c->bad) return; s->np = f.np; memcpy(s->pt, f.pt, sizeof s->pt); memcpy(s->pr, f.pr, sizeof s->pr); s->entry = f.entry; s->reg = f.reg; }
    c->stage = 0;
}
static void sh_program(sh_c *c) {
    static const struct { const char *n; int kind, type, reg; } own[] = {
        { "pixel", SY_OUTPUT, SH_F3, SR_BASE }, { "screen_size", SY_INPUT, SH_F2, SR_LOCAL },   /* 0.10.58 a screen()'s (these two first) */
        { "time", SY_INPUT, SH_F1, SR_TIME }, { "args", SY_INPUT, SH_F4, SR_ARGS }, { "camera_pos", SY_INPUT, SH_F3, SR_CAM }, { "uv", SY_INPUT, SH_F2, SR_UV }, { "origin", SY_INPUT, SH_F3, SR_ORIGIN },
        { "local_pos", SY_INPUT, SH_F3, SR_LOCAL }, { "vcolor", SY_INPUT, SH_F4, SR_VCOLOR }, { "tint", SY_INPUT, SH_F3, SR_TINT }, { "world_pos", SY_INPUT, SH_F3, SR_WORLD }, { "view", SY_INPUT, SH_F3, SR_VIEW },
        { "base", SY_OUTPUT, SH_F3, SR_BASE }, { "normal", SY_OUTPUT, SH_F3, SR_NORMAL }, { "emissive", SY_OUTPUT, SH_F3, SR_EMISSIVE }, { "metallic", SY_OUTPUT, SH_F1, SR_METALLIC },
        { "roughness", SY_OUTPUT, SH_F1, SR_ROUGHNESS }, { "occlusion", SY_OUTPUT, SH_F1, SR_OCCLUSION }, { "alpha", SY_OUTPUT, SH_F1, SR_ALPHA }, { "unlit", SY_OUTPUT, SH_F1, SR_UNLIT }, { "position", SY_OUTPUT, SH_F3, SR_POSITION } };
    for (size_t i = 0; i < sizeof own / sizeof *own; i++) { sh_sym *s = &c->sym[c->ns++]; memset(s, 0, sizeof *s); snprintf(s->name, sizeof s->name, "%s", own[i].n); s->kind = own[i].kind; s->type = own[i].type; s->reg = own[i].reg; s->t = sh_t(c, "ui_%s", own[i].n);
        s->dom = i < 2 ? 2 : s->reg == SR_TIME || s->reg == SR_CAM || s->reg == SR_UV ? 0 : 1; }
    { float pi = 3.14159265f; sh_val v = sh_lit(c, 1, &pi); sh_sym *s = &c->sym[c->ns++]; memset(s, 0, sizeof *s); strcpy(s->name, "PI"); s->kind = SY_CONST; s->type = SH_F1; s->reg = v.reg; s->t = v.t; }
    while (!c->bad && c->tok != TK_END) {
        char nm[40];
        if (sh_isid(c, "texture")) {
            sh_next(c); if (!sh_name(c, nm, "the texture's name")) return;
            if (c->S->ntex >= ARC__SH_TEXTURES) { sh_err(c, "a shader has up to %d textures of its own", ARC__SH_TEXTURES); return; }
            sh_sym *s = sh_add(c, nm, SY_TEX, SH_VOID); if (c->bad) return;
            s->reg = c->S->ntex; snprintf(c->S->tname[c->S->ntex++], sizeof c->S->tname[0], "%s", nm); sh_want(c, ';', "after the texture's name");
        } else if (sh_isid(c, "blend")) {
            sh_used(c, 1, "blend"); sh_next(c); if (sh_isid(c, "alpha")) c->S->blend = ARC__MB_ALPHA; else if (sh_isid(c, "add")) c->S->blend = ARC__MB_ADD; else if (!sh_isid(c, "none")) { sh_err(c, "blend alpha;  blend add;  or blend none;"); return; }
            sh_next(c); sh_want(c, ';', "after blend");
        } else if (sh_isid(c, "param") || sh_isid(c, "const")) {
            bool par = sh_isid(c, "param"); sh_next(c); bool col = sh_isid(c, "color");
            int ty = c->tok == TK_ID ? sh_type_id(c->id) : -1; if (ty < SH_F1 || ty > SH_F4) { sh_err(c, "a %s is a float, vec2, vec3, vec4 or color, not %s", par ? "param" : "const", sh_tokname(c)); return; }
            sh_next(c); if (!sh_name(c, nm, "a name")) return;
            float v[4] = { 0 }; int c0 = c->nc; c->nr = c->hi;
            if (sh_acc(c, '=')) { sh_val e = sh_expr(c); sh_fit(c, &e, ty, nm); if (!sh_const(c, c0, &e, v)) return; } else if (!par) { sh_err(c, "a const needs a value"); return; }
            if (par) {
                if (c->S->nparam >= ARC__SH_PARAMS) { sh_err(c, "a shader has up to %d params", ARC__SH_PARAMS); return; }
                sh_sym *s = sh_add(c, nm, SY_PARAM, ty); if (c->bad) return;
                int k = c->S->nparam++; arc__sh_param *q = &c->S->param[k]; memset(q, 0, sizeof *q); snprintf(q->name, sizeof q->name, "%s", nm); q->type = ty; q->color = col; memcpy(q->def, v, sizeof q->def); memcpy(q->v, v, sizeof q->v);
                s->reg = SR_PARAMS + k * 4; s->t = sh_t(c, "u_us[%d]%s", k, ty == SH_F1 ? ".x" : ty == SH_F2 ? ".xy" : ty == SH_F3 ? ".xyz" : "");
            } else { sh_val l = sh_lit(c, ty, v); sh_sym *s = sh_add(c, nm, SY_CONST, ty); if (c->bad) return; s->reg = l.reg; s->t = l.t; }
            sh_want(c, ';', "after its value");
        } else {
            int ty = c->tok == TK_ID ? sh_type_id(c->id) : -1;
            if (ty < 0) { sh_err(c, "expected param, const, texture, blend or a function, found %s", sh_tokname(c)); return; }
            sh_next(c); if (!sh_name(c, nm, "the function's name")) return;
            if (!sh_acc(c, '(')) { sh_err(c, "'%s': outside functions, write param (the game sets it) or const", nm); return; }
            sh_function(c, ty, nm);
        }
    }
    if (!c->bad && !c->S->has_surface && !c->S->has_vertex && !c->S->has_screen) sh_err(c, "there is no void surface() { ... } or void vertex() { ... }, nor a void screen() { ... } for the whole picture");
    if (c->bad) return;
    if (c->S->has_screen && (c->S->has_surface || c->S->has_vertex)) { sh_err(c, "screen() goes in a file of its own, without surface() or vertex()"); return; }
    int d = c->S->has_screen ? 1 : 2;
    if (c->use[d].line) { c->tline = c->use[d].line; sh_err(c, d == 1 ? "'%s' is for meshes: a screen() has uv, scene(uv), depth(uv), world_at(uv), screen_size, time and camera_pos" : "'%s' is for a full-screen shader's void screen() { ... }", c->use[d].name); }
}
/* compile into a record's fields (its name, file, version and handle stay); false: err says "LINE: what" and the record is as it was */
bool arc__sh_compile(arc__shader_rec *S, const char *src, char *err, size_t errn) {
    arc__shader_rec N = *S;
    N.has_surface = N.has_vertex = N.has_screen = N.uses_depth = N.pbr = N.uses_alpha = N.tex_in_helper = false; N.blend = 0; N.nparam = N.ntex = 0; N.pc_surface = N.pc_vertex = 0;
    memset(N.param, 0, sizeof N.param); memset(N.tname, 0, sizeof N.tname);
    sh_c *c = (sh_c *)calloc(1, sizeof *c); if (!c) { snprintf(err, errn, "0: out of memory"); return false; }
    c->p = src; c->line = 1; c->tline = 1; c->err = err; c->errn = errn; c->S = &N; c->loops = 1; c->out = &c->common; err[0] = 0;
    if ((unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) c->p += 3;
    c->code = (sh_ins *)calloc(SH_MAX_CODE, sizeof(sh_ins)); c->regs = (float *)calloc(SH_MAX_REGS + 4, sizeof(float));
    c->nr = c->hi = SR_FREE; c->lo = SH_MAX_REGS; sb_add(&c->common, ""); sb_add(&c->surf, ""); sb_add(&c->vert, ""); sb_add(&c->scrn, "");
    if (!c->code || !c->regs) sh_err(c, "out of memory");
    else if (strlen(src) > SH_MAX_SRC) sh_err(c, "a shader is at most 64 KB");
    else { sh_next(c); sh_program(c); }
    bool ok = !c->bad;
    if (ok) {
        for (int i = 0; i < N.nparam; i++) for (int k = 0; k < S->nparam; k++)   /* a reload keeps what the game has set */
            if (!strcmp(N.param[i].name, S->param[k].name) && N.param[i].type == S->param[k].type && S->param[k].set) { memcpy(N.param[i].v, S->param[k].v, sizeof N.param[i].v); N.param[i].set = true; }
        uint32_t t[ARC__SH_TEXTURES] = { 0 };
        for (int i = 0; i < N.ntex; i++) for (int k = 0; k < S->ntex; k++) if (!strcmp(N.tname[i], S->tname[k])) t[i] = S->tex[k];
        memcpy(N.tex, t, sizeof N.tex);
        free(S->code); free(S->regs); free(S->t_common); free(S->t_surface); free(S->t_vertex);
        N.code = c->code; N.ncode = c->nc; N.regs = c->regs; c->code = NULL; c->regs = NULL;
        if (N.has_screen) { sh_buf t = c->surf; c->surf = c->scrn; c->scrn = t; }   /* its text takes the surface's place */
        N.t_common = c->common.s; N.t_surface = c->surf.s; N.t_vertex = c->vert.s; c->common.s = c->surf.s = c->vert.s = NULL;
        N.ok = true; N.ver = ++g_sh_serial; *S = N;
    }
    for (int i = 0; i < c->mem.n; i++) free(c->mem.p[i]);
    free(c->mem.p); free(c->code); free(c->regs); free(c->common.s); free(c->surf.s); free(c->vert.s); free(c->scrn.s); free(c);
    return ok;
}

/* ---- for the renderers ---- */
arc__shader_rec *arc__sh_get(uint32_t id) { return id && id < ARC__MAX_SHADERS && arc__shaders[id].used && arc__shaders[id].ok ? &arc__shaders[id] : NULL; }
/* u_us: the params, then args, then time and whether each texture is stored bottom-up (GL's render targets), then the camera */
void arc__sh_uniforms(const arc__shader_rec *S, const float args[4], const arc__pass *P, bool gl, float out[44]) {
    memset(out, 0, sizeof(float) * 44);
    for (int i = 0; i < S->nparam; i++) memcpy(out + i * 4, S->param[i].v, sizeof(float) * 4);
    memcpy(out + 32, args, sizeof(float) * 4); out[36] = P->time;
    for (int i = 0; i < ARC__SH_TEXTURES; i++) out[37 + i] = gl && S->tex[i] && arc__textures[S->tex[i]].target ? 1.0f : 0.0f;
    out[40] = P->eye.x; out[41] = P->eye.y; out[42] = P->eye.z;
}
/* the text for one stage: 0 the vertex shader's part, 1 the pixel shader's, 2 both (HLSL is one text). Free it */
char *arc__sh_text(const arc__shader_rec *S, int stage, bool hlsl) {
    sh_buf b = { 0 };
    sb_add(&b, "#define ARC_USER 1\n"); if (S->has_surface) sb_add(&b, "#define ARC_USER_S 1\n"); if (S->has_vertex) sb_add(&b, "#define ARC_USER_V 1\n");
    if (S->pbr) sb_add(&b, "#define ARC_USER_PBR 1\n");
    sb_add(&b, hlsl ? arc__sh_pre_hlsl : arc__sh_pre_glsl); sb_add(&b, hlsl ? "#define US_UNROLL [unroll]\n" : "#define US_UNROLL\n");
    sb_add(&b, arc__sh_lib);
    for (int i = 0; i < ARC__SH_TEXTURES; i++) {
        const char *t = i ? "mtex" : "dtex";
        if (hlsl) sb_add(&b, arc_fmt("vec4 ul_tex%d(vec2 q) { return %s.Sample(ul_smp%d, q); }\n", i, t, i));
        else if (stage == 1) sb_add(&b, arc_fmt("vec4 ul_tex%d(vec2 q) { return texture(u_%s, vec2(q.x, u_us[9].%c > 0.5 ? 1.0 - q.y : q.y)); }\n", i, t, i ? 'z' : 'y'));
        else sb_add(&b, arc_fmt("vec4 ul_tex%d(vec2 q) { return vec4(1.0, 1.0, 1.0, 1.0); }\n", i));
    }
    sb_add(&b, S->t_common);
    if (stage != 0) sb_add(&b, S->t_surface);
    if (stage != 1) sb_add(&b, S->t_vertex);
    sb_add(&b, "void ul_common(vec2 q, vec3 wp, vec3 lp, vec3 org, vec4 vc, vec3 ti, vec3 n) {\n"
               "  ui_time = u_us[9].x; ui_args = u_us[8]; ui_camera_pos = u_us[10].xyz; ui_uv = q; ui_world_pos = wp; ui_local_pos = lp; ui_origin = org; ui_vcolor = vc; ui_tint = ti; ui_view = ul_norm(ui_camera_pos - wp);\n"
               "  ui_normal = n; ui_position = wp; ui_base = vc.xyz * ti; ui_emissive = vec3(0.0, 0.0, 0.0); ui_metallic = 0.0; ui_roughness = 1.0; ui_occlusion = 1.0; ui_alpha = 1.0; ui_unlit = 0.0;\n}\n");
    if (hlsl) { sb_add(&b, "#undef US_UNROLL\n"); sb_add(&b, arc__sh_post_hlsl); }
    return b.s;
}
/* 0.10.58 the full-screen shaders of a pass's post settings that can run (compiled, with a screen()), in order; depth: one reads it */
int arc__sh_screens(const float *post, uint32_t ids[ARC_POST_SHADERS], bool *depth) {
    int n = 0; *depth = false;
    for (int i = 0; i < ARC_POST_SHADERS; i++) {
        uint32_t id = post[ARC__POST_SH0 + i] > 0 ? (uint32_t)post[ARC__POST_SH0 + i] : 0; const arc__shader_rec *S = arc__sh_get(id); if (!S) continue;
        if (!S->has_screen) { arc__hint("shader-mesh-on-screen", "shader %s has no screen(): it is for meshes, not arc_post.shaders", S->name); continue; }
        ids[n++] = id; *depth = *depth || S->uses_depth;
    }
    return n;
}
/* 0.10.58 a full-screen shader's u_us[16]: as above to [10], then the pass's ivp (4), then width, height, the depth where nothing
   was drawn and the nearest one */
void arc__sh_screen_uniforms(const arc__shader_rec *S, const arc__pass *P, bool gl, int w, int h, float out[64]) {
    static const float none[4] = { 0 }; arc__sh_uniforms(S, none, P, gl, out); memcpy(out + 44, P->ivp, sizeof(float) * 16);
    out[60] = (float)w; out[61] = (float)h; out[62] = P->zrev ? 0.0f : 1.0f; out[63] = P->zrev ? 1.0f : 0.0f;
}
/* its whole pixel shader: GLSL after POST_VS (v_uv from the bottom left; the picture on u_scene, the depth on u_sdepth), or HLSL's
   ps_user after vs_post (t26, t27) */
char *arc__sh_screen_text(const arc__shader_rec *S, bool hlsl) {
    sh_buf b = { 0 };
    if (hlsl) {
        sb_add(&b, "cbuffer US : register(b4) { float4 u_us[16]; };\n#define US_G static\n#define vec2 float2\n#define vec3 float3\n#define vec4 float4\n#define ivec3 int3\n#define mix lerp\n#define fract frac\n#define US_UNROLL [unroll]\n"
                   "Texture2D u_scene : register(t26); Texture2D u_sdepth : register(t27); Texture2D u_dtex : register(t10); Texture2D u_mtex : register(t11);\n"
                   "SamplerState u_lin : register(s0); SamplerState ul_smp0 : register(s7); SamplerState ul_smp1 : register(s8);\n");
        sb_add(&b, arc__sh_lib);
        sb_add(&b, "vec3 ul_scene(vec2 q) { return u_scene.SampleLevel(u_lin, q, 0).rgb; }\nfloat ul_raw(int x, int y) { return u_sdepth.Load(int3(x, y, 0)).r; }\n"
                   "vec4 ul_tex0(vec2 q) { return u_dtex.SampleLevel(ul_smp0, q, 0); }\nvec4 ul_tex1(vec2 q) { return u_mtex.SampleLevel(ul_smp1, q, 0); }\n");
    } else {
        sb_add(&b, "in vec2 v_uv; out vec4 o_col; uniform highp vec4 u_us[16]; uniform sampler2D u_scene, u_dtex, u_mtex; uniform highp sampler2D u_sdepth;\n#define US_G\n#define US_UNROLL\n");
        sb_add(&b, arc__sh_lib);
        sb_add(&b, "vec3 ul_scene(vec2 q) { return textureLod(u_scene, vec2(q.x, 1.0 - q.y), 0.0).rgb; }\nfloat ul_raw(int x, int y) { return texelFetch(u_sdepth, ivec2(x, int(u_us[15].y) - 1 - y), 0).r; }\n"
                   "vec4 ul_tex0(vec2 q) { return textureLod(u_dtex, vec2(q.x, u_us[9].y > 0.5 ? 1.0 - q.y : q.y), 0.0); }\nvec4 ul_tex1(vec2 q) { return textureLod(u_mtex, vec2(q.x, u_us[9].z > 0.5 ? 1.0 - q.y : q.y), 0.0); }\n");
    }
    sb_add(&b, "US_G vec3 ui_pixel; US_G vec2 ui_screen_size;\n"
               "vec3 ul_un(vec2 n, float d) { vec4 p = u_us[11] * n.x + u_us[12] * n.y + u_us[13] * (d * 2.0 - 1.0) + u_us[14]; return p.xyz / (abs(p.w) < 1e-20 ? 1e-20 : p.w); }\n"
               "vec3 ul_world_at(vec2 q) {\n"
               "  int x = int(clamp(q.x * u_us[15].x, 0.0, u_us[15].x - 1.0)); int y = int(clamp(q.y * u_us[15].y, 0.0, u_us[15].y - 1.0)); float d = ul_raw(x, y);\n"
               "  vec2 n = vec2((float(x) + 0.5) / u_us[15].x * 2.0 - 1.0, 1.0 - (float(y) + 0.5) / u_us[15].y * 2.0);\n"
               "  if (d != u_us[15].z) { return ul_un(n, d); }\n"
               "  vec3 a = ul_un(n, u_us[15].w); return a + ul_norm(ul_un(n, 0.5) - a) * 100000.0;\n}\n"
               "float ul_depth(vec2 q) { return length(ul_world_at(q) - u_us[10].xyz); }\n");
    sb_add(&b, S->t_common); sb_add(&b, S->t_surface);
    sb_add(&b, hlsl ? "float4 ps_user(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n  ui_uv = uv;\n" : "void main() {\n  ui_uv = vec2(v_uv.x, 1.0 - v_uv.y);\n");
    sb_add(&b, "  ui_time = u_us[9].x; ui_camera_pos = u_us[10].xyz; ui_screen_size = u_us[15].xy; ui_pixel = ul_scene(ui_uv);\n  us_screen();\n  vec4 r = vec4(min(max(ui_pixel, 0.0), 1.0), 1.0);\n");
    sb_add(&b, hlsl ? "  return r;\n}\n" : "  o_col = r;\n}\n");
    return b.s;
}
/* the software renderer's: a whole picture, from src to dst (8-bit RGBA, w x h) */
void arc__sh_screen_run(arc__shader_rec *S, const arc__pass *P, const uint8_t *src, uint8_t *dst, int w, int h, float (*depth)(int, int), void (*tex)(const arc__tex_rec *, float, float, float, float *)) {
    static const float none[4] = { 0 }; arc__sh_bind(S, none, P, tex); g_sh_uvr = 0; float *R = S->regs;
    g_scr.px = src; g_scr.w = w; g_scr.h = h; g_scr.depth = depth; memcpy(g_scr.ivp, P->ivp, sizeof g_scr.ivp); g_scr.empty = P->zrev ? 0.0f : 1.0f; g_scr.nearest = P->zrev ? 1.0f : 0.0f;
    g_scr.eye[0] = P->eye.x; g_scr.eye[1] = P->eye.y; g_scr.eye[2] = P->eye.z; R[SR_LOCAL] = (float)w; R[SR_LOCAL + 1] = (float)h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++, src += 4, dst += 4) {
        R[SR_UV] = ((float)x + 0.5f) / (float)w; R[SR_UV + 1] = ((float)y + 0.5f) / (float)h; for (int i = 0; i < 3; i++) R[SR_BASE + i] = (float)src[i] / 255.0f;
        sh_run(S->code, S->pc_surface, R);
        for (int i = 0; i < 3; i++) { float c = R[SR_BASE + i]; dst[i] = (uint8_t)((c > 0 ? c < 1 ? c : 1 : 0) * 255.0f + 0.5f); }
        dst[3] = 255;
    }
    g_scr.px = NULL; g_scr.depth = NULL;
}
/* the software renderer: once a batch, then a vertex or a pixel at a time */
void arc__sh_bind(arc__shader_rec *S, const float args[4], const arc__pass *P, void (*tex)(const arc__tex_rec *, float, float, float, float *)) {
    float *R = S->regs; R[SR_TIME] = P->time; memcpy(R + SR_ARGS, args, sizeof(float) * 4); R[SR_CAM] = P->eye.x; R[SR_CAM + 1] = P->eye.y; R[SR_CAM + 2] = P->eye.z;
    for (int i = 0; i < S->nparam; i++) memcpy(R + SR_PARAMS + i * 4, S->param[i].v, sizeof(float) * 4);
    g_sh_tex = tex; for (int i = 0; i < ARC__SH_TEXTURES; i++) g_sh_t[i] = S->tex[i] && arc__textures[S->tex[i]].used ? &arc__textures[S->tex[i]] : NULL;
}
static void sh_common(float *R, const arc__sh_point *q) {
    memcpy(R + SR_UV, q->uv, 8); memcpy(R + SR_WORLD, q->world, 12); memcpy(R + SR_POSITION, q->world, 12); memcpy(R + SR_LOCAL, q->local, 12); memcpy(R + SR_ORIGIN, q->origin, 12);
    memcpy(R + SR_VCOLOR, q->vcolor, 16); memcpy(R + SR_TINT, q->tint, 12); memcpy(R + SR_NORMAL, q->normal, 12);
    float v[3] = { R[SR_CAM] - q->world[0], R[SR_CAM + 1] - q->world[1], R[SR_CAM + 2] - q->world[2] }, l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 1e-20f) l = 1e-20f;
    for (int i = 0; i < 3; i++) { R[SR_VIEW + i] = v[i] / l; R[SR_BASE + i] = q->vcolor[i] * q->tint[i]; R[SR_EMISSIVE + i] = 0; }
    R[SR_METALLIC] = 0; R[SR_ROUGHNESS] = R[SR_OCCLUSION] = R[SR_ALPHA] = 1; R[SR_UNLIT] = 0;
}
void arc__sh_vertex(arc__shader_rec *S, arc__sh_point *q) {
    float *R = S->regs; sh_common(R, q); sh_run(S->code, S->pc_vertex, R);
    if (sh_finite(R + SR_POSITION, 3)) memcpy(q->world, R + SR_POSITION, 12);
    if (sh_finite(R + SR_NORMAL, 3)) memcpy(q->normal, R + SR_NORMAL, 12);
}
bool arc__sh_surface(arc__shader_rec *S, arc__sh_point *q, float uv_ratio) {   /* false: discarded */
    float *R = S->regs; g_sh_uvr = uv_ratio; sh_common(R, q);
    memcpy(R + SR_BASE, q->base, 12); R[SR_METALLIC] = q->metallic; R[SR_ROUGHNESS] = q->roughness; R[SR_OCCLUSION] = q->occlusion; R[SR_UNLIT] = q->unlit;
    if (!sh_run(S->code, S->pc_surface, R)) return false;
    memcpy(q->base, R + SR_BASE, 12); memcpy(q->normal, R + SR_NORMAL, 12); memcpy(q->emissive, R + SR_EMISSIVE, 12);
    if (!sh_finite(q->base, 3)) memset(q->base, 0, 12);
    if (!sh_finite(q->normal, 3)) { q->normal[0] = q->normal[2] = 0; q->normal[1] = 1; }
    if (!sh_finite(q->emissive, 3)) memset(q->emissive, 0, 12);
    q->metallic = R[SR_METALLIC]; q->roughness = R[SR_ROUGHNESS]; q->occlusion = R[SR_OCCLUSION]; q->alpha = R[SR_ALPHA]; q->unlit = R[SR_UNLIT];
    return true;
}

/* ---- the game's side ---- */
static arc__shader_rec *sh_new(uint32_t *id, const char *name) {
    for (uint32_t i = 1; i < ARC__MAX_SHADERS; i++) if (!arc__shaders[i].used) { arc__shader_rec *S = &arc__shaders[i]; memset(S, 0, sizeof *S); S->used = true; snprintf(S->name, sizeof S->name, "%s", name && *name ? name : "shader"); *id = i; return S; }
    fprintf(stderr, "ARC error shader %s: more than %d shaders\n", name ? name : "", ARC__MAX_SHADERS - 1); *id = 0; return NULL;
}
static bool sh_take(arc__shader_rec *S, const char *src) {   /* compile, say what is wrong as FILE:LINE: ..., keep the old one */
    char e[256]; if (arc__sh_compile(S, src, e, sizeof e)) { S->err[0] = 0; return true; }
    snprintf(S->err, sizeof S->err, "%s:%s", S->name, e); fprintf(stderr, "ARC error shader %s\n", S->err); fflush(stderr); return false;
}
static char g_sh_err[480];
arc_shader arc_shader_create(const char *name, const char *source) {
    uint32_t id; arc_shader s = { 0 }; arc__shader_rec *S = sh_new(&id, name); if (!S) return s;
    if (!sh_take(S, source ? source : "")) { snprintf(g_sh_err, sizeof g_sh_err, "%s", S->err); S->used = false; return s; }
    s.id = id; return s;
}
static char *sh_read(const char *path) {
    size_t mark = arc_arena_mark(arc_frame()), n = 0; uint8_t *d = path ? arc_file_read(path, arc_frame(), &n) : NULL; char *t = NULL;
    if (d) { t = (char *)arc__xalloc(n + 1); memcpy(t, d, n); t[n] = 0; }
    arc_arena_pop(arc_frame(), mark); return t;
}
arc_shader arc_shader_load(const char *path) {
    uint32_t id; arc_shader s = { 0 }; char *t = sh_read(path);
    if (!t) { snprintf(g_sh_err, sizeof g_sh_err, "%s: not found", path ? path : "(null)"); fprintf(stderr, "ARC error shader %s\n", g_sh_err); return s; }
    arc__shader_rec *S = sh_new(&id, path); if (!S) { free(t); return s; }
    sh_take(S, t); free(t); s.id = id;   /* (one with a mistake keeps its handle and draws nothing special: saving it again puts it right under --hot) */
    arc__hot_watch(ARC__HOT_SHADER, id, path); return s;
}
bool arc__shader_reload(uint32_t id, const char *path) {
    if (!id || id >= ARC__MAX_SHADERS || !arc__shaders[id].used) return true;
    char *t = sh_read(path); if (!t) return false; bool ok = sh_take(&arc__shaders[id], t); free(t); return ok;
}
static arc__shader_rec *sh_of(arc_shader s) { return s.id && s.id < ARC__MAX_SHADERS && arc__shaders[s.id].used ? &arc__shaders[s.id] : NULL; }
void arc_shader_destroy(arc_shader s) {
    arc__shader_rec *S = sh_of(s); if (!S) return;
    for (int i = 0; i < ARC__MAX_MESHES; i++) if (arc__meshes[i].shader == s.id) arc__meshes[i].shader = 0;
    free(S->code); free(S->regs); free(S->t_common); free(S->t_surface); free(S->t_vertex); memset(S, 0, sizeof *S);
}
const char *arc_shader_error(arc_shader s) { arc__shader_rec *S = sh_of(s); return S ? (S->err[0] ? S->err : NULL) : g_sh_err[0] ? g_sh_err : "no such shader"; }
static bool sh_set(arc_shader s, const char *name, const float *v, int n) {
    arc__shader_rec *S = sh_of(s); if (!S || !name || !S->ok) return false;
    for (int i = 0; i < S->nparam; i++) if (!strcmp(S->param[i].name, name)) {
        for (int k = 0; k < 4; k++) S->param[i].v[k] = k < S->param[i].type ? (n == 1 ? v[0] : v[k]) : 0;
        S->param[i].set = true; return true;
    }
    arc__hint("shader-param", "arc_shader_set: shader %s has no param '%s'", S->name, name); return false;
}
bool arc_shader_set(arc_shader s, const char *param, float v) { return sh_set(s, param, &v, 1); }
bool arc_shader_set_vec(arc_shader s, const char *param, float x, float y, float z, float w) { float v[4] = { x, y, z, w }; return sh_set(s, param, v, 4); }
bool arc_shader_set_color(arc_shader s, const char *param, uint32_t rgb) { float v[4]; arc__unpack_rgb(rgb, v); v[3] = 1; return sh_set(s, param, v, 4); }
bool arc_shader_set_texture(arc_shader s, const char *name, arc_texture t) {
    arc__shader_rec *S = sh_of(s); if (!S || !name || !S->ok) return false;
    for (int i = 0; i < S->ntex; i++) if (!strcmp(S->tname[i], name)) { S->tex[i] = t.id < ARC__MAX_TEXTURES ? t.id : 0; return true; }
    arc__hint("shader-texture", "arc_shader_set_texture: shader %s has no texture '%s'", S->name, name); return false;
}
void arc_mesh_set_shader(arc_mesh m, arc_shader s) {
    if (!m.id || m.id >= ARC__MAX_MESHES || !arc__meshes[m.id].used) return;
    for (uint32_t p = arc__mesh_first_part(m.id); p; p = arc__meshes[p].part_next) arc__meshes[p].shader = sh_of(s) ? s.id : 0;   /* 0.10.61 */
    arc__meshes[m.id].shader = sh_of(s) ? s.id : 0; if (arc__meshes[m.id].pending) arc__meshes[m.id].pend_set |= 64;
}
void arc__sh_frame_json(arc_json *j) {   /* in the frame dump: each shader, its params now */
    int n = 0; for (int i = 1; i < ARC__MAX_SHADERS; i++) n += arc__shaders[i].used; if (!n) return;
    arc_json_arr_k(j, "shaders");
    for (int i = 1; i < ARC__MAX_SHADERS; i++) { const arc__shader_rec *S = &arc__shaders[i]; if (!S->used) continue;
        arc_json_obj(j); arc_json_str_k(j, "name", S->name); arc_json_bool_k(j, "ok", S->ok && !S->err[0]); arc_json_str_k(j, "kind", S->has_screen ? "screen" : "mesh"); if (S->err[0]) arc_json_str_k(j, "error", S->err);
        arc_json_obj_k(j, "params"); for (int k = 0; k < S->nparam; k++) { const arc__sh_param *q = &S->param[k]; if (q->type == 1) arc_json_num_k(j, q->name, q->v[0]); else { arc_json_arr_k(j, q->name); for (int c = 0; c < q->type; c++) arc_json_num(j, q->v[c]); arc_json_end(j); } } arc_json_end(j);
        arc_json_end(j); }
    arc_json_end(j);
}
/* `shader` lists them, `shader check FILE` compiles a file and says what is wrong, `shader NAME PARAM V [V V V]` or `shader NAME PARAM #RRGGBB` sets a param (NAME: part of its name) */
void arc__sh_command(int argc, const char **argv) {
    if (argc >= 3 && !strcmp(argv[1], "check")) {
        char *t = sh_read(argv[2]), e[256]; if (!t) { printf("ARC error shader %s: not found\n", argv[2]); fflush(stdout); return; }
        arc__shader_rec N; memset(&N, 0, sizeof N); if (arc__sh_compile(&N, t, e, sizeof e)) { printf("ARC ok shader %s: %s, %d params, %d textures, %d steps\n", argv[2], N.has_screen ? "full-screen" : "for meshes", N.nparam, N.ntex, N.ncode); free(N.code); free(N.regs); free(N.t_common); free(N.t_surface); free(N.t_vertex); }
        else printf("ARC error shader %s:%s\n", argv[2], e);
        free(t); fflush(stdout); return;
    }
    if (argc < 4) {
        for (int i = 1; i < ARC__MAX_SHADERS; i++) { const arc__shader_rec *S = &arc__shaders[i]; if (!S->used) continue; printf("ARC shader %s%s", S->name, S->err[0] ? " (has a mistake)" : "");
            for (int k = 0; k < S->nparam; k++) { printf(" %s=", S->param[k].name); for (int c = 0; c < S->param[k].type; c++) printf(c ? ",%g" : "%g", S->param[k].v[c]); } printf("\n"); }
        printf("ARC ok shader\n"); fflush(stdout); return;
    }
    for (uint32_t i = 1; i < ARC__MAX_SHADERS; i++) {
        arc__shader_rec *S = &arc__shaders[i]; if (!S->used || !strstr(S->name, argv[1])) continue;
        for (int k = 0; k < S->nparam; k++) if (!strcmp(S->param[k].name, argv[2])) {
            arc_shader s = { i }; if (argv[3][0] == '#') arc_shader_set_color(s, argv[2], (uint32_t)strtoul(argv[3] + 1, NULL, 16));
            else { float v[4] = { 0 }; for (int c = 0; c < 4 && 3 + c < argc; c++) v[c] = (float)atof(argv[3 + c]); sh_set(s, argv[2], v, argc == 4 ? 1 : 4); }
            printf("ARC ok shader %s %s\n", S->name, argv[2]); fflush(stdout); return; }
        printf("ARC error shader %s has no param %s\n", S->name, argv[2]); fflush(stdout); return;
    }
    printf("ARC error no shader named %s\n", argv[1]); fflush(stdout);
}

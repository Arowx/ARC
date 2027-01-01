/* ARC OpenGL backend: OpenGL 3.3 core (Linux) and OpenGL ES 3.0 / WebGL2 (web, with ARC_GLES).
 * Instanced mesh drawing, one dynamic buffer per stream, no GL extension libraries. */
#include "arc_internal.h"

#if defined(ARC_GLES)
#include <GLES3/gl3.h>
#if defined(__EMSCRIPTEN__)
#include <emscripten/html5.h>   /* WebGL extensions (compressed textures) are switched on by name */
#endif
#define GLSL_HEADER "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#define GLF(ret, name, args)
#define ARC_GL_LOAD() true
#else
#include <GL/gl.h>
#include <GL/glext.h>
#define GLSL_HEADER "#version 330 core\n"
/* functions beyond OpenGL 1.1 are loaded at runtime by the platform (glXGetProcAddress / wglGetProcAddress) */
#define ARC_GL_FUNCS(X) \
    X(GLuint, glCreateShader, (GLenum)) X(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
    X(void, glCompileShader, (GLuint)) X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(GLuint, glCreateProgram, (void)) X(void, glDeleteProgram, (GLuint)) X(void, glAttachShader, (GLuint, GLuint)) X(void, glLinkProgram, (GLuint)) \
    X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(void, glUseProgram, (GLuint)) X(GLint, glGetUniformLocation, (GLuint, const GLchar *)) X(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *)) \
    X(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) X(void, glUniform4fv, (GLint, GLsizei, const GLfloat *)) \
    X(void, glUniform2f, (GLint, GLfloat, GLfloat)) X(void, glUniform1i, (GLint, GLint)) \
    X(void, glGenBuffers, (GLsizei, GLuint *)) X(void, glBindBuffer, (GLenum, GLuint)) X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
    X(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *)) X(void, glDeleteBuffers, (GLsizei, const GLuint *)) \
    X(void, glGenVertexArrays, (GLsizei, GLuint *)) X(void, glBindVertexArray, (GLuint)) X(void, glDeleteVertexArrays, (GLsizei, const GLuint *)) \
    X(void, glEnableVertexAttribArray, (GLuint)) X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    X(void, glVertexAttribDivisor, (GLuint, GLuint)) X(void, glDrawElementsInstanced, (GLenum, GLsizei, GLenum, const void *, GLsizei)) \
    X(void, glDrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei)) \
    X(void, glActiveTexture, (GLenum)) X(void, glUniform1f, (GLint, GLfloat)) \
    X(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
    X(void, glGenFramebuffers, (GLsizei, GLuint *)) X(void, glBindFramebuffer, (GLenum, GLuint)) X(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
    X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) X(GLenum, glCheckFramebufferStatus, (GLenum)) \
    X(void, glGenRenderbuffers, (GLsizei, GLuint *)) X(void, glBindRenderbuffer, (GLenum, GLuint)) X(void, glDeleteRenderbuffers, (GLsizei, const GLuint *)) \
    X(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    X(void, glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) X(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(void, glGenerateMipmap, (GLenum)) X(void, glVertexAttrib4f, (GLuint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, glDrawBuffers, (GLsizei, const GLenum *)) \
    X(void, glTexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, glTexSubImage3D, (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(const GLubyte *, glGetStringi, (GLenum, GLuint)) X(void, glCompressedTexImage2D, (GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void *)) \
    X(void, glGenQueries, (GLsizei, GLuint *)) X(void, glBeginQuery, (GLenum, GLuint)) X(void, glEndQuery, (GLenum)) \
    X(void, glGetQueryObjectuiv, (GLuint, GLenum, GLuint *)) X(void, glGetQueryObjectui64v, (GLuint, GLenum, GLuint64 *))
#define GLDECL(ret, name, args) static ret (APIENTRYP p_##name) args;
ARC_GL_FUNCS(GLDECL)
#define glGenQueries p_glGenQueries
#define glBeginQuery p_glBeginQuery
#define glEndQuery p_glEndQuery
#define glGetQueryObjectuiv p_glGetQueryObjectuiv
#define glGetQueryObjectui64v p_glGetQueryObjectui64v
#define glCreateShader p_glCreateShader
#define glShaderSource p_glShaderSource
#define glCompileShader p_glCompileShader
#define glGetShaderiv p_glGetShaderiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glCreateProgram p_glCreateProgram
#define glDeleteProgram p_glDeleteProgram
#define glAttachShader p_glAttachShader
#define glLinkProgram p_glLinkProgram
#define glGetProgramiv p_glGetProgramiv
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glUseProgram p_glUseProgram
#define glGetUniformLocation p_glGetUniformLocation
#define glBindAttribLocation p_glBindAttribLocation
#define glUniformMatrix4fv p_glUniformMatrix4fv
#define glUniform4fv p_glUniform4fv
#define glUniform2f p_glUniform2f
#define glUniform1i p_glUniform1i
#define glGenBuffers p_glGenBuffers
#define glBindBuffer p_glBindBuffer
#define glBufferData p_glBufferData
#define glBufferSubData p_glBufferSubData
#define glDeleteBuffers p_glDeleteBuffers
#define glGenVertexArrays p_glGenVertexArrays
#define glBindVertexArray p_glBindVertexArray
#define glDeleteVertexArrays p_glDeleteVertexArrays
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glVertexAttribPointer p_glVertexAttribPointer
#define glVertexAttribDivisor p_glVertexAttribDivisor
#define glDrawElementsInstanced p_glDrawElementsInstanced
#define glDrawArraysInstanced p_glDrawArraysInstanced
#define glActiveTexture p_glActiveTexture
#define glUniform1f p_glUniform1f
#define glBlendFuncSeparate p_glBlendFuncSeparate
#define glGenFramebuffers p_glGenFramebuffers
#define glBindFramebuffer p_glBindFramebuffer
#define glDeleteFramebuffers p_glDeleteFramebuffers
#define glFramebufferTexture2D p_glFramebufferTexture2D
#define glCheckFramebufferStatus p_glCheckFramebufferStatus
#define glGenRenderbuffers p_glGenRenderbuffers
#define glBindRenderbuffer p_glBindRenderbuffer
#define glDeleteRenderbuffers p_glDeleteRenderbuffers
#define glRenderbufferStorage p_glRenderbufferStorage
#define glFramebufferRenderbuffer p_glFramebufferRenderbuffer
#define glRenderbufferStorageMultisample p_glRenderbufferStorageMultisample
#define glBlitFramebuffer p_glBlitFramebuffer
#define glGenerateMipmap p_glGenerateMipmap
#define glVertexAttrib4f p_glVertexAttrib4f
#define glDrawBuffers p_glDrawBuffers
#define glTexImage3D p_glTexImage3D
#define glTexSubImage3D p_glTexSubImage3D
#define glGetStringi p_glGetStringi
#define glCompressedTexImage2D p_glCompressedTexImage2D
void *arc__gl_get_proc(const char *name);    /* provided by the platform */
static bool arc_gl_load(void) {
    bool ok = true;
#define GLLOAD(ret, name, args) p_##name = (ret (APIENTRYP) args)arc__gl_get_proc(#name); if (!p_##name) { fprintf(stderr, "ARC error missing GL function %s\n", #name); ok = false; }
    ARC_GL_FUNCS(GLLOAD)
    return ok;
}
#define ARC_GL_LOAD() arc_gl_load()
#endif

/* Meshes: skinning and the instance transform in the vertex shader; per-pixel lighting, texture, rim and fog in the
   fragment shader. The software renderer (arc_soft.c, shade()) uses the same formula. */
static const char *MESH_VS =
    "layout(location=0) in vec3 a_pos; layout(location=1) in vec3 a_nrm; layout(location=2) in vec4 a_col; layout(location=3) in vec2 a_uv;\n"
    "layout(location=4) in vec4 a_joint; layout(location=5) in vec4 a_weight;\n"
    "layout(location=6) in vec4 i_m0; layout(location=7) in vec4 i_m1; layout(location=8) in vec4 i_m2; layout(location=9) in vec4 i_m3;\n"
    "layout(location=10) in vec4 i_tint; layout(location=11) in vec4 i_par; layout(location=12) in vec4 i_ext;\n"
    "layout(location=13) in vec4 i_fx0; layout(location=14) in vec4 i_fx1; layout(location=15) in vec4 i_uvx;\n"
    "uniform mat4 u_vp; uniform float u_flip; uniform highp sampler2D u_bones; uniform vec4 u_btm;\n"
    "uniform vec4 u_pat[4]; uniform vec4 u_pjm[32];\n"   /* 0.10.1 paint pattern (see arc__pattern) */
    "out vec3 v_wp; out vec3 v_n; out vec4 v_col; out vec2 v_uv; flat out vec4 v_tint; flat out vec4 v_par; flat out vec4 v_ext;\n"
    "out vec3 v_op; flat out vec4 v_fx0; flat out vec4 v_fx1; out vec3 v_bp; out float v_pm;\n"
    "mat4 bone(int b) {\n"
    "  int x = (b % 512) * 3, y = b / 512;\n"
    "  vec4 r0 = texelFetch(u_bones, ivec2(x, y), 0), r1 = texelFetch(u_bones, ivec2(x + 1, y), 0), r2 = texelFetch(u_bones, ivec2(x + 2, y), 0);\n"
    "  return mat4(r0.x, r1.x, r2.x, 0.0, r0.y, r1.y, r2.y, 0.0, r0.z, r1.z, r2.z, 0.0, r0.w, r1.w, r2.w, 1.0);\n"
    "}\n"
    "#ifdef ARC_USER\nflat out vec3 v_org;\n#endif\n"
    "uniform vec4 wds[10];\n" ARC__SWAY_SRC   /* 0.10.78 */
    "/*USER*/"   /* 0.10.52 a custom shader's text goes in here (see gl_user_program) */
    "void main() {\n"
    "  vec4 p = vec4(a_pos, 1.0); vec3 n = a_nrm;\n"
    "  if (i_ext.y > 0.5) {\n"
    "    int b0 = int(i_ext.x + 0.5);\n"
    "    mat4 S = bone(b0 + int(a_joint.x + 0.5)) * a_weight.x + bone(b0 + int(a_joint.y + 0.5)) * a_weight.y\n"
    "           + bone(b0 + int(a_joint.z + 0.5)) * a_weight.z + bone(b0 + int(a_joint.w + 0.5)) * a_weight.w;\n"
    "    p = vec4((S * p).xyz, 1.0); n = mat3(S) * n;\n"
    "  }\n"
    "  mat4 M = mat4(i_m0, i_m1, i_m2, i_m3);\n"
    "  vec4 wp = M * p;\n"
    "  if (i_ext.y > 0.0 && i_ext.y < 0.5) wp.xyz += sway(wp.xyz, i_m3.xyz, p.y, length(i_m1.xyz), i_ext.x, i_ext.y, a_col.a);\n"   /* 0.10.78 */
    "  v_wp = wp.xyz; v_n = mat3(M) * n; v_col = a_col; v_uv = vec2((1.0 + i_uvx.x) * a_uv.x + i_uvx.y * a_uv.y, i_uvx.z * a_uv.x + (1.0 + i_uvx.w) * a_uv.y) + i_fx1.xy; v_tint = vec4(i_tint.rgb * (vec3(1.0) + u_btm.rgb), i_tint.a); v_par = i_par; v_ext = i_ext;\n"
    "  v_op = p.xyz; v_fx0 = i_fx0; v_fx1 = i_fx1;\n"
    "  v_bp = a_pos; v_pm = 1.0;\n"   /* 0.10.1 the bind pose; whether the strongest joint's part takes the pattern */
    "  if (u_pat[0].x > 0.5) { v_pm = u_pat[3].w;\n"
    "    if (i_ext.y > 0.5) { float bw = a_weight.x, jj = a_joint.x; if (a_weight.y > bw) { bw = a_weight.y; jj = a_joint.y; } if (a_weight.z > bw) { bw = a_weight.z; jj = a_joint.z; } if (a_weight.w > bw) jj = a_joint.w;\n"
    "      int ji = int(jj + 0.5) & 127; v_pm = u_pjm[ji / 4][ji % 4]; } }\n"
    "#ifdef ARC_USER\n  v_org = i_m3.xyz;\n#endif\n"
    "#ifdef ARC_USER_V\n"
    "  ul_common(v_uv, wp.xyz, v_op, i_m3.xyz, v_col, v_tint.rgb, ul_norm(v_n)); us_vertex(); wp.xyz = ui_position; v_wp = ui_position; v_n = ui_normal;\n"
    "#endif\n"
    "  if (i_fx0.w > 0.0) {\n"   /* outline hull: out along the normal bent away from the model's origin */
    "    vec3 nn = normalize(v_n), cd = wp.xyz - i_m3.xyz; float cl = length(cd); vec3 dir = cl > 1e-6 ? nn + cd / cl : nn; float dl = length(dir);\n"
    "    wp.xyz += (dl > 1e-4 ? dir / dl : nn) * i_fx0.w; v_wp = wp.xyz;\n"
    "  }\n"
    "  gl_Position = u_vp * wp; gl_Position.y *= u_flip;\n"
    "#ifdef ARC_ZFIX\n"   /* 0.7.2 reversed-Z without clip control: 0..1 clip z into GL's -1..1 */
    "  gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;\n"
    "#endif\n"
    "}\n";
static const char *MESH_FS =
    "in vec3 v_wp; in vec3 v_n; in vec4 v_col; in vec2 v_uv; flat in vec4 v_tint; flat in vec4 v_par; flat in vec4 v_ext;\n"
    "in vec3 v_op; flat in vec4 v_fx0; flat in vec4 v_fx1; uniform float u_time; in vec3 v_bp; in float v_pm; uniform vec4 u_pat[4];\n"
    "uint dn_h(ivec3 c) { uint h = (uint(c.x) * 73856093u) ^ (uint(c.y) * 19349663u) ^ (uint(c.z) * 83492791u); h ^= h >> 13u; h *= 0x5bd1e995u; h ^= h >> 15u; return h; }\n"
    "float dn_c(ivec3 c) { return float(dn_h(c) & 0xFFFFFFu) / 16777215.0; }\n"
    "float dn_v(vec3 p) {\n"
    "  vec3 fl = floor(p), f = p - fl; ivec3 i = ivec3(fl); f = f * f * (3.0 - 2.0 * f);\n"
    "  float a = mix(dn_c(i), dn_c(i + ivec3(1, 0, 0)), f.x), b = mix(dn_c(i + ivec3(0, 1, 0)), dn_c(i + ivec3(1, 1, 0)), f.x);\n"
    "  float c = mix(dn_c(i + ivec3(0, 0, 1)), dn_c(i + ivec3(1, 0, 1)), f.x), d = mix(dn_c(i + ivec3(0, 1, 1)), dn_c(i + ivec3(1, 1, 1)), f.x);\n"
    "  return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);\n"
    "}\n"
    "float pat_m(vec3 p, vec3 fn) {\n"   /* 0.10.1 a paint pattern at a bind-pose point (as the software renderer's pattern_at) */
    "  float k = u_pat[0].x, is = u_pat[0].y, w = u_pat[0].z, o = u_pat[0].w, ca = u_pat[1].x, sa = u_pat[1].y;\n"
    "  if (k < 1.5) { float t = (p.x * ca + p.y * sa) * is + o, m = fract(t) < w ? 1.0 : 0.0;\n"
    "    if (u_pat[1].z > 0.5) { float t2 = (p.y * ca - p.x * sa) * is + o; if (fract(t2) < w) m = 1.0; } return m; }\n"
    "  if (k < 3.5) { vec3 an = abs(fn); int ax = (an.x >= an.y && an.x >= an.z) ? 0 : (an.y >= an.z ? 1 : 2);\n"
    "    float u = ax == 0 ? p.z : p.x, v = ax == 1 ? p.z : p.y, ru = (u * ca - v * sa) * is + o, rv = (u * sa + v * ca) * is + o;\n"
    "    if (k < 2.5) { float c = floor(ru) + floor(rv); return c - 2.0 * floor(c * 0.5); }\n"
    "    vec2 f = vec2(ru - floor(ru), rv - floor(rv)) - 0.5; float r = sqrt(w / 3.14159265); return dot(f, f) < r * r ? 1.0 : 0.0; }\n"
    "  if (k < 4.5) return p.x * ca + p.y * sa > o ? 1.0 : 0.0;\n"
    "  return dn_v(vec3(p.x * is + u_pat[3].x + o, p.y * is + u_pat[3].y, p.z * is + u_pat[3].z)) < w ? 1.0 : 0.0;\n"
    "}\n"
    "float dissolve_noise(vec3 p) { return dn_v(p * 5.0) * 0.65 + dn_v(p * 11.0 + 17.0) * 0.35; }\n"
    "uniform sampler2D u_tex; uniform vec4 u_eye, u_light_dir, u_light_col, u_ambient, u_fog_col, u_fog, u_rim; uniform float u_opaque, u_mflip;\n"
    "uniform mat4 u_svp; uniform vec4 u_sh; uniform highp sampler2DShadow u_shadow;\n"
    "uniform sampler2D u_ntex, u_otex, u_etex; uniform vec4 u_m0, u_m1, u_m2, u_env_top, u_env_hor, u_env_bot;\n"
    "uniform sampler2D u_dtex, u_mtex; uniform vec4 u_m3, u_m4, u_m5;\n"
    "uniform sampler2D u_rtex; uniform vec4 u_clip, u_rpar; uniform float u_ramt;\n"
    "uniform vec4 u_m6;\n"
    "uniform highp sampler2DArray u_layers; uniform vec4 u_spl, u_spl2;\n"
    "uniform highp sampler2D u_wmask; uniform vec4 u_wm0, u_wm1, u_cut0, u_cut1, u_cut2, u_cut3;\n"   /* 0.9.9 world mask (unit 16), cutaway (see arc__pass); cut2.w: this mesh is cut */   /* 0.9.6 splat: layer scales; sharpness, layers, on (see ARC__MAT3_*) */
    "uniform sampler2D u_ptex; uniform vec4 u_paint, u_paint3;\n"
    "uniform vec4 u_glow[3];\n"   /* 0.10.15 glow mask groups: colour x strength; u_glow[0].w: on (the mask on unit 5, in place of the emissive map) */   /* 0.8.8 paint mask (unit 10) and the second colour (w: on) */   /* 0.8.8 x: the colour texture's world scale (0 = mesh uv) */   /* 0.8.7 planar reflections (see arc__pass.mirror) */   /* 0.8.4 detail map, arc__mesh_rec.mat2 */
    "uint hx_h(int x, int y) { uint h = (uint(x) * 73856093u) ^ (uint(y) * 19349663u); h ^= h >> 13u; h *= 0x5bd1e995u; h ^= h >> 15u; return h; }\n"
    "float hx_gain(float x, float k) { x = clamp(x, 0.0, 1.0); float s = 0.5 * pow(max(2.0 * (x < 0.5 ? x : 1.0 - x), 0.0), k); return x < 0.5 ? s : 1.0 - s; }\n"   /* 0.10.12: a weight of 1.0000001 made pow's base negative: NaN */
    "vec4 hex_tex(sampler2D t, vec2 st, float rot, float con, bool flip) {\n"   /* 0.8.4 hex tiling: see arc_internal.h */
    "  const float S3 = 3.4641016; vec2 gx = dFdx(st), gy = dFdy(st);\n"
    "  vec2 p = vec2(st.x * S3 - st.y * S3 * 0.57735027, st.y * S3 * 1.15470054), b = floor(p), f = p - b;\n"
    "  float z = 1.0 - f.x - f.y, s = z < 0.0 ? 1.0 : 0.0, s2 = 2.0 * s - 1.0;\n"
    "  vec3 w = max(vec3(-z * s2, s - f.y * s2, s - f.x * s2), 0.0); ivec2 ib = ivec2(b); int is = int(s);\n"
    "  ivec2 cv[3] = ivec2[3](ib + ivec2(is, is), ib + ivec2(is, 1 - is), ib + ivec2(1 - is, is));\n"
    "  vec4 col[3]; vec3 W;\n"
    "  for (int i = 0; i < 3; i++) {\n"
    "    uint h = hx_h(cv[i].x, cv[i].y), h2 = hx_h(cv[i].x + 31, cv[i].y + 17);\n"
    "    vec2 c = vec2(float(cv[i].x) + float(cv[i].y) * 0.5, float(cv[i].y) * 0.8660254) / S3;\n"
    "    float a = (float(h2 & 0xFFFFu) / 65536.0 * 2.0 - 1.0) * 3.14159265 * rot, ca = cos(a), sa = sin(a);\n"
    "    vec2 d = st - c, uv = vec2(ca * d.x - sa * d.y, sa * d.x + ca * d.y) + c + vec2(float(h & 0xFFFFu), float(h >> 16u)) / 65536.0;\n"
    "    vec2 rx = vec2(ca * gx.x - sa * gx.y, sa * gx.x + ca * gx.y), ry = vec2(ca * gy.x - sa * gy.y, sa * gy.x + ca * gy.y);\n"
    "    if (flip) { uv.y = 1.0 - uv.y; rx.y = -rx.y; ry.y = -ry.y; }\n"
    "    col[i] = textureGrad(t, uv, rx, ry);\n"
    "    float wi = w[i], w7 = wi * wi * wi; w7 = w7 * w7 * wi;\n"
    "    W[i] = (1.0 + (dot(col[i].rgb, vec3(0.3, 0.59, 0.11)) - 1.0) * 0.6) * w7;\n"
    "  }\n"
    "  float sum = W.x + W.y + W.z; W = sum > 0.0 ? W / sum : vec3(1.0 / 3.0);\n"
    "  if (con != 0.5) { float k = log(1.0 - con) / log(0.5); W = vec3(hx_gain(W.x, k), hx_gain(W.y, k), hx_gain(W.z, k)); W /= W.x + W.y + W.z; }\n"
    "  return W.x * col[0] + W.y * col[1] + W.z * col[2];\n"
    "}\n"   /* material (arc__mesh_rec.mat; u_m2.w = has one), environment */
    "uniform highp usampler2D u_ltile; uniform int u_nlt; uniform mat4 u_vp;\n"   /* 0.9.5 tiled point / spot lights (see arc__pass) */
    "uniform highp sampler2DShadow u_lshadow; uniform int u_lsh; uniform float u_mb;\n"   /* 0.9.5 light shadows (see arc__pass.lsh_n; as the software renderer's lsh_vis) */
    "vec4 lt_get(int li, int k) { int i = li * 4 + k; return uintBitsToFloat(texelFetch(u_ltile, ivec2(i & 63, 37 + (i >> 6)), 0)); }\n"
    "vec3 g_sn;\n"   /* 0.10.71 the surface's own normal, for shadow lookups (a normal map's bent one steps off too little: stripes) */
    "float lsh_vis(vec4 a, vec4 b, vec4 c, vec4 s, vec3 wp, vec3 n) {\n"
    "  vec3 d = wp - a.xyz, F, up; float face = 0.0; bool spot = b.w > -0.25;\n"
    "  if (spot) { F = c.xyz; up = abs(F.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0); }\n"
    "  else { vec3 ad = abs(d);\n"
    "    if (ad.x >= ad.y && ad.x >= ad.z) { face = d.x >= 0.0 ? 0.0 : 1.0; F = vec3(d.x >= 0.0 ? 1.0 : -1.0, 0.0, 0.0); up = vec3(0.0, 1.0, 0.0); }\n"
    "    else if (ad.y >= ad.z) { face = d.y >= 0.0 ? 2.0 : 3.0; F = vec3(0.0, d.y >= 0.0 ? 1.0 : -1.0, 0.0); up = vec3(0.0, 0.0, 1.0); }\n"
    "    else { face = d.z >= 0.0 ? 4.0 : 5.0; F = vec3(0.0, 0.0, d.z >= 0.0 ? 1.0 : -1.0); up = vec3(0.0, 1.0, 0.0); } }\n"
    "  vec3 R = normalize(cross(F, up)), U = cross(R, F); float zn = s.y, t = s.z, tx = s.w, z0 = dot(d, F);\n"
    "  if (z0 <= zn) return 1.0;\n"
    "  float ws = 2.0 * t * z0 * tx; vec3 q = d + n * (1.5 * ws); float z = dot(q, F); if (z <= zn) return 1.0;\n"
    "  float u = dot(q, R) / (z * t) * 0.5 + 0.5, v = dot(q, U) / (z * t) * 0.5 + 0.5;\n"
    "  if (spot && (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0)) return 1.0;\n"
    "  float zf = 1.0 / sqrt(abs(a.w)), zr = max(z - ws, zn), ref = zf / (zf - zn) * (1.0 - zn / zr);\n"
    "  u = clamp(u, 1.5 * tx, 1.0 - 1.5 * tx); v = clamp(v, 1.5 * tx, 1.0 - 1.5 * tx);\n"
    "  vec2 at = vec2((face + u) / 6.0, (s.x + v) / 4.0), dt = vec2(tx / 6.0, tx / 4.0); float acc = 0.0;\n"
    "  for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) acc += texture(u_lshadow, vec3(at + vec2(float(k), float(j)) * dt, ref));\n"
    "  return acc / 9.0;\n"
    "}\n"
    "uniform highp sampler2D u_sdepth; uniform mat4 u_ivp; uniform vec4 u_soft;\n"   /* 0.7 soft particles: depth so far, w, h, on */
    "#define PX_H(p, l) textureLod(u_ntex, p, l).a\n#define PX_LOOP\n"   /* 0.10.71 parallax mapping; u_m6: y depth, z shadow */
    ARC__PX_SRC
    "vec2 px_x, px_y;\n"
    "vec4 px_tex(sampler2D t, vec2 q) { return u_m6.y > 0.0 ? textureGrad(t, q, px_x, px_y) : texture(t, q, u_mb); }\n"   /* the texture coordinates jump at the relief's edges: mip levels from the surface's own */
    "out vec4 o_col;\n"
    "vec3 toL(vec3 c) { c = max(c, 0.0); return mix(c, pow(c, vec3(2.2)), lessThan(c, vec3(1.0))); }\n"   /* 0.10.44 linear light (see arc__pass.mamb) */
    "vec3 toE(vec3 c) { c = max(c, 0.0); return mix(c, pow(c, vec3(1.0 / 2.2)), lessThan(c, vec3(1.0))); }\n"
    "float pow5(float x) { float x2 = x * x; return x2 * x2 * x; }\n"
    "vec3 ggx(vec3 n, vec3 V, vec3 L, float NdotL, float NdotV, float rough, vec3 F0) {\n"   /* GGX highlight times N.L */
    "  vec3 H = normalize(L + V); float NdotH = max(dot(n, H), 0.0), VdotH = max(dot(V, H), 0.0);\n"
    "  float a = rough * rough, a2 = a * a, dd = NdotH * NdotH * (a2 - 1.0) + 1.0, D = a2 / (3.14159265 * dd * dd);\n"
    "  float k = (rough + 1.0) * (rough + 1.0) * 0.125, G = NdotV / (NdotV * (1.0 - k) + k) * NdotL / (NdotL * (1.0 - k) + k);\n"
    "  return D * G / (4.0 * NdotV * NdotL + 1e-4) * 3.14159265 * NdotL * (F0 + (1.0 - F0) * pow5(1.0 - VdotH));\n"
    "}\n"
    "vec3 local_lights(vec3 wp, vec3 n, vec3 kd, bool pbr, vec3 V, float NdotV, float rough, vec3 F0) {\n"
    "  vec3 acc = vec3(0.0);\n"
    "  vec4 cp = u_vp * vec4(wp, 1.0); int tx = 0, ty = 0;\n"   /* the point's tile: the lights that can reach it, in rising order */
    "  if (cp.w > 0.0) { tx = clamp(int(floor((cp.x / cp.w * 0.5 + 0.5) * 16.0)), 0, 15); ty = clamp(int(floor((cp.y / cp.w * 0.5 + 0.5) * 9.0)), 0, 8); }\n"
    "  int ti = ty * 16 + tx; uint e = texelFetch(u_ltile, ivec2(ti >> 2, 36), 0)[ti & 3]; int first = int(e >> 8u), cnt = int(e & 255u);\n"
    "  for (int k = 0; k < 64; k++) {\n"
    "    if (k >= cnt) break;\n"
    "    int at = first + k, li = int(texelFetch(u_ltile, ivec2((at >> 2) & 63, at >> 8), 0)[at & 3]);\n"
    "    vec4 a = lt_get(li, 0);\n"
    "    vec3 Lv = a.xyz - wp; float d2 = dot(Lv, Lv), x = d2 * abs(a.w), q = clamp(1.0 - (a.w < 0.0 ? x * x : x), 0.0, 1.0);\n"
    "    if (q <= 0.0) continue;\n"
    "    vec3 L = Lv / sqrt(max(d2, 1e-12)); float NdotL = max(dot(n, L), 0.0);\n"
    "    if (NdotL <= 0.0) continue;\n"
    "    vec4 b = lt_get(li, 1), c = lt_get(li, 2);\n"   /* (0.10.72: only for a lamp that reaches it) */
    "    float t = clamp((-dot(L, c.xyz) - c.w) / (b.w - c.w), 0.0, 1.0);\n"
    "    float w = q * q * t * t * (3.0 - 2.0 * t); if (a.w < 0.0) w /= d2 + 0.04;\n"   /* 0.10.47 arc__lt_fade */
    "    if (u_lsh > 0) { vec4 s4 = lt_get(li, 3); if (s4.x >= 0.0 && int(s4.x) < u_lsh) { w *= lsh_vis(a, b, c, s4, wp, g_sn); if (w <= 0.0) continue; } }\n"
    "    vec3 lc = b.rgb * w;\n"
    "    acc += kd * lc * NdotL; if (pbr) acc += ggx(n, V, L, NdotL, NdotV, rough, F0) * lc;\n"
    "  }\n"
    "  return acc;\n"
    "}\n"
    "uniform highp sampler2D u_emap; uniform highp vec4 u_em[5];\n"   /* 0.10.45 environment map (see em_tile and em_reflect in arc_soft.c) */
    "vec3 em_tile(vec3 d, float tile) {\n"
    "  d /= abs(d.x) + abs(d.y) + abs(d.z); vec2 p = d.xz; if (d.y < 0.0) p = (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);\n"
    "  float T = u_em[0].w; vec2 q = (p * 0.5 + 0.5) * T + 1.0;\n"
    "  vec4 c = textureLod(u_emap, vec2(q.x / (T + 2.0), (tile * (T + 2.0) + q.y) / (7.0 * (T + 2.0))), 0.0); return c.rgb * c.a * 16.0;\n"
    "}\n"
    "vec3 em_turned(vec3 d) { return vec3(u_em[1].x * d.x - u_em[1].y * d.z, d.y, u_em[1].y * d.x + u_em[1].x * d.z); }\n"
    "vec3 em_reflect(vec3 wp, vec3 r, float rough) {\n"
    "  if (u_em[1].z > 0.5 && all(greaterThan(wp, u_em[2].xyz)) && all(lessThan(wp, u_em[3].xyz))) {\n"
    "    vec3 s = vec3(abs(r.x) < 1e-6 ? 1e-6 : r.x, abs(r.y) < 1e-6 ? 1e-6 : r.y, abs(r.z) < 1e-6 ? 1e-6 : r.z);\n"
    "    vec3 t = (vec3(s.x > 0.0 ? u_em[3].x : u_em[2].x, s.y > 0.0 ? u_em[3].y : u_em[2].y, s.z > 0.0 ? u_em[3].z : u_em[2].z) - wp) / s;\n"
    "    r = wp + r * min(t.x, min(t.y, t.z)) - u_em[4].xyz; }\n"
    "  r = em_turned(r); float l = 5.0 * pow(rough, 2.0 / 3.0), lo = floor(min(l, 4.0));\n"
    "  return mix(em_tile(r, lo), em_tile(r, lo + 1.0), l - lo);\n"
    "}\n"
    "vec2 em_fit(float rough, float nv) {\n"
    "  vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);\n"
    "  float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y; return vec2(-1.04, 1.04) * a + r.zw;\n"
    "}\n"
    "uniform highp sampler2D u_lgrid; uniform highp vec4 u_lg[4];\n"   /* 0.10.46 light grid (see arc__lg_sample in arc_lightgrid.c) */
    "vec4 lg_oct(vec2 at, float T, vec3 d) {\n"
    "  d /= abs(d.x) + abs(d.y) + abs(d.z); vec2 p = d.xz; if (d.y < 0.0) p = (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);\n"
    "  return textureLod(u_lgrid, (at + 1.0 + (p * 0.5 + 0.5) * T) / u_lg[3].xy, 0.0);\n"
    "}\n"
    "vec4 lg_at(vec3 wp, vec3 n) {\n"
    "  vec3 o = (wp - u_lg[0].xyz) * u_lg[1].xyz, dim = u_lg[2].xyz, ov = max(-o, o - (dim - 1.0));\n"
    "  float amt = clamp(1.5 - max(max(ov.x, max(ov.y, ov.z)), 0.0), 0.0, 1.0); if (amt <= 0.0) return vec4(0.0);\n"
    "  vec3 q = wp + n * (0.25 * u_lg[3].w), u = (q - u_lg[0].xyz) * u_lg[1].xyz, b = clamp(floor(u), vec3(0.0), max(dim - 2.0, vec3(0.0)));\n"
    "  vec3 f = clamp(u - b, 0.0, 1.0) * step(vec3(1.5), dim), sum = vec3(0.0); float ws = 0.0;\n"
    "  for (int i = 0; i < 8; i++) {\n"
    "    vec3 c = vec3(float(i & 1), float((i >> 1) & 1), float(i >> 2)), t3 = mix(1.0 - f, f, c), id3 = b + c; float tw = t3.x * t3.y * t3.z; if (tw <= 0.0) continue;\n"
    "    int id = int(id3.x + dim.x * (id3.z + dim.z * id3.y) + 0.5), cols = int(u_lg[2].w); vec2 at = vec2(float(id % cols) * 16.0, float(id / cols) * 26.0);\n"
    "    vec3 d = q - (u_lg[0].xyz + id3 / u_lg[1].xyz); float dist = max(length(d), 1e-5); d /= dist;\n"
    "    float w = 0.5 - 0.5 * dot(d, n); w = w * w + 0.2;\n"
    "    vec2 v = lg_oct(at, 14.0, d).rg * u_lg[3].z; v.y = max(v.y, 0.01 * u_lg[3].z);\n"
    "    if (dist > v.x) { float e = dist - v.x, k = v.y * v.y / (v.y * v.y + e * e); w *= k * k * k; }\n"
    "    w = max(w, 1e-6); if (w < 0.2) w *= w * w * 25.0;\n"
    "    w *= tw; vec4 l = lg_oct(at + vec2(0.0, 16.0), 8.0, n); sum += l.rgb * l.a * 16.0 * w; ws += w;\n"
    "  }\n"
    "  return vec4(sum / max(ws, 1e-30), amt);\n"
    "}\n"
    "vec3 env_col(float t) { return mix(u_env_hor.rgb, t >= 0.0 ? u_env_top.rgb : u_env_bot.rgb, min(abs(t), 1.0)); }\n"
    "uniform mat4 u_cvp[3]; uniform vec4 u_cp[3]; uniform vec4 u_shc;\n"   /* cascades: n, softness, atlas scale */
    "float pcf_c(int i, vec2 uv, float d) {\n"
    "  float t = u_sh.w, ref = d - u_cp[i].x * (1.0 + 4.0 * u_shc.y), acc = 0.0; vec2 a = u_cp[i].zw + uv * u_shc.z;\n"
    "  if (u_shc.y <= 0.0) { for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) acc += texture(u_shadow, vec3(a + vec2(float(k), float(j)) * t, ref)); return acc / 9.0; }\n"
    "  float sp = (1.0 + 2.0 * u_shc.y) * t;\n"
    "  for (int j = -2; j <= 2; j++) for (int k = -2; k <= 2; k++) acc += float((3 - abs(k)) * (3 - abs(j))) * texture(u_shadow, vec3(a + vec2(float(k), float(j)) * sp, ref));\n"
    "  return acc / 81.0;\n"
    "}\n"
    "bool casc_uv(int i, vec3 wp, vec3 n, out vec3 c, out float e) {\n"
    "  vec4 s = u_cvp[i] * vec4(wp + n * (u_cp[i].y * (1.0 + 2.0 * u_shc.y)), 1.0); c = s.xyz * 0.5 + 0.5;\n"
    "  float mg = ((u_shc.y > 0.0 ? 2.0 * (1.0 + 2.0 * u_shc.y) : 1.0) + 1.5) * u_sh.w / u_shc.z;\n"
    "  e = min(min(c.x - mg, 1.0 - mg - c.x), min(c.y - mg, 1.0 - mg - c.y));\n"
    "  return e > 0.0 && c.z < 1.0;\n"
    "}\n"
    "float shadow_vis(vec3 wp, vec3 n) {\n"
    "  if (u_sh.x <= 0.0) return 1.0;\n"
    "  if (u_shc.x > 1.5 || u_shc.y > 0.0) {\n"
    "    for (int i = 0; i < 3; i++) {\n"
    "      if (float(i) >= u_shc.x) break;\n"
    "      vec3 c; float e; if (!casc_uv(i, wp, n, c, e)) continue;\n"
    "      float vis = pcf_c(i, c.xy, c.z);\n"
    "      if (float(i + 1) < u_shc.x && e < 0.1) { vec3 c2; float e2, v2 = 1.0; if (casc_uv(i + 1, wp, n, c2, e2)) v2 = pcf_c(i + 1, c2.xy, c2.z); vis = v2 + (vis - v2) * (e / 0.1); }\n"
    "      return 1.0 - u_sh.x * (1.0 - vis);\n"
    "    }\n"
    "    return 1.0;\n"
    "  }\n"
    "  vec4 s = u_svp * vec4(wp + n * u_sh.z, 1.0); vec3 c = s.xyz * 0.5 + 0.5;\n"
    "  if (c.x <= 0.0 || c.x >= 1.0 || c.y <= 0.0 || c.y >= 1.0 || c.z >= 1.0) return 1.0;\n"
    "  float acc = 0.0, r = c.z - u_sh.y;\n"
    "  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) acc += texture(u_shadow, vec3(c.xy + vec2(float(i), float(j)) * u_sh.w, r));\n"
    "  return 1.0 - u_sh.x * (1.0 - acc / 9.0);\n"
    "}\n"
    "float fog_f(float d) { float f = 0.0; if (u_fog.z > 0.0) { if (u_fog.w > 0.0) { float k = u_fog.w * d; f = 1.0 - exp(-k * k); } else f = clamp((d - u_fog.x) * u_fog.y, 0.0, 1.0); } return f; }\n"
    "vec4 splat_tex(vec4 w) {\n"   /* every layer sampled (uniform control flow), the unweighted ones then left out */
    "  int n = int(u_spl2.y + 0.5); float sh = u_spl2.x, sum = 0.0; vec4 c[4]; float b[4], v[4];\n"
    "  for (int i = 0; i < 4; i++) if (i < n) sum += w[i];\n"
    "  for (int i = 0; i < 4; i++) { c[i] = vec4(0.0); b[i] = 0.0; if (i < n) { b[i] = sum < 1e-4 ? (i == 0 ? 1.0 : 0.0) : w[i]; c[i] = texture(u_layers, vec3(v_wp.xz * u_spl[i], float(i)), u_mb); } }\n"
    "  if (u_spl2.z > 1.5) {\n"   /* 0.10.79 cliffs: steep ground takes its layers from the side (x / z against height); gradients taken outside the branches */
    "    vec3 dx = dFdx(v_wp) * exp2(u_mb), dy = dFdy(v_wp) * exp2(u_mb), a = abs(normalize(v_n)); float top = clamp((a.y - 0.62) / 0.18, 0.0, 1.0); top = top * top * (3.0 - 2.0 * top); float qx = a.x * a.x * a.x * a.x, qz = a.z * a.z * a.z * a.z; qx = qx / max(qx + qz, 1e-6);\n"
    "    if (top < 1.0) for (int i = 0; i < 4; i++) if (i < n && b[i] > 0.0) { float s = u_spl[i]; vec4 e = vec4(0.0);\n"
    "      if (qx > 0.02) e += qx * textureGrad(u_layers, vec3(v_wp.zy * s, float(i)), dx.zy * s, dy.zy * s); if (qx < 0.98) e += (1.0 - qx) * textureGrad(u_layers, vec3(v_wp.xy * s, float(i)), dx.xy * s, dy.xy * s);\n"
    "      c[i] = mix(e / ((qx > 0.02 ? qx : 0.0) + (qx < 0.98 ? 1.0 - qx : 0.0)), c[i], top); } }\n"
    "  if (sh > 0.0) { float mx = -1e30, d = 1.0 - 0.95 * sh;\n"
    "    for (int i = 0; i < 4; i++) { v[i] = b[i] > 0.0 ? b[i] + c[i].a * sh : -1e30; mx = max(mx, v[i]); }\n"
    "    for (int i = 0; i < 4; i++) b[i] = b[i] > 0.0 ? max(v[i] - (mx - d), 0.0) : 0.0; }\n"
    "  float t = 0.0; vec3 r = vec3(0.0); for (int i = 0; i < 4; i++) { t += b[i]; r += b[i] * c[i].rgb; }\n"
    "  return vec4(t > 0.0 ? r / t : vec3(0.0), 1.0);\n"
    "}\n"
    "uniform highp vec4 wxs[18];\n#define WX_LOOP\n" ARC__WX_SRC   /* 0.10.77 */
    "uniform highp vec4 u_hz0;\n" ARC__HAZE_VEIL   /* 0.10.54 */
    "#ifdef ARC_USER\nflat in vec3 v_org;\n#endif\n"
    "/*USER*/"
    "void main() {\n"
    "  float ez = floor(v_ext.z + 0.5), ew = floor(v_ext.w + 0.5);\n"   /* 0.9.9 packed flags (see arc__instance.extra) */
    "  float e_unlit = mod(ez, 2.0), e_dark = mod(floor(ez * 0.5), 256.0) / 255.0, e_char = mod(floor(ez / 512.0), 256.0) / 255.0, e_nomask = mod(floor(ez / 131072.0), 2.0), e_dry = floor(ez / 262144.0);\n"
    "  float e_addfog = mod(ew, 2.0), e_layer = mod(floor(ew * 0.5), 64.0), e_fade = mod(floor(ew / 128.0), 512.0), e_deep = floor(ew / 65536.0) * 0.25;\n"
    "  bool gone = false; if (e_fade > 0.5) { ivec2 fq = ivec2(gl_FragCoord.xy) & 3; ivec2 fa = fq & 1, fb = fq >> 1; float ft = float(((fa.x ^ fa.y) * 8 + fa.y * 4 + (fb.x ^ fb.y) * 2 + fb.y)); float fl = floor((e_fade - 1.0) / 17.0); gone = ft < fl || ft >= e_fade - 17.0 * fl; }\n"   /* 0.10.80 one level of detail giving way to the next */
    "  if (dot(u_clip.xyz, v_wp) + u_clip.w < 0.0) discard;\n"   /* mirror passes: nothing under the plane */
    "  float wmv = 1.0;\n"   /* 0.9.9 world mask: four texels around the point, softness-shaped weights */
    "  if (u_wm1.w > 0.5 && e_nomask < 0.5) {\n"
    "    ivec2 sz = textureSize(u_wmask, 0); vec2 g = (v_wp.xz - u_wm0.xy) * u_wm0.z - 0.5, b0 = floor(g), f = g - b0;\n"
    "    f = u_wm0.w < 0.01 ? step(vec2(0.5), f) : smoothstep(vec2(0.5 - 0.5 * u_wm0.w), vec2(0.5 + 0.5 * u_wm0.w), f);\n"
    "    ivec2 i0 = clamp(ivec2(b0), ivec2(0), sz - 1), i1 = clamp(ivec2(b0) + 1, ivec2(0), sz - 1);\n"
    "    float m00 = texelFetch(u_wmask, ivec2(i0.x, i0.y), 0).r, m10 = texelFetch(u_wmask, ivec2(i1.x, i0.y), 0).r;\n"
    "    float m01 = texelFetch(u_wmask, ivec2(i0.x, i1.y), 0).r, m11 = texelFetch(u_wmask, ivec2(i1.x, i1.y), 0).r;\n"
    "    wmv = mix(mix(m00, m10, f.x), mix(m01, m11, f.x), f.y); }\n"
    "  if (u_cut2.w > 0.5) {\n"   /* 0.9.9 cutaway */
    "    vec2 ab = u_cut1.xz - u_cut0.xz; float ab2 = dot(ab, ab), t = ab2 > 1e-8 ? clamp(dot(v_wp.xz - u_cut0.xz, ab) / ab2, 0.0, 1.0) : 0.0;\n"
    "    float d = length(v_wp.xz - (u_cut0.xz + ab * t));\n"
    "    if (d < u_cut0.w && v_wp.y > u_cut1.w) {\n"
    "      if (u_cut2.x < 1.5) discard;\n"
    "      float fd = clamp((v_wp.y - u_cut1.w) / u_cut2.y, 0.0, 1.0) * clamp((u_cut0.w - d) / (0.25 * u_cut0.w), 0.0, 1.0);\n"
    "      ivec2 q = ivec2(gl_FragCoord.xy) & 3; int bi = q.y * 4 + q.x;\n"
    "      float bt = float(bi == 0 ? 0 : bi == 1 ? 8 : bi == 2 ? 2 : bi == 3 ? 10 : bi == 4 ? 12 : bi == 5 ? 4 : bi == 6 ? 14 : bi == 7 ? 6 : bi == 8 ? 3 : bi == 9 ? 11 : bi == 10 ? 1 : bi == 11 ? 9 : bi == 12 ? 15 : bi == 13 ? 7 : bi == 14 ? 13 : 5);\n"
    "      if ((bt + 0.5) / 16.0 < fd) discard; }\n"
    "    if (!gl_FrontFacing) { vec3 cg = mix(u_wm1.rgb, u_cut3.rgb, wmv); o_col = vec4(mix(cg, u_fog_col.rgb, fog_f(length(v_wp - u_eye.xyz))), 1.0); return; } }\n"
    "  float glow = 0.0;\n"
    "  if (v_fx0.x > 0.0) { float nz = dissolve_noise(v_op); if (nz < v_fx0.x) discard; if (v_fx0.y > 0.0 && nz < v_fx0.x + v_fx0.y) glow = v_fx1.w * (1.0 - (nz - v_fx0.x) / v_fx0.y); }\n"
    "  if (v_fx0.w > 0.0) { o_col = vec4(mix(v_tint.rgb, u_fog_col.rgb, fog_f(length(v_wp - u_eye.xyz))), 1.0); return; }\n"   /* outline hull */
    "  vec2 muv = v_uv; float pxl = 1.0;\n"
    "  if (u_m6.y > 0.0) { vec2 g1 = dFdx(v_uv), g2 = dFdy(v_uv); px_x = g1 * exp2(u_mb); px_y = g2 * exp2(u_mb);\n"
    "    vec3 q = px_run(normalize(v_n), v_wp, u_eye.xyz, u_light_dir.xyz, v_uv, dFdx(v_wp), dFdy(v_wp), g1, g2, vec2(textureSize(u_ntex, 0)), u_m6.y, u_m6.z, u_mb); muv = q.xy; pxl = q.z; }\n"
    "  vec2 buv = muv;\n"
    "  if (u_m6.x > 0.0) { vec3 bn = abs(cross(dFdx(v_wp), dFdy(v_wp)));\n"   /* 0.8.8 world-mapped colour: the face's plane */
    "    buv = ((bn.y >= bn.x && bn.y >= bn.z) ? v_wp.xz : (bn.x >= bn.z ? v_wp.zy : v_wp.xy)) * u_m6.x; }\n"
    "  vec4 tx = u_m4.x > 1.5 ? hex_tex(u_tex, buv, u_m4.y, u_m4.z, u_mflip > 0.5)\n"
    "                         : px_tex(u_tex, vec2(buv.x, u_mflip > 0.5 ? 1.0 - buv.y : buv.y));\n"   /* render targets are stored bottom-up */
    "  if (u_spl2.z > 0.5) tx = splat_tex(tx);\n"
    "  if (u_spl2.w > 0.5) tx = texture(u_layers, vec3(buv, e_layer), u_mb);\n"   /* 0.9.9 the colour from this draw's layer of the mesh's array */
    "  if (u_opaque > 0.5 && tx.a < 0.5) discard;\n"
    "  vec3 c = v_col.rgb * tx.rgb;\n"
    "#ifndef ARC_USER\n"   /* (a custom shader's two textures sit where the detail map and its mask do) */
    "  if (u_m3.x > 0.5) {\n"   /* 0.8.4 detail map: colour *= mix(1, 2 d, strength); world plane from the face normal */
    "    vec2 du = muv;\n"
    "    if (u_m3.y > 0.0) { vec3 fn = abs(cross(dFdx(v_wp), dFdy(v_wp)));\n"
    "      du = (fn.y >= fn.x && fn.y >= fn.z) ? v_wp.xz : (fn.x >= fn.z ? v_wp.zy : v_wp.xy); du *= u_m3.y; }\n"
    "    vec4 d = u_m3.x > 1.5 ? hex_tex(u_dtex, du, u_m3.w, u_m4.w, false) : texture(u_dtex, du, u_mb);\n"
    "    float k = u_m3.z * d.a;\n"
    "    if (u_m5.w > 0.5) { vec2 mu = du * u_m5.x;\n"   /* breakup mask: the same mapping at its own scale */
    "      float mk = (u_m3.x > 1.5 ? hex_tex(u_mtex, mu, u_m3.w, u_m4.w, false) : texture(u_mtex, mu, u_mb)).r;\n"
    "      k *= clamp((mk - u_m5.y) / u_m5.z, 0.0, 1.0); }\n"
    "    c *= 1.0 + (2.0 * d.rgb - 1.0) * k;\n"
    "  }\n"
    "#endif\n"
    "  float lum = dot(c, vec3(0.3, 0.59, 0.11));\n"
    "  vec3 base = c * mix(vec3(1.0), v_tint.rgb, v_par.z);\n"
    "  base = mix(base, v_tint.rgb * (0.35 + lum), v_par.x);\n"
    "  if (u_paint.w > 0.5) { vec4 pm = texture(u_ptex, muv);\n"   /* 0.8.8 two colours through the mask: R tint, G tint2 */
    "    base = mix(base, v_tint.rgb * (0.35 + lum), pm.r); base = mix(base, u_paint.rgb * (0.35 + lum), pm.g);\n"
    "    if (u_paint3.w > 0.5) base = mix(base, u_paint3.rgb * (0.35 + lum), pm.b); }\n"   /* 0.8.9 blue: tint3 */
    "  vec3 pfn = cross(dFdx(v_bp), dFdy(v_bp));\n"   /* 0.10.1 paint pattern: the face's direction in the bind pose (CHECKER, DOTS) */
    "  if (u_pat[0].x > 0.5 && v_pm > 0.5) { float pmk = pat_m(v_bp, pfn);\n"
    "    if (pmk > 0.0 && u_pat[1].w > 0.5) pmk *= u_paint.w > 0.5 ? texture(u_ptex, muv).r : 0.0;\n"
    "    base = mix(base, u_pat[2].rgb * (0.35 + lum), pmk); }\n"
    "  if (e_dark > 0.0) base *= 1.0 - 0.85 * e_dark;\n"   /* 0.9.9 darken and char (as the software renderer) */
    "  if (e_char > 0.0) { float n1 = dissolve_noise(v_op * 1.7), soot = smoothstep(0.35, 0.7, n1); float n2 = dissolve_noise(v_op * 7.0 + 31.0), sc = 1.0 - smoothstep(0.0, 0.035, abs(n2 - 0.5));\n"
    "    base = base * (1.0 - 0.8 * e_char) * (1.0 - 0.6 * e_char * soot) + vec3(0.55) * sc * e_char * (1.0 - soot); }\n"
    "  vec3 n = normalize(v_n), s_wp = v_wp; g_sn = n;\n"
    "  if (u_m0.x > 0.5) {\n"   /* normal map: frame T = dP/du, B = -dP/dv from the triangle (screen derivatives) */
    "    vec3 e1 = dFdx(v_wp), e2 = dFdy(v_wp); vec2 t1 = dFdx(v_uv), t2 = dFdy(v_uv); float det = t1.x * t2.y - t2.x * t1.y;\n"
    "    if (abs(det) > 1e-30) {\n"
    "      vec3 T = (t2.y * e1 - t1.y * e2) / det, B = -(t1.x * e2 - t2.x * e1) / det;\n"
    "      T -= n * dot(n, T); float tl = length(T);\n"
    "      if (tl > 1e-12) { T /= tl; vec3 Bo = cross(n, T); if (dot(Bo, B) < 0.0) Bo = -Bo;\n"
    "        vec4 nq = px_tex(u_ntex, muv); vec3 nm = nq.xyz * 2.0 - 1.0; if (u_m2.w > 1.5) nm.z = sqrt(max(1.0 - dot(nm.xy, nm.xy), 0.0));\n"   /* BC5: Z rebuilt */
    "        n = normalize(T * (nm.x * u_m0.y) + Bo * (nm.y * u_m0.y) + n * nm.z); if (e_deep > 0.0) { s_wp += g_sn * ((nq.a - 0.5) * e_deep); g_sn = n; } }\n"   /* 0.10.81 a cut-out: where the pictured point really is */
    "    }\n"
    "  }\n"
    "  vec4 orm = u_m1.z > 0.5 ? px_tex(u_otex, muv) : vec4(1.0);\n"
    "  float ao = u_m2.w > 0.5 ? 1.0 - u_m0.w * (1.0 - orm.r) : 1.0, s_met = u_m1.x * orm.b, s_rgh = u_m1.y * orm.g, s_al = 1.0; bool s_pbr = u_m0.z > 0.5; vec3 s_em = vec3(0.0);\n"
    "#ifdef ARC_USER_S\n"   /* 0.10.52 the game's surface() */
    "  if (u_m2.w < 0.5) { s_met = 0.0; s_rgh = 1.0; }\n"
    "  ul_common(muv, v_wp, v_op, v_org, v_col, v_tint.rgb, n); ui_base = base; ui_metallic = s_met; ui_roughness = s_rgh; ui_occlusion = ao; ui_unlit = e_unlit; us_surface();\n"
    "  base = max(ui_base, vec3(0.0)); n = ul_norm(ui_normal); s_em = max(ui_emissive, vec3(0.0)); s_met = ui_metallic; s_rgh = ui_roughness; ao = ui_occlusion; s_al = ui_alpha; e_unlit = ui_unlit > 0.5 ? 1.0 : 0.0;\n"
    "  if (u_opaque > 0.5 && s_al < 0.5) discard;\n"
    "#ifdef ARC_USER_PBR\n  s_pbr = true;\n#endif\n"
    "#endif\n"
    "  float wg = 1.0; if (wxs[0].x + wxs[0].y > 0.0 && e_unlit < 0.5 && e_dry < 0.5 && u_opaque > 0.5) { if (!s_pbr) { s_met = 0.0; s_rgh = 1.0; }\n"   /* 0.10.77 */
    "    float q = wx_surf(s_wp, g_sn, v_ext.y, base, n, s_met, s_rgh, ao); if (!s_pbr) { wg = q; s_pbr = q > 0.0; } }\n"
    "  float diff = max(dot(n, u_light_dir.xyz), 0.0), d = length(v_wp - u_eye.xyz), rim = 0.0;\n"
    "  float vis = (e_unlit < 0.5 && diff > 0.0) ? shadow_vis(s_wp, g_sn) * pxl : 1.0;\n"
    "  if (u_rim.r + u_rim.g + u_rim.b > 0.0) rim = pow(1.0 - max(dot(n, normalize(u_eye.xyz - v_wp)), 0.0), u_rim.w);\n"
    "  vec3 lit, eb = vec3(0.0); bool ln = u_ambient.w > 0.5 && e_unlit < 0.5; float tw = ln ? 0.0 : v_tint.w; vec3 rc0 = u_rim.rgb * rim; if (ln) rc0 = toL(rc0);\n"
    "  if (ln) { eb = toL(base * v_tint.w); base = toL(base); }\n"
    "  vec3 am = u_ambient.rgb; if (u_em[0].x > 0.5 && u_em[0].z > 0.0 && e_unlit < 0.5) { vec3 q = em_tile(em_turned(n), 6.0); am = mix(am, (ln ? toL(q) : q) * u_em[0].y, u_em[0].z); }\n"
    "  if (u_lg[0].w > 0.5 && e_unlit < 0.5) { vec4 q = lg_at(v_wp, n); am = mix(am, (ln ? toL(q.rgb) : q.rgb) * u_lg[1].w, q.a); }\n"
    "  vec3 ap = vec3(0.0);\n"   /* 0.10.47: the ambient part (ARC__POST_SSAO_AMB) */
    "  if (e_unlit > 0.5) lit = base * (1.0 + v_tint.w);\n"
    "  else if (s_pbr) {\n"   /* pbr: GGX highlight from the sun, Fresnel-weighted environment */
    "    float metal = clamp(s_met, 0.0, 1.0), rough = clamp(s_rgh, 0.045, 1.0);\n"
    "    vec3 V = normalize(u_eye.xyz - v_wp); float NdotV = max(dot(n, V), 1e-4);\n"
    "    vec3 F0 = mix(vec3(0.04), base, metal), spec = vec3(0.0);\n"
    "    if (diff > 0.0) spec = ggx(n, V, u_light_dir.xyz, diff, NdotV, rough, F0) * u_light_col.rgb * vis * wg;\n"
    "    if (u_nlt > 0) spec += local_lights(v_wp, n, base * (1.0 - metal), true, V, NdotV, rough, F0);\n"
    "    vec3 e = env_col(2.0 * NdotV * n.y - V.y), avg = (u_env_top.rgb + 2.0 * u_env_hor.rgb + u_env_bot.rgb) * 0.25;\n"
    "    e = e + (avg - e) * rough;\n"
    "    vec3 envs = e * (F0 + (max(vec3(1.0 - rough), F0) - F0) * pow5(1.0 - NdotV)) * ao * u_env_top.w * wg;\n"
    "    if (u_em[0].x > 0.5) { float mr = clamp(s_rgh, 0.0, 1.0); vec2 ab = em_fit(mr, NdotV); e = em_reflect(v_wp, 2.0 * NdotV * n - V, mr); envs = (ln ? toL(e) : e) * (F0 * ab.x + ab.y) * ao * u_em[0].y * wg; }\n"
    "    lit = base * (1.0 - metal) * (am * ao + u_light_col.rgb * diff * vis) + spec + envs + base * tw + rc0; ap = base * (1.0 - metal) * am * ao + envs;\n"
    "  } else {\n"
    "    lit = base * (am * ao + u_light_col.rgb * diff * vis + tw) + rc0; ap = base * am * ao;\n"
    "    if (u_nlt > 0) lit += local_lights(v_wp, n, base, false, n, 1.0, 1.0, base);\n"
    "  }\n"
    "  if (ln) lit += eb;\n"
    "#ifdef ARC_USER_S\n  lit += ln ? toL(s_em) : s_em;\n#endif\n"
    "  if (u_glow[0].w > 0.5) { vec3 gm = px_tex(u_etex, muv).rgb, g = u_glow[0].rgb * gm.r + u_glow[1].rgb * gm.g + u_glow[2].rgb * gm.b; lit += ln ? toL(g) : g; }\n"   /* 0.10.15 */
    "  else if (u_m2.w > 0.5) { vec3 g = u_m2.rgb * (u_m1.w > 0.5 ? px_tex(u_etex, muv).rgb : vec3(1.0)); lit += ln ? toL(g) : g; }\n"
    "  if (glow > 0.0) { int e = int(v_fx1.z); vec3 g = vec3(float(e & 255), float((e >> 8) & 255), float((e >> 16) & 255)) / 255.0 * glow; lit += ln ? toL(g) : g; }\n"
    "  if (u_rpar.x > 0.0 && u_ramt > 0.0) {\n"   /* the mirror pass's picture at this pixel (rows bottom-up, as gl_FragCoord) */
    "    float F = 0.6 + 0.4 * pow5(1.0 - max(dot(n, normalize(u_eye.xyz - v_wp)), 0.0));\n"
    "    float rr = s_pbr && e_unlit < 0.5 ? clamp(s_rgh, 0.0, 1.0) : 0.0;\n"
    "    vec3 rc = textureLod(u_rtex, gl_FragCoord.xy * u_rpar.zw + 0.03 * vec2(n.x, -n.z), min(6.0 * rr, u_rpar.y)).rgb;\n"
    "    lit = mix(lit, ln ? toL(rc) : rc, u_rpar.x * u_ramt * v_col.a * F); ap *= 1.0 - u_rpar.x * u_ramt * v_col.a * F;\n"
    "  }\n"
    "  const vec3 LW = vec3(0.2126, 0.7152, 0.0722); float sh = clamp(dot(ap, LW) / max(dot(lit, LW), 1e-6), 0.0, 1.0);\n"
    "  if (ln) lit = toE(lit);\n"
    "  sh *= dot(lit, LW) * (1.0 - v_par.y) * wmv;\n"
    "  lit = mix(lit, vec3(1.0), v_par.y);\n"
    "  float f = fog_f(d);\n"
    "  if (wmv < 1.0) lit = mix(u_wm1.rgb, lit, wmv);\n"
    "  if (gone) discard;\n"   /* (not sooner: a pixel that is gone spoils the texture detail of its neighbours) */
    "  o_col = vec4(e_addfog > 0.5 ? lit * (1.0 - f) : mix(lit, u_fog_col.rgb, f), u_opaque > 0.5 ? 1.0 : tx.a * s_al * v_par.w * v_col.a);\n"
    "  if (u_opaque > 1.5) o_col.a = clamp(sh * (1.0 - f) / max(dot(o_col.rgb, LW), 1e-6), 0.0, 1.0);\n"
    "  if (v_fx0.z > 0.0) {\n"   /* hologram (additive) */
    "    float fr = 1.0 - abs(dot(n, normalize(u_eye.xyz - v_wp))); fr *= fr;\n"
    "    float line = 0.5 + 0.5 * sin(60.0 * v_wp.y - 6.0 * u_time);\n"
    "    o_col = vec4(v_tint.rgb * ((0.6 + 0.8 * fr) * (0.7 + 0.3 * line)) * (1.0 - f), v_fx0.z * clamp(0.25 + 0.75 * fr + 0.3 * line, 0.0, 1.0));\n"
    "  }\n"
    "  if (u_soft.z > 0.5 && v_fx0.y < 0.0 && v_fx0.x <= 0.0) {\n"   /* soft particles (see arc__pass.soft) */
    "    float sd = texelFetch(u_sdepth, ivec2(gl_FragCoord.xy), 0).r;\n"
    "    vec4 sp = u_ivp * vec4(gl_FragCoord.xy / u_soft.xy * 2.0 - 1.0, sd * 2.0 - 1.0, 1.0);\n"
    "    o_col.a *= clamp(length(sp.xyz / sp.w - v_wp) / -v_fx0.y, 0.0, 1.0);\n"
    "  }\n"
    "  if (u_hz0.x > 0.0 && u_opaque < 0.5) o_col.a *= hz_veil(u_eye.xyz, v_wp, u_hz0);\n"   /* 0.10.54 */
    "}\n";
/* shadow map: depth only; textures with cut-out alpha cut out their shadow too */
static const char *SHADOW_FS =
    "in vec2 v_uv; in vec3 v_op; flat in vec4 v_fx0; uniform sampler2D u_tex;\n"
    "uint dn_h(ivec3 c) { uint h = (uint(c.x) * 73856093u) ^ (uint(c.y) * 19349663u) ^ (uint(c.z) * 83492791u); h ^= h >> 13u; h *= 0x5bd1e995u; h ^= h >> 15u; return h; }\n"
    "float dn_c(ivec3 c) { return float(dn_h(c) & 0xFFFFFFu) / 16777215.0; }\n"
    "float dn_v(vec3 p) {\n"
    "  vec3 fl = floor(p), f = p - fl; ivec3 i = ivec3(fl); f = f * f * (3.0 - 2.0 * f);\n"
    "  float a = mix(dn_c(i), dn_c(i + ivec3(1, 0, 0)), f.x), b = mix(dn_c(i + ivec3(0, 1, 0)), dn_c(i + ivec3(1, 1, 0)), f.x);\n"
    "  float c = mix(dn_c(i + ivec3(0, 0, 1)), dn_c(i + ivec3(1, 0, 1)), f.x), d = mix(dn_c(i + ivec3(0, 1, 1)), dn_c(i + ivec3(1, 1, 1)), f.x);\n"
    "  return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);\n"
    "}\n"
    "float dissolve_noise(vec3 p) { return dn_v(p * 5.0) * 0.65 + dn_v(p * 11.0 + 17.0) * 0.35; }\n"
    "void main() { if (v_fx0.w > 0.0 || texture(u_tex, v_uv).a < 0.5 || (v_fx0.x > 0.0 && dissolve_noise(v_op) < v_fx0.x)) discard; }\n";
/* post-processing: a full-screen triangle; bloom down (4 bilinear taps, bright pass on the first), up (tent), composite */
static const char *POST_VS =
    "out vec2 v_uv; void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); v_uv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
static const char *SKY_FS =   /* the same gradient as the soft renderer's sky_fill; 0.10.76 u_top.w: arc_set_day's sky */
    "in vec2 v_uv; uniform mat4 u_ivp; uniform vec4 u_top, u_hor, u_bot; uniform vec4 dy[9]; out vec4 o_col;\n#define DY_LOOP\n" ARC__DAY_SRC
    "void main() {\n"
    "  vec2 n = v_uv * 2.0 - 1.0; vec4 a = u_ivp * vec4(n, -1.0, 1.0), b = u_ivp * vec4(n, 1.0, 1.0);\n"
    "  vec3 d = b.xyz / b.w - a.xyz / a.w; float t = d.y / length(d);\n"
    "  if (u_top.w > 1.5) { o_col = vec4(day_sky(normalize(d), u_top.rgb, u_hor.rgb, u_bot.rgb, ivec2(gl_FragCoord.xy)), 1.0); return; }\n"
    "  o_col = vec4(mix(u_hor.rgb, t >= 0.0 ? u_top.rgb : u_bot.rgb, min(abs(t), 1.0)), 1.0);\n"
    "}\n";
/* 0.10.37 water (arc_draw_water): the soft renderer's water_px line for line; the depth drawn so far on unit 6, the
   mirror pass on 9, the game's normal map on 7. u_vs: width, height, flip, reversed-Z; u_rp: mirror on,
   surfaces that can cover this one, 1/w, 1/h; u_wo: those (0.10.40), 2 vec4 each: its area, { level, area kind };
   the world mask on 16 */
/* 0.10.54 haze: ARC__HAZE_SRC with this language's names; u_two: 0 the half-size march, 1 the joining over the picture */
static const char *HAZE_FS =
    "uniform highp sampler2D u_depth, u_half; uniform highp sampler2DShadow u_shadow, u_lshadow; uniform highp usampler2D u_ltile; uniform float u_two; out vec4 o_col;\n"
    "uniform vec4 hz[8]; uniform vec4 sh, shc, ld, mlc, cp[3]; uniform mat4 cvp[3], ivp;\n"
    "#define HZ_LOOP\n#define HZ_UNROLL\n#define HZ_HLIN(h) hz_lin(HZ_DEP(min((h) * 2, fs - 1)))\n#define HZ_MUL(m, v) ((m) * (v))\n#define HZ_CMP(at, r) texture(u_shadow, vec3(at, r))\n#define HZ_LCMP(at, r) texture(u_lshadow, vec3(at, r))\n"
    "#define HZ_DEP(p) texelFetch(u_depth, p, 0).r\n#define HZ_HALF(p) texelFetch(u_half, p, 0)\n"
    "vec4 HZ_LT(int li, int k) { int i = li * 4 + k; return uintBitsToFloat(texelFetch(u_ltile, ivec2(i & 63, 37 + (i >> 6)), 0)); }\n"
    "uint HZ_TILE(int x, int y) { int t = y * 16 + x; return texelFetch(u_ltile, ivec2(t >> 2, 36), 0)[t & 3]; }\n"
    "int HZ_IDX(int at) { return int(texelFetch(u_ltile, ivec2((at >> 2) & 63, at >> 8), 0)[at & 3]); }\n"
    "vec3 toE(vec3 c) { c = max(c, 0.0); return mix(c, pow(c, vec3(1.0 / 2.2)), lessThan(c, vec3(1.0))); }\n"
    ARC__HAZE_SRC
    "void main() { ivec2 q = ivec2(gl_FragCoord.xy); if (u_two < 0.5) o_col = hz_march(q); else o_col = hz_join(q); }\n";
static const char *WATER_FS =
    "uniform highp sampler2D u_depth; uniform sampler2D u_rtex, u_ntex; uniform mat4 u_ivp; uniform vec4 u_w[23];\n"
    "uniform highp sampler2D u_ftex, u_stex;\n"   /* 0.10.41: the foam map, the shore field */
    "uniform vec4 u_eye, u_ld, u_lc, u_amb, u_fc, u_fog, u_et, u_eh, u_vs, u_rp; uniform float u_time, u_hasd; out vec4 o_col;\n"
    "uniform vec4 u_wo[6]; uniform highp sampler2D u_wmask; uniform vec4 u_wm0, u_wm1;\n"
    "bool win(float kind, vec4 a, vec2 p) { if (kind > 1.5) { vec2 d = p - a.xy; return dot(d, d) <= a.z * a.z; } return kind < 0.5 || (p.x >= a.x && p.x <= a.z && p.y >= a.y && p.y <= a.w); }\n"
    "float wh(int x, int y) { highp uint h = uint(x) * 73856093u ^ uint(y) * 19349663u; h = (h ^ (h >> 13u)) * 1274126177u; h ^= h >> 16u; return float(h & 0xFFFFu) / 65535.0; }\n"
    "float wn(vec2 p) { vec2 f = floor(p), a = p - f; ivec2 i = ivec2(f); a = a * a * (3.0 - 2.0 * a);\n"
    "  float p0 = wh(i.x, i.y), p1 = wh(i.x + 1, i.y), p2 = wh(i.x, i.y + 1), p3 = wh(i.x + 1, i.y + 1);\n"
    "  float r0 = p0 + (p1 - p0) * a.x; return r0 + ((p2 + (p3 - p2) * a.x) - r0) * a.y; }\n"
    "float wht(vec2 q, float t, float sp) { return wn(q + t * sp * u_w[10].xy) * 0.6 + wn(q * 2.3 + t * sp * u_w[10].zw) * 0.4; }\n"
    "float sat(float x) { return clamp(x, 0.0, 1.0); }\n"
    "float wtile(vec2 uv, int lv) { ivec2 sz = textureSize(u_ftex, lv); vec2 g = fract(uv) * vec2(sz) - 0.5, b = floor(g), f = g - b; ivec2 i0 = (ivec2(b) + sz) % sz, i1 = (i0 + 1) % sz;\n"
    "  return mix(mix(texelFetch(u_ftex, i0, lv).r, texelFetch(u_ftex, ivec2(i1.x, i0.y), lv).r, f.x), mix(texelFetch(u_ftex, ivec2(i0.x, i1.y), lv).r, texelFetch(u_ftex, i1, lv).r, f.x), f.y); }\n"
    "float ws1(int x, int y) { vec2 c = texelFetch(u_stex, ivec2(x, y), 0).rg; return (c.r * 256.0 + c.g) / 257.0; }\n"
    "float wshore(vec2 uv) { ivec2 sz = textureSize(u_stex, 0); vec2 g = uv * vec2(sz - 1), b = floor(g), f = g - b; ivec2 i0 = clamp(ivec2(b), ivec2(0), sz - 1), i1 = min(i0 + 1, sz - 1);\n"
    "  return mix(mix(ws1(i0.x, i0.y), ws1(i1.x, i0.y), f.x), mix(ws1(i0.x, i1.y), ws1(i1.x, i1.y), f.x), f.y); }\n"
    "#define SE_W(i) u_w[i]\n#define SE_SH(uv) wshore(uv)\n" ARC__SEA_SRC
    "vec3 unp(vec2 n, float z) { vec4 v = u_ivp * vec4(n, z, 1.0); return v.xyz / (abs(v.w) < 1e-12 ? 1e-12 : v.w); }\n"
    "void main() {\n"
    "  float L = u_w[0].x; vec2 nd = gl_FragCoord.xy / u_vs.xy * 2.0 - 1.0; nd.y *= u_vs.z;\n"
    "  vec3 O = unp(nd, u_vs.w > 0.5 ? 1.0 : -1.0), D = unp(nd, 0.0) - O; if (length(D) < 1e-12) discard; D = normalize(D);\n"
    "  float tp; bool sea = SE_W(21).x > 0.0; if (sea) { tp = se_hit(O, D); if (tp < 0.0) discard; } else { if (O.y <= L || D.y > -1e-5) discard; tp = (L - O.y) / D.y; }\n"
    "  vec3 H = vec3(O.x + D.x * tp, sea ? O.y + D.y * tp : L, O.z + D.z * tp); vec4 sl = vec4(0.0, 0.0, 0.0, 0.0);\n"
    "  if (!win(u_w[0].w, u_w[1], H.xz)) discard;\n"
    "  for (int j = 0; j < 3; j++) { if (float(j) >= u_rp.y) break; vec4 q = u_wo[j * 2 + 1];\n"   /* 0.10.40: another surface in front covers this one */
    "    if (D.y < -1e-5 && O.y > q.x && win(q.y, u_wo[j * 2], O.xz + D.xz * ((q.x - O.y) / D.y))) discard; }\n"
    "  float dep = u_hasd > 0.5 ? texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r : (u_vs.w > 0.5 ? 0.0 : 1.0);\n"
    "  bool scene = u_vs.w > 0.5 ? dep > 0.0 : dep < 1.0; float ts = 1e30, dv = 1e30; vec3 Sp = vec3(0.0);\n"
    "  if (scene) { Sp = unp(nd, dep * 2.0 - 1.0); ts = dot(Sp - O, D); if (ts <= tp) discard; dv = H.y - Sp.y; }\n"
    "  float dr = ts - tp, t = u_time, s = u_w[5].x, sp = u_w[5].y, k = u_w[5].z; vec3 n;\n"
    "  if (u_w[6].x > 0.0) {\n"
    "    vec2 a = textureLod(u_ntex, fract(H.xz * s * 0.5 + t * sp * u_w[11].xy), 0.0).rg;\n"
    "    vec2 b = textureLod(u_ntex, fract(H.xz * s * 0.37 + t * sp * u_w[11].zw), 0.0).rg;\n"
    "    n = vec3((a.x + b.x - 1.0) * k * 2.0, 1.0, (a.y + b.y - 1.0) * k * 2.0);\n"
    "  } else {\n"
    "    vec2 q = H.xz * s; float e = 0.15;\n"
    "    float hx = (wht(q + vec2(e, 0.0), t, sp) - wht(q - vec2(e, 0.0), t, sp)) / (2.0 * e);\n"
    "    float hz = (wht(q + vec2(0.0, e), t, sp) - wht(q - vec2(0.0, e), t, sp)) / (2.0 * e);\n"
    "    n = vec3(-hx * k, 1.0, -hz * k);\n"
    "  }\n"
    "  if (sea) { sl = se_slope(H.xz, tp * length(D.xz)); n.xz -= sl.xy; }\n"
    "  n = normalize(n); vec3 V = -D;\n"
    "  float kd = clamp(dv / u_w[0].y, 0.0, 1.0), ndl = max(dot(n, u_ld.xyz), 0.0);\n"
    "  float ku = kd, dkd = 1.0 / u_w[0].y;\n"
    "  if (u_w[7].w > 0.0) { float mk = u_w[7].w / u_w[0].y; if (kd < mk) { ku = kd / mk * 0.5; dkd = 0.5 / u_w[7].w; } else { ku = 0.5 + (kd - mk) / (1.0 - mk) * 0.5; dkd = 0.5 / (u_w[0].y - u_w[7].w); } }\n"
    "  if (u_w[6].w > 0.0) { float qq = ku * u_w[6].w, qi = floor(qq), sq = clamp(u_w[9].w * dkd * u_w[6].w, 0.001, 1.0); ku = sat((qi + smoothstep(1.0 - sq, 1.0, qq - qi)) / (u_w[6].w - 1.0)); }\n"
    "  vec3 bc = mix(u_w[2].rgb, u_w[3].rgb, ku);\n"
    "  if (u_w[7].w > 0.0) { if (ku < 0.5) bc = mix(u_w[2].rgb, u_w[7].rgb, ku * 2.0); else bc = mix(u_w[7].rgb, u_w[3].rgb, ku * 2.0 - 1.0); }\n"
    "  bc = mix(bc, SE_W(2).rgb, sl.z * sl.z * 0.45);\n"
    "  vec3 col = bc * (u_amb.rgb + u_lc.rgb * ndl);\n"
    "  float ndv = max(dot(n, V), 0.0), om = 1.0 - ndv, fr = 0.02 + 0.98 * om * om * om * om * om; vec3 rc;\n"
    "  float ry = D.y - 2.0 * dot(D, n) * n.y;\n"
    "  if (u_w[6].y > 0.0 && u_rp.x > 0.0) rc = textureLod(u_rtex, gl_FragCoord.xy * u_rp.zw + 0.03 * vec2(n.x, -n.z), 0.0).rgb;\n"
    "  else rc = mix(u_eh.rgb, u_et.rgb, clamp(ry, 0.0, 1.0)) * u_et.w;\n"
    "  col = mix(col, rc, clamp(u_w[4].w * (0.25 + 0.75 * fr), 0.0, 1.0));\n"
    "  vec3 hv = u_ld.xyz + V; float hl = length(hv);\n"
    "  float ndh = hl > 1e-6 ? max(dot(n, hv) / hl, 0.0) : 0.0, spec = pow(max(ndh, 1e-6), u_w[9].x);\n"
    "  if (u_w[9].y > 0.0) { float qq = spec * u_w[9].y, qi = floor(qq); spec = (qi + smoothstep(0.45, 0.55, qq - qi)) / u_w[9].y; }\n"
    "  spec *= u_w[8].w;\n"
    "  if (u_w[9].z > 0.0) {\n"
    "    float tw = wn(H.xz * 7.0 + vec2(t * 0.9, -t * 0.6)) * wn(H.xz * 11.0 + vec2(-t * 0.7, t * 1.1));\n"
    "    spec += smoothstep(0.62, 0.72, tw) * smoothstep(0.45, 0.6, wht(H.xz * s, t, sp)) * pow(max(ndh, 1e-6), 6.0) * u_w[9].z * 1.5;\n"
    "  }\n"
    "  vec3 gc = u_lc.rgb; if (u_w[8].x >= 0.0) gc = u_w[8].rgb * max(u_lc.r, max(u_lc.g, u_lc.b));\n"
    "  col += gc * spec;\n"
    "  float a = scene ? 1.0 - u_w[0].z * (1.0 - kd) : 1.0, caust = 0.0;\n"
    "  if (scene && u_w[5].w > 0.0) {\n"
    "    vec2 c = Sp.xz * 1.3 + n.xz * 0.6;\n"
    "    float cd = wn(c + vec2(t * 0.25, -t * 0.2)) + wn(c * 1.4 + vec2(-t * 0.2, t * 0.17)) - 1.0, cv;\n"
    "    if (u_w[16].x > 0.0) { float bl = u_w[16].x * min(kd * 2.0, 1.0), rd = 0.3 * bl; cv = pow(max(1.0 - sqrt(cd * cd + rd * rd), 1e-4), 8.0 - 5.0 * bl); }\n"
    "    else { cv = 1.0 - abs(cd); cv *= cv; cv *= cv; cv *= cv; }\n"
    "    caust = u_w[5].w * cv * (1.0 - kd) * (1.0 - a) * 0.9;\n"
    "  }\n"
    "  float dfo = min(dv, dr * 0.7), edge = 1.0 - clamp(dfo / u_w[2].w, 0.0, 1.0);\n"
    "  float fn = wn(H.xz * 1.7 + t * u_w[12].xy + n.xz * 0.8) * 0.65 + wn(H.xz * 4.3 + t * u_w[12].zw) * 0.35;\n"
    "  float pat = 0.0, cut = 1.0 - u_w[13].y, foam;\n"
    "  if (u_w[13].x > 0.0) {\n"
    "    vec2 nb = nd + vec2(0.0, 2.0 / u_vs.y); vec3 O2 = unp(nb, (u_vs.w > 0.5 ? 1.0 : -1.0)), D2 = normalize(unp(nb, 0.0) - O2);\n"
    "    float tx = length(O2 - O + (D2 - D) * tp) / sqrt(max(-D.y, 1e-3)) * u_w[13].x * float(textureSize(u_ftex, 0).x); int lv = int(clamp(floor(log2(max(tx, 1.0)) + 0.5), 0.0, u_w[13].z - 1.0));\n"
    "    pat = wtile((H.xz + t * sp * u_w[12].xy * 2.0) * u_w[13].x, lv) * 0.6 + wtile((H.xz * 0.73 + t * sp * u_w[12].zw * 2.0) * u_w[13].x + vec2(0.37, 0.61), lv) * 0.4;\n"
    "    foam = sat((pat - 1.0 + edge * cut) * 6.0);\n"
    "  } else foam = sat((edge * edge * 1.3 + (fn - 0.5) - 0.45) * 5.0);\n"
    "  foam = max(foam, smoothstep(0.85, 1.0, edge));\n"
    "  if (sea) foam = max(foam, max(SE_W(22).x * smoothstep(0.5, 0.85, sl.z + (fn - 0.5) * 1.3), smoothstep(0.62, 0.95, sl.w + (fn - 0.5) * 0.9)));\n"
    "  if (u_w[13].w > 0.0) {\n"
    "    vec2 su = (H.xz - u_w[15].xy) * u_w[15].zw;\n"
    "    if (su.x >= 0.0 && su.x <= 1.0 && su.y >= 0.0 && su.y <= 1.0) {\n"
    "      float d = wshore(su) * u_w[14].w, ff = 1.0 - sat(d / min(u_w[13].w * u_w[14].x, u_w[14].w));\n"
    "      if (d > 0.0 && ff > 0.0) {\n"
    "        float ph = (d + (fn - 0.5) * u_w[14].x * 0.5 + t * u_w[14].y) / u_w[14].x, c = abs(fract(ph) - 0.5) * 2.0;\n"
    "        float m = sat((1.0 - c / (u_w[14].z * (0.4 + 0.6 * ff))) * 2.5) * smoothstep(0.0, 0.25, ff);\n"
    "        foam = max(foam, u_w[13].x > 0.0 ? sat((pat - 1.0 + m * min(cut * 1.5, 1.0)) * 6.0) : sat((m * 1.4 + (fn - 0.5) * 1.2 - 0.6) * 5.0));\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  foam *= u_w[3].w;\n"
    "  col = mix(col, u_w[4].rgb * (u_amb.rgb + u_lc.rgb * 0.8), foam); a = max(a, foam);\n"
    "  if (u_wm1.w > 0.5) {\n"   /* 0.10.40 fog of war, as on meshes */
    "    ivec2 sz = textureSize(u_wmask, 0); vec2 g = (H.xz - u_wm0.xy) * u_wm0.z - 0.5, b0 = floor(g), f = g - b0;\n"
    "    f = u_wm0.w < 0.01 ? step(vec2(0.5), f) : smoothstep(vec2(0.5 - 0.5 * u_wm0.w), vec2(0.5 + 0.5 * u_wm0.w), f);\n"
    "    ivec2 i0 = clamp(ivec2(b0), ivec2(0), sz - 1), i1 = clamp(ivec2(b0) + 1, ivec2(0), sz - 1);\n"
    "    float m00 = texelFetch(u_wmask, ivec2(i0.x, i0.y), 0).r, m10 = texelFetch(u_wmask, ivec2(i1.x, i0.y), 0).r;\n"
    "    float m01 = texelFetch(u_wmask, ivec2(i0.x, i1.y), 0).r, m11 = texelFetch(u_wmask, ivec2(i1.x, i1.y), 0).r;\n"
    "    float m = mix(mix(m00, m10, f.x), mix(m01, m11, f.x), f.y); col = mix(u_wm1.rgb, col, m); caust *= m; }\n"
    "  float fog = 0.0, dist = length(H - u_eye.xyz);\n"
    "  if (u_fog.z > 0.0) { if (u_fog.w > 0.0) { float kk = u_fog.w * dist; fog = 1.0 - exp(-kk * kk); } else fog = clamp((dist - u_fog.x) * u_fog.y, 0.0, 1.0); }\n"
    "  col = mix(col, u_fc.rgb, fog);\n"
    "  o_col = vec4(col * a + caust * u_lc.rgb * (1.0 - fog), a);\n"
    "}\n";
static const char *DOWN_FS =
    "in vec2 v_uv; uniform sampler2D u_src; uniform vec2 u_texel; uniform float u_threshold; out vec4 o_col;\n"
    "bool badf(float x) { highp uint u = floatBitsToUint(x); return (u & 0x7F800000u) == 0x7F800000u; }\n"   /* 0.10.12: NaN or Inf (bit test: no compiler folds it) */
    "vec3 fin(vec3 c) { return vec3(badf(c.r) ? 0.0 : max(c.r, 0.0), badf(c.g) ? 0.0 : max(c.g, 0.0), badf(c.b) ? 0.0 : max(c.b, 0.0)); }\n"
    "void main() {\n"
    "  vec3 c = (fin(texture(u_src, v_uv + vec2(-u_texel.x, -u_texel.y)).rgb) + fin(texture(u_src, v_uv + vec2(u_texel.x, -u_texel.y)).rgb)\n"
    "          + fin(texture(u_src, v_uv + vec2(-u_texel.x, u_texel.y)).rgb) + fin(texture(u_src, v_uv + u_texel).rgb)) * 0.25;\n"
    "  if (u_threshold >= 0.0) { float l = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = min(c * (l > 1e-4 ? max(l - u_threshold, 0.0) / l : 0.0), vec3(64.0)); }\n"
    "  o_col = vec4(c, 1.0);\n"
    "}\n";
static const char *UP_FS =
    "in vec2 v_uv; uniform sampler2D u_src, u_down; uniform vec2 u_texel; out vec4 o_col;\n"
    "void main() {\n"
    "  vec3 c = texture(u_down, v_uv).rgb;\n"
    "  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) c += texture(u_src, v_uv + vec2(float(i), float(j)) * u_texel).rgb * (float((i == 0 ? 2 : 1) * (j == 0 ? 2 : 1)) / 16.0);\n"
    "  o_col = vec4(c, 1.0);\n"
    "}\n";
/* 0.11.5 straight across a flat surface: 1 / distance, or the distance (orthographic). n: from the top left */
#define AO_AV \
    "float AV(vec2 n, float d) { float z = d * 2.0 - 1.0; return u_ss.w > 0.5 ? dot(vec4(u_ivp[0].w, u_ivp[1].w, u_ivp[2].w, u_ivp[3].w), vec4(n.x * 2.0 - 1.0, 1.0 - n.y * 2.0, z, 1.0)) : z * length(u_ivp[2].xyz); }\n"
/* ssao (as soft_ssao): r = ao, g = 1 where something was drawn; rows here are bottom-up, x/y below top-down */
static const char *SSAO_FS =
    "in vec2 v_uv; uniform highp sampler2D u_depth; uniform mat4 u_ivp, u_vp; uniform vec4 u_ss; uniform float u_half; out vec4 o_col;\n" AO_AV   /* ss: w, h, radius, perspective */
    "#ifdef ARC_ZREV\n"   /* 0.7.2 reversed-Z: nothing drawn = 0; orthographic clip z falls with distance */
    "#define EMPTY(d) ((d) <= 0.0)\n#define ZS(v) (-(v))\n"
    "#else\n"
    "#define EMPTY(d) ((d) >= 1.0)\n#define ZS(v) (v)\n"
    "#endif\n"
    "const vec3 K[16] = vec3[16](vec3(0.0257, 0.0000, 0.1511), vec3(-0.0350, 0.0321, 0.1562), vec3(0.0059, -0.0673, 0.1667), vec3(0.0550, 0.0717, 0.1819), vec3(-0.1159, -0.0205, 0.2011), vec3(0.1272, -0.0809, 0.2235), vec3(-0.0494, 0.1838, 0.2481), vec3(-0.1094, -0.2106, 0.2740), vec3(0.2746, 0.1003, 0.3000), vec3(-0.3293, 0.1359, 0.3247), vec3(0.1821, -0.3890, 0.3463), vec3(0.1535, 0.4894, 0.3626), vec3(-0.5252, -0.3044, 0.3705), vec3(0.6962, -0.1530, 0.3650), vec3(-0.4782, 0.6801, 0.3369), vec3(-0.1241, -0.9578, 0.2591));\n"
    "const float BY[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);\n"
    "float dep(int x, int y) { int w = int(u_ss.x), h = int(u_ss.y); x = clamp(x, 0, w - 1); y = clamp(y, 0, h - 1); return texelFetch(u_depth, ivec2(x, h - 1 - y), 0).r; }\n"
    "vec3 wpos(int x, int y, float d) { vec4 p = u_ivp * vec4((float(x) + 0.5) / u_ss.x * 2.0 - 1.0, 1.0 - (float(y) + 0.5) / u_ss.y * 2.0, d * 2.0 - 1.0, 1.0); return p.xyz / p.w; }\n"
    "void main() {\n"
    "  bool hf = u_half > 0.5; int px = int(gl_FragCoord.x), py = (hf ? (int(u_ss.y) + 1) / 2 : int(u_ss.y)) - 1 - int(gl_FragCoord.y), x = hf ? px * 2 : px, y = hf ? py * 2 : py;\n"   /* 0.11.5 */
    "  float d = dep(x, y);\n"
    "  if (EMPTY(d)) { o_col = vec4(0.0); return; }\n"
    "  vec3 P = wpos(x, y, d);\n"
    "  float dl = dep(x - 1, y), dr = dep(x + 1, y), du = dep(x, y - 1), dd = dep(x, y + 1);\n"
    "  vec3 ex = abs(dr - d) < abs(d - dl) ? wpos(x + 1, y, dr) - P : P - wpos(x - 1, y, dl);\n"
    "  vec3 ey = abs(dd - d) < abs(d - du) ? wpos(x, y + 1, dd) - P : P - wpos(x, y - 1, du);\n"
    "  vec3 N = normalize(cross(ey, ex));\n"
    "  float ang = BY[(py & 3) * 4 + (px & 3)] * (6.28318531 / 16.0);\n"
    "  vec3 hlp = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);\n"
    "  vec3 T0 = normalize(cross(hlp, N)), B0 = cross(N, T0), T = T0 * cos(ang) + B0 * sin(ang), B = cross(N, T);\n"
    "  float occ = 0.0, R = u_ss.z;\n"
    "  for (int k = 0; k < 16; k++) {\n"
    "    vec3 sp = P + (T * K[k].x + B * K[k].y + N * K[k].z) * R;\n"
    "    vec4 c = u_vp * vec4(sp, 1.0);\n"
    "    if (c.w <= 1e-6) continue;\n"
    "    float sx = (c.x / c.w * 0.5 + 0.5) * u_ss.x, sy = (0.5 - c.y / c.w * 0.5) * u_ss.y;\n"
    "    if (sx < 0.0 || sy < 0.0 || sx >= u_ss.x || sy >= u_ss.y) continue;\n"
    "    int ix = int(sx), iy = int(sy); float qd = dep(ix, iy);\n"
    "    if (EMPTY(qd)) continue;\n"
    "    vec3 Q = wpos(ix, iy, qd); vec4 qc = u_vp * vec4(Q, 1.0);\n"
    "    bool hid = u_ss.w > 0.5 ? qc.w < c.w - 0.025 * R : ZS(qc.z) < ZS(c.z) - 0.025 * R * abs(u_vp[2][2]);\n"
    "    if (hid) occ += clamp(2.0 - distance(Q, P) / R, 0.0, 1.0);\n"
    "  }\n"
    "  o_col = vec4(1.0 - occ / 16.0, 1.0, hf ? AV((vec2(float(x), float(y)) + 0.5) / u_ss.xy, d) : 0.0, 1.0);\n"
    "}\n";
static const char *COMP_FS =
    "in vec2 v_uv; uniform sampler2D u_scene, u_bloom, u_tilt, u_ao, u_lut; uniform vec4 u_p0, u_p1, u_p2, u_p3, u_p4, u_res; uniform float u_nan; out vec4 o_col;\n"
    "uniform highp sampler2D u_dep; uniform mat4 u_ivp; uniform vec4 u_ss; uniform float u_half;\n" AO_AV
    "#ifdef ARC_ZREV\n#define EMPTY(d) ((d) <= 0.0)\n#else\n#define EMPTY(d) ((d) >= 1.0)\n#endif\n"
    "bool badf(float x) { highp uint u = floatBitsToUint(x); return (u & 0x7F800000u) == 0x7F800000u; }\n"   /* 0.10.12: NaN or Inf (bit test: no compiler folds it) */
    "vec3 fin(vec3 c) { return vec3(badf(c.r) ? 0.0 : max(c.r, 0.0), badf(c.g) ? 0.0 : max(c.g, 0.0), badf(c.b) ? 0.0 : max(c.b, 0.0)); }\n"

    /* p0: bloom, exposure, tonemap, desaturate; p1: contrast, vignette, aspect, scanline period; p2: tilt, focus, width, 1/levels;
       p3: ssao, fxaa (below 0: taa's sharpening), crt, pixelate; p4: aberration, scanlines, lut strength (0 = none), lut size; res: w, h, 1/w, 1/h.
       q: top-down screen uv (as the soft renderer); tc: texture coordinates (bottom-up) */
    "vec3 S(vec2 tc) { return fin(texture(u_scene, tc).rgb); }\n"
    "vec3 sharp(vec2 tc) {\n"   /* 0.10.69 as soft_sharp */
    "  vec3 c = S(tc), a = S(tc - vec2(u_res.z, 0.0)), b = S(tc + vec2(u_res.z, 0.0)), d = S(tc - vec2(0.0, u_res.w)), e = S(tc + vec2(0.0, u_res.w));\n"
    "  return clamp(c - u_p3.y * (c - 0.25 * (a + b + d + e)), min(min(min(a, b), min(d, e)), c), max(max(max(a, b), max(d, e)), c));\n"
    "}\n"
    "vec3 toL(vec3 c) { c = max(c, 0.0); return mix(c, pow(c, vec3(2.2)), lessThan(c, vec3(1.0))); }\n"   /* 0.10.44 */
    "vec3 toE(vec3 c) { c = max(c, 0.0); return mix(c, pow(c, vec3(1.0 / 2.2)), lessThan(c, vec3(1.0))); }\n"
    "float luma(vec3 c) { return sqrt(dot(clamp(c, 0.0, 1.0), vec3(0.299, 0.587, 0.114))); }\n"
    "float FL(vec2 p) { return luma(S(p)); }\n"
    "vec3 fxaa(vec2 tc) {\n"
    "  float tx = u_res.z, ty = u_res.w, up = u_res.w;\n"
    "  vec3 c = S(tc); float M = luma(c), N = FL(tc + vec2(0.0, up)), So = FL(tc - vec2(0.0, up)), E = FL(tc + vec2(tx, 0.0)), W = FL(tc - vec2(tx, 0.0));\n"
    "  float mn = min(M, min(min(N, So), min(E, W))), mx = max(M, max(max(N, So), max(E, W))), range = mx - mn;\n"
    "  if (range < max(0.0312, 0.125 * mx)) return c;\n"
    "  float NW = FL(tc + vec2(-tx, up)), NE = FL(tc + vec2(tx, up)), SW = FL(tc + vec2(-tx, -up)), SE = FL(tc + vec2(tx, -up));\n"
    "  float sub = clamp(abs((2.0 * (N + So + E + W) + NW + NE + SW + SE) / 12.0 - M) / range, 0.0, 1.0); sub = sub * sub * (3.0 - 2.0 * sub); sub = sub * sub * 0.75;\n"
    "  float eh = abs(NW + SW - 2.0 * W) + 2.0 * abs(N + So - 2.0 * M) + abs(NE + SE - 2.0 * E);\n"
    "  float ev = abs(NW + NE - 2.0 * N) + 2.0 * abs(W + E - 2.0 * M) + abs(SW + SE - 2.0 * So);\n"
    "  bool horz = eh >= ev;\n"
    "  vec2 nrm = horz ? vec2(0.0, up) : vec2(-tx, 0.0), al = horz ? vec2(tx, 0.0) : vec2(0.0, ty);\n"
    "  float L1 = horz ? N : W, L2 = horz ? So : E, g1 = abs(L1 - M), g2 = abs(L2 - M);\n"
    "  bool p1 = g1 >= g2; vec2 st = p1 ? nrm : -nrm; float lo = ((p1 ? L1 : L2) + M) * 0.5, gs = max(g1, g2) * 0.25;\n"
    "  vec2 pb = tc + st * 0.5, pn = pb - al, pp = pb + al;\n"
    "  float en = FL(pn) - lo, ep = FL(pp) - lo; bool dn = abs(en) >= gs, dp = abs(ep) >= gs;\n"
    "  float Q[8] = float[8](1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 4.0);\n"
    "  for (int i = 0; i < 8; i++) {\n"
    "    if (dn && dp) break;\n"
    "    if (!dn) { pn -= al * Q[i]; en = FL(pn) - lo; dn = abs(en) >= gs; }\n"
    "    if (!dp) { pp += al * Q[i]; ep = FL(pp) - lo; dp = abs(ep) >= gs; }\n"
    "  }\n"
    "  float aa = dot(al, al), dstn = dot(tc - pn, al) / aa, dstp = dot(pp - tc, al) / aa;\n"
    "  bool mlt = M - lo < 0.0, good = dstn < dstp ? ((en < 0.0) != mlt) : ((ep < 0.0) != mlt);\n"
    "  float off = good ? 0.5 - min(dstn, dstp) / (dstn + dstp) : 0.0; off = max(off, sub);\n"
    "  return S(tc + st * off);\n"
    "}\n"
    /* 0.11.5 ssao_half (as soft_ao_half, arc_soft.c); q, pixels and rows here are from the top left */
    "float AS(float a, float b, float c) { float d = b - a, e = c - b; return abs(d) < abs(e) ? d : e; }\n"
    "float ao_half(vec2 q) {\n"
    "  ivec2 sz = ivec2(u_ss.xy), P = clamp(ivec2(q * u_ss.xy), ivec2(0), sz - 1); float d = texelFetch(u_dep, ivec2(P.x, sz.y - 1 - P.y), 0).r; if (EMPTY(d)) return 1.0;\n"
    "  float v = AV((vec2(P) + 0.5) / u_ss.xy, d), tol = 0.5 * u_ss.z; if (u_ss.w > 0.5) { tol += 0.004 / v; tol *= v * v; }\n"
    "  vec2 hp = (q * u_ss.xy - 0.5) * 0.5, b = floor(hp), f = hp - b; ivec2 B = ivec2(b), top = (sz + 1) / 2 - 1; vec3 t[16];\n"
    "  for (int j = 0; j < 4; j++) for (int k = 0; k < 4; k++) { ivec2 h = clamp(B + ivec2(k - 1, j - 1), ivec2(0), top); t[j * 4 + k] = texelFetch(u_ao, ivec2(h.x, top.y - h.y), 0).rgb; }\n"
    "  vec4 ro = f.y > 0.5 ? vec4(t[8].b, t[9].b, t[10].b, t[11].b) : vec4(t[4].b, t[5].b, t[6].b, t[7].b), co = f.x > 0.5 ? vec4(t[2].b, t[6].b, t[10].b, t[14].b) : vec4(t[1].b, t[5].b, t[9].b, t[13].b);\n"
    "  ro = f.x > 0.5 ? ro.yzww : ro; co = f.y > 0.5 ? co.yzww : co; float gx = AS(ro.x, ro.y, ro.z), gy = AS(co.x, co.y, co.z), sr = 0.0, sw = 0.0;\n"
    "  vec4 wx = vec4(1.0 - f.x, 1.0, 1.0, f.x), wy = vec4(1.0 - f.y, 1.0, 1.0, f.y);\n"
    "  for (int m = 0; m < 4; m++) for (int n = 0; n < 4; n++) {\n"
    "    vec3 a = t[m * 4 + n]; vec2 o = b + vec2(float(n - 1), float(m - 1)) - vec2(P) * 0.5; float e = (a.b - v - gx * o.x - gy * o.y) / tol, w = a.g * wx[n] * wy[m] / (1.0 + e * e * e * e);\n"
    "    sr += a.r * w; sw += w;\n"
    "  }\n"
    "  return (sr + 0.02) / (sw + 0.02);\n"
    "}\n"
    "float ao(vec2 tc) {\n"
    "  if (u_half > 0.5) return ao_half(vec2(tc.x, 1.0 - tc.y));\n"
    "  vec2 c = texture(u_ao, tc).rg; if (c.g < 0.5) return 1.0;\n"
    "  float sr = 0.0, sg = 0.0;\n"
    "  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { vec2 a = texture(u_ao, tc + vec2(float(i), float(j)) * 1.5 * u_res.zw).rg; sr += a.r; sg += a.g; }\n"
    "  return sg > 1e-6 ? sr / sg : 1.0;\n"
    "}\n"
    "vec3 lut(vec3 c) {\n"
    "  float n = u_p4.w; c = clamp(c, 0.0, 1.0); float bl = c.b * (n - 1.0), b0 = floor(bl), b1 = min(b0 + 1.0, n - 1.0), f = bl - b0;\n"
    "  float x = c.r * (n - 1.0) + 0.5, y = (c.g * (n - 1.0) + 0.5) / n;\n"
    "  return mix(texture(u_lut, vec2((b0 * n + x) / (n * n), y)).rgb, texture(u_lut, vec2((b1 * n + x) / (n * n), y)).rgb, f);\n"
    "}\n"
    "void main() {\n"
    "  if (u_nan > 0.5) { vec3 r = texture(u_scene, v_uv).rgb; if (badf(r.r) || badf(r.g) || badf(r.b)) { o_col = vec4(1.0, 0.0, 1.0, 1.0); return; } }\n"   /* post nan on */
    "  vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y), q = uv, tc = v_uv;\n"
    "  if (u_p3.z > 0.0) {\n"
    "    vec2 d = q - 0.5; q = 0.5 + d * (1.0 + 0.25 * u_p3.z * dot(2.0 * d, 2.0 * d));\n"
    "    if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) { o_col = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
    "    tc = vec2(q.x, 1.0 - q.y);\n"
    "  }\n"
    "  float vs = q.y;\n"
    "  if (u_p3.w > 1.0) { q = (floor(q * u_res.xy / u_p3.w) + 0.5) * u_p3.w * u_res.zw; tc = vec2(q.x, 1.0 - q.y); }\n"
    "  vec3 s = u_p3.y > 0.5 ? fxaa(tc) : u_p3.y < 0.0 ? sharp(tc) : S(tc);\n"
    "  if (u_p4.x > 0.0) { vec2 o = 0.02 * u_p4.x * (q - 0.5); o.y = -o.y; s.r = S(tc + o).r; s.b = S(tc - o).b; }\n"
    "  if (u_p2.x > 0.0) s = mix(s, texture(u_tilt, tc).rgb * u_p2.w, u_p2.x * smoothstep(0.0, 1.0, clamp((abs(q.y - u_p2.y) - u_p2.z) / 0.2, 0.0, 1.0)));\n"
    "  bool ln = u_p0.z > 1.5;\n"   /* 0.10.44: p0.z = tonemap + 2 x linear light */
    "  if (ln) s = toL(s);\n"
    "  if (u_p3.x > 0.0) s *= u_p3.x > 1.5 ? 1.0 + (ao(tc) - 1.0) * (u_p3.x - 2.0) * (badf(texture(u_scene, tc).a) ? 1.0 : texture(u_scene, tc).a) : mix(1.0, ao(tc), u_p3.x);\n"
    "  vec3 bl = texture(u_bloom, tc).rgb * u_p0.x, c = s * u_p0.y + (ln ? toL(bl) : bl);\n"
    "  if (ln ? u_p0.z > 2.5 : u_p0.z > 0.5) { c = max(c, 0.0); c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14); }\n"
    "  if (ln) c = toE(c);\n"
    "  float l = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = mix(c, vec3(l), u_p0.w); c = (c - 0.5) * (1.0 + u_p1.x) + 0.5;\n"
    "  if (u_p4.z > 0.0) c = mix(c, lut(c), u_p4.z);\n"
    "  if (u_p1.y > 0.0) { vec2 d = (uv - 0.5) * vec2(u_p1.z, 1.0); float k = smoothstep(0.0, 1.0, clamp((length(d) / sqrt(0.25 * u_p1.z * u_p1.z + 0.25) - 0.45) / 0.55, 0.0, 1.0)); c *= 1.0 - u_p1.y * k; }\n"
    "  if (u_p4.y > 0.0) c *= 1.0 - u_p4.y * (0.5 - 0.5 * cos(6.28318531 * (vs * u_res.y - 0.5) / u_p1.w));\n"
    "  o_col = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";
/* 0.10.69 temporal anti-aliasing: ARC__TAA_SRC with this language's names */
static const char *TAA_FS =
    "in vec2 v_uv; uniform highp sampler2D u_now, u_past, u_depth, u_pgo; uniform vec4 ta_p, ta_r, ta_k[36]; uniform mat4 ta_m; layout(location=0) out vec4 o_col; layout(location=1) out vec4 o_go;\n"
    "#ifdef ARC_ZREV\n#define TA_NEARER(a, b) ((a) > (b))\n#else\n#define TA_NEARER(a, b) ((a) < (b))\n#endif\n"
    "#define TA_VAR\n#define TA_S 1.0\n#define TA_LOOP\n#define TA_MUL(m, v) ((m) * (v))\n#define TA_D(p) texelFetch(u_depth, p, 0).r\n#define TA_H(p) textureLod(u_past, p, 0.0)\n#define TA_W(p) texelFetch(u_pgo, p, 0).r\n"
    "bool badf(float x) { highp uint u = floatBitsToUint(x); return (u & 0x7F800000u) == 0x7F800000u; }\n"
    "vec4 TA_C(ivec2 p) { vec4 c = texelFetch(u_now, p, 0); return vec4(badf(c.r) ? 0.0 : max(c.r, 0.0), badf(c.g) ? 0.0 : max(c.g, 0.0), badf(c.b) ? 0.0 : max(c.b, 0.0), badf(c.a) ? 1.0 : c.a); }\n"
    ARC__TAA_SRC
    "void main() { o_col = ta_run(ivec2(gl_FragCoord.xy)); o_go = vec4(ta_go, 0.0, 0.0, 1.0); }\n";
static const char *LINE_VS =
    "layout(location=0) in vec3 a_pos; layout(location=1) in vec4 a_col; layout(location=2) in float a_gain; uniform mat4 u_vp; uniform float u_flip; out vec4 v_col;\n"
    "void main() { v_col = vec4(a_col.rgb * a_gain, a_col.a); gl_Position = u_vp * vec4(a_pos, 1.0); gl_Position.y *= u_flip;\n"
    "#ifdef ARC_ZFIX\n"
    "  gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;\n"
    "#endif\n"
    "}\n";
static const char *LINE_FS = "in vec4 v_col; out vec4 o_col; void main() { o_col = v_col; }\n";
static const char *QUAD_VS =
    "layout(location=0) in vec2 a_pos; layout(location=1) in vec2 a_uv; layout(location=2) in vec4 a_col; uniform vec2 u_screen; uniform float u_flip, u_tflip;\n"
    "out vec2 v_uv; out vec4 v_col;\n"
    "void main() { v_uv = vec2(a_uv.x, mix(a_uv.y, 1.0 - a_uv.y, u_tflip)); v_col = a_col; gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, (1.0 - a_pos.y / u_screen.y * 2.0) * u_flip, 0.0, 1.0); }\n";
static const char *QUAD_FS =
    "in vec2 v_uv; in vec4 v_col; uniform sampler2D u_tex; uniform float u_sdf; out vec4 o_col;\n"
    "void main() { vec4 t = texture(u_tex, v_uv);\n"
    "  if (u_sdf > 0.0) { float e = clamp((t.a - 0.5) * u_sdf + 0.5, 0.0, 1.0); t = vec4(1.0, 1.0, 1.0, e * e * (3.0 - 2.0 * e)); }\n"   /* 0.10.1 distance-field text */
    "  o_col = (v_uv.x < -2048.0 ? vec4(1.0) : t) * v_col; }\n";   /* plain triangles (ARC__UV_PLAIN): white */

typedef struct { GLuint vao, vbo, ibo, sbo; int icount; } gl_mesh;
static struct {
    GLuint mesh_prog, line_prog, quad_prog;
    union { struct { GLint u_amb, u_bones, u_btm, u_clip, u_cp, u_cut0, u_cut1, u_cut2, u_cut3, u_cvp, u_dtex, u_em, u_emap, u_env_bot, u_env_hor, u_env_top, u_etex, u_eye, u_fc, u_flip, u_fog, u_glow, u_ivp, u_layers, u_lc, u_ld, u_lg, u_lgrid, u_lsh, u_lshadow, u_ltile, u_m0, u_m1, u_m2, u_m3, u_m4, u_m5, u_m6, u_mflip, u_mtex, u_nlt, u_ntex, u_opaque, u_otex, u_paint, u_paint3, u_pat_fs, u_pat_vs, u_pjm, u_ptex, u_ramt, u_rim, u_rpar, u_rtex, u_sdepth, u_sh, u_shadow, u_shc, u_soft, u_spl, u_spl2, u_svp, u_tex, u_time, u_vp, u_wm0, u_wm1, u_wmask, u_us, u_wds, u_wx, u_hz0, u_mb; }; GLint locs[80]; };   /* the mesh program's uniforms, together: a custom shader's program has its own (0.10.52) */
    struct { GLuint prog, sprog; int ver; GLint locs[80], s_vp, s_flip, s_bones, s_tex, s_us, s_wds; } ush[ARC__MAX_SHADERS]; int ush_now;   /* 0.10.52 custom shaders' programs, and which one is in use (0: ARC's own) */
    GLint locs0[80]; const arc__pass *up; float uflip; bool uopaque, usoft; float usoft4[4];   /* what gl_mesh_uniforms was last given */
    GLuint soft_tex, soft_fbo; int soft_w, soft_h; GLenum soft_fmt; int soft_win;   /* 0.7 soft particles; soft_win: */
                                                                                                                  /* the window's format (index + 1, -1 = none) */
    GLuint dummy_arr; bool cut_on; float cut2[4]; 
    GLuint ltile_tex;   /* 0.10.46: all of the light data in one RGBA32UI texture, 64 wide: the lists (rows 0..35, 4 a texel), the tiles (row 36) and
                           the lights' floats as they are (from row 37), as WebGL2 promises only 16 textures a shader */
    const arc__frame_data *cur_frame;
    GLuint lsh_tex, lsh_fbo; int lsh_res; bool lsh_ok;    /* 0.9.5 light shadow atlas (6 x 4 faces of lsh_res); lsh_ok: drawn for the pass now */   /* 0.9.5 tiled lights: data (4 x 256 RGBA32F), a pass's tiles (16 x 9 R32UI), its lists (256 x 36 R8UI) */
    GLuint ibuf[ARC__MAX_IBUFS]; int ibuf_cap[ARC__MAX_IBUFS];   /* 0.10.30 resident instances; u_btm: draw tint - 1 */
    bool share;   /* 0.10.47: this pass's opaque pixels store their ambient share in the scene buffer's alpha */
    GLint ul_vp, ul_flip, uq_screen, uq_tex, uq_flip, uq_tflip, uq_sdf;
    GLuint inst_vbo, line_vao, line_vbo, ltri_vao, ltri_vbo, quad_vao, quad_vbo, imm_vao, imm_vbo, ident_vbo, bone_tex;
    GLuint fbo[ARC__MAX_TEXTURES], rbo[ARC__MAX_TEXTURES];
    uint8_t tfmt[ARC__MAX_TEXTURES]; int ctex;   /* 0.7.1: a texture's ARC_TEXFMT_* on the GPU; formats the GPU takes (bit 1 << fmt) */
    bool arr[ARC__MAX_TEXTURES];                 /* 0.9.6 the texture is an array (GL_TEXTURE_2D_ARRAY) */
    gl_mesh meshes[ARC__MAX_MESHES];
    GLuint tex[ARC__MAX_TEXTURES];
    int w, h;
    int msaa; GLuint ms_fbo, ms_color, ms_depth; int ms_w, ms_h;   /* multisampled screen, resolved into the window */
    /* shadows */
    GLuint shadow_prog, shadow_tex, shadow_fbo, shadow_dummy; int shadow_res;
    GLint us_vp, us_flip, us_bones, us_tex, us_wds;
    /* post-processing: the screen's 3D in HDR (optionally multisampled, resolved), bloom levels */
    GLuint down_prog, up_prog, comp_prog, post_vao, sky_prog, water_prog; GLint uw[20], uw_wm1, uw_ft, uw_st;   /* uw: 0.10.37 water uniforms */
    GLint uk_ivp, uk_top, uk_hor, uk_bot, uk_dy;
    GLuint haze_prog, hz_tex, hz_fbo; int hz_w, hz_h; GLint uz[16];   /* 0.10.54 haze: its program, half-size picture and uniforms */
    GLint ud_src, ud_texel, ud_thr, uu_src, uu_down, uu_texel, uc_scene, uc_bloom, uc_p0, uc_p1, uc_p2, uc_tilt, uc_ao, uc_lut, uc_p3, uc_p4, uc_res, uc_nan;
    GLuint taa_prog; GLint ut[8]; GLuint tq[4]; bool tq_on[4], tq_open; int tq_at;   /* 0.10.69: joining frames; the card's own time, a ring of queries */
    GLuint ssao_prog; GLint ua_depth, ua_ivp, ua_vp, ua_ss, ua_half, uc_half, uc_dep, uc_ivp, uc_ss;
    /* the post buffers: ps[0] the screen's, the rest render targets' own (0.8.2, arc_target_set_post; ps_id: the target) */
    struct gl_pset {
        GLuint scene_tex, scene_depth, scene_fbo, scene_ms_fbo, scene_ms_color, scene_ms_depth; int scene_w, scene_h, scene_samples; bool scene_plain; GLenum scene_fmt;
        GLuint bl_tex[ARC__BLOOM_LEVELS], bl_fbo[ARC__BLOOM_LEVELS], bu_tex[ARC__BLOOM_LEVELS], bu_fbo[ARC__BLOOM_LEVELS]; int bl_w[ARC__BLOOM_LEVELS], bl_h[ARC__BLOOM_LEVELS];
        GLuint tl_tex[ARC__TILT_LEVELS], tl_fbo[ARC__TILT_LEVELS], tu_tex[ARC__TILT_LEVELS], tu_fbo[ARC__TILT_LEVELS];   /* tilt-shift blur (sizes as bl_w/bl_h) */
        GLuint ao_tex, ao_fbo, aoh_tex, aoh_fbo; int aoh_w, aoh_h;   /* (0.11.5 aoh: at half size) */
        GLuint past_tex[2], past_go[2], past_fbo[2], col; int past_w, past_h, past_at;   /* 0.10.69 the picture so far, this one and the last (past_go: how fast each pixel moved); col: what the post effects read: scene_tex, or the joined picture */
        GLuint us_tex[2], us_fbo[2]; int us_w, us_h;   /* 0.10.58 the finished picture on its way through the game's full-screen shaders */
    } ps[1 + ARC__PSET_MAX];
    uint32_t ps_id[1 + ARC__PSET_MAX];
    /* 0.7.2 reversed-Z (arc__pass.zrev), fixed at init: the depth format of every depth buffer ARC makes, the value
       depth is cleared to, the usual compare and its opposite (x-ray, HIDDEN); clipctl: 0..1 clip range available
       (glClipControl / EXT_clip_control), clip01: what it is set to now */
    bool zrev, clipctl, clip01; GLenum dfmt, zless, zgreater; float dclear;
    GLuint rs_fbo, rs_color; int rs_w, rs_h;   /* WebGL2 + reversed-Z + msaa: a plain RGBA8 step between the multisampled screen and the (RGB) canvas */
} GL;
typedef struct gl_pset gl_pset;
static gl_pset *PS = &GL.ps[0];   /* the post buffers in use */
#if defined(ARC_GLES)
#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
EM_JS(int, arc_web_clip_control_init, (void), {
    var e = GLctx ? GLctx.getExtension('EXT_clip_control') : null; Module.arcClipCtl = e; return e ? 1 : 0;
});
EM_JS(void, arc_web_clip_control, (int zero_one), {
    var e = Module.arcClipCtl; if (e) e.clipControlEXT(e.LOWER_LEFT_EXT, zero_one ? e.ZERO_TO_ONE_EXT : e.NEGATIVE_ONE_TO_ONE_EXT);
});
#else   /* Android: the same extension of OpenGL ES */
static bool gl_has_ext(const char *name); void *arc__gl_get_proc(const char *name);
static void (*p_glClipControlEXT)(GLenum, GLenum);
static int arc_web_clip_control_init(void) { p_glClipControlEXT = gl_has_ext("GL_EXT_clip_control") ? (void (*)(GLenum, GLenum))arc__gl_get_proc("glClipControlEXT") : NULL; return p_glClipControlEXT != NULL; }
static void arc_web_clip_control(int zero_one) { if (p_glClipControlEXT) p_glClipControlEXT(0x8CA1, zero_one ? 0x935F : 0x935E); }
#endif
static void gl_clear_depth(float v) { glClearDepthf(v); }
#else
typedef void (APIENTRYP arc_clip_control_fn)(GLenum, GLenum);
static arc_clip_control_fn p_glClipControl;
static void gl_clear_depth(float v) { glClearDepth((GLdouble)v); }
#endif
#ifndef GL_LOWER_LEFT
#define GL_LOWER_LEFT 0x8CA1
#endif
#ifndef GL_NEGATIVE_ONE_TO_ONE
#define GL_NEGATIVE_ONE_TO_ONE 0x935E
#define GL_ZERO_TO_ONE 0x935F
#endif
/* the clip range for what comes next: 0..1 for reversed-Z passes, GL's own -1..1 for shadow maps */
static void gl_clip01(bool on) {
    if (!GL.clipctl || GL.clip01 == on) return;
    GL.clip01 = on;
#if defined(ARC_GLES)
    arc_web_clip_control(on ? 1 : 0);
#else
    p_glClipControl(GL_LOWER_LEFT, on ? GL_ZERO_TO_ONE : GL_NEGATIVE_ONE_TO_ONE);
#endif
}


static const char *g_gl_defs = "";   /* 0.7.2: #defines put before the next shaders' source */
static GLuint gl_shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type); const char *srcs[3] = { GLSL_HEADER, g_gl_defs, src };
    glShaderSource(s, 3, srcs, NULL); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "ARC error shader: %s\n", log); }
    return s;
}
static GLuint gl_program(const char *vs, const char *fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, gl_shader(GL_VERTEX_SHADER, vs)); glAttachShader(p, gl_shader(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; glGetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "ARC error link: %s\n", log); return 0; }
    return p;
}

#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif
#define INST_STRIDE ((GLsizei)sizeof(arc__instance))
/* per-vertex attributes 0-3 from the mesh, 4-5 from its skin buffer (or constants), 6-12 per instance */
static void gl_vertex_attribs(void) {
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(arc_vertex), (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(arc_vertex), (void *)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(arc_vertex), (void *)24);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(arc_vertex), (void *)28);
}
static void gl_instance_attribs(size_t base);
/* 0.10.30 the batch's copies: the frame's instance buffer at its first, or a resident buffer (false: gone) */
static bool gl_batch_insts(const arc__mesh_batch *mb) {
    if (!mb->ibuf) { glBindBuffer(GL_ARRAY_BUFFER, GL.inst_vbo); gl_instance_attribs(sizeof(arc__instance) * (size_t)mb->first); return true; }
    if (mb->ibuf >= ARC__MAX_IBUFS || !GL.ibuf[mb->ibuf] || mb->first + mb->count > GL.ibuf_cap[mb->ibuf]) return false;
    glBindBuffer(GL_ARRAY_BUFFER, GL.ibuf[mb->ibuf]); gl_instance_attribs(sizeof(arc__instance) * (size_t)mb->first);
    return true;
}
static void gl_instance_attribs(size_t base) {
    for (int a = 0; a < 4; a++) glVertexAttribPointer((GLuint)(6 + a), 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + (size_t)a * 16));
    glVertexAttribPointer(10, 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + 64));
    glVertexAttribPointer(11, 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + 80));
    glVertexAttribPointer(12, 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + 96));
    glVertexAttribPointer(13, 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + 112));
    glVertexAttribPointer(14, 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + 128));
    glVertexAttribPointer(15, 4, GL_FLOAT, GL_FALSE, INST_STRIDE, (void *)(base + 144));
}
#ifndef GL_TEXTURE_COMPARE_MODE
#define GL_TEXTURE_COMPARE_MODE 0x884C
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_HALF_FLOAT
#define GL_HALF_FLOAT 0x140B
#endif
static GLuint gl_depth_tex2(int n, int h) {   /* a comparison-sampled depth texture, cleared to 1 (fully lit) */
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, n, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    GLuint fb; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t, 0);
    GLenum none = GL_NONE; glDrawBuffers(1, &none);
    if (GL.zrev) gl_clear_depth(1.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glDeleteFramebuffers(1, &fb);
    return t;
}
static GLuint gl_depth_tex(int n) { return gl_depth_tex2(n, n); }
/* 0.7.1 compressed texture formats this GL takes (S3TC = BC1/BC3, RGTC = BC4/BC5 (core in desktop GL 3), BPTC = BC7) */
static bool gl_has_ext(const char *name) {
#if defined(__EMSCRIPTEN__)
    return emscripten_webgl_enable_extension(emscripten_webgl_get_current_context(), name) != 0;   /* also switches it on */
#else
    GLint n = 0; glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) { const char *e = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i); if (e && !strcmp(e, name)) return true; }
    return false;
#endif
}
static void gl_detect_ctex(void) {
    GL.ctex = 0;
#if defined(__ANDROID__)
    if (gl_has_ext("GL_EXT_texture_compression_s3tc")) GL.ctex |= (1 << ARC_TEXFMT_BC1) | (1 << ARC_TEXFMT_BC3);
    if (gl_has_ext("GL_EXT_texture_compression_rgtc")) GL.ctex |= (1 << ARC_TEXFMT_BC4) | (1 << ARC_TEXFMT_BC5);
    if (gl_has_ext("GL_EXT_texture_compression_bptc")) GL.ctex |= 1 << ARC_TEXFMT_BC7;
    if (gl_has_ext("GL_KHR_texture_compression_astc_ldr")) GL.ctex |= 1 << ARC_TEXFMT_ASTC4;   /* what phones have */
#elif defined(ARC_GLES)
    if (gl_has_ext("WEBGL_compressed_texture_s3tc")) GL.ctex |= (1 << ARC_TEXFMT_BC1) | (1 << ARC_TEXFMT_BC3);
    if (gl_has_ext("EXT_texture_compression_rgtc")) GL.ctex |= (1 << ARC_TEXFMT_BC4) | (1 << ARC_TEXFMT_BC5);
    if (gl_has_ext("EXT_texture_compression_bptc")) GL.ctex |= 1 << ARC_TEXFMT_BC7;
    if (gl_has_ext("WEBGL_compressed_texture_astc")) GL.ctex |= 1 << ARC_TEXFMT_ASTC4;   /* 0.10.22: phones */
#else
    if (gl_has_ext("GL_EXT_texture_compression_s3tc")) GL.ctex |= (1 << ARC_TEXFMT_BC1) | (1 << ARC_TEXFMT_BC3);
    GL.ctex |= (1 << ARC_TEXFMT_BC4) | (1 << ARC_TEXFMT_BC5);
    if (gl_has_ext("GL_ARB_texture_compression_bptc")) GL.ctex |= 1 << ARC_TEXFMT_BC7;
    else { GLint major = 0, minor = 0; glGetIntegerv(GL_MAJOR_VERSION, &major); glGetIntegerv(GL_MINOR_VERSION, &minor); if (major > 4 || (major == 4 && minor >= 2)) GL.ctex |= 1 << ARC_TEXFMT_BC7; }
    if (gl_has_ext("GL_KHR_texture_compression_astc_ldr")) GL.ctex |= 1 << ARC_TEXFMT_ASTC4;
#endif
}
static int gl_compressed_formats(void) { return GL.ctex; }
/* 0.7.2: reversed-Z set-up: float depth everywhere ARC makes depth, and a 0..1 clip range when this GL has one */
static void gl_depth_setup(void) {
    GL.zrev = arc__depth_mode != ARC_DEPTH_STANDARD; GL.clipctl = false; GL.clip01 = false;
    GL.dfmt = GL.zrev ? GL_DEPTH_COMPONENT32F : GL_DEPTH_COMPONENT24; GL.dclear = GL.zrev ? 0.0f : 1.0f;
    GL.zless = GL.zrev ? GL_GREATER : GL_LESS; GL.zgreater = GL.zrev ? GL_LESS : GL_GREATER;
    if (!GL.zrev) return;
    bool forbid = arc_arg_flag("no-clip-control");   /* measure the fallback */
#if defined(ARC_GLES)
    GL.clipctl = !forbid && arc_web_clip_control_init() != 0;
#else
    GLint major = 0, minor = 0; glGetIntegerv(GL_MAJOR_VERSION, &major); glGetIntegerv(GL_MINOR_VERSION, &minor);
    p_glClipControl = (arc_clip_control_fn)arc__gl_get_proc("glClipControl");
    GL.clipctl = !forbid && p_glClipControl && (major > 4 || (major == 4 && minor >= 5) || gl_has_ext("GL_ARB_clip_control"));
#endif
    arc__depth_precise = GL.clipctl;
}
static void gl_mesh_locs(GLuint p) {   /* into GL.locs */
    GL.u_btm = glGetUniformLocation(p, "u_btm");
    GL.u_vp = glGetUniformLocation(p, "u_vp");
    GL.u_flip = glGetUniformLocation(p, "u_flip");
    GL.u_eye = glGetUniformLocation(p, "u_eye");
    GL.u_ld = glGetUniformLocation(p, "u_light_dir");
    GL.u_lc = glGetUniformLocation(p, "u_light_col");
    GL.u_amb = glGetUniformLocation(p, "u_ambient");
    GL.u_fc = glGetUniformLocation(p, "u_fog_col");
    GL.u_fog = glGetUniformLocation(p, "u_fog");
    GL.u_rim = glGetUniformLocation(p, "u_rim");
    GL.u_opaque = glGetUniformLocation(p, "u_opaque");
    GL.u_mflip = glGetUniformLocation(p, "u_mflip");
    GL.u_tex = glGetUniformLocation(p, "u_tex");
    GL.u_bones = glGetUniformLocation(p, "u_bones");
    GL.u_ntex = glGetUniformLocation(p, "u_ntex");
    GL.u_otex = glGetUniformLocation(p, "u_otex");
    GL.u_etex = glGetUniformLocation(p, "u_etex");
    GL.u_m3 = glGetUniformLocation(p, "u_m3");
    GL.u_m4 = glGetUniformLocation(p, "u_m4");
    GL.u_dtex = glGetUniformLocation(p, "u_dtex");
    GL.u_m5 = glGetUniformLocation(p, "u_m5");
    GL.u_rtex = glGetUniformLocation(p, "u_rtex");
    GL.u_clip = glGetUniformLocation(p, "u_clip");
    GL.u_rpar = glGetUniformLocation(p, "u_rpar");
    GL.u_m6 = glGetUniformLocation(p, "u_m6");
    GL.u_layers = glGetUniformLocation(p, "u_layers");
    GL.u_wmask = glGetUniformLocation(p, "u_wmask");
    GL.u_wm0 = glGetUniformLocation(p, "u_wm0");
    GL.u_wm1 = glGetUniformLocation(p, "u_wm1");
    GL.u_cut0 = glGetUniformLocation(p, "u_cut0");
    GL.u_cut1 = glGetUniformLocation(p, "u_cut1");
    GL.u_cut2 = glGetUniformLocation(p, "u_cut2");
    GL.u_cut3 = glGetUniformLocation(p, "u_cut3");
    GL.u_spl = glGetUniformLocation(p, "u_spl");
    GL.u_spl2 = glGetUniformLocation(p, "u_spl2");
    GL.u_ptex = glGetUniformLocation(p, "u_ptex");
    GL.u_paint = glGetUniformLocation(p, "u_paint");
    GL.u_paint3 = glGetUniformLocation(p, "u_paint3");
    GL.u_glow = glGetUniformLocation(p, "u_glow");
    GL.u_pat_fs = glGetUniformLocation(p, "u_pat");
    GL.u_pjm = glGetUniformLocation(p, "u_pjm");
    GL.u_ramt = glGetUniformLocation(p, "u_ramt");
    GL.u_mtex = glGetUniformLocation(p, "u_mtex");
    GL.u_m0 = glGetUniformLocation(p, "u_m0");
    GL.u_m1 = glGetUniformLocation(p, "u_m1");
    GL.u_m2 = glGetUniformLocation(p, "u_m2");
    GL.u_time = glGetUniformLocation(p, "u_time");
    GL.u_sdepth = glGetUniformLocation(p, "u_sdepth");
    GL.u_ivp = glGetUniformLocation(p, "u_ivp");
    GL.u_soft = glGetUniformLocation(p, "u_soft");
    GL.u_lgrid = glGetUniformLocation(p, "u_lgrid");
    GL.u_lg = glGetUniformLocation(p, "u_lg");
    GL.u_ltile = glGetUniformLocation(p, "u_ltile");
    GL.u_emap = glGetUniformLocation(p, "u_emap");
    GL.u_em = glGetUniformLocation(p, "u_em");
    GL.u_nlt = glGetUniformLocation(p, "u_nlt");
    GL.u_lshadow = glGetUniformLocation(p, "u_lshadow");
    GL.u_lsh = glGetUniformLocation(p, "u_lsh"); GL.u_mb = glGetUniformLocation(p, "u_mb");
    GL.u_env_top = glGetUniformLocation(p, "u_env_top");
    GL.u_env_hor = glGetUniformLocation(p, "u_env_hor");
    GL.u_env_bot = glGetUniformLocation(p, "u_env_bot");
    GL.u_cvp = glGetUniformLocation(p, "u_cvp");
    GL.u_cp = glGetUniformLocation(p, "u_cp");
    GL.u_shc = glGetUniformLocation(p, "u_shc");
    GL.u_svp = glGetUniformLocation(p, "u_svp");
    GL.u_sh = glGetUniformLocation(p, "u_sh");
    GL.u_shadow = glGetUniformLocation(p, "u_shadow");
    GL.u_pat_vs = GL.u_pat_fs; GL.u_us = glGetUniformLocation(p, "u_us"); GL.u_hz0 = glGetUniformLocation(p, "u_hz0"); GL.u_wx = glGetUniformLocation(p, "wxs"); GL.u_wds = glGetUniformLocation(p, "wds");
}
static bool gl_init(void) {
    if (!ARC_GL_LOAD()) return false;
    gl_detect_ctex();
    gl_depth_setup();
    if (GL.zrev && !GL.clipctl) g_gl_defs = "#define ARC_ZREV\n#define ARC_ZFIX\n"; else if (GL.zrev) g_gl_defs = "#define ARC_ZREV\n";
    GL.mesh_prog = gl_program(MESH_VS, MESH_FS); GL.line_prog = gl_program(LINE_VS, LINE_FS); GL.quad_prog = gl_program(QUAD_VS, QUAD_FS);
    if (!GL.mesh_prog || !GL.line_prog || !GL.quad_prog) return false;
    gl_mesh_locs(GL.mesh_prog); memcpy(GL.locs0, GL.locs, sizeof GL.locs0);
    {   /* 0.9.6 a 1 x 1 white array bound while no mesh splats (WebGL checks sampler types) */
        static const uint8_t white[4] = { 255, 255, 255, 255 };
        glGenTextures(1, &GL.dummy_arr); glBindTexture(GL_TEXTURE_2D_ARRAY, GL.dummy_arr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 1, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    }
    {   /* 0.9.5 the light textures (integer and float ones: nearest only, read with texelFetch) */
        static uint32_t zt[64 * 4 * ARC__LT_ALLROWS];
        glGenTextures(1, &GL.ltile_tex); glBindTexture(GL_TEXTURE_2D, GL.ltile_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, 64, ARC__LT_ALLROWS, 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT, zt);
    }
    GL.ul_vp = glGetUniformLocation(GL.line_prog, "u_vp"); GL.ul_flip = glGetUniformLocation(GL.line_prog, "u_flip");
    GL.uq_screen = glGetUniformLocation(GL.quad_prog, "u_screen"); GL.uq_tex = glGetUniformLocation(GL.quad_prog, "u_tex"); GL.uq_flip = glGetUniformLocation(GL.quad_prog, "u_flip"); GL.uq_tflip = glGetUniformLocation(GL.quad_prog, "u_tflip"); GL.uq_sdf = glGetUniformLocation(GL.quad_prog, "u_sdf");
    glGenBuffers(1, &GL.inst_vbo);
    /* skinning matrices: one row of 512 bones (3 texels each) per texture row */
    glGenTextures(1, &GL.bone_tex); glBindTexture(GL_TEXTURE_2D, GL.bone_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, ARC__BONES_PER_ROW * 3, ARC__MAX_BONES / ARC__BONES_PER_ROW, 0, GL_RGBA, GL_FLOAT, NULL);
    /* immediate geometry: per-vertex stream + one identity instance */
    static const float ident[40] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0 };
    glGenVertexArrays(1, &GL.imm_vao); glGenBuffers(1, &GL.imm_vbo); glGenBuffers(1, &GL.ident_vbo);
    glBindVertexArray(GL.imm_vao);
    glBindBuffer(GL_ARRAY_BUFFER, GL.imm_vbo); gl_vertex_attribs();
    glBindBuffer(GL_ARRAY_BUFFER, GL.ident_vbo); glBufferData(GL_ARRAY_BUFFER, sizeof ident, ident, GL_STATIC_DRAW);
    for (int a = 6; a <= 15; a++) { glEnableVertexAttribArray((GLuint)a); glVertexAttribDivisor((GLuint)a, 1); }
    gl_instance_attribs(0);
    for (int k = 0; k < 2; k++) {   /* lines, and (0.10.11) thick lines' triangles: position, colour, gain */
        GLuint *vao = k ? &GL.ltri_vao : &GL.line_vao, *vbo = k ? &GL.ltri_vbo : &GL.line_vbo;
        glGenVertexArrays(1, vao); glGenBuffers(1, vbo);
        glBindVertexArray(*vao); glBindBuffer(GL_ARRAY_BUFFER, *vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(arc__line_vertex), (void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, (GLsizei)sizeof(arc__line_vertex), (void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(arc__line_vertex), (void *)16);
    }
    glGenVertexArrays(1, &GL.quad_vao); glGenBuffers(1, &GL.quad_vbo);
    glBindVertexArray(GL.quad_vao); glBindBuffer(GL_ARRAY_BUFFER, GL.quad_vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 20, (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, (void *)8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (void *)16);
    glBindVertexArray(0);
    /* shadows: depth-only program and a 1x1 'fully lit' map bound while shadows are off (WebGL checks sampler types) */
    { const char *d = g_gl_defs; g_gl_defs = ""; GL.shadow_prog = gl_program(MESH_VS, SHADOW_FS); g_gl_defs = d; }   /* shadow maps stay standard */
    if (GL.shadow_prog) {
        GL.us_vp = glGetUniformLocation(GL.shadow_prog, "u_vp"); GL.us_flip = glGetUniformLocation(GL.shadow_prog, "u_flip");
        GL.us_wds = glGetUniformLocation(GL.shadow_prog, "wds"); GL.us_bones = glGetUniformLocation(GL.shadow_prog, "u_bones"); GL.us_tex = glGetUniformLocation(GL.shadow_prog, "u_tex");
    }
    GL.shadow_dummy = gl_depth_tex(1);
    GL.down_prog = gl_program(POST_VS, DOWN_FS); GL.up_prog = gl_program(POST_VS, UP_FS); GL.comp_prog = gl_program(POST_VS, COMP_FS);
    if (GL.down_prog && GL.up_prog && GL.comp_prog) {
        GL.ud_src = glGetUniformLocation(GL.down_prog, "u_src"); GL.ud_texel = glGetUniformLocation(GL.down_prog, "u_texel"); GL.ud_thr = glGetUniformLocation(GL.down_prog, "u_threshold");
        GL.uu_src = glGetUniformLocation(GL.up_prog, "u_src"); GL.uu_down = glGetUniformLocation(GL.up_prog, "u_down"); GL.uu_texel = glGetUniformLocation(GL.up_prog, "u_texel");
        GL.uc_scene = glGetUniformLocation(GL.comp_prog, "u_scene"); GL.uc_bloom = glGetUniformLocation(GL.comp_prog, "u_bloom");
        GL.uc_p0 = glGetUniformLocation(GL.comp_prog, "u_p0"); GL.uc_p1 = glGetUniformLocation(GL.comp_prog, "u_p1");
        GL.uc_p2 = glGetUniformLocation(GL.comp_prog, "u_p2"); GL.uc_tilt = glGetUniformLocation(GL.comp_prog, "u_tilt");
        GL.uc_ao = glGetUniformLocation(GL.comp_prog, "u_ao"); GL.uc_half = glGetUniformLocation(GL.comp_prog, "u_half"); GL.uc_dep = glGetUniformLocation(GL.comp_prog, "u_dep"); GL.uc_ivp = glGetUniformLocation(GL.comp_prog, "u_ivp"); GL.uc_ss = glGetUniformLocation(GL.comp_prog, "u_ss"); GL.uc_lut = glGetUniformLocation(GL.comp_prog, "u_lut");
        GL.uc_p3 = glGetUniformLocation(GL.comp_prog, "u_p3"); GL.uc_p4 = glGetUniformLocation(GL.comp_prog, "u_p4"); GL.uc_res = glGetUniformLocation(GL.comp_prog, "u_res"); GL.uc_nan = glGetUniformLocation(GL.comp_prog, "u_nan");
        GL.ssao_prog = gl_program(POST_VS, SSAO_FS);
        if (GL.ssao_prog) {
            GL.ua_depth = glGetUniformLocation(GL.ssao_prog, "u_depth"); GL.ua_ivp = glGetUniformLocation(GL.ssao_prog, "u_ivp");
            GL.ua_vp = glGetUniformLocation(GL.ssao_prog, "u_vp"); GL.ua_ss = glGetUniformLocation(GL.ssao_prog, "u_ss"); GL.ua_half = glGetUniformLocation(GL.ssao_prog, "u_half");
        }
    }
    GL.taa_prog = gl_program(POST_VS, TAA_FS);   /* 0.10.69 */
    if (GL.taa_prog) { static const char *const UN[8] = { "u_now", "u_past", "u_depth", "ta_p", "ta_r", "ta_m", "ta_k", "u_pgo" }; for (int i = 0; i < 8; i++) GL.ut[i] = glGetUniformLocation(GL.taa_prog, UN[i]); }
    { const char *rn = (const char *)glGetString(GL_RENDERER); snprintf(arc__gpu_name, sizeof arc__gpu_name, "%s", rn ? rn : ""); }
    glGenVertexArrays(1, &GL.post_vao);
    GL.water_prog = gl_program(POST_VS, WATER_FS);   /* 0.10.37 */
    if (GL.water_prog) {
        static const char *UN[20] = { "u_depth", "u_rtex", "u_ntex", "u_ivp", "u_w", "u_eye", "u_ld", "u_lc", "u_amb", "u_fc", "u_fog", "u_et", "u_eh", "u_vs", "u_rp", "u_time", "u_hasd", "u_wo", "u_wmask", "u_wm0" };
        GL.uw_wm1 = glGetUniformLocation(GL.water_prog, "u_wm1"); GL.uw_ft = glGetUniformLocation(GL.water_prog, "u_ftex"); GL.uw_st = glGetUniformLocation(GL.water_prog, "u_stex");
        for (int i = 0; i < 20; i++) GL.uw[i] = glGetUniformLocation(GL.water_prog, UN[i]);
    }
    GL.haze_prog = gl_program(POST_VS, HAZE_FS);   /* 0.10.54 */
    if (GL.haze_prog) { static const char *const UN[14] = { "u_depth", "u_half", "u_shadow", "u_lshadow", "u_ltile", "u_two", "hz", "sh", "shc", "ld", "mlc", "cp", "cvp", "ivp" }; for (int i = 0; i < 14; i++) GL.uz[i] = glGetUniformLocation(GL.haze_prog, UN[i]); }
    GL.sky_prog = gl_program(POST_VS, SKY_FS);
    if (GL.sky_prog) {
        GL.uk_ivp = glGetUniformLocation(GL.sky_prog, "u_ivp"); GL.uk_top = glGetUniformLocation(GL.sky_prog, "u_top");
        GL.uk_hor = glGetUniformLocation(GL.sky_prog, "u_hor"); GL.uk_bot = glGetUniformLocation(GL.sky_prog, "u_bot"); GL.uk_dy = glGetUniformLocation(GL.sky_prog, "dy");
    }
#if defined(ARC_GLES)
    GL.msaa = 0;   /* the web asks the browser for an antialiased canvas instead (plat_web.c) */
    if (GL.zrev) GL.msaa = arc__msaa >= 2 ? (arc__msaa >= 4 ? 4 : 2) : 0;   /* reversed-Z: ARC's own screen (float depth), multisampled here */
#else
    GL.msaa = arc__msaa >= 2 ? (arc__msaa >= 8 ? 8 : arc__msaa >= 4 ? 4 : 2) : 0;
#endif
    return true;
}
static void gl_shutdown(void) {}

static bool gl_mesh_create(uint32_t id, const arc_vertex *v, int vc, const uint32_t *idx, int ic, const uint8_t *skin) {
    gl_mesh *m = &GL.meshes[id];
    glGenVertexArrays(1, &m->vao); glGenBuffers(1, &m->vbo); glGenBuffers(1, &m->ibo);
    glBindVertexArray(m->vao);
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(arc_vertex) * (size_t)vc), v, GL_STATIC_DRAW);
    gl_vertex_attribs();
    if (skin) {
        glGenBuffers(1, &m->sbo); glBindBuffer(GL_ARRAY_BUFFER, m->sbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)vc * 8), skin, GL_STATIC_DRAW);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_FALSE, 8, (void *)0);
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, 8, (void *)4);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(sizeof(uint32_t) * (size_t)ic), idx, GL_STATIC_DRAW);
    /* instance attributes: pointers are set per draw (no base-instance in GL 3.3 / WebGL2) */
    glBindBuffer(GL_ARRAY_BUFFER, GL.inst_vbo);
    for (int a = 6; a <= 15; a++) { glEnableVertexAttribArray((GLuint)a); glVertexAttribDivisor((GLuint)a, 1); }
    glBindVertexArray(0);
    m->icount = ic;
    return true;
}
static void gl_mesh_update(uint32_t id, const arc_vertex *v, int vc) {
    gl_mesh *m = &GL.meshes[id]; if (!m->vbo) return;
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo); glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(sizeof(arc_vertex) * (size_t)vc), v);
}
static void gl_mesh_destroy(uint32_t id) {
    gl_mesh *m = &GL.meshes[id];
    glDeleteVertexArrays(1, &m->vao); glDeleteBuffers(1, &m->vbo); glDeleteBuffers(1, &m->ibo);
    if (m->sbo) glDeleteBuffers(1, &m->sbo);
    memset(m, 0, sizeof *m);
}
static void gl_tex_filter(GLuint tex, int flags) {
    bool smooth = (flags & ARC_TEX_SMOOTH) != 0, mips = (flags & ARC_TEX_MIPMAPS) != 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? (smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR) : (smooth ? GL_LINEAR : GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
}
/* 0.9.6 a texture array (see arc__backend.tex_create_array): the mips ARC made, trilinear, repeating */
static bool gl_tex_create_array(uint32_t id, int w, int h, int n, int levels, const uint8_t *const *mips, const int *mw, const int *mh) {
    (void)w; (void)h;
    GL.tfmt[id] = ARC_TEXFMT_RGBA8; GL.arr[id] = true;
    glGenTextures(1, &GL.tex[id]); glBindTexture(GL_TEXTURE_2D_ARRAY, GL.tex[id]);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, levels - 1);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int k = 0; k < levels; k++) {
        glTexImage3D(GL_TEXTURE_2D_ARRAY, k, GL_RGBA8, mw[k], mh[k], n, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        for (int i = 0; i < n; i++) glTexSubImage3D(GL_TEXTURE_2D_ARRAY, k, 0, 0, i, mw[k], mh[k], 1, GL_RGBA, GL_UNSIGNED_BYTE, mips[i * levels + k]);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return true;
}
static bool gl_tex_create(uint32_t id, int w, int h, const uint8_t *rgba, int flags) {
    GL.tfmt[id] = ARC_TEXFMT_RGBA8; GL.arr[id] = false;
    glGenTextures(1, &GL.tex[id]); gl_tex_filter(GL.tex[id], flags);
    GLint wrap = (flags & ARC_TEX_REPEAT) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (flags & ARC_TEX_MIPMAPS) glGenerateMipmap(GL_TEXTURE_2D);
    return true;
}
/* A render target: colour texture + depth renderbuffer. Like the screen, a target's first row in memory is its
   bottom (so GL breaks ties on pixel edges exactly as it does on the screen, and as raylib does); the quad shader
   flips v when it samples a target (u_tflip), so to the game every texture's v = 0 is its top. */
static bool gl_target_create(uint32_t id, int w, int h, bool smooth) {
    if (!gl_tex_create(id, w, h, NULL, (smooth ? ARC_TEX_SMOOTH : 0) | (arc__textures[id].flags & ARC_TEX_MIPMAPS))) return false;   /* (0.8.7 the reflection: mips) */
    glGenFramebuffers(1, &GL.fbo[id]); glBindFramebuffer(GL_FRAMEBUFFER, GL.fbo[id]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, GL.tex[id], 0);
    glGenRenderbuffers(1, &GL.rbo[id]); glBindRenderbuffer(GL_RENDERBUFFER, GL.rbo[id]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL.dfmt, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, GL.rbo[id]);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (st != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "ARC error render target %dx%d incomplete (0x%x)\n", w, h, st); return false; }
    /* start transparent */
    glBindFramebuffer(GL_FRAMEBUFFER, GL.fbo[id]); glClearColor(0, 0, 0, 0); if (GL.zrev) gl_clear_depth(GL.dclear); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}
/* 0.7.1: blocks uploaded as they are, with their own mip levels */
static bool gl_tex_create_compressed(uint32_t id, int fmt, int w, int h, int levels, const uint8_t *const *data, const size_t *bytes, int flags) {
    GLenum e = fmt == ARC_TEXFMT_BC1 ? 0x83F1 : fmt == ARC_TEXFMT_BC3 ? 0x83F3 : fmt == ARC_TEXFMT_BC4 ? 0x8DBB : fmt == ARC_TEXFMT_BC5 ? 0x8DBD : fmt == ARC_TEXFMT_BC7 ? 0x8E8C : fmt == ARC_TEXFMT_ASTC4 ? 0x93B0 : 0;
    if (!e || !((GL.ctex >> fmt) & 1)) return false;   /* (DXT1 RGBA, DXT5, RGTC1, RGTC2, BPTC unorm, ASTC 4x4 RGBA) */
    while (glGetError() != GL_NO_ERROR) {}
    glGenTextures(1, &GL.tex[id]); gl_tex_filter(GL.tex[id], flags);
    GLint wrap = (flags & ARC_TEX_REPEAT) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);   /* the file's levels are the whole chain we have */
    for (int i = 0, lw = w, lh = h; i < levels; i++, lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1)
        glCompressedTexImage2D(GL_TEXTURE_2D, i, e, lw, lh, 0, (GLsizei)bytes[i], data[i]);
    if (glGetError() != GL_NO_ERROR) { glDeleteTextures(1, &GL.tex[id]); GL.tex[id] = 0; return false; }
    GL.tfmt[id] = (uint8_t)fmt;
    return true;
}
#if defined(__EMSCRIPTEN__)
/* 0.8.6: a texture straight from an image the browser decoded (arc_webload.c), mips made on the GPU as for RGBA8 */
static bool gl_tex_create_web(uint32_t id, int job, int w, int h, int flags) {
    GL.tfmt[id] = ARC_TEXFMT_RGBA8;
    glGenTextures(1, &GL.tex[id]); gl_tex_filter(GL.tex[id], flags);   /* (binds it) */
    GLint wrap = (flags & ARC_TEX_REPEAT) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    if (!arc__web_tex_upload(job, w, h)) { glDeleteTextures(1, &GL.tex[id]); GL.tex[id] = 0; return false; }
    if (flags & ARC_TEX_MIPMAPS) glGenerateMipmap(GL_TEXTURE_2D);
    return true;
}
#endif
static void gl_post_free(void);
static void gl_tex_destroy(uint32_t id) {
    GL.tfmt[id] = ARC_TEXFMT_RGBA8; GL.arr[id] = false;
    for (int i = 1; i <= ARC__PSET_MAX; i++) if (GL.ps_id[i] == id) { gl_pset *keep = PS; PS = &GL.ps[i]; gl_post_free(); PS = keep; GL.ps_id[i] = 0; }
    if (GL.fbo[id]) { glDeleteFramebuffers(1, &GL.fbo[id]); GL.fbo[id] = 0; }
    if (GL.rbo[id]) { glDeleteRenderbuffers(1, &GL.rbo[id]); GL.rbo[id] = 0; }
    if (GL.tex[id]) { glDeleteTextures(1, &GL.tex[id]); GL.tex[id] = 0; }
}
static void gl_tex_set_smooth(uint32_t id, bool smooth) {
    (void)smooth; if (GL.tex[id]) gl_tex_filter(GL.tex[id], arc__textures[id].flags);
}
static void gl_tex_update(uint32_t id, int w, int h, const uint8_t *rgba) {
    glBindTexture(GL_TEXTURE_2D, GL.tex[id]); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (arc__textures[id].flags & ARC_TEX_MIPMAPS) glGenerateMipmap(GL_TEXTURE_2D);
}

static void gl_upload(GLuint vbo, const void *data, size_t bytes) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)bytes, NULL, GL_STREAM_DRAW);    /* orphan */
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, data);
}
static void gl_blend(int mode) {
    switch (mode) {   /* same results as the software renderer */
    case ARC__BLEND_ADD: glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE); break;
    case ARC__BLEND_MULTIPLY: glEnable(GL_BLEND); glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_DST_ALPHA, GL_ZERO); break;
    case ARC__BLEND_NONE: glDisable(GL_BLEND); break;
    default: glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
    }
}
/* ---- 0.10.52 custom shaders: ARC's mesh program again with the game's functions in it, one per shader, made when first
   drawn and again when its file changes; one the driver turns down (it should not happen: ARC checked it) draws plain ---- */
static char *gl_user_source(const char *src, const char *user) {   /* the hooks' marker replaced; free it */
    const char *at = strstr(src, "/*USER*/"); size_t a = at ? (size_t)(at - src) : 0, u = strlen(user), l = strlen(src); char *o = (char *)arc__xalloc(l + u + 1);
    memcpy(o, src, a); memcpy(o + a, user, u); strcpy(o + a + u, src + a); return o;
}
static GLuint gl_user_program(const arc__shader_rec *S, const char *fs, const char *defs) {   /* fs NULL: the shadow maps' (depth only) */
    char *uv = arc__sh_text(S, 0, false), *d = (char *)arc__xalloc(strlen(defs) + 128); const char *was = g_gl_defs;
    sprintf(d, "%s#define ARC_USER 1\n%s%s", defs, S->has_vertex ? "#define ARC_USER_V 1\n" : "", "");
    char *vs = gl_user_source(MESH_VS, uv), *f = NULL, *uf = NULL;
    if (fs) { uf = arc__sh_text(S, 1, false); f = gl_user_source(fs, uf); }
    g_gl_defs = d; GLuint p = gl_program(vs, f ? f : SHADOW_FS); g_gl_defs = was;
    free(uv); free(uf); free(d); free(vs); free(f); return p;
}
static bool gl_user_ready(uint32_t id, const arc__shader_rec *S) {
    if (GL.ush[id].ver == S->ver) return GL.ush[id].prog != 0;
    if (S->has_screen) {   /* 0.10.58: a program of its own; locs: its four textures */
        if (GL.ush[id].prog) glDeleteProgram(GL.ush[id].prog);
        if (GL.ush[id].sprog) glDeleteProgram(GL.ush[id].sprog);
        GL.ush[id].sprog = 0; GL.ush[id].ver = S->ver; char *t = arc__sh_screen_text(S, false); GLuint q = GL.ush[id].prog = gl_program(POST_VS, t); free(t);
        if (!q) { fprintf(stderr, "ARC error shader %s: the graphics driver turned it down (left out)\n", S->name); return false; }
        static const char *const N[4] = { "u_scene", "u_sdepth", "u_dtex", "u_mtex" }; for (int i = 0; i < 4; i++) GL.ush[id].locs[i] = glGetUniformLocation(q, N[i]);
        GL.ush[id].s_us = glGetUniformLocation(q, "u_us"); return true;
    }
    if (GL.ush[id].prog) glDeleteProgram(GL.ush[id].prog);
    if (GL.ush[id].sprog) glDeleteProgram(GL.ush[id].sprog);
    GL.ush[id].sprog = 0; GL.ush[id].ver = S->ver; GL.ush[id].prog = gl_user_program(S, MESH_FS, g_gl_defs);
    if (!GL.ush[id].prog) { fprintf(stderr, "ARC error shader %s: the graphics driver turned it down (drawn plain)\n", S->name); return false; }
    GLint keep[sizeof GL.locs / sizeof GL.locs[0]]; memcpy(keep, GL.locs, sizeof keep);
    gl_mesh_locs(GL.ush[id].prog); memcpy(GL.ush[id].locs, GL.locs, sizeof keep); memcpy(GL.locs, keep, sizeof keep);
    if (S->has_vertex && (GL.ush[id].sprog = gl_user_program(S, NULL, "")) != 0) {
        GLuint q = GL.ush[id].sprog; GL.ush[id].s_vp = glGetUniformLocation(q, "u_vp"); GL.ush[id].s_flip = glGetUniformLocation(q, "u_flip");
        GL.ush[id].s_wds = glGetUniformLocation(q, "wds"); GL.ush[id].s_bones = glGetUniformLocation(q, "u_bones"); GL.ush[id].s_tex = glGetUniformLocation(q, "u_tex"); GL.ush[id].s_us = glGetUniformLocation(q, "u_us");
    }
    return true;
}
static const arc__shad *gl_shad(const arc__frame_data *f, const arc__mesh_batch *mb, const arc__shader_rec **S) {   /* the batch's shader, ready to use, or NULL */
    const arc__shad *sd = mb->shd > 0 && mb->shd <= f->shad_count ? &f->shads[mb->shd - 1] : NULL; *S = sd ? arc__sh_get(sd->shader) : NULL;
    return *S && gl_user_ready(sd->shader, *S) ? sd : NULL;
}
/* a mesh's material: its maps on units 3-5 (white when missing) and factors; NULL = none */
static void gl_material(const arc__mesh_rec *M) {
    static const float zero[4] = { 0, 0, 0, 0 };
    bool on = M && M->has_mat;
    glUniform4fv(GL.u_m0, 1, on ? M->mat : zero); glUniform4fv(GL.u_m1, 1, on ? M->mat + 4 : zero);
    float m2[4] = { on ? M->mat[ARC__MAT_ER] : 0, on ? M->mat[ARC__MAT_EG] : 0, on ? M->mat[ARC__MAT_EB] : 0, on ? 1.0f : 0.0f };
    if (on && M->mat_tex[0] && GL.tfmt[M->mat_tex[0]] == ARC_TEXFMT_BC5) m2[3] = 2.0f;   /* 0.7.1: a BC5 normal map: Z rebuilt */
    glUniform4fv(GL.u_m2, 1, m2);
    bool m2on = M && (M->mat2[ARC__MAT2_DMODE] > 0 || M->mat2[ARC__MAT2_BMODE] > 0);   /* 0.8.4 detail map, hex tiling */
    float m3[4] = { 0, 0, 0, 0 }, m4[4] = { 0, 0, 0, 0 };
    if (m2on) {   /* u_m3: detail mode, scale, strength, rotate; u_m4: base mode, rotate, contrast, detail contrast */
        const float *q = M->mat2;
        m3[0] = q[ARC__MAT2_DMODE]; m3[1] = q[ARC__MAT2_DSCALE]; m3[2] = q[ARC__MAT2_DSTR]; m3[3] = q[ARC__MAT2_DROT];
        m4[0] = q[ARC__MAT2_BMODE]; m4[1] = q[ARC__MAT2_BROT]; m4[2] = q[ARC__MAT2_BCON]; m4[3] = q[ARC__MAT2_DCON];
    }
    uint32_t dt = m2on && M->detail_tex && GL.tex[M->detail_tex] ? M->detail_tex : 0;
    if (!dt) m3[0] = 0;
    uint32_t mt = dt && M->mask_tex && M->mat2[ARC__MAT2_MON] > 0 && GL.tex[M->mask_tex] ? M->mask_tex : 0;
    float m5[4] = { 1, 0, 1, 0 };   /* mask: scale relative to the detail's uv, threshold, softness, on */
    if (mt) { float ms = M->mat2[ARC__MAT2_MSCALE], ds = M->mat2[ARC__MAT2_DSCALE];
        m5[0] = ds > 0 ? (ms > 0 ? ms / ds : 1.0f) : (ms > 0 ? ms : 1.0f); m5[1] = M->mat2[ARC__MAT2_MTHR]; m5[2] = M->mat2[ARC__MAT2_MSOFT]; m5[3] = 1; }
    glUniform4fv(GL.u_m3, 1, m3); glUniform4fv(GL.u_m4, 1, m4); glUniform4fv(GL.u_m5, 1, m5);
    glUniform1f(GL.u_ramt, M ? M->reflect : 0.0f);
    float m6[4] = { M ? M->mat2[ARC__MAT2_BSCALE] : 0, on ? M->mat[ARC__MAT_HDEPTH] : 0, on ? M->mat[ARC__MAT_HSHADOW] : 0, 0 }; glUniform4fv(GL.u_m6, 1, m6);
    {   /* 0.9.6 splat layers (unit 15) */
        bool sp = M && M->layers_tex && GL.tex[M->layers_tex] && GL.arr[M->layers_tex];
        float s1[4] = { 1, 1, 1, 1 }, s2[4] = { 0, 0, 0, 0 };
        if (sp && M->layers_mode == 1) s2[3] = 1;   /* 0.9.9 the colour by layer */
        else if (sp) { for (int i = 0; i < 4; i++) s1[i] = M->mat3[ARC__MAT3_S0 + i]; s2[0] = M->mat3[ARC__MAT3_SHARP]; s2[1] = M->mat3[ARC__MAT3_N]; s2[2] = M->mat3[ARC__MAT3_CLIFFS] > 0 ? 2.0f : 1.0f; }
        glUniform4fv(GL.u_spl, 1, s1); glUniform4fv(GL.u_spl2, 1, s2); glUniform1i(GL.u_layers, 15);
        float c2[4] = { GL.cut2[0], GL.cut2[1], GL.cut2[2], GL.cut_on && M && M->cutaway ? 1.0f : 0.0f }; glUniform4fv(GL.u_cut2, 1, c2);   /* 0.9.9 */
        glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D_ARRAY, sp ? GL.tex[M->layers_tex] : GL.dummy_arr);
    }
    glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, GL.tex[dt ? dt : 1]);
    glActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_2D, GL.tex[mt ? mt : 1]);
    for (int i = 0; i < 3; i++) {
        uint32_t t = on && M->mat_tex[i] && GL.tex[M->mat_tex[i]] ? M->mat_tex[i] : 1;
        glActiveTexture(GL_TEXTURE3 + (GLenum)i); glBindTexture(GL_TEXTURE_2D, GL.tex[t]);
    }
    glActiveTexture(GL_TEXTURE0);
}
static void gl_mesh_uniforms_to(const arc__pass *P, float flip, bool opaque, bool again);
static void gl_mesh_uniforms(const arc__pass *P, float flip, bool opaque) {   /* ARC's own mesh program, set up for a pass */
    GL.ush_now = 0; memcpy(GL.locs, GL.locs0, sizeof GL.locs); glUseProgram(GL.mesh_prog); GL.up = P; GL.uflip = flip; GL.usoft = false;
    gl_mesh_uniforms_to(P, flip, opaque, false);
}
/* on to another mesh program in the middle of a pass (0 = ARC's own): every uniform again */
static void gl_mesh_switch(int id) {
    if (GL.ush_now == id) return;
    GL.ush_now = id; memcpy(GL.locs, id ? GL.ush[id].locs : GL.locs0, sizeof GL.locs); glUseProgram(id ? GL.ush[id].prog : GL.mesh_prog);
    gl_mesh_uniforms_to(GL.up, GL.uflip, true, true);
    if (GL.usoft) { glUniformMatrix4fv(GL.u_ivp, 1, GL_FALSE, GL.up->ivp); glUniform4fv(GL.u_soft, 1, GL.usoft4); glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, GL.soft_tex); glActiveTexture(GL_TEXTURE0); }
}
static void gl_mesh_uniforms_to(const arc__pass *P, float flip, bool opaque, bool again) {   /* again: this pass's light lists are up already */
    glUniformMatrix4fv(GL.u_vp, 1, GL_FALSE, P->view_proj.m); glUniform1f(GL.u_flip, flip);
    float eye[4] = { P->eye.x, P->eye.y, P->eye.z, 0 };
    glUniform4fv(GL.u_eye, 1, eye); glUniform4fv(GL.u_ld, 1, P->light_dir); glUniform4fv(GL.u_lc, 1, P->mlight);
    glUniform4fv(GL.u_amb, 1, P->mamb); glUniform4fv(GL.u_fc, 1, P->fog_col); glUniform4fv(GL.u_fog, 1, P->fog); glUniform4fv(GL.u_rim, 1, P->rim);
    glUniform1f(GL.u_opaque, opaque ? (GL.share ? 2.0f : 1.0f) : 0.0f);
    glUniform1i(GL.u_tex, 0); glUniform1i(GL.u_bones, 1); glUniform1i(GL.u_shadow, 2);
    glUniform1i(GL.u_ntex, 3); glUniform1i(GL.u_otex, 4); glUniform1i(GL.u_etex, 5); glUniform1i(GL.u_dtex, 7); glUniform1i(GL.u_mtex, 8);
    glUniform1f(GL.u_time, P->time); glUniform4fv(GL.u_wds, 2 + (int)P->wds[3], P->wds); glUniform4fv(GL.u_hz0, 1, P->hz); glUniform4fv(GL.u_wx, P->wx[0] + P->wx[1] > 0 ? 2 + 2 * (int)P->wx[3] : 1, P->wx);
    {   /* 0.9.9 world mask (unit 16) and cutaway */
        bool wm = P->wm[7] > 0.5f && P->wmask && GL.tex[P->wmask];
        float w0[4] = { P->wm[0], P->wm[1], P->wm[2], P->wm[3] }, w1[4] = { P->wm[4], P->wm[5], P->wm[6], wm ? 1.0f : 0.0f };
        glUniform4fv(GL.u_wm0, 1, w0); glUniform4fv(GL.u_wm1, 1, w1); glUniform1i(GL.u_wmask, 16);
        glActiveTexture(GL_TEXTURE0 + 16); glBindTexture(GL_TEXTURE_2D, GL.tex[wm ? P->wmask : 1]);
        float c0[4] = { P->cut[0], P->cut[1], P->cut[2], P->cut[3] }, c1[4] = { P->cut[4], P->cut[5], P->cut[6], P->cut[7] }, c2[4] = { P->cut[8], P->cut[9], P->cut[10], 0 };
        glUniform4fv(GL.u_cut0, 1, c0); glUniform4fv(GL.u_cut1, 1, c1); glUniform4fv(GL.u_cut2, 1, c2); glUniform4fv(GL.u_cut3, 1, P->cut + 12);   /* (0.10.27 cap rgb) */
        GL.cut_on = P->cut[8] > 0.5f; memcpy(GL.cut2, c2, sizeof c2);
    }
    {   /* 0.8.7: the clip plane (mirror passes) and the reflection this pass's reflective meshes sample */
        uint32_t rt = P->refl_tex && P->refl[0] > 0 && GL.tex[P->refl_tex] ? P->refl_tex : 0;
        float rp[4] = { rt ? P->refl[0] : 0, P->refl[1], P->refl[2], P->refl[3] };
        glUniform4fv(GL.u_clip, 1, P->clip); glUniform4fv(GL.u_rpar, 1, rp); glUniform1i(GL.u_rtex, 9);
        static const float nopaint[4] = { 0, 0, 0, 0 }; glUniform4fv(GL.u_paint, 1, nopaint); glUniform1i(GL.u_ptex, 10);
        static const float nopat0[16] = { 0 }; glUniform4fv(GL.u_pat_fs, 4, nopat0);   /* 0.10.1 */
        static const float noglow0[12] = { 0 }; glUniform4fv(GL.u_glow, 3, noglow0);   /* 0.10.15 */
        glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_2D, GL.tex[rt ? rt : 1]);
    }
    static const float soft_off[4] = { 1, 1, 0, 0 };
    glUniform4fv(GL.u_soft, 1, soft_off); glUniform1i(GL.u_sdepth, 6);
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, GL.tex[1]);
    {   /* 0.9.5 this pass's light tiles and lists (the light data went up with the frame) */
        bool on = P->nlights > 0 && P->lt_tiles >= 0 && GL.cur_frame && GL.cur_frame->light_tiles;
        glUniform1i(GL.u_nlt, on ? P->nlights : 0); glUniform1i(GL.u_lgrid, 11); glUniform1i(GL.u_ltile, 12); glUniform1i(GL.u_emap, 13);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D, GL.ltile_tex);
        if (on && !again) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, ARC__LT_ROWS, ARC__LT_TILES / 4, 1, GL_RGBA_INTEGER, GL_UNSIGNED_INT, GL.cur_frame->light_tiles + P->lt_tiles);
        if (on && !again && P->lt_idx_count) {
            static uint32_t wide[256 * ARC__LT_ROWS]; const uint8_t *src = GL.cur_frame->light_index + P->lt_idx; int n = P->lt_idx_count;
            for (int i = 0; i < n; i++) wide[i] = src[i];
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 64, (n + 255) / 256, GL_RGBA_INTEGER, GL_UNSIGNED_INT, wide);
        }
        glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, GL.tex[P->emap ? P->emap : 1]); glUniform4fv(GL.u_em, 5, P->em);   /* 0.10.45 */
        glActiveTexture(GL_TEXTURE11); glBindTexture(GL_TEXTURE_2D, GL.tex[P->lgrid ? P->lgrid : 1]); glUniform4fv(GL.u_lg, 4, P->lg);   /* 0.10.46 */
        bool lsh = on && P->lsh_n > 0 && P->mb_count && GL.lsh_ok;   /* light shadows drawn for this pass */
        glUniform1i(GL.u_lsh, lsh ? P->lsh_n : 0); glUniform1i(GL.u_lshadow, 14); glUniform1f(GL.u_mb, P->taa_bias);
        glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, lsh ? GL.lsh_tex : GL.shadow_dummy);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glActiveTexture(GL_TEXTURE0);
    }
    glUniform4fv(GL.u_env_top, 1, P->menv); glUniform4fv(GL.u_env_hor, 1, P->menv + 4); glUniform4fv(GL.u_env_bot, 1, P->menv + 8);
    gl_material(NULL);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, GL.bone_tex);
    int atlas = P->shadow_n > 1 ? P->shadow_res * 2 : P->shadow_res;
    bool sh = P->shadow[0] > 0 && GL.shadow_tex && GL.shadow_res == atlas;
    float shp[4] = { sh ? P->shadow[0] : 0, P->shadow[1], P->shadow[2], P->shadow[3] };
    glUniformMatrix4fv(GL.u_svp, 1, GL_FALSE, P->shadow_vp); glUniform4fv(GL.u_sh, 1, shp);
    float shc[4] = { (float)(P->shadow_n > 0 ? P->shadow_n : 1), P->shadow_soft, P->shadow_n > 1 ? 0.5f : 1.0f, 0 };
    glUniformMatrix4fv(GL.u_cvp, 3, GL_FALSE, P->shadow_cvp); glUniform4fv(GL.u_cp, 3, P->shadow_cp); glUniform4fv(GL.u_shc, 1, shc);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, sh ? GL.shadow_tex : GL.shadow_dummy);
    glActiveTexture(GL_TEXTURE0);
}
/* 0.10.52 the depth program for a batch in a shadow map: a shader with a vertex() has its own */
static void gl_shadow_use(const arc__frame_data *f, const arc__pass *P, const arc__mesh_batch *mb, const float *vp, uint32_t *now) {
    const arc__shader_rec *S; const arc__shad *sd = mb && mb->shd ? gl_shad(f, mb, &S) : NULL; uint32_t id = sd && GL.ush[sd->shader].sprog ? sd->shader : 0;
    if (id != *now) { *now = id; glUseProgram(id ? GL.ush[id].sprog : GL.shadow_prog);
        if (id) { glUniform4fv(GL.ush[id].s_wds, 2 + (int)P->wds[3], P->wds); glUniform1f(GL.ush[id].s_flip, 1.0f); glUniform1i(GL.ush[id].s_tex, 0); glUniform1i(GL.ush[id].s_bones, 1); glUniformMatrix4fv(GL.ush[id].s_vp, 1, GL_FALSE, vp); } }
    if (id) { float us[44]; arc__sh_uniforms(S, sd->args, P, true, us); glUniform4fv(GL.ush[id].s_us, 11, us); }
}
/* the light's view of the pass's solid meshes into the shadow map (both faces; cut-out alpha respected) */
static void gl_shadow_pass(const arc__frame_data *f, const arc__pass *P) {
    if (!GL.shadow_prog) return;
    int atlas = P->shadow_n > 1 ? P->shadow_res * 2 : P->shadow_res;   /* cascades: a 2x2 atlas */
    if (GL.shadow_res != atlas) {
        if (GL.shadow_tex) { glDeleteTextures(1, &GL.shadow_tex); glDeleteFramebuffers(1, &GL.shadow_fbo); }
        GL.shadow_tex = gl_depth_tex(atlas); GL.shadow_res = atlas;
        glGenFramebuffers(1, &GL.shadow_fbo); glBindFramebuffer(GL_FRAMEBUFFER, GL.shadow_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, GL.shadow_tex, 0);
        GLenum none = GL_NONE; glDrawBuffers(1, &none);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "ARC log shadow map not available here\n"); GL.shadow_res = -1; }
    }
    if (GL.shadow_res != atlas) return;
    glBindFramebuffer(GL_FRAMEBUFFER, GL.shadow_fbo);
    glViewport(0, 0, atlas, atlas);
    if (GL.zrev) { gl_clip01(false); gl_clear_depth(1.0f); }   /* shadow maps stay standard (-1..1, LESS, cleared to 1) */
    glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(GL.shadow_prog);
    glUniform4fv(GL.us_wds, 2 + (int)P->wds[3], P->wds);
    glUniform1f(GL.us_flip, 1.0f); glUniform1i(GL.us_tex, 0); glUniform1i(GL.us_bones, 1);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, GL.bone_tex); glActiveTexture(GL_TEXTURE0);
    for (int ci = 0; ci < (P->shadow_n > 1 ? P->shadow_n : 1); ci++) {
    if (P->shadow_n > 1) glViewport((GLint)(P->shadow_cp[ci * 4 + 2] * (float)atlas + 0.5f), (GLint)(P->shadow_cp[ci * 4 + 3] * (float)atlas + 0.5f), P->shadow_res, P->shadow_res);
    const float *svp = P->shadow_n > 1 ? P->shadow_cvp + ci * 16 : P->shadow_vp; uint32_t now = 0;
    glUniformMatrix4fv(GL.us_vp, 1, GL_FALSE, svp);
    for (int b = arc__shadow_first(P, ci); b < arc__shadow_end(P, ci); b++) {
        const arc__mesh_batch sb = arc__shadow_batch(f, P, b), *mb = &sb;   /* 0.10.68 */ gl_mesh *m = &GL.meshes[mb->mesh];
        const arc__mesh_rec *M = &arc__meshes[mb->mesh];
        if (!m->vao || M->no_shadow || mb->blend || mb->depth) continue;
        uint32_t tex = M->texture && GL.tex[M->texture] && !M->layers_tex ? M->texture : 1;   /* (0.9.6 a splat map is no cut-out) */
        glBindTexture(GL_TEXTURE_2D, GL.tex[tex]);
        glBindVertexArray(m->vao);
        if (!gl_batch_insts(mb)) continue;
        gl_shadow_use(f, P, mb, svp, &now);
        if (!m->sbo) { glVertexAttrib4f(4, 0, 0, 0, 0); glVertexAttrib4f(5, 1, 0, 0, 0); }
        glDrawElementsInstanced(GL_TRIANGLES, m->icount, GL_UNSIGNED_INT, 0, mb->count);
    }
    gl_shadow_use(f, P, NULL, svp, &now);
    }
    glEnable(GL_CULL_FACE);
    if (GL.zrev) { gl_clip01(true); gl_clear_depth(GL.dclear); }
}
/* 0.9.5 light shadows: the pass's solid meshes from each shadowed light's faces into the atlas (see arc__pass.lsh_n) */
static void gl_lshadow_pass(const arc__frame_data *f, const arc__pass *P) {
    GL.lsh_ok = false;
    if (!GL.shadow_prog) return;
    int r = f->lsh_res;
    if (GL.lsh_res != r) {
        if (GL.lsh_tex) { glDeleteTextures(1, &GL.lsh_tex); glDeleteFramebuffers(1, &GL.lsh_fbo); GL.lsh_tex = 0; }
        GLint mx = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mx); GL.lsh_res = r;
        if (mx < r * 6) { fprintf(stderr, "ARC log light shadows: %d x %d is past this GPU's %d (arc_set_light_shadow_resolution lower)\n", r * 6, r * 4, mx); GL.lsh_res = -r; return; }
        GL.lsh_tex = gl_depth_tex2(r * 6, r * 4);
        glGenFramebuffers(1, &GL.lsh_fbo); glBindFramebuffer(GL_FRAMEBUFFER, GL.lsh_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, GL.lsh_tex, 0);
        GLenum none = GL_NONE; glDrawBuffers(1, &none);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "ARC log light shadows not available here\n"); GL.lsh_res = -r; }
    }
    if (GL.lsh_res != r) return;
    glBindFramebuffer(GL_FRAMEBUFFER, GL.lsh_fbo);
    glViewport(0, 0, r * 6, r * 4);
    if (GL.zrev) { gl_clip01(false); gl_clear_depth(1.0f); }   /* standard depth, as the sun's shadow map */
    glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(GL.shadow_prog);
    glUniform4fv(GL.us_wds, 2 + (int)P->wds[3], P->wds);
    glUniform1f(GL.us_flip, 1.0f); glUniform1i(GL.us_tex, 0); glUniform1i(GL.us_bones, 1);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, GL.bone_tex); glActiveTexture(GL_TEXTURE0);
    for (int sl = 0; sl < P->lsh_n; sl++) for (int fi = 0; fi < f->lsh_faces[sl]; fi++) {
        glViewport(fi * r, sl * r, r, r);
        const float *svp = f->lsh_vp + (sl * 6 + fi) * 16; uint32_t now = 0;
        glUniformMatrix4fv(GL.us_vp, 1, GL_FALSE, svp);
        for (int b = arc__shadow_first(P, 3 + sl * 6 + fi); b < arc__shadow_end(P, 3 + sl * 6 + fi); b++) {
            const arc__mesh_batch sb = arc__shadow_batch(f, P, b), *mb = &sb;   /* 0.10.68 */ gl_mesh *m = &GL.meshes[mb->mesh];
            const arc__mesh_rec *M = &arc__meshes[mb->mesh];
            if (!m->vao || M->no_shadow || mb->blend || mb->depth) continue;
            uint32_t tex = M->texture && GL.tex[M->texture] && !M->layers_tex ? M->texture : 1;   /* (0.9.6 a splat map is no cut-out) */
            glBindTexture(GL_TEXTURE_2D, GL.tex[tex]);
            glBindVertexArray(m->vao);
            if (!gl_batch_insts(mb)) continue;
            gl_shadow_use(f, P, mb, svp, &now);
            if (!m->sbo) { glVertexAttrib4f(4, 0, 0, 0, 0); glVertexAttrib4f(5, 1, 0, 0, 0); }
            glDrawElementsInstanced(GL_TRIANGLES, m->icount, GL_UNSIGNED_INT, 0, mb->count);
        }
        gl_shadow_use(f, P, NULL, svp, &now);
    }
    glEnable(GL_CULL_FACE);
    if (GL.zrev) { gl_clip01(true); gl_clear_depth(GL.dclear); }
    GL.lsh_ok = true;
}
/* ---- post-processing buffers ---- */
static GLuint gl_color_tex(int w, int h, GLenum fmt) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    if (fmt == GL_RGBA16F) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
    else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
static GLuint gl_fbo_for(GLuint tex) {
    GLuint fb; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    return fb;
}
static void gl_us_free(void) { for (int i = 0; i < 2; i++) if (PS->us_fbo[i]) { glDeleteFramebuffers(1, &PS->us_fbo[i]); glDeleteTextures(1, &PS->us_tex[i]); PS->us_fbo[i] = PS->us_tex[i] = 0; } PS->us_w = PS->us_h = 0; }
static void gl_past_free(void) { for (int i = 0; i < 2; i++) if (PS->past_fbo[i]) { glDeleteFramebuffers(1, &PS->past_fbo[i]); glDeleteTextures(1, &PS->past_tex[i]); glDeleteTextures(1, &PS->past_go[i]); PS->past_fbo[i] = PS->past_tex[i] = 0; } PS->past_w = PS->past_h = 0; }
static void gl_post_free(void) {
    gl_us_free(); gl_past_free();
    if (PS->scene_fbo) { glDeleteFramebuffers(1, &PS->scene_fbo); glDeleteTextures(1, &PS->scene_tex); glDeleteTextures(1, &PS->scene_depth); }
    if (PS->aoh_fbo) { glDeleteFramebuffers(1, &PS->aoh_fbo); glDeleteTextures(1, &PS->aoh_tex); PS->aoh_fbo = 0; PS->aoh_w = PS->aoh_h = 0; }
    if (PS->ao_fbo) { glDeleteFramebuffers(1, &PS->ao_fbo); glDeleteTextures(1, &PS->ao_tex); PS->ao_fbo = 0; }
    if (PS->scene_ms_fbo) { glDeleteFramebuffers(1, &PS->scene_ms_fbo); glDeleteRenderbuffers(1, &PS->scene_ms_color); glDeleteRenderbuffers(1, &PS->scene_ms_depth); }
    for (int l = 0; l < ARC__BLOOM_LEVELS; l++) if (PS->bl_fbo[l]) {
        glDeleteFramebuffers(1, &PS->bl_fbo[l]); glDeleteTextures(1, &PS->bl_tex[l]); glDeleteFramebuffers(1, &PS->bu_fbo[l]); glDeleteTextures(1, &PS->bu_tex[l]); PS->bl_fbo[l] = 0;
    }
    for (int l = 0; l < ARC__TILT_LEVELS; l++) if (PS->tl_fbo[l]) {
        glDeleteFramebuffers(1, &PS->tl_fbo[l]); glDeleteTextures(1, &PS->tl_tex[l]); glDeleteFramebuffers(1, &PS->tu_fbo[l]); glDeleteTextures(1, &PS->tu_tex[l]); PS->tl_fbo[l] = 0;
    }
    PS->scene_fbo = PS->scene_ms_fbo = 0; PS->scene_w = PS->scene_h = 0;
}
static bool gl_post_make(int w, int h, GLenum fmt, int samples) {
    gl_post_free();
    PS->scene_tex = gl_color_tex(w, h, fmt); PS->scene_fbo = gl_fbo_for(PS->scene_tex);
    glGenTextures(1, &PS->scene_depth); glBindTexture(GL_TEXTURE_2D, PS->scene_depth);   /* a texture: ssao reads it */
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)GL.dfmt, w, h, 0, GL_DEPTH_COMPONENT, GL.zrev ? GL_FLOAT : GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, PS->scene_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, PS->scene_depth, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { glBindFramebuffer(GL_FRAMEBUFFER, 0); gl_post_free(); return false; }
    if (samples >= 2) {   /* draw multisampled, resolve into scene_tex */
        glGenFramebuffers(1, &PS->scene_ms_fbo); glBindFramebuffer(GL_FRAMEBUFFER, PS->scene_ms_fbo);
        glGenRenderbuffers(1, &PS->scene_ms_color); glBindRenderbuffer(GL_RENDERBUFFER, PS->scene_ms_color);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, fmt == GL_RGBA16F ? GL_RGBA16F : GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, PS->scene_ms_color);
        glGenRenderbuffers(1, &PS->scene_ms_depth); glBindRenderbuffer(GL_RENDERBUFFER, PS->scene_ms_depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL.dfmt, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, PS->scene_ms_depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glDeleteFramebuffers(1, &PS->scene_ms_fbo); glDeleteRenderbuffers(1, &PS->scene_ms_color); glDeleteRenderbuffers(1, &PS->scene_ms_depth); PS->scene_ms_fbo = 0;
        }
    }
    for (int l = 0; l < ARC__BLOOM_LEVELS; l++) {
        int lw = w >> (l + 1), lh = h >> (l + 1); if (lw < 1) lw = 1; if (lh < 1) lh = 1;
        PS->bl_w[l] = lw; PS->bl_h[l] = lh;
        PS->bl_tex[l] = gl_color_tex(lw, lh, fmt); PS->bl_fbo[l] = gl_fbo_for(PS->bl_tex[l]);
        PS->bu_tex[l] = gl_color_tex(lw, lh, fmt); PS->bu_fbo[l] = gl_fbo_for(PS->bu_tex[l]);
        if (l < ARC__TILT_LEVELS) {
            PS->tl_tex[l] = gl_color_tex(lw, lh, fmt); PS->tl_fbo[l] = gl_fbo_for(PS->tl_tex[l]);
            PS->tu_tex[l] = gl_color_tex(lw, lh, fmt); PS->tu_fbo[l] = gl_fbo_for(PS->tu_tex[l]);
        }
    }
    PS->ao_tex = gl_color_tex(w, h, fmt); PS->ao_fbo = gl_fbo_for(PS->ao_tex);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    PS->scene_w = w; PS->scene_h = h; PS->scene_fmt = fmt; PS->scene_samples = samples;
    return true;
}
/* the HDR scene buffer for this frame (created or resized on demand); 0 if post-processing can't run here */
static GLuint gl_scene_fbo_s(int w, int h, int samples, bool plain) {
    if (!GL.comp_prog) return 0;
    if (PS->scene_w != w || PS->scene_h != h || PS->scene_samples != samples || PS->scene_plain != plain || !PS->scene_fbo) {
        PS->scene_plain = plain; if ((plain || !gl_post_make(w, h, GL_RGBA16F, samples)) && !gl_post_make(w, h, GL_RGBA8, samples)) return 0;   /* RGBA8: no HDR, still post */
    }
    return PS->scene_ms_fbo ? PS->scene_ms_fbo : PS->scene_fbo;
}
static GLuint gl_scene_fbo(const arc__frame_data *f) { return gl_scene_fbo_s(f->scene_w, f->scene_h, arc__msaa >= 2 && !f->scene_scaled ? (arc__msaa >= 8 ? 8 : arc__msaa >= 4 ? 4 : 2) : 0, f->scene_plain); }
/* 0.8.2: the post buffers of render target id (a free set if make); targets are not multisampled, nor is their post */
static gl_pset *gl_pset_for(uint32_t id, bool make) {
    for (int i = 1; i <= ARC__PSET_MAX; i++) if (GL.ps_id[i] == id) return &GL.ps[i];
    if (make) for (int i = 1; i <= ARC__PSET_MAX; i++) if (!GL.ps_id[i]) { GL.ps_id[i] = id; return &GL.ps[i]; }
    return NULL;
}
static void gl_fullscreen(void) { glBindVertexArray(GL.post_vao); glDrawArrays(GL_TRIANGLES, 0, 3); }
/* a blur chain (as the soft renderer's soft_chain) */
static void gl_chain(const GLuint *dfbo, const GLuint *dtex, const GLuint *ufbo, const GLuint *utex, int levels, float threshold, float r, int w, int h) {
    glUseProgram(GL.down_prog); glUniform1i(GL.ud_src, 0);
    for (int l = 0; l < levels; l++) {
        int sw = l ? PS->bl_w[l - 1] : w, sh = l ? PS->bl_h[l - 1] : h;
        glBindFramebuffer(GL_FRAMEBUFFER, dfbo[l]); glViewport(0, 0, PS->bl_w[l], PS->bl_h[l]);
        glBindTexture(GL_TEXTURE_2D, l ? dtex[l - 1] : PS->col);
        glUniform2f(GL.ud_texel, 1.0f / (float)sw, 1.0f / (float)sh); glUniform1f(GL.ud_thr, l ? -1.0f : threshold);
        gl_fullscreen();
    }
    glUseProgram(GL.up_prog); glUniform1i(GL.uu_src, 0); glUniform1i(GL.uu_down, 1);
    for (int l = levels - 1; l >= 0; l--) {
        glBindFramebuffer(GL_FRAMEBUFFER, ufbo[l]); glViewport(0, 0, PS->bl_w[l], PS->bl_h[l]);
        if (l == levels - 1) {   /* the smallest level is copied as it is (the down shader with no offset) */
            glUseProgram(GL.down_prog); glUniform1i(GL.ud_src, 0); glUniform2f(GL.ud_texel, 0, 0); glUniform1f(GL.ud_thr, -1.0f);
            glBindTexture(GL_TEXTURE_2D, dtex[l]);
            gl_fullscreen();
            glUseProgram(GL.up_prog);
            continue;
        }
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, dtex[l]); glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, utex[l + 1]);
        glUniform2f(GL.uu_texel, r / (float)PS->bl_w[l + 1], r / (float)PS->bl_h[l + 1]);
        gl_fullscreen();
    }
}
/* the 2D of a surface's passes, up to pass `last`, on top of what its post effects made (target 0: the screen) */
static void gl_draw_2d(const arc__frame_data *f, const arc__pass *P, int pw, int ph, float flip);
static void gl_post_2d(const arc__frame_data *f, uint32_t target, int last, GLuint fbo, int w, int h) {
    for (int k = 0; k <= last; k++) {
        const arc__pass *q = &f->passes[k];
        if (q->target != target || (target && q->post[ARC__POST_ON] <= 0) || (!target && f->targets_only) || !q->b2_count) continue;
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h);
        gl_draw_2d(f, q, w, h, 1.0f);
    }
}
/* 0.10.58 one of the game's full-screen shaders: from picture src into fbo */
static void gl_user_screen(uint32_t id, const arc__pass *P, GLuint src, GLuint fbo, int w, int h) {
    const arc__shader_rec *S = arc__sh_get(id); float us[64]; arc__sh_screen_uniforms(S, P, true, w, h, us); GLuint q = GL.ush[id].prog;
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); glUseProgram(q); glUniform4fv(GL.ush[id].s_us, 16, us);
    const GLint *u = GL.ush[id].locs; for (int i = 0; i < 4; i++) glUniform1i(u[i], i);
    for (int i = 0; i < ARC__SH_TEXTURES; i++) { uint32_t t = S->tex[i] && GL.tex[S->tex[i]] && !GL.arr[S->tex[i]] ? S->tex[i] : 1; glActiveTexture((GLenum)(GL_TEXTURE2 + i)); glBindTexture(GL_TEXTURE_2D, GL.tex[t]); }
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, PS->scene_depth); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, src);
    gl_fullscreen(); glDepthMask(GL_TRUE);
}
/* post effects from the scene buffer onto `screen`, then the game's full-screen shaders and the 2D of the passes up to `last` */
/* 0.10.69 the scene joined with the picture so far (arc_taa.c); false: this frame's stays as it is */
static bool gl_taa(const arc__pass *P, int w, int h) {
    if (!GL.taa_prog) return false;
    bool fresh = P->taa[2] >= 1;
    if (PS->past_w != w || PS->past_h != h) { gl_past_free(); for (int i = 0; i < 2; i++) { PS->past_tex[i] = gl_color_tex(w, h, PS->scene_fmt); PS->past_go[i] = gl_color_tex(w, h, GL_RGBA8); PS->past_fbo[i] = gl_fbo_for(PS->past_tex[i]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, PS->past_go[i], 0); const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 }; glDrawBuffers(2, both); } PS->past_w = w; PS->past_h = h; fresh = true; }
    int to = PS->past_at ^= 1; float p[4] = { P->taa[0], P->taa[1], fresh ? 1.0f : P->taa[2], 0 }, r[4] = { (float)w, (float)h, 1.0f / (float)w, 1.0f / (float)h };
    glBindFramebuffer(GL_FRAMEBUFFER, PS->past_fbo[to]); glViewport(0, 0, w, h); glUseProgram(GL.taa_prog); for (int i = 0; i < 3; i++) glUniform1i(GL.ut[i], i);
    glUniform4fv(GL.ut[3], 1, p); glUniform4fv(GL.ut[4], 1, r); glUniformMatrix4fv(GL.ut[5], 1, GL_FALSE, P->taa_m); glUniform4fv(GL.ut[6], 36, P->taa_k);
    glUniform1i(GL.ut[7], 3); glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, PS->past_go[to ^ 1]);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, PS->scene_depth); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, PS->past_tex[to ^ 1]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, PS->scene_tex);
    gl_fullscreen(); PS->col = PS->past_tex[to]; return true;
}
static void gl_post(const arc__frame_data *f, int last, const float *post, const arc__pass *P, GLuint screen, int w, int h, int sw, int sh) {   /* drawn at sw x sh, shown at w x h (0.11.3) */
    uint32_t ids[ARC_POST_SHADERS]; bool dep = false; int nu = arc__sh_screens(post, ids, &dep), nk = 0;   /* 0.10.58 */
    for (int i = 0; i < nu; i++) if (GL.ush[ids[i]].prog) ids[nk++] = ids[i];
    nu = P ? nk : 0;
    if (nu && (PS->us_w != w || PS->us_h != h)) { gl_us_free(); for (int i = 0; i < 2; i++) { PS->us_tex[i] = gl_color_tex(w, h, GL_RGBA8); PS->us_fbo[i] = gl_fbo_for(PS->us_tex[i]); } PS->us_w = w; PS->us_h = h; }
    GLuint goal = screen; if (nu) screen = PS->us_fbo[0]; else dep = false;
    bool ssao = post[ARC__POST_SSAO] > 0 && GL.ssao_prog && P;
    bool taa = post[ARC__POST_TAA] > 0 && P && P->taa[3] > 0; PS->col = PS->scene_tex;   /* 0.10.69 */
    if (PS->scene_ms_fbo) {   /* resolve the multisampled scene (and its depth for ssao: sample 0's) */
        glBindFramebuffer(GL_READ_FRAMEBUFFER, PS->scene_ms_fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, PS->scene_fbo);
        glBlitFramebuffer(0, 0, sw, sh, 0, 0, sw, sh, GL_COLOR_BUFFER_BIT | (ssao || dep || taa ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);
    }
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_FALSE);
    glActiveTexture(GL_TEXTURE0);
    if (taa) taa = gl_taa(P, sw, sh);
    bool bloom = post[ARC__POST_BLOOM] > 0, tilt = post[ARC__POST_TILT] > 0;
    if (bloom) gl_chain(PS->bl_fbo, PS->bl_tex, PS->bu_fbo, PS->bu_tex, ARC__BLOOM_LEVELS, post[ARC__POST_THRESHOLD], post[ARC__POST_RADIUS], sw, sh);
    if (tilt) gl_chain(PS->tl_fbo, PS->tl_tex, PS->tu_fbo, PS->tu_tex, ARC__TILT_LEVELS, -1.0f, 1.0f, sw, sh);
    bool half_ = ssao && post[ARC__POST_SSAO_HALF] > 0 && PS->scene_fmt == GL_RGBA16F; float ss[4] = { 0 };   /* 0.11.5 (needs room for a distance) */
    if (ssao) {
        const float *vp = P->view_proj.m; int aw = half_ ? (sw + 1) / 2 : sw, ah = half_ ? (sh + 1) / 2 : sh;
        if (half_ && (PS->aoh_w != aw || PS->aoh_h != ah)) {
            if (PS->aoh_fbo) { glDeleteFramebuffers(1, &PS->aoh_fbo); glDeleteTextures(1, &PS->aoh_tex); }
            PS->aoh_tex = gl_color_tex(aw, ah, GL_RGBA16F); PS->aoh_fbo = gl_fbo_for(PS->aoh_tex); PS->aoh_w = aw; PS->aoh_h = ah;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, half_ ? PS->aoh_fbo : PS->ao_fbo); glViewport(0, 0, aw, ah);
        glUseProgram(GL.ssao_prog); glUniform1i(GL.ua_depth, 0);
        glUniformMatrix4fv(GL.ua_ivp, 1, GL_FALSE, P->ivp); glUniformMatrix4fv(GL.ua_vp, 1, GL_FALSE, vp);
        ss[0] = (float)sw; ss[1] = (float)sh; ss[2] = post[ARC__POST_SSAO_RADIUS]; ss[3] = fabsf(vp[3]) + fabsf(vp[7]) + fabsf(vp[11]) > 1e-6f ? 1.0f : 0.0f; glUniform4fv(GL.ua_ss, 1, ss); glUniform1f(GL.ua_half, half_ ? 1.0f : 0.0f);
        glBindTexture(GL_TEXTURE_2D, PS->scene_depth);
        gl_fullscreen();
    }
    uint32_t lut = post[ARC__POST_LUT] > 0 ? (uint32_t)post[ARC__POST_LUT] : 0; if (lut && (!arc__textures[lut].used || !GL.tex[lut])) lut = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, screen); glViewport(0, 0, w, h);
    glUseProgram(GL.comp_prog); glUniform1i(GL.uc_scene, 0); glUniform1i(GL.uc_bloom, 1); glUniform1i(GL.uc_ao, 3); glUniform1i(GL.uc_lut, 4);
    float p0[4] = { bloom ? post[ARC__POST_BLOOM] / ARC__BLOOM_LEVELS : 0, post[ARC__POST_EXPOSURE], post[ARC__POST_TONEMAP] + 2.0f * post[ARC__POST_LINEAR], post[ARC__POST_DESAT] };
    float p1[4] = { post[ARC__POST_CONTRAST], post[ARC__POST_VIGNETTE], (float)w / (float)h, fmaxf(2.0f, roundf((float)h / 270.0f)) * (float)sh / (float)h };
    float p3[4] = { ssao ? post[ARC__POST_SSAO] + 2.0f * post[ARC__POST_SSAO_AMB] : 0, post[ARC__POST_FXAA] > 0 ? 1.0f : taa && P->taa[2] < 1 ? -post[ARC__POST_TAA_SHARP] : 0, post[ARC__POST_CRT], post[ARC__POST_PIXELATE] * (float)sh / (float)h };
    float p4[4] = { post[ARC__POST_ABERRATION], post[ARC__POST_SCANLINES], lut ? post[ARC__POST_LUT_STRENGTH] : 0, post[ARC__POST_LUT_N] };
    float res[4] = { (float)sw, (float)sh, 1.0f / (float)sw, 1.0f / (float)sh };
    glUniform4fv(GL.uc_p3, 1, p3); glUniform4fv(GL.uc_p4, 1, p4); glUniform4fv(GL.uc_res, 1, res); glUniform1f(GL.uc_nan, arc__post_nan ? 1.0f : 0.0f);
    glUniform1i(GL.uc_dep, 5); glUniform1f(GL.uc_half, half_ ? 1.0f : 0.0f);
    if (half_) { glUniformMatrix4fv(GL.uc_ivp, 1, GL_FALSE, P->ivp); glUniform4fv(GL.uc_ss, 1, ss); }
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, half_ ? PS->scene_depth : PS->col);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, half_ ? PS->aoh_tex : ssao ? PS->ao_tex : PS->col);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, lut ? GL.tex[lut] : PS->col);
    float p2[4] = { tilt ? post[ARC__POST_TILT] : 0, post[ARC__POST_TILT_FOCUS], post[ARC__POST_TILT_WIDTH], 1.0f / ARC__TILT_LEVELS };
    glUniform4fv(GL.uc_p0, 1, p0); glUniform4fv(GL.uc_p1, 1, p1); glUniform4fv(GL.uc_p2, 1, p2); glUniform1i(GL.uc_tilt, 2);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, tilt ? PS->tu_tex[0] : PS->col);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, bloom ? PS->bu_tex[0] : PS->col); glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, PS->col);
    gl_fullscreen();
    glDepthMask(GL_TRUE);
    uint32_t target = f->passes[last].target; bool over = nu && post[ARC__POST_SH2D] > 0;   /* 0.10.58 */
    if (over) gl_post_2d(f, target, last, screen, w, h);
    for (int i = 0; i < nu; i++) gl_user_screen(ids[i], P, PS->us_tex[i & 1], i == nu - 1 ? goal : PS->us_fbo[(i + 1) & 1], w, h);
    if (!over) gl_post_2d(f, target, last, goal, w, h);
}
/* each batch sets its own blend, depth compare and write, and the opaque flag (0.6.3); left as the solid
   defaults afterwards (no blend, LESS, depth writes on) */
static void gl_draw_batches(const arc__frame_data *f, int first, int count, GLenum front, GLenum back_front) {
    int state = -1; const arc__mesh_rec *pM = NULL; const arc__mesh_batch *pmb = NULL;   /* 0.11.9 the batch whose material is set (NULL: none, or in another program) */
    for (int b = first; b < first + count; b++) {
        const arc__mesh_batch *mb = &f->mesh_batches[b]; gl_mesh *m = &GL.meshes[mb->mesh];
        if (!m->vao || !mb->vis) continue;
        const arc__mesh_rec *M = &arc__meshes[mb->mesh];
        uint32_t tex = M->texture && GL.tex[M->texture] ? M->texture : 1;   /* 1 = white */
        const arc__shader_rec *S; const arc__shad *sd = gl_shad(f, mb, &S);   /* 0.10.52 */
        if (GL.ush_now != (sd ? (int)sd->shader : 0)) { gl_mesh_switch(sd ? (int)sd->shader : 0); state = -1; pM = NULL; }
        bool same = pM && arc__same_look(M, mb, pM, pmb); if (same) arc__mat_same++; else { gl_material(M); arc__mat_sent++; }
        if (sd) {
            float us[44]; arc__sh_uniforms(S, sd->args, GL.up, true, us); glUniform4fv(GL.u_us, 11, us);
            for (int i = 0; i < ARC__SH_TEXTURES; i++) { uint32_t t = S->tex[i] && GL.tex[S->tex[i]] && !GL.arr[S->tex[i]] ? S->tex[i] : 1; glActiveTexture(GL_TEXTURE7 + (GLenum)i); glBindTexture(GL_TEXTURE_2D, GL.tex[t]); }
            glActiveTexture(GL_TEXTURE0);
        }
        glBindTexture(GL_TEXTURE_2D, GL.tex[tex]); glUniform1f(GL.u_mflip, arc__textures[tex].target ? 1.0f : 0.0f);
        if (!same) {   /* 0.8.8 the batch's paint scheme */
            uint32_t pt = mb->paint_tex && GL.tex[mb->paint_tex] ? mb->paint_tex : 0; float pp[4]; arc__unpack_rgb(mb->tint2, pp); pp[3] = pt ? 1.0f : 0.0f;
            glUniform4fv(GL.u_paint, 1, pp);
            float p3[4]; arc__unpack_rgb(mb->tint3 & 0xFFFFFF, p3); p3[3] = pt && (mb->tint3 >> 24) ? 1.0f : 0.0f; glUniform4fv(GL.u_paint3, 1, p3);
            static const float nopat[16] = { 0 };   /* 0.10.1 the batch's paint pattern */
            const arc__pattern *pa = mb->pat > 0 && mb->pat <= f->pat_count ? &f->pats[mb->pat - 1] : NULL;
            glUniform4fv(GL.u_pat_fs, 4, pa ? &pa->p[0][0] : nopat);
            if (pa) glUniform4fv(GL.u_pjm, 32, pa->jm);
            if (pt) { glActiveTexture(GL_TEXTURE10); glBindTexture(GL_TEXTURE_2D, GL.tex[pt]); glActiveTexture(GL_TEXTURE0); }
            /* 0.10.15 the batch's glow scheme: the mask goes on the emissive map's unit (5), which gl_material binds again for the next batch */
            const arc__glow *gw = mb->glow > 0 && mb->glow <= f->glow_count && GL.tex[f->glows[mb->glow - 1].tex] ? &f->glows[mb->glow - 1] : NULL;
            float gu[12] = { 0 };
            if (gw) { memcpy(gu, gw->c, sizeof gu); gu[3] = 1; glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, GL.tex[gw->tex]); glActiveTexture(GL_TEXTURE0); }
            glUniform4fv(GL.u_glow, 3, gu);
        }
        pM = sd ? NULL : M; pmb = mb;   /* (a custom shader's own textures go where the detail map's are) */
        bool wrap = M->mat2[ARC__MAT2_BMODE] > 0.5f && tex != 1 && !(arc__textures[tex].flags & ARC_TEX_REPEAT);   /* 0.8.8: hex / world colour repeats */
        if (wrap) { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT); }
        if (state != (mb->blend << 4 | mb->depth)) {
            state = mb->blend << 4 | mb->depth;
            if (mb->blend == ARC__MB_ADD) { glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE); }
            else if (mb->blend == ARC__MB_ALPHA) { glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
            else glDisable(GL_BLEND);
            glUniform1f(GL.u_opaque, mb->blend == ARC__MB_OPAQUE ? (GL.share ? 2.0f : 1.0f) : 0.0f);
            int zf = mb->depth & ARC__Z_FUNC;
            glDepthFunc(zf == ARC__Z_ALWAYS ? GL_ALWAYS : zf == ARC__Z_GREATER ? GL.zgreater : GL.zless);   /* (reversed-Z: swapped) */
            glDepthMask((mb->depth & ARC__Z_NOWRITE) ? GL_FALSE : GL_TRUE);
        }
        glBindVertexArray(m->vao);
        bool have = gl_batch_insts(mb);
        if (!m->sbo) { glVertexAttrib4f(4, 0, 0, 0, 0); glVertexAttrib4f(5, 1, 0, 0, 0); }
        glFrontFace(mb->flip == 1 ? back_front : front);
        if (M->double_sided || (GL.cut_on && M->cutaway) || mb->flip == 2) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);   /* (0.9.9 cut meshes show their backs: the cap; 0.10.30 flip 2: mixed windings) */
        if (mb->ibuf) { float bt[4]; arc__unpack_rgb(mb->btint, bt); bt[0] -= 1.0f; bt[1] -= 1.0f; bt[2] -= 1.0f; bt[3] = 0; glUniform4fv(GL.u_btm, 1, bt); }
        if (have) glDrawElementsInstanced(GL_TRIANGLES, m->icount, GL_UNSIGNED_INT, 0, mb->vis);
        if (mb->ibuf) { static const float z4[4] = { 0, 0, 0, 0 }; glUniform4fv(GL.u_btm, 1, z4); }
        if (wrap) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, GL.tex[tex]); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    }
    gl_mesh_switch(0);
    glFrontFace(front); glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND); glDepthFunc(GL.zless); glDepthMask(GL_TRUE);
    static const float nopaint[4] = { 0, 0, 0, 0 }; glUniform4fv(GL.u_paint, 1, nopaint);
    static const float nopat1[16] = { 0 }; glUniform4fv(GL.u_pat_fs, 4, nopat1);   /* 0.10.1 */
    static const float noglow[12] = { 0 }; glUniform4fv(GL.u_glow, 3, noglow);   /* 0.10.15 */
}
/* the multisampled screen: drawn into, then resolved into the window at the end of the frame */
static GLuint gl_screen_fbo(int w, int h) {
    if (!GL.msaa && !GL.zrev) return 0;   /* reversed-Z: always ARC's own screen (float depth; the window's is 24-bit) */
    if (GL.ms_fbo && GL.ms_w == w && GL.ms_h == h) return GL.ms_fbo;
    if (GL.ms_fbo) { glDeleteFramebuffers(1, &GL.ms_fbo); glDeleteRenderbuffers(1, &GL.ms_color); glDeleteRenderbuffers(1, &GL.ms_depth); GL.ms_fbo = 0; }
    glGenFramebuffers(1, &GL.ms_fbo); glBindFramebuffer(GL_FRAMEBUFFER, GL.ms_fbo);
    glGenRenderbuffers(1, &GL.ms_color); glBindRenderbuffer(GL_RENDERBUFFER, GL.ms_color);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, GL.msaa, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, GL.ms_color);
    glGenRenderbuffers(1, &GL.ms_depth); glBindRenderbuffer(GL_RENDERBUFFER, GL.ms_depth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, GL.msaa, GL.dfmt, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, GL.ms_depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0); glDeleteFramebuffers(1, &GL.ms_fbo); glDeleteRenderbuffers(1, &GL.ms_color); glDeleteRenderbuffers(1, &GL.ms_depth);
        GL.ms_fbo = 0;
        if (GL.msaa) { fprintf(stderr, "ARC log multisampling (%dx) is not available here: drawing without it\n", GL.msaa); GL.msaa = 0; if (GL.zrev) return gl_screen_fbo(w, h); }
        return 0;
    }
    GL.ms_w = w; GL.ms_h = h;
    return GL.ms_fbo;
}

/* 0.7 soft particles: copy the depth drawn so far (the bound framebuffer's) into a texture the mesh shader reads.
   A blit needs the same depth format on both sides: the framebuffers ARC makes are DEPTH_COMPONENT24; the window's
   is asked for. Returns false (particles stay hard) if it can't be done here. */
static bool gl_soft_alloc(int pw, int ph, GLenum fmt) {
    if (GL.soft_fbo && GL.soft_w == pw && GL.soft_h == ph && GL.soft_fmt == fmt) return true;
    if (GL.soft_fbo) { glDeleteFramebuffers(1, &GL.soft_fbo); glDeleteTextures(1, &GL.soft_tex); GL.soft_fbo = 0; }
    bool ds = fmt == GL_DEPTH24_STENCIL8 || fmt == GL_DEPTH32F_STENCIL8;
    GLenum type = fmt == GL_DEPTH24_STENCIL8 ? GL_UNSIGNED_INT_24_8 : fmt == GL_DEPTH32F_STENCIL8 ? GL_FLOAT_32_UNSIGNED_INT_24_8_REV
                : fmt == GL_DEPTH_COMPONENT32F ? GL_FLOAT : fmt == GL_DEPTH_COMPONENT16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
    glGenTextures(1, &GL.soft_tex); glBindTexture(GL_TEXTURE_2D, GL.soft_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, pw, ph, 0, ds ? GL_DEPTH_STENCIL : GL_DEPTH_COMPONENT, type, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &GL.soft_fbo); glBindFramebuffer(GL_FRAMEBUFFER, GL.soft_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, ds ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, GL.soft_tex, 0);
    { GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE); }
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    GL.soft_w = pw; GL.soft_h = ph; GL.soft_fmt = fmt;
    if (!ok) { glDeleteFramebuffers(1, &GL.soft_fbo); glDeleteTextures(1, &GL.soft_tex); GL.soft_fbo = 0; }
    return ok;
}
static bool gl_soft_blit(GLuint from, int pw, int ph, GLenum fmt) {
    while (glGetError() != GL_NO_ERROR) {}
    if (!gl_soft_alloc(pw, ph, fmt)) { glBindFramebuffer(GL_FRAMEBUFFER, from); return false; }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, from); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GL.soft_fbo);
    glBlitFramebuffer(0, 0, pw, ph, 0, 0, pw, ph, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, from);
    return glGetError() == GL_NO_ERROR;
}
/* 0.7 soft particles: copy the depth drawn so far (the bound framebuffer's) into a texture the mesh shader reads.
   A blit needs the same depth format on both sides: the framebuffers ARC makes are DEPTH_COMPONENT24; for the
   window's own the formats are tried in turn once and the one that works is kept. false: particles stay hard */
static bool gl_depth_copy(int pw, int ph) {   /* (0.10.37 split out: water reads it too) */
    static const GLenum FMTS[5] = { GL_DEPTH_COMPONENT24, GL_DEPTH24_STENCIL8, GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT32F, GL_DEPTH32F_STENCIL8 };
    GLint cur = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &cur);
    bool ok = false;
    if (cur != 0) ok = gl_soft_blit((GLuint)cur, pw, ph, GL.dfmt);
    else if (GL.soft_win > 0) ok = gl_soft_blit(0, pw, ph, FMTS[GL.soft_win - 1]);
    else if (GL.soft_win == 0) {
        for (int i = 0; i < 5 && !ok; i++) if ((ok = gl_soft_blit(0, pw, ph, FMTS[i]))) GL.soft_win = i + 1;
        if (!ok) { GL.soft_win = -1; fprintf(stderr, "ARC log soft particles: the window's depth can't be copied here: drawn hard (post-processing on makes them work)\n"); }
    }
    while (glGetError() != GL_NO_ERROR) {}
    return ok;
}
static bool gl_soft_depth(const arc__pass *P, int pw, int ph) {
    if (GL.u_soft < 0 || !gl_depth_copy(pw, ph)) return false;
    float sw[4] = { (float)pw, (float)ph, 1, 0 };
    GL.usoft = true; memcpy(GL.usoft4, sw, sizeof sw);   /* (0.10.52 for gl_mesh_switch) */
    glUniform4fv(GL.u_soft, 1, sw); glUniformMatrix4fv(GL.u_ivp, 1, GL_FALSE, P->ivp);
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, GL.soft_tex); glActiveTexture(GL_TEXTURE0);
    return true;
}
/* 0.10.37 arc_draw_water: a full-screen pass over what is drawn so far, premultiplied, no depth test or write */
static void gl_water(const arc__pass *P, int pw, int ph, float flip) {
    if (!GL.water_prog) return;
    bool hasd = gl_depth_copy(pw, ph);
    glUseProgram(GL.water_prog);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    uint32_t rt = P->refl_tex && GL.tex[P->refl_tex] ? P->refl_tex : 0;
    float eye[4] = { P->eye.x, P->eye.y, P->eye.z, 0 }, vs[4] = { (float)pw, (float)ph, flip, P->zrev ? 1.0f : 0.0f };
    glUniform1i(GL.uw[0], 6); glUniform1i(GL.uw[1], 9); glUniform1i(GL.uw[2], 7);
    glUniformMatrix4fv(GL.uw[3], 1, GL_FALSE, P->ivp); 
    glUniform4fv(GL.uw[5], 1, eye); glUniform4fv(GL.uw[6], 1, P->light_dir); glUniform4fv(GL.uw[7], 1, P->light_col);
    glUniform4fv(GL.uw[8], 1, P->ambient); glUniform4fv(GL.uw[9], 1, P->fog_col); glUniform4fv(GL.uw[10], 1, P->fog);
    glUniform4fv(GL.uw[11], 1, P->env); glUniform4fv(GL.uw[12], 1, P->env + 4); glUniform4fv(GL.uw[13], 1, vs);
    glUniform1f(GL.uw[15], P->time); glUniform1f(GL.uw[16], hasd ? 1.0f : 0.0f);
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, hasd ? GL.soft_tex : GL.tex[1]);
    glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_2D, GL.tex[rt ? rt : 1]);
    bool wm = P->wm[7] > 0.5f && P->wmask && GL.tex[P->wmask];
    glUniform1i(GL.uw[18], 16); glUniform1i(GL.uw_ft, 3); glUniform1i(GL.uw_st, 4); glUniform4fv(GL.uw[19], 1, P->wm);
    glActiveTexture(GL_TEXTURE0 + 16); glBindTexture(GL_TEXTURE_2D, GL.tex[wm ? P->wmask : 1]);
    for (int si = 0; si < P->water; si++) {   /* 0.10.40 */
        const arc__water_surf *ws = &P->wsurf[si]; bool nm = ws->w[24] > 0 && ws->nmap && GL.tex[ws->nmap];
        float w[ARC__WATER_N], wo[24]; int no = arc__water_covers(P, si, wo);
        memcpy(w, ws->w, sizeof w); w[24] = nm ? 1.0f : 0.0f; w[25] = rt ? w[25] : 0.0f;
        uint32_t ft = ws->fmap && GL.tex[ws->fmap] ? ws->fmap : 0, st = ws->shore && GL.tex[ws->shore] ? ws->shore : 0; if (!ft) w[52] = 0; if (!st) w[55] = 0;
        float rp[4] = { rt ? 1.0f : 0.0f, (float)no, 1.0f / (float)pw, 1.0f / (float)ph }, w1[4] = { P->wm[4], P->wm[5], P->wm[6], wm && w[26] > 0 ? 1.0f : 0.0f };
        glUniform4fv(GL.uw[4], ARC__WATER_N / 4, w); glUniform4fv(GL.uw[14], 1, rp); glUniform4fv(GL.uw[17], 6, wo); glUniform4fv(GL.uw_wm1, 1, w1);
        glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, GL.tex[nm ? ws->nmap : 1]);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, GL.tex[ft ? ft : 1]); glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, GL.tex[st ? st : 1]);
        glActiveTexture(GL_TEXTURE0);
        gl_fullscreen();
    }
    glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL.zless); glEnable(GL_CULL_FACE); glDisable(GL_BLEND);
}
/* 0.10.54 the haze over what is drawn so far: the march into a half-size picture, then joined over the pass (premultiplied) */
static void gl_haze(const arc__pass *P, int pw, int ph, float flip) {
    if (!GL.haze_prog) return;
    if (!gl_depth_copy(pw, ph)) { static bool said; if (!said) { said = true; fprintf(stderr, "ARC log haze: the window's depth can't be copied here: no haze (post-processing on makes it work)\n"); } return; }
    GLint cur = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &cur); int hw = (pw + 1) / 2, hh = (ph + 1) / 2;
    if (GL.hz_w != hw || GL.hz_h != hh) {
        if (GL.hz_tex) { glDeleteTextures(1, &GL.hz_tex); glDeleteFramebuffers(1, &GL.hz_fbo); }
        glActiveTexture(GL_TEXTURE0);
        for (int k = 0; k < 2; k++) {   /* half floats where they can be drawn into, else 8 bits */
            GL.hz_tex = gl_color_tex(hw, hh, k ? GL_RGBA8 : GL_RGBA16F); GL.hz_fbo = gl_fbo_for(GL.hz_tex);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) break;
            if (!k) { glDeleteTextures(1, &GL.hz_tex); glDeleteFramebuffers(1, &GL.hz_fbo); }
        }
        GL.hz_w = hw; GL.hz_h = hh;
    }
    int atlas = P->shadow_n > 1 ? P->shadow_res * 2 : P->shadow_res; bool sh = P->shadow[0] > 0 && GL.shadow_tex && GL.shadow_res == atlas;
    bool on = P->nlights > 0 && P->lt_tiles >= 0 && GL.cur_frame && GL.cur_frame->light_tiles, lsh = on && P->lsh_n > 0 && P->mb_count && GL.lsh_ok;
    float h[32], shp[4] = { sh ? P->shadow[0] : 0, P->shadow[1], P->shadow[2], P->shadow[3] }, shc[4] = { (float)(P->shadow_n > 0 ? P->shadow_n : 1), 0, P->shadow_n > 1 ? 0.5f : 1.0f, 0 };
    memcpy(h, P->hz, sizeof P->hz); h[24] = (float)pw; h[25] = (float)ph; h[26] = (float)hw; h[27] = (float)hh; h[28] = flip; h[29] = P->zrev ? 1.0f : 0.0f; h[30] = lsh ? (float)P->lsh_n : 0; h[31] = on ? 1.0f : 0.0f;
    glUseProgram(GL.haze_prog); for (int i = 0; i < 5; i++) { static const GLint U[5] = { 6, 7, 2, 14, 12 }; glUniform1i(GL.uz[i], U[i]); }
    glUniform1f(GL.uz[5], 0); glUniform4fv(GL.uz[6], 8, h); glUniform4fv(GL.uz[7], 1, shp); glUniform4fv(GL.uz[8], 1, shc); glUniform4fv(GL.uz[9], 1, P->light_dir); glUniform4fv(GL.uz[10], 1, P->mlight);
    glUniform4fv(GL.uz[11], 3, P->shadow_cp); glUniformMatrix4fv(GL.uz[12], 3, GL_FALSE, P->shadow_cvp); glUniformMatrix4fv(GL.uz[13], 1, GL_FALSE, P->ivp);
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, GL.soft_tex); glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, GL.tex[1]);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, sh ? GL.shadow_tex : GL.shadow_dummy); glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D, GL.ltile_tex);
    glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, lsh ? GL.lsh_tex : GL.shadow_dummy);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, GL.hz_fbo); glViewport(0, 0, hw, hh); gl_fullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)cur); glViewport(0, 0, pw, ph);
    glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, GL.hz_tex); glUniform1f(GL.uz[5], 1);
    glEnable(GL_BLEND); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL.share ? GL_ZERO : GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   /* (share: the ambient share fades with what it belongs to) */
    gl_fullscreen();
    glBindTexture(GL_TEXTURE_2D, GL.tex[1]); glActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL.zless); glEnable(GL_CULL_FACE); glDisable(GL_BLEND);
}
/* 0.8.2: after a target's last pass of the frame with its own post: post from its scene buffer into the target (ssao
   with the last of its passes that drew 3D), then the 2D of all its passes on top (as soft_target_post) */
static void gl_target_post(const arc__frame_data *f, int pi) {
    const arc__pass *P = &f->passes[pi]; uint32_t id = P->target;
    for (int k = pi + 1; k < f->pass_count; k++) if (f->passes[k].target == id && f->passes[k].post[ARC__POST_ON] > 0) return;
    const arc__pass *src = P;
    for (int k = pi; k >= 0; k--) { const arc__pass *q = &f->passes[k]; if (q->target == id && q->post[ARC__POST_ON] > 0 && (q->mb_count || q->imm_count)) { src = q; break; } }
    gl_pset *ps = gl_pset_for(id, false); if (!ps) return;
    PS = ps; gl_post(f, pi, P->post, src, GL.fbo[id], P->width, P->height, P->width, P->height); PS = &GL.ps[0];
}
/* 0.10.69 the card's time for a frame, asked for a few frames later so nothing waits for it */
static void gl_time(bool begin) {
#if !defined(ARC_GLES)
    if (!p_glGenQueries || (!arc__gpu_timing && begin)) return;
    int i = GL.tq_at & 3;
    if (begin) {
        if (!GL.tq[0]) glGenQueries(4, GL.tq);
        if (GL.tq_on[i]) { GLuint ready = 0; glGetQueryObjectuiv(GL.tq[i], GL_QUERY_RESULT_AVAILABLE, &ready); if (!ready) return; GLuint64 ns = 0; glGetQueryObjectui64v(GL.tq[i], GL_QUERY_RESULT, &ns); arc__gpu_ms = (float)((double)ns * 1e-6); GL.tq_on[i] = false; }
        glBeginQuery(GL_TIME_ELAPSED, GL.tq[i]); GL.tq_open = true;
    } else if (GL.tq_open) { glEndQuery(GL_TIME_ELAPSED); GL.tq_open = false; GL.tq_on[i] = true; GL.tq_at++; }
#else
    (void)begin;
#endif
}
static void gl_render(const arc__frame_data *f) {
    gl_time(true);
    GL.w = f->width; GL.h = f->height; GL.cur_frame = f; arc__mat_sent = arc__mat_same = 0;
    for (uint32_t i = 1; i < ARC__MAX_SHADERS; i++) { const arc__shader_rec *S = arc__sh_get(i); if (S && GL.ush[i].ver != S->ver) gl_user_ready(i, S); }   /* 0.10.52 new and changed shaders now, not when first drawn */
    if (f->light_count && f->lights) {   /* 0.9.5 the frame's lights: 4 texels each (the floats' bits), 16 lights a row */
        glBindTexture(GL_TEXTURE_2D, GL.ltile_tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, ARC__LT_ROWS + 1, 64, (f->light_count + 15) / 16, GL_RGBA_INTEGER, GL_UNSIGNED_INT, f->lights);
    }
    /* upload every stream once; passes draw ranges of them */
    if (f->instance_count) gl_upload(GL.inst_vbo, f->instances, sizeof(arc__instance) * (size_t)f->instance_count);
    if (f->imm_count) gl_upload(GL.imm_vbo, f->imm, sizeof(arc_vertex) * (size_t)f->imm_count);
    if (f->line_vertex_count) gl_upload(GL.line_vbo, f->lines, sizeof(arc__line_vertex) * (size_t)f->line_vertex_count);
    if (f->ltri_vertex_count) gl_upload(GL.ltri_vbo, f->ltris, sizeof(arc__line_vertex) * (size_t)f->ltri_vertex_count);
    if (f->vert2d_count) gl_upload(GL.quad_vbo, f->verts2d, sizeof(arc__vert2d) * (size_t)f->vert2d_count);
    if (f->bone_count) {
        int rows = (f->bone_count + ARC__BONES_PER_ROW - 1) / ARC__BONES_PER_ROW;
        glBindTexture(GL_TEXTURE_2D, GL.bone_tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ARC__BONES_PER_ROW * 3, rows, GL_RGBA, GL_FLOAT, f->bones);
    }
    GLuint screen = gl_screen_fbo(f->width, f->height); bool screen_drawn = false;
    const float *post = NULL; const arc__pass *post_pass = NULL; GLuint scene = 0; int post_last = 0;
    for (int pi = 0; pi < f->pass_count; pi++) {
        const arc__pass *P = &f->passes[pi];
        bool tgt = P->target != 0 && GL.fbo[P->target];
        if ((P->target && !tgt) || (f->targets_only && !tgt) || (f->screen_only && P->target)) continue;
        int pw = tgt ? P->width : f->width, ph = tgt ? P->height : f->height;
        float flip = 1.0f;
        GLenum front = P->mirror ? GL_CW : GL_CCW, back_front = P->mirror ? GL_CCW : GL_CW;   /* (0.8.7 mirror passes wind the other way) */
        if (P->shadow[0] > 0 && P->shadow_res > 0 && P->mb_count) gl_shadow_pass(f, P);
        GL.lsh_ok = false; if (P->lsh_n > 0 && P->mb_count) gl_lshadow_pass(f, P);
        bool to_scene = !tgt && P->post[ARC__POST_ON] > 0 && (scene || (scene = gl_scene_fbo(f)) != 0);
        if (to_scene) { pw = f->scene_w; ph = f->scene_h; post_last = pi; post = P->post; if (!post_pass || P->mb_count || P->imm_count) post_pass = P; }
        GLuint tscene = 0;   /* 0.8.2: a target with its own post draws its 3D into its own scene buffer */
        if (tgt && P->post[ARC__POST_ON] > 0) {
            gl_pset *ps = gl_pset_for(P->target, true);
            if (ps) { PS = ps; tscene = gl_scene_fbo_s(pw, ph, 0, false); PS = &GL.ps[0]; }
        }
        GL.share = (to_scene || tscene) && P->post[ARC__POST_SSAO] > 0 && P->post[ARC__POST_SSAO_AMB] > 0;
        glBindFramebuffer(GL_FRAMEBUFFER, tscene ? tscene : tgt ? GL.fbo[P->target] : to_scene ? scene : screen);
        if (!tgt) screen_drawn = true;
        if (GL.zrev) { gl_clip01(true); gl_clear_depth(GL.dclear); }
        glViewport(0, 0, pw, ph);
        glDisable(GL_SCISSOR_TEST);
        if (P->clear) {
            glClearColor(P->clear_col[0], P->clear_col[1], P->clear_col[2], P->clear_col[3]);
            glDepthMask(GL_TRUE); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            if ((!P->target || P->mirror || P->vport) && P->sky[3] > 0 && GL.sky_prog) {   /* (0.10.2 viewports too) */
                glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
                glUseProgram(GL.sky_prog); glUniformMatrix4fv(GL.uk_ivp, 1, GL_FALSE, P->sky_ivp);
                float tw[4] = { P->sky[0], P->sky[1], P->sky[2], 1 + P->day[ARC__DAY_N * 4] }; if (tw[3] > 1) glUniform4fv(GL.uk_dy, ARC__DAY_N, P->day);
                glUniform4fv(GL.uk_top, 1, tw); glUniform4fv(GL.uk_hor, 1, P->sky + 4); glUniform4fv(GL.uk_bot, 1, P->sky + 8);
                gl_fullscreen();
            }
        }
        glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL.zless);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(front);
        glDisable(GL_BLEND);
        if (P->mb_count) { gl_mesh_uniforms(P, flip, true); gl_draw_batches(f, P->mb_first, P->mb_count, front, back_front); }
        if (P->imm_count) {                     /* immediate triangles: identity instance, double-sided */
            gl_mesh_uniforms(P, flip, true);
            glDisable(GL_CULL_FACE);
            glBindTexture(GL_TEXTURE_2D, GL.tex[1]); glUniform1f(GL.u_mflip, 0);
            glBindVertexArray(GL.imm_vao);
            glVertexAttrib4f(4, 0, 0, 0, 0); glVertexAttrib4f(5, 1, 0, 0, 0);
            glDrawArraysInstanced(GL_TRIANGLES, P->imm_first, P->imm_count, 1);
            glEnable(GL_CULL_FACE);
        }
        if (P->line_count) {
            glUseProgram(GL.line_prog); glUniformMatrix4fv(GL.ul_vp, 1, GL_FALSE, P->view_proj.m); glUniform1f(GL.ul_flip, flip);
            glBindVertexArray(GL.line_vao);
            glDrawArrays(GL_LINES, P->line_first, P->line_count);
        }
        if (P->ltri_count) {                    /* 0.10.11 thick lines: blended, depth tested, no depth write, both faces */
            glUseProgram(GL.line_prog); glUniformMatrix4fv(GL.ul_vp, 1, GL_FALSE, P->view_proj.m); glUniform1f(GL.ul_flip, flip);
            glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL.zless); glDisable(GL_CULL_FACE);
            glBindVertexArray(GL.ltri_vao);
            glDrawArrays(GL_TRIANGLES, P->ltri_first, P->ltri_count);
            glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_CULL_FACE);
        }
        if (P->water) gl_water(P, pw, ph, flip);   /* 0.10.37 */
        if (P->haze) gl_haze(P, pw, ph, flip);     /* 0.10.54 */
        if (P->tb_count) {                      /* see-through and additive meshes, already sorted back to front */
            gl_mesh_uniforms(P, flip, false);
            if (P->soft) gl_soft_depth(P, pw, ph);
            gl_draw_batches(f, P->mb_first + P->mb_count, P->tb_count, front, back_front);
        }
        if (tscene) { gl_target_post(f, pi); continue; }
        if (P->mirror && tgt) { glBindTexture(GL_TEXTURE_2D, GL.tex[P->target]); glGenerateMipmap(GL_TEXTURE_2D); continue; }   /* 0.8.7: mips to blur it by */
        if (P->b2_count && !to_scene) gl_draw_2d(f, P, pw, ph, flip);
    }
    if (post) gl_post(f, post_last, post, post_pass, screen, f->width, f->height, f->scene_w, f->scene_h);   /* post-process the screen's 3D, then draw the screen's 2D on top */
    if (screen && screen_drawn) {               /* resolve the multisampled screen into the window */
#if defined(ARC_GLES)
        if (GL.msaa) {   /* WebGL2 resolves only into the same format: RGBA8 first, then into the canvas */
            if (!GL.rs_fbo || GL.rs_w != f->width || GL.rs_h != f->height) {
                if (GL.rs_fbo) { glDeleteFramebuffers(1, &GL.rs_fbo); glDeleteRenderbuffers(1, &GL.rs_color); }
                glGenFramebuffers(1, &GL.rs_fbo); glBindFramebuffer(GL_FRAMEBUFFER, GL.rs_fbo);
                glGenRenderbuffers(1, &GL.rs_color); glBindRenderbuffer(GL_RENDERBUFFER, GL.rs_color);
                glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, f->width, f->height);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, GL.rs_color);
                GL.rs_w = f->width; GL.rs_h = f->height;
            }
            glBindFramebuffer(GL_READ_FRAMEBUFFER, screen); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GL.rs_fbo);
            glBlitFramebuffer(0, 0, f->width, f->height, 0, 0, f->width, f->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            screen = GL.rs_fbo;
        }
#endif
        glBindFramebuffer(GL_READ_FRAMEBUFFER, screen); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, f->width, f->height, 0, 0, f->width, f->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindVertexArray(0); gl_time(false);
}
static void gl_draw_2d(const arc__frame_data *f, const arc__pass *P, int pw, int ph, float flip) {
        {
            glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
            glUseProgram(GL.quad_prog); glUniform2f(GL.uq_screen, (float)pw, (float)ph); glUniform1i(GL.uq_tex, 0); glUniform1f(GL.uq_flip, flip);
            glActiveTexture(GL_TEXTURE0);
            glBindVertexArray(GL.quad_vao);
            for (int b = P->b2_first; b < P->b2_first + P->b2_count; b++) {
                const arc__batch2d *bt = &f->batches2d[b];
                if (bt->clip) {
                    int x0 = arc_clampi(bt->cx, 0, pw), y0 = arc_clampi(bt->cy, 0, ph);
                    int x1 = arc_clampi(bt->cx + bt->cw, 0, pw), y1 = arc_clampi(bt->cy + bt->ch, 0, ph);
                    if (x1 <= x0 || y1 <= y0) continue;
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(x0, ph - y1, x1 - x0, y1 - y0);   /* GL scissor is bottom-up */
                } else glDisable(GL_SCISSOR_TEST);
                gl_blend(bt->blend);
                glBindTexture(GL_TEXTURE_2D, GL.tex[bt->texture]);
                glUniform1f(GL.uq_tflip, arc__textures[bt->texture].target ? 1.0f : 0.0f); glUniform1f(GL.uq_sdf, bt->sdf);
                glDrawArrays(GL_TRIANGLES, bt->first, bt->count);
            }
            glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); glDepthMask(GL_TRUE);
        }
}
static bool gl_read(uint8_t *rgba, int w, int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    uint8_t *tmp = (uint8_t *)arc__xalloc((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, tmp);
    for (int y = 0; y < h; y++) memcpy(rgba + (size_t)y * w * 4, tmp + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
    free(tmp); return true;
}
static bool gl_tex_read(uint32_t id, uint8_t *rgba, int w, int h) {   /* 0.10.45 */
    if (id >= ARC__MAX_TEXTURES || !GL.fbo[id]) return false;
    uint8_t *tmp = (uint8_t *)arc__xalloc((size_t)w * (size_t)h * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, GL.fbo[id]); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, tmp); glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (int y = 0; y < h; y++) memcpy(rgba + (size_t)y * (size_t)w * 4, tmp + (size_t)(h - 1 - y) * (size_t)w * 4, (size_t)w * 4);
    free(tmp); return true;
}
static bool gl_ibuf_create(uint32_t id, int cap) {   /* 0.10.30 */
    if (id >= ARC__MAX_IBUFS || cap < 1) return false;
    while (glGetError() != GL_NO_ERROR) {}
    if (!GL.ibuf[id]) glGenBuffers(1, &GL.ibuf[id]);
    glBindBuffer(GL_ARRAY_BUFFER, GL.ibuf[id]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(arc__instance) * (size_t)cap), NULL, GL_STATIC_DRAW);
    if (glGetError() != GL_NO_ERROR) { glDeleteBuffers(1, &GL.ibuf[id]); GL.ibuf[id] = 0; GL.ibuf_cap[id] = 0; return false; }
    GL.ibuf_cap[id] = cap;
    return true;
}
static void gl_ibuf_update(uint32_t id, int first, const arc__instance *inst, int n) {
    if (id >= ARC__MAX_IBUFS || !GL.ibuf[id] || first < 0 || first + n > GL.ibuf_cap[id]) return;
    glBindBuffer(GL_ARRAY_BUFFER, GL.ibuf[id]);
    glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)(sizeof(arc__instance) * (size_t)first), (GLsizeiptr)(sizeof(arc__instance) * (size_t)n), inst);
}
static void gl_ibuf_destroy(uint32_t id) {
    if (id < ARC__MAX_IBUFS && GL.ibuf[id]) { glDeleteBuffers(1, &GL.ibuf[id]); GL.ibuf[id] = 0; GL.ibuf_cap[id] = 0; }
}
const arc__backend arc__backend_gl = {
#if defined(__EMSCRIPTEN__)
    "webgl2",
#elif defined(ARC_GLES)
    "gles3",
#else
    "gl33",
#endif
    gl_init, gl_shutdown, gl_mesh_create, gl_mesh_update, gl_mesh_destroy, gl_tex_create, gl_target_create, gl_tex_destroy, gl_tex_set_smooth,
    gl_tex_update, gl_render, gl_read, gl_compressed_formats, gl_tex_create_compressed,
#if defined(__EMSCRIPTEN__)
    gl_tex_create_web,
#else
    NULL,
#endif
    gl_tex_create_array, gl_ibuf_create, gl_ibuf_update, gl_ibuf_destroy, gl_tex_read };

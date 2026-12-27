/* ARC 0.10.71: parallax mapping. Brick, cobbles and a plate of rivets, each two triangles a side: the depth is in the textures.
     build.bat relief        (mouse drag looks round, wheel nearer / further, keys 1..3)
     depth 0..2      how deep, times the usual (1)            shadow 0..1    the relief's own shadows
     flat 0|1        the same with plain normal maps          guess 0|1      heights guessed from the colours (arc_texture_height_from_color)
     view near|floor|far */
#include "arc.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { BRICK, COBBLE, RIVET, KINDS };
static const float DEPTH[KINDS] = { 0.06f, 0.09f, 0.04f };
static arc_texture col[KINDS], real_h[KINDS], guess_h[KINDS]; static arc_mesh wall, floor_m, plate;
static struct { arc_v3 at; float yaw, pitch, dist; } cam; static float depth = 1, shadow = 0.7f; static bool flat, guess;

static float ease(float a, float b, float x) { x = arc_clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float grain(int x, int y, int n) { uint32_t h = (uint32_t)(((x % n) + n) % n) * 73856093u ^ (uint32_t)(((y % n) + n) % n) * 19349663u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (float)(h & 1023) / 1023.0f; }
static float cloud(float x, float y, int n) { int ix = (int)floorf(x), iy = (int)floorf(y); float fx = ease(0, 1, x - (float)ix), fy = ease(0, 1, y - (float)iy); return arc_lerpf(arc_lerpf(grain(ix, iy, n), grain(ix + 1, iy, n), fx), arc_lerpf(grain(ix, iy + 1, n), grain(ix + 1, iy + 1, n), fx), fy); }

static void paint(int kind) {   /* a colour and a height picture that repeat */
    enum { N = 512 }; uint8_t *c = (uint8_t *)malloc(N * N * 4), *h = (uint8_t *)malloc(N * N * 4); if (!c || !h) { free(c); free(h); return; }
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        float u = (float)x / N, v = (float)y / N, up = 0, r = 0, g = 0, b = 0, gr = cloud(u * 64, v * 64, 64) * 0.6f + cloud(u * 16, v * 16, 16) * 0.4f;
        if (kind == BRICK) {
            float row = floorf(v * 8), bx = u * 4 + fmodf(row, 2) * 0.5f, fx = bx - floorf(bx), fy = v * 8 - row, e = fminf(fminf(fx, 1 - fx) * 2, fminf(fy, 1 - fy)); int id = (int)floorf(bx) % 4;
            up = ease(0.05f, 0.14f, e) * (0.82f + 0.18f * grain(id, (int)row, 64)); float t = 0.75f + 0.35f * grain(id + 9, (int)row + 5, 64) + 0.25f * (gr - 0.5f); r = 170 * t; g = 82 * t; b = 60 * t; float m = 1 - ease(0.03f, 0.1f, e); r += (128 - r) * m; g += (122 - g) * m; b += (112 - b) * m; up = fmaxf(up - gr * 0.08f, 0);
        } else if (kind == COBBLE) {
            float best = 9, second = 9; int who = 0; float px = u * 6, py = v * 6;
            for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { int cx = (int)floorf(px) + i, cy = (int)floorf(py) + j; float dx = (float)cx + 0.2f + 0.6f * grain(cx, cy, 6) - px, dy = (float)cy + 0.2f + 0.6f * grain(cx + 40, cy + 17, 6) - py, d = sqrtf(dx * dx + dy * dy); if (d < best) { second = best; best = d; who = ((cx + 6) % 6) * 7 + (cy + 6) % 6; } else if (d < second) second = d; }
            float e = second - best; up = sqrtf(1 - (1 - ease(0, 0.75f, e)) * (1 - ease(0, 0.75f, e))) * (0.75f + 0.25f * grain(who, 3, 64)); float t = 0.7f + 0.4f * grain(who, 9, 64) + 0.3f * (gr - 0.5f), m = 1 - ease(0.02f, 0.12f, e); r = 132 * t; g = 130 * t; b = 126 * t; r += (62 - r) * m; g += (54 - g) * m; b += (42 - b) * m;
        } else {
            float fx = u * 4 - floorf(u * 4) - 0.5f, fy = v * 4 - floorf(v * 4) - 0.5f, d = sqrtf(fx * fx + fy * fy), pu = u * 2 - floorf(u * 2), pv = v * 2 - floorf(v * 2), e = fminf(fminf(pu, 1 - pu), fminf(pv, 1 - pv));
            up = 0.45f * ease(0.015f, 0.03f, e) + (d < 0.16f ? 0.55f * sqrtf(1 - d * d / (0.16f * 0.16f)) : 0); float t = 0.8f + 0.2f * gr; r = 120 * t; g = 128 * t; b = 138 * t; if (e < 0.02f) { r *= 0.5f; g *= 0.5f; b *= 0.5f; }
        }
        uint8_t *p = c + (y * N + x) * 4, *q = h + (y * N + x) * 4; p[0] = (uint8_t)arc_clampf(r, 0, 255); p[1] = (uint8_t)arc_clampf(g, 0, 255); p[2] = (uint8_t)arc_clampf(b, 0, 255); q[0] = q[1] = q[2] = (uint8_t)(arc_clampf(up, 0, 1) * 255); p[3] = q[3] = 255;
    }
    col[kind] = arc_texture_create_ex(N, N, c, ARC_TEX_MESH); real_h[kind] = arc_texture_create_ex(N, N, h, ARC_TEX_MESH); guess_h[kind] = arc_texture_height_from_color(col[kind], 0.3f); free(c); free(h);
}
static void dress(arc_mesh m, int kind) {
    arc_material q; if (arc_mesh_material(m, &q)) arc_texture_destroy(q.normal);
    memset(&q, 0, sizeof q); float d = DEPTH[kind] * depth; q.normal = arc_texture_with_height((arc_texture){ 0 }, guess ? guess_h[kind] : real_h[kind], d); q.height_depth = flat ? 0 : d; q.height_shadow = shadow;
    q.pbr = true; q.roughness = kind == RIVET ? 0.4f : 0.85f; q.metallic = kind == RIVET ? 0.8f : 0; arc_mesh_set_material(m, &q);
}
static void dress_all(void) { dress(wall, BRICK); dress(floor_m, COBBLE); dress(plate, RIVET); }
static arc_mesh slab(float w, float h, float repeat) {   /* two triangles, standing, facing -z, `repeat` world units to a picture */
    arc_vertex v[4]; memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) { float x = (i == 0 || i == 3) ? -w / 2 : w / 2, y = i < 2 ? 0 : h; v[i].px = x; v[i].py = y; v[i].nz = -1; v[i].color = arc_vcol(0xFFFFFF); v[i].u = -x / repeat; v[i].v = -y / repeat; }
    static const uint32_t ix[6] = { 0, 2, 1, 0, 3, 2 }; return arc_mesh_create(v, 4, ix, 6);
}
static void view(const char *w) {
    cam.at = arc_v3_make(-0.6f, 0.9f, 0); cam.yaw = 0.75f; cam.pitch = 0.32f; cam.dist = 3.4f;
    if (!strcmp(w, "floor")) { cam.at = arc_v3_make(0, 0, -1.6f); cam.pitch = 0.2f; cam.dist = 2.2f; } else if (!strcmp(w, "far")) cam.dist = 14;
}
static bool command(const char *name, int c, const char **v) {
    if (c < 1) return false;
    if (!strcmp(name, "depth")) depth = arc_clampf((float)atof(v[0]), 0, 2); else if (!strcmp(name, "shadow")) shadow = arc_clampf((float)atof(v[0]), 0, 1); else if (!strcmp(name, "flat")) flat = atoi(v[0]) != 0; else if (!strcmp(name, "guess")) guess = atoi(v[0]) != 0;
    else if (!strcmp(name, "view")) { view(v[0]); return true; } else return false;
    dress_all(); return true;
}
static void init(void) {
    for (int k = 0; k < KINDS; k++) paint(k);
    wall = slab(6, 3, 1.5f); floor_m = slab(8, 8, 2); plate = slab(1.4f, 1.4f, 1.4f); arc_mesh_set_texture(wall, col[BRICK]); arc_mesh_set_texture(floor_m, col[COBBLE]); arc_mesh_set_texture(plate, col[RIVET]); dress_all();
    arc_post p = { .taa = true, .ssao = 0.4f, .ssao_ambient = true }; arc_set_post(&p); view("near");
}
static void tick(void) {
    if (arc_key_pressed(ARC_KEY_1)) view("near");
    if (arc_key_pressed(ARC_KEY_2)) view("floor");
    if (arc_key_pressed(ARC_KEY_3)) view("far");
    if (arc_key_down(ARC_MOUSE_LEFT)) { arc_v2 m = arc_mouse_delta(); cam.yaw += m.x * 0.006f; cam.pitch = arc_clampf(cam.pitch + m.y * 0.006f, 0.03f, 1.4f); }
    cam.dist = arc_clampf(cam.dist * powf(0.88f, arc_mouse_wheel()), 0.8f, 20);
}
static void draw(float a) {
    (void)a; arc_v3 out = arc_v3_make(-sinf(cam.yaw) * cosf(cam.pitch), sinf(cam.pitch), -cosf(cam.yaw) * cosf(cam.pitch)); arc_camera c = { arc_v3_madd(cam.at, out, cam.dist), cam.at, { 0, 1, 0 }, 1.0f, 0, 0.05f, 60 }; arc_set_camera(&c); arc_set_light(arc_v3_make(-0.75f, 0.7f, -0.5f), 0xFFF0D8, 0x4A5468); arc_set_shadows(arc_v3_make(0, 1, -1), 6, 2048);
    arc_draw_mesh(wall, arc_m4_identity(), 0xFFFFFF);
    arc_draw_mesh(floor_m, arc_m4_mul(arc_m4_translate(arc_v3_make(0, 0, -8)), arc_m4_rotate_x(ARC_PI / 2)), 0xFFFFFF);
    arc_draw_mesh(plate, arc_m4_trs_y(arc_v3_make(-1.5f, 0.02f, -0.9f), 0.5f, arc_v3_make(1, 1, 1)), 0xFFFFFF);
    arc_draw_textf(12, 10, 2, 0xFFFFFF, "depth %.1f  shadow %.1f%s%s", depth, shadow, flat ? "  flat" : "", guess ? "  guessed heights" : "");
}
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; return (arc_app){ .title = "ARC relief", .width = 1280, .height = 720, .clear_color = 0x9CB8D0, .init = init, .tick = tick, .draw = draw, .command = command }; }

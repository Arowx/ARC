/* ARC environment maps (0.10.45): reflections and ambient light from a panorama picture or a captured room.
 *
 * The map is one ordinary texture so every renderer reads it the same way: ARC__EM_TILES square tiles, one under the
 * other, each an octahedral picture of all directions (T x T texels and a 1 texel border that wraps round, so plain
 * bilinear filtering has no seams). Tile l = 0..5: what a surface of roughness (l / 5)^1.5 reflects (GGX, prefiltered with
 * N = V = R); tile 6: the light falling on a surface facing that way, over pi. Colours are averaged as light and stored
 * as arc__from_linear(light) divided by alpha x 16 (so up to 16 x white fits in 8 bits).
 * Lookup (see em_tile in arc_soft.c): d / (|x| + |y| + |z|), p = d.xz, folded for d.y < 0. */
#define EM_SPEC 6
typedef struct { int n; float *p; } em_img;   /* n x n x 3, linear light */

static float *em_at_texel(const em_img *m, int x, int y) {   /* texels past an edge continue on the other half of that edge */
    int n = m->n;
    if (x < 0) { x = -1 - x; y = n - 1 - y; } else if (x >= n) { x = 2 * n - 1 - x; y = n - 1 - y; }
    if (y < 0) { y = -1 - y; x = n - 1 - x; } else if (y >= n) { y = 2 * n - 1 - y; x = n - 1 - x; }
    return m->p + ((size_t)y * (size_t)n + (size_t)x) * 3;
}
static void em_bilin(const em_img *m, float u, float v, float out[3]) {
    float fx = u * (float)m->n - 0.5f, fy = v * (float)m->n - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy);
    float ax = fx - (float)ix, ay = fy - (float)iy;
    const float *a = em_at_texel(m, ix, iy), *b = em_at_texel(m, ix + 1, iy), *c = em_at_texel(m, ix, iy + 1), *d = em_at_texel(m, ix + 1, iy + 1);
    for (int k = 0; k < 3; k++) out[k] = (a[k] * (1 - ax) + b[k] * ax) * (1 - ay) + (c[k] * (1 - ax) + d[k] * ax) * ay;
}
static arc_v3 em_dir(float u, float v) {   /* u, v 0..1 in a tile -> direction (not normalised: |x| + |y| + |z| = 1) */
    float x = u * 2 - 1, z = v * 2 - 1, y = 1 - fabsf(x) - fabsf(z);
    if (y < 0) { float ox = x; x = (1 - fabsf(z)) * (ox >= 0 ? 1.0f : -1.0f); z = (1 - fabsf(ox)) * (z >= 0 ? 1.0f : -1.0f); }
    return arc_v3_make(x, y, z);
}
static void em_uv(arc_v3 d, float *u, float *v) {
    float s = fabsf(d.x) + fabsf(d.y) + fabsf(d.z), x = d.x / s, z = d.z / s;
    if (d.y < 0) { float ox = x; x = (1 - fabsf(z)) * (ox >= 0 ? 1.0f : -1.0f); z = (1 - fabsf(ox)) * (z >= 0 ? 1.0f : -1.0f); }
    *u = x * 0.5f + 0.5f; *v = z * 0.5f + 0.5f;
}
static em_img em_new(int n) { em_img m = { n, (float *)arc__xalloc((size_t)n * (size_t)n * 3 * sizeof(float)) }; return m; }
static float em_frac_bits(uint32_t i) { i = (i << 16) | (i >> 16); i = ((i & 0x55555555u) << 1) | ((i >> 1) & 0x55555555u); i = ((i & 0x33333333u) << 2) | ((i >> 2) & 0x33333333u);
    i = ((i & 0x0F0F0F0Fu) << 4) | ((i >> 4) & 0x0F0F0F0Fu); i = ((i & 0x00FF00FFu) << 8) | ((i >> 8) & 0x00FF00FFu); return (float)i * 2.3283064365386963e-10f; }

/* one roughness: 64 GGX samples a texel, each from the pyramid level as coarse as the samples lie apart */
static void em_ggx(const em_img *py, int levels, float rough, em_img *o) {
    enum { NS = 64 };
    float a = arc_maxf(rough * rough, 1e-4f), hx[NS], hy[NS], hz[NS], w[NS], lod[NS]; int ns = 0;
    float texel = 4 * ARC_PI / ((float)py[0].n * (float)py[0].n);
    for (int i = 0; i < NS; i++) {   /* N = V = +Z: the same half vectors for every texel */
        float e1 = ((float)i + 0.5f) / (float)NS, e2 = em_frac_bits((uint32_t)i), ph = 2 * ARC_PI * e1;
        float ct = sqrtf((1 - e2) / (1 + (a * a - 1) * e2)), st = sqrtf(arc_maxf(1 - ct * ct, 0));
        float lz = 2 * ct * ct - 1; if (lz <= 0) continue;
        float dd = ct * ct * (a * a - 1) + 1, D = a * a / (ARC_PI * dd * dd), pdf = D * 0.25f;
        hx[ns] = 2 * ct * st * cosf(ph); hy[ns] = 2 * ct * st * sinf(ph); hz[ns] = lz; w[ns] = lz;   /* the light's direction */
        lod[ns] = arc_clampf(0.5f * log2f(arc_maxf(1.0f / ((float)NS * pdf * texel), 1.0f)) + 1.6f, 0, (float)(levels - 1)); ns++;
    }
    for (int y = 0; y < o->n; y++) for (int x = 0; x < o->n; x++) {
        arc_v3 n = arc_v3_norm(em_dir(((float)x + 0.5f) / (float)o->n, ((float)y + 0.5f) / (float)o->n));
        arc_v3 up = fabsf(n.y) < 0.99f ? arc_v3_make(0, 1, 0) : arc_v3_make(1, 0, 0), t = arc_v3_norm(arc_v3_cross(up, n)), b = arc_v3_cross(n, t);
        float sum[3] = { 0, 0, 0 }, ws = 0;
        for (int i = 0; i < ns; i++) {
            arc_v3 l = arc_v3_add(arc_v3_add(arc_v3_scale(t, hx[i]), arc_v3_scale(b, hy[i])), arc_v3_scale(n, hz[i]));
            float u, v, c0[3], c1[3]; em_uv(l, &u, &v); int l0 = (int)lod[i], l1 = arc_mini(l0 + 1, levels - 1); float f = lod[i] - (float)l0;
            em_bilin(&py[l0], u, v, c0); em_bilin(&py[l1], u, v, c1);
            for (int k = 0; k < 3; k++) sum[k] += (c0[k] + (c1[k] - c0[k]) * f) * w[i];
            ws += w[i];
        }
        float *q = o->p + ((size_t)y * (size_t)o->n + (size_t)x) * 3; for (int k = 0; k < 3; k++) q[k] = sum[k] / ws;
    }
}
static void em_irradiance(const em_img *s, em_img *o) {   /* every texel of a small level, by the angle it covers */
    size_t ns = (size_t)s->n * (size_t)s->n; float *d = (float *)arc__xalloc(ns * 4 * sizeof(float));
    for (int y = 0; y < s->n; y++) for (int x = 0; x < s->n; x++) {
        arc_v3 e = em_dir(((float)x + 0.5f) / (float)s->n, ((float)y + 0.5f) / (float)s->n); float l = arc_v3_len(e), *q = d + ((size_t)y * (size_t)s->n + (size_t)x) * 4;
        q[0] = e.x / l; q[1] = e.y / l; q[2] = e.z / l; q[3] = 1.0f / (l * l * l);
    }
    for (int y = 0; y < o->n; y++) for (int x = 0; x < o->n; x++) {
        arc_v3 n = arc_v3_norm(em_dir(((float)x + 0.5f) / (float)o->n, ((float)y + 0.5f) / (float)o->n)); float sum[3] = { 0, 0, 0 }, ws = 0;
        for (size_t i = 0; i < ns; i++) {
            const float *q = d + i * 4; float c = n.x * q[0] + n.y * q[1] + n.z * q[2]; if (c <= 0) continue;
            c *= q[3]; ws += c; for (int k = 0; k < 3; k++) sum[k] += s->p[i * 3 + (size_t)k] * c;
        }
        float *q = o->p + ((size_t)y * (size_t)o->n + (size_t)x) * 3; for (int k = 0; k < 3; k++) q[k] = sum[k] / ws;
    }
    free(d);
}
/* the finished picture: (T + 2) x ARC__EM_TILES (T + 2) RGBA8 (free() it). Takes the T x T base (freed here) */
static uint8_t *em_build(em_img base) {
    int T = base.n, levels = 1; em_img py[12]; py[0] = base;
    while (py[levels - 1].n > 4 && levels < 12) {
        em_img h = em_new(py[levels - 1].n / 2); const em_img *s = &py[levels - 1];
        for (int y = 0; y < h.n; y++) for (int x = 0; x < h.n; x++) for (int k = 0; k < 3; k++)
            h.p[((size_t)y * (size_t)h.n + (size_t)x) * 3 + (size_t)k] = 0.25f * (em_at_texel(s, x * 2, y * 2)[k] + em_at_texel(s, x * 2 + 1, y * 2)[k] + em_at_texel(s, x * 2, y * 2 + 1)[k] + em_at_texel(s, x * 2 + 1, y * 2 + 1)[k]);
        py[levels++] = h;
    }
    size_t W = (size_t)T + 2; uint8_t *out = (uint8_t *)arc__xalloc(W * W * ARC__EM_TILES * 4);
    for (int l = 0; l < ARC__EM_TILES; l++) {
        em_img m = base;
        if (l) {
            int n = l == 1 ? T / 2 : l == 2 ? T / 4 : 32;
            m = em_new(arc_maxi(arc_mini(n, T), 16));
            if (l < EM_SPEC) em_ggx(py, levels, powf((float)l / 5.0f, 1.5f), &m);
            else { int s = 0; while (s < levels - 1 && py[s].n > 32) s++; em_irradiance(&py[s], &m); }
        }
        for (int y = 0; y < T + 2; y++) for (int x = 0; x < T + 2; x++) {
            int tx = x - 1, ty = y - 1; float c[3];
            if (tx < 0) { tx = 0; ty = T - 1 - ty; } else if (tx >= T) { tx = T - 1; ty = T - 1 - ty; }   /* the border: the texel over the edge */
            if (ty < 0) { ty = 0; tx = T - 1 - tx; } else if (ty >= T) { ty = T - 1; tx = T - 1 - tx; }
            if (m.n == T) memcpy(c, m.p + ((size_t)ty * (size_t)T + (size_t)tx) * 3, sizeof c);
            else em_bilin(&m, ((float)tx + 0.5f) / (float)T, ((float)ty + 0.5f) / (float)T, c);
            float mx = 1; for (int k = 0; k < 3; k++) { c[k] = arc_minf(arc__from_linear(c[k]), 16.0f); mx = arc_maxf(mx, c[k]); }
            float a = ceilf(mx * 255.0f / 16.0f); uint8_t *q = out + (((size_t)l * W + (size_t)y) * W + (size_t)x) * 4;
            for (int k = 0; k < 3; k++) q[k] = (uint8_t)(arc_clampf(c[k] / (a * 16.0f / 255.0f), 0, 1) * 255.0f + 0.5f);
            q[3] = (uint8_t)a;
        }
        if (l) free(m.p);
    }
    for (int i = 0; i < levels; i++) free(py[i].p);
    return out;
}
static int em_size(int size) {   /* a power of two, 64..512 (512: 3598 texels high; every GPU ARC runs on takes 4096) */
    int t = 64; if (size <= 0) size = 256;
    while (t * 2 <= size && t < 512) t *= 2;
    return t;
}
static arc_texture em_texture(em_img base, const char *name) {
    int T = base.n; uint8_t *px = em_build(base);
    arc_texture t = arc_texture_create_ex(T + 2, (T + 2) * ARC__EM_TILES, px, ARC_TEX_SMOOTH); free(px);
    if (t.id) { arc__textures[t.id].emap = true; arc_texture_set_name(t, name); }
    return t;
}
/* a panorama (w x h x 3 floats, linear light; freed here): x = 0..1 goes round to the right, the middle looks to -Z;
   y = 0 straight up */
static em_img em_from_panorama(float *p, int w, int h, int T) {
    while (w > T * 4 && w > 1 && h > 1) {
        int nw = w / 2, nh = h / 2; float *q = (float *)arc__xalloc((size_t)nw * (size_t)nh * 3 * sizeof(float));
        for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (size_t k = 0; k < 3; k++) {
            const float *a = p + ((size_t)y * 2 * (size_t)w + (size_t)x * 2) * 3 + k; size_t row = (size_t)w * 3;
            q[((size_t)y * (size_t)nw + (size_t)x) * 3 + k] = 0.25f * (a[0] + a[3] + a[row] + a[row + 3]);
        }
        free(p); p = q; w = nw; h = nh;
    }
    em_img m = em_new(T);
    for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {
        float *o = m.p + ((size_t)y * (size_t)T + (size_t)x) * 3; o[0] = o[1] = o[2] = 0;
        for (int s = 0; s < 4; s++) {
            arc_v3 d = arc_v3_norm(em_dir(((float)x + 0.25f + 0.5f * (float)(s & 1)) / (float)T, ((float)y + 0.25f + 0.5f * (float)(s >> 1)) / (float)T));
            float u = atan2f(d.x, -d.z) / (2 * ARC_PI) + 0.5f, v = acosf(arc_clampf(d.y, -1, 1)) / ARC_PI;
            float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float ax = fx - (float)ix, ay = fy - (float)iy;
            for (int k = 0; k < 4; k++) {
                int px = ((ix + (k & 1)) % w + w) % w, py = arc_clampi(iy + (k >> 1), 0, h - 1); const float *a = p + ((size_t)py * (size_t)w + (size_t)px) * 3;
                float wg = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay) * 0.25f; for (int c = 0; c < 3; c++) o[c] += a[c] * wg;
            }
        }
    }
    free(p); return m;
}
/* Radiance .hdr (RGBE, plain or run-length rows, top row first): w x h x 3 floats, linear light (free() it) */
float *arc__hdr_read(const uint8_t *d, size_t n, int *w, int *h) {
    size_t i = 0; bool fmt = false; int W = 0, H = 0;
    for (int line = 0; line < 64 && i < n; line++) {
        char s[128]; size_t k = 0; while (i < n && d[i] != '\n') { if (k < sizeof s - 1) s[k++] = (char)d[i]; i++; } i++; s[k] = 0;
        if (!strncmp(s, "FORMAT=32-bit_rle_rgbe", 22)) fmt = true;
        if (sscanf(s, "-Y %d +X %d", &H, &W) == 2) break;
    }
    if (!fmt || W < 1 || H < 1 || W > 16384 || H > 16384 || (uint64_t)W * (uint64_t)H > (uint64_t)n * 128) return NULL;
    float *out = (float *)arc__xalloc((size_t)W * (size_t)H * 3 * sizeof(float)); uint8_t *row = (uint8_t *)arc__xalloc((size_t)W * 4); bool ok = true;
    for (int y = 0; y < H && ok; y++) {
        if (W >= 8 && W < 32768 && i + 4 <= n && d[i] == 2 && d[i + 1] == 2 && ((d[i + 2] << 8) | d[i + 3]) == W) {
            i += 4;
            for (int c = 0; c < 4 && ok; c++) for (int x = 0; x < W;) {
                if (i >= n) { ok = false; break; }
                int k = d[i++]; bool run = k > 128; if (run) k -= 128;
                if (k == 0 || x + k > W || i + (run ? 1u : (size_t)k) > n) { ok = false; break; }
                for (int q = 0; q < k; q++) row[(x + q) * 4 + c] = d[run ? i : i + (size_t)q];
                i += run ? 1u : (size_t)k; x += k;
            }
        } else if (i + (size_t)W * 4 <= n) { memcpy(row, d + i, (size_t)W * 4); i += (size_t)W * 4; }
        else ok = false;
        if (ok) for (int x = 0; x < W; x++) {
            const uint8_t *q = row + x * 4; float f = q[3] ? ldexpf(1.0f, (int)q[3] - 136) : 0; float *o = out + ((size_t)y * (size_t)W + (size_t)x) * 3;
            o[0] = (float)q[0] * f; o[1] = (float)q[1] * f; o[2] = (float)q[2] * f;
        }
    }
    free(row); if (!ok) { free(out); return NULL; }
    *w = W; *h = H; return out;
}
uint8_t *arc__hdr_read8(const uint8_t *d, size_t n, int *w, int *h) {   /* for arc_image_decode: clipped at white, as you see it */
    float *f = arc__hdr_read(d, n, w, h); if (!f) return NULL;
    size_t c = (size_t)*w * (size_t)*h; uint8_t *o = (uint8_t *)arc__xalloc(c * 4);
    for (size_t i = 0; i < c; i++) { for (size_t k = 0; k < 3; k++) o[i * 4 + k] = (uint8_t)(arc_clampf(arc__from_linear(f[i * 3 + k]), 0, 1) * 255.0f + 0.5f); o[i * 4 + 3] = 255; }
    free(f); return o;
}
arc_texture arc_environment_from_image(const uint8_t *rgba, int w, int h, int size) {
    arc_texture none = { 0 }; if (!R.ready || !rgba || w < 1 || h < 1) return none;
    float lut[256], *f = (float *)arc__xalloc((size_t)w * (size_t)h * 3 * sizeof(float));
    for (int i = 0; i < 256; i++) lut[i] = arc__to_linear((float)i / 255.0f);
    for (size_t i = 0, n = (size_t)w * (size_t)h; i < n; i++) for (size_t k = 0; k < 3; k++) f[i * 3 + k] = lut[rgba[i * 4 + k]];
    return em_texture(em_from_panorama(f, w, h, em_size(size)), "environment");
}
arc_texture arc_environment_load(const char *path, int size) {
    arc_texture t = { 0 }; if (!R.ready || !path) return t;
    size_t len = strlen(path), n = 0;
    if (len > 4 && (!strcmp(path + len - 4, ".hdr") || !strcmp(path + len - 4, ".HDR"))) {
        size_t cap = (size_t)96 << 20; void *mem = malloc(cap); int w, h; float *f = NULL;   /* (bigger than the frame arena) */
        if (mem) { arc_arena a; arc_arena_init(&a, mem, cap); uint8_t *d = arc_file_read(path, &a, &n); if (d) f = arc__hdr_read(d, n, &w, &h); free(mem); }
        if (f) t = em_texture(em_from_panorama(f, w, h, em_size(size)), path);
    } else {
        int w, h; uint8_t *px = arc_image_load(path, &w, &h);
        if (px) { t = arc_environment_from_image(px, w, h, size); free(px); if (t.id) arc_texture_set_name(t, path); }
    }
    if (!t.id) arc_log("cannot load environment %s", path);
    return t;
}
void arc_set_environment_map(const arc_environment *e) {
    bool ok = e && tex_ok(e->map) && arc__textures[e->map.id].emap;
    if (e && e->map.id && !ok) { static bool told; if (!told) { arc_log("arc_set_environment_map: not an environment map (make one with arc_environment_load, _from_image or _capture)"); told = true; } }
    R.emap = ok ? e->map.id : 0; memset(R.em, 0, sizeof R.em);
    if (ok) {
        float *m = R.em; bool box = e->box_max.x > e->box_min.x && e->box_max.y > e->box_min.y && e->box_max.z > e->box_min.z;
        m[0] = 1; m[1] = e->intensity > 0 ? e->intensity : 1.0f; m[2] = arc_clampf(e->ambient, 0, 1); m[3] = (float)(arc__textures[R.emap].w - 2);
        m[4] = cosf(e->turn); m[5] = sinf(e->turn); m[6] = box ? 1.0f : 0.0f;
        m[8] = e->box_min.x; m[9] = e->box_min.y; m[10] = e->box_min.z; m[12] = e->box_max.x; m[13] = e->box_max.y; m[14] = e->box_max.z;
        m[16] = e->center.x; m[17] = e->center.y; m[18] = e->center.z;
    }
    if (R.in_frame && R.pass_count) pass_copy_view(cur_pass());
}

/* ---- captured rooms: six square pictures drawn as render targets, read back once the frame is drawn ---- */
#define EM_CAPS 4
static struct { uint32_t map; arc_texture face[6]; int n; float bg[12]; arc_v3 pos; } g_cap[EM_CAPS]; static bool g_capturing;   /* (g_cap_n: arc_gfx.c) */
static const float CAP_F[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
static arc_v3 cap_up(int f) { return f == 2 || f == 3 ? arc_v3_make(0, 0, 1) : arc_v3_make(0, 1, 0); }
arc_texture arc_environment_capture(arc_texture map, arc_v3 pos, int size, void (*scene)(void *user), void *user) {
    if (!R.in_frame || !scene || g_capturing) return map;
    if (!arc__gfx->tex_read || g_cap_n >= EM_CAPS) { static bool told; if (!told) { arc_log("arc_environment_capture: at most %d a frame", EM_CAPS); told = true; } return map; }
    if (!(tex_ok(map) && arc__textures[map.id].emap)) {   /* a new map: until it is captured, the plain environment colours */
        em_img b = em_new(em_size(size));
        for (int y = 0; y < b.n; y++) for (int x = 0; x < b.n; x++) {
            float dy = arc_v3_norm(em_dir(((float)x + 0.5f) / (float)b.n, ((float)y + 0.5f) / (float)b.n)).y; const float *e = cur_pass()->env, *to = dy >= 0 ? e : e + 8;
            for (int k = 0; k < 3; k++) b.p[((size_t)y * (size_t)b.n + (size_t)x) * 3 + (size_t)k] = arc__to_linear(e[4 + k] + (to[k] - e[4 + k]) * fabsf(dy));
        }
        map = em_texture(b, "environment capture"); if (!map.id) return map;
    }
    int c = g_cap_n, n = arc__textures[map.id].w - 2; bool ok = true;
    for (int f = 0; f < 6; f++) { g_cap[c].face[f] = arc_target_create(n, n, false); if (!g_cap[c].face[f].id) ok = false; }
    if (!ok) { for (int f = 0; f < 6; f++) if (g_cap[c].face[f].id) arc_texture_destroy(g_cap[c].face[f]); return map; }
    g_cap_n++; g_cap[c].map = map.id; g_cap[c].n = n; memcpy(g_cap[c].bg, cur_pass()->env, sizeof g_cap[c].bg); g_cap[c].bg[3] = 1;
    arc_camera back = R.last_cam; g_capturing = true;
    for (int f = 0; f < 6; f++) {
        arc_v3 d = arc_v3_make(CAP_F[f][0], CAP_F[f][1], CAP_F[f][2]);
        arc_target_begin(g_cap[c].face[f], true, 0x00000000);
        arc_camera cam = { pos, arc_v3_add(pos, d), cap_up(f), ARC_PI * 0.5f, 0, 0.05f, back.zfar > 1 ? back.zfar : 500.0f }; arc_set_camera(&cam);
        scene(user);
        arc_target_end();
    }
    g_capturing = false; arc_set_camera(&back);
    return map;
}
bool arc_environment_capturing(void) { return g_capturing; }
/* after the frame's targets are drawn (gfx_end_mode) */
static void env_capture_finish(void) {
    int count = g_cap_n; g_cap_n = 0;
    for (int c = 0; c < count; c++) {
        int n = g_cap[c].n; uint8_t *px[6]; bool ok = tex_ok((arc_texture){ g_cap[c].map });
        for (int f = 0; f < 6; f++) { px[f] = (uint8_t *)arc__xalloc((size_t)n * (size_t)n * 4); if (ok) ok = arc__gfx->tex_read(g_cap[c].face[f].id, px[f], n, n); }
        if (ok) {
            em_img b = em_new(n);
            for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
                float *o = b.p + ((size_t)y * (size_t)n + (size_t)x) * 3; o[0] = o[1] = o[2] = 0;
                for (int s = 0; s < 4; s++) {
                    arc_v3 d = arc_v3_norm(em_dir(((float)x + 0.25f + 0.5f * (float)(s & 1)) / (float)n, ((float)y + 0.25f + 0.5f * (float)(s >> 1)) / (float)n));
                    float ax = fabsf(d.x), ay = fabsf(d.y), az = fabsf(d.z); int f = ax >= ay && ax >= az ? (d.x >= 0 ? 0 : 1) : ay >= az ? (d.y >= 0 ? 2 : 3) : (d.z >= 0 ? 4 : 5);
                    arc_v3 F = arc_v3_make(CAP_F[f][0], CAP_F[f][1], CAP_F[f][2]), U = cap_up(f), S = arc_v3_cross(F, U); float z = arc_v3_dot(d, F);
                    int ix = arc_clampi((int)((arc_v3_dot(d, S) / z * 0.5f + 0.5f) * (float)n), 0, n - 1), iy = arc_clampi((int)((0.5f - arc_v3_dot(d, U) / z * 0.5f) * (float)n), 0, n - 1);
                    const uint8_t *q = px[f] + ((size_t)iy * (size_t)n + (size_t)ix) * 4; const float *e = g_cap[c].bg, *to = d.y >= 0 ? e : e + 8;
                    for (int k = 0; k < 3; k++) {   /* where nothing was drawn, the environment colours */
                        float bg = arc_clampf(e[4 + k] + (to[k] - e[4 + k]) * ay, 0, 1), a = (float)q[3] / 255.0f;
                        o[k] += 0.25f * arc__to_linear((float)q[k] / 255.0f + bg * (1 - a));
                    }
                }
            }
            uint8_t *t = em_build(b); arc_texture_update((arc_texture){ g_cap[c].map }, t); free(t);
        }
        for (int f = 0; f < 6; f++) { free(px[f]); arc_texture_destroy(g_cap[c].face[f]); }
    }
}
static void env_capture_drop(void) {   /* a frame that drew nothing: try again when the game asks again */
    for (int c = 0; c < g_cap_n; c++) for (int f = 0; f < 6; f++) arc_texture_destroy(g_cap[c].face[f]);
    g_cap_n = 0;
}

/* the panorama itself as the background: a ball round the camera, seen from inside, drawn first and without depth */
void arc_draw_sky_image(arc_texture panorama, float turn) {
    static arc_mesh ball;
    if (!R.in_frame || !tex_ok(panorama)) return;
    if (!ball.id) {
        enum { NX = 64, NY = 32 }; static arc_vertex v[(NX + 1) * (NY + 1)]; static uint32_t idx[NX * NY * 6]; int k = 0;
        for (int y = 0; y <= NY; y++) for (int x = 0; x <= NX; x++) {
            float u = (float)x / (float)NX, w = (float)y / (float)NY, a = (u - 0.5f) * 2 * ARC_PI, b = w * ARC_PI;
            arc_vertex *p = &v[y * (NX + 1) + x]; memset(p, 0, sizeof *p);
            p->px = sinf(a) * sinf(b); p->py = cosf(b); p->pz = -cosf(a) * sinf(b); p->nx = -p->px; p->ny = -p->py; p->nz = -p->pz; p->color = 0xFFFFFFFFu; p->u = u; p->v = w;
        }
        for (int y = 0; y < NY; y++) for (int x = 0; x < NX; x++) {
            uint32_t a = (uint32_t)(y * (NX + 1) + x), b = a + 1, c = a + NX + 1, d = c + 1;
            idx[k++] = a; idx[k++] = c; idx[k++] = b; idx[k++] = b; idx[k++] = c; idx[k++] = d;
        }
        ball = arc_mesh_create(v, (NX + 1) * (NY + 1), idx, k); arc_mesh_set_name(ball, "sky image"); arc_mesh_set_cast_shadow(ball, false);
    }
    arc_mesh_set_texture(ball, panorama);
    float r = arc_maxf(10, R.last_cam.znear * 4); int cell = arc__draw_cell; arc__draw_cell = 0;
    raw_instance *q = draw_mesh_full(ball, arc_m4_trs_y(R.eye, turn, arc_v3_make(r, r, r)), 0xFFFFFF, 1, 0, 0, 0, ARC__MB_OPAQUE, 1, -1);
    arc__draw_cell = cell; if (!q) return;
    q->inst.extra[2] = 1 + 131072.0f;   /* unlit, not under the world mask */
    set_order(q, ARC_DEPTH_TEST_ONLY, ARC_LAYER_BACKGROUND, -1);
}

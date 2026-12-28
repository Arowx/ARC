/* ARC 0.10.81 cut-outs: a mesh far away as a flat picture of itself (arc_mesh_set_cutout). The mesh is photographed once, on the CPU, from CUT_YAWS sides at
 * CUT_ROWS heights, straight on: its colour, and in a second picture which way each point faces and how far it stands out of the plane, so light, shadow, wet
 * and snow fall on it as on the mesh. Drawing stands a card where the nearest view was taken from; near the middle between two views, and between mesh and
 * picture, both are drawn and share the pixels in a 4 x 4 pattern (extra[3], see arc__instance), so nothing swaps in one frame. The quad stands on the mesh's
 * origin and sways as it does. The mesh, or a simpler level of it, goes on casting the shadow. Included after arc_scene.c. */

#define CUT_YAWS 16
#define CUT_ROWS 3
static const float CUT_PITCH[CUT_ROWS] = { 0, 0.49f, 1.0f };   /* radians: level, 28 and 57 degrees from above */
typedef struct { uint32_t quad[CUT_ROWS], tex, nrm; float S, cy, range; int tile; bool skip; } cut_rec;   /* skip: the levels of detail in between are for the shadow only */
static cut_rec *g_cut[ARC__MAX_MESHES];

/* ---- the photographs ---- */
typedef struct { float z; float c[3], n[3]; } cut_px;
/* the texel at a place, repeating: four of them make a pixel later */
static const uint8_t *cut_texel(const uint8_t *px, int w, int h, float u, float v) { int x = (int)((u - floorf(u)) * (float)w), y = (int)((v - floorf(v)) * (float)h); return px + ((size_t)(y < h ? y : h - 1) * (size_t)w + (size_t)(x < w ? x : w - 1)) * 4; }
static int cut_level(const arc__tex_rec *t, float uv_per_px) { float r = uv_per_px * (float)t->w * (float)t->h; int l = 0; while (r > 2 && l < t->levels - 1) { r *= 0.25f; l++; } return l; }
static void cut_tri(cut_px *b, int W, const arc_v3 *p, const arc_v3 *n, const uint32_t *col, const float (*uv)[2], const arc__tex_rec *t) {   /* p: pixels x, y (down) and depth towards the eye */
    float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x); if (fabsf(area) < 1e-6f) return;
    int x0 = arc_maxi((int)floorf(arc_minf(p[0].x, arc_minf(p[1].x, p[2].x))), 0), x1 = arc_mini((int)ceilf(arc_maxf(p[0].x, arc_maxf(p[1].x, p[2].x))), W - 1), y0 = arc_maxi((int)floorf(arc_minf(p[0].y, arc_minf(p[1].y, p[2].y))), 0), y1 = arc_mini((int)ceilf(arc_maxf(p[0].y, arc_maxf(p[1].y, p[2].y))), W - 1);
    int lod = t ? cut_level(t, fabsf((uv[1][0] - uv[0][0]) * (uv[2][1] - uv[0][1]) - (uv[1][1] - uv[0][1]) * (uv[2][0] - uv[0][0])) / fabsf(area)) : 0; if (t && !t->mip[lod]) lod = 0;
    const uint8_t *tp = !t ? NULL : t->mip[lod] ? t->mip[lod] : t->rgba; int tw = !t ? 0 : t->mip[lod] ? t->mw[lod] : t->w, thh = !t ? 0 : t->mip[lod] ? t->mh[lod] : t->h; float ia = 1 / area;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        float fx = (float)x + 0.5f, fy = (float)y + 0.5f, a = ((p[1].x - fx) * (p[2].y - fy) - (p[1].y - fy) * (p[2].x - fx)) * ia, bb = ((p[2].x - fx) * (p[0].y - fy) - (p[2].y - fy) * (p[0].x - fx)) * ia, c = 1 - a - bb;
        if (a < 0 || bb < 0 || c < 0) continue;
        float z = p[0].z * a + p[1].z * bb + p[2].z * c; cut_px *q = &b[y * W + x]; if (z <= q->z) continue;
        const uint8_t *tx = NULL; if (t) { tx = cut_texel(tp, tw, thh, uv[0][0] * a + uv[1][0] * bb + uv[2][0] * c, uv[0][1] * a + uv[1][1] * bb + uv[2][1] * c); if (tx[3] < 128) continue; }
        q->z = z; for (int i = 0; i < 3; i++) { int s = i * 8; q->c[i] = ((float)(col[0] >> s & 255) * a + (float)(col[1] >> s & 255) * bb + (float)(col[2] >> s & 255) * c) / 255 * (tx ? (float)tx[i] / 255 : 1); }
        q->n[0] = n[0].x * a + n[1].x * bb + n[2].x * c; q->n[1] = n[0].y * a + n[1].y * bb + n[2].y * c; q->n[2] = n[0].z * a + n[1].z * bb + n[2].z * c;
    }
}
static void cut_axes(float yaw, float pitch, arc_v3 *r, arc_v3 *u, arc_v3 *d) { float s = sinf(yaw), c = cosf(yaw), sp = sinf(pitch), cp = cosf(pitch); *d = arc_v3_make(s * cp, sp, c * cp); *r = arc_v3_make(c, 0, -s); *u = arc_v3_cross(*d, *r); }
typedef struct { uint32_t base; const cut_rec *c; uint8_t *rgb, *nrm; int from, to; } cut_job;
static void cut_bake(void *arg) {
    const cut_job *J = (const cut_job *)arg; const cut_rec *C = J->c; int T = C->tile, W = T * 2, stride = T * CUT_YAWS; cut_px *b = (cut_px *)arc__xalloc(sizeof(cut_px) * (size_t)W * (size_t)W); float *f = (float *)arc__xalloc(sizeof(float) * 8 * (size_t)T * (size_t)T);
    for (int v = J->from; v < J->to; v++) {
        int yi = v % CUT_YAWS, row = v / CUT_YAWS; arc_v3 r, u, d; cut_axes((float)yi * ARC_TAU / CUT_YAWS, CUT_PITCH[row], &r, &u, &d); float yb = C->cy * cosf(CUT_PITCH[row]), zb = C->cy * sinf(CUT_PITCH[row]), k = (float)W / (2 * C->S);
        for (int i = 0; i < W * W; i++) b[i].z = -1e30f;
        for (uint32_t id = J->base; id; id = id == J->base ? arc__mesh_first_part(id) : arc__meshes[id].part_next) {
            const arc__mesh_rec *M = &arc__meshes[id]; const arc__tex_rec *t = M->texture && arc__textures[M->texture].used && arc__textures[M->texture].rgba && !M->layers_tex ? &arc__textures[M->texture] : NULL; if (M->see > 0.5f) continue;
            for (int i = 0; i + 2 < M->icount; i += 3) {
                arc_v3 p[3], n[3]; uint32_t col[3]; float uv[3][2];
                for (int q = 0; q < 3; q++) { const arc_vertex *a = &M->v[M->idx[i + q]]; arc_v3 w = arc_v3_make(a->px, a->py, a->pz), m = arc_v3_make(a->nx, a->ny, a->nz); p[q] = arc_v3_make((arc_v3_dot(w, r) + C->S) * k, (yb + C->S - arc_v3_dot(w, u)) * k, arc_v3_dot(w, d)); n[q] = arc_v3_make(arc_v3_dot(m, r), arc_v3_dot(m, u), arc_v3_dot(m, d)); col[q] = a->color; uv[q][0] = a->u; uv[q][1] = a->v; }
                cut_tri(b, W, p, n, col, (const float (*)[2])uv, t);
            }
        }
        /* four samples a pixel, then the edge colours spread outwards, so nothing dark bleeds in */
        for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {
            float s[8] = { 0 }, top = -1e30f; for (int j = 0; j < 4; j++) { const cut_px *q = &b[(y * 2 + (j >> 1)) * W + x * 2 + (j & 1)]; if (q->z < -1e29f) continue; float l = sqrtf(q->n[0] * q->n[0] + q->n[1] * q->n[1] + q->n[2] * q->n[2]); l = l > 1e-6f ? 1 / l : 0; for (int i = 0; i < 3; i++) { s[i] += q->c[i]; s[3 + i] += q->n[i] * l; } top = arc_maxf(top, q->z); s[7] += 1; }
            float *o = f + (y * T + x) * 8; float m = s[7] > 0 ? 1 / s[7] : 0; for (int i = 0; i < 6; i++) o[i] = s[i] * m; o[6] = m > 0 ? (top - zb) / C->range + 0.5f : 0; o[7] = s[7] * 0.25f;
        }
        /* (from the edge outwards, a ring at a time: a list of the last ring's pixels) */
        int *ring = (int *)arc__xalloc(sizeof(int) * (size_t)T * (size_t)T * 2), at = 0, end = 0; uint8_t *have = (uint8_t *)arc__xalloc((size_t)T * (size_t)T);
        for (int i = 0; i < T * T; i++) have[i] = f[i * 8 + 7] > 0;
        for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) { int i = y * T + x; if (have[i] == 1 && ((x && !have[i - 1]) || (x < T - 1 && !have[i + 1]) || (y && !have[i - T]) || (y < T - 1 && !have[i + T]))) ring[end++] = i; }
        for (int pass = 0; pass < T / 8 && at < end; pass++) for (int stop = end; at < stop; at++) { int i = ring[at], x = i % T, y = i / T; for (int e = 0; e < 4; e++) { int a = x + (e == 0) - (e == 1), c = y + (e == 2) - (e == 3), o = c * T + a; if (a < 0 || c < 0 || a >= T || c >= T || have[o]) continue; have[o] = 2; memcpy(f + o * 8, f + i * 8, sizeof(float) * 7); ring[end++] = o; } }
        free(ring);
        int solid = 0, any_ = 0; float all = 0; for (int i = 0; i < T * T; i++) { float a = f[i * 8 + 7]; all += a; solid += a > 0.49f; any_ += a > 0; }
        float grow = fabsf((float)any_ - all) < fabsf((float)solid - all) ? 2.1f : 1.02f;   /* thin things (blades, twigs) hardly ever fill half a pixel: then any part of one counts */
        double mean[7] = { 0 }; int nm = 0; for (int i = 0; i < T * T; i++) if (have[i] > 0) { nm++; for (int h = 0; h < 7; h++) mean[h] += (double)f[i * 8 + h]; }
        for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {
            int i = y * T + x; size_t o = ((size_t)(row * T + y) * (size_t)stride + (size_t)(yi * T + x)) * 4; float q[7]; for (int h = 0; h < 7; h++) q[h] = have[i] > 0 ? f[i * 8 + h] : nm ? (float)(mean[h] / (double)nm) : 0.5f;
            for (int h = 0; h < 3; h++) { J->rgb[o + (size_t)h] = (uint8_t)(arc_clampf(q[h], 0, 1) * 255 + 0.5f); J->nrm[o + (size_t)h] = (uint8_t)(arc_clampf(q[3 + h] * 0.5f + 0.5f, 0, 1) * 255 + 0.5f); }
            J->rgb[o + 3] = (uint8_t)(arc_minf(f[i * 8 + 7] * grow, 1) * 255); J->nrm[o + 3] = (uint8_t)(arc_clampf(q[6], 0, 1) * 255 + 0.5f);
        }
        free(have);
    }
    free(b); free(f);
}
static void cut_forget(uint32_t id) {   /* a mesh goes: its pictures too */
    cut_rec *C = g_cut[id]; if (!C) return;
    g_cut[id] = NULL; for (int i = 0; i < CUT_ROWS; i++) if (C->quad[i]) arc_mesh_destroy((arc_mesh){ C->quad[i] });
    if (C->tex) arc_texture_destroy((arc_texture){ C->tex });
    if (C->nrm) arc_texture_destroy((arc_texture){ C->nrm });
    free(C);
}
bool arc_mesh_set_cutout(arc_mesh m, int pixels) {
    if (!mesh_ok(m)) return false;
    cut_forget(m.id); if (pixels < 0) return true;
    for (uint32_t id = m.id; id; id = id == m.id ? arc__mesh_first_part(id) : arc__meshes[id].part_next) {
        const arc__mesh_rec *M = &arc__meshes[id]; const arc__tex_rec *t = M->texture ? &arc__textures[M->texture] : NULL;
        if (!M->v || !M->idx || M->icount < 3) { arc_log("arc_mesh_set_cutout: mesh %u is empty or still loading", m.id); return false; }
        if (M->skin || M->shader) { arc_log("arc_mesh_set_cutout: mesh %u moves or has a shader of its own: a picture of it would not match", m.id); return false; }
        if (t && t->used && !t->rgba) { arc_log("arc_mesh_set_cutout: mesh %u has a compressed texture (.arct): import it without compression", m.id); return false; }
    }
    cut_rec *C = (cut_rec *)calloc(1, sizeof *C); if (!C) return false;
    arc_v3 lo, hi; arc__mesh_extent(m.id, &lo, &hi); C->cy = (lo.y + hi.y) * 0.5f; C->tile = arc_clampi(pixels > 0 ? pixels : 128, 16, 256); float far_ = 0;
    for (uint32_t id = m.id; id; id = id == m.id ? arc__mesh_first_part(id) : arc__meshes[id].part_next) for (int i = 0; i < arc__meshes[id].vcount; i++) { const arc_vertex *v = &arc__meshes[id].v[i]; float y = v->py - C->cy, xz = v->px * v->px + v->pz * v->pz; far_ = arc_maxf(far_, y * y + xz); }
    C->S = sqrtf(far_) * 1.05f; C->range = 2 * C->S; if (!(C->S > 1e-5f)) { free(C); return false; }
    size_t n = (size_t)(C->tile * CUT_YAWS) * (size_t)(C->tile * CUT_ROWS) * 4; uint8_t *rgb = (uint8_t *)arc__xalloc(n), *nrm = (uint8_t *)arc__xalloc(n);
    const arc__threads *th = arc__load_threads(); enum { J = 8 }; cut_job job[J]; void *run[J] = { 0 }; int nj = th ? arc_clampi(th->cpus(), 1, J) : 1, views = CUT_YAWS * CUT_ROWS;
    for (int i = 0; i < nj; i++) job[i] = (cut_job){ m.id, C, rgb, nrm, views * i / nj, views * (i + 1) / nj };
    for (int i = 1; i < nj; i++) { run[i] = th->start(cut_bake, &job[i]); if (!run[i]) cut_bake(&job[i]); }
    cut_bake(&job[0]); for (int i = 1; i < nj; i++) if (run[i]) th->join(run[i]);
    C->tex = arc_texture_create_ex(C->tile * CUT_YAWS, C->tile * CUT_ROWS, rgb, ARC_TEX_SMOOTH | ARC_TEX_MIPMAPS).id; C->nrm = arc_texture_create_ex(C->tile * CUT_YAWS, C->tile * CUT_ROWS, nrm, ARC_TEX_SMOOTH | ARC_TEX_MIPMAPS).id; free(rgb); free(nrm);
    arc_material mat; memset(&mat, 0, sizeof mat); mat.normal.id = C->nrm; mat.normal_scale = 1;
    for (int row = 0; row < CUT_ROWS; row++) {   /* eight strips, to bend with the wind */
        enum { H = 8 }; arc_vertex v[(H + 1) * 2]; uint32_t idx[H * 6]; float yb = C->cy * cosf(CUT_PITCH[row]), zb = C->cy * sinf(CUT_PITCH[row]);   /* (the card goes through the middle of the mesh) */
        for (int i = 0; i <= H; i++) for (int s = 0; s < 2; s++) { float t = (float)i / H; v[i * 2 + s] = (arc_vertex){ s ? C->S : -C->S, yb - C->S + 2 * C->S * t, zb, 0, 0, 1, 0xBFFFFFFFu, s ? 1.0f / CUT_YAWS : 0, ((float)row + 1 - t) / CUT_ROWS }; }
        for (int i = 0; i < H; i++) { uint32_t a = (uint32_t)i * 2; uint32_t q[6] = { a, a + 1, a + 2, a + 1, a + 3, a + 2 }; memcpy(idx + i * 6, q, sizeof q); }
        arc_mesh Q = arc_mesh_create(v, (H + 1) * 2, idx, H * 6); C->quad[row] = Q.id; if (!Q.id) { g_cut[m.id] = C; cut_forget(m.id); return false; }
        arc_mesh_set_texture(Q, (arc_texture){ C->tex }); arc_mesh_set_material(Q, &mat); arc_mesh_set_double_sided(Q, true); arc_mesh_set_cast_shadow(Q, false); arc__meshes[Q.id].dry = arc__meshes[m.id].dry;
    }
    g_cut[m.id] = C; g_lod_any = true; return true;
}

static void cut_skip(arc_mesh m) { if (g_cut[m.id]) g_cut[m.id]->skip = true; }

/* ---- drawing ---- */
static float cut_turn(float t) { return arc_clampf((t - 0.5f) / 0.30f + 0.5f, 0, 1); }   /* how much of the next view, t of the way to it */
static bool cut_shadows_reach(arc_v3 p, float r) {
    if (R.sh_radius <= 0 || R.sh_strength <= 0) return false;
    float reach = R.sh_casc > 1 ? (R.sh_dist > 0 ? R.sh_dist : 4 * R.sh_radius) : 0;
    return arc_v3_dist(p, R.sh_center) < R.sh_radius * 1.5f + r * 4 || arc_v3_dist(p, R.eye) < reach + r * 4;
}
static bool cut_draw(arc_mesh m, const arc_m4 *model, uint32_t tint, float multiply, float mix, float emissive, float whiten) {
    const cut_rec *C = g_cut[m.id]; if (!C || (g_lod_force >= 0 && g_lod_force < 3)) return false;
    const float *q = model->m; float sx = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]), sy = sqrtf(q[4] * q[4] + q[5] * q[5] + q[6] * q[6]), sz = sqrtf(q[8] * q[8] + q[9] * q[9] + q[10] * q[10]); if (sx < 1e-6f || sy < 1e-6f || sz < 1e-6f) return false;
    arc_v3 mid = arc_v3_make(q[12] + q[4] * C->cy, q[13] + q[5] * C->cy, q[14] + q[6] * C->cy), d = arc_v3_sub(R.eye, mid); float dist = arc_v3_len(d), S = C->S * arc_maxf(sx, sy), p5 = R.proj.m[5];
    if (!R.view_persp) { const float *vm = R.view.m; d = arc_v3_make(vm[2], vm[6], vm[10]); }
    float px = (R.view_persp ? (dist > 1e-4f ? S * fabsf(p5) / dist : 1e9f) : S * fabsf(p5)) * g_lod_bias * (float)arc_target_height(), f = g_lod_force == 3 ? 1 : arc_clampf((1.25f - px / (float)C->tile) / 0.42f, 0, 1); int cut = (int)(f * 16 + 0.5f); if (cut <= 0 && !C->skip) return false;   /* (its levels of detail as usual) */
    bool was = g_draw_part; g_draw_part = true;   /* (no other level) */
    if (cut < 16 || cut_shadows_reach(mid, S)) {   /* the mesh itself, or, for the shadow alone, it or a simpler level */
        uint32_t id = m.id; if (cut < 16 && !C->skip && g_lod) { int l = lod_level(id, q); if (l > 0) id = g_lod[id].mesh[l]; }
        if (cut >= 16 && g_lod) { const lod_rec *L = &g_lod[id]; if (px < (float)C->tile * 0.10f && L->mesh[2]) id = L->mesh[2]; else if (px < (float)C->tile * 0.28f && L->mesh[1]) id = L->mesh[1]; }
        float code = cut >= 16 ? 511.0f : cut > 0 ? (float)(cut * 17 + 16) : 0;
        for (uint32_t p = id; p; p = p == id ? arc__mesh_first_part(p) : arc__meshes[p].part_next) { raw_instance *r = draw_mesh_full((arc_mesh){ p }, *model, tint, multiply, mix, emissive, whiten, 0, 1, -1); if (r && code > 0) r->inst.extra[3] += 128 * code; }
    }
    if (cut > 0) {
        d = arc_v3_norm(d); arc_v3 X = arc_v3_make(q[0] / sx, q[1] / sx, q[2] / sx), Y = arc_v3_make(q[4] / sy, q[5] / sy, q[6] / sy), Z = arc_v3_make(q[8] / sz, q[9] / sz, q[10] / sz);
        float a = atan2f(arc_v3_dot(d, X), arc_v3_dot(d, Z)) / ARC_TAU * CUT_YAWS; if (a < 0) a += CUT_YAWS; int y0 = (int)a; float wy = cut_turn(a - (float)y0), el = asinf(arc_clampf(arc_v3_dot(d, Y), -1, 1)); int r0 = el < CUT_PITCH[1] ? 0 : 1; float wr = cut_turn(arc_clampf((el - CUT_PITCH[r0]) / (CUT_PITCH[r0 + 1] - CUT_PITCH[r0]), 0, 1));
        int from = 0; float sum = 0; float deep = floorf(arc_clampf(C->range * sx * 4 + 0.5f, 1, 255)) * 65536;
        for (int k = 0; k < 4; k++) {
            sum += (k & 1 ? wy : 1 - wy) * (k >> 1 ? wr : 1 - wr); int to = k == 3 ? cut : (int)(sum * (float)cut + 0.5f); if (to <= from) continue;
            /* the card stands as its picture was taken, not square to the eye: each point is then where it was on the mesh, and is lit as there */
            int yi = (y0 + (k & 1)) % CUT_YAWS; arc_v3 ax[3]; cut_axes((float)yi * ARC_TAU / CUT_YAWS, CUT_PITCH[r0 + (k >> 1)], &ax[0], &ax[1], &ax[2]); arc_m4 V = *model; float sc[3] = { sx, sy, sx };
            for (int e = 0; e < 3; e++) { arc_v3 w = arc_v3_add(arc_v3_add(arc_v3_scale(X, ax[e].x), arc_v3_scale(Y, ax[e].y)), arc_v3_scale(Z, ax[e].z)); V.m[e * 4] = w.x * sc[e]; V.m[e * 4 + 1] = w.y * sc[e]; V.m[e * 4 + 2] = w.z * sc[e]; }
            raw_instance *o = draw_mesh_full((arc_mesh){ C->quad[r0 + (k >> 1)] }, V, tint, multiply, mix, emissive, whiten, 0, 1, -1);
            if (o) { o->inst.fx[4] = (float)yi / CUT_YAWS; o->inst.extra[0] = arc__meshes[m.id].sway; o->inst.extra[1] = arc__meshes[m.id].flutter > 0 ? 0.0001f : 0; o->inst.extra[3] += (to - from < 16 ? 128.0f * (float)(from * 17 + to) : 0) + deep; }
            from = to;
        }
    }
    g_draw_part = was; return true;
}

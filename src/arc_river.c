/* ARC 0.10.82 rivers: arc_river_* . The rain's way over a terrain's heights (ld_drain in arc_land.c) gives the streams: the longest first, then others that run
 * into it or straight to the water. Each is smoothed, gets a level that only ever falls, a bed cut into the terrain, and a ribbon of water drawn with a
 * custom shader. uv: metres across, seconds of flow from the spring, so the pattern moves as fast as the water; colour: depth / 2 m, foam, speed / 6, fade.
 * Included after arc_land.c. */
#define RV_MAX 8
#define RV_STREAMS 12
#define RV_BOX 16
typedef struct { arc_v3 p; float half, depth, speed, fall, t, fade; } rv_pt;   /* p: the middle of the surface */
typedef struct { rv_pt *p; int n; arc_mesh mesh[32]; int nmesh; float (*box)[4]; int nbox; bool joins; } rv_stream;
typedef struct { bool used; arc_shader sh; rv_stream s[RV_STREAMS]; int n; } rv_rec;
static rv_rec g_rv[RV_MAX];
static rv_rec *rv_get(arc_river r) { return r.id && r.id <= RV_MAX && g_rv[r.id - 1].used ? &g_rv[r.id - 1] : NULL; }
static const char *RV_SHADER =
    "blend alpha;\nparam color thin = #6CB8A8;\nparam color thick = #1C5560;\nparam color white = #F4FBFA;\n"
    "void surface() {\n"
    "  float d = vcolor.r * 2, speed = vcolor.b * 6, run = (uv.y - time) * 1.7;\n"
    "  vec2 q = vec2(uv.x * 1.6, run);\n"
    "  float a = noise(q), b = noise(q * 2.3 + vec2(7, time * 0.4)), c = noise(vec2(uv.x * 3.1, run * 1.4) + vec2(3, 5));\n"
    "  float lively = 0.12 + 0.10 * speed;\n"
    "  normal = normalize(normal + vec3(a + b - 1, 0, b + c - 1) * lively);\n"
    "  float streak = noise(vec2(uv.x * 2.6, run * 0.8)) * 0.6 + noise(vec2(uv.x * 6, run * 2.1)) * 0.4;\n"
    "  float edge = 1 - smoothstep(0.08, 0.3, d);\n"
    "  float foam = saturate(smoothstep(0.62, 0.8, streak + vcolor.g * 0.62 - 0.12) + edge * smoothstep(0.35, 0.6, a) * 0.7);\n"
    "  base = mix(mix(thin, thick, saturate(d * 1.1)), white, foam);\n"
    "  roughness = mix(0.12, 0.7, foam);\n"
    "  float body = smoothstep(0.0, 0.26, d) * mix(0.5, 0.97, saturate(d * 1.5));\n"
    "  alpha = max(body, foam * smoothstep(0.02, 0.2, d)) * vcolor.a;\n"
    "}\n";
static float rv_ss(float x) { x = arc_clampf(x, 0, 1); return x * x * (3 - 2 * x); }
static void rv_mean(float *v, float *tmp, int n, int r) { for (int i = 0; i < n; i++) { int w = arc_mini(r, arc_mini(i, n - 1 - i)); float s = 0; for (int k = -w; k <= w; k++) s += v[i + k]; tmp[i] = s / (float)(2 * w + 1); } memcpy(v, tmp, sizeof(float) * (size_t)n); }
static void rv_mesh(const ter_rec *T, rv_rec *R_, rv_stream *S, bool any, float water_y) {
    static const float AT[9] = { -1.3f, -1, -0.8f, -0.45f, 0, 0.45f, 0.8f, 1, 1.3f }; int per = arc_maxi((S->n - 2) / 32 + 1, 40);
    for (int a = 0; a < S->n - 1 && S->nmesh < 32; a += per) {
        int b = arc_mini(a + per, S->n - 1), rows = b - a + 1; arc_vertex *v = (arc_vertex *)arc__xalloc(sizeof(arc_vertex) * (size_t)rows * 9); uint32_t *ix = (uint32_t *)arc__xalloc(sizeof(uint32_t) * (size_t)(rows - 1) * 48); int ni = 0;
        for (int k = 0; k < rows; k++) {
            const rv_pt *q = &S->p[a + k], *u = &S->p[arc_maxi(a + k - 1, 0)], *w = &S->p[arc_mini(a + k + 1, S->n - 1)]; arc_v3 d = arc_v3_norm(arc_v3_sub(w->p, u->p)), side = arc_v3_norm(arc_v3_make(d.z, 0, -d.x)), up = arc_v3_norm(arc_v3_cross(d, side));
            for (int c = 0; c < 9; c++) {
                arc_vertex *o = &v[k * 9 + c]; arc_v3 p = arc_v3_madd(q->p, side, AT[c] * q->half); float dep = p.y - ter_height(T, p.x, p.z), mouth = any ? rv_ss(1.5f - (q->p.y - water_y) / q->depth) : 0; if (dep > 0.15f) dep += mouth * q->fade * arc_minf((dep - 0.15f) * 6, 0.8f);
                if (mouth > 0) dep *= 0.3f + 0.7f * q->fade;   /* (the sea or lake lies under the mouth: hide where it starts) */
                memset(o, 0, sizeof *o); o->px = p.x; o->py = p.y; o->pz = p.z; o->nx = up.x; o->ny = up.y; o->nz = up.z; o->u = AT[c] * q->half; o->v = q->t;
                uint32_t r = (uint32_t)(arc_clampf(dep * 0.5f, 0, 1) * 255), g = (uint32_t)(arc_clampf(q->fall, 0, 1) * 255), bl = (uint32_t)(arc_clampf(q->speed / 6, 0, 1) * 255), al = (uint32_t)(q->fade * 255); o->color = r | g << 8 | bl << 16 | al << 24;
            }
        }
        for (int k = 0; k + 1 < rows; k++) for (int c = 0; c < 8; c++) { uint32_t i = (uint32_t)(k * 9 + c); uint32_t t[6] = { i, i + 9, i + 1, i + 1, i + 9, i + 10 }; for (int e = 0; e < 6; e++) ix[ni++] = t[e]; }
        arc_mesh m = arc_mesh_create(v, rows * 9, ix, ni); arc_mesh_set_shader(m, R_->sh); arc_mesh_set_double_sided(m, true); arc_mesh_set_cast_shadow(m, false); S->mesh[S->nmesh++] = m; free(v); free(ix);
    }
}
arc_river arc_river_create(arc_terrain t, const arc_river_desc *desc) {
    arc_river none = { 0 }; ter_rec *T = ter_get(t); if (!T) return none;
    int slot = 0; while (slot < RV_MAX && g_rv[slot].used) slot++;
    if (slot == RV_MAX) { arc_log("arc_river_create: at most %d", RV_MAX); return none; }
    arc_river_desc d; memset(&d, 0, sizeof d); if (desc) d = *desc;
    int want = d.streams > 0 ? arc_mini(d.streams, RV_STREAMS) : 4, n = arc_clampi(arc_maxi(T->sx, T->sz), 33, 513); float size = arc_maxf(T->size_x, T->size_z), cx = T->size_x / (float)(n - 1), cz = T->size_z / (float)(n - 1), cell = arc_maxf(cx, cz), wide = d.width > 0 ? d.width : arc_clampf(size * 0.014f, 3, 12), least = arc_maxf(T->dx, T->dz) * 1.3f;
    size_t cells = (size_t)n * (size_t)n; float *h = (float *)arc__xalloc(sizeof(float) * cells), *len = (float *)arc__xalloc(sizeof(float) * cells); uint8_t *sea = (uint8_t *)arc__xalloc(cells); int *taken = (int *)arc__xalloc(sizeof(int) * cells); bool any = false;
    ld_work W; W.to = (int *)arc__xalloc(sizeof(int) * cells); W.order = (int *)arc__xalloc(sizeof(int) * cells); W.heap = (ld_node *)arc__xalloc(sizeof(ld_node) * cells); W.seen = (uint8_t *)arc__xalloc(cells); W.area = (float *)arc__xalloc(sizeof(float) * cells); W.tmp = NULL;
    for (size_t i = 0; i < cells; i++) { h[i] = ter_height(T, T->org.x + (float)(i % (size_t)n) * cx, T->org.z + (float)(i / (size_t)n) * cz); sea[i] = h[i] <= d.water_y; any = any || sea[i]; taken[i] = 0; }
    ld_drain(&W, h, sea, any, n, cell);
    rv_rec *R_ = &g_rv[slot]; memset(R_, 0, sizeof *R_); R_->used = true; R_->sh = arc_shader_create("river", RV_SHADER);
    if (d.shallow_rgb) arc_shader_set_color(R_->sh, "thin", d.shallow_rgb);
    if (d.deep_rgb) arc_shader_set_color(R_->sh, "thick", d.deep_rgb);
    float spring = size * size * 0.004f, short_ = d.min_length > 0 ? d.min_length : size * 0.14f, most = 1; int *way = (int *)arc__xalloc(sizeof(int) * cells);
    int top = arc_maxi(T->sx, T->sz) * 8; rv_pt *all = (rv_pt *)arc__xalloc(sizeof(rv_pt) * (size_t)top); float *a1 = (float *)arc__xalloc(sizeof(float) * (size_t)top), *a2 = (float *)arc__xalloc(sizeof(float) * (size_t)top), *px = (float *)arc__xalloc(sizeof(float) * cells), *pz = (float *)arc__xalloc(sizeof(float) * cells), *pa = (float *)arc__xalloc(sizeof(float) * cells);
    for (int s = 0; s < want; s++) {
        int best = -1; float far_ = short_; for (size_t k = 0; k < cells; k++) { int i = W.order[k], j = W.to[i]; len[i] = j == i || taken[i] ? 0 : len[j] + cell * ((i % n != j % n && i / n != j / n) ? 1.41421356f : 1.0f); if (W.area[i] >= spring && len[i] > far_) { far_ = len[i]; best = i; } }
        if (best < 0) break;
        int m = 0, i = best; for (;;) { way[m++] = i; if (W.to[i] == i || taken[i]) break; i = W.to[i]; }
        int joins = taken[i]; for (int k = 0; k < m; k++) if (!taken[way[k]]) taken[way[k]] = R_->n + 1;
        for (int k = 0; k < m; k++) { px[k] = T->org.x + (float)(way[k] % n) * cx; pz[k] = T->org.z + (float)(way[k] / n) * cz; pa[k] = k == m - 1 && m > 1 ? W.area[way[m - 2]] : W.area[way[k]]; }
        arc_v3 end = { px[m - 1], 0, pz[m - 1] }; float end_y = any ? d.water_y : -1e30f;
        if (joins) { const rv_stream *J = &R_->s[joins - 1]; float bd = 1e30f; for (int k = 0; k < J->n; k++) { float ex = J->p[k].p.x - px[m - 1], ez = J->p[k].p.z - pz[m - 1], q = ex * ex + ez * ez; if (q < bd) { bd = q; end = J->p[k].p; end_y = end.y; } } px[m - 1] = end.x; pz[m - 1] = end.z; }
        else if (any && m > 2) { float ex = px[m - 1] - px[m - 3], ez = pz[m - 1] - pz[m - 3], q = arc_maxf(arc_sqrtf(ex * ex + ez * ez), 1e-3f); for (int k = 0; k < 3; k++) { px[m] = px[m - 1] + ex / q * wide * 0.6f; pz[m] = pz[m - 1] + ez / q * wide * 0.6f; pa[m] = pa[m - 1]; m++; if ((size_t)m >= cells) break; } }   /* on into the sea, where it fades out */
        for (int r = 0; r < 3; r++) { rv_mean(px, len, m, 3); rv_mean(pz, len, m, 3); }
        /* a point about every cell */
        float step = arc_maxf(cell * 0.8f, 0.8f), carry = 0; int np = 0; for (int k = 0; k + 1 < m; k++) { float ex = px[k + 1] - px[k], ez = pz[k + 1] - pz[k], l = arc_sqrtf(ex * ex + ez * ez), at = carry; for (; at < l && np < top - 1; at += step) { rv_pt *q = &all[np++]; memset(q, 0, sizeof *q); q->p.x = px[k] + ex * at / l; q->p.z = pz[k] + ez * at / l; q->half = pa[k] + (pa[k + 1] - pa[k]) * at / l; } carry = at - l; }
        { rv_pt *q = &all[np++]; memset(q, 0, sizeof *q); q->p.x = px[m - 1]; q->p.z = pz[m - 1]; q->half = pa[m - 1]; }
        if (np < 8) continue;
        /* the level: a little below the ground, falling only, smooth, never below where it ends */
        for (int k = 0; k < np; k++) { a1[k] = ter_height(T, all[k].p.x, all[k].p.z); most = arc_maxf(most, all[k].half); }
        rv_mean(a1, a2, np, 2); for (int k = 0; k < np; k++) a1[k] = arc_maxf(arc_minf(a1[k] - 0.2f, k ? a1[k - 1] : 1e30f), end_y); rv_mean(a1, a2, np, 3);
        if (joins || any) a1[np - 1] = end_y;
        for (int k = 1; k < np; k++) a1[k] = arc_minf(a1[k], a1[k - 1]);
        /* the mouth of one that runs into the sea or a lake: level with it for its last stretch and wider, so the sea comes in to meet it and the river fades into it there */
        float beyond = wide * 1.8f, inlet = any && !joins ? arc_minf(wide * 6, (float)np * step * 0.4f) : 0, high = 0; if (inlet > 0) { high = a1[arc_clampi(np - 1 - (int)((beyond + inlet) / step), 0, np - 1)] - d.water_y; for (int k = 0; k < np; k++) { float u = ((float)(np - 1 - k) * step - beyond) / inlet; if (u < 1) a1[k] = arc_minf(a1[k], d.water_y + high * rv_ss((u - 0.5f) * 2)); } }
        rv_stream *S = &R_->s[R_->n++]; S->joins = joins != 0; S->n = np; S->p = (rv_pt *)arc__xalloc(sizeof(rv_pt) * (size_t)np); float t_ = 0;
        for (int k = 0; k < np; k++) {
            rv_pt *q = &S->p[k]; *q = all[k]; q->p.y = a1[k]; float w = arc_maxf(wide * (0.45f + 0.55f * arc_sqrtf(arc_minf(q->half / most, 1))), least); q->half = w * 0.5f * (0.5f + 0.5f * rv_ss((float)k * step / (wide * 3))); if (inlet > 0) q->half *= 1 + 0.9f * rv_ss(1.1f - ((float)(np - 1 - k) * step - beyond) / inlet); q->depth = d.depth > 0 ? d.depth : arc_clampf(w * 0.16f, 0.35f, 1.4f);
            int u = arc_maxi(k - 1, 0), v = arc_mini(k + 1, np - 1); float ex = all[v].p.x - all[u].p.x, ez = all[v].p.z - all[u].p.z, slope = (a1[u] - a1[v]) / arc_maxf(arc_sqrtf(ex * ex + ez * ez), 1e-3f);
            q->speed = arc_clampf(0.7f + 6 * arc_sqrtf(slope), 0.5f, 6); q->fall = arc_clampf((slope - 0.05f) * 3.2f, 0, 1); a2[k] = q->speed;
        }
        rv_mean(a2, a1, np, 4);
        for (int k = 0; k < np; k++) { rv_pt *q = &S->p[k]; q->speed = a2[k]; q->t = t_; t_ += step / a2[k]; float left = (float)(np - 1 - k) * step, on = rv_ss((float)k * step / 4); if (joins) { const rv_stream *J = &R_->s[joins - 1]; float bd = 1e30f, jh = 0; for (int e = 0; e < J->n; e++) { float gx = J->p[e].p.x - q->p.x, gz = J->p[e].p.z - q->p.z, g = gx * gx + gz * gz; if (g < bd) { bd = g; jh = J->p[e].half; } } q->fade = on * rv_ss((arc_sqrtf(bd) - jh * 0.35f) / (jh * 0.75f)); } else q->fade = on * (inlet > 0 ? rv_ss((left - beyond * 0.5f) / (inlet * 0.62f)) : 1.0f); }
        S->nbox = (np + RV_BOX - 1) / RV_BOX; S->box = (float (*)[4])arc__xalloc(sizeof(float) * 4 * (size_t)S->nbox);
        for (int b = 0; b < S->nbox; b++) { float *B = S->box[b]; B[0] = B[1] = 1e30f; B[2] = B[3] = -1e30f; for (int k = b * RV_BOX; k < arc_mini((b + 1) * RV_BOX + 1, np); k++) { const rv_pt *q = &S->p[k]; float r = q->half * 1.3f; B[0] = arc_minf(B[0], q->p.x - r); B[1] = arc_minf(B[1], q->p.z - r); B[2] = arc_maxf(B[2], q->p.x + r); B[3] = arc_maxf(B[3], q->p.z + r); } }
    }
    /* beds: for every sample of ground the stream whose edge is nearest (or that it is deepest in) */
    size_t gn = (size_t)T->sx * (size_t)T->sz; float *near_k = (float *)arc__xalloc(sizeof(float) * gn); const rv_pt **who = (const rv_pt **)arc__xalloc(sizeof(rv_pt *) * gn); for (size_t i = 0; i < gn; i++) near_k[i] = 1e30f;
    int i0 = T->sx, i1 = 0, j0 = T->sz, j1 = 0; float bank = arc_maxf(wide * 1.2f, 3 * arc_maxf(T->dx, T->dz));
    for (int s = 0; s < R_->n; s++) for (int k = 0; k < R_->s[s].n; k++) {
        const rv_pt *q = &R_->s[s].p[k]; float r = q->half + bank, fx = (q->p.x - T->org.x) / T->dx, fz = (q->p.z - T->org.z) / T->dz; int a = arc_maxi((int)(fx - r / T->dx), 0), b = arc_mini((int)(fx + r / T->dx) + 1, T->sx - 1), c = arc_maxi((int)(fz - r / T->dz), 0), e = arc_mini((int)(fz + r / T->dz) + 1, T->sz - 1);
        for (int j = c; j <= e; j++) for (int i = a; i <= b; i++) { float ex = ((float)i - fx) * T->dx, ez = ((float)j - fz) * T->dz, q1 = arc_sqrtf(ex * ex + ez * ez) - q->half; size_t o = (size_t)j * (size_t)T->sx + (size_t)i; if (q1 < near_k[o] && q1 < bank) { near_k[o] = q1; who[o] = q; i0 = arc_mini(i0, i); i1 = arc_maxi(i1, i); j0 = arc_mini(j0, j); j1 = arc_maxi(j1, j); } }
    }
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        size_t o = (size_t)j * (size_t)T->sx + (size_t)i; if (near_k[o] >= bank) continue;
        const rv_pt *q = who[o]; float now = T->h[o] + T->org.y, y, r = near_k[o] / q->half + 1;
        if (near_k[o] < 0) y = q->p.y - q->depth * (1 - r * r * 0.85f); else { float s = rv_ss(near_k[o] / bank), low = q->p.y + 0.06f + near_k[o] * 0.18f; y = arc_maxf(low + (now - low) * s, q->p.y + 0.05f * (1 - s) - (s > 0.6f ? 1e3f : 0)); }
        if (any && now < d.water_y) y = arc_minf(y, now);
        else if (any && q->p.y <= d.water_y + 0.15f && near_k[o] >= 0) y = arc_minf(y, now);   /* the mouth: no dams on the beach */
        T->h[o] = y - T->org.y;
    }
    free(near_k); free((void *)who);
    if (i1 >= i0) ter_update_area(T, i0, j0, i1, j1);
    int layer = d.layer > 0 ? d.layer : 1; if (d.layer >= 0 && layer < T->nlayers) { for (int s = 0; s < R_->n; s++) for (int k = 0; k < R_->s[s].n; k += 1) ter_paint(T, R_->s[s].p[k].p.x, R_->s[s].p[k].p.z, R_->s[s].p[k].half * 1.3f + 0.8f, layer, 0.75f); ter_splat_upload(T); }
    for (int s = 0; s < R_->n; s++) rv_mesh(T, R_, &R_->s[s], any, d.water_y);
    free(h); free(len); free(sea); free(taken); free(W.to); free(W.order); free(W.heap); free(W.seen); free(W.area); free(way); free(all); free(a1); free(a2); free(px); free(pz); free(pa);
    return (arc_river){ (uint32_t)slot + 1 };
}
void arc_river_destroy(arc_river r) {
    rv_rec *R_ = rv_get(r); if (!R_) return;
    for (int s = 0; s < R_->n; s++) { rv_stream *S = &R_->s[s]; for (int k = 0; k < S->nmesh; k++) arc_mesh_destroy(S->mesh[k]); free(S->p); free(S->box); }
    arc_shader_destroy(R_->sh); memset(R_, 0, sizeof *R_);
}
void arc_river_draw(arc_river r) { rv_rec *R_ = rv_get(r); if (R_) for (int s = 0; s < R_->n; s++) for (int k = 0; k < R_->s[s].nmesh; k++) arc_draw_mesh(R_->s[s].mesh[k], arc_m4_identity(), 0xFFFFFF); }
int arc_river_streams(arc_river r) { rv_rec *R_ = rv_get(r); return R_ ? R_->n : 0; }
int arc_river_points(arc_river r, int stream, arc_v3 *out, float *width, int max) {
    rv_rec *R_ = rv_get(r); if (!R_ || stream < 0 || stream >= R_->n) return 0;
    const rv_stream *S = &R_->s[stream]; for (int k = 0; k < S->n && k < max; k++) { if (out) out[k] = S->p[k].p; if (width) width[k] = S->p[k].half * 2; } return S->n;
}
bool arc_river_at(arc_river r, float x, float z, arc_water_spot *out) {
    const rv_rec *R_ = rv_get(r); if (!R_) return false;
    float best = 1; bool in = false; arc_water_spot o; memset(&o, 0, sizeof o);
    for (int s = 0; s < R_->n; s++) for (int b = 0; b < R_->s[s].nbox; b++) {
        const rv_stream *S = &R_->s[s]; const float *B = S->box[b]; if (x < B[0] || z < B[1] || x > B[2] || z > B[3]) continue;
        for (int k = b * RV_BOX; k < arc_mini((b + 1) * RV_BOX, S->n - 1); k++) {
            const rv_pt *p = &S->p[k], *q = p + 1; float ex = q->p.x - p->p.x, ez = q->p.z - p->p.z, l2 = arc_maxf(ex * ex + ez * ez, 1e-6f), u = arc_clampf(((x - p->p.x) * ex + (z - p->p.z) * ez) / l2, 0, 1), gx = p->p.x + ex * u - x, gz = p->p.z + ez * u - z, half = p->half + (q->half - p->half) * u, off = arc_sqrtf(gx * gx + gz * gz) / half; if (off >= best) continue;
            best = off; in = true; float sp = (p->speed + (q->speed - p->speed) * u) * (1 - 0.6f * off * off), l = arc_sqrtf(l2), fall = (p->p.y - q->p.y) / l; o.y = p->p.y + (q->p.y - p->p.y) * u; o.normal = arc_v3_norm(arc_v3_make(ex / l * fall, 1, ez / l * fall)); o.flow = arc_v3_make(ex / l * sp, -fall * sp, ez / l * sp);
        }
    }
    if (in && out) *out = o;
    return in;
}

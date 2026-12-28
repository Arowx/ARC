/* ARC 0.10.82 the sea: waves with a shape. arc_water.swell gives arc_draw_water's surface four long waves that run with wave_dir, smaller where the shore field
 * says it gets shallow, and breakers that follow the shore in. ARC__SEA_SRC (arc_internal.h) is the same in GLSL and HLSL; the software renderer and
 * arc_water_at use the functions here. w: arc__water_surf.w (see arc__pass.water): 68.. four waves { k x, k z, phase, height }, 84 { all heights, steepest
 * slope, where they fade out, 1 / over how far }, 88 { whitecaps, shore field on, breakers' wave number x reach, phase }.
 * Included after arc_phys.c: things float in it (arc_physics_float). */
static float se_ss(float a, float b, float x) { float t = arc_clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static float se_env(float d) { return se_ss(0, 0.3f, d) * (1 - se_ss(0.55f, 1, d)); }
static float se_texel(const arc__tex_rec *t, int x, int y) { const uint8_t *p = t->rgba + ((size_t)y * (size_t)t->w + (size_t)x) * 4; return ((float)p[0] * 256.0f + (float)p[1]) / 65535.0f; }
static float se_shd(const arc__water_surf *S, float x, float z) {   /* 0 at the shore .. 1 at the field's reach and beyond */
    const float *w = S->w; if (w[89] <= 0 || !S->shore) return 1;
    const arc__tex_rec *t = &arc__textures[S->shore]; float u = (x - w[60]) * w[62], v = (z - w[61]) * w[63]; if (!t->rgba || u < 0 || v < 0 || u > 1 || v > 1) return 1;
    float gx = u * (float)(t->w - 1), gz = v * (float)(t->h - 1); int x0 = arc_clampi((int)gx, 0, t->w - 1), y0 = arc_clampi((int)gz, 0, t->h - 1), x1 = arc_mini(x0 + 1, t->w - 1), y1 = arc_mini(y0 + 1, t->h - 1); gx -= (float)x0; gz -= (float)y0;
    float a = se_texel(t, x0, y0), b = se_texel(t, x1, y0), c = se_texel(t, x0, y1), d = se_texel(t, x1, y1); a += (b - a) * gx; c += (d - c) * gx; return a + (c - a) * gz;
}
static float se_far(const float *w, float dist) { return 1 - se_ss(0, 1, (dist - w[86]) * w[87]); }
float arc__sea_height(const arc__water_surf *S, float x, float z, float dist) {   /* above the level */
    const float *w = S->w; float h = 0, d = se_shd(S, x, z);
    for (int i = 0; i < 4; i++) { const float *q = w + 68 + i * 4; float p = 0.5f + 0.5f * arc_sinf(q[0] * x + q[1] * z + q[2]); h += q[3] * (2 * p * p - 0.75f) * se_far(w, dist * (1 + 0.9f * (float)i)); }
    h *= 0.05f + 0.95f * se_ss(0, 1, d);
    if (d < 1) { float p = 0.5f + 0.5f * arc_sinf(d * w[90] + w[91]); h += w[84] * 0.55f * se_env(d) * (2 * p * p - 0.75f) * se_far(w, dist); }
    return h;
}
void arc__sea_slope(const arc__water_surf *S, float x, float z, float dist, float out[4]) {   /* slope along x and z, 0..1 how much of a crest, 0..1 a breaker's */
    const float *w = S->w; float h = 0, d = se_shd(S, x, z), a = 0.05f + 0.95f * se_ss(0, 1, d); out[0] = out[1] = out[3] = 0;
    for (int i = 0; i < 4; i++) { const float *q = w + 68 + i * 4; float ph = q[0] * x + q[1] * z + q[2], p = 0.5f + 0.5f * arc_sinf(ph), f = q[3] * a * se_far(w, dist * (1 + 0.9f * (float)i)), g = f * 2 * p * arc_cosf(ph); h += f * (2 * p * p - 0.75f); out[0] += g * q[0]; out[1] += g * q[1]; }
    if (d < 1 && d > 0) {
        float ph = d * w[90] + w[91], p = 0.5f + 0.5f * arc_sinf(ph), en = se_env(d), f = w[84] * 0.55f * en * se_far(w, dist), e = 0.04f * w[59], g = f * 2 * p * arc_cosf(ph) * w[90] / (2 * e);
        h += f * (2 * p * p - 0.75f); out[0] += g * (se_shd(S, x + e, z) - se_shd(S, x - e, z)); out[1] += g * (se_shd(S, x, z + e) - se_shd(S, x, z - e)); out[3] = en * p * p * arc_minf(1, 0.35f + w[84]);   /* (small waves hardly break) */
    }
    out[2] = arc_clampf(h / (1.25f * w[84]), 0, 1);
}
/* how far along the ray (O, unit D) the waves are, or -1: steps no longer than the steepest wave allows, a little bolder far away */
float arc__sea_hit(const arc__water_surf *S, const float O[3], const float D[3]) {
    const float *w = S->w; float A = w[84], L = w[0], hi = L + 1.25f * A, lo = L - 0.75f * A, t = 0, dx = sqrtf(D[0] * D[0] + D[2] * D[2]), end = (w[86] + 1 / w[87]) / arc_maxf(dx, 1e-4f), t1; bool down = D[1] < -1e-5f;
    if (O[1] > hi) { if (!down) return -1; t = (hi - O[1]) / D[1]; } else if (O[1] <= L + arc__sea_height(S, O[0], O[2], 0)) return -1;
    float flat = down ? (L - O[1]) / D[1] : -1; if (t > end) return flat;
    t1 = down ? (lo - O[1]) / D[1] : (hi - O[1]) / arc_maxf(D[1], 1e-5f);
    for (int i = 0; i < 48; i++) {
        float g = O[1] + D[1] * t - L - arc__sea_height(S, O[0] + D[0] * t, O[2] + D[2] * t, t * dx); if (g < 0.002f + 0.0006f * t) return t;
        t += g / arc_maxf(w[85] * dx - D[1], 0.02f) * (1 + 0.003f * t); if (t > end) return flat > 0 ? arc_maxf(flat, end) : -1; if (t > t1) return down ? t1 : -1;
    }
    return down ? t : -1;
}
/* the waves' part of w (and the shore field, for a sea without foam lines) at a time; also all arc_water_at needs */
void arc__sea_fill(const arc_water *w, double time, arc__water_surf *S) {
    static const float LEN[4] = { 1, 0.62f, 0.41f, 0.27f }, SHARE[4] = { 0.5f, 0.27f, 0.15f, 0.08f }, TURN[4][2] = { { 1, 0 }, { 0.8829476f, 0.4694716f }, { 0.8191520f, -0.5735764f }, { 0.4694716f, 0.8829476f } };
    float *o = S->w, A = w->swell > 0 ? w->swell * 0.5f : 0, len = w->swell_length > 0 ? w->swell_length : 24, dx = w->wave_dir_x, dz = w->wave_dir_z, dl = arc_sqrtf(dx * dx + dz * dz), steep = 0;
    memset(o + 68, 0, sizeof(float) * 24); if (A <= 0) return;
    if (dl > 1e-6f) { dx /= dl; dz /= dl; } else { dx = 0.8f; dz = 0.6f; }
    for (int i = 0; i < 4; i++) {
        float k = ARC_TAU / (len * LEN[i]); double turn = fmod((double)arc_sqrtf(9.81f * k) * time, 6.283185307179586); float *q = o + 68 + i * 4;
        q[0] = (dx * TURN[i][0] - dz * TURN[i][1]) * k; q[1] = (dx * TURN[i][1] + dz * TURN[i][0]) * k; q[2] = (float)-turn; q[3] = A * SHARE[i]; steep += q[3] * k * 1.3f;
    }
    float ks = ARC_TAU / (len * 0.55f), reach = o[59]; steep += A * 0.55f * ks * 1.3f * (S->shore ? 1.0f : 0.0f);
    o[84] = A; o[85] = steep * 0.8f; o[86] = len * 14; o[87] = 1 / (len * 30); o[88] = arc_clampf(w->whitecaps, 0, 1); o[89] = S->shore ? 1.0f : 0.0f; o[90] = ks * reach; o[91] = (float)fmod((double)arc_sqrtf(9.81f * ks) * 0.7 * time, 6.283185307179586);
}
void arc_water_wind(arc_water *w, float speed) {
    if (!w) return;
    float v = arc_clampf(speed, 0, 40), s = 0.022f * v * arc_sqrtf(v); w->swell = arc_maxf(s, 0.02f); w->whitecaps = se_ss(5, 17, v); w->wave_strength = 0.2f + 0.3f * se_ss(0, 12, v);
}
static bool arc__water_inside(const arc_water *w, float x, float z) {
    if (w->radius > 0) { float dx = x - w->cx, dz = z - w->cz; return dx * dx + dz * dz <= w->radius * w->radius; }
    if (w->x0 == 0 && w->z0 == 0 && w->x1 == 0 && w->z1 == 0) return true;
    return x >= arc_minf(w->x0, w->x1) && x <= arc_maxf(w->x0, w->x1) && z >= arc_minf(w->z0, w->z1) && z <= arc_maxf(w->z0, w->z1);
}
bool arc_water_at(const arc_water *w, float x, float z, arc_water_spot *out) {
    arc_water_spot s; memset(&s, 0, sizeof s); s.normal.y = 1; bool in = w != NULL;
    if (w) {
        in = arc__water_inside(w, x, z);
        s.y = w->level;
        if (in && w->swell > 0) { arc__water_surf S; memset(&S, 0, sizeof S); arc__water_field(w, &S); arc__sea_fill(w, arc_time(), &S); float g[4]; s.y += arc__sea_height(&S, x, z, 0); arc__sea_slope(&S, x, z, 0, g); s.normal = arc_v3_norm(arc_v3_make(-g[0], 1, -g[1])); }
    }
    if (out) *out = s;
    return in;
}
arc_m4 arc_water_float(const arc_water *w, arc_v3 at, float yaw, float length, float width) {
    float s = arc_sinf(yaw), c = arc_cosf(yaw), l = length * 0.4f, b = width * 0.4f; arc_v3 f = arc_v3_make(s, 0, c), r = arc_v3_make(c, 0, -s); float y[4];
    for (int i = 0; i < 4; i++) { arc_v3 e = i < 2 ? arc_v3_scale(f, i ? -l : l) : arc_v3_scale(r, i == 3 ? -b : b); arc_water_spot q; arc_water_at(w, at.x + e.x, at.z + e.z, &q); y[i] = q.y; }
    if (l > 0) f.y = (y[0] - y[1]) / (2 * l);
    if (b > 0) r.y = (y[2] - y[3]) / (2 * b);
    f = arc_v3_norm(f); arc_v3 u = arc_v3_norm(arc_v3_cross(f, r)); r = arc_v3_cross(u, f);
    arc_m4 m = arc_m4_identity(); m.m[0] = r.x; m.m[1] = r.y; m.m[2] = r.z; m.m[4] = u.x; m.m[5] = u.y; m.m[6] = u.z; m.m[8] = f.x; m.m[9] = f.y; m.m[10] = f.z;
    m.m[12] = at.x; m.m[13] = (y[0] + y[1] + y[2] + y[3]) * 0.25f + at.y; m.m[14] = at.z; return m;
}
static void ph_hull_box(uint32_t id, arc_v3 *e, float *vol) { const ph_hull *H = ph_hull_get(id); arc_v3 m = { 0.01f, 0.01f, 0.01f }; for (int i = 0; i < H->nv; i++) { m.x = arc_maxf(m.x, fabsf(H->v[i].x)); m.y = arc_maxf(m.y, fabsf(H->v[i].y)); m.z = arc_maxf(m.z, fabsf(H->v[i].z)); } *e = m; *vol = H->vol; }
/* bodies in water. Each is a box of eight parts (its volume that of the real shape): a part under water pushes up with the weight of the water it takes the
   place of, along the surface's normal, and is held back by it. Only + - * / and arc_ functions: the same on every machine. */
void arc_physics_float(arc_physics h, const arc_water *w, arc_river rv) {
    ph_world *W = ph_get(h); float dt = arc_dt(); if (!W || dt <= 0) return;
    arc__water_surf S; memset(&S, 0, sizeof S); if (w) { arc__water_field(w, &S); arc__sea_fill(w, arc_time(), &S); }
    for (int i = 1; i < W->max_bodies; i++) {
        ph_body *b = ph_body_get(W, i); if (!b || b->type != ARC_BODY_DYNAMIC || b->inv_mass <= 0) continue;
        arc_v3 e = b->size; float vol;
        if (b->shape == ARC_SHAPE_SPHERE) { e.y = e.z = e.x; vol = 4.18879f * e.x * e.x * e.x; } else if (b->shape == ARC_SHAPE_CAPSULE) { vol = 3.14159265f * e.x * e.x * (2 * e.y + 1.333333f * e.x); e = arc_v3_make(e.x, e.y + e.x, e.x); }
        else if (b->shape == ARC_SHAPE_HULL) ph_hull_box(b->hull, &e, &vol); else vol = 8 * e.x * e.y * e.z;
        arc_v3 ax = ph_qrot(b->q, arc_v3_make(1, 0, 0)), ay = ph_qrot(b->q, arc_v3_make(0, 1, 0)), az = ph_qrot(b->q, arc_v3_make(0, 0, 1)); float hy = (fabsf(ax.y) * e.x + fabsf(ay.y) * e.y + fabsf(az.y) * e.z) * 0.5f, top = b->pos.y - hy * 2;
        if (w && !rv.id && top > w->level + S.w[84] * 1.25f) continue;
        float mass = 1 / b->inv_mass, buoy = arc_minf(1000 * vol / mass, 15), rise = arc_minf(1.1f * arc_sqrtf(9.81f * buoy / arc_maxf(hy * 4, 0.05f)), 0.35f / dt); bool still = S.w[84] <= 0;
        arc_v3 F = { 0, 0, 0 }, T = { 0, 0, 0 }; bool wet = false;
        for (int k = 0; k < 8; k++) {
            arc_v3 r = arc_v3_add(arc_v3_add(arc_v3_scale(ax, e.x * (k & 1 ? 0.5f : -0.5f)), arc_v3_scale(ay, e.y * (k & 2 ? 0.5f : -0.5f))), arc_v3_scale(az, e.z * (k & 4 ? 0.5f : -0.5f))), p = arc_v3_add(b->pos, r), n = { 0, 1, 0 }, flow = { 0, 0, 0 }; float y = -1e30f; arc_water_spot q;
            if (w && arc__water_inside(w, p.x, p.z)) { y = w->level; if (!still && p.y - hy < y + S.w[84] * 1.25f) { float g[4]; y += arc__sea_height(&S, p.x, p.z, 0); arc__sea_slope(&S, p.x, p.z, 0, g); n = arc_v3_norm(arc_v3_make(-g[0], 1, -g[1])); } }
            if (rv.id && arc_river_at(rv, p.x, p.z, &q) && q.y > y) { y = q.y; n = q.normal; flow = q.flow; }
            float in = arc_clampf((y - p.y + hy) / arc_maxf(hy * 2, 1e-4f), 0, 1); if (in <= 0) continue;
            wet = true; arc_v3 v = arc_v3_sub(arc_v3_add(b->vel, arc_v3_cross(b->w, r)), flow), f; float sp = arc_sqrtf(v.x * v.x + v.z * v.z), side = arc_minf(0.5f + 0.35f * sp, 0.35f / dt), m = mass * 0.125f * in;
            f = arc_v3_make(m * (9.81f * buoy * n.x - side * v.x), m * (9.81f * buoy * n.y - rise * v.y), m * (9.81f * buoy * n.z - side * v.z)); F = arc_v3_add(F, f); T = arc_v3_add(T, arc_v3_cross(r, f));
        }
        if (!wet && !b->awake && !still && arc__water_inside(w, b->pos.x, b->pos.z)) { b->awake = true; b->sleep_t = 0; }   /* asleep where the waves reach: the water may have gone from under it */
        if (!wet || (!b->awake && still && !rv.id)) continue;   /* (what has come to rest in still water stays asleep) */
        b->force = arc_v3_add(b->force, F); b->torque = arc_v3_add(b->torque, T); if (!still || rv.id) { b->awake = true; b->sleep_t = 0; }
    }
}

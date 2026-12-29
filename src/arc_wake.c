/* ARC 0.10.94 wakes: arc_wake_* , arc_water_splash. What a boat leaves on the water: a ribbon laid along its way, wide as the two waves its bow throws out,
 * that rides the sea's own waves and is drawn with a custom shader (foam that thins out into lace, churned water behind the stern); and spray, as particles.
 * uv: metres from the middle, behind the stern (0..1); colour: strength, age, half the width / 16. Looks only: never in saved states; a boat that
 * jumps starts a new wake. Included after arc_sea.c, arc_fx.c and arc_shader.c. */
#define WK_MAX 16
#define WK_PTS 96
#define WK_COLS 11
typedef struct { arc_v3 p, side; float str, born, run; } wk_pt;   /* p: the bow as it was there; str: how strong the wave was */
typedef struct { bool used, going; arc_wake_desc d; arc_mesh mesh; wk_pt pt[WK_PTS], now, was; int n; float t, run, acc, froth, rise; } wk_rec;
static wk_rec g_wk[WK_MAX]; static arc_shader g_wk_sh; static int g_wk_n;
static wk_rec *wk_get(arc_wake w) { return w.id && w.id <= WK_MAX && g_wk[w.id - 1].used ? &g_wk[w.id - 1] : NULL; }
static const char *WK_SHADER =
    "blend alpha;\nparam color white = #F8FCFD;\nparam color churned = #A8E2DE;\n"
    "void surface() {\n"
    "  float power = vcolor.r, age = vcolor.g, wide = vcolor.b * 16, x = abs(uv.x);\n"
    "  vec2 p = vec2(world_pos.x, world_pos.z);\n"
    "  float fine = noise(p * 9.0 + vec2(time * 0.35, 2)) * 0.55 + noise(p * 21.0) * 0.45;\n"
    "  float n = noise(p * 1.6) * 0.32 + noise(p * 4.2 + vec2(4, 9)) * 0.34 + fine * 0.34;\n"
    "  float thick = 0.16 + 0.5 * sqrt(age), off = (x - wide) / thick;\n"
    "  float arm = exp(-off * off) * (1 - smoothstep(0.05, 0.62, age));\n"
    "  float prop = 0.42 + 1.3 * sqrt(age);\n"
    "  float wash = (1 - smoothstep(prop * 0.45, prop * 1.15, x)) * uv.y * (1 - smoothstep(0.1, 1.0, age));\n"
    "  float lace = (1 - smoothstep(wide * 0.7, wide, x)) * uv.y * (1 - smoothstep(0.0, 0.8, age)) * 0.42;\n"
    "  float d = saturate(max(max(arm, wash), lace)) * power;\n"
    "  float foam = smoothstep(0.80 - d * 0.55, 1.10 - d * 0.50, n + 0.14);\n"
    "  base = mix(churned, white, foam);\n"
    "  normal = normalize(normal + vec3(n - 0.5, 0, noise(p * 3.7) - 0.5) * 0.5);\n"
    "  roughness = 0.75;\n"
    "  alpha = saturate(foam * (0.62 + 0.42 * fine) * smoothstep(0.03, 0.2, d) + wash * power * 0.3);\n"
    "}\n";
arc_wake arc_wake_create(const arc_wake_desc *desc) {
    arc_wake none = { 0 }; int s = 0; while (s < WK_MAX && g_wk[s].used) s++;
    if (s == WK_MAX) { arc_log("arc_wake_create: at most %d", WK_MAX); return none; }
    wk_rec *W = &g_wk[s]; memset(W, 0, sizeof *W); if (desc) W->d = *desc;
    if (W->d.length <= 0) W->d.length = 5;
    if (W->d.width <= 0) W->d.width = W->d.length * 0.35f;
    if (W->d.seconds <= 0) W->d.seconds = 12;
    if (W->d.spray <= 0) W->d.spray = W->d.spray < 0 ? 0.0f : 1.0f;
    if (!g_wk_n++) g_wk_sh = arc_shader_create("wake", WK_SHADER);
    arc_vertex *v = (arc_vertex *)arc__xalloc(sizeof(arc_vertex) * WK_PTS * WK_COLS); uint32_t *ix = (uint32_t *)arc__xalloc(sizeof(uint32_t) * (WK_PTS - 1) * (WK_COLS - 1) * 6); int ni = 0;
    memset(v, 0, sizeof(arc_vertex) * WK_PTS * WK_COLS); for (int i = 0; i < WK_PTS * WK_COLS; i++) v[i].ny = 1;
    for (int k = 0; k + 1 < WK_PTS; k++) for (int c = 0; c + 1 < WK_COLS; c++) { uint32_t i = (uint32_t)(k * WK_COLS + c), t[6] = { i, i + WK_COLS, i + 1, i + 1, i + WK_COLS, i + WK_COLS + 1 }; for (int e = 0; e < 6; e++) ix[ni++] = t[e]; }
    W->mesh = arc_mesh_create(v, WK_PTS * WK_COLS, ix, ni); free(v); free(ix); if (!W->mesh.id) { g_wk_n--; return none; }
    arc_mesh_set_shader(W->mesh, g_wk_sh); arc_mesh_set_double_sided(W->mesh, true); arc_mesh_set_cast_shadow(W->mesh, false); W->used = true; return (arc_wake){ (uint32_t)s + 1 };
}
void arc_wake_destroy(arc_wake w) { wk_rec *W = wk_get(w); if (!W) return; arc_mesh_destroy(W->mesh); W->used = false; if (!--g_wk_n) { arc_shader_destroy(g_wk_sh); g_wk_sh.id = 0; } }
void arc_wake_clear(arc_wake w) { wk_rec *W = wk_get(w); if (W) { W->n = 0; W->going = false; } }

/* ---- spray ---- */
static uint32_t wk_white(uint32_t rgb) {   /* particles are not lit: as bright as the sky and the sun are, in a few steps (each colour is an effect of its own) */
    float l = 0; for (int i = 0; i < 3; i++) l += (R.ambient[i] * 0.9f + R.light_col[i] * 0.55f) / 3; l = arc_clampf(ceilf(l * 6) / 6, 0.17f, 1);
    uint32_t o = 0; for (int i = 0; i < 24; i += 8) o |= (uint32_t)((float)((rgb >> i) & 255) * l) << i; return o ? o : 0x010101;
}
static void wk_spray(arc_v3 at, arc_v3 dir, arc_v3 with, int drops, int mist, float size) {   /* `with`: what they are carried along by */
    uint32_t rgb = wk_white(0xF4FAFC); size = arc_clampf(ceilf(size * 4) / 4, 0.25f, 3);
    const arc_fx drop = { .life = 0.75f, .life_var = 0.25f, .speed = 3.6f * sqrtf(size), .speed_var = 1.6f * sqrtf(size), .spread = 0.42f, .radius = 0.12f * size, .gravity = { 0, -9.8f, 0 }, .drag = 0.5f, .size = 0.075f, .size_end = 0.035f, .size_var = 0.5f, .color = rgb, .alpha = 0.9f, .alpha_end = 0.3f, .stretch = 0.03f };
    const arc_fx fog = { .life = 0.8f, .life_var = 0.3f, .speed = 1.5f * sqrtf(size), .speed_var = 0.7f, .spread = 0.6f, .radius = 0.18f * size, .gravity = { 0, -3.2f, 0 }, .drag = 1.6f, .size = 0.3f * size, .size_end = 1.15f * size, .size_var = 0.35f, .color = rgb, .alpha = 0.3f, .fade_in = 0.12f, .spin_var = 1.0f, .soft = 0.25f };
    int first = FX.count; if (drops > 0) arc_fx_burst(&drop, at, dir, drops); if (mist > 0) arc_fx_burst(&fog, at, dir, mist);
    for (int i = first; i < FX.count; i++) FX.p[i].v = arc_v3_add(FX.p[i].v, with);
}
void arc_water_splash(arc_v3 at, float size) {
    if (size <= 0) return;
    size = arc_minf(size, 3); wk_spray(at, arc_v3_make(0, 1, 0), arc_v3_make(0, 0, 0), 6 + (int)(26 * size), 2 + (int)(5 * size), size);
}

/* ---- the way it goes ---- */
static float wk_in(float v) { v = arc_clampf(v, 0, 1); return v * v * (3 - 2 * v); }
static void wk_push(wk_rec *W, wk_pt p) { if (W->n == WK_PTS - 1) { memmove(W->pt, W->pt + 1, sizeof(wk_pt) * (WK_PTS - 2)); W->n--; } W->pt[W->n++] = p; }   /* (one row is the bow itself) */
void arc_wake_tick(arc_wake w, const arc_water *water, arc_v3 at, float yaw, float speed) {
    wk_rec *W = wk_get(w); if (!W) return;
    float dt = arc_dt(), v = fabsf(speed), dir = speed < 0 ? -1.0f : 1.0f, L = W->d.length; arc_v3 f = arc_v3_make(arc_sinf(yaw) * dir, 0, arc_cosf(yaw) * dir), side = arc_v3_make(f.z, 0, -f.x), bow = arc_v3_madd(at, f, L * 0.44f); W->t += dt;
    float str = wk_in((v - 0.4f) / 4.6f); arc_water_spot q; if (!arc_water_at(water, bow.x, bow.z, &q)) str = 0;
    int old = 0; while (old < W->n && W->t - W->pt[old].born > W->d.seconds) old++;
    if (old) { memmove(W->pt, W->pt + old, sizeof(wk_pt) * (size_t)(W->n - old)); W->n -= old; }
    float gone = W->going ? arc_v3_len(arc_v3_make(bow.x - W->now.p.x, 0, bow.z - W->now.p.z)) : 0; bool jump = gone > 1 + v * dt * 4; if (jump || !W->going) gone = 0;
    if (jump && W->n) W->pt[W->n - 1].str = 0;   /* somewhere else at once, or it turned back: what is there stays, nothing joins the two */
    W->run += gone; wk_pt now = { bow, side, str, W->t, W->run }; W->was = W->going && !jump ? W->now : now; W->now = now; W->going = true;
    float step = arc_maxf(0.35f, W->d.seconds * v / (float)(WK_PTS - 6)); const wk_pt *last = W->n ? &W->pt[W->n - 1] : NULL;
    if (!last || jump) { if (str > 0) { now.str = 0; wk_push(W, now); } }
    else if (W->run - last->run >= step && (str > 0 || last->str > 0)) wk_push(W, now);
    /* spray off both sides of the bow, more when it meets a wave; froth behind the stern */
    if (str <= 0 || W->d.spray <= 0) { W->acc = W->froth = 0; W->rise = q.y; return; }
    float up = arc_clampf((q.y - W->rise) / dt, -2, 2), hit = 1 + 2.5f * arc_maxf(0, up) * str; W->rise = q.y; float big = arc_clampf(L / 5.6f, 0.4f, 3) * (0.55f + 0.45f * str);
    W->acc += dt * 260 * str * str * hit * W->d.spray; W->froth += dt * 50 * str * W->d.spray; arc_v3 with = arc_v3_scale(f, v * 0.62f);
    for (; W->acc >= 6; W->acc -= 6) { float s = FX.spawned_total & 8 ? -1.0f : 1.0f, back = (FX.spawned_total & 48) ? 0.12f : 0.22f; for (int k = 0; k < 2; k++, s = -s) wk_spray(arc_v3_add(arc_v3_make(at.x, q.y + 0.08f, at.z), arc_v3_add(arc_v3_scale(f, L * (0.44f - back)), arc_v3_scale(side, s * W->d.width * (0.2f + back * 1.4f)))), arc_v3_add(arc_v3_scale(side, s), arc_v3_make(-f.x * 0.25f, 0.75f + 0.25f * hit, -f.z * 0.25f)), with, 3, 1, big); }
    for (; W->froth >= 2; W->froth -= 2) { arc_v3 s = arc_v3_madd(at, f, -L * 0.54f); arc_water_spot b; arc_water_at(water, s.x, s.z, &b); s.y = b.y + 0.05f; wk_spray(s, arc_v3_make(-f.x * 0.7f, 0.8f, -f.z * 0.7f), arc_v3_scale(f, v * 0.25f), 2, 1, big * 0.7f); }
}
static void wk_row(const wk_rec *W, const arc__water_surf *S, const arc_water *water, bool waves, const wk_pt *p, float t, float run, arc_vertex *o) {
    float age = arc_clampf((t - p->born) / W->d.seconds, 0, 1), a = arc_maxf(0, t - p->born), back = arc_maxf(0, run - p->run), L = W->d.length, hull = (W->d.width * 0.5f + 0.16f * p->str * sqrtf(L / 5.6f)) * sqrtf(arc_clampf(back / (L * 0.42f), 0, 1)), half = arc_minf(hull + p->str * 1.7f * sqrtf(L / 5.6f) * 4.5f * (1 - expf(-a / 4.5f)), 15.9f);
    float past = wk_in((back - L * 0.86f) / (L * 0.25f)), X[WK_COLS] = { -half - 0.9f - age, -half - 0.12f, -half + 0.2f, -half * 0.6f, -half * 0.25f, 0, half * 0.25f, half * 0.6f, half - 0.2f, half + 0.12f, half + 0.9f + age }; if (half < 0.4f) { X[2] = -half * 0.8f; X[8] = half * 0.8f; }
    uint32_t col = (uint32_t)(p->str * 255) | (uint32_t)(age * 255) << 8 | (uint32_t)(half / 16 * 255) << 16 | 0xFF000000u;   /* (alpha would fade the pixel) */
    for (int c = 0; c < WK_COLS; c++) {
        float x = p->p.x + p->side.x * X[c], z = p->p.z + p->side.z * X[c], near_ = arc_maxf(0, 1 - fabsf(fabsf(X[c]) - half) / 0.6f), y = water->level + (waves ? arc__sea_height(S, x, z, 0) : 0) + 0.03f + 0.15f * p->str * near_ * (1 - age) * (1 - age);
        o[c] = (arc_vertex){ .px = x, .py = y, .pz = z, .ny = 1, .u = X[c], .v = past, .color = col };
    }
}
void arc_wake_draw(arc_wake w, const arc_water *water, float alpha) {
    wk_rec *W = wk_get(w); if (!W || !water || !W->n) return;
    static arc_vertex v[WK_PTS * WK_COLS]; arc__water_surf S; bool waves = water->swell > 0; float t = W->t - (1 - alpha) * arc_dt(), run = arc_lerpf(W->was.run, W->now.run, alpha); memset(&S, 0, sizeof S);
    if (waves) { arc__water_field(water, &S); arc__sea_fill(water, arc__draw_time(), &S); }
    wk_pt head = W->now; head.p = arc_v3_lerp(W->was.p, W->now.p, alpha); head.born = t; head.run = run; int n = 0;
    for (int i = 0; i < W->n; i++) if (W->pt[i].run <= run) wk_row(W, &S, water, waves, &W->pt[i], t, run, &v[n++ * WK_COLS]);
    if (W->pt[W->n - 1].str > 0 || head.str > 0) { if (W->run - W->pt[W->n - 1].run > 3 + W->d.seconds * 0.4f) head.str = 0; wk_row(W, &S, water, waves, &head, t, run, &v[n++ * WK_COLS]); }
    if (n < 2) return;
    for (int i = n; i < WK_PTS; i++) memcpy(&v[i * WK_COLS], &v[(n - 1) * WK_COLS], sizeof(arc_vertex) * WK_COLS);   /* what is left over is flat */
    arc_mesh_update(W->mesh, v, WK_PTS * WK_COLS); arc_draw_mesh(W->mesh, arc_m4_identity(), 0xFFFFFF);
}
int arc_wake_points(arc_wake w) { wk_rec *W = wk_get(w); return W ? W->n : 0; }

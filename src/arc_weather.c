/* ARC 0.10.77 weather: arc_weather_* on top of arc_set_day (sky and light), arc_set_wet_snow (ARC__WX_SRC in the mesh shaders), unlit see-through quads
 * (drops, flakes, splashes, bolts) and sounds made here. Everything that changes is in the game's arc_weather; the drops are worked out afresh each frame
 * from its clock and the camera, so nothing about them needs saving. Included after arc_gfx.c, arc_day.c, arc_fx.c, arc_terrain.c and arc_audio.c. */

void arc_set_wet_snow(float wet, float snow) {
    float *x = R.wx; memset(x, 0, sizeof R.wx); x[0] = arc_clampf(wet, 0, 1); x[1] = arc_clampf(snow, 0, 1); x[2] = (float)fmod(arc__draw_time(), 1024.0); x[5] = arc_clampf((x[0] - 0.35f) / 0.65f, 0, 1); x[6] = -1e6f;
    if (R.in_frame && R.pass_count) pass_copy_view(cur_pass());
}
static const arc_weather_look WX_KIND[ARC_WEATHER_COUNT] = {
    /*            clouds  rain   snow  wind   fog     lightning */
    /* clear */    { 0.18f, 0,     0,     2,     0,       0 },
    /* cloudy */   { 0.55f, 0,     0,     4,     0.001f,  0 },
    /* overcast */ { 1,     0,     0,     4,     0.003f,  0 },
    /* fog */      { 0.85f, 0,     0,     0.5f,  0.035f,  0 },
    /* drizzle */  { 0.9f,  0.25f, 0,     2,     0.006f,  0 },
    /* rain */     { 1,     0.65f, 0,     4,     0.007f,  0 },
    /* storm */    { 1,     1,     0,     11,    0.009f,  1 },
    /* snow */     { 0.95f, 0,     0.5f,  1.2f,  0.010f,  0 },
    /* blizzard */ { 1,     0,     1,     12,    0.030f,  0 } };
arc_weather_look arc_weather_preset(arc_weather_kind k) { return WX_KIND[k >= 0 && k < ARC_WEATHER_COUNT ? k : 0]; }
void arc_weather_change(arc_weather *w, arc_weather_kind k, float seconds) {
    if (!w) return;
    w->to = arc_weather_preset(k); w->left = arc_maxf(seconds, 0); if (w->left <= 0) w->now = w->to;
}
static float wx_rnd(uint32_t *s) { uint32_t x = *s ? *s : 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; *s = x; return (float)(x & 0xFFFFFFu) / 16777216.0f; }
static float wx_toward(float v, float to, float step) { return v < to ? arc_minf(v + step, to) : arc_maxf(v - step, to); }

int arc__wx_drops, arc__wx_rings;   /* drawn this frame (dump, tests) */
/* ---- sounds, made at the first use: mono, 22,050 a second ---- */
static struct { arc_sound rain, wind, boom[2]; arc_voice vr, vw; float ar, aw; uint64_t frame; bool made, drawn, mine; float flash; arc_weather_look now; float wet, white; } WX;
static float wx_noise(uint32_t *s) { return wx_rnd(s) * 2 - 1; }
static arc_sound wx_loop(float *f, int n, int fade) {   /* n samples kept; f has n + fade, the tail runs into the start */
    for (int i = 0; i < fade; i++) { float t = (float)i / (float)fade; f[i] = f[i] * sqrtf(t) + f[n + i] * sqrtf(1 - t); }
    float top = 1e-6f; for (int i = 0; i < n; i++) top = arc_maxf(top, fabsf(f[i]));
    int16_t *p = (int16_t *)arc__xalloc(sizeof(int16_t) * (size_t)n); for (int i = 0; i < n; i++) p[i] = (int16_t)(f[i] / top * 30000);
    arc_sound s = arc_sound_from_pcm(p, n, 22050); free(p); return s;
}
static void wx_sounds(void) {
    if (WX.made) return;
    WX.made = true; enum { SR = 22050, FADE = 8192 }; int n = SR * 8; uint32_t s = 77; float *f = (float *)arc__xalloc(sizeof(float) * (size_t)(n + FADE));
    float lo = 0, hi = 0, tick = 0;   /* rain: hiss without the lowest and highest, and single drops */
    for (int i = 0; i < SR * 4 + FADE; i++) { float x = wx_noise(&s); lo += (x - lo) * 0.45f; hi += (lo - hi) * 0.06f; if (wx_rnd(&s) < 0.006f) tick = wx_rnd(&s) * 1.6f; f[i] = (lo - hi) + tick * wx_noise(&s); tick *= 0.985f; }
    WX.rain = wx_loop(f, SR * 4, FADE);
    float a = 0, b = 0;               /* wind: noise through a narrow band that wanders, two slow waves that fit the loop */
    for (int i = 0; i < n + FADE; i++) { float t = (float)i / (float)n * ARC_TAU, c = 0.105f + 0.05f * sinf(t) + 0.03f * sinf(t * 3 + 1), x = wx_noise(&s); a += c * b; b += c * (x - a - b * 0.28f); f[i] = a * (0.6f + 0.4f * sinf(t * 2 + 2)); }
    WX.wind = wx_loop(f, n, FADE);
    for (int k = 0; k < 2; k++) {     /* thunder: a crack, then rolls of low noise */
        int m = SR * 5; float l1 = 0, l2 = 0, roll = 0;
        for (int i = 0; i < m; i++) {
            float t = (float)i / SR, x = wx_noise(&s); if (i % 1500 == 0) roll = arc_maxf(roll, wx_rnd(&s) * 1.5f * expf(-t * 0.4f)); roll *= 0.99985f; float cut = 0.02f + 0.25f * expf(-t * (k ? 2.0f : 7.0f)); l1 += (x - l1) * cut; l2 += (l1 - l2) * cut;
            f[i] = l2 * (roll + 1.6f * expf(-t * 2.2f)) * arc_minf(t * (k ? 6.0f : 120.0f), 1) * arc_minf((5 - t) * 1.5f, 1);
        }
        float top = 1e-6f; for (int i = 0; i < m; i++) top = arc_maxf(top, fabsf(f[i]));
        int16_t *p = (int16_t *)arc__xalloc(sizeof(int16_t) * (size_t)m); for (int i = 0; i < m; i++) p[i] = (int16_t)(tanhf(f[i] / top * 5) * 28000);   /* (squeezed: the rolls are heard after the crack) */
        WX.boom[k] = arc_sound_from_pcm(p, m, SR); free(p);
    }
    free(f);
}
static void wx_voice(arc_sound s, arc_voice *v, float *at, float to, bool inside) {
    *at += (to - *at) * 0.06f; if (to <= 0 && *at < 0.004f) *at = 0;
    if (*at <= 0) { if (v->id) arc_voice_stop(*v); v->id = 0; return; }
    if (!v->id || !arc_voice_playing(*v)) *v = arc_play_ex(s, *at, 0, 1, true);
    arc_voice_set_volume(*v, *at); arc_voice_set_lowpass(*v, inside ? 700.0f : 0);
}
static bool wx_inside(const arc_weather *w, arc_v3 p) {
    for (int i = 0; i < w->dry_count && i < 8; i++) { const arc_weather_box *b = &w->dry[i]; if (p.x > b->lo.x && p.y > b->lo.y && p.z > b->lo.z && p.x < b->hi.x && p.y < b->hi.y && p.z < b->hi.z) return true; }
    return false;
}
float arc_weather_flash(const arc_weather *w) {   /* three strokes in a third of a second */
    if (!w || w->strikes <= 0 || w->flash < 0) return 0;
    float t = w->strike_age; if (t > 0.6f) return 0;
    return arc_clampf((expf(-t * 14) + 0.8f * expf(-fabsf(t - 0.13f) * 30) + 0.5f * expf(-fabsf(t - 0.24f) * 25)) * (w->flash > 0 ? w->flash : 1), 0, 1);
}
void arc_weather_tick(arc_weather *w) {
    if (!w) return;
    float dt = arc_dt(), sp = dt * (w->speed > 0 ? w->speed : 1); w->time += (double)dt;
    if (w->left > 0) {
        float k = arc_minf(dt / w->left, 1), *a = &w->now.clouds; const float *b = &w->to.clouds; w->left = arc_maxf(w->left - dt, 0);
        for (int i = 0; i < 6; i++) a[i] = w->left <= 0 ? b[i] : a[i] + (b[i] - a[i]) * k;
    }
    float rain = arc_clampf(w->now.rain, 0, 1), snow = arc_clampf(w->now.snow, 0, 1);
    if (rain > 0) w->wet = wx_toward(w->wet, arc_minf(0.35f + rain, 1), sp * (0.015f + 0.04f * rain)); else w->wet = wx_toward(w->wet, w->white > 0 && snow <= 0 ? arc_minf(w->white * 2, 0.7f) : 0, sp / 90);
    if (snow > 0 && rain <= 0) w->white = wx_toward(w->white, 1, sp * snow / 45); else w->white = wx_toward(w->white, 0, sp * (0.01f + 0.05f * rain));
    if (w->strikes > 0) {
        float was = w->strike_age; w->strike_age += dt; float late = w->strike_far / 340;
        if (was < late && w->strike_age >= late) { w->thunders++; if (w->volume >= 0) { wx_sounds(); float v = (w->volume > 0 ? w->volume : 1); arc_play(WX.boom[w->strike_far > 700], v * arc_clampf(260 / w->strike_far + 0.25f, 0, 1), sinf(w->strike_dir) * 0.4f); } }
    }
    if (w->now.lightning > 0) {
        w->next_strike -= dt * arc_minf(w->now.lightning, 4);
        if (w->next_strike <= 0) {
            bool first = !w->seed; if (first) { w->seed = 0x2545F491u; for (int i = 0; i < 4; i++) wx_rnd(&w->seed); }
            w->next_strike = 5 + 9 * wx_rnd(&w->seed); if (first) return;   /* (never as soon as it is switched on) */
            w->strike_age = 0; w->strike_dir = wx_rnd(&w->seed) * ARC_TAU; w->strike_far = 150 + 1300 * wx_rnd(&w->seed) * wx_rnd(&w->seed); w->strikes++;
        }
    }
}

/* ---- what falls ---- */
static uint32_t wx_streak(void) {   /* a soft streak, and a ring for splashes */
    static arc_texture t; if (!t.id) { uint8_t p[8 * 32 * 4]; for (int y = 0; y < 32; y++) for (int x = 0; x < 8; x++) { float u = ((float)x + 0.5f) / 4 - 1, v = ((float)y + 0.5f) / 16 - 1, a = (1 - u * u) * (1 - v * v * v * v); uint8_t *o = p + (y * 8 + x) * 4; o[0] = o[1] = o[2] = 255; o[3] = (uint8_t)(a * 255); } t = arc_texture_create_ex(8, 32, p, ARC_TEX_SMOOTH); }
    return arc__fx_quad(t.id);
}
static uint32_t wx_ring(void) {
    static arc_texture t; if (!t.id) { uint8_t p[32 * 32 * 4]; for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { float u = ((float)x + 0.5f) / 16 - 1, v = ((float)y + 0.5f) / 16 - 1, r = sqrtf(u * u + v * v), a = arc_clampf(1 - fabsf(r - 0.78f) * 6, 0, 1); uint8_t *o = p + (y * 32 + x) * 4; o[0] = o[1] = o[2] = 255; o[3] = (uint8_t)(a * 255); } t = arc_texture_create_ex(32, 32, p, ARC_TEX_SMOOTH); }
    return arc__fx_quad(t.id);
}
static void wx_seg(uint32_t mesh, arc_v3 a, arc_v3 b, arc_v3 eye, float width, uint32_t rgb, float alpha, float glow, bool add) {
    arc_v3 d = arc_v3_sub(b, a), m = arc_v3_scale(arc_v3_add(a, b), 0.5f), f = arc_v3_norm(arc_v3_sub(eye, m)), s = arc_v3_cross(d, f); float l = arc_v3_len(s); if (l < 1e-6f) return;
    arc__draw_unlit(mesh, arc_m4_basis(m, arc_v3_scale(s, width / l), d, f), rgb, glow, add, alpha);
}
static float wx_h(uint32_t i, uint32_t k) { uint32_t h = (i * 73856093u) ^ (k * 19349663u); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (float)(h & 0xFFFFFFu) / 16777216.0f; }
static float wx_wrap(float v, float size) { v = fmodf(v, size); return v < 0 ? v + size : v; }
static void wx_fall(const arc_weather *w, float t, arc_v3 eye, uint32_t rgb, float px, bool snow) {
    float amount = arc_clampf(snow ? w->now.snow : w->now.rain, 0, 1); if (amount <= 0) return;
    int n = (int)((float)(w->max_drops > 0 ? arc_mini(w->max_drops, 20000) : 2500) * (snow ? 0.35f + 0.65f * amount : amount));
    float ang = w->wind_turn * ARC_PI / 180, wind = w->now.wind, wx = cosf(ang) * wind, wz = sinf(ang) * wind, B = snow ? 20.0f : 24.0f, H = snow ? 11.0f : 14.0f; uint32_t mesh = snow ? arc__fx_quad(0) : wx_streak(), ring = snow ? 0 : wx_ring();
    if (snow) { wx *= 0.75f; wz *= 0.75f; } else { wx *= 0.5f; wz *= 0.5f; }
    bool ter = w->terrain.id != 0; arc_v3 cx = arc__camera_axis(0), cy = arc__camera_axis(1), F = arc__camera_axis(2);
    for (int i = 0; i < n; i++) {
        uint32_t id = (uint32_t)i * 2u + (snow ? 1u : 0u); float v = snow ? 1.0f + 0.9f * wx_h(id, 3) + wind * 0.05f : 9.0f + 3 * wx_h(id, 3), ph = wx_h(id, 4) + t * v / H; uint32_t k = (uint32_t)(int64_t)floorf(ph) & 0xFFFFu; ph -= floorf(ph);   /* k: how often this one has fallen; a new place each time */
        float fall = ph * H / v;   /* seconds since it came in at the top */
        float x = wx_h(id, 5 + k * 3) * B + wx * fall, z = wx_h(id, 6 + k * 3) * B + wz * fall, y = eye.y + H * 0.62f - ph * H;
        if (snow) { float s = t * (0.7f + wx_h(id, 7)) + wx_h(id, 8) * 6.28f; x += sinf(s) * 0.35f; z += cosf(s * 0.8f) * 0.35f; }
        x = eye.x + wx_wrap(x - eye.x + B * 0.5f, B) - B * 0.5f; z = eye.z + wx_wrap(z - eye.z + B * 0.5f, B) - B * 0.5f;
        float g = ter ? arc_terrain_height(w->terrain, x, z) : w->floor_y; if (w->water) g = arc_maxf(g, w->water_y);
        arc_v3 p = arc_v3_make(x, y, z); float dx = x - eye.x, dz = z - eye.z, dy = y - eye.y, far_ = sqrtf(dx * dx + dy * dy + dz * dz), rim = arc_clampf((B * 0.5f - sqrtf(dx * dx + dz * dz)) / 2, 0, 1);   /* (no hard edge to the shower) */
        if (rim <= 0) continue;
        if (y < g) {   /* it has landed: a ring for a moment */
            float since = (g - y) / v; if (snow || since > 0.16f || wx_inside(w, arc_v3_make(x, g + 0.05f, z))) continue;
            float r = 0.02f + since * 0.5f; arc__wx_rings++; arc__draw_unlit(ring, arc_m4_basis(arc_v3_make(x, g + 0.02f, z), arc_v3_make(r * 2, 0, 0), arc_v3_make(0, 0, r * 2), arc_v3_make(0, 1, 0)), rgb, 0, false, (1 - since / 0.16f) * 0.45f * rim); continue;
        }
        if (far_ < 0.35f || wx_inside(w, p)) continue;
        arc__wx_drops++;
        if (snow) { float s = 0.022f + 0.03f * wx_h(id, 9), sh = arc_maxf(s, far_ * px * 1.3f); arc__draw_unlit(mesh, arc_m4_basis(p, arc_v3_scale(cx, sh), arc_v3_scale(cy, sh), F), rgb, 0, false, arc_minf(s / sh, 1) * 0.9f * rim); }
        else { float l = (0.028f + 0.02f * amount), s = 0.007f, sh = arc_maxf(s, far_ * px * 0.9f); arc_v3 a = arc_v3_make(p.x - wx * l, arc_minf(p.y + v * l, eye.y + H), p.z - wz * l); wx_seg(mesh, a, p, eye, sh, rgb, arc_minf(s / sh + 0.25f, 1) * 0.42f * rim, 0, false); }
    }
}
static void wx_bolt(const arc_weather *w, arc_v3 eye) {
    float f = arc_weather_flash(w); if (f <= 0.04f || w->strike_age > 0.34f) return;
    float D = arc_minf(110 + w->strike_far * 0.05f, R.last_cam.zfar > 0 ? R.last_cam.zfar * 0.8f : 150); arc_v3 p = arc_v3_make(eye.x + cosf(w->strike_dir) * D, eye.y + D * 0.62f, eye.z + sinf(w->strike_dir) * D), side = arc_v3_make(-sinf(w->strike_dir), 0, cosf(w->strike_dir));
    uint32_t mesh = wx_streak(), id = (uint32_t)w->strikes * 977u; float step = (p.y - eye.y + 12) / 15; arc_v3 fork = p; bool forked = false;
    for (int i = 0; i < 15; i++) {
        arc_v3 q = arc_v3_madd(arc_v3_make(p.x, p.y - step, p.z), side, (wx_h(id, (uint32_t)i) - 0.5f) * step * 1.7f); wx_seg(mesh, p, arc_v3_lerp(p, q, 1.12f), eye, D * 0.0032f, 0xE8ECFF, f, 4, true); wx_seg(mesh, p, arc_v3_lerp(p, q, 1.12f), eye, D * 0.02f, 0x8090FF, f * 0.25f, 1, true);
        if (!forked && i > 3 && wx_h(id, 40u + (uint32_t)i) < 0.35f) { forked = true; fork = q; float dir = wx_h(id, 60) < 0.5f ? -1.0f : 1.0f; for (int k = 0; k < 6; k++) { arc_v3 e = arc_v3_madd(arc_v3_make(fork.x, fork.y - step * 0.7f, fork.z), side, dir * step * (0.3f + wx_h(id, 70u + (uint32_t)k))); wx_seg(mesh, fork, arc_v3_lerp(fork, e, 1.1f), eye, D * 0.0018f, 0xD8DCFF, f, 3, true); fork = e; } }
        p = q;
    }
}
void arc_weather_draw(const arc_weather *w, const arc_day *day) {
    if (!w || !R.in_frame) return;
    float flash = arc_weather_flash(w), ang = w->wind_turn * ARC_PI / 180; arc_v3 eye = R.eye;
    if (WX.frame != arc__gfx_frame) arc__wx_drops = arc__wx_rings = 0;
    WX.frame = arc__gfx_frame; WX.drawn = WX.mine = true; WX.flash = flash; WX.now = w->now; WX.wet = w->wet; WX.white = w->white;
    arc_set_wind(w->wind_turn, w->now.wind);   /* 0.10.78 */
    if (day) {
        arc_day d = *day; d.clouds = arc_clampf(w->now.clouds, 0, 1); d.wind = (arc_v2){ cosf(ang) * w->now.wind * 0.006f, sinf(ang) * w->now.wind * 0.006f }; d.fog = arc_maxf(d.fog, w->now.fog); arc_set_day(&d);
        float dark = 1 - 0.32f * arc_clampf(w->now.rain, 0, 1); for (int i = 0; i < 3; i++) { R.day[20 + i] *= dark; R.day[24 + i] *= dark; }   /* rain clouds are darker */
        float gr = 0.8f * d.clouds * d.clouds, lum = R.ambient[0] * 0.3f + R.ambient[1] * 0.59f + R.ambient[2] * 0.11f, up = 1 + 0.4f * arc_clampf(w->white, 0, 1); for (int i = 0; i < 3; i++) R.ambient[i] = (R.ambient[i] + (lum - R.ambient[i]) * gr) * up;   /* clouds take the blue out of the shade, snow throws light back */
        if (flash > 0) { static const float C[3] = { 0.75f, 0.80f, 1 }; for (int i = 0; i < 3; i++) { R.ambient[i] += C[i] * flash * 0.55f; R.day[20 + i] += C[i] * flash * 0.6f; R.day[24 + i] += C[i] * flash * 0.5f; R.sky[i] += (C[i] - R.sky[i]) * flash * 0.4f; R.sky[4 + i] += (C[i] - R.sky[4 + i]) * flash * 0.35f; R.fog_col[i] = R.sky[4 + i]; } }
    }
    /* t runs on between ticks, for smooth drops on fast screens */
    float t = (float)fmod(fmax(w->time + ((double)arc__frame_alpha - 1) * (double)arc_dt(), 0), 3600.0);
    float *x = R.wx; memset(x, 0, sizeof R.wx); x[0] = arc_clampf(w->wet, 0, 1); x[1] = arc_clampf(w->white, 0, 1); x[2] = (float)fmod((double)t, 1024.0); x[4] = arc_clampf(w->now.rain * 1.4f, 0, 1); x[5] = arc_clampf((x[0] - 0.35f) / 0.65f, 0, 1); x[6] = w->water ? w->water_y : -1e6f;
    int nb = arc_clampi(w->dry_count, 0, 8); x[3] = (float)nb; for (int i = 0; i < nb; i++) { const arc_weather_box *b = &w->dry[i]; float *o = x + 8 + i * 8; o[0] = b->lo.x; o[1] = b->lo.y; o[2] = b->lo.z; o[4] = b->hi.x; o[5] = b->hi.y; o[6] = b->hi.z; }
    if (R.pass_count) pass_copy_view(cur_pass());
    /* drops take the colour of the air behind them */
    float c[3]; for (int i = 0; i < 3; i++) c[i] = arc_clampf(R.day[ARC__DAY_N * 4] > 0 ? R.sky[4 + i] * 0.75f + R.ambient[i] * 0.45f + 0.06f : 0.35f + R.ambient[i], 0, 1);
    uint32_t rain_rgb = day_rgb(c); for (int i = 0; i < 3; i++) c[i] = arc_clampf(c[i] * 1.25f + 0.05f, 0, 1);
    float px = fabsf(R.proj.m[5]) > 1e-6f ? 2.0f / (fabsf(R.proj.m[5]) * arc_maxf((float)arc_target_height(), 1)) : 0;
    wx_fall(w, t, eye, rain_rgb, px, false); wx_fall(w, t, eye, day_rgb(c), px, true); wx_bolt(w, eye);
    float vol = w->volume < 0 ? 0 : w->volume > 0 ? w->volume : 1; bool in = wx_inside(w, eye);
    if (vol > 0 && !WX.made && (w->now.rain > 0 || w->now.wind > 3)) wx_sounds();
    if (WX.made) { wx_voice(WX.rain, &WX.vr, &WX.ar, vol * sqrtf(arc_clampf(w->now.rain, 0, 1)) * (in ? 0.45f : 0.6f), in); wx_voice(WX.wind, &WX.vw, &WX.aw, vol * arc_clampf((w->now.wind - 3) / 11, 0, 1) * (in ? 0.3f : 0.6f), in); }
}
void arc__weather_frame(void) {   /* a frame starts: if the last one had no weather (a menu, another scene), its sounds and wet ground go */
    if (WX.mine && !WX.drawn) { memset(R.wx, 0, sizeof R.wx); WX.mine = false; }
    if (!WX.drawn && WX.made && (WX.ar > 0 || WX.aw > 0)) { wx_voice(WX.rain, &WX.vr, &WX.ar, 0, false); wx_voice(WX.wind, &WX.vw, &WX.aw, 0, false); }
    WX.drawn = false;
}
void arc__weather_json(arc_json *j) {   /* frame.weather */
    if (!WX.mine || WX.frame != arc__gfx_frame) return;
    arc_json_obj_k(j, "weather"); arc_json_num_k(j, "rain", WX.now.rain); arc_json_num_k(j, "snow", WX.now.snow); arc_json_num_k(j, "clouds", WX.now.clouds); arc_json_num_k(j, "wind", WX.now.wind); arc_json_num_k(j, "wet", WX.wet); arc_json_num_k(j, "white", WX.white);
    arc_json_num_k(j, "drops", arc__wx_drops); arc_json_num_k(j, "splashes", arc__wx_rings); arc_json_num_k(j, "flash", WX.flash); arc_json_end(j);
}

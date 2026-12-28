/* ARC 0.10.76 arc_set_day: the time of day -> where the sun and moon stand, the colours of the sky, the light and the clouds. The picture itself is drawn
 * by the sky shaders (ARC__DAY_SRC in arc_internal.h, day_sky in arc_soft.c). No state of its own: the same arc_day gives the same look. Included after
 * arc_gfx.c. */
#define DAY_KEYS 9
static const struct { float el; uint32_t top, hor, below, sun, amb, glow, lit, shade; } DAY_K[DAY_KEYS] = {   /* by the sun's height, degrees */
    /*  el       top       horizon   below     sunlight  ambient   glow      clouds: lit, in shade */
    { -90,  0x03050C, 0x080D1A, 0x04060A, 0x000000, 0x121826, 0x000000, 0x1C2434, 0x0A0E18 },
    { -14,  0x050917, 0x101A30, 0x060910, 0x000000, 0x141B2A, 0x000000, 0x1E2638, 0x0C101C },
    {  -7,  0x0E1838, 0x3A3A58, 0x12131C, 0x000000, 0x20263A, 0x5A2C1C, 0x54425A, 0x1E2034 },
    {  -2,  0x1E2F5C, 0x94685F, 0x2A2428, 0x000000, 0x34364C, 0x9A4A20, 0xD07A5C, 0x463C54 },
    {   2,  0x2F4B80, 0xD69A72, 0x3C3432, 0x6A3214, 0x464452, 0x9A5420, 0xFFA870, 0x6A586A },
    {   8,  0x3F6BA6, 0xDDBE9A, 0x4C4840, 0xD08848, 0x565866, 0x5A3A18, 0xFFD6A8, 0x8C8490 },
    {  20,  0x3F78BC, 0xBFD0DC, 0x585850, 0xFFDDB0, 0x626C7C, 0x1C140A, 0xFFF4E4, 0xA8B0BE },
    {  45,  0x3070C0, 0xB4D0E8, 0x5C6058, 0xFFF3DE, 0x687486, 0x000000, 0xFFFFFF, 0xB2BCCA },
    {  90,  0x2868BC, 0xB0D0EC, 0x5E635A, 0xFFF8EA, 0x6C788A, 0x000000, 0xFFFFFF, 0xB6C0CE } };
typedef struct { arc_day_look l; float c[8][3]; arc_v3 pole; float turn, el, clear; } day_full;   /* c: the columns of DAY_K */
static float day_or(float v, float def) { return v == 0 ? def : v < 0 ? 0 : v; }
static uint32_t day_rgb(const float c[3]) {
    uint32_t o = 0; for (int i = 0; i < 3; i++) o = o << 8 | (uint32_t)(arc_clampf(c[i], 0, 1) * 255.0f + 0.5f);
    return o;
}
static void day_work(const arc_day *d, day_full *F) {
    memset(F, 0, sizeof *F); float hour = fmodf(d->hour, 24.0f); if (!(hour >= 0)) hour += 24; if (!(hour >= 0 && hour <= 24)) hour = 0;   /* (NaN too) */
    float a = (hour - 12) * ARC_PI / 12, nh = arc_clampf(d->noon_height > 0 ? d->noon_height : 55, 5, 90) * ARC_PI / 180, tr = d->turn * ARC_PI / 180, ct = cosf(tr), st = sinf(tr);
    arc_v3 s = arc_v3_make(-sinf(a), cosf(a) * sinf(nh), -cosf(a) * cosf(nh)), p = arc_v3_make(0, cosf(nh), sinf(nh));   /* the pole: what the sun's path turns about */
    s = arc_v3_make(s.x * ct + s.z * st, s.y, s.z * ct - s.x * st); p = arc_v3_make(p.x * ct + p.z * st, p.y, p.z * ct - p.x * st);
    F->l.sun_dir = s; F->l.moon_dir = arc_v3_scale(s, -1); F->pole = p; F->turn = -a; F->el = asinf(arc_clampf(s.y, -1, 1)) * 180 / ARC_PI;
    int k = 0; while (k < DAY_KEYS - 2 && F->el > DAY_K[k + 1].el) k++;
    float t = arc_clampf((F->el - DAY_K[k].el) / (DAY_K[k + 1].el - DAY_K[k].el), 0, 1);
    const uint32_t *A = &DAY_K[k].top, *B = &DAY_K[k + 1].top;
    for (int c = 0; c < 8; c++) { float x[4], y[4]; arc__unpack_rgb(A[c], x); arc__unpack_rgb(B[c], y); for (int i = 0; i < 3; i++) F->c[c][i] = x[i] + (y[i] - x[i]) * t; }
    /* clouds: thin ones leave the light alone; a closed cover takes most of the sun, greys the sky and evens things out */
    float cl = arc_clampf(d->clouds, 0, 1), over = arc_clampf((cl - 0.3f) / 0.7f, 0, 1); over = over * over * (3 - 2 * over); F->clear = 1 - over;
    for (int c = 0; c < 2; c++) { float *x = F->c[c], g = (x[0] * 0.3f + x[1] * 0.5f + x[2] * 0.2f) * (c ? 0.85f : 1.05f); for (int i = 0; i < 3; i++) x[i] += (g - x[i]) * over * 0.85f; }
    for (int i = 0; i < 3; i++) { F->c[5][i] *= 1 - over; F->c[3][i] *= 1 - 0.82f * over; }
    { float *x = F->c[6], *y = F->c[7], g = (x[0] + x[1] + x[2]) / 3 * 0.72f; for (int i = 0; i < 3; i++) { x[i] += (g - x[i]) * over; y[i] *= 1 - 0.35f * over; } }
    /* the light: the sun, or the moon once the sun gives none */
    float night = arc_clampf((3 - F->el) / 8, 0, 1); night = night * night * (3 - 2 * night); F->l.night = night;
    float ns = 1 + (day_or(d->night, 1) - 1) * night, sun = day_or(d->sun, 1) * ns, amb = day_or(d->ambient, 1) * ns, L[3];
    bool moonlight = F->el < -2; arc_v3 ld = moonlight ? F->l.moon_dir : s;
    if (moonlight) { float full = arc_clampf(1 - d->moon, 0, 1), m = arc_clampf((-F->el - 2) / 8, 0, 1) * (0.15f + 0.85f * full) * (1 - 0.8f * over); L[0] = 0.20f * m; L[1] = 0.27f * m; L[2] = 0.42f * m; }
    else for (int i = 0; i < 3; i++) L[i] = F->c[3][i];
    for (int i = 0; i < 3; i++) { L[i] *= sun; F->c[4][i] *= amb; }
    float low = 0.1045f; if (ld.y < low) { float h = sqrtf(ld.x * ld.x + ld.z * ld.z), w = h > 1e-6f ? sqrtf(1 - low * low) / h : 0; ld = arc_v3_make(ld.x * w, low, ld.z * w); }   /* 6 degrees: no endless shadows */
    F->l.light_dir = arc_v3_norm(ld); F->l.light = day_rgb(L); F->l.ambient = day_rgb(F->c[4]); F->l.top = day_rgb(F->c[0]); F->l.horizon = F->l.fog = day_rgb(F->c[1]); F->l.below = day_rgb(F->c[2]);
}
arc_day_look arc_day_now(const arc_day *d) { static const arc_day none; day_full F; day_work(d ? d : &none, &F); return F.l; }
static arc_day g_day;   /* (for the frame dump) */
void arc_set_day(const arc_day *d) {
    static const arc_day none; if (!d) d = &none;
    day_full F; day_work(d, &F); const arc_day_look *l = &F.l; float *y = R.day, over = 1 - F.clear; g_day = *d;
    arc_set_light(l->light_dir, l->light, l->ambient); if (d->fog > 0) arc_set_fog_exp(l->fog, d->fog);
    arc_set_sky_ex(l->top, l->horizon, l->below);
    double t = arc__draw_time(); bool still = d->wind.x == 0 && d->wind.y == 0; float wx = still ? 0.02f : d->wind.x, wz = still ? 0.01f : d->wind.y, high = arc_clampf(F.el / 25, 0, 1);
    y[0] = l->sun_dir.x; y[1] = l->sun_dir.y; y[2] = l->sun_dir.z; y[3] = arc_clampf((-3 - F.el) / 9, 0, 1) * day_or(d->stars, 1) * F.clear;
    float dim = 1 - 0.9f * over; y[4] = dim; y[5] = dim * (0.62f + 0.34f * high); y[6] = dim * (0.30f + 0.56f * high); y[7] = 0.020f;
    y[8] = l->moon_dir.x; y[9] = l->moon_dir.y; y[10] = l->moon_dir.z; y[11] = 0.026f;
    float mb = (0.35f + 0.65f * l->night) * dim; y[12] = 0.95f * mb; y[13] = 0.94f * mb; y[14] = 0.86f * mb; y[15] = arc_clampf(d->moon, 0, 1) * ARC_PI;
    for (int i = 0; i < 3; i++) { y[16 + i] = F.c[5][i]; y[20 + i] = F.c[6][i]; y[24 + i] = F.c[7][i]; }
    y[19] = arc_clampf(d->clouds, 0, 1); y[23] = 2.2f * (d->cloud_scale > 0 ? d->cloud_scale : 1); y[27] = 0.001f;   /* (a pixel's angle: day_passes) */
    y[28] = (float)fmod(-t * (double)wx, 4096.0) + 31.7f; y[29] = (float)fmod(-t * (double)wz, 4096.0) + 12.1f; y[30] = F.turn; y[31] = (float)fmod(t, 1024.0);
    y[32] = F.pole.x; y[33] = F.pole.y; y[34] = F.pole.z; y[35] = 0; y[36] = 1;
    if (R.in_frame && R.pass_count) pass_copy_view(cur_pass());
}
void arc__day_json(arc_json *j) {   /* frame.day */
    const arc__pass *q = NULL; for (int i = 0; i < R.pass_count && !q; i++) if (R.passes[i].clear && R.passes[i].day[ARC__DAY_N * 4] > 0) q = &R.passes[i];
    if (!q) return;
    arc_day_look l = arc_day_now(&g_day); arc_json_obj_k(j, "day"); arc_json_num_k(j, "hour", g_day.hour); arc_json_num_k(j, "clouds", g_day.clouds); arc_json_num_k(j, "sun_y", l.sun_dir.y); arc_json_num_k(j, "night", l.night);
    arc_json_end(j);
}

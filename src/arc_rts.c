/* ARC 0.10.36 RTS screen helpers (request #37): box and click selection, the drag rectangle, bars over units, the
   minimap. Selection is local UI (it becomes the game's commands), but the _ex forms take an explicit camera so a
   tick picks the same units in a replay. Bars and the minimap are 2D (hidden by `hud off`), batched with the rest of
   the frame's 2D: TEX_WHITE quads share one draw call. Included after arc_gfx.c and arc_rig.c (uses their statics). */

static struct { int bars, bars_on, mm, mm_dots; float mm_rect[4], mm_view[8]; bool mm_view_ok; } RTSF;
void arc__rts_frame_reset(void) { memset(&RTSF, 0, sizeof RTSF); }

/* ---- selection ---- */
static float sel_radius_px(arc_m4 vp, float vw, float vh, arc_v3 p, float r, arc_v2 s) {
    if (!(r > 0)) return 0;
    float best = 0;
    arc_v3 off[3] = { { r, 0, 0 }, { 0, 0, r }, { 0, r, 0 } };
    for (int k = 0; k < 3; k++) {
        arc_v2 q; if (!to_screen_vp(vp, vw, vh, arc_v3_add(p, off[k]), &q)) continue;
        float dx = q.x - s.x, dy = q.y - s.y, d = sqrtf(dx * dx + dy * dy);
        if (d > best) best = d;
    }
    return best;
}
static int sel_box_vp(arc_m4 vp, float vw, float vh, float ox, float oy, arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max) {
    float x0 = a.x < b.x ? a.x : b.x, x1 = a.x < b.x ? b.x : a.x, y0 = a.y < b.y ? a.y : b.y, y1 = a.y < b.y ? b.y : a.y;
    int k = 0;
    for (int i = 0; i < n; i++) {
        arc_v2 s; if (!to_screen_vp(vp, vw, vh, pos[i], &s)) continue;
        float rp = sel_radius_px(vp, vw, vh, pos[i], radius ? radius[i] : 0, s);
        s.x += ox; s.y += oy;
        float cx = s.x < x0 ? x0 : s.x > x1 ? x1 : s.x, cy = s.y < y0 ? y0 : s.y > y1 ? y1 : s.y;
        float dx = s.x - cx, dy = s.y - cy;
        if (dx * dx + dy * dy > rp * rp) continue;
        if (k < max && out) out[k] = i;
        k++;
    }
    return k;
}
static int sel_pick_ray(arc_v3 o, arc_v3 d, const arc_v3 *pos, const float *radius, int n) {
    float L = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z); if (L < 1e-9f) return -1;
    d = arc_v3_scale(d, 1.0f / L);
    int best = -1; float bt = 0;
    for (int i = 0; i < n; i++) {
        arc_v3 w = arc_v3_sub(pos[i], o);
        float t = w.x * d.x + w.y * d.y + w.z * d.z; if (t <= 0) continue;
        float d2 = w.x * w.x + w.y * w.y + w.z * w.z - t * t, r = radius ? radius[i] : 0.5f;
        if (d2 > r * r) continue;
        if (best < 0 || t < bt) { best = i; bt = t; }
    }
    return best;
}
/* the camera last drawn with: inside a frame the current view, between frames last frame's viewport under the box */
static bool sel_view(arc_v2 at, arc_m4 *vp, float *vw, float *vh, float *ox, float *oy, arc_m4 *ivp, arc_v2 *local) {
    *ox = *oy = 0;
    if (!R.in_frame && R.vpl_count) {
        arc_v2 l; int i = arc_viewport_at(at, &l);
        if (i < 0) return false;
        *vp = R.vpl[i].vp; *ivp = R.vpl[i].ivp; *vw = (float)R.vpl[i].w; *vh = (float)R.vpl[i].h; *ox = (float)R.vpl[i].x; *oy = (float)R.vpl[i].y;
        if (local) *local = l;
        return true;
    }
    *vp = R.view_proj; *ivp = R.inv_view_proj; *vw = (float)arc_target_width(); *vh = (float)arc_target_height();
    if (local) *local = at;
    return true;
}
int arc_select_box(arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max) {
    arc_m4 vp, ivp; float vw, vh, ox, oy;
    arc_v2 mid = arc_v2_make((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    if (!pos || n <= 0 || !sel_view(mid, &vp, &vw, &vh, &ox, &oy, &ivp, NULL)) return 0;
    return sel_box_vp(vp, vw, vh, ox, oy, a, b, pos, radius, n, out, max);
}
int arc_select_box_ex(const arc_camera *c, float view_w, float view_h, arc_v2 a, arc_v2 b, const arc_v3 *pos, const float *radius, int n, int *out, int max) {
    if (!c || !pos || n <= 0) return 0;
    return sel_box_vp(arc_camera_view_proj(c, view_w, view_h), view_w, view_h, 0, 0, a, b, pos, radius, n, out, max);
}
int arc_select_pick(arc_v2 px, const arc_v3 *pos, const float *radius, int n) {
    arc_m4 vp, ivp; float vw, vh, ox, oy; arc_v2 l;
    if (!pos || n <= 0 || !sel_view(px, &vp, &vw, &vh, &ox, &oy, &ivp, &l)) return -1;
    arc_v3 o, d; ray_ivp(ivp, vw, vh, l, &o, &d);
    return sel_pick_ray(o, d, pos, radius, n);
}
int arc_select_pick_ex(const arc_camera *c, float view_w, float view_h, arc_v2 px, const arc_v3 *pos, const float *radius, int n) {
    if (!c || !pos || n <= 0) return -1;
    arc_v3 o, d; arc_camera_ray(c, view_w, view_h, px, &o, &d);
    return sel_pick_ray(o, d, pos, radius, n);
}
void arc_draw_select_box(arc_v2 a, arc_v2 b, uint32_t rgb) {
    float x0 = a.x < b.x ? a.x : b.x, x1 = a.x < b.x ? b.x : a.x, y0 = a.y < b.y ? a.y : b.y, y1 = a.y < b.y ? b.y : a.y;
    rgb &= 0xFFFFFF;
    g_fr_kind = 1; fr_quad(false, x0, y0, x1 - x0, y1 - y0, rgb, 0); g_fr_kind = 0;
    quad(TEX_WHITE, x0, y0, x1, y0, x1, y1, x0, y1, 0, 0, 1, 1, 0x30000000u | rgb);
    float w = x1 - x0, h = y1 - y0;
    quad(TEX_WHITE, x0, y0, x1, y0, x1, y0 + 1, x0, y0 + 1, 0, 0, 1, 1, rgb);
    quad(TEX_WHITE, x0, y1 - 1, x1, y1 - 1, x1, y1, x0, y1, 0, 0, 1, 1, rgb);
    if (h > 2) {
        quad(TEX_WHITE, x0, y0 + 1, x0 + 1, y0 + 1, x0 + 1, y1 - 1, x0, y1 - 1, 0, 0, 1, 1, rgb);
        quad(TEX_WHITE, x1 - 1, y0 + 1, x1, y0 + 1, x1, y1 - 1, x1 - 1, y1 - 1, 0, 0, 1, 1, rgb);
    }
    (void)w;
}

/* ---- bars ---- */
void arc_draw_bars(const arc_bar *bars, int n, float width_px, float height_px, float lift) {
    if (!bars || n <= 0) return;
    if (!(width_px > 0)) width_px = 24;
    if (!(height_px > 0)) height_px = 4;
    float tw = (float)arc_target_width(), th = (float)arc_target_height(), hw = width_px * 0.5f;
    RTSF.bars += n;
    for (int i = 0; i < n; i++) {
        arc_v2 s; arc_v3 p = bars[i].pos; p.y += lift;
        if (!arc_world_to_screen(p, &s)) continue;
        float x0 = s.x - hw, y0 = s.y - height_px, x1 = s.x + hw, y1 = s.y;
        if (x1 < -1 || y1 < -1 || x0 > tw + 1 || y0 > th + 1) continue;
        RTSF.bars_on++;
        float f = bars[i].fill < 0 ? 0 : bars[i].fill > 1 ? 1 : bars[i].fill;
        quad(TEX_WHITE, x0 - 1, y0 - 1, x1 + 1, y0 - 1, x1 + 1, y1 + 1, x0 - 1, y1 + 1, 0, 0, 1, 1, 0xB0101010u);
        if (f > 0) { float xf = x0 + width_px * f; quad(TEX_WHITE, x0, y0, xf, y0, xf, y1, x0, y1, 0, 0, 1, 1, bars[i].rgb & 0xFFFFFF); }
    }
}

/* ---- minimap ---- */
static arc_v2 mm_px(const arc_minimap *m, float x, float y, float w, float h, float wx, float wz) {
    float sx = m->x1 != m->x0 ? (wx - m->x0) / (m->x1 - m->x0) : 0, sz = m->z1 != m->z0 ? (wz - m->z0) / (m->z1 - m->z0) : 0;
    return arc_v2_make(x + sx * w, y + sz * h);
}
static arc_v2 mm_clamp(arc_v2 p, float x, float y, float w, float h) {
    p.x = p.x < x ? x : p.x > x + w ? x + w : p.x; p.y = p.y < y ? y : p.y > y + h ? y + h : p.y; return p;
}
void arc_draw_minimap(const arc_minimap *m, float x, float y, float w, float h) {
    if (!m || w <= 0 || h <= 0) return;
    if (m->ground.id) { int tw = 0, th = 0; arc_texture_size(m->ground, &tw, &th); arc_draw_texture_ex(m->ground, 0, 0, (float)tw, (float)th, x, y, w, h, 0, 0, 0, 0xFFFFFF); }
    else quad(TEX_WHITE, x, y, x + w, y, x + w, y + h, x, y + h, 0, 0, 1, 1, 0x1C2418);
    if (m->fog.id) {   /* multiplied over the map: white = seen */
        int tw = 0, th = 0; arc_texture_size(m->fog, &tw, &th);
        arc_blend old = arc_get_blend(); arc_set_blend(ARC_BLEND_MULTIPLY);
        arc_draw_texture_ex(m->fog, 0, 0, (float)tw, (float)th, x, y, w, h, 0, 0, 0, 0xFFFFFF);
        arc_set_blend(old);
    }
    float dp = m->dot_px > 0 ? m->dot_px : 3.0f, hd = dp * 0.5f;
    int shown = 0;
    for (int i = 0; m->dots && i < m->ndots; i++) {
        arc_v2 p = mm_px(m, x, y, w, h, m->dots[i].x, m->dots[i].z);
        if (p.x < x || p.y < y || p.x > x + w || p.y > y + h) continue;
        uint32_t c = m->dot_rgb ? m->dot_rgb[i] & 0xFFFFFF : 0xFFFFFF;
        quad(TEX_WHITE, p.x - hd, p.y - hd, p.x + hd, p.y - hd, p.x + hd, p.y + hd, p.x - hd, p.y + hd, 0, 0, 1, 1, c);
        shown++;
    }
    RTSF.mm = 1; RTSF.mm_dots += shown;
    RTSF.mm_rect[0] = x; RTSF.mm_rect[1] = y; RTSF.mm_rect[2] = w; RTSF.mm_rect[3] = h;
    if (m->rig) {   /* the view on the ground: the four screen corners' rays meet the target's height */
        arc_camera c = arc_cam_rig_camera(m->rig);
        float vw = (float)arc_width(), vh = (float)arc_height(), gy = m->rig->target_now.y, zfar = c.zfar > 0 ? c.zfar : 500.0f;   /* (not "far": a macro on Windows) */
        arc_v2 corner[4] = { { 0, 0 }, { vw, 0 }, { vw, vh }, { 0, vh } }, q[4];
        for (int k = 0; k < 4; k++) {
            arc_v3 o, d; arc_camera_ray(&c, vw, vh, corner[k], &o, &d);
            float t = d.y < -1e-4f ? (gy - o.y) / d.y : zfar;
            if (t > zfar) t = zfar;
            arc_v3 g = arc_v3_add(o, arc_v3_scale(d, t));
            q[k] = mm_clamp(mm_px(m, x, y, w, h, g.x, g.z), x, y, w, h);
            RTSF.mm_view[k * 2] = q[k].x; RTSF.mm_view[k * 2 + 1] = q[k].y;
        }
        for (int k = 0; k < 4; k++) arc_draw_line2d(q[k].x, q[k].y, q[(k + 1) & 3].x, q[(k + 1) & 3].y, 1.0f, 0xFFFFFF);
        RTSF.mm_view_ok = true;
    }
    uint32_t bc = 0x808890;
    quad(TEX_WHITE, x - 1, y - 1, x + w + 1, y - 1, x + w + 1, y, x - 1, y, 0, 0, 1, 1, bc);
    quad(TEX_WHITE, x - 1, y + h, x + w + 1, y + h, x + w + 1, y + h + 1, x - 1, y + h + 1, 0, 0, 1, 1, bc);
    quad(TEX_WHITE, x - 1, y, x, y, x, y + h, x - 1, y + h, 0, 0, 1, 1, bc);
    quad(TEX_WHITE, x + w, y, x + w + 1, y, x + w + 1, y + h, x + w, y + h, 0, 0, 1, 1, bc);
}
bool arc_minimap_to_world(const arc_minimap *m, float x, float y, float w, float h, arc_v2 px, arc_v3 *out) {
    if (!m || w <= 0 || h <= 0 || px.x < x || px.y < y || px.x > x + w || px.y > y + h) return false;
    if (out) *out = arc_v3_make(m->x0 + (px.x - x) / w * (m->x1 - m->x0), 0, m->z0 + (px.y - y) / h * (m->z1 - m->z0));
    return true;
}

void arc__rts_json(arc_json *j) {   /* inside frame */
    if (RTSF.bars) { arc_json_obj_k(j, "bars"); arc_json_int_k(j, "count", RTSF.bars); arc_json_int_k(j, "on_screen", RTSF.bars_on); arc_json_end(j); }
    if (RTSF.mm) {
        arc_json_obj_k(j, "minimap");
        arc_json_arr_k(j, "rect"); for (int k = 0; k < 4; k++) arc_json_num(j, (int)RTSF.mm_rect[k]); arc_json_end(j);
        arc_json_int_k(j, "dots", RTSF.mm_dots);
        if (RTSF.mm_view_ok) {
            arc_json_arr_k(j, "view");
            for (int k = 0; k < 4; k++) { arc_json_arr(j); arc_json_num(j, (int)RTSF.mm_view[k * 2]); arc_json_num(j, (int)RTSF.mm_view[k * 2 + 1]); arc_json_end(j); }
            arc_json_end(j);
        }
        arc_json_end(j);
    }
}

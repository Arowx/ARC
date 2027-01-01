/* ARC 0.11.3: drawing quality. Level 0 draws everything as the game asked; each level above it draws the screen's 3D into fewer pixels (scaled up; the
 * 2D, text and UI keep every pixel) and leaves out what costs most. arc_set_quality_auto looks at the time between frames and picks the level: the rule
 * alone, with no clock or screen of its own, is arc_quality_rule.h (tests/test_v1103_quality.c plays slow phones to it).
 * Included by arc_gfx.c. Nothing here changes the game: ticks, replays and matches never see the level. */

static const float QL_SCALE[ARC_QUALITY_LEVELS] = { 1, 0.85f, 0.7f, 0.6f, 0.5f };

#include "arc_quality_rule.h"

static struct { bool on, forced, seen3d; int level; qa_state a; int w, h; bool plain, scaled; } Q = {
#if defined(__ANDROID__) && !defined(ARC_HEADLESS_ONLY)
    true, false, false, 0, { 0, ARC_QUALITY_LEVELS - 1, 1000.0f / 60, 0, { 0 }, 0, -1, 0, 0, 15, 60, false, false, 0, 0, 0, 0 }, 0, 0, false, false   /* a phone finds its own level */
#else
    false, false, false, 0, { 0 }, 0, 0, false, false
#endif
};
static void q_set(int level) { Q.on = false; Q.level = arc_clampi(level, 0, ARC_QUALITY_LEVELS - 1); }
static void q_auto(float fps, int lowest) { qa_reset(&Q.a, Q.level, lowest > 0 ? lowest : ARC_QUALITY_LEVELS - 1, fps); Q.on = true; Q.level = Q.a.level; }
void arc_set_quality(int level) { if (!Q.forced) q_set(level); }
void arc_set_quality_auto(float fps, int lowest) { if (!Q.forced) q_auto(fps, lowest); }
int arc_quality(void) { return Q.level; }
bool arc_quality_is_auto(void) { return Q.on; }
void arc__quality_force(const char *v) { Q.forced = true; if (!strcmp(v, "auto")) q_auto(0, 0); else q_set(atoi(v)); }   /* --quality N|auto: the game's own calls no longer count */
void arc__quality_frame(double seconds, double now) {   /* a window's drawn frame */
    if (!Q.on) return;
    if (!Q.seen3d) { Q.a.n = 0; return; }            /* a menu, a 2D game: nothing here would help */
    float ms = (float)(seconds * 1000.0); if (!qa_step(&Q.a, ms, now)) return;
    Q.level = Q.a.level; printf("ARC quality %d (frames took %.1f ms)\n", Q.level, (double)Q.a.took); fflush(stdout);
}
static int q_shadow_res(int res) { return Q.level >= 3 ? arc_maxi(res / 2, arc_mini(res, 512)) : res; }
static float q_shadow_soft(float s) { return Q.level >= 2 ? 0 : s; }
static float q_haze_steps(float n) { return Q.level >= 4 ? 8 : Q.level >= 3 ? arc_maxf(n * 0.5f, 8) : n; }
static void post_pack(const arc_post *q, float *out);
static bool q_resident(int pass);   /* does it draw from arc_instances? */
/* the frame's passes are complete: how big the screen's 3D is drawn, and without what */
static void quality_passes(void) {
    Q.w = R.w; Q.h = R.h; Q.plain = Q.scaled = false; Q.seen3d = false; bool any = false, post = false, under = false, late = false;
    for (int i = 0; i < R.pass_count; i++) {
        arc__pass *p = &R.passes[i]; bool d3 = p->inst_count || p->imm_count || p->line_count || p->ltri_count || p->water; if (d3) Q.seen3d = true;
        if (!d3 && q_resident(i)) d3 = Q.seen3d = true;
        if (Q.level >= 2) p->post[ARC__POST_SSAO] = 0; else if (Q.level == 1 && p->post[ARC__POST_SSAO] > 0) p->post[ARC__POST_SSAO_HALF] = 1;   /* 0.11.5 */
        if (p->target) continue;
        if (p->post[ARC__POST_ON] > 0) post = true;
        if (d3) { any = true; if (under) late = true; }
        if (p->b2_count) under = true;
    }
    if (!Q.level || !any || arc__gfx == &arc__backend_soft || (!post && late)) return;   /* (late: 2D behind 3D, a painted background, and no post effects: the order would change) */
    float k = QL_SCALE[Q.level]; Q.w = arc_maxi((int)((float)R.w * k + 0.5f) & ~1, 16); Q.h = arc_maxi((int)((float)R.h * k + 0.5f) & ~1, 16); Q.scaled = true; Q.plain = !post;
    for (int i = 0; i < R.pass_count; i++) {
        arc__pass *p = &R.passes[i]; if (p->target) continue;
        if (Q.plain) { post_pack(NULL, p->post); p->post[ARC__POST_ON] = p->post[ARC__POST_EXPOSURE] = 1; p->post[ARC__POST_LINEAR] = 0; }
        if (arc__msaa >= 2 && p->post[ARC__POST_TAA] <= 0 && p->post[ARC__POST_PIXELATE] <= 1) p->post[ARC__POST_FXAA] = 1;   /* instead of several samples a pixel */
    }
}
void arc__quality_json(arc_json *j) {   /* frame.quality */
    if (!Q.on && !Q.level) return;
    arc_json_obj_k(j, "quality"); arc_json_int_k(j, "level", Q.level); arc_json_bool_k(j, "auto", Q.on); arc_json_arr_k(j, "scene"); arc_json_int(j, Q.w); arc_json_int(j, Q.h); arc_json_end(j); arc_json_end(j);
}

/* ARC sample (0.10.64): a cast of characters. An orc, a goblin and a knight, whose own files hold no animations at all, use the
   moves of a fourth character's skeleton (moves.arca: idle, walk, build). The walk moves them (root motion), so their feet stay
   where they are put down, at any size and through every start and stop; F switches to the old way, one speed for all, and the
   feet skate (the number shows by how much). In the middle, one toy head drawn as three copies, each with a face of its own.
   F feet   SPACE walk or stop   B build   1-6 expression   T talk.   Agent commands: feet, go, build, face NAME, talk. */
#include "../../include/arc.h"
#include <string.h>

#define WALKERS 3
#define FACES 3
typedef struct { arc_animator an; arc_v3 pos; float yaw; arc_v3 planted; int foot; float slid; } Walker;
typedef struct { float want[8], now[8], blink, talk; } Face;   /* (only for the eye: nothing here decides anything) */
typedef struct { Walker w[WALKERS]; Face f[FACES]; bool go, build, skate; int tick; } Game;
static Game G;
static const char *const WHO[WALKERS] = { "orc", "goblin", "knight" };
static const float TALL[WALKERS] = { 2.2f, 1.2f, 1.7f }, RING[WALKERS] = { 5.2f, 3.4f, 4.3f };
static const char *const SHAPE[8] = { "smile", "frown", "angry", "sad", "surprised", "oh", "jaw_open", "brows_up" };
static arc_mesh body[WALKERS], head[FACES], stand; static arc_anim rig[WALKERS]; static arc_anim_graph graph[WALKERS];
static int P_GO, P_BUILD, FOOT[WALKERS][2], TOE[WALKERS][2]; static float speed[WALKERS];

static const char *asset(const char *name, const char *ext) {
    static const char *const base[] = { "samples/cast/assets/", "../samples/cast/assets/", "assets/" };
    for (int i = 0; i < 3; i++) { const char *p = arc_fmt("%smeshes/%s.%s", base[i], name, ext); if (arc_file_exists(p)) return p; }
    return arc_fmt("meshes/%s.%s", name, ext);
}
static void init(void) {
    arc_anim moves = arc_anim_load(asset("moves", "arca"));
    arc_anim_root_motion(moves, "walk", ARC_ROOT_FEET);               /* a walk on the spot: its speed is read off the feet */
    for (int i = 0; i < WALKERS; i++) {
        body[i] = arc_mesh_load(asset(WHO[i], "arcm")); rig[i] = arc_anim_load(asset(WHO[i], "arca"));
        arc_anim_add_clips(rig[i], moves, NULL, NULL);                /* every move, for this body (and how far it walks) */
        arc_anim_graph g = graph[i] = arc_anim_graph_create(rig[i]); P_GO = arc_anim_graph_param(g, "go", ARC_ANIM_FLOAT); P_BUILD = arc_anim_graph_param(g, "build", ARC_ANIM_FLOAT);
        int idle = arc_anim_graph_state(g, "idle", arc_anim_find(rig[i], "idle"), 1, true), walk = arc_anim_graph_state(g, "walk", arc_anim_find(rig[i], "walk"), 1, true), build = arc_anim_graph_state(g, "build", arc_anim_find(rig[i], "build"), 1, true);
        arc_anim_graph_when(g, arc_anim_graph_transition(g, idle, walk, 0.25f, -1), P_GO, ARC_ANIM_GT, 0.5f); arc_anim_graph_when(g, arc_anim_graph_transition(g, idle, build, 0.25f, -1), P_BUILD, ARC_ANIM_GT, 0.5f);
        arc_anim_graph_when(g, arc_anim_graph_transition(g, walk, idle, 0.25f, -1), P_GO, ARC_ANIM_LT, 0.5f); arc_anim_graph_when(g, arc_anim_graph_transition(g, build, idle, 0.25f, -1), P_BUILD, ARC_ANIM_LT, 0.5f);
        arc_animator_init(&G.w[i].an, g, idle); G.w[i].foot = -1; speed[i] = arc_anim_walk_speed(rig[i], arc_anim_find(rig[i], "walk")) * TALL[i];
        float a = (float)i * 2.1f; G.w[i].pos = arc_v3_make(arc_sinf(a) * RING[i], 0, arc_cosf(a) * RING[i]); G.w[i].yaw = a + ARC_PI * 0.5f;
        const char *side[2] = { "Left", "Right" };
        for (int k = 0; k < 2; k++) { FOOT[i][k] = arc_anim_joint(rig[i], arc_fmt("mixamorig:%sFoot", side[k])); TOE[i][k] = arc_anim_joint(rig[i], arc_fmt("mixamorig:%sToeBase", side[k])); if (TOE[i][k] < 0) TOE[i][k] = FOOT[i][k]; }
    }
    head[0] = arc_mesh_load(asset("face", "arcm")); for (int i = 1; i < FACES; i++) head[i] = arc_mesh_copy(head[0]);
    stand = arc_mesh_cylinder(0x6A5040, 28); G.go = true; G.f[0].want[0] = 1; G.f[1].want[2] = 1; G.f[2].want[4] = 1;
}
static void face_set(int which, const char *name) { for (int k = 0; k < 8; k++) G.f[which].want[k] = !strcmp(name, SHAPE[k]) ? 1.0f : 0; }

static void walk(int i) {
    Walker *w = &G.w[i]; arc_animator_set(&w->an, P_GO, G.go && !G.build ? 1.0f : 0.0f); arc_animator_set(&w->an, P_BUILD, G.build ? 1.0f : 0.0f); arc_animator_update(&w->an, arc_dt());
    if (G.skate) { if (!strcmp(arc_animator_state_name(&w->an), "walk")) { w->pos.x += arc_sinf(w->yaw) * 1.4f * arc_dt(); w->pos.z += arc_cosf(w->yaw) * 1.4f * arc_dt(); } }   /* the old way */
    else arc_travel_apply(w->an.travel, TALL[i], &w->pos, &w->yaw);
    /* steer round the ring, as fast as it is walking */
    float d = sqrtf(w->pos.x * w->pos.x + w->pos.z * w->pos.z), want = arc_atan2f(w->pos.x, w->pos.z) + ARC_PI * 0.5f + arc_clampf((d - RING[i]) * 0.8f, -1, 1), turn = want - w->yaw;
    while (turn > ARC_PI) turn -= 2 * ARC_PI;
    while (turn < -ARC_PI) turn += 2 * ARC_PI;
    float v = arc_v3_len(w->an.travel.move) * TALL[i]; if (G.skate) v = 1.4f * arc_dt();
    w->yaw += arc_clampf(turn, -v, v);
    /* how much the standing foot has slid, cm a second */
    arc_pose p; arc_animator_pose(&w->an, &p); arc_m4 at = arc_m4_trs_y(w->pos, w->yaw, arc_v3_make(TALL[i], TALL[i], TALL[i])); int low = arc_pose_joint_pos(&p, FOOT[i][0]).y < arc_pose_joint_pos(&p, FOOT[i][1]).y ? 0 : 1; arc_v3 toe = arc_m4_mul_point(at, arc_pose_joint_pos(&p, TOE[i][low]));
    if (low == w->foot) w->slid += (arc_v3_dist(arc_v3_make(toe.x, w->planted.y, toe.z), w->planted) * 100 / arc_dt() - w->slid) * 0.02f;
    w->foot = low; w->planted = toe;
}
static void face(int i) {
    static const float RATE = 6; Face *f = &G.f[i]; float dt = arc_dt(), t = (float)G.tick * dt;
    f->talk = fmaxf(0, f->talk - dt); f->blink -= dt; if (f->blink < -0.16f) f->blink = arc_rand_rangef(1.5f, 4.5f);
    for (int k = 0; k < 8; k++) {
        float want = f->want[k]; if (f->talk > 0 && k == 6) want = fmaxf(0, arc_sinf(t * 23) * 0.5f + arc_sinf(t * 9.1f) * 0.4f); if (f->talk > 0 && k == 5) want = fmaxf(want * 0.4f, arc_sinf(t * 7) * 0.6f);
        f->now[k] += (want - f->now[k]) * arc_clampf(dt * (f->talk > 0 ? 25 : RATE), 0, 1); arc_mesh_set_morph(head[i], SHAPE[k], f->now[k]);
    }
    arc_mesh_set_morph(head[i], "blink", f->blink < 0 ? 1 - fabsf(f->blink + 0.08f) / 0.08f : 0);
    arc_v3 to = G.w[i].pos; float side = arc_clampf((to.x - ((float)i - 1) * 1.7f) * 0.35f, -1, 1); if (to.z < 0) side *= 0.3f;   /* it watches one of the walkers */
    arc_mesh_set_morph(head[i], "look_left", side); arc_mesh_set_morph(head[i], "look_down", to.z > 1 ? 0.6f : 0);
}
static void tick(void) {
    G.tick++;
    if (arc_key_pressed(ARC_KEY_F)) G.skate = !G.skate;
    if (arc_key_pressed(ARC_KEY_SPACE)) { G.go = !G.go; G.build = false; }
    if (arc_key_pressed(ARC_KEY_B)) G.build = !G.build;
    if (arc_key_pressed(ARC_KEY_T)) for (int i = 0; i < FACES; i++) G.f[i].talk = 2.5f + (float)i * 0.7f;
    for (int k = 0; k < 6; k++) if (arc_key_pressed(ARC_KEY_1 + k)) face_set(1, SHAPE[k]);
    for (int i = 0; i < WALKERS; i++) walk(i);
    for (int i = 0; i < FACES; i++) face(i);
}
static void draw(float alpha) {
    (void)alpha; arc_camera cam = { { 0, 5.0f, 10.5f }, { 0, 0.9f, 0 }, { 0, 1, 0 }, 0.72f, 0, 0.1f, 100 }; arc_set_camera(&cam);
    arc_set_sky(0x4878B8, 0xC8D8E8); arc_set_light(arc_v3_make(0.5f, 1, 0.7f), 0xFFF0DC, 0x586478); arc_set_shadows(arc_v3_make(0, 0, 0), 10, 1024);
    for (int z = -8; z < 8; z++) for (int x = -10; x < 10; x++) arc_draw_box(arc_v3_make((float)x, -0.1f, (float)z), arc_v3_make((float)x + 1, 0, (float)z + 1), (x + z) & 1 ? 0x7C9468 : 0x6E8860);
    for (int i = 0; i < FACES; i++) {
        float x = ((float)i - 1) * 1.7f; arc_draw_mesh(stand, arc_m4_trs_y(arc_v3_make(x, 0.38f, 0), 0, arc_v3_make(0.5f, 0.8f, 0.5f)), 0xFFFFFF); arc_draw_mesh(head[i], arc_m4_trs_y(arc_v3_make(x, 0.55f, 0), (1 - (float)i) * 0.12f, arc_v3_make(1.25f, 1.25f, 1.25f)), 0xFFFFFF);
    }
    for (int i = 0; i < WALKERS; i++) { arc_pose p; arc_animator_pose(&G.w[i].an, &p); arc_draw_mesh_posed(body[i], arc_m4_trs_y(G.w[i].pos, G.w[i].yaw, arc_v3_make(TALL[i], TALL[i], TALL[i])), 0xFFFFFF, rig[i], &p); }
    arc_draw_rect(0, 0, 960, 62, 0x18202C);
    arc_draw_textf(12, 10, 2, 0xFFFFFF, "feet slide cm/s: orc %.0f goblin %.0f knight %.0f  %s", G.w[0].slid, G.w[1].slid, G.w[2].slid, G.skate ? "ONE SPEED" : "FROM THE WALK");
    arc_draw_text(12, 36, 2, 0xC0CCDC, "F feet  SPACE walk/stop  B build  1-6 expression  T talk");
}
static void dump(arc_json *j) {
    arc_json_bool_k(j, "skate", G.skate);
    for (int i = 0; i < WALKERS; i++) { arc_json_num_k(j, arc_fmt("%s_slide", WHO[i]), G.w[i].slid); arc_json_num_k(j, arc_fmt("%s_speed", WHO[i]), speed[i]); arc_json_num_k(j, arc_fmt("%s_off_ring", WHO[i]), sqrtf(G.w[i].pos.x * G.w[i].pos.x + G.w[i].pos.z * G.w[i].pos.z) - RING[i]); }
}
static bool command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "feet")) { G.skate = !G.skate; return true; }
    if (!strcmp(name, "go")) { G.go = !G.go; G.build = false; return true; }
    if (!strcmp(name, "build")) { G.build = !G.build; return true; }
    if (!strcmp(name, "face") && argc >= 1) { face_set(1, argv[0]); return true; }
    if (!strcmp(name, "talk")) { for (int i = 0; i < FACES; i++) G.f[i].talk = 3; return true; }
    return false;
}
static size_t save_state(void *b, size_t cap) { if (cap >= sizeof G) memcpy(b, &G, sizeof G); return sizeof G; }
static bool load_state(const void *b, size_t size) { if (size != sizeof G) return false; memcpy(&G, b, sizeof G); return true; }
arc_app arc_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return (arc_app){ .title = "ARC cast: shared moves, feet that stay put, faces", .width = 960, .height = 600, .clear_color = 0x88A0B8, .msaa = 4, .init = init,
                      .tick = tick, .draw = draw, .dump = dump, .command = command, .save_state = save_state, .load_state = load_state };
}

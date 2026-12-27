/* ARC 0.10.64 self-test: root motion, walk speed, clips from another skeleton (src/arc_animx.c), morph targets and mesh
   copies (src/arc_morph.c). Included by test_core.c. toyface.arcm is made by mesh2arcm.py from tests/toyface.glb. */
typedef struct { const char *name; int parent; arc_v3 at; arc_quat q; } p64_joint;   /* the bind pose, in model space */
typedef struct { const char *name; int frames; float fps; bool loop; } p64_clip;
enum { P64_J = 15 };
static arc_quat p64_rot(float x, float y, float z, float a) { float s = arc_sinf(a * 0.5f), l = 1 / sqrtf(x * x + y * y + z * z); return (arc_quat){ x * l * s, y * l * s, z * l * s, arc_cosf(a * 0.5f) }; }
static arc_quat p64_conj(arc_quat q) { return (arc_quat){ -q.x, -q.y, -q.z, q.w }; }
static arc_v3 p64_turn(arc_quat q, arc_v3 v) { arc_v3 u = arc_v3_make(q.x, q.y, q.z), t = arc_v3_scale(arc_v3_cross(u, v), 2); return arc_v3_add(arc_v3_add(v, arc_v3_scale(t, q.w)), arc_v3_cross(u, t)); }
static void p64_joints(p64_joint *j, bool other) {
    /* one person twice: arms out, mixamo names; or half as big again, arms hanging, Unreal names, and bones with axes of their own */
    static const char *A[P64_J] = { "mixamorig:Hips", "mixamorig:Spine", "mixamorig:Head", "mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand", "mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand",
                                    "mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:RightUpLeg", "mixamorig:RightLeg", "mixamorig:RightFoot" };
    static const char *B[P64_J] = { "pelvis", "spine_01", "head", "upperarm_l", "lowerarm_l", "hand_l", "upperarm_r", "lowerarm_r", "hand_r", "thigh_l", "calf_l", "foot_l", "thigh_r", "calf_r", "foot_r" };
    static const int P[P64_J] = { -1, 0, 1, 1, 3, 4, 1, 6, 7, 0, 9, 10, 0, 12, 13 };
    static const float X[P64_J][3] = { { 0, 1, 0 }, { 0, 1.3f, 0 }, { 0, 1.6f, 0 }, { .2f, 1.5f, 0 }, { .5f, 1.5f, 0 }, { .8f, 1.5f, 0 }, { -.2f, 1.5f, 0 }, { -.5f, 1.5f, 0 }, { -.8f, 1.5f, 0 }, { .1f, .95f, 0 }, { .1f, .5f, .02f }, { .1f, .08f, 0 }, { -.1f, .95f, 0 }, { -.1f, .5f, .02f }, { -.1f, .08f, 0 } };
    for (int i = 0; i < P64_J; i++) {
        arc_v3 p = arc_v3_make(X[i][0], X[i][1], X[i][2]);
        if (other && i >= 3 && i <= 8) { float s = i < 6 ? 1.0f : -1.0f; p = arc_v3_make(s * (.2f + .03f * (float)((i - 3) % 3)), 1.5f - .3f * (float)((i - 3) % 3), 0); }
        j[i] = (p64_joint){ other ? B[i] : A[i], P[i], arc_v3_scale(p, other ? 1.5f : 1), other ? p64_rot(1, (float)i, 2, 0.7f + (float)i) : (arc_quat){ 0, 0, 0, 1 } };
    }
}
static uint8_t *p64_p; static void p64_w(const void *d, size_t n) { memcpy(p64_p, d, n); p64_p += n; }
static void p64_name(const char *s) { char b[32] = { 0 }; snprintf(b, 32, "%s", s); p64_w(b, 32); }
/* pose(clip, seconds, joint) gives each joint's turn in model space and the hips' place: the files hold local keys */
static arc_anim p64_make(const p64_joint *J, int nj, const p64_clip *C, int nc, void (*pose)(int c, float t, int j, arc_quat *q, arc_v3 *hips)) {
    size_t need = 80 + (size_t)nj * 140; for (int c = 0; c < nc; c++) need += 44 + (size_t)C[c].frames * (size_t)nj * 40;
    uint8_t *buf = (uint8_t *)malloc(need); p64_p = buf; uint32_t h[3] = { 1, (uint32_t)nj, (uint32_t)nc }; p64_w("ARCA", 4); p64_w(h, 12); arc_m4 id = arc_m4_identity(); p64_w(id.m, 64); float one[3] = { 1, 1, 1 };
    for (int j = 0; j < nj; j++) {
        int32_t pa = J[j].parent; arc_m4 b = arc_m4_from_quat(J[j].q); b.m[12] = J[j].at.x; b.m[13] = J[j].at.y; b.m[14] = J[j].at.z; b = arc_m4_inverse(b); p64_name(J[j].name); p64_w(&pa, 4); p64_w(b.m, 64);
        arc_quat pq = pa >= 0 ? J[pa].q : (arc_quat){ 0, 0, 0, 1 }; arc_v3 t = p64_turn(p64_conj(pq), arc_v3_sub(J[j].at, pa >= 0 ? J[pa].at : arc_v3_make(0, 0, 0))); arc_quat q = arc_quat_mul(p64_conj(pq), J[j].q); p64_w(&t, 12); p64_w(&q, 16); p64_w(one, 12);
    }
    for (int c = 0; c < nc; c++) {
        uint32_t f = (uint32_t)C[c].frames, l = C[c].loop; p64_name(C[c].name); p64_w(&C[c].fps, 4); p64_w(&f, 4); p64_w(&l, 4);
        for (uint32_t k = 0; k < f; k++) {
            arc_quat w[P64_J]; for (int j = 0; j < nj; j++) { arc_v3 hips = J[0].at; w[j] = (arc_quat){ 0, 0, 0, 1 }; pose(c, (float)k / C[c].fps, j, &w[j], &hips); w[j] = arc_quat_mul(w[j], J[j].q);
                int pa = J[j].parent; arc_quat pq = pa >= 0 ? w[pa] : (arc_quat){ 0, 0, 0, 1 }, q = arc_quat_mul(p64_conj(pq), w[j]); arc_v3 t = pa < 0 ? hips : p64_turn(p64_conj(J[pa].q), arc_v3_sub(J[j].at, J[pa].at)); p64_w(&t, 12); p64_w(&q, 16); p64_w(one, 12); }
        }
    }
    CHECK((size_t)(p64_p - buf) == need); arc_anim a = arc_anim_from_memory(buf, need); free(buf); return a;
}
/* 0 walk: a bend to the left, 1.2 m in a second. 1 idle: sways 4 cm. 2 spin: a turn and a half on the spot. 3 stroll: on the spot. */
static void p64_pose(int c, float t, int j, arc_quat *q, arc_v3 *hips) {
    float s = arc_sinf(t * 2 * ARC_PI), k = arc_cosf(t * 2 * ARC_PI), yaw = c == 0 ? 0.6f * t : c == 2 ? 3 * ARC_PI * t : 0; arc_quat y = p64_rot(0, 1, 0, yaw), l = { 0, 0, 0, 1 };
    if (j == 3 || j == 4 || j == 5) l = arc_quat_mul(p64_rot(1, 0, 0, .5f * s), p64_rot(0, 0, 1, -1.2f - (j > 3 ? .1f : 0)));
    if (j == 6 || j == 7 || j == 8) l = arc_quat_mul(p64_rot(1, 0, 0, -.5f * s), p64_rot(0, 0, 1, 1.2f + (j > 6 ? .1f : 0)));
    if (j > 8 && (c == 1 || c == 2)) s = k = 0;   /* standing */
    if (j == 9 || j == 10) l = p64_rot(1, 0, 0, -.6f * s + (j == 10 ? .1f + .8f * fmaxf(k, 0) : 0));
    if (j == 12 || j == 13) l = p64_rot(1, 0, 0, .6f * s + (j == 13 ? .1f + .8f * fmaxf(-k, 0) : 0));
    *q = arc_quat_mul(y, l);
    if (c == 0) *hips = arc_v3_make(2 * (1 - arc_cosf(yaw)), 1 + .03f * s, 2 * arc_sinf(yaw));
    if (c == 1) *hips = arc_v3_make(.04f * s, 1, 0);
}
static const p64_clip P64_C[4] = { { "walk", 31, 30, true }, { "idle", 31, 30, true }, { "spin", 31, 30, false }, { "stroll", 31, 30, true } };
static arc_v3 p64_at(arc_anim a, int c, float t, bool loop, int j) { arc_pose p; arc_anim_layer L = { c, t, 1, loop }; arc_anim_pose(a, &L, 1, &p); return arc_pose_joint_pos(&p, j); }
static arc_v3 p64_go(arc_travel x, arc_v3 v) { arc_v3 r = p64_turn(p64_rot(0, 1, 0, x.turn), v); return arc_v3_add(r, x.move); }
static bool p64_near(arc_v3 a, arc_v3 b, float e) { return arc_v3_dist(a, b) < e; }
static void p64_root(void) {
    p64_joint J[P64_J]; p64_joints(J, false); arc_anim a = p64_make(J, P64_J, P64_C, 4, p64_pose), o = p64_make(J, P64_J, P64_C, 4, p64_pose);
    arc_travel z = arc_anim_travel(a, 0, 0, 1, false); CHECK(z.move.x == 0 && z.move.z == 0 && z.turn == 0);
    CHECK(arc_anim_root_motion(a, NULL, ARC_ROOT_TURN) == 2 && arc_anim_root_motion(a, NULL, ARC_ROOT_TURN) == 2);   /* walk and spin; twice is once */
    /* the travel put back over the new pose is the old pose, everywhere, for every joint */
    float worst = 0; for (int c = 0; c < 4; c++) for (float t = 0; t < 1; t += 0.0333333f) for (int j = 0; j < P64_J; j++) worst = fmaxf(worst, arc_v3_dist(p64_go(arc_anim_travel(a, c, 0, t, false), p64_at(a, c, t, false, j)), p64_at(o, c, t, false, j)));
    CHECK(worst < 0.003f); for (float t = 0; t < 1; t += 0.1f) { arc_v3 h = p64_at(a, 0, t, false, 0); CHECK(fabsf(h.x) < 1e-4f && fabsf(h.z) < 1e-4f && fabsf(h.y - p64_at(o, 0, t, false, 0).y) < 1e-4f); }
    z = arc_anim_travel(a, 2, 0, 1, false); CHECK(fabsf(z.turn - 3 * ARC_PI) < 0.01f && fabsf(z.move.x) + fabsf(z.move.z) < 1e-3f);   /* more than one whole turn is kept */
    /* loops go on from where they are: 2.5 rounds, in one go, in steps, and backwards */
    arc_v3 p = { 0, 0, 0 }, p1 = p; float y = 0, y1 = 0; arc_travel_apply(arc_anim_travel(a, 0, 0, 2.5f, true), 1, &p, &y);
    for (int i = 0; i < 150; i++) arc_travel_apply(arc_anim_travel(a, 0, (float)i / 60, (float)(i + 1) / 60, true), 0, &p1, &y1);
    CHECK(p64_near(p, p1, 1e-3f) && fabsf(y - 1.5f) < 1e-3f && fabsf(y1 - 1.5f) < 1e-3f && p64_near(p, arc_v3_make(2 * (1 - arc_cosf(1.5f)), 0, 2 * arc_sinf(1.5f)), 0.01f));
    arc_travel_apply(arc_anim_travel(a, 0, 2.5f, 0, true), 1, &p, &y); CHECK(p64_near(p, arc_v3_make(0, 0, 0), 1e-3f) && fabsf(y) < 1e-3f);
    CHECK(fabsf(arc_anim_walk_speed(a, 0) - 1.2f) < 0.01f && arc_anim_walk_speed(a, 1) == 0 && arc_anim_walk_speed(a, 9) == 0);
    /* a foot on the ground stays put while the animator walks: idle -> walk -> idle, through both fades */
    arc_anim_graph g = arc_anim_graph_create(a); int P = arc_anim_graph_param(g, "go", ARC_ANIM_FLOAT), s0 = arc_anim_graph_state(g, "idle", 1, 1, true), s1 = arc_anim_graph_state(g, "walk", 0, 1, true);
    arc_anim_graph_when(g, arc_anim_graph_transition(g, s0, s1, 0.2f, -1), P, ARC_ANIM_NE, 0); arc_anim_graph_when(g, arc_anim_graph_transition(g, s1, s0, 0.2f, -1), P, ARC_ANIM_EQ, 0);
    arc_animator an; arc_animator_init(&an, g, s0); p = arc_v3_make(5, 0, 5); y = 1; arc_animator_update(&an, 0.5f); CHECK(an.travel.move.z == 0); arc_animator_set(&an, P, 1); float half = 0;
    for (int i = 0; i < 60; i++) { arc_animator_update(&an, 1 / 60.0f); arc_travel_apply(an.travel, 2, &p, &y); if (i == 6) half = arc_v3_len(an.travel.move); }
    CHECK(half > 0.004f && half < 0.016f && fabsf(arc_v3_len(an.travel.move) - 1.2f / 60) < 0.001f && arc_v3_dist(p, arc_v3_make(5, 0, 5)) > 1.6f && arc_v3_dist(p, arc_v3_make(5, 0, 5)) < 2.4f);
    arc_animator_set(&an, P, 0); for (int i = 0; i < 20; i++) arc_animator_update(&an, 1 / 60.0f); CHECK(an.travel.move.z == 0 && an.travel.turn == 0);
    /* a blend of clips walks at the blend of their speeds */
    int two[2] = { 1, 0 }; float pt[2] = { 0, 1 }; int F = arc_anim_graph_param(g, "speed", ARC_ANIM_FLOAT), sb = arc_anim_graph_blend(g, "move", F, two, pt, 2, true); arc_animator_init(&an, g, sb); arc_animator_set(&an, F, 0.5f); arc_animator_update(&an, 1 / 60.0f); CHECK(fabsf(arc_v3_len(an.travel.move) - 0.6f / 60) < 0.0005f);
    arc_anim_graph_destroy(g);
    /* on the spot: the speed is read off the feet, and with ARC_ROOT_FEET becomes travel */
    float v = arc_anim_walk_speed(a, 3); if (!(v > 1.5f && v < 4)) printf("ARC note parts stroll %g\n", v); CHECK(v > 1.5f && v < 4); CHECK(arc_anim_root_motion(o, "stroll, idle", ARC_ROOT_FEET) == 1); z = arc_anim_travel(o, 3, 0, 1, true); CHECK(fabsf(z.move.z - v) < 0.01f && fabsf(z.move.x) < 0.01f && arc_anim_travel(o, 0, 0, 1, true).move.z == 0);
    /* hot reload keeps it */
    arc_anim f = p64_make(J, P64_J, P64_C, 4, p64_pose); CHECK(arc__anim_replace(a, f)); CHECK(fabsf(arc_anim_travel(a, 0, 0, 1, false).turn - 0.6f) < 1e-3f && fabsf(p64_at(a, 0, 0.5f, false, 0).z) < 1e-4f);
    f = p64_make(J, P64_J, P64_C, 4, p64_pose); CHECK(arc__anim_replace(o, f) && fabsf(arc_anim_travel(o, 3, 0, 1, true).move.z - v) < 0.01f && arc_anim_travel(o, 0, 0, 1, true).move.z == 0); arc_anim_destroy(a); arc_anim_destroy(o);
}
static arc_v3 p64_dir(arc_anim a, int c, float t, int i, int k) { return arc_v3_norm(arc_v3_sub(p64_at(a, c, t, false, k), p64_at(a, c, t, false, i))); }
static void p64_share(void) {
    p64_joint J[P64_J], K[P64_J]; p64_joints(J, false); p64_joints(K, true); arc_anim a = p64_make(J, P64_J, P64_C, 4, p64_pose), b = p64_make(K, P64_J, P64_C + 1, 1, p64_pose); int m[P64_J];
    CHECK(arc_anim_match(b, a, NULL, m) == P64_J); bool same = true; for (int i = 0; i < P64_J; i++) same = same && m[i] == i; CHECK(same);
    CHECK(arc_anim_add_clips(b, a, "walk, stroll", NULL) == 2 && arc_anim_clip_count(b) == 3 && arc_anim_find(b, "walk") == 1 && arc_anim_find(b, "stroll") == 2 && fabsf(arc_anim_length(b, 1) - 1) < 1e-4f);
    CHECK(arc_anim_add_clips(b, a, "nothing", NULL) == 0 && arc_anim_add_clips(b, b, NULL, NULL) == 0);
    /* every arm and leg points the way the other's does, and the hips go one and a half times as far */
    static const int limb[8][2] = { { 3, 4 }, { 4, 5 }, { 6, 7 }, { 7, 8 }, { 9, 10 }, { 10, 11 }, { 12, 13 }, { 13, 14 } }; float worst = 0, hips = 0, turn = 0;
    for (int c = 0; c < 4; c += 3) for (float t = 0; t <= 1; t += 0.1f) {
        for (int i = 0; i < 8; i++) worst = fmaxf(worst, arc_v3_dist(p64_dir(a, c, t, limb[i][0], limb[i][1]), p64_dir(b, c ? 2 : 1, t, limb[i][0], limb[i][1])));
        hips = fmaxf(hips, arc_v3_dist(arc_v3_scale(p64_at(a, c, t, false, 0), 1.5f), p64_at(b, c ? 2 : 1, t, false, 0))); turn = fmaxf(turn, arc_v3_dist(p64_dir(a, c, t, 0, 2), p64_dir(b, c ? 2 : 1, t, 0, 2)));
    }
    CHECK(worst < 0.002f && hips < 0.002f && turn < 0.002f); for (int i = 1; i < P64_J; i++) CHECK(fabsf(arc_v3_dist(p64_at(b, 1, 0.3f, false, i), p64_at(b, 1, 0.3f, false, K[i].parent)) - arc_v3_dist(K[i].at, K[K[i].parent].at)) < 1e-3f);   /* its own bones' lengths */
    /* travel comes along, by size; and is taken out here when only this one asked for it */
    arc_anim b2 = p64_make(K, P64_J, P64_C + 1, 1, p64_pose), b3 = p64_make(K, P64_J, P64_C + 1, 1, p64_pose); arc_anim_root_motion(b3, NULL, ARC_ROOT_TURN); arc_anim_add_clips(b3, a, "walk", NULL); arc_anim_root_motion(a, NULL, ARC_ROOT_TURN); arc_anim_add_clips(b2, a, "walk", NULL);
    arc_travel z = arc_anim_travel(a, 0, 0, 1, false), z2 = arc_anim_travel(b2, 1, 0, 1, false), z3 = arc_anim_travel(b3, 1, 0, 1, false);
    CHECK(fabsf(z2.move.z - 1.5f * z.move.z) < 1e-3f && fabsf(z2.turn - 0.6f) < 1e-3f && fabsf(z3.move.z - z2.move.z) < 0.01f && fabsf(z3.move.x - z2.move.x) < 0.01f && fabsf(z3.turn - 0.6f) < 1e-3f);
    /* hot reload keeps the clips that came from elsewhere (the other may be gone) */
    arc_anim_destroy(a); arc_v3 was = p64_at(b2, 1, 0.4f, false, 5); arc_anim f = p64_make(K, P64_J, P64_C + 1, 1, p64_pose); CHECK(arc__anim_replace(b2, f) && arc_anim_clip_count(b2) == 2 && p64_near(p64_at(b2, 1, 0.4f, false, 5), was, 1e-5f) && fabsf(arc_anim_travel(b2, 1, 0, 1, false).turn - 0.6f) < 1e-3f);
    /* names that say nothing: told which is which; too few: refused */
    p64_joint N[P64_J]; memcpy(N, K, sizeof N); static const char *odd[P64_J] = { "b0", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8", "b9", "b10", "b11", "b12", "b13", "b14" }; for (int i = 0; i < P64_J; i++) N[i].name = odd[i];
    a = p64_make(J, P64_J, P64_C, 4, p64_pose); arc_anim n = p64_make(N, P64_J, P64_C + 1, 1, p64_pose); CHECK(arc_anim_match(n, a, NULL, m) == 0 && arc_anim_add_clips(n, a, NULL, NULL) == 0 && arc_anim_clip_count(n) == 1);
    CHECK(arc_anim_match(n, a, "Hips=b0, LeftUpLeg = b9,LeftLeg=b10, LeftFoot=b11, what=b3", m) == 4 && m[10] == 10 && m[3] == -1 && arc_anim_add_clips(n, a, "walk", "Hips=b0, LeftUpLeg=b9, LeftLeg=b10, LeftFoot=b11") == 1);
    CHECK(arc_v3_dist(p64_dir(a, 0, 0.3f, 9, 10), p64_dir(n, 1, 0.3f, 9, 10)) < 0.002f); arc_anim_destroy(a); arc_anim_destroy(b); arc_anim_destroy(b2); arc_anim_destroy(b3); arc_anim_destroy(n);
    /* names of several styles */
    enum { AX_NONE, AX_HIPS, AX_SPINE, AX_NECK, AX_HEAD, AX_JAW, AX_EYE, AX_CLAVICLE, AX_ARM, AX_FOREARM, AX_HAND, AX_THIGH, AX_SHIN, AX_FOOT, AX_TOE, AX_FINGER };
    static const struct { const char *n; int kind, side; } W[] = { { "Bip01 L Thigh", AX_THIGH, 1 }, { "upper_arm.L", AX_ARM, 1 }, { "shoulder.R", AX_CLAVICLE, 2 }, { "forearm.R", AX_FOREARM, 2 }, { "mixamorig:LeftToe_End", AX_NONE, 1 }, { "ball_r", AX_TOE, 2 }, { "mixamorig:RightHandIndex2", AX_FINGER, 2 }, { "thigh_twist_01_l", AX_NONE, 1 }, { "Chest", AX_SPINE, 0 }, { "LeftShoulder", AX_CLAVICLE, 1 }, { "calf_l", AX_SHIN, 1 }, { "HeadTop_End", AX_NONE, 0 }, { "l_hip", AX_THIGH, 1 } };
    for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) { int side, kind = arc__bone_kind(W[i].n, &side); CHECK(kind == W[i].kind && side == W[i].side); }
}
static arc_mesh p64_face, p64_two; static arc_texture p64_t[4]; static uint32_t p64_gone;
static void v1064_init(void) {
    p64_root(); p64_share();
    p64_face = arc_mesh_load("toyface.arcm"); CHECK(arc_mesh_part_count(p64_face) == 2 && arc_mesh_morph_count(p64_face) == 13 && !strcmp(arc_mesh_morph_name(p64_face, 0), "smile") && !strcmp(arc_mesh_morph_name(p64_face, 13), ""));
    bool left = false; for (int i = 0; i < 13; i++) left = left || !strcmp(arc_mesh_morph_name(p64_face, i), "look_left"); CHECK(left);   /* only the eyes have it */
    CHECK(!arc_mesh_set_morph(p64_face, "wink", 1) && arc_mesh_morph(p64_face, "wink") == 0 && arc_mesh_set_morph(p64_face, "look_left", 1) && arc_mesh_morph(p64_face, "look_left") == 1 && arc_mesh_set_morph(p64_face, "look_left", 0));
    p64_two = arc_mesh_copy(p64_face); CHECK(arc_mesh_part_count(p64_two) == 2 && p64_two.id != p64_face.id && arc_mesh_morph_count(p64_two) == 13 && arc_mesh_triangles(p64_two) == arc_mesh_triangles(p64_face));
    arc_mesh_set_morph(p64_two, "jaw_open", 1); arc_mesh_set_morph(p64_two, "blink", 1);
    /* the sums: a square with two shapes, one of them half on, one backwards; then as it was, to the bit */
    arc_vertex v[4], w[4]; memset(v, 0, sizeof v); for (int i = 0; i < 4; i++) { v[i].px = (float)(i & 1); v[i].py = (float)(i >> 1); v[i].nz = 1; v[i].color = 0xFFFFFFFF; } uint32_t ix[6] = { 0, 1, 2, 2, 1, 3 }; arc_mesh q = arc_mesh_create(v, 4, ix, 6);
    memcpy(w, v, sizeof w); w[3].px += 1; CHECK(arc_mesh_add_morph(q, "wide", w, 4)); memcpy(w, v, sizeof w); w[3].pz += 2; w[3].nz = 0; w[3].nx = 1; CHECK(arc_mesh_add_morph(q, "out", w, 4) && !arc_mesh_add_morph(q, "out", w, 4) && !arc_mesh_add_morph(q, "x", w, 3));
    arc_mesh c = arc_mesh_copy(q); arc__mesh_rec *r = &arc__meshes[q.id]; CHECK(r->morph == arc__meshes[c.id].morph && r->morph->refs == 2 && r->morph->s[0].count == 1);
    arc_mesh_set_morph(q, "wide", 0.5f); arc_mesh_set_morph(q, "out", -1); CHECK(r->mdirty && r->v[3].px == 1); arc__morph_apply(q.id); CHECK(feq(r->v[3].px, 1.5f) && feq(r->v[3].pz, -2) && !r->mdirty && feq(r->lo.z, -2) && feq(r->hi.x, 1.5f) && arc__meshes[c.id].v[3].px == 1);
    float l = r->v[3].nx * r->v[3].nx + r->v[3].nz * r->v[3].nz; CHECK(fabsf(l - 1) < 1e-4f && r->v[3].nx < -0.4f && r->v[0].nz == 1);
    arc_mesh_set_morph(q, "wide", 0); arc_mesh_set_morph(q, "out", 0); arc__morph_apply(q.id); CHECK(!memcmp(r->v, v, sizeof v));
    memcpy(w, v, sizeof w); for (int i = 0; i < 4; i++) w[i].py += 3; arc_mesh_set_morph(q, "wide", 1); arc__morph_apply(q.id); arc_mesh_update(q, w, 4); arc__morph_apply(q.id); CHECK(feq(r->v[3].px, 2) && feq(r->v[3].py, 4));   /* the game moved the rest shape */
    CHECK(arc_mesh_add_morph(c, "own", w, 4) && r->morph->refs == 1 && arc_mesh_morph_count(c) == 3 && arc_mesh_morph_count(q) == 2); arc_mesh_destroy(q); arc_mesh_set_morph(c, "wide", 1); arc__morph_apply(c.id); CHECK(feq(arc__meshes[c.id].v[3].px, 2)); arc_mesh_destroy(c);
    /* copies share pictures, and outlive the first: the picture passes to one of them and goes with the last */
    arc_mesh car = arc_mesh_load("toycar.arcm"), k1 = arc_mesh_copy(car), k2 = arc_mesh_copy(k1); arc_texture t = arc_mesh_texture(arc_mesh_part(car, 3)); CHECK(t.id && arc_mesh_texture(arc_mesh_part(k2, 3)).id == t.id && fabsf(arc_mesh_opacity(arc_mesh_part(k2, 4)) - 0.35f) < 0.002f && !strcmp(arc_mesh_name(k1), arc_mesh_name(car)));
    arc_mesh_destroy(car); CHECK(arc__textures[t.id].used); arc_mesh_destroy(k1); CHECK(arc__textures[t.id].used && arc_mesh_texture(arc_mesh_part(k2, 3)).id == t.id); CHECK(!arc__meshes[k2.id].copy_of && arc__meshes[arc_mesh_part(k2, 3).id].owns_texture); arc_mesh_destroy(k2); p64_gone = t.id;
    /* hot reload: the expression stays, copies follow (their pictures too) */
    size_t mark = arc_arena_mark(arc_frame()), n = 0; uint8_t *d = arc_file_read("toyface.arcm", arc_frame(), &n);
    arc_mesh_set_morph(p64_face, "smile", 0.5f); CHECK(arc__mesh_reload(p64_face, "toyface.arcm") && feq(arc_mesh_morph(p64_face, "smile"), 0.5f) && feq(arc_mesh_morph(p64_two, "jaw_open"), 1) && arc__meshes[p64_face.id].mdirty && arc__meshes[p64_two.id].mdirty && arc__meshes[p64_two.id].morph == arc__meshes[p64_face.id].morph);
    car = arc_mesh_load("toycar.arcm"); k1 = arc_mesh_copy(car); CHECK(arc__mesh_reload(car, "toycar.arcm")); t = arc_mesh_texture(arc_mesh_part(k1, 3)); CHECK(t.id == arc_mesh_texture(arc_mesh_part(car, 3)).id && arc__textures[t.id].used); arc_mesh_destroy(k1); arc_mesh_destroy(car);
    /* damaged files are refused, never followed */
    bool found = false; for (size_t i = 0; d && i + 8 < n && !found; i++) if (!memcmp(d + i, "MRPH", 4)) { found = true; uint8_t keep[8]; memcpy(keep, d + i + 8, 8); uint32_t big = 0x7FFFFFFF; arc__mesh_data md; memcpy(d + i + 8, &big, 4); CHECK(!arc__mesh_parse(d, n, "x", &md)); memcpy(d + i + 8, keep, 4);
        memcpy(keep, d + i + 48, 4); memcpy(d + i + 48, &big, 4); CHECK(!arc__mesh_parse(d, n, "x", &md)); memcpy(d + i + 48, keep, 4); memcpy(d + i + 52, &big, 4); CHECK(arc__mesh_parse(d, n, "x", &md) && md.morph->s[0].count > 0); arc__mesh_data_free(&md); CHECK(!arc__mesh_parse(d, i + 100, "x", &md)); }
    CHECK(found); arc_arena_pop(arc_frame(), mark); arc_mesh_set_morph(p64_face, "smile", 0);
    for (int i = 0; i < 4; i++) p64_t[i] = arc_target_create(96, 96, false);
}
static void v1064_draw(void) {   /* rest, copy with its own face, the same as copies in one call, and the first again: still at rest */
    for (int i = 0; i < 4; i++) {
        arc_target_begin(p64_t[i], true, 0xFF403020); arc_set_camera(&(arc_camera){ { 0, 0.75f, 2.2f }, { 0, 0.72f, 0 }, { 0, 1, 0 }, 0.7f, 0, 0.1f, 50 }); arc_m4 at = arc_m4_identity(); arc_mesh m = i == 1 || i == 2 ? p64_two : p64_face;
        if (i == 2) arc_draw_mesh_instances(m, &at, NULL, 1); else arc_draw_mesh(m, at, 0xFFFFFF);
        arc_target_end();
    }
}
static int p64_diff(int a, int b) { const uint8_t *A = arc__textures[p64_t[a].id].rgba, *B = arc__textures[p64_t[b].id].rgba; int n = 0; for (int i = 0; A && B && i < 96 * 96; i++) if (memcmp(A + i * 4, B + i * 4, 3)) n++; return A && B ? n : -1; }
static void v1064_tick(int f) {
    if (f == 1) CHECK(!arc__textures[p64_gone].used);   /* (textures go at the end of the frame) */
    if (f == 9) { int d = p64_diff(0, 1); if (d < 250) printf("ARC note faces: %d pixels differ\n", d); CHECK(d >= 250 && p64_diff(1, 2) == 0 && p64_diff(0, 3) == 0); arc_mesh_set_morph(p64_two, "jaw_open", 0); arc_mesh_set_morph(p64_two, "blink", 0); }
    if (f == 12) { arc__gfx_begin(); v1064_draw(); arc__gfx_end(true); CHECK(p64_diff(0, 1) == 0); }   /* back at rest */
}

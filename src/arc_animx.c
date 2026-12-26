/* ARC 0.10.64 animation extras (included by arc_anim.c): root motion, the speed of a walk on the spot, and clips shared
   between skeletons. Root motion is taken out of a clip's keys once, when it is switched on, and kept beside them as a track
   (x, z, turn) per frame; playing a clip costs nothing more. Everything a game's position depends on uses + - * /, sqrt and
   ARC's own trigonometry: the same on every machine. */

/* ---- small helpers: rotations as quaternions, model space ---- */
static arc_quat ax_qconj(arc_quat q) { return (arc_quat){ -q.x, -q.y, -q.z, q.w }; }
static arc_quat ax_qnorm(arc_quat q) { float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (l < 1e-12f) return (arc_quat){ 0, 0, 0, 1 }; l = 1 / l; return (arc_quat){ q.x * l, q.y * l, q.z * l, q.w * l }; }
static arc_quat ax_mat_quat(const arc_m4 *m) {   /* the rotation of a matrix with any (positive) scale */
    float c[3][3];
    for (int i = 0; i < 3; i++) { const float *p = m->m + i * 4; float l = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); l = l > 1e-12f ? 1 / l : 0; for (int k = 0; k < 3; k++) c[i][k] = p[k] * l; }
    float tr = c[0][0] + c[1][1] + c[2][2]; arc_quat q;
    if (tr > 0) { float s = sqrtf(tr + 1) * 2; q = (arc_quat){ (c[1][2] - c[2][1]) / s, (c[2][0] - c[0][2]) / s, (c[0][1] - c[1][0]) / s, 0.25f * s }; }
    else if (c[0][0] > c[1][1] && c[0][0] > c[2][2]) { float s = sqrtf(fmaxf(1 + c[0][0] - c[1][1] - c[2][2], 1e-12f)) * 2; q = (arc_quat){ 0.25f * s, (c[1][0] + c[0][1]) / s, (c[2][0] + c[0][2]) / s, (c[1][2] - c[2][1]) / s }; }
    else if (c[1][1] > c[2][2]) { float s = sqrtf(fmaxf(1 + c[1][1] - c[0][0] - c[2][2], 1e-12f)) * 2; q = (arc_quat){ (c[1][0] + c[0][1]) / s, 0.25f * s, (c[2][1] + c[1][2]) / s, (c[2][0] - c[0][2]) / s }; }
    else { float s = sqrtf(fmaxf(1 + c[2][2] - c[0][0] - c[1][1], 1e-12f)) * 2; q = (arc_quat){ (c[2][0] + c[0][2]) / s, (c[2][1] + c[1][2]) / s, 0.25f * s, (c[0][1] - c[1][0]) / s }; }
    return ax_qnorm(q);
}
static arc_quat ax_key_quat(const anim_trs *k) { return ax_qnorm((arc_quat){ k->r[0], k->r[1], k->r[2], k->r[3] }); }
static arc_v3 ax_pos(const arc_m4 *m) { return arc_v3_make(m->m[12], m->m[13], m->m[14]); }
static void ax_set_rot(anim_trs *k, arc_quat q, const anim_trs *before) {   /* on the side of the key before it, so lerps go the short way */
    if (before && q.x * before->r[0] + q.y * before->r[1] + q.z * before->r[2] + q.w * before->r[3] < 0) q = (arc_quat){ -q.x, -q.y, -q.z, -q.w };
    k->r[0] = q.x; k->r[1] = q.y; k->r[2] = q.z; k->r[3] = q.w;
}
static void ax_world(const anim_rec *A, const anim_trs *k, int upto, arc_m4 *w) { for (int j = 0; j <= upto; j++) { arc_m4 l = trs_matrix(&k[j]); w[j] = arc_m4_mul(A->parent[j] >= 0 ? w[A->parent[j]] : A->root, l); } }

/* ---- which bone is it: a name in any of the usual styles -> side and kind ---- */
enum { AX_NONE, AX_HIPS, AX_SPINE, AX_NECK, AX_HEAD, AX_JAW, AX_EYE, AX_CLAVICLE, AX_ARM, AX_FOREARM, AX_HAND, AX_THIGH, AX_SHIN, AX_FOOT, AX_TOE, AX_FINGER };
typedef struct { int kind, side, num; } ax_bone;   /* side 1 left, 2 right; num: a finger's number x 10 + its joint */
static bool ax_has(const char *s, const char *w) { return strstr(s, w) != NULL; }
static ax_bone ax_bone_of(const char *name) {
    ax_bone b = { AX_NONE, 0, 0 }; const char *p = strrchr(name, ':'); if (p) name = p + 1; p = strrchr(name, '|'); if (p) name = p + 1;
    char n[40]; int L = 0; for (; name[L] && L < 38; L++) { char c = name[L]; n[L] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c == '.' || c == ' ' || c == '-' ? '_' : c); } n[L] = 0;
    if (ax_has(n, "left") || !strncmp(n, "l_", 2) || ax_has(n, "_l_") || (L > 2 && !strcmp(n + L - 2, "_l"))) b.side = 1;
    else if (ax_has(n, "right") || !strncmp(n, "r_", 2) || ax_has(n, "_r_") || (L > 2 && !strcmp(n + L - 2, "_r"))) b.side = 2;
    if (ax_has(n, "twist") || ax_has(n, "_end") || ax_has(n, "top") || ax_has(n, "nub") || ax_has(n, "roll") || ax_has(n, "pole") || ax_has(n, "target") || !strncmp(n, "ik_", 3) || ax_has(n, "_ik")) return b;
    if (L > 3 && !strcmp(n + L - 3, "end")) return b;
    int digit = 0; for (int i = L - 1; i >= 0; i--) if (n[i] >= '0' && n[i] <= '9') { digit = n[i] - '0'; break; }
    static const char *finger[6] = { "thumb", "index", "middle", "ring", "pinky", "little" };
    for (int f = 0; f < 6; f++) if (ax_has(n, finger[f])) { b.kind = AX_FINGER; b.num = (f == 5 ? 4 : f) * 10 + digit; return b; }
    if (ax_has(n, "pelvis") || ax_has(n, "hips") || (!b.side && ax_has(n, "hip"))) b.kind = AX_HIPS;
    else if (ax_has(n, "spine") || ax_has(n, "chest") || ax_has(n, "torso") || ax_has(n, "waist") || ax_has(n, "abdomen")) b.kind = AX_SPINE;
    else if (ax_has(n, "neck")) b.kind = AX_NECK;
    else if (ax_has(n, "jaw")) b.kind = AX_JAW;
    else if (ax_has(n, "eye")) b.kind = ax_has(n, "brow") || ax_has(n, "lid") ? AX_NONE : AX_EYE;
    else if (ax_has(n, "head")) b.kind = AX_HEAD;
    else if (ax_has(n, "shoulder") || ax_has(n, "clavicle") || ax_has(n, "collar")) b.kind = AX_CLAVICLE;
    else if (ax_has(n, "forearm") || ax_has(n, "lowerarm") || ax_has(n, "lower_arm") || ax_has(n, "elbow")) b.kind = AX_FOREARM;
    else if (ax_has(n, "hand") || ax_has(n, "wrist")) b.kind = AX_HAND;
    else if (ax_has(n, "arm")) b.kind = AX_ARM;
    else if (ax_has(n, "upleg") || ax_has(n, "up_leg") || ax_has(n, "upperleg") || ax_has(n, "upper_leg") || ax_has(n, "thigh") || ax_has(n, "hip")) b.kind = AX_THIGH;
    else if (ax_has(n, "toe") || !strncmp(n, "ball", 4)) b.kind = AX_TOE;
    else if (ax_has(n, "foot") || ax_has(n, "ankle")) b.kind = AX_FOOT;
    else if (ax_has(n, "calf") || ax_has(n, "shin") || ax_has(n, "knee") || ax_has(n, "leg")) b.kind = AX_SHIN;
    return b;
}
int arc__bone_kind(const char *name, int *side) { ax_bone b = ax_bone_of(name); *side = b.side; return b.kind; }
static int ax_find(const anim_rec *A, int kind, int side) { for (int j = 0; j < A->joints; j++) { ax_bone b = ax_bone_of(A->names[j]); if (b.kind == kind && b.side == side) return j; } return -1; }
static bool ax_listed(const char *list, const char *name) {   /* "walk, run" (NULL = everything) */
    if (!list) return true;
    size_t n = strlen(name);
    for (const char *p = list; *p;) { while (*p == ' ' || *p == ',') p++; const char *e = p; while (*e && *e != ',') e++; const char *t = e; while (t > p && t[-1] == ' ') t--; if ((size_t)(t - p) == n && !strncmp(p, name, n)) return true; p = e; }
    return false;
}

/* ---- root motion ---- */
typedef struct { float x, z, turn; } ax_xf;   /* where the character stands: first turned, then moved */
static ax_xf ax_mul(ax_xf a, ax_xf b) { float s = arc_sinf(a.turn), c = arc_cosf(a.turn); return (ax_xf){ a.x + c * b.x + s * b.z, a.z - s * b.x + c * b.z, a.turn + b.turn }; }
static ax_xf ax_inv(ax_xf a) { float s = arc_sinf(-a.turn), c = arc_cosf(-a.turn); return (ax_xf){ -(c * a.x + s * a.z), -(-s * a.x + c * a.z), -a.turn }; }
static ax_xf ax_motion_at(const anim_clip *C, float t) {
    float f = arc_clampf(t * C->fps, 0, (float)(C->frames - 1)); int k = (int)f; if (k > C->frames - 2) k = C->frames > 1 ? C->frames - 2 : 0;
    float u = f - (float)k; const float *a = C->motion + k * 3, *b = C->frames > 1 ? a + 3 : a;
    return (ax_xf){ a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u };
}
static ax_xf ax_between(const anim_clip *C, float t0, float t1, bool loop) {
    ax_xf none = { 0, 0, 0 }; if (!C->motion || C->duration <= 0) return none;
    int n = 0; float a = t0, b = t1;
    if (loop) { float k0 = floorf(t0 / C->duration), k1 = floorf(t1 / C->duration); a -= k0 * C->duration; b -= k1 * C->duration; n = (int)arc_clampf(k1 - k0, -64, 64); }
    ax_xf all = ax_motion_at(C, C->duration), x = none; if (n < 0) all = ax_inv(all);
    for (int i = 0; i < (n < 0 ? -n : n); i++) x = ax_mul(x, all);
    return ax_mul(ax_inv(ax_motion_at(C, a)), ax_mul(x, ax_motion_at(C, b)));
}
static float ax_hip_height(const anim_rec *A) {
    int h = ax_find(A, AX_HIPS, 0); if (h < 0) h = 0;
    arc_m4 w[ARC_MAX_JOINTS]; ax_world(A, A->rest, h, w); float y = ax_pos(&w[h]).y; if (y > 1e-3f) return y;
    ax_world(A, A->rest, A->joints - 1, w); float lo = 1e30f, hi = -1e30f; for (int j = 0; j < A->joints; j++) { float q = ax_pos(&w[j]).y; lo = fminf(lo, q); hi = fmaxf(hi, q); }
    return fmaxf((hi - lo) * 0.55f, 1e-3f);
}
/* the keys of a clip, ours to change (they are read from the file's bytes) */
static anim_trs *ax_own_keys(anim_rec *A, anim_clip *C) {
    if (!C->own) { size_t n = sizeof(anim_trs) * (size_t)C->frames * (size_t)A->joints; C->own = (anim_trs *)arc__xalloc(n); memcpy(C->own, C->keys, n); C->keys = C->own; }
    return C->own;
}
static int ax_cmp(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
/* how a walk on the spot would travel: the standing foot (the one with the lower ankle) stays put, so the ground goes by as its
   toes do. Metres a second. */
/* path (or NULL): x, z of the way there, frame by frame, as uneven as the walk is */
static bool ax_feet_speed(const anim_rec *A, const anim_clip *C, float *vx, float *vz, float *path) {
    int ankle[2] = { ax_find(A, AX_FOOT, 1), ax_find(A, AX_FOOT, 2) }, toe[2] = { ax_find(A, AX_TOE, 1), ax_find(A, AX_TOE, 2) };
    *vx = *vz = 0; if (ankle[0] < 0 || ankle[1] < 0 || C->frames < 4) return false;
    if (toe[0] < 0 || toe[1] < 0) { toe[0] = ankle[0]; toe[1] = ankle[1]; }
    int last = 0; for (int i = 0; i < 2; i++) { if (ankle[i] > last) last = ankle[i]; if (toe[i] > last) last = toe[i]; }
    arc_m4 w[ARC_MAX_JOINTS]; arc_v3 p[2][2] = { { { 0, 0, 0 } } }; float y[2][2] = { { 0 } }, lo = 1e30f, hip = ax_hip_height(A); int n = 0; float *st = (float *)arc__xalloc(sizeof(float) * 5 * (size_t)C->frames), *mid = st + 2 * C->frames, *each = mid + C->frames;
    for (int f = 0; f < 2 * C->frames; f++) each[f] = 0;
    for (int f = 0; f < C->frames; f++) { ax_world(A, C->keys + (size_t)f * A->joints, last, w); for (int i = 0; i < 2; i++) lo = fminf(lo, ax_pos(&w[ankle[i]]).y); }
    for (int f = 0; f < C->frames; f++) {
        int k = f & 1; ax_world(A, C->keys + (size_t)f * A->joints, last, w); for (int i = 0; i < 2; i++) { p[k][i] = ax_pos(&w[toe[i]]); y[k][i] = ax_pos(&w[ankle[i]]).y; }
        if (!f) continue;
        float y0 = y[0][0] + y[1][0], y1 = y[0][1] + y[1][1]; int i = y0 < y1 ? 0 : 1;
        each[f * 2] = p[!k][i].x - p[k][i].x; each[f * 2 + 1] = p[!k][i].z - p[k][i].z;
        if (fminf(y0, y1) * 0.5f - lo > hip * 0.25f) continue;   /* both feet in the air */
        st[n * 2] = p[!k][i].x - p[k][i].x; st[n * 2 + 1] = p[!k][i].z - p[k][i].z; n++;
    }
    /* the middle value of each: the frames where one foot takes over from the other don't count */
    for (int a = 0; a < 2 && n; a++) { for (int i = 0; i < n; i++) mid[i] = st[i * 2 + a]; qsort(mid, (size_t)n, sizeof(float), ax_cmp); *(a ? vz : vx) = (n & 1 ? mid[n / 2] : (mid[n / 2] + mid[n / 2 - 1]) * 0.5f) * C->fps; }
    float v = sqrtf(*vx * *vx + *vz * *vz) / C->fps;   /* a frame's way */
    if (path && n && v > 0) {
        int m = C->frames - 1; float dx = *vx / C->fps / v, dz = *vz / C->fps / v, at = 0;   /* along the way only, between half and one and a half times the usual (a foot being put down says little), evened out over three frames */
        for (int f = 1; f <= m; f++) mid[f] = arc_clampf(each[f * 2] * dx + each[f * 2 + 1] * dz, 0.5f * v, 1.5f * v);
        path[0] = path[1] = 0;
        for (int f = 1; f <= m; f++) {
            int a = f > 1 ? f - 1 : C->loop ? m : f, b = f < m ? f + 1 : C->loop ? 1 : f; at += (mid[a] + 2 * mid[f] + mid[b]) * 0.25f; path[f * 3] = at * dx; path[f * 3 + 1] = at * dz;
        }
    }
    free(st); return n > 0;
}
float arc_anim_walk_speed(arc_anim a, int clip) {
    anim_rec *A = anim_get(a); if (!A || clip < 0 || clip >= A->clips) return 0;
    const anim_clip *C = &A->clip[clip]; float x = 0, z = 0;
    if (C->motion && C->duration > 0) for (int f = 1; f < C->frames; f++) { const float *m = C->motion + f * 3; x += sqrtf((m[0] - m[-3]) * (m[0] - m[-3]) + (m[1] - m[-2]) * (m[1] - m[-2])) / C->duration; }   /* along the path */
    else ax_feet_speed(A, C, &x, &z, NULL);
    float v = sqrtf(x * x + z * z); return v < 0.1f * ax_hip_height(A) ? 0 : v;
}
/* one clip: 1 when it has a track now */
static int ax_bake(anim_rec *A, anim_clip *C, int flags, bool named) {
    if (C->motion) return 1;
    if (C->frames < 2) return 0;
    float h = ax_hip_height(A), eps = 0.15f * h; int hips = ax_find(A, AX_HIPS, 0); if (hips < 0) hips = 0;
    int chain[ARC_MAX_JOINTS], nc = 0; for (int j = hips; j >= 0; j = A->parent[j]) chain[nc++] = j;
    size_t nj = (size_t)A->joints; arc_m4 w[ARC_MAX_JOINTS]; int root = -1; bool moves = false, turns = false;
    float *turn = (float *)arc__xalloc(sizeof(float) * (size_t)C->frames);
    for (int c = nc - 1; c >= 0 && root < 0; c--) {   /* from the top down to the hips: the first that travels or turns */
        int j = chain[c]; arc_v3 p0 = { 0, 0, 0 }; arc_quat q0 = { 0, 0, 0, 1 }; float far2 = 0, y = 0;
        for (int f = 0; f < C->frames; f++) {
            ax_world(A, C->keys + (size_t)f * nj, j, w); arc_v3 p = ax_pos(&w[j]); arc_quat q = ax_mat_quat(&w[j]);
            if (!f) { p0 = p; q0 = q; turn[0] = 0; continue; }
            float dx = p.x - p0.x, dz = p.z - p0.z; far2 = fmaxf(far2, dx * dx + dz * dz);
            arc_quat d = arc_quat_mul(q, ax_qconj(q0)); float t = 2 * arc_atan2f(d.y, d.w); while (t - y > ARC_PI) t -= 2 * ARC_PI; while (t - y < -ARC_PI) t += 2 * ARC_PI;   /* the turn about the upright axis, unwound */
            turn[f] = y = t;
        }
        moves = far2 > eps * eps; turns = (flags & ARC_ROOT_TURN) && fabsf(y) > 0.35f; if (moves || turns) root = j;
    }
    C->motion = (float *)arc__xalloc(sizeof(float) * 3 * (size_t)C->frames); memset(C->motion, 0, sizeof(float) * 3 * (size_t)C->frames);
    if (root < 0) {
        float vx, vz; bool ok = (flags & ARC_ROOT_FEET) && (named || C->loop) && ax_feet_speed(A, C, &vx, &vz, C->motion) && sqrtf(vx * vx + vz * vz) > 0.1f * h;
        free(turn); if (!ok) { free(C->motion); C->motion = NULL; }
        return ok;
    }
    anim_trs *K = ax_own_keys(A, C); arc_v3 p0 = { 0, 0, 0 };
    for (int f = 0; f < C->frames; f++) {
        anim_trs *k = K + (size_t)f * nj; ax_world(A, k, root, w); arc_v3 p = ax_pos(&w[root]); if (!f) p0 = p;
        ax_xf x = { 0, 0, turns ? turn[f] : 0 }, at = ax_mul(x, (ax_xf){ p0.x, p0.z, 0 }); x.x = p.x - at.x; x.z = p.z - at.z;   /* w = x * (the joint over where it began) */
        C->motion[f * 3] = x.x; C->motion[f * 3 + 1] = x.z; C->motion[f * 3 + 2] = x.turn;
        arc_m4 up = A->parent[root] >= 0 ? w[A->parent[root]] : A->root, inv = arc_m4_inverse(up); arc_v3 t = arc_m4_mul_point(inv, arc_v3_make(p0.x, p.y, p0.z));
        k[root].t[0] = t.x; k[root].t[1] = t.y; k[root].t[2] = t.z;
        if (turns) { float hf = -x.turn * 0.5f; arc_quat q = arc_quat_mul((arc_quat){ 0, arc_sinf(hf), 0, arc_cosf(hf) }, ax_mat_quat(&w[root])); ax_set_rot(&k[root], ax_qnorm(arc_quat_mul(ax_qconj(ax_mat_quat(&up)), q)), f ? &k[root] - nj : NULL); }
    }
    free(turn); return 1;
}
int arc_anim_root_motion(arc_anim a, const char *clips, int flags) {
    anim_rec *A = anim_get(a); if (!A) return 0;
    int n = 0; for (int c = 0; c < A->clips; c++) if (ax_listed(clips, A->clip[c].name)) n += ax_bake(A, &A->clip[c], flags, clips != NULL);
    A->root_on = true; A->root_flags = flags; free(A->root_clips); A->root_clips = NULL; if (clips) { size_t k = strlen(clips) + 1; A->root_clips = (char *)arc__xalloc(k); memcpy(A->root_clips, clips, k); }
    return n;
}
arc_travel arc_anim_travel(arc_anim a, int clip, float from, float to, bool loop) {
    anim_rec *A = anim_get(a); arc_travel r = { { 0, 0, 0 }, 0 }; if (!A || clip < 0 || clip >= A->clips) return r;
    ax_xf x = ax_between(&A->clip[clip], from, to, loop); r.move = arc_v3_make(x.x, 0, x.z); r.turn = x.turn; return r;
}
void arc_travel_apply(arc_travel t, float scale, arc_v3 *pos, float *yaw) {
    float h = yaw ? *yaw : 0, s = arc_sinf(h), c = arc_cosf(h); if (scale == 0) scale = 1;
    if (pos) { pos->x += (c * t.move.x + s * t.move.z) * scale; pos->z += (-s * t.move.x + c * t.move.z) * scale; }
    if (yaw) *yaw = h + t.turn;
}

/* ---- clips from another skeleton ---- */
/* the pose a skeleton was skinned in, in model space (its rest pose when the file has no bind matrices worth the name) */
static void ax_bind(const anim_rec *A, arc_m4 *b) {
    float far2 = 0; for (int j = 0; j < A->joints; j++) { b[j] = arc_m4_inverse(A->inv_bind[j]); arc_v3 d = arc_v3_sub(ax_pos(&b[j]), ax_pos(&b[0])); far2 = fmaxf(far2, arc_v3_dot(d, d)); }
    if (!(far2 > 1e-8f)) ax_world(A, A->rest, A->joints - 1, b);
}
static arc_quat ax_between_dirs(arc_v3 a, arc_v3 b) {   /* the shortest turn from a to b */
    a = arc_v3_norm(a); b = arc_v3_norm(b); float d = arc_v3_dot(a, b); if (d < -0.999f) return (arc_quat){ 0, 0, 0, 1 };
    arc_v3 c = arc_v3_cross(a, b); return ax_qnorm((arc_quat){ c.x, c.y, c.z, 1 + d });
}
static bool ax_same_name(const char *a, const char *b) {   /* "mixamorig:LeftArm" and "leftarm" */
    const char *p = strrchr(a, ':'); if (p) a = p + 1; p = strrchr(b, ':'); if (p) b = p + 1;
    for (;; a++, b++) { while (*a == '_' || *a == '.' || *a == ' ' || *a == '-') a++; while (*b == '_' || *b == '.' || *b == ' ' || *b == '-') b++; char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x = (char)(x + 32); if (y >= 'A' && y <= 'Z') y = (char)(y + 32); if (x != y) return false; if (!x) return true; }
}
static int ax_match(const anim_rec *D, const anim_rec *S, const char *bones, int *from) {
    int n = 0, ds = 0, ss = 0, dl[ARC_MAX_JOINTS], sl[ARC_MAX_JOINTS]; bool taken[ARC_MAX_JOINTS] = { false }; ax_bone db[ARC_MAX_JOINTS], sb[ARC_MAX_JOINTS];
    for (int j = 0; j < D->joints; j++) { from[j] = -1; db[j] = ax_bone_of(D->names[j]); if (db[j].kind == AX_SPINE) dl[ds++] = j; }
    for (int j = 0; j < S->joints; j++) { sb[j] = ax_bone_of(S->names[j]); if (sb[j].kind == AX_SPINE) sl[ss++] = j; }
    for (const char *p = bones; p && *p;) {   /* "theirs=ours, ..." */
        while (*p == ' ' || *p == ',') p++;
        char x[2][40]; int w = 0, k = 0; for (; *p && *p != ','; p++) { if (*p == '=' && !w) { x[0][k] = 0; w = 1; k = 0; continue; } if (*p != ' ' && k < 39) x[w][k++] = *p; } x[w][k] = 0; if (!w) continue;
        int s = -1, d = -1; for (int j = 0; j < S->joints; j++) if (ax_same_name(S->names[j], x[0])) s = j;
        for (int j = 0; j < D->joints; j++) if (ax_same_name(D->names[j], x[1])) d = j;
        if (s < 0 || d < 0) arc_log("arc_anim_add_clips: no joint \"%s\"", s < 0 ? x[0] : x[1]); else { from[d] = s; taken[s] = true; }
    }
    for (int j = 0; j < D->joints; j++) for (int s = 0; s < S->joints && from[j] < 0; s++) if (!taken[s] && ax_same_name(D->names[j], S->names[s])) { from[j] = s; taken[s] = true; }
    for (int j = 0; j < D->joints; j++) for (int s = 0; s < S->joints && from[j] < 0; s++) if (!taken[s] && db[j].kind != AX_NONE && db[j].kind != AX_SPINE && db[j].kind == sb[s].kind && db[j].side == sb[s].side && db[j].num == sb[s].num) { from[j] = s; taken[s] = true; }
    if (ds != ss) for (int i = 0; i < ds && ss; i++) from[dl[i]] = sl[ds > 1 ? (i * (ss - 1) + (ds - 1) / 2) / (ds - 1) : ss - 1];   /* backs of different lengths: spread along */
    else for (int i = 0; i < ds; i++) if (from[dl[i]] < 0) from[dl[i]] = sl[i];
    for (int j = 0; j < D->joints; j++) n += from[j] >= 0;
    return n;
}
int arc_anim_match(arc_anim to, arc_anim from, const char *bones, int *out) {
    anim_rec *D = anim_get(to), *S = anim_get(from); if (!D || !S) return 0;
    int m[ARC_MAX_JOINTS], n = ax_match(D, S, bones, m); if (out) memcpy(out, m, sizeof(int) * (size_t)D->joints); return n;
}
int arc_anim_add_clips(arc_anim to, arc_anim from, const char *clips, const char *bones) {
    anim_rec *D = anim_get(to), *S = anim_get(from); if (!D || !S || D == S) { arc_log("arc_anim_add_clips: two loaded skeletons, please"); return 0; }
    int map[ARC_MAX_JOINTS], got = ax_match(D, S, bones, map), hd = ax_find(D, AX_HIPS, 0); for (int j = 0; hd < 0 && j < D->joints; j++) if (map[j] >= 0) hd = j;
    if (got < 3 || hd < 0 || map[hd] < 0) { arc_log("arc_anim_add_clips: only %d joints match (hips: %s); say which are which: \"theirs=ours, ...\"", got, hd >= 0 && map[hd] >= 0 ? "yes" : "no"); return 0; }
    int hs = map[hd]; arc_m4 bd[ARC_MAX_JOINTS], bs[ARC_MAX_JOINTS]; ax_bind(D, bd); ax_bind(S, bs);
    /* turn our bind pose's arms and legs to point as theirs do (arms down against arms out), hands along with the forearms; feet stay flat */
    arc_quat rest_d[ARC_MAX_JOINTS], rest_s[ARC_MAX_JOINTS], fix[ARC_MAX_JOINTS], loc[ARC_MAX_JOINTS]; const arc_quat one = { 0, 0, 0, 1 };
    for (int j = 0; j < S->joints; j++) rest_s[j] = ax_mat_quat(&bs[j]);
    for (int j = 0; j < D->joints; j++) {
        ax_bone b = ax_bone_of(D->names[j]); int next = b.kind == AX_ARM ? AX_FOREARM : b.kind == AX_FOREARM ? AX_HAND : b.kind == AX_THIGH ? AX_SHIN : b.kind == AX_SHIN ? AX_FOOT : AX_NONE;
        rest_d[j] = ax_mat_quat(&bd[j]); fix[j] = (b.kind == AX_HAND || b.kind == AX_FINGER) && D->parent[j] >= 0 ? fix[D->parent[j]] : one;
        arc_quat pq = D->parent[j] >= 0 ? rest_d[D->parent[j]] : ax_mat_quat(&D->root); loc[j] = ax_qnorm(arc_quat_mul(ax_qconj(pq), rest_d[j]));
        if (next == AX_NONE || map[j] < 0) continue;
        int e = ax_find(D, next, b.side); if (e < 0 || map[e] < 0) continue;
        arc_v3 dd = arc_v3_sub(ax_pos(&bd[e]), ax_pos(&bd[j])), sd = arc_v3_sub(ax_pos(&bs[map[e]]), ax_pos(&bs[map[j]])); if (arc_v3_len(dd) > 1e-5f && arc_v3_len(sd) > 1e-5f) fix[j] = ax_between_dirs(dd, sd);
    }
    arc_v3 pd = ax_pos(&bd[hd]), ps = ax_pos(&bs[hs]); float k = pd.y > 1e-3f && ps.y > 1e-3f ? pd.y / ps.y : 1; int added = 0;
    for (int c = 0; c < S->clips; c++) {
        const anim_clip *C = &S->clip[c]; if (!ax_listed(clips, C->name)) continue;
        anim_clip *nc = (anim_clip *)realloc(D->clip, sizeof(anim_clip) * (size_t)(D->clips + 1)); if (!nc) break;
        D->clip = nc; anim_clip *N = &D->clip[D->clips]; *N = *C; N->motion = NULL; N->own = (anim_trs *)arc__xalloc(sizeof(anim_trs) * (size_t)C->frames * (size_t)D->joints); N->keys = N->own; N->added = true;
        for (int f = 0; f < C->frames; f++) {
            const anim_trs *sk = C->keys + (size_t)f * S->joints; anim_trs *dk = N->own + (size_t)f * D->joints; arc_quat qs[ARC_MAX_JOINTS], qd[ARC_MAX_JOINTS]; arc_m4 w[ARC_MAX_JOINTS];
            for (int j = 0; j < S->joints; j++) qs[j] = ax_qnorm(arc_quat_mul(S->parent[j] >= 0 ? qs[S->parent[j]] : ax_mat_quat(&S->root), ax_key_quat(&sk[j])));
            ax_world(S, sk, hs, w); arc_v3 at = arc_v3_add(pd, arc_v3_scale(arc_v3_sub(ax_pos(&w[hs]), ps), k));
            for (int j = 0; j < D->joints; j++) {
                arc_quat pq = D->parent[j] >= 0 ? qd[D->parent[j]] : ax_mat_quat(&D->root), l = loc[j]; dk[j] = D->rest[j];
                if (map[j] >= 0) { arc_quat d = arc_quat_mul(qs[map[j]], ax_qconj(rest_s[map[j]])); l = ax_qnorm(arc_quat_mul(ax_qconj(pq), arc_quat_mul(d, arc_quat_mul(fix[j], rest_d[j])))); }
                ax_set_rot(&dk[j], l, f ? &dk[j] - D->joints : NULL); qd[j] = ax_qnorm(arc_quat_mul(pq, l));
            }
            if (D->parent[hd] >= 0) ax_world(D, dk, D->parent[hd], w);
            arc_v3 t = arc_m4_mul_point(arc_m4_inverse(D->parent[hd] >= 0 ? w[D->parent[hd]] : D->root), at); dk[hd].t[0] = t.x; dk[hd].t[1] = t.y; dk[hd].t[2] = t.z;
        }
        D->clips++; added++;
        if (C->motion) { size_t n = sizeof(float) * 3 * (size_t)C->frames; N->motion = (float *)arc__xalloc(n); memcpy(N->motion, C->motion, n); for (int f = 0; f < C->frames; f++) { N->motion[f * 3] *= k; N->motion[f * 3 + 1] *= k; } }
        else if (D->root_on && ax_listed(D->root_clips, N->name)) ax_bake(D, N, D->root_flags, D->root_clips != NULL);
    }
    if (!added) arc_log("arc_anim_add_clips: no clip called \"%s\" there", clips ? clips : "");
    return added;
}
/* hot reload: what the game did to the old one (root motion, clips added) is done to the new one */
static void ax_carry(anim_rec *neu, anim_rec *old) {
    for (int c = 0; c < old->clips; c++) if (old->clip[c].added) {
        if (old->joints != neu->joints) { arc_log("animation reloaded with other joints: clip %s from another skeleton is gone", old->clip[c].name); continue; }
        neu->clip = (anim_clip *)realloc(neu->clip, sizeof(anim_clip) * (size_t)(neu->clips + 1)); neu->clip[neu->clips++] = old->clip[c]; old->clip[c].own = NULL; old->clip[c].motion = NULL;
    }
    if (!old->root_on) return;
    neu->root_on = true; neu->root_flags = old->root_flags; neu->root_clips = old->root_clips; old->root_clips = NULL;
    for (int c = 0; c < neu->clips; c++) if (ax_listed(neu->root_clips, neu->clip[c].name)) ax_bake(neu, &neu->clip[c], neu->root_flags, neu->root_clips != NULL);
}

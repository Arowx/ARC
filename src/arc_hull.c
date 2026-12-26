/* ARC 0.10.62 convex hulls for the physics (included by arc_phys.c, whose maths it uses).
   Building: the points are thinned to the extreme ones along a fixed set of directions, a tetrahedron is grown by the
   point farthest outside it until every point is within a tolerance or there are ARC_HULL_MAX_POINTS corners, then
   triangles in one plane become one face. The hull is kept about its centre of mass, turned to its principal axes
   (Jacobi), so a body's inertia stays three numbers.
   Contacts: separating axes (the faces of both, and only the edge pairs that make a face of the Minkowski difference),
   then clipping. Only + - * / and sqrt, everything in index order: deterministic like the rest. */
#define PH_HV ARC_HULL_MAX_POINTS
#define PH_HF (2 * PH_HV - 4)
#define PH_HE (3 * PH_HV - 6)
#define PH_MAX_HULLS 1024
typedef struct {
    int nv, nf, ne;
    arc_v3 v[PH_HV];                        /* corners, about the centre of mass, along the principal axes */
    arc_v3 n[PH_HF]; float d[PH_HF];        /* faces: dot(n, p) = d */
    uint16_t fs[PH_HF + 1]; uint8_t loop[2 * PH_HE];   /* face f's corners: loop[fs[f] .. fs[f + 1] - 1], counter-clockwise from outside */
    uint8_t e[PH_HE][4];                    /* edges: two corners, two faces */
    arc_v3 com; arc_quat prin;              /* the centre of mass and the principal axes in the model's own frame */
    float vol, radius; arc_v3 i1;           /* volume; the farthest corner; inertia for 1 kg */
    bool dead;                              /* destroyed: the slot is free once no body uses it */
} ph_hull;
static ph_hull *g_hull[PH_MAX_HULLS];       /* [0] unused */
static ph_hull *ph_hull_get(uint32_t id) { return id && id < PH_MAX_HULLS ? g_hull[id] : NULL; }

/* ---- building ---- */
typedef struct { int a, b, c; arc_v3 n; float d; bool gone; } hb_tri;
static bool hb_plane(hb_tri *t, const arc_v3 *p) {
    arc_v3 n = ph_vcross(ph_vsub(p[t->b], p[t->a]), ph_vsub(p[t->c], p[t->a])); float l = ph_vlen(n);
    if (l < 1e-12f) { t->n = ph_v3(0, 0, 0); t->d = 0; return false; }
    t->n = ph_vmul(n, 1.0f / l); t->d = (ph_vdot(t->n, p[t->a]) + ph_vdot(t->n, p[t->b]) + ph_vdot(t->n, p[t->c])) / 3; return true;
}
/* the triangles of the hull of p (about unit size), growing from a tetrahedron; returns their number, 0 = flat */
#define HB_TRIS 1024
static int hb_grow(const arc_v3 *p, int n, float tol, hb_tri *t) {
    int i0 = 0, i1 = 0, i2 = -1, i3 = -1; float best = -1;
    for (int i = 1; i < n; i++) if (p[i].x < p[i0].x) i0 = i;
    for (int i = 0; i < n; i++) { float l = ph_vlen(ph_vsub(p[i], p[i0])); if (l > best) { best = l; i1 = i; } }
    arc_v3 ab = ph_vnorm(ph_vsub(p[i1], p[i0])); best = 1e-3f;
    for (int i = 0; i < n; i++) { float l = ph_vlen(ph_vcross(ab, ph_vsub(p[i], p[i0]))); if (l > best) { best = l; i2 = i; } }
    if (i2 < 0) return 0;
    arc_v3 nn = ph_vnorm(ph_vcross(ab, ph_vsub(p[i2], p[i0]))); best = 1e-3f;
    for (int i = 0; i < n; i++) { float l = fabsf(ph_vdot(nn, ph_vsub(p[i], p[i0]))); if (l > best) { best = l; i3 = i; } }
    if (i3 < 0) return 0;
    if (ph_vdot(nn, ph_vsub(p[i3], p[i0])) > 0) { int s = i1; i1 = i2; i2 = s; }   /* the fourth point behind the first face */
    int nt = 0;
    t[nt++] = (hb_tri){ .a = i0, .b = i1, .c = i2 }; t[nt++] = (hb_tri){ .a = i0, .b = i3, .c = i1 };
    t[nt++] = (hb_tri){ .a = i1, .b = i3, .c = i2 }; t[nt++] = (hb_tri){ .a = i2, .b = i3, .c = i0 };
    for (int i = 0; i < 4; i++) hb_plane(&t[i], p);
    for (int used = 4; used < PH_HV; used++) {
        int most = -1; float fd = tol;
        for (int i = 0; i < n; i++) {
            float o = -1e30f; for (int k = 0; k < nt; k++) o = fmaxf(o, ph_vdot(t[k].n, p[i]) - t[k].d);
            if (o > fd) { fd = o; most = i; }
        }
        if (most < 0) break;
        int he[3 * PH_HF][2], nh = 0;   /* the horizon: edges of faces that see the point, whose other side does not */
        for (int k = 0; k < nt; k++) t[k].gone = ph_vdot(t[k].n, p[most]) - t[k].d > 1e-6f;
        for (int k = 0; k < nt; k++) if (t[k].gone) {
            int q[3] = { t[k].a, t[k].b, t[k].c };
            for (int e = 0; e < 3; e++) {
                int a = q[e], b = q[(e + 1) % 3]; bool inner = false;
                for (int m = 0; m < nt && !inner; m++) if (t[m].gone && m != k) inner = (t[m].a == b && t[m].b == a) || (t[m].b == b && t[m].c == a) || (t[m].c == b && t[m].a == a);
                if (!inner && nh < 3 * PH_HF) { he[nh][0] = a; he[nh][1] = b; nh++; }
            }
        }
        int keep = 0; for (int k = 0; k < nt; k++) if (!t[k].gone) t[keep++] = t[k];
        nt = keep;
        for (int e = 0; e < nh && nt < HB_TRIS; e++) { t[nt] = (hb_tri){ .a = he[e][0], .b = he[e][1], .c = most }; hb_plane(&t[nt], p); nt++; }
    }
    return nt;
}
/* triangles -> faces with corner loops and edges; merge = join triangles that lie in one plane */
static bool hb_faces(ph_hull *H, const arc_v3 *p, const hb_tri *t, int nt, bool merge, int *corner) {
    int grp[HB_TRIS]; for (int i = 0; i < nt; i++) grp[i] = -1;
    int map[PH_HV * 2], nmap = 0, nl = 0; H->nf = 0; H->ne = 0;
    for (int s = 0; s < nt; s++) {
        if (grp[s] >= 0) continue;
        if (H->nf >= PH_HF) return false;
        int f = H->nf, st[HB_TRIS], ns = 0; grp[s] = f; st[ns++] = s;
        for (int q = 0; q < ns && merge; q++) {   /* spread over shared edges while the plane is the seed's */
            const hb_tri *A = &t[st[q]];
            for (int m = 0; m < nt; m++) {
                if (grp[m] >= 0 || ph_vdot(t[m].n, t[s].n) < 0.9998f) continue;
                const hb_tri *B = &t[m]; int qa[3] = { A->a, A->b, A->c }, qb[3] = { B->a, B->b, B->c }; bool adj = false;
                for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) adj = adj || (qa[i] == qb[(j + 1) % 3] && qa[(i + 1) % 3] == qb[j]);
                if (!adj) continue;
                if (fabsf(ph_vdot(t[s].n, p[B->a]) - t[s].d) > 2e-3f || fabsf(ph_vdot(t[s].n, p[B->b]) - t[s].d) > 2e-3f || fabsf(ph_vdot(t[s].n, p[B->c]) - t[s].d) > 2e-3f) continue;
                grp[m] = f; st[ns++] = m;
            }
        }
        int be[3 * PH_HF][2], nb = 0;             /* its outline: edges used once within the group */
        for (int q = 0; q < ns; q++) {
            int v[3] = { t[st[q]].a, t[st[q]].b, t[st[q]].c };
            for (int e = 0; e < 3; e++) {
                int a = v[e], b = v[(e + 1) % 3]; bool inner = false;
                for (int r = 0; r < ns && !inner; r++) if (r != q) { const hb_tri *B = &t[st[r]]; inner = (B->a == b && B->b == a) || (B->b == b && B->c == a) || (B->c == b && B->a == a); }
                if (!inner) { if (nb >= 3 * PH_HF) return false; be[nb][0] = a; be[nb][1] = b; nb++; }
            }
        }
        if (nb < 3 || nl + nb > 2 * PH_HE) return false;
        H->fs[f] = (uint16_t)nl; int cur = 0; arc_v3 nw = ph_v3(0, 0, 0);
        for (int q = 0; q < nb; q++) {
            int a = be[cur][0], c = -1; for (int k = 0; k < nmap; k++) if (map[k] == a) c = k;
            if (c < 0) { if (nmap >= PH_HV) return false; c = nmap; map[nmap++] = a; }
            for (int k = H->fs[f]; k < nl; k++) if (H->loop[k] == c) return false;   /* a pinched outline */
            H->loop[nl++] = (uint8_t)c;
            arc_v3 A = p[a], B = p[be[cur][1]]; nw = ph_vadd(nw, ph_v3((A.y - B.y) * (A.z + B.z), (A.z - B.z) * (A.x + B.x), (A.x - B.x) * (A.y + B.y)));
            int nx = -1; for (int k = 0; k < nb; k++) if (be[k][0] == be[cur][1]) nx = k;
            if (nx < 0) return false;
            cur = nx;
        }
        if (cur != 0 || ph_vlen(nw) < 1e-9f) return false;
        H->n[f] = ph_vnorm(nw); H->nf++;
    }
    H->fs[H->nf] = (uint16_t)nl; H->nv = nmap;
    for (int f = 0; f < H->nf; f++) for (int k = H->fs[f]; k < H->fs[f + 1]; k++) {
        int a = H->loop[k], b = H->loop[k + 1 < H->fs[f + 1] ? k + 1 : H->fs[f]], g = -1;
        for (int q = 0; q < H->nf && g < 0; q++) if (q != f) for (int m = H->fs[q]; m < H->fs[q + 1]; m++) if (H->loop[m] == b && H->loop[m + 1 < H->fs[q + 1] ? m + 1 : H->fs[q]] == a) g = q;
        if (g < 0) return false;
        if (f < g) { if (H->ne >= PH_HE) return false; uint8_t *e = H->e[H->ne++]; e[0] = (uint8_t)a; e[1] = (uint8_t)b; e[2] = (uint8_t)f; e[3] = (uint8_t)g; }
    }
    memcpy(corner, map, sizeof(int) * (size_t)nmap);
    return H->nv - H->ne + H->nf == 2 && H->nf >= 4;   /* Euler: closed */
}
static void hb_eigen(float C[3][3], arc_v3 ax[3]) {   /* symmetric 3 x 3: its axes (Jacobi), right-handed; nearly round shapes keep their own */
    float V[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, tr = C[0][0] + C[1][1] + C[2][2];
    for (int sweep = 0; sweep < 12; sweep++) for (int k = 0; k < 3; k++) {
        int p = k == 2 ? 1 : 0, q = k == 0 ? 1 : 2; float a = C[p][q];
        if (fabsf(a) <= 1e-4f * tr) continue;
        float th = (C[q][q] - C[p][p]) / (2 * a), t = (th >= 0 ? 1.0f : -1.0f) / (fabsf(th) + sqrtf(th * th + 1)), c = 1.0f / sqrtf(t * t + 1), s = t * c;
        for (int i = 0; i < 3; i++) { float x = C[i][p], y = C[i][q]; C[i][p] = c * x - s * y; C[i][q] = s * x + c * y; }
        for (int i = 0; i < 3; i++) { float x = C[p][i], y = C[q][i]; C[p][i] = c * x - s * y; C[q][i] = s * x + c * y; }
        for (int i = 0; i < 3; i++) { float x = V[i][p], y = V[i][q]; V[i][p] = c * x - s * y; V[i][q] = s * x + c * y; }
    }
    for (int k = 0; k < 3; k++) ax[k] = ph_v3(V[0][k], V[1][k], V[2][k]);
    ax[0] = ph_vnorm(ax[0]); ax[2] = ph_vnorm(ph_vcross(ax[0], ax[1])); ax[1] = ph_vcross(ax[2], ax[0]);
}
static arc_quat rg_quat_basis(arc_v3 x, arc_v3 y, arc_v3 z);
static bool ph_hull_used(uint32_t id) {
    for (int w = 0; w < PH_MAX_WORLDS; w++) if (g_ph[w].used) for (int i = 1; i < g_ph[w].max_bodies; i++) if (g_ph[w].b[i].used && g_ph[w].b[i].shape == ARC_SHAPE_HULL && g_ph[w].b[i].hull == id) return true;
    return false;
}
arc_hull arc_hull_create(const arc_v3 *pts, int count) {
    arc_hull none = { 0 };
    if (!pts || count < 4) { arc_log("arc_hull_create: at least 4 points"); return none; }
    arc_v3 lo = pts[0], hi = pts[0];
    for (int i = 0; i < count; i++) {
        arc_v3 q = pts[i]; if (!(fabsf(q.x) < 1e9f && fabsf(q.y) < 1e9f && fabsf(q.z) < 1e9f)) { arc_log("arc_hull_create: point %d is not a number", i); return none; }
        lo = ph_v3(fminf(lo.x, q.x), fminf(lo.y, q.y), fminf(lo.z, q.z)); hi = ph_v3(fmaxf(hi.x, q.x), fmaxf(hi.y, q.y), fmaxf(hi.z, q.z));
    }
    arc_v3 mid = ph_vmul(ph_vadd(lo, hi), 0.5f), ex = ph_vsub(hi, lo); float size = fmaxf(ex.x, fmaxf(ex.y, ex.z));
    if (size < 1e-4f) { arc_log("arc_hull_create: the points are all in one place"); return none; }
    /* the candidates: the farthest point each way over a cube of directions (at about unit size, about the middle) */
    enum { DG = 9, DN = DG * DG * 6 };
    arc_v3 *c = (arc_v3 *)malloc(sizeof(arc_v3) * DN); hb_tri *t = (hb_tri *)malloc(sizeof(hb_tri) * HB_TRIS); ph_hull *H = (ph_hull *)calloc(1, sizeof *H);
    int nc = 0;
    if (count <= DN) { for (int i = 0; i < count; i++) c[nc++] = ph_vmul(ph_vsub(pts[i], mid), 1.0f / size); }
    else for (int f = 0; f < 6; f++) for (int a = 0; a < DG; a++) for (int b = 0; b < DG; b++) {
        float u = (float)a / (DG - 1) * 2 - 1, v = (float)b / (DG - 1) * 2 - 1, s = f & 1 ? 1.0f : -1.0f;
        arc_v3 d = f < 2 ? ph_v3(s, u, v) : f < 4 ? ph_v3(u, s, v) : ph_v3(u, v, s); int bi = 0; float bd = -1e30f;
        for (int i = 0; i < count; i++) { float q = ph_vdot(d, pts[i]); if (q > bd) { bd = q; bi = i; } }
        c[nc++] = ph_vmul(ph_vsub(pts[bi], mid), 1.0f / size);
    }
    int corner[PH_HV * 2], nt = hb_grow(c, nc, 2e-3f, t);
    bool ok = nt > 0 && (hb_faces(H, c, t, nt, true, corner) || hb_faces(H, c, t, nt, false, corner));
    if (!ok) { arc_log(nt ? "arc_hull_create: could not close the hull of these points" : "arc_hull_create: the points are flat (a hull needs some thickness)"); free(c); free(t); free(H); return none; }
    /* volume, centre of mass and inertia from tetrahedra to the middle */
    float vol = 0, C[3][3] = { { 0 } }; arc_v3 com = ph_v3(0, 0, 0);
    for (int f = 0; f < H->nf; f++) for (int k = H->fs[f] + 1; k + 1 < H->fs[f + 1]; k++) {
        arc_v3 q[3] = { c[corner[H->loop[H->fs[f]]]], c[corner[H->loop[k]]], c[corner[H->loop[k + 1]]] }, s = ph_vadd(q[0], ph_vadd(q[1], q[2]));
        float det = ph_vdot(q[0], ph_vcross(q[1], q[2])); vol += det / 6; com = ph_vadd(com, ph_vmul(s, det / 24));
        const float *Q[4] = { &q[0].x, &q[1].x, &q[2].x, &s.x };
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int m = 0; m < 4; m++) C[i][j] += det / 120 * Q[m][i] * Q[m][j];
    }
    if (vol < 1e-7f) { arc_log("arc_hull_create: the points are flat (a hull needs some thickness)"); free(c); free(t); free(H); return none; }
    com = ph_vmul(com, 1.0f / vol);
    { const float *m = &com.x; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) C[i][j] = C[i][j] / vol - m[i] * m[j]; }
    arc_v3 ax[3]; hb_eigen(C, ax);
    H->com = ph_vadd(mid, ph_vmul(com, size)); H->prin = rg_quat_basis(ax[0], ax[1], ax[2]); H->vol = vol * size * size * size;
    ph_qmat(H->prin, ax);
    float s2 = size * size; H->i1 = ph_v3((C[1][1] + C[2][2]) * s2, (C[0][0] + C[2][2]) * s2, (C[0][0] + C[1][1]) * s2);
    for (int i = 0; i < H->nv; i++) { H->v[i] = ph_to_local(ax, ph_vmul(ph_vsub(c[corner[i]], com), size)); H->radius = fmaxf(H->radius, ph_vlen(H->v[i])); }
    for (int f = 0; f < H->nf; f++) {
        H->n[f] = ph_vnorm(ph_to_local(ax, H->n[f])); H->d[f] = -1e30f;
        for (int k = H->fs[f]; k < H->fs[f + 1]; k++) H->d[f] = fmaxf(H->d[f], ph_vdot(H->n[f], H->v[H->loop[k]]));
    }
    free(c); free(t);
    for (uint32_t id = 1; id < PH_MAX_HULLS; id++) {
        if (g_hull[id] && g_hull[id]->dead && !ph_hull_used(id)) { free(g_hull[id]); g_hull[id] = NULL; }
        if (!g_hull[id]) { g_hull[id] = H; return (arc_hull){ id }; }
    }
    arc_log("arc_hull_create: more than %d hulls", PH_MAX_HULLS - 1); free(H); return none;
}
arc_hull arc_hull_from_mesh(arc_mesh m, arc_v3 scale) {
    arc_hull none = { 0 };
    if (!m.id || m.id >= ARC__MAX_MESHES || !arc__meshes[m.id].used || !arc__meshes[m.id].v) { arc_log("arc_hull_from_mesh: no mesh, or it is still loading"); return none; }
    if (scale.x == 0 && scale.y == 0 && scale.z == 0) scale = ph_v3(1, 1, 1);
    int n = arc__meshes[m.id].vcount; for (uint32_t p = arc__mesh_first_part(m.id); p; p = arc__meshes[p].part_next) n += arc__meshes[p].vcount;
    arc_v3 *v = (arc_v3 *)arc__xalloc(sizeof(arc_v3) * (size_t)n); int k = 0;
    for (uint32_t p = m.id; p; p = p == m.id ? arc__mesh_first_part(m.id) : arc__meshes[p].part_next)
        for (int i = 0; i < arc__meshes[p].vcount; i++) { const arc_vertex *q = &arc__meshes[p].v[i]; v[k++] = ph_v3(q->px * scale.x, q->py * scale.y, q->pz * scale.z); }
    arc_hull h = arc_hull_create(v, k); free(v); return h;
}
void arc_hull_destroy(arc_hull h) { ph_hull *H = ph_hull_get(h.id); if (H) H->dead = true; }
static bool ph_hull_ok(arc_hull h) { ph_hull *H = ph_hull_get(h.id); return H && !H->dead; }
static arc_v3 ph_hull_model(const ph_hull *H, arc_v3 v) { arc_v3 ax[3]; ph_qmat(H->prin, ax); return ph_vadd(H->com, ph_to_world(ax, v)); }
int arc_hull_points(arc_hull h, arc_v3 *out, int max) {
    if (!ph_hull_ok(h)) return 0;
    const ph_hull *H = g_hull[h.id]; for (int i = 0; i < H->nv && i < max && out; i++) out[i] = ph_hull_model(H, H->v[i]);
    return H->nv;
}
float arc_hull_volume(arc_hull h) { return ph_hull_ok(h) ? g_hull[h.id]->vol : 0; }
arc_v3 arc_hull_center(arc_hull h) { return ph_hull_ok(h) ? g_hull[h.id]->com : ph_v3(0, 0, 0); }
arc_mesh arc_hull_mesh(arc_hull h, uint32_t rgb) {
    arc_mesh none = { 0 }; if (!ph_hull_ok(h)) return none;
    const ph_hull *H = g_hull[h.id]; arc_v3 ax[3]; ph_qmat(H->prin, ax);
    static arc_vertex v[2 * PH_HE * 3]; int n = 0; memset(v, 0, sizeof v);
    for (int f = 0; f < H->nf; f++) {
        arc_v3 nn = ph_to_world(ax, H->n[f]), t1, t2; ph_tangents(nn, &t1, &t2);
        for (int k = H->fs[f] + 1; k + 1 < H->fs[f + 1]; k++) {
            int q[3] = { H->loop[H->fs[f]], H->loop[k], H->loop[k + 1] };
            for (int j = 0; j < 3; j++) { arc_v3 p = ph_hull_model(H, H->v[q[j]]); v[n++] = (arc_vertex){ .px = p.x, .py = p.y, .pz = p.z, .nx = nn.x, .ny = nn.y, .nz = nn.z, .color = arc_vcol(rgb), .u = ph_vdot(p, t1), .v = ph_vdot(p, t2) }; }
        }
    }
    return arc_mesh_create(v, n, NULL, 0);
}

/* ---- a body's outside frame (the model's origin and axes) and its inside one (centre of mass, principal axes) ---- */
static arc_v3 ph_qrot(arc_quat q, arc_v3 v) { arc_v3 ax[3]; ph_qmat(q, ax); return ph_to_world(ax, v); }
static void ph_to_outside(const ph_body *b, arc_v3 *p, arc_quat *q) {
    const ph_hull *H = b->shape == ARC_SHAPE_HULL ? ph_hull_get(b->hull) : NULL; *p = b->pos; *q = b->q; if (!H) return;
    *q = ph_qnorm(arc_quat_mul(b->q, ph_qconj(H->prin))); *p = ph_vsub(b->pos, ph_qrot(*q, H->com));
}
static void ph_to_inside(const ph_body *b, arc_v3 *p, arc_quat *q) {
    const ph_hull *H = b->shape == ARC_SHAPE_HULL ? ph_hull_get(b->hull) : NULL; if (!H) return;
    *p = ph_vadd(*p, ph_qrot(*q, H->com)); *q = ph_qnorm(arc_quat_mul(*q, H->prin));
}

/* ---- contacts ---- */
/* a hull or a box placed in the world, moved by -org (small numbers keep their digits far from the origin) */
typedef struct {
    int nv, nf, ne; arc_v3 v[PH_HV], n[PH_HF], ek[PH_HE], c; float d[PH_HF], r;   /* ek: cross of an edge's two face normals */
    const uint16_t *fs; const uint8_t *loop; const uint8_t (*e)[4];
} ph_poly;
static const uint16_t ph_box_fs[7] = { 0, 4, 8, 12, 16, 20, 24 };
static const uint8_t ph_box_loop[24] = { 0, 4, 6, 2, 1, 3, 7, 5, 0, 1, 5, 4, 2, 6, 7, 3, 0, 2, 3, 1, 4, 5, 7, 6 };   /* -x +x -y +y -z +z */
static const uint8_t ph_box_e[12][4] = { { 0, 1, 2, 4 }, { 2, 3, 3, 4 }, { 4, 5, 2, 5 }, { 6, 7, 3, 5 }, { 0, 2, 0, 4 }, { 1, 3, 1, 4 },
                                         { 4, 6, 0, 5 }, { 5, 7, 1, 5 }, { 0, 4, 0, 2 }, { 1, 5, 1, 2 }, { 2, 6, 0, 3 }, { 3, 7, 1, 3 } };
static bool ph_poly_of(const ph_body *b, arc_v3 org, ph_poly *P) {
    arc_v3 ax[3]; ph_qmat(b->q, ax); arc_v3 c = ph_vsub(b->pos, org); P->c = c; P->r = b->shape == ARC_SHAPE_HULL ? b->size.x * 0.75f : fminf(b->size.x, fminf(b->size.y, b->size.z));
    if (b->shape == ARC_SHAPE_HULL) {
        const ph_hull *H = ph_hull_get(b->hull); if (!H) return false;
        P->nv = H->nv; P->nf = H->nf; P->ne = H->ne; P->fs = H->fs; P->loop = H->loop; P->e = H->e;
        for (int i = 0; i < P->nv; i++) P->v[i] = ph_vadd(c, ph_to_world(ax, H->v[i]));
        for (int i = 0; i < P->nf; i++) { P->n[i] = ph_to_world(ax, H->n[i]); P->d[i] = H->d[i] + ph_vdot(P->n[i], c); }
    } else {
        const float *h = &b->size.x; P->nv = 8; P->nf = 6; P->ne = 12; P->fs = ph_box_fs; P->loop = ph_box_loop; P->e = ph_box_e;
        for (int i = 0; i < 8; i++) P->v[i] = ph_vadd(c, ph_to_world(ax, ph_v3(i & 1 ? h[0] : -h[0], i & 2 ? h[1] : -h[1], i & 4 ? h[2] : -h[2])));
        for (int i = 0; i < 6; i++) { P->n[i] = i & 1 ? ax[i / 2] : ph_vmul(ax[i / 2], -1); P->d[i] = h[i / 2] + ph_vdot(P->n[i], c); }
    }
    for (int i = 0; i < P->ne; i++) P->ek[i] = ph_vcross(P->n[P->e[i][0 + 2]], P->n[P->e[i][3]]);
    return true;
}
/* the best face of A: the largest gap to B's corners (negative: overlap) */
static float ph_face_gap(const ph_poly *A, const arc_v3 *v, int nv, int *face) {
    float best = -1e30f;
    for (int f = 0; f < A->nf; f++) {
        float lo = 1e30f; for (int i = 0; i < nv; i++) { float s = ph_vdot(A->n[f], v[i]); if (s < lo) lo = s; }
        lo -= A->d[f]; if (lo > best) { best = lo; *face = f; }
        if (best > ph_margin) return best;
    }
    return best;
}
/* poly in[n] clipped to the prism over face f of R; contacts where it is under the face. rn = R's face normal */
static void ph_clip_face(const ph_poly *R, int f, const arc_v3 *in, int n, ph_contact *c) {
    arc_v3 b0[PH_HV * 2 + 8], b1[PH_HV * 2 + 8]; arc_v3 *src = b0, *dst = b1; arc_v3 rn = R->n[f];
    memcpy(b0, in, sizeof(arc_v3) * (size_t)n);
    for (int k = R->fs[f]; k < R->fs[f + 1] && n; k++) {
        arc_v3 p = R->v[R->loop[k]], q = R->v[R->loop[k + 1 < R->fs[f + 1] ? k + 1 : R->fs[f]]], side = ph_vnorm(ph_vcross(ph_vsub(q, p), rn));
        n = ph_clip_poly(src, n, side, ph_vdot(side, p), dst); arc_v3 *t = src; src = dst; dst = t;
    }
    for (int k = 0; k < n; k++) { float s = ph_vdot(src[k], rn) - R->d[f]; if (s <= ph_margin) ph_cadd(c, ph_vsub(src[k], ph_vmul(rn, s * 0.5f)), -s); }
}
static int ph_face_against(const ph_poly *P, arc_v3 n) { int f = 0; float lo = 1e30f; for (int i = 0; i < P->nf; i++) { float s = ph_vdot(P->n[i], n); if (s < lo) { lo = s; f = i; } } return f; }
static int ph_face_corners(const ph_poly *P, int f, arc_v3 *out) { int n = 0; for (int k = P->fs[f]; k < P->fs[f + 1]; k++) out[n++] = P->v[P->loop[k]]; return n; }
static void ph_contact_move(ph_contact *c, arc_v3 org) { for (int i = 0; i < c->np; i++) c->p[i] = ph_vadd(c->p[i], org); }
static bool ph_poly_poly(const ph_poly *A, const ph_poly *B, ph_contact *c) {
    int fa = 0, fb = 0; float ga = ph_face_gap(A, B->v, B->nv, &fa); if (ga > ph_margin) return false;
    float gb = ph_face_gap(B, A->v, A->nv, &fb); if (gb > ph_margin) return false;
    float ge = -1e30f; int ea = -1, eb = -1; arc_v3 en = ph_v3(0, 1, 0);
    for (int i = 0; i < A->ne; i++) {
        arc_v3 ka = A->ek[i]; if (ph_vdot(ka, ka) < 4e-4f) continue;   /* (a crease of about a degree: no real edge) */
        arc_v3 a = A->n[A->e[i][2]], b = A->n[A->e[i][3]], p = A->v[A->e[i][0]], da = ph_vsub(A->v[A->e[i][1]], p); float la = ph_vdot(da, da);
        for (int j = 0; j < B->ne; j++) {
            arc_v3 kb = B->ek[j];
            /* their arcs on the unit sphere cross (B turned inside out): only then can this pair hold the nearest points */
            float cba = -ph_vdot(B->n[B->e[j][2]], ka), dba = -ph_vdot(B->n[B->e[j][3]], ka); if (cba * dba >= 0) continue;
            float adc = ph_vdot(a, kb), bdc = ph_vdot(b, kb); if (adc * bdc >= 0 || cba * bdc <= 0) continue;
            arc_v3 q = B->v[B->e[j][0]], db = ph_vsub(B->v[B->e[j][1]], q), L = ph_vcross(da, db); float l2 = ph_vdot(L, L);
            if (l2 < 2.5e-5f * la * ph_vdot(db, db)) continue;          /* parallel: the faces say it better */
            L = ph_vmul(L, 1.0f / sqrtf(l2)); if (ph_vdot(L, ph_vsub(p, A->c)) < 0) L = ph_vmul(L, -1);
            float g = ph_vdot(L, ph_vsub(q, p)); if (g > ph_margin) return false;
            if (g > ge) { ge = g; ea = i; eb = j; en = L; }
        }
    }
    bool ref_b = gb > ga + 0.0005f + 0.02f * fabsf(ga); float gf = ref_b ? gb : ga;   /* the first stays unless clearly worse: steadier */
    if (ea >= 0 && ge > gf + 0.001f + 0.05f * fabsf(ge)) {
        arc_v3 c1, c2; ph_closest_seg_seg(A->v[A->e[ea][0]], A->v[A->e[ea][1]], B->v[B->e[eb][0]], B->v[B->e[eb][1]], &c1, &c2);
        c->n = en; ph_cadd(c, ph_vmul(ph_vadd(c1, c2), 0.5f), -ge); return true;
    }
    const ph_poly *R = ref_b ? B : A, *I = ref_b ? A : B; int f = ref_b ? fb : fa; arc_v3 rn = R->n[f], in[PH_HV];
    c->n = ref_b ? ph_vmul(rn, -1) : rn;
    int n = ph_face_corners(I, ph_face_against(I, rn), in);
    ph_clip_face(R, f, in, n, c);
    if (c->np == 0) {   /* beside the face: the corner nearest it */
        int bi = 0; float lo = 1e30f; for (int i = 0; i < I->nv; i++) { float s = ph_vdot(I->v[i], rn); if (s < lo) { lo = s; bi = i; } }
        float s = lo - R->d[f]; ph_cadd(c, ph_vsub(I->v[bi], ph_vmul(rn, s * 0.5f)), -s);
    }
    return true;
}
/* the point of a hull nearest p; false when p is inside (then *face, *gap: the nearest way out, gap < 0) */
static bool ph_poly_closest(const ph_poly *P, arc_v3 p, arc_v3 *out, int *face, float *gap) {
    float best = -1e30f; for (int f = 0; f < P->nf; f++) { float s = ph_vdot(P->n[f], p) - P->d[f]; if (s > best) { best = s; *face = f; } }
    *gap = best; if (best <= 1e-6f) return false;
    float bd = 1e30f;
    for (int f = 0; f < P->nf; f++) {   /* it lies on a face that sees p */
        float s = ph_vdot(P->n[f], p) - P->d[f]; if (s <= 0 || s * s >= bd) continue;
        arc_v3 q = ph_vsub(p, ph_vmul(P->n[f], s)); bool in = true;
        for (int k = P->fs[f]; k < P->fs[f + 1]; k++) {
            arc_v3 a = P->v[P->loop[k]], b = P->v[P->loop[k + 1 < P->fs[f + 1] ? k + 1 : P->fs[f]]];
            if (ph_vdot(ph_vcross(ph_vsub(b, a), P->n[f]), ph_vsub(q, a)) <= 0) continue;
            in = false; arc_v3 e = ph_closest_on_seg(p, a, b), d = ph_vsub(e, p); float l2 = ph_vdot(d, d); if (l2 < bd) { bd = l2; *out = e; }
        }
        if (in) { bd = s * s; *out = q; }
    }
    return true;
}
static bool ph_sphere_poly(arc_v3 p, float r, const ph_poly *P, ph_contact *c) {   /* contact from the sphere to the hull */
    arc_v3 q = p; int f = 0; float gap = 0;
    if (ph_poly_closest(P, p, &q, &f, &gap)) {
        arc_v3 d = ph_vsub(q, p); float l = ph_vlen(d); if (l >= r + ph_margin) return false;
        c->n = l > 1e-6f ? ph_vmul(d, 1.0f / l) : ph_vmul(P->n[f], -1); ph_cadd(c, ph_vadd(p, ph_vmul(c->n, r - (r - l) * 0.5f)), r - l); return true;
    }
    c->n = ph_vmul(P->n[f], -1); ph_cadd(c, ph_vadd(p, ph_vmul(c->n, (r + gap) * 0.5f)), r - gap); return true;
}
static bool ph_capsule_poly(arc_v3 p0, arc_v3 p1, float r, const ph_poly *P, ph_contact *c) {   /* contact from the capsule to the hull */
    /* the nearest points of the middle line and the hull: an end against it, or the line against an edge */
    float bd = 1e30f; arc_v3 bs = p0, bq = p0; bool inside = false; int f = 0; float gap = 0;
    for (int i = 0; i < 2 && !inside; i++) { arc_v3 s = i ? p1 : p0, q = s; if (!ph_poly_closest(P, s, &q, &f, &gap)) { inside = true; break; } arc_v3 d = ph_vsub(q, s); float l2 = ph_vdot(d, d); if (l2 < bd) { bd = l2; bs = s; bq = q; } }
    if (!inside) {   /* does the line pass through? clip it by every face */
        float t0 = 0, t1 = 1; arc_v3 d = ph_vsub(p1, p0); bool miss = false;
        for (int k = 0; k < P->nf && !miss; k++) {
            float s = ph_vdot(P->n[k], p0) - P->d[k], v = ph_vdot(P->n[k], d);
            if (fabsf(v) < 1e-9f) { if (s > 0) miss = true; } else if (v < 0) t0 = fmaxf(t0, -s / v); else t1 = fminf(t1, -s / v);
            if (t0 > t1) miss = true;
        }
        inside = !miss;
    }
    arc_v3 seg[2] = { p0, p1 };
    if (!inside) {
        for (int e = 0; e < P->ne; e++) { arc_v3 c1, c2; ph_closest_seg_seg(p0, p1, P->v[P->e[e][0]], P->v[P->e[e][1]], &c1, &c2); arc_v3 d = ph_vsub(c2, c1); float l2 = ph_vdot(d, d); if (l2 < bd * 0.9999f) { bd = l2; bs = c1; bq = c2; } }
        float l = sqrtf(bd); if (l >= r + ph_margin) return false;
        c->n = l > 1e-6f ? ph_vmul(ph_vsub(bq, bs), 1.0f / l) : ph_v3(0, -1, 0);
        f = ph_face_against(P, c->n);
        if (ph_vdot(P->n[f], c->n) > -0.995f) { ph_cadd(c, ph_vadd(bs, ph_vmul(c->n, r - (r - l) * 0.5f)), r - l); return true; }
    } else {         /* the least push out: along a face, or across an edge and the line */
        float gf = ph_face_gap(P, seg, 2, &f), ge = -1e30f; int be = -1; arc_v3 en = ph_v3(0, 1, 0), d = ph_vsub(p1, p0);
        for (int e = 0; e < P->ne; e++) {
            arc_v3 a = P->v[P->e[e][0]], L = ph_vcross(ph_vsub(P->v[P->e[e][1]], a), d); float l = ph_vlen(L); if (l < 1e-6f || ph_vdot(P->ek[e], P->ek[e]) < 4e-4f) continue;
            L = ph_vmul(L, 1.0f / l); if (ph_vdot(L, ph_vsub(a, P->c)) < 0) L = ph_vmul(L, -1);
            if (ph_vdot(ph_vcross(P->n[P->e[e][2]], L), P->ek[e]) < 0 || ph_vdot(ph_vcross(L, P->n[P->e[e][3]]), P->ek[e]) < 0) continue;   /* the hull does not end there that way */
            float g = ph_vdot(L, ph_vsub(p0, a)); if (g > ge) { ge = g; be = e; en = L; }
        }
        if (be >= 0 && ge > gf + 0.001f) {
            arc_v3 c1, c2; ph_closest_seg_seg(p0, p1, P->v[P->e[be][0]], P->v[P->e[be][1]], &c1, &c2);
            c->n = ph_vmul(en, -1); ph_cadd(c, ph_vmul(ph_vadd(c1, c2), 0.5f), r - ge); return true;
        }
    }
    /* along a face: the line cut to the face, a contact at each end */
    arc_v3 rn = P->n[f], d = ph_vsub(p1, p0); float t0 = 0, t1 = 1; c->n = ph_vmul(rn, -1);
    for (int k = P->fs[f]; k < P->fs[f + 1]; k++) {
        arc_v3 a = P->v[P->loop[k]], b = P->v[P->loop[k + 1 < P->fs[f + 1] ? k + 1 : P->fs[f]]], side = ph_vnorm(ph_vcross(ph_vsub(b, a), rn));
        float s = ph_vdot(side, ph_vsub(p0, a)), v = ph_vdot(side, d);
        if (fabsf(v) < 1e-9f) { if (s > 0) t1 = -1; } else if (v < 0) t0 = fmaxf(t0, -s / v); else t1 = fminf(t1, -s / v);
    }
    if (t0 > t1) { float s0 = ph_vdot(rn, p0), s1 = ph_vdot(rn, p1); t0 = t1 = inside ? (s0 < s1 ? 0.0f : 1.0f) : 0; if (!inside) { float l = sqrtf(bd); ph_cadd(c, ph_vadd(bs, ph_vmul(c->n, r - (r - l) * 0.5f)), r - l); return true; } }
    for (int i = 0; i < (t1 - t0 > 1e-4f ? 2 : 1); i++) {
        arc_v3 s = ph_vadd(p0, ph_vmul(d, i ? t1 : t0)); float pen = r - (ph_vdot(rn, s) - P->d[f]);
        if (pen > -ph_margin) ph_cadd(c, ph_vsub(s, ph_vmul(rn, r - pen * 0.5f)), pen);
    }
    if (!inside) {   /* the nearest point is just past the face's rim: it counts for more than the cut line */
        float l = sqrtf(bd), top = -1e30f; for (int i = 0; i < c->np; i++) top = fmaxf(top, c->pen[i]);
        if (top < r - l - 0.002f) { c->np = 0; ph_cadd(c, ph_vadd(bs, ph_vmul(c->n, r - (r - l) * 0.5f)), r - l); }
    }
    return c->np > 0;
}
/* a hull against a level triangle, from its front only. t->lim (ph_tri_edges): over an edge a push may lean at most as far
   as the neighbour's own normal, and not at all where the neighbour goes on flat or rises: shapes slide over the seams of
   a floor without catching, and still slip off a real edge. */
static bool ph_poly_tri(const ph_poly *P, const ph_tri *t, arc_v3 org, ph_contact *c) {
    arc_v3 tv[3] = { ph_vsub(t->a, org), ph_vsub(t->b, org), ph_vsub(t->c, org) }, tn = t->n; float td = ph_vdot(tn, tv[0]);
    float back = td - ph_vdot(tn, P->c); if (back > P->r) return false;   /* its middle well behind: another triangle's business */
    float gt = 1e30f; for (int i = 0; i < P->nv; i++) gt = fminf(gt, ph_vdot(tn, P->v[i]) - td);
    if (gt > ph_margin) return false;
    int f = 0; float gf = ph_face_gap(P, tv, 3, &f); if (gf > ph_margin) return false;
    float ge = -1e30f; int be = -1, bt = 0; arc_v3 en = tn;
    for (int j = 0; j < 3; j++) {
        arc_v3 te = ph_vsub(tv[(j + 1) % 3], tv[j]); float lt = ph_vdot(te, te);
        for (int e = 0; e < P->ne; e++) {
            arc_v3 k = P->ek[e]; if (ph_vdot(k, k) < 4e-4f) continue;
            arc_v3 a = P->v[P->e[e][0]], he = ph_vsub(P->v[P->e[e][1]], a), L = ph_vcross(he, te); float l2 = ph_vdot(L, L);
            if (l2 < 2.5e-5f * lt * ph_vdot(he, he)) continue;
            L = ph_vmul(L, 1.0f / sqrtf(l2)); if (ph_vdot(L, ph_vsub(a, P->c)) < 0) L = ph_vmul(L, -1);   /* out of the hull */
            if (ph_vdot(ph_vcross(P->n[P->e[e][2]], L), k) < 0 || ph_vdot(ph_vcross(L, P->n[P->e[e][3]]), k) < 0) continue;
            float g = fminf(ph_vdot(L, tv[0]), fminf(ph_vdot(L, tv[1]), ph_vdot(L, tv[2]))) - ph_vdot(L, a);
            if (g > ph_margin) return false;
            if (g > ge) { ge = g; be = e; bt = j; en = L; }
        }
    }
    int kind = 0; float g = gt; arc_v3 m = ph_vmul(tn, -1);                  /* 0 the triangle's face, 1 a face of the hull, 2 an edge pair */
    if (gf > g + 0.001f + 0.05f * fabsf(g)) { kind = 1; g = gf; m = P->n[f]; }
    if (be >= 0 && ge > g + 0.001f + 0.05f * fabsf(ge)) { kind = 2; g = ge; m = en; }
    float cap = 1e30f;
    if (kind) {
        float up = -ph_vdot(m, tn); arc_v3 side = ph_vsub(ph_vmul(m, -1), ph_vmul(tn, up)); int over = -1; float most = 0.02f;
        for (int j = 0; j < 3; j++) { arc_v3 o = ph_vnorm(ph_vcross(ph_vsub(tv[(j + 1) % 3], tv[j]), tn)); float s = ph_vdot(o, side); if (s > most) { most = s; over = j; } }
        if (back > 0 && up <= 0 && g > -0.3f * P->r) return false;   /* barely in from behind: the underside of a thin slab it stands on */
        if (up <= 0 || (over >= 0 && up < t->lim[over])) { kind = 0; cap = fmaxf(-g, 0) + 0.01f; m = ph_vmul(tn, -1); }
    }
    c->n = m;
    if (kind == 2) {
        arc_v3 c1, c2; ph_closest_seg_seg(P->v[P->e[be][0]], P->v[P->e[be][1]], tv[bt], tv[(bt + 1) % 3], &c1, &c2);
        ph_cadd(c, ph_vmul(ph_vadd(c1, c2), 0.5f), -ge); return true;
    }
    if (kind == 1) { ph_clip_face(P, f, tv, 3, c); return c->np > 0; }
    arc_v3 b0[PH_HV + 8], b1[PH_HV + 8], *src = b0, *dst = b1; int n = ph_face_corners(P, ph_face_against(P, tn), b0);
    for (int j = 0; j < 3 && n; j++) { arc_v3 o = ph_vnorm(ph_vcross(ph_vsub(tv[(j + 1) % 3], tv[j]), tn)); n = ph_clip_poly(src, n, o, ph_vdot(o, tv[j]), dst); arc_v3 *s = src; src = dst; dst = s; }
    for (int k = 0; k < n; k++) { float s = ph_vdot(src[k], tn) - td; if (s <= ph_margin) ph_cadd(c, ph_vsub(src[k], ph_vmul(tn, s * 0.5f)), fminf(-s, cap)); }
    if (ph_margin > 0.03f) for (int i = 0; i < P->nv; i++) {   /* moving fast: every corner over the triangle, so a glancing hit can't spin the far side through */
        float s = ph_vdot(P->v[i], tn) - td; if (s > ph_margin) continue;
        bool in = true; for (int j = 0; j < 3 && in; j++) in = ph_vdot(ph_vcross(ph_vsub(tv[(j + 1) % 3], tv[j]), tn), ph_vsub(P->v[i], tv[j])) <= 0;
        for (int k = 0; k < c->np && in; k++) { arc_v3 d = ph_vsub(ph_vadd(c->p[k], ph_vmul(tn, s * 0.5f)), P->v[i]); in = ph_vdot(d, d) > 1e-8f; }
        if (in) ph_cadd(c, ph_vsub(P->v[i], ph_vmul(tn, s * 0.5f)), fminf(-s, cap));
    }
    return c->np > 0;
}
/* 0.10.62 what lies over each edge of the level's triangles (made when a hull first needs it). Corners within half a
   millimetre are one corner, so tiles placed by different matrices still join up. */
#define PH_WELD 5e-4f
typedef struct { int a, b, tri, e; } ph_edge_rec;
static int ph_edge_cmp(const void *x, const void *y) {
    const ph_edge_rec *a = (const ph_edge_rec *)x, *b = (const ph_edge_rec *)y;
    if (a->a != b->a) return a->a < b->a ? -1 : 1;
    if (a->b != b->b) return a->b < b->b ? -1 : 1;
    return a->tri != b->tri ? (a->tri < b->tri ? -1 : 1) : a->e - b->e;
}
static uint32_t ph_weld_hash(int64_t x, int64_t y, int64_t z) { return ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)z * 83492791u); }
static void ph_tri_edges(ph_world *w) {
    int n = w->ntris * 3, cap = 1024; while (cap < n * 2) cap *= 2;
    int *head = (int *)arc__xalloc(sizeof(int) * (size_t)cap), *next = (int *)arc__xalloc(sizeof(int) * (size_t)(n + 1)), *id = (int *)arc__xalloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; i < cap; i++) head[i] = -1;
    #define PH_TV(i) ((i) % 3 == 0 ? w->tris[(i) / 3].a : (i) % 3 == 1 ? w->tris[(i) / 3].b : w->tris[(i) / 3].c)
    for (int i = 0; i < n; i++) {
        arc_v3 p = PH_TV(i); const double cell = 4 * PH_WELD; id[i] = -1;
        int64_t c0[3] = { (int64_t)floor((p.x - PH_WELD) / cell), (int64_t)floor((p.y - PH_WELD) / cell), (int64_t)floor((p.z - PH_WELD) / cell) },
                c1[3] = { (int64_t)floor((p.x + PH_WELD) / cell), (int64_t)floor((p.y + PH_WELD) / cell), (int64_t)floor((p.z + PH_WELD) / cell) };
        for (int64_t x = c0[0]; x <= c1[0]; x++) for (int64_t y = c0[1]; y <= c1[1]; y++) for (int64_t z = c0[2]; z <= c1[2]; z++)
            for (int k = head[ph_weld_hash(x, y, z) & (uint32_t)(cap - 1)]; k >= 0; k = next[k]) {
                arc_v3 d = ph_vsub(PH_TV(k), p);
                if (fabsf(d.x) <= PH_WELD && fabsf(d.y) <= PH_WELD && fabsf(d.z) <= PH_WELD && (id[i] < 0 || k < id[i])) id[i] = k;
            }
        if (id[i] >= 0) continue;
        id[i] = i; uint32_t h = ph_weld_hash((int64_t)floor(p.x / cell), (int64_t)floor(p.y / cell), (int64_t)floor(p.z / cell)) & (uint32_t)(cap - 1);
        next[i] = head[h]; head[h] = i;
    }
    #undef PH_TV
    ph_edge_rec *r = (ph_edge_rec *)arc__xalloc(sizeof *r * (size_t)(n + 1));
    for (int i = 0; i < n; i++) { int a = id[i], b = id[i % 3 == 2 ? i - 2 : i + 1]; r[i] = (ph_edge_rec){ a < b ? a : b, a < b ? b : a, i / 3, i % 3 }; w->tris[i / 3].lim[i % 3] = 0; }
    free(head); free(next); free(id);
    qsort(r, (size_t)n, sizeof *r, ph_edge_cmp);
    for (int i = 0; i < n;) {
        int j = i + 1; while (j < n && r[j].a == r[i].a && r[j].b == r[i].b) j++;
        for (int x = i; x < j && j - i < 16; x++) for (int y = i; y < j; y++) if (x != y) {
            ph_tri *t = &w->tris[r[x].tri]; const ph_tri *o = &w->tris[r[y].tri]; const arc_v3 ov[3] = { o->a, o->b, o->c };
            arc_v3 d = ph_vsub(ov[(r[y].e + 2) % 3], t->a); bool flat = ph_vdot(d, t->n) > -0.02f * ph_vlen(d);
            t->lim[r[x].e] = fmaxf(t->lim[r[x].e], flat ? 2.0f : ph_vdot(t->n, o->n) - 0.01f);
        }
        i = j;
    }
    free(r); w->edges_ok = true;
}
static bool ph_hull_ray(const ph_body *b, arc_v3 o, arc_v3 d, float max_t, float *t, arc_v3 *n) {
    const ph_hull *H = ph_hull_get(b->hull); if (!H) return false;
    arc_v3 ax[3]; ph_qmat(b->q, ax); arc_v3 lo = ph_to_local(ax, ph_vsub(o, b->pos)), ld = ph_to_local(ax, d);
    float t0 = 0, t1 = max_t; int f = -1;
    for (int k = 0; k < H->nf; k++) {
        float s = ph_vdot(H->n[k], lo) - H->d[k], v = ph_vdot(H->n[k], ld);
        if (v == 0) { if (s > 0) return false; continue; }
        float q = -s / v; if (v < 0) { if (q > t0) { t0 = q; f = k; } } else if (q < t1) t1 = q;
        if (t0 > t1) return false;
    }
    *t = t0; *n = f >= 0 ? ph_to_world(ax, H->n[f]) : ph_vnorm(ph_vmul(d, -1)); return true;   /* (starting inside: there and then) */
}

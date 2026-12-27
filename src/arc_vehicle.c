/* ARC 0.10.63 vehicles (included by arc_phys.c): a body on sprung wheels.
   A wheel is not a body but part of the solver. Each step a fan of short rays finds the ground under its rim (so it rolls
   over kerbs), then in every iteration, with the contacts and joints: a soft spring row along the ground's normal, a stiff one at
   the end of its travel, and the tyre: forward against the wheel's own spin, and sideways, together no more than grip x load.
   So a car stands still on a slope, slides when it asks too much, and pushes back on what it drives over.
   Only + - * / sqrt and ARC's own sine: deterministic like the rest. */
#define PH_RAYS 5
typedef struct {
    arc_wheel_desc d; float grip;               /* grip: the ground's, set by the game (1) */
    float k, c, x0, mass;                       /* spring, damping, how far the spring is pressed when standing, the load it carries */
    float omega, spin, steer, drop, inertia;    /* rad/s, the angle to draw, radians right, the centre below the spring's top */
    float jn, js, jl, jt, jb;                   /* accumulated impulses: spring, end stop, forward, sideways, brake */
    bool on; int body; arc_v3 p, n; float slip, load, press;
    /* this step */
    arc_v3 rC, rG, rCt, f, s; float kn, kl, kt, gamma, bias, stop, room, mu, tb, roll_gap, along, across; bool locked;
} ph_wheel;
typedef struct ph_vehicle {
    bool used; arc_vehicle_desc d; int nw, ndrive, gear; ph_wheel wh[ARC_MAX_WHEELS];
    float throttle, steer, hand, base, speed, inv; uint32_t mask;
    bool drifting; float drift;                 /* 0.10.66 a slide meant to go on: how far, -1 (left) to 1 (right), of d.drift */
} ph_vehicle;

static ph_vehicle *ph_veh(ph_world *w, int i) { return w && i > 0 && i < w->nv && w->v[i].used ? &w->v[i] : NULL; }
static bool ph_moves(const ph_body *b) { return b && b->type == ARC_BODY_DYNAMIC && b->awake; }
static arc_v3 ph_vel_at(const ph_body *b, arc_v3 r) { return b ? ph_vadd(b->vel, ph_vcross(b->w, r)) : ph_v3(0, 0, 0); }
static float ph_inv_at(const ph_body *b, arc_v3 r, arc_v3 d) { if (!ph_moves(b)) return 0; arc_v3 c = ph_vcross(r, d); return b->inv_mass + ph_vdot(c, ph_inv_i_mul(b, c)); }
static void ph_push(ph_body *b, arc_v3 r, arc_v3 j) { if (!ph_moves(b)) return; b->vel = ph_vadd(b->vel, ph_vmul(j, b->inv_mass)); if (!b->lock_rot) b->w = ph_vadd(b->w, ph_inv_i_mul(b, ph_vcross(r, j))); }

/* what the wheels carry when the body stands level: loads that add up to the weight and balance about the centre of mass */
static void ph_wheel_loads(const ph_vehicle *v, arc_v3 com, float *load) {
    float n = (float)v->nw, sx = 0, sz = 0, xx = 0, xz = 0, zz = 0;
    for (int i = 0; i < v->nw; i++) { float x = v->wh[i].d.pos.x - com.x, z = v->wh[i].d.pos.z - com.z; sx += x; sz += z; xx += x * x; xz += x * z; zz += z * z; }
    float D = n * (xx * zz - xz * xz) - sx * (sx * zz - xz * sz) + sz * (sx * xz - xx * sz);
    float a = 1 / n, b = 0, c = 0;
    if (fabsf(D) > 1e-4f) { a = (xx * zz - xz * xz) / D; b = -(sx * zz - xz * sz) / D; c = (sx * xz - xx * sz) / D; }
    float sum = 0; for (int i = 0; i < v->nw; i++) { load[i] = fmaxf(a + b * (v->wh[i].d.pos.x - com.x) + c * (v->wh[i].d.pos.z - com.z), 0.25f / n); sum += load[i]; }
    for (int i = 0; i < v->nw; i++) load[i] /= sum;
}
int arc_physics_add_vehicle(arc_physics h, const arc_vehicle_desc *d) {
    ph_world *w = ph_get(h); if (!w || !d) return 0;
    ph_body *b = ph_body_get(w, d->body);
    if (!b || b->type != ARC_BODY_DYNAMIC || b->inv_mass <= 0) { arc_log("arc_physics_add_vehicle: .body must be a dynamic body"); return 0; }
    if (d->wheels < 1 || d->wheels > ARC_MAX_WHEELS) { arc_log("arc_physics_add_vehicle: 1 to %d wheels (.wheels)", ARC_MAX_WHEELS); return 0; }
    for (int i = 0; i < d->wheels; i++) if (!(d->wheel[i].radius > 0)) { arc_log("arc_physics_add_vehicle: wheel %d has no radius", i); return 0; }
    int id = 1; while (id < w->nv && w->v[id].used) id++;
    if (id >= w->nv) {
        if (id >= w->cv) { int n = w->cv ? w->cv * 2 : 4; ph_vehicle *nv = (ph_vehicle *)realloc(w->v, sizeof(ph_vehicle) * (size_t)n); if (!nv) return 0; memset(nv + w->cv, 0, sizeof(ph_vehicle) * (size_t)(n - w->cv)); w->v = nv; w->cv = n; }
        w->nv = id + 1;
    }
    ph_vehicle *v = &w->v[id]; memset(v, 0, sizeof *v); v->used = true; v->d = *d; v->nw = d->wheels; v->gear = 1; v->mask = d->mask ? d->mask : 0xFFFFFFFFu;
    arc_vehicle_desc *q = &v->d; float mass = 1.0f / b->inv_mass, g = ph_vlen(w->gravity); if (g < 0.1f) g = 9.81f;
    if (q->spring <= 0) q->spring = 2;
    if (q->damping <= 0) q->damping = 0.6f;
    if (q->travel <= 0) q->travel = 0.15f;
    if (q->grip <= 0) q->grip = 1.1f;
    if (q->max_steer <= 0) q->max_steer = 0.6f;
    if (q->top_speed <= 0) q->top_speed = 45;
    if (q->pull <= 0) q->pull = 0.6f;
    if (q->power <= 0) q->power = 100;
    if (q->brake <= 0) q->brake = 1;
    if (q->roll <= 0) q->roll = 0.4f;
    if (q->stability == 0) q->stability = 1;
    if (q->drift == 0) q->drift = 0.65f;
    const ph_hull *H = b->shape == ARC_SHAPE_HULL ? ph_hull_get(b->hull) : NULL; arc_v3 com = H ? H->com : ph_v3(0, 0, 0);
    float zlo = 1e30f, zhi = -1e30f, load[ARC_MAX_WHEELS]; bool any = false, hand = false;
    for (int i = 0; i < v->nw; i++) { v->wh[i].d = d->wheel[i]; any = any || d->wheel[i].drive; hand = hand || d->wheel[i].handbrake; zlo = fminf(zlo, d->wheel[i].pos.z); zhi = fmaxf(zhi, d->wheel[i].pos.z); }
    v->base = fmaxf(zhi - zlo, 0.5f); ph_wheel_loads(v, com, load);
    for (int i = 0; i < v->nw; i++) {
        ph_wheel *W = &v->wh[i]; if (!any) W->d.drive = true;
        if (!hand) W->d.handbrake = W->d.pos.z < (zlo + zhi) * 0.5f + 1e-4f;
        if (W->d.width <= 0) W->d.width = W->d.radius * 0.6f;
        v->ndrive += W->d.drive; W->grip = 1; W->mass = mass * load[i];
        float o = 6.2831853f * q->spring; W->k = W->mass * o * o; W->c = 2 * W->mass * q->damping * o; W->x0 = g / (o * o);
        W->inertia = 0.5f * fmaxf(mass * 0.015f, 0.01f) * W->d.radius * W->d.radius;
        W->drop = q->travel + W->d.radius * 0.5f; W->jn = 0;
    }
    b->awake = true; b->sleep_t = 0; return id;
}
void arc_physics_remove_vehicle(arc_physics h, int i) { ph_vehicle *v = ph_veh(ph_get(h), i); if (v) memset(v, 0, sizeof *v); }
void arc_physics_drive(arc_physics h, int i, float throttle, float steer, float handbrake) {
    ph_world *w = ph_get(h); ph_vehicle *v = ph_veh(w, i); if (!v) return;
    v->throttle = arc_clampf(throttle, -1, 1); v->steer = arc_clampf(steer, -1, 1); v->hand = arc_clampf(handbrake, 0, 1);
    ph_body *b = ph_body_get(w, v->d.body); if (b && !b->awake && fabsf(throttle) > 0.01f) { b->awake = true; b->sleep_t = 0; }
}
void arc_physics_wheel_grip(arc_physics h, int i, int wheel, float grip) { ph_vehicle *v = ph_veh(ph_get(h), i); if (v && wheel >= 0 && wheel < v->nw) v->wh[wheel].grip = fmaxf(grip, 0); }

/* the nearest ground along the rays o[] + dir t (t to len), away from the vehicle's own body; body bounds are this step's */
typedef struct { float drop; int body; arc_v3 p, n; } ph_ground;
static void ph_wheel_ground(ph_world *w, const ph_vehicle *v, const arc_v3 *o, const float *under, arc_v3 dir, float len, ph_ground *g) {
    arc_v3 lo = o[0], hi = o[0];
    for (int i = 0; i < PH_RAYS; i++) for (int e = 0; e < 2; e++) {
        arc_v3 q = e ? ph_vadd(o[i], ph_vmul(dir, len)) : o[i];
        lo = ph_v3(fminf(lo.x, q.x), fminf(lo.y, q.y), fminf(lo.z, q.z)); hi = ph_v3(fmaxf(hi.x, q.x), fmaxf(hi.y, q.y), fmaxf(hi.z, q.z));
    }
    #define PH_TRY(T, N, B) do { float q_ = (T) - under[r]; if ((T) > 0 && (T) <= len && ph_vdot(N, dir) < -0.3f && q_ < g->drop) { g->drop = q_; g->body = (B); g->n = (N); g->p = ph_vadd(o[r], ph_vmul(dir, T)); } } while (0)
    for (int i = 1; i < w->max_bodies; i++) {
        const ph_body *b = &w->b[i];
        if (!b->used || i == v->d.body || !(b->layer & v->mask) || b->lo.x > hi.x || b->hi.x < lo.x || b->lo.y > hi.y || b->hi.y < lo.y || b->lo.z > hi.z || b->hi.z < lo.z || !ph_can(&w->b[v->d.body], b) || ph_joined(w, v->d.body, i)) continue;
        for (int r = 0; r < PH_RAYS; r++) { float t; arc_v3 n; if (ph_ray_body(b, o[r], dir, len, &t, &n)) PH_TRY(t, n, i); }
    }
    for (int p = 0; p < w->nplanes; p++) for (int r = 0; r < PH_RAYS; r++) {
        float dn = ph_vdot(w->planes[p].n, dir); if (dn >= 0) continue;
        float t = (w->planes[p].d - ph_vdot(w->planes[p].n, o[r])) / dn; PH_TRY(t, w->planes[p].n, 0);
    }
    if (w->ntris && w->gstart) {
        int cx0 = (int)floorf((lo.x - w->gx) / w->gcell), cx1 = (int)floorf((hi.x - w->gx) / w->gcell), cz0 = (int)floorf((lo.z - w->gz) / w->gcell), cz1 = (int)floorf((hi.z - w->gz) / w->gcell);
        if (cx0 < 0) cx0 = 0;
        if (cz0 < 0) cz0 = 0;
        if (cx1 >= w->gw) cx1 = w->gw - 1;
        if (cz1 >= w->gh) cz1 = w->gh - 1;
        for (int cz = cz0; cz <= cz1; cz++) for (int cx = cx0; cx <= cx1; cx++) for (int q = w->gstart[cz * w->gw + cx]; q < w->gstart[cz * w->gw + cx + 1]; q++) {
            const ph_tri *t = &w->tris[w->gitem[q]]; if (ph_vdot(t->n, dir) >= 0) continue;
            if (fminf(t->a.y, fminf(t->b.y, t->c.y)) > hi.y || fmaxf(t->a.y, fmaxf(t->b.y, t->c.y)) < lo.y) continue;
            for (int r = 0; r < PH_RAYS; r++) { arc_hit hh; if (arc_ray_triangle(o[r], dir, t->a, t->b, t->c, len, &hh)) PH_TRY(hh.t, t->n, 0); }
        }
    }
    #undef PH_TRY
}
static void ph_vehicle_prepare(ph_world *w, ph_vehicle *v, float h) {
    ph_body *C = &w->b[v->d.body]; const arc_vehicle_desc *d = &v->d; if (!C->awake) return;
    arc_v3 org, ax[3]; arc_quat oq; ph_to_outside(C, &org, &oq); ph_qmat(oq, ax);
    arc_v3 up = ax[1], down = ph_vmul(up, -1); float mass = 1.0f / C->inv_mass, vf = ph_vdot(C->vel, ax[2]), vs = -ph_vdot(C->vel, ax[0]); v->speed = vf;
    /* the pedals: the throttle backwards brakes first; let go and nearly still, it holds */
    float drive = v->throttle, brake = 0, a = fabsf(vf), top = drive < 0 ? d->top_speed * 0.3f : d->top_speed;
    if (drive * vf < 0 && a > 1) { brake = fabsf(drive); drive = 0; }
    if (drive == 0 && brake == 0 && a < 0.6f) brake = 1;
    float pull = d->pull * mass * 9.81f; if (a > 0.1f) pull = fminf(pull, d->power * mass / a);
    pull *= arc_clampf((top - (drive * vf > 0 ? a : 0)) / (0.05f * top), 0, 1) * drive;
    /* the wheels turn less at speed: a little more than the tyres could follow, plus what a slide needs to be caught */
    float v2 = vf * vf + vs * vs, lock = d->max_steer, ground = 0, down_n = 0;
    for (int i = 0; i < v->nw; i++) if (v->wh[i].on) { ground += v->wh[i].grip; down_n += 1; }
    ground = down_n > 0 ? ground / down_n : 1;
    if (v2 > 9) lock = fminf(lock, ((d->no_assist ? 1.3f : 1.1f) + 2.5f * v->hand) * v->base * d->grip * (d->no_assist ? 1 : ground) * 9.81f / v2 + (a > 1 && v->steer * vs > 0 ? fabsf(vs) / a : 0));
    /* 0.10.66 a drift: begun with the handbrake in a bend, kept up by the throttle. Steering into it takes the back further round,
       letting go brings it in, steering against it swings it over to the other side */
    float beta = vf > 1 ? arc_atan2f(vs, vf) : 0; bool may = !d->no_assist && d->stability > 0 && d->drift > 0 && vf > 5 && down_n > 0;
    if (!may) v->drifting = false;
    else if (!v->drifting && v->throttle > 0.2f && fabsf(v->steer) > 0.3f && vf > 7 && (v->hand > 0.5f || fabsf(beta) > 0.2f)) { v->drifting = true; v->drift = fabsf(beta) > 0.2f ? arc_clampf(-beta / d->drift, -1, 1) : 0.35f * v->steer; }
    if (v->drifting) {
        float to = v->steer, by = (to * v->drift < 0 ? 2.4f : fabsf(to) < 0.1f ? 1.1f : 2.0f) * h; v->drift += arc_clampf(to - v->drift, -by, by);
        if (v->throttle < 0.2f || (fabsf(v->drift) < 0.12f && fabsf(to) < 0.1f)) v->drifting = false;
    } else v->drift = 0;
    float want = v->steer * lock; if (v->drifting) { want = arc_clampf(beta + 0.12f * v->steer, -d->max_steer, d->max_steer); lock = d->max_steer; }   /* the front wheels point the way it goes */
    float rate = (d->no_assist ? d->max_steer : fmaxf(lock, 0.08f * d->max_steer)) * 5 * h;   /* (a fifth of a second to full lock, however little that is at speed: keys are gentle too) */
    for (int i = 0; i < v->nw; i++) {
        ph_wheel *W = &v->wh[i]; float r = W->d.radius;
        if (W->d.steer != 0) { float t = want * W->d.steer; W->steer += arc_clampf(t - W->steer, -rate, rate); }
        float sn = arc_sinf(W->steer), cs = arc_cosf(W->steer);
        arc_v3 fw = ph_vadd(ph_vmul(ax[0], -sn), ph_vmul(ax[2], cs)), side = ph_vadd(ph_vmul(ax[0], cs), ph_vmul(ax[2], sn));   /* to the left */
        /* rays from half a radius over the wheel's highest place */
        float top_h = d->travel + r * 0.5f, len = top_h + W->x0 + r;
        arc_v3 hub = ph_vadd(org, ph_to_world(ax, ph_v3(W->d.pos.x, W->d.pos.y + top_h, W->d.pos.z))), o[PH_RAYS]; float under[PH_RAYS];
        static const float at[PH_RAYS] = { 0, 0.5f, -0.5f, 0.85f, -0.85f }, low[PH_RAYS] = { 1, 0.8660254f, 0.8660254f, 0.5267827f, 0.5267827f };
        for (int k = 0; k < PH_RAYS; k++) { o[k] = ph_vadd(hub, ph_vmul(fw, at[k] * r)); under[k] = low[k] * r; }
        ph_ground g = { .drop = 1e30f }; ph_wheel_ground(w, v, o, under, down, len, &g);
        float free_drop = top_h + W->x0, x = free_drop - g.drop; bool was = W->on; float load0 = was ? W->load : W->mass * 9.81f;
        W->on = x > 0; W->mu = d->grip * (W->d.grip > 0 ? W->d.grip : 1) * W->grip; W->tb = 0;
        if (!W->on) {
            W->jn = W->js = W->jl = W->jt = W->load = W->slip = W->press = 0; W->body = 0; W->drop = fminf(W->drop + 2 * h, free_drop); load0 = 0;
        } else {
            ph_body *G = g.body ? &w->b[g.body] : NULL;
            if (g.body != W->body) W->jl = W->jt = 0;
            if (!was) W->jn = W->js = W->jl = W->jt = 0;
            if (G && G->type == ARC_BODY_DYNAMIC && !G->awake && (ph_vlen(C->vel) > PH_SLEEP_LIN || ph_vlen(C->w) > PH_SLEEP_ANG)) { G->awake = true; G->sleep_t = 0; }
            W->body = g.body; W->p = g.p; W->n = g.n; W->drop = fmaxf(g.drop, r * 0.5f); W->press = x / (W->x0 + d->travel);
            W->rC = ph_vsub(g.p, C->pos); W->rG = G ? ph_vsub(g.p, G->pos) : ph_v3(0, 0, 0);
            W->f = ph_vnorm(ph_vcross(side, g.n)); W->s = ph_vcross(g.n, W->f);
            /* sideways push part of the way up to the centre of mass: d.roll of the true lean */
            float rise = -ph_vdot(W->rC, up) * (1 - d->roll); W->rCt = ph_vadd(W->rC, ph_vmul(up, fmaxf(rise, 0)));
            float kn = ph_inv_at(C, W->rC, g.n) + ph_inv_at(G, W->rG, g.n);
            W->gamma = 1.0f / (h * (W->c + h * W->k)); W->bias = -x * h * W->k * W->gamma; W->kn = 1.0f / (kn + W->gamma); W->stop = 1.0f / fmaxf(kn, 1e-9f);
            float over = W->x0 + d->travel - x;                                     /* room left before the end of the travel */
            W->room = over > 0 ? over / h : fmaxf(over * 0.2f / h, -2.0f);
            W->kl = 1.0f / (ph_inv_at(C, W->rC, W->f) + ph_inv_at(G, W->rG, W->f) + r * r / W->inertia);
            W->kt = 1.0f / (ph_inv_at(C, W->rCt, W->s) + ph_inv_at(G, W->rG, W->s));
            arc_v3 rel = ph_vsub(ph_vel_at(C, W->rC), ph_vel_at(G, W->rG)); float sl = ph_vdot(rel, W->f) - W->omega * r, st = ph_vdot(rel, W->s), slip = sqrtf(sl * sl + st * st); W->roll_gap = sl;
            W->locked = slip > 1 && fabsf(W->omega * r) < 0.3f * fabsf(sl + W->omega * r); W->along = slip > 0 ? fabsf(sl) / slip : 0; W->across = slip > 0 ? fabsf(st) / slip : 1;
            W->mu *= 1 - 0.25f * arc_clampf((slip - 1) / 5, 0, 1);                  /* a sliding tyre holds less */
        }
        bool fast = false, slow = false;                                          /* spinning faster, or turning slower, than the road goes by */
        if (W->on && !d->no_assist) { float road = W->omega * r + W->roll_gap, lim = 0.5f + 0.06f * fabsf(road), gap = road >= 0 ? -W->roll_gap : W->roll_gap; fast = gap > lim; slow = gap < -lim; }
        float hold = W->mu * load0 * r;                   /* the most torque the tyre can pass on */
        if (!d->no_assist && W->on && hold > 0) { float side = arc_clampf(fabsf(W->jt) * r / (hold * h), 0, 1); hold *= fmaxf(sqrtf(1 - side * side), v->drifting ? 0.8f : 0.35f); }   /* 0.10.65 less while it is busy with a bend */
        float T = W->d.drive ? pull * r / (float)v->ndrive : 0;
        if (!d->no_assist) T = fast && T * W->omega > 0 ? 0 : arc_clampf(T, -0.85f * hold, 0.85f * hold);
        float ot = fmaxf(top, 1) * 1.15f / r; if (T * W->omega > 0 && fabsf(W->omega) > ot) T = 0;
        W->omega += T * h / W->inertia;
        float B = brake * d->brake * 9.81f * W->mass * r; if (!d->no_assist && a > 2) B = slow ? 0 : fminf(B, 0.9f * hold);
        if (drive == 0) B = fmaxf(B, 0.08f * 9.81f * W->mass * r);                   /* rolling on */
        if (W->d.handbrake) B += v->hand * 3 * d->grip * 9.81f * W->mass * r;
        W->tb = B * h; W->jb = 0;
    }
    /* 0.10.65 stability control, as cars have: when the body turns faster than the steering asks for, or runs sideways, it is
       turned back, by no more than the tyres on the ground could do it. The handbrake lets go of it. */
    if (!d->no_assist && d->stability > 0 && vf > 3 && down_n > 0) {
        float steer = 0, n = 0; for (int i = 0; i < v->nw; i++) if (v->wh[i].d.steer > 0) { steer += v->wh[i].steer / v->wh[i].d.steer; n += 1; }
        float most = d->grip * ground * 9.81f / a, yaw = ph_vdot(C->w, up), ask = n > 0 ? -arc_clampf(vf * arc_sinf(steer / n) / (v->base * arc_cosf(steer / n)), -most, most) : 0;
        float side = fabsf(beta) > 0.03f ? beta - (beta > 0 ? 0.03f : -0.03f) : 0; ask -= 4 * side;
        float off = ask - yaw; if (off * yaw > 0 && fabsf(side) < 0.001f) off = 0;      /* turning less than asked is the front tyres' business */
        float let_go = 1 - v->hand;
        if (v->drifting) { ask = -v->drift * most * 0.9f - 5 * (beta + v->drift * d->drift); off = ask - yaw; let_go = 1; }   /* hold that angle to the way it goes, and round the bend with it */
        arc_v3 turn = ph_inv_i_mul(C, up); float easy = ph_vdot(turn, up); if (easy > 0 && !C->lock_rot && fabsf(off) > 0.03f) {
            float J = d->stability * 0.7f * d->grip * ground * 9.81f * mass * v->base * 0.5f * (down_n / (float)v->nw) * arc_clampf((vf - 3) / 5, 0, 1) * let_go * h;
            C->w = ph_vadd(C->w, ph_vmul(turn, arc_clampf(off * fminf(12 * h, 1) / easy, -J, J)));
        }
    }
    int gears = 5; float t = a / d->top_speed * (float)gears; int gear = 1 + (int)fminf(t, (float)gears - 0.01f);
    if (vf < -0.5f && v->throttle <= 0) v->gear = -1; else if (gear > v->gear || t < (float)(v->gear - 1) - 0.15f || v->gear < 1) v->gear = gear;
}
static void ph_wheel_push(ph_body *C, ph_body *G, ph_wheel *W, float jl, float jt) {
    ph_push(C, W->rC, ph_vmul(W->f, jl)); ph_push(C, W->rCt, ph_vmul(W->s, jt)); W->omega -= jl * W->d.radius / W->inertia;
    if (G) ph_push(G, W->rG, ph_vadd(ph_vmul(W->f, -jl), ph_vmul(W->s, -jt)));
}
static void ph_vehicle_warm(ph_world *w, ph_vehicle *v) {
    ph_body *C = &w->b[v->d.body]; if (!C->awake) return;
    for (int i = 0; i < v->nw; i++) {
        ph_wheel *W = &v->wh[i]; if (!W->on) continue;
        ph_body *G = W->body ? &w->b[W->body] : NULL; W->js = 0; arc_v3 j = ph_vmul(W->n, W->jn); ph_push(C, W->rC, j); if (G) ph_push(G, W->rG, ph_vmul(j, -1));
        W->jl *= 0.9f; W->jt *= 0.9f; ph_wheel_push(C, G, W, W->jl, W->jt);
    }
}
static void ph_vehicle_solve(ph_world *w, ph_vehicle *v) {
    ph_body *C = &w->b[v->d.body]; if (!C->awake) return;
    for (int i = 0; i < v->nw; i++) {
        ph_wheel *W = &v->wh[i]; float r = W->d.radius;
        if (W->tb > 0) { float j = -W->omega * W->inertia, n = arc_clampf(W->jb + j, -W->tb, W->tb); j = n - W->jb; W->jb = n; W->omega += j / W->inertia; }
        if (!W->on) continue;
        ph_body *G = W->body ? &w->b[W->body] : NULL;
        arc_v3 rel = ph_vsub(ph_vel_at(C, W->rC), ph_vel_at(G, W->rG)); float vn = ph_vdot(rel, W->n);
        float j = -(vn + W->bias + W->gamma * W->jn) * W->kn, n = fmaxf(W->jn + j, 0); j = n - W->jn; W->jn = n;
        ph_push(C, W->rC, ph_vmul(W->n, j)); ph_push(G, W->rG, ph_vmul(W->n, -j));
        vn = ph_vdot(ph_vsub(ph_vel_at(C, W->rC), ph_vel_at(G, W->rG)), W->n);
        j = -(vn + W->room) * W->stop; n = fmaxf(W->js + j, 0); j = n - W->js; W->js = n;
        if (j != 0) { ph_push(C, W->rC, ph_vmul(W->n, j)); ph_push(G, W->rG, ph_vmul(W->n, -j)); }
        /* the tyre */
        arc_v3 g = ph_vel_at(G, W->rG); float sl = ph_vdot(ph_vsub(ph_vel_at(C, W->rC), g), W->f) - W->omega * r, st = ph_vdot(ph_vsub(ph_vel_at(C, W->rCt), g), W->s);
        float nl = W->jl - sl * W->kl, nt = W->jt - st * W->kt, lim = W->mu * (W->jn + W->js);
        nl = arc_clampf(nl, -lim, lim); float left = sqrtf(fmaxf(lim * lim - nl * nl, 0));   /* rolling along comes first: a free wheel spins up in no time and leaves the grip to the bend */
        if (fabsf(nt) > left) {
            if (W->locked && left < lim * W->across) { left = lim * W->across; nl = arc_clampf(nl, -lim * W->along, lim * W->along); }   /* a locked one slides the way it goes */
            nt = arc_clampf(nt, -left, left);
        }
        float dl = nl - W->jl, dt = nt - W->jt; W->jl = nl; W->jt = nt; ph_wheel_push(C, G, W, dl, dt);
    }
}
static void ph_vehicle_after(ph_world *w, ph_vehicle *v, float h) {
    ph_body *C = &w->b[v->d.body]; if (!C->awake) return;
    for (int i = 0; i < v->nw; i++) {
        ph_wheel *W = &v->wh[i]; const float tau = 6.2831853f;
        W->load = W->on ? (W->jn + W->js) / h : 0;
        if (W->on) {
            ph_body *G = W->body ? &w->b[W->body] : NULL; arc_v3 rel = ph_vsub(ph_vel_at(C, W->rC), ph_vel_at(G, W->rG));
            float sl = ph_vdot(rel, W->f) - W->omega * W->d.radius, st = ph_vdot(rel, W->s); W->slip = sqrtf(sl * sl + st * st);
        }
        W->spin += W->omega * h; if (fabsf(W->spin) >= tau) W->spin -= tau * floorf(W->spin / tau);
    }
}

/* arc_physics_set_vel: the wheels roll along at the new speed */
static void ph_vehicles_roll(ph_world *w, int body) {
    for (int k = 1; k < w->nv; k++) if (w->v[k].used && w->v[k].d.body == body) {
        const ph_body *b = &w->b[body]; arc_v3 p, ax[3]; arc_quat q; ph_to_outside(b, &p, &q); ph_qmat(q, ax);
        for (int i = 0; i < w->v[k].nw; i++) w->v[k].wh[i].omega = ph_vdot(b->vel, ax[2]) / w->v[k].wh[i].d.radius;
    }
}
arc_vehicle_state arc_physics_vehicle(arc_physics h, int i) {
    arc_vehicle_state s; memset(&s, 0, sizeof s); ph_world *w = ph_get(h); ph_vehicle *v = ph_veh(w, i); if (!v) return s;
    const ph_body *b = &w->b[v->d.body]; arc_v3 p, ax[3]; arc_quat q; ph_to_outside(b, &p, &q); ph_qmat(q, ax);
    s.body = v->d.body; s.wheels = v->nw; s.speed = ph_vdot(b->vel, ax[2]); s.slide = -ph_vdot(b->vel, ax[0]); s.gear = v->gear; s.upright = ax[1].y; s.drift = v->drifting ? arc_atan2f(-s.slide, fmaxf(s.speed, 1)) : 0;
    float sp = fabsf(s.speed), wheel = 0; for (int k = 0; k < v->nw; k++) { s.on_ground += v->wh[k].on; s.slip = fmaxf(s.slip, v->wh[k].slip); if (v->wh[k].d.drive) wheel = fmaxf(wheel, fabsf(v->wh[k].omega) * v->wh[k].d.radius); }
    float g = v->gear < 0 ? 0.3f : (float)v->gear / 5; s.revs = arc_clampf(fmaxf(sp, wheel) / (v->d.top_speed * g), 0, 1); return s;
}
bool arc_physics_wheel(arc_physics h, int i, int k, arc_wheel_state *s) {
    ph_vehicle *v = ph_veh(ph_get(h), i); if (!v || k < 0 || k >= v->nw) return false;
    const ph_wheel *W = &v->wh[k];
    if (s) *s = (arc_wheel_state){ .on_ground = W->on, .body = W->body, .point = W->p, .normal = W->n, .slip = W->slip, .load = W->load, .press = arc_clampf(W->press, 0, 1), .spin = W->omega, .steer = W->steer };
    return true;
}
arc_m4 arc_physics_wheel_matrix(arc_physics h, int i, int k) {
    ph_world *w = ph_get(h); ph_vehicle *v = ph_veh(w, i); if (!v || k < 0 || k >= v->nw) return arc_m4_identity();
    const ph_wheel *W = &v->wh[k]; float y = W->d.pos.y + v->d.travel + W->d.radius * 0.5f - W->drop;
    return arc_m4_mul(arc_physics_matrix(h, v->d.body), arc_m4_mul(arc_m4_translate(ph_v3(W->d.pos.x, y, W->d.pos.z)), arc_m4_mul(arc_m4_rotate_y(-W->steer), arc_m4_rotate_x(W->spin))));
}

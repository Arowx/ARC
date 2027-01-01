/* ARC 0.10.35 flow fields and crowds (RTS request #36).

   arc_flow: a cost grid (0 blocked, 1..254) and a cache of flow fields toward goals. A field is an integer Dijkstra
   from the goal cells (straight steps 10 x the entered cell's cost, diagonals 14 x, no corner cutting past blocked
   cells) run with a bucket queue, then each cell points at its cheapest neighbour. All integer, so every machine
   builds the same field. The game's state holds only field indices; arc_flow_save / _load keep the costs and the
   cache's bookkeeping (a loaded cache recomputes its fields when next asked, without counting them as builds).

   arc_crowd: units that sample a field, push each other apart through an arc_spatial, keep out of blocked cells, and
   arrive as a group. Positions change only through + - * / and arc_sqrtf, in a fixed order. */

#define FLOW_MAX 16
#define FLOW_STRAIGHT 10u
#define FLOW_DIAG 14u
#define FLOW_UNREACHED 0xFFFFFFFFu
#define FLOW_NBUCKET 4096   /* > 14 * 254: Dial's buckets wrap safely */
#define FLOW_DIR_NONE 8
#define FLOW_DIR_GOAL 9
#define FLOW_DIR_MARK 10      /* (while building: a cell of the blocked area round a goal) */
#define FLOW_COMP_MAX 4096    /* 0.10.39: the largest blocked area a goal inside one is taken to be "next to" */

#define FLOW_MAX_FIELDS 4096
typedef struct { int gx, gy; float radius; uint32_t lru, gen; bool used, dirty, stale; } flow_slot_old;   /* (saves before 0.12.0) */
typedef struct { int gx, gy; float radius; uint32_t lru, gen, turn; bool used, dirty, stale; } flow_slot;   /* turn: under a budget, when it was asked for (0 = nobody has) */
typedef struct { int next, cell; uint32_t dist; } flow_entry;
typedef struct { int *bhead, *comp; flow_entry *pool; uint32_t *dist; int room; } flow_work;   /* what one thread needs to build a field */
typedef struct {
    bool used;
    int w, h, nf;
    arc_v3 origin; float cell, inv;
    uint8_t *base, *blk;          /* cost set by the game; > 0 = inside a block_box */
    uint8_t *cost; bool cost_old; /* both together, with a blocked border: what the builder reads */
    flow_slot *slot;
    uint32_t *dist;               /* nf * cells */
    uint8_t *dir;                 /* nf * cells: neighbour 0..7, FLOW_DIR_NONE, FLOW_DIR_GOAL */
    flow_work work[JOBS_MAX];     /* the bucket queue (heads, then a pool of entries) and the blocked area round a blocked goal (FLOW_COMP_MAX cells); more than one only under a budget */
    int *hhead, *hnext, hmask;    /* 0.12.0: fields by goal */
    int nused, budget, nwait;
    volatile long nstale;         /* fields a load has to work out again when next used */
    bool all_dirty;               /* no field is clean: another cost change has nothing to mark */
    uint32_t clock, builds, evictions;
    arc_terrain terrain; bool has_terrain;
} flow_grid;
static flow_grid g_flow[FLOW_MAX];

/* neighbours: E W S N, then the diagonals; d = (dx, dy) */
static const int FLOW_DX[8] = { 1, -1, 0, 0, 1, -1, 1, -1 };
static const int FLOW_DY[8] = { 0, 0, 1, -1, 1, 1, -1, -1 };

static flow_grid *flow_get(arc_flow f) { return f.id > 0 && f.id <= FLOW_MAX && g_flow[f.id - 1].used ? &g_flow[f.id - 1] : NULL; }
static uint8_t flow_cost(const flow_grid *g, int x, int y) {
    if (x < 0 || y < 0 || x >= g->w || y >= g->h) return 0;
    int i = y * g->w + x;
    return g->blk[i] ? 0 : g->base[i];
}
static int flow_cx(const flow_grid *g, float x) { float c = (x - g->origin.x) * g->inv; return c < 0 ? -1 : c >= (float)g->w ? g->w : (int)c; }
static int flow_cz(const flow_grid *g, float z) { float c = (z - g->origin.z) * g->inv; return c < 0 ? -1 : c >= (float)g->h ? g->h : (int)c; }
static void flow_dirty_all(flow_grid *g) { g->cost_old = true; if (g->all_dirty) return; for (int k = 0; k < g->nused; k++) g->slot[k].dirty = true; g->all_dirty = true; }
static uint32_t flow_hash(int gx, int gy, float radius) { uint32_t r; memcpy(&r, &radius, 4); uint32_t h = (uint32_t)gx * 73856093u ^ (uint32_t)gy * 19349663u ^ r * 2654435761u; return h ^ h >> 15; }
static void flow_link(flow_grid *g, int k) { int h = (int)(flow_hash(g->slot[k].gx, g->slot[k].gy, g->slot[k].radius) & (uint32_t)g->hmask); g->hnext[k] = g->hhead[h]; g->hhead[h] = k; }
static void flow_unlink(flow_grid *g, int k) { int *at = &g->hhead[flow_hash(g->slot[k].gx, g->slot[k].gy, g->slot[k].radius) & (uint32_t)g->hmask]; while (*at != k) at = &g->hnext[*at]; *at = g->hnext[k]; }
static void flow_work_free(flow_work *q) { free(q->bhead); free(q->pool); free(q->dist); free(q->comp); memset(q, 0, sizeof *q); }
static bool flow_work_ready(const flow_grid *g, flow_work *q) {
    if (q->room) return true;
    size_t n = (size_t)g->w * (size_t)g->h * 9 + 16;
    q->bhead = (int *)malloc(sizeof(int) * FLOW_NBUCKET); q->comp = (int *)malloc(sizeof(int) * FLOW_COMP_MAX);
    q->pool = (flow_entry *)malloc(sizeof(flow_entry) * n); q->dist = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)(g->w + 2) * (size_t)(g->h + 2));
    if (!q->bhead || !q->comp || !q->pool || !q->dist) { flow_work_free(q); return false; }
    q->room = (int)n; return true;
}
static void flow_free(flow_grid *g) {
    free(g->base); free(g->blk); free(g->cost); free(g->slot); free(g->dist); free(g->dir); free(g->hhead); free(g->hnext);
    for (int i = 0; i < JOBS_MAX; i++) flow_work_free(&g->work[i]);
    memset(g, 0, sizeof *g);
}

arc_flow arc_flow_create(int w, int h, arc_v3 origin, float cell, int max_fields) {
    if (w < 1 || h < 1 || w > 4096 || h > 4096 || !(cell > 0)) return (arc_flow){ 0 };
    if (max_fields <= 0) max_fields = 32;
    if (max_fields > FLOW_MAX_FIELDS) { printf("ARC error arc_flow_create: %d fields asked for, %d is the most\n", max_fields, FLOW_MAX_FIELDS); max_fields = FLOW_MAX_FIELDS; }
    for (int i = 0; i < FLOW_MAX; i++) if (!g_flow[i].used) {
        flow_grid *g = &g_flow[i]; memset(g, 0, sizeof *g);
        size_t cells = (size_t)w * (size_t)h;
        g->w = w; g->h = h; g->nf = max_fields; g->origin = origin; g->cell = cell; g->inv = 1.0f / cell;
        bool fits = (double)cells * (double)max_fields * 4.0 < (double)(SIZE_MAX / 2); int hs = 16; while (hs < max_fields * 2) hs *= 2;
        g->hmask = hs - 1; g->hhead = (int *)malloc(sizeof(int) * (size_t)hs); g->hnext = (int *)malloc(sizeof(int) * (size_t)max_fields); if (g->hhead) for (int j = 0; j < hs; j++) g->hhead[j] = -1;
        g->base = (uint8_t *)malloc(cells); g->blk = (uint8_t *)calloc(cells, 1);
        g->cost = (uint8_t *)malloc((size_t)(w + 2) * (size_t)(h + 2)); g->cost_old = true;
        g->slot = (flow_slot *)calloc((size_t)max_fields, sizeof(flow_slot));
        g->dist = fits ? (uint32_t *)malloc(cells * (size_t)max_fields * sizeof(uint32_t)) : NULL;
        g->dir = fits ? (uint8_t *)malloc(cells * (size_t)max_fields) : NULL;
        if (!g->base || !g->blk || !g->cost || !g->slot || !g->dist || !g->dir || !g->hhead || !g->hnext || !flow_work_ready(g, &g->work[0])) {
            flow_free(g);
            printf("ARC error arc_flow_create: out of memory for %dx%d with %d fields\n", w, h, max_fields);
            return (arc_flow){ 0 };
        }
        memset(g->base, 1, cells);
        g->used = true;
        return (arc_flow){ (uint32_t)i + 1 };
    }
    printf("ARC error arc_flow_create: all %d flow grids in use\n", FLOW_MAX);
    return (arc_flow){ 0 };
}
void arc_flow_destroy(arc_flow f) {
    flow_grid *g = flow_get(f); if (!g) return;
    flow_free(g);
}
void arc_flow_set_cost(arc_flow f, int x, int y, uint8_t cost) {
    flow_grid *g = flow_get(f); if (!g || x < 0 || y < 0 || x >= g->w || y >= g->h) return;
    if (cost == 255) cost = 254;
    int i = y * g->w + x;
    if (g->base[i] != cost) { g->base[i] = cost; flow_dirty_all(g); }
}
void arc_flow_set_costs(arc_flow f, const arc_grid *gr, uint8_t (*cost)(uint8_t id)) {
    flow_grid *g = flow_get(f); if (!g || !gr) return;
    bool changed = false;
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) {
        uint8_t id = arc_grid_get(gr, x, y, 0), c = cost ? cost(id) : (id ? 0 : 1);
        if (c == 255) c = 254;
        if (g->base[y * g->w + x] != c) { g->base[y * g->w + x] = c; changed = true; }
    }
    if (changed) flow_dirty_all(g);
}
void arc_flow_set_costs_terrain(arc_flow f, arc_terrain t, float max_slope) {
    flow_grid *g = flow_get(f); if (!g) return;
    g->terrain = t; g->has_terrain = true;
    if (!(max_slope > 0)) max_slope = 0.6f;
    float cmax = arc_cosf(max_slope);
    bool changed = false;
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) {
        float wx = g->origin.x + ((float)x + 0.5f) * g->cell, wz = g->origin.z + ((float)y + 0.5f) * g->cell;
        float ny = arc_terrain_normal(t, wx, wz).y;
        uint8_t c = ny < cmax ? 0 : (uint8_t)(1 + (int)((1.0f - ny) / (1.0f - cmax + 1e-6f) * 4.0f));
        if (g->base[y * g->w + x] != c) { g->base[y * g->w + x] = c; changed = true; }
    }
    if (changed) flow_dirty_all(g);
}
void arc_flow_block_box(arc_flow f, float x0, float z0, float x1, float z1, bool blocked) {
    flow_grid *g = flow_get(f); if (!g) return;
    if (x1 < x0) { float t = x0; x0 = x1; x1 = t; }
    if (z1 < z0) { float t = z0; z0 = z1; z1 = t; }
    /* every cell the box overlaps (touching an edge does not count) */
    float fx0 = (x0 - g->origin.x) * g->inv, fx1 = (x1 - g->origin.x) * g->inv, fz0 = (z0 - g->origin.z) * g->inv, fz1 = (z1 - g->origin.z) * g->inv;
    int cx0 = fx0 < 0 ? 0 : (int)fx0, cz0 = fz0 < 0 ? 0 : (int)fz0;
    int cx1 = fx1 <= 0 ? -1 : (int)fx1, cz1 = fz1 <= 0 ? -1 : (int)fz1;
    if ((float)cx1 == fx1) cx1--;
    if ((float)cz1 == fz1) cz1--;
    if (cx1 >= g->w) cx1 = g->w - 1;
    if (cz1 >= g->h) cz1 = g->h - 1;
    bool changed = false;
    for (int y = cz0; y <= cz1; y++) for (int x = cx0; x <= cx1; x++) {
        uint8_t *b = &g->blk[y * g->w + x], nb = blocked ? (uint8_t)(*b < 255 ? *b + 1 : 255) : (uint8_t)(*b ? *b - 1 : 0);
        if ((*b != 0) != (nb != 0) && g->base[y * g->w + x]) changed = true;
        *b = nb;
    }
    if (changed) flow_dirty_all(g);
}
uint8_t arc_flow_cost(arc_flow f, int x, int y) { flow_grid *g = flow_get(f); return g ? flow_cost(g, x, y) : 0; }
bool arc_flow_blocked_at(arc_flow f, arc_v3 pos) {
    flow_grid *g = flow_get(f); if (!g) return true;
    return flow_cost(g, flow_cx(g, pos.x), flow_cz(g, pos.z)) == 0;
}

/* the nearest open cell to (gx, gy): square rings outward, the smallest squared distance, then the lowest index */
static bool flow_nearest_open(const flow_grid *g, int gx, int gy, int *ox, int *oy) {
    if (flow_cost(g, gx, gy)) { *ox = gx; *oy = gy; return true; }
    int lim = g->w > g->h ? g->w : g->h;
    for (int ring = 1; ring <= lim; ring++) {
        int best = -1, bd = 0;
        for (int y = gy - ring; y <= gy + ring; y++) for (int x = gx - ring; x <= gx + ring; x++) {
            if (x != gx - ring && x != gx + ring && y != gy - ring && y != gy + ring) continue;
            if (!flow_cost(g, x, y)) continue;
            int d = (x - gx) * (x - gx) + (y - gy) * (y - gy), idx = y * g->w + x;
            if (best < 0 || d < bd || (d == bd && idx < best)) { best = idx; bd = d; }
        }
        /* (a farther ring can hold a closer cell by Euclid: look one ring more before settling) */
        if (best >= 0) {
            int r2 = ring + 1;
            for (int y = gy - r2; y <= gy + r2; y++) for (int x = gx - r2; x <= gx + r2; x++) {
                if (x != gx - r2 && x != gx + r2 && y != gy - r2 && y != gy + r2) continue;
                if (!flow_cost(g, x, y)) continue;
                int d = (x - gx) * (x - gx) + (y - gy) * (y - gy), idx = y * g->w + x;
                if (d < bd || (d == bd && idx < best)) { best = idx; bd = d; }
            }
            *ox = best % g->w; *oy = best / g->w; return true;
        }
    }
    return false;
}
/* 0.10.39: the blocked cells joined (4-way) to the blocked cell (gx, gy), into g->comp, marked FLOW_DIR_MARK in dir
   (the caller clears the marks). 0 when (gx, gy) is off the grid or the area is bigger than FLOW_COMP_MAX: then the
   goal falls back to the nearest open cell. Order: a fixed flood, so every machine gets the same list. */
static int flow_blocked_area(const flow_grid *g, int *comp, int gx, int gy, uint8_t *dir) {
    if (gx < 0 || gy < 0 || gx >= g->w || gy >= g->h) return 0;
    int n = 0, head = 0;
    comp[n++] = gy * g->w + gx; dir[gy * g->w + gx] = FLOW_DIR_MARK;
    while (head < n) {
        int i = comp[head++], x = i % g->w, y = i / g->w;
        for (int k = 0; k < 4; k++) {
            int nx = x + FLOW_DX[k], ny = y + FLOW_DY[k];
            if (nx < 0 || ny < 0 || nx >= g->w || ny >= g->h || flow_cost(g, nx, ny)) continue;
            int ni = ny * g->w + nx;
            if (dir[ni] == FLOW_DIR_MARK) continue;
            if (n >= FLOW_COMP_MAX) { for (int c = 0; c < n; c++) dir[comp[c]] = FLOW_DIR_NONE; return 0; }
            dir[ni] = FLOW_DIR_MARK; comp[n++] = ni;
        }
    }
    return n;
}
/* 0.12.0 about three times faster than before: every cell's cost with its blocks in one array with a blocked border round it (so nothing asks where the edge is), and distances in an array of
   the same shape. The distances are the shortest ones whatever order equal cells come in, so the fields are the same as ever */
static void flow_costs_ready(flow_grid *g) {
    if (!g->cost_old) return;
    int w2 = g->w + 2; memset(g->cost, 0, (size_t)w2 * (size_t)(g->h + 2));
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) { int i = y * g->w + x; g->cost[(y + 1) * w2 + x + 1] = g->blk[i] ? 0 : g->base[i]; }
    g->cost_old = false;
}
static void flow_build(const flow_grid *g, flow_work *q, int k) {   /* flow_costs_ready first */
    const flow_slot *sl = &g->slot[k];
    int w2 = g->w + 2, all = w2 * (g->h + 2), cells = g->w * g->h, used = 0, queued = 0, gx, gy;
    uint32_t *out = g->dist + (size_t)k * (size_t)cells, *dist = q->dist;
    uint8_t *dir = g->dir + (size_t)k * (size_t)cells;
    const uint8_t *cost = g->cost; flow_entry *pool = q->pool; int *head = q->bhead;
    memset(dir, FLOW_DIR_NONE, (size_t)cells); memset(dist, 0xFF, sizeof(uint32_t) * (size_t)all); memset(head, 0xFF, sizeof(int) * FLOW_NBUCKET);
    int nc = flow_cost(g, sl->gx, sl->gy) ? 0 : flow_blocked_area(g, q->comp, sl->gx, sl->gy, dir);
    if (nc > 0) {
        /* 0.10.39: the goal is inside a blocked area (a building, a rock): the goal cells are the open cells within
           radius of that area, measured between cell centres, and always the cells touching it. Units arrive on
           whichever side they reach. (Before, the radius was drawn round the one open cell nearest the goal, which
           could be on the far side and stop units short of the walls.) */
        int rc = (int)(sl->radius * g->inv) + 2;
        float r = sl->radius > g->cell * 1.5f ? sl->radius : g->cell * 1.5f, r2 = r * r;
        for (int c = 0; c < nc; c++) {
            int cx = q->comp[c] % g->w, cy = q->comp[c] / g->w;
            for (int y = cy - rc; y <= cy + rc; y++) for (int x = cx - rc; x <= cx + rc; x++) {
                if (!flow_cost(g, x, y)) continue;
                int i = (y + 1) * w2 + x + 1;
                if (dist[i] == 0) continue;
                float dx = (float)(x - cx) * g->cell, dz = (float)(y - cy) * g->cell;
                if (dx * dx + dz * dz > r2) continue;
                dist[i] = 0; pool[used] = (flow_entry){ head[0], i, 0 }; head[0] = used++; queued++;
            }
        }
        for (int c = 0; c < nc; c++) dir[q->comp[c]] = FLOW_DIR_NONE;
    } else if (flow_nearest_open(g, sl->gx, sl->gy, &gx, &gy)) {
        /* goal cells: open cells whose centre is within radius of the goal cell's centre (the goal cell always) */
        int rc = (int)(sl->radius * g->inv) + 1;
        float r2 = sl->radius * sl->radius;
        for (int y = gy - rc; y <= gy + rc; y++) for (int x = gx - rc; x <= gx + rc; x++) {
            if (!flow_cost(g, x, y)) continue;
            float dx = (float)(x - gx) * g->cell, dz = (float)(y - gy) * g->cell;
            if (!(x == gx && y == gy) && dx * dx + dz * dz > r2) continue;
            int i = (y + 1) * w2 + x + 1;
            dist[i] = 0; pool[used] = (flow_entry){ head[0], i, 0 }; head[0] = used++; queued++;
        }
    }
    /* Dial's algorithm: buckets by distance mod FLOW_NBUCKET; stale entries skipped */
    const int step[8] = { 1, -1, w2, -w2, w2 + 1, w2 - 1, 1 - w2, -w2 - 1 };   /* (as FLOW_DX, FLOW_DY) */
    for (uint32_t cur = 0; queued > 0; ) {
        int b = (int)(cur % FLOW_NBUCKET), e = head[b];
        if (e < 0) { cur++; continue; }
        head[b] = pool[e].next; queued--;
        int i = pool[e].cell;
        if (pool[e].dist != dist[i]) continue;
        uint32_t c[4];
        for (int n = 0; n < 8; n++) {
            int ni = i + step[n]; uint32_t cn = cost[ni];
            if (n < 4) c[n] = cn;
            if (!cn || (n >= 4 && (!c[n & 1] || !c[n < 6 ? 2 : 3]))) continue;
            uint32_t nd = cur + (n < 4 ? FLOW_STRAIGHT : FLOW_DIAG) * cn;
            if (nd >= dist[ni]) continue;
            dist[ni] = nd;
            if (used >= q->room) continue;   /* (cannot happen: each cell improves at most 8 times) */
            int nb = (int)(nd % FLOW_NBUCKET);
            pool[used] = (flow_entry){ head[nb], ni, nd }; head[nb] = used++; queued++;
        }
    }
    /* each reached cell points at its cheapest neighbour (fixed order breaks ties) */
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) {
        int i = y * g->w + x, p = (y + 1) * w2 + x + 1;
        uint32_t best = out[i] = dist[p]; int bk = FLOW_DIR_NONE;
        if (best == 0) { dir[i] = FLOW_DIR_GOAL; continue; }
        if (best == FLOW_UNREACHED) continue;
        for (int n = 0; n < 4; n++) { uint32_t d = dist[p + step[n]]; if (d < best) { best = d; bk = n; } }   /* (blocked cells are never reached) */
        for (int n = 4; n < 8; n++) { uint32_t d = dist[p + step[n]]; if (d < best && cost[p + step[n & 1]] && cost[p + step[n < 6 ? 2 : 3]]) { best = d; bk = n; } }
        dir[i] = (uint8_t)bk;
    }
}
static void flow_unstale(flow_grid *g, flow_slot *sl) { if (sl->stale) { sl->stale = false; g->nstale--; } }
static flow_grid *flow_ready(arc_flow f, int field) {
    flow_grid *g = flow_get(f);
    if (!g || field < 0 || field >= g->nf || !g->slot[field].used) return NULL;
    flow_slot *sl = &g->slot[field];
    if (arc__in_job()) {   /* 0.12.0: several threads at once. They only read, but for the first of them to meet a field that a load has to work out again */
        if (sl->dirty) { if (!sl->turn) arc__job_bad("an arc_flow field was used that the costs have changed under (ask arc_flow_field for it again first)"); return NULL; }
        if (arc__atomic_get(&g->nstale)) { arc__jobs_lock(); if (sl->stale) { flow_costs_ready(g); flow_build(g, &g->work[0], field); sl->stale = false; arc__atomic_add(&g->nstale, -1); } arc__jobs_unlock(); }
        return g;
    }
    if (sl->dirty && g->budget) { if (!sl->turn) { sl->turn = ++g->clock; g->nwait++; } return NULL; }
    if (!sl->dirty && !sl->stale) return g;
    flow_costs_ready(g);
    if (sl->dirty) { flow_build(g, &g->work[0], field); flow_unstale(g, sl); sl->dirty = false; g->all_dirty = false; g->builds++; sl->gen = g->builds; }
    else { flow_build(g, &g->work[0], field); flow_unstale(g, sl); }
    return g;
}
/* 0.12.0 under a budget: at the end of a tick the fields that have waited longest, side by side. What a field comes out as depends on nothing but the costs and its goal, and they are counted
   afterwards in their order, so neither the number of threads nor who was first shows */
typedef struct { uint32_t turn; int k; } flow_turn;
typedef struct { flow_grid *g; const flow_turn *list; int n, lanes; } flow_batch;
static int flow_turn_cmp(const void *a, const void *b) { uint32_t x = ((const flow_turn *)a)->turn, y = ((const flow_turn *)b)->turn; return x < y ? -1 : x > y; }
static void flow_lane(int from, int to, void *user) { flow_batch *b = (flow_batch *)user; for (int l = from; l < to; l++) for (int i = l; i < b->n; i += b->lanes) flow_build(b->g, &b->g->work[l], b->list[i].k); }
void arc__flow_tick(void) {
    for (int i = 0; i < FLOW_MAX; i++) {
        flow_grid *g = &g_flow[i]; if (!g->used || !g->nwait) continue;
        flow_turn *list = (flow_turn *)malloc(sizeof(flow_turn) * (size_t)g->nwait); if (!list) return;
        int n = 0; for (int k = 0; k < g->nused && n < g->nwait; k++) if (g->slot[k].turn) list[n++] = (flow_turn){ g->slot[k].turn, k };
        qsort(list, (size_t)n, sizeof *list, flow_turn_cmp);
        flow_batch b = { g, list, n < g->budget ? n : g->budget, 1 };
        int lanes = arc_jobs_count() < b.n ? arc_jobs_count() : b.n; while (b.lanes < lanes && flow_work_ready(g, &g->work[b.lanes])) b.lanes++;
        flow_costs_ready(g);
        arc_jobs_run(flow_lane, b.lanes, 1, &b);
        for (int q = 0; q < b.n; q++) { flow_slot *sl = &g->slot[list[q].k]; flow_unstale(g, sl); sl->dirty = false; sl->turn = 0; sl->gen = ++g->builds; g->nwait--; g->all_dirty = false; }
        free(list);
    }
}
void arc_flow_set_budget(arc_flow f, int fields_per_tick) {
    flow_grid *g = flow_get(f); if (!g) return;
    g->budget = fields_per_tick > 0 ? fields_per_tick : 0;
    if (!g->budget) { for (int k = 0; k < g->nused; k++) g->slot[k].turn = 0; g->nwait = 0; }   /* (those waiting: when next used, as ever) */
}
bool arc_flow_is_ready(arc_flow f, int field) {
    flow_grid *g = flow_get(f);
    return g && field >= 0 && field < g->nused && !(g->budget && g->slot[field].dirty);
}
int arc_flow_field(arc_flow f, arc_v3 goal, float goal_radius) {
    flow_grid *g = flow_get(f); if (!g) return -1;
    if (ARC__JOB_BAD("arc_flow_field was called (ask for the fields before, sample them inside)")) return -1;
    if (!(goal_radius > 0)) goal_radius = 0;
    int gx = flow_cx(g, goal.x), gy = flow_cz(g, goal.z);
    if (gx < 0) gx = 0;
    if (gx >= g->w) gx = g->w - 1;
    if (gy < 0) gy = 0;
    if (gy >= g->h) gy = g->h - 1;
    g->clock++;
    int k = -1;
    for (int i = g->hhead[flow_hash(gx, gy, goal_radius) & (uint32_t)g->hmask]; i >= 0; i = g->hnext[i]) if (g->slot[i].gx == gx && g->slot[i].gy == gy && g->slot[i].radius == goal_radius) { k = i; break; }
    if (k < 0) {
        if (g->nused < g->nf) k = g->nused++;
        else {   /* least recently used */
            k = 0; for (int i = 1; i < g->nf; i++) if (g->slot[i].lru < g->slot[k].lru) k = i;
            g->evictions++; flow_unlink(g, k); flow_unstale(g, &g->slot[k]); if (g->slot[k].turn) g->nwait--;
        }
        g->slot[k] = (flow_slot){ gx, gy, goal_radius, 0, 0, 0, true, true, false };
        flow_link(g, k);
    }
    g->slot[k].lru = g->clock;
    flow_ready(f, k);
    return k;
}
static arc_v2 flow_cell_vec(const uint8_t d) {
    static const float D = 0.70710678f;
    switch (d) {
    case 0: return (arc_v2){ 1, 0 };  case 1: return (arc_v2){ -1, 0 }; case 2: return (arc_v2){ 0, 1 };  case 3: return (arc_v2){ 0, -1 };
    case 4: return (arc_v2){ D, D };  case 5: return (arc_v2){ -D, D }; case 6: return (arc_v2){ D, -D }; case 7: return (arc_v2){ -D, -D };
    default: return (arc_v2){ 0, 0 };
    }
}
arc_v2 arc_flow_dir(arc_flow f, int field, arc_v3 pos) {
    flow_grid *g = flow_ready(f, field); if (!g) return (arc_v2){ 0, 0 };
    if (!arc__in_job()) g->slot[field].lru = g->clock;
    int cells = g->w * g->h;
    const uint8_t *dir = g->dir + (size_t)field * (size_t)cells;
    int cx = flow_cx(g, pos.x), cz = flow_cz(g, pos.z);
    if (cx >= 0 && cz >= 0 && cx < g->w && cz < g->h && dir[cz * g->w + cx] == FLOW_DIR_GOAL) return (arc_v2){ 0, 0 };
    /* blend the four cell centres around pos (bilinear), skipping cells with no direction */
    float fx = (pos.x - g->origin.x) * g->inv - 0.5f, fz = (pos.z - g->origin.z) * g->inv - 0.5f;
    int x0 = fx < 0 ? (int)fx - 1 : (int)fx, z0 = fz < 0 ? (int)fz - 1 : (int)fz;
    if ((float)x0 > fx) x0--;
    if ((float)z0 > fz) z0--;
    float tx = fx - (float)x0, tz = fz - (float)z0;
    float vx = 0, vz = 0;
    for (int k = 0; k < 4; k++) {
        int x = x0 + (k & 1), z = z0 + (k >> 1);
        if (x < 0 || z < 0 || x >= g->w || z >= g->h) continue;
        uint8_t d = dir[z * g->w + x];
        if (d >= FLOW_DIR_NONE) continue;
        float w = ((k & 1) ? tx : 1.0f - tx) * ((k >> 1) ? tz : 1.0f - tz);
        arc_v2 v = flow_cell_vec(d);
        vx += v.x * w; vz += v.y * w;
    }
    float len = arc_sqrtf(vx * vx + vz * vz);
    if (len < 1e-4f) {   /* (in a blocked cell or between opposed arrows: the own cell's arrow, else any neighbour's) */
        if (cx >= 0 && cz >= 0 && cx < g->w && cz < g->h && dir[cz * g->w + cx] < FLOW_DIR_NONE) return flow_cell_vec(dir[cz * g->w + cx]);
        const uint32_t *dist = g->dist + (size_t)field * (size_t)cells;
        uint32_t best = FLOW_UNREACHED; int bk = -1;
        for (int n = 0; n < 8; n++) {
            int nx = cx + FLOW_DX[n], nz = cz + FLOW_DY[n];
            if (nx < 0 || nz < 0 || nx >= g->w || nz >= g->h || !flow_cost(g, nx, nz)) continue;
            if (dist[nz * g->w + nx] < best) { best = dist[nz * g->w + nx]; bk = n; }
        }
        return bk >= 0 ? flow_cell_vec((uint8_t)bk) : (arc_v2){ 0, 0 };
    }
    return (arc_v2){ vx / len, vz / len };
}
float arc_flow_distance(arc_flow f, int field, arc_v3 pos) {
    flow_grid *g = flow_ready(f, field); if (!g) return -1;
    int cx = flow_cx(g, pos.x), cz = flow_cz(g, pos.z);
    if (cx < 0 || cz < 0 || cx >= g->w || cz >= g->h) return -1;
    uint32_t d = g->dist[(size_t)field * (size_t)(g->w * g->h) + (size_t)(cz * g->w + cx)];
    return d == FLOW_UNREACHED ? -1.0f : (float)d * (g->cell / (float)FLOW_STRAIGHT);
}
bool arc_flow_line_clear(arc_flow f, arc_v3 a, arc_v3 b) {
    flow_grid *g = flow_get(f); if (!g) return false;
    float ax = (a.x - g->origin.x) * g->inv, az = (a.z - g->origin.z) * g->inv, bx = (b.x - g->origin.x) * g->inv, bz = (b.z - g->origin.z) * g->inv;
    int x = flow_cx(g, a.x), z = flow_cz(g, a.z), ex = flow_cx(g, b.x), ez = flow_cz(g, b.z);
    if (!flow_cost(g, x, z) || !flow_cost(g, ex, ez)) return false;
    float dx = bx - ax, dz = bz - az;
    int sx = dx > 0 ? 1 : dx < 0 ? -1 : 0, sz = dz > 0 ? 1 : dz < 0 ? -1 : 0;
    float big = 1e30f;
    float tdx = sx ? (float)sx / dx : big, tdz = sz ? (float)sz / dz : big;
    float tmx = sx > 0 ? ((float)(x + 1) - ax) / dx : sx < 0 ? (ax - (float)x) / -dx : big;
    float tmz = sz > 0 ? ((float)(z + 1) - az) / dz : sz < 0 ? (az - (float)z) / -dz : big;
    for (int guard = 0; guard < g->w + g->h + 4 && (x != ex || z != ez); guard++) {
        if (tmx < tmz) { x += sx; tmx += tdx; }
        else if (tmz < tmx) { z += sz; tmz += tdz; }
        else {   /* through a corner exactly: both side cells must be open */
            if (!flow_cost(g, x + sx, z) || !flow_cost(g, x, z + sz)) return false;
            x += sx; z += sz; tmx += tdx; tmz += tdz;
        }
        if (!flow_cost(g, x, z)) return false;
    }
    return true;
}
void arc_flow_draw(arc_flow f, int field, uint32_t rgb) {
    flow_grid *g = flow_ready(f, field); if (!g) return;
    const uint8_t *dir = g->dir + (size_t)field * (size_t)(g->w * g->h);
    float y = g->origin.y + 0.05f, s = g->cell * 0.35f;
    for (int z = 0; z < g->h; z++) for (int x = 0; x < g->w; x++) {
        uint8_t d = dir[z * g->w + x];
        float cx = g->origin.x + ((float)x + 0.5f) * g->cell, cz = g->origin.z + ((float)z + 0.5f) * g->cell;
        if (g->has_terrain) y = arc_terrain_height(g->terrain, cx, cz) + 0.05f;
        if (d == FLOW_DIR_GOAL) {
            arc_draw_line(arc_v3_make(cx - s, y, cz), arc_v3_make(cx + s, y, cz), rgb);
            arc_draw_line(arc_v3_make(cx, y, cz - s), arc_v3_make(cx, y, cz + s), rgb);
            continue;
        }
        if (d >= FLOW_DIR_NONE) continue;
        arc_v2 v = flow_cell_vec(d);
        arc_v3 tip = arc_v3_make(cx + v.x * s, y, cz + v.y * s), tail = arc_v3_make(cx - v.x * s, y, cz - v.y * s);
        arc_draw_line(tail, tip, rgb);
        arc_draw_line(tip, arc_v3_make(tip.x - (v.x - v.y) * s * 0.4f, y, tip.z - (v.y + v.x) * s * 0.4f), rgb);
    }
}
arc_flow_stats arc_flow_get_stats(arc_flow f) {
    arc_flow_stats st; memset(&st, 0, sizeof st);
    flow_grid *g = flow_get(f); if (!g) return st;
    st.builds = g->builds; st.evictions = g->evictions; st.max_fields = g->nf; st.fields = g->nused; st.waiting = g->nwait;
    for (int k = 0; k < g->nused; k++) if (g->slot[k].dirty) st.dirty++;
    for (int i = 0; i < g->w * g->h; i++) if (!flow_cost(g, i % g->w, i / g->w)) st.blocked_cells++;
    return st;
}
/* saved: costs, blocks and the cache's bookkeeping (not the fields: they are rebuilt from those when next used) */
size_t arc_flow_save(arc_flow f, void *buf, size_t cap) {
    flow_grid *g = flow_get(f); if (!g) return 0;
    size_t cells = (size_t)g->w * (size_t)g->h, need = 16 + cells * 2 + (size_t)g->nf * sizeof(flow_slot) + 12;
    if (!buf || cap < need) return need;
    uint8_t *p = (uint8_t *)buf;
    int32_t hdr[4] = { 0x324F4C46, g->w, g->h, g->nf };
    memcpy(p, hdr, 16); p += 16;
    memcpy(p, g->base, cells); p += cells;
    memcpy(p, g->blk, cells); p += cells;
    for (int k = 0; k < g->nf; k++) { flow_slot sl = g->slot[k]; sl.stale = false; memcpy(p, &sl, sizeof sl); p += sizeof sl; }
    uint32_t tail[3] = { g->clock, g->builds, g->evictions };
    memcpy(p, tail, 12);
    return need;
}
bool arc_flow_load(arc_flow f, const void *buf, size_t size) {
    flow_grid *g = flow_get(f); if (!g || !buf) return false;
    size_t cells = (size_t)g->w * (size_t)g->h, need = 16 + cells * 2 + (size_t)g->nf * sizeof(flow_slot) + 12;
    const uint8_t *p = (const uint8_t *)buf;
    int32_t hdr[4];
    if (size < 16) return false;
    memcpy(hdr, p, 16);
    bool old = hdr[0] == 0x574F4C46; if (old) need -= (size_t)g->nf * (sizeof(flow_slot) - sizeof(flow_slot_old));   /* (saved before 0.12.0) */
    if (size < need) return false;
    if ((hdr[0] != 0x324F4C46 && !old) || hdr[1] != g->w || hdr[2] != g->h || hdr[3] != g->nf) return false;
    p += 16;
    memcpy(g->base, p, cells); p += cells;
    memcpy(g->blk, p, cells); p += cells;
    for (int j = 0; j <= g->hmask; j++) g->hhead[j] = -1;
    g->nused = g->nwait = 0; g->nstale = 0; g->all_dirty = true; g->cost_old = true;
    for (int k = 0; k < g->nf; k++) {
        flow_slot *sl = &g->slot[k];
        if (old) { flow_slot_old o; memcpy(&o, p, sizeof o); p += sizeof o; *sl = (flow_slot){ o.gx, o.gy, o.radius, o.lru, o.gen, 0, o.used, o.dirty, false }; }
        else { memcpy(sl, p, sizeof *sl); p += sizeof *sl; }
        if (!sl->used) continue;
        sl->stale = !sl->dirty; g->nstale += sl->stale; g->nwait += sl->turn != 0; if (!sl->dirty) g->all_dirty = false;
        g->nused = k + 1;
    }
    for (int k = g->nused - 1; k >= 0; k--) flow_link(g, k);
    if (!g->budget && g->nwait) arc_flow_set_budget(f, 0);
    uint32_t tail[3]; memcpy(tail, p, 12);
    g->clock = tail[0]; g->builds = tail[1]; g->evictions = tail[2];
    return true;
}

/* ---- crowds ---- */

static float crowd_height(const flow_grid *g, float x, float z) { return g->has_terrain ? arc_terrain_height(g->terrain, x, z) : g->origin.y; }
/* push a circle out of blocked cells (and off the grid); a centre inside one goes to the nearest open cell first */
static void crowd_unblock(const flow_grid *g, arc_crowd_unit *u) {
    int cx = flow_cx(g, u->pos.x), cz = flow_cz(g, u->pos.z);
    if (!flow_cost(g, cx, cz)) {
        int ox, oz;
        int qx = cx < 0 ? 0 : cx >= g->w ? g->w - 1 : cx, qz = cz < 0 ? 0 : cz >= g->h ? g->h - 1 : cz;
        if (!flow_nearest_open(g, qx, qz, &ox, &oz)) return;
        float x0 = g->origin.x + (float)ox * g->cell, z0 = g->origin.z + (float)oz * g->cell;
        float m = u->radius < g->cell * 0.5f ? u->radius : g->cell * 0.5f;
        u->pos.x = u->pos.x < x0 + m ? x0 + m : u->pos.x > x0 + g->cell - m ? x0 + g->cell - m : u->pos.x;
        u->pos.z = u->pos.z < z0 + m ? z0 + m : u->pos.z > z0 + g->cell - m ? z0 + g->cell - m : u->pos.z;
        cx = ox; cz = oz;
    }
    for (int pass = 0; pass < 2; pass++) {
        int r = (int)(u->radius * g->inv) + 1;
        cx = flow_cx(g, u->pos.x); cz = flow_cz(g, u->pos.z);
        for (int y = cz - r; y <= cz + r; y++) for (int x = cx - r; x <= cx + r; x++) {
            if (flow_cost(g, x, y)) continue;
            float bx0 = g->origin.x + (float)x * g->cell, bz0 = g->origin.z + (float)y * g->cell, bx1 = bx0 + g->cell, bz1 = bz0 + g->cell;
            float px = u->pos.x < bx0 ? bx0 : u->pos.x > bx1 ? bx1 : u->pos.x, pz = u->pos.z < bz0 ? bz0 : u->pos.z > bz1 ? bz1 : u->pos.z;
            float dx = u->pos.x - px, dz = u->pos.z - pz, d2 = dx * dx + dz * dz;
            if (d2 >= u->radius * u->radius || d2 <= 0) continue;
            float d = arc_sqrtf(d2), push = u->radius - d + 0.001f;
            u->pos.x += dx / d * push; u->pos.z += dz / d * push;
        }
    }
}
static bool crowd_moving(const arc_crowd_unit *u) { return u->field >= 0 && !u->arrived; }
void arc_crowd_order(arc_crowd_unit *u, const int *ids, int n, int field) {
    for (int k = 0; k < n; k++) {
        arc_crowd_unit *c = &u[ids ? ids[k] : k];
        c->field = field; c->arrived = false; c->stuck = false; c->slotted = false;
        c->best = 1e30f; c->still = 0; c->displaced = false;
        if (field < 0) c->hold = c->pos;
    }
}
void arc_crowd_update(arc_crowd_unit *u, int n, arc_flow f, arc_spatial *s, const arc_crowd_desc *dp, float dt) {
    flow_grid *g = flow_get(f);
    if (!g || !s || n <= 0 || !(dt > 0)) return;
    arc_crowd_desc d = dp ? *dp : (arc_crowd_desc){ 0 };
    if (!(d.separation > 0)) d.separation = 0.65f;
    if (!(d.avoid_lookahead > 0)) d.avoid_lookahead = 2.0f;
    if (!(d.arrive_spread > 0)) d.arrive_spread = 0.15f;
    if (d.passes <= 0) d.passes = 4;
    if (!(d.stuck_time > 0)) d.stuck_time = 1.0f;
    if (n > s->max) n = s->max;
    arc_arena *fa = arc_frame(); size_t mark = arc_arena_mark(fa);
    bool *was_arrived = (bool *)arc_arena_alloc(fa, (size_t)n, 1);
    arc_v2 *want = (arc_v2 *)arc_arena_alloc(fa, sizeof(arc_v2) * (size_t)n, 8);
    int *nb = (int *)arc_arena_alloc(fa, sizeof(int) * 256, 4);
    int pcap = n * 6 + 64, (*pr)[2] = (int (*)[2])arc_arena_alloc(fa, sizeof(int) * 2 * (size_t)pcap, 8);
    if (!was_arrived || !want || !nb || !pr) { arc_arena_pop(fa, mark); return; }
    arc_spatial_clear(s);
    for (int i = 0; i < n; i++) { was_arrived[i] = u[i].arrived; arc_spatial_insert(s, i, u[i].pos.x, u[i].pos.z, u[i].radius, u[i].mask); }
    /* 1. what each unit wants, from the positions at the start of the tick */
    for (int i = 0; i < n; i++) {
        arc_crowd_unit *a = &u[i];
        want[i] = (arc_v2){ 0, 0 };
        float look = a->radius * 2 + d.arrive_spread + (crowd_moving(a) ? d.avoid_lookahead : 0.5f);
        int k = arc_spatial_query_radius(s, a->pos.x, a->pos.z, look, ~0u, nb, 256);
        if (k > 256) k = 256;
        if (crowd_moving(a)) {
            float dist = arc_flow_distance(f, a->field, a->pos);
            if (dist == 0 && !a->slotted) { a->arrived = true; continue; }
            /* group arrival: touching a unit of the same order that had arrived */
            bool touch = false;
            for (int q = 0; q < k && !a->slotted; q++) {
                int j = nb[q]; if (j == i || !was_arrived[j] || u[j].field != a->field) continue;
                float dx = u[j].pos.x - a->pos.x, dz = u[j].pos.z - a->pos.z, t = a->radius + u[j].radius + d.arrive_spread;
                if (dx * dx + dz * dz <= t * t) { touch = true; break; }
            }
            if (touch) { a->arrived = true; continue; }
            arc_v2 dir = { 0, 0 };
            if (a->slotted) {
                float sx = a->slot.x - a->pos.x, sz = a->slot.z - a->pos.z, sd = arc_sqrtf(sx * sx + sz * sz);
                if (sd < a->radius * 0.3f) { a->arrived = true; continue; }
                if ((dist >= 0 && dist < d.slot_range + 8.0f) && arc_flow_line_clear(f, a->pos, a->slot)) {
                    float sp = sd < 1.0f ? sd : 1.0f;
                    want[i] = (arc_v2){ sx / sd * a->speed * sp, sz / sd * a->speed * sp };
                    continue;
                }
            }
            if (dist < 0 && a->field < g->nused && !arc_flow_is_ready(f, a->field)) {   /* 0.12.0: its map waits under a budget: straight toward the goal meanwhile */
                const flow_slot *sl = &g->slot[a->field];
                float hx = g->origin.x + ((float)sl->gx + 0.5f) * g->cell - a->pos.x, hz = g->origin.z + ((float)sl->gy + 0.5f) * g->cell - a->pos.z, hd = arc_sqrtf(hx * hx + hz * hz);
                if (hd > sl->radius + g->cell) want[i] = (arc_v2){ hx / hd * a->speed, hz / hd * a->speed };
                continue;
            }
            if (dist < 0) continue;   /* unreachable: hold (stuck after stuck_time) */
            dir = arc_flow_dir(f, a->field, a->pos);
            /* avoid slower units ahead: steer to the side with more room */
            float side = 0;
            for (int q = 0; q < k; q++) {
                int j = nb[q]; if (j == i) continue;
                float rx = u[j].pos.x - a->pos.x, rz = u[j].pos.z - a->pos.z;
                float along = rx * dir.x + rz * dir.y, lat = rx * -dir.y + rz * dir.x, t = a->radius + u[j].radius;
                if (along <= 0 || along > d.avoid_lookahead + t) continue;
                if (lat > t || lat < -t) continue;
                float theirs = u[j].vel.x * dir.x + u[j].vel.z * dir.y;
                if (crowd_moving(&u[j]) && u[j].field == a->field && theirs > a->speed * 0.6f) continue;
                float w = 1.0f - along / (d.avoid_lookahead + t);
                side += (lat > 0 || (lat == 0 && i < j) ? -w : w);
            }
            if (side > 1) side = 1;
            if (side < -1) side = -1;
            float vx = dir.x + -dir.y * side * 0.8f, vz = dir.y + dir.x * side * 0.8f, len = arc_sqrtf(vx * vx + vz * vz);
            if (len > 1e-6f) want[i] = (arc_v2){ vx / len * a->speed, vz / len * a->speed };
        } else {
            /* idle: back to where it stood once moving units have passed */
            bool mover = false;
            for (int q = 0; q < k; q++) {
                int j = nb[q]; if (j == i || !crowd_moving(&u[j])) continue;
                float dx = u[j].pos.x - a->pos.x, dz = u[j].pos.z - a->pos.z, t = a->radius + u[j].radius + 1.0f;
                if (dx * dx + dz * dz <= t * t) { mover = true; break; }
            }
            if (a->displaced && !mover) {
                float hx = a->hold.x - a->pos.x, hz = a->hold.z - a->pos.z, hd = arc_sqrtf(hx * hx + hz * hz);
                if (hd < 0.1f) a->displaced = false;
                else { float sp = a->speed * 0.5f * (hd < 1.0f ? hd : 1.0f); want[i] = (arc_v2){ hx / hd * sp, hz / hd * sp }; }
            }
        }
    }
    /* 2. move: velocity toward what it wants, at most accel * dt */
    for (int i = 0; i < n; i++) {
        arc_crowd_unit *a = &u[i];
        if (a->arrived && !was_arrived[i]) { a->stuck = false; a->hold = a->pos; a->displaced = false; }
        float dvx = want[i].x - a->vel.x, dvz = want[i].y - a->vel.z, dl = arc_sqrtf(dvx * dvx + dvz * dvz), mx = (a->accel > 0 ? a->accel : 20.0f) * dt;
        if (dl > mx) { dvx = dvx / dl * mx; dvz = dvz / dl * mx; }
        a->vel.x += dvx; a->vel.z += dvz; a->vel.y = 0;
        a->pos.x += a->vel.x * dt; a->pos.z += a->vel.z * dt;
        crowd_unblock(g, a);
    }
    /* 3. push overlapping pairs apart: higher priority, or moving over idle, gives way less */
    for (int pass = 0; pass < d.passes; pass++) {
        arc_spatial_clear(s);
        for (int i = 0; i < n; i++) arc_spatial_insert(s, i, u[i].pos.x, u[i].pos.z, u[i].radius, 1);
        int np = arc_spatial_pairs(s, 1, pr, pcap);
        if (np > pcap) np = pcap;
        if (!np) break;
        for (int q = 0; q < np; q++) {
            arc_crowd_unit *a = &u[pr[q][0]], *b = &u[pr[q][1]];
            float dx = b->pos.x - a->pos.x, dz = b->pos.z - a->pos.z, dd = arc_sqrtf(dx * dx + dz * dz), t = a->radius + b->radius;
            if (dd >= t) continue;
            if (dd < 1e-6f) { dx = (pr[q][0] & 1) ? 1.0f : -1.0f; dz = (pr[q][1] & 1) ? 0.5f : -0.5f; dd = arc_sqrtf(dx * dx + dz * dz); }
            int ra = a->priority * 2 + (crowd_moving(a) ? 1 : 0), rb = b->priority * 2 + (crowd_moving(b) ? 1 : 0);
            float wa = ra == rb ? 0.5f : ra > rb ? 0.2f : 0.8f, push = (t - dd) * d.separation * 2.0f + 0.002f;
            float ux = dx / dd * push, uz = dz / dd * push;
            a->pos.x -= ux * wa; a->pos.z -= uz * wa;
            b->pos.x += ux * (1 - wa); b->pos.z += uz * (1 - wa);
            if (!crowd_moving(a) && crowd_moving(b)) a->displaced = true;
            if (!crowd_moving(b) && crowd_moving(a)) b->displaced = true;
            crowd_unblock(g, a); crowd_unblock(g, b);
        }
    }
    /* 4. progress, stuck, height */
    for (int i = 0; i < n; i++) {
        arc_crowd_unit *a = &u[i];
        if (crowd_moving(a)) {
            uint32_t gen = a->field < g->nf ? g->slot[a->field].gen : 0;
            if (gen != a->gen) { a->gen = gen; a->best = 1e30f; a->still = 0; }   /* (the field was rebuilt: distances changed) */
            float dist = a->slotted ? arc_sqrtf((a->slot.x - a->pos.x) * (a->slot.x - a->pos.x) + (a->slot.z - a->pos.z) * (a->slot.z - a->pos.z)) : arc_flow_distance(f, a->field, a->pos);
            if (dist < 0 && a->field < g->nused && !arc_flow_is_ready(f, a->field)) {}   /* (waiting for its map is not being stuck) */
            else if (dist >= 0 && dist < a->best - 0.25f) { a->best = dist; a->still = 0; a->stuck = false; }
            else { a->still += dt; if (a->still > d.stuck_time) a->stuck = true; }
        } else {
            a->stuck = false;
            if (!a->displaced) a->hold = a->pos;
            if (a->displaced && a->still > d.stuck_time * 3) { a->displaced = false; a->hold = a->pos; }
            a->still = a->displaced ? a->still + dt : 0;
        }
        a->pos.y = crowd_height(g, a->pos.x, a->pos.z);
    }
    arc_arena_pop(fa, mark);
}
void arc_crowd_formation(const arc_crowd_unit *u, const int *ids, int n, arc_v3 goal, float spacing, arc_v3 *slots) {
    if (n <= 0 || !u || !slots) return;
    if (!(spacing > 0)) spacing = 1.0f;
    float cx = 0, cz = 0;
    for (int k = 0; k < n; k++) { const arc_crowd_unit *a = &u[ids ? ids[k] : k]; cx += a->pos.x; cz += a->pos.z; }
    cx /= (float)n; cz /= (float)n;
    float fx = goal.x - cx, fz = goal.z - cz, fl = arc_sqrtf(fx * fx + fz * fz);
    if (fl < 1e-4f) { fx = 0; fz = 1; } else { fx /= fl; fz /= fl; }
    float rx = fz, rz = -fx;   /* (to the right when facing f) */
    int cols = 1; while (cols * cols < n) cols++;
    int rows = (n + cols - 1) / cols;
    /* units ordered front to back (projection on f, then k), each row left to right */
    arc_arena *fa = arc_frame(); size_t mark = arc_arena_mark(fa);
    int *ord = (int *)arc_arena_alloc(fa, sizeof(int) * (size_t)n, 4);
    float *key = (float *)arc_arena_alloc(fa, sizeof(float) * (size_t)n, 4);
    if (!ord || !key) { arc_arena_pop(fa, mark); return; }
    for (int k = 0; k < n; k++) { const arc_crowd_unit *a = &u[ids ? ids[k] : k]; ord[k] = k; key[k] = (a->pos.x - cx) * fx + (a->pos.z - cz) * fz; }
    for (int i = 1; i < n; i++) { int t = ord[i], j = i - 1; while (j >= 0 && (key[ord[j]] < key[t] || (key[ord[j]] == key[t] && ord[j] > t))) { ord[j + 1] = ord[j]; j--; } ord[j + 1] = t; }
    for (int r = 0; r < rows; r++) {
        int a0 = r * cols, a1 = a0 + cols < n ? a0 + cols : n, cnt = a1 - a0;
        for (int k = a0; k < a1; k++) { const arc_crowd_unit *a = &u[ids ? ids[ord[k]] : ord[k]]; key[ord[k]] = (a->pos.x - cx) * rx + (a->pos.z - cz) * rz; }
        for (int i = a0 + 1; i < a1; i++) { int t = ord[i], j = i - 1; while (j >= a0 && (key[ord[j]] > key[t] || (key[ord[j]] == key[t] && ord[j] > t))) { ord[j + 1] = ord[j]; j--; } ord[j + 1] = t; }
        float back = ((float)r - (float)(rows - 1) * 0.5f) * spacing;
        for (int c = 0; c < cnt; c++) {
            float side = ((float)c - (float)(cnt - 1) * 0.5f) * spacing;
            slots[ord[a0 + c]] = arc_v3_make(goal.x + rx * side - fx * back, goal.y, goal.z + rz * side - fz * back);
        }
    }
    arc_arena_pop(fa, mark);
}

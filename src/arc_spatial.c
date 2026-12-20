/* ARC 0.10.34 arc_spatial: a uniform-grid spatial hash on the x/z plane (RTS request #35).

   Plain data in an arena: fixed capacity, no allocation after arc_spatial_init. Inserting appends the item and notes
   the one cell under its centre (positions outside the bounds clamp to the edge cells). The first query after inserts
   counting-sorts the items by cell into a second set of arrays, so a row of cells is one contiguous run and a query
   walks memory in order. A query widens its cell range by the largest radius inserted since the last clear, so an item
   is never listed twice and the queries need no marks. Every result list is sorted by id (ties: insertion order), so
   the answers are the same on every machine whatever order the cells are visited in. Only + - * / and arc_sqrtf (exact
   under IEEE 754) touch the floats. */

static int spatial_cx(const arc_spatial *s, float x) {
    float f = (x - s->x0) * s->inv;
    return f < 0 ? 0 : f >= (float)s->gw ? s->gw - 1 : (int)f;
}
static int spatial_cz(const arc_spatial *s, float z) {
    float f = (z - s->z0) * s->inv;
    return f < 0 ? 0 : f >= (float)s->gh ? s->gh - 1 : (int)f;
}

bool arc_spatial_init(arc_spatial *s, arc_arena *a, int max_items, float cell, float x0, float z0, float x1, float z1) {
    memset(s, 0, sizeof *s);
    if (!a || max_items < 1 || !(cell > 0) || !(x1 > x0) || !(z1 > z0)) return false;
    float fw = (x1 - x0) / cell, fh = (z1 - z0) / cell;
    if (fw > 4096 || fh > 4096) return false;   /* (at most 16M cells: pick a larger cell) */
    int gw = (int)fw, gh = (int)fh;
    if ((float)gw < fw) gw++;
    if ((float)gh < fh) gh++;
    if (gw < 1) gw = 1;
    if (gh < 1) gh = 1;
    size_t mark = arc_arena_mark(a), m = (size_t)max_items;
    s->id = (int *)arc_arena_alloc(a, sizeof(int) * m, 16);
    s->cellof = (int *)arc_arena_alloc(a, sizeof(int) * m, 16);
    s->scratch = (int *)arc_arena_alloc(a, sizeof(int) * m * 4, 16);   /* (4 slices: lists, sorting, ranks, partners) */
    s->mask = (uint32_t *)arc_arena_alloc(a, sizeof(uint32_t) * m, 16);
    s->x = (float *)arc_arena_alloc(a, sizeof(float) * m, 16);
    s->z = (float *)arc_arena_alloc(a, sizeof(float) * m, 16);
    s->r = (float *)arc_arena_alloc(a, sizeof(float) * m, 16);
    s->start = (int *)arc_arena_alloc(a, sizeof(int) * ((size_t)gw * (size_t)gh + 1), 16);
    s->sidx = (int *)arc_arena_alloc(a, sizeof(int) * m, 16);
    s->sx = (float *)arc_arena_alloc(a, sizeof(float) * m, 16);
    s->sz = (float *)arc_arena_alloc(a, sizeof(float) * m, 16);
    s->sr = (float *)arc_arena_alloc(a, sizeof(float) * m, 16);
    s->smask = (uint32_t *)arc_arena_alloc(a, sizeof(uint32_t) * m, 16);
    s->tests = (uint32_t *)arc_arena_alloc(a, sizeof(uint32_t) * 4, 16);
    if (!s->id || !s->cellof || !s->scratch || !s->mask || !s->x || !s->z || !s->r || !s->start || !s->sidx || !s->sx ||
        !s->sz || !s->sr || !s->smask || !s->tests) {
        arc_arena_pop(a, mark); memset(s, 0, sizeof *s); return false;
    }
    s->max = max_items; s->cell = cell; s->inv = 1.0f / cell;
    s->x0 = x0; s->z0 = z0; s->x1 = x1; s->z1 = z1; s->gw = gw; s->gh = gh;
    arc_spatial_clear(s);
    return true;
}

/* the counting sort by cell (stable: insertion order inside a cell). Writes only through the struct's pointers */
static void spatial_build(const arc_spatial *s) {
    if (s->tests[1]) return;
    int cells = s->gw * s->gh, *st = s->start;
    memset(st, 0, sizeof(int) * (size_t)(cells + 1));
    for (int i = 0; i < s->n; i++) st[s->cellof[i] + 1]++;
    for (int c = 0; c < cells; c++) st[c + 1] += st[c];
    for (int i = 0; i < s->n; i++) {   /* start[c] is cell c's cursor here; shifted back after */
        int k = st[s->cellof[i]]++;
        s->sidx[k] = i; s->sx[k] = s->x[i]; s->sz[k] = s->z[i]; s->sr[k] = s->r[i]; s->smask[k] = s->mask[i];
    }
    for (int c = cells; c > 0; c--) st[c] = st[c - 1];
    st[0] = 0;
    s->tests[1] = 1;
}

/* 0.10.34 the last filled hash's numbers, kept at each clear (for `stats`, without keeping a pointer to it) */
static arc_spatial_stats g_spatial_last;
arc_spatial_stats arc_spatial_get_stats(const arc_spatial *s) {
    arc_spatial_stats st; memset(&st, 0, sizeof st);
    if (!s || !s->id) return st;
    spatial_build(s);
    st.items = s->n; st.dropped = s->dropped; st.cells = s->gw * s->gh; st.tests = s->tests[0];
    for (int c = 0; c < st.cells; c++) {
        int k = s->start[c + 1] - s->start[c];
        if (k) st.cells_used++;
        if (k > st.largest_cell) st.largest_cell = k;
    }
    return st;
}
void arc__spatial_stats_line(void) {
    const arc_spatial_stats *st = &g_spatial_last;
    if (st->cells) printf("ARC spatial items=%d cells=%d cells_used=%d largest_cell=%d dropped=%d tests=%u\n", st->items, st->cells, st->cells_used, st->largest_cell, st->dropped, (unsigned)st->tests);
}
void arc_spatial_clear(arc_spatial *s) {
    if (!s->id) return;
    if (s->n && s->tests[1]) g_spatial_last = arc_spatial_get_stats(s);   /* (only when queried: no sort just for stats) */
    s->n = 0; s->dropped = 0; s->max_r = 0; s->tests[0] = 0; s->tests[1] = 0;
}
void arc_spatial_insert(arc_spatial *s, int id, float x, float z, float radius, uint32_t mask) {
    if (!s->id) return;
    if (s->n >= s->max) { s->dropped++; return; }
    if (!(radius >= 0)) radius = 0;   /* (NaN or negative: a point) */
    int i = s->n++;
    s->id[i] = id; s->x[i] = x; s->z[i] = z; s->r[i] = radius; s->mask[i] = mask;
    s->cellof[i] = spatial_cz(s, z) * s->gw + spatial_cx(s, x);
    if (radius > s->max_r) s->max_r = radius;
    s->tests[1] = 0;
}

/* sort item indices by (id, index): insertion sort for short lists, else a merge sort through tmp */
static bool spatial_less(const arc_spatial *s, int a, int b) { return s->id[a] < s->id[b] || (s->id[a] == s->id[b] && a < b); }
static void spatial_sort(const arc_spatial *s, int *v, int n, int *tmp) {
    if (n < 24) {
        for (int i = 1; i < n; i++) {
            int t = v[i], k = i - 1;
            while (k >= 0 && spatial_less(s, t, v[k])) { v[k + 1] = v[k]; k--; }
            v[k + 1] = t;
        }
        return;
    }
    for (int w = 1; w < n; w *= 2) {
        for (int lo = 0; lo < n; lo += 2 * w) {
            int mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, a = lo, b = mid, o = lo;
            while (a < mid && b < hi) tmp[o++] = spatial_less(s, v[b], v[a]) ? v[b++] : v[a++];
            while (a < mid) tmp[o++] = v[a++];
            while (b < hi) tmp[o++] = v[b++];
        }
        memcpy(v, tmp, sizeof(int) * (size_t)n);
    }
}
static int spatial_emit(const arc_spatial *s, int found, int *out, int max) {
    spatial_sort(s, s->scratch, found, s->scratch + s->max);
    int k = found < max ? found : max;
    for (int i = 0; i < k; i++) out[i] = s->id[s->scratch[i]];
    return found;
}

int arc_spatial_query_radius(const arc_spatial *s, float x, float z, float r, uint32_t mask, int *out, int max) {
    if (!s->id || !s->n) return 0;
    spatial_build(s);
    if (!(r >= 0)) r = 0;
    float reach = r + s->max_r;
    int cx0 = spatial_cx(s, x - reach), cx1 = spatial_cx(s, x + reach), cz0 = spatial_cz(s, z - reach), cz1 = spatial_cz(s, z + reach), found = 0;
    uint32_t tests = 0;
    for (int cz = cz0; cz <= cz1; cz++) {
        int k1 = s->start[cz * s->gw + cx1 + 1];
        for (int k = s->start[cz * s->gw + cx0]; k < k1; k++) {
            if (!(s->smask[k] & mask)) continue;
            tests++;
            float dx = s->sx[k] - x, dz = s->sz[k] - z, t = r + s->sr[k];
            if (dx * dx + dz * dz <= t * t) s->scratch[found++] = s->sidx[k];
        }
    }
    s->tests[0] += tests;
    return spatial_emit(s, found, out, max);
}
int arc_spatial_query_rect(const arc_spatial *s, float x0, float z0, float x1, float z1, uint32_t mask, int *out, int max) {
    if (!s->id || !s->n) return 0;
    spatial_build(s);
    if (x1 < x0) { float t = x0; x0 = x1; x1 = t; }
    if (z1 < z0) { float t = z0; z0 = z1; z1 = t; }
    int cx0 = spatial_cx(s, x0 - s->max_r), cx1 = spatial_cx(s, x1 + s->max_r), cz0 = spatial_cz(s, z0 - s->max_r), cz1 = spatial_cz(s, z1 + s->max_r), found = 0;
    uint32_t tests = 0;
    for (int cz = cz0; cz <= cz1; cz++) {
        int k1 = s->start[cz * s->gw + cx1 + 1];
        for (int k = s->start[cz * s->gw + cx0]; k < k1; k++) {
            if (!(s->smask[k] & mask)) continue;
            tests++;
            float ix = s->sx[k], iz = s->sz[k];
            float px = ix < x0 ? x0 : ix > x1 ? x1 : ix, pz = iz < z0 ? z0 : iz > z1 ? z1 : iz;
            float dx = ix - px, dz = iz - pz;
            if (dx * dx + dz * dz <= s->sr[k] * s->sr[k]) s->scratch[found++] = s->sidx[k];
        }
    }
    s->tests[0] += tests;
    return spatial_emit(s, found, out, max);
}
int arc_spatial_nearest(const arc_spatial *s, float x, float z, float r, uint32_t mask, bool (*filter)(int id, void *user), void *user) {
    if (!s->id || !s->n) return -1;
    spatial_build(s);
    if (!(r >= 0)) r = 0;
    float reach = r + s->max_r;
    int cx0 = spatial_cx(s, x - reach), cx1 = spatial_cx(s, x + reach), cz0 = spatial_cz(s, z - reach), cz1 = spatial_cz(s, z + reach);
    int best = -1; float bd = 0;
    uint32_t tests = 0;
    for (int cz = cz0; cz <= cz1; cz++) {
        int k1 = s->start[cz * s->gw + cx1 + 1];
        for (int k = s->start[cz * s->gw + cx0]; k < k1; k++) {
            if (!(s->smask[k] & mask)) continue;
            tests++;
            float dx = s->sx[k] - x, dz = s->sz[k] - z, d = arc_sqrtf(dx * dx + dz * dz) - s->sr[k];
            if (d > r) continue;
            int i = s->sidx[k];
            if (best >= 0 && (d > bd || (d == bd && !spatial_less(s, i, best)))) continue;
            if (filter && !filter(s->id[i], user)) continue;
            best = i; bd = d;
        }
    }
    s->tests[0] += tests;
    return best >= 0 ? s->id[best] : -1;
}

/* sort ints by key[v] (all keys distinct), merge sort through tmp */
static void spatial_sort_by(int *v, int n, const int *key, int *tmp) {
    if (n < 24) {
        for (int i = 1; i < n; i++) { int t = v[i], k = i - 1; while (k >= 0 && key[v[k]] > key[t]) { v[k + 1] = v[k]; k--; } v[k + 1] = t; }
        return;
    }
    for (int w = 1; w < n; w *= 2) {
        for (int lo = 0; lo < n; lo += 2 * w) {
            int mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, a = lo, b = mid, o = lo;
            while (a < mid && b < hi) tmp[o++] = key[v[b]] < key[v[a]] ? v[b++] : v[a++];
            while (a < mid) tmp[o++] = v[a++];
            while (b < hi) tmp[o++] = v[b++];
        }
        memcpy(v, tmp, sizeof(int) * (size_t)n);
    }
}
int arc_spatial_pairs(const arc_spatial *s, uint32_t mask, int (*out)[2], int max) {
    if (!s->id || !s->n) return 0;
    spatial_build(s);
    /* items in (id, index) order; each one's partners later in that order, sorted by that order: the pairs come out
       sorted by (a, b). Scratch: [0] the order, [1] sorting room, [2] each item's rank, [3] partners */
    int *order = s->scratch, *tmp = s->scratch + s->max, *rank = s->scratch + 2 * s->max, *part = s->scratch + 3 * s->max, n = 0;
    for (int i = 0; i < s->n; i++) if (s->mask[i] & mask) order[n++] = i;
    spatial_sort(s, order, n, tmp);
    for (int i = 0; i < s->n; i++) rank[i] = -1;
    for (int k = 0; k < n; k++) rank[order[k]] = k;
    int total = 0;
    uint32_t tests = 0;
    for (int k = 0; k < n; k++) {
        int i = order[k], np = 0;
        float xi = s->x[i], zi = s->z[i], ri = s->r[i], reach = ri + s->max_r;
        int cx0 = spatial_cx(s, xi - reach), cx1 = spatial_cx(s, xi + reach), cz0 = spatial_cz(s, zi - reach), cz1 = spatial_cz(s, zi + reach);
        for (int cz = cz0; cz <= cz1; cz++) {
            int q1 = s->start[cz * s->gw + cx1 + 1];
            for (int q = s->start[cz * s->gw + cx0]; q < q1; q++) {
                int j = s->sidx[q];
                if (rank[j] <= k) continue;   /* (not in the mask, earlier in the order, or itself) */
                tests++;
                float dx = s->sx[q] - xi, dz = s->sz[q] - zi, t = ri + s->sr[q];
                if (dx * dx + dz * dz < t * t) part[np++] = j;
            }
        }
        spatial_sort_by(part, np, rank, tmp);
        for (int q = 0; q < np; q++, total++) if (total < max) { out[total][0] = s->id[i]; out[total][1] = s->id[part[q]]; }
    }
    s->tests[0] += tests;
    return total;
}

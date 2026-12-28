/* ARC 0.10.81 self-test: cut-outs. The picture against the mesh (size, colour, light from either side, its shadow), step by step from one to the other and
   round about, nothing left behind, and what is refused. Included by test_core.c. */
static uint8_t *t81_shot(arc_mesh m, arc_v3 eye, float ly, float sun, int force, int *w, int *h) {
    arc_set_lod_force(force); arc__gfx_begin(); arc_camera c = { eye, { 0, ly, 0 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 500 }; arc_set_camera(&c); arc_set_light(arc_v3_make(sun, 0.6f, -0.4f), 0xFFFFFF, 0x606060); arc_set_shadows(arc_v3_make(0, 0, 0), 25, 1024);
    static arc_mesh ground; if (!ground.id) ground = arc_mesh_cube(0x3050C0); arc_draw_mesh(ground, arc_m4_trs_y(arc_v3_make(0, -0.5f, 0), 0, arc_v3_make(200, 1, 200)), 0xFFFFFF); if (m.id) arc_draw_mesh(m, arc_m4_trs_y(arc_v3_make(0, 0, 0), 0.4f, arc_v3_make(1, 1, 1)), 0xFFFFFF);
    arc__gfx_end(true); return arc__gfx_read_frame(w, h);
}
static void v1081_tick(int f) {
    if (f != 18) return;
    arc_post none; memset(&none, 0, sizeof none); arc_set_post(&none); arc_set_fog(0, 0, 0); arc_set_wind(0, 0); arc_set_wet_snow(0, 0); int W, H, W2, H2;
    /* a tree and its picture: as big, as bright, lit from the side the sun is on, the same shadow on the ground */
    arc_mesh tree = arc_plant_make(&(arc_plant_desc){ .kind = ARC_PLANT_BROADLEAF, .seed = 2 });
    for (int v = 0; v < 4; v++) {
        float a = (float)v * 1.7f, s = v & 1 ? 0.8f : -0.8f; arc_v3 eye = arc_v3_make(sinf(a) * 24, v > 1 ? 13.0f : 4.0f, -cosf(a) * 24); uint8_t *g = t81_shot((arc_mesh){ 0 }, eye, 4, s, 0, &W, &H), *p = t81_shot(tree, eye, 4, s, 0, &W, &H), *q = t81_shot(tree, eye, 4, s, 3, &W2, &H2); CHECK(p && q && g && W == W2 && H == H2); if (!p || !q || !g) { free(p); free(q); free(g); continue; }
        int np = 0, nq = 0, both = 0, dark = 0, shade = 0; double lp[2] = { 0, 0 }, lq[2] = { 0, 0 }; int cp[2] = { 0, 0 }, cq[2] = { 0, 0 };
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const uint8_t *P = p + (y * W + x) * 4, *Q = q + (y * W + x) * 4, *E = g + (y * W + x) * 4; bool tp = memcmp(P, E, 3) != 0 && P[2] < P[1] + 12, tq = memcmp(Q, E, 3) != 0 && Q[2] < Q[1] + 12; int sd = x >= W / 2; np += tp; nq += tq; both += tp && tq; if (tp) { lp[sd] += P[1]; cp[sd]++; } if (tq) { lq[sd] += Q[1]; cq[sd]++; } if (!tp && !tq) { int G = E[2]; bool a1 = P[2] + 20 < G, b1 = Q[2] + 20 < G; dark += a1 || b1; shade += a1 && b1; } }
        CHECK(np > 500 && abs(np - nq) * 8 < np && both * 100 > np * 75); CHECK(dark > 100 && shade * 100 > dark * 80);   /* (a simpler level casts it) */
        for (int k = 0; k < 2; k++) { double x = lp[k] / arc_maxi(cp[k], 1), y = lq[k] / arc_maxi(cq[k], 1); CHECK(fabs(x - y) < x * 0.12); } free(p); free(q); free(g);
    }
    /* walking away and round it (leaves only: the horizon moves by whole rows): no frame changes more than an eighth of the tree */
    int worst = 0; uint8_t *was = NULL;
    for (int i = 0; i < 160; i++) { float d = 22 + (i < 80 ? (float)i * 0.5f : 40.0f), a = i < 80 ? 0 : (float)(i - 80) * 0.02f; uint8_t *p = t81_shot(tree, arc_v3_make(sinf(a) * d, 5, -cosf(a) * d), 4, 0.5f, -1, &W, &H); if (was && p) { int c = 0, own = 0; for (int k = 0; k < W * H; k++) { bool l1 = p[k * 4 + 2] < p[k * 4 + 1] + 12 && p[k * 4 + 1] > 24, l0 = was[k * 4 + 2] < was[k * 4 + 1] + 12 && was[k * 4 + 1] > 24; own += l1; c += (l0 || l1) && abs(p[k * 4] - was[k * 4]) + abs(p[k * 4 + 1] - was[k * 4 + 1]) + abs(p[k * 4 + 2] - was[k * 4 + 2]) > 90; } int pc = c * 100 / arc_maxi(own, 1); worst = arc_maxi(worst, pc); } free(was); was = p; }
    free(was); CHECK(worst <= 13);
    arc_plant_destroy(tree);
    /* any mesh: a house; what is refused; nothing left behind */
    arc_mesh box = arc_mesh_cube(0xC07030); CHECK(arc_mesh_set_cutout(box, 32)); uint8_t *p = t81_shot(box, arc_v3_make(2, 1.5f, -4), 0.5f, 0.5f, 3, &W, &H); int seen = 0; if (p) for (int k = 0; k < W * H; k++) seen += p[k * 4] > p[k * 4 + 2]; free(p); CHECK(seen > 500);
    arc_mesh probe = arc_mesh_cube(0); uint32_t top = probe.id; arc_mesh_destroy(probe); for (int i = 0; i < 40; i++) CHECK(arc_mesh_set_cutout(box, 16)); probe = arc_mesh_cube(0); CHECK(probe.id == top); arc_mesh_destroy(probe);
    CHECK(arc_mesh_set_cutout(box, -1) && !arc_mesh_set_cutout((arc_mesh){ 0 }, 64)); arc_mesh_destroy(box);
    arc_set_lod_force(-1); arc_set_shadows(arc_v3_make(0, 0, 0), 0, 256); arc_set_wind(0, 2.5f);
}

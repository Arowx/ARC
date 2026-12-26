/* ARC 0.10.62 self-test: convex hulls (src/arc_hull.c). Included by test_core.c; v1062_init() runs in init. Uses
   test_v094_phys.c's helpers. tests/det_scenarios.h has the same-on-every-machine check. */
static arc_hull v1062_box(float x, float y, float z) { arc_v3 p[8]; for (int i = 0; i < 8; i++) p[i] = arc_v3_make(i & 1 ? x : -x, i & 2 ? y : -y, i & 4 ? z : -z); return arc_hull_create(p, 8); }
static uint32_t v1062_seed = 5; static float v1062_r(float a, float b) { v1062_seed = v1062_seed * 1664525u + 1013904223u; return a + (b - a) * (float)(v1062_seed >> 8) / 16777216.0f; }
static arc_hull v1062_rock(float size, int n) {
    arc_v3 p[64]; for (int i = 0; i < n; i++) p[i] = arc_v3_scale(arc_v3_norm(arc_v3_make(v1062_r(-1, 1), v1062_r(-1, 1), v1062_r(-1, 1))), size * v1062_r(0.8f, 1)); return arc_hull_create(p, n);
}
static void v1062_floor(arc_physics w, int n, float c, bool bumpy) {   /* tiles whose corners differ in the last digits, as separate meshes' do */
    for (int z = -n; z < n; z++) for (int x = -n; x < n; x++) {
        float X = (float)x * c, Z = (float)z * c; arc_v3 q[4]; for (int i = 0; i < 4; i++) { float a = X + (i & 1 ? c : 0), b = Z + (i & 2 ? c : 0); q[i] = arc_v3_make(a, bumpy ? 0.4f * arc_sinf(a * 0.5f) * arc_cosf(b * 0.4f) : 0, b); }
        arc_v3 v[6] = { q[0], q[2], q[1], q[1], q[2], q[3] }; arc_physics_add_triangles(w, v, 6);
    }
}
static void v1062_shapes(void) {
    arc_v3 p[64]; arc_hull b = v1062_box(0.5f, 0.3f, 0.7f); CHECK(b.id && arc_hull_points(b, p, 64) == 8 && fabsf(arc_hull_volume(b) - 0.84f) < 1e-3f && arc_v3_len(arc_hull_center(b)) < 1e-4f);
    /* a wedge, off its origin: thick end at x = 10; centre of mass a third along; its mesh has its volume's faces */
    arc_v3 wd[6] = { { 10, 0, 0 }, { 11, 0, 0 }, { 10, 0, 1 }, { 11, 0, 1 }, { 10, 0.6f, 0 }, { 10, 0.6f, 1 } }; arc_hull w = arc_hull_create(wd, 6); arc_v3 c = arc_hull_center(w);
    CHECK(fabsf(arc_hull_volume(w) - 0.3f) < 1e-3f && fabsf(c.x - 10.3333f) < 1e-3f && fabsf(c.y - 0.2f) < 1e-3f && fabsf(c.z - 0.5f) < 1e-3f);
    arc_mesh m = arc_hull_mesh(w, 0xFFFFFF); arc_v3 lo, hi; arc_mesh_bounds(m, &lo, &hi); CHECK(arc_mesh_triangles(m) == 8 && fabsf(lo.x - 10) < 1e-3f && fabsf(hi.x - 11) < 1e-3f && fabsf(hi.y - 0.6f) < 1e-3f);
    arc_hull again = arc_hull_from_mesh(m, arc_v3_make(2, 1, 1)); CHECK(fabsf(arc_hull_volume(again) - 0.6f) < 2e-3f && arc_hull_points(again, NULL, 0) == 6); arc_mesh_destroy(m);
    /* a detailed mesh: simplified, still nearly the same size; a mesh with parts counts them all */
    arc_mesh ball = arc_mesh_sphere(0xFFFFFF, 24), bigger = arc_mesh_cube(0xFFFFFF); arc_hull s = arc_hull_from_mesh(ball, arc_v3_make(0, 0, 0)); CHECK(arc_hull_points(s, NULL, 0) <= ARC_HULL_MAX_POINTS && arc_hull_volume(s) > 0.40f && arc_hull_volume(s) < 0.5237f);
    arc_mesh_add_part(ball, bigger); arc_hull s2 = arc_hull_from_mesh(ball, arc_v3_make(1, 1, 1)); CHECK(fabsf(arc_hull_volume(s2) - 1) < 0.01f); arc_mesh_destroy(ball);
    /* points inside, doubled and on faces change nothing; flat, tiny and bad input is refused */
    for (int i = 0; i < 64; i++) p[i] = arc_v3_make((float)(i & 3) / 3, (float)(i >> 2 & 3) / 3, (float)(i >> 4) / 3); arc_hull g = arc_hull_create(p, 64); CHECK(arc_hull_points(g, NULL, 0) == 8 && fabsf(arc_hull_volume(g) - 1) < 1e-3f);
    for (int i = 0; i < 64; i++) p[i].y = 0; CHECK(!arc_hull_create(p, 64).id && !arc_hull_create(p, 3).id && !arc_hull_create(NULL, 9).id); for (int i = 0; i < 64; i++) p[i] = arc_v3_make(1, 1, 1); CHECK(!arc_hull_create(p, 64).id); CHECK(!arc_hull_from_mesh((arc_mesh){ 0 }, arc_v3_make(1, 1, 1)).id);
    arc_physics ph = v094_ground(); CHECK(!arc_physics_add(ph, &(arc_body_desc){ .shape = ARC_SHAPE_HULL }));
    /* a body stands where its model does, whatever the centre of mass; destroying the hull leaves it be */
    arc_quat q = arc_quat_axis_angle(arc_v3_make(0, 1, 0), 0.7f); int b1 = arc_physics_add(ph, &(arc_body_desc){ .type = ARC_BODY_KINEMATIC, .shape = ARC_SHAPE_HULL, .hull = w, .pos = { 1, 2, 3 }, .rot = q });
    arc_m4 want = arc_m4_mul(arc_m4_translate(arc_v3_make(1, 2, 3)), arc_m4_from_quat(q)), got = arc_physics_matrix(ph, b1); float off = 0; for (int i = 0; i < 16; i++) off = fmaxf(off, fabsf(want.m[i] - got.m[i])); CHECK(off < 1e-4f);
    CHECK(arc_v3_dist(arc_physics_pos(ph, b1), arc_v3_make(1, 2, 3)) < 1e-4f && arc_v3_dist(arc_physics_center(ph, b1), arc_m4_mul_point(want, c)) < 1e-4f);
    arc_physics_set_pos(ph, b1, arc_v3_make(4, 5, 6), (arc_quat){ 0, 0, 0, 0 }); CHECK(arc_v3_dist(arc_physics_pos(ph, b1), arc_v3_make(4, 5, 6)) < 1e-4f && fabsf(arc_physics_rot(ph, b1).y - q.y) < 1e-4f);
    arc_physics_move_kinematic(ph, b1, arc_v3_make(4, 6, 6), (arc_quat){ 0, 0, 0, 1 }); arc_physics_step(ph, V094_DT); CHECK(arc_v3_dist(arc_physics_pos(ph, b1), arc_v3_make(4, 6, 6)) < 1e-4f && fabsf(arc_physics_rot(ph, b1).w) > 0.9999f);
    arc_hull_destroy(w); CHECK(arc_hull_volume(w) == 0 && !arc_physics_add(ph, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = w })); arc_hull n1 = v1062_box(1, 1, 1); CHECK(n1.id != w.id);
    arc_physics_hit h; CHECK(arc_physics_raycast(ph, arc_v3_make(14.5f, 20, 6.5f), arc_v3_make(0, -1, 0), 30, 0, &h) && h.body == b1 && fabsf(h.point.y - 6.3f) < 1e-3f && h.normal.x > 0.4f && h.normal.y > 0.8f);
    CHECK(arc_physics_raycast(ph, arc_v3_make(15.5f, 20, 6.5f), arc_v3_make(0, -1, 0), 30, 0, &h) && h.body == 0);
    int who[4]; CHECK(arc_physics_overlap_sphere(ph, arc_v3_make(14.2f, 6.9f, 6.5f), 0.4f, 0, who, 4) == 1 && who[0] == b1 && arc_physics_overlap_sphere(ph, arc_v3_make(14.8f, 6.9f, 6.5f), 0.4f, 0, who, 4) == 0);
    arc_physics_remove(ph, b1); arc_hull n2 = v1062_box(1, 1, 1); CHECK(n2.id == w.id);   /* the slot is free now */
    arc_physics_destroy(ph); arc_hull all[] = { b, again, s, s2, g, n1, n2 }; for (int i = 0; i < 7; i++) arc_hull_destroy(all[i]);
}
static void v1062_motion(void) {
    /* a crate made as a hull does what the box shape does: falls, slides, stacks */
    arc_hull h = v1062_box(0.5f, 0.5f, 0.5f), flat = v1062_box(0.3f, 0.2f, 0.4f); arc_physics w = v094_ground(); int b[6];
    for (int i = 0; i < 6; i++) b[i] = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = h, .pos = { 0, 0.5f + (float)i, 0 }, .mass = 10 });
    v094_run(w, 8); arc_v3 t = arc_physics_pos(w, b[5]); CHECK(fabsf(t.x) < 0.05f && fabsf(t.z) < 0.05f && fabsf(t.y - 5.5f) < 0.05f && arc_physics_sleeping(w, b[0]) && arc_physics_sleeping(w, b[5])); arc_physics_destroy(w);
    float end[3];   /* over a floor of triangles as over a plane: no catching on the seams */
    for (int k = 0; k < 3; k++) {
        w = k == 1 ? arc_physics_create(NULL) : v094_ground(); if (k == 1) v1062_floor(w, 20, 0.37f, false); float hop = 0;
        int s = arc_physics_add(w, &(arc_body_desc){ .shape = k == 2 ? ARC_SHAPE_BOX : ARC_SHAPE_HULL, .size = { 0.3f, 0.2f, 0.4f }, .hull = flat, .pos = { -6, 0.21f, 0.05f }, .vel = { 7, 0, 0.9f }, .rot = arc_quat_axis_angle(arc_v3_make(0, 1, 0), 0.3f), .friction = 0.3f });
        for (int i = 0; i < 300; i++) { arc_physics_step(w, V094_DT); hop = fmaxf(hop, fabsf(arc_physics_pos(w, s).y - 0.2f)); }
        end[k] = arc_physics_pos(w, s).x; CHECK(hop < 0.02f && arc_physics_sleeping(w, s)); arc_physics_destroy(w);
    }
    CHECK(fabsf(end[0] - end[1]) < 0.02f && fabsf(end[0] - end[2]) < 0.02f && end[0] > -3);
    /* mesh stairs: beside an edge it stays; pushed over it goes down them and rests flat on a step or the ground */
    w = v094_ground(); for (int i = 0; i < 6; i++) { float x = (float)i * 0.8f, y = 3 - (float)i * 0.5f; arc_v3 v[12] = { { x, y, -2 }, { x, y, 2 }, { x + 0.8f, y, -2 }, { x + 0.8f, y, -2 }, { x, y, 2 }, { x + 0.8f, y, 2 }, { x + 0.8f, y, -2 }, { x + 0.8f, y, 2 }, { x + 0.8f, y - 0.5f, -2 }, { x + 0.8f, y - 0.5f, -2 }, { x + 0.8f, y, 2 }, { x + 0.8f, y - 0.5f, 2 } }; arc_physics_add_triangles(w, v, 12); }
    arc_hull little = v1062_box(0.25f, 0.25f, 0.25f); int e = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = little, .pos = { 0.62f, 3.26f, -1 } }), g = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = little, .pos = { 0.3f, 3.3f, 1 }, .vel = { 2, 0, 0 }, .friction = 0.1f });
    v094_run(w, 6); arc_v3 pe = arc_physics_pos(w, e), pg = arc_physics_pos(w, g); float step = (pg.y - 0.25f) * 2; CHECK(fabsf(pe.x - 0.62f) < 0.01f && fabsf(pe.y - 3.25f) < 0.01f && pg.x > 0.9f && fabsf(step - floorf(step + 0.5f)) < 0.03f && arc_physics_sleeping(w, g)); arc_physics_destroy(w);
    /* a static ramp made as a hull: a ball rolls off, a gripping box stays; every pair of shapes rests on it */
    arc_v3 rp[6] = { { 0, 0, 0 }, { 4, 0, 0 }, { 0, 0, 2 }, { 4, 0, 2 }, { 0, 2, 0 }, { 0, 2, 2 } }; arc_hull ramp = arc_hull_create(rp, 6); w = v094_ground(); arc_physics_add(w, &(arc_body_desc){ .type = ARC_BODY_STATIC, .shape = ARC_SHAPE_HULL, .hull = ramp, .friction = 1 });
    int ball = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_SPHERE, .size = { 0.2f }, .pos = { 0.5f, 2.2f, 1 } }), grip = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_BOX, .size = { 0.2f, 0.2f, 0.2f }, .pos = { 1.5f, 1.6f, 0.4f }, .friction = 1 });
    int cap = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_CAPSULE, .size = { 0.15f, 0.3f }, .pos = { 1.5f, 1.7f, 1.6f }, .rot = arc_quat_axis_angle(arc_v3_make(0, 0, 1), 1.107f), .friction = 1 });
    v094_run(w, 5); CHECK(arc_physics_pos(w, ball).x > 5 && fabsf(arc_physics_pos(w, ball).y - 0.2f) < 0.02f && fabsf(arc_physics_pos(w, grip).x - 1.6f) < 0.15f && arc_physics_sleeping(w, grip));
    CHECK(arc_physics_pos(w, cap).x < 2 && fabsf((2 - arc_physics_pos(w, cap).x * 0.5f - arc_physics_pos(w, cap).y) * 0.8944f + 0.15f) < 0.02f); arc_physics_destroy(w);
    /* thick end first: a wedge balanced on its middle tips toward its centre of mass */
    w = v094_ground(); arc_physics_add(w, &(arc_body_desc){ .type = ARC_BODY_STATIC, .shape = ARC_SHAPE_BOX, .size = { 0.2f, 0.5f, 1 }, .pos = { 2, 0.5f, 1 } }); int tip = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = ramp, .pos = { 0, 1.01f, 0 } }); v094_run(w, 0.6f);
    CHECK(arc_physics_ang_vel(w, tip).z > 0.5f); arc_physics_destroy(w);
    /* a pit of rocks, crates, balls and capsules on bumpy triangles: it settles, all of it above ground and barely overlapping, saves and replays the same */
    arc_hull rock[6]; for (int i = 0; i < 6; i++) rock[i] = v1062_rock(0.35f, 9 + i * 5);
    w = arc_physics_create(NULL); v1062_floor(w, 8, 0.6f, true); for (int s = 0; s < 4; s++) arc_physics_add_plane(w, arc_v3_make(s == 0 ? 1.0f : s == 1 ? -1.0f : 0, 0, s == 2 ? 1.0f : s == 3 ? -1.0f : 0), -2);
    int r[80]; for (int i = 0; i < 80; i++) r[i] = arc_physics_add(w, &(arc_body_desc){ .shape = i % 5 ? ARC_SHAPE_HULL : i % 3, .size = { 0.22f, 0.22f, 0.22f }, .hull = rock[i % 6], .pos = { v1062_r(-1.3f, 1.3f), 1.5f + (float)i * 0.13f, v1062_r(-1.3f, 1.3f) } });
    v094_run(w, 2); size_t n = arc_physics_save(w, NULL, 0), n2; uint8_t *mid = (uint8_t *)malloc(n), *e1, *e2; arc_physics_save(w, mid, n); v094_run(w, 10); n2 = arc_physics_save(w, NULL, 0); e1 = (uint8_t *)malloc(n2); e2 = (uint8_t *)malloc(n2); arc_physics_save(w, e1, n2);
    int asleep = 0, under = 0; for (int i = 0; i < 80; i++) { arc_v3 q = arc_physics_pos(w, r[i]); asleep += arc_physics_sleeping(w, r[i]); under += q.y < 0.4f * arc_sinf(q.x * 0.5f) * arc_cosf(q.z * 0.4f) + 0.05f || fabsf(q.x) > 2 || fabsf(q.z) > 2; }
    if (asleep < 78 || under) printf("ARC note hull pit: %d of 80 asleep, %d under the ground\n", asleep, under);
    CHECK(asleep >= 78 && under == 0 && arc_physics_load(w, mid, n)); v094_run(w, 10); CHECK(arc_physics_save(w, NULL, 0) == n2); arc_physics_save(w, e2, n2); CHECK(!memcmp(e1, e2, n2)); free(mid); free(e1); free(e2); arc_physics_destroy(w);
    int fell = 0; for (int i = 0; i < 100; i++) { w = arc_physics_create(NULL); v1062_floor(w, 5, 0.5f, false); int f = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = rock[i % 6], .pos = { 0, 3, 0 }, .vel = { v1062_r(-8, 8), -30, 0 }, .ang_vel = { v1062_r(-15, 15), v1062_r(-15, 15), 0 }, .linear_damping = 2 }); v094_run(w, 0.5f); fell += arc_physics_pos(w, f).y < 0; arc_physics_destroy(w); }
    CHECK(fell == 0);   /* 108 km/h at a floor with no thickness */
    for (int i = 0; i < 6; i++) arc_hull_destroy(rock[i]); arc_hull_destroy(h); arc_hull_destroy(flat); arc_hull_destroy(little); arc_hull_destroy(ramp);
}
static void v1062_init(void) { v1062_shapes(); v1062_motion(); }

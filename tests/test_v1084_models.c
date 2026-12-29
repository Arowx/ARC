/* ARC 0.10.84 self-test: anybody's animal model. ARC finds its legs, neck, head and tail from the shape; the same for a bird's wings; what it cannot use it refuses; nothing left
   behind. The models here are ARC's own bodies with their marks taken off. Included by test_core.c. */
static void v1084_tick(int f) {
    if (f != 18) return;
    arc_mesh probe = arc_mesh_cube(0); uint32_t top = probe.id; arc_mesh_destroy(probe);
    for (int k = 0; k < ARC_ANIMAL_COUNT; k++) {
        arc_mesh m = arc_animal_make((arc_animal_kind)k, 1); int n = arc_mesh_vertex_count(m), legs = 0, neck = 0, tail = 0, wrong = 0; arc_vertex *v = (arc_vertex *)malloc(sizeof(arc_vertex) * (size_t)n), *was = (arc_vertex *)malloc(sizeof(arc_vertex) * (size_t)n);
        memcpy(was, arc__meshes[m.id].v, sizeof(arc_vertex) * (size_t)n); memcpy(v, was, sizeof(arc_vertex) * (size_t)n); for (int i = 0; i < n; i++) v[i].u = v[i].v = 0; arc_mesh_update(m, v, n);
        CHECK(arc_animal_model((arc_animal_kind)k, 1, m, (arc_mesh){ 0 })); const arc_vertex *q = arc__meshes[m.id].v;
        for (int i = 0; i < n; i++) {
            bool leg = q[i].u > 0.55f && q[i].u < 1.5f, nk = q[i].u > 1.5f && q[i].u < 2.5f; legs += leg; neck += nk; tail += q[i].u > 2.5f; wrong += leg && was[i].u > 1.5f && was[i].u < 2.5f && was[i].v > 0.95f;   /* a head is never a leg */
            if (k <= ARC_ANIMAL_RABBIT && was[i].py < 0.03f) wrong += !leg || fabsf(q[i].v - was[i].v) > 0.02f;   /* every foot is a leg's, in its place in the step */
            if (k <= ARC_ANIMAL_RABBIT && was[i].u == 2 && was[i].v == 1) wrong += !nk || q[i].v < 0.5f;             /* and the head goes with the neck */
        }
        if (k <= ARC_ANIMAL_RABBIT) CHECK(legs > 100 && neck > 60 && wrong * 100 < n * 3); else if (k < ARC_ANIMAL_FISH) CHECK(legs > 20 && neck == 0); else CHECK(legs == 0);
        CHECK(arc_animal_model((arc_animal_kind)k, 1, (arc_mesh){ 0 }, (arc_mesh){ 0 })); arc_mesh_destroy(m); free(v); free(was); (void)tail;
    }
    arc_mesh box = arc_mesh_cube(0xFFFFFF); CHECK(!arc_animal_model(ARC_ANIMAL_COW, 0, box, (arc_mesh){ 0 }) && !arc_animal_model(ARC_ANIMAL_COW, 3, box, (arc_mesh){ 0 }) && !arc_animal_model(ARC_ANIMAL_COUNT, 0, box, (arc_mesh){ 0 })); arc_mesh_destroy(box);
    {   /* 0.10.95: a far version that lost its legs and body is not used, a whole one is (used: ARC has marked its legs in the uv) */
        arc_mesh m = arc_animal_make(ARC_ANIMAL_WOLF, 1); int n = arc__meshes[m.id].vcount, ni = arc__meshes[m.id].icount, marks[2] = { 0, 0 }; arc_vertex *v = (arc_vertex *)malloc(sizeof(arc_vertex) * (size_t)n); memcpy(v, arc__meshes[m.id].v, sizeof(arc_vertex) * (size_t)n);
        for (int i = 0; i < n; i++) v[i].u = v[i].v = 0;
        for (int whole = 0; whole < 2; whole++) { arc_mesh f_ = arc_mesh_create(v, n, arc__meshes[m.id].idx, whole ? ni : ni / 6 * 3); CHECK(arc_animal_model(ARC_ANIMAL_WOLF, 1, m, f_)); for (int i = 0; i < n; i++) marks[whole] += arc__meshes[f_.id].v[i].u > 0; arc_animal_model(ARC_ANIMAL_WOLF, 1, (arc_mesh){ 0 }, (arc_mesh){ 0 }); arc_mesh_destroy(f_); }
        CHECK(marks[0] == 0 && marks[1] > 100); arc_mesh_destroy(m); free(v);
    }
    CHECK(arc_animal_models("no/such/folder") == 0); probe = arc_mesh_cube(0); CHECK(probe.id == top); arc_mesh_destroy(probe);
}

/* ARC 0.10.83 self-test: animals. Their meshes (feet on the ground, sizes, light enough), the herds living on their land (dry, on their feet, out of trees), fright and calm,
   shots, save and load, nothing left behind. Included by test_core.c. */
static void v1083_tick(int f) {
    if (f != 18) return;
    arc_mesh probe = arc_mesh_cube(0); uint32_t top = probe.id; arc_mesh_destroy(probe);
    for (int k = 0; k < ARC_ANIMAL_COUNT; k++) { arc_mesh m = arc_animal_make((arc_animal_kind)k, (uint32_t)k); CHECK(m.id && arc_mesh_triangles(m) > 100 && arc_mesh_triangles(m) < 2500); if (k < ARC_ANIMAL_GULL) CHECK(fabsf(arc__meshes[m.id].lo.y) < 0.03f && arc__meshes[m.id].hi.y > 0.15f && arc__meshes[m.id].hi.y < 2.6f); arc_mesh_destroy(m); }
    CHECK(arc_animal_make(ARC_ANIMAL_COUNT, 0).id == 0); CHECK(arc_animal_pose(1.5f, 1, 0) == 0x80FF00u && arc_animal_pose(-0.25f, 0, 2) == 0xC000FFu);
    arc_terrain t = arc_land_create(&(arc_land_desc){ .kind = ARC_LAND_BASIN, .seed = 3, .size = 300, .samples = 129 }); arc_river rv = arc_river_create(t, NULL); arc_flora wood = arc_flora_create(t, &(arc_flora_desc){ .kind = ARC_FLORA_WOODLAND, .seed = 3, .water = true });
    arc_fauna_desc d = { .terrain = t, .flora = wood, .rivers = rv, .water = true, .seed = 5, .group = { { .kind = ARC_ANIMAL_DEER }, { .kind = ARC_ANIMAL_SHEEP, .count = 20 }, { .kind = ARC_ANIMAL_CROW }, { .kind = ARC_ANIMAL_DUCK }, { .kind = ARC_ANIMAL_FISH }, { .kind = ARC_ANIMAL_WOLF, .count = 2 } }, .group_count = 6 };
    probe = arc_mesh_cube(0); uint32_t land = probe.id; arc_mesh_destroy(probe); arc_fauna a = arc_fauna_create(&d), b = arc_fauna_create(&d); int n = arc_fauna_count(a); CHECK(n == 8 + 20 + 10 + 7 + 26 + 2 && arc_fauna_count(b) == n);
    int wet = 0, tree = 0, fish = 0, same = 0; arc_animal q, w; static arc_v3 first[128]; float far_ = 0; for (int i = 0; i < n; i++) { arc_fauna_animal(a, i, &q); first[i] = q.pos; }
    for (int k = 0; k < 1200; k++) {
        arc_fauna_tick(a, NULL); arc_fauna_tick(b, NULL);
        if (k % 50 == 0) for (int i = 0; i < n; i++) { arc_fauna_animal(a, i, &q); float g = arc_terrain_height(t, q.pos.x, q.pos.z); if (q.kind < ARC_ANIMAL_GULL) { wet += g < 0 || arc_river_at(rv, q.pos.x, q.pos.z, NULL) || fabsf(q.pos.y - g) > 0.01f; for (int e = 0; e < arc_flora_tree_count(wood); e++) { arc_flora_trunk T = arc_flora_tree(wood, e); float x = T.pos.x - q.pos.x, z = T.pos.z - q.pos.z; tree += x * x + z * z < T.radius * T.radius; } } else if (q.kind == ARC_ANIMAL_FISH) fish += q.pos.y < g || q.pos.y > -0.1f; }
    }
    for (int i = 0; i < n; i++) { arc_fauna_animal(a, i, &q); arc_fauna_animal(b, i, &w); same += !memcmp(&q.pos, &w.pos, sizeof q.pos) && q.look == w.look; far_ = arc_maxf(far_, arc_v3_dist(q.pos, first[i])); }
    CHECK(wet == 0 && tree == 0 && fish == 0); CHECK(same == n); CHECK(far_ > 5);
    /* fright: they run, or fly; later all is calm */
    int s0 = 8; arc_fauna_animal(a, s0, &q); CHECK(q.kind == ARC_ANIMAL_SHEEP && !q.scared); arc_v3 me = arc_v3_make(q.pos.x + 3, q.pos.y, q.pos.z); float near_ = arc_v3_dist(me, q.pos); arc_fauna_scare(a, me, 0); arc_fauna_animal(a, 28, &w); arc_fauna_scare(a, w.pos, 6);
    size_t size = arc_fauna_save(a, NULL, 0); uint8_t *buf = (uint8_t *)malloc(size); CHECK(size > 100 && arc_fauna_save(a, buf, size) == size); int flew = 0, ran = 0;
    for (int k = 0; k < 120; k++) arc_fauna_tick(a, NULL);
    arc_fauna_animal(a, s0, &q); CHECK(arc_v3_dist(q.pos, me) > near_ + 3); for (int i = 0; i < n; i++) { arc_fauna_animal(a, i, &w); flew += w.kind == ARC_ANIMAL_CROW && w.flying; ran += w.kind == ARC_ANIMAL_SHEEP && arc_v3_len(w.vel) > 1.5f; } CHECK(flew >= 5 && ran >= 3);
    static arc_v3 then_[128]; for (int i = 0; i < n; i++) { arc_fauna_animal(a, i, &w); then_[i] = w.pos; } CHECK(arc_fauna_load(a, buf, size) && !arc_fauna_load(a, buf, size - 1)); for (int k = 0; k < 120; k++) arc_fauna_tick(a, NULL);
    same = 0; for (int i = 0; i < n; i++) { arc_fauna_animal(a, i, &w); same += !memcmp(&w.pos, &then_[i], sizeof w.pos); } CHECK(same == n); free(buf);
    for (int k = 0; k < 1500; k++) arc_fauna_tick(a, NULL);
    { int scared = 0; for (int i = 8; i < 28; i++) { arc_fauna_animal(a, i, &w); scared += w.scared; } CHECK(scared < 20); }
    /* a shot */
    arc_fauna_animal(a, 9, &q); arc_v3 from = arc_v3_make(q.pos.x, q.pos.y + 30, q.pos.z); float at = 0; int hit = arc_fauna_ray(a, from, arc_v3_make(0, -1, 0), 100, &at); CHECK(hit >= 0 && at > 20 && at < 31); if (hit >= 0) { arc_fauna_remove(a, hit); CHECK(!arc_fauna_animal(a, hit, &w) && arc_fauna_count(a) == n && arc_fauna_ray(a, from, arc_v3_make(0, -1, 0), 100, NULL) != hit); }
    arc_fauna_destroy(a); arc_fauna_destroy(b); probe = arc_mesh_cube(0); CHECK(probe.id == land); arc_mesh_destroy(probe); CHECK(arc_fauna_count(a) == 0 && !arc_fauna_animal(a, 0, NULL)); CHECK(arc_fauna_create(&(arc_fauna_desc){ .seed = 1 }).id == 0);
    arc_flora_destroy(wood); arc_river_destroy(rv); arc_terrain_destroy(t); probe = arc_mesh_cube(0); (void)top; arc_mesh_destroy(probe);
}

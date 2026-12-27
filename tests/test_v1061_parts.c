/* ARC 0.10.61 self-test: several materials in one model (parts). Included by test_core.c. toycar.arcm (and the meshopt
   form when its module is there) is made from tests/toycar.glb by mesh2arcm.py: tyre, chrome, seats, body paint, glass.
   The pictures: a car drawn in every way must be the same as its parts drawn one by one as meshes of their own. */
enum { P61_REF, P61_DRAW, P61_COPIES, P61_STYLED, P61_STATIC, P61_LOD, P61_REFSOLID, P61_RESIDENT, P61_REFPOSE, P61_POSED, P61_POSEDST, P61_WAYS };
static arc_mesh p61_car, p61_own[8], p61_pose, p61_later, p61_arm; static arc_texture p61_t[P61_WAYS]; static arc_static p61_st; static arc_instances p61_ib; static int p61_n;
static arc_mesh p61_copy(arc_mesh q) {   /* one part as an ordinary mesh */
    const arc__mesh_rec *r = &arc__meshes[q.id]; arc_mesh m = arc_mesh_create(r->v, r->vcount, r->idx, r->icount); arc_material mat;
    arc_mesh_set_texture(m, arc_mesh_texture(q)); if (arc_mesh_material(q, &mat)) arc_mesh_set_material(m, &mat);
    arc_mesh_set_opacity(m, arc_mesh_opacity(q)); return m;
}
static arc_mesh p61_tri(float x, uint32_t rgb) {
    arc_vertex v[3]; memset(v, 0, sizeof v); v[1].px = 1; v[2].py = 1; for (int i = 0; i < 3; i++) { v[i].px += x; v[i].color = arc_vcol(rgb); }
    return arc_mesh_create(v, 3, NULL, 0);
}
static void v1061_init(void) {
    size_t n = 0; uint8_t *d = arc_file_read("toycar.arcm", arc_frame(), &n); CHECK(d != NULL); if (!d) return;
    p61_car = arc_mesh_load("toycar.arcm"); p61_n = arc_mesh_part_count(p61_car);
    CHECK(p61_n == 5 && arc_mesh_part(p61_car, 0).id == p61_car.id && !arc_mesh_part(p61_car, 5).id && !arc_mesh_part(p61_car, -1).id);
    CHECK(arc_mesh_find_part(p61_car, "tyre") == 0 && arc_mesh_find_part(p61_car, "body paint") == 3 && arc_mesh_find_part(p61_car, "glass") == 4 && arc_mesh_find_part(p61_car, "body") == -1);
    CHECK(!strcmp(arc_mesh_name(p61_car), "toycar:tyre") && !strcmp(arc_mesh_name(arc_mesh_part(p61_car, 4)), "toycar:glass"));
    CHECK(feq(arc_mesh_opacity(p61_car), 1) && fabsf(arc_mesh_opacity(arc_mesh_part(p61_car, 4)) - 0.35f) < 0.002f && arc_mesh_triangles(p61_car) == 120 && arc_mesh_vertex_count(p61_car) == 96);
    arc_v3 lo, hi; arc_mesh_bounds(p61_car, &lo, &hi); CHECK(fabsf(lo.x + 1.1f) < 0.01f && fabsf(hi.x - 1.1f) < 0.01f && fabsf(hi.y - 1.2f) < 0.01f && fabsf(lo.y) < 0.01f);
    arc_material a, b; CHECK(arc_mesh_material(arc_mesh_part(p61_car, 1), &a) && arc_mesh_material(p61_car, &b) && a.metallic > 0.9f && b.metallic < 0.1f && a.roughness < 0.2f && b.roughness > 0.9f);
    CHECK(arc_mesh_texture(p61_car).id && arc_mesh_texture(arc_mesh_part(p61_car, 3)).id && arc_mesh_texture(p61_car).id != arc_mesh_texture(arc_mesh_part(p61_car, 3)).id && !arc_mesh_texture(arc_mesh_part(p61_car, 1)).id);
    /* rays: down through the glass roof (y 1.2), and beside it onto the paint (0.8); collision takes every triangle */
    arc_hit h; CHECK(arc_ray_mesh(p61_car, arc_m4_identity(), arc_v3_make(0.45f, 5, 0.3f), arc_v3_make(0, -1, 0), 10, &h) && fabsf(h.point.y - 1.2f) < 0.01f && h.tri >= 108 && h.tri < 120);
    CHECK(arc_ray_mesh(p61_car, arc_m4_identity(), arc_v3_make(0.8f, 5, 0.3f), arc_v3_make(0, -1, 0), 10, &h) && fabsf(h.point.y - 0.8f) < 0.01f && h.tri >= 96 && h.tri < 108);
    CHECK(!arc_ray_mesh(p61_car, arc_m4_identity(), arc_v3_make(3, 5, 0), arc_v3_make(0, -1, 0), 10, NULL));
    arc_cworld w = arc_cworld_create(); arc_cworld_add_mesh(w, p61_car, arc_m4_identity(), 7);
    CHECK(arc_cworld_raycast(w, arc_v3_make(0.45f, 5, 0.3f), arc_v3_make(0, -1, 0), 10, &h) && fabsf(h.point.y - 1.2f) < 0.01f && h.user == 7); arc_cworld_destroy(w);
    /* settings of the whole reach every part; those of one stay there */
    arc_mesh_set_double_sided(p61_car, true); arc_mesh_set_cast_shadow(p61_car, false); arc_mesh_set_reflective(p61_car, 0.5f);
    for (int i = 0; i < p61_n; i++) { const arc__mesh_rec *r = &arc__meshes[arc_mesh_part(p61_car, i).id]; CHECK(r->double_sided && r->no_shadow && feq(r->reflect, 0.5f)); }
    arc_mesh_set_double_sided(p61_car, false); arc_mesh_set_cast_shadow(p61_car, true); arc_mesh_set_reflective(p61_car, 0);
    /* parts put together by hand, taken apart, destroyed */
    arc_mesh x = p61_tri(0, 0xFF0000), y = p61_tri(2, 0x00FF00), z = p61_tri(4, 0x0000FF);
    CHECK(arc_mesh_part_count(x) == 1 && arc_mesh_add_part(x, y) && arc_mesh_add_part(x, z) && arc_mesh_part_count(x) == 3 && arc_mesh_part(x, 2).id == z.id);
    CHECK(!arc_mesh_add_part(x, x) && !arc_mesh_add_part(y, p61_car) && !arc_mesh_add_part(p61_car, x) && !arc_mesh_add_part(p61_car, y) && !arc_mesh_add_part(x, (arc_mesh){ 0 }));
    arc_mesh_destroy(y); CHECK(arc_mesh_part_count(x) == 2 && arc_mesh_part(x, 1).id == z.id && arc_mesh_triangles(x) == 2); arc_mesh_destroy(x); CHECK(!arc__meshes[z.id].used && !arc__meshes[x.id].used);
    { int used = 0, left = 0; for (int i = 1; i < ARC__MAX_MESHES; i++) used += arc__meshes[i].used;
      arc_mesh m = arc_mesh_from_memory(d, n); CHECK(arc_mesh_part_count(m) == 5); arc_mesh_destroy(m);
      for (int cut = 0; cut < (int)n; cut += 1 + (int)n / 97) arc_mesh_destroy(arc_mesh_from_memory(d, (size_t)cut));   /* cut-off files: nothing read past the end, nothing left behind */
      for (int i = 1; i < ARC__MAX_MESHES; i++) left += arc__meshes[i].used;
      CHECK(used == left); }
    {   /* hot reload: the same handles, part by part; then a file with one part; then five again */
        CHECK(arc_file_write("p61_hot.arcm", d, n)); arc_mesh m = arc_mesh_load("p61_hot.arcm"); uint32_t glass = arc_mesh_part(m, 4).id;
        CHECK(arc__mesh_reload(m, "p61_hot.arcm") && arc_mesh_part_count(m) == 5 && arc_mesh_part(m, 4).id == glass && fabsf(arc_mesh_opacity(arc_mesh_part(m, 4)) - 0.35f) < 0.002f && arc_mesh_find_part(m, "glass") == 4);
        CHECK(arc__mesh_reload(m, "pyramid.arcm") && arc_mesh_part_count(m) == 1 && !arc__meshes[glass].used && arc_mesh_triangles(m) == 6);
        CHECK(arc__mesh_reload(m, "p61_hot.arcm") && arc_mesh_part_count(m) == 5 && arc_mesh_triangles(m) == 120); arc_mesh_destroy(m);
    }
    arc_load_begin(0); p61_later = arc_mesh_load("toycar.arcm"); arc_mesh_set_cast_shadow(p61_later, false); arc_mesh_set_cutaway(p61_later, true); arc_load_end();
    /* what the pictures need */
    for (int i = 0; i < p61_n; i++) p61_own[i] = p61_copy(arc_mesh_part(p61_car, i));
    p61_st = arc_static_create(); arc_static_add(p61_st, p61_car, arc_m4_rotate_y(0.5f), 0xFFFFFF); CHECK(arc_static_build(p61_st) && arc_static_mesh_count(p61_st) == 5 && arc_static_item_count(p61_st) == 1);
    arc_m4 m = arc_m4_rotate_y(0.5f); p61_ib = arc_instances_create(&m, NULL, 1);
    { const arc__mesh_rec *r = &arc__meshes[tskin.id]; arc_mesh k = arc_mesh_create_skinned(r->v, r->vcount, r->idx, r->icount, (const arc_skin_vertex *)r->skin);
      p61_arm = p61_tri(-1.5f, 0xFFFF00); CHECK(!arc_mesh_skinned(p61_arm) && arc_mesh_add_part(p61_arm, k) && arc_mesh_skinned(p61_arm)); }   /* a still part and a posed one */
    p61_pose = p61_tri(-3, 0xFF0000); arc_mesh_set_lod(p61_pose, 1, p61_car, 10.0f);
    for (int i = 0; i < P61_WAYS; i++) p61_t[i] = arc_target_create(96, 64, false);
}
static void v1061_draw(void) {
    if (!p61_car.id) return;
    arc_m4 m = arc_m4_rotate_y(0.5f); arc_mesh glass = arc_mesh_part(p61_car, 4); float op = arc_mesh_opacity(glass);
    for (int w = 0; w < P61_WAYS; w++) {
        arc_target_begin(p61_t[w], true, 0xFF806040);
        arc_camera cam = { { 0.6f, 2.2f, 3.4f }, { 0, 0.5f, 0 }, { 0, 1, 0 }, 0.8f, 0, 0.1f, 50 }; arc_set_camera(&cam);
        if (w == P61_REFSOLID) arc_mesh_set_opacity(p61_own[4], 1);
        if (w == P61_REF || w == P61_REFSOLID) for (int i = 0; i < p61_n; i++) arc_draw_mesh(p61_own[i], m, 0xFFFFFF);
        if (w == P61_REFSOLID) arc_mesh_set_opacity(p61_own[4], op);
        if (w == P61_DRAW) arc_draw_mesh(p61_car, m, 0xFFFFFF);
        if (w == P61_COPIES) arc_draw_mesh_instances(p61_car, &m, NULL, 1);
        if (w == P61_STYLED) arc_draw_mesh_styled(p61_car, m, NULL);
        if (w == P61_STATIC) arc_static_draw(p61_st);
        if (w == P61_LOD) arc_draw_mesh(p61_pose, m, 0xFFFFFF);
        if (w == P61_RESIDENT) arc_draw_instances(p61_car, p61_ib, 0, 1, 0xFFFFFF);
        if (w >= P61_REFPOSE) {
            arc_anim_layer L = { 0, 0.5f, 1, false }; arc_pose pose; arc_anim_pose(tanim, &L, 1, &pose); arc_m4 at = arc_m4_translate(arc_v3_make(-0.3f, 0.2f, 0)); arc_mesh_style st; memset(&st, 0, sizeof st);
            if (w == P61_REFPOSE) { arc_mesh solo = p61_tri(-1.5f, 0xFFFF00); static arc_mesh old; arc_mesh_destroy(old); old = solo; arc_draw_mesh(solo, at, 0xFFFFFF); arc_draw_mesh_posed(tskin, at, 0xFFFFFF, tanim, &pose); }
            if (w == P61_POSED) arc_draw_mesh_posed(p61_arm, at, 0xFFFFFF, tanim, &pose);
            if (w == P61_POSEDST) arc_draw_mesh_posed_styled(p61_arm, at, tanim, &pose, &st);
        }
        arc_target_end();
    }
}
static int p61_textures(void) { int n = 0; for (int i = 1; i < ARC__MAX_TEXTURES; i++) n += arc__textures[i].used; return n; }
static void v1061_tick(int f) {
    static int tex; size_t n = 0;   /* textures go at the end of the frame, so they are counted ticks later */
    if (f == 12) { tex = p61_textures(); uint8_t *d = arc_file_read("toycar.arcm", arc_frame(), &n); for (int i = 0; i < 20; i++) arc_mesh_destroy(arc_mesh_from_memory(d, i ? n * (size_t)i / 20 : n)); }
    if (f == 12 || f == 13) { arc__gfx_begin(); arc__gfx_end(true); }   /* (frames that end) */
    if (f == 14) { if (p61_textures() != tex) printf("ARC note textures %d -> %d\n", tex, p61_textures()); CHECK(p61_textures() == tex); }
    if (f == 9 && p61_car.id) {
        CHECK(arc_mesh_ready(p61_later) && arc_mesh_part_count(p61_later) == 5 && arc_mesh_find_part(p61_later, "glass") == 4 && arc__meshes[arc_mesh_part(p61_later, 3).id].no_shadow && arc__meshes[arc_mesh_part(p61_later, 3).id].cutaway);
        const uint8_t *ref = arc__textures[p61_t[P61_REF].id].rgba, *sol = arc__textures[p61_t[P61_REFSOLID].id].rgba; int inked = 0, glass = 0;
        for (int i = 0; i < 96 * 64; i++) { inked += memcmp(ref + i * 4, ref, 3) != 0; glass += memcmp(ref + i * 4, sol + i * 4, 3) != 0; }
        if (inked <= 900 || glass <= 200) printf("ARC note parts: %d pixels drawn, %d through glass\n", inked, glass);
        CHECK(inked > 900 && glass > 200);
        for (int w = P61_DRAW; w < P61_WAYS; w++) if (w != P61_REFSOLID && w != P61_REFPOSE) {
            const uint8_t *p = arc__textures[p61_t[w].id].rgba, *r = w == P61_RESIDENT ? sol : w > P61_REFPOSE ? arc__textures[p61_t[P61_REFPOSE].id].rgba : ref; int off = 0;
            for (int i = 0; i < 96 * 64 * 4; i++) off += abs(p[i] - r[i]) > (w == P61_STATIC ? 3 : 0);
            if (off > (w == P61_STATIC ? 60 : 0)) printf("ARC note parts drawn way %d: %d bytes differ\n", w, off);
            CHECK(off <= (w == P61_STATIC ? 60 : 0));   /* (a static batch turns the vertices itself: edge pixels may round the other way) */
        }
        arc_mesh_destroy(p61_car); CHECK(arc_mesh_part_count(p61_pose) == 1); p61_car.id = 0;
    }
}
